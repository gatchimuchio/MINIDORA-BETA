#ifndef MD_RELATION_DOCUMENT_H
#define MD_RELATION_DOCUMENT_H

#include "../internal.h"

enum { MD_REL_DOC_ALIAS_LIMIT = 32, MD_REL_DOC_WIRE_CAP = 8192 };

typedef enum { MD_REL_DOC_OK, MD_REL_DOC_INCOMPLETE, MD_REL_DOC_INVALID, MD_REL_DOC_LIMIT } MdRelDocStatus;

typedef struct { MdJsonSpan value, witness; } MdRelDocField;

typedef struct {
    MdJsonSpan name;
    MdRelDocField id;
    char key[65];
} MdRelDocAlias;

typedef struct {
    const char *source;
    size_t bytes, body;
    MdRelDocField system, time, condition;
    MdRelDocAlias aliases[MD_REL_DOC_ALIAS_LIMIT];
    size_t alias_count;
    MdJsonSpan problem;
} MdRelDocHeader;

/* Fields refer to immutable attachment bytes owned by the caller. Repeated
   agreeing declarations retain their first witness. */
MdRelDocStatus md_rel_doc_header(const char *source, size_t bytes, MdRelDocHeader *out);
bool md_rel_doc_scope_equal(const MdRelDocHeader *a, const MdRelDocHeader *b);
bool md_rel_doc_share_id(const MdRelDocHeader *a, const MdRelDocHeader *b);

/* A query role must name an entity explicitly declared by this attachment. */
MdRelDocStatus md_rel_doc_goal(const MdRelDocHeader *header, const char *text, size_t bytes,
                               char wire[MD_REL_DOC_WIRE_CAP], size_t *written, uint32_t *alias_mask);
/* The versioned formula form preserves grounded connectives as a tree. */
MdRelDocStatus md_rel_doc_formula_goal(const MdRelDocHeader *header, const char *text, size_t bytes,
                                       char wire[MD_REL_DOC_WIRE_CAP], size_t *written, uint32_t *alias_mask);

/* Parsed session-local material is evaluation input. It can confer no
   action authority and writes no session facts. The wire is callback-local.
   The caller must discard emitted material if the scan returns an error. */
typedef bool (*MdRelDocVisit)(void *context, const char *wire, size_t bytes,
                              MdJsonSpan witness, uint32_t alias_mask);
MdRelDocStatus md_rel_doc_each(const MdRelDocHeader *header, MdRelDocVisit visit,
                               void *context, size_t *skipped);
MdRelDocStatus md_rel_doc_each_formula(const MdRelDocHeader *header, MdRelDocVisit visit,
                                       void *context, size_t *skipped);

#endif
