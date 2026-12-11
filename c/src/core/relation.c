#include "relation.h"
#include "document.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MD_REL_ROLES 8
#define MD_REL_PREMISES 2
#define MD_REL_FACTS 256
#define MD_REL_WORK 131072u
#define MD_REL_PRIORITY 1000000u
#define MD_REL_SOURCE_RULES 6
#define MD_REL_FORMULA_ASSUMPTIONS 16u
#define MD_REL_FORMULA_LOCAL_TERMS 16u

typedef enum { TERM_SUBJECT, TERM_OBJECT, TERM_CONCEPT, TERM_INTEGER, TERM_VARIABLE,
               TERM_DOCUMENT_WITNESS, TERM_DOCUMENT_ARBITRARY } TermKind;

typedef struct {
    TermKind kind;
    bool literal_name;
    union { char id[MD_ID_LIMIT + 1]; int64_t integer; } value;
} Term;

typedef struct { const Term *values[MD_REL_DOCUMENT_BINDERS]; } DocumentBinding;

typedef struct {
    MdRelTraceOperation operation;
    size_t formula, source, scope, parent_count, parents[1+2*MD_REL_DOCUMENT_PREMISES];
    DocumentBinding binding;
} TraceStep;

#define MD_REL_TRACE_CAPTURE_LIMIT ((size_t)MD_STRUCTURED_REPORT_LIMIT / sizeof(TraceStep))

typedef struct {
    TraceStep *steps;
    size_t count, capacity;
    bool limited;
} TraceArena;

static size_t trace_step(TraceArena *arena, const TraceStep *step)
{
    if (!arena || arena->limited) return 0;
    for (size_t i = 0; i < step->parent_count; ++i)
        if (!step->parents[i]) return 0;
    if (arena->count >= MD_REL_TRACE_CAPTURE_LIMIT) {
        arena->limited = true;
        return 0;
    }
    if (arena->count == arena->capacity) {
        size_t capacity = arena->capacity ? arena->capacity * 2u : 64u;
        if (capacity>MD_REL_TRACE_CAPTURE_LIMIT) capacity=MD_REL_TRACE_CAPTURE_LIMIT;
        if (capacity<=arena->capacity) {
            arena->limited=true;
            return 0;
        }
        TraceStep *steps = realloc(arena->steps, capacity * sizeof *steps);
        if (!steps) {
            arena->limited = true;
            return 0;
        }
        arena->steps = steps;
        arena->capacity = capacity;
    }
    arena->steps[arena->count++] = *step;
    return arena->count;
}

typedef struct {
    char name[MD_ID_LIMIT + 1];
    Term term;
} Role;

typedef struct {
    char relation[MD_ID_LIMIT + 1];
    size_t count;
    bool positive;
    Role roles[MD_REL_ROLES];
} Atom;

typedef struct { TermKind subject, object; } BinaryKinds;

typedef struct {
    Atom premises[MD_REL_PREMISES];
    Atom *extra_premises;
    size_t count;
    Atom head;
    unsigned priority;
    size_t source;
    uint64_t condition_dependencies[(MD_MAX_TURNS + 63u) / 64u];
    bool relevant;
    bool ground;
    BinaryKinds binary_kinds[MD_REL_PREMISES];
    MdRelTraceOperation trace_operation;
} Rule;

typedef struct {
    Atom atom;
    unsigned priority;
    uint64_t source_facts;
    bool used[MD_MAX_TURNS];
    size_t trace;
} Fact;

typedef struct {
    Fact *facts;
    size_t fact_count, fact_limit, rule_count;
    size_t *ground_index, ground_slots, ground_material, ground_material_limit;
    unsigned examined, ground_scope;
    Rule *rules;
    const Fact *possible;
    size_t possible_count;
    MdRelConditionGate gate;
    void *gate_context;
    TraceArena *trace;
    size_t trace_scope;
    size_t assumption_formulas[MD_REL_FORMULA_ASSUMPTIONS];
    size_t assumption_traces[MD_REL_FORMULA_ASSUMPTIONS];
    size_t assumption_count;
    Term local_terms[MD_REL_FORMULA_LOCAL_TERMS];
    size_t local_term_count;
} Closure;

typedef struct {
    const char *name;
    const Term *term;
} Binding;

typedef struct {
    Binding items[MD_REL_PREMISES * MD_REL_ROLES];
    size_t count;
} Bindings;

static bool kind_is(const MdJson *j, int i, MdJsonKind kind)
{
    return i >= 0 && (size_t)i < j->count && j->nodes[i].kind == kind;
}

static bool string_is(const MdJson *j, int i, const char *s)
{
    if (!kind_is(j, i, MD_JSON_STRING)) return false;
    const MdJsonNode *n = &j->nodes[i];
    return n->text_len == strlen(s) && memcmp(n->text, s, n->text_len) == 0;
}

static size_t child_count(const MdJson *j, int i)
{
    size_t count = 0;
    for (int p = j->nodes[i].child; p != -1; p = j->nodes[p].next) ++count;
    return count;
}

static bool object_size(const MdJson *j, int i, size_t size)
{
    return kind_is(j, i, MD_JSON_OBJECT) && child_count(j, i) == size;
}

static bool copy_id(char dest[MD_ID_LIMIT + 1], const char *s, size_t len)
{
    if (!md_identifier(s, len)) return false;
    memcpy(dest, s, len);
    dest[len] = '\0';
    return true;
}

static bool read_id(const MdJson *j, int i, char dest[MD_ID_LIMIT + 1])
{
    return kind_is(j, i, MD_JSON_STRING) &&
           copy_id(dest, j->nodes[i].text, j->nodes[i].text_len);
}

static bool read_term(const MdJson *j, int i, bool permit_variable, Term *out)
{
    if (!object_size(j, i, 2)) return false;
    int kind = md_json_get(j, i, "種別");
    out->literal_name = false;
    if (string_is(j, kind, "整数")) {
        out->kind = TERM_INTEGER;
        return md_integer_term(j, i, &out->value.integer);
    }
    if (string_is(j, kind, "主体")) out->kind = TERM_SUBJECT;
    else if (string_is(j, kind, "対象")) out->kind = TERM_OBJECT;
    else if (string_is(j, kind, "概念")) out->kind = TERM_CONCEPT;
    else if (permit_variable && string_is(j, kind, "束縛変数")) out->kind = TERM_VARIABLE;
    else return false;
    int spelling = md_json_get(j,i,"表記");
    if (spelling < 0) return read_id(j,md_json_get(j,i,"識別"),out->value.id);
    if (out->kind == TERM_VARIABLE || !kind_is(j,spelling,MD_JSON_STRING)) return false;
    const MdJsonNode *name = &j->nodes[spelling];
    if (!name->text_len || name->text_len > MD_ID_LIMIT) return false;
    for (size_t k = 0; k < name->text_len; ++k) {
        unsigned char c = (unsigned char)name->text[k];
        if (c < 0x20u || c == 0x7fu) return false;
    }
    memcpy(out->value.id,name->text,name->text_len);
    out->value.id[name->text_len] = '\0';
    out->literal_name = true;
    return true;
}

static int compare_roles(const void *a, const void *b)
{
    const Role *left = a;
    const Role *right = b;
    return strcmp(left->name, right->name);
}

static bool read_atom_with_arity(const MdJson *j, int i, bool permit_variable,
                                 bool allow_nullary, Atom *out)
{
    if (!object_size(j, i, 3) ||
        !read_id(j, md_json_get(j, i, "関係"), out->relation)) return false;
    int polarity = md_json_get(j, i, "極性");
    if (string_is(j, polarity, "肯定")) out->positive = true;
    else if (string_is(j, polarity, "否定")) out->positive = false;
    else return false;

    int roles = md_json_get(j, i, "役割");
    if (!kind_is(j, roles, MD_JSON_OBJECT)) return false;
    out->count = 0;
    for (int p = j->nodes[roles].child; p != -1; p = j->nodes[p].next) {
        if (out->count == MD_REL_ROLES) return false;
        Role *role = &out->roles[out->count++];
        const MdJsonNode *node = &j->nodes[p];
        if (!copy_id(role->name, node->key, node->key_len) ||
            !read_term(j, p, permit_variable, &role->term)) return false;
    }
    if (out->count == 0) return allow_nullary;
    qsort(out->roles, out->count, sizeof out->roles[0], compare_roles);
    return true;
}

static bool read_atom(const MdJson *j, int i, bool permit_variable, Atom *out)
{
    return read_atom_with_arity(j, i, permit_variable, false, out);
}

static bool variable_occurs(const Atom *atom, const char *name)
{
    for (size_t i = 0; i < atom->count; ++i) {
        const Term *term = &atom->roles[i].term;
        if (term->kind == TERM_VARIABLE && strcmp(term->value.id, name) == 0) return true;
    }
    return false;
}

static const Atom *rule_premise(const Rule *rule, size_t index)
{
    return index < MD_REL_PREMISES ? &rule->premises[index] :
                                   &rule->extra_premises[index - MD_REL_PREMISES];
}

static bool read_rule(const MdJson *j, int i, bool permit_variable, Rule *out)
{
    if (!object_size(j, i, 2) ||
        !read_atom(j, md_json_get(j, i, "後件"), permit_variable, &out->head)) return false;
    int premises = md_json_get(j, i, "前件");
    if (!kind_is(j, premises, MD_JSON_ARRAY)) return false;
    size_t capacity = out->extra_premises ? MD_REL_DOCUMENT_PREMISES : MD_REL_PREMISES;
    out->count = 0;
    for (int p = j->nodes[premises].child; p != -1; p = j->nodes[p].next) {
        size_t index = out->count;
        if (index == capacity) return false;
        Atom *atom = index < MD_REL_PREMISES ? &out->premises[index] :
                                             &out->extra_premises[index - MD_REL_PREMISES];
        if (!read_atom(j, p, permit_variable, atom)) return false;
        ++out->count;
    }
    if (out->count == 0) return false;
    for (size_t i_role = 0; i_role < out->head.count; ++i_role) {
        const Term *term = &out->head.roles[i_role].term;
        if (term->kind != TERM_VARIABLE) continue;
        bool bound = false;
        for (size_t p = 0; p < out->count; ++p) {
            if (variable_occurs(rule_premise(out, p), term->value.id)) {
                bound = true;
                break;
            }
        }
        if (!bound) return false;
    }
    return true;
}

static bool read_priority(const MdJson *j, int i, unsigned *out)
{
    unsigned value = 0;
    if (i != -1) {
        if (!kind_is(j, i, MD_JSON_NUMBER)) return false;
        const MdJsonNode *node = &j->nodes[i];
        for (size_t p = 0; p < node->text_len; ++p) {
            char ch = node->text[p];
            if (ch < '0' || ch > '9') return false;
            unsigned digit = (unsigned)(ch - '0');
            if (value > (MD_REL_PRIORITY - digit) / 10u) return false;
            value = value * 10u + digit;
        }
    }
    *out = value;
    return true;
}

static bool explicit_assumption(const MdJson *j, int body)
{
    return kind_is(j, body, MD_JSON_OBJECT) &&
           string_is(j, md_json_get(j, body, "情報源区分"), "明示入力") &&
           string_is(j, md_json_get(j, body, "認識種別"), "仮定");
}

static bool bounded_offset(const MdJson *j, int node, size_t *out)
{
    if (!kind_is(j,node,MD_JSON_NUMBER)) return false;
    const MdJsonNode *value = &j->nodes[node];
    size_t offset = 0;
    for (size_t i = 0; i < value->text_len; ++i) {
        char ch = value->text[i];
        if (ch < '0' || ch > '9') return false;
        offset = 10 * offset + (size_t)(ch - '0');
        if (offset > MD_DOCUMENT_LIMIT) return false;
    }
    *out = offset;
    return true;
}

static bool valid_applicability(const MdJson *j,int conditions)
{
    if (!kind_is(j,conditions,MD_JSON_ARRAY)) return false;
    size_t count = 0;
    char previous[MD_ID_LIMIT + 1] = {0};
    for (int i = j->nodes[conditions].child; i >= 0; i = j->nodes[i].next) {
        char id[MD_ID_LIMIT + 1];
        if (++count > MD_REL_APPLICABILITY_LIMIT || !read_id(j,i,id) ||
            strcmp(previous,id) >= 0) return false;
        memcpy(previous,id,strlen(id) + 1);
    }
    return true;
}

int md_rel_applicability(const MdJson *j,int body)
{
    if (!j) return -1;
    if (!string_is(j,md_json_get(j,body,"情報源区分"),"外部取得") &&
        (!explicit_assumption(j,body) || md_json_get(j,body,"規則")<0)) return -1;
    int conditions=md_json_get(j,body,"適用条件");
    return kind_is(j,conditions,MD_JSON_ARRAY) && j->nodes[conditions].child>=0 ? conditions : -1;
}

bool md_rel_web_evidence(const MdJson *j, int body, MdRelDocument *out)
{
    if (!j || !out || !object_size(j,body,5) ||
        !string_is(j,md_json_get(j,body,"情報源区分"),"外部取得") ||
        !string_is(j,md_json_get(j,body,"認識種別"),"資料記載")) return false;
    int source = md_json_get(j,body,"資料参照");
    int span = md_json_get(j,source,"資料位置");
    int conditions = md_json_get(j,body,"適用条件");
    MdRelDocument ref;
    if (!object_size(j,source,2) || !read_id(j,md_json_get(j,source,"資料ID"),ref.id) ||
        !object_size(j,span,2) ||
        !bounded_offset(j,md_json_get(j,span,"開始"),&ref.begin) ||
        !bounded_offset(j,md_json_get(j,span,"終了"),&ref.end) ||
        ref.begin >= ref.end || !valid_applicability(j,conditions)) return false;
    ref.conditions = conditions;
    *out = ref;
    return true;
}

static bool read_material(const MdJson *j, int body, Atom *atom, Rule *rule,
                          bool *is_rule, unsigned *priority)
{
    if (!explicit_assumption(j, body)) {
        MdRelDocument ref;
        if (!md_rel_web_evidence(j,body,&ref)) return false;
        *is_rule = false;
        *priority = 0;
        return read_atom(j,md_json_get(j,body,"命題"),false,atom);
    }
    int proposition = md_json_get(j, body, "命題");
    int pattern = md_json_get(j, body, "規則");
    int rank = md_json_get(j, body, "優先");
    int corrects = md_json_get(j, body, "訂正対象");
    int conditions = md_json_get(j,body,"適用条件");
    size_t fields = 3;
    if (rank != -1) ++fields;
    if (conditions >= 0) {
        if (pattern < 0 || !valid_applicability(j,conditions)) return false;
        ++fields;
    }
    if (corrects != -1) {
        char id[MD_ID_LIMIT + 1];
        if (!read_id(j, corrects, id)) return false;
        ++fields;
    }
    if (child_count(j, body) != fields || (proposition == -1) == (pattern == -1) ||
        !read_priority(j, rank, priority)) return false;
    *is_rule = pattern != -1;
    return *is_rule ? read_rule(j, pattern, true, rule) : read_atom(j, proposition, false, atom);
}

bool md_rel_material_valid(const MdJson *j, int body)
{
    Atom atom = {0};
    Rule rule = {0};
    bool is_rule;
    unsigned priority;
    return j && read_material(j, body, &atom, &rule, &is_rule, &priority);
}

static bool terms_equal(const Term *a, const Term *b)
{
    return a->kind == b->kind && a->literal_name == b->literal_name &&
           (a->kind == TERM_INTEGER ? a->value.integer == b->value.integer :
                                      strcmp(a->value.id, b->value.id) == 0);
}

static bool same_roles(const Atom *a, const Atom *b)
{
    if (a->count != b->count || strcmp(a->relation, b->relation) != 0) return false;
    for (size_t i = 0; i < a->count; ++i) {
        if (strcmp(a->roles[i].name, b->roles[i].name) != 0) return false;
    }
    return true;
}

static bool same_atom(const Atom *a, const Atom *b, bool compare_sign)
{
    if ((compare_sign && a->positive != b->positive) || !same_roles(a, b)) return false;
    for (size_t i = 0; i < a->count; ++i) {
        if (!terms_equal(&a->roles[i].term, &b->roles[i].term)) return false;
    }
    return true;
}

static bool json_space(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

bool md_rel_web_claim_matches(const MdJson *j, int body, const MdRelDocument *ref,
                              const char *source, size_t bytes)
{
    if (!j || !ref || !source || bytes > MD_DOCUMENT_LIMIT) return false;
    size_t begin = 0, end = bytes;
    while (begin < end && json_space(source[begin])) ++begin;
    while (end > begin && json_space(source[end - 1])) --end;
    if (begin == end || ref->begin != begin || ref->end != end) return false;

    /* The source must itself be a complete typed atom. Keep its position in
       the original bytes and allow formatting whitespace outside strings. */
    char line[MD_DOCUMENT_LIMIT];
    bool quoted = false, escaped = false;
    for (size_t i = begin; i < end; ++i) {
        char ch = source[i];
        line[i - begin] = !quoted && (ch == '\n' || ch == '\r') ? ' ' : ch;
        if (escaped) escaped = false;
        else if (quoted && ch == '\\') escaped = true;
        else if (ch == '"') quoted = !quoted;
    }
    MdJson source_json;
    Atom expected = {0}, observed = {0};
    return md_json_parse(&source_json,line,end - begin) &&
           read_atom(&source_json,0,false,&observed) &&
           read_atom(j,md_json_get(j,body,"命題"),false,&expected) &&
           same_atom(&observed,&expected,true);
}

bool md_rel_same_target(const MdJson *a, int ab, const MdJson *b, int bb)
{
    Atom left = {0}, right = {0};
    Rule lhs = {0}, rhs = {0};
    bool left_rule, right_rule;
    unsigned priority;
    if (!a || !b || !explicit_assumption(a,ab) || !explicit_assumption(b,bb) ||
        !read_material(a, ab, &left, &lhs, &left_rule, &priority) ||
        !read_material(b, bb, &right, &rhs, &right_rule, &priority) ||
        left_rule != right_rule) return false;
    if (!left_rule) return same_atom(&left, &right, false);

    /* Changing the premise or conclusion requires cancelling the rule and registering a new one. */
    if (lhs.count != rhs.count || !same_atom(&lhs.head, &rhs.head, true)) return false;
    for (size_t i = 0; i < lhs.count; ++i) {
        if (!same_atom(&lhs.premises[i], &rhs.premises[i], true)) return false;
    }
    return true;
}

bool md_rel_goal_valid(const MdJson *j, int atom)
{
    Atom goal = {0};
    return j && read_atom(j, atom, false, &goal);
}

static void write_id(MdWriter *w, const char *id)
{
    md_quote_n(w, id, strlen(id));
}

static void write_term(MdWriter *w, const Term *term)
{
    md_write(w, "{\"種別\":");
    if (term->kind == TERM_INTEGER) {
        char number[32];
        int n = snprintf(number, sizeof number, "%" PRId64, term->value.integer);
        if (n <= 0 || (size_t)n >= sizeof number) {
            w->ok = false;
            return;
        }
        md_write(w, "\"整数\",\"値\":");
        md_quote_n(w, number, (size_t)n);
    } else {
        const char *type = term->kind == TERM_SUBJECT ? "主体" :
                           term->kind == TERM_OBJECT ? "対象" : "概念";
        write_id(w, type);
        md_write(w,term->literal_name ? ",\"表記\":" : ",\"識別\":");
        write_id(w,term->value.id);
    }
    md_write(w, "}");
}

static void write_atom(MdWriter *w,const Atom *goal)
{
    md_write(w,"{\"関係\":");
    write_id(w,goal->relation);
    md_write(w,",\"役割\":{");
    for (size_t i=0;i<goal->count;++i) {
        if (i) md_write(w,",");
        write_id(w,goal->roles[i].name);
        md_write(w,":");
        write_term(w,&goal->roles[i].term);
    }
    md_write(w,goal->positive ? "},\"極性\":\"肯定\"}" : "},\"極性\":\"否定\"}");
}

bool md_rel_write_goal(MdWriter *w, const MdJson *j, int atom)
{
    Atom goal = {0};
    if (!w || !j || !read_atom(j, atom, false, &goal)) return false;
    write_atom(w,&goal);
    return w->ok;
}

static const Term *lookup_binding(const Bindings *bindings, const char *name)
{
    for (size_t i = 0; i < bindings->count; ++i) {
        if (strcmp(bindings->items[i].name, name) == 0) return bindings->items[i].term;
    }
    return NULL;
}

static bool bind_atom(const Atom *pattern, const Atom *fact, Bindings *bindings)
{
    if (pattern->positive != fact->positive || !same_roles(pattern, fact)) return false;
    for (size_t i = 0; i < pattern->count; ++i) {
        const Term *expected = &pattern->roles[i].term;
        const Term *actual = &fact->roles[i].term;
        if (expected->kind != TERM_VARIABLE) {
            if (!terms_equal(expected, actual)) return false;
            continue;
        }
        const char *name = expected->value.id;
        const Term *prior = lookup_binding(bindings, name);
        if (prior) {
            if (!terms_equal(prior, actual)) return false;
        } else {
            if (bindings->count == MD_REL_PREMISES * MD_REL_ROLES) return false;
            bindings->items[bindings->count++] = (Binding){name, actual};
        }
    }
    return true;
}

static MdRelStatus add_fact_traced(Closure *c, const Fact *fact, const TraceStep *step, bool *changed)
{
    size_t first = 0, end = c->fact_count;
    if (c->ground_index) {
        size_t key = (size_t)fact->atom.roles[0].term.value.integer;
        if (key >= c->ground_slots) return MD_REL_ERROR;
        size_t found = c->ground_index[key];
        first = found ? found - 1u : end;
        end = found ? found : end;
    }
    for (size_t i = first; i < end; ++i) {
        Fact *prior = &c->facts[i];
        if (!same_atom(&prior->atom, &fact->atom, true)) continue;
        /* A tied source-backed proof is useful to research. Preserve the first
           proof of the same rank and origin so cycles cannot inflate it. */
        if (prior->priority < fact->priority ||
            (prior->priority == fact->priority && !prior->source_facts && fact->source_facts)) {
            *prior = *fact;
            if (step) prior->trace = trace_step(c->trace, step);
            *changed = true;
        }
        return MD_REL_OK;
    }
    if (c->fact_count == c->fact_limit) return MD_REL_LIMIT;
    if (c->ground_index) {
        size_t key = (size_t)fact->atom.roles[0].term.value.integer;
        size_t limit = c->ground_material_limit ? c->ground_material_limit : MD_REL_FACTS;
        if (key % 2u == 0 && ++c->ground_material > limit) return MD_REL_LIMIT;
        c->ground_index[key] = c->fact_count + 1u;
    }
    Fact *accepted = &c->facts[c->fact_count++];
    *accepted = *fact;
    if (step) accepted->trace = trace_step(c->trace, step);
    *changed = true;
    return MD_REL_OK;
}

static MdRelStatus add_fact(Closure *c, const Fact *fact, bool *changed)
{
    return add_fact_traced(c, fact, NULL, changed);
}

static void collect_rule_dependencies(const Rule *rule,bool used[MD_MAX_TURNS])
{
    if (rule->source >= MD_MAX_TURNS) return;
    used[rule->source] = true;
    for (size_t word = 0; word < sizeof rule->condition_dependencies / sizeof *rule->condition_dependencies; ++word) {
        uint64_t bits = rule->condition_dependencies[word];
        for (size_t bit = 0; bits; ++bit, bits >>= 1)
            if (bits & UINT64_C(1)) used[64u * word + bit] = true;
    }
}

static MdRelStatus derive(Closure *c, const Rule *rule, const Bindings *bindings,
                          const Fact *const *premises, bool *changed)
{
    Fact candidate = {0};
    candidate.atom = rule->head;
    for (size_t i = 0; i < candidate.atom.count; ++i) {
        Term *term = &candidate.atom.roles[i].term;
        if (term->kind != TERM_VARIABLE) continue;
        const Term *bound = lookup_binding(bindings, term->value.id);
        if (!bound) return MD_REL_ERROR;
        *term = *bound;
    }

    candidate.priority = rule->priority;
    for (size_t p = 0; p < rule->count; ++p) {
        const Fact *premise = premises[p];
        if (premise->priority < candidate.priority) candidate.priority = premise->priority;
        candidate.source_facts |= premise->source_facts;
        for (size_t i = 0; i < MD_MAX_TURNS; ++i) candidate.used[i] |= premise->used[i];
    }
    collect_rule_dependencies(rule,candidate.used);
    if (c->trace) {
        /* Material-to-supported promotion shares the selected proof. */
        if (rule->trace_operation == MD_REL_TRACE_NONE) {
            candidate.trace = premises[0]->trace;
            return add_fact(c, &candidate, changed);
        }
        TraceStep step = {
            .operation=rule->trace_operation,
            .formula=(size_t)candidate.atom.roles[0].term.value.integer / 2u,
            .source=MD_REL_DOCUMENT_LIMIT, .scope=c->trace_scope, .parent_count=rule->count
        };
        for (size_t p = 0; p < rule->count; ++p) step.parents[p] = premises[p]->trace;
        return add_fact_traced(c, &candidate, &step, changed);
    }
    return add_fact(c, &candidate, changed);
}

static Atom binary_pattern(const char *relation, char subject, char object)
{
    Atom atom = {.count=2,.positive=true,.roles={
        {.name="object",.term={.kind=TERM_VARIABLE}},
        {.name="subject",.term={.kind=TERM_VARIABLE}}
    }};
    memcpy(atom.relation, relation, strlen(relation) + 1);
    atom.roles[0].term.value.id[0] = object;
    atom.roles[1].term.value.id[0] = subject;
    return atom;
}

static void add_source_rules(Closure *c)
{
    /* Source class inclusion preserves membership. Declared causal edges
       license potential reachability under their own relation. Both families
       are positive and use the stored-rule proof and conflict machinery. */
    const BinaryKinds inclusion = {TERM_CONCEPT, TERM_CONCEPT};
    const BinaryKinds membership = {TERM_OBJECT, TERM_CONCEPT};
    const BinaryKinds causal = {TERM_OBJECT, TERM_OBJECT};
    const struct {
        const char *head, *left, *right;
        BinaryKinds left_kinds, right_kinds;
    } declared[] = {
        {"is-a", "is-a", MD_REL_CLASS_INCLUSION, membership, inclusion},
        {MD_REL_CLASS_INCLUSION, MD_REL_CLASS_INCLUSION, MD_REL_CLASS_INCLUSION,
         inclusion, inclusion},
        {MD_REL_CAUSAL_CONSEQUENCE, "activates", NULL, causal, causal},
        {MD_REL_CAUSAL_CONSEQUENCE, "produces", NULL, causal, causal},
        {MD_REL_CAUSAL_CONSEQUENCE, "causes", NULL, causal, causal},
        {MD_REL_CAUSAL_CONSEQUENCE, MD_REL_CAUSAL_CONSEQUENCE, MD_REL_CAUSAL_CONSEQUENCE,
         causal, causal}
    };
    _Static_assert(sizeof declared / sizeof *declared == MD_REL_SOURCE_RULES, "source rule capacity");
    for (size_t i = 0; i < sizeof declared / sizeof *declared; ++i) {
        Rule *rule = &c->rules[c->rule_count++];
        const char *right = declared[i].right;
        *rule = (Rule){.count=right ? 2u : 1u,.priority=MD_REL_PRIORITY,.source=MD_MAX_TURNS};
        rule->head = binary_pattern(declared[i].head, 'a', right ? 'c' : 'b');
        rule->premises[0] = binary_pattern(declared[i].left, 'a', 'b');
        rule->binary_kinds[0] = declared[i].left_kinds;
        if (right) {
            rule->premises[1] = binary_pattern(right, 'b', 'c');
            rule->binary_kinds[1] = declared[i].right_kinds;
        }
    }
}

static bool bind_premise(const Rule *rule, size_t index, const Fact *fact, Bindings *bindings)
{
    const Atom *pattern = &rule->premises[index];
    if (!bind_atom(pattern, &fact->atom, bindings)) return false;
    if (rule->source < MD_MAX_TURNS) return true;
    BinaryKinds kinds = rule->binary_kinds[index];
    return fact->atom.roles[0].term.kind == kinds.object &&
           fact->atom.roles[1].term.kind == kinds.subject;
}

static bool usable_premise(const Closure *c, const Fact *premise)
{
    for (size_t i = 0; i < c->possible_count; ++i) {
        const Fact *other = &c->possible[i];
        if (other->atom.positive != premise->atom.positive &&
            other->priority >= premise->priority &&
            same_atom(&other->atom, &premise->atom, false)) return false;
    }
    return true;
}

static MdRelStatus apply_ground_rule(Closure *c, const Rule *rule, size_t available,
                                      unsigned work_limit, bool *changed)
{
    const Fact *proof[MD_REL_DOCUMENT_PREMISES] = {0};
    for (size_t p = 0; p < rule->count; ++p) {
        const Atom *needed = rule_premise(rule, p);
        if (c->ground_index) {
            size_t key = (size_t)needed->roles[0].term.value.integer;
            if (key >= c->ground_slots) return MD_REL_ERROR;
            size_t found = c->ground_index[key];
            if (c->examined++ == work_limit) return MD_REL_LIMIT;
            if (found && found <= available) proof[p] = &c->facts[found - 1u];
        } else {
            for (size_t i = 0; i < available; ++i) {
                const Fact *fact = &c->facts[i];
                if (c->examined++ == work_limit) return MD_REL_LIMIT;
                if (!same_atom(needed, &fact->atom, true) || !usable_premise(c, fact)) continue;
                proof[p] = fact;
                break;
            }
        }
        if (!proof[p]) return MD_REL_OK;
    }
    const Bindings bindings = {0};
    return derive(c, rule, &bindings, proof, changed);
}

/* Candidate generation is monotone on each sign, without deriving one sign
   from absence of the other. The strongest proof may improve across passes. */
static MdRelStatus saturate(Closure *c, unsigned work_limit)
{
    bool changed;
    do {
        changed = false;
        size_t available = c->fact_count;
        for (size_t r = 0; r < c->rule_count; ++r) {
            const Rule *rule = &c->rules[r];
            if (!rule->relevant) continue;
            if (rule->ground || rule->extra_premises) {
                MdRelStatus status = apply_ground_rule(c, rule, available, work_limit, &changed);
                if (status != MD_REL_OK) return status;
                continue;
            }
            for (size_t i = 0; i < available; ++i) {
                Bindings left_bindings = {0};
                const Fact *left = &c->facts[i];
                if (c->examined++ == work_limit) return MD_REL_LIMIT;
                if (!bind_premise(rule, 0, left, &left_bindings) ||
                    !usable_premise(c, left)) continue;
                if (rule->count == 1) {
                    const Fact *proof[] = {left};
                    MdRelStatus status = derive(c, rule, &left_bindings, proof, &changed);
                    if (status != MD_REL_OK) return status;
                    continue;
                }
                for (size_t k = 0; k < available; ++k) {
                    Bindings combined = left_bindings;
                    const Fact *right = &c->facts[k];
                    if (c->examined++ == work_limit) return MD_REL_LIMIT;
                    if (!bind_premise(rule, 1, right, &combined) ||
                        !usable_premise(c, right)) continue;
                    const Fact *proof[] = {left, right};
                    MdRelStatus status = derive(c, rule, &combined, proof, &changed);
                    if (status != MD_REL_OK) return status;
                }
            }
        }
    } while (changed);
    return MD_REL_OK;
}

static bool scalar_evidence(const MdJson *j, int body)
{
    if (!explicit_assumption(j, body)) return false;
    int correction = md_json_get(j, body, "訂正対象");
    if (correction != -1) {
        char id[MD_ID_LIMIT + 1];
        if (!read_id(j, correction, id)) return false;
    }
    int64_t value;
    return object_size(j, body, correction == -1 ? 3u : 4u) &&
           md_integer_term(j, md_json_get(j, body, "値"), &value);
}

static MdRelStatus load_evidence(Closure *c, const MdRecorded *records, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        const MdRecorded *r = &records[i];
        if (!r->active || r->kind != MD_SAVE_EVIDENCE) continue;
        MdJson j;
        if (!r->wire || !md_json_parse(&j, r->wire, strlen(r->wire)) ||
            !string_is(&j, md_json_get(&j, 0, "種別"), "根拠") ||
            !string_is(&j, md_json_get(&j, 0, "識別"), r->id)) return MD_REL_ERROR;
        int body = md_json_get(&j, 0, "本体");
        MdDocumentView document;
        if (scalar_evidence(&j, body) || md_document_read(&j,&document)) continue;

        Fact fact = {0};
        Rule *rule = &c->rules[c->rule_count];
        bool is_rule, changed;
        unsigned priority;
        if (!read_material(&j, body, &fact.atom, rule, &is_rule, &priority)) return MD_REL_ERROR;
        int conditions = md_rel_applicability(&j,body);
        if (c->facts && conditions >= 0) {
            bool applies = false;
            if (c->gate && !c->gate(c->gate_context,&j,conditions,&applies,fact.used))
                return MD_REL_ERROR;
            if (!applies) continue;
        }
        if (is_rule) {
            rule->priority = priority;
            rule->source = i;
            memset(rule->condition_dependencies,0,sizeof rule->condition_dependencies);
            if (c->facts && conditions >= 0) {
                for (size_t d = 0; d < count; ++d)
                    if (fact.used[d]) rule->condition_dependencies[d / 64u] |= UINT64_C(1) << (d % 64u);
            }
            ++c->rule_count;
        } else if (c->facts) {
            fact.priority = priority;
            fact.used[i] = true;
            MdRelStatus status = add_fact(c, &fact, &changed);
            if (status != MD_REL_OK) return status;
        }
    }
    return MD_REL_OK;
}

/* Disjoint relation/role signatures cannot prove the goal even through a join.
   Keep only rules reachable backward from a support of either goal sign. */
static void mark_relevant_rules(Closure *c, const Atom *goals, size_t count)
{
    for (size_t i = 0; i < c->rule_count; ++i) {
        Rule *rule = &c->rules[i];
        rule->relevant = false;
        for (size_t k = 0; k < count && !rule->relevant; ++k)
            rule->relevant = same_roles(&rule->head, &goals[k]);
    }
    bool changed;
    do {
        changed = false;
        for (size_t i = 0; i < c->rule_count; ++i) {
            Rule *needed = &c->rules[i];
            if (!needed->relevant) continue;
            for (size_t p = 0; p < needed->count; ++p) {
                const Atom *premise = rule_premise(needed, p);
                for (size_t r = 0; r < c->rule_count; ++r) {
                    Rule *candidate = &c->rules[r];
                    if (!candidate->relevant && same_roles(&candidate->head, premise)) {
                        candidate->relevant = true;
                        changed = true;
                    }
                }
            }
        }
    } while (changed);
}

static void decision_goals(const MdJson *j, int judgment, int goals[MD_JSON_NODES],
                           size_t *count)
{
    int body = md_json_get(j, judgment, "本体");
    int atom = md_json_get(j, body, "照会命題");
    if (atom >= 0) goals[(*count)++] = atom;

    int result = md_json_get(j, body, "成果");
    int parts = md_json_get(j, result, "部分");
    if (!kind_is(j, parts, MD_JSON_ARRAY)) return;
    for (int item = j->nodes[parts].child; item >= 0; item = j->nodes[item].next) {
        decision_goals(j, md_json_get(j, item, "判断"), goals, count);
    }
}

static bool may_match_fact(const Atom *pattern, const Atom *fact)
{
    /* Opposing support also affects the eligibility of a rule premise. */
    Atom either_sign = *fact;
    either_sign.positive = pattern->positive;
    Bindings bindings = {0};
    return bind_atom(pattern, &either_sign, &bindings);
}

static void mark_affected_rules(Rule *rules, size_t count, const Atom *seed, bool seed_is_rule)
{
    size_t ready[MD_MAX_TURNS];
    size_t queued = 0;
    for (size_t i = 0; i < count; ++i) {
        Rule *rule = &rules[i];
        for (size_t p = 0; p < rule->count && !rule->relevant; ++p) {
            rule->relevant = seed_is_rule ? same_roles(&rule->premises[p], seed) :
                                           may_match_fact(&rule->premises[p], seed);
        }
        if (rule->relevant) ready[queued++] = i;
    }
    for (size_t i = 0; i < queued; ++i) {
        const Atom *head = &rules[ready[i]].head;
        for (size_t r = 0; r < count; ++r) {
            Rule *consumer = &rules[r];
            for (size_t p = 0; p < consumer->count && !consumer->relevant; ++p) {
                if (same_roles(head, &consumer->premises[p])) {
                    consumer->relevant = true;
                    ready[queued++] = r;
                }
            }
        }
    }
}

bool md_rel_material_may_affect(const MdJson *material, const MdJson *decision,
                                const MdRecorded *records, size_t count)
{
    if (!material || !decision) return true;
    int goals[MD_JSON_NODES];
    size_t goal_count = 0;
    decision_goals(decision, 0, goals, &goal_count);
    if (!goal_count) return false;

    int body = md_json_get(material, 0, "本体");
    if (scalar_evidence(material, body)) return false;
    Atom fact = {0};
    Rule new_rule = {0};
    bool is_rule;
    unsigned priority;
    if (!read_material(material, body, &fact, &new_rule, &is_rule, &priority)) return true;
    const Atom *seed = is_rule ? &new_rule.head : &fact;
    for (size_t i = 0; i < goal_count; ++i) {
        Atom goal = {0};
        if (!read_atom(decision, goals[i], false, &goal)) return true;
        if (is_rule ? may_match_fact(seed, &goal) : same_atom(seed, &goal, false)) return true;
    }
    if (!count) return false;
    if (!records || count > MD_MAX_TURNS) return true;
    /* Reachability needs the active rule shapes, without saturating facts. */
    Closure graph = {0};
    graph.rules = calloc(count, sizeof *graph.rules);
    if (!graph.rules) return true;
    if (load_evidence(&graph, records, count) != MD_REL_OK) {
        free(graph.rules);
        return true;
    }

    mark_affected_rules(graph.rules, graph.rule_count, seed, is_rule);
    bool affected = false;
    for (size_t i = 0; i < goal_count && !affected; ++i) {
        Atom goal = {0};
        if (!read_atom(decision, goals[i], false, &goal)) {
            affected = true;
            break;
        }
        for (size_t r = 0; r < graph.rule_count && !affected; ++r) {
            const Rule *rule = &graph.rules[r];
            affected = rule->relevant && may_match_fact(&rule->head, &goal);
        }
    }
    free(graph.rules);
    return affected;
}

static bool opposition_possible(const Closure *c)
{
    for (size_t i = 0; i < c->fact_count; ++i) {
        const Fact *fact = &c->facts[i];
        for (size_t k = 0; k < i; ++k) {
            const Fact *other = &c->facts[k];
            if (other->atom.positive != fact->atom.positive &&
                same_atom(&other->atom, &fact->atom, false)) return true;
        }
    }
    return false;
}

static MdTruth selected_facts(const Closure *c, const Atom *goal,
                               const Fact **matching, const Fact **opposing)
{
    *matching = NULL;
    *opposing = NULL;
    for (size_t i = 0; i < c->fact_count; ++i) {
        const Fact *fact = &c->facts[i];
        if (!same_atom(&fact->atom, goal, false)) continue;
        if (fact->atom.positive == goal->positive) *matching = fact;
        else *opposing = fact;
    }
    if (*matching && *opposing) {
        if ((*matching)->priority > (*opposing)->priority) *opposing = NULL;
        else if ((*opposing)->priority > (*matching)->priority) *matching = NULL;
    }
    return (MdTruth)((*matching ? MD_TRUTH_TRUE : 0) | (*opposing ? MD_TRUTH_FALSE : 0));
}

static void collect_result(const Closure *c, const Atom *goal, MdRelResult *out)
{
    const Fact *matching, *opposing;
    out->truth = selected_facts(c, goal, &matching, &opposing);
    for (size_t i = 0; i < MD_MAX_TURNS; ++i) {
        out->used[i] = (matching && matching->used[i]) || (opposing && opposing->used[i]);
    }
}

MdRelStatus md_rel_support(const MdJson *j, int atom, const MdRecorded *records,
                           size_t count, MdRelResult *out)
{
    return md_rel_support_scoped(j,atom,records,count,NULL,NULL,out);
}

typedef struct {
    Atom premises[MD_REL_PREMISES];
    size_t count;
} GroundPremises;

static bool same_premises(const GroundPremises *a,const GroundPremises *b)
{
    if (a->count!=b->count) return false;
    for (size_t i=0;i<a->count;++i) {
        bool present=false;
        for (size_t k=0;k<b->count;++k)
            if (same_atom(&a->premises[i],&b->premises[k],true)) present=true;
        if (!present) return false;
    }
    return true;
}

static MdRelStatus collect_explanations(const Closure *closure,const Atom *observation,
                                        const MdRecorded *records,MdRelExplanations *out)
{
    GroundPremises prior[MD_REL_EXPLANATION_LIMIT];
    MdWriter list={out->candidates,0,sizeof out->candidates,true};
    md_write(&list,"[");
    for (size_t i=0;i<closure->rule_count;++i) {
        const Rule *rule=&closure->rules[i];
        Bindings bindings={0};
        if (!bind_atom(&rule->head,observation,&bindings)) continue;
        GroundPremises next={0};
        bool ungrounded=false, excluded=false;
        for (size_t p=0;p<rule->count;++p) {
            Atom premise=rule->premises[p];
            bool bound=true;
            for (size_t r=0;r<premise.count;++r) {
                Term *term=&premise.roles[r].term;
                if (term->kind!=TERM_VARIABLE) continue;
                const Term *value=lookup_binding(&bindings,term->value.id);
                if (!value) {bound=false;break;}
                *term=*value;
            }
            if (!bound) {ungrounded=true;continue;}
            if (same_atom(&premise,observation,false)) {excluded=true;break;}
            MdRelResult support;
            collect_result(closure,&premise,&support);
            if (support.truth==MD_TRUTH_FALSE) {
                for (size_t evidence=0;evidence<MD_MAX_TURNS;++evidence)
                    out->used[evidence]|=support.used[evidence];
                excluded=true;break;
            }
            if (!next.count || !same_atom(&premise,&next.premises[0],true))
                next.premises[next.count++]=premise;
        }
        if (excluded) continue;
        if (ungrounded) {
            ++out->ungrounded;
            collect_rule_dependencies(rule,out->used);
            continue;
        }
        /* A rule with incompatible premises cannot explain an observation. */
        if (next.count==2u && same_atom(&next.premises[0],&next.premises[1],false)) continue;
        bool duplicate=false;
        for (size_t k=0;k<out->count;++k)
            if (same_premises(&prior[k],&next)) duplicate=true;
        collect_rule_dependencies(rule,out->used);
        if (duplicate) continue;
        if (out->count==MD_REL_EXPLANATION_LIMIT) return MD_REL_LIMIT;
        if (out->count) md_write(&list,",");
        prior[out->count++]=next;
        md_write(&list,"{\"規則根拠\":");
        write_id(&list,records[rule->source].id);
        md_write(&list,",\"前件\":[");
        for (size_t p=0;p<next.count;++p) {
            if (p) md_write(&list,",");
            write_atom(&list,&next.premises[p]);
        }
        md_write(&list,"]}");
        if (!list.ok) return MD_REL_LIMIT;
    }
    md_write(&list,"]");
    return list.ok ? MD_REL_OK : MD_REL_LIMIT;
}

static MdRelStatus run_scoped_closure(Closure *c, const MdRecorded *records, size_t count,
                                        const Atom *goals, size_t goal_count,
                                        const Fact *sources, size_t source_count)
{
    MdRelStatus status = load_evidence(c, records, count);
    for (size_t i = 0; i < source_count && status == MD_REL_OK; ++i) {
        bool changed;
        status = add_fact(c, &sources[i], &changed);
    }
    if (status != MD_REL_OK) return status;
    if (source_count) add_source_rules(c);
    mark_relevant_rules(c, goals, goal_count);
    return saturate(c, MD_REL_WORK);
}

static MdRelStatus evaluate_closure(Closure *c, const MdRecorded *records, size_t count,
                                    const Atom *goals, size_t goal_count,
                                    const Fact *sources, size_t source_count)
{
    size_t capacity = source_count ? MD_REL_SOURCE_RULES : 0;
    for (size_t i = 0; i < count; ++i) {
        if (records[i].active && records[i].kind == MD_SAVE_EVIDENCE) ++capacity;
    }
    if (!capacity) return MD_REL_OK;
    c->fact_limit = MD_REL_FACTS;
    c->facts = calloc(c->fact_limit, sizeof *c->facts);
    c->rules = calloc(capacity, sizeof *c->rules);
    if (!c->facts || !c->rules) return MD_REL_ERROR;
    MdRelStatus status = run_scoped_closure(c, records, count, goals, goal_count,
                                            sources, source_count);
    if (status == MD_REL_OK && c->rule_count && opposition_possible(c)) {
        /* Reuse saturation from the original facts. Opposing support in the
           unrestricted closure bounds what can compete with any premise.
           Hence a tied or defeated premise cannot establish a conclusion,
           even if opposition appeared after that premise during the first
           pass. Cyclic ambiguity may conservatively withhold a derivation. */
        Fact *optimistic = c->facts;
        c->possible = optimistic;
        c->possible_count = c->fact_count;
        c->facts = calloc(c->fact_limit, sizeof *c->facts);
        c->fact_count = 0;
        c->rule_count = 0;
        status = c->facts ? run_scoped_closure(c, records, count, goals, goal_count,
                                              sources, source_count) : MD_REL_ERROR;
        c->possible = NULL;
        c->possible_count = 0;
        free(optimistic);
    }
    return status;
}

static MdRelStatus evaluate_scoped(const MdJson *j,int atom,const MdRecorded *records,
                                    size_t count,MdRelConditionGate gate,void *context,
                                    MdRelResult *out,MdRelExplanations *explanations)
{
    Atom goal = {0};
    if (!j || !out || (!records && count) || !read_atom(j, atom, false, &goal)) {
        return MD_REL_INVALID;
    }
    if (count > MD_MAX_TURNS) return MD_REL_LIMIT;
    Closure closure = {.gate=gate,.gate_context=context};
    MdRelStatus status = evaluate_closure(&closure, records, count, &goal, 1, NULL, 0);
    if (status==MD_REL_OK) {
        collect_result(&closure,&goal,out);
        if (explanations) {
            explanations->observation=out->truth;
            memcpy(explanations->used,out->used,sizeof explanations->used);
            if (out->truth==MD_TRUTH_TRUE)
                status=collect_explanations(&closure,&goal,records,explanations);
        }
    }
    free(closure.facts);
    free(closure.rules);
    return status;
}

MdRelStatus md_rel_support_scoped(const MdJson *j,int atom,const MdRecorded *records,
                                  size_t count,MdRelConditionGate gate,void *context,
                                  MdRelResult *out)
{
    return evaluate_scoped(j,atom,records,count,gate,context,out,NULL);
}

static bool read_source_json(MdJson *j, const char *wire, size_t bytes)
{
    return wire && bytes && bytes <= MD_RECORD_LIMIT && md_json_parse(j, wire, bytes);
}

static bool read_source_atom(const char *wire, size_t bytes, Atom *atom)
{
    MdJson j;
    return read_source_json(&j, wire, bytes) && read_atom(&j, 0, false, atom);
}

MdRelStatus md_rel_bind_source_atom(const char *wire,size_t bytes,MdRelSourceIdentity resolve,
                                   void *context,MdWriter *out,bool *bound)
{
    if (!bound) return MD_REL_INVALID;
    *bound=false;
    if (!wire || !bytes || !resolve || !out || !out->buf) return MD_REL_INVALID;
    if (bytes>MD_RECORD_LIMIT || !out->ok || out->len>=out->cap) return MD_REL_LIMIT;

    Atom atom;
    if (!read_source_atom(wire,bytes,&atom)) return MD_REL_INVALID;
    /* Named entities establish the context before concepts are resolved. */
    for (unsigned phase=0;phase<2u;++phase) {
        for (size_t i=0;i<atom.count;++i) {
            Term *term=&atom.roles[i].term;
            bool concept=term->kind==TERM_CONCEPT;
            if (term->kind==TERM_INTEGER || concept!=(phase==1u)) continue;
            const char *key=resolve(context,term->value.id,strlen(term->value.id),concept);
            if (!key) return MD_REL_OK;
            size_t length=strlen(key);
            if (!md_identifier(key,length)) return MD_REL_INVALID;
            memmove(term->value.id,key,length+1u);
            term->literal_name=false;
        }
    }

    MdWriter projected=*out;
    write_atom(&projected,&atom);
    if (!projected.ok) {
        out->buf[out->len]='\0';
        return MD_REL_LIMIT;
    }
    *out=projected;
    *bound=true;
    return MD_REL_OK;
}

static bool source_document(const MdRecorded *record)
{
    MdJson j;
    MdDocumentView document;
    return record->active && record->kind == MD_SAVE_EVIDENCE && record->wire &&
           md_json_parse(&j, record->wire, strlen(record->wire)) && md_document_read(&j, &document);
}

static MdRelStatus read_source_facts(const MdRelSourceFact *facts, size_t fact_count,
                                       const MdRecorded *records, size_t count, Fact *sources)
{
    bool checked[MD_MAX_TURNS] = {false};
    for (size_t i = 0; i < fact_count; ++i) {
        const MdRelSourceFact *input = &facts[i];
        size_t record = input->record;
        if (record >= count || (!checked[record] && !source_document(&records[record])) ||
            !read_source_atom(input->wire, input->bytes, &sources[i].atom)) return MD_REL_INVALID;
        checked[record] = true;
        sources[i].source_facts = UINT64_C(1) << i;
        sources[i].used[record] = true;
    }
    return MD_REL_OK;
}

typedef struct { const char *text; size_t bytes; } NamePart;

static bool name_part_equal(NamePart a,NamePart b)
{
    return a.bytes==b.bytes && !memcmp(a.text,b.text,a.bytes);
}

typedef enum { NAME_ALPHANUMERIC, NAME_HAN, NAME_KANA } NameScript;

static NameScript name_script(uint32_t code)
{
    if (code==0x3005u || (code>=0x3400u && code<=0x9fffu) ||
        (code>=0x20000u && code<=0x323afu)) return NAME_HAN;
    if ((code>=0x3041u && code<=0x3096u) || (code>=0x30a1u && code<=0x30fcu))
        return NAME_KANA;
    return NAME_ALPHANUMERIC;
}

/* Keep the complete components in each role. Kana and Han runs provide
   word boundaries for Japanese labels that do not use spaces. */
static size_t name_parts(const char *name,NamePart parts[MD_ID_LIMIT],bool split_scripts)
{
    size_t count=0;
    const unsigned char *cursor=(const unsigned char *)name;
    while (*cursor) {
        if (*cursor==' ') { ++cursor; continue; }
        const unsigned char *start=cursor;
        NameScript script=name_script(md_utf8_next(&cursor));
        while (*cursor && *cursor!=' ') {
            const unsigned char *next=cursor;
            uint32_t code=md_utf8_next(&next);
            if (split_scripts && name_script(code)!=script) break;
            cursor=next;
        }
        NamePart part={(const char *)start,(size_t)(cursor-start)};
        size_t at=0;
        while (at<count && !name_part_equal(part,parts[at])) ++at;
        if (at==count) parts[count++]=part;
    }
    return count;
}

/* Numeric chunks in a label can identify a revision, model, or entity.
   Preserve them on both sides when comparing the descriptive components. */
static bool name_part_has_number(NamePart part)
{
    for (size_t i=0;i<part.bytes;++i)
        if (part.text[i]>='0' && part.text[i]<='9') return true;
    return false;
}

static size_t name_number_parts(const char *name,NamePart parts[MD_ID_LIMIT])
{
    size_t count=0;
    const unsigned char *cursor=(const unsigned char *)name;
    while (*cursor) {
        if (*cursor<'0' || *cursor>'9') { ++cursor; continue; }
        const unsigned char *start=cursor++;
        while (*cursor>='0' && *cursor<='9') ++cursor;
        parts[count++]=(NamePart){(const char *)start,(size_t)(cursor-start)};
    }
    return count;
}

static bool name_numbers_equal(const char *left,const char *right)
{
    NamePart left_parts[MD_ID_LIMIT],right_parts[MD_ID_LIMIT];
    size_t left_count=name_number_parts(left,left_parts);
    size_t right_count=name_number_parts(right,right_parts);
    if (left_count!=right_count) return false;
    for (size_t i=0;i<left_count;++i)
        if (!name_part_equal(left_parts[i],right_parts[i])) return false;
    return true;
}

/* Match ordered characters across segmentation boundaries while keeping the
   comparison bounded by the identifier length. */
static size_t name_common_sequence(NamePart wanted,NamePart available,bool compact_spaces,
                                   size_t *length)
{
    const unsigned char *wanted_start=(const unsigned char *)wanted.text;
    const unsigned char *available_start=(const unsigned char *)available.text;
    const unsigned char *wanted_at=wanted_start,*available_at=available_start;
    const unsigned char *wanted_end=wanted_start+wanted.bytes;
    const unsigned char *available_end=available_start+available.bytes;
    uint32_t left[MD_ID_LIMIT],right[MD_ID_LIMIT];
    size_t left_count=0,right_count=0;
    while (wanted_at<wanted_end) {
        uint32_t code=md_utf8_next(&wanted_at);
        if (!compact_spaces || code!=' ') left[left_count++]=code;
    }
    while (available_at<available_end) {
        uint32_t code=md_utf8_next(&available_at);
        if (!compact_spaces || code!=' ') right[right_count++]=code;
    }
    if (!left_count || !right_count || name_script(left[0])!=name_script(right[0])) return 0;
    unsigned char previous_storage[MD_ID_LIMIT+1u]={0},current_storage[MD_ID_LIMIT+1u]={0};
    unsigned char *previous=previous_storage,*current=current_storage;
    size_t best=0;
    for (size_t i=0;i<left_count;++i) {
        current[0]=0;
        for (size_t j=0;j<right_count;++j) {
            unsigned char matched=current[j]>previous[j+1u] ? current[j] : previous[j+1u];
            if (left[i]==right[j] && (unsigned char)(previous[j]+1u)>matched)
                matched=(unsigned char)(previous[j]+1u);
            current[j+1u]=matched;
            if (matched>best) best=matched;
        }
        unsigned char *swap=previous;
        previous=current;
        current=swap;
    }
    *length=left_count;
    return best;
}

static size_t name_part_common_sequence(NamePart wanted,NamePart available,size_t *length)
{
    return name_common_sequence(wanted,available,false,length);
}

static size_t name_compact_common_sequence(const char *wanted,const char *available,size_t *length)
{
    NamePart left={wanted,strlen(wanted)},right={available,strlen(available)};
    return name_common_sequence(left,right,true,length);
}

static bool term_overlap(const Term *goal,const Term *fact,bool split_scripts,
                         uint64_t *hits,uint64_t *total)
{
    if (terms_equal(goal,fact)) { *hits=*total=1u; return true; }
    if (goal->kind!=fact->kind || goal->literal_name!=fact->literal_name ||
        goal->kind==TERM_INTEGER || goal->kind==TERM_VARIABLE) return false;
    if (split_scripts && !name_numbers_equal(goal->value.id,fact->value.id)) return false;
    NamePart wanted[MD_ID_LIMIT], available[MD_ID_LIMIT];
    size_t n=name_parts(goal->value.id,wanted,split_scripts);
    size_t m=name_parts(fact->value.id,available,split_scripts);
    uint64_t matched=0, used=0;
    for (size_t i=0;i<n;++i) {
        size_t k=0;
        while (k<m && ((used&(UINT64_C(1)<<k)) || !name_part_equal(wanted[i],available[k]))) ++k;
        if (k==m && split_scripts && !name_part_has_number(wanted[i])) {
            size_t best=0,best_index=m;
            for (size_t candidate=0;candidate<m;++candidate) {
                if ((used&(UINT64_C(1)<<candidate)) || name_part_has_number(available[candidate])) continue;
                size_t length=0;
                size_t overlap=name_part_common_sequence(wanted[i],available[candidate],&length);
                if (overlap>=2u && 5u*overlap>=3u*length && overlap>best) {
                    best=overlap;
                    best_index=candidate;
                }
            }
            if (best_index<m) k=best_index;
        }
        if (k<m) {
            ++matched;
            used|=UINT64_C(1)<<k;
        }
    }
    *hits=matched;
    *total=n;
    if (n && 5u*matched>=3u*n) return true;
    if (!split_scripts) return false;
    size_t length=0;
    size_t overlap=name_compact_common_sequence(goal->value.id,fact->value.id,&length);
    if (overlap<2u || !length || 5u*overlap<3u*length) return false;
    *hits=overlap;
    *total=length;
    return true;
}

static unsigned direct_match_strength(const Atom *goal,const Atom *fact,bool split_scripts)
{
    if (goal->count!=2u || !same_roles(goal,fact)) return 0;
    uint64_t numerator=1u, denominator=1u;
    for (size_t role=0;role<2u;++role) {
        uint64_t hits,total;
        if (!term_overlap(&goal->roles[role].term,&fact->roles[role].term,
                          split_scripts,&hits,&total)) return 0;
        numerator*=hits;
        denominator*=total;
    }
    const uint64_t square=numerator*MD_REL_MATCH_SCALE*MD_REL_MATCH_SCALE/denominator;
    unsigned low=0, high=MD_REL_MATCH_SCALE+1u;
    while (high-low>1u) {
        unsigned mid=low+(high-low)/2u;
        if ((uint64_t)mid*mid<=square) low=mid;
        else high=mid;
    }
    return low;
}

MdRelStatus md_rel_support_sources(const MdRelSourceQuery *queries, size_t query_count,
                                   const MdRelSourceFact *facts, size_t fact_count,
                                   const MdRecorded *records, size_t record_count,
                                   MdRelConditionGate gate, void *context,
                                   MdRelSourceResult *results, MdRelDirectMatches *direct)
{
    if (!queries || !query_count || !results || (!facts && fact_count) || (!records && record_count))
        return MD_REL_INVALID;
    if (query_count > MD_REL_SOURCE_QUERY_LIMIT || fact_count > MD_REL_SOURCE_FACT_LIMIT ||
        record_count > MD_MAX_TURNS) return MD_REL_LIMIT;
    Atom goals[MD_REL_SOURCE_QUERY_LIMIT] = {0};
    memset(results, 0, query_count * sizeof *results);
    if (direct) {
        memset(direct->refutation,0,sizeof direct->refutation);
        memset(direct->strength,0,sizeof direct->strength);
    }
    for (size_t i = 0; i < query_count; ++i) {
        if (!read_source_atom(queries[i].wire, queries[i].bytes, &goals[i])) return MD_REL_INVALID;
    }
    Fact *sources = fact_count ? calloc(fact_count, sizeof *sources) : NULL;
    if (fact_count && !sources) return MD_REL_ERROR;
    MdRelStatus status = read_source_facts(facts, fact_count, records, record_count, sources);
    Closure closure = {.gate=gate,.gate_context=context};
    if (status == MD_REL_OK)
        status = evaluate_closure(&closure, records, record_count, goals, query_count,
                                  sources, fact_count);
    if (status == MD_REL_OK) {
        for (size_t i = 0; i < query_count; ++i) {
            const Fact *support, *refutation;
            const Atom *goal = &goals[i];
            MdRelSourceResult *out = &results[i];
            out->truth = selected_facts(&closure, goal, &support, &refutation);
            if (support) {
                out->support_facts = support->source_facts;
                memcpy(out->support_used, support->used, sizeof out->support_used);
            }
            if (refutation) {
                out->refutation_facts = refutation->source_facts;
                memcpy(out->refutation_used, refutation->used, sizeof out->refutation_used);
            }
            for (size_t k = 0; k < fact_count; ++k) {
                const Fact *source = &sources[k];
                bool exact=same_atom(&source->atom,goal,false);
                bool same_sign=source->atom.positive==goal->positive;
                if (direct && same_sign!=direct->opposite) {
                    unsigned strength=exact ? MD_REL_MATCH_SCALE : 0u;
                    if (!exact && !direct->exact_terms)
                        strength=direct_match_strength(goal,&source->atom,direct->script_components);
                    direct->strength[i][k]=strength;
                    if (strength && !exact && !direct->refutation[i]) {
                        for (size_t other=0;other<fact_count;++other) {
                            const Fact *opposed=&sources[other];
                            if (opposed->atom.positive==source->atom.positive ||
                                !same_atom(&source->atom,&opposed->atom,false)) continue;
                            direct->refutation[i]=opposed->source_facts;
                            break;
                        }
                    }
                }
                if (!exact) continue;
                if (same_sign)
                    out->direct_support_facts |= source->source_facts;
                else
                    out->direct_refutation_facts |= source->source_facts;
            }
        }
    }
    free(closure.facts);
    free(closure.rules);
    free(sources);
    return status;
}

static MdRelStatus load_document(Closure *closure, const MdRelDocumentPremise *items, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        MdJson j;
        if (!read_source_json(&j, items[i].wire, items[i].bytes)) return MD_REL_INVALID;
        int premises = md_json_get(&j, 0, "前件");
        if (premises >= 0) {
            if (!kind_is(&j, premises, MD_JSON_ARRAY)) return MD_REL_INVALID;
            size_t width = child_count(&j, premises);
            if (width > MD_REL_DOCUMENT_PREMISES) return MD_REL_LIMIT;
            Rule *rule = &closure->rules[closure->rule_count++];
            if (width > MD_REL_PREMISES) {
                rule->extra_premises = calloc(width - MD_REL_PREMISES, sizeof *rule->extra_premises);
                if (!rule->extra_premises) return MD_REL_ERROR;
            }
            if (!read_rule(&j, 0, false, rule)) return MD_REL_INVALID;
            rule->source = i;
        } else {
            Fact fact = {0};
            bool changed;
            if (!read_atom(&j, 0, false, &fact.atom)) return MD_REL_INVALID;
            fact.used[i] = true;
            MdRelStatus status = add_fact(closure, &fact, &changed);
            if (status != MD_REL_OK) return status;
        }
    }
    return MD_REL_OK;
}

MdRelStatus md_rel_support_document(const char *goal, size_t bytes,
                                    const MdRelDocumentPremise *items, size_t count,
                                    MdRelDocumentProof *out)
{
    _Static_assert(MD_REL_DOCUMENT_LIMIT <= MD_MAX_TURNS, "document proof capacity");
    if (!out) return MD_REL_INVALID;
    *out = (MdRelDocumentProof){0};
    if (count > MD_REL_DOCUMENT_LIMIT) return MD_REL_LIMIT;
    Atom query = {0};
    if ((!items && count) || !read_source_atom(goal, bytes, &query)) return MD_REL_INVALID;
    if (!count) return MD_REL_OK;

    Closure closure = {.fact_limit=count};
    closure.facts = calloc(closure.fact_limit, sizeof *closure.facts);
    closure.rules = calloc(count, sizeof *closure.rules);
    MdRelStatus status = closure.facts && closure.rules ? load_document(&closure, items, count) : MD_REL_ERROR;
    if (status == MD_REL_OK) {
        mark_relevant_rules(&closure, &query, 1);
        /* A ground rule can add at most one atom. At most count atoms are
           possible, with at most one match per premise and one final pass.
           All document derivations stay in this evaluation to expose conflict. */
        unsigned n = (unsigned)count;
        status = saturate(&closure, MD_REL_DOCUMENT_PREMISES * n * n * (n + 1u));
    }
    if (status == MD_REL_OK) {
        const Fact *support, *refutation;
        out->truth = selected_facts(&closure, &query, &support, &refutation);
        if (support) memcpy(out->support_used, support->used, sizeof out->support_used);
        if (refutation) memcpy(out->refutation_used, refutation->used, sizeof out->refutation_used);
    }
    for (size_t i = 0; i < closure.rule_count; ++i) free(closure.rules[i].extra_premises);
    free(closure.facts);
    free(closure.rules);
    return status;
}

enum { FORMULA_DEPTH=24, FORMULA_NODES=256, FORMULA_SYMBOLS=1024, FORMULA_SCOPED_SYMBOLS=4096,
       FORMULA_PROOF_DEPTH=8, FORMULA_PROOF_WORK=12000, FORMULA_GROUND_WORK=16777216,
       FORMULA_PLAN_WORK=50000, FORMULA_EAGER_BINDERS=2,
       FORMULA_SCOPES=1u<<MD_REL_DOCUMENT_BINDERS };

typedef enum {
    FORMULA_ATOM, FORMULA_AND, FORMULA_OR, FORMULA_IF, FORMULA_ALL, FORMULA_EXISTS,
    FORMULA_PROVE_ALL, FORMULA_PROVE_EXISTS
} FormulaKind;

typedef struct {
    FormulaKind kind;
    Atom atom;
    size_t count, operands[MD_REL_DOCUMENT_PREMISES];
    size_t traced_quantifier;
    DocumentBinding traced_binding;
    unsigned binder, free_slots;
    bool flat, ground, quantified;
} Formula;

typedef struct QuantifiedDocument QuantifiedDocument;

typedef struct {
    Formula *formulas;
    size_t count, capacity;
    size_t *choices, choice_count, choice_capacity;
    QuantifiedDocument *document;
    TraceArena *trace;
    bool split[FORMULA_SCOPED_SYMBOLS];
    size_t implication_stack[FORMULA_PROOF_DEPTH];
    unsigned implication_depth;
    unsigned attempts, examined, planning, quantifier_depth;
    bool allow_nullary, has_quantifiers;
} FormulaProgram;

typedef struct { bool found, used[MD_MAX_TURNS]; size_t trace; } FormulaProof;
typedef struct { char names[MD_REL_DOCUMENT_BINDERS][MD_ID_LIMIT+1u]; unsigned count; } FormulaBinders;

static const char formula_slots[][3]={"q0","q1","q2","q3","q4","q5","q6","q7"};
_Static_assert(sizeof formula_slots / sizeof formula_slots[0] == MD_REL_DOCUMENT_BINDERS,
               "wire names for canonical document binders");

static bool scoped_quantifiers(const FormulaProgram *program)
{
    return program->quantifier_depth != 0u;
}

static size_t formula_symbol_limit(const FormulaProgram *program)
{
    return scoped_quantifiers(program) ? FORMULA_SCOPED_SYMBOLS : FORMULA_SYMBOLS;
}

static MdRelStatus intern_formula(FormulaProgram *program, const Formula *formula, size_t *out)
{
    for (size_t i = 0; i < program->count; ++i) {
        const Formula *prior = &program->formulas[i];
        if (prior->kind != formula->kind || prior->count != formula->count ||
            prior->binder != formula->binder) continue;
        bool equal = formula->kind == FORMULA_ATOM ? same_atom(&prior->atom, &formula->atom, true) :
            memcmp(prior->operands, formula->operands, formula->count * sizeof formula->operands[0]) == 0;
        if (equal) {
            *out = i;
            return MD_REL_OK;
        }
    }
    if (program->count == formula_symbol_limit(program)) return MD_REL_LIMIT;
    if (program->count == program->capacity) {
        size_t capacity = program->capacity ? program->capacity * 2u : 32u;
        Formula *formulas = realloc(program->formulas, capacity * sizeof *formulas);
        if (!formulas) return MD_REL_ERROR;
        program->formulas = formulas;
        program->capacity = capacity;
    }
    *out = program->count;
    program->formulas[program->count++] = *formula;
    return MD_REL_OK;
}

static void formula_add_operand(const FormulaProgram *program, Formula *formula, size_t operand)
{
    formula->operands[formula->count++] = operand;
    formula->flat = formula->flat && program->formulas[operand].flat;
    formula->ground = formula->ground && program->formulas[operand].ground;
    formula->quantified = formula->quantified || program->formulas[operand].quantified;
    formula->free_slots |= program->formulas[operand].free_slots;
}

/* Normalize negation on the way down. A refuted implication requires a
   witness for the antecedent and a witness against the consequent. */
static MdRelStatus read_formula_node(FormulaProgram *program, const MdJson *j, int i,
                                     bool negate, unsigned depth, unsigned *nodes,
                                     FormulaBinders *bound, size_t *out)
{
    if (depth > FORMULA_DEPTH || ++*nodes > FORMULA_NODES) return MD_REL_LIMIT;
    Formula formula = {.flat=true,.ground=true};
    int logic = md_json_get(j, i, "論理");
    if (logic < 0) {
        if (!read_atom_with_arity(j, i, bound->count != 0, program->allow_nullary, &formula.atom)) return MD_REL_INVALID;
        for (size_t k = 0; k < formula.atom.count; ++k) {
            Term *term = &formula.atom.roles[k].term;
            if (term->kind != TERM_VARIABLE) continue;
            unsigned slot = bound->count;
            while (slot && strcmp(bound->names[slot-1u], term->value.id) != 0) --slot;
            if (!slot) return MD_REL_INVALID;
            --slot;
            if (scoped_quantifiers(program)) memcpy(term->value.id, formula_slots[slot], sizeof formula_slots[slot]);
            formula.ground = false;
            formula.free_slots |= 1u << slot;
        }
        if (negate) formula.atom.positive = !formula.atom.positive;
        return intern_formula(program, &formula, out);
    }

    int args = md_json_get(j, i, "対象");
    bool universal = string_is(j, logic, "全称");
    bool quantifier = universal || string_is(j, logic, "存在");
    if (!object_size(j, i, quantifier ? 3u : 2u) || !kind_is(j, args, MD_JSON_ARRAY)) return MD_REL_INVALID;
    size_t arity = child_count(j, args);
    int child = j->nodes[args].child;
    if (string_is(j, logic, "否定"))
        return arity == 1 ? read_formula_node(program, j, child, !negate, depth + 1, nodes, bound, out) :
                            MD_REL_INVALID;

    if (quantifier) {
        if (!program->quantifier_depth || arity != 1) return MD_REL_INVALID;
        if (bound->count == program->quantifier_depth)
            return scoped_quantifiers(program) ? MD_REL_LIMIT : MD_REL_INVALID;
        unsigned slot = bound->count;
        char *binder = bound->names[slot];
        if (!read_id(j, md_json_get(j, i, "変数"), binder)) return MD_REL_INVALID;
        size_t operand;
        ++bound->count;
        MdRelStatus status = read_formula_node(program, j, child, negate, depth + 1, nodes, bound, &operand);
        --bound->count;
        if (status != MD_REL_OK) return status;
        formula.kind = universal != negate ? FORMULA_ALL : FORMULA_EXISTS;
        formula.binder = slot;
        formula.flat = formula.ground = false;
        formula.quantified = true;
        formula_add_operand(program, &formula, operand);
        formula.free_slots &= ~(1u << slot);
        program->has_quantifiers = true;
        return intern_formula(program, &formula, out);
    }

    bool implication = string_is(j, logic, "含意");
    if (implication) {
        if (arity != 2) return MD_REL_INVALID;
        formula.kind = negate ? FORMULA_AND : FORMULA_IF;
        formula.flat = negate;
    } else {
        bool conjunction = string_is(j, logic, "連言");
        if ((!conjunction && !string_is(j, logic, "選言")) || arity < 2) return MD_REL_INVALID;
        if (arity > MD_REL_DOCUMENT_PREMISES) return MD_REL_LIMIT;
        formula.kind = conjunction != negate ? FORMULA_AND : FORMULA_OR;
    }
    for (size_t k = 0; k < arity; ++k) {
        size_t operand;
        bool negate_child = negate && (!implication || k != 0);
        MdRelStatus status = read_formula_node(program, j, child, negate_child, depth + 1, nodes, bound, &operand);
        if (status != MD_REL_OK) return status;
        formula_add_operand(program, &formula, operand);
        child = j->nodes[child].next;
    }
    return intern_formula(program, &formula, out);
}

static MdRelStatus read_formula(FormulaProgram *program, const MdJson *j, int i,
                                bool negate, unsigned depth, unsigned *nodes, size_t *out)
{
    FormulaBinders bound = {0};
    return read_formula_node(program, j, i, negate, depth, nodes, &bound, out);
}

static MdRelStatus read_legacy_formula(FormulaProgram *program, const MdJson *j, int args, size_t *out)
{
    if (!object_size(j, 0, 2) || !kind_is(j, args, MD_JSON_ARRAY)) return MD_REL_INVALID;
    size_t width = child_count(j, args);
    if (width > MD_REL_DOCUMENT_PREMISES) return MD_REL_LIMIT;
    if (!width) return MD_REL_INVALID;
    Formula former = {.kind=FORMULA_AND,.flat=true,.ground=true}, rule = {.kind=FORMULA_IF,.ground=true};
    unsigned nodes = 0;
    for (int child = j->nodes[args].child; child >= 0; child = j->nodes[child].next) {
        size_t operand;
        MdRelStatus status = read_formula(program, j, child, false, 0, &nodes, &operand);
        if (status != MD_REL_OK) return status;
        formula_add_operand(program, &former, operand);
    }
    size_t left = former.operands[0], right;
    MdRelStatus status = width == 1 ? MD_REL_OK : intern_formula(program, &former, &left);
    if (status != MD_REL_OK) return status;
    status = read_formula(program, j, md_json_get(j, 0, "後件"), false, 0, &nodes, &right);
    if (status != MD_REL_OK) return status;
    formula_add_operand(program, &rule, left);
    formula_add_operand(program, &rule, right);
    return intern_formula(program, &rule, out);
}

static MdRelStatus validate_document_formula(const FormulaProgram *program, size_t index)
{
    const Formula *formula = &program->formulas[index];
    if (formula->kind == FORMULA_ATOM) return MD_REL_OK;
    if (formula->kind != FORMULA_AND && formula->kind != FORMULA_OR && formula->kind != FORMULA_IF &&
        formula->kind != FORMULA_ALL && formula->kind != FORMULA_EXISTS) return MD_REL_INVALID;
    for (size_t i = 0; i < formula->count; ++i) {
        MdRelStatus status = validate_document_formula(program, formula->operands[i]);
        if (status != MD_REL_OK) return status;
    }
    return MD_REL_OK;
}

/* A compound has distinct keys for material evidence and constructive
   support. Introduction of A∨B from A must not create a material case split. */
static size_t formula_key(const FormulaProgram *program, size_t index, bool material)
{
    return index * 2u + (!material && program->formulas[index].kind != FORMULA_ATOM ? 1u : 0u);
}

static Atom formula_atom(size_t key)
{
    Atom atom = {.relation="minidora.document-formula",.count=1,.positive=true,.roles={
        {.name="formula",.term={.kind=TERM_INTEGER}}
    }};
    atom.roles[0].term.value.integer = (int64_t)key;
    return atom;
}

static MdRelStatus add_formula_rule(Closure *closure, size_t head, const size_t *args, size_t count,
                                     MdRelTraceOperation trace_operation)
{
    Rule *rule = &closure->rules[closure->rule_count++];
    rule->count = count;
    rule->head = formula_atom(head);
    rule->source = MD_MAX_TURNS;
    rule->relevant = rule->ground = true;
    rule->trace_operation = trace_operation;
    if (count > MD_REL_PREMISES) {
        rule->extra_premises = calloc(count - MD_REL_PREMISES, sizeof *rule->extra_premises);
        if (!rule->extra_premises) return MD_REL_ERROR;
    }
    for (size_t i = 0; i < count; ++i) {
        Atom *atom = i < MD_REL_PREMISES ? &rule->premises[i] : &rule->extra_premises[i - MD_REL_PREMISES];
        *atom = formula_atom(args[i]);
    }
    return MD_REL_OK;
}

static MdRelStatus compile_formula_rules(Closure *closure, const FormulaProgram *program)
{
    size_t capacity = 0;
    for (size_t i = 0; i < program->count; ++i) {
        const Formula *formula = &program->formulas[i];
        if (!formula->ground) continue;
        if (formula->kind == FORMULA_AND) capacity += 2u + formula->count;
        else if (formula->kind != FORMULA_ATOM) capacity += 1u + (formula->kind == FORMULA_IF ? 1u : formula->count);
    }
    if (!capacity) return MD_REL_OK;
    closure->rules = calloc(capacity, sizeof *closure->rules);
    if (!closure->rules) return MD_REL_ERROR;

    for (size_t i = 0; i < program->count; ++i) {
        const Formula *formula = &program->formulas[i];
        if (!formula->ground || formula->kind == FORMULA_ATOM) continue;
        size_t material = formula_key(program, i, true), supported = formula_key(program, i, false);
        MdRelStatus status = add_formula_rule(closure, supported, &material, 1, MD_REL_TRACE_NONE);
        if (status != MD_REL_OK) return status;
        size_t args[MD_REL_DOCUMENT_PREMISES];
        for (size_t j = 0; j < formula->count; ++j)
            args[j] = formula_key(program, formula->operands[j], false);
        if (formula->kind == FORMULA_IF) {
            const size_t premises[] = {material, args[0]};
            status = add_formula_rule(closure, formula_key(program, formula->operands[1], true), premises, 2,
                                      MD_REL_TRACE_CONDITION);
        } else if (formula->kind == FORMULA_AND) {
            status = add_formula_rule(closure, supported, args, formula->count, MD_REL_TRACE_AND_INTRO);
            for (size_t j = 0; j < formula->count && status == MD_REL_OK; ++j)
                status = add_formula_rule(closure, formula_key(program, formula->operands[j], true), &material, 1,
                                          MD_REL_TRACE_AND_ELIM);
        } else {
            for (size_t j = 0; j < formula->count && status == MD_REL_OK; ++j)
                status = add_formula_rule(closure, supported, &args[j], 1, MD_REL_TRACE_OR_INTRO);
        }
        if (status != MD_REL_OK) return status;
    }
    return MD_REL_OK;
}

static const Fact *formula_fact(const Closure *closure, size_t key)
{
    size_t found = closure->ground_index[key];
    return found ? &closure->facts[found - 1u] : NULL;
}

static size_t trace_formula(TraceArena *arena, MdRelTraceOperation operation, size_t formula,
                            size_t source, size_t scope, const DocumentBinding *binding,
                            const size_t *parents, size_t count)
{
    if (!arena) return 0;
    TraceStep step = {.operation=operation,.formula=formula,.source=source,.scope=scope,.parent_count=count};
    if (binding) step.binding = *binding;
    if (count) memcpy(step.parents, parents, count * sizeof *parents);
    return trace_step(arena, &step);
}

static size_t trace_inference(const Closure *closure, MdRelTraceOperation operation, size_t formula,
                               const DocumentBinding *binding, const size_t *parents, size_t count)
{
    return trace_formula(closure->trace, operation, formula, MD_REL_DOCUMENT_LIMIT,
                         closure->trace_scope, binding, parents, count);
}

static MdRelStatus add_formula_fact(Closure *closure, size_t key, size_t source, size_t trace)
{
    Fact fact = {.atom=formula_atom(key),.trace=trace};
    if (source < MD_MAX_TURNS) fact.used[source] = true;
    bool changed;
    return add_fact(closure, &fact, &changed);
}

static MdRelStatus seed_document_formula(Closure *closure, const FormulaProgram *program,
                                          size_t index, size_t source, size_t trace)
{
    const Formula *formula = &program->formulas[index];
    if (formula->kind != FORMULA_AND)
        return add_formula_fact(closure, formula_key(program, index, true), source, trace);
    for (size_t i = 0; i < formula->count; ++i) {
        size_t child = formula->operands[i];
        size_t part = trace_inference(closure, MD_REL_TRACE_AND_ELIM, child, NULL, &trace, 1);
        MdRelStatus status = seed_document_formula(closure, program, child, source, part);
        if (status != MD_REL_OK) return status;
    }
    return MD_REL_OK;
}

static void merge_formula_proof(FormulaProof *proof, const bool used[MD_MAX_TURNS])
{
    for (size_t i = 0; i < MD_MAX_TURNS; ++i) proof->used[i] |= used[i];
}

static MdRelStatus saturate_formula(FormulaProgram *program, Closure *closure)
{
    closure->examined = program->examined;
    MdRelStatus status = saturate(closure, FORMULA_GROUND_WORK);
    program->examined = closure->examined;
    return status;
}

static MdRelStatus prove_formula(FormulaProgram *program, const Closure *closure, size_t goal,
                                 const DocumentBinding *binding, unsigned depth, FormulaProof *out);
static MdRelStatus prove_quantifier_plan(FormulaProgram *program, const Closure *closure,
                                         const Formula *plan, unsigned depth, FormulaProof *out);
static MdRelStatus prove_quantified_formula(FormulaProgram *program, const Closure *closure,
                                             size_t goal, const Formula *formula, const DocumentBinding *binding,
                                            unsigned depth, FormulaProof *out);
static MdRelStatus ground_document_formula(FormulaProgram *program, size_t index,
                                           const DocumentBinding *binding, size_t *out);
static MdRelStatus bind_document_formula(FormulaProgram *program, size_t index,
                                          const DocumentBinding *binding, size_t *out);
static MdRelStatus seed_assumption_formula(FormulaProgram *program, Closure *closure,
                                           size_t index, size_t trace);
static MdRelStatus extend_arbitrary_scope(FormulaProgram *program, Closure *closure, unsigned slot);

static MdRelStatus copy_formula_facts(const Closure *from, Closure *to)
{
    *to = *from;
    to->facts = malloc(to->fact_limit * sizeof *to->facts);
    to->ground_index = malloc(to->ground_slots * sizeof *to->ground_index);
    if (!to->facts || !to->ground_index) return MD_REL_ERROR;
    memcpy(to->facts, from->facts, to->fact_count * sizeof *to->facts);
    memcpy(to->ground_index, from->ground_index, to->ground_slots * sizeof *to->ground_index);
    return MD_REL_OK;
}

static MdRelStatus prove_under(FormulaProgram *program, const Closure *closure, size_t assumption,
                                size_t goal, const DocumentBinding *binding, unsigned depth,
                                MdRelTraceOperation opening, size_t *assumed, FormulaProof *out)
{
    if (binding && program->formulas[assumption].free_slots) {
        MdRelStatus status = bind_document_formula(program, assumption, binding, &assumption);
        if (status != MD_REL_OK) return status;
    }
    *assumed = 0;
    size_t key = formula_key(program, assumption, true);
    if (formula_fact(closure, key) && !program->formulas[assumption].quantified)
        return prove_formula(program, closure, goal, binding, depth, out);

    Closure branch;
    MdRelStatus status = copy_formula_facts(closure, &branch);
    if (status == MD_REL_OK) {
        *assumed = trace_inference(closure, opening, assumption, NULL, NULL, 0);
        branch.trace_scope = *assumed;
        bool recorded = false;
        for (size_t i = 0; i < branch.assumption_count; ++i)
            if (branch.assumption_formulas[i] == assumption) recorded = true;
        if (!recorded && branch.assumption_count == MD_REL_FORMULA_ASSUMPTIONS) status = MD_REL_LIMIT;
        else {
            if (!recorded) {
            branch.assumption_formulas[branch.assumption_count] = assumption;
            branch.assumption_traces[branch.assumption_count++] = *assumed;
            }
            status = seed_assumption_formula(program, &branch, assumption, *assumed);
        }
    }
    if (status == MD_REL_OK) status = saturate_formula(program, &branch);
    if (status == MD_REL_OK) status = prove_formula(program, &branch, goal, binding, depth, out);
    free(branch.facts);
    free(branch.ground_index);
    return status;
}

static MdRelStatus prove_by_cases(FormulaProgram *program, const Closure *closure, size_t goal,
                                  const DocumentBinding *binding, unsigned depth, FormulaProof *out)
{
    for (size_t i = 0; i < closure->fact_count; ++i) {
        const Fact *fact = &closure->facts[i];
        size_t key = (size_t)fact->atom.roles[0].term.value.integer;
        if (key % 2u) continue;
        size_t index = key / 2u;
        const Formula pivot = program->formulas[index];
        if (pivot.kind != FORMULA_OR || program->split[index]) continue;

        FormulaProof joined = {.found=true};
        merge_formula_proof(&joined, fact->used);
        size_t parents[1+2*MD_REL_DOCUMENT_PREMISES] = {fact->trace};
        size_t parent_count = 1;
        MdRelStatus status = MD_REL_OK;
        program->split[index] = true;
        for (size_t j = 0; j < pivot.count; ++j) {
            FormulaProof branch;
            size_t assumed;
            status = prove_under(program, closure, pivot.operands[j], goal, binding, depth + 1,
                                 MD_REL_TRACE_CASE_ASSUME, &assumed, &branch);
            if (status != MD_REL_OK || !branch.found) {
                joined.found = false;
                break;
            }
            merge_formula_proof(&joined, branch.used);
            if (assumed) parents[parent_count++] = assumed;
            parents[parent_count++] = branch.trace;
        }
        program->split[index] = false;
        if (status != MD_REL_OK) return status;
        if (joined.found) {
            joined.trace = trace_inference(closure, MD_REL_TRACE_OR_ELIM, goal, binding, parents, parent_count);
            *out = joined;
            return MD_REL_OK;
        }
    }
    return MD_REL_OK;
}

static MdRelStatus prove_material_implications(FormulaProgram *program, const Closure *closure, size_t goal,
                                                const DocumentBinding *binding, unsigned depth, FormulaProof *out)
{
    for (unsigned i = 0; i < program->implication_depth; ++i)
        if (program->implication_stack[i] == goal) return MD_REL_OK;
    if (program->implication_depth == sizeof program->implication_stack / sizeof program->implication_stack[0])
        return MD_REL_LIMIT;
    program->implication_stack[program->implication_depth++] = goal;

    MdRelStatus status = MD_REL_OK;
    for (size_t i = 0; i < closure->fact_count; ++i) {
        const Fact *fact = &closure->facts[i];
        if (fact->atom.count != 1u || strcmp(fact->atom.relation, "minidora.document-formula") != 0 ||
            fact->atom.roles[0].term.kind != TERM_INTEGER) continue;
        size_t key = (size_t)fact->atom.roles[0].term.value.integer;
        if (key & 1u) continue;
        size_t rule_index = key / 2u;
        if (rule_index >= program->count || program->formulas[rule_index].kind != FORMULA_IF) continue;
        Formula rule = program->formulas[rule_index];
        if (binding && rule.free_slots) {
            status = bind_document_formula(program, rule_index, binding, &rule_index);
            if (status != MD_REL_OK) break;
            rule = program->formulas[rule_index];
        }
        if (rule.free_slots || rule.operands[1] != goal || !program->formulas[rule.operands[0]].quantified) continue;

        FormulaProof condition;
        status = prove_formula(program, closure, rule.operands[0], NULL, depth + 1u, &condition);
        if (status != MD_REL_OK) break;
        if (!condition.found) continue;
        out->found = true;
        merge_formula_proof(out, fact->used);
        merge_formula_proof(out, condition.used);
        const size_t parents[] = {fact->trace,condition.trace};
        out->trace = trace_inference(closure, MD_REL_TRACE_CONDITION, goal, binding, parents, 2u);
        break;
    }
    --program->implication_depth;
    return status;
}

static MdRelStatus prove_formula(FormulaProgram *program, const Closure *closure, size_t goal,
                                 const DocumentBinding *binding, unsigned depth, FormulaProof *out)
{
    *out = (FormulaProof){0};
    if (depth > FORMULA_PROOF_DEPTH || program->attempts++ >= FORMULA_PROOF_WORK) return MD_REL_LIMIT;
    Formula formula = program->formulas[goal];
    if (binding && formula.free_slots) {
        MdRelStatus status = bind_document_formula(program, goal, binding, &goal);
        if (status != MD_REL_OK) return status;
        formula = program->formulas[goal];
    }
    const Fact *direct = formula_fact(closure, formula_key(program, goal, false));
    if (direct) {
        out->found = true;
        out->trace = direct->trace;
        merge_formula_proof(out, direct->used);
        return MD_REL_OK;
    }
    MdRelStatus implication_status = prove_material_implications(program, closure, goal, binding, depth, out);
    if (implication_status != MD_REL_OK || out->found) return implication_status;

    if (formula.kind == FORMULA_PROVE_ALL || formula.kind == FORMULA_PROVE_EXISTS) {
        MdRelStatus status = prove_quantifier_plan(program, closure, &formula, depth + 1, out);
        if (status != MD_REL_OK || out->found) return status;
    } else if (formula.kind == FORMULA_ALL || formula.kind == FORMULA_EXISTS) {
        const DocumentBinding empty = {0};
        MdRelStatus status = prove_quantified_formula(program, closure, goal, &formula,
                                                       binding ? binding : &empty, depth + 1, out);
        if (status != MD_REL_OK || out->found) return status;
    } else if (formula.kind == FORMULA_IF) {
        size_t antecedent = formula.operands[0];
        size_t assumed = 0;
        MdRelStatus status = prove_under(program, closure, antecedent, formula.operands[1], binding, depth + 1,
                                         MD_REL_TRACE_QUERY_ASSUME, &assumed, out);
        if (status == MD_REL_OK && out->found) {
            const size_t parents[] = {assumed,out->trace};
            out->trace = trace_inference(closure, MD_REL_TRACE_IF_INTRO, goal, binding,
                                          parents + !assumed, assumed ? 2u : 1u);
        }
        if (status != MD_REL_OK || out->found) return status;
    } else if (formula.kind == FORMULA_AND || formula.kind == FORMULA_OR) {
        FormulaProof joined = {.found=formula.kind == FORMULA_AND};
        size_t parents[MD_REL_DOCUMENT_PREMISES];
        for (size_t i = 0; i < formula.count; ++i) {
            FormulaProof child;
            MdRelStatus status = prove_formula(program, closure, formula.operands[i], binding, depth + 1, &child);
            if (status != MD_REL_OK) return status;
            if (formula.kind == FORMULA_OR) {
                if (child.found) {
                    child.trace = trace_inference(closure, MD_REL_TRACE_OR_INTRO, goal, binding, &child.trace, 1);
                    *out = child;
                    return MD_REL_OK;
                }
            } else if (!child.found) {
                joined.found = false;
                break;
            } else {
                merge_formula_proof(&joined, child.used);
                parents[i] = child.trace;
            }
        }
        if (joined.found) {
            joined.trace = trace_inference(closure, MD_REL_TRACE_AND_INTRO, goal, binding, parents, formula.count);
            *out = joined;
            return MD_REL_OK;
        }
    }
    return prove_by_cases(program, closure, goal, binding, depth, out);
}

enum { QUANTIFIED_TERMS=48, QUANTIFIED_FACTS=1024 };

typedef struct { size_t formula, source, trace; } FormulaRow;
typedef struct { FormulaRow *rows; size_t count, capacity; } FormulaRows;
struct QuantifiedDocument {
    FormulaRows scoped[FORMULA_SCOPES], universal;
    Term domain[QUANTIFIED_TERMS];
    size_t terms, witnesses;
    bool required_scopes[FORMULA_SCOPES], prepared_scopes[FORMULA_SCOPES];
};

static const Term arbitrary_terms[MD_REL_DOCUMENT_BINDERS] = {
    {.kind=TERM_DOCUMENT_ARBITRARY,.value={.id="arbitrary"}},
    {.kind=TERM_DOCUMENT_ARBITRARY,.value={.id="arbitrary2"}},
    {.kind=TERM_DOCUMENT_ARBITRARY,.value={.id="arbitrary3"}},
    {.kind=TERM_DOCUMENT_ARBITRARY,.value={.id="arbitrary4"}},
    {.kind=TERM_DOCUMENT_ARBITRARY,.value={.id="arbitrary5"}},
    {.kind=TERM_DOCUMENT_ARBITRARY,.value={.id="arbitrary6"}},
    {.kind=TERM_DOCUMENT_ARBITRARY,.value={.id="arbitrary7"}},
    {.kind=TERM_DOCUMENT_ARBITRARY,.value={.id="arbitrary8"}}
};

static unsigned scope_size(unsigned mask)
{
    unsigned size = 0;
    for (; mask; mask &= mask - 1u) ++size;
    return size;
}

static unsigned formula_variable_slot(const FormulaProgram *program, const Term *term)
{
    /* The reader validates scope and stores canonical q0 through q7. */
    return scoped_quantifiers(program) ? (unsigned)(term->value.id[1] - '0') : 0u;
}

static MdRelStatus remember_document_term(QuantifiedDocument *document, const Term *term)
{
    for (size_t i = 0; i < document->terms; ++i) {
        if (terms_equal(term, &document->domain[i])) return MD_REL_OK;
    }
    if (document->terms == QUANTIFIED_TERMS) return MD_REL_LIMIT;
    document->domain[document->terms++] = *term;
    return MD_REL_OK;
}

static MdRelStatus ground_document_formula(FormulaProgram *program, size_t index,
                                           const DocumentBinding *binding, size_t *out)
{
    Formula formula = program->formulas[index];
    if (formula.ground) {
        *out = index;
        return MD_REL_OK;
    }
    if (formula.quantified) return MD_REL_INVALID;
    formula.ground = true;
    formula.free_slots = 0;
    if (formula.kind == FORMULA_ATOM) {
        for (size_t i = 0; i < formula.atom.count; ++i) {
            Term *term = &formula.atom.roles[i].term;
            if (term->kind != TERM_VARIABLE) continue;
            unsigned slot = formula_variable_slot(program, term);
            if (!binding->values[slot]) return MD_REL_INVALID;
            *term = *binding->values[slot];
        }
    } else {
        for (size_t i = 0; i < formula.count; ++i) {
            size_t child = formula.operands[i];
            MdRelStatus status = ground_document_formula(program, child, binding, &formula.operands[i]);
            if (status != MD_REL_OK) return status;
        }
    }
    return intern_formula(program, &formula, out);
}

/* Apply available outer bindings without capturing variables owned by an
   inner quantifier. Materialization can then continue at that binder. */
static MdRelStatus bind_document_formula(FormulaProgram *program, size_t index,
                                          const DocumentBinding *binding, size_t *out)
{
    Formula formula = program->formulas[index];
    if (formula.ground) {
        *out = index;
        return MD_REL_OK;
    }
    if (formula.kind == FORMULA_ATOM) {
        formula.ground = true;
        formula.free_slots = 0;
        for (size_t i = 0; i < formula.atom.count; ++i) {
            Term *term = &formula.atom.roles[i].term;
            if (term->kind != TERM_VARIABLE) continue;
            unsigned slot = formula_variable_slot(program, term);
            if (binding->values[slot]) *term = *binding->values[slot];
            else {
                formula.ground = false;
                formula.free_slots |= 1u << slot;
            }
        }
        return intern_formula(program, &formula, out);
    }
    if (formula.kind == FORMULA_ALL || formula.kind == FORMULA_EXISTS) {
        DocumentBinding nested = *binding;
        nested.values[formula.binder] = NULL;
        size_t body;
        MdRelStatus status = bind_document_formula(program, formula.operands[0], &nested, &body);
        if (status != MD_REL_OK) return status;
        formula.operands[0] = body;
        formula.free_slots = program->formulas[body].free_slots & ~(1u << formula.binder);
        formula.flat = formula.ground = false;
        formula.quantified = true;
        return intern_formula(program, &formula, out);
    }
    size_t children = formula.count;
    formula.count = 0;
    formula.free_slots = 0;
    formula.ground = true;
    formula.quantified = false;
    for (size_t i = 0; i < children; ++i) {
        size_t child;
        MdRelStatus status = bind_document_formula(program, formula.operands[i], binding, &child);
        if (status != MD_REL_OK) return status;
        formula_add_operand(program, &formula, child);
    }
    return intern_formula(program, &formula, out);
}

static MdRelStatus append_formula_term(Term *terms, size_t *count, size_t capacity, const Term *term)
{
    for (size_t i = 0; i < *count; ++i)
        if (terms_equal(&terms[i], term)) return MD_REL_OK;
    if (*count == capacity) return MD_REL_LIMIT;
    terms[(*count)++] = *term;
    return MD_REL_OK;
}

static MdRelStatus seed_assumption_formula(FormulaProgram *program, Closure *closure,
                                           size_t index, size_t trace)
{
    if (program->planning++ == FORMULA_PLAN_WORK) return MD_REL_LIMIT;
    const Formula formula = program->formulas[index];
    MdRelStatus status = add_formula_fact(closure, formula_key(program, index, true), MD_MAX_TURNS, trace);
    if (status != MD_REL_OK) return status;
    if (formula.kind == FORMULA_AND) {
        for (size_t i = 0; i < formula.count; ++i) {
            size_t child = formula.operands[i];
            size_t part = trace_inference(closure, MD_REL_TRACE_AND_ELIM, child, NULL, &trace, 1u);
            status = seed_assumption_formula(program, closure, child, part);
            if (status != MD_REL_OK) return status;
        }
        return MD_REL_OK;
    }
    if (formula.kind == FORMULA_ALL) {
        status = extend_arbitrary_scope(program, closure, formula.binder);
        if (status != MD_REL_OK) return status;
        Term candidates[QUANTIFIED_TERMS + MD_REL_FORMULA_LOCAL_TERMS + MD_REL_DOCUMENT_BINDERS];
        size_t count = 0;
        for (size_t i = 0; i < program->document->terms && status == MD_REL_OK; ++i)
            status = append_formula_term(candidates, &count, sizeof candidates / sizeof candidates[0],
                                         &program->document->domain[i]);
        for (size_t i = 0; i < closure->local_term_count && status == MD_REL_OK; ++i)
            status = append_formula_term(candidates, &count, sizeof candidates / sizeof candidates[0],
                                         &closure->local_terms[i]);
        for (unsigned slot = 0; slot < program->quantifier_depth && status == MD_REL_OK; ++slot)
            if (closure->ground_scope & (1u << slot))
                status = append_formula_term(candidates, &count, sizeof candidates / sizeof candidates[0],
                                             &arbitrary_terms[slot]);
        for (size_t i = 0; i < count && status == MD_REL_OK; ++i) {
            DocumentBinding binding = {0};
            binding.values[formula.binder] = &candidates[i];
            size_t instance;
            status = bind_document_formula(program, formula.operands[0], &binding, &instance);
            if (status != MD_REL_OK) break;
            size_t parent = trace_inference(closure, MD_REL_TRACE_ALL_INSTANCE, instance, &binding, &trace, 1u);
            status = seed_assumption_formula(program, closure, instance, parent);
        }
        return status;
    }
    if (formula.kind == FORMULA_EXISTS) {
        Term witness = {.kind=TERM_DOCUMENT_WITNESS};
        int n = snprintf(witness.value.id, sizeof witness.value.id, "a%zu", index);
        if (n < 0 || (size_t)n >= sizeof witness.value.id) return MD_REL_ERROR;
        bool found = false;
        for (size_t i = 0; i < closure->local_term_count; ++i)
            if (terms_equal(&closure->local_terms[i], &witness)) found = true;
        if (!found) {
            if (closure->local_term_count == MD_REL_FORMULA_LOCAL_TERMS) return MD_REL_LIMIT;
            closure->local_terms[closure->local_term_count++] = witness;
        }
        DocumentBinding binding = {0};
        binding.values[formula.binder] = &witness;
        size_t instance;
        status = bind_document_formula(program, formula.operands[0], &binding, &instance);
        if (status != MD_REL_OK) return status;
        size_t parent = trace_inference(closure, MD_REL_TRACE_LOCAL_WITNESS, instance, &binding, &trace, 1u);
        return seed_assumption_formula(program, closure, instance, parent);
    }
    return MD_REL_OK;
}

static MdRelStatus remember_document_row(const FormulaProgram *program, FormulaRows *set,
                                          size_t index, size_t source, size_t trace,
                                          MdRelTraceOperation operation)
{
    for (size_t i = 0; i < set->count; ++i) {
        if (set->rows[i].formula == index) return MD_REL_OK;
    }
    size_t limit = scoped_quantifiers(program) ? QUANTIFIED_FACTS : MD_REL_FACTS;
    if (set->count == limit) return MD_REL_LIMIT;
    if (set->count == set->capacity) {
        size_t capacity = set->capacity ? set->capacity * 2u : 8u;
        FormulaRow *rows = realloc(set->rows, capacity * sizeof *rows);
        if (!rows) return MD_REL_ERROR;
        set->rows = rows;
        set->capacity = capacity;
    }
    if (operation != MD_REL_TRACE_NONE)
        trace = trace_formula(program->trace, operation, index, MD_REL_DOCUMENT_LIMIT, 0, NULL, &trace, 1);
    set->rows[set->count++] = (FormulaRow){index,source,trace};
    return MD_REL_OK;
}

static MdRelStatus collect_quantified_row(FormulaProgram *program, QuantifiedDocument *document,
                                          size_t index, size_t source, size_t trace, unsigned scope)
{
    const Formula formula = program->formulas[index];
    if (formula.kind == FORMULA_AND) {
        for (size_t i = 0; i < formula.count; ++i) {
            size_t child = formula.operands[i];
            size_t part = trace_formula(program->trace, MD_REL_TRACE_AND_ELIM, child,
                                        MD_REL_DOCUMENT_LIMIT, 0, NULL, &trace, 1);
            MdRelStatus status = collect_quantified_row(program, document, child, source, part, scope);
            if (status != MD_REL_OK) return status;
        }
        return MD_REL_OK;
    }
    if (formula.kind == FORMULA_ALL)
        return remember_document_row(program, &document->universal, index, source, trace, MD_REL_TRACE_NONE);
    if (formula.kind == FORMULA_EXISTS) {
        Term witness = {.kind=TERM_DOCUMENT_WITNESS};
        int n = snprintf(witness.value.id, sizeof witness.value.id, "w%zu", document->witnesses++);
        if (n < 0 || (size_t)n >= sizeof witness.value.id) return MD_REL_ERROR;
        MdRelStatus status = remember_document_term(document, &witness);
        if (status != MD_REL_OK) return status;
        DocumentBinding binding = {0};
        binding.values[formula.binder] = &witness;
        status = bind_document_formula(program, formula.operands[0], &binding, &index);
        if (status != MD_REL_OK) return status;
        size_t witness_trace = trace_formula(program->trace, MD_REL_TRACE_LOCAL_WITNESS, index,
                                              MD_REL_DOCUMENT_LIMIT, 0, NULL, &trace, 1);
        return collect_quantified_row(program, document, index, source, witness_trace, scope);
    }
    return remember_document_row(program, &document->scoped[scope], index, source, trace, MD_REL_TRACE_NONE);
}

static int compare_document_terms(const void *a, const void *b)
{
    const Term *left = a, *right = b;
    if (left->kind != right->kind) return left->kind < right->kind ? -1 : 1;
    if (left->kind == TERM_INTEGER)
        return (left->value.integer > right->value.integer) - (left->value.integer < right->value.integer);
    int order = strcmp(left->value.id, right->value.id);
    if (order) return order;
    return (int)left->literal_name - (int)right->literal_name;
}

static MdRelStatus prepare_quantified_document(FormulaProgram *program, const size_t *material,
                                               size_t count, QuantifiedDocument *document)
{
    for (size_t i = 0; i < program->count; ++i) {
        const Formula *formula = &program->formulas[i];
        if (formula->kind != FORMULA_ATOM) continue;
        for (size_t k = 0; k < formula->atom.count; ++k) {
            const Term *term = &formula->atom.roles[k].term;
            if (term->kind == TERM_VARIABLE) continue;
            MdRelStatus status = remember_document_term(document, term);
            if (status != MD_REL_OK) return status;
        }
    }
    for (size_t i = 0; i < count; ++i) {
        size_t trace = trace_formula(program->trace, MD_REL_TRACE_DOCUMENT, material[i], i, 0, NULL, NULL, 0);
        MdRelStatus status = collect_quantified_row(program, document, material[i], i, trace, 0u);
        if (status != MD_REL_OK) return status;
    }
    qsort(document->domain, document->terms, sizeof document->domain[0], compare_document_terms);
    return MD_REL_OK;
}

static MdRelStatus seed_quantified_rows(Closure *c, const FormulaProgram *program, const FormulaRows *set)
{
    for (size_t i = 0; i < set->count; ++i) {
        FormulaRow row = set->rows[i];
        MdRelStatus status = add_formula_fact(c, formula_key(program, row.formula, true), row.source, row.trace);
        if (status != MD_REL_OK) return status;
    }
    return MD_REL_OK;
}

static MdRelStatus remember_quantifier_plan(FormulaProgram *program, FormulaKind kind, unsigned slot,
                                             const size_t *choices, size_t count, size_t original,
                                             const DocumentBinding *binding, size_t *out)
{
    size_t next = program->choice_count + count;
    if (next > FORMULA_PLAN_WORK) return MD_REL_LIMIT;
    if (next > program->choice_capacity) {
        size_t capacity = program->choice_capacity ? program->choice_capacity * 2u : 64u;
        if (capacity < next) capacity = next;
        if (capacity > FORMULA_PLAN_WORK) capacity = FORMULA_PLAN_WORK;
        size_t *stored = realloc(program->choices, capacity * sizeof *stored);
        if (!stored) return MD_REL_ERROR;
        program->choices = stored;
        program->choice_capacity = capacity;
    }
    Formula plan = {.kind=kind,.count=2u,.operands={program->choice_count,count},.binder=slot};
    if (program->trace) {
        plan.traced_quantifier = original + 1u;
        plan.traced_binding = *binding;
    }
    if (count) memcpy(program->choices + program->choice_count, choices, count * sizeof *choices);
    program->choice_count = next;
    return intern_formula(program, &plan, out);
}

/* In an arbitrary individual's scope, a disjunction of negative statements
   can also follow from a conditional whose assumptions are discharged. */
static MdRelStatus plan_universal_negative(FormulaProgram *program, size_t body,
                                             size_t choices[QUANTIFIED_TERMS], size_t *count)
{
    Formula disjunction = program->formulas[body];
    if (disjunction.kind != FORMULA_OR || !disjunction.ground) return MD_REL_OK;
    for (size_t i = 0; i < disjunction.count; ++i) {
        const Formula *operand = &program->formulas[disjunction.operands[i]];
        if (operand->kind != FORMULA_ATOM || operand->atom.positive) return MD_REL_OK;
    }
    size_t positive[MD_REL_DOCUMENT_PREMISES];
    for (size_t i = 0; i < disjunction.count; ++i) {
        Formula atom = program->formulas[disjunction.operands[i]];
        atom.atom.positive = true;
        MdRelStatus status = intern_formula(program, &atom, &positive[i]);
        if (status != MD_REL_OK) return status;
    }
    for (size_t i = 0; i < disjunction.count; ++i) {
        Formula antecedent = {.kind=FORMULA_AND,.flat=true,.ground=true};
        for (size_t j = 0; j < disjunction.count; ++j)
            if (i != j) formula_add_operand(program, &antecedent, positive[j]);
        size_t left = antecedent.operands[0];
        MdRelStatus status = antecedent.count == 1u ? MD_REL_OK : intern_formula(program, &antecedent, &left);
        if (status != MD_REL_OK) return status;
        Formula implication = {.kind=FORMULA_IF,.count=2u,.operands={left,disjunction.operands[i]},.ground=true};
        status = intern_formula(program, &implication, &choices[*count]);
        if (status != MD_REL_OK) return status;
        ++*count;
    }
    return MD_REL_OK;
}

/* Prepare all bounded substitutions before the closure is shared by proof
   branches. Proof still selects witnesses inside the active branch. */
static MdRelStatus plan_quantified_formula(FormulaProgram *program, QuantifiedDocument *document,
                                            size_t index, DocumentBinding binding, unsigned scope, size_t *out)
{
    if (program->planning++ == FORMULA_PLAN_WORK) return MD_REL_LIMIT;
    Formula formula = program->formulas[index];
    if (formula.ground) {
        *out = index;
        return MD_REL_OK;
    }
    if (formula.kind == FORMULA_ATOM) return ground_document_formula(program, index, &binding, out);
    if (formula.kind == FORMULA_ALL || formula.kind == FORMULA_EXISTS) {
        unsigned slot = formula.binder;
        DocumentBinding outer = binding;
        if (binding.values[slot]) return MD_REL_INVALID;
        size_t choices[QUANTIFIED_TERMS], count = 0;
        if (formula.kind == FORMULA_ALL) {
            scope |= 1u << slot;
            if (document->terms + scope_size(scope) > QUANTIFIED_TERMS) return MD_REL_LIMIT;
            document->required_scopes[scope] = true;
            binding.values[slot] = &arbitrary_terms[slot];
            MdRelStatus status = plan_quantified_formula(program, document, formula.operands[0], binding,
                                                         scope, &choices[count]);
            if (status != MD_REL_OK) return status;
            ++count;
            status = plan_universal_negative(program, choices[0], choices, &count);
            if (status != MD_REL_OK) return status;
        } else {
            for (size_t i = 0; i < document->terms; ++i) {
                binding.values[slot] = &document->domain[i];
                MdRelStatus status = plan_quantified_formula(program, document, formula.operands[0], binding,
                                                             scope, &choices[count]);
                if (status != MD_REL_OK) return status;
                ++count;
            }
        }
        FormulaKind kind = formula.kind == FORMULA_ALL ? FORMULA_PROVE_ALL : FORMULA_PROVE_EXISTS;
        return remember_quantifier_plan(program, kind, slot, choices, count, index, &outer, out);
    }
    size_t children = formula.count;
    formula.ground = true;
    formula.count = 0;
    for (size_t i = 0; i < children; ++i) {
        size_t operand;
        MdRelStatus status = formula.kind == FORMULA_IF && i == 0u ?
            bind_document_formula(program, formula.operands[i], &binding, &operand) :
            plan_quantified_formula(program, document, formula.operands[i], binding, scope, &operand);
        if (status != MD_REL_OK) return status;
        formula_add_operand(program, &formula, operand);
    }
    return intern_formula(program, &formula, out);
}

static const Term *quantified_value(const QuantifiedDocument *document, size_t position, unsigned *required)
{
    if (position < document->terms) return &document->domain[position];
    unsigned slot = (unsigned)(position - document->terms);
    *required |= 1u << slot;
    return &arbitrary_terms[slot];
}

typedef struct {
    FormulaProgram *program;
    QuantifiedDocument *document;
    const bool *eligible;
    FormulaRow row;
    size_t body, candidates;
    unsigned slots[MD_REL_DOCUMENT_BINDERS], slot_count, used_slots;
} UniversalPlan;

static MdRelStatus plan_universal_assignments(UniversalPlan *plan, DocumentBinding *binding,
                                              unsigned depth, unsigned scope)
{
    FormulaProgram *program = plan->program;
    if (depth == plan->slot_count) {
        if (!plan->eligible[scope]) return MD_REL_OK;
        if (program->planning++ == FORMULA_PLAN_WORK) return MD_REL_LIMIT;
        size_t instantiated;
        MdRelStatus status = bind_document_formula(program, plan->body, binding, &instantiated);
        if (status != MD_REL_OK) return status;
        size_t trace = trace_formula(program->trace, MD_REL_TRACE_ALL_INSTANCE, instantiated,
                                     plan->row.source, scope, NULL, &plan->row.trace, 1);
        return collect_quantified_row(program, plan->document, instantiated, plan->row.source, trace, scope);
    }

    unsigned slot = plan->slots[depth];
    if (!(plan->used_slots & (1u << slot)))
        return plan_universal_assignments(plan, binding, depth + 1u, scope);

    for (size_t i = 0; i < plan->candidates; ++i) {
        unsigned selected_scope = scope;
        binding->values[slot] = quantified_value(plan->document, i, &selected_scope);
        MdRelStatus status = plan_universal_assignments(plan, binding, depth + 1u, selected_scope);
        binding->values[slot] = NULL;
        if (status != MD_REL_OK) return status;
    }
    return MD_REL_OK;
}

static void mark_quantifier_scopes(const FormulaProgram *program, QuantifiedDocument *document,
                                   size_t index, unsigned scope)
{
    const Formula *formula = &program->formulas[index];
    if (!formula->quantified) return;
    if (formula->kind == FORMULA_ALL) {
        scope |= 1u << formula->binder;
        if (document->terms + scope_size(scope) > QUANTIFIED_TERMS) return;
        document->required_scopes[scope] = true;
    }
    for (size_t i = 0; i < formula->count; ++i)
        mark_quantifier_scopes(program, document, formula->operands[i], scope);
}

static MdRelStatus prepare_scoped_universals(FormulaProgram *program, QuantifiedDocument *document)
{
    bool eligible[FORMULA_SCOPES] = {0};
    eligible[0] = !document->prepared_scopes[0];
    unsigned scopes = 1u << program->quantifier_depth;
    for (unsigned mask = 1u; mask < scopes; ++mask) {
        if (!document->required_scopes[mask]) continue;
        for (unsigned needed = mask; needed; needed = (needed - 1u) & mask)
            if (scope_size(needed) <= program->quantifier_depth && !document->prepared_scopes[needed])
                eligible[needed] = true;
    }
    bool pending = false;
    for (unsigned mask = 0; mask < scopes; ++mask) pending |= eligible[mask];
    if (!pending) return MD_REL_OK;
    size_t candidates = document->terms + program->quantifier_depth;
    for (size_t i = 0; i < document->universal.count; ++i) {
        FormulaRow row = document->universal.rows[i];
        UniversalPlan plan={.program=program,.document=document,.eligible=eligible,.row=row,
                            .candidates=candidates};
        size_t formula=row.formula;
        while (program->formulas[formula].kind==FORMULA_ALL) {
            if (plan.slot_count==MD_REL_DOCUMENT_BINDERS) return MD_REL_LIMIT;
            const Formula *quantifier=&program->formulas[formula];
            plan.slots[plan.slot_count++]=quantifier->binder;
            formula=quantifier->operands[0];
        }
        if (!plan.slot_count) return MD_REL_INVALID;
        plan.body=formula;
        plan.used_slots=program->formulas[formula].free_slots;
        DocumentBinding binding={0};
        MdRelStatus status=plan_universal_assignments(&plan,&binding,0u,0u);
        if (status!=MD_REL_OK) return status;
    }
    for (unsigned mask = 0; mask < scopes; ++mask)
        if (eligible[mask]) document->prepared_scopes[mask] = true;
    return MD_REL_OK;
}

static MdRelStatus extend_arbitrary_scope(FormulaProgram *program, Closure *branch, unsigned slot)
{
    unsigned parent_scope = branch->ground_scope;
    unsigned scope = parent_scope | (1u << slot);
    if (scope == parent_scope) return MD_REL_OK;
    if (scope >= (1u << program->quantifier_depth)) return MD_REL_INVALID;
    program->document->required_scopes[scope] = true;
    MdRelStatus status = prepare_scoped_universals(program, program->document);
    if (status != MD_REL_OK) return status;
    branch->ground_scope = scope;
    for (unsigned mask = 1u; mask <= scope && status == MD_REL_OK; ++mask) {
        if ((mask & scope) != mask || (mask & parent_scope) == mask) continue;
        status = seed_quantified_rows(branch, program, &program->document->scoped[mask]);
    }
    return status;
}

static MdRelStatus open_arbitrary_scope(FormulaProgram *program, const Closure *parent,
                                        unsigned slot, Closure *branch)
{
    MdRelStatus status = copy_formula_facts(parent, branch);
    if (status == MD_REL_OK) status = extend_arbitrary_scope(program, branch, slot);
    for (size_t i = 0; i < branch->assumption_count && status == MD_REL_OK; ++i)
        status = seed_assumption_formula(program, branch, branch->assumption_formulas[i],
                                         branch->assumption_traces[i]);
    return status == MD_REL_OK ? saturate_formula(program, branch) : status;
}

static MdRelStatus prove_quantifier_choices(FormulaProgram *program, const Closure *closure,
                                             const Formula *plan, unsigned depth, size_t *selected, FormulaProof *out)
{
    size_t begin = plan->operands[0], count = plan->operands[1];
    for (size_t i = 0; i < count; ++i) {
        MdRelStatus status = prove_formula(program, closure, program->choices[begin + i], NULL, depth, out);
        if (status == MD_REL_OK && out->found) *selected = i;
        if (status != MD_REL_OK || out->found) return status;
    }
    return MD_REL_OK;
}

static MdRelStatus prove_quantifier_plan(FormulaProgram *program, const Closure *closure,
                                         const Formula *plan, unsigned depth, FormulaProof *out)
{
    size_t selected = 0;
    if (plan->kind == FORMULA_PROVE_EXISTS) {
        MdRelStatus status = prove_quantifier_choices(program, closure, plan, depth, &selected, out);
        if (status == MD_REL_OK && out->found && plan->traced_quantifier)
            out->trace = trace_inference(closure, MD_REL_TRACE_EXISTS_INTRO, plan->traced_quantifier - 1u,
                                          &plan->traced_binding, &out->trace, 1);
        return status;
    }

    /* An arbitrary term can be used in this branch of the proof only. Add
       precisely the newly available universal instances to its closure. */
    Closure branch;
    MdRelStatus status = open_arbitrary_scope(program, closure, plan->binder, &branch);
    if (status == MD_REL_OK) status = prove_quantifier_choices(program, &branch, plan, depth, &selected, out);
    if (status == MD_REL_OK && out->found && plan->traced_quantifier) {
        if (selected)
            out->trace = trace_inference(&branch, MD_REL_TRACE_NEGATIVE_OR, program->choices[plan->operands[0]],
                                          NULL, &out->trace, 1);
        out->trace = trace_inference(closure, MD_REL_TRACE_ALL_INTRO, plan->traced_quantifier - 1u,
                                      &plan->traced_binding, &out->trace, 1);
    }
    free(branch.facts);
    free(branch.ground_index);
    return status;
}

static MdRelStatus prove_quantified_formula(FormulaProgram *program, const Closure *closure,
                                             size_t goal, const Formula *formula, const DocumentBinding *binding,
                                            unsigned depth, FormulaProof *out)
{
    const QuantifiedDocument *document = program->document;
    size_t body = formula->operands[0];
    unsigned slot = formula->binder;
    DocumentBinding local = *binding;
    if (formula->kind == FORMULA_EXISTS) {
        /* Domain contains source individuals and private source witnesses.
           The fresh terms of universal assumptions never enter it. */
        size_t count = document->terms;
        if (count && !(program->formulas[body].free_slots & (1u << slot))) count = 1u;
        for (size_t i = 0; i < count; ++i) {
            local.values[slot] = &document->domain[i];
            MdRelStatus status = prove_formula(program, closure, body, &local, depth, out);
            if (status == MD_REL_OK && out->found)
                out->trace = trace_inference(closure, MD_REL_TRACE_EXISTS_INTRO, goal, binding, &out->trace, 1);
            if (status != MD_REL_OK || out->found) return status;
        }
        return MD_REL_OK;
    }

    unsigned scope = closure->ground_scope | (1u << slot);
    if (document->terms + scope_size(scope) > QUANTIFIED_TERMS) return MD_REL_LIMIT;
    local.values[slot] = &arbitrary_terms[slot];
    Closure branch;
    MdRelStatus status = open_arbitrary_scope(program, closure, slot, &branch);
    if (status == MD_REL_OK) status = prove_formula(program, &branch, body, &local, depth, out);
    if (status == MD_REL_OK && !out->found && program->formulas[body].kind == FORMULA_OR &&
        !program->formulas[body].quantified) {
        size_t grounded, choices[QUANTIFIED_TERMS], count = 0;
        status = ground_document_formula(program, body, &local, &grounded);
        if (status == MD_REL_OK) status = plan_universal_negative(program, grounded, choices, &count);
        for (size_t i = 0; i < count && status == MD_REL_OK && !out->found; ++i)
            status = prove_formula(program, &branch, choices[i], &local, depth, out);
        if (status == MD_REL_OK && out->found)
            out->trace = trace_inference(&branch, MD_REL_TRACE_NEGATIVE_OR, grounded, NULL, &out->trace, 1);
    }
    if (status == MD_REL_OK && out->found)
        out->trace = trace_inference(closure, MD_REL_TRACE_ALL_INTRO, goal, binding, &out->trace, 1);
    free(branch.facts);
    free(branch.ground_index);
    return status;
}

static void release_formula_rules(Closure *closure)
{
    for (size_t i = 0; i < closure->rule_count; ++i) free(closure->rules[i].extra_premises);
    free(closure->rules);
    closure->rules = NULL;
    closure->rule_count = 0;
}

static MdRelStatus extend_document_closure(FormulaProgram *program, Closure *closure)
{
    size_t slots = program->count * 2u;
    if (slots <= closure->ground_slots) return MD_REL_OK;
    Fact *facts = realloc(closure->facts, slots * sizeof *facts);
    if (!facts) return MD_REL_ERROR;
    closure->facts = facts;

    size_t *index = realloc(closure->ground_index, slots * sizeof *index);
    if (!index) return MD_REL_ERROR;
    closure->ground_index = index;
    memset(index + closure->ground_slots, 0, (slots - closure->ground_slots) * sizeof *index);
    closure->fact_limit = closure->ground_slots = slots;

    release_formula_rules(closure);
    MdRelStatus status = compile_formula_rules(closure, program);
    return status == MD_REL_OK ? saturate_formula(program, closure) : status;
}

typedef struct { size_t source, antecedent, opposite; } DocumentRoute;
typedef struct { DocumentRoute routes[MD_REL_DOCUMENT_LIMIT]; size_t count; bool limited; } DocumentRoutes;

static void collect_document_routes(const FormulaProgram *program, size_t index, size_t source,
                                    size_t goal, DocumentRoutes *routes)
{
    const Formula *rule = &program->formulas[index];
    if (rule->kind == FORMULA_AND) {
        for (size_t i = 0; i < rule->count && !routes->limited; ++i)
            collect_document_routes(program, rule->operands[i], source, goal, routes);
        return;
    }
    if (rule->kind != FORMULA_IF || rule->operands[1] != goal) return;
    size_t antecedent = rule->operands[0];
    for (size_t i = 0; i < routes->count; ++i) {
        const DocumentRoute *previous = &routes->routes[i];
        if (previous->source == source && previous->antecedent == antecedent) return;
    }
    if (routes->count == MD_REL_DOCUMENT_LIMIT) routes->limited = true;
    else routes->routes[routes->count++] = (DocumentRoute){.source=source,.antecedent=antecedent};
}

/* Build the logical complement in the shared formula representation. */
static MdRelStatus opposite_document_condition(FormulaProgram *program, size_t index, size_t *out)
{
    const Formula condition = program->formulas[index];
    Formula opposite = {.flat=true,.ground=true};
    if (condition.kind == FORMULA_ATOM) {
        opposite = condition;
        opposite.atom.positive = !opposite.atom.positive;
        return intern_formula(program, &opposite, out);
    }
    if (condition.kind == FORMULA_AND || condition.kind == FORMULA_OR) {
        opposite.kind = condition.kind == FORMULA_AND ? FORMULA_OR : FORMULA_AND;
        for (size_t i = 0; i < condition.count; ++i) {
            size_t operand;
            MdRelStatus status = opposite_document_condition(program, condition.operands[i], &operand);
            if (status != MD_REL_OK) return status;
            formula_add_operand(program, &opposite, operand);
        }
    } else if (condition.kind == FORMULA_IF) {
        opposite.kind = FORMULA_AND;
        formula_add_operand(program, &opposite, condition.operands[0]);
        size_t consequent;
        MdRelStatus status = opposite_document_condition(program, condition.operands[1], &consequent);
        if (status != MD_REL_OK) return status;
        formula_add_operand(program, &opposite, consequent);
    } else if (condition.kind == FORMULA_ALL || condition.kind == FORMULA_EXISTS) {
        opposite.kind = condition.kind == FORMULA_ALL ? FORMULA_EXISTS : FORMULA_ALL;
        opposite.binder = condition.binder;
        opposite.flat = opposite.ground = false;
        opposite.quantified = true;
        size_t body;
        MdRelStatus status = opposite_document_condition(program, condition.operands[0], &body);
        if (status != MD_REL_OK) return status;
        formula_add_operand(program, &opposite, body);
        opposite.free_slots &= ~(1u << opposite.binder);
    } else return MD_REL_INVALID;
    return intern_formula(program, &opposite, out);
}

static void write_document_condition(MdWriter *writer, const FormulaProgram *program, size_t index)
{
    if (!writer->ok) return;
    const Formula *condition = &program->formulas[index];
    if (condition->kind == FORMULA_ATOM) {
        write_atom(writer, &condition->atom);
        return;
    }
    const char *logic;
    switch (condition->kind) {
    case FORMULA_AND: logic = "連言"; break;
    case FORMULA_OR: logic = "選言"; break;
    case FORMULA_IF: logic = "含意"; break;
    case FORMULA_ALL: logic = "全称"; break;
    case FORMULA_EXISTS: logic = "存在"; break;
    default: writer->ok = false; return;
    }
    md_write(writer, "{\"論理\":");
    md_quote_n(writer, logic, strlen(logic));
    if (condition->kind == FORMULA_ALL || condition->kind == FORMULA_EXISTS) {
        if (condition->binder >= sizeof formula_slots / sizeof *formula_slots) {
            writer->ok = false;
            return;
        }
        md_write(writer, ",\"変数\":");
        md_quote_n(writer, formula_slots[condition->binder], strlen(formula_slots[condition->binder]));
    }
    md_write(writer, ",\"対象\":[");
    for (size_t i = 0; i < condition->count && writer->ok; ++i) {
        if (i) md_write(writer, ",");
        write_document_condition(writer, program, condition->operands[i]);
    }
    md_write(writer, "]}");
}

static MdTruth formula_truth(const FormulaProof proof[2])
{
    return (MdTruth)((proof[0].found ? MD_TRUTH_TRUE : 0) | (proof[1].found ? MD_TRUTH_FALSE : 0));
}

static void review_document_routes(FormulaProgram *program, Closure *closure,
                                   const size_t *material, size_t count, size_t goal, MdRelDocumentReview *out)
{
    DocumentRoutes routes = {0};
    for (size_t i = 0; i < count && !routes.limited; ++i)
        collect_document_routes(program, material[i], i, goal, &routes);
    if (!routes.count) return;
    out->candidates_limited = routes.limited;

    size_t available = 0;
    for (; available < routes.count; ++available) {
        DocumentRoute *route = &routes.routes[available];
        if (opposite_document_condition(program, route->antecedent, &route->opposite) != MD_REL_OK) {
            out->candidates_limited = true;
            break;
        }
    }
    if (!available) return;

    /* The primary verdict is already fixed. Optional review gets its own work
       budget. Extend the same ground closure only for new opposite formulas. */
    program->attempts = program->examined = 0;
    MdRelStatus status = extend_document_closure(program, closure);
    size_t offset = 0;
    for (size_t i = 0; i < available && status == MD_REL_OK; ++i) {
        const DocumentRoute *route = &routes.routes[i];
        FormulaProof proof[2];
        status = prove_formula(program, closure, route->antecedent, NULL, 0, &proof[0]);
        if (status == MD_REL_OK) status = prove_formula(program, closure, route->opposite, NULL, 0, &proof[1]);
        if (status != MD_REL_OK) break;
        MdTruth truth = formula_truth(proof);
        if (truth == MD_TRUTH_TRUE) continue;
        if (out->candidate_count == MD_REL_DOCUMENT_CANDIDATES || offset == sizeof out->antecedents) {
            out->candidates_limited = true;
            break;
        }
        MdWriter writer = {out->antecedents + offset,0,sizeof out->antecedents - offset,true};
        write_document_condition(&writer, program, route->antecedent);
        if (!writer.ok) {
            out->candidates_limited = true;
            break;
        }
        MdRelDocumentCandidate *row = &out->candidates[out->candidate_count++];
        *row = (MdRelDocumentCandidate){.source=route->source,.offset=offset,.bytes=writer.len,.truth=truth};
        memcpy(row->support_used, proof[0].used, sizeof row->support_used);
        memcpy(row->refutation_used, proof[1].used, sizeof row->refutation_used);
        offset += writer.len + 1u;
    }
    if (status != MD_REL_OK) out->candidates_limited = true;
}

static void write_trace_label(MdWriter *writer, MdRelTraceLabel label, void *context,
                              const char *key, bool predicate)
{
    size_t bytes = 0;
    const char *name = label ? label(context, key, predicate, &bytes) : NULL;
    if (!name || !bytes) {
        name = key;
        bytes = strlen(key);
    }
    if (!writer->ok || bytes >= writer->cap - writer->len) {
        writer->ok = false;
        return;
    }
    memcpy(writer->buf + writer->len, name, bytes);
    writer->len += bytes;
    writer->buf[writer->len] = '\0';
}

static void write_trace_formula(MdWriter *writer, const FormulaProgram *program, size_t index,
                                DocumentBinding binding, MdRelTraceLabel label, void *context)
{
    if (!writer->ok) return;
    const Formula *formula = &program->formulas[index];
    if (formula->traced_quantifier) {
        write_trace_formula(writer, program, formula->traced_quantifier - 1u,
                            formula->traced_binding, label, context);
        return;
    }
    if (formula->kind == FORMULA_ATOM) {
        const Atom *atom = &formula->atom;
        if (!atom->positive) md_write(writer, "¬");
        write_trace_label(writer, label, context, atom->relation, true);
        md_write(writer, "(");
        for (size_t i = 0; i < atom->count; ++i) {
            const Term *term = &atom->roles[i].term;
            if (i) md_write(writer, ", ");
            if (term->kind == TERM_VARIABLE) {
                unsigned slot = formula_variable_slot(program, term);
                term = binding.values[slot];
                if (!term) {
                    md_write(writer, formula_slots[slot]);
                    continue;
                }
            }
            if (term->kind == TERM_DOCUMENT_WITNESS || term->kind == TERM_DOCUMENT_ARBITRARY) {
                md_write(writer, "⟨");
                md_write(writer, term->value.id);
                md_write(writer, "⟩");
            } else if (term->kind == TERM_INTEGER) {
                char number[32];
                (void)snprintf(number, sizeof number, "%" PRId64, term->value.integer);
                md_write(writer, number);
            } else {
                write_trace_label(writer, label, context, term->value.id, false);
            }
        }
        md_write(writer, ")");
        return;
    }
    if (formula->kind == FORMULA_ALL || formula->kind == FORMULA_EXISTS) {
        md_write(writer, formula->kind == FORMULA_ALL ? "∀" : "∃");
        md_write(writer, formula_slots[formula->binder]);
        md_write(writer, " ");
        binding.values[formula->binder] = NULL;
        write_trace_formula(writer, program, formula->operands[0], binding, label, context);
        return;
    }
    if (formula->kind != FORMULA_AND && formula->kind != FORMULA_OR && formula->kind != FORMULA_IF) {
        writer->ok = false;
        return;
    }
    const char *join = formula->kind == FORMULA_AND ? " ∧ " : formula->kind == FORMULA_OR ? " ∨ " : " → ";
    md_write(writer, "(");
    for (size_t i = 0; i < formula->count; ++i) {
        if (i) md_write(writer, join);
        write_trace_formula(writer, program, formula->operands[i], binding, label, context);
    }
    md_write(writer, ")");
}

void md_rel_document_trace_free(MdRelDocumentTrace *trace)
{
    if (!trace) return;
    for (size_t i = 0; i < trace->count; ++i) free(trace->nodes[i].formula);
    free(trace->nodes);
    *trace = (MdRelDocumentTrace){0};
}

static void collect_document_trace(const FormulaProgram *program, const FormulaProof proof[2],
                                   MdRelTraceLabel label, void *context, MdRelDocumentTrace *out)
{
    const size_t text_limit=MD_STRUCTURED_REPORT_LIMIT;
    const TraceArena *arena = program->trace;
    if ((proof[0].found && !proof[0].trace) || (proof[1].found && !proof[1].trace)) {
        out->limited = true;
        return;
    }
    if (!proof[0].found && !proof[1].found) return;
    size_t *ids = calloc(arena->count + 1u, sizeof *ids);
    if (!ids) {
        out->limited = true;
        return;
    }
    if (proof[0].found) ids[proof[0].trace] = 1;
    if (proof[1].found) ids[proof[1].trace] = 1;
    size_t count = 0;
    /* Every edge points to an earlier immutable step. A reverse scan marks
       just the derivation and scope closure of the two selected roots. */
    for (size_t id = arena->count; id; --id) {
        if (!ids[id]) continue;
        const TraceStep *step = &arena->steps[id - 1u];
        if (step->scope) ids[step->scope] = 1;
        for (size_t i = 0; i < step->parent_count; ++i) ids[step->parents[i]] = 1;
        ++count;
    }
    if (count <= MD_REL_TRACE_CAPTURE_LIMIT) out->nodes = calloc(count, sizeof *out->nodes);
    if (!out->nodes) out->limited = true;
    size_t text = 0;
    for (size_t id = 1; id <= arena->count && !out->limited; ++id) {
        if (!ids[id]) continue;
        const TraceStep *step = &arena->steps[id - 1u];
        char formula[MD_WIRE_CAP];
        MdWriter writer = {formula,0,sizeof formula,true};
        write_trace_formula(&writer, program, step->formula, step->binding, label, context);
        if (!writer.ok || writer.len + 1u > text_limit - text) {
            out->limited = true;
            break;
        }
        char *copy = malloc(writer.len + 1u);
        if (!copy) {
            out->limited = true;
            break;
        }
        memcpy(copy, formula, writer.len + 1u);
        text += writer.len + 1u;
        MdRelTraceNode *row = &out->nodes[out->count++];
        row->operation = step->operation;
        row->formula = copy;
        row->source = step->source;
        row->scope = ids[step->scope];
        row->parent_count = step->parent_count;
        for (size_t i = 0; i < row->parent_count; ++i) row->parents[i] = ids[step->parents[i]];
        ids[id] = out->count;
    }
    if (out->limited) {
        md_rel_document_trace_free(out);
        out->limited = true;
    } else {
        out->support = ids[proof[0].trace];
        out->refutation = ids[proof[1].trace];
    }
    free(ids);
}

static MdRelStatus support_document_formula(const char *goal, size_t bytes,
                                            const MdRelDocumentPremise *items, size_t count,
                                            unsigned quantifier_depth, bool allow_nullary,
                                            MdRelDocumentProof *out, MdRelDocumentReview *review,
                                            MdRelTraceLabel label, void *label_context, MdRelDocumentTrace *trace)
{
    _Static_assert(MD_REL_DOCUMENT_LIMIT <= MD_MAX_TURNS, "formula document proof capacity");
    if (!out) return MD_REL_INVALID;
    *out = (MdRelDocumentProof){0};
    if (count > MD_REL_DOCUMENT_LIMIT) return MD_REL_LIMIT;
    MdJson j;
    if (quantifier_depth > MD_REL_DOCUMENT_BINDERS || (!items && count) || !read_source_json(&j, goal, bytes))
        return MD_REL_INVALID;
    TraceArena arena = {0};
    FormulaProgram program = {
        .quantifier_depth=quantifier_depth,.allow_nullary=allow_nullary,.trace=trace ? &arena : NULL
    };

    size_t query[2], material[MD_REL_DOCUMENT_LIMIT];
    unsigned nodes = 0;
    MdRelStatus status = read_formula(&program, &j, 0, false, 0, &nodes, &query[0]);
    nodes = 0;
    if (status == MD_REL_OK) status = read_formula(&program, &j, 0, true, 0, &nodes, &query[1]);
    for (size_t i = 0; i < count && status == MD_REL_OK; ++i) {
        if (!read_source_json(&j, items[i].wire, items[i].bytes)) {
            status = MD_REL_INVALID;
            break;
        }
        nodes = 0;
        int legacy = md_json_get(&j, 0, "前件");
        status = legacy >= 0 ? read_legacy_formula(&program, &j, legacy, &material[i]) :
                               read_formula(&program, &j, 0, false, 0, &nodes, &material[i]);
        if (status == MD_REL_OK) status = validate_document_formula(&program, material[i]);
    }

    QuantifiedDocument *quantified = NULL;
    const DocumentBinding empty = {0};
    bool quantified_mode = program.has_quantifiers;
    bool lazy = quantified_mode && quantifier_depth > FORMULA_EAGER_BINDERS;
    if (status == MD_REL_OK && program.has_quantifiers) {
        quantified = calloc(1, sizeof *quantified);
        status = quantified ? prepare_quantified_document(&program, material, count, quantified) : MD_REL_ERROR;
        if (status == MD_REL_OK) {
            program.document = quantified;
            for (size_t i = 0; i < 2; ++i)
                mark_quantifier_scopes(&program, quantified, query[i], 0u);
            status = prepare_scoped_universals(&program, quantified);
        }
        if (!lazy) {
            for (size_t i = 0; i < 2 && status == MD_REL_OK; ++i)
                status = plan_quantified_formula(&program, quantified, query[i], empty, 0u, &query[i]);
        }
    }

    /* Lazy goal instances can add symbolic keys while the same material
       rules are borrowed by proof branches. Reserve their full key space. */
    size_t slots = (lazy ? formula_symbol_limit(&program) : program.count) * 2u;
    Closure closure = {
        .fact_limit=slots, .ground_slots=slots,
        .ground_material_limit=quantified_mode ? QUANTIFIED_FACTS : MD_REL_FACTS,.trace=program.trace
    };
    if (status == MD_REL_OK) {
        closure.facts = calloc(closure.fact_limit, sizeof *closure.facts);
        closure.ground_index = calloc(closure.ground_slots, sizeof *closure.ground_index);
        status = closure.facts && closure.ground_index ? compile_formula_rules(&closure, &program) : MD_REL_ERROR;
    }
    if (quantified) {
        if (status == MD_REL_OK) status = seed_quantified_rows(&closure, &program, &quantified->scoped[0]);
    } else {
        for (size_t i = 0; i < count && status == MD_REL_OK; ++i) {
            size_t root = trace_formula(program.trace, MD_REL_TRACE_DOCUMENT, material[i], i, 0, NULL, NULL, 0);
            status = seed_document_formula(&closure, &program, material[i], i, root);
        }
    }

    FormulaProof proof[2];
    if (status == MD_REL_OK) status = saturate_formula(&program, &closure);
    for (size_t i = 0; i < 2 && status == MD_REL_OK; ++i) {
        status = prove_formula(&program, &closure, query[i], lazy ? &empty : NULL, 0, &proof[i]);
    }
    if (status == MD_REL_OK) {
        out->truth = formula_truth(proof);
        memcpy(out->support_used, proof[0].used, sizeof out->support_used);
        memcpy(out->refutation_used, proof[1].used, sizeof out->refutation_used);
        if (trace) collect_document_trace(&program, proof, label, label_context, trace);
        closure.trace = NULL;
        program.trace = NULL;
        if (review && out->truth != MD_TRUTH_TRUE) review_document_routes(&program, &closure, material, count, query[0], review);
    }

    release_formula_rules(&closure);
    free(closure.facts);
    free(closure.ground_index);
    free(program.formulas);
    free(program.choices);
    free(arena.steps);
    if (quantified) {
        for (unsigned i = 0; i < FORMULA_SCOPES; ++i) free(quantified->scoped[i].rows);
        free(quantified->universal.rows);
    }
    free(quantified);
    return status;
}

MdRelStatus md_rel_support_document_formula(const char *goal, size_t bytes,
                                            const MdRelDocumentPremise *items, size_t count,
                                            MdRelDocumentProof *out)
{
    return support_document_formula(goal, bytes, items, count, 0u, false, out, NULL, NULL, NULL, NULL);
}

MdRelStatus md_rel_support_document_quantified(const char *goal, size_t bytes,
                                               const MdRelDocumentPremise *items, size_t count,
                                               bool allow_nullary, MdRelDocumentProof *out)
{
    return support_document_formula(goal, bytes, items, count, 1u, allow_nullary, out, NULL, NULL, NULL, NULL);
}

MdRelStatus md_rel_support_document_review(const char *goal, size_t bytes,
                                           const MdRelDocumentPremise *items, size_t count,
                                           unsigned quantifier_depth, bool allow_nullary, MdRelDocumentReview *out)
{
    if (!out) return MD_REL_INVALID;
    *out = (MdRelDocumentReview){0};
    return support_document_formula(goal, bytes, items, count, quantifier_depth, allow_nullary, &out->proof,
                                    out, NULL, NULL, NULL);
}

MdRelStatus md_rel_support_document_review_traced(const char *goal, size_t bytes,
                                                   const MdRelDocumentPremise *items, size_t count,
                                                   unsigned quantifier_depth, bool allow_nullary,
                                                   MdRelTraceLabel label, void *label_context,
                                                   MdRelDocumentReview *out, MdRelDocumentTrace *trace)
{
    if (!out || !trace) return MD_REL_INVALID;
    *out = (MdRelDocumentReview){0};
    *trace = (MdRelDocumentTrace){0};
    return support_document_formula(goal, bytes, items, count, quantifier_depth, allow_nullary, &out->proof,
                                    out, label, label_context, trace);
}

MdRelStatus md_rel_explanations_scoped(const MdJson *j,int atom,const MdRecorded *records,
                                      size_t count,MdRelConditionGate gate,void *context,
                                      MdRelExplanations *out)
{
    if (!out) return MD_REL_INVALID;
    *out=(MdRelExplanations){.candidates="[]"};
    MdRelResult support;
    MdRelStatus status=evaluate_scoped(j,atom,records,count,gate,context,&support,out);
    if (status!=MD_REL_OK) *out=(MdRelExplanations){.candidates="[]"};
    return status;
}
