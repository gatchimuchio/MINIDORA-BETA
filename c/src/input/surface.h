#ifndef MINIDORA_INPUT_SURFACE_H
#define MINIDORA_INPUT_SURFACE_H

#include "../internal.h"

typedef struct { size_t begin, end; } MdSurfaceSpan;

typedef enum {
    MD_SURFACE_NONE, MD_SURFACE_ARITHMETIC, MD_SURFACE_RELATION, MD_SURFACE_DOCUMENT,
    MD_SURFACE_CHAT, MD_SURFACE_DIALOGUE, MD_SURFACE_CONVERSION, MD_SURFACE_WEB_SOURCE, MD_SURFACE_EXACT_CALCULATION, MD_SURFACE_TYPED_MODEL,
    MD_SURFACE_SAVE_RESULT, MD_SURFACE_CSV, MD_SURFACE_SPECIALIZED, MD_SURFACE_FIELD_REVIEW, MD_SURFACE_WEB_CATALOG, MD_SURFACE_WEB_CANDIDATE, MD_SURFACE_SAVED_NEWS, MD_SURFACE_NEWS_ARTICLE, MD_SURFACE_FICTION, MD_SURFACE_EVENT, MD_SURFACE_SPANISH,
    MD_SURFACE_ANSWER_AUDIO, MD_SURFACE_WEB_CONTINUE
} MdSurfaceKind;
typedef enum {
    MD_SURFACE_REFERENCE_NONE, MD_SURFACE_REFERENCE_ID, MD_SURFACE_REFERENCE_LATEST
} MdSurfaceReference;

typedef enum {
    MD_SURFACE_TARGET_NONE, MD_SURFACE_TARGET_TEXT, MD_SURFACE_TARGET_TOPIC,
    MD_SURFACE_TARGET_DOCUMENT_ID, MD_SURFACE_TARGET_LATEST_DOCUMENT,
    MD_SURFACE_TARGET_JUDGMENT_ID, MD_SURFACE_TARGET_LATEST_JUDGMENT,
    MD_SURFACE_TARGET_CONDITION_ID
} MdSurfaceTargetKind;

typedef struct {
    char integer[22];
    MdSurfaceSpan reference;
    MdSurfaceSpan unit;
    MdSurfaceSpan quantity_span;
    MdSurfaceSpan quantity_group;
    MdSurfaceReference reference_kind;
    const char *unit_id;
} MdSurfaceOperand;

typedef enum {
    MD_SURFACE_QUANTITY_NONE, MD_SURFACE_QUANTITY_SUBSET, MD_SURFACE_QUANTITY_REMOVAL
} MdSurfaceQuantityRelation;

typedef enum {
    MD_SURFACE_QUANTITY_GOAL_NONE, MD_SURFACE_QUANTITY_GOAL_TOTAL, MD_SURFACE_QUANTITY_GOAL_REMAINDER
} MdSurfaceQuantityGoal;

#define MD_SURFACE_QUANTITY_LIMIT MD_QUANTITY_TERM_LIMIT

typedef struct {
    MdSurfaceKind kind;
    const char *operation;
    MdSurfaceOperand left, right;
    MdSurfaceOperand quantity_more[MD_SURFACE_QUANTITY_LIMIT-2];
    size_t quantity_count;
    MdSurfaceSpan subject, object;
    MdSurfaceSpan condition, unresolved_condition;
    bool negative_relation, negative_request;
    MdSurfaceReference document_reference;
    const char *document_media;
    size_t part_reference;
    bool numeric_selection;
    MdSurfaceSpan span, temporal;
    const char *time_kind;
    bool after_previous, condition_exception, conversational_followup;
    MdSurfaceTargetKind object_kind, comparison_kind;
    MdSurfaceSpan comparison, focus;
    MdSurfaceSpan counted_target;
    MdSurfaceSpan quantity_selector, quantity_relation_span, quantity_scope;
    MdSurfaceQuantityRelation quantity_relation;
    MdSurfaceQuantityGoal unresolved_quantity_goal;
    MdSurfaceSpan unresolved_quantity_span, quantity_property, quantity_topic;
    MdSurfaceSpan conversion_amount, conversion_from, conversion_to;
    MdSurfaceSpan exact_operands[MD_SURFACE_QUANTITY_LIMIT];
    size_t exact_count;
    bool persist_quantity_groups, quantity_story;
    const char *output_locale, *output_format, *style, *amount_kind, *referenced_operation;
    const char *display_issue;
    size_t display_limit;
    size_t amount;
    MdSurfaceSpan question, audience, deadline, purpose, prohibition;
    MdSurfaceSpan message, action, correction_judgment, draft_meta;
    bool draft_reported, draft_literal_word, save_output;
    const char *deadline_kind, *draft_format;
    size_t selection;
    MdSurfaceSpan fields[8];
    struct {
        const char *genre, *tone, *audience, *voice, *issue;
        MdSurfaceSpan protagonist, setting, props[3];
        size_t prop_count, sentences;
    } fiction;
} MdSurface;

#define MD_SURFACE_CLAUSES 4
typedef struct {
    MdSurface clauses[MD_SURFACE_CLAUSES];
    size_t count;
    bool save_complete, serial_sources;
} MdSurfaceDocument;

/* Input is a bounded, validated UTF-8 line. Spans use original byte offsets. */
bool md_surface_parse(const char *text, size_t bytes, MdSurface *out);
bool md_surface_spanish(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_named_return(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_document(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_chat(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_dialogue(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_dialogue_r3(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_dialogue_r4(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_dialogue_r11(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_dialogue_r13(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_dialogue_r14(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_dialogue_r15(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_dialogue_r16(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_dialogue_r17(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_dialogue_r18(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_dialogue_r19(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_dialogue_r20(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_dialogue_r21(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_dialogue_r30(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_dialogue_r31(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_dialogue_r33(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_dialogue_r34(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_dialogue_r35(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_dialogue_r36(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r2(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_fiction(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r8(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r9(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r10(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r11(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r13(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r14(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r16(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r17(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r18(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r19(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r20(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r23(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r24(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r25(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r28(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r29(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r31(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r32(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r35(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r36(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r42(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r45(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r46(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r47(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r49(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r50(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r54(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r60(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r61(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r62(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r63(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r64(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r65(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r66(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r67(const char *text, size_t bytes, MdSurfaceDocument *out);
typedef enum { MD_SURFACE_NO_WEB_REQUEST, MD_SURFACE_INVALID_WEB_REQUEST, MD_SURFACE_WEB_REQUEST } MdSurfaceWebStatus;
MdSurfaceWebStatus md_surface_web_request(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_spanish_r10(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_spanish_r9(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_evidence_request(const char *text,size_t bytes,MdSurfaceDocument *out);
bool md_surface_parse_c70_r7(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r6(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r5(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r4(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_parse_c70_r3(const char *text, size_t bytes, MdSurfaceDocument *out);
bool md_surface_number_text(const char *raw, size_t length, char out[192]);

enum { MD_SURFACE_CONDITION_LIMIT = 24 };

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
    size_t count, root;
    MdSurfaceConditionNode nodes[MD_SURFACE_CONDITION_LIMIT];
} MdSurfaceCondition;

typedef enum { MD_SURFACE_NO_CONDITION, MD_SURFACE_INVALID_CONDITION, MD_SURFACE_CONDITION } MdSurfaceConditionStatus;

MdSurfaceConditionStatus md_surface_condition(const char *text, size_t bytes, MdSurfaceCondition *out);

#endif
