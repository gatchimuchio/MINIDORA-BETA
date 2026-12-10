#ifndef MD_RELATION_DOCUMENT_H
#define MD_RELATION_DOCUMENT_H

#include "../internal.h"

enum {
    MD_REL_DOC_ALIAS_LIMIT = 32, MD_REL_DOC_LOCAL_NAME_LIMIT = 256, MD_REL_DOC_WIRE_CAP = 8192,
    /* Reserve room for the assertion and its exception until the complete
       statement is accepted. Neither draft consumes the accepted limit. */
    MD_REL_DOC_LOCAL_NAME_CAP = MD_REL_DOC_LOCAL_NAME_LIMIT + 2*64*4
};

typedef enum { MD_REL_DOC_OK, MD_REL_DOC_INCOMPLETE, MD_REL_DOC_INVALID, MD_REL_DOC_LIMIT } MdRelDocStatus;

typedef struct { MdJsonSpan value, witness; } MdRelDocField;

/* key is a transient NUL-terminated digest. label and time refer to stable
   input bytes. suffix, if present, is static canonical predicate text.
   A visitor may collect labels for alternatives the parser later discards.
   It cannot supply or modify any identity or premise. On failure it should
   retain its error for the caller even if the parser tries another reading. */
typedef bool (*MdRelDocLabelVisit)(void *context,const char key[65],const char *label,size_t label_bytes,
                                   const char *suffix,const char *time,size_t time_bytes,bool relation);

typedef enum {
    MD_REL_DOC_ISSUE_HEADING,
    MD_REL_DOC_ISSUE_UNREAD,
    MD_REL_DOC_ISSUE_PRECEDING_CONDITION,
    MD_REL_DOC_ISSUE_UNADOPTED_EXCEPTION,
    MD_REL_DOC_ISSUE_INLINE_EXCEPTION
} MdRelDocIssue;

/* Raw is a half-open UTF-8 byte range in the supplied attachment, with
   outer whitespace intact and the clause separator excluded. Issues are
   emitted in document order. Discard them if the material scan fails. */
typedef void (*MdRelDocIssueVisit)(void *context, MdRelDocIssue issue, MdJsonSpan raw);

typedef struct {
    MdJsonSpan name;
    MdRelDocField id;
    char key[65];
} MdRelDocAlias;

typedef struct {
    char scope[65], keys[MD_REL_DOC_LOCAL_NAME_CAP][65];
    size_t count;
    bool full;
} MdRelDocLocalNames;

typedef struct {
    const char *source;
    size_t bytes, body;
    MdRelDocField system, time, condition;
    union {
        MdRelDocAlias aliases[MD_REL_DOC_ALIAS_LIMIT];
        MdRelDocLocalNames names;
    };
    size_t alias_count;
    MdJsonSpan problem;
    bool local, premise_scope, nullary, attribution;
    unsigned quantifier_depth;
    MdRelDocLabelVisit label_visit;
    void *label_context;
    MdRelDocIssueVisit issue_visit;
    void *issue_context;
} MdRelDocHeader;

/* Fields refer to immutable attachment bytes owned by the caller. Repeated
   agreeing declarations retain their first witness. */
MdRelDocStatus md_rel_doc_header(const char *source, size_t bytes, MdRelDocHeader *out);

/* The evidence reader uses the same declarations without applying scoped
   document limits to undeclared text. INCOMPLETE with local=true means no
   declarations. All three scope fields are required for OK. */
MdRelDocStatus md_rel_doc_evidence_scope(const char *source,size_t bytes,MdRelDocHeader *out);
/* A complete scope key outlives the parsed body. The concept name is already
   normalized by the relation parser. Existing declared entity keys are unchanged. */
bool md_rel_doc_scope_key(const MdRelDocHeader *header,char key[65]);
bool md_rel_doc_concept_key(const char scope[65],const char *name,size_t bytes,char key[65]);
/* A plain single attachment can supply names only to its own evaluation.
   Declaration-like headers must pass md_rel_doc_header independently. */
MdRelDocStatus md_rel_doc_local_header(const char *source, size_t bytes, MdRelDocHeader *out);
/* Assign a sealed premise-set namespace before reading a plain document.
   Subject history stays local. Any unread clause prevents strict use. */
bool md_rel_doc_set_premise_scope(MdRelDocHeader *header, const char digest[65]);
/* The current request grammar may enable binding inside this local attachment. */
void md_rel_doc_enable_quantification(MdRelDocHeader *header);
/* The caller must restrict this to an independent document or explicit premises. */
void md_rel_doc_enable_multiple_quantification(MdRelDocHeader *header);
/* Extend query and material binding in the same allowed scope. */
void md_rel_doc_enable_extended_quantification(MdRelDocHeader *header);
/* Permit zero-argument predicates within a plain document evaluation. */
void md_rel_doc_enable_nullary(MdRelDocHeader *header);
/* Admit quoted attribution as a scoped claim by its speaker. */
void md_rel_doc_enable_attribution(MdRelDocHeader *header);
void md_rel_doc_enable_labels(MdRelDocHeader *header, MdRelDocLabelVisit visit, void *context);
void md_rel_doc_enable_issues(MdRelDocHeader *header, MdRelDocIssueVisit visit, void *context);
bool md_rel_doc_scope_equal(const MdRelDocHeader *a, const MdRelDocHeader *b);
bool md_rel_doc_share_id(const MdRelDocHeader *a, const MdRelDocHeader *b);

/* A query role must name an entity explicitly declared by this attachment. */
MdRelDocStatus md_rel_doc_goal(const MdRelDocHeader *header, const char *text, size_t bytes,
                               char wire[MD_REL_DOC_WIRE_CAP], size_t *written, uint32_t *alias_mask);
/* The versioned formula form preserves grounded connectives as a tree. */
MdRelDocStatus md_rel_doc_formula_goal(MdRelDocHeader *header, const char *text, size_t bytes,
                                       char wire[MD_REL_DOC_WIRE_CAP], size_t *written, uint32_t *alias_mask);

/* Parsed session-local material is evaluation input. It can confer no
   action authority and writes no session facts. The wire is callback-local.
   The caller must discard emitted material if the scan returns an error. */
typedef bool (*MdRelDocVisit)(void *context, const char *wire, size_t bytes,
                              MdJsonSpan witness, uint32_t alias_mask);
MdRelDocStatus md_rel_doc_each(const MdRelDocHeader *header, MdRelDocVisit visit,
                               void *context, size_t *skipped);
MdRelDocStatus md_rel_doc_each_formula(MdRelDocHeader *header, MdRelDocVisit visit,
                                       void *context, size_t *skipped);

#endif
