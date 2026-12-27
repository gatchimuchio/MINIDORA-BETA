/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_ctx_private.h"

/* Adjunct-parallel questions preserve subject, predicate and requested
 * coordinate. A new time/location phrase substitutes only the explicit
 * old restriction, never the subject or object. */
static unsigned cxp_kind(const NDWord*w,size_t a,size_t z){
    if(a>=z)return 0;
    if(ND_IS(w[a].key,"before","after","during","since","until"))return 1;
    if(!ND_IS(w[a].key,"in","on","at","around","near","under","over","beside","inside","outside","by"))return 0;
    if(a+1==z)return 0;
    for(size_t j=a+1;j<z;j++)if(isdigit((unsigned char)w[j].key[0])||
        ND_IS(w[j].key,"monday","tuesday","wednesday","thursday","friday","saturday","sunday","january","february","march","april","may","june","july","august","september","october","november","december","morning","afternoon","evening","night","noon","midnight","spring","summer","autumn","winter","today","yesterday","tomorrow","year","week","month","season"))return 1;
    /* An untyped proper source noun following a spatial preposition
       is a location coordinate in the prior and new question. */
    if(ND_IS(w[a].key,"in","at","near","under","over","beside","inside","outside"))return 2;
    return 0;
}
static bool cxp_frag(const Knowledge*k,const NDWord*w,size_t a,size_t z){
    if(a>=z||z-a>11)return false;
    for(size_t j=a+1;j<z;j++){
        if(ec_ref(w[j].key)||ec_aux(w[j].key)||ec_wh(w[j].key)||ec_join(w[j].key))return false;
        if(j>a+1&&ec_verb(k,w+j,LX_PAST|LX_THIRD,NULL)&&!isupper((unsigned char)*w[j].s.a))return false;
    }
    return true;
}
bool reading_exp4_ctx_parallel(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!cx_valid(k,b,i,q,out,p))return true;
    *p=false;NDWord w[EC_LIMIT],old[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT),a=cx_lead(w,n);
    if(a+2<n&&ND_IS(w[a].key,"what","how")&&!strcmp(w[a+1].key,"about"))a+=2;
    unsigned kind=cxp_kind(w,a,n);if(!kind||!cxp_frag(k,w,a,n))return true;
    NDSpan replacement=ec_words_span(w,a,n);
    NDSpan proof=ec_find_source(b,replacement);if(!proof.a)return true;
    ECPrior prior=cx_recent(i,b);if(prior.ambiguous)return true;
    size_t m=nd_words(nd_question(nd_text(prior.question)),old,EC_LIMIT),start=cx_lead(old,m);
    if(start>=m||(!ec_wh(old[start].key)&&!ec_aux(old[start].key))||nd_reference(prior.question))return true;
    ECEntity actor=ec_question_actor(k,b,prior.question);
    if(!actor.valid)return true;
    if((kind==1&&!strcmp(old[start].key,"when"))||(kind==2&&!strcmp(old[start].key,"where")))return true;
    size_t aux=ec_qaux(old,m),cut=m;
    if(aux>=m)return true;
    for(size_t j=aux+2;j+1<m;j++)if(cxp_kind(old,j,m)==kind&&cxp_frag(k,old,j,m)){
        if(cut!=m)return true;
        cut=j;
    }
    if(cut<m&&ec_exact(ec_words_span(old,cut,m),replacement))return true;
    /* If another explicit modifier appears at the end, preserve it.
       A newly appended modifier does not erase another coordinate. */
    if(cut==m&&!prior.accepted)return true;
    if(cut<=aux+2||old[cut-1].s.z<=actor.text.z)return true;
    ChatBuf projected={0},binding={0};
    bool ok=cx_add_words(&projected,old,start,cut)&&cb_add(&projected," ")&&cx_add_words(&projected,w,a,n)&&cb_add(&projected,"?")&&cx_body_proof(&binding,actor.proof)&&cx_body_proof(&binding,proof);
    if(ok)ok=cx_project(k,b,b,projected.s,nd_text(binding.s),replacement,out,p);
    free(projected.s);free(binding.s);return ok;
}
