/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_gen_private.h"
bool ug_transform_select(const UgTransform *p,UgItems *items,bool *complete){
 size_t begin=0,end=items->n;*complete=true;
 if(p->op==UG_FIRST||p->op==UG_LAST||p->op==UG_INDEX){
  if(p->n==0||p->n>items->n){*complete=false;return true;}
  if(p->op==UG_FIRST)end=p->n;
  else if(p->op==UG_LAST)begin=items->n-p->n;
  else {begin=p->n-1;end=p->n;}
  for(size_t i=0;i<begin;i++)free(items->v[i]);
  for(size_t i=end;i<items->n;i++)free(items->v[i]);
  size_t n=end-begin;
  memmove(items->v,items->v+begin,n*sizeof *items->v);items->n=n;
 }else if(p->op==UG_EXCLUDE||p->op==UG_SELECT){
  size_t n=0;
  for(size_t i=0;i<items->n;i++){
   bool found=strstr(items->v[i],p->term)!=NULL;
   if(found==(p->op==UG_SELECT))items->v[n++]=items->v[i];
   else free(items->v[i]);
  }items->n=n;
 }
 return true;
}
