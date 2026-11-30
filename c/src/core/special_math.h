#ifndef MD_SPECIAL_MATH_H
#define MD_SPECIAL_MATH_H

#include "knowledge.h"
#include "../internal.h"

typedef struct {
    char value[1536];
    char evidence[6144];
    const char *reason;
    bool adopted;
} MdMathResult;

typedef enum {
    MD_MATH_ADD, MD_MATH_SUBTRACT, MD_MATH_MULTIPLY, MD_MATH_DIVIDE, MD_MATH_MEAN
} MdMathOperation;

/* Produce an exact numeric term from ASCII integer, decimal or fraction text. */
bool md_math_amount_from_text(const char *text, size_t length, char value[256]);

/* Convert an exact numeric term using applicable, same-generation unit ratios.
   The result includes the typed quantity and the verified ratios used. */
MdStatus md_math_convert(MdKnowledge *pack, const MdJson *request, int amount,
                         const char *from_unit, const char *to_unit, MdMathResult *result);

/* Four operations take two numeric terms. A mean takes one to eight terms.
   The result is a scalar in the same exact-term contract. */
MdStatus md_math_calculate(const MdJson *request, int operands, MdMathOperation operation,
                           MdMathResult *result);

#endif
