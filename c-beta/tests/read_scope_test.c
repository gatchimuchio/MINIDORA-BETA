/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_scope_acknowledgment(const char*);
bool reading_scope_continuation(const Knowledge*,const char*,const ReadIndex*,const char*);
static int fails;
static void check(const Knowledge*k,const char*b,const char*old,const char*q,bool expected){
    ReadIndex i={0};i.recent_question=(char*)old;
    if(reading_scope_continuation(k,b,&i,q)!=expected){fprintf(stderr,"scope continuity: %s expected %d\n",q,expected);fails++;}
}
int main(void){Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const char*b="Mira lives in Tokyo. Dario lives in Paris. The captain lives in Rome.";
    check(&k,b,"Where does Mira live?","And Dario",true);
    check(&k,b,"Where does Mira live?","Dario",true);
    check(&k,b,"Where does Mira live?","What about Dario",true);
    check(&k,b,"Where does Mira live?","And the captain",true);
    check(&k,b,"Where does Mira live?","And the captain?",true);
    check(&k,b,"Where does Mira live?","And Leon",false);
    check(&k,b,"Where does Mira live?","And write a report",false);
    check(&k,b,"Where does Mira live?","Generate a poem",false);
    check(&k,b,NULL,"And Dario",false);
    check(&k,b,"Where does Mira live?","Who",true);
    check(&k,b,"Where does Mira live?","Where exactly",true);
    check(&k,b,"Where does Mira live?","どうして",true);
    check(&k,b,"Where does Mira live?","それはいつ",true);
    assert(reading_scope_acknowledgment("Thanks."));assert(reading_scope_acknowledgment("なるほど。"));
    assert(!reading_scope_acknowledgment("Thank you, write a report"));assert(!reading_scope_acknowledgment("OK, reset the source"));
    kb_close(&k);if(fails)return 1;puts("source scope 17 fixtures passed");return 0;
}
