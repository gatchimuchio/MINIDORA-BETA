/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_JA_READ_PRIVATE_H
#define MD_CHAT_JA_READ_PRIVATE_H
#include "chat_internal.h"

/* 原文のバイト区間を束縛する。生成された候補語を事実として追加しない。 */
typedef struct { const char *s; size_t n; } JaReadSpan;
typedef enum {
    JR_SUBJECT, JR_OBJECT, JR_ORIGIN, JR_DESTINATION, JR_PLACE,
    JR_INSTRUMENT, JR_TIME, JR_MANNER, JR_COMPANION, JR_RESULT,
    JR_CAUSE, JR_TOPIC, JR_ENDPOINT, JR_ROLE_COUNT
} JaReadRole;
typedef enum { JR_EVENT, JR_NOMINAL, JR_EXISTENCE } JaReadKind;
typedef enum { JR_SIMPLE, JR_CONTINUOUS, JR_COMPLETED } JaReadAspect;
enum { JR_NO_ASK=-2, JR_POLAR=-1, JR_ASK_ATTRIBUTE=JR_ROLE_COUNT };
#define JR_PREDICATE_MAX 192u
#define JR_CLAUSE_MAX 2048u
#define JR_SCAN_MAX 4096u
typedef struct {
    JaReadSpan role[JR_ROLE_COUNT], attribute, proof, verb_surface;
    char predicate[JR_PREDICATE_MAX]; /* 日本語正準作用、英語への変換なし */
    JaReadKind kind;
    JaReadAspect aspect;
    EvTense tense;
    int ask;
    bool negative;
} JaReadFrame;
typedef struct { const char *next; size_t scanned; bool incomplete; } JaReadScanner;

JaReadSpan jr_trim(JaReadSpan span);
JaReadSpan jr_cspan(const char *s);
bool jr_eq(JaReadSpan a, JaReadSpan b);
bool jr_is(JaReadSpan s, const char *word);
bool jr_prefix(JaReadSpan s, const char *word);
bool jr_suffix(JaReadSpan s, const char *word);
bool jr_contains(JaReadSpan s, const char *word);
bool jr_cut_tail(JaReadSpan *s, const char *word);
bool jr_cut_head(JaReadSpan *s, const char *word);
bool jr_codepoint(JaReadSpan s, size_t offset, uint32_t *cp, size_t *width);
const char *jr_find(JaReadSpan s, const char *word);
bool jr_assertion_scope(JaReadSpan s);
bool jr_question_scope(JaReadSpan *s, bool *question);
bool jr_next_clause(JaReadScanner *scanner, JaReadSpan *out);
bool jr_nominal_atom(const Knowledge *k, JaReadSpan s, bool query);
bool jr_time_span(JaReadSpan s);
bool jr_place_span(const Knowledge *k, JaReadSpan s);
bool jr_manner_span(const Knowledge *k, JaReadSpan s);
bool jr_tool_span(const Knowledge *k, JaReadSpan s);
int jr_interrogative(JaReadSpan s, JaReadRole carrier);
bool jr_frame_same(const JaReadFrame *a, const JaReadFrame *b);
bool jr_frame_bind(JaReadFrame *f, JaReadRole role, JaReadSpan value, bool query);
bool jr_event_parse(const Knowledge *k, JaReadSpan clause, bool query, JaReadFrame *out);
bool jr_nominal_parse(const Knowledge *k, JaReadSpan clause, bool query, JaReadFrame *out);
bool jr_exist_parse(const Knowledge *k, JaReadSpan clause, bool query, JaReadFrame *out);
bool jr_project(const Knowledge*k,const char *body,const char*q,Evidence*out,bool*polar,JaReadKind kind);
bool reading_ja_event_coordinates(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_ja_nominal_coordinates(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_ja_existential_coordinates(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
#endif
