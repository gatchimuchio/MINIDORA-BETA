/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_MEANING_H
#define MD_CHAT_MEANING_H
/* Conversation-scoped graph. Nodes are open-vocabulary propositions; an
 * edge is an observed speaker relation, not a world fact. No graph item is
 * exported to WebRun or written to persistent factual memory. */
#define MEAN_MAX 96
#define MEAN_RESULTS 8
typedef enum {
    ME_ASSERT,ME_POSITION,ME_CAUSE,ME_IF,ME_PRIORITY,ME_DISTINCT,
    ME_PURPOSE,ME_CONTRAST,ME_RESTATE,ME_REFERENCE,ME_SEQUENCE,ME_SCOPE,ME_NORM,ME_EQUIVALENT
} MeaningRelation;
typedef struct {
    char *left,*right,*source,*literal;
    MeaningRelation relation;
    size_t turn;
    bool negative,english,withdrawn;
} MeaningRecord;
typedef struct {
    MeaningRecord records[MEAN_MAX];
    size_t count,turn;
    char *focus;
    bool focus_english;
} MeaningGraph;
typedef struct {char *text,*document;} MeaningItem;
typedef struct {
    MeaningItem items[MEAN_RESULTS];
    size_t count;
    bool handled,english,complete,application,conflict,truncated;
    const char *missing_ja,*missing_en;
} MeaningAnswer;
/* Shared normalization and result construction for discourse modules.
   The literal remains available separately from its polarity-stripped key. */
char *meaning_key(const char *s);
char *meaning_assertion_key(const char *s,bool en,bool *neg);
bool meaning_answer_add(MeaningAnswer *a,ChatBuf *out,ChatBuf *doc);
void meaning_graph_free(MeaningGraph *g);
bool meaning_accept(MeaningGraph *g,const ConvPlan *p,const char *input);
void meaning_answer_free(MeaningAnswer *a);
/* Query only the speaker's recorded discourse. Unscoped public questions
 * without an exact matching proposition remain with the factual modules. */
bool meaning_query(const MeaningGraph *g,const char *input,MeaningAnswer *a);
/* Infer a scoped consequence from a freshly asserted proposition without
 * requiring a special query or adjacency to the original premise. */
bool meaning_continue(const MeaningGraph *g,const ConvPlan *p,MeaningAnswer *a);
#endif
