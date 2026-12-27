/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_HDS_MEANING_H
#define MD_CHAT_HDS_MEANING_H
#include "chat_internal.h"
/* 原文→意味座標→関係作用→根拠。判断の採否は既存 md_decide の所有。
 * 文字列は辞書・原文を観測した表現であり、意味は役割と範囲の関係で保持する。
 * Owned frames in graph/request sets; no pointer into temporary token arrays.
 * Roles match the existing DocGraph clause coordinates, not English token order.
 */
typedef enum {
 HM_SUBJECT, HM_OBJECT, HM_PLACE, HM_TIME, HM_DESTINATION, HM_ORIGIN,
 HM_RECIPIENT, HM_CAUSE, HM_MANNER, HM_INSTRUMENT, HM_COMPLEMENT,
 HM_PURPOSE, HM_TOPIC, HM_ROLES
} HmRole;
typedef enum { HM_TENSE_ANY, HM_PRESENT, HM_PAST, HM_FUTURE } HmTime;
typedef enum { HM_ASSERT, HM_MODAL, HM_CONDITION, HM_REPORT } HmScope;
enum { HM_PROGRESS=1, HM_PERFECT=2, HM_PASSIVE=4 };
typedef enum { HM_MEASURE_NONE, HM_MEASURE_AGE, HM_MEASURE_EXTENT, HM_MEASURE_AMOUNT,
 HM_MEASURE_HEIGHT, HM_MEASURE_WIDTH, HM_MEASURE_WEIGHT, HM_MEASURE_DISTANCE, HM_MEASURE_SPEED } HmMeasure;
typedef enum { HM_EQUAL, HM_CLASS, HM_CONTAIN, HM_BEFORE, HM_CAUSAL,
 HM_KINSHIP, HM_TRANSFER, HM_STATE, HM_PROPERTY, HM_PREDICATE,
 HM_COOCCURRENCE, HM_CONTRAST, HM_CONDITIONAL, HM_TEMPORAL, HM_RECURRENCE, HM_SPATIAL, HM_TRANSITION, HM_RELATIONS } HmRelation;
typedef struct {
 char *predicate,*role[HM_ROLES],*source,*action,*alias,*qualifier,*modal,*relative_head,*relative_full;
 HmTime tense;
 HmScope scope;
 unsigned aspect,complement,multiple_roles;
 bool negative,speech,projection,japanese,derived,dative;
 /* Semantic relation category and origin indices. Source bytes remain in proof. */
 HmRelation relation;
 size_t parent[2];
 /* Position of a single exact original span, when observed. */
 size_t source_offset;
 bool source_positioned;
} HmFrame;
typedef struct HmGraph {
 HmFrame *v;size_t n,cap;
 bool limited;
 /* Immutable original body (borrowed, remains valid during operations). */
 const char *body;
 char *source_owner;
} HmGraph;
typedef struct {
 HmFrame frame;
 int ask; /* -1 polar, -2 full operation; >=0 requested role */
 char *class_name,*time_prep,*context_proof;
 unsigned measure;
 bool polar,open,passive,count,person,containment;
 bool edge_query,edge_reverse;
 bool event_bound;size_t event_index; /* exact adopted source event for a same-event continuation */
 HmRelation edge_relation;
} HmRequest;
#define HM_REQUEST_CAP 32u
typedef struct {HmRequest v[HM_REQUEST_CAP];size_t n;bool limited;} HmRequests;
typedef struct HmContextState {
 HmRequests requests;
 char *question,*answer,*proof;
 char *valency_question,*valency_answer; /* original adopted multi-role anchor */
} HmContextState;
void hm_reading_state_clear(ReadIndex*);
bool hm_reading_commit(ReadIndex*,const char*,bool);
bool hm_reading_bound(const ReadIndex*);
bool hm_reference_correction(const ReadIndex*,const Evidence*,bool,bool,const char*);
/* Deep ownership helpers and source proof guard. */
void hm_frame_free(HmFrame*);
bool hm_frame_clone(HmFrame*,const HmFrame*);
void hm_graph_free(HmGraph*);
bool hm_graph_add(HmGraph*,const HmFrame*);
size_t hm_graph_locate(const HmGraph*,const HmFrame*);
bool hm_graph_derive(HmGraph*,const HmFrame*,size_t,size_t);
void hm_requests_free(HmRequests*);
bool hm_request_add(HmRequests*,const HmRequest*);
bool hm_same(const char*,const char*);
bool hm_predicate_same(const Knowledge*,const char*,const char*);
bool hm_source_valid(const char*,const char*);
/* Existing parser is the source of these coordinates; no independent
   surface-answer engine in the adapter. Return all parsed hypotheses. */
bool hm_observe_docgraph(const DocGraph*,HmGraph*);
bool hm_request_docgraph(const Knowledge*,const DocGraph*,const char*,HmRequests*);
bool hm_retrieval_requests(const Knowledge*,const char*,HmRequests*);
/* Owned explicit measurement span from the same DocGraph dimensional
   extractor; missing or mismatched dimensions produce NULL. */
char *hm_measure_value(const HmFrame*,unsigned);
/* Compositional relation operators (not final decisions). */
bool hm_expand_relations(const Knowledge*,HmGraph*);
bool hm_relation_view(const Knowledge*,const HmFrame*,HmFrame*);
/* Preserve original dialogue request, infer role binding only from graph/accepted
   coordinates. May append source-proven explicit request hypotheses. */
bool hm_project_requests(const Knowledge*,const HmGraph*,const HmRequests*,Evidence*,bool*,bool*);
bool hm_context_requests(const Knowledge*,const ReadIndex*,const HmGraph*,const DocGraph*,const char*,HmRequests*);
bool hm_context_role_fragment(const char*);
/* Meaning operation bridge: graph and typed query hypotheses -> proof candidates. */
bool hm_reading_query(const Knowledge*,const char*,ReadIndex*,const EventGraph*,const char*,Evidence*,bool*,bool*);
/* Nominal observations and owner/property/value transformations. */
bool hm_nominal_split(const char*,char**,char**);
bool hm_nominal_surface_request(const Knowledge*,const char*,HmRequests*);
bool hm_observe_index(const Knowledge*,const ReadIndex*,HmGraph*);
bool hm_expand_nominals(const Knowledge*,HmGraph*);
bool hm_nominal_requests(const Knowledge*,HmRequests*);
/* Existing source-local event and Japanese discourse observations. */
bool hm_observe_events(const Knowledge*,const EventGraph*,const ReadIndex*,HmGraph*);
/* Existing ClGraph causal, purposive and enabling observations. */
bool hm_observe_causal(const Knowledge*,const char*,HmGraph*);
/* Typed explicit quantity/interval and comparison operations. */
bool hm_quantity_applicable(const HmRequest*);
bool hm_quantity_project(const Knowledge*,const HmGraph*,const HmRequest*,Evidence*,bool*);
bool hm_quantity_surface_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_compare_applicable(const HmRequest*);
bool hm_compare_project(const Knowledge*,const HmGraph*,const HmRequest*,Evidence*,bool*);
bool hm_compare_surface_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
/* Existing report grammar and typed matrix/content observation. The
   bool pointer in project is a capacity/incompleteness indicator. */
bool hm_observe_reports(const Knowledge*,const char*,HmGraph*);
bool hm_report_surface_request(const Knowledge*,const char*,HmRequests*);
bool hm_report_applicable(const HmRequest*);
bool hm_report_project(const Knowledge*,const HmGraph*,const HmRequest*,Evidence*,bool*);
/* Quantified class/individual and finite-set proof operation. */
bool hm_logic_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
/* Existing causal request grammar evaluated over shared observations. */
bool hm_causal_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_observe_source_views(const Knowledge*,const char*,HmGraph*);
/* Further source-wide, typed observation and proof operations. */
bool hm_observe_conditions(const Knowledge*,const char*,HmGraph*);
bool hm_observe_time(const Knowledge*,const char*,HmGraph*);
bool hm_observe_frequency(const Knowledge*,const char*,HmGraph*);
bool hm_conditional_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_time_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_frequency_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_observe_dialogue(const Knowledge*,const char*,HmGraph*);
bool hm_dialogue_surface_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_observe_quote_roles(const Knowledge*,const char*,HmGraph*);
bool hm_quote_roles_surface_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_observe_structured(const Knowledge*,const char*,HmGraph*);
bool hm_structured_surface_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_lists_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_count_list_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_conjunction_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_composition_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_source_coordinate_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_semantic_reconstruction_legacy_rejected(const Knowledge*,const HmGraph*,const char*,const char*);
bool hm_semantic_reconstruction_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_narrative_quote_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_document_meaning_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_relation_chain_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_observe_constructions(const Knowledge*,const char*,HmGraph*);
bool hm_constructed_time_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_semantic_flow_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_polar_compound_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_context_reference_project(const Knowledge*,const ReadIndex*,const char*,Evidence*,bool*);
bool hm_causal_legacy_rejected(const Knowledge*,const HmGraph*,const char*,const char*);
bool hm_causal_growth_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool reading_wh_privative_rejected(const Knowledge*,const char*,const char*,const char*);
bool reading_wh_nonliteral_rejected(const Knowledge*,const char*,const char*,const char*);
bool reading_wh_role_correction(const Knowledge*,const char*,const char*,const char*,Evidence*);
bool hm_polar_growth_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool reading_polar_growth(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool hm_wh_growth_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool reading_wh_growth(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool hm_mental_actuality_rejected(const Knowledge*,const HmGraph*,const char*,const char*);
bool hm_legacy_class_rejected(const Knowledge*,const HmGraph*,const char*,const char*);
bool hm_mental_growth_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_observe_space(const Knowledge*,const char*,HmGraph*);
bool hm_space_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_observe_spatial(const Knowledge*,const char*,HmGraph*);
bool hm_spatial_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_observe_state(const Knowledge*,const char*,HmGraph*);
bool hm_state_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_expand_source_continuity(const Knowledge*,HmGraph*);
bool hm_observe_relative_views(const Knowledge*,const char*,HmGraph*);
bool hm_paraphrase_requests(const Knowledge*,const HmGraph*,const HmRequests*,HmRequests*);
bool hm_classfield_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_query_projection_requests(const Knowledge*,const HmRequests*,HmRequests*);
bool hm_activity_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
#endif
