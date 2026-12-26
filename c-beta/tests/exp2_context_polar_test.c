/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp2_context_polar(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_context_polar_scope(const Knowledge*,const char*,const ReadIndex*,const char*);
bool reading_raw_proof_valid(const char*,const Evidence*);
typedef struct {const char*b,*prior,*answer,*proof,*q,*v;} Case;
static const Case cases[]={
 {"Mara repaired the radio. Nora repaired the radio.", "Did Mara repair the radio?","yes","Mara repaired the radio.","Did Nora too?","一致"},
 {"Mara repaired the radio. Nora did not repair the radio.", "Did Mara repair the radio?","yes","Mara repaired the radio.","Did Nora?","反証"},
 {"Mara bought a lamp. Nora bought a lamp.", "What did Mara buy?","lamp","Mara bought a lamp.","Did Nora do the same?","一致"},
 {"Mara bought a lamp. Nora bought a book.", "What did Mara buy?","lamp","Mara bought a lamp.","Did Nora do so?",NULL},
 {"Mara worked in Paris. Nora worked in Paris.","Where did Mara work?","Paris","Mara worked in Paris.","Did Nora too?","一致"},
 {"Mara worked on Monday. Nora worked on Monday.","When did Mara work?","Monday","Mara worked on Monday.","Did Nora?","一致"},
 {"Mara was a doctor. Nora was a doctor.","Was Mara a doctor?","yes","Mara was a doctor.","Was Nora?","一致"},
 {"Mara was a doctor. Nora was not a doctor.","Was Mara a doctor?","yes","Mara was a doctor.","Was Nora too?","反証"},
 {"Mara has repaired the radio. Nora has repaired the radio.","Has Mara repaired the radio?","yes","Mara has repaired the radio.","Has Nora?","一致"},
 {"Mara can play the piano. Nora can play the piano.","Can Mara play the piano?","yes","Mara can play the piano.","Can Nora?","一致"},
 {"Mara repaired the radio. Nora repaired the radio.","Who repaired the radio?","Mara","Mara repaired the radio.","Did Nora too?","一致"},
 {"Mara repaired the radio. Nora repaired the radio.","What did Mara repair?","radio","fabricated.","Did Nora too?",NULL},
 {"Mara repaired the radio. Nora repaired the radio.","Did Mara repair the radio?","yes","Mara repaired the radio.","Did Nora repair the radio?",NULL},
 {"Mara repaired the radio. Nora repaired the radio.","Did Mara repair the radio?","yes","Mara repaired the radio.","Where did Nora?",NULL},
 {"Mara repaired the radio. Nora repaired the radio.","Did Mara repair the radio?","yes","Mara repaired the radio.","Did Jules?",NULL},
 {"Mara repaired the radio. Nora repaired the radio.","Did Mara repair the radio?","yes","Mara repaired the radio.","Can Nora?",NULL},
 {"Mara bought a lamp. Nora bought a lamp.","Why did Mara buy a lamp?","she needed it","Mara bought a lamp.","Did Nora too?",NULL},
 {"Mara worked in Paris. Nora worked in Paris.","Where did Mara work?","Paris","Mara worked in Paris.","Did Nora do the same?","一致"},
 {"Mara repaired the radio. Nora repaired the radio.","Did Mara repair the radio?","yes","Mara repaired the radio.","And did Nora also?","一致"},
 {"Mara repaired the radio. Nora repaired the radio.","Did Mara repair the radio?","yes","Mara repaired the radio.","Did Nora too?","一致"},
};
int main(void){
 Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));size_t pass=0;
 for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
  const Case*c=cases+j;ReadIndex i={0};i.limited=true;i.accepted.complete=true;i.recent_question=chat_dup(c->prior);i.recent_answer=chat_dup(c->answer);
  assert(result_add_source_answer(&i.accepted,c->prior,c->answer,"fixture",c->proof));
  Evidence e={0};bool p=false;bool ok=reading_exp2_context_polar(&k,c->b,&i,c->q,&e,&p);
  bool good=ok&&(c->v?(p&&e.n==1&&chat_equal(e.e[0].value,c->v)&&reading_raw_proof_valid(c->b,&e)):!e.n);
  bool scope=reading_exp2_context_polar_scope(&k,c->b,&i,c->q);
  good=good&&(scope==(c->v!=NULL));
  if(!good)fprintf(stderr,"FAIL %zu %s -> %s expected %s (scope %d, polar %d)\n",j+1,c->q,e.n?e.e[0].value:"none",c->v?c->v:"none",scope,p);
  pass+=good;evidence_free(&e);reading_index_free(&i);
 }
 printf("context short polar %zu/%zu\n",pass,sizeof cases/sizeof*cases);kb_close(&k);return pass==sizeof cases/sizeof*cases?0:1;
}
