/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_EXP4_POLAR_PRIVATE_H
#define MD_CHAT_EXP4_POLAR_PRIVATE_H
#include "chat_exp_polar_private.h"

/* Immutable source token ranges. A projection may be used to match
 * evidence; only the actual source sentence is published as proof. */
typedef struct {int tense,aspect;bool neg;} P4Time;
enum {P4_SIMPLE=1,P4_COPULA,P4_PROGRESS,P4_PERFECT,P4_MODAL_CAN,
      P4_MODAL_COULD,P4_MODAL_WILL,P4_MODAL_WOULD,P4_MODAL_MUST,
      P4_MODAL_SHOULD,P4_MODAL_MAY,P4_MODAL_MIGHT};
static inline P4Time p4_aux(const char*s){
    if(EP_IS(s,"do","does","did"))return(P4Time){!strcmp(s,"did")?1:2,P4_SIMPLE,false};
    if(ep_be(s))return(P4Time){EP_IS(s,"was","were")?1:2,P4_COPULA,false};
    if(EP_IS(s,"has","have","had"))return(P4Time){!strcmp(s,"had")?1:2,P4_PERFECT,false};
    const char*const mods[]={"can","could","will","would","must","should","may","might"};
    for(size_t j=0;j<sizeof mods/sizeof*mods;j++)if(!strcmp(s,mods[j]))return(P4Time){3,(int)j+P4_MODAL_CAN,false};
    return(P4Time){0};
}
static inline bool p4_time_same(P4Time a,P4Time b){return a.tense==b.tense&&a.aspect==b.aspect;}
static inline bool p4_adv(const char*s){return ep_adv(s)||EP_IS(s,"directly","personally","simply","openly","promptly","regularly","successfully");}
static inline bool p4_block(const char*s){
    return EP_IS(s,"if","unless","whether","or","nor","perhaps","maybe","possibly","apparently","probably","allegedly","supposedly","hypothetically","almost","hardly","only","former","formerly","fake","alleged","imaginary","pretended","seemed","instead","rather","except","sometimes","rarely","usually","likely","unlikely");
}
static inline bool p4_words_safe(const EpTokens*t,size_t a,size_t z){
    if(t->bad||z>t->n)return false;
    for(size_t j=a;j<z;j++)if(t->w[j].comma||p4_block(t->w[j].k)||ep_conj(t->w[j].k)||
        EP_IS(t->w[j].k,"which","who","whom","whose","that"))return false;
    return true;
}
static inline bool p4_same_lex(const Knowledge*k,const char*a,const char*b,unsigned pos){
    if(!strcmp(a,b))return true;
    if(pos==LEX_NOUN&&lexical_noun_equal(a,b))return true;
    return k->lexicon&&lexicon_equivalent(k->lexicon,a,b,LEX_EN,pos);
}
static inline bool p4_range_same(const Knowledge*k,const EpTokens*a,EpRange x,const EpTokens*b,EpRange y,unsigned pos){
    if(x.a==x.z||y.a==y.z)return x.a==x.z&&y.a==y.z;
    if(ep_det(a->w[x.a].k))x.a++;
    if(ep_det(b->w[y.a].k))y.a++;
    if(x.a==x.z||x.z-x.a!=y.z-y.a)return false;
    for(size_t i=0;i<x.z-x.a;i++){
        const EpWord*w=a->w+x.a+i,*v=b->w+y.a+i;
        if(strcmp(w->k,v->k)&&(!pos||w->name||v->name||!p4_same_lex(k,w->k,v->k,i+1==x.z-x.a?pos:LEX_ADJ)))return false;
    }
    return true;
}
static inline bool p4_action_safe(const char*s){
    return !ep_report(s)&&!EP_IS(s,"try","attempt","plan","intend","hope","wish","want","seem","appear","pretend","imagine","promise","consider","suppose","expect","decide");
}
static inline bool p4_subject(const EpTokens*t,EpRange r){
    if(!ep_np(t,r,false))return false;
    for(size_t j=r.a;j<r.z;j++)if(p4_block(t->w[j].k)||!strcmp(t->w[j].k,"of"))return false;
    return true;
}
static inline bool p4_end_question(const char*q){size_t n=strlen(q);while(n&&isspace((unsigned char)q[n-1]))n--;return n&&q[n-1]=='?';}
static inline bool p4_span_append(ChatBuf*b,EpSpan s){return s.a&&s.z>s.a&&cb_addn(b,s.a,(size_t)(s.z-s.a));}
static inline bool p4_input(const Knowledge*k,const char*b,const char*q,Evidence*e,bool*p){
    return k&&b&&q&&e&&p&&!e->n&&strlen(b)<=65536&&strlen(q)<=4096&&p4_end_question(q);
}
bool reading_exp4_polar_alignment(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp4_polar_existence(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static inline int p4_vote(const Knowledge*k,const char*statement,const char*q,EpPick*pick){
    int vote=ep_validate(k,statement,q,&pick->failed);
    typedef bool(*Atom)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
    const Atom f[]={reading_exp4_polar_alignment,reading_exp4_polar_existence};
    for(size_t j=0;j<sizeof f/sizeof*f&&!pick->failed;j++){
        Evidence e={0};bool p=false;bool ok=f[j](k,statement,NULL,q,&e,&p);
        if(!ok)pick->failed=true;
        if(ok&&p)for(size_t l=0;l<e.n;l++){
            int v=chat_equal(e.e[l].value,"一致")?1:chat_equal(e.e[l].value,"反証")?-1:0;
            if(v&&vote&&v!=vote)pick->conflict=true;
            else if(v)vote=v;
        }
        evidence_free(&e);
    }
    return vote;
}
static inline void p4_project(const Knowledge*k,ChatBuf*b,const char*q,EpSpan proof,EpPick*pick){
    if(pick->failed||!b->s)return;
    if(!cb_add(b,".")){pick->failed=true;return;}
    ep_pick(pick,p4_vote(k,b->s,q,pick),proof,(EpSpan){0});
}
static inline void p4_original(const Knowledge*k,EpSpan s,const char*q,EpPick*pick){
    if(pick->failed||pick->conflict)return;
    char*raw=chat_slice(s.a,(size_t)(s.z-s.a));if(!raw){pick->failed=true;return;}
    ep_pick(pick,p4_vote(k,raw,q,pick),s,(EpSpan){0});free(raw);
}
#endif
