#ifndef MD_GOAL_H
#define MD_GOAL_H
#include "special_math.h"

enum { MD_GOAL_STEP_LIMIT=16 };

typedef enum {
    MD_GOAL_MISSING, MD_GOAL_NUMBER, MD_GOAL_TEXT, MD_GOAL_BOOLEAN,
    MD_GOAL_DOCUMENT, MD_GOAL_JUDGMENT, MD_GOAL_QUANTITY, MD_GOAL_JSON
} MdGoalValueKind;

typedef struct MdGoalStorage MdGoalStorage;

typedef struct {
    MdGoalValueKind kind;
    size_t data_offset, data_bytes;
    size_t unit_offset, unit_bytes;
} MdGoalValue;

/* The core resolves only existing records in the current conversation.
   A held read sets a reason without producing an intermediate value. */
typedef MdStatus (*MdGoalRead)(void *context,MdGoalStorage *storage,MdGoalValueKind source,const char *id,
                                const char *pointer,MdGoalValue *value,MdWriter *evidence,
                                const char **reason);
/* Values share a lazily grown, step-bounded arena for the whole evaluation. */
bool md_goal_value_set(MdGoalStorage *storage,MdGoalValue *out,MdGoalValueKind kind,
                       const char *bytes,size_t length);
bool md_goal_read_value(MdGoalStorage *storage,const MdJson *j,int n,bool typed_result,
                        MdGoalValue *out);

/* The rule graph, goal, validation and policy belong to the initial request.
   Each revision supplies a complete set of current inputs. */
MdStatus md_goal_evaluate(const MdJson *program,int definition,const MdJson *current,int update,
                          const MdJson *previous,int previous_inputs,bool typed,
                          MdGoalRead reader,void *context,MdMathResult *result,MdWriter *output);
bool md_goal_revision_accepted(const char *reason);
#endif

