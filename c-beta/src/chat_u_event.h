/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_U_EVENT_H
#define MD_CHAT_U_EVENT_H
#include "chat_internal.h"
#include <stdbool.h>
/* 内部意味座標。各範囲は原文の観測された語境界への参照。
 * 述語は日本語正準キー、英語の語順・XML表現ではない。採否は既存決定コア。
 * この射影は確定資料の候補だけを返す。無観測 != 否定。 */
#define UE_MAX_TOKENS 192u
#define UE_WORD_MAX 72u
#define UE_MAX_FRAMES 24u
typedef struct {const char *a,*z;char k[UE_WORD_MAX];bool name,num;} UEWord;
typedef struct {UEWord w[UE_MAX_TOKENS];size_t n;const char *a,*z;bool bad,quotation,question;} UETokens;
typedef struct {size_t a,z;} UESpan;
typedef enum {UE_SUBJECT,UE_OBJECT,UE_PLACE,UE_TIME,UE_DESTINATION,UE_ORIGIN,UE_RECIPIENT,UE_CAUSE,UE_MANNER,UE_INSTRUMENT,UE_COMPLEMENT,UE_PURPOSE,UE_TOPIC,UE_AMOUNT,UE_ROLES} UERole;
typedef enum {UE_ANY,UE_PRESENT,UE_PAST,UE_FUTURE} UETense;
typedef enum {UE_UNKNOWN,UE_BASE,UE_THIRD,UE_PRETERITE,UE_PARTICIPLE,UE_PROGRESS} UEForm;
enum {UE_MOVE=1u,UE_TRANSFER=2u,UE_ABSTRACT=4u,UE_SPEECH=8u,UE_STATIVE=16u,UE_CREATION=32u,UE_RECEPTION=64u,UE_INTRANS=128u,UE_DATIVE=256u,UE_MATERIAL=512u};
typedef struct {const char *key;unsigned traits;const char *base;const char *forms;const char *nominal;const char *agent;} UELex;
typedef struct {const UELex *lex;UEForm form;size_t end,particle;} UEVerb;
typedef struct {const UELex *lex;UESpan slot[UE_ROLES],action,proof,subject_alias;size_t particle;UETense tense;bool negative,passive,progress,perfect,limited,hypothetical,complete_chain;} UEFrame;
typedef struct {UEFrame f;int ask;bool polar,open,requires_person,count,fragment,spatial;int typed_role;const char *qualifier;UESpan type;} UEQuery;
extern const UELex ue_lexicon[];
extern const size_t ue_lexicon_count;
const char *ue_role_key(UERole role);
bool ue_span(UESpan s);
UESpan ue_trim(const UETokens *t,UESpan s);
UETokens ue_tokenize(const char *a,const char *z);
bool ue_sentence(const char **cursor, const char *end, UETokens *t);
bool ue_at(const UETokens *t,size_t i,const char *s);
bool ue_one(const char *word,const char *alternatives);
bool ue_gap(const UETokens *t,size_t i,const char *delimiters);
char *ue_copy(const UETokens *t,UESpan s);
bool ue_term(const UETokens *t,UESpan a,const UETokens *other,UESpan b);
bool ue_term_entails(const UETokens*,UESpan,const UETokens*,UESpan);
bool ue_np(const UETokens *t,UESpan s);
bool ue_person_role(const UETokens *t,UESpan s);
bool ue_temporal(const UETokens *t,UESpan s);
bool ue_amount(const UETokens *t,UESpan s);
bool ue_preposition(const UETokens *t,size_t j);
bool ue_adverb(const char *w);
bool ue_modal(const char *w);
bool ue_unasserted(const UETokens *t,UESpan s);
bool ue_verb(const UETokens *t,size_t at,UEVerb *v);
bool ue_separable(const UETokens*,size_t,UEVerb*);
bool ue_resolve_verb(const UETokens*,size_t,UEVerb*);
UESpan ue_effective_role(const UETokens*,const UEFrame*,UERole);
bool ue_location_phrase(const UETokens*,UESpan);
bool ue_location_explicit(const UETokens*,UESpan);
bool ue_attr_project(const UETokens*,const UETokens*,char **);
const UELex *ue_nominal(const char *w,bool actor);
bool ue_verb_compatible(const UELex *a,const UELex *b);
bool ue_assign(const UETokens *t,UEFrame *f,UERole role,UESpan s);
int ue_prep_role(const UETokens *t,size_t j,size_t z,const UEFrame *f);
bool ue_arguments(const UETokens *t,UEFrame *f,size_t a,size_t z,bool query,int *omitted);
bool ue_parse_subject(const UETokens *t,UESpan s,UEFrame *f);
bool ue_observe_clause(const UETokens *t,UESpan s,UEFrame *f);
size_t ue_observe_nominal(const UETokens *t,UESpan span,UEFrame *out,size_t cap);
size_t ue_observe_relative(const UETokens*,UEFrame*,size_t);
size_t ue_observe(const UETokens *t, UEFrame *out,size_t cap);
bool ue_query(const UETokens *t,UEQuery *q);
bool ue_project(const UETokens *src,const UEFrame *f,const UETokens *ask,const UEQuery *q,char **answer);
/* composition is true only for a resolved multi-token or hyphenated cardinal. */
bool ue_project_detail(const UETokens *src,const UEFrame *f,const UETokens *ask,const UEQuery *q,char **answer,bool *composed_count);
bool reading_u_event_status(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool*,bool*);
/* 完全な連言節または型付き合成個数の射影を独立観測する。 */
bool reading_u_event_complete_status(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool*,bool*);
#endif
