/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp3_context_event(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_raw_proof_valid(const char*,const Evidence*);
typedef struct {const char*b,*prior,*answer,*proof,*q,*v;}Case;
static const Case cases[]={
 {"Mara bought a lamp in order to read the book.","What did Mara buy?","a lamp","Mara bought a lamp in order to read the book.","What was the purpose of that action?","to read the book"},
 {"Mara bought a lamp to read the book.","What did Mara buy?","a lamp","Mara bought a lamp to read the book.","What was the purpose of that action?","to read the book"},
 {"Mara bought a lamp because the room was dark.","What did Mara buy?","a lamp","Mara bought a lamp because the room was dark.","What was the purpose of that action?",NULL},
 {"Mara bought a lamp.","What did Mara buy?","a lamp","Mara bought a lamp.","Who did that?","Mara"},
 {"Mara bought a lamp because the room was dark.","What did Mara buy?","a lamp","Mara bought a lamp because the room was dark.","What was the reason for that action?","the room was dark"},
 {"Mara bought a lamp on Monday.","What did Mara buy?","a lamp","Mara bought a lamp on Monday.","At what time did that happen?","Monday"},
 {"Mara bought a lamp in Paris.","What did Mara buy?","a lamp","Mara bought a lamp in Paris.","What was the location of that action?","Paris"},
 {"Mara repaired a lamp with a screwdriver.","What did Mara repair?","a lamp","Mara repaired a lamp with a screwdriver.","By what means did that happen?","a screwdriver"},
 {"Mara bought a lamp in Paris.","What did Mara buy?","a lamp","Mara bought a lamp in Paris.","Who performed that action?","Mara"},
 {"Mara bought a lamp in Paris.","Where did Mara buy a lamp?","Paris","Mara bought a lamp in Paris.","What was the object of that action?","a lamp"},
 {"Mara bought a lamp in Paris.","Did Mara buy a lamp?","yes","Mara bought a lamp in Paris.","What was the place of that event?","Paris"},
 {"Mara bought a lamp on Monday. Mara bought a lamp on Tuesday.","Where did Mara buy a lamp?","Paris","Mara bought a lamp on Monday.","At what time did that happen?",NULL},
 {"Mara bought a lamp on Monday. Mara bought a lamp on Tuesday.","What did Mara buy?","a lamp","Mara bought a lamp on Monday.","At what time did that happen?","Monday"},
 {"Mara did not buy a lamp.","Did Mara buy a lamp?","no","Mara did not buy a lamp.","Who performed that action?",NULL},
 {"Mara bought a lamp on Monday.","What did Mara buy?","a lamp","invented","At what time did that happen?",NULL},
 {"Mara bought a lamp on Monday.","What did Mara buy?","a lamp","Mara bought a lamp on Monday.","What was the time of the sale?",NULL},
};
int main(void){
 Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));size_t pass=0;
 for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
  const Case*c=cases+j;ReadIndex i={0};i.limited=true;i.accepted.complete=true;i.recent_question=chat_dup(c->prior);i.recent_answer=chat_dup(c->answer);assert(result_add_source_answer(&i.accepted,c->prior,c->answer,"fixture",c->proof));
  Evidence e={0};bool p=false;bool ok=reading_exp3_context_event(&k,c->b,&i,c->q,&e,&p);
  bool good=ok&&!p&&(c->v?(e.n==1&&chat_equal(e.e[0].value,c->v)&&reading_raw_proof_valid(c->b,&e)):!e.n);
  if(!good)fprintf(stderr,"FAIL %zu %s -> %s expected %s\n",j+1,c->q,e.n?e.e[0].value:"none",c->v?c->v:"none");
  pass+=good;evidence_free(&e);reading_index_free(&i);
 }
 printf("context event coordinate %zu/%zu\n",pass,sizeof cases/sizeof*cases);kb_close(&k);return pass==sizeof cases/sizeof*cases?0:1;
}
