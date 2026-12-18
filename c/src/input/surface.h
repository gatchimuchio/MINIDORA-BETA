#ifndef MINIDORA_INPUT_SURFACE_H
#define MINIDORA_INPUT_SURFACE_H

#include "../internal.h"
#include "../core/language.h"

typedef struct { size_t begin, end; } MdSurfaceSpan;

enum { MD_SURFACE_PLAN_TASK_LIMIT = 10 };

typedef struct {
    MdSurfaceSpan name, predecessors[MD_SURFACE_PLAN_TASK_LIMIT];
    unsigned duration_minutes, people;
    size_t predecessor_count;
    bool duration_present, people_present;
} MdSurfacePlanTask;

typedef struct {
    unsigned dialogue_revision;
    unsigned c50_revision;
    unsigned c70_revision;
    bool shared_action_meanings;
    unsigned contextual_question_features;
    const MdLanguageOptions *language_options; /* Borrowed during the active parse. */
    bool chat, dialogue, normalized_dialogue, normalized_greeting, activity_events;
    bool compound_clause_candidates;
    bool draft_role_edits;
    bool role_replacements;
    bool contextual_source_answers;
    bool contextual_dialogue_answers;
    bool contextual_surface_questions;
    bool free_text_translation;
    bool typed_context_questions;
    bool typed_polar_questions;
    bool unresolved_candidate_ties;
    bool topic_source_lookup;
    bool typed_question_source_lookup;
} MdSurfaceProfile;

typedef enum {
    MD_SURFACE_NONE, MD_SURFACE_ARITHMETIC, MD_SURFACE_RELATION, MD_SURFACE_DOCUMENT,
    MD_SURFACE_CHAT, MD_SURFACE_DIALOGUE, MD_SURFACE_CONVERSION, MD_SURFACE_WEB_SOURCE, MD_SURFACE_EXACT_CALCULATION, MD_SURFACE_TYPED_MODEL,
    MD_SURFACE_SAVE_RESULT, MD_SURFACE_CSV, MD_SURFACE_SPECIALIZED, MD_SURFACE_FIELD_REVIEW, MD_SURFACE_WEB_CATALOG, MD_SURFACE_WEB_CANDIDATE, MD_SURFACE_SAVED_NEWS, MD_SURFACE_NEWS_ARTICLE, MD_SURFACE_FICTION, MD_SURFACE_EVENT, MD_SURFACE_SPANISH,
    MD_SURFACE_ANSWER_AUDIO, MD_SURFACE_WEB_CONTINUE, MD_SURFACE_RELATION_RULE
} MdSurfaceKind;
typedef enum {
    MD_SURFACE_REFERENCE_NONE, MD_SURFACE_REFERENCE_ID, MD_SURFACE_REFERENCE_LATEST
} MdSurfaceReference;

typedef enum {
    MD_SURFACE_TARGET_NONE, MD_SURFACE_TARGET_TEXT, MD_SURFACE_TARGET_TOPIC,
    MD_SURFACE_TARGET_DOCUMENT_ID, MD_SURFACE_TARGET_LATEST_DOCUMENT,
    MD_SURFACE_TARGET_JUDGMENT_ID, MD_SURFACE_TARGET_LATEST_JUDGMENT,
    MD_SURFACE_TARGET_CONDITION_ID, MD_SURFACE_TARGET_RECORD_ID
} MdSurfaceTargetKind;

typedef struct {
    char integer[22];
    MdSurfaceSpan reference;
    MdSurfaceSpan unit;
    MdSurfaceSpan quantity_span;
    MdSurfaceSpan quantity_group;
    MdSurfaceReference reference_kind;
    const char *unit_id;
    bool condition_reference;
} MdSurfaceOperand;

typedef enum {
    MD_SURFACE_QUANTITY_NONE, MD_SURFACE_QUANTITY_SUBSET, MD_SURFACE_QUANTITY_REMOVAL
} MdSurfaceQuantityRelation;

typedef enum {
    MD_SURFACE_QUANTITY_GOAL_NONE, MD_SURFACE_QUANTITY_GOAL_TOTAL, MD_SURFACE_QUANTITY_GOAL_REMAINDER
} MdSurfaceQuantityGoal;

#define MD_SURFACE_QUANTITY_LIMIT MD_QUANTITY_TERM_LIMIT

enum { MD_SURFACE_RULE_PREMISE_LIMIT = MD_REL_DOCUMENT_PREMISES };
enum { MD_SURFACE_CONDITION_LIMIT = MD_CONDITION_EXPRESSION_LIMIT };

typedef struct {
    MdSurfaceSpan subject, object;
    bool negative;
} MdSurfaceRuleAtom;

typedef struct { const char *name; MdSurfaceSpan source; } MdSurfaceSemanticRole;

typedef enum {
    MD_SURFACE_MEANING_NONE, MD_SURFACE_MEANING_INTERACTION,
    MD_SURFACE_MEANING_OBSERVATION, MD_SURFACE_MEANING_GREETING,
    MD_SURFACE_MEANING_QUESTION
} MdSurfaceMeaningKind;

typedef struct {
    MdLanguageGreeting kind;
    bool source_english;
} MdSurfaceGreeting;

typedef struct {
    MdLanguageQuestionMeaning meaning;
    size_t source_offset;
} MdSurfaceQuestion;

typedef struct {
    MdSurfaceMeaningKind kind;
    union {
        MdLanguageInteraction interaction;
        MdLanguageObservation observation;
        MdSurfaceGreeting greeting;
        MdSurfaceQuestion question;
    } value;
} MdSurfaceDialogueMeaning;

typedef struct {
    MdSurfaceKind kind;
    const char *operation;
    const char *relation_id;
    MdSurfaceOperand left, right;
    MdSurfaceOperand quantity_more[MD_SURFACE_QUANTITY_LIMIT-2];
    size_t quantity_count;
    MdSurfaceSpan subject, object;
    MdSurfaceSpan rule_subject, rule_object, rule_variable;
    MdSurfaceRuleAtom rule_premises[MD_SURFACE_RULE_PREMISE_LIMIT];
    size_t rule_premise_count;
    bool rule_negative;
    MdSurfaceSpan condition, unresolved_condition;
    MdSurfaceSpan condition_references[MD_CONDITION_REFERENCE_LIMIT];
    size_t condition_reference_count;
    bool negative_relation, negative_request;
    MdSurfaceReference document_reference;
    const char *document_media;
    size_t part_reference, result_part;
    bool numeric_selection, table_result_reference;
    MdSurfaceSpan span, temporal;
    bool source_freshness;
    const char *time_kind;
    bool after_previous, condition_exception, condition_reference, condition_revision_request;
    bool conversational_followup;
    MdSurfaceTargetKind object_kind, comparison_kind;
    MdSurfaceSpan comparison, focus, result_pointer;
    MdSurfaceSpan counted_target;
    MdSurfaceSpan quantity_selector, quantity_relation_span, quantity_scope;
    MdSurfaceQuantityRelation quantity_relation;
    MdSurfaceQuantityGoal unresolved_quantity_goal;
    MdSurfaceSpan unresolved_quantity_span, quantity_property, quantity_topic;
    MdSurfaceSpan conversion_amount, conversion_from, conversion_to, conversion_selector;
    bool conversion_source_quantity, conversion_source_judgment;
    MdSurfaceSpan exact_operands[MD_SURFACE_QUANTITY_LIMIT];
    size_t exact_count;
    bool persist_quantity_groups, quantity_story;
    const char *output_locale, *output_format, *style, *amount_kind, *referenced_operation;
    const char *display_issue;
    MdSurfaceSpan unresolved_constraint;
    bool preserve_names, preserve_tense;
    size_t display_limit;
    size_t amount;
    MdSurfaceSpan question, audience, deadline, purpose, prohibition;
    MdSurfaceSpan message, action, correction_judgment, draft_meta;
    MdSurfaceDialogueMeaning dialogue_meaning;
    const char *predicate_id;
    MdSurfaceSemanticRole semantic_roles[MD_CHAT_SEMANTIC_ROLE_LIMIT];
    size_t semantic_role_count;
    MdSurfaceSpan role_question, role_replacement;
    const char *draft_role;
    bool draft_reported, draft_literal_word, save_output;
    const char *deadline_kind, *draft_format;
    size_t selection;
    MdSurfaceSpan fields[8];
    struct {
        MdSurfacePlanTask tasks[MD_SURFACE_PLAN_TASK_LIMIT];
        size_t count;
        unsigned deadline_minutes, people;
        bool deadline_present, parallel, parallel_present, revision;
    } plan;
    struct {
        const char *genre, *tone, *audience, *voice, *issue;
        MdSurfaceSpan protagonist, setting, props[3];
        size_t prop_count, sentences;
    } fiction;
} MdSurface;

#define MD_SURFACE_CLAUSES 4
#define MD_SURFACE_INTERPRETATIONS 2
typedef struct {
    MdSurface clauses[MD_SURFACE_CLAUSES];
    size_t count;
    bool save_complete, serial_sources;
} MdSurfaceInterpretation;
typedef struct {
    MdSurface clauses[MD_SURFACE_CLAUSES];
    size_t count;
    bool save_complete, serial_sources, ambiguous;
    size_t interpretation_count;
    MdSurfaceInterpretation interpretations[MD_SURFACE_INTERPRETATIONS];
    bool interpretations_truncated;
} MdSurfaceDocument;

/* Input is a bounded, validated UTF-8 line. Spans use original byte offsets. */
bool md_surface_parse(const char *text, size_t bytes, MdSurface *out);
bool md_surface_chat_source_operation(const char *operation, const MdSurfaceProfile *profile);
bool md_surface_parse_profile(const char *text, size_t bytes, MdSurfaceProfile profile,
                              MdSurfaceDocument *out);
bool md_surface_same_meaning(const MdSurface *left, const MdSurface *right);
bool md_surface_spanish(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_named_return(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_document(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_chat(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_dialogue(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_fiction(const char *text, size_t bytes, MdSurfaceDocument *out);
typedef enum { MD_SURFACE_NO_WEB_REQUEST, MD_SURFACE_INVALID_WEB_REQUEST, MD_SURFACE_WEB_REQUEST } MdSurfaceWebStatus;
MdSurfaceWebStatus md_surface_web_request(const char *text, size_t bytes, MdSurfaceProfile profile,
                                          MdSurfaceDocument *out);
bool md_surface_spanish_r10(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_spanish_r9(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_evidence_request(const char *text,size_t bytes,MdSurfaceDocument *out);
bool md_surface_number_text(const char *raw, size_t length, char out[192]);
bool md_surface_number_prefix(const char *raw,size_t length,size_t *prefix_bytes,char out[192]);

typedef enum {
    MD_PREDICATE_EQUAL, MD_PREDICATE_LESS, MD_PREDICATE_AT_MOST,
    MD_PREDICATE_GREATER, MD_PREDICATE_AT_LEAST, MD_PREDICATE_EXISTS,
    MD_PREDICATE_NOT, MD_PREDICATE_AND, MD_PREDICATE_OR
} MdSurfacePredicate;

typedef struct {
    MdSurfacePredicate kind;
    size_t left, right;
    MdSurfaceOperand first, second;
} MdSurfaceConditionNode;

typedef struct {
    bool register_condition;
    size_t count, root;
    MdSurfaceConditionNode nodes[MD_SURFACE_CONDITION_LIMIT];
} MdSurfaceCondition;

typedef enum { MD_SURFACE_NO_CONDITION, MD_SURFACE_INVALID_CONDITION, MD_SURFACE_CONDITION } MdSurfaceConditionStatus;

MdSurfaceConditionStatus md_surface_condition(const char *text, size_t bytes, MdSurfaceCondition *out);
MdSurfaceConditionStatus md_surface_condition_profile(const char *text, size_t bytes,
                                                       MdSurfaceProfile profile,
                                                       MdSurfaceCondition *out);

#endif
