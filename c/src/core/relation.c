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

typedef enum { TERM_SUBJECT, TERM_OBJECT, TERM_CONCEPT, TERM_INTEGER, TERM_VARIABLE } TermKind;

typedef struct {
    TermKind kind;
    bool literal_name;
    union { char id[MD_ID_LIMIT + 1]; int64_t integer; } value;
} Term;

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

typedef struct {
    Atom premises[MD_REL_PREMISES];
    size_t count;
    Atom head;
    unsigned priority;
    size_t source;
    bool relevant;
} Rule;

typedef struct {
    Atom atom;
    unsigned priority;
    bool used[MD_MAX_TURNS];
} Fact;

typedef struct {
    Fact *facts;
    size_t fact_count, rule_count;
    unsigned examined;
    Rule *rules;
    const Fact *possible;
    size_t possible_count;
    MdRelConditionGate gate;
    void *gate_context;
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

static bool read_atom(const MdJson *j, int i, bool permit_variable, Atom *out)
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
    if (out->count == 0) return false;
    qsort(out->roles, out->count, sizeof out->roles[0], compare_roles);
    return true;
}

static bool variable_occurs(const Atom *atom, const char *name)
{
    for (size_t i = 0; i < atom->count; ++i) {
        const Term *term = &atom->roles[i].term;
        if (term->kind == TERM_VARIABLE && strcmp(term->value.id, name) == 0) return true;
    }
    return false;
}

static bool read_rule(const MdJson *j, int i, Rule *out)
{
    if (!object_size(j, i, 2) ||
        !read_atom(j, md_json_get(j, i, "後件"), true, &out->head)) return false;
    int premises = md_json_get(j, i, "前件");
    if (!kind_is(j, premises, MD_JSON_ARRAY)) return false;
    out->count = 0;
    for (int p = j->nodes[premises].child; p != -1; p = j->nodes[p].next) {
        if (out->count == MD_REL_PREMISES ||
            !read_atom(j, p, true, &out->premises[out->count])) return false;
        ++out->count;
    }
    if (out->count == 0) return false;
    for (size_t i_role = 0; i_role < out->head.count; ++i_role) {
        const Term *term = &out->head.roles[i_role].term;
        if (term->kind != TERM_VARIABLE) continue;
        bool bound = false;
        for (size_t p = 0; p < out->count; ++p) {
            if (variable_occurs(&out->premises[p], term->value.id)) {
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
        ref.begin >= ref.end || !kind_is(j,conditions,MD_JSON_ARRAY)) return false;
    size_t count = 0;
    char previous[MD_ID_LIMIT + 1] = {0};
    for (int i = j->nodes[conditions].child; i >= 0; i = j->nodes[i].next) {
        char id[MD_ID_LIMIT + 1];
        if (++count > MD_REL_APPLICABILITY_LIMIT || !read_id(j,i,id) ||
            strcmp(previous,id) >= 0) return false;
        memcpy(previous,id,strlen(id) + 1);
    }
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
    size_t fields = 3;
    if (rank != -1) ++fields;
    if (corrects != -1) {
        char id[MD_ID_LIMIT + 1];
        if (!read_id(j, corrects, id)) return false;
        ++fields;
    }
    if (child_count(j, body) != fields || (proposition == -1) == (pattern == -1) ||
        !read_priority(j, rank, priority)) return false;
    *is_rule = pattern != -1;
    return *is_rule ? read_rule(j, pattern, rule) : read_atom(j, proposition, false, atom);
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

    /* A changed rule must be cancelled and registered as new. */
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

static MdRelStatus add_fact(Closure *c, const Fact *fact, bool *changed)
{
    for (size_t i = 0; i < c->fact_count; ++i) {
        Fact *prior = &c->facts[i];
        if (!same_atom(&prior->atom, &fact->atom, true)) continue;
        if (prior->priority < fact->priority) {
            prior->priority = fact->priority;
            memcpy(prior->used, fact->used, sizeof prior->used);
            *changed = true;
        }
        return MD_REL_OK;
    }
    if (c->fact_count == MD_REL_FACTS) return MD_REL_LIMIT;
    c->facts[c->fact_count++] = *fact;
    *changed = true;
    return MD_REL_OK;
}

static MdRelStatus derive(Closure *c, const Rule *rule, const Bindings *bindings,
                          const Fact *left, const Fact *right, bool *changed)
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
    if (left->priority < candidate.priority) candidate.priority = left->priority;
    if (right && right->priority < candidate.priority) candidate.priority = right->priority;
    for (size_t i = 0; i < MD_MAX_TURNS; ++i) {
        candidate.used[i] = left->used[i] || (right && right->used[i]);
    }
    candidate.used[rule->source] = true;
    return add_fact(c, &candidate, changed);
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

/* Candidate generation is monotone on each sign, without deriving one sign
   from absence of the other. The strongest proof may improve across passes. */
static MdRelStatus saturate(Closure *c)
{
    bool changed;
    do {
        changed = false;
        size_t available = c->fact_count;
        for (size_t r = 0; r < c->rule_count; ++r) {
            const Rule *rule = &c->rules[r];
            if (!rule->relevant) continue;
            for (size_t i = 0; i < available; ++i) {
                Bindings left_bindings = {0};
                const Fact *left = &c->facts[i];
                if (c->examined++ == MD_REL_WORK) return MD_REL_LIMIT;
                if (!bind_atom(&rule->premises[0], &left->atom, &left_bindings) ||
                    !usable_premise(c, left)) continue;
                if (rule->count == 1) {
                    MdRelStatus status = derive(c, rule, &left_bindings, left, NULL, &changed);
                    if (status != MD_REL_OK) return status;
                    continue;
                }
                for (size_t k = 0; k < available; ++k) {
                    Bindings combined = left_bindings;
                    const Fact *right = &c->facts[k];
                    if (c->examined++ == MD_REL_WORK) return MD_REL_LIMIT;
                    if (!bind_atom(&rule->premises[1], &right->atom, &combined) ||
                        !usable_premise(c, right)) continue;
                    MdRelStatus status = derive(c, rule, &combined, left, right, &changed);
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
        if (is_rule) {
            rule->priority = priority;
            rule->source = i;
            ++c->rule_count;
        } else if (c->facts) {
            MdRelDocument ref;
            if (md_rel_web_evidence(&j,body,&ref) &&
                j.nodes[ref.conditions].child >= 0) {
                bool applies = false;
                if (c->gate && !c->gate(c->gate_context,&j,ref.conditions,&applies,fact.used))
                    return MD_REL_ERROR;
                if (!applies) continue;
            }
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
static void mark_relevant_rules(Closure *c, const Atom *goal)
{
    for (size_t i = 0; i < c->rule_count; ++i) {
        c->rules[i].relevant = same_roles(&c->rules[i].head, goal);
    }
    bool changed;
    do {
        changed = false;
        for (size_t i = 0; i < c->rule_count; ++i) {
            Rule *needed = &c->rules[i];
            if (!needed->relevant) continue;
            for (size_t p = 0; p < needed->count; ++p) {
                const Atom *premise = &needed->premises[p];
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

static void collect_result(const Closure *c, const Atom *goal, MdRelResult *out)
{
    const Fact *matching = NULL, *opposing = NULL;
    for (size_t i = 0; i < c->fact_count; ++i) {
        const Fact *fact = &c->facts[i];
        if (!same_atom(&fact->atom, goal, false)) continue;
        if (fact->atom.positive == goal->positive) matching = fact;
        else opposing = fact;
    }
    if (matching && opposing) {
        if (matching->priority > opposing->priority) opposing = NULL;
        else if (opposing->priority > matching->priority) matching = NULL;
    }
    out->truth = (MdTruth)((matching ? MD_TRUTH_TRUE : 0) |
                           (opposing ? MD_TRUTH_FALSE : 0));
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
            out->used[rule->source]=true;
            continue;
        }
        /* A rule with incompatible premises cannot explain an observation. */
        if (next.count==2u && same_atom(&next.premises[0],&next.premises[1],false)) continue;
        bool duplicate=false;
        for (size_t k=0;k<out->count;++k)
            if (same_premises(&prior[k],&next)) duplicate=true;
        out->used[rule->source]=true;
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

static MdRelStatus evaluate_scoped(const MdJson *j,int atom,const MdRecorded *records,
                                    size_t count,MdRelConditionGate gate,void *context,
                                    MdRelResult *out,MdRelExplanations *explanations)
{
    Atom goal = {0};
    if (!j || !out || (!records && count) || !read_atom(j, atom, false, &goal)) {
        return MD_REL_INVALID;
    }
    if (count > MD_MAX_TURNS) return MD_REL_LIMIT;
    size_t active = 0;
    for (size_t i = 0; i < count; ++i) {
        if (records[i].active && records[i].kind == MD_SAVE_EVIDENCE) ++active;
    }
    if (active == 0) {
        *out = (MdRelResult){0};
        return MD_REL_OK;
    }

    Closure closure = {0};
    closure.gate = gate;
    closure.gate_context = context;
    closure.facts = calloc(MD_REL_FACTS, sizeof *closure.facts);
    closure.rules = calloc(active, sizeof *closure.rules);
    if (!closure.facts || !closure.rules) {
        free(closure.facts);
        free(closure.rules);
        return MD_REL_ERROR;
    }
    MdRelStatus status = load_evidence(&closure, records, count);
    if (status == MD_REL_OK) {
        mark_relevant_rules(&closure, &goal);
        status = saturate(&closure);
    }
    Fact *optimistic = NULL;
    if (status == MD_REL_OK && closure.rule_count && opposition_possible(&closure)) {
        /* Reuse saturation from the original facts. Opposing support in the
           unrestricted closure bounds what can compete with any premise.
           Hence a tied or defeated premise cannot establish a conclusion,
           even if opposition appeared after that premise during the first
           pass. Cyclic ambiguity may conservatively withhold a derivation. */
        optimistic = closure.facts;
        closure.possible = optimistic;
        closure.possible_count = closure.fact_count;
        closure.facts = calloc(MD_REL_FACTS, sizeof *closure.facts);
        closure.fact_count = 0;
        closure.rule_count = 0;
        status = closure.facts ? load_evidence(&closure, records, count) : MD_REL_ERROR;
        if (status == MD_REL_OK) {
            mark_relevant_rules(&closure, &goal);
            status = saturate(&closure);
        }
    }
    if (status==MD_REL_OK) {
        collect_result(&closure,&goal,out);
        if (explanations) {
            explanations->observation=out->truth;
            memcpy(explanations->used,out->used,sizeof explanations->used);
            if (out->truth==MD_TRUTH_TRUE)
                status=collect_explanations(&closure,&goal,records,explanations);
        }
    }
    free(optimistic);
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
