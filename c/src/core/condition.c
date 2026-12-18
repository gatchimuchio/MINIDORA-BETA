#include "condition.h"
#include "../internal.h"
#include "special_math.h"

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
    MdKnowledge *knowledge;
    size_t remaining;
} Evaluation;

typedef MdConditionValue Term;

static bool condition_integer_text(const MdJson *j,int index,bool negative_allowed,
                                  char out[MD_CONDITION_NUMBER_LIMIT],size_t *length)
{
    if (!j || index<0 || (size_t)index>=j->count || j->nodes[index].kind!=MD_JSON_STRING ||
        !out || !length) return false;
    const MdJsonNode *node=&j->nodes[index];
    const char *text=node->text;
    size_t used=node->text_len,at=0;
    bool negative=used && text[0]=='-';
    if (negative) ++at;
    if (!used || used>=MD_CONDITION_NUMBER_LIMIT || (negative && !negative_allowed) ||
        at==used || (text[at]=='0' && (negative || at+1u<used))) return false;
    for (size_t i=at;i<used;++i)
        if (text[i]<'0' || text[i]>'9') return false;
    if (negative && used==2u && text[1]=='0') return false;
    memcpy(out,text,used);
    out[used]='\0';
    *length=used;
    return true;
}

static bool condition_int64_text(int64_t value,char out[MD_CONDITION_NUMBER_LIMIT],size_t *length)
{
    char reversed[20];
    uint64_t magnitude=value<0 ? (uint64_t)(-(value+1))+1u : (uint64_t)value;
    size_t count=0,used=0;
    do {
        reversed[count++]=(char)('0'+magnitude%10u);
        magnitude/=10u;
    } while (magnitude);
    if (value<0) out[used++]='-';
    while (count) out[used++]=reversed[--count];
    out[used]='\0';
    *length=used;
    return used<MD_CONDITION_NUMBER_LIMIT;
}

static bool condition_term_compare(MdKnowledge *knowledge,const Term *left,const Term *right,int *order)
{
    return md_math_compare_quantities(knowledge,left->value,left->value_length,
                                      left->has_unit ? left->unit : NULL,
                                      right->value,right->value_length,
                                      right->has_unit ? right->unit : NULL,order);
}

static bool kind_is(const MdJson *j,int index,MdJsonKind kind);

static bool condition_decimal_text(const MdJson *j,int index,Term *term)
{
    if (!kind_is(j,index,MD_JSON_STRING)) return false;
    const MdJsonNode *node=&j->nodes[index];
    if (!node->text_len || node->text_len>=sizeof term->value) return false;
    size_t at=node->text[0]=='-' || node->text[0]=='+' ? 1u : 0u;
    size_t dot=node->text_len;
    for (size_t i=at;i<node->text_len;++i) {
        if (node->text[i]=='.') {
            if (dot!=node->text_len) return false;
            dot=i;
        } else if (node->text[i]<'0' || node->text[i]>'9') return false;
    }
    if (at==dot || dot+1u==node->text_len) return false;
    int order;
    if (!md_math_compare_literals(node->text,node->text_len,node->text,node->text_len,&order))
        return false;
    memcpy(term->value,node->text,node->text_len);
    term->value[node->text_len]='\0';
    term->value_length=node->text_len;
    return true;
}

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

static bool read_numeric_value(const MdJson *j, int index, bool allow_quantity, Term *out)
{
    int type = md_json_get(j, index, "種別");
    Term term = {.presence=MD_TRUTH_UNKNOWN};
    if (string_is(j,type,"数量")) {
        if (!allow_quantity || !object_size(j,index,3)) return false;
        int value=md_json_get(j,index,"値"), unit=md_json_get(j,index,"単位ID");
        if (!kind_is(j,unit,MD_JSON_STRING) || !kind_is(j,value,MD_JSON_OBJECT)) return false;
        const MdJsonNode *unit_node=&j->nodes[unit];
        if (unit_node->text_len>=sizeof term.unit || unit_node->text_len<6u ||
            memcmp(unit_node->text,"unit.",5) ||
            !md_identifier(unit_node->text,unit_node->text_len)) return false;
        int numeric_type=md_json_get(j,value,"種別");
        if (!string_is(j,numeric_type,"整数") && !string_is(j,numeric_type,"有限十進") &&
            !string_is(j,numeric_type,"有理数")) return false;
        Term scalar;
        if (!read_numeric_value(j,value,false,&scalar) || scalar.has_unit) return false;
        term=scalar;
        memcpy(term.unit,unit_node->text,unit_node->text_len);
        term.unit[unit_node->text_len]='\0';
        term.has_unit=true;
    } else if (string_is(j, type, "整数")) {
        int64_t integer;
        int value=md_json_get(j,index,"値");
        if (!object_size(j,index,2) || !md_integer_term(j,index,&integer) ||
            !condition_integer_text(j,value,true,term.value,&term.value_length)) {
            return false;
        }
        term.presence = MD_TRUTH_TRUE;
        term.known = true;
    } else if (string_is(j,type,"有限十進")) {
        if (!object_size(j,index,2)) return false;
        int value=md_json_get(j,index,"値");
        if (!condition_decimal_text(j,value,&term)) return false;
        term.presence=MD_TRUTH_TRUE;
        term.known=true;
    } else if (string_is(j,type,"有理数")) {
        if (!object_size(j,index,3)) return false;
        int numerator=md_json_get(j,index,"分子"), denominator=md_json_get(j,index,"分母");
        char top[MD_CONDITION_NUMBER_LIMIT],bottom[MD_CONDITION_NUMBER_LIMIT];
        size_t top_length,bottom_length;
        if (!condition_integer_text(j,numerator,true,top,&top_length) ||
            !condition_integer_text(j,denominator,false,bottom,&bottom_length) ||
            (bottom_length==1u && bottom[0]=='0') ||
            top_length+1u+bottom_length>=sizeof term.value) return false;
        memcpy(term.value,top,top_length);
        term.value[top_length]='/';
        memcpy(term.value+top_length+1u,bottom,bottom_length+1u);
        term.value_length=top_length+1u+bottom_length;
        int order;
        if (!md_math_compare_literals(term.value,term.value_length,
                                      term.value,term.value_length,&order)) return false;
        term.presence=MD_TRUTH_TRUE;
        term.known=true;
    } else {
        return false;
    }
    *out = term;
    return true;
}

bool md_condition_value_from_json(const MdJson *j,int index,MdConditionValue *out)
{
    if (!j || j->count>MD_JSON_NODES || !out) return false;
    Term term;
    if (read_numeric_value(j,index,true,&term)) {
        *out=term;
        return true;
    }
    int type=md_json_get(j,index,"種別");
    if (string_is(j,type,"概念")) {
        if (!object_size(j,index,2)) return false;
        int id=md_json_get(j,index,"識別");
        if (!kind_is(j,id,MD_JSON_STRING) ||
            !md_identifier(j->nodes[id].text,j->nodes[id].text_len)) return false;
    } else if (string_is(j,type,"定義")) {
        if (!object_size(j,index,2)) return false;
        int definition=md_json_get(j,index,"値");
        if (!kind_is(j,definition,MD_JSON_STRING) || !j->nodes[definition].text_len ||
            memchr(j->nodes[definition].text,'\0',j->nodes[definition].text_len)) return false;
    } else {
        return false;
    }
    *out=(Term){.presence=MD_TRUTH_TRUE};
    return true;
}

bool md_condition_value_from_integer(int64_t integer,MdConditionValue *out)
{
    if (!out) return false;
    Term term={.presence=MD_TRUTH_TRUE,.known=true};
    if (!condition_int64_text(integer,term.value,&term.value_length)) return false;
    *out=term;
    return true;
}

static bool resolved_term_valid(const Term *term)
{
    if (term->presence<MD_TRUTH_UNKNOWN || term->presence>MD_TRUTH_CONFLICT ||
        (term->known && term->presence!=MD_TRUTH_TRUE)) return false;
    if (!term->known) return !term->has_unit && term->value_length==0;
    if (!term->value_length || term->value_length>=sizeof term->value ||
        term->value[term->value_length]!='\0') return false;
    int order;
    if (!md_math_compare_literals(term->value,term->value_length,
                                  term->value,term->value_length,&order)) return false;
    if (!term->has_unit) return term->unit[0]=='\0';
    const char *end=memchr(term->unit,'\0',sizeof term->unit);
    size_t length=end ? (size_t)(end-term->unit) : sizeof term->unit;
    return end && length>=6u && !memcmp(term->unit,"unit.",5) &&
           md_identifier(term->unit,length);
}

static bool read_term(const Evaluation *e, int index, Term *out)
{
    const MdJson *j=e->json;
    int type=md_json_get(j,index,"種別");
    if (!string_is(j,type,"根拠参照") && !string_is(j,type,"束縛変数") &&
        !string_is(j,type,"条件参照"))
        return md_condition_value_from_json(j,index,out);
    if (!object_size(j,index,2)) return false;
    int id=md_json_get(j,index,"識別");
    if (!kind_is(j,id,MD_JSON_STRING)) return false;
    const MdJsonNode *node=&j->nodes[id];
    if (!md_identifier(node->text,node->text_len)) return false;
    Term term={.presence=MD_TRUTH_UNKNOWN};
    if (e->resolve &&
        !e->resolve(e->context,j->nodes[type].text,node->text,node->text_len,&term))
        return false;
    if (!resolved_term_valid(&term)) return false;
    *out=term;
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
            !read_term(e, md_json_get(j, expression, "上限"), &upper)) {
            return false;
        }
        int bounds_order=0;
        if (lower.known && upper.known) {
            if (!condition_term_compare(e->knowledge,&lower,&upper,&bounds_order)) {
                *out=MD_TRUTH_UNKNOWN;
                return true;
            }
            if (bounds_order>0) return false;
        }
        if (!value.known || !lower.known || !upper.known) {
            *out = MD_TRUTH_UNKNOWN;
        } else {
            int lower_comparison,upper_comparison;
            if (!condition_term_compare(e->knowledge,&value,&lower,&lower_comparison) ||
                !condition_term_compare(e->knowledge,&value,&upper,&upper_comparison)) {
                *out=MD_TRUTH_UNKNOWN;
                return true;
            }
            bool within_upper=op==OP_TIME ? upper_comparison<0 : upper_comparison<=0;
            *out=lower_comparison>=0 && within_upper ? MD_TRUTH_TRUE : MD_TRUTH_FALSE;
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

    int comparison;
    if (!condition_term_compare(e->knowledge,&left,&right,&comparison)) {
        *out=MD_TRUTH_UNKNOWN;
        return true;
    }
    bool match;
    switch (op) {
    case OP_EQUAL:    match = comparison==0; break;
    case OP_LESS:     match = comparison<0; break;
    case OP_AT_MOST:  match = comparison<=0; break;
    case OP_GREATER:  match = comparison>0; break;
    case OP_AT_LEAST: match = comparison>=0; break;
    default: return false;
    }
    *out = match ? MD_TRUTH_TRUE : MD_TRUTH_FALSE;
    return true;
}

bool md_condition_eval(const MdJson *j, int expression, MdConditionResolve resolve,
                       void *context, MdKnowledge *knowledge, MdTruth *out)
{
    if (j == NULL || j->count > MD_JSON_NODES || out == NULL) {
        return false;
    }
    Evaluation e = { j, resolve, context, knowledge, j->count };
    return evaluate(&e, expression, 0, out);
}
