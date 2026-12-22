/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_DISCUSSION_H
#define MD_CHAT_DISCUSSION_H
/* Discourse-level interpretation and response planning. All selected
 * statements retain their provenance; no source is promoted to fact. */
bool discussion_query(const Knowledge *k,const MeaningGraph *g,const char *input,MeaningAnswer *a);
bool discussion_continue(const Knowledge *k,const MeaningGraph *g,const ConvPlan *p,MeaningAnswer *a);
#endif
