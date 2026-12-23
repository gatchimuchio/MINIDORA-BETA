/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_DOCGRAPH_H
#define MD_CHAT_DOCGRAPH_H
typedef struct DocGraph DocGraph;
typedef struct {bool handled,polar,conflict,blocked,focus_ambiguous,identity_used,identity_blocked;char *focus;} DocAnswer;
bool doc_graph_build(const Knowledge *k,const char *body,DocGraph **out);
void doc_graph_free(DocGraph *g);
bool doc_graph_discourse_query(const Knowledge *k,const DocGraph *g,const char *question,Evidence *e,DocAnswer *answer);
bool doc_graph_identity_query(const Knowledge *k,const DocGraph *g,const char *question,Evidence *e,DocAnswer *answer);
bool doc_graph_query(const Knowledge *k,const DocGraph *g,const char *question,Evidence *e,DocAnswer *answer);
typedef enum { DOC_EDGE_NONE,DOC_EDGE_CAUSE,DOC_EDGE_BEFORE,DOC_EDGE_WHEN } DocEdgeKind;
typedef struct {DocEdgeKind kind;char *from,*to;} DocDiscourseObservation;
bool doc_discourse_observation(const Knowledge *k,const char *source,DocDiscourseObservation *o);
void doc_discourse_observation_free(DocDiscourseObservation *o);
/* A deliberately stricter observation uses the same clause grammar
 * but requires full source-token accounting. It can be transported
 * through authorship/content planning without making a world claim. */
typedef struct {char *key,*alternate,*actor;bool recognized,negative,qualified,contextual;} DocObservation;
void doc_observation_free(DocObservation *o);
bool doc_observation(const Knowledge *k,const char *source,DocObservation *o);
#endif
