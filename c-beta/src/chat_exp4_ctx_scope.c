/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_ctx_private.h"
bool reading_exp4_ctx_referent(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp4_ctx_parallel(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp4_ctx_action(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp4_ctx_quote(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp4_ctx_sequence(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp4_ctx_confirm(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp4_ctx_scope(const Knowledge*k,const char*b,const ReadIndex*i,const char*q){
    if(!k||!b||!i||!q||!i->recent_question||i->hard_limited||strlen(q)>256)return false;
    typedef bool (*Provider)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
    const Provider f[]={reading_exp4_ctx_referent,reading_exp4_ctx_parallel,reading_exp4_ctx_action,reading_exp4_ctx_quote,reading_exp4_ctx_sequence,reading_exp4_ctx_confirm};
    ErPick pick={0};bool ok=true;
    for(size_t j=0;j<sizeof f/sizeof*f&&ok&&!pick.conflict;j++){
        Evidence e={0};bool p=false;ok=f[j](k,b,i,q,&e,&p);
        if(ok)er_offer(&pick,b,&e,p);
        evidence_free(&e);
    }
    bool resolved=ok&&!pick.conflict&&pick.pick.n;
    evidence_free(&pick.pick);return resolved;
}
