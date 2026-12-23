/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_READING_H
#define MD_CHAT_READING_H
/* Local document semantics: explicit states, possession and event roles.
 * The index does not decide truth and is never global factual memory. */
typedef enum { RD_STATE,RD_CLASS,RD_PLACE,RD_TIME,RD_HAVE,RD_PROPERTY } ReadKind;
typedef struct {
    char *subject,*value,*relation,*source;
    ReadKind kind;
    EvTense tense;
    bool negative;
} ReadObservation;
#define READ_OBSERVATIONS 1024
typedef struct {
    ReadObservation *items;size_t count;
    DocGraph *graph;
    char *focus,*antecedent,*antecedent_source;
    bool limited;
} ReadIndex;
typedef struct {bool handled,polar,conflict,focus_ambiguous,blocked;char *focus;} ReadResult;
void reading_index_free(ReadIndex *r);
void reading_result_free(ReadResult *r);
bool reading_index_build(const Knowledge *k,const char *body,ReadIndex *index,EventGraph *events);
bool reading_index_query(const Knowledge *k,ReadIndex *index,const EventGraph *events,const char *question,Evidence *e,ReadResult *result);
bool reading_focus(ReadIndex *index,const char *subject);
char *reading_resolve_question(const ReadIndex *index,const char *question);
#endif
