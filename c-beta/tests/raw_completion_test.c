/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_raw_completion(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool);
bool reading_raw_proof_valid(const char*,const Evidence*);
static int fails;
static void check(const Knowledge*k,const char*b,const char*q,const char*want,bool hard,bool context){
    ReadIndex i={0};i.limited=true;i.hard_limited=hard;Evidence e={0};bool p=false;
    bool ok=reading_raw_completion(k,b,&i,q,&e,&p,context);
    if(!ok||(want?!(e.n&&chat_equal(want,e.e[0].value)&&reading_raw_proof_valid(b,&e)):e.n!=0)){
        fprintf(stderr,"raw completion: %s -> %s expected %s\n",q,e.n?e.e[0].value:"none",want?want:"none");fails++;
    }evidence_free(&e);
}
int main(void){Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    check(&k,"Mira was tired. A child opened a window and ran.","Was Mira tired?","一致",false,false);
    check(&k,"Mira was tired. A child opened a window and ran.","Was Mira tired?",NULL,true,false);
    check(&k,"Mira was tired. A child opened a window and ran.","Was Mira tired?",NULL,false,true);
    check(&k,"Mira was tired. A child opened a window and ran.","Was she tired?",NULL,false,false);
    check(&k,"Mira was tired. A child opened a window and ran.","Why?",NULL,false,false);
    check(&k,"Mira did not repair a lock.","Did Mira repair a lock?","反証",false,false);
    check(&k,"Mira said that the lock was repaired.","Was the lock repaired?",NULL,false,false);
    check(&k,"Mira might repair a lock.","Did Mira repair a lock?",NULL,false,false);
    check(&k,"A child opened the door and jumped. The lamp was yellow.","What color was the lamp?","yellow",false,false);
    check(&k,"The lamp was yellow.","What color was the lamp?",NULL,true,false);
    check(&k,"Mira bought a bicycle. The bicycle was red.","What color was she?",NULL,false,false);
    check(&k,"A courier was in Paris. A courier was in Rome.","Where was a courier?",NULL,false,false);
    check(&k,"Mira was tired?","Was Mira tired?",NULL,false,false);
    Evidence e={0};assert(evidence_add(&e,"value","source","first fact\nsecond fact","test"));
    assert(reading_raw_proof_valid("first fact. Then second fact.",&e));
    assert(!reading_raw_proof_valid("first fact. Then a different fact.",&e));evidence_free(&e);
    const char*const samples[]={
       "Mira was a teacher and was trying to retire. The lamp was yellow.",
       "Mira is a teacher and is going to move. The lamp was yellow.",
       "Mira owns the house and is going to sell it. The lamp was yellow.",
       "Mira painted the wall and was looking for another job. The lamp was yellow.",
       "Omar bought a bicycle and had to leave. The lamp was yellow."};
    size_t partial=0;
    for(size_t j=0;j<sizeof samples/sizeof*samples;j++){
        ReadIndex idx={0};EventGraph events={0};
        assert(reading_index_build(&k,samples[j],&idx,&events));
        if(idx.limited&&!idx.hard_limited){partial++;bool p=false;Evidence x={0};assert(reading_raw_completion(&k,samples[j],&idx,"What color was the lamp?",&x,&p,false));if(!x.n||!chat_equal(x.e[0].value,"yellow"))fails++;evidence_free(&x);}
        reading_index_free(&idx);event_graph_free(&events);
    }
    if(partial!=sizeof samples/sizeof*samples){fputs("expected actual partial indexes\n",stderr);fails++;}
    kb_close(&k);if(fails)return 1;printf("raw completion fixtures 15 + %zu real partial indexes passed\n",partial);return 0;
}
