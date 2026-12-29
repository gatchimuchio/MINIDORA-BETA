/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_repair.h"

/* This registry is supplementary to all established reading routes.
 * Candidates must quote the actual supplied source. Shared identity
 * blockers authorize only a provider that can establish its own context. */
#define GROWTH(name) bool reading_growth_##name(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*)
GROWTH(ratio);GROWTH(partwhole);
GROWTH(respective);GROWTH(exception);GROWTH(ordinal);
GROWTH(reciprocal);GROWTH(pair_context);GROWTH(pair_source);
#undef GROWTH
typedef bool(*GrowthProvider)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_growth_route(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p,bool context_only){
    if(!k||!b||!i||!q||!out||!p||out->n||i->hard_limited||strlen(b)>CHAT_DOCUMENT_MAX||strlen(q)>CHAT_TEXT_MAX)return true;
    static const struct{GrowthProvider run;bool context;} modules[]={
        {reading_growth_ratio,false},{reading_growth_partwhole,false},
        {reading_growth_respective,false},{reading_growth_exception,false},{reading_growth_ordinal,false},
        {reading_growth_reciprocal,false},{reading_growth_pair_source,false},{reading_growth_pair_context,true}
    };
    ErPick pick={0};bool ok=true;*p=false;
    for(size_t j=0;j<sizeof modules/sizeof *modules&&ok&&!pick.conflict;j++){
        if(context_only&&!modules[j].context)continue;
        Evidence e={0};bool polar=false;
        ok=modules[j].run(k,b,i,q,&e,&polar);
        if(ok)er_offer(&pick,b,&e,polar);
        evidence_free(&e);
    }
    return er_finish(&pick,out,p,ok);
}

/* Exact source-and-request ownership for non-single-slot structures.
 * If the guarded operation cannot establish its result, it may not be
 * replaced by a different legacy coordinate. */
typedef bool(*GrowthScope)(const Knowledge*,const char*,const char*);
bool reading_growth_respective_scope(const Knowledge*,const char*,const char*);
bool reading_growth_exception_scope(const Knowledge*,const char*,const char*);
bool reading_growth_ordinal_scope(const Knowledge*,const char*,const char*);
static const struct { GrowthScope scope; GrowthProvider run; } semantic_ops[]={
    {reading_growth_respective_scope,reading_growth_respective},
    {reading_growth_exception_scope,reading_growth_exception},
    {reading_growth_ordinal_scope,reading_growth_ordinal}
};
bool reading_growth_semantic_scope(const Knowledge*k,const char*b,const char*q){
    if(!k||!b||!q||strlen(b)>CHAT_DOCUMENT_MAX||strlen(q)>CHAT_TEXT_MAX)return false;
    for(size_t j=0;j<sizeof semantic_ops/sizeof *semantic_ops;j++)
        if(semantic_ops[j].scope(k,b,q))return true;
    return false;
}
bool reading_growth_semantic_project(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!k||!b||!i||!q||!out||!p||out->n||i->hard_limited)return true;
    ErPick pick={0};bool ok=true;*p=false;
    for(size_t j=0;j<sizeof semantic_ops/sizeof *semantic_ops&&ok&&!pick.conflict;j++){
        if(!semantic_ops[j].scope(k,b,q))continue;
        Evidence e={0};bool polar=false;
        ok=semantic_ops[j].run(k,b,i,q,&e,&polar);
        if(ok)er_offer(&pick,b,&e,polar);
        evidence_free(&e);
    }
    return er_finish(&pick,out,p,ok);
}

/* An explicit composition request is not a single-slot WH projection.
   Only its complete arithmetic result is eligible for adoption. */
bool reading_growth_ratio_scope(const Knowledge*,const char*);
bool reading_growth_partwhole_scope(const Knowledge*,const char*);
bool reading_growth_partwhole_project(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool*);
bool reading_exp5_wh_quantity(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_growth_numeric_scope(const Knowledge*k,const char*q){
    return reading_growth_ratio_scope(k,q)||reading_growth_partwhole_scope(k,q);
}
bool reading_growth_numeric_project(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(reading_growth_ratio_scope(k,q))return reading_growth_ratio(k,b,i,q,out,p);
    bool conflict=false;
    bool ok=reading_growth_partwhole_project(k,b,i,q,out,p,&conflict);
    /* Existing explicit fraction/percent observations remain valid when
       the source contains no composed cardinalities. */
    if(ok&&!conflict&&!out->n)ok=reading_exp5_wh_quantity(k,b,i,q,out,p);
    return ok;
}

/* Positive, independently observed correction only. A literal reciprocal
 * or ordered-reference placeholder is not its bound participant; a raw
 * count is not the requested proportion. Other established answers are
 * never reconsidered merely because a supplemental provider exists. */
bool reading_growth_correction(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,const char*old,Evidence*out){
    if(!k||!b||!i||!q||!old||!out||out->n||i->hard_limited)return true;
    const char*v=er_skip(old);
    GrowthProvider candidate=NULL;
    if(chat_equal(v,"each other")||chat_equal(v,"one another"))candidate=reading_growth_reciprocal;
    else if(chat_equal(v,"former")||chat_equal(v,"latter")||chat_equal(v,"the former")||chat_equal(v,"the latter"))candidate=reading_growth_pair_source;
    else if(er_prefix(er_skip(q),"how many times as many "))candidate=reading_growth_ratio;
    else if(er_prefix(er_skip(q),"what percentage ")||er_prefix(er_skip(q),"what percent ")||
            er_prefix(er_skip(q),"what fraction of ")||er_prefix(er_skip(q),"what proportion of ")){
        candidate=reading_growth_partwhole;
        if(er_prefix(er_skip(q),"what percentage more ")||er_prefix(er_skip(q),"what percentage fewer ")||
           er_prefix(er_skip(q),"what percentage less ")||er_prefix(er_skip(q),"what percent more ")||
           er_prefix(er_skip(q),"what percent fewer ")||er_prefix(er_skip(q),"what percent less "))candidate=reading_growth_ratio;
    }
    if(!candidate)return true;
    Evidence e={0};bool polar=false;bool ok=candidate(k,b,i,q,&e,&polar);
    if(ok&&!polar&&e.n==1&&er_unref(e.e[0].value)&&!chat_equal(v,e.e[0].value)&&reading_raw_proof_valid(b,&e)){
        *out=e;e=(Evidence){0};
    }
    evidence_free(&e);return ok;
}
