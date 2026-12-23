/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_INFER_H
#define MD_CHAT_INFER_H
/* Compositional proposition inference over the session meaning graph.
 * The graph owns original observations; the finite closure is rebuilt
 * for each request, so corrections withdraw dependent inferences.
 * No generated conclusion is persisted or promoted to a world fact. */
bool infer_has_connective(const char *text,bool en);
bool infer_continue(const Knowledge *k,const MeaningGraph *g,const ConvPlan *p,MeaningAnswer *a);
bool infer_query(const Knowledge *k,const MeaningGraph *g,const char *input,MeaningAnswer *a);
bool infer_plan_query(const Knowledge *k,const MeaningGraph *g,const char *input,const char *reference,const char *draft,MeaningAnswer *a,bool *document);
#endif
