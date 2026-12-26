/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 読解作用の登録・順序・適用範囲を一箇所で管理する。
 * 登録器は根拠を取得するだけで、既存決定機構の採否を代替しない。
 * 個別モジュールは互いの存在を知る必要がない。 */
typedef bool (*ReadProviderAction)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*name;ReadProviderAction action;unsigned scope;} ReadProvider;
enum {RP_EXPLICIT=1u,RP_CONTEXT=2u};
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
/* 順序は登録時の契約。既存の確定経路は前に置き、追加作用は
 * 未確定座標だけを処理する。文脈限定の呼出しでは明示質問用の
 * 作用を起動しない。 */
static const ReadProvider direct[]={
    {"proposition",rp_polar,RP_EXPLICIT},
    {"explanation",rp_explain,RP_EXPLICIT},
    {"extraction",rp_extract,RP_EXPLICIT}
};
static const ReadProvider advanced[]={
    {"alternatives",rp_choice,RP_EXPLICIT},
    {"composition",rp_composition,RP_EXPLICIT},
    {"event-chain",rp_chain,RP_EXPLICIT|RP_CONTEXT},
    {"semantic-entailment",rp_inference,RP_EXPLICIT},
    {"nominal-relations",rp_nominal,RP_EXPLICIT},
    {"reference-alignment",rp_reference,RP_EXPLICIT|RP_CONTEXT}
};
static const ReadProvider extensions[]={
    {"polar-frame",rp_frame,RP_EXPLICIT},
    {"verb-frame",rp_verbframe,RP_EXPLICIT},
    {"reported-content",rp_report,RP_EXPLICIT},
    {"semantic-retrieval",rp_retrieval,RP_EXPLICIT}
};
static const ReadProvider later[]={
    {"source-continuity",rp_continuity,RP_EXPLICIT|RP_CONTEXT},
    {"semantic-graph",rp_polar_graph,RP_EXPLICIT},
    {"document-semantics",rp_document,RP_EXPLICIT},
    {"clause-views",rp_views,RP_EXPLICIT}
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
