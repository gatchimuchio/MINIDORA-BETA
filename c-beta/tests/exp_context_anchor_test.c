/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp_context_anchor(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_raw_proof_valid(const char*,const Evidence*);
typedef struct {const char*b,*prior,*answer,*proof,*q,*v;} Case;
static const Case cases[]={
    {"Mara bought a lamp. Then Nora opened the door.","What did Mara buy?","lamp","Mara bought a lamp.","What happened next?","Nora opened the door"},
    {"Mara bought a lamp. Then Nora opened the door.","What did Mara buy?","lamp","Mara bought a lamp.","And then?","Nora opened the door"},
    {"Mara bought a lamp. Then Nora opened the door.","What did Mara buy?","lamp","Mara bought a lamp.","What did Nora do next?","opened the door"},
    {"Mara bought a lamp. Then Nora traveled to Rome.","What did Mara buy?","lamp","Mara bought a lamp.","Where did Nora travel next?","Rome"},
    {"Mara bought a lamp. Then Mara traveled to Rome.","What did Mara buy?","lamp","Mara bought a lamp.","Where did she travel next?","Rome"},
    {"Mara bought a lamp. Then Mara opened the door.","What did Mara buy?","lamp","Mara bought a lamp.","What did she do after that?","opened the door"},
    {"Mara bought a lamp. Later Nora opened the door.","What did Mara buy?","lamp","Mara bought a lamp.","What happened afterwards?","Nora opened the door"},
    {"Mara bought a lamp. After that Nora opened the door.","What did Mara buy?","lamp","Mara bought a lamp.","What happened after that?","Nora opened the door"},
    {"Mara bought a lamp. Then Nora opened the door.","What did Nora open?","door","Then Nora opened the door.","What happened before that?","Mara bought a lamp"},
    {"Mara bought a lamp. Then Nora opened the door.","What did Nora open?","door","Then Nora opened the door.","What did Mara do before that?","bought a lamp"},
    {"Mara bought a lamp. Later that day, Nora opened the door.","What did Mara buy?","lamp","Mara bought a lamp.","What happened next?","Nora opened the door"},
    {"Mara bought a lamp. Next morning, Nora opened the door.","What did Mara buy?","lamp","Mara bought a lamp.","What happened next?","Nora opened the door"},
    {"Mara bought a lamp. Nora opened the door.","What did Mara buy?","lamp","Mara bought a lamp.","What happened next?",NULL},
    {"Mara bought a lamp. Then Nora might open the door.","What did Mara buy?","lamp","Mara bought a lamp.","What happened next?",NULL},
    {"Mara bought a lamp. Then Nora opened the door.","What did Mara buy?","lamp","Mara bought a lamp.","What did Mara do next?",NULL},
    {"Mara bought a lamp. Then Nora opened the door.","What did Mara buy?","lamp","unknown proof","What happened next?",NULL},
    {"Mara bought a lamp. Then Nora opened the door. Mara bought a lamp. Then Nora closed the door.","What did Mara buy?","lamp","Mara bought a lamp.","What happened next?",NULL},
    {"Mara bought a lamp.\n\nThen Nora opened the door.","What did Mara buy?","lamp","Mara bought a lamp.","What happened next?",NULL},
    {"Mara bought a lamp. Then Nora opened the door.","What did Mara buy?","lamp","Mara bought a lamp.","What happened earlier?",NULL},
    {"Mara bought a lamp. Then Nora opened the door.","What did Mara buy?","lamp","Mara bought a lamp.","Where does Nora live?",NULL},
};
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));size_t pass=0;
    for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
        const Case*c=cases+j;ReadIndex i={0};i.limited=true;i.recent_question=chat_dup(c->prior);i.recent_answer=chat_dup(c->answer);i.accepted.complete=true;
        assert(result_add_source_answer(&i.accepted,c->prior,c->answer,"fixture",c->proof));
        Evidence e={0};bool polar=false;bool ok=reading_exp_context_anchor(&k,c->b,&i,c->q,&e,&polar);
        bool good=ok&&!polar&&(c->v?(e.n==1&&chat_equal(e.e[0].value,c->v)&&reading_raw_proof_valid(c->b,&e)):!e.n);
        if(!good)fprintf(stderr,"FAIL %zu: %s -> %s expected %s\n",j+1,c->q,e.n?e.e[0].value:"none",c->v?c->v:"none");
        pass+=good;evidence_free(&e);reading_index_free(&i);
    }
    printf("context anchor %zu/%zu\n",pass,sizeof cases/sizeof*cases);kb_close(&k);return pass==sizeof cases/sizeof*cases?0:1;
}
