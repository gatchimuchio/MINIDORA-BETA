/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_work.h"
/* 主張/根拠|ID|原文, 支持/反証/前提|根拠又は主張ID|主張ID。
   関係は原文の明示ラベルに基づく。真偽や支持強度は捏造しない。 */
bool jw_argument(const JwInput*p,ChatBuf*b,bool*complete){
 char *id[JW_MAX],*desc[JW_MAX];bool claim[JW_MAX]={0};unsigned char edge[JW_MAX][JW_MAX]={{0}},reach[JW_MAX][JW_MAX]={{0}};size_t n=0;
 for(size_t k=0;k<p->n;k++){
  const JwRow*r=&p->row[k];
  if(jw_is(r,"主張")||jw_is(r,"根拠")){
   if(r->n!=3||!jw_id_valid(r->v[1])||!*r->v[2]||jw_id(id,n,r->v[1])!=n)return true;
   claim[n]=jw_is(r,"主張");id[n]=r->v[1];desc[n++]=r->v[2];
  }else if(!jw_is(r,"支持")&&!jw_is(r,"反証")&&!jw_is(r,"前提"))return true;
 }
 if(!n)return true;
 for(size_t k=0;k<p->n;k++){
  const JwRow*r=&p->row[k];if(jw_is(r,"主張")||jw_is(r,"根拠"))continue;
  if(r->n!=3)return true;
  size_t a=jw_id(id,n,r->v[1]),z=jw_id(id,n,r->v[2]);if(a==n||z==n||!claim[z])return true;
  unsigned flag=jw_is(r,"支持")?1u:jw_is(r,"反証")?2u:4u;
  edge[a][z]|=flag;reach[a][z]=1;
 }
 for(size_t k=0;k<n;k++)for(size_t i=0;i<n;i++)if(reach[i][k])for(size_t j=0;j<n;j++)reach[i][j]|=reach[k][j];
 bool ok=cb_add(b,"明示された論証関係（真偽の独立検証ではない）\n");
 size_t claims=0,none=0,conflict=0,cycle=0;
 for(size_t z=0;ok&&z<n;z++)if(claim[z]){
  claims++;size_t s=0,r=0,pre=0;
  ok=cb_fmt(b,"\n主張 %s：%s\n",id[z],desc[z]);
  for(size_t a=0;ok&&a<n;a++){
   unsigned e=edge[a][z];if(!e)continue;
   if(e&1){s++;ok=cb_fmt(b,"  支持：%s（%s）\n",id[a],desc[a]);}
   if(ok&&(e&2)){r++;ok=cb_fmt(b,"  反証：%s（%s）\n",id[a],desc[a]);}
   if(ok&&(e&4)){pre++;ok=cb_fmt(b,"  前提：%s（%s）\n",id[a],desc[a]);}
  }
  if(!s){none++;if(ok)ok=cb_add(b,"  明示支持根拠なし。\n");}
  if(s&&r){conflict++;if(ok)ok=cb_add(b,"  支持と反証が併存。解消せず保全。\n");}
  if(reach[z][z]){cycle++;if(ok)ok=cb_add(b,"  循環関係あり。独立した正当化は未確定。\n");}
  if(ok)ok=cb_fmt(b,"  明示関係数：支持%zu、反証%zu、前提%zu\n",s,r,pre);
 }
 if(!claims)return true;
 if(ok)ok=cb_fmt(b,"\n主張=%zu、支持未記載=%zu、支持・反証併存=%zu、循環関係に含まれる主張=%zu\n",claims,none,conflict,cycle);
 *complete=ok;return ok;
}
