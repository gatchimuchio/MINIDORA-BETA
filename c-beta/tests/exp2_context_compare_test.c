/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp2_context_compare(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_raw_proof_valid(const char*,const Evidence*);
typedef struct{const char*b,*prior,*answer,*proof,*q,*v;bool polar;}Case;
static const Case cases[]={
 {"Mara is 21 years old. Nora is 24 years old.","How old is Mara?","21","Mara is 21 years old.","Is Nora older?","一致",true},
 {"Mara is 21 years old. Nora is 24 years old.","How old is Mara?","21","Mara is 21 years old.","Is Nora younger?","反証",true},
 {"Mara is 21 years old. Nora is 24 years old.","How old is Mara?","21","Mara is 21 years old.","How much older is Nora?","3 years",false},
 {"Mara is 21 years old. Nora is 21 years old.","How old is Mara?","21","Mara is 21 years old.","Is Nora older?","反証",true},
 {"Mara was 21 years old. Nora was 24 years old.","How old was Mara?","21","Mara was 21 years old.","Was Nora older than her?","一致",true},
 {"Mara is 21 years old. Nora is 24 years old.","What is the age of Mara?","21","Mara is 21 years old.","And is Nora older?","一致",true},
 {"The tower is 40 meters tall. The bridge is 35 meters tall.","How tall is the tower?","40 meters","The tower is 40 meters tall.","Is the bridge shorter?","一致",true},
 {"The tower is 40 meters tall. The bridge is 35 meters tall.","How tall is the tower?","40 meters","The tower is 40 meters tall.","How much shorter is the bridge?","5 m",false},
 {"The first road is 40 meters long. The second road is 35 meters long.","How long is the first road?","40 meters","The first road is 40 meters long.","Is the second road shorter?","一致",true},
 {"The first road is 40 meters long. The second road is 35 meters long.","How long is the first road?","40 meters","The first road is 40 meters long.","How much shorter is the second road?","5 m",false},
 {"The box weighs 4 kilograms. The bag weighs 5 kilograms.","How much does the box weigh?","4 kilograms","The box weighs 4 kilograms.","Is the bag heavier?","一致",true},
 {"Mara is older than Jules. Nora is older than Mara.","Who is older Mara or Jules?","Mara","Mara is older than Jules.","Is Nora older?","一致",true},
 {"Mara is richer than Jules. Nora is richer than Mara.","How rich is Mara?","","","Is Nora richer?","一致",true},
 {"The first coat is more expensive than the second coat. The third coat is more expensive than the first coat.","How expensive is the first coat?","","","Is the third coat more expensive?","一致",true},
 {"Mara is 21 years old. Nora is 24 years old.","How old is Mara?","21","Mara is 21 years old.","Is Nora taller?",NULL,false},
 {"Mara is 21 years old. Nora is 24 years old.","How old is Mara?","21","Mara is 21 years old.","Was Nora older?",NULL,false},
 {"Mara is 21 years old. Nora is 24 months old.","How old is Mara?","21","Mara is 21 years old.","Is Nora older?",NULL,false},
 {"Mara is 21 years old. Nora is 24 years old. Nora is 19 years old.","How old is Mara?","21","Mara is 21 years old.","Is Nora older?",NULL,false},
 {"Mara is 21 years old. Nora is 24 years old.","How old is Mara?","21","Mara is 21 years old.","Is Mara older?",NULL,false},
 {"Mara is 21 years old. Nora is 24 years old.","How old is Mara?","21","invented","Is Nora older?",NULL,false},
 {"Mara is 21 years old. Nora is 24 years old.","What did Mara buy?","21","Mara is 21 years old.","Is Nora older?",NULL,false},
 {"Mara is older than Jules. Nora is older than Mara.","Is Mara older than Jules?","yes","Mara is older than Jules.","Is Nora older?",NULL,false},
 {"Mara is 21 years old. Nora is 24 years old.","How old is Mara?","21","Mara is 21 years old.","Is Nora older than Jules?",NULL,false},
 {"Mara is 21 years old. Nora is 24 years old.","How old is Mara?","21","Mara is 21 years old.","Is Jules older?",NULL,false},
 {"The tower is 40 meters tall. The bridge is 35 meters tall.","How short is the tower?","40 meters","The tower is 40 meters tall.","Is the bridge shorter?",NULL,false},
};
int main(void){
 Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));size_t pass=0;
 for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
  const Case*c=cases+j;ReadIndex i={0};i.limited=true;i.accepted.complete=true;i.recent_question=chat_dup(c->prior);i.recent_answer=chat_dup(c->answer);
  if(*c->answer)assert(result_add_source_answer(&i.accepted,c->prior,c->answer,"fixture",c->proof));
  Evidence e={0};bool p=false;bool ok=reading_exp2_context_compare(&k,c->b,&i,c->q,&e,&p);
  bool good=ok&&p==c->polar&&(c->v?(e.n==1&&chat_equal(e.e[0].value,c->v)&&reading_raw_proof_valid(c->b,&e)):!e.n);
  if(!good)fprintf(stderr,"FAIL %zu %s -> %s expected %s\n",j+1,c->q,e.n?e.e[0].value:"none",c->v?c->v:"none");
  pass+=good;evidence_free(&e);reading_index_free(&i);
 }
 printf("context comparison %zu/%zu\n",pass,sizeof cases/sizeof*cases);kb_close(&k);return pass==sizeof cases/sizeof*cases?0:1;
}
