/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_ctx_private.h"

/* Maintain subject identity through unresolved/pronominal turns.
   question_focus is an explicit source coordinate retained by reading_recent;
   a compatible later WH answer may itself be the new topic. We never infer
   gender from names or choose between two equally compatible participants. */
static bool cxr_prior_referential(const char*q){
    NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT);
    size_t a=cx_lead(w,n);if(a>=n)return false;
    if(n-a==1&&ec_wh(w[a].key))return true;
    size_t aux=ec_qaux(w,n);
    if(aux+1<n&&ec_ref(w[aux+1].key)>=1&&ec_ref(w[aux+1].key)<=4)return true;
    return a+1<n&&ec_wh(w[a].key)&&ec_ref(w[a+1].key)>=1&&ec_ref(w[a+1].key)<=4;
}
static bool cxr_compatible(ECEntity x,unsigned ref){
    if(!x.valid||!ec2_compatible(x.type,ref))return false;
    unsigned g=cx_gender(x.text);
    return !g||g==ref;
}
static bool cxr_possessive(const NDWord*w,size_t n,size_t j){
    if(ND_IS(w[j].key,"his","its","their"))return true;
    return !strcmp(w[j].key,"her")&&j+1<n&&!ec_prep(w[j+1].key)&&!ec_aux(w[j+1].key)&&!ec_join(w[j+1].key)&&!ec_det(w[j+1].key)&&!ec_ref(w[j+1].key);
}
static bool cxr_nominal_value(const ECPrior*prior,const Knowledge*k,const char*b,ECEntity*out){
    if(!prior->accepted)return false;
    NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(prior->question)),w,EC_LIMIT);
    size_t a=cx_lead(w,n);
    if(a>=n||!ND_IS(w[a].key,"who","whom","what","which","whose"))return false;
    if(a+1<n&&ND_IS(w[a+1].key,"much","many","color","colour","age","time","year","date","height","size","distance","number","price","length","weight"))return false;
    if(!ec_literal(nd_text(prior->proof),nd_text(prior->answer)))return false;
    ECEntity e=ec_entity(k,b,nd_question(nd_text(prior->answer)),ND_IS(w[a].key,"who","whom"));
    if(!e.valid)return false;
    e.proof=nd_text(prior->proof);*out=e;return true;
}
bool reading_exp4_ctx_referent(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!cx_valid(k,b,i,q,out,p))return true;
    *p=false;
    NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT),a=cx_lead(w,n),ref_at=n;
    if(a>=n||(!ec_wh(w[a].key)&&!ec_aux(w[a].key)))return true;
    unsigned ref=0;
    for(size_t j=a;j<n;j++){
        unsigned r=ec_ref(w[j].key);
        if(!r)continue;
        if(r>4||ND_IS(w[j].key,"himself","herself","itself","themselves","hers","theirs")||(ref&&ref!=r))return true;
        ref=r;if(ref_at==n)ref_at=j;
    }
    if(!ref)return true;
    /* This recovery is intentionally limited to a continuation not
       anchored by a competing explicit prior subject; older ordinary
       binding handles that case. */
    ECPrior prior=cx_recent(i,b);
    if(prior.ambiguous)return true;
    ECEntity actor=ec_question_actor(k,b,prior.question);
    if(actor.valid)return true;
    if(!cxr_prior_referential(prior.question))return true;
    ECEntity focus={0},answer={0};
    if(i->question_focus&&*i->question_focus)focus=ec_entity(k,b,nd_question(nd_text(i->question_focus)),false);
    bool f=cxr_compatible(focus,ref),v=cxr_nominal_value(&prior,k,b,&answer)&&cxr_compatible(answer,ref);
    if(f&&v&&!ec_exact(focus.text,answer.text))return true;
    ECEntity chosen=f?focus:v?answer:(ECEntity){0};
    if(!chosen.valid)return true;
    /* The unresolved prior turn may have introduced a different direct
       object/person, making the inherited string unsafe. EC focus is
       only reused across an explicitly pronominal question and an
       unambiguous literal anchor. A new nominal participant blocks it. */
    if(!prior.accepted){
        NDWord old[EC_LIMIT];size_t m=nd_words(nd_question(nd_text(prior.question)),old,EC_LIMIT);
        size_t aux=ec_qaux(old,m);
        size_t lead=cx_lead(old,m);
        if(lead<m&&ND_IS(old[lead].key,"who","whom","whose")&&ref<=2)return true;
        if(aux+2<m){
            size_t j=aux+2;while(j<m&&ec_adverb(old[j].key))j++;
            if(j<m&&ec_verb(k,old+j,LX_BASE|LX_PAST|LX_PART|LX_ING|LX_THIRD,NULL))j++;
            for(;j<m;j++){
                if(ec_prep(old[j].key)||ec_adverb(old[j].key)||ec_det(old[j].key))continue;
                if(!ec_literal(chosen.text,old[j].s))return true;
            }
        }
    }
    ChatBuf expanded={0};const char*at=w[a].s.a;bool ok=true;
    for(size_t j=ref_at;j<n&&ok;j++)if(ec_ref(w[j].key)==ref){
        ok=cb_addn(&expanded,at,(size_t)(w[j].s.a-at))&&ec_add_name(&expanded,chosen.text);
        if(ok&&cxr_possessive(w,n,j))ok=cb_add(&expanded,"'s");
        at=w[j].s.z;
    }
    if(ok)ok=cb_add(&expanded,at)&&cx_project(k,b,b,expanded.s,chosen.proof,chosen.text,out,p);
    free(expanded.s);return ok;
}
