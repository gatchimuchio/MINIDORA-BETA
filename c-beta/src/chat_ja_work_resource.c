/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_work.h"
/* 資源|ID|単位|初期量、供給/消費|ID|数量|単位|記録
   入力順の残量推移を計算し、途中不足も最終残量から区別する。 */
bool jw_resource(const JwInput*p,ChatBuf*b,bool*complete){
 char*id[JW_MAX],*unit[JW_MAX];long double balance[JW_MAX],initial[JW_MAX],in[JW_MAX]={0},out[JW_MAX]={0},lowest[JW_MAX];
 size_t n=0;
 for(size_t i=0;i<p->n;i++){
  const JwRow*r=&p->row[i];
  if(jw_is(r,"資源")||jw_is(r,"在庫")){
   if(r->n!=4||!jw_id_valid(r->v[1])||!*r->v[2]||jw_id(id,n,r->v[1])!=n||!jw_nonneg(r->v[3],&initial[n]))return true;
   balance[n]=lowest[n]=initial[n];id[n]=r->v[1];unit[n++]=r->v[2];
  }else if(!jw_is(r,"供給")&&!jw_is(r,"消費")&&!jw_is(r,"入庫")&&!jw_is(r,"出庫"))return true;
 }
 if(!n)return true;
 bool ok=cb_add(b,"入力された順序に基づく資源残量\n");
 for(size_t i=0;ok&&i<p->n;i++){
  const JwRow*r=&p->row[i];if(jw_is(r,"資源")||jw_is(r,"在庫"))continue;
  long double x;bool add=jw_is(r,"供給")||jw_is(r,"入庫");if((r->n!=4&&r->n!=5)||!jw_nonneg(r->v[2],&x))return true;
  size_t k=jw_id(id,n,r->v[1]);if(k==n||strcmp(unit[k],r->v[3]))return true;
  if(add){in[k]+=x;balance[k]+=x;}else{out[k]+=x;balance[k]-=x;}
  if(balance[k]<lowest[k])lowest[k]=balance[k];
  ok=cb_fmt(b,"行%zu：%s %s%.12Lg %s → 残量%.12Lg %s%s%s%s\n",r->line,id[k],add?"+":"-",x,unit[k],balance[k],unit[k],balance[k]<0?"［不足］":"",r->n==5?"／":"",r->n==5?r->v[4]:"");
 }
 if(ok)ok=cb_add(b,"\n資源ごとの集計\n");
 for(size_t k=0;ok&&k<n;k++)ok=cb_fmt(b,"%s：初期%.12Lg、供給%.12Lg、消費%.12Lg、終了残量%.12Lg、最大不足%.12Lg %s\n",id[k],initial[k],in[k],out[k],balance[k],lowest[k]<0?-lowest[k]:0,unit[k]);
 if(ok)ok=cb_add(b,"負の残量は必要量の不足を表します。代替資源・単位換算・将来供給は仮定していません。\n");
 *complete=ok;return ok;
}
