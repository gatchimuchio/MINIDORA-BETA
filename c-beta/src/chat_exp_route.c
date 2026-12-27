/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_repair.h"
/* 既存回答は変えず、完全原文へ独立照合した証拠を追加する。 */
bool reading_registry_exp3(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool,bool*);
bool reading_registry_exp2(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool,bool*);
bool reading_registry_expanded(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool,bool*);
bool reading_exp_query_repair(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_query_lexical(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_source_view(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_typography(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static bool exr_prior(const Knowledge*k,const ReadIndex*i,const char*q,const Evidence*e,bool p,bool*conflict){
    if(!i->limited||!e->n)return true;
    ReadIndex observed=*i;ReadResult r={0};Evidence old={0};EventGraph events={0};
    bool ok=reading_index_query(k,&observed,&events,q,&old,&r);
    if(r.conflict)*conflict=true;
    if(p&&r.polar)for(size_t j=0;j<old.n;j++)if(!chat_equal(old.e[j].value,e->e[0].value))*conflict=true;
    reading_result_free(&r);evidence_free(&old);return ok;
}
bool reading_exp_route(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*p,bool context_only,bool prior_blocked){
    if(!k||!body||!i||!q||!out||!p||out->n||i->hard_limited||strlen(body)>65536||strlen(q)>1024)return true;
    *p=false;bool ok=true,conflict=false,polar=false;Evidence e={0};
    if(!context_only&&prior_blocked&&er_explicit(q)&&!er_scope(q))
        ok=reading_registry_raw_status(k,body,q,&e,&polar,&conflict);
    if(ok&&!conflict&&!e.n)
        ok=reading_registry_expanded(k,body,i,q,&e,&polar,context_only,&conflict);
    if(ok&&!conflict&&!e.n&&!context_only)ok=reading_exp_query_repair(k,body,i,q,&e,&polar);
    if(ok&&!conflict&&!e.n&&!context_only)ok=reading_exp_typography(k,body,i,q,&e,&polar);
    if(ok&&!conflict&&!e.n&&!context_only)ok=reading_exp_query_lexical(k,body,i,q,&e,&polar);
    if(ok&&!conflict&&!e.n&&!context_only)ok=reading_exp_source_view(k,body,i,q,&e,&polar);
    if(ok&&!conflict&&!e.n)ok=reading_registry_exp2(k,body,i,q,&e,&polar,context_only,&conflict);
    if(ok&&!conflict&&!e.n)ok=reading_registry_exp3(k,body,i,q,&e,&polar,context_only,&conflict);
    if(ok&&!conflict&&e.n&&reading_raw_proof_valid(body,&e))ok=exr_prior(k,i,q,&e,polar,&conflict);
    else if(e.n)evidence_free(&e);
    if(ok&&!conflict&&e.n){*out=e;e=(Evidence){0};*p=polar;}
    evidence_free(&e);return ok;
}
