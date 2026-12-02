#ifndef MD_GOAL_H
#define MD_GOAL_H
#include "special_math.h"

/* Each revision supplies a complete set of numeric inputs. The rule graph,
   goal, validation and policy always belong to the initial request. */
MdStatus md_goal_evaluate(const MdJson *program, int definition,
                          const MdJson *current, int update,
                          const MdJson *previous, int previous_inputs, MdMathResult *result);
bool md_goal_revision_accepted(const char *reason);
#endif
