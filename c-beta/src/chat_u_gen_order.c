/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_gen_private.h"
size_t ug_scalar_count(const char *s){
 size_t n=0;const char *p=s,*end=s+strlen(s);
 while(p<end){chat_uc_next(&p,end);n++;}return n;
}
static int compare(const char *x,const char *y,bool length){
 if(length){
  size_t a=ug_scalar_count(x),b=ug_scalar_count(y);return a<b?-1:a>b?1:0;
 }
 char *a=chat_uc_map(x,strlen(x),UC_TO_FOLD),*b=chat_uc_map(y,strlen(y),UC_TO_FOLD);
 int n=a&&b?strcmp(a,b):strcmp(x,y);free(a);free(b);return n;
}
/* Numeric order preserves original spelling and requires a finite decimal
 * on every operand. No unit, currency, hexadecimal or NaN coercion. */
bool ug_decimal(const char *s,long double *out){
 const unsigned char *p=(const unsigned char *)s;bool neg=false,seen=false;
 if(*p=='+'||*p=='-'){neg=*p=='-';p++;}
 long double x=0;size_t digits=0,places=0;
 while(*p>='0'&&*p<='9'){if(++digits>15)return false;seen=true;x=x*10+(*p++-'0');}
 if(*p=='.'){p++;while(*p>='0'&&*p<='9'){if(++digits>15)return false;seen=true;x=x*10+(*p++-'0');places++;}}
 if(!seen||*p)return false;
 long double scale=1;while(places--)scale*=10;
 *out=neg?-x/scale:x/scale;return true;
}
static bool numeric_order(const UgTransform *p,UgItems *items){
 long double v[UG_MAX_ITEMS];
 for(size_t i=0;i<items->n;i++)if(!ug_decimal(items->v[i],&v[i]))return false;
 for(size_t i=1;i<items->n;i++){
   long double key=v[i];char *s=items->v[i];size_t j=i;
   while(j&&(p->descending?v[j-1]<key:v[j-1]>key)){v[j]=v[j-1];items->v[j]=items->v[j-1];j--;}
   v[j]=key;items->v[j]=s;
 }
 return true;
}
bool ug_transform_order(const UgTransform *p,UgItems *items){
 if(p->op==UG_SORT_NUMERIC)return numeric_order(p,items);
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
