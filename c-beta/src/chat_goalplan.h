/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_GOALPLAN_H
#define MD_CHAT_GOALPLAN_H
/* Open-domain goal/obstacle planning over speaker-supplied discourse.
   It does not invent domain facts or execute proposed actions. */
bool goalplan_query(const Knowledge *k,const MeaningGraph *g,const char *input,MeaningAnswer *out);
#endif
