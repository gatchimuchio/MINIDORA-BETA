/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_work.h"
/* 人員|ID, 作業|ID, 適合|人員ID|作業ID。各人・作業の容量1。
   増加路による最大二部マッチング。登録された適合辺のみ探索。 */
typedef struct {bool edge[JW_MAX][JW_MAX],seen[JW_MAX];size_t match[JW_MAX],nr,nl;} Matching;
static bool augment(Matching*m,size_t a){
 for(size_t j=0;j<m->nr;j++)if(m->edge[a][j]&&!m->seen[j]){
  m->seen[j]=true;
  if(m->match[j]==m->nl||augment(m,m->match[j])){m->match[j]=a;return true;}
 }
 return false;
}
bool jw_match(const JwInput*p,ChatBuf*b,bool*complete){
 char *left[JW_MAX],*right[JW_MAX];Matching m={0};
 for(size_t i=0;i<p->n;i++){
  const JwRow*r=&p->row[i];bool l=jw_is(r,"人員")||jw_is(r,"左"),z=jw_is(r,"作業")||jw_is(r,"右");
  if(l||z){
   if(r->n!=2||!jw_id_valid(r->v[1]))return true;
   char**v=l?left:right;size_t*n=l?&m.nl:&m.nr;
   if(jw_id(v,*n,r->v[1])!=*n)return true;
   v[(*n)++]=r->v[1];
  }else if(!jw_is(r,"適合"))return true;
 }
 if(!m.nl||!m.nr)return true;
 for(size_t i=0;i<p->n;i++){
  const JwRow*r=&p->row[i];if(!jw_is(r,"適合"))continue;
  if(r->n!=3)return true;
  size_t a=jw_id(left,m.nl,r->v[1]),z=jw_id(right,m.nr,r->v[2]);if(a==m.nl||z==m.nr)return true;m.edge[a][z]=true;
 }
 for(size_t j=0;j<m.nr;j++)m.match[j]=m.nl;
 size_t count=0;
 for(size_t a=0;a<m.nl;a++){memset(m.seen,0,sizeof m.seen);if(augment(&m,a))count++;}
 bool ok=cb_fmt(b,"最大割当数：%zu\n",count);
 for(size_t j=0;ok&&j<m.nr;j++)ok=cb_fmt(b,"%s：%s\n",right[j],m.match[j]==m.nl?"未割当":left[m.match[j]]);
 if(ok)ok=cb_fmt(b,"未割当作業：%zu、未使用人員：%zu\n一対一の適合関係のみで計算した割当例です。\n",m.nr-count,m.nl-count);
 *complete=ok;return ok;
}
