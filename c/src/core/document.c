#include "document.h"

#include <stdio.h>
#include <string.h>

static const MdJsonNode *string_value(const MdJson *j, int i) {
    if (i < 0 || j->nodes[i].kind != MD_JSON_STRING || !j->nodes[i].text_len) return NULL;
    return &j->nodes[i];
}

static bool equals(const MdJson *j, int obj, const char *key, const char *value) {
    const MdJsonNode *node = string_value(j,md_json_get(j,obj,key));
    return node && node->text_len == strlen(value) && !memcmp(node->text,value,node->text_len);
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

static bool field_line(const char *s, size_t begin, size_t end, const char *label,
                       size_t length, MdFieldWitness *hit)
{
    size_t at=begin, stop=end;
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
    const char *wrapper=NULL;
    if (consume_field(s,&at,stop,"**")) wrapper="**";
    else if (consume_field(s,&at,stop,"__")) wrapper="__";
    if (length>stop-at || memcmp(s+at,label,length)) return false;
    at+=length;
    if (wrapper && !consume_field(s,&at,stop,wrapper)) return false;
    trim_field(s,&at,&stop);
    if (!consume_field(s,&at,stop,":") && !consume_field(s,&at,stop,"：")) {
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

void md_document_field(const char *text,size_t bytes,const char *label,size_t length,
                       MdFieldObservation *out)
{
    memset(out,0,sizeof *out);
    bool have_value=false;
    MdFieldWitness first={0};
    for (size_t start=0, line=1;start<bytes;++line) {
        size_t end=start;
        while (end<bytes && text[end]!='\r' && text[end]!='\n') ++end;
        MdFieldWitness item={line,start,end,0,0};
        if (field_line(text,start,end,label,length,&item)) {
            bool gap=item.value_end==item.value_begin;
            size_t width=item.value_end-item.value_begin;
            bool differs=!gap && have_value && (width!=first.value_end-first.value_begin ||
                            memcmp(text+first.value_begin,text+item.value_begin,width));
            bool important=(gap && !out->gaps) || (differs && !out->conflict) || (!gap && !have_value);
            if (!gap && !have_value) {first=item;have_value=true;}
            if (out->shown<MD_REVIEW_WITNESSES) out->witness[out->shown++]=item;
            else if (important) out->witness[MD_REVIEW_WITNESSES-1]=item;
            ++out->matched;
            if (gap) ++out->gaps;
            out->conflict|=differs;
        }
        start=end;
        if (start<bytes && text[start]=='\r') ++start;
        if (start<bytes && text[start]=='\n') ++start;
    }
}

static bool valid_view(const MdDocumentView *d,bool empty_page) {
    return d->label && safe_text(d->label->text,d->label->text_len,MD_DOCUMENT_LABEL_LIMIT,false) &&
           (!d->source || safe_text(d->source->text,d->source->text_len,MD_DOCUMENT_SOURCE_LIMIT,false)) &&
           d->text && (empty_page || safe_text(d->text->text,d->text->text_len,MD_DOCUMENT_LIMIT,true));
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

bool md_document_projection_read(const MdJson *j, int node, MdDocumentProjection *out)
{
    const MdJsonNode *part = string_value(j,md_json_get(j,node,"シート"));
    const MdJsonNode *sha = string_value(j,md_json_get(j,node,"内容SHA256"));
    bool pdf = equals(j,node,"形式","PDF");
    bool ocr = equals(j,node,"形式","PDF-OCR") || equals(j,node,"形式","IMAGE-OCR");
    bool ocr_page = equals(j,node,"形式","PDF-OCR");
    bool xlsx = equals(j,node,"形式","XLSX");
    if (!(pdf || ocr || xlsx) || fields(j,node) != (ocr ? (ocr_page ? 6u : 5u) : pdf ? 3u : 7u) ||
        (xlsx && (!part || !safe_text(part->text,part->text_len,MD_DOCUMENT_LABEL_LIMIT,false))) ||
        !sha || sha->text_len != 64u) return false;
    for (size_t i = 0; i < sha->text_len; ++i) {
        char c = sha->text[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    *out = (MdDocumentProjection){.sha256=sha->text};
    if (ocr && !read_ocr_layout(j,node,&out->ocr)) return false;
    if (ocr && !ocr_page) return true;
    if (pdf || ocr_page) return positive_index(j,md_json_get(j,node,"ページ"),64u,&out->page_number);
    const char *const anchors[] = {"開始行","開始列","終了行","終了列"};
    size_t *const positions[] = {&out->first_row,&out->first_column,&out->last_row,&out->last_column};
    for (size_t i = 0; i < 4u; ++i)
        if (!positive_index(j,md_json_get(j,node,anchors[i]),i % 2u ? 16384u : 1048576u,
                            positions[i])) return false;
    if (out->last_row < out->first_row || out->last_column < out->first_column) return false;
    out->part = part->text;
    return true;
}

void md_document_projection_write(MdWriter *w, const MdDocumentProjection *p)
{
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
        md_write(w,"}");
        return;
    }
    if (p->page_number) {
        char page[88];
        int n = snprintf(page,sizeof page,"{\"形式\":\"PDF\",\"ページ\":%zu,\"内容SHA256\":",p->page_number);
        if (n <= 0 || (size_t)n >= sizeof page) { w->ok = false; return; }
        md_write(w,page);
        md_quote_n(w,p->sha256,strlen(p->sha256));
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
    md_write(w,"}");
}

bool md_document_read(const MdJson *j, MdDocumentView *d) {
    int body = md_json_get(j,0,"本体"), doc = md_json_get(j,body,"資料");
    bool web = equals(j,body,"情報源区分","外部取得");
    if (!equals(j,0,"種別","根拠") || (!web && !equals(j,body,"情報源区分","資料入力")) ||
        !equals(j,body,"認識種別","資料記載") || fields(j,body) != (web ? 4u : 3u)) return false;
    int source = md_json_get(j,doc,"出所");
    d->projection = md_json_get(j,doc,"資料構造");
    MdDocumentProjection projection = {0};
    if (d->projection >= 0 && (web || !md_document_projection_read(j,d->projection,&projection)))
        return false;
    d->label = string_value(j,md_json_get(j,doc,"名称"));
    int content=md_json_get(j,doc,"本文");
    bool empty_page=projection.page_number && !projection.ocr.count &&
        content>=0 && j->nodes[content].kind==MD_JSON_STRING && !j->nodes[content].text_len;
    d->text=empty_page ? &j->nodes[content] : string_value(j,content);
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
    return fields(j,doc) == 3u+(source >= 0 ? 1u : 0u)+(d->projection >= 0 ? 1u : 0u) &&
           (equals(j,doc,"媒体","text/plain") || (web && media && md_web_media_supported(media->text))) &&
           (source < 0 || d->source) && valid_view(d,empty_page);
}

bool md_document_encode(const MdScope *scope, size_t turn, const char *label, const char *source,
                        const char *text, size_t n, const MdDocumentProjection *projection,
                        char wire[MD_WIRE_CAP]) {
    size_t label_n = label ? strlen(label) : 0, source_n = source ? strlen(source) : 0;
    bool empty_page=projection && projection->page_number && !projection->ocr.count &&
        text && !n && !text[0];
    if (!safe_text(label,label_n,MD_DOCUMENT_LABEL_LIMIT,false) ||
        (source && !safe_text(source,source_n,MD_DOCUMENT_SOURCE_LIMIT,false)) ||
        (!empty_page && !safe_text(text,n,MD_DOCUMENT_LIMIT,true))) return false;
    char id[MD_ID_LIMIT+1];
    if (!md_make_id(id,"evidence",turn)) return false;
    MdWriter w = {wire,0,MD_WIRE_CAP,true};
    md_record_start(&w,"根拠",id,scope);
    md_write(&w,"\"本体\":{\"情報源区分\":\"資料入力\",\"認識種別\":\"資料記載\",\"資料\":{\"名称\":");
    md_quote_n(&w,label,label_n);
    md_write(&w,",\"媒体\":\"text/plain\"");
    if (source) {
        md_write(&w,",\"出所\":");
        md_quote_n(&w,source,source_n);
    }
    if (projection) {
        if ((!projection->part && !projection->page_number && !projection->ocr.count) || !projection->sha256 || projection->ocr.count > MD_OCR_LINES) return false;
        md_write(&w,",\"資料構造\":");
        md_document_projection_write(&w,projection);
    }
    md_write(&w,",\"本文\":");
    md_quote_n(&w,text,n);
    md_write(&w,"}}}");
    return w.ok;
}

bool md_document_encode_web(const MdScope *scope, size_t turn, const char *id,
                             const char *host, const MdWebObservation *observation, bool rich,
                             char wire[MD_WIRE_CAP]) {
    const MdWebResult *web = &observation->response;
    const MdWebContent *content = &observation->content;
    const char *text = rich ? content->text : web->body;
    size_t size = rich ? content->text_size : web->body_size;
    if (observation->interpreted != MD_WEB_OK || !safe_text(text,size,MD_DOCUMENT_LIMIT,true))
        return false;
    char evidence[MD_ID_LIMIT+1];
    if (!md_make_id(evidence,"evidence",turn)) return false;
    MdWriter w = {wire,0,MD_WIRE_CAP,true};
    md_record_start(&w,"根拠",evidence,scope);
    md_write(&w,"\"本体\":{\"情報源区分\":\"外部取得\",\"認識種別\":\"資料記載\",\"取得\":{\"作用ID\":");
    md_quote_n(&w,id,strlen(id));
    md_write(&w,",\"取得時点\":");
    md_quote_n(&w,web->retrieved_at,strlen(web->retrieved_at));
    md_write(&w,",\"内容SHA256\":");
    md_quote_n(&w,web->content_sha256,strlen(web->content_sha256));
    if (rich && content->span_count) {
        md_write(&w,",\"原典対応\":");
        md_web_write_spans(&w,content);
    }
    if (rich && content->published[0]) {
        md_write(&w,",\"情報時点\":");
        md_quote_n(&w,content->published,strlen(content->published));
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

