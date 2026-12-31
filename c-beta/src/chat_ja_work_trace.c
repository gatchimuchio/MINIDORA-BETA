/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_work.h"
/* 要求|要求ID|本文, 試験|試験ID|要求ID|合格/不合格/未実施/保留|証拠
   合格証拠は試験行に必須。失敗のある要求を合格へ昇格させない。 */
typedef struct {const JwRow*r;size_t k;int state;} Test;
bool jw_trace(const JwInput*p,ChatBuf*b,bool*complete){
 char*id[JW_MAX],*desc[JW_MAX],*tid[JW_MAX];Test ts[JW_MAX];size_t n=0,m=0;
 for(size_t i=0;i<p->n;i++){
  const JwRow*r=&p->row[i];if(!jw_is(r,"要求")){if(!jw_is(r,"試験")&&!jw_is(r,"実績"))return true;continue;}
  if(r->n!=3||!jw_id_valid(r->v[1])||!*r->v[2]||jw_id(id,n,r->v[1])!=n)return true;
  id[n]=r->v[1];desc[n++]=r->v[2];
 }
 if(!n)return true;
 for(size_t i=0;i<p->n;i++){
  const JwRow*r=&p->row[i];if(jw_is(r,"要求"))continue;
  if(r->n!=5||!jw_id_valid(r->v[1])||jw_id(tid,m,r->v[1])!=m)return true;
  size_t k=jw_id(id,n,r->v[2]);if(k==n)return true;
  int st=!strcmp(r->v[3],"合格")?1:!strcmp(r->v[3],"不合格")?2:!strcmp(r->v[3],"未実施")?3:!strcmp(r->v[3],"保留")?4:0;
  if(!st||((st==1||st==2)&&(!*r->v[4]||!strcmp(r->v[4],"-")||!strcmp(r->v[4],"なし"))))return true;
  tid[m]=r->v[1];ts[m++]=(Test){r,k,st};
 }
 size_t count[5]={0};
 bool ok=cb_add(b,"要求適合追跡（入力に記載された試験状態）\n\n");
 for(size_t k=0;ok&&k<n;k++){
  size_t c[5]={0};
  for(size_t j=0;j<m;j++)if(ts[j].k==k)c[ts[j].state]++;
  int st=c[2]?2:c[4]?4:c[3]||!c[1]?3:1;
  count[st]++;
  ok=cb_fmt(b,"%s：%s\n  状態：%s\n",id[k],desc[k],st==1?"記載試験は合格":st==2?"不適合":st==3?"未確認・未実施":"保留");
  for(size_t j=0;ok&&j<m;j++)if(ts[j].k==k){
   const JwRow*r=ts[j].r;
   ok=cb_fmt(b,"  - %s：%s／証拠：%s\n",r->v[1],r->v[3],*r->v[4]?r->v[4]:"未記載");
  }
 }
 if(ok)ok=cb_fmt(b,"\n要求数=%zu、記載試験合格=%zu、不適合=%zu、未確認=%zu、保留=%zu\n%s\n",n,count[1],count[2],count[3],count[4],count[1]==n?"全ての要求に記載上の合格試験があります。要求網羅性・証拠の真正性は別途確認が必要です。":"全要求の合格は成立していません。");
 *complete=ok;return ok;
}
