/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp2_context_pair(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_raw_proof_valid(const char*,const Evidence*);
typedef struct{const char*b,*prior,*answer,*proof,*q,*v;bool polar;}Case;
static const Case cases[]={
    {"Mara bought a lamp. Mara put the lamp in the shed.","What did Mara buy?","lamp","Mara bought a lamp.","Where did she put it?","shed",false},
    {"Mara bought a radio. Mara repaired the radio.","What did Mara buy?","radio","Mara bought a radio.","Did she repair it?","一致",true},
    {"Mara bought a radio. Mara did not repair the radio.","What did Mara buy?","radio","Mara bought a radio.","Did she repair it?","反証",true},
    {"The man gave the woman a book. The man met the woman.","Who did the man give a book to?","the woman","The man gave the woman a book.","Did he meet her?","一致",true},
    {"The man met the woman in Paris. The man helped the woman.","Where did the man meet the woman?","Paris","The man met the woman in Paris.","Did he help her?","一致",true},
    {"The man met the woman in Paris. The woman helped the man.","Where did the man meet the woman?","Paris","The man met the woman in Paris.","Did she help him?","一致",true},
    {"The man met the woman in Paris. The man helped the woman in Paris.","Where did the man meet the woman?","Paris","The man met the woman in Paris.","Did he help her there?","一致",true},
    {"Mara met Jules. Mara helped Jules.","Who did Mara meet?","Jules","Mara met Jules.","Did she help him?",NULL,false},
    {"Mara bought a radio. Mara repaired the radio.","What did Mara buy?","radio","invented proof","Did she repair it?",NULL,false},
    {"Mara bought a radio. Mara repaired the radio.","What did Mara buy?","radio","Mara bought a radio.","Did he repair her?",NULL,false},
    {"Mara bought a radio. Mara repaired the radio.","What did Mara buy?","radio","Mara bought a radio.","Did she repair the radio?",NULL,false},
    {"Mara bought a radio. Mara repaired the radio.","What did Mara buy?","radio","Mara bought a radio.","Did she repair it there?",NULL,false},
    {"Mara bought a radio. Nora repaired the radio.","What did Mara buy?","radio","Mara bought a radio.","Did she repair it?",NULL,false},
    {"The man met the woman. The man helped the woman.","Who did the man meet?","the woman","The man met the woman.","Did he help her?","一致",true},
};
int main(void){
 Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));size_t pass=0;
 for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
    const Case*c=cases+j;ReadIndex i={0};i.limited=true;i.accepted.complete=true;i.recent_question=chat_dup(c->prior);i.recent_answer=chat_dup(c->answer);
    assert(result_add_source_answer(&i.accepted,c->prior,c->answer,"fixture",c->proof));
    Evidence e={0};bool p=false;bool ok=reading_exp2_context_pair(&k,c->b,&i,c->q,&e,&p);
    bool good=ok&&p==c->polar&&(c->v?(e.n==1&&chat_equal(e.e[0].value,c->v)&&reading_raw_proof_valid(c->b,&e)):!e.n);
    if(!good)fprintf(stderr,"FAIL %zu %s -> %s expected %s\n",j+1,c->q,e.n?e.e[0].value:"none",c->v?c->v:"none");
    pass+=good;evidence_free(&e);reading_index_free(&i);
 }
 printf("context joint references %zu/%zu\n",pass,sizeof cases/sizeof*cases);kb_close(&k);return pass==sizeof cases/sizeof*cases?0:1;
}
