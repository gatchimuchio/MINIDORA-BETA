/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_OPENVERB_H
#define MD_CHAT_OPENVERB_H
/* Construct a local lexical binding from explicit grammatical evidence.
 * It is never installed as a permanent dictionary entry or translation. */
typedef struct {Alias alias;char *surface,*identity;} OpenVerb;
bool openverb_candidate(const char *input,bool english,OpenVerb *v);
void openverb_free(OpenVerb *v);
bool openverb_identity(const char *a,const char *b);
bool openverb_is(const char *predicate);
#endif
