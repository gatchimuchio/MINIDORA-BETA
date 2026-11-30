#include "special_math.h"
#include "grounding.h"

#include <stdio.h>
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

static bool divide_exact(Natural *value, const Natural *divisor)
{
    Natural remainder = {0}, quotient = {0};
    quotient.used = value->used;
    for (size_t i = 32u*value->used; i; --i) {
        size_t bit = i-1u, word = bit/32u, offset = bit%32u;
        if (!accumulate(&remainder,2,(value->words[word] >> offset) & 1u)) return false;
        if (compare(&remainder,divisor) >= 0) {
            subtract(&remainder,divisor);
            quotient.words[word] |= UINT32_C(1) << offset;
        }
    }
    if (remainder.used) return false;
    trim(&quotient);
    *value = quotient;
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
    if (computed) {
        switch (operation) {
        case MD_MATH_ADD: computed = sum(&value,&terms[1],false); break;
        case MD_MATH_SUBTRACT: computed = sum(&value,&terms[1],true); break;
        case MD_MATH_MULTIPLY: computed = scale(&value,&terms[1],false); break;
        case MD_MATH_DIVIDE: computed = scale(&value,&terms[1],true); break;
        case MD_MATH_MEAN: {
            for (size_t i = 1; i < count && computed; ++i) computed = sum(&value,&terms[i],false);
            Rational divisor = {.numerator={{(uint32_t)count},1},.denominator={{1},1}};
            computed = computed && scale(&value,&divisor,true);
            break;
        }
        }
    }
    result->adopted = computed && number_json(&value,result->value,sizeof result->value);
    result->reason = result->adopted ? "EXACT_RATIONAL_RESULT" : "ARITHMETIC_RESOURCE_LIMIT";
    return MD_OK;
}
