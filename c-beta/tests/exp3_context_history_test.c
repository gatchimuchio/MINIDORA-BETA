/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp3_context_history(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_raw_proof_valid(const char*,const Evidence*);
typedef struct {const char*q,*v;bool polar;} Case;
static const Case cases[]={
 {"Where did the first person work?","Paris",false},{"Where did the second one work?","Rome",false},
 {"Where did the third one work?","London",false},{"Where did the previous person work?","Rome",false},
 {"Where did the earlier one work?","Rome",false},{"Where did the last person work?","London",false},
 {"Did the first one work in Paris?","一致",true},{"Where did the first person work and the second one work?",NULL,false},
 {"Where did Mara work?",NULL,false},{"Write the previous person",NULL,false},
};
int main(void){
 Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));size_t pass=0,total=0;
 const char*b="Mara bought a lamp. Jules bought a book. Nora bought a radio. Mara worked in Paris. Jules worked in Rome. Nora worked in London.";
 for(size_t j=0;j<sizeof cases/sizeof*cases+3;j++){
  ReadIndex i={0};i.limited=true;i.accepted.complete=true;i.recent_question=chat_dup("What did Nora buy?");i.recent_answer=chat_dup("radio");
  assert(result_add_source_answer(&i.accepted,"What did Mara buy?","lamp","fixture","Mara bought a lamp."));
  if(j!=sizeof cases/sizeof*cases)assert(result_add_source_answer(&i.accepted,"What did Jules buy?","book","fixture",j==sizeof cases/sizeof*cases+1?"invented":"Jules bought a book."));
  assert(result_add_source_answer(&i.accepted,"What did Nora buy?","radio","fixture","Nora bought a radio."));
  if(j==sizeof cases/sizeof*cases+2)i.accepted.complete=false;
  const Case c=j<sizeof cases/sizeof*cases?cases[j]:(Case){"Where did the third one work?",NULL,false};
  Evidence e={0};bool p=false;bool ok=reading_exp3_context_history(&k,b,&i,c.q,&e,&p);
  bool good=ok&&p==c.polar&&(c.v?(e.n==1&&chat_equal(e.e[0].value,c.v)&&reading_raw_proof_valid(b,&e)):!e.n);
  if(!good)fprintf(stderr,"FAIL %zu %s -> %s expected %s\n",j+1,c.q,e.n?e.e[0].value:"none",c.v?c.v:"none");
  pass+=good;total++;evidence_free(&e);reading_index_free(&i);
 }
 printf("context historical coordinates %zu/%zu\n",pass,total);kb_close(&k);return pass==total?0:1;
}
