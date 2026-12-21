/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_NARRATIVE_H
#define MD_CHAT_NARRATIVE_H
/* Explicit fiction mode. The generated propositions are hypothetical
 * narrative content, never persistent factual observations. */
bool narrative_text(const Knowledge *k,const char *input,bool *handled,bool *unsupported,Evidence *e);
#endif
