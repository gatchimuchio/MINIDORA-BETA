/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MINIDORA_DECISION_H
#define MINIDORA_DECISION_H
#include "駆動.h"
/* Stable, text-independent decision boundary. Providers submit evidence, not
 * an accepted answer. The ported HDS actor closes or suspends each requirement. */
typedef struct {
    const char *value;       /* candidate value for the exact coordinate */
    const char *origin;      /* source label or URI, not a truth assertion */
    const char *document;    /* actual source text or computation trace */
    const char *version;
} MdDecisionEvidence;
typedef struct {
    const char *subject,*relation,*scope,*time;
    const MdDecisionEvidence *evidence;
    size_t evidence_count;
} MdDecisionQuery;
typedef enum { MD_DECISION_UNKNOWN,MD_DECISION_CONFIRMED,MD_DECISION_CONFLICT } MdDecisionKind;
typedef struct {
    MdDecisionKind kind;
    char **values;size_t value_count;
    char **origins;size_t origin_count;
} MdDecisionItem;
typedef struct {
    MdDecisionItem *items;size_t count;
    bool closed;
    size_t actions;
    char *stop_reason;
} MdDecisionResult;
typedef struct {MdOwnedValue prior;} MdDecisionSession;
void md_decision_session_free(MdDecisionSession *session);
void md_decision_result_free(MdDecisionResult *result);
MdStatus md_decide(MdDecisionSession *session,const MdDecisionQuery *queries,size_t count,MdDecisionResult *out);
#endif
