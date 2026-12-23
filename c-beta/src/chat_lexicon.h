/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_LEXICON_H
#define MD_CHAT_LEXICON_H
typedef struct Lexicon Lexicon;
enum {LEX_EN,LEX_JA};
enum {LEX_ANY,LEX_NOUN,LEX_VERB,LEX_ADJ,LEX_ADV};
#define LEX_SENSE_MAX 64
typedef struct {uint32_t id[LEX_SENSE_MAX];size_t n;bool limited;} LexSenses;
Lexicon *lexicon_open(const char *vocabulary_path);
void lexicon_close(Lexicon *l);
bool lexicon_senses(Lexicon *l,const char *text,unsigned lang,unsigned pos,LexSenses *s);
/* True only for complete, identical, nonempty sense sets. No entity identity
 * or matching of an ambiguous overlapping subset is inferred. */
bool lexicon_equivalent(Lexicon *l,const char *a,const char *b,unsigned lang,unsigned pos);
bool lexicon_gloss(Lexicon *l,uint32_t id,char *out,size_t cap);
bool lexicon_labels(Lexicon *l,uint32_t id,unsigned lang,ChatBuf *b);
bool lexicon_parents(Lexicon *l,uint32_t id,unsigned lang,ChatBuf *b);
bool lexicon_request(Lexicon *l,const char *input,char **out,bool *handled);
#endif
