/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_INTERNAL_H
#define MD_CHAT_INTERNAL_H
#include "対話.h"
#include "判断.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <ctype.h>
#include <math.h>
#define CHAT_TEXT_MAX 8192
#define CHAT_INPUT_MAX (256u*1024u)
#define CHAT_DOCUMENT_MAX (512u*1024u)
#define CHAT_DOCUMENT_SEGMENTS 4096u
#define CHAT_QUERY_MAX 1024
#define CHAT_FACT_MAX 100000
#define CHAT_EVIDENCE_MAX 16
typedef struct {char *s;size_t n,cap;bool failed;} ChatBuf;
bool cb_addn(ChatBuf *b,const char *s,size_t n);
bool cb_add(ChatBuf *b,const char *s);
bool cb_fmt(ChatBuf *b,const char *fmt,...);
char *cb_take(ChatBuf *b);
char *chat_dup(const char *s);
char *chat_slice(const char *s,size_t n);
char *chat_trim(const char *s);
char *chat_replace(const char *s,const char *from,const char *to);
bool chat_utf8(const char *s);
bool chat_contains(const char *s,const char *part);
bool chat_equal(const char *a,const char *b);
bool chat_ascii_word_match(const char *hay,const char *needle);
const char *chat_grouped_integer_end(const char *s);
bool chat_is_english(const char *s);
bool chat_text(char **out,const char *s);
FILE *chat_fopen(const char *path,const char *mode);
bool chat_replace_file(const char *from,const char *to);
void chat_remove_file(const char *path);
typedef struct {char *subject,*relation,*value,*origin,*document;bool user;} Fact;
typedef struct {char *kind,*alias,*canonical;} Alias;
#include "chat_lexicon.h"
typedef struct {Fact *facts;size_t count,capacity;Alias *aliases;size_t alias_count,alias_capacity;char *memory_path;Lexicon *lexicon;} Knowledge;
bool constrained_construct(const Knowledge *k,const char *input,char **result,bool *recognized);
bool kb_open(Knowledge *k,const char *facts,const char *vocab,const char *memory);
void kb_close(Knowledge *k);
bool kb_add(Knowledge *k,const char *s,const char *r,const char *v,bool user,const char *origin,const char *document);
bool kb_remember(Knowledge *k,const char *s,const char *r,const char *v);
bool kb_forget(Knowledge *k,const char *s,const char *r,size_t *removed);
const char *kb_alias(const Knowledge *k,const char *kind,const char *text);
const char *kb_label(const Knowledge *k,const char *kind,const char *canonical,bool english);
size_t kb_entities(const Knowledge *k,const char *text,char **out,size_t cap);
const char *kb_relation_key(const char *relation);
bool kb_english_surface(const char *relation);
bool kb_english_relation(const char *base,const char *candidate);
const char *kb_relation(const Knowledge *k,const char *text);
typedef struct {MdDecisionEvidence e[CHAT_EVIDENCE_MAX];size_t n;char *owned[CHAT_EVIDENCE_MAX*4];size_t allocated;} Evidence;
bool evidence_add(Evidence *ev,const char *val,const char *source,const char *doc,const char *version);
void evidence_free(Evidence *ev);
bool kb_collect_english(const Knowledge *k,const char *subject,const char *relation,Evidence *ev);
bool kb_collect(const Knowledge *k,const char *subject,const char *relation,Evidence *e);
bool kb_is_a(const Knowledge *k,const char *subject,const char *class_name,Evidence *e);
bool kb_related(const Knowledge *k,const char *query,Evidence *ev); /* lexical retrieval, not truth */
bool kb_properties(const Knowledge *k,const char *subject,char **out,size_t max);
typedef enum {
    CHAT_FACT,CHAT_COMPARE,CHAT_CALCULATE,CHAT_SUMMARIZE,CHAT_REMEMBER,CHAT_FORGET,CHAT_SEARCH,
    CHAT_PROVE,CHAT_RECALL,CHAT_SOCIAL,CHAT_CLARIFY
} ChatIntent;
typedef struct {ChatIntent intent;char *subject,*other,*relation,*text,*value;bool english,lexical_definition,lexical_class;} ChatQuery;
void query_free(ChatQuery *q);
bool language_parse(const Knowledge *k,const char *input,const char *last_topic,const char *last_relation,ChatQuery *out);
bool calculation(const char *text,Evidence *ev);
bool quantity_base(const char *unit,long double value,const char **dimension,long double *base);
bool quantity_read(const char *s,long double *v,char **unit);
bool quantity_order(long double a,const char *au,long double b,const char *bu,int *order,long double *delta,const char **delta_unit);
bool summarize(const char *text,Evidence *ev);
bool summary_document(const char *text,char **candidate);
typedef struct {char *title,*url,*snippet;} SearchHit;
typedef struct {SearchHit hits[5];size_t count;char error[160];} SearchResults;
void search_results_free(SearchResults *r);
bool web_parse_response(const char *body,bool wiki,bool eng,SearchResults *r);
bool web_search(const char *query,const char *endpoint,MdWebProvider provider,SearchResults *r);
bool web_parse_general_html(const char *body,SearchResults *r);
bool web_parse_general_rss(const char *body,SearchResults *r);
bool web_endpoint_valid(const char *endpoint);
bool web_http_get(const char *url,ChatBuf *body,long *status,char *error,size_t error_cap);
const char *web_transport(void);
bool web_available(void);
#include "chat_semantic.h"
#include "chat_event.h"
#include "chat_openverb.h"
#include "chat_discourse.h"
#include "chat_request.h"
#include "chat_revision.h"
#include "chat_relation.h"
#include "chat_narrative.h"
#include "chat_scene.h"
#include "chat_retrieve.h"
#include "chat_contract.h"
#include "chat_unicode.h"
#include "chat_lexical.h"
#include "chat_converse.h"
#include "chat_meaning.h"
#include "chat_sessionfact.h"
#include "chat_concept.h"
#include "chat_textplan.h"
#include "chat_discussion.h"
#include "chat_deliberate.h"
#include "chat_goalplan.h"
#include "chat_infer.h"
#include "chat_categorical.h"
#include "chat_ground.h"
#include "chat_synthesis.h"
#include "chat_task.h"
#include "chat_author.h"
#include "chat_writeplan.h"
#include "chat_content.h"
#include "chat_docgraph.h"
#include "chat_reading.h"
typedef struct {char *input,*answer;} Turn;
struct MdChat {
    Knowledge knowledge;
    MdDecisionSession decision;
    SemFocus focus;
    LogicTask premise_context;
    RelTask relation_context;
    EventGraph events;
    ConvContext conversation;
    MeaningGraph meaning;
    ReferenceStore references;ReferenceDoc reading;
    EventGraph reading_events;ReadIndex reading_index;bool reading_active,reference_control;
    ReferenceState *legacy_reading;MdDecisionSession legacy_reading_decision;bool legacy_reading_active,legacy_reading_preview;
    ResultSet result,pending_result,answer_form_result,retry_result;
    FormSnapshot answer_form,pending_form,status_form,retry_form;
    bool retry_document;
    WriterState *answer_writer,*pending_writer;
    WritePlan retry_write_plan; OutContract retry_write_contract;
    OutContract session_format,session_temporary;char *session_format_source,*session_temporary_source;size_t session_format_revision,session_remaining;
    bool answer_form_document,pending_form_document,writer_followup;
    TaskArchive tasks;
    bool last_resolved;
    NamedDrafts documents;
    bool conversation_used,document_candidate,document_update_selected;
    char *last_topic,*last_relation,*last_input,*last_answer,*last_document;
    ContentMaterial *document_material,*pending_material;
    bool web_enabled;
    MdWebProvider web_provider;
    size_t web_searches,web_sources,web_failures,web_general,web_wikipedia,web_configured;
    char *search_endpoint;
    Turn history[32];size_t turn_count;
};
#endif
