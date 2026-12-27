/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_source_private.h"

/* Participial clauses identify the participant independently of their
 * matrix predicate. Finite views retain that participant, the actual
 * lexical action and its original tense evidence, not a guessed event. */
static bool pp_past(const Knowledge*k,const NrxTokens*t,size_t v){
    return NRX_IS(t->w[v].k,"was","were","had","did")||
        (!nrx_aux(t->w[v].k)&&lexical_verb_known(k,t->w[v].k,LX_PAST)&&!lexical_verb_known(k,t->w[v].k,LX_THIRD));
}
static bool pp_present(const Knowledge*k,const NrxTokens*t,size_t v){
    return NRX_IS(t->w[v].k,"is","am","are","has","have","does","do")||
        (!nrx_aux(t->w[v].k)&&lexical_verb_known(k,t->w[v].k,LX_THIRD)&&!lexical_verb_known(k,t->w[v].k,LX_PAST));
}
static bool pp_plural(const NrxTokens*t,size_t a,size_t z){
    return nrx_eq(t,a,"they")||nrx_eq(t,a,"we")||nrx_eq(t,a,"you")||
        (!t->w[z-1].name&&lexical_nominal_plural(t->w[z-1].k));
}
static bool pp_simple(const NrxTokens*t,size_t a,size_t z){
    if(a>=z)return false;
    for(size_t j=a;j<z;j++){
        if(nrx_conj(t->w[j].k)||nrx_gap(t,j,";:")||
           (j+1==z&&(nrx_det(t->w[j].k)||nrx_prep(t->w[j].k))))return false;
    }
    return true;
}
static bool pp_subject(const Knowledge*k,const NrxTokens*t,size_t a,size_t z){
    if(a>=z)return false;
    if(z==a+1&&NRX_IS(t->w[a].k,"he","she","it","they","we","you","i"))return true;
    return sx4_nominal(k,t,a,z)&&!nrx_det(t->w[z-1].k);
}
static size_t pp_subject_end(const Knowledge*k,const NrxTokens*t,size_t a,size_t z){
    for(size_t j=a+1;j<z&&j-a<12;j++){
        if(nrx_gap(t,j,",;:")||nrx_conj(t->w[j].k))break;
        if(nrx_finite(k,t,j)&&pp_subject(k,t,a,j))return j;
    }
    return 0;
}
static const char*pp_be(const Knowledge*k,const NrxTokens*t,size_t a,size_t z,size_t matrix){
    if(pp_past(k,t,matrix))return pp_plural(t,a,z)?" were ":" was ";
    if(pp_present(k,t,matrix))return pp_plural(t,a,z)?" are ":nrx_eq(t,a,"i")?" am ":" is ";
    return NULL;
}
static bool pp_perfect(const Knowledge*k,const NrxTokens*t,SX4Views*v,size_t a,size_t z,size_t part,size_t end,size_t matrix){
    if(part>=end||!lexical_verb_known(k,t->w[part].k,LX_PART)||!pp_simple(t,part,end))return true;
    const char*aux=pp_past(k,t,matrix)?" had ":pp_present(k,t,matrix)?
        (pp_plural(t,a,z)||nrx_eq(t,a,"i")?" have ":" has "):NULL;
    return aux?sx4_join(v,t,a,z,aux,part,end):true;
}
static bool pp_ongoing(const Knowledge*k,const NrxTokens*t,SX4Views*v,size_t a,size_t z,size_t part,size_t end,size_t matrix){
    if(part>=end||!pp_simple(t,part,end))return true;
    const char*aux=pp_be(k,t,a,z,matrix);
    return aux?sx4_join(v,t,a,z,aux,part,end):true;
}
static bool pp_completed(const Knowledge*k,const NrxTokens*t,SX4Views*v,size_t a,size_t z,size_t part,size_t end,size_t matrix){
    if(part>=end||!pp_simple(t,part,end)||!lexical_verb_known(k,t->w[part].k,LX_ING))return true;
    /* Explicit 'after V-ing' establishes completed prior action in a
       past matrix event; 'before', 'to', and nonactual clauses do not. */
    if(!pp_past(k,t,matrix))return true;
    char base[80];if(!nrx_lemma(k,t,part,LX_ING,base))return true;
    char*finite=NULL;if(!lexical_realize(k,base,LX_PAST,&finite)||!finite){free(finite);return true;}
    ChatBuf b={0};bool ok=nrx_append(&b,t,(NrxSpan){a,z})&&cb_add(&b," ")&&cb_add(&b,finite);
    if(ok&&part+1<end)ok=cb_add(&b," ")&&nrx_append(&b,t,(NrxSpan){part+1,end});
    if(ok)ok=cb_add(&b,".");
    free(finite);if(!ok){free(b.s);return false;}return sx4_add(v,&b);
}
static bool pp_fronted(const Knowledge*k,const NrxTokens*t,SX4Views*v){
    if(t->n<6)return true;
    size_t part=0;bool perfect=nrx_eq(t,0,"having"),after=nrx_eq(t,0,"after"),before=nrx_eq(t,0,"before"),while_=nrx_eq(t,0,"while");
    if(perfect||after||before||while_)part=1;
    if(part>=t->n||!(perfect?lexical_verb_known(k,t->w[part].k,LX_PART):lexical_verb_known(k,t->w[part].k,LX_ING)))return true;
    /* A colon or sentence boundary is not a dangling modifier. Require
       an overt matrix actor and the conventional comma attachment. */
    for(size_t a=part+1;a+1<t->n;a++){
        if(!nrx_gap(t,a,",")||!pp_simple(t,part,a))continue;
        size_t matrix=pp_subject_end(k,t,a,t->n);
        if(!matrix)continue;
        if(!sx4_slice(v,t,a,t->n))return false;
        if(before)return true; /* no prior event asserted */
        if(perfect)return pp_perfect(k,t,v,a,matrix,part,a,matrix);
        if(after)return pp_completed(k,t,v,a,matrix,part,a,matrix);
        return pp_ongoing(k,t,v,a,matrix,part,a,matrix);
    }
    return true;
}
static bool pp_suffix(const Knowledge*k,const NrxTokens*t,SX4Views*v){
    size_t matrix=pp_subject_end(k,t,0,t->n);if(!matrix)return true;
    for(size_t j=matrix+1;j+1<t->n;j++){
        if(!nrx_gap(t,j,",")||!lexical_verb_known(k,t->w[j].k,LX_ING)||
           !pp_simple(t,j,t->n)||!pp_simple(t,matrix,j))continue;
        /* A final -ing supplement is subject-controlled only when it
           follows a simple finite matrix clause whose object cannot
           itself be a competing animate controller.  Motion and
           posture clauses are unambiguously subject-oriented. */
        size_t verb=matrix;
        if(nrx_aux(t->w[verb].k)&&verb+1<j)verb++;
        char lemma[80];if(!nrx_lemma(k,t,verb,LX_PAST|LX_THIRD|LX_PART|LX_ING,lemma)||
           !NRX_IS(lemma,"walk","run","sit","stand","arrive","depart","leave","enter","go","come","travel","return","step","wait","drive","ride","fly","move","sleep"))continue;
        bool competing=false;
        for(size_t x=verb+1;x<j;x++){
            if(NRX_IS(t->w[x].k,"with","alongside","beside","along")){competing=true;break;}
            if(t->w[x].name){ /* capitalized names need an explicit place relation */
                if(x==verb+1||!NRX_IS(t->w[x-1].k,"in","to","at","into","through","toward","towards","from")){competing=true;break;}
            }
            LexSenses senses={0};if(k->lexicon&&lexicon_narrow(k->lexicon,t->w[x].k,"person",&senses)&&senses.n){competing=true;break;}
        }
        if(competing)continue;
        if(!sx4_slice(v,t,0,j))return false;
        return pp_ongoing(k,t,v,0,matrix,j,t->n,matrix);
    }
    return true;
}
static bool pp_interposed(const Knowledge*k,const NrxTokens*t,SX4Views*v){
    if(t->n<6)return true;
    for(size_t a=1;a+3<t->n&&a<10;a++){
        if(!nrx_gap(t,a,",")||!pp_subject(k,t,0,a))continue;
        bool present=lexical_verb_known(k,t->w[a].k,LX_ING);
        bool past=lexical_verb_known(k,t->w[a].k,LX_PART);
        if(!present&&!past&&!nrx_eq(t,a,"having"))continue;
        for(size_t z=a+2;z+1<t->n&&z-a<20;z++){
            if(!nrx_gap(t,z,",")||!nrx_finite(k,t,z)||!pp_simple(t,a,z))continue;
            if(!sx4_join(v,t,0,a," ",z,t->n))return false;
            if(nrx_eq(t,a,"having"))return pp_perfect(k,t,v,0,a,a+1,z,z);
            if(present)return pp_ongoing(k,t,v,0,a,a,z,z);
            /* A passive agent is explicitly licensed by 'by'. An
               adjectival supplement is not a completed transitive event. */
            if(past&&nrx_eq(t,a+1,"by")&&sx4_nominal(k,t,a+2,z))return pp_ongoing(k,t,v,0,a,a,z,z);
            return true;
        }
    }
    return true;
}
static bool pp_reduced(const Knowledge*k,const NrxTokens*t,SX4Views*v){
    if(t->n<6||!NRX_IS(t->w[0].k,"the","this","that"))return true;
    for(size_t a=2;a+3<t->n&&a<10;a++){
        if(nrx_gap(t,a,",;")||!pp_subject(k,t,0,a))continue;
        bool active=lexical_verb_known(k,t->w[a].k,LX_ING);
        bool passive=lexical_verb_known(k,t->w[a].k,LX_PART)&&nrx_eq(t,a+1,"by");
        if(!active&&!passive)continue;
        for(size_t z=a+2;z+1<t->n;z++){
            /* A genuine closing finite predicate cannot be a dependent
               of the reduced clause's noun phrase or preposition. */
            if(!nrx_finite(k,t,z)||nrx_det(t->w[z-1].k)||nrx_prep(t->w[z-1].k)||
               nrx_conj(t->w[z-1].k)||!pp_simple(t,a,z))continue;
            if(!nrx_cop(t->w[z].k)&&!pp_past(k,t,z)&&!pp_present(k,t,z))continue;
            if(passive&&!sx4_nominal(k,t,a+2,z))continue;
            /* Keep the specific definite referent, not a generic class
               claim; source proof includes the original restriction. */
            if(!sx4_join(v,t,0,a," ",z,t->n))return false;
            return pp_ongoing(k,t,v,0,a,a,z,z);
        }
    }
    return true;
}
/* Views are all source-local observations. The original sentence and
 * every role's controller survive even when finite prose is generated
 * for the existing DocGraph parser. */
bool sx4_supplement(const Knowledge*k,const NrxTokens*t,SX4Views*v){
    return pp_fronted(k,t,v)&&pp_interposed(k,t,v)&&pp_suffix(k,t,v)&&pp_reduced(k,t,v);
}
bool reading_exp4_source_participle(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    return reading_exp4_source_project(k,b,i,q,e,p,sx4_supplement,"reading-participle-projection-v1");
}
