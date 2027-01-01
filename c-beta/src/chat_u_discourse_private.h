/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_U_DISCOURSE_PRIVATE_H
#define MD_CHAT_U_DISCOURSE_PRIVATE_H
#include "chat_u_discourse.h"
#include "chat_hds_meaning.h"
#include "chat_next_discourse.h"
#define UD_MAX 512u
#define UD_PROOF 8192u
#define UD_NO SIZE_MAX
typedef enum {
 UD_NONE,UD_REASON,UD_EFFECT,UD_AFTER,UD_BEFORE,UD_REPLACE,UD_CORRECT,
 UD_CONTRAST,UD_RESTATE,UD_EXAMPLE,UD_ADDITION,UD_PURPOSE,UD_FIRST,UD_LAST,
 UD_FORMER,UD_CURRENT,UD_CONCESSION
} UdRelation;
typedef struct {NDSpan raw,content;UdRelation marker;bool safe;size_t paragraph;} UdUnit;
typedef struct {const Knowledge*k;const char*body;const ReadIndex*index;UdUnit*v;size_t n;} UdDoc;
typedef struct {char*value,*proof;const char*kind;bool polar,conflict;} UdResult;
typedef struct {UdRelation relation;NDSpan anchor,project;bool history,polar_test;} UdQuery;
bool ud_build(UdDoc*,const Knowledge*,const char*,const ReadIndex*);
void ud_free(UdDoc*);
bool ud_span(NDSpan);
bool ud_exact(NDSpan,NDSpan);
bool ud_has(NDSpan,NDSpan);
bool ud_safe(NDSpan);
NDSpan ud_str(const char*);
NDSpan ud_strip(NDSpan);
bool ud_lead(NDSpan,const char*,NDSpan*);
bool ud_trail(NDSpan,const char*,NDSpan*);
const char*ud_relation_name(UdRelation);
size_t ud_unique(const UdDoc*,NDSpan);
size_t ud_history_anchor(const UdDoc*);
bool ud_join(ChatBuf*,NDSpan);
bool ud_offer(UdResult*,const UdDoc*,const char*,const char*,const char*,bool);
bool ud_emit_units(UdResult*,const UdDoc*,size_t,size_t,NDSpan,UdRelation);
bool ud_project_units(UdResult*,const UdDoc*,size_t,size_t,const char*,UdRelation);
bool ud_polar_anchor(const UdDoc*,size_t,const char*,bool*);
bool ud_local_query(const UdDoc*,NDSpan,const char*,Evidence*,bool*,bool*);
bool ud_query(NDSpan,UdQuery*);
bool ud_edges(const UdDoc*,const UdQuery*,UdResult*);
bool ud_sequence(const UdDoc*,const UdQuery*,UdResult*);
bool ud_context(const UdDoc*,const char*,UdResult*);
bool ud_identity(const UdDoc*,const char*,UdResult*);
bool ud_correction(const UdDoc*,const char*,UdResult*);
bool ud_temporal(const UdDoc*,const UdQuery*,UdResult*);
bool ud_paths(const UdDoc*,const char*,UdResult*);
bool ud_named_graph(const UdDoc*,const char*,UdResult*,bool*);
bool ud_conditions(const UdDoc*,const char*,UdResult*);
bool ud_conditions_owned(const UdDoc*,const char*,UdResult*,bool*);
bool ud_condition_request(const char*);
bool ud_conditional_statement(NDSpan);
bool ud_description(const UdDoc*,const char*,UdResult*);
bool ud_referents(const UdDoc*,const char*,UdResult*);
bool ud_history(const UdDoc*,const char*,UdResult*);
#endif
