#ifndef MD_SPECIAL_INT_H
#define MD_SPECIAL_INT_H

#include <stdbool.h>
#include <stdint.h>

#define MD_CODE_INTEGER_WORDS 8
#define MD_CODE_INTEGER_DECIMAL 80

/* Signed integer with a 256-bit magnitude and a single representation for zero. */
typedef struct {
    uint32_t words[MD_CODE_INTEGER_WORDS];
    bool negative;
} MdCodeInteger;

MdCodeInteger md_int_small(uint64_t value);
bool md_int_is_zero(const MdCodeInteger *value);
void md_int_negate(MdCodeInteger *value);
int md_int_compare(const MdCodeInteger *left, const MdCodeInteger *right);
bool md_int_fits_i64(const MdCodeInteger *value);
bool md_int_accumulate(MdCodeInteger *value, uint32_t base, uint32_t digit);
bool md_int_add(const MdCodeInteger *left, const MdCodeInteger *right, MdCodeInteger *out);
bool md_int_multiply(const MdCodeInteger *left, const MdCodeInteger *right, MdCodeInteger *out);
bool md_int_power(const MdCodeInteger *base, const MdCodeInteger *exponent, MdCodeInteger *out);
/* Quotient rounds down. The nonzero remainder has the sign of the divisor. */
bool md_int_floor_divmod(const MdCodeInteger *left, const MdCodeInteger *right,
                         MdCodeInteger *quotient, MdCodeInteger *remainder);
void md_int_decimal(const MdCodeInteger *value, char out[MD_CODE_INTEGER_DECIMAL]);

#endif
