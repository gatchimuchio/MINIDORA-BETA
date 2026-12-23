/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_EVENT_H
#define MD_CHAT_EVENT_H
/* Event graph: named roles, polarity, temporal form and original evidence.
 * A missing role is unknown; it is not a wildcard assertion or a negative. */
enum { EV_AGENT, EV_THEME, EV_DEST, EV_SOURCE, EV_LOC, EV_TIME, EV_TOOL, EV_REASON, EV_ROLES };
typedef enum { EV_UNSPEC, EV_NONPAST, EV_PAST, EV_FUTURE } EvTense;
typedef struct {
    char *predicate,*role[EV_ROLES],*document;
    int ask; /* -2 statement, -1 polar question, or requested role */
    EvTense tense;
    bool negative,english,inverse,modal;
} EventFrame;
#define EVENT_CAP 128
typedef struct {EventFrame frames[EVENT_CAP];size_t count,focus;bool focus_valid,used;} EventGraph;
typedef struct {EventFrame frames[16];size_t count;bool handled,ambiguous;} EventPlan;
void event_frame_free(EventFrame *f);
void event_graph_free(EventGraph *g);
void event_plan_free(EventPlan *p);
bool event_parse(const Knowledge *k,const char *input,EventFrame *f);
/* Source admission: known/dictionary-licensed predicate, explicit roles,
 * no contextual/qualified clauses or inferred open-verb predicates. */
bool event_parse_strict_ja(const Knowledge *k,const char *input,EventFrame *f);
bool event_plan(const Knowledge *k,const char *text,const EventGraph *g,EventPlan *p);
bool event_store(EventGraph *g,const EventFrame *f);
void event_focus_query(EventGraph *g,const EventFrame *q);
bool event_followup(const EventGraph *g,const char *input,EventPlan *p);
bool event_query(const Knowledge *k,const EventGraph *g,const EventFrame *q,Evidence *ev);
bool event_reply(ChatBuf *b,const Knowledge *k,const EventFrame *q,const MdDecisionItem *it,const Evidence *ev);
bool event_realize(ChatBuf *b,const Knowledge *k,const EventFrame *f,bool en);
bool event_translate(const Knowledge *k,const char *input,bool en,Evidence *e);
/* Conjugation and lexical analysis are independent of dialogue and evidence. */
typedef struct {const char *predicate;EvTense tense;bool negative;size_t offset,bytes;} VerbMatch;
/* Inverse Japanese morphology returns only dictionary-licensed,
 * forward-round-tripped readings of a complete predicate surface. */
typedef struct {char lemma[128];const char *kind;EvTense tense;bool negative,polite;} JaVerb;
#define JA_VERB_MAX 16
typedef struct {JaVerb v[JA_VERB_MAX];size_t n;bool limited;} JaVerbs;
bool morph_ja_dictionary(const Knowledge *k,const char *surface,JaVerbs *out);
bool event_frame_matches(const EventFrame *source,const EventFrame *query,bool relative);
bool event_frame_same(const EventFrame *a,const EventFrame *b);
bool morph_verb_ja(const Knowledge *k,const char *text,VerbMatch *m);
bool morph_verb_en(const Knowledge *k,const char *text,VerbMatch *m);
bool morph_register_ja(const Knowledge *k,const char *s,char **out);
bool morph_realize(const Knowledge *k,const char *predicate,bool en,EvTense tense,bool negative,bool third,ChatBuf *b);
#endif
