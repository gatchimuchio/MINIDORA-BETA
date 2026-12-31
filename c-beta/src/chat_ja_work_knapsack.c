/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_work.h"
/* 容量|整数, 候補|ID|整数使用量|非負価値。0/1、有界容量10000。
   各段の選択を保存し、価値最大・使用量最小の解を復元する。 */
#define JK_CAP 10000
bool jw_knapsack(const JwInput*p,ChatBuf*b,bool*complete){
 char*id[JW_MAX];size_t n=0,cap=SIZE_MAX,weight[JW_MAX];long double value[JW_MAX];
 for(size_t i=0;i<p->n;i++){
  const JwRow*r=&p->row[i];long double w;
  if(jw_is(r,"容量")){
   if(r->n!=2||!jw_nonneg(r->v[1],&w)||w>JK_CAP||floorl(w)!=w||(cap!=SIZE_MAX&&cap!=(size_t)w))return true;
   cap=(size_t)w;
  }else if(jw_is(r,"候補")){
   if(r->n!=4||!jw_id_valid(r->v[1])||jw_id(id,n,r->v[1])!=n||!jw_nonneg(r->v[2],&w)||w>JK_CAP||floorl(w)!=w||!jw_nonneg(r->v[3],&value[n]))return true;
   id[n]=r->v[1];weight[n++]=(size_t)w;
  }else return true;
 }
 if(cap==SIZE_MAX||!n)return true;
 size_t width=cap+1;unsigned char*selected=calloc(n*width,1);long double *dp=malloc(width*sizeof *dp),*next=malloc(width*sizeof *next);
 if(!selected||!dp||!next){free(selected);free(dp);free(next);return false;}
 dp[0]=0;for(size_t i=1;i<=cap;i++)dp[i]=-INFINITY;
 for(size_t k=0;k<n;k++){
  for(size_t j=0;j<=cap;j++){
   next[j]=dp[j];
   if(j>=weight[k]&&isfinite(dp[j-weight[k]])&&dp[j-weight[k]]+value[k]>dp[j]){
    next[j]=dp[j-weight[k]]+value[k];selected[k*width+j]=1;
   }
  }
  long double*tmp=dp;dp=next;next=tmp;
 }
 size_t best=0;for(size_t j=1;j<=cap;j++)if(dp[j]>dp[best])best=j;
 bool chosen[JW_MAX]={0};size_t z=best;
 for(size_t k=n;k>0;k--)if(selected[(k-1)*width+z]){chosen[k-1]=true;z-=weight[k-1];}
 bool ok=z==0&&cb_fmt(b,"最大価値：%.12Lg\n使用容量：%zu / %zu\n選択例：",dp[best],best,cap);
 for(size_t k=0;ok&&k<n;k++)if(chosen[k])ok=cb_fmt(b," %s",id[k]);
 if(ok)ok=cb_add(b,"\n各候補は一度だけ使う。価値が同じ場合は使用容量の小さい解を選択しました。\n");
 free(selected);free(dp);free(next);*complete=ok;return ok;
}
