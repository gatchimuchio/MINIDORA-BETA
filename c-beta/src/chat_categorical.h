/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_CATEGORICAL_H
#define MD_CHAT_CATEGORICAL_H
/* Session reuse of the existing categorical inference engine, with only
 * explicit quantified/instance statements and original source evidence. */
bool categorical_continue(const Knowledge *k,const MeaningGraph *g,const ConvPlan *p,MeaningAnswer *a);
bool categorical_query(const Knowledge *k,const MeaningGraph *g,const char *input,MeaningAnswer *a);
#endif
