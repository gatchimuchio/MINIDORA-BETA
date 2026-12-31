/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_work.h"
/* 作業 | ID | 所要日数 | 名称（省略可）、依存 | 先行ID | 後続ID
   最早・最遅日程は資源制約を仮定しない。 */
bool jw_schedule(const JwInput*p,ChatBuf*b,bool*complete){
 char *id[JW_MAX],*name[JW_MAX];long double dur[JW_MAX],es[JW_MAX]={0},ef[JW_MAX]={0},ls[JW_MAX],lf[JW_MAX];
 bool edge[JW_MAX][JW_MAX]={{0}},done[JW_MAX]={0};size_t indeg[JW_MAX]={0},order[JW_MAX],n=0;
 for(size_t i=0;i<p->n;i++){
  const JwRow*r=&p->row[i];
  if(jw_is(r,"作業")||jw_is(r,"工程")){
   if((r->n!=3&&r->n!=4)||!jw_id_valid(r->v[1])||jw_id(id,n,r->v[1])!=n||!jw_nonneg(r->v[2],&dur[n]))return true;
   id[n]=r->v[1];name[n]=r->n==4?r->v[3]:r->v[1];n++;
  }else if(!jw_is(r,"依存")&&!jw_is(r,"先行"))return true;
 }
 if(!n)return true;
 for(size_t i=0;i<p->n;i++){
  const JwRow*r=&p->row[i];if(!jw_is(r,"依存")&&!jw_is(r,"先行"))continue;
  if(r->n!=3)return true;
  size_t a=jw_id(id,n,r->v[1]),z=jw_id(id,n,r->v[2]);
  if(a==n||z==n||a==z)return true;
  if(!edge[a][z]){edge[a][z]=true;indeg[z]++;}
 }
 long double finish=0;
 for(size_t j=0;j<n;j++){
  size_t k=0;while(k<n&&(done[k]||indeg[k]))k++;
  if(k==n){*complete=true;return cb_add(b,"依存関係に循環があります。工程の実施順序は確定できません。\n");}
  done[k]=true;order[j]=k;ef[k]=es[k]+dur[k];if(ef[k]>finish)finish=ef[k];
  for(size_t z=0;z<n;z++)if(edge[k][z]){indeg[z]--;if(ef[k]>es[z])es[z]=ef[k];}
 }
 for(size_t j=n;j>0;j--){
  size_t k=order[j-1];lf[k]=finish;
  for(size_t z=0;z<n;z++)if(edge[k][z]&&ls[z]<lf[k])lf[k]=ls[z];
  ls[k]=lf[k]-dur[k];
 }
 bool ok=cb_fmt(b,"依存条件のみを用いた最短完了：%.12Lg 日\n\nID | 作業 | 最早開始 | 最早終了 | 最遅開始 | 最遅終了 | 余裕\n---|---|---:|---:|---:|---:|---:\n",finish);
 for(size_t i=0;ok&&i<n;i++){
  size_t k=order[i];long double slack=ls[k]-es[k];if(fabsl(slack)<1e-12L*fmaxl(1,finish))slack=0;
  ok=cb_fmt(b,"%s | %s | %.12Lg | %.12Lg | %.12Lg | %.12Lg | %.12Lg%s\n",id[k],name[k],es[k],ef[k],ls[k],lf[k],slack,slack==0?"（クリティカル）":"");
 }
 if(ok)ok=cb_add(b,"\n実施順序の一例：");
 for(size_t i=0;ok&&i<n;i++)ok=cb_fmt(b,"%s%s",i?" → ":"",id[order[i]]);
 if(ok)ok=cb_add(b,"\n余裕0の工程はクリティカルです。資源・暦・実際の稼働条件は未指定です。\n");
 *complete=ok;return ok;
}
