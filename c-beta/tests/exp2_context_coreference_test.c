/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp2_context_coreference(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_raw_proof_valid(const char*,const Evidence*);
typedef struct {const char*b,*prior,*answer,*proof,*q,*v;bool polar;} Case;
static const Case cases[]={
    {"Mara bought a lamp. She works in a library.",NULL,NULL,NULL,"Where does Mara work?","a library",false},
    {"Mara bought a lamp. She works in a library.","What did Mara buy?","lamp","Mara bought a lamp.","Where does she work?","a library",false},
    {"Mara bought a lamp. She worked in a library. She traveled to Rome.","Who bought a lamp?","Mara","Mara bought a lamp.","Where did she travel?","Rome",false},
    {"Mara bought a lamp. She worked in a library. She traveled to Rome.",NULL,NULL,NULL,"Where did Mara travel?","Rome",false},
    {"Mara traveled to Rome. She works in a library.",NULL,NULL,NULL,"Where does Mara work?","a library",false},
    {"The radio is broken. It is red.",NULL,NULL,NULL,"What color is the radio?","red",false},
    {"The children study. They live in Rome.",NULL,NULL,NULL,"Where do the children live?","Rome",false},
    {"Mara bought a lamp. She worked in a library.",NULL,NULL,NULL,"Did Mara work in a library?","一致",true},
    {"Mara bought a lamp. She did not live in Rome.",NULL,NULL,NULL,"Did Mara live in Rome?","反証",true},
    {"Mara met Nora. She works in a library.",NULL,NULL,NULL,"Where does Mara work?",NULL,false},
    {"Mara bought a lamp. Nora opened a door. She works in a library.",NULL,NULL,NULL,"Where does Mara work?",NULL,false},
    {"Mara bought a lamp.\n\nShe works in a library.",NULL,NULL,NULL,"Where does Mara work?",NULL,false},
    {"Mara bought a lamp. She met Nora. She works in a library.",NULL,NULL,NULL,"Where does Mara work?",NULL,false},
    {"Mara bought a lamp. She might work in a library.",NULL,NULL,NULL,"Where does Mara work?",NULL,false},
    {"Mara bought a lamp. She works in a library. Mara works in a school.",NULL,NULL,NULL,"Where does Mara work?",NULL,false},
    {"The radio is on the desk. It is red.",NULL,NULL,NULL,"What color is the radio?",NULL,false},
    {"Mara bought a lamp.",NULL,NULL,NULL,"What did Mara buy?",NULL,false},
    {"Mara bought a lamp. She works in a library.","What did Nora buy?",NULL,NULL,"Where does she work?",NULL,false},
};
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));size_t pass=0;
    for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
        const Case*c=cases+j;ReadIndex i={0};i.limited=true;i.accepted.complete=true;
        if(c->prior)i.recent_question=chat_dup(c->prior);
        if(c->answer){i.recent_answer=chat_dup(c->answer);assert(result_add_source_answer(&i.accepted,c->prior,c->answer,"fixture",c->proof));}
        Evidence e={0};bool polar=false;bool ok=reading_exp2_context_coreference(&k,c->b,&i,c->q,&e,&polar);
        bool good=ok&&polar==c->polar&&(c->v?(e.n==1&&chat_equal(e.e[0].value,c->v)&&reading_raw_proof_valid(c->b,&e)):!e.n);
        if(!good)fprintf(stderr,"FAIL %zu: %s -> %s expected %s\n",j+1,c->q,e.n?e.e[0].value:"none",c->v?c->v:"none");
        pass+=good;evidence_free(&e);reading_index_free(&i);
    }
    printf("context source chain %zu/%zu\n",pass,sizeof cases/sizeof*cases);kb_close(&k);return pass==sizeof cases/sizeof*cases?0:1;
}
