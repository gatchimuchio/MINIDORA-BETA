/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
size_t reading_discourse_alternatives(const Knowledge*,const char*,const ReadIndex*,const char*,char**,size_t);
static int errors=0;
static void check(const Knowledge *k,const char *body,const char *old,const char *answer,const char *q,const char *want){
    ReadIndex idx={0};idx.recent_question=(char*)old;idx.recent_answer=(char*)answer;
    char *out[12];size_t n=reading_discourse_alternatives(k,body,&idx,q,out,12);
    bool found=false;
    for(size_t i=0;i<n;i++)if(want&&chat_equal(out[i],want))found=true;
    if((want&&!found)||(!want&&n)){
        fprintf(stderr,"FAIL: %s [%s] expected %s, got",q,old?old:"-",want?want:"no candidate");
        for(size_t i=0;i<n;i++){fprintf(stderr," <%s>",out[i]);}fputc('\n',stderr);errors++;
    }
    for(size_t i=0;i<n;i++)free(out[i]);
}
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const char *b="Nina purchased a copper key on Monday. She gave Bruno the key. Nina also lived in Paris. Bruno lived in Rome. The keys were stored in a box.";
    check(&k,"Rowan bought a ticket on Saturday. He took a bus home.","Where did Rowan buy a ticket?",NULL,"When did he buy the ticket?","When did Rowan buy the ticket?");
    check(&k,b,"What did Nina purchase?","a copper key","Who did she give it to?","Who did Nina give the copper key to?");
    check(&k,b,"What did Nina purchase?","a copper key","When?","When did Nina purchase the copper key?");
    check(&k,b,"Where did Nina live?","Paris","How long?","How long did Nina live in Paris?");
    check(&k,"Nina collected pears in the garden.","Did Nina collect pears?","Yes","How many of them?","How many pears did Nina collect?");
    check(&k,b,"Where did Nina live?","Paris","And Bruno?","Where did Bruno live?");
    check(&k,b,"Did Nina travel?","No","Why not?","Why did Nina not travel?");
    check(&k,"The door was green. The blue paint on the other door flaked.","Was the door red?","No","blue or green?","Was the door blue or green?");
    check(&k,b,"Who arrived?","Nina","Name?","What is Nina's Name?");
    check(&k,b,"What did Nina purchase?","a copper key","Did she?","Did Nina purchase the copper key?");
    check(&k,b,"Who purchased a copper key?","Nina","When?","When did Nina purchase a copper key?");
    check(&k,"Nina traveled in June. Nina also traveled in July.","Did Nina travel in June?","Yes","What about in July?","Did Nina travel in July?");
    check(&k,b,"Where did Nina live?","Paris","How long did she stay there?","How long did Nina stay in Paris?");
    check(&k,b,"Who did Nina gift the key to?","Bruno","Was the key used on Monday?",NULL);
    check(&k,"The bell was broken.","Where did Unicorn run?",NULL,"What was her name?",NULL);
    check(&k,b,"What did Nina purchase?","a copper key","Why did that happen?","Why did Nina purchase the copper key?");
    check(&k,b,"Who lived in Paris?","Nina","What about Bruno?","Did Bruno live in Paris?");
    check(&k,"Marco met Dennis. Later Marco gave Dennis a ticket.","Who did Marco give a ticket to?","Dennis","Did he give him a ticket?","Did Marco give Dennis a ticket?");
    check(&k,"The bell rang in the morning.","What rang?","the bell","Did that ring?","Did the bell ring?");
    /* Unobserved alternative participants remain possible antecedents of
       the unresolved question; source absence cannot establish identity. */
    const char*work="Lena worked at the library on Thursday.";
    check(&k,work,"What did Lena discuss with Owen?",NULL,"Where did she work?",NULL);
    check(&k,work,"What did Lena tell the nurse?",NULL,"Where did she work?",NULL);
    check(&k,work,"What did Lena purchase?",NULL,"Where did she work?","Where did Lena work?");
    /* A rejected positive event has no licensed temporal or spatial slot.
       A subsequent WHY can ask for the reason of its explicit negation. */
    const char*negative="Lena did not work at the museum. Lena worked at the library on Thursday.";
    check(&k,negative,"Did Lena work at the museum?","No","When?",NULL);
    check(&k,negative,"Did Lena work at the museum?","No","Why?","Why did Lena not work at the museum?");
    check(&k,negative,"Did Lena work at the library?","Yes","When?","When did Lena work at the library?");
    /* A previous accepted coordinate can restore context after the recent
       surface-answer slot has been cleared. Conflicting records do not. */
    ReadIndex history={0};
    history.recent_question="What did Nina purchase?";
    history.accepted.complete=true;
    assert(result_add_source_answer(&history.accepted,history.recent_question,"a copper key",
        "fixture","Nina purchased a copper key on Monday."));
    char *alts[12];size_t nh=reading_discourse_alternatives(&k,b,&history,"When?",alts,12);
    bool found=false;for(size_t i=0;i<nh;i++){if(chat_equal(alts[i],"When did Nina purchase the copper key?"))found=true;free(alts[i]);}
    assert(found);
    assert(result_add_source_answer(&history.accepted,history.recent_question,"a silver key",
        "fixture","Nina purchased a copper key on Monday."));
    nh=reading_discourse_alternatives(&k,b,&history,"When?",alts,12);
    assert(nh==0);result_free(&history.accepted);
    ReadIndex neg_history={0};neg_history.recent_question="Did Lena work at the museum?";
    neg_history.accepted.complete=true;
    assert(result_add_source_answer(&neg_history.accepted,neg_history.recent_question,
        "No","fixture","Lena did not work at the museum."));
    nh=reading_discourse_alternatives(&k,negative,&neg_history,"When?",alts,12);
    assert(nh==0);result_free(&neg_history.accepted);
    kb_close(&k);if(errors)return 1;puts("discourse expansion fixtures passed");return 0;
}
