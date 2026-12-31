/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_read_private.h"
#include "chat_ja_quant.h"

/* 日本語の完全な演算座標を、単一属性や語彙一致に落とさない。
 * 文書読解候補を既存HDSの採否へ渡す。 */
typedef bool (*JaProvider)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef bool (*JaScope)(const char*);
static const struct {JaScope scope;JaProvider get;} arithmetic[]={
    {reading_ja_quant_measure_scope,reading_ja_quant_measure},
    {reading_ja_quant_set_scope,reading_ja_quant_set},
    {reading_ja_quant_time_scope,reading_ja_quant_time},
};
bool reading_ja_numeric_scope(const char*q){
    if(!q||!jq_japanese(q))return false;
    for(size_t j=0;j<sizeof arithmetic/sizeof*arithmetic;j++)if(arithmetic[j].scope(q))return true;
    return false;
}
bool reading_ja_numeric_project(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    *p=false;
    size_t n=0,which=0;
    for(size_t j=0;j<sizeof arithmetic/sizeof*arithmetic;j++)if(arithmetic[j].scope(q)){which=j;n++;}
    /* 異なる作用への解釈が複数成立する場合、採用しない。 */
    if(n!=1)return true;
    return arithmetic[which].get(k,b,i,q,out,p);
}
