/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_quant.h"

static bool copy_words(const NrxTokens*t,size_t a,size_t z,char out[UQ_NAME],bool fold){
 if(a>=z||z>t->n)return false;
 while(a<z&&nrx_det(t->w[a].k))a++;
 if(a>=z||!gn_contiguous(t,a,z))return false;
 size_t n=(size_t)(t->w[z-1].z-t->w[a].a);
 if(!n||n>=UQ_NAME)return false;
 memcpy(out,t->w[a].a,n);out[n]=0;
 if(fold)for(size_t i=0;i<n;i++)out[i]=(char)tolower((unsigned char)out[i]);
 return true;
}
bool uq_name(const NrxTokens*t,size_t a,size_t z,char out[UQ_NAME]){
 if(!nrx_np(t,(NrxSpan){a,z})||z-a>8)return false;
 for(size_t i=a;i<z;i++){
    if(NRX_IS(t->w[i].k,"he","she","it","they","we","i","you","him","her","them","its","his","their","our","my","your","both","all","each","some","many","any")||
      isdigit((unsigned char)t->w[i].k[0])||uq_verb(t->w[i].k,NULL))return false;
 }
 return copy_words(t,a,z,out,false);
}
bool uq_item(const NrxTokens*t,size_t a,size_t z,char out[UQ_NAME]){
 if(!nrx_np(t,(NrxSpan){a,z})||z-a>6)return false;
 for(size_t i=a;i<z;i++){
    if(isdigit((unsigned char)t->w[i].k[0])||gn_simple(t->w[i].k)>=0||
      NRX_IS(t->w[i].k,"most","fewest","more","less","fewer","total","together","combined","altogether","about","approximately","at","least","each","every","some","many","any")||
      uq_verb(t->w[i].k,NULL))return false;
 }
 return copy_words(t,a,z,out,true);
}
bool uq_number(const NrxTokens*t,size_t a,size_t z,long double*v,size_t*end){
 if(a>=z)return false;
 /* Decimal punctuation is preserved by the token's raw pointers. */
 if(a+1<z&&isdigit((unsigned char)t->w[a].k[0])&&t->w[a+1].a==t->w[a].z+1&&*t->w[a].z=='.'){
    char *next=NULL;long double d=strtold(t->w[a].a,&next);
    if(next==t->w[a+1].z&&isfinite(d)&&d>=0&&d<=1e12L){*v=d;*end=a+2;return true;}
 }
 uint64_t x=0;size_t e=0;
 if(nrx_eq(t,a,"a")&&a+1<z&&nrx_eq(t,a+1,"dozen")){*v=12;*end=a+2;return true;}
 if(!gn_number(t,a,z,&x,&e))return false;
 if(e<z&&nrx_eq(t,e,"dozen")){if(x>GN_LIMIT/12)return false;x*=12;e++;}
 *v=(long double)x;*end=e;return true;
}
bool uq_risky(const NrxTokens*t){
 /* Homographs in a counted nominal slot are not report operators. The
    grammar subsequently requires a finite governing action and amount. */
 NrxTokens copy=*t;
 for(size_t i=0;i<copy.n;i++)if(NRX_IS(copy.w[i].k,"reports","claims","plans","hopes")&&
   (i+1==copy.n||nrx_eq(&copy,i+1,"and")||nrx_do(copy.w[i+1].k)||nrx_gap(&copy,i+1,","))&&i>0)
   strcpy(copy.w[i].k,"nominal");
 return nrx_risky(&copy);
}
