/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp2_context_nominal(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_raw_proof_valid(const char*,const Evidence*);
typedef struct {const char*b,*prior,*answer,*proof,*q,*v;bool polar;}Case;
static const Case cases[]={
 {"Mara bought a lamp. Mara placed the lamp on a shelf.","What did Mara buy?","lamp","Mara bought a lamp.","Where did Mara place that lamp?","a shelf",false},
 {"Mara bought a lamp. Mara placed the lamp on a shelf.","What did Mara buy?","lamp","Mara bought a lamp.","Where did she place that lamp?","a shelf",false},
 {"Mara bought a lamp. Mara repaired the lamp.","What did Mara buy?","lamp","Mara bought a lamp.","Did she repair this lamp?","一致",true},
 {"Mara bought a lamp. Mara did not repair the lamp.","What did Mara buy?","lamp","Mara bought a lamp.","Did she repair that lamp?","反証",true},
 {"Mara bought a lamp. The lamp is red.","What did Mara buy?","lamp","Mara bought a lamp.","What color is that lamp?","red",false},
 {"Mara bought the red lamp. The red lamp is new.","What did Mara buy?","the red lamp","Mara bought the red lamp.","Is that red lamp new?","一致",true},
 {"Mara met Jules. Jules worked in Paris.","Who did Mara meet?","Jules","Mara met Jules.","Where did that person work?","Paris",false},
 {"Mara bought a lamp. Mara repaired the lamp.","What did Mara buy?","lamp","Mara bought a lamp.","Did she repair this radio?",NULL,false},
 {"Mara bought a lamp. Mara repaired the lamp.","What did Mara buy?","lamp","Mara bought a lamp.","Did she repair those lamps?",NULL,false},
 {"Mara bought a lamp. Mara repaired the lamp.","What did Mara buy?","lamp","Mara bought a lamp.","Did she repair this red lamp?",NULL,false},
 {"Mara bought a lamp. Mara repaired the lamp.","What did Mara buy?","lamp","invented","Did she repair this lamp?",NULL,false},
 {"Mara bought a lamp. Mara repaired the lamp.","What did Mara buy?","lamp","Mara bought a lamp.","Did she repair the lamp?",NULL,false},
 {"Mara bought a lamp. Mara repaired the lamp.","What did Mara buy?","lamp","Mara bought a lamp.","Did she repair that lamp with this tool?",NULL,false},
 {"Mara bought a lamp. Mara repaired the lamp.","What did Mara buy?","lamp","Mara bought a lamp.","Repair that lamp",NULL,false},
};
int main(void){
 Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));size_t pass=0;
 for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
  const Case*c=cases+j;ReadIndex i={0};i.limited=true;i.accepted.complete=true;i.recent_question=chat_dup(c->prior);i.recent_answer=chat_dup(c->answer);
  assert(result_add_source_answer(&i.accepted,c->prior,c->answer,"fixture",c->proof));Evidence e={0};bool p=false;bool ok=reading_exp2_context_nominal(&k,c->b,&i,c->q,&e,&p);
  bool good=ok&&p==c->polar&&(c->v?(e.n==1&&chat_equal(e.e[0].value,c->v)&&reading_raw_proof_valid(c->b,&e)):!e.n);
  if(!good)fprintf(stderr,"FAIL %zu %s -> %s expected %s\n",j+1,c->q,e.n?e.e[0].value:"none",c->v?c->v:"none");
  pass+=good;evidence_free(&e);reading_index_free(&i);
 }
 printf("context nominal referent %zu/%zu\n",pass,sizeof cases/sizeof*cases);kb_close(&k);return pass==sizeof cases/sizeof*cases?0:1;
}
