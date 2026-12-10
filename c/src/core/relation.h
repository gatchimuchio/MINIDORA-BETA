#ifndef MINIDORA_CORE_RELATION_H
#define MINIDORA_CORE_RELATION_H

#include "../internal.h"
#include "condition.h"

typedef enum { MD_REL_OK, MD_REL_INVALID, MD_REL_LIMIT, MD_REL_ERROR } MdRelStatus;

typedef struct {
    MdTruth truth;
    bool used[MD_MAX_TURNS];
} MdRelResult;

#define MD_REL_APPLICABILITY_LIMIT 8

typedef struct {
    char id[MD_ID_LIMIT + 1];
    size_t begin, end;
    int conditions;
} MdRelDocument;

/* Claim registration is accepted only when its atom agrees with the exact
   byte range of the complete, standalone source document. */
bool md_rel_web_evidence(const MdJson *j, int body, MdRelDocument *out);
bool md_rel_web_claim_matches(const MdJson *j, int body, const MdRelDocument *ref,
                              const char *source, size_t bytes);

typedef bool (*MdRelConditionGate)(void *context, const MdJson *material, int condition_ids,
                                  bool *applies, bool used[MD_MAX_TURNS]);

/* Validate admitted relation material or a ground query atom. The caller
   owns the record envelope, session scope and correction permission. */
bool md_rel_material_valid(const MdJson *j, int body);
/* Return the nonempty condition list of already validated relation material. */
int md_rel_applicability(const MdJson *j,int body);
bool md_rel_same_target(const MdJson *a, int ab, const MdJson *b, int bb);
bool md_rel_goal_valid(const MdJson *j, int atom);
bool md_rel_write_goal(MdWriter *w, const MdJson *j, int atom);

/* Select relation judgments that a new material record can affect. The
   caller compares reevaluated outcomes before writing a state change. */
bool md_rel_material_may_affect(const MdJson *material, const MdJson *decision,
                                const MdRecorded *records, size_t count);

/* Candidate support is relative to the query polarity. used[] identifies
   the records in one strongest proof of each surviving sign. Adoption,
   condition checking and state changes belong to the caller. */
MdRelStatus md_rel_support(const MdJson *j, int atom, const MdRecorded *records,
                           size_t count, MdRelResult *out);
MdRelStatus md_rel_support_scoped(const MdJson *j, int atom, const MdRecorded *records,
                                  size_t count, MdRelConditionGate gate, void *context,
                                  MdRelResult *out);

#define MD_REL_CLASS_INCLUSION "minidora.class-inclusion"
#define MD_REL_CAUSAL_CONSEQUENCE "minidora.causal-consequence"
enum { MD_REL_SOURCE_FACT_LIMIT=64, MD_REL_SOURCE_QUERY_LIMIT=8 };

typedef struct { const char *wire; size_t bytes; } MdRelSourceQuery;
typedef struct { const char *wire; size_t bytes, record; } MdRelSourceFact;

typedef const char *(*MdRelSourceIdentity)(void *context,const char *name,size_t bytes,bool concept);
/* Append one grounded atom after resolving all its named terms. A NULL
   resolution leaves the writer untouched and returns OK with bound false. */
MdRelStatus md_rel_bind_source_atom(const char *wire,size_t bytes,MdRelSourceIdentity resolve,
                                   void *context,MdWriter *out,bool *bound);

typedef struct {
    MdTruth truth;
    uint64_t support_facts, refutation_facts;
    uint64_t direct_support_facts, direct_refutation_facts;
    bool support_used[MD_MAX_TURNS], refutation_used[MD_MAX_TURNS];
} MdRelSourceResult;

enum { MD_REL_MATCH_SCALE = 1000000 };
typedef struct {
    bool opposite, script_components, exact_terms;
    uint64_t refutation[MD_REL_SOURCE_QUERY_LIMIT];
    unsigned strength[MD_REL_SOURCE_QUERY_LIMIT][MD_REL_SOURCE_FACT_LIMIT];
} MdRelDirectMatches;

/* The caller owns scope and the source spans supporting grounded input atoms.
   Evaluation admits no new state. Fact-mask bit i identifies facts[i]. Each
   surviving sign keeps one proof and its participating records, including rules.
   The direct masks give all exact source matches before priority resolution.
   An optional direct-match view compares terms in corresponding roles for a
   single polarity and identifies direct contradictions of partial matches.
   The scored matches do not enter the relation closure. */
MdRelStatus md_rel_support_sources(const MdRelSourceQuery *queries, size_t query_count,
                                   const MdRelSourceFact *facts, size_t fact_count,
                                   const MdRecorded *records, size_t record_count,
                                   MdRelConditionGate gate, void *context,
                                   MdRelSourceResult *results, MdRelDirectMatches *direct);

enum {
    MD_REL_DOCUMENT_LIMIT=128, MD_REL_DOCUMENT_PREMISES=8,
    MD_REL_DOCUMENT_BINDERS=8, MD_REL_DOCUMENT_MULTIPLE_BINDERS=2
};
typedef struct { const char *wire; size_t bytes; } MdRelDocumentPremise;
typedef struct {
    MdTruth truth;
    bool support_used[MD_REL_DOCUMENT_LIMIT], refutation_used[MD_REL_DOCUMENT_LIMIT];
} MdRelDocumentProof;

/* Evaluate the caller's identity-bound document atoms and finite ground rules.
   Indices identify original statements or rules by input order. Opposed
   derivations remain available as contested results within this document scope. */
MdRelStatus md_rel_support_document(const char *goal, size_t bytes,
                                    const MdRelDocumentPremise *items, size_t count,
                                    MdRelDocumentProof *out);

/* Formula nodes carry 論理 and 対象, with ground relation leaves. All
   temporary assumptions and their derivations are local to this evaluation. */
MdRelStatus md_rel_support_document_formula(const char *goal, size_t bytes,
                                            const MdRelDocumentPremise *items, size_t count,
                                            MdRelDocumentProof *out);

/* Plain document formulas can bind one variable with 論理, 変数 and 対象.
   Witnesses remain in this evaluation. The caller may admit nullary atoms. */
MdRelStatus md_rel_support_document_quantified(const char *goal, size_t bytes,
                                               const MdRelDocumentPremise *items, size_t count,
                                               bool allow_nullary, MdRelDocumentProof *out);

enum { MD_REL_DOCUMENT_CANDIDATES=8 };
typedef struct {
    size_t source, offset, bytes;
    MdTruth truth;
    bool support_used[MD_REL_DOCUMENT_LIMIT], refutation_used[MD_REL_DOCUMENT_LIMIT];
} MdRelDocumentCandidate;

typedef struct {
    MdRelDocumentProof proof;
    size_t candidate_count;
    bool candidates_limited;
    MdRelDocumentCandidate candidates[MD_REL_DOCUMENT_CANDIDATES];
    char antecedents[MD_WIRE_CAP];
} MdRelDocumentReview;

/* Review explicitly declared grounded routes with the exact queried head.
   Candidate offsets and lengths select normalized antecedent JSON in antecedents.
   Candidate proofs stay within this scope and never introduce premises. An
   incomplete optional review preserves the definitive document verdict.
   quantifier_depth selects the historical limits 0, 1 and 2 or the shared
   MD_REL_DOCUMENT_BINDERS limit for queries and material. Proof assumptions
   stay local to this review. */
MdRelStatus md_rel_support_document_review(const char *goal, size_t bytes,
                                           const MdRelDocumentPremise *items, size_t count,
                                           unsigned quantifier_depth, bool allow_nullary, MdRelDocumentReview *out);

typedef enum {
    MD_REL_TRACE_NONE, MD_REL_TRACE_DOCUMENT, MD_REL_TRACE_CONDITION,
    MD_REL_TRACE_AND_INTRO, MD_REL_TRACE_AND_ELIM, MD_REL_TRACE_OR_INTRO,
    MD_REL_TRACE_QUERY_ASSUME, MD_REL_TRACE_CASE_ASSUME, MD_REL_TRACE_IF_INTRO, MD_REL_TRACE_OR_ELIM,
    MD_REL_TRACE_ALL_INSTANCE, MD_REL_TRACE_LOCAL_WITNESS,
    MD_REL_TRACE_EXISTS_INTRO, MD_REL_TRACE_ALL_INTRO, MD_REL_TRACE_NEGATIVE_OR
} MdRelTraceOperation;

typedef const char *(*MdRelTraceLabel)(void *context, const char *key, bool predicate, size_t *bytes);
typedef struct {
    MdRelTraceOperation operation;
    char *formula;
    size_t source, scope, parent_count, parents[1+2*MD_REL_DOCUMENT_PREMISES];
} MdRelTraceNode;
typedef struct {
    MdRelTraceNode *nodes;
    size_t count, support, refutation;
    bool limited;
} MdRelDocumentTrace;

enum { MD_REL_TRACE_CAPTURE_LIMIT=32768 };

/* Only nodes reachable from the selected roots are returned. Row IDs are
   one-based and parents precede children. Zero means no root or scope.
   Document leaves use the original input index, with MD_REL_DOCUMENT_LIMIT
   serving as the no-source sentinel. Presentation labels do not affect proof
   selection. A limited graph preserves the ordinary review and has no rows. */
MdRelStatus md_rel_support_document_review_traced(const char *goal, size_t bytes,
                                                   const MdRelDocumentPremise *items, size_t count,
                                                   unsigned quantifier_depth, bool allow_nullary,
                                                   MdRelTraceLabel label, void *label_context,
                                                   MdRelDocumentReview *out, MdRelDocumentTrace *trace);
void md_rel_document_trace_free(MdRelDocumentTrace *trace);

enum { MD_REL_EXPLANATION_LIMIT=8 };
typedef struct {
    MdTruth observation;
    size_t count, ungrounded;
    bool used[MD_MAX_TURNS];
    char candidates[MD_WIRE_CAP];
} MdRelExplanations;

/* Instantiate active rule premises from a supported grounded observation.
   These are hypotheses only. The operation writes no facts or judgments. */
MdRelStatus md_rel_explanations_scoped(const MdJson *j,int atom,const MdRecorded *records,
                                      size_t count,MdRelConditionGate gate,void *context,
                                      MdRelExplanations *out);

#endif
