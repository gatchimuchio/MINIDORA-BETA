/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_work.h"
/* 仮説|ID|事前確率|観測の尤度、観測|ラベル（省略可）。
   事前は排他かつ全体と明示した分布に限り、合計1を検証。
   確率は0～1の無次元。ゼロ確率で条件付けしない。 */
bool jw_probability(const JwInput*p,ChatBuf*b,bool*complete){
 char*id[JW_MAX];long double prior[JW_MAX],likelihood[JW_MAX],sum=0,denom=0;size_t n=0;const char*obs="指定観測";bool observed=false,partition=false;
 for(size_t i=0;i<p->n;i++){
  const JwRow*r=&p->row[i];
  if(jw_is(r,"仮説")){
   if(r->n!=4||!jw_id_valid(r->v[1])||jw_id(id,n,r->v[1])!=n||!jw_nonneg(r->v[2],&prior[n])||prior[n]>1||!jw_nonneg(r->v[3],&likelihood[n])||likelihood[n]>1)return true;
   id[n]=r->v[1];sum+=prior[n];denom+=prior[n]*likelihood[n];n++;
  }else if(jw_is(r,"観測")){
   if(r->n!=2||!*r->v[1]||observed)return true;
   obs=r->v[1];observed=true;
  }else if(jw_is(r,"仮定")){
   if(r->n!=2||strcmp(r->v[1],"排他的かつ網羅的")||partition)return true;
   partition=true;
  }else return true;
 }
 if(!n||!partition||fabsl(sum-1)>1e-12L||denom<=0)return true;
 bool ok=cb_fmt(b,"観測「%s」の全確率：%.12Lg\n事後確率（ベイズ則）：\n",obs,denom);
 for(size_t i=0;ok&&i<n;i++)ok=cb_fmt(b,"%s：%.12Lg\n",id[i],prior[i]*likelihood[i]/denom);
 if(ok)ok=cb_add(b,"入力された仮説が排他的かつ網羅的であるという条件に限った計算です。\n");
 *complete=ok;return ok;
}
