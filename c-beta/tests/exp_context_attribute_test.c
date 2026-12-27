/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp_context_attribute(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_raw_proof_valid(const char*,const Evidence*);
typedef struct {const char*b,*prior,*answer,*q,*v;bool polar;} Case;
static const Case cases[]={
    {"Mara bought a small red bicycle.","What did Mara buy?","bicycle","What color?","red",false},
    {"Mara bought a small red bicycle.","What did Mara buy?","bicycle","What size was it?","small",false},
    {"Mara bought a dark blue bicycle.","What did Mara buy?","blue bicycle","What color was it?","dark blue",false},
    {"Mara bought a round wooden table.","What did Mara buy?","table","What material?","wood",false},
    {"Mara bought a round wooden table.","What did Mara buy?","table","What shape?","round",false},
    {"Mara bought a steel bridge model.","What did Mara buy?","bridge model","What material?","steel",false},
    {"Mara bought a red bicycle.","What did Mara buy?","bicycle","Was it red?","一致",true},
    {"Mara bought a red bicycle.","What did Mara buy?","bicycle","Was it blue?",NULL,false},
    {"Mara bought a red car and a blue bicycle.","What did Mara buy?","bicycle","What color?","blue",false},
    {"Mara bought a red bicycle and a blue bicycle.","What did Mara buy?","bicycle","What color?",NULL,false},
    {"Mara bought a 15-year-old dog.","What did Mara buy?","dog","How old was it?","15",false},
    {"Mara saw a dog named Rex.","What did Mara see?","dog","What was its name?","Rex",false},
    {"Mara saw a dog called Prince Henry.","What did Mara see?","dog","What was it called?","Prince Henry",false},
    {"Mara collected three berries.","What did Mara collect?","berries","How many?","three",false},
    {"Mara collected twenty five berries.","What did Mara collect?","berries","How many?","twenty five",false},
    {"Mara collected 18 berries.","What did Mara collect?","18 berries","How many?","18",false},
    {"Mara bought a mountain bicycle.","What did Mara buy?","mountain bicycle","What kind of bicycle?","mountain bicycle",false},
    {"Mara bought a mountain bicycle.","What did Mara buy?","mountain bicycle","What kind?","mountain bicycle",false},
    {"Nora is 27 years old.","Who is 27 years old?","Nora","How old?","27",false},
    {"The bicycle is red.","What color is the bicycle?","red","What size?",NULL,false},
    {"Mara bought a red bicycle.","What did Mara buy?","bicycle","What did Mara repair?",NULL,false},
    {"Mara bought a bicycle.","What did Mara buy?","bicycle","What color?",NULL,false},
    {"Mara bought a red car. Nora bought a bicycle.","What did Nora buy?","bicycle","What color?",NULL,false},
    {"Mara bought a red bicycle.","Did Mara buy a bicycle?","Yes","What color?",NULL,false},
};
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));size_t pass=0;
    for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
        const Case*c=cases+j;ReadIndex i={0};i.limited=true;i.recent_question=chat_dup(c->prior);i.recent_answer=chat_dup(c->answer);i.accepted.complete=true;
        assert(result_add_source_answer(&i.accepted,c->prior,c->answer,"fixture",c->b));
        Evidence e={0};bool polar=false;bool ok=reading_exp_context_attribute(&k,c->b,&i,c->q,&e,&polar);
        bool good=ok&&polar==c->polar&&(c->v?(e.n==1&&chat_equal(e.e[0].value,c->v)&&reading_raw_proof_valid(c->b,&e)):!e.n);
        if(!good)fprintf(stderr,"FAIL %zu: %s -> %s expected %s\n",j+1,c->q,e.n?e.e[0].value:"none",c->v?c->v:"none");
        pass+=good;evidence_free(&e);reading_index_free(&i);
    }
    printf("context attribute %zu/%zu\n",pass,sizeof cases/sizeof*cases);kb_close(&k);return pass==sizeof cases/sizeof*cases?0:1;
}
