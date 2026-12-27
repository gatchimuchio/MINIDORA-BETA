/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_repair.h"
/* 語彙辞書の意味対応から作られた質問表現を原文の作用へ再接続。
 * 肯否の真理条件を類似語で置き換えない。複数の成功解釈が異なる
 * ならば、その不一致を採否段階に持ち込まない。 */
bool reading_registry_expanded_raw(const Knowledge*,const char*,const char*,Evidence*,bool*,bool*);
bool reading_exp_query_lexical(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    (void)i;if(!k||!body||!q||!out||!p||out->n||strlen(body)>65536||strlen(q)>512||!er_explicit(q)||er_polar_question(q)||er_scope(q))return true;
    char*a[8]={0};size_t n=reading_lexical_alternatives(k,body,q,a,8);
    ErPick r={0};bool ok=true;
    for(size_t j=0;j<n&&ok&&!r.conflict;j++){
        if(!er_explicit(a[j])||er_polar_question(a[j]))continue;
        Evidence e={0};bool polar=false,conflict=false;
        ok=reading_registry_raw_status(k,body,a[j],&e,&polar,&conflict);
        if(ok&&!conflict&&!e.n)ok=reading_registry_expanded_raw(k,body,a[j],&e,&polar,&conflict);
        if(conflict)r.conflict=true;
        if(ok&&!r.conflict&&!polar)er_offer(&r,body,&e,false);
        evidence_free(&e);
    }
    for(size_t j=0;j<n;j++)free(a[j]);
    *p=false;return er_finish(&r,out,p,ok);
}
