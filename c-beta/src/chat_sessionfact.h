/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_SESSIONFACT_H
#define MD_CHAT_SESSIONFACT_H
/* Build a temporary property corpus from active speaker assertions. Scoped
 * recall is never merged with external facts or exported to WebRun. */
bool sessionfact_private(const Knowledge *k,const MeaningGraph *g,const char *text,bool whole_subject);
bool sessionfact_plan(const Knowledge *k,const MeaningGraph *g,const SemFocus *focus,const char *input,PassageTask *corpus,SemPlan *plan);
#endif
