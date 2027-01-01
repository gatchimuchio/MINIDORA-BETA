/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_discourse_private.h"
/* Only an adopted answer and its original, uniquely situated evidence
 * can act as a discourse pointer. A repeated question or invented answer
 * does not create an event. */
static const ResultItem*ud_prior(const UdDoc*d){
 const ReadIndex*i=d->index;if(!i||!i->accepted.complete||!i->recent_question||!i->recent_answer)return NULL;
 const ResultItem*got=NULL;
 for(size_t j=0;j<i->accepted.n;j++){
  const ResultItem*x=i->accepted.items+j;
  if(x->kind!=RESULT_SOURCE_ANSWER||!x->supplied||!x->subject||!x->value||!x->document||
    !chat_equal(x->subject,i->recent_question)||!hm_same(x->value,i->recent_answer)||!hm_source_valid(d->body,x->document))continue;
  if(got&&!chat_equal(got->document,x->document))return NULL;
  got=x;
 }
 return got;
}
size_t ud_history_anchor(const UdDoc*d){
 const ResultItem*r=ud_prior(d);if(!r)return UD_NO;
 NDSpan proof=ud_str(r->document);if(!ud_span(proof)||strchr(r->document,'\n'))return UD_NO;
 size_t hit=UD_NO;
 for(size_t j=0;j<d->n;j++){
  const UdUnit*u=d->v+j;
  if(!u->safe||!ud_has(u->raw,proof))continue;
  if(hit!=UD_NO)return UD_NO;
  hit=j;
 }
 return hit;
}
/* Reference-answer projection for a subsequent explicit source quotation
 * request. Do not copy the previous answer when the question asks a
 * different role or when the accepted proof is outside the active source. */
bool ud_history(const UdDoc*d,const char*q,UdResult*r){
 static const char*const queries[]={"which sentence shows that","what sentence supports that","what evidence supports that",
 "which sentence supports your answer","what was the evidence for that answer","what in the text shows this",
 "what does the text say about that","qué frase demuestra eso","quelle phrase le montre","welcher satz belegt das",
 "その根拠となる文は何",NULL};
 bool owned=false;
 for(size_t i=0;queries[i];i++)if(ud_exact(ud_str(q),ud_str(queries[i])))owned=true;
 if(!owned)return true;
 size_t at=ud_history_anchor(d);if(at==UD_NO)return true;
 char*v=nd_slice(d->v[at].raw);
 if(!v)return false;
 bool ok=ud_offer(r,d,v,v,"採用根拠の再射影",false);free(v);return ok;
}
