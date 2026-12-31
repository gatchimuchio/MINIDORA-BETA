/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include "chat_exp_repair.h"

/* 読解作用の登録・順序・適用範囲を一箇所で管理する。
 * 登録器は根拠を取得するだけで、既存決定機構の採否を代替しない。
 * 個別モジュールは互いの存在を知る必要がない。 */
typedef bool (*ReadProviderAction)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*name;ReadProviderAction action;unsigned scope;} ReadProvider;
enum {RP_EXPLICIT=1u,RP_CONTEXT=2u,RP_RAW=4u};
static bool rp_polar(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    (void)i;return reading_broad_polar(k,b,q,e,p);
}
static bool rp_explain(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    (void)i;*p=false;return reading_explanation_query(k,b,q,e);
}
static bool rp_extract(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    (void)i;*p=false;return reading_broad_extract(k,b,q,e);
}
bool reading_broad_choice(const Knowledge*,const char*,const char*,Evidence*);
bool reading_composition_query(const Knowledge*,const char*,const char*,Evidence*);
bool reading_event_chain(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static bool rp_choice(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    (void)i;*p=false;return reading_broad_choice(k,b,q,e);
}
static bool rp_composition(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    (void)i;*p=false;return reading_composition_query(k,b,q,e);
}
static bool rp_chain(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    return reading_event_chain(k,b,i,q,e,p);
}
bool reading_polar_inference(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool reading_nominal_relations(const Knowledge*,const char*,const char*,Evidence*);
static bool rp_inference(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    (void)i;return reading_polar_inference(k,b,q,e,p);
}
static bool rp_nominal(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    (void)i;*p=false;return reading_nominal_relations(k,b,q,e);
}
bool reading_reference_alignment(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static bool rp_reference(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    return reading_reference_alignment(k,b,i,q,e,p);
}
bool reading_polar_frame(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool reading_polar_verbframe(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool reading_semantic_retrieval(const Knowledge*,const char*,const char*,Evidence*);
bool reading_report_projection(const Knowledge*,const char*,const char*,Evidence*,bool*);
static bool rp_frame(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    (void)i;return reading_polar_frame(k,b,q,e,p);
}
static bool rp_verbframe(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    (void)i;return reading_polar_verbframe(k,b,q,e,p);
}
static bool rp_report(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    (void)i;return reading_report_projection(k,b,q,e,p);
}
static bool rp_retrieval(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    (void)i;*p=false;return reading_semantic_retrieval(k,b,q,e);
}
bool reading_source_continuity(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_polar_semantic_graph(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool reading_document_semantics(const Knowledge*,const char*,const char*,Evidence*);
bool reading_clause_views(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static bool rp_continuity(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){return reading_source_continuity(k,b,i,q,e,p);}
static bool rp_polar_graph(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){(void)i;return reading_polar_semantic_graph(k,b,q,e,p);}
static bool rp_document(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){(void)i;*p=false;return reading_document_semantics(k,b,q,e);}
static bool rp_views(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){return reading_clause_views(k,b,i,q,e,p);}
bool reading_explanation_composition(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static bool rp_explanation_compose(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){return reading_explanation_composition(k,b,i,q,e,p);}
/* 順序は登録時の契約。既存の確定経路は前に置き、追加作用は
 * 未確定座標だけを処理する。文脈限定の呼出しでは明示質問用の
 * 作用を起動しない。 */
static const ReadProvider direct[]={
    {"proposition",rp_polar,RP_EXPLICIT|RP_RAW},
    {"explanation",rp_explain,RP_EXPLICIT|RP_RAW},
    {"extraction",rp_extract,RP_EXPLICIT|RP_RAW}
};
static const ReadProvider advanced[]={
    {"alternatives",rp_choice,RP_EXPLICIT|RP_RAW},
    {"composition",rp_composition,RP_EXPLICIT|RP_RAW},
    {"event-chain",rp_chain,RP_EXPLICIT|RP_CONTEXT},
    {"semantic-entailment",rp_inference,RP_EXPLICIT|RP_RAW},
    {"nominal-relations",rp_nominal,RP_EXPLICIT|RP_RAW},
    {"reference-alignment",rp_reference,RP_EXPLICIT|RP_CONTEXT}
};
static const ReadProvider extensions[]={
    {"polar-frame",rp_frame,RP_EXPLICIT|RP_RAW},
    {"verb-frame",rp_verbframe,RP_EXPLICIT|RP_RAW},
    {"reported-content",rp_report,RP_EXPLICIT|RP_RAW},
    {"semantic-retrieval",rp_retrieval,RP_EXPLICIT|RP_RAW}
};
static const ReadProvider later[]={
    {"source-continuity",rp_continuity,RP_EXPLICIT|RP_CONTEXT},
    {"semantic-graph",rp_polar_graph,RP_EXPLICIT|RP_RAW},
    {"document-semantics",rp_document,RP_EXPLICIT|RP_RAW},
    {"clause-views",rp_views,RP_EXPLICIT|RP_RAW},
    {"explanation-composition",rp_explanation_compose,RP_EXPLICIT|RP_CONTEXT}
};
bool reading_next_relation_structured(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_discourse_anchor(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_discourse_followup(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_infer_conditional(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_infer_compare(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_infer_quantities(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_infer_time(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_infer_logic(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_relation_relative(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_relation_roles(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_relation_nominal(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_discourse_activity(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_assertion(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_discourse_projection(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
/* 根拠を確定できなかった場合の独立能力群。既存の経路を変更しない。 */
bool reading_next_relation_lists(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_infer_state(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_discourse_dialogue(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);

bool reading_next_entity_composition(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_causal_link(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_discourse_clause(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_manner(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);

bool reading_ja_quant_measure(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_ja_quant_set(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_ja_quant_time(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_ja_event_coordinates(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_ja_nominal_coordinates(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_ja_existential_coordinates(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static const ReadProvider next[]={
    {"next-role-enumeration",reading_next_relation_lists,RP_EXPLICIT|RP_RAW},
    {"next-state-transition",reading_next_infer_state,RP_EXPLICIT|RP_RAW},
    {"next-speech-attribution",reading_next_discourse_dialogue,RP_EXPLICIT|RP_RAW},
    {"next-structured",reading_next_relation_structured,RP_EXPLICIT|RP_RAW},
    {"next-source-region",reading_next_discourse_anchor,RP_EXPLICIT|RP_RAW},
    {"next-conversation-coordinate",reading_next_discourse_followup,RP_EXPLICIT|RP_CONTEXT},
    {"next-conditional",reading_next_infer_conditional,RP_EXPLICIT|RP_RAW},
    {"next-comparative",reading_next_infer_compare,RP_EXPLICIT|RP_RAW},
    {"next-quantities",reading_next_infer_quantities,RP_EXPLICIT|RP_RAW},
    {"next-calendar",reading_next_infer_time,RP_EXPLICIT|RP_RAW},
    {"next-quantified-logic",reading_next_infer_logic,RP_EXPLICIT|RP_RAW},
    {"next-relative-clause",reading_next_relation_relative,RP_EXPLICIT|RP_RAW},
    {"next-event-role",reading_next_relation_roles,RP_EXPLICIT|RP_RAW},
    {"next-nominal-property",reading_next_relation_nominal,RP_EXPLICIT|RP_RAW},
    {"next-activity",reading_next_discourse_activity,RP_EXPLICIT|RP_RAW},
    {"next-finite-assertion",reading_next_assertion,RP_EXPLICIT|RP_RAW},
    {"next-discourse-projection",reading_next_discourse_projection,RP_EXPLICIT|RP_RAW},
    {"next-entity-composition",reading_next_entity_composition,RP_EXPLICIT|RP_RAW},
    {"next-causal-link",reading_next_causal_link,RP_EXPLICIT|RP_RAW},
    {"next-discourse-clause",reading_next_discourse_clause,RP_EXPLICIT|RP_CONTEXT},
    {"next-manner",reading_next_manner,RP_EXPLICIT|RP_RAW},
    {"ja-quant-measure",reading_ja_quant_measure,RP_EXPLICIT|RP_RAW},
    {"ja-quant-set",reading_ja_quant_set,RP_EXPLICIT|RP_RAW},
    {"ja-quant-time",reading_ja_quant_time,RP_EXPLICIT|RP_RAW},
    {"ja-event-coordinates",reading_ja_event_coordinates,RP_EXPLICIT|RP_RAW},
    {"ja-nominal-coordinates",reading_ja_nominal_coordinates,RP_EXPLICIT|RP_RAW},
    {"ja-existential-coordinates",reading_ja_existential_coordinates,RP_EXPLICIT|RP_RAW},
};
static bool rp_run(const ReadProvider*providers,size_t n,unsigned scope,const Knowledge*k,
                   const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    if(e->n)return true;
    for(size_t j=0;j<n;j++){
        if(!(providers[j].scope&scope))continue;
        bool polar=false;
        if(!providers[j].action(k,b,i,q,e,&polar))return false;
        if(e->n){*p=polar;return true;}
    }
    *p=false;return true;
}
bool reading_registry_direct(const Knowledge*k,const char*b,const char*q,Evidence*e,bool*p){
    return rp_run(direct,sizeof direct/sizeof *direct,RP_EXPLICIT,k,b,NULL,q,e,p);
}
bool reading_registry_advanced(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p,bool context_only){
    return rp_run(advanced,sizeof advanced/sizeof *advanced,context_only?RP_CONTEXT:RP_EXPLICIT,k,b,i,q,e,p);
}

bool reading_registry_extensions(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p,bool context_only){
    return rp_run(extensions,sizeof extensions/sizeof *extensions,context_only?RP_CONTEXT:RP_EXPLICIT,k,b,i,q,e,p);
}
bool reading_registry_later(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p,bool context_only){
    return rp_run(later,sizeof later/sizeof *later,context_only?RP_CONTEXT:RP_EXPLICIT,k,b,i,q,e,p);
}

bool reading_registry_next(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p,bool context_only){
    return rp_run(next,sizeof next/sizeof *next,context_only?RP_CONTEXT:RP_EXPLICIT,k,b,i,q,e,p);
}

/* The source is complete, but an older derived index did not parse a
 * coordination. Such a local failure must not disable unrelated proof
 * providers. A separate empty index cannot contribute inferred facts. */
bool reading_raw_proof_valid(const char*,const Evidence*);
static const char *raw_surface(const char*s){
    if(!s)return "";
    while(isspace((unsigned char)*s))s++;
    const char*const trim[]={"the ","a ","an ","in ","on ","at ",NULL};
    for(size_t j=0;trim[j];j++)if(strlen(s)>strlen(trim[j])&&!strncmp(s,trim[j],strlen(trim[j]))){
        /* Exact comparison below still preserves the original returned value. */
        s+=strlen(trim[j]);break;
    }
    return s;
}
bool reading_registry_raw_status(const Knowledge*k,const char*b,const char*q,Evidence*out,bool*p,bool*contrary){
    if(contrary)*contrary=false;
    const struct{const ReadProvider*v;size_t n;} sets[]={
        {direct,sizeof direct/sizeof*direct},{advanced,sizeof advanced/sizeof*advanced},
        {extensions,sizeof extensions/sizeof*extensions},{later,sizeof later/sizeof*later},
        {next,sizeof next/sizeof*next}
    };
    ReadIndex empty={0};Evidence pick={0};bool pp=false,conflict=false;
    for(size_t i=0;i<sizeof sets/sizeof*sets&&!conflict;i++)for(size_t j=0;j<sets[i].n&&!conflict;j++){
        const ReadProvider*r=sets[i].v+j;
        if(!(r->scope&RP_RAW))continue;
        Evidence e={0};bool polar=false;
        if(!r->action(k,b,&empty,q,&e,&polar)){evidence_free(&e);evidence_free(&pick);return false;}
        if(e.n&&reading_raw_proof_valid(b,&e)){
            if(!pick.n){pick=e;e=(Evidence){0};pp=polar;}
            else{
                if(pp!=polar)conflict=true;
                for(size_t z=0;z<e.n;z++)if(!chat_equal(raw_surface(pick.e[0].value),raw_surface(e.e[z].value)))conflict=true;
            }
        }
        evidence_free(&e);
    }
    if(!conflict&&pick.n){
        for(size_t z=1;z<pick.n;z++)if(!chat_equal(raw_surface(pick.e[0].value),raw_surface(pick.e[z].value)))conflict=true;
        if(!conflict){*out=pick;*p=pp;return true;}
    }
    if(contrary)*contrary=conflict;
    evidence_free(&pick);*p=false;return true;
}
bool reading_exp_polar_event(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_polar_clause(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_polar_reference(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_context_binding(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_context_ellipsis(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_extract_frame(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_extract_adjunct(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_extract_description(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_context_attribute(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_context_anchor(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_extract_reason(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_extract_measure(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_polar_quantified(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_polar_class(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static const ReadProvider expanded[]={
    {"exp-polar-event",reading_exp_polar_event,RP_EXPLICIT|RP_RAW},
    {"exp-polar-clause",reading_exp_polar_clause,RP_EXPLICIT|RP_RAW},
    {"exp-polar-reference",reading_exp_polar_reference,RP_EXPLICIT|RP_RAW|RP_CONTEXT},
    {"exp-context-binding",reading_exp_context_binding,RP_EXPLICIT|RP_CONTEXT},
    {"exp-context-ellipsis",reading_exp_context_ellipsis,RP_EXPLICIT|RP_CONTEXT},
    {"exp-extract-frame",reading_exp_extract_frame,RP_EXPLICIT|RP_RAW},
    {"exp-extract-adjunct",reading_exp_extract_adjunct,RP_EXPLICIT|RP_RAW},
    {"exp-extract-description",reading_exp_extract_description,RP_EXPLICIT|RP_RAW},
    {"exp-context-attribute",reading_exp_context_attribute,RP_EXPLICIT|RP_CONTEXT},
    {"exp-context-anchor",reading_exp_context_anchor,RP_EXPLICIT|RP_CONTEXT},
    {"exp-extract-reason",reading_exp_extract_reason,RP_EXPLICIT|RP_RAW},
    {"exp-extract-measure",reading_exp_extract_measure,RP_EXPLICIT|RP_RAW},
    {"exp-polar-quantified",reading_exp_polar_quantified,RP_EXPLICIT|RP_RAW},
    {"exp-polar-class",reading_exp_polar_class,RP_EXPLICIT|RP_RAW},
};
/* New providers are source-proof checked and compete only on previously
   unresolved coordinates. Legacy raw arbitration is retained unchanged. */
static bool rp_expanded(unsigned scope,const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p,bool*contrary){
    if(contrary)*contrary=false;
    if(out->n)return true;
    ErPick pick={0};bool ok=true;
    for(size_t j=0;j<sizeof expanded/sizeof *expanded&&ok&&!pick.conflict;j++){
        if(!(expanded[j].scope&scope))continue;
        Evidence e={0};bool polar=false;
        ok=expanded[j].action(k,b,i,q,&e,&polar);
        if(ok)er_offer(&pick,b,&e,polar);
        evidence_free(&e);
    }
    if(contrary)*contrary=pick.conflict;
    *p=false;return er_finish(&pick,out,p,ok);
}
bool reading_registry_expanded(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p,bool context_only,bool*contrary){
    return rp_expanded(context_only?RP_CONTEXT:RP_EXPLICIT,k,b,i,q,out,p,contrary);
}
bool reading_registry_expanded_raw(const Knowledge*k,const char*b,const char*q,Evidence*out,bool*p,bool*contrary){
    ReadIndex empty={0};return rp_expanded(RP_RAW,k,b,&empty,q,out,p,contrary);
}
bool reading_registry_raw(const Knowledge*k,const char*b,const char*q,Evidence*out,bool*p){
    bool conflict=false;
    bool ok=reading_registry_raw_status(k,b,q,out,p,&conflict);
    if(ok&&!conflict&&!out->n)ok=reading_registry_expanded_raw(k,b,q,out,p,&conflict);
    return ok;
}



/* Independent second-stage expansion: preserve every earlier accepted answer. */
bool reading_exp2_context_choice(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_context_collective(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_context_compare(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_context_coreference(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_context_nominal(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_context_pair(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_context_polar(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_extract_actions(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_extract_circumstance(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_extract_modifier(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_extract_parallel(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_extract_paraphrase(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_extract_possession(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_extract_predicate(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_extract_splitquote(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_polar_actuality(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_polar_boolean(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_polar_counterfactual(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_polar_order(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_polar_particle(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_polar_time(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_query_coordinates(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_source_parenthesis(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static const ReadProvider expanded2[]={
    {"exp2-context-choice",reading_exp2_context_choice,RP_EXPLICIT|RP_CONTEXT},
    {"exp2-context-collective",reading_exp2_context_collective,RP_EXPLICIT|RP_CONTEXT},
    {"exp2-context-compare",reading_exp2_context_compare,RP_EXPLICIT|RP_CONTEXT},
    {"exp2-context-coreference",reading_exp2_context_coreference,RP_EXPLICIT|RP_CONTEXT},
    {"exp2-context-nominal",reading_exp2_context_nominal,RP_EXPLICIT|RP_CONTEXT},
    {"exp2-context-pair",reading_exp2_context_pair,RP_EXPLICIT|RP_CONTEXT},
    {"exp2-context-polar",reading_exp2_context_polar,RP_EXPLICIT|RP_CONTEXT},
    {"exp2-extract-actions",reading_exp2_extract_actions,RP_EXPLICIT|RP_RAW},
    {"exp2-extract-circumstance",reading_exp2_extract_circumstance,RP_EXPLICIT|RP_RAW},
    {"exp2-extract-modifier",reading_exp2_extract_modifier,RP_EXPLICIT|RP_RAW},
    {"exp2-extract-parallel",reading_exp2_extract_parallel,RP_EXPLICIT|RP_RAW},
    {"exp2-extract-paraphrase",reading_exp2_extract_paraphrase,RP_EXPLICIT|RP_RAW},
    {"exp2-extract-possession",reading_exp2_extract_possession,RP_EXPLICIT|RP_RAW},
    {"exp2-extract-predicate",reading_exp2_extract_predicate,RP_EXPLICIT|RP_RAW},
    {"exp2-extract-splitquote",reading_exp2_extract_splitquote,RP_EXPLICIT|RP_RAW},
    {"exp2-polar-actuality",reading_exp2_polar_actuality,RP_EXPLICIT|RP_RAW},
    {"exp2-polar-boolean",reading_exp2_polar_boolean,RP_EXPLICIT|RP_RAW},
    {"exp2-polar-counterfactual",reading_exp2_polar_counterfactual,RP_EXPLICIT|RP_RAW},
    {"exp2-polar-order",reading_exp2_polar_order,RP_EXPLICIT|RP_RAW},
    {"exp2-polar-particle",reading_exp2_polar_particle,RP_EXPLICIT|RP_RAW},
    {"exp2-polar-time",reading_exp2_polar_time,RP_EXPLICIT|RP_RAW},
    {"exp2-query-coordinates",reading_exp2_query_coordinates,RP_EXPLICIT|RP_RAW},
    {"exp2-source-parenthesis",reading_exp2_source_parenthesis,RP_EXPLICIT|RP_RAW},
};
bool reading_registry_exp2(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p,bool context_only,bool*contrary){
    if(contrary)*contrary=false;
    if(out->n)return true;
    unsigned scope=context_only?RP_CONTEXT:RP_EXPLICIT;ErPick pick={0};bool ok=true;
    for(size_t j=0;j<sizeof expanded2/sizeof *expanded2&&ok&&!pick.conflict;j++){
        if(!(expanded2[j].scope&scope))continue;
        Evidence e={0};bool polar=false;
        ok=expanded2[j].action(k,b,i,q,&e,&polar);
        if(ok)er_offer(&pick,b,&e,polar);
        evidence_free(&e);
    }
    if(contrary)*contrary=pick.conflict;
    *p=false;return er_finish(&pick,out,p,ok);
}

/* Third stage: source-bound higher-order and discourse operators. */
bool reading_exp3_context_event(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp3_context_history(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp3_context_transfer(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp3_extract_causalchain(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp3_extract_classification(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp3_extract_total(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp3_polar_frequency(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp3_polar_measure(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp3_polar_space(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static const ReadProvider expanded3[]={
    {"exp3-context-event",reading_exp3_context_event,RP_EXPLICIT|RP_CONTEXT},
    {"exp3-context-history",reading_exp3_context_history,RP_EXPLICIT|RP_CONTEXT},
    {"exp3-context-transfer",reading_exp3_context_transfer,RP_EXPLICIT|RP_CONTEXT},
    {"exp3-extract-causalchain",reading_exp3_extract_causalchain,RP_EXPLICIT|RP_RAW},
    {"exp3-extract-classification",reading_exp3_extract_classification,RP_EXPLICIT|RP_RAW},
    {"exp3-extract-total",reading_exp3_extract_total,RP_EXPLICIT|RP_RAW},
    {"exp3-polar-frequency",reading_exp3_polar_frequency,RP_EXPLICIT|RP_RAW},
    {"exp3-polar-measure",reading_exp3_polar_measure,RP_EXPLICIT|RP_RAW},
    {"exp3-polar-space",reading_exp3_polar_space,RP_EXPLICIT|RP_RAW},
};
bool reading_registry_exp3(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p,bool context_only,bool*contrary){
    if(contrary)*contrary=false;
    if(out->n)return true;
    unsigned scope=context_only?RP_CONTEXT:RP_EXPLICIT;ErPick pick={0};bool ok=true;
    for(size_t j=0;j<sizeof expanded3/sizeof *expanded3&&ok&&!pick.conflict;j++){
        if(!(expanded3[j].scope&scope))continue;
        Evidence e={0};bool polar=false;ok=expanded3[j].action(k,b,i,q,&e,&polar);
        if(ok)er_offer(&pick,b,&e,polar);
        evidence_free(&e);
    }
    if(contrary)*contrary=pick.conflict;
    *p=false;return er_finish(&pick,out,p,ok);
}
