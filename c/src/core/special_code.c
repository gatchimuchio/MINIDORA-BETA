#include "special_code.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#define CODE_SOURCE_LIMIT MD_TEXT_LIMIT
#define CODE_PARAMETERS 16
#define CODE_CASES 32
#define CODE_NODES 256
#define CODE_DEPTH 40
#define CODE_NAME_LIMIT 64
#define CODE_STEPS_DEFAULT 50000
#define CODE_STEPS_LIMIT 200000

typedef struct { size_t begin, end; } Span;
typedef struct { bool boolean; int64_t integer; } Scalar;

typedef enum {
    LITERAL, LARGE_LITERAL, ARGUMENT, POSITIVE, NEGATIVE, ABSOLUTE,
    ADD, SUBTRACT, MULTIPLY, FLOOR_DIVIDE, MODULO, MINIMUM, MAXIMUM,
    EQUAL, NOT_EQUAL, LESS, LESS_EQUAL, GREATER, GREATER_EQUAL
} Expression;

typedef struct {
    Expression kind;
    int left, right;
    size_t depth;
    Scalar value;
} Node;

typedef struct {
    const char *text;
    size_t bytes, at, used, parameters;
    bool limited;
    Span name, names[CODE_PARAMETERS], returning;
    Node nodes[CODE_NODES];
} Reader;

typedef struct {
    Scalar arguments[CODE_PARAMETERS], expected, actual;
    size_t steps;
    const char *reason;
} Test;

static const char unsupported[] = "CODE_UNSUPPORTED";
static const char arguments_invalid[] = "CODE_ARGUMENTS_INVALID";
static const char domain_error[] = "CODE_DOMAIN_ERROR";
static const char resource_limit[] = "CODE_RESOURCE_LIMIT";

static bool horizontal(char ch) {
    return ch == ' ' || ch == '\t';
}

static bool newline(char ch) {
    return ch == '\n' || ch == '\r';
}

static bool digit(char ch) {
    return ch >= '0' && ch <= '9';
}

static bool identifier_start(char ch) {
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch == '_';
}

static char current(const Reader *r) {
    return r->at < r->bytes ? r->text[r->at] : '\0';
}

static void horizontal_space(Reader *r) {
    while (horizontal(current(r))) ++r->at;
}

static bool end_of_line(Reader *r) {
    if (current(r) == '#')
        while (r->at < r->bytes && !newline(current(r))) ++r->at;
    if (r->at == r->bytes) return true;
    if (!newline(current(r))) return false;
    if (r->text[r->at++] == '\r' && current(r) == '\n') ++r->at;
    return true;
}

static void blank_lines(Reader *r) {
    while (r->at < r->bytes) {
        size_t line = r->at;
        horizontal_space(r);
        if (!end_of_line(r)) {
            r->at = line;
            return;
        }
    }
}

static bool symbol(Reader *r, const char *text) {
    horizontal_space(r);
    size_t n = strlen(text);
    if (n > r->bytes - r->at || memcmp(r->text + r->at,text,n) != 0) return false;
    r->at += n;
    return true;
}

static Span identifier(Reader *r) {
    horizontal_space(r);
    Span name = { r->at, r->at };
    if (!identifier_start(current(r))) return name;
    do { ++r->at; }
    while (identifier_start(current(r)) || digit(current(r)));
    name.end = r->at;
    if (name.end - name.begin > CODE_NAME_LIMIT) r->limited = true;
    return name;
}

static bool is_word(const Reader *r, Span name, const char *word) {
    size_t bytes = name.end - name.begin;
    return bytes == strlen(word) && memcmp(r->text + name.begin,word,bytes) == 0;
}

static bool same_name(const Reader *r, Span name, const char *text, size_t bytes) {
    return name.end - name.begin == bytes && memcmp(r->text + name.begin,text,bytes) == 0;
}

static int parameter(const Reader *r, const char *text, size_t bytes) {
    for (size_t i = 0; i < r->parameters; ++i)
        if (same_name(r,r->names[i],text,bytes)) return (int)i;
    return -1;
}

static bool variable_name(const Reader *r, Span name) {
    static const char *const keywords[] = {
        "False","None","True","and","as","assert","async","await","break",
        "class","continue","def","del","elif","else","except","finally","for",
        "from","global","if","import","in","is","lambda","nonlocal","not",
        "or","pass","raise","return","try","while","with","yield"
    };
    if (r->limited || name.begin == name.end) return false;
    for (size_t i = 0; i < sizeof keywords / sizeof keywords[0]; ++i)
        if (is_word(r,name,keywords[i])) return false;
    return true;
}

/* The magnitude one above INT64_MAX can only be evaluated as a negative literal. */
static bool push_digit(uint64_t *number, char ch) {
    uint64_t value = (uint64_t)(ch - '0');
    const uint64_t largest = (uint64_t)INT64_MAX + 1u;
    if (*number > (largest - value) / 10u) return false;
    *number = *number * 10u + value;
    return true;
}

static int node(Reader *r, Expression kind, int left, int right, Scalar value) {
    size_t left_depth = left < 0 || kind == ARGUMENT ? 0 : r->nodes[left].depth;
    size_t right_depth = right < 0 ? 0 : r->nodes[right].depth;
    size_t depth = 1 + (left_depth > right_depth ? left_depth : right_depth);
    if (r->used == CODE_NODES || depth > CODE_DEPTH) {
        r->limited = true;
        return -1;
    }
    int i = (int)r->used++;
    r->nodes[i] = (Node){ kind, left, right, depth, value };
    return i;
}

static int expression(Reader *r, unsigned precedence, unsigned depth);

static int builtin_call(Reader *r, Span name, unsigned depth) {
    Expression kind;
    if (is_word(r,name,"abs")) kind = ABSOLUTE;
    else if (is_word(r,name,"min")) kind = MINIMUM;
    else if (is_word(r,name,"max")) kind = MAXIMUM;
    else return -1;
    if (same_name(r,r->name,r->text + name.begin,name.end - name.begin)) return -1;
    int first = expression(r,1,depth);
    if (first < 0) return -1;
    size_t count = 1;
    while (symbol(r,",")) {
        horizontal_space(r);
        if (current(r) == ')') break;
        if (kind == ABSOLUTE) return -1;
        int next = expression(r,1,depth);
        if (next < 0) return -1;
        first = node(r,kind,first,next,(Scalar){0});
        if (first < 0) return -1;
        ++count;
    }
    if (!symbol(r,")") || (kind != ABSOLUTE && count < 2)) return -1;
    return kind == ABSOLUTE ? node(r,kind,first,-1,(Scalar){0}) : first;
}

static int atom(Reader *r, unsigned depth) {
    if (depth > CODE_DEPTH) {
        r->limited = true;
        return -1;
    }
    horizontal_space(r);
    char ch = current(r);
    if (ch == '+' || ch == '-') {
        ++r->at;
        int child = atom(r,depth + 1);
        if (child < 0) return -1;
        if (ch == '-' && r->nodes[child].kind == LARGE_LITERAL)
            return node(r,LITERAL,-1,-1,(Scalar){ false, INT64_MIN });
        return node(r,ch == '+' ? POSITIVE : NEGATIVE,child,-1,(Scalar){0});
    }
    if (symbol(r,"(")) {
        int inner = expression(r,1,depth + 1);
        return inner >= 0 && symbol(r,")") ? inner : -1;
    }
    if (digit(ch)) {
        uint64_t amount = 0;
        do {
            if (!push_digit(&amount,current(r))) {
                r->limited = true;
                return -1;
            }
            ++r->at;
            if (current(r) == '_' && r->at + 1 < r->bytes && digit(r->text[r->at+1]))
                ++r->at;
        } while (digit(current(r)));
        if (ch == '0' && amount != 0) return -1;
        if (amount > (uint64_t)INT64_MAX)
            return node(r,LARGE_LITERAL,-1,-1,(Scalar){0});
        return node(r,LITERAL,-1,-1,(Scalar){ false, (int64_t)amount });
    }
    Span name = identifier(r);
    if (name.begin == name.end || r->limited) return -1;
    if (is_word(r,name,"True")) return node(r,LITERAL,-1,-1,(Scalar){ true, 1 });
    if (is_word(r,name,"False")) return node(r,LITERAL,-1,-1,(Scalar){ true, 0 });
    int index = parameter(r,r->text + name.begin,name.end - name.begin);
    if (index >= 0) return node(r,ARGUMENT,index,-1,(Scalar){0});
    return symbol(r,"(") ? builtin_call(r,name,depth + 1) : -1;
}

typedef struct {
    const char *symbol;
    unsigned precedence;
    Expression kind;
} Operator;

static const Operator *read_operator(Reader *r) {
    static const Operator operators[] = {
        { "==", 1, EQUAL }, { "!=", 1, NOT_EQUAL }, { "<=", 1, LESS_EQUAL },
        { ">=", 1, GREATER_EQUAL }, { "<", 1, LESS }, { ">", 1, GREATER },
        { "+", 2, ADD }, { "-", 2, SUBTRACT }, { "*", 3, MULTIPLY },
        { "//", 3, FLOOR_DIVIDE }, { "%", 3, MODULO }
    };
    for (size_t i = 0; i < sizeof operators / sizeof operators[0]; ++i)
        if (symbol(r,operators[i].symbol)) return &operators[i];
    return NULL;
}

static int expression(Reader *r, unsigned precedence, unsigned depth) {
    int left = atom(r,depth);
    bool compared = false;
    while (left >= 0) {
        size_t previous = r->at;
        const Operator *op = read_operator(r);
        if (!op || op->precedence < precedence) {
            r->at = previous;
            return left;
        }
        if (op->precedence == 1 && compared) return -1;
        compared = op->precedence == 1;
        int right = expression(r,op->precedence + 1,depth + 1);
        if (right < 0) return -1;
        left = node(r,op->kind,left,right,(Scalar){0});
    }
    return -1;
}

static int read_function(Reader *r) {
    blank_lines(r);
    if (horizontal(current(r)) || !is_word(r,identifier(r),"def")) return -1;
    r->name = identifier(r);
    if (!variable_name(r,r->name) || !symbol(r,"(")) return -1;
    if (!symbol(r,")")) {
        do {
            horizontal_space(r);
            if (current(r) == ')' && r->parameters > 0) break;
            Span name = identifier(r);
            if (!variable_name(r,name) ||
                parameter(r,r->text + name.begin,name.end - name.begin) >= 0) return -1;
            if (r->parameters == CODE_PARAMETERS) {
                r->limited = true;
                return -1;
            }
            r->names[r->parameters++] = name;
        } while (symbol(r,","));
        if (!symbol(r,")")) return -1;
    }
    if (!symbol(r,":")) return -1;
    horizontal_space(r);
    if (current(r) == '#' || newline(current(r))) {
        if (!end_of_line(r)) return -1;
        blank_lines(r);
        if (!horizontal(current(r))) return -1;
    }
    if (!is_word(r,identifier(r),"return")) return -1;
    horizontal_space(r);
    r->returning.begin = r->at;
    int root = expression(r,1,1);
    if (root < 0) return -1;
    r->returning.end = r->at;
    while (r->returning.end > r->returning.begin && horizontal(r->text[r->returning.end-1]))
        --r->returning.end;
    horizontal_space(r);
    if (!end_of_line(r)) return -1;
    blank_lines(r);
    return r->at == r->bytes ? root : -1;
}

static const char *arithmetic(Expression kind, int64_t a, int64_t b, Scalar *result) {
    int64_t value;
    switch (kind) {
        case ADD:
            if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b))
                return resource_limit;
            value = a + b;
            break;
        case SUBTRACT:
            if ((b > 0 && a < INT64_MIN + b) || (b < 0 && a > INT64_MAX + b))
                return resource_limit;
            value = a - b;
            break;
        case MULTIPLY:
            if ((b > 0 && (a > INT64_MAX / b || a < INT64_MIN / b)) ||
                (b < 0 && ((a > 0 && b < INT64_MIN / a) ||
                           (a < 0 && a < INT64_MAX / b))))
                return resource_limit;
            value = a * b;
            break;
        case FLOOR_DIVIDE:
        case MODULO:
            if (b == 0) return domain_error;
            if (a == INT64_MIN && b == -1) {
                if (kind == FLOOR_DIVIDE) return resource_limit;
                value = 0;
                break;
            }
            value = a % b;
            if (kind == MODULO) {
                if (value != 0 && (value < 0) != (b < 0)) value += b;
            } else {
                value = a / b - (value != 0 && (a < 0) != (b < 0) ? 1 : 0);
            }
            break;
        case POSITIVE: value = a; break;
        case ABSOLUTE:
            if (a >= 0) { value = a; break; }
            /* A negative absolute value takes the same checked negation. */
            /* fall through */
        case NEGATIVE:
            if (a == INT64_MIN) return resource_limit;
            value = -a;
            break;
        default: return unsupported;
    }
    *result = (Scalar){ false, value };
    return NULL;
}

static const char *compare(Expression kind, int64_t a, int64_t b, Scalar *result) {
    bool value;
    switch (kind) {
        case EQUAL: value = a == b; break;
        case NOT_EQUAL: value = a != b; break;
        case LESS: value = a < b; break;
        case LESS_EQUAL: value = a <= b; break;
        case GREATER: value = a > b; break;
        case GREATER_EQUAL: value = a >= b; break;
        default: return unsupported;
    }
    *result = (Scalar){ true, value ? 1 : 0 };
    return NULL;
}

static const char *evaluate(const Reader *r, int i, Test *test, size_t max_steps, Scalar *value) {
    if (test->steps == max_steps) return resource_limit;
    ++test->steps;
    const Node *n = &r->nodes[i];
    switch (n->kind) {
        case LITERAL: *value = n->value; return NULL;
        case LARGE_LITERAL: return resource_limit;
        case ARGUMENT: *value = test->arguments[n->left]; return NULL;
        default: break;
    }
    Scalar left, right = {0};
    const char *reason = evaluate(r,n->left,test,max_steps,&left);
    if (!reason && n->right >= 0) reason = evaluate(r,n->right,test,max_steps,&right);
    if (reason) return reason;
    if (n->kind >= EQUAL) return compare(n->kind,left.integer,right.integer,value);
    if (n->kind == MINIMUM || n->kind == MAXIMUM) {
        bool left_selected = n->kind == MINIMUM ? left.integer <= right.integer :
                                                  left.integer >= right.integer;
        *value = left_selected ? left : right;
        return NULL;
    }
    return arithmetic(n->kind,left.integer,right.integer,value);
}

static int member(const MdJson *input, int obj, const char *ja, const char *en) {
    int primary = md_json_get(input,obj,ja);
    int alternate = md_json_get(input,obj,en);
    if (primary >= 0 && alternate >= 0) return -2;
    return primary >= 0 ? primary : alternate;
}

static bool only_members(const MdJson *input, int obj, int first, int second, int third) {
    for (int i = input->nodes[obj].child; i >= 0; i = input->nodes[i].next)
        if (i != first && i != second && i != third) return false;
    return true;
}

static bool specification_name(const MdJsonNode *value) {
    if (value->kind != MD_JSON_STRING || !value->text_len ||
        !identifier_start(*value->text)) return false;
    Reader r = {0};
    r.text = value->text;
    r.bytes = value->text_len;
    Span name = identifier(&r);
    return r.at == r.bytes && variable_name(&r,name);
}

static const char *generate_source(const MdJson *input, int options,
                                   char source[CODE_SOURCE_LIMIT + 1], size_t *bytes) {
    if (!input || options < 0 || (size_t)options >= input->count ||
        input->nodes[options].kind != MD_JSON_OBJECT) return arguments_invalid;
    int spec = member(input,options,"仕様","specification");
    if (spec < 0 || input->nodes[spec].kind != MD_JSON_OBJECT ||
        !only_members(input,options,spec,-1,-1)) return arguments_invalid;
    int name = member(input,spec,"名前","name");
    int parameters = member(input,spec,"引数","parameters");
    int body = member(input,spec,"式","expression");
    if (name < 0 || parameters < 0 || body < 0 || !specification_name(&input->nodes[name]) ||
        input->nodes[parameters].kind != MD_JSON_ARRAY) return arguments_invalid;
    if (!only_members(input,spec,name,parameters,body)) return arguments_invalid;
    const MdJsonNode *formula = &input->nodes[body];
    if (formula->kind != MD_JSON_STRING || !formula->text_len) return arguments_invalid;
    for (size_t i = 0; i < formula->text_len; ++i)
        if (!formula->text[i] || newline(formula->text[i]) || formula->text[i] == '#')
            return unsupported;

    MdWriter w = { source,0,CODE_SOURCE_LIMIT + 1,true };
    md_write(&w,"def ");
    md_write(&w,input->nodes[name].text);
    md_write(&w,"(");
    size_t count = 0;
    for (int i = input->nodes[parameters].child; i >= 0; i = input->nodes[i].next) {
        if (count == CODE_PARAMETERS) return resource_limit;
        if (!specification_name(&input->nodes[i])) return arguments_invalid;
        if (count++) md_write(&w,", ");
        md_write(&w,input->nodes[i].text);
    }
    md_write(&w,"):\n    return ");
    md_write(&w,formula->text);
    md_write(&w,"\n");
    if (!w.ok) return resource_limit;
    *bytes = w.len;
    return NULL;
}

static bool scalar(const MdJsonNode *json, Scalar *out) {
    if (json->kind == MD_JSON_TRUE || json->kind == MD_JSON_FALSE) {
        *out = (Scalar){ true, json->kind == MD_JSON_TRUE ? 1 : 0 };
        return true;
    }
    if (json->kind != MD_JSON_NUMBER || !json->text_len) return false;
    bool negative = json->text[0] == '-';
    uint64_t number = 0;
    for (size_t i = negative ? 1u : 0u; i < json->text_len; ++i)
        if (!digit(json->text[i]) || !push_digit(&number,json->text[i])) return false;
    if (number > (uint64_t)INT64_MAX) {
        if (!negative) return false;
        *out = (Scalar){ false, INT64_MIN };
        return true;
    }
    *out = (Scalar){ false, negative ? -(int64_t)number : (int64_t)number };
    return true;
}

static bool arguments(const Reader *r, const MdJson *input, int i, Test *test) {
    if (i < 0 || input->nodes[i].kind != MD_JSON_OBJECT) return false;
    size_t count = 0;
    for (int j = input->nodes[i].child; j >= 0; j = input->nodes[j].next) {
        const MdJsonNode *arg = &input->nodes[j];
        int p = parameter(r,arg->key,arg->key_len);
        if (p < 0 || !scalar(arg,&test->arguments[p])) return false;
        ++count;
    }
    return count == r->parameters;
}

static const char *read_tests(const Reader *r, const MdJson *input, int options,
                              MdCodeOperation operation, Test tests[CODE_CASES],
                              size_t *count, size_t *max_steps) {
    if (!input || options < 0 || (size_t)options >= input->count ||
        input->nodes[options].kind != MD_JSON_OBJECT) return arguments_invalid;
    int limit = member(input,options,"最大手数","max_steps");
    if (limit == -2) return arguments_invalid;
    *max_steps = CODE_STEPS_DEFAULT;
    if (limit >= 0) {
        Scalar steps;
        if (!scalar(&input->nodes[limit],&steps) || steps.boolean ||
            steps.integer < 1 || steps.integer > CODE_STEPS_LIMIT) return arguments_invalid;
        *max_steps = (size_t)steps.integer;
    }
    if (operation == MD_CODE_EVALUATE) {
        *count = 1;
        int args = member(input,options,"引数","arguments");
        return only_members(input,options,args,limit,-1) && arguments(r,input,args,tests) ?
            NULL : arguments_invalid;
    }
    int cases = member(input,options,"試験","tests");
    if (cases < 0 || input->nodes[cases].kind != MD_JSON_ARRAY ||
        !only_members(input,options,cases,limit,-1)) return arguments_invalid;
    for (int i = input->nodes[cases].child; i >= 0; i = input->nodes[i].next) {
        if (*count == CODE_CASES) return resource_limit;
        if (input->nodes[i].kind != MD_JSON_OBJECT) return arguments_invalid;
        int args = member(input,i,"引数","arguments");
        int expected = member(input,i,"期待値","expected");
        if (args < 0 || expected < 0 || !arguments(r,input,args,&tests[*count]) ||
            !scalar(&input->nodes[expected],&tests[*count].expected)) return arguments_invalid;
        if (!only_members(input,i,args,expected,-1)) return arguments_invalid;
        ++*count;
    }
    return *count ? NULL : arguments_invalid;
}

static void write_number(MdWriter *w, size_t value) {
    char number[32];
    snprintf(number,sizeof number,"%zu",value);
    md_write(w,number);
}

static void write_scalar(MdWriter *w, Scalar value) {
    if (value.boolean) {
        md_write(w,value.integer ? "true" : "false");
        return;
    }
    char number[32];
    snprintf(number,sizeof number,"%" PRId64,value.integer);
    md_write(w,number);
}

static void write_span(MdWriter *w, Span span) {
    md_write(w,"{\"開始\":");
    write_number(w,span.begin);
    md_write(w,",\"終了\":");
    write_number(w,span.end);
    md_write(w,"}");
}

static void write_signature(MdWriter *w, const Reader *r) {
    md_write(w,"{\"関数名\":");
    md_quote_n(w,r->text + r->name.begin,r->name.end - r->name.begin);
    md_write(w,",\"関数名位置\":");
    write_span(w,r->name);
    md_write(w,",\"引数\":[");
    for (size_t i = 0; i < r->parameters; ++i) {
        Span name = r->names[i];
        if (i) md_write(w,",");
        md_write(w,"{\"名前\":");
        md_quote_n(w,r->text + name.begin,name.end - name.begin);
        md_write(w,",\"原文位置\":");
        write_span(w,name);
        md_write(w,"}");
    }
    md_write(w,"],\"戻り式位置\":");
    write_span(w,r->returning);
    md_write(w,"}");
}

static bool matched(const Test *test) {
    return !test->reason && test->actual.boolean == test->expected.boolean &&
           test->actual.integer == test->expected.integer;
}

static void write_test(MdWriter *w, const Test *test) {
    md_write(w,"{\"期待値\":");
    write_scalar(w,test->expected);
    if (test->reason) {
        md_write(w,",\"停止\":");
        md_quote_n(w,test->reason,strlen(test->reason));
    } else {
        md_write(w,",\"実測値\":");
        write_scalar(w,test->actual);
        md_write(w,",\"一致\":");
        md_write(w,matched(test) ? "true" : "false");
    }
    md_write(w,",\"手数\":");
    write_number(w,test->steps);
    md_write(w,"}");
}

static void write_totals(MdWriter *w, size_t count, size_t agrees, size_t stopped) {
    md_write(w,"{\"検算件数\":");
    write_number(w,count);
    md_write(w,",\"一致件数\":");
    write_number(w,agrees);
    md_write(w,",\"停止件数\":");
    write_number(w,stopped);
    md_write(w,",\"検算一致\":");
    md_write(w,count == agrees ? "true" : "false");
    md_write(w,",\"範囲\":\"指定事例のみ\"}");
}

MdStatus md_code_run(const char *source, size_t source_bytes, const MdJson *input,
                     int options, MdCodeOperation operation, MdCodeResult *result) {
    if (!result) return MD_ERROR;
    memset(result,0,sizeof *result);
    char generated[CODE_SOURCE_LIMIT + 1];
    if (operation == MD_CODE_GENERATE) {
        const char *error = generate_source(input,options,generated,&source_bytes);
        if (error) {
            result->reason = error;
            return MD_OK;
        }
        source = generated;
    }
    result->reason = source_bytes > CODE_SOURCE_LIMIT ? resource_limit : unsupported;
    if (!source || !source_bytes || source_bytes > CODE_SOURCE_LIMIT ||
        memchr(source,'\0',source_bytes) || !md_utf8_valid(source,source_bytes)) return MD_OK;
    Reader reader = {0};
    reader.text = source;
    reader.bytes = source_bytes;
    int root = read_function(&reader);
    if (root < 0) {
        if (reader.limited) result->reason = resource_limit;
        return MD_OK;
    }
    MdWriter value = { result->value,0,sizeof result->value,true };
    MdWriter evidence = { result->evidence,0,sizeof result->evidence,true };
    if (operation == MD_CODE_GENERATE) {
        md_write(&value,"{\"コード\":");
        md_quote_n(&value,source,source_bytes);
        md_write(&value,",\"検算\":\"未実施\"}");
        md_write(&evidence,"{\"構造\":");
        write_signature(&evidence,&reader);
        md_write(&evidence,"}");
        result->reason = "CODE_GENERATED";
    } else if (operation == MD_CODE_INSPECT) {
        write_signature(&value,&reader);
        result->reason = "CODE_READ_READY";
    } else if (operation == MD_CODE_EVALUATE || operation == MD_CODE_VERIFY) {
        Test tests[CODE_CASES] = {0};
        size_t count = 0, limit = 0, agrees = 0, stopped = 0;
        const char *error = read_tests(&reader,input,options,operation,tests,&count,&limit);
        if (error) {
            result->reason = error;
            return MD_OK;
        }
        md_write(&evidence,"{\"構造\":");
        write_signature(&evidence,&reader);
        if (operation == MD_CODE_VERIFY) md_write(&evidence,",\"各試験\":[");
        for (size_t i = 0; i < count; ++i) {
            Test *test = &tests[i];
            test->reason = evaluate(&reader,root,test,limit,&test->actual);
            if (operation == MD_CODE_EVALUATE) {
                if (test->reason) {
                    result->evidence[0] = '\0';
                    result->reason = test->reason;
                    return MD_OK;
                }
                write_scalar(&value,test->actual);
                md_write(&evidence,",\"手数\":");
                write_number(&evidence,test->steps);
            } else {
                if (matched(test)) ++agrees;
                if (test->reason) ++stopped;
                if (i) md_write(&evidence,",");
                write_test(&evidence,test);
            }
        }
        if (operation == MD_CODE_EVALUATE) result->reason = "CODE_EVALUATED";
        else {
            md_write(&evidence,"]");
            write_totals(&value,count,agrees,stopped);
            result->reason = stopped ? "CODE_VERIFICATION_INCOMPLETE" :
                agrees == count ? "CODE_VERIFIED" : "CODE_VERIFICATION_MISMATCH";
        }
        md_write(&evidence,"}");
    } else return MD_ERROR;
    if (!value.ok || !evidence.ok) {
        result->value[0] = '\0';
        result->evidence[0] = '\0';
        result->reason = resource_limit;
    } else result->adopted = true;
    return MD_OK;
}
