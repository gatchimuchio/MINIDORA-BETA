/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp_context_binding(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_raw_proof_valid(const char*,const Evidence*);
typedef struct {const char*b,*prior,*answer,*proof,*q,*v;bool polar;} Case;
static const Case cases[]={
    {"Mira worked at the clinic on Tuesday.","What did Mira tell Dario?",NULL,NULL,"Where did she work?",NULL,false},
    {"Mira worked at the clinic on Tuesday.","What did Mira tell the doctor?",NULL,NULL,"Where did she work?",NULL,false},
    {"Helena lives in Paris. Helena works in a library.","Where does Helena live?","Paris","Helena lives in Paris.","Where does she work?","a library",false},
    {"Helena lives in Paris. Helena works in a library.","What did Helena buy?",NULL,NULL,"Where does she work?","a library",false},
    {"The baker works in a shop. The baker lives in Rome.","What did the baker see?",NULL,NULL,"Where does he live?","Rome",false},
    {"Mara was the winner. Mara lives in Lyon.","Who was the winner?","Mara","Mara was the winner.","Where does she live?","Lyon",false},
    {"Mara traveled to Rome. Mara works in a library.","Where did she travel?","Rome","Mara traveled to Rome.","Where does she work?","a library",false},
    {"Mara bought a bicycle. The bicycle is red.","What did Mara buy?","bicycle","Mara bought a bicycle.","What color is it?","red",false},
    {"The children study in a library. The children live in Rome.","What did the children do?",NULL,NULL,"Where do they live?","Rome",false},
    {"Mara was the winner. Mara lives in Lyon.","Who was the winner?","Mara","Mara was the winner.","And where does she live?","Lyon",false},
    {"Helena lives in Paris. Helena works in a library.","Where does Helena live?","Paris","Helena lives in Paris.","Where does he work?","a library",false},
    {"Helena lives in Paris. Helena works in a library.","Where does Helena live?","Paris","other source","Where does she work?",NULL,false},
    {"Helena lives in Paris. Helena works in a library.","Where does Helena live?",NULL,NULL,"Who works there?",NULL,false},
    {"Helena lives in Paris. Helena works in a library.","Where does Helena live?","Paris","Helena lives in Paris.","What did she tell him?",NULL,false},
    {"Helena lives in Paris. Helena works in a library.","Where does Helena live?","Paris","Helena lives in Paris.","Where does Helena work?",NULL,false},
    {"Helena lives in Paris. Helena works in a library.","Where does she live?",NULL,NULL,"Where does she work?",NULL,false},
    {"Helena lives in Paris. Helena works in a library.","What did Nick buy?",NULL,NULL,"Where does he work?",NULL,false},
    {"Helena lives in Paris. Helena works in a library.","Where does Helena live?","Paris","Helena lives in Paris.","Where do they work?",NULL,false},
    {"The bicycle is red. The bicycle is in the garage.","What color is the bicycle?","red","The bicycle is red.","Where is it?","garage",false},
    {"Nora bought the lamp. Nora lives in Tokyo.","What did Nora buy?","lamp","Nora bought the lamp.","Where does she live?","Tokyo",false},
    {"Nora bought the lamp. The lamp is blue.","What did Nora buy?","lamp","Nora bought the lamp.","What color is it?","blue",false},
    {"The lamp is blue. The lamp is in the room.","What did the lamp cost?",NULL,NULL,"Where is it?","the room",false},
};
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    size_t pass=0;
    for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
        const Case*c=cases+j;ReadIndex i={0};i.limited=true;i.recent_question=chat_dup(c->prior);i.accepted.complete=true;
        if(c->answer){i.recent_answer=chat_dup(c->answer);assert(result_add_source_answer(&i.accepted,c->prior,c->answer,"fixture",c->proof));}
        Evidence e={0};bool polar=false;bool ok=reading_exp_context_binding(&k,c->b,&i,c->q,&e,&polar);
        bool good=ok&&polar==c->polar&&(c->v?(e.n==1&&chat_equal(e.e[0].value,c->v)&&reading_raw_proof_valid(c->b,&e)):!e.n);
        if(!good)fprintf(stderr,"FAIL %zu: %s -> %s expected %s\n",j+1,c->q,e.n?e.e[0].value:"none",c->v?c->v:"none");
        pass+=good;evidence_free(&e);reading_index_free(&i);
    }
    printf("context binding %zu/%zu\n",pass,sizeof cases/sizeof*cases);kb_close(&k);return pass==sizeof cases/sizeof*cases?0:1;
}
