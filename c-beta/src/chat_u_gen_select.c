/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_gen_private.h"
static bool compare_value(long double a,long double b,UgComparison op){
 switch(op){
 case UG_CMP_EQ:return a==b;
 case UG_CMP_NE:return a!=b;
 case UG_CMP_LT:return a<b;
 case UG_CMP_LE:return a<=b;
 case UG_CMP_GT:return a>b;
 case UG_CMP_GE:return a>=b;
 }
 return false;
}
bool ug_transform_select(const UgTransform *p,UgItems *items,bool *complete){
 size_t begin=0,end=items->n;*complete=true;
 if(p->op>=UG_MAP_LENGTH&&p->op<=UG_MAP_FREQ)return ug_map_sequence(p->op,items,complete);
 if(p->op==UG_ONCE||p->op==UG_REPEATED){
  bool keep[UG_MAX_ITEMS]={0};
  for(size_t i=0;i<items->n;i++){
   size_t frequency=0;bool seen=false;
   for(size_t j=0;j<items->n;j++)if(!strcmp(items->v[i],items->v[j])){frequency++;if(j<i)seen=true;}
   keep[i]=p->op==UG_ONCE?frequency==1:frequency>1&&!seen;
  }
  size_t n=0;
  for(size_t i=0;i<items->n;i++)if(keep[i])items->v[n++]=items->v[i];else free(items->v[i]);
  items->n=n;return true;
 }
 if(p->op==UG_FIRST||p->op==UG_LAST||p->op==UG_INDEX){
  if(p->n==0||p->n>items->n){*complete=false;return true;}
  if(p->op==UG_FIRST)end=p->n;
  else if(p->op==UG_LAST)begin=items->n-p->n;
  else {begin=p->n-1;end=p->n;}
  for(size_t i=0;i<begin;i++)free(items->v[i]);
  for(size_t i=end;i<items->n;i++)free(items->v[i]);
  size_t n=end-begin;
  memmove(items->v,items->v+begin,n*sizeof *items->v);items->n=n;
 }else if(p->op==UG_DROP_FIRST||p->op==UG_DROP_LAST||p->op==UG_RANGE||p->op==UG_EVERY){
  if(!p->n||p->n>items->n||(p->op==UG_RANGE&&(p->limit<p->n||p->limit>items->n))){*complete=false;return true;}
  size_t n=0;
  for(size_t i=0;i<items->n;i++){
   bool keep=p->op==UG_DROP_FIRST?i>=p->n:p->op==UG_DROP_LAST?i<items->n-p->n:
             p->op==UG_RANGE?i+1>=p->n&&i+1<=p->limit:(i+1)%p->n==0;
   if(keep)items->v[n++]=items->v[i];else free(items->v[i]);
  }
  items->n=n;
 }else if(p->op==UG_NUM_FILTER||p->op==UG_LENGTH_FILTER){
  long double limit=(long double)p->n,values[UG_MAX_ITEMS];
  if(p->op==UG_NUM_FILTER&&(!p->term||!ug_decimal(p->term,&limit))){*complete=false;return true;}
  /* Validate the entire cohort before freeing or moving any element. */
  for(size_t i=0;i<items->n;i++){
   if(p->op==UG_LENGTH_FILTER)values[i]=(long double)ug_scalar_count(items->v[i]);
   else if(!ug_decimal(items->v[i],&values[i])){*complete=false;return true;}
  }
  size_t n=0;
  for(size_t i=0;i<items->n;i++){
   if(compare_value(values[i],limit,p->comparison))items->v[n++]=items->v[i];
   else free(items->v[i]);
  }
  items->n=n;
 }else if(p->op==UG_EXCLUDE||p->op==UG_SELECT||p->op==UG_STARTS||p->op==UG_ENDS||
          p->op==UG_EXACT||p->op==UG_NOT_EXACT||p->op==UG_NOT_STARTS||p->op==UG_NOT_ENDS){
  size_t n=0;
  for(size_t i=0;i<items->n;i++){
   const char *s=items->v[i];size_t nbytes=strlen(s),tbytes=strlen(p->term);
   bool found=(p->op==UG_STARTS||p->op==UG_NOT_STARTS)?nbytes>=tbytes&&!strncmp(s,p->term,tbytes):
              (p->op==UG_ENDS||p->op==UG_NOT_ENDS)?nbytes>=tbytes&&!strcmp(s+nbytes-tbytes,p->term):
              (p->op==UG_EXACT||p->op==UG_NOT_EXACT)?!strcmp(s,p->term):strstr(s,p->term)!=NULL;
   bool exclude=p->op==UG_EXCLUDE||p->op==UG_NOT_EXACT||p->op==UG_NOT_STARTS||p->op==UG_NOT_ENDS;
   if(found==!exclude)items->v[n++]=items->v[i];
   else free(items->v[i]);
  }items->n=n;
 }
 return true;
}
