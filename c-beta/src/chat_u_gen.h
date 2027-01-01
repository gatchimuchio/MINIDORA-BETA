/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_U_GEN_H
#define MD_CHAT_U_GEN_H
/* Japanese-canonical operations on explicit input material and delegated
 * writing acts. A candidate is an isolated document, not a world fact.
 * No operation mutates the session or invokes a second decision engine. */
typedef struct {bool recognized,complete;char *text,*proof;bool exclusive;} UgAnswer;
bool ug_construct(const Knowledge *k,const char *original,const char *previous,
                  const OutContract *format,UgAnswer *out);
void ug_answer_free(UgAnswer *a);
#endif
