#ifndef MD_GROUNDING_H
#define MD_GROUNDING_H

#include "../internal.h"

typedef struct {
    const char *concept, *relation, *generation, *reason;
    char sources[4096];
    char value[1536];
    bool adopted, conditions_unresolved;
} MdGrounding;

MdStatus md_ground_knowledge(MdKnowledge *pack, const MdJson *request, int operation,
                             MdGrounding *grounding);
MdStatus md_ground_knowledge_inverse(MdKnowledge *pack, const char *concept, const char *relation,
                                     const char *generation, const char *as_of, const char *domain,
                                     MdGrounding *grounding);
void md_write_grounding(MdWriter *writer, const MdGrounding *grounding);

#endif
