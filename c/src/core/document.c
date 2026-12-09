#include "document.h"
#include "language.h"
#include "notice_time.h"
#include "special_csv.h"
#include "web_query.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const MdJsonNode *string_value(const MdJson *j, int i) {
    if (i < 0 || j->nodes[i].kind != MD_JSON_STRING || !j->nodes[i].text_len) return NULL;
    return &j->nodes[i];
}

static bool equals(const MdJson *j, int obj, const char *key, const char *value) {
    const MdJsonNode *node = string_value(j,md_json_get(j,obj,key));
    return node && node->text_len == strlen(value) && !memcmp(node->text,value,node->text_len);
}

bool md_document_csv_name(const char *label)
{
    const char *ext = label ? strrchr(label,'.') : NULL;
    return ext && strlen(ext)==4u && (ext[1]=='c' || ext[1]=='C') &&
        (ext[2]=='s' || ext[2]=='S') && (ext[3]=='v' || ext[3]=='V');
}

bool md_document_csv_text(const char *text,size_t bytes)
{
    if (!text || !bytes || !md_utf8_valid(text,bytes)) return false;
    for (size_t i=0;i<bytes;++i)
        if (!md_csv_text_byte((unsigned char)text[i])) return false;
    return true;
}

static bool safe_text(const char *s, size_t n, size_t max, bool multiline) {
    if (!s || !n || n > max || !md_utf8_valid(s,n) ||
        (n >= 3 && !memcmp(s,"\xef\xbb\xbf",3))) return false;
    for (size_t i = 0; i < n; ++i) {
        const unsigned char c = (unsigned char)s[i];
        if (c < 0x20u && !(multiline && (c == '\t' || c == '\n' || c == '\r'))) return false;
        if (c == 0x7fu || (c == 0xc2u && i + 1 < n &&
                           (unsigned char)s[i+1] >= 0x80u &&
                           (unsigned char)s[i+1] <= 0x9fu)) return false;
    }
    return true;
}

static size_t fields(const MdJson *j, int obj) {
    if (obj < 0 || j->nodes[obj].kind != MD_JSON_OBJECT) return 0;
    size_t count = 0;
    for (int k = j->nodes[obj].child; k >= 0; k = j->nodes[k].next) ++count;
    return count;
}

static size_t field_space(const char *s, size_t n)
{
    if (n && (*s==' ' || *s=='\t')) return 1;
    return n>=3 && !memcmp(s,"　",3) ? 3 : 0;
}

static void trim_field(const char *s, size_t *begin, size_t *end)
{
    size_t skip;
    while (*begin<*end && (skip=field_space(s+*begin,*end-*begin))!=0) *begin+=skip;
    while (*end>*begin) {
        if (s[*end-1]==' ' || s[*end-1]=='\t') --*end;
        else if (*end-*begin>=3 && !memcmp(s+*end-3,"　",3)) *end-=3;
        else break;
    }
}

static bool consume_field(const char *s,size_t *at,size_t end,const char *token)
{
    size_t n=strlen(token);
    if (n>end-*at || memcmp(s+*at,token,n)) return false;
    *at+=n;
    return true;
}

static bool uncertain_statement(const char *s, size_t n)
{
    static const char *const terms[]={"または","もしくは","あるいは","ではない","未定","不明",
                                      "「","」","、","。","？","！",",",":","：","?","!"};
    for (size_t i=0;i<sizeof terms/sizeof *terms;++i) {
        size_t width=strlen(terms[i]);
        for (size_t k=0;k+width<=n;++k) if (!memcmp(s+k,terms[i],width)) return true;
    }
    /* A bare conjunction between names is not an unambiguous single value. */
    for (size_t i=1;i+3<n;++i) {
        if (memcmp(s+i,"か",3) && memcmp(s+i,"と",3) && memcmp(s+i,"や",3)) continue;
        size_t before=i-1;
        while (before && ((unsigned char)s[before]&0xc0)==0x80) --before;
        unsigned char a=(unsigned char)s[before], b=(unsigned char)s[i+3];
        if ((a>=0xe4 || (a<128 && !field_space(s+before,1))) &&
            (b>=0xe4 || (b<128 && !field_space(s+i+3,1)))) return true;
    }
    return false;
}

static void field_body(const char *s,size_t *begin,size_t *end)
{
    size_t at=*begin, stop=*end;
    trim_field(s,&at,&stop);
    size_t first=at;
    while (at<stop && s[at]=='#') ++at;
    if (at>first && at-first<=6 && field_space(s+at,stop-at)) {
        trim_field(s,&at,&stop);
        size_t k=stop;
        while (k>at && s[k-1]=='#') --k;
        if (k<stop && k>at && (s[k-1]==' ' || s[k-1]=='\t')) {stop=k;trim_field(s,&at,&stop);}
    } else at=first;
    if (at<stop && (s[at]=='-'||s[at]=='+'||s[at]=='*') && field_space(s+at+1,stop-at-1)) {
        ++at; trim_field(s,&at,&stop);
    }
    *begin=at;
    *end=stop;
}

static const char *field_wrapper(const char *s,size_t *at,size_t end)
{
    if (consume_field(s,at,end,"**")) return "**";
    if (consume_field(s,at,end,"__")) return "__";
    return NULL;
}

static size_t field_colon(const char *s,size_t n)
{
    if (n && *s==':') return 1;
    return n>=3 && !memcmp(s,"：",3) ? 3 : 0;
}

static bool field_line(const char *s, size_t begin, size_t end, const char *label,
                       size_t length, MdFieldWitness *hit)
{
    size_t at=begin, stop=end;
    field_body(s,&at,&stop);
    const char *wrapper=field_wrapper(s,&at,stop);
    if (length>stop-at || memcmp(s+at,label,length)) return false;
    at+=length;
    if (wrapper && !consume_field(s,&at,stop,wrapper)) return false;
    trim_field(s,&at,&stop);
    size_t colon=field_colon(s+at,stop-at);
    if (colon) at+=colon;
    else {
        if (!consume_field(s,&at,stop,"は")) return false;
        if (stop-at<strlen("です。") || memcmp(s+stop-strlen("です。"),"です。",strlen("です。"))) return true;
        stop-=strlen("です。"); trim_field(s,&at,&stop);
        if (stop-at>=6 && !memcmp(s+at,"「",3) && !memcmp(s+stop-3,"」",3)) {
            at+=3;stop-=3;
        } else if (uncertain_statement(s+at,stop-at)) return true;
    }
    trim_field(s,&at,&stop);
    size_t characters=0;
    for (size_t i=at;i<stop;++i) {
        unsigned char byte=(unsigned char)s[i];
        if (byte<0x20 || byte==0x7f) return true;
        if ((byte&0xc0)!=0x80) ++characters;
    }
    if (characters<=128 && end-begin<=2048) {hit->value_begin=at;hit->value_end=stop;}
    return true;
}

static const char *const field_binding_labels[]={"対象","候補","名称","Candidate","Option","Name"};

typedef struct { char fence; size_t width; bool comment; } FieldEnclosure;

static bool field_visible_line(const char *text,size_t a,size_t b,FieldEnclosure *state)
{
    size_t run=0;
    if (a<b && (text[a]=='`' || text[a]=='~')) while (a+run<b && text[a+run]==text[a]) ++run;
    if (!state->comment && run>=3u && (!state->fence ||
        (text[a]==state->fence && run>=state->width && a+run==b))) {
        state->fence=state->fence ? 0 : text[a];
        state->width=run;
        return false;
    }
    if (state->fence) return false;
    bool visible=!state->comment;
    for (size_t i=a;i<b;++i) {
        if (b-i>=4 && !memcmp(text+i,"<!--",4)) {state->comment=true;visible=false;i+=3;}
        else if (b-i>=3 && !memcmp(text+i,"-->",3)) {state->comment=false;visible=false;i+=2;}
    }
    return visible;
}

typedef struct {
    FieldEnclosure enclosure;
    size_t subject_heading;
    bool subject_paragraph;
} DirectFieldScope;

static bool direct_field_line(const char *text,size_t begin,size_t end,const char *label,
                              size_t length,DirectFieldScope *scope)
{
    size_t a=begin,b=end;
    trim_field(text,&a,&b);
    if (!scope->enclosure.fence && !scope->enclosure.comment && a<b &&
        (text[a]=='>' || (b-a>=3u && !memcmp(text+a,"＞",3)))) return false;
    if (!field_visible_line(text,a,b,&scope->enclosure)) return false;
    if (a==b) {scope->subject_paragraph=false;return false;}

    size_t title=a;
    while (title<b && text[title]=='#') ++title;
    size_t heading=title-a;
    if (heading>6u || !field_space(text+title,b-title)) heading=0;
    if (heading) {
        if (heading<=scope->subject_heading) scope->subject_heading=0;
        scope->subject_paragraph=false;
        trim_field(text,&title,&b);
    }
    for (size_t i=0;i<sizeof field_binding_labels/sizeof *field_binding_labels;++i) {
        const char *key=field_binding_labels[i];
        size_t width=strlen(key);
        if (!heading && width==length && !memcmp(key,label,length)) continue;
        MdFieldWitness binding={0};
        bool named=field_line(text,begin,end,key,width,&binding);
        if (!named && heading && b-title>width && !memcmp(text+title,key,width) &&
            field_space(text+title+width,b-title-width)) named=true;
        if (!named) continue;
        if (!heading) scope->subject_paragraph=true;
        else if (!scope->subject_heading) scope->subject_heading=heading;
        return false;
    }
    return !scope->subject_heading && !scope->subject_paragraph;
}

static size_t document_line_end(const char *text,size_t end,size_t start)
{
    while (start<end && text[start]!='\r' && text[start]!='\n') ++start;
    return start;
}

static size_t document_next_line(const char *text,size_t end,size_t start)
{
    if (start<end && text[start]=='\r') ++start;
    if (start<end && text[start]=='\n') ++start;
    return start;
}

static bool valid_field_label(const char *label,size_t bytes)
{
    if (!safe_text(label,bytes,64u*4u,false)) return false;
    const unsigned char *start=(const unsigned char *)label;
    const unsigned char *end=start+bytes;
    size_t characters=0;
    bool named=false;
    for (const unsigned char *at=start;at<end;) {
        uint32_t code=md_utf8_next(&at);
        if (++characters>64u || code==',' || code=='?' || code=='!' ||
            code==0x3001u || code==0x3002u || code==0xff01u || code==0xff1fu) return false;
        named|=md_language_letter_or_number(code);
    }
    return named;
}

static bool discover_field_label(const char *text,size_t begin,size_t end,MdDocumentFieldLabel *label)
{
    field_body(text,&begin,&end);
    const char *wrapper=field_wrapper(text,&begin,end);
    size_t separator=begin, colon=0;
    while (separator<end && !(colon=field_colon(text+separator,end-separator))) ++separator;
    if (!colon) return false;
    size_t value=separator+colon;
    trim_field(text,&value,&end);
    if (end-value>=2u && !memcmp(text+value,"//",2u)) return false;

    size_t first=begin, last=separator;
    trim_field(text,&first,&last);
    if (first!=begin) return false;
    if (wrapper) {
        if (last-first<2u || memcmp(text+last-2u,wrapper,2u)) return false;
        last-=2u;
        size_t label_end=last;
        trim_field(text,&first,&last);
        if (first!=begin || last!=label_end) return false;
    }
    if (!valid_field_label(text+first,last-first)) return false;
    *label=(MdDocumentFieldLabel){text+first,last-first};
    return true;
}

bool md_document_discover_fields(const char *text,size_t bytes,
                                 MdDocumentFieldLabel labels[MD_DISCOVERED_FIELDS],size_t *count)
{
    if (*count>MD_DISCOVERED_FIELDS) return false;
    for (size_t start=md_document_content_start(text,bytes);start<bytes;) {
        size_t end=document_line_end(text,bytes,start);
        MdDocumentFieldLabel label;
        if (discover_field_label(text,start,end,&label)) {
            size_t i=0;
            while (i<*count && (labels[i].length!=label.length ||
                memcmp(labels[i].text,label.text,label.length))) ++i;
            if (i==*count) {
                if (*count==MD_DISCOVERED_FIELDS) return false;
                labels[(*count)++]=label;
            }
        }
        start=document_next_line(text,bytes,end);
    }
    return true;
}

static bool line_contains(const char *text,size_t width,const char *term,size_t length)
{
    while (width>=length) {
        const char *match=memchr(text,(unsigned char)term[0],width-length+1u);
        if (!match) return false;
        if (match[length-1u]==term[length-1u] && !memcmp(match,term,length)) return true;
        width-=(size_t)(match-text)+1u;
        text=match+1u;
    }
    return false;
}

MdDocumentLineSearch md_document_find_lines(const char *text,MdJsonSpan range,
                                            const char *term,size_t length,size_t show)
{
    MdDocumentLineSearch found={0};
    if (!length) return found;
    size_t start=range.begin ? range.begin : md_document_content_start(text,range.end);
    for (size_t line=1;start<range.end;++line) {
        size_t end=document_line_end(text,range.end,start);
        size_t width=end-start;
        if (line_contains(text+start,width,term,length)) {
            ++found.matched;
            if (width>2048u) ++found.overlong;
            else if (found.shown<show && found.shown<MD_DOCUMENT_SEARCH_LINES)
                found.lines[found.shown++]=(MdDocumentLine){line,{start,end}};
        }
        start=document_next_line(text,range.end,end);
    }
    return found;
}

static void scan_document_field(const char *text,size_t bytes,const char *label,size_t length,
                                DirectFieldScope *scope,MdDocumentFieldVisitor visit,void *context)
{
    for (size_t start=md_document_content_start(text,bytes),line=1;start<bytes;++line) {
        size_t end=document_line_end(text,bytes,start);
        MdFieldWitness item={line,start,end,0,0};
        if ((!scope || direct_field_line(text,start,end,label,length,scope)) &&
            field_line(text,start,end,label,length,&item)) visit(context,&item);
        start=document_next_line(text,bytes,end);
    }
}

void md_document_visit_field(const char *text,size_t bytes,const char *label,size_t length,
                             MdDocumentFieldVisitor visit,void *context)
{
    scan_document_field(text,bytes,label,length,NULL,visit,context);
}

typedef struct {
    const char *text;
    MdFieldObservation *out;
    MdFieldWitness first;
    bool have_value;
} FieldCollector;

static void collect_field(void *context,const MdFieldWitness *item)
{
    FieldCollector *state=context;
    MdFieldObservation *out=state->out;
    const MdFieldWitness *first=&state->first;
    bool gap=item->value_end==item->value_begin;
    size_t width=item->value_end-item->value_begin;
    bool differs=!gap && state->have_value && (width!=first->value_end-first->value_begin ||
                 memcmp(state->text+first->value_begin,state->text+item->value_begin,width));
    bool important=(gap && !out->gaps) || (differs && !out->conflict) || (!gap && !state->have_value);
    if (!gap && !state->have_value) {state->first=*item;state->have_value=true;}
    if (out->shown<MD_REVIEW_WITNESSES) out->witness[out->shown++]=*item;
    else if (important) out->witness[MD_REVIEW_WITNESSES-1]=*item;
    ++out->matched;
    if (gap) ++out->gaps;
    out->conflict|=differs;
}

void md_document_field(const char *text,size_t bytes,const char *label,size_t length,
                       MdFieldObservation *out)
{
    memset(out,0,sizeof *out);
    FieldCollector state={.text=text,.out=out};
    md_document_visit_field(text,bytes,label,length,collect_field,&state);
}

void md_document_direct_field(const char *text,size_t bytes,const char *label,size_t length,
                              MdFieldObservation *out)
{
    memset(out,0,sizeof *out);
    FieldCollector state={.text=text,.out=out};
    DirectFieldScope scope={0};
    scan_document_field(text,bytes,label,length,&scope,collect_field,&state);
}

bool md_document_bound_field(const char *text,size_t bytes,const char *subject,const char *label,
                             MdBoundFieldObservation *out)
{
    memset(out,0,sizeof *out);
    for (size_t k=0;k<sizeof field_binding_labels/sizeof *field_binding_labels;++k)
        if (!strcmp(label,field_binding_labels[k])) return false;
    enum { UNBOUND, SELECTED, OTHER } scope=UNBOUND;
    MdFieldWitness binding={0};
    bool named=false;
    FieldEnclosure enclosure={0};
    size_t width=strlen(label), name=strlen(subject);
    for (size_t start=md_document_content_start(text,bytes),line=1;start<bytes;++line) {
        size_t end=document_line_end(text,bytes,start);
        size_t a=start,b=end;
        trim_field(text,&a,&b);
        if (field_visible_line(text,a,b,&enclosure)) {
            MdFieldWitness item={line,start,end,0,0};
            bool is_binding=false;
            for (size_t k=0;k<sizeof field_binding_labels/sizeof *field_binding_labels;++k) {
                const char *key=field_binding_labels[k];
                if (field_line(text,start,end,key,strlen(key),&item)) {is_binding=true;break;}
            }
            if (is_binding) {
                size_t first=item.value_begin,last=item.value_end;
                if (last-first>=6 && !memcmp(text+first,"「",3) && !memcmp(text+last-3,"」",3)) {first+=3;last-=3;}
                scope=last==first ? UNBOUND : last-first==name && !memcmp(text+first,subject,name) ? SELECTED : OTHER;
                if (scope==SELECTED) {binding=item;named=true;}
            } else {
                if (a==b || text[a]=='#') scope=UNBOUND;
                if (field_line(text,start,end,label,width,&item)) {
                    if (scope==UNBOUND || (scope==SELECTED && item.value_begin==item.value_end)) out->gap=true;
                    if (scope==SELECTED) {
                        if (out->count<MD_BOUND_FIELD_WITNESSES) {
                            out->pairs[out->count].binding=binding;
                            out->pairs[out->count++].value=item;
                        } else out->limited=true;
                    }
                } else if (!memchr(text+a,':',b-a)) {
                    bool labeled=false;
                    for (size_t i=a;i+3u<=b;++i) if (!memcmp(text+i,"：",3)) {labeled=true;break;}
                    if (!labeled) scope=UNBOUND;
                }
            }
        } else scope=UNBOUND;
        start=document_next_line(text,bytes,end);
    }
    return named;
}

static MdCsvStatus csv_column_alias(const MdCsvTable *table,const char *const *aliases,size_t count,
                                    size_t *column)
{
    size_t found=SIZE_MAX;
    for (size_t i=0;i<count;++i) {
        size_t current=0;
        MdCsvStatus status=md_csv_column(table,aliases[i],strlen(aliases[i]),&current);
        if (status==MD_CSV_COLUMN_NOT_FOUND) continue;
        if (status!=MD_CSV_OK || (found!=SIZE_MAX && found!=current)) return MD_CSV_DUPLICATE_COLUMN;
        found=current;
    }
    if (found==SIZE_MAX) return MD_CSV_COLUMN_NOT_FOUND;
    *column=found;
    return MD_CSV_OK;
}

bool md_document_bound_csv_field(const char *text,size_t bytes,const char *subject,const char *label,
                                 MdBoundFieldObservation *out)
{
    if (!out) return false;
    *out=(MdBoundFieldObservation){0};
    if (!text || !subject || !*subject || !label || !*label) return false;
    for (size_t i=0;i<sizeof field_binding_labels/sizeof *field_binding_labels;++i)
        if (!strcmp(label,field_binding_labels[i])) return false;

    MdCsvTable table={0};
    MdCsvStatus status=md_csv_parse(text,bytes,0,bytes,MD_CSV_UTF8_TEXT,&table);
    if (status!=MD_CSV_OK) {
        out->limited=status==MD_CSV_LIMIT || status==MD_CSV_NO_MEMORY;
        md_csv_release(&table);
        return out->limited;
    }
    size_t subject_column=0, value_column=0;
    status=csv_column_alias(&table,field_binding_labels,
                            sizeof field_binding_labels/sizeof *field_binding_labels,&subject_column);
    if (status!=MD_CSV_OK) {
        out->gap=status==MD_CSV_DUPLICATE_COLUMN;
        md_csv_release(&table);
        return out->gap;
    }
    status=md_csv_column(&table,label,strlen(label),&value_column);
    if (status!=MD_CSV_OK || value_column==subject_column) {
        out->gap=true;
        md_csv_release(&table);
        return true;
    }

    bool named=false;
    for (size_t row=1;row<table.rows;++row) {
        const MdCsvCell *candidate=md_csv_cell(&table,row,subject_column);
        char name[MD_BOUND_FIELD_VALUE_BYTES];
        if (!candidate || !md_csv_decode(&table,candidate,name,sizeof name)) {
            out->limited=true;
            break;
        }
        if (candidate->decoded_bytes!=strlen(subject) || memcmp(name,subject,candidate->decoded_bytes)) continue;
        named=true;
        const MdCsvCell *value=md_csv_cell(&table,row,value_column);
        if (!value) {
            out->gap=true;
            continue;
        }
        if (!value->decoded_bytes) {
            out->gap=true;
            continue;
        }
        if (out->count==MD_BOUND_FIELD_WITNESSES) {
            out->limited=true;
            break;
        }
        MdFieldWitness binding={row+1u,candidate->begin,candidate->end,candidate->begin,candidate->end};
        MdFieldWitness field={row+1u,value->begin,value->end,value->begin,value->end};
        if (!md_csv_decode(&table,value,out->pairs[out->count].decoded_value,
                           sizeof out->pairs[out->count].decoded_value)) {
            out->limited=true;
            break;
        }
        out->pairs[out->count].binding=binding;
        out->pairs[out->count].value=field;
        out->pairs[out->count].decoded_bytes=value->decoded_bytes;
        ++out->count;
    }
    md_csv_release(&table);
    return named || out->limited;
}


static bool range_space(char c)
{
    return c==' ' || c=='\t' || c=='\r' || c=='\n';
}
static bool range_digit(char c) { return c>='0' && c<='9'; }
static bool range_letter(unsigned char c)
{
    return (c>='A' && c<='Z') || (c>='a' && c<='z') || c>=0x80u;
}
static unsigned char range_fold(unsigned char c)
{
    return (unsigned char)(c>='A' && c<='Z' ? c+('a'-'A') : c);
}
static bool range_chars_equal(const char *a,const char *b,size_t n)
{
    for (size_t i=0;i<n;++i)
        if (range_fold((unsigned char)a[i])!=range_fold((unsigned char)b[i])) return false;
    return true;
}
static void range_skip(const char *text,size_t end,size_t *cursor)
{
    while (*cursor<end && range_space(text[*cursor])) ++*cursor;
}
static bool range_token(const char *text,size_t end,size_t *cursor,MdJsonSpan *span)
{
    size_t at=*cursor;
    while (at<end && (range_space(text[at]) || text[at]=='-')) ++at;
    size_t begin=at;
    while (at<end && (range_letter((unsigned char)text[at]) || range_digit(text[at]))) ++at;
    if (at==begin) return false;
    *span=(MdJsonSpan){begin,at};
    *cursor=at;
    return true;
}
static bool range_take(const char *text,size_t end,size_t *cursor,const char *word)
{
    size_t next=*cursor,n=strlen(word);
    MdJsonSpan token;
    if (!range_token(text,end,&next,&token) || token.end-token.begin!=n ||
        !range_chars_equal(text+token.begin,word,n)) return false;
    *cursor=next;
    return true;
}
static bool range_words_equal(const char *left,MdJsonSpan a,const char *right,MdJsonSpan b,
                              bool singular)
{
    size_t na=a.end-a.begin,nb=b.end-b.begin;
    if (singular && na==nb+1 && range_fold((unsigned char)left[a.end-1])=='s') --na;
    if (singular && nb==na+1 && range_fold((unsigned char)right[b.end-1])=='s') --nb;
    return na==nb && range_chars_equal(left+a.begin,right+b.begin,na);
}

bool md_document_metric_same(const char *left,MdJsonSpan a,const char *right,MdJsonSpan b)
{
    size_t apos=a.begin,bpos=b.begin;
    MdJsonSpan x,y;
    while (range_token(left,a.end,&apos,&x)) {
        if (!range_token(right,b.end,&bpos,&y) || !range_words_equal(left,x,right,y,false)) return false;
    }
    return !range_token(right,b.end,&bpos,&y) && apos==a.end && bpos==b.end;
}

static unsigned range_issue_date(const char *text,size_t end,size_t begin,MdJsonSpan *span)
{
    size_t at=begin;
    while (at+3<end) {
        if (memcmp(text+at," - ",3)) {++at;continue;}
        size_t date_begin=at+3;
        char date_text[32];
        size_t n=end-date_begin;
        if (n>=sizeof date_text) n=sizeof date_text-1u;
        memcpy(date_text,text+date_begin,n);
        for (size_t i=0;i<n;++i) {
            if (date_text[i]=='*') {n=i;break;}
        }
        date_text[n]='\0';
        MdNoticeTime date={0};
        size_t used=md_notice_time_read(date_text,EN,&date);
        if (used && date.date==MD_DATE_CALENDAR && date.year>0 && date.time==MD_TIME_NONE) {
            size_t after=date_begin+used;
            range_skip(text,end,&after);
            if (after==end || text[after]=='*' || text[after]=='-' ||
                (end-after>=3 && !memcmp(text+after,"—",3))) {
                *span=(MdJsonSpan){date_begin,date_begin+used};
                return (unsigned)date.year*10000u+(unsigned)date.month*100u+(unsigned)date.day;
            }
        }
        at=date_begin;
    }
    return 0;
}
static bool range_publication(const char *text,size_t bytes,const char *issuer,size_t n,
                              MdDocumentRange *result)
{
    bool named=false,date_conflict=false;
    for (size_t line=md_document_content_start(text,bytes);line<bytes;) {
        size_t end=document_line_end(text,bytes,line);
        size_t at=line;
        range_skip(text,end,&at);
        while (at<end && (text[at]=='#' || text[at]=='*' || text[at]=='_')) ++at;
        range_skip(text,end,&at);
        if (end-at>n && range_chars_equal(text+at,issuer,n) && range_space(text[at+n])) {
            size_t action=at+n;
            if (range_take(text,end,&action,"reports") || range_take(text,end,&action,"announces") ||
                range_take(text,end,&action,"publishes") || range_take(text,end,&action,"releases")) {
                if (!named) result->issuer=(MdJsonSpan){at,at+n};
                named=true;
            }
        }
        if (named) {
            MdJsonSpan date_span;
            unsigned issued=range_issue_date(text,end,line,&date_span);
            if (issued) {
                date_conflict|=result->issue_date && issued!=result->issue_date;
                result->issue_date=issued;
                result->issued=date_span;
            }
        }
        line=end;
        while (line<bytes && (text[line]=='\n' || text[line]=='\r')) ++line;
    }
    if (date_conflict) result->issue_date=0;
    return named;
}

/* An explicit period governs following sentences until the next period declaration. */
static bool range_period(const char *text,size_t n,size_t at,MdJsonSpan *period,unsigned *year)
{
    size_t start=at;
    if (!range_take(text,n,&at,"for")) return false;
    (void)range_take(text,n,&at,"the");
    if (range_take(text,n,&at,"first") || range_take(text,n,&at,"second") ||
        range_take(text,n,&at,"third") || range_take(text,n,&at,"fourth")) {
        if (!range_take(text,n,&at,"quarter")) return false;
        *year=0;
    } else {
        if (!range_take(text,n,&at,"fy")) {
            bool full=range_take(text,n,&at,"full");
            bool fiscal=range_take(text,n,&at,"fiscal");
            if ((!full && !fiscal) || !range_take(text,n,&at,"year")) return false;
            (void)range_take(text,n,&at,"of");
        }
        MdJsonSpan token;
        if (!range_token(text,n,&at,&token) || token.end-token.begin!=4) return false;
        unsigned value=0;
        for (size_t i=token.begin;i<token.end;++i) {
            if (!range_digit(text[i])) return false;
            value=value*10u+(unsigned)(text[i]-'0');
        }
        *year=value;
    }
    *period=(MdJsonSpan){start,at};
    return true;
}
static bool range_predicate(const char *s,size_t n,size_t *cursor,bool *between)
{
    size_t at=*cursor;
    if (range_take(s,n,&at,"is") || range_take(s,n,&at,"are")) {
        if ((!range_take(s,n,&at,"expected") && !range_take(s,n,&at,"projected")) ||
            !range_take(s,n,&at,"to") || !range_take(s,n,&at,"range")) return false;
    } else {
        (void)range_take(s,n,&at,"will");
        if (!range_take(s,n,&at,"ranges") && !range_take(s,n,&at,"range")) return false;
    }
    *between=range_take(s,n,&at,"between");
    if (!*between && !range_take(s,n,&at,"from")) return false;
    *cursor=at;
    return true;
}
static bool range_metric(const char *text,size_t n,size_t start,const char *query,size_t qbytes,
                         MdJsonSpan *span,size_t *values,bool *between)
{
    size_t at=start,qpos=0;
    MdJsonSpan wanted,found;
    if (!range_token(query,qbytes,&qpos,&wanted) || !range_token(text,n,&at,&found) ||
        !range_words_equal(text,found,query,wanted,true)) return false;
    while (at-start<=256u) {
        MdJsonSpan next;
        if (!range_token(query,qbytes,&qpos,&next)) {
            range_skip(query,qbytes,&qpos);
            if (qpos!=qbytes) return false;
            *values=at;
            if (!range_predicate(text,n,values,between)) return false;
            *span=(MdJsonSpan){start,at};
            return true;
        }
        do {
            if (at-start>256u || !range_token(text,n,&at,&found)) return false;
        } while (!range_words_equal(text,found,query,next,true));
    }
    return false;
}
typedef struct { MdJsonSpan value,unit; unsigned scale; char currency; } RangeBound;

static bool range_bound(const char *s,size_t n,size_t *cursor,RangeBound *out)
{
    size_t at=*cursor;
    range_skip(s,n,&at);
    if (at<n && s[at]=='$') {out->currency=s[at++];range_skip(s,n,&at);}
    size_t begin=at;
    if (at<n && (s[at]=='+' || s[at]=='-')) ++at;
    size_t digits=at;
    while (at<n && range_digit(s[at])) ++at;
    if (at==digits) return false;
    if (at+1<n && s[at]=='.' && range_digit(s[at+1])) {
        at+=2;
        while (at<n && range_digit(s[at])) ++at;
    }
    out->value=(MdJsonSpan){begin,at};
    range_skip(s,n,&at);
    if (at<n && s[at]=='%') out->unit=(MdJsonSpan){at,at+1u},++at;
    size_t unit_at=at;
    if (range_take(s,n,&at,"thousand")) out->scale=3;
    else if (range_take(s,n,&at,"million")) out->scale=6;
    else if (range_take(s,n,&at,"billion")) out->scale=9;
    if (out->scale) out->unit=(MdJsonSpan){unit_at,at};
    *cursor=at;
    return true;
}
static bool range_values(const char *text,size_t n,size_t at,bool between,MdDocumentRange *r)
{
    RangeBound a={0},b={0};
    if (!range_bound(text,n,&at,&a) || !range_take(text,n,&at,between ? "and" : "to") ||
        !range_bound(text,n,&at,&b)) return false;
    if ((a.scale && b.scale && a.scale!=b.scale) || (a.currency && b.currency && a.currency!=b.currency))
        return false;
    size_t boundary=at;
    range_skip(text,n,&boundary);
    if (boundary+1<n && text[boundary]==',' && range_digit(text[boundary+1])) return false;
    if (boundary<n && text[boundary]!=',' && text[boundary]!='.' && text[boundary]!=';' &&
        text[boundary]!=')' && text[boundary]!='*') return false;
    if ((a.currency || b.currency) && ((!a.scale && a.unit.end) || (!b.scale && b.unit.end))) return false;
    if ((a.scale || b.scale) && ((!a.scale && a.unit.end) || (!b.scale && b.unit.end))) return false;
    r->low=a.value;
    r->high=b.value;
    r->scale=b.scale ? b.scale : a.scale;
    r->currency=b.currency ? b.currency : a.currency;
    r->unit=b.unit.end ? b.unit : a.unit;
    r->statement.end=at;
    return true;
}
static bool range_subject_start(const char *text,size_t start,size_t at,const MdJsonSpan *period)
{
    while (at>start && range_space(text[at-1])) --at;
    if (at==start) return true;
    char previous=text[at-1];
    return previous=='.' || previous==';' || previous==':' ||
           (previous==',' && period->end && period->end+1==at);
}

MdDocumentRangeStatus md_document_range(const char *text,size_t bytes,const char *issuer,size_t issuer_bytes,
                                        const char *metric,size_t metric_bytes,unsigned year,MdDocumentRange *out)
{
    *out=(MdDocumentRange){0};
    if (!bytes || !issuer_bytes || !metric_bytes || !year) return MD_DOCUMENT_RANGE_UNCERTAIN;
    MdDocumentRange publication={0};
    if (!range_publication(text,bytes,issuer,issuer_bytes,&publication)) return MD_DOCUMENT_RANGE_ABSENT;
    MdJsonSpan period={0};
    unsigned fiscal_year=0;
    bool found=false;
    size_t start=md_document_content_start(text,bytes);
    for (size_t i=start;i<bytes;++i) {
        if ((i>start && (range_letter((unsigned char)text[i-1]) || range_digit(text[i-1]))) ||
            !range_letter((unsigned char)text[i])) continue;
        if (range_period(text,bytes,i,&period,&fiscal_year)) {i=period.end-1;continue;}
        if (!range_subject_start(text,start,i,&period)) continue;
        MdDocumentRange candidate=publication;
        bool between;
        size_t values;
        if (!range_metric(text,bytes,i,metric,metric_bytes,&candidate.metric,&values,&between)) continue;
        if (fiscal_year && fiscal_year!=year) continue;
        candidate.statement.begin=i;
        candidate.period=period;
        if (found || fiscal_year!=year || !publication.issue_date ||
            !range_values(text,bytes,values,between,&candidate))
            return MD_DOCUMENT_RANGE_UNCERTAIN;
        *out=candidate;
        found=true;
    }
    return found ? MD_DOCUMENT_RANGE_FOUND : MD_DOCUMENT_RANGE_ABSENT;
}

bool md_document_confidence_parse(const char *text, size_t length, unsigned *confidence)
{
    if (!text || !confidence || !length || length>8u || (text[0]!='0' && text[0]!='1') ||
        (length>1u && (length<3u || text[1]!='.'))) return false;
    unsigned fraction=0, scale=MD_DOCUMENT_CONFIDENCE_MAX;
    for (size_t i=2;i<length;++i) {
        unsigned char ch=(unsigned char)text[i];
        if (ch<'0' || ch>'9') return false;
        scale/=10u;
        fraction+=(unsigned)(ch-'0')*scale;
    }
    if (text[0]=='1' && fraction) return false;
    *confidence=text[0]=='1' ? MD_DOCUMENT_CONFIDENCE_MAX : fraction;
    return true;
}

bool md_document_confidence_node(const MdJson *record, int node, unsigned *confidence)
{
    if (!record || node<0 || (size_t)node>=record->count ||
        record->nodes[node].kind!=MD_JSON_NUMBER) return false;
    const MdJsonNode *value=&record->nodes[node];
    return md_document_confidence_parse(value->text,value->text_len,confidence);
}

void md_document_confidence_write(MdWriter *writer, unsigned confidence)
{
    if (confidence>MD_DOCUMENT_CONFIDENCE_MAX) {
        writer->ok=false;
    } else if (confidence==MD_DOCUMENT_CONFIDENCE_MAX || confidence==0u) {
        md_write(writer,confidence ? "1" : "0");
    } else {
        char decimal[9];
        int length=snprintf(decimal,sizeof decimal,"0.%06u",confidence);
        if (length!=8) {
            writer->ok=false;
            return;
        }
        while (decimal[length-1]=='0') decimal[--length]='\0';
        md_write(writer,decimal);
    }
}

size_t md_document_content_start(const char *text,size_t bytes)
{
    return text && bytes>=3u && !memcmp(text,"\xef\xbb\xbf",3u) ? 3u : 0u;
}

static bool document_body_text(const char *text,size_t bytes,bool plain)
{
    size_t start=plain ? md_document_content_start(text,bytes) : 0u;
    return text && bytes>start && bytes<=MD_DOCUMENT_LIMIT &&
           safe_text(text+start,bytes-start,MD_DOCUMENT_LIMIT,true);
}

static bool valid_view(const MdDocumentView *d,bool empty,bool plain,size_t source_limit) {
    return d->label && safe_text(d->label->text,d->label->text_len,MD_DOCUMENT_LABEL_LIMIT,false) &&
           (!d->source || safe_text(d->source->text,d->source->text_len,source_limit,false)) &&
           d->text && (empty || (d->csv ?
                d->text->text_len<=MD_DOCUMENT_LIMIT &&
                md_document_csv_text(d->text->text,d->text->text_len) :
                document_body_text(d->text->text,d->text->text_len,plain)));
}

static bool bounded_index(const MdJson *j, int value, size_t limit, size_t *number)
{
    if (value < 0 || j->nodes[value].kind != MD_JSON_NUMBER) return false;
    *number = 0;
    const MdJsonNode *input = &j->nodes[value];
    for (size_t i = 0; i < input->text_len; ++i) {
        unsigned char c = (unsigned char)input->text[i];
        if (c < '0' || c > '9') return false;
        size_t digit = (size_t)(c-'0');
        if (digit > limit || *number > (limit-digit)/10u) return false;
        *number = *number*10u+digit;
    }
    return true;
}

static bool positive_index(const MdJson *j,int value,size_t limit,size_t *number)
{
    return bounded_index(j,value,limit,number) && *number;
}

static bool read_ocr_layout(const MdJson *j,int obj,MdOcrLayout *layout)
{
    int rows = md_json_get(j,obj,"行");
    if (!positive_index(j,md_json_get(j,obj,"幅"),MD_OCR_SIDE,&layout->width) ||
        !positive_index(j,md_json_get(j,obj,"高さ"),MD_OCR_SIDE,&layout->height) ||
        rows < 0 || j->nodes[rows].kind != MD_JSON_ARRAY) return false;
    for (int row=j->nodes[rows].child;row>=0;row=j->nodes[row].next) {
        if (layout->count == MD_OCR_LINES || j->nodes[row].kind != MD_JSON_ARRAY) return false;
        MdOcrLine *p = &layout->line[layout->count];
        size_t *const dest[] = {&p->begin,&p->end,&p->x,&p->y,&p->width,&p->height};
        int n = j->nodes[row].child;
        for (size_t k=0;k<6u;++k) {
            if (!bounded_index(j,n,k<2u ? MD_DOCUMENT_LIMIT : MD_OCR_SIDE,dest[k])) return false;
            n = j->nodes[n].next;
        }
        if (n>=0 || p->begin != (layout->count ? layout->line[layout->count-1u].end+1u : 0u) ||
            p->end <= p->begin || !p->width || !p->height || p->x+p->width > layout->width ||
            p->y+p->height > layout->height) return false;
        ++layout->count;
    }
    return layout->count != 0u;
}

static const char *const page_status_names[] = {
    [MD_DOCUMENT_PAGE_READABLE] = "readable",
    [MD_DOCUMENT_PAGE_NO_TEXT] = "no-text",
    [MD_DOCUMENT_PAGE_FAILED] = "read-failed",
    [MD_DOCUMENT_PAGE_LIMIT] = "limit",
    [MD_DOCUMENT_PAGE_INVALID] = "invalid",
    [MD_DOCUMENT_PAGE_ENCRYPTED] = "encrypted"
};

const char *md_document_page_status_name(MdDocumentPageStatus status)
{
    size_t i=(size_t)status;
    return i<sizeof page_status_names/sizeof *page_status_names ? page_status_names[i] : NULL;
}

static bool read_projection_status(const MdJson *j,int node,const char *key,
                                   MdDocumentPageStatus *status)
{
    for (size_t i=0;i<sizeof page_status_names/sizeof *page_status_names;++i) {
        if (!equals(j,node,key,page_status_names[i])) continue;
        *status=(MdDocumentPageStatus)i;
        return true;
    }
    return false;
}

bool md_document_projection_unreadable(const MdDocumentProjection *p)
{
    return !p->part && !p->page_number && !p->page_count && !p->ocr.count &&
           !p->external_text_bytes &&
           !p->first_row && !p->first_column && !p->last_row && !p->last_column &&
           (p->page_status==MD_DOCUMENT_PAGE_INVALID || p->page_status==MD_DOCUMENT_PAGE_ENCRYPTED ||
            p->page_status==MD_DOCUMENT_PAGE_LIMIT);
}

bool md_document_projection_read(const MdJson *j, int node, MdDocumentProjection *out)
{
    const MdJsonNode *part = string_value(j,md_json_get(j,node,"シート"));
    const MdJsonNode *sha = string_value(j,md_json_get(j,node,"内容SHA256"));
    bool pdf = equals(j,node,"形式","PDF");
    bool ocr_page = equals(j,node,"形式","PDF-OCR");
    bool ocr = ocr_page || equals(j,node,"形式","IMAGE-OCR");
    bool xlsx = equals(j,node,"形式","XLSX");
    if (!sha || sha->text_len != 64u) return false;
    for (size_t i = 0; i < sha->text_len; ++i) {
        char c = sha->text[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    *out = (MdDocumentProjection){.sha256=sha->text};
    if (md_json_get(j,node,"読取状態")>=0)
        return pdf && fields(j,node)==3u &&
               read_projection_status(j,node,"読取状態",&out->page_status) &&
               md_document_projection_unreadable(out);
    int count = md_json_get(j,node,"ページ数");
    int external_text=md_json_get(j,node,"保管本文バイト数");
    bool whole = count>=0;
    size_t expected = (ocr ? (ocr_page ? 6u : 5u) : pdf ? 3u : 7u)+(whole ? 2u : 0u)+(external_text>=0);
    if (!(pdf || ocr || xlsx) || fields(j,node)!=expected ||
        whole!=(md_json_get(j,node,"ページ状態")>=0) ||
        (whole && !(pdf || ocr_page)) ||
        (xlsx && (!part || !safe_text(part->text,part->text_len,MD_DOCUMENT_LABEL_LIMIT,false)))) return false;
    if (external_text>=0 && (!pdf || !bounded_index(j,external_text,MD_PDF_TEXT_LIMIT,&out->external_text_bytes) ||
                            out->external_text_bytes<=MD_DOCUMENT_LIMIT)) return false;
    if (ocr && !read_ocr_layout(j,node,&out->ocr)) return false;
    if (ocr && !ocr_page) return true;
    if (pdf || ocr_page) {
        if (!positive_index(j,md_json_get(j,node,"ページ"),64u,&out->page_number)) return false;
        if (!whole) return true;
        if (!positive_index(j,count,64u,&out->page_count) || out->page_number>out->page_count) return false;
        return read_projection_status(j,node,"ページ状態",&out->page_status) &&
               out->page_status<=MD_DOCUMENT_PAGE_LIMIT &&
               ((!ocr && !out->external_text_bytes) || out->page_status==MD_DOCUMENT_PAGE_READABLE);
    }
    const char *const anchors[] = {"開始行","開始列","終了行","終了列"};
    size_t *const positions[] = {&out->first_row,&out->first_column,&out->last_row,&out->last_column};
    for (size_t i = 0; i < 4u; ++i)
        if (!positive_index(j,md_json_get(j,node,anchors[i]),i % 2u ? 16384u : 1048576u,
                            positions[i])) return false;
    if (out->last_row < out->first_row || out->last_column < out->first_column) return false;
    out->part = part->text;
    return true;
}

static void write_page_coverage(MdWriter *w,const MdDocumentProjection *p)
{
    if (!p->page_count && p->page_status==MD_DOCUMENT_PAGE_READABLE) return;
    const char *status=md_document_page_status_name(p->page_status);
    if (!status || p->page_status>MD_DOCUMENT_PAGE_LIMIT || !p->page_number ||
        p->page_number>p->page_count || p->page_count>64u ||
        (p->ocr.count && p->page_status!=MD_DOCUMENT_PAGE_READABLE)) {
        w->ok=false;
        return;
    }
    char size[64];
    snprintf(size,sizeof size,",\"ページ数\":%zu,\"ページ状態\":",p->page_count);
    md_write(w,size);
    md_quote_n(w,status,strlen(status));
}

void md_document_projection_write(MdWriter *w, const MdDocumentProjection *p)
{
    if (p->external_text_bytes && (!p->page_number || p->part || p->ocr.count ||
        p->page_status!=MD_DOCUMENT_PAGE_READABLE || p->external_text_bytes<=MD_DOCUMENT_LIMIT ||
        p->external_text_bytes>MD_PDF_TEXT_LIMIT)) { w->ok=false; return; }
    if (md_document_projection_unreadable(p)) {
        const char *status=md_document_page_status_name(p->page_status);
        md_write(w,"{\"形式\":\"PDF\",\"内容SHA256\":");
        md_quote_n(w,p->sha256,strlen(p->sha256));
        md_write(w,",\"読取状態\":");
        md_quote_n(w,status,strlen(status));
        md_write(w,"}");
        return;
    }
    if (p->ocr.count) {
        char segment[180];
        md_write(w,p->page_number ? "{\"形式\":\"PDF-OCR\",\"ページ\":" : "{\"形式\":\"IMAGE-OCR\"");
        if (p->page_number) {
            snprintf(segment,sizeof segment,"%zu",p->page_number);
            md_write(w,segment);
        }
        snprintf(segment,sizeof segment,",\"幅\":%zu,\"高さ\":%zu,\"行\":[",p->ocr.width,p->ocr.height);
        md_write(w,segment);
        for (size_t i=0;i<p->ocr.count;++i) {
            const MdOcrLine *l = &p->ocr.line[i];
            snprintf(segment,sizeof segment,"%s[%zu,%zu,%zu,%zu,%zu,%zu]",i ? "," : "",
                     l->begin,l->end,l->x,l->y,l->width,l->height);
            md_write(w,segment);
        }
        md_write(w,"],\"内容SHA256\":");
        md_quote_n(w,p->sha256,strlen(p->sha256));
        write_page_coverage(w,p);
        md_write(w,"}");
        return;
    }
    if (p->page_number) {
        char page[88];
        int n = snprintf(page,sizeof page,"{\"形式\":\"PDF\",\"ページ\":%zu,\"内容SHA256\":",p->page_number);
        if (n <= 0 || (size_t)n >= sizeof page) { w->ok = false; return; }
        md_write(w,page);
        md_quote_n(w,p->sha256,strlen(p->sha256));
        write_page_coverage(w,p);
        if (p->external_text_bytes) {
            n=snprintf(page,sizeof page,",\"保管本文バイト数\":%zu",p->external_text_bytes);
            if (n<=0 || (size_t)n>=sizeof page) { w->ok=false; return; }
            md_write(w,page);
        }
        md_write(w,"}");
        return;
    }
    md_write(w,"{\"形式\":\"XLSX\",\"シート\":");
    md_quote_n(w,p->part,strlen(p->part));
    char span[176];
    int n = snprintf(span,sizeof span,",\"開始行\":%zu,\"開始列\":%zu,\"終了行\":%zu,\"終了列\":%zu,\"内容SHA256\":",
                     p->first_row,p->first_column,p->last_row,p->last_column);
    if (n <= 0 || (size_t)n >= sizeof span) { w->ok = false; return; }
    md_write(w,span);
    md_quote_n(w,p->sha256,strlen(p->sha256));
    write_page_coverage(w,p);
    md_write(w,"}");
}

static bool projection_content_matches(const MdDocumentProjection *projection,bool empty)
{
    if (projection->external_text_bytes) return empty;
    if (projection->page_count) return empty==(projection->page_status!=MD_DOCUMENT_PAGE_READABLE);
    if (md_document_projection_unreadable(projection)) return empty;
    return !empty || (projection->page_number && !projection->ocr.count);
}

/* Canonical attachment layout: header, original, then length-prefixed page
   projection metadata and terminated UTF-8 text in page order. */
enum { PDF_BUNDLE_HEADER=12, PDF_BUNDLE_FRAME=8, PDF_BUNDLE_METADATA=2048, PDF_BUNDLE_INPUT=256000 };

static size_t pdf_read_size(const unsigned char *data)
{
    size_t value=0;
    for (size_t i=0;i<4;++i) value=(value<<8u)|data[i];
    return value;
}

static void pdf_write_size(unsigned char *out,size_t value)
{
    for (size_t i=4;i>0;--i) { out[i-1u]=(unsigned char)value; value>>=8u; }
}

bool md_pdf_bundle_page(const MdPdfBundle *bundle,size_t index,MdPdfPage *page)
{
    if (!bundle || !page || !bundle->data || index>=bundle->count || index>=MD_DOCUMENT_PDF_PAGES)
        return false;
    size_t offset=bundle->offsets[index];
    if (offset>bundle->size || bundle->size-offset<PDF_BUNDLE_FRAME) return false;
    size_t metadata=pdf_read_size(bundle->data+offset), bytes=pdf_read_size(bundle->data+offset+4);
    offset+=PDF_BUNDLE_FRAME;
    if (!metadata || metadata>PDF_BUNDLE_METADATA || metadata>bundle->size-offset) return false;
    const char *projection=(const char *)bundle->data+offset;
    offset+=metadata;
    if (bytes>=bundle->size-offset || bytes>MD_PDF_TEXT_LIMIT) return false;
    const char *text=(const char *)bundle->data+offset;
    if (text[bytes] || (bytes && !md_document_text_valid(text,bytes,true))) return false;
    MdJson json;
    MdDocumentProjection view;
    if (!md_json_parse(&json,projection,metadata) || !md_document_projection_read(&json,0,&view) ||
        view.part || view.external_text_bytes || (!view.page_number && !md_document_projection_unreadable(&view)) ||
        strcmp(view.sha256,bundle->sha256) || !projection_content_matches(&view,bytes==0) ||
        (view.ocr.count && view.ocr.line[view.ocr.count-1u].end!=bytes) ||
        (view.page_count ? view.page_count!=bundle->count || view.page_number!=index+1u : bundle->count!=1u))
        return false;
    view.sha256=bundle->sha256;
    *page=(MdPdfPage){text,bytes,view};
    return true;
}

void md_pdf_page_externalize(MdPdfPage *page)
{
    if (page && page->text && page->bytes>MD_DOCUMENT_LIMIT) {
        page->projection.external_text_bytes=page->bytes;
        page->text="";
        page->bytes=0;
    }
}

bool md_pdf_bundle_read(const void *data,size_t bytes,MdPdfBundle *out)
{
    if (!data || !out || bytes<PDF_BUNDLE_HEADER || bytes>MD_STRUCTURED_REPORT_LIMIT ||
        memcmp(data,"PDF1",4)) return false;
    const unsigned char *encoded=data;
    size_t raw=pdf_read_size(encoded+4), pages=pdf_read_size(encoded+8);
    if (!raw || raw>PDF_BUNDLE_INPUT || raw>bytes-PDF_BUNDLE_HEADER || !pages || pages>MD_DOCUMENT_PDF_PAGES)
        return false;
    *out=(MdPdfBundle){.original=encoded+PDF_BUNDLE_HEADER,.original_size=raw,.count=pages,.data=data,.size=bytes};
    if (!md_artifact_sha256(out->original,raw,out->sha256)) return false;
    size_t offset=PDF_BUNDLE_HEADER+raw, total=0;
    for (size_t i=0;i<pages;++i) {
        out->offsets[i]=offset;
        MdPdfPage page;
        if (!md_pdf_bundle_page(out,i,&page) || page.bytes>MD_PDF_TEXT_LIMIT-total ||
            (page.projection.page_status!=MD_DOCUMENT_PAGE_INVALID &&
             (raw<5u || memcmp(out->original,"%PDF-",5)))) return false;
        total+=page.bytes;
        offset+=PDF_BUNDLE_FRAME+pdf_read_size(encoded+offset)+page.bytes+1u;
    }
    return offset==bytes;
}

bool md_pdf_bundle_pack(const void *original,size_t bytes,const MdPdfPage *pages,size_t count,
                        MdBinaryOutput *output)
{
    if (!original || !bytes || bytes>PDF_BUNDLE_INPUT || !output || !pages || !count ||
        count>MD_DOCUMENT_PDF_PAGES) return false;
    size_t capacity=PDF_BUNDLE_HEADER+bytes+count*(PDF_BUNDLE_FRAME+PDF_BUNDLE_METADATA+1u), total=0;
    for (size_t i=0;i<count;++i) {
        const MdPdfPage *page=&pages[i];
        if (!page->text || !page->projection.sha256 || page->projection.ocr.count>MD_OCR_LINES ||
            page->projection.external_text_bytes || page->bytes>MD_PDF_TEXT_LIMIT-total ||
            (!page->projection.page_number && !md_document_projection_unreadable(&page->projection))) return false;
        total+=page->bytes;
    }
    unsigned char *data=malloc(capacity+total);
    if (!data) return false;
    memcpy(data,"PDF1",4);
    pdf_write_size(data+4,bytes);
    pdf_write_size(data+8,count);
    memcpy(data+PDF_BUNDLE_HEADER,original,bytes);
    size_t offset=PDF_BUNDLE_HEADER+bytes;
    for (size_t i=0;i<count;++i) {
        const MdPdfPage *page=&pages[i];
        MdWriter writer={(char *)data+offset+PDF_BUNDLE_FRAME,0,PDF_BUNDLE_METADATA,true};
        md_document_projection_write(&writer,&page->projection);
        if (!writer.ok) { free(data); return false; }
        pdf_write_size(data+offset,writer.len);
        pdf_write_size(data+offset+4,page->bytes);
        offset+=PDF_BUNDLE_FRAME+writer.len;
        memcpy(data+offset,page->text,page->bytes);
        data[offset+page->bytes]='\0';
        offset+=page->bytes+1u;
    }
    MdPdfBundle check;
    if (!md_pdf_bundle_read(data,offset,&check)) { free(data); return false; }
    *output=(MdBinaryOutput){data,offset};
    return true;
}

bool md_document_read(const MdJson *j, MdDocumentView *d) {
    int body = md_json_get(j,0,"本体"), doc = md_json_get(j,body,"資料");
    bool web = equals(j,body,"情報源区分","外部取得");
    if (!equals(j,0,"種別","根拠") || (!web && !equals(j,body,"情報源区分","資料入力")) ||
        !equals(j,body,"認識種別","資料記載") || fields(j,body) != (web ? 4u : 3u)) return false;
    int source = md_json_get(j,doc,"出所");
    int confidence = md_json_get(j,doc,"信頼度");
    d->has_confidence=confidence>=0;
    d->confidence=0;
    d->projection = md_json_get(j,doc,"資料構造");
    MdDocumentProjection projection = {0};
    if (d->projection >= 0 && (web || !md_document_projection_read(j,d->projection,&projection)))
        return false;
    d->external_text_bytes=projection.external_text_bytes;
    d->page_number=projection.page_number;
    d->label = string_value(j,md_json_get(j,doc,"名称"));
    int content=md_json_get(j,doc,"本文");
    d->text=content>=0 && j->nodes[content].kind==MD_JSON_STRING ? &j->nodes[content] : NULL;
    bool empty=d->text && !d->text->text_len;
    if (!projection_content_matches(&projection,empty)) return false;
    d->source = string_value(j,source);
    if (d->projection >= 0 && projection.ocr.count) {
        if (!d->text) return false;
        for (size_t i=0;i<projection.ocr.count;++i) {
            MdOcrLine *line = &projection.ocr.line[i];
            if (line->end > d->text->text_len || (line->begin && d->text->text[line->begin-1u] != '\n') ||
                memchr(d->text->text+line->begin,'\n',line->end-line->begin) ||
                (i+1u == projection.ocr.count && line->end != d->text->text_len)) return false;
        }
    }
    const MdJsonNode *media = string_value(j,md_json_get(j,doc,"媒体"));
    d->csv=!web && d->projection<0 && d->label && md_document_csv_name(d->label->text) &&
           equals(j,doc,"媒体","text/csv");
    return fields(j,doc) == 3u+(source >= 0 ? 1u : 0u)+(d->projection >= 0 ? 1u : 0u)+
                               (d->has_confidence ? 1u : 0u) &&
           (d->csv || equals(j,doc,"媒体","text/plain") || (web && media && md_web_media_supported(media->text))) &&
           (source < 0 || d->source) && valid_view(d,empty,!web && d->projection<0,
                                                   web ? MD_WEB_URL_LIMIT : MD_DOCUMENT_SOURCE_LIMIT) &&
           (!d->has_confidence || (!web && !d->csv && d->projection<0 && d->source &&
                                    !md_document_csv_name(d->label->text) &&
                                    md_document_confidence_node(j,confidence,&d->confidence)));
}

bool md_document_encode_with_confidence(const MdScope *scope, size_t turn, const char *label, const char *source,
                                        const char *text, size_t n, const MdDocumentProjection *projection,
                                        bool csv, const unsigned *confidence, char wire[MD_WIRE_CAP]) {
    size_t label_n = label ? strlen(label) : 0, source_n = source ? strlen(source) : 0;
    bool empty=text && !n && !text[0];
    if (!safe_text(label,label_n,MD_DOCUMENT_LABEL_LIMIT,false) ||
        (source && !safe_text(source,source_n,MD_DOCUMENT_SOURCE_LIMIT,false)) ||
        (projection && !projection_content_matches(projection,empty)) ||
        (confidence && (!source || projection || csv || md_document_csv_name(label) ||
                        *confidence>MD_DOCUMENT_CONFIDENCE_MAX)) ||
        (csv ? (projection || !md_document_csv_name(label) || n>MD_DOCUMENT_LIMIT ||
                !md_document_csv_text(text,n)) :
               ((!empty || !projection) && !document_body_text(text,n,!projection)))) return false;
    char id[MD_ID_LIMIT+1];
    if (!md_make_id(id,"evidence",turn)) return false;
    MdWriter w = {wire,0,MD_WIRE_CAP,true};
    md_record_start(&w,"根拠",id,scope);
    md_write(&w,"\"本体\":{\"情報源区分\":\"資料入力\",\"認識種別\":\"資料記載\",\"資料\":{\"名称\":");
    md_quote_n(&w,label,label_n);
    md_write(&w,csv ? ",\"媒体\":\"text/csv\"" : ",\"媒体\":\"text/plain\"");
    if (source) {
        md_write(&w,",\"出所\":");
        md_quote_n(&w,source,source_n);
    }
    if (confidence) {
        md_write(&w,",\"信頼度\":");
        md_document_confidence_write(&w,*confidence);
    }
    if (projection) {
        if ((!projection->part && !projection->page_number && !projection->ocr.count &&
             !md_document_projection_unreadable(projection)) ||
            !projection->sha256 || projection->ocr.count>MD_OCR_LINES) return false;
        md_write(&w,",\"資料構造\":");
        md_document_projection_write(&w,projection);
    }
    md_write(&w,",\"本文\":");
    md_quote_n(&w,text,n);
    md_write(&w,"}}}");
    return w.ok;
}

bool md_document_encode(const MdScope *scope, size_t turn, const char *label, const char *source,
                        const char *text, size_t n, const MdDocumentProjection *projection, bool csv,
                        char wire[MD_WIRE_CAP]) {
    return md_document_encode_with_confidence(scope,turn,label,source,text,n,projection,csv,NULL,wire);
}

bool md_document_encode_web(const MdScope *scope, size_t turn, const char *id,
                             const char *host, const MdWebObservation *observation, bool rich,
                             const char *candidate_published, const char *candidate_listing_action,
                             size_t candidate_number,
                             char wire[MD_WIRE_CAP]) {
    const MdWebResult *web = &observation->response;
    const MdWebContent *content = &observation->content;
    const char *text = rich ? content->text : web->body;
    size_t size = rich ? content->text_size : web->body_size;
    if (observation->interpreted != MD_WEB_OK || !safe_text(text,size,MD_DOCUMENT_LIMIT,true))
        return false;
    char evidence[MD_ID_LIMIT+1];
    if (!md_make_id(evidence,"evidence",turn)) return false;
    const bool selected=candidate_listing_action && candidate_listing_action[0];
    if (selected!=(candidate_number!=0) ||
        (selected && strlen(candidate_listing_action)>MD_ID_LIMIT)) return false;
    MdWriter w = {wire,0,MD_WIRE_CAP,true};
    md_record_start(&w,"根拠",evidence,scope);
    md_write(&w,"\"本体\":{\"情報源区分\":\"外部取得\",\"認識種別\":\"資料記載\",\"取得\":{\"作用ID\":");
    md_quote_n(&w,id,strlen(id));
    md_write(&w,",\"取得時点\":");
    md_quote_n(&w,web->retrieved_at,strlen(web->retrieved_at));
    md_write(&w,",\"内容SHA256\":");
    md_quote_n(&w,web->content_sha256,strlen(web->content_sha256));
    if (selected) {
        char number[3u*sizeof(size_t)+1u];
        int n=snprintf(number,sizeof(number),"%zu",candidate_number);
        if (n<0 || (size_t)n>=sizeof(number)) return false;
        md_write(&w,",\"候補一覧作用ID\":");
        md_quote_n(&w,candidate_listing_action,strlen(candidate_listing_action));
        md_write(&w,",\"候補番号\":");
        md_write_n(&w,number,(size_t)n);
    }
    if (rich && content->span_count) {
        md_write(&w,",\"原典対応\":");
        md_web_write_spans(&w,content);
    }
    const bool use_candidate_time=rich && !content->published[0] &&
                                  candidate_published && candidate_published[0];
    const char *published=content->published[0] ? content->published :
                          use_candidate_time ? candidate_published : NULL;
    if (use_candidate_time &&
        (!candidate_listing_action || !*candidate_listing_action ||
         strlen(candidate_listing_action)>MD_ID_LIMIT || !md_web_stamp_valid(candidate_published)))
        return false;
    if (rich && published) {
        md_write(&w,",\"情報時点\":");
        md_quote_n(&w,published,strlen(published));
        if (use_candidate_time) {
            md_write(&w,",\"情報時点根拠作用ID\":");
            md_quote_n(&w,candidate_listing_action,strlen(candidate_listing_action));
        }
    }
    if (rich && content->version[0]) {
        md_write(&w,",\"資料版\":");
        md_quote_n(&w,content->version,strlen(content->version));
    }
    md_write(&w,"},\"資料\":{\"名称\":");
    md_quote_n(&w,host,strlen(host));
    md_write(&w,",\"媒体\":");
    md_quote_n(&w,web->media_type,strlen(web->media_type));
    md_write(&w,",\"出所\":");
    md_quote_n(&w,web->final_url,strlen(web->final_url));
    md_write(&w,",\"本文\":");
    md_quote_n(&w,text,size);
    md_write(&w,"}}}");
    return w.ok;
}

const char md_document_report_name[]="document-relation.jsonl";
const char md_document_search_report_name[]="document-search.jsonl";

static int report_relation(const MdJson *decision)
{
    return md_json_get(decision,md_json_get(decision,0,"本体"),"資料横断");
}

static const struct { const char *label,*reason; bool adopted; } document_outcomes[]={
    {"支持","RELATION_DOCUMENT_SUPPORTED",true},
    {"反証","RELATION_DOCUMENT_REFUTED",true},
    {"資料別","RELATION_DOCUMENT_COLLECTION_EVALUATED",true},
    {"未確定","RELATION_DOCUMENT_UNRESOLVED",false},
    {"矛盾","RELATION_DOCUMENT_CONFLICT",false},
};

size_t md_document_output_limit(const MdJson *decision,int root,int descriptor)
{
    if (!decision || descriptor<0) return MD_BINARY_OUTPUT_LIMIT;
    int body=md_json_get(decision,root,"本体");
    if (equals(decision,descriptor,"名称",MD_DOCUMENT_FIELD_REPORT) &&
        equals(decision,body,"理由","DOCUMENT_FIELDS_COMPARED")) return MD_STRUCTURED_REPORT_LIMIT;
    if (!equals(decision,descriptor,"名称",md_document_report_name)) return MD_BINARY_OUTPUT_LIMIT;
    int relation=md_json_get(decision,body,"資料横断");
    for (size_t i=0;i<sizeof document_outcomes/sizeof *document_outcomes;++i)
        if (equals(decision,relation,"判定",document_outcomes[i].label) &&
            equals(decision,body,"理由",document_outcomes[i].reason)) return MD_STRUCTURED_REPORT_LIMIT;
    return MD_BINARY_OUTPUT_LIMIT;
}

static const MdRecorded *report_prior_record(const MdRecorded *records,size_t turn,
                                              const MdJsonNode *id,size_t *found)
{
    if (!id || !md_identifier(id->text,id->text_len)) return NULL;
    for (size_t i=0;i+1u<turn;++i)
        if (!strcmp(records[i].id,id->text)) {
            *found=i+1u;
            return &records[i];
        }
    return NULL;
}

static bool report_judgment(const MdScope *scope,const MdJson *decision,size_t turn,
                            const MdRecorded *record,char id[MD_ID_LIMIT+1])
{
    int origin=md_json_get(decision,0,"範囲");
    if (!md_make_id(id,"judgment",turn)) return false;
    return equals(decision,0,"種別","判断") && equals(decision,0,"識別",id) &&
           equals(decision,origin,"主体",scope->actor) &&
           equals(decision,origin,"会話",scope->conversation) &&
           (!record || (record->kind==MD_SAVE_JUDGMENT && !record->cancelled &&
            !record->replacement_turn && !strcmp(record->id,id)));
}

static bool report_dependency(const MdRecorded *records,size_t turn,const MdJson *decision,
                              const char *owner)
{
    int deps=md_json_get(decision,0,"依存");
    if (deps<0 || decision->nodes[deps].kind!=MD_JSON_ARRAY) return false;
    bool found=false;
    for (int item=decision->nodes[deps].child;item>=0;item=decision->nodes[item].next) {
        if (owner) {
            if (equals(decision,item,"役割","判断") && equals(decision,item,"対象ID",owner)) return true;
        } else if (equals(decision,item,"役割","根拠")) {
            const MdJsonNode *id=string_value(decision,md_json_get(decision,item,"対象ID"));
            size_t source_turn;
            const MdRecorded *source=report_prior_record(records,turn,id,&source_turn);
            if (!source || source->kind!=MD_SAVE_EVIDENCE || !source->active ||
                source->cancelled || source->replacement_turn) return false;
            found=true;
        }
    }
    return found;
}

static bool report_original(const MdRecorded *records,size_t turn,const MdJson *decision,
                            int relation,bool active)
{
    int body=md_json_get(decision,0,"本体");
    if (md_json_get(decision,relation,"資料説明元")>=0 ||
        !report_dependency(records,turn,decision,NULL)) return false;

    for (size_t i=0;i<sizeof document_outcomes/sizeof *document_outcomes;++i) {
        if (!equals(decision,relation,"判定",document_outcomes[i].label) ||
            !equals(decision,body,"理由",document_outcomes[i].reason)) continue;
        if (document_outcomes[i].adopted)
            return active && equals(decision,body,"状態","回答確定") && equals(decision,body,"採否","採用");
        return equals(decision,body,"状態","確認待ち") && equals(decision,body,"採否","未確定");
    }
    return false;
}

static bool report_descriptor(const MdJson *decision,int descriptor,const char *size,const char *digest)
{
    int bytes=md_json_get(decision,descriptor,"バイト数");
    return fields(decision,descriptor)==3u && equals(decision,descriptor,"名称",md_document_report_name) &&
           bytes>=0 && decision->nodes[bytes].kind==MD_JSON_NUMBER &&
           !strcmp(decision->nodes[bytes].text,size) && equals(decision,descriptor,"SHA256",digest);
}

static bool report_payload(const void *data,size_t size,size_t limit,const char *owner,
                           char bytes[32],char digest[65])
{
    if (!data || size>limit) return false;
    char prefix[MD_ID_LIMIT+64];
    int lead=snprintf(prefix,sizeof prefix,"{\"版\":1,\"判断ID\":\"%s\",\"資料横断\":{",owner);
    int count=snprintf(bytes,32,"%zu",size);
    const char *payload=data;
    return lead>0 && (size_t)lead<sizeof prefix && count>0 && count<32 && size>(size_t)lead+2u &&
           !memcmp(payload,prefix,(size_t)lead) && !memcmp(payload+size-3u,"}}\n",3u) &&
           md_artifact_sha256(data,size,digest);
}

bool md_document_report_resolve(const MdScope *scope,const MdRecorded *records,size_t count,
                                size_t turn,const MdJson *decision,const MdBinaryOutput *fresh,
                                bool fresh_active,MdDocumentReport *out)
{
    if (!out) return false;
    *out=(MdDocumentReport){0};
    if (!scope || !decision || !turn || count>MD_MAX_TURNS || (count && !records)) return false;
    int relation=report_relation(decision);
    int descriptor=md_json_get(decision,relation,"記録出力");
    int reference=md_json_get(decision,relation,"資料説明元");
    if (descriptor<0) return reference<0;
    if (fresh ? turn!=count+1u : turn>count) return false;

    char id[MD_ID_LIMIT+1];
    const MdRecorded *current=fresh ? NULL : &records[turn-1u];
    bool active=current ? current->active : fresh_active;
    if (!report_judgment(scope,decision,turn,current,id)) return false;

    const MdJson *original=decision;
    int original_relation=relation, original_descriptor=descriptor;
    const MdRecorded *owner=current;
    size_t original_turn=turn;
    MdJson saved;
    if (reference>=0) {
        int body=md_json_get(decision,0,"本体");
        if (!active || (fresh && (fresh->data || fresh->size)) ||
            !equals(decision,body,"状態","回答確定") || !equals(decision,body,"採否","採用") ||
            (!equals(decision,body,"理由","CHAT_EXPLANATION_READY") &&
             !equals(decision,body,"理由","CHAT_REDISPLAYED"))) return false;
        const MdJsonNode *target=string_value(decision,reference);
        owner=report_prior_record(records,turn,target,&original_turn);
        const char *wire=owner ? md_record_wire(owner) : NULL;
        if (!owner || !report_dependency(records,turn,decision,owner->id) || !wire ||
            !md_json_parse(&saved,wire,strlen(wire)) ||
            !report_judgment(scope,&saved,original_turn,owner,id)) return false;
        original=&saved;
        original_relation=report_relation(original);
        original_descriptor=md_json_get(original,original_relation,"記録出力");
        const MdJsonNode *label=string_value(original,md_json_get(original,original_relation,"判定"));
        if (!label || !equals(decision,relation,"判定",label->text)) return false;
        active=owner->active;
    }

    const void *data=owner ? owner->binary : fresh->data;
    size_t size=owner ? owner->binary_size : fresh->size;
    size_t limit=md_document_output_limit(original,0,original_descriptor);
    char bytes[32],digest[65];
    if (!report_original(records,original_turn,original,original_relation,active) ||
        !report_payload(data,size,limit,id,bytes,digest) ||
        !report_descriptor(original,original_descriptor,bytes,digest) ||
        (reference>=0 && !report_descriptor(decision,descriptor,bytes,digest))) return false;
    *out=(MdDocumentReport){data,size,owner};
    return true;
}

int md_decision_binary_descriptor(const MdJson *decision,int root)
{
    int body=md_json_get(decision,root,"本体");
    int blocks=md_json_get(decision,body,"成果ブロック");
    if (blocks<0 || decision->nodes[blocks].kind!=MD_JSON_ARRAY) return -1;
    return md_json_get(decision,md_json_get(decision,decision->nodes[blocks].child,"値"),"記録出力");
}

bool md_compound_report_size(const MdJson *decision,int leaf,size_t *size)
{
    *size=0;
    int descriptor=md_decision_binary_descriptor(decision,leaf);
    if (descriptor<0) return true;
    int bytes=md_json_get(decision,descriptor,"バイト数");
    if (bytes<0 || decision->nodes[bytes].kind!=MD_JSON_NUMBER ||
        !string_value(decision,md_json_get(decision,descriptor,"名称"))) return false;
    const char *digits=decision->nodes[bytes].text;
    size_t limit=md_document_output_limit(decision,leaf,descriptor);
    size_t length=0;
    if (*digits=='0') return false;
    for (;*digits;++digits) {
        if (*digits<'0' || *digits>'9') return false;
        size_t digit=(size_t)(*digits-'0');
        if (length>(limit-digit)/10u) return false;
        length=length*10u+digit;
    }
    *size=length;
    return length!=0;
}

/* The ordered leaf descriptors provide the framing for one journal blob. */
bool md_compound_reports(const MdJson *decision,int root,const void *data,size_t size,
                         MdReportView views[MD_COMPOUND_LIMIT])
{
    int parts=md_judgment_parts(decision,root);
    const MdJsonNode *parent=string_value(decision,md_json_get(decision,root,"識別"));
    if (views) memset(views,0,sizeof(*views)*MD_COMPOUND_LIMIT);
    if (parts<0 || !parent || ((data!=NULL)!=(size!=0u)) || size>MD_STRUCTURED_REPORT_LIMIT) return false;
    size_t offset=0,slot=0;
    for (int item=decision->nodes[parts].child;item>=0;item=decision->nodes[item].next,++slot) {
        int leaf=md_json_get(decision,item,"判断");
        size_t length;
        if (slot>=MD_COMPOUND_LIMIT || leaf<0 || !md_compound_report_size(decision,leaf,&length) ||
            length>size-offset) return false;
        if (!length) continue;
        const MdJsonNode *id=string_value(decision,md_json_get(decision,leaf,"識別"));
        const MdJsonNode *name=string_value(decision,md_json_get(decision,item,"部分ID"));
        const char *entry=(const char *)data+offset;
        int descriptor=md_decision_binary_descriptor(decision,leaf);
        char digest[65];
        if (!name || !id || id->text_len!=parent->text_len+1u+name->text_len ||
            memcmp(id->text,parent->text,parent->text_len) || id->text[parent->text_len]!='.' ||
            memcmp(id->text+parent->text_len+1u,name->text,name->text_len) ||
            !md_artifact_sha256(entry,length,digest) || !equals(decision,descriptor,"SHA256",digest)) return false;
        if (views) views[slot]=(MdReportView){entry,length};
        offset+=length;
    }
    return slot>=2u && offset==size;
}
