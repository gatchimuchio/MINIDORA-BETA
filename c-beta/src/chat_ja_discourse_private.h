/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_JA_DISCOURSE_PRIVATE_H
#define MD_CHAT_JA_DISCOURSE_PRIVATE_H
#include "chat_ja_read_private.h"

#define JD_ATOM_MAX 320u
#define JD_EDGE_MAX 192u
#define JD_RULE_MAX 128u
#define JD_PROOF_MAX 24u
#define JD_PREMISE_MAX 4u
#define JD_QUOTE_MAX 128u
#define JD_NONE SIZE_MAX

typedef struct { JaReadSpan v[JD_PROOF_MAX];size_t n;bool limited; } JdProof;
typedef struct {
    JaReadFrame f;
    char *storage; /* 解析補助の所有領域。根拠の原文とは分離。 */
    JaReadSpan surface;
    JdProof proof;
    bool direct,derived,dependent,nonactual,reachable,conflict;
} JdAtom;
typedef enum {JD_CAUSE,JD_PURPOSE,JD_BEFORE,JD_PARALLEL,JD_CONTRAST,JD_CONDITION} JdRelation;
typedef struct {
    JdRelation type;
    size_t left,right;
    JaReadSpan left_text,right_text,source;
} JdEdge;
typedef struct {
    size_t antecedent[JD_PREMISE_MAX],n,consequent;
    JaReadSpan antecedent_text[JD_PREMISE_MAX],consequent_text,source;
} JdRule;
typedef enum {JD_SPEECH,JD_REPORT,JD_EXPLAIN,JD_ANSWER,JD_TELL,JD_WRITE,JD_THOUGHT} JdSpeech;
typedef struct {
    JaReadSpan speaker,recipient,content,proof;
    JdSpeech action;EvTense tense;bool negative;
} JdQuote;
typedef struct {
    const Knowledge *k;
    const char *body;
    JdAtom atoms[JD_ATOM_MAX];size_t n;
    JdEdge edges[JD_EDGE_MAX];size_t e;
    JdRule rules[JD_RULE_MAX];size_t r;
    JdQuote quotes[JD_QUOTE_MAX];size_t q;
    bool limited;
    size_t previous; /* 直近の明示した・原文所有の実在事象だけ。 */
} JdGraph;
typedef struct {
    bool recognized,contrary,polar,have;
    JaReadSpan value;
    JdProof proof;
} JdAnswer;

bool jd_same(const JaReadFrame*a,const JaReadFrame*b,bool sign);
bool jd_match(const JaReadFrame*q,const JaReadFrame*f,bool sign);
bool jd_extra(const JaReadFrame*q,const JaReadFrame*f);
bool jd_japanese(JaReadSpan s);
bool jd_context_clean(JaReadSpan s);
JaReadSpan jd_trim_clause(JaReadSpan span);
JaReadSpan jd_head(const JaReadFrame*f);
bool jd_parse_frame(const Knowledge*k,JaReadSpan text,bool query,JaReadFrame*f);
bool jd_atom_parse(const Knowledge*k,JaReadSpan surface,JaReadSpan actor,const char*suffix,JdAtom*out);
void jd_atom_free(JdAtom*a);
size_t jd_atom_add(JdGraph*g,JdAtom*a,bool direct,bool dependent,bool nonactual,JaReadSpan proof);
size_t jd_parse_add(JdGraph*g,JaReadSpan surface,JaReadSpan actor,const char*suffix,bool direct,bool dependent,bool nonactual,JaReadSpan proof);
bool jd_proof_add(JdProof*p,JaReadSpan s);
bool jd_proof_merge(JdProof*p,const JdProof*q);
bool jd_edge_add(JdGraph*g,JdRelation type,size_t a,size_t b,JaReadSpan at,JaReadSpan bt,JaReadSpan proof);
void jd_answer_offer(JdAnswer*a,JaReadSpan value,bool polar,const JdProof*proof);
bool jd_answer_emit(const JdAnswer*a,Evidence*out,bool*polar,bool*recognized,bool*contrary);

bool jd_build_graph(JdGraph*g,const char*body);
void jd_graph_free(JdGraph*g);
bool jd_extract_compound(JdGraph*g,JaReadSpan surface,JaReadSpan proof,bool*handled);
bool jd_extract_rule(JdGraph*g,JaReadSpan surface,JaReadSpan proof,bool*handled);
bool jd_extract_quote(JdGraph*g,JaReadSpan surface,JaReadSpan proof,bool*handled);
bool jd_follow_clause(JdGraph*g,JaReadSpan surface,JaReadSpan proof,bool*handled);
bool jd_close_rules(JdGraph*g);
bool jd_query_fact(const JdGraph*g,const JaReadFrame*q,JdAnswer*a);
bool jd_query_relation(const JdGraph*g,JaReadSpan question,JdAnswer*a);
bool jd_query_condition(const JdGraph*g,JaReadSpan question,JdAnswer*a);
bool jd_query_quote(const JdGraph*g,JaReadSpan question,JdAnswer*a);
bool jd_reference_scope(JaReadSpan q);
bool reading_ja_discourse_scope(const Knowledge*,const char*);
bool jd_query_reference(const JdGraph*g,const ReadIndex*i,const char*q,JdAnswer*a);
bool reading_ja_discourse_status(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool*,bool*);
#endif
