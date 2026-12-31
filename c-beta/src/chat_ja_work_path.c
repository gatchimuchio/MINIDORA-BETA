/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_work.h"
/* 始点|ID, 終点|ID, 経路|出発|到着|非負重み, 双方向|A|B|重み */
bool jw_path(const JwInput*p,ChatBuf*b,bool*complete){
 char *id[JW_MAX*2];size_t n=0,start=SIZE_MAX,end=SIZE_MAX;
 typedef struct{size_t a,z;long double w;} Edge;
 Edge edges[JW_MAX*2];size_t m=0;long double distance[JW_MAX*2];size_t prev[JW_MAX*2],q[JW_MAX*2];bool visited[JW_MAX*2]={0};
 for(size_t i=0;i<p->n;i++){
  const JwRow*r=&p->row[i];
  if(jw_is(r,"始点")||jw_is(r,"終点")){
   if(r->n!=2||!jw_id_valid(r->v[1]))return true;
   size_t k=jw_id(id,n,r->v[1]);if(k==n)id[n++]=r->v[1];
   size_t*t=jw_is(r,"始点")?&start:&end;if(*t!=SIZE_MAX&&*t!=k)return true;*t=k;
  }else if(jw_is(r,"経路")||jw_is(r,"双方向")){
   long double w;if(r->n!=4||!jw_id_valid(r->v[1])||!jw_id_valid(r->v[2])||!jw_nonneg(r->v[3],&w))return true;
   size_t a=jw_id(id,n,r->v[1]);if(a==n)id[n++]=r->v[1];
   size_t z=jw_id(id,n,r->v[2]);if(z==n)id[n++]=r->v[2];
   edges[m++]=(Edge){a,z,w};if(jw_is(r,"双方向"))edges[m++]=(Edge){z,a,w};
  }else return true;
 }
 if(start==SIZE_MAX||end==SIZE_MAX)return true;
 for(size_t k=0;k<n;k++){distance[k]=INFINITY;prev[k]=SIZE_MAX;}
 distance[start]=0;
 for(size_t k=0;k<n;k++){
  size_t a=n;
  for(size_t j=0;j<n;j++)if(!visited[j]&&(a==n||distance[j]<distance[a]))a=j;
  if(a==n||!isfinite(distance[a]))break;
  visited[a]=true;if(a==end)break;
  for(size_t j=0;j<m;j++)if(edges[j].a==a&&!visited[edges[j].z]&&distance[a]+edges[j].w<distance[edges[j].z]){
   distance[edges[j].z]=distance[a]+edges[j].w;prev[edges[j].z]=a;
  }
 }
 if(!isfinite(distance[end])){*complete=true;return cb_add(b,"登録経路の範囲に到達可能な経路はありません。\n");}
 size_t len=0,k=end;while(k!=start&&len<n&&k!=SIZE_MAX){q[len++]=k;k=prev[k];}
 if(k!=start)return false;
 q[len++]=start;bool ok=cb_fmt(b,"経路重みの最小値：%.12Lg\n最短経路の一例：",distance[end]);
 for(size_t i=len;ok&&i>0;i--)ok=cb_fmt(b,"%s%s",i==len?"":" → ",id[q[i-1]]);
 if(ok)ok=cb_add(b,"\n重みは非負の同一尺度。対向経路は明示された場合のみ使用しました。\n");
 *complete=ok;return ok;
}
