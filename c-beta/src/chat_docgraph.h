/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_DOCGRAPH_H
#define MD_CHAT_DOCGRAPH_H
typedef struct DocGraph DocGraph;
/* A cursor denotes one accepted source proposition plus the coordinates
 * requested by the original question. It has no independent factual authority. */
typedef struct {
    size_t frame;unsigned mask,tense,aspect,scope,complement;
    int ask;bool valid,ambiguous,polar,open,passive,count,person,negative;
    char lemma[80],modal_word[16],class_name[80];
} DocCursor;
typedef struct {bool handled,polar,conflict,blocked,focus_ambiguous,identity_used,identity_blocked,lexical_used,semantic_used,context_used,reference_incomplete;char *focus;DocCursor cursor;} DocAnswer;
void doc_graph_cursor_commit(DocGraph *g,const DocCursor *cursor);
void doc_graph_cursor_transfer(DocGraph *dst,const DocGraph *src);
bool doc_graph_cursor_from_evidence(const DocGraph *g,const Evidence *e,const char *value,bool polar,DocCursor *out);
bool doc_graph_context_query(const DocGraph *g,const char *question,Evidence *e,DocAnswer *answer);
bool doc_graph_cursor_label(const DocGraph *g,const DocCursor *cursor,const char *question,char **out);
bool doc_question_surface(const char *question,char **out);
bool doc_graph_build(const Knowledge *k,const char *body,DocGraph **out);
/* Additional source-local grammar; never replaces the canonical graph. */
bool doc_graph_build_extended(const Knowledge *k,const char *body,DocGraph **out);
/* External snippets admit only complete, fully accounted source propositions. */
bool doc_graph_build_observed(const Knowledge *k,const char *body,DocGraph **out);
bool doc_graph_source_limited(const DocGraph *g);
bool doc_question_event(const Knowledge *k,const char *question,bool *recognized);
void doc_graph_free(DocGraph *g);
bool doc_graph_discourse_query(const Knowledge *k,const DocGraph *g,const char *question,Evidence *e,DocAnswer *answer);
bool doc_graph_identity_query(const Knowledge *k,const DocGraph *g,const char *question,Evidence *e,DocAnswer *answer);
bool doc_graph_nominal_relation_query(const DocGraph*g,const char*question,Evidence*e);
bool doc_graph_narrative_focus(const DocGraph*g,const char*body,Evidence*e);
bool doc_graph_open_event(const Knowledge*k,const DocGraph*g,const char*question,Evidence*out);
bool doc_graph_relative_question(const Knowledge*k,const DocGraph*g,const char*question,Evidence*out);
bool doc_graph_auxiliary_roles(const Knowledge*k,const DocGraph*g,const char*question,Evidence*out);
bool doc_graph_semantic_roles(const Knowledge*k,const DocGraph*g,const char*question,Evidence*e);
bool doc_graph_role_polar(const Knowledge*k,const DocGraph*g,const char*question,Evidence*e);
bool doc_graph_reparse_query(const Knowledge*k,const char*body,const char*question,Evidence*out);
bool doc_graph_anchor_query(const Knowledge*k,const DocGraph*g,const char*question,Evidence*e);
bool doc_graph_aux_polar_query(const Knowledge*k,const DocGraph*g,const char*question,Evidence*e,DocAnswer*r);
bool doc_graph_partial_query(const Knowledge*k,const DocGraph*g,const char*body,const char*question,Evidence*e,DocAnswer*r);
bool doc_graph_paraphrase_query(const Knowledge *k,const DocGraph *g,const char *question,Evidence *e,DocAnswer *answer);
bool doc_graph_query(const Knowledge *k,const DocGraph *g,const char *question,Evidence *e,DocAnswer *answer);
typedef enum { DOC_EDGE_NONE,DOC_EDGE_CAUSE,DOC_EDGE_BEFORE,DOC_EDGE_WHEN,DOC_EDGE_CONTRAST } DocEdgeKind;
typedef struct {DocEdgeKind kind;char *from,*to;} DocDiscourseObservation;
typedef struct {DocDiscourseObservation *v;size_t n;} DocDiscourseSet;
bool doc_discourse_set(const Knowledge *k,const char *source,DocDiscourseSet *out);
bool doc_discourse_set_clone(const DocDiscourseSet *s,DocDiscourseSet *out);
void doc_discourse_set_free(DocDiscourseSet *s);
bool doc_discourse_observation(const Knowledge *k,const char *source,DocDiscourseObservation *o);
void doc_discourse_observation_free(DocDiscourseObservation *o);
/* A deliberately stricter observation uses the same clause grammar
 * but requires full source-token accounting. It can be transported
 * through authorship/content planning without making a world claim. */
typedef struct {char *key,*alternate,*actor;bool recognized,negative,qualified,contextual;} DocObservation;
void doc_observation_free(DocObservation *o);
bool doc_observation(const Knowledge *k,const char *source,DocObservation *o);
/* Fully accounted source syntax; variants do not add world claims. */
#define DOC_REWRITE_VARIANTS 8
typedef struct {char *text[DOC_REWRITE_VARIANTS];size_t n;} DocRewriteVariants;
bool doc_rewrite_variants(const Knowledge *k,const char *source,DocRewriteVariants *out);
void doc_rewrite_variants_free(DocRewriteVariants *v);
bool doc_rewrite_join_many(const Knowledge *k,const char *const *parts,size_t n,char **candidate);
bool doc_rewrite_join(const Knowledge *k,const char *left,const char *right,char **candidate);
#endif
