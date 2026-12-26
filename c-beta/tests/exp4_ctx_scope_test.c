/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp4_ctx_scope(const Knowledge*,const char*,const ReadIndex*,const char*);
typedef struct{const char*b,*prior,*answer,*proof,*focus,*q;bool accept,hard;} ScopeCase;
static const ScopeCase cases[]={
 {"Mara bought a lamp on Monday.","What did Mara do?","bought a lamp","Mara bought a lamp on Monday.",NULL,"When",true,false},
 {"Mara bought a lamp on Monday.","What did Mara do?","bought a lamp","Mara bought a lamp on Monday.",NULL,"When?",false,true},
 {"Mara bought a lamp on Monday.","What did Mara do?","bought a lamp","Mara bought a lamp on Monday.",NULL,"Generate a poem",false,false},
 {"Mara bought a lamp on Monday.","What did Mara do?","bought a lamp","invented",NULL,"When",false,false},
 {"Mara bought a lamp on Monday. Mara bought a vase on Tuesday.","What did Mara buy on Monday?","a lamp","Mara bought a lamp on Monday.",NULL,"And on Tuesday",true,false},
 {"Mara bought a lamp on Monday. Mara bought a vase on Tuesday.","What did Mara buy on Monday?","a lamp","Mara bought a lamp on Monday.",NULL,"And on Wednesday",false,false},
 {"Mara bought a lamp in Paris.","What did Mara buy?","a lamp","Mara bought a lamp in Paris.",NULL,"Was that in Paris",true,false},
 {"Mara bought a lamp. Then Mara opened the door.","What did Mara buy?","a lamp","Mara bought a lamp.",NULL,"What happened next",true,false},
 {"Mara bought a lamp. Mara opened the door.","What did Mara buy?","a lamp","Mara bought a lamp.",NULL,"What happened next",false,false},
 {"Mara said, \"Close the gate.\"","What did Mara say?","Close the gate.","Mara said, \"Close the gate.\"",NULL,"Who said that",true,false},
 {"Mara lived in Paris. Mara bought a lamp.","Where did she live?",NULL,NULL,"Mara","What did she buy",true,false},
 {"Mara lived in Paris. Mara bought a lamp.","Where did she live?",NULL,NULL,"Missing","What did she buy",false,false},
};
int main(void){
 Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));size_t pass=0;
 for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
  const ScopeCase*c=cases+j;ReadIndex i={0};i.accepted.complete=true;i.limited=true;i.hard_limited=c->hard;i.recent_question=chat_dup(c->prior);
  if(c->focus)i.question_focus=chat_dup(c->focus);
  if(c->answer)assert(result_add_source_answer(&i.accepted,c->prior,c->answer,"fixture",c->proof));
  bool actual=reading_exp4_ctx_scope(&k,c->b,&i,c->q);
  if(actual!=c->accept)fprintf(stderr,"FAIL scope %zu %s actual %d expected %d\n",j+1,c->q,actual,c->accept);
  pass+=actual==c->accept;reading_index_free(&i);
 }
 kb_close(&k);printf("context scope %zu/%zu\n",pass,sizeof cases/sizeof*cases);return pass==sizeof cases/sizeof*cases?0:1;
}
