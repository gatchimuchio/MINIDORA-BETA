/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_DISCOURSE_H
#define MD_CHAT_DISCOURSE_H
/* A rhetorical plan references evidence coordinates; it contains no
 * predetermined answer. Generation happens after HDS recognition. */
typedef struct {
    char *subject[8],*relation[8];
    size_t count;
    bool handled,english,brief,accessible,compare,bullet;
} ExplainPlan;
void explain_free(ExplainPlan *p);
bool explain_plan(const Knowledge *k,const SemFocus *focus,const char *input,ExplainPlan *p);
bool explain_render(ChatBuf *b,const Knowledge *k,const ExplainPlan *p,const MdDecisionResult *d);
/* Explicitly requested text realization. The input supplies the content
 * or rhetorical roles; this module does not send messages or invent facts. */
bool compose_correspondence(const char *material,bool english,char **candidate);
bool compose_candidate(const char *input,const char *previous,bool source_only,bool *handled,char **candidate,const char **source);
bool section_compose(const Knowledge *k,const char *input,const char *reference,bool *handled,char **candidate,const char **used_source,const char **failure);
/* Source-only semantic plan; no knowledge or conversation mutation. */
bool docplan_auto(const Knowledge *k,const char *source,bool en,char **candidate);
bool docplan_bind(const Knowledge *k,const char *source,const char *const *names,size_t count,ChatBuf *bodies,bool en,bool *valid);
/* Explicit rhetorical role markers used by source-preserving summaries. */
bool discourse_anchor(const char *s);
#endif
