/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_gen_private.h"
static size_t scalars(const char *s){
 size_t n=0;const char *p=s,*end=s+strlen(s);
 while(p<end){chat_uc_next(&p,end);n++;}return n;
}
static int compare(const char *x,const char *y,bool length){
 if(length){
  size_t a=scalars(x),b=scalars(y);return a<b?-1:a>b?1:0;
 }
 char *a=chat_uc_map(x,strlen(x),UC_TO_FOLD),*b=chat_uc_map(y,strlen(y),UC_TO_FOLD);
 int n=a&&b?strcmp(a,b):strcmp(x,y);free(a);free(b);return n;
}
bool ug_transform_order(const UgTransform *p,UgItems *items){
 if(p->op==UG_REVERSE){
  for(size_t i=0;i<items->n/2;i++){char *tmp=items->v[i];items->v[i]=items->v[items->n-i-1];items->v[items->n-i-1]=tmp;}
 }else if(p->op==UG_SORT||p->op==UG_SORT_LENGTH){
  /* Stable lexical order, comparing case-folded Unicode scalar sequences.
   * Length is Unicode scalar count, not byte count or locale collation. */
  for(size_t i=1;i<items->n;i++){
   char *key=items->v[i];size_t j=i;
   while(j){int c=compare(items->v[j-1],key,p->op==UG_SORT_LENGTH);if((!p->descending&&c<=0)||(p->descending&&c>=0))break;
    items->v[j]=items->v[j-1];j--;
   }items->v[j]=key;
  }
 }else if(p->op==UG_UNIQUE){
  size_t n=0;
  for(size_t i=0;i<items->n;i++){
   bool seen=false;for(size_t j=0;j<n;j++)if(!strcmp(items->v[j],items->v[i])){seen=true;break;}
   if(seen)free(items->v[i]);else items->v[n++]=items->v[i];
  }items->n=n;
 }else if(p->op==UG_ROTATE){
  if(!items->n)return false;
  size_t shift=p->n%items->n;char *tmp[UG_MAX_ITEMS]={0};
  for(size_t i=0;i<items->n;i++)tmp[i]=items->v[(i+shift)%items->n];
  memcpy(items->v,tmp,items->n*sizeof *tmp);
 }
 return true;
}
