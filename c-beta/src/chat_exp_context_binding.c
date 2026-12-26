/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_context_private.h"

/* Anaphoric query binding even after an unresolved turn or a partial
   observation index. A question contributes a literal source coordinate,
   not the truth of its proposition. An accepted answer contributes only
   its explicitly supplied, source-valid coordinate. */
static bool ecb_compatible(ECEntity e,unsigned kind){
    if(!e.valid)return false;
    if(kind==4)return e.type==EC_PLURAL;
    if(kind==1||kind==2)return e.type!=EC_PLURAL&&e.type!=EC_INANIMATE;
    if(kind==3)return e.type!=EC_PLURAL&&e.type!=EC_HUMAN;
    return false;
}
static bool ecb_prior_pronoun(const NDWord*w,size_t n,size_t*at){
    size_t a=ec_qaux(w,n);
    if(a+1>=n)return false;
    unsigned r=ec_ref(w[a+1].key);
    if(!r||r>4)return false;
    *at=a+1;return true;
}
/* A pronoun subject in the prior question can be bound by its accepted
   explicit answer clause, provided the finite predicate matches. This
   enables multi-turn inheritance when recent_answer is not a graph cursor. */
static ECEntity ecb_actor_from_proof(const Knowledge*k,const char*b,const ECPrior*p){
    if(!p->accepted)return (ECEntity){0};
    NDWord q[EC_LIMIT];size_t nq=nd_words(nd_question(nd_text(p->question)),q,EC_LIMIT),at=0;
    if(!nq||!ecb_prior_pronoun(q,nq,&at))return (ECEntity){0};
    char lemma[80]="";bool cop=false;
    if(ec_be(q[at-1].key)){
        cop=true;memcpy(lemma,"be",3);
    }else if(at+1<nq){
        LexVerb v={0};
        if(!ec_verb(k,q+at+1,LX_BASE|LX_PART|LX_ING,&v))return (ECEntity){0};
        snprintf(lemma,sizeof lemma,"%s",v.lemma);
    }else return (ECEntity){0};
    /* Previous answer belongs to an identified occurrence, not any other
       sentence in the joined proof. */
    NDSpan s={0};const char*cur=p->proof,*end=cur+strlen(cur);ECEntity result={0};
    while(nd_next_sentence(&cur,end,&s)){
        if(!ec_literal(s,nd_text(p->answer)))continue;
        NDWord w[EC_LIMIT];size_t n=nd_words(s,w,EC_LIMIT);
        if(!n||nd_suffix(s,"?")||nd_prefix(s,"\""))continue;
        bool blocked=false;
        for(size_t l=0;l<n;l++)if(ND_IS(w[l].key,"if","unless","whether","said","says","claimed","reported","allegedly","probably"))blocked=true;
        if(blocked)continue;
        for(size_t j=1;j<n&&j<=12;j++){
            if(!ec_np(k,w,0,j))continue;
            bool matches=false;
            if(cop)matches=ec_be(w[j].key);
            else{
                LexVerb v={0};matches=ec_verb(k,w+j,LX_PAST|LX_THIRD|LX_BASE,&v)&&!strcmp(v.lemma,lemma);
            }
            if(!matches)continue;
            ECEntity e=ec_entity(k,b,ec_words_span(w,0,j),false);
            if(!ecb_compatible(e,ec_ref(q[at].key)))continue;
            if(result.valid&&!ec_exact(result.text,e.text))return (ECEntity){0};
            e.proof=s;result=e;break;
        }
    }
    return result;
}
static bool ecb_possessive(const NDWord*w,size_t n,size_t j){
    if(ND_IS(w[j].key,"his","its","their"))return true;
    if(!strcmp(w[j].key,"her")&&j+1<n&&!ec_det(w[j+1].key)&&
       !ec_ref(w[j+1].key)&&!ec_aux(w[j+1].key)&&!ec_prep(w[j+1].key)&&
       !ec_join(w[j+1].key)&&!ec_adverb(w[j+1].key))return true;
    return false;
}
static bool ecb_place_answer(const ECPrior*p,bool place){
    if(!p->accepted||!ec_literal(nd_text(p->proof),nd_text(p->answer)))return false;
    NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(p->question)),w,EC_LIMIT);
    if(!n)return false;
    return !strcmp(w[0].key,place?"where":"when")&&strlen(p->answer)<=240;
}
bool reading_exp_context_binding(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!ec_valid(k,b,i,q,out,p))return true;
    *p=false;
    NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT),a=0;
    if(n&&ND_IS(w[0].key,"and","also"))a++;
    if(a>=n||(!ec_wh(w[a].key)&&!ec_aux(w[a].key)))return true;
    ECPrior prior=ec_prior(i,b);
    if(prior.ambiguous)return true;
    unsigned kind=0;bool place=false,time=false;
    for(size_t j=a;j<n;j++){
        unsigned r=ec_ref(w[j].key);
        if(!r)continue;
        if(r==5){
            if(!strcmp(w[j].key,"there"))place=true;
            else if(!strcmp(w[j].key,"then"))time=true;
            else return true;
        }else{
            if(r>4||ND_IS(w[j].key,"himself","herself","itself","themselves","hers","theirs"))return true;
            if(kind&&kind!=r)return true;
            kind=r;
        }
    }
    if(!kind&&!place&&!time)return true;
    if((place&&!ecb_place_answer(&prior,true))||(time&&!ecb_place_answer(&prior,false)))return true;
    ECEntity actor=ec_question_actor(k,b,prior.question),answer={0},bound={0};
    if(!actor.valid)actor=ecb_actor_from_proof(k,b,&prior);
    bool came_from_answer=ec_accepted_entity(&prior,k,b,&answer);
    if(kind){
        /* A WHO/WHOM answer is the newly addressed participant. Other
           object-gap answers are eligible for it/they; a singular human
           reference retains the question actor unless an explicit human
           answer supplies that coordinate. */
        bool as=ecb_compatible(answer,kind),bs=ecb_compatible(actor,kind);
        if(came_from_answer&&as&&(answer.type==EC_HUMAN||kind>=3||!bs))bound=answer;
        else if(bs)bound=actor;
        else if(as)bound=answer;
        if(!bound.valid)return true;
    }
    ChatBuf expanded={0},proof={0};const char*at=w[a].s.a;
    bool ok=true;
    if(kind)ok=ec_proof_append(&proof,bound.proof);
    if(ok&&(place||time)&&(!proof.s||!strstr(proof.s,prior.proof)))ok=ec_proof_append(&proof,nd_text(prior.proof));
    for(size_t j=a;j<n&&ok;j++){
        unsigned r=ec_ref(w[j].key);
        if(!r)continue;
        ok=cb_addn(&expanded,at,(size_t)(w[j].s.a-at));
        if(r==5){
            NDWord v[EC_LIMIT];size_t m=nd_words(nd_text(prior.answer),v,EC_LIMIT);
            if(!m){ok=false;break;}
            if(!ec_prep(v[0].key)){
                /* Retain an explicit preposition from the new question. */
                if(j==a||!ec_prep(w[j-1].key))ok=ok&&cb_add(&expanded,!strcmp(w[j].key,"there")?"in ":"at ");
            }else if(j>a&&ec_prep(w[j-1].key)){ok=false;break;}
            ok=ok&&cb_add(&expanded,prior.answer);
        }else{
            ok=ok&&ec_add_name(&expanded,bound.text);
            if(ecb_possessive(w,n,j))ok=ok&&cb_add(&expanded,"'s");
        }
        at=w[j].s.z;
    }
    if(ok)ok=cb_add(&expanded,at);
    if(ok)ok=ec_take_read(k,b,expanded.s,nd_text(proof.s),out,p);
    free(proof.s);free(expanded.s);return ok;
}
