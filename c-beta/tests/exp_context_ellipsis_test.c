/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp_context_ellipsis(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_raw_proof_valid(const char*,const Evidence*);
bool reading_exp_context_scope(const Knowledge*,const char*,const ReadIndex*,const char*);
typedef struct {const char*b,*prior,*answer,*proof,*q,*v;bool polar;} Case;
static const Case cases[]={
    {"Helena lives in Paris. Nora lives in Tokyo.","Where does Helena live?","Paris","Helena lives in Paris.","And Nora?","Tokyo",false},
    {"Helena lives in Paris. Nora lives in Tokyo.","Where does Helena live?",NULL,NULL,"What about Nora?","Tokyo",false},
    {"Helena lives in Paris. Nora lives in Tokyo.","Where does Helena live?",NULL,NULL,"Nora?","Tokyo",false},
    {"The baker lives in Paris. The doctor lives in Tokyo.","Where does the baker live?","Paris","The baker lives in Paris.","How about the doctor?","Tokyo",false},
    {"Helena lives in Paris. The workers live in Rome.","Where does Helena live?",NULL,NULL,"And the workers?","Rome",false},
    {"Nora traveled to Rome on Monday.","Where did Nora travel?","Rome","Nora traveled to Rome on Monday.","When?","Monday",false},
    {"Nora traveled to Rome on Monday.","When did Nora travel?","Monday","Nora traveled to Rome on Monday.","Where?","Rome",false},
    {"Nora bought a radio in Rome.","What did Nora buy?","radio","Nora bought a radio in Rome.","Where?","Rome",false},
    {"Nora bought a radio in Rome.","Who bought a radio?","Nora","Nora bought a radio in Rome.","Where?","Rome",false},
    {"Nora bought a radio in Rome.","Did Nora buy a radio?","Yes","Nora bought a radio in Rome.","Where?","Rome",false},
    {"Nora bought a radio in Rome.","Did Nora buy a radio?","No","Nora bought a radio in Rome.","Where?",NULL,false},
    {"Nora bought a radio in Rome.","What did Nora buy?",NULL,NULL,"Where?",NULL,false},
    {"Nora bought a radio in Rome.","What did Nora buy?","radio","fictional proof","Where?",NULL,false},
    {"Nora bought a radio in Rome.","Who bought a radio?","Nora","Nora bought a radio in Rome.","And where exactly?","Rome",false},
    {"Nora bought a radio in Rome.","Who bought a radio?","Nora","Nora bought a radio in Rome.","Where did she live?",NULL,false},
    {"Nora bought a radio in Rome. Nora bought a radio in Paris.","Where did Nora buy a radio?","Rome","Nora bought a radio in Rome.","Where?",NULL,false},
    {"Helena lives in Paris. Nora lives in Tokyo.","Where does Helena live?","Paris","Helena lives in Paris.","What about Sam?",NULL,false},
    {"Helena lives in Paris. Nora lives in Tokyo.","Where does Helena live?","Paris","Helena lives in Paris.","And where?",NULL,false},
    {"Helena lives in Paris. Nora lives in Tokyo.","Where does Helena live?","Paris","Helena lives in Paris.","Where does Nora live?",NULL,false},
};
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));size_t pass=0;
    for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
        const Case*c=cases+j;ReadIndex i={0};i.limited=true;i.recent_question=chat_dup(c->prior);i.accepted.complete=true;
        if(c->answer){i.recent_answer=chat_dup(c->answer);assert(result_add_source_answer(&i.accepted,c->prior,c->answer,"fixture",c->proof));}
        Evidence e={0};bool polar=false;bool ok=reading_exp_context_ellipsis(&k,c->b,&i,c->q,&e,&polar);
        bool good=ok&&polar==c->polar&&(c->v?(e.n==1&&chat_equal(e.e[0].value,c->v)&&reading_raw_proof_valid(c->b,&e)):!e.n);
        if(!good)fprintf(stderr,"FAIL %zu: %s -> %s expected %s\n",j+1,c->q,e.n?e.e[0].value:"none",c->v?c->v:"none");
        pass+=good;evidence_free(&e);reading_index_free(&i);
    }
    const char*b="Helena lives in Paris. Nora lives in Tokyo.";
    ReadIndex i={0};i.limited=true;i.recent_question=chat_dup("Where does Helena live?");i.accepted.complete=true;
    static const struct {const char*q;bool v;} scope1[]={
      {"And Nora?",true},{"Nora?",true},{"What about Nora?",true},{"What about Sam?",false},{"Summarize",false},{"Write a letter",false},{"Where?",false}
    };
    size_t sp=0,st=0;
    for(size_t j=0;j<sizeof scope1/sizeof*scope1;j++){st++;sp+=reading_exp_context_scope(&k,b,&i,scope1[j].q)==scope1[j].v;}
    i.recent_answer=chat_dup("Paris");assert(result_add_source_answer(&i.accepted,i.recent_question,"Paris","fixture","Helena lives in Paris."));
    static const struct {const char*q;bool v;} scope2[]={
      {"When?",true},{"What color?",true},{"How old?",true},{"Then what?",true},{"Summarize",false},{"Search the Internet",false}
    };
    for(size_t j=0;j<sizeof scope2/sizeof*scope2;j++){st++;sp+=reading_exp_context_scope(&k,b,&i,scope2[j].q)==scope2[j].v;}
    i.hard_limited=true;st++;sp+=!reading_exp_context_scope(&k,b,&i,"When?");
    reading_index_free(&i);
    printf("context ellipsis %zu/%zu; scope %zu/%zu\n",pass,sizeof cases/sizeof*cases,sp,st);kb_close(&k);return pass==sizeof cases/sizeof*cases&&sp==st?0:1;
}
