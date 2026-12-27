/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_EXP4_CTX_TEST_FIXTURE_H
#define MD_EXP4_CTX_TEST_FIXTURE_H
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_raw_proof_valid(const char*,const Evidence*);
typedef bool (*CxFn)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct {
 const char*body,*prior,*answer,*proof,*record_label,*focus,*question,*expected;
 bool polar;
} CxCase;
static inline int cx_test(const char*name,const CxCase*cases,size_t count,CxFn fn){
 Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
 size_t passed=0;
 for(size_t j=0;j<count;j++){
  const CxCase*c=cases+j;ReadIndex i={0};i.accepted.complete=true;i.limited=true;
  i.recent_question=chat_dup(c->prior);if(c->focus)i.question_focus=chat_dup(c->focus);
  if(c->answer&&c->proof){
   assert(result_add_source_answer(&i.accepted,c->record_label?c->record_label:c->prior,c->answer,"fixture",c->proof));
  }
  Evidence e={0};bool p=false;bool ok=fn(&k,c->body,&i,c->question,&e,&p);
  bool good=ok&&(c->expected?(p==c->polar&&e.n==1&&chat_equal(e.e[0].value,c->expected)&&reading_raw_proof_valid(c->body,&e)):!e.n);
  if(!good)fprintf(stderr,"FAIL %s %zu (%s) => %s polar=%d, expected %s\n",name,j+1,c->question,e.n?e.e[0].value:"<abstain>",p,c->expected?c->expected:"<abstain>");
  passed+=good;evidence_free(&e);reading_index_free(&i);
 }
 kb_close(&k);printf("%s %zu/%zu\n",name,passed,count);return passed==count?0:1;
}
#define CASE(B,Q,A,P,F,N,E) {B,Q,A,P,NULL,F,N,E,false}
#define LABEL(B,Q,A,P,L,F,N,E) {B,Q,A,P,L,F,N,E,false}
#define POLAR(B,Q,A,P,F,N,E) {B,Q,A,P,NULL,F,N,E,true}
#endif
