/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_RELATION_H
#define MD_CHAT_RELATION_H
/* Finite typed relational reasoning. Symbols are interned per premise
 * scope; negative integers denote rule/query variables, not object names. */
#define REL_ARGS 8
#define REL_VARS 12
#define REL_BODY 4
#define REL_RULES 32
#define REL_FACTS 256
#define REL_SYMBOLS 1024
typedef struct {int predicate,arg[REL_ARGS];bool negative;} RelAtom;
typedef struct {RelAtom body[REL_BODY],head;size_t n;int source;} RelRule;
typedef struct {RelAtom atom;int source,rule,parent[REL_BODY];size_t parent_count;} RelFact;
typedef struct {
    char *symbol[REL_SYMBOLS];size_t symbols;
    RelRule rule[REL_RULES];size_t rules;
    RelFact fact[REL_FACTS];size_t facts;
} RelProgram;
typedef struct {
    RelProgram *program;RelAtom query;int ask;
    bool handled,valid,english,exhausted,answer_conflict,brief,bullet,register_only,continuation;
} RelTask;
void relation_free(RelTask *t);
bool relation_parse(const Knowledge *k,const char *input,const RelTask *prior,RelTask *out);
bool relation_evidence(RelTask *t,Evidence *e);
bool relation_render(ChatBuf *b,const Knowledge *k,const RelTask *t,const Evidence *e,const MdDecisionItem *d);
#endif
