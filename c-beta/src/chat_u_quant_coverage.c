/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_quant.h"

/* A maximum/sum is a closed operation over the requested observation
   set, not a ranking over whichever rows happened to parse. Unparsed
   relevant quantitative assertions therefore preserve incompleteness. */
static bool recorded(const UqTable*t,const char*a,const char*z){
 for(size_t j=0;j<t->n;j++)if(t->rows[j].a==a&&t->rows[j].z==z)return true;
 return false;
}
static bool item_mentioned(const NrxTokens*t,const char*item){
 if(!*item)return true;
 NrxTokens x=nrx_tokenize(item,item+strlen(item));if(!x.n||x.overflow)return false;
 for(size_t i=0;i+x.n<=t->n;i++){
    bool equal=true;
    for(size_t j=0;j<x.n;j++)if(j+1==x.n?!lexical_noun_equal(x.w[j].k,t->w[i+j].k):strcmp(x.w[j].k,t->w[i+j].k))equal=false;
    if(equal)return true;
 }return false;
}
static bool relevant(const char*a,const char*z,const UqQuery*q){
 NrxTokens t=nrx_tokenize(a,z);
 if(!t.n||t.overflow)return false;
 if(q->n||q->class_name[0]){
    char*line=chat_slice(a,(size_t)(z-a));if(!line)return true;
    bool participant=false;
    if(q->n)for(size_t i=0;i<q->n;i++)participant|=chat_ascii_word_match(line,q->actor[i]);
    else participant=chat_ascii_word_match(line,q->class_name);
    free(line);
    if(!participant)return false;
 }
 if(!item_mentioned(&t,q->item))return false;
 /* Only an observed unsafe quantity owns the rejection. A different
    parser may validly count an enumeration or use a ratio premise;
    missing our scalar grammar is not a reason to suppress its proof. */
 bool unsafe=uq_risky(&t);
 for(size_t i=0;i<t.n;i++)if(NRX_IS(t.w[i].k,"about","approximately","around","roughly","estimated","estimate","some","many","several","dozens","hundreds","unknown","unconfirmed","either","perhaps","possibly","probably","minimum","atleast","atmost"))unsafe=true;
 for(const char*p=a;p<z;p++){
    if(*p=='%'&&q->relation->count)unsafe=true;
    if(q->relation->count&&(*p=='$'||!strncmp(p,"€",3)||!strncmp(p,"¥",2)))unsafe=true;
    if(*p=='-'&&p+1<z&&isdigit((unsigned char)p[1]))unsafe=true;
 }
 if(!unsafe)return false;
 for(size_t i=0;i<t.n;i++){
    const char*tense=NULL;const UqRelation*r=uq_verb(t.w[i].k,&tense);
    if(r==q->relation)return true;
    if(uq_attribute(t.w[i].k)==q->relation)return true;
 }
 return false;
}
bool uq_incomplete(const char*body,const UqTable*t,const UqQuery*q){
 if(!body||!q||q->op==UQ_VALUE||q->japanese)return false;
 const char*a=body,*p=body;
 while(*p){
    size_t stop=0;
    if(!strncmp(p,"。",3)||!strncmp(p,"！",3)||!strncmp(p,"？",3))stop=3;
    else if(strchr(".!?;\n",*p)&&!(*p=='.'&&p>a&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)p[1])))stop=1;
    else p++;
    if(!stop&&*p)continue;
    const char*z=p;
    bool question=stop&&(*p=='?'||!strncmp(p,"？",3));
    if(!question&&z>a&&!recorded(t,a,z)&&relevant(a,z,q))return true;
    p+=stop;a=p;
 }
 return false;
}
