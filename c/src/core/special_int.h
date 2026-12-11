#ifndef MD_SPECIAL_INT_H
#define MD_SPECIAL_INT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MD_CODE_INTEGER_WORDS 17
#define MD_CODE_INTEGER_ARENA_WORDS 512
#define MD_CODE_INTEGER_MAX_WORDS (MD_CODE_INTEGER_WORDS+MD_CODE_INTEGER_ARENA_WORDS)
#define MD_CODE_INTEGER_WORK_LIMIT 67108864u

/* Small magnitudes stay inline; extended words remain in the owning evaluation arena. */
typedef struct {
    uint32_t words[MD_CODE_INTEGER_WORDS];
    uint32_t *extra;
    uint16_t extra_words;
    bool negative;
} MdCodeInteger;

/* Shared bounded storage keeps copied values stable without per-value allocation. */
typedef struct {
    uint32_t words[MD_CODE_INTEGER_ARENA_WORDS];
    size_t used, work;
    bool limited;
} MdCodeIntegerArena;

MdCodeInteger md_int_small(uint64_t value);
bool md_int_is_zero(const MdCodeInteger *value);
void md_int_negate(MdCodeInteger *value);
int md_int_compare(const MdCodeInteger *left, const MdCodeInteger *right);
bool md_int_fits_i64(const MdCodeInteger *value);
bool md_int_accumulate(MdCodeIntegerArena *arena, MdCodeInteger *value,
                       uint32_t base, uint32_t digit);
bool md_int_add(MdCodeIntegerArena *arena, const MdCodeInteger *left,
                const MdCodeInteger *right, MdCodeInteger *out);
bool md_int_multiply(MdCodeIntegerArena *arena, const MdCodeInteger *left,
                     const MdCodeInteger *right, MdCodeInteger *out);
bool md_int_power(MdCodeIntegerArena *arena, const MdCodeInteger *base,
                  const MdCodeInteger *exponent, MdCodeInteger *out);
/* Quotient rounds down. The nonzero remainder has the sign of the divisor. */
bool md_int_floor_divmod(MdCodeIntegerArena *arena, const MdCodeInteger *left,
                         const MdCodeInteger *right, MdCodeInteger *quotient,
                         MdCodeInteger *remainder);
char *md_int_decimal(const MdCodeInteger *value);

#endif
