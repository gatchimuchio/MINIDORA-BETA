/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_context_private.h"

/* Bind distinct anaphors jointly. Candidate coordinates come from explicit
   prior grammatical roles and source-backed adopted answers. Type/number
   and explicitly lexical gender distinguish referents, not name guesses. */
typedef struct {ECEntity e;unsigned gender;} ECPerson;
static unsigned ecp_gender(NDSpan s){
    NDWord w[EC_LIMIT];size_t n=nd_words(s,w,EC_LIMIT);
    if(!n)return 0;
    const char*h=w[n-1].key;
    if(ND_IS(h,"man","boy","father","brother","husband","son","grandfather","uncle","king","prince","male")||ND_IS(w[0].key,"mr","sir"))return 1;
    if(ND_IS(h,"woman","girl","mother","sister","wife","daughter","grandmother","aunt","queen","princess","female")||ND_IS(w[0].key,"mrs","ms","miss"))return 2;
    return 0;
}
static bool ecp_add(ECPerson*c,size_t*n,ECEntity e){
    if(!e.valid)return true;
    for(size_t j=0;j<*n;j++)if(ec_exact(c[j].e.text,e.text)){
        if(c[j].e.type==EC_UNKNOWN&&e.type!=EC_UNKNOWN)c[j].e.type=e.type;
        return true;
    }
    if(*n>=5)return false;
    unsigned g=ecp_gender(e.text);if(g)e.type=EC_HUMAN;
    c[(*n)++]=(ECPerson){e,g};return true;
}
static ECEntity ecp_object(const Knowledge*k,const char*b,const ECPrior*p,ECEntity actor){
    if(!actor.valid)return (ECEntity){0};
    NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(p->question)),w,EC_LIMIT);
    if(!n||ND_IS(w[0].key,"what","who","whom","which","whose"))return (ECEntity){0};
    size_t a=ec_qaux(w,n);if(a>=n)return (ECEntity){0};
    size_t j=a+1;while(j<n&&w[j].s.z<=actor.text.z)j++;
    while(j<n&&ec_adverb(w[j].key))j++;
    if(j<n&&ec_verb(k,w+j,LX_BASE|LX_PART|LX_ING,NULL))j++;
    if(j<n&&ND_IS(w[j].key,"with","to","for","from"))j++;
    if(j>=n||ec_prep(w[j].key)||ec_ref(w[j].key))return (ECEntity){0};
    size_t z=j+1;while(z<n&&!ec_prep(w[z].key)&&!ec_join(w[z].key)&&!ec_aux(w[z].key)&&!ec_adverb(w[z].key))z++;
    if(!ec_np(k,w,j,z))return (ECEntity){0};
    return ec_entity(k,b,ec_words_span(w,j,z),false);
}
static bool ecp_compatible(ECPerson e,unsigned ref){
    if(!ec2_compatible(e.e.type,ref))return false;
    if((ref==1||ref==2)&&e.gender&&e.gender!=ref)return false;
    if(ref>=3&&e.gender)return false;
    return true;
}
typedef struct {size_t current[4],unique[4],count;} ECPSearch;
static void ecp_assign(const ECPerson*c,size_t nc,const unsigned*r,size_t nr,size_t depth,unsigned used,ECPSearch*s){
    if(s->count>1)return;
    if(depth==nr){s->count++;if(s->count==1)memcpy(s->unique,s->current,nr*sizeof(size_t));return;}
    for(size_t j=0;j<nc;j++)if(!(used&(1u<<j))&&ecp_compatible(c[j],r[depth])){
        s->current[depth]=j;ecp_assign(c,nc,r,nr,depth+1,used|(1u<<j),s);
    }
}
static bool ecp_possess(const NDWord*w,size_t n,size_t j){
    if(ND_IS(w[j].key,"his","its","their"))return true;
    return !strcmp(w[j].key,"her")&&j+1<n&&!ec_det(w[j+1].key)&&!ec_ref(w[j+1].key)&&
           !ec_aux(w[j+1].key)&&!ec_prep(w[j+1].key)&&!ec_join(w[j+1].key)&&!ec_adverb(w[j+1].key);
}
bool reading_exp2_context_pair(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!ec_valid(k,b,i,q,out,p))return true;
    *p=false;
    NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT),a=0;
    if(n&&ND_IS(w[0].key,"and","also"))a++;
    if(a>=n||(!ec_wh(w[a].key)&&!ec_aux(w[a].key)))return true;
    unsigned refs[4]={0};size_t nr=0;bool loc=false,time=false;
    for(size_t j=a;j<n;j++){
        unsigned r=ec_ref(w[j].key);if(!r)continue;
        if(r==5){if(!strcmp(w[j].key,"there"))loc=true;else if(!strcmp(w[j].key,"then"))time=true;else return true;continue;}
        if(r>=5||ND_IS(w[j].key,"himself","herself","itself","themselves","hers","theirs"))return true;
        bool exists=false;for(size_t z=0;z<nr;z++)if(refs[z]==r)exists=true;
        if(!exists)refs[nr++]=r;
    }
    if(nr<2)return true;
    ECPrior prior=ec_prior(i,b);if(!prior.accepted)return true;
    ECPerson candidates[5]={0};size_t nc=0;ECEntity actor=ec_question_actor(k,b,prior.question),answer={0};
    if(!ecp_add(candidates,&nc,actor))return true;
    if(ec_accepted_entity(&prior,k,b,&answer)&&!ecp_add(candidates,&nc,answer))return true;
    ECEntity object=ecp_object(k,b,&prior,actor);
    if(!ecp_add(candidates,&nc,object)||nc<nr)return true;
    if(loc||time){
        NDWord pwords[EC_LIMIT];size_t pn=nd_words(nd_question(nd_text(prior.question)),pwords,EC_LIMIT);
        if(!pn||!ec_literal(nd_text(prior.proof),nd_text(prior.answer))||
           (loc&&strcmp(pwords[0].key,"where"))||(time&&strcmp(pwords[0].key,"when")))return true;
    }
    ECPSearch match={0};ecp_assign(candidates,nc,refs,nr,0,0,&match);
    if(match.count!=1)return true;
    ChatBuf proof={0},expanded={0};bool ok=true;const char*at=w[a].s.a;
    for(size_t j=0;j<nr&&ok;j++){
        NDSpan x=candidates[match.unique[j]].e.proof;
        char*s=nd_slice(x);if(!s){ok=false;break;}
        if(!proof.s||!strstr(proof.s,s))ok=ec_proof_append(&proof,x);
        free(s);
    }
    if(ok&&(loc||time)&&!strstr(proof.s,prior.proof))ok=ec_proof_append(&proof,nd_text(prior.proof));
    for(size_t j=a;j<n&&ok;j++){
        unsigned r=ec_ref(w[j].key);if(!r)continue;
        ok=cb_addn(&expanded,at,(size_t)(w[j].s.a-at));
        if(r==5){
            NDWord v[EC_LIMIT];size_t vn=nd_words(nd_text(prior.answer),v,EC_LIMIT);
            if(!vn){ok=false;break;}
            if(!ec_prep(v[0].key)&&(j==a||!ec_prep(w[j-1].key)))ok=ok&&cb_add(&expanded,!strcmp(w[j].key,"there")?"in ":"at ");
            if(ec_prep(v[0].key)&&j>a&&ec_prep(w[j-1].key)){ok=false;break;}
            ok=ok&&cb_add(&expanded,prior.answer);
        }else{
            size_t z=0;while(z<nr&&refs[z]!=r)z++;
            if(z==nr){ok=false;break;}
            ok=ok&&ec_add_name(&expanded,candidates[match.unique[z]].e.text);
            if(ok&&ecp_possess(w,n,j))ok=cb_add(&expanded,"'s");
        }
        at=w[j].s.z;
    }
    if(ok)ok=cb_add(&expanded,at)&&ec_take_read(k,b,expanded.s,nd_text(proof.s),out,p);
    free(proof.s);free(expanded.s);return ok;
}
