#ifndef MD_SPECIAL_DECISION_H
#define MD_SPECIAL_DECISION_H

#include "special_math.h"
#include "document.h"

typedef enum { MD_DECISION_WORK_PLAN, MD_DECISION_OPTIONS } MdDecisionOperation;

/* Evaluate a bounded plan or candidate comparison without scheduling actions.
   An optional update changes explicit fields in the same source definition.
   A successful computation returns the effective definition in evidence. */
MdStatus md_decision_evaluate(MdKnowledge *pack, const MdJson *base, int object,
                               MdDecisionOperation operation, const MdJson *changes,
                               int update, MdMathResult *result);
const char *md_decision_attached_update(MdKnowledge *pack, const MdJson *base, int object,
                                       const char *candidate, const char *property, const char *text,
                                       const MdBoundFieldObservation *facts, MdWriter *update);

#endif
