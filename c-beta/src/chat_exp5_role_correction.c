/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_wh_private.h"
#include "chat_exp_repair.h"
bool reading_exp5_wh_reduced(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
/* A direct answer can be the explicitly named patient instead of the
 * actor of a postnominal reduced clause. Only replace a candidate if
 * every prior answer is exactly the other role already named in the
 * interrogative and the independent reduced-clause grammar proves the
 * requested role from the unchanged source. */
bool reading_exp5_role_correction(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,const Evidence*old,Evidence*out){
    if(!k||!b||!i||!q||!old||!old->n||!out||out->n||i->hard_limited||!er_explicit(q)||!er_prefix(er_skip(q),"who "))return true;
    ExQuery plans[EX_MAX_QUERY];size_t n=ex_queries(k,q,plans,EX_MAX_QUERY);bool wrong=false;
    for(size_t j=0;j<n;j++){
        const ExQuery*r=plans+j;
        if(r->gap!=EX_AGENT||r->passive||!ex_span(r->object))continue;
        NrxSpan named=nrx_strip(&r->t,r->object);bool all=true;
        for(size_t h=0;h<old->n;h++){
            const char*v=old->e[h].value;NrxTokens t=nrx_tokenize(v,v+strlen(v));NrxSpan z=nrx_strip(&t,(NrxSpan){0,t.n});
            if(!nrx_same(&t,z,&r->t,named)){all=false;break;}
        }
        if(all)wrong=true;
    }
    if(!wrong)return true;
    Evidence e={0};bool polar=false;
    if(!reading_exp5_wh_reduced(k,b,i,q,&e,&polar)){evidence_free(&e);return false;}
    if(e.n==1&&!polar&&reading_raw_proof_valid(b,&e)&&!chat_equal(er_surface(e.e[0].value),er_surface(old->e[0].value))){*out=e;e=(Evidence){0};}
    evidence_free(&e);return true;
}
