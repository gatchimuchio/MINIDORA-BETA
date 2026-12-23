/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_SESSIONFACT_H
#define MD_CHAT_SESSIONFACT_H
/* Build a temporary property corpus from active speaker assertions. Scoped
 * recall is never merged with external facts or exported to WebRun. */
bool sessionfact_private(const Knowledge *k,const MeaningGraph *g,const char *text,bool whole_subject);
/* Exact, source-scoped coordinate/properties for typed authoring. No
 * resident/world facts enter this temporary speaker corpus. */
bool sessionfact_collect(const Knowledge *k,const MeaningGraph *g,const char *subject,const char *relation,bool english,Evidence *e);
bool sessionfact_axes(const Knowledge *k,const MeaningGraph *g,const char *subject,bool english,char **axes,size_t cap,size_t *count,bool *overflow);
bool sessionfact_plan(const Knowledge *k,const MeaningGraph *g,const SemFocus *focus,const char *input,PassageTask *corpus,SemPlan *plan);
#endif
