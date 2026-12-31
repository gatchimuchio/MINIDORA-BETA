/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_work.h"
/* 基準|ID|重み|最大/最小|下限|上限
   案|ID|説明、評価|案ID|基準ID|数値
   各基準を明示範囲で正規化。重みは正の合計で正規化。
   明示値が不足・競合する場合は順位を作らない。 */
bool jw_compare(const JwInput*p,ChatBuf*b,bool*complete){
 char *criteria[JW_COLS],*id[JW_MAX],*name[JW_MAX];long double weights[JW_COLS],lo[JW_COLS],hi[JW_COLS],v[JW_MAX][JW_COLS]={{0}},score[JW_MAX]={0};
 bool maximize[JW_COLS],present[JW_MAX][JW_COLS]={{0}},seen[JW_MAX]={0};size_t nc=0,n=0;long double total=0;
 for(size_t i=0;i<p->n;i++){
  const JwRow*r=&p->row[i];
  if(jw_is(r,"基準")){
   if(nc==JW_COLS||r->n!=6||!jw_id_valid(r->v[1])||jw_id(criteria,nc,r->v[1])!=nc||!jw_nonneg(r->v[2],&weights[nc])||!jw_number(r->v[4],&lo[nc])||!jw_number(r->v[5],&hi[nc])||hi[nc]<=lo[nc])return true;
   if(strcmp(r->v[3],"最大")&&strcmp(r->v[3],"最小"))return true;
   maximize[nc]=!strcmp(r->v[3],"最大");total+=weights[nc];criteria[nc++]=r->v[1];
  }else if(jw_is(r,"案")||jw_is(r,"選択肢")){
   if((r->n!=2&&r->n!=3)||!jw_id_valid(r->v[1])||jw_id(id,n,r->v[1])!=n)return true;
   id[n]=r->v[1];name[n++]=r->n==3?r->v[2]:r->v[1];
  }else if(!jw_is(r,"評価"))return true;
 }
 if(!nc||!n||total<=0)return true;
 for(size_t i=0;i<p->n;i++){
  const JwRow*r=&p->row[i];if(!jw_is(r,"評価"))continue;
  if(r->n!=4)return true;
  size_t a=jw_id(id,n,r->v[1]),c=jw_id(criteria,nc,r->v[2]);long double x;
  if(a==n||c==nc||!jw_number(r->v[3],&x)||x<lo[c]||x>hi[c])return true;
  if(present[a][c]&&x!=v[a][c])return true;
  present[a][c]=true;v[a][c]=x;
 }
 for(size_t a=0;a<n;a++)for(size_t c=0;c<nc;c++){
  if(!present[a][c])return true;
  long double f=(v[a][c]-lo[c])/(hi[c]-lo[c]);if(!maximize[c])f=1-f;
  score[a]+=f*weights[c]/total*100;
 }
 bool ok=cb_add(b,"明示された評価基準と重みによる比較（0〜100点）\n");
 size_t rank=1;long double previous=-1;
 for(size_t i=0;ok&&i<n;i++){
  size_t best=n;for(size_t j=0;j<n;j++)if(!seen[j]&&(best==n||score[j]>score[best]))best=j;
  seen[best]=true;if(i&&fabsl(score[best]-previous)>1e-10L)rank=i+1;previous=score[best];
  ok=cb_fmt(b,"%zu位：%s（%s） %.9Lg点\n",rank,id[best],name[best],score[best]);
  for(size_t c=0;ok&&c<nc;c++)ok=cb_fmt(b,"  %s=%.12Lg（%s、重み%.9Lg%%、範囲%.12Lg〜%.12Lg）\n",criteria[c],v[best][c],maximize[c]?"大きいほど高評価":"小さいほど高評価",weights[c]/total*100,lo[c],hi[c]);
 }
 if(ok)ok=cb_add(b,"評価尺度・重みは入力条件であり、条件外の優劣を意味しません。\n");
 *complete=ok;return ok;
}
