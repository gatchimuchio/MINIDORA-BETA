/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_source_private.h"

/* A coordination is an ordered collection of explicit proposition
 * occurrences, not one predicate with a long object string. Keep each
 * actor and any shared finite auxiliary separately from the argument
 * spans. No temporal relation or shared adjunct is manufactured. */
typedef struct {
    size_t begin,verb,end,a,z,aux_a,aux_z;
    unsigned forms;
    bool inherited;
} Sx4Clause;
static bool coord_adverb(const char*s){
    return NRX_IS(s,"then","also","next","later","afterwards","afterward","finally","subsequently","instead","immediately","quickly","slowly","carefully","quietly","suddenly","eventually","soon");
}
static bool coord_detached(const char*s){return NRX_IS(s,"who","whom","whose","which","that","because","although","though","if","unless","whether","when","while","where");}
static size_t coord_subject(const Knowledge*k,const NrxTokens*t,size_t a,size_t z){
    if(a>=z)return 0;
    /* A participle after a conjunction is not a new actor merely
       because a later plural object can serve as a verb in isolation. */
    if(!t->w[a].name&&!nrx_det(t->w[a].k)&&
       !sx4_ref(t->w[a].k)&&lexical_verb_known(k,t->w[a].k,LX_PAST|LX_PART|LX_ING|LX_THIRD))return 0;
    if(a+1<z&&NRX_IS(t->w[a].k,"he","she","it","they","we","you","i")&&nrx_finite(k,t,a+1))return a+1;
    size_t b=sx4_subject_end(k,t,a,z);
    return b&&!nrx_det(t->w[b-1].k)?b:0;
}
static bool coord_aux_chain(const Knowledge*k,const NrxTokens*t,size_t v,size_t z,size_t*end,unsigned*form){
    *end=v;*form=0;if(v>=z)return false;
    if(!nrx_aux(t->w[v].k)){
        *form=lexical_verb_known(k,t->w[v].k,LX_PAST)?LX_PAST: LX_THIRD;
        return nrx_finite(k,t,v);
    }
    size_t q=v+1;
    if(q>=z)return false;
    if(nrx_do(t->w[v].k)&&lexical_verb_known(k,t->w[q].k,LX_BASE)){
        *end=q;*form=LX_BASE;return true;
    }
    if(NRX_IS(t->w[v].k,"has","have","had")&&lexical_verb_known(k,t->w[q].k,LX_PART)){
        while(q+1<z&&(nrx_cop(t->w[q].k)||nrx_eq(t,q,"been"))&&
            lexical_verb_known(k,t->w[q+1].k,LX_PART|LX_ING))q++;
        *end=q;*form=nrx_cop(t->w[q-1].k)&&lexical_verb_known(k,t->w[q].k,LX_ING)?LX_ING:LX_PART;
        return true;
    }
    if(nrx_cop(t->w[v].k)&&lexical_verb_known(k,t->w[q].k,LX_ING|LX_PART)){
        if(nrx_eq(t,q,"being")&&q+1<z&&lexical_verb_known(k,t->w[q+1].k,LX_PART))q++;
        *end=q;*form=lexical_verb_known(k,t->w[q].k,LX_ING)?LX_ING:LX_PART;
        return true;
    }
    /* Plain copular predicate cannot share the be-word with a new
       asserted action unless that action itself has an explicit verb. */
    *form=NRX_IS(t->w[v].k,"was","were","had","did")?LX_PAST:LX_THIRD;return true;
}
static bool coord_predicate(const Knowledge*k,const NrxTokens*t,size_t a,const Sx4Clause*previous,size_t z,size_t*verb,size_t*aux_a,size_t*aux_z,unsigned*forms){
    if(a>=z||t->w[a].name||nrx_det(t->w[a].k)||nrx_prep(t->w[a].k)||nrx_conj(t->w[a].k))return false;
    *aux_a=*aux_z=a;*verb=a;*forms=0;
    if(nrx_aux(t->w[a].k)){
        size_t e=a;if(!coord_aux_chain(k,t,a,z,&e,forms))return false;
        *aux_a=a;*aux_z=e;*verb=e;return true;
    }
    unsigned inherited=previous->forms;
    /* Participles/infinitives are only licensed by the previous overt
       auxiliary of this same subject. In contrast, a new finite verb
       ends the shared auxiliary's force. */
    if(previous->aux_z>previous->aux_a&&
       (inherited==LX_BASE||inherited==LX_PART||inherited==LX_ING)&&
       lexical_verb_known(k,t->w[a].k,inherited)){
        *forms=inherited;*aux_a=previous->aux_a;*aux_z=previous->aux_z;return true;
    }
    if(nrx_finite(k,t,a)&&lexical_verb_known(k,t->w[a].k,LX_PAST|LX_THIRD)){
        unsigned f=previous->forms==LX_PAST?LX_PAST:LX_THIRD;
        if(previous->aux_a==previous->aux_z&&!lexical_verb_known(k,t->w[a].k,f))return false;
        /* A possible plural/nominal list item cannot start a new
           predicate without independent morphological support.
           Do not split a single noun after 'and'. */
        if(f==LX_THIRD&&lexical_nominal_plural(t->w[a].k)&&a+1==z)return false;
        *forms=lexical_verb_known(k,t->w[a].k,LX_PAST)?LX_PAST:LX_THIRD;return true;
    }
    return false;
}
static bool coord_complete(const Knowledge*k,const NrxTokens*t,const Sx4Clause*x){
    if(x->verb>=x->end||x->z<=x->a||x->begin>=x->end)return false;
    if(nrx_aux(t->w[x->verb].k)&&x->verb+1==x->end)return false;
    for(size_t j=x->verb+1;j<x->end;j++){
        if(coord_detached(t->w[j].k))return false; /* attached embedded scope */
        if(j+1==x->end&&(nrx_prep(t->w[j].k)||nrx_conj(t->w[j].k)||nrx_det(t->w[j].k)))return false;
    }
    /* A bare final base verb following a shared auxiliary is permitted
       when its intransitivity follows from morphology and prior clause;
       no missing object is invented. */
    (void)k;return true;
}
static bool coord_render(SX4Views*v,const NrxTokens*t,const Sx4Clause*x){
    if(!x->inherited)return sx4_slice(v,t,x->begin,x->end);
    ChatBuf b={0};
    bool ok=nrx_append(&b,t,(NrxSpan){x->a,x->z})&&cb_add(&b," ");
    if(ok&&x->aux_a<x->aux_z&&x->aux_a<x->begin)ok=nrx_append(&b,t,(NrxSpan){x->aux_a,x->aux_z})&&cb_add(&b," ");
    if(ok)ok=nrx_append(&b,t,(NrxSpan){x->begin,x->end})&&cb_add(&b,".");
    if(!ok){free(b.s);return false;}return sx4_add(v,&b);
}
static bool coord_series(const Knowledge*k,const NrxTokens*t,SX4Views*v,bool*handled){
    *handled=false;if(t->n<5)return true;
    size_t sub_end=coord_subject(k,t,0,t->n),predicate=0;unsigned forms=0;
    if(!sub_end||!coord_aux_chain(k,t,sub_end,t->n,&predicate,&forms))return true;
    Sx4Clause clauses[SX4_MAX]={{0, predicate,t->n,0,sub_end,sub_end,predicate,forms,false}};
    size_t n=1;
    for(size_t j=predicate+1;j<t->n;j++){
        bool and_=nrx_eq(t,j,"and"),but=nrx_eq(t,j,"but"),comma=nrx_gap(t,j,",;"),then=nrx_eq(t,j,"then");
        if(!and_&&!but&&!comma&&!then)continue;
        size_t next=j+(and_||but||then),z=next;
        while(next<t->n&&coord_adverb(t->w[next].k))next++;
        if(next>=t->n||(next==j&&nrx_gap(t,j,",")&&coord_detached(t->w[next].k)))continue;
        Sx4Clause cur={.begin=z,.end=t->n};
        size_t sub=coord_subject(k,t,next,t->n),e=0;unsigned f=0;
        bool new_actor=sub&&coord_aux_chain(k,t,sub,t->n,&e,&f);
        if(new_actor){
            cur.begin=next;cur.a=next;cur.z=sub;cur.aux_a=sub;cur.aux_z=e;cur.verb=e;cur.forms=f;
        }else{
            /* Explicit adjunct offered between conjuncts is not copied
               to prior clauses; preserve it in the inherited clause. */
            if(!coord_predicate(k,t,next,&clauses[n-1],t->n,&cur.verb,&cur.aux_a,&cur.aux_z,&cur.forms))continue;
            if(but&&cur.aux_a<cur.aux_z&&cur.aux_a<cur.begin)continue;
            cur.begin=next;cur.a=clauses[n-1].a;cur.z=clauses[n-1].z;cur.inherited=true;
        }
        /* If comma+adverb followed by an action, the adverb introduces
           that action. The timing token remains in original evidence,
           not made into any invented date or causal claim. */
        size_t end=j;
        if(end<=clauses[n-1].verb)continue;
        clauses[n-1].end=end;
        if(n==SX4_MAX){v->limited=true;*handled=true;return true;}
        clauses[n++]=cur;j=cur.verb;
    }
    if(n==1)return true;
    for(size_t i=0;i<n;i++)if(!coord_complete(k,t,clauses+i))return true;
    *handled=true;
    for(size_t i=0;i<n;i++)if(!coord_render(v,t,clauses+i))return false;
    return true;
}

/* Retain the existing binary path when a series cannot be isolated.
 * Multiple validated clauses are published transactionally instead of
 * detaching just the first conjunction and losing the rest. */
bool sx4_coord(const Knowledge*k,const NrxTokens*t,SX4Views*v){
    bool handled=false;
    if(!coord_series(k,t,v,&handled))return false;
    if(handled)return true;
    for(size_t j=1;j<t->n;j++)if(coord_detached(t->w[j].k))return true;
    size_t subject=sx4_subject_end(k,t,0,t->n);if(!subject)return true;
    for(size_t j=subject+2;j+1<t->n;j++){
        bool is_and=nrx_eq(t,j,"and"),is_but=nrx_eq(t,j,"but");
        if(!is_and&&!is_but&&!nrx_gap(t,j,";"))continue;
        size_t next=is_and||is_but?j+1:j;
        size_t second=coord_subject(k,t,next,t->n);
        if(second){
            if(!sx4_slice(v,t,0,j)||!sx4_slice(v,t,next,t->n))return false;
            break;
        }
        if(is_and&&nrx_finite(k,t,next)&&!nrx_aux(t->w[next].k)&&next+1<t->n){
            if(nrx_aux(t->w[subject].k))continue;
            if(!sx4_slice(v,t,0,j)||!sx4_join(v,t,0,subject," ",next,t->n))return false;
            break;
        }
    }
    return true;
}
bool reading_exp4_source_coordination(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    return reading_exp4_source_project(k,b,i,q,e,p,sx4_coord,"reading-conjunct-projection-v1");
}
