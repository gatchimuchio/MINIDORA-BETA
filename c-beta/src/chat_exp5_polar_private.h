/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_EXP5_POLAR_PRIVATE_H
#define MD_CHAT_EXP5_POLAR_PRIVATE_H
#include "chat_exp4_polar_private.h"

/* Finite inference coordinates. Proofs are references to the original
 * source, never to generated propositions or lexical database text. */
#define P5_KEY 320u
#define P5_PATH 24u
typedef struct {EpSpan p[P5_PATH];size_t n;bool limited;} P5Proof;
typedef struct {P5Proof yes,no;bool conflict,failed;} P5Result;
static inline bool p5_add(P5Proof*p,EpSpan s){
    if(!s.a||s.z<=s.a)return false;
    for(size_t j=0;j<p->n;j++)if(p->p[j].a==s.a&&p->p[j].z==s.z)return true;
    if(p->n==P5_PATH){p->limited=true;return false;}
    p->p[p->n++]=s;return true;
}
static inline void p5_note(P5Result*r,int v,P5Proof p){
    if(!v||!p.n||p.limited)return;
    P5Proof*d=v>0?&r->yes:&r->no;if(!d->n||p.n<d->n)*d=p;
}
static inline void p5_atom(P5Result*r,int v,EpSpan s){P5Proof p={0};if(p5_add(&p,s))p5_note(r,v,p);}
static inline bool p5_finish(const P5Result*r,bool neg,Evidence*out,bool*polar,const char*source,const char*ver){
    if(r->failed)return false;
    if(r->conflict||((r->yes.n>0)==(r->no.n>0)))return true;
    const P5Proof*p=r->yes.n?&r->yes:&r->no;ChatBuf b={0};bool ok=true;
    for(size_t j=0;j<p->n&&ok;j++){
        if(j)ok=cb_add(&b,"\n");
        if(ok)ok=p4_span_append(&b,p->p[j]);
    }
    bool yes=(r->yes.n>0)!=neg;
    if(ok&&b.n<=12000)ok=evidence_add(out,yes?"一致":"反証",source,b.s,ver);
    free(b.s);if(ok&&out->n)*polar=true;return ok;
}
static inline bool p5_nominal(const EpTokens*t,EpRange r,bool entity){
    if(r.a>=r.z||!ep_np(t,r,false))return false;
    if(entity&&(EP_IS(t->w[r.a].k,"a","an")||(!t->w[r.a].name&&!ep_eq(t,r.a,"the"))))return false;
    for(size_t j=r.a;j<r.z;j++)if(p4_block(t->w[j].k)||ep_report(t->w[j].k)||EP_IS(t->w[j].k,"former","later","earlier","then","now","previously","formerly","again"))return false;
    return true;
}
static inline bool p5_key(const EpTokens*t,EpRange r,char out[P5_KEY],bool entity){
    if(!p5_nominal(t,r,entity))return false;
    if(ep_det(t->w[r.a].k))r.a++;
    size_t n=0;out[0]=0;
    for(size_t j=r.a;j<r.z;j++){
        size_t z=strlen(t->w[j].k);if(n+z+2>P5_KEY)return false;
        if(n)out[n++]=' ';
        memcpy(out+n,t->w[j].k,z);n+=z;
    }
    out[n]=0;return n>0;
}
static inline bool p5_class_eq(const Knowledge*k,const char*a,const char*b){
    if(!strcmp(a,b))return true;
    const char*x=strrchr(a,' '),*y=strrchr(b,' ');
    if(!x&&!y)return p4_same_lex(k,a,b,LEX_NOUN);
    if(!x||!y||x-a!=y-b||strncmp(a,b,(size_t)(x-a)))return false;
    return p4_same_lex(k,x+1,y+1,LEX_NOUN);
}
static inline bool p5_class_entails(const Knowledge*k,const char*a,const char*b){
    if(p5_class_eq(k,a,b))return true;
    if(strchr(a,' ')||strchr(b,' '))return false;
    LexClassResult c=LEX_UNOBSERVED;
    return k->lexicon&&lexicon_classify(k->lexicon,a,b,&c,NULL)&&c==LEX_CONFIRMED;
}
static inline bool p5_clean(const EpTokens*t){
    if(!p4_words_safe(t,0,t->n))return false;
    for(size_t j=0;j<t->n;j++)if(ep_report(t->w[j].k))return false;
    return true;
}
static inline int p5_vote(const Knowledge*k,const char*statement,const char*q,P5Result*r){
    EpPick e={0};int v=p4_vote(k,statement,q,&e);
    if(e.failed)r->failed=true;
    if(e.conflict)r->conflict=true;
    return v;
}
static inline void p5_direct(const Knowledge*k,const char*body,const char*q,P5Result*r){
    const char*p=body;EpSpan s;size_t count=0;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s))continue;
        char*raw=chat_slice(s.a,(size_t)(s.z-s.a));if(!raw){r->failed=true;return;}
        int v=p5_vote(k,raw,q,r);free(raw);p5_atom(r,v,s);
        if(r->failed||r->conflict||(r->yes.n&&r->no.n))return;
    }
}
#endif
