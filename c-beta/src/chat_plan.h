/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_PLAN_H
#define MD_CHAT_PLAN_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
/* Domain-independent finite state planner. Conditions are conjunctive
 * positive/negative masks. Action labels are opaque to the planner. */
#define MD_PLAN_MAX_STEPS 64
typedef struct {
    uint64_t require,forbid,add,remove;
    unsigned label;
} MdPlanAction;
typedef struct {
    unsigned actions[MD_PLAN_MAX_STEPS];
    uint64_t states[MD_PLAN_MAX_STEPS+1];size_t count,visited;
    bool found,exhausted;
} MdPlanPath;
bool plan_solve(uint64_t initial,uint64_t goal,uint64_t forbid,const MdPlanAction *actions,size_t n,MdPlanPath *out);
#endif
