/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_event_chain(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static int errors;
static void check(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,const char*v,bool polar){
    Evidence e={0};bool p=false;bool ok=reading_event_chain(k,b,i,q,&e,&p);
    bool pass=ok&&p==polar&&((v&&e.n==1&&chat_equal(v,e.e[0].value)&&e.e[0].document)||(!v&&!e.n));
    if(!pass){fprintf(stderr,"FAIL %s => %s [%d] expected %s [%d]\n",q,e.n?e.e[0].value:"none",p,v?v:"none",polar);errors++;}
    else if(e.n)assert(strstr(b,e.e[0].document));
    evidence_free(&e);
}
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const char*b="Lena purchased a ticket on Monday. Then Lena boarded a train. Afterwards Lena arrived in Bristol on Tuesday.";
    check(&k,b,NULL,"Where did Lena arrive after she purchased a ticket?","Bristol",false);
    check(&k,b,NULL,"When did Lena arrive after she purchased a ticket?","Tuesday",false);
    check(&k,b,NULL,"What did Lena do after she purchased a ticket?","boarded a train",false);
    check(&k,b,NULL,"What did Lena do first?","purchased a ticket on Monday",false);
    check(&k,b,NULL,"What did Lena do last?","arrived in Bristol on Tuesday",false);
    check(&k,b,NULL,"Did Lena purchase a ticket before she arrived in Bristol?","一致",true);
    check(&k,b,NULL,"Did Lena arrive in Bristol before she purchased a ticket?","反証",true);
    check(&k,"Lena purchased a ticket. Lena arrived in Bristol.",NULL,"Where did Lena arrive after she purchased a ticket?",NULL,false);
    check(&k,"Lena arrived in Bristol in 2020. Lena purchased a ticket in 2018.",NULL,"What did Lena do first?","purchased a ticket in 2018",false);
    check(&k,"Before Lena arrived in Bristol, Lena purchased a ticket. After Lena purchased a ticket, Lena boarded a train.",NULL,"Did Lena purchase a ticket before she arrived in Bristol?","一致",true);
    check(&k,"Lena purchased a ticket. Then Mira arrived in Bristol.",NULL,"Where did Lena arrive after she purchased a ticket?",NULL,false);
    check(&k,"Lena purchased a ticket. Then she arrived in Bristol.",NULL,"Where did Lena arrive after she purchased a ticket?","Bristol",false);
    check(&k,"Lena met Mira. Then she arrived in Bristol.",NULL,"Where did Lena arrive after she met Mira?",NULL,false);
    check(&k,"Lena purchased a ticket. Then Lena traveled from Paris to Bristol.",NULL,"Where did Lena travel after she purchased a ticket?","Bristol",false);
    check(&k,"Lena purchased a ticket. Then Lena traveled from Paris to Bristol.",NULL,"Where did Lena travel from after she purchased a ticket?","Paris",false);
    check(&k,"Lena purchased a ticket. Then Lena traveled from Paris.",NULL,"Where did Lena travel after she purchased a ticket?",NULL,false);
    check(&k,"Lena purchased a ticket. Then Lena gave a book to Mira.",NULL,"Where did Lena give a book after she purchased a ticket?",NULL,false);
    check(&k,"Lena purchased a ticket before Lena arrived in Bristol. Lena arrived in Bristol before Lena purchased a ticket.",NULL,"Did Lena purchase a ticket before she arrived in Bristol?",NULL,false);
    ReadIndex i={0};i.recent_question="What did Lena purchase?";i.recent_answer="a ticket";
    check(&k,b,&i,"What did Lena do next?","boarded a train",false);
    i.recent_answer="No";check(&k,b,&i,"What did Lena do next?",NULL,false);
    kb_close(&k);if(errors)return 1;puts("event-chain fixtures passed");return 0;
}
