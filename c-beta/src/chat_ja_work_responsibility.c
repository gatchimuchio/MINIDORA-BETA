/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_work.h"
/* 作業|ID|名称, 人員|ID|名称, 分担|作業ID|人員ID|実行/承認/相談/報告
   監査条件：実行者最低1人、承認者ちょうど1人。役割兼任は入力のまま。 */
bool jw_responsibility(const JwInput*p,ChatBuf*b,bool*complete){
 char *task[JW_MAX],*tn[JW_MAX],*person[JW_MAX],*pn[JW_MAX];unsigned roles[JW_MAX][JW_MAX]={{0}};
 size_t nt=0,np=0;
 for(size_t i=0;i<p->n;i++){
  const JwRow*r=&p->row[i];bool t=jw_is(r,"作業"),h=jw_is(r,"人員")||jw_is(r,"担当者");
  if(t||h){
   if((r->n!=2&&r->n!=3)||!jw_id_valid(r->v[1]))return true;
   if(t){if(jw_id(task,nt,r->v[1])!=nt)return true;task[nt]=r->v[1];tn[nt++]=r->n==3?r->v[2]:r->v[1];}
   else{if(jw_id(person,np,r->v[1])!=np)return true;person[np]=r->v[1];pn[np++]=r->n==3?r->v[2]:r->v[1];}
  }else if(!jw_is(r,"分担"))return true;
 }
 if(!nt||!np)return true;
 static const char*const role[]={"実行","承認","相談","報告"};
 for(size_t i=0;i<p->n;i++){
  const JwRow*r=&p->row[i];if(!jw_is(r,"分担"))continue;
  if(r->n!=4)return true;
  size_t a=jw_id(task,nt,r->v[1]),h=jw_id(person,np,r->v[2]);if(a==nt||h==np)return true;
  size_t k=0;while(k<4&&strcmp(r->v[3],role[k]))k++;
  if(k==4)return true;
  roles[a][h]|=1u<<k;
 }
 bool ok=cb_add(b,"責任分担表（実行者1人以上・承認者1人を監査条件とする）\n");
 size_t missing=0,competing=0;
 for(size_t a=0;ok&&a<nt;a++){
  ok=cb_fmt(b,"\n%s（%s）\n",task[a],tn[a]);size_t c[4]={0};
  for(size_t k=0;ok&&k<4;k++){
   ok=cb_fmt(b,"  %s：",role[k]);
   for(size_t h=0;ok&&h<np;h++)if(roles[a][h]&(1u<<k)){ok=cb_fmt(b,"%s%s（%s）",c[k]?"、":"",person[h],pn[h]);c[k]++;}
   if(ok)ok=cb_add(b,c[k]?"\n":"未指定\n");
  }
  if(!c[0]||!c[1]){missing++;if(ok)ok=cb_add(b,"  ［責任の欠落］\n");}
  if(c[1]>1){competing++;if(ok)ok=cb_add(b,"  ［承認責任の多重指定］\n");}
 }
 if(ok)ok=cb_fmt(b,"\n作業=%zu、必要責任欠落=%zu、承認責任の多重指定=%zu\n",nt,missing,competing);
 *complete=ok;return ok;
}
