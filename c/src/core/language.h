#ifndef MD_LANGUAGE_H
#define MD_LANGUAGE_H

#include "chat.h"
#include <stdint.h>

typedef struct MdLanguageDiscourse MdLanguageDiscourse;

bool md_language_letter_or_number(uint32_t codepoint);

/* Stable identity for every compiled input-language data projection. */
const char *md_language_data_version(void);

/* Return the dictionary lemma only when one registered English verb frame
   uniquely supports the inflected surface form. This is lexical input
   normalization; it does not select a sense or make a core judgment. */
bool md_language_english_verb_lemma(const char *surface, size_t bytes,
                                    char *lemma, size_t capacity);

/* Resolve a unique shared English verb frame. The Japanese meaning is
   returned only when every matching frame has the same gloss; it does not
   select a contextual sense or make a core judgment. */
bool md_language_english_verb_frame(const char *surface, size_t bytes,
                                    char *lemma, size_t capacity,
                                    const char **japanese_meaning);

/* Return a shared Japanese meaning only when every matching English frame
   agrees. Unlike the lemma lookup, this remains useful for synonyms. */
bool md_language_english_verb_meaning(const char *surface, size_t bytes,
                                      const char **japanese_meaning);

typedef enum {
    MD_JAPANESE_VERB_U, MD_JAPANESE_VERB_KU, MD_JAPANESE_VERB_GU,
    MD_JAPANESE_VERB_SU, MD_JAPANESE_VERB_TSU, MD_JAPANESE_VERB_NU,
    MD_JAPANESE_VERB_BU, MD_JAPANESE_VERB_MU, MD_JAPANESE_VERB_RU,
    MD_JAPANESE_VERB_ICHIDAN, MD_JAPANESE_VERB_SURU,
    MD_JAPANESE_VERB_KURU, MD_JAPANESE_VERB_IKU,
    MD_JAPANESE_VERB_CLASS_COUNT
} MdJapaneseVerbClass;

typedef enum {
    MD_JAPANESE_VERB_MATCH_LEGACY_ACTION,
    MD_JAPANESE_VERB_MATCH_PRODUCTIVE
} MdJapaneseVerbMatchMode;

/* Return the longest dictionary or inflected prefix for a Japanese verb.
   A suru entry supplies its nominal stem; other classes supply the dictionary form.
   The caller selects historical action forms or productive conjugations. */
size_t md_language_japanese_verb_prefix(const char *source, size_t bytes,
                                        const char *lemma, MdJapaneseVerbClass conjugation,
                                        MdJapaneseVerbMatchMode mode);

/* Resolve a Japanese inflected verb through the shared bilingual frame table.
   Only the longest match with one English lemma is returned. */
bool md_language_japanese_verb_frame(const char *surface, size_t bytes,
                                     char *english_lemma, size_t capacity,
                                     size_t *matched_bytes);

typedef enum {
    MD_LANGUAGE_CONTENT_NONE, MD_LANGUAGE_CONTENT_SPEECH, MD_LANGUAGE_CONTENT_BELIEF
} MdLanguageContentKind;

typedef struct {
    MdLanguageContentKind kind;
    bool past, negative;
    size_t predicate_begin, predicate_end;
} MdLanguageContentFrame;

/* Resolve a Japanese content predicate or an English clause through the shared
   verb frames. The result classifies its frame, not the quoted content's truth. */
bool md_language_content_frame(const char *surface, size_t bytes, bool english,
                               MdLanguageContentFrame *frame);

#define MD_LANGUAGE_PIECE_LIMIT MD_CHAT_RESULT_LIMIT
#define MD_LANGUAGE_GROUNDING_LIMIT MD_CHAT_RESULT_LIMIT
#define MD_LANGUAGE_PIECE_CAP 1024
#define MD_LANGUAGE_TERM_LIMIT 8

typedef enum { MD_LANGUAGE_TRANSLATE, MD_LANGUAGE_DRAFT, MD_LANGUAGE_POLISH, MD_LANGUAGE_REWRITE } MdLanguageOperation;
typedef enum {
    MD_LANGUAGE_COMPLETE, MD_LANGUAGE_PARTIAL, MD_LANGUAGE_UNSUPPORTED,
    MD_LANGUAGE_LIMIT, MD_LANGUAGE_INVALID, MD_LANGUAGE_CONSTRAINT
} MdLanguageStatus;

typedef enum {
    MD_LANGUAGE_GRAMMAR_STANDARD,
    MD_LANGUAGE_GRAMMAR_COMPOSITIONAL,
    MD_LANGUAGE_GRAMMAR_COMPOSITIONAL_CONTEXT
} MdLanguageGrammarProfile;

typedef struct {
    bool english, polite, concise, friendly;
    const char *purpose, *audience, *deadline;
    bool keep_source_language;
    bool preserve_names, preserve_tense;
    const char *deadline_kind;
    bool extended; /* Enable the versioned compound grammar and modifiers. */
    bool dictionary_modifiers; /* Enable the pinned bilingual adjective and adverb projection. */
    bool contextual_omissions; /* Prefer a unique current topic and matching prior argument roles. */
    bool common_role_resolution; /* Resolve omitted participants through the shared verb frame. */
    bool cross_sentence_role_resolution; /* Resolve sentence-spanning omissions through shared verb frames. */
    bool resolve_compound_subject_by_roles; /* Leave omitted subjects to the shared discourse and verb-role resolver. */
    bool contextual; /* Enable shared subjects and possessive noun phrases. */
    bool discourse; /* Enable R5 reference resolution and fixed lexical arguments. */
    bool semantic_roles; /* Enable R6 shared sense candidates and argument constraints. */
    bool contextual_verb_selection; /* Prefer verb frames supported by explicit semantic roles. */
    bool verb_argument_profiles; /* Fill unspecified verb roles from the pinned shared frame projection. */
    bool verb_profile_link_constraints; /* Fill missing link constraints when an explicit role and link match. */
    bool verb_profile_type_refinement; /* Narrow explicit role types by an overlapping pinned profile. */
    bool contextual_verb_profiles; /* Use the role profile mapped to the selected bilingual verb candidate. */
    bool aspectual; /* Enable R7 aspect and clause-local context. */
    bool partial_clauses; /* Enable R8 partial progress across independent clauses. */
    bool partial_disjunctions; /* Preserve OR alternatives in partial translation. */
    bool noun_morphology; /* Enable R8 WordNet nominal inflections. */
    bool opaque_nouns; /* Preserve syntactically bounded unknown nouns without assigning meaning. */
    bool grounded_references; /* Distinguish lexical descriptions from discourse identity. */
    bool mixed_script_nominals; /* Mixed-script case-marked nominals in a structural probe. */
    bool temporal_evidence; /* Resolve ambiguous finite morphology from time and event relations. */
    bool reader_commas; /* Allow a pause after a parsed Japanese constituent. */
    bool sense_alignment; /* Confirm lexical correspondences against independent bilingual evidence. */
    bool conditional_inflection; /* Resolve Japanese conditional inflections in the shared clause tree. */
    bool argument_subtypes; /* Refine coarse argument classes with independently attested concepts. */
    bool transport_entry; /* Resolve a common boarding event before choosing its target-language form. */
    bool composite_predicates; /* Analyze lexical complements and inflection separately. */
    bool multiword_predicates; /* Resolve source-attested multiword English predicates through the shared grammar. */
    bool separable_multiword_predicates; /* Allow a shared English particle construction around the direct object. */
    bool equivalent_labels; /* Preserve an attested ambiguity through a bilingual label. */
    bool observations; /* Parse the state lexicon only for an observation request. */
    bool nominal_relations; /* Enable explicit nominal attachments. */
    bool nominal_relation_chains; /* Keep up to five linked nominals in the shared grammar. */
    bool draft_literal; /* Internal syntax proof for same-language reporting. */
    bool interaction_activity; /* Keep raw clause positions for dialogue recognition. */
    bool interaction_modalities; /* Preserve polarity, ability, and future in shared activity dialogue. */
    bool predicative_aspect; /* Interpret predicative change, persistence, and location. */
    bool verbal_aspect; /* Distinguish verbal activity, result states, and durative states. */
    bool locative_references; /* Bind case-marked places to an established antecedent. */
    bool partial_nominals; /* Preserve structurally bounded unresolved terms in translation. */
    bool strict_role_proof; /* Check attested noun concepts against the required role types. */
    bool unexpressed_agent; /* Translate an established event whose Japanese agent is unstated. */
    bool compose_dialogue; /* Realize a typed action as a direct conversational message. */
    bool structured_edits; /* Require parsed meaning before claiming a completed polish or contextual draft. */
    MdLanguageGrammarProfile grammar_profile;
    const MdLanguageDiscourse *discourse_context; /* Borrowed for one parse; ranks contextual role candidates only. */
} MdLanguageOptions;

typedef enum {
    MD_LANGUAGE_SUBJECT_UNSTATED,
    MD_LANGUAGE_SUBJECT_SPEAKER,
    MD_LANGUAGE_SUBJECT_SPEAKER_GROUP,
    MD_LANGUAGE_SUBJECT_ADDRESSEE
} MdLanguageObservationSubject;

typedef enum {
    MD_LANGUAGE_STATE_WELLBEING,
    MD_LANGUAGE_STATE_MOOD,
    MD_LANGUAGE_STATE_WORKLOAD,
    MD_LANGUAGE_STATE_READINESS
} MdLanguageObservationKind;

typedef enum {
    MD_LANGUAGE_TENSE_PRESENT, MD_LANGUAGE_TENSE_PAST, MD_LANGUAGE_TENSE_FUTURE
} MdLanguageObservationTense;

typedef enum {
    MD_LANGUAGE_GREETING_NEUTRAL,
    MD_LANGUAGE_GREETING_MORNING,
    MD_LANGUAGE_GREETING_AFTERNOON,
    MD_LANGUAGE_GREETING_EVENING
} MdLanguageGreeting;

bool md_language_greeting(const char *source, size_t bytes, MdLanguageGreeting *greeting,
                         bool *source_english);
const char *md_language_greeting_text(MdLanguageGreeting greeting, bool english);

typedef struct {
    MdLanguageObservationSubject subject;
    MdLanguageObservationKind kind;
    MdLanguageObservationTense tense;
    const char *state, *time; /* Stable Japanese labels. An absent time is NULL. */
    const char *state_english; /* Canonical English adjective for the same state. */
    bool negative, source_english;
    MdChatSpan source, subject_source, predicate_source, time_source;
} MdLanguageObservation;

/* Recognize a self state in one declarative statement. Missing Japanese
   subjects remain unspecified. NULL options use the current state grammar.
   All ranges index the source's UTF-8 bytes. */
bool md_language_observe(const char *source, size_t bytes, const MdLanguageOptions *options,
                         MdLanguageObservation *out);
bool md_language_observe_dialogue(const char *source, size_t bytes, const MdLanguageOptions *options,
                                  MdLanguageObservation *out);

typedef enum {
    MD_LANGUAGE_INTERACTION_CHECKIN,
    MD_LANGUAGE_INTERACTION_LISTEN,
    MD_LANGUAGE_INTERACTION_ACTIVITY
} MdLanguageInteractionKind;

typedef enum {
    MD_LANGUAGE_ROLE_SUBJECT, MD_LANGUAGE_ROLE_OBJECT, MD_LANGUAGE_ROLE_RECIPIENT,
    MD_LANGUAGE_ROLE_DESTINATION, MD_LANGUAGE_ROLE_COUNTERPART, MD_LANGUAGE_ROLE_SOURCE,
    MD_LANGUAGE_ROLE_LOCATION, MD_LANGUAGE_ROLE_REASON,
    MD_LANGUAGE_ROLE_TOPIC, MD_LANGUAGE_ROLE_UNRESOLVED, MD_LANGUAGE_ROLE_TIME
} MdLanguageSemanticRole;
typedef struct { MdLanguageSemanticRole role; MdChatSpan source; } MdLanguageEventRole;

/* A bounded discourse seed assembled from committed conversation roles.
   Surface labels never establish facts or entity types. A unique bilingual
   noun sense may be used only to render the label in the requested language. */
MdLanguageDiscourse *md_language_discourse_open(void);
void md_language_discourse_close(MdLanguageDiscourse *discourse);
bool md_language_discourse_remember_role(MdLanguageDiscourse *discourse,
                                         const char *value, size_t bytes,
                                         bool source_english,
                                         MdLanguageSemanticRole role);
bool md_language_discourse_remember_role_at_focus(MdLanguageDiscourse *discourse,
                                                  const char *value, size_t bytes,
                                                  bool source_english,
                                                  MdLanguageSemanticRole role,
                                                  bool current_focus);
void md_language_discourse_anchor(MdLanguageDiscourse *discourse, size_t source_begin);

typedef enum {
    MD_LANGUAGE_TOPIC_ANY, MD_LANGUAGE_TOPIC_STATE, MD_LANGUAGE_TOPIC_ACTIVITY,
    MD_LANGUAGE_TOPIC_EXPLICIT
} MdLanguageInteractionTopic;

typedef struct {
    MdLanguageInteractionKind kind;
    MdLanguageObservationSubject subject;
    MdLanguageObservationTense tense;
    const char *time, *label, *label_english;
    bool negative, ability, source_english;
    const char *predicate_id;
    MdChatSpan source, subject_source, term_source, counterpart_source, time_source;
    MdLanguageInteractionTopic topic;
    size_t role_count;
    MdLanguageEventRole roles[MD_CHAT_SEMANTIC_ROLE_LIMIT];
} MdLanguageInteraction;

/* Recognize one direct dialogue act. Unexpressed source spans are empty.
   A referential term reports the source phrase without resolving it. */
bool md_language_interact(const char *source, size_t bytes, const MdLanguageOptions *options,
                          MdLanguageInteraction *out);

typedef enum { MD_EVENT_ACTIVITY, MD_EVENT_ADVICE, MD_EVENT_FOCUS } MdDialogueAct;
typedef struct {
    MdDialogueAct act;
    MdChatSpan focus, predicate, statement, question;
    const char *predicate_id;
    MdLanguageEventRole roles[MD_CHAT_SEMANTIC_ROLE_LIMIT];
    size_t role_count;
    bool negative, english;
} MdDialogueEvent;

const char *md_language_semantic_role_name(MdLanguageSemanticRole role);
bool md_language_semantic_role_valid(const char *name, size_t bytes);
bool md_language_event(const char *source, size_t bytes, const MdLanguageOptions *options,
                      MdDialogueEvent *out);

/* Recognize a final direct directive, optionally preceded by statements in
   the contextual profile. This reports mood and polarity only. */
bool md_language_directive(const char *source, size_t bytes,
                           MdLanguageGrammarProfile profile, bool *negative);

/* Classify a direct wh-question through shared grammar. The contextual profile
   permits preceding statements. Unmarked input uses a temporary marker. */
bool md_language_wh_question(const char *source, size_t bytes,
                             MdLanguageGrammarProfile profile,
                             unsigned contextual_questions);

#define MD_LANGUAGE_MEANING_NOMINALS 8
#define MD_LANGUAGE_MEANING_ANCHORS 40
#define MD_LANGUAGE_MEANING_QUANTITIES 16

typedef struct {
    unsigned role, nominal;
    size_t begin, end;
} MdLanguageMeaningAnchor;

typedef struct {
    char amount[192];
    char unit[64], unit_text[64];
    size_t source_begin, source_end;
    unsigned role, nominal, ordinal;
    bool has_unit, unit_known;
} MdLanguageMeaningQuantity;

typedef struct {
    unsigned char determiner, number;
    bool determiner_unstated;
} MdLanguageNominalQualification;

typedef struct {
    char key[1024];
    bool negative;
    size_t qualification_count;
    MdLanguageNominalQualification qualifications[MD_LANGUAGE_MEANING_NOMINALS];
    size_t anchor_count, quantity_count;
    MdLanguageMeaningAnchor anchors[MD_LANGUAGE_MEANING_ANCHORS];
    MdLanguageMeaningQuantity quantities[MD_LANGUAGE_MEANING_QUANTITIES];
    bool quantities_complete;
} MdLanguageMeaning;

typedef enum {
    MD_LANGUAGE_MEANING_DIFFERENT,
    MD_LANGUAGE_MEANING_QUALIFIED,
    MD_LANGUAGE_MEANING_EQUAL
} MdLanguageMeaningMatch;

/* The key represents the content of one resolved statement. It does not
   identify a real-world individual or assert the statement's truth. */
bool md_language_meaning(const char *source, size_t bytes, MdLanguageMeaning *out);

enum {
    MD_LANGUAGE_CONTEXT_REASON_QUESTION = 1u << 0,
    MD_LANGUAGE_CONTEXT_MANNER_QUESTION = 1u << 1,
    MD_LANGUAGE_CONTEXT_TIME_QUESTION = 1u << 2,
    MD_LANGUAGE_CONTEXT_QUANTITY_QUESTION = 1u << 3,
    MD_LANGUAGE_CONTEXT_POLAR_QUESTION = 1u << 4,
    MD_LANGUAGE_CONTEXT_ANAPHORIC_WH = 1u << 5,
    MD_LANGUAGE_CONTEXT_INHERITED_ROLE_QUESTION = 1u << 6,
    MD_LANGUAGE_CONTEXT_QUESTION_ALL = MD_LANGUAGE_CONTEXT_REASON_QUESTION |
                                       MD_LANGUAGE_CONTEXT_MANNER_QUESTION |
                                       MD_LANGUAGE_CONTEXT_TIME_QUESTION
};

typedef enum {
    MD_LANGUAGE_CONTEXTUAL_ANSWER_TEXT,
    MD_LANGUAGE_CONTEXTUAL_ANSWER_QUANTITY,
    MD_LANGUAGE_CONTEXTUAL_ANSWER_POLAR
} MdLanguageContextualAnswerKind;

typedef struct {
    MdLanguageContextualAnswerKind kind;
    unsigned role;
    size_t source_begin, source_end;
    bool supported;
} MdLanguageContextualAnswer;

typedef struct {
    MdLanguageSemanticRole role;
    size_t source_begin, source_end;
} MdLanguageQuestionRole;

#define MD_LANGUAGE_CONDITION_NODE_LIMIT 15u

typedef enum {
    MD_LANGUAGE_CONDITION_ATOM,
    MD_LANGUAGE_CONDITION_AND,
    MD_LANGUAGE_CONDITION_OR
} MdLanguageQuestionConditionKind;

typedef struct {
    MdLanguageQuestionConditionKind kind;
    size_t left, right;
    const char *predicate_id;
    bool negative;
    MdChatSpan source;
    MdLanguageQuestionRole roles[MD_CHAT_SEMANTIC_ROLE_LIMIT];
    size_t role_count;
} MdLanguageQuestionConditionNode;

typedef struct {
    const char *relation_id;
    MdChatSpan source;
    size_t root;
} MdLanguageQuestionConditionScope;

typedef struct {
    MdLanguageQuestionConditionScope scopes[MD_LANGUAGE_CONDITION_NODE_LIMIT];
    MdLanguageQuestionConditionNode nodes[MD_LANGUAGE_CONDITION_NODE_LIMIT];
    size_t scope_count, node_count;
} MdLanguageQuestionConditionMeaning;

typedef struct {
    const char *predicate_id;
    bool inherited_predicate;
    bool polar_question;
    bool negative;
    bool referential_subject;
    MdLanguageSemanticRole asked_role;
    MdChatSpan source;
    MdChatSpan condition;
    MdLanguageQuestionConditionMeaning condition_meaning;
    MdLanguageQuestionRole constraints[MD_CHAT_SEMANTIC_ROLE_LIMIT];
    size_t constraint_count;
} MdLanguageQuestionMeaning;

typedef struct MdLanguageContextualQuestion MdLanguageContextualQuestion;

MdLanguageContextualQuestion *md_language_contextual_question_open(
    const char *question, size_t question_bytes, unsigned contextual_questions);
bool md_language_question_meaning(const char *question, size_t question_bytes,
                                  unsigned contextual_questions,
                                  MdLanguageQuestionMeaning *meaning);
void md_language_contextual_question_close(MdLanguageContextualQuestion *question);
bool md_language_contextual_answer_with_question(
    const MdLanguageContextualQuestion *question,
    const char *statement, size_t statement_bytes,
    const MdLanguageQuestionConditionMeaning *condition_meaning,
    char *out, size_t capacity, MdLanguageContextualAnswer *answer);

/* Resolve a contextual question against its statement sequence.
   The mask gates versioned question forms; expressed roles constrain candidates.
   The selected source span supports citations; quantity answers also return their role. */
bool md_language_contextual_answer(const char *statement, size_t statement_bytes,
                                  const char *question, size_t question_bytes,
                                  unsigned contextual_questions,
                                  char *out, size_t capacity,
                                  MdLanguageContextualAnswer *answer);
bool md_language_polar_question(const char *source, size_t bytes);

/* Comparison keeps unavailable nominal specifications separate from the
   proven proposition. Matching reports coverage without comparing polarity. */
bool md_language_comparison_meaning(const char *source, size_t bytes, MdLanguageMeaning *out);
bool md_language_comparison_meaning_with_verb_roles(const char *source, size_t bytes,
                                                    MdLanguageMeaning *out);
bool md_language_comparison_meaning_with_verb_profile_refinement(const char *source, size_t bytes,
                                                                  MdLanguageMeaning *out);
MdLanguageMeaningMatch md_language_match_meanings(const MdLanguageMeaning *left, const MdLanguageMeaning *right);

/* Type mask for a whole built-in noun label. Unrecognized or conflicting
   entries return zero. A returned mask can still contain several role types. */
unsigned md_language_known_noun_types(const char *text, size_t bytes);

/* Copy the single attested English base of an explicitly plural noun. */
bool md_language_plural_base(const char *word, size_t bytes, char *out, size_t capacity);

/* Classify a complete third-person pronoun using the shared bilingual lexicon. */
bool md_language_is_third_person_pronoun(const char *text, size_t bytes);

typedef enum {
    MD_LANGUAGE_LINK_NONE, MD_LANGUAGE_LINK_AND, MD_LANGUAGE_LINK_BUT, MD_LANGUAGE_LINK_THEN,
    MD_LANGUAGE_LINK_OR
} MdLanguageLink;

const char *md_language_link_word(MdLanguageLink link, bool english);

typedef enum {
    MD_LANGUAGE_TERM_SUBJECT, MD_LANGUAGE_TERM_OBJECT, MD_LANGUAGE_TERM_RECIPIENT,
    MD_LANGUAGE_TERM_DESTINATION, MD_LANGUAGE_TERM_SITE, MD_LANGUAGE_TERM_LOCATION,
    MD_LANGUAGE_TERM_ATTACHMENT, MD_LANGUAGE_TERM_TOPIC, MD_LANGUAGE_TERM_INTERLOCUTOR,
    MD_LANGUAGE_TERM_SOURCE, MD_LANGUAGE_TERM_PREDICATE
} MdLanguageTermRole;

typedef enum {
    MD_LANGUAGE_TERM_UNTRANSLATED, MD_LANGUAGE_TERM_SENSE_UNRESOLVED
} MdLanguageTermState;

typedef struct {
    MdChatSpan source;
    MdLanguageTermRole role;
    MdLanguageTermState state;
} MdLanguageTerm;

typedef struct {
    MdChatSpan source;
    char text[MD_LANGUAGE_PIECE_CAP];
    bool resolved;
    /* A raw edit or caller-supplied heading may contain unanalyzed text. */
    bool analysis_complete, has_proper_name;
    bool unexpressed_agent; /* The source leaves the agent unstated; no actor was resolved. */
    MdChatSpan antecedent; /* Source range covering the preceding sentences used for a reference. */
    MdChatSpan antecedent_clause; /* Earlier asserted clause within the source sentence. */
    MdChatSpan tense_basis; /* Supporting interval or event in the original text. */
    MdLanguageLink leading_link;
    bool shared_subject; /* This linked English clause omits its repeated subject. */
    MdChatSpan link_source; /* Source connector before this translated or unresolved clause. */
    size_t term_count;
    MdLanguageTerm terms[MD_LANGUAGE_TERM_LIMIT];
} MdLanguagePiece;

typedef struct {
    size_t count, unresolved;
    MdLanguagePiece pieces[MD_LANGUAGE_PIECE_LIMIT];
    size_t role_edits;
    size_t grounding_count;
    MdChatSpan grounding[MD_LANGUAGE_GROUNDING_LIMIT];
} MdLanguageResult;

typedef struct {
    const char *question;
    size_t question_length;
    const char *replacement;
    size_t replacement_length;
} MdLanguageRoleEdit;

/* The result's spans index the input UTF-8 bytes, including unresolved
   passages. Purpose, audience and deadline are supplied labels, not facts
   inferred by the generator. The caller owns the source and all options. */
MdLanguageStatus md_language_generate(MdLanguageOperation op, const char *source, size_t length,
                                      size_t begin, size_t end, const MdLanguageOptions *options,
                                      MdLanguageResult *out);
MdLanguageStatus md_language_rewrite_role(const char *source, size_t length,
                                          size_t begin, size_t end,
                                          const MdLanguageOptions *options,
                                          const MdLanguageRoleEdit *edit,
                                          MdLanguageResult *out);

/* Compose all selected, fully analyzed statements from source material into
   one grounded sentence. Topic filtering preserves sentence-to-sentence
   discourse while excluding unrelated propositions. */
MdLanguageStatus md_language_summarize(const char *source, size_t length, size_t begin, size_t end,
                                      const char *topic, size_t topic_length,
                                      const MdLanguageOptions *options, MdLanguageResult *out);

/* Compose one sentence from a bounded, ordered set of accepted source ranges.
   Ranges remain tied to the original UTF-8 source; rendered results are not
   treated as a replacement source for the decision. */
MdLanguageStatus md_language_summarize_ranges(const char *source, size_t length,
                                              const MdChatSpan *ranges, size_t range_count,
                                              const char *topic, size_t topic_length,
                                              const MdLanguageOptions *options,
                                              MdLanguageResult *out);

/* Render the supplied propositional body with an optional exact sentence
   count. Failure leaves no generated body. Source ranges remain in UTF-8. */
MdLanguageStatus md_language_draft_body(const char *source, size_t bytes, size_t sentences,
                                        const MdLanguageOptions *options, MdLanguageResult *out);

/* Turn an action described in a composition request into a sentence through
   the same typed clause grammar and bilingual renderer used by translation. */
MdLanguageStatus md_language_compose_intent(const char *source, size_t bytes,
                                            const MdLanguageOptions *options,
                                            char out[MD_LANGUAGE_PIECE_CAP]);

/* An analyzed field is a whole noun phrase, time expression, or message.
   A partial analysis may still positively identify a proper name. */
bool md_language_check_names(const char *field, size_t bytes, bool message, bool grounded_labels, bool *has_name);

/* Return the target-language label for a known relative time expression. */
const char *md_language_time_label(const char *text, size_t bytes, bool english);

/* Script-based hint only. Returns 0 for Japanese, 1 for English, and -1 if unknown. */
int md_language_locale_hint(const char *field, size_t bytes);

#endif

