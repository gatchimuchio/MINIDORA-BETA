/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_EXP2_CONTEXT_PRIVATE_H
#define MD_EXP2_CONTEXT_PRIVATE_H
#include "chat_exp_context_private.h"
/* Additional discourse providers only use source-backed context. */
static inline bool ec2_same_proof(const char*b,const char*p){return p&&*p&&strlen(p)<=EC_PROOF_LIMIT&&nd_proof_in(b,p);}
static inline bool ec2_yes(const char*s){return s&&(ec_same_value(s,"yes")||chat_equal(s,"一致"));}
static inline bool ec2_no(const char*s){return s&&(ec_same_value(s,"no")||chat_equal(s,"不一致")||chat_equal(s,"反証"));}
static inline bool ec2_append_span(ChatBuf*b,const NDWord*w,size_t a,size_t z){return z>a&&cb_addn(b,w[a].s.a,(size_t)(w[z-1].s.z-w[a].s.a));}
static inline bool ec2_nominal_same(NDSpan a,NDSpan b){return ec_exact(a,b);}
static inline bool ec2_gender_ref(const char*s){return ND_IS(s,"he","she","it","they");}
static inline bool ec2_compatible(ECType t,unsigned ref){
    if(ref==1||ref==2)return t!=EC_INANIMATE&&t!=EC_PLURAL;
    if(ref==3)return t!=EC_HUMAN&&t!=EC_PLURAL;
    if(ref==4)return t==EC_PLURAL;
    return false;
}
static inline ECEntity ec2_topic(const Knowledge*k,const char*b,const ECPrior*p,unsigned ref){
    ECEntity actor=ec_question_actor(k,b,p->question),answer={0};
    bool has=ec_accepted_entity(p,k,b,&answer);
    if(has&&ec2_compatible(answer.type,ref)&&(answer.type==EC_HUMAN||ref>=3||!actor.valid))return answer;
    if(ec2_compatible(actor.type,ref)&&actor.valid)return actor;
    if(has&&ec2_compatible(answer.type,ref))return answer;
    return (ECEntity){0};
}
#endif
