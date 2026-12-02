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
