#include "relation_document.h"
#include "relation.h"
#include "../common/artifact.h"
#include "language.h"

#include <string.h>

enum { FIELD_LIMIT = 64, DOCUMENT_LIMIT = 16000, PASSAGE_LIMIT = 64,
       GROUP_LIMIT = 32, FORMULA_LIMIT = 4096, FORMULA_DEPTH = 12,
       ROLE_LIMIT = 4, HEAD_LIMIT = 8, LABEL_LIMIT = 80,
       UNBOUND_SUBJECT = MD_REL_DOC_LOCAL_NAME_CAP, BOUND_VARIABLE };

typedef struct { const char *text; size_t bytes; } Slice;
typedef struct { Slice names[MD_REL_DOCUMENT_BINDERS]; unsigned count; } Bindings;
typedef struct { size_t offset, width; unsigned tag; } Cut;

typedef enum { NO_CUT, CUT_FOUND, BAD_GROUP } CutStatus;

static Slice section(Slice text, size_t begin, size_t end)
{
    return (Slice){text.text+begin,end-begin};
}

static bool equal(Slice a, Slice b)
{
    return a.bytes==b.bytes && !memcmp(a.text,b.text,a.bytes);
}

static bool starts(Slice text, const char *s)
{
    size_t n=strlen(s);
    return n<=text.bytes && !memcmp(text.text,s,n);
}

static bool remove_prefix(Slice *text, const char *s)
{
    if (!starts(*text,s)) return false;
    *text=section(*text,strlen(s),text->bytes);
    return true;
}

static bool remove_suffix(Slice *text, const char *s)
{
    size_t n=strlen(s);
    if (text->bytes<n || memcmp(text->text+text->bytes-n,s,n)) return false;
    text->bytes-=n;
    return true;
}

static uint32_t codepoint(const char *text, size_t *at)
{
    unsigned char first=(unsigned char)text[(*at)++];
    if (first<0x80u) return first;
    size_t tails=first<0xe0u ? 1u : first<0xf0u ? 2u : 3u;
    uint32_t cp=first&(0x7fu>>(tails+1u));
    while (tails--) cp=(cp<<6u)|((unsigned char)text[(*at)++]&0x3fu);
    return cp;
}

static bool blank(uint32_t cp)
{
    return cp==' ' || cp=='\t' || cp=='\r' || cp=='\n' || cp==0xa0u || cp==0x1680u ||
           (cp>=0x2000u && cp<=0x200au) || cp==0x2028u || cp==0x2029u ||
           cp==0x202fu || cp==0x205fu || cp==0x3000u;
}

static Slice trim(Slice text)
{
    size_t begin=text.bytes,end=text.bytes;
    for (size_t at=0;at<text.bytes;) {
        size_t here=at;
        if (blank(codepoint(text.text,&at))) continue;
        if (begin==text.bytes) begin=here;
        end=at;
    }
    return section(text,begin,end);
}

static bool control(uint32_t cp)
{
    return cp<0x20u || (cp>=0x7fu && cp<=0x9fu) || cp==0xadu || cp==0x61cu ||
           cp==0x180eu || (cp>=0x200bu && cp<=0x200fu) ||
           (cp>=0x2028u && cp<=0x202eu) || (cp>=0x2060u && cp<=0x206fu) ||
           (cp>=0xe000u && cp<=0xf8ffu) || cp==0xfeffu || cp==0xfff9u ||
           cp==0xfffau || cp==0xfffbu || (cp&0xffffu)>=0xfffeu ||
           (cp>=0xe0000u && cp<=0xe007fu);
}

static bool value_valid(Slice text)
{
    if (!text.bytes || !equal(text,trim(text))) return false;
    size_t count=0;
    for (size_t at=0;at<text.bytes;) {
        uint32_t cp=codepoint(text.text,&at);
        if (++count>FIELD_LIMIT || control(cp) || cp==0x300cu || cp==0x300du) return false;
    }
    return true;
}

static bool contains_any(Slice text, const char *const *words, size_t count)
{
    for (size_t at=0;at<text.bytes;) {
        Slice rest=section(text,at,text.bytes);
        for (size_t i=0;i<count;++i) if (starts(rest,words[i])) return true;
        (void)codepoint(text.text,&at);
    }
    return false;
}

static bool ascii_word_byte(unsigned char byte)
{
    return (byte>='a' && byte<='z') || (byte>='A' && byte<='Z') ||
           (byte>='0' && byte<='9') || byte=='_';
}

static bool delimiter_at(Slice text,size_t offset,const char *word)
{
    size_t bytes=strlen(word);
    if (offset>text.bytes || bytes>text.bytes-offset) return false;
    bool english=true;
    for (size_t i=0;i<bytes;++i) {
        unsigned char expected=(unsigned char)word[i], actual=(unsigned char)text.text[offset+i];
        if (expected==' ') {
            if (actual!=' ') return false;
            continue;
        }
        if (!((expected>='a' && expected<='z') || (expected>='A' && expected<='Z'))) {
            english=false;
            break;
        }
        if (actual>='A' && actual<='Z') actual=(unsigned char)(actual-'A'+'a');
        if (expected>='A' && expected<='Z') expected=(unsigned char)(expected-'A'+'a');
        if (actual!=expected) return false;
    }
    if (!english) return starts(section(text,offset,text.bytes),word);
    size_t end=offset+bytes;
    return (!offset || !ascii_word_byte((unsigned char)text.text[offset-1u])) &&
           (end==text.bytes || !ascii_word_byte((unsigned char)text.text[end]));
}

static const char *const formula_equivalence_operators[]={"必要十分","if and only if","↔","<->"};

static bool label_valid(Slice text, bool subject, bool delimited)
{
    if (!text.bytes) return false;
    size_t count=0;
    for (size_t at=0;at<text.bytes;) {
        uint32_t cp=codepoint(text.text,&at);
        if (++count>LABEL_LIMIT || blank(cp) || control(cp) ||
            (cp<0x80u && strchr("()[]{}.,;:\"'!?<>", (int)cp)) ||
            cp==0x3001u || cp==0x3002u || (cp>=0x3008u && cp<=0x3011u) ||
            cp==0xff08u || cp==0xff09u || cp==0xff0cu ||
            cp==0xff1au || cp==0xff1bu || cp==0xff1fu || cp==0xff01u) return false;
    }
    static const char *const operators[] = {
        "なら","場合","とき","かつ","および","または","又は","あるいは","について",
        "可能性","義務として","わけでは","ただし","但し","例外","かもしれ","らしい",
        "はず","予定","推定","おそらく","恐らく","のみ","限り","除く","除き",
        "である","ではない","じゃない","じゃありません","すべての","全ての","一部の","任意の"
    };
    if (contains_any(text,operators,sizeof operators/sizeof *operators) ||
        contains_any(text,formula_equivalence_operators,
                     sizeof formula_equivalence_operators/sizeof *formula_equivalence_operators)) return false;
    if (!subject) return true;
    static const char *const particles[] = {"と","が","は"};
    static const char *const pronouns[] = {"それ","これ","同装置","同対象","彼","彼女","同者",
                                          "あれ","私","わたし","あなた","前者","後者"};
    if (!delimited && contains_any(text,particles,sizeof particles/sizeof *particles)) return false;
    for (size_t i=0;i<sizeof pronouns/sizeof *pronouns;++i)
        if (equal(text,(Slice){pronouns[i],strlen(pronouns[i])})) return false;
    return true;
}

static uint32_t closes(uint32_t cp)
{
    switch (cp) {
    case '(': return ')';
    case '[': return ']';
    case '{': return '}';
    case 0xff08u: return 0xff09u;
    case 0x300cu: return 0x300du;
    case 0x300eu: return 0x300fu;
    default: return 0;
    }
}

static bool closing(uint32_t cp)
{
    return cp==')' || cp==']' || cp=='}' || cp==0xff09u || cp==0x300du || cp==0x300fu;
}

/* Delimiters bind only at the current level. An unmatched group admits
   neither a suffix of the source nor a partly parsed formula. */
static CutStatus cut_at(Slice text, const char *const *words, size_t count, Cut *out)
{
    uint32_t stack[GROUP_LIMIT];
    size_t depth=0;
    for (size_t at=0;at<text.bytes;) {
        size_t here=at;
        uint32_t cp=codepoint(text.text,&at), close=closes(cp);
        if (close) {
            if (depth==GROUP_LIMIT) return BAD_GROUP;
            stack[depth++]=close;
        } else if (closing(cp)) {
            if (!depth || stack[--depth]!=cp) return BAD_GROUP;
        } else if (!depth) {
            for (size_t i=0;i<count;++i) if (delimiter_at(text,here,words[i])) {
                *out=(Cut){here,strlen(words[i]),(unsigned)i};
                return CUT_FOUND;
            }
        }
    }
    return depth ? BAD_GROUP : NO_CUT;
}

static const char *const passage_separators[] = {"。","\r\n","\n","\r","；",";"};

static CutStatus passage(Slice *remaining, Slice *out, Slice *raw)
{
    while (remaining->bytes) {
        Cut cut;
        CutStatus status=cut_at(*remaining,passage_separators,
                                sizeof passage_separators/sizeof *passage_separators,&cut);
        if (status==BAD_GROUP) return status;
        size_t end=status==CUT_FOUND ? cut.offset : remaining->bytes;
        Slice clause=section(*remaining,0,end);
        *out=trim(clause);
        *remaining=section(*remaining,end+(status==CUT_FOUND ? cut.width : 0u),remaining->bytes);
        if (out->bytes) {
            if (raw) *raw=clause;
            return CUT_FOUND;
        }
    }
    return NO_CUT;
}

static MdJsonSpan position(const char *base, Slice text)
{
    size_t begin=(size_t)(text.text-base);
    return (MdJsonSpan){begin,begin+text.bytes};
}

static Slice referenced(const MdRelDocHeader *header, MdJsonSpan span)
{
    return (Slice){header->source+span.begin,span.end-span.begin};
}

static bool quote(Slice *text, Slice *value)
{
    if (!remove_prefix(text,"「")) return false;
    for (size_t at=0;at<text->bytes;) {
        size_t here=at;
        if (codepoint(text->text,&at)!=0x300du) continue;
        *value=section(*text,0,here);
        *text=section(*text,at,text->bytes);
        return value_valid(*value);
    }
    return false;
}

static bool declaration_end(Slice text)
{
    return (remove_prefix(&text,"である") || remove_prefix(&text,"です")) && !text.bytes;
}

static bool scope_field(MdRelDocHeader *header, MdRelDocField *field, Slice value, MdJsonSpan witness)
{
    if (field->witness.end) return equal(referenced(header,field->value),value);
    *field=(MdRelDocField){position(header->source,value),witness};
    return true;
}

static bool sealed_tuple(const Slice *fields,size_t count,char key[65])
{
    char tuple[4u*(FIELD_LIMIT*4u*2u+4u)+2u];
    MdWriter writer={tuple,0,sizeof tuple,true};
    md_write(&writer,"[");
    for (size_t i=0;i<count;++i) {
        if (i) md_write(&writer,",");
        md_quote_n(&writer,fields[i].text,fields[i].bytes);
    }
    md_write(&writer,"]");
    return writer.ok && md_artifact_sha256(tuple,writer.len,key);
}

static void scope_parts(const MdRelDocHeader *header,Slice fields[3])
{
    fields[0]=referenced(header,header->system.value);
    fields[1]=referenced(header,header->time.value);
    fields[2]=referenced(header,header->condition.value);
}

static bool scoped_key(const MdRelDocHeader *header,MdRelDocAlias *alias)
{
    Slice fields[4];
    scope_parts(header,fields);
    fields[3]=referenced(header,alias->id.value);
    return sealed_tuple(fields,4u,alias->key);
}

bool md_rel_doc_scope_key(const MdRelDocHeader *header,char key[65])
{
    if (!header || !header->source || header->local || !key ||
        !header->system.witness.end || !header->time.witness.end || !header->condition.witness.end)
        return false;
    Slice fields[3];
    scope_parts(header,fields);
    return sealed_tuple(fields,3u,key);
}

static bool valid_digest(const char digest[65])
{
    if (!digest) return false;
    for (size_t i=0;i<64u;++i) {
        char ch=digest[i];
        if ((ch<'0' || ch>'9') && (ch<'a' || ch>'f')) return false;
    }
    return !digest[64];
}

bool md_rel_doc_concept_key(const char scope[65],const char *name,size_t bytes,char key[65])
{
    Slice label={name,bytes};
    if (!key || !valid_digest(scope) || !name || !bytes || bytes>FIELD_LIMIT*4u ||
        !md_utf8_valid(name,bytes) || !value_valid(label)) return false;
    const Slice fields[]={{scope,64u},{"概念",strlen("概念")},label};
    return sealed_tuple(fields,sizeof fields/sizeof *fields,key);
}

static MdRelDocStatus add_alias(MdRelDocHeader *header,Slice alias,Slice id,MdJsonSpan witness)
{
    for (size_t i=0;i<header->alias_count;++i) {
        const MdRelDocAlias *known=&header->aliases[i];
        if (equal(referenced(header,known->name),alias))
            return equal(referenced(header,known->id.value),id) ? MD_REL_DOC_OK : MD_REL_DOC_INVALID;
    }
    if (header->alias_count==MD_REL_DOC_ALIAS_LIMIT) return MD_REL_DOC_LIMIT;
    header->aliases[header->alias_count++]=(MdRelDocAlias){.name=position(header->source,alias),
        .id={position(header->source,id),witness}};
    return MD_REL_DOC_OK;
}

static bool exception_lead(Slice text)
{
    return starts(text,"ただし") || starts(text,"但し") || starts(text,"例外") ||
           starts(text,"ただ") || starts(text,"しかし");
}

static const char *const declaration_labels[]={"識別体系","時点","適用条件","対象"};

static bool declaration_like(Slice line)
{
    for (size_t i=0;i<sizeof declaration_labels/sizeof *declaration_labels;++i) {
        Slice tail=line;
        if (!remove_prefix(&tail,declaration_labels[i])) continue;
        tail=trim(tail);
        bool declaration=starts(tail,"：") || starts(tail,":") ||
                         (i!=3u && starts(tail,"は")) || starts(tail,"「");
        if (!declaration) continue;
        /* A temporal premise uses the same initial label as a declaration. */
        Slice time;
        if (i==1u && quote(&tail,&time) && remove_prefix(&tail,"では") &&
            (starts(trim(tail),"(") || starts(trim(tail),"（"))) continue;
        return true;
    }
    return false;
}

/* A broken group may hide a malformed later declaration. Use the same
   passage delimiters to detect a declaration lead in that unread region. */
static bool unread_declaration(Slice rest)
{
    size_t begin=0;
    for (size_t at=0;at<rest.bytes;) {
        Slice tail=section(rest,at,rest.bytes);
        size_t i=0;
        while (i<sizeof passage_separators/sizeof *passage_separators &&
               !starts(tail,passage_separators[i])) ++i;
        if (i==sizeof passage_separators/sizeof *passage_separators) {
            (void)codepoint(rest.text,&at);
            continue;
        }
        if (declaration_like(trim(section(rest,begin,at)))) return true;
        at+=strlen(passage_separators[i]);
        begin=at;
    }
    return declaration_like(trim(section(rest,begin,rest.bytes)));
}

static bool bounded_document(Slice source)
{
    if (source.bytes>DOCUMENT_LIMIT*4u) return false;
    size_t size=0;
    for (size_t at=0;at<source.bytes;) {
        (void)codepoint(source.text,&at);
        if (++size>DOCUMENT_LIMIT) return false;
    }
    return true;
}

static MdRelDocStatus read_document_header(const char *source,size_t bytes,
                                           MdRelDocHeader *out,bool evidence)
{
    if (!out) return MD_REL_DOC_INVALID;
    *out=(MdRelDocHeader){.source=source,.bytes=bytes,.body=bytes};
    if (!source || !bytes || (!evidence && bytes>DOCUMENT_LIMIT*4u) ||
        !md_utf8_valid(source,bytes) || memchr(source,'\0',bytes)) return MD_REL_DOC_INVALID;
    if (!evidence && !bounded_document((Slice){source,bytes})) return MD_REL_DOC_LIMIT;
    MdRelDocField *fields[]={&out->system,&out->time,&out->condition};
    Slice rest={source,bytes}, line, raw;
    size_t count=0;
    bool previous_declaration=false, body=false, declared=false;
    CutStatus status;
    while ((status=passage(&rest,&line,&raw))==CUT_FOUND) {
        ++count;
        if ((!evidence || declared) && count>PASSAGE_LIMIT) return MD_REL_DOC_LIMIT;
        Slice declaration=line;
        MdJsonSpan witness=position(source,line);
        bool alias=remove_prefix(&declaration,"対象");
        alias=alias && starts(trim(declaration),"「");
        size_t field=0;
        if (!alias) {
            declaration=line;
            for (;field<sizeof fields/sizeof *fields;++field) {
                Slice candidate=line;
                if (!remove_prefix(&candidate,declaration_labels[field])) continue;
                if (starts(trim(candidate),"は")) {
                    declaration=candidate;
                    (void)remove_prefix(&declaration,"は");
                    break;
                }
            }
        }
        if (!alias && field==sizeof fields/sizeof *fields) {
            if ((previous_declaration && exception_lead(line)) || (evidence && declaration_like(line))) {
                out->problem=witness;
                return MD_REL_DOC_INVALID;
            }
            previous_declaration=false;
            if (!body && !starts(line,"#")) {
                body=true;
                out->body=position(source,raw).begin;
            }
            continue;
        }
        if (body) {
            out->problem=witness;
            return MD_REL_DOC_INVALID;
        }
        if (evidence && !declared && !bounded_document((Slice){source,bytes})) return MD_REL_DOC_LIMIT;
        declared=true;
        Slice first={0},second={0};
        bool valid=quote(&declaration,&first);
        if (valid && alias) {
            valid=label_valid(first,true,false) && remove_prefix(&declaration,"の識別子は") &&
                  quote(&declaration,&second) && declaration_end(declaration);
            if (valid) {
                MdRelDocStatus added=add_alias(out,first,second,witness);
                if (evidence && added==MD_REL_DOC_LIMIT) return added;
                valid=added==MD_REL_DOC_OK;
            }
        } else if (valid) valid=declaration_end(declaration) && scope_field(out,fields[field],first,witness);
        if (!valid) {
            out->problem=witness;
            return MD_REL_DOC_INVALID;
        }
        previous_declaration=true;
    }
    if (status==BAD_GROUP && (!evidence || declared || unread_declaration(rest)))
        return MD_REL_DOC_INVALID;
    if (evidence && !declared) out->local=true;
    if (!out->system.witness.end || !out->time.witness.end || !out->condition.witness.end ||
        (!evidence && !out->alias_count)) return MD_REL_DOC_INCOMPLETE;
    for (size_t i=0;i<out->alias_count;++i)
        if (!scoped_key(out,&out->aliases[i])) return MD_REL_DOC_INVALID;
    return MD_REL_DOC_OK;
}

MdRelDocStatus md_rel_doc_header(const char *source,size_t bytes,MdRelDocHeader *out)
{
    return read_document_header(source,bytes,out,false);
}

MdRelDocStatus md_rel_doc_evidence_scope(const char *source,size_t bytes,MdRelDocHeader *out)
{
    return read_document_header(source,bytes,out,true);
}

bool md_rel_doc_scope_equal(const MdRelDocHeader *a, const MdRelDocHeader *b)
{
    return a && b && a->source && b->source &&
        a->system.witness.end && b->system.witness.end && a->time.witness.end && b->time.witness.end &&
        a->condition.witness.end && b->condition.witness.end &&
        equal(referenced(a,a->system.value),referenced(b,b->system.value)) &&
        equal(referenced(a,a->time.value),referenced(b,b->time.value)) &&
        equal(referenced(a,a->condition.value),referenced(b,b->condition.value));
}

bool md_rel_doc_share_id(const MdRelDocHeader *a, const MdRelDocHeader *b)
{
    if (!md_rel_doc_scope_equal(a,b)) return false;
    for (size_t i=0;i<a->alias_count;++i)
        for (size_t j=0;j<b->alias_count;++j)
            if (!strcmp(a->aliases[i].key,b->aliases[j].key)) return true;
    return false;
}

typedef struct {
    char relation[65];
    unsigned roles[ROLE_LIMIT], count;
    bool negative, has_subject;
} GroundAtom;

typedef struct {
    GroundAtom before[MD_REL_DOCUMENT_PREMISES], after[HEAD_LIMIT];
    size_t count_before, count_after;
} GroundStatement;

static bool remember_label(const MdRelDocHeader *header,const char key[65],Slice label,
                           const char *suffix,Slice time,bool relation)
{
    return !header->label_visit ||
           header->label_visit(header->label_context,key,label.text,label.bytes,suffix,
                               time.bytes ? time.text : NULL,time.bytes,relation);
}

static unsigned role_index(const MdRelDocHeader *header, MdRelDocLocalNames *names,
                           const Bindings *bindings, Slice name, bool delimited)
{
    for (unsigned i=bindings ? bindings->count : 0u;i;--i)
        if (bindings->names[i-1u].bytes && equal(bindings->names[i-1u],name)) return BOUND_VARIABLE+i-1u;
    if (names) {
        if (!label_valid(name,true,header->attribution && delimited)) return UNBOUND_SUBJECT;
        char tuple[(LABEL_LIMIT*4u)*2u+72u], key[65];
        MdWriter w={tuple,0,sizeof tuple,true};
        md_write(&w,"[");
        md_quote_n(&w,names->scope,64u);
        md_write(&w,",");
        md_quote_n(&w,name.text,name.bytes);
        md_write(&w,"]");
        if (!w.ok || !md_artifact_sha256(tuple,w.len,key)) return UNBOUND_SUBJECT;
        if (!remember_label(header,key,name,NULL,(Slice){0},false)) return UNBOUND_SUBJECT;
        for (size_t i=0;i<names->count;++i)
            if (!strcmp(key,names->keys[i])) return (unsigned)i;
        if (names->count==MD_REL_DOC_LOCAL_NAME_CAP) {
            names->full=true;
            return UNBOUND_SUBJECT;
        }
        memcpy(names->keys[names->count],key,sizeof key);
        return (unsigned)names->count++;
    }
    for (size_t i=0;i<header->alias_count;++i)
        if (equal(name,referenced(header,header->aliases[i].name)))
            return remember_label(header,header->aliases[i].key,name,NULL,(Slice){0},false) ?
                   (unsigned)i : UNBOUND_SUBJECT;
    return UNBOUND_SUBJECT;
}

static bool is_anaphor(Slice text)
{
    static const char *const words[]={"それ","これ","同装置","同対象"};
    for (size_t i=0;i<sizeof words/sizeof *words;++i)
        if (equal(text,(Slice){words[i],strlen(words[i])})) return true;
    return false;
}

static bool group_contents(Slice text, Slice *out)
{
    if (remove_prefix(&text,"(")) {
        if (!remove_suffix(&text,")")) return false;
    } else if (!remove_prefix(&text,"（") || !remove_suffix(&text,"）")) return false;
    Cut scratch;
    if (cut_at(text,NULL,0,&scratch)==BAD_GROUP) return false;
    *out=trim(text);
    return true;
}

static bool group_body(Slice text, Slice *out)
{
    return group_contents(text,out) && out->bytes!=0;
}

static bool formula_size(Slice formula)
{
    if (!formula.bytes || formula.bytes>FORMULA_LIMIT*4u || !md_utf8_valid(formula.text,formula.bytes))
        return false;
    size_t chars=0;
    for (size_t at=0;at<formula.bytes;) {
        uint32_t cp=codepoint(formula.text,&at);
        if (++chars>FORMULA_LIMIT || (control(cp) && cp!='\r' && cp!='\n' && cp!='\t')) return false;
    }
    return true;
}

static bool predicate_key(const MdRelDocHeader *header, Slice stem, const char *ending,
                          Slice time, bool local, char out[65])
{
    if (!label_valid(stem,false,false)) return false;
    /* Distinguish ordinary documented predicates from names, existing C20
       predicates and explicitly temporal forms. The signed argument tuple
       remains visible in the normal atom roles. */
    char key[LABEL_LIMIT*4u+FIELD_LIMIT*4u*2u+48u];
    MdWriter writer={key,0,sizeof key,true};
    md_write(&writer,time.bytes ? "document-predicate-time:" : "document-predicate:");
    if (local && time.bytes) {
        md_quote_n(&writer,time.text,time.bytes);
        md_write(&writer,":");
        if (!writer.ok) return false;
    }
    if (stem.bytes>=writer.cap-writer.len) return false;
    memcpy(writer.buf+writer.len,stem.text,stem.bytes);
    writer.len+=stem.bytes;
    writer.buf[writer.len]='\0';
    if (ending) md_write(&writer,ending);
    return writer.ok && md_artifact_sha256(key,writer.len,out) &&
           remember_label(header,out,stem,ending,time,true);
}

typedef struct { const char *form,*lemma; bool negative; } PredicateForm;

static bool state_predicate(const MdRelDocHeader *header, Slice text, bool bare, bool copular,
                            Slice time, bool local, GroundAtom *out)
{
    enum { COPULA_FORMS = 8 };
    static const PredicateForm suffixes[]={
        {"ではありません",NULL,true}, {"じゃありません",NULL,true},
        {"ではない",NULL,true}, {"じゃない",NULL,true}, {"でない",NULL,true},
        {"である",NULL,false}, {"です",NULL,false}, {"だ",NULL,false},
        {"していません","している",true}, {"していない","している",true},
        {"しています","している",false}, {"している","している",false},
        {"しませんでした","した",true}, {"しなかった","した",true},
        {"しました","した",false}, {"した","した",false},
        {"できません","できる",true}, {"できない","できる",true},
        {"できます","できる",false}, {"できる","できる",false},
        {"しません","する",true}, {"しない","する",true},
        {"します","する",false}, {"する","する",false}
    };
    text=trim(text);
    if (local) {
        static const char *const unsettled[]={"が","ので","すると","けれど","のため"};
        if (contains_any(text,unsettled,sizeof unsettled/sizeof *unsettled)) return false;
    }
    size_t forms=copular ? COPULA_FORMS : sizeof suffixes/sizeof *suffixes;
    for (size_t i=0;i<forms;++i) {
        Slice root=text;
        if (!remove_suffix(&root,suffixes[i].form)) continue;
        if (!predicate_key(header,trim(root),suffixes[i].lemma,time,local,out->relation)) return false;
        out->negative=suffixes[i].negative;
        return true;
    }
    return bare && predicate_key(header,text,NULL,time,local,out->relation);
}

static bool ascii_letter(char c)
{
    return (c>='A' && c<='Z') || (c>='a' && c<='z');
}

static bool ascii_identifier(Slice name, bool leading_underscore)
{
    if (!name.bytes || name.bytes>LABEL_LIMIT ||
        (!ascii_letter(name.text[0]) && !(leading_underscore && name.text[0]=='_'))) return false;
    for (size_t i=1;i<name.bytes;++i) {
        char c=name.text[i];
        if (!ascii_letter(c) && (c<'0' || c>'9') && c!='_') return false;
    }
    return true;
}

static bool function_parts(Slice formula, Slice *name, Slice *args)
{
    size_t opening=0;
    while (opening<formula.bytes && !starts(section(formula,opening,formula.bytes),"(") &&
           !starts(section(formula,opening,formula.bytes),"（"))
        (void)codepoint(formula.text,&opening);
    if (opening==formula.bytes || !group_contents(section(formula,opening,formula.bytes),args)) return false;
    *name=trim(section(formula,0,opening));
    return true;
}

static bool function_arguments(const MdRelDocHeader *header, MdRelDocLocalNames *names, Slice args,
                               const Bindings *bindings, GroundAtom *out)
{
    if (!args.bytes) return true;
    static const char *const separators[]={",","、","，"};
    Cut cut;
    CutStatus status;
    do {
        if (out->count==ROLE_LIMIT) return false;
        status=cut_at(args,separators,sizeof separators/sizeof *separators,&cut);
        if (status==BAD_GROUP) return false;
        size_t end=status==CUT_FOUND ? cut.offset : args.bytes;
        unsigned index=role_index(header,names,bindings,trim(section(args,0,end)),true);
        if (index==UNBOUND_SUBJECT) return false;
        out->roles[out->count++]=index;
        if (status==CUT_FOUND) args=section(args,end+cut.width,args.bytes);
    } while (status==CUT_FOUND);
    return true;
}

static CutStatus time_qualifier(const MdRelDocHeader *header, Slice formula, Slice *inside, Slice *qualifier)
{
    Slice tail=formula;
    Slice time={0};
    if (remove_prefix(&tail,"時点") && quote(&tail,&time)) {
        if (!remove_prefix(&tail,"では")) return BAD_GROUP;
    } else {
        tail=formula;
        if (tail.bytes>=4u && tail.text[0]>='0' && tail.text[0]<='9' &&
            tail.text[1]>='0' && tail.text[1]<='9' && tail.text[2]>='0' && tail.text[2]<='9' &&
            tail.text[3]>='0' && tail.text[3]<='9') {
            Slice suffix=section(tail,4u,tail.bytes);
            if (remove_prefix(&suffix,"年では")) {
                time=section(tail,0,4u+strlen("年"));
                tail=suffix;
            }
        }
    }
    if (!time.bytes) return NO_CUT;
    if ((!header->local && !equal(time,referenced(header,header->time.value))) ||
        !group_body(trim(tail),inside)) return BAD_GROUP;
    *qualifier=time;
    return CUT_FOUND;
}

MdRelDocStatus md_rel_doc_local_header(const char *source, size_t bytes, MdRelDocHeader *out)
{
    MdRelDocStatus status=md_rel_doc_header(source,bytes,out);
    if (status!=MD_REL_DOC_INCOMPLETE) return status==MD_REL_DOC_OK ? MD_REL_DOC_INVALID : status;
    if (out->system.witness.end || out->time.witness.end || out->condition.witness.end || out->alias_count)
        return MD_REL_DOC_INCOMPLETE;

    /* Recognize failed declaration shapes before enabling local binding.
       A well-formed temporal clause is ordinary content, even when its
       spelling uses 時点 followed by a quoted date. */
    out->local=true;
    Slice rest={source,bytes}, line;
    while (passage(&rest,&line,NULL)==CUT_FOUND) {
        if (!declaration_like(line)) continue;
        out->problem=position(source,line);
        out->local=false;
        return MD_REL_DOC_INVALID;
    }
    if (!md_artifact_sha256(source,bytes,out->names.scope)) {
        out->local=false;
        return MD_REL_DOC_INVALID;
    }
    out->body=0;
    return MD_REL_DOC_OK;
}

bool md_rel_doc_set_premise_scope(MdRelDocHeader *header, const char digest[65])
{
    if (!header || !header->source || !header->local || header->premise_scope || header->body ||
        header->alias_count || header->system.witness.end || header->time.witness.end ||
        header->condition.witness.end || header->names.count || header->names.full ||
        !valid_digest(digest)) return false;
    static const char domain[]="minidora:premise-set:v1:";
    char identity[sizeof domain-1u+64u], key[65];
    memcpy(identity,domain,sizeof domain-1u);
    memcpy(identity+sizeof domain-1u,digest,64u);
    if (!md_artifact_sha256(identity,sizeof identity,key)) return false;
    memcpy(header->names.scope,key,sizeof key);
    header->premise_scope=true;
    return true;
}

void md_rel_doc_enable_quantification(MdRelDocHeader *header)
{
    if (header && header->local && !header->quantifier_depth) header->quantifier_depth=1u;
}

void md_rel_doc_enable_multiple_quantification(MdRelDocHeader *header)
{
    if (header) header->quantifier_depth=MD_REL_DOCUMENT_MULTIPLE_BINDERS;
}

void md_rel_doc_enable_extended_quantification(MdRelDocHeader *header)
{
    if (header) header->quantifier_depth=MD_REL_DOCUMENT_BINDERS;
}

void md_rel_doc_enable_nullary(MdRelDocHeader *header)
{
    if (header && header->local) header->nullary=true;
}

void md_rel_doc_enable_attribution(MdRelDocHeader *header)
{
    if (header && header->local) header->attribution=true;
}

void md_rel_doc_enable_labels(MdRelDocHeader *header,MdRelDocLabelVisit visit,void *context)
{
    if (!header) return;
    header->label_visit=visit;
    header->label_context=context;
}

void md_rel_doc_enable_issues(MdRelDocHeader *header,MdRelDocIssueVisit visit,void *context)
{
    if (!header) return;
    header->issue_visit=visit;
    header->issue_context=context;
}

static bool read_atom(const MdRelDocHeader *header, MdRelDocLocalNames *names, Slice formula,
                      bool bare, unsigned prior, bool implicit, Slice time, const Bindings *bindings,
                      unsigned depth, GroundAtom *out)
{
    if (depth>FORMULA_DEPTH) return false;
    formula=trim(formula);
    if (!formula.bytes) return false;
    Slice inside;
    if (group_body(formula,&inside))
        return read_atom(header,names,inside,bare,prior,implicit,time,bindings,depth+1u,out);
    Slice tail=formula;
    if (remove_prefix(&tail,"否定")) {
        if (!group_body(trim(tail),&inside) ||
            !read_atom(header,names,inside,bare,prior,implicit,time,bindings,depth+1u,out)) return false;
        out->negative=!out->negative;
        return true;
    }
    Slice nested_time;
    CutStatus qualified=time_qualifier(header,formula,&inside,&nested_time);
    if (qualified==BAD_GROUP || (qualified==CUT_FOUND && time.bytes)) return false;
    if (qualified==CUT_FOUND)
        return read_atom(header,names,inside,bare,prior,implicit,nested_time,bindings,depth+1u,out);
    *out=(GroundAtom){0};
    Slice function_name,args;
    bool explicit_functions=names && header->nullary;
    if (explicit_functions && function_parts(formula,&function_name,&args) &&
        predicate_key(header,function_name,NULL,time,true,out->relation))
        return function_arguments(header,names,args,bindings,out);

    static const char *const particles[]={"は","が"};
    Cut topic;
    CutStatus status=cut_at(formula,particles,sizeof particles/sizeof *particles,&topic);
    if (status==BAD_GROUP) return false;
    unsigned subject=prior;
    Slice predicate=formula;
    if (status==CUT_FOUND) {
        Slice name=trim(section(formula,0,topic.offset));
        subject=is_anaphor(name) ? prior : role_index(header,names,bindings,name,false);
        predicate=section(formula,topic.offset+topic.width,formula.bytes);
    } else {
        if (!explicit_functions && function_parts(formula,&function_name,&args) && args.bytes &&
            predicate_key(header,function_name,NULL,time,names!=NULL,out->relation) &&
            function_arguments(header,names,args,bindings,out)) return true;
        if (explicit_functions && (!implicit || prior==UNBOUND_SUBJECT || !bare) &&
            ascii_identifier(formula,true))
            return predicate_key(header,formula,NULL,time,true,out->relation);
        if (!implicit) return false;
    }
    if (subject==UNBOUND_SUBJECT || !state_predicate(header,predicate,bare,false,time,names!=NULL,out)) return false;
    out->count=1u;
    out->roles[0]=subject;
    out->has_subject=true;
    return true;
}

static const char *bound_identifier(unsigned slot)
{
    static const char names[][3]={"q0","q1","q2","q3","q4","q5","q6","q7"};
    _Static_assert(sizeof names/sizeof *names==MD_REL_DOCUMENT_BINDERS,"canonical bound identifiers");
    return names[slot];
}

static uint32_t write_atom(MdWriter *w, const MdRelDocHeader *header, const GroundAtom *atom)
{
    static const char *const keys[]={"\"arg1\"","\"arg2\"","\"arg3\"","\"arg4\""};
    md_write(w,"{\"関係\":");
    md_quote_n(w,atom->relation,strlen(atom->relation));
    md_write(w,",\"役割\":{");
    uint32_t mask=0;
    for (size_t i=0;i<atom->count;++i) {
        unsigned alias=atom->roles[i];
        if (i) md_write(w,",");
        md_write(w,keys[i]);
        if (alias>=BOUND_VARIABLE) {
            md_write(w,":{\"種別\":\"束縛変数\",\"識別\":");
            md_quote_n(w,bound_identifier(alias-BOUND_VARIABLE),2u);
            md_write(w,"}");
        }
        else {
            if (!header->local) mask|=UINT32_C(1)<<alias;
            md_write(w,":{\"種別\":\"対象\",\"識別\":");
            md_quote_n(w,header->local ? header->names.keys[alias] : header->aliases[alias].key,64u);
            md_write(w,"}");
        }
    }
    md_write(w,atom->negative ? "},\"極性\":\"否定\"}" : "},\"極性\":\"肯定\"}");
    return mask;
}

MdRelDocStatus md_rel_doc_goal(const MdRelDocHeader *header, const char *text, size_t bytes,
                               char wire[MD_REL_DOC_WIRE_CAP], size_t *written, uint32_t *alias_mask)
{
    if (!header || !text || !wire || !written || !alias_mask || !header->time.witness.end)
        return MD_REL_DOC_INVALID;
    *written=0;
    *alias_mask=0;
    Slice formula={text,bytes};
    if (!formula_size(formula)) return MD_REL_DOC_INVALID;
    formula=trim(formula);
    (void)remove_suffix(&formula,"。");
    GroundAtom atom;
    if (!read_atom(header,NULL,formula,false,UNBOUND_SUBJECT,false,(Slice){0},NULL,0,&atom))
        return MD_REL_DOC_INCOMPLETE;
    MdWriter w={wire,0,MD_REL_DOC_WIRE_CAP,true};
    *alias_mask=write_atom(&w,header,&atom);
    if (!w.ok) return MD_REL_DOC_LIMIT;
    *written=w.len;
    return MD_REL_DOC_OK;
}

static Slice continuation(Slice value)
{
    value=trim(value);
    if (remove_prefix(&value,"、") || remove_prefix(&value,",")) return trim(value);
    return value;
}

static unsigned unambiguous_subject(const GroundAtom *atoms, size_t count)
{
    if (!count || atoms[0].count!=1u) return UNBOUND_SUBJECT;
    unsigned first=atoms[0].roles[0];
    for (size_t i=1;i<count;++i)
        if (atoms[i].count!=1u || atoms[i].roles[0]!=first) return UNBOUND_SUBJECT;
    return first;
}

enum { LOGICAL_OR_FIRST = 7u };
static const char *const logical_joins[]={
    "であり、","であり,","かつ","および","and","∧","&&",
    "または","又は","あるいは","or","∨","||"
};

static bool read_conjunction(const MdRelDocHeader *header, Slice formula, bool bare,
                              unsigned prior, bool implicit, unsigned depth,
                              GroundAtom *atoms, size_t capacity, size_t begin, size_t *used)
{
    if (depth>FORMULA_DEPTH) return false;
    formula=trim(formula);
    Slice inside;
    if (group_body(formula,&inside))
        return read_conjunction(header,inside,bare,prior,implicit,depth+1u,atoms,capacity,begin,used);
    Cut cut;
    CutStatus status=cut_at(formula,logical_joins,sizeof logical_joins/sizeof *logical_joins,&cut);
    if (status==BAD_GROUP || (status==CUT_FOUND && cut.tag>=LOGICAL_OR_FIRST)) return false;
    if (status==NO_CUT) {
        if (*used==capacity || !read_atom(header,NULL,formula,bare,prior,implicit,
                                          (Slice){0},NULL,0,&atoms[*used]))
            return false;
        ++*used;
        return true;
    }
    const bool nominal=cut.tag<2u;
    if (!read_conjunction(header,section(formula,0,cut.offset),bare || nominal,prior,implicit,
                          depth+1u,atoms,capacity,begin,used)) return false;
    unsigned subject=unambiguous_subject(atoms+begin,*used-begin);
    return read_conjunction(header,continuation(section(formula,cut.offset+cut.width,formula.bytes)),
                            bare,subject,true,depth+1u,atoms,capacity,begin,used);
}

static bool read_rule_spans(const MdRelDocHeader *header, Slice condition, Slice conclusion,
                             bool necessary, unsigned prior, GroundStatement *out)
{
    if (!read_conjunction(header,condition,true,prior,false,0,
                          out->before,MD_REL_DOCUMENT_PREMISES,0,&out->count_before)) return false;
    unsigned subject=unambiguous_subject(out->before,out->count_before);
    if (!read_conjunction(header,conclusion,necessary,subject,true,0,out->after,HEAD_LIMIT,0,&out->count_after))
        return false;
    return true;
}

static bool any_suffix(Slice *value, const char *const *suffixes, size_t count)
{
    for (size_t i=0;i<count;++i) if (remove_suffix(value,suffixes[i])) return true;
    return false;
}

static const char *const conditional[]={
    "ならば","であれば","な場合には","な場合は","な場合","の場合には","の場合は","の場合",
    "なときには","なときは","なとき","場合には","場合は","場合","ときには","ときは","とき","なら"
};

typedef struct { Slice first, second; bool reverse, necessary; } ImplicationParts;
typedef struct { Slice first, second; } EquivalenceParts;

static bool remove_english_word(Slice *text,const char *word);

static CutStatus equivalence_parts(Slice formula,EquivalenceParts *out)
{
    Cut cut,nested;
    CutStatus status=cut_at(formula,formula_equivalence_operators,
                            sizeof formula_equivalence_operators/sizeof *formula_equivalence_operators,&cut);
    if (status!=CUT_FOUND) return status;
    Slice first=trim(section(formula,0,cut.offset));
    Slice second=continuation(section(formula,cut.offset+cut.width,formula.bytes));
    if (!first.bytes || !second.bytes ||
        cut_at(first,formula_equivalence_operators,
               sizeof formula_equivalence_operators/sizeof *formula_equivalence_operators,&nested)!=NO_CUT ||
        cut_at(second,formula_equivalence_operators,
               sizeof formula_equivalence_operators/sizeof *formula_equivalence_operators,&nested)!=NO_CUT)
        return BAD_GROUP;
    *out=(EquivalenceParts){first,second};
    return CUT_FOUND;
}

static CutStatus implication_parts(Slice formula, bool strict, ImplicationParts *out)
{
    static const char *const arrows[]={"→","->"};
    Cut cut;
    CutStatus status=cut_at(formula,arrows,sizeof arrows/sizeof *arrows,&cut);
    if (status==BAD_GROUP) return status;
    if (status==CUT_FOUND) {
        Slice condition=trim(section(formula,0,cut.offset));
        Slice conclusion=continuation(section(formula,cut.offset+cut.width,formula.bytes));
        if (!condition.bytes || !conclusion.bytes) return BAD_GROUP;
        *out=(ImplicationParts){condition,conclusion,false,false};
        return CUT_FOUND;
    }
    static const char *const english_only[] = {"only if"};
    status=cut_at(formula,english_only,sizeof english_only/sizeof *english_only,&cut);
    if (status==BAD_GROUP) return status;
    if (status==CUT_FOUND) {
        Slice result=trim(section(formula,0,cut.offset));
        Slice requirement=continuation(section(formula,cut.offset+cut.width,formula.bytes));
        if (!result.bytes || !requirement.bytes) return BAD_GROUP;
        *out=(ImplicationParts){result,requirement,true,true};
        return CUT_FOUND;
    }
    Slice english_condition=formula;
    if (remove_english_word(&english_condition,"if")) {
        static const char *const then_word[] = {"then"};
        status=cut_at(english_condition,then_word,sizeof then_word/sizeof *then_word,&cut);
        if (status!=CUT_FOUND) return BAD_GROUP;
        Slice condition=trim(section(english_condition,0,cut.offset));
        (void)remove_suffix(&condition,",");
        condition=trim(condition);
        Slice conclusion=continuation(section(english_condition,cut.offset+cut.width,
                                             english_condition.bytes));
        if (!condition.bytes || !conclusion.bytes) return BAD_GROUP;
        *out=(ImplicationParts){condition,conclusion,false,false};
        return CUT_FOUND;
    }
    static const char *const english_if[]={"if"};
    status=cut_at(formula,english_if,sizeof english_if/sizeof *english_if,&cut);
    if (status==BAD_GROUP) return status;
    if (status==CUT_FOUND) {
        Slice result=trim(section(formula,0,cut.offset));
        (void)remove_suffix(&result,",");
        result=trim(result);
        Slice condition=continuation(section(formula,cut.offset+cut.width,formula.bytes));
        if (!result.bytes || !condition.bytes) return BAD_GROUP;
        *out=(ImplicationParts){condition,result,false,false};
        return CUT_FOUND;
    }
    static const char *const purpose[]={"ためには"};
    status=cut_at(formula,purpose,sizeof purpose/sizeof *purpose,&cut);
    if (status==BAD_GROUP) return status;
    if (status==CUT_FOUND) {
        static const char *const endings[]={"が必要である","は必要である","が必要です","は必要です","が必要","は必要"};
        Slice result=trim(section(formula,0,cut.offset));
        Slice requirement=continuation(section(formula,cut.offset+cut.width,formula.bytes));
        if (!any_suffix(&requirement,endings,sizeof endings/sizeof *endings)) return BAD_GROUP;
        (void)remove_suffix(&result,"こと");
        (void)remove_suffix(&requirement,"こと");
        *out=(ImplicationParts){result,requirement,false,true};
        return CUT_FOUND;
    }
    static const char *const necessary[]={"ことは"};
    static const char *const necessary_end[]={"ための必要条件である","ための必要条件です","ための必要条件"};
    Slice inverse=formula;
    if (any_suffix(&inverse,necessary_end,sizeof necessary_end/sizeof *necessary_end)) {
        if (cut_at(inverse,necessary,sizeof necessary/sizeof *necessary,&cut)!=CUT_FOUND) return BAD_GROUP;
        *out=(ImplicationParts){section(inverse,0,cut.offset),section(inverse,cut.offset+cut.width,inverse.bytes),
                                true,true};
        return CUT_FOUND;
    }
    static const char *const only[]={"な場合に限り","の場合に限り","場合に限り","なときに限り","ときに限り",
                                    "な場合のみ","の場合のみ","場合のみ","なときのみ","ときのみ"};
    status=cut_at(formula,only,sizeof only/sizeof *only,&cut);
    if (status==BAD_GROUP) return status;
    if (status==CUT_FOUND) {
        *out=(ImplicationParts){section(formula,0,cut.offset),
                                continuation(section(formula,cut.offset+cut.width,formula.bytes)),true,true};
        return CUT_FOUND;
    }
    status=cut_at(formula,conditional,sizeof conditional/sizeof *conditional,&cut);
    if (status==CUT_FOUND) {
        Slice condition=section(formula,0,cut.offset);
        if (!remove_prefix(&condition,"もしも")) (void)remove_prefix(&condition,"もし");
        Slice conclusion=continuation(section(formula,cut.offset+cut.width,formula.bytes));
        Cut next;
        if (strict && cut_at(conclusion,conditional,sizeof conditional/sizeof *conditional,&next)!=NO_CUT)
            return BAD_GROUP;
        *out=(ImplicationParts){condition,conclusion,false,false};
    }
    return status;
}

static bool read_statement(const MdRelDocHeader *header, Slice formula, unsigned prior, GroundStatement *out)
{
    *out=(GroundStatement){0};
    if (!formula_size(formula)) return false;
    Slice inside;
    for (unsigned depth=0;depth<FORMULA_DEPTH && group_body(formula,&inside);++depth) formula=inside;
    ImplicationParts parts;
    CutStatus status=implication_parts(formula,false,&parts);
    if (status==BAD_GROUP) return false;
    if (status==CUT_FOUND)
        return read_rule_spans(header,parts.reverse ? parts.second : parts.first,
                               parts.reverse ? parts.first : parts.second,parts.necessary,prior,out);
    return read_conjunction(header,formula,false,prior,false,0,out->after,HEAD_LIMIT,0,&out->count_after);
}

enum { GROUND_NODE_LIMIT = 64, GROUND_CHILD_LIMIT = 8 };

_Static_assert(MD_REL_DOC_LOCAL_NAME_CAP-MD_REL_DOC_LOCAL_NAME_LIMIT>=2*GROUND_NODE_LIMIT*ROLE_LIMIT,
               "local name staging for a statement and an exception");

typedef enum { GROUND_ATOM, GROUND_AND, GROUND_OR, GROUND_NOT, GROUND_IF, GROUND_ALL, GROUND_EXISTS } GroundLogic;

typedef struct {
    GroundLogic logic;
    GroundAtom atom;
    int children[GROUND_CHILD_LIMIT];
    unsigned count, subject, binder;
} GroundNode;

typedef struct {
    GroundNode nodes[GROUND_NODE_LIMIT];
    size_t used;
    int root;
    unsigned binder_limit;
    bool limited, exception_only, unsupported_quantified_material;
} GroundFormula;

static int formula_node(GroundFormula *out, GroundLogic logic)
{
    if (out->used==GROUND_NODE_LIMIT) {
        out->limited=true;
        return -1;
    }
    int index=(int)out->used++;
    out->nodes[index]=(GroundNode){.logic=logic,.subject=UNBOUND_SUBJECT};
    return index;
}

static bool formula_append(GroundFormula *out, GroundNode *parent, int index)
{
    if (index<0) return false;
    if (parent->count==GROUND_CHILD_LIMIT) {
        out->limited=true;
        return false;
    }
    unsigned subject=out->nodes[index].subject;
    if (!parent->count) parent->subject=subject;
    else if (parent->subject!=subject) parent->subject=UNBOUND_SUBJECT;
    parent->children[parent->count++]=index;
    return true;
}

static int formula_equivalence(GroundFormula *out,int left,int right)
{
    int forward=formula_node(out,GROUND_IF);
    int reverse=formula_node(out,GROUND_IF);
    int both=formula_node(out,GROUND_AND);
    if (forward<0 || reverse<0 || both<0 ||
        !formula_append(out,&out->nodes[forward],left) ||
        !formula_append(out,&out->nodes[forward],right) ||
        !formula_append(out,&out->nodes[reverse],right) ||
        !formula_append(out,&out->nodes[reverse],left) ||
        !formula_append(out,&out->nodes[both],forward) ||
        !formula_append(out,&out->nodes[both],reverse)) return -1;
    return both;
}

static bool quantifier_logic(GroundLogic logic)
{
    return logic==GROUND_ALL || logic==GROUND_EXISTS;
}

typedef struct { GroundLogic logic; Slice variable, body, category; } QuantifierParts;

static bool remove_english_word(Slice *text, const char *word)
{
    size_t width=strlen(word);
    if (text->bytes<=width) return false;
    for (size_t i=0;i<width;++i) {
        char ch=text->text[i];
        if (ch>='A' && ch<='Z') ch=(char)(ch-'A'+'a');
        if (ch!=word[i]) return false;
    }
    if (!blank(codepoint(text->text,&width))) return false;
    *text=trim(section(*text,width,text->bytes));
    return true;
}

static CutStatus english_quantifier(Slice text, QuantifierParts *out)
{
    bool all=remove_english_word(&text,"for");
    if (all) {
        if (!remove_english_word(&text,"all")) return NO_CUT;
    } else {
        (void)remove_english_word(&text,"there");
        if (!remove_english_word(&text,"exists")) return NO_CUT;
    }
    Slice variable,body;
    if (!function_parts(text,&variable,&body) || !body.bytes ||
        !ascii_identifier(variable,false)) return BAD_GROUP;
    *out=(QuantifierParts){.logic=all ? GROUND_ALL : GROUND_EXISTS,.variable=variable,.body=body};
    return CUT_FOUND;
}

static CutStatus quantifier_parts(Slice text, bool multiple, QuantifierParts *out)
{
    if (multiple) {
        CutStatus status=english_quantifier(text,out);
        if (status!=NO_CUT) return status;
    }
    bool all=remove_prefix(&text,"すべての") || remove_prefix(&text,"全ての");
    bool some=!all && remove_prefix(&text,"一部の");
    if (!all && !some && !remove_prefix(&text,"ある")) return NO_CUT;
    GroundLogic logic=all ? GROUND_ALL : GROUND_EXISTS;
    Cut cut;
    static const char *const scope[]={"について"};
    CutStatus status=cut_at(text,scope,1u,&cut);
    if (status==BAD_GROUP) return status;
    if (status==CUT_FOUND) {
        Slice variable=trim(section(text,0,cut.offset)), body;
        if (some || !ascii_identifier(variable,false) ||
            !group_body(trim(section(text,cut.offset+cut.width,text.bytes)),&body)) return BAD_GROUP;
        *out=(QuantifierParts){.logic=logic,.variable=variable,.body=body};
        return CUT_FOUND;
    }
    if (!all && !some) return NO_CUT;
    static const char *const topic[]={"は"};
    if (cut_at(text,topic,1u,&cut)!=CUT_FOUND) return BAD_GROUP;
    Slice category=trim(section(text,0,cut.offset)), predicate=section(text,cut.offset+cut.width,text.bytes);
    if (!category.bytes) return BAD_GROUP;
    *out=(QuantifierParts){.logic=logic,.body=predicate,.category=category};
    return CUT_FOUND;
}

static int quantifier_node(GroundFormula *out, GroundLogic logic, unsigned binder, int body)
{
    if (body<0) return -1;
    int index=formula_node(out,logic);
    if (index<0 || !formula_append(out,&out->nodes[index],body)) return -1;
    /* A binder's body never becomes the discourse antecedent. */
    out->nodes[index].subject=UNBOUND_SUBJECT;
    out->nodes[index].binder=binder;
    return index;
}

static int read_formula_node(const MdRelDocHeader *header, MdRelDocLocalNames *names, Slice text,
                             bool bare, unsigned prior, bool implicit, Slice time, const Bindings *bindings,
                             unsigned depth, GroundFormula *out);

static int categorical_body(const MdRelDocHeader *header, const QuantifierParts *parts, Slice time, bool local,
                            MdRelDocLocalNames *names, const Bindings *bindings, unsigned binder,
                            unsigned depth, GroundFormula *out)
{
    GroundAtom category={.roles={BOUND_VARIABLE+binder},.count=1u};
    if (!predicate_key(header,parts->category,NULL,time,local,category.relation)) return -1;
    int property=read_formula_node(header,names,parts->body,false,BOUND_VARIABLE+binder,true,time,
                                   bindings,depth+1u,out);
    if (property<0) return -1;
    /* The ordinary negative universal can describe either every member's
       negation or a counterexample. Only explicit scope selects one. */
    const GroundNode *predicate=&out->nodes[property];
    if (parts->logic==GROUND_ALL && predicate->logic==GROUND_ATOM && predicate->atom.negative) return -1;
    int left=formula_node(out,GROUND_ATOM);
    int body=formula_node(out,parts->logic==GROUND_ALL ? GROUND_IF : GROUND_AND);
    if (left<0 || body<0) return -1;
    out->nodes[left].atom=category;
    if (!formula_append(out,&out->nodes[body],left) ||
        !formula_append(out,&out->nodes[body],property)) return -1;
    return body;
}

static uint32_t write_formula_node(MdWriter *w, const MdRelDocHeader *header, const GroundFormula *formula,
                                   int index, unsigned depth, size_t *json_nodes, bool quoted);

typedef enum { ATTRIBUTION_SPEECH, ATTRIBUTION_PAST_SPEECH, ATTRIBUTION_BELIEF,
               ATTRIBUTION_PAST_BELIEF, ATTRIBUTION_HEARSAY } AttributionKind;
typedef struct { Slice speaker, body, label; AttributionKind kind; bool negative; } AttributionParts;

static const char *attribution_name(AttributionKind kind)
{
    static const char *const names[]={"発言","過去発言","信念","過去信念","伝聞"};
    return (unsigned)kind<sizeof names/sizeof *names ? names[kind] : NULL;
}

static bool attribution_kind(Slice ending, AttributionKind *out, bool *negative)
{
    if (!remove_prefix(&ending,"と")) return false;
    MdLanguageContentFrame frame;
    if (!md_language_content_frame(ending.text,ending.bytes,false,&frame)) return false;
    *out=frame.kind==MD_LANGUAGE_CONTENT_SPEECH ?
        (frame.past ? ATTRIBUTION_PAST_SPEECH : ATTRIBUTION_SPEECH) :
        (frame.past ? ATTRIBUTION_PAST_BELIEF : ATTRIBUTION_BELIEF);
    *negative=frame.negative;
    return true;
}

static bool quote_group(Slice text, Slice *out)
{
    if (remove_prefix(&text,"「")) {
        if (!remove_suffix(&text,"」")) return false;
    } else if (remove_prefix(&text,"『")) {
        if (!remove_suffix(&text,"』")) return false;
    } else if (remove_prefix(&text,"“")) {
        if (!remove_suffix(&text,"”")) return false;
    } else if (remove_prefix(&text,"\"")) {
        if (!remove_suffix(&text,"\"")) return false;
    } else return false;
    Cut ignored;
    if (cut_at(text,NULL,0,&ignored)==BAD_GROUP) return false;
    *out=trim(text);
    return out->bytes!=0;
}

static CutStatus quote_prefix(Slice text,Slice *body,Slice *tail,size_t *tail_offset)
{
    static const struct { const char *open,*close; } pairs[]={
        {"「","」"},{"『","』"},{"“","”"},{"\"","\""}
    };
    for (size_t p=0;p<sizeof pairs/sizeof *pairs;++p) {
        size_t open=strlen(pairs[p].open), close=strlen(pairs[p].close);
        if (!starts(text,pairs[p].open)) continue;
        for (size_t at=open;at+close<=text.bytes;++at) {
            if (memcmp(text.text+at,pairs[p].close,close)) continue;
            *body=trim(section(text,open,at));
            *tail=trim(section(text,at+close,text.bytes));
            Cut ignored;
            if (!body->bytes || cut_at(*body,NULL,0,&ignored)==BAD_GROUP) return BAD_GROUP;
            *tail_offset=at+close;
            return CUT_FOUND;
        }
        return BAD_GROUP;
    }
    return NO_CUT;
}

static Slice strip_sentence_mark(Slice text)
{
    while (text.bytes && (text.text[text.bytes-1u]=='.' || text.text[text.bytes-1u]=='!' ||
                          text.text[text.bytes-1u]=='?')) --text.bytes;
    return trim(text);
}

static CutStatus english_source_attribution_parts(Slice text,AttributionParts *out)
{
    Slice source=text;
    if (!remove_english_word(&source,"according") || !remove_english_word(&source,"to"))
        return NO_CUT;
    static const char *const separators[]={",",":",";"};
    Cut separator;
    CutStatus status=cut_at(source,separators,sizeof separators/sizeof *separators,&separator);
    if (status!=CUT_FOUND) return status;
    Slice speaker=trim(section(source,0,separator.offset));
    Slice body=strip_sentence_mark(trim(section(source,separator.offset+separator.width,source.bytes)));
    if (!speaker.bytes || !body.bytes) return BAD_GROUP;
    *out=(AttributionParts){speaker,body,text,ATTRIBUTION_HEARSAY,false};
    return CUT_FOUND;
}

static CutStatus english_attribution_parts(Slice text,AttributionParts *out)
{
    text=trim(text);
    CutStatus source_status=english_source_attribution_parts(text,out);
    if (source_status!=NO_CUT) return source_status;
    Slice quoted,tail;
    size_t tail_offset=0;
    CutStatus quoted_status=quote_prefix(text,&quoted,&tail,&tail_offset);
    if (quoted_status==BAD_GROUP) return BAD_GROUP;
    if (quoted_status==CUT_FOUND) {
        while (tail.bytes && (tail.text[0]==',' || tail.text[0]==':' || tail.text[0]==';'))
            tail=trim(section(tail,1u,tail.bytes));
        MdLanguageContentFrame frame;
        if (tail.bytes && md_language_content_frame(tail.text,tail.bytes,true,&frame)) {
            Slice before=trim(section(tail,0,frame.predicate_begin));
            Slice after=strip_sentence_mark(trim(section(tail,frame.predicate_end,tail.bytes)));
            if (before.bytes && after.bytes) return BAD_GROUP;
            Slice speaker=before.bytes ? before : after;
            if (!speaker.bytes) return BAD_GROUP;
            AttributionKind kind=frame.kind==MD_LANGUAGE_CONTENT_SPEECH ?
                (frame.past ? ATTRIBUTION_PAST_SPEECH : ATTRIBUTION_SPEECH) :
                (frame.past ? ATTRIBUTION_PAST_BELIEF : ATTRIBUTION_BELIEF);
            *out=(AttributionParts){speaker,quoted,section(text,tail_offset,text.bytes),kind,frame.negative};
            return CUT_FOUND;
        }
    }
    if (!text.bytes || !ascii_letter(text.text[0])) return NO_CUT;
    MdLanguageContentFrame frame;
    if (!md_language_content_frame(text.text,text.bytes,true,&frame)) return NO_CUT;
    Slice speaker=trim(section(text,0,frame.predicate_begin));
    Slice report=trim(section(text,frame.predicate_end,text.bytes));
    while (report.bytes && (report.text[0]==',' || report.text[0]==':' || report.text[0]==';'))
        report=trim(section(report,1u,report.bytes));
    (void)remove_english_word(&report,"that");
    Slice body;
    if (!quote_group(report,&body)) body=report;
    body=strip_sentence_mark(body);
    if (!speaker.bytes || !body.bytes) return BAD_GROUP;
    AttributionKind kind=frame.kind==MD_LANGUAGE_CONTENT_SPEECH ?
        (frame.past ? ATTRIBUTION_PAST_SPEECH : ATTRIBUTION_SPEECH) :
        (frame.past ? ATTRIBUTION_PAST_BELIEF : ATTRIBUTION_BELIEF);
    *out=(AttributionParts){speaker,body,section(text,frame.predicate_begin,text.bytes),kind,frame.negative};
    return CUT_FOUND;
}

static CutStatus attribution_parts(Slice text, bool inherited_speaker, AttributionParts *out)
{
    CutStatus english=english_attribution_parts(text,out);
    if (english!=NO_CUT) return english;
    static const char *const markers[]={"によると","によれば","は","が"};
    Slice rest=text;
    Cut marker;
    CutStatus status;
    while ((status=cut_at(rest,markers,sizeof markers/sizeof *markers,&marker))==CUT_FOUND) {
        size_t speaker_end=text.bytes-rest.bytes+marker.offset;
        rest=section(rest,marker.offset+marker.width,rest.bytes);
        Slice report=continuation(rest);
        AttributionKind kind=ATTRIBUTION_HEARSAY;
        bool negative=false;
        Slice body={0};
        if (marker.tag<2u) {
            if (starts(report,"「") || starts(report,"『")) {
                if (!quote_group(report,&body)) return BAD_GROUP;
            } else body=strip_sentence_mark(report);
            if (!body.bytes) return BAD_GROUP;
        } else if (starts(report,"「") || starts(report,"『")) {
            static const char *const report_suffix[]={"と"};
            Cut ending;
            if (cut_at(report,report_suffix,1u,&ending)!=CUT_FOUND) return BAD_GROUP;
            Slice quoted=trim(section(report,0,ending.offset));
            if (!attribution_kind(trim(section(report,ending.offset,report.bytes)),&kind,&negative))
                return BAD_GROUP;
            if (!quote_group(quoted,&body)) return BAD_GROUP;
        } else {
            static const char *const report_suffix[]={"と"};
            Slice remaining=report;
            size_t prefix=0;
            bool found=false;
            Cut separator;
            CutStatus separator_status;
            while ((separator_status=cut_at(remaining,report_suffix,1u,&separator))==CUT_FOUND) {
                Slice tail=section(remaining,separator.offset,remaining.bytes);
                AttributionKind candidate_kind;
                bool candidate_negative=false;
                if (attribution_kind(tail,&candidate_kind,&candidate_negative)) {
                    if (found) return BAD_GROUP;
                    body=trim(section(report,0,prefix+separator.offset));
                    kind=candidate_kind;
                    negative=candidate_negative;
                    found=true;
                }
                size_t advance=separator.offset+separator.width;
                prefix+=advance;
                remaining=section(remaining,advance,remaining.bytes);
            }
            if (separator_status==BAD_GROUP) return BAD_GROUP;
            if (!found) continue;
            if (!body.bytes) return BAD_GROUP;
        }
        *out=(AttributionParts){trim(section(text,0,speaker_end)),body,
                               section(text,speaker_end,text.bytes),kind,negative};
        return CUT_FOUND;
    }
    if (status==NO_CUT && inherited_speaker && (starts(text,"「") || starts(text,"『"))) {
        static const char *const report_suffix[]={"と"};
        Cut ending;
        status=cut_at(text,report_suffix,1u,&ending);
        if (status!=CUT_FOUND) return status;
        Slice body, quoted=trim(section(text,0,ending.offset));
        Slice tail=trim(section(text,ending.offset,text.bytes));
        AttributionKind kind;
        bool negative=false;
        if (!quote_group(quoted,&body) || !attribution_kind(tail,&kind,&negative)) return BAD_GROUP;
        *out=(AttributionParts){(Slice){0},body,tail,kind,negative};
        return CUT_FOUND;
    }
    return status;
}

static bool attribution_key(const MdRelDocHeader *header, const GroundFormula *formula, int body,
                            const AttributionParts *parts, Slice time, char relation[65])
{
    char identity[MD_REL_DOC_WIRE_CAP];
    MdWriter w={identity,0,sizeof identity,true};
    md_write(&w,"document-attribution:v1:[");
    const char *kind=attribution_name(parts->kind);
    if (!kind) return false;
    md_quote_n(&w,kind,strlen(kind));
    md_write(&w,",");
    md_quote_n(&w,time.bytes ? time.text : "",time.bytes);
    md_write(&w,",");
    size_t nodes=0;
    (void)write_formula_node(&w,header,formula,body,0,&nodes,true);
    md_write(&w,"]");
    return w.ok && md_artifact_sha256(identity,w.len,relation);
}

static int read_attribution(const MdRelDocHeader *header, MdRelDocLocalNames *names,
                            const AttributionParts *parts, Slice time, const Bindings *bindings,
                            unsigned prior, bool implicit, unsigned depth, GroundFormula *out)
{
    size_t saved_names=names->count, count=0;
    int clauses[GROUND_CHILD_LIMIT], root=-1;
    Slice rest=parts->body, clause;
    CutStatus status;
    while ((status=passage(&rest,&clause,NULL))==CUT_FOUND) {
        if (count==GROUND_CHILD_LIMIT) {
            out->limited=true;
            status=BAD_GROUP;
            break;
        }
        int index=read_formula_node(header,names,clause,false,UNBOUND_SUBJECT,false,
                                    (Slice){0},NULL,depth+1u,out);
        if (index<0) {
            status=BAD_GROUP;
            break;
        }
        clauses[count++]=index;
    }
    if (status==NO_CUT && count) {
        root=clauses[0];
        if (count>1u) {
            root=formula_node(out,GROUND_AND);
            if (root>=0)
                for (size_t i=0;i<count;++i)
                    (void)formula_append(out,&out->nodes[root],clauses[i]);
        }
    }
    GroundAtom claim={.count=1u,.negative=parts->negative,.has_subject=true};
    if (root>=0 && !attribution_key(header,out,root,parts,time,claim.relation)) {
        out->limited=true;
        root=-1;
    }
    /* Quoted names can be used in the fingerprint, but are not admitted
       individuals or discourse antecedents of the enclosing document. */
    names->count=saved_names;
    if (root<0) return -1;
    claim.roles[0]=parts->speaker.bytes ? role_index(header,names,bindings,parts->speaker,true) :
                   implicit ? prior : UNBOUND_SUBJECT;
    if (claim.roles[0]==UNBOUND_SUBJECT ||
        !remember_label(header,claim.relation,parts->label,NULL,time,true)) return -1;
    int index=formula_node(out,GROUND_ATOM);
    if (index>=0) out->nodes[index].atom=claim;
    return index;
}

static int read_formula_node(const MdRelDocHeader *header, MdRelDocLocalNames *names, Slice text,
                             bool bare, unsigned prior, bool implicit, Slice time, const Bindings *bindings,
                             unsigned depth, GroundFormula *out)
{
    if (depth>FORMULA_DEPTH) { out->limited=true; return -1; }
    text=trim(text);
    if (!text.bytes) return -1;
    Slice inner;
    if (group_body(text,&inner))
        return read_formula_node(header,names,inner,bare,prior,implicit,time,bindings,depth+1u,out);
    if (out->binder_limit) {
        QuantifierParts quantifier;
        CutStatus status=quantifier_parts(text,out->binder_limit>1u,&quantifier);
        if (status==BAD_GROUP) return -1;
        if (status==CUT_FOUND) {
            Bindings nested=bindings ? *bindings : (Bindings){0};
            unsigned slot=nested.count;
            Slice binding=quantifier.category.bytes ? quantifier.category : quantifier.variable;
            if (!binding.bytes) return -1;
            if (slot>=out->binder_limit) {
                if (out->binder_limit>1u) out->limited=true;
                return -1;
            }
            nested.names[nested.count++]=binding;
            int body=quantifier.category.bytes ? categorical_body(header,&quantifier,time,names!=NULL,
                                                                   names,&nested,slot,depth+1u,out) :
                read_formula_node(header,names,quantifier.body,false,UNBOUND_SUBJECT,false,time,
                                  &nested,depth+1u,out);
            return quantifier_node(out,quantifier.logic,slot,body);
        }
    }
    EquivalenceParts equivalence;
    CutStatus status=equivalence_parts(text,&equivalence);
    if (status==BAD_GROUP) return -1;
    if (status==CUT_FOUND) {
        int left=read_formula_node(header,names,equivalence.first,true,prior,implicit,time,bindings,
                                  depth+1u,out);
        if (left<0) return -1;
        int right=read_formula_node(header,names,equivalence.second,false,out->nodes[left].subject,true,
                                    time,bindings,depth+1u,out);
        if (right<0) return -1;
        return formula_equivalence(out,left,right);
    }
    ImplicationParts implication;
    status=implication_parts(text,true,&implication);
    if (status==BAD_GROUP) return -1;
    if (status==CUT_FOUND) {
        /* Parse the syntactic order first so a local omission can inherit
           the subject even when a necessary condition reverses the arrow. */
        int left=read_formula_node(header,names,implication.first,true,prior,implicit,time,bindings,depth+1u,out);
        if (left<0) return -1;
        int right=read_formula_node(header,names,implication.second,implication.necessary,
            out->nodes[left].subject,true,time,bindings,depth+1u,out);
        int index=formula_node(out,GROUND_IF);
        if (right<0 || index<0) return -1;
        GroundNode *node=&out->nodes[index];
        (void)formula_append(out,node,implication.reverse ? right : left);
        (void)formula_append(out,node,implication.reverse ? left : right);
        return index;
    }
    Cut cut;
    const char *const *joins=logical_joins;
    size_t join_count=LOGICAL_OR_FIRST;
    bool disjunction=false;
    status=cut_at(text,logical_joins+LOGICAL_OR_FIRST,
                  sizeof logical_joins/sizeof *logical_joins-LOGICAL_OR_FIRST,&cut);
    if (status==BAD_GROUP) return -1;
    if (status==CUT_FOUND) {
        disjunction=true;
        joins=logical_joins+LOGICAL_OR_FIRST;
        join_count=sizeof logical_joins/sizeof *logical_joins-LOGICAL_OR_FIRST;
    } else status=cut_at(text,joins,join_count,&cut);
    if (status==BAD_GROUP) return -1;
    if (status==CUT_FOUND) {
        int index=formula_node(out,disjunction ? GROUND_OR : GROUND_AND);
        if (index<0) return -1;
        GroundNode *node=&out->nodes[index];
        do {
            size_t end=status==CUT_FOUND ? cut.offset : text.bytes;
            bool member_bare=bare || (!disjunction && status==CUT_FOUND && cut.tag<2u);
            int child=read_formula_node(header,names,section(text,0,end),member_bare,prior,implicit,
                                        time,bindings,depth+1u,out);
            if (!formula_append(out,node,child)) return -1;
            if (status==NO_CUT) return index;
            text=continuation(section(text,end+cut.width,text.bytes));
            prior=node->subject;
            implicit=true;
            status=cut_at(text,joins,join_count,&cut);
        } while (status!=BAD_GROUP);
        return -1;
    }
    Slice negative=text;
    bool symbol_negation=remove_prefix(&negative,"¬") || remove_prefix(&negative,"!");
    bool japanese_negation=!symbol_negation && remove_prefix(&negative,"否定");
    bool english_negation=!symbol_negation && !japanese_negation && remove_english_word(&negative,"not");
    if (symbol_negation || japanese_negation || english_negation) {
        Slice operand=trim(negative);
        if (japanese_negation) {
            if (!group_body(operand,&inner)) return -1;
            operand=inner;
        } else if (group_body(operand,&inner)) operand=inner;
        if (!operand.bytes) return -1;
        int child=read_formula_node(header,names,operand,bare,prior,implicit,time,bindings,depth+1u,out);
        int index=formula_node(out,GROUND_NOT);
        if (index<0 || !formula_append(out,&out->nodes[index],child)) return -1;
        return index;
    }
    Slice nested_time;
    status=time_qualifier(header,text,&inner,&nested_time);
    if (status==BAD_GROUP || (status==CUT_FOUND && time.bytes)) return -1;
    if (status==CUT_FOUND)
        return read_formula_node(header,names,inner,bare,names ? UNBOUND_SUBJECT : prior,
                                 !names && implicit,nested_time,bindings,depth+1u,out);
    if (header->attribution && names) {
        AttributionParts report;
        status=attribution_parts(text,implicit && prior!=UNBOUND_SUBJECT,&report);
        if (status==BAD_GROUP) return -1;
        if (status==CUT_FOUND)
            return read_attribution(header,names,&report,time,bindings,prior,implicit,depth,out);
    }
    int index=formula_node(out,GROUND_ATOM);
    if (index<0) return -1;
    GroundNode *node=&out->nodes[index];
    if (!read_atom(header,names,text,bare,prior,implicit,time,bindings,0,&node->atom)) return -1;
    if (node->atom.count==1u && (!names || node->atom.has_subject)) node->subject=node->atom.roles[0];
    return index;
}

static uint32_t write_formula_node(MdWriter *w, const MdRelDocHeader *header, const GroundFormula *formula,
                                   int index, unsigned depth, size_t *json_nodes, bool quoted)
{
    const GroundNode *node=&formula->nodes[index];
    bool negate_atom=false;
    if (quoted && node->logic==GROUND_NOT) {
        const GroundNode *child=&formula->nodes[node->children[0]];
        if (child->logic==GROUND_NOT)
            return write_formula_node(w,header,formula,child->children[0],depth,json_nodes,true);
        if (child->logic==GROUND_ATOM) {
            node=child;
            negate_atom=true;
        }
    }
    bool bound=quantifier_logic(node->logic);
    size_t needed=node->logic==GROUND_ATOM ? 4u+3u*node->atom.count : bound ? 4u : 3u;
    if (depth>FORMULA_DEPTH || needed>MD_JSON_NODES-*json_nodes) { w->ok=false;return 0; }
    *json_nodes+=needed;
    if (node->logic==GROUND_ATOM) {
        if (!negate_atom) return write_atom(w,header,&node->atom);
        GroundAtom atom=node->atom;
        atom.negative=!atom.negative;
        return write_atom(w,header,&atom);
    }
    static const char *const operators[]={NULL,"連言","選言","否定","含意","全称","存在"};
    md_write(w,"{\"論理\":");
    const char *op=operators[node->logic];
    md_quote_n(w,op,strlen(op));
    if (bound) {
        md_write(w,",\"変数\":");
        const char *name=bound_identifier(node->binder);
        md_quote_n(w,name,2u);
    }
    md_write(w,",\"対象\":[");
    uint32_t aliases=0;
    for (size_t i=0;i<node->count && w->ok;++i) {
        if (i) md_write(w,",");
        aliases|=write_formula_node(w,header,formula,node->children[i],depth+1u,json_nodes,quoted);
    }
    md_write(w,"]}");
    return aliases;
}

static bool formula_wire(MdWriter *w, const MdRelDocHeader *header, const GroundFormula *formula,
                          uint32_t *aliases)
{
    size_t json_nodes=0;
    *aliases=write_formula_node(w,header,formula,formula->root,0,&json_nodes,false);
    return w->ok;
}

static bool document_shape(const GroundFormula *formula, int index, bool rules, bool negative);

static bool quantifier_body_shape(const GroundFormula *formula, const GroundNode *binder, bool negative)
{
    int index=binder->children[0];
    const GroundNode *body=&formula->nodes[index];
    while (body->logic==GROUND_NOT) {
        negative=!negative;
        index=body->children[0];
        body=&formula->nodes[index];
    }
    if (quantifier_logic(body->logic))
        return quantifier_body_shape(formula,body,negative);
    bool rule=!negative && body->logic==GROUND_IF;
    return document_shape(formula,index,rule,negative);
}

static bool goal_shape(const GroundFormula *formula, int index, bool negative, bool outer, bool multiple)
{
    const GroundNode *node=&formula->nodes[index];
    if (node->logic==GROUND_ATOM) return true;
    if (node->logic==GROUND_NOT) return goal_shape(formula,node->children[0],!negative,outer,multiple);
    if (quantifier_logic(node->logic))
        return multiple ? goal_shape(formula,node->children[0],negative,true,multiple) :
                          outer && quantifier_body_shape(formula,node,negative);
    if (node->logic==GROUND_IF)
        return (negative || document_shape(formula,node->children[0],false,false)) &&
               goal_shape(formula,node->children[0],false,false,multiple) &&
               goal_shape(formula,node->children[1],negative,false,multiple);
    for (size_t i=0;i<node->count;++i)
        if (!goal_shape(formula,node->children[i],negative,false,multiple)) return false;
    return true;
}

MdRelDocStatus md_rel_doc_formula_goal(MdRelDocHeader *header, const char *text, size_t bytes,
                                       char wire[MD_REL_DOC_WIRE_CAP], size_t *written, uint32_t *alias_mask)
{
    if (!header || !text || !wire || !written || !alias_mask || (!header->local && !header->time.witness.end))
        return MD_REL_DOC_INVALID;
    *written=0;
    *alias_mask=0;
    Slice input={text,bytes};
    if (!formula_size(input)) return MD_REL_DOC_INVALID;
    input=trim(input);
    (void)remove_suffix(&input,"。");
    if (header->quantifier_depth>MD_REL_DOCUMENT_BINDERS) return MD_REL_DOC_INVALID;
    GroundFormula formula={.binder_limit=header->quantifier_depth};
    MdRelDocLocalNames *names=header->local ? &header->names : NULL;
    formula.root=read_formula_node(header,names,input,false,UNBOUND_SUBJECT,false,(Slice){0},NULL,0,&formula);
    if (formula.root<0) return formula.limited || (names && names->full) ? MD_REL_DOC_LIMIT : MD_REL_DOC_INCOMPLETE;
    bool multiple=formula.binder_limit>1u;
    if (!goal_shape(&formula,formula.root,false,true,multiple) ||
        !goal_shape(&formula,formula.root,true,true,multiple))
        return MD_REL_DOC_INCOMPLETE;
    if (names && names->count>MD_REL_DOC_LOCAL_NAME_LIMIT) return MD_REL_DOC_LIMIT;
    MdWriter w={wire,0,MD_REL_DOC_WIRE_CAP,true};
    if (!formula_wire(&w,header,&formula,alias_mask)) return MD_REL_DOC_LIMIT;
    *written=w.len;
    return MD_REL_DOC_OK;
}

static bool exception_parts(Slice *text, bool *exclusion)
{
    if (!remove_prefix(text,"ただし") && !remove_prefix(text,"但し")) return false;
    *text=continuation(*text);
    static const char *const exclusions[]={"な場合を除く","の場合を除く","場合を除く","なときを除く","ときを除く",
                                          "場合は除く","ときは除く","場合除く","とき除く"};
    *exclusion=any_suffix(text,exclusions,sizeof exclusions/sizeof *exclusions);
    return true;
}

static bool read_exception(const MdRelDocHeader *header, Slice formula, GroundStatement *out)
{
    bool exclusion;
    if (!exception_parts(&formula,&exclusion)) return false;
    if (exclusion) {
        *out=(GroundStatement){0};
        if (!read_atom(header,NULL,formula,true,UNBOUND_SUBJECT,false,
                       (Slice){0},NULL,0,&out->before[0])) return false;
        out->count_before=1u;
        return true;
    }
    return read_statement(header,formula,UNBOUND_SUBJECT,out) && out->count_before==1u;
}

static bool emit_statement(const MdRelDocHeader *header, const GroundStatement *statement,
                            MdJsonSpan witness, MdRelDocVisit visit, void *context)
{
    for (size_t i=0;i<statement->count_after;++i) {
        char wire[MD_REL_DOC_WIRE_CAP];
        MdWriter w={wire,0,sizeof wire,true};
        uint32_t aliases=0;
        if (statement->count_before) {
            md_write(&w,"{\"前件\":[");
            for (size_t j=0;j<statement->count_before;++j) {
                if (j) md_write(&w,",");
                aliases|=write_atom(&w,header,&statement->before[j]);
            }
            md_write(&w,"],\"後件\":");
        }
        aliases|=write_atom(&w,header,&statement->after[i]);
        if (statement->count_before) md_write(&w,"}");
        if (!w.ok || !visit(context,wire,w.len,witness,aliases)) return false;
    }
    return true;
}

static bool apply_exception(GroundStatement *base, const GroundStatement *exception)
{
    if (!base->count_before || base->count_before==MD_REL_DOCUMENT_PREMISES || exception->count_before!=1u)
        return false;
    GroundAtom positive=exception->before[0];
    positive.negative=!positive.negative;
    base->before[base->count_before++]=positive;
    return true;
}

static bool document_shape(const GroundFormula *formula, int index, bool rules, bool negative)
{
    const GroundNode *node=&formula->nodes[index];
    if (node->logic==GROUND_ATOM) return true;
    if (node->logic==GROUND_NOT)
        return document_shape(formula,node->children[0],rules,!negative);
    if (quantifier_logic(node->logic)) return rules && quantifier_body_shape(formula,node,negative);
    if (node->logic==GROUND_IF)
        return (negative || rules) && document_shape(formula,node->children[0],false,false) &&
               document_shape(formula,node->children[1],false,negative);
    bool conjunctive=(node->logic==GROUND_AND)!=negative;
    for (size_t i=0;i<node->count;++i)
        if (!document_shape(formula,node->children[i],rules && conjunctive,negative)) return false;
    return true;
}

static bool formula_contains_quantifier(const GroundFormula *formula, int index)
{
    const GroundNode *node=&formula->nodes[index];
    if (quantifier_logic(node->logic)) return true;
    for (size_t i=0;i<node->count;++i)
        if (formula_contains_quantifier(formula,node->children[i])) return true;
    return false;
}

static bool read_formula_material(const MdRelDocHeader *header, MdRelDocLocalNames *names,
                                   Slice text, unsigned prior, bool exception, GroundFormula *out)
{
    unsigned binders=header->quantifier_depth;
    *out=(GroundFormula){.root=-1,.binder_limit=binders};
    if (!formula_size(text) || (exception && !exception_parts(&text,&out->exception_only))) return false;
    size_t names_before=names ? names->count : 0u;
    out->root=read_formula_node(header,names,text,out->exception_only,prior,false,(Slice){0},NULL,0,out);
    bool valid_shape=out->root>=0 && document_shape(out,out->root,!out->exception_only,false);
    if (!valid_shape && out->root>=0 && binders>1u)
        out->unsupported_quantified_material=formula_contains_quantifier(out,out->root);
    bool usable=valid_shape &&
                (!exception || out->exception_only || out->nodes[out->root].logic==GROUND_IF);
    if (!usable && names) names->count=names_before;
    return usable;
}

static int copy_formula_node(GroundFormula *to, const GroundFormula *from, int index)
{
    const GroundNode *node=&from->nodes[index];
    int at=formula_node(to,node->logic);
    if (at<0) return -1;
    GroundNode *copy=&to->nodes[at];
    copy->atom=node->atom;
    copy->binder=node->binder;
    copy->subject=node->subject;
    for (size_t i=0;i<node->count;++i) {
        int child=copy_formula_node(to,from,node->children[i]);
        if (!formula_append(to,copy,child)) return -1;
    }
    return at;
}

static bool guard_formula(GroundFormula *base, const GroundFormula *exception)
{
    GroundNode *rule=&base->nodes[base->root];
    if (rule->logic!=GROUND_IF) return false;
    int predicate=exception->exception_only ? exception->root : exception->nodes[exception->root].children[0];
    int guard=copy_formula_node(base,exception,predicate);
    int negation=formula_node(base,GROUND_NOT);
    int premise=formula_node(base,GROUND_AND);
    if (guard<0 || negation<0 || premise<0) return false;
    (void)formula_append(base,&base->nodes[negation],guard);
    (void)formula_append(base,&base->nodes[premise],rule->children[0]);
    (void)formula_append(base,&base->nodes[premise],negation);
    rule->children[0]=premise;
    return true;
}

typedef union { GroundFormula expression; GroundStatement relations; } DocumentStatement;

static bool read_material(const MdRelDocHeader *header, MdRelDocLocalNames *names, Slice text, unsigned prior,
                          bool formulas, bool exception, DocumentStatement *out)
{
    if (formulas) return read_formula_material(header,names,text,prior,exception,&out->expression);
    return exception ? read_exception(header,text,&out->relations) :
                       read_statement(header,text,prior,&out->relations);
}

static MdRelDocStatus material_failure(const DocumentStatement *statement, bool formulas)
{
    if (!formulas) return MD_REL_DOC_OK;
    if (statement->expression.limited) return MD_REL_DOC_LIMIT;
    if (statement->expression.unsupported_quantified_material) return MD_REL_DOC_INVALID;
    return MD_REL_DOC_OK;
}

static bool join_exception(DocumentStatement *base, const DocumentStatement *exception, bool formulas)
{
    return formulas ? guard_formula(&base->expression,&exception->expression) :
                      apply_exception(&base->relations,&exception->relations);
}

static unsigned material_subject(const DocumentStatement *statement, bool formulas)
{
    if (formulas) return statement->expression.nodes[statement->expression.root].subject;
    return unambiguous_subject(statement->relations.after,statement->relations.count_after);
}

static bool emit_material(const MdRelDocHeader *header, const DocumentStatement *statement, bool formulas,
                           MdJsonSpan witness, MdRelDocVisit visit, void *context)
{
    if (!formulas) return emit_statement(header,&statement->relations,witness,visit,context);
    if (header->local && header->names.count>MD_REL_DOC_LOCAL_NAME_LIMIT) return false;
    if (statement->expression.exception_only) return true;
    char wire[MD_REL_DOC_WIRE_CAP];
    MdWriter w={wire,0,sizeof wire,true};
    uint32_t aliases;
    return formula_wire(&w,header,&statement->expression,&aliases) && visit(context,wire,w.len,witness,aliases);
}

static void report_issue(const MdRelDocHeader *header,MdRelDocIssue issue,Slice raw)
{
    if (header->issue_visit)
        header->issue_visit(header->issue_context,issue,position(header->source,raw));
}

static MdRelDocStatus visit_document(const MdRelDocHeader *header, MdRelDocLocalNames *names,
                                     MdRelDocVisit visit, void *context, size_t *skipped, bool formulas)
{
    if (!header || !header->source || !visit || !skipped || header->body>header->bytes)
        return MD_REL_DOC_INVALID;
    *skipped=0;
    Slice rest={header->source+header->body,header->bytes-header->body}, line, raw;
    DocumentStatement pending={0};
    MdJsonSpan saved={0};
    Slice pending_raw={0};
    size_t names_before_pending=0;
    CutStatus status;
    unsigned subject=UNBOUND_SUBJECT;
    while ((status=passage(&rest,&line,&raw))==CUT_FOUND) {
        MdJsonSpan witness=position(header->source,line);
        bool heading=starts(line,"#");
        static const char *const except_words[]={"ただし","但し","例外"};
        Cut marker;
        CutStatus limited=cut_at(line,except_words,sizeof except_words/sizeof *except_words,&marker);
        if (limited==BAD_GROUP) return MD_REL_DOC_INVALID;
        bool attached=!heading && (exception_lead(line) || (limited==CUT_FOUND && !marker.offset));
        if (attached) {
            DocumentStatement exception={0};
            if (saved.end && read_material(header,names,line,UNBOUND_SUBJECT,formulas,true,&exception) &&
                join_exception(&pending,&exception,formulas)) {
                if (!emit_material(header,&pending,formulas,(MdJsonSpan){saved.begin,witness.end},visit,context) ||
                    !emit_material(header,&exception,formulas,witness,visit,context)) return MD_REL_DOC_LIMIT;
            } else {
                MdRelDocStatus failure=material_failure(&exception,formulas);
                if (failure==MD_REL_DOC_OK && saved.end) failure=material_failure(&pending,formulas);
                if (failure!=MD_REL_DOC_OK) return failure;
                *skipped+=saved.end ? 2u : 1u;
                if (saved.end) {
                    report_issue(header,MD_REL_DOC_ISSUE_PRECEDING_CONDITION,pending_raw);
                    if (names) names->count=names_before_pending;
                }
                report_issue(header,MD_REL_DOC_ISSUE_UNADOPTED_EXCEPTION,raw);
            }
            if (formulas && (pending.expression.limited || exception.expression.limited))
                return MD_REL_DOC_LIMIT;
            if (names && names->full) return MD_REL_DOC_LIMIT;
            saved=(MdJsonSpan){0};
            subject=UNBOUND_SUBJECT;
            continue;
        }
        if (saved.end && !emit_material(header,&pending,formulas,saved,visit,context)) return MD_REL_DOC_LIMIT;
        saved=(MdJsonSpan){0};
        if (heading) {
            if (header->premise_scope) ++*skipped;
            report_issue(header,MD_REL_DOC_ISSUE_HEADING,raw);
            subject=UNBOUND_SUBJECT;
            continue;
        }
        names_before_pending=names ? names->count : 0u;
        if (limited==CUT_FOUND) {
            Slice base=trim(section(line,0,marker.offset)), exception_text=section(line,marker.offset,line.bytes);
            if (!remove_suffix(&base,"、")) (void)remove_suffix(&base,",");
            DocumentStatement exception={0};
            if (read_material(header,names,trim(base),subject,formulas,false,&pending) &&
                read_material(header,names,exception_text,UNBOUND_SUBJECT,formulas,true,&exception) &&
                join_exception(&pending,&exception,formulas)) {
                if (!emit_material(header,&pending,formulas,witness,visit,context) ||
                    !emit_material(header,&exception,formulas,position(header->source,exception_text),visit,context))
                    return MD_REL_DOC_LIMIT;
            } else {
                MdRelDocStatus failure=material_failure(&pending,formulas);
                if (failure==MD_REL_DOC_OK) failure=material_failure(&exception,formulas);
                if (failure!=MD_REL_DOC_OK) return failure;
                ++*skipped;
                if (names) names->count=names_before_pending;
                report_issue(header,MD_REL_DOC_ISSUE_INLINE_EXCEPTION,raw);
            }
            if (formulas && (pending.expression.limited || exception.expression.limited))
                return MD_REL_DOC_LIMIT;
            if (names && names->full) return MD_REL_DOC_LIMIT;
            subject=UNBOUND_SUBJECT;
            continue;
        }
        if (read_material(header,names,line,subject,formulas,false,&pending)) {
            saved=witness;
            pending_raw=raw;
            subject=material_subject(&pending,formulas);
        } else {
            MdRelDocStatus failure=material_failure(&pending,formulas);
            if (failure!=MD_REL_DOC_OK) return failure;
            if (names && names->full) return MD_REL_DOC_LIMIT;
            ++*skipped;
            report_issue(header,MD_REL_DOC_ISSUE_UNREAD,raw);
            subject=UNBOUND_SUBJECT;
        }
    }
    if (status==BAD_GROUP || (header->premise_scope && *skipped)) return MD_REL_DOC_INVALID;
    if (saved.end && !emit_material(header,&pending,formulas,saved,visit,context)) return MD_REL_DOC_LIMIT;
    return MD_REL_DOC_OK;
}

MdRelDocStatus md_rel_doc_each(const MdRelDocHeader *header, MdRelDocVisit visit, void *context, size_t *skipped)
{
    if (header && header->local) return MD_REL_DOC_INVALID;
    return visit_document(header,NULL,visit,context,skipped,false);
}

MdRelDocStatus md_rel_doc_each_formula(MdRelDocHeader *header, MdRelDocVisit visit,
                                       void *context, size_t *skipped)
{
    MdRelDocLocalNames *names=header && header->local ? &header->names : NULL;
    return visit_document(header,names,visit,context,skipped,true);
}
