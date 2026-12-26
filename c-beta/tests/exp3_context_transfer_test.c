/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp3_context_transfer(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_raw_proof_valid(const char*,const Evidence*);
typedef struct {const char*b,*prior,*answer,*proof,*q,*v;}Case;
static const Case cases[]={
 {"Mara gave Jules a lamp.","What did Mara give Jules?","a lamp","Mara gave Jules a lamp.","Who was the recipient?","Jules"},
 {"Mara gave Jules a lamp.","What did Mara give Jules?","a lamp","Mara gave Jules a lamp.","Who received it?","Jules"},
 {"Mara gave Jules a lamp.","What did Mara give Jules?","a lamp","Mara gave Jules a lamp.","Who gave it?","Mara"},
 {"Mara gave a lamp to Jules.","Who did Mara give a lamp to?","Jules","Mara gave a lamp to Jules.","What was the gift?","a lamp"},
 {"A lamp was given to Jules by Mara.","What was given to Jules by Mara?","a lamp","A lamp was given to Jules by Mara.","Who was the giver?","Mara"},
 {"A lamp was given to Jules by Mara.","What was given to Jules by Mara?","a lamp","A lamp was given to Jules by Mara.","Who did it go to?","Jules"},
 {"Mara sold a lamp to Jules.","What did Mara sell to Jules?","a lamp","Mara sold a lamp to Jules.","Who was the buyer?","Jules"},
 {"Mara sold a lamp to Jules.","What did Mara sell to Jules?","a lamp","Mara sold a lamp to Jules.","Who was the seller?","Mara"},
 {"Mara sent a lamp to Jules.","What did Mara send to Jules?","a lamp","Mara sent a lamp to Jules.","Who was the recipient?","Jules"},
 {"Mara sent a lamp to Jules.","What did Mara send to Jules?","a lamp","Mara sent a lamp to Jules.","Who received it?",NULL},
 {"Mara gave a lamp to Jules.","What did Mara give to Jules?","a lamp","invented","Who gave it?",NULL},
 {"Mara did not give a lamp to Jules.","Did Mara give a lamp to Jules?","no","Mara did not give a lamp to Jules.","Who was the recipient?",NULL},
 {"Mara gave a lamp to Jules. Mara gave a lamp to Nora.","What did Mara give?","a lamp","Mara gave a lamp to Jules. Mara gave a lamp to Nora.","Who was the recipient?",NULL},
 {"Mara gave a lamp to Jules.","What did Mara buy?","a lamp","Mara gave a lamp to Jules.","Who was the recipient?",NULL},
};
int main(void){
 Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));size_t pass=0;
 for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
  const Case*c=cases+j;ReadIndex i={0};i.limited=true;i.accepted.complete=true;i.recent_question=chat_dup(c->prior);i.recent_answer=chat_dup(c->answer);assert(result_add_source_answer(&i.accepted,c->prior,c->answer,"fixture",c->proof));
  Evidence e={0};bool p=false;bool ok=reading_exp3_context_transfer(&k,c->b,&i,c->q,&e,&p);
  bool good=ok&&!p&&(c->v?(e.n==1&&chat_equal(e.e[0].value,c->v)&&reading_raw_proof_valid(c->b,&e)):!e.n);
  if(!good)fprintf(stderr,"FAIL %zu %s -> %s expected %s\n",j+1,c->q,e.n?e.e[0].value:"none",c->v?c->v:"none");
  pass+=good;evidence_free(&e);reading_index_free(&i);
 }
 printf("context transfer roles %zu/%zu\n",pass,sizeof cases/sizeof*cases);kb_close(&k);return pass==sizeof cases/sizeof*cases?0:1;
}
