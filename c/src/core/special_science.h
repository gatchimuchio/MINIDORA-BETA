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

/* Apply an explicitly selected scientific model to its typed observations. */
MdStatus md_science_model(MdKnowledge *pack, const MdJson *input, int object, MdMathResult *result);

/* Resolve a science question with consecutive A), B), ... choices. */
MdStatus md_science_choice(MdKnowledge *pack, const char *text, size_t length, bool extended,
                           MdMathResult *result);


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

typedef struct {
    MdJsonSpan stem, anchor;
    size_t count;
    bool negative_question, relation_selection;
    MdScienceEvidenceCandidate options[MD_SCIENCE_EVIDENCE_LIMIT];
} MdScienceEvidenceQuestion;

typedef struct { MdJsonSpan support, refutation; } MdScienceEvidenceMatch;

/* Compile one question and its consecutive options. Anchors identify exact
   subject ranges in the question or individual options. Compilation may
   succeed while individual options remain incomparable. */
bool md_science_evidence_prepare(const char *text, size_t bytes, MdScienceEvidenceQuestion *out);
bool md_science_evidence_prepare_relations(const char *text,size_t bytes,bool conversational,
                                           MdScienceEvidenceQuestion *out);

/* An extracted fact is valid only during the callback. The UTF-8 byte span
   identifies the complete standalone declaration in the caller's document. */
typedef bool (*MdScienceRelationVisitor)(void *context, const char *atom, size_t bytes,
                                         MdJsonSpan witness);
bool md_science_evidence_visit_relations(const char *document, size_t bytes,
                                        MdScienceRelationVisitor visit, void *context);

/* Compare source declarations against the already compiled options. Empty
   spans indicate absent evidence. Both polarities may occur in one source.
   False indicates that the document cannot be scanned completely. */
bool md_science_evidence_match(const MdScienceEvidenceQuestion *question, const char *document,
                               size_t bytes, MdScienceEvidenceMatch out[MD_SCIENCE_EVIDENCE_LIMIT]);

#endif
