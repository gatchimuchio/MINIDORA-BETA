/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_TEXTPLAN_H
#define MD_CHAT_TEXTPLAN_H
/* Rhetorical plan independent of the requested artifact and vocabulary.
 * Arguments are semantic spans with kept ownership at the caller. */
typedef enum {TP_POSITION,TP_CAUSE,TP_CONDITION,TP_DISTINCT,TP_PRIORITY,TP_PURPOSE,
    TP_SCOPE,TP_CONTRAST,TP_EXAMPLE,TP_SEQUENCE,TP_ALIAS,TP_REQUIRE,TP_COUNTER,
    TP_TEST,TP_NEXT,TP_CHECK,TP_LIMIT,TP_RAW} TextRole;
typedef struct {TextRole role;const char *a,*b;bool negative;} TextUnit;
#define TEXTPLAN_MAX 24
typedef struct {TextUnit units[TEXTPLAN_MAX];size_t n;bool english,brief,formal;} TextPlan;
bool textplan_push(TextPlan *p,TextRole role,const char *a,const char *b,bool negative);
bool textplan_relation(TextPlan *p,MeaningRelation relation,const char *a,const char *b,bool negative);
bool textplan_render(const TextPlan *p,ChatBuf *out);
#endif
