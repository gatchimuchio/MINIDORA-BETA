/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_EXP4_CTX_PRIVATE_H
#define MD_EXP4_CTX_PRIVATE_H
#include "chat_exp2_context_private.h"
#include "chat_exp_repair.h"
bool reading_registry_expanded_raw(const Knowledge*,const char*,const char*,Evidence*,bool*,bool*);
bool reading_exp4_direct(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool*);

/* Conversation binds a coordinate, not a fact. The source proof remains
 * the only fact evidence. These operators can also recover a labelled
 * adopted turn: its original question and proof must both agree. */
static inline bool cx_valid(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,const Evidence*e,const bool*p){
    return k&&b&&i&&q&&e&&p&&!e->n&&!i->hard_limited&&i->recent_question&&*i->recent_question&&
        strlen(i->recent_question)<=1024&&strlen(q)<=1024&&strlen(b)<=65536;
}
static inline bool cx_label(const char*s,const char*q){
    if(!s||!q)return false;
    if(chat_equal(s,q))return true;
    const char*x=strstr(s," (");
    if(!x||s[strlen(s)-1]!=')')return false;
    return ec_exact(nd_question((NDSpan){s,x}),nd_question(nd_text(q)));
}
static inline ECPrior cx_recent(const ReadIndex*i,const char*b){
    ECPrior p={.question=i->recent_question};
    if(!i->accepted.complete)return p;
    for(size_t j=0;j<i->accepted.n;j++){
        const ResultItem*r=i->accepted.items+j;
        if(r->kind!=RESULT_SOURCE_ANSWER||!r->supplied||!cx_label(r->subject,p.question))continue;
        if(!r->value||!*r->value||strlen(r->value)>1024||!r->document||strlen(r->document)>EC_PROOF_LIMIT||!nd_proof_in(b,r->document)){
            p.ambiguous=true;continue;
        }
        if(p.answer&&!ec_same_value(p.answer,r->value)){p.ambiguous=true;continue;}
        /* Identical values from separate event proofs are not an event
         * identification. The caller may use only the common proof. */
        if(p.proof&&!chat_equal(p.proof,r->document)){p.ambiguous=true;continue;}
        p.answer=r->value;p.proof=r->document;
    }
    if(p.answer&&i->recent_answer&&*i->recent_answer&&!ec_same_value(p.answer,i->recent_answer))p.ambiguous=true;
    p.accepted=p.answer&&p.proof&&!p.ambiguous;return p;
}
static inline bool cx_assertive(NDSpan s){
    NDWord w[EC_LIMIT];size_t n=nd_words(s,w,EC_LIMIT);if(!n||nd_suffix(s,"?"))return false;
    for(size_t j=0;j<n;j++)if(ND_IS(w[j].key,"if","unless","might","perhaps","probably","possibly","whether","claimed","allegedly","could","would","supposedly"))return false;
    return true;
}
static inline bool cx_body_proof(ChatBuf*b,NDSpan s){
    if(!s.a||s.z<=s.a)return false;
    char*p=nd_slice(s);if(!p)return false;
    bool ok=(!b->s||!strstr(b->s,p))?ec_proof_append(b,s):true;
    free(p);return ok;
}
/* A transformed question is sent through old source readers. In
 * contrast to a bare projection, every answer must prove the binding
 * and retain the exact source material used by the new question. */
static inline bool cx_project(const Knowledge*k,const char*body,const char*scope,
        const char*q,NDSpan bind,NDSpan required,Evidence*out,bool*p){
    if(!q||!*q||!scope||strlen(q)>1024||nd_reference(q)||(!nd_wh(q)&&!nd_polar(q)))return true;
    if(!bind.a||bind.z<=bind.a)return true;
    char*binding=nd_slice(bind);if(!binding)return false;
    if(!nd_proof_in(body,binding)){free(binding);return true;}
    Evidence e={0};bool polar=false,conflict=false,ok=reading_registry_raw_status(k,scope,q,&e,&polar,&conflict);
    if(ok&&!conflict&&!e.n)ok=reading_registry_expanded_raw(k,scope,q,&e,&polar,&conflict);
    if(ok&&!conflict&&!e.n){
        char*focus=NULL;
        if(nd_polar(q)){polar=true;ok=reading_polar_exact(k,scope,q,&e);}
        else{polar=false;ok=reading_span_query(k,scope,q,&e,&focus);}
        free(focus);
    }
    if(ok&&!conflict&&!e.n){
        ReadIndex empty={0};
        ok=reading_exp4_direct(k,scope,&empty,q,&e,&polar,&conflict);
    }
    if(ok&&!conflict&&e.n&&reading_raw_proof_valid(scope,&e)){
        const char*v=e.e[0].value;bool valid=true;
        if(polar&&(!chat_equal(v,"一致")&&!chat_equal(v,"反証")))valid=false;
        if(!polar&&!er_unref(v))valid=false;
        ChatBuf combined={0};ok=cb_add(&combined,binding);
        for(size_t j=0;ok&&valid&&j<e.n;j++){
            if(!ec_same_value(v,e.e[j].value)||!e.e[j].document||!nd_proof_in(body,e.e[j].document))valid=false;
            if(valid&&required.a&&!ec_literal(nd_text(e.e[j].document),required))valid=false;
            if(valid&&!polar&&!ec_literal(nd_text(e.e[j].document),nd_text(v)))valid=false;
            if(valid)ok=cx_body_proof(&combined,nd_text(e.e[j].document));
        }
        if(ok&&valid&&combined.n<=EC_PROOF_LIMIT&&nd_proof_in(body,combined.s)){
            ok=evidence_add(out,v,"原文根拠と会話座標の再照合",combined.s,"exp4-context-projection-v1");
            if(ok&&out->n)*p=polar;
        }
        free(combined.s);
    }
    evidence_free(&e);free(binding);return ok;
}
static inline size_t cx_lead(const NDWord*w,size_t n){
    return n&&ND_IS(w[0].key,"and","also","but")?1:0;
}
static inline bool cx_add_words(ChatBuf*b,const NDWord*w,size_t a,size_t z){
    return a<z&&cb_addn(b,w[a].s.a,(size_t)(w[z-1].s.z-w[a].s.a));
}
static inline unsigned cx_gender(NDSpan x){
    NDWord w[EC_LIMIT];size_t n=nd_words(x,w,EC_LIMIT);if(!n)return 0;
    if(ND_IS(w[n-1].key,"man","boy","father","son","husband","brother","king","prince","uncle","grandfather","male")||ND_IS(w[0].key,"mr","sir"))return 1;
    if(ND_IS(w[n-1].key,"woman","girl","mother","daughter","wife","sister","queen","princess","aunt","grandmother","female")||ND_IS(w[0].key,"mrs","ms","miss"))return 2;
    return 0;
}
#endif
