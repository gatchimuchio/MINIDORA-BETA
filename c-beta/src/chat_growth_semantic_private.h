/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_GROWTH_SEMANTIC_PRIVATE_H
#define MD_GROWTH_SEMANTIC_PRIVATE_H
#include "chat_exp_extract_private.h"

/* Bounded, original-text role coordinates shared by the new explicit
 * compositional observations. Never replace nominal identity by an
 * unqualified noun stem. No inferred/default list ordering. */
#define RG_LIST_MAX 16u
typedef struct { NrxSpan item[RG_LIST_MAX]; size_t n; } RgList;
typedef struct {
    char lemma[80], prep[24], part[80];
    unsigned tense; /* 1 = past, 2 = present */
    bool passive, neg;
} RgPredicate;

static inline bool rg_text_safe_at(const NrxTokens*t,bool allow_not,size_t colon){
    if(t->overflow||!t->n)return false;
    for(size_t j=0;j<t->n;j++){
        const char*w=t->w[j].k;
        if((ex_risk(w)&&!(allow_not&&!strcmp(w,"not")))||
           ex_modal(w)||ex_unasserted(w)||
           NRX_IS(w,"former","formerly","previously","alleged","imaginary","supposed","almost","approximately","only","usually","sometimes","often","hardly","rarely","notwithstanding","although","because","whether","unless","however","but","yet","since","while","when","whereas","if"))
            return false;
        if(j&&(nrx_gap(t,j,";()[]\"")||(j!=colon&&nrx_gap(t,j,":"))))return false;
    }
    return true;
}
static inline bool rg_text_safe(const NrxTokens*t,bool allow_not){return rg_text_safe_at(t,allow_not,SIZE_MAX);}
static inline bool rg_np(const Knowledge*k,const NrxTokens*t,NrxSpan s){
    if(!nrx_np(t,s)||!ex_span(nrx_strip(t,s))||nrx_det(t->w[s.z-1].k))return false;
    for(size_t j=s.a;j<s.z;j++){
        const char*w=t->w[j].k;
        if(ex_pronoun(w)||NRX_IS(w,"also","already","still","then","just","ever","often","always","sometimes","never","recently","soon","now","again","not","even","finally","together","instead")||
           NRX_IS(w,"all","each","every","some","any","both","many","most","several","another","either","neither","other","respectively","except","together","including","instead","unknown","various","not","no")||
           (j>s.a&&j+1<s.z&&nrx_finite(k,t,j)&&!t->w[j].name&&!nrx_det(t->w[j-1].k)))return false;
    }
    return true;
}
/* Permit omission of a definite article only; indefinite and definite,
 * singular and plural, co-mentioned and repeated roles remain distinct. */
static inline bool rg_same(const NrxTokens*x,NrxSpan a,const NrxTokens*y,NrxSpan b){
    if(!ex_span(a)||!ex_span(b))return false;
    if(nrx_eq(x,a.a,"the"))a.a++;
    if(nrx_eq(y,b.a,"the"))b.a++;
    if(!ex_span(a)||!ex_span(b)||a.z-a.a!=b.z-b.a)return false;
    for(size_t j=0;j<a.z-a.a;j++)if(strcmp(x->w[a.a+j].k,y->w[b.a+j].k))return false;
    return true;
}
static inline bool rg_list_add(const Knowledge*k,const NrxTokens*t,RgList*r,NrxSpan v){
    if(r->n==RG_LIST_MAX||!rg_np(k,t,v))return false;
    r->item[r->n++]=v;
    return true;
}
/* The punctuation and final conjunction delimit complete elements.
 * A bare run of nouns or a mismatched/missing final conjunction is not
 * decomposed by guessing. An explicitly ordered comma-list may omit
 * the final conjunction (allow_commas). */
static inline bool rg_list(const Knowledge*k,const NrxTokens*t,size_t a,size_t z,bool allow_commas,RgList*r){
    if(a>=z||z>t->n)return false;
    size_t start=a;bool and_seen=false;
    for(size_t j=a;j<z;j++){
        bool connector=nrx_eq(t,j,"and");
        bool comma=j>start&&nrx_gap(t,j,",");
        if(!connector&&!comma)continue;
        if(and_seen||j==start||!rg_list_add(k,t,r,(NrxSpan){start,j}))return false;
        if(connector){and_seen=true;start=j+1;}
        else{
            /* No decimal/grouped integer fragmentation. */
            if(t->w[j-1].z+1==t->w[j].a&&*t->w[j-1].z==','&&
               isdigit((unsigned char)t->w[j-1].z[-1])&&isdigit((unsigned char)*t->w[j].a))return false;
            start=j;
        }
    }
    if(start>=z||!rg_list_add(k,t,r,(NrxSpan){start,z}))return false;
    return r->n==1||and_seen||allow_commas;
}
static inline bool rg_unique(const NrxTokens*t,const RgList*r){
    for(size_t j=0;j<r->n;j++)for(size_t h=0;h<j;h++)
        if(rg_same(t,r->item[j],t,r->item[h]))return false;
    return true;
}
static inline bool rg_prep(const char*s){return NRX_IS(s,"in","at","on","to","from","by","with","for","of","as","after","before","during","under","above","near","inside","outside","between","across","through","into","onto","against","about","over");}
static inline unsigned rg_cop_tense(const char*s){return NRX_IS(s,"was","were")?1:NRX_IS(s,"is","are")?2:0;}
static inline bool rg_pred_eq(const RgPredicate*a,const RgPredicate*b){
    return a->tense==b->tense&&a->passive==b->passive&&!strcmp(a->part,b->part)&&!strcmp(a->lemma,b->lemma)&&!strcmp(a->prep,b->prep);
}
static inline bool rg_pred_read(const Knowledge*k,const NrxTokens*t,size_t pos,size_t end,bool plural,RgPredicate*r,size_t*tail){
    if(pos>=end||end>t->n)return false;
    const char*w=t->w[pos].k;
    if(nrx_det(w)||nrx_prep(w)||nrx_conj(w)||NRX_IS(w,"except","respectively","not","no"))return false;
    unsigned cp=rg_cop_tense(w);size_t j=pos+1;
    if(cp){
        if((plural&&!NRX_IS(w,"are","were"))||(!plural&&!NRX_IS(w,"is","was")))return false;
        r->tense=cp;strcpy(r->lemma,"be");
        if(j<end&&nrx_eq(t,j,"not")){r->neg=true;j++;}
        /* A participle followed by a relation marker is an explicitly
           expressed passive coordinate. A bare adjective remains copular. */
        if(j+1<end&&rg_prep(t->w[j+1].k)&&
           (nrx_lemma(k,t,j,LX_PART,r->lemma)||nrx_eq(t,j,"born"))){
            /* Born is the conventional birth participle, not borne.
               Retain observed participle spelling; no generation mismatch. */
            if(nrx_eq(t,j,"born"))strcpy(r->lemma,"bear");
            strcpy(r->part,t->w[j].k);
            r->passive=true;j++;
        }else strcpy(r->lemma,"be");
    }else if(NRX_IS(w,"did","do","does")){
        if((plural&&!strcmp(w,"does"))||(!plural&&!strcmp(w,"do")))return false;
        if(j>=end||!nrx_eq(t,j,"not")||++j>=end||!nrx_lemma(k,t,j,LX_BASE,r->lemma))return false;
        r->tense=!strcmp(w,"did")?1:2;r->neg=true;j++;
    }else{
        char past[80]={0},pres[80]={0};
        bool p=nrx_lemma(k,t,pos,LX_PAST,past),n=nrx_lemma(k,t,pos,plural?LX_BASE:LX_THIRD,pres);
        if(p==n)return false; /* tense not uniquely observed */
        r->tense=p?1:2;strcpy(r->lemma,p?past:pres);
    }
    if(j<end&&rg_prep(t->w[j].k)){strcpy(r->prep,t->w[j].k);j++;}
    *tail=j;return true;
}
static inline bool rg_plural(const NrxTokens*t,NrxSpan s){
    return s.z>s.a&&!t->w[s.z-1].name&&lexical_nominal_plural(t->w[s.z-1].k);
}
static inline bool rg_role_value(const NrxTokens*t,NrxSpan s,ExText proof,NrxPick*p){
    if(!ex_span(s))return true;
    return ex_add_span(p,t,s,proof,true);
}
static inline bool rg_proof(const ExScan*scan,ExText s){
    /* The scanner must have consumed an assertion, not merely the
       prefix of a quotation or question. */
    const char*z=s.z;while(z<scan->end&&isspace((unsigned char)*z)&&*z!='\n')z++;
    return z==scan->end||strchr(".!;\n",*z)!=NULL;
}
/* Comparing a generated grammar realization, not generated evidence.
 * Punctuation inside a requested role cannot disappear in this comparison. */
static inline bool rg_query_safe(const char*q){
    if(!q||strlen(q)>1024)return false;
    const char*z=q+strlen(q);
    while(z>q&&isspace((unsigned char)z[-1]))z--;
    if(z>q&&z[-1]=='?')z--;
    for(const char*p=q;p<z;p++)if(strchr(".,;:!?()[]\"",*p))return false;
    return true;
}
static inline bool rg_qeq(const NrxTokens*q,const char*s){
    NrxTokens t=nrx_tokenize(s,s+strlen(s));
    if(t.overflow||t.n!=q->n)return false;
    for(size_t j=0;j<t.n;j++)if(strcmp(t.w[j].k,q->w[j].k))return false;
    return true;
}
static inline bool rg_qfmt(const NrxTokens*q,const char*fmt,...){
    char s[2048];va_list ap;va_start(ap,fmt);int n=vsnprintf(s,sizeof s,fmt,ap);va_end(ap);
    return n>=0&&(size_t)n<sizeof s&&rg_qeq(q,s);
}
static inline char*rg_copy(const NrxTokens*t,NrxSpan x){
    if(!ex_span(x))return chat_dup("");
    return chat_slice(t->w[x.a].a,(size_t)(t->w[x.z-1].z-t->w[x.a].a));
}
static inline bool rg_human_compatible(const Knowledge*k,const NrxTokens*t,NrxSpan s){
    if(ex_proper(t,s))return true;
    LexClassResult v=LEX_UNOBSERVED;
    return ex_span(s)&&k->lexicon&&lexicon_classify(k->lexicon,t->w[s.z-1].k,"person",&v,NULL)&&v==LEX_CONFIRMED;
}
static inline bool rg_time_value(const NrxTokens*t,NrxSpan s,const char*prep){
    if(!ex_span(s)||!*prep)return false;
    /* "in Building 7" is a place, not time. A number becomes temporal
       here only as a standalone year; names of dates require a temporal
       preposition. */
    if(s.z-s.a==1&&ex_num(t->w[s.a].k)){
        return !strcmp(prep,"in")&&strlen(t->w[s.a].k)==4;
    }
    if(!NRX_IS(prep,"in","at","on","during","before","after"))return false;
    for(size_t j=s.a;j<s.z;j++)if(!ex_num(t->w[j].k)&&ex_timeword(t->w[j].k))return true;
    return false;
}
#endif
