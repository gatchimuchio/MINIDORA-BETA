/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_EXP4_WH_PRIVATE_H
#define MD_EXP4_WH_PRIVATE_H
#include "chat_exp2_extract_private.h"

/* The new WH providers identify asserted predicate/argument coordinates.
 * Identity requires every requested modifier; extra attested descriptors
 * are allowed only in a syntactically delimited nominal coordinate. */
static inline bool w4_nominal(const Knowledge*k,const NrxTokens*t,NrxSpan x){
    if(!ex_noun(k,t,x)||!ex_span(x)||ex_pronoun(t->w[x.a].k))return false;
    for(size_t j=x.a;j<x.z;j++)if(NRX_IS(t->w[j].k,"other","another","former","previous","next","each","every","either","neither","any","all","both")||ex_unasserted(t->w[j].k))return false;
    return true;
}
static inline bool w4_title(const char*s){
    return NRX_IS(s,"mr","mrs","ms","dr","professor","prof","captain","colonel","general","president","king","queen","prince","princess","lord","lady","doctor");
}
static inline bool w4_equiv(const Knowledge*k,const NrxWord*a,const NrxWord*b){
    if(ex_eq(a->k,b->k))return true;
    if(a->name||b->name)return false;
    return lexical_noun_equal(a->k,b->k)||(k->lexicon&&lexicon_equivalent(k->lexicon,a->k,b->k,LEX_EN,LEX_NOUN));
}
static inline bool w4_adjective(const Knowledge*k,const NrxWord*w){
    LexSenses z={0};
    return !w->name&&!nrx_det(w->k)&&!ex_adverb(w->k)&&!nrx_prep(w->k)&&k->lexicon&&
           lexicon_senses(k->lexicon,w->k,LEX_EN,LEX_ADJ,&z)&&z.n&&!z.limited;
}
static inline bool w4_anchor(const Knowledge*k,const NrxTokens*t,NrxSpan a,const NrxTokens*q,NrxSpan b){
    if(!ex_span(b))return true;
    if(!w4_nominal(k,t,a)||!w4_nominal(k,q,b))return false;
    if(ex_np_equal(t,a,q,b))return true;
    a=nrx_strip(t,a);b=nrx_strip(q,b);
    if(!ex_span(a)||!ex_span(b))return false;
    if(!w4_equiv(k,t->w+a.z-1,q->w+b.z-1))return false;
    size_t i=a.a,j=b.a;
    while(i<a.z-1&&j<b.z-1){
        if(w4_equiv(k,t->w+i,q->w+j)){i++;j++;continue;}
        if(w4_adjective(k,t->w+i)||(q->w[b.z-1].name&&w4_title(t->w[i].k))){i++;continue;}
        return false;
    }
    if(j!=b.z-1)return false;
    for(;i<a.z-1;i++)if(!w4_adjective(k,t->w+i)&&!(q->w[b.z-1].name&&w4_title(t->w[i].k)))return false;
    return true;
}
static inline bool w4_asserted(const NrxTokens*t){
    return !t->overflow&&!nrx_risky(t);
}
static inline bool w4_tensed(const Knowledge*k,const NrxTokens*t,size_t v,unsigned f,const char*requested){
    if(v>=t->n||ex_modal(t->w[v].k)||ex_unasserted(t->w[v].k))return false;
    if(nrx_match(k,t,v,f,requested))return true;
    /* Every observed sense must establish a directional verb entailment.
     * Do not use one overlapping sense in isolation. */
    char word[80]={0};
    return nrx_lemma(k,t,v,f,word)&&k->lexicon&&
           (lexicon_equivalent(k->lexicon,word,requested,LEX_EN,LEX_VERB)||
            lexicon_verb_entails(k->lexicon,word,requested));
}
static inline bool w4_range(const NrxTokens*t,size_t a,size_t z,const char*s){
    for(size_t j=a;j<z;j++)if(nrx_eq(t,j,s))return true;
    return false;
}
static inline bool w4_prep_place(const char*s){
    return NRX_IS(s,"at","in","on","near","inside","outside","under","over","behind","beside","between","among","across","along","within","from","to","into","onto","through","toward","towards");
}
static inline bool w4_prep_time(const char*s){
    return NRX_IS(s,"at","in","on","before","after","during","since","until","by","from");
}
static inline bool w4_start(const Knowledge*k,const NrxTokens*t,size_t a,size_t v,NrxSpan*actor){
    if(a>=v)return false;
    while(a<v&&ex_adverb(t->w[a].k))a++;
    while(v>a&&ex_adverb(t->w[v-1].k))v--;
    if(a>=v)return false;
    if(w4_nominal(k,t,(NrxSpan){a,v})){
        /* A complete finite predicate inside the candidate NP is not a
         * nominal modifier. Require an unambiguous lexicon verb. */
        for(size_t j=a+1;j<v;j++)if(nrx_finite(k,t,j)&&!t->w[j].name&&!nrx_det(t->w[j-1].k)){
            LexSenses n={0},adj={0};
            if(!k->lexicon||!((lexicon_senses(k->lexicon,t->w[j].k,LEX_EN,LEX_NOUN,&n)&&n.n&&!n.limited)||
                  (lexicon_senses(k->lexicon,t->w[j].k,LEX_EN,LEX_ADJ,&adj)&&adj.n&&!adj.limited)))return false;
        }
        *actor=(NrxSpan){a,v};return true;
    }
    return false;
}
static inline NrxSpan w4_adjunct(const Knowledge*k,const NrxTokens*t,size_t a,size_t z){
    size_t b=a;
    for(;b<z;b++){
        if(b>a&&(ex_join(t->w[b].k)||nrx_gap(t,b,",;:()[]")||(nrx_prep(t->w[b].k)&&!nrx_eq(t,b,"of"))))break;
        if(b>a&&nrx_aux(t->w[b].k))break;
    }
    NrxSpan s={a,b};
    if(ex_time(t,s))return s;
    return w4_nominal(k,t,s)?s:(NrxSpan){0};
}
static inline bool w4_offer(const Knowledge*k,const char*body,const NrxTokens*t,NrxSpan s,const ExQuery*r,ExText source,NrxPick*p){
    if(!ex_span(s)||s.z>t->n||ex_pronoun(t->w[s.a].k))return true;
    if((r->who||ex_span(r->type))&&!ex_type_match(k,t,s,r,body,&source))return true;
    return ex_add_span(p,t,s,source,false);
}
#endif
