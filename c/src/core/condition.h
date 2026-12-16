#ifndef MINIDORA_CORE_CONDITION_H
#define MINIDORA_CORE_CONDITION_H

#include "../common/json.h"
#include "knowledge.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MD_CONDITION_NUMBER_LIMIT 22u
#define MD_CONDITION_UNIT_ID_LIMIT 64u

typedef enum {
    MD_TRUTH_UNKNOWN = 0,
    MD_TRUTH_TRUE = 1,
    MD_TRUTH_FALSE = 2,
    MD_TRUTH_CONFLICT = 3
} MdTruth;

typedef struct {
    MdTruth presence;
    bool known;
    bool has_unit;
    size_t value_length;
    char value[MD_CONDITION_NUMBER_LIMIT];
    char unit[MD_CONDITION_UNIT_ID_LIMIT + 1u];
} MdConditionValue;

/* Presence and numeric comparability are independent. UNKNOWN presence is not
   absence. A false callback result means the lookup itself failed. */
typedef bool (*MdConditionResolve)(void *context, const char *type, const char *id,
                                  size_t id_len, MdConditionValue *value);

bool md_integer_term(const MdJson *j, int term, int64_t *out);
bool md_condition_value_from_json(const MdJson *j, int term, MdConditionValue *out);
bool md_condition_value_from_integer(int64_t integer, MdConditionValue *out);

/* Null resolve validates expression shape with references left unresolved.
   A false return signifies an invalid expression or a lookup failure. */
bool md_condition_eval(const MdJson *j, int expression, MdConditionResolve resolve,
                       void *context, MdKnowledge *knowledge, MdTruth *out);

MdTruth md_truth_and(MdTruth a, MdTruth b);

#endif
