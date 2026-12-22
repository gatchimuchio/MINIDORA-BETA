/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_DELIBERATE_H
#define MD_CHAT_DELIBERATE_H
/* Bounded open-coordinate comparison of conversational alternatives.
 * No default importance, utility weights, or unknown values are invented. */
bool deliberate_query(const Knowledge *k,const MeaningGraph *g,const char *input,MeaningAnswer *out);
#endif
