/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_work.h"
/* 状態|ID, 初期|ID, 遷移|始状態|入力|終状態, 終端|ID、
   実行|入力。到達可能、デッドエンド、非決定的定義、入力列の
   停止位置を照合。未記載遷移は存在しないものとして扱う。 */
typedef struct {size_t a,z;const char*signal;} Transition;
bool jw_state(const JwInput*p,ChatBuf*b,bool*complete){
 char*states[JW_MAX];bool terminal[JW_MAX]={0},reach[JW_MAX]={0};size_t n=0,start=JW_MAX,nt=0,step=0;
 Transition t[JW_MAX];const char*inputs[JW_MAX];bool nondet=false;
 for(size_t i=0;i<p->n;i++){
  const JwRow*r=&p->row[i];if(!jw_is(r,"状態"))continue;
  if(r->n!=2||!jw_id_valid(r->v[1])||jw_id(states,n,r->v[1])!=n)return true;
  states[n++]=r->v[1];
 }
 if(!n)return true;
 for(size_t i=0;i<p->n;i++){
  const JwRow*r=&p->row[i];if(jw_is(r,"状態"))continue;
  if(jw_is(r,"初期")||jw_is(r,"終端")){
   if(r->n!=2)return true;
   size_t k=jw_id(states,n,r->v[1]);if(k==n)return true;
   if(jw_is(r,"初期")){if(start!=JW_MAX&&start!=k)return true;start=k;}else terminal[k]=true;
  }else if(jw_is(r,"遷移")){
   if(r->n!=4||!*r->v[2])return true;
   size_t a=jw_id(states,n,r->v[1]),z=jw_id(states,n,r->v[3]);if(a==n||z==n)return true;
   for(size_t j=0;j<nt;j++)if(t[j].a==a&&!strcmp(t[j].signal,r->v[2])&&t[j].z!=z)nondet=true;
   t[nt++]=(Transition){a,z,r->v[2]};
  }else if(jw_is(r,"実行")){
   if(r->n!=2||!*r->v[1])return true;
   inputs[step++]=r->v[1];
  }else return true;
 }
 if(start==JW_MAX)return true;
 reach[start]=true;
 for(size_t i=0;i<n;i++)for(size_t j=0;j<nt;j++)if(reach[t[j].a])reach[t[j].z]=true;
 bool ok=cb_fmt(b,"初期状態：%s\n状態遷移定義：%s\n",states[start],nondet?"非決定的（同一状態・同一入力に異なる遷移先）":"記載範囲で決定的");
 for(size_t k=0;ok&&k<n;k++){
  bool outgoing=false;for(size_t j=0;j<nt;j++)if(t[j].a==k)outgoing=true;
  ok=cb_fmt(b,"%s：%s%s%s%s\n",states[k],reach[k]?"到達可能":"到達不能",terminal[k]?"／終端":"",reach[k]&&!terminal[k]&&!outgoing?"／非終端デッドエンド":"",terminal[k]&&outgoing?"／終端宣言に後続遷移あり":"");
 }
 if(step&&ok&&!nondet){
  size_t cur=start;ok=cb_add(b,"\n入力列の追跡\n");
  for(size_t i=0;ok&&i<step;i++){
   size_t z=n;
   for(size_t j=0;j<nt;j++)if(t[j].a==cur&&!strcmp(t[j].signal,inputs[i]))z=t[j].z;
   if(z==n){ok=cb_fmt(b,"停止：手順%zu、状態%sに入力「%s」の遷移定義なし。\n",i+1,states[cur],inputs[i]);break;}
   ok=cb_fmt(b,"%zu：%s → [%s] → %s\n",i+1,states[cur],inputs[i],states[z]);cur=z;
   if(ok&&i+1==step)ok=cb_fmt(b,"最終状態：%s%s\n",states[cur],terminal[cur]?"（終端）":"（非終端）");
  }
 }else if(step&&ok)ok=cb_add(b,"非決定的定義のため、入力列を単一経路として実行しません。\n");
 *complete=ok;return ok;
}
