/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_GROWTH_PAIRS_H
#define MD_CHAT_GROWTH_PAIRS_H
#include "chat_exp5_ref_private.h"

/* Ordered pair observations retain literal surface coordinates. No
 * equivalence of two indefinite descriptions is inferred. */
typedef struct {NDSpan item[2];bool valid;} GpPair;
static inline bool gp_equal(NDSpan a,NDSpan b){
    if(!a.a||!b.a)return false;
    NDWord x[EC_LIMIT],y[EC_LIMIT];
    size_t n=nd_words(a,x,EC_LIMIT),m=nd_words(b,y,EC_LIMIT);
    return nd_words_equal(x,n,y,m);
}
static inline bool gp_nominal(const Knowledge*k,const NDWord*w,size_t a,size_t z){
    if(!ec_np(k,w,a,z))return false;
    for(size_t j=a;j<z;j++){
        const char*s=w[j].key;
        if(ND_IS(s,"former","latter","another","other","same","only","both","either","neither","no","not","any","some","each","every","all",
           "possible","alleged","supposed","fake","imaginary","hypothetical","perhaps","maybe","probably","respectively","first","second",
           "claimed","said","reported","thought","believed","might","would","could")||strstr(s,"n't"))return false;
        if(j>a&&ec_verb(k,w+j,LX_PAST|LX_THIRD|LX_ING,NULL)&&!isupper((unsigned char)*w[j].s.a))return false;
    }
    return !isdigit((unsigned char)*w[a].s.a);
}
static inline GpPair gp_pair(const Knowledge*k,const NDWord*w,size_t a,size_t z){
    GpPair result={0};size_t mid=z;
    if(z-a<3)return result;
    for(size_t j=a;j<z;j++)if(!strcmp(w[j].key,"and")){
        if(mid<z)return result;
        mid=j;
    }
    if(mid==a||mid+1>=z||!gp_nominal(k,w,a,mid)||!gp_nominal(k,w,mid+1,z))return result;
    /* The envelope has exactly one connective and no punctuation
       separating syntactically independent clauses. */
    for(const char*x=w[a].s.a;x<w[z-1].s.z;x++)if(strchr(",;:!?()[]\"\n\r",*x))return result;
    result.item[0]=ec_words_span(w,a,mid);
    result.item[1]=ec_words_span(w,mid+1,z);
    if(gp_equal(result.item[0],result.item[1]))return (GpPair){0};
    result.valid=true;return result;
}
static inline bool gp_risky(NDSpan s){
    if(!r5_assertive(s))return true;
    NDWord w[EC_LIMIT];size_t n=nd_words(s,w,EC_LIMIT);if(!n)return true;
    for(size_t j=0;j<n;j++)if(ND_IS(w[j].key,"only","almost","hardly","rarely","seldom","seemed","appeared","imagined","pretended","dreamed","planned","hoped","wanted","tried","attempted","supposed","unlikely","likely","except","rather","instead","unless","although","though","even","despite","possible","impossible","alleged","supposedly","apparently"))return true;
    return false;
}
static inline bool gp_positive(NDSpan s){
    if(gp_risky(s))return false;
    NDWord w[EC_LIMIT];size_t n=nd_words(s,w,EC_LIMIT);
    for(size_t j=0;j<n;j++)if(ND_IS(w[j].key,"not","no","never","nothing","nobody","neither","nor","without")||strstr(w[j].key,"n't"))return false;
    return true;
}
static inline bool gp_same_pair(GpPair a,GpPair b){
    return a.valid&&b.valid&&gp_equal(a.item[0],b.item[0])&&gp_equal(a.item[1],b.item[1]);
}
static inline bool gp_compatible_subject(const Knowledge*k,NDSpan s,const char*wh){
    if(strcmp(wh,"who")&&strcmp(wh,"whom"))return true;
    return ec_type(k,s,false)!=EC_INANIMATE;
}
#endif
