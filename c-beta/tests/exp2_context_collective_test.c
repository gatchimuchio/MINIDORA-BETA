/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp2_context_collective(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_raw_proof_valid(const char*,const Evidence*);
typedef struct {const char*b,*prior,*answer,*proof,*q,*v;bool polar;} Case;
static const Case cases[]={
 {"Mara met Jules in Paris.","Who did Mara meet?","Jules","Mara met Jules in Paris.","Where did they meet?","Paris",false},
 {"Mara met Jules in Paris.","Who met Jules?","Mara","Mara met Jules in Paris.","Where did they meet?","Paris",false},
 {"Mara met Jules on Monday.","Who did Mara meet?","Jules","Mara met Jules on Monday.","When did they meet?","Monday",false},
 {"Mara traveled with Jules to Paris.","Who did Mara travel with?","Jules","Mara traveled with Jules to Paris.","Where did they travel together?","Paris",false},
 {"Mara met Jules in Paris.","Who did Mara meet?","Jules","Mara met Jules in Paris.","Did they meet in Paris?","一致",true},
 {"Mara met Jules in Paris.","Who did Mara meet?","Jules","Mara met Jules in Paris.","Did they meet each other?","一致",true},
 {"Mara met Jules in Paris.","Who did Mara meet?","Jules","Mara met Jules in Paris.","And where did they meet?","Paris",false},
 {"Mara met Jules in Paris. Mara worked in Paris.","Who did Mara meet?","Jules","Mara met Jules in Paris.","Where did they work?",NULL,false},
 {"Mara gave Jules a book in Paris.","Who did Mara give a book to?","Jules","Mara gave Jules a book in Paris.","Where did they meet?",NULL,false},
 {"Mara met Jules in Paris.","Who did Mara meet?","Jules","invented","Where did they meet?",NULL,false},
 {"Mara met Jules in Paris.","Who did Mara meet?","Jules","Mara met Jules in Paris.","Where did she meet him?",NULL,false},
 {"Mara met Jules in Paris.","What did Mara meet?","Jules","Mara met Jules in Paris.","Where did they meet?",NULL,false},
};
int main(void){
 Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));size_t pass=0;
 for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
  const Case*c=cases+j;ReadIndex i={0};i.limited=true;i.accepted.complete=true;i.recent_question=chat_dup(c->prior);i.recent_answer=chat_dup(c->answer);
  assert(result_add_source_answer(&i.accepted,c->prior,c->answer,"fixture",c->proof));Evidence e={0};bool p=false;bool ok=reading_exp2_context_collective(&k,c->b,&i,c->q,&e,&p);
  bool good=ok&&p==c->polar&&(c->v?(e.n==1&&chat_equal(e.e[0].value,c->v)&&reading_raw_proof_valid(c->b,&e)):!e.n);
  if(!good)fprintf(stderr,"FAIL %zu %s -> %s expected %s\n",j+1,c->q,e.n?e.e[0].value:"none",c->v?c->v:"none");
  pass+=good;evidence_free(&e);reading_index_free(&i);
 }
 printf("context reciprocal group %zu/%zu\n",pass,sizeof cases/sizeof*cases);kb_close(&k);return pass==sizeof cases/sizeof*cases?0:1;
}
