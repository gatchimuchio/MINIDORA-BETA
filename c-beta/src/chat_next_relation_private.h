/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_NEXT_RELATION_PRIVATE_H
#define MD_NEXT_RELATION_PRIVATE_H
#include "chat_internal.h"

/* Private bounded source coordinates. Tokens preserve exact original
 * spelling and the relation providers never manufacture a document. */
#define NRX_CAP 128u
typedef struct {const char *a,*z;char k[80];bool name;} NrxWord;
typedef struct {NrxWord w[NRX_CAP];size_t n;bool overflow;} NrxTokens;
typedef struct {size_t a,z;} NrxSpan;
typedef struct {char *value,*proof;bool conflict,failed;} NrxPick;
static inline bool nrx_is(const char*s,const char*const*a){
    for(size_t i=0;a[i];i++)if(!strcmp(s,a[i]))return true;
    return false;
}
#define NRX_IS(s,...) nrx_is((s),(const char*const[]){__VA_ARGS__,NULL})
static inline bool nrx_word(unsigned char c){return isalnum(c)||c=='\''||c=='-'||c>=128;}
static inline NrxTokens nrx_tokenize(const char*a,const char*z){
    NrxTokens t={0};
    while(a<z){
        while(a<z&&!nrx_word((unsigned char)*a))a++;
        if(a==z)break;
        if(t.n>=NRX_CAP){t.overflow=true;break;}
        NrxWord*w=&t.w[t.n++];w->a=a;w->name=isupper((unsigned char)*a)!=0;
        size_t n=0;
        while(a<z&&nrx_word((unsigned char)*a)){
            if(n+1>=sizeof w->k){t.overflow=true;break;}
            w->k[n++]=(char)tolower((unsigned char)*a++);
        }
        w->k[n]=0;w->z=a;
        if(t.overflow)break;
    }
    return t;
}
static inline bool nrx_eq(const NrxTokens*t,size_t j,const char*s){return j<t->n&&!strcmp(t->w[j].k,s);}
static inline bool nrx_det(const char*s){return NRX_IS(s,"a","an","the");}
static inline bool nrx_cop(const char*s){return NRX_IS(s,"is","am","are","was","were","be","been","being");}
static inline bool nrx_do(const char*s){return NRX_IS(s,"do","does","did");}
static inline bool nrx_aux(const char*s){return nrx_cop(s)||nrx_do(s)||NRX_IS(s,"have","has","had");}
static inline bool nrx_prep(const char*s){
    return NRX_IS(s,"to","from","at","in","on","by","with","of","for","into","onto","through","across","near","under","behind","over","before","after","during","since","until","along","around","about","as","inside","outside","within","without","between","among","beside","toward","towards","upon");
}
static inline bool nrx_conj(const char*s){return NRX_IS(s,"and","or","but","nor","then","although","because","if","when","while","where","which","who","whom","whose","that");}
static inline bool nrx_risky(const NrxTokens*t){
    for(size_t j=0;j<t->n;j++){
        const char*s=t->w[j].k;
        size_t n=strlen(s);
        if(NRX_IS(s,"not","never","no","nobody","nothing","neither","nor","if","unless","or","whether","may","might","would","could","should","must","perhaps","maybe","possibly","probably","allegedly","supposedly","apparently","said","says","say","told","tell","thought","thinks","believed","believes","claimed","claims","reported","reports","wanted","wants","hoped","hopes","planned","plans","imagined","imagines","pretended","pretends","seemed","seems","appeared","appears","attempted","tried","former","formerly")||(n>=3&&!strcmp(s+n-3,"n't")))return true;
    }
    return false;
}
static inline bool nrx_gap(const NrxTokens*t,size_t j,const char*chars){
    if(!j||j>=t->n)return false;
    for(const char*p=t->w[j-1].z;p<t->w[j].a;p++)if(strchr(chars,*p))return true;
    return false;
}
static inline bool nrx_same(const NrxTokens*x,NrxSpan a,const NrxTokens*y,NrxSpan b){
    while(a.a<a.z&&nrx_det(x->w[a.a].k))a.a++;
    while(b.a<b.z&&nrx_det(y->w[b.a].k))b.a++;
    if(a.a==a.z||a.z-a.a!=b.z-b.a)return false;
    for(size_t j=0;j<a.z-a.a;j++){
        const NrxWord*u=x->w+a.a+j,*v=y->w+b.a+j;
        if(strcmp(u->k,v->k))return false; /* exact lexical identity; no similarity-based substitution */
    }
    return true;
}
static inline bool nrx_np(const NrxTokens*t,NrxSpan x){
    if(x.a>=x.z||x.z>t->n||x.z-x.a>16)return false;
    if(NRX_IS(t->w[x.a].k,"he","she","it","they","we","you","i","him","her","them","us","me","this","that","here","there"))return x.z-x.a==1;
    for(size_t j=x.a;j<x.z;j++){
        if(nrx_aux(t->w[j].k)||nrx_conj(t->w[j].k)||(nrx_prep(t->w[j].k)&&strcmp(t->w[j].k,"of"))||
           (j>x.a&&nrx_gap(t,j,",;:()[]\"")))return false;
    }
    return true;
}
static inline bool nrx_match(const Knowledge*k,const NrxTokens*t,size_t j,unsigned forms,const char*base){
    LexVerbs verbs={0};LexVerb chosen={0};
    if(j>=t->n||!base||!*base)return false;
    return lexical_verbs(k,t->w[j].k,&verbs)&&!verbs.limited&&lexical_select(&verbs,forms,base,&chosen);
}
static inline bool nrx_lemma(const Knowledge*k,const NrxTokens*t,size_t j,unsigned forms,char out[80]){
    LexVerbs verbs={0};LexVerb chosen={0};
    if(j>=t->n||!lexical_verbs(k,t->w[j].k,&verbs)||verbs.limited||!lexical_select(&verbs,forms,NULL,&chosen))return false;
    strcpy(out,chosen.lemma);return true;
}
static inline bool nrx_finite(const Knowledge*k,const NrxTokens*t,size_t j){
    if(j>=t->n)return false;
    return nrx_aux(t->w[j].k)||(!t->w[j].name&&lexical_verb_known(k,t->w[j].k,LX_THIRD|LX_PAST));
}
static inline NrxSpan nrx_strip(const NrxTokens*t,NrxSpan x){
    while(x.a<x.z&&nrx_det(t->w[x.a].k))x.a++;
    return x;
}
static inline char*nrx_slice(const NrxTokens*t,NrxSpan x){
    x=nrx_strip(t,x);
    if(x.a>=x.z||x.z>t->n)return NULL;
    return chat_slice(t->w[x.a].a,(size_t)(t->w[x.z-1].z-t->w[x.a].a));
}
static inline bool nrx_append(ChatBuf*b,const NrxTokens*t,NrxSpan x){
    return x.a<x.z&&x.z<=t->n&&cb_addn(b,t->w[x.a].a,(size_t)(t->w[x.z-1].z-t->w[x.a].a));
}
static inline bool nrx_span_valid(const char*a,const char*z){return a&&a<z&&z-a<=2048;}
static inline bool nrx_sentence(const char**cursor,const char**a,const char**z){
    for(;;){
        const char*p=*cursor;
        while(isspace((unsigned char)*p)||(*p&&strchr(".;!?",*p)!=NULL))p++;
        if(!*p){*cursor=p;return false;}
        *a=p;bool bad=false;
        for(;*p;p++){
            if(strchr("\"[]",*p)||!strncmp(p,"“",3)||!strncmp(p,"”",3))bad=true;
            if(*p=='.'&&p>*a&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)p[1]))continue;
            if(strchr(".!?;\n",*p))break;
        }
        *z=p;bool skip=bad||*p=='?'||!nrx_span_valid(*a,*z);
        *cursor=*p?p+1:p;
        if(!skip)return true;
    }
}
static inline void nrx_accept_value(NrxPick*r,const char*v,const char*a,const char*z){
    if(!v||!*v||!nrx_span_valid(a,z)||r->conflict||r->failed)return;
    if(r->value){if(!chat_equal(r->value,v))r->conflict=true;return;}
    r->value=chat_dup(v);r->proof=chat_slice(a,(size_t)(z-a));
    if(!r->value||!r->proof)r->failed=true;
}
static inline void nrx_accept(NrxPick*r,const NrxTokens*t,NrxSpan x,const char*a,const char*z){
    if(!nrx_np(t,x))return;
    char*v=nrx_slice(t,x);
    if(v){nrx_accept_value(r,v,a,z);free(v);}
}
static inline bool nrx_finish(NrxPick*r,Evidence*out,const char*ver){
    bool ok=!r->failed;
    if(ok&&!r->conflict&&r->value)ok=evidence_add(out,r->value,"提示資料（明示関係座標）",r->proof,ver);
    free(r->value);free(r->proof);return ok;
}
#endif
