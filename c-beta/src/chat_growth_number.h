/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_GROWTH_NUMBER_H
#define MD_CHAT_GROWTH_NUMBER_H
#include "chat_exp4_wh_private.h"

/* Bounded exact integer coordinates. Fractions are kept rational rather than
 * making the binary floating representation a fact. */
#define GN_LIMIT UINT64_C(1000000000000)
static inline bool gn_space(const char*a,const char*z){
    if(a>=z)return false;
    for(;a<z;a++)if(!isspace((unsigned char)*a))return false;
    return true;
}
static inline bool gn_contiguous(const NrxTokens*t,size_t a,size_t z){
    if(a>=z||z>t->n)return false;
    for(size_t j=a+1;j<z;j++)if(!gn_space(t->w[j-1].z,t->w[j].a))return false;
    return true;
}
static inline int gn_simple(const char*s){
    static const char*const small[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen"};
    static const char*const tens[]={"twenty","thirty","forty","fifty","sixty","seventy","eighty","ninety"};
    for(int j=0;j<20;j++)if(ex_eq(s,small[j]))return j;
    for(int j=0;j<8;j++){
        if(ex_eq(s,tens[j]))return (j+2)*10;
        size_t len=strlen(tens[j]);
        if(!strncmp(s,tens[j],len)&&s[len]=='-')
            for(int x=1;x<10;x++)if(ex_eq(s+len+1,small[x]))return (j+2)*10+x;
    }
    return -1;
}
static inline bool gn_digits(const char*s,uint64_t*v){
    if(!*s)return false;
    for(;*s;s++){
        if(!isdigit((unsigned char)*s)||*v>(GN_LIMIT-(uint64_t)(*s-'0'))/10)return false;
        *v=*v*10+(uint64_t)(*s-'0');
    }
    return true;
}
static inline bool gn_number(const NrxTokens*t,size_t a,size_t z,uint64_t*v,size_t*end){
    *v=0;if(a>=z)return false;
    if(nrx_eq(t,a,"exactly")&&++a>=z)return false;
    size_t j=a;
    if(isdigit((unsigned char)t->w[j].k[0])){
        if(!gn_digits(t->w[j].k,v))return false;
        size_t initial=strlen(t->w[j].k);
        j++;
        while(j<z&&t->w[j].a-t->w[j-1].z==1&&*t->w[j-1].z==','){
            if(initial>3||strlen(t->w[j].k)!=3||!gn_digits(t->w[j].k,v))return false;
            j++;
        }
        *end=j;return true;
    }
    uint64_t total=0,group=0,last_scale=GN_LIMIT;
    bool seen=false,hundred=false,after_scale=false;
    while(j<z){
        int n=gn_simple(t->w[j].k);
        if(n>=0){
            if((seen&&n==0)||(!seen&&n==0&&(j+1<z&&gn_simple(t->w[j+1].k)>=0)))return false;
            if(group%100&&!(group%100>=20&&group%10==0&&n>0&&n<10))return false;
            group+=(uint64_t)n;seen=true;after_scale=false;j++;
        }else if(nrx_eq(t,j,"hundred")&&!hundred&&group>0&&group<10){
            group*=100;hundred=true;after_scale=false;j++;
        }else if(NRX_IS(t->w[j].k,"thousand","million","billion")){
            uint64_t scale=nrx_eq(t,j,"thousand")?1000u:nrx_eq(t,j,"million")?1000000u:1000000000u;
            if(!group||scale>=last_scale||group>GN_LIMIT/scale||total>GN_LIMIT-group*scale)return false;
            total+=group*scale;group=0;last_scale=scale;hundred=false;after_scale=true;j++;
        }else if(nrx_eq(t,j,"and")&&(after_scale||(hundred&&group%100==0))&&j+1<z&&gn_simple(t->w[j+1].k)>0){
            after_scale=false;j++;
        }else break;
    }
    if(!seen||total>GN_LIMIT-group||!gn_contiguous(t,a,j))return false;
    *v=total+group;*end=j;return true;
}
static inline uint64_t gn_gcd(uint64_t a,uint64_t b){
    while(b){uint64_t r=a%b;a=b;b=r;}
    return a;
}
/* Exact decimal if terminating within 12 places, otherwise an exact reduced
 * fraction. Denominator is bounded by the observed count. */
static inline bool gn_fraction(uint64_t n,uint64_t d,const char*suffix,char out[96]){
    if(!d||d>GN_LIMIT||n>GN_LIMIT*100u)return false;
    uint64_t g=gn_gcd(n,d);n/=g;d/=g;
    uint64_t r=n%d,w=n/d;
    char fraction[13]={0};size_t len=0;
    while(r&&len<12){r*=10;fraction[len++]=(char)('0'+r/d);r%=d;}
    if(r)snprintf(out,96,"%llu/%llu%s",(unsigned long long)n,(unsigned long long)d,suffix);
    else if(len)snprintf(out,96,"%llu.%s%s",(unsigned long long)w,fraction,suffix);
    else snprintf(out,96,"%llu%s",(unsigned long long)w,suffix);
    return true;
}
static inline bool gn_words(const NrxTokens*t,NrxSpan a,const NrxTokens*q,NrxSpan b){
    if(a.a>=a.z||a.z>t->n||b.a>=b.z||b.z>q->n)return false;
    if(nrx_eq(t,a.a,"the"))a.a++;
    if(nrx_eq(q,b.a,"the"))b.a++;
    if(a.a==a.z||a.z-a.a!=b.z-b.a||!gn_contiguous(t,a.a,a.z)||!gn_contiguous(q,b.a,b.z))return false;
    for(size_t j=0;j<a.z-a.a;j++)if(!nrx_eq(t,a.a+j,q->w[b.a+j].k))return false;
    return true;
}
/* Only the counted noun head can vary by grammatical number. Modifiers
 * and all other coordinates remain exact; no synonym or unit substitution. */
static inline bool gn_count_type(const NrxTokens*t,NrxSpan a,const NrxTokens*q,NrxSpan b){
    if(a.a>=a.z||a.z>t->n||b.a>=b.z||b.z>q->n)return false;
    if(nrx_eq(t,a.a,"the"))a.a++;
    if(nrx_eq(q,b.a,"the"))b.a++;
    if(a.a==a.z||a.z-a.a!=b.z-b.a||!gn_contiguous(t,a.a,a.z)||!gn_contiguous(q,b.a,b.z))return false;
    for(size_t j=0;j+1<a.z-a.a;j++)if(!nrx_eq(t,a.a+j,q->w[b.a+j].k))return false;
    const char*x=t->w[a.z-1].k,*y=q->w[b.z-1].k;
    return ex_eq(x,y)||lexical_noun_equal(x,y);
}
static inline bool gn_query_nominal(const Knowledge*k,const NrxTokens*t,NrxSpan a){
    if(!w4_nominal(k,t,a)||!gn_contiguous(t,a.a,a.z))return false;
    for(size_t j=a.a;j<a.z;j++)if(ex_num(t->w[j].k)||gn_simple(t->w[j].k)>=0||NRX_IS(t->w[j].k,"some","several","many","few","approximately","about","other","only","exactly","more","less","fewer"))return false;
    return true;
}
static inline bool gn_endpoint(const char*a,const char*z,const NrxTokens*t){
    if(!t->n||t->overflow)return false;
    for(const char*p=a;p<t->w[0].a;p++)if(!isspace((unsigned char)*p))return false;
    for(const char*p=t->w[t->n-1].z;p<z;p++)if(!isspace((unsigned char)*p))return false;
    return true;
}
#endif
