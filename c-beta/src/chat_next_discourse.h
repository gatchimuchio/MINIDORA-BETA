/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_NEXT_DISCOURSE_PRIVATE_H
#define MD_NEXT_DISCOURSE_PRIVATE_H
#include "chat_internal.h"

/* 私有の資料座標ユーティリティ。原文の byte span を維持し、
 * 各新規プロバイダは既存意味作用へのみ接続する。 */
typedef struct {const char *a,*z;} NDSpan;
typedef struct {NDSpan s;char key[80];} NDWord;
#define ND_WORD_LIMIT 128
#define ND_UNIT_LIMIT CHAT_DOCUMENT_SEGMENTS
static inline bool nd_char(unsigned char c){return isalnum(c)||c>=128||c=='\''||c=='-';}
static inline NDSpan nd_trim(NDSpan s){
    while(s.a<s.z&&isspace((unsigned char)*s.a))s.a++;
    while(s.z>s.a&&isspace((unsigned char)s.z[-1]))s.z--;
    return s;
}
static inline NDSpan nd_text(const char *s){return (NDSpan){s,s+strlen(s)};}
static inline bool nd_eq(NDSpan x,const char*s){
    size_t n=strlen(s);if((size_t)(x.z-x.a)!=n)return false;
    for(size_t j=0;j<n;j++)if(tolower((unsigned char)x.a[j])!=tolower((unsigned char)s[j]))return false;
    return true;
}
static inline bool nd_prefix(NDSpan s,const char*x){
    size_t n=strlen(x);return (size_t)(s.z-s.a)>=n&&nd_eq((NDSpan){s.a,s.a+n},x);
}
static inline bool nd_suffix(NDSpan s,const char*x){
    size_t n=strlen(x);return (size_t)(s.z-s.a)>=n&&nd_eq((NDSpan){s.z-n,s.z},x);
}
static inline bool nd_in(const char*key,const char*const *list){
    for(size_t j=0;list[j];j++)if(!strcmp(key,list[j]))return true;
    return false;
}
#define ND_IS(key,...) nd_in((key),(const char*const[]){__VA_ARGS__,NULL})
static inline NDSpan nd_question(NDSpan s){
    s=nd_trim(s);
    while(s.z>s.a&&strchr("?.!",s.z[-1]))s.z--;
    return nd_trim(s);
}
static inline char *nd_slice(NDSpan s){return chat_slice(s.a,(size_t)(s.z-s.a));}
static inline size_t nd_words(NDSpan s,NDWord*w,size_t cap){
    size_t n=0;
    for(const char*p=s.a;p<s.z;){
        while(p<s.z&&!nd_char((unsigned char)*p))p++;
        if(p==s.z)break;
        if(n>=cap)return 0;
        NDWord*x=w+n++;x->s.a=p;size_t j=0;
        while(p<s.z&&nd_char((unsigned char)*p)){
            if(j+1>=sizeof x->key)return 0;
            x->key[j++]=(char)tolower((unsigned char)*p++);
        }
        x->key[j]=0;x->s.z=p;
    }
    return n;
}
static inline bool nd_words_equal(const NDWord*x,size_t nx,const NDWord*y,size_t ny){
    if(nx!=ny||!nx)return false;
    for(size_t j=0;j<nx;j++)if(strcmp(x[j].key,y[j].key))return false;
    return true;
}
static inline bool nd_contiguous(const NDWord*x,size_t n,const NDWord*y,size_t m){
    if(!m||m>n)return false;
    for(size_t j=0;j<=n-m;j++)if(nd_words_equal(x+j,m,y,m)){
        bool gap=false;
        for(size_t l=j;l+1<j+m;l++)for(const char*p=x[l].s.z;p<x[l+1].s.a;p++)
            if(!isspace((unsigned char)*p)){gap=true;break;}
        if(!gap)return true;
    }
    return false;
}
static inline bool nd_text_contains(NDSpan text,NDSpan phrase){
    NDWord x[ND_WORD_LIMIT],y[ND_WORD_LIMIT];size_t n=nd_words(text,x,ND_WORD_LIMIT),m=nd_words(phrase,y,ND_WORD_LIMIT);
    return nd_contiguous(x,n,y,m);
}
static inline bool nd_abbreviation(const char*a,const char*p,const char*z){
    if(p>a&&p+1<z&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)p[1]))return true;
    const char*b=p;while(b>a&&isalpha((unsigned char)b[-1]))b--;
    if(b==p)return false;
    static const char*const words[]={"mr","ms","mrs","dr","prof","st","sr","jr","vs","no","fig","etc",NULL};
    for(size_t j=0;words[j];j++)if(nd_eq((NDSpan){b,p},words[j]))return true;
    /* One initial and multi-initial acronyms stay in the same sentence.
       The final period of an acronym may end a sentence, so only suppress
       one-letter tokens followed by another letter plus period, or names. */
    if(p-b==1&&isupper((unsigned char)*b)&&p+1<z){
        const char*t=p+1;
        if(isupper((unsigned char)*t)&&t+1<z&&t[1]=='.')return true;
        if(*t==' '&&t+1<z&&isupper((unsigned char)t[1])&&(b==a||b[-1]!='.'))return true;
    }
    return false;
}
static inline bool nd_next_sentence(const char**pp,const char*end,NDSpan*out){
    const char*a=*pp;while(a<end&&isspace((unsigned char)*a))a++;
    if(a==end){*pp=end;return false;}
    const char*p=a;bool quote=false;unsigned brackets=0;
    for(;p<end;p++){
        char c=*p;
        if(c=='"')quote=!quote;
        if(!quote){
            if(c=='('||c=='[')brackets++;
            if((c==')'||c==']')&&brackets)brackets--;
        }
        if(!quote&&!brackets){
            if(c=='!'||c=='?'||(c=='.'&&!nd_abbreviation(a,p,end))){
                p++;while(p<end&&(*p==34||*p==39))p++;break;
            }
            if(c=='\n'){
                const char*t=p+1;while(t<end&&(*t==' '||*t=='\t'||*t=='\r'))t++;
                if(t<end&&*t=='\n')break;
            }
        }
    }
    *out=nd_trim((NDSpan){a,p});*pp=p;return out->a<out->z;
}
static inline bool nd_next_paragraph(const char**pp,const char*end,NDSpan*out){
    const char*a=*pp;while(a<end&&isspace((unsigned char)*a))a++;
    if(a==end){*pp=end;return false;}
    const char*p=a;
    while(p<end){
        if(*p=='\n'){
            const char*t=p+1;while(t<end&&(*t==' '||*t=='\t'||*t=='\r'))t++;
            if(t<end&&*t=='\n')break;
        }
        p++;
    }
    *out=nd_trim((NDSpan){a,p});*pp=p;return true;
}
static inline bool nd_proof_in(const char*source,const char*proof){
    if(!proof||!*proof)return false;
    if(strstr(source,proof))return true;
    const char*p=proof;
    size_t count=0;
    while(*p){
        const char*z=strchr(p,'\n');if(!z)z=p+strlen(p);
        NDSpan s=nd_trim((NDSpan){p,z});
        if(s.a<s.z){char*t=nd_slice(s);bool found=t&&strstr(source,t);free(t);if(!found)return false;count++;}
        p=*z?z+1:z;
    }
    return count>0;
}

bool reading_broad_polar(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool reading_semantic_retrieval(const Knowledge*,const char*,const char*,Evidence*);
bool reading_polar_frame(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool reading_polar_verbframe(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool reading_report_projection(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool reading_document_semantics(const Knowledge*,const char*,const char*,Evidence*);
bool reading_polar_semantic_graph(const Knowledge*,const char*,const char*,Evidence*,bool*);

static inline bool nd_wh(const char*q){
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(nd_text(q),w,ND_WORD_LIMIT);
    return n&&ND_IS(w[0].key,"who","whom","what","which","whose","where","when","why","how");
}
static inline bool nd_polar(const char*q){
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(nd_text(q),w,ND_WORD_LIMIT);
    return n&&ND_IS(w[0].key,"did","do","does","is","am","are","was","were","has","have","had","will","would","can","could","may","might","should","must");
}
static inline bool nd_reference(const char*q){
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(nd_text(q),w,ND_WORD_LIMIT);
    if(!n)return true;
    for(size_t j=0;j<n;j++)if(ND_IS(w[j].key,"he","she","him","her","his","hers","they","them","their","theirs","it","its","there","here","this","that","those","these"))return true;
    return false;
}
/* A restricted, nonrecursive set of existing evidence providers. Local
 * scope remains the sole source; retain proofs only if they are literal
 * source spans rather than reconstructed source. */
static inline bool nd_read(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*polar){
    bool ok=true;*polar=false;
    if(nd_polar(q)){
        ok=reading_broad_polar(k,body,q,e,polar);
        if(ok&&!e->n)ok=reading_polar_frame(k,body,q,e,polar);
        if(ok&&!e->n)ok=reading_polar_verbframe(k,body,q,e,polar);
        if(ok&&!e->n)ok=reading_polar_semantic_graph(k,body,q,e,polar);
    }else if(nd_wh(q)){
        ok=reading_semantic_retrieval(k,body,q,e);
        if(ok&&!e->n)ok=reading_document_semantics(k,body,q,e);
        if(ok&&!e->n)ok=reading_report_projection(k,body,q,e,polar);
    }
    if(ok&&e->n){

        for(size_t j=0;j<e->n;j++)if(!nd_proof_in(body,e->e[j].document)){evidence_free(e);*polar=false;break;}
        /* A source transformation cannot silently erase a literal event
           date or numeric restriction in a WH query. */
        if(e->n&&nd_wh(q)){
            NDWord w[ND_WORD_LIMIT];size_t n=nd_words(nd_text(q),w,ND_WORD_LIMIT);
            for(size_t j=0;j<n&&e->n;j++){
                const char*s=w[j].key;
                if(!isdigit((unsigned char)*s)&&!ND_IS(s,"monday","tuesday","wednesday","thursday","friday","saturday","sunday","january","february","march","april","june","july","august","september","october","november","december","today","tomorrow","yesterday"))continue;
                bool found=false;
                for(size_t i=0;i<e->n;i++)if(chat_ascii_word_match(e->e[i].document,s))found=true;
                if(!found){evidence_free(e);*polar=false;}
            }
        }
    }
    return ok;
}
#endif
