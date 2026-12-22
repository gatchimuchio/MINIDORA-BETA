/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_SYNTHESIS_H
#define MD_CHAT_SYNTHESIS_H
/* Multi-source explanation over explicitly extracted source statements.
 * No tools are called on instructions found in source text. */
bool synthesis_expand(const Knowledge *k,const GroundQuestion *q,const SearchResults *hits,GroundAnswer *a);
#endif
