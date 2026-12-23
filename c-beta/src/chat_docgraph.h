/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_DOCGRAPH_H
#define MD_CHAT_DOCGRAPH_H
typedef struct DocGraph DocGraph;
typedef struct {bool handled,polar,conflict,blocked;char *focus;} DocAnswer;
bool doc_graph_build(const Knowledge *k,const char *body,DocGraph **out);
void doc_graph_free(DocGraph *g);
bool doc_graph_query(const Knowledge *k,const DocGraph *g,const char *question,Evidence *e,DocAnswer *answer);
#endif
