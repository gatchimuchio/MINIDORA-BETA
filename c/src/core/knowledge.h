#ifndef MINIDORA_KNOWLEDGE_H
#define MINIDORA_KNOWLEDGE_H

#include <stdbool.h>
#include <stddef.h>

typedef struct MdKnowledge MdKnowledge;
#define MD_KNOWLEDGE_PATH_LIMIT 32768u
typedef enum MdKnowledgeStatus {
    MD_KNOW_OK,
    MD_KNOW_UNKNOWN,
    MD_KNOW_EXPIRED,
    MD_KNOW_OUT_OF_SCOPE,
    MD_KNOW_IO,
    MD_KNOW_INVALID,
    MD_KNOW_LIMIT
} MdKnowledgeStatus;

/* JSON bytes are available during this call only. Byte offsets start at zero
   in base.jsonl and lengths exclude the trailing LF. Returning false stops the
   lookup with MD_KNOW_LIMIT. Do not use earlier callbacks on a lookup error. */
typedef bool (*MdKnowledgeVisit)(void *context, const char *jsonl,
                                 size_t byte_offset, size_t byte_length,
                                 MdKnowledgeStatus applicability);

/* Read the pack metadata and retain read-only streams until close. The same
   instance belongs to one session and must not be used concurrently. */
MdKnowledge *md_knowledge_open(const char *utf8_pack_dir);
/* Resolve the pack beside the executable's ../data/knowledge directory. A
   caller may supply argv[0] where the platform needs it; NULL uses the process
   image path. */
bool md_knowledge_default_directory(char *out, size_t capacity,
                                    const char *program);
MdKnowledge *md_knowledge_open_default(void);
void md_knowledge_close(MdKnowledge *knowledge);
const char *md_knowledge_generation(const MdKnowledge *knowledge);

/* Resolve a bounded exact topic and purpose to indexed vocabulary. Strict
   mechanism queries require a causal, procedural, or rule relation. This
   selects a relation key only; the subsequent lookup checks evidence. */
bool md_knowledge_topic(MdKnowledge *knowledge, const char *topic, size_t length,
                        const char *purpose, bool strict_mechanism,
                        char concept[64], char relation[64]);
/* Resolve a display alias from the same generation-bound vocabulary. */
bool md_knowledge_concept_alias(MdKnowledge *knowledge, const char *concept, bool english,
                                char *out, size_t capacity);

/* Resolve an exact scope and counted property to a unique indexed relation.
   An empty unit means scalar cardinality. A nonempty unit must agree with
   the adopted quantity's unit. The core still decides evidence applicability. */
bool md_knowledge_quantity_topic(MdKnowledge *knowledge, const char *topic, size_t topic_length,
                                 const char *property, size_t property_length,
                                 char concept[64], char relation[64], char unit[64]);
bool md_knowledge_quantity_value(const char *value, const char *unit);

/* Identify a unit from a complete spelling. Conversion still requires a verified ratio. */
bool md_knowledge_unit(MdKnowledge *knowledge, const char *text, size_t length, char concept[64]);
bool md_knowledge_table_unit(MdKnowledge *knowledge,const char *text,size_t length,char out[64]);
const char *md_knowledge_unit_symbol(const char *concept);

/* A null generation selects the loaded generation. A null domain selects
   "general". A record with explicit dates needs an as_of date (YYYY-MM-DD).
   One or more applicable records yields OK; consult each candidate's status. */
MdKnowledgeStatus md_knowledge_lookup(
    MdKnowledge *knowledge, const char *concept, const char *relation,
    const char *generation, const char *as_of, const char *domain,
    MdKnowledgeVisit visit, void *context);
MdKnowledgeStatus md_knowledge_lookup_id(
    MdKnowledge *knowledge, const char *id, const char *generation,
    const char *as_of, const char *domain,
    MdKnowledgeVisit visit, void *context);
/* Find records whose relation value points to the requested concept. */
MdKnowledgeStatus md_knowledge_lookup_inverse(
    MdKnowledge *knowledge, const char *concept, const char *relation,
    const char *generation, const char *as_of, const char *domain,
    MdKnowledgeVisit visit, void *context);

#endif
