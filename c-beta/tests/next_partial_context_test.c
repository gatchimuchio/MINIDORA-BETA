/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_next_partial_context(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_raw_proof_valid(const char*,const Evidence*);
static size_t passed,total;
static void test(const Knowledge*k,const ReadIndex*i,const char*b,const char*q,const char*v,bool polar){
    Evidence e={0};bool p=false;bool ok=reading_next_partial_context(k,b,i,q,&e,&p);
    bool good=ok&&p==polar&&(v?(e.n==1&&chat_equal(e.e[0].value,v)&&reading_raw_proof_valid(b,&e)):!e.n);
    total++;if(good)passed++;else fprintf(stderr,"partial context %s -> %s expected %s\n",q,e.n?e.e[0].value:"none",v?v:"none");
    evidence_free(&e);
}
static void prior(ReadIndex*i,const char*q,const char*v,const char*d){
    i->limited=true;i->accepted.complete=true;
    i->recent_question=chat_dup(q);i->recent_answer=chat_dup(v);
    assert(i->recent_question&&i->recent_answer);
    assert(result_add_source_answer(&i->accepted,q,v,"fixture",d));
}
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    ReadIndex i={0};
    const char*b="Mira was a teacher and was preparing to retire. Marin bought a copper kettle. Marin purchased a silver lamp. Neri bought a red scarf.";
    prior(&i,"What did Marin buy?","copper kettle","Marin bought a copper kettle.");
    test(&k,&i,b,"What else?","silver lamp",false);
    test(&k,&i,b,"Anything else?","silver lamp",false);
    test(&k,&i,b,"Who else?",NULL,false);
    test(&k,&i,b,"What else did Neri buy?",NULL,false);
    test(&k,&i,"Marin bought a silver lamp.","What else?",NULL,false);
    test(&k,&i,b,"What did Neri buy?",NULL,false);
    i.hard_limited=true;test(&k,&i,b,"What else?",NULL,false);i.hard_limited=false;
    i.accepted.complete=false;test(&k,&i,b,"What else?",NULL,false);i.accepted.complete=true;
    assert(result_add_source_answer(&i.accepted,i.recent_question,"other","fixture","Marin purchased a silver lamp."));
    test(&k,&i,b,"What else?",NULL,false);
    reading_index_free(&i);
    i=(ReadIndex){0};
    b="Mira was a teacher and was preparing to retire. Mara was the winner.";
    prior(&i,"Who was the winner?","Mara","Mara was the winner.");
    test(&k,&i,b,"Was it Mara?","一致",true);
    test(&k,&i,b,"Was it Jules?",NULL,false);
    test(&k,&i,b,"Is it Mara?",NULL,false);
    reading_index_free(&i);
    i=(ReadIndex){0};
    b="Mira was a teacher and was preparing to retire. Helena lives in Paris. Helena works in a library.";
    prior(&i,"Where does Helena live?","Paris","Helena lives in Paris.");
    test(&k,&i,b,"Where does she work?","a library",false);
    reading_index_free(&i);
    kb_close(&k);printf("partial context %zu/%zu\n",passed,total);return passed==total?0:1;
}
