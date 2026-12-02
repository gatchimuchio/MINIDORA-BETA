#ifndef MD_SPECIAL_SCIENCE_H
#define MD_SPECIAL_SCIENCE_H

#include "special_math.h"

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

#endif
