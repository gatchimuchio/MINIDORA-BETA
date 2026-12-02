#include "special_math.h"
#include "grounding.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TERM_WORDS = 64, NUMBER_WORDS = 2*TERM_WORDS+1, NUMBER_DIGITS = 617, UNIT_STEPS = 8 };

typedef struct {
    uint32_t words[NUMBER_WORDS];
    size_t used;
} Natural;

typedef struct {
    Natural numerator, denominator;
    bool negative;
} Rational;

typedef enum { NUMBER_OK, NUMBER_INVALID, NUMBER_LIMIT } NumberStatus;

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

static bool accumulate(Natural *value, uint32_t base, uint32_t addend)
{
    uint64_t carry = addend;
    for (size_t i = 0; i < value->used; ++i) {
        carry += (uint64_t)value->words[i] * base;
        value->words[i] = (uint32_t)carry;
        carry >>= 32;
    }
    if (carry) {
        if (value->used == NUMBER_WORDS) return false;
        value->words[value->used++] = (uint32_t)carry;
    }
    return true;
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

static bool add(Natural *a, const Natural *b)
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
    if (count == NUMBER_WORDS) return false;
    a->words[a->used++] = (uint32_t)carry;
    return true;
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
        if (!accumulate(&a,2,0)) return false;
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
        if (!accumulate(remainder,2,(value->words[word]>>offset)&1u)) return false;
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

static bool bounded_term(const Rational *value)
{
    return value->numerator.used <= TERM_WORDS && value->denominator.used <= TERM_WORDS;
}

static bool multiply(Natural *value, const Natural *factor)
{
    Natural product = {0};
    if (!value->used || !factor->used) {
        *value = product;
        return true;
    }
    size_t words = value->used+factor->used;
    if (words > NUMBER_WORDS+1u) return false;
    for (size_t i = 0; i < value->used; ++i) {
        uint64_t carry = 0;
        for (size_t j = 0; j < factor->used; ++j) {
            carry += (uint64_t)value->words[i]*factor->words[j]+product.words[i+j];
            product.words[i+j] = (uint32_t)carry;
            carry >>= 32;
        }
        if (carry) {
            if (i+factor->used == NUMBER_WORDS) return false;
            product.words[i+factor->used] = (uint32_t)carry;
        }
    }
    product.used = words < NUMBER_WORDS ? words : NUMBER_WORDS;
    trim(&product);
    *value = product;
    return true;
}

static void decimal_text(Natural value, char out[NUMBER_DIGITS+1])
{
    char digits[NUMBER_DIGITS];
    size_t count = 0;
    do {
        uint64_t remainder = 0;
        for (size_t i = value.used; i; --i) {
            remainder = (remainder << 32) | value.words[i-1u];
            value.words[i-1u] = (uint32_t)(remainder/10u);
            remainder %= 10u;
        }
        digits[count++] = (char)('0'+remainder);
        trim(&value);
    } while (value.used);
    for (size_t i = 0; i < count; ++i) out[i] = digits[count-i-1u];
    out[count] = '\0';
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

static bool number_json(const Rational *value, char *out, size_t capacity)
{
    if (!bounded_term(value)) return false;
    char numerator[NUMBER_DIGITS+2], denominator[NUMBER_DIGITS+1];
    if (value->negative) numerator[0] = '-';
    decimal_text(value->numerator,numerator+(value->negative ? 1u : 0u));
    decimal_text(value->denominator,denominator);
    int n = one(&value->denominator) ?
        snprintf(out,capacity,"{\"種別\":\"整数\",\"値\":\"%s\"}",numerator) :
        snprintf(out,capacity,"{\"種別\":\"有理数\",\"分子\":\"%s\",\"分母\":\"%s\"}",numerator,denominator);
    return n > 0 && (size_t)n < capacity;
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

static bool sum(Rational *value, const Rational *term, bool subtract_term)
{
    Natural left = value->numerator, right = term->numerator;
    Natural left_factor = term->denominator, right_factor = value->denominator;
    if (!cancel(&left_factor,&right_factor) ||
        !multiply(&left,&left_factor) || !multiply(&right,&right_factor)) return false;
    bool right_negative = term->negative != subtract_term;
    if (value->negative == right_negative) {
        if (!add(&left,&right)) return false;
    } else if (compare(&left,&right) >= 0) subtract(&left,&right);
    else {
        subtract(&right,&left);
        left = right;
        value->negative = right_negative;
    }
    value->numerator = left;
    return multiply(&value->denominator,&left_factor) && reduce(value);
}

static bool scale(Rational *value, const Rational *term, bool divide_term)
{
    Natural numerator = divide_term ? term->denominator : term->numerator;
    Natural denominator = divide_term ? term->numerator : term->denominator;
    if (!value->numerator.used || !numerator.used) {
        *value = (Rational){.denominator={{1},1}};
        return true;
    }
    value->negative = value->negative != term->negative;
    return cancel(&value->numerator,&denominator) && cancel(&numerator,&value->denominator) &&
           multiply(&value->numerator,&numerator) && multiply(&value->denominator,&denominator);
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
static int rational_order(const void *first, const void *second)
{
    const Rational *a = first, *b = second;
    if (a->negative != b->negative) return a->negative ? -1 : 1;
    if (compare(&a->denominator,&b->denominator) == 0) {
        int order = compare(&a->numerator,&b->numerator);
        return a->negative ? -order : order;
    }
    Natural left = a->numerator, right = b->numerator;
    (void)multiply(&left,&b->denominator);
    (void)multiply(&right,&a->denominator);
    int order = compare(&left,&right);
    return a->negative ? -order : order;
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
static NumberStatus read_decimal_literal(const char *start, const char *end, Rational *value)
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
        while (start < end) {
            exponent = exponent*10+(*start++-'0');
            if (exponent > 4096) return NUMBER_LIMIT;
        }
        if (negative_exponent) exponent = -exponent;
    }
    if (start != end) return NUMBER_INVALID;
    int decimal_places = (int)fractional-exponent;
    while (mantissa_end > mantissa && (mantissa_end[-1] == '.' || mantissa_end[-1] == '0')) {
        if (*--mantissa_end != '.') --decimal_places;
    }
    for (const char *digit = mantissa; digit < mantissa_end; ++digit)
        if (*digit != '.' && !accumulate(&value->numerator,10,(uint32_t)(*digit-'0'))) return NUMBER_LIMIT;
    if (!value->numerator.used) {
        value->negative = false;
        return NUMBER_OK;
    }
    Natural *shifted = decimal_places > 0 ? &value->denominator : &value->numerator;
    size_t places = (size_t)(decimal_places > 0 ? decimal_places : -decimal_places);
    for (size_t i = 0; i < places; ++i)
        if (!accumulate(shifted,10,0)) return NUMBER_LIMIT;
    return NUMBER_OK;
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
} JsonValues;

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
    NumberStatus status = item->kind == MD_JSON_NUMBER ?
                          read_value_literal(item->text,item->text_len,value) :
                          read_number(values->json,node,value);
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

static bool write_statistics(MdWriter *writer, size_t count, Rational *values)
{
    Rational total = small_number(0), squares = small_number(0);
    Rational divisor = small_number((uint32_t)count);
    for (size_t i = 0; i < count; ++i)
        if (!sum(&total,&values[i],false)) return false;
    Rational mean = total;
    if (!scale(&mean,&divisor,true)) return false;
    for (size_t i = 0; i < count; ++i) {
        Rational difference = values[i];
        if (!sum(&difference,&mean,true) || !scale(&difference,&difference,false) ||
            !sum(&squares,&difference,false)) return false;
    }
    qsort(values,count,sizeof *values,rational_order);
    Rational median = values[count/2u];
    if (count%2u == 0) {
        Rational two = small_number(2);
        if (!sum(&median,&values[count/2u-1u],false) || !scale(&median,&two,true)) return false;
    }
    Rational population = squares;
    if (!scale(&population,&divisor,true)) return false;
    if (count > 1u) {
        Rational sample_divisor = small_number((uint32_t)(count-1u));
        if (!scale(&squares,&sample_divisor,true)) return false;
    }
    char text[32];
    (void)snprintf(text,sizeof text,"{\"件数\":%u,",(unsigned)count);
    md_write(writer,text);
    write_number_field(writer,"合計",&total);
    md_write(writer,",");
    write_number_field(writer,"平均",&mean);
    md_write(writer,",");
    write_number_field(writer,"中央値",&median);
    md_write(writer,",");
    write_number_field(writer,"最小",&values[0]);
    md_write(writer,",");
    write_number_field(writer,"最大",&values[count-1u]);
    md_write(writer,",");
    write_number_field(writer,"母分散",&population);
    md_write(writer,",\"標本分散\":");
    if (count > 1u) write_number(writer,&squares);
    else md_write(writer,"null");
    md_write(writer,"}");
    return writer->ok;
}

static MdStatus calculate_statistics(size_t count, ReadTerm read, void *context, MdMathResult *result)
{
    *result = (MdMathResult){0};
    if (!count) return math_stop(result,"STATISTICS_EMPTY");
    if (count > STATISTICS_VALUE_LIMIT) return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
    Rational *values = calloc(count,sizeof *values);
    if (!values) return MD_ERROR;
    NumberStatus status = read_terms(count,read,context,values);
    MdWriter writer = {result->value,0,sizeof result->value,true};
    bool computed = status == NUMBER_OK && write_statistics(&writer,count,values);
    free(values);
    if (status == NUMBER_INVALID) return math_stop(result,"STATISTICS_VALUE_INVALID");
    if (!computed) return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
    memcpy(result->evidence,"[]",3);
    result->adopted = true;
    result->reason = "EXACT_DESCRIPTIVE_STATISTICS";
    return MD_OK;
}

MdStatus md_math_statistics(size_t count, MdMathReadValue read, void *context, MdMathResult *result)
{
    if (!read || !result) return MD_REJECTED;
    TextValues values = {read,context};
    return calculate_statistics(count,read_text_term,&values,result);
}

MdStatus md_math_statistics_json(const MdJson *request, int values, MdMathResult *result)
{
    if (!result || !array_node(request,values)) return MD_REJECTED;
    JsonValues input = {request,request->nodes[values].child};
    return calculate_statistics(array_count(request,values),read_json_term,&input,result);
}

static NumberStatus read_array(const MdJson *request, int array, size_t count, Rational *values)
{
    if (!count) return NUMBER_OK;
    JsonValues input = {request,request->nodes[array].child};
    return read_terms(count,read_json_term,&input,values);
}

static bool write_distribution(size_t count, const Rational *weights, const Rational *outcomes,
                               const Rational *event, size_t event_count, const Rational *total,
                               MdMathResult *result)
{
    MdWriter writer = {result->value,0,sizeof result->value,true};
    MdWriter evidence = {result->evidence,0,sizeof result->evidence,true};
    Rational expectation = small_number(0), variance = small_number(0);
    Rational probability_sum = small_number(0), event_probability = small_number(0);
    char prefix[32];
    (void)snprintf(prefix,sizeof prefix,"{\"件数\":%u,",(unsigned)count);
    md_write(&writer,prefix);
    write_number_field(&writer,"重みの合計",total);
    if (!outcomes) md_write(&writer,",\"確率列\":[");
    md_write(&evidence,"[");
    for (size_t i = 0; i < count; ++i) {
        Rational probability = weights[i];
        if (!scale(&probability,total,true) || !sum(&probability_sum,&probability,false)) return false;
        if (!outcomes) {
            if (i) md_write(&writer,",");
            write_number(&writer,&probability);
        } else if (!event) {
            Rational expected = outcomes[i];
            if (!scale(&expected,&probability,false) || !sum(&expectation,&expected,false)) return false;
        }
        if (!writer.ok) return false;
    }
    if (!outcomes) md_write(&writer,"]");
    if (outcomes) {
        for (size_t i = 0; i < count; ++i) {
            Rational probability = weights[i];
            if (!scale(&probability,total,true)) return false;
            md_write(&evidence,i ? ",{":"{");
            write_number_field(&evidence,"値",&outcomes[i]);
            md_write(&evidence,",");
            write_number_field(&evidence,"重み",&weights[i]);
            md_write(&evidence,",");
            write_number_field(&evidence,"確率",&probability);
            if (event) {
                bool member = bsearch(&outcomes[i],event,event_count,sizeof *event,rational_order) != NULL;
                Rational contribution = member ? probability : small_number(0);
                if (!sum(&event_probability,&contribution,false)) return false;
                md_write(&evidence,member ? ",\"事象に属する\":true,":",\"事象に属する\":false,");
                write_number_field(&evidence,"事象確率への寄与",&contribution);
            } else {
                Rational expected = outcomes[i], squared = outcomes[i];
                if (!scale(&expected,&probability,false) || !sum(&squared,&expectation,true) ||
                    !scale(&squared,&squared,false) || !scale(&squared,&probability,false) ||
                    !sum(&variance,&squared,false)) return false;
                md_write(&evidence,",");
                write_number_field(&evidence,"期待値への寄与",&expected);
                md_write(&evidence,",");
                write_number_field(&evidence,"分散への寄与",&squared);
            }
            md_write(&evidence,"}");
            if (!evidence.ok) return false;
        }
        md_write(&writer,",");
        if (event) write_number_field(&writer,"事象確率",&event_probability);
        else {
            write_number_field(&writer,"期待値",&expectation);
            md_write(&writer,",");
            write_number_field(&writer,"分散",&variance);
        }
    }
    md_write(&writer,",");
    write_number_field(&writer,"確率の合計",&probability_sum);
    md_write(&writer,"}");
    md_write(&evidence,"]");
    return writer.ok && evidence.ok && one(&probability_sum.numerator) && one(&probability_sum.denominator);
}

MdStatus md_math_distribution(const MdJson *request, int weights, int outcomes, int event,
                              MdMathResult *result)
{
    if (!result || !array_node(request,weights) ||
        (outcomes != -1 && !array_node(request,outcomes)) ||
        (event != -1 && (outcomes == -1 || !array_node(request,event)))) return MD_REJECTED;
    *result = (MdMathResult){0};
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
    NumberStatus w = read_array(request,weights,count,values);
    NumberStatus o = read_array(request,outcomes,outcome_count,outcome_values);
    NumberStatus e = read_array(request,event,event_count,event_values);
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
        if (!write_distribution(count,values,outcome_values,event_values,event_count,&total,result))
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
                         MdMathResult *result)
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
    MdWriter writer = {result->value,0,sizeof result->value,true};
    MdWriter evidence = {result->evidence,0,sizeof result->evidence,true};
    char text[64];
    const char *classification = inconsistent ? "矛盾" : unique ? "一意" : "パラメータ付き";
    (void)snprintf(text,sizeof text,"{\"階数\":%u,\"拡大階数\":%u,\"解の種類\":",(unsigned)rank,
                   (unsigned)(rank+(inconsistent ? 1u : 0u)));
    md_write(&writer,text);
    md_quote_n(&writer,classification,strlen(classification));
    md_write(&writer,",\"解\":");
    if (inconsistent) md_write(&writer,"null");
    else {
        Rational solution[LINEAR_COLUMNS];
        for (size_t col = 0; col < columns; ++col) solution[col] = zero;
        for (size_t row = 0; row < rank; ++row) solution[pivot_columns[row]] = matrix[row*width+columns];
        if (!verify_solution(original,rows,columns,solution,false)) return false;
        write_number_array(&writer,solution,columns);
        if (!unique) {
            md_write(&writer,",\"自由変数\":[");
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
                if (free_variables++) md_write(&writer,",");
                (void)snprintf(text,sizeof text,"{\"列\":%u,\"基底\":",(unsigned)(col+1u));
                md_write(&writer,text);
                write_number_array(&writer,solution,columns);
                md_write(&writer,"}");
            }
            md_write(&writer,"]");
        }
    }
    md_write(&writer,",\"検算済み\":true}");
    md_write(&evidence,"[");
    for (size_t row = 0; row < rows && evidence.ok; ++row) {
        const Rational *equation = matrix+row*width;
        md_write(&evidence,row ? ",{\"原式\":" : "{\"原式\":");
        write_number_array(&evidence,original+row*(columns+1u),columns+1u);
        md_write(&evidence,",\"簡約式\":");
        write_number_array(&evidence,equation,columns+1u);
        md_write(&evidence,",\"元行係数\":");
        write_number_array(&evidence,equation+columns+1u,rows);
        if (row == contradictory) md_write(&evidence,",\"矛盾の根拠\":true");
        md_write(&evidence,"}");
    }
    md_write(&evidence,"]");
    return writer.ok && evidence.ok;
}

MdStatus md_math_linear_system(const MdJson *request, int coefficients, int constants,
                               MdMathResult *result)
{
    if (!result || !array_node(request,coefficients) || !array_node(request,constants)) return MD_REJECTED;
    *result = (MdMathResult){0};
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
    JsonValues right = {request,request->nodes[constants].child};
    const char *reason = NULL;
    for (size_t row = 0; row < rows; ++row) {
        if (!array_node(request,first) || array_count(request,first) != columns) {
            reason = "LINEAR_SHAPE_INVALID";
            break;
        }
        Rational *equation = original+row*(columns+1u);
        NumberStatus left_status = read_array(request,first,columns,equation);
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
    if (!reason && !write_linear(rows,columns,original,matrix,result)) reason = "ARITHMETIC_RESOURCE_LIMIT";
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
        NumberStatus status = read_number(request,n,&terms[count++]);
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

MdStatus md_math_mean_values(size_t count,MdMathReadValue read,void *context,MdMathResult *result)
{
    if (!read || !result) return MD_REJECTED;
    *result = (MdMathResult){0};
    if (!count) return math_stop(result,"STATISTICS_EMPTY");
    if (count > STATISTICS_VALUE_LIMIT) return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
    TextValues source = {read,context};
    Rational mean = small_number(0);
    for (size_t i=0;i<count;++i) {
        Rational value;
        NumberStatus status = read_text_term(&source,i,&value);
        if (status == NUMBER_INVALID) return math_stop(result,"STATISTICS_VALUE_INVALID");
        if (status != NUMBER_OK || !sum(&mean,&value,false))
            return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
    }
    Rational divisor = small_number((uint32_t)count);
    if (!scale(&mean,&divisor,true) || !number_json(&mean,result->value,sizeof result->value))
        return math_stop(result,"ARITHMETIC_RESOURCE_LIMIT");
    memcpy(result->evidence,"[]",3);
    result->adopted = true;
    result->reason = "EXACT_RATIONAL_RESULT";
    return MD_OK;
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
