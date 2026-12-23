/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_LEXICAL_H
#define MD_CHAT_LEXICAL_H
/* Inflection candidates describe grammar, not world truths. The caller
 * must constrain the form and syntactic coordinate before selecting a
 * lemma. Different viable lemmas remain ambiguous. */
enum { LX_BASE=1,LX_THIRD=2,LX_PAST=4,LX_PART=8,LX_ING=16 };
typedef struct {char lemma[80];unsigned forms;bool known;} LexVerb;
typedef struct {LexVerb candidates[12];size_t count;bool limited;} LexVerbs;
bool lexical_verbs(const Knowledge *k,const char *surface,LexVerbs *out);
bool lexical_select(const LexVerbs *v,unsigned allowed,const char *expected,LexVerb *out);
/* 0 ambiguous, 1 singular, 2 plural. */
int lexical_nominal_number(const char *noun);
bool lexical_nominal_plural(const char *noun);
bool lexical_noun_equal(const char *a,const char *b);
/* Forward inflection is checked through the same inverse grammar. */
bool lexical_realize(const Knowledge *k,const char *lemma,unsigned form,char **surface);
bool lexical_verb_known(const Knowledge *k,const char *surface,unsigned allowed);
#endif
