/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_discourse_private.h"
bool reading_u_discourse_status(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*polar,bool*recognized,bool*conflict){
 if(!k||!b||!q||!e||e->n||!polar||!recognized||!conflict)return false;
 *polar=*recognized=*conflict=false;
 if((i&&i->hard_limited)||strlen(q)>CHAT_QUERY_MAX||!chat_utf8(q))return true;
 UdDoc d={0};UdResult r={0};UdQuery query={0};
 bool ok=ud_build(&d,k,b,i),graph_owned=false;
 if(ok)ok=ud_named_graph(&d,q,&r,&graph_owned);
 if(ok&&!graph_owned&&d.n>1){
  ok=ud_paths(&d,q,&r)&&ud_conditions(&d,q,&r);
  if(ok&&!r.conflict&&!r.value&&ud_query(ud_str(q),&query))ok=ud_edges(&d,&query,&r)&&ud_sequence(&d,&query,&r)&&ud_temporal(&d,&query,&r);
  if(ok&&!r.conflict)ok=ud_context(&d,q,&r)&&ud_correction(&d,q,&r);
  if(ok&&!r.conflict&&!r.value)ok=ud_identity(&d,q,&r);
  if(ok&&!r.conflict&&!r.value)ok=ud_description(&d,q,&r);
  if(ok&&!r.conflict&&!r.value)ok=ud_referents(&d,q,&r);
 }
 if(ok&&!graph_owned&&!r.conflict&&!r.value)ok=ud_history(&d,q,&r);
 if(ok&&r.conflict)*recognized=*conflict=true;
 else if(ok&&r.value){
  ChatBuf origin={0};ok=cb_fmt(&origin,"提示資料（談話関係：%s）",r.kind);
  if(ok)ok=evidence_add(e,r.value,origin.s,r.proof,"universal-discourse-v1");
  if(ok){*recognized=true;*polar=r.polar;}
  free(origin.s);
 }
 free(r.value);free(r.proof);ud_free(&d);return ok;
}

/* Observe explicit conditional ownership independently of other discourse
 * providers, so a missing antecedent is not converted to a different role. */
bool reading_u_condition_status(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*polar,bool*owned,bool*conflict){
 if(!k||!b||!q||!e||e->n||!polar||!owned||!conflict)return false;
 *polar=*owned=*conflict=false;
 if(strlen(q)>CHAT_QUERY_MAX||!chat_utf8(q)||!ud_condition_request(q))return true;
 UdDoc d={0};UdResult r={0};
 bool ok=ud_build(&d,k,b,i);
 if(ok)ok=ud_conditions_owned(&d,q,&r,owned);
 if(ok&&*owned){
  *conflict=r.conflict;
  if(!r.conflict&&r.value&&!(i&&i->hard_limited)){
   ChatBuf origin={0};ok=cb_fmt(&origin,"提示資料（談話関係：%s）",r.kind);
   if(ok)ok=evidence_add(e,r.value,origin.s,r.proof,"universal-discourse-v1");
   if(ok)*polar=r.polar;
   free(origin.s);
  }
 }
 free(r.value);free(r.proof);ud_free(&d);return ok;
}
