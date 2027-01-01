/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_discourse_private.h"
/* Temporary local graphs are observations of one exact source coordinate,
 * never global facts. The exact original sentence remains the final proof. */
bool ud_local_query(const UdDoc*d,NDSpan span,const char*q,Evidence*e,bool*p,bool*c){
 char*b=nd_slice(span);if(!b)return false;
 DocGraph*g=NULL;HmGraph m={.body=b};HmRequests requests={0};
 bool ok=doc_graph_build_observed(d->k,b,&g);
 if(ok&&g)ok=hm_observe_docgraph(g,&m);
 if(ok&&!m.limited)ok=hm_retrieval_requests(d->k,q,&requests);
 if(ok&&!requests.n)ok=hm_request_docgraph(d->k,g,q,&requests);
 if(ok&&!requests.limited&&!m.limited)ok=hm_nominal_requests(d->k,&requests)&&hm_project_requests(d->k,&m,&requests,e,p,c);
 if(ok&&e->n==1&&!hm_source_valid(b,e->e[0].document)){evidence_free(e);*p=false;}
 hm_requests_free(&requests);hm_graph_free(&m);doc_graph_free(g);free(b);
 return ok;
}
bool ud_polar_anchor(const UdDoc*d,size_t i,const char*q,bool*match){
 *match=false;if(i>=d->n||!d->v[i].safe||!nd_polar(q)||nd_reference(q))return true;
 Evidence e={0};bool p=false,c=false;
 bool ok=ud_local_query(d,(NDSpan){d->v[i].content.a,d->v[i].raw.z},q,&e,&p,&c);
 if(ok&&e.n==1&&p&&!c&&chat_equal(e.e[0].value,"一致"))*match=true;
 evidence_free(&e);return ok;
}
bool ud_project_units(UdResult*r,const UdDoc*d,size_t a,size_t b,const char*q,UdRelation rel){
 if(a>=d->n||b>=d->n||a==b||!d->v[a].safe||!d->v[b].safe)return true;
 Evidence e={0};bool p=false,c=false;
 bool ok=ud_local_query(d,(NDSpan){d->v[b].content.a,d->v[b].raw.z},q,&e,&p,&c);
 if(ok&&e.n==1&&!c){
  ChatBuf proof={0};ok=ud_join(&proof,d->v[a<b?a:b].raw)&&ud_join(&proof,d->v[a<b?b:a].raw);
  if(ok)ok=ud_offer(r,d,e.e[0].value,proof.s,ud_relation_name(rel),p);
  free(proof.s);
 }else if(ok&&c)r->conflict=true;
 evidence_free(&e);return ok;
}
