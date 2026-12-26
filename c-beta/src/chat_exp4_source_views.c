/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_source_private.h"
bool reading_registry_direct(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool reading_registry_advanced(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool);
bool reading_registry_extensions(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool);
bool reading_registry_expanded_raw(const Knowledge*,const char*,const char*,Evidence*,bool*,bool*);
bool reading_exp4_direct(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool*);
static bool function(const char*s){
    return NRX_IS(s,"what","who","whom","whose","when","where","why","which","how","is","am","are","was","were","did","do","does","has","have","had","been","be","can","could","would","will","should","may","might","must","the","a","an","and","or","in","on","at","by","to","of","from","with","for","about","as","many","much","old","long","name","type","kind","year","time","day","number","color","colour","not","never","person");
}
static bool relevant(const Knowledge*k,const NrxTokens*q,const NrxTokens*t){
    size_t n=0,hits=0;
    for(size_t j=0;j<q->n;j++){
        const char*s=q->w[j].k;if(function(s))continue;
        n++;bool hit=false;
        for(size_t z=0;z<t->n&&!hit;z++)
            if(!strcmp(s,t->w[z].k)||lexical_noun_equal(s,t->w[z].k)||
               (lexical_verb_known(k,s,LX_BASE)&&nrx_match(k,t,z,LX_THIRD|LX_PAST|LX_PART|LX_ING,s)))hit=true;
        if(q->w[j].name&&j&&!hit)return false;
        hits+=(size_t)hit;
    }
    return hits&&hits==n;
}
static bool evaluate(const Knowledge*k,const char*v,const char*q,Evidence*e,bool*p,bool*conf){
    ReadIndex empty={0};bool ok=reading_registry_direct(k,v,q,e,p);
    if(ok&&!e->n)ok=reading_grounded_reason(k,v,q,e,p);
    if(ok&&!e->n)ok=reading_expanded_query(k,v,q,e,p);
    if(ok&&!e->n&&!er_polar_question(q)){
        char*focus=NULL;ok=reading_span_query(k,v,q,e,&focus);free(focus);*p=false;
    }
    if(ok&&!e->n)ok=reading_registry_advanced(k,v,&empty,q,e,p,false);
    if(ok&&!e->n)ok=reading_registry_extensions(k,v,&empty,q,e,p,false);
    if(ok&&!e->n)ok=reading_registry_expanded_raw(k,v,q,e,p,conf);
    if(ok&&!e->n&&!*conf)ok=reading_exp4_direct(k,v,&empty,q,e,p,conf);
    if(e->n&&*p!=er_polar_question(q))evidence_free(e);
    return ok;
}
/* All detached clauses are only candidate observations. Every successful
 * answer is linked to the unchanged original sentence. */
bool reading_exp4_source_project(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p,SX4Project make,const char*origin){
    (void)i;
    if(!k||!b||!q||!out||!p||out->n||!er_explicit(q)||er_scope(q)||strlen(b)>65536||strlen(q)>800)return true;
    NrxTokens qt=nrx_tokenize(q,q+strlen(q));if(qt.overflow||qt.n<2)return true;
    ErPick pick={0},observed={0};bool ok=true;const char*cur=b,*a,*z;size_t count=0;
    while(ok&&!pick.conflict&&nrx_sentence(&cur,&a,&z)){
        if(++count>1024){pick.conflict=true;break;}
        NrxTokens t=nrx_tokenize(a,z);if(t.overflow||t.n<3||!relevant(k,&qt,&t))continue;
        SX4Views v={0};bool risky=nrx_risky(&t);
        if(!risky)ok=make(k,&t,&v);
        if(v.limited)pick.conflict=true;
        for(size_t j=0;j<v.count;j++){
            if(ok&&!pick.conflict){
                NrxTokens vt=nrx_tokenize(v.text[j],v.text[j]+strlen(v.text[j]));
                if(!vt.overflow&&relevant(k,&qt,&vt)){
                    Evidence e={0},mapped={0};bool polar=false,conf=false;
                    ok=evaluate(k,v.text[j],q,&e,&polar,&conf);
                    if(conf)pick.conflict=true;
                    if(ok&&!conf&&e.n){
                        char*proof=chat_slice(a,(size_t)(z-a));ok=proof!=NULL;
                        for(size_t x=0;x<e.n&&ok;x++)ok=evidence_add(&mapped,e.e[x].value,"提示資料（複文明示命題）",proof,origin);
                        free(proof);
                        if(ok)er_offer(&pick,b,&mapped,polar);
                    }
                    evidence_free(&e);evidence_free(&mapped);
                }
            }
            free(v.text[j]);
        }
    }
    /* Independently check other relevant original clauses only after a
       projection supplied a candidate; mere relevance is not evidence. */
    cur=b;count=0;
    while(ok&&pick.pick.n&&!pick.conflict&&!observed.conflict&&nrx_sentence(&cur,&a,&z)){
        if(++count>1024){pick.conflict=true;break;}
        if(pick.pick.e[0].document&&strlen(pick.pick.e[0].document)==(size_t)(z-a)&&!memcmp(a,pick.pick.e[0].document,(size_t)(z-a)))continue;
        NrxTokens t=nrx_tokenize(a,z);
        if(t.overflow||t.n<3||!relevant(k,&qt,&t))continue;
        char*raw=chat_slice(a,(size_t)(z-a));if(!raw){ok=false;break;}
        Evidence e={0};bool polar=false,conf=false;
        ok=evaluate(k,raw,q,&e,&polar,&conf);
        if(conf)observed.conflict=true;
        if(ok)er_offer(&observed,b,&e,polar);
        evidence_free(&e);free(raw);
    }
    if(observed.conflict||(observed.pick.n&&pick.pick.n&&
        (observed.polar!=pick.polar||!chat_equal(er_surface(observed.pick.e[0].value),er_surface(pick.pick.e[0].value)))))pick.conflict=true;
    evidence_free(&observed.pick);*p=false;return er_finish(&pick,out,p,ok);
}
