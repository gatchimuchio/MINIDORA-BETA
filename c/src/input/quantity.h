#ifndef MD_INPUT_QUANTITY_H
#define MD_INPUT_QUANTITY_H

#include <inttypes.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

static int surface_quantity_digit(uint32_t cp, bool *kanji)
{
    *kanji = false;
    if (cp >= '0' && cp <= '9') return (int)(cp - '0');
    if (cp >= 0xff10u && cp <= 0xff19u) return (int)(cp - 0xff10u);
    *kanji = true;
    switch (cp) {
    case U'〇':
    case U'零': return 0;
    case U'一': return 1;
    case U'二': return 2;
    case U'三': return 3;
    case U'四': return 4;
    case U'五': return 5;
    case U'六': return 6;
    case U'七': return 7;
    case U'八': return 8;
    case U'九': return 9;
    default: return -1;
    }
}

static uint64_t surface_quantity_scale(uint32_t cp)
{
    switch (cp) {
    case U'十': return 10;
    case U'百': return 100;
    case U'千': return 1000;
    case U'万': return 10000;
    case U'億': return 100000000;
    case U'兆': return UINT64_C(1000000000000);
    case U'京': return UINT64_C(10000000000000000);
    default: return 0;
    }
}

static bool surface_quantity_rune(uint32_t cp)
{
    bool kanji;
    return surface_quantity_digit(cp, &kanji) >= 0 || surface_quantity_scale(cp) != 0;
}

/* The numeric alphabet has only single-byte and three-byte UTF-8 symbols. */
static size_t surface_quantity_decode(const char *begin, size_t bytes, uint32_t *cp)
{
    const unsigned char *s = (const unsigned char *)begin;
    if (!bytes) return 0;
    if (s[0] < 0x80u) {
        *cp = s[0];
        return 1;
    }
    if (bytes < 3 || s[0] < 0xe0u || s[0] > 0xefu ||
        (s[1] & 0xc0u) != 0x80u || (s[2] & 0xc0u) != 0x80u ||
        (s[0] == 0xe0u && s[1] < 0xa0u) || (s[0] == 0xedu && s[1] >= 0xa0u)) return 0;
    *cp = ((uint32_t)(s[0] & 0x0fu) << 12) | ((uint32_t)(s[1] & 0x3fu) << 6) |
          (uint32_t)(s[2] & 0x3fu);
    return 3;
}

/* Coefficients within a positional group are either a four-place digit run
 * or descending small scales followed by a single units digit. */
static bool surface_quantity_group(uint64_t group, uint64_t digits, size_t digit_count,
                                   uint64_t previous_small)
{
    return digit_count <= (previous_small == 10000 ? 4u : 1u) &&
           digits < 10000 && group + digits < 10000;
}

static bool surface_integer(const char *begin, size_t bytes, bool negative, char out[22])
{
    if (!begin || !bytes || !out) return false;
    const uint64_t limit = (uint64_t)INT64_MAX + (negative ? UINT64_C(1) : UINT64_C(0));
    uint64_t total = 0, group = 0, digits = 0;
    uint64_t previous_small = 10000, previous_large = UINT64_MAX;
    size_t digit_count = 0;
    bool digit_script = false;

    for (size_t at = 0; at < bytes;) {
        uint32_t cp;
        size_t width = surface_quantity_decode(begin + at, bytes - at, &cp);
        if (!width) return false;
        at += width;
        bool kanji;
        int digit = surface_quantity_digit(cp, &kanji);
        if (digit >= 0) {
            if ((digit_count && digit_script != kanji) ||
                digits > (limit - (uint64_t)digit) / 10u) return false;
            digits = digits * 10u + (uint64_t)digit;
            digit_script = kanji;
            ++digit_count;
            continue;
        }

        uint64_t scale = surface_quantity_scale(cp);
        if (!scale) return false;
        if (scale < 10000) {
            if (scale >= previous_small || digit_count > 1 || (digit_count && !digits)) return false;
            group += (digit_count ? digits : 1u) * scale;
            previous_small = scale;
        } else {
            if (scale >= previous_large || !surface_quantity_group(group, digits, digit_count, previous_small))
                return false;
            uint64_t coefficient = group + digits;
            if (!coefficient || coefficient > (limit - total) / scale) return false;
            total += coefficient * scale;
            previous_large = scale;
            previous_small = 10000;
            group = 0;
        }
        digits = 0;
        digit_count = 0;
    }

    if ((previous_large != UINT64_MAX || previous_small != 10000) &&
        !surface_quantity_group(group, digits, digit_count, previous_small)) return false;
    if (group + digits > limit - total) return false;
    total += group + digits;
    int len = snprintf(out, 22, negative && total ? "-%" PRIu64 : "%" PRIu64, total);
    return len > 0 && len < 22;
}

#endif
