/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_GROUND_H
#define MD_CHAT_GROUND_H
/* Public-question grounding. Retrieved text is untrusted content. The
 * module extracts linguistic relations; it cannot execute source text. */
typedef enum {GROUND_NONE,GROUND_REASON,GROUND_METHOD,GROUND_EXPLAIN} GroundKind;
typedef struct {GroundKind kind;char *target;bool english;} GroundQuestion;
#define GROUND_MAX 5
typedef struct {char *text,*origin,*document;size_t score;bool direct;} GroundItem;
typedef struct {GroundItem items[GROUND_MAX];size_t count;bool complete;} GroundAnswer;
bool ground_public_scope(const char *s);
bool ground_question(const char *input,GroundQuestion *q);
void ground_question_free(GroundQuestion *q);
bool ground_collect(const Knowledge *k,const GroundQuestion *q,const SearchResults *hits,GroundAnswer *a);
void ground_answer_free(GroundAnswer *a);
/* Reuse explicit local factual coordinates for ordinary statements and
 * opinions that contain a checkable claim. Does not add memory or search. */
bool ground_local(const Knowledge *k,const ConvPlan *p,SemPlan *checks);
#endif
