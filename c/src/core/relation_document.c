#include "relation_document.h"
#include "relation.h"
#include "../common/artifact.h"

#include <string.h>

enum { FIELD_LIMIT = 64, DOCUMENT_LIMIT = 16000, PASSAGE_LIMIT = 64,
       GROUP_LIMIT = 32, FORMULA_LIMIT = 4096, FORMULA_DEPTH = 12,
       ROLE_LIMIT = 4, HEAD_LIMIT = 8, LABEL_LIMIT = 80 };

typedef struct { const char *text; size_t bytes; } Slice;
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

static bool label_valid(Slice text, bool subject)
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
        "はず","予定","推定","おそらく","恐らく","必要十分","のみ","限り","除く","除き",
        "である","ではない","じゃない","じゃありません","すべての","全ての","一部の","任意の"
    };
    if (contains_any(text,operators,sizeof operators/sizeof *operators)) return false;
    if (!subject) return true;
    static const char *const particles[] = {"と","が","は"};
    static const char *const pronouns[] = {"それ","これ","同装置","同対象","彼","彼女","同者",
                                          "あれ","私","わたし","あなた","前者","後者"};
    if (contains_any(text,particles,sizeof particles/sizeof *particles)) return false;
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
            for (size_t i=0;i<count;++i) if (starts(section(text,here,text.bytes),words[i])) {
                *out=(Cut){here,strlen(words[i]),(unsigned)i};
                return CUT_FOUND;
            }
        }
    }
    return depth ? BAD_GROUP : NO_CUT;
}

static CutStatus passage(Slice *remaining, Slice *out)
{
    static const char *const separators[] = {"。","\r\n","\n","\r","；",";"};
    while (remaining->bytes) {
        Cut cut;
        CutStatus status=cut_at(*remaining,separators,sizeof separators/sizeof *separators,&cut);
        if (status==BAD_GROUP) return status;
        size_t end=status==CUT_FOUND ? cut.offset : remaining->bytes;
        *out=trim(section(*remaining,0,end));
        *remaining=section(*remaining,end+(status==CUT_FOUND ? cut.width : 0u),remaining->bytes);
        if (out->bytes) return CUT_FOUND;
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

static bool scoped_key(const MdRelDocHeader *header, MdRelDocAlias *alias)
{
    const MdRelDocField *fields[] = {&header->system,&header->time,&header->condition,&alias->id};
    char tuple[4u*(FIELD_LIMIT*4u*2u+4u)+2u];
    MdWriter writer={tuple,0,sizeof tuple,true};
    md_write(&writer,"[");
    for (size_t i=0;i<sizeof fields/sizeof *fields;++i) {
        Slice value=referenced(header,fields[i]->value);
        if (i) md_write(&writer,",");
        md_quote_n(&writer,value.text,value.bytes);
    }
    md_write(&writer,"]");
    return writer.ok && md_artifact_sha256(tuple,writer.len,alias->key);
}

static bool add_alias(MdRelDocHeader *header, Slice alias, Slice id, MdJsonSpan witness)
{
    for (size_t i=0;i<header->alias_count;++i) {
        const MdRelDocAlias *known=&header->aliases[i];
        if (equal(referenced(header,known->name),alias)) return equal(referenced(header,known->id.value),id);
    }
    if (header->alias_count==MD_REL_DOC_ALIAS_LIMIT) return false;
    header->aliases[header->alias_count++]=(MdRelDocAlias){.name=position(header->source,alias),
        .id={position(header->source,id),witness}};
    return true;
}

static bool exception_lead(Slice text)
{
    return starts(text,"ただし") || starts(text,"但し") || starts(text,"例外") ||
           starts(text,"ただ") || starts(text,"しかし");
}

MdRelDocStatus md_rel_doc_header(const char *source, size_t bytes, MdRelDocHeader *out)
{
    if (!out) return MD_REL_DOC_INVALID;
    *out=(MdRelDocHeader){.source=source,.bytes=bytes,.body=bytes};
    if (!source || !bytes || bytes>DOCUMENT_LIMIT*4u || !md_utf8_valid(source,bytes) ||
        memchr(source,'\0',bytes)) return MD_REL_DOC_INVALID;
    size_t size=0;
    for (size_t at=0;at<bytes;) {
        (void)codepoint(source,&at);
        if (++size>DOCUMENT_LIMIT) return MD_REL_DOC_LIMIT;
    }
    static const char *const labels[] = {"識別体系","時点","適用条件"};
    MdRelDocField *fields[]={&out->system,&out->time,&out->condition};
    Slice rest={source,bytes}, line;
    size_t count=0;
    bool previous_declaration=false, body=false;
    CutStatus status;
    while ((status=passage(&rest,&line))==CUT_FOUND) {
        if (++count>PASSAGE_LIMIT) return MD_REL_DOC_LIMIT;
        Slice declaration=line;
        MdJsonSpan witness=position(source,line);
        bool alias=remove_prefix(&declaration,"対象");
        alias=alias && starts(trim(declaration),"「");
        size_t field=0;
        if (!alias) {
            declaration=line;
            for (;field<sizeof fields/sizeof *fields;++field) {
                Slice candidate=line;
                if (!remove_prefix(&candidate,labels[field])) continue;
                if (starts(trim(candidate),"は")) {
                    declaration=candidate;
                    (void)remove_prefix(&declaration,"は");
                    break;
                }
            }
        }
        if (!alias && field==sizeof fields/sizeof *fields) {
            if (previous_declaration && exception_lead(line)) {
                out->problem=witness;
                return MD_REL_DOC_INVALID;
            }
            previous_declaration=false;
            if (!body && !starts(line,"#")) {
                body=true;
                out->body=witness.begin;
            }
            continue;
        }
        if (body) {
            out->problem=witness;
            return MD_REL_DOC_INVALID;
        }
        Slice first={0},second={0};
        bool valid=quote(&declaration,&first);
        if (valid && alias) {
            valid=label_valid(first,true) && remove_prefix(&declaration,"の識別子は") &&
                  quote(&declaration,&second) && declaration_end(declaration);
            if (valid && !add_alias(out,first,second,witness)) valid=false;
        } else if (valid) valid=declaration_end(declaration) && scope_field(out,fields[field],first,witness);
        if (!valid) {
            out->problem=witness;
            return MD_REL_DOC_INVALID;
        }
        previous_declaration=true;
    }
    if (status==BAD_GROUP) return MD_REL_DOC_INVALID;
    if (!out->system.witness.end || !out->time.witness.end || !out->condition.witness.end ||
        !out->alias_count) return MD_REL_DOC_INCOMPLETE;
    for (size_t i=0;i<out->alias_count;++i)
        if (!scoped_key(out,&out->aliases[i])) return MD_REL_DOC_INVALID;
    return MD_REL_DOC_OK;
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
    bool negative;
} GroundAtom;

typedef struct {
    GroundAtom before[MD_REL_DOCUMENT_PREMISES], after[HEAD_LIMIT];
    size_t count_before, count_after;
} GroundStatement;

static unsigned alias_index(const MdRelDocHeader *header, Slice name)
{
    for (size_t i=0;i<header->alias_count;++i)
        if (equal(name,referenced(header,header->aliases[i].name))) return (unsigned)i;
    return MD_REL_DOC_ALIAS_LIMIT;
}

static bool is_anaphor(Slice text)
{
    static const char *const words[]={"それ","これ","同装置","同対象"};
    for (size_t i=0;i<sizeof words/sizeof *words;++i)
        if (equal(text,(Slice){words[i],strlen(words[i])})) return true;
    return false;
}

static bool group_body(Slice text, Slice *out)
{
    if (remove_prefix(&text,"(")) {
        if (!remove_suffix(&text,")")) return false;
    } else if (!remove_prefix(&text,"（") || !remove_suffix(&text,"）")) return false;
    Cut scratch;
    if (cut_at(text,NULL,0,&scratch)==BAD_GROUP) return false;
    *out=trim(text);
    return out->bytes!=0;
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

static bool predicate_key(Slice stem, const char *ending, bool timed, char out[65])
{
    if (!label_valid(stem,false)) return false;
    /* Distinguish ordinary documented predicates from names, existing C20
       predicates and explicitly temporal forms. The signed argument tuple
       remains visible in the normal atom roles. */
    char key[LABEL_LIMIT*4u+40u];
    MdWriter writer={key,0,sizeof key,true};
    md_write(&writer,timed ? "document-predicate-time:" : "document-predicate:");
    if (stem.bytes>=writer.cap-writer.len) return false;
    memcpy(writer.buf+writer.len,stem.text,stem.bytes);
    writer.len+=stem.bytes;
    writer.buf[writer.len]='\0';
    if (ending) md_write(&writer,ending);
    return writer.ok && md_artifact_sha256(key,writer.len,out);
}

typedef struct { const char *form,*lemma; bool negative; } PredicateForm;

static bool state_predicate(Slice text, bool bare, bool timed, GroundAtom *out)
{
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
    for (size_t i=0;i<sizeof suffixes/sizeof *suffixes;++i) {
        Slice root=text;
        if (!remove_suffix(&root,suffixes[i].form)) continue;
        if (!predicate_key(trim(root),suffixes[i].lemma,timed,out->relation)) return false;
        out->negative=suffixes[i].negative;
        return true;
    }
    return bare && predicate_key(text,NULL,timed,out->relation);
}

static bool function_atom(const MdRelDocHeader *header, Slice formula, bool timed, GroundAtom *out)
{
    size_t opening=0;
    while (opening<formula.bytes && !starts(section(formula,opening,formula.bytes),"(") &&
           !starts(section(formula,opening,formula.bytes),"（"))
        (void)codepoint(formula.text,&opening);
    if (opening==formula.bytes) return false;
    Slice args;
    if (!group_body(section(formula,opening,formula.bytes),&args) ||
        !predicate_key(trim(section(formula,0,opening)),NULL,timed,out->relation)) return false;
    static const char *const separators[]={",","、","，"};
    Cut cut;
    CutStatus status;
    do {
        if (out->count==ROLE_LIMIT) return false;
        status=cut_at(args,separators,sizeof separators/sizeof *separators,&cut);
        if (status==BAD_GROUP) return false;
        size_t end=status==CUT_FOUND ? cut.offset : args.bytes;
        unsigned index=alias_index(header,trim(section(args,0,end)));
        if (index==MD_REL_DOC_ALIAS_LIMIT) return false;
        out->roles[out->count++]=index;
        if (status==CUT_FOUND) args=section(args,end+cut.width,args.bytes);
    } while (status==CUT_FOUND);
    return true;
}

static bool read_atom(const MdRelDocHeader *header, Slice formula, bool bare, unsigned prior,
                      bool implicit, bool timed, unsigned depth, GroundAtom *out)
{
    if (depth>FORMULA_DEPTH) return false;
    formula=trim(formula);
    if (!formula.bytes) return false;
    Slice inside;
    if (group_body(formula,&inside))
        return read_atom(header,inside,bare,prior,implicit,timed,depth+1u,out);
    Slice tail=formula;
    if (remove_prefix(&tail,"否定")) {
        if (!group_body(trim(tail),&inside) ||
            !read_atom(header,inside,bare,prior,implicit,timed,depth+1u,out)) return false;
        out->negative=!out->negative;
        return true;
    }
    tail=formula;
    Slice time={0};
    if (remove_prefix(&tail,"時点") && quote(&tail,&time)) {
        if (!remove_prefix(&tail,"では")) return false;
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
    if (time.bytes) {
        if (timed || !equal(time,referenced(header,header->time.value)) ||
            !group_body(trim(tail),&inside)) return false;
        return read_atom(header,inside,bare,prior,implicit,true,depth+1u,out);
    }
    *out=(GroundAtom){0};
    static const char *const particles[]={"は","が"};
    Cut topic;
    CutStatus status=cut_at(formula,particles,sizeof particles/sizeof *particles,&topic);
    if (status==BAD_GROUP) return false;
    unsigned subject=prior;
    Slice predicate=formula;
    if (status==CUT_FOUND) {
        Slice name=trim(section(formula,0,topic.offset));
        subject=is_anaphor(name) ? prior : alias_index(header,name);
        predicate=section(formula,topic.offset+topic.width,formula.bytes);
    } else {
        if (function_atom(header,formula,timed,out)) return true;
        if (!implicit) return false;
    }
    if (subject==MD_REL_DOC_ALIAS_LIMIT || !state_predicate(predicate,bare,timed,out)) return false;
    out->count=1u;
    out->roles[0]=subject;
    return true;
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
        mask|=UINT32_C(1)<<alias;
        if (i) md_write(w,",");
        md_write(w,keys[i]);
        md_write(w,":{\"種別\":\"対象\",\"識別\":");
        md_quote_n(w,header->aliases[alias].key,64u);
        md_write(w,"}");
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
    if (!read_atom(header,formula,false,MD_REL_DOC_ALIAS_LIMIT,false,false,0,&atom))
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
    if (!count || atoms[0].count!=1u) return MD_REL_DOC_ALIAS_LIMIT;
    unsigned first=atoms[0].roles[0];
    for (size_t i=1;i<count;++i)
        if (atoms[i].count!=1u || atoms[i].roles[0]!=first) return MD_REL_DOC_ALIAS_LIMIT;
    return first;
}

static bool read_conjunction(const MdRelDocHeader *header, Slice formula, bool bare,
                              unsigned prior, bool implicit, unsigned depth,
                              GroundAtom *atoms, size_t capacity, size_t begin, size_t *used)
{
    if (depth>FORMULA_DEPTH) return false;
    formula=trim(formula);
    Slice inside;
    if (group_body(formula,&inside))
        return read_conjunction(header,inside,bare,prior,implicit,depth+1u,atoms,capacity,begin,used);
    static const char *const joins[]={"であり、","であり,","かつ","および"};
    Cut cut;
    CutStatus status=cut_at(formula,joins,sizeof joins/sizeof *joins,&cut);
    if (status==BAD_GROUP) return false;
    if (status==NO_CUT) {
        if (*used==capacity || !read_atom(header,formula,bare,prior,implicit,false,0,&atoms[*used]))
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

static bool read_statement(const MdRelDocHeader *header, Slice formula, unsigned prior, GroundStatement *out)
{
    *out=(GroundStatement){0};
    if (!formula_size(formula)) return false;
    Slice inside;
    for (unsigned depth=0;depth<FORMULA_DEPTH && group_body(formula,&inside);++depth) formula=inside;
    static const char *const purpose[]={"ためには"};
    Cut cut;
    CutStatus status=cut_at(formula,purpose,sizeof purpose/sizeof *purpose,&cut);
    if (status==BAD_GROUP) return false;
    if (status==CUT_FOUND) {
        static const char *const endings[]={"が必要である","は必要である","が必要です","は必要です","が必要","は必要"};
        Slice result=trim(section(formula,0,cut.offset));
        Slice requirement=continuation(section(formula,cut.offset+cut.width,formula.bytes));
        if (!any_suffix(&requirement,endings,sizeof endings/sizeof *endings)) return false;
        (void)remove_suffix(&result,"こと");
        (void)remove_suffix(&requirement,"こと");
        return read_rule_spans(header,result,requirement,true,prior,out);
    }
    static const char *const necessary[]={"ことは"};
    static const char *const necessary_end[]={"ための必要条件である","ための必要条件です","ための必要条件"};
    Slice inverse=formula;
    if (any_suffix(&inverse,necessary_end,sizeof necessary_end/sizeof *necessary_end)) {
        if (cut_at(inverse,necessary,sizeof necessary/sizeof *necessary,&cut)!=CUT_FOUND) return false;
        return read_rule_spans(header,section(inverse,cut.offset+cut.width,inverse.bytes),
                               section(inverse,0,cut.offset),true,prior,out);
    }
    static const char *const only[]={"な場合に限り","の場合に限り","場合に限り","なときに限り","ときに限り",
                                    "な場合のみ","の場合のみ","場合のみ","なときのみ","ときのみ"};
    status=cut_at(formula,only,sizeof only/sizeof *only,&cut);
    if (status==BAD_GROUP) return false;
    if (status==CUT_FOUND)
        return read_rule_spans(header,continuation(section(formula,cut.offset+cut.width,formula.bytes)),
                               section(formula,0,cut.offset),true,prior,out);
    status=cut_at(formula,conditional,sizeof conditional/sizeof *conditional,&cut);
    if (status==BAD_GROUP) return false;
    if (status==CUT_FOUND) {
        Slice condition=section(formula,0,cut.offset);
        if (!remove_prefix(&condition,"もしも")) (void)remove_prefix(&condition,"もし");
        return read_rule_spans(header,condition,continuation(section(formula,cut.offset+cut.width,formula.bytes)),
                               false,prior,out);
    }
    return read_conjunction(header,formula,false,prior,false,0,out->after,HEAD_LIMIT,0,&out->count_after);
}

static bool read_exception(const MdRelDocHeader *header, Slice formula, GroundStatement *out)
{
    if (!remove_prefix(&formula,"ただし") && !remove_prefix(&formula,"但し")) return false;
    formula=continuation(formula);
    static const char *const exclusions[]={"な場合を除く","の場合を除く","場合を除く","なときを除く","ときを除く",
                                          "場合は除く","ときは除く","場合除く","とき除く"};
    Slice condition=formula;
    if (any_suffix(&condition,exclusions,sizeof exclusions/sizeof *exclusions)) {
        *out=(GroundStatement){0};
        if (!read_atom(header,condition,true,MD_REL_DOC_ALIAS_LIMIT,false,false,0,&out->before[0])) return false;
        out->count_before=1u;
        return true;
    }
    return read_statement(header,formula,MD_REL_DOC_ALIAS_LIMIT,out) && out->count_before==1u;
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

MdRelDocStatus md_rel_doc_each(const MdRelDocHeader *header, MdRelDocVisit visit, void *context, size_t *skipped)
{
    if (!header || !header->source || !visit || !skipped || header->body>header->bytes)
        return MD_REL_DOC_INVALID;
    *skipped=0;
    Slice rest={header->source+header->body,header->bytes-header->body}, line;
    GroundStatement pending={0};
    MdJsonSpan saved={0};
    CutStatus status;
    unsigned subject=MD_REL_DOC_ALIAS_LIMIT;
    while ((status=passage(&rest,&line))==CUT_FOUND) {
        MdJsonSpan witness=position(header->source,line);
        bool heading=starts(line,"#");
        static const char *const except_words[]={"ただし","但し","例外"};
        Cut marker;
        CutStatus limited=cut_at(line,except_words,sizeof except_words/sizeof *except_words,&marker);
        if (limited==BAD_GROUP) return MD_REL_DOC_INVALID;
        bool attached=!heading && (exception_lead(line) || (limited==CUT_FOUND && !marker.offset));
        if (attached) {
            GroundStatement exception;
            if (saved.end && read_exception(header,line,&exception) && apply_exception(&pending,&exception)) {
                if (!emit_statement(header,&pending,(MdJsonSpan){saved.begin,witness.end},visit,context) ||
                    !emit_statement(header,&exception,witness,visit,context)) return MD_REL_DOC_LIMIT;
            } else *skipped+=saved.end ? 2u : 1u;
            saved=(MdJsonSpan){0};
            subject=MD_REL_DOC_ALIAS_LIMIT;
            continue;
        }
        if (saved.end && !emit_statement(header,&pending,saved,visit,context)) return MD_REL_DOC_LIMIT;
        saved=(MdJsonSpan){0};
        if (heading) {
            subject=MD_REL_DOC_ALIAS_LIMIT;
            continue;
        }
        if (limited==CUT_FOUND) {
            Slice base=trim(section(line,0,marker.offset)), exception_text=section(line,marker.offset,line.bytes);
            if (!remove_suffix(&base,"、")) (void)remove_suffix(&base,",");
            GroundStatement exception;
            if (read_statement(header,trim(base),subject,&pending) && read_exception(header,exception_text,&exception) &&
                apply_exception(&pending,&exception)) {
                if (!emit_statement(header,&pending,witness,visit,context) ||
                    !emit_statement(header,&exception,position(header->source,exception_text),visit,context))
                    return MD_REL_DOC_LIMIT;
            } else ++*skipped;
            subject=MD_REL_DOC_ALIAS_LIMIT;
            continue;
        }
        if (read_statement(header,line,subject,&pending)) {
            saved=witness;
            subject=unambiguous_subject(pending.after,pending.count_after);
        } else {
            ++*skipped;
            subject=MD_REL_DOC_ALIAS_LIMIT;
        }
    }
    if (status==BAD_GROUP) return MD_REL_DOC_INVALID;
    if (saved.end && !emit_statement(header,&pending,saved,visit,context)) return MD_REL_DOC_LIMIT;
    return MD_REL_DOC_OK;
}
