/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_U_GEN_PRIVATE_H
#define MD_CHAT_U_GEN_PRIVATE_H
#include "chat_internal.h"
#include "chat_u_gen.h"
#define UG_MAX_ITEMS 128
#define UG_MAX_TERM 2048
#define UG_MAX_TOPIC 256
#define UG_MAX_OUTPUT 32768
typedef enum {UG_EN,UG_FR,UG_ES,UG_PT,UG_IT,UG_RU,UG_HI,UG_ZH,UG_JA,UG_LOCALES} UgLocale;
typedef enum {
 UG_NONE,UG_SORT,UG_REVERSE,UG_UNIQUE,UG_SORT_LENGTH,UG_FIRST,UG_LAST,UG_INDEX,
 UG_COUNT,UG_EXCLUDE,UG_SELECT,UG_JOIN,UG_UPPER,UG_LOWER,UG_TRIM,UG_NUMBERED,
 UG_BULLETS,UG_CSV,UG_JSON,UG_MARKDOWN,UG_REPLACE,UG_PREFIX,UG_SUFFIX,
 UG_REMOVE,UG_SPLIT,UG_ACROSTIC,UG_ROTATE,UG_INTERLEAVE,UG_SORT_NUMERIC,UG_DROP_FIRST,UG_DROP_LAST,UG_EVERY,UG_RANGE,UG_STARTS,UG_ENDS,UG_NUM_FILTER,UG_LENGTH_FILTER,UG_EXACT,UG_NOT_EXACT,UG_NOT_STARTS,UG_NOT_ENDS,
 UG_AGG_SUM,UG_AGG_MEAN,UG_AGG_MIN,UG_AGG_MAX,UG_AGG_MEDIAN,UG_AGG_RANGE,UG_AGG_POPVAR,UG_AGG_SAMPLEVAR,UG_AGG_POPSD,UG_AGG_SAMPLESD,UG_MAP_LENGTH,UG_MAP_CUMSUM,UG_MAP_DIFF,UG_MAP_ABS,UG_MAP_FREQ,UG_ONCE,UG_REPEATED,
 UG_SET_UNION,UG_SET_INTERSECTION,UG_SET_DIFFERENCE,UG_SET_SYMMETRIC,UG_BAG_UNION,UG_BAG_INTERSECTION,UG_BAG_DIFFERENCE,UG_BAG_SUM,UG_SET_SUBSET,UG_SET_EQUAL,UG_SET_DISJOINT,UG_BAG_SUBSET,UG_BAG_EQUAL,
 UG_PAIR_ADD,UG_PAIR_SUB,UG_PAIR_MUL,UG_PAIR_DIV,UG_PAIR_MIN,UG_PAIR_MAX,
 UG_PAIR_DOT,UG_PAIR_MANHATTAN,UG_PAIR_EUCLIDEAN,UG_PAIR_COV_POP,UG_PAIR_COV_SAMPLE,UG_PAIR_CORRELATION
} UgOperation;
typedef enum {UG_UNIT_LIST,UG_UNIT_SENTENCE,UG_UNIT_LINE,UG_UNIT_WORD,UG_UNIT_PARAGRAPH} UgUnit;
typedef enum {
 UG_GEN_NONE,UG_FAQ,UG_INTERVIEW,UG_DISCUSSION,UG_CHECKLIST,UG_AGENDA,UG_OUTLINE,
 UG_LESSON,UG_TITLES,UG_DEBATE,UG_BRAINSTORM,UG_REFLECTION,UG_WORKSHOP,
 UG_MESSAGE,UG_GEN_COUNT
} UgGenre;
typedef enum {UG_NO_ACT,UG_GRATITUDE,UG_APOLOGY,UG_INVITATION,UG_REMINDER,UG_REQUEST,UG_CONGRATULATION,UG_DECLINATION,UG_ACT_COUNT} UgAct;
typedef struct {char *v[UG_MAX_ITEMS];size_t n;} UgItems;
typedef enum {UG_CMP_EQ,UG_CMP_NE,UG_CMP_LT,UG_CMP_LE,UG_CMP_GT,UG_CMP_GE} UgComparison;
typedef struct {
 UgOperation op;UgUnit unit;UgLocale locale;bool recognized,valid,descending,casefold;
 char *source,*term,*second;size_t n,limit;bool previous;UgComparison comparison;
} UgTransform;
typedef struct {
 UgGenre genre;UgLocale locale;UgAct act;bool recognized,valid;
 char *topic,*recipient,*action;size_t count;bool explicit_count;
} UgWriting;
const char *ug_operation_key(UgOperation op);
const char *ug_unit_key(UgUnit unit);
const char *ug_genre_key(UgGenre g);
const char *ug_act_key(UgAct act);
bool ug_case_equal(const char *a,const char *b);
bool ug_starts(const char *a,const char *b);
bool ug_ends(const char *a,const char *b);
const char *ug_find(const char *a,const char *b);
char *ug_clean(const char *s);
bool ug_silent_punct(const char *s);
bool ug_parse_count(const char *s,UgLocale l,size_t *count,size_t *bytes);
bool ug_take_alias(const char **s,const char *aliases);
bool ug_has_alias(const char *s,const char *aliases);
char *ug_operand(const char *s,size_t n);
const char *ug_colon(const char *s,size_t *width);
bool ug_items_parse(const char *source,UgUnit unit,UgItems *items);
void ug_items_free(UgItems *items);
bool ug_items_add(UgItems *items,const char *a,size_t n);
bool ug_transform_command(const char *head,UgTransform *p);
bool ug_prior_command(const char *input,char **command);
bool ug_transform_contract(UgOperation terminal,const OutContract *format,UgAnswer *out);
bool ug_pipeline(const char *input,const char *previous,const OutContract *format,UgAnswer *out);
bool ug_transform_parse(const char *input,const char *previous,UgTransform *p);
void ug_transform_free(UgTransform *p);
bool ug_transform_render(const UgTransform *p,char **text,bool *complete);
bool ug_binary_operation(UgOperation op);
bool ug_binary_predicate(UgOperation op);
bool ug_pair_scalar(UgOperation op);
bool ug_binary_items(UgOperation op,const char *source,UgItems *items,bool *valid);
bool ug_binary_answer(const UgTransform *p,const char *source,char **text,bool *complete);
bool ug_decimal(const char *s,long double *out);
size_t ug_scalar_count(const char *s);
const char *ug_comparison_key(UgComparison op);
bool ug_is_reduction(UgOperation op);
bool ug_reduce_sequence(UgOperation op,const UgItems *items,char **text,bool *complete);
bool ug_map_sequence(UgOperation op,UgItems *items,bool *complete);
bool ug_transform_order(const UgTransform *p,UgItems *items);
bool ug_transform_select(const UgTransform *p,UgItems *items,bool *complete);
bool ug_transform_text(const UgTransform *p,char **text,bool *complete);
bool ug_transform_layout(const UgTransform *p,const UgItems *items,char **text);
bool ug_writing_parse(const char *input,UgWriting *p);
void ug_writing_free(UgWriting *p);
typedef enum {UG_ONLY_NONE,UG_ONLY_QUESTIONS,UG_ONLY_TITLES,UG_ONLY_ANSWERS} UgOnly;
typedef struct {bool line_each,plain,recognized;UgOnly only;OutContract out;} UgControls;
bool ug_conditions(const char *input,char **base,UgControls *controls);
void ug_controls_free(UgControls *p);
bool ug_writing_generate(const Knowledge *k,const UgWriting *p,const OutContract *format,const UgControls *controls,
                         char **text,bool *complete);
bool ug_message_generate(const UgWriting *p,ChatBuf *b);
/* Internal exact-layout search over already authorized surface variants. */
bool ug_layout_search(const OutContract *c,const SurfacePlan *p,const char *join,char **text,bool *complete);
size_t ug_genre_role_count(UgGenre genre);
bool ug_genre_role(const UgWriting *p,size_t i,ChatBuf *b,bool compact);
bool ug_domain_role(const UgWriting *p,size_t i,ChatBuf *b,bool *found);
bool ug_fact_role(const Knowledge *k,const UgWriting *p,size_t i,ChatBuf *b,bool *found);
#endif
