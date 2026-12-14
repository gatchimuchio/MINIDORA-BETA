#ifndef MD_SPECIAL_SCIENCE_H
#define MD_SPECIAL_SCIENCE_H

#include "special_math.h"
#include "language.h"

typedef enum {
    MD_SCIENCE_MATRIX_CLASSIFY,
    MD_SCIENCE_DENSITY_SIMILARITY,
    MD_SCIENCE_QUANTUM_EXPECTATION,
    MD_SCIENCE_PROJECTIVE_PROBABILITY,
    MD_SCIENCE_SPECTRAL_PROBABILITY
} MdScienceOperation;

/* Matrix entries and vector components use exact real scalars or objects
   with an explicit real and imaginary part. Dimensions are limited to 8. */
MdStatus md_science_evaluate(const MdJson *input, int object, MdScienceOperation operation,
                             MdMathResult *result);

typedef enum {
    MD_SCIENCE_OBSERVATIONS_BASIC,
    MD_SCIENCE_OBSERVATIONS_LINKED,
    MD_SCIENCE_OBSERVATIONS_QUANTITIES,
    MD_SCIENCE_OBSERVATIONS_GROUPED_BINARY
} MdScienceObservations;

typedef enum {
    MD_SCIENCE_INPUT_LEGACY,
    MD_SCIENCE_INPUT_UNIQUE,
    MD_SCIENCE_INPUT_SHARED_DIRECTIVE,
    MD_SCIENCE_INPUT_SHARED_WH,
    MD_SCIENCE_INPUT_COMPOSITIONAL,
    MD_SCIENCE_INPUT_CONTEXTUAL
} MdScienceInputProfile;

typedef struct {
    char input[MD_WIRE_CAP];
    size_t input_length;
    char item[64];
    MdScienceOperation operation;
    bool model, recognized, selected;
} MdScienceQuestion;

/* Apply an explicitly selected scientific model to its typed observations. */
MdStatus md_science_model(MdKnowledge *pack, const MdJson *input, int object,
                          MdScienceObservations observations,MdMathResult *result);

/* Resolve a science question with consecutive A), B), ... choices.
   SCIENCE_CHOICE_CONDITIONAL supplies a result for presentation only. */
MdStatus md_science_choice(MdKnowledge *pack, const char *text, size_t length, bool extended,
                           bool conditional,MdScienceObservations observations,
                           MdScienceInputProfile profile,MdMathResult *result);

/* Bind free text to typed model input. The registered core capability executes it. */
MdStatus md_science_question_prepare(MdKnowledge *pack, const char *text, size_t length,
                                     MdScienceObservations observations,MdScienceInputProfile profile,
                                     MdScienceQuestion *question,MdMathResult *result);


enum { MD_SCIENCE_EVIDENCE_LIMIT = 8, MD_SCIENCE_EVIDENCE_TERM_CAP = 256,
       MD_SCIENCE_RELATION_WIRE_CAP = 768 };

typedef struct {
    MdJsonSpan span, anchor;
    MdLanguageMeaning meaning;
    char subject[MD_SCIENCE_EVIDENCE_TERM_CAP], value[MD_SCIENCE_EVIDENCE_TERM_CAP];
    char relation[MD_SCIENCE_RELATION_WIRE_CAP];
    size_t relation_bytes;
    unsigned copula;
    bool comparable, negative;
} MdScienceEvidenceCandidate;

/* Interpretation is versioned so archived inputs replay with their original
   grammar. All offsets address the supplied UTF-8 bytes. */
typedef enum {
    MD_CHOICE_PROPOSITIONS, MD_CHOICE_RELATIONS, MD_CHOICE_CONVERSATIONAL,
    MD_CHOICE_COMPOSED, MD_CHOICE_ROLE_SELECTORS
} MdChoiceGrammar;

typedef struct {
    MdJsonSpan stem, anchor;
    size_t count;
    MdChoiceGrammar grammar;
    bool negative_question, relation_selection;
    MdScienceEvidenceCandidate options[MD_SCIENCE_EVIDENCE_LIMIT];
} MdScienceEvidenceQuestion;

typedef struct { MdJsonSpan support, refutation; } MdScienceEvidenceMatch;

/* Canonicalize an explicitly declared alias without natural-language role inference. */
bool md_science_evidence_alias(const char *text, size_t bytes,
                               char out[MD_SCIENCE_EVIDENCE_TERM_CAP]);

bool md_science_evidence_prepare(const char *text, size_t bytes, MdChoiceGrammar grammar,
                                 MdScienceEvidenceQuestion *out);

/* An extracted fact is valid only during the callback. The UTF-8 byte span
   identifies the complete standalone declaration in the caller's document. */
typedef bool (*MdScienceRelationVisitor)(void *context, const char *atom, size_t bytes,
                                         MdJsonSpan witness);
bool md_science_evidence_visit_relations(const char *document, size_t bytes,
                                        MdChoiceGrammar grammar,
                                        MdScienceRelationVisitor visit, void *context);

/* Compare source declarations against the already compiled options. Empty
   spans indicate absent evidence. Both polarities may occur in one source.
   False indicates that the document cannot be scanned completely. */
bool md_science_evidence_match(const MdScienceEvidenceQuestion *question, const char *document,
                               size_t bytes, MdScienceEvidenceMatch out[MD_SCIENCE_EVIDENCE_LIMIT]);

#endif
