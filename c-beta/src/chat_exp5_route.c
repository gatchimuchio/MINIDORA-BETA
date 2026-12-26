/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_repair.h"

/* Independent source-proof expansion. The caller retains the existing
 * adoption decision, source-scope guard and identity stop. */
#define P(x) bool reading_exp5_##x(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*)
P(polar_universal);P(polar_location);P(polar_kinship);P(polar_inverse);P(polar_continuity);
P(wh_attribute);P(wh_reduced);P(wh_duration);P(wh_quantity);P(wh_causal);P(wh_calendar);P(wh_classfield);
P(ref_chain);P(ref_possessive);P(ref_definite);P(ref_ellipsis);P(ref_quote);
#undef P
bool reading_exp6_wh_count(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp6_wh_difference(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef bool(*Provider5)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static const Provider5 polar5[]={reading_exp5_polar_universal,reading_exp5_polar_location,reading_exp5_polar_kinship,reading_exp5_polar_inverse,reading_exp5_polar_continuity};
static const Provider5 wh5[]={reading_exp5_wh_attribute,reading_exp5_wh_reduced,reading_exp5_wh_duration,reading_exp5_wh_quantity,reading_exp5_wh_causal,reading_exp5_wh_calendar,reading_exp5_wh_classfield,reading_exp6_wh_count,reading_exp6_wh_difference};
static const Provider5 refs5[]={reading_exp5_ref_chain,reading_exp5_ref_possessive,reading_exp5_ref_definite,reading_exp5_ref_ellipsis,reading_exp5_ref_quote};
bool reading_exp4_direct(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool*);
bool reading_registry_expanded_raw(const Knowledge*,const char*,const char*,Evidence*,bool*,bool*);
size_t reading_exp5_query_embed(const Knowledge*,const char*,char**,size_t);
size_t reading_request_projections(const Knowledge*,const char*,char**,size_t);
size_t reading_discourse_reformulations(const Knowledge*,const char*,const ReadIndex*,const char*,char**,size_t);
bool reading_next_discourse_scope(const char*);

static bool x5_collect(const Provider5*fs,size_t n,const Knowledge*k,const char*b,const ReadIndex*i,const char*q,ErPick*p){
    bool ok=true;
    for(size_t j=0;j<n&&ok&&!p->conflict;j++){
        Evidence e={0};bool polar=false;ok=fs[j](k,b,i,q,&e,&polar);
        if(ok)er_offer(p,b,&e,polar);
        evidence_free(&e);
    }
    return ok;
}
bool reading_exp5_direct(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p,bool*conf){
    if(conf)*conf=false;
    if(!k||!b||!q||!out||!p||out->n||strlen(b)>65536||strlen(q)>1024||!er_head(q))return true;
    ErPick pick={0};bool ok=er_polar_question(q)?
        x5_collect(polar5,sizeof polar5/sizeof*polar5,k,b,i,q,&pick):
        x5_collect(wh5,sizeof wh5/sizeof*wh5,k,b,i,q,&pick);
    if(conf)*conf=pick.conflict;
    *p=false;return er_finish(&pick,out,p,ok);
}
static bool x5_view(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,ErPick*pick,bool legacy){
    if(!er_explicit(q)||reading_next_discourse_scope(q))return true;
    Evidence e={0};bool p=false,c=false;
    bool ok=reading_exp5_direct(k,b,i,q,&e,&p,&c);
    if(ok&&!c&&!e.n&&legacy)ok=reading_exp4_direct(k,b,i,q,&e,&p,&c);
    if(ok&&!c&&!e.n&&legacy)ok=reading_registry_raw_status(k,b,q,&e,&p,&c);
    if(ok&&!c&&!e.n&&legacy)ok=reading_registry_expanded_raw(k,b,q,&e,&p,&c);
    if(c)pick->conflict=true;
    if(ok)er_offer(pick,b,&e,p);
    evidence_free(&e);
    if(ok&&!pick->conflict&&!pick->pick.n)
        ok=x5_collect(refs5,sizeof refs5/sizeof*refs5,k,b,i,q,pick);
    return ok;
}
static bool x5_views(const Knowledge*k,const char*b,const ReadIndex*i,char**v,size_t n,ErPick*pick,bool legacy){
    bool ok=true;
    for(size_t j=0;j<n;j++){
        if(ok&&!pick->conflict)ok=x5_view(k,b,i,v[j],pick,legacy);
        free(v[j]);
    }
    return ok;
}
bool reading_exp5_route(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p,bool identity_only){
    if(!k||!b||!i||!q||!out||!p||out->n||i->hard_limited||strlen(b)>65536||strlen(q)>1024||reading_next_discourse_scope(q))return true;
    ErPick pick={0};bool ok=true;char*v[12]={0};
    if(!identity_only){
        if(er_head(q)&&er_ref(q)){const Provider5 quoted[]={reading_exp5_ref_quote};ok=x5_collect(quoted,1,k,b,i,q,&pick);}
        if(ok&&!pick.conflict&&!pick.pick.n&&er_explicit(q))ok=x5_view(k,b,i,q,&pick,false);
        if(ok&&!pick.conflict&&!pick.pick.n){
            size_t n=reading_exp5_query_embed(k,q,v,12);
            ok=x5_views(k,b,i,v,n,&pick,true);
        }
        if(ok&&!pick.conflict&&!pick.pick.n&&er_explicit(q)){
            size_t n=reading_query_projections(k,q,v,12);
            ok=x5_views(k,b,i,v,n,&pick,false);
        }
        if(ok&&!pick.conflict&&!pick.pick.n){
            size_t n=reading_request_projections(k,q,v,12);
            ok=x5_views(k,b,i,v,n,&pick,false);
        }
        /* Only a previously non-blocked discourse coordinate can be
           reformulated here; no reference is selected by answer frequency. */
        if(ok&&!pick.conflict&&!pick.pick.n&&i->recent_question&&!i->limited&&er_ref(q)){
            size_t n=reading_discourse_reformulations(k,b,i,q,v,12);
            ok=x5_views(k,b,i,v,n,&pick,false);
        }
    }
    *p=false;return er_finish(&pick,out,p,ok);
}
