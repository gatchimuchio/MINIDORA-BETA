/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_work.h"
/* 始点|ID, 終点|ID, 流路|始端|終端|整数容量。
   Edmonds–Karp法。整数容量と上限を明示し、丸めに起因する
   幽霊残余を作らない。最大流と到達集合の最小切断を照合。 */
#define JN_MAX 96
static size_t node(char**id,size_t*n,char*s){
 if(!jw_id_valid(s))return JN_MAX;
 size_t a=jw_id(id,*n,s);
 if(a==*n){if(*n==JN_MAX)return JN_MAX;id[(*n)++]=s;}
 return a;
}
bool jw_network(const JwInput*p,ChatBuf*b,bool*complete){
 char*id[JN_MAX];int64_t cap[JN_MAX][JN_MAX]={{0}},res[JN_MAX][JN_MAX]={{0}};size_t n=0,src=JN_MAX,sink=JN_MAX;
 for(size_t i=0;i<p->n;i++){
  const JwRow*r=&p->row[i];
  if(jw_is(r,"始点")||jw_is(r,"終点")){
   if(r->n!=2)return true;
   size_t k=node(id,&n,r->v[1]);if(k==JN_MAX)return true;
   size_t*a=jw_is(r,"始点")?&src:&sink;if(*a!=JN_MAX&&*a!=k)return true;*a=k;
  }else if(jw_is(r,"流路")||jw_is(r,"辺")){
   if(r->n!=4)return true;
   size_t a=node(id,&n,r->v[1]),z=node(id,&n,r->v[2]);long double x;
   if(a==JN_MAX||z==JN_MAX||a==z||!jw_nonneg(r->v[3],&x)||x>1e12L||floorl(x)!=x)return true;
   cap[a][z]+=(int64_t)x;res[a][z]+=(int64_t)x;
  }else return true;
 }
 if(src==JN_MAX||sink==JN_MAX||src==sink)return true;
 int64_t result=0;size_t prev[JN_MAX],q[JN_MAX];
 for(;;){
  for(size_t k=0;k<n;k++)prev[k]=n;
  size_t a=0,z=0;q[z++]=src;prev[src]=src;
  while(a<z&&prev[sink]==n){
   size_t v=q[a++];
   for(size_t k=0;k<n;k++)if(prev[k]==n&&res[v][k]>0){prev[k]=v;q[z++]=k;}
  }
  if(prev[sink]==n)break;
  int64_t add=INT64_MAX;
  for(size_t k=sink;k!=src;k=prev[k])if(res[prev[k]][k]<add)add=res[prev[k]][k];
  for(size_t k=sink;k!=src;k=prev[k]){res[prev[k]][k]-=add;res[k][prev[k]]+=add;}
  result+=add;
 }
 int64_t cut=0;bool ok=cb_fmt(b,"最大流量：%lld（入力容量と同じ単位）\n最小切断の流路：\n",(long long)result);
 for(size_t i=0;ok&&i<n;i++)if(prev[i]!=n)for(size_t j=0;ok&&j<n;j++)if(prev[j]==n&&cap[i][j]){
  cut+=cap[i][j];ok=cb_fmt(b,"  %s → %s：%lld\n",id[i],id[j],(long long)cap[i][j]);
 }
 if(cut!=result)return false;
 if(ok)ok=cb_fmt(b,"最小切断容量：%lld\n最大流量と最小切断容量の一致を確認。流路は有向、並列容量は加算しました。\n",(long long)cut);
 *complete=ok;return ok;
}
