#include "condition.h"
#include "../internal.h"

#include <string.h>

#define MD_CONDITION_DEPTH 32

typedef enum {
    OP_INVALID, OP_NOT, OP_AND, OP_OR, OP_EQUAL, OP_LESS, OP_AT_MOST,
    OP_GREATER, OP_AT_LEAST, OP_EXISTS, OP_RANGE, OP_TIME
} Operation;

typedef struct Evaluation {
    const MdJson *json;
    MdConditionResolve resolve;
    void *context;
    size_t remaining;
} Evaluation;

typedef struct Term {
    MdTruth presence;
    bool known;
    int64_t value;
} Term;

static bool kind_is(const MdJson *j, int index, MdJsonKind kind)
{
    return index >= 0 && (size_t)index < j->count && j->nodes[index].kind == kind;
}

static bool string_is(const MdJson *j, int index, const char *text)
{
    if (!kind_is(j, index, MD_JSON_STRING)) {
        return false;
    }
    const MdJsonNode *node = &j->nodes[index];
    return node->text_len == strlen(text) &&
           memcmp(node->text, text, node->text_len) == 0;
}

static bool object_size(const MdJson *j, int object, size_t expected)
{
    if (!kind_is(j, object, MD_JSON_OBJECT)) {
        return false;
    }
    int child = j->nodes[object].child;
    for (size_t i = 0; i < expected; ++i) {
        if (child < 0 || (size_t)child >= j->count) {
            return false;
        }
        child = j->nodes[child].next;
    }
    return child == -1;
}

bool md_integer_term(const MdJson *j, int term, int64_t *out)
{
    if (j == NULL || j->count > MD_JSON_NODES || out == NULL ||
        !object_size(j, term, 2) ||
        !string_is(j, md_json_get(j, term, "種別"), "整数")) {
        return false;
    }
    int index = md_json_get(j, term, "値");
    if (!kind_is(j, index, MD_JSON_STRING) || j->nodes[index].text_len == 0) {
        return false;
    }

    const MdJsonNode *node = &j->nodes[index];
    const char *text = node->text;
    bool negative = text[0] == '-';
    size_t at = negative ? 1u : 0u;
    if (at == node->text_len ||
        (text[at] == '0' && (negative || at + 1 < node->text_len))) {
        return false;
    }

    uint64_t value = 0;
    uint64_t limit = (uint64_t)INT64_MAX + (negative ? 1u : 0u);
    for (; at < node->text_len; ++at) {
        char c = text[at];
        if (c < '0' || c > '9') {
            return false;
        }
        uint64_t digit = (uint64_t)(c - '0');
        if (value > (limit - digit) / 10u) {
            return false;
        }
        value = value * 10u + digit;
    }
    if (negative && value == (uint64_t)INT64_MAX + 1u) {
        *out = INT64_MIN;
    } else {
        *out = negative ? -(int64_t)value : (int64_t)value;
    }
    return true;
}

static bool read_term(const Evaluation *e, int index, Term *out)
{
    const MdJson *j = e->json;
    if (!object_size(j, index, 2)) {
        return false;
    }
    int type = md_json_get(j, index, "種別");
    Term term = {.presence=MD_TRUTH_UNKNOWN};
    if (string_is(j, type, "整数")) {
        if (!md_integer_term(j, index, &term.value)) {
            return false;
        }
        term.presence = MD_TRUTH_TRUE;
        term.known = true;
    } else {
        if (!string_is(j, type, "根拠参照") && !string_is(j, type, "束縛変数")) {
            return false;
        }
        int id = md_json_get(j, index, "識別");
        if (!kind_is(j, id, MD_JSON_STRING)) {
            return false;
        }
        const MdJsonNode *id_node = &j->nodes[id];
        if (!md_identifier(id_node->text, id_node->text_len)) {
            return false;
        }
        if (e->resolve != NULL) {
            if (!e->resolve(e->context,j->nodes[type].text,id_node->text,id_node->text_len,
                            &term.presence,&term.known,&term.value) ||
                term.presence<MD_TRUTH_UNKNOWN || term.presence>MD_TRUTH_CONFLICT ||
                (term.known && term.presence!=MD_TRUTH_TRUE)) return false;
        }
    }
    *out = term;
    return true;
}

MdTruth md_truth_and(MdTruth a, MdTruth b)
{
    return (MdTruth)(((a & b) & MD_TRUTH_TRUE) | ((a | b) & MD_TRUTH_FALSE));
}

static MdTruth truth_or(MdTruth a, MdTruth b)
{
    return (MdTruth)(((a | b) & MD_TRUTH_TRUE) | ((a & b) & MD_TRUTH_FALSE));
}

static MdTruth truth_not(MdTruth value)
{
    return (MdTruth)(((value & MD_TRUTH_TRUE) << 1) |
                     ((value & MD_TRUTH_FALSE) >> 1));
}

static Operation read_operation(const MdJson *j, int index)
{
    static const struct {
        const char *name;
        Operation code;
    } operators[] = {
        {"否定", OP_NOT},
        {"論理積", OP_AND},
        {"論理和", OP_OR},
        {"等値", OP_EQUAL},
        {"未満", OP_LESS},
        {"以下", OP_AT_MOST},
        {"超過", OP_GREATER},
        {"以上", OP_AT_LEAST},
        {"存在", OP_EXISTS},
        {"範囲内", OP_RANGE},
        {"時点内", OP_TIME}
    };
    for (size_t i = 0; i < sizeof operators / sizeof operators[0]; ++i) {
        if (string_is(j, index, operators[i].name)) {
            return operators[i].code;
        }
    }
    return OP_INVALID;
}

static bool evaluate(Evaluation *e, int expression, unsigned depth, MdTruth *out);

static bool evaluate_list(Evaluation *e, int list, unsigned depth, Operation op,
                          MdTruth *out)
{
    const MdJson *j = e->json;
    if (!kind_is(j, list, MD_JSON_ARRAY) || j->nodes[list].child == -1) {
        return false;
    }
    MdTruth result = op == OP_AND ? MD_TRUTH_TRUE : MD_TRUTH_FALSE;
    for (int item = j->nodes[list].child; item != -1; item = j->nodes[item].next) {
        MdTruth member;
        /* Check every operand even when the support bits already determine
           the result, so malformed terms cannot hide in another branch. */
        if (!evaluate(e, item, depth, &member)) {
            return false;
        }
        result = op == OP_AND ? md_truth_and(result, member) : truth_or(result, member);
    }
    *out = result;
    return true;
}

static bool evaluate(Evaluation *e, int expression, unsigned depth, MdTruth *out)
{
    const MdJson *j = e->json;
    if (depth >= MD_CONDITION_DEPTH || e->remaining == 0 ||
        !kind_is(j, expression, MD_JSON_OBJECT)) {
        return false;
    }
    --e->remaining;
    Operation op = read_operation(j, md_json_get(j, expression, "演算"));
    int member = md_json_get(j, expression, "項");
    if (op == OP_AND || op == OP_OR) {
        return object_size(j, expression, 2) &&
               evaluate_list(e, member, depth + 1, op, out);
    }
    if (op == OP_NOT) {
        MdTruth value;
        if (!object_size(j, expression, 2) ||
            !evaluate(e, member, depth + 1, &value)) {
            return false;
        }
        *out = truth_not(value);
        return true;
    }
    if (op == OP_EXISTS) {
        Term term;
        if (!object_size(j, expression, 2) || !read_term(e, member, &term)) {
            return false;
        }
        *out = term.presence;
        return true;
    }
    if (op == OP_RANGE || op == OP_TIME) {
        Term value, lower, upper;
        if (!object_size(j, expression, 4) || !read_term(e, member, &value) ||
            !read_term(e, md_json_get(j, expression, "下限"), &lower) ||
            !read_term(e, md_json_get(j, expression, "上限"), &upper) ||
            (lower.known && upper.known && lower.value > upper.value)) {
            return false;
        }
        if (!value.known || !lower.known || !upper.known) {
            *out = MD_TRUTH_UNKNOWN;
        } else {
            bool within_upper = op == OP_TIME ? value.value < upper.value :
                                               value.value <= upper.value;
            *out = value.value >= lower.value && within_upper ? MD_TRUTH_TRUE : MD_TRUTH_FALSE;
        }
        return true;
    }

    Term left, right;
    if (op == OP_INVALID || !object_size(j, expression, 3) ||
        !read_term(e, md_json_get(j, expression, "左"), &left) ||
        !read_term(e, md_json_get(j, expression, "右"), &right)) {
        return false;
    }
    if (!left.known || !right.known) {
        *out = MD_TRUTH_UNKNOWN;
        return true;
    }

    bool match;
    switch (op) {
    case OP_EQUAL:    match = left.value == right.value; break;
    case OP_LESS:     match = left.value < right.value; break;
    case OP_AT_MOST:  match = left.value <= right.value; break;
    case OP_GREATER:  match = left.value > right.value; break;
    case OP_AT_LEAST: match = left.value >= right.value; break;
    default: return false;
    }
    *out = match ? MD_TRUTH_TRUE : MD_TRUTH_FALSE;
    return true;
}

bool md_condition_eval(const MdJson *j, int expression, MdConditionResolve resolve,
                       void *context, MdTruth *out)
{
    if (j == NULL || j->count > MD_JSON_NODES || out == NULL) {
        return false;
    }
    Evaluation e = { j, resolve, context, j->count };
    return evaluate(&e, expression, 0, out);
}
