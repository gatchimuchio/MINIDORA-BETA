#include "special_json_diff.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    JSON_DIFF_NODE_LIMIT = 32768, JSON_DIFF_DEPTH_LIMIT = 64,
    JSON_DIFF_COUNT_LIMIT = 4096, JSON_DIFF_RECORD_COST = 512,
    JSON_NUMBER_TEXT_LIMIT = 1024, JSON_EXPONENT_LIMIT = 1024, JSON_EXPONENT_DIGITS = 4,
    JSON_RATIONAL_BITS = 4096, JSON_RATIONAL_WORDS = JSON_RATIONAL_BITS / 32,
    /* 2^4096 has 1234 decimal digits. */
    JSON_LIMIT_DECIMAL_DIGITS = 1234,
    JSON_MAX_DENOMINATOR_POWER = JSON_NUMBER_TEXT_LIMIT + JSON_EXPONENT_LIMIT
};

typedef struct {
    const char *first, *end;
    size_t digits;
    int scale;
    bool negative;
} Decimal;

typedef struct { uint32_t words[JSON_RATIONAL_WORDS]; size_t count; } Magnitude;
typedef struct {
    Magnitude power;
    uint16_t bits[JSON_MAX_DENOMINATOR_POWER+1u];
    size_t exponent;
} PowerFiveCache;

static bool multiply_add(Magnitude *value, uint32_t factor, uint32_t add)
{
    uint64_t carry = add;
    for (size_t i=0;i<value->count;++i) {
        carry += (uint64_t)value->words[i]*factor;
        value->words[i] = (uint32_t)carry;
        carry >>= 32u;
    }
    if (carry) {
        if (value->count == JSON_RATIONAL_WORDS) return false;
        value->words[value->count++] = (uint32_t)carry;
    }
    return true;
}

static uint32_t divide_small(Magnitude *value, uint32_t divisor)
{
    uint64_t remainder = 0;
    for (size_t i=value->count;i>0;--i) {
        uint64_t part = (remainder << 32u) | value->words[i-1u];
        value->words[i-1u] = (uint32_t)(part/divisor);
        remainder = part%divisor;
    }
    if (value->count && !value->words[value->count-1u]) --value->count;
    return (uint32_t)remainder;
}

static size_t magnitude_bits(const Magnitude *value)
{
    if (!value->count) return 0;
    size_t bits = (value->count-1u)*32u;
    for (uint32_t top=value->words[value->count-1u];top;top>>=1u) ++bits;
    return bits;
}

static size_t count_twos(const Magnitude *value)
{
    size_t bits = 0;
    for (size_t i=0;i<value->count;++i) {
        uint32_t word = value->words[i];
        if (!word) { bits += 32u; continue; }
        while ((word & 1u) == 0) { word >>= 1u; ++bits; }
        break;
    }
    return bits;
}

static size_t power_five_bits(PowerFiveCache *cache, size_t exponent)
{
    if (!cache->bits[0]) {
        cache->power.words[0] = 1u;
        cache->power.count = 1u;
        cache->bits[0] = 1u;
    }
    while (cache->exponent < exponent) {
        size_t bits = JSON_RATIONAL_BITS+1u;
        if (cache->bits[cache->exponent] <= JSON_RATIONAL_BITS && multiply_add(&cache->power,5u,0))
            bits = magnitude_bits(&cache->power);
        cache->bits[++cache->exponent] = (uint16_t)bits;
    }
    return cache->bits[exponent];
}

static bool decimal_magnitude(const Decimal *number, Magnitude *value)
{
    for (const char *at=number->first;at<number->end;++at) {
        if (*at != '.' && !multiply_add(value,10u,(uint32_t)(*at-'0'))) return false;
    }
    return true;
}

static bool rational_in_range(const Decimal *number, PowerFiveCache *cache)
{
    if (!number->digits) return true;
    if (number->scale >= 0) {
        size_t places = (size_t)number->scale;
        size_t digits = number->digits+places;
        if (digits != JSON_LIMIT_DECIMAL_DIGITS) return digits < JSON_LIMIT_DECIMAL_DIGITS;
        Magnitude value = {0};
        if (!decimal_magnitude(number,&value)) return false;
        for (size_t i=0;i<places;++i) {
            if (!multiply_add(&value,10u,0)) return false;
        }
        return true;
    }

    size_t places = (size_t)(-number->scale);
    if (places < JSON_LIMIT_DECIMAL_DIGITS) return true;
    /* A canonical coefficient has no trailing zero, so it can cancel powers
       of 2 or powers of 5 from 10^places, never both. The reduced numerator
       has at most 1024 decimal digits and already fits. */
    unsigned last = (unsigned)(number->end[-1]-'0');
    if (last%2u && last != 5u) return false;
    Magnitude value = {0};
    if (!decimal_magnitude(number,&value)) return false;
    size_t twos = places, fives = places;
    if (last%2u == 0) {
        size_t cancelled = count_twos(&value);
        twos -= cancelled < twos ? cancelled : twos;
    } else {
        while (fives && !divide_small(&value,5u)) --fives;
    }
    return power_five_bits(cache,fives)+twos <= JSON_RATIONAL_BITS;
}

/* The shared parser has already validated JSON numeric syntax. Retain the
   significant digit view and power of ten without expanding the value. */
static MdJsonDiffStatus decimal_key(const MdJsonNode *node, PowerFiveCache *cache, Decimal *out)
{
    if (node->text_len > JSON_NUMBER_TEXT_LIMIT) return MD_JSON_DIFF_SCALAR_LIMIT;
    const char *at = node->text, *end = at+node->text_len;
    Decimal number = {.negative=*at=='-'};
    if (number.negative) ++at;
    bool fraction = false;
    size_t digits = 0, fractional = 0, first = 0, last = 0;
    for (;at<end && *at!='e' && *at!='E';++at) {
        if (*at == '.') { fraction = true; continue; }
        if (fraction) ++fractional;
        if (*at != '0') {
            if (!number.first) { number.first = at; first = digits; }
            number.end = at+1u;
            last = digits;
        }
        ++digits;
    }
    int exponent = 0;
    if (at<end) {
        ++at;
        bool negative = *at=='-';
        if (*at=='+' || *at=='-') ++at;
        if ((size_t)(end-at) > JSON_EXPONENT_DIGITS) return MD_JSON_DIFF_EXPONENT_LIMIT;
        for (;at<end;++at) exponent = exponent*10+(*at-'0');
        if (exponent > JSON_EXPONENT_LIMIT) return MD_JSON_DIFF_EXPONENT_LIMIT;
        if (negative) exponent = -exponent;
    }
    if (number.first) {
        number.digits = last-first+1u;
        number.scale = exponent - (int)fractional + (int)(digits-last-1u);
        if (!rational_in_range(&number,cache)) return MD_JSON_DIFF_NUMBER_LIMIT;
    } else number.negative = false;
    *out = number;
    return MD_JSON_DIFF_OK;
}

static bool same_decimal(const Decimal *left, const Decimal *right)
{
    if (left->negative != right->negative || left->scale != right->scale || left->digits != right->digits)
        return false;
    const char *l = left->first, *r = right->first;
    for (size_t i=0;i<left->digits;++i) {
        if (*l == '.') ++l;
        if (*r == '.') ++r;
        if (*l++ != *r++) return false;
    }
    return true;
}

typedef struct {
    const MdJsonStorage *json;
    MdJsonDiffVisit visit;
    void *visit_context;
    const MdJsonNode **ordered;
    size_t ordered_count, origin, fault, count, report_cost;
    char *pointer;
    size_t pointer_bytes, pointer_cap;
    PowerFiveCache power_five;
} Comparison;

static MdJsonSpan span_of(const Comparison *comparison, const MdJsonNode *node)
{
    MdJsonSpan span = comparison->json->spans[node-comparison->json->nodes];
    return (MdJsonSpan){span.begin+comparison->origin,span.end+comparison->origin};
}

static MdJsonDiffStatus emit_change(Comparison *comparison, const MdJsonNode *left, const MdJsonNode *right)
{
    comparison->fault = span_of(comparison,left ? left : right).begin;
    if (comparison->count == JSON_DIFF_COUNT_LIMIT) return MD_JSON_DIFF_DIFFERENCE_LIMIT;
    size_t cost = JSON_DIFF_RECORD_COST+comparison->pointer_bytes;
    if (cost > MD_JSON_DIFF_REPORT_LIMIT-comparison->report_cost) return MD_JSON_DIFF_OUTPUT_LIMIT;
    if (comparison->visit) {
        MdJsonChange change = {
            .kind=left ? (right ? MD_JSON_CHANGE_CHANGED : MD_JSON_CHANGE_REMOVED) : MD_JSON_CHANGE_ADDED,
            .pointer=comparison->pointer ? comparison->pointer : "",.pointer_bytes=comparison->pointer_bytes,
            .has_left=left!=NULL,.has_right=right!=NULL
        };
        if (left) change.left = span_of(comparison,left);
        if (right) change.right = span_of(comparison,right);
        MdJsonDiffStatus status = comparison->visit(comparison->visit_context,&change);
        if (status != MD_JSON_DIFF_OK) return status;
    }
    comparison->report_cost += cost;
    ++comparison->count;
    return MD_JSON_DIFF_OK;
}

static MdJsonDiffStatus append_pointer(Comparison *comparison, const char *key, size_t bytes)
{
    const size_t path_limit = 2u*MD_JSON_DIFF_SOURCE_LIMIT+1u;
    size_t needed = comparison->pointer_bytes+bytes+2u;
    for (size_t i=0;i<bytes;++i)
        if (key[i]=='~' || key[i]=='/') ++needed;
    if (needed > path_limit) return MD_JSON_DIFF_OUTPUT_LIMIT;
    if (needed > comparison->pointer_cap) {
        size_t capacity = comparison->pointer_cap ? comparison->pointer_cap*2u : 64u;
        if (capacity > path_limit) capacity = path_limit;
        if (capacity < needed) capacity = needed;
        char *grown = realloc(comparison->pointer,capacity);
        if (!grown) return MD_JSON_DIFF_NO_MEMORY;
        comparison->pointer = grown;
        comparison->pointer_cap = capacity;
    }
    char *path = comparison->pointer+comparison->pointer_bytes;
    *path++ = '/';
    for (size_t i=0;i<bytes;++i) {
        char byte = key[i];
        if (byte=='~' || byte=='/') {
            *path++ = '~';
            byte = byte=='~' ? '0' : '1';
        }
        *path++ = byte;
    }
    *path = '\0';
    comparison->pointer_bytes = (size_t)(path-comparison->pointer);
    return MD_JSON_DIFF_OK;
}

static int compare_keys(const MdJsonNode *left, const MdJsonNode *right)
{
    size_t common = left->key_len < right->key_len ? left->key_len : right->key_len;
    int order = memcmp(left->key,right->key,common);
    return order ? order : (left->key_len > right->key_len)-(left->key_len < right->key_len);
}

static int sort_keys(const void *a, const void *b)
{
    return compare_keys(*(const MdJsonNode *const *)a,*(const MdJsonNode *const *)b);
}

static size_t sort_children(Comparison *comparison, const MdJsonNode *parent)
{
    size_t start = comparison->ordered_count;
    for (int n=parent->child;n>=0;n=comparison->json->nodes[n].next)
        comparison->ordered[comparison->ordered_count++] = &comparison->json->nodes[n];
    size_t count = comparison->ordered_count-start;
    if (count>1u) qsort(comparison->ordered+start,count,sizeof *comparison->ordered,sort_keys);
    return count;
}

static MdJsonDiffStatus compare_nodes(Comparison *comparison, const MdJsonNode *left, const MdJsonNode *right);

static MdJsonDiffStatus compare_child(Comparison *comparison, const char *key, size_t bytes,
                                     const MdJsonNode *left, const MdJsonNode *right)
{
    size_t parent = comparison->pointer_bytes;
    MdJsonDiffStatus status = append_pointer(comparison,key,bytes);
    if (status == MD_JSON_DIFF_OK) status = compare_nodes(comparison,left,right);
    comparison->pointer_bytes = parent;
    if (comparison->pointer) comparison->pointer[parent] = '\0';
    return status;
}

static MdJsonDiffStatus compare_objects(Comparison *comparison, const MdJsonNode *left, const MdJsonNode *right)
{
    /* Each range contains immediate children only. Its entries are distinct
       from the other objects retained on the current recursion path. */
    size_t mark = comparison->ordered_count;
    size_t left_count = sort_children(comparison,left);
    size_t right_count = sort_children(comparison,right);
    const MdJsonNode *const *l = comparison->ordered+mark, *const *r = l+left_count;
    size_t i=0,j=0;
    MdJsonDiffStatus status = MD_JSON_DIFF_OK;
    while ((i<left_count || j<right_count) && status==MD_JSON_DIFF_OK) {
        int order = i==left_count ? 1 : j==right_count ? -1 : compare_keys(l[i],r[j]);
        const MdJsonNode *left_child = order<=0 ? l[i++] : NULL;
        const MdJsonNode *right_child = order>=0 ? r[j++] : NULL;
        const MdJsonNode *key = left_child ? left_child : right_child;
        status = compare_child(comparison,key->key,key->key_len,left_child,right_child);
    }
    comparison->ordered_count = mark;
    return status;
}

static MdJsonDiffStatus compare_arrays(Comparison *comparison, const MdJsonNode *left, const MdJsonNode *right)
{
    const MdJsonNode *nodes = comparison->json->nodes;
    int l=left->child,r=right->child;
    for (size_t i=0;l>=0 || r>=0;++i) {
        char index[32];
        int bytes = snprintf(index,sizeof index,"%zu",i);
        if (bytes<1 || (size_t)bytes>=sizeof index) return MD_JSON_DIFF_OUTPUT_LIMIT;
        const MdJsonNode *left_child = l>=0 ? &nodes[l] : NULL;
        const MdJsonNode *right_child = r>=0 ? &nodes[r] : NULL;
        MdJsonDiffStatus status = compare_child(comparison,index,(size_t)bytes,left_child,right_child);
        if (status != MD_JSON_DIFF_OK) return status;
        if (left_child) l = left_child->next;
        if (right_child) r = right_child->next;
    }
    return MD_JSON_DIFF_OK;
}

static MdJsonDiffStatus compare_nodes(Comparison *comparison, const MdJsonNode *left, const MdJsonNode *right)
{
    if (!left || !right || left->kind != right->kind) return emit_change(comparison,left,right);
    switch (left->kind) {
        case MD_JSON_OBJECT: return compare_objects(comparison,left,right);
        case MD_JSON_ARRAY: return compare_arrays(comparison,left,right);
        case MD_JSON_STRING:
            return left->text_len == right->text_len && !memcmp(left->text,right->text,left->text_len) ?
                MD_JSON_DIFF_OK : emit_change(comparison,left,right);
        case MD_JSON_NUMBER: {
            Decimal a,b;
            MdJsonDiffStatus status = decimal_key(left,&comparison->power_five,&a);
            const MdJsonNode *checked = left;
            if (status == MD_JSON_DIFF_OK) {
                checked = right;
                status = decimal_key(right,&comparison->power_five,&b);
            }
            if (status != MD_JSON_DIFF_OK) {
                comparison->fault = span_of(comparison,checked).begin;
                return status;
            }
            return same_decimal(&a,&b) ? MD_JSON_DIFF_OK : emit_change(comparison,left,right);
        }
        default: return MD_JSON_DIFF_OK;
    }
}

static bool find_pair(const MdJsonNode *nodes, const MdJsonNode **left, const MdJsonNode **right)
{
    if (nodes[0].kind != MD_JSON_OBJECT) return false;
    for (int i=nodes[0].child;i>=0;i=nodes[i].next) {
        const MdJsonNode *node = &nodes[i];
        if (node->key_len==4u && !memcmp(node->key,"left",4u)) *left = node;
        else if (node->key_len==5u && !memcmp(node->key,"right",5u)) *right = node;
        else return false;
    }
    return *left && *right;
}

MdJsonDiffStatus md_json_diff(const char *source, size_t length, size_t begin, size_t end,
                             MdJsonDiffVisit visit, void *context, MdJsonDiff *out)
{
    if (!out) return MD_JSON_DIFF_INVALID;
    *out = (MdJsonDiff){.fault=begin};
    if (!source || begin>=end || end>length) return MD_JSON_DIFF_INVALID;
    size_t bytes = end-begin;
    if (bytes > MD_JSON_DIFF_SOURCE_LIMIT) return MD_JSON_DIFF_INPUT_LIMIT;
    if (bytes>=3u && !memcmp(source+begin,"\xef\xbb\xbf",3u)) return MD_JSON_DIFF_INVALID;

    size_t count = bytes < JSON_DIFF_NODE_LIMIT ? bytes : JSON_DIFF_NODE_LIMIT;
    size_t arena_bytes = bytes+2u*count+1u;
    MdJsonStorage json = {
        .nodes=malloc(count*sizeof *json.nodes),.spans=malloc(count*sizeof *json.spans),.arena=malloc(arena_bytes),
        .node_cap=count,.arena_cap=arena_bytes,.byte_cap=MD_JSON_DIFF_SOURCE_LIMIT,.depth_limit=JSON_DIFF_DEPTH_LIMIT
    };
    Comparison comparison = {
        .json=&json,.visit=visit,.visit_context=context,.origin=begin,.fault=begin,.report_cost=JSON_DIFF_RECORD_COST
    };
    MdJsonDiffStatus status = MD_JSON_DIFF_NO_MEMORY;
    if (json.nodes && json.spans && json.arena) {
        size_t fault;
        MdJsonParseStatus parsed = md_json_parse_document_into(&json,source+begin,bytes,&fault);
        out->fault = begin+fault;
        if (parsed == MD_JSON_PARSE_OK) {
            const MdJsonNode *left = NULL, *right = NULL;
            status = MD_JSON_DIFF_SHAPE;
            out->fault = begin+json.spans[0].begin;
            if (find_pair(json.nodes,&left,&right)) {
                comparison.ordered = malloc(json.count*sizeof *comparison.ordered);
                status = comparison.ordered ? compare_nodes(&comparison,left,right) : MD_JSON_DIFF_NO_MEMORY;
                out->fault = comparison.fault;
                if (status == MD_JSON_DIFF_OK)
                    *out = (MdJsonDiff){.left=span_of(&comparison,left),.right=span_of(&comparison,right),
                                       .count=comparison.count};
            }
        } else if (parsed == MD_JSON_PARSE_DUPLICATE_KEY) status = MD_JSON_DIFF_DUPLICATE_KEY;
        else status = parsed == MD_JSON_PARSE_LIMIT ? MD_JSON_DIFF_PARSE_LIMIT : MD_JSON_DIFF_INVALID;
    }
    free(comparison.pointer);
    free(comparison.ordered);
    free(json.nodes);
    free(json.spans);
    free(json.arena);
    return status;
}
