/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_context_private.h"

/* A demonstrative plus nominal class ("that book", "those flowers",
   "this person") preserves the adopted referent rather than selecting
   every occurrence of a broad noun in the document. */
static bool ecn_head_ok(const Knowledge*k,ECEntity e,const NDWord*w,size_t a,size_t z){
    if(!ec_np(k,w,a,z))return false;
    NDWord v[EC_LIMIT];size_t n=nd_words(e.text,v,EC_LIMIT);if(!n)return false;
    const char*head=w[z-1].key,*name=v[n-1].key;
    bool same=lexical_noun_equal(name,head);
    if(!same&&e.type==EC_HUMAN&&ND_IS(head,"person","human","someone","individual"))same=true;
    if(!same&&k->lexicon){
        LexClassResult x=LEX_UNOBSERVED;
        same=lexicon_classify(k->lexicon,name,head,&x,NULL)&&x==LEX_CONFIRMED;
    }
    if(!same)return false;
    /* Every explicit modifying word remains part of the identity. */
    for(size_t j=a;j+1<z;j++){
        bool found=false;for(size_t l=0;l<n;l++)if(!strcmp(w[j].key,v[l].key)){found=true;break;}
        if(!found)return false;
    }
    return true;
}
static bool ecn_plural(const char*s){return ND_IS(s,"these","those");}
bool reading_exp2_context_nominal(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!ec_valid(k,b,i,q,out,p))return true;
    *p=false;NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT),a=0;
    if(n&&ND_IS(w[0].key,"and","also"))a++;
    if(a>=n||(!ec_wh(w[a].key)&&!ec_aux(w[a].key)))return true;
    size_t start=n,stop=0;
    for(size_t j=a;j+1<n;j++)if(ND_IS(w[j].key,"this","that","these","those")){
        if(start!=n)return true;
        start=j;
    }
    if(start==n)return true;
    ECPrior prior=ec_prior(i,b);ECEntity answer={0};
    if(!ec_accepted_entity(&prior,k,b,&answer))return true;
    NDWord av[EC_LIMIT];size_t an=nd_words(answer.text,av,EC_LIMIT);
    bool plural=answer.type==EC_PLURAL||(an&&!isupper((unsigned char)*av[an-1].s.a)&&lexical_nominal_plural(av[an-1].key));
    if(ecn_plural(w[start].key)!=plural)return true;
    for(size_t z=start+2;z<=n&&z-start<=7;z++){
        if(!ecn_head_ok(k,answer,w,start+1,z))continue;
        if(stop)return true;
        stop=z;
    }
    if(!stop)return true;
    ECEntity actor={0};size_t subject=n;size_t aux=ec_qaux(w,n);
    for(size_t j=a;j<n;j++){
        if(j>=start&&j<stop)continue;
        unsigned r=ec_ref(w[j].key);if(!r)continue;
        if(subject!=n||j!=aux+1||r>2||!ec2_gender_ref(w[j].key))return true;
        actor=ec_question_actor(k,b,prior.question);
        if(!actor.valid||!ec2_compatible(actor.type,r)||ec_exact(actor.text,answer.text))return true;
        subject=j;
    }
    ChatBuf expanded={0},proof={0};bool ok=true;const char*at=w[a].s.a;
    for(size_t j=a;j<n&&ok;j++){
        if(j==start){
            ok=cb_addn(&expanded,at,(size_t)(w[j].s.a-at))&&ec_add_name(&expanded,answer.text);
            at=w[stop-1].s.z;j=stop-1;
        }else if(j==subject){
            ok=cb_addn(&expanded,at,(size_t)(w[j].s.a-at))&&ec_add_name(&expanded,actor.text);
            at=w[j].s.z;
        }
    }
    if(ok)ok=cb_add(&expanded,at)&&ec_proof_append(&proof,nd_text(prior.proof))&&ec_take_read(k,b,expanded.s,nd_text(proof.s),out,p);
    free(expanded.s);free(proof.s);return ok;
}
