/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_quant.h"

/* Negation has a numerical interpretation only for an explicitly
   quantified theme: no X / did not collect any X. A negative adjective,
   hypothetical clause or rejected claim does not establish a zero. */
bool uq_source_zero(const char*a,const char*z,UqFact*f){
 NrxTokens t=nrx_tokenize(a,z);
 if(t.overflow||t.n<4)return false;
 for(size_t v=1;v+2<t.n;v++){
    UqFact row={0};size_t item=0;
    const char*tense=NULL;
    if(nrx_eq(&t,v+1,"no")){
       row.relation=uq_verb(t.w[v].k,&tense);item=v+2;
       if(tense&&!strcmp(tense,"基本"))tense="現在";
    }else if(v+4<t.n&&nrx_do(t.w[v].k)&&nrx_eq(&t,v+1,"not")&&nrx_eq(&t,v+3,"any")){
       row.relation=uq_verb(t.w[v+2].k,NULL);item=v+4;
       tense=nrx_eq(&t,v,"did")?"過去":"現在";
    }else if(v+3<t.n&&NRX_IS(t.w[v].k,"didn't","doesn't","don't")&&nrx_eq(&t,v+2,"any")){
       row.relation=uq_verb(t.w[v+1].k,NULL);item=v+3;
       tense=nrx_eq(&t,v,"didn't")?"過去":"現在";
    }else continue;
    if(!row.relation||!row.relation->count||!uq_name(&t,0,v,row.actor)||!uq_item(&t,item,t.n,row.item))continue;
    NrxTokens check=t;
    for(size_t i=v;i<item;i++)strcpy(check.w[i].k,"observed");
    if(uq_risky(&check))continue;
    row.value=0;row.tense=tense;row.a=a;row.z=z;*f=row;return true;
 }
 return false;
}
