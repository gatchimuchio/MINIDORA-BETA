#include "special_math.h"
#include "special_code.h"
#include "grounding.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    TERM_WORDS = 64, NUMBER_WORDS = 2*TERM_WORDS+1, NUMBER_DIGITS = 617, UNIT_STEPS = 8,
    JSON_TERM_WORDS = 128, JSON_NUMBER_DIGITS = 1234,
    /* A checked variance accumulator can add a squared 4096-bit rational
       before bounding the new reduced sum. Reserve both cross-products. */
    JSON_NUMBER_WORDS = 3*JSON_TERM_WORDS+1,
    JSON_SCALAR_BYTES = 1024, JSON_EXPONENT_LIMIT = 1024, JSON_EXPONENT_DIGITS = 4
};

typedef struct {
    uint32_t words[JSON_NUMBER_WORDS];
    size_t used;
} Natural;

typedef struct {
    Natural numerator, denominator;
    bool negative;
} Rational;

typedef enum {
    NUMBER_OK, NUMBER_INVALID, NUMBER_LIMIT, NUMBER_INPUT_LIMIT, NUMBER_EXPONENT_LIMIT
} NumberStatus;

typedef struct {
    char units[UNIT_STEPS+1][MD_ID_LIMIT+1];
    Rational factors[UNIT_STEPS];
    size_t evidence_ends[UNIT_STEPS+1];
    size_t count;
} UnitPath;

static void trim(Natural *value)
{
    while (value->used && !value->words[value->used-1u]) --value->used;
}

static bool accumulate_within(Natural *value, uint32_t base, uint32_t addend, size_t words)
{
    uint64_t carry = addend;
    for (size_t i = 0; i < value->used; ++i) {
        carry += (uint64_t)value->words[i] * base;
        value->words[i] = (uint32_t)carry;
        carry >>= 32;
    }
    if (carry) {
        if (value->used == words) return false;
        value->words[value->used++] = (uint32_t)carry;
    }
    return true;
}

static bool accumulate(Natural *value, uint32_t base, uint32_t addend)
{
    return accumulate_within(value,base,addend,NUMBER_WORDS);
}

static int compare(const Natural *a, const Natural *b)
{
    if (a->used != b->used) return a->used > b->used ? 1 : -1;
    for (size_t i = a->used; i; --i) {
        uint32_t x = a->words[i-1u], y = b->words[i-1u];
        if (x != y) return x > y ? 1 : -1;
    }
    return 0;
}

static void subtract(Natural *a, const Natural *b)
{
    uint64_t borrow = 0;
    for (size_t i = 0; i < a->used; ++i) {
        uint64_t x = a->words[i], y = (i < b->used ? b->words[i] : 0u) + borrow;
        a->words[i] = (uint32_t)(x-y);
        borrow = x < y;
    }
    trim(a);
}

static bool add_within(Natural *a, const Natural *b, size_t words)
{
    size_t count = a->used > b->used ? a->used : b->used;
    uint64_t carry = 0;
    for (size_t i = 0; i < count; ++i) {
        carry += (uint64_t)(i < a->used ? a->words[i] : 0u) + (i < b->used ? b->words[i] : 0u);
        a->words[i] = (uint32_t)carry;
        carry >>= 32;
    }
    a->used = count;
    if (!carry) return true;
    if (count == words) return false;
    a->words[a->used++] = (uint32_t)carry;
    return true;
}

static bool add(Natural *a, const Natural *b)
{
    return add_within(a,b,NUMBER_WORDS);
}

static void halve(Natural *value)
{
    uint32_t carry = 0;
    for (size_t i = value->used; i; --i) {
        uint32_t digit = value->words[i-1u];
        value->words[i-1u] = (digit >> 1) | carry;
        carry = (digit & 1u) << 31;
    }
    trim(value);
}

static bool one(const Natural *value)
{
    return value->used == 1u && value->words[0] == 1u;
}

static bool common_factor(Natural a, Natural b, Natural *out)
{
    size_t shared_twos = 0;
    while (!((a.words[0] | b.words[0]) & 1u)) {
        halve(&a);
        halve(&b);
        ++shared_twos;
    }
    while (!(a.words[0] & 1u)) halve(&a);
    while (b.used) {
        while (!(b.words[0] & 1u)) halve(&b);
        if (compare(&a,&b) > 0) {
            Natural previous = a;
            a = b;
            b = previous;
        }
        subtract(&b,&a);
    }
    for (size_t i = 0; i < shared_twos; ++i)
        if (!accumulate_within(&a,2,0,JSON_NUMBER_WORDS)) return false;
    *out = a;
    return true;
}

static bool quotient_remainder(const Natural *value,const Natural *divisor,
                               Natural *quotient,Natural *remainder)
{
    if (!divisor->used) return false;
    *remainder=(Natural){0};
    *quotient=(Natural){.used=value->used};
    for (size_t i=32u*value->used;i;--i) {
        size_t bit=i-1u, word=bit/32u, offset=bit%32u;
        if (!accumulate_within(remainder,2,(value->words[word]>>offset)&1u,JSON_NUMBER_WORDS))
            return false;
        if (compare(remainder,divisor)>=0) {
            subtract(remainder,divisor);
            quotient->words[word]|=UINT32_C(1)<<offset;
        }
    }
    trim(quotient);
    return true;
}

static bool divide_exact(Natural *value,const Natural *divisor)
{
    Natural remainder, quotient;
    if (!quotient_remainder(value,divisor,&quotient,&remainder) || remainder.used) return false;
    *value=quotient;
    return true;
}

static bool cancel(Natural *numerator, Natural *denominator)
{
    if (one(numerator) || one(denominator)) return true;
    Natural divider;
    if (!common_factor(*numerator,*denominator,&divider)) return false;
    return one(&divider) ||
           (divide_exact(numerator,&divider) && divide_exact(denominator,&divider));
}

static bool reduce(Rational *value)
{
    if (value->numerator.used) return cancel(&value->numerator,&value->denominator);
    value->denominator = (Natural){{1},1};
    value->negative = false;
    return true;
}

static bool bounded_term_within(const Rational *value, size_t words)
{
    return value->numerator.used <= words && value->denominator.used <= words;
}

static bool bounded_term(const Rational *value)
{
    return bounded_term_within(value,TERM_WORDS);
}

static bool multiply_within(Natural *value, const Natural *factor, size_t limit)
{
    Natural product = {0};
    if (!value->used || !factor->used) {
        *value = product;
        return true;
    }
    size_t words = value->used+factor->used;
    if (words > limit+1u) return false;
    for (size_t i = 0; i < value->used; ++i) {
        uint64_t carry = 0;
        for (size_t j = 0; j < factor->used; ++j) {
            carry += (uint64_t)value->words[i]*factor->words[j]+product.words[i+j];
            product.words[i+j] = (uint32_t)carry;
            carry >>= 32;
        }
        if (carry) {
            if (i+factor->used == limit) return false;
            product.words[i+factor->used] = (uint32_t)carry;
        }
    }
    product.used = words < limit ? words : limit;
    trim(&product);
    *value = product;
    return true;
}

static bool multiply(Natural *value, const Natural *factor)
{
    return multiply_within(value,factor,NUMBER_WORDS);
}

static bool decimal_text(Natural value, char *out, size_t capacity)
{
    size_t count = 0;
    do {
        if (count+1u>=capacity) return false;
        uint64_t remainder = 0;
        for (size_t i = value.used; i; --i) {
            remainder = (remainder << 32) | value.words[i-1u];
            value.words[i-1u] = (uint32_t)(remainder/10u);
            remainder %= 10u;
        }
        out[count++] = (char)('0'+remainder);
        trim(&value);
    } while (value.used);
    for (size_t i = 0; i < count/2u; ++i) {
        char digit=out[i];
        out[i]=out[count-i-1u];
        out[count-i-1u]=digit;
    }
    out[count] = '\0';
    return true;
}

static bool digits(const char *text, size_t length)
{
    if (!length) return false;
    for (size_t i = 0; i < length; ++i)
        if (text[i] < '0' || text[i] > '9') return false;
    return true;
}

static NumberStatus read_digits(Natural *value, const char *text, size_t length)
{
    if (!digits(text,length)) return NUMBER_INVALID;
    for (size_t i = 0; i < length; ++i)
        if (!accumulate(value,10,(uint32_t)(text[i]-'0'))) return NUMBER_LIMIT;
    return NUMBER_OK;
}

static const char *text_field(const MdJson *j, int at, const char *key)
{
    int n = md_json_get(j,at,key);
    if (n < 0 || j->nodes[n].kind != MD_JSON_STRING || !j->nodes[n].text_len ||
        memchr(j->nodes[n].text,'\0',j->nodes[n].text_len)) return NULL;
    return j->nodes[n].text;
}

static bool fields(const MdJson *j, int at, size_t count)
{
    if (at < 0 || (size_t)at >= j->count || j->nodes[at].kind != MD_JSON_OBJECT) return false;
    for (int child = j->nodes[at].child; child >= 0; child = j->nodes[child].next)
        if (!count--) return false;
    return count == 0;
}

static NumberStatus read_number(const MdJson *j, int at, Rational *value)
{
    const char *kind = text_field(j,at,"種別");
    if (!kind) return NUMBER_INVALID;
    bool fractional = !strcmp(kind,"有理数"), decimal = !strcmp(kind,"有限十進");
    if ((!fractional && !decimal && strcmp(kind,"整数")) || !fields(j,at,fractional ? 3u : 2u))
        return NUMBER_INVALID;
    const char *text = text_field(j,at,fractional ? "分子" : "値");
    if (!text) return NUMBER_INVALID;
    *value=(Rational){0};
    value->negative = *text == '-';
    if (value->negative) ++text;
    const char *point = decimal ? strchr(text,'.') : NULL;
    if (decimal && !point) return NUMBER_INVALID;
    size_t whole = point ? (size_t)(point-text) : strlen(text);
    NumberStatus status = read_digits(&value->numerator,text,whole);
    if (status != NUMBER_OK) return status;
    value->denominator = (Natural){{1},1};
    if (fractional) {
        const char *denominator = text_field(j,at,"分母");
        if (!denominator) return NUMBER_INVALID;
        value->denominator = (Natural){0};
        status = read_digits(&value->denominator,denominator,strlen(denominator));
        if (status != NUMBER_OK) return status;
        if (!value->denominator.used) return NUMBER_INVALID;
    } else if (point) {
        const char *fraction = point+1;
        size_t scale = strlen(fraction);
        if (!digits(fraction,scale)) return NUMBER_INVALID;
        while (scale && fraction[scale-1u] == '0') --scale;
        for (size_t i = 0; i < scale; ++i)
            if (!accumulate(&value->numerator,10,(uint32_t)(fraction[i]-'0')) ||
                !accumulate(&value->denominator,10,0)) return NUMBER_LIMIT;
    }
    return bounded_term(value) ? NUMBER_OK : NUMBER_LIMIT;
}

static bool space(char c)
{
    return c == ' ' || c == '\t';
}

static bool literal_text(const char *start, const char *end, bool signed_value, bool decimal,
                         char normalized[256], bool *has_point)
{
    while (start < end && space(*start)) ++start;
    while (end > start && space(end[-1])) --end;
    bool negative = false;
    if (signed_value && start < end && (*start == '+' || *start == '-')) negative = *start++ == '-';
    size_t length = (size_t)(end-start);
    if (!length || length >= 254u) return false;
    const char *point = decimal ? memchr(start,'.',length) : NULL;
    const char *whole_end = point ? point : end;
    if ((whole_end != start && !digits(start,(size_t)(whole_end-start))) ||
        (point && !digits(point+1,(size_t)(end-point-1)))) return false;
    while (whole_end-start > 1 && *start == '0') ++start;
    char *out = normalized;
    if (negative && (point || whole_end-start != 1 || *start != '0')) *out++ = '-';
    if (point == start) *out++ = '0';
    size_t remaining = (size_t)(end-start);
    memcpy(out,start,remaining);
    out[remaining] = '\0';
    *has_point = point != NULL;
    return true;
}

bool md_math_amount_from_text(const char *text, size_t length, char value[256])
{
    if (!text || !length || length >= 256u || !value) return false;
    const char *end = text+length, *slash = memchr(text,'/',length);
    char number[256], denominator[256];
    bool decimal, ignored;
    if (!literal_text(text,slash ? slash : end,true,!slash,number,&decimal)) return false;
    if (slash &&
        (!literal_text(slash+1,end,false,false,denominator,&ignored) || !strcmp(denominator,"0"))) return false;
    int n = slash ? snprintf(value,256,"{\"種別\":\"有理数\",\"分子\":\"%s\",\"分母\":\"%s\"}",number,denominator) :
                    snprintf(value,256,"{\"種別\":\"%s\",\"値\":\"%s\"}",decimal ? "有限十進" : "整数",number);
    return n > 0 && n < 256;
}

static bool unit_id(const char *unit)
{
    return unit && !strncmp(unit,"unit.",5) && unit[5] && md_identifier(unit,strlen(unit));
}

static size_t path_index(const UnitPath *path, const char *unit)
{
    for (size_t i = 0; i <= path->count; ++i)
        if (!strcmp(path->units[i],unit)) return i;
    return SIZE_MAX;
}

static void write_ratio(MdWriter *w, const MdGrounding *grounding)
{
    if (w->len > 1) md_write(w,",");
    md_write(w,"{\"概念ID\":");
    md_quote_n(w,grounding->concept,strlen(grounding->concept));
    md_write(w,",\"関係ID\":\"ratio\",\"知識世代\":");
    md_quote_n(w,grounding->generation,strlen(grounding->generation));
    md_write(w,",\"値\":");
    md_write(w,grounding->value);
    md_write(w,",\"候補\":");
    md_write(w,grounding->sources);
    md_write(w,"}");
}

static const char *follow_ratios(MdKnowledge *pack, const char *start, const char *stop, UnitPath *path,
                                 const UnitPath *prior, size_t *shared, MdWriter *evidence)
{
    memcpy(path->units[0],start,strlen(start)+1);
    path->evidence_ends[0] = evidence->len;
    for (;;) {
        const char *unit = path->units[path->count];
        if (prior) {
            *shared = path_index(prior,unit);
            if (*shared != SIZE_MAX) return NULL;
        }
        if (stop && path->count && !strcmp(unit,stop)) return NULL;
        char wire[160];
        int n = snprintf(wire,sizeof wire,"{\"演算\":\"知識参照\",\"概念ID\":\"%s\",\"関係ID\":\"ratio\"}",unit);
        MdJson query;
        MdGrounding grounding = {0};
        if (n <= 0 || (size_t)n >= sizeof wire || !md_json_parse(&query,wire,(size_t)n) ||
            md_ground_knowledge(pack,&query,0,&grounding) != MD_OK) return "CONVERSION_KNOWLEDGE_INVALID";
        if (!grounding.adopted)
            return !strcmp(grounding.reason,"KNOWLEDGE_UNKNOWN") ? NULL : grounding.reason;
        if (grounding.conditions_unresolved) return "KNOWLEDGE_CONDITIONS_UNRESOLVED";
        if (path->count == UNIT_STEPS) return "CONVERSION_RESOURCE_LIMIT";
        MdJson ratio;
        if (!md_json_parse(&ratio,grounding.value,strlen(grounding.value)) || !fields(&ratio,0,3u))
            return "CONVERSION_RATIO_INVALID";
        const char *kind = text_field(&ratio,0,"種別"), *target = text_field(&ratio,0,"単位ID");
        Rational *factor = &path->factors[path->count];
        NumberStatus status = read_number(&ratio,md_json_get(&ratio,0,"値"),factor);
        if (status == NUMBER_LIMIT) return "CONVERSION_RESOURCE_LIMIT";
        if (!kind || strcmp(kind,"数量") || !unit_id(target) || status != NUMBER_OK ||
            factor->negative || !factor->numerator.used) return "CONVERSION_RATIO_INVALID";
        if (path_index(path,target) != SIZE_MAX) return "CONVERSION_RATIO_CYCLE";
        size_t before = evidence->len;
        write_ratio(evidence,&grounding);
        if (!evidence->ok) {
            evidence->len = before;
            evidence->buf[before] = '\0';
            evidence->ok = true;
            return "CONVERSION_RESOURCE_LIMIT";
        }
        ++path->count;
        path->evidence_ends[path->count] = evidence->len;
        memcpy(path->units[path->count],target,strlen(target)+1);
    }
}

static bool apply_ratios(Rational *value, const UnitPath *from, const UnitPath *to)
{
    if (!value->numerator.used) {
        value->denominator = (Natural){{1},1};
        value->negative = false;
        return true;
    }
    Natural numerator[2*UNIT_STEPS+1], denominator[2*UNIT_STEPS+1];
    numerator[0] = value->numerator;
    denominator[0] = value->denominator;
    size_t count = 1;
    for (size_t i = 0; i < from->count; ++i, ++count) {
        numerator[count] = from->factors[i].numerator;
        denominator[count] = from->factors[i].denominator;
    }
    for (size_t i = 0; i < to->count; ++i, ++count) {
        numerator[count] = to->factors[i].denominator;
        denominator[count] = to->factors[i].numerator;
    }
    for (size_t a = 0; a < count; ++a)
        for (size_t b = 0; b < count; ++b) {
            if (!cancel(&numerator[a],&denominator[b])) return false;
        }
    value->numerator = value->denominator = (Natural){{1},1};
    for (size_t i = 0; i < count; ++i)
        if (!multiply(&value->numerator,&numerator[i]) || !multiply(&value->denominator,&denominator[i]))
            return false;
    return true;
}

static bool rational_digits(const Rational *value, char numerator[JSON_NUMBER_DIGITS+2],
                            char denominator[JSON_NUMBER_DIGITS+1])
{
    size_t sign=value->negative ? 1u : 0u;
    if (sign) numerator[0] = '-';
    return decimal_text(value->numerator,numerator+sign,JSON_NUMBER_DIGITS+2u-sign) &&
           decimal_text(value->denominator,denominator,JSON_NUMBER_DIGITS+1u);
}

static bool number_json_within(const Rational *value, char *out, size_t capacity, size_t words)
{
    if (!bounded_term_within(value,words)) return false;
    char numerator[JSON_NUMBER_DIGITS+2], denominator[JSON_NUMBER_DIGITS+1];
    if (!rational_digits(value,numerator,denominator)) return false;
    int n = one(&value->denominator) ?
        snprintf(out,capacity,"{\"種別\":\"整数\",\"値\":\"%s\"}",numerator) :
        snprintf(out,capacity,"{\"種別\":\"有理数\",\"分子\":\"%s\",\"分母\":\"%s\"}",numerator,denominator);
    return n > 0 && (size_t)n < capacity;
}

static bool number_json(const Rational *value, char *out, size_t capacity)
{
    return number_json_within(value,out,capacity,TERM_WORDS);
}

static bool quantity_json(const Rational *value, const char *unit, char *out, size_t capacity)
{
    char number[1536];
    if (!number_json(value,number,sizeof number)) return false;
    int n = snprintf(out,capacity,"{\"種別\":\"数量\",\"値\":%s,\"単位ID\":\"%s\"}",number,unit);
    return n > 0 && (size_t)n < capacity;
}

static const char *conversion_ratios(MdKnowledge *pack, const char *from_unit, const char *to_unit,
                                      UnitPath *from, UnitPath *to, MdWriter *evidence)
{
    char right_data[6144];
    MdWriter right = {right_data,0,sizeof right_data,true};
    md_write(&right,"[");
    size_t shared = SIZE_MAX;
    const char *first_error = follow_ratios(pack,from_unit,to_unit,from,NULL,NULL,evidence);
    const char *second_error = follow_ratios(pack,to_unit,NULL,to,from,&shared,&right);
    if (shared == SIZE_MAX) {
        return first_error ? first_error : second_error ? second_error :
               from->count || to->count ? "CONVERSION_DIMENSIONS_DIFFER" : "CONVERSION_UNITS_UNSUPPORTED";
    }
    size_t needed = shared;
    if (!shared && !to->count) {
        if (first_error) return first_error;
        if (from->count) needed = 1;
        else if (!strcmp(md_knowledge_unit_symbol(from_unit),from_unit)) return "CONVERSION_UNITS_UNSUPPORTED";
    }

    /* Only edges as far as the proved intersection contribute to the ratio. */
    from->count = shared;
    evidence->len = from->evidence_ends[needed];
    evidence->buf[evidence->len] = '\0';
    if (right.len > 1) {
        if (evidence->len > 1) md_write(evidence,",");
        md_write(evidence,right_data+1);
    }
    return evidence->ok ? NULL : "CONVERSION_RESOURCE_LIMIT";
}

MdStatus md_math_convert(MdKnowledge *pack, const MdJson *request, int amount,
                         const char *from_unit, const char *to_unit, MdMathResult *result)
{
    if (!result || !request || !unit_id(from_unit) || !unit_id(to_unit)) return MD_REJECTED;
    *result = (MdMathResult){0};
    Rational value = {0};
    NumberStatus number = read_number(request,amount,&value);
    if (number == NUMBER_INVALID) return MD_REJECTED;

    MdWriter evidence = {result->evidence,0,sizeof result->evidence,true};
    md_write(&evidence,"[");
    UnitPath from = {0}, to = {0};
    const char *reason = number == NUMBER_LIMIT ? "CONVERSION_RESOURCE_LIMIT" :
                         !pack ? "KNOWLEDGE_NOT_CONFIGURED" :
                         conversion_ratios(pack,from_unit,to_unit,&from,&to,&evidence);
    md_write(&evidence,"]");
    if (!evidence.ok) {
        memcpy(result->evidence,"[]",3);
        reason = "CONVERSION_RESOURCE_LIMIT";
    }
    if (!reason && (!apply_ratios(&value,&from,&to) ||
        !quantity_json(&value,to_unit,result->value,sizeof result->value))) {
        reason = "CONVERSION_RESOURCE_LIMIT";
    }
    result->adopted = !reason;
    result->reason = reason ? reason : "EXACT_UNIT_CONVERSION";
    return MD_OK;
}

static bool sum_within(Rational *value, const Rational *term, bool subtract_term, size_t words)
{
    Natural left = value->numerator, right = term->numerator;
    Natural left_factor = term->denominator, right_factor = value->denominator;
    if (!cancel(&left_factor,&right_factor) ||
        !multiply_within(&left,&left_factor,words) ||
        !multiply_within(&right,&right_factor,words)) return false;
    bool right_negative = term->negative != subtract_term;
    if (value->negative == right_negative) {
        if (!add_within(&left,&right,words)) return false;
    } else if (compare(&left,&right) >= 0) subtract(&left,&right);
    else {
        subtract(&right,&left);
        left = right;
        value->negative = right_negative;
    }
    value->numerator = left;
    return multiply_within(&value->denominator,&left_factor,words) && reduce(value);
}

static bool sum(Rational *value, const Rational *term, bool subtract_term)
{
    return sum_within(value,term,subtract_term,NUMBER_WORDS);
}

static bool scale_within(Rational *value, const Rational *term, bool divide_term, size_t words)
{
    Natural numerator = divide_term ? term->denominator : term->numerator;
    Natural denominator = divide_term ? term->numerator : term->denominator;
    if (!value->numerator.used || !numerator.used) {
        *value = (Rational){.denominator={{1},1}};
        return true;
    }
    value->negative = value->negative != term->negative;
    return cancel(&value->numerator,&denominator) && cancel(&numerator,&value->denominator) &&
           multiply_within(&value->numerator,&numerator,words) &&
           multiply_within(&value->denominator,&denominator,words);
}

static bool scale(Rational *value, const Rational *term, bool divide_term)
{
    return scale_within(value,term,divide_term,NUMBER_WORDS);
}

static bool calculate_pair(Rational *left, const Rational *right, MdMathOperation operation)
{
    switch (operation) {
    case MD_MATH_ADD: return sum(left,right,false);
    case MD_MATH_SUBTRACT: return sum(left,right,true);
    case MD_MATH_MULTIPLY: return scale(left,right,false);
    case MD_MATH_DIVIDE: return scale(left,right,true);
    default: return false;
    }
}

static Rational small_number(uint32_t number)
{
    return (Rational){.numerator={{number},number ? 1u : 0u},.denominator={{1},1}};
}

/* Both operands are bounded exact terms, so each cross product fits. */
static int compare_rational(const Rational *a, const Rational *b, size_t words)
{
    if (a->negative != b->negative) return a->negative ? -1 : 1;
    if (compare(&a->denominator,&b->denominator) == 0) {
        int order = compare(&a->numerator,&b->numerator);
        return a->negative ? -order : order;
    }
    Natural left = a->numerator, right = b->numerator;
    (void)multiply_within(&left,&b->denominator,words);
    (void)multiply_within(&right,&a->denominator,words);
    int order = compare(&left,&right);
    return a->negative ? -order : order;
}

static int rational_order(const void *first, const void *second)
{
    return compare_rational(first,second,NUMBER_WORDS);
}

static int json_rational_order(const void *first, const void *second)
{
    const Rational *const *left=first, *const *right=second;
    return compare_rational(*left,*right,JSON_NUMBER_WORDS);
}

static void write_number(MdWriter *writer, const Rational *value)
{
    char json[1536];
    if (!writer->ok) return;
    if (!number_json(value,json,sizeof json)) writer->ok = false;
    else md_write(writer,json);
}

static void write_number_field(MdWriter *writer, const char *key, const Rational *value)
{
    md_quote_n(writer,key,strlen(key));
    md_write(writer,":");
    write_number(writer,value);
}

static MdStatus math_stop(MdMathResult *result, const char *reason)
{
    result->adopted = false;
    result->reason = reason;
    result->value[0] = '\0';
    memcpy(result->evidence,"[]",3);
    return MD_OK;
}

static bool start_math_report(MdMathResult *result, MdWriter *value, MdWriter *evidence)
{
    if (!result || !value || !evidence || !value->ok || !evidence->ok ||
        !value->buf || !evidence->buf || value->buf == evidence->buf ||
        !value->cap || !evidence->cap || value->len || evidence->len) return false;
    *result = (MdMathResult){0};
    value->buf[0] = evidence->buf[0] = '\0';
    return true;
}

static bool array_node(const MdJson *json, int node)
{
    return json && node >= 0 && (size_t)node < json->count && json->nodes[node].kind == MD_JSON_ARRAY;
}

static size_t array_count(const MdJson *json, int node)
{
    size_t count = 0;
    for (int child = json->nodes[node].child; child >= 0; child = json->nodes[child].next) ++count;
    return count;
}

/* Parse an exact decimal literal, including scientific notation, with bounded
   significand and exponent. No floating-point conversion is used. */
static NumberStatus read_decimal_within(const char *start, const char *end, Rational *value, bool json)
{
    while (start < end && space(*start)) ++start;
    while (end > start && space(end[-1])) --end;
    if (start == end) return NUMBER_INVALID;
    *value = small_number(0);
    if (*start == '+' || *start == '-') value->negative = *start++ == '-';
    const char *mantissa = start, *point = NULL;
    size_t count = 0, fractional = 0;
    while (start < end) {
        if (*start == '.' && !point) point = start++;
        else if (*start >= '0' && *start <= '9') {
            ++count;
            if (point) ++fractional;
            ++start;
        } else break;
    }
    if (!count) return NUMBER_INVALID;
    const char *mantissa_end = start;
    int exponent = 0;
    if (start < end && (*start == 'e' || *start == 'E')) {
        ++start;
        bool negative_exponent = start < end && *start == '-';
        if (start < end && (*start == '+' || *start == '-')) ++start;
        if (!digits(start,(size_t)(end-start))) return NUMBER_INVALID;
        if (json && (size_t)(end-start) > JSON_EXPONENT_DIGITS) return NUMBER_EXPONENT_LIMIT;
        while (start < end) {
            exponent = exponent*10+(*start++-'0');
            if (json && exponent > JSON_EXPONENT_LIMIT) return NUMBER_EXPONENT_LIMIT;
            if (exponent > 4096) return NUMBER_LIMIT;
        }
        if (negative_exponent) exponent = -exponent;
    }
    if (start != end) return NUMBER_INVALID;
    int decimal_places = (int)fractional-exponent;
    while (mantissa_end > mantissa && (mantissa_end[-1] == '.' || mantissa_end[-1] == '0')) {
        if (*--mantissa_end != '.') --decimal_places;
    }
    size_t words = json ? JSON_NUMBER_WORDS : NUMBER_WORDS;
    for (const char *digit = mantissa; digit < mantissa_end; ++digit)
        if (*digit != '.' && !accumulate_within(&value->numerator,10,(uint32_t)(*digit-'0'),words))
            return NUMBER_LIMIT;
    if (!value->numerator.used) {
        value->negative = false;
        return NUMBER_OK;
    }
    Natural *shifted = decimal_places > 0 ? &value->denominator : &value->numerator;
    size_t places = (size_t)(decimal_places > 0 ? decimal_places : -decimal_places);
    for (size_t i = 0; i < places; ++i)
        if (!accumulate_within(shifted,10,0,words)) return NUMBER_LIMIT;
    return NUMBER_OK;
}

static NumberStatus read_decimal_literal(const char *start, const char *end, Rational *value)
{
    return read_decimal_within(start,end,value,false);
}

static NumberStatus read_value_literal(const char *text, size_t bytes, Rational *value)
{
    if (!text || !bytes) return NUMBER_INVALID;
    if (bytes > MD_TEXT_LIMIT) return NUMBER_LIMIT;
    const char *end = text+bytes, *slash = memchr(text,'/',bytes);
    NumberStatus status = read_decimal_literal(text,slash ? slash : end,value);
    if (status != NUMBER_OK) return status;
    if (!reduce(value)) return NUMBER_LIMIT;
    if (slash) {
        Rational divisor;
        status = read_decimal_literal(slash+1,end,&divisor);
        if (status != NUMBER_OK) return status;
        if (!divisor.numerator.used) return NUMBER_INVALID;
        if (!reduce(&divisor) || !scale(value,&divisor,true)) return NUMBER_LIMIT;
    }
    return bounded_term(value) ? NUMBER_OK : NUMBER_LIMIT;
}

bool md_math_canonicalize_text(const char *text, size_t bytes, char *output, size_t capacity)
{
    if (!output || !capacity) return false;
    Rational value;
    if (read_value_literal(text,bytes,&value) == NUMBER_OK && number_json(&value,output,capacity)) return true;
    output[0] = '\0';
    return false;
}

MdStatus md_math_calculate_text_pair(const char *left, size_t left_bytes, const char *right,
                                     size_t right_bytes, MdMathOperation operation, MdMathResult *result)
{
    if (!result || operation < MD_MATH_ADD || operation > MD_MATH_DIVIDE) return MD_REJECTED;
    *result = (MdMathResult){0};
    Rational value, term;
    NumberStatus a = read_value_literal(left,left_bytes,&value);
    NumberStatus b = read_value_literal(right,right_bytes,&term);
    if (a == NUMBER_INVALID || b == NUMBER_INVALID) return math_stop(result,"ARITHMETIC_VALUE_INVALID");
    if (a == NUMBER_LIMIT || b == NUMBER_LIMIT) return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
    if (operation == MD_MATH_DIVIDE && !term.numerator.used)
        return math_stop(result,"ARITHMETIC_DIVISION_BY_ZERO");
    if (!calculate_pair(&value,&term,operation) || !number_json(&value,result->value,sizeof result->value))
        return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
    memcpy(result->evidence,"[]",3);
    result->adopted = true;
    result->reason = "EXACT_RATIONAL_RESULT";
    return MD_OK;
}

bool md_math_compare_literals(const char *left,size_t left_bytes,const char *right,size_t right_bytes,int *order)
{
    Rational a,b;
    if (!order || read_value_literal(left,left_bytes,&a)!=NUMBER_OK ||
        read_value_literal(right,right_bytes,&b)!=NUMBER_OK) return false;
    *order=rational_order(&a,&b);
    return true;
}

bool md_math_compare_values(const MdJson *source,int left,int right,int *order)
{
    Rational a,b;
    if (!source || !order || read_number(source,left,&a)!=NUMBER_OK ||
        read_number(source,right,&b)!=NUMBER_OK) return false;
    *order=rational_order(&a,&b);
    return true;
}

static bool math_term_literal(const MdJson *j,int term,char *out,size_t capacity)
{
    const char *kind=text_field(j,term,"種別");
    if (!kind || !out || !capacity) return false;
    if (!strcmp(kind,"整数") || !strcmp(kind,"有限十進")) {
        const char *value=text_field(j,term,"値");
        if (!value || !*value || strlen(value)>=capacity) return false;
        memcpy(out,value,strlen(value)+1u);
        return true;
    }
    if (strcmp(kind,"有理数")) return false;
    const char *numerator=text_field(j,term,"分子"), *denominator=text_field(j,term,"分母");
    if (!numerator || !*numerator || !denominator || !*denominator) return false;
    int n=snprintf(out,capacity,"%s/%s",numerator,denominator);
    return n>0 && (size_t)n<capacity;
}

bool md_math_compare_quantities(MdKnowledge *knowledge,const char *left,size_t left_bytes,
                                const char *left_unit,const char *right,size_t right_bytes,
                                const char *right_unit,int *order)
{
    if (!left || !left_bytes || !right || !right_bytes || !order) return false;
    bool has_left=left_unit && *left_unit, has_right=right_unit && *right_unit;
    if (has_left!=has_right) return false;
    if (!has_left || !strcmp(left_unit,right_unit))
        return md_math_compare_literals(left,left_bytes,right,right_bytes,order);
    if (!knowledge || !unit_id(left_unit) || !unit_id(right_unit)) return false;

    char amount[256];
    if (!md_math_amount_from_text(right,right_bytes,amount)) return false;
    MdJson request;
    if (!md_json_parse(&request,amount,strlen(amount))) return false;
    MdMathResult converted={0};
    if (md_math_convert(knowledge,&request,0,right_unit,left_unit,&converted)!=MD_OK ||
        !converted.adopted) return false;
    MdJson quantity;
    if (!md_json_parse(&quantity,converted.value,strlen(converted.value))) return false;
    char normalized[1536];
    int value=md_json_get(&quantity,0,"値");
    if (!math_term_literal(&quantity,value,normalized,sizeof normalized)) return false;
    return md_math_compare_literals(left,left_bytes,normalized,strlen(normalized),order);
}

MdStatus md_math_percent_change(const char *old_amount,size_t old_bytes,
                                 const char *new_amount,size_t new_bytes,
                                 bool whole,MdMathResult *result)
{
    if (!result) return MD_REJECTED;
    *result=(MdMathResult){0};
    Rational old_value, change;
    NumberStatus a=read_value_literal(old_amount,old_bytes,&old_value);
    NumberStatus b=read_value_literal(new_amount,new_bytes,&change);
    if (a==NUMBER_INVALID || b==NUMBER_INVALID) return math_stop(result,"ARITHMETIC_VALUE_INVALID");
    if (a==NUMBER_LIMIT || b==NUMBER_LIMIT) return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
    if (old_value.negative) return math_stop(result,"PERCENT_BASELINE_NEGATIVE");
    if (!old_value.numerator.used) return math_stop(result,"ARITHMETIC_DIVISION_BY_ZERO");
    Rational hundred=small_number(100u);
    if (!sum(&change,&old_value,true) || !scale(&change,&old_value,true) ||
        !scale(&change,&hundred,false) || !number_json(&change,result->value,sizeof result->value))
        return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
    if (whole) {
        Natural rounded, remainder;
        if (!quotient_remainder(&change.numerator,&change.denominator,&rounded,&remainder))
            return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
        /* Compare the remainder with its complement to avoid a doubling overflow. */
        Natural complement=change.denominator;
        subtract(&complement,&remainder);
        if (compare(&remainder,&complement)>=0) {
            Natural one_unit={{1},1};
            if (!add(&rounded,&one_unit)) return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
        }
        Rational rounded_change={.numerator=rounded,.denominator={{1},1},
                                 .negative=change.negative && rounded.used};
        if (!number_json(&rounded_change,result->evidence,sizeof result->evidence))
            return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
    }
    result->adopted=true;
    result->reason="EXACT_PERCENT_CHANGE";
    return MD_OK;
}

enum { STATISTICS_VALUE_LIMIT = 4096 };

typedef NumberStatus (*ReadTerm)(void *context, size_t index, Rational *value);

typedef struct {
    MdMathReadValue read;
    void *context;
} TextValues;

typedef struct {
    const MdJson *json;
    int next;
    bool scalar_expressions;
} JsonValues;

static NumberStatus read_constant_expression(const char *text, size_t bytes, Rational *value);

static NumberStatus read_text_term(void *context, size_t index, Rational *value)
{
    TextValues *values = context;
    const char *text;
    size_t bytes;
    if (!values->read(values->context,index,&text,&bytes)) return NUMBER_INVALID;
    return read_value_literal(text,bytes,value);
}

static NumberStatus read_json_term(void *context, size_t index, Rational *value)
{
    (void)index;
    JsonValues *values = context;
    int node = values->next;
    values->next = values->json->nodes[node].next;
    const MdJsonNode *item = &values->json->nodes[node];
    NumberStatus status;
    if (item->kind == MD_JSON_STRING && values->scalar_expressions)
        status = read_constant_expression(item->text,item->text_len,value);
    else if (item->kind == MD_JSON_NUMBER)
        status = read_value_literal(item->text,item->text_len,value);
    else
        status = read_number(values->json,node,value);
    return status == NUMBER_OK && !reduce(value) ? NUMBER_LIMIT : status;
}

static NumberStatus read_terms(size_t count, ReadTerm read, void *context, Rational *values)
{
    NumberStatus result = NUMBER_OK;
    for (size_t i = 0; i < count; ++i) {
        NumberStatus status = read(context,i,&values[i]);
        if (status == NUMBER_INVALID) return NUMBER_INVALID;
        if (status == NUMBER_LIMIT) result = status;
    }
    return result;
}

/* JSON inputs have already been located in the document. Use the same
   strict JSON grammar here for callers that supply scalar bytes directly. */
static NumberStatus read_json_number_term(void *context, size_t index, Rational *value)
{
    TextValues *values=context;
    const char *text;
    size_t bytes;
    if (!values->read(values->context,index,&text,&bytes) || !text || !bytes) return NUMBER_INVALID;
    if (bytes>JSON_SCALAR_BYTES) return NUMBER_INPUT_LIMIT;
    MdJsonNode node;
    MdJsonSpan span;
    char arena[JSON_SCALAR_BYTES+1u];
    MdJsonStorage scalar={
        .nodes=&node,.spans=&span,.arena=arena,.node_cap=1u,.arena_cap=sizeof arena,
        .byte_cap=JSON_SCALAR_BYTES,.depth_limit=1u
    };
    if (md_json_parse_document_into(&scalar,text,bytes,NULL)!=MD_JSON_PARSE_OK ||
        node.kind!=MD_JSON_NUMBER || span.begin!=0u || span.end!=bytes) return NUMBER_INVALID;
    NumberStatus status=read_decimal_within(text,text+bytes,value,true);
    if (status!=NUMBER_OK) return status;
    return reduce(value) && bounded_term_within(value,JSON_TERM_WORDS) ? NUMBER_OK : NUMBER_LIMIT;
}

static void write_statistics_number(MdWriter *writer, const char *key, const Rational *value, bool wide)
{
    if (!writer->ok) return;
    if (key) {
        md_quote_n(writer,key,strlen(key));
        md_write(writer,":");
    }
    if (!wide) {
        write_number(writer,value);
        return;
    }
    char json[2u*JSON_NUMBER_DIGITS+90u];
    if (!number_json_within(value,json,sizeof json,JSON_TERM_WORDS)) writer->ok=false;
    else md_write(writer,json);
}

static void write_statistics_values(MdWriter *writer, const Rational *values,
                                    const Rational *const *ordered, size_t count)
{
    md_write(writer,"[");
    for (size_t i=0;i<count && writer->ok;++i) {
        const Rational *value=ordered ? ordered[i] : &values[i];
        char numerator[JSON_NUMBER_DIGITS+2], denominator[JSON_NUMBER_DIGITS+1];
        if (!rational_digits(value,numerator,denominator)) {
            writer->ok=false;
            return;
        }
        if (i) md_write(writer,",");
        md_write(writer,"\"");
        md_write(writer,numerator);
        if (!one(&value->denominator)) {
            md_write(writer,"/");
            md_write(writer,denominator);
        }
        md_write(writer,"\"");
    }
    md_write(writer,"]");
}

static bool write_statistics(MdWriter *writer, size_t count, Rational *values, const Rational **ordered)
{
    bool wide=ordered!=NULL;
    size_t words=wide ? JSON_NUMBER_WORDS : NUMBER_WORDS;
    Rational total=small_number(0), squares=small_number(0);
    Rational divisor=small_number((uint32_t)count);
    for (size_t i=0;i<count;++i) {
        if (!sum_within(&total,&values[i],false,words) ||
            (wide && !bounded_term_within(&total,JSON_TERM_WORDS))) return false;
    }
    Rational mean=total;
    if (!scale_within(&mean,&divisor,true,words) ||
        (wide && !bounded_term_within(&mean,JSON_TERM_WORDS))) return false;
    for (size_t i=0;i<count;++i) {
        Rational difference=values[i];
        if (!sum_within(&difference,&mean,true,words) ||
            (wide && !bounded_term_within(&difference,JSON_TERM_WORDS)) ||
            !scale_within(&difference,&difference,false,words) ||
            !sum_within(&squares,&difference,false,words) ||
            (wide && !bounded_term_within(&squares,JSON_TERM_WORDS))) return false;
    }
    if (wide) {
        for (size_t i=0;i<count;++i) ordered[i]=&values[i];
        qsort(ordered,count,sizeof *ordered,json_rational_order);
    } else qsort(values,count,sizeof *values,rational_order);
    const Rational *minimum=wide ? ordered[0] : &values[0];
    const Rational *maximum=wide ? ordered[count-1u] : &values[count-1u];
    size_t middle=count/2u;
    Rational median=wide ? *ordered[middle] : values[middle];
    if (count%2u==0) {
        Rational two=small_number(2);
        const Rational *prior=wide ? ordered[middle-1u] : &values[middle-1u];
        if (!sum_within(&median,prior,false,words) || !scale_within(&median,&two,true,words) ||
            (wide && !bounded_term_within(&median,JSON_TERM_WORDS))) return false;
    }
    Rational population=squares;
    if (!scale_within(&population,&divisor,true,words) ||
        (wide && !bounded_term_within(&population,JSON_TERM_WORDS))) return false;
    if (count>1u) {
        Rational sample_divisor=small_number((uint32_t)(count-1u));
        if (!scale_within(&squares,&sample_divisor,true,words) ||
            (wide && !bounded_term_within(&squares,JSON_TERM_WORDS))) return false;
    }
    char text[32];
    (void)snprintf(text,sizeof text,"{\"件数\":%u,",(unsigned)count);
    md_write(writer,text);
    write_statistics_number(writer,"合計",&total,wide);
    md_write(writer,",");
    write_statistics_number(writer,"平均",&mean,wide);
    md_write(writer,",");
    write_statistics_number(writer,"中央値",&median,wide);
    md_write(writer,",");
    write_statistics_number(writer,"最小",minimum,wide);
    md_write(writer,",");
    write_statistics_number(writer,"最大",maximum,wide);
    md_write(writer,",");
    write_statistics_number(writer,"母分散",&population,wide);
    md_write(writer,",\"標本分散\":");
    if (count>1u) write_statistics_number(writer,NULL,&squares,wide);
    else md_write(writer,"null");
    if (wide) {
        md_write(writer,",\"正規化値\":");
        write_statistics_values(writer,values,NULL,count);
        md_write(writer,",\"整列値\":");
        write_statistics_values(writer,values,ordered,count);
    }
    md_write(writer,"}");
    return writer->ok;
}

static MdStatus calculate_statistics(size_t count, ReadTerm read, void *context, MdMathResult *result,
                                     MdWriter *extended)
{
    *result=(MdMathResult){0};
    if (extended && (!count || count>STATISTICS_VALUE_LIMIT))
        return math_stop(result,"JSON_STATISTICS_INPUT_LIMIT");
    if (!count) return math_stop(result,"STATISTICS_EMPTY");
    if (count>STATISTICS_VALUE_LIMIT) return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
    Rational *values=calloc(count,sizeof *values);
    const Rational **ordered=extended ? calloc(count,sizeof *ordered) : NULL;
    if (!values || (extended && !ordered)) {
        free(values);
        free(ordered);
        return MD_ERROR;
    }
    NumberStatus status=NUMBER_OK;
    if (extended) {
        for (size_t i=0;i<count && status==NUMBER_OK;++i) status=read(context,i,&values[i]);
    } else status=read_terms(count,read,context,values);
    MdWriter basic={result->value,0,sizeof result->value,true};
    MdWriter *writer=extended ? extended : &basic;
    MdWriter before=*writer;
    bool computed=status==NUMBER_OK && write_statistics(writer,count,values,ordered);
    free(ordered);
    free(values);
    if (!computed && extended) {
        bool output_limit=!writer->ok;
        *writer=before;
        writer->buf[writer->len]='\0';
        if (output_limit) return math_stop(result,"SPECIALIZED_RESOURCE_LIMIT");
        if (status==NUMBER_INPUT_LIMIT) return math_stop(result,"MATH_INPUT_LIMIT");
        if (status==NUMBER_EXPONENT_LIMIT) return math_stop(result,"EXPONENT_LIMIT");
        if (status==NUMBER_INVALID) return math_stop(result,"JSON_STATISTICS_NON_NUMERIC");
        return math_stop(result,"MATH_NUMBER_LIMIT");
    }
    if (status==NUMBER_INVALID) return math_stop(result,"STATISTICS_VALUE_INVALID");
    if (!computed) return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
    memcpy(result->evidence,"[]",3);
    result->adopted=true;
    result->reason="EXACT_DESCRIPTIVE_STATISTICS";
    return MD_OK;
}

MdStatus md_math_statistics(size_t count, MdMathReadValue read, void *context, MdMathResult *result)
{
    if (!read || !result) return MD_REJECTED;
    TextValues values={read,context};
    return calculate_statistics(count,read_text_term,&values,result,NULL);
}

MdStatus md_math_statistics_json(const MdJson *request, int values, MdMathResult *result)
{
    if (!result || !array_node(request,values)) return MD_REJECTED;
    JsonValues input={request,request->nodes[values].child,false};
    return calculate_statistics(array_count(request,values),read_json_term,&input,result,NULL);
}

MdStatus md_math_json_number_statistics(size_t count, MdMathReadValue read, void *context,
                                        MdMathResult *result, MdWriter *value)
{
    if (!read || !result || !value || !value->ok || !value->buf || value->len>=value->cap)
        return MD_REJECTED;
    TextValues input={read,context};
    return calculate_statistics(count,read_json_number_term,&input,result,value);
}

static NumberStatus read_array(const MdJson *request, int array, size_t count,
                               bool scalar_expressions, Rational *values)
{
    if (!count) return NUMBER_OK;
    JsonValues input = {request,request->nodes[array].child,scalar_expressions};
    return read_terms(count,read_json_term,&input,values);
}

static bool write_distribution(size_t count, const Rational *weights, const Rational *outcomes,
                               const Rational *event, size_t event_count, const Rational *total,
                               MdWriter *writer, MdWriter *evidence)
{
    Rational expectation = small_number(0), variance = small_number(0);
    Rational probability_sum = small_number(0), event_probability = small_number(0);
    char prefix[32];
    (void)snprintf(prefix,sizeof prefix,"{\"件数\":%u,",(unsigned)count);
    md_write(writer,prefix);
    write_number_field(writer,"重みの合計",total);
    if (!outcomes) md_write(writer,",\"確率列\":[");
    md_write(evidence,"[");
    for (size_t i = 0; i < count; ++i) {
        Rational probability = weights[i];
        if (!scale(&probability,total,true) || !sum(&probability_sum,&probability,false)) return false;
        if (!outcomes) {
            if (i) md_write(writer,",");
            write_number(writer,&probability);
        } else if (!event) {
            Rational expected = outcomes[i];
            if (!scale(&expected,&probability,false) || !sum(&expectation,&expected,false)) return false;
        }
        if (!writer->ok) return false;
    }
    if (!outcomes) md_write(writer,"]");
    if (outcomes) {
        for (size_t i = 0; i < count; ++i) {
            Rational probability = weights[i];
            if (!scale(&probability,total,true)) return false;
            md_write(evidence,i ? ",{":"{");
            write_number_field(evidence,"値",&outcomes[i]);
            md_write(evidence,",");
            write_number_field(evidence,"重み",&weights[i]);
            md_write(evidence,",");
            write_number_field(evidence,"確率",&probability);
            if (event) {
                bool member = bsearch(&outcomes[i],event,event_count,sizeof *event,rational_order) != NULL;
                Rational contribution = member ? probability : small_number(0);
                if (!sum(&event_probability,&contribution,false)) return false;
                md_write(evidence,member ? ",\"事象に属する\":true,":",\"事象に属する\":false,");
                write_number_field(evidence,"事象確率への寄与",&contribution);
            } else {
                Rational expected = outcomes[i], squared = outcomes[i];
                if (!scale(&expected,&probability,false) || !sum(&squared,&expectation,true) ||
                    !scale(&squared,&squared,false) || !scale(&squared,&probability,false) ||
                    !sum(&variance,&squared,false)) return false;
                md_write(evidence,",");
                write_number_field(evidence,"期待値への寄与",&expected);
                md_write(evidence,",");
                write_number_field(evidence,"分散への寄与",&squared);
            }
            md_write(evidence,"}");
            if (!evidence->ok) return false;
        }
        md_write(writer,",");
        if (event) write_number_field(writer,"事象確率",&event_probability);
        else {
            write_number_field(writer,"期待値",&expectation);
            md_write(writer,",");
            write_number_field(writer,"分散",&variance);
        }
    }
    md_write(writer,",");
    write_number_field(writer,"確率の合計",&probability_sum);
    md_write(writer,"}");
    md_write(evidence,"]");
    return writer->ok && evidence->ok && one(&probability_sum.numerator) && one(&probability_sum.denominator);
}

MdStatus md_math_distribution(const MdJson *request, int weights, int outcomes, int event,
                              MdMathResult *result)
{
    return md_math_distribution_inputs(request,weights,outcomes,event,false,result);
}

MdStatus md_math_distribution_inputs(const MdJson *request, int weights, int outcomes, int event,
                                     bool scalar_expressions, MdMathResult *result)
{
    if (!result) return MD_REJECTED;
    MdWriter value = {result->value,0,sizeof result->value,true};
    MdWriter evidence = {result->evidence,0,sizeof result->evidence,true};
    return md_math_distribution_report(request,weights,outcomes,event,scalar_expressions,result,&value,&evidence);
}

MdStatus md_math_distribution_report(const MdJson *request, int weights, int outcomes, int event,
                                     bool scalar_expressions, MdMathResult *result,
                                     MdWriter *value, MdWriter *evidence)
{
    if (!array_node(request,weights) ||
        (outcomes != -1 && !array_node(request,outcomes)) ||
        (event != -1 && (outcomes == -1 || !array_node(request,event)))) return MD_REJECTED;
    if (!start_math_report(result,value,evidence)) return MD_REJECTED;
    size_t count = array_count(request,weights);
    size_t outcome_count = outcomes == -1 ? 0 : array_count(request,outcomes);
    size_t event_count = event == -1 ? 0 : array_count(request,event);
    if (!count || (outcomes >= 0 && outcome_count != count))
        return math_stop(result,"DISTRIBUTION_SHAPE_INVALID");
    if (count > STATISTICS_VALUE_LIMIT || event_count > STATISTICS_VALUE_LIMIT)
        return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
    Rational *values = calloc(count+outcome_count+event_count,sizeof *values);
    if (!values) return MD_ERROR;
    Rational *outcome_values = outcomes == -1 ? NULL : values+count;
    Rational *event_values = event == -1 ? NULL : values+count+outcome_count;
    NumberStatus w = read_array(request,weights,count,scalar_expressions,values);
    NumberStatus o = read_array(request,outcomes,outcome_count,scalar_expressions,outcome_values);
    NumberStatus e = read_array(request,event,event_count,scalar_expressions,event_values);
    const char *reason = NULL;
    Rational total = small_number(0);
    if (w == NUMBER_INVALID || o == NUMBER_INVALID || e == NUMBER_INVALID) reason = "DISTRIBUTION_VALUE_INVALID";
    else if (w == NUMBER_LIMIT || o == NUMBER_LIMIT || e == NUMBER_LIMIT) reason = "ARITHMETIC_RESOURCE_LIMIT";
    for (size_t i = 0; i < count && !reason; ++i) {
        if (values[i].negative) reason = "DISTRIBUTION_NEGATIVE_WEIGHT";
        else if (!sum(&total,&values[i],false)) reason = "ARITHMETIC_RESOURCE_LIMIT";
    }
    if (!reason && !total.numerator.used) reason = "DISTRIBUTION_ZERO_WEIGHT";
    if (!reason) {
        if (event_count) qsort(event_values,event_count,sizeof *event_values,rational_order);
        if (!write_distribution(count,values,outcome_values,event_values,event_count,&total,value,evidence))
            reason = "ARITHMETIC_RESOURCE_LIMIT";
    }
    free(values);
    if (reason) return math_stop(result,reason);
    result->adopted = true;
    result->reason = "EXACT_FINITE_DISTRIBUTION";
    return MD_OK;
}

enum { LINEAR_ROWS = 16, LINEAR_COLUMNS = 8 };

static bool exact_equal(const Rational *a, const Rational *b)
{
    return a->negative == b->negative && compare(&a->numerator,&b->numerator) == 0 &&
           compare(&a->denominator,&b->denominator) == 0;
}

static bool linear_reduce(Rational *matrix, size_t rows, size_t columns,
                          size_t pivot_columns[LINEAR_COLUMNS], size_t *rank)
{
    size_t width = columns+1u+rows;
    for (size_t col = 0; col < columns && *rank < rows; ++col) {
        size_t chosen = *rank;
        while (chosen < rows && !matrix[chosen*width+col].numerator.used) ++chosen;
        if (chosen == rows) continue;
        Rational *pivot = matrix+*rank*width;
        Rational *picked = matrix+chosen*width;
        if (chosen != *rank) {
            for (size_t j = 0; j < width; ++j) {
                Rational previous = pivot[j];
                pivot[j] = picked[j];
                picked[j] = previous;
            }
        }
        Rational divisor = pivot[col];
        for (size_t j = col; j < width; ++j)
            if (!scale(&pivot[j],&divisor,true)) return false;
        for (size_t row = 0; row < rows; ++row) {
            Rational *target = matrix+row*width;
            Rational factor = target[col];
            if (row == *rank || !factor.numerator.used) continue;
            for (size_t j = col; j < width; ++j) {
                Rational term = pivot[j];
                if (!scale(&term,&factor,false) || !sum(&target[j],&term,true)) return false;
            }
        }
        pivot_columns[(*rank)++] = col;
    }
    return true;
}

static bool dot_equals(const Rational *a, size_t a_stride, const Rational *b, size_t b_stride,
                       size_t count, const Rational *wanted)
{
    Rational total = small_number(0);
    for (size_t i = 0; i < count; ++i) {
        Rational product = a[i*a_stride];
        if (!scale(&product,&b[i*b_stride],false) || !sum(&total,&product,false)) return false;
    }
    return exact_equal(&total,wanted);
}

static void write_number_array(MdWriter *writer, const Rational *values, size_t count)
{
    md_write(writer,"[");
    for (size_t i = 0; i < count && writer->ok; ++i) {
        if (i) md_write(writer,",");
        write_number(writer,&values[i]);
    }
    md_write(writer,"]");
}

static bool verify_solution(const Rational *original, size_t rows, size_t columns,
                            const Rational *vector, bool homogeneous)
{
    Rational zero = small_number(0);
    for (size_t row = 0; row < rows; ++row) {
        const Rational *equation = original+row*(columns+1u);
        if (!dot_equals(equation,1u,vector,1u,columns,homogeneous ? &zero : &equation[columns]))
            return false;
    }
    return true;
}

static bool write_linear(size_t rows, size_t columns, const Rational *original, Rational *matrix,
                         const char *const *variables,MdWriter *writer, MdWriter *evidence)
{
    size_t pivot_columns[LINEAR_COLUMNS], rank = 0;
    size_t width = columns+1u+rows;
    if (!linear_reduce(matrix,rows,columns,pivot_columns,&rank)) return false;
    size_t contradictory = rank;
    while (contradictory < rows && !matrix[contradictory*width+columns].numerator.used) ++contradictory;
    bool inconsistent = contradictory < rows, unique = rank == columns;
    Rational zero = small_number(0);
    for (size_t row = 0; row < rows; ++row) {
        const Rational *equation = matrix+row*width;
        for (size_t col = 0; col <= columns; ++col)
            if (!dot_equals(equation+columns+1u,1u,original+col,columns+1u,rows,&equation[col]))
                return false;
    }
    if (inconsistent) {
        const Rational *equation = matrix+contradictory*width;
        for (size_t col = 0; col < columns; ++col)
            if (!exact_equal(&equation[col],&zero)) return false;
    }
    char text[64];
    const char *classification = inconsistent ? "矛盾" : unique ? "一意" : "パラメータ付き";
    (void)snprintf(text,sizeof text,"{\"階数\":%u,\"拡大階数\":%u",(unsigned)rank,
                   (unsigned)(rank+(inconsistent ? 1u : 0u)));
    md_write(writer,text);
    if (variables) {
        md_write(writer,",\"変数列\":[");
        for (size_t col=0;col<columns;++col) {
            if (col) md_write(writer,",");
            md_quote_n(writer,variables[col],strlen(variables[col]));
        }
        md_write(writer,"]");
    }
    md_write(writer,",\"解の種類\":");
    md_quote_n(writer,classification,strlen(classification));
    md_write(writer,",\"解\":");
    if (inconsistent) md_write(writer,"null");
    else {
        Rational solution[LINEAR_COLUMNS];
        for (size_t col = 0; col < columns; ++col) solution[col] = zero;
        for (size_t row = 0; row < rank; ++row) solution[pivot_columns[row]] = matrix[row*width+columns];
        if (!verify_solution(original,rows,columns,solution,false)) return false;
        write_number_array(writer,solution,columns);
        if (!unique) {
            md_write(writer,",\"自由変数\":[");
            size_t pivot = 0, free_variables = 0;
            for (size_t col = 0; col < columns; ++col) {
                if (pivot < rank && pivot_columns[pivot] == col) { ++pivot; continue; }
                for (size_t i = 0; i < columns; ++i) solution[i] = zero;
                solution[col] = small_number(1);
                for (size_t row = 0; row < rank; ++row) {
                    Rational coefficient = matrix[row*width+col];
                    if (coefficient.numerator.used) coefficient.negative = !coefficient.negative;
                    solution[pivot_columns[row]] = coefficient;
                }
                if (!verify_solution(original,rows,columns,solution,true)) return false;
                if (free_variables++) md_write(writer,",");
                (void)snprintf(text,sizeof text,"{\"列\":%u,\"基底\":",(unsigned)(col+1u));
                md_write(writer,text);
                write_number_array(writer,solution,columns);
                md_write(writer,"}");
            }
            md_write(writer,"]");
        }
    }
    md_write(writer,",\"検算済み\":true}");
    md_write(evidence,"[");
    for (size_t row = 0; row < rows && evidence->ok; ++row) {
        const Rational *equation = matrix+row*width;
        md_write(evidence,row ? ",{\"原式\":" : "{\"原式\":");
        write_number_array(evidence,original+row*(columns+1u),columns+1u);
        md_write(evidence,",\"簡約式\":");
        write_number_array(evidence,equation,columns+1u);
        md_write(evidence,",\"元行係数\":");
        write_number_array(evidence,equation+columns+1u,rows);
        if (row == contradictory) md_write(evidence,",\"矛盾の根拠\":true");
        md_write(evidence,"}");
    }
    md_write(evidence,"]");
    return writer->ok && evidence->ok;
}

MdStatus md_math_linear_system(const MdJson *request, int coefficients, int constants,
                               MdMathResult *result)
{
    return md_math_linear_system_inputs(request,coefficients,constants,false,result);
}

MdStatus md_math_linear_system_inputs(const MdJson *request, int coefficients, int constants,
                                      bool scalar_expressions, MdMathResult *result)
{
    if (!result) return MD_REJECTED;
    MdWriter value = {result->value,0,sizeof result->value,true};
    MdWriter evidence = {result->evidence,0,sizeof result->evidence,true};
    return md_math_linear_system_report(request,coefficients,constants,scalar_expressions,result,&value,&evidence);
}

MdStatus md_math_linear_system_report(const MdJson *request, int coefficients, int constants,
                                      bool scalar_expressions, MdMathResult *result,
                                      MdWriter *value, MdWriter *evidence)
{
    if (!array_node(request,coefficients) || !array_node(request,constants)) return MD_REJECTED;
    if (!start_math_report(result,value,evidence)) return MD_REJECTED;
    size_t rows = array_count(request,coefficients);
    if (!rows || array_count(request,constants) != rows) return math_stop(result,"LINEAR_SHAPE_INVALID");
    if (rows > LINEAR_ROWS) return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
    int first = request->nodes[coefficients].child;
    if (!array_node(request,first)) return math_stop(result,"LINEAR_SHAPE_INVALID");
    size_t columns = array_count(request,first);
    if (!columns) return math_stop(result,"LINEAR_SHAPE_INVALID");
    if (columns > LINEAR_COLUMNS) return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
    size_t width = columns+1u+rows;
    Rational *original = calloc(rows*(columns+1u)+rows*width,sizeof *original);
    if (!original) return MD_ERROR;
    Rational *matrix = original+rows*(columns+1u);
    JsonValues right = {request,request->nodes[constants].child,scalar_expressions};
    const char *reason = NULL;
    for (size_t row = 0; row < rows; ++row) {
        if (!array_node(request,first) || array_count(request,first) != columns) {
            reason = "LINEAR_SHAPE_INVALID";
            break;
        }
        Rational *equation = original+row*(columns+1u);
        NumberStatus left_status = read_array(request,first,columns,scalar_expressions,equation);
        NumberStatus right_status = read_json_term(&right,row,&equation[columns]);
        if (left_status == NUMBER_INVALID || right_status == NUMBER_INVALID) {
            reason = "LINEAR_VALUE_INVALID";
            break;
        }
        if (left_status == NUMBER_LIMIT || right_status == NUMBER_LIMIT) reason = "ARITHMETIC_RESOURCE_LIMIT";
        Rational *target = matrix+row*width;
        memcpy(target,equation,(columns+1u)*sizeof *target);
        for (size_t col = 0; col < rows; ++col) target[columns+1u+col] = small_number(col == row ? 1u : 0u);
        first = request->nodes[first].next;
    }
    if (!reason && !write_linear(rows,columns,original,matrix,NULL,value,evidence)) reason = "ARITHMETIC_RESOURCE_LIMIT";
    free(original);
    if (reason) return math_stop(result,reason);
    result->adopted = true;
    result->reason = "EXACT_LINEAR_SYSTEM";
    return MD_OK;
}

MdStatus md_math_calculate(const MdJson *request, int operands, MdMathOperation operation, MdMathResult *result)
{
    if (!request || !result || operands < 0 || (size_t)operands >= request->count ||
        request->nodes[operands].kind != MD_JSON_ARRAY ||
        operation < MD_MATH_ADD || operation > MD_MATH_MEAN) return MD_REJECTED;
    *result = (MdMathResult){0};
    memcpy(result->evidence,"[]",3);
    Rational terms[MD_QUANTITY_TERM_LIMIT] = {0};
    size_t count = 0;
    bool limited = false;
    for (int n = request->nodes[operands].child; n >= 0; n = request->nodes[n].next) {
        if (count == MD_QUANTITY_TERM_LIMIT) return MD_REJECTED;
        const MdJsonNode *term = &request->nodes[n];
        NumberStatus status = term->kind == MD_JSON_NUMBER ?
            read_value_literal(term->text,term->text_len,&terms[count]) : read_number(request,n,&terms[count]);
        ++count;
        if (status == NUMBER_INVALID) return MD_REJECTED;
        limited |= status == NUMBER_LIMIT;
    }
    if (!count || (operation != MD_MATH_MEAN && count != 2u)) return MD_REJECTED;
    if (limited) {
        result->reason = "ARITHMETIC_RESOURCE_LIMIT";
        return MD_OK;
    }
    if (operation == MD_MATH_DIVIDE && !terms[1].numerator.used) {
        result->reason = "ARITHMETIC_DIVISION_BY_ZERO";
        return MD_OK;
    }
    bool computed = true;
    for (size_t i = 0; i < count && computed; ++i) computed = reduce(&terms[i]);
    Rational value = terms[0];
    if (computed && operation == MD_MATH_MEAN) {
        for (size_t i = 1; i < count && computed; ++i) computed = sum(&value,&terms[i],false);
        Rational divisor = small_number((uint32_t)count);
        computed = computed && scale(&value,&divisor,true);
    } else if (computed) computed = calculate_pair(&value,&terms[1],operation);
    result->adopted = computed && number_json(&value,result->value,sizeof result->value);
    result->reason = result->adopted ? "EXACT_RATIONAL_RESULT" : "ARITHMETIC_RESOURCE_LIMIT";
    return MD_OK;
}

static MdStatus math_aggregate(size_t count,MdMathReadValue read,void *context,bool mean,
                               MdMathResult *result)
{
    if (!read || !result) return MD_REJECTED;
    *result = (MdMathResult){0};
    if (!count) return math_stop(result,"STATISTICS_EMPTY");
    if (count > STATISTICS_VALUE_LIMIT) return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
    TextValues source = {read,context};
    Rational total = small_number(0);
    for (size_t i=0;i<count;++i) {
        Rational value;
        NumberStatus status = read_text_term(&source,i,&value);
        if (status == NUMBER_INVALID) return math_stop(result,"STATISTICS_VALUE_INVALID");
        if (status != NUMBER_OK || !sum(&total,&value,false))
            return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
    }
    if (mean) {
        Rational divisor = small_number((uint32_t)count);
        if (!scale(&total,&divisor,true)) return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
    }
    if (!number_json(&total,result->value,sizeof result->value))
        return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
    memcpy(result->evidence,"[]",3);
    result->adopted = true;
    result->reason = "EXACT_RATIONAL_RESULT";
    return MD_OK;
}

MdStatus md_math_mean_values(size_t count,MdMathReadValue read,void *context,MdMathResult *result)
{
    return math_aggregate(count,read,context,true,result);
}

MdStatus md_math_sum_values(size_t count,MdMathReadValue read,void *context,MdMathResult *result)
{
    return math_aggregate(count,read,context,false,result);
}

static bool scaled_magnitude(const Rational *value,const Rational *maximum,int *out)
{
    *out = 0;
    if (!value->numerator.used) return true;
    Natural left = value->numerator, unit = value->denominator;
    if (!multiply(&left,&maximum->denominator) || !accumulate(&left,1000,0) ||
        !multiply(&unit,&maximum->numerator)) return false;
    uint32_t low = 0, high = 1001;
    while (high-low > 1u) {
        uint32_t middle = low+(high-low)/2u;
        Natural compared = unit;
        if (!accumulate(&compared,middle,0)) return false;
        if (compare(&compared,&left) > 0) high = middle;
        else low = middle;
    }
    *out = value->negative ? -(int)low : (int)low;
    return true;
}

MdStatus md_math_signed_scale(size_t count,MdMathReadValue read,void *context,int *permille)
{
    if (!read || !count || count > STATISTICS_VALUE_LIMIT || !permille) return MD_REJECTED;
    Rational *values = malloc(count*sizeof(*values));
    if (!values) return MD_ERROR;
    Rational maximum = small_number(0);
    TextValues source = {read,context};
    MdStatus status = read_terms(count,read_text_term,&source,values) == NUMBER_OK ? MD_OK : MD_REJECTED;
    if (status == MD_OK) {
        for (size_t i=0;i<count;++i) {
            Rational magnitude = values[i];
            magnitude.negative = false;
            if (rational_order(&magnitude,&maximum) > 0) maximum = magnitude;
        }
        for (size_t i=0;i<count;++i) {
            if (!scaled_magnitude(&values[i],&maximum,&permille[i])) {
                status = MD_REJECTED;
                break;
            }
        }
    }
    free(values);
    return status;
}

enum { ALGEBRA_VARIABLES=8, ALGEBRA_TERMS=256, ALGEBRA_INTERMEDIATE=512,
       ALGEBRA_DEGREE=64, ALGEBRA_NODES=512, ALGEBRA_DEPTH=32,
       ALGEBRA_BYTES=8192, ALGEBRA_COEFFICIENT_WORDS=32,
       ALGEBRA_SOLVER_WORDS=128, ALGEBRA_OPERATIONS=100000,
       SCALAR_BYTES=1024, SCALAR_EXPONENT=1024 };

typedef struct { const char *text; size_t bytes; } AlgebraName;
typedef struct { signed char exponents[ALGEBRA_VARIABLES]; Rational coefficient; } AlgebraTerm;
typedef struct Polynomial {
    AlgebraTerm *terms;
    size_t count, capacity;
    unsigned mentioned;
    /* In rational comparison only, the denominator is a plain positive polynomial. */
    struct Polynomial *denominator;
    int sign;
} Polynomial;

typedef struct {
    const char *const *positive;
    size_t positive_count, factor_count;
    const Polynomial *factors;
} AlgebraDomain;

typedef struct {
    AlgebraName names[ALGEBRA_VARIABLES];
    size_t name_count, nodes, operations;
    const char *reason;
    bool allocation_failed, scalar, compare;
    const AlgebraDomain *domain;
} AlgebraWork;

typedef enum { ALGEBRA_TAIL_NAME, ALGEBRA_TAIL_NUMBER, ALGEBRA_TAIL_GROUP, ALGEBRA_TAIL_PI } AlgebraTail;
typedef struct { AlgebraWork *work; const char *at, *end; AlgebraTail tail; } AlgebraParser;

static const char algebra_invalid[]="ALGEBRA_INPUT_INVALID";
static const char algebra_limit[]="ALGEBRA_RESOURCE_LIMIT";
static const char algebra_unsupported[]="ALGEBRA_OPERATION_UNSUPPORTED";
static const char algebra_zero_divisor[]="ALGEBRA_ZERO_DIVISOR";

static bool algebra_fail(AlgebraWork *work, const char *reason)
{
    if (!work->reason) work->reason=reason;
    return false;
}

static bool algebra_step(AlgebraWork *work)
{
    return ++work->operations<=ALGEBRA_OPERATIONS || algebra_fail(work,algebra_limit);
}

static bool algebra_arithmetic(AlgebraWork *work, Rational *left, const Rational *right,
                                MdMathOperation op, size_t words)
{
    if (op==MD_MATH_DIVIDE && !right->numerator.used) return algebra_fail(work,algebra_zero_divisor);
    return algebra_step(work) &&
        ((calculate_pair(left,right,op) && left->numerator.used<=words && left->denominator.used<=words) ||
         algebra_fail(work,algebra_limit));
}

static void polynomial_release(Polynomial *polynomial)
{
    free(polynomial->terms);
    if (polynomial->denominator) {
        free(polynomial->denominator->terms);
        free(polynomial->denominator);
    }
    *polynomial=(Polynomial){0};
}

static bool polynomial_reserve(AlgebraWork *work, Polynomial *polynomial)
{
    if (polynomial->count<polynomial->capacity) return true;
    if (polynomial->capacity==ALGEBRA_INTERMEDIATE) return algebra_fail(work,algebra_limit);
    size_t capacity=polynomial->capacity ? polynomial->capacity*2u : 4u;
    AlgebraTerm *terms=realloc(polynomial->terms,capacity*sizeof *terms);
    if (!terms) {
        work->allocation_failed=true;
        return false;
    }
    polynomial->terms=terms;
    polynomial->capacity=capacity;
    return true;
}

static size_t polynomial_coefficient_words(const AlgebraWork *work)
{
    return work->scalar ? TERM_WORDS : ALGEBRA_COEFFICIENT_WORDS;
}

static int polynomial_exponent_order(const AlgebraTerm *left,const AlgebraTerm *right)
{
    for (size_t i=0;i<ALGEBRA_VARIABLES;++i) {
        int order=left->exponents[i]-right->exponents[i];
        if (order) return order;
    }
    return 0;
}

static bool polynomial_insert(AlgebraWork *work, Polynomial *polynomial, AlgebraTerm term)
{
    if (!term.coefficient.numerator.used) return true;
    size_t first=0, last=polynomial->count;
    while (first<last) {
        size_t mid=first+(last-first)/2u;
        int order=polynomial_exponent_order(&term,&polynomial->terms[mid]);
        if (order<0) last=mid;
        else if (order>0) first=mid+1u;
        else {
            Rational *coefficient=&polynomial->terms[mid].coefficient;
            if (!algebra_arithmetic(work,coefficient,&term.coefficient,MD_MATH_ADD,
                                    polynomial_coefficient_words(work)))
                return false;
            if (!coefficient->numerator.used) {
                --polynomial->count;
                memmove(polynomial->terms+mid,polynomial->terms+mid+1u,
                        (polynomial->count-mid)*sizeof term);
            }
            return true;
        }
    }
    if (!algebra_step(work) || !polynomial_reserve(work,polynomial)) return false;
    memmove(polynomial->terms+first+1u,polynomial->terms+first,
            (polynomial->count-first)*sizeof term);
    polynomial->terms[first]=term;
    ++polynomial->count;
    return true;
}

static bool polynomial_size(AlgebraWork *work, const Polynomial *polynomial)
{
    return polynomial->count<=ALGEBRA_TERMS || algebra_fail(work,algebra_limit);
}

static bool polynomial_sum(AlgebraWork *work, Polynomial *left, const Polynomial *right, bool subtract_right)
{
    left->mentioned|=right->mentioned;
    for (size_t i=0;i<right->count;++i) {
        AlgebraTerm term=right->terms[i];
        term.coefficient.negative=term.coefficient.negative!=subtract_right;
        if (!polynomial_insert(work,left,term)) return false;
    }
    return polynomial_size(work,left);
}

static bool polynomial_combine_exponents(AlgebraWork *work,AlgebraTerm *left,
                                         const AlgebraTerm *right,bool divide)
{
    unsigned degree=0;
    int direction=divide ? -1 : 1;
    for (size_t i=0;i<ALGEBRA_VARIABLES;++i) {
        int exponent=left->exponents[i]+direction*right->exponents[i];
        degree+=(unsigned)abs(exponent);
        if (degree>ALGEBRA_DEGREE) return algebra_fail(work,algebra_limit);
        left->exponents[i]=(signed char)exponent;
    }
    return true;
}

static bool polynomial_multiply(AlgebraWork *work, Polynomial *left, const Polynomial *right)
{
    Polynomial product={.mentioned=left->mentioned|right->mentioned};
    bool ok=true;
    for (size_t i=0;i<left->count && ok;++i) {
        for (size_t j=0;j<right->count && ok;++j) {
            AlgebraTerm term=left->terms[i];
            ok=polynomial_combine_exponents(work,&term,&right->terms[j],false) &&
               algebra_arithmetic(work,&term.coefficient,&right->terms[j].coefficient,
                                  MD_MATH_MULTIPLY,polynomial_coefficient_words(work)) &&
               polynomial_insert(work,&product,term);
        }
    }
    if (ok && polynomial_size(work,&product)) {
        polynomial_release(left);
        *left=product;
        return true;
    }
    polynomial_release(&product);
    return false;
}

static bool polynomial_divide(AlgebraWork *work, Polynomial *left, const Polynomial *right)
{
    if (right->mentioned && !work->compare) return algebra_fail(work,algebra_unsupported);
    if (!right->count) return algebra_fail(work,algebra_zero_divisor);
    if (right->count!=1u) return algebra_fail(work,algebra_unsupported);
    left->mentioned|=right->mentioned;
    for (size_t i=0;i<left->count;++i) {
        if ((work->compare && !polynomial_combine_exponents(work,&left->terms[i],&right->terms[0],true)) ||
            !algebra_arithmetic(work,&left->terms[i].coefficient,&right->terms[0].coefficient,
                                MD_MATH_DIVIDE,polynomial_coefficient_words(work))) return false;
    }
    return true;
}

static bool polynomial_power(AlgebraWork *work, Polynomial *base, unsigned exponent)
{
    if (exponent==1u) return true;
    Polynomial power={.mentioned=base->mentioned};
    Polynomial factor=*base;
    *base=(Polynomial){0};
    bool ok=polynomial_insert(work,&power,(AlgebraTerm){.coefficient=small_number(1)});
    while (exponent && ok) {
        if (exponent&1u) ok=polynomial_multiply(work,&power,&factor);
        exponent>>=1;
        if (exponent && ok) ok=polynomial_multiply(work,&factor,&factor);
    }
    polynomial_release(&factor);
    if (ok) *base=power;
    else polynomial_release(&power);
    return ok;
}

static void polynomial_negate(Polynomial *value)
{
    for (size_t i=0;i<value->count;++i)
        value->terms[i].coefficient.negative=!value->terms[i].coefficient.negative;
    value->sign=-value->sign;
}

static unsigned positive_symbol_mask(const AlgebraWork *work)
{
    unsigned mask=0;
    for (size_t i=0;i<work->name_count;++i) {
        AlgebraName name=work->names[i];
        for (size_t j=0;j<work->domain->positive_count;++j) {
            const char *positive=work->domain->positive[j];
            if (positive && strlen(positive)==name.bytes && !memcmp(name.text,positive,name.bytes)) {
                mask|=1u<<i;
                break;
            }
        }
    }
    return mask;
}

/* Bound an expression by its supplied positive factor times a monomial
   in positive symbols. The proportionality is proved over exact coefficients. */
static int polynomial_factor_sign(AlgebraWork *work,const Polynomial *value,unsigned positive,
                                  const Polynomial *factor)
{
    if (value->count!=factor->count) return 0;
    int shift[ALGEBRA_VARIABLES];
    for (size_t j=0;j<ALGEBRA_VARIABLES;++j) {
        shift[j]=value->terms[0].exponents[j]-factor->terms[0].exponents[j];
        if (shift[j] && !(positive&(1u<<j))) return 0;
    }
    Rational ratio=value->terms[0].coefficient;
    if (!algebra_arithmetic(work,&ratio,&factor->terms[0].coefficient,
                            MD_MATH_DIVIDE,ALGEBRA_COEFFICIENT_WORDS)) return 0;
    for (size_t i=1;i<value->count;++i) {
        for (size_t j=0;j<ALGEBRA_VARIABLES;++j)
            if (value->terms[i].exponents[j]-factor->terms[i].exponents[j]!=shift[j]) return 0;
        Rational scaled=factor->terms[i].coefficient;
        if (!algebra_arithmetic(work,&scaled,&ratio,MD_MATH_MULTIPLY,ALGEBRA_COEFFICIENT_WORDS) ||
            !exact_equal(&scaled,&value->terms[i].coefficient)) return 0;
    }
    return ratio.negative ? -1 : 1;
}

static int factored_polynomial_sign(AlgebraWork *work,const Polynomial *value,unsigned positive)
{
    for (size_t i=0;i<work->domain->factor_count;++i) {
        int sign=polynomial_factor_sign(work,value,positive,&work->domain->factors[i]);
        if (sign || work->reason) return sign;
    }
    return 0;
}

/* A same-sign sum is strict when at least one summand is nonzero
   and every other monomial is of the same sign or zero on the domain. */
static int fraction_sign(AlgebraWork *work,const Polynomial *value)
{
    if (value->sign || !value->count) return value->sign;
    unsigned positive=positive_symbol_mask(work);
    bool negative=value->terms[0].coefficient.negative,strict=false;
    for (size_t i=0;i<value->count;++i) {
        const AlgebraTerm *term=&value->terms[i];
        if (term->coefficient.negative!=negative)
            return factored_polynomial_sign(work,value,positive);
        bool term_strict=true;
        for (size_t j=0;j<ALGEBRA_VARIABLES;++j) {
            int exponent=term->exponents[j];
            if (!exponent || (positive&(1u<<j))) continue;
            if (exponent<0 || exponent%2) return factored_polynomial_sign(work,value,positive);
            term_strict=false;
        }
        strict=strict || term_strict;
    }
    return strict ? (negative ? -1 : 1) : factored_polynomial_sign(work,value,positive);
}

static bool fraction_reciprocal(AlgebraWork *work,Polynomial *value)
{
    if (!value->count) return algebra_fail(work,algebra_zero_divisor);
    int sign=fraction_sign(work,value);
    if (!sign) return algebra_fail(work,algebra_unsupported);
    Polynomial *denominator=malloc(sizeof *denominator);
    if (!denominator) {
        work->allocation_failed=true;
        return false;
    }
    Polynomial *previous=value->denominator;
    if (previous) {
        *denominator=*value;
        *value=*previous;
        free(previous);
    } else {
        Polynomial numerator={0};
        if (!polynomial_insert(work,&numerator,(AlgebraTerm){.coefficient=small_number(1)})) {
            free(denominator);
            polynomial_release(&numerator);
            return false;
        }
        *denominator=*value;
        *value=numerator;
    }
    denominator->denominator=NULL;
    value->denominator=denominator;
    if (sign<0) {
        polynomial_negate(denominator);
        polynomial_negate(value);
    }
    value->sign=sign;
    return true;
}

static bool fraction_binary(AlgebraWork *work,Polynomial *left,Polynomial *right,MdMathOperation op)
{
    bool add=op==MD_MATH_ADD || op==MD_MATH_SUBTRACT;
    if (op==MD_MATH_DIVIDE && !right->denominator && right->count==1u) {
        int sign=fraction_sign(work,right);
        if (!sign) return algebra_fail(work,algebra_unsupported);
        left->sign=fraction_sign(work,left)*sign;
        return polynomial_divide(work,left,right);
    }
    if (op==MD_MATH_DIVIDE && !fraction_reciprocal(work,right)) return false;
    int left_sign=fraction_sign(work,left),right_sign=fraction_sign(work,right);
    if (op==MD_MATH_SUBTRACT) right_sign=-right_sign;
    Polynomial *left_denominator=left->denominator,*right_denominator=right->denominator;
    left->denominator=NULL;
    right->denominator=NULL;
    bool ok;
    if (add) {
        ok=(!right_denominator || polynomial_multiply(work,left,right_denominator)) &&
           (!left_denominator || polynomial_multiply(work,right,left_denominator)) &&
           polynomial_sum(work,left,right,op==MD_MATH_SUBTRACT);
        left->sign=left_sign==right_sign ? left_sign : 0;
    } else {
        ok=polynomial_multiply(work,left,right);
        left->sign=left_sign*right_sign;
    }
    left->denominator=left_denominator;
    right->denominator=right_denominator;
    if (ok && right_denominator) {
        if (left_denominator) ok=polynomial_multiply(work,left_denominator,right_denominator);
        else {
            left->denominator=right_denominator;
            right->denominator=NULL;
        }
    }
    return ok;
}

static bool fraction_power(AlgebraWork *work,Polynomial *base,unsigned exponent,bool inverse)
{
    if (inverse && !fraction_reciprocal(work,base)) return false;
    /* Unknown 0^0 cannot acquire a domain merely by exponent reduction. */
    int sign=fraction_sign(work,base);
    if (!exponent && !sign) return algebra_fail(work,algebra_unsupported);
    Polynomial *denominator=base->denominator;
    base->denominator=NULL;
    bool ok=polynomial_power(work,base,exponent) &&
            (!denominator || polynomial_power(work,denominator,exponent));
    base->denominator=denominator;
    base->sign=!exponent ? 1 : (exponent%2u ? sign : sign*sign);
    return ok;
}

static uint32_t algebra_character(const char *at, size_t *width)
{
    unsigned char first=(unsigned char)*at;
    *width=first<0x80u ? 1u : first<0xe0u ? 2u : first<0xf0u ? 3u : 4u;
    if (*width==1u) return first;
    uint32_t code=first&((UINT32_C(1)<<(7u-*width))-1u);
    for (size_t i=1;i<*width;++i) code=(code<<6u)|((unsigned char)at[i]&0x3fu);
    return code;
}

static bool algebra_space(uint32_t code)
{
    return code==' ' || (code>=9u && code<=13u) || code==0x85u || code==0xa0u || code==0x1680u ||
           (code>=0x2000u && code<=0x200au) || code==0x2028u || code==0x2029u || code==0x202fu ||
           code==0x205fu || code==0x3000u;
}

static void algebra_skip_space(AlgebraParser *parser)
{
    while (parser->at<parser->end) {
        size_t width;
        if (!algebra_space(algebra_character(parser->at,&width))) break;
        parser->at+=width;
    }
}

static bool algebra_take(AlgebraParser *parser, char token)
{
    algebra_skip_space(parser);
    if (parser->at==parser->end || *parser->at!=token) return false;
    ++parser->at;
    return true;
}

static bool algebra_digit(char ch)
{
    return ch>='0' && ch<='9';
}

static bool algebra_name_start(unsigned char ch)
{
    return (ch>='a' && ch<='z') || (ch>='A' && ch<='Z') || ch=='_' || ch>=0x80u;
}

static bool algebra_read_name(AlgebraParser *parser, AlgebraName *name)
{
    algebra_skip_space(parser);
    const char *start=parser->at;
    size_t count=0;
    while (parser->at<parser->end) {
        unsigned char ch=(unsigned char)*parser->at;
        if (!algebra_name_start(ch) && (!count || !algebra_digit((char)ch))) break;
        size_t width;
        if (algebra_space(algebra_character(parser->at,&width))) break;
        if (++count>64u) return algebra_fail(parser->work,algebra_limit);
        parser->at+=width;
    }
    size_t bytes=(size_t)(parser->at-start);
    if (!bytes || !md_code_canonical_identifier(start,bytes))
        return algebra_fail(parser->work,algebra_invalid);
    *name=(AlgebraName){start,bytes};
    return true;
}

static bool algebra_equal_name(AlgebraName a, AlgebraName b)
{
    return a.bytes==b.bytes && memcmp(a.text,b.text,a.bytes)==0;
}

static size_t algebra_find_name(const AlgebraWork *work, AlgebraName name)
{
    for (size_t i=0;i<work->name_count;++i) {
        if (algebra_equal_name(work->names[i],name)) return i;
    }
    return work->name_count;
}

static bool algebra_symbol(AlgebraWork *work, AlgebraName name, size_t *index)
{
    *index=algebra_find_name(work,name);
    if (*index<work->name_count) return true;
    if (work->name_count==ALGEBRA_VARIABLES) return algebra_fail(work,algebra_limit);
    work->names[work->name_count++]=name;
    return true;
}

static bool algebra_node(AlgebraParser *parser, unsigned depth)
{
    return (++parser->work->nodes<=ALGEBRA_NODES && depth<=ALGEBRA_DEPTH) ||
           algebra_fail(parser->work,algebra_limit);
}

static bool parse_polynomial_expression(AlgebraParser *parser, unsigned depth, Polynomial *out);

static bool parse_polynomial_atom(AlgebraParser *parser, unsigned depth, Polynomial *out)
{
    if (!algebra_node(parser,depth)) return false;
    if (algebra_take(parser,'(')) {
        if (!parse_polynomial_expression(parser,depth+1u,out) || !algebra_take(parser,')'))
            return algebra_fail(parser->work,algebra_invalid);
        parser->tail=ALGEBRA_TAIL_GROUP;
        return true;
    }
    if (parser->at==parser->end) return algebra_fail(parser->work,algebra_invalid);
    AlgebraTerm term={0};
    if (algebra_name_start((unsigned char)*parser->at)) {
        if (parser->work->scalar) return algebra_fail(parser->work,algebra_invalid);
        AlgebraName name;
        static const AlgebraName pi={"pi",2u};
        size_t index;
        if (parser->work->compare && parser->end-parser->at>=2 && !memcmp(parser->at,"π",2u)) {
            name=pi;
            parser->at+=2;
        } else if (!algebra_read_name(parser,&name)) return false;
        if (!algebra_symbol(parser->work,name,&index)) return false;
        parser->tail=parser->work->compare && algebra_equal_name(name,pi) ? ALGEBRA_TAIL_PI : ALGEBRA_TAIL_NAME;
        term.exponents[index]=1u;
        term.coefficient=small_number(1);
        out->mentioned|=1u<<index;
    } else {
        const char *start=parser->at;
        while (parser->at<parser->end && algebra_digit(*parser->at)) ++parser->at;
        if (parser->at<parser->end && *parser->at=='.') {
            ++parser->at;
            while (parser->at<parser->end && algebra_digit(*parser->at)) ++parser->at;
        }
        if (parser->at<parser->end && (*parser->at=='e' || *parser->at=='E')) {
            ++parser->at;
            if (parser->at<parser->end && (*parser->at=='+' || *parser->at=='-')) ++parser->at;
            while (parser->at<parser->end && algebra_digit(*parser->at)) ++parser->at;
        }
        NumberStatus status=read_decimal_literal(start,parser->at,&term.coefficient);
        if (status!=NUMBER_OK)
            return algebra_fail(parser->work,status==NUMBER_LIMIT ? algebra_limit : algebra_invalid);
        Rational *value=&term.coefficient;
        size_t words=polynomial_coefficient_words(parser->work);
        if (!reduce(value) || value->numerator.used>words || value->denominator.used>words)
            return algebra_fail(parser->work,algebra_limit);
        parser->tail=ALGEBRA_TAIL_NUMBER;
    }
    return polynomial_insert(parser->work,out,term);
}

static bool parse_polynomial_exponent(AlgebraParser *parser, unsigned depth, unsigned *out,bool *inverse)
{
    if (!algebra_node(parser,depth)) return false;
    if (algebra_take(parser,'(')) {
        return parse_polynomial_exponent(parser,depth+1u,out,inverse) &&
            (algebra_take(parser,')') || algebra_fail(parser->work,algebra_unsupported));
    }
    if (parser->work->domain) {
        *inverse=algebra_take(parser,'-');
        if (!*inverse) (void)algebra_take(parser,'+');
        algebra_skip_space(parser);
    }
    const char *start=parser->at;
    unsigned exponent=0;
    while (parser->at<parser->end && algebra_digit(*parser->at)) {
        exponent=exponent*10u+(unsigned)(*parser->at-'0');
        ++parser->at;
        if (exponent>ALGEBRA_DEGREE || parser->at-start>2) return algebra_fail(parser->work,algebra_limit);
    }
    if (parser->at==start) return algebra_fail(parser->work,algebra_unsupported);
    *out=exponent;
    return true;
}

static bool parse_polynomial_unary(AlgebraParser *parser, unsigned depth, Polynomial *out);

static bool parse_scalar_power(AlgebraParser *parser, unsigned depth, Polynomial *base)
{
    AlgebraWork *work=parser->work;
    Polynomial exponent={0};
    bool ok=parse_polynomial_unary(parser,depth,&exponent);
    if (ok && !exponent.count) {
        ok=base->count ? polynomial_power(work,base,0) : algebra_fail(work,algebra_invalid);
    } else if (ok) {
        const Rational *rhs=&exponent.terms[0].coefficient;
        if (!one(&rhs->denominator)) ok=algebra_fail(work,algebra_invalid);
        else if (rhs->numerator.used!=1u || rhs->numerator.words[0]>SCALAR_EXPONENT)
            ok=algebra_fail(work,algebra_limit);
        else if (!base->count && rhs->negative) ok=algebra_fail(work,algebra_zero_divisor);
        else {
            if (rhs->negative) {
                Rational *value=&base->terms[0].coefficient;
                Natural numerator=value->numerator;
                value->numerator=value->denominator;
                value->denominator=numerator;
            }
            ok=polynomial_power(work,base,rhs->numerator.words[0]);
        }
    }
    polynomial_release(&exponent);
    return ok;
}

static bool parse_polynomial_unary(AlgebraParser *parser, unsigned depth, Polynomial *out)
{
    if (!algebra_node(parser,depth)) return false;
    bool negative=algebra_take(parser,'-');
    if (negative || algebra_take(parser,'+')) {
        if (!parse_polynomial_unary(parser,depth+1u,out)) return false;
        if (negative) polynomial_negate(out);
        return true;
    }
    if (!parse_polynomial_atom(parser,depth+1u,out)) return false;
    algebra_skip_space(parser);
    bool power=parser->end-parser->at>=2 && parser->at[0]=='*' && parser->at[1]=='*';
    if (power) parser->at+=2;
    else power=algebra_take(parser,'^');
    if (!power) return true;
    if (!algebra_node(parser,depth)) return false;
    if (parser->work->scalar) return parse_scalar_power(parser,depth+1u,out);
    unsigned exponent;
    bool inverse=false;
    if (!parse_polynomial_exponent(parser,depth+1u,&exponent,&inverse)) return false;
    if (parser->work->compare && !out->count && !exponent)
        return algebra_fail(parser->work,algebra_invalid);
    parser->tail=ALGEBRA_TAIL_NUMBER;
    if (parser->work->domain) return fraction_power(parser->work,out,exponent,inverse && exponent);
    return polynomial_power(parser->work,out,exponent);
}

static bool scalar_remainder(AlgebraWork *work, Polynomial *left, const Polynomial *right)
{
    if (!right->count) return algebra_fail(work,algebra_zero_divisor);
    const Rational *divisor=&right->terms[0].coefficient;
    if (!one(&divisor->denominator)) return algebra_fail(work,algebra_invalid);
    if (!left->count) return true;
    Rational *value=&left->terms[0].coefficient;
    if (!one(&value->denominator)) return algebra_fail(work,algebra_invalid);
    Natural quotient, remainder;
    if (!algebra_step(work) || !quotient_remainder(&value->numerator,&divisor->numerator,&quotient,&remainder))
        return algebra_fail(work,algebra_limit);
    if (remainder.used) value->numerator=remainder;
    else left->count=0;
    return true;
}

static bool implicit_polynomial_product(const AlgebraParser *parser)
{
    if (!parser->work->compare || parser->at==parser->end) return false;
    unsigned char next=(unsigned char)*parser->at;
    if (next=='(') return parser->tail!=ALGEBRA_TAIL_NAME;
    if (parser->tail==ALGEBRA_TAIL_GROUP && (algebra_digit((char)next) || next=='.')) return true;
    return parser->tail!=ALGEBRA_TAIL_NAME && algebra_name_start(next);
}

static bool parse_polynomial_product(AlgebraParser *parser, unsigned depth, Polynomial *out)
{
    if (!parse_polynomial_unary(parser,depth,out)) return false;
    bool previous_division=false;
    for (;;) {
        algebra_skip_space(parser);
        if (parser->end-parser->at>=2 && parser->at[0]=='*' && parser->at[1]=='*') return true;
        bool remainder=parser->work->scalar && algebra_take(parser,'%');
        bool divide=!remainder && algebra_take(parser,'/');
        if (!remainder && !divide && !algebra_take(parser,'*')) {
            if (!implicit_polynomial_product(parser)) return true;
            if (previous_division) return algebra_fail(parser->work,algebra_unsupported);
        }
        previous_division=divide;
        Polynomial right={0};
        bool ok=algebra_node(parser,depth) && parse_polynomial_unary(parser,depth,&right);
        if (ok) {
            if (remainder) ok=scalar_remainder(parser->work,out,&right);
            else if (parser->work->domain)
                ok=fraction_binary(parser->work,out,&right,divide ? MD_MATH_DIVIDE : MD_MATH_MULTIPLY);
            else if (divide) ok=polynomial_divide(parser->work,out,&right);
            else ok=polynomial_multiply(parser->work,out,&right);
        }
        polynomial_release(&right);
        if (!ok) return false;
    }
}

static bool parse_polynomial_expression(AlgebraParser *parser, unsigned depth, Polynomial *out)
{
    if (!parse_polynomial_product(parser,depth,out)) return false;
    for (;;) {
        bool subtract_right=algebra_take(parser,'-');
        if (!subtract_right && !algebra_take(parser,'+')) return true;
        Polynomial right={0};
        bool ok=algebra_node(parser,depth) && parse_polynomial_product(parser,depth,&right);
        if (ok) {
            if (parser->work->domain)
                ok=fraction_binary(parser->work,out,&right,subtract_right ? MD_MATH_SUBTRACT : MD_MATH_ADD);
            else ok=polynomial_sum(parser->work,out,&right,subtract_right);
        }
        polynomial_release(&right);
        if (!ok) return false;
    }
}

static bool algebra_text_valid(AlgebraWork *work, const char *text, size_t bytes)
{
    if (bytes>ALGEBRA_BYTES) return algebra_fail(work,algebra_limit);
    if (!text || !bytes || !md_utf8_valid(text,bytes)) return algebra_fail(work,algebra_invalid);
    for (size_t i=0;i<bytes;++i) {
        char ch=text[i];
        if (ch=='\0' || ch=='\n' || ch=='\r' || ch==';' || ch=='#' || ch=='\\')
            return algebra_fail(work,algebra_invalid);
    }
    return true;
}

static bool read_polynomial(AlgebraWork *work, const char *text, size_t bytes, Polynomial *out)
{
    if (!algebra_text_valid(work,text,bytes)) return false;
    AlgebraParser parser={.work=work,.at=text,.end=text+bytes};
    if (!parse_polynomial_expression(&parser,0,out)) return false;
    algebra_skip_space(&parser);
    return parser.at==parser.end || algebra_fail(work,algebra_invalid);
}

typedef struct { size_t begin,end,equal,equal_width; } LinearEquationSpan;

static size_t linear_skip_document_space(const char *text,size_t bytes,size_t at)
{
    while (at<bytes) {
        size_t width;
        if (!algebra_space(algebra_character(text+at,&width))) break;
        at+=width;
    }
    return at;
}

static size_t linear_trim_document_end(const char *text,size_t begin,size_t end)
{
    while (end>begin) {
        size_t at=end-1u;
        while (at>begin && (((unsigned char)text[at]&0xc0u)==0x80u)) --at;
        size_t width;
        if (!algebra_space(algebra_character(text+at,&width)) || at+width!=end) break;
        end=at;
    }
    return end;
}

static NumberStatus linear_equation_spans(const char *text,size_t bytes,
                                          LinearEquationSpan spans[LINEAR_ROWS],size_t minimum_rows,
                                          size_t *count)
{
    *count=0;
    size_t start=0;
    for (size_t at=0;at<=bytes;) {
        bool end=at==bytes;
        size_t separator=0;
        if (!end) {
            if (text[at]=='\n' || text[at]=='\r' || text[at]==';') separator=1u;
            else if (bytes-at>=3u && !memcmp(text+at,"；",3u)) separator=3u;
        }
        if (!end && !separator) {++at;continue;}
        size_t begin=linear_skip_document_space(text,at,start);
        size_t finish=linear_trim_document_end(text,begin,at);
        if (begin<finish) {
            size_t equal=finish,equal_width=0;
            for (size_t pos=begin;pos<finish;++pos) {
                size_t width=text[pos]=='=' ? 1u : finish-pos>=3u && !memcmp(text+pos,"＝",3u) ? 3u : 0u;
                if (!width) continue;
                if (equal!=finish) return NUMBER_INVALID;
                equal=pos; equal_width=width; pos+=width-1u;
            }
            if (!equal_width || linear_skip_document_space(text,equal,begin)==equal ||
                linear_skip_document_space(text,finish,equal+equal_width)==finish)
                return NUMBER_INVALID;
            if (*count==LINEAR_ROWS) return NUMBER_LIMIT;
            spans[*count]=(LinearEquationSpan){begin,finish,equal,equal_width};
            ++*count;
        }
        if (end) break;
        at+=separator;
        if (text[at-1u]=='\r' && at<bytes && text[at]=='\n') ++at;
        start=at;
    }
    return *count>=minimum_rows ? NUMBER_OK : NUMBER_INVALID;
}

MdStatus md_math_linear_equations_report(const char *text,size_t bytes,size_t minimum_rows,
                                        MdMathResult *result,
                                        MdWriter *value,MdWriter *evidence)
{
    if (!result || !text || !bytes) return MD_REJECTED;
    MdWriter inline_value={result->value,0,sizeof result->value,true};
    MdWriter inline_evidence={result->evidence,0,sizeof result->evidence,true};
    if (!value) value=&inline_value;
    if (!evidence) evidence=&inline_evidence;
    if (!start_math_report(result,value,evidence)) return MD_REJECTED;
    if (bytes>MD_TEXT_LIMIT || !md_utf8_valid(text,bytes) || memchr(text,'\0',bytes))
        return math_stop(result,"LINEAR_VALUE_INVALID");
    LinearEquationSpan spans[LINEAR_ROWS];
    size_t rows=0;
    NumberStatus parsed=linear_equation_spans(text,bytes,spans,minimum_rows,&rows);
    if (parsed==NUMBER_INVALID) return math_stop(result,"LINEAR_VALUE_INVALID");
    if (parsed!=NUMBER_OK) return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
    size_t row_width=LINEAR_COLUMNS+1u;
    Rational *temporary=calloc(rows*row_width,sizeof *temporary);
    if (!temporary) return MD_ERROR;
    for (size_t i=0;i<rows*row_width;++i) temporary[i]=small_number(0);
    AlgebraWork work={0};
    for (size_t row=0;row<rows;++row) {
        const LinearEquationSpan *span=&spans[row];
        Polynomial left={0},right={0},difference={0};
        size_t left_end=linear_trim_document_end(text,span->begin,span->equal);
        size_t right_begin=linear_skip_document_space(text,span->end,span->equal+span->equal_width);
        bool ok=read_polynomial(&work,text+span->begin,left_end-span->begin,&left) &&
                read_polynomial(&work,text+right_begin,span->end-right_begin,&right);
        if (ok) {
            difference=left;
            left=(Polynomial){0};
            ok=polynomial_sum(&work,&difference,&right,true);
        }
        polynomial_release(&left);
        polynomial_release(&right);
        Rational *coefficients=temporary+row*row_width;
        for (size_t term_index=0;term_index<difference.count && ok;++term_index) {
            const AlgebraTerm *term=&difference.terms[term_index];
            size_t variable=work.name_count,degree=0;
            for (size_t name=0;name<work.name_count;++name) {
                int exponent=term->exponents[name];
                if (exponent<0 || exponent>1) { ok=false; break; }
                if (exponent) { variable=name; ++degree; }
            }
            if (!ok || degree>1u) { ok=false; break; }
            Rational *slot=degree ? &coefficients[variable] : &coefficients[LINEAR_COLUMNS];
            Rational value_to_add=term->coefficient;
            if (!degree && value_to_add.numerator.used) value_to_add.negative=!value_to_add.negative;
            if (!sum(slot,&value_to_add,false)) ok=false;
        }
        polynomial_release(&difference);
        if (!ok) {
            free(temporary);
            if (work.allocation_failed) return MD_ERROR;
            return math_stop(result,work.reason==algebra_limit ? "ARITHMETIC_RESOURCE_LIMIT" : "LINEAR_VALUE_INVALID");
        }
    }
    size_t columns=work.name_count;
    if (!columns) { free(temporary); return math_stop(result,"LINEAR_SHAPE_INVALID"); }
    size_t width=columns+1u+rows;
    Rational *original=calloc(rows*(columns+1u)+rows*width,sizeof *original);
    if (!original) { free(temporary); return MD_ERROR; }
    Rational *matrix=original+rows*(columns+1u);
    for (size_t row=0;row<rows;++row) {
        Rational *equation=original+row*(columns+1u);
        memcpy(equation,temporary+row*row_width,columns*sizeof *equation);
        equation[columns]=temporary[row*row_width+LINEAR_COLUMNS];
        Rational *target=matrix+row*width;
        memcpy(target,equation,(columns+1u)*sizeof *target);
        for (size_t col=0;col<rows;++col) target[columns+1u+col]=small_number(col==row ? 1u : 0u);
    }
    free(temporary);
    char variable_storage[ALGEBRA_VARIABLES][65];
    const char *variables[ALGEBRA_VARIABLES];
    for (size_t i=0;i<columns;++i) {
        memcpy(variable_storage[i],work.names[i].text,work.names[i].bytes);
        variable_storage[i][work.names[i].bytes]='\0';
        variables[i]=variable_storage[i];
    }
    bool written=write_linear(rows,columns,original,matrix,variables,value,evidence);
    free(original);
    if (!written) return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
    result->adopted=true;
    result->reason="EXACT_LINEAR_SYSTEM";
    return MD_OK;
}

static NumberStatus read_constant_expression(const char *text, size_t bytes, Rational *value)
{
    if (bytes>SCALAR_BYTES) return NUMBER_LIMIT;
    AlgebraWork work={.scalar=true};
    Polynomial polynomial={0};
    bool ok=read_polynomial(&work,text,bytes,&polynomial);
    if (ok) *value=polynomial.count ? polynomial.terms[0].coefficient : small_number(0);
    polynomial_release(&polynomial);
    if (ok) return NUMBER_OK;
    return work.allocation_failed || work.reason==algebra_limit ? NUMBER_LIMIT : NUMBER_INVALID;
}

typedef struct { AlgebraName name; Rational value; } AlgebraBinding;

static bool read_algebra_bindings(AlgebraWork *work, const char *text, size_t bytes,
                                  AlgebraBinding bindings[ALGEBRA_VARIABLES], size_t *count)
{
    if (!algebra_text_valid(work,text,bytes)) return false;
    AlgebraParser parser={.work=work,.at=text,.end=text+bytes};
    for (;;) {
        if (*count==ALGEBRA_VARIABLES) return algebra_fail(work,algebra_limit);
        AlgebraBinding *binding=&bindings[*count];
        if (!algebra_read_name(&parser,&binding->name)) return false;
        for (size_t i=0;i<*count;++i) {
            if (algebra_equal_name(bindings[i].name,binding->name))
                return algebra_fail(work,algebra_invalid);
        }
        if (!algebra_take(&parser,'=')) return algebra_fail(work,algebra_invalid);
        algebra_skip_space(&parser);
        const char *start=parser.at;
        const char *end=memchr(start,',',(size_t)(parser.end-start));
        if (!end) end=parser.end;
        const char *tail=start;
        for (const char *at=start;at<end;) {
            size_t width;
            uint32_t code=algebra_character(at,&width);
            at+=width;
            if (!algebra_space(code)) tail=at;
        }
        NumberStatus status=read_value_literal(start,(size_t)(tail-start),&binding->value);
        if (status!=NUMBER_OK)
            return algebra_fail(work,status==NUMBER_LIMIT ? algebra_limit : algebra_invalid);
        if (binding->value.numerator.used>ALGEBRA_COEFFICIENT_WORDS ||
            binding->value.denominator.used>ALGEBRA_COEFFICIENT_WORDS) return algebra_fail(work,algebra_limit);
        ++*count;
        if (end==parser.end) return true;
        parser.at=end+1u;
    }
}

static bool polynomial_transform(AlgebraWork *work, const Polynomial *source, size_t variable,
                                  bool integrate, Polynomial *out)
{
    out->mentioned=source->mentioned | (1u<<variable);
    for (size_t i=0;i<source->count;++i) {
        AlgebraTerm term=source->terms[i];
        unsigned exponent=term.exponents[variable];
        if (integrate) {
            unsigned degree=0;
            for (size_t k=0;k<ALGEBRA_VARIABLES;++k) degree+=term.exponents[k];
            if (degree>=ALGEBRA_DEGREE) return algebra_fail(work,algebra_limit);
            term.exponents[variable]=(signed char)(exponent+1u);
        } else {
            if (!exponent) continue;
            term.exponents[variable]=(signed char)(exponent-1u);
        }
        Rational factor=small_number(integrate ? exponent+1u : exponent);
        if (!algebra_arithmetic(work,&term.coefficient,&factor,integrate ? MD_MATH_DIVIDE : MD_MATH_MULTIPLY,
                                 ALGEBRA_COEFFICIENT_WORDS) || !polynomial_insert(work,out,term)) return false;
    }
    return true;
}

static bool polynomial_equal(const Polynomial *left, const Polynomial *right)
{
    if (left->count!=right->count) return false;
    for (size_t i=0;i<left->count;++i) {
        const AlgebraTerm *a=&left->terms[i], *b=&right->terms[i];
        if (memcmp(a->exponents,b->exponents,sizeof a->exponents)!=0 ||
            !exact_equal(&a->coefficient,&b->coefficient)) return false;
    }
    return true;
}

static bool algebra_comparison_symbols(const AlgebraWork *work,const char *const *symbols,
                                       size_t count)
{
    if (!symbols) return true;
    for (size_t i=0;i<work->name_count;++i) {
        AlgebraName name=work->names[i];
        size_t j=0;
        for (;j<count;++j)
            if (symbols[j] && strlen(symbols[j])==name.bytes &&
                !memcmp(name.text,symbols[j],name.bytes)) break;
        if (j==count) return false;
    }
    return true;
}

bool md_math_equivalent_expressions(const char *left,size_t left_bytes,const char *right,
                                     size_t right_bytes,const char *const *symbols,
                                     size_t symbol_count,bool *same)
{
    if (!same) return false;
    AlgebraWork work={.compare=true};
    Polynomial a={0}, b={0};
    bool comparable=read_polynomial(&work,left,left_bytes,&a) &&
                    read_polynomial(&work,right,right_bytes,&b) &&
                    algebra_comparison_symbols(&work,symbols,symbol_count);
    if (comparable) *same=polynomial_equal(&a,&b);
    polynomial_release(&a);
    polynomial_release(&b);
    return comparable;
}

bool md_math_equivalent_rational_expressions(const char *left,size_t left_bytes,const char *right,
                                             size_t right_bytes,const char *const *symbols,
                                             size_t symbol_count,const char *const *positive,
                                             size_t positive_count,const char *const *positive_factors,
                                             size_t factor_count,bool *same)
{
    if (!same || (positive_count && !positive) || (factor_count && !positive_factors) ||
        positive_count>ALGEBRA_VARIABLES || factor_count>ALGEBRA_VARIABLES) return false;
    AlgebraWork work={.compare=true};
    Polynomial factors[ALGEBRA_VARIABLES]={{0}},a={0},b={0};
    AlgebraDomain domain={positive,positive_count,factor_count,factors};
    bool comparable=true;
    for (size_t i=0;i<factor_count && comparable;++i) {
        const char *factor=positive_factors[i];
        comparable=factor && read_polynomial(&work,factor,strlen(factor),&factors[i]) && factors[i].count;
    }
    work.domain=&domain;
    if (comparable) comparable=read_polynomial(&work,left,left_bytes,&a) &&
                              read_polynomial(&work,right,right_bytes,&b) && !work.reason &&
                              algebra_comparison_symbols(&work,symbols,symbol_count);
    if (comparable) {
        Polynomial *a_denominator=a.denominator,*b_denominator=b.denominator;
        a.denominator=NULL;
        b.denominator=NULL;
        comparable=(!b_denominator || polynomial_multiply(&work,&a,b_denominator)) &&
                   (!a_denominator || polynomial_multiply(&work,&b,a_denominator));
        a.denominator=a_denominator;
        b.denominator=b_denominator;
    }
    if (comparable) *same=polynomial_equal(&a,&b);
    polynomial_release(&a);
    polynomial_release(&b);
    for (size_t i=0;i<factor_count;++i) polynomial_release(&factors[i]);
    return comparable;
}

static int algebra_name_order(AlgebraName a, AlgebraName b)
{
    int prefix=memcmp(a.text,b.text,a.bytes<b.bytes ? a.bytes : b.bytes);
    return prefix ? prefix : (a.bytes>b.bytes)-(a.bytes<b.bytes);
}

static void algebra_sort_names(const AlgebraWork *work, size_t order[ALGEBRA_VARIABLES])
{
    for (size_t i=0;i<work->name_count;++i) {
        size_t at=i;
        while (at && algebra_name_order(work->names[i],work->names[order[at-1u]])<0) {
            order[at]=order[at-1u];
            --at;
        }
        order[at]=i;
    }
}

static bool algebra_term_before(const AlgebraWork *work, const AlgebraTerm *a, const AlgebraTerm *b,
                                 const size_t names[ALGEBRA_VARIABLES])
{
    for (size_t i=0;i<work->name_count;++i) {
        unsigned x=a->exponents[names[i]], y=b->exponents[names[i]];
        if (x!=y) return x>y;
    }
    return false;
}

static void algebra_sort_terms(const AlgebraWork *work, const Polynomial *polynomial,
                                const size_t names[ALGEBRA_VARIABLES], size_t order[ALGEBRA_TERMS])
{
    for (size_t i=0;i<polynomial->count;++i) {
        size_t at=i;
        while (at && algebra_term_before(work,&polynomial->terms[i],&polynomial->terms[order[at-1u]],names)) {
            order[at]=order[at-1u];
            --at;
        }
        order[at]=i;
    }
}

static void algebra_write_unsigned(MdWriter *writer, size_t value)
{
    char text[24];
    int n=snprintf(text,sizeof text,"%zu",value);
    if (n<0 || (size_t)n>=sizeof text) writer->ok=false;
    else md_write(writer,text);
}

static void algebra_report_start(MdWriter *writer, MdAlgebraOperation operation, const AlgebraWork *work,
                                  const size_t order[ALGEBRA_VARIABLES])
{
    static const char *const names[]={"evaluate","simplify","derive","integrate","solve-linear","solve-quadratic"};
    md_write(writer,"{\"演算\":");
    md_quote_n(writer,names[operation],strlen(names[operation]));
    md_write(writer,",\"変数\":[");
    for (size_t i=0;i<work->name_count;++i) {
        AlgebraName name=work->names[order[i]];
        if (i) md_write(writer,",");
        md_quote_n(writer,name.text,name.bytes);
    }
    md_write(writer,"]");
}

static void algebra_term_fields(MdWriter *writer, const AlgebraWork *work, const AlgebraTerm *term,
                                 const size_t order[ALGEBRA_VARIABLES])
{
    md_write(writer,"{\"冪\":{");
    bool first=true;
    for (size_t i=0;i<work->name_count;++i) {
        size_t k=order[i];
        if (!term->exponents[k]) continue;
        AlgebraName name=work->names[k];
        if (!first) md_write(writer,",");
        first=false;
        md_quote_n(writer,name.text,name.bytes);
        md_write(writer,":");
        algebra_write_unsigned(writer,term->exponents[k]);
    }
    md_write(writer,"},\"係数\":");
    write_number(writer,&term->coefficient);
}

static void algebra_write_terms(MdWriter *writer, const AlgebraWork *work, const Polynomial *polynomial,
                                const size_t names[ALGEBRA_VARIABLES])
{
    size_t order[ALGEBRA_TERMS];
    algebra_sort_terms(work,polynomial,names,order);
    md_write(writer,"[");
    for (size_t i=0;i<polynomial->count;++i) {
        if (i) md_write(writer,",");
        algebra_term_fields(writer,work,&polynomial->terms[order[i]],names);
        md_write(writer,"}");
    }
    md_write(writer,"]");
}

static bool algebra_rational_power(AlgebraWork *work, Rational factor, unsigned exponent, Rational *out)
{
    *out=small_number(1);
    while (exponent) {
        if ((exponent&1u) && !algebra_arithmetic(work,out,&factor,MD_MATH_MULTIPLY,ALGEBRA_COEFFICIENT_WORDS))
            return false;
        exponent>>=1;
        if (exponent) {
            /* The multiplies consume their right argument before mutation. */
            Rational previous=factor;
            if (!algebra_arithmetic(work,&factor,&previous,MD_MATH_MULTIPLY,ALGEBRA_COEFFICIENT_WORDS)) return false;
        }
    }
    return true;
}

static bool evaluate_polynomial(AlgebraWork *work, const Polynomial *polynomial,
                                 const char *operand, size_t operand_bytes, const size_t names[ALGEBRA_VARIABLES],
                                 MdWriter *writer, MdWriter *primary)
{
    AlgebraBinding bindings[ALGEBRA_VARIABLES];
    Rational values[ALGEBRA_VARIABLES];
    size_t count=0;
    unsigned bound=0;
    if (!read_algebra_bindings(work,operand,operand_bytes,bindings,&count)) return false;
    md_write(writer,",\"代入\":{");
    for (size_t i=0;i<count;++i) {
        AlgebraBinding *binding=&bindings[i];
        size_t k=algebra_find_name(work,binding->name);
        if (k<work->name_count) {
            bound|=1u<<k;
            values[k]=binding->value;
        }
        if (i) md_write(writer,",");
        md_quote_n(writer,binding->name.text,binding->name.bytes);
        md_write(writer,":");
        write_number(writer,&binding->value);
    }
    if (polynomial->mentioned & ~bound) return algebra_fail(work,"ALGEBRA_BINDINGS_INCOMPLETE");
    md_write(writer,"},\"項\":[");
    Rational total=small_number(0);
    size_t order[ALGEBRA_TERMS];
    algebra_sort_terms(work,polynomial,names,order);
    for (size_t i=0;i<polynomial->count;++i) {
        const AlgebraTerm *term=&polynomial->terms[order[i]];
        Rational monomial=small_number(1);
        for (size_t j=0;j<work->name_count;++j) {
            unsigned exponent=term->exponents[j];
            if (!exponent) continue;
            Rational power;
            if (!algebra_rational_power(work,values[j],exponent,&power) ||
                !algebra_arithmetic(work,&monomial,&power,MD_MATH_MULTIPLY,ALGEBRA_COEFFICIENT_WORDS)) return false;
        }
        Rational contribution=term->coefficient;
        if (!algebra_arithmetic(work,&contribution,&monomial,MD_MATH_MULTIPLY,ALGEBRA_COEFFICIENT_WORDS) ||
            !algebra_arithmetic(work,&total,&contribution,MD_MATH_ADD,ALGEBRA_COEFFICIENT_WORDS)) return false;
        if (i) md_write(writer,",");
        algebra_term_fields(writer,work,term,names);
        md_write(writer,",\"単項値\":");
        write_number(writer,&monomial);
        md_write(writer,",\"寄与\":");
        write_number(writer,&contribution);
        md_write(writer,"}");
    }
    md_write(writer,"],\"検算\":\"各単項の厳密な寄与を加算\"");
    write_number(primary,&total);
    return primary->ok || algebra_fail(work,algebra_limit);
}

static void algebra_rational_text(MdWriter *writer, const Rational *value)
{
    if (!bounded_term(value)) { writer->ok=false; return; }
    char digits_text[NUMBER_DIGITS+1];
    if (value->negative) md_write(writer,"-");
    if (!decimal_text(value->numerator,digits_text,sizeof digits_text)) { writer->ok=false; return; }
    md_write(writer,digits_text);
    if (!one(&value->denominator)) {
        md_write(writer,"/");
        if (!decimal_text(value->denominator,digits_text,sizeof digits_text)) { writer->ok=false; return; }
        md_write(writer,digits_text);
    }
}

static void polynomial_text(MdWriter *writer, const AlgebraWork *work, const Polynomial *polynomial,
                             const size_t names[ALGEBRA_VARIABLES])
{
    if (!polynomial->count) { md_write(writer,"0"); return; }
    size_t order[ALGEBRA_TERMS];
    algebra_sort_terms(work,polynomial,names,order);
    for (size_t i=0;i<polynomial->count;++i) {
        const AlgebraTerm *term=&polynomial->terms[order[i]];
        Rational magnitude=term->coefficient;
        if (i) md_write(writer,magnitude.negative ? " - " : " + ");
        else if (magnitude.negative) md_write(writer,"-");
        magnitude.negative=false;
        bool variables=false;
        for (size_t j=0;j<work->name_count;++j) variables|=term->exponents[names[j]]!=0;
        bool factor=!variables || !one(&magnitude.numerator) || !one(&magnitude.denominator);
        if (factor) algebra_rational_text(writer,&magnitude);
        for (size_t j=0;j<work->name_count;++j) {
            size_t at=names[j];
            unsigned exponent=term->exponents[at];
            if (!exponent) continue;
            if (factor) md_write(writer,"*");
            AlgebraName name=work->names[at];
            if (writer->ok && name.bytes<writer->cap-writer->len) {
                memcpy(writer->buf+writer->len,name.text,name.bytes);
                writer->len+=name.bytes;
                writer->buf[writer->len]='\0';
            } else writer->ok=false;
            if (exponent>1u) { md_write(writer,"**"); algebra_write_unsigned(writer,exponent); }
            factor=true;
        }
    }
}

static bool algebra_verify_text(AlgebraWork *work, const Polynomial *polynomial, const MdWriter *canonical)
{
    AlgebraWork independent=*work;
    independent.nodes=independent.operations=0;
    Polynomial parsed={0};
    bool ok=read_polynomial(&independent,canonical->buf,canonical->len,&parsed) &&
            polynomial_equal(polynomial,&parsed);
    polynomial_release(&parsed);
    if (independent.allocation_failed) work->allocation_failed=true;
    return ok || algebra_fail(work,independent.reason ? independent.reason : "ALGEBRA_VERIFICATION_FAILED");
}

static bool write_symbolic_polynomial(AlgebraWork *work, const Polynomial *input, MdAlgebraOperation operation,
                                      size_t variable, const size_t names[ALGEBRA_VARIABLES],
                                      MdWriter *writer, MdWriter *primary)
{
    Polynomial output={0};
    bool transform=operation!=MD_ALGEBRA_SIMPLIFY, integral=operation==MD_ALGEBRA_INTEGRAL;
    bool ok=!transform || polynomial_transform(work,input,variable,integral,&output);
    const Polynomial *answer=transform ? &output : input;
    if (ok && integral) {
        Polynomial derivative={0};
        ok=polynomial_transform(work,answer,variable,false,&derivative) &&
           (polynomial_equal(input,&derivative) || algebra_fail(work,"ALGEBRA_VERIFICATION_FAILED"));
        polynomial_release(&derivative);
    }
    char inline_text[sizeof ((MdMathResult *)0)->value];
    size_t capacity=primary->cap < ALGEBRA_BYTES+1u ? primary->cap : ALGEBRA_BYTES+1u;
    char *text=inline_text;
    if (ok && capacity>sizeof inline_text) {
        text=malloc(capacity);
        if (!text) {
            work->allocation_failed=true;
            ok=false;
        }
    }
    MdWriter canonical={text,0,capacity,true};
    if (ok) {
        polynomial_text(&canonical,work,answer,names);
        ok=(canonical.ok || algebra_fail(work,algebra_limit)) && algebra_verify_text(work,answer,&canonical);
    }
    if (ok) {
        md_write(primary,"{\"標準式\":");
        md_quote_n(primary,text,canonical.len);
        md_write(primary,"}");
        if (transform) {
            const AlgebraName name=work->names[variable];
            md_write(writer,",\"対象変数\":");
            md_quote_n(writer,name.text,name.bytes);
        }
        md_write(writer,",\"標準式\":");
        md_quote_n(writer,text,canonical.len);
        md_write(writer,",\"入力項\":");
        algebra_write_terms(writer,work,input,names);
        md_write(writer,",\"項\":");
        algebra_write_terms(writer,work,answer,names);
        if (integral) md_write(writer,",\"任意項\":\"対象変数に依存しない任意の項を加えられる\"");
        md_write(writer,integral ? ",\"検算\":\"標準式の再解析と微分による原式の再構成\"" :
                                  ",\"検算\":\"標準式の再解析で項と係数を照合\"");
        ok=primary->ok || algebra_fail(work,algebra_limit);
    }
    if (text!=inline_text) free(text);
    polynomial_release(&output);
    return ok;
}

static bool equation_result(MdWriter *writer, MdWriter *primary, const char *kind,
                             const Rational *coefficients, size_t count)
{
    md_write(primary,"{\"解の種類\":");
    md_quote_n(primary,kind,strlen(kind));
    md_write(primary,"}");
    md_write(writer,",\"解の種類\":");
    md_quote_n(writer,kind,strlen(kind));
    md_write(writer,",\"係数\":");
    write_number_array(writer,coefficients,count);
    return primary->ok;
}

static void write_algebra_solver_number(MdWriter *writer, const char *name, const Rational *value)
{
    if (!writer->ok) return;
    /* 4096-bit solver intermediates use the same exact integer/rational
       fields. Other math consumers retain their existing scalar limits. */
    enum { SOLVER_DIGITS=1234 };
    char numerator[SOLVER_DIGITS+2], denominator[SOLVER_DIGITS+1];
    size_t sign=value->negative ? 1u : 0u;
    if (sign) numerator[0]='-';
    if (value->numerator.used>ALGEBRA_SOLVER_WORDS || value->denominator.used>ALGEBRA_SOLVER_WORDS ||
        !decimal_text(value->numerator,numerator+sign,sizeof numerator-sign) ||
        !decimal_text(value->denominator,denominator,sizeof denominator)) {
        writer->ok=false;
        return;
    }
    md_quote_n(writer,name,strlen(name));
    if (one(&value->denominator)) {
        md_write(writer,":{\"種別\":\"整数\",\"値\":");
        md_quote_n(writer,numerator,strlen(numerator));
    } else {
        md_write(writer,":{\"種別\":\"有理数\",\"分子\":");
        md_quote_n(writer,numerator,strlen(numerator));
        md_write(writer,",\"分母\":");
        md_quote_n(writer,denominator,strlen(denominator));
    }
    md_write(writer,"}");
}

static void write_algebra_rational_root(MdWriter *writer, const Rational *root, unsigned multiplicity)
{
    md_write(writer,"{\"表示\":\"RATIONAL\",");
    write_algebra_solver_number(writer,"値",root);
    md_write(writer,",\"重複度\":");
    algebra_write_unsigned(writer,multiplicity);
    md_write(writer,"}");
}

static bool algebra_solver_calculate(AlgebraWork *work, Rational *value, const Rational *operand,
                                     MdMathOperation operation)
{
    return algebra_arithmetic(work,value,operand,operation,ALGEBRA_SOLVER_WORDS);
}

static Rational algebra_negated(Rational value)
{
    if (value.numerator.used) value.negative=!value.negative;
    return value;
}

static bool algebra_substitute(AlgebraWork *work, const Rational *coefficients, size_t count, const Rational *root)
{
    Rational result=coefficients[0];
    for (size_t i=1;i<count;++i) {
        if (!algebra_solver_calculate(work,&result,root,MD_MATH_MULTIPLY) ||
            !algebra_solver_calculate(work,&result,&coefficients[i],MD_MATH_ADD)) return false;
    }
    return !result.numerator.used || algebra_fail(work,"ALGEBRA_VERIFICATION_FAILED");
}

static bool solve_algebra_linear(AlgebraWork *work, const Rational coefficients[2],
                                 MdWriter *writer, MdWriter *primary)
{
    bool unique=coefficients[0].numerator.used!=0;
    const char *kind=unique ? "UNIQUE_SOLUTION" :
                       coefficients[1].numerator.used ? "NO_SOLUTION" : "ALL_REAL_VALUES";
    if (!equation_result(writer,primary,kind,coefficients,2)) return algebra_fail(work,algebra_limit);
    md_write(writer,",\"解\":[");
    if (unique) {
        Rational root=algebra_negated(coefficients[1]);
        if (!algebra_solver_calculate(work,&root,&coefficients[0],MD_MATH_DIVIDE) ||
            !algebra_substitute(work,coefficients,2,&root)) return false;
        write_algebra_rational_root(writer,&root,1);
    }
    md_write(writer,unique ? "],\"検算\":\"厳密に代入し左右の差が0\"" :
                    "],\"検算\":\"左右の差の一次係数と定数項で分類\"");
    return true;
}

static bool algebra_square_root(AlgebraWork *work, const Natural *value, Natural *root, bool *exact)
{
    /* Consume two bits at a time, maintaining remainder = prefix - root^2. */
    Natural remainder={0};
    *root=(Natural){0};
    for (size_t i=value->used*16u;i;--i) {
        size_t pair=i-1u;
        uint32_t digit=(value->words[pair/16u]>>((pair%16u)*2u))&3u;
        Natural trial=*root;
        if (!algebra_step(work) || !accumulate(&remainder,4,digit) || !accumulate(&trial,4,1))
            return algebra_fail(work,algebra_limit);
        bool greater=compare(&remainder,&trial)>=0;
        if (greater) subtract(&remainder,&trial);
        if (!accumulate(root,2,greater ? 1u : 0u)) return algebra_fail(work,algebra_limit);
    }
    *exact=!remainder.used;
    return true;
}

static void write_algebra_radical_root(MdWriter *writer, const char *kind, const Rational *center,
                                       const Rational *radicand, const Rational *denominator,
                                       bool positive)
{
    md_write(writer,"{\"表示\":");
    md_quote_n(writer,kind,strlen(kind));
    md_write(writer,",");
    write_algebra_solver_number(writer,"分子中心",center);
    md_write(writer,",");
    write_algebra_solver_number(writer,"根号内",radicand);
    md_write(writer,",");
    write_algebra_solver_number(writer,"分母",denominator);
    md_write(writer,positive ? ",\"符号\":1,\"重複度\":1}" : ",\"符号\":-1,\"重複度\":1}");
}

static bool solve_algebra_quadratic(AlgebraWork *work, const Rational coefficients[3],
                                    MdWriter *writer, MdWriter *primary)
{
    const Rational *a=&coefficients[0], *b=&coefficients[1], *c=&coefficients[2];
    if (!a->numerator.used) return algebra_fail(work,algebra_unsupported);
    Rational two=small_number(2), four=small_number(4);
    Rational discriminant=*b, four_ac=*a, denominator=*a;
    Rational center=algebra_negated(*b), root_sum=center, root_product=*c;
    if (!algebra_solver_calculate(work,&discriminant,b,MD_MATH_MULTIPLY) ||
        !algebra_solver_calculate(work,&four_ac,c,MD_MATH_MULTIPLY) ||
        !algebra_solver_calculate(work,&four_ac,&four,MD_MATH_MULTIPLY) ||
        !algebra_solver_calculate(work,&discriminant,&four_ac,MD_MATH_SUBTRACT) ||
        !algebra_solver_calculate(work,&denominator,&two,MD_MATH_MULTIPLY) ||
        !algebra_solver_calculate(work,&root_sum,a,MD_MATH_DIVIDE) ||
        !algebra_solver_calculate(work,&root_product,a,MD_MATH_DIVIDE)) return false;

    bool repeated=!discriminant.numerator.used, complex=discriminant.negative;
    bool square_num=false, square_den=false;
    Rational square_root=small_number(0);
    if (!complex && !repeated &&
        (!algebra_square_root(work,&discriminant.numerator,&square_root.numerator,&square_num) ||
         !algebra_square_root(work,&discriminant.denominator,&square_root.denominator,&square_den))) return false;
    bool rational=repeated || (square_num && square_den);
    const char *kind=repeated ? "REPEATED_REAL_ROOT" : rational ? "TWO_RATIONAL_REAL_ROOTS" :
                       complex ? "TWO_COMPLEX_CONJUGATES" : "TWO_RADICAL_REAL_ROOTS";
    if (!equation_result(writer,primary,kind,coefficients,3)) return algebra_fail(work,algebra_limit);
    md_write(writer,",");
    write_algebra_solver_number(writer,"判別式",&discriminant);
    md_write(writer,",");
    write_algebra_solver_number(writer,"解の和",&root_sum);
    md_write(writer,",");
    write_algebra_solver_number(writer,"解の積",&root_product);
    md_write(writer,",\"解\":[");
    if (rational) {
        Rational roots[2]={center,center};
        unsigned count=repeated ? 1u : 2u;
        for (unsigned i=0;i<count;++i) {
            /* When a is negative the '+' numerator gives the smaller root. */
            MdMathOperation sign=((i!=0u)!=denominator.negative) ? MD_MATH_ADD : MD_MATH_SUBTRACT;
            if ((!repeated && !algebra_solver_calculate(work,&roots[i],&square_root,sign)) ||
                !algebra_solver_calculate(work,&roots[i],&denominator,MD_MATH_DIVIDE) ||
                !algebra_substitute(work,coefficients,3,&roots[i])) return false;
            if (i) md_write(writer,",");
            write_algebra_rational_root(writer,&roots[i],repeated ? 2u : 1u);
        }
        Rational sum_of_roots=roots[0], product_of_roots=roots[0];
        const Rational *other=&roots[count-1u];
        if (!algebra_solver_calculate(work,&sum_of_roots,other,MD_MATH_ADD) ||
            !algebra_solver_calculate(work,&product_of_roots,other,MD_MATH_MULTIPLY)) return false;
        if (!exact_equal(&sum_of_roots,&root_sum) || !exact_equal(&product_of_roots,&root_product))
            return algebra_fail(work,"ALGEBRA_VERIFICATION_FAILED");
        md_write(writer,"],\"検算\":\"厳密な原式代入と解の和・積を照合\"");
    } else {
        Rational radicand=discriminant;
        radicand.negative=false;
        const char *representation=complex ? "COMPLEX" : "RADICAL";
        write_algebra_radical_root(writer,representation,&center,&radicand,&denominator,false);
        md_write(writer,",");
        write_algebra_radical_root(writer,representation,&center,&radicand,&denominator,true);
        md_write(writer,"],\"検算\":\"平方完成で得た厳密な根号表現と解の和・積\"");
    }
    return true;
}

static bool solve_polynomial_equation(AlgebraWork *work, const Polynomial *difference,
                                      MdAlgebraOperation op, MdWriter *writer, MdWriter *primary)
{
    unsigned degree=op==MD_ALGEBRA_QUADRATIC ? 2u : 1u;
    if (work->name_count!=1u) return algebra_fail(work,algebra_unsupported);
    Rational coefficients[3]={small_number(0),small_number(0),small_number(0)};
    for (size_t i=0;i<difference->count;++i) {
        const AlgebraTerm *term=&difference->terms[i];
        unsigned exponent=term->exponents[0];
        if (exponent>degree) return algebra_fail(work,algebra_unsupported);
        coefficients[degree-exponent]=term->coefficient;
    }
    return degree==1 ? solve_algebra_linear(work,coefficients,writer,primary) :
                       solve_algebra_quadratic(work,coefficients,writer,primary);
}

static bool read_algebra_target(AlgebraWork *work, const char *text, size_t bytes, AlgebraName *target)
{
    if (!algebra_text_valid(work,text,bytes)) return false;
    AlgebraParser parser={.work=work,.at=text,.end=text+bytes};
    if (!algebra_read_name(&parser,target)) return false;
    algebra_skip_space(&parser);
    return parser.at==parser.end || algebra_fail(work,algebra_invalid);
}

MdStatus md_math_algebra(MdAlgebraOperation operation, const char *expression, size_t bytes,
                         const char *operand, size_t operand_bytes, MdMathResult *result)
{
    if (!result) return MD_REJECTED;
    MdWriter value = {result->value,0,sizeof result->value,true};
    MdWriter evidence = {result->evidence,0,sizeof result->evidence,true};
    MdStatus status=md_math_algebra_report(operation,expression,bytes,operand,operand_bytes,result,&value,&evidence);
    if (status==MD_OK && result->adopted) {
        MdJson report;
        if (!md_json_parse(&report,result->evidence,evidence.len)) return math_stop(result,algebra_limit);
    }
    return status;
}

MdStatus md_math_algebra_report(MdAlgebraOperation operation, const char *expression, size_t bytes,
                                const char *operand, size_t operand_bytes, MdMathResult *result,
                                MdWriter *value, MdWriter *evidence)
{
    if (!start_math_report(result,value,evidence)) return MD_REJECTED;
    if ((unsigned)operation>MD_ALGEBRA_QUADRATIC) return math_stop(result,algebra_unsupported);
    AlgebraWork work={0};
    Polynomial polynomial={0};
    bool equation=operation==MD_ALGEBRA_LINEAR || operation==MD_ALGEBRA_QUADRATIC;
    bool calculus=operation==MD_ALGEBRA_DERIVATIVE || operation==MD_ALGEBRA_INTEGRAL;
    bool ok=read_polynomial(&work,expression,bytes,&polynomial);
    size_t variable=0;
    if (ok && equation) {
        Polynomial right={0};
        ok=(operand_bytes<=ALGEBRA_BYTES-bytes && bytes+operand_bytes<=ALGEBRA_BYTES-5u) || algebra_fail(&work,algebra_limit);
        ok=ok && read_polynomial(&work,operand,operand_bytes,&right) && polynomial_sum(&work,&polynomial,&right,true);
        polynomial_release(&right);
    } else if (ok && (calculus || (operation==MD_ALGEBRA_SIMPLIFY && operand_bytes))) {
        AlgebraName target;
        ok=read_algebra_target(&work,operand,operand_bytes,&target) &&
           (!calculus || algebra_symbol(&work,target,&variable));
    }
    if (ok) {
        size_t names[ALGEBRA_VARIABLES];
        algebra_sort_names(&work,names);
        algebra_report_start(evidence,operation,&work,names);
        if (equation) ok=solve_polynomial_equation(&work,&polynomial,operation,evidence,value);
        else if (operation==MD_ALGEBRA_EVALUATE)
            ok=evaluate_polynomial(&work,&polynomial,operand,operand_bytes,names,evidence,value);
        else ok=write_symbolic_polynomial(&work,&polynomial,operation,variable,names,evidence,value);
        md_write(evidence,",\"操作回数\":");
        algebra_write_unsigned(evidence,work.operations);
        md_write(evidence,"}");
        if (ok && (!value->ok || !evidence->ok))
            ok=algebra_fail(&work,algebra_limit);
    }
    polynomial_release(&polynomial);
    if (!ok) {
        MdStatus stopped=math_stop(result,work.reason ? work.reason : algebra_limit);
        return work.allocation_failed ? MD_ERROR : stopped;
    }
    result->adopted=true;
    result->reason="EXACT_ALGEBRA_RESULT";
    return MD_OK;
}
