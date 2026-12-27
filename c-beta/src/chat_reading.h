/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_READING_H
#define MD_CHAT_READING_H
/* Local document semantics: explicit states, possession and event roles.
 * The index does not decide truth and is never global factual memory. */
typedef enum { RD_STATE,RD_CLASS,RD_PLACE,RD_TIME,RD_HAVE,RD_PROPERTY } ReadKind;
typedef struct {
    char *subject,*value,*relation,*source;
    ReadKind kind;
    EvTense tense;
    bool negative;
} ReadObservation;
#define READ_OBSERVATIONS 1024
typedef enum {JA_EDGE_BEFORE,JA_EDGE_CAUSE} JaEdgeKind;
typedef struct {EventFrame from,to;char *source;JaEdgeKind kind;bool from_asserted,to_asserted;} JaEdge;
#define JA_EDGE_CAP 512u
struct HmGraph;
struct HmContextState;
typedef struct {
    ReadObservation *items;size_t count;
    DocGraph *graph,*extended_graph;
    struct HmGraph *meaning; /* source-local shared meaning observation, owned */
    struct HmContextState *meaning_pending,*meaning_recent; /* source-bound adopted request, owned */
    bool meaning_complete_operation; /* fully established composite request, not a competing member */
    /* Compatibility-lane audit. A prior accepted answer is not a new fact
       and disagreement does not grant permission to replace it. */
    size_t meaning_legacy_checked,meaning_legacy_agreed,meaning_legacy_different,meaning_legacy_unobserved;
    JaEdge *ja_edges;size_t ja_count,ja_capacity;
    char *focus,*antecedent,*antecedent_source;
    /* recent_answer は原文グラフに束縛できる参照座標。全採用回答は accepted に保持。 */
    char *recent_question,*recent_answer,*question_focus;
    ResultSet accepted; /* accepted coordinates belonging only to this source */
    size_t accepted_bytes;
    bool limited;       /* existing observation index is incomplete */
    bool hard_limited;  /* actual source/index capacity exhausted */
} ReadIndex;
typedef struct {bool handled,polar,conflict,focus_ambiguous,blocked,event_focus_valid;size_t event_focus;char *focus;} ReadResult;
void reading_index_free(ReadIndex *r);
void reading_result_free(ReadResult *r);
bool reading_index_build(const Knowledge *k,const char *body,ReadIndex *index,EventGraph *events);
bool reading_index_query(const Knowledge *k,ReadIndex *index,const EventGraph *events,const char *question,Evidence *e,ReadResult *result);
bool reading_focus(ReadIndex *index,const char *subject);
bool reading_record(ReadIndex *index,const char *question,const char *answer,const char *value,const Evidence *e);
bool reading_record_results(ReadIndex *index,const ResultSet *result);
bool reading_polar_exact(const Knowledge *k,const char *body,const char *question,Evidence *e);
bool reading_clause_projection(const Knowledge*k,const char*body,const char*q,Evidence*e,char**focus,bool polar);
bool reading_span_query(const Knowledge *k,const char *body,const char *question,Evidence *e,char **focus);
bool reading_expanded_query(const Knowledge *k,const char *body,const char *question,Evidence *e,bool *polar);
bool reading_extended_graph_query(const Knowledge*k,ReadIndex*index,const char*body,const char*q,Evidence*out,DocAnswer*r);
bool reading_abbreviation_query(const Knowledge*k,const char*body,const char*q,Evidence*out,DocAnswer*r);
bool reading_anaphoric_candidates(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*polar);
bool reading_reference_candidates(const Knowledge*k,const char*body,const char*q,Evidence*e);
bool reading_semantic_candidates(const Knowledge*k,const DocGraph*g,const char*body,const char*q,Evidence*e,DocAnswer*r);
bool reading_count_enumeration(const Knowledge*k,const char*theme,const char*noun,const char*doc,Evidence*out);
bool reading_quantity_reason(const Knowledge*k,ReadIndex*index,const EventGraph*events,const char*question,Evidence*out);
/* Independent grounded reading providers; only the existing HDS adopts. */
bool reading_retrieval_query(const Knowledge*k,const char*body,const char*question,const char*previous_question,const char*previous_answer,Evidence*out,bool*polar);
size_t reading_context_alternatives(const Knowledge*k,const char*body,const ReadIndex*index,const char*question,char**out,size_t cap);
bool reading_grounded_reason(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*polar);
bool reading_document_overview(const Knowledge*k,const char*body,const char*q,Evidence*e);
bool reading_temporal_reason(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*polar);
bool reading_quote_roles(const Knowledge*k,const char*body,const char*q,Evidence*e);
size_t reading_lexical_alternatives(const Knowledge*k,const char*body,const char*question,char**out,size_t cap);
bool reading_spatial_reason(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*polar);
bool reading_semantic_polar(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*polar);
bool reading_numeric_truth(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*polar);
size_t reading_source_reference_alternatives(const Knowledge*k,const char*body,const char*q,char**out,size_t cap);
bool reading_modular_fallback(const Knowledge*k,const char*body,const ReadIndex*index,const char*original,const char*resolved,Evidence*e,bool*polar,bool context_only);
bool reading_broad_extract(const Knowledge*k,const char*body,const char*q,Evidence*e);
bool reading_broad_polar(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*polar);
size_t reading_discourse_alternatives(const Knowledge*k,const char*body,const ReadIndex*index,const char*q,char**out,size_t cap);
size_t reading_query_projections(const Knowledge*k,const char*q,char**out,size_t cap);
bool reading_explanation_query(const Knowledge*k,const char*body,const char*q,Evidence*e);
bool reading_source_projection_query(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*polar);
bool reading_wide_fallback(const Knowledge*k,const char*body,const ReadIndex*index,const char*q,Evidence*e,bool*polar,bool context_only);
bool reading_object_role_mismatch(const Knowledge*k,const char*q,const Evidence*e);
bool reading_recent(const Knowledge*k,ReadIndex *index,const char*body,const char *question,const char *answer);
char *reading_question_reference(const Knowledge*k,const ReadIndex*index,const char*question);
char *reading_resolve_question(const Knowledge*k,const ReadIndex *index,const char *question);
/* Saved references own their immutable text and all derived read state. */
#define REFERENCE_NAMES 16u
#define REFERENCE_VERSIONS 8u
#define REFERENCE_TOTAL 32u
#define REFERENCE_BYTES (2u*1024u*1024u)
typedef struct {ReferenceDoc doc;ReadIndex index;EventGraph events;} ReferenceState;
typedef struct {size_t revision;ReferenceState *state;} ReferenceVersion;
typedef struct {char name[129];size_t count,next;ReferenceVersion versions[REFERENCE_VERSIONS];} ReferenceName;
typedef struct {ReferenceState working,vacant;ReferenceState *active;ReferenceName names[REFERENCE_NAMES];} ReferenceStore;
typedef enum {NR_NONE,NR_SET,NR_UPDATE,NR_SAVE,NR_SELECT,NR_WORKING,NR_LIST,NR_SHOW,NR_ASK,NR_DELETE,NR_RESTORE} NamedReferenceKind;
typedef struct {NamedReferenceKind kind;bool valid,english;char name[129];size_t revision;const char *payload;} NamedReferenceRequest;
NamedReferenceRequest named_reference_parse(const char *input);
bool named_reference_source(const char *input,NamedReferenceRequest *request,bool *answers);
bool reference_state_build(const Knowledge *k,const char *body,ReferenceState *state);
void reference_state_free(ReferenceState *state);
void reference_store_free(ReferenceStore *store);
ReferenceState *reference_current(ReferenceStore *store);
ReferenceName *reference_name(ReferenceStore *store,const char *name);
ReferenceVersion *reference_version(ReferenceName *name,size_t revision);
ReferenceName *reference_destination(ReferenceStore *store,const char *name,const char *body);
void reference_store_delete(ReferenceStore *store,ReferenceName *name,size_t revision);
bool reference_store_label(const ReferenceStore *store,const ReferenceState *state,bool english,bool answers,ChatBuf *label);
#endif
