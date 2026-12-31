/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_work.h"
/* 要求|ID, 候補|ID|非負費用, 被覆|候補ID|要求ID。
   最大22候補/64要求。枝刈り付き全探索で費用最小、同費用なら
   選択数最小。入力順による同点の選択は全同点結果とは区別。 */
#define JC_MAX 22
typedef struct {uint64_t bits[JC_MAX],all,suffix[JC_MAX+1];long double cost[JC_MAX],best;uint32_t bestset;unsigned n,bestn,ties;bool found;} Search;
static void cover(Search*s,unsigned k,uint64_t seen,long double cost,uint32_t selected,unsigned count){
 if(seen==s->all){
  if(!s->found||cost<s->best||(cost==s->best&&count<s->bestn)){
   s->found=true;s->best=cost;s->bestset=selected;s->bestn=count;s->ties=1;
  }else if(cost==s->best&&count==s->bestn)s->ties++;
  return;
 }
 if(k==s->n||(seen|s->suffix[k])!=s->all||(s->found&&(cost>s->best||(cost==s->best&&count>=s->bestn))))return;
 if((seen|s->bits[k])!=seen)cover(s,k+1,seen|s->bits[k],cost+s->cost[k],selected|(UINT32_C(1)<<k),count+1);
 cover(s,k+1,seen,cost,selected,count);
}
bool jw_cover(const JwInput*p,ChatBuf*b,bool*complete){
 char*req[64],*id[JC_MAX];size_t nr=0;Search s={0};
 for(size_t i=0;i<p->n;i++){
  const JwRow*r=&p->row[i];
  if(jw_is(r,"要求")){
   if(nr==64||r->n!=2||!jw_id_valid(r->v[1])||jw_id(req,nr,r->v[1])!=nr)return true;
   req[nr++]=r->v[1];
  }else if(jw_is(r,"候補")){
   if(s.n==JC_MAX||r->n!=3||!jw_id_valid(r->v[1])||jw_id(id,s.n,r->v[1])!=s.n||!jw_nonneg(r->v[2],&s.cost[s.n]))return true;
   id[s.n++]=r->v[1];
  }else if(!jw_is(r,"被覆"))return true;
 }
 if(!nr||!s.n)return true;
 s.all=nr==64?UINT64_MAX:(UINT64_C(1)<<nr)-1;
 for(size_t i=0;i<p->n;i++){
  const JwRow*r=&p->row[i];if(!jw_is(r,"被覆"))continue;if(r->n!=3)return true;
  size_t a=jw_id(id,s.n,r->v[1]),z=jw_id(req,nr,r->v[2]);if(a==s.n||z==nr)return true;
  s.bits[a]|=UINT64_C(1)<<z;
 }
 for(unsigned k=s.n;k>0;k--)s.suffix[k-1]=s.suffix[k]|s.bits[k-1];
 if(s.suffix[0]!=s.all){
  bool ok=cb_add(b,"全要求を被覆する組合せは登録候補内に存在しません。\n未被覆要求：");
  for(size_t z=0;ok&&z<nr;z++)if(!(s.suffix[0]&(UINT64_C(1)<<z)))ok=cb_fmt(b," %s",req[z]);
  if(ok)ok=cb_add(b,"\n");
  *complete=ok;return ok;
 }
 cover(&s,0,0,0,0,0);if(!s.found)return true;
 bool ok=cb_fmt(b,"全要求を被覆する最小費用：%.12Lg\n選択候補数：%u\n同費用・同候補数の最適組合せ数：%u\n選択例：",s.best,s.bestn,s.ties);
 for(unsigned k=0;ok&&k<s.n;k++)if(s.bestset&(UINT32_C(1)<<k))ok=cb_fmt(b," %s",id[k]);
 for(size_t z=0;ok&&z<nr;z++){
  ok=cb_fmt(b,"\n%s：",req[z]);
  for(unsigned k=0;ok&&k<s.n;k++)if((s.bestset&(UINT32_C(1)<<k))&&(s.bits[k]&(UINT64_C(1)<<z)))ok=cb_fmt(b," %s",id[k]);
 }
 if(ok)ok=cb_add(b,"\n費用は同一尺度とし、未登録候補は比較していません。\n");
 *complete=ok;return ok;
}
