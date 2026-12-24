/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_SEMANTIC_H
#define MD_CHAT_SEMANTIC_H
/* Meaning coordinates, not answers. A program can consume independent
 * requests in any order; surface wording and order remain in these frames. */
#define SEM_MAX 8
typedef enum { SEM_LOOKUP, SEM_VERIFY, SEM_REVERSE } SemOperation;
typedef enum { SEM_PROSE, SEM_BRIEF, SEM_BULLETS, SEM_TABLE } SemStyle;
typedef struct {
    SemOperation op;
    char *subject,*relation,*expected; /* reverse: subject is a class constraint */
    bool negative;
} SemFrame;
typedef struct {
    SemFrame frames[SEM_MAX];
    size_t count;
    bool english,handled,ambiguous,contextual;
    SemStyle style;
} SemPlan;
typedef struct {char *subjects[SEM_MAX];size_t count;char *relation;size_t active;bool active_valid;} SemFocus;
void sem_focus_free(SemFocus *f);
void sem_focus_set(SemFocus *f,const char *const *subjects,size_t n,const char *relation);
void sem_focus_select(SemFocus *f,const char *const *subjects,size_t n,const char *relation);
void sem_plan_free(SemPlan *p);
bool sem_parse(const Knowledge *k,const char *input,const SemFocus *focus,SemPlan *p);
bool sem_reverse(const Knowledge *k,const SemFrame *f,bool english,Evidence *e);
bool sem_translate(const Knowledge *k,const SemFocus *focus,const char *input,bool *handled,Evidence *e);
bool sem_render(ChatBuf *b,const Knowledge *k,const SemPlan *p,const MdDecisionResult *d,const size_t *mapping);
typedef struct {char *subject,*predicate,*source;bool universal,negative;} LogicTerm;
#define LOGIC_MAX 32
typedef struct {LogicTerm premises[LOGIC_MAX],question;size_t n;bool handled,english,valid;} LogicTask;
void logic_term_free(LogicTerm *t);
bool logic_term_parse(const Knowledge *k,const char *raw,bool en,bool question,LogicTerm *out);
void logic_free(LogicTask *t);
bool logic_parse(const Knowledge *k,const char *input,const LogicTask *prior,LogicTask *t);
bool logic_evidence(const LogicTask *t,Evidence *e);
bool logic_render(ChatBuf *b,const LogicTask *t,const Evidence *e,const MdDecisionItem *it);
typedef struct {Knowledge facts;char *question;size_t parsed,skipped;bool handled,session;} PassageTask;
bool passage_parse(const Knowledge *vocabulary,const char *input,PassageTask *task);
void passage_free(PassageTask *task);
bool passage_header(const char *input);
const char *passage_question_payload(const char *input);
bool passage_request(const char *input,char **body,char **question,bool *handled);
bool passage_question(const char *input);
bool passage_nominal_facts(const Knowledge *vocabulary,Knowledge *out,const char *text,const char *raw);
bool passage_fact(const Knowledge *vocabulary,Knowledge *out,const char *raw);
/* Session reference: input material is distinct from a generated draft. */
typedef enum {REF_NONE,REF_SET,REF_SHOW,REF_CLEAR,REF_ASK,REF_FIND,REF_SUMMARY,REF_BULLETS,REF_TABLE} ReferenceKind;
typedef struct {ReferenceKind kind;const char *payload;bool english;} ReferenceRequest;
typedef struct {char *text;PassageTask passage;SemFocus focus;} ReferenceDoc;
ReferenceRequest reference_parse(const char *input);
bool reference_build(const Knowledge *vocabulary,const char *text,ReferenceDoc *doc);
void reference_free(ReferenceDoc *doc);
bool reference_find(const ReferenceDoc *doc,const char *phrase,char **result);

/* Quotation-aware sentence separation. Caller must not split text payloads. */
/* Closing a terminal quotation can also close its containing sentence. */
bool lang_nonterminal_period(const char*begin,const char*period);
bool lang_quote_boundary(const char *begin,const char *close,const char *after);
size_t lang_sentences(const char *text,char **parts,size_t cap);
/* Notes additionally allow semicolon separators outside literal quotations. */
size_t lang_notes(const char *text,char **parts,size_t cap);
#endif
