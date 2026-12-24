/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_CONTRACT_H
#define MD_CHAT_CONTRACT_H
enum { OUT_SENTENCES,OUT_PARAGRAPHS,OUT_WORDS,OUT_CHARACTERS,OUT_BULLETS,
       OUT_LINES,OUT_NUMBERED,OUT_ITEMS,OUT_UPPER_WORDS,OUT_LOWER_WORDS,
       OUT_LETTERS,OUT_DIGITS,OUT_TITLES,OUT_HIGHLIGHTS,OUT_PLACEHOLDERS,OUT_UNITS };
typedef struct {size_t min,max;bool active;} OutRange;
/* Independent output predicates, evaluated on the actual serialized text.
 * A scoped rule quantifies every nonempty unit of the chosen scope.
 * Text and character matches preserve case; words match ASCII case
 * insensitively at token boundaries. No rule invents domain content. */
typedef enum { OS_ALL,OS_SENTENCE,OS_PARAGRAPH,OS_LINE,OS_ITEM } OutScope;
typedef enum { OM_UNIT,OM_WORD,OM_TEXT,OM_CHAR,OM_PREFIX,OM_SUFFIX,OM_SECTION,OM_POSTSCRIPT,OM_PARA_START,OM_PARA_DIVIDER,OM_LANGUAGE } OutMeasure;
typedef struct {OutScope scope;OutMeasure measure;int unit;char *literal;OutRange range;} OutRule;
#define OUT_RULE_MAX 48
typedef struct {
    OutRange range[OUT_UNITS];
    OutRule rules[OUT_RULE_MAX];size_t rule_count;
    char *request,*prefix,*suffix;
    bool handled,english,json,quoted,no_comma,bullets,numbered,contradictory,unparsed_constraint;
    bool uppercase,lowercase,additive,reset,deictic,status_owner; /* revision controls, not output predicates */
    unsigned owner; /* 0 new answer, 1 previous response, 2 draft */
} OutContract;
bool contract_parse(const char *input,OutContract *c);
/* Zero means no explicit language. Nonzero is the lexical language ID + 1. */
unsigned contract_locale(const OutContract *c);
/* An explicit continuation wrapper owns only the new request body. */
const char *contract_continuation_body(const char *input);
/* Explicitly scoped output controls only; no prior-answer ownership. */
bool contract_controls(const char *input,OutContract *c);
void contract_free(OutContract *c);
bool contract_clone(const OutContract *c,OutContract *out);
bool contract_update(OutContract *c,const OutContract *change);
/* Remove only selected predicate axes; all other conditions retain their meaning. */
bool contract_remove(OutContract *c,const OutContract *axes);
bool contract_intersect(OutContract *c,const OutContract *other);
/* Adopted content and its output contract are distinct from the printed
 * result. The snapshot never stores an unaccepted diagnostic surface. */
typedef struct {char *base;OutContract format;} FormSnapshot;
void form_snapshot_free(FormSnapshot *s);
bool form_snapshot_equal(const FormSnapshot *a,const FormSnapshot *b);
bool form_snapshot_set(FormSnapshot *s,const char *base,const OutContract *format);
bool contract_realize(const OutContract *c,const char *content,char **result,bool *satisfied,char **observation);
/* Independent pure verification; realization can compare multiple
   semantics-preserving surfaces against the same predicate set. */
/* Pure measurements shared by a generation planner and final verifier.
 * When word_supported is false, a word count is not certified. */
bool contract_measure(const char *content,size_t counts[OUT_UNITS],bool *word_supported);
bool contract_verify(const OutContract *c,const char *content,bool *satisfied,char **observation);
/* Compare independently fulfilled predicates without changing content. */
bool contract_surface_relation(const OutContract *c,const char *old,const char *next,bool *no_loss,bool *better);
/* Ordered meaning units. Each alternative is authorized by the caller as
 * a realization of the same content; the composer never drops a unit. */
#define SURFACE_UNITS 40
#define SURFACE_ALTS 4
typedef struct {const char *alt[SURFACE_ALTS];size_t count;const char *join;} SurfaceUnit;
typedef struct {SurfaceUnit units[SURFACE_UNITS];size_t n;} SurfacePlan;
bool contract_compose(const OutContract *c,const SurfacePlan *p,char **base,char **result,bool *satisfied,char **observation);
/* Explicit session-local response format. A standing control never
 * becomes conversation content, source evidence, or a saved draft. */
typedef enum { STANDING_NONE,STANDING_CHANGE,STANDING_REPLACE,STANDING_CLEAR,
               STANDING_STATUS,STANDING_ONCE,STANDING_TEMPORARY,STANDING_CANCEL_TEMP,STANDING_REMOVE,STANDING_INVALID } StandingKind;
typedef struct {StandingKind kind;OutContract change;char *request;size_t remaining;bool english;} StandingRequest;
bool standing_request(const char *input,StandingRequest *r);
void standing_request_free(StandingRequest *r);
/* Stable predicate description for the HDS state transition; no source
 * text is evaluated as a new instruction. */
bool contract_description(const OutContract *c,ChatBuf *b,bool english);
#endif
