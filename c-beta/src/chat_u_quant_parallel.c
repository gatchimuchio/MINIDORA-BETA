/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_quant.h"

/* Coordination under a single assertion. A conjunction may connect
   complete propositions, or objects governed by the same explicit verb.
   Do not carry a verb across a contradictory/adversative clause. */
size_t uq_source_parallel(const char*a,const char*z,UqFact*out,size_t cap){
 NrxTokens t=nrx_tokenize(a,z);
 if(t.overflow||t.n<6||uq_risky(&t)||cap<2)return 0;
 size_t split[16]={0},end[16]={0},n=0,start=0;
 for(size_t i=1;i<t.n;i++){
    bool and=nrx_eq(&t,i,"and"),comma=nrx_gap(&t,i,",");
    /* A comma grouping digits into a number is not a conjunction. */
    if(comma&&isdigit((unsigned char)t.w[i-1].k[0])&&isdigit((unsigned char)t.w[i].k[0])&&
       t.w[i].a==t.w[i-1].z+1&&!gn_digits(t.w[i].k,&(uint64_t){0}))return 0;
    if(comma&&isdigit((unsigned char)t.w[i-1].k[0])&&isdigit((unsigned char)t.w[i].k[0])&&t.w[i].a==t.w[i-1].z+1)comma=false;
    if(!and&&!comma)continue;
    if(and&&i==start)return 0;
    if(n==15||i<=start)return 0;
    split[n]=start;end[n++]=i;start=i+(and?1u:0u);
    if(and)i=start;
 }
 if(!n||start>=t.n||n>=cap)return 0;
 split[n]=start;end[n++]=t.n;
 /* All branches must establish a value; a partly parsed coordination
    is not a complete observation. */
 if(!uq_source_en(t.w[split[0]].a,t.w[end[0]-1].z,out))return 0;
 UqFact first=out[0];
 for(size_t j=1;j<n;j++){
    if(uq_source_en(t.w[split[j]].a,t.w[end[j]-1].z,out+j))continue;
    if(!first.relation->count)return 0;
    UqFact f=first;size_t after=0;
    if(!uq_number(&t,split[j],end[j],&f.value,&after)||f.value!=floorl(f.value)||after>=end[j]||!gn_space(t.w[after-1].z,t.w[after].a)||!uq_item(&t,after,end[j],f.item))return 0;
    out[j]=f;
 }
 for(size_t i=0;i<n;i++){out[i].a=a;out[i].z=z;}
 return n;
}
