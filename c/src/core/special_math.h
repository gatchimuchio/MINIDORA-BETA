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

typedef enum {
    MD_ALGEBRA_EVALUATE, MD_ALGEBRA_SIMPLIFY, MD_ALGEBRA_DERIVATIVE,
    MD_ALGEBRA_INTEGRAL, MD_ALGEBRA_LINEAR, MD_ALGEBRA_QUADRATIC
} MdAlgebraOperation;

/* The operand is a list of exact bindings, a calculus variable or the right
   side of an equation. Simplification takes no operand. */
MdStatus md_math_algebra(MdAlgebraOperation operation, const char *expression, size_t bytes,
                         const char *operand, size_t operand_bytes, MdMathResult *result);
/* Report variants use initialized, empty writers over distinct buffers.
   The writers hold the result and certificate when result->adopted is true.
   Use result->reason for held results. The caller owns both buffers. */
MdStatus md_math_algebra_report(MdAlgebraOperation operation, const char *expression, size_t bytes,
                                const char *operand, size_t operand_bytes, MdMathResult *result,
                                MdWriter *value, MdWriter *evidence);

/* Compare exact expressions where both are defined. Symbolic divisors must
   reduce to single nonzero monomials. Supply the allowed canonical names,
   or pass NULL for unrestricted names. Only comparable inputs set same. */
bool md_math_equivalent_expressions(const char *left,size_t left_bytes,const char *right,
                                     size_t right_bytes,const char *const *symbols,
                                     size_t symbol_count,bool *same);

/* Exact rational comparison on the caller's domain. Each divisor must have
   a proved nonzero sign before cancellation. Positive names and factors
   are facts established by the caller. */
bool md_math_equivalent_rational_expressions(const char *left,size_t left_bytes,const char *right,
                                             size_t right_bytes,const char *const *symbols,
                                             size_t symbol_count,const char *const *positive,
                                             size_t positive_count,const char *const *positive_factors,
                                             size_t factor_count,bool *same);

/* Produce an exact numeric term from ASCII integer, decimal or fraction text. */
bool md_math_amount_from_text(const char *text, size_t length, char value[256]);

/* Write a reduced exact term from a numeric literal, including scientific
   notation. Use 1536 bytes for the full supported numeric range. */
bool md_math_canonicalize_text(const char *text, size_t bytes, char *output, size_t capacity);

/* Convert an exact numeric term using applicable, same-generation unit ratios.
   The result includes the typed quantity and the verified ratios used. */
MdStatus md_math_convert(MdKnowledge *pack, const MdJson *request, int amount,
                         const char *from_unit, const char *to_unit, MdMathResult *result);

/* Four operations take two numeric terms. A mean takes one to eight terms.
   The result is a scalar in the same exact-term contract. */
MdStatus md_math_calculate(const MdJson *request, int operands, MdMathOperation operation,
                           MdMathResult *result);
/* The binary operations also accept exact ASCII numeric literals. */
MdStatus md_math_calculate_text_pair(const char *left, size_t left_bytes, const char *right,
                                     size_t right_bytes, MdMathOperation operation, MdMathResult *result);

bool md_math_compare_literals(const char *left, size_t left_bytes, const char *right, size_t right_bytes, int *order);
bool md_math_compare_values(const MdJson *source, int left, int right, int *order);
bool md_math_compare_quantities(MdKnowledge *knowledge,const char *left,size_t left_bytes,
                                const char *left_unit,const char *right,size_t right_bytes,
                                const char *right_unit,int *order);

/* Compute 100*(new-old)/old with a strictly positive baseline. In whole
   mode evidence contains the nearest integer, with ties away from zero. */
MdStatus md_math_percent_change(const char *old_amount, size_t old_bytes,
                                 const char *new_amount, size_t new_bytes,
                                 bool whole, MdMathResult *result);

typedef bool (*MdMathReadValue)(void *context, size_t index, const char **text, size_t *bytes);

/* Supplied values have one common unit or are unitless. A text value is valid
   until the next call to read. A one-value sample has no sample variance. */
MdStatus md_math_statistics(size_t count, MdMathReadValue read, void *context, MdMathResult *result);
MdStatus md_math_statistics_json(const MdJson *request, int values, MdMathResult *result);

/* Wide exact descriptive statistics of strict JSON number literals. Append
   the object to a caller-owned writer. Held results leave its prefix intact.
   Use result->adopted/reason; the extended writer holds the result object. */
MdStatus md_math_json_number_statistics(size_t count, MdMathReadValue read, void *context,
                                        MdMathResult *result, MdWriter *value);

/* Pass -1 for outcomes to normalize weights alone, or -1 for event to
   compute expectation and variance. An event array selects exact membership. */
MdStatus md_math_distribution(const MdJson *request, int weights, int outcomes, int event,
                              MdMathResult *result);
/* Natural requests can opt in to exact constant expressions in string leaves. */
MdStatus md_math_distribution_inputs(const MdJson *request, int weights, int outcomes, int event,
                                     bool scalar_expressions, MdMathResult *result);
MdStatus md_math_distribution_report(const MdJson *request, int weights, int outcomes, int event,
                                     bool scalar_expressions, MdMathResult *result,
                                     MdWriter *value, MdWriter *evidence);

/* Coefficient rows are ordered by variable column. Constants form a flat
   vector with one exact right-hand side per equation. */
MdStatus md_math_linear_system(const MdJson *request, int coefficients, int constants,
                               MdMathResult *result);
MdStatus md_math_linear_system_inputs(const MdJson *request, int coefficients, int constants,
                                      bool scalar_expressions, MdMathResult *result);
MdStatus md_math_linear_system_report(const MdJson *request, int coefficients, int constants,
                                      bool scalar_expressions, MdMathResult *result,
                                      MdWriter *value, MdWriter *evidence);
/* Parse and solve bounded natural-language equation lists through the same exact solver. */
MdStatus md_math_linear_equations_report(const char *text, size_t bytes, size_t minimum_rows,
                                         MdMathResult *result,
                                        MdWriter *value, MdWriter *evidence);

/* The chart uses an exact mean and an independent finite display scale. Scale
   compares each exact value to the largest magnitude and truncates geometry
   toward zero at one thousandth of that magnitude. */
MdStatus md_math_mean_values(size_t count,MdMathReadValue read,void *context,MdMathResult *result);
MdStatus md_math_sum_values(size_t count,MdMathReadValue read,void *context,MdMathResult *result);
MdStatus md_math_signed_scale(size_t count,MdMathReadValue read,void *context,int *permille);

#endif
