/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_graph.h"

/* 独立した能力の操作座標を相互排他にする。
   一般属性への論理的投影は明示操作が他に成立しない場合だけ。
   採用・確定は既存のHDSで行う。 */
typedef JgScope (*JgScopeFn)(JqSpan);
typedef bool (*JgQueryFn)(const char*,const char*,Evidence*,bool*);
static const struct{JgScopeFn scope;JgQueryFn query;} providers[]={
    {jg_space_scope,jg_space_query},{jg_rel_scope,jg_rel_query},{jg_logic_scope,jg_logic_query}
};
bool reading_ja_graph_scope(const char*q){
    if(!q||!jq_japanese(q)||strlen(q)>CHAT_QUERY_MAX||!chat_utf8(q))return false;
    JqSpan s=jg_query(q);
    for(size_t j=0;j<sizeof providers/sizeof*providers;j++)if(providers[j].scope(s)==JG_SCOPE_EXPLICIT)return true;
    return false;
}
bool reading_ja_graph_coordinates(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)k;(void)i;*polar=false;if(out->n||!jq_safe(b,q))return true;
    JqSpan s=jg_query(q);size_t n=0,which=0,project=0,pick=0;
    for(size_t j=0;j<sizeof providers/sizeof*providers;j++){
        JgScope scope=providers[j].scope(s);
        if(scope==JG_SCOPE_EXPLICIT){n++;which=j;}
        else if(scope==JG_SCOPE_PROJECTION){
            /* 特化した関係投影を一般命題の候補より優先する。 */
            if(j+1<sizeof providers/sizeof*providers||project==0){project++;pick=j;}
        }
    }
    if(n==1)return providers[which].query(b,q,out,polar);
    if(n>1||project!=1)return true;
    return providers[pick].query(b,q,out,polar);
}
