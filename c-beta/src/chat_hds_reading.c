/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_meaning.h"
#include "chat_hds_catalog.h"
#include "chat_hds_valency.h"
bool reading_next_discourse_scope(const char*);

/* Candidate interpretation is not dialogue state until the unchanged
   decision engine actually adopts its answer. Store the source proof
   together with the interpreted operation, not a rewritten question. */
static void state_free(HmContextState*s){
    if(!s)return;
    hm_requests_free(&s->requests);
    free(s->question);free(s->answer);free(s->proof);free(s->valency_question);free(s->valency_answer);free(s);
}
void hm_reading_state_clear(ReadIndex*i){
    state_free(i->meaning_pending);state_free(i->meaning_recent);
    i->meaning_pending=i->meaning_recent=NULL;
}
bool hm_reading_bound(const ReadIndex*i){
    if(!i||!i->meaning_recent||!i->meaning_pending||!i->meaning_pending->requests.n)return false;
    for(size_t j=0;j<i->meaning_pending->requests.n;j++)
        if(!i->meaning_pending->requests.v[j].event_bound)return false;
    return true;
}
static const char* adjunct_value(const char*v,int role){
    static const struct {const char*p;int role;} prep[]={
        {"at ",HM_TIME},{"on ",HM_TIME},{"in ",HM_TIME},{"during ",HM_TIME},
        {"in ",HM_PLACE},{"at ",HM_PLACE},{"on ",HM_PLACE},{"near ",HM_PLACE},
        {"from ",HM_ORIGIN},{"to ",HM_DESTINATION},{"into ",HM_DESTINATION}
    };
    for(size_t j=0;j<sizeof prep/sizeof *prep;j++)
        if(prep[j].role==role&&!strncmp(v,prep[j].p,strlen(prep[j].p)))return v+strlen(prep[j].p);
    return v;
}
static const char*role_content(const char*v,HmRole role){
    if(!v)return NULL;
    if(role==HM_INSTRUMENT||role==HM_MANNER){
        if(!strncmp(v,"with ",5))return v+5;
        if(!strncmp(v,"by ",3))return v+3;
    }
    if(role==HM_RECIPIENT){
        if(!strncmp(v,"to ",3))return v+3;
        if(!strncmp(v,"for ",4))return v+4;
    }
    return adjunct_value(v,(int)role);
}
static bool literal_reference(const char*s,HmRole r){
    s=role_content(s,r);if(!s)return false;
    static const char*const v[]={"he","she","it","they","him","her","them","there","this","that",NULL};
    for(size_t j=0;v[j];j++)if(chat_equal(s,v[j]))return true;
    return false;
}
/* A clause projected at an exact original region is an independent role
   observation. Refute old spans only on a verified requested coordinate. */
static bool correction_prefix(const char*a,const char*b,size_t n){
    for(size_t j=0;j<n;j++)if(tolower((unsigned char)a[j])!=tolower((unsigned char)b[j]))return false;
    return true;
}
static bool correction_action(const char*a,const char*b){
    if(!a||!b)return false;
    if(hm_same(a,b))return true;
    /* Old projection may have omitted the aspect auxiliary. */
    const char*z=strchr(b,' ');
    return z&&hm_same(a,z+1);
}
static bool source_role_correction(const HmGraph*g,const HmContextState*s,const HmFrame*f,int ask,const char*old){
    if(!f->projection||!f->source_positioned)return false;
    bool bound=false;
    for(size_t j=0;j<s->requests.n;j++){
        const HmRequest*q=s->requests.v+j;const HmFrame*x=&q->frame;
        if(q->ask!=ask||q->polar||q->open||q->count||q->measure||q->edge_query||!x->predicate||
           !chat_equal(x->predicate,f->predicate)||x->scope!=f->scope||
           (x->tense!=HM_TENSE_ANY&&x->tense!=f->tense)||(x->aspect&~HM_PASSIVE)!=(f->aspect&~HM_PASSIVE))continue;
        bool same=true;
        for(size_t h=0;h<HM_ROLES;h++)if((int)h!=ask&&x->role[h]&&!hm_same(x->role[h],f->role[h]))same=false;
        if(same)bound=true;
    }
    if(!bound)return false;
    for(size_t r=0;r<HM_ROLES;r++)if((int)r!=ask&&f->role[r]&&!literal_reference(f->role[r],(HmRole)r)&&
        hm_same(role_content(f->role[r],(HmRole)r),old))return true;
    for(size_t j=0;j<g->n;j++){
        const HmFrame*x=g->v+j;
        if(x==f||x->scope!=HM_ASSERT||x->negative||x->speech||x->qualifier||x->relation!=HM_PREDICATE||
           !x->source_positioned||x->source_offset!=f->source_offset||strcmp(x->source,f->source)||
           chat_equal(f->predicate,x->predicate)||!hm_same(f->role[HM_SUBJECT],x->role[HM_SUBJECT]))continue;
        if(correction_action(old,x->action)||(x->role[ask]&&hm_same(role_content(x->role[ask],(HmRole)ask),old)))return true;
        /* The old answer crossed the object/matrix-verb boundary. */
        if(ask==HM_OBJECT&&f->role[ask]&&x->action){
            const char*v=f->role[ask];if(!strncmp(v,"the ",4))v+=4;
            size_t n=strlen(v),tail=strlen(old)>n?strlen(old+n+1):0;
            if(tail&&old[n]==' '&&correction_prefix(v,old,n)&&strlen(x->action)>=tail&&
               correction_prefix(old+n+1,x->action,tail)&&(!x->action[tail]||isspace((unsigned char)x->action[tail])))return true;
        }
    }
    return false;
}
/* Replace a compatibility answer only on a positive role correction
   proof. The original referent and the incorrect other role must both
   belong to the same independently verified source event. */
bool hm_reference_correction(const ReadIndex*i,const Evidence*e,bool polar,bool conflict,const char*old){
    if(!i||!i->meaning||!i->meaning_pending||!old||!e||e->n!=1||polar||conflict||
       hm_same(old,e->e[0].value))return false;
    const HmContextState*s=i->meaning_pending;const HmGraph*g=i->meaning;
    if(!s->requests.n||s->requests.limited)return false;
    int ask=s->requests.v[0].ask;
    if(ask<0||ask>=HM_ROLES)return false;
    for(size_t j=0;j<s->requests.n;j++){
        const HmRequest*q=s->requests.v+j;
        if(q->ask!=ask||q->polar||q->open||q->measure||q->count||q->edge_query)return false;
    }
    for(size_t j=0;j<g->n;j++){
        const HmFrame*f=g->v+j;
        if(f->relation!=HM_PREDICATE||f->scope!=HM_ASSERT||f->negative||f->speech||
           !f->projection||!f->source_positioned||f->qualifier||!f->role[ask]||
           !hm_same(role_content(f->role[ask],(HmRole)ask),role_content(e->e[0].value,(HmRole)ask))||
           !hm_source_valid(e->e[0].document,f->source))continue;
        if(source_role_correction(g,s,f,ask,old))return true;
        if(!f->derived||f->parent[0]>=j||f->parent[1]>=j)continue;
        const HmFrame*raw=g->v+f->parent[0];
        if(!hm_same(raw->predicate,f->predicate)||!literal_reference(raw->role[ask],(HmRole)ask))continue;
        for(size_t r=0;r<HM_ROLES;r++){
            if(r==(size_t)ask||!f->role[r]||literal_reference(f->role[r],(HmRole)r))continue;
            if(hm_same(role_content(f->role[r],(HmRole)r),old))return true;
        }
    }
    return false;
}
static bool state_agrees(const HmContextState*s,const char*value){
    if(chat_equal(s->answer,value))return true;
    for(size_t j=0;j<s->requests.n;j++){
        const HmRequest*q=s->requests.v+j;
        if(q->polar||q->open||q->count||q->measure||q->ask<0)return false;
        if(!hm_same(role_content(s->answer,(HmRole)q->ask),role_content(value,(HmRole)q->ask)))return false;
    }
    return s->requests.n!=0;
}
bool hm_reading_commit(ReadIndex*i,const char*actual,bool resolved){
    if(!i)return false;
    HmContextState*s=i->meaning_pending;i->meaning_pending=NULL;
    state_free(i->meaning_recent);i->meaning_recent=NULL;
    if(resolved&&s&&actual&&state_agrees(s,actual)&&
       i->meaning&&hm_source_valid(i->meaning->body,s->proof)){
        i->meaning_recent=s;
    }else state_free(s);
    return true;
}
static bool remember_candidate(const Knowledge*k,ReadIndex*i,const char*q,const HmRequests*r,
                               const Evidence*e,bool polar,bool conflict){
    if(conflict||e->n!=1||r->limited||!r->n||!i->meaning)return true;
    const HmGraph*g=i->meaning;const char*value=e->e[0].value,*proof=e->e[0].document;
    if(!hm_source_valid(g->body,proof))return true;
    HmContextState*s=calloc(1,sizeof*s);if(!s)return false;
    s->question=chat_dup(q);s->proof=chat_dup(proof);
    s->answer=chat_dup(polar?(chat_equal(value,"一致")?(chat_is_english(q)?"Yes":"はい"):(chat_is_english(q)?"No":"いいえ")):value);
    bool ok=s->question&&s->proof&&s->answer;
    /* Multiple syntactic hypotheses are not carried forward merely
       because one succeeded. Re-project each against the same immutable
       source and retain only those with the identical established value. */
    if(ok&&r->n==1&&r->v[0].polar==polar)ok=hm_request_add(&s->requests,r->v);
    for(size_t j=0;r->n>1&&j<r->n&&ok;j++){
        if(r->v[j].polar!=polar)continue;
        HmRequests one={0};one.v[0]=r->v[j];one.n=1;
        Evidence x={0};bool p=false,c=false;
        ok=hm_project_requests(k,g,&one,&x,&p,&c);
        if(ok&&!c&&p==polar&&x.n==1&&chat_equal(x.e[0].value,value)&&
           !strcmp(x.e[0].document,proof))
            ok=hm_request_add(&s->requests,r->v+j);
        evidence_free(&x); /* one borrows the original frame */
    }
    if(ok&&s->requests.n&&!s->requests.limited)i->meaning_pending=s;
    else state_free(s);
    return ok;
}
static bool remember_valency(ReadIndex *i,const char *q,const Evidence *e,const HmContextState *anchor){
    if(e->n!=1||!i->meaning||!hm_source_valid(i->meaning->body,e->e[0].document))return true;
    HmContextState *s=calloc(1,sizeof *s);if(!s)return false;
    s->question=chat_dup(q);s->answer=chat_dup(e->e[0].value);s->proof=chat_dup(e->e[0].document);
    s->valency_question=chat_dup(anchor?anchor->valency_question:q);
    s->valency_answer=chat_dup(anchor?anchor->valency_answer:e->e[0].value);
    if(!s->question||!s->answer||!s->proof||!s->valency_question||!s->valency_answer){state_free(s);return false;}
    state_free(i->meaning_pending);i->meaning_pending=s;return true;
}
/* Source observation is immutable across requests and owned by ReadIndex. */
static bool source_graph(const Knowledge*k,const char*body,ReadIndex*i,const EventGraph*events){
    if(i->meaning&&!strcmp(i->meaning->body,body))return true;
    if(i->meaning){hm_reading_state_clear(i);hm_graph_free(i->meaning);free(i->meaning);i->meaning=NULL;}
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
        &&hm_observe_reports(k,body,g)&&hm_observe_constructions(k,body,g)&&hm_observe_source_views(k,body,g)
        &&hm_observe_relative_views(k,body,g)&&hm_expand_source_continuity(k,g)&&hm_expand_nominals(k,g)&&hm_expand_relations(k,g)
        &&hm_observe_conditions(k,body,g)&&hm_observe_time(k,body,g)&&hm_observe_frequency(k,body,g)
        &&hm_observe_dialogue(k,body,g)&&hm_observe_quote_roles(k,body,g)&&hm_observe_structured(k,body,g)
        &&hm_observe_space(k,body,g)&&hm_observe_spatial(k,body,g)&&hm_observe_state(k,body,g);
    if(!ok){hm_graph_free(g);free(g);return false;}
    i->meaning=g;return true;
}
typedef bool(*HmSurfaceOp)(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
/* Explicit dimensional conversion is a complete operation, not a
   competing literal quantity. Only a proved conversion can enter this lane. */
static bool complete_conversion(const Knowledge*k,const HmGraph*g,const char*q,Evidence*e,bool*p){
    bool ok=hm_time_project(k,g,q,e,p);
    if(ok&&(e->n!=1||*p||!e->e[0].version||!chat_equal(e->e[0].version,"hds-calendar-unit-conversion-v1")))evidence_free(e);
    return ok;
}
static bool surface_operations(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar,bool*conflict,bool composite){
    static const HmSurfaceOp ops[]={hm_quantity_surface_project,hm_compare_surface_project,hm_causal_project,hm_logic_project,
          hm_conditional_project,hm_time_project,hm_frequency_project,
          hm_dialogue_surface_project,hm_quote_roles_surface_project,hm_structured_surface_project,
          hm_space_project,hm_spatial_project,hm_state_project,hm_classfield_project,hm_polar_growth_project,hm_wh_growth_project};
    static const HmSurfaceOp compound[]={hm_lists_project,hm_count_list_project,hm_conjunction_project,hm_composition_project,hm_activity_project,hm_relation_chain_project,hm_semantic_reconstruction_project,hm_narrative_quote_project,hm_document_meaning_project,hm_mental_growth_project,complete_conversion,hm_causal_growth_project,hm_polar_compound_project,hm_constructed_time_project};
    const HmSurfaceOp*actions=composite?compound:ops;
    size_t count=composite?sizeof compound/sizeof *compound:sizeof ops/sizeof *ops;
    bool ok=true,seen=false;
    for(size_t j=0;j<count&&ok;j++){
        Evidence e={0};bool p=false;ok=actions[j](k,g,q,&e,&p);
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
    *polar=*conflict=false;i->meaning_complete_operation=false;
    state_free(i->meaning_pending);i->meaning_pending=NULL;
    if(i->hard_limited||strlen(body)>CHAT_DOCUMENT_MAX||strlen(q)>CHAT_TEXT_MAX||reading_next_discourse_scope(q))return true;
    if(!source_graph(k,body,i,events))return false;
    if(!i->meaning)return true;
    HmRequests r={0};
    /* Preserve the original question; contextual hypotheses supplement it. */
    bool ok=hm_retrieval_requests(k,q,&r);
    if(ok&&!r.n)ok=hm_request_docgraph(k,i->graph,q,&r);
    if(ok)ok=hm_context_requests(k,i,i->meaning,i->graph,q,&r)&&hm_nominal_requests(k,&r);
    /* A conjunction or closed collection is one requested result, not
       a competition among its individually projected members. Explicit
       aggregate parsers establish the full operation before slot lookup. */
    if(ok&&!r.limited)ok=surface_operations(k,i->meaning,q,out,polar,conflict,true);
    if(ok&&out->n==1&&!*conflict)i->meaning_complete_operation=true;
    if(ok&&!out->n&&!*conflict){
        ok=hm_project_requests(k,i->meaning,&r,out,polar,conflict);
        if(ok&&out->n)ok=remember_candidate(k,i,q,&r,out,*polar,*conflict);
    }
    /* Lexical and relation-form variants preserve the original request
       and conditions. Only independently proved variants can recover an
       unestablished direct interpretation. They do not alter a proved
       ordinary coordinate or choose among actual conflicts. */
    if(ok&&!out->n&&!*conflict&&!r.limited){
        HmRequests alt={0};
        ok=hm_paraphrase_requests(k,i->meaning,&r,&alt)&&hm_query_projection_requests(k,&r,&alt);
        if(ok)ok=hm_project_requests(k,i->meaning,&alt,out,polar,conflict);
        if(ok&&out->n)ok=remember_candidate(k,i,q,&alt,out,*polar,*conflict);
        hm_requests_free(&alt);
    }
    /* An explicit, uniquely grounded adopted reference can close the
       same coordinate even when the compatibility parser is incomplete. */
    if(ok&&!*conflict&&!r.limited){
        Evidence contextual={0};bool cp=false;
        ok=hm_context_reference_project(k,i,q,&contextual,&cp);
        if(ok&&contextual.n==1&&hm_source_valid(body,contextual.e[0].document)&&
            (!out->n||(out->n==1&&*polar==cp&&hm_same(out->e[0].value,contextual.e[0].value)))){
            evidence_free(out);*out=contextual;contextual=(Evidence){0};*polar=cp;i->meaning_complete_operation=true;
        }
        evidence_free(&contextual);
    }
    if(ok&&!out->n&&!*conflict&&!r.limited){
        ok=hm_semantic_flow_project(k,i->meaning,q,out,polar);
        if(ok&&out->n==1)i->meaning_complete_operation=true;
        else if(ok&&out->n>1)*conflict=true;
    }
    if(ok&&!out->n&&!*conflict&&!r.limited)ok=surface_operations(k,i->meaning,q,out,polar,conflict,false);
    /* Preserve established projections, but reconstruct exact original
       source coordinates when the derived graph has no requested event. */
    if(ok&&!out->n&&!*conflict&&!r.limited){
        ok=hm_source_coordinate_project(k,i->meaning,q,out,polar);
        if(ok&&out->n==1)i->meaning_complete_operation=true;
    }
    if(ok&&!out->n&&!*conflict&&!r.limited){
        ok=hm_catalog_project(k,i->meaning,q,out,polar);
        if(ok&&out->n==1)i->meaning_complete_operation=true;
    }
    if(ok&&!out->n&&!*conflict&&!r.limited){
        const HmContextState *anchor=i->meaning_recent;
        if(anchor&&anchor->valency_question&&anchor->valency_answer){
            ok=hm_valency_followup(k,i->meaning,anchor->valency_question,anchor->valency_answer,anchor->proof,q,out);
            if(ok&&out->n==1)ok=remember_valency(i,q,out,anchor);
        }
        if(ok&&!out->n){
            ok=hm_valency_project(k,i->meaning,q,out,polar);
            if(ok&&out->n==1&&!*polar)ok=remember_valency(i,q,out,NULL);
        }
        if(ok&&out->n==1)i->meaning_complete_operation=true;
    }
    hm_requests_free(&r);return ok;
}
