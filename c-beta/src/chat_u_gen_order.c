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

/* Explicit dimensionless decimal cohort, separate from source event units.
 * Sample and population denominators remain distinct. */
bool ug_is_reduction(UgOperation op){return op>=UG_AGG_SUM&&op<=UG_AGG_SAMPLESD;}
static bool sequence_number(long double x,char **text){
 if(!isfinite(x))return false;
 if(x==0)x=0;
 char s[128];int n=snprintf(s,sizeof s,"%.12Lg",x);
 if(n<=0||(size_t)n>=sizeof s)return false;
 *text=chat_dup(s);return *text!=NULL;
}
bool ug_reduce_sequence(UgOperation op,const UgItems *items,char **text,bool *complete){
 *text=NULL;*complete=false;
 if(!items->n||items->n>UG_MAX_ITEMS||!ug_is_reduction(op))return true;
 if((op==UG_AGG_SAMPLEVAR||op==UG_AGG_SAMPLESD)&&items->n<2)return true;
 long double a[UG_MAX_ITEMS],sum=0,mean=0,m2=0,min=0,max=0;
 for(size_t i=0;i<items->n;i++){
  if(!ug_decimal(items->v[i],&a[i]))return true;
  sum+=a[i];long double d=a[i]-mean;mean+=d/(long double)(i+1);m2+=d*(a[i]-mean);
  if(!i||a[i]<min)min=a[i];
  if(!i||a[i]>max)max=a[i];
 }
 long double x=0;
 switch(op){
 case UG_AGG_SUM:x=sum;break;
 case UG_AGG_MEAN:x=sum/(long double)items->n;break;
 case UG_AGG_MIN:x=min;break;
 case UG_AGG_MAX:x=max;break;
 case UG_AGG_RANGE:x=max-min;break;
 case UG_AGG_MEDIAN:
  for(size_t i=1;i<items->n;i++){
   long double y=a[i];size_t j=i;while(j&&a[j-1]>y){a[j]=a[j-1];j--;}a[j]=y;
  }
  x=items->n%2?a[items->n/2]:(a[items->n/2-1]/2+a[items->n/2]/2);break;
 case UG_AGG_POPVAR:case UG_AGG_SAMPLEVAR:case UG_AGG_POPSD:case UG_AGG_SAMPLESD:{
  size_t denominator=items->n-((op==UG_AGG_SAMPLEVAR||op==UG_AGG_SAMPLESD)?1u:0u);
  x=fmaxl(0,m2)/(long double)denominator;
  if(op==UG_AGG_POPSD||op==UG_AGG_SAMPLESD)x=sqrtl(x);
  break;
 }
 default:return true;
 }
 if(!isfinite(x))return true;
 *complete=sequence_number(x,text);return *complete;
}
/* Fresh output buffer: invalid input cannot partially mutate the source.
 * Frequency uses exact identity rather than numeric/folded equivalence. */
bool ug_map_sequence(UgOperation op,UgItems *items,bool *complete){
 *complete=true;
 if(op<UG_MAP_LENGTH||op>UG_MAP_FREQ)return true;
 if(!items->n||items->n>UG_MAX_ITEMS||(op==UG_MAP_DIFF&&items->n<2)){*complete=false;return true;}
 long double a[UG_MAX_ITEMS]={0};
 if(op==UG_MAP_CUMSUM||op==UG_MAP_DIFF||op==UG_MAP_ABS)
  for(size_t i=0;i<items->n;i++)if(!ug_decimal(items->v[i],&a[i])){*complete=false;return true;}
 UgItems mapped={0};long double sum=0;
 size_t first=op==UG_MAP_DIFF?1:0;
 for(size_t i=first;i<items->n;i++){
  long double x=0;
  switch(op){
  case UG_MAP_LENGTH:x=(long double)ug_scalar_count(items->v[i]);break;
  case UG_MAP_CUMSUM:sum+=a[i];x=sum;break;
  case UG_MAP_DIFF:x=a[i]-a[i-1];break;
  case UG_MAP_ABS:x=fabsl(a[i]);break;
  case UG_MAP_FREQ:
   for(size_t j=0;j<items->n;j++)if(!strcmp(items->v[i],items->v[j]))x+=1;
   break;
  default:break;
  }
  if(!isfinite(x)){ug_items_free(&mapped);*complete=false;return true;}
  if(!sequence_number(x,&mapped.v[mapped.n])){ug_items_free(&mapped);return false;}
  mapped.n++;
 }
 ug_items_free(items);*items=mapped;return true;
}
