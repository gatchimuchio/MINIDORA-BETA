#ifndef MINIDORA_CORE_CONDITION_H
#define MINIDORA_CORE_CONDITION_H

#include "../common/json.h"
#include "knowledge.h"
#include <stdint.h>

typedef enum {
    MD_TRUTH_UNKNOWN = 0,
    MD_TRUTH_TRUE = 1,
    MD_TRUTH_FALSE = 2,
    MD_TRUTH_CONFLICT = 3
} MdTruth;

/* Presence and numeric value are independent. A successful lookup may find a
   term without resolving it as an integer. UNKNOWN presence is not absence.
   A false callback result means the lookup itself failed. */
typedef bool (*MdConditionResolve)(void *context, const char *type, const char *id,
                                  size_t id_len, MdTruth *presence,
                                  bool *known, int64_t *value);

bool md_integer_term(const MdJson *j, int term, int64_t *out);

/* Null resolve validates expression shape with references left unresolved.
   A false return signifies an invalid expression or a lookup failure. */
bool md_condition_eval(const MdJson *j, int expression, MdConditionResolve resolve,
                       void *context, MdKnowledge *knowledge, MdTruth *out);

MdTruth md_truth_and(MdTruth a, MdTruth b);

#endif
