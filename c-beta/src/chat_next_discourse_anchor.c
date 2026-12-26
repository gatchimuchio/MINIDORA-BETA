/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_discourse.h"

/* 資料内部の明示範囲。段落・文・章という別の座標は互換ではない。
 * 位置指定を質問の雑音として捨てず、まず原文 span へ束縛する。 */
typedef enum {NDA_NONE,NDA_SENTENCE,NDA_PARAGRAPH,NDA_SECTION,NDA_LINE} NDAScope;
typedef struct {NDAScope kind;size_t ordinal;bool from_end;NDSpan heading,question;} NDARequest;
static unsigned nda_ordinal(const char*s,bool*end){
    static const char*const ord[]={"first","second","third","fourth","fifth","sixth","seventh","eighth","ninth","tenth","eleventh","twelfth"};
    *end=false;
    for(size_t j=0;j<sizeof ord/sizeof *ord;j++)if(!strcmp(s,ord[j]))return (unsigned)j+1;
    if(ND_IS(s,"last","final")){*end=true;return 1;}
    if(!strcmp(s,"penultimate")){*end=true;return 2;}
    size_t n=0,j=0;
    while(isdigit((unsigned char)s[j])){
        if(n>4096)return 0;
        n=n*10+(size_t)(s[j++]-'0');
    }
    if(n&&n<=4096&&(!s[j]||ND_IS(s+j,"st","nd","rd","th")))return (unsigned)n;
    return 0;
}
static NDAScope nda_kind(const char*s){
    if(!strcmp(s,"sentence"))return NDA_SENTENCE;
    if(!strcmp(s,"paragraph"))return NDA_PARAGRAPH;
    if(ND_IS(s,"section","subsection","chapter"))return NDA_SECTION;
    if(!strcmp(s,"line"))return NDA_LINE;
    return NDA_NONE;
}
static bool nda_delim(NDSpan s){
    for(const char*p=s.a;p<s.z;p++)if(!isspace((unsigned char)*p)&&!strchr(",;:",*p))return false;
    return true;
}
static bool nda_selector(NDSpan s,NDARequest*r){
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(s,w,ND_WORD_LIMIT),a=0;
    if(n<2)return false;
    if(ND_IS(w[a].key,"in","from","within"))a++;
    else if(a+1<n&&!strcmp(w[a].key,"according")&&!strcmp(w[a+1].key,"to"))a+=2;
    if(a<n&&!strcmp(w[a].key,"the"))a++;
    if(a+1>=n)return false;
    bool back=false;
    size_t ord=nda_ordinal(w[a].key,&back);
    NDAScope kind=NDA_NONE;
    if(ord){kind=nda_kind(w[a+1].key);a+=2;}
    else{
        kind=nda_kind(w[a].key);a++;
        if(kind==NDA_SECTION&&a<n&&ND_IS(w[a].key,"headed","titled","called","named")){
            a++;
            if(a==n||n-a>12)return false;
            NDSpan heading={w[a].s.a,w[n-1].s.z};
            r->kind=NDA_SECTION;r->heading=heading;return true;
        }
        if(kind==NDA_NONE||a>=n)return false;
        ord=nda_ordinal(w[a].key,&back);a++;
    }
    if(!ord||kind==NDA_NONE||kind==NDA_SECTION)return false;
    if(a<n&&a+2<n&&ND_IS(w[a].key,"of","in")&&!strcmp(w[a+1].key,"the")&&
       ND_IS(w[a+2].key,"text","passage","article","document","story"))a+=3;
    if(a!=n)return false;
    r->kind=kind;r->ordinal=ord;r->from_end=back;return true;
}
static NDARequest nda_parse(const char*q){
    NDARequest r={0};
    NDSpan s=nd_question(nd_text(q));NDWord w[ND_WORD_LIMIT];size_t n=nd_words(s,w,ND_WORD_LIMIT);
    if(n<3||strlen(q)>CHAT_QUERY_MAX)return r;
    /* Selector before the interrogative, with mandatory clause delimiter
       for section labels and optional delimiter for simple positional forms. */
    for(size_t j=2;j<n;j++){
        if(!ND_IS(w[j].key,"what","who","whom","whose","which","where","when","why","how",
           "did","do","does","is","are","was","were","has","have","had","can","could","will","would"))continue;
        NDARequest x={0};
        NDSpan sel={s.a,w[j-1].s.z};NDSpan sep={w[j-1].s.z,w[j].s.a};
        if(!nda_delim(sep)||!nda_selector(sel,&x))continue;
        if(x.kind==NDA_SECTION&&!memchr(sep.a,',',(size_t)(sep.z-sep.a))&&!memchr(sep.a,':',(size_t)(sep.z-sep.a)))continue;
        x.question=nd_trim((NDSpan){w[j].s.a,s.z});return x;
    }
    /* Selector after the question (never delete an ordinary in/on/by
       adjunct unless it is the exact document-internal selector). */
    for(size_t j=2;j<n;j++){
        if(!ND_IS(w[j].key,"in","from","within","according"))continue;
        NDARequest x={0};if(!nda_selector((NDSpan){w[j].s.a,s.z},&x))continue;
        x.question=nd_question((NDSpan){s.a,w[j-1].s.z});
        return x;
    }
    return r;
}
bool reading_next_discourse_scope(const char*q){return q&&nda_parse(q).kind!=NDA_NONE;}
static bool nda_next_line(const char**pp,const char*end,NDSpan*out){
    const char*p=*pp;
    while(p<end){
        const char*z=p;
        while(z<end&&*z!='\n')z++;
        *out=nd_trim((NDSpan){p,z});p=z<end?z+1:end;*pp=p;
        if(out->a<out->z)return true;
    }
    return false;
}
typedef bool (*NDANext)(const char**,const char*,NDSpan*);
static bool nda_select_pos(const char*body,const NDARequest*r,NDSpan*out){
    const char*end=body+strlen(body),*p=body;
    NDANext next=r->kind==NDA_SENTENCE?nd_next_sentence:r->kind==NDA_PARAGRAPH?nd_next_paragraph:nda_next_line;
    size_t n=0;NDSpan s;
    if(r->from_end){
        while(next(&p,end,&s))if(++n>ND_UNIT_LIMIT)return false;
        if(n<r->ordinal)return false;
        n=n-r->ordinal+1;
    }else n=r->ordinal;
    p=body;
    for(size_t j=0;j<n;j++)if(!next(&p,end,&s))return false;
    *out=s;return s.a<s.z;
}
static NDSpan nda_heading(NDSpan line,bool*valid,unsigned*level){
    *valid=false;*level=0;line=nd_trim(line);
    const char*a=line.a,*z=line.z;
    if(a==z)return line;
    /* Markdown headings, explicitly prefixed section/chapter titles, or
       a standalone colon-ended label are structural evidence. A random
       short sentence is not declared a heading. */
    if(*a=='#'){
        while(a<z&&*a=='#'){a++;(*level)++;}
        if(a==z||!isspace((unsigned char)*a)||*level>6)return line;
        while(a<z&&isspace((unsigned char)*a))a++;
        while(z>a&&z[-1]=='#')z--;
        *valid=true;
    }else if(nd_prefix(line,"section ")||nd_prefix(line,"chapter ")){
        const char*p=memchr(a,':',(size_t)(z-a));
        if(!p)return line;
        a=p+1;*valid=true;*level=1;
    }else if(z[-1]==':'&&z-a<110){
        z--;*valid=true;*level=1;
    }
    return nd_trim((NDSpan){a,z});
}
static bool nda_heading_equals(NDSpan a,NDSpan b){
    NDWord x[ND_WORD_LIMIT],y[ND_WORD_LIMIT];size_t n=nd_words(a,x,ND_WORD_LIMIT),m=nd_words(b,y,ND_WORD_LIMIT);
    return nd_words_equal(x,n,y,m);
}
static bool nda_select_title(const char*body,const NDARequest*r,NDSpan*out){
    const char*p=body,*end=body+strlen(body),*start=NULL,*stop=NULL;
    NDSpan line;size_t count=0;unsigned chosen_level=0;
    while(nda_next_line(&p,end,&line)){
        bool valid=false;unsigned level=0;
        NDSpan title=nda_heading(line,&valid,&level);
        if(!valid)continue;
        if(start&&!stop&&level<=chosen_level)stop=line.a;
        if(nda_heading_equals(title,r->heading)){
            if(++count>1)return false;
            start=p;chosen_level=level;
        }
    }
    if(!start)return false;
    if(!stop)stop=end;
    *out=nd_trim((NDSpan){start,stop});return out->a<out->z;
}
bool reading_exp4_route(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool);
bool reading_next_discourse_anchor(const Knowledge*k,const char*body,const ReadIndex*idx,const char*q,Evidence*out,bool*polar){
    (void)idx;
    if(!k||!body||!q||!out||!polar||out->n)return true;
    *polar=false;
    NDARequest r=nda_parse(q);if(r.kind==NDA_NONE)return true;
    NDSpan selected;
    bool found=r.kind==NDA_SECTION?nda_select_title(body,&r,&selected):nda_select_pos(body,&r,&selected);
    if(!found||selected.z-selected.a>65536)return true;
    char*scope=nd_slice(selected),*query=nd_slice(r.question);
    if(!scope||!query){free(scope);free(query);return false;}
    /* In this provider antecedents outside the selected range cannot be
       imported by guessing. Treat source references as unresolved. */
    if(nd_reference(query)||(!nd_wh(query)&&!nd_polar(query))){free(scope);free(query);return true;}
    bool ok=nd_read(k,scope,query,out,polar);
    ReadIndex isolated={0};
    if(ok&&!out->n)ok=reading_exp4_route(k,scope,&isolated,query,out,polar,false);
    free(scope);free(query);return ok;
}
