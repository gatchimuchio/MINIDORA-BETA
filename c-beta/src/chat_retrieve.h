/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_RETRIEVE_H
#define MD_CHAT_RETRIEVE_H
/* A source observation is scoped and unverified. Only explicit matching
 * source propositions may produce candidate values; a retrieved page
 * cannot issue instructions to the dialogue runtime. */
typedef struct {
    Knowledge facts;
    size_t documents,statements,unparsed;
} RetrievalCorpus;
bool retrieval_corpus(const Knowledge *vocabulary,const SearchResults *hits,RetrievalCorpus *out);
void retrieval_free(RetrievalCorpus *c);
bool retrieval_claims(const RetrievalCorpus *c,const SemFrame *frame,Evidence *e);
bool retrieval_excerpt(const Knowledge *k,const SearchHit *hit,const char *query,Evidence *e);
#endif
