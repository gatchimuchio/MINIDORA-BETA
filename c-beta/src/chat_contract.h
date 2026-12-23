/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_CONTRACT_H
#define MD_CHAT_CONTRACT_H
#define OUT_UNITS 5
enum { OUT_SENTENCES,OUT_PARAGRAPHS,OUT_WORDS,OUT_CHARACTERS,OUT_BULLETS };
typedef struct {size_t min,max;bool active;} OutRange;
typedef struct {
    OutRange range[OUT_UNITS];
    char *request,*prefix,*suffix,*required,*forbidden;
    bool handled,english,json,quoted,no_comma,bullets,contradictory,unparsed_constraint;
    bool uppercase,lowercase;
    unsigned owner; /* 0 new answer, 1 previous response, 2 draft */
} OutContract;
/* Output constraints are explicit requirements distinct from the content
 * request. Only syntactically recognized clauses are removed. */
bool contract_parse(const char *input,OutContract *c);
void contract_free(OutContract *c);
bool contract_clone(const OutContract *c,OutContract *out);
bool contract_update(OutContract *c,const OutContract *change);
bool contract_realize(const OutContract *c,const char *content,char **result,bool *satisfied,char **observation);
#endif
