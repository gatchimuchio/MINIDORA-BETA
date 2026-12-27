/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp2_context_choice(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_raw_proof_valid(const char*,const Evidence*);
typedef struct {const char*b,*prior,*answer,*proof,*q,*v;bool polar;} Case;
static const Case cases[]={
 {"Mara is 21 years old. Nora is 24 years old.","Who is older Mara or Nora?","Nora","Nora is 24 years old.","How old is the other one?","21",false},
 {"Mara is 21 years old. Nora is 24 years old.","Who is older, Mara or Nora?","Nora","Nora is 24 years old.","How old is the latter?","24",false},
 {"Mara is 21 years old. Nora is 24 years old.","Who is older, Mara or Nora?","Nora","Nora is 24 years old.","How old is the former?","21",false},
 {"Mara is 21 years old. Nora is 24 years old.","Who is older, Mara or Nora?","Nora","Nora is 24 years old.","How old is the selected person?","24",false},
 {"The lamp is red. The radio is blue.","Which is red the lamp or the radio?","the lamp","The lamp is red.","What color is the other one?","blue",false},
 {"The lamp is red. The radio is blue.","Which is red the lamp or the radio?","the lamp","The lamp is red.","Is the other item blue?","一致",true},
 {"The lamp is red. The radio is not blue.","Which is red the lamp or the radio?","the lamp","The lamp is red.","Is the other object blue?","反証",true},
 {"The lamp is red. The radio is blue.","Which is red the lamp or the radio?","the lamp","The lamp is red.","What color is the first option?","red",false},
 {"The lamp is red. The radio is blue.","Which is red the lamp or the radio?","the lamp","The lamp is red.","What color is the second option?","blue",false},
 {"Mara is 21 years old. Nora is 24 years old. Jules is 18 years old.","Who is older, Mara or Nora or Jules?","Nora","Nora is 24 years old.","How old is the other one?",NULL,false},
 {"Mara is 21 years old. Nora is 24 years old.","Who is older, Mara or Nora?","Jules","Nora is 24 years old.","How old is the other one?",NULL,false},
 {"Mara is 21 years old. Nora is 24 years old.","Who is older, Mara or Nora?","Nora","invented","How old is the other one?",NULL,false},
 {"Mara is 21 years old. Nora is 24 years old.","Who is older, Mara or Nora?","Nora","Nora is 24 years old.","How old is Mara?",NULL,false},
 {"Mara is 21 years old. Nora is 24 years old.","Who is older, Mara or Nora?","Nora","Nora is 24 years old.","Write the other one",NULL,false},
};
int main(void){
 Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));size_t pass=0;
 for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
  const Case*c=cases+j;ReadIndex i={0};i.limited=true;i.accepted.complete=true;i.recent_question=chat_dup(c->prior);i.recent_answer=chat_dup(c->answer);
  assert(result_add_source_answer(&i.accepted,c->prior,c->answer,"fixture",c->proof));Evidence e={0};bool p=false;bool ok=reading_exp2_context_choice(&k,c->b,&i,c->q,&e,&p);
  bool good=ok&&p==c->polar&&(c->v?(e.n==1&&chat_equal(e.e[0].value,c->v)&&reading_raw_proof_valid(c->b,&e)):!e.n);
  if(!good)fprintf(stderr,"FAIL %zu %s -> %s expected %s\n",j+1,c->q,e.n?e.e[0].value:"none",c->v?c->v:"none");
  pass+=good;evidence_free(&e);reading_index_free(&i);
 }
 printf("context choice %zu/%zu\n",pass,sizeof cases/sizeof*cases);kb_close(&k);return pass==sizeof cases/sizeof*cases?0:1;
}
