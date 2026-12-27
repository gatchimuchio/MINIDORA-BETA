/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_context_private.h"

/* A plural pronoun may denote both participants of one reciprocal event
   rather than an earlier plural noun. Restore both grammatical roles. */
typedef struct {ECEntity a,b;char verb[80];bool with;} ECCGroup;
static bool ecc_joint(const char*s,bool with){
    if(with)return ND_IS(s,"meet","talk","speak","chat","converse","argue","fight","dance","play","travel","walk","work","study","live","stay","eat","dine","shop","sit","stand","collaborate","cooperate");
    return ND_IS(s,"meet","fight");
}
static ECCGroup ecc_group(const Knowledge*k,const char*b,const ECPrior*p){
    ECCGroup g={0};if(!p->accepted)return g;
    NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(p->question)),w,EC_LIMIT);
    if(n<3||!ND_IS(w[0].key,"who","whom"))return g;
    ECEntity answer={0};if(!ec_accepted_entity(p,k,b,&answer)||answer.type!=EC_HUMAN)return g;
    ECEntity actor=ec_question_actor(k,b,p->question);size_t v=ec_qaux(w,n);LexVerb lex={0};bool with=false;
    if(actor.valid&&v<n&&ec_do(w[v].key)){
        size_t j=v+1;while(j<n&&w[j].s.z<=actor.text.z)j++;
        if(j>=n||!ec_verb(k,w+j,LX_BASE,&lex))return g;
        if(j+2==n&&!strcmp(w[j+1].key,"with"))with=true;
        else if(j+1!=n)return g;
    }else{
        if(!ec_verb(k,w+1,LX_PAST|LX_THIRD,&lex))return g;
        size_t a=2;if(!strcmp(w[a].key,"with")){a++;with=true;}
        if(a>=n)return g;
        actor=answer;answer=ec_entity(k,b,ec_words_span(w,a,n),true);
    }
    if(!ecc_joint(lex.lemma,with)||!actor.valid||!answer.valid||actor.type==EC_INANIMATE||ec_exact(actor.text,answer.text)||
       !ec_literal(nd_text(p->proof),actor.text)||!ec_literal(nd_text(p->proof),answer.text))return g;
    g.a=actor;g.b=answer;g.with=with;snprintf(g.verb,sizeof g.verb,"%s",lex.lemma);return g;
}
bool reading_exp2_context_collective(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!ec_valid(k,b,i,q,out,p))return true;
    *p=false;NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT),a=0;
    if(n&&ND_IS(w[0].key,"and","also"))a++;
    size_t aux=ec_qaux(w,n);
    if(aux>=n||aux+2>=n||strcmp(w[aux+1].key,"they")||!ec_do(w[aux].key))return true;
    if(aux!=a&&!ND_IS(w[a].key,"where","when","why","how"))return true;
    for(size_t j=a;j<n;j++)if(j!=aux+1&&ec_ref(w[j].key))return true;
    LexVerb lex={0};if(!ec_verb(k,w+aux+2,LX_BASE,&lex))return true;
    ECPrior prior=ec_prior(i,b);ECCGroup g=ecc_group(k,b,&prior);
    if(!g.a.valid||strcmp(lex.lemma,g.verb))return true;
    size_t tail=aux+3;
    if(tail<n&&ND_IS(w[tail].key,"together"))tail++;
    if(tail+2==n&&!strcmp(w[tail].key,"each")&&!strcmp(w[tail+1].key,"other"))tail+=2;
    if(tail<n&&!ec_prep(w[tail].key))return true;
    ChatBuf expanded={0};bool ok=cb_addn(&expanded,w[a].s.a,(size_t)(w[aux+1].s.a-w[a].s.a))&&ec_add_name(&expanded,g.a.text)&&
           cb_add(&expanded," ")&&cb_add(&expanded,lex.lemma)&&cb_add(&expanded,g.with?" with ":" ")&&ec_add_name(&expanded,g.b.text);
    if(ok&&tail<n)ok=cb_add(&expanded," ")&&ec2_append_span(&expanded,w,tail,n);
    if(ok)ok=cb_add(&expanded,"?")&&ec_take_read(k,b,expanded.s,nd_text(prior.proof),out,p);
    free(expanded.s);return ok;
}
