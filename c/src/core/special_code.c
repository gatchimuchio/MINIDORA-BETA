#include "special_code.h"
#include "special_int.h"
#include "../common/artifact.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../data/language/code-identifiers.inc"

#define CODE_SOURCE_LIMIT 32768u
#define CODE_PARAMETERS 16
#define CODE_NODES 2048
#define CODE_DEPTH 40
#define CODE_NAME_LIMIT 64
#define CODE_UNICODE_NAME_LIMIT 80
#define CODE_VARIABLES CODE_NODES
#define CODE_ITEMS 2048
#define CODE_VALUE_NODES 4096
#define CODE_VALUE_TEXT 65536
#define CODE_STEPS_DEFAULT 50000
#define CODE_STEPS_LIMIT 200000

typedef struct { size_t begin, end; } Span;
typedef enum { INTEGER_VALUE, BOOLEAN_VALUE, NULL_VALUE, STRING_VALUE, LIST_VALUE,
               DICTIONARY_VALUE, RANGE_VALUE } ValueKind;
typedef struct {
    ValueKind kind;
    MdCodeInteger integer;
    const char *text;
    size_t first, length, height, cost;
} Scalar;

typedef enum {
    LITERAL, LARGE_LITERAL, ARGUMENT, POSITIVE, NEGATIVE, ABSOLUTE,
    ADD, SUBTRACT, MULTIPLY, POWER, FLOOR_DIVIDE, MODULO, MINIMUM, MAXIMUM,
    EQUAL, NOT_EQUAL, LESS, LESS_EQUAL, GREATER, GREATER_EQUAL,
    MEMBER_OF, NOT_MEMBER_OF, LOGICAL_NOT, LOGICAL_AND, LOGICAL_OR,
    CONDITIONAL, LIST_LITERAL, DICTIONARY_LITERAL, DICTIONARY_ITEM, SUBSCRIPT, CALL
} Expression;

typedef struct {
    Expression kind;
    int left, right, third, next;
    size_t depth, operator_offset;
    Scalar value;
} Node;

typedef enum { STORE, UPDATE, RETURN, ASSERT, IF, FOR, WHILE, BREAK, CONTINUE, PASS } StatementKind;
typedef struct {
    StatementKind kind;
    Expression operation;
    int slot, expression, body, alternative, next;
    Span span, value_span;
} Statement;
typedef struct {
    Span name;
    bool assigned, invoked;
} Variable;

typedef struct {
    const char *text;
    size_t bytes, at, used, parameters;
    size_t statement_count, variable_count, literal_bytes;
    size_t node_capacity, statement_capacity, variable_capacity, literal_capacity;
    int statement_root;
    bool limited, extended;
    char indent_char;
    Span name, names[CODE_PARAMETERS], returning;
    Node *nodes;
    Statement *statements;
    Variable *variables;
    char *literals;
} Reader;

static bool reader_prepare(Reader *r,const char *text,size_t bytes,bool extended) {
    if (!bytes) {
        r->limited=true;
        return false;
    }
    size_t capacity=bytes<CODE_NODES ? bytes : CODE_NODES;
    r->text=text;
    r->bytes=bytes;
    r->extended=extended;
    r->node_capacity=capacity;
    r->statement_capacity=capacity;
    r->variable_capacity=capacity;
    r->literal_capacity=bytes;
    r->nodes=malloc(capacity*sizeof *r->nodes);
    r->statements=malloc(capacity*sizeof *r->statements);
    r->variables=malloc(capacity*sizeof *r->variables);
    r->literals=malloc(bytes);
    if (!r->nodes || !r->statements || !r->variables || !r->literals) {
        free(r->nodes);
        free(r->statements);
        free(r->variables);
        free(r->literals);
        r->nodes=NULL;
        r->statements=NULL;
        r->variables=NULL;
        r->literals=NULL;
        r->limited=true;
        return false;
    }
    return true;
}

static void reader_release(Reader *r) {
    free(r->nodes);
    free(r->statements);
    free(r->variables);
    free(r->literals);
    r->nodes=NULL;
    r->statements=NULL;
    r->variables=NULL;
    r->literals=NULL;
}

typedef struct {
    Scalar value;
    const char *key;
    size_t key_bytes;
} ValueItem;
typedef struct {
    ValueItem items[CODE_VALUE_NODES];
    char strings[CODE_VALUE_TEXT];
    MdCodeIntegerArena integers;
    size_t used, text_used;
    bool limited;
} ValueStore;

typedef struct {
    Scalar arguments[CODE_PARAMETERS], expected, actual;
    size_t steps;
    const char *reason;
} Test;

static const char unsupported[] = "CODE_UNSUPPORTED";
static const char arguments_invalid[] = "CODE_ARGUMENTS_INVALID";
static const char domain_error[] = "CODE_DOMAIN_ERROR";
static const char assertion_failed[] = "CODE_ASSERTION_FAILED";
static const char resource_limit[] = "CODE_RESOURCE_LIMIT";

static Scalar boolean(bool state) {
    return (Scalar){ .kind=BOOLEAN_VALUE,.integer=md_int_small(state ? 1u : 0u) };
}

static bool numeric(const Scalar *value) {
    return value->kind==INTEGER_VALUE || value->kind==BOOLEAN_VALUE;
}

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

static uint32_t utf8_code(const char *text, size_t *bytes) {
    unsigned char beginning=(unsigned char)*text;
    if (beginning<0x80u) {
        *bytes=1;
        return beginning;
    }
    *bytes=beginning<0xe0u ? 2u : beginning<0xf0u ? 3u : 4u;
    uint32_t value=beginning&((1u<<(7u-*bytes))-1u);
    for (size_t i=1; i<*bytes; ++i)
        value=(value<<6)|((unsigned char)text[i]&0x3fu);
    return value;
}

static unsigned identifier_flags(uint32_t ch) {
    if (ch<128u) return identifier_start((char)ch) ? 3u : digit((char)ch) ? 1u : 0u;
    size_t lo=0, hi=sizeof code_xid/sizeof code_xid[0];
    while (lo<hi) {
        size_t mid=lo+(hi-lo)/2;
        if (ch<code_xid[mid].first) hi=mid;
        else if (ch>code_xid[mid].last) lo=mid+1;
        else return code_xid[mid].flags;
    }
    return 0;
}

static unsigned canonical_class(uint32_t ch) {
    size_t lo=0, hi=sizeof code_ccc/sizeof code_ccc[0];
    while (lo<hi) {
        size_t mid=lo+(hi-lo)/2;
        if (ch<code_ccc[mid].first) hi=mid;
        else if (ch>code_ccc[mid].last) lo=mid+1;
        else return code_ccc[mid].order;
    }
    return 0;
}

/* Algorithmic Hangul normalization, as defined in Unicode UAX #15. */
enum { HANGUL_S=0xac00, HANGUL_L=0x1100, HANGUL_V=0x1161, HANGUL_T=0x11a7,
       HANGUL_L_COUNT=19, HANGUL_V_COUNT=21, HANGUL_T_COUNT=28,
       HANGUL_N_COUNT=HANGUL_V_COUNT*HANGUL_T_COUNT,
       HANGUL_S_COUNT=HANGUL_L_COUNT*HANGUL_N_COUNT };

static uint32_t compose_code(uint32_t a, uint32_t b) {
    if (a-HANGUL_L<HANGUL_L_COUNT && b-HANGUL_V<HANGUL_V_COUNT)
        return HANGUL_S+((a-HANGUL_L)*HANGUL_V_COUNT+b-HANGUL_V)*HANGUL_T_COUNT;
    if (a-HANGUL_S<HANGUL_S_COUNT && (a-HANGUL_S)%HANGUL_T_COUNT==0 &&
        b>HANGUL_T && b-HANGUL_T<HANGUL_T_COUNT)
        return a+b-HANGUL_T;
    size_t lo=0, hi=sizeof code_composition/sizeof code_composition[0];
    while (lo<hi) {
        size_t mid=lo+(hi-lo)/2;
        uint32_t first=code_composition[mid].first, second=code_composition[mid].second;
        if (a<first || (a==first && b<second)) hi=mid;
        else if (a>first || (a==first && b>second)) lo=mid+1;
        else return code_composition[mid].code;
    }
    return 0;
}

typedef struct {
    uint32_t codes[CODE_UNICODE_NAME_LIMIT*CODE_UCD_IDENTIFIER_EXPANSION];
    size_t length;
} Decomposition;

static bool append_code(Decomposition *d, uint32_t code) {
    if (d->length==sizeof d->codes/sizeof d->codes[0]) return false;
    unsigned order=canonical_class(code);
    size_t at=d->length++;
    while (order && at>0 && canonical_class(d->codes[at-1])>order) {
        d->codes[at]=d->codes[at-1];
        --at;
    }
    d->codes[at]=code;
    return true;
}

static bool decompose_code(Decomposition *d, uint32_t code) {
    if (code-HANGUL_S<HANGUL_S_COUNT) {
        uint32_t offset=code-HANGUL_S, tail=offset%HANGUL_T_COUNT;
        return append_code(d,HANGUL_L+offset/HANGUL_N_COUNT) &&
               append_code(d,HANGUL_V+(offset%HANGUL_N_COUNT)/HANGUL_T_COUNT) &&
               (!tail || append_code(d,HANGUL_T+tail));
    }
    size_t lo=0, hi=sizeof code_decomposition/sizeof code_decomposition[0];
    while (lo<hi) {
        size_t mid=lo+(hi-lo)/2;
        if (code<code_decomposition[mid].code) hi=mid;
        else if (code>code_decomposition[mid].code) lo=mid+1;
        else {
            uint32_t second=code_decomposition[mid].second;
            return decompose_code(d,code_decomposition[mid].first) &&
                   (!second || decompose_code(d,second));
        }
    }
    return append_code(d,code);
}

/* Reject spelling changes caused by compatibility mapping, reordering or composition.
 * Single-code-point NFKC "No" values are excluded by the generated XID table. */
static bool canonical_name(const char *text, size_t bytes) {
    size_t ascii=0;
    while (ascii<bytes && (unsigned char)text[ascii]<128u) ++ascii;
    if (ascii==bytes) return true;
    Decomposition decomposition={0};
    uint32_t original[CODE_UNICODE_NAME_LIMIT];
    size_t count=0;
    for (size_t at=0; at<bytes;) {
        size_t width;
        uint32_t code=utf8_code(text+at,&width);
        if (count==CODE_UNICODE_NAME_LIMIT || !decompose_code(&decomposition,code)) return false;
        original[count++]=code;
        at+=width;
    }
    size_t out=0, starter=SIZE_MAX;
    unsigned previous_class=0;
    for (size_t i=0; i<decomposition.length; ++i) {
        uint32_t code=decomposition.codes[i];
        unsigned order=canonical_class(code);
        uint32_t combined=starter!=SIZE_MAX && (!previous_class || previous_class<order)
            ? compose_code(decomposition.codes[starter],code) : 0;
        if (combined) decomposition.codes[starter]=combined;
        else {
            if (!order) starter=out;
            decomposition.codes[out++]=code;
            previous_class=order;
        }
    }
    return out==count && memcmp(original,decomposition.codes,count*sizeof original[0])==0;
}

/* The math grammar shares the existing canonical identifier character data.
 * Language-specific keywords and identifier length are checked by the caller. */
bool md_code_canonical_identifier(const char *text,size_t bytes)
{
    if (!text || !bytes || bytes>4u*CODE_UNICODE_NAME_LIMIT || !md_utf8_valid(text,bytes) ||
        (bytes>=2u && text[0]=='_' && text[1]=='_')) return false;
    size_t count=0;
    for (size_t offset=0;offset<bytes;) {
        size_t width;
        uint32_t code=utf8_code(text+offset,&width);
        if (count==CODE_UNICODE_NAME_LIMIT || !(identifier_flags(code)&(count ? 1u : 2u))) return false;
        ++count;
        offset+=width;
    }
    return canonical_name(text,bytes);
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

static bool keyword(Reader *r, const char *word) {
    size_t saved=r->at;
    if (symbol(r,word) && !identifier_start(current(r)) && !digit(current(r)) &&
        (unsigned char)current(r)<128) return true;
    r->at=saved;
    return false;
}

static Span identifier(Reader *r) {
    horizontal_space(r);
    Span name = { r->at, r->at };
    if (r->extended) {
        size_t count=0;
        while (r->at<r->bytes) {
            size_t width;
            uint32_t code=utf8_code(r->text+r->at,&width);
            if (!(identifier_flags(code)&(count ? 1u : 2u))) break;
            ++count;
            r->at+=width;
        }
        name.end=r->at;
        if (count>CODE_UNICODE_NAME_LIMIT) r->limited=true;
        return name;
    }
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

static int variable(Reader *r, Span name) {
    for (size_t i=0; i<r->variable_count; ++i)
        if (same_name(r,r->variables[i].name,r->text+name.begin,name.end-name.begin))
            return (int)i;
    if (r->variable_count==r->variable_capacity) {
        r->limited=true;
        return -1;
    }
    int i=(int)r->variable_count++;
    r->variables[i]=(Variable){.name=name};
    return i;
}

static bool variable_name(const Reader *r, Span name) {
    static const char *const keywords[] = {
        "False","None","True","and","as","assert","async","await","break",
        "class","continue","def","del","elif","else","except","finally","for",
        "from","global","if","import","in","is","lambda","nonlocal","not",
        "or","pass","raise","return","try","while","with","yield"
    };
    if (r->limited || name.begin == name.end) return false;
    if (r->extended && name.end-name.begin>=2 &&
        r->text[name.begin]=='_' && r->text[name.begin+1]=='_') return false;
    for (size_t i = 0; i < sizeof keywords / sizeof keywords[0]; ++i)
        if (is_word(r,name,keywords[i])) return false;
    return !r->extended || canonical_name(r->text+name.begin,name.end-name.begin);
}

static int digit_value(char ch) {
    if (digit(ch)) return ch-'0';
    if (ch>='a' && ch<='f') return ch-'a'+10;
    if (ch>='A' && ch<='F') return ch-'A'+10;
    return -1;
}

static int node(Reader *r, Expression kind, int left, int right, Scalar value) {
    size_t left_depth = left < 0 || kind == ARGUMENT ? 0 : r->nodes[left].depth;
    size_t right_depth = right < 0 ? 0 : r->nodes[right].depth;
    size_t depth = 1 + (left_depth > right_depth ? left_depth : right_depth);
    if (r->used == r->node_capacity || depth > CODE_DEPTH) {
        r->limited = true;
        return -1;
    }
    int i = (int)r->used++;
    r->nodes[i] = (Node){ kind,left,right,-1,-1,depth,0,value };
    return i;
}

static int expression(Reader *r, unsigned precedence, unsigned depth);

enum { PREC_OR=2, PREC_AND=3, PREC_COMPARE=4, PREC_ADD=5, PREC_MULTIPLY=6 };

typedef enum { CALL_ABS, CALL_MIN, CALL_MAX, CALL_LEN, CALL_SUM, CALL_SORTED,
               CALL_LIST, CALL_RANGE, CALL_ALL, CALL_ANY } Builtin;
static const char *const builtin_names[]={
    "abs","min","max","len","sum","sorted","list","range","all","any"
};

static bool codepoint(Reader *r, uint32_t ch) {
    if (ch>0x10ffffu || (ch>=0xd800u && ch<=0xdfffu)) return false;
    unsigned size=ch<0x80u ? 1u : ch<0x800u ? 2u : ch<0x10000u ? 3u : 4u;
    if (size>r->literal_capacity-r->literal_bytes) {
        r->limited=true;
        return false;
    }
    char *dest=r->literals+r->literal_bytes;
    r->literal_bytes+=size;
    for (unsigned i=size; i>1; --i) {
        dest[i-1]=(char)(0x80u|(ch&0x3fu));
        ch>>=6;
    }
    static const unsigned initial[]={0,0,0xc0u,0xe0u,0xf0u};
    dest[0]=(char)(initial[size]|ch);
    return true;
}

static bool string_escape(Reader *r) {
    char escape=current(r);
    if (!escape) return false;
    ++r->at;
    static const char names[]="\\'\"abfnrtv";
    static const char codes[]="\\'\"\a\b\f\n\r\t\v";
    const char *matched=strchr(names,escape);
    if (matched) return codepoint(r,(unsigned char)codes[matched-names]);
    if (newline(escape)) {
        if (escape=='\r' && current(r)=='\n') ++r->at;
        return true;
    }
    if (escape>='0' && escape<='7') {
        uint32_t ch=(uint32_t)(escape-'0');
        for (unsigned i=0; i<2 && current(r)>='0' && current(r)<='7'; ++i)
            ch=ch*8u+(uint32_t)(r->text[r->at++]-'0');
        return codepoint(r,ch);
    }
    unsigned hex=escape=='x' ? 2u : escape=='u' ? 4u : escape=='U' ? 8u : 0u;
    if (!hex) return false;
    uint32_t ch=0;
    for (unsigned i=0; i<hex; ++i) {
        int d=digit_value(current(r));
        if (d<0) return false;
        ++r->at;
        ch=(ch<<4)|(unsigned)d;
    }
    return codepoint(r,ch);
}

static int string_literal(Reader *r, bool raw) {
    char quote=current(r);
    ++r->at;
    size_t begin=r->literal_bytes;
    bool triple=r->bytes-r->at>=2 && r->text[r->at]==quote && r->text[r->at+1]==quote;
    if (triple) r->at+=2;
    while (r->at<r->bytes) {
        char ch=r->text[r->at++];
        if (ch==quote && (!triple || (r->bytes-r->at>=2 &&
            r->text[r->at]==quote && r->text[r->at+1]==quote))) {
            if (triple) r->at+=2;
            return node(r,LITERAL,-1,-1,(Scalar){ .kind=STRING_VALUE,
                        .text=r->literals+begin,.length=r->literal_bytes-begin });
        }
        if (newline(ch) && !triple) return -1;
        if (ch=='\\' && !raw) {
            if (!string_escape(r)) return -1;
            continue;
        }
        if (r->literal_bytes==r->literal_capacity) {
            r->limited=true;
            return -1;
        }
        r->literals[r->literal_bytes++]=ch;
        if (raw && ch=='\\' && r->at<r->bytes) {
            if (r->literal_bytes==r->literal_capacity) {
                r->limited=true;
                return -1;
            }
            r->literals[r->literal_bytes++]=r->text[r->at++];
        }
    }
    return -1;
}

static int expression_list(Reader *r, const char *ending, bool dict,
                           unsigned depth, size_t *count) {
    int first=-1, previous=-1;
    *count=0;
    if (symbol(r,ending)) return first;
    do {
        if (symbol(r,ending)) return first;
        int item=expression(r,1,depth+1);
        if (item<0) return -2;
        if (dict) {
            if (!symbol(r,":")) return -2;
            int value=expression(r,1,depth+1);
            if (value<0) return -2;
            item=node(r,DICTIONARY_ITEM,item,value,(Scalar){0});
            if (item<0) return -2;
        }
        if (first<0) first=item;
        else r->nodes[previous].next=item;
        previous=item;
        ++*count;
    } while (symbol(r,","));
    return symbol(r,ending) ? first : -2;
}

static int native_call(Reader *r, Span name, unsigned depth) {
    size_t which=0;
    while (which<sizeof builtin_names/sizeof builtin_names[0] &&
           !is_word(r,name,builtin_names[which])) ++which;
    if (which==sizeof builtin_names/sizeof builtin_names[0] ||
        same_name(r,r->name,r->text+name.begin,name.end-name.begin)) return -1;
    int slot=variable(r,name);
    if (slot<0) return -1;
    r->variables[slot].invoked=true;
    size_t count=0;
    int args=expression_list(r,")",false,depth,&count);
    if (args<-1) return -1;
    int call=node(r,CALL,args,-1,(Scalar){ .first=which,.length=count });
    return call;
}

static int integer_literal(Reader *r) {
    unsigned base=10;
    bool leading_zero=current(r)=='0';
    if (r->extended && leading_zero && r->at+1<r->bytes) {
        switch (r->text[r->at+1]) {
            case 'b': case 'B': base=2; break;
            case 'o': case 'O': base=8; break;
            case 'x': case 'X': base=16; break;
            default: break;
        }
        if (base!=10) {
            r->at+=2;
            if (current(r)=='_') ++r->at;
        }
    }
    const MdCodeInteger legacy_max=md_int_small((uint64_t)INT64_MAX+1u);
    MdCodeInteger amount={0};
    size_t digits=0;
    for (int next=digit_value(current(r)); next>=0 && (unsigned)next<base;
         next=digit_value(current(r))) {
        if (!md_int_accumulate(NULL,&amount,base,(uint32_t)next) ||
            (!r->extended && md_int_compare(&amount,&legacy_max)>0) ||
            (r->extended && digits==80)) {
            r->limited=true;
            return -1;
        }
        ++digits;
        ++r->at;
        if (current(r)=='_' && r->at+1<r->bytes) {
            int following=digit_value(r->text[r->at+1]);
            if (following>=0 && (unsigned)following<base) ++r->at;
        }
    }
    if (!digits || (base==10 && leading_zero && !md_int_is_zero(&amount))) return -1;
    Expression kind=!r->extended && !md_int_fits_i64(&amount) ? LARGE_LITERAL : LITERAL;
    return node(r,kind,-1,-1,(Scalar){ .integer=amount });
}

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

static int atom(Reader *r, unsigned depth, bool allow_not);

static int primary(Reader *r, unsigned depth) {
    char ch=current(r);
    if (symbol(r,"(")) {
        int inner=expression(r,1,depth+1);
        return inner>=0 && symbol(r,")") ? inner : -1;
    }
    if (digit(ch)) return integer_literal(r);
    if (r->extended) {
        if (ch=='[' || ch=='{') {
            ++r->at;
            size_t count=0;
            int list=expression_list(r,ch=='[' ? "]" : "}",ch=='{',depth,&count);
            if (list<-1) return -1;
            return node(r,ch=='[' ? LIST_LITERAL : DICTIONARY_LITERAL,list,-1,
                        (Scalar){ .length=count });
        }
        if (ch=='"' || ch=='\'') return string_literal(r,false);
        if ((ch=='r' || ch=='R' || ch=='u' || ch=='U') && r->at+1<r->bytes &&
            (r->text[r->at+1]=='\'' || r->text[r->at+1]=='"')) {
            ++r->at;
            return string_literal(r,ch=='r' || ch=='R');
        }
    }
    Span name=identifier(r);
    if (name.begin==name.end || r->limited) return -1;
    if (is_word(r,name,"True")) return node(r,LITERAL,-1,-1,boolean(true));
    if (is_word(r,name,"False")) return node(r,LITERAL,-1,-1,boolean(false));
    if (r->extended) {
        if (is_word(r,name,"None")) return node(r,LITERAL,-1,-1,(Scalar){ .kind=NULL_VALUE });
        if (!variable_name(r,name)) return -1;
        if (symbol(r,"(")) return native_call(r,name,depth+1);
        int slot=variable(r,name);
        return slot>=0 ? node(r,ARGUMENT,slot,-1,(Scalar){0}) : -1;
    }
    int index=parameter(r,r->text+name.begin,name.end-name.begin);
    if (index>=0) return node(r,ARGUMENT,index,-1,(Scalar){0});
    return symbol(r,"(") ? builtin_call(r,name,depth+1) : -1;
}

static int atom(Reader *r, unsigned depth, bool allow_not) {
    if (depth > CODE_DEPTH) {
        r->limited = true;
        return -1;
    }
    horizontal_space(r);
    if (r->extended && allow_not && keyword(r,"not")) {
        int child=expression(r,PREC_COMPARE,depth+1);
        return child>=0 ? node(r,LOGICAL_NOT,child,-1,(Scalar){0}) : -1;
    }
    char ch = current(r);
    if (ch == '+' || ch == '-') {
        ++r->at;
        int child = atom(r,depth + 1,false);
        if (child < 0) return -1;
        if (ch == '-' && r->nodes[child].kind == LARGE_LITERAL) {
            Scalar value=r->nodes[child].value;
            md_int_negate(&value.integer);
            return node(r,LITERAL,-1,-1,value);
        }
        return node(r,ch == '+' ? POSITIVE : NEGATIVE,child,-1,(Scalar){0});
    }
    int value=primary(r,depth);
    while (r->extended && value>=0 && symbol(r,"[")) {
        int key=expression(r,1,depth+1);
        if (key<0 || !symbol(r,"]")) return -1;
        value=node(r,SUBSCRIPT,value,key,(Scalar){0});
    }
    if (r->extended && value>=0 && symbol(r,"**")) {
        int exponent=atom(r,depth+1,false);
        if (exponent<0) return -1;
        value=node(r,POWER,value,exponent,(Scalar){0});
    }
    return value;
}

typedef struct {
    const char *symbol;
    unsigned precedence;
    Expression kind;
} Operator;

static const Operator *read_operator(Reader *r) {
    static const Operator operators[] = {
        { "==", PREC_COMPARE, EQUAL }, { "!=", PREC_COMPARE, NOT_EQUAL },
        { "<=", PREC_COMPARE, LESS_EQUAL }, { ">=", PREC_COMPARE, GREATER_EQUAL },
        { "<", PREC_COMPARE, LESS }, { ">", PREC_COMPARE, GREATER },
        { "+", PREC_ADD, ADD }, { "-", PREC_ADD, SUBTRACT }, { "*", PREC_MULTIPLY, MULTIPLY },
        { "//", PREC_MULTIPLY, FLOOR_DIVIDE }, { "%", PREC_MULTIPLY, MODULO }
    };
    static const Operator words[]={
        {"in",PREC_COMPARE,MEMBER_OF},{"not",PREC_COMPARE,NOT_MEMBER_OF},
        {"and",PREC_AND,LOGICAL_AND},{"or",PREC_OR,LOGICAL_OR}
    };
    for (size_t i = 0; i < sizeof operators / sizeof operators[0]; ++i)
        if (symbol(r,operators[i].symbol)) return &operators[i];
    if (r->extended) {
        size_t saved=r->at;
        for (size_t i=0; i<sizeof words/sizeof words[0]; ++i) {
            if (keyword(r,words[i].symbol) &&
                (words[i].kind!=NOT_MEMBER_OF || keyword(r,"in"))) return &words[i];
            r->at=saved;
        }
    }
    return NULL;
}

static int expression(Reader *r, unsigned precedence, unsigned depth) {
    int left=atom(r,depth,precedence<=PREC_COMPARE);
    int chain=-1;
    while (left >= 0) {
        size_t previous = r->at;
        const Operator *op = read_operator(r);
        if (!op || op->precedence < precedence) {
            r->at = previous;
            break;
        }
        size_t operator_end = r->at;
        int right = expression(r,op->precedence + 1,depth + 1);
        if (right < 0) return -1;
        if (chain>=0 && op->precedence==PREC_COMPARE) {
            if (!r->extended) return -1;
            int tail=node(r,op->kind,r->nodes[chain].right,right,(Scalar){0});
            if (tail<0) return -1;
            r->nodes[chain].third=tail;
            chain=tail;
        } else {
            left=node(r,op->kind,left,right,(Scalar){0});
            if (left >= 0 && op->precedence==PREC_COMPARE)
                r->nodes[left].operator_offset=operator_end-strlen(op->symbol);
            chain=op->precedence==PREC_COMPARE ? left : -1;
        }
    }
    if (left>=0 && r->extended && precedence==1 && keyword(r,"if")) {
        int condition=expression(r,PREC_OR,depth+1);
        if (condition<0 || !keyword(r,"else")) return -1;
        int alternative=expression(r,1,depth+1);
        if (alternative<0) return -1;
        left=node(r,CONDITIONAL,condition,left,(Scalar){0});
        if (left>=0) r->nodes[left].third=alternative;
    }
    return left;
}

static size_t indent(Reader *r, size_t *token) {
    size_t start=r->at, end=start;
    while (end<r->bytes && horizontal(r->text[end])) {
        if (!r->indent_char) r->indent_char=r->text[end];
        if (r->text[end]!=r->indent_char) return SIZE_MAX;
        ++end;
    }
    *token=end;
    return end-start;
}

static bool following(Reader *r, size_t level, const char *name) {
    blank_lines(r);
    size_t saved=r->at, token;
    if (indent(r,&token)!=level) return false;
    r->at=token;
    if (keyword(r,name)) return true;
    r->at=saved;
    return false;
}

static int read_suite(Reader *r, size_t parent, unsigned depth, unsigned loops, bool function);
static int read_inline_suite(Reader *r, unsigned depth, unsigned loops, bool docstring);

static void finish_span(const Reader *r, Span *span) {
    span->end=r->at;
    while (span->end>span->begin && horizontal(r->text[span->end-1])) --span->end;
}

static int read_body(Reader *r, size_t level, unsigned depth, unsigned loops, Span *span) {
    if (!symbol(r,":")) return -1;
    finish_span(r,span);
    horizontal_space(r);
    if (end_of_line(r)) return read_suite(r,level,depth+1,loops,false);
    return r->extended ? read_inline_suite(r,depth+1,loops,false) : -1;
}

static int read_statement(Reader *r, size_t level, unsigned depth,
                          unsigned loops, bool docstring, bool elif,
                          bool semicolon_suite, bool simple_only) {
    if (r->statement_count==r->statement_capacity || depth>CODE_DEPTH) {
        r->limited=true;
        return -1;
    }
    int index=(int)r->statement_count++;
    Statement s={.slot=-1,.expression=-1,.body=-1,.alternative=-1,.next=-1,
                 .span={r->at,r->at}};
    if (!simple_only && keyword(r,elif ? "elif" : "if")) {
        s.kind=IF;
        s.expression=expression(r,1,1);
        if (s.expression<0) return -1;
        s.body=read_body(r,level,depth,loops,&s.span);
        if (s.body<0) return -1;
        if (following(r,level,"elif")) {
            r->at-=4;
            s.alternative=read_statement(r,level,depth+1,loops,false,true,false,false);
            if (s.alternative<0) return -1;
        } else if (following(r,level,"else")) {
            Span ignored={r->at,r->at};
            s.alternative=read_body(r,level,depth,loops,&ignored);
            if (s.alternative<0) return -1;
        }
    } else if (!simple_only && keyword(r,"for")) {
        s.kind=FOR;
        Span name=identifier(r);
        if (!variable_name(r,name) || !keyword(r,"in")) return -1;
        s.slot=variable(r,name);
        if (s.slot<0) return -1;
        r->variables[s.slot].assigned=true;
        s.expression=expression(r,1,1);
        if (s.expression<0) return -1;
        s.body=read_body(r,level,depth,loops+1,&s.span);
        if (s.body<0) return -1;
        if (following(r,level,"else")) {
            Span ignored={r->at,r->at};
            s.alternative=read_body(r,level,depth,loops,&ignored);
            if (s.alternative<0) return -1;
        }
    } else if (!simple_only && keyword(r,"while")) {
        s.kind=WHILE;
        s.expression=expression(r,1,1);
        if (s.expression<0) return -1;
        s.body=read_body(r,level,depth,loops+1,&s.span);
        if (s.body<0) return -1;
        if (following(r,level,"else")) {
            Span ignored={r->at,r->at};
            s.alternative=read_body(r,level,depth,loops,&ignored);
            if (s.alternative<0) return -1;
        }
    } else {
        if (keyword(r,"assert")) {
            s.kind=ASSERT;
            s.expression=expression(r,1,1);
            if (s.expression<0) return -1;
            if (symbol(r,",")) {
                s.alternative=expression(r,1,1);
                if (s.alternative<0) return -1;
            }
        } else if (keyword(r,"return")) {
            s.kind=RETURN;
            horizontal_space(r);
            s.value_span.begin=r->at;
            if (current(r)=='#' || !current(r) || newline(current(r)))
                s.expression=node(r,LITERAL,-1,-1,(Scalar){.kind=NULL_VALUE});
            else s.expression=expression(r,1,1);
            if (s.expression<0) return -1;
            finish_span(r,&s.value_span);
            if (!r->returning.end && s.value_span.end>s.value_span.begin)
                r->returning=s.value_span;
        } else if (keyword(r,"break") || keyword(r,"continue")) {
            if (!loops) return -1;
            s.kind=r->text[s.span.begin]=='b' ? BREAK : CONTINUE;
        } else if (keyword(r,"pass")) {
            s.kind=PASS;
        } else {
            Span name=identifier(r);
            if (name.begin==name.end || (docstring && (is_word(r,name,"r") ||
                is_word(r,name,"u") || is_word(r,name,"R") || is_word(r,name,"U")) &&
                (current(r)=='\'' || current(r)=='"'))) {
                if (!docstring) return -1;
                r->at=s.span.begin;
                int literal=expression(r,1,1);
                if (literal<0 || r->nodes[literal].kind!=LITERAL ||
                    r->nodes[literal].value.kind!=STRING_VALUE) return -1;
                s.kind=PASS;
            } else {
                static const struct { const char *token; Expression operation; } assign[]={
                    {"+=",ADD},{"-=",SUBTRACT},{"**=",POWER},{"*=",MULTIPLY},{"//=",FLOOR_DIVIDE},
                    {"%=",MODULO},{"=",LITERAL}
                };
                if (!variable_name(r,name)) return -1;
                size_t operation=0;
                while (operation<sizeof assign/sizeof assign[0] &&
                       !symbol(r,assign[operation].token)) ++operation;
                if (operation==sizeof assign/sizeof assign[0]) return -1;
                s.operation=assign[operation].operation;
                s.kind=s.operation==LITERAL ? STORE : UPDATE;
                s.slot=variable(r,name);
                if (s.slot<0) return -1;
                r->variables[s.slot].assigned=true;
                s.expression=expression(r,1,1);
                if (s.expression<0) return -1;
            }
        }
        finish_span(r,&s.span);
        horizontal_space(r);
        if (semicolon_suite) {
            char ch=current(r);
            if (ch!=';' && ch!='#' && !newline(ch) && ch!='\0') return -1;
        } else if (!end_of_line(r)) return -1;
    }
    r->statements[index]=s;
    return index;
}

static int read_inline_suite(Reader *r, unsigned depth, unsigned loops, bool docstring) {
    int first=-1,last=-1;
    for (;;) {
        int item=read_statement(r,0,depth,loops,docstring && first<0,false,true,true);
        if (item<0) return -1;
        if (first<0) first=item;
        else r->statements[last].next=item;
        last=item;
        horizontal_space(r);
        if (current(r)!=';') return first;
        ++r->at;
        horizontal_space(r);
        char ch=current(r);
        if (ch=='#' || newline(ch) || ch=='\0') return first;
    }
}

static int read_suite(Reader *r, size_t parent, unsigned depth, unsigned loops, bool function) {
    if (depth>CODE_DEPTH) {
        r->limited=true;
        return -1;
    }
    blank_lines(r);
    size_t token, level=indent(r,&token);
    if (level==SIZE_MAX || level<=parent) return -1;
    int first=-1, last=-1;
    while (r->at<r->bytes) {
        size_t next=indent(r,&token);
        if (next<level) break;
        if (next!=level) return -1;
        r->at=token;
        int item=read_statement(r,level,depth,loops,function && first<0,false,false,false);
        if (item<0) return -1;
        if (first<0) first=item;
        else r->statements[last].next=item;
        last=item;
        blank_lines(r);
    }
    return first;
}

static bool bindings_valid(const Reader *r) {
    for (size_t i=0; i<r->variable_count; ++i)
        if (r->variables[i].assigned && r->variables[i].invoked) return false;
    return true;
}

static int read_function(Reader *r) {
    r->statement_root=-1;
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
    if (r->extended) {
        for (size_t i=0; i<r->parameters; ++i) {
            int slot=variable(r,r->names[i]);
            if (slot<0) return -1;
            r->variables[slot].assigned=true;
        }
    }
    if (!symbol(r,":")) return -1;
    horizontal_space(r);
    if (r->extended && current(r)!='#' && !newline(current(r))) {
        int suite=read_inline_suite(r,1,0,true);
        blank_lines(r);
        if (suite<0 || r->at!=r->bytes || !bindings_valid(r)) return -1;
        if (r->statement_count==1 && r->statements[suite].kind==RETURN)
            return r->statements[suite].expression;
        r->statement_root=suite;
        return 0;
    }
    if (current(r) == '#' || newline(current(r))) {
        if (!end_of_line(r)) return -1;
        if (r->extended) {
            int suite=read_suite(r,0,1,0,true);
            blank_lines(r);
            if (suite<0 || r->at!=r->bytes || !bindings_valid(r)) return -1;
            if (r->statement_count==1 && r->statements[suite].kind==RETURN)
                return r->statements[suite].expression;
            r->statement_root=suite;
            return 0;
        }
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
    return r->at == r->bytes && (!r->extended || bindings_valid(r)) ? root : -1;
}

static const char *arithmetic(ValueStore *store, Expression kind, const MdCodeInteger *a,
                              const MdCodeInteger *b, bool extended, Scalar *result) {
    MdCodeIntegerArena *arena=store ? &store->integers : NULL;
    MdCodeInteger value;
    switch (kind) {
        case ADD:
            if (!md_int_add(arena,a,b,&value)) return resource_limit;
            break;
        case SUBTRACT: {
            MdCodeInteger other=*b;
            md_int_negate(&other);
            if (!md_int_add(arena,a,&other,&value)) return resource_limit;
            break;
        }
        case MULTIPLY:
            if (!md_int_multiply(arena,a,b,&value)) return resource_limit;
            break;
        case POWER:
            if (b->negative) return domain_error;
            if (!md_int_power(arena,a,b,&value)) return resource_limit;
            break;
        case FLOOR_DIVIDE:
        case MODULO: {
            if (md_int_is_zero(b)) return domain_error;
            MdCodeInteger quotient,remainder;
            if (!md_int_floor_divmod(arena,a,b,&quotient,&remainder)) return resource_limit;
            value=kind==FLOOR_DIVIDE ? quotient : remainder;
            break;
        }
        case POSITIVE: value=*a; break;
        case ABSOLUTE:
            value=*a;
            value.negative=false;
            break;
        case NEGATIVE:
            value=*a;
            md_int_negate(&value);
            break;
        default: return unsupported;
    }
    if (!extended && !md_int_fits_i64(&value)) return resource_limit;
    *result=(Scalar){ .integer=value };
    return NULL;
}

static const char *compare(Expression kind, int order, Scalar *result) {
    bool value;
    switch (kind) {
        case EQUAL: value = order == 0; break;
        case NOT_EQUAL: value = order != 0; break;
        case LESS: value = order < 0; break;
        case LESS_EQUAL: value = order <= 0; break;
        case GREATER: value = order > 0; break;
        case GREATER_EQUAL: value = order >= 0; break;
        default: return unsupported;
    }
    *result=boolean(value);
    return NULL;
}

static bool reserve_items(ValueStore *store, ValueKind kind, size_t count, Scalar *result) {
    if (count>CODE_ITEMS || count>CODE_VALUE_NODES-store->used) {
        store->limited=true;
        return false;
    }
    *result=(Scalar){ .kind=kind,.first=store->used,.length=count };
    store->used+=count;
    return true;
}

static bool aggregate_limit(ValueStore *store, Scalar *value) {
    value->cost=1;
    value->height=1;
    for (size_t i=0; i<value->length; ++i) {
        const Scalar *item=&store->items[value->first+i].value;
        size_t cost=item->cost ? item->cost : 1;
        if (cost>CODE_VALUE_NODES-value->cost || item->height>=16) {
            store->limited=true;
            return false;
        }
        value->cost+=cost;
        if (item->height+1>value->height) value->height=item->height+1;
    }
    return true;
}

static char *reserve_text(ValueStore *store, size_t bytes, Scalar *result) {
    if (bytes>CODE_VALUE_TEXT-store->text_used) {
        store->limited=true;
        return NULL;
    }
    char *dest=store->strings+store->text_used;
    store->text_used+=bytes;
    *result=(Scalar){ .kind=STRING_VALUE,.text=dest,.length=bytes };
    return dest;
}

static size_t rune_bytes(const char *text) {
    unsigned char ch=(unsigned char)*text;
    return ch<0x80u ? 1u : ch<0xe0u ? 2u : ch<0xf0u ? 3u : 4u;
}

static size_t text_length(const Scalar *value) {
    size_t size=0;
    for (size_t at=0; at<value->length; at+=rune_bytes(value->text+at)) ++size;
    return size;
}

static bool truth(const Scalar *value) {
    if (numeric(value)) return !md_int_is_zero(&value->integer);
    return value->kind!=NULL_VALUE && value->length!=0;
}

static bool series(const Scalar *value) {
    return value->kind==LIST_VALUE || value->kind==RANGE_VALUE;
}

static bool iterable(const Scalar *value) {
    return series(value) || value->kind==DICTIONARY_VALUE || value->kind==STRING_VALUE;
}

static size_t iterable_length(const Scalar *value) {
    return value->kind==STRING_VALUE ? text_length(value) : value->length;
}

static Scalar item_at(const ValueStore *store, const Scalar *value, size_t index) {
    if (value->kind==STRING_VALUE) {
        size_t pos=0;
        for (size_t i=0; i<index; ++i) pos+=rune_bytes(value->text+pos);
        return (Scalar){ .kind=STRING_VALUE,.text=value->text+pos,
                         .length=rune_bytes(value->text+pos) };
    }
    const ValueItem *item=&store->items[value->first+index];
    if (value->kind==DICTIONARY_VALUE)
        return (Scalar){ .kind=STRING_VALUE,.text=item->key,.length=item->key_bytes };
    return item->value;
}

static const ValueItem *map_entry(const ValueStore *store, const Scalar *map, const Scalar *key) {
    for (size_t i=0; i<map->length; ++i) {
        const ValueItem *entry=&store->items[map->first+i];
        if (entry->key_bytes==key->length && !memcmp(entry->key,key->text,key->length)) return entry;
    }
    return NULL;
}

static bool equals(const ValueStore *store, const Scalar *a, const Scalar *b, bool strict) {
    if (numeric(a) && numeric(b))
        return (!strict || a->kind==b->kind) && md_int_compare(&a->integer,&b->integer)==0;
    if ((a->kind!=b->kind && !(strict && series(a) && series(b))) || a->length!=b->length)
        return false;
    if (a->kind==NULL_VALUE) return true;
    if (a->kind==STRING_VALUE) return memcmp(a->text,b->text,a->length)==0;
    if (a->kind==DICTIONARY_VALUE) {
        for (size_t i=0; i<a->length; ++i) {
            Scalar key=item_at(store,a,i);
            const ValueItem *other=map_entry(store,b,&key);
            if (!other || !equals(store,&store->items[a->first+i].value,&other->value,strict))
                return false;
        }
        return true;
    }
    if (!series(a)) return false;
    for (size_t i=0; i<a->length; ++i)
        if (!equals(store,&store->items[a->first+i].value,&store->items[b->first+i].value,strict))
            return false;
    return true;
}

static int size_order(size_t a, size_t b) {
    return a<b ? -1 : a>b ? 1 : 0;
}

static bool ordered(const ValueStore *store, const Scalar *a, const Scalar *b, int *out) {
    if (numeric(a) && numeric(b)) {
        *out=md_int_compare(&a->integer,&b->integer);
        return true;
    }
    if (a->kind==STRING_VALUE && b->kind==STRING_VALUE) {
        size_t n=a->length<b->length ? a->length : b->length;
        int cmp=memcmp(a->text,b->text,n);
        *out=cmp ? cmp : size_order(a->length,b->length);
        return true;
    }
    if (a->kind!=LIST_VALUE || b->kind!=LIST_VALUE) return false;
    size_t n=a->length<b->length ? a->length : b->length;
    for (size_t i=0; i<n; ++i) {
        const Scalar *left=&store->items[a->first+i].value, *right=&store->items[b->first+i].value;
        if (!equals(store,left,right,false)) return ordered(store,left,right,out);
    }
    *out=size_order(a->length,b->length);
    return true;
}

static bool contains(const ValueStore *store, const Scalar *container,
                     const Scalar *value, bool *found) {
    *found=false;
    if (container->kind==DICTIONARY_VALUE) {
        *found=value->kind==STRING_VALUE && map_entry(store,container,value)!=NULL;
        return true;
    }
    if (container->kind==STRING_VALUE) {
        if (value->kind!=STRING_VALUE) return false;
        if (value->length>container->length) return true;
        for (size_t i=0; i<=container->length-value->length; ++i)
            if (!memcmp(container->text+i,value->text,value->length)) {
                *found=true;
                break;
            }
        return true;
    }
    if (!series(container) || (container->kind==RANGE_VALUE && !numeric(value))) return false;
    for (size_t i=0; i<container->length; ++i)
        if (equals(store,&store->items[container->first+i].value,value,false)) {
            *found=true;
            break;
        }
    return true;
}

static const char *comparison(const ValueStore *store, Expression kind,
                               const Scalar *a, const Scalar *b, Scalar *result) {
    if (kind==EQUAL || kind==NOT_EQUAL) {
        *result=boolean(equals(store,a,b,false)==(kind==EQUAL));
        return NULL;
    }
    if (kind==MEMBER_OF || kind==NOT_MEMBER_OF) {
        bool found;
        if (!contains(store,b,a,&found)) return domain_error;
        *result=boolean(found==(kind==MEMBER_OF));
        return NULL;
    }
    int order;
    if (!ordered(store,a,b,&order)) return domain_error;
    return compare(kind,order,result);
}

typedef struct { Scalar value; bool bound; } RuntimeVariable;
typedef struct {
    const Reader *reader;
    ValueStore *store;
    RuntimeVariable *variables;
    size_t steps, limit;
    unsigned char *branches;
    const char *reason;
} Runtime;

static bool step(Runtime *run) {
    if (run->steps==run->limit) return false;
    ++run->steps;
    return true;
}

static bool bounded_size(const MdCodeInteger *number, size_t max, size_t *out) {
    MdCodeInteger bound=md_int_small((uint64_t)max);
    if (number->negative || md_int_compare(number,&bound)>0) return false;
    *out=(size_t)number->words[0];
    return true;
}

static const char *element(ValueStore *store, const Scalar *value, const Scalar *key, Scalar *out) {
    if (value->kind==DICTIONARY_VALUE) {
        if (key->kind!=STRING_VALUE) return domain_error;
        const ValueItem *item=map_entry(store,value,key);
        if (!item) return domain_error;
        *out=item->value;
        return NULL;
    }
    if (!numeric(key) || (!series(value) && value->kind!=STRING_VALUE)) return domain_error;
    size_t count=iterable_length(value), index;
    MdCodeInteger offset=key->integer;
    if (offset.negative) {
        MdCodeInteger length=md_int_small((uint64_t)count);
        if (!md_int_add(store ? &store->integers : NULL,&offset,&length,&offset))
            return store && store->integers.limited ? resource_limit : domain_error;
    }
    if (!count || !bounded_size(&offset,count-1,&index)) return domain_error;
    *out=item_at(store,value,index);
    return NULL;
}

static const char *aggregate_arithmetic(Runtime *run, Expression kind,
                                         const Scalar *a, const Scalar *b, Scalar *out) {
    if (numeric(a) && numeric(b))
        return arithmetic(run->store,kind,&a->integer,&b->integer,run->reader->extended,out);
    if (kind==ADD && a->kind==STRING_VALUE && b->kind==STRING_VALUE) {
        if (text_length(a)+text_length(b)>8192) return resource_limit;
        char *text=reserve_text(run->store,a->length+b->length,out);
        if (!text) return resource_limit;
        memcpy(text,a->text,a->length);
        memcpy(text+a->length,b->text,b->length);
        return NULL;
    }
    if (kind==ADD && a->kind==LIST_VALUE && b->kind==LIST_VALUE) {
        if (!reserve_items(run->store,LIST_VALUE,a->length+b->length,out)) return resource_limit;
        ValueItem *dest=run->store->items+out->first;
        memcpy(dest,run->store->items+a->first,a->length*sizeof *dest);
        memcpy(dest+a->length,run->store->items+b->first,b->length*sizeof *dest);
        return aggregate_limit(run->store,out) ? NULL : resource_limit;
    }
    if (kind!=MULTIPLY) return domain_error;
    const Scalar *value=numeric(a) ? b : a, *repetitions=numeric(a) ? a : b;
    if (!numeric(repetitions) || (value->kind!=STRING_VALUE && value->kind!=LIST_VALUE))
        return domain_error;
    size_t unit=iterable_length(value), count=0;
    size_t max=value->kind==STRING_VALUE ? 8192u : CODE_ITEMS;
    if (unit && !repetitions->integer.negative &&
        !bounded_size(&repetitions->integer,max/unit,&count)) return resource_limit;
    if (value->kind==STRING_VALUE) {
        char *dest=reserve_text(run->store,value->length*count,out);
        if (!dest) return resource_limit;
        for (size_t i=0; i<count; ++i) memcpy(dest+i*value->length,value->text,value->length);
    } else {
        if (!reserve_items(run->store,LIST_VALUE,value->length*count,out)) return resource_limit;
        ValueItem *dest=run->store->items+out->first;
        for (size_t i=0; i<count; ++i)
            memcpy(dest+i*value->length,run->store->items+value->first,value->length*sizeof *dest);
        if (!aggregate_limit(run->store,out)) return resource_limit;
    }
    return NULL;
}

static const char *evaluate(Runtime *run, int i, Scalar *value);

static const char *evaluate_list(Runtime *run, int list, size_t count, ValueKind kind, Scalar *out) {
    ValueStore *store=run->store;
    if (!reserve_items(store,kind,count,out)) return resource_limit;
    if (kind==DICTIONARY_VALUE) out->length=0;
    size_t index=0;
    for (int i=list; i>=0; i=run->reader->nodes[i].next) {
        if (kind==DICTIONARY_VALUE) {
            const Node *entry=&run->reader->nodes[i];
            Scalar key={0}, value={0};
            const char *reason=evaluate(run,entry->left,&key);
            if (!reason) reason=evaluate(run,entry->right,&value);
            if (reason) return reason;
            if (key.kind!=STRING_VALUE) return domain_error;
            const ValueItem *match=map_entry(store,out,&key);
            size_t target=match ? (size_t)(match-store->items) : out->first+out->length++;
            store->items[target]=(ValueItem){ value,key.text,key.length };
        } else {
            const char *reason=evaluate(run,i,&store->items[out->first+index++].value);
            if (reason) return reason;
        }
    }
    return aggregate_limit(store,out) ? NULL : resource_limit;
}

static bool range_item(const MdCodeInteger *value, const MdCodeInteger *stop, bool negative) {
    int order=md_int_compare(value,stop);
    return negative ? order>0 : order<0;
}

static const char *make_range(Runtime *run, const Scalar *args, Scalar *out) {
    if (args->length<1 || args->length>3) return domain_error;
    MdCodeInteger start=md_int_small(0), stop=md_int_small(0), increment=md_int_small(1);
    for (size_t i=0; i<args->length; ++i) {
        Scalar item=item_at(run->store,args,i);
        if (!numeric(&item)) return domain_error;
        if (i==0 && args->length>1) start=item.integer;
        else if (i<2) stop=item.integer;
        else increment=item.integer;
    }
    if (md_int_is_zero(&increment)) return domain_error;
    size_t count=0;
    size_t integer_checkpoint=run->store ? run->store->integers.used : 0u;
    MdCodeInteger next=start;
    while (range_item(&next,&stop,increment.negative)) {
        if (count==CODE_ITEMS || !step(run)) return resource_limit;
        ++count;
        if (!md_int_add(run->store ? &run->store->integers : NULL,&next,&increment,&next)) {
            if (run->store && run->store->integers.limited) return resource_limit;
            break;
        }
    }
    if (run->store) run->store->integers.used=integer_checkpoint;
    if (!reserve_items(run->store,RANGE_VALUE,count,out)) return resource_limit;
    for (size_t i=0; i<count; ++i) {
        run->store->items[out->first+i].value=(Scalar){ .integer=start };
        if (i+1<count && !md_int_add(run->store ? &run->store->integers : NULL,
                                     &start,&increment,&start)) return resource_limit;
    }
    return aggregate_limit(run->store,out) ? NULL : resource_limit;
}

static const char *make_list(Runtime *run, Builtin operation, const Scalar *input, Scalar *out) {
    if (!iterable(input)) return domain_error;
    size_t count=iterable_length(input);
    if (!reserve_items(run->store,LIST_VALUE,count,out)) return resource_limit;
    ValueItem *items=run->store->items+out->first;
    for (size_t i=0; i<count; ++i) {
        if (!step(run)) return resource_limit;
        Scalar value=item_at(run->store,input,i);
        size_t position=i;
        if (operation==CALL_SORTED) {
            while (position>0) {
                if (!step(run)) return resource_limit;
                int order;
                if (!ordered(run->store,&value,&items[position-1].value,&order))
                    return domain_error;
                if (order>=0) break;
                items[position]=items[position-1];
                --position;
            }
        }
        items[position].value=value;
    }
    return aggregate_limit(run->store,out) ? NULL : resource_limit;
}

static const char *call_function(Runtime *run, const Node *n, Scalar *out) {
    Scalar args;
    const char *reason=evaluate_list(run,n->left,n->value.length,LIST_VALUE,&args);
    if (reason) return reason;
    Builtin operation=(Builtin)n->value.first;
    if (operation==CALL_RANGE) return make_range(run,&args,out);
    if (operation==CALL_LIST && args.length==0)
        return reserve_items(run->store,LIST_VALUE,0,out) ? NULL : resource_limit;
    if (!args.length) return domain_error;
    Scalar first=item_at(run->store,&args,0), input=first;
    if (operation==CALL_ABS) {
        if (args.length!=1 || !numeric(&first)) return domain_error;
        const MdCodeInteger zero={0};
        return arithmetic(run->store,ABSOLUTE,&first.integer,&zero,true,out);
    }
    if (operation==CALL_MIN || operation==CALL_MAX) {
        if (args.length>1) input=args;
    } else if (operation==CALL_SUM) {
        if (args.length>2) return domain_error;
    } else if (args.length!=1) return domain_error;
    if (!iterable(&input)) return domain_error;
    size_t count=iterable_length(&input);
    if (operation==CALL_LEN) {
        *out=(Scalar){ .integer=md_int_small((uint64_t)count) };
        return NULL;
    }
    if (operation==CALL_LIST || operation==CALL_SORTED) return make_list(run,operation,&input,out);
    if (count>CODE_ITEMS) return resource_limit;

    Scalar result={0};
    size_t begin=0;
    if (operation==CALL_SUM && args.length==2) {
        result=item_at(run->store,&args,1);
        if (!numeric(&result)) return domain_error;
    } else if (operation==CALL_MIN || operation==CALL_MAX) {
        if (!count) return domain_error;
        result=item_at(run->store,&input,begin++);
    }
    for (size_t i=begin; i<count; ++i) {
        if (!step(run)) return resource_limit;
        Scalar element_value=item_at(run->store,&input,i);
        switch (operation) {
            case CALL_SUM:
                if (!numeric(&element_value)) return domain_error;
                reason=arithmetic(run->store,ADD,&result.integer,&element_value.integer,true,&result);
                if (reason) return reason;
                break;
            case CALL_MIN:
            case CALL_MAX: {
                int order;
                if (!ordered(run->store,&element_value,&result,&order)) return domain_error;
                if (operation==CALL_MIN ? order<0 : order>0) result=element_value;
                break;
            }
            case CALL_ALL:
            case CALL_ANY:
                if (truth(&element_value)==(operation==CALL_ANY)) {
                    *out=boolean(operation==CALL_ANY);
                    return NULL;
                }
                break;
            default: return unsupported;
        }
    }
    *out=operation==CALL_ANY || operation==CALL_ALL ? boolean(operation==CALL_ALL) : result;
    return NULL;
}

static const char *evaluate(Runtime *run, int i, Scalar *value) {
    if (!step(run)) return resource_limit;
    const Node *n=&run->reader->nodes[i];
    switch (n->kind) {
        case LITERAL: *value=n->value; return NULL;
        case LARGE_LITERAL: return resource_limit;
        case ARGUMENT:
            if (!run->variables[n->left].bound) return domain_error;
            *value=run->variables[n->left].value;
            return NULL;
        case LIST_LITERAL:
        case DICTIONARY_LITERAL:
            return evaluate_list(run,n->left,n->value.length,
                                 n->kind==LIST_LITERAL ? LIST_VALUE : DICTIONARY_VALUE,value);
        case CALL: return call_function(run,n,value);
        default: break;
    }

    Scalar left, right={0};
    const char *reason=evaluate(run,n->left,&left);
    if (reason) return reason;
    if (n->kind==CONDITIONAL)
        return evaluate(run,truth(&left) ? n->right : n->third,value);
    if (n->kind==LOGICAL_NOT) {
        *value=boolean(!truth(&left));
        return NULL;
    }
    if (n->kind==LOGICAL_AND || n->kind==LOGICAL_OR) {
        if (truth(&left)==(n->kind==LOGICAL_OR)) {
            *value=left;
            return NULL;
        }
        return evaluate(run,n->right,value);
    }
    if (n->right>=0) {
        reason=evaluate(run,n->right,&right);
        if (reason) return reason;
    }
    if (n->kind==SUBSCRIPT) return element(run->store,&left,&right,value);
    if (n->kind>=EQUAL && n->kind<=NOT_MEMBER_OF) {
        reason=comparison(run->store,n->kind,&left,&right,value);
        while (!reason && truth(value) && n->third>=0) {
            if (!step(run)) return resource_limit;
            n=&run->reader->nodes[n->third];
            left=right;
            reason=evaluate(run,n->right,&right);
            if (!reason) reason=comparison(run->store,n->kind,&left,&right,value);
        }
        return reason;
    }
    if (n->kind==MINIMUM || n->kind==MAXIMUM) {
        int order=md_int_compare(&left.integer,&right.integer);
        *value=(n->kind==MINIMUM ? order<=0 : order>=0) ? left : right;
        return NULL;
    }
    return aggregate_arithmetic(run,n->kind,&left,&right,value);
}

typedef enum { EXEC_CONTINUE, EXEC_RETURN, EXEC_BREAK, EXEC_NEXT, EXEC_ERROR } Execution;

static Execution execute_suite(Runtime *run, int first, Scalar *value);

static Execution execute_for(Runtime *run, const Statement *statement, Scalar *value) {
    Scalar sequence;
    run->reason=evaluate(run,statement->expression,&sequence);
    if (run->reason) return EXEC_ERROR;
    if (!iterable(&sequence)) {
        run->reason=domain_error;
        return EXEC_ERROR;
    }
    size_t count=iterable_length(&sequence);
    if (count>CODE_ITEMS) {
        run->reason=resource_limit;
        return EXEC_ERROR;
    }
    for (size_t i=0; i<count; ++i) {
        if (!step(run)) {
            run->reason=resource_limit;
            return EXEC_ERROR;
        }
        run->variables[statement->slot].value=item_at(run->store,&sequence,i);
        run->variables[statement->slot].bound=true;
        Execution flow=execute_suite(run,statement->body,value);
        if (flow==EXEC_BREAK) return EXEC_CONTINUE;
        if (flow==EXEC_RETURN || flow==EXEC_ERROR) return flow;
    }
    return execute_suite(run,statement->alternative,value);
}

static Execution execute_while(Runtime *run, const Statement *statement, Scalar *value) {
    for (;;) {
        Scalar condition;
        run->reason=evaluate(run,statement->expression,&condition);
        if (run->reason) return EXEC_ERROR;
        if (!truth(&condition)) return execute_suite(run,statement->alternative,value);
        Execution flow=execute_suite(run,statement->body,value);
        if (flow==EXEC_BREAK) return EXEC_CONTINUE;
        if (flow==EXEC_RETURN || flow==EXEC_ERROR) return flow;
    }
}

static Execution execute_statement(Runtime *run, const Statement *statement, Scalar *value) {
    if (!step(run)) {
        run->reason=resource_limit;
        return EXEC_ERROR;
    }
    switch (statement->kind) {
        case PASS: return EXEC_CONTINUE;
        case BREAK: return EXEC_BREAK;
        case CONTINUE: return EXEC_NEXT;
        case FOR: return execute_for(run,statement,value);
        case WHILE: return execute_while(run,statement,value);
        default: break;
    }
    Scalar result;
    run->reason=evaluate(run,statement->expression,&result);
    if (run->reason) return EXEC_ERROR;
    switch (statement->kind) {
        case ASSERT:
            if (truth(&result)) return EXEC_CONTINUE;
            if (statement->alternative>=0) {
                Scalar message;
                run->reason=evaluate(run,statement->alternative,&message);
                if (run->reason) return EXEC_ERROR;
            }
            run->reason=assertion_failed;
            return EXEC_ERROR;
        case RETURN: *value=result; return EXEC_RETURN;
        case IF:
            if (run->branches) {
                unsigned char *visit=&run->branches[statement-run->reader->statements];
                *visit=*visit ? 3u : truth(&result) ? 2u : 1u;
            }
            return execute_suite(run,truth(&result) ? statement->body : statement->alternative,value);
        case UPDATE:
        case STORE:
            if (statement->kind==UPDATE) {
                Scalar updated={0};
                if (!run->variables[statement->slot].bound) run->reason=domain_error;
                else run->reason=aggregate_arithmetic(run,statement->operation,
                    &run->variables[statement->slot].value,&result,&updated);
                if (run->reason) return EXEC_ERROR;
                result=updated;
            }
            run->variables[statement->slot].value=result;
            run->variables[statement->slot].bound=true;
            return EXEC_CONTINUE;
        default: return EXEC_ERROR;
    }
}

static Execution execute_suite(Runtime *run, int first, Scalar *value) {
    for (int i=first; i>=0; i=run->reader->statements[i].next) {
        Execution flow=execute_statement(run,&run->reader->statements[i],value);
        if (flow!=EXEC_CONTINUE) return flow;
    }
    return EXEC_CONTINUE;
}

static const char *execute(const Reader *reader, ValueStore *store, int root,
                           Test *test, size_t limit,unsigned char *branches) {
    size_t count=reader->variable_count>reader->parameters ? reader->variable_count : reader->parameters;
    RuntimeVariable *variables=count ? calloc(count,sizeof *variables) : NULL;
    if (count && !variables) return resource_limit;
    Runtime run={.reader=reader,.store=store,.variables=variables,.limit=limit,.branches=branches};
    for (size_t i=0; i<reader->parameters; ++i) {
        run.variables[i].value=test->arguments[i];
        run.variables[i].bound=true;
    }
    if (reader->statement_root<0) run.reason=evaluate(&run,root,&test->actual);
    else {
        Execution flow=execute_suite(&run,reader->statement_root,&test->actual);
        if (flow==EXEC_CONTINUE) test->actual=(Scalar){ .kind=NULL_VALUE };
        else if (flow!=EXEC_RETURN && !run.reason) run.reason=unsupported;
    }
    test->steps=run.steps;
    free(variables);
    return run.reason;
}

static int member(const MdJson *input, int obj, const char *ja, const char *en) {
    int primary = md_json_get(input,obj,ja);
    int alternate = md_json_get(input,obj,en);
    if (primary >= 0 && alternate >= 0) return -2;
    return primary >= 0 ? primary : alternate;
}

static bool only_members(const MdJson *input, int obj, int first, int second, int third, int fourth) {
    for (int i = input->nodes[obj].child; i >= 0; i = input->nodes[i].next)
        if (i != first && i != second && i != third && i != fourth) return false;
    return true;
}

static bool specification_name(const MdJsonNode *value, bool extended) {
    if (value->kind != MD_JSON_STRING || !value->text_len ||
        (extended ? horizontal(*value->text) : !identifier_start(*value->text))) return false;
    Reader r = {0};
    r.text = value->text;
    r.bytes = value->text_len;
    r.extended=extended;
    Span name = identifier(&r);
    return r.at == r.bytes && variable_name(&r,name);
}

static bool text_is(const MdJson *doc, int node, const char *literal) {
    if (node<0 || doc->nodes[node].kind!=MD_JSON_STRING) return false;
    size_t length=strlen(literal);
    return doc->nodes[node].text_len==length &&
           !memcmp(doc->nodes[node].text,literal,length);
}

static bool shape(const MdJson *doc, int node, size_t count) {
    if (node<0 || doc->nodes[node].kind!=MD_JSON_OBJECT) return false;
    size_t members=0;
    for (int i=doc->nodes[node].child; i>=0; i=doc->nodes[i].next) ++members;
    return members==count;
}

static bool ir_name(const MdJson *doc, int node) {
    if (node<0 || !specification_name(&doc->nodes[node],true) || text_is(doc,node,"定数"))
        return false;
    for (size_t i=0; i<sizeof builtin_names/sizeof builtin_names[0]; ++i)
        if (text_is(doc,node,builtin_names[i])) return false;
    return true;
}

typedef struct {
    const MdJson *doc;
    int constants;
    MdWriter *output;
    size_t nodes;
    bool limited;
} CodeEmitter;

static bool emit_expression(CodeEmitter *emitter, int expression, unsigned depth);

static bool emit_name(CodeEmitter *emitter, int node) {
    if (!ir_name(emitter->doc,node)) return false;
    md_write(emitter->output,emitter->doc->nodes[node].text);
    return emitter->output->ok;
}

static bool emit_args(CodeEmitter *emitter, int array, unsigned depth) {
    const MdJson *doc=emitter->doc;
    if (array<0 || doc->nodes[array].kind!=MD_JSON_ARRAY) return false;
    bool comma=false;
    for (int i=doc->nodes[array].child; i>=0; i=doc->nodes[i].next) {
        if (comma) md_write(emitter->output,", ");
        if (!emit_expression(emitter,i,depth+1)) return false;
        comma=true;
    }
    return true;
}

static const char *ir_operator(const MdJson *doc, int node, bool arithmetic) {
    static const struct { const char *name, *token; bool arithmetic; } operators[]={
        {"加算"," + ",true},{"減算"," - ",true},{"乗算"," * ",true},
        {"整数商"," // ",true},{"剰余"," % ",true},
        {"等値"," == ",false},{"非等値"," != ",false},{"未満"," < ",false},
        {"以下"," <= ",false},{"超"," > ",false},{"以上"," >= ",false}
    };
    for (size_t i=0; i<sizeof operators/sizeof operators[0]; ++i)
        if (operators[i].arithmetic==arithmetic && text_is(doc,node,operators[i].name))
            return operators[i].token;
    return NULL;
}

static const char *ir_builtin(const MdJson *doc, int node) {
    static const char *const names[]={"絶対値","最小","最大","長さ","合計","整列",
                                      "リスト化","範囲","すべて","いずれか"};
    for (size_t i=0; i<sizeof names/sizeof names[0]; ++i)
        if (text_is(doc,node,names[i])) return builtin_names[i];
    return NULL;
}

static bool emit_constant(CodeEmitter *emitter, int node) {
    const MdJson *doc=emitter->doc;
    if (node<0 || doc->nodes[node].kind!=MD_JSON_STRING) return false;
    const MdJsonNode *name=&doc->nodes[node];
    for (int i=doc->nodes[emitter->constants].child; i>=0; i=doc->nodes[i].next) {
        const MdJsonNode *entry=&doc->nodes[i];
        if (entry->key_len!=name->text_len || memcmp(entry->key,name->text,name->text_len))
            continue;
        md_write(emitter->output,"定数[");
        md_quote_n(emitter->output,name->text,name->text_len);
        md_write(emitter->output,"]");
        return emitter->output->ok;
    }
    return false;
}

static bool emit_expression(CodeEmitter *emitter, int expression, unsigned depth) {
    if (depth>24 || emitter->nodes==CODE_NODES) {
        emitter->limited=true;
        return false;
    }
    ++emitter->nodes;
    const MdJson *doc=emitter->doc;
    MdWriter *w=emitter->output;
    int kind=md_json_get(doc,expression,"種別");
    if (text_is(doc,kind,"参照"))
        return shape(doc,expression,2) && emit_name(emitter,md_json_get(doc,expression,"名前"));
    if (text_is(doc,kind,"定数参照"))
        return shape(doc,expression,2) && emit_constant(emitter,md_json_get(doc,expression,"キー"));
    bool arithmetic=text_is(doc,kind,"算術");
    if (arithmetic || text_is(doc,kind,"比較")) {
        if (!shape(doc,expression,4)) return false;
        const char *token=ir_operator(doc,md_json_get(doc,expression,"演算"),arithmetic);
        if (!token) return false;
        md_write(w,"(");
        if (!emit_expression(emitter,md_json_get(doc,expression,"左"),depth+1)) return false;
        md_write(w,token);
        if (!emit_expression(emitter,md_json_get(doc,expression,"右"),depth+1)) return false;
        md_write(w,")");
    } else if (text_is(doc,kind,"選択")) {
        if (!shape(doc,expression,4)) return false;
        md_write(w,"(");
        if (!emit_expression(emitter,md_json_get(doc,expression,"真"),depth+1)) return false;
        md_write(w," if ");
        if (!emit_expression(emitter,md_json_get(doc,expression,"条件"),depth+1)) return false;
        md_write(w," else ");
        if (!emit_expression(emitter,md_json_get(doc,expression,"偽"),depth+1)) return false;
        md_write(w,")");
    } else if (text_is(doc,kind,"リスト")) {
        if (!shape(doc,expression,2)) return false;
        md_write(w,"[");
        if (!emit_args(emitter,md_json_get(doc,expression,"要素"),depth)) return false;
        md_write(w,"]");
    } else if (text_is(doc,kind,"呼出")) {
        if (!shape(doc,expression,3)) return false;
        const char *name=ir_builtin(doc,md_json_get(doc,expression,"関数"));
        if (!name) return false;
        md_write(w,name);
        md_write(w,"(");
        if (!emit_args(emitter,md_json_get(doc,expression,"引数"),depth)) return false;
        md_write(w,")");
    } else if (text_is(doc,kind,"添字")) {
        if (!shape(doc,expression,3)) return false;
        md_write(w,"(");
        if (!emit_expression(emitter,md_json_get(doc,expression,"対象"),depth+1)) return false;
        md_write(w,")[");
        if (!emit_expression(emitter,md_json_get(doc,expression,"位置"),depth+1)) return false;
        md_write(w,"]");
    } else return false;
    return w->ok;
}

static void emit_indent(MdWriter *w, unsigned depth) {
    for (unsigned i=0; i<=depth; ++i) md_write(w,"    ");
}

static bool emit_block(CodeEmitter *emitter, int block, unsigned depth) {
    const MdJson *doc=emitter->doc;
    MdWriter *w=emitter->output;
    if (depth>16) {
        emitter->limited=true;
        return false;
    }
    if (block<0 || doc->nodes[block].kind!=MD_JSON_ARRAY) return false;
    size_t count=0;
    for (int i=doc->nodes[block].child; i>=0; i=doc->nodes[i].next) {
        if (++count>128 || emitter->nodes==CODE_NODES) {
            emitter->limited=true;
            return false;
        }
        ++emitter->nodes;
        emit_indent(w,depth);
        int kind=md_json_get(doc,i,"種別");
        if (text_is(doc,kind,"代入") || text_is(doc,kind,"返却")) {
            if (text_is(doc,kind,"代入")) {
                if (!shape(doc,i,3) || !emit_name(emitter,md_json_get(doc,i,"名前"))) return false;
                md_write(w," = ");
            } else {
                if (!shape(doc,i,2)) return false;
                md_write(w,"return ");
            }
            if (!emit_expression(emitter,md_json_get(doc,i,"式"),0)) return false;
            md_write(w,"\n");
        } else if (text_is(doc,kind,"分岐")) {
            if (!shape(doc,i,4)) return false;
            md_write(w,"if ");
            if (!emit_expression(emitter,md_json_get(doc,i,"条件"),0)) return false;
            md_write(w,":\n");
            if (!emit_block(emitter,md_json_get(doc,i,"真"),depth+1)) return false;
            emit_indent(w,depth);
            md_write(w,"else:\n");
            if (!emit_block(emitter,md_json_get(doc,i,"偽"),depth+1)) return false;
        } else if (text_is(doc,kind,"反復")) {
            if (!shape(doc,i,4)) return false;
            md_write(w,"for ");
            if (!emit_name(emitter,md_json_get(doc,i,"変数"))) return false;
            md_write(w," in ");
            if (!emit_expression(emitter,md_json_get(doc,i,"対象"),0)) return false;
            md_write(w,":\n");
            if (!emit_block(emitter,md_json_get(doc,i,"手順"),depth+1)) return false;
        } else return false;
    }
    if (!count) {
        emit_indent(w,depth);
        md_write(w,"pass\n");
    }
    return w->ok;
}

static bool read_value(ValueStore *store, const MdJson *input, int i, unsigned depth,
                       Scalar *out);

static const char *generate_legacy(const MdJson *input, int spec, int constants,
                                   int name, int parameters, int steps, MdWriter *w) {
    if (!shape(input,spec,3) || constants<0 || input->nodes[constants].kind!=MD_JSON_OBJECT ||
        parameters<0 || input->nodes[parameters].kind!=MD_JSON_ARRAY)
        return arguments_invalid;
    ValueStore *store=calloc(1,sizeof *store);
    if (!store) return resource_limit;
    Scalar validated;
    bool valid=read_value(store,input,constants,0,&validated),
         limited=store->limited || store->integers.limited;
    free(store);
    if (!valid) return limited ? resource_limit : arguments_invalid;
    CodeEmitter emitter={.doc=input,.constants=constants,.output=w};
    md_write(w,"# Python 3.12; execution and input/output tests: NOT_RUN.\n");
    md_write(w,"def ");
    if (!emit_name(&emitter,name)) return w->ok ? arguments_invalid : resource_limit;
    md_write(w,"(");
    size_t count=0;
    for (int i=input->nodes[parameters].child; i>=0; i=input->nodes[i].next) {
        if (++count>=CODE_PARAMETERS) return resource_limit;
        if (!emit_name(&emitter,i)) return w->ok ? arguments_invalid : resource_limit;
        md_write(w,", ");
    }
    md_write(w,"定数):\n");
    if (!emit_block(&emitter,steps,0))
        return emitter.limited || !w->ok ? resource_limit : arguments_invalid;
    return NULL;
}

static const char *generate_source(const MdJson *input, int options, bool extended,
                                   char source[CODE_SOURCE_LIMIT + 1], size_t *bytes) {
    if (!input || options < 0 || (size_t)options >= input->count ||
        input->nodes[options].kind != MD_JSON_OBJECT) return arguments_invalid;
    int spec = member(input,options,"仕様","specification");
    int cases = member(input,options,"試験","tests");
    int limit = member(input,options,"最大手数","max_steps");
    if (spec<0 || input->nodes[spec].kind!=MD_JSON_OBJECT) return arguments_invalid;
    if (cases==-2 || limit==-2 || (limit>=0 && cases<0)) return arguments_invalid;
    int name = member(input,spec,"名前","name");
    int parameters = member(input,spec,"引数","parameters");
    int body = member(input,spec,"式","expression");
    int steps=extended ? member(input,spec,"手順","steps") : -1;
    int constants=extended ? member(input,options,"定数","constants") : -1;
    MdWriter w={ source,0,CODE_SOURCE_LIMIT+1,true };
    if (steps!=-1 || constants!=-1) {
        if (steps<0 || constants<0 || body!=-1 ||
            !only_members(input,options,spec,constants,cases,limit) ||
            !only_members(input,spec,name,parameters,steps,-1)) return arguments_invalid;
        const char *error=generate_legacy(input,spec,constants,name,parameters,steps,&w);
        if (error) return error;
        *bytes=w.len;
        return NULL;
    }
    if (!only_members(input,options,spec,constants,cases,limit)) return arguments_invalid;
    if (name<0 || parameters<0 || body<0 || !specification_name(&input->nodes[name],extended) ||
        input->nodes[parameters].kind != MD_JSON_ARRAY) return arguments_invalid;
    if (!only_members(input,spec,name,parameters,body,-1)) return arguments_invalid;
    const MdJsonNode *formula = &input->nodes[body];
    if (formula->kind != MD_JSON_STRING || !formula->text_len) return arguments_invalid;
    for (size_t i = 0; i < formula->text_len; ++i)
        if (!formula->text[i] || newline(formula->text[i]) || formula->text[i] == '#')
            return unsupported;

    md_write(&w,"def ");
    md_write(&w,input->nodes[name].text);
    md_write(&w,"(");
    size_t count = 0;
    for (int i = input->nodes[parameters].child; i >= 0; i = input->nodes[i].next) {
        if (count == CODE_PARAMETERS) return resource_limit;
        if (!specification_name(&input->nodes[i],extended)) return arguments_invalid;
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

static bool scalar(const MdJsonNode *json, ValueStore *store, Scalar *out) {
    bool extended=store!=NULL;
    if (json->kind == MD_JSON_TRUE || json->kind == MD_JSON_FALSE) {
        *out=boolean(json->kind==MD_JSON_TRUE);
        return true;
    }
    if (json->kind != MD_JSON_NUMBER || !json->text_len) return false;
    bool negative = json->text[0] == '-';
    MdCodeInteger number={0};
    for (size_t i = negative ? 1u : 0u; i < json->text_len; ++i)
        if (!digit(json->text[i]) ||
            !md_int_accumulate(store ? &store->integers : NULL,&number,10,
                               (uint32_t)(json->text[i]-'0'))) return false;
    if (negative) md_int_negate(&number);
    if (!extended && !md_int_fits_i64(&number)) return false;
    *out=(Scalar){ .integer=number };
    return true;
}

static bool read_value(ValueStore *store, const MdJson *input, int i, unsigned depth,
                       Scalar *out) {
    const MdJsonNode *value=&input->nodes[i];
    if (scalar(value,store,out)) return true;
    if (!store) return false;
    if (value->kind==MD_JSON_NULL) {
        *out=(Scalar){ .kind=NULL_VALUE };
        return true;
    }
    if (value->kind==MD_JSON_STRING) {
        *out=(Scalar){ .kind=STRING_VALUE,.text=value->text,.length=value->text_len };
        return text_length(out)<=8192;
    }
    if (value->kind!=MD_JSON_ARRAY && value->kind!=MD_JSON_OBJECT) return false;
    if (depth>=16) {
        store->limited=true;
        return false;
    }
    size_t count=0;
    for (int j=value->child; j>=0; j=input->nodes[j].next) ++count;
    ValueKind kind=value->kind==MD_JSON_ARRAY ? LIST_VALUE : DICTIONARY_VALUE;
    if (!reserve_items(store,kind,count,out)) return false;
    size_t index=out->first;
    for (int j=value->child; j>=0; j=input->nodes[j].next) {
        ValueItem *item=&store->items[index++];
        item->key=input->nodes[j].key;
        item->key_bytes=input->nodes[j].key_len;
        if (!read_value(store,input,j,depth+1,&item->value)) return false;
    }
    return aggregate_limit(store,out);
}

static bool arguments(const Reader *r, ValueStore *store, const MdJson *input,
                      int i, Test *test) {
    if (i < 0 || input->nodes[i].kind != MD_JSON_OBJECT) return false;
    size_t count = 0;
    for (int j = input->nodes[i].child; j >= 0; j = input->nodes[j].next) {
        const MdJsonNode *arg = &input->nodes[j];
        int p = parameter(r,arg->key,arg->key_len);
        if (p<0 || !read_value(store,input,j,0,&test->arguments[p])) return false;
        ++count;
    }
    return count == r->parameters;
}

static const char *read_tests(const Reader *r, ValueStore *store, const MdJson *input, int options,
                              MdCodeOperation operation, Test *tests,size_t capacity,
                              size_t *count, size_t *max_steps) {
    if (!input || options < 0 || (size_t)options >= input->count ||
        input->nodes[options].kind != MD_JSON_OBJECT) return arguments_invalid;
    int limit = member(input,options,"最大手数","max_steps");
    if (limit == -2) return arguments_invalid;
    *max_steps = CODE_STEPS_DEFAULT;
    if (limit >= 0) {
        Scalar steps;
        MdCodeInteger min=md_int_small(1), max=md_int_small(CODE_STEPS_LIMIT);
        if (!scalar(&input->nodes[limit],false,&steps) || steps.kind!=INTEGER_VALUE ||
            md_int_compare(&steps.integer,&min)<0 ||
            md_int_compare(&steps.integer,&max)>0) return arguments_invalid;
        *max_steps=(size_t)steps.integer.words[0];
    }
    if (operation == MD_CODE_EVALUATE) {
        *count = 1;
        int args = member(input,options,"引数","arguments");
        return only_members(input,options,args,limit,-1,-1) && arguments(r,store,input,args,tests) ?
            NULL : arguments_invalid;
    }
    int cases = member(input,options,"試験","tests");
    int allowed=operation==MD_CODE_REPAIR ? member(input,options,"情報源","source") : -1;
    int spec=operation==MD_CODE_GENERATE ? member(input,options,"仕様","specification") : -1;
    int constants=operation==MD_CODE_GENERATE ? member(input,options,"定数","constants") : -1;
    if (cases < 0 || input->nodes[cases].kind != MD_JSON_ARRAY ||
        allowed==-2 || spec==-2 || constants==-2 ||
        !only_members(input,options,cases,limit,operation==MD_CODE_GENERATE ? spec : allowed,
                      operation==MD_CODE_GENERATE ? constants : -1)) return arguments_invalid;
    for (int i = input->nodes[cases].child; i >= 0; i = input->nodes[i].next) {
        if (*count == capacity) return resource_limit;
        if (input->nodes[i].kind != MD_JSON_OBJECT) return arguments_invalid;
        int args = member(input,i,"引数","arguments");
        int expected = member(input,i,"期待値","expected");
        if (args<0 || expected<0 || !arguments(r,store,input,args,&tests[*count]) ||
            !read_value(store,input,expected,0,&tests[*count].expected))
            return arguments_invalid;
        if (!only_members(input,i,args,expected,-1,-1)) return arguments_invalid;
        ++*count;
    }
    return *count ? NULL : arguments_invalid;
}

static size_t test_capacity(const MdJson *input,int options,MdCodeOperation operation) {
    if (operation==MD_CODE_EVALUATE) return 1u;
    if (!input || options<0 || (size_t)options>=input->count) return 0;
    int cases=member(input,options,"試験","tests");
    if (cases<0 || input->nodes[cases].kind!=MD_JSON_ARRAY) return 0;
    size_t count=0;
    for (int i=input->nodes[cases].child;i>=0;i=input->nodes[i].next) ++count;
    return count;
}

static void write_number(MdWriter *w, size_t value) {
    char number[32];
    snprintf(number,sizeof number,"%zu",value);
    md_write(w,number);
}

static void write_value(MdWriter *w, const ValueStore *store, const Scalar *value) {
    if (!w->ok) return;
    switch (value->kind) {
        case BOOLEAN_VALUE: md_write(w,truth(value) ? "true" : "false"); return;
        case NULL_VALUE: md_write(w,"null"); return;
        case STRING_VALUE: md_quote_n(w,value->text,value->length); return;
        case INTEGER_VALUE: {
            char *number=md_int_decimal(&value->integer);
            if (!number) { w->ok=false; return; }
            md_write(w,number);
            free(number);
            return;
        }
        default: break;
    }
    bool dictionary=value->kind==DICTIONARY_VALUE;
    md_write(w,dictionary ? "{" : "[");
    for (size_t i=0; i<value->length && w->ok; ++i) {
        if (i) md_write(w,",");
        const ValueItem *item=&store->items[value->first+i];
        if (dictionary) {
            md_quote_n(w,item->key,item->key_bytes);
            md_write(w,":");
        }
        write_value(w,store,&item->value);
    }
    md_write(w,dictionary ? "}" : "]");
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
    if (r->statement_root>=0) {
        static const char *const kinds[]={"代入","更新","返却","条件","反復","中断","継続","空文"};
        md_write(w,",\"文構造\":[");
        for (size_t i=0; i<r->statement_count; ++i) {
            if (i) md_write(w,",");
            const Statement *s=&r->statements[i];
            md_write(w,"{\"種別\":");
            md_quote_n(w,kinds[s->kind],strlen(kinds[s->kind]));
            md_write(w,",\"原文位置\":");
            write_span(w,s->span);
            md_write(w,"}");
        }
        md_write(w,"]");
    }
    md_write(w,"}");
}

static bool matched(const ValueStore *store, const Test *test) {
    return !test->reason && equals(store,&test->actual,&test->expected,true);
}

static void write_test(MdWriter *w,const Reader *reader,const ValueStore *store,const Test *test) {
    md_write(w,"{\"引数\":{");
    for (size_t i=0;i<reader->parameters;++i) {
        if (i) md_write(w,",");
        Span name=reader->names[i];
        md_quote_n(w,reader->text+name.begin,name.end-name.begin);
        md_write(w,":");
        write_value(w,store,&test->arguments[i]);
    }
    md_write(w,"},\"期待値\":");
    write_value(w,store,&test->expected);
    if (test->reason) {
        md_write(w,",\"停止\":");
        md_quote_n(w,test->reason,strlen(test->reason));
    } else {
        md_write(w,",\"実測値\":");
        write_value(w,store,&test->actual);
        md_write(w,",\"一致\":");
        md_write(w,matched(store,test) ? "true" : "false");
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

static bool verify_cases(const Reader *reader,int root,const MdJson *input,int options,
                         MdCodeOperation operation,MdWriter *summary,MdWriter *evidence,
                         const char **reason) {
    size_t capacity=test_capacity(input,options,operation);
    if (!capacity) { *reason=arguments_invalid; return false; }
    Test *tests=calloc(capacity,sizeof *tests);
    ValueStore *store=reader->extended ? calloc(1,sizeof *store) : NULL;
    if (!tests || (reader->extended && !store)) {
        free(store); free(tests); *reason=resource_limit; return false;
    }
    size_t count=0,limit=0,agrees=0,stopped=0;
    const char *error=read_tests(reader,store,input,options,operation,tests,capacity,&count,&limit);
    if (error) {
        *reason=store && (store->limited || store->integers.limited) ? resource_limit : error;
        free(store); free(tests); return false;
    }
    size_t input_items=store ? store->used : 0u;
    size_t input_text=store ? store->text_used : 0u;
    size_t input_integers=store ? store->integers.used : 0u;
    md_write(evidence,"[");
    for (size_t i=0;i<count;++i) {
        Test *test=&tests[i];
        test->reason=execute(reader,store,root,test,limit,NULL);
        if (matched(store,test)) ++agrees;
        if (test->reason) ++stopped;
        if (i) md_write(evidence,",");
        write_test(evidence,reader,store,test);
        if (store) {
            store->used=input_items;
            store->text_used=input_text;
            store->integers.used=input_integers;
        }
        if (!summary->ok || !evidence->ok) {
            *reason=resource_limit;
            free(store); free(tests); return false;
        }
    }
    md_write(evidence,"]");
    write_totals(summary,count,agrees,stopped);
    free(store);
    free(tests);
    if (!summary->ok || !evidence->ok) { *reason=resource_limit; return false; }
    *reason=stopped ? "CODE_VERIFICATION_INCOMPLETE" :
            agrees==count ? "CODE_VERIFIED" : "CODE_VERIFICATION_MISMATCH";
    return true;
}

/* No host code runs. A change is admissible only at an observed integer
 * boundary with unchanged neighbours and one verified explanation. */
typedef struct {
    unsigned char *visit;
    bool *match;
    size_t case_count,statement_count,visit_count;
    size_t matches;
} RepairRun;

static bool repair_run_prepare(RepairRun *run,size_t cases,size_t statements) {
    if (!cases || (statements && cases>SIZE_MAX/statements)) return false;
    size_t visits=cases*statements;
    run->visit=visits ? calloc(visits,sizeof *run->visit) : NULL;
    run->match=calloc(cases,sizeof *run->match);
    if ((visits && !run->visit) || !run->match) {
        free(run->visit);
        free(run->match);
        *run=(RepairRun){0};
        return false;
    }
    run->case_count=cases;
    run->statement_count=statements;
    run->visit_count=visits;
    return true;
}

static void repair_run_reset(RepairRun *run) {
    if (run->visit_count) memset(run->visit,0,run->visit_count*sizeof *run->visit);
    memset(run->match,0,run->case_count*sizeof *run->match);
    run->matches=0;
}

static void repair_run_release(RepairRun *run) {
    free(run->visit);
    free(run->match);
    *run=(RepairRun){0};
}

static unsigned char *repair_case_visits(RepairRun *run,size_t index) {
    return run->statement_count ? run->visit+index*run->statement_count : NULL;
}

static unsigned char repair_visit(const RepairRun *run,size_t index,size_t statement) {
    return index<run->case_count && statement<run->statement_count ?
           run->visit[index*run->statement_count+statement] : 0u;
}

typedef struct {
    size_t statement, parameter;
    Span edit;
    MdCodeInteger threshold;
    bool inclusive, below;
} Boundary;

static bool boundary_at(const Reader *r,size_t index,Boundary *g) {
    const Statement *s=&r->statements[index];
    if (s->kind!=IF) return false;
    const Node *n=&r->nodes[s->expression];
    if (n->kind<LESS || n->kind>GREATER_EQUAL || n->third>=0) return false;
    const Node *arg=&r->nodes[n->left], *value=&r->nodes[n->right];
    bool left=arg->kind==ARGUMENT;
    if (!left) {value=arg;arg=&r->nodes[n->right];}
    if (arg->kind!=ARGUMENT || (size_t)arg->left>=r->parameters) return false;
    for (size_t i=0;i<r->statement_count;++i) {
        const Statement *other=&r->statements[i];
        if ((other->kind==STORE || other->kind==UPDATE || other->kind==FOR) && other->slot==arg->left)
            return false;
    }
    bool negative=value->kind==NEGATIVE;
    if (negative || value->kind==POSITIVE) value=&r->nodes[value->left];
    if (value->kind!=LITERAL || value->value.kind!=INTEGER_VALUE) return false;
    g->statement=index;
    g->parameter=(size_t)arg->left;
    g->threshold=value->value.integer;
    if (negative) md_int_negate(&g->threshold);
    g->inclusive=n->kind==LESS_EQUAL || n->kind==GREATER_EQUAL;
    g->below=left==(n->kind==LESS || n->kind==LESS_EQUAL);
    g->edit=(Span){n->operator_offset,n->operator_offset+1+(size_t)g->inclusive};
    return g->edit.end<=r->bytes;
}

/* Nested dictionary iteration order can affect the function's return value. */
static bool same_input_value(const ValueStore *store,const Scalar *a,const Scalar *b) {
    if (a->kind!=b->kind || a->length!=b->length) return false;
    if (a->kind!=LIST_VALUE && a->kind!=DICTIONARY_VALUE) return equals(store,a,b,true);
    for (size_t i=0;i<a->length;++i) {
        const ValueItem *x=&store->items[a->first+i], *y=&store->items[b->first+i];
        if (a->kind==DICTIONARY_VALUE &&
            (x->key_bytes!=y->key_bytes || memcmp(x->key,y->key,x->key_bytes))) return false;
        if (!same_input_value(store,&x->value,&y->value)) return false;
    }
    return true;
}

static size_t neighbor_case(const Reader *r,const ValueStore *store,const Test *tests,
                            size_t count,const RepairRun *run,const Boundary *g,size_t anchor,
                            const MdCodeInteger *wanted,bool direction) {
    for (size_t i=0;i<count;++i) {
        const Scalar *arg=&tests[i].arguments[g->parameter];
        if (!run->match[i] || repair_visit(run,i,g->statement)!=(direction?2u:1u) ||
            arg->kind!=INTEGER_VALUE || md_int_compare(&arg->integer,wanted)) continue;
        size_t j=0;
        while (j<r->parameters && (j==g->parameter ||
               same_input_value(store,&tests[i].arguments[j],&tests[anchor].arguments[j]))) ++j;
        if (j==r->parameters) return i;
    }
    return count;
}

static bool repair_witnesses(const Reader *r,const ValueStore *store,const Test *tests,size_t count,
                             const RepairRun *before,const Boundary *g,size_t (*witnesses)[2]) {
    MdCodeInteger plus=md_int_small(1), minus=plus, lower,upper;
    md_int_negate(&minus);
    if (!md_int_add(NULL,&g->threshold,&minus,&lower) ||
        !md_int_add(NULL,&g->threshold,&plus,&upper)) return false;
    for (size_t i=0;i<count;++i) {
        const Scalar *arg=&tests[i].arguments[g->parameter];
        if (arg->kind!=INTEGER_VALUE) return false;
        if (before->match[i]) continue;
        if (md_int_compare(&arg->integer,&g->threshold) ||
            repair_visit(before,i,g->statement)!=(g->inclusive?2u:1u)) return false;
        witnesses[i][0]=neighbor_case(r,store,tests,count,before,g,i,&lower,g->below);
        witnesses[i][1]=neighbor_case(r,store,tests,count,before,g,i,&upper,!g->below);
        if (witnesses[i][0]==count || witnesses[i][1]==count) return false;
    }
    return true;
}

static const char *repair_observe(const Reader *r,int root,ValueStore *store,Test *tests,size_t count,
                                  size_t limit,size_t *remaining,RepairRun *run,MdWriter *rows) {
    size_t items=store->used, bytes=store->text_used;
    size_t integers=store->integers.used;
    repair_run_reset(run);
    md_write(rows,"[");
    for (size_t i=0;i<count;++i) {
        Test *t=&tests[i];
        t->reason=execute(r,store,root,t,*remaining<limit ? *remaining:limit,repair_case_visits(run,i));
        *remaining-=t->steps;
        if (t->reason) return t->reason==resource_limit ? resource_limit : "CODE_REPAIR_BASELINE_FAILED";
        run->match[i]=matched(store,t);
        run->matches+=(size_t)run->match[i];
        if (i) md_write(rows,",");
        write_test(rows,r,store,t);
        store->used=items;
        store->text_used=bytes;
        store->integers.used=integers;
    }
    md_write(rows,"]");
    return rows->ok ? NULL : resource_limit;
}

static const char *repair_function(const Reader *r,int root,const MdJson *data,int options,
                                   ValueStore *store,MdCodeResult *result) {
    size_t capacity=test_capacity(data,options,MD_CODE_REPAIR),count=0,limit=0;
    size_t remaining=300000,attempts=0;
    Test *tests=NULL;
    size_t (*triples)[2]=NULL;
    char *before_rows=NULL,*after_rows=NULL;
    RepairRun before={0},after={0};
    const char *error=resource_limit;
    bool found=false;
    if (!capacity) {error=arguments_invalid;goto cleanup;}
    tests=calloc(capacity,sizeof *tests);
    triples=calloc(capacity,sizeof *triples);
    before_rows=malloc(MD_WIRE_CAP);
    after_rows=malloc(MD_WIRE_CAP);
    if (!tests || !triples || !before_rows || !after_rows ||
        !repair_run_prepare(&before,capacity,r->statement_count) ||
        !repair_run_prepare(&after,capacity,r->statement_count)) goto cleanup;
    error=read_tests(r,store,data,options,MD_CODE_REPAIR,tests,capacity,&count,&limit);
    if (error) {if (store->limited || store->integers.limited) error=resource_limit; goto cleanup;}
    MdWriter before_writer={before_rows,0,MD_WIRE_CAP,true};
    error=repair_observe(r,root,store,tests,count,limit,&remaining,&before,&before_writer);
    if (error) goto cleanup;
    if (before.matches==count) {error="CODE_REPAIR_NO_MISMATCH";goto cleanup;}
    for (size_t i=0;i<r->statement_count;++i) {
        Boundary g;
        if (!boundary_at(r,i,&g) || !repair_witnesses(r,store,tests,count,&before,&g,triples)) continue;
        if (++attempts>16) {error=resource_limit;goto cleanup;}
        char corrected[CODE_SOURCE_LIMIT+1];
        size_t n=r->bytes-g.inclusive+(!g.inclusive);
        if (n>CODE_SOURCE_LIMIT) {error=resource_limit;goto cleanup;}
        size_t next=g.edit.begin+1;
        memcpy(corrected,r->text,next);
        if (!g.inclusive) corrected[next++]='=';
        memcpy(corrected+next,r->text+g.edit.end,r->bytes-g.edit.end);
        corrected[n]='\0';
        Reader revised={0};
        if (!reader_prepare(&revised,corrected,n,true)) {error=resource_limit;goto cleanup;}
        int updated=read_function(&revised);
        if (updated<0 || revised.statement_count!=r->statement_count) {
            reader_release(&revised);
            error=unsupported;
            goto cleanup;
        }
        MdWriter after_writer={after_rows,0,MD_WIRE_CAP,true};
        error=repair_observe(&revised,updated,store,tests,count,limit,&remaining,&after,&after_writer);
        reader_release(&revised);
        if (error) goto cleanup;
        if (after.matches!=count) continue;
        bool observed=true;
        for (size_t j=0;j<count;++j) if (!before.match[j]) {
            size_t lo=triples[j][0],hi=triples[j][1];
            if (repair_visit(&after,j,i)!=(g.inclusive?1u:2u) ||
                repair_visit(&after,lo,i)!=repair_visit(&before,lo,i) ||
                repair_visit(&after,hi,i)!=repair_visit(&before,hi,i)) observed=false;
        }
        if (!observed) continue;
        if (found) {error="CODE_REPAIR_AMBIGUOUS";goto cleanup;}
        found=true;
        char old_hash[65],new_hash[65];
        if (!md_artifact_sha256(r->text,r->bytes,old_hash) || !md_artifact_sha256(corrected,n,new_hash)) {
            error=resource_limit;
            goto cleanup;
        }
        char *threshold=md_int_decimal(&g.threshold);
        if (!threshold) { error=resource_limit; goto cleanup; }
        MdWriter value={result->value,0,sizeof result->value,true},proof={result->evidence,0,sizeof result->evidence,true};
        md_write(&value,"{\"コード\":"); md_quote_n(&value,corrected,n);
        md_write(&value,",\"原コードSHA256\":"); md_quote_n(&value,old_hash,64);
        md_write(&value,",\"修正後SHA256\":"); md_quote_n(&value,new_hash,64);
        size_t line=1,start=0;
        for (size_t at=0;at<g.edit.begin;++at) {
            if (r->text[at]=='\r' || (r->text[at]=='\n' && (!at || r->text[at-1]!='\r'))) ++line;
            if (r->text[at]=='\r' || r->text[at]=='\n') start=at+1;
        }
        md_write(&value,",\"行\":"); write_number(&value,line);
        md_write(&value,",\"UTF8列\":"); write_number(&value,g.edit.begin-start);
        md_write(&value,",\"変更位置\":"); write_span(&value,g.edit);
        md_write(&value,",\"元比較\":"); md_quote_n(&value,r->text+g.edit.begin,g.edit.end-g.edit.begin);
        md_write(&value,",\"修正比較\":"); md_quote_n(&value,corrected+g.edit.begin,next-g.edit.begin);
        Span arg=r->names[g.parameter];
        md_write(&value,",\"引数名\":"); md_quote_n(&value,r->text+arg.begin,arg.end-arg.begin);
        md_write(&value,",\"境界値\":"); md_write(&value,threshold); md_write(&value,"}");
        free(threshold);
        md_write(&proof,"{\"修正前\":"); md_write(&proof,before_rows);
        md_write(&proof,",\"修正後\":"); md_write(&proof,after_rows);
        md_write(&proof,",\"境界試験列\":[");
        bool first=true;
        for (size_t j=0;j<count;++j) if (!before.match[j]) {
            if (!first) md_write(&proof,",");
            first=false;
            md_write(&proof,"["); write_number(&proof,triples[j][0]); md_write(&proof,",");
            write_number(&proof,j); md_write(&proof,","); write_number(&proof,triples[j][1]); md_write(&proof,"]");
        }
        md_write(&proof,"]}");
        if (!value.ok || !proof.ok) {error=resource_limit;goto cleanup;}
    }
    error=found ? NULL : "CODE_REPAIR_NO_JUSTIFIED_EDIT";
cleanup:
    repair_run_release(&before);
    repair_run_release(&after);
    free(tests);
    free(triples);
    free(before_rows);
    free(after_rows);
    return error;
}

MdStatus md_code_run_version(const char *source, size_t source_bytes, const MdJson *input,
                             int options, MdCodeOperation operation, unsigned revision,
                             MdCodeResult *result) {
    if (!result) return MD_ERROR;
    memset(result,0,sizeof *result);
    char generated[CODE_SOURCE_LIMIT + 1];
    if (operation==MD_CODE_REPAIR) {
        if (!input || options<0 || (size_t)options>=input->count) {result->reason=arguments_invalid;return MD_OK;}
        int src=member(input,options,"情報源","source");
        if (src<0 || input->nodes[src].kind!=MD_JSON_STRING) {result->reason=arguments_invalid;return MD_OK;}
        source=input->nodes[src].text;
        source_bytes=input->nodes[src].text_len;
    }
    if (operation == MD_CODE_GENERATE) {
        const char *error=generate_source(input,options,revision>=3,generated,&source_bytes);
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
    if (!reader_prepare(&reader,source,source_bytes,revision>=3)) {
        result->reason=resource_limit;
        return MD_OK;
    }
    int root = read_function(&reader);
    if (root < 0) {
        if (reader.limited) result->reason = resource_limit;
        reader_release(&reader);
        return MD_OK;
    }
    if (operation==MD_CODE_REPAIR) {
        ValueStore *store=calloc(1,sizeof *store);
        if (!store) {result->reason=resource_limit;reader_release(&reader);return MD_OK;}
        const char *error=repair_function(&reader,root,input,options,store,result);
        free(store);
        result->adopted=error==NULL;
        result->reason=error ? error : "CODE_REPAIR_VERIFIED";
        reader_release(&reader);
        return MD_OK;
    }
    MdWriter value = { result->value,0,sizeof result->value,true };
    MdWriter evidence = { result->evidence,0,sizeof result->evidence,true };
    if (operation == MD_CODE_GENERATE) {
        int cases=member(input,options,"試験","tests");
        md_write(&value,"{\"コード\":");
        md_quote_n(&value,source,source_bytes);
        md_write(&evidence,"{\"構造\":");
        write_signature(&evidence,&reader);
        if (cases>=0) {
            const char *verification=NULL;
            md_write(&value,",\"検算\":");
            md_write(&evidence,",\"各試験\":");
            if (!verify_cases(&reader,root,input,options,MD_CODE_GENERATE,&value,&evidence,&verification)) {
                result->reason=verification;
                reader_release(&reader);
                return MD_OK;
            }
            md_write(&value,"}");
            result->reason=verification;
        } else {
            md_write(&value,",\"検算\":\"未実施\"}");
            result->reason="CODE_GENERATED";
        }
        md_write(&evidence,"}");
    } else if (operation == MD_CODE_INSPECT) {
        write_signature(&value,&reader);
        result->reason = "CODE_READ_READY";
    } else if (operation == MD_CODE_VERIFY) {
        const char *verification=NULL;
        md_write(&evidence,"{\"構造\":");
        write_signature(&evidence,&reader);
        md_write(&evidence,",\"各試験\":");
        if (!verify_cases(&reader,root,input,options,MD_CODE_VERIFY,&value,&evidence,&verification)) {
            result->reason=verification;
            reader_release(&reader);
            return MD_OK;
        }
        md_write(&evidence,"}");
        result->reason=verification;
    } else if (operation == MD_CODE_EVALUATE) {
        size_t capacity=test_capacity(input,options,operation);
        Test *tests=calloc(capacity ? capacity : 1u,sizeof *tests);
        size_t count = 0, limit = 0;
        ValueStore *store=reader.extended ? calloc(1,sizeof *store) : NULL;
        if (!tests) {
            result->reason=resource_limit;
            free(store);
            reader_release(&reader);
            return MD_OK;
        }
        if (reader.extended && !store) {
            result->reason=resource_limit;
            free(tests);
            reader_release(&reader);
            return MD_OK;
        }
        const char *error=read_tests(&reader,store,input,options,operation,tests,capacity,&count,&limit);
        if (error) {
            result->reason=store && (store->limited || store->integers.limited) ? resource_limit : error;
            free(store);
            free(tests);
            reader_release(&reader);
            return MD_OK;
        }
        size_t inputs=store ? store->used : 0, input_text=store ? store->text_used : 0;
        size_t input_integers=store ? store->integers.used : 0;
        md_write(&evidence,"{\"構造\":");
        write_signature(&evidence,&reader);
        if (!evidence.ok) {
            result->reason=resource_limit;
            free(store);
            free(tests);
            reader_release(&reader);
            return MD_OK;
        }
        for (size_t i = 0; i < count; ++i) {
            Test *test = &tests[i];
            test->reason=execute(&reader,store,root,test,limit,NULL);
            if (test->reason) {
                result->evidence[0] = '\0';
                result->reason = test->reason;
                free(store);
                free(tests);
                reader_release(&reader);
                return MD_OK;
            }
            write_value(&value,store,&test->actual);
            md_write(&evidence,",\"手数\":");
            write_number(&evidence,test->steps);
            if (store) {
                store->used=inputs;
                store->text_used=input_text;
                store->integers.used=input_integers;
            }
            if (!value.ok || !evidence.ok) {
                result->reason=resource_limit;
                free(store);
                free(tests);
                reader_release(&reader);
                return MD_OK;
            }
        }
        free(store);
        free(tests);
        result->reason = "CODE_EVALUATED";
        md_write(&evidence,"}");
    } else {
        reader_release(&reader);
        return MD_ERROR;
    }
    if (!value.ok || !evidence.ok) {
        result->value[0] = '\0';
        result->evidence[0] = '\0';
        result->reason = resource_limit;
    } else result->adopted = true;
    reader_release(&reader);
    return MD_OK;
}

MdStatus md_code_run(const char *source, size_t source_bytes, const MdJson *input,
                     int options, MdCodeOperation operation, MdCodeResult *result) {
    return md_code_run_version(source,source_bytes,input,options,operation,2,result);
}
