/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_EXP2_EXTRACT_PRIVATE_H
#define MD_EXP2_EXTRACT_PRIVATE_H
#include "chat_exp_extract_private.h"

/* Second-stage extraction shares the already tested literal-coordinate
 * primitives. New operations remain separately registered providers. */
static inline bool xp_relation(const NrxTokens*t,NrxSpan x){
    if(!ex_span(x)||x.z-x.a>32)return false;
    for(size_t j=x.a;j<x.z;j++)if(ex_risk(t->w[j].k)||ex_modal(t->w[j].k)||NRX_IS(t->w[j].k,"who","what","which","why","how","because","if","unless"))return false;
    return true;
}
static inline bool xp_equal(const NrxTokens*t,NrxSpan x,const NrxTokens*q,NrxSpan y){
    while(x.a<x.z&&nrx_det(t->w[x.a].k))x.a++;
    while(y.a<y.z&&nrx_det(q->w[y.a].k))y.a++;
    for(;x.a<x.z&&y.a<y.z;x.a++,y.a++){
        if(!ex_eq(t->w[x.a].k,q->w[y.a].k)&&!(nrx_det(t->w[x.a].k)&&nrx_det(q->w[y.a].k))&&!lexical_noun_equal(t->w[x.a].k,q->w[y.a].k))return false;
    }return x.a==x.z&&y.a==y.z;
}
static inline bool xp_post(const Knowledge*k,const NrxTokens*t,size_t a,const char*lemma,unsigned forms){return a<t->n&&nrx_match(k,t,a,forms,lemma);}
static inline bool xp_possession(const char*s){return NRX_IS(s,"have","has","had","own","owns","owned","possess","possesses","possessed","hold","holds","held","carry","carries","carried");}
static inline bool xp_genitive(const NrxWord*w){size_t n=strlen(w->k);return n>2&&!strcmp(w->k+n-2,"'s");}
static inline bool xp_adjectival_prefix(const Knowledge*k,const NrxTokens*t,NrxSpan a,NrxSpan b,const NrxTokens*q){
    if(ex_np_equal(t,a,q,b))return true;
    a=nrx_strip(t,a);b=nrx_strip(q,b);size_t n=b.z-b.a;
    if(!n||n>=a.z-a.a||!ex_np_equal(t,(NrxSpan){a.z-n,a.z},q,b))return false;
    for(size_t j=a.a;j<a.z-n;j++){LexSenses adj={0};if(!k->lexicon||!lexicon_senses(k->lexicon,t->w[j].k,LEX_EN,LEX_ADJ,&adj)||!adj.n||adj.limited)return false;}
    return true;
}
#endif
