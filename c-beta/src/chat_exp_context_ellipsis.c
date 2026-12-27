/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_context_private.h"

/* Incomplete new questions are reconstructed from an explicitly identified
   antecedent question. Subject, predicate, argument and adjunct are kept
   separate; prior WH answers fill only that WH gap. */
static bool ece_positive(const char*s){return s&&(ec_same_value(s,"Yes")||chat_equal(s,"一致"));}
static bool ece_add_range(ChatBuf*b,const NDWord*w,size_t a,size_t z){
    return a<z&&cb_addn(b,w[a].s.a,(size_t)(w[z-1].s.z-w[a].s.a));
}
static const char *ece_agree(const char*s,ECType type){
    bool plural=type==EC_PLURAL;
    if(ND_IS(s,"is","am","are"))return plural?"are":"is";
    if(ND_IS(s,"was","were"))return plural?"were":"was";
    if(ND_IS(s,"do","does"))return plural?"do":"does";
    if(ND_IS(s,"have","has"))return plural?"have":"has";
    return s;
}
static bool ece_parallel(const Knowledge*k,const char*b,const ECPrior*prior,const NDWord*w,size_t n,size_t a,
                         const NDWord*old,size_t m,Evidence*out,bool*p){
    if(!m||a>=n)return true;
    size_t q=a;
    if(q+2<n&&ND_IS(w[q].key,"what","how")&&!strcmp(w[q+1].key,"about"))q+=2;
    else if(a==0){
        /* Bare literal noun fragments are document continuations, not
           generic imperatives. */
        if(n>8||ec_wh(w[0].key)||ec_aux(w[0].key)||ND_IS(w[0].key,"write","generate","create","explain","summarize","translate","search","find","open","calculate","remember","forget","show","draw","list","tell","delete","save","run","go","read","continue","stop","thanks","thank","okay","ok"))return true;
        if(ec_verb(k,w,LX_PAST|LX_THIRD,NULL)&&!isupper((unsigned char)*w[0].s.a))return true;
    }
    if(q>=n||!ec_np(k,w,q,n))return true;
    ECEntity target=ec_entity(k,b,ec_words_span(w,q,n),false),actor=ec_question_actor(k,b,prior->question);
    if(!target.valid||!actor.valid||ec_exact(target.text,actor.text))return true;
    size_t aux=ec_qaux(old,m);
    if(aux>=m||old[aux+1].s.a!=actor.text.a)return true;
    size_t z=aux+1;while(z<m&&old[z].s.z<=actor.text.z)z++;
    if(z>=m&&ec_do(old[aux].key))return true;
    ChatBuf expanded={0};bool ok=true;
    if(aux)ok=ece_add_range(&expanded,old,0,aux)&&cb_add(&expanded," ");
    if(ok)ok=cb_add(&expanded,ece_agree(old[aux].key,target.type))&&cb_add(&expanded," ")&&ec_add_name(&expanded,target.text);
    if(ok&&z<m)ok=cb_add(&expanded," ")&&ece_add_range(&expanded,old,z,m);
    if(ok)ok=cb_add(&expanded,"?")&&ec_take_read(k,b,expanded.s,target.proof,out,p);
    free(expanded.s);return ok;
}
static bool ece_wanted(const NDWord*w,size_t n,size_t a,size_t*end){
    if(a>=n)return false;
    if(ec_adjunct(w[a].key)){
        if(n==a+1||(n==a+2&&ND_IS(w[a+1].key,"exactly","so"))){*end=a+1;return true;}
        if(!strcmp(w[a].key,"how")&&n==a+2&&ND_IS(w[a+1].key,"long","often","far")){*end=n;return true;}
        if(n>=a+3&&ec_aux(w[a+1].key)&&ND_IS(w[a+2].key,"that","it","this")&&
           (n==a+3||(n==a+4&&ND_IS(w[a+3].key,"happen","happened","occur","occurred")))){
            *end=a+1;return true;
        }
    }
    if(n==a+2&&ND_IS(w[a].key,"with","for","from","to","by")&&ND_IS(w[a+1].key,"whom","who","what")){
        *end=n;return true;
    }
    return false;
}
/* Recover a single subject-gap finite clause, not an object-gap query. */
static bool ece_subject_gap(const Knowledge*k,const NDWord*old,size_t m,const ECPrior*prior,ChatBuf*s){
    ECEntity answer={0};
    if(!prior->accepted||m<2||!ND_IS(old[0].key,"who","what","which"))return false;
    NDWord answer_words[EC_LIMIT];size_t an=nd_words(nd_text(prior->answer),answer_words,EC_LIMIT);
    if(!an||!ec_np(k,answer_words,0,an)||!ec_literal(nd_text(prior->proof),nd_text(prior->answer)))return false;
    answer.text=nd_question(nd_text(prior->answer));answer.type=ec_type(k,answer.text,!strcmp(old[0].key,"who"));
    size_t v=1;
    if(!strcmp(old[0].key,"which")){
        v=2;
        while(v<m&&v<6&&!ec_aux(old[v].key)&&!ec_verb(k,old+v,LX_PAST|LX_THIRD,NULL))v++;
    }
    if(v>=m)return false;
    LexVerb lex={0};
    if(ec_be(old[v].key)){
        if(!cb_add(s,ece_agree(old[v].key,answer.type))||!cb_add(s," ")||!ec_add_name(s,answer.text))return false;
    }else if(ec_verb(k,old+v,LX_PAST|LX_THIRD,&lex)){
        const char*aux=lex.forms&LX_PAST?"did":answer.type==EC_PLURAL?"do":"does";
        if(!cb_add(s,aux)||!cb_add(s," ")||!ec_add_name(s,answer.text)||!cb_add(s," ")||!cb_add(s,lex.lemma))return false;
    }else return false;
    return v+1==m||(cb_add(s," ")&&ece_add_range(s,old,v+1,m));
}
/* Subject is explicit. Fill only the antecedent WH operand when the
   old question requests an object (including a stranded preposition). */
static bool ece_clause(const Knowledge*k,const char*b,const NDWord*old,size_t m,const ECPrior*prior,ChatBuf*s,bool*local){
    bool wh=ec_wh(old[0].key),adj=ec_adjunct(old[0].key);
    size_t aux=ec_qaux(old,m);
    ECEntity actor=ec_question_actor(k,b,prior->question);
    if(aux==m||!actor.valid){
        if(!ece_subject_gap(k,old,m,prior,s))return false;
        *local=false;return true;
    }
    if(!wh&&!ece_positive(prior->answer))return false;
    if(adj&&!prior->accepted)return false;
    if(!wh||adj){
        if(aux+1>=m)return false;
        /* Re-asking another coordinate of a previously grounded
           adjunct should use exactly the selected proof event. */
        *local=adj;
        return ece_add_range(s,old,aux,m);
    }
    if(!prior->accepted||!ND_IS(old[0].key,"what","who","whom","which"))return false;
    NDWord aw[EC_LIMIT];size_t an=nd_words(nd_text(prior->answer),aw,EC_LIMIT);
    if(!an||!ec_np(k,aw,0,an)||!ec_literal(nd_text(prior->proof),nd_text(prior->answer)))return false;
    if(!ec_do(old[aux].key)&&!ND_IS(old[aux].key,"will","would","can","could","should","could"))return false;
    size_t v=aux+1;while(v<m&&old[v].s.z<=actor.text.z)v++;
    while(v<m&&ec_adverb(old[v].key))v++;
    if(v>=m||!ec_verb(k,old+v,LX_BASE,NULL))return false;
    /* A trailing preposition binds the requested object. A prepositional
       phrase that is already complete remains after that new object. */
    size_t gap=v+1;
    if(gap<m){
        if(gap+1==m&&ec_prep(old[gap].key))gap=m;
        else if(ec_prep(old[gap].key)){}
        else if(ND_IS(old[gap].key,"up","off","out","down","away","back"))gap++;
        else return false;
    }
    if(gap<=aux)return false;
    bool ok=ece_add_range(s,old,aux,gap)&&cb_add(s," ")&&ec_add_name(s,nd_question(nd_text(prior->answer)));
    if(ok&&gap<m)ok=cb_add(s," ")&&ece_add_range(s,old,gap,m);
    return ok;
}
bool reading_exp_context_ellipsis(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!ec_valid(k,b,i,q,out,p))return true;
    *p=false;NDWord w[EC_LIMIT],old[EC_LIMIT];
    size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT),a=0;
    ECPrior prior=ec_prior(i,b);
    if(prior.ambiguous)return true;
    size_t m=nd_words(nd_question(nd_text(prior.question)),old,EC_LIMIT);
    if(!n||!m)return true;
    if(ND_IS(w[0].key,"and","also","so"))a++;
    bool parallel=ece_parallel(k,b,&prior,w,n,a,old,m,out,p);
    if(!parallel||out->n)return parallel;
    size_t end=0;
    if(!ece_wanted(w,n,a,&end)||!prior.accepted)return true;
    /* A repeated adjunct is not a request for a different coordinate.
       Existing exact answer/history operations own that case. */
    if(!strcmp(w[a].key,old[0].key)&&end==a+1)return true;
    ChatBuf clause={0},expanded={0};bool local=false;
    bool build=ece_clause(k,b,old,m,&prior,&clause,&local);
    if(!build){free(clause.s);return true;}
    bool ok=ece_add_range(&expanded,w,a,end)&&cb_add(&expanded," ")&&cb_add(&expanded,clause.s)&&cb_add(&expanded,"?");
    if(ok){
        if(local){
            /* Only the actual event proof is in scope, not every other
               event sharing its actor or predicate. Joined proof lines
               require one original sentence containing the prior value. */
            NDSpan s={0},select={0};const char*cur=prior.proof,*z=cur+strlen(cur);
            while(nd_next_sentence(&cur,z,&s))if(ec_literal(s,nd_text(prior.answer))){
                if(select.a){select=(NDSpan){0};break;}
                select=s;
            }
            if(select.a){
                char*scope=nd_slice(select);
                if(scope&&strstr(b,scope))ok=ec_take_read(k,scope,expanded.s,nd_text(scope),out,p);
                free(scope);
            }
        }else ok=ec_take_read(k,b,expanded.s,nd_text(prior.proof),out,p);
    }
    free(expanded.s);free(clause.s);return ok;
}


/* Routing ownership is deliberately independent of resolution. It only
   accepts an explicit reference or a syntactically incomplete source-local
   continuation whose antecedent is available. */
bool reading_exp_context_scope(const Knowledge*k,const char*b,const ReadIndex*i,const char*q){
    if(!k||!b||!i||!q||!*q||!i->recent_question||i->hard_limited||strlen(i->recent_question)>1024||strlen(q)>256||strlen(b)>65536)return false;
    ECPrior prior=ec_prior(i,b);
    if(prior.ambiguous)return false;
    NDWord w[EC_LIMIT],old[EC_LIMIT];
    size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT),m=nd_words(nd_question(nd_text(prior.question)),old,EC_LIMIT),a=0;
    if(!n||!m||(!ec_wh(old[0].key)&&!ec_aux(old[0].key)))return false;
    if(ND_IS(w[0].key,"and","also","so"))a++;
    if(a>=n)return false;
    size_t end=0;
    if(ece_wanted(w,n,a,&end))return prior.accepted;
    if(prior.accepted&&n-a<=4){
        if(n-a==2&&ND_IS(w[a].key,"what","which")&&ND_IS(w[a+1].key,"color","colour","size","shape","material","kind","type","name","age"))return true;
        if(n-a==2&&!strcmp(w[a].key,"how")&&ND_IS(w[a+1].key,"old","many","much","long","far","often"))return true;
        if((n-a==2&&!strcmp(w[a].key,"what")&&!strcmp(w[a+1].key,"next"))||
           (n-a==3&&!strcmp(w[a].key,"what")&&ND_IS(w[a+1].key,"happened","came")&&ND_IS(w[a+2].key,"next","afterwards","before")))return true;
        if(n==2&&ND_IS(w[0].key,"and","then")&&ND_IS(w[1].key,"then","what"))return true;
    }
    size_t j=a;
    if(j+2<n&&ND_IS(w[j].key,"what","how")&&!strcmp(w[j+1].key,"about"))j+=2;
    else if(a==0){
        if(n>8||ec_wh(w[0].key)||ec_aux(w[0].key)||ND_IS(w[0].key,"write","generate","create","explain","summarize","translate","search","find","open","calculate","remember","forget","show","draw","list","tell","delete","save","run","go","read","continue","stop","thanks","thank","okay","ok"))return false;
        if(ec_verb(k,w,LX_PAST|LX_THIRD,NULL)&&!isupper((unsigned char)*w[0].s.a))return false;
    }
    if(j>=n||n-j>8||!ec_np(k,w,j,n)||!ec_question_actor(k,b,prior.question).valid)return false;
    return ec_entity(k,b,ec_words_span(w,j,n),false).valid;
}
