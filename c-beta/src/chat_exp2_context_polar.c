/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_context_private.h"

/* A short auxiliary question inherits an explicitly requested predicate.
   WH answers fill the missing grammatical slot; the new subject is never
   substituted into an unrelated or partially guessed proposition. */
typedef enum { ECP_NONE,ECP_DO,ECP_BE,ECP_HAVE,ECP_MODAL } ECPA;
typedef struct {ECPA kind;const char*aux;bool negative;size_t a,z;} ECPShort;
static ECPA ecp_aux_kind(const char*s){
    if(ND_IS(s,"did","do","does","didn't","don't","doesn't"))return ECP_DO;
    if(ND_IS(s,"is","am","are","was","were","isn't","aren't","wasn't","weren't"))return ECP_BE;
    if(ND_IS(s,"has","have","had","hasn't","haven't","hadn't"))return ECP_HAVE;
    if(ND_IS(s,"will","would","can","could","may","might","must","should","shall","can't","couldn't","won't","wouldn't","shouldn't"))return ECP_MODAL;
    return ECP_NONE;
}
static ECPShort ecp_short(const NDWord*w,size_t n){
    ECPShort r={0};size_t a=0,z=n;
    if(n&&ND_IS(w[0].key,"and","also","but"))a++;
    if(a+2>n)return r;
    ECPA f=ecp_aux_kind(w[a].key);if(!f)return r;
    size_t tail=z;
    while(tail>a+1&&ND_IS(w[tail-1].key,"too","also","either"))tail--;
    if(tail>=a+3&&!strcmp(w[tail-2].key,"do")&&!strcmp(w[tail-1].key,"so"))tail-=2;
    if(tail>=a+4&&!strcmp(w[tail-3].key,"do")&&!strcmp(w[tail-2].key,"the")&&!strcmp(w[tail-1].key,"same"))tail-=3;
    if(tail<=a+1)return r;
    r.kind=f;r.aux=w[a].key;r.negative=strstr(w[a].key,"n't")!=NULL;r.a=a+1;r.z=tail;
    return r;
}
static const char *ecp_agree(const char*s,ECType type){
    bool plural=type==EC_PLURAL;
    if(ND_IS(s,"is","am","are"))return plural?"are":"is";
    if(ND_IS(s,"was","were"))return plural?"were":"was";
    if(ND_IS(s,"does","do"))return plural?"do":"does";
    if(ND_IS(s,"have","has"))return plural?"have":"has";
    if(ND_IS(s,"isn't","aren't"))return plural?"aren't":"isn't";
    if(ND_IS(s,"wasn't","weren't"))return plural?"weren't":"wasn't";
    if(ND_IS(s,"doesn't","don't"))return plural?"don't":"doesn't";
    if(ND_IS(s,"hasn't","haven't"))return plural?"haven't":"hasn't";
    return s;
}
static bool ecp_time(const NDWord*w){
    return ND_IS(w->key,"monday","tuesday","wednesday","thursday","friday","saturday","sunday","today","tomorrow","yesterday","morning","evening","night","noon","midnight");
}
static bool ecp_prior_predicate(const Knowledge*k,const char*b,const ECPrior*p,ECPA requested,ChatBuf*predicate){
    NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(p->question)),w,EC_LIMIT);
    if(!n)return false;
    size_t aux=ec_qaux(w,n);
    ECEntity actor=ec_question_actor(k,b,p->question);
    /* A copula's complement may start with a determiner or adjective.
       The literal subject can still be identified without classifying
       the complement as a finite verb. */
    if(!actor.valid&&aux<n&&ecp_aux_kind(w[aux].key)==ECP_BE){
        for(size_t z=aux+2;z<n&&z-aux<=12;z++){
            if(!ec_np(k,w,aux+1,z))continue;
            ECEntity a=ec_entity(k,b,ec_words_span(w,aux+1,z),false);
            if(a.valid)actor=a;
        }
    }
    bool wh=ec_wh(w[0].key),adj=ec_adjunct(w[0].key);
    if(aux>=n||!actor.valid){
        /* Prior subject gap: "Who repaired the radio?" supplies the
           finite lemma and its original explicit object. */
        if(!p->accepted||n<2||!ND_IS(w[0].key,"who","which","what")||requested!=ECP_DO)return false;
        size_t v=1;if(!strcmp(w[0].key,"which"))v=2;
        if(v>=n)return false;
        LexVerb lex={0};
        if(!ec_verb(k,w+v,LX_PAST|LX_THIRD,&lex))return false;
        bool ok=cb_add(predicate,lex.lemma);
        if(ok&&v+1<n)ok=cb_add(predicate," ")&&ec2_append_span(predicate,w,v+1,n);
        return ok;
    }
    ECPA old=ecp_aux_kind(w[aux].key);
    if(old!=requested)return false;
    size_t v=aux+1;while(v<n&&w[v].s.z<=actor.text.z)v++;
    if(v>=n)return false;
    if(!wh)return ec2_append_span(predicate,w,v,n);
    if(!p->accepted||!ec_literal(nd_text(p->proof),nd_text(p->answer)))return false;
    if(adj){
        if(!ND_IS(w[0].key,"where","when"))return false;
        NDWord aw[EC_LIMIT];size_t an=nd_words(nd_text(p->answer),aw,EC_LIMIT);
        if(!an)return false;
        const char*prep="";
        if(!ec_prep(aw[0].key)){
            if(!strcmp(w[0].key,"where"))prep="in ";
            else if(ecp_time(aw)&&ND_IS(aw[0].key,"today","tomorrow","yesterday"))prep="";
            else if(ecp_time(aw))prep="on ";
            else if(an==1&&strlen(aw[0].key)==4&&isdigit((unsigned char)aw[0].key[0]))prep="in ";
            else prep="at ";
        }
        /* Do not drop an explicit surrounding argument when inheriting an
           adjunct. A stranded preposition is preserved and not doubled. */
        if(ec_prep(w[n-1].key)){if(ec_prep(aw[0].key))return false;prep="";}
        return ec2_append_span(predicate,w,v,n)&&cb_add(predicate," ")&&cb_add(predicate,prep)&&cb_add(predicate,p->answer);
    }
    if(!ND_IS(w[0].key,"what","who","whom","which")||old!=ECP_DO)return false;
    NDWord aw[EC_LIMIT];size_t an=nd_words(nd_text(p->answer),aw,EC_LIMIT);
    if(!an||!ec_np(k,aw,0,an))return false;
    size_t gap=v;
    while(gap<n&&ec_adverb(w[gap].key))gap++;
    if(gap>=n||!ec_verb(k,w+gap,LX_BASE,NULL))return false;
    gap++;
    if(gap<n){
        if(gap+1==n&&ec_prep(w[gap].key))gap=n;
        else if(ND_IS(w[gap].key,"up","off","out","down","away","back"))gap++;
        else if(!ec_prep(w[gap].key))return false;
    }
    bool ok=ec2_append_span(predicate,w,v,gap)&&cb_add(predicate," ")&&ec_add_name(predicate,nd_question(nd_text(p->answer)));
    if(ok&&gap<n)ok=cb_add(predicate," ")&&ec2_append_span(predicate,w,gap,n);
    return ok;
}
bool reading_exp2_context_polar(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!ec_valid(k,b,i,q,out,p))return true;
    *p=false;NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT);
    ECPShort r=ecp_short(w,n);if(!r.kind)return true;
    ECPrior prior=ec_prior(i,b);if(prior.ambiguous)return true;
    ECEntity subject={0};
    if(r.z-r.a==1&&ec2_gender_ref(w[r.a].key))subject=ec2_topic(k,b,&prior,ec_ref(w[r.a].key));
    else if(ec_np(k,w,r.a,r.z))subject=ec_entity(k,b,ec_words_span(w,r.a,r.z),false);
    if(!subject.valid)return true;
    ChatBuf pred={0},expanded={0},proof={0};
    if(!ecp_prior_predicate(k,b,&prior,r.kind,&pred)){free(pred.s);return true;}
    bool ok=cb_add(&expanded,ecp_agree(r.aux,subject.type))&&cb_add(&expanded," ")&&ec_add_name(&expanded,subject.text)&&cb_add(&expanded," ")&&cb_add(&expanded,pred.s)&&cb_add(&expanded,"?")&&ec_proof_append(&proof,subject.proof);
    if(ok&&prior.accepted&&!strstr(proof.s,prior.proof))ok=ec_proof_append(&proof,nd_text(prior.proof));
    if(ok)ok=ec_take_read(k,b,expanded.s,nd_text(proof.s),out,p);
    free(pred.s);free(expanded.s);free(proof.s);return ok;
}
bool reading_exp2_context_polar_scope(const Knowledge*k,const char*b,const ReadIndex*i,const char*q){
    Evidence e={0};bool p=false;
    if(!k||!b||!q||!i||!i->recent_question||strlen(q)>256||i->hard_limited)return false;
    NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT);
    ECPShort r=ecp_short(w,n);if(!r.kind)return false;
    ECPrior prior=ec_prior(i,b);
    if(prior.ambiguous)return false;
    /* Scope is warranted only if the exact operation can ground a
       continuation; no unrelated auxiliary-leading command is captured. */
    bool good=reading_exp2_context_polar(k,b,i,q,&e,&p)&&e.n&&p;
    evidence_free(&e);return good;
}
