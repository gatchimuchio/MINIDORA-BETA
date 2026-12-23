/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_LEXICON_H
#define MD_CHAT_LEXICON_H
typedef struct Lexicon Lexicon;
enum {LEX_EN,LEX_JA,LEX_FR,LEX_IT,LEX_PT,LEX_ES,LEX_RU,LEX_HI,LEX_ZH,LEX_LANG_COUNT};
enum {LEX_ANY,LEX_NOUN,LEX_VERB,LEX_ADJ,LEX_ADV};
#define LEX_SENSE_MAX 64
typedef struct {uint32_t id[LEX_SENSE_MAX];size_t n;bool limited;} LexSenses;
Lexicon *lexicon_open(const char *vocabulary_path);
void lexicon_close(Lexicon *l);
bool lexicon_senses(Lexicon *l,const char *text,unsigned lang,unsigned pos,LexSenses *s);
/* True only for complete, identical, nonempty sense sets. No entity identity
 * or matching of an ambiguous overlapping subset is inferred. */
bool lexicon_equivalent(Lexicon *l,const char *a,const char *b,unsigned lang,unsigned pos);
bool lexicon_verb_entails(Lexicon*l,const char*actual,const char*requested);
bool lexicon_gloss(Lexicon *l,uint32_t id,char *out,size_t cap);
bool lexicon_labels(Lexicon *l,uint32_t id,unsigned lang,ChatBuf *b);
bool lexicon_parents(Lexicon *l,uint32_t id,unsigned lang,ChatBuf *b);
/* No returned sense is a named-world-entity assertion. */
bool lexicon_nominal_senses(Lexicon *l,const char *text,unsigned lang,LexSenses *s);
typedef enum {LEX_UNOBSERVED,LEX_PARTIAL,LEX_CONFIRMED} LexClassResult;
/* A common target sense must subsume every possible source sense.
 * Partial overlap never establishes a class or negation. */
bool lexicon_classify(Lexicon *l,const char *term,const char *category,LexClassResult *r,ChatBuf *proof);
/* Explicit class context narrows the candidate inventory, but is not a
 * factual claim that this is what the speaker intended. */
bool lexicon_narrow(Lexicon *l,const char *term,const char *category,LexSenses *s);
bool lexicon_compare(Lexicon *l,const char *a,const char *b,bool english,char **out);
bool lexicon_categories(Lexicon *l,const char *term,bool english,char **out);
bool lexicon_definition(Lexicon *l,const char *term,bool english,char **out);
bool lexicon_request(Lexicon *l,const char *input,char **out,bool *handled);
/* Select a real dictionary word under explicit length/position constraints. */
bool lexicon_spelling(Lexicon *l,size_t min,size_t max,const char *positions,char ending,char **out);
#endif
