/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_meaning.h"
bool reading_next_discourse_scope(const char*);

/* Source observation is immutable across requests and owned by ReadIndex. */
static bool source_graph(const Knowledge*k,const char*body,ReadIndex*i,const EventGraph*events){
    if(i->meaning&&!strcmp(i->meaning->body,body))return true;
    if(i->meaning){hm_graph_free(i->meaning);free(i->meaning);i->meaning=NULL;}
    if(!i->graph)return true;
    HmGraph*g=calloc(1,sizeof*g);
    if(!g)return false;
    g->source_owner=chat_dup(body);g->body=g->source_owner;
    bool alternate=doc_graph_source_limited(i->graph);
    if(!alternate)for(const char*p=body;*p;p++){
        if(*p=='.'&&lang_nonterminal_period(body,p)){alternate=true;break;}
    }
    /* Another observation of the same immutable source, not a generated
       new document. */
    bool ok=g->body&&hm_observe_docgraph(i->graph,g);
    if(ok&&alternate&&!i->extended_graph)ok=doc_graph_build_extended(k,body,&i->extended_graph);
    if(ok&&i->extended_graph)ok=hm_observe_docgraph(i->extended_graph,g);
    ok=ok&&hm_observe_index(k,i,g)&&hm_observe_events(k,events,i,g)&&hm_observe_causal(k,body,g)
        &&hm_observe_reports(k,body,g)
        &&hm_expand_nominals(k,g)&&hm_expand_relations(k,g);
    if(!ok){hm_graph_free(g);free(g);return false;}
    i->meaning=g;return true;
}
typedef bool(*HmSurfaceOp)(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
static bool surface_operations(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar,bool*conflict){
    static const HmSurfaceOp ops[]={hm_quantity_surface_project,hm_compare_surface_project,hm_causal_project,hm_logic_project};
    bool ok=true,seen=false;
    for(size_t j=0;j<sizeof ops/sizeof *ops&&ok;j++){
        Evidence e={0};bool p=false;ok=ops[j](k,g,q,&e,&p);
        if(ok&&e.n){
            if(seen&&p!=*polar){*conflict=true;evidence_free(out);evidence_free(&e);return true;}
            *polar=p;seen=true;
            for(size_t i=0;i<e.n&&ok;i++){
                const MdDecisionEvidence*x=e.e+i;bool duplicate=false;
                for(size_t n=0;n<out->n;n++)if(chat_equal(x->value,out->e[n].value))duplicate=true;
                if(duplicate)continue;
                if(out->n==CHAT_EVIDENCE_MAX){*conflict=true;evidence_free(out);evidence_free(&e);return true;}
                ok=evidence_add(out,x->value,x->origin,x->document,x->version);
            }
        }
        evidence_free(&e);
    }
    if(ok&&out->n>1)*conflict=true;
    return ok;
}
bool hm_reading_query(const Knowledge*k,const char*body,ReadIndex*i,const EventGraph*events,const char*q,Evidence*out,bool*polar,bool*conflict){
    if(!k||!body||!i||!q||!out||out->n||!polar||!conflict)return false;
    *polar=*conflict=false;
    if(i->hard_limited||strlen(body)>CHAT_DOCUMENT_MAX||strlen(q)>CHAT_TEXT_MAX||reading_next_discourse_scope(q))return true;
    if(!source_graph(k,body,i,events))return false;
    if(!i->meaning)return true;
    HmRequests r={0};
    /* Preserve the original question; contextual hypotheses supplement it. */
    bool ok=hm_request_docgraph(k,i->graph,q,&r)
        &&hm_context_requests(k,i,i->meaning,i->graph,q,&r)
        &&hm_nominal_requests(k,&r)
        &&hm_project_requests(k,i->meaning,&r,out,polar,conflict);
    if(ok&&!out->n&&!*conflict&&!r.limited)ok=surface_operations(k,i->meaning,q,out,polar,conflict);
    hm_requests_free(&r);return ok;
}
