#include "../internal.h"
#include "condition.h"
#include "document.h"
#include "spanish.h"
#include "purpose.h"
#include <stdlib.h>
#include <stdio.h>
#include "web_query.h"
#include "../input/web_catalog.h"
#include "chat.h"
#include "language.h"
#include "lexicon.h"
#include "senses.h"
#include "composition.h"
#include "fiction.h"
#include "../input/input.h"
#include "../input/surface.h"
#include "grounding.h"
#include "knowledge.h"
#include "relation.h"
#include "relation_document.h"
#include "special_math.h"
#include "special_csv.h"
#include "special_json_diff.h"
#include "special_code.h"
#include "special_science.h"
#include "choice_memo.h"
#include "special_decision.h"
#include "goal.h"
#include "special_graphics.h"
#include "special_chart.h"
#include "special_wasm.h"
#include "meaning_quantity.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

#define MD_DRAFT_ROLE_VALUE_CAP 256u

static int field(const MdJson *j, int obj, const char *key);
static bool str_is(const MdJson *j, int i, const char *s);
static bool nonempty_string(const MdJson *j, int i);
typedef struct {
    const MdJson *json;
    int next_part, root_body;
    bool root_pending;
} ConversationReportIterator;
static void conversation_report_iterator_init(ConversationReportIterator *iterator,const MdJson *j);
static int conversation_report_iterator_next_body(ConversationReportIterator *iterator);
static int conversation_report_body(const MdJson *j);
static int conversation_event_block(const MdJson *j,int body);
typedef enum { OP_UNKNOWN, OP_ADD, OP_SUBTRACT, OP_MULTIPLY, OP_WHOLE } Operation;

static bool contextual_answer_text(MdKnowledge *knowledge,const char *statement,size_t statement_bytes,
                                   const char *question,size_t question_bytes,unsigned features,
                                   const MdLanguageContextualQuestion *parsed_question,
                                   const MdLanguageQuestionConditionMeaning *condition_meaning,
                                   char *out,size_t capacity,
                                   MdLanguageContextualAnswer *answer_detail) {
    if (!out || !capacity) return false;
    out[0]='\0';
    MdLanguageContextualAnswer answer={0};
    bool answered=parsed_question ?
        md_language_contextual_answer_with_question(parsed_question,statement,statement_bytes,
                                                    condition_meaning,out,capacity,&answer) :
        md_language_contextual_answer(statement,statement_bytes,question,question_bytes,
                                      features,out,capacity,&answer);
    if (!answered) return false;
    if (answer_detail) *answer_detail=answer;
    if (answer.kind!=MD_LANGUAGE_CONTEXTUAL_ANSWER_QUANTITY) return out[0]!='\0';
    if (!statement || answer.source_begin>=answer.source_end ||
        answer.source_end>statement_bytes) return false;
    const char *source=statement+answer.source_begin;
    size_t source_bytes=answer.source_end-answer.source_begin;
    MdLanguageMeaning meaning;
    if (!md_language_comparison_meaning_with_verb_roles(source,source_bytes,&meaning) ||
        !md_meaning_collect_quantities(knowledge,source,source_bytes,&meaning) ||
        !meaning.quantities_complete) return false;
    const MdLanguageMeaningQuantity *selected=NULL;
    for (size_t i=0;i<meaning.quantity_count;++i) {
        const MdLanguageMeaningQuantity *quantity=&meaning.quantities[i];
        if (!quantity->role || quantity->role==UINT_MAX ||
            (answer.role && quantity->role!=answer.role)) continue;
        if (selected) return false;
        selected=quantity;
    }
    if (!selected || !selected->amount[0]) return false;
    MdWriter writer={out,0,capacity,true};
    md_write(&writer,selected->amount);
    if (selected->has_unit) {
        const char *unit=selected->unit_text[0] ? selected->unit_text :
                         selected->unit_known ? selected->unit : NULL;
        if (unit && *unit) {
            md_write(&writer," ");
            md_write(&writer,unit);
        }
    }
    return writer.ok && writer.len>0;
}

typedef enum {
    CHAT_MEANING_DIFFERENT,
    CHAT_MEANING_VALUE_DIFFERENT,
    CHAT_MEANING_INCOMPARABLE,
    CHAT_MEANING_QUALIFIED,
    CHAT_MEANING_EQUAL
} ChatMeaningMatch;

static bool meaning_quantity_order(MdKnowledge *knowledge,
                                   const MdLanguageMeaningQuantity *left,
                                   const MdLanguageMeaningQuantity *right, int *order) {
    if (!left->has_unit && !right->has_unit)
        return md_math_compare_literals(left->amount,strlen(left->amount),
                                        right->amount,strlen(right->amount),order);
    if (left->has_unit!=right->has_unit) return false;
    if (!left->unit_known || !right->unit_known) {
        if (left->unit_known || right->unit_known || strcmp(left->unit_text,right->unit_text)) return false;
        return md_math_compare_literals(left->amount,strlen(left->amount),
                                        right->amount,strlen(right->amount),order);
    }
    return md_math_compare_quantities(knowledge,left->amount,strlen(left->amount),left->unit,
                                      right->amount,strlen(right->amount),right->unit,order);
}

static ChatMeaningMatch chat_meaning_match(MdKnowledge *knowledge,
                                           const MdLanguageMeaning *left,
                                           const MdLanguageMeaning *right,
                                           bool compare_quantities) {
    MdLanguageMeaningMatch base=md_language_match_meanings(left,right);
    if (base==MD_LANGUAGE_MEANING_DIFFERENT) return CHAT_MEANING_DIFFERENT;
    if (!compare_quantities) return base==MD_LANGUAGE_MEANING_EQUAL ? CHAT_MEANING_EQUAL : CHAT_MEANING_QUALIFIED;
    if (!left->quantities_complete || !right->quantities_complete) return CHAT_MEANING_INCOMPARABLE;
    if (left->quantity_count!=right->quantity_count) return CHAT_MEANING_INCOMPARABLE;
    bool used[MD_LANGUAGE_MEANING_QUANTITIES]={0};
    bool values_differ=false;
    for (size_t i=0;i<left->quantity_count;++i) {
        const MdLanguageMeaningQuantity *a=&left->quantities[i];
        size_t peer=right->quantity_count;
        for (size_t k=0;k<right->quantity_count;++k) {
            const MdLanguageMeaningQuantity *candidate=&right->quantities[k];
            if (!used[k] && a->role==candidate->role && a->nominal==candidate->nominal &&
                a->ordinal==candidate->ordinal) { peer=k; break; }
        }
        if (peer==right->quantity_count) return CHAT_MEANING_DIFFERENT;
        used[peer]=true;
        int order=0;
        if (!meaning_quantity_order(knowledge,a,&right->quantities[peer],&order))
            return CHAT_MEANING_INCOMPARABLE;
        values_differ|=order!=0;
    }
    if (values_differ) return CHAT_MEANING_VALUE_DIFFERENT;
    return base==MD_LANGUAGE_MEANING_EQUAL ? CHAT_MEANING_EQUAL : CHAT_MEANING_QUALIFIED;
}

typedef struct {
    int atom;
    MdRelResult result;
} RelationDecision;

static int field(const MdJson *j, int obj, const char *key) { return md_json_get(j, obj, key); }

static bool kind(const MdJson *j, int i, MdJsonKind k) {
    return i >= 0 && (size_t)i < j->count && j->nodes[i].kind == k;
}

static bool equals(const MdJson *j, int i, MdJsonKind k, const char *s) {
    return kind(j,i,k) && strlen(s) == j->nodes[i].text_len &&
           memcmp(j->nodes[i].text,s,j->nodes[i].text_len) == 0;
}

static bool str_is(const MdJson *j, int i, const char *s) { return equals(j,i,MD_JSON_STRING,s); }

static bool nonempty_string(const MdJson *j, int i) {
    return kind(j,i,MD_JSON_STRING) && j->nodes[i].text_len != 0 &&
           !memchr(j->nodes[i].text, '\0', j->nodes[i].text_len);
}

static size_t children(const MdJson *j, int i) {
    size_t n = 0;
    for (int p = j->nodes[i].child; p >= 0; p = j->nodes[p].next) ++n;
    return n;
}

static bool object_size(const MdJson *j, int i, size_t size) {
    return kind(j,i,MD_JSON_OBJECT) && children(j,i) == size;
}

static bool scope_matches(const MdJson *j, int node, const MdScope *scope) {
    return object_size(j,node,2) && str_is(j,field(j,node,"主体"),scope->actor) &&
           str_is(j,field(j,node,"会話"),scope->conversation);
}

static bool header(const MdJson *j, const char *type, const char *id, const MdScope *scope) {
    return kind(j,0,MD_JSON_OBJECT) && equals(j,field(j,0,"版"),MD_JSON_NUMBER,"1") &&
           str_is(j,field(j,0,"種別"),type) && str_is(j,field(j,0,"識別"),id) &&
           scope_matches(j,field(j,0,"範囲"),scope) && kind(j,field(j,0,"本体"),MD_JSON_OBJECT);
}

static bool nonnegative_index(const MdJson *j, int node, size_t max, size_t *out) {
    if (!kind(j,node,MD_JSON_NUMBER)) return false;
    const MdJsonNode *n = &j->nodes[node];
    size_t v = 0;
    for (size_t i = 0; i < n->text_len; ++i) {
        char c = n->text[i];
        if (c < '0' || c > '9') return false;
        size_t digit = (size_t)(c - '0');
        if (digit > max || v > (max - digit) / 10u) return false;
        v = v * 10u + digit;
    }
    *out = v;
    return true;
}

static const MdRecorded *record_by_id(const MdRecorded *records, size_t count, const char *id) {
    for (size_t i = 0; i < count; ++i)
        if (records[i].active && !strcmp(records[i].id,id)) return &records[i];
    return NULL;
}

static const MdRecorded *condition_by_id(const MdRecorded *records, size_t count, const char *id) {
    for (size_t i = 0; i < count; ++i) {
        if (strcmp(records[i].id,id)) continue;
        size_t at=i;
        while (records[at].replacement_turn>at+1u && records[at].replacement_turn<=count) {
            size_t next=records[at].replacement_turn-1u;
            if (records[next].kind!=MD_SAVE_CONDITION) return NULL;
            at=next;
        }
        return records[at].active && records[at].kind==MD_SAVE_CONDITION ? &records[at] : NULL;
    }
    return NULL;
}

static bool numeric_material(const MdJson *j, int body) {
    int64_t value;
    size_t size = field(j,body,"訂正対象") >= 0 ? 4u : 3u;
    return object_size(j,body,size) && md_integer_term(j,field(j,body,"値"),&value);
}

static bool same_material_target(const MdScope *scope, const MdRecorded *old,
                                 const MdJson *next, int body, bool numeric) {
    MdJson j;
    if (!md_json_parse(&j,old->wire,strlen(old->wire)) || !header(&j,"根拠",old->id,scope))
        return false;
    int earlier = field(&j,0,"本体");
    return numeric ? numeric_material(&j,earlier) : md_rel_same_target(&j,earlier,next,body);
}

typedef struct {
    const MdScope *scope;
    const MdRecorded *records;
    size_t count;
    const int64_t *operands;
    bool used[MD_MAX_TURNS];
    bool condition_evaluating[MD_MAX_TURNS];
    char condition_refs[MD_CONDITION_EXPRESSION_LIMIT][MD_ID_LIMIT+1];
    size_t condition_ref_count;
    MdKnowledge *knowledge;
} Evaluation;

static bool evaluate_condition(Evaluation *domain, const char *id, MdTruth *truth);

static bool remember_condition_reference(Evaluation *domain,const char *id,size_t bytes)
{
    if (!domain || !id || !bytes || bytes>MD_ID_LIMIT || !md_identifier(id,bytes)) return false;
    for (size_t i=0;i<domain->condition_ref_count;++i)
        if (strlen(domain->condition_refs[i])==bytes && !memcmp(domain->condition_refs[i],id,bytes)) return true;
    if (domain->condition_ref_count==MD_CONDITION_EXPRESSION_LIMIT) return false;
    memcpy(domain->condition_refs[domain->condition_ref_count],id,bytes);
    domain->condition_refs[domain->condition_ref_count][bytes]='\0';
    ++domain->condition_ref_count;
    return true;
}

static bool local_term(void *ctx, const char *type, const char *id, size_t n,
                       MdConditionValue *value) {
    Evaluation *domain = ctx;
    *value=(MdConditionValue){.presence=MD_TRUTH_UNKNOWN};
    if (!strcmp(type,"束縛変数")) {
        if (!domain->operands) return true;
        if (n == 4 && !memcmp(id,"left",4))
            return md_condition_value_from_integer(domain->operands[0],value);
        if (n == 5 && !memcmp(id,"right",5))
            return md_condition_value_from_integer(domain->operands[1],value);
        return true;
    }
    if (!strcmp(type,"条件参照")) {
        if (!remember_condition_reference(domain,id,n)) return false;
        char name[MD_ID_LIMIT+1];
        memcpy(name,id,n);
        name[n]='\0';
        MdTruth truth;
        if (!evaluate_condition(domain,name,&truth)) return false;
        value->presence=truth;
        return true;
    }
    if (strcmp(type,"根拠参照") || n > MD_ID_LIMIT) return false;
    char name[MD_ID_LIMIT+1];
    memcpy(name,id,n);
    name[n] = '\0';
    const MdRecorded *r = record_by_id(domain->records,domain->count,name);
    if (!r) {
        for (size_t i = 0; i < domain->count; ++i) {
            if (strcmp(domain->records[i].id,name)) continue;
            size_t at = i;
            while (domain->records[at].replacement_turn > at + 1 &&
                   domain->records[at].replacement_turn <= domain->count)
                at = domain->records[at].replacement_turn - 1;
            if (domain->records[at].active) r = &domain->records[at];
            break;
        }
    }
    if (!r || r->kind != MD_SAVE_EVIDENCE) return true;
    value->presence=MD_TRUTH_TRUE;
    domain->used[(size_t)(r-domain->records)] = true;
    if (!r->wire) return true;
    MdJson j;
    if (!md_json_parse(&j,r->wire,strlen(r->wire)) || !header(&j,"根拠",r->id,domain->scope))
        return false;
    int scalar = field(&j,field(&j,0,"本体"),"値");
    if (scalar < 0) return true;
    MdConditionValue resolved;
    if (!md_condition_value_from_json(&j,scalar,&resolved)) return true;
    resolved.presence=MD_TRUTH_TRUE;
    *value=resolved;
    return true;
}

static bool evaluate_condition(Evaluation *domain, const char *id, MdTruth *truth) {
    const MdRecorded *record = condition_by_id(domain->records,domain->count,id);
    if (!record) {
        *truth = MD_TRUTH_UNKNOWN;
        return true;
    }
    size_t index=(size_t)(record-domain->records);
    if (index>=domain->count || domain->condition_evaluating[index]) return false;
    MdJson j;
    if (!md_json_parse(&j,record->wire,strlen(record->wire)) || !header(&j,"条件",record->id,domain->scope))
        return false;
    domain->condition_evaluating[index]=true;
    bool valid=md_condition_eval(&j,field(&j,field(&j,0,"本体"),"式"),local_term,
                                 domain,domain->knowledge,truth);
    domain->condition_evaluating[index]=false;
    return valid;
}

static bool scoped_claim_conditions(void *opaque, const MdJson *claim, int condition_ids,
                                    bool *applies, bool used[MD_MAX_TURNS]) {
    const Evaluation *basis = opaque;
    Evaluation check = {.scope=basis->scope,.records=basis->records,.count=basis->count,
                        .knowledge=basis->knowledge};
    MdTruth truth = MD_TRUTH_TRUE;
    for (int i = claim->nodes[condition_ids].child; i >= 0; i = claim->nodes[i].next) {
        const char *id = claim->nodes[i].text;
        const MdRecorded *r = record_by_id(check.records,check.count,id);
        MdTruth next;
        if (!evaluate_condition(&check,id,&next)) return false;
        if (r && r->kind == MD_SAVE_CONDITION) check.used[(size_t)(r-check.records)] = true;
        truth = md_truth_and(truth,next);
    }
    *applies = truth == MD_TRUTH_TRUE;
    if (*applies) memcpy(used,check.used,sizeof check.used);
    return true;
}

/* Consumes the preceding adopted judgment as JSONL. Nothing in user-supplied
 * structured input can create one or masquerade as another session's result. */
static bool previous_integer(const MdScope *scope, const char *previous,
                             const char *ref, int64_t *out) {
    if (!previous) return false;
    MdJson j;
    if (!md_json_parse(&j,previous,strlen(previous)) || !header(&j,"判断",ref,scope)) return false;
    int body = field(&j,0,"本体");
    return str_is(&j,field(&j,body,"状態"),"回答確定") &&
           str_is(&j,field(&j,body,"採否"),"採用") &&
           md_integer_term(&j,field(&j,body,"成果"),out);
}

static bool checked_calculation(Operation op, int64_t a, int64_t b, int64_t *out) {
    if (op == OP_ADD) {
        if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b)) return false;
        *out = a + b;
    } else if (op == OP_SUBTRACT) {
        if ((b > 0 && a < INT64_MIN + b) || (b < 0 && a > INT64_MAX + b)) return false;
        *out = a - b;
    } else if (op == OP_MULTIPLY) {
        if ((a > 0 && b > 0 && a > INT64_MAX / b) ||
            (a > 0 && b < 0 && b < INT64_MIN / a) ||
            (a < 0 && b > 0 && a < INT64_MIN / b) ||
            (a < 0 && b < 0 && a < INT64_MAX / b)) return false;
        *out = a * b;
    } else return false;
    return true;
}

static bool fold_calculation(Operation op, const int64_t *args, size_t arity, int64_t *out) {
    if (arity < 2u || (arity > 2u && op != OP_ADD)) return false;
    if (op == OP_WHOLE) {
        if (args[1] < 0 || args[0] < args[1]) return false;
        *out = args[0];
        return true;
    }
    int64_t value = args[0];
    for (size_t i = 1; i < arity; ++i)
        if (!checked_calculation(op,value,args[i],&value)) return false;
    *out = value;
    return true;
}

static const char *condition_ref(const MdJson *j, int node, bool *negated) {
    *negated = kind(j,node,MD_JSON_OBJECT);
    int id = node;
    if (*negated) {
        if (!object_size(j,node,2) || !kind(j,field(j,node,"否定"),MD_JSON_TRUE)) return NULL;
        id = field(j,node,"識別");
    }
    if (!nonempty_string(j,id) || !md_identifier(j->nodes[id].text,j->nodes[id].text_len))
        return NULL;
    return j->nodes[id].text;
}

static void dependency(MdWriter *w, const char *role, const char *id) {
    md_write(w, "{\"役割\":");
    md_quote_n(w, role, strlen(role));
    md_write(w, ",\"対象ID\":");
    md_quote_n(w, id, strlen(id));
    md_write(w, "}");
}

enum { CONTEXT_CHOICES = 4, DOCUMENT_COLLECTION_LIMIT = 64 };

typedef struct SpecializedCapability SpecializedCapability;

typedef struct {
    const char *used[2];
    size_t used_count;
    char choices[CONTEXT_CHOICES][MD_ID_LIMIT+1];
    size_t choice_count;
    bool context_missing, context_ambiguous;
    const char *document_id;
    const MdWebRetryReference *web_retry;
    const MdWebNext *web_next;
    char quote[MD_WIRE_CAP];
    bool blocks;
    bool partial_selection;
    bool source_incomplete;
    bool language_partial, language_unresolved;
    const char *content_id, *locale, *language_data, *draft_basis;
    size_t observation_begin, observation_end;
    const char *quantity_unit, *counted_subject, *quantity_operation, *quantity_goal;
    size_t counted_subject_length;
    int quantity_ranges, counted_range, quantity_relation, quantity_goal_range;
    bool quantity_conflict;
    char quantity_premises[4096], quantity_label[257], quantity_owner[MD_ID_LIMIT+1];
    const MdGrounding *explanation;
    const MdMathResult *math, *goal;
    const char *goal_judgments[MD_GOAL_STEP_LIMIT];
    const char *capability_id, *capability_version;
    const SpecializedCapability *capability;
    const char *capability_state, *reference_time;
    char source_heading[MD_WIKI_TITLE_LIMIT+1u];
    bool source_article;
    const char *retrieval_kind;
    int retrieval_target;
    const char *definition_language;
    const char *effect_preflight, *research, *document_relation, *document_format, *math_evidence_key;
    size_t document_maximum;
    const char *source_ids[DOCUMENT_COLLECTION_LIMIT];
    const MdRecorded *relation_records;
    size_t relation_count;
    bool relation_used[MD_MAX_TURNS];
    char explanation_concept[MD_ID_LIMIT+1], speech_source[MD_ID_LIMIT+1];
    char selected_judgment_id[MD_ID_LIMIT+1];
    const char *question_type, *answer, *answer_origin;
    const char *other_document, *corrected_id;
    const char *condition_from, *condition_to;
    const MdRecorded *condition_history;
    size_t condition_history_count;
    const char *condition_owner;
    bool track_condition_dependencies;
    size_t comparison_slot;
    bool retrieval_pending;
    char question[MD_ID_LIMIT+1], recheck_target[MD_ID_LIMIT+1], explanation_target[MD_ID_LIMIT+1];
} DecisionDetails;

static void write_specialized_capability(MdWriter *w,
                                         const SpecializedCapability *capability,
                                         const char *state);

static const char *effective_condition(const DecisionDetails *details, const MdJson *j,
                                       int node, bool *negated) {
    const char *id = condition_ref(j,node,negated);
    if (id && details && details->condition_owner)
        for (size_t i = 0; i < details->condition_history_count; ++i) {
            const MdConditionRevision *revision = &details->condition_history[i].condition_revision;
            if (!strcmp(revision->leaf,details->condition_owner) && !strcmp(revision->from,id))
                id = revision->to;
        }
    return id && details && details->condition_to && !strcmp(id,details->condition_from) ?
           details->condition_to : id;
}

static void write_exact_value(MdWriter *w, const DecisionDetails *d,
                              const char *decimal, size_t length) {
    const char *unit = d ? d->quantity_unit : NULL;
    if (unit) {
        md_write(w,"{\"種別\":\"数量\",\"単位ID\":");
        md_quote_n(w,unit,strlen(unit));
        md_write(w,",\"値\":");
    }
    md_write(w,"{\"種別\":\"整数\",\"値\":");
    md_quote_n(w,decimal,length);
    md_write(w,unit ? "}}" : "}");
}

static void write_details(MdWriter *w, const DecisionDetails *d, const int64_t *value,
                          const char *decimal, int decimal_size,
                          const MdJson *request, const RelationDecision *relation) {
    if (!d) return;
    if (d->context_missing || d->context_ambiguous) {
        md_write(w,",\"参照候補\":[");
        for (size_t i = 0; i < d->choice_count; ++i) {
            if (i) md_write(w,",");
            md_quote_n(w,d->choices[i],strlen(d->choices[i]));
        }
        md_write(w,"]");
    }
    if (d->question_type) {
        md_write(w,",\"質問\":{\"識別\":");
        md_quote_n(w,d->question,strlen(d->question));
        if (!strcmp(d->question_type,"言語")) {
            md_write(w,",\"役割\":\"翻訳先\",\"対象種別\":");
        } else if (!strcmp(d->question_type,"文章")) {
            md_write(w,",\"役割\":\"伝達内容\",\"対象種別\":");
        } else if (!strcmp(d->question_type,"相談")) {
            md_write(w,",\"役割\":\"相談応答\",\"対象種別\":");
        } else if (d->comparison_slot) {
            md_write(w,d->comparison_slot == 1 ? ",\"役割\":\"比較元\",\"対象種別\":" :
                                               ",\"役割\":\"比較先\",\"対象種別\":");
        } else md_write(w,",\"役割\":\"参照\",\"対象種別\":");
        md_quote_n(w,d->question_type,strlen(d->question_type));
        md_write(w,",\"候補\":[");
        for (size_t i = 0; i < d->choice_count; ++i) {
            if (i) md_write(w,",");
            md_quote_n(w,d->choices[i],strlen(d->choices[i]));
        }
        md_write(w,"]");
        if (!strcmp(d->question_type,"意味")) {
            int body=field(request,0,"本体"), operation=field(request,body,"操作");
            int candidates=field(request,operation,"解釈候補");
            md_write(w,",\"候補表示\":[");
            for (size_t i=0;i<d->choice_count;++i) {
                int candidate=kind(request,candidates,MD_JSON_ARRAY) ? request->nodes[candidates].child : -1;
                while (candidate>=0 && !str_is(request,field(request,candidate,"識別"),d->choices[i]))
                    candidate=request->nodes[candidate].next;
                int candidate_operation=field(request,candidate,"操作");
                if (candidate<0 || field(request,candidate,"目的")<0 || field(request,candidate,"対象")<0 ||
                    field(request,candidate_operation,"演算")<0) { w->ok=false; break; }
                if (i) md_write(w,",");
                md_write(w,"{\"目的\":");
                md_write_json(w,request,field(request,candidate,"目的"));
                md_write(w,",\"対象\":");
                md_write_json(w,request,field(request,candidate,"対象"));
                md_write(w,",\"処理\":");
                md_write_json(w,request,field(request,candidate_operation,"演算"));
                md_write(w,"}");
            }
            md_write(w,"]");
        }
        md_write(w,"}");
    }
    if (d->answer) {
        md_write(w,",\"回答先\":");
        md_quote_n(w,d->answer,strlen(d->answer));
    }
    if (d->locale) {
        md_write(w,",\"表示制約\":{\"言語\":");
        md_quote_n(w,d->locale,strlen(d->locale));
        if (d->document_maximum) {
            char length[32];
            int written=snprintf(length,sizeof length,",\"最大文字数\":%zu",d->document_maximum);
            if (written<0 || (size_t)written>=sizeof length) w->ok=false;
            else md_write(w,length);
        }
        md_write(w,"}");
    }
    if (d->quantity_goal) {
        md_write(w,",\"数量目標\":{\"種別\":");
        md_quote_n(w,d->quantity_goal,strlen(d->quantity_goal));
        md_write(w,",\"原文位置\":");
        md_write_json(w,request,d->quantity_goal_range);
        md_write(w,"}");
    }
    if (d->quantity_operation) {
        md_write(w,",\"数量演算\":");
        md_quote_n(w,d->quantity_operation,strlen(d->quantity_operation));
        if (d->quantity_relation >= 0) {
            md_write(w,",\"数量関係\":");
            md_write_json(w,request,d->quantity_relation);
        }
    }
    if (d->quantity_unit) {
        if (d->quantity_premises[0]) {
            md_write(w,",\"数量前提\":");
            md_write(w,d->quantity_premises);
        } else if (d->quantity_ranges >= 0) {
            md_write(w,",\"数量根拠\":");
            md_write_json(w,request,d->quantity_ranges);
        }
        if (d->counted_subject) {
            md_write(w,",\"計数対象\":{\"表記\":");
            md_quote_n(w,d->counted_subject,d->counted_subject_length);
            if (d->counted_range >= 0) {
                md_write(w,",\"原文位置\":");
                md_write_json(w,request,d->counted_range);
            }
            md_write(w,"}");
        }
    }
    if (d->draft_basis) {
        md_write(w,",\"起草元参照\":");
        md_quote_n(w,d->draft_basis,strlen(d->draft_basis));
    }
    if (d->source_heading[0]) {
        md_write(w,",\"出典照会\":{\"検索語\":");
        md_quote_n(w,d->source_heading,strlen(d->source_heading));
        md_write(w,",\"言語\":");
        md_quote_n(w,d->definition_language,strlen(d->definition_language));
        md_write(w,d->source_article ? ",\"種別\":\"記事\"" : ",\"種別\":\"定義\"");
        md_write(w,"}");
    }
    if (d->retrieval_kind) {
        md_write(w,",\"取得計画\":{\"種別\":");
        md_quote_n(w,d->retrieval_kind,strlen(d->retrieval_kind));
        md_write(w,",\"目的\":\"対象日のニュース記事本文を取得\",\"対象日\":");
        md_write_json(w,request,d->retrieval_target);
        md_write(w,",\"基準地域\":\"日本時間\"}");
    }
    if (d->language_data) {
        md_write(w,",\"言語資材版\":");
        md_quote_n(w,d->language_data,strlen(d->language_data));
    }
    if (d->explanation) {
        md_write(w,",\"説明根拠\":{\"成果\":");
        md_write(w,d->explanation->value);
        md_write_grounding(w,d->explanation);
        md_write(w,"}");
    }
    if (d->capability)
        write_specialized_capability(w,d->capability,d->capability_state);
    else if (d->capability_id) {
        md_write(w,",\"専門能力\":{\"識別\":");
        md_quote_n(w,d->capability_id,strlen(d->capability_id));
        md_write(w,",\"版\":");
        md_write(w,d->capability_version);
        md_write(w,"}");
    }
    if (d->goal && d->goal->evidence[0]) {
        md_write(w,",\"目的進展\":");
        md_write(w,d->goal->evidence);
    }
    if (d->math && strcmp(d->math->evidence,"[]")) {
        const char *key=d->math_evidence_key ? d->math_evidence_key : "換算根拠";
        md_write(w,",");
        md_quote_n(w,key,strlen(key));
        md_write(w,":");
        md_write(w,d->math->evidence);
    }
    if (d->partial_selection) md_write(w,",\"選択範囲\":\"一部\"");
    if (d->source_incomplete) md_write(w,",\"元成果未完了\":true");
    if (d->quote[0]) {
        md_write(w,",\"成果ブロック\":[");
        md_write(w,d->quote);
        md_write(w,"]");
    } else if (d->blocks && value) {
        md_write(w,",\"成果ブロック\":[{\"種別\":\"値\",\"値\":");
        write_exact_value(w,d,decimal,(size_t)decimal_size);
        if (d->counted_subject) {
            md_write(w,",\"計数対象\":");
            md_quote_n(w,d->counted_subject,d->counted_subject_length);
        }
        md_write(w,"}]");
    } else if (d->blocks && relation && relation->result.truth != MD_TRUTH_UNKNOWN) {
        md_write(w,",\"成果ブロック\":[{\"種別\":\"命題\",\"命題\":");
        if (!md_rel_write_goal(w,request,relation->atom)) w->ok = false;
        const char *support = relation->result.truth == MD_TRUTH_TRUE ? "支持" :
                              relation->result.truth == MD_TRUTH_FALSE ? "反証" : "競合";
        md_write(w,",\"支持\":");
        md_quote_n(w,support,strlen(support));
        md_write(w,"}]");
    }
}

static bool make_judgment(const MdScope *scope, const char *id, const char *qid, const char *pid,
                          const char *oid, const DecisionDetails *details, const char *status, const char *reason,
                          size_t begin, size_t end, const int64_t *value, const MdChange *change,
                          const MdJson *request, int conditions, MdTruth truth,
                          const Evaluation *domain, const RelationDecision *relation,
                          const MdGrounding *grounded, char *buf) {
    char span[64], decimal[32], web_previous[MD_ID_LIMIT+1];
    const MdWebNext *web_next = details ? details->web_next : NULL;
    if (web_next && !md_make_id(web_previous,"judgment",web_next->previous)) return false;
    int decimal_size = 0;
    int span_n = snprintf(span,sizeof(span),"{\"開始\":%zu,\"終了\":%zu}",begin,end);
    if (span_n < 0 || (size_t)span_n >= sizeof(span)) return false;
    MdWriter w = {buf,0,MD_WIRE_CAP,true};
    md_record_start(&w,"判断",id,scope);
    md_write(&w,"\"依存\":[");
    dependency(&w,change->kind == MD_SAVE_CONDITION ? "条件" :
                  change->kind == MD_SAVE_EVIDENCE ? "根拠" : "要求",qid);
    md_write(&w,",");
    dependency(&w,"原文",oid);
    if (web_next) {
        md_write(&w,",");
        dependency(&w,"前回取得判断",web_previous);
    }
    if (details) {
        if (details->answer_origin) {
            md_write(&w,",");
            dependency(&w,details->condition_to ? "訂正原文" : "回答原文",details->answer_origin);
        }
        for (size_t i = 0; i < details->used_count; ++i) {
            md_write(&w,",");
            dependency(&w,"判断",details->used[i]);
        }
        for (size_t i=0; i<MD_GOAL_STEP_LIMIT && details->goal_judgments[i]; ++i) {
            bool already_used=false;
            for (size_t k=0;k<details->used_count;++k)
                if (!strcmp(details->goal_judgments[i],details->used[k])) already_used=true;
            if (!already_used) {
                md_write(&w,",");
                dependency(&w,"判断",details->goal_judgments[i]);
            }
        }
        if (details->document_id) {
            md_write(&w,",");
            dependency(&w,"根拠",details->document_id);
        }
        if (details->other_document && (!details->document_id ||
            strcmp(details->other_document,details->document_id))) {
            md_write(&w,",");
            dependency(&w,"根拠",details->other_document);
        }
        for (size_t i = 0; i < sizeof details->source_ids/sizeof *details->source_ids; ++i) {
            if (!details->source_ids[i]) break;
            md_write(&w,",");
            dependency(&w,"根拠",details->source_ids[i]);
        }
        for (size_t i=0;i<details->relation_count;++i) {
            if (!details->relation_used[i]) continue;
            const MdRecorded *r=&details->relation_records[i];
            bool already_used=false;
            for (size_t k=0;k<DOCUMENT_COLLECTION_LIMIT && details->source_ids[k];++k)
                if (!strcmp(r->id,details->source_ids[k])) already_used=true;
            if (already_used) continue;
            md_write(&w,",");
            dependency(&w,r->kind==MD_SAVE_CONDITION ? "条件" : "根拠",r->id);
        }
        if (details->corrected_id) {
            md_write(&w,",");
            dependency(&w,"訂正対象の判断",details->corrected_id);
        }
    }
    if (conditions >= 0 && (truth == MD_TRUTH_TRUE ||
        (details && (details->condition_to || details->track_condition_dependencies))))
        for (int ci = request->nodes[conditions].child; ci >= 0; ci = request->nodes[ci].next) {
            md_write(&w,",");
            bool negated;
            dependency(&w,"条件",effective_condition(details,request,ci,&negated));
        }
    if (domain)
        for (size_t ri=0;ri<domain->condition_ref_count;++ri) {
            bool duplicate=false;
            if (conditions>=0 && kind(request,conditions,MD_JSON_ARRAY))
                for (int ci=request->nodes[conditions].child;ci>=0;ci=request->nodes[ci].next) {
                    bool negated;
                    const char *prior=effective_condition(details,request,ci,&negated);
                    if (prior && !strcmp(prior,domain->condition_refs[ri])) { duplicate=true; break; }
                }
            if (duplicate) continue;
            md_write(&w,",");
            dependency(&w,"条件",domain->condition_refs[ri]);
        }
    if (domain)
        for (size_t i = 0; i < domain->count; ++i)
            if (domain->used[i] || (relation && relation->result.used[i])) {
                md_write(&w,",");
                dependency(&w,"根拠",domain->records[i].id);
            }
    if (change->replaces[0]) {
        md_write(&w,",");
        dependency(&w,"訂正元",change->replaces);
    }
    md_write(&w,"],\"本体\":{\"処理ID\":");
    md_quote_n(&w,pid,strlen(pid));
    md_write(&w,",\"状態\":");
    md_quote_n(&w,status,strlen(status));
    bool adopted = change->kind != MD_KEEP_STATE;
    bool pending_effect=change->effect!=MD_EFFECT_NONE && !change->effect_compound;
    md_write(&w,(pending_effect || change->fetch_web) ? ",\"採否\":\"条件付き\",\"理由\":" :
                  adopted && details && details->language_partial ? ",\"採否\":\"条件付き\",\"理由\":" :
                  adopted ? ",\"採否\":\"採用\",\"理由\":" :
                  truth == MD_TRUTH_FALSE ? ",\"採否\":\"不採用\",\"理由\":" :
                                            ",\"採否\":\"未確定\",\"理由\":");
    md_quote_n(&w,reason,strlen(reason));
    md_write(&w,",\"原文参照\":");
    md_quote_n(&w,oid,strlen(oid));
    md_write(&w,",\"原文位置\":");
    md_write(&w,span);
    md_write(&w,(change->fetch_web || (details && details->retrieval_pending)) ? ",\"次操作\":\"外部取得\"" :
                change->effect == MD_EFFECT_SEND ? ",\"次操作\":\"専門実行\"" :
                change->effect == MD_EFFECT_LOOKUP ? ",\"次操作\":\"根拠参照\"" :
                details && details->question_type ? ",\"次操作\":\"追問\"" :
                                                     ",\"次操作\":\"出力\"");
    if (details && details->reference_time) {
        md_write(&w,",\"日時基準\":");
        md_quote_n(&w,details->reference_time,strlen(details->reference_time));
    }
    int request_body=field(request,0,"本体");
    int request_operation=field(request,request_body,"操作");
    int request_constraints=field(request,request_body,"制約");
    int condition_expression=field(request,request_operation,"式");
    if (condition_expression<0) condition_expression=field(request,request_constraints,"条件式");
    if ((conditions >= 0 && children(request,conditions) != 0) || condition_expression>=0 ||
        (domain && domain->condition_ref_count)) {
        const char *truth_text = truth == MD_TRUTH_TRUE ? "真" : truth == MD_TRUTH_FALSE ? "偽" :
                                 truth == MD_TRUTH_CONFLICT ? "矛盾" : "未知";
        md_write(&w,",\"条件評価\":{\"結果\":");
        md_quote_n(&w,truth_text,strlen(truth_text));
        md_write(&w,",\"対象\":[");
        bool first = true;
        if (conditions>=0 && kind(request,conditions,MD_JSON_ARRAY))
            for (int ci = request->nodes[conditions].child; ci >= 0; ci = request->nodes[ci].next) {
                if (!first) md_write(&w,",");
                first = false;
                if (details && (details->condition_to || details->track_condition_dependencies)) {
                    bool negated;
                    const char *resolved = effective_condition(details,request,ci,&negated);
                    if (!resolved) return false;
                    if (negated) md_write(&w,"{\"識別\":");
                    md_quote_n(&w,resolved,strlen(resolved));
                    if (negated) md_write(&w,",\"否定\":true}");
                } else md_write_json(&w,request,ci);
            }
        if (domain)
            for (size_t ri=0;ri<domain->condition_ref_count;++ri) {
                bool duplicate=false;
                if (conditions>=0 && kind(request,conditions,MD_JSON_ARRAY))
                    for (int ci=request->nodes[conditions].child;ci>=0;ci=request->nodes[ci].next) {
                        bool negated;
                        const char *prior=effective_condition(details,request,ci,&negated);
                        if (prior && !strcmp(prior,domain->condition_refs[ri])) { duplicate=true; break; }
                    }
                if (duplicate) continue;
                if (!first) md_write(&w,",");
                first=false;
                md_quote_n(&w,domain->condition_refs[ri],strlen(domain->condition_refs[ri]));
            }
        md_write(&w,"]");
        if (condition_expression>=0) {
            md_write(&w,",\"式\":");
            md_write_json(&w,request,condition_expression);
        }
        md_write(&w,"}");
    }
    if (details && details->condition_to) {
        md_write(&w,",\"条件差替え\":{\"元条件ID\":");
        md_quote_n(&w,details->condition_from,strlen(details->condition_from));
        md_write(&w,",\"差替先ID\":");
        md_quote_n(&w,details->condition_to,strlen(details->condition_to));
        md_write(&w,"}");
    }
    if (details && details->research) {
        md_write(&w,",\"選択問題\":");
        md_write(&w,details->research);
    }
    if (details && details->document_relation) {
        md_write(&w,",\"資料横断\":");
        md_write(&w,details->document_relation);
        if (details->document_format) {
            md_write(&w,",\"資料表示形式\":");
            md_quote_n(&w,details->document_format,strlen(details->document_format));
        }
    }
    if (details && details->effect_preflight && change->effect == MD_EFFECT_NONE) {
        md_write(&w,",\"保存許可境界\":");
        md_quote_n(&w,details->effect_preflight,strlen(details->effect_preflight));
    }
    if (change->effect != MD_EFFECT_NONE) {
        const MdEffectAccess *access = change->effect_access;
        md_write(&w,",\"作用ID\":");
        md_quote_n(&w,access->id,strlen(access->id));
        md_write(&w,",\"権限境界\":");
        md_quote_n(&w,access->boundary,strlen(access->boundary));
        const char *method = md_artifact_method(change->effect_format);
        if (!method) return false;
        md_write(&w,",\"手段\":");
        md_quote_n(&w,method,strlen(method));
    }
    if (change->web) {
        md_write(&w,",\"外部取得\":{\"作用ID\":");
        md_quote_n(&w,change->web->id,strlen(change->web->id));
        md_write(&w,",\"許可ホスト\":");
        md_quote_n(&w,change->web->host,strlen(change->web->host));
        if (change->web->rich) md_write(&w,change->web->wait_evidence ? ",\"観測版\":3" : ",\"観測版\":2");
        if (change->web->invocation) {
            char first_turn[38];
            int size=snprintf(first_turn,sizeof first_turn,",\"処理開始ターン\":%zu",change->web->invocation);
            if (size<=0 || (size_t)size>=sizeof first_turn) return false;
            md_write(&w,first_turn);
        }
        if (change->web->start_limited) {
            int size=snprintf(decimal,sizeof decimal,",\"接続上限\":%zu",change->web->starts);
            if (size<=0 || (size_t)size>=sizeof decimal) return false;
            md_write(&w,decimal);
        }
        if (change->web->route_host_count) {
            int size=snprintf(decimal,sizeof decimal,",\"転送上限\":%zu",change->web->route_limit);
            if (size<=0 || (size_t)size>=sizeof decimal) return false;
            md_write(&w,decimal);
            md_write(&w,",\"転送許可\":[");
            for (size_t i=0;i<change->web->route_host_count;++i) {
                const char *host=change->web->route_hosts[i];
                if (i) md_write(&w,",");
                md_quote_n(&w,host,strlen(host));
            }
            md_write(&w,"]");
        }
        if (change->web->evaluated_at[0]) {
            md_write(&w,",\"鮮度基準\":");
            md_quote_n(&w,change->web->evaluated_at,20);
        }
        md_write(&w,"}");
    }
    if (!md_web_write_retry_reference(&w,change->web ? &change->web->retry :
                                       details ? details->web_retry : NULL,NULL))
        return false;
    if (web_next) {
        char plan[MD_ID_LIMIT+1], part[32];
        if (!md_make_id(plan,"judgment",web_next->plan)) return false;
        int size = snprintf(part,sizeof part,"%zu",web_next->part);
        if (size <= 0 || (size_t)size >= sizeof part) return false;
        md_write(&w,",\"取得続行\":{\"元判断ID\":");
        md_quote_n(&w,plan,strlen(plan));
        md_write(&w,",\"前回判断ID\":");
        md_quote_n(&w,web_previous,strlen(web_previous));
        md_write(&w,",\"部分番号\":");
        md_write(&w,part);
        md_write(&w,"}");
    }
    if (relation) {
        md_write(&w,",\"照会命題\":");
        if (!md_rel_write_goal(&w,request,relation->atom)) return false;
    }
    if (grounded) md_write_grounding(&w,grounded);
    if (details && details->math && adopted) {
        md_write(&w,",\"成果\":");
        md_write(&w,details->math->value);
    } else if (relation && adopted) {
        md_write(&w,relation->result.truth == MD_TRUTH_TRUE ?
                     ",\"成果\":{\"種別\":\"命題支持\",\"値\":\"真\"}" :
                     ",\"成果\":{\"種別\":\"命題支持\",\"値\":\"偽\"}");
    } else if (grounded && adopted) {
        md_write(&w,",\"成果\":");
        md_write(&w,grounded->value);
    } else if (value) {
        decimal_size = snprintf(decimal,sizeof(decimal),"%" PRId64,*value);
        if (decimal_size < 0 || (size_t)decimal_size >= sizeof(decimal)) return false;
        md_write(&w,",\"成果\":");
        write_exact_value(&w,details,decimal,(size_t)decimal_size);
    } else if (adopted) {
        md_write(&w,details && details->content_id ? ",\"成果\":{\"種別\":\"会話成果\",\"識別\":" :
                    details && details->quote[0] ? ",\"成果\":{\"種別\":\"資料引用\",\"識別\":" :
                    (!strcmp(reason,"DOCUMENT_REGISTERED") || !strcmp(reason,"DOCUMENT_UNREADABLE_REGISTERED")) ?
                        ",\"成果\":{\"種別\":\"資料登録\",\"識別\":" :
                    !strcmp(reason,"WEB_CLAIM_REGISTERED") ? ",\"成果\":{\"種別\":\"資料主張登録\",\"識別\":" :
                    (!strcmp(reason,"WEB_CACHED") || !strcmp(reason,"WEB_COMPOUND_ACQUIRED")) ?
                        ",\"成果\":{\"種別\":\"取得資料参照\",\"識別\":" :
                    change->kind == MD_SAVE_CONDITION ? ",\"成果\":{\"種別\":\"条件登録\",\"識別\":" :
                    change->kind == MD_SAVE_EVIDENCE ? ",\"成果\":{\"種別\":\"仮定登録\",\"識別\":" :
                                                       ",\"成果\":{\"種別\":\"記録取消\",\"識別\":");
        const char *result_id = details && details->content_id ? details->content_id :
                                details && (details->quote[0] || !strcmp(reason,"WEB_CACHED") ||
                                !strcmp(reason,"WEB_COMPOUND_ACQUIRED")) ?
                                (details->document_id ? details->document_id : oid) : change->id;
        md_quote_n(&w,result_id,strlen(result_id));
        md_write(&w,"}");
    } else {
        md_write(&w,",\"未確定部\":");
        md_quote_n(&w,reason,strlen(reason));
    }
    write_details(&w,details,value,decimal,decimal_size,request,relation);
    md_write(&w,"}}");
    return w.ok;
}

typedef struct {
    const char *source, *origin_id;
    size_t bytes, begin, end;
} DraftMessage;

typedef struct {
    const MdRecorded *owner;
    const char *text;
    char *arena;
    size_t bytes;
} ArchivedCsvView;

typedef struct {
    ArchivedCsvView rows[2u*MD_SURFACE_CLAUSES];
    size_t count;
} ArchivedCsvViews;

typedef struct CompoundDocumentScope {
    const struct CompoundDocumentScope *parent;
    const MdRecorded *const *records;
    size_t count;
} CompoundDocumentScope;

typedef struct {
    const MdScope *scope;
    const MdRecorded *records;
    size_t count;
    bool rechecking, natural_input;
    const MdEffectAccess *effect_access;
    MdKnowledge *knowledge;
    const MdRecorded *parts;
    size_t part_count;
    const CompoundDocumentScope *compound_documents;
    const char *jid, *qid, *pid, *oid;
    size_t begin, end, turn;
    const char *source;
    size_t source_len;
    MdInputGrammar grammar;
    const MdInputProfile *input_profile;
    const MdWebAccess *web_access;
    const MdCompoundWeb *compound_web;
    size_t compound_slot;
    const MdWebDisclosure *web_disclosure;
    const char *reference_time;
    const char *actor_view;
    MdBinaryOutput *binary_output;
    const MdSpeechPort *speech_port;
    MdCsvTextMode csv_text;
    ArchivedCsvViews *csv_views;
    struct MdChoiceMemo *choice_memo;
    const char *answer, *answer_origin, *resolves_question, *bound_id;
    bool bound_document, bound_meaning;
    size_t bound_slot;
    const char *replacement_from, *corrected_id, *bound_locale, *bound_condition;
    const char *condition_owner;
    const char *prior_judgment;
    const MdChangedJudgments *changed_judgments;
    const DraftMessage *draft_message;
    unsigned capability_depth;
} RequestContext;

static const char *web_gate_reason(const RequestContext *ctx,DecisionDetails *details) {
    if (!ctx || !ctx->web_access) return NULL;
    if (ctx->web_access->deferred && ctx->web_access->retry.turn) {
        if (details) details->web_retry=&ctx->web_access->retry;
        return "WEB_RETRY_DEFERRED";
    }
    switch (ctx->web_access->gate) {
    case MD_WEB_GATE_DENIED: return "WEB_NOT_ALLOWED";
    case MD_WEB_GATE_STORAGE_UNAVAILABLE: return "WEB_STORAGE_UNAVAILABLE";
    case MD_WEB_GATE_DISCLOSURE_WITHHELD: return "WEB_DISCLOSURE_WITHHELD";
    case MD_WEB_GATE_RESOURCE_LIMIT: return "WEB_RESOURCE_LIMIT";
    case MD_WEB_GATE_RETRY_DEFERRED: return "WEB_RETRY_DEFERRED";
    case MD_WEB_GATE_NO_SELECTION: return "WEB_SELECTION_UNAVAILABLE";
    default: return NULL;
    }
}

static MdStatus evaluate_operation(const RequestContext *context, const MdJson *parsed,
                                   int purpose, int target, int conditions, int constraint, int op,
                                   int deps, char decision[MD_WIRE_CAP], MdChange *change);
static MdStatus evaluate_compound(const RequestContext *context, const MdJson *j, int items,bool save,
                                  int conditions, const Evaluation *domain, const DecisionDetails *details,
                                  char decision[MD_WIRE_CAP], MdChange *change);

static bool adopted_integer(const MdJson *j, int root, int64_t *out) {
    int body = field(j,root,"本体");
    return str_is(j,field(j,root,"種別"),"判断") &&
           str_is(j,field(j,body,"状態"),"回答確定") &&
           str_is(j,field(j,body,"採否"),"採用") &&
           md_integer_term(j,field(j,body,"成果"),out);
}

static bool adopted_quantity(const MdJson *j, int root) {
    int body = field(j,root,"本体");
    return str_is(j,field(j,root,"種別"),"判断") &&
           str_is(j,field(j,body,"状態"),"回答確定") &&
           str_is(j,field(j,body,"採否"),"採用") &&
           str_is(j,field(j,field(j,body,"成果"),"種別"),"数量");
}

static size_t parent_length(const char *id) {
    const char *dot = strchr(id,'.');
    return dot ? (size_t)(dot-id) : strlen(id);
}

static const char *identifier_node(const MdJson *j, int node);

int md_judgment_parts(const MdJson *j, int root) {
    int result = field(j,field(j,root,"本体"),"成果");
    int parts = field(j,result,"部分");
    return str_is(j,field(j,result,"種別"),"複合結果") && kind(j,parts,MD_JSON_ARRAY) ? parts : -1;
}

static bool changed_judgment(const MdChangedJudgments *changed, const char *id) {
    for (size_t i = 0; i < changed->count; ++i)
        if ((!changed->after || changed->revision[i] > changed->after) &&
            !strcmp(changed->ids[i],id)) return true;
    return false;
}

bool md_judgment_affected(const MdJson *j, int root, const MdChangedJudgments *changed) {
    const char *id = identifier_node(j,field(j,root,"識別"));
    if (id && changed_judgment(changed,id)) return true;
    int deps = field(j,root,"依存");
    if (!kind(j,deps,MD_JSON_ARRAY)) return false;
    for (int d = j->nodes[deps].child; d >= 0; d = j->nodes[d].next) {
        if (changed->dependency_roles_only && !str_is(j,field(j,d,"役割"),"判断")) continue;
        const char *target = identifier_node(j,field(j,d,"対象ID"));
        if (target && changed_judgment(changed,target)) return true;
    }
    return false;
}

static bool bound_integer(const RequestContext *context, const char *id, int64_t *out) {
    if ((context->input_profile->core_c50_revision >= 5) || (context->changed_judgments && context->changed_judgments->dependency_roles_only))
        for (size_t i = 0; i < context->part_count; ++i) {
            const MdRecorded *local = &context->parts[i];
            if (!strcmp(local->id,id))
                return local->active && previous_integer(context->scope,md_record_wire(local),id,out);
        }
    const MdRecorded *part = record_by_id(context->parts,context->part_count,id);
    if (part) return previous_integer(context->scope,md_record_wire(part),id,out);

    size_t n = parent_length(id);
    char parent[MD_ID_LIMIT+1];
    memcpy(parent,id,n);
    parent[n] = '\0';
    const MdRecorded *r = record_by_id(context->records,context->count,parent);
    if (!r || r->kind != MD_SAVE_JUDGMENT) return false;
    if (id[n] == '\0') return previous_integer(context->scope,md_record_wire(r),id,out);
    const char *wire = md_record_wire(r);
    MdJson j;
    if (!md_json_parse(&j,wire,strlen(wire)) || !header(&j,"判断",parent,context->scope)) return false;
    int result = field(&j,field(&j,0,"本体"),"成果");
    int parts = field(&j,result,"部分");
    if (!str_is(&j,field(&j,result,"種別"),"複合結果") || !kind(&j,parts,MD_JSON_ARRAY)) return false;
    for (int p = j.nodes[parts].child; p >= 0; p = j.nodes[p].next) {
        int decision = field(&j,p,"判断");
        if (str_is(&j,field(&j,decision,"識別"),id)) return adopted_integer(&j,decision,out);
    }
    return false;
}

static bool can_wait_for_judgment(const RequestContext *context, const char *id) {
    static const char prefix[] = "judgment-";
    if (strncmp(id,prefix,sizeof prefix-1)) return false;
    const char *number = id+sizeof prefix-1;
    if (*number < '1' || *number > '9') return false;
    size_t turn = 0;
    while (*number >= '0' && *number <= '9') {
        turn = turn*10+(size_t)(*number++-'0');
        if (turn > MD_MAX_TURNS) return false;
    }
    if (*number && (*number != '.' || !number[1] || strchr(number+1,'.'))) return false;
    if (turn == context->turn) return false;
    if (turn > context->count) return true;
    const MdRecorded *record = &context->records[turn-1];
    return record->kind == MD_SAVE_JUDGMENT && !record->cancelled;
}



static void use_judgment(DecisionDetails *d, const char *id) {
    for (size_t i = 0; i < d->used_count; ++i) if (!strcmp(d->used[i],id)) return;
    if (d->used_count < sizeof d->used / sizeof d->used[0]) d->used[d->used_count++] = id;
}

static bool consumed_in_group(const MdJson *j, int group, const char *id) {
    for (int p = j->nodes[group].child; p >= 0; p = j->nodes[p].next) {
        int child = field(j,p,"判断");
        int64_t value;
        if (!adopted_integer(j,child,&value)) continue;
        int deps = field(j,child,"依存");
        if (!kind(j,deps,MD_JSON_ARRAY)) continue;
        for (int k = j->nodes[deps].child; k >= 0; k = j->nodes[k].next)
            if (str_is(j,field(j,k,"役割"),"判断") && str_is(j,field(j,k,"対象ID"),id))
                return true;
    }
    return false;
}

static bool contextual_candidates(const RequestContext *ctx, DecisionDetails *d,
                                   const MdJson *request, int operands) {
    if (d->choice_count) return true;
    if (ctx->changed_judgments && ctx->prior_judgment) {
        MdJson prior;
        if (!md_json_parse(&prior,ctx->prior_judgment,strlen(ctx->prior_judgment))) return false;
        int deps = field(&prior,0,"依存");
        if (!kind(&prior,deps,MD_JSON_ARRAY)) return false;
        for (int i = prior.nodes[deps].child; i >= 0; i = prior.nodes[i].next) {
            if (!str_is(&prior,field(&prior,i,"役割"),"判断")) continue;
            const char *id = identifier_node(&prior,field(&prior,i,"対象ID"));
            if (!id) return false;
            bool explicit_reference = false;
            for (int a = request->nodes[operands].child; a >= 0; a = request->nodes[a].next)
                if (str_is(request,field(request,a,"種別"),"判断参照") &&
                    str_is(request,field(request,a,"識別"),id)) explicit_reference = true;
            if (explicit_reference) continue;
            if (d->choice_count >= CONTEXT_CHOICES) return false;
            memcpy(d->choices[d->choice_count++],id,strlen(id)+1);
        }
        if (d->choice_count) return true;
    }
    size_t visible = ctx->count < ctx->turn ? ctx->count : ctx->turn-1;
    for (size_t i = visible; i != 0; --i) {
        const MdRecorded *r = &ctx->records[i-1];
        if (r->topic_break && (ctx->input_profile->core_c50_revision >= 2)) break;
        const char *wire = (ctx->input_profile->core_c50_revision >= 4) ? md_record_wire(r) : r->wire;
        if (r->kind != MD_SAVE_JUDGMENT || !wire) continue;
        MdJson j;
        if (!md_json_parse(&j,wire,strlen(wire)) || !header(&j,"判断",r->id,ctx->scope))
            return false;
        int64_t ignored;
        if (adopted_integer(&j,0,&ignored)) {
            memcpy(d->choices[0],r->id,strlen(r->id)+1);
            d->choice_count = 1;
            return true;
        }
        /* A typed previous amount is still the prior result, even when this
           integer operation cannot consume it. Do not substitute an older integer. */
        if ((ctx->input_profile->core_c50_revision >= 15) && adopted_quantity(&j,0)) return true;
        int result = field(&j,field(&j,0,"本体"),"成果");
        int parts = field(&j,result,"部分");
        if (!str_is(&j,field(&j,result,"種別"),"複合結果") || !kind(&j,parts,MD_JSON_ARRAY)) continue;
        for (int p = j.nodes[parts].child; p >= 0; p = j.nodes[p].next) {
            int child = field(&j,p,"判断");
            int id = field(&j,child,"識別");
            bool quantity = (ctx->input_profile->core_c50_revision >= 15) && adopted_quantity(&j,child);
            if (!quantity && !adopted_integer(&j,child,&ignored)) continue;
            if (!nonempty_string(&j,id) || !md_identifier(j.nodes[id].text,j.nodes[id].text_len))
                return false;
            if (consumed_in_group(&j,parts,j.nodes[id].text)) continue;
            if (quantity) {
                d->choice_count = 0;
                return true;
            }
            if (d->choice_count == CONTEXT_CHOICES) return false;
            memcpy(d->choices[d->choice_count++],j.nodes[id].text,j.nodes[id].text_len+1);
        }
        if (d->choice_count) return true;
    }
    return true;
}

static bool span_value(const MdJson *j, int span, const char *text, size_t n,
                       size_t *begin, size_t *end) {
    return object_size(j,span,2) &&
           nonnegative_index(j,field(j,span,"開始"),n,begin) &&
           nonnegative_index(j,field(j,span,"終了"),n,end) &&
           *begin < *end && ((unsigned char)text[*begin] & 0xc0u) != 0x80u &&
           (*end == n || ((unsigned char)text[*end] & 0xc0u) != 0x80u);
}

static bool valid_quantity_arity(const RequestContext *ctx, size_t arity) {
    return arity == 2u || ((ctx->input_profile->core_c50_revision >= 21) && arity > 2u && arity <= MD_SURFACE_QUANTITY_LIMIT);
}

static bool bind_quantity(const RequestContext *ctx, const MdJson *j, int constraint,
                          Operation operation, int operands, const int64_t *args, size_t arity,
                          DecisionDetails *d) {
    bool derived = (ctx->input_profile->core_c50_revision >= 30) && (operation == OP_SUBTRACT || operation == OP_WHOLE);
    if (!(ctx->input_profile->core_c50_revision >= 15) || (operation != OP_ADD && !derived) || !valid_quantity_arity(ctx,arity)) return false;
    int units = field(j,constraint,"数量単位"), ranges = field(j,constraint,"数量根拠");
    int subject = field(j,constraint,"計数対象");
    int groups = field(j,constraint,"数量群"), relation = field(j,constraint,"数量関係");
    int condition_expression=field(j,constraint,"条件式");
    if ((derived && arity != 2u) || (relation >= 0 && (!derived || subject < 0)) ||
        (operation == OP_WHOLE && relation < 0)) return false;
    if (!object_size(j,constraint,2u+(subject >= 0 ? 1u : 0u)+(groups >= 0 ? 1u : 0u)+
                     (relation >= 0 ? 1u : 0u)+(condition_expression >= 0 ? 1u : 0u)) ||
        !kind(j,units,MD_JSON_ARRAY) || !kind(j,ranges,MD_JSON_ARRAY) ||
        children(j,units) != arity || children(j,ranges) != arity ||
        (arity > 2u && (subject < 0 || groups < 0)) ||
        (groups >= 0 && (!(ctx->input_profile->core_c50_revision >= 16) || !kind(j,groups,MD_JSON_ARRAY) || children(j,groups) != arity)))
        return false;
    int unit = j->nodes[units].child;
    if (!nonempty_string(j,unit) || !md_identifier(j->nodes[unit].text,j->nodes[unit].text_len) ||
        str_is(j,unit,"kilo-unspecified")) return false;
    const char *unit_id = j->nodes[unit].text;
    int range = j->nodes[ranges].child, arg = j->nodes[operands].child;
    int group = groups >= 0 ? j->nodes[groups].child : -1;
    size_t begins[MD_SURFACE_QUANTITY_LIMIT], ends[MD_SURFACE_QUANTITY_LIMIT];
    for (size_t i = 0; i < arity; ++i) {
        if (((!derived || relation >= 0) && args[i] < 0) ||
            !str_is(j,unit,unit_id) || !str_is(j,field(j,arg,"種別"),"整数") ||
            !span_value(j,range,ctx->source,ctx->source_len,&begins[i],&ends[i]) ||
            begins[i] < ctx->begin || ends[i] > ctx->end) return false;
        for (size_t previous = 0; previous < i; ++previous)
            if (begins[i] < ends[previous] && begins[previous] < ends[i]) return false;
        if (group >= 0) {
            size_t begin, end;
            if (!span_value(j,group,ctx->source,ctx->source_len,&begin,&end) ||
                begin < begins[i] || end > ends[i]) return false;
            group = j->nodes[group].next;
        }
        unit = j->nodes[unit].next;
        range = j->nodes[range].next;
        arg = j->nodes[arg].next;
    }
    if (subject >= 0) {
        size_t begin, end;
        if (!span_value(j,subject,ctx->source,ctx->source_len,&begin,&end) ||
            begin < ctx->begin || end > ctx->end) return false;
        d->counted_subject = ctx->source+begin;
        d->counted_subject_length = end-begin;
        d->counted_range = subject;
    }
    if (relation >= 0) {
        int name = field(j,relation,"種類"), place = field(j,relation,"範囲");
        int position = field(j,relation,"原文位置");
        size_t begin, end;
        if ((!str_is(j,name,"全体部分") && (operation != OP_SUBTRACT || !str_is(j,name,"取出し"))) ||
            !object_size(j,relation,2u+(place >= 0 ? 1u : 0u)) ||
            !span_value(j,position,ctx->source,ctx->source_len,&begin,&end) ||
            begin < ctx->begin || end > ctx->end ||
            (place >= 0 && (!span_value(j,place,ctx->source,ctx->source_len,&begin,&end) ||
                            begin < ctx->begin || end > ctx->end))) return false;
        d->quantity_relation = relation;
        d->quantity_conflict = args[1] > args[0];
    }
    d->quantity_unit = unit_id;
    d->quantity_ranges = ranges;
    return true;
}

static void quote_source_ranges(MdWriter *w, const MdJson *record, size_t begin, size_t end,
                                bool exact_identity) {
    if (!record) return;
    int root = field(record,0,"本体"), acquired = field(record,root,"取得"), maps = field(record,acquired,"原典対応");
    if (!kind(record,maps,MD_JSON_ARRAY)) return;
    md_write(w,",\"原典位置\":[");
    bool first = true;
    for (int row = record->nodes[maps].child; row >= 0; row = record->nodes[row].next) {
        size_t start, finish, raw_begin, raw_end;
        if (!nonnegative_index(record,field(record,row,"本文開始"),MD_DOCUMENT_LIMIT,&start) ||
            !nonnegative_index(record,field(record,row,"本文終了"),MD_DOCUMENT_LIMIT,&finish) ||
            !nonnegative_index(record,field(record,row,"開始"),MD_WEB_ENTITY_LIMIT,&raw_begin) ||
            !nonnegative_index(record,field(record,row,"終了"),MD_WEB_ENTITY_LIMIT,&raw_end)) {
            w->ok = false;
            return;
        }
        if (finish <= begin || end <= start) continue;
        if (exact_identity && finish-start == raw_end-raw_begin) {
            size_t overlap_begin = begin > start ? begin : start;
            size_t overlap_end = end < finish ? end : finish;
            raw_end = raw_begin+overlap_end-start;
            raw_begin += overlap_begin-start;
        }
        char position[104];
        int n = snprintf(position,sizeof(position),"%s{\"開始\":%zu,\"終了\":%zu}",
                         first ? "" : ",",raw_begin,raw_end);
        if (n <= 0 || (size_t)n >= sizeof(position)) { w->ok = false; return; }
        md_write(w,position);
        first = false;
    }
    md_write(w,"]");
}

static void write_registered_projection(MdWriter *w, const MdJson *record)
{
    if (!record) return;
    int body = field(record,0,"本体");
    int projection = field(record,field(record,body,"資料"),"資料構造");
    if (projection >= 0) {
        md_write(w,",\"資料構造\":");
        md_write_json(w,record,projection);
    }
}

static void quote_fields(MdWriter *w, const char *text, size_t begin, size_t end,
                         const char *id, const char *source, bool literal, const MdJson *original) {
    md_write(w,"{\"種別\":\"引用\",\"本文\":");
    md_quote_n(w,text+begin,end-begin);
    md_write(w,",\"資料ID\":");
    md_quote_n(w,id,strlen(id));
    char position[92];
    int n = snprintf(position,sizeof(position),",\"原文位置\":{\"開始\":%zu,\"終了\":%zu}",begin,end);
    if (n < 1 || (size_t)n >= sizeof(position)) { w->ok = false; return; }
    md_write(w,position);
    if (source) {
        md_write(w,",\"出所\":");
        md_quote_n(w,source,strlen(source));
    }
    quote_source_ranges(w,original,begin,end,false);
    write_registered_projection(w,original);
    md_write(w,literal ? ",\"認識種別\":\"観測\"" : ",\"認識種別\":\"資料記載\"");
}

static void quote_block(MdWriter *w, const char *text, size_t begin, size_t end,
                        const char *id, const char *source, bool literal, const MdJson *original) {
    quote_fields(w,text,begin,end,id,source,literal,original);
    md_write(w,"}");
}

static size_t visible_history(const RequestContext *ctx,const char *id)
{
    size_t visible = ctx->count < ctx->turn ? ctx->count : ctx->turn-1;
    if (!id && ctx->compound_web && ctx->compound_web->plan_turn <= visible)
        visible = ctx->compound_web->plan_turn-1u;
    return visible;
}

static const MdRecorded *compound_document(const RequestContext *ctx,const char *id)
{
    if (!id) return NULL;
    for (const CompoundDocumentScope *scope=ctx->compound_documents;scope;scope=scope->parent)
        for (size_t i=0;i<scope->count;++i) {
            const MdRecorded *record=scope->records[i];
            if (record && record->kind==MD_SAVE_EVIDENCE && record->active && !record->cancelled &&
                record->wire && !strcmp(record->id,id)) return record;
        }
    return NULL;
}

static MdStatus find_document(const RequestContext *ctx, const char *id, MdJson *saved,
                              MdDocumentView *document, const MdRecorded **selected) {
    *selected = NULL;
    for (const CompoundDocumentScope *scope=ctx->compound_documents;scope;scope=scope->parent)
        for (size_t at=0;at<scope->count;++at) {
            const MdRecorded *r=scope->records[at];
            if (!r || r->kind!=MD_SAVE_EVIDENCE || !r->active || r->cancelled || !r->wire ||
                (id && strcmp(r->id,id))) continue;
            if (!md_json_parse(saved,r->wire,strlen(r->wire)) || !header(saved,"根拠",r->id,ctx->scope))
                return MD_ERROR;
            if (!md_document_read(saved,document)) continue;
            *selected=r;
            return MD_OK;
        }
    size_t visible = visible_history(ctx,id);
    for (size_t i = visible; i != 0; --i) {
        const MdRecorded *r = &ctx->records[i-1];
        if (!id && (ctx->input_profile->core_c50_revision >= 2) && r->topic_break) break;
        if (r->kind != MD_SAVE_EVIDENCE || !r->wire || (id && strcmp(r->id,id))) continue;
        if (!md_json_parse(saved,r->wire,strlen(r->wire)) || !header(saved,"根拠",r->id,ctx->scope))
            return MD_ERROR;
        if (!md_document_read(saved,document)) continue;
        *selected = r;
        break;
    }
    return MD_OK;
}

static const char *document_source_bytes(const MdRecorded *record,const MdDocumentView *document,
                                         size_t *length)
{
    if (document->external_text_bytes) {
        MdPdfBundle bundle;
        MdPdfPage page;
        *length=0;
        if (record->attachment_kind!=MD_ATTACHMENT_PDF ||
            !md_pdf_bundle_read(record->binary,record->binary_size,&bundle) ||
            !document->page_number || document->page_number>bundle.count ||
            !md_pdf_bundle_page(&bundle,document->page_number-1u,&page) ||
            page.bytes!=document->external_text_bytes) return NULL;
        *length=page.bytes;
        return page.text;
    }
    if (record->attachment_kind==MD_ATTACHMENT_TEXT) {
        *length=record->binary_size;
        return record->binary;
    }
    *length=document->text->text_len;
    return document->text->text;
}

static void quote_document_digest(MdWriter *w,const MdRecorded *record)
{
    char digest[65];
    if (!md_artifact_sha256(record->binary,record->binary_size,digest)) { w->ok=false; return; }
    md_write(w,",\"内容SHA256\":");
    md_quote_n(w,digest,64u);
}

static MdStatus make_quote(const RequestContext *ctx, const MdJson *j, int op,
                           DecisionDetails *d, const char **reason) {
    int selector = field(j,op,"選択"), id = field(j,op,"対象ID"), span = field(j,op,"資料位置");
    bool literal = str_is(j,selector,"原文"), named = str_is(j,selector,"識別"),
         latest = str_is(j,selector,"直近");
    if (!(literal || named || latest) ||
        !object_size(j,op,2u+(named ? 1u : 0u)+(span >= 0 ? 1u : 0u)) ||
        (literal && span < 0) ||
        (named && (!nonempty_string(j,id) ||
                   !md_identifier(j->nodes[id].text,j->nodes[id].text_len)))) return MD_REJECTED;
    const char *text = ctx->source, *label = NULL, *citation = NULL;
    size_t n = ctx->source_len;
    MdJson saved;
    MdDocumentView document = {0};
    const MdRecorded *selected = NULL;
    if (!literal) {
        const char *document_id = named ? j->nodes[id].text : NULL;
        if (ctx->bound_id && ctx->bound_document &&
            (!document_id || (ctx->replacement_from && !strcmp(document_id,ctx->replacement_from))))
            document_id = ctx->bound_id;
        MdStatus matched = find_document(ctx,document_id,&saved,&document,&selected);
        if (matched != MD_OK) return matched;
        if (!selected || !selected->active) {
            *reason = "DOCUMENT_NOT_AVAILABLE";
            if (selected) d->document_id = selected->id;
            return MD_OK;
        }
        text = document_source_bytes(selected,&document,&n);
        if (!text) return MD_ERROR;
        label = document.label->text;
        citation = document.source ? document.source->text : NULL;
        d->document_id = selected->id;
        if (!n) { *reason="DOCUMENT_NO_READABLE_TEXT"; return MD_OK; }
    }
    size_t begin = 0, end = n;
    if (span >= 0 && !span_value(j,span,text,n,&begin,&end)) return MD_REJECTED;
    if (literal && (begin < ctx->begin || end > ctx->end)) return MD_REJECTED;
    if (end-begin>MD_WIRE_CAP-1024u) { *reason="DOCUMENT_RESOURCE_LIMIT"; return MD_OK; }
    for (size_t i = begin; i < end; ++i)
        if ((unsigned char)text[i] < 0x20u && text[i] != '\t' && text[i] != '\r' && text[i] != '\n')
            return MD_REJECTED;
    MdWriter w = {d->quote,0,sizeof(d->quote),true};
    quote_fields(&w,text,begin,end,d->document_id ? d->document_id : ctx->oid,
                 citation ? citation : label,literal,selected ? &saved : NULL);
    if (selected && selected->attachment_kind==MD_ATTACHMENT_TEXT) quote_document_digest(&w,selected);
    md_write(&w,"}");
    if (!w.ok || w.len > MD_WIRE_CAP - 1024) {
        d->quote[0] = '\0';
        *reason = "DOCUMENT_RESOURCE_LIMIT";
    } else {
        *reason = "DOCUMENT_SELECTED";
    }
    return MD_OK;
}

static size_t chat_judgment_horizon(const RequestContext *ctx, const char *id) {
    if ((ctx->input_profile->core_c50_revision >= 5) && id && ctx->changed_judgments) return ctx->count;
    return visible_history(ctx,id);
}

static const MdRecorded *local_chat_result(const RequestContext *ctx, const char *id) {
    if (!(ctx->input_profile->core_c50_revision >= 14) || !id || !ctx->parts || (ctx->jid && !strcmp(id,ctx->jid))) return NULL;
    for (size_t i = 0; i < ctx->part_count; ++i)
        if (!strcmp(ctx->parts[i].id,id)) return &ctx->parts[i];
    return NULL;
}

static const MdRecorded *latest_judgment_state(const RequestContext *ctx, const char *id, bool include_inactive) {
    const MdRecorded *local = local_chat_result(ctx,id);
    if (local) return (include_inactive ? !local->cancelled : local->active) && md_record_wire(local) ? local : NULL;
    size_t visible = chat_judgment_horizon(ctx,id);
    for (size_t i = visible; i != 0; --i) {
        if (i == ctx->turn) continue;
        const MdRecorded *r = &ctx->records[i-1];
        if (r->topic_break && !id && (ctx->input_profile->core_c50_revision >= 2)) break;
        if ((include_inactive ? !r->cancelled : r->active) &&
            r->kind == MD_SAVE_JUDGMENT && (!id || !strcmp(r->id,id))) return r;
    }
    return NULL;
}

static const MdRecorded *latest_judgment(const RequestContext *ctx, const char *id) {
    return latest_judgment_state(ctx,id,false);
}

/* Select the nearest active result of the requested operation in this topic.
   The stored request supplies the operation, without interpreting its display. */
static const MdRecorded *latest_typed_result(const RequestContext *ctx, const char *family,
                                              const char *operation) {
    size_t visible = chat_judgment_horizon(ctx,NULL);
    for (size_t i = visible; i != 0; --i) {
        const MdRecorded *entry = &ctx->records[i-1];
        if (entry->topic_break) break;
        if (!entry->active || entry->kind != MD_SAVE_JUDGMENT || !entry->request_wire) continue;
        MdJson saved;
        const char *wire = entry->request_wire;
        if (!md_json_parse(&saved,wire,strlen(wire))) return NULL;
        int op = field(&saved,field(&saved,0,"本体"),"操作");
        if (str_is(&saved,field(&saved,op,"演算"),family ? family : operation) &&
            (!family || str_is(&saved,field(&saved,op,"機能"),operation))) return entry;
    }
    return NULL;
}

typedef enum { RECENT_IMMEDIATE_TURN, RECENT_TYPED_REQUEST, RECENT_ADOPTED_RESULT } RecentOperationMode;

/* A demonstrative binds one actual turn. An explicitly historical result may
   cross other turns, while a reference to the latest request of a type stops
   at that request even when its outcome was held or cancelled. */
static const MdRecorded *recent_operation(const RequestContext *ctx, const char *operation,
                                         RecentOperationMode mode)
{
    size_t visible = chat_judgment_horizon(ctx,NULL);
    for (size_t i = visible; i; --i) {
        const MdRecorded *record = &ctx->records[i-1];
        if (record->topic_break) return NULL;
        if (record->kind == MD_SAVE_JUDGMENT && record->request_wire) {
            MdJson request;
            if (!md_json_parse(&request,record->request_wire,strlen(record->request_wire))) return NULL;
            int op = field(&request,field(&request,0,"本体"),"操作");
            if (str_is(&request,field(&request,op,"演算"),operation)) {
                if (record->active && !record->cancelled) return record;
                if (mode != RECENT_ADOPTED_RESULT) return NULL;
            }
        }
        if (mode == RECENT_IMMEDIATE_TURN) return NULL;
    }
    return NULL;
}

static const char *chat_recheck_target(const RequestContext *ctx, const char *explicit_id,
                                      DecisionDetails *d) {
    if (explicit_id || !ctx->changed_judgments || !ctx->prior_judgment) return explicit_id;
    MdJson prior;
    if (!md_json_parse(&prior,ctx->prior_judgment,strlen(ctx->prior_judgment))) return NULL;
    int deps = field(&prior,0,"依存");
    if (!kind(&prior,deps,MD_JSON_ARRAY)) return NULL;
    const char *target = NULL;
    for (int p = prior.nodes[deps].child; p >= 0; p = prior.nodes[p].next) {
        if (!str_is(&prior,field(&prior,p,"役割"),"判断")) continue;
        const char *id = identifier_node(&prior,field(&prior,p,"対象ID"));
        if (!id || target) return NULL;
        target = id;
    }
    if (!target) return NULL;
    memcpy(d->recheck_target,target,strlen(target)+1);
    return d->recheck_target;
}

static bool preserve_chat_dependency(const RequestContext *ctx, const char *id, DecisionDetails *d) {
    if (!id || (!(ctx->input_profile->core_c50_revision >= 4) && !ctx->changed_judgments)) return false;
    if (local_chat_result(ctx,id)) { use_judgment(d,id); return true; }
    size_t visible = chat_judgment_horizon(ctx,id);
    size_t n = parent_length(id);
    for (size_t i = visible; i != 0; --i) {
        if (i == ctx->turn) continue;
        const MdRecorded *record = &ctx->records[i-1];
        if (record->kind != MD_SAVE_JUDGMENT || !record->wire ||
            strlen(record->id) != n || memcmp(record->id,id,n)) continue;
        if (id[n]) {
            MdJson history;
            if (!md_json_parse(&history,record->wire,strlen(record->wire))) return false;
            int parts = md_judgment_parts(&history,0);
            if (!kind(&history,parts,MD_JSON_ARRAY)) return false;
            int p = history.nodes[parts].child;
            while (p >= 0 && !str_is(&history,field(&history,field(&history,p,"判断"),"識別"),id))
                p = history.nodes[p].next;
            if (p < 0) return false;
        }
        use_judgment(d,id);
        return true;
    }
    if (!(ctx->input_profile->core_c50_revision >= 5) || !can_wait_for_judgment(ctx,id)) return false;
    use_judgment(d,id);
    return true;
}

static void write_arithmetic_operation(MdWriter *w, const MdJson *request, int op,
                                       const MdJson *decision, int result) {
    int64_t number;
    if (!md_integer_term(decision,result,&number)) return;
    int name = field(request,op,"演算");
    if (!str_is(request,name,"加算") && !str_is(request,name,"減算") &&
        !str_is(request,name,"乗算") && !str_is(request,name,"全体量")) return;
    int operands = field(request,op,"被演算子");
    if (!kind(request,operands,MD_JSON_ARRAY)) return;
    size_t arity = children(request,operands);
    if (arity < 2u || arity > MD_QUANTITY_TERM_LIMIT || (arity > 2u && !str_is(request,name,"加算"))) return;
    for (int a = request->nodes[operands].child; a >= 0; a = request->nodes[a].next)
        if (!md_integer_term(request,a,&number)) return;
    md_write(w,",{\"種別\":\"式\",\"演算\":");
    md_write_json(w,request,name);
    md_write(w,",\"被演算子\":");
    md_write_json(w,request,operands);
    md_write(w,",\"結果\":");
    md_write_json(w,decision,result);
    md_write(w,"}");
}

static void write_arithmetic_proof(MdWriter *w, const MdRecorded *record,
                                   const MdJson *decision, int result) {
    MdJson request;
    if (record->request_wire && md_json_parse(&request,record->request_wire,strlen(record->request_wire)))
        write_arithmetic_operation(w,&request,field(&request,field(&request,0,"本体"),"操作"),decision,result);
}

static const char *history_document(const RequestContext *ctx, const MdRecorded *prior) {
    while (prior && prior->kind == MD_SAVE_JUDGMENT && prior->active) {
        MdJson j;
        const char *wire = md_record_wire(prior);
        if (!md_json_parse(&j,wire,strlen(wire)) || !header(&j,"判断",prior->id,ctx->scope)) return NULL;
        int result = field(&j,field(&j,0,"本体"),"成果"), type = field(&j,result,"種別");
        if (!str_is(&j,type,"資料引用") && !str_is(&j,type,"会話成果") &&
            !str_is(&j,type,"取得資料参照")) return NULL;
        int id = field(&j,result,"識別");
        if (!nonempty_string(&j,id)) return NULL;
        size_t before = ctx->count;
        /* A compound part is earlier in the dependency order, but is not
           an element of the conversation's record array. */
        for (size_t i=0;i<ctx->count;++i)
            if (&ctx->records[i]==prior) { before=i; break; }
        const MdRecorded *r = record_by_id(ctx->records,before,j.nodes[id].text);
        if (!r || !r->active) return NULL;
        if (r->kind == MD_SAVE_EVIDENCE) return r->id;
        prior = r;
    }
    return NULL;
}

static void write_history_knowledge(MdWriter *w, const MdJson *j, int query, bool include_notes) {
    int generation = field(j,query,"知識世代"), candidates = field(j,query,"候補");
    if (!nonempty_string(j,generation) || !kind(j,candidates,MD_JSON_ARRAY)) return;
    md_write(w,",\"知識照会\":{\"知識世代\":");
    md_write_json(w,j,generation);
    md_write(w,",\"候補\":[");
    bool first = true;
    for (int i = j->nodes[candidates].child; i >= 0; i = j->nodes[i].next) {
        int id = field(j,i,"識別");
        if (!str_is(j,field(j,i,"適用"),"適用") || !nonempty_string(j,id)) continue;
        md_write(w,first ? "{\"識別\":" : ",{\"識別\":");
        md_write_json(w,j,id);
        md_write(w,",\"適用\":\"適用\"");
        int note=field(j,i,"適用注記");
        if (include_notes && nonempty_string(j,note)) {
            md_write(w,",\"適用注記\":");
            md_write_json(w,j,note);
        }
        md_write(w,"}");
        first = false;
    }
    md_write(w,"]}");
}


static void finish_chat_history(const char *prior, const MdWriter *writer, bool partial,
                                DecisionDetails *details, const char **reason) {
    if (!writer->ok || writer->len > MD_WIRE_CAP-1200) {
        details->quote[0] = '\0';
        *reason = "CHAT_RESOURCE_LIMIT";
    } else {
        use_judgment(details,prior);
        details->content_id = prior;
        details->language_partial = partial;
        *reason = "CHAT_REDISPLAYED";
    }
}

/* A request for further detail refers to a result in the immediately
   preceding turn or a specifically named judgment in this conversation. */
static const MdRecorded *explanation_record(const RequestContext *ctx, const char *id) {
    if (!id) {
        size_t visible = chat_judgment_horizon(ctx,NULL);
        if (!visible) return NULL;
        const MdRecorded *prior = &ctx->records[visible-1];
        return (prior->active || ctx->input_profile->surface.c70_revision >= 137) &&
               !prior->topic_break && !prior->cancelled &&
               prior->kind == MD_SAVE_JUDGMENT ? prior : NULL;
    }
    const MdRecorded *prior = latest_judgment_state(ctx,id,ctx->input_profile->surface.c70_revision >= 137);
    if (prior) return !prior->cancelled ? prior : NULL;
    size_t size = parent_length(id);
    if (!id[size]) return NULL;
    char parent[MD_ID_LIMIT+1];
    memcpy(parent,id,size);
    parent[size] = '\0';
    prior = latest_judgment_state(ctx,parent,ctx->input_profile->surface.c70_revision >= 137);
    return prior && !prior->cancelled ? prior : NULL;
}

static bool explainable_leaf(const MdJson *j, int leaf) {
    int body = field(j,leaf,"本体"), state = field(j,body,"状態"), adoption = field(j,body,"採否");
    if (str_is(j,state,"回答確定")) return str_is(j,adoption,"採用");
    int blocks = field(j,body,"成果ブロック");
    return str_is(j,state,"部分確定") && str_is(j,adoption,"条件付き") &&
           kind(j,blocks,MD_JSON_ARRAY) && children(j,blocks);
}

static const char *redisplayed_result(const MdJson *j, int leaf) {
    int body = field(j,leaf,"本体"), result = field(j,body,"成果");
    if (!str_is(j,field(j,body,"理由"),"CHAT_REDISPLAYED")) return NULL;
    const char *target = identifier_node(j,field(j,result,"識別"));
    int deps = field(j,leaf,"依存");
    if (!target || !kind(j,deps,MD_JSON_ARRAY)) return NULL;
    for (int d = j->nodes[deps].child; d >= 0; d = j->nodes[d].next)
        if (str_is(j,field(j,d,"役割"),"判断") && str_is(j,field(j,d,"対象ID"),target)) return target;
    return NULL;
}

static bool redisplays_compound_sibling(const MdJson *j, int parts, int leaf) {
    const char *target = redisplayed_result(j,leaf);
    if (!target) return false;
    for (int p = j->nodes[parts].child; p >= 0; p = j->nodes[p].next) {
        int other = field(j,p,"判断");
        if (other != leaf && str_is(j,field(j,other,"識別"),target) && explainable_leaf(j,other)) return true;
    }
    return false;
}

static int explanation_leaf(const RequestContext *ctx, const MdJson *j, const char *id, DecisionDetails *details) {
    bool explicit_child = id && !str_is(j,field(j,0,"識別"),id);
    int parts = md_judgment_parts(j,0);
    if (parts < 0) return !explicit_child && explainable_leaf(j,0) ? 0 : -1;
    int leaf = -1;
    for (int p = j->nodes[parts].child; p >= 0; p = j->nodes[p].next) {
        int candidate = field(j,p,"判断");
        const char *candidate_id = identifier_node(j,field(j,candidate,"識別"));
        if (!candidate_id || !explainable_leaf(j,candidate)) continue;
        if (explicit_child) {
            if (!strcmp(candidate_id,id)) return candidate;
            continue;
        }
        if ((ctx->input_profile->core_c50_revision >= 21) && redisplays_compound_sibling(j,parts,candidate)) continue;
        if (details->choice_count == CONTEXT_CHOICES) break;
        memcpy(details->choices[details->choice_count++],candidate_id,strlen(candidate_id)+1u);
        leaf = candidate;
    }
    if (details->choice_count > 1) { details->context_ambiguous = true; return -1; }
    details->choice_count = 0;
    return leaf;
}

static int explanation_operation(const MdJson *request, const char *id) {
    int op = field(request,field(request,0,"本体"),"操作");
    const char *part = strchr(id,'.');
    if (!part) return op;
    int parts = field(request,op,"部分");
    if (!kind(request,parts,MD_JSON_ARRAY)) return -1;
    for (int i = request->nodes[parts].child; i >= 0; i = request->nodes[i].next)
        if (str_is(request,field(request,i,"部分ID"),part+1)) return field(request,i,"操作");
    return -1;
}

static bool write_revised_quantity_proof(MdWriter *w, const RequestContext *ctx,
                                         const MdJson *saved, int premises, int result) {
    if (!(ctx->input_profile->core_c50_revision >= 21) || !kind(saved,premises,MD_JSON_ARRAY)) return false;
    size_t arity = children(saved,premises);
    if (!valid_quantity_arity(ctx,arity)) return false;
    int64_t operands[MD_QUANTITY_TERM_LIMIT], actual, expected;
    if (!md_integer_term(saved,result,&expected)) return false;
    int node = saved->nodes[premises].child;
    for (size_t i = 0; i < arity; ++i) {
        if (!md_integer_term(saved,field(saved,node,"値"),&operands[i]) || operands[i] < 0 ||
            !kind(saved,field(saved,node,"根拠"),MD_JSON_OBJECT)) return false;
        node = saved->nodes[node].next;
    }
    if (!fold_calculation(OP_ADD,operands,arity,&actual) || actual != expected) return false;
    md_write(w,",{\"種別\":\"式\",\"演算\":\"加算\",\"被演算子\":[");
    node = saved->nodes[premises].child;
    for (size_t i = 0; i < arity; ++i) {
        if (i) md_write(w,",");
        md_write_json(w,saved,field(saved,node,"値"));
        node = saved->nodes[node].next;
    }
    md_write(w,"],\"結果\":");
    md_write_json(w,saved,result);
    md_write(w,",\"数量前提\":");
    md_write_json(w,saved,premises);
    md_write(w,"}");
    return true;
}

static MdStatus write_scoped_explanation_basis(MdWriter *w, const RequestContext *ctx, const MdRecorded *record,
                                               const MdJson *request, const MdJson *saved, int body, const char *id) {
    const bool local = local_chat_result(ctx,id) != NULL;
    const char *origin = identifier_node(saved,field(saved,body,"原文参照"));
    int result = field(saved,body,"成果");
    if (str_is(saved,field(saved,result,"種別"),"数量")) result = field(saved,result,"値");
    bool revised = write_revised_quantity_proof(w,ctx,saved,field(saved,body,"数量前提"),result);
    const char *source = local ? ctx->source : NULL;
    size_t n = local ? ctx->source_len : 0u;
    MdJson archive;
    if (!local) {
        if (!revised && record->request_wire) {
            if (!md_json_parse(&archive,record->request_wire,strlen(record->request_wire)) ||
                !scope_matches(&archive,field(&archive,0,"範囲"),ctx->scope)) return MD_ERROR;
            write_arithmetic_operation(w,&archive,explanation_operation(&archive,id),saved,result);
        }
        if (record->origin_wire) {
            if (!origin || !md_json_parse(&archive,record->origin_wire,strlen(record->origin_wire)) ||
                !header(&archive,"原文",origin,ctx->scope)) return MD_ERROR;
            int raw = field(&archive,field(&archive,0,"本体"),"原文");
            if (!kind(&archive,raw,MD_JSON_STRING)) return MD_ERROR;
            source = archive.nodes[raw].text;
            n = archive.nodes[raw].text_len;
        }
    } else {
        if (!origin || strcmp(origin,ctx->oid)) return MD_ERROR;
        if (!revised) write_arithmetic_operation(w,request,explanation_operation(request,id),saved,result);
    }
    int explanation = field(saved,body,"説明根拠");
    int value = field(saved,explanation,"成果"), grounding = field(saved,explanation,"知識照会");
    if (kind(saved,value,MD_JSON_OBJECT) && kind(saved,grounding,MD_JSON_OBJECT)) {
        md_write(w,",{\"種別\":\"値\",\"値\":");
        md_write_json(w,saved,value);
        write_history_knowledge(w,saved,grounding,true);
        md_write(w,"}");
    }
    if (source) {
        size_t begin, end;
        int range = field(saved,body,"原文位置");
        if (!span_value(saved,range,source,n,&begin,&end)) return MD_ERROR;
        if (end > begin && end-begin <= 768u) {
            md_write(w,",");
            quote_block(w,source,begin,end,origin,NULL,true,NULL);
        } else if (end > begin) {
            md_write(w,",{\"種別\":\"出典\",\"名称\":");
            md_quote_n(w,origin,strlen(origin));
            md_write(w,",\"原文位置\":");
            md_write_json(w,saved,range);
            md_write(w,"}");
        }
    }
    return MD_OK;
}

static void write_history_sources(MdWriter *w, const MdJson *j, int query) {
    int candidates = field(j,query,"候補");
    if (!kind(j,candidates,MD_JSON_ARRAY)) return;
    for (int i = j->nodes[candidates].child; i >= 0; i = j->nodes[i].next) {
        if (!str_is(j,field(j,i,"適用"),"適用")) continue;
        int source = field(j,i,"出所"), url = field(j,source,"URL");
        if (!nonempty_string(j,url)) continue;
        md_write(w,",{\"種別\":\"出典\",\"URL\":");
        md_write_json(w,j,url);
        int location = field(j,source,"箇所");
        if (nonempty_string(j,location)) {
            md_write(w,",\"箇所\":");
            md_write_json(w,j,location);
        }
        md_write(w,"}");
    }
}

static MdStatus explain_exact_record(const RequestContext *ctx,const MdRecorded *prior,
                                     const MdJson *saved,int body,const char *capability,
                                     DecisionDetails *details,const char **reason);

static MdStatus explain_table_join_record(const MdRecorded *prior,
                                           const MdJson *saved,int body,DecisionDetails *details,
                                           const char **reason);
static bool table_diff_id(const char *capability);
static bool json_table_query_id(const char *capability);
static MdStatus project_table_diff(const RequestContext *ctx,const MdRecorded *prior,bool changes_only,
                                  DecisionDetails *details,const char **reason);

static const MdRecorded *chat_content_reference(const RequestContext *ctx,const MdRecorded *record) {
    const char *wire=record ? md_record_wire(record) : NULL;
    MdJson saved;
    if (!wire || !md_json_parse(&saved,wire,strlen(wire)) ||
        !header(&saved,"判断",record->id,ctx->scope)) return NULL;
    int body=field(&saved,0,"本体"),result=field(&saved,body,"成果");
    if (!str_is(&saved,field(&saved,result,"種別"),"会話成果")) return NULL;
    const char *id=identifier_node(&saved,field(&saved,result,"識別"));
    const MdRecorded *linked=id ? latest_judgment(ctx,id) : NULL;
    return linked && linked!=record && linked->active && !linked->cancelled && !linked->topic_break ? linked : NULL;
}

static bool chat_natural_source(const RequestContext *ctx,const MdRecorded *record,
                               MdJson *origin,const char **text,size_t *bytes) {
    if (!record || !record->origin_wire ||
        !md_json_parse(origin,record->origin_wire,strlen(record->origin_wire))) return false;
    int body=field(origin,0,"本体"),raw=field(origin,body,"原文"),input=field(origin,body,"入力種別");
    const char *id=identifier_node(origin,field(origin,0,"識別"));
    if (!id || !header(origin,"原文",id,ctx->scope) || !kind(origin,raw,MD_JSON_STRING) ||
        !str_is(origin,input,"自然文")) return false;
    *text=origin->nodes[raw].text;
    *bytes=origin->nodes[raw].text_len;
    return true;
}

static MdStatus chat_history(const RequestContext *ctx, const MdJson *request, const char *id, const char *expected,
                              bool explain, bool json, bool detail, DecisionDetails *details, const char **reason) {
    id = chat_recheck_target(ctx,id,details);
    bool known = !detail && preserve_chat_dependency(ctx,id,details);
    int body_node = field(request,0,"本体");
    int operation = field(request,body_node,"操作");
    int reference = field(request,operation,"参照");
    bool unresolved_explanation = explain && str_is(request,field(request,reference,"種別"),"成果未確定");
    const MdRecorded *prior = (detail || unresolved_explanation) ? explanation_record(ctx,id) :
                              id || !expected ? latest_judgment(ctx,id) : latest_typed_result(ctx,"会話",expected);
    if (!prior) {
        if (detail) known = preserve_chat_dependency(ctx,id,details);
        *reason = known ? "CHAT_TARGET_PARTIAL" : "CHAT_TARGET_MISSING";
        return MD_OK;
    }
    MdJson saved;
    const char *wire = md_record_wire(prior);
    if (!md_json_parse(&saved,wire,strlen(wire)) || !header(&saved,"判断",prior->id,ctx->scope))
        return MD_ERROR;
    int leaf = detail ? explanation_leaf(ctx,&saved,id,details) : 0;
    if (leaf < 0) {
        if (id) (void)preserve_chat_dependency(ctx,id,details);
        *reason = details->context_ambiguous ? "CONTEXT_REFERENCE_AMBIGUOUS" : "CHAT_TARGET_PARTIAL";
        return MD_OK;
    }
    const char *selected = prior->id;
    if (detail) {
        const char *leaf_id = identifier_node(&saved,field(&saved,leaf,"識別"));
        if (!leaf_id) return MD_ERROR;
        memcpy(details->explanation_target,leaf_id,strlen(leaf_id)+1u);
        selected = details->explanation_target;
    }
    int body = field(&saved,leaf,"本体");
    int state = field(&saved,body,"状態"), prior_reason = field(&saved,body,"理由");
    if (detail && str_is(&saved,prior_reason,"CHAT_EXPLANATION_READY")) {
        use_judgment(details,selected);
        *reason = "CHAT_EXPLANATION_FOCUS_REQUIRED";
        return MD_OK;
    }
    int blocks = field(&saved,body,"成果ブロック"), result = field(&saved,body,"成果");
    bool partial_language = (ctx->input_profile->core_c50_revision >= 8) && str_is(&saved,state,"部分確定") &&
        kind(&saved,blocks,MD_JSON_ARRAY) && children(&saved,blocks) &&
        (str_is(&saved,prior_reason,"CHAT_LANGUAGE_PARTIAL") ||
         str_is(&saved,prior_reason,"CHAT_REDISPLAYED") ||
         (detail && explainable_leaf(&saved,leaf)) ||
         ((ctx->input_profile->core_c50_revision >= 22) && str_is(&saved,prior_reason,"CHAT_COMPARED_PARTIAL")) ||
         ((ctx->input_profile->core_c50_revision >= 11) && str_is(&saved,prior_reason,"CHAT_DRAFT_MESSAGE_REQUIRED")));
    bool adopted = str_is(&saved,state,"回答確定") &&
                   str_is(&saved,field(&saved,body,"採否"),"採用");
    if (explain && !detail && !json && !adopted && !partial_language &&
        kind(&saved,state,MD_JSON_STRING)) {
        MdJson original;
        const char *request_text=NULL;
        size_t request_bytes=0;
        bool has_original=chat_natural_source(ctx,prior,&original,&request_text,&request_bytes) &&
                          request_bytes<=1024u;
        MdWriter answer={details->quote,0,sizeof details->quote,true};
        md_write(&answer,"{\"種別\":\"会話処理状況\",\"状態\":");
        md_write_json(&answer,&saved,state);
        md_write(&answer,",\"理由\":");
        if (kind(&saved,prior_reason,MD_JSON_STRING)) md_write_json(&answer,&saved,prior_reason);
        else md_write(&answer,"null");
        if (has_original) {
            md_write(&answer,",\"元依頼\":");
            md_quote_n(&answer,request_text,request_bytes);
        }
        md_write(&answer,"}");
        if (!answer.ok) return MD_ERROR;
        finish_chat_history(prior->id,&answer,false,details,reason);
        return MD_OK;
    }
    if ((!str_is(&saved,state,"回答確定") && !partial_language) ||
        (json && (partial_language || !str_is(&saved,field(&saved,body,"採否"),"採用") ||
                  str_is(&saved,field(&saved,body,"選択範囲"),"一部")))) {
        *reason = "CHAT_TARGET_PARTIAL";
        return MD_OK;
    }
    if (explain && !json && ctx->source && ctx->begin<=ctx->end && ctx->end<=ctx->source_len) {
        const MdRecorded *context=prior;
        size_t remaining=ctx->count+ctx->part_count+1u;
        for (size_t i=0;context && i<remaining;++i) {
            MdJson origin;
            const char *statement=NULL;
            size_t statement_bytes=0;
            if (chat_natural_source(ctx,context,&origin,&statement,&statement_bytes)) {
                char response[2048];
                if (contextual_answer_text(ctx->knowledge,statement,statement_bytes,
                                           ctx->source+ctx->begin,ctx->end-ctx->begin,
                                           ctx->input_profile->surface.contextual_question_features,
                                           NULL,NULL,
                                           response,sizeof response,NULL)) {
                    MdWriter answer={details->quote,0,sizeof details->quote,true};
                    md_write(&answer,"{\"種別\":\"文\",\"本文\":");
                    md_quote_n(&answer,response,strlen(response));
                    md_write(&answer,"}");
                    if (!answer.ok) return MD_ERROR;
                    use_judgment(details,context->id);
                    finish_chat_history(context->id,&answer,false,details,reason);
                    return MD_OK;
                }
            }
            context=chat_content_reference(ctx,context);
        }
    }
    if ((ctx->input_profile->surface.c70_revision >= 18) && detail && leaf==0) {
        const char *capability=identifier_node(&saved,field(&saved,field(&saved,body,"専門能力"),"識別"));
        if ((ctx->input_profile->surface.c70_revision >= 25) && capability && !strcmp(capability,"json-table-inner-join"))
            return explain_table_join_record(prior,&saved,body,details,reason);
        if ((ctx->input_profile->surface.c70_revision >= 31) && table_diff_id(capability))
            return project_table_diff(ctx,prior,false,details,reason);
        bool algebra=capability && !strcmp(capability,"exact-polynomial-algebra");
        bool analysis=(ctx->input_profile->surface.c70_revision >= 19) && capability && (!strcmp(capability,"exact-finite-distribution") ||
                                                       !strcmp(capability,"exact-linear-system"));
        if (algebra || analysis) {
            MdStatus status=explain_exact_record(ctx,prior,&saved,body,capability,details,reason);
            if (status!=MD_OK || details->quote[0]) return status;
        }
    }
    int knowledge_query = field(&saved,body,"知識照会");
    MdWriter w = {details->quote,0,sizeof(details->quote),true};
    if (json && kind(&saved,blocks,MD_JSON_ARRAY) && children(&saved,blocks) == 1) {
        int block = saved.nodes[blocks].child, value = field(&saved,block,"値");
        const char *capability=identifier_node(&saved,field(&saved,field(&saved,body,"専門能力"),"識別"));
        if ((ctx->input_profile->surface.c70_revision >= 36) && leaf==0 && json_table_query_id(capability) &&
            str_is(&saved,field(&saved,block,"種別"),"JSON") && kind(&saved,value,MD_JSON_OBJECT)) {
            md_write_json(&w,&saved,block);
            finish_chat_history(prior->id,&w,false,details,reason);
            return MD_OK;
        }
        if (str_is(&saved,field(&saved,block,"種別"),"JSON") &&
            object_size(&saved,value,2) && kind(&saved,field(&saved,value,"項目"),MD_JSON_ARRAY) &&
            kind(&saved,field(&saved,value,"未表示あり"),MD_JSON_FALSE)) {
            md_write_json(&w,&saved,block);
            finish_chat_history(prior->id,&w,false,details,reason);
            return MD_OK;
        }
    }
    md_write(&w,json ? "{\"種別\":\"JSON\",\"値\":{\"項目\":[" :
                      "{\"種別\":\"一覧\",\"項目\":[");
    if (kind(&saved,blocks,MD_JSON_ARRAY) && children(&saved,blocks)) {
        int first = saved.nodes[blocks].child;
        for (int node = first; node >= 0; node = saved.nodes[node].next) {
            if (node != first) md_write(&w,",");
            md_write_json(&w,&saved,node);
        }
    } else {
        int type = field(&saved,result,"種別");
        if (str_is(&saved,type,"整数") || str_is(&saved,type,"数量") ||
            str_is(&saved,type,"定義") || str_is(&saved,type,"概念")) {
            md_write(&w,"{\"種別\":\"値\",\"値\":");
            md_write_json(&w,&saved,result);
            if ((ctx->input_profile->core_c50_revision >= 6) && str_is(&saved,type,"定義"))
                write_history_knowledge(&w,&saved,knowledge_query,explain);
            md_write(&w,"}");
        } else {
            int atom = field(&saved,body,"照会命題"), sign = field(&saved,result,"値");
            if (!kind(&saved,atom,MD_JSON_OBJECT) ||
                (!str_is(&saved,sign,"真") && !str_is(&saved,sign,"偽"))) {
                details->quote[0] = '\0';
                *reason = "CHAT_TARGET_UNSUPPORTED";
                return MD_OK;
            }
            md_write(&w,"{\"種別\":\"命題\",\"命題\":");
            md_write_json(&w,&saved,atom);
            md_write(&w,str_is(&saved,sign,"真") ? ",\"支持\":\"支持\"}" : ",\"支持\":\"反証\"}");
        }
    }
    write_history_sources(&w,&saved,knowledge_query);
    if (explain) {
        if (detail) {
            MdStatus status = write_scoped_explanation_basis(&w,ctx,prior,request,&saved,body,selected);
            if (status != MD_OK) return status;
        } else {
            int proof_value = (ctx->input_profile->core_c50_revision >= 30) && str_is(&saved,field(&saved,result,"種別"),"数量") ?
                              field(&saved,result,"値") : result;
            write_arithmetic_proof(&w,prior,&saved,proof_value);
        }
        md_write(&w,",{\"種別\":\"出典\",\"名称\":");
        md_quote_n(&w,selected,strlen(selected));
        md_write(&w,"}");
        int deps = field(&saved,leaf,"依存");
        if (kind(&saved,deps,MD_JSON_ARRAY)) {
            for (int i = saved.nodes[deps].child; i >= 0; i = saved.nodes[i].next) {
                int role = field(&saved,i,"役割"), item = field(&saved,i,"対象ID");
                if (!nonempty_string(&saved,item) || str_is(&saved,role,"原文") ||
                    (detail && str_is(&saved,role,"要求"))) continue;
                md_write(&w,",{\"種別\":\"出典\",\"名称\":");
                md_write_json(&w,&saved,item);
                md_write(&w,"}");
            }
        }
    }
    if (json) {
        md_write(&w,"],\"未表示あり\":false}");
        int source = field(&saved,body,"原文参照"), position = field(&saved,body,"原文位置");
        if (nonempty_string(&saved,source) && kind(&saved,position,MD_JSON_OBJECT)) {
            md_write(&w,",\"資料ID\":");
            md_write_json(&w,&saved,source);
            md_write(&w,",\"原文位置\":");
            md_write_json(&w,&saved,position);
        }
        md_write(&w,"}");
    } else md_write(&w,"]}");
    finish_chat_history(selected,&w,partial_language,details,reason);
    if (detail && details->quote[0]) *reason = "CHAT_EXPLANATION_READY";
    return MD_OK;
}

typedef struct {
    const char *path;
    MdChatSpan span;
    int origin;
} LanguageSourceMap;

typedef struct {
    MdJson saved;
    const char *text, *id, *citation;
    size_t length, begin, end;
    char *result_buffer;
    size_t result_buffer_capacity;
    const MdRecorded *attached_text;
    const MdRecorded *retained_binary;
    const MdRecorded *result_owner;
    MdChatSpan accepted_source_spans[MD_CHAT_RESULT_LIMIT];
    size_t accepted_source_count;
    unsigned confidence;
    bool has_confidence;
    bool literal, derived, prefer_result, allow_partial_result, prefer_source;
    bool partial_result, shared_result, prefer_code;
    const char *result_path;
    const MdJsonNode *result_pointer;
    const MdJson *origin_record;
    int origin_block;
    const LanguageSourceMap *language_sources;
    size_t language_source_count, language_source_index;
} ChatSource;

static int judgment_single_block(const MdJson *decision,int body)
{
    int blocks=field(decision,body,"成果ブロック");
    return kind(decision,blocks,MD_JSON_ARRAY) && children(decision,blocks)==1u ?
           decision->nodes[blocks].child : -1;
}

static bool assign_attached_source(ChatSource *source,const MdRecorded *record,const MdDocumentView *doc)
{
    source->text=document_source_bytes(record,doc,&source->length);
    if (!source->text) return false;
    source->attached_text=record->attachment_kind==MD_ATTACHMENT_TEXT ? record : NULL;
    source->id=record->id;
    source->confidence=doc->confidence;
    source->has_confidence=doc->has_confidence;
    source->begin=0;
    source->end=source->length;
    source->citation=doc->source ? doc->source->text : doc->label->text;
    return true;
}

static bool append_chat_result_value(MdWriter *w,const MdJson *j,int text,size_t *count)
{
    if (!nonempty_string(j,text)) return false;
    if (*count) md_write(w,"\n");
    const char *value=j->nodes[text].text;
    size_t bytes=j->nodes[text].text_len;
    if (memchr(value,'\0',bytes) || bytes>=w->cap-w->len) { w->ok=false; return false; }
    memcpy(w->buf+w->len,value,bytes);
    w->len+=bytes;
    w->buf[w->len]='\0';
    ++*count;
    return w->ok;
}

typedef enum { CHAT_RESULT_TYPED_TEXT, CHAT_RESULT_JSON_TEXT } ChatResultKind;
typedef bool (*ChatResultLeaf)(const MdJson *record,int node,int text,ChatResultKind kind,
                               bool *partial,void *context);

static bool visit_chat_result(const MdJson *j,int node,bool *partial,bool include_semantic_values,
                              ChatResultLeaf visit,void *context)
{
    if (node<0) return false;
    if (kind(j,node,MD_JSON_ARRAY)) {
        for (int child=j->nodes[node].child;child>=0;child=j->nodes[child].next)
            if (!visit_chat_result(j,child,partial,include_semantic_values,visit,context)) return false;
        return true;
    }
    if (!kind(j,node,MD_JSON_OBJECT)) return true;
    int type=field(j,node,"種別");
    if (str_is(j,type,"未変換")) {
        if (partial) *partial=true;
        return true;
    }
    if (str_is(j,type,"部分文") && partial) *partial=true;
    if (str_is(j,type,"文") || str_is(j,type,"部分文") || str_is(j,type,"引用"))
        return visit(j,node,field(j,node,"本文"),CHAT_RESULT_TYPED_TEXT,partial,context);
    if (str_is(j,type,"JSON")) {
        int value=field(j,node,"値");
        if (value<0) return false;
        int text=field(j,value,"訳文");
        if (text<0) text=field(j,value,"本文");
        if (text>=0 && !visit(j,node,text,CHAT_RESULT_JSON_TEXT,partial,context)) return false;
        return visit_chat_result(j,value,partial,include_semantic_values,visit,context);
    }
    int value=field(j,node,"値");
    if (include_semantic_values && kind(j,type,MD_JSON_STRING) && kind(j,value,MD_JSON_STRING)) {
        return visit(j,node,value,CHAT_RESULT_TYPED_TEXT,partial,context);
    }
    for (int child=j->nodes[node].child;child>=0;child=j->nodes[child].next)
        if ((kind(j,child,MD_JSON_ARRAY) || kind(j,child,MD_JSON_OBJECT)) &&
            !visit_chat_result(j,child,partial,include_semantic_values,visit,context)) return false;
    return true;
}

typedef struct { MdWriter *writer; size_t *count; } ChatResultText;

static bool append_chat_result_leaf(const MdJson *j,int node,int text_node,ChatResultKind kind,
                                    bool *partial,void *context)
{
    (void)node;
    (void)kind;
    (void)partial;
    ChatResultText *output=context;
    return append_chat_result_value(output->writer,j,text_node,output->count);
}

static bool append_chat_result_text(MdWriter *w,const MdJson *j,int node,size_t *count,bool *partial,
                                    bool include_semantic_values)
{
    ChatResultText text={w,count};
    return visit_chat_result(j,node,partial,include_semantic_values,append_chat_result_leaf,&text);
}

/* The live session retains presented_wire; after journal replay, wire is the
   original result committed only after rendering succeeded. Never substitute
   a later reevaluation for the content the user actually received. */
static const char *presented_judgment_wire(const MdRecorded *record)
{
    return record->presented_wire ? record->presented_wire : record->wire;
}

static MdStatus materialize_chat_judgment_result(const MdRecorded *owner,const MdJson *record,
                                                  ChatSource *source,DecisionDetails *details,
                                                  bool allow_partial,bool include_semantic_values,
                                                  const char **reason)
{
    int body=field(record,0,"本体"),blocks=field(record,body,"成果ブロック");
    if (blocks<0) blocks=field(record,body,"成果");
    int state_node=field(record,body,"状態");
    const char *state=nonempty_string(record,state_node) ? record->nodes[state_node].text : NULL;
    bool complete=state && !strcmp(state,"回答確定");
    bool partial=str_is(record,field(record,body,"状態"),"部分確定") ||
                 str_is(record,field(record,body,"状態"),"保留") ||
                 str_is(record,field(record,body,"採否"),"保留") ||
                 kind(record,field(record,body,"元成果未完了"),MD_JSON_TRUE);
    if (!complete && !allow_partial) {
        *reason="CHAT_TARGET_PARTIAL";
        return MD_OK;
    }
    if (!source->result_buffer || source->result_buffer_capacity<2u ||
        (!kind(record,blocks,MD_JSON_ARRAY) && !kind(record,blocks,MD_JSON_OBJECT))) {
        *reason="CHAT_TARGET_UNSUPPORTED";
        return MD_OK;
    }
    MdWriter text={source->result_buffer,0,source->result_buffer_capacity,true};
    size_t count=0;
    if (!append_chat_result_text(&text,record,blocks,&count,&partial,include_semantic_values) ||
        !text.ok || !count) {
        *reason=text.ok ? "CHAT_TARGET_UNSUPPORTED" : "CHAT_RESOURCE_LIMIT";
        return MD_OK;
    }
    if (!complete && !partial) {
        *reason="CHAT_TARGET_PARTIAL";
        return MD_OK;
    }
    use_judgment(details,owner->id);
    source->text=text.buf;
    source->id=owner->id;
    source->length=source->end=text.len;
    source->begin=0;
    source->derived=true;
    source->partial_result=partial;
    return MD_OK;
}

static bool append_chat_source_span(ChatSource *source,size_t begin,size_t end)
{
    if (begin>=end || end>source->length) return false;
    if (source->accepted_source_count) {
        MdChatSpan *last=&source->accepted_source_spans[source->accepted_source_count-1u];
        if (begin<last->begin) return false;
        if (begin<=last->end) {
            if (end>last->end) last->end=end;
            return true;
        }
    }
    if (source->accepted_source_count==MD_CHAT_RESULT_LIMIT) return false;
    source->accepted_source_spans[source->accepted_source_count++]=(MdChatSpan){begin,end};
    return true;
}

static bool append_chat_source_positions(ChatSource *source,const MdJson *j,int array)
{
    if (!kind(j,array,MD_JSON_ARRAY)) return false;
    int child=j->nodes[array].child;
    size_t pairs=0;
    while (child>=0) {
        int end_node=j->nodes[child].next;
        size_t begin,end;
        if (end_node<0 || ++pairs>MD_CHAT_RESULT_LIMIT ||
            !nonnegative_index(j,child,source->length,&begin) ||
            !nonnegative_index(j,end_node,source->length,&end) || begin>=end ||
            ((unsigned char)source->text[begin]&0xc0u)==0x80u ||
            (end<source->length && ((unsigned char)source->text[end]&0xc0u)==0x80u) ||
            !append_chat_source_span(source,begin,end)) return false;
        child=j->nodes[end_node].next;
    }
    return pairs!=0;
}

typedef struct { ChatSource *source; } ChatSourceSpanContext;

static bool collect_chat_source_leaf(const MdJson *j,int node,int text_node,ChatResultKind kind,
                                     bool *partial,void *context)
{
    (void)text_node;
    (void)partial;
    if (kind==CHAT_RESULT_JSON_TEXT) return true;
    ChatSourceSpanContext *span=context;
    int id=field(j,node,"資料ID"), position=field(j,node,"原文位置");
    int positions=field(j,node,"原文位置列");
    if (position>=0 && positions>=0) return false;
    if (!nonempty_string(j,id) || strcmp(j->nodes[id].text,span->source->id)) return false;
    if (positions>=0) return append_chat_source_positions(span->source,j,positions);
    size_t begin,end;
    return span_value(j,position,span->source->text,span->source->length,&begin,&end) &&
           append_chat_source_span(span->source,begin,end);
}

static bool collect_chat_source_spans(ChatSource *source,const MdJson *record,int node,bool *partial)
{
    ChatSourceSpanContext context={source};
    return visit_chat_result(record,node,partial,false,collect_chat_source_leaf,&context);
}

typedef struct { const char **id; } ChatSourceIdContext;

static bool collect_chat_source_id(const MdJson *j,int node,int text_node,ChatResultKind kind,
                                   bool *partial,void *context)
{
    (void)text_node;
    (void)partial;
    if (kind==CHAT_RESULT_JSON_TEXT) return true;
    ChatSourceIdContext *source=context;
    int id=field(j,node,"資料ID");
    if (!nonempty_string(j,id)) return false;
    const char *found=j->nodes[id].text;
    if (*source->id && strcmp(*source->id,found)) return false;
    *source->id=found;
    return true;
}

static bool chat_result_source_id(const MdJson *record,int node,const char **id)
{
    ChatSourceIdContext context={id};
    return visit_chat_result(record,node,NULL,false,collect_chat_source_id,&context);
}

static bool assign_original_chat_source_wire(const RequestContext *ctx,const char *wire,
                                             const char *wanted,ChatSource *source)
{
    if (!wire || !md_json_parse(&source->saved,wire,strlen(wire))) return false;
    MdJson *candidate=&source->saved;
    int id=field(candidate,0,"識別");
    if (!nonempty_string(candidate,id) ||
        !header(candidate,"原文",candidate->nodes[id].text,ctx->scope) ||
        strcmp(candidate->nodes[id].text,wanted)) return false;
    int text=field(candidate,field(candidate,0,"本体"),"原文");
    if (!nonempty_string(candidate,text)) return false;
    source->id=candidate->nodes[id].text;
    source->text=candidate->nodes[text].text;
    source->length=source->end=candidate->nodes[text].text_len;
    source->begin=0;
    return true;
}

static bool assign_original_chat_source(const RequestContext *ctx,const MdRecorded *prior,
                                        const char *wanted,ChatSource *source)
{
    if (prior && assign_original_chat_source_wire(ctx,prior->origin_wire,wanted,source)) return true;

    size_t visible=visible_history(ctx,wanted);
    for (size_t i=visible;i>0;--i) {
        const MdRecorded *record=&ctx->records[i-1u];
        if (record==prior || !record->origin_wire) continue;
        if (assign_original_chat_source_wire(ctx,record->origin_wire,wanted,source)) return true;
    }
    return false;
}

static bool reusable_evidence_fresh(const RequestContext *ctx,const MdJson *saved)
{
    int body=field(saved,0,"本体");
    if (!str_is(saved,field(saved,body,"情報源区分"),"外部取得")) return true;
    int receipt=field(saved,body,"取得"), stamp=field(saved,receipt,"取得時点");
    return ctx->reference_time && nonempty_string(saved,stamp) &&
           md_web_fresh(saved->nodes[stamp].text,ctx->reference_time,
                        MD_WEB_DEFAULT_FRESHNESS_SECONDS);
}

static MdStatus chat_judgment_source(const RequestContext *ctx,const MdRecorded *owner,
                                     ChatSource *source,DecisionDetails *details,const char **reason)
{
    const char *wire=presented_judgment_wire(owner);
    MdJson prior;
    if (!wire || !md_json_parse(&prior,wire,strlen(wire)) ||
        !header(&prior,"判断",owner->id,ctx->scope)) return MD_ERROR;
    int body=field(&prior,0,"本体"), blocks=field(&prior,body,"成果ブロック");
    const char *source_id=NULL;
    if (!kind(&prior,blocks,MD_JSON_ARRAY) || !chat_result_source_id(&prior,blocks,&source_id) || !source_id) {
        *reason = "CHAT_TARGET_UNSUPPORTED";
        return MD_OK;
    }

    source->result_owner=owner;
    const MdRecorded *judgment=latest_judgment(ctx,source_id);
    if (judgment && judgment->kind==MD_SAVE_JUDGMENT) {
        if (judgment==owner) {
            *reason="CHAT_TARGET_UNSUPPORTED";
            return MD_OK;
        }
        const char *result_wire=presented_judgment_wire(judgment);
        MdJson result;
        if (!result_wire || !md_json_parse(&result,result_wire,strlen(result_wire)) ||
            !header(&result,"判断",source_id,ctx->scope)) return MD_ERROR;
        MdStatus materialized=materialize_chat_judgment_result(judgment,&result,source,details,true,false,reason);
        if (materialized!=MD_OK || !source->text) return materialized;
        if (source->partial_result) {
            details->partial_selection=true;
            details->source_incomplete=true;
        }
    } else {
        const MdRecorded *selected=NULL;
        MdDocumentView doc={0};
        MdStatus status=find_document(ctx,source_id,&source->saved,&doc,&selected);
        if (status!=MD_OK) return status;
        if (selected) {
            if (!selected->active) {
                *reason = "DOCUMENT_NOT_AVAILABLE";
                return MD_OK;
            }
            details->document_id=selected->id;
            if (!assign_attached_source(source,selected,&doc)) return MD_ERROR;
        } else if (!assign_original_chat_source(ctx,owner,source_id,source)) {
            *reason = "CHAT_TARGET_UNSUPPORTED";
            return MD_OK;
        }
    }

    bool partial=source->partial_result || str_is(&prior,field(&prior,body,"状態"),"部分確定") ||
                 kind(&prior,field(&prior,body,"元成果未完了"),MD_JSON_TRUE);
    if (!collect_chat_source_spans(source,&prior,blocks,&partial) || !source->accepted_source_count) {
        *reason = "CHAT_TARGET_UNSUPPORTED";
        return MD_OK;
    }
    source->begin=source->accepted_source_spans[0].begin;
    source->end=source->accepted_source_spans[source->accepted_source_count-1u].end;
    source->partial_result=partial;
    return MD_OK;
}

typedef struct {
    const MdRecorded *record;
    char origin_id[MD_ID_LIMIT+1], statement[801];
    size_t begin,end;
    unsigned specificity;
    bool negative, ambiguous;
} DialogueSelection;

static bool dialogue_name_matches(const char *label,size_t size,const char *needle,size_t n);

static MdStatus select_dialogue_topic(const RequestContext *ctx,const char *query,size_t query_bytes,
                                      DialogueSelection *selection,const char **reason)
{
    if (!selection || !reason || !query || !query_bytes) return MD_REJECTED;
    *selection=(DialogueSelection){0};
    *reason=NULL;
    MdJson judgment,origin,request;
    for (size_t i=chat_judgment_horizon(ctx,NULL);i>0;--i) {
        const MdRecorded *entry=&ctx->records[i-1u];
        if (entry->topic_break) break;
        if (entry->kind!=MD_SAVE_JUDGMENT || entry->cancelled || !entry->active ||
            !entry->origin_wire || !entry->request_wire) continue;
        const char *wire=md_record_wire(entry);
        if (!wire || !md_json_parse(&judgment,wire,strlen(wire)) ||
            !header(&judgment,"判断",entry->id,ctx->scope)) return MD_ERROR;
        int body=field(&judgment,0,"本体"),why=field(&judgment,body,"理由");
        if (!str_is(&judgment,field(&judgment,body,"状態"),"回答確定") ||
            (!str_is(&judgment,why,"DIALOGUE_ACTIVITY_RECORDED") &&
             !str_is(&judgment,why,"DIALOGUE_TOPIC_OPENED") &&
             !str_is(&judgment,why,"DIALOGUE_ADVICE_OPENED"))) continue;
        if (!md_json_parse(&origin,entry->origin_wire,strlen(entry->origin_wire))) return MD_ERROR;
        int raw=field(&origin,field(&origin,0,"本体"),"原文"),origin_node=field(&origin,0,"識別");
        if (!nonempty_string(&origin,raw) || !nonempty_string(&origin,origin_node) ||
            origin.nodes[origin_node].text_len>MD_ID_LIMIT ||
            !header(&origin,"原文",origin.nodes[origin_node].text,ctx->scope)) return MD_ERROR;
        if (!str_is(&origin,field(&origin,field(&origin,0,"本体"),"入力種別"),"自然文")) continue;
        if (!md_json_parse(&request,entry->request_wire,strlen(entry->request_wire))) return MD_ERROR;
        int op=field(&request,field(&request,0,"本体"),"操作");
        int topic=field(&request,op,"話題位置");
        bool titled=topic>=0;
        if (!titled) topic=field(&request,op,"焦点位置");
        const char *original=origin.nodes[raw].text;
        size_t original_bytes=origin.nodes[raw].text_len,a,b,first,last;
        if (!span_value(&request,topic,original,original_bytes,&a,&b)) return MD_ERROR;
        if (titled) { first=a; last=b; }
        else if (!span_value(&request,field(&request,op,"発話位置"),original,original_bytes,&first,&last))
            return MD_ERROR;
        if (last-first>=sizeof selection->statement) continue;
        int blocks=field(&judgment,body,"成果ブロック");
        int block=kind(&judgment,blocks,MD_JSON_ARRAY) ? judgment.nodes[blocks].child : -1;
        int discourse=field(&judgment,block,"会話記述");
        int roles=field(&judgment,discourse,"意味役割");
        bool role_match=false;
        if (roles>=0) {
            if (!kind(&judgment,roles,MD_JSON_ARRAY)) return MD_ERROR;
            for (int item=judgment.nodes[roles].child;item>=0;item=judgment.nodes[item].next) {
                int value=field(&judgment,item,"値");
                if (!object_size(&judgment,item,3u) || !nonempty_string(&judgment,field(&judgment,item,"役割")) ||
                    !nonempty_string(&judgment,value)) return MD_ERROR;
                const MdJsonNode *name=&judgment.nodes[value];
                if (dialogue_name_matches(query,query_bytes,name->text,name->text_len) ||
                    dialogue_name_matches(name->text,name->text_len,query,query_bytes)) role_match=true;
            }
        }
        bool topic_match=dialogue_name_matches(query,query_bytes,original+a,b-a) ||
                         dialogue_name_matches(original+a,b-a,query,query_bytes);
        bool statement_match=!titled &&
            (dialogue_name_matches(query,query_bytes,original+first,last-first) ||
             dialogue_name_matches(original+first,last-first,query,query_bytes));
        unsigned specificity=statement_match ? 3u : role_match ? 2u : topic_match ? 1u : 0u;
        if (!specificity || (selection->record && specificity<selection->specificity)) continue;
        if (selection->record && specificity==selection->specificity) {
            selection->ambiguous=true;
            continue;
        }
        selection->record=entry;
        selection->begin=first; selection->end=last;
        selection->specificity=specificity;
        selection->ambiguous=false;
        memcpy(selection->statement,original+first,last-first);
        selection->statement[last-first]='\0';
        memcpy(selection->origin_id,origin.nodes[origin_node].text,origin.nodes[origin_node].text_len+1u);
        selection->negative=kind(&request,field(&request,op,"否定"),MD_JSON_TRUE);
    }
    if (selection->ambiguous) *reason="DIALOGUE_TOPIC_AMBIGUOUS";
    else if (!selection->record) *reason="DIALOGUE_TOPIC_NOT_FOUND";
    return MD_OK;
}

static MdStatus chat_dialogue_source(const RequestContext *ctx,const MdJson *j,int target,
                                     ChatSource *source,DecisionDetails *details,const char **reason)
{
    size_t query_begin,query_end;
    if ((ctx->input_profile->surface.c70_revision < 7) || source->prefer_code ||
        !object_size(j,target,2) ||
        !span_value(j,field(j,target,"原文位置"),ctx->source,ctx->source_len,&query_begin,&query_end) ||
        query_begin<ctx->begin || query_end>ctx->end) return MD_REJECTED;
    DialogueSelection selected;
    MdStatus status=select_dialogue_topic(ctx,ctx->source+query_begin,query_end-query_begin,&selected,reason);
    if (status!=MD_OK || *reason) return status;
    if (!assign_original_chat_source(ctx,selected.record,selected.origin_id,source) ||
        selected.begin>=selected.end || selected.end>source->length) {
        *reason="CHAT_TARGET_UNSUPPORTED";
        return MD_OK;
    }
    source->begin=selected.begin; source->end=selected.end;
    source->literal=true; source->derived=true; source->result_owner=selected.record;
    source->accepted_source_spans[0]=(MdChatSpan){selected.begin,selected.end};
    source->accepted_source_count=1;
    use_judgment(details,selected.record->id);
    return MD_OK;
}

static MdStatus chat_source(const RequestContext *ctx, const MdJson *j, int target,
                             ChatSource *source, DecisionDetails *d, const char **reason) {
    int kind_node = field(j,target,"種別"), id_node = field(j,target,"識別");
    int expected_node = field(j,target,"成果操作");
    bool literal = str_is(j,kind_node,"原文");
    bool document = str_is(j,kind_node,"資料");
    bool judgment = str_is(j,kind_node,"判断");
    if (str_is(j,kind_node,"話題")) return chat_dialogue_source(ctx,j,target,source,d,reason);
    bool implicit = str_is(j,kind_node,"未確定") && ctx->bound_id;
    if (literal) {
        size_t begin, end;
        if (!object_size(j,target,2) ||
            !span_value(j,field(j,target,"原文位置"),ctx->source,ctx->source_len,&begin,&end) ||
            begin < ctx->begin || end > ctx->end) return MD_REJECTED;
        source->text = ctx->source;
        source->id = ctx->oid;
        source->length = ctx->source_len;
        source->begin = begin;
        source->end = end;
        source->literal = true;
        return MD_OK;
    }
    if (implicit) {
        document = ctx->bound_document;
        judgment = !document;
    }
    if (!(document || judgment)) {
        *reason = "CHAT_TARGET_MISSING";
        return MD_OK;
    }
    if (!object_size(j,target,1u+(id_node >= 0 ? 1u : 0u)+(expected_node >= 0 ? 1u : 0u)) ||
        (expected_node >= 0 && (id_node >= 0 || !nonempty_string(j,expected_node))) ||
        (id_node >= 0 && (!nonempty_string(j,id_node) ||
         !md_identifier(j->nodes[id_node].text,j->nodes[id_node].text_len)))) return MD_REJECTED;
    const char *id = id_node >= 0 ? j->nodes[id_node].text : NULL;
    if (ctx->bound_id && document == ctx->bound_document && expected_node < 0 &&
        (!id || (ctx->replacement_from && !strcmp(id,ctx->replacement_from)))) id = ctx->bound_id;
    if (judgment) {
        if (expected_node < 0) id = chat_recheck_target(ctx,id,d);
        bool known = expected_node < 0 && preserve_chat_dependency(ctx,id,d);
        const MdRecorded *prior = expected_node >= 0 ?
                                  latest_typed_result(ctx,"会話",j->nodes[expected_node].text) :
                                  source->prefer_code && (ctx->input_profile->surface.c70_revision >= 3) && !id ?
                                  latest_typed_result(ctx,NULL,"関数生成") : latest_judgment(ctx,id);
        if ((ctx->input_profile->surface.c70_revision >= 6) && source->prefer_code && !id) {
            const MdRecorded *fixed=latest_typed_result(ctx,NULL,"関数修正");
            if (fixed && (!prior || fixed>prior)) prior=fixed;
        }
        if (!prior) { *reason = known ? "CHAT_TARGET_PARTIAL" : "CHAT_TARGET_MISSING"; return MD_OK; }
        if (source->prefer_source) {
            use_judgment(d,prior->id);
            return chat_judgment_source(ctx,prior,source,d,reason);
        }
        if (source->prefer_result || source->prefer_code) {
            const char *wire = source->prefer_result ? presented_judgment_wire(prior) : md_record_wire(prior);
            MdJson *record = &source->saved;
            if (!md_json_parse(record,wire,strlen(wire)) || !header(record,"判断",prior->id,ctx->scope))
                return MD_ERROR;
            int body = field(record,0,"本体"), blocks = field(record,body,"成果ブロック");
            if (source->prefer_result) {
                MdStatus materialized=materialize_chat_judgment_result(prior,record,source,d,
                                                                        source->allow_partial_result,
                                                                        ctx->input_profile->surface.c70_revision >= 139,reason);
                if (materialized!=MD_OK || !source->text) return materialized;
                source->result_owner=prior;
                if (source->partial_result) {
                    d->partial_selection=true;
                    d->source_incomplete=true;
                }
                return MD_OK;
            }
            bool complete = str_is(record,field(record,body,"状態"),"回答確定");
            if (!complete) {
                *reason = "CHAT_TARGET_PARTIAL";
                return MD_OK;
            }
            int block = kind(record,blocks,MD_JSON_ARRAY) && children(record,blocks) == 1 ?
                        record->nodes[blocks].child : -1;
            int list = field(record,block,"項目");
            if (str_is(record,field(record,block,"種別"),"一覧") &&
                kind(record,list,MD_JSON_ARRAY) && children(record,list) == 1)
                block = record->nodes[list].child;
            int type = field(record,block,"種別"), text = field(record,block,"本文");
            if (source->prefer_code) {
                int capability = field(record,body,"専門能力");
                int value = field(record,block,"値");
                int code_kind=field(record,capability,"識別");
                text = (str_is(record,code_kind,"finite-function-generation") ||
                        ((ctx->input_profile->surface.c70_revision >= 6) && str_is(record,code_kind,"finite-function-boundary-repair"))) &&
                       str_is(record,type,"JSON") ? field(record,field(record,value,"結果"),"コード") : -1;
            } else if (!str_is(record,type,"文") && !str_is(record,type,"引用")) {
                text = -1;
            }
            if (!nonempty_string(record,text)) {
                *reason = "CHAT_TARGET_UNSUPPORTED";
                return MD_OK;
            }
            use_judgment(d,prior->id);
            source->text = record->nodes[text].text;
            source->id = prior->id;
            source->length = source->end = record->nodes[text].text_len;
            source->derived = true;
            return MD_OK;
        }
        id = history_document(ctx,prior);
        if (!id) { *reason = "CHAT_TARGET_MISSING"; return MD_OK; }
        use_judgment(d,prior->id);
    }
    const MdRecorded *selected = NULL;
    MdDocumentView doc = {0};
    MdStatus status = find_document(ctx,id,&source->saved,&doc,&selected);
    if (status != MD_OK) return status;
    if (!selected || !selected->active) {
        *reason = "DOCUMENT_NOT_AVAILABLE";
        return MD_OK;
    }
    d->document_id = selected->id;
    return assign_attached_source(source,selected,&doc) ? MD_OK : MD_ERROR;
}

static MdStatus analysis_json_source(const RequestContext *ctx,const MdJson *request,int reference,
                                     DecisionDetails *details,ChatSource *source,
                                     MdJson *data,int *root,MdJsonSpan *positions,const char **reason)
{
    int source_type=field(request,reference,"種別");
    if (str_is(request,source_type,"JSON")) {
        int value=field(request,reference,"値");
        if (!object_size(request,reference,2u) || !kind(request,value,MD_JSON_OBJECT)) return MD_REJECTED;
        *data=*request;
        *root=value;
        source->text=ctx->source;
        source->id=ctx->oid;
        source->length=ctx->source_len;
        source->begin=ctx->begin;
        source->end=ctx->end;
        source->literal=true;
        return MD_OK;
    }
    int pointer=field(request,reference,"ポインター");
    if (pointer<0 || ctx->input_profile->surface.c70_revision < 119) {
        MdStatus status=chat_source(ctx,request,reference,source,details,reason);
        if (status!=MD_OK || !source->text) return status;
        if (md_json_parse_document(data,source->text+source->begin,source->end-source->begin,positions)) {
            *root=0;
        } else {
            source->text=NULL;
            *reason="JSON_SOURCE_INVALID";
        }
        return MD_OK;
    }
    int type=field(request,reference,"種別"), id=field(request,reference,"識別");
    const char *wanted=identifier_node(request,id);
    if (!kind(request,pointer,MD_JSON_STRING) || request->nodes[pointer].text_len>256u ||
        (id>=0 && !wanted) || !object_size(request,reference,2u+(size_t)(id>=0))) return MD_REJECTED;
    if (id<0 && str_is(request,type,"未確定")) {
        *reason="CHAT_TARGET_MISSING";
        return MD_OK;
    }
    if (!str_is(request,type,"判断")) return MD_REJECTED;
    if (!ctx->bound_document && ctx->bound_id &&
        (!wanted || (ctx->replacement_from && !strcmp(wanted,ctx->replacement_from))))
        wanted=ctx->bound_id;
    wanted=chat_recheck_target(ctx,wanted,details);
    bool known=preserve_chat_dependency(ctx,wanted,details);
    const MdRecorded *prior=explanation_record(ctx,wanted);
    if (!prior) {
        *reason=known ? "CHAT_TARGET_PARTIAL" : "CHAT_TARGET_MISSING";
        return MD_OK;
    }
    const char *wire=md_record_wire(prior);
    size_t length=wire ? strlen(wire) : 0u;
    MdJsonSpan source_positions[MD_JSON_NODES];
    if (!positions) positions=source_positions;
    if (!wire || !md_json_parse_document(data,wire,length,positions) ||
        !header(data,"判断",prior->id,ctx->scope)) return MD_ERROR;
    int leaf=explanation_leaf(ctx,data,wanted,details);
    int body=field(data,leaf,"本体"), block=judgment_single_block(data,body);
    if (!str_is(data,field(data,body,"状態"),"回答確定") ||
        !str_is(data,field(data,body,"採否"),"採用")) {
        *reason="CHAT_TARGET_PARTIAL";
        return MD_OK;
    }
    int value=field(data,block,"値");
    const char *used=identifier_node(data,field(data,leaf,"識別"));
    if (!used) return MD_ERROR;
    memcpy(details->selected_judgment_id,used,strlen(used)+1u);
    use_judgment(details,details->selected_judgment_id);
    if (!str_is(data,field(data,block,"種別"),"JSON") || value<0) {
        *reason="CHAT_TARGET_UNSUPPORTED";
        return MD_OK;
    }
    const MdJsonNode *path=&request->nodes[pointer];
    MdJsonPointerStatus selected=md_json_pointer_at(data,value,path->text,path->text_len,root);
    if (selected!=MD_POINTER_OK) {
        *reason=selected==MD_POINTER_INVALID ? "JSON_POINTER_INVALID" : "JSON_POINTER_NOT_FOUND";
        return MD_OK;
    }
    source->id=used;
    source->result_pointer=path;
    source->text=wire;
    source->length=length;
    source->begin=positions[*root].begin;
    source->end=positions[*root].end;
    source->derived=true;
    return MD_OK;
}

static MdStatus attached_records(const RequestContext *ctx,bool tables,
                                 const MdRecorded *records[DOCUMENT_COLLECTION_LIMIT],
                                 size_t *count,const char **reason)
{
    *count=0;
    *reason=NULL;
    for (const CompoundDocumentScope *scope=ctx->compound_documents;scope;scope=scope->parent)
        for (size_t at=0;at<scope->count;++at) {
            const MdRecorded *r=scope->records[at];
            if (!r || !r->active || r->cancelled || r->kind!=MD_SAVE_EVIDENCE || !r->wire) continue;
            bool duplicate=false;
            for (size_t i=0;i<*count;++i) if (!strcmp(records[i]->id,r->id)) duplicate=true;
            if (duplicate) continue;
            MdJson doc;
            if (!md_json_parse(&doc,r->wire,strlen(r->wire)) || !header(&doc,"根拠",r->id,ctx->scope))
                return MD_ERROR;
            int body=field(&doc,0,"本体");
            if (!str_is(&doc,field(&doc,body,"情報源区分"),"資料入力")) continue;
            MdDocumentView view;
            if (!md_document_read(&doc,&view)) return MD_ERROR;
            if (tables) {
                bool xlsx=str_is(&doc,field(&doc,view.projection,"形式"),"XLSX");
                if (!xlsx && (view.projection>=0 || !md_document_csv_name(view.label->text))) continue;
            }
            if (*count==DOCUMENT_COLLECTION_LIMIT) {
                *count=0;
                *reason="SPECIALIZED_RESOURCE_LIMIT";
                return MD_OK;
            }
            records[(*count)++]=r;
        }
    size_t visible=ctx->count<ctx->turn ? ctx->count : ctx->turn-1u;
    for (size_t i=visible;i>0;--i) {
        const MdRecorded *r=&ctx->records[i-1u];
        if (r->topic_break) break;
        if (!r->active || r->kind!=MD_SAVE_EVIDENCE || !r->wire) continue;
        bool duplicate=false;
        for (size_t k=0;k<*count;++k) if (!strcmp(records[k]->id,r->id)) duplicate=true;
        if (duplicate) continue;
        MdJson doc;
        if (!md_json_parse(&doc,r->wire,strlen(r->wire)) || !header(&doc,"根拠",r->id,ctx->scope))
            return MD_ERROR;
        int body=field(&doc,0,"本体");
        if (!str_is(&doc,field(&doc,body,"情報源区分"),"資料入力")) continue;
        MdDocumentView view;
        if (!md_document_read(&doc,&view)) return MD_ERROR;
        if (tables) {
            bool xlsx=str_is(&doc,field(&doc,view.projection,"形式"),"XLSX");
            if (!xlsx && (view.projection>=0 || !md_document_csv_name(view.label->text))) continue;
        }
        if (*count==DOCUMENT_COLLECTION_LIMIT) {
            *count=0;
            *reason="SPECIALIZED_RESOURCE_LIMIT";
            return MD_OK;
        }
        records[(*count)++]=r;
    }
    if (!*count) *reason="DOCUMENT_NOT_AVAILABLE";
    return MD_OK;
}

static bool read_attached_source(const RequestContext *ctx,const MdRecorded *record,ChatSource *source)
{
    MdDocumentView doc;
    if (!md_json_parse(&source->saved,record->wire,strlen(record->wire)) ||
        !header(&source->saved,"根拠",record->id,ctx->scope) || !md_document_read(&source->saved,&doc))
        return false;
    return assign_attached_source(source,record,&doc);
}

static const char *match_source_quantity(MdKnowledge *knowledge, const ChatSource *source, const char *raw, size_t length,
                                         size_t *begin, size_t *end)
{
    bool matched = false;
    for (size_t i = source->begin; i < source->end && length <= source->end-i; ++i) {
        if (memcmp(source->text+i,raw,length) ||
            !md_meaning_source_quantity_start(source->text,source->begin,i) ||
            !md_meaning_source_quantity_end(knowledge,source->text,i+length,source->end)) continue;
        if (matched) return "CONVERSION_SOURCE_AMBIGUOUS";
        matched = true;
        *begin = i;
        *end = i+length;
    }
    return matched ? NULL : "CONVERSION_SOURCE_NOT_FOUND";
}

static bool source_ascii_letter(uint32_t cp)
{
    return (cp>='a' && cp<='z') || (cp>='A' && cp<='Z');
}

static bool source_ascii_digit(uint32_t cp)
{
    return cp>='0' && cp<='9';
}

static size_t source_clause_break(const char *text,size_t at,size_t end)
{
    if (at>=end) return 0;
    if (text[at]=='\r' || text[at]=='\n' || text[at]=='!' || text[at]=='?' || text[at]==';')
        return 1u;
    if (text[at]=='.')
        return at+1u==end || text[at+1u]==' ' || text[at+1u]=='\t' ||
               text[at+1u]=='\r' || text[at+1u]=='\n' ? 1u : 0u;
    static const char *const delimiters[]={"。","！","？","；"};
    for (size_t i=0;i<sizeof delimiters/sizeof *delimiters;++i) {
        size_t n=strlen(delimiters[i]);
        if (n<=end-at && !memcmp(text+at,delimiters[i],n)) return n;
    }
    return 0;
}

static bool source_clause_has_selector(const char *text,size_t begin,size_t end,
                                       const char *selector,size_t selector_length)
{
    if (!text || !selector || !selector_length || selector_length>256u) return false;
    if (selector_length>end-begin) return false;
    for (size_t at=begin;at+selector_length<=end;++at) {
        bool equal=true;
        for (size_t k=0;k<selector_length;++k) {
            unsigned char a=(unsigned char)text[at+k],b=(unsigned char)selector[k];
            if (a>='A' && a<='Z') a=(unsigned char)(a+('a'-'A'));
            if (b>='A' && b<='Z') b=(unsigned char)(b+('a'-'A'));
            if (a!=b) { equal=false;break; }
        }
        if (!equal) continue;
        bool ascii_start=(unsigned char)selector[0]<0x80u &&
                         (source_ascii_letter((unsigned char)selector[0]) ||
                          source_ascii_digit((unsigned char)selector[0]));
        size_t selector_end=at+selector_length;
        bool ascii_end=(unsigned char)selector[selector_length-1u]<0x80u &&
                       (source_ascii_letter((unsigned char)selector[selector_length-1u]) ||
                        source_ascii_digit((unsigned char)selector[selector_length-1u]));
        if (ascii_start && at>begin &&
            (source_ascii_letter((unsigned char)text[at-1u]) ||
             source_ascii_digit((unsigned char)text[at-1u]))) continue;
        if (ascii_end && selector_end<end &&
            (source_ascii_letter((unsigned char)text[selector_end]) ||
             source_ascii_digit((unsigned char)text[selector_end]))) continue;
        return true;
    }
    return false;
}

static const char *select_source_quantity(MdKnowledge *knowledge,const ChatSource *source,
                                         const char *selector,size_t selector_length,
                                         char amount[192],char from[64],size_t *begin,size_t *end)
{
    bool matched=false;
    size_t clause_begin=source->begin;
    while (clause_begin<source->end) {
        size_t clause_end=clause_begin,delimiter=0;
        while (clause_end<source->end && !(delimiter=source_clause_break(source->text,clause_end,source->end)))
            ++clause_end;
        if (source_clause_has_selector(source->text,clause_begin,clause_end,selector,selector_length)) {
            for (size_t at=clause_begin;at<clause_end;) {
                char number[192];size_t number_bytes=0;
                if (!md_surface_number_prefix(source->text+at,clause_end-at,&number_bytes,number) ||
                    !md_meaning_source_quantity_start(source->text,source->begin,at)) {
                    ++at;
                    continue;
                }
                size_t number_end=at+number_bytes,unit_begin=number_end;
                while (unit_begin<clause_end &&
                       (source->text[unit_begin]==' ' || source->text[unit_begin]=='\t')) ++unit_begin;
                size_t scan=unit_begin,best_end=0;
                char best_unit[64]={0};
                bool separated=false;
                while (scan<clause_end && scan-unit_begin<64u) {
                    unsigned char c=(unsigned char)source->text[scan];
                    if (c==' ' || c=='\t') {
                        if (scan==unit_begin || separated) break;
                        separated=true;
                        ++scan;
                        continue;
                    }
                    if (!md_meaning_measure_unit_character(c)) break;
                    separated=false;
                    ++scan;
                    char normalized[64];
                    if (md_knowledge_unit(knowledge,source->text+unit_begin,scan-unit_begin,normalized) &&
                        md_meaning_source_quantity_end(knowledge,source->text,scan,source->end)) {
                        best_end=scan;
                        memcpy(best_unit,normalized,strlen(normalized)+1u);
                    }
                }
                if (best_end) {
                    if (matched) return "CONVERSION_SOURCE_AMBIGUOUS";
                    memcpy(amount,number,strlen(number)+1u);
                    memcpy(from,best_unit,strlen(best_unit)+1u);
                    *begin=at;
                    *end=best_end;
                    matched=true;
                }
                at=number_end;
            }
        }
        if (!delimiter) break;
        clause_begin=clause_end+delimiter;
    }
    return matched ? NULL : "CONVERSION_SOURCE_NOT_FOUND";
}

static MdStatus evaluate_unit_conversion(const RequestContext *ctx, const MdJson *j, int op,
                                         DecisionDetails *details, MdMathResult *result,
                                         const char **reason)
{
    int document = field(j,op,"参照"), selector=field(j,op,"数量条件位置");
    bool source_quantity=selector>=0;
    bool source_judgment=document>=0 && str_is(j,field(j,document,"種別"),"判断") &&
                         selector<0 && field(j,op,"数値位置")<0;
    size_t begin[3], end[3];
    if (source_judgment) {
        if (!object_size(j,op,3u) || !object_size(j,document,1u) ||
            !span_value(j,field(j,op,"換算先位置"),ctx->source,ctx->source_len,&begin[1],&end[1]) ||
            begin[1]<ctx->begin || end[1]>ctx->end) return MD_REJECTED;
        if (!ctx->prior_judgment) {
            *reason="CONVERSION_SOURCE_NOT_FOUND";
            return MD_OK;
        }
    } else if (source_quantity) {
        if (document<0 || !object_size(j,op,4u) ||
            !span_value(j,selector,ctx->source,ctx->source_len,&begin[0],&end[0]) ||
            !span_value(j,field(j,op,"換算先位置"),ctx->source,ctx->source_len,&begin[1],&end[1]) ||
            begin[0]<ctx->begin || end[0]>ctx->end || begin[0]==end[0] ||
            begin[1]<ctx->begin || end[1]>ctx->end || begin[1]==end[1]) return MD_REJECTED;
    } else {
        const char *const fields[]={"数値位置","元単位位置","換算先位置"};
        if (!object_size(j,op,document<0 ? 4u : 5u)) return MD_REJECTED;
        for (size_t i=0;i<sizeof fields/sizeof *fields;++i)
            if (!span_value(j,field(j,op,fields[i]),ctx->source,ctx->source_len,&begin[i],&end[i]) ||
                begin[i]<ctx->begin || end[i]>ctx->end || begin[i]==end[i]) return MD_REJECTED;
        for (size_t i=0;i<sizeof fields/sizeof *fields;++i)
            for (size_t previous=0;previous<i;++previous)
                if (begin[i]<end[previous] && begin[previous]<end[i]) return MD_REJECTED;
    }
    char amount_text[192], amount_wire[256], from[64], to[64];
    MdJson amount={0};
    int amount_value=0;
    if (!ctx->knowledge) {
        *reason = "KNOWLEDGE_NOT_CONFIGURED";
        return MD_OK;
    }
    ChatSource source = {0};
    size_t cited_begin = 0, cited_end = 0;
    const char *prior_id=NULL;
    if (source_judgment) {
        if (!md_json_parse(&amount,ctx->prior_judgment,strlen(ctx->prior_judgment))) {
            *reason="CONVERSION_SOURCE_INVALID";
            return MD_OK;
        }
        prior_id=identifier_node(&amount,field(&amount,0,"識別"));
        if (!prior_id || !header(&amount,"判断",prior_id,ctx->scope)) {
            *reason="CONVERSION_SOURCE_INVALID";
            return MD_OK;
        }
        int body=field(&amount,0,"本体"), quantity=field(&amount,body,"成果");
        int unit=field(&amount,quantity,"単位ID");
        amount_value=field(&amount,quantity,"値");
        if (!adopted_quantity(&amount,0) || !nonempty_string(&amount,unit) ||
            (size_t)amount.nodes[unit].text_len>=sizeof from || amount_value<0) {
            *reason="CONVERSION_SOURCE_NOT_ADOPTED_QUANTITY";
            return MD_OK;
        }
        memcpy(from,amount.nodes[unit].text,amount.nodes[unit].text_len);
        from[amount.nodes[unit].text_len]='\0';
    } else if (document >= 0) {
        int target_type = field(j,document,"種別");
        if (!str_is(j,target_type,"資料") && !str_is(j,target_type,"原文")) return MD_REJECTED;
        MdStatus state = chat_source(ctx,j,document,&source,details,reason);
        if (state != MD_OK || !source.text) return state;
    }
    if (source_quantity) {
        *reason=select_source_quantity(ctx->knowledge,&source,ctx->source+begin[0],end[0]-begin[0],
                                       amount_text,from,&cited_begin,&cited_end);
        if (*reason) return MD_OK;
    } else if (!source_judgment) {
        if (!md_surface_number_text(ctx->source+begin[0],end[0]-begin[0],amount_text)) {
            *reason="CONVERSION_NUMBER_UNAVAILABLE";
            return MD_OK;
        }
        if (!md_knowledge_unit(ctx->knowledge,ctx->source+begin[1],end[1]-begin[1],from)) {
            *reason="CONVERSION_UNITS_UNSUPPORTED";
            return MD_OK;
        }
        if (source.text) {
            *reason=match_source_quantity(ctx->knowledge,&source,ctx->source+begin[0],
                                          end[1]-begin[0],&cited_begin,&cited_end);
            if (*reason) return MD_OK;
        }
    }
    size_t target_index=source_quantity || source_judgment ? 1u : 2u;
    if (!md_knowledge_unit(ctx->knowledge,ctx->source+begin[target_index],
                           end[target_index]-begin[target_index],to)) {
        *reason="CONVERSION_UNITS_UNSUPPORTED";
        return MD_OK;
    }
    if (!source_judgment) {
        if (!md_math_amount_from_text(amount_text,strlen(amount_text),amount_wire)) {
            *reason="CONVERSION_NUMBER_UNAVAILABLE";
            return MD_OK;
        }
        if (!md_json_parse(&amount,amount_wire,strlen(amount_wire))) return MD_ERROR;
    }
    MdStatus state = md_math_convert(ctx->knowledge,&amount,amount_value,from,to,result);
    if (state != MD_OK) return state;
    *reason = result->reason;
    if (!result->adopted) return MD_OK;
    if (source_judgment) use_judgment(details,prior_id);

    char proof_wire[sizeof result->evidence+20u];
    MdWriter envelope = {proof_wire,0,sizeof(proof_wire),true};
    md_write(&envelope,"{\"根拠\":");
    md_write(&envelope,result->evidence);
    md_write(&envelope,"}");
    MdJson proof;
    if (!envelope.ok || !md_json_parse(&proof,proof_wire,envelope.len)) return MD_ERROR;
    int ratios = field(&proof,0,"根拠");
    if (!kind(&proof,ratios,MD_JSON_ARRAY)) return MD_ERROR;
    MdWriter w = {details->quote,0,sizeof(details->quote),true};
    md_write(&w,"{\"種別\":\"一覧\",\"項目\":[{\"種別\":\"値\",\"値\":");
    md_write(&w,result->value);
    md_write(&w,",\"専門能力\":\"unit-conversion\"}");
    if (source.text) {
        md_write(&w,",");
        quote_block(&w,source.text,cited_begin,cited_end,source.id,source.citation,
                    source.literal,source.literal ? NULL : &source.saved);
    }
    for (int row = proof.nodes[ratios].child; row >= 0; row = proof.nodes[row].next)
        write_history_sources(&w,&proof,row);
    md_write(&w,"]}");
    if (!w.ok || w.len+strlen(result->value)+strlen(result->evidence) > MD_WIRE_CAP-2000u) {
        result->adopted = false;
        details->quote[0] = '\0';
        *reason = "CONVERSION_RESOURCE_LIMIT";
        return MD_OK;
    }
    details->math = result;
    return MD_OK;
}

static bool exact_scalar(const MdJson *j, int node)
{
    int type = field(j,node,"種別");
    return (str_is(j,type,"整数") || str_is(j,type,"有限十進")) ? object_size(j,node,2) :
           str_is(j,type,"有理数") && object_size(j,node,3);
}

static MdStatus exact_json_operand(const MdJsonNode *number, const MdJson *saved,
                                   int selection, const char *judgment, const char *path,
                                   MdWriter *request, MdWriter *evidence, const char **reason)
{
    md_write(request,number->text);
    md_write(evidence,"[{\"判断ID\":");
    md_quote_n(evidence,judgment,strlen(judgment));
    md_write(evidence,",\"ポインター\":");
    md_quote_n(evidence,path,strlen(path));
    md_write(evidence,",\"原表記\":");
    md_quote_n(evidence,number->text,number->text_len);
    int origin = field(saved,selection,"根拠");
    if (!strcmp(path,"/選択値") && kind(saved,origin,MD_JSON_OBJECT)) {
        md_write(evidence,",\"根拠\":");
        md_write_json(evidence,saved,origin);
    }
    md_write(evidence,"}]");
    *reason = request->ok && evidence->ok ? NULL : "ARITHMETIC_RESOURCE_LIMIT";
    return MD_OK;
}

static MdStatus exact_result_operand(const RequestContext *ctx, const MdJson *j, int ref,
                                     DecisionDetails *details, MdWriter *request, MdWriter *evidence,
                                     const char **reason)
{
    int id = field(j,ref,"識別"), path = field(j,ref,"ポインター");
    const char *wanted = identifier_node(j,id);
    if ((ctx->input_profile->surface.c70_revision >= 49) && object_size(j,ref,1u) && str_is(j,field(j,ref,"種別"),"未確定")) {
        *reason = "ARITHMETIC_RESULT_UNAVAILABLE";
        return MD_OK;
    }
    if (!(ctx->input_profile->surface.c70_revision >= 4) || !object_size(j,ref,1u+(size_t)(id >= 0)+(size_t)(path >= 0)) ||
        !str_is(j,field(j,ref,"種別"),"判断") || (id >= 0 && !wanted) ||
        (path >= 0 && (!nonempty_string(j,path) || j->nodes[path].text_len > 256u)))
        return MD_REJECTED;
    wanted = chat_recheck_target(ctx,wanted,details);
    (void)preserve_chat_dependency(ctx,wanted,details);
    const MdRecorded *selected = local_chat_result(ctx,wanted) ? latest_judgment(ctx,wanted) :
                                                                    explanation_record(ctx,wanted);
    *reason = "ARITHMETIC_RESULT_UNAVAILABLE";
    if (!selected || selected->cancelled) return MD_OK;
    const char *wire = md_record_wire(selected);
    MdJson saved;
    if (!wire || !md_json_parse(&saved,wire,strlen(wire)) ||
        !header(&saved,"判断",selected->id,ctx->scope))
        return MD_ERROR;
    int leaf = explanation_leaf(ctx,&saved,wanted,details);
    if (leaf < 0) {
        if (details->context_ambiguous) *reason = "ARITHMETIC_RESULT_AMBIGUOUS";
        return MD_OK;
    }
    const char *used = identifier_node(&saved,field(&saved,leaf,"識別"));
    if (!used) return MD_ERROR;
    if ((ctx->input_profile->surface.c70_revision >= 49)) {
        memcpy(details->selected_judgment_id,used,strlen(used)+1u);
        used = details->selected_judgment_id;
    }
    use_judgment(details,used);
    int body = field(&saved,leaf,"本体");
    if (!str_is(&saved,field(&saved,body,"状態"),"回答確定") ||
        !str_is(&saved,field(&saved,body,"採否"),"採用"))
        return MD_OK;
    int blocks = field(&saved,body,"成果ブロック");
    int candidate = field(&saved,body,"成果");
    if ((path >= 0 || !exact_scalar(&saved,candidate)) &&
        kind(&saved,blocks,MD_JSON_ARRAY) && children(&saved,blocks) == 1u) {
        int block = saved.nodes[blocks].child;
        candidate = field(&saved,block,"値");
        bool json = (ctx->input_profile->surface.c70_revision >= 49) && str_is(&saved,field(&saved,block,"種別"),"JSON");
        bool selection = json && str_is(&saved,field(&saved,body,"理由"),"JSON_POINTER_SELECTED");
        if (path >= 0) {
            /* The selector addresses exposed result data within the block. */
            if (candidate < 0) return MD_OK;
            int choice = -1;
            MdJsonPointerStatus found =
                md_json_pointer_at(&saved,candidate,j->nodes[path].text,j->nodes[path].text_len,&choice);
            if (found != MD_POINTER_OK) return MD_OK;
            if (json && kind(&saved,choice,MD_JSON_NUMBER))
                return exact_json_operand(&saved.nodes[choice],&saved,
                                          selection && str_is(j,path,"/選択値") ? candidate : -1,
                                          used,j->nodes[path].text,request,evidence,reason);
            if (!exact_scalar(&saved,choice)) return MD_OK;
            md_write_json(request,&saved,choice);
            *reason = NULL;
            return request->ok ? MD_OK : MD_ERROR;
        }
        if (selection && kind(&saved,field(&saved,candidate,"数値限定"),MD_JSON_TRUE)) {
            int number = field(&saved,candidate,"選択値");
            if (kind(&saved,number,MD_JSON_NUMBER))
                return exact_json_operand(&saved.nodes[number],&saved,candidate,used,"/選択値",
                                          request,evidence,reason);
        }
    } else if (path >= 0) return MD_OK;
    if (!exact_scalar(&saved,candidate)) return MD_OK;
    md_write_json(request,&saved,candidate);
    *reason = NULL;
    return request->ok ? MD_OK : MD_ERROR;
}

static MdStatus evaluate_exact_calculation(const RequestContext *ctx, const MdJson *j, int op,
                                           DecisionDetails *details, MdMathResult *result,
                                           const char **reason)
{
    int spans = field(j,op,"数値位置列"), mode = field(j,op,"計算種別");
    static const struct { const char *name; MdMathOperation operation; } kinds[] = {
        {"加算",MD_MATH_ADD}, {"減算",MD_MATH_SUBTRACT}, {"乗算",MD_MATH_MULTIPLY},
        {"除算",MD_MATH_DIVIDE}, {"平均",MD_MATH_MEAN}
    };
    size_t which = 0;
    while (which < sizeof kinds/sizeof *kinds && !str_is(j,mode,kinds[which].name)) ++which;
    int ref = field(j,op,"数値参照");
    if (which == sizeof kinds/sizeof *kinds || !object_size(j,op,ref < 0 ? 3u : 4u) ||
        !kind(j,spans,MD_JSON_ARRAY))
        return MD_REJECTED;
    size_t count = children(j,spans)+(size_t)(ref >= 0);
    if (count > MD_QUANTITY_TERM_LIMIT || (kinds[which].operation == MD_MATH_MEAN ? !count : count != 2u))
        return MD_REJECTED;

    char arithmetic[MD_QUANTITY_TERM_LIMIT*256u+1536u];
    MdWriter request = {arithmetic,0,sizeof(arithmetic),true};
    char proof[sizeof result->evidence];
    MdWriter evidence = {proof,0,sizeof proof,true};
    md_write(&request,"{\"数値\":[");
    if (ref >= 0) {
        MdStatus state = exact_result_operand(ctx,j,ref,details,&request,&evidence,reason);
        if (state != MD_OK || *reason) return state;
    }
    size_t last = ctx->begin;
    for (int i = j->nodes[spans].child; i >= 0; i = j->nodes[i].next) {
        size_t begin, end;
        if (!span_value(j,i,ctx->source,ctx->source_len,&begin,&end) ||
            begin < last || end > ctx->end || begin == end) return MD_REJECTED;
        last = end;
        char normalized[192], amount[256];
        if (!md_surface_number_text(ctx->source+begin,end-begin,normalized) ||
            !md_math_amount_from_text(normalized,strlen(normalized),amount)) {
            *reason = "ARITHMETIC_NUMBER_UNAVAILABLE";
            return MD_OK;
        }
        if (ref >= 0 || i != j->nodes[spans].child) md_write(&request,",");
        md_write(&request,amount);
    }
    md_write(&request,"]}");
    MdJson terms;
    if (!request.ok || !md_json_parse(&terms,arithmetic,request.len)) return MD_ERROR;
    MdStatus state = md_math_calculate(&terms,field(&terms,0,"数値"),kinds[which].operation,result);
    if (state != MD_OK) return state;
    *reason = result->reason;
    if (!result->adopted) return MD_OK;
    if (evidence.len) {
        memcpy(result->evidence,proof,evidence.len+1u);
        details->math_evidence_key = "計算根拠";
    }
    MdWriter block = {details->quote,0,sizeof(details->quote),true};
    md_write(&block,"{\"種別\":\"値\",\"値\":");
    md_write(&block,result->value);
    md_write(&block,"}");
    if (!block.ok) return MD_ERROR;
    details->math = result;
    return MD_OK;
}

static bool algebra_source_span(const RequestContext *ctx,const MdJson *j,int object,
                                size_t *begin,size_t *end)
{
    return object_size(j,object,2u) && str_is(j,field(j,object,"種別"),"原文") &&
           span_value(j,field(j,object,"原文位置"),ctx->source,ctx->source_len,begin,end) &&
           *begin>=ctx->begin && *end<=ctx->end && *begin<*end;
}

static bool record_binary_output(MdWriter *w,const char *name,const void *data,size_t bytes,
                                 MdBinaryOutput *capture);
static bool record_output_descriptor(MdWriter *w,const char *name,const void *data,size_t bytes);

static MdStatus publish_math_report(const RequestContext *ctx,DecisionDetails *details,
                                    MdMathResult *result,const char *operation,
                                    const MdWriter *value,const MdWriter *evidence,
                                    const ChatSource *source,const MdJson *distribution,int distribution_root,
                                    const char **reason);

static char *math_report_buffers(const RequestContext *ctx,MdWriter *value,MdWriter *evidence)
{
    if (!(ctx->input_profile->surface.c70_revision >= 21) ||
        (ctx->parts && (!(ctx->input_profile->surface.c70_revision >= 59) || !ctx->binary_output))) return NULL;
    size_t capacity=MD_BINARY_OUTPUT_LIMIT+1u;
    char *storage=malloc(2u*capacity);
    if (storage) {
        *value=(MdWriter){storage,0,capacity,true};
        *evidence=(MdWriter){storage+capacity,0,capacity,true};
    }
    return storage;
}

static bool math_report_inline(MdMathResult *result,const MdWriter *value,const MdWriter *evidence)
{
    if (value->len>=sizeof result->value || evidence->len>=sizeof result->evidence) return false;
    memcpy(result->value,value->buf,value->len+1u);
    memcpy(result->evidence,evidence->buf,evidence->len+1u);
    return true;
}

static MdStatus evaluate_algebra(const RequestContext *ctx,const MdJson *j,int op,
                                 DecisionDetails *details,MdMathResult *result,const char **reason)
{
    if (!(ctx->input_profile->surface.c70_revision >= 18)) return MD_REJECTED;
    static const struct { const char *name; MdAlgebraOperation operation; } kinds[] = {
        {"多項式評価",MD_ALGEBRA_EVALUATE}, {"多項式簡約",MD_ALGEBRA_SIMPLIFY},
        {"多項式微分",MD_ALGEBRA_DERIVATIVE}, {"多項式積分",MD_ALGEBRA_INTEGRAL},
        {"一次方程式",MD_ALGEBRA_LINEAR}, {"二次方程式",MD_ALGEBRA_QUADRATIC}
    };
    int mode=field(j,op,"計算種別"), expression=field(j,op,"参照"), operand=field(j,op,"比較参照");
    size_t which=0;
    while (which<sizeof kinds/sizeof *kinds && !str_is(j,mode,kinds[which].name)) ++which;
    if (which==sizeof kinds/sizeof *kinds) return MD_REJECTED;
    MdAlgebraOperation operation=kinds[which].operation;
    bool has_operand=operand>=0;
    size_t first,last,from=0,to=0;
    if ((!has_operand && operation!=MD_ALGEBRA_SIMPLIFY) ||
        !object_size(j,op,has_operand ? 4u : 3u) ||
        !algebra_source_span(ctx,j,expression,&first,&last) ||
        (has_operand ? (!algebra_source_span(ctx,j,operand,&from,&to) || from<last) : operand>=0))
        return MD_REJECTED;
    MdWriter value={0}, evidence={0};
    char *storage=math_report_buffers(ctx,&value,&evidence);
    MdStatus status=storage ?
        md_math_algebra_report(operation,ctx->source+first,last-first,
                               has_operand ? ctx->source+from : NULL,to-from,result,&value,&evidence) :
        md_math_algebra(operation,ctx->source+first,last-first,
                        has_operand ? ctx->source+from : NULL,to-from,result);
    if (status!=MD_OK || !result->adopted) {
        free(storage);
        if (status==MD_OK) *reason=result->reason;
        return status;
    }
    *reason=result->reason;
    MdJson report;
    bool fits=!storage || math_report_inline(result,&value,&evidence);
    if (fits && md_json_parse(&report,result->value,strlen(result->value))) {
        bool scalar=exact_scalar(&report,0);
        size_t value_nodes=report.count;
        MdWriter w={details->quote,0,sizeof details->quote,true};
        md_write(&w,scalar ? "{\"種別\":\"値\",\"値\":" : "{\"種別\":\"JSON\",\"値\":");
        md_write(&w,result->value);
        md_write(&w,"}");
        if (w.ok && w.len+strlen(result->value)+strlen(result->evidence)<=MD_WIRE_CAP-2000u &&
            md_json_parse(&report,result->evidence,strlen(result->evidence)) &&
            kind(&report,0,MD_JSON_OBJECT) && 2u*value_nodes+report.count<=MD_JSON_NODES-88u) {
            details->math=result;
            details->math_evidence_key="計算根拠";
            free(storage);
            return MD_OK;
        }
    }
    details->quote[0]='\0';
    result->adopted=false;
    *reason="ALGEBRA_RESOURCE_LIMIT";
    if (storage) {
        ChatSource source={.id=ctx->oid,.text=ctx->source,.length=ctx->source_len,
                           .begin=first,.end=last,.literal=true};
        status=publish_math_report(ctx,details,result,"厳密代数",&value,&evidence,&source,NULL,-1,reason);
    }
    free(storage);
    return status;
}

static bool chat_language_operation(const MdJson *j, int action, MdLanguageOperation *operation) {
    if (str_is(j,action,"翻訳")) *operation = MD_LANGUAGE_TRANSLATE;
    else if (str_is(j,action,"起草")) *operation = MD_LANGUAGE_DRAFT;
    else if (str_is(j,action,"推敲")) *operation = MD_LANGUAGE_POLISH;
    else if (str_is(j,action,"書換え")) *operation = MD_LANGUAGE_REWRITE;
    else return false;
    return true;
}

static bool quoted_constraint(const RequestContext *ctx, size_t begin, size_t end) {
    static const char *const open[] = {"\"","“","「","『"};
    static const char *const close[] = {"\"","”","」","』"};
    for (size_t i = 0; i < sizeof(open)/sizeof(*open); ++i) {
        size_t left = strlen(open[i]), right = strlen(close[i]);
        if (left <= begin-ctx->begin && right <= ctx->end-end &&
            !memcmp(ctx->source+begin-left,open[i],left) && !memcmp(ctx->source+end,close[i],right))
            return true;
    }
    return false;
}

static bool ascii_word_character(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_';
}

static bool prohibited_literal(const char *text, const char *literal, bool whole_word) {
    size_t n = strlen(literal);
    size_t word = 0;
    if (whole_word) {
        while (word < n && ascii_word_character((unsigned char)literal[word])) ++word;
        whole_word = word == n;
    }
    for (const char *p = text; *p; ++p) {
        size_t i = 0;
        for (; i < n && p[i]; ++i) {
            unsigned char a = (unsigned char)p[i], b = (unsigned char)literal[i];
            if (a >= 'A' && a <= 'Z') a = (unsigned char)(a+'a'-'A');
            if (b >= 'A' && b <= 'Z') b = (unsigned char)(b+'a'-'A');
            if (a != b) break;
        }
        if (i == n && (!whole_word ||
            ((p == text || !ascii_word_character((unsigned char)p[-1])) &&
             !ascii_word_character((unsigned char)p[n])))) return true;
    }
    return false;
}

enum { PROHIBIT_NAME = 1u, PROHIBIT_DIGIT = 2u };

typedef struct {
    const char *literal;
    unsigned categories;
    bool whole_word;
} LanguageProhibition;

static bool same_category(const char *s, size_t n, const char *key) {
    if (n != strlen(key)) return false;
    for (size_t i = 0; i < n; ++i) {
        unsigned char ch = (unsigned char)s[i];
        if (ch >= 'A' && ch <= 'Z') ch = (unsigned char)(ch+'a'-'A');
        if (ch != (unsigned char)key[i]) return false;
    }
    return true;
}

static bool prohibition_categories(const char *text, unsigned *categories) {
    static const struct { const char *name; unsigned kind; } terms[] = {
        {"name",PROHIBIT_NAME},{"names",PROHIBIT_NAME},{"proper names",PROHIBIT_NAME},
        {"名前",PROHIBIT_NAME},{"固有名",PROHIBIT_NAME},{"固有名詞",PROHIBIT_NAME},
        {"digits",PROHIBIT_DIGIT},{"数字",PROHIBIT_DIGIT}
    };
    static const char *const separators[] = {",", "、", " and ", " or ", "と"};
    const char *p = text;
    *categories = 0;
    for (;;) {
        while (*p == ' ' || *p == '\t') ++p;
        if (!*p) return false;
        const char *end = p;
        size_t separator = 0;
        for (; *end && !separator; ++end) {
            for (size_t i = 0; i < sizeof(separators)/sizeof(*separators); ++i) {
                size_t n = strlen(separators[i]);
                if (!strncmp(end,separators[i],n) || same_category(end,
                    strlen(end) < n ? strlen(end) : n,separators[i])) { separator = n; break; }
            }
            if (separator) break;
        }
        const char *stop = end;
        while (stop > p && (stop[-1] == ' ' || stop[-1] == '\t')) --stop;
        if ((size_t)(stop-p) > 4 && same_category(p,4,"any ")) p += 4;
        unsigned category = 0;
        for (size_t i = 0; i < sizeof(terms)/sizeof(*terms); ++i)
            if (same_category(p,(size_t)(stop-p),terms[i].name)) { category = terms[i].kind; break; }
        if (!category) return false;
        *categories |= category;
        if (!separator) return true;
        p = end+separator;
    }
}

static bool contains_digit(const char *text) {
    /* Unicode 15.0 Decimal_Number ranges. The generator emits valid UTF-8. */
    static const struct { uint32_t first, last; } ranges[] = {
        {0x30,0x39},{0x660,0x669},{0x6f0,0x6f9},{0x7c0,0x7c9},
        {0x966,0x96f},{0x9e6,0x9ef},{0xa66,0xa6f},{0xae6,0xaef},
        {0xb66,0xb6f},{0xbe6,0xbef},{0xc66,0xc6f},{0xce6,0xcef},
        {0xd66,0xd6f},{0xde6,0xdef},{0xe50,0xe59},{0xed0,0xed9},
        {0xf20,0xf29},{0x1040,0x1049},{0x1090,0x1099},{0x17e0,0x17e9},
        {0x1810,0x1819},{0x1946,0x194f},{0x19d0,0x19d9},{0x1a80,0x1a89},
        {0x1a90,0x1a99},{0x1b50,0x1b59},{0x1bb0,0x1bb9},{0x1c40,0x1c49},
        {0x1c50,0x1c59},{0xa620,0xa629},{0xa8d0,0xa8d9},{0xa900,0xa909},
        {0xa9d0,0xa9d9},{0xa9f0,0xa9f9},{0xaa50,0xaa59},{0xabf0,0xabf9},
        {0xff10,0xff19},{0x104a0,0x104a9},{0x10d30,0x10d39},{0x11066,0x1106f},
        {0x110f0,0x110f9},{0x11136,0x1113f},{0x111d0,0x111d9},{0x112f0,0x112f9},
        {0x11450,0x11459},{0x114d0,0x114d9},{0x11650,0x11659},{0x116c0,0x116c9},
        {0x11730,0x11739},{0x118e0,0x118e9},{0x11950,0x11959},{0x11c50,0x11c59},
        {0x11d50,0x11d59},{0x11da0,0x11da9},{0x11f50,0x11f59},{0x16a60,0x16a69},
        {0x16ac0,0x16ac9},{0x16b50,0x16b59},{0x1d7ce,0x1d7ff},{0x1e140,0x1e149},
        {0x1e2f0,0x1e2f9},{0x1e4f0,0x1e4f9},{0x1e950,0x1e959},{0x1fbf0,0x1fbf9},
    };
    const unsigned char *p = (const unsigned char *)text;
    while (*p) {
        uint32_t cp = *p++;
        if (cp >= 0x80u) {
            unsigned tails = cp < 0xe0u ? 1u : cp < 0xf0u ? 2u : 3u;
            cp &= 0x7fu >> (tails+1u);
            while (tails--) cp = (cp << 6) | (*p++ & 0x3fu);
        }
        size_t low = 0, high = sizeof(ranges)/sizeof(*ranges);
        while (low < high) {
            size_t at = low + (high-low)/2;
            if (cp < ranges[at].first) high = at;
            else if (cp > ranges[at].last) low = at+1;
            else return true;
        }
    }
    return false;
}

static const char *language_prohibition_failure(const LanguageProhibition *policy,
                                                 const MdLanguagePiece *piece) {
    if (!policy->literal && !policy->categories) return NULL;
    if (!piece->resolved) return "CHAT_PROHIBITION_UNSUPPORTED";
    if ((policy->literal && prohibited_literal(piece->text,policy->literal,policy->whole_word)) ||
        ((policy->categories & PROHIBIT_NAME) && piece->has_proper_name) ||
        ((policy->categories & PROHIBIT_DIGIT) && contains_digit(piece->text)))
        return "CHAT_PROHIBITION_CONFLICT";
    if ((policy->categories & PROHIBIT_NAME) && !piece->analysis_complete)
        return "CHAT_PROHIBITION_UNSUPPORTED";
    return NULL;
}

static size_t scalar_count(const char *text) {
    size_t result = 0;
    for (; *text; ++text) if (((unsigned char)*text & 0xc0u) != 0x80u) ++result;
    return result;
}

static void write_language_result_path(MdWriter *w, const ChatSource *source) {
    if (!source->result_path) return;
    md_write(w,",\"成果位置\":");
    md_quote_n(w,source->result_path,strlen(source->result_path));
    if (!source->origin_record) return;
    const MdJson *record = source->origin_record;
    int id = field(record,source->origin_block,"資料ID");
    int span = field(record,source->origin_block,"原文位置");
    int url = field(record,source->origin_block,"出所");
    if (!nonempty_string(record,id) || !kind(record,span,MD_JSON_OBJECT)) return;
    md_write(w,",\"変換元\":{\"資料ID\":");
    md_write_json(w,record,id);
    md_write(w,",\"原文位置\":");
    md_write_json(w,record,span);
    int equivalents = field(record,source->origin_block,"同内容の原文位置");
    int ranges = field(record,source->origin_block,"同内容の範囲列");
    if (source->shared_result && (kind(record,ranges,MD_JSON_ARRAY) ||
                                   kind(record,equivalents,MD_JSON_ARRAY))) {
        md_write(w,",\"同内容参照\":{\"判断ID\":");
        md_quote_n(w,source->id,strlen(source->id));
        md_write(w,",\"成果位置\":");
        md_quote_n(w,source->result_path,strlen(source->result_path));
        md_write(w,"}");
    } else if (kind(record,ranges,MD_JSON_ARRAY)) {
        md_write(w,",\"同内容の範囲列\":");
        md_write_json(w,record,ranges);
    } else if (kind(record,equivalents,MD_JSON_ARRAY)) {
        md_write(w,",\"同内容の原文位置\":");
        md_write_json(w,record,equivalents);
    }
    if (nonempty_string(record,url)) {
        md_write(w,",\"出所\":");
        md_write_json(w,record,url);
    }
    if (source->language_sources) {
        int origin = source->language_sources[source->language_source_index].origin;
        int origin_id = field(record,origin,"資料ID"), origin_span = field(record,origin,"原文位置");
        if (nonempty_string(record,origin_id) && kind(record,origin_span,MD_JSON_OBJECT) &&
            !str_is(record,id,record->nodes[origin_id].text)) {
            md_write(w,",\"原資料\":{\"資料ID\":");
            md_write_json(w,record,origin_id);
            md_write(w,",\"原文位置\":");
            md_write_json(w,record,origin_span);
            md_write(w,"}");
        }
    }
    md_write(w,"}");
}

static bool language_local_span(const ChatSource *source, MdChatSpan *span) {
    if (!source->language_sources) return true;
    if (source->language_source_index >= source->language_source_count) return false;
    MdChatSpan block = source->language_sources[source->language_source_index].span;
    if (span->begin < block.begin || span->end > block.end || span->begin >= span->end) return false;
    span->begin -= block.begin;
    span->end -= block.begin;
    return true;
}

static void write_language_span(MdWriter *w, const char *key, MdChatSpan span) {
    char position[96];
    int n = snprintf(position,sizeof(position),",\"%s\":{\"開始\":%zu,\"終了\":%zu}",
                     key,span.begin,span.end);
    if (n < 1 || (size_t)n >= sizeof(position)) { w->ok = false; return; }
    md_write(w,position);
}

static void write_csv_row(MdWriter *w, const MdCsvTable *table, size_t row, bool table_cells)
{
    char text[MD_DOCUMENT_LIMIT+1u];
    md_write(w,"[");
    for (size_t col = 0; w->ok && col < table->columns; ++col) {
        const MdCsvCell *cell = md_csv_cell(table,row,col);
        if (!cell || !md_csv_decode(table,cell,text,sizeof(text))) {
            w->ok = false;
            break;
        }
        if (col) md_write(w,",");
        if (table_cells) md_write(w,"{\"種別\":\"文\",\"本文\":");
        md_quote_n(w,text,cell->decoded_bytes);
        if (table_cells) md_write(w,"}");
    }
    md_write(w,"]");
}

static void write_csv_positions(MdWriter *w, const MdCsvTable *table)
{
    md_write(w,",\"セル位置\":[");
    for (size_t row = 0; w->ok && row < table->rows; ++row) {
        if (row) md_write(w,",");
        md_write(w,"[");
        for (size_t col = 0; w->ok && col < table->columns; ++col) {
            const MdCsvCell *cell = md_csv_cell(table,row,col);
            if (!cell) { w->ok = false; break; }
            char span[50];
            int n = snprintf(span,sizeof(span),"[%zu,%zu]",cell->begin,cell->end);
            if (n < 1 || (size_t)n >= sizeof(span)) { w->ok = false; break; }
            if (col) md_write(w,",");
            md_write(w,span);
        }
        md_write(w,"]");
    }
    md_write(w,"]");
}

static MdStatus csv_source(const RequestContext *ctx,const MdJson *j,int reference,
                            ChatSource *source,DecisionDetails *details,char raw[MD_ARTIFACT_LIMIT+1u],
                            const char **reason);

static MdStatus evaluate_csv(const RequestContext *ctx, const MdJson *j, int op,
                             DecisionDetails *details, MdMathResult *result, const char **reason)
{
    int target = field(j,op,"参照"), format = field(j,op,"形式");
    bool json = str_is(j,format,"JSON");
    if (!object_size(j,op,3) || !kind(j,target,MD_JSON_OBJECT) ||
        (!json && !str_is(j,format,"表"))) return MD_REJECTED;
    ChatSource source = {0};
    char raw[MD_ARTIFACT_LIMIT+1u];
    MdStatus selected = csv_source(ctx,j,target,&source,details,raw,reason);
    if (selected != MD_OK || !source.text) return selected;
    MdCsvTable table = {0};
    MdCsvStatus parsed = md_csv_parse(source.text,source.length,source.begin,source.end,ctx->csv_text,&table);
    if (parsed != MD_CSV_OK) {
        *reason = parsed == MD_CSV_LIMIT ? "CSV_RESOURCE_LIMIT" :
                  parsed == MD_CSV_NO_MEMORY ? "CSV_READ_FAILED" :
                  parsed == MD_CSV_NOT_RECTANGULAR ? "CSV_NOT_RECTANGULAR" : "CSV_INVALID";
        return MD_OK;
    }

    MdWriter w = {details->quote,0,sizeof(details->quote),true};
    md_write(&w,json ? "{\"種別\":\"JSON\",\"値\":{" :
                      "{\"種別\":\"表\",\"見出し原文\":true,");
    if (!json) {
        md_write(&w,"\"見出し\":");
        write_csv_row(&w,&table,0,false);
        md_write(&w,",");
    }
    md_write(&w,"\"行\":[");
    size_t first = json ? 0u : 1u;
    for (size_t row = first; w.ok && row < table.rows; ++row) {
        if (row != first) md_write(&w,",");
        write_csv_row(&w,&table,row,!json);
    }
    md_write(&w,"],\"資料ID\":");
    md_quote_n(&w,source.id,strlen(source.id));
    if (source.citation) {
        md_write(&w,",\"出典\":");
        md_quote_n(&w,source.citation,strlen(source.citation));
    }
    write_language_span(&w,"原文位置",(MdChatSpan){table.begin,table.end});
    write_csv_positions(&w,&table);
    write_registered_projection(&w,source.literal ? NULL : &source.saved);
    md_write(&w,json ? "}}" : "}");
    md_csv_release(&table);
    MdJson check;
    if (!w.ok || w.len > MD_WIRE_CAP-1800u ||
        !md_json_parse(&check,details->quote,w.len) || check.count > MD_JSON_NODES-70u) {
        details->quote[0] = '\0';
        *reason = "CSV_RESOURCE_LIMIT";
        return MD_OK;
    }
    details->content_id = ctx->jid;
    result->adopted = true;
    *reason = "CSV_STRUCTURED";
    return MD_OK;
}

static bool input_spans(const RequestContext *ctx, const MdJson *j, int op,
                        MdChatSpan spans[], size_t capacity, size_t *count)
{
    int list = field(j,op,"入力位置列");
    if (!kind(j,list,MD_JSON_ARRAY)) return false;
    *count = children(j,list);
    if (!*count || *count > capacity) return false;
    size_t previous = ctx->begin, index = 0;
    for (int i = j->nodes[list].child; i >= 0; i = j->nodes[i].next) {
        size_t begin, end;
        if (!object_size(j,i,2) ||
            !nonnegative_index(j,field(j,i,"開始"),ctx->source_len,&begin) ||
            !nonnegative_index(j,field(j,i,"終了"),ctx->source_len,&end) ||
            begin < previous || end < begin || end > ctx->end ||
            !md_utf8_valid(ctx->source+begin,end-begin)) return false;
        spans[index++] = (MdChatSpan){begin,end};
        previous = end;
    }
    return true;
}

static bool specialized_inputs(const RequestContext *ctx, const MdJson *j, int op,
                               MdChatSpan spans[2], size_t *count)
{
    return input_spans(ctx,j,op,spans,2,count);
}

static MdStatus complete_specialized_block(const RequestContext *ctx, DecisionDetails *details,
                                            MdMathResult *result, MdWriter *w,
                                            const char **reason, const char *success)
{
    MdJson check;
    if (!w->ok || w->len > MD_WIRE_CAP-1800u ||
        !md_json_parse(&check,details->quote,w->len) || check.count > MD_JSON_NODES-70u) {
        details->quote[0] = '\0';
        *reason = "SPECIALIZED_RESOURCE_LIMIT";
        return MD_OK;
    }
    details->content_id = ctx->jid;
    result->adopted = true;
    *reason = success;
    return MD_OK;
}

static bool write_result_artifact(MdWriter *w, MdArtifactFormat format, const void *data, size_t size)
{
    char base64[MD_ARTIFACT_ENCODED_CAP], hash[65], bytes[32];
    const char *type = md_artifact_name(format);
    int digits = snprintf(bytes,sizeof(bytes),"%zu",size);
    if (!type || digits < 1 || (size_t)digits >= sizeof(bytes) ||
        !md_artifact_valid(format,data,size) || !md_artifact_encode(data,size,base64) ||
        !md_artifact_sha256(data,size,hash)) return false;
    md_write(w,"{\"形式\":");
    md_quote_n(w,type,strlen(type));
    md_write(w,",\"バイト数\":");
    md_write(w,bytes);
    md_write(w,",\"SHA256\":");
    md_quote_n(w,hash,strlen(hash));
    md_write(w,",\"Base64\":");
    md_quote_n(w,base64,strlen(base64));
    md_write(w,"}");
    return w->ok;
}

static void write_named_origin(MdWriter *w,const ChatSource *source,size_t begin,size_t end,
                               const char *content_digest,const char *label,
                               const MdDocumentProjection *projection)
{
    if (source->result_pointer) {
        md_write(w,"{\"判断ID\":");
        md_quote_n(w,source->id,strlen(source->id));
        md_write(w,",\"ポインター\":");
        md_quote_n(w,source->result_pointer->text,source->result_pointer->text_len);
        write_language_span(w,"成果位置",(MdChatSpan){begin,end});
        md_write(w,"}");
        return;
    }
    md_write(w,"{\"資料ID\":");
    md_quote_n(w,source->id,strlen(source->id));
    if (label) {
        md_write(w,",\"名称\":");
        md_quote_n(w,label,strlen(label));
    }
    if (source->citation) {
        md_write(w,",\"出所\":");
        md_quote_n(w,source->citation,strlen(source->citation));
    }
    write_language_span(w,"原文位置",(MdChatSpan){begin,end});
    if (content_digest) {
        md_write(w,",\"内容SHA256\":");
        md_quote_n(w,content_digest,64u);
    }
    const MdJson *record = &source->saved;
    if (!source->literal && !source->derived) {
        int receipt = field(record,field(record,0,"本体"),"取得");
        int digest = field(record,receipt,"内容SHA256");
        if (!content_digest) {
            if (source->attached_text) quote_document_digest(w,source->attached_text);
            else if (nonempty_string(record,digest)) {
                md_write(w,",\"内容SHA256\":");
                md_write_json(w,record,digest);
            }
        }
        int document = field(record,field(record,0,"本体"),"資料");
        int media = field(record,document,"媒体");
        bool identity = str_is(record,media,"text/plain") || str_is(record,media,"application/json");
        quote_source_ranges(w,record,begin,end,identity);
        if (projection) {
            md_write(w,",\"資料構造\":");
            md_document_projection_write(w,projection);
        } else write_registered_projection(w,record);
    }
    md_write(w,"}");
}

static void write_specialized_origin_sealed(MdWriter *w,const ChatSource *source,
                                             size_t begin,size_t end,const char *content_digest)
{
    write_named_origin(w,source,begin,end,content_digest,NULL,NULL);
}

static void write_specialized_origin(MdWriter *w,const ChatSource *source,
                                      size_t begin,size_t end)
{
    write_specialized_origin_sealed(w,source,begin,end,NULL);
}

static const char math_report_name[]="math-report.jsonl";

/* Rechecking may reuse only the exact result already associated with this decision. */
static bool matches_binary_result(const RequestContext *ctx,const void *payload,size_t size)
{
    if (ctx->binary_output && !ctx->rechecking) return !ctx->binary_output->data;
    const MdRecorded *prior=record_by_id(ctx->records,ctx->count,ctx->jid);
    const void *binary=prior ? prior->binary : NULL;
    size_t bytes=prior ? prior->binary_size : 0u;
    if (ctx->binary_output && ctx->binary_output->data) {
        binary=ctx->binary_output->data;
        bytes=ctx->binary_output->size;
    }
    return binary && bytes==size && !memcmp(binary,payload,bytes);
}

/* Large results travel through the same digest-bound output channel as other
   computed artifacts. Keep the reusable input in a separately bounded line. */
static MdStatus publish_math_report(const RequestContext *ctx,DecisionDetails *details,
                                    MdMathResult *result,const char *operation,
                                    const MdWriter *value,const MdWriter *evidence,
                                    const ChatSource *source,const MdJson *distribution,int distribution_root,
                                    const char **reason)
{
    if (!value->ok || !evidence->ok ||
        (ctx->binary_output && ctx->binary_output->data && !ctx->rechecking)) return MD_OK;
    char *payload=malloc(MD_BINARY_OUTPUT_LIMIT+1u);
    if (!payload) return MD_ERROR;
    MdWriter report={payload,0,MD_BINARY_OUTPUT_LIMIT+1u,true};
    md_write(&report,"{\"版\":1,\"演算\":");
    md_quote_n(&report,operation,strlen(operation));
    md_write(&report,",\"判断ID\":");
    md_quote_n(&report,ctx->jid,strlen(ctx->jid));
    int outcomes=field(distribution,distribution_root,"値");
    if (outcomes>=0) {
        md_write(&report,",\"入力\":{\"値\":");
        md_write_json(&report,distribution,outcomes);
        md_write(&report,",\"重み\":");
        md_write_json(&report,distribution,field(distribution,distribution_root,"重み"));
        md_write(&report,"}");
    }
    md_write(&report,"}");
    MdJson check;
    if (!report.ok || !md_json_parse(&check,payload,report.len)) {
        free(payload);
        return MD_OK;
    }
    md_write(&report,"\n{\"結果\":");
    md_write(&report,value->buf);
    md_write(&report,",\"計算根拠\":");
    md_write(&report,evidence->buf);
    md_write(&report,",\"根拠\":");
    write_specialized_origin(&report,source,source->begin,source->end);
    md_write(&report,"}\n");
    if (!report.ok || !matches_binary_result(ctx,payload,report.len)) {
        free(payload);
        return MD_OK;
    }
    bool capture=ctx->binary_output && !ctx->rechecking;
    MdWriter compact={details->quote,0,sizeof details->quote,true};
    md_write(&compact,"{\"種別\":\"JSON\",\"値\":{\"演算\":");
    md_quote_n(&compact,operation,strlen(operation));
    if (value->len<1536u && md_json_parse(&check,value->buf,value->len) && check.count<=128u) {
        md_write(&compact,",\"結果\":");
        md_write(&compact,value->buf);
    }
    md_write(&compact,",\"根拠\":");
    write_specialized_origin(&compact,source,source->begin,source->end);
    if (!record_binary_output(&compact,math_report_name,payload,report.len,NULL)) compact.ok=false;
    md_write(&compact,"}}");
    MdStatus status=complete_specialized_block(ctx,details,result,&compact,reason,result->reason);
    if (status==MD_OK && result->adopted && capture) {
        *ctx->binary_output=(MdBinaryOutput){payload,report.len};
    } else free(payload);
    return status;
}

static int report_descriptor(const MdJson *saved,int body,int *contents,const char *name)
{
    int blocks=field(saved,body,"成果ブロック");
    if (!kind(saved,blocks,MD_JSON_ARRAY) || children(saved,blocks)!=1u) return -1;
    int block=saved->nodes[blocks].child;
    if (!str_is(saved,field(saved,block,"種別"),"JSON")) return -1;
    *contents=field(saved,block,"値");
    int descriptor=field(saved,*contents,"記録出力");
    return str_is(saved,field(saved,descriptor,"名称"),name) ? descriptor : -1;
}

static bool verify_output_descriptor(const MdRecorded *prior,const MdJson *saved,int descriptor,
                                     size_t limit)
{
    size_t bytes;
    char digest[65];
    return object_size(saved,descriptor,3u) && prior->binary &&
           nonnegative_index(saved,field(saved,descriptor,"バイト数"),limit,&bytes) &&
           bytes && bytes==prior->binary_size &&
           md_artifact_sha256(prior->binary,bytes,digest) &&
           str_is(saved,field(saved,descriptor,"SHA256"),digest);
}

static bool verify_binary_descriptor(const MdRecorded *prior,const MdJson *saved,int descriptor)
{
    return verify_output_descriptor(prior,saved,descriptor,MD_BINARY_OUTPUT_LIMIT);
}

static bool verify_math_report(const MdRecorded *prior,const MdJson *saved,int descriptor,
                               const char *operation,MdJson *index)
{
    if (!verify_binary_descriptor(prior,saved,descriptor)) return false;
    size_t bytes=prior->binary_size;
    const char *payload=prior->binary;
    const char *end=memchr(payload,'\n',bytes);
    if (!end || end+1>=payload+bytes || payload[bytes-1u]!='\n') return false;
    return md_json_parse(index,payload,(size_t)(end-payload)) &&
           str_is(index,field(index,0,"演算"),operation) &&
           str_is(index,field(index,0,"判断ID"),prior->id) &&
           kind(index,field(index,0,"版"),MD_JSON_NUMBER) &&
           index->nodes[field(index,0,"版")].text_len==1u &&
           index->nodes[field(index,0,"版")].text[0]=='1';
}

static MdStatus evaluate_json_selection(const RequestContext *ctx, const MdJson *j, int op,
                                        DecisionDetails *details, MdMathResult *result,
                                        const char **reason)
{
    MdChatSpan inputs[2];
    size_t count;
    int mode = field(j,op,"計算種別"), target = field(j,op,"参照"), numeric = field(j,op,"数値限定");
    if (!specialized_inputs(ctx,j,op,inputs,&count) || !kind(j,target,MD_JSON_OBJECT) ||
        !object_size(j,op,2u+count+(size_t)(numeric >= 0)) || (count == 1u) != (mode < 0) ||
        (numeric >= 0 && (!(ctx->input_profile->surface.c70_revision >= 49) || !kind(j,numeric,MD_JSON_TRUE))))
        return MD_REJECTED;
    if (ctx->input_profile->surface.c70_revision < 123 && field(j,target,"ポインター")>=0) return MD_REJECTED;
    ChatSource source = {0};
    MdJson document;
    MdJsonSpan positions[MD_JSON_NODES];
    int root=0;
    MdStatus status=analysis_json_source(ctx,j,target,details,&source,&document,&root,positions,reason);
    if (status!=MD_OK || !source.text) return status;
    const char *path = ctx->source+inputs[0].begin;
    size_t bytes = inputs[0].end-inputs[0].begin;
    /* ASCII double quotes use JSON string escapes. Other quote styles
       carry the pointer literally. */
    MdJson escaped;
    if (inputs[0].begin > ctx->begin && inputs[0].end < ctx->end &&
        path[-1] == '"' && path[bytes] == '"') {
        if (!md_json_parse_document(&escaped,path-1,bytes+2u,NULL) ||
            escaped.nodes[0].kind != MD_JSON_STRING) {
            *reason = "JSON_POINTER_INVALID";
            return MD_OK;
        }
        path = escaped.nodes[0].text;
        bytes = escaped.nodes[0].text_len;
    }
    int selected;
    MdJsonPointerStatus pointer = md_json_pointer_at(&document,root,path,bytes,&selected);
    if (pointer != MD_POINTER_OK) {
        *reason = pointer == MD_POINTER_INVALID ? "JSON_POINTER_INVALID" : "JSON_POINTER_NOT_FOUND";
        return MD_OK;
    }
    if (mode < 0 && numeric >= 0 && document.nodes[selected].kind != MD_JSON_NUMBER) {
        *reason = "JSON_POINTER_NOT_NUMERIC";
        return MD_OK;
    }
    if (mode >= 0) {
        static const char *const operations[] = {"加算","減算","乗算","除算"};
        size_t operation = 0;
        while (operation < sizeof operations/sizeof *operations && !str_is(j,mode,operations[operation]))
            ++operation;
        if (operation == sizeof operations/sizeof *operations) return MD_REJECTED;
        if (document.nodes[selected].kind != MD_JSON_NUMBER) {
            *reason = "JSON_POINTER_NOT_NUMERIC";
            return MD_OK;
        }
        char right[192];
        if (!md_surface_number_text(ctx->source+inputs[1].begin,
                                    inputs[1].end-inputs[1].begin,right)) {
            *reason = "ARITHMETIC_NUMBER_UNAVAILABLE";
            return MD_OK;
        }
        const MdJsonNode *left = &document.nodes[selected];
        status = md_math_calculate_text_pair(left->text,left->text_len,right,strlen(right),
                                             (MdMathOperation)operation,result);
        if (status != MD_OK) return status;
        *reason = result->reason;
        if (!result->adopted) return MD_OK;
        result->adopted = false;
    }

    MdWriter w = {details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"ポインター\":");
    md_quote_n(&w,path,bytes);
    md_write(&w,",\"選択値\":");
    md_write_json(&w,&document,selected);
    if (numeric >= 0) md_write(&w,",\"数値限定\":true");
    size_t offset=source.result_pointer ? 0u : source.begin;
    MdJsonSpan position={offset+positions[selected].begin,offset+positions[selected].end};
    if (document.nodes[selected].kind == MD_JSON_STRING ||
        document.nodes[selected].kind == MD_JSON_NUMBER) {
        md_write(&w,",\"原表記\":");
        md_quote_n(&w,source.text+position.begin,position.end-position.begin);
    }
    if (mode >= 0) {
        md_write(&w,",\"計算結果\":");
        md_write(&w,result->value);
    }
    md_write(&w,",\"根拠\":");
    write_specialized_origin(&w,&source,position.begin,position.end);
    md_write(&w,"}}");
    return complete_specialized_block(ctx,details,result,&w,reason,
                                      mode >= 0 ? "JSON_POINTER_CALCULATED" : "JSON_POINTER_SELECTED");
}

static const char *csv_extended_failure(MdCsvStatus status)
{
    switch (status) {
    case MD_CSV_NOT_RECTANGULAR: return "CSV_NOT_RECTANGULAR";
    case MD_CSV_LIMIT: return "CSV_RESOURCE_LIMIT";
    case MD_CSV_NO_MEMORY: return "CSV_READ_FAILED";
    case MD_CSV_COLUMN_NOT_FOUND: return "CSV_COLUMN_NOT_FOUND";
    case MD_CSV_DUPLICATE_COLUMN: return "CSV_DUPLICATE_COLUMN";
    case MD_CSV_DUPLICATE_KEY: return "CSV_DUPLICATE_KEY";
    case MD_CSV_EMPTY_DATA: return "CSV_EMPTY_DATA";
    default: return "CSV_INVALID";
    }
}

typedef struct {
    ChatSource source;
    MdCsvTable table;
    size_t key, value, first_row, first_column;
} CsvDocument;

typedef struct {
    const CsvDocument *document;
    size_t row;
} CsvMember;

typedef struct {
    const MdCsvTable *table;
    const size_t *rows;
    const CsvMember *members;
    size_t column;
    MdKnowledge *knowledge;
    char unit[64];
    char converted[1536];
    char text[MD_JSON_LIMIT+1u];
    const char *reason;
    char ratio_units[4][64];
    size_t ratio_count;
    MdWriter *ratios;
    bool table_units;
} CsvValues;

static bool csv_number_cell(CsvValues *values, size_t index, size_t *bytes,
                             char unit[64], char term[1536])
{
    size_t row=values->rows ? values->rows[index] : index;
    const CsvMember *member=values->members ? &values->members[row] : NULL;
    const MdCsvTable *table=member ? &member->document->table : values->table;
    const MdCsvCell *cell=member ? md_csv_cell(table,member->row,member->document->value) :
                                 md_csv_cell(table,row,values->column);
    if (!cell || !md_csv_decode(table,cell,values->text,sizeof values->text)) return false;
    unit[0] = '\0';
    *bytes = cell->decoded_bytes;
    if (md_math_canonicalize_text(values->text,*bytes,term,1536u)) return true;
    size_t end = *bytes;
    while (end && (values->text[end-1u] == ' ' || values->text[end-1u] == '\t')) --end;
    for (size_t split = end; split > 1u && end-split < 63u;) {
        --split;
        const char *tail = values->text+split;
        if (*tail == ' ' || *tail == '\t' || ((unsigned char)*tail & 0xc0u) == 0x80u)
            continue;
        bool known=values->table_units ? md_knowledge_table_unit(values->knowledge,tail,end-split,unit) :
                                        md_knowledge_unit(values->knowledge,tail,end-split,unit);
        if (known && md_math_canonicalize_text(values->text,split,term,1536u)) {
            *bytes = split;
            return true;
        }
    }
    return false;
}

static bool csv_group_unit(CsvValues *values, size_t count)
{
    bool mixed = false;
    for (size_t i = 0; i < count; ++i) {
        size_t bytes;
        char unit[64], term[1536];
        if (!csv_number_cell(values,i,&bytes,unit,term)) {
            values->reason = "STATISTICS_VALUE_INVALID";
            return false;
        }
        if (!i) memcpy(values->unit,unit,strlen(unit)+1u);
        else if ((unit[0] == '\0') != (values->unit[0] == '\0')) {
            values->reason = "CSV_STATISTICS_UNIT_MISMATCH";
            return false;
        } else if (strcmp(unit,values->unit)) mixed = true;
    }
    if (mixed) memcpy(values->unit,"unit.metre",sizeof "unit.metre");
    return true;
}

static bool csv_math_value(void *context, size_t index, const char **text, size_t *bytes)
{
    CsvValues *values = context;
    char unit[64], term[1536];
    if (!csv_number_cell(values,index,bytes,unit,term)) return false;
    *text = values->text;
    if (!strcmp(unit,values->unit)) return true;

    MdJson exact;
    MdMathResult converted = {0};
    if (!md_json_parse(&exact,term,strlen(term)) ||
        md_math_convert(values->knowledge,&exact,0,unit,values->unit,&converted) != MD_OK)
        return false;
    if (!converted.adopted) {
        values->reason = converted.reason;
        return false;
    }
    if (!md_json_parse(&exact,converted.value,strlen(converted.value))) return false;
    int amount = field(&exact,0,"値"), number = field(&exact,amount,"値");
    if (nonempty_string(&exact,number)) {
        *bytes = exact.nodes[number].text_len;
        if (*bytes >= sizeof values->converted) return false;
        memcpy(values->converted,exact.nodes[number].text,*bytes);
    } else {
        int numerator = field(&exact,amount,"分子"), denominator = field(&exact,amount,"分母");
        if (!nonempty_string(&exact,numerator) || !nonempty_string(&exact,denominator)) return false;
        int n = snprintf(values->converted,sizeof values->converted,"%s/%s",
                         exact.nodes[numerator].text,exact.nodes[denominator].text);
        if (n <= 0 || (size_t)n >= sizeof values->converted) return false;
        *bytes = (size_t)n;
    }
    *text = values->converted;

    size_t seen = 0;
    while (seen < values->ratio_count && strcmp(values->ratio_units[seen],unit)) ++seen;
    if (seen == values->ratio_count) {
        if (seen == sizeof values->ratio_units/sizeof *values->ratio_units) {
            values->reason = "SPECIALIZED_RESOURCE_LIMIT";
            return false;
        }
        if (seen) md_write(values->ratios,",");
        md_write(values->ratios,converted.evidence);
        memcpy(values->ratio_units[values->ratio_count++],unit,strlen(unit)+1u);
        if (!values->ratios->ok) {
            values->reason = "SPECIALIZED_RESOURCE_LIMIT";
            return false;
        }
    }
    return true;
}

static void write_csv_cell_range(MdWriter *w, const MdCsvCell *cell)
{
    char span[64];
    int n = cell ? snprintf(span,sizeof span,"[%zu,%zu]",cell->begin,cell->end) : -1;
    if (n <= 0 || (size_t)n >= sizeof span) { w->ok = false; return; }
    md_write(w,span);
}

static void write_csv_member(MdWriter *w,const CsvMember *member)
{
    const CsvDocument *document=member->document;
    md_write(w,"{\"資料ID\":");
    md_quote_n(w,document->source.id,strlen(document->source.id));
    if (document->first_row) {
        char anchor[128];
        int n=snprintf(anchor,sizeof anchor,",\"行\":%zu,\"キー列\":%zu,\"値列\":%zu",
                       document->first_row+member->row,document->first_column+document->key,
                       document->first_column+document->value);
        if (n<=0 || (size_t)n>=sizeof anchor) { w->ok=false; return; }
        md_write(w,anchor);
    }
    md_write(w,",\"原文位置\":[");
    write_csv_cell_range(w,md_csv_cell(&document->table,member->row,document->key));
    md_write(w,",");
    write_csv_cell_range(w,md_csv_cell(&document->table,member->row,document->value));
    md_write(w,"]}");
}

static MdStatus write_csv_groups(MdWriter *w, const MdCsvTable *table, size_t key, size_t value,
                                 const CsvMember *members,MdKnowledge *knowledge,const char **reason)
{
    MdCsvGroups groups = {0};
    MdCsvStatus status = md_csv_group(table,key,&groups);
    if (status != MD_CSV_OK) { *reason = csv_extended_failure(status); return MD_OK; }
    MdStatus evaluated = MD_OK;
    md_write(w,",\"群\":[");
    for (size_t i = 0; w->ok && i < groups.count; ++i) {
        const MdCsvGroup *group = &groups.groups[i];
        char proof[MD_WIRE_CAP];
        MdWriter ratios = {proof,0,sizeof proof,true};
        CsvValues values = {.table=table,.rows=groups.rows+group->offset,.column=value,.members=members,
                            .knowledge=knowledge,.ratios=&ratios};
        if (!csv_group_unit(&values,group->count)) {
            *reason = values.reason;
            break;
        }
        MdMathResult stats = {0};
        evaluated = md_math_statistics(group->count,csv_math_value,&values,&stats);
        if (evaluated != MD_OK || !stats.adopted) {
            *reason = values.reason ? values.reason : stats.reason;
            break;
        }
        const MdCsvCell *label = md_csv_cell(table,values.rows[0],key);
        if (!label || !md_csv_decode(table,label,values.text,sizeof values.text)) {
            w->ok = false;
            break;
        }
        if (i) md_write(w,",");
        md_write(w,"{\"キー\":");
        md_quote_n(w,values.text,label->decoded_bytes);
        md_write(w,",\"統計\":");
        md_write(w,stats.value);
        if (values.unit[0]) {
            md_write(w,",\"単位ID\":");
            md_quote_n(w,values.unit,strlen(values.unit));
            md_write(w,",\"分散の単位指数\":2");
        }
        if (ratios.len) {
            md_write(w,",\"換算根拠\":[");
            md_write(w,proof);
            md_write(w,"]");
        }
        md_write(w,",\"キーと値の原文位置列\":[");
        for (size_t k = 0; w->ok && k < group->count; ++k) {
            if (k) md_write(w,",");
            if (members) {
                write_csv_member(w,&members[values.rows[k]]);
                continue;
            }
            md_write(w,"[");
            write_csv_cell_range(w,md_csv_cell(table,values.rows[k],key));
            md_write(w,",");
            write_csv_cell_range(w,md_csv_cell(table,values.rows[k],value));
            md_write(w,"]");
        }
        md_write(w,"]}");
    }
    md_write(w,"]");
    md_csv_groups_release(&groups);
    return evaluated;
}

typedef struct { const char *text; size_t size; } CsvName;

typedef struct {
    CsvDocument *documents;
    CsvMember *members;
    char *keys;
    MdCsvTable index;
    size_t count;
} CsvSelection;

static void release_csv_selection(CsvSelection *selection)
{
    md_csv_release(&selection->index);
    if (selection->documents)
        for (size_t i=0;i<selection->count;++i) md_csv_release(&selection->documents[i].table);
    free(selection->documents);
    free(selection->members);
    free(selection->keys);
    *selection=(CsvSelection){0};
}

static MdStatus csv_selection_documents(const RequestContext *ctx,CsvSelection *selection,
                                        const ChatSource *single,const char **reason)
{
    const MdRecorded *records[DOCUMENT_COLLECTION_LIMIT];
    size_t count=1;
    MdStatus status=single ? MD_OK : attached_records(ctx,true,records,&count,reason);
    if (status!=MD_OK || !count) return status;
    if (count>MD_PURPOSE_DOCUMENTS) { *reason="SPECIALIZED_RESOURCE_LIMIT"; return MD_OK; }
    selection->count=count;
    selection->documents=calloc(count,sizeof *selection->documents);
    if (!selection->documents) return MD_ERROR;
    for (size_t i=0;i<count;++i) {
        CsvDocument *doc=&selection->documents[i];
        if (single) doc->source=*single;
        else if (!read_attached_source(ctx,records[count-i-1u],&doc->source)) return MD_ERROR;
    }
    return MD_OK;
}

static MdCsvStatus csv_document_table(CsvDocument *doc,MdCsvTextMode mode,CsvName key,CsvName amount,
                                      bool sparse_headers)
{
    const ChatSource *source=&doc->source;
    MdCsvStatus parsed=md_csv_parse(source->text,source->length,source->begin,source->end,mode,&doc->table);
    doc->table.sparse_headers=sparse_headers;
    if (parsed==MD_CSV_OK && key.text) parsed=md_csv_column(&doc->table,key.text,key.size,&doc->key);
    if (parsed==MD_CSV_OK) parsed=md_csv_column(&doc->table,amount.text,amount.size,&doc->value);
    if (parsed==MD_CSV_OK && !key.text) doc->key=doc->value;
    return parsed;
}

static bool csv_document_coordinates(CsvDocument *doc)
{
    const ChatSource *source=&doc->source;
    int p=source->literal || source->derived ? -1 :
          field(&source->saved,field(&source->saved,field(&source->saved,0,"本体"),"資料"),"資料構造");
    if (p<0) return true;
    MdDocumentProjection projection;
    if (!md_document_projection_read(&source->saved,p,&projection)) return false;
    doc->first_row=projection.first_row;
    doc->first_column=projection.first_column;
    return true;
}

static bool csv_key_matches(const MdCsvTable *table,size_t row,size_t column,CsvName value,char *decoded)
{
    const MdCsvCell *cell=md_csv_cell(table,row,column);
    return cell->decoded_bytes==value.size &&
           md_csv_decode(table,cell,decoded,MD_TEXT_LIMIT+1u) &&
           !memcmp(decoded,value.text,value.size);
}

/* Keep exact values and source coordinates in their original table. The
   common index stores only keys and their corresponding source rows. */
static MdStatus csv_selection_index(CsvSelection *selection,MdCsvTextMode mode,
                                    CsvName group,CsvName amount,
                                    CsvName filter_column,CsvName filter_value,const char **reason)
{
    const size_t count=selection->count;
    selection->members=calloc(MD_CSV_ROW_LIMIT,sizeof *selection->members);
    size_t capacity=3u*MD_CSV_ROW_LIMIT+16u;
    for (size_t i=0;i<count;++i) {
        size_t bytes=selection->documents[i].source.end-selection->documents[i].source.begin;
        if (bytes>MD_CSV_SOURCE_LIMIT) { *reason="CSV_RESOURCE_LIMIT"; return MD_OK; }
        capacity+=2u*bytes;
    }
    selection->keys=malloc(capacity);
    if (!selection->members || !selection->keys) return MD_ERROR;
    MdWriter key_text={selection->keys,0,capacity,true};
    md_write(&key_text,"key\n");
    size_t member=1;
    for (size_t i=0;i<count;++i) {
        CsvDocument *doc=&selection->documents[i];
        size_t filter=0;
        MdCsvStatus parsed=csv_document_table(doc,mode,group,amount,false);
        if (parsed==MD_CSV_OK && filter_column.text)
            parsed=md_csv_column(&doc->table,filter_column.text,filter_column.size,&filter);
        if (parsed!=MD_CSV_OK) { *reason=csv_extended_failure(parsed); return MD_OK; }
        if (doc->key==doc->value) { *reason="CSV_STATISTICS_SAME_COLUMN"; return MD_OK; }
        if (!csv_document_coordinates(doc)) return MD_ERROR;
        for (size_t row=1;row<doc->table.rows;++row) {
            char key[MD_TEXT_LIMIT+1u];
            if (filter_column.text && !csv_key_matches(&doc->table,row,filter,filter_value,key)) continue;
            const MdCsvCell *cell=md_csv_cell(&doc->table,row,doc->key);
            if (!md_csv_decode(&doc->table,cell,key,sizeof key)) return MD_ERROR;
            if (member==MD_CSV_ROW_LIMIT) { *reason="CSV_RESOURCE_LIMIT"; return MD_OK; }
            md_write(&key_text,"\"");
            for (size_t k=0;key_text.ok && k<cell->decoded_bytes;++k) {
                char byte[2]={key[k],0};
                md_write(&key_text,byte);
                if (key[k]=='"') md_write(&key_text,"\"");
            }
            md_write(&key_text,"\"\n");
            selection->members[member++]=(CsvMember){doc,row};
        }
    }
    if (filter_column.text && member==1u) {
        *reason="CSV_FILTER_NO_MATCH";
        return MD_OK;
    }
    if (!key_text.ok) { *reason="CSV_RESOURCE_LIMIT"; return MD_OK; }
    MdCsvStatus parsed=md_csv_parse(selection->keys,key_text.len,0,key_text.len,mode,&selection->index);
    if (parsed!=MD_CSV_OK) { *reason=csv_extended_failure(parsed); return MD_OK; }
    return selection->index.rows==member ? MD_OK : MD_ERROR;
}

static void csv_selection_origins(MdWriter *w,const CsvSelection *selection,bool seal)
{
    md_write(w,"[");
    for (size_t i=0;i<selection->count;++i) {
        const CsvDocument *doc=&selection->documents[i];
        if (i) md_write(w,",");
        char digest[65];
        if (seal && !md_artifact_sha256(doc->source.text,doc->source.length,digest)) {
            w->ok=false;
            return;
        }
        write_specialized_origin_sealed(w,&doc->source,doc->table.begin,doc->table.end,seal ? digest : NULL);
    }
    md_write(w,"]");
}

static void csv_selection_dependencies(DecisionDetails *details,const CsvSelection *selection)
{
    for (size_t i=0;i<selection->count;++i)
        if (!selection->documents[i].source.literal && !selection->documents[i].source.derived)
            details->source_ids[i]=selection->documents[i].source.id;
}

static MdStatus csv_collection_groups(const RequestContext *ctx,const MdChatSpan inputs[2],const MdChatSpan *filter,
                                      DecisionDetails *details,MdMathResult *result,const char **reason)
{
    CsvSelection selection={0};
    MdStatus status=csv_selection_documents(ctx,&selection,NULL,reason);
    if (status!=MD_OK || !selection.documents) goto done;
    const CsvName group={ctx->source+inputs[0].begin,inputs[0].end-inputs[0].begin};
    const CsvName amount={ctx->source+inputs[1].begin,inputs[1].end-inputs[1].begin};
    const CsvName key=filter ? (CsvName){ctx->source+filter->begin,filter->end-filter->begin} : (CsvName){0};
    status=csv_selection_index(&selection,ctx->csv_text,group,amount,filter?group:(CsvName){0},key,reason);
    if (status!=MD_OK || *reason) {
        if (status==MD_OK && *reason && !strcmp(*reason,"CSV_FILTER_NO_MATCH"))
            csv_selection_dependencies(details,&selection);
        goto done;
    }
    MdWriter w={details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"根拠\":");
    csv_selection_origins(&w,&selection,false);
    md_write(&w,",\"指定列\":[");
    md_quote_n(&w,ctx->source+inputs[0].begin,inputs[0].end-inputs[0].begin);
    md_write(&w,",");
    md_quote_n(&w,ctx->source+inputs[1].begin,inputs[1].end-inputs[1].begin);
    md_write(&w,"]");
    if (filter) {
        md_write(&w,",\"抽出キー\":");
        md_quote_n(&w,ctx->source+filter->begin,filter->end-filter->begin);
    }
    *reason=NULL;
    status=write_csv_groups(&w,&selection.index,0,0,selection.members,ctx->knowledge,reason);
    md_write(&w,"}}");
    if (status==MD_OK && !*reason) {
        status=complete_specialized_block(ctx,details,result,&w,reason,"CSV_GROUPED");
        if (result->adopted) csv_selection_dependencies(details,&selection);
    } else details->quote[0]='\0';
done:
    release_csv_selection(&selection);
    return status;
}

static void write_csv_unmatched(MdWriter *w, const MdCsvTable *table, const size_t *rows,
                                size_t count, size_t key)
{
    md_write(w,"[");
    for (size_t i = 0; w->ok && i < count; ++i) {
        if (i) md_write(w,",");
        md_write(w,"{\"行\":");
        write_csv_row(w,table,rows[i],false);
        md_write(w,",\"キー位置\":");
        write_csv_cell_range(w,md_csv_cell(table,rows[i],key));
        md_write(w,"}");
    }
    md_write(w,"]");
}

static void write_csv_join(MdWriter *w, const MdCsvTable *left, size_t left_key,
                            const MdCsvTable *right, size_t right_key, const char **reason)
{
    MdCsvJoin join = {0};
    MdCsvStatus status = md_csv_inner_join(left,left_key,right,right_key,&join);
    if (status != MD_CSV_OK) { *reason = csv_extended_failure(status); return; }
    md_write(w,",\"見出し\":[");
    write_csv_row(w,left,0,false);
    md_write(w,",");
    write_csv_row(w,right,0,false);
    md_write(w,"],\"結合行\":[");
    for (size_t i = 0; w->ok && i < join.count; ++i) {
        const MdCsvPair *pair = &join.pairs[i];
        if (i) md_write(w,",");
        md_write(w,"{\"左\":");
        write_csv_row(w,left,pair->left_row,false);
        md_write(w,",\"右\":");
        write_csv_row(w,right,pair->right_row,false);
        md_write(w,",\"左右キー位置\":[");
        write_csv_cell_range(w,md_csv_cell(left,pair->left_row,left_key));
        md_write(w,",");
        write_csv_cell_range(w,md_csv_cell(right,pair->right_row,right_key));
        md_write(w,"]}");
    }
    md_write(w,"],\"左未結合\":");
    write_csv_unmatched(w,left,join.unmatched_left,join.unmatched_left_count,left_key);
    md_write(w,",\"右未結合\":");
    write_csv_unmatched(w,right,join.unmatched_right,join.unmatched_right_count,right_key);
    md_csv_join_release(&join);
}

static bool csv_filter_arguments(const RequestContext *ctx,const MdJson *j,int op,int right,
                                 MdChatSpan inputs[2],MdChatSpan *filter)
{
    int spans=field(j,op,"入力位置列");
    if (!object_size(j,right,2) || !str_is(j,field(j,right,"種別"),"原文") ||
        !kind(j,spans,MD_JSON_ARRAY) || children(j,spans)!=2) return false;
    int list=j->nodes[spans].child;
    int nodes[3]={list,j->nodes[list].next,field(j,right,"原文位置")};
    MdChatSpan *const roles[3]={&inputs[0],&inputs[1],filter};
    for (size_t i=0;i<3u;++i) {
        MdChatSpan *span=roles[i];
        if (!span_value(j,nodes[i],ctx->source,ctx->source_len,&span->begin,&span->end) ||
            span->begin<ctx->begin || span->end>ctx->end) return false;
        for (size_t prior=0;prior<i;++prior)
            if (span->begin<roles[prior]->end && roles[prior]->begin<span->end) return false;
    }
    return true;
}

static bool selected_table_text(const RequestContext *ctx,MdChatSpan span,
                                CsvName *name,char decoded[MD_TEXT_LIMIT+1u])
{
    *name=(CsvName){ctx->source+span.begin,span.end-span.begin};
    if (!span.begin || span.end>=ctx->source_len ||
        ctx->source[span.begin-1u]!='"' || ctx->source[span.end]!='"') return true;
    MdJson string;
    if (!md_json_parse_document(&string,ctx->source+span.begin-1u,name->size+2u,NULL) ||
        !kind(&string,0,MD_JSON_STRING) || string.nodes[0].text_len>MD_TEXT_LIMIT) return false;
    const MdJsonNode *value=&string.nodes[0];
    memcpy(decoded,value->text,value->text_len+1u);
    *name=(CsvName){decoded,value->text_len};
    return true;
}

static MdStatus named_table_source(const RequestContext *ctx,const MdJson *j,int ref,
                                   ChatSource *source,DecisionDetails *details,const char **reason)
{
    size_t begin,end;
    if (!object_size(j,ref,2u) || !str_is(j,field(j,ref,"種別"),"原文") ||
        !span_value(j,field(j,ref,"原文位置"),ctx->source,ctx->source_len,&begin,&end) ||
        begin<ctx->begin || end>ctx->end) return MD_REJECTED;
    char decoded[MD_TEXT_LIMIT+1u];
    CsvName requested;
    if (!selected_table_text(ctx,(MdChatSpan){begin,end},&requested,decoded)) return MD_REJECTED;
    const MdRecorded *selected=NULL;
    size_t visible=chat_judgment_horizon(ctx,NULL);
    MdJson saved;
    for (size_t k=visible;k;--k) {
        const MdRecorded *r=&ctx->records[k-1u];
        if (r->topic_break) break;
        if (!r->active || r->kind!=MD_SAVE_EVIDENCE || !r->wire) continue;
        if (!md_json_parse(&saved,r->wire,strlen(r->wire)) ||
            !header(&saved,"根拠",r->id,ctx->scope)) return MD_ERROR;
        if (!str_is(&saved,field(&saved,field(&saved,0,"本体"),"情報源区分"),"資料入力")) continue;
        MdDocumentView view;
        if (!md_document_read(&saved,&view)) continue;
        if (view.label->text_len!=requested.size ||
            memcmp(view.label->text,requested.text,requested.size)) continue;
        if (selected) {
            *reason="DOCUMENT_NAME_AMBIGUOUS";
            return MD_OK;
        }
        selected=r;
    }
    if (!selected) {
        *reason="DOCUMENT_NOT_AVAILABLE";
        return MD_OK;
    }
    if (!read_attached_source(ctx,selected,source)) return MD_ERROR;
    details->document_id=selected->id;
    return MD_OK;
}


static const char table_join_capability[]="json-table-inner-join";
static const char table_join_report[]="table-join.jsonl";

static void write_join_size(MdWriter *w,size_t number)
{
    char text[32];
    int bytes=snprintf(text,sizeof text,"%zu",number);
    if (bytes<1 || (size_t)bytes>=sizeof text) { w->ok=false; return; }
    md_write(w,text);
}

static void write_join_counts(MdWriter *w,const MdCsvJoin *join)
{
    md_write(w,"\"件数\":");
    write_join_size(w,join->count);
    md_write(w,",\"左未一致件数\":");
    write_join_size(w,join->unmatched_left_count);
    md_write(w,",\"右未一致件数\":");
    write_join_size(w,join->unmatched_right_count);
}

static void write_json_table_span(MdWriter *w,const char *source,size_t begin,size_t end)
{
    size_t bytes=end-begin;
    char digest[65], range[64];
    int length=snprintf(range,sizeof range,"[%zu,%zu]",begin,end);
    if (length<1 || (size_t)length>=sizeof range || !md_artifact_sha256(source+begin,bytes,digest)) {
        w->ok=false;
        return;
    }
    md_write(w,"\"原文位置\":");
    md_write(w,range);
    md_write(w,",\"SHA256\":");
    md_quote_n(w,digest,64u);
}

static void write_join_cell(MdWriter *w,const MdCsvTable *table,const MdCsvCell *cell,
                            const char *prefix,char *text,size_t capacity)
{
    if (prefix) {
        size_t prefix_bytes=strlen(prefix);
        if (prefix_bytes>=capacity || !md_csv_decode(table,cell,text+prefix_bytes,capacity-prefix_bytes)) {
            w->ok=false;
            return;
        }
        memcpy(text,prefix,prefix_bytes);
        md_quote_n(w,text,prefix_bytes+cell->decoded_bytes);
    } else {
        if (!md_csv_decode(table,cell,text,capacity)) { w->ok=false; return; }
        md_quote_n(w,text,cell->decoded_bytes);
    }
}

static void write_join_proof(MdWriter *w,const MdCsvTable *table,const MdCsvCell *cell)
{
    md_write(w,"{");
    write_json_table_span(w,table->source,cell->begin,cell->end);
    md_write(w,"}");
}

static void write_join_row(MdWriter *w,const MdCsvTable tables[2],const size_t rows[2],
                           bool evidence,char *text,size_t capacity)
{
    md_write(w,"[");
    for (size_t side=0; side<2u && w->ok; ++side) {
        const MdCsvTable *table=&tables[side];
        for (size_t col=0; col<table->columns && w->ok; ++col) {
            const MdCsvCell *cell=md_csv_cell(table,rows[side],col);
            if (!cell) { w->ok=false; return; }
            if (side || col) md_write(w,",");
            if (evidence) write_join_proof(w,table,cell);
            else {
                const char *prefix=rows[side] ? NULL : side ? "right." : "left.";
                write_join_cell(w,table,cell,prefix,text,capacity);
            }
        }
    }
    md_write(w,"]");
}

static void write_json_join_unmatched(MdWriter *w,const MdCsvTable *table,size_t key,
                                      const size_t *rows,size_t count,char *text,size_t capacity)
{
    md_write(w,"[");
    for (size_t i=0; i<count && w->ok; ++i) {
        const MdCsvCell *cell=md_csv_cell(table,rows[i],key);
        if (!cell) { w->ok=false; return; }
        if (i) md_write(w,",");
        md_write(w,"{\"行\":");
        write_join_size(w,rows[i]-1u);
        md_write(w,",\"キー\":");
        write_join_cell(w,table,cell,NULL,text,capacity);
        md_write(w,",\"根拠\":");
        write_join_proof(w,table,cell);
        md_write(w,"}");
    }
    md_write(w,"]");
}

static void write_json_join_origin(MdWriter *w,const ChatSource *source)
{
    char digest[65];
    if (!md_artifact_sha256(source->text,source->length,digest)) { w->ok=false; return; }
    md_write(w,"\"根拠\":[");
    write_specialized_origin_sealed(w,source,source->begin,source->end,digest);
    md_write(w,"]");
}

static void write_json_table_join(MdWriter *w,const ChatSource *source,const MdCsvTable tables[2],
                                  const CsvName names[2],const size_t keys[2],const MdCsvJoin *join,
                                  char *text,size_t capacity)
{
    char digest[65];
    if (!md_artifact_sha256(source->text+source->begin,source->end-source->begin,digest)) {
        w->ok=false;
        return;
    }
    md_write(w,"{");
    write_join_counts(w,join);
    md_write(w,",\"指定列\":[");
    md_quote_n(w,names[0].text,names[0].size);
    md_write(w,",");
    md_quote_n(w,names[1].text,names[1].size);
    md_write(w,"],\"表SHA256\":");
    md_quote_n(w,digest,64u);
    md_write(w,",\"入力表\":[{\"側\":\"left\",");
    write_json_table_span(w,source->text,tables[0].begin,tables[0].end);
    md_write(w,"},{\"側\":\"right\",");
    write_json_table_span(w,source->text,tables[1].begin,tables[1].end);
    md_write(w,"}],");
    write_json_join_origin(w,source);
    md_write(w,",\"表\":{\"columns\":");
    write_join_row(w,tables,(const size_t[]){0,0},false,text,capacity);
    md_write(w,",\"rows\":[");
    for (size_t i=0; i<join->count && w->ok; ++i) {
        if (i) md_write(w,",");
        const MdCsvPair pair=join->pairs[i];
        write_join_row(w,tables,(const size_t[]){pair.left_row,pair.right_row},false,text,capacity);
    }
    md_write(w,"]},\"結合元行\":[");
    for (size_t i=0; i<join->count && w->ok; ++i) {
        if (i) md_write(w,",");
        md_write(w,"{\"左\":");
        write_join_size(w,join->pairs[i].left_row-1u);
        md_write(w,",\"右\":");
        write_join_size(w,join->pairs[i].right_row-1u);
        md_write(w,"}");
    }
    md_write(w,"],\"左のみ\":");
    write_json_join_unmatched(w,&tables[0],keys[0],join->unmatched_left,join->unmatched_left_count,text,capacity);
    md_write(w,",\"右のみ\":");
    write_json_join_unmatched(w,&tables[1],keys[1],join->unmatched_right,join->unmatched_right_count,text,capacity);
    md_write(w,",\"セル証拠\":{\"列\":");
    write_join_row(w,tables,(const size_t[]){0,0},true,text,capacity);
    md_write(w,",\"行\":[");
    for (size_t i=0; i<join->count && w->ok; ++i) {
        if (i) md_write(w,",");
        const MdCsvPair pair=join->pairs[i];
        write_join_row(w,tables,(const size_t[]){pair.left_row,pair.right_row},true,text,capacity);
    }
    md_write(w,"]}}");
}

static MdStatus publish_json_table_join(const RequestContext *ctx,const ChatSource *source,
                                        const MdCsvTable tables[2],const CsvName names[2],
                                        const size_t keys[2],const MdCsvJoin *join,
                                        DecisionDetails *details,MdMathResult *result,const char **reason)
{
    char *payload=malloc(MD_BINARY_OUTPUT_LIMIT+1u);
    size_t text_capacity=source->end-source->begin+7u;
    char *text=malloc(text_capacity);
    if (!payload || !text) { free(payload); free(text); return MD_ERROR; }
    MdWriter report={payload,0,MD_BINARY_OUTPUT_LIMIT+1u,true};
    md_write(&report,"{\"版\":1,\"判断ID\":");
    md_quote_n(&report,ctx->jid,strlen(ctx->jid));
    md_write(&report,",\"報告\":");
    size_t report_start=report.len;
    write_json_table_join(&report,source,tables,names,keys,join,text,text_capacity);
    free(text);
    MdWriter output={details->quote,0,sizeof details->quote,true};
    *reason="SPECIALIZED_RESOURCE_LIMIT";
    if (report.ok && report.len-report_start<output.cap) {
        md_write(&output,"{\"種別\":\"JSON\",\"値\":");
        md_write(&output,payload+report_start);
        md_write(&output,"}");
        MdStatus status=complete_specialized_block(ctx,details,result,&output,reason,"JSON_TABLE_JOINED");
        if (status!=MD_OK || result->adopted) { free(payload); return status; }
    }
    md_write(&report,"}\n");
    if (!report.ok || !matches_binary_result(ctx,payload,report.len)) { free(payload); return MD_OK; }
    /* Reuse the document grammar for a complete report that exceeds the
       journal-line parser's budget. Each node uses at least two input bytes
       on average because adjacent values need separators or delimiters. */
    const size_t nodes=report.len/2u+1u;
    MdJsonStorage check={
        .nodes=malloc(nodes*sizeof(MdJsonNode)),.arena=malloc(report.len+1u),
        .node_cap=nodes,.arena_cap=report.len+1u,.byte_cap=MD_BINARY_OUTPUT_LIMIT,.depth_limit=64u
    };
    if (!check.nodes || !check.arena) {
        free(check.nodes);
        free(check.arena);
        free(payload);
        return MD_ERROR;
    }
    MdJsonParseStatus parsed=md_json_parse_document_into(&check,payload,report.len,NULL);
    free(check.nodes);
    free(check.arena);
    if (parsed!=MD_JSON_PARSE_OK) { free(payload); return parsed==MD_JSON_PARSE_LIMIT ? MD_OK : MD_ERROR; }

    output=(MdWriter){details->quote,0,sizeof details->quote,true};
    md_write(&output,"{\"種別\":\"JSON\",\"値\":{");
    write_join_counts(&output,join);
    md_write(&output,",");
    write_json_join_origin(&output,source);
    if (!record_binary_output(&output,table_join_report,payload,report.len,NULL)) output.ok=false;
    md_write(&output,"}}");
    MdStatus status=complete_specialized_block(ctx,details,result,&output,reason,"JSON_TABLE_JOINED");
    if (status==MD_OK && result->adopted && ctx->binary_output && !ctx->rechecking)
        *ctx->binary_output=(MdBinaryOutput){payload,report.len};
    else free(payload);
    return status;
}

static MdStatus evaluate_json_table_join(const RequestContext *ctx,const MdJson *j,int op,
                                         DecisionDetails *details,MdMathResult *result,const char **reason)
{
    MdChatSpan spans[2];
    size_t count;
    int ref=field(j,op,"参照"), mode=field(j,op,"計算種別");
    bool named=str_is(j,mode,"資料名");
    int type=field(j,ref,"種別");
    if (!(ctx->input_profile->surface.c70_revision >= 25) || !specialized_inputs(ctx,j,op,spans,&count) || count!=2u ||
        (mode>=0 && !named) || !object_size(j,op,3u+(size_t)named) ||
        !(str_is(j,type,"原文") || str_is(j,type,"資料"))) return MD_REJECTED;
    ChatSource source={0};
    MdStatus resolved=named ? named_table_source(ctx,j,ref,&source,details,reason) :
                             chat_source(ctx,j,ref,&source,details,reason);
    if (resolved!=MD_OK || !source.text) return resolved;
    CsvName names[2];
    char decoded[2][MD_TEXT_LIMIT+1u];
    for (size_t i=0; i<2u; ++i) {
        if (!selected_table_text(ctx,spans[i],&names[i],decoded[i])) {
            *reason="JSON_TABLE_INVALID";
            return MD_OK;
        }
    }
    MdCsvTable tables[2]={{0},{0}};
    MdCsvStatus status=md_json_table_pair_parse(source.text,source.length,source.begin,source.end,
                                                &tables[0],&tables[1]);
    const bool invalid_table=status==MD_CSV_INVALID || status==MD_CSV_NOT_RECTANGULAR;
    size_t keys[2];
    for (size_t i=0; i<2u && status==MD_CSV_OK; ++i)
        status=md_csv_column(&tables[i],names[i].text,names[i].size,&keys[i]);
    MdCsvJoin join={0};
    if (status==MD_CSV_OK)
        status=md_csv_inner_join(&tables[0],keys[0],&tables[1],keys[1],&join);
    MdStatus outcome=MD_OK;
    if (status==MD_CSV_OK)
        outcome=publish_json_table_join(ctx,&source,tables,names,keys,&join,details,result,reason);
    else if (status==MD_CSV_NO_MEMORY) outcome=MD_ERROR;
    else if (status==MD_CSV_LIMIT) *reason="SPECIALIZED_RESOURCE_LIMIT";
    else *reason=invalid_table ? "JSON_TABLE_INVALID" : csv_extended_failure(status);
    md_csv_join_release(&join);
    md_csv_release(&tables[1]);
    md_csv_release(&tables[0]);
    return outcome;
}

static MdStatus explain_table_join_record(const MdRecorded *prior,
                                           const MdJson *saved,int body,DecisionDetails *details,
                                           const char **reason)
{
    int value=-1;
    int descriptor=report_descriptor(saved,body,&value,table_join_report);
    int rows=field(saved,value,"件数"), left=field(saved,value,"左未一致件数"),
        right=field(saved,value,"右未一致件数");
    if (!(kind(saved,rows,MD_JSON_NUMBER) && kind(saved,left,MD_JSON_NUMBER) &&
          kind(saved,right,MD_JSON_NUMBER)) ||
        !kind(saved,field(saved,value,"根拠"),MD_JSON_ARRAY)) return MD_ERROR;
    if (descriptor>=0 && !verify_binary_descriptor(prior,saved,descriptor)) return MD_ERROR;

    MdWriter w={details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"元判断\":");
    md_quote_n(&w,prior->id,strlen(prior->id));
    md_write(&w,",\"件数\":");
    md_write_json(&w,saved,rows);
    md_write(&w,",\"左未一致件数\":");
    md_write_json(&w,saved,left);
    md_write(&w,",\"右未一致件数\":");
    md_write_json(&w,saved,right);
    md_write(&w,",\"結合方法\":");
    const char *method="左右の指定列で、文字列として同じキーを持つ行を結合しました。未一致の行は元のキーを確認できます。";
    md_quote_n(&w,method,strlen(method));

    if (descriptor>=0) {
        md_write(&w,",\"記録参照\":");
        md_write_json(&w,saved,descriptor);
        md_write(&w,"}}");
    } else {
        const size_t summary_bytes=w.len;
        md_write(&w,",\"報告\":");
        md_write_json(&w,saved,value);
        md_write(&w,"}}");
        MdJson check;
        if (!w.ok || w.len>MD_WIRE_CAP-1900u ||
            !md_json_parse(&check,w.buf,w.len) || check.count>MD_JSON_NODES-85u) {
            w.len=summary_bytes;
            w.buf[w.len]='\0';
            w.ok=true;
            md_write(&w,",\"根拠\":");
            md_write_json(&w,saved,field(saved,value,"根拠"));
            md_write(&w,"}}");
        }
    }
    finish_chat_history(prior->id,&w,false,details,reason);
    if (details->quote[0]) {
        details->capability_id=table_join_capability;
        details->capability_version="1";
        *reason="CHAT_EXPLANATION_READY";
    }
    return MD_OK;
}

static const char csv_diff_capability[]="csv-keyed-comparison";
static const char json_diff_capability[]="json-table-keyed-comparison";
static const char structure_diff_capability[]="json-structural-comparison";
static const char table_diff_report[]="table-diff.jsonl";
static const char table_diff_projection[]="table-changes.json";
static const char structure_diff_report[]="json-structure-diff.jsonl";
static const char structure_diff_projection[]="json-differences.json";

static bool table_diff_id(const char *capability)
{
    return capability && (!strcmp(capability,csv_diff_capability) || !strcmp(capability,json_diff_capability) ||
                          !strcmp(capability,structure_diff_capability));
}

typedef struct {
    const MdCsvTable *tables;
    const MdCsvDiff *result;
    MdWriter changes, proof;
    char *text;
    size_t text_capacity, count;
    bool json, wrapped;
} TableDiffWriter;

static void write_diff_value(MdWriter *w,TableDiffWriter *view,size_t side,size_t row,size_t column)
{
    const MdCsvTable *table=&view->tables[side];
    const MdCsvCell *cell=md_csv_cell(table,row,column);
    if (!cell) { w->ok=false; return; }
    write_join_cell(w,table,cell,NULL,view->text,view->text_capacity);
}

static void write_diff_range(MdWriter *w,size_t begin,size_t end)
{
    md_write(w,"[");
    write_join_size(w,begin);
    md_write(w,",");
    write_join_size(w,end);
    md_write(w,"]");
}

static void write_json_diff_span(MdWriter *w,const char *source,size_t length,size_t begin,size_t end)
{
    char digest[65];
    if (end<begin || end>length || !md_artifact_sha256(source+begin,end-begin,digest)) {
        w->ok=false;
        return;
    }
    md_write(w,"{\"source_start\":"); write_join_size(w,begin);
    md_write(w,",\"source_end\":"); write_join_size(w,end);
    md_write(w,",\"source_sha256\":"); md_quote_n(w,digest,64u);
    md_write(w,"}");
}

static void write_json_diff_side(MdWriter *w,const MdCsvTable *table,size_t row,size_t column)
{
    if (!row) { md_write(w,"null"); return; }
    size_t begin,end;
    if (column==SIZE_MAX) {
        if (!md_csv_row_span(table,row,&begin,&end)) { w->ok=false; return; }
    } else {
        const MdCsvCell *cell=md_csv_cell(table,row,column);
        if (!cell) { w->ok=false; return; }
        begin=cell->begin; end=cell->end;
    }
    write_json_diff_span(w,table->source,table->length,begin,end);
}

static void write_json_diff_pointer(MdWriter *w,size_t row,size_t column,const char *prefix)
{
    if (!row) { md_write(w,"null"); return; }
    char path[72];
    int n=column==SIZE_MAX ? snprintf(path,sizeof path,"%s/rows/%zu",prefix,row-1u) :
                            snprintf(path,sizeof path,"%s/rows/%zu/%zu",prefix,row-1u,column);
    if (n<0 || (size_t)n>=sizeof path) { w->ok=false; return; }
    md_quote_n(w,path,(size_t)n);
}

static void write_diff_proof_side(MdWriter *w,const MdCsvTable *table,size_t row,size_t key,size_t column)
{
    if (!row) { md_write(w,"null"); return; }
    md_write(w,"{\"行\":"); write_join_size(w,row);
    md_write(w,",\"キー位置\":"); write_csv_cell_range(w,md_csv_cell(table,row,key));
    md_write(w,",\"セル位置\":[");
    if (column==SIZE_MAX) {
        for (size_t i=0;i<table->columns;++i) {
            if (i) md_write(w,",");
            write_csv_cell_range(w,md_csv_cell(table,row,i));
        }
    } else write_csv_cell_range(w,md_csv_cell(table,row,column));
    md_write(w,"]}");
}

static MdCsvStatus write_table_change(void *context,const MdCsvChange *change)
{
    TableDiffWriter *view=context;
    MdWriter *w=&view->changes,*proof=&view->proof;
    size_t rows[]={change->left_row,change->right_row};
    const bool changed=change->kind==MD_CSV_CELL_CHANGED;
    const size_t side=rows[0] ? 0u : 1u, key=view->result->key_column;
    const char *kind=changed ? "CELL_CHANGED" :
                     change->kind==MD_CSV_ROW_REMOVED ? "ROW_REMOVED" : "ROW_ADDED";
    if (view->json && view->count>=4096u) return MD_CSV_LIMIT;
    if (view->count++) { md_write(w,","); md_write(proof,","); }
    md_write(w,view->json ? "{\"change\":" : "{\"kind\":");
    md_quote_n(w,kind,strlen(kind));
    md_write(w,",\"key\":");
    write_diff_value(w,view,side,rows[side],key);
    if (changed || view->json) {
        md_write(w,",\"column\":");
        if (changed) write_diff_value(w,view,0,0,change->column);
        else md_write(w,"null");
    }
    if (view->json) {
        md_write(w,",\"left_value\":");
        if (changed) write_diff_value(w,view,0,rows[0],change->column);
        else md_write(w,"null");
        md_write(w,",\"right_value\":");
        if (changed) write_diff_value(w,view,1,rows[1],change->column);
        else md_write(w,"null");
        md_write(w,",\"left_pointer\":");
        write_json_diff_pointer(w,rows[0],change->column,view->wrapped ? "/left" : "");
        md_write(w,",\"right_pointer\":");
        write_json_diff_pointer(w,rows[1],change->column,view->wrapped ? "/right" : "");
        md_write(w,",\"left\":");
        write_json_diff_side(w,&view->tables[0],rows[0],change->column);
        md_write(w,",\"right\":");
        write_json_diff_side(w,&view->tables[1],rows[1],change->column);
    } else if (changed) {
        md_write(w,",\"left\":"); write_diff_value(w,view,0,rows[0],change->column);
        md_write(w,",\"right\":"); write_diff_value(w,view,1,rows[1],change->column);
    } else {
        md_write(w,",\"row\":[");
        for (size_t column=0;column<view->tables[side].columns;++column) {
            if (column) md_write(w,",");
            write_diff_value(w,view,side,rows[side],column);
        }
        md_write(w,"]");
    }
    md_write(w,"}");
    md_write(proof,"[");
    write_diff_proof_side(proof,&view->tables[0],rows[0],key,change->column);
    md_write(proof,",");
    write_diff_proof_side(proof,&view->tables[1],rows[1],key,change->column);
    md_write(proof,"]");
    return w->ok && proof->ok ? MD_CSV_OK : MD_CSV_LIMIT;
}

static void write_diff_sources(MdWriter *w,const ChatSource sources[2],const MdCsvTable tables[2],size_t key)
{
    md_write(w,"\"根拠\":[");
    for (size_t i=0;i<2u;++i) {
        const ChatSource *source=&sources[i];
        const MdCsvTable *table=&tables[i];
        const MdCsvCell *header=md_csv_cell(table,0,key);
        char content[65], selected[65];
        if (!header || !md_artifact_sha256(source->text,source->length,content) ||
            !md_artifact_sha256(table->source+table->begin,table->end-table->begin,selected)) {
            w->ok=false;
            return;
        }
        if (i) md_write(w,",");
        md_write(w,"{\"資料ID\":"); md_quote_n(w,source->id,strlen(source->id));
        if (source->citation) {
            md_write(w,",\"出所\":"); md_quote_n(w,source->citation,strlen(source->citation));
        }
        write_language_span(w,"原文位置",(MdChatSpan){table->begin,table->end});
        md_write(w,",\"内容SHA256\":"); md_quote_n(w,content,64u);
        md_write(w,",\"表SHA256\":"); md_quote_n(w,selected,64u);
        md_write(w,",\"キー列位置\":"); write_diff_range(w,header->begin,header->end);
        md_write(w,"}");
    }
    md_write(w,"]");
}

static void write_diff_summary(MdWriter *w,const TableDiffWriter *view,const ChatSource sources[2],
                               const CsvName *name)
{
    const MdCsvDiff *diff=view->result;
    md_write(w,view->json ? "\"比較種別\":\"JSON表\"" : "\"比較種別\":\"CSV\"");
    md_write(w,",\"key_column\":"); md_quote_n(w,name->text,name->size);
    md_write(w,diff->count ? ",\"equal\":false" : ",\"equal\":true");
    md_write(w,",\"件数\":"); write_join_size(w,diff->count);
    md_write(w,",");
    write_diff_sources(w,sources,view->tables,diff->key_column);
}

/* The payload contains a complete result and its summary prefix. The
   judgment can either embed it or name the same sealed report. */
static MdStatus publish_document_output(const RequestContext *ctx,MdWriter report,size_t start,size_t summary_end,
                                    const char *filename,const char *success,DecisionDetails *details,
                                    MdMathResult *result,const char **reason)
{
    char *payload=report.buf;
    MdStatus status=MD_OK;
    *reason="SPECIALIZED_RESOURCE_LIMIT";
    MdWriter out={details->quote,0,sizeof details->quote,true};
    if (report.ok && report.len-start<out.cap) {
        md_write(&out,"{\"種別\":\"JSON\",\"値\":");
        md_write(&out,payload+start);
        md_write(&out,"}");
        status=complete_specialized_block(ctx,details,result,&out,reason,success);
        if (status!=MD_OK || result->adopted) { free(payload); return status; }
    }

    md_write(&report,"}\n");
    if (!report.ok || !matches_binary_result(ctx,payload,report.len)) { free(payload); return MD_OK; }
    details->quote[0]='\0';
    out=(MdWriter){details->quote,0,sizeof details->quote,true};
    md_write(&out,"{\"種別\":\"JSON\",\"値\":");
    char boundary=payload[summary_end];
    payload[summary_end]='\0';
    md_write(&out,payload+start);
    payload[summary_end]=boundary;
    if (!record_binary_output(&out,filename,payload,report.len,NULL)) out.ok=false;
    md_write(&out,"}}");
    status=complete_specialized_block(ctx,details,result,&out,reason,success);
    if (status==MD_OK && result->adopted && ctx->binary_output && !ctx->rechecking)
        *ctx->binary_output=(MdBinaryOutput){payload,report.len};
    else free(payload);
    return status;
}

static MdStatus publish_table_diff(const RequestContext *ctx,const TableDiffWriter *view,
                                   const ChatSource sources[2],const CsvName *name,
                                   DecisionDetails *details,MdMathResult *result,const char **reason)
{
    char *payload=malloc(MD_BINARY_OUTPUT_LIMIT+1u);
    if (!payload) return MD_ERROR;
    MdWriter report={payload,0,MD_BINARY_OUTPUT_LIMIT+1u,true};
    md_write(&report,"{\"版\":1,\"判断ID\":");
    md_quote_n(&report,ctx->jid,strlen(ctx->jid));
    md_write(&report,",\"報告\":");
    const size_t start=report.len;
    md_write(&report,"{");
    write_diff_summary(&report,view,sources,name);
    const size_t summary_end=report.len;
    md_write(&report,",\"changes\":["); md_write(&report,view->changes.buf);
    md_write(&report,"],\"照合位置\":["); md_write(&report,view->proof.buf);
    md_write(&report,"]}");
    return publish_document_output(ctx,report,start,summary_end,table_diff_report,
        view->json ? "JSON_TABLE_COMPARED" : "CSV_TABLE_COMPARED",details,result,reason);
}

static MdStatus prior_json_table(const RequestContext *ctx,const MdJson *j,int ref,
                                 DecisionDetails *details,char *judgment_id,
                                 ChatSource *source,const char **reason);

static MdStatus evaluate_table_diff(const RequestContext *ctx,const MdJson *j,int op,
                                    DecisionDetails *details,MdMathResult *result,const char **reason)
{
    if (!(ctx->input_profile->surface.c70_revision >= 31)) return MD_REJECTED;
    bool json=str_is(j,field(j,op,"演算"),"JSON表比較");
    const int refs[]={field(j,op,"参照"),field(j,op,"比較参照")};
    int mode=field(j,op,"計算種別");
    bool named=str_is(j,mode,"資料名"), wrapped=refs[1]<0;
    MdChatSpan span[2];
    size_t count;
    if ((mode>=0 && !named) || !object_size(j,op,3u+(size_t)named+(size_t)!wrapped) ||
        !specialized_inputs(ctx,j,op,span,&count) || count!=1u) return MD_REJECTED;
    CsvName name;
    char decoded[MD_TEXT_LIMIT+1u];
    if (!selected_table_text(ctx,span[0],&name,decoded)) return MD_REJECTED;

    ChatSource sources[2]={0};
    char raw[2][MD_ARTIFACT_LIMIT+1u];
    char prior_json_ids[2][MD_ID_LIMIT+1u]={{0}};
    bool have_prior_json=false;
    for (size_t i=0;i<(wrapped ? 1u : 2u);++i) {
        int type=field(j,refs[i],"種別");
        bool prior_json=json && !named && !wrapped && str_is(j,type,"判断");
        bool prior_csv=ctx->csv_views && !json && !named && !wrapped && str_is(j,type,"判断");
        if (!(prior_json || prior_csv || str_is(j,type,"原文") || str_is(j,type,"資料")))
            return MD_REJECTED;
        char *prior_id=have_prior_json ? prior_json_ids[i] : details->selected_judgment_id;
        MdStatus status=named ? named_table_source(ctx,j,refs[i],&sources[i],details,reason) :
                         prior_json ? prior_json_table(ctx,j,refs[i],details,prior_id,&sources[i],reason) :
                         prior_csv ? csv_source(ctx,j,refs[i],&sources[i],details,raw[i],reason) :
                                 chat_source(ctx,j,refs[i],&sources[i],details,reason);
        if (status!=MD_OK || !sources[i].text) return status;
        if (prior_json) have_prior_json=true;
        if (i && sources[i].literal) return MD_REJECTED;
    }
    if (!wrapped && sources[0].literal) return MD_REJECTED;
    if (wrapped) sources[1]=sources[0];
    details->document_id=sources[0].literal || sources[0].derived ? NULL : sources[0].id;
    details->other_document=wrapped || sources[1].derived ? NULL : sources[1].id;
    MdCsvTable tables[2]={{0},{0}};
    MdCsvStatus parsed;
    if (wrapped) {
        const ChatSource *s=&sources[0];
        parsed=json ? md_json_table_pair_parse(s->text,s->length,s->begin,s->end,&tables[0],&tables[1]) :
                      md_csv_pair_parse(s->text,s->length,s->begin,s->end,ctx->csv_text,&tables[0],&tables[1]);
    } else {
        parsed=MD_CSV_OK;
        for (size_t i=0;i<2u && parsed==MD_CSV_OK;++i) {
            const ChatSource *s=&sources[i];
            parsed=json ? md_json_table_parse_wide(s->text,s->length,s->begin,s->end,&tables[i]) :
                          md_csv_parse_compare(s->text,s->length,s->begin,s->end,ctx->csv_text,&tables[i]);
        }
    }
    MdStatus status=MD_OK;
    if (parsed==MD_CSV_OK) {
        size_t capacity=tables[0].end-tables[0].begin;
        size_t right=tables[1].end-tables[1].begin;
        if (right>capacity) capacity=right;
        MdCsvDiff diff={0};
        char *changes=calloc(MD_BINARY_OUTPUT_LIMIT+1u,1u);
        char *proof=calloc(MD_BINARY_OUTPUT_LIMIT+1u,1u);
        char *text=malloc(capacity+1u);
        if (changes && proof && text) {
            TableDiffWriter view={.tables=tables,.result=&diff,.text=text,.text_capacity=capacity+1u,
                .changes={changes,0,MD_BINARY_OUTPUT_LIMIT+1u,true},
                .proof={proof,0,MD_BINARY_OUTPUT_LIMIT+1u,true},.json=json,.wrapped=wrapped};
            parsed=md_csv_diff(&tables[0],&tables[1],name.text,name.size,write_table_change,&view,&diff);
            if (parsed==MD_CSV_OK)
                status=publish_table_diff(ctx,&view,sources,&name,details,result,reason);
        } else parsed=MD_CSV_NO_MEMORY;
        free(changes); free(proof); free(text);
    }
    md_csv_release(&tables[1]);
    md_csv_release(&tables[0]);
    if (parsed==MD_CSV_NO_MEMORY) return MD_ERROR;
    if (parsed==MD_CSV_HEADER_MISMATCH) *reason="CSV_COMPARE_HEADER_MISMATCH";
    else if (parsed==MD_CSV_PAIR_MARKERS) *reason="CSV_COMPARE_DELIMITER";
    else if (parsed==MD_CSV_LINE_ENDING) *reason="CSV_LINE_ENDING";
    else if (parsed==MD_CSV_LIMIT) *reason="SPECIALIZED_RESOURCE_LIMIT";
    else if (json && (parsed==MD_CSV_INVALID || parsed==MD_CSV_NOT_RECTANGULAR)) *reason="JSON_TABLE_INVALID";
    else if (parsed!=MD_CSV_OK) *reason=csv_extended_failure(parsed);
    return status;
}

typedef struct {
    const ChatSource *source;
    MdWriter changes;
    size_t count;
} StructureDiffWriter;

static MdJsonDiffStatus write_structure_change(void *context,const MdJsonChange *change)
{
    StructureDiffWriter *view=context;
    MdWriter *w=&view->changes;
    const ChatSource *source=view->source;
    if (view->count++) md_write(w,",");
    md_write(w,"{\"pointer\":");
    md_quote_n(w,change->pointer,change->pointer_bytes);
    const char *kind=change->kind==MD_JSON_CHANGE_ADDED ? "ADDED" :
                     change->kind==MD_JSON_CHANGE_REMOVED ? "REMOVED" : "CHANGED";
    md_write(w,",\"change\":"); md_quote_n(w,kind,strlen(kind));
    md_write(w,",\"left\":");
    if (change->has_left) write_json_diff_span(w,source->text,source->length,change->left.begin,change->left.end);
    else md_write(w,"null");
    md_write(w,",\"right\":");
    if (change->has_right) write_json_diff_span(w,source->text,source->length,change->right.begin,change->right.end);
    else md_write(w,"null");
    md_write(w,"}");
    return w->ok ? MD_JSON_DIFF_OK : MD_JSON_DIFF_OUTPUT_LIMIT;
}

static bool write_structure_summary(MdWriter *w,const ChatSource *source,const MdJsonDiff *diff)
{
    const MdJsonSpan selected[]={diff->left,diff->right};
    char wrapper[65], full[65], raw[2][65];
    if (!md_artifact_sha256(source->text+source->begin,source->end-source->begin,wrapper) ||
        !md_artifact_sha256(source->text,source->length,full)) return false;
    for (size_t i=0;i<2u;++i) {
        MdJsonSpan span=selected[i];
        if (span.begin<source->begin || span.end>source->end || span.begin>=span.end ||
            !md_artifact_sha256(source->text+span.begin,span.end-span.begin,raw[i])) return false;
    }
    md_write(w,"\"比較種別\":\"JSON構造\",\"source_sha256\":"); md_quote_n(w,wrapper,64u);
    md_write(w,",\"left_sha256\":"); md_quote_n(w,raw[0],64u);
    md_write(w,",\"right_sha256\":"); md_quote_n(w,raw[1],64u);
    md_write(w,diff->count ? ",\"equal\":false" : ",\"equal\":true");
    md_write(w,",\"件数\":"); write_join_size(w,diff->count);
    md_write(w,",\"根拠\":[");
    for (size_t i=0;i<2u;++i) {
        if (i) md_write(w,",");
        write_specialized_origin_sealed(w,source,selected[i].begin,selected[i].end,full);
    }
    md_write(w,"]");
    return w->ok;
}

static const char *structure_diff_failure(MdJsonDiffStatus status)
{
    switch (status) {
    case MD_JSON_DIFF_INVALID: return "INVALID_JSON_DOCUMENT";
    case MD_JSON_DIFF_SHAPE: return "JSON_COMPARE_SHAPE";
    case MD_JSON_DIFF_DUPLICATE_KEY: return "DUPLICATE_JSON_KEY";
    case MD_JSON_DIFF_EXPONENT_LIMIT: return "EXPONENT_LIMIT";
    case MD_JSON_DIFF_SCALAR_LIMIT: return "MATH_SCALAR_LIMIT";
    case MD_JSON_DIFF_NUMBER_LIMIT: return "MATH_NUMBER_LIMIT";
    default: return "SPECIALIZED_RESOURCE_LIMIT";
    }
}

static MdStatus evaluate_structure_diff(const RequestContext *ctx,const MdJson *j,int op,
                                        DecisionDetails *details,MdMathResult *result,const char **reason)
{
    int ref=field(j,op,"参照"), mode=field(j,op,"計算種別"), type=field(j,ref,"種別");
    bool named=str_is(j,mode,"資料名");
    bool selected_result=ctx->input_profile->surface.c70_revision >= 119 && str_is(j,type,"判断") &&
                         field(j,ref,"ポインター")>=0;
    if (!(ctx->input_profile->surface.c70_revision >= 32) || !object_size(j,op,2u+(size_t)named) || (mode>=0 && !named) ||
        !(str_is(j,type,"原文") || str_is(j,type,"資料") || selected_result)) return MD_REJECTED;
    ChatSource source={0};
    MdStatus status;
    if (selected_result) {
        MdJson selected;
        MdJsonSpan positions[MD_JSON_NODES];
        int root=0;
        status=analysis_json_source(ctx,j,ref,details,&source,&selected,&root,positions,reason);
    } else {
        status=named ? named_table_source(ctx,j,ref,&source,details,reason) :
                       chat_source(ctx,j,ref,&source,details,reason);
    }
    if (status!=MD_OK || !source.text) return status;

    char *changes=malloc(MD_JSON_DIFF_REPORT_LIMIT+1u);
    if (!changes) return MD_ERROR;
    *changes='\0';
    StructureDiffWriter view={&source,{changes,0,MD_JSON_DIFF_REPORT_LIMIT+1u,true},0};
    MdJsonDiff diff={0};
    MdJsonDiffStatus compared=md_json_diff(source.text,source.length,source.begin,source.end,
                                           write_structure_change,&view,&diff);
    if (compared!=MD_JSON_DIFF_OK) {
        free(changes);
        if (compared==MD_JSON_DIFF_NO_MEMORY) return MD_ERROR;
        *reason=structure_diff_failure(compared);
        return MD_OK;
    }
    char *payload=malloc(MD_BINARY_OUTPUT_LIMIT+1u);
    if (!payload) { free(changes); return MD_ERROR; }
    MdWriter report={payload,0,MD_BINARY_OUTPUT_LIMIT+1u,true};
    md_write(&report,"{\"版\":1,\"判断ID\":");
    md_quote_n(&report,ctx->jid,strlen(ctx->jid));
    md_write(&report,",\"報告\":");
    size_t start=report.len;
    md_write(&report,"{");
    if (!write_structure_summary(&report,&source,&diff)) {
        free(changes); free(payload);
        return MD_ERROR;
    }
    size_t summary_end=report.len;
    md_write(&report,",\"differences\":["); md_write(&report,changes);
    md_write(&report,"]}");
    free(changes);
    if (!report.ok || report.len-start>MD_JSON_DIFF_REPORT_LIMIT) {
        free(payload);
        *reason="SPECIALIZED_RESOURCE_LIMIT";
        return MD_OK;
    }
    return publish_document_output(ctx,report,start,summary_end,structure_diff_report,
                               "JSON_STRUCTURAL_COMPARED",details,result,reason);
}

static int json_storage_member(const MdJsonStorage *storage,int object,const char *key,size_t length)
{
    if (object<0 || storage->nodes[object].kind!=MD_JSON_OBJECT) return -1;
    for (int i=storage->nodes[object].child;i>=0;i=storage->nodes[i].next) {
        const MdJsonNode *node=&storage->nodes[i];
        if (node->key_len==length && !memcmp(node->key,key,length)) return i;
    }
    return -1;
}

static int diff_storage_field(const MdJsonStorage *storage,int object,const char *key)
{
    return json_storage_member(storage,object,key,strlen(key));
}

static bool diff_storage_value(const MdJsonStorage *storage,int node,MdJsonKind kind,const char *value)
{
    return node>=0 && storage->nodes[node].kind==kind &&
           (!value || (storage->nodes[node].text_len==strlen(value) &&
                       !memcmp(storage->nodes[node].text,value,strlen(value))));
}

enum { JSON_OBJECT_FIELD_LIMIT=256, JSON_STATS_FIELD_LIMIT=4096 };

typedef struct {
    int field;
    MdJsonSpan key_output,value_output;
} JsonProjectionField;

static void write_json_slice(MdWriter *w,const char *text,size_t bytes)
{
    if (!w->ok) return;
    if (bytes>=w->cap-w->len) { w->ok=false; return; }
    memcpy(w->buf+w->len,text,bytes);
    w->len+=bytes;
    w->buf[w->len]='\0';
}

static void write_root_json_pointer(MdWriter *w,const MdJsonNode *key)
{
    /* Every requested key was selected from a bounded input span. */
    char pointer[2u*MD_TEXT_LIMIT+1u];
    if (key->key_len>MD_TEXT_LIMIT) { w->ok=false; return; }
    size_t bytes=0;
    pointer[bytes++]='/';
    for (size_t i=0;i<key->key_len;++i) {
        char byte=key->key[i];
        if (byte=='~' || byte=='/') {
            pointer[bytes++]='~';
            pointer[bytes++]=byte=='~' ? '0' : '1';
        } else pointer[bytes++]=byte;
    }
    md_quote_n(w,pointer,bytes);
}

static void write_json_source_span(MdWriter *w,const ChatSource *source,MdJsonSpan span)
{
    char digest[65];
    if (!md_artifact_sha256(source->text+source->begin+span.begin,span.end-span.begin,digest)) {
        w->ok=false;
        return;
    }
    md_write(w,"{\"範囲\":");
    write_diff_range(w,source->begin+span.begin,source->begin+span.end);
    md_write(w,",\"SHA256\":"); md_quote_n(w,digest,64u);
    md_write(w,"}");
}

static void write_document_report_head(MdWriter *report,const RequestContext *ctx)
{
    md_write(report,"{\"版\":1,\"判断ID\":"); md_quote_n(report,ctx->jid,strlen(ctx->jid));
    md_write(report,",\"報告\":");
}

static MdStatus project_json_fields(const RequestContext *ctx,const ChatSource *source,const MdJsonStorage *json,
                                    const MdJson *fields,DecisionDetails *details,MdMathResult *result,const char **reason)
{
    const size_t count=children(fields,0);
    if (json->nodes[0].kind!=MD_JSON_OBJECT) { *reason="JSON_OBJECT_PROJECT_SHAPE"; return MD_OK; }

    JsonProjectionField selected[JSON_OBJECT_FIELD_LIMIT];
    size_t next=0;
    for (int item=fields->nodes[0].child;item>=0;item=fields->nodes[item].next) {
        const MdJsonNode *name=&fields->nodes[item];
        int member=json_storage_member(json,0,name->text,name->text_len);
        if (member<0) { *reason="JSON_OBJECT_PROJECT_FIELD"; return MD_OK; }
        for (size_t prior=0;prior<next;++prior)
            if (selected[prior].field==member) { *reason="JSON_OBJECT_PROJECT_DUPLICATE_FIELD"; return MD_OK; }
        selected[next++]=(JsonProjectionField){.field=member};
    }

    char *text=malloc(MD_JSON_DIFF_REPORT_LIMIT+1u);
    if (!text) return MD_ERROR;
    MdWriter projection={text,0,MD_JSON_DIFF_REPORT_LIMIT+1u,true};
    md_write(&projection,"{");
    for (size_t i=0;i<count && projection.ok;++i) {
        JsonProjectionField *item=&selected[i];
        const MdJsonNode *node=&json->nodes[item->field];
        MdJsonSpan span=json->spans[item->field];
        if (i) md_write(&projection,",");
        item->key_output.begin=projection.len;
        md_quote_n(&projection,node->key,node->key_len);
        item->key_output.end=projection.len;
        md_write(&projection,":");
        item->value_output.begin=projection.len;
        write_json_slice(&projection,source->text+source->begin+span.begin,span.end-span.begin);
        item->value_output.end=projection.len;
    }
    md_write(&projection,"}");
    if (!projection.ok) {
        free(text);
        *reason="JSON_OBJECT_PROJECT_OUTPUT_LIMIT";
        return MD_OK;
    }
    char source_digest[65],output_digest[65];
    if (!md_artifact_sha256(source->text+source->begin,source->end-source->begin,source_digest) ||
        !md_artifact_sha256(text,projection.len,output_digest)) { free(text); return MD_ERROR; }
    char *payload=malloc(MD_BINARY_OUTPUT_LIMIT+1u);
    if (!payload) { free(text); return MD_ERROR; }
    MdWriter report={payload,0,MD_BINARY_OUTPUT_LIMIT+1u,true};
    write_document_report_head(&report,ctx);
    size_t start=report.len;
    md_write(&report,"{\"処理\":\"JSONオブジェクト抽出\",\"件数\":"); write_join_size(&report,count);
    md_write(&report,",\"根拠\":");
    write_specialized_origin_sealed(&report,source,source->begin,source->end,source_digest);
    md_write(&report,",\"出力SHA256\":"); md_quote_n(&report,output_digest,64u);
    size_t summary=report.len;
    md_write(&report,",\"json\":"); md_quote_n(&report,text,projection.len);
    free(text);
    md_write(&report,",\"fields\":[");
    for (size_t i=0;i<count && report.ok;++i) {
        const JsonProjectionField *item=&selected[i];
        const MdJsonNode *node=&json->nodes[item->field];
        if (i) md_write(&report,",");
        md_write(&report,"{\"名前\":"); md_quote_n(&report,node->key,node->key_len);
        md_write(&report,",\"ポインター\":"); write_root_json_pointer(&report,node);
        md_write(&report,",\"キー原文\":");
        write_json_source_span(&report,source,json->key_spans[item->field]);
        md_write(&report,",\"値原文\":");
        write_json_source_span(&report,source,json->spans[item->field]);
        md_write(&report,",\"キー出力範囲\":");
        write_diff_range(&report,item->key_output.begin,item->key_output.end);
        md_write(&report,",\"値出力範囲\":");
        write_diff_range(&report,item->value_output.begin,item->value_output.end);
        md_write(&report,"}");
    }
    md_write(&report,"]}");
    if (!report.ok || report.len-start>MD_JSON_DIFF_REPORT_LIMIT) {
        free(payload);
        *reason="JSON_OBJECT_PROJECT_OUTPUT_LIMIT";
        return MD_OK;
    }
    return publish_document_output(ctx,report,start,summary,"json-object-project.jsonl","JSON_OBJECT_PROJECTED",
                                   details,result,reason);
}

typedef struct {
    const MdJsonStorage *json;
    int next;
} JsonStatisticsValues;

static bool read_json_statistics_value(void *context,size_t index,const char **text,size_t *bytes)
{
    (void)index;
    JsonStatisticsValues *values=context;
    if (values->next<0) return false;
    const MdJsonNode *node=&values->json->nodes[values->next];
    values->next=node->next;
    *text=node->text;
    *bytes=node->text_len;
    return node->kind==MD_JSON_NUMBER;
}

static MdStatus json_array_statistics(const RequestContext *ctx,const ChatSource *source,const MdJsonStorage *json,
                                       const char *path,size_t path_bytes,DecisionDetails *details,
                                       MdMathResult *result,const char **reason)
{
    int selected;
    MdJsonPointerStatus located=md_json_storage_pointer(json,path,path_bytes,&selected);
    if (located!=MD_POINTER_OK) {
        *reason=located==MD_POINTER_INVALID ? "INVALID_JSON_POINTER" : "JSON_POINTER_NOT_FOUND";
        return MD_OK;
    }
    const MdJsonNode *array=&json->nodes[selected];
    if (array->kind!=MD_JSON_ARRAY) { *reason="JSON_STATISTICS_NOT_ARRAY"; return MD_OK; }
    size_t count=0;
    bool numeric=true;
    for (int item=array->child;item>=0;item=json->nodes[item].next) {
        ++count;
        numeric &= json->nodes[item].kind==MD_JSON_NUMBER;
    }
    if (!count || count>JSON_STATS_FIELD_LIMIT) { *reason="JSON_STATISTICS_INPUT_LIMIT"; return MD_OK; }
    if (!numeric) { *reason="JSON_STATISTICS_NON_NUMERIC"; return MD_OK; }
    char digest[65];
    if (!md_artifact_sha256(source->text+source->begin,source->end-source->begin,digest)) return MD_ERROR;
    char *payload=malloc(MD_BINARY_OUTPUT_LIMIT+1u);
    if (!payload) return MD_ERROR;
    MdWriter report={payload,0,MD_BINARY_OUTPUT_LIMIT+1u,true};
    write_document_report_head(&report,ctx);
    size_t start=report.len;
    md_write(&report,"{\"処理\":\"JSON配列統計\",\"件数\":"); write_join_size(&report,count);
    md_write(&report,",\"pointer\":"); md_quote_n(&report,path,path_bytes);
    md_write(&report,",\"根拠\":");
    MdJsonSpan span=json->spans[selected];
    write_specialized_origin_sealed(&report,source,source->begin+span.begin,source->begin+span.end,digest);
    size_t summary=report.len;
    md_write(&report,",\"statistics\":");
    JsonStatisticsValues values={json,array->child};
    MdStatus status=md_math_json_number_statistics(count,read_json_statistics_value,&values,result,&report);
    if (status!=MD_OK || !result->adopted) {
        *reason=result->reason;
        free(payload);
        return status;
    }
    result->adopted=false;
    md_write(&report,",\"spans\":[");
    for (int item=array->child;item>=0 && report.ok;item=json->nodes[item].next) {
        if (item!=array->child) md_write(&report,",");
        span=json->spans[item];
        const MdJsonNode *number=&json->nodes[item];
        md_write(&report,"["); write_join_size(&report,source->begin+span.begin);
        md_write(&report,","); write_join_size(&report,source->begin+span.end);
        md_write(&report,","); md_quote_n(&report,number->text,number->text_len);
        md_write(&report,"]");
    }
    md_write(&report,"]}");
    return publish_document_output(ctx,report,start,summary,"json-statistics.jsonl","JSON_ARRAY_STATISTICS_COMPUTED",
                                   details,result,reason);
}

static MdStatus evaluate_json_document_analysis(const RequestContext *ctx,const MdJson *j,int op,
                                                 DecisionDetails *details,MdMathResult *result,const char **reason)
{
    const int ref=field(j,op,"参照"), mode=field(j,op,"計算種別"), type=field(j,ref,"種別");
    const bool named=str_is(j,mode,"資料名"), project=str_is(j,field(j,op,"演算"),"JSONオブジェクト抽出");
    const bool selected_result=ctx->input_profile->surface.c70_revision >= 119 && str_is(j,type,"判断") &&
                               field(j,ref,"ポインター")>=0;
    size_t count;
    MdChatSpan selector[1];
    if (!(ctx->input_profile->surface.c70_revision >= 35) || !object_size(j,op,3u+(size_t)named) || (mode>=0 && !named) ||
        !(str_is(j,type,"原文") || str_is(j,type,"資料") || selected_result) ||
        !input_spans(ctx,j,op,selector,1u,&count) || selector[0].begin==selector[0].end) return MD_REJECTED;
    const char *selection=ctx->source+selector[0].begin;
    size_t bytes=selector[0].end-selector[0].begin;
    MdJson argument;
    if (project) {
        if (!md_json_parse_document(&argument,selection,bytes,NULL) ||
            !kind(&argument,0,MD_JSON_ARRAY) || !children(&argument,0) ||
            children(&argument,0)>JSON_OBJECT_FIELD_LIMIT) {
            *reason="JSON_OBJECT_PROJECT_FIELDS";
            return MD_OK;
        }
        for (int item=argument.nodes[0].child;item>=0;item=argument.nodes[item].next)
            if (!kind(&argument,item,MD_JSON_STRING)) { *reason="JSON_OBJECT_PROJECT_FIELDS"; return MD_OK; }
    } else if (*selection=='"') {
        if (!md_json_parse_document(&argument,selection,bytes,NULL) || !kind(&argument,0,MD_JSON_STRING)) {
            *reason="INVALID_JSON_POINTER";
            return MD_OK;
        }
        selection=argument.nodes[0].text;
        bytes=argument.nodes[0].text_len;
    }
    ChatSource source={0};
    MdStatus status;
    if (selected_result) {
        MdJson selected;
        MdJsonSpan positions[MD_JSON_NODES];
        int root=0;
        status=analysis_json_source(ctx,j,ref,details,&source,&selected,&root,positions,reason);
    } else {
        status=named ? named_table_source(ctx,j,ref,&source,details,reason) :
                       chat_source(ctx,j,ref,&source,details,reason);
    }
    if (status!=MD_OK || !source.text) return status;
    const size_t source_bytes=source.end-source.begin;
    if (!source_bytes || source_bytes>MD_JSON_WIDE_BYTE_LIMIT) {
        *reason=project ? "JSON_OBJECT_PROJECT_INPUT_LIMIT" : "SPECIALIZED_RESOURCE_LIMIT";
        return MD_OK;
    }
    if (source_bytes>=3u && !memcmp(source.text+source.begin,"\xef\xbb\xbf",3u)) {
        *reason="INVALID_JSON_DOCUMENT";
        return MD_OK;
    }
    /* Use the same source and node limits as structural JSON comparison. */
    const size_t capacity=source_bytes<MD_JSON_WIDE_NODE_LIMIT ? source_bytes : MD_JSON_WIDE_NODE_LIMIT;
    const size_t arena=source_bytes+2u*capacity+1u;
    MdJsonStorage document={
        .nodes=malloc(capacity*sizeof *document.nodes),.spans=malloc(capacity*sizeof *document.spans),
        .key_spans=project ? malloc(capacity*sizeof *document.key_spans) : NULL,.arena=malloc(arena),
        .node_cap=capacity,.arena_cap=arena,.byte_cap=MD_JSON_WIDE_BYTE_LIMIT,.depth_limit=MD_JSON_WIDE_DEPTH_LIMIT
    };
    status=MD_ERROR;
    if (document.nodes && document.spans && document.arena && (!project || document.key_spans)) {
        const MdJsonParseStatus parsed=md_json_parse_document_into(&document,source.text+source.begin,source_bytes,NULL);
        if (parsed==MD_JSON_PARSE_OK)
            status=project ? project_json_fields(ctx,&source,&document,&argument,details,result,reason) :
                             json_array_statistics(ctx,&source,&document,selection,bytes,details,result,reason);
        else {
            *reason=parsed==MD_JSON_PARSE_DUPLICATE_KEY ? "DUPLICATE_JSON_KEY" :
                    parsed==MD_JSON_PARSE_LIMIT ? "SPECIALIZED_RESOURCE_LIMIT" : "INVALID_JSON_DOCUMENT";
            status=MD_OK;
        }
    }
    free(document.nodes); free(document.spans); free(document.key_spans); free(document.arena);
    return status;
}

typedef enum {
    JSON_TABLE_SELECT, JSON_TABLE_PROJECT, JSON_TABLE_FILTER,
    JSON_TABLE_ASCENDING, JSON_TABLE_DESCENDING, JSON_TABLE_COUNT, JSON_TABLE_INNER_JOIN
} JsonTableOperation;

typedef struct {
    const char *name, *capability, *success, *missing, *report_operation;
    JsonTableOperation operation;
    bool table_output;
} JsonTableCapability;

static const JsonTableCapability json_table_queries[]={
    {"JSON表列選択","json-table-select","JSON_TABLE_SELECTED","JSON_TABLE_SELECT_COLUMN","JSON表列選択",JSON_TABLE_SELECT,false},
    {"JSON表列抽出","json-table-project","JSON_TABLE_PROJECTED","JSON_TABLE_PROJECT_COLUMN","JSON表列抽出",JSON_TABLE_PROJECT,true},
    {"JSON表行選択","json-table-filter","JSON_TABLE_FILTERED","JSON_TABLE_FILTER_COLUMN","JSON表行選択",JSON_TABLE_FILTER,true},
    {"JSON表昇順整列","json-table-sort-ascending","JSON_TABLE_SORTED","JSON_TABLE_SORT_COLUMN","JSON表昇順整列",JSON_TABLE_ASCENDING,true},
    {"JSON表降順整列","json-table-sort-descending","JSON_TABLE_SORTED","JSON_TABLE_SORT_COLUMN","JSON表降順整列",JSON_TABLE_DESCENDING,true},
    {"JSON表件数集計","json-table-count-by","JSON_TABLE_COUNTED","JSON_TABLE_GROUP_COLUMN","JSON表件数集計",JSON_TABLE_COUNT,false},
    {"JSON内部結合",table_join_capability,"JSON_TABLE_JOINED","JSON_TABLE_JOIN_COLUMN",NULL,JSON_TABLE_INNER_JOIN,true},
};

static const JsonTableCapability *json_table_query(const MdJson *j,int operation)
{
    for (size_t i=0;i<sizeof json_table_queries/sizeof *json_table_queries;++i)
        if (json_table_queries[i].report_operation &&
            str_is(j,operation,json_table_queries[i].name)) return &json_table_queries[i];
    return NULL;
}

static bool json_table_query_id(const char *capability)
{
    if (!capability) return false;
    for (size_t i=0;i<sizeof json_table_queries/sizeof *json_table_queries;++i)
        if (!strcmp(capability,json_table_queries[i].capability)) return true;
    return !strcmp(capability,"json-table-to-csv");
}

typedef struct {
    const MdCsvTable *table;
    const size_t *rows;
    size_t count, columns[MD_CSV_COMPARE_COLUMN_LIMIT], column_count;
    char *decoded;
    size_t decoded_capacity;
} JsonTableView;

static bool table_query_argument(const RequestContext *ctx,MdChatSpan span,MdJson *decoded,CsvName *name)
{
    const char *text=ctx->source+span.begin;
    size_t size=span.end-span.begin;
    if (size>=2u && text[0]=='"') {
        if (!md_json_parse_document(decoded,text,size,NULL) || !kind(decoded,0,MD_JSON_STRING)) return false;
        *name=(CsvName){decoded->nodes[0].text,decoded->nodes[0].text_len};
        return true;
    }
    const size_t quote=sizeof("「")-1u;
    if (size<2u*quote || memcmp(text,"「",quote) || memcmp(text+size-quote,"」",quote)) return false;
    *name=(CsvName){text+quote,size-2u*quote};
    return true;
}

static MdCsvStatus table_query_columns(JsonTableView *view,const MdJson *names,const CsvName *column)
{
    view->column_count=0;
    if (column) {
        MdCsvStatus status=md_csv_column(view->table,column->text,column->size,view->columns);
        if (status==MD_CSV_OK) view->column_count=1;
        return status;
    }
    for (int item=names->nodes[0].child;item>=0;item=names->nodes[item].next) {
        const MdJsonNode *key=&names->nodes[item];
        size_t col;
        MdCsvStatus status=md_csv_column(view->table,key->text,key->text_len,&col);
        if (status!=MD_CSV_OK) return status;
        for (size_t k=0;k<view->column_count;++k)
            if (view->columns[k]==col) return MD_CSV_DUPLICATE_COLUMN;
        view->columns[view->column_count++]=col;
    }
    return MD_CSV_OK;
}

static void write_query_cell(MdWriter *w,const JsonTableView *view,size_t row,size_t col)
{
    const MdCsvCell *cell=md_csv_cell(view->table,row,col);
    if (!cell) { w->ok=false; return; }
    write_join_cell(w,view->table,cell,NULL,view->decoded,view->decoded_capacity);
}

static void write_query_row(MdWriter *w,const JsonTableView *view,size_t row)
{
    md_write(w,"[");
    for (size_t i=0;i<view->column_count && w->ok;++i) {
        if (i) md_write(w,",");
        write_query_cell(w,view,row,view->columns[i]);
    }
    md_write(w,"]");
}

static void write_query_columns(MdWriter *w,const JsonTableView *view)
{
    md_write(w,",\"列位置\":[");
    for (size_t i=0;i<view->column_count && w->ok;++i) {
        size_t col=view->columns[i];
        const MdCsvCell *header=md_csv_cell(view->table,0,col);
        if (!header) { w->ok=false; return; }
        if (i) md_write(w,",");
        md_write(w,"["); write_join_size(w,col);
        md_write(w,","); write_join_size(w,header->begin);
        md_write(w,","); write_join_size(w,header->end);
        md_write(w,"]");
    }
    md_write(w,"]");
}

static void write_query_row_locations(MdWriter *w,const JsonTableView *view)
{
    md_write(w,",\"行位置\":[");
    for (size_t i=0;i<view->count && w->ok;++i) {
        size_t row=view->rows ? view->rows[i] : i+1u, begin,end;
        if (!md_csv_row_span(view->table,row,&begin,&end)) { w->ok=false; return; }
        if (i) md_write(w,",");
        md_write(w,"["); write_join_size(w,row-1u);
        md_write(w,","); write_join_size(w,begin);
        md_write(w,","); write_join_size(w,end);
        md_write(w,",[");
        for (size_t col=0;col<view->column_count && w->ok;++col) {
            const MdCsvCell *cell=md_csv_cell(view->table,row,view->columns[col]);
            if (!cell) { w->ok=false; return; }
            if (col) md_write(w,",");
            write_diff_range(w,cell->begin,cell->end);
        }
        md_write(w,"]]");
    }
    md_write(w,"]");
}

static void write_query_groups(MdWriter *w,const JsonTableView *view,const MdCsvGroups *groups)
{
    md_write(w,",\"群\":[");
    for (size_t i=0;i<groups->count && w->ok;++i) {
        MdCsvGroup group=groups->groups[i];
        const size_t *rows=groups->rows+group.offset;
        if (i) md_write(w,",");
        md_write(w,"{\"値\":"); write_query_cell(w,view,rows[0],view->columns[0]);
        md_write(w,",\"件数\":"); write_join_size(w,group.count);
        JsonTableView members=*view;
        members.rows=rows;
        members.count=group.count;
        write_query_row_locations(w,&members);
        md_write(w,"}");
    }
    md_write(w,"]");
}

static void write_query_filter(MdWriter *w,const JsonTableView *view,size_t column,const CsvName *match)
{
    md_write(w,",\"選択条件\":{\"列\":"); write_join_size(w,column);
    md_write(w,",\"値\":"); md_quote_n(w,match->text,match->size);
    md_write(w,"},\"照合\":[");
    size_t selected=0;
    for (size_t row=1;row<view->table->rows && w->ok;++row) {
        const MdCsvCell *cell=md_csv_cell(view->table,row,column);
        if (!cell) { w->ok=false; return; }
        bool included=selected<view->count && view->rows[selected]==row;
        if (included) ++selected;
        if (row>1u) md_write(w,",");
        md_write(w,"["); write_join_size(w,row-1u);
        md_write(w,included ? ",true," : ",false,"); write_join_size(w,cell->begin);
        md_write(w,","); write_join_size(w,cell->end);
        md_write(w,"]");
    }
    md_write(w,"]");
}

static void write_query_result(MdWriter *w,const JsonTableView *view,const JsonTableCapability *query,
                                size_t key,const CsvName *match,const MdCsvGroups *groups)
{
    if (query->operation==JSON_TABLE_SELECT) {
        md_write(w,",\"列名\":"); write_query_cell(w,view,0,view->columns[0]);
        md_write(w,",\"values\":[");
        for (size_t i=0;i<view->count && w->ok;++i) {
            if (i) md_write(w,",");
            write_query_cell(w,view,i+1u,view->columns[0]);
        }
    } else if (query->operation==JSON_TABLE_COUNT) {
        write_query_groups(w,view,groups);
        return;
    } else {
        md_write(w,",\"表\":{\"columns\":"); write_query_row(w,view,0);
        md_write(w,",\"rows\":[");
        for (size_t i=0;i<view->count && w->ok;++i) {
            if (i) md_write(w,",");
            write_query_row(w,view,view->rows ? view->rows[i] : i+1u);
        }
    }
    md_write(w,"]");
    if (query->operation!=JSON_TABLE_SELECT) md_write(w,"}");
    write_query_row_locations(w,view);
    if (query->operation==JSON_TABLE_FILTER) write_query_filter(w,view,key,match);
    else if (query->operation==JSON_TABLE_ASCENDING || query->operation==JSON_TABLE_DESCENDING) {
        md_write(w,",\"整列条件\":{\"列\":"); write_join_size(w,key);
        md_write(w,query->operation==JSON_TABLE_ASCENDING ? ",\"方向\":\"ascending\"}" :
                                                          ",\"方向\":\"descending\"}");
    }
}

static MdStatus publish_json_table_query(const RequestContext *ctx,const ChatSource *source,JsonTableView *view,
                                        const JsonTableCapability *query,size_t key,const CsvName *match,
                                        const MdCsvGroups *groups,DecisionDetails *details,
                                        MdMathResult *result,const char **reason)
{
    char digest[65];
    if (!md_artifact_sha256(source->text+source->begin,source->end-source->begin,digest)) return MD_ERROR;
    char *payload=malloc(MD_BINARY_OUTPUT_LIMIT+1u);
    if (!payload) return MD_ERROR;
    view->decoded_capacity=source->end-source->begin+1u;
    view->decoded=malloc(view->decoded_capacity);
    if (!view->decoded) { free(payload); return MD_ERROR; }
    MdWriter report={payload,0,MD_BINARY_OUTPUT_LIMIT+1u,true};
    write_document_report_head(&report,ctx);
    size_t start=report.len;
    md_write(&report,"{\"処理\":"); md_quote_n(&report,query->name,strlen(query->name));
    md_write(&report,",\"件数\":"); write_join_size(&report,view->count);
    md_write(&report,",\"根拠\":"); write_specialized_origin_sealed(&report,source,source->begin,source->end,digest);
    size_t summary=report.len;
    write_query_columns(&report,view);
    write_query_result(&report,view,query,key,match,groups);
    md_write(&report,"}");
    free(view->decoded);
    if (!report.ok || report.len-start>MD_JSON_DIFF_REPORT_LIMIT) {
        free(payload);
        *reason="JSON_TABLE_OUTPUT_LIMIT";
        return MD_OK;
    }
    return publish_document_output(ctx,report,start,summary,"json-table-query.jsonl",query->success,details,result,reason);
}

static MdStatus evaluate_json_table_query(const RequestContext *ctx,const MdJson *j,int op,
                                          DecisionDetails *details,MdMathResult *result,const char **reason)
{
    if (!(ctx->input_profile->surface.c70_revision >= 36)) return MD_REJECTED;
    const JsonTableCapability *query=json_table_query(j,field(j,op,"演算"));
    if (!query) return MD_REJECTED;
    int mode=field(j,op,"計算種別"), ref=field(j,op,"参照"), type=field(j,ref,"種別");
    bool previous=ctx->input_profile->surface.c70_revision >= 124 &&
        (str_is(j,type,"判断") || str_is(j,type,"未確定"));
    bool named=str_is(j,mode,"資料名"), project=query->operation==JSON_TABLE_PROJECT;
    bool filter=query->operation==JSON_TABLE_FILTER;
    bool sort=query->operation==JSON_TABLE_ASCENDING || query->operation==JSON_TABLE_DESCENDING;
    size_t count;
    MdChatSpan args[2];
    if (!object_size(j,op,3u+(size_t)named) || (mode>=0 && (!named || previous)) ||
        !(previous || str_is(j,type,"資料") || str_is(j,type,"原文")) ||
        !input_spans(ctx,j,op,args,2u,&count) || count!=1u+(size_t)filter) return MD_REJECTED;
    MdJson names, decoded_match;
    CsvName column={0},match={0};
    if (project) {
        if (!md_json_parse_document(&names,ctx->source+args[0].begin,args[0].end-args[0].begin,NULL) ||
            !kind(&names,0,MD_JSON_ARRAY) || !children(&names,0) ||
            children(&names,0)>MD_CSV_COMPARE_COLUMN_LIMIT) {
            *reason="JSON_TABLE_PROJECT_COLUMNS"; return MD_OK;
        }
        for (int item=names.nodes[0].child;item>=0;item=names.nodes[item].next)
            if (!kind(&names,item,MD_JSON_STRING)) { *reason="JSON_TABLE_PROJECT_COLUMNS"; return MD_OK; }
    } else if (!table_query_argument(ctx,args[0],&names,&column) ||
               (filter && !table_query_argument(ctx,args[1],&decoded_match,&match))) return MD_REJECTED;

    ChatSource source={0};
    MdStatus status=previous ? prior_json_table(ctx,j,ref,details,details->selected_judgment_id,&source,reason) :
                    named ? named_table_source(ctx,j,ref,&source,details,reason) :
                            chat_source(ctx,j,ref,&source,details,reason);
    if (status!=MD_OK || !source.text) return status;
    MdCsvTable table;
    MdCsvStatus parsed=md_json_table_parse_wide_detailed(source.text,source.length,source.begin,source.end,&table);
    if (parsed!=MD_CSV_OK) {
        if (previous) return MD_ERROR;
        *reason=parsed==MD_CSV_JSON_NONSTRING_CELL ? "JSON_TABLE_COMPARE_CELL" :
                parsed==MD_CSV_JSON_NONSTRING_COLUMN ? "JSON_TABLE_COMPARE_COLUMNS" :
                parsed==MD_CSV_NOT_RECTANGULAR ? "JSON_TABLE_COMPARE_ROWS" : csv_extended_failure(parsed);
        return parsed==MD_CSV_NO_MEMORY ? MD_ERROR : MD_OK;
    }
    JsonTableView view={.table=&table,.count=table.rows-1u};
    parsed=table_query_columns(&view,&names,project ? NULL : &column);
    if (parsed!=MD_CSV_OK) {
        *reason=parsed==MD_CSV_COLUMN_NOT_FOUND ? query->missing :
                parsed==MD_CSV_DUPLICATE_COLUMN && project ? "JSON_TABLE_PROJECT_DUPLICATE_COLUMN" :
                csv_extended_failure(parsed);
        md_csv_release(&table);
        return parsed==MD_CSV_NO_MEMORY ? MD_ERROR : MD_OK;
    }
    const size_t key=view.columns[0];
    size_t *rows=NULL;
    MdCsvGroups groups={0};
    if (filter) parsed=md_csv_filter_rows(&table,key,match.text,match.size,&rows,&view.count);
    else if (sort) parsed=md_csv_sort_rows(&table,key,query->operation==JSON_TABLE_DESCENDING,&rows,&view.count);
    else if (query->operation==JSON_TABLE_COUNT && view.count) parsed=md_csv_group(&table,key,&groups);
    if (filter || sort) {
        view.rows=rows;
        view.column_count=table.columns;
        for (size_t i=0;i<table.columns;++i) view.columns[i]=i;
    }
    if (parsed==MD_CSV_OK)
        status=publish_json_table_query(ctx,&source,&view,query,key,&match,&groups,details,result,reason);
    else {
        *reason=csv_extended_failure(parsed);
        status=parsed==MD_CSV_NO_MEMORY ? MD_ERROR : MD_OK;
    }
    free(rows);
    md_csv_groups_release(&groups);
    md_csv_release(&table);
    return status;
}

/* The small judgment seals the stored report before any field is used. */
static int open_table_report(const MdRecorded *prior,const MdJson *saved,int descriptor,
                             const char *operation,bool spans,MdJsonStorage *storage)
{
    if (!verify_binary_descriptor(prior,saved,descriptor)) return -1;
    const size_t bytes=prior->binary_size,nodes=bytes/2u+1u;
    *storage=(MdJsonStorage){
        .nodes=malloc(nodes*sizeof *storage->nodes),
        .spans=spans ? malloc(nodes*sizeof *storage->spans) : NULL,
        .arena=malloc(bytes+1u),.node_cap=nodes,.arena_cap=bytes+1u,
        .byte_cap=MD_BINARY_OUTPUT_LIMIT,.depth_limit=MD_JSON_WIDE_DEPTH_LIMIT
    };
    if (!storage->nodes || (spans && !storage->spans) || !storage->arena ||
        md_json_parse_document_into(storage,prior->binary,bytes,NULL)!=MD_JSON_PARSE_OK) return -1;
    int report=diff_storage_field(storage,0,"報告");
    if (!diff_storage_value(storage,diff_storage_field(storage,0,"版"),MD_JSON_NUMBER,"1") ||
        !diff_storage_value(storage,diff_storage_field(storage,0,"判断ID"),MD_JSON_STRING,prior->id) ||
        !diff_storage_value(storage,report,MD_JSON_OBJECT,NULL) ||
        (operation && !diff_storage_value(storage,diff_storage_field(storage,report,"処理"),
                                          MD_JSON_STRING,operation))) return -1;
    return report;
}

static bool archived_query_table(const MdRecorded *prior,const MdJson *saved,int descriptor,
                                  const char *operation,MdJsonSpan *table)
{
    MdJsonStorage storage={0};
    int report=open_table_report(prior,saved,descriptor,operation,true,&storage);
    int content=report<0 ? -1 : diff_storage_field(&storage,report,"表");
    bool valid=diff_storage_value(&storage,content,MD_JSON_OBJECT,NULL);
    if (valid) *table=storage.spans[content];
    free(storage.nodes); free(storage.spans); free(storage.arena);
    return valid;
}

static MdStatus convert_query_table(const RequestContext *ctx,const char *source_id,const MdCsvTable *table,
                                    DecisionDetails *details,MdMathResult *result,const char **reason)
{
    const size_t capacity=MD_BINARY_OUTPUT_LIMIT+1u;
    char *csv=malloc(capacity);
    MdCsvSpan *positions=malloc(table->rows*table->columns*sizeof *positions);
    if (!csv || !positions) { free(csv); free(positions); return MD_ERROR; }
    size_t bytes;
    MdCsvStatus exported=md_csv_export_text(table,csv,capacity,ctx->csv_text,&bytes,positions);
    if (exported!=MD_CSV_OK) {
        *reason=exported==MD_CSV_FORMULA_RISK ? "CSV_FORMULA_RISK" :
                exported==MD_CSV_EXPORT_CHARACTER ? "CSV_CHARACTER" : csv_extended_failure(exported);
        free(csv); free(positions);
        return exported==MD_CSV_NO_MEMORY ? MD_ERROR : MD_OK;
    }
    char input_digest[65],output_digest[65];
    char *payload=malloc(capacity);
    if (!payload || !md_artifact_sha256(csv,bytes,output_digest) ||
        !md_artifact_sha256(table->source+table->begin,table->end-table->begin,input_digest)) {
        free(csv); free(positions); free(payload); return MD_ERROR;
    }
    MdWriter report={payload,0,capacity,true};
    write_document_report_head(&report,ctx);
    const size_t start=report.len;
    md_write(&report,"{\"処理\":\"JSON表CSV化\",\"元判断\":"); md_quote_n(&report,source_id,strlen(source_id));
    md_write(&report,",\"件数\":"); write_join_size(&report,table->rows-1u);
    md_write(&report,",\"変換元SHA256\":"); md_quote_n(&report,input_digest,64u);
    md_write(&report,",\"出力SHA256\":"); md_quote_n(&report,output_digest,64u);
    const size_t summary=report.len;
    md_write(&report,",\"CSV\":"); md_quote_n(&report,csv,bytes);
    free(csv);
    md_write(&report,",\"セル位置\":[");
    for (size_t row=0;row<table->rows && report.ok;++row) {
        if (row) md_write(&report,",");
        md_write(&report,"[");
        for (size_t col=0;col<table->columns && report.ok;++col) {
            const MdCsvCell *cell=md_csv_cell(table,row,col);
            const MdCsvSpan produced=positions[row*table->columns+col];
            if (!cell) { report.ok=false; break; }
            if (col) md_write(&report,",");
            md_write(&report,"[");
            write_diff_range(&report,cell->begin-table->begin,cell->end-table->begin);
            md_write(&report,",");
            write_diff_range(&report,produced.begin,produced.end);
            md_write(&report,"]");
        }
        md_write(&report,"]");
    }
    md_write(&report,"]}");
    free(positions);
    if (!report.ok || report.len-start>MD_JSON_DIFF_REPORT_LIMIT) {
        free(payload);
        *reason="DOCUMENT_OUTPUT_LIMIT";
        return MD_OK;
    }
    return publish_document_output(ctx,report,start,summary,"json-table-csv-conversion.jsonl","JSON_TABLE_CONVERTED_TO_CSV",
                                   details,result,reason);
}

static MdStatus prior_json_table(const RequestContext *ctx,const MdJson *j,int ref,
                                 DecisionDetails *details,char *judgment_id,
                                 ChatSource *source,const char **reason)
{
    int id_node=field(j,ref,"識別"), type=field(j,ref,"種別");
    const char *id=identifier_node(j,id_node);
    bool linked=ctx->input_profile->surface.c70_revision >= 124;
    if (!object_size(j,ref,1u+(size_t)(id_node>=0)) || (id_node>=0 && !id)) return MD_REJECTED;
    *reason="PREVIOUS_JSON_TABLE_CONTEXT_INVALID";
    if (linked && !id && str_is(j,type,"未確定")) return MD_OK;
    if (!str_is(j,type,"判断")) return MD_REJECTED;
    if (linked) {
        if (!ctx->bound_document && ctx->bound_id &&
            (!id || (ctx->replacement_from && !strcmp(id,ctx->replacement_from)))) id=ctx->bound_id;
        id=chat_recheck_target(ctx,id,details);
        (void)preserve_chat_dependency(ctx,id,details);
    }
    const MdRecorded *prior=linked || !id ? explanation_record(ctx,id) : latest_judgment(ctx,id);
    if (!prior || prior->cancelled) return MD_OK;
    const char *wire=md_record_wire(prior);
    size_t size=wire ? strlen(wire) : 0u;
    MdJson *saved=&source->saved;
    MdJsonSpan spans[MD_JSON_NODES];
    if (!wire || !md_json_parse_document(saved,wire,size,spans) ||
        !header(saved,"判断",prior->id,ctx->scope)) return MD_ERROR;
    int leaf=linked ? explanation_leaf(ctx,saved,id,details) : 0;
    int body=field(saved,leaf,"本体");
    if (!str_is(saved,field(saved,body,"状態"),"回答確定") ||
        !str_is(saved,field(saved,body,"採否"),"採用")) return MD_OK;
    int cap=field(saved,field(saved,body,"専門能力"),"識別");
    const JsonTableCapability *query=NULL;
    for (size_t i=0;i<sizeof json_table_queries/sizeof *json_table_queries;++i) {
        const JsonTableCapability *candidate=&json_table_queries[i];
        if (candidate->table_output && str_is(saved,cap,candidate->capability)) {
            query=candidate;
            break;
        }
    }
    if (!query) return MD_OK;
    int value=field(saved,judgment_single_block(saved,body),"値");
    int operation=field(saved,value,"処理");
    if ((query->report_operation && !str_is(saved,operation,query->report_operation)) ||
        (!query->report_operation && operation>=0 && !str_is(saved,operation,query->name))) return MD_ERROR;
    int inline_table=field(saved,value,"表"), archive=field(saved,value,"記録出力");
    MdJsonSpan range;
    if (inline_table>=0 && archive<0 && kind(saved,inline_table,MD_JSON_OBJECT)) range=spans[inline_table];
    else if (inline_table<0 && archive>=0 && archived_query_table(prior,saved,archive,
                                                                  query->report_operation,&range)) {
        wire=prior->binary;
        size=prior->binary_size;
    } else return MD_ERROR;

    const char *used=identifier_node(saved,field(saved,leaf,"識別"));
    if (!used) return MD_ERROR;
    if (!judgment_id) return MD_ERROR;
    memcpy(judgment_id,used,strlen(used)+1u);
    use_judgment(details,judgment_id);
    static const MdJsonNode table_path={.kind=MD_JSON_STRING,.text="/表",.text_len=sizeof "/表"-1u};
    source->id=judgment_id;
    source->text=wire;
    source->length=size;
    source->begin=range.begin;
    source->end=range.end;
    source->derived=true;
    source->result_pointer=&table_path;
    return MD_OK;
}

static MdStatus evaluate_json_table_csv(const RequestContext *ctx,const MdJson *j,int op,
                                        DecisionDetails *details,MdMathResult *result,const char **reason)
{
    if (ctx->input_profile->surface.c70_revision < 36 || !object_size(j,op,2u)) return MD_REJECTED;
    ChatSource source={0};
    MdStatus status=prior_json_table(ctx,j,field(j,op,"参照"),details,
                                     details->selected_judgment_id,&source,reason);
    if (status!=MD_OK || !source.text) return status;
    MdCsvTable table;
    if (md_json_table_parse_wide(source.text,source.length,source.begin,source.end,&table)!=MD_CSV_OK)
        return MD_ERROR;
    status=convert_query_table(ctx,source.id,&table,details,result,reason);
    md_csv_release(&table);
    return status;
}

static bool diff_archive_list(const MdRecorded *prior,const char *format,bool structural,
                              const char *list_name,MdJsonSpan *changes)
{
    const size_t bytes=prior->binary_size,nodes=bytes/2u+1u;
    MdJsonStorage storage={
        .nodes=malloc(nodes*sizeof(MdJsonNode)),.spans=malloc(nodes*sizeof(MdJsonSpan)),.arena=malloc(bytes+1u),
        .node_cap=nodes,.arena_cap=bytes+1u,.byte_cap=MD_BINARY_OUTPUT_LIMIT,.depth_limit=64u
    };
    bool ok=false;
    if (storage.nodes && storage.spans && storage.arena &&
        md_json_parse_document_into(&storage,prior->binary,bytes,NULL)==MD_JSON_PARSE_OK) {
        int report=diff_storage_field(&storage,0,"報告");
        int list=diff_storage_field(&storage,report,list_name);
        ok=diff_storage_value(&storage,diff_storage_field(&storage,0,"版"),MD_JSON_NUMBER,"1") &&
           diff_storage_value(&storage,diff_storage_field(&storage,0,"判断ID"),MD_JSON_STRING,prior->id) &&
           diff_storage_value(&storage,diff_storage_field(&storage,report,"比較種別"),MD_JSON_STRING,format) &&
           diff_storage_value(&storage,diff_storage_field(&storage,report,"根拠"),MD_JSON_ARRAY,NULL) &&
           (structural || diff_storage_value(&storage,diff_storage_field(&storage,report,"照合位置"),
                                            MD_JSON_ARRAY,NULL)) &&
           diff_storage_value(&storage,list,MD_JSON_ARRAY,NULL);
        if (ok) *changes=storage.spans[list];
    }
    free(storage.nodes); free(storage.spans); free(storage.arena);
    return ok;
}

static MdStatus project_archived_diff(const RequestContext *ctx,const MdRecorded *prior,MdJsonSpan changes,
                                     size_t count,const char *list_name,const char *filename,
                                     DecisionDetails *details,const char **reason)
{
    char prefix[32];
    int width=snprintf(prefix,sizeof prefix,"{\"%s\":",list_name);
    if (width<0 || (size_t)width>=sizeof prefix) return MD_ERROR;
    const char suffix[]="}\n";
    const size_t bytes=changes.end-changes.begin;
    const size_t prefix_bytes=(size_t)width;
    const size_t length=prefix_bytes+bytes+sizeof suffix-1u;
    if (!bytes || changes.end>prior->binary_size || length>MD_BINARY_OUTPUT_LIMIT) return MD_ERROR;
    char *payload=malloc(length+1u);
    if (!payload) return MD_ERROR;
    memcpy(payload,prefix,prefix_bytes);
    memcpy(payload+prefix_bytes,(const char *)prior->binary+changes.begin,bytes);
    memcpy(payload+prefix_bytes+bytes,suffix,sizeof suffix);
    MdWriter w={details->quote,0,sizeof details->quote,true};
    if (length<MD_WIRE_CAP-2000u) {
        md_write(&w,"{\"種別\":\"JSON\",\"値\":");
        md_write(&w,payload);
        md_write(&w,"}");
        MdJson check;
        if (w.ok && md_json_parse(&check,w.buf,w.len) && check.count<=MD_JSON_NODES-86u) {
            finish_chat_history(prior->id,&w,false,details,reason);
            free(payload);
            return MD_OK;
        }
    }
    if (!matches_binary_result(ctx,payload,length)) {
        free(payload);
        details->quote[0]='\0';
        *reason="SPECIALIZED_RESOURCE_LIMIT";
        return MD_OK;
    }
    w=(MdWriter){details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"件数\":");
    write_join_size(&w,count);
    if (!record_binary_output(&w,filename,payload,length,NULL)) w.ok=false;
    md_write(&w,"}}");
    finish_chat_history(prior->id,&w,false,details,reason);
    if (details->quote[0] && ctx->binary_output && !ctx->rechecking)
        *ctx->binary_output=(MdBinaryOutput){payload,length};
    else free(payload);
    return MD_OK;
}

static MdStatus project_table_diff(const RequestContext *ctx,const MdRecorded *prior,bool changes_only,
                                  DecisionDetails *details,const char **reason)
{
    MdJson saved;
    const char *capability=NULL;
    int body=-1;
    *reason="TABLE_DIFF_RESULT_UNAVAILABLE";
    if (!prior || !prior->active || prior->cancelled || prior->topic_break) return MD_OK;
    for (size_t depth=0;depth<2u;++depth) {
        const char *wire=md_record_wire(prior);
        if (!wire || !md_json_parse(&saved,wire,strlen(wire)) || !header(&saved,"判断",prior->id,ctx->scope))
            return MD_ERROR;
        body=field(&saved,0,"本体");
        capability=identifier_node(&saved,field(&saved,field(&saved,body,"専門能力"),"識別"));
        if (!table_diff_id(capability)) return MD_OK;
        int original=field(&saved,field(&saved,body,"成果"),"識別");
        const char *source=identifier_node(&saved,original);
        if (!source || !strcmp(source,prior->id)) break;
        if (depth!=0) return MD_OK;
        prior=latest_judgment(ctx,source);
        if (!prior || !prior->active || prior->cancelled || prior->topic_break) return MD_OK;
    }
    const bool structural=!strcmp(capability,structure_diff_capability);
    const bool csv=!strcmp(capability,csv_diff_capability);
    if (structural && !(ctx->input_profile->surface.c70_revision >= 32)) return MD_OK;
    const char *format=structural ? "JSON構造" : csv ? "CSV" : "JSON表";
    const char *list_name=structural ? "differences" : "changes";
    int value=-1;
    int descriptor=report_descriptor(&saved,body,&value,structural ? structure_diff_report : table_diff_report);
    int roots=field(&saved,value,"根拠"), differences=field(&saved,value,list_name);
    size_t count;
    if (!str_is(&saved,field(&saved,value,"比較種別"),format) ||
        !kind(&saved,roots,MD_JSON_ARRAY) || children(&saved,roots)!=2u ||
        !nonnegative_index(&saved,field(&saved,value,"件数"),65536u+8192u,&count)) return MD_ERROR;
    size_t inputs=0;
    for (int node=saved.nodes[roots].child;node>=0;node=saved.nodes[node].next) {
        const char *id=identifier_node(&saved,field(&saved,node,"資料ID"));
        if (!id) return MD_ERROR;
        if (str_is(&saved,field(&saved,body,"原文参照"),id)) continue;
        const MdRecorded *source=record_by_id(ctx->records,ctx->count,id);
        if (!source || !source->active || source->cancelled || source->kind!=MD_SAVE_EVIDENCE)
            return MD_OK;
        if (!inputs || strcmp(details->source_ids[0],source->id)) details->source_ids[inputs++]=source->id;
    }
    MdJsonSpan changes={0};
    if (descriptor>=0) {
        if (!verify_binary_descriptor(prior,&saved,descriptor) ||
            !diff_archive_list(prior,format,structural,list_name,&changes)) return MD_ERROR;
    } else if (!kind(&saved,differences,MD_JSON_ARRAY) || children(&saved,differences)!=count) return MD_ERROR;

    if (changes_only && descriptor>=0) {
        MdStatus status=project_archived_diff(ctx,prior,changes,count,list_name,
            structural ? structure_diff_projection : table_diff_projection,details,reason);
        if (status!=MD_OK || !details->quote[0]) return status;
    } else {
        MdWriter w={details->quote,0,sizeof details->quote,true};
        md_write(&w,"{\"種別\":\"JSON\",\"値\":{");
        if (changes_only) {
            md_quote_n(&w,list_name,strlen(list_name)); md_write(&w,":");
            md_write_json(&w,&saved,differences);
        } else {
            md_write(&w,"\"元判断\":"); md_quote_n(&w,prior->id,strlen(prior->id));
            md_write(&w,structural ?
                ",\"比較方法\":\"オブジェクトのキーと配列の添字で対応付け、数値は値を厳密に比較します。差分は両側の原文位置で確認できます。\"" :
                ",\"比較方法\":\"同じ列順の表を復号済みのキーと値で照合し、左の行・列順の差分に右だけの行を続けます。\"");
            md_write(&w,",\"件数\":"); write_join_size(&w,count);
            if (descriptor>=0) {
                md_write(&w,",\"記録参照\":"); md_write_json(&w,&saved,descriptor);
                md_write(&w,",\"根拠\":"); md_write_json(&w,&saved,roots);
            } else {
                md_write(&w,",\"報告\":"); md_write_json(&w,&saved,value);
            }
        }
        md_write(&w,"}}");
        finish_chat_history(prior->id,&w,false,details,reason);
    }
    if (details->quote[0]) {
        details->capability_id=structural ? structure_diff_capability :
                              csv ? csv_diff_capability : json_diff_capability;
        details->capability_version="1";
        *reason=changes_only ? "TABLE_DIFF_CHANGES_READY" : "CHAT_EXPLANATION_READY";
    }
    return MD_OK;
}

typedef enum { TABLE_CSV, TABLE_XLSX, TABLE_ALL } TableMaterial;

typedef struct {
    const MdRecorded *record;
    MdFieldWitness span;
} DocumentFieldRef;

typedef struct {
    char value[513];
    size_t bytes, documents;
    DocumentFieldRef match, conflict, missing, unreadable;
} DocumentTableCondition;

static bool review_artifact_label(const char *name);

static MdStatus document_table_condition(const RequestContext *ctx,CsvName label,TableMaterial material,
                                         DocumentTableCondition *condition,CsvSelection *selection,
                                         DecisionDetails *details,const char **reason)
{
    const MdRecorded *records[DOCUMENT_COLLECTION_LIMIT];
    const MdRecorded *tables[MD_PURPOSE_DOCUMENTS];
    size_t visible, used=0, table_count=0;
    MdStatus status=attached_records(ctx,false,records,&visible,reason);
    if (status!=MD_OK || *reason) return status;
    for (size_t i=visible;i>0;--i) {
        const MdRecorded *r=records[i-1u];
        if (md_attachment_binary_only(r->attachment_kind)) continue;
        ChatSource source={0};
        MdDocumentView view;
        if (!read_attached_source(ctx,r,&source) || !md_document_read(&source.saved,&view)) return MD_ERROR;
        int format=field(&source.saved,view.projection,"形式");
        bool xlsx=str_is(&source.saved,format,"XLSX");
        bool csv=view.projection<0 && md_document_csv_name(view.label->text);
        if (csv || xlsx) {
            if ((material==TABLE_CSV && !csv) || (material==TABLE_XLSX && !xlsx)) continue;
            if (table_count==MD_PURPOSE_DOCUMENTS) { *reason="SPECIALIZED_RESOURCE_LIMIT"; return MD_OK; }
            tables[table_count++]=r;
            details->source_ids[used++]=r->id;
            continue;
        }
        ++condition->documents;
        details->source_ids[used++]=r->id;
        if (!source.length || (view.projection<0 && review_artifact_label(view.label->text))) {
            if (!condition->unreadable.record) condition->unreadable.record=r;
            continue;
        }
        MdFieldObservation field_value;
        md_document_direct_field(source.text,source.length,label.text,label.size,&field_value);
        for (size_t k=0;k<field_value.shown;++k) {
            MdFieldWitness f=field_value.witness[k];
            size_t width=f.value_end-f.value_begin;
            DocumentFieldRef witness={r,f};
            if (!width) {
                if (!condition->missing.record) condition->missing=witness;
            } else if (!condition->match.record) {
                if (width>=sizeof condition->value) return MD_ERROR;
                memcpy(condition->value,source.text+f.value_begin,width);
                condition->bytes=width;
                condition->match=witness;
            } else if (!condition->conflict.record &&
                       (width!=condition->bytes || memcmp(condition->value,source.text+f.value_begin,width))) {
                condition->conflict=witness;
            }
        }
    }
    if (!table_count) { *reason="DOCUMENT_NOT_AVAILABLE"; return MD_OK; }
    selection->documents=calloc(table_count,sizeof *selection->documents);
    if (!selection->documents) return MD_ERROR;
    selection->count=table_count;
    for (size_t i=0;i<table_count;++i)
        if (!read_attached_source(ctx,tables[i],&selection->documents[i].source)) return MD_ERROR;
    return MD_OK;
}

static bool write_document_condition(const RequestContext *ctx,MdWriter *w,CsvName label,
                                      const DocumentTableCondition *condition,bool *bound)
{
    *bound=condition->match.record && !condition->conflict.record &&
           !condition->missing.record && !condition->unreadable.record;
    const char *state=*bound ? "確定" : condition->conflict.record ? "競合" :
                      condition->unreadable.record ? "読み取り不能" :
                      condition->missing.record ? "項目未確定" :
                      condition->documents ? "項目なし" : "資料なし";
    md_write(w,"{\"状態\":"); md_quote_n(w,state,strlen(state));
    md_write(w,",\"項目\":"); md_quote_n(w,label.text,label.size);
    if (*bound) {
        md_write(w,",\"値\":"); md_quote_n(w,condition->value,condition->bytes);
    }
    md_write(w,",\"根拠\":[");
    const DocumentFieldRef refs[]={condition->match,condition->conflict,
                                  condition->missing,condition->unreadable};
    bool first=true;
    for (size_t i=0;i<sizeof refs/sizeof *refs;++i) {
        if (!refs[i].record) continue;
        ChatSource source={0};
        char hash[65];
        if (!read_attached_source(ctx,refs[i].record,&source) ||
            !md_artifact_sha256(source.text,source.length,hash)) return false;
        if (!first) md_write(w,",");
        first=false;
        MdFieldWitness f=refs[i].span;
        md_write(w,"{\"参照\":");
        write_specialized_origin_sealed(w,&source,f.begin,f.end,hash);
        if (f.line) {
            char line[64];
            int n=snprintf(line,sizeof line,",\"行\":%zu,\"本文\":",f.line);
            if (n<0 || (size_t)n>=sizeof line) return false;
            md_write(w,line);
            md_quote_n(w,source.text+f.begin,f.end-f.begin);
            if (f.value_begin!=f.value_end)
                write_language_span(w,"値位置",(MdChatSpan){f.value_begin,f.value_end});
        }
        md_write(w,"}");
    }
    md_write(w,"]}");
    return true;
}

static bool csv_sum_spans(const RequestContext *ctx,const MdJson *j,int op,CsvName names[3])
{
    int list=field(j,op,"入力位置列");
    if (!kind(j,list,MD_JSON_ARRAY) || children(j,list)!=3u) return false;
    MdChatSpan spans[3];
    int node=j->nodes[list].child;
    for (size_t k=0;k<3u;++k,node=j->nodes[node].next) {
        MdChatSpan *s=&spans[k];
        if (!span_value(j,node,ctx->source,ctx->source_len,&s->begin,&s->end) ||
            s->begin<ctx->begin || s->end>ctx->end || s->begin==s->end) return false;
        for (size_t i=0;i<k;++i)
            if (s->begin<spans[i].end && spans[i].begin<s->end) return false;
        names[k]=(CsvName){ctx->source+s->begin,s->end-s->begin};
    }
    return true;
}

static bool csv_document_row_present(const CsvDocument *doc,size_t row)
{
    if (!doc->first_row) return true;
    /* Worksheet projections retain empty grid rows to preserve cell coordinates. */
    for (size_t column=0;column<doc->table.columns;++column)
        if (md_csv_cell(&doc->table,row,column)->decoded_bytes) return true;
    return false;
}

static MdStatus csv_document_sum(const RequestContext *ctx,const MdJson *j,int op,TableMaterial material,
                                  DecisionDetails *details,MdMathResult *result,const char **reason)
{
    CsvName names[3];
    if (!csv_sum_spans(ctx,j,op,names)) return MD_REJECTED;
    CsvSelection selection={0};
    DocumentTableCondition condition={0};
    MdStatus status=document_table_condition(ctx,names[2],material,&condition,&selection,details,reason);
    if (status!=MD_OK || *reason) goto done;
    MdWriter w={details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"資料条件\":");
    bool bound;
    if (!write_document_condition(ctx,&w,names[2],&condition,&bound)) {status=MD_ERROR; goto done;}
    selection.members=calloc(MD_CSV_ROW_LIMIT,sizeof *selection.members);
    if (!selection.members) {status=MD_ERROR; goto done;}
    const CsvName wanted={condition.value,condition.bytes};
    size_t rows=0, matched=0, numbers=0;
    for (size_t i=0;i<selection.count;++i) {
        CsvDocument *doc=&selection.documents[i];
        if (!csv_document_coordinates(doc)) { status=MD_ERROR; goto done; }
        MdCsvStatus parsed=csv_document_table(doc,ctx->csv_text,bound ? names[0] : (CsvName){0},
                                              names[1],doc->first_row!=0);
        if (parsed!=MD_CSV_OK) { *reason=csv_extended_failure(parsed); goto done; }
        for (size_t row=1;row<doc->table.rows;++row) {
            if (!csv_document_row_present(doc,row)) continue;
            ++rows;
            char decoded[MD_TEXT_LIMIT+1u];
            if (bound && !csv_key_matches(&doc->table,row,doc->key,wanted,decoded)) continue;
            ++matched;
            const MdCsvCell *cell=md_csv_cell(&doc->table,row,doc->value);
            if (!md_csv_decode(&doc->table,cell,decoded,sizeof decoded)) { status=MD_ERROR; goto done; }
            if (strspn(decoded," \t\r\n")==cell->decoded_bytes) continue;
            if (numbers==MD_CSV_ROW_LIMIT-1u) { *reason="CSV_RESOURCE_LIMIT"; goto done; }
            selection.members[numbers++]=(CsvMember){doc,row};
        }
    }
    const char *scope=bound ? "資料条件による絞込" : "条件なしの独立集計";
    const char *outcome=numbers ? "合計" : matched ? "空欄のみ" : "一致行なし";
    md_write(&w,",\"集計範囲\":"); md_quote_n(&w,scope,strlen(scope));
    md_write(&w,",\"集計結果\":"); md_quote_n(&w,outcome,strlen(outcome));
    char counts[162];
    int n=snprintf(counts,sizeof counts,",\"資料数\":%zu,\"全行数\":%zu,\"対象行数\":%zu,"
                   "\"数値件数\":%zu,\"空欄件数\":%zu",selection.count,rows,matched,numbers,matched-numbers);
    if (n<0 || (size_t)n>=sizeof counts) { status=MD_ERROR; goto done; }
    md_write(&w,counts);
    md_write(&w,",\"指定列\":["); md_quote_n(&w,names[0].text,names[0].size);
    md_write(&w,","); md_quote_n(&w,names[1].text,names[1].size); md_write(&w,"]");
    md_write(&w,",\"根拠\":"); csv_selection_origins(&w,&selection,true);
    if (numbers) {
        char proof[MD_WIRE_CAP];
        MdWriter ratios={proof,0,sizeof proof,true};
        CsvValues values={.members=selection.members,.knowledge=ctx->knowledge,.ratios=&ratios,.table_units=true};
        MdMathResult total;
        if (!csv_group_unit(&values,numbers)) { *reason=values.reason; goto done; }
        status=md_math_sum_values(numbers,csv_math_value,&values,&total);
        if (status!=MD_OK || !total.adopted) { *reason=values.reason ? values.reason : total.reason; goto done; }
        md_write(&w,",\"合計\":"); md_write(&w,total.value);
        if (values.unit[0]) {
            md_write(&w,",\"単位ID\":"); md_quote_n(&w,values.unit,strlen(values.unit));
        }
        if (ratios.len) { md_write(&w,",\"換算根拠\":["); md_write(&w,proof); md_write(&w,"]"); }
        md_write(&w,",\"採用セル位置\":[");
        for (size_t i=0;i<numbers && i<MD_REVIEW_WITNESSES;++i) {
            if (i) md_write(&w,",");
            write_csv_member(&w,&selection.members[i]);
        }
        md_write(&w,"]");
    }
    md_write(&w,"}}");
    status=complete_specialized_block(ctx,details,result,&w,reason,"DOCUMENT_TABLE_SUM_READY");
done:
    if (!result->adopted) details->quote[0]='\0';
    release_csv_selection(&selection);
    return status;
}

static MdStatus evaluate_csv_extended(const RequestContext *ctx, const MdJson *j, int op,
                                      DecisionDetails *details, MdMathResult *result, const char **reason)
{
    int operation=field(j,op,"演算");
    bool json_table=str_is(j,operation,"JSON集計");
    if (json_table && !(ctx->input_profile->surface.c70_revision >= 24)) return MD_REJECTED;
    bool grouped=json_table || str_is(j,operation,"CSV集計");
    MdChatSpan inputs[2];
    size_t count;
    int left_ref = field(j,op,"参照"), right_ref = field(j,op,"比較参照");
    int collection=field(j,op,"計算種別");
    bool named_json=json_table && str_is(j,collection,"資料名");
    int media=field(j,left_ref,"媒体");
    if ((ctx->input_profile->surface.c70_revision >= 45) && media>=0 && grouped && !json_table &&
        str_is(j,collection,"添付集合") && right_ref<0 &&
        object_size(j,op,4u) && object_size(j,left_ref,2u) && str_is(j,field(j,left_ref,"種別"),"資料")) {
        TableMaterial material;
        if (str_is(j,media,"CSV")) material=TABLE_CSV;
        else if (str_is(j,media,"XLSX")) material=TABLE_XLSX;
        else if (str_is(j,media,"表")) material=TABLE_ALL;
        else return MD_REJECTED;
        return csv_document_sum(ctx,j,op,material,details,result,reason);
    }
    if (collection>=0 && !named_json) {
        if (!(ctx->input_profile->surface.c70_revision >= 9) || !grouped || json_table || !str_is(j,collection,"添付集合") ||
            !object_size(j,op,right_ref>=0 ? 5u : 4u) || !object_size(j,left_ref,1) ||
            !str_is(j,field(j,left_ref,"種別"),"資料")) return MD_REJECTED;
        MdChatSpan filter;
        if (right_ref>=0) {
            if (!csv_filter_arguments(ctx,j,op,right_ref,inputs,&filter)) return MD_REJECTED;
        } else if (!specialized_inputs(ctx,j,op,inputs,&count) || count!=2u) return MD_REJECTED;
        return csv_collection_groups(ctx,inputs,right_ref>=0 ? &filter : NULL,details,result,reason);
    }
    if (!specialized_inputs(ctx,j,op,inputs,&count) ||
        !object_size(j,op,grouped ? 3u+(size_t)named_json : 4u) || !kind(j,left_ref,MD_JSON_OBJECT) ||
        (grouped ? count != 2u : !kind(j,right_ref,MD_JSON_OBJECT))) return MD_REJECTED;
    if (count == 1u) inputs[1] = inputs[0];
    ChatSource left = {0}, right = {0};
    char raw[2][MD_ARTIFACT_LIMIT+1u];
    bool result_refs=ctx->csv_views && !json_table;
    bool previous_json=json_table &&
        (str_is(j,field(j,left_ref,"種別"),"判断") || str_is(j,field(j,left_ref,"種別"),"未確定"));
    MdStatus resolved=named_json ? named_table_source(ctx,j,left_ref,&left,details,reason) :
                      previous_json ? prior_json_table(ctx,j,left_ref,details,
                                                       details->selected_judgment_id,&left,reason) :
                      result_refs ? csv_source(ctx,j,left_ref,&left,details,raw[0],reason) :
                                    chat_source(ctx,j,left_ref,&left,details,reason);
    if (resolved != MD_OK || !left.text) return resolved;
    if (!grouped) {
        resolved = result_refs ? csv_source(ctx,j,right_ref,&right,details,raw[1],reason) :
                                 chat_source(ctx,j,right_ref,&right,details,reason);
        if (resolved != MD_OK || !right.text) return resolved;
        details->document_id = left.literal || left.derived ? NULL : left.id;
        details->other_document = right.literal || right.derived ? NULL : right.id;
    }

    CsvName names[2];
    char decoded[2][MD_TEXT_LIMIT+1u];
    for (size_t i=0;i<2u;++i) {
        names[i]=(CsvName){ctx->source+inputs[i].begin,inputs[i].end-inputs[i].begin};
        if (json_table && !selected_table_text(ctx,inputs[i],&names[i],decoded[i])) {
            *reason="JSON_TABLE_INVALID";
            return MD_OK;
        }
    }
    MdCsvTable a = {0}, b = {0};
    size_t cols[2];
    MdCsvStatus status;
    if (!json_table) status=md_csv_parse(left.text,left.length,left.begin,left.end,ctx->csv_text,&a);
    else if ((ctx->input_profile->surface.c70_revision >= 25)) status=md_json_table_parse_wide(left.text,left.length,left.begin,left.end,&a);
    else status=md_json_table_parse(left.text,left.length,left.begin,left.end,&a);
    if (status!=MD_CSV_OK && json_table) {
        md_csv_release(&a);
        if (status==MD_CSV_NO_MEMORY) return MD_ERROR;
        *reason=status==MD_CSV_LIMIT ? "SPECIALIZED_RESOURCE_LIMIT" :
                status==MD_CSV_DUPLICATE_COLUMN ? "CSV_DUPLICATE_COLUMN" : "JSON_TABLE_INVALID";
        return MD_OK;
    }
    if (status == MD_CSV_OK && !grouped)
        status = md_csv_parse(right.text,right.length,right.begin,right.end,ctx->csv_text,&b);
    for (size_t i = 0; i < 2u && status == MD_CSV_OK; ++i)
        status=md_csv_column(i==0 || grouped ? &a : &b,names[i].text,names[i].size,&cols[i]);

    MdWriter w = {details->quote,0,sizeof details->quote,true};
    if (status == MD_CSV_OK && grouped && cols[0] == cols[1]) {
        *reason = "CSV_STATISTICS_SAME_COLUMN";
        status = MD_CSV_INVALID;
    } else if (status != MD_CSV_OK) {
        *reason = csv_extended_failure(status);
    } else {
        char digest[65], content[65];
        const char *sealed=NULL;
        if (json_table) {
            if (!md_artifact_sha256(left.text+a.begin,a.end-a.begin,digest)) {
                md_csv_release(&a);
                return MD_ERROR;
            }
            sealed=digest;
            if (!left.literal && (a.begin || a.end!=left.length)) {
                if (!md_artifact_sha256(left.text,left.length,content)) {
                    md_csv_release(&a);
                    return MD_ERROR;
                }
                sealed=content;
            }
        }
        md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"根拠\":[");
        write_specialized_origin_sealed(&w,&left,a.begin,a.end,sealed);
        if (!grouped) {
            md_write(&w,",");
            write_specialized_origin(&w,&right,b.begin,b.end);
        }
        md_write(&w,"],\"指定列\":[");
        md_quote_n(&w,names[0].text,names[0].size);
        md_write(&w,",");
        md_quote_n(&w,names[1].text,names[1].size);
        md_write(&w,"]");
        if (json_table) {
            md_write(&w,",\"表SHA256\":");
            md_quote_n(&w,digest,64u);
            md_write(&w,",\"列名原文位置\":[");
            write_csv_cell_range(&w,md_csv_cell(&a,0,cols[0]));
            md_write(&w,",");
            write_csv_cell_range(&w,md_csv_cell(&a,0,cols[1]));
            md_write(&w,"]");
        }
        *reason = NULL;
        if (grouped) resolved = write_csv_groups(&w,&a,cols[0],cols[1],NULL,ctx->knowledge,reason);
        else write_csv_join(&w,&a,cols[0],&b,cols[1],reason);
        md_write(&w,"}}");
    }
    md_csv_release(&b);
    md_csv_release(&a);
    if (resolved != MD_OK) return resolved;
    if (*reason) {
        details->quote[0] = '\0';
        return MD_OK;
    }
    return complete_specialized_block(ctx,details,result,&w,reason,
                                      json_table ? "JSON_TABLE_GROUPED" : grouped ? "CSV_GROUPED" : "CSV_JOINED");
}

static const MdRecorded *recent_table_groups(const RequestContext *ctx)
{
    size_t visible=chat_judgment_horizon(ctx,NULL);
    for (size_t i=visible;i;--i) {
        const MdRecorded *record=&ctx->records[i-1u];
        if (record->topic_break) break;
        const char *wire=record->request_wire;
        MdJson request;
        if (!wire) continue;
        if (!md_json_parse(&request,wire,strlen(wire))) return NULL;
        int op=field(&request,field(&request,0,"本体"),"操作"), operation=field(&request,op,"演算");
        if (!str_is(&request,operation,"CSV集計") && !str_is(&request,operation,"JSON集計"))
            continue;
        if (record->active || record->cancelled || record->effective_wire) return record;
        /* A held input never produced a summary. Preserve the last adopted
           summary, but stop at a result withdrawn after adoption. */
        wire=record->wire;
        if (!wire || !md_json_parse(&request,wire,strlen(wire)) ||
            !header(&request,"判断",record->id,ctx->scope)) return record;
        int body=field(&request,0,"本体");
        if (str_is(&request,field(&request,body,"採否"),"採用")) return record;
    }
    return NULL;
}

static int group_mean(const MdJson *report,int group)
{
    return field(report,field(report,group,"統計"),"平均");
}

static MdStatus evaluate_table_group_mean(const RequestContext *ctx,const MdJson *j,int op,
                                          DecisionDetails *details,MdMathResult *result,const char **reason)
{
    int ref=field(j,op,"参照");
    if (!(ctx->input_profile->surface.c70_revision >= 24) || !object_size(j,op,2u) || !object_size(j,ref,1u) ||
        !str_is(j,field(j,ref,"種別"),"判断")) return MD_REJECTED;
    *reason="TABLE_GROUP_PRIOR_UNAVAILABLE";
    const MdRecorded *prior=recent_table_groups(ctx);
    if (!prior) return MD_OK;
    use_judgment(details,prior->id);
    if (!prior->active || prior->cancelled || prior->kind!=MD_SAVE_JUDGMENT) return MD_OK;
    const char *wire=md_record_wire(prior);
    MdJson report;
    if (!wire || !md_json_parse(&report,wire,strlen(wire)) ||
        !header(&report,"判断",prior->id,ctx->scope)) return MD_ERROR;
    int body=field(&report,0,"本体");
    if (!str_is(&report,field(&report,body,"状態"),"回答確定") ||
        !str_is(&report,field(&report,body,"採否"),"採用")) return MD_OK;
    int capability=field(&report,field(&report,body,"専門能力"),"識別");
    if (!str_is(&report,capability,"csv-group-statistics") &&
        !str_is(&report,capability,"json-table-group-statistics")) return MD_OK;
    int blocks=field(&report,body,"成果ブロック");
    if (!kind(&report,blocks,MD_JSON_ARRAY) || children(&report,blocks)!=1u) return MD_ERROR;
    int block=report.nodes[blocks].child, value=field(&report,block,"値");
    int groups=field(&report,value,"群"), sources=field(&report,value,"根拠");
    if (!kind(&report,groups,MD_JSON_ARRAY) || !children(&report,groups) ||
        !kind(&report,sources,MD_JSON_ARRAY)) return MD_ERROR;
    int first=report.nodes[groups].child;
    int unit=field(&report,first,"単位ID"), maximum=group_mean(&report,first);
    if (unit>=0 && !nonempty_string(&report,unit)) return MD_ERROR;
    for (int group=first;group>=0;group=report.nodes[group].next) {
        int candidate=group_mean(&report,group), candidate_unit=field(&report,group,"単位ID"), order;
        if (!kind(&report,field(&report,group,"キー"),MD_JSON_STRING) ||
            !kind(&report,field(&report,group,"キーと値の原文位置列"),MD_JSON_ARRAY) ||
            !exact_scalar(&report,candidate) ||
            !md_math_compare_values(&report,candidate,maximum,&order)) return MD_ERROR;
        if ((unit>=0 && !str_is(&report,candidate_unit,report.nodes[unit].text)) ||
            (unit<0 && candidate_unit>=0)) {
            *reason="TABLE_GROUP_MEAN_UNIT_MISMATCH";
            return MD_OK;
        }
        if (order>0) maximum=candidate;
    }
    MdWriter w={details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"元判断\":");
    md_quote_n(&w,prior->id,strlen(prior->id));
    md_write(&w,",\"最高平均\":");
    md_write_json(&w,&report,maximum);
    if (unit>=0) {
        md_write(&w,",\"単位ID\":");
        md_write_json(&w,&report,unit);
    }
    md_write(&w,",\"首位キー\":[");
    bool emitted=false;
    for (int group=first;group>=0;group=report.nodes[group].next) {
        int order;
        if (!md_math_compare_values(&report,group_mean(&report,group),maximum,&order)) return MD_ERROR;
        if (order) continue;
        if (emitted) md_write(&w,",");
        md_write_json(&w,&report,field(&report,group,"キー"));
        emitted=true;
    }
    md_write(&w,"],\"群平均\":[");
    for (int group=first;group>=0;group=report.nodes[group].next) {
        if (group!=first) md_write(&w,",");
        md_write(&w,"{\"キー\":");
        md_write_json(&w,&report,field(&report,group,"キー"));
        md_write(&w,",\"平均\":");
        md_write_json(&w,&report,group_mean(&report,group));
        md_write(&w,",\"キーと値の原文位置列\":");
        md_write_json(&w,&report,field(&report,group,"キーと値の原文位置列"));
        md_write(&w,"}");
    }
    md_write(&w,"],\"根拠\":");
    md_write_json(&w,&report,sources);
    int digest=field(&report,value,"表SHA256");
    if (digest>=0) {
        md_write(&w,",\"表SHA256\":");
        md_write_json(&w,&report,digest);
    }
    md_write(&w,"}}");
    return complete_specialized_block(ctx,details,result,&w,reason,"TABLE_GROUP_MEAN_MAXIMUM");
}

static void write_analysis_list(MdWriter *w,const char *text,size_t bytes,bool bare)
{
    if (!bare) {
        if (!w->ok || bytes>=w->cap-w->len) { w->ok=false; return; }
        memcpy(w->buf+w->len,text,bytes);
        w->len+=bytes;
        w->buf[w->len]='\0';
        return;
    }
    md_write(w,"[");
    bool quoted=false, escaped=false;
    for (size_t at=0;at<bytes;) {
        if (!quoted && bytes-at>=3u) {
            if (!memcmp(text+at,"、",3u) || !memcmp(text+at,"，",3u)) {
                md_write(w,","); at+=3u; continue;
            }
            if (!memcmp(text+at,"　",3u)) {
                md_write(w," "); at+=3u; continue;
            }
        }
        char ch=text[at++];
        char utf8_byte[]={ch,'\0'};
        md_write(w,utf8_byte);
        if (escaped) escaped=false;
        else if (quoted && ch=='\\') escaped=true;
        else if (ch=='"') quoted=!quoted;
    }
    md_write(w,"]");
}

static bool analysis_prior_column(MdWriter *w,const MdJson *saved,int rows,const char *name)
{
    md_quote_n(w,name,strlen(name));
    md_write(w,":[");
    int first=saved->nodes[rows].child;
    for (int item=first;item>=0;item=saved->nodes[item].next) {
        int term=field(saved,item,name);
        if (!exact_scalar(saved,term)) return false;
        if (item!=first) md_write(w,",");
        md_write_json(w,saved,term);
    }
    md_write(w,"]");
    return w->ok;
}

static MdStatus prior_distribution_input(const RequestContext *ctx,MdChatSpan event,
                                         DecisionDetails *details,MdWriter *data,const char **reason)
{
    *reason="DISTRIBUTION_PRIOR_UNAVAILABLE";
    const MdRecorded *prior=recent_operation(ctx,"有限分布",RECENT_TYPED_REQUEST);
    if (!prior) return MD_OK;
    use_judgment(details,prior->id);
    const char *wire=md_record_wire(prior);
    MdJson saved;
    if (!wire || !md_json_parse(&saved,wire,strlen(wire)) ||
        !header(&saved,"判断",prior->id,ctx->scope)) return MD_ERROR;
    int body=field(&saved,0,"本体"), skill=field(&saved,body,"専門能力"), blocks=field(&saved,body,"成果ブロック");
    if (!str_is(&saved,field(&saved,body,"状態"),"回答確定") ||
        !str_is(&saved,field(&saved,body,"採否"),"採用") ||
        !str_is(&saved,field(&saved,skill,"識別"),"exact-finite-distribution") ||
        !kind(&saved,blocks,MD_JSON_ARRAY) || children(&saved,blocks)!=1u) return MD_OK;
    int block=saved.nodes[blocks].child;
    int value=field(&saved,block,"値");
    int descriptor=(ctx->input_profile->surface.c70_revision >= 21) ? report_descriptor(&saved,body,&value,math_report_name) : -1;
    if (descriptor>=0) {
        MdJson index;
        if (!verify_math_report(prior,&saved,descriptor,"有限分布",&index)) return MD_ERROR;
        int input=field(&index,0,"入力");
        if (input<0) return MD_OK;
        int outcomes=field(&index,input,"値"), weights=field(&index,input,"重み");
        if (!object_size(&index,input,2u) || !kind(&index,outcomes,MD_JSON_ARRAY) ||
            !kind(&index,weights,MD_JSON_ARRAY)) return MD_ERROR;
        md_write(data,"{\"値\":");
        md_write_json(data,&index,outcomes);
        md_write(data,",\"重み\":");
        md_write_json(data,&index,weights);
    } else {
        int distribution=field(&saved,value,"結果"), rows=field(&saved,value,"検算");
        size_t count;
        if (!str_is(&saved,field(&saved,block,"種別"),"JSON") || !kind(&saved,rows,MD_JSON_ARRAY) ||
            !nonnegative_index(&saved,field(&saved,distribution,"件数"),MD_JSON_NODES,&count) ||
            !count || children(&saved,rows)!=count) return MD_OK;
        md_write(data,"{");
        if (!analysis_prior_column(data,&saved,rows,"値")) return MD_ERROR;
        md_write(data,",");
        if (!analysis_prior_column(data,&saved,rows,"重み")) return MD_ERROR;
    }

    md_write(data,",\"事象値\":[");
    md_quote_n(data,ctx->source+event.begin,event.end-event.begin);
    md_write(data,"]}");
    *reason=data->ok ? NULL : "SPECIALIZED_RESOURCE_LIMIT";
    return MD_OK;
}

static MdStatus inline_analysis_source(const RequestContext *ctx,const MdJson *j,int op,
                                        ChatSource *source,DecisionDetails *details,MdJson *data,
                                        bool *linear_equations,const char **reason)
{
    int mode=field(j,op,"計算種別"), ref=field(j,op,"参照"), name=field(j,op,"演算");
    bool distribution=str_is(j,name,"有限分布");
    bool previous=str_is(j,mode,"前回分布"), bare=str_is(j,mode,"列挙");
    bool natural_equations=str_is(j,mode,"自然式");
    if (linear_equations) *linear_equations=false;
    if (!(ctx->input_profile->surface.c70_revision >= 19) || !object_size(j,op,4u) ||
        (!distribution && !str_is(j,name,"連立一次方程式")) ||
        (!previous && !bare && !natural_equations && !str_is(j,mode,"配列"))) return MD_REJECTED;
    MdChatSpan spans[3]; size_t count;
    if (!input_spans(ctx,j,op,spans,3u,&count)) return MD_REJECTED;
    for (size_t i=0;i<count;++i)
        if (spans[i].begin>=spans[i].end) return MD_REJECTED;
    if (natural_equations) {
        size_t begin,end;
        if (distribution || count!=1u || !linear_equations ||
            !algebra_source_span(ctx,j,ref,&begin,&end) ||
            begin!=spans[0].begin || end!=spans[0].end) return MD_REJECTED;
        source->id=ctx->oid; source->text=ctx->source; source->length=ctx->source_len;
        source->begin=begin; source->end=end; source->literal=true;
        *linear_equations=true;
        return MD_OK;
    }
    char raw[MD_JSON_LIMIT+1u];
    MdWriter out={raw,0,sizeof raw,true};
    if (previous) {
        if (!distribution || count!=1u || !object_size(j,ref,1u) ||
            !str_is(j,field(j,ref,"種別"),"判断")) return MD_REJECTED;
        MdStatus status=prior_distribution_input(ctx,spans[0],details,&out,reason);
        if (status!=MD_OK || *reason) return status;
    } else {
        size_t begin,end;
        if ((!distribution && count!=2u) || (bare && (!distribution || count!=2u)) ||
            !algebra_source_span(ctx,j,ref,&begin,&end) || begin!=spans[0].begin || end!=spans[count-1u].end)
            return MD_REJECTED;
        const char *keys[3]={"係数","定数",NULL};
        if (distribution) {
            keys[0]=count==1u ? "重み" : "値"; keys[1]="重み"; keys[2]="事象値";
        }
        md_write(&out,"{");
        for (size_t i=0;i<count;++i) {
            if (i) md_write(&out,",");
            md_quote_n(&out,keys[i],strlen(keys[i]));
            md_write(&out,":");
            write_analysis_list(&out,ctx->source+spans[i].begin,spans[i].end-spans[i].begin,bare);
        }
        md_write(&out,"}");
    }
    if (!out.ok) { *reason="SPECIALIZED_RESOURCE_LIMIT";return MD_OK; }
    if (!md_json_parse_document(data,raw,out.len,NULL)) { *reason="ANALYSIS_INPUT_INVALID";return MD_OK; }
    if (!previous && !natural_equations) {
        for (size_t i=1;i<data->count;++i) {
            if (data->nodes[i].kind!=MD_JSON_OBJECT) continue;
            *reason=distribution ? "DISTRIBUTION_VALUE_INVALID" : "LINEAR_VALUE_INVALID";
            return MD_OK;
        }
    }
    source->id=ctx->oid; source->text=ctx->source; source->length=ctx->source_len;
    source->begin=spans[0].begin; source->end=spans[count-1u].end; source->literal=true;
    return MD_OK;
}

static MdStatus evaluate_specialized_analysis(const RequestContext *ctx, const MdJson *j, int op,
                                              DecisionDetails *details, MdMathResult *result,
                                              const char **reason)
{
    int name = field(j,op,"演算"), ref = field(j,op,"参照");
    bool inline_data=field(j,op,"入力位置列")>=0;
    ChatSource source = {0};
    MdJson data;
    MdStatus status;
    bool linear_equations=false;
    int root=0;
    if (inline_data) {
        status=inline_analysis_source(ctx,j,op,&source,details,&data,&linear_equations,reason);
        if (status!=MD_OK || !source.text) return status;
    } else {
        if (!object_size(j,op,2) || !kind(j,ref,MD_JSON_OBJECT)) return MD_REJECTED;
        status=analysis_json_source(ctx,j,ref,details,&source,&data,&root,NULL,reason);
        if (status!=MD_OK || !source.text) return status;
    }
    bool statistics=str_is(j,name,"記述統計"), distribution=str_is(j,name,"有限分布");
    MdWriter value={0}, evidence={0};
    char *storage=statistics ? NULL : math_report_buffers(ctx,&value,&evidence);
    if (statistics) {
        bool array = kind(&data,root,MD_JSON_ARRAY);
        int values = array ? root : field(&data,root,"数値");
        status = (array || object_size(&data,root,1)) && values >= 0 ?
                 md_math_statistics_json(&data,values,result) : MD_REJECTED;
    } else if (distribution) {
        int weights = field(&data,root,"重み"), values = field(&data,root,"値");
        int event = field(&data,root,"事象値");
        size_t fields = 1u+(values >= 0 ? 1u : 0u)+(event >= 0 ? 1u : 0u);
        status=MD_REJECTED;
        if (object_size(&data,root,fields) && weights>=0 && (event<0 || values>=0))
            status=storage ? md_math_distribution_report(&data,weights,values,event,inline_data,result,&value,&evidence) :
                             md_math_distribution_inputs(&data,weights,values,event,inline_data,result);
    } else if (linear_equations) {
        status=md_math_linear_equations_report(source.text+source.begin,source.end-source.begin,
                                               ctx->input_profile->surface.c70_revision >= 126 ? 1u : 2u,
                                               result,storage ? &value : NULL,storage ? &evidence : NULL);
    } else {
        int matrix = field(&data,root,"係数"), constants = field(&data,root,"定数");
        status=MD_REJECTED;
        if (object_size(&data,root,2) && matrix>=0 && constants>=0)
            status=storage ? md_math_linear_system_report(&data,matrix,constants,inline_data,result,&value,&evidence) :
                             md_math_linear_system_inputs(&data,matrix,constants,inline_data,result);
    }
    if (status==MD_REJECTED) {
        *reason="ANALYSIS_INPUT_INVALID";
        status=MD_OK;
    } else if (status==MD_OK) {
        *reason=result->reason;
        if (result->adopted) {
            result->adopted=false;
            *reason="SPECIALIZED_RESOURCE_LIMIT";
            if (!storage || math_report_inline(result,&value,&evidence)) {
                MdWriter w={details->quote,0,sizeof details->quote,true};
                md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"結果\":");
                md_write(&w,result->value);
                if (result->evidence[0] && strcmp(result->evidence,"[]")) {
                    md_write(&w,",\"検算\":");
                    md_write(&w,result->evidence);
                }
                md_write(&w,",\"根拠\":");
                write_specialized_origin(&w,&source,source.begin,source.end);
                md_write(&w,"}}");
                status=complete_specialized_block(ctx,details,result,&w,reason,result->reason);
            }
            if (status==MD_OK && storage && !result->adopted)
                status=publish_math_report(ctx,details,result,distribution ? "有限分布" : "連立一次方程式",
                                           &value,&evidence,&source,distribution ? &data : NULL,root,reason);
        }
    }
    free(storage);
    return status;
}

static MdStatus explain_exact_record(const RequestContext *ctx,const MdRecorded *prior,
                                     const MdJson *saved,int body,const char *capability,
                                     DecisionDetails *details,const char **reason)
{
    bool algebra=!strcmp(capability,"exact-polynomial-algebra");
    const char *name=algebra ? "厳密代数" :
                     !strcmp(capability,"exact-finite-distribution") ? "有限分布" : "連立一次方程式";
    int report_value=-1;
    int descriptor=(ctx->input_profile->surface.c70_revision >= 21) ? report_descriptor(saved,body,&report_value,math_report_name) : -1;
    if (descriptor>=0) {
        MdJson index;
        if (!verify_math_report(prior,saved,descriptor,name,&index)) return MD_ERROR;
        MdWriter w={details->quote,0,sizeof details->quote,true};
        md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"演算\":");
        md_quote_n(&w,name,strlen(name));
        md_write(&w,",\"元判断\":");
        md_quote_n(&w,prior->id,strlen(prior->id));
        int result=field(saved,report_value,"結果");
        if (result>=0) {
            md_write(&w,",\"結果\":");
            md_write_json(&w,saved,result);
        }
        md_write(&w,",\"記録参照\":");
        md_write_json(&w,saved,descriptor);
        md_write(&w,"}}");
        finish_chat_history(prior->id,&w,false,details,reason);
        if (details->quote[0]) {
            details->capability_id=capability;
            details->capability_version="1";
            *reason="CHAT_EXPLANATION_READY";
        }
        return MD_OK;
    }
    const char *origin_id=identifier_node(saved,field(saved,body,"原文参照"));
    if (!origin_id || !prior->request_wire || !prior->origin_wire) return MD_ERROR;
    MdJson original, request;
    if (!md_json_parse(&original,prior->origin_wire,strlen(prior->origin_wire)) ||
        !header(&original,"原文",origin_id,ctx->scope) ||
        !md_json_parse(&request,prior->request_wire,strlen(prior->request_wire)) ||
        !scope_matches(&request,field(&request,0,"範囲"),ctx->scope)) return MD_ERROR;
    int raw=field(&original,field(&original,0,"本体"),"原文");
    int op=field(&request,field(&request,0,"本体"),"操作"), verb=field(&request,op,"演算");
    if (!algebra && field(&request,op,"入力位置列")<0) return MD_OK;
    if (!nonempty_string(&original,raw) || !str_is(&request,verb,name)) return MD_ERROR;
    RequestContext archived=*ctx;
    archived.binary_output=NULL;
    archived.rechecking=true;
    archived.source=original.nodes[raw].text;
    archived.source_len=original.nodes[raw].text_len;
    archived.begin=0;
    archived.end=archived.source_len;
    archived.oid=origin_id;
    archived.jid=prior->id;
    if (!algebra) {
        size_t index=0;
        while (index<ctx->count && &ctx->records[index]!=prior) ++index;
        if (index==ctx->count) return MD_ERROR;
        archived.turn=index+1u;
    }
    DecisionDetails computed={0};
    MdMathResult report={0};
    const char *producer_reason=NULL;
    MdStatus status=algebra ? evaluate_algebra(&archived,&request,op,&computed,&report,&producer_reason) :
                              evaluate_specialized_analysis(&archived,&request,op,&computed,&report,&producer_reason);
    if (status!=MD_OK) return status;
    if (!report.adopted) return MD_ERROR;
    int value,proof;
    char canonical[MD_WIRE_CAP];
    if (algebra) {
        value=field(saved,body,"成果"); proof=field(saved,body,"計算根拠");
        if (!kind(saved,value,MD_JSON_OBJECT) || !kind(saved,proof,MD_JSON_OBJECT)) return MD_ERROR;
        int fields[]={value,proof};
        const char *expected[]={report.value,report.evidence};
        for (size_t i=0;i<sizeof fields/sizeof *fields;++i) {
            MdWriter check={canonical,0,sizeof canonical,true};
            md_write_json(&check,saved,fields[i]);
            if (!check.ok || strcmp(canonical,expected[i])) return MD_ERROR;
        }
    } else {
        int blocks=field(saved,body,"成果ブロック");
        if (!kind(saved,blocks,MD_JSON_ARRAY) || children(saved,blocks)!=1u) return MD_ERROR;
        int block=saved->nodes[blocks].child, contents=field(saved,block,"値");
        value=field(saved,contents,"結果"); proof=field(saved,contents,"検算");
        MdWriter check={canonical,0,sizeof canonical,true};
        md_write_json(&check,saved,block);
        if (!kind(saved,value,MD_JSON_OBJECT) || !check.ok || strcmp(canonical,computed.quote)) return MD_ERROR;
    }
    MdWriter w={details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"演算\":");
    if (algebra) md_write_json(&w,saved,field(saved,proof,"演算"));
    else md_quote_n(&w,name,strlen(name));
    md_write(&w,",\"結果\":"); md_write_json(&w,saved,value);
    md_write(&w,",\"計算根拠\":"); md_write(&w,report.evidence);
    md_write(&w,"}}");
    finish_chat_history(prior->id,&w,false,details,reason);
    if (details->quote[0]) {
        details->capability_id=algebra ? "exact-polynomial-algebra" :
                               !strcmp(name,"有限分布") ? "exact-finite-distribution" : "exact-linear-system";
        details->capability_version="1";
        *reason="CHAT_EXPLANATION_READY";
    }
    return MD_OK;
}

static bool read_artifact(const MdJson *j,int asset,MdArtifactFormat *format,void *output,size_t *size);

typedef struct {
    const MdRecorded *record;
    const char *text, *gap;
    size_t length;
    char *owned_text;
} ReviewPage;

typedef struct {
    const MdRecorded *record;
    MdJson saved;
    MdDocumentView doc;
    MdDocumentProjection projection;
    size_t page_count;
    ReviewPage pages[DOCUMENT_COLLECTION_LIMIT];
    char sha256[65];
} ReviewDocument;

enum { REVIEW_WITNESSES_PER_KIND = 16, REVIEW_QUOTED_LINE_BYTES = 2048 };

typedef struct {
    const ReviewPage *page;
    MdFieldWitness span;
} ReviewWitness;

typedef struct {
    ReviewWitness witness[2u*REVIEW_WITNESSES_PER_KIND];
    size_t matched, values, gaps, shown;
    bool conflict;
} ReviewObservation;

static bool review_artifact_label(const char *name)
{
    const char *s=strrchr(name,'.');
    if (!s || strlen(s)>5) return false;
    char suffix[6];size_t n=0;
    do {char c=*s++;suffix[n++]=(c>='A' && c<='Z') ? (char)(c-'A'+'a') : c;} while (*s);
    suffix[n]='\0';
    return !strcmp(suffix,".png") || !strcmp(suffix,".jpg") || !strcmp(suffix,".jpeg") || !strcmp(suffix,".wasm");
}

static const char *review_page_gap(const MdDocumentProjection *projection)
{
    if (projection->page_status!=MD_DOCUMENT_PAGE_READABLE)
        return md_document_page_status_name(projection->page_status);
    return projection->ocr.count ? "ocr-only" : NULL;
}

static bool review_same_original(const MdDocumentView *a,const MdDocumentView *b)
{
    return !strcmp(a->label->text,b->label->text) && ((!a->source && !b->source) ||
           (a->source && b->source && !strcmp(a->source->text,b->source->text)));
}

static bool review_group(const RequestContext *ctx,ReviewDocument *d,size_t first,size_t visible,
                         DecisionDetails *details)
{
    MdJson saved;
    size_t count=d->projection.page_count;
    d->page_count=count;
    for (size_t i=0;i<count;++i) {
        ReviewPage *page=&d->pages[i];
        page->gap="missing";
        if (first+i>=visible) continue;
        const MdRecorded *r=&ctx->records[first+i];
        if (r->kind!=MD_SAVE_EVIDENCE || !r->wire) continue;
        MdDocumentView doc;
        MdDocumentProjection p;
        if (!md_json_parse(&saved,r->wire,strlen(r->wire)) || !header(&saved,"根拠",r->id,ctx->scope))
            return false;
        if (!md_document_read(&saved,&doc) || doc.projection<0) continue;
        if (doc.external_text_bytes) continue;
        if (!md_document_projection_read(&saved,doc.projection,&p)) return false;
        if (p.page_count!=count || p.page_number!=i+1u ||
            strcmp(p.sha256,d->sha256) || !review_same_original(&doc,&d->doc)) continue;
        if (!r->active) {
            page->gap="inactive";
            continue;
        }
        page->record=r;
        page->gap=review_page_gap(&p);
        if (!i) d->record=r;
        details->relation_used[first+i]=true;
        if (page->gap) continue;
        if (r==&ctx->records[first+d->projection.page_number-1u]) {
            page->text=d->doc.text->text;
        } else {
            page->owned_text=md_copy(doc.text->text);
            if (!page->owned_text) return false;
            page->text=page->owned_text;
        }
        page->length=doc.text->text_len;
    }
    details->relation_records=ctx->records;
    details->relation_count=visible;
    return true;
}

static bool review_pdf_bundle(ReviewDocument *document)
{
    const MdRecorded *record=document->record;
    MdPdfBundle bundle;
    if (!md_pdf_bundle_read(record->binary,record->binary_size,&bundle) ||
        bundle.count!=document->projection.page_count || bundle.count>DOCUMENT_COLLECTION_LIMIT) return false;
    document->page_count=bundle.count;
    for (size_t i=0;i<bundle.count;++i) {
        MdPdfPage page;
        if (!md_pdf_bundle_page(&bundle,i,&page)) return false;
        document->pages[i]=(ReviewPage){.record=record,.text=page.text,.length=page.bytes,
                                       .gap=review_page_gap(&page.projection)};
    }
    return true;
}

/* Select an adopted judgment by result type, including leaves in a
   previously saved compound result. Only a bound ID breaks a same-turn tie. */
static MdStatus latest_adopted_result(const RequestContext *ctx,const char *reason,DecisionDetails *details,
                                     MdJson *saved,int *leaf,const MdRecorded **owner)
{
    const char *wanted=ctx->bound_document ? NULL : ctx->bound_id;
    size_t visible=chat_judgment_horizon(ctx,wanted);
    *owner=NULL;
    *leaf=-1;
    for (size_t i=visible;i>0;--i) {
        const MdRecorded *record=&ctx->records[i-1u];
        if (record->topic_break) break;
        if (i==ctx->turn || !record->active || record->cancelled || record->kind!=MD_SAVE_JUDGMENT) continue;
        const char *wire=md_record_wire(record);
        if (!wire || !md_json_parse(saved,wire,strlen(wire)) ||
            !header(saved,"判断",record->id,ctx->scope)) return MD_ERROR;
        int parts=md_judgment_parts(saved,0);
        for (int part=parts<0 ? 0 : saved->nodes[parts].child;
             part>=0;part=parts<0 ? -1 : saved->nodes[part].next) {
            int candidate=parts<0 ? 0 : field(saved,part,"判断");
            int body=field(saved,candidate,"本体");
            const char *id=identifier_node(saved,field(saved,candidate,"識別"));
            if (!id || (wanted && strcmp(wanted,id)) || !explainable_leaf(saved,candidate) ||
                !str_is(saved,field(saved,body,"理由"),reason)) continue;
            if (details->choice_count==CONTEXT_CHOICES) return MD_ERROR;
            memcpy(details->choices[details->choice_count++],id,strlen(id)+1u);
            *leaf=candidate;
        }
        if (*leaf<0) continue;
        if (details->choice_count>1) {
            details->context_ambiguous=true;
            break;
        }
        details->choice_count=0;
        use_judgment(details,details->choices[0]);
        *owner=record;
        break;
    }
    return MD_OK;
}

static MdStatus review_pair(const RequestContext *ctx,bool follow,DecisionDetails *details,
                            ReviewDocument docs[2],const char **reason)
{
    const MdRecorded *pair[2]={NULL,NULL};
    MdJson check;
    size_t visible=(ctx->input_profile->surface.c70_revision >= 55) ? visible_history(ctx,NULL) :
        (ctx->count<ctx->turn ? ctx->count : ctx->turn-1u);
    size_t n=0;
    if (follow) {
        const MdRecorded *prior;
        int leaf=0;
        if ((ctx->input_profile->surface.c70_revision >= 59)) {
            MdStatus st=latest_adopted_result(ctx,"DOCUMENT_FIELDS_COMPARED",details,&check,&leaf,&prior);
            if (st!=MD_OK) return st;
        } else {
            prior=latest_typed_result(ctx,NULL,"資料項目比較");
            if (prior) {
                const char *wire=md_record_wire(prior);
                if (!wire || !md_json_parse(&check,wire,strlen(wire))) return MD_ERROR;
                use_judgment(details,prior->id);
            }
        }
        if (!prior) {
            *reason=details->context_ambiguous ? "CONTEXT_REFERENCE_AMBIGUOUS" : "DOCUMENT_REVIEW_NO_PREVIOUS";
            return MD_OK;
        }
        if ((ctx->input_profile->surface.c70_revision >= 55)) visible=(size_t)(prior-ctx->records);
        int deps=field(&check,leaf,"依存");
        if (kind(&check,deps,MD_JSON_ARRAY)) for (int i=check.nodes[deps].child;i>=0;i=check.nodes[i].next) {
            if (!str_is(&check,field(&check,i,"役割"),"根拠")) continue;
            const char *id=identifier_node(&check,field(&check,i,"対象ID"));
            if (n==2 && (ctx->input_profile->surface.c70_revision >= 55)) break; /* The remaining dependencies are page witnesses. */
            if (n==2 || !id) return MD_ERROR;
            MdStatus st=find_document(ctx,id,&docs[n].saved,&docs[n].doc,&pair[n]);
            if (st!=MD_OK) return st;
            ++n;
        }
    } else {
        for (size_t i=visible;i>0;--i) {
            const MdRecorded *r=&ctx->records[i-1u];
            if (r->topic_break) break;
            if (!r->active || r->kind!=MD_SAVE_EVIDENCE || !r->wire) continue;
            if (!md_json_parse(&check,r->wire,strlen(r->wire)) || !header(&check,"根拠",r->id,ctx->scope)) return MD_ERROR;
            int body=field(&check,0,"本体");
            if (!str_is(&check,field(&check,body,"情報源区分"),"資料入力")) continue;
            if (n==2) { *reason="DOCUMENT_REVIEW_PAIR_AMBIGUOUS";return MD_OK; }
            pair[1u-n++]=r;
            if ((ctx->input_profile->surface.c70_revision >= 55) && r->attachment_kind!=MD_ATTACHMENT_PDF) {
                int projection=field(&check,field(&check,body,"資料"),"資料構造");
                MdDocumentProjection p;
                if (projection<0) continue;
                if (!md_document_projection_read(&check,projection,&p)) return MD_ERROR;
                /* Page numbers in a whole-file input are consecutive records. */
                if (p.page_count && p.page_number<=i) i-=p.page_number-1u;
            }
        }
    }
    if (n!=2 || !pair[0] || !pair[1] || !pair[0]->active || !pair[1]->active) {
        *reason="DOCUMENT_REVIEW_PAIR_REQUIRED";
        return MD_OK;
    }
    for (size_t i=0;i<2;++i) {
        const MdRecorded *r=pair[i];
        ReviewDocument *d=&docs[i];
        if (!md_json_parse(&d->saved,r->wire,strlen(r->wire)) || !md_document_read(&d->saved,&d->doc))
            return MD_ERROR;
        d->record=r;
        d->page_count=1u;
        ReviewPage *page=&d->pages[0];
        page->record=r;
        page->text=document_source_bytes(r,&d->doc,&page->length);
        if (!page->text) return MD_ERROR;
        if (d->doc.projection>=0) {
            if (!md_document_projection_read(&d->saved,d->doc.projection,&d->projection)) return MD_ERROR;
            memcpy(d->sha256,d->projection.sha256,65);
            if (md_document_projection_unreadable(&d->projection))
                page->gap=md_document_page_status_name(d->projection.page_status);
            if ((ctx->input_profile->surface.c70_revision >= 55) && d->projection.page_count) {
                if (r->attachment_kind==MD_ATTACHMENT_PDF) {
                    if (!review_pdf_bundle(d)) return MD_ERROR;
                } else {
                    size_t index=(size_t)(r-ctx->records)+1u;
                    if (d->projection.page_number>index ||
                        !review_group(ctx,d,index-d->projection.page_number,visible,details)) return MD_ERROR;
                }
            }
        } else if (review_artifact_label(d->doc.label->text) && md_json_parse(&check,page->text,page->length)) {
            unsigned char raw[MD_ARTIFACT_LIMIT];
            size_t bytes;
            MdArtifactFormat format;
            if (read_artifact(&check,0,&format,raw,&bytes)) {
                memcpy(d->sha256,check.nodes[field(&check,0,"SHA256")].text,65);
                page->gap="read-failed";
            }
        }
        if (!d->sha256[0] && !md_artifact_sha256(page->text,page->length,d->sha256)) return MD_ERROR;
    }
    details->document_id=docs[0].record->id;
    details->other_document=docs[1].record->id;
    details->relation_used[docs[0].record-ctx->records]=false;
    details->relation_used[docs[1].record-ctx->records]=false;
    return MD_OK;
}

static const char *review_value(const ReviewWitness *witness)
{
    return witness->page->text+witness->span.value_begin;
}

static bool review_has_value(const MdFieldWitness *span)
{
    return span->value_begin!=span->value_end;
}

static bool review_same_value(const ReviewWitness *left,const ReviewWitness *right)
{
    size_t width=left->span.value_end-left->span.value_begin;
    return width==right->span.value_end-right->span.value_begin &&
           !memcmp(review_value(left),review_value(right),width);
}

typedef struct {
    ReviewObservation *out;
    const ReviewPage *page;
    ReviewWitness first;
    size_t kept_values, kept_gaps, last_value;
} ReviewScan;

static void review_legacy_page(ReviewScan *scan,const MdDocumentFieldLabel *label)
{
    ReviewObservation *out=scan->out;
    const ReviewPage *page=scan->page;
    MdFieldObservation found;
    md_document_field(page->text,page->length,label->text,label->length,&found);
    size_t gaps_before=out->gaps;
    out->matched+=found.matched;
    for (size_t i=0;i<found.shown;++i) {
        ReviewWitness hit={page,found.witness[i]};
        bool value=review_has_value(&hit.span);
        bool differs=value && scan->first.page && !review_same_value(&scan->first,&hit);
        bool important=(!value && !gaps_before) || (differs && !out->conflict) ||
                       (value && !scan->first.page);
        if (value && !scan->first.page) scan->first=hit;
        if (!value) ++gaps_before;
        out->conflict|=differs;
        if (out->shown==MD_REVIEW_WITNESSES && !important) continue;
        size_t position=out->shown<MD_REVIEW_WITNESSES ? out->shown++ : MD_REVIEW_WITNESSES-1u;
        out->witness[position]=hit;
    }
    out->gaps+=found.gaps;
    out->conflict|=found.conflict;
}

static void review_collect_witness(void *context,const MdFieldWitness *span)
{
    ReviewScan *scan=context;
    ReviewObservation *out=scan->out;
    ReviewWitness hit={scan->page,*span};
    ++out->matched;
    if (!review_has_value(span)) {
        ++out->gaps;
        if (scan->kept_gaps==REVIEW_WITNESSES_PER_KIND) return;
        ++scan->kept_gaps;
    } else {
        ++out->values;
        bool first_conflict=scan->first.page && !out->conflict && !review_same_value(&scan->first,&hit);
        if (!scan->first.page) scan->first=hit;
        out->conflict|=first_conflict;
        if (scan->kept_values==REVIEW_WITNESSES_PER_KIND) {
            if (!first_conflict) return;
            /* Keep the first contrast, and keep the remaining evidence in order. */
            --out->shown;
            ReviewWitness *last=&out->witness[scan->last_value];
            memmove(last,last+1u,(out->shown-scan->last_value)*sizeof *last);
        } else ++scan->kept_values;
        scan->last_value=out->shown;
    }
    out->witness[out->shown++]=hit;
}

static void review_field(const ReviewDocument *doc,const MdDocumentFieldLabel *label,
                         bool expanded,ReviewObservation *out)
{
    *out=(ReviewObservation){0};
    ReviewScan scan={.out=out};
    for (size_t i=0;i<doc->page_count;++i) {
        const ReviewPage *page=&doc->pages[i];
        if (page->gap) { ++out->gaps; continue; }
        scan.page=page;
        if (expanded) {
            md_document_visit_field(page->text,page->length,label->text,label->length,
                                    review_collect_witness,&scan);
        } else review_legacy_page(&scan,label);
    }
}

static void review_witnesses(MdWriter *w,const ReviewDocument *doc,const ReviewObservation *out,bool expanded)
{
    char numbers[160];
    snprintf(numbers,sizeof numbers,"{\"該当件数\":%zu,\"未確定件数\":%zu",out->matched,out->gaps);
    md_write(w,numbers);
    if (expanded) {
        md_write(w,",\"値件数\":");write_join_size(w,out->values);
    }
    md_write(w,",\"証拠\":[");
    for (size_t i=0;i<out->shown;++i) {
        const ReviewWitness *hit=&out->witness[i];
        const MdFieldWitness *h=&hit->span;
        const ReviewPage *page=hit->page;
        bool value=review_has_value(h);
        size_t width=h->end-h->begin;
        if (i) md_write(w,",");
        snprintf(numbers,sizeof numbers,"{\"行\":%zu,\"開始\":%zu,\"終了\":%zu",h->line,h->begin,h->end);
        md_write(w,numbers);
        if (!expanded || value || width<=REVIEW_QUOTED_LINE_BYTES) {
            md_write(w,",\"本文\":");md_quote_n(w,page->text+h->begin,width);
        }
        if (value) {
            snprintf(numbers,sizeof numbers,",\"値開始\":%zu,\"値終了\":%zu,\"値\":",h->value_begin,h->value_end);
            md_write(w,numbers);md_quote_n(w,review_value(hit),h->value_end-h->value_begin);
        } else if (expanded) md_write(w,",\"状態\":\"unresolved-value\"");
        if (doc->projection.page_count) {
            md_write(w,",\"ページ\":");write_join_size(w,(size_t)(page-doc->pages)+1u);
            md_write(w,",\"資料ID\":");md_quote_n(w,page->record->id,strlen(page->record->id));
        }
        md_write(w,"}");
    }
    md_write(w,out->conflict ? "],\"競合\":true}" : "],\"競合\":false}");
}

static const char *field_comparison(const ReviewDocument *docs,const ReviewObservation *sides)
{
    for (size_t i=0;i<2;++i) {
        const ReviewObservation *side=&sides[i];
        if (side->gaps || side->conflict ||
            (docs[i].doc.projection>=0 && !docs[i].projection.page_count && !side->matched)) return "未確定";
    }
    bool left=sides[0].matched!=0, right=sides[1].matched!=0;
    if (!left || !right) return left ? "先のみ" : right ? "後のみ" : "両方記載なし";
    return review_same_value(&sides[0].witness[0],&sides[1].witness[0]) ? "一致" : "相違";
}

static bool write_short_translation(const RequestContext *ctx, const char *from, const char *to,
                                     const char *style, const char *origin, const char *source,
                                     size_t begin, size_t end, MdWriter *w)
{
    char translation[2048],positions[80];
    md_write(w,"{\"種別\":\"JSON\",\"値\":{\"翻訳元\":");md_quote_n(w,from,strlen(from));
    md_write(w,",\"翻訳先\":");md_quote_n(w,to,strlen(to));
    md_write(w,",\"文体\":");md_quote_n(w,style,strlen(style));
    md_write(w,",\"原文ID\":");md_quote_n(w,origin,strlen(origin));
    snprintf(positions,sizeof positions,",\"開始\":%zu,\"終了\":%zu,\"原文\":",begin,end);
    md_write(w,positions);md_quote_n(w,source,end-begin);md_write(w,",\"節\":");
    if(!md_spanish_translate(source,end-begin,from,to,style,(ctx->input_profile->surface.c70_revision >= 8),(ctx->input_profile->surface.c70_revision >= 9),(ctx->input_profile->surface.c70_revision >= 10),
                             translation,sizeof translation,w)) return false;
    md_write(w,",\"訳文\":");md_quote_n(w,translation,strlen(translation));md_write(w,"}}");
    return true;
}

static const MdRecorded *recent_short_translation(const RequestContext *ctx, RecentOperationMode mode, MdJson *old)
{
    for (size_t i=chat_judgment_horizon(ctx,NULL);i;--i) {
        const MdRecorded *record=&ctx->records[i-1u];
        if (record->topic_break) return NULL;
        if (record->kind==MD_SAVE_JUDGMENT && record->active && !record->cancelled) {
            const char *wire=md_record_wire(record);
            if (!wire || !md_json_parse(old,wire,strlen(wire))) return NULL;
            int body=field(old,0,"本体");
            if (str_is(old,field(old,body,"採否"),"採用") &&
                str_is(old,field(old,field(old,body,"専門能力"),"識別"),"short-notice-translation"))
                return record;
        }
        if (mode==RECENT_IMMEDIATE_TURN) return NULL;
    }
    return NULL;
}

static MdStatus evaluate_spanish(const RequestContext *ctx,const MdJson *j,int op,
                                 DecisionDetails *details,MdMathResult *result,const char **reason)
{
    int source_lang=field(j,op,"翻訳元"), dest_lang=field(j,op,"翻訳先"), reg=field(j,op,"文体");
    int selector=field(j,op,"選択"), span=field(j,op,"原文位置"), reference=field(j,op,"参照");
    if(!(ctx->input_profile->surface.c70_revision >= 7) || !(str_is(j,reg,"preserve")||str_is(j,reg,"plain")||str_is(j,reg,"polite"))) return MD_REJECTED;
    ChatSource resolved = {0};
    const char *from=NULL,*to=NULL,*source=NULL,*origin=ctx->oid;
    size_t begin=0,end=0;
    if(selector>=0){
        if(!object_size(j,op,3) || str_is(j,reg,"preserve") ||
           !(str_is(j,selector,"直前")||str_is(j,selector,"履歴"))) return MD_REJECTED;
        RecentOperationMode mode=str_is(j,selector,"履歴") ? RECENT_ADOPTED_RESULT : RECENT_IMMEDIATE_TURN;
        MdJson *old = &resolved.saved;
        const MdRecorded *record=(ctx->input_profile->surface.c70_revision >= 10) ? recent_short_translation(ctx,mode,old) :
                                               recent_operation(ctx,"短文多言語訳",mode);
        const char *wire=record?md_record_wire(record):NULL;
        if(!record || !wire) {*reason="TRANSLATION_PRIOR_REQUIRED";return MD_OK;}
        if(!(ctx->input_profile->surface.c70_revision >= 10)&&!md_json_parse(old,wire,strlen(wire))) return MD_ERROR;
        int body=field(old,0,"本体"), blocks=field(old,body,"成果ブロック");
        if(!str_is(old,field(old,body,"採否"),"採用") ||
           !str_is(old,field(old,field(old,body,"専門能力"),"識別"),"short-notice-translation") ||
           !kind(old,blocks,MD_JSON_ARRAY) || children(old,blocks)!=1) {
            *reason="TRANSLATION_PRIOR_REQUIRED";return MD_OK;
        }
        int value=field(old,old->nodes[blocks].child,"値");
        int f=field(old,value,"翻訳元"),t=field(old,value,"翻訳先"),o=field(old,value,"原文ID"),s=field(old,value,"原文");
        if(!nonempty_string(old,f)||!nonempty_string(old,t)||!nonempty_string(old,o)||!nonempty_string(old,s)||
           !nonnegative_index(old,field(old,value,"開始"),MD_WIRE_CAP,&begin)||
           !nonnegative_index(old,field(old,value,"終了"),MD_WIRE_CAP,&end)||end<begin||
           end-begin!=old->nodes[s].text_len)return MD_ERROR;
        from=old->nodes[f].text;to=old->nodes[t].text;source=old->nodes[s].text;origin=old->nodes[o].text;
        use_judgment(details,record->id);
    }else{
        if(!object_size(j,op,5)||!nonempty_string(j,source_lang)||!nonempty_string(j,dest_lang)) return MD_REJECTED;
        from=j->nodes[source_lang].text;to=j->nodes[dest_lang].text;
        if(reference>=0){
            if(!(ctx->input_profile->surface.c70_revision >= 10)||span>=0||!str_is(j,field(j,reference,"種別"),"資料")||
               !nonempty_string(j,field(j,reference,"識別"))) return MD_REJECTED;
            MdStatus selected=chat_source(ctx,j,reference,&resolved,details,reason);
            if(selected!=MD_OK||!resolved.text) return selected;
            begin=resolved.begin;end=resolved.end;origin=resolved.id;source=resolved.text+begin;
        }else{
            if(!object_size(j,span,2)||!nonnegative_index(j,field(j,span,"開始"),ctx->source_len,&begin)||
               !nonnegative_index(j,field(j,span,"終了"),ctx->source_len,&end)||begin>=end||begin<ctx->begin||end>ctx->end)
                return MD_REJECTED;
            source=ctx->source+begin;
        }
    }
    if((!(ctx->input_profile->surface.c70_revision >= 10)&&strcmp(from,"es")&&strcmp(to,"es"))||!strcmp(from,to)||
       (strcmp(from,"es")&&strcmp(from,"ja")&&strcmp(from,"en"))||
       (strcmp(to,"es")&&strcmp(to,"ja")&&strcmp(to,"en"))||!md_utf8_valid(source,end-begin))return MD_REJECTED;
    MdWriter w={details->quote,0,sizeof details->quote,true};
    if(!write_short_translation(ctx,from,to,j->nodes[reg].text,origin,source,begin,end,&w)){
        details->quote[0]='\0';*reason="TRANSLATION_UNRESOLVED";return MD_OK;
    }
    return complete_specialized_block(ctx,details,result,&w,reason,"SHORT_NOTICE_TRANSLATED");
}

static void write_review_documents(MdWriter *w,const ReviewDocument docs[2],bool include_gaps)
{
    md_write(w,"\"資料\":[");
    for (size_t i=0;i<2;++i) {
        if (i) md_write(w,",");
        md_write(w,"{\"資料ID\":");md_quote_n(w,docs[i].record->id,strlen(docs[i].record->id));
        md_write(w,",\"名称\":");md_quote_n(w,docs[i].doc.label->text,docs[i].doc.label->text_len);
        md_write(w,",\"SHA256\":");md_quote_n(w,docs[i].sha256,64);
        if (md_document_projection_unreadable(&docs[i].projection)) {
            const char *state=docs[i].pages[0].gap;
            md_write(w,",\"資料状態\":");md_quote_n(w,state,strlen(state));
        } else if (docs[i].projection.page_count) {
            md_write(w,",\"ページ数\":");write_join_size(w,docs[i].page_count);
            bool gaps=false;
            for (size_t k=0;include_gaps && k<docs[i].page_count;++k) {
                const char *gap=docs[i].pages[k].gap;
                if (!gap) continue;
                md_write(w,gaps ? "," : ",\"未確認ページ\":[");
                gaps=true;
                md_write(w,"{\"ページ\":");write_join_size(w,k+1u);
                md_write(w,",\"状態\":");md_quote_n(w,gap,strlen(gap));md_write(w,"}");
            }
            if (gaps) md_write(w,"]");
        } else if (docs[i].projection.page_number) {
            char page[36];snprintf(page,sizeof page,",\"ページ\":%zu",docs[i].projection.page_number);md_write(w,page);
        }
        md_write(w,"}");
    }
    md_write(w,"]");
}

typedef struct {
    MdDocumentFieldLabel label;
    ReviewObservation sides[2];
} ReviewField;

static void write_review_value(MdWriter *w,const ReviewDocument docs[2],const ReviewField *fields,size_t count,
                               bool expanded)
{
    md_write(w,"{");
    write_review_documents(w,docs,true);
    md_write(w,",\"項目\":[");
    for (size_t i=0;i<count;++i) {
        const ReviewField *field=&fields[i];
        const char *state=field_comparison(docs,field->sides);
        if (i) md_write(w,",");
        md_write(w,"{\"項目名\":");md_quote_n(w,field->label.text,field->label.length);
        md_write(w,",\"比較\":");md_quote_n(w,state,strlen(state));
        md_write(w,",\"各資料\":[");
        for (size_t k=0;k<2;++k) {
            if (k) md_write(w,",");
            review_witnesses(w,&docs[k],&field->sides[k],expanded);
        }
        md_write(w,"]}");
    }
    md_write(w,"]}");
}

static MdStatus complete_field_review(const RequestContext *ctx,DecisionDetails *details,
                                      MdMathResult *result,const ReviewDocument docs[2],
                                      const ReviewField *fields,size_t count,const char **reason)
{
    size_t dependency_bytes=0, dependency_nodes=0;
    for (size_t i=0;i<details->relation_count;++i) {
        if (!details->relation_used[i]) continue;
        dependency_bytes+=sizeof(",{\"役割\":\"根拠\",\"対象ID\":\"\"}")-1u+
                          strlen(details->relation_records[i].id);
        dependency_nodes+=3u;
    }
    MdWriter inline_result={details->quote,0,sizeof details->quote,true};
    md_write(&inline_result,"{\"種別\":\"JSON\",\"値\":");
    bool compound_report=(ctx->input_profile->surface.c70_revision >= 59) && ctx->parts;
    write_review_value(&inline_result,docs,fields,count,(ctx->input_profile->surface.c70_revision >= 57) && (!ctx->parts || compound_report));
    md_write(&inline_result,"}");
    if (inline_result.ok && (dependency_nodes || compound_report)) {
        size_t room=compound_report ? (MD_WIRE_CAP-1800u)/MD_COMPOUND_LIMIT : MD_WIRE_CAP-1800u;
        size_t nodes=compound_report ? (MD_JSON_NODES-70u)/MD_COMPOUND_LIMIT : MD_JSON_NODES-70u;
        MdJson check;
        inline_result.ok=inline_result.len+dependency_bytes<=room &&
            md_json_parse(&check,details->quote,inline_result.len) &&
            check.count+dependency_nodes<=nodes;
    }
    MdStatus st=complete_specialized_block(ctx,details,result,&inline_result,reason,"DOCUMENT_FIELDS_COMPARED");
    if (st!=MD_OK || result->adopted || !(ctx->input_profile->surface.c70_revision >= 54) || (ctx->parts && !compound_report)) return st;

    /* At most 16 fields and two sources, with 32 retained positions per field
       and source. A quoted line is at most 2,048 bytes and its value 128
       Unicode characters. Grow on demand to fit escaping and metadata. */
    size_t limit=(ctx->input_profile->surface.c70_revision >= 57) ? MD_STRUCTURED_REPORT_LIMIT : MD_BINARY_OUTPUT_LIMIT;
    size_t capacity=(ctx->input_profile->surface.c70_revision >= 57) ? MD_WIRE_CAP*2u : limit;
    char *payload=NULL;
    MdWriter report;
    for (;;) {
        char *grown=realloc(payload,capacity+1u);
        if (!grown) { free(payload);return MD_ERROR; }
        payload=grown;
        report=(MdWriter){payload,0,capacity+1u,true};
        write_document_report_head(&report,ctx);
        write_review_value(&report,docs,fields,count,(ctx->input_profile->surface.c70_revision >= 57));
        md_write(&report,"}\n");
        if (report.ok || capacity==limit) break;
        capacity=capacity>limit/2u ? limit : capacity*2u;
    }
    if (!report.ok || !matches_binary_result(ctx,payload,report.len)) {
        free(payload);
        return MD_OK;
    }
    MdWriter summary={details->quote,0,sizeof details->quote,true};
    md_write(&summary,"{\"種別\":\"JSON\",\"値\":{");
    write_review_documents(&summary,docs,false);
    md_write(&summary,",\"項目件数\":");write_join_size(&summary,count);
    if (!record_output_descriptor(&summary,MD_DOCUMENT_FIELD_REPORT,payload,report.len)) summary.ok=false;
    md_write(&summary,"}}");
    st=complete_specialized_block(ctx,details,result,&summary,reason,"DOCUMENT_FIELDS_COMPARED");
    if (st==MD_OK && result->adopted && ctx->binary_output && !ctx->rechecking)
        *ctx->binary_output=(MdBinaryOutput){payload,report.len};
    else free(payload);
    return st;
}

static MdStatus evaluate_field_review(const RequestContext *ctx,const MdJson *j,int op,
                                      DecisionDetails *details,MdMathResult *result,const char **reason)
{
    MdChatSpan spans[MD_REVIEW_FIELDS];
    MdDocumentFieldLabel labels[MD_DISCOVERED_FIELDS];
    size_t count=0;
    int selector=field(j,op,"選択"), positions=field(j,op,"入力位置列");
    bool follow=str_is(j,selector,"前回比較");
    bool discover=(ctx->input_profile->surface.c70_revision >= 54) && kind(j,positions,MD_JSON_ARRAY) && j->nodes[positions].child<0;
    if (!(ctx->input_profile->surface.c70_revision >= 6) || !object_size(j,op,3) || (!follow && !str_is(j,selector,"添付資料")) ||
        (!discover && !input_spans(ctx,j,op,spans,MD_REVIEW_FIELDS,&count))) return MD_REJECTED;
    for (size_t i=0;i<count;++i) {
        if (spans[i].begin==spans[i].end) return MD_REJECTED;
        labels[i]=(MdDocumentFieldLabel){ctx->source+spans[i].begin,spans[i].end-spans[i].begin};
    }
    ReviewDocument *docs=calloc(2,sizeof *docs);
    if (!docs) return MD_ERROR;
    ReviewField *fields=NULL;
    MdStatus st=review_pair(ctx,follow,details,docs,reason);
    if (st!=MD_OK || !docs[1].record) goto done;
    if (md_document_projection_unreadable(&docs[0].projection) &&
        md_document_projection_unreadable(&docs[1].projection)) {
        *reason="DOCUMENT_REVIEW_SOURCES_UNREADABLE";
        goto done;
    }
    if (discover) {
        for (size_t i=0;i<2;++i) {
            for (size_t k=0;k<docs[i].page_count;++k) {
                const ReviewPage *page=&docs[i].pages[k];
                if (!page->gap && !md_document_discover_fields(page->text,page->length,labels,&count)) {
                    *reason="DOCUMENT_REVIEW_FIELD_LIMIT";
                    goto done;
                }
            }
        }
        if (!count) {
            *reason="DOCUMENT_REVIEW_FIELDS_REQUIRED";
            goto done;
        }
    }
    fields=calloc(count,sizeof *fields);
    if (!fields) { st=MD_ERROR;goto done; }
    for (size_t i=0;i<count;++i) {
        fields[i].label=labels[i];
        for (size_t k=0;k<2;++k)
            review_field(&docs[k],&labels[i],(ctx->input_profile->surface.c70_revision >= 57) && (!ctx->parts || (ctx->input_profile->surface.c70_revision >= 59)),&fields[i].sides[k]);
    }
    st=complete_field_review(ctx,details,result,docs,fields,count,reason);
done:
    free(fields);
    for (size_t i=0;i<2;++i)
        for (size_t k=0;k<docs[i].page_count;++k) free(docs[i].pages[k].owned_text);
    free(docs);
    return st;
}

typedef struct {
    char digest[65];
    size_t shown;
} DocumentSearchOriginal;

typedef struct { size_t matched, shown, documents, unreadable; } DocumentSearchCounts;

static size_t *search_page_allowance(DocumentSearchOriginal *originals,size_t *count,
                                     const MdDocumentView *view,const char *digest)
{
    char key[2u*(MD_DOCUMENT_LABEL_LIMIT+MD_DOCUMENT_SOURCE_LIMIT)+96u],hash[65];
    MdWriter w={key,0,sizeof key,true};
    md_quote_n(&w,view->label->text,view->label->text_len);
    if (view->source) md_quote_n(&w,view->source->text,view->source->text_len);
    md_write(&w,digest);
    if (!w.ok || !md_artifact_sha256(key,w.len,hash)) return NULL;
    for (size_t i=0;i<*count;++i)
        if (!strcmp(originals[i].digest,hash)) return &originals[i].shown;
    if (*count==DOCUMENT_COLLECTION_LIMIT) return NULL;
    DocumentSearchOriginal *item=&originals[(*count)++];
    memcpy(item->digest,hash,sizeof item->digest);
    item->shown=0;
    return &item->shown;
}

static void write_line_search_document(MdWriter *w,const ChatSource *source,const char *label,
                                       const char *digest,bool readable,const MdDocumentLineSearch *found,
                                       const MdDocumentProjection *projection)
{
    md_write(w,"{\"資料\":");
    write_named_origin(w,source,readable ? source->begin : 0u,readable ? source->end : 0u,digest,label,projection);
    md_write(w,",\"一致行数\":"); write_join_size(w,found->matched);
    md_write(w,",\"表示行数\":"); write_join_size(w,found->shown);
    md_write(w,",\"長すぎる行数\":"); write_join_size(w,found->overlong);
    md_write(w,readable ? ",\"確認状態\":\"確認済\"}\n" : ",\"確認状態\":\"読み取り不能\"}\n");
    for (size_t i=0;i<found->shown;++i) {
        const MdDocumentLine *line=&found->lines[i];
        md_write(w,"{\"資料ID\":"); md_quote_n(w,source->id,strlen(source->id));
        md_write(w,",\"行\":"); write_join_size(w,line->number);
        write_language_span(w,"原文位置",(MdChatSpan){line->span.begin,line->span.end});
        md_write(w,",\"本文\":");
        md_quote_n(w,source->text+line->span.begin,line->span.end-line->span.begin);
        md_write(w,"}\n");
    }
}

static bool write_line_search_page(MdWriter *report,ChatSource *source,const MdRecorded *record,
                                  const MdDocumentView *view,const MdPdfPage *page,
                                  DocumentSearchOriginal *originals,size_t *original_count,
                                  const char *term,size_t length,DocumentSearchCounts *totals)
{
    MdDocumentProjection parsed;
    const MdDocumentProjection *projection=page ? &page->projection : NULL;
    if (!projection && view->label && view->projection>=0) {
        if (!md_document_projection_read(&source->saved,view->projection,&parsed)) return false;
        projection=&parsed;
    }
    if (page) {
        source->text=page->text;
        source->length=source->end=page->bytes;
        source->begin=0;
    }
    const char *label=view->label ? view->label->text : source->id;
    bool binary=record && md_attachment_binary_only(record->attachment_kind);
    bool readable=source->length && !binary && (projection || !view->label || !review_artifact_label(label));
    size_t own_shown=0, *shown=&own_shown;
    const char *digest=NULL;
    if (projection) {
        if (md_document_projection_unreadable(projection)) digest=projection->sha256;
        if (projection->page_number) {
            shown=search_page_allowance(originals,original_count,view,projection->sha256);
            if (!shown) return false;
        }
    }
    char retained_digest[65];
    if (!digest) {
        const void *content=binary ? record->binary : source->text;
        size_t bytes=binary ? record->binary_size : source->length;
        if (!md_artifact_sha256(content,bytes,retained_digest)) return false;
        digest=retained_digest;
    }
    MdDocumentLineSearch found={0};
    if (readable) {
        found=md_document_find_lines(source->text,(MdJsonSpan){source->begin,source->end},
                                     term,length,MD_DOCUMENT_SEARCH_LINES-*shown);
        *shown+=found.shown;
    } else ++totals->unreadable;
    ++totals->documents;
    totals->matched+=found.matched;
    totals->shown+=found.shown;
    write_line_search_document(report,source,label,digest,readable,&found,page ? projection : NULL);
    return true;
}

static bool write_line_search_sources(const RequestContext *ctx,MdWriter *report,ChatSource *source,
                                      const MdRecorded *const *records,size_t count,
                                      const char *term,size_t length,DocumentSearchCounts *totals)
{
    DocumentSearchOriginal originals[DOCUMENT_COLLECTION_LIMIT];
    size_t original_count=0;
    for (size_t i=0;i<count && report->ok;++i) {
        const MdRecorded *record=records ? records[count-i-1u] :
            (source->literal || source->derived ? NULL : record_by_id(ctx->records,ctx->count,source->id));
        if (records && !read_attached_source(ctx,record,source)) return false;
        MdDocumentView view={0};
        if (!source->literal && !source->derived && !md_document_read(&source->saved,&view)) return false;
        if (record && record->attachment_kind==MD_ATTACHMENT_PDF) {
            MdPdfBundle bundle;
            if (!md_pdf_bundle_read(record->binary,record->binary_size,&bundle)) return false;
            for (size_t k=0;k<bundle.count && report->ok;++k) {
                MdPdfPage page;
                if (!md_pdf_bundle_page(&bundle,k,&page) ||
                    !write_line_search_page(report,source,record,&view,&page,originals,&original_count,
                                           term,length,totals)) return false;
            }
        } else if (!write_line_search_page(report,source,record,&view,NULL,originals,&original_count,
                                           term,length,totals)) {
            return false;
        }
    }
    return true;
}

static MdStatus document_line_search(const RequestContext *ctx,ChatSource *source,
                                    const MdRecorded *const *records,size_t count,
                                    const char *term,size_t length,DecisionDetails *details,
                                    MdMathResult *result,const char **reason)
{
    char *payload=malloc(MD_BINARY_OUTPUT_LIMIT+1u);
    if (!payload) return MD_ERROR;
    MdWriter report={payload,0,MD_BINARY_OUTPUT_LIMIT+1u,true};
    DocumentSearchCounts totals={0};
    if (!write_line_search_sources(ctx,&report,source,records,count,term,length,&totals)) {
        free(payload);
        return MD_ERROR;
    }
    char header[MD_WIRE_CAP];
    MdWriter prefix={header,0,sizeof header,true};
    write_document_report_head(&prefix,ctx);
    size_t summary=prefix.len;
    md_write(&prefix,"{\"検索単位\":\"行\",\"検索語\":"); md_quote_n(&prefix,term,length);
    md_write(&prefix,",\"一致行数\":"); write_join_size(&prefix,totals.matched);
    md_write(&prefix,",\"表示行数\":"); write_join_size(&prefix,totals.shown);
    md_write(&prefix,",\"資料件数\":"); write_join_size(&prefix,totals.documents);
    md_write(&prefix,",\"確認済資料数\":"); write_join_size(&prefix,totals.documents-totals.unreadable);
    md_write(&prefix,",\"確認不能数\":"); write_join_size(&prefix,totals.unreadable);
    size_t summary_end=prefix.len;
    md_write(&prefix,"}}\n");
    if (!prefix.ok || !report.ok || prefix.len>MD_BINARY_OUTPUT_LIMIT-report.len) {
        free(payload);
        *reason="SPECIALIZED_RESOURCE_LIMIT";
        return MD_OK;
    }
    memmove(payload+prefix.len,payload,report.len);
    memcpy(payload,header,prefix.len);
    report.len+=prefix.len;
    if (!matches_binary_result(ctx,payload,report.len)) {
        free(payload);
        *reason="DOCUMENT_SEARCH_SOURCE_CHANGED";
        return MD_OK;
    }
    MdWriter compact={details->quote,0,sizeof details->quote,true};
    md_write(&compact,"{\"種別\":\"JSON\",\"値\":");
    write_json_slice(&compact,header+summary,summary_end-summary);
    if (!record_binary_output(&compact,md_document_search_report_name,payload,report.len,NULL))
        compact.ok=false;
    md_write(&compact,"}}");
    MdStatus status=complete_specialized_block(ctx,details,result,&compact,reason,"DOCUMENT_LINE_SEARCHED");
    if (status==MD_OK && result->adopted) {
        if (records) for (size_t i=0;i<count;++i) details->source_ids[i]=records[count-i-1u]->id;
        if (ctx->binary_output && !ctx->rechecking) {
            *ctx->binary_output=(MdBinaryOutput){payload,report.len};
            return MD_OK;
        }
    }
    free(payload);
    return status;
}

static const char speech_output_name[]="answer.wav";

static bool speechable_answer(const MdJson *j,int body)
{
    if (str_is(j,field(j,body,"理由"),"SPEECH_OUTPUT_READY")) return false;
    return str_is(j,field(j,body,"状態"),"応答") ||
           (str_is(j,field(j,body,"状態"),"回答確定") &&
            str_is(j,field(j,body,"採否"),"採用"));
}

static const char *speech_source(const RequestContext *ctx,const char *wanted,
                                 size_t *turn,char id[MD_ID_LIMIT+1])
{
    size_t visible=ctx->count<ctx->turn ? ctx->count : ctx->turn-1u;
    MdJson response;
    for (size_t i=visible;i>ctx->speech_port->inherited_turns;--i) {
        const MdRecorded *r=&ctx->records[i-1u];
        if (!wanted && r->topic_break) break;
        if (!md_make_id(id,"judgment",i)) return NULL;
        if (wanted && strcmp(wanted,id)) continue;
        const char *wire=NULL;
        if (!r->cancelled && !r->replacement_turn) {
            if (r->active && r->kind==MD_SAVE_JUDGMENT) wire=md_record_wire(r);
            else if (!r->effective_wire) wire=r->presented_wire;
        }
        if (wire && md_json_parse(&response,wire,strlen(wire)) &&
            speechable_answer(&response,field(&response,0,"本体"))) {
            *turn=i;
            return wire;
        }
        if (wanted) break;
    }
    return NULL;
}

static MdStatus evaluate_speech(const RequestContext *ctx,const MdJson *j,int op,
                                DecisionDetails *details,MdMathResult *result,const char **reason)
{
    int target=field(j,op,"参照"), id=field(j,target,"識別"), save=field(j,op,"保存");
    if (!(ctx->input_profile->surface.c70_revision >= 47) || !object_size(j,op,save<0 ? 2u : 3u) ||
        (save>=0 && !kind(j,save,MD_JSON_TRUE)) || !object_size(j,target,id<0 ? 1u : 2u) ||
        !str_is(j,field(j,target,"種別"),"判断") || (id>=0 && !identifier_node(j,id)))
        return MD_REJECTED;
    if (ctx->rechecking) { *reason="SPEECH_SOURCE_CHANGED"; return MD_OK; }
    if (!ctx->speech_port || !ctx->binary_output || ctx->parts) {
        *reason="SPEECH_OUTPUT_UNAVAILABLE";
        return MD_OK;
    }
    size_t turn;
    const char *wanted=id<0 ? NULL : j->nodes[id].text;
    const char *source=speech_source(ctx,wanted,&turn,details->speech_source);
    if (!source) {
        if (wanted) (void)preserve_chat_dependency(ctx,wanted,details);
        *reason="SPEECH_SOURCE_UNAVAILABLE";
        return MD_OK;
    }
    use_judgment(details,details->speech_source);
    MdSpeechResult audio={0};
    MdSpeechStatus ready=ctx->speech_port->render(ctx->speech_port->context,turn,source,&audio);
    if (ready!=MD_SPEECH_READY) {
        free(audio.wave);
        if (ready==MD_SPEECH_ERROR) return MD_ERROR;
        *reason=ready==MD_SPEECH_LIMIT ? "SPEECH_OUTPUT_LIMIT" :
                ready==MD_SPEECH_CHANGED ? "SPEECH_SOURCE_CHANGED" : "SPEECH_OUTPUT_UNAVAILABLE";
        return MD_OK;
    }
    size_t frames;
    if (!md_artifact_wav_frames(audio.wave,audio.size,&frames) ||
        !md_document_text_valid(audio.voice,strlen(audio.voice),false)) {
        free(audio.wave);
        return MD_ERROR;
    }
    MdWriter w={details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"元判断\":");
    md_quote_n(&w,details->speech_source,strlen(details->speech_source));
    md_write(&w,",\"本文SHA256\":"); md_quote_n(&w,audio.text_sha256,64u);
    md_write(&w,audio.english ? ",\"言語\":\"en\"" : ",\"言語\":\"ja\"");
    md_write(&w,",\"音声器\":\"windows-sapi.v1\",\"声\":");
    md_quote_n(&w,audio.voice,strlen(audio.voice));
    md_write(&w,",\"サンプルレート\":48000,\"フレーム数\":"); write_join_size(&w,frames);
    md_write(&w,save<0 ? ",\"保存状態\":\"要求なし\"" :
             ctx->effect_access ? ",\"保存状態\":\"送出予定\"" : ",\"保存状態\":\"許可なし\"");
    if (!record_output_descriptor(&w,speech_output_name,audio.wave,audio.size)) w.ok=false;
    md_write(&w,"}}");
    MdStatus status=complete_specialized_block(ctx,details,result,&w,reason,"SPEECH_OUTPUT_READY");
    if (status==MD_OK && result->adopted && !ctx->binary_output->data)
        *ctx->binary_output=(MdBinaryOutput){audio.wave,audio.size};
    else free(audio.wave);
    return status;
}

static MdStatus evaluate_document_search(const RequestContext *ctx, const MdJson *j, int op,
                                         DecisionDetails *details, MdMathResult *result,
                                         const char **reason)
{
    MdChatSpan inputs[2];
    size_t fields, matches = 0, displayed = 0;
    int ref = field(j,op,"参照");
    int group=field(j,op,"計算種別");
    bool collection=group>=0;
    if (!(ctx->input_profile->surface.c70_revision >= 3) || !object_size(j,op,collection ? 4u : 3u) || !kind(j,ref,MD_JSON_OBJECT) ||
        !specialized_inputs(ctx,j,op,inputs,&fields) || fields != 1u ||
        inputs[0].begin == inputs[0].end) return MD_REJECTED;
    if (collection && (!(ctx->input_profile->surface.c70_revision >= 9) || !str_is(j,group,"添付集合") || !object_size(j,ref,1) ||
                       !str_is(j,field(j,ref,"種別"),"資料"))) return MD_REJECTED;
    size_t length = inputs[0].end-inputs[0].begin;
    const char *needle = ctx->source+inputs[0].begin;
    ChatSource source = {0};
    const MdRecorded *records[DOCUMENT_COLLECTION_LIMIT];
    size_t count=1;
    MdStatus status = collection ? attached_records(ctx,false,records,&count,reason) :
        chat_source(ctx,j,ref,&source,details,reason);
    if (status!=MD_OK || !count || (!collection && !source.text)) return status;
    if ((ctx->input_profile->surface.c70_revision >= 46))
        return document_line_search(ctx,&source,collection ? records : NULL,count,needle,length,
                                    details,result,reason);
    if (!collection && !source.length) { *reason="DOCUMENT_NO_READABLE_TEXT"; return MD_OK; }
    size_t dependency_bytes=0;
    if (collection) for (size_t i=0;i<count;++i) dependency_bytes+=strlen(records[i]->id)+45u;
    MdWriter w = {details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"検索語\":");
    md_quote_n(&w,needle,length);
    md_write(&w,",\"一致\":[");
    size_t result_nodes=12u,unreadable=0;
    for (size_t i=0;i<count;++i) {
        if (collection && !read_attached_source(ctx,records[count-i-1u],&source)) return MD_ERROR;
        if (!source.length) { ++unreadable; continue; }
        for (size_t pos=source.begin;pos<=source.end && length<=source.end-pos;++pos) {
            if (memcmp(source.text+pos,needle,length)) continue;
            ++matches;
            if (displayed==8u) continue;
            if (collection) {
                char evidence[MD_WIRE_CAP];
                MdWriter entry={evidence,0,sizeof evidence,true};
                write_specialized_origin(&entry,&source,pos,pos+length);
                MdJson parsed;
                if (!entry.ok || !md_json_parse(&parsed,evidence,entry.len)) continue;
                if (w.len+entry.len+128u+dependency_bytes>MD_WIRE_CAP-1800u ||
                    result_nodes+parsed.count+count*3u>MD_JSON_NODES-70u) continue;
                result_nodes+=parsed.count;
                if (displayed++) md_write(&w,",");
                md_write(&w,evidence);
            } else {
                if (displayed++) md_write(&w,",");
                write_specialized_origin(&w,&source,pos,pos+length);
            }
        }
    }
    if (collection && matches && !displayed) {
        details->quote[0]='\0';
        *reason="SPECIALIZED_RESOURCE_LIMIT";
        return MD_OK;
    }
    char tally[224];
    int n = collection ? snprintf(tally,sizeof tally,"],\"一致件数\":%zu,\"表示件数\":%zu,\"資料件数\":%zu,\"文字を確認できなかった頁数\":%zu}}",
                                   matches,displayed,count,unreadable) :
        snprintf(tally,sizeof tally,"],\"一致件数\":%zu,\"表示件数\":%zu}}",matches,displayed);
    if (n <= 0 || (size_t)n >= sizeof tally) return MD_ERROR;
    md_write(&w,tally);
    status=complete_specialized_block(ctx,details,result,&w,reason,"DOCUMENT_SEARCHED");
    if (status==MD_OK && result->adopted && collection)
        for (size_t i=0;i<count;++i) details->source_ids[i]=records[count-i-1u]->id;
    return status;
}

static unsigned guidance_year(const char *text,size_t bytes)
{
    static const char *const prefixes[]={"full year of ","fiscal year of ","full year ","fiscal year ","fy",""};
    if (bytes==4u+strlen("年度") && !memcmp(text+4,"年度",strlen("年度"))) bytes=4u;
    for (size_t i=0;i<sizeof prefixes/sizeof *prefixes;++i) {
        size_t n=strlen(prefixes[i]);
        if (bytes!=n+4u) continue;
        bool match=true;
        for (size_t k=0;k<n;++k) {
            char ch=text[k];
            if (ch>='A' && ch<='Z') ch=(char)(ch+'a'-'A');
            if (ch!=prefixes[i][k]) {match=false;break;}
        }
        if (!match) continue;
        unsigned year=0;
        for (size_t k=n;k<bytes;++k) {
            if (text[k]<'0' || text[k]>'9') return 0;
            year=year*10u+(unsigned)(text[k]-'0');
        }
        return year>=1000u ? year : 0;
    }
    return 0;
}

typedef struct {
    const MdRecorded *record;
    MdDocumentRange range;
    char values[2][128];
    bool percent;
} GuidanceObservation;

static bool guidance_amount(const ChatSource *source,MdJsonSpan span,unsigned scale,
                            char output[128])
{
    if (span.begin>=span.end || span.end>source->length || span.end-span.begin>120u || scale>9u)
        return false;
    int n=snprintf(output,128,"%.*se%u",(int)(span.end-span.begin),source->text+span.begin,scale);
    return n>0 && n<128;
}

static bool same_guidance(const GuidanceObservation *a,const GuidanceObservation *b,bool *matches)
{
    *matches=false;
    for (size_t i=0;i<2u;++i) {
        char x[1536],y[1536];
        if (!md_math_canonicalize_text(a->values[i],strlen(a->values[i]),x,sizeof x) ||
            !md_math_canonicalize_text(b->values[i],strlen(b->values[i]),y,sizeof y)) return false;
        if (strcmp(x,y)) return true;
    }
    *matches=true;
    return true;
}

static void write_guidance_origin(MdWriter *w,const ChatSource *source,const MdDocumentRange *range)
{
    char date[12];
    int digits=snprintf(date,sizeof date,"%u",range->issue_date);
    if (digits<=0 || (size_t)digits>=sizeof date) {w->ok=false;return;}
    md_write(w,"{\"原文\":");
    write_specialized_origin(w,source,range->statement.begin,range->statement.end);
    md_write(w,",\"発表日\":");
    md_write(w,date);
    write_language_span(w,"主体位置",(MdChatSpan){range->issuer.begin,range->issuer.end});
    write_language_span(w,"指標位置",(MdChatSpan){range->metric.begin,range->metric.end});
    write_language_span(w,"期間位置",(MdChatSpan){range->period.begin,range->period.end});
    write_language_span(w,"発表日位置",(MdChatSpan){range->issued.begin,range->issued.end});
    write_language_span(w,"下限位置",(MdChatSpan){range->low.begin,range->low.end});
    write_language_span(w,"上限位置",(MdChatSpan){range->high.begin,range->high.end});
    write_language_span(w,"単位位置",(MdChatSpan){range->unit.begin,range->unit.end});
    md_write(w,"}");
}

static MdStatus evaluate_guidance(const RequestContext *ctx,const MdJson *j,int op,
                                  DecisionDetails *details,MdMathResult *result,const char **reason)
{
    MdChatSpan fields[3];
    size_t size;
    int ref=field(j,op,"参照"), mode=field(j,op,"計算種別");
    bool whole=str_is(j,mode,"整数百分率");
    if (!(ctx->input_profile->surface.c70_revision >= 10) || !object_size(j,op,4u) ||
        !object_size(j,ref,1u) || !str_is(j,field(j,ref,"種別"),"資料") ||
        (!whole && !str_is(j,mode,"厳密百分率")) ||
        !input_spans(ctx,j,op,fields,3u,&size) || size!=3u) return MD_REJECTED;
    size_t issuer_bytes=fields[0].end-fields[0].begin, metric_bytes=fields[1].end-fields[1].begin;
    if (!issuer_bytes || !metric_bytes) return MD_REJECTED;
    unsigned year=guidance_year(ctx->source+fields[2].begin,fields[2].end-fields[2].begin);
    if (!year) {*reason="DOCUMENT_RANGE_PERIOD_UNRESOLVED";return MD_OK;}
    const MdRecorded *records[DOCUMENT_COLLECTION_LIMIT];
    GuidanceObservation observed[DOCUMENT_COLLECTION_LIMIT];
    size_t count,used=0,first=0,last=0;
    MdStatus status=attached_records(ctx,false,records,&count,reason);
    if (status!=MD_OK || !count) return status;
    ChatSource source={0},reference={0};
    for (size_t i=0;i<count;++i) {
        const MdRecorded *record=records[count-i-1u];
        if (!read_attached_source(ctx,record,&source)) return MD_ERROR;
        MdDocumentRange range;
        MdDocumentRangeStatus match=md_document_range(source.text,source.length,
                ctx->source+fields[0].begin,issuer_bytes,ctx->source+fields[1].begin,metric_bytes,year,&range);
        if (match==MD_DOCUMENT_RANGE_ABSENT) continue;
        if (match!=MD_DOCUMENT_RANGE_FOUND) {*reason="DOCUMENT_RANGE_UNCERTAIN";return MD_OK;}
        GuidanceObservation *entry=&observed[used];
        entry->record=record;
        entry->range=range;
        entry->percent=range.unit.end==range.unit.begin+1u && range.unit.end<=source.length &&
                       source.text[range.unit.begin]=='%';
        int order;
        if (!guidance_amount(&source,range.low,range.scale,entry->values[0]) ||
            !guidance_amount(&source,range.high,range.scale,entry->values[1]) ||
            !md_math_compare_literals(entry->values[0],strlen(entry->values[0]),
                                      entry->values[1],strlen(entry->values[1]),&order) || order>0) {
            *reason="DOCUMENT_RANGE_INVALID";
            return MD_OK;
        }
        if (!used) {
            if (!read_attached_source(ctx,record,&reference)) return MD_ERROR;
        } else if (range.currency!=observed[0].range.currency ||
                   entry->percent!=observed[0].percent ||
                   !md_document_metric_same(reference.text,observed[0].range.metric,source.text,range.metric)) {
            *reason="DOCUMENT_RANGE_NOT_COMPARABLE";
            return MD_OK;
        }
        for (size_t k=0;k<used;++k) {
            if (range.issue_date!=observed[k].range.issue_date) continue;
            bool equal;
            if (!same_guidance(entry,&observed[k],&equal)) return MD_ERROR;
            if (!equal) {*reason="DOCUMENT_RANGE_CONFLICT";return MD_OK;}
        }
        if (range.issue_date<observed[first].range.issue_date) first=used;
        if (range.issue_date>observed[last].range.issue_date) last=used;
        ++used;
    }
    if (used<2u || first==last) {*reason="DOCUMENT_RANGE_HISTORY_MISSING";return MD_OK;}
    const GuidanceObservation *old=&observed[first],*now=&observed[last];
    bool unchanged;
    if (!same_guidance(old,now,&unchanged)) return MD_ERROR;
    MdWriter w={details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"変更あり\":");
    md_write(&w,unchanged ? "false" : "true");
    md_write(&w,",\"単位\":\"%\",\"範囲変化\":[");
    for (size_t i=0;i<2u;++i) {
        if (i) md_write(&w,",");
        md_write(&w,i ? "{\"端\":\"上限\",\"厳密値\":" : "{\"端\":\"下限\",\"厳密値\":");
        MdMathResult change;
        const char *zero="{\"種別\":\"整数\",\"値\":\"0\"}";
        if (!unchanged) {
            status=md_math_percent_change(old->values[i],strlen(old->values[i]),
                                          now->values[i],strlen(now->values[i]),whole,&change);
            if (status!=MD_OK || !change.adopted) {
                *reason=change.reason;
                details->quote[0]='\0';
                return status;
            }
        }
        md_write(&w,unchanged ? zero : change.value);
        if (whole) {
            md_write(&w,",\"整数丸め\":");
            md_write(&w,unchanged ? zero : change.evidence);
        }
        md_write(&w,"}");
    }
    md_write(&w,"],\"根拠\":[");
    if (!read_attached_source(ctx,old->record,&source)) return MD_ERROR;
    write_guidance_origin(&w,&source,&old->range);
    md_write(&w,",");
    if (!read_attached_source(ctx,now->record,&source)) return MD_ERROR;
    write_guidance_origin(&w,&source,&now->range);
    md_write(&w,"]}}");
    status=complete_specialized_block(ctx,details,result,&w,reason,"DOCUMENT_RANGE_COMPARED");
    if (status==MD_OK && result->adopted)
        for (size_t i=0;i<count;++i) details->source_ids[i]=records[count-i-1u]->id;
    return status;
}

static MdStatus evaluate_purpose(const RequestContext *ctx,const MdJson *j,int op,
                                 DecisionDetails *details,MdMathResult *result,const char **reason)
{
    int refs=field(j,op,"資料"), definition=field(j,op,"設定"), version=field(j,op,"用途版");
    if (!object_size(j,op,5) || !kind(j,refs,MD_JSON_ARRAY) || !nonempty_string(j,version) ||
        !kind(j,definition,MD_JSON_OBJECT) || !nonempty_string(j,field(j,op,"発話")) ||
        !children(j,refs) || children(j,refs)>MD_PURPOSE_DOCUMENTS) return MD_REJECTED;
    const MdJsonNode *utterance=&j->nodes[field(j,op,"発話")];
    if (utterance->text_len!=ctx->source_len || memcmp(utterance->text,ctx->source,ctx->source_len))
        return MD_REJECTED;
    char header_text[MD_WIRE_CAP];
    MdWriter hw={header_text,0,sizeof header_text,true};
    md_write_json(&hw,j,definition);
    if (!hw.ok) return MD_REJECTED;
    MdPurpose *p=calloc(1,sizeof *p);
    if (!p) return MD_ERROR;
    MdScope neutral=*ctx->scope;
    memcpy(neutral.conversation,"profile",8);
    MdStatus status=MD_OK;
    for (int i=j->nodes[refs].child;i>=0;i=j->nodes[i].next) {
        const char *id=identifier_node(j,i);
        MdJson saved; MdDocumentView doc; const MdRecorded *record=NULL;
        MdDocumentProjection projection={0};
        if (!id) { status=MD_REJECTED; break; }
        status=find_document(ctx,id,&saved,&doc,&record);
        if (status!=MD_OK) break;
        if (!record || !record->active) { *reason="DOCUMENT_NOT_AVAILABLE"; break; }
        if (doc.has_confidence) { *reason="DOCUMENT_NOT_AVAILABLE"; break; }
        if (record->attachment_kind==MD_ATTACHMENT_TEXT) {
            *reason="DOCUMENT_RESOURCE_LIMIT";break;
        }
        if (doc.projection>=0 && !md_document_projection_read(&saved,doc.projection,&projection)) {
            status=MD_REJECTED; break;
        }
        if (doc.external_text_bytes) {
            const MdPurposePdfBundle *pdf_source;
            MdPdfPage pdf_page;
            if (record->attachment_kind!=MD_ATTACHMENT_PDF || !record->binary ||
                !md_purpose_add_pdf(p,record->binary,record->binary_size,projection.sha256) ||
                !md_purpose_pdf_source(p,&projection,&pdf_source,&pdf_page)) {
                *reason="DOCUMENT_RESOURCE_LIMIT"; break;
            }
        }
        if (!md_document_encode(&neutral,p->count+1,doc.label->text,doc.source?doc.source->text:NULL,
                                doc.text->text,doc.text->text_len,doc.projection>=0?&projection:NULL,doc.csv,
                                p->documents[p->count])) { status=MD_REJECTED; break; }
        details->source_ids[p->count++]=record->id;
    }
    if (status==MD_OK && p->count==(size_t)children(j,refs)) {
        if (!md_purpose_verify(ctx->scope->actor,header_text,j->nodes[version].text,p)) status=MD_REJECTED;
        else {
            MdWriter w={details->quote,0,sizeof details->quote,true};
            if (!md_purpose_review(p,details->source_ids,&w)) *reason="SPECIALIZED_RESOURCE_LIMIT";
            else status=complete_specialized_block(ctx,details,result,&w,reason,"PURPOSE_DOCUMENT_REVIEWED");
        }
    }
    free(p);
    return status;
}

enum { NEWS_RESULT_LIMIT = 3 };

typedef struct {
    const MdRecorded *record;
    int64_t published;
    char url[MD_WEB_URL_LIMIT+1], publisher[MD_DOCUMENT_LABEL_LIMIT+1];
    char digest[65];
} SelectedArticle;

/* Input is sorted by publication time. Preserve the newest representative of
   each publisher before giving any publisher a second slot. */
static size_t news_overflow(const SelectedArticle *articles, size_t count, bool by_publisher) {
    if (by_publisher)
        for (size_t i = count-1u; i; --i)
            for (size_t j = 0; j < i; ++j)
                if (!strcmp(articles[i].publisher,articles[j].publisher)) return i;
    return count-1u;
}

static bool read_article(const MdRecorded *record, MdJson *saved, MdDocumentView *document,
                         const char **published, const char **retrieved, const char **digest)
{
    if (!record->active || record->kind != MD_SAVE_EVIDENCE || !record->wire ||
        !md_json_parse(saved,record->wire,strlen(record->wire))) return false;
    int body = field(saved,0,"本体"), meta = field(saved,body,"取得");
    int stamp = field(saved,meta,"情報時点"), observation = field(saved,meta,"取得時点");
    int hash = field(saved,meta,"内容SHA256"), data = field(saved,body,"資料");
    if (!str_is(saved,field(saved,body,"情報源区分"),"外部取得") ||
        !str_is(saved,field(saved,data,"媒体"),"text/html") ||
        !nonempty_string(saved,stamp) || !nonempty_string(saved,observation) ||
        !nonempty_string(saved,hash) || saved->nodes[hash].text_len != 64u ||
        !md_document_read(saved,document) || !document->source) return false;
    *published = saved->nodes[stamp].text;
    *retrieved = saved->nodes[observation].text;
    *digest = saved->nodes[hash].text;
    return true;
}

static MdStatus evaluate_saved_news(const RequestContext *ctx, const MdJson *j, int op,
                                    DecisionDetails *details, MdMathResult *result,
                                    const char **reason)
{
    int date = field(j,op,"対象日");
    if (!(ctx->input_profile->surface.c70_revision >= 3) || !object_size(j,op,2) || !nonempty_string(j,date)) return MD_REJECTED;
    int64_t day, reference;
    bool today = str_is(j,date,"当日"), yesterday = str_is(j,date,"前日");
    if (today || yesterday) {
        if (!ctx->reference_time || !md_web_publication_time(ctx->reference_time,&reference)) {
            *reason = "NEWS_CLOCK_UNAVAILABLE";
            return MD_OK;
        }
        details->reference_time = ctx->reference_time;
        day = (reference+32400)/86400 - (yesterday ? 1 : 0);
    } else if (!md_web_japan_day(j->nodes[date].text,&day)) {
        *reason = "NEWS_DATE_INVALID";
        return MD_OK;
    }
    const char *gate_reason=web_gate_reason(ctx,details);
    details->retrieval_pending = gate_reason==NULL;
    if (!gate_reason) {
        details->retrieval_kind = "ニュース記事一覧";
        details->retrieval_target = date;
    }
    SelectedArticle choices[NEWS_RESULT_LIMIT+1u] = {0};
    size_t count = 0;
    bool limited = false;
    size_t visible = ctx->count < ctx->turn ? ctx->count : ctx->turn-1u;
    for (size_t i = visible; i != 0; --i) {
        const MdRecorded *record = &ctx->records[i-1u];
        if (record->topic_break) break;
        MdJson saved;
        MdDocumentView document;
        const char *stamp, *received, *digest;
        int64_t published, acquired;
        if (!read_article(record,&saved,&document,&stamp,&received,&digest) ||
            !md_web_publication_time(stamp,&published) || !md_web_publication_time(received,&acquired) ||
            published > acquired || (published+32400)/86400 != day) continue;
        bool duplicate = false;
        size_t rank = 0;
        for (size_t k = 0; k < count; ++k) {
            if (!strcmp(choices[k].url,document.source->text) ||
                !strcmp(choices[k].digest,digest)) duplicate = true;
            if (choices[k].published > published ||
                (choices[k].published == published &&
                 (!(ctx->input_profile->surface.c70_revision >= 6) || strcmp(choices[k].url,document.source->text) < 0))) ++rank;
        }
        if (duplicate) continue;
        ++count;
        for (size_t k = count-1u; k > rank; --k) choices[k] = choices[k-1u];
        choices[rank].record = record;
        choices[rank].published = published;
        memcpy(choices[rank].url,document.source->text,document.source->text_len+1u);
        memcpy(choices[rank].digest,digest,sizeof choices[rank].digest);
        for (size_t k = 0; k <= document.label->text_len; ++k) {
            char c = document.label->text[k];
            choices[rank].publisher[k] = c >= 'A' && c <= 'Z' ? (char)(c+('a'-'A')) : c;
        }
        if (count > NEWS_RESULT_LIMIT) {
            limited = true;
            size_t drop = news_overflow(choices,count,(ctx->input_profile->surface.c70_revision >= 6));
            --count;
            for (size_t k = drop; k < count; ++k) choices[k] = choices[k+1u];
        }
    }
    if (!count) {
        *reason = gate_reason ? gate_reason : "NEWS_NO_VERIFIED_ARTICLE";
        return MD_OK;
    }
    MdWriter w = {details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"対象日\":");
    md_write_json(&w,j,date);
    md_write(&w,",\"基準地域\":\"日本時間\",\"対象範囲\":\"保存済みの本文だけ\"");
    md_write(&w,limited ? ",\"件数制限\":true,\"記事\":[" : ",\"件数制限\":false,\"記事\":[");
    for (size_t i = 0; i < count; ++i) {
        MdJson saved;
        MdDocumentView document;
        const char *published, *retrieved, *digest;
        if (!read_article(choices[i].record,&saved,&document,&published,&retrieved,&digest))
            return MD_ERROR;
        size_t end = document.text->text_len;
        if (end > 240u) {
            end = 240u;
            while (((unsigned char)document.text->text[end] & 0xc0u) == 0x80u) --end;
        }
        if (i) md_write(&w,",");
        md_write(&w,"{\"掲載日時\":");
        md_quote_n(&w,published,strlen(published));
        md_write(&w,",\"取得日時\":");
        md_quote_n(&w,retrieved,strlen(retrieved));
        md_write(&w,",\"内容SHA256\":");
        md_quote_n(&w,digest,strlen(digest));
        md_write(&w,",\"本文抜粋\":");
        quote_block(&w,document.text->text,0,end,choices[i].record->id,
                    document.source->text,false,&saved);
        md_write(&w,"}");
        details->source_ids[i] = choices[i].record->id;
    }
    md_write(&w,"]}}");
    return complete_specialized_block(ctx,details,result,&w,reason,"NEWS_SAVED_ARTICLES");
}

static MdStatus evaluate_news_article(const RequestContext *ctx, const MdJson *j, int op,
                                      DecisionDetails *details, MdMathResult *result,
                                      const char **reason)
{
    size_t ordinal = 0;
    bool contextual = (ctx->input_profile->surface.c70_revision >= 5) && str_is(j,field(j,op,"発話行為"),"選択");
    int number=field(j,op,"番号");
    if (!(ctx->input_profile->surface.c70_revision >= 3) ||
        (contextual ? !object_size(j,op,number>=0 ? 3u : 2u) :
                      !object_size(j,op,2) || number<0) ||
        (number>=0 && !nonnegative_index(j,number,MD_WEB_CANDIDATE_LIMIT,&ordinal)) ||
        (contextual && number>=0 && !ordinal))
        return MD_REJECTED;
    const MdRecorded *previous = latest_typed_result(ctx,NULL,"ニュース本文選択");
    if (!previous) { *reason = "NEWS_RESULT_UNAVAILABLE"; return MD_OK; }
    const char *wire = md_record_wire(previous);
    MdJson selected;
    if (!wire || !md_json_parse(&selected,wire,strlen(wire))) return MD_ERROR;
    int blocks = field(&selected,field(&selected,0,"本体"),"成果ブロック");
    int block = kind(&selected,blocks,MD_JSON_ARRAY) ? selected.nodes[blocks].child : -1;
    int articles = field(&selected,field(&selected,block,"値"),"記事");
    if (!kind(&selected,articles,MD_JSON_ARRAY)) return MD_ERROR;
    use_judgment(details,previous->id);
    size_t count = children(&selected,articles);
    if (!ordinal && count != 1u) { *reason = "NEWS_ARTICLE_NUMBER_REQUIRED"; return MD_OK; }
    if (ordinal > count) { *reason = "NEWS_ARTICLE_NOT_FOUND"; return MD_OK; }
    int item = selected.nodes[articles].child;
    for (size_t i = 1u; i < ordinal; ++i) item = selected.nodes[item].next;
    int excerpt = field(&selected,item,"本文抜粋");
    int anchor = field(&selected,excerpt,"資料ID");
    if (!nonempty_string(&selected,anchor)) return MD_ERROR;
    const char *id = selected.nodes[anchor].text;
    MdJson saved;
    MdDocumentView document = {0};
    const MdRecorded *record = NULL;
    MdStatus resolved = find_document(ctx,id,&saved,&document,&record);
    if (resolved != MD_OK) return resolved;
    if (!record || !record->active) { *reason = "DOCUMENT_NOT_AVAILABLE"; return MD_OK; }
    size_t begin, end;
    if (!span_value(&selected,field(&selected,excerpt,"原文位置"),document.text->text,
                    document.text->text_len,&begin,&end)) return MD_ERROR;
    MdWriter w = {details->quote,0,sizeof details->quote,true};
    quote_block(&w,document.text->text,begin,end,record->id,
                document.source ? document.source->text : NULL,false,&saved);
    details->document_id = record->id;
    return complete_specialized_block(ctx,details,result,&w,reason,"NEWS_ARTICLE_SELECTED");
}

static bool fiction_name(const RequestContext *ctx,const MdJson *j,int span,char out[193])
{
    size_t begin,end;
    if (!span_value(j,span,ctx->source,ctx->source_len,&begin,&end) || begin<ctx->begin ||
        end>ctx->end || end-begin>192u) return false;
    memcpy(out,ctx->source+begin,end-begin);
    out[end-begin]='\0';
    for (size_t i=0;i<end-begin;++i) {
        unsigned char c=(unsigned char)out[i];
        if (c<32u || c==127u || strchr(".?!;",c)) return false;
    }
    return !strstr(out,"。") && !strstr(out,"？") && !strstr(out,"！") && !strstr(out,"；");
}

static MdStatus evaluate_fiction(const RequestContext *ctx,const MdJson *j,int op,
                                 DecisionDetails *details,MdMathResult *result,const char **reason)
{
    if (!(ctx->input_profile->surface.c70_revision >= 7) || !object_size(j,op,2)) return MD_REJECTED;
    int rules=field(j,op,"条件"), issue=field(j,rules,"不足");
    size_t new_count=0;
    RequestContext sources=*ctx;
    MdJson original,request;
    *reason="FICTION_CONSTRAINT_UNRESOLVED";
    if (object_size(j,rules,1) && (str_is(j,issue,"constraint") || str_is(j,issue,"conflict"))) return MD_OK;
    if (str_is(j,field(j,op,"演算"),"創作文数変更")) {
        if (!object_size(j,rules,1) || !nonnegative_index(j,field(j,rules,"文数"),8u,&new_count) || !new_count)
            return MD_REJECTED;
        const MdRecorded *base=recent_operation(ctx,"短編創作",RECENT_TYPED_REQUEST);
        *reason="FICTION_SOURCE_UNAVAILABLE";
        if (!base || base->cancelled || !base->origin_wire || !base->request_wire) return MD_OK;
        const char *wire=md_record_wire(base);
        if (!wire || !md_json_parse(&original,wire,strlen(wire)) || !header(&original,"判断",base->id,ctx->scope))
            return MD_ERROR;
        if (!str_is(&original,field(&original,field(&original,0,"本体"),"理由"),"FICTION_COMPOSED")) return MD_OK;
        if (!md_json_parse(&original,base->origin_wire,strlen(base->origin_wire)) ||
            !md_json_parse(&request,base->request_wire,strlen(base->request_wire))) return MD_ERROR;
        sources.oid=identifier_node(&original,field(&original,0,"識別"));
        if (!sources.oid || !header(&original,"原文",sources.oid,ctx->scope)) return MD_ERROR;
        int raw=field(&original,field(&original,0,"本体"),"原文");
        if (!nonempty_string(&original,raw)) return MD_ERROR;
        sources.source=original.nodes[raw].text; sources.source_len=original.nodes[raw].text_len;
        sources.begin=0; sources.end=sources.source_len;
        j=&request;
        rules=field(j,field(j,field(j,0,"本体"),"操作"),"条件");
        use_judgment(details,base->id);
    }
    const char *keys[]={"ジャンル","調子","読者","文体"};
    const char *values[4];
    for (size_t i=0;i<4u;++i) {
        int index=field(j,rules,keys[i]);
        if (!nonempty_string(j,index)) return MD_REJECTED;
        values[i]=j->nodes[index].text;
        if (strlen(values[i])!=j->nodes[index].text_len) return MD_REJECTED;
    }
    MdFictionBrief brief={.genre=values[0],.tone=values[1],.audience=values[2],.voice=values[3]};
    int hero=field(j,rules,"主人公位置"), place=field(j,rules,"舞台位置"), props=field(j,rules,"道具位置");
    if (!object_size(j,rules,6u+(hero>=0)+(place>=0)) ||
        !nonnegative_index(j,field(j,rules,"文数"),8,&brief.sentences) || !brief.sentences ||
        !kind(j,props,MD_JSON_ARRAY) || children(j,props)>3 ||
        (hero>=0 && !fiction_name(&sources,j,hero,brief.hero)) || (place>=0 && !fiction_name(&sources,j,place,brief.place)))
        return MD_REJECTED;
    for (int i=j->nodes[props].child;i>=0;i=j->nodes[i].next) {
        char *name=brief.props[brief.prop_count];
        if (!fiction_name(&sources,j,i,name)) return MD_REJECTED;
        for (size_t k=0;k<brief.prop_count;++k) if (!strcmp(name,brief.props[k])) return MD_OK;
        ++brief.prop_count;
    }
    if (new_count) brief.sentences=new_count;
    MdFictionPlan plan;
    char ja[MD_FICTION_TEXT],en[MD_FICTION_TEXT];
    if (!md_fiction_plan(&brief,&plan)) return MD_OK;
    if (!md_fiction_render(&plan,false,ja) || !md_fiction_render(&plan,true,en)) {
        *reason="SPECIALIZED_RESOURCE_LIMIT"; return MD_OK;
    }
    MdWriter w={details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"創作\",\"虚構\":true,\"原文参照\":"); md_quote_n(&w,sources.oid,strlen(sources.oid));
    md_write(&w,",\"条件\":{");
    for (int i=j->nodes[rules].child;i>=0;i=j->nodes[i].next) {
        if (i!=j->nodes[rules].child) md_write(&w,",");
        md_quote_n(&w,j->nodes[i].key,j->nodes[i].key_len); md_write(&w,":");
        if (!strcmp(j->nodes[i].key,"文数")) {
            char n[2]={(char)('0'+brief.sentences),0};
            md_write(&w,n);
        } else md_write_json(&w,j,i);
    }
    md_write(&w,"}");
    md_write(&w,",\"筋\":"); const char *plot=md_fiction_plot(plan.plot); md_quote_n(&w,plot,strlen(plot));
    md_write(&w,",\"出来事\":[");
    for (size_t i=0;i<plan.event_count;++i) {
        const char *name=md_fiction_event(plan.events[i]);
        if (i) md_write(&w,",");
        md_quote_n(&w,name,strlen(name));
    }
    md_write(&w,"],\"本文\":"); md_quote_n(&w,ja,strlen(ja));
    md_write(&w,",\"英語本文\":"); md_quote_n(&w,en,strlen(en)); md_write(&w,"}");
    return complete_specialized_block(ctx,details,result,&w,reason,"FICTION_COMPOSED");
}

static bool dialogue_name_matches(const char *label,size_t size,const char *needle,size_t n)
{
    if (!n || n>size) return false;
    for (size_t start=0;start+n<=size;++start) {
        size_t i=0;
        for (;i<n;++i) {
            unsigned char a=(unsigned char)label[start+i], b=(unsigned char)needle[i];
            if (a>='A' && a<='Z') a+='a'-'A';
            if (b>='A' && b<='Z') b+='a'-'A';
            if (a!=b) break;
        }
        if (i!=n) continue;
        bool left=start==0, right=start+n==size;
        if (ascii_word_character((unsigned char)needle[0]))
            left=left || !ascii_word_character((unsigned char)label[start-1]);
        if (ascii_word_character((unsigned char)needle[n-1]))
            right=right || !ascii_word_character((unsigned char)label[start+n]);
        static const char *const delimiters[]={"で","を","へ","に","は","が","と","の","、","「","」","　"};
        for (size_t k=0;k<sizeof delimiters/sizeof *delimiters;++k) {
            size_t m=strlen(delimiters[k]);
            if (!left && m<=start && !memcmp(label+start-m,delimiters[k],m)) left=true;
            if (!right && m<=size-start-n && !memcmp(label+start+n,delimiters[k],m)) right=true;
        }
        if (left && right) return true;
    }
    return false;
}

static void dialogue_position(MdWriter *w,size_t begin,size_t end)
{
    char buf[80];
    int n=snprintf(buf,sizeof buf,"{\"開始\":%zu,\"終了\":%zu}",begin,end);
    if (n<0 || (size_t)n>=sizeof buf) w->ok=false;
    else md_write(w,buf);
}

static int discourse_subject(const MdJson *j,int atom)
{
    return field(j,field(j,atom,"役割"),"subject");
}

static const MdRecorded *previous_active_record_in_topic(const MdRecorded *records,size_t *cursor)
{
    while (records && cursor && *cursor) {
        const MdRecorded *record=&records[--*cursor];
        if (record->topic_break) return NULL;
        if (record->active && !record->cancelled) return record;
    }
    return NULL;
}

/* Resolve through the active topic to the nearest supported relation or
 * explicitly stated premise. A held or unrelated turn does not erase context. */
static int prior_discourse_subject(const MdScope *scope,const MdRecorded *records,size_t count,
                                   MdJson *saved,const MdRecorded **source)
{
    *source=NULL;
    size_t cursor=count;
    const MdRecorded *prior;
    while ((prior=previous_active_record_in_topic(records,&cursor))) {
        if (!prior->wire ||
            (prior->kind!=MD_SAVE_EVIDENCE && prior->kind!=MD_SAVE_JUDGMENT)) continue;
        const char *wire=md_record_wire(prior);
        if (!wire || !md_json_parse(saved,wire,strlen(wire))) return -1;
        int body=field(saved,0,"本体");
        if (prior->kind==MD_SAVE_EVIDENCE) {
            if (!header(saved,"根拠",prior->id,scope) || !kind(saved,field(saved,0,"依存"),MD_JSON_ARRAY))
                return -1;
            if (!str_is(saved,field(saved,body,"認識種別"),"仮定")) continue;
            int subject=discourse_subject(saved,field(saved,body,"命題"));
            if (subject>=0) { *source=prior; return subject; }
            continue;
        }
        if (!header(saved,"判断",prior->id,scope)) return -1;
        if (!str_is(saved,field(saved,body,"状態"),"回答確定") ||
            (!str_is(saved,field(saved,body,"理由"),"RELATION_SUPPORTED") &&
             !str_is(saved,field(saved,body,"理由"),"RELATION_REFUTED"))) continue;
        if (!prior->request_wire ||
            !md_json_parse(saved,prior->request_wire,strlen(prior->request_wire))) return -1;
        int op=field(saved,field(saved,0,"本体"),"操作");
        if (!str_is(saved,field(saved,op,"演算"),"関係照会")) continue;
        int subject=discourse_subject(saved,field(saved,op,"命題"));
        if (subject>=0) { *source=prior; return subject; }
    }
    return -1;
}

MdStatus md_core_bind_discourse(const MdScope *scope,size_t turn,const MdRecorded *records,MdInput *input)
{
    MdJson draft,saved;
    if (!md_json_parse(&draft,input->request,strlen(input->request))) return MD_ERROR;
    int op=field(&draft,field(&draft,0,"本体"),"操作"), mode=field(&draft,op,"演算");
    bool query=str_is(&draft,mode,"代名詞照会"),pronoun=query || str_is(&draft,mode,"代名詞提示");
    if (!pronoun && !str_is(&draft,mode,"前提提示")) return MD_OK;
    int atom=field(&draft,op,"命題");
    if (!md_rel_goal_valid(&draft,atom)) return MD_REJECTED;
    const MdRecorded *prior=NULL;
    if (pronoun) {
        int ref=prior_discourse_subject(scope,records,turn ? turn-1u : 0u,&saved,&prior);
        if (ref<0) return MD_OK; /* Core will report the unresolved reference. */
        int source=field(&saved,ref,"識別");
        if (source<0) source=field(&saved,ref,"表記");
        int target=discourse_subject(&draft,atom),name=field(&draft,target,"識別");
        if (name<0) name=field(&draft,target,"表記");
        if (!nonempty_string(&saved,source) || name<0) return MD_ERROR;
        draft.nodes[name].text=saved.nodes[source].text;draft.nodes[name].text_len=saved.nodes[source].text_len;
        draft.nodes[name].key=saved.nodes[source].key;draft.nodes[name].key_len=saved.nodes[source].key_len;
    }
    MdWriter w={input->request,0,sizeof input->request,true};
    if (query) {
        draft.nodes[mode].text="関係照会";draft.nodes[mode].text_len=strlen("関係照会");
        md_write_json(&w,&draft,0);
    } else {
        char id[MD_ID_LIMIT+1];if (!md_make_id(id,"evidence",turn)) return MD_ERROR;
        md_record_start(&w,"根拠",id,scope);
        if (pronoun) {
            md_write(&w,"\"依存\":[");dependency(&w,prior->kind==MD_SAVE_EVIDENCE ? "根拠" : "判断",prior->id);
            md_write(&w,"],");
        }
        md_write(&w,"\"本体\":{\"情報源区分\":\"明示入力\",\"認識種別\":\"仮定\",\"命題\":");
        md_write_json(&w,&draft,atom);md_write(&w,"}}");
    }
    return w.ok ? MD_OK : MD_REJECTED;
}

static MdStatus evaluate_actor_memory(const RequestContext *ctx,const MdJson *j,int op,
                                     DecisionDetails *details,MdMathResult *result,const char **reason)
{
    if(!(ctx->input_profile->surface.c70_revision >= 8) || !ctx->actor_view || !object_size(j,op,1)) return MD_REJECTED;
    MdJson v;
    if(!md_json_parse(&v,ctx->actor_view,strlen(ctx->actor_view)) ||
       !str_is(&v,field(&v,0,"主体"),ctx->scope->actor) ||
       !str_is(&v,field(&v,0,"会話"),ctx->scope->conversation))return MD_ERROR;
    static const char *const outcomes[]={"ACTOR_MEMORY_POLICY","ACTOR_MEMORY_ASSERTED","ACTOR_MEMORY_CORRECTED",
        "ACTOR_MEMORY_SUPPORTED","ACTOR_MEMORY_REFUTED","ACTOR_MEMORY_MISSING_PREMISE",
        "ACTOR_MEMORY_MISSING_ANTECEDENT","ACTOR_MEMORY_CONFLICT"};
    for(size_t i=0;i<sizeof outcomes/sizeof *outcomes;++i) {
        if(!str_is(&v,field(&v,0,"判定"),outcomes[i]))continue;
        *reason=outcomes[i];
        if(!kind(&v,field(&v,0,"採用"),MD_JSON_TRUE))return MD_OK;
        MdWriter w={details->quote,0,sizeof details->quote,true};md_write(&w,ctx->actor_view);
        return complete_specialized_block(ctx,details,result,&w,reason,outcomes[i]);
    }
    return MD_ERROR;
}

static MdStatus evaluate_named_topic(const RequestContext *ctx,const MdJson *j,int op,
                                     DecisionDetails *details,MdMathResult *result,const char **reason)
{
    int act=field(j,op,"発話行為"), note=field(j,op,"付記位置");
    bool opening=str_is(j,act,"話題開始");
    size_t start,end,note_start=0,note_end=0;
    if (!(ctx->input_profile->surface.c70_revision >= 7) || !object_size(j,op,note>=0 ? 4u : 3u) ||
        !span_value(j,field(j,op,"話題位置"),ctx->source,ctx->source_len,&start,&end) ||
        end-start>384u || (note>=0 && (opening || !span_value(j,note,ctx->source,ctx->source_len,&note_start,&note_end) ||
                                       note_start<end))) return MD_REJECTED;
    if (note_end-note_start>800u) { *reason="DIALOGUE_TOPIC_REMARK_LIMIT";return MD_OK; }
    const char *prior=NULL;
    char statement[801],origin_id[MD_ID_LIMIT+1];
    size_t saved_start=start,saved_end=end;
    bool negative=false;
    if (opening) {
        memcpy(statement,ctx->source+start,end-start); statement[end-start]='\0';
        snprintf(origin_id,sizeof origin_id,"%s",ctx->oid);
    } else {
        DialogueSelection selected;
        const char *failure=NULL;
        MdStatus status=select_dialogue_topic(ctx,ctx->source+start,end-start,&selected,&failure);
        if (status!=MD_OK) return status;
        if (failure) { *reason=failure; return MD_OK; }
        prior=selected.record->id;
        saved_start=selected.begin; saved_end=selected.end; negative=selected.negative;
        memcpy(statement,selected.statement,strlen(selected.statement)+1u);
        memcpy(origin_id,selected.origin_id,strlen(selected.origin_id)+1u);
        use_judgment(details,prior);
    }
    MdWriter w={details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"会話\",\"発話行為\":");md_write_json(&w,j,act);
    md_write(&w,",\"会話記述\":{\"種類\":\"話題\",\"話題\":");md_quote_n(&w,ctx->source+start,end-start);
    md_write(&w,",\"焦点\":");md_quote_n(&w,ctx->source+start,end-start);
    md_write(&w,",\"発話\":");md_quote_n(&w,statement,strlen(statement));
    md_write(&w,",\"元原文ID\":");md_quote_n(&w,origin_id,strlen(origin_id));
    md_write(&w,",\"元発話位置\":");dialogue_position(&w,saved_start,saved_end);
    md_write(&w,",\"話題位置\":");dialogue_position(&w,start,end);
    if (prior) { md_write(&w,",\"元判断ID\":");md_quote_n(&w,prior,strlen(prior)); }
    if (note>=0) {
        md_write(&w,",\"付記\":");md_quote_n(&w,ctx->source+note_start,note_end-note_start);
        md_write(&w,",\"付記位置\":");dialogue_position(&w,note_start,note_end);
    }
    md_write(&w,negative ? ",\"否定\":true}}" : ",\"否定\":false}}");
    return complete_specialized_block(ctx,details,result,&w,reason,opening ? "DIALOGUE_TOPIC_OPENED" : "DIALOGUE_TOPIC_RESUMED");
}

static MdStatus evaluate_contextual_selection(const RequestContext *ctx,const MdJson *j,int op,
                                             DecisionDetails *details,MdMathResult *result,
                                             const char **reason);
static MdStatus chat_language_history_discourse(const RequestContext *ctx,const ChatSource *source,
                                                DecisionDetails *details,
                                                MdLanguageDiscourse **out);

/* The input grammar already binds these roles to the selected verb frame.
   Prefer the event's conversational topic, then its core participant or
   circumstance; an equally relevant conflict remains unresolved. */
static unsigned discourse_reply_role_rank_name(const char *name,size_t bytes)
{
    if (!name) return UINT_MAX;
    if (bytes==strlen("話題") && !memcmp(name,"話題",bytes)) return 0u;
    if (bytes==strlen("対象") && !memcmp(name,"対象",bytes)) return 1u;
    if ((bytes==strlen("相手") && !memcmp(name,"相手",bytes)) ||
        (bytes==strlen("受取先") && !memcmp(name,"受取先",bytes)) ||
        (bytes==strlen("到達先") && !memcmp(name,"到達先",bytes))) return 2u;
    if (bytes==strlen("理由") && !memcmp(name,"理由",bytes)) return 3u;
    if ((bytes==strlen("場所") && !memcmp(name,"場所",bytes)) ||
        (bytes==strlen("起点") && !memcmp(name,"起点",bytes))) return 4u;
    return UINT_MAX;
}

static unsigned discourse_reply_role_rank(const MdJson *j,int role)
{
    return nonempty_string(j,role) ? discourse_reply_role_rank_name(j->nodes[role].text,
                                                                      j->nodes[role].text_len) : UINT_MAX;
}

static int discourse_reply_focus(const MdJson *j,int roles)
{
    if (!kind(j,roles,MD_JSON_ARRAY)) return -1;
    int focus=-1;
    unsigned best=UINT_MAX;
    for (int item=j->nodes[roles].child;item>=0;item=j->nodes[item].next) {
        int role=field(j,item,"役割"), value=field(j,item,"値");
        if (!nonempty_string(j,value) || str_is(j,role,"主語") || str_is(j,role,"未確定")) continue;
        unsigned rank=discourse_reply_role_rank(j,role);
        if (rank==UINT_MAX) continue;
        if (rank<best) {
            focus=value;
            best=rank;
        } else if (rank==best &&
                   (j->nodes[focus].text_len!=j->nodes[value].text_len ||
                    memcmp(j->nodes[focus].text,j->nodes[value].text,j->nodes[value].text_len)!=0)) {
            return -1;
        }
    }
    return focus;
}

static bool dialogue_event_semantics_valid(const MdDialogueEvent *event,size_t bytes)
{
    if (!event || event->act!=MD_EVENT_ACTIVITY || !event->predicate_id || !event->predicate_id[0] ||
        !event->role_count || event->role_count>MD_CHAT_SEMANTIC_ROLE_LIMIT) return false;
    for (size_t i=0;i<event->role_count;++i) {
        const MdLanguageEventRole *role=&event->roles[i];
        const char *name=md_language_semantic_role_name(role->role);
        if (!name || !md_language_semantic_role_valid(name,strlen(name)) ||
            role->source.begin>=role->source.end || role->source.end>bytes) return false;
    }
    return true;
}

static int discourse_reply_event_focus(const MdDialogueEvent *event,const char *source,size_t bytes)
{
    if (!event || !source) return -1;
    int focus=-1;
    unsigned best=UINT_MAX;
    for (size_t i=0;i<event->role_count;++i) {
        const MdLanguageEventRole *role=&event->roles[i];
        unsigned rank=discourse_reply_role_rank_name(md_language_semantic_role_name(role->role),
                                                       strlen(md_language_semantic_role_name(role->role)));
        size_t begin=role->source.begin,end=role->source.end;
        if (rank==UINT_MAX || begin>=end || end>bytes) continue;
        if (rank<best) {
            focus=(int)i;
            best=rank;
        } else if (rank==best) {
            const MdChatSpan *prior=&event->roles[focus].source;
            size_t prior_bytes=prior->end-prior->begin;
            size_t current_bytes=end-begin;
            if (prior_bytes!=current_bytes || memcmp(source+prior->begin,source+begin,current_bytes)) return -1;
        }
    }
    return focus;
}

static MdStatus evaluate_discourse(const RequestContext *ctx,const MdJson *j,int op,
                                   DecisionDetails *details,MdMathResult *result,const char **reason)
{
    int act=field(j,op,"発話行為");
    if ((ctx->input_profile->surface.c70_revision >= 7) && (str_is(j,act,"話題復帰") || str_is(j,act,"話題開始")))
        return evaluate_named_topic(ctx,j,op,details,result,reason);
    if ((ctx->input_profile->surface.c70_revision >= 7) && str_is(j,act,"話題指定未確定") && object_size(j,op,2)) {
        *reason="DIALOGUE_TOPIC_SELECTOR_INCOMPLETE";return MD_OK;
    }
    bool pickup=str_is(j,act,"選択"), refine=str_is(j,act,"焦点"), advice=str_is(j,act,"相談");
    if (!ctx->input_profile->conversation_state ||
        (!pickup && !refine && !advice && !str_is(j,act,"活動"))) return MD_REJECTED;
    if (pickup) {
        MdStatus selected=evaluate_contextual_selection(ctx,j,op,details,result,reason);
        if (selected!=MD_OK || !*reason || strcmp(*reason,"CONTEXT_SELECTION_NOT_APPLICABLE")) return selected;
        *reason=NULL;
    }
    const MdRecorded *previous=NULL;
    MdJson stored;
    int frame=-1;
    if (pickup || refine) {
        size_t visible=chat_judgment_horizon(ctx,NULL);
        for (size_t i=visible; i; --i) {
            const MdRecorded *entry=&ctx->records[i-1u];
            if (entry->topic_break) break;
            if (entry->cancelled || entry->kind!=MD_SAVE_JUDGMENT) continue;
            const char *wire=md_record_wire(entry);
            if (!wire || !md_json_parse(&stored,wire,strlen(wire))) return MD_ERROR;
            int b=field(&stored,0,"本体");
            if (str_is(&stored,field(&stored,b,"理由"),"CONVERSATION_PREMISE_NEGATED")) break;
            if (!entry->active || !str_is(&stored,field(&stored,b,"状態"),"回答確定")) continue;
            int blocks=field(&stored,b,"成果ブロック");
            if (kind(&stored,blocks,MD_JSON_ARRAY))
                frame=field(&stored,stored.nodes[blocks].child,"会話記述");
            if (kind(&stored,frame,MD_JSON_OBJECT)) previous=entry;
            break;
        }
        if (!previous || (refine && !str_is(&stored,field(&stored,frame,"種類"),"相談"))) {
            *reason="CONTEXT_REFERENCE_UNAVAILABLE";
            return MD_OK;
        }
    }
    const char *topic=NULL, *focus=NULL, *statement=NULL;
    char topic_text[513], focus_text[513], source_text[801];
    bool negative=false;
    size_t advice_start=0,advice_end=0;
    size_t activity_first=0,activity_last=0;
    bool have_activity_span=false;
    int semantic_predicate=-1,semantic_roles=-1;
    const MdJson *semantic_source=j;
    MdDialogueEvent contextual_event={0};
    bool use_contextual_event=false;
    if (!pickup) {
        size_t start,end,first,last,pred_start,pred_end;
        int neg=field(j,op,"否定");
        semantic_predicate=field(j,op,"述語ID");
        semantic_roles=field(j,op,"意味役割");
        bool has_semantic=semantic_predicate>=0 && semantic_roles>=0;
        if ((semantic_predicate>=0)!=(semantic_roles>=0) ||
            !object_size(j,op,(refine ? 5u : advice ? 7u : 6u)+(has_semantic ? 2u : 0u)) ||
            (!kind(j,neg,MD_JSON_TRUE) && !kind(j,neg,MD_JSON_FALSE)) ||
            !span_value(j,field(j,op,"焦点位置"),ctx->source,ctx->source_len,&start,&end) ||
            !span_value(j,field(j,op,"発話位置"),ctx->source,ctx->source_len,&first,&last) ||
            start<first || end>last || end-start>=sizeof focus_text || last-first>=sizeof source_text ||
            (!refine && (!span_value(j,field(j,op,"述語位置"),ctx->source,ctx->source_len,&pred_start,&pred_end) ||
                          pred_start<first || pred_end>last))) return MD_REJECTED;
        activity_first=first;
        activity_last=last;
        have_activity_span=true;
        if (advice && (!span_value(j,field(j,op,"質問位置"),ctx->source,ctx->source_len,&advice_start,&advice_end) ||
                       advice_start<last)) return MD_REJECTED;
        if (has_semantic) {
            if (!nonempty_string(j,semantic_predicate) || !kind(j,semantic_roles,MD_JSON_ARRAY) ||
                children(j,semantic_roles)>MD_CHAT_SEMANTIC_ROLE_LIMIT) return MD_REJECTED;
            for (int item=j->nodes[semantic_roles].child;item>=0;item=j->nodes[item].next) {
                int role=field(j,item,"役割"), value=field(j,item,"値");
                size_t role_begin,role_end;
                if (!object_size(j,item,3u) || !nonempty_string(j,role) ||
                    !md_language_semantic_role_valid(j->nodes[role].text,j->nodes[role].text_len) ||
                    !nonempty_string(j,value) ||
                    !span_value(j,field(j,item,"位置"),ctx->source,ctx->source_len,&role_begin,&role_end) ||
                    role_begin<first || role_end>last || role_begin>=role_end ||
                    j->nodes[value].text_len!=role_end-role_begin ||
                    memcmp(j->nodes[value].text,ctx->source+role_begin,role_end-role_begin)) return MD_REJECTED;
            }
        }
        negative=kind(j,neg,MD_JSON_TRUE);
        if (negative && advice) { *reason="CONVERSATION_PREMISE_NEGATED"; return MD_OK; }
        memcpy(focus_text,ctx->source+start,end-start); focus_text[end-start]='\0';
        memcpy(source_text,ctx->source+first,last-first); source_text[last-first]='\0';
        focus=focus_text; statement=source_text; topic=focus;
    } else {
        int number=field(j,op,"番号");
        size_t ordinal=0;
        if ((number>=0 && (!nonnegative_index(j,number,MD_MAX_TURNS,&ordinal) || !ordinal)) ||
            !object_size(j,op,number>=0 ? 3u : 2u)) return MD_REJECTED;
    }
    const char *prior_focus=NULL;
    bool consult=advice || refine;
    if (previous) {
        int topic_node=field(&stored,frame,"話題"), focus_node=field(&stored,frame,"焦点");
        if (!nonempty_string(&stored,topic_node) || !nonempty_string(&stored,focus_node) ||
            stored.nodes[topic_node].text_len>=sizeof topic_text) return MD_ERROR;
        memcpy(topic_text,stored.nodes[topic_node].text,stored.nodes[topic_node].text_len+1u);
        topic=topic_text; prior_focus=stored.nodes[focus_node].text;
        if (pickup) {
            int raw=field(&stored,frame,"発話");
            if (!nonempty_string(&stored,raw)) return MD_ERROR;
            statement=stored.nodes[raw].text; focus=prior_focus;
            consult=str_is(&stored,field(&stored,frame,"種類"),"相談");
            negative=kind(&stored,field(&stored,frame,"否定"),MD_JSON_TRUE);
        }
        use_judgment(details,previous->id);
    }
    if (previous && (pickup || refine) && semantic_predicate<0 && semantic_roles<0) {
        semantic_source=&stored;
        semantic_predicate=field(&stored,frame,"述語ID");
        semantic_roles=field(&stored,frame,"意味役割");
    }
    if ((semantic_predicate>=0)!=(semantic_roles>=0)) return MD_ERROR;
    if (have_activity_span && !pickup && str_is(j,act,"活動") && ctx->natural_input) {
        ChatSource source={.text=ctx->source,.length=ctx->source_len,
                           .begin=activity_first,.end=activity_last};
        size_t used_before=details->used_count;
        MdLanguageDiscourse *history=NULL;
        MdStatus history_status=chat_language_history_discourse(ctx,&source,details,&history);
        if (history_status!=MD_OK) {
            details->used_count=used_before;
            md_language_discourse_close(history);
            return history_status;
        }
        if (history) {
            MdLanguageOptions options=ctx->input_profile->language;
            options.discourse=true;
            options.discourse_context=history;
            size_t event_bytes=activity_last-activity_first;
            if (md_language_event(ctx->source+activity_first,event_bytes,&options,&contextual_event) &&
                dialogue_event_semantics_valid(&contextual_event,event_bytes)) {
                use_contextual_event=true;
            } else {
                details->used_count=used_before;
            }
        }
        md_language_discourse_close(history);
    }
    MdWriter w={details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"会話\",\"発話行為\":");
    md_quote_n(&w,j->nodes[act].text,j->nodes[act].text_len);
    md_write(&w,",\"会話記述\":{\"種類\":");
    const char *kind_name=consult ? "相談" : "活動";
    md_quote_n(&w,kind_name,strlen(kind_name));
    md_write(&w,",\"話題\":"); md_quote_n(&w,topic,strlen(topic));
    if (refine) {
        md_write(&w,",\"前焦点\":"); md_quote_n(&w,prior_focus,strlen(prior_focus));
    }
    md_write(&w,",\"焦点\":"); md_quote_n(&w,focus,strlen(focus));
    md_write(&w,",\"発話\":"); md_quote_n(&w,statement,strlen(statement));
    if (advice) {
        md_write(&w,",\"質問\":");
        md_quote_n(&w,ctx->source+advice_start,advice_end-advice_start);
    }
    if (ctx->draft_message) {
        const DraftMessage *message=ctx->draft_message;
        if (!message->source || !message->origin_id || message->begin>=message->end ||
            message->end>message->bytes || message->end-message->begin>MD_TEXT_LIMIT) return MD_ERROR;
        md_write(&w,",\"応答\":");
        md_quote_n(&w,message->source+message->begin,message->end-message->begin);
        md_write(&w,",\"応答原文ID\":");
        md_quote_n(&w,message->origin_id,strlen(message->origin_id));
        md_write(&w,",\"応答原文位置\":");
        dialogue_position(&w,message->begin,message->end);
    }
    if (use_contextual_event) {
        size_t event_bytes=activity_last-activity_first;
        md_write(&w,",\"述語ID\":");
        md_quote_n(&w,contextual_event.predicate_id,strlen(contextual_event.predicate_id));
        md_write(&w,",\"意味役割\":[");
        for (size_t i=0;i<contextual_event.role_count;++i) {
            const MdLanguageEventRole *role=&contextual_event.roles[i];
            const char *name=md_language_semantic_role_name(role->role);
            if (i) md_write(&w,",");
            md_write(&w,"{\"役割\":");
            md_quote_n(&w,name,strlen(name));
            md_write(&w,",\"値\":");
            md_quote_n(&w,ctx->source+activity_first+role->source.begin,role->source.end-role->source.begin);
            md_write(&w,",\"位置\":");
            dialogue_position(&w,activity_first+role->source.begin,activity_first+role->source.end);
            md_write(&w,"}");
        }
        md_write(&w,"]");
        int reply_focus=discourse_reply_event_focus(&contextual_event,ctx->source+activity_first,event_bytes);
        if (reply_focus>=0) {
            const MdChatSpan span=contextual_event.roles[reply_focus].source;
            md_write(&w,",\"返信焦点\":");
            md_quote_n(&w,ctx->source+activity_first+span.begin,span.end-span.begin);
        }
    } else if (semantic_predicate>=0) {
        md_write(&w,",\"述語ID\":"); md_write_json(&w,semantic_source,semantic_predicate);
        md_write(&w,",\"意味役割\":"); md_write_json(&w,semantic_source,semantic_roles);
        int reply_focus=discourse_reply_focus(semantic_source,semantic_roles);
        if (reply_focus>=0) {
            md_write(&w,",\"返信焦点\":"); md_write_json(&w,semantic_source,reply_focus);
        }
    }
    md_write(&w,negative ? ",\"否定\":true}}" : ",\"否定\":false}}");
    return complete_specialized_block(ctx,details,result,&w,reason,pickup ? "DIALOGUE_EVENT_SELECTED" :
                                      refine ? "DIALOGUE_FOCUS_REFINED" : advice ?
                                      ctx->draft_message ? "DIALOGUE_ADVICE_CONTINUED" : "DIALOGUE_ADVICE_OPENED" :
                                      "DIALOGUE_ACTIVITY_RECORDED");
}

static MdStatus latest_adopted_judgment(const RequestContext *ctx,MdJson *saved,
                                        const MdRecorded **selected,const char **reason)
{
    *selected=NULL;
    *reason=NULL;
    size_t visible=chat_judgment_horizon(ctx,NULL);
    for (size_t i=visible;i;--i) {
        const MdRecorded *entry=&ctx->records[i-1u];
        if (entry->topic_break) break;
        if (entry->cancelled || entry->kind!=MD_SAVE_JUDGMENT) continue;
        const char *wire=presented_judgment_wire(entry);
        if (!wire || !md_json_parse(saved,wire,strlen(wire)) ||
            !header(saved,"判断",entry->id,ctx->scope)) return MD_ERROR;
        int body=field(saved,0,"本体");
        if (str_is(saved,field(saved,body,"理由"),"CONVERSATION_PREMISE_NEGATED")) break;
        if (!entry->active) return MD_OK;
        if (str_is(saved,field(saved,body,"状態"),"回答確定") &&
            str_is(saved,field(saved,body,"採否"),"採用")) {
            *selected=entry;
            return MD_OK;
        }

        /* A held turn may name the confirmed result it was waiting on.
           Follow that exact judgment dependency; never fall through to an
           unrelated older result just because the held turn is unadopted. */
        int dependencies=field(saved,0,"依存");
        if (dependencies<0) return MD_OK;
        if (!kind(saved,dependencies,MD_JSON_ARRAY)) return MD_ERROR;
        const MdRecorded *referenced=NULL;
        for (int item=saved->nodes[dependencies].child;item>=0;item=saved->nodes[item].next) {
            if (!str_is(saved,field(saved,item,"役割"),"判断")) continue;
            int target=field(saved,item,"対象ID");
            if (!nonempty_string(saved,target)) return MD_ERROR;
            const MdRecorded *candidate=record_by_id(ctx->records,ctx->count,saved->nodes[target].text);
            if (!candidate || candidate>=entry || candidate->kind!=MD_SAVE_JUDGMENT ||
                !candidate->active || candidate->cancelled) continue;
            if (referenced && referenced!=candidate) {
                *reason="CONTEXT_SELECTION_AMBIGUOUS";
                return MD_OK;
            }
            referenced=candidate;
        }
        if (referenced) {
            const char *referenced_wire=presented_judgment_wire(referenced);
            if (!referenced_wire || !md_json_parse(saved,referenced_wire,strlen(referenced_wire)) ||
                !header(saved,"判断",referenced->id,ctx->scope)) return MD_ERROR;
            int referenced_body=field(saved,0,"本体");
            if (referenced->active && str_is(saved,field(saved,referenced_body,"状態"),"回答確定") &&
                str_is(saved,field(saved,referenced_body,"採否"),"採用")) *selected=referenced;
        }
        return MD_OK;
    }
    return MD_OK;
}

typedef struct { int node; size_t matches; } ContextResultArray;

static void find_context_result_arrays(const MdJson *j,int node,unsigned depth,ContextResultArray *found)
{
    if (node<0 || depth>MD_JSON_WIDE_DEPTH_LIMIT || found->matches>1u) return;
    const MdJsonNode *value=&j->nodes[node];
    if (value->kind==MD_JSON_ARRAY) {
        if (!found->matches) found->node=node;
        ++found->matches;
        return;
    }
    if (value->kind!=MD_JSON_OBJECT) return;
    for (int child=value->child;child>=0;child=j->nodes[child].next)
        find_context_result_arrays(j,child,depth+1u,found);
}

static MdStatus evaluate_context_result_selection(const RequestContext *ctx,const MdJson *j,int op,
                                                  DecisionDetails *details,MdMathResult *result,
                                                  const char **reason)
{
    MdJson saved;
    const MdRecorded *previous=NULL;
    MdStatus status=latest_adopted_judgment(ctx,&saved,&previous,reason);
    if (status!=MD_OK || *reason) return status;
    if (!previous) { *reason="CONTEXT_SELECTION_NOT_APPLICABLE"; return MD_OK; }
    int number=field(j,op,"番号");
    size_t ordinal=0;
    if (number>=0 && (!nonnegative_index(j,number,MD_MAX_TURNS,&ordinal) || !ordinal)) return MD_REJECTED;
    int body=field(&saved,0,"本体"), blocks=field(&saved,body,"成果ブロック");
    if (!kind(&saved,blocks,MD_JSON_ARRAY)) { *reason="CONTEXT_SELECTION_NOT_APPLICABLE"; return MD_OK; }
    ContextResultArray arrays={.node=-1};
    for (int block=saved.nodes[blocks].child;block>=0 && arrays.matches<2u;block=saved.nodes[block].next) {
        int value=field(&saved,block,"値");
        find_context_result_arrays(&saved,value,0u,&arrays);
    }
    if (!arrays.matches) { *reason="CONTEXT_SELECTION_NOT_APPLICABLE"; return MD_OK; }
    if (arrays.matches>1u) { *reason="CONTEXT_SELECTION_AMBIGUOUS"; return MD_OK; }
    size_t count=children(&saved,arrays.node);
    if (!count) { *reason="CONTEXT_SELECTION_EMPTY"; return MD_OK; }
    if (ordinal>count) { *reason="CONTEXT_SELECTION_ITEM_NOT_FOUND"; return MD_OK; }
    if (!ordinal && count!=1u) {
        if (ctx->input_profile->unnumbered_contextual_extraction) {
            *reason="CONTEXT_SELECTION_NOT_APPLICABLE";
            return MD_OK;
        }
        *reason="CONTEXT_SELECTION_ITEM_REQUIRED";
        return MD_OK;
    }
    use_judgment(details,previous->id);
    int item=saved.nodes[arrays.node].child;
    for (size_t i=1u;i<(ordinal ? ordinal : 1u);++i) item=saved.nodes[item].next;
    MdWriter w={details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"選択元判断\":");
    md_quote_n(&w,previous->id,strlen(previous->id));
    if (ordinal) {
        char number_text[32];
        int length=snprintf(number_text,sizeof number_text,"%zu",ordinal);
        if (length<1 || (size_t)length>=sizeof number_text) { *reason="SPECIALIZED_RESOURCE_LIMIT"; return MD_OK; }
        md_write(&w,",\"番号\":");
        md_write(&w,number_text);
    }
    md_write(&w,",\"項目\":");
    md_write_json(&w,&saved,item);
    md_write(&w,"}}");
    if (!w.ok) { *reason="SPECIALIZED_RESOURCE_LIMIT"; return MD_OK; }
    return complete_specialized_block(ctx,details,result,&w,reason,"CONTEXT_RESULT_ITEM_SELECTED");
}

static MdStatus complete_science_result(const RequestContext *ctx,const ChatSource *source,
                                        DecisionDetails *details,MdMathResult *result,
                                        const char **reason,const char *item)
{
    result->adopted=false;
    MdWriter w={details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"結果\":");
    md_write(&w,result->value);
    if (item) {
        md_write(&w,",\"結果項目\":");
        md_quote_n(&w,item,strlen(item));
    }
    if (result->evidence[0] && strcmp(result->evidence,"[]")) {
        md_write(&w,",\"検算\":");
        md_write(&w,result->evidence);
    }
    md_write(&w,",\"根拠\":");
    write_specialized_origin(&w,source,source->begin,source->end);
    md_write(&w,"}}");
    return complete_specialized_block(ctx,details,result,&w,reason,result->reason);
}

static MdScienceObservations science_observations(unsigned c70_revision)
{
    if (c70_revision>=123u) return MD_SCIENCE_OBSERVATIONS_GROUPED_BINARY;
    if (c70_revision>=122u) return MD_SCIENCE_OBSERVATIONS_QUANTITIES;
    if (c70_revision>=118u) return MD_SCIENCE_OBSERVATIONS_LINKED;
    return MD_SCIENCE_OBSERVATIONS_BASIC;
}

static MdScienceInputProfile science_input_profile(unsigned c70_revision)
{
    if (c70_revision>=130u) return MD_SCIENCE_INPUT_CONTEXTUAL;
    if (c70_revision>=129u) return MD_SCIENCE_INPUT_COMPOSITIONAL;
    if (c70_revision>=128u) return MD_SCIENCE_INPUT_SHARED_WH;
    if (c70_revision>=127u) return MD_SCIENCE_INPUT_SHARED_DIRECTIVE;
    if (c70_revision>=125u) return MD_SCIENCE_INPUT_UNIQUE;
    return MD_SCIENCE_INPUT_LEGACY;
}

static MdStatus evaluate_science_choice_source(const RequestContext *ctx,const ChatSource *source,
                                               DecisionDetails *details,MdMathResult *result,
                                               const char **reason,bool *solved)
{
    if (solved) *solved=false;
    MdStatus status=md_science_choice(ctx->knowledge,source->text+source->begin,
                                     source->end-source->begin,
                                     ctx->input_profile->surface.c70_revision >= 10,
                                     ctx->input_profile->surface.c70_revision >= 48,
                                     science_observations(ctx->input_profile->surface.c70_revision),
                                     science_input_profile(ctx->input_profile->surface.c70_revision),result);
    if (status==MD_REJECTED) {
        *reason="ANALYSIS_INPUT_INVALID";
        return MD_OK;
    }
    if (status!=MD_OK) return status;
    *reason=result->reason;
    if (!result->adopted) return MD_OK;
    details->language_partial=(ctx->input_profile->surface.c70_revision >= 48) &&
                              !strcmp(result->reason,"SCIENCE_CHOICE_CONDITIONAL");
    status=complete_science_result(ctx,source,details,result,reason,NULL);
    if (status==MD_OK && solved) *solved=result->adopted;
    return status;
}

static MdStatus evaluate_specialized_science(const RequestContext *ctx, const MdJson *j, int op,
                                              DecisionDetails *details, MdMathResult *result,
                                              const char **reason)
{
    static const struct { const char *name; MdScienceOperation operation; } modes[] = {
        {"複素行列判定",MD_SCIENCE_MATRIX_CLASSIFY},
        {"密度行列の変換保存",MD_SCIENCE_DENSITY_SIMILARITY},
        {"量子期待値",MD_SCIENCE_QUANTUM_EXPECTATION},
        {"量子射影確率",MD_SCIENCE_PROJECTIVE_PROBABILITY},
        {"固有空間確率",MD_SCIENCE_SPECTRAL_PROBABILITY}
    };
    int name = field(j,op,"演算"), reference = field(j,op,"参照");
    int item=field(j,op,"結果項目");
    if (!object_size(j,op,item>=0 ? 3u : 2u) || !kind(j,reference,MD_JSON_OBJECT) ||
        (item>=0 && !nonempty_string(j,item))) return MD_REJECTED;
    size_t mode = 0;
    while (mode < sizeof modes/sizeof *modes && !str_is(j,name,modes[mode].name)) ++mode;
    bool model = str_is(j,name,"科学モデル計算");
    bool choice = (ctx->input_profile->surface.c70_revision >= 9) && str_is(j,name,"科学選択判定");
    if (!(ctx->input_profile->surface.c70_revision >= 3) || (!model && !choice && mode == sizeof modes/sizeof *modes)) return MD_REJECTED;
    ChatSource source = {0};
    if (choice) {
        MdStatus status=chat_source(ctx,j,reference,&source,details,reason);
        if (status!=MD_OK || !source.text) return status;
        return evaluate_science_choice_source(ctx,&source,details,result,reason,NULL);
    }
    MdJson data;
    int root=0;
    MdStatus status=analysis_json_source(ctx,j,reference,details,&source,&data,&root,NULL,reason);
    if (status!=MD_OK || !source.text) return status;
    status = model ? md_science_model(ctx->knowledge,&data,root,
                                     science_observations(ctx->input_profile->surface.c70_revision),result) :
                     md_science_evaluate(&data,root,modes[mode].operation,result);
    if (status == MD_REJECTED) {
        *reason = "ANALYSIS_INPUT_INVALID";
        return MD_OK;
    }
    if (status != MD_OK) return status;
    *reason = result->reason;
    if (!result->adopted) return MD_OK;
    if (item>=0) {
        size_t result_length=strlen(result->value);
        if (!md_json_parse_document(&data,result->value,result_length,NULL)) return MD_ERROR;
        if (field(&data,0,j->nodes[item].text)<0) return MD_OK;
    }
    details->language_partial=(ctx->input_profile->surface.c70_revision >= 48) && !strcmp(result->reason,"SCIENCE_CHOICE_CONDITIONAL");
    return complete_science_result(ctx,&source,details,result,reason,
                                   item>=0 ? j->nodes[item].text : NULL);
}

static MdStatus generate_function_expression(const RequestContext *ctx, const MdJson *j, int op,
                                              const ChatSource *expression, MdCodeResult *code)
{
    MdChatSpan inputs[2];
    size_t count;
    if (!(ctx->input_profile->surface.c70_revision >= 3) || !expression->literal ||
        !specialized_inputs(ctx,j,op,inputs,&count) || count != 1u ||
        inputs[0].begin == inputs[0].end) return MD_REJECTED;
    char generated[MD_TEXT_LIMIT+33u];
    int n = snprintf(generated,sizeof generated,"def %.*s:\n    return %.*s\n",
                     (int)(inputs[0].end-inputs[0].begin),ctx->source+inputs[0].begin,
                     (int)(expression->end-expression->begin),expression->text+expression->begin);
    if (n <= 0 || (size_t)n >= sizeof generated) return MD_ERROR;
    MdStatus status = md_code_run_version(generated,(size_t)n,NULL,-1,MD_CODE_INSPECT,3u,code);
    if (status != MD_OK || !code->adopted) return status;
    memcpy(code->evidence,code->value,strlen(code->value)+1u);
    MdWriter w = {code->value,0,sizeof code->value,true};
    md_write(&w,"{\"コード\":");
    md_quote_n(&w,generated,(size_t)n);
    md_write(&w,",\"検算\":\"未実施\"}");
    code->adopted = w.ok;
    code->reason = w.ok ? "CODE_GENERATED" : "CODE_RESOURCE_LIMIT";
    return MD_OK;
}

static bool write_check_integer(MdWriter *w, const char *token, size_t length)
{
    char canonical[192], term[256];
    if (!md_surface_number_text(token,length,canonical) ||
        !md_math_amount_from_text(canonical,strlen(canonical),term)) return false;
    MdJson number;
    if (!md_json_parse(&number,term,strlen(term)) ||
        !str_is(&number,field(&number,0,"種別"),"整数")) return false;
    int value = field(&number,0,"値");
    if (!nonempty_string(&number,value)) return false;
    md_write(w,number.nodes[value].text);
    return w->ok;
}

static size_t argument_separator(const char *p, const char *end)
{
    if (p < end && *p == ',') return 1u;
    if ((size_t)(end-p) >= sizeof "、"-1u && !memcmp(p,"、",sizeof "、"-1u))
        return sizeof "、"-1u;
    return 0;
}

static bool inline_function_check(const RequestContext *ctx, const MdJson *j, int op,
                                  ChatSource *source, MdJson *options)
{
    MdChatSpan spans[2];
    size_t count;
    if (!specialized_inputs(ctx,j,op,spans,&count) || count != 2u) return false;
    const char *at = ctx->source+spans[0].begin, *end = ctx->source+spans[0].end;
    char data[MD_TEXT_LIMIT+256u];
    MdWriter w = {data,0,sizeof data,true};
    md_write(&w,"{\"試験\":[{\"引数\":{");
    bool first = true;
    while (at < end) {
        const char *split = at;
        while (split < end && *split != '=' && !argument_separator(split,end)) ++split;
        if (split == end || *split != '=') return false;
        const char *key = at, *key_end = split;
        while (key < key_end && (*key == ' ' || *key == '\t')) ++key;
        while (key_end > key && (key_end[-1] == ' ' || key_end[-1] == '\t')) --key_end;
        if (key == key_end) return false;
        at = split+1u;
        while (split+1u < end && !argument_separator(split+1u,end)) ++split;
        const char *last = split+1u;
        if (!first) md_write(&w,",");
        md_quote_n(&w,key,(size_t)(key_end-key));
        md_write(&w,":");
        if (!write_check_integer(&w,at,(size_t)(last-at))) return false;
        first = false;
        if (last == end) break;
        at = last+argument_separator(last,end);
        if (at == end) return false;
    }
    md_write(&w,"},\"期待値\":");
    if (first || !write_check_integer(&w,ctx->source+spans[1].begin,spans[1].end-spans[1].begin))
        return false;
    md_write(&w,"}]}");
    if (!w.ok || !md_json_parse(options,data,w.len)) return false;
    *source = (ChatSource){.text=ctx->source,.id=ctx->oid,.length=ctx->source_len,
                          .begin=spans[0].begin,.end=spans[1].end,.literal=true};
    return true;
}

static MdStatus evaluate_specialized_code(const RequestContext *ctx, const MdJson *j, int op,
                                          DecisionDetails *details, MdMathResult *result,
                                          const char **reason)
{
    int name = field(j,op,"演算"), ref = field(j,op,"参照"), options = field(j,op,"比較参照");
    MdCodeOperation mode = str_is(j,name,"関数読取") ? MD_CODE_INSPECT :
                           str_is(j,name,"関数評価") ? MD_CODE_EVALUATE :
                           str_is(j,name,"関数生成") ? MD_CODE_GENERATE : MD_CODE_VERIFY;
    bool repair = str_is(j,name,"関数修正");
    if (repair && !(ctx->input_profile->surface.c70_revision >= 6)) return MD_REJECTED;
    if (repair) mode=MD_CODE_REPAIR;
    bool generate = mode == MD_CODE_GENERATE;
    bool expression = generate && field(j,op,"入力位置列") >= 0;
    bool check = (ctx->input_profile->surface.c70_revision >= 3) && mode == MD_CODE_VERIFY && field(j,op,"入力位置列") >= 0;
    bool has_options = mode != MD_CODE_INSPECT && !generate && !repair;
    if (!object_size(j,op,has_options || expression ? 3u : 2u) || !kind(j,ref,MD_JSON_OBJECT) ||
        (has_options && !check && !kind(j,options,MD_JSON_OBJECT))) return MD_REJECTED;
    ChatSource source = {.prefer_code=!generate}, input = {0};
    MdStatus status = chat_source(ctx,j,ref,&source,details,reason);
    if (status != MD_OK || !source.text) return status;
    MdJson data;
    if (check) {
        if (!inline_function_check(ctx,j,op,&input,&data)) {
            *reason = "CODE_ARGUMENTS_INVALID";
            return MD_OK;
        }
        details->document_id = source.literal || source.derived ? NULL : source.id;
    } else if (has_options) {
        status = chat_source(ctx,j,options,&input,details,reason);
        if (status != MD_OK || !input.text) return status;
        details->document_id = source.literal || source.derived ? NULL : source.id;
        details->other_document = input.literal ? NULL : input.id;
        if (!md_json_parse_document(&data,input.text+input.begin,input.end-input.begin,NULL)) {
            *reason = "CODE_ARGUMENTS_INVALID";
            return MD_OK;
        }
    }
    if ((generate || repair) && !expression &&
        !md_json_parse_document(&data,source.text+source.begin,source.end-source.begin,NULL)) {
        *reason = "CODE_ARGUMENTS_INVALID";
        return MD_OK;
    }
    MdCodeResult code = {0};
    status = expression ? generate_function_expression(ctx,j,op,&source,&code) :
             md_code_run_version(generate ? NULL : source.text+source.begin,
                                 generate ? 0u : source.end-source.begin,
                                 has_options || generate || repair ? &data : NULL,
                                 has_options || generate || repair ? 0 : -1,mode,(ctx->input_profile->surface.c70_revision >= 3) ? 3u : 2u,&code);
    if (status != MD_OK) return status;
    *reason = code.reason;
    if (!code.adopted) return MD_OK;
    MdWriter w = {details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"結果\":");
    md_write(&w,code.value);
    if (code.evidence[0]) {
        md_write(&w,",\"検算\":");
        md_write(&w,code.evidence);
    }
    md_write(&w,",\"原文\":[");
    write_specialized_origin(&w,&source,source.begin,source.end);
    if (has_options) {
        md_write(&w,",");
        write_specialized_origin(&w,&input,input.begin,input.end);
    }
    md_write(&w,"]}}");
    return complete_specialized_block(ctx,details,result,&w,reason,code.reason);
}

static bool read_artifact(const MdJson *j,int asset,MdArtifactFormat *format,
                          void *output,size_t *size)
{
    int type = field(j,asset,"形式"), encoded = field(j,asset,"Base64");
    int digest = field(j,asset,"SHA256");
    size_t bytes;
    if (!object_size(j,asset,4) || !nonempty_string(j,type) ||
        !nonempty_string(j,encoded) || !nonempty_string(j,digest) ||
        !nonnegative_index(j,field(j,asset,"バイト数"),MD_ARTIFACT_LIMIT,&bytes))
        return false;
    *format = md_artifact_format(j->nodes[type].text);
    char hash[65];
    return *format != MD_ARTIFACT_TEXT &&
           md_artifact_decode(j->nodes[encoded].text,j->nodes[encoded].text_len,
                              output,MD_ARTIFACT_LIMIT,size) &&
           bytes == *size && md_artifact_valid(*format,output,*size) &&
           md_artifact_sha256(output,*size,hash) && str_is(j,digest,hash);
}

static int result_artifact(const MdJson *j,int blocks);

static MdStatus artifact_source(const RequestContext *ctx,const MdJson *j,int ref,
                                ChatSource *source,DecisionDetails *details,MdJson *envelope,
                                const MdJson **material,int *asset,const char **reason)
{
    *asset = -1;
    if (!str_is(j,field(j,ref,"種別"),"判断")) {
        MdStatus status = chat_source(ctx,j,ref,source,details,reason);
        if (status != MD_OK || !source->text) return status;
        if (source->attached_text) { *reason="ARTIFACT_SOURCE_UNAVAILABLE"; return MD_OK; }
        if (md_json_parse(envelope,source->text+source->begin,source->end-source->begin)) {
            *asset = 0;
            *material = envelope;
        } else *reason = "ARTIFACT_SOURCE_UNAVAILABLE";
        return MD_OK;
    }
    int id = field(j,ref,"識別");
    const char *wanted = identifier_node(j,id);
    if (!object_size(j,ref,id < 0 ? 1u : 2u) || (id >= 0 && !wanted)) return MD_REJECTED;
    wanted = chat_recheck_target(ctx,wanted,details);
    (void)preserve_chat_dependency(ctx,wanted,details);
    const MdRecorded *selected = local_chat_result(ctx,wanted) ? latest_judgment(ctx,wanted) :
                                                                    explanation_record(ctx,wanted);
    *reason = "ARTIFACT_SOURCE_UNAVAILABLE";
    if (!selected || selected->cancelled) return MD_OK;
    const char *wire = md_record_wire(selected);
    if (!wire || !md_json_parse(&source->saved,wire,strlen(wire)) ||
        !header(&source->saved,"判断",selected->id,ctx->scope)) return MD_ERROR;
    const MdJson *saved = &source->saved;
    int leaf = explanation_leaf(ctx,saved,wanted,details);
    if (leaf < 0) return MD_OK;
    int body = field(saved,leaf,"本体");
    if (!str_is(saved,field(saved,body,"状態"),"回答確定") ||
        !str_is(saved,field(saved,body,"採否"),"採用")) return MD_OK;
    int blocks = field(saved,body,"成果ブロック");
    *asset = result_artifact(saved,blocks);
    if (*asset < 0) {
        if ((ctx->input_profile->surface.c70_revision >= 10) && leaf==0 && selected->binary) source->retained_binary=selected;
        if (ctx->csv_views && leaf==0) source->result_owner=selected;
        return MD_OK;
    }
    for (int b=saved->nodes[blocks].child; b >= 0; b=saved->nodes[b].next) {
        int value = field(saved,b,"値");
        if (field(saved,value,"成果資材") == *asset) {
            source->origin_block = value;
            break;
        }
    }
    source->id = identifier_node(saved,field(saved,leaf,"識別"));
    if (!source->id) return MD_ERROR;
    source->derived = true;
    use_judgment(details,source->id);
    *material = saved;
    *reason = NULL;
    return MD_OK;
}

static bool retained_csv_source(const MdRecorded *record,const MdJson *saved,ChatSource *source)
{
    int body=field(saved,0,"本体"), blocks=field(saved,body,"成果ブロック");
    if (!str_is(saved,field(saved,body,"理由"),"WASM_OBSERVATION_READY") ||
        !kind(saved,blocks,MD_JSON_ARRAY) || children(saved,blocks)!=1u) return false;
    int value=field(saved,saved->nodes[blocks].child,"値");
    int proof=field(saved,value,"記録出力"), name=field(saved,proof,"名称");
    size_t bytes;
    char digest[65];
    if (!str_is(saved,field(saved,value,"実行状態"),"正常終了") || !nonempty_string(saved,name) ||
        !md_document_csv_name(saved->nodes[name].text) ||
        !nonnegative_index(saved,field(saved,proof,"バイト数"),MD_BINARY_DOCUMENT_LIMIT,&bytes) ||
        !bytes || bytes!=record->binary_size || memchr(record->binary,0,bytes) ||
        !md_utf8_valid(record->binary,bytes) || !md_artifact_sha256(record->binary,bytes,digest) ||
        !str_is(saved,field(saved,proof,"SHA256"),digest)) return false;
    source->text=record->binary;
    source->length=source->end=bytes;
    source->id=record->id;
    source->derived=true;
    return true;
}

static bool csv_result_digest(const MdJsonNode *data,const char *digest)
{
    char actual[65];
    return data->kind==MD_JSON_STRING && data->text_len &&
           !memchr(data->text,0,data->text_len) &&
           md_artifact_sha256(data->text,data->text_len,actual) && !strcmp(actual,digest);
}

static bool archived_csv_view(ArchivedCsvViews *views,const MdRecorded *owner,const MdJson *saved,
                              int descriptor,const char *digest,ChatSource *source)
{
    for (size_t i=0;i<views->count;++i) {
        const ArchivedCsvView *view=&views->rows[i];
        if (view->owner!=owner) continue;
        source->text=view->text;
        source->length=view->bytes;
        return true;
    }
    if (views->count==sizeof views->rows/sizeof views->rows[0]) return false;
    MdJsonStorage storage={0};
    int report=open_table_report(owner,saved,descriptor,"JSON表CSV化",false,&storage);
    int data=report<0 ? -1 : diff_storage_field(&storage,report,"CSV");
    bool valid=data>=0 && csv_result_digest(&storage.nodes[data],digest) &&
               diff_storage_value(&storage,diff_storage_field(&storage,report,"出力SHA256"),MD_JSON_STRING,digest);
    if (valid) {
        const MdJsonNode *node=&storage.nodes[data];
        views->rows[views->count++]=(ArchivedCsvView){owner,node->text,storage.arena,node->text_len};
        source->text=node->text;
        source->length=node->text_len;
    } else free(storage.arena);
    free(storage.nodes);
    return valid;
}

static MdStatus converted_csv_source(ArchivedCsvViews *views,ChatSource *source,
                                     DecisionDetails *details,const char **reason)
{
    const MdRecorded *owner=source->result_owner;
    const MdJson *saved=&source->saved;
    if (!owner->active) { *reason="CHAT_TARGET_PARTIAL"; return MD_OK; }
    int body=field(saved,0,"本体"), value=-1;
    int descriptor=report_descriptor(saved,body,&value,"json-table-csv-conversion.jsonl");
    int digest=field(saved,value,"出力SHA256"), csv=field(saved,value,"CSV");
    if (!str_is(saved,field(saved,value,"処理"),"JSON表CSV化") ||
        !nonempty_string(saved,digest) || saved->nodes[digest].text_len!=64u) return MD_ERROR;
    const char *sha=saved->nodes[digest].text;
    if (field(saved,value,"記録出力")>=0) {
        if (csv>=0 || !archived_csv_view(views,owner,saved,descriptor,sha,source)) return MD_ERROR;
    } else {
        if (csv<0 || !csv_result_digest(&saved->nodes[csv],sha)) return MD_ERROR;
        source->text=saved->nodes[csv].text;
        source->length=saved->nodes[csv].text_len;
    }
    source->id=owner->id;
    source->end=source->length;
    source->derived=true;
    use_judgment(details,owner->id);
    *reason=NULL;
    return MD_OK;
}

static MdStatus csv_source(const RequestContext *ctx,const MdJson *j,int reference,
                            ChatSource *source,DecisionDetails *details,char raw[MD_ARTIFACT_LIMIT+1u],
                            const char **reason)
{
    if ((ctx->input_profile->surface.c70_revision >= 4) && str_is(j,field(j,reference,"種別"),"判断")) {
        MdJson envelope;
        const MdJson *material = NULL;
        int asset = -1;
        MdStatus status = artifact_source(ctx,j,reference,source,details,&envelope,&material,&asset,reason);
        if (status != MD_OK) return status;
        if (source->result_owner && str_is(&source->saved,
            field(&source->saved,field(&source->saved,0,"本体"),"理由"),"JSON_TABLE_CONVERTED_TO_CSV"))
            return converted_csv_source(ctx->csv_views,source,details,reason);
        if (source->retained_binary && retained_csv_source(source->retained_binary,&source->saved,source)) {
            use_judgment(details,source->id);
            *reason=NULL;
            return MD_OK;
        }
        if (asset >= 0 && str_is(material,field(material,asset,"形式"),"CSV")) {
            MdArtifactFormat format;
            if (!read_artifact(material,asset,&format,raw,&source->length)) return MD_ERROR;
            raw[source->length] = '\0';
            source->text = raw;
            source->end = source->length;
            *reason = NULL;
            return MD_OK;
        }
        *source = (ChatSource){0};
        *reason = NULL;
    }
    return chat_source(ctx,j,reference,source,details,reason);
}

static void write_artifact_origin(MdWriter *w,const ChatSource *source)
{
    if (source->text) {
        write_specialized_origin(w,source,source->begin,source->end);
    } else {
        md_write(w,source->derived ? "{\"判断ID\":" : "{\"資料ID\":");
        md_quote_n(w,source->id,strlen(source->id));
        if (source->citation) {
            md_write(w,",\"出所\":");
            md_quote_n(w,source->citation,strlen(source->citation));
        }
        md_write(w,"}");
    }
}

typedef struct {
    MdJson program, latest;
    int definition, snapshot;
    const char *initial_id, *latest_id;
} GoalHistory;

static bool goal_history(const RequestContext *ctx,GoalHistory *history)
{
    size_t end=chat_judgment_horizon(ctx,NULL);
    for (size_t i=end;i;--i) {
        const MdRecorded *row=&ctx->records[i-1];
        if (row->topic_break) break;
        if (row->kind!=MD_SAVE_JUDGMENT || !row->request_wire) continue;
        MdJson *req=&history->program;
        if (!md_json_parse(req,row->request_wire,strlen(row->request_wire))) return false;
        int op=field(req,field(req,0,"本体"),"操作");
        if (!str_is(req,field(req,op,"演算"),"段階計算")) continue;
        if (row->cancelled) return false;
        const char *wire=md_record_wire(row);
        MdJson judgment;
        if (!wire || !md_json_parse(&judgment,wire,strlen(wire))) return false;
        int reason=field(&judgment,field(&judgment,0,"本体"),"理由");
        int definition=field(req,op,"定義");
        bool valid=kind(&judgment,reason,MD_JSON_STRING) && md_goal_revision_accepted(judgment.nodes[reason].text);
        if (valid && !history->latest_id) {
            if (!md_json_parse(&history->latest,row->request_wire,strlen(row->request_wire))) return false;
            history->snapshot=definition>=0 ? definition : field(req,op,"差替え");
            history->latest_id=row->id;
        }
        if (definition>=0) {
            if (!valid) return false;
            history->initial_id=row->id;
            history->definition=definition;
            return true;
        }
    }
    return false;
}

typedef struct {
    const RequestContext *request;
    DecisionDetails *details;
    const char *documents[MD_GOAL_STEP_LIMIT], *judgments[MD_GOAL_STEP_LIMIT];
} GoalReadContext;

static bool add_goal_dependency(const char **ids,size_t capacity,const char *id)
{
    for (size_t i=0;i<capacity;++i) {
        if (!ids[i]) {ids[i]=id;return true;}
        if (!strcmp(ids[i],id)) return true;
    }
    return false;
}

static bool add_goal_source(DecisionDetails *details,const char *id)
{
    if (!details || !id || !*id) return true;
    for (size_t i=0;i<DOCUMENT_COLLECTION_LIMIT;++i) {
        if (!details->source_ids[i]) {details->source_ids[i]=id;return true;}
        if (!strcmp(details->source_ids[i],id)) return true;
    }
    return false;
}

static MdStatus goal_read_document(GoalReadContext *call,const char *id,const char *pointer,
                                   MdGoalStorage *storage,MdGoalValue *value,MdWriter *evidence,
                                   const char **reason)
{
    const RequestContext *ctx=call->request;
    const MdRecorded *record=NULL;
    MdDocumentView document;
    ChatSource source={0};
    if (ctx->bound_document && ctx->bound_id && ctx->replacement_from && !strcmp(id,ctx->replacement_from))
        id=ctx->bound_id;
    MdStatus status=find_document(ctx,id,&source.saved,&document,&record);
    if (status!=MD_OK) return status;
    if (!record || !record->active || record->cancelled) {
        *reason="GOAL_READ_UNAVAILABLE";return MD_OK;
    }
    if (!add_goal_dependency(call->documents,MD_GOAL_STEP_LIMIT,record->id)) {
        *reason="SPECIALIZED_RESOURCE_LIMIT";return MD_OK;
    }
    if (md_attachment_binary_only(record->attachment_kind)) {
        *reason="GOAL_READ_TYPE_UNAVAILABLE";return MD_OK;
    }
    if (!assign_attached_source(&source,record,&document)) return MD_ERROR;
    MdJsonSpan position={0,source.length},positions[MD_JSON_NODES];
    MdJson json;
    if (md_json_parse_document(&json,source.text,source.length,positions)) {
        int selected;
        if (md_json_pointer(&json,pointer,strlen(pointer),&selected)!=MD_POINTER_OK) {
            *reason="GOAL_READ_UNAVAILABLE";return MD_OK;
        }
        if (!md_goal_read_value(storage,&json,selected,true,value)) {
            *reason="GOAL_READ_TYPE_UNAVAILABLE";return MD_OK;
        }
        position=positions[selected];
    } else if (*pointer) {
        *reason="GOAL_READ_UNAVAILABLE";return MD_OK;
    } else {
        if (source.length>(size_t)MD_RECORD_LIMIT || memchr(source.text,0,source.length)) {
            *reason="GOAL_READ_TYPE_UNAVAILABLE";return MD_OK;
        }
        if (!md_goal_value_set(storage,value,MD_GOAL_TEXT,source.text,source.length)) {
            *reason="SPECIALIZED_RESOURCE_LIMIT";return MD_OK;
        }
    }
    write_specialized_origin(evidence,&source,position.begin,position.end);
    return MD_OK;
}

static MdStatus goal_read_judgment(GoalReadContext *call,const char *id,const char *pointer,
                                   MdGoalStorage *storage,MdGoalValue *value,MdWriter *evidence,
                                   const char **reason)
{
    const RequestContext *ctx=call->request;
    if (!ctx->bound_document && ctx->bound_id && ctx->replacement_from && !strcmp(id,ctx->replacement_from))
        id=ctx->bound_id;
    const MdRecorded *record=latest_judgment(ctx,id);
    if (!record || record->cancelled) {*reason="GOAL_READ_UNAVAILABLE";return MD_OK;}
    if (!add_goal_dependency(call->judgments,MD_GOAL_STEP_LIMIT,record->id)) {
        *reason="SPECIALIZED_RESOURCE_LIMIT";return MD_OK;
    }
    const char *wire=md_record_wire(record);
    MdJson saved;
    if (!wire || !md_json_parse(&saved,wire,strlen(wire)) ||
        !header(&saved,"判断",record->id,ctx->scope)) return MD_ERROR;
    int body=field(&saved,0,"本体");
    if (!str_is(&saved,field(&saved,body,"状態"),"回答確定") ||
        !str_is(&saved,field(&saved,body,"採否"),"採用")) {
        *reason="GOAL_READ_UNAVAILABLE";return MD_OK;
    }
    int selected=field(&saved,body,"成果"), block=judgment_single_block(&saved,body);
    int tag=field(&saved,block,"種別");
    if (str_is(&saved,tag,"文") || str_is(&saved,tag,"引用")) selected=field(&saved,block,"本文");
    else if (str_is(&saved,tag,"値") || str_is(&saved,tag,"JSON")) selected=field(&saved,block,"値");
    int node=selected;
    if (*pointer && selected>=0 &&
        md_json_pointer_at(&saved,selected,pointer,strlen(pointer),&node)!=MD_POINTER_OK) {
        *reason="GOAL_READ_UNAVAILABLE";return MD_OK;
    }
    bool read=md_goal_read_value(storage,&saved,node,true,value);
    if (!read) {*reason="GOAL_READ_TYPE_UNAVAILABLE";return MD_OK;}
    md_write(evidence,"{\"判断ID\":");md_quote_n(evidence,record->id,strlen(record->id));
    md_write(evidence,",\"ポインター\":");md_quote_n(evidence,pointer,strlen(pointer));md_write(evidence,"}");
    return MD_OK;
}

static MdStatus goal_read_record(void *context,MdGoalStorage *storage,MdGoalValueKind source,const char *id,
                                 const char *pointer,MdGoalValue *value,MdWriter *evidence,
                                 const char **reason)
{
    GoalReadContext *call=context;
    return source==MD_GOAL_DOCUMENT ? goal_read_document(call,id,pointer,storage,value,evidence,reason) :
                                      goal_read_judgment(call,id,pointer,storage,value,evidence,reason);
}

static MdStatus goal_execute_capability(void *context,MdGoalStorage *storage,const char *capability_id,
                                       const MdGoalValue *request,MdGoalValue *value,MdWriter *evidence,
                                       const char **reason);

static MdStatus evaluate_goal(const RequestContext *ctx,const MdJson *j,int op,
                              DecisionDetails *details,MdMathResult *result,const char **reason)
{
    int definition=field(j,op,"定義"),update=field(j,op,"差替え");
    if (!(ctx->input_profile->surface.c70_revision >= 8) || !object_size(j,op,2) || !kind(j,definition>=0 ? definition : update,MD_JSON_OBJECT))
        return MD_REJECTED;
    GoalReadContext lookup={.request=ctx,.details=details};
    details->quote[0]='\0';
    MdWriter output={details->quote,0,sizeof details->quote,true};
    MdStatus status;
    if (definition>=0) {
        status=md_goal_evaluate(j,definition,j,definition,NULL,-1,(ctx->input_profile->surface.c70_revision >= 11),
                                goal_read_record,goal_execute_capability,&lookup,result,&output);
    } else {
        GoalHistory *history=calloc(1,sizeof *history);
        if (!history) return MD_ERROR;
        if (!goal_history(ctx,history)) {
            free(history);
            *reason="GOAL_PRIOR_REQUIRED";
            return MD_OK;
        }
        use_judgment(details,history->initial_id);
        use_judgment(details,history->latest_id);
        status=md_goal_evaluate(&history->program,history->definition,j,update,
                                &history->latest,history->snapshot,(ctx->input_profile->surface.c70_revision >= 11),
                                goal_read_record,goal_execute_capability,&lookup,result,&output);
        free(history);
    }
    if (status!=MD_OK) return status;
    *reason=result->reason;
    details->goal=result;
    if (strcmp(result->reason,"GOAL_INPUT_UNCHANGED")) {
        for (size_t i=0;i<MD_GOAL_STEP_LIMIT;++i) {
            if (lookup.documents[i] && !add_goal_source(details,lookup.documents[i])) {
                result->adopted=false;result->reason="SPECIALIZED_RESOURCE_LIMIT";
                *reason=result->reason;return MD_OK;
            }
            details->goal_judgments[i]=lookup.judgments[i];
        }
    }
    if (!result->adopted) return MD_OK;
    return MD_OK;
}

static MdStatus attached_option_update(const RequestContext *ctx,const MdJson *j,int ref,int inputs,
                                       const MdJson *base,int definition,DecisionDetails *details,ChatSource *source,
                                       MdBoundFieldObservation *facts,
                                       MdJson *changes,const char **reason)
{
    int id=field(j,ref,"識別");
    if (!str_is(j,field(j,ref,"種別"),"資料") || !object_size(j,ref,id>=0 ? 2u : 1u) ||
        !kind(j,inputs,MD_JSON_ARRAY) || children(j,inputs)!=2u) return MD_REJECTED;
    char names[2][97];
    int at=j->nodes[inputs].child;
    for (size_t i=0;i<2u;++i,at=j->nodes[at].next) {
        size_t start,end;
        if (!span_value(j,at,ctx->source,ctx->source_len,&start,&end) || start<ctx->begin || end>ctx->end ||
            start==end || end-start>=sizeof names[i]) return MD_REJECTED;
        memcpy(names[i],ctx->source+start,end-start);names[i][end-start]='\0';
    }
    if (id<0) {
        const MdRecorded *records[DOCUMENT_COLLECTION_LIMIT];
        size_t count=0;
        MdStatus status=attached_records(ctx,false,records,&count,reason);
        if (status!=MD_OK || *reason) return status;
        if (count!=1u) { *reason=count ? "DECISION_ATTACHMENT_AMBIGUOUS" : "DOCUMENT_NOT_AVAILABLE"; return MD_OK; }
        if (!read_attached_source(ctx,records[0],source)) return MD_ERROR;
        details->document_id=source->id;
    } else {
        MdStatus status=chat_source(ctx,j,ref,source,details,reason);
        if (status!=MD_OK || !source->text) return status;
    }
    const MdJson *record=&source->saved;
    int body=field(record,0,"本体");
    MdDocumentView view;
    if (!str_is(record,field(record,body,"情報源区分"),"資料入力") || !md_document_read(record,&view)) {
        *reason="DECISION_ATTACHMENT_FORMAT";return MD_OK;
    }
    int form=field(record,view.projection,"形式");
    bool table=view.csv || str_is(record,form,"XLSX");
    bool bound=table ? md_document_bound_csv_field(source->text,source->length,names[0],names[1],facts) :
                       md_document_bound_field(source->text,source->length,names[0],names[1],facts);
    if (!bound)
        *reason="DECISION_ATTACHMENT_CANDIDATE";
    else if (facts->limited) *reason="OPTION_DECISION_RESOURCE_LIMIT";
    else if (facts->gap) *reason="DECISION_ATTACHMENT_SCOPE";
    else {
        char wire[2048];
        MdWriter update={wire,0,sizeof wire,true};
        *reason=md_decision_attached_update(ctx->knowledge,base,definition,names[0],names[1],source->text,facts,&update);
        if (!*reason && !md_json_parse(changes,wire,update.len)) return MD_ERROR;
    }
    return MD_OK;
}

static MdStatus evaluate_specialized_decision(const RequestContext *ctx,const MdJson *j,int op,
                                               DecisionDetails *details,MdMathResult *result,
                                               const char **reason)
{
    int definition = field(j,op,"定義"), update = field(j,op,"差替え"), ref = field(j,op,"参照");
    int attachment=field(j,op,"資料差替え");
    int name = field(j,op,"演算");
    MdDecisionOperation operation = str_is(j,name,"工程計画") ? MD_DECISION_WORK_PLAN : MD_DECISION_OPTIONS;
    MdJson retained;
    const MdJson *base = j;
    ChatSource source = {0};
    MdBoundFieldObservation attached_facts={0};
    if (!(ctx->input_profile->surface.c70_revision >= 4)) return MD_REJECTED;
    bool from_attachment=attachment>=0;
    if (from_attachment && (!(ctx->input_profile->surface.c70_revision >= 10) || operation!=MD_DECISION_OPTIONS || definition>=0 || update>=0 ||
                            !object_size(j,op,3u) || !kind(j,ref,MD_JSON_OBJECT))) return MD_REJECTED;
    if (kind(j,definition,MD_JSON_OBJECT) && object_size(j,op,2)) {
        /* Definition supplied directly through the structured request. */
    } else if (from_attachment || (kind(j,update,MD_JSON_OBJECT) && object_size(j,op,ref < 0 ? 2u : 3u))) {
        int id = from_attachment ? -1 : field(j,ref,"識別");
        const char *wanted = identifier_node(j,id);
        if (!from_attachment && ref >= 0 && (!object_size(j,ref,id < 0 ? 1u : 2u) ||
            !str_is(j,field(j,ref,"種別"),"判断") || (id >= 0 && !wanted))) return MD_REJECTED;
        wanted = chat_recheck_target(ctx,wanted,details);
        (void)preserve_chat_dependency(ctx,wanted,details);
        const MdRecorded *prior = wanted ? latest_judgment(ctx,wanted) :
                                           latest_typed_result(ctx,NULL,j->nodes[name].text);
        if (!prior || prior->cancelled) { *reason = "DECISION_RESULT_UNAVAILABLE"; return MD_OK; }
        const char *wire = md_record_wire(prior);
        if (!wire || !md_json_parse(&retained,wire,strlen(wire)) ||
            !header(&retained,"判断",prior->id,ctx->scope)) return MD_ERROR;
        int body = field(&retained,0,"本体"), blocks = field(&retained,body,"成果ブロック");
        int block = kind(&retained,blocks,MD_JSON_ARRAY) ? retained.nodes[blocks].child : -1;
        int data = field(&retained,block,"値");
        int basis = field(&retained,data,"根拠");
        int evidence = kind(&retained,basis,MD_JSON_ARRAY) ? retained.nodes[basis].child : -1;
        definition = field(&retained,evidence,"定義");
        use_judgment(details,prior->id);
        if (!str_is(&retained,field(&retained,data,"処理"),j->nodes[name].text) ||
            !kind(&retained,definition,MD_JSON_OBJECT)) {
            *reason = "DECISION_RESULT_UNAVAILABLE";
            return MD_OK;
        }
        base = &retained;
    } else if (ref >= 0 && object_size(j,op,2)) {
        MdStatus status = chat_source(ctx,j,ref,&source,details,reason);
        if (status != MD_OK || !source.text) return status;
        if (!md_json_parse_document(&retained,source.text+source.begin,source.end-source.begin,NULL)) {
            *reason = "DECISION_INPUT_INVALID";
            return MD_OK;
        }
        base = &retained;
        definition = 0;
    } else return MD_REJECTED;
    MdJson *extracted=NULL;
    if (from_attachment) {
        extracted=malloc(sizeof *extracted);
        if (!extracted) return MD_ERROR;
        const char *hold=NULL;
        MdStatus loaded=attached_option_update(ctx,j,ref,attachment,base,definition,details,&source,
                                              &attached_facts,extracted,&hold);
        if (loaded!=MD_OK || hold) {free(extracted);if (hold) *reason=hold;return loaded;}
    }
    MdStatus status = md_decision_evaluate(ctx->knowledge,base,definition,operation,
                                          from_attachment ? extracted : update >= 0 ? j : NULL,
                                          from_attachment ? 0 : update,result);
    free(extracted);
    if (status != MD_OK) return status;
    *reason = result->reason;
    if (!result->adopted) return MD_OK;
    result->adopted = false;
    MdWriter w = {details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"処理\":");
    md_write_json(&w,j,name);
    md_write(&w,",\"結果\":");
    md_write(&w,result->value);
    md_write(&w,",\"根拠\":");
    md_write(&w,result->evidence);
    if (from_attachment) {
        md_write(&w,",\"資料差替え根拠\":{");
        md_write(&w,"\"原資料\":");
        write_specialized_origin(&w,&source,source.begin,source.end);
        md_write(&w,",\"照合\":[");
        for (size_t i=0;i<attached_facts.count;++i) {
            if (i) md_write(&w,",");
            const MdFieldWitness *candidate=&attached_facts.pairs[i].binding,*value=&attached_facts.pairs[i].value;
            char lines[80];
            snprintf(lines,sizeof lines,"{\"候補行\":%zu,\"項目行\":%zu",candidate->line,value->line);
            md_write(&w,lines);
            write_language_span(&w,"候補照合",(MdChatSpan){candidate->value_begin,candidate->value_end});
            write_language_span(&w,"項目値",(MdChatSpan){value->value_begin,value->value_end});
            md_write(&w,"}");
        }
        md_write(&w,"]}");
    } else if (source.text) {
        md_write(&w,",\"原文\":");
        write_specialized_origin(&w,&source,source.begin,source.end);
    }
    md_write(&w,"}}");
    return complete_specialized_block(ctx,details,result,&w,reason,result->reason);
}

static bool graphics_color(const MdJson *j,int item,uint32_t *rgba)
{
    if (!nonempty_string(j,item) || j->nodes[item].text_len != 9u || j->nodes[item].text[0] != '#')
        return false;
    uint32_t value = 0;
    for (size_t i = 1; i < 9u; ++i) {
        const char c = j->nodes[item].text[i];
        unsigned digit;
        if (c >= '0' && c <= '9') digit = (unsigned)(c-'0');
        else if (c >= 'a' && c <= 'f') digit = 10u+(unsigned)(c-'a');
        else if (c >= 'A' && c <= 'F') digit = 10u+(unsigned)(c-'A');
        else return false;
        value = (value << 4u) | digit;
    }
    *rgba = value;
    return true;
}

static bool graphics_bounds(const MdJson *j,int item,MdGraphicsShape *shape)
{
    return nonnegative_index(j,field(j,item,"x"),MD_GRAPHICS_SIDE_LIMIT,&shape->x) &&
           nonnegative_index(j,field(j,item,"y"),MD_GRAPHICS_SIDE_LIMIT,&shape->y) &&
           nonnegative_index(j,field(j,item,"幅"),MD_GRAPHICS_SIDE_LIMIT,&shape->width) &&
           nonnegative_index(j,field(j,item,"高さ"),MD_GRAPHICS_SIDE_LIMIT,&shape->height) &&
           graphics_color(j,field(j,item,"色"),&shape->rgba);
}

static const MdCsvCell *chart_value_cell(void *context,size_t row,const MdCsvTable **table)
{
    const CsvSelection *selection=context;
    if (!row || row>=selection->index.rows) return NULL;
    const CsvMember *member=&selection->members[row];
    *table=&member->document->table;
    return md_csv_cell(*table,member->row,member->document->value);
}

static const char *language_origin_source(const RequestContext *ctx,const char *id,
                                          MdJson *archive,size_t *length);

static MdStatus chart_original_documents(const RequestContext *ctx,const MdJson *prior,int origins,
                                         CsvSelection *selection,DecisionDetails *details,
                                         char raw[MD_ARTIFACT_LIMIT+1u],const char **reason)
{
    size_t count=children(prior,origins);
    if (!kind(prior,origins,MD_JSON_ARRAY) || !count || count>MD_PURPOSE_DOCUMENTS) return MD_ERROR;
    selection->count=count;
    selection->documents=calloc(count,sizeof *selection->documents);
    if (!selection->documents) return MD_ERROR;
    size_t i=0;
    for (int item=prior->nodes[origins].child;item>=0;item=prior->nodes[item].next,++i) {
        const char *id=identifier_node(prior,field(prior,item,"資料ID"));
        ChatSource *source=&selection->documents[i].source;
        if (!id) return MD_ERROR;
        if (!strncmp(id,"origin-",7u)) {
            source->text=language_origin_source(ctx,id,&source->saved,&source->length);
            source->id=id;
            source->literal=true;
        } else if (!strncmp(id,"judgment-",9u)) {
            if (count!=1u) return MD_ERROR;
            char reference[96];
            MdWriter writer={reference,0,sizeof reference,true};
            md_write(&writer,"{\"種別\":\"判断\",\"識別\":");
            md_quote_n(&writer,id,strlen(id));
            md_write(&writer,"}");
            MdJson ref;
            if (!writer.ok || !md_json_parse(&ref,reference,writer.len)) return MD_ERROR;
            MdStatus status=csv_source(ctx,&ref,0,source,details,raw,reason);
            if (status!=MD_OK) return status;
        } else {
            MdDocumentView view;
            const MdRecorded *record=NULL;
            MdStatus status=find_document(ctx,id,&source->saved,&view,&record);
            if (status!=MD_OK) return status;
            if (record && record->active && !read_attached_source(ctx,record,source)) return MD_ERROR;
        }
        if (!source->text) { *reason="DOCUMENT_NOT_AVAILABLE"; return MD_OK; }
        int range=field(prior,item,"原文位置");
        if (!nonnegative_index(prior,field(prior,range,"開始"),source->length,&source->begin) ||
            !nonnegative_index(prior,field(prior,range,"終了"),source->length,&source->end) ||
            source->begin>=source->end) return MD_ERROR;
    }
    return MD_OK;
}

static MdStatus render_chart(const RequestContext *ctx,const MdJson *j,int ref,int options,
                             const MdJson *prior,int origins,DecisionDetails *details,
                             MdMathResult *result,const char **reason)
{
    int group=field(j,options,"群列"), value=field(j,options,"値列"), title=field(j,options,"題名");
    int mode=field(j,options,"集計"), filter=field(j,options,"絞込");
    int column=field(j,filter,"列"), match=field(j,filter,"値");
    bool values=mode>=0 && str_is(j,mode,"値");
    if (!object_size(j,options,3u+(size_t)(mode>=0)+(size_t)(filter>=0)) ||
        !nonempty_string(j,group) || !nonempty_string(j,value) || !nonempty_string(j,title) ||
        (mode>=0 && !values && !str_is(j,mode,"平均")) ||
        (filter>=0 && (!object_size(j,filter,2u) || !nonempty_string(j,column) ||
                       !kind(j,match,MD_JSON_STRING) ||
                       memchr(j->nodes[match].text,0,j->nodes[match].text_len))))
        return MD_REJECTED;
    bool collection=str_is(j,field(j,ref,"種別"),"添付集合");
    if (collection && !object_size(j,ref,1u)) return MD_REJECTED;
    ChatSource source={0};
    char raw[MD_ARTIFACT_LIMIT+1u];
    MdStatus status=MD_OK;
    if (!prior && !collection) {
        status=csv_source(ctx,j,ref,&source,details,raw,reason);
        if (status!=MD_OK || !source.text) return status;
    }
    CsvSelection selection={0};
    MdGraphicsBytes rendered={0};
    status=prior ? chart_original_documents(ctx,prior,origins,&selection,details,raw,reason) :
                   csv_selection_documents(ctx,&selection,collection?NULL:&source,reason);
    if (status!=MD_OK || *reason || !selection.documents) goto done;
    const CsvName key={j->nodes[group].text,j->nodes[group].text_len};
    const CsvName amount={j->nodes[value].text,j->nodes[value].text_len};
    const CsvName filter_column=filter<0 ? (CsvName){0} : (CsvName){j->nodes[column].text,j->nodes[column].text_len};
    const CsvName filter_value=filter<0 ? (CsvName){0} : (CsvName){j->nodes[match].text,j->nodes[match].text_len};
    status=csv_selection_index(&selection,ctx->csv_text,key,amount,filter_column,filter_value,reason);
    if (status!=MD_OK || *reason) goto done;
    MdGraphicsStatus graphics=md_chart_from_index(&selection.index,0,chart_value_cell,&selection,
                                                  values,j->nodes[title].text,ctx->knowledge,&rendered);
    if (graphics!=MD_GRAPHICS_OK) {
        if (graphics==MD_GRAPHICS_NO_MEMORY) status=MD_ERROR;
        else *reason=graphics==MD_GRAPHICS_LIMIT ? "SPECIALIZED_RESOURCE_LIMIT" : "GRAPHICS_INPUT_INVALID";
        goto done;
    }
    MdWriter w={details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"原文\":");
    csv_selection_origins(&w,&selection,false);
    md_write(&w,",\"図表定義\":");
    md_write_json(&w,j,options);
    if (rendered.length<=MD_ARTIFACT_LIMIT && w.len<MD_WIRE_CAP-2200u-MD_ARTIFACT_ENCODED_CAP) {
        md_write(&w,",\"成果資材\":");
        w.ok=write_result_artifact(&w,MD_ARTIFACT_SVG,rendered.data,rendered.length);
    } else if (!ctx->parts) {
        w.ok=record_binary_output(&w,"chart.svg",rendered.data,rendered.length,ctx->binary_output);
    } else {
        w.ok=false;
    }
    md_write(&w,"}}");
    status=complete_specialized_block(ctx,details,result,&w,reason,"GRAPHICS_ARTIFACT_READY");
    if (result->adopted) csv_selection_dependencies(details,&selection);
done:
    if (status==MD_OK && *reason && !strcmp(*reason,"CSV_FILTER_NO_MATCH"))
        csv_selection_dependencies(details,&selection);
    md_graphics_release(&rendered);
    release_csv_selection(&selection);
    return status;
}

static MdStatus refresh_chart(const RequestContext *ctx,const MdJson *j,int update,
                              DecisionDetails *details,MdMathResult *result,const char **reason)
{
    if (!object_size(j,update,1u) || !kind(j,field(j,update,"絞込"),MD_JSON_OBJECT))
        return MD_REJECTED;
    const char *id=chat_recheck_target(ctx,NULL,details);
    const MdRecorded *prior=id ? latest_judgment(ctx,id) : latest_typed_result(ctx,NULL,"CSV図表");
    if (!prior || prior->cancelled) { *reason="ARTIFACT_SOURCE_UNAVAILABLE"; return MD_OK; }
    MdJson saved;
    const char *wire=md_record_wire(prior);
    if (!wire || !md_json_parse(&saved,wire,strlen(wire)) ||
        !header(&saved,"判断",prior->id,ctx->scope)) return MD_ERROR;
    int body=field(&saved,0,"本体"), blocks=field(&saved,body,"成果ブロック");
    if (!str_is(&saved,field(&saved,body,"理由"),"GRAPHICS_ARTIFACT_READY") ||
        !kind(&saved,blocks,MD_JSON_ARRAY) || children(&saved,blocks)!=1u) {
        *reason="ARTIFACT_SOURCE_UNAVAILABLE";
        return MD_OK;
    }
    int value=field(&saved,saved.nodes[blocks].child,"値");
    int definition=field(&saved,value,"図表定義");
    int origins=field(&saved,value,"原文");
    if (!kind(&saved,definition,MD_JSON_OBJECT) || !kind(&saved,origins,MD_JSON_ARRAY)) {
        *reason="ARTIFACT_SOURCE_UNAVAILABLE";
        return MD_OK;
    }
    char data[MD_WIRE_CAP];
    MdWriter w={data,0,sizeof data,true};
    md_write(&w,"{");
    for (int item=saved.nodes[definition].child;item>=0;item=saved.nodes[item].next) {
        const MdJsonNode *node=&saved.nodes[item];
        if (!strcmp(node->key,"絞込")) continue;
        md_quote_n(&w,node->key,strlen(node->key));
        md_write(&w,":");
        md_write_json(&w,&saved,item);
        md_write(&w,",");
    }
    md_write(&w,"\"絞込\":");
    md_write_json(&w,j,field(j,update,"絞込"));
    md_write(&w,"}");
    MdJson parameters;
    if (!w.ok || !md_json_parse(&parameters,data,w.len)) {
        *reason="SPECIALIZED_RESOURCE_LIMIT";
        return MD_OK;
    }
    use_judgment(details,prior->id);
    return render_chart(ctx,&parameters,-1,0,&saved,origins,details,result,reason);
}

static MdStatus evaluate_graphics(const RequestContext *ctx,const MdJson *j,int op,
                                   DecisionDetails *details,MdMathResult *result,const char **reason)
{
    if (!(ctx->input_profile->surface.c70_revision >= 4)) return MD_REJECTED;
    int options = field(j,op,"定義"), ref = field(j,op,"参照"), name = field(j,op,"演算");
    int update=field(j,op,"差替え");
    if ((ctx->input_profile->surface.c70_revision >= 10) && update>=0 && object_size(j,op,2u) && str_is(j,name,"CSV図表"))
        return refresh_chart(ctx,j,update,details,result,reason);
    if (!object_size(j,op,ref < 0 ? 2u : 3u) || !kind(j,options,MD_JSON_OBJECT)) return MD_REJECTED;
    if ((ctx->input_profile->surface.c70_revision >= 10) && ref>=0 && str_is(j,name,"CSV図表"))
        return render_chart(ctx,j,ref,options,NULL,-1,details,result,reason);
    MdGraphicsStatus graphics;
    MdGraphicsBytes bytes = {0};
    MdArtifactFormat output = MD_ARTIFACT_PNG;
    ChatSource source = {0};
    char csv_raw[MD_ARTIFACT_LIMIT+1u];
    if (str_is(j,name,"画像描画")) {
        int shapes = field(j,options,"図形");
        size_t width, height;
        uint32_t color;
        if (ref >= 0 || !object_size(j,options,4) || !kind(j,shapes,MD_JSON_ARRAY) ||
            children(j,shapes) > MD_GRAPHICS_SHAPE_LIMIT ||
            !nonnegative_index(j,field(j,options,"幅"),MD_GRAPHICS_SIDE_LIMIT,&width) ||
            !nonnegative_index(j,field(j,options,"高さ"),MD_GRAPHICS_SIDE_LIMIT,&height) ||
            !graphics_color(j,field(j,options,"背景"),&color)) return MD_REJECTED;
        MdGraphicsShape figures[MD_GRAPHICS_SHAPE_LIMIT];
        size_t count = 0;
        for (int item=j->nodes[shapes].child; item >= 0; item=j->nodes[item].next) {
            MdGraphicsShape *shape = &figures[count++];
            int type = field(j,item,"種別");
            if (!object_size(j,item,6) || !graphics_bounds(j,item,shape)) return MD_REJECTED;
            if (str_is(j,type,"矩形")) shape->kind = MD_GRAPHICS_RECTANGLE;
            else if (str_is(j,type,"円")) shape->kind = MD_GRAPHICS_CIRCLE;
            else if (str_is(j,type,"三角形")) shape->kind = MD_GRAPHICS_TRIANGLE;
            else return MD_REJECTED;
        }
        graphics = md_graphics_draw(width,height,color,figures,count,&bytes);
    } else {
        if (ref < 0) return MD_REJECTED;
        if (str_is(j,name,"画像塗り替え")) {
            MdGraphicsShape rectangle;
            int asset;
            MdJson envelope;
            const MdJson *material = NULL;
            MdStatus status = artifact_source(ctx,j,ref,&source,details,&envelope,&material,&asset,reason);
            if (status != MD_OK || asset < 0) return status;
            if (!object_size(j,options,5) || !graphics_bounds(j,options,&rectangle)) return MD_REJECTED;
            MdArtifactFormat format;
            unsigned char raw[MD_ARTIFACT_LIMIT];
            size_t size = 0;
            if (!read_artifact(material,asset,&format,raw,&size) ||
                (format != MD_ARTIFACT_PNG && format != MD_ARTIFACT_JPEG)) {
                *reason = "GRAPHICS_INPUT_INVALID";
                return MD_OK;
            }
            graphics = md_graphics_fill_image(raw,size,rectangle.x,rectangle.y,rectangle.width,
                                               rectangle.height,rectangle.rgba,&bytes);
        } else {
            MdStatus status = csv_source(ctx,j,ref,&source,details,csv_raw,reason);
            if (status != MD_OK || !source.text) return status;
            int group = field(j,options,"群列"), value = field(j,options,"値列"), title = field(j,options,"題名");
            if (!object_size(j,options,3) || !nonempty_string(j,group) || !nonempty_string(j,value) ||
                !nonempty_string(j,title)) return MD_REJECTED;
            MdCsvTable table = {0};
            size_t group_col = 0, value_col = 0;
            MdCsvStatus csv = md_csv_parse(source.text,source.length,source.begin,source.end,ctx->csv_text,&table);
            if (csv == MD_CSV_OK)
                csv = md_csv_column(&table,j->nodes[group].text,j->nodes[group].text_len,&group_col);
            if (csv == MD_CSV_OK)
                csv = md_csv_column(&table,j->nodes[value].text,j->nodes[value].text_len,&value_col);
            if (csv != MD_CSV_OK) {
                md_csv_release(&table);
                *reason = csv_extended_failure(csv);
                return MD_OK;
            }
            graphics = md_chart_from_csv(&table,group_col,value_col,j->nodes[title].text,ctx->knowledge,&bytes);
            md_csv_release(&table);
            output = MD_ARTIFACT_SVG;
        }
    }
    if (graphics != MD_GRAPHICS_OK) {
        md_graphics_release(&bytes);
        *reason = graphics == MD_GRAPHICS_LIMIT ? "SPECIALIZED_RESOURCE_LIMIT" :
                  graphics == MD_GRAPHICS_UNSUPPORTED ? "GRAPHICS_FORMAT_UNAVAILABLE" : "GRAPHICS_INPUT_INVALID";
        return graphics == MD_GRAPHICS_NO_MEMORY ? MD_ERROR : MD_OK;
    }
    MdWriter w = {details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"成果資材\":");
    bool written = write_result_artifact(&w,output,bytes.data,bytes.length);
    md_graphics_release(&bytes);
    if (!written) {
        details->quote[0] = '\0';
        *reason = "SPECIALIZED_RESOURCE_LIMIT";
        return MD_OK;
    }
    if (source.id) {
        md_write(&w,",\"原文\":");
        write_artifact_origin(&w,&source);
    }
    md_write(&w,"}}");
    return complete_specialized_block(ctx,details,result,&w,reason,"GRAPHICS_ARTIFACT_READY");
}

static const char *wasm_failure(MdWasmStatus status)
{
    switch (status) {
    case MD_WASM_LIMIT: return "WASM_LIMIT";
    case MD_WASM_UNSUPPORTED: return "WASM_CAPABILITY_DENIED";
    case MD_WASM_TRAP: return "WASM_TRAP";
    case MD_WASM_CSV_INVALID: return "WASM_CSV_INVALID";
    default: return "WASM_MODULE_INVALID";
    }
}

static void write_wasm_stream(MdWriter *w,const MdWasmBytes *stream,bool proof)
{
    size_t shown = stream->length < 768u ? stream->length : 768u;
    if (!shown || (md_utf8_valid((const char *)stream->bytes,shown) && !memchr(stream->bytes,0,shown))) {
        md_write(w,"{\"本文\":");
        md_quote_n(w,shown ? (const char *)stream->bytes : "",shown);
    } else {
        char base64[MD_ARTIFACT_ENCODED_CAP];
        if (!md_artifact_encode(stream->bytes,shown,base64)) { w->ok = false; return; }
        md_write(w,"{\"Base64\":");
        md_quote_n(w,base64,strlen(base64));
    }
    if (shown < stream->length) {
        md_write(w,",\"切取\":true");
        if (proof) {
            char digest[65], size[56];
            int n=snprintf(size,sizeof size,",\"バイト数\":%zu,\"SHA256\":",stream->length);
            if (n<1 || (size_t)n>=sizeof size ||
                !md_artifact_sha256(stream->bytes,stream->length,digest)) w->ok=false;
            else {
                md_write(w,size);
                md_quote_n(w,digest,64u);
            }
        }
    }
    md_write(w,"}");
}

static void write_wasm_run(MdWriter *w,MdWasmStatus status,const MdWasmObservation *seen,bool proof)
{
    const char *state = status == MD_WASM_LIMIT ? "命令上限" :
                        status == MD_WASM_TRAP ? "トラップ" :
                        seen->exited && seen->exit_code == 0u ? "正常終了" :
                        seen->exited ? "非ゼロ終了" : "結果不明";
    char metrics[96];
    int length = snprintf(metrics,sizeof metrics,",\"命令数\":%" PRIu64,seen->instructions);
    if (length < 1 || (size_t)length >= sizeof metrics) { w->ok = false; return; }
    md_write(w,"\"実行状態\":");
    md_quote_n(w,state,strlen(state));
    md_write(w,metrics);
    if (seen->exited) {
        length = snprintf(metrics,sizeof metrics,",\"終了コード\":%" PRIu32,seen->exit_code);
        if (length < 1 || (size_t)length >= sizeof metrics) { w->ok = false; return; }
        md_write(w,metrics);
    }
    md_write(w,",\"標準出力\":");
    write_wasm_stream(w,&seen->stdout_data,proof);
    md_write(w,",\"標準エラー\":");
    write_wasm_stream(w,&seen->stderr_data,proof);
    md_write(w,",\"仮想ファイル\":[");
    for (size_t i = 0; i < seen->file_count; ++i) {
        if (i) md_write(w,",");
        const MdWasmArtifact *file = &seen->files[i];
        char hash[65];
        if (!md_artifact_sha256(file->data.length ? (const void *)file->data.bytes : "",
                                file->data.length,hash)) { w->ok = false; return; }
        length = snprintf(metrics,sizeof metrics,",\"バイト数\":%zu,\"SHA256\":",file->data.length);
        if (length < 1 || (size_t)length >= sizeof metrics) { w->ok = false; return; }
        md_write(w,"{\"名称\":");
        md_quote_n(w,file->name,strlen(file->name));
        md_write(w,metrics);
        md_quote_n(w,hash,strlen(hash));
        md_write(w,"}");
    }
    md_write(w,"]");
}

static bool wasm_request(const RequestContext *ctx,const MdJson *j,int options,
                         MdWasmRequest *request,const char **delivery,const char **retain,
                         const MdRecorded **stdin_document,DecisionDetails *details,const char **reason)
{
    int input = field(j,options,"標準入力"), files = field(j,options,"仮想ファイル"), fuel = field(j,options,"命令上限");
    int output = field(j,options,"CSV受渡し");
    int attached = (ctx->input_profile->surface.c70_revision >= 9) ? field(j,options,"標準入力資料") : -1;
    int save = (ctx->input_profile->surface.c70_revision >= 9) ? field(j,options,"出力記録") : -1;
    size_t operations = (size_t)(input >= 0)+(size_t)(files >= 0)+(size_t)(fuel >= 0)+
                        (size_t)(output >= 0)+(size_t)(attached >= 0)+(size_t)(save >= 0);
    if (options >= 0 && !object_size(j,options,operations)) return false;
    if (attached >= 0) {
        const char *id=identifier_node(j,attached);
        if (!id || input>=0) return false;
        const MdRecorded *record=record_by_id(ctx->records,ctx->count,id);
        if (!record || record->kind!=MD_SAVE_EVIDENCE || record->attachment_kind!=MD_ATTACHMENT_BIN) {
            *reason="WASM_INPUT_UNAVAILABLE";
            return true;
        }
        request->stdin_bytes=record->binary;
        request->stdin_length=record->binary_size;
        *stdin_document=record;
        details->other_document=record->id;
    }
    if (input >= 0) {
        if (!kind(j,input,MD_JSON_STRING) || j->nodes[input].text_len > 2048u) return false;
        request->stdin_bytes = (const uint8_t *)j->nodes[input].text;
        request->stdin_length = j->nodes[input].text_len;
    }
    if (files >= 0) {
        if (!kind(j,files,MD_JSON_ARRAY) || children(j,files) > MD_WASM_FILE_LIMIT) return false;
        for (int i=j->nodes[files].child; i >= 0; i=j->nodes[i].next) {
            if (!nonempty_string(j,i) || j->nodes[i].text_len > MD_WASM_NAME_LIMIT) return false;
            request->files[request->file_count++] = j->nodes[i].text;
        }
    }
    if (fuel >= 0) {
        size_t value;
        if (!nonnegative_index(j,fuel,(size_t)MD_WASM_MAX_FUEL,&value) || !value) return false;
        request->fuel = value;
    }
    if (output >= 0) {
        if (!nonempty_string(j,output) || j->nodes[output].text_len <= 4u ||
            strcmp(j->nodes[output].text+j->nodes[output].text_len-4u,".csv")) return false;
        size_t i = 0;
        while (i < request->file_count && strcmp(j->nodes[output].text,request->files[i])) ++i;
        if (i == request->file_count) return false;
        *delivery = request->files[i];
    }
    if (save >= 0) {
        if (ctx->parts || !nonempty_string(j,save)) return false;
        const char *name=j->nodes[save].text;
        size_t i=0;
        while (i<request->file_count && strcmp(name,request->files[i])) ++i;
        if (i==request->file_count && strcmp(name,"stdout") && strcmp(name,"stderr")) return false;
        *retain=name;
    }
    return true;
}

static const MdWasmBytes *wasm_output(const MdWasmObservation *seen,const char *name)
{
    if (!strcmp(name,"stdout")) return &seen->stdout_data;
    if (!strcmp(name,"stderr")) return &seen->stderr_data;
    for (size_t i=0;i<seen->file_count;++i)
        if (!strcmp(name,seen->files[i].name)) return &seen->files[i].data;
    return NULL;
}

static bool record_output_descriptor(MdWriter *w,const char *name,const void *data,size_t bytes)
{
    char size[80], digest[65];
    int n=snprintf(size,sizeof size,",\"バイト数\":%zu,\"SHA256\":",bytes);
    if (n<1 || (size_t)n>=sizeof size || !md_artifact_sha256(data,bytes,digest)) return false;
    md_write(w,",\"記録出力\":{\"名称\":");
    md_quote_n(w,name,strlen(name));
    md_write(w,size);
    md_quote_n(w,digest,64u);
    md_write(w,"}");
    return w->ok;
}

static bool record_binary_output(MdWriter *w,const char *name,const void *data,size_t bytes,
                                 MdBinaryOutput *capture)
{
    if (bytes>MD_BINARY_OUTPUT_LIMIT || !record_output_descriptor(w,name,data,bytes)) return false;
    if (!capture) return true;
    if (capture->data) return false;
    capture->data=malloc(bytes ? bytes : 1u);
    if (!capture->data) return false;
    memcpy(capture->data,data,bytes);
    capture->size=bytes;
    return true;
}

static MdStatus wasm_csv_program(MdCsvTextMode mode,const MdJson *j,int options,
                                 const ChatSource *source,
                                 MdWasmProgram *program,const char **reason)
{
    int group = field(j,options,"群列"), sum = field(j,options,"合計列"), run = field(j,options,"実行");
    if (!object_size(j,options,1u+(size_t)(sum >= 0)+(size_t)(run >= 0)) ||
        !nonempty_string(j,group) || (sum >= 0 && !nonempty_string(j,sum)) ||
        (run >= 0 && !kind(j,run,MD_JSON_TRUE) && !kind(j,run,MD_JSON_FALSE))) return MD_REJECTED;
    MdCsvTable table = {0};
    size_t group_col = 0, sum_col = 0;
    MdCsvStatus csv = md_csv_parse(source->text,source->length,source->begin,source->end,mode,&table);
    if (csv == MD_CSV_OK)
        csv = md_csv_column(&table,j->nodes[group].text,j->nodes[group].text_len,&group_col);
    if (csv == MD_CSV_OK && sum >= 0)
        csv = md_csv_column(&table,j->nodes[sum].text,j->nodes[sum].text_len,&sum_col);
    if (csv != MD_CSV_OK) {
        md_csv_release(&table);
        *reason = csv_extended_failure(csv);
        return MD_OK;
    }
    MdWasmStatus status = md_wasm_csv_compile(&table,group_col,sum < 0 ? NULL : &sum_col,program);
    md_csv_release(&table);
    *reason = status == MD_WASM_OK ? NULL : wasm_failure(status);
    return status == MD_WASM_NO_MEMORY ? MD_ERROR : MD_OK;
}

static MdStatus evaluate_wasm_csv(MdCsvTextMode mode,const MdJson *j,int options,
                                 const ChatSource *source,bool proof,
                                   MdWriter *w,const char **reason)
{
    MdWasmProgram program = {0};
    MdStatus compiled = wasm_csv_program(mode,j,options,source,&program,reason);
    if (compiled != MD_OK || *reason) return compiled;
    int run = field(j,options,"実行");
    MdWasmStatus status = MD_WASM_OK;
    char info[96], hash[65];
    int n = snprintf(info,sizeof info,"\"行数\":%zu,\"群数\":%zu,\"モジュールSHA256\":",
                     program.rows,program.groups);
    if (n < 1 || (size_t)n >= sizeof info ||
        !md_artifact_sha256(program.module.bytes,program.module.length,hash)) w->ok = false;
    else {
        md_write(w,info);
        md_quote_n(w,hash,strlen(hash));
    }
    if (!kind(j,run,MD_JSON_TRUE)) {
        if (!md_artifact_sha256(program.stdin_data.bytes,program.stdin_data.length,hash)) w->ok = false;
        md_write(w,",\"入力SHA256\":");
        md_quote_n(w,hash,strlen(hash));
        md_write(w,",\"集計定義\":");
        md_write_json(w,j,options);
        md_write(w,",\"成果資材\":");
        if (!write_result_artifact(w,MD_ARTIFACT_WASM,program.module.bytes,program.module.length))
            w->ok = false;
    } else {
        MdWasmRequest request = {.stdin_bytes=program.stdin_data.bytes,.stdin_length=program.stdin_data.length,
                                 .files={MD_WASM_CSV_FILE},.file_count=1};
        MdWasmObservation seen = {0};
        status = md_wasm_run(program.module.bytes,program.module.length,&request,&seen);
        if (status == MD_WASM_OK || status == MD_WASM_TRAP || status == MD_WASM_LIMIT) {
            md_write(w,",");
            write_wasm_run(w,status,&seen,proof);
            if (status == MD_WASM_OK && seen.exited && seen.exit_code == 0u && seen.file_count == 1u) {
                md_write(w,",\"成果資材\":");
                if (!write_result_artifact(w,MD_ARTIFACT_CSV,seen.files[0].data.bytes,seen.files[0].data.length))
                    w->ok = false;
            }
        }
        md_wasm_observation_release(&seen);
    }
    md_wasm_program_release(&program);
    if (status == MD_WASM_OK || status == MD_WASM_TRAP || status == MD_WASM_LIMIT) {
        *reason = NULL;
        return MD_OK;
    }
    *reason = wasm_failure(status);
    return status == MD_WASM_NO_MEMORY ? MD_ERROR : MD_OK;
}

static const char *language_origin_source(const RequestContext *ctx,const char *id,
                                           MdJson *archive,size_t *length);

static MdStatus recover_wasm_packet(const RequestContext *ctx,const ChatSource *compiled,
                                     const uint8_t *module,size_t size,
                                     DecisionDetails *details,MdWasmProgram *program,
                                     const char **reason)
{
    const MdJson *saved = &compiled->saved;
    int definition = field(saved,compiled->origin_block,"集計定義");
    int basis = field(saved,compiled->origin_block,"原文");
    int digest = field(saved,compiled->origin_block,"入力SHA256");
    const char *id = identifier_node(saved,field(saved,basis,"資料ID"));
    if (!id || !kind(saved,definition,MD_JSON_OBJECT) || !nonempty_string(saved,digest)) return MD_ERROR;
    ChatSource origin = {0};
    char raw[MD_ARTIFACT_LIMIT+1u];
    if (!strncmp(id,"judgment-",9u)) {
        char selector[192];
        MdWriter w = {selector,0,sizeof selector,true};
        md_write(&w,"{\"種別\":\"判断\",\"識別\":");
        md_quote_n(&w,id,strlen(id));
        md_write(&w,"}");
        MdJson reference;
        if (!w.ok || !md_json_parse(&reference,selector,w.len)) return MD_ERROR;
        MdStatus selected = csv_source(ctx,&reference,0,&origin,details,raw,reason);
        if (selected != MD_OK || !origin.text) return selected;
    } else {
        origin.text = language_origin_source(ctx,id,&origin.saved,&origin.length);
        const MdRecorded *document = record_by_id(ctx->records,ctx->count,id);
        if (document && document->kind == MD_SAVE_EVIDENCE) details->document_id = document->id;
    }
    if (!origin.text ||
        !span_value(saved,field(saved,basis,"原文位置"),origin.text,origin.length,&origin.begin,&origin.end)) {
        *reason = "WASM_INPUT_UNAVAILABLE";
        return MD_OK;
    }
    MdStatus built = wasm_csv_program(ctx->csv_text,saved,definition,&origin,program,reason);
    if (built != MD_OK || *reason) return built;
    char hash[65];
    if (program->module.length != size || memcmp(program->module.bytes,module,size) ||
        !md_artifact_sha256(program->stdin_data.bytes,program->stdin_data.length,hash) ||
        !str_is(saved,digest,hash)) {
        md_wasm_program_release(program);
        *reason = "WASM_INPUT_UNAVAILABLE";
    }
    return MD_OK;
}

static void write_binary_source(MdWriter *w,const MdRecorded *source)
{
    char digest[65], size[80];
    int n=snprintf(size,sizeof size,",\"原文位置\":{\"開始\":0,\"終了\":%zu},\"内容SHA256\":",
                   source->binary_size);
    if (n<1 || (size_t)n>=sizeof size ||
        !md_artifact_sha256(source->binary,source->binary_size,digest)) {
        w->ok=false;
        return;
    }
    md_write(w,"{\"資料ID\":");
    md_quote_n(w,source->id,strlen(source->id));
    md_write(w,size);
    md_quote_n(w,digest,64u);
    md_write(w,"}");
}

static MdStatus evaluate_wasm(const RequestContext *ctx,const MdJson *j,int op,
                               DecisionDetails *details,MdMathResult *result,const char **reason)
{
    int name = field(j,op,"演算"), ref = field(j,op,"参照"), options = field(j,op,"定義");
    bool compile = str_is(j,name,"WASM CSV集計"), inspect = str_is(j,name,"WASM読取");
    if (!(ctx->input_profile->surface.c70_revision >= 4) || ref < 0 || !object_size(j,op,options < 0 ? 2u : 3u) ||
        (compile && options < 0) || (inspect && options >= 0)) return MD_REJECTED;
    ChatSource source = {0};
    int asset = -1;
    MdJson envelope;
    const MdJson *material = NULL;
    char raw[MD_ARTIFACT_LIMIT+1u];
    MdStatus state = compile ? csv_source(ctx,j,ref,&source,details,raw,reason) :
                               artifact_source(ctx,j,ref,&source,details,&envelope,&material,&asset,reason);
    if (state != MD_OK || (compile ? !source.text : asset < 0)) return state;
    MdWriter w = {details->quote,0,sizeof details->quote,true};
    const MdRecorded *module_document=NULL, *stdin_document=NULL;
    md_write(&w,"{\"種別\":\"JSON\",\"値\":{");
    if (compile) {
        state = evaluate_wasm_csv(ctx->csv_text,j,options,&source,(ctx->input_profile->surface.c70_revision >= 9),&w,reason);
        if (state != MD_OK || *reason) { details->quote[0] = '\0'; return state; }
    } else {
        uint8_t inline_module[MD_ARTIFACT_LIMIT];
        const uint8_t *module=inline_module;
        size_t size = 0;
        MdArtifactFormat format;
        const MdRecorded *document=(ctx->input_profile->surface.c70_revision >= 9) && !source.derived && source.id ?
                                   record_by_id(ctx->records,ctx->count,source.id) : NULL;
        if (document && document->kind==MD_SAVE_EVIDENCE && document->attachment_kind==MD_ATTACHMENT_WASM) {
            module_document=document;
            module=document->binary;
            size=document->binary_size;
        } else if (!read_artifact(material,asset,&format,inline_module,&size) || format!=MD_ARTIFACT_WASM) {
            details->quote[0] = '\0';
            *reason = "WASM_MODULE_INVALID";
            return MD_OK;
        }
        MdWasmStatus status;
        if (inspect) {
            MdWasmInfo info = {0};
            status = md_wasm_inspect(module,size,&info);
            if (status == MD_WASM_OK) {
                char metrics[256];
                int n = snprintf(metrics,sizeof metrics,
                    "\"型数\":%zu,\"関数数\":%zu,\"取込数\":%zu,\"公開数\":%zu,"
                    "\"初期メモリ頁\":%" PRIu32 ",\"最大メモリ頁\":%" PRIu32 ",\"WASI開始\":%s",
                    info.types,info.functions,info.imports,info.exports,info.initial_pages,
                    info.maximum_pages,info.wasi_start ? "true" : "false");
                if (n < 1 || (size_t)n >= sizeof metrics) w.ok = false;
                else md_write(&w,metrics);
            }
        } else {
            MdWasmRequest request = {0};
            const char *delivery = NULL, *retain = NULL;
            if (!wasm_request(ctx,j,options,&request,&delivery,&retain,&stdin_document,details,reason))
                return MD_REJECTED;
            if (*reason) { details->quote[0]='\0'; return MD_OK; }
            MdWasmProgram retained = {0};
            if (source.derived && !request.stdin_bytes &&
                field(&source.saved,source.origin_block,"集計定義") >= 0) {
                state = recover_wasm_packet(ctx,&source,module,size,details,&retained,reason);
                if (state != MD_OK || !retained.stdin_data.bytes) {
                    details->quote[0] = '\0';
                    md_wasm_program_release(&retained);
                    return state;
                }
                request.stdin_bytes = retained.stdin_data.bytes;
                request.stdin_length = retained.stdin_data.length;
                if (field(j,options,"仮想ファイル") < 0) {
                    request.files[0] = MD_WASM_CSV_FILE;
                    request.file_count = 1;
                    delivery = MD_WASM_CSV_FILE;
                }
            }
            MdWasmObservation seen = {0};
            status = md_wasm_run(module,size,&request,&seen);
            md_wasm_program_release(&retained);
            if (status == MD_WASM_OK || status == MD_WASM_TRAP || status == MD_WASM_LIMIT) {
                write_wasm_run(&w,status,&seen,(ctx->input_profile->surface.c70_revision >= 9));
                if (retain) {
                    const MdWasmBytes *bytes=wasm_output(&seen,retain);
                    if (!bytes) {
                        md_wasm_observation_release(&seen);
                        details->quote[0]='\0';
                        *reason="WASM_OUTPUT_UNAVAILABLE";
                        return MD_OK;
                    }
                    const void *data=bytes->length ? (const void *)bytes->bytes : "";
                    if (!record_binary_output(&w,retain,data,bytes->length,ctx->binary_output)) {
                        md_wasm_observation_release(&seen);
                        return MD_ERROR;
                    }
                }
                if (delivery && status == MD_WASM_OK && seen.exited && seen.exit_code == 0u)
                    for (size_t i=0; i < seen.file_count; ++i) {
                        if (strcmp(delivery,seen.files[i].name)) continue;
                        md_write(&w,",\"成果資材\":");
                        if (!write_result_artifact(&w,MD_ARTIFACT_CSV,seen.files[i].data.bytes,seen.files[i].data.length))
                            w.ok = false;
                        break;
                    }
            }
            md_wasm_observation_release(&seen);
        }
        if (status != MD_WASM_OK && (inspect || (status != MD_WASM_TRAP && status != MD_WASM_LIMIT))) {
            details->quote[0] = '\0';
            *reason = wasm_failure(status);
            return status == MD_WASM_NO_MEMORY ? MD_ERROR : MD_OK;
        }
    }
    if (stdin_document) {
        md_write(&w,",\"標準入力の原文\":");
        write_binary_source(&w,stdin_document);
    }
    md_write(&w,",\"原文\":");
    if (module_document) write_binary_source(&w,module_document);
    else write_artifact_origin(&w,&source);
    md_write(&w,"}}");
    return complete_specialized_block(ctx,details,result,&w,reason,"WASM_OBSERVATION_READY");
}

enum { RESEARCH_SOURCE_LIMIT = 16, RESEARCH_WEB_LIMIT = 6, RESEARCH_CORROBORATIONS = 3 };

typedef struct {
    size_t count, source[RESEARCH_CORROBORATIONS];
    MdJsonSpan position[RESEARCH_CORROBORATIONS];
    unsigned score;
} ResearchCorroboration;

typedef struct {
    const MdRecorded *support, *refutation;
    MdJsonSpan positive, negative;
    uint64_t positive_facts, negative_facts, direct_facts;
    bool scope_conflict;
    ResearchCorroboration direct;
} ResearchProof;

typedef struct {
    MdRelSourceFact facts[MD_REL_SOURCE_FACT_LIMIT];
    char wires[MD_REL_SOURCE_FACT_LIMIT][MD_SCIENCE_RELATION_WIRE_CAP];
    MdJsonSpan spans[MD_REL_SOURCE_FACT_LIMIT];
    size_t count;
    bool limited;
} ResearchRelations;

typedef struct {
    char identity[RESEARCH_SOURCE_LIMIT][65];
    char content[RESEARCH_SOURCE_LIMIT][65];
    size_t group[RESEARCH_SOURCE_LIMIT];
    unsigned confidence[RESEARCH_SOURCE_LIMIT];
    uint64_t rated_facts;
    MdJsonSpan witness[MD_REL_SOURCE_FACT_LIMIT][RESEARCH_SOURCE_LIMIT];
} ResearchOrigins;

typedef struct {
    char name[MD_ID_LIMIT+1u], key[65];
    uint32_t sources;
    size_t context;
} ResearchAlias;

typedef struct {
    ResearchAlias aliases[(RESEARCH_SOURCE_LIMIT+1u)*MD_REL_DOC_ALIAS_LIMIT];
    char contexts[RESEARCH_SOURCE_LIMIT+1u][65];
    size_t alias_count, context_count;
    bool declared;
} ResearchScopes;

typedef struct {
    const ResearchScopes *scopes;
    size_t required, selected;
    uint32_t sources;
    char concept[65];
} ResearchBinding;

typedef struct {
    ResearchRelations *relations;
    ResearchOrigins *origins;
    ResearchScopes *scopes;
    ResearchBinding *binding;
    size_t record, slot, body_start;
    const char *encoded;
    MdJsonSpan encoded_span;
    bool rated;
} ResearchSourcePass;

static MdRelDocStatus research_scope_read(ResearchScopes *scopes,const char *body,size_t bytes,
                                           size_t slot,size_t *context,size_t *body_start)
{
    MdRelDocHeader header;
    MdRelDocStatus status=md_rel_doc_evidence_scope(body,bytes,&header);
    *context=SIZE_MAX;
    *body_start=0;
    if (status==MD_REL_DOC_INCOMPLETE && header.local) return MD_REL_DOC_OK;
    scopes->declared=true;
    if (status!=MD_REL_DOC_OK) return status;

    char key[65];
    if (!md_rel_doc_scope_key(&header,key)) return MD_REL_DOC_INVALID;
    size_t index=0;
    while (index<scopes->context_count && strcmp(scopes->contexts[index],key)) ++index;
    if (index==scopes->context_count) {
        if (index==sizeof scopes->contexts/sizeof *scopes->contexts) return MD_REL_DOC_LIMIT;
        memcpy(scopes->contexts[scopes->context_count++],key,sizeof key);
    }
    uint32_t source=UINT32_C(1)<<slot;
    for (size_t i=0;i<header.alias_count;++i) {
        const MdRelDocAlias *alias=&header.aliases[i];
        char name[MD_SCIENCE_EVIDENCE_TERM_CAP];
        if (!md_science_evidence_alias(body+alias->name.begin,alias->name.end-alias->name.begin,name) ||
            strlen(name)>MD_ID_LIMIT) continue;
        size_t at=0;
        while (at<scopes->alias_count &&
               (strcmp(scopes->aliases[at].name,name) || strcmp(scopes->aliases[at].key,alias->key))) ++at;
        if (at==scopes->alias_count) {
            if (at==sizeof scopes->aliases/sizeof *scopes->aliases) return MD_REL_DOC_LIMIT;
            ResearchAlias *stored=&scopes->aliases[scopes->alias_count++];
            memcpy(stored->name,name,strlen(name)+1u);
            memcpy(stored->key,alias->key,sizeof stored->key);
            stored->context=index;
            stored->sources=0;
        }
        scopes->aliases[at].sources|=source;
    }
    *context=index;
    *body_start=header.body;
    return MD_REL_DOC_OK;
}

static const char *research_entity_key(void *opaque,const char *name,size_t bytes,bool concept)
{
    ResearchBinding *binding=opaque;
    const ResearchScopes *scopes=binding->scopes;
    if (concept) {
        size_t context=binding->selected;
        if (context==SIZE_MAX && scopes->context_count==1u) context=0;
        if (context==SIZE_MAX || !md_rel_doc_concept_key(scopes->contexts[context],name,bytes,binding->concept))
            return NULL;
        binding->selected=context;
        return binding->concept;
    }

    const ResearchAlias *found=NULL;
    for (size_t i=0;i<scopes->alias_count;++i) {
        const ResearchAlias *alias=&scopes->aliases[i];
        if ((binding->sources && !(alias->sources&binding->sources)) ||
            (binding->required!=SIZE_MAX && alias->context!=binding->required) ||
            strlen(alias->name)!=bytes || memcmp(alias->name,name,bytes)) continue;
        if (found) return NULL;
        found=alias;
    }
    if (!found || (binding->selected!=SIZE_MAX && binding->selected!=found->context)) return NULL;
    binding->selected=found->context;
    return found->key;
}

static MdRelStatus research_bind_queries(const ResearchScopes *scopes,size_t question_scope,
                                          MdRelSourceQuery *queries,size_t count,
                                          char output[][MD_SCIENCE_RELATION_WIRE_CAP],bool *all_bound)
{
    *all_bound=false;
    for (size_t i=0;i<count;++i) {
        ResearchBinding binding={.scopes=scopes,.required=question_scope,.selected=question_scope,
                                 .sources=question_scope==SIZE_MAX ? 0u : UINT32_C(1)<<RESEARCH_SOURCE_LIMIT};
        MdWriter writer={output[i],0,MD_SCIENCE_RELATION_WIRE_CAP,true};
        bool bound=false;
        MdRelStatus status=md_rel_bind_source_atom(queries[i].wire,queries[i].bytes,research_entity_key,
                                                   &binding,&writer,&bound);
        if (status!=MD_REL_OK || !bound) return status;
        queries[i]=(MdRelSourceQuery){writer.buf,writer.len};
    }
    *all_bound=true;
    return MD_REL_OK;
}

static bool collect_research_relation(void *opaque,const char *wire,size_t bytes,MdJsonSpan span)
{
    ResearchSourcePass *pass=opaque;
    ResearchRelations *relations=pass->relations;
    char resolved[MD_SCIENCE_RELATION_WIRE_CAP];
    if (pass->binding) {
        MdWriter writer={resolved,0,sizeof resolved,true};
        bool bound=false;
        MdRelStatus status=md_rel_bind_source_atom(wire,bytes,research_entity_key,pass->binding,&writer,&bound);
        if (status!=MD_REL_OK) {
            relations->limited=status==MD_REL_LIMIT;
            return false;
        }
        if (!bound) return true;
        wire=writer.buf;
        bytes=writer.len;
    }
    size_t i=0;
    for (;i<relations->count;++i)
        if (relations->facts[i].bytes==bytes && !memcmp(relations->facts[i].wire,wire,bytes)) break;
    bool fresh=i==relations->count;
    if (!fresh && (!pass->origins || pass->origins->witness[i][pass->slot].end)) return true;
    if (fresh && (relations->count==MD_REL_SOURCE_FACT_LIMIT || bytes>=MD_SCIENCE_RELATION_WIRE_CAP)) {
        relations->limited=true;
        return false;
    }
    span.begin+=pass->body_start;
    span.end+=pass->body_start;
    if (pass->encoded) {
        MdJsonSpan raw;
        MdJsonSpan encoded=pass->encoded_span;
        if (!md_json_escaped_range(pass->encoded+encoded.begin,encoded.end-encoded.begin,span,&raw))
            return false;
        span=(MdJsonSpan){encoded.begin+raw.begin,encoded.begin+raw.end};
    }
    if (fresh) {
        ++relations->count;
        memcpy(relations->wires[i],wire,bytes);
        relations->wires[i][bytes]='\0';
        relations->facts[i]=(MdRelSourceFact){relations->wires[i],bytes,pass->record};
        relations->spans[i]=span;
    }
    if (pass->origins) {
        pass->origins->witness[i][pass->slot]=span;
        if (pass->rated) pass->origins->rated_facts|=UINT64_C(1)<<i;
    }
    return true;
}

static const MdRecorded *research_previous(const RequestContext *ctx,const char *wanted,MdJson *saved)
{
    size_t visible=chat_judgment_horizon(ctx,wanted);
    for (size_t i=visible;i!=0;--i) {
        const MdRecorded *record=&ctx->records[i-1u];
        if (record->topic_break) break;
        if (record->kind!=MD_SAVE_JUDGMENT || !record->request_wire || !record->wire ||
            (wanted && strcmp(wanted,record->id))) continue;
        MdJson request;
        if (!md_json_parse(&request,record->request_wire,strlen(record->request_wire))) return NULL;
        int op=field(&request,field(&request,0,"本体"),"操作");
        int name=field(&request,op,"演算");
        if (!str_is(&request,name,"根拠選択判定") && !str_is(&request,name,"根拠選択再判断")) continue;
        if (record->cancelled || ((ctx->input_profile->surface.c70_revision >= 39) && record->replacement_turn) ||
            !md_json_parse(saved,record->wire,strlen(record->wire)) ||
            !header(saved,"判断",record->id,ctx->scope)) return NULL;
        return record;
    }
    return NULL;
}

static bool research_subject(const RequestContext *ctx,const MdJson *saved,int info,ChatSource *source)
{
    const char *id=identifier_node(saved,field(saved,info,"原資料"));
    const char *basis=identifier_node(saved,field(saved,info,"初期判断"));
    if (!id || !basis) return false;
    const MdRecorded *initial=NULL;
    size_t visible=chat_judgment_horizon(ctx,basis);
    for (size_t i=0;i<visible;++i) {
        const MdRecorded *candidate=&ctx->records[i];
        if (!strcmp(candidate->id,basis)) { initial=candidate; break; }
    }
    if (!initial || initial->cancelled || initial->kind!=MD_SAVE_JUDGMENT ||
        ((ctx->input_profile->surface.c70_revision >= 39) && initial->replacement_turn)) return false;
    if (!strncmp(id,"origin-",7u)) {
        if (!initial->origin_wire ||
            !md_json_parse(&source->saved,initial->origin_wire,strlen(initial->origin_wire)) ||
            !header(&source->saved,"原文",id,ctx->scope)) return false;
        int raw=field(&source->saved,field(&source->saved,0,"本体"),"原文");
        if (!kind(&source->saved,raw,MD_JSON_STRING)) return false;
        source->text=source->saved.nodes[raw].text;
        source->length=source->saved.nodes[raw].text_len;
        source->id=id;
        source->literal=true;
    } else {
        const MdRecorded *record=record_by_id(ctx->records,ctx->count,id);
        if (!record || record->kind!=MD_SAVE_EVIDENCE || !read_attached_source(ctx,record,source))
            return false;
    }
    return source->text && span_value(saved,field(saved,info,"問題位置"),
                                    source->text,source->length,&source->begin,&source->end);
}

static bool research_add_source(const MdRecorded *record,const MdRecorded **list,size_t *seen)
{
    for (size_t k=0;k<*seen;++k) if (record==list[k]) return true;
    if (*seen==RESEARCH_SOURCE_LIMIT) return false;
    list[(*seen)++]=record;
    return true;
}

static bool write_research_witness(const RequestContext *ctx,MdWriter *w,
                                   const MdRecorded *record,MdJsonSpan span)
{
    ChatSource source={0};
    if (!read_attached_source(ctx,record,&source) || span.begin>=span.end || span.end>source.length)
        return false;
    write_specialized_origin(w,&source,span.begin,span.end);
    return w->ok;
}

static bool write_research_relation(const RequestContext *ctx,MdWriter *w,
                                    const ResearchRelations *relations,uint64_t mask)
{
    if ((mask & (mask-1u))==0u) {
        for (size_t i=0;i<relations->count;++i)
            if (mask & (UINT64_C(1)<<i))
                return write_research_witness(ctx,w,&ctx->records[relations->facts[i].record],relations->spans[i]);
        return false;
    }
    md_write(w,"{\"関係根拠\":[");
    bool first=true;
    for (size_t i=0;i<relations->count;++i) {
        if (!(mask & (UINT64_C(1)<<i))) continue;
        if (!first) md_write(w,",");
        first=false;
        if (!write_research_witness(ctx,w,&ctx->records[relations->facts[i].record],relations->spans[i]))
            return false;
    }
    md_write(w,"]}");
    return !first && w->ok;
}

static MdRelStatus research_relation_support(const RequestContext *ctx,
                                             const MdScienceEvidenceQuestion *compiled,
                                             const MdRelSourceQuery *queries,const size_t *choice,
                                             size_t count,const ResearchRelations *relations,
                                             ResearchProof *proof,DecisionDetails *details,
                                             MdRelDirectMatches *direct)
{
    if (!count || !relations->count) return MD_REL_OK;
    MdRelSourceResult result[MD_REL_SOURCE_QUERY_LIMIT];
    Evaluation domain={.scope=ctx->scope,.records=ctx->records,.count=ctx->count,
                       .knowledge=ctx->knowledge};
    MdRelStatus status=md_rel_support_sources(queries,count,relations->facts,relations->count,
                            ctx->records,ctx->count,scoped_claim_conditions,&domain,result,direct);
    if (status!=MD_REL_OK) return status;
    details->relation_records=ctx->records;
    details->relation_count=ctx->count;
    for (size_t i=0;i<count;++i) {
        ResearchProof *option=&proof[choice[i]];
        const MdRelSourceResult *found=&result[i];
        bool invert=compiled->negative_question;
        option->positive_facts=invert ? found->refutation_facts : found->support_facts;
        option->negative_facts=invert ? found->support_facts : found->refutation_facts;
        option->direct_facts=invert ? found->direct_refutation_facts : found->direct_support_facts;
        option->scope_conflict=found->truth==MD_TRUTH_CONFLICT &&
                               (found->support_facts || found->refutation_facts);
        for (size_t k=0;k<ctx->count;++k)
            if (((found->support_facts || option->scope_conflict) && found->support_used[k]) ||
                ((found->refutation_facts || option->scope_conflict) && found->refutation_used[k]))
                details->relation_used[k]=true;
    }
    return MD_REL_OK;
}

static bool research_lookup_title(MdJsonSpan span,size_t length)
{
    return span.begin<span.end && span.end<=length && span.end-span.begin<=MD_WIKI_TITLE_LIMIT;
}

static bool research_article_applies(const MdScienceEvidenceQuestion *compiled,
                                     const char *question,size_t length,const MdWikiDefinition *entry)
{
    char title[MD_WIKI_TITLE_LIMIT+1u];
    for (size_t i=0;i<compiled->count;++i) {
        MdJsonSpan span=compiled->options[i].anchor;
        if (!research_lookup_title(span,length)) continue;
        size_t size=span.end-span.begin;
        memcpy(title,question+span.begin,size);
        title[size]='\0';
        if (md_web_title_equal(entry->title,title)) return true;
    }
    return false;
}

static bool research_match_source(const MdScienceEvidenceQuestion *compiled,
                                  const char *anchor,const char *question,size_t length,
                                  const ChatSource *source,MdScienceEvidenceMatch matches[MD_SCIENCE_EVIDENCE_LIMIT],
                                  ResearchSourcePass *pass,char *content_identity)
{
    int body=field(&source->saved,0,"本体");
    int material=field(&source->saved,body,"資料");
    bool catalog=str_is(&source->saved,field(&source->saved,material,"媒体"),"application/json");
    const char *text=source->text;
    size_t bytes=source->length, body_start=0;
    memset(matches,0,MD_SCIENCE_EVIDENCE_LIMIT*sizeof *matches);
    MdWikiDefinition entry;
    MdJsonSpan encoded={0};
    if (catalog) {
        if (!source->citation) return true;
        if (question) {
            if (!md_web_catalog_article(source->citation,text,bytes,&entry) ||
                !research_article_applies(compiled,question,length,&entry)) return true;
        } else if (!anchor || !md_web_catalog_definition(source->citation,text,bytes,anchor,&entry)) return true;
        encoded=(MdJsonSpan){entry.begin,entry.end};
        if (pass) {
            pass->encoded=text;
            pass->encoded_span=encoded;
        }
        text=entry.text;
        bytes=strlen(entry.text);
    }

    ResearchBinding binding;
    bool scoped=false;
    if (pass && pass->scopes) {
        ResearchScopes *scopes=pass->scopes;
        bool declared=scopes->declared;
        size_t context;
        MdRelDocStatus status=research_scope_read(scopes,text,bytes,pass->slot,&context,&body_start);
        if (!declared && scopes->declared) {
            if (pass->relations) pass->relations->count=0;
            if (pass->origins) {
                pass->origins->rated_facts=0;
                memset(pass->origins->witness,0,sizeof pass->origins->witness);
            }
        }
        if (status==MD_REL_DOC_LIMIT) {
            if (pass->relations) pass->relations->limited=true;
            return false;
        }
        if (status!=MD_REL_DOC_OK || (scopes->declared && context==SIZE_MAX)) return true;
        scoped=context!=SIZE_MAX;
        if (scoped) {
            binding=(ResearchBinding){.scopes=scopes,.required=context,.selected=context,
                                      .sources=UINT32_C(1)<<pass->slot};
            pass->binding=&binding;
            pass->body_start=body_start;
        }
    }
    if (pass && pass->relations &&
        !md_science_evidence_visit_relations(text+body_start,bytes-body_start,compiled->grammar,
                                            collect_research_relation,pass)) return false;
    if (!scoped && !md_science_evidence_match(compiled,text,bytes,matches)) return false;
    if (catalog && !scoped) for (size_t i=0;i<compiled->count;++i) {
        MdJsonSpan *spans[]={&matches[i].support,&matches[i].refutation};
        for (size_t s=0;s<sizeof spans/sizeof *spans;++s) {
            MdJsonSpan *span=spans[s],raw;
            if (span->begin==span->end) continue;
            if (!md_json_escaped_range(source->text+encoded.begin,encoded.end-encoded.begin,*span,&raw))
                return false;
            *span=(MdJsonSpan){encoded.begin+raw.begin,encoded.begin+raw.end};
        }
    }
    return !content_identity || md_artifact_sha256(text,bytes,content_identity);
}

static bool research_origin(const ChatSource *source,char identity[65])
{
    if (!source->citation) return false;
    const char *origin=source->citation;
    size_t length=strlen(origin);
    if (!length || length>MD_TEXT_LIMIT) return false;
    if (!strncmp(origin,"https://",8u) || !strncmp(origin,"http://",7u)) {
        const char *fragment=strchr(origin,'#');
        if (fragment) length=(size_t)(fragment-origin);
        if (length<=MD_WEB_URL_LIMIT) {
            char url[MD_WEB_URL_LIMIT+1], key[MD_WEB_URL_LIMIT+1];
            memcpy(url,origin,length); url[length]='\0';
            if (md_web_resource_key(url,key)) return md_artifact_sha256(key,strlen(key),identity);
        }
        return md_artifact_sha256(origin,length,identity);
    }
    char name[MD_TEXT_LIMIT];
    for (size_t i=0;i<length;++i) {
        char ch=origin[i];
        name[i]=ch>='A' && ch<='Z' ? (char)(ch+('a'-'A')) : ch;
    }
    return md_artifact_sha256(name,length,identity);
}

/* Merge whole groups when either identity matches. A source may connect two
   groups even when it supplies no witness for the option under evaluation. */
static void research_origin_groups(ResearchOrigins *origins,size_t count)
{
    for (size_t doc=0;doc<count;++doc) {
        origins->group[doc]=doc;
        if (!origins->identity[doc][0]) continue;
        for (size_t other=0;other<doc;++other) {
            if (!origins->identity[other][0] || origins->group[doc]==origins->group[other]) continue;
            bool same_origin=!strcmp(origins->identity[doc],origins->identity[other]);
            bool same_body=origins->content[doc][0] && origins->content[other][0] &&
                           !strcmp(origins->content[doc],origins->content[other]);
            if (!same_origin && !same_body) continue;
            size_t from=origins->group[doc],to=origins->group[other];
            for (size_t member=0;member<=doc;++member)
                if (origins->group[member]==from) origins->group[member]=to;
        }
    }
}

typedef struct {
    size_t source;
    MdJsonSpan position;
    unsigned weight;
} ResearchWeightedWitness;

enum { RESEARCH_SCORE_SCALE=100u*MD_REL_MATCH_SCALE };

static ResearchCorroboration research_corroboration(const ResearchOrigins *origins,size_t count,
                                                    uint64_t facts,const unsigned *strength)
{
    ResearchWeightedWitness unique[RESEARCH_SOURCE_LIMIT];
    size_t distinct=0;
    for (size_t doc=0;doc<count;++doc) {
        if (!origins->identity[doc][0]) continue;
        ResearchWeightedWitness best={.source=doc};
        for (size_t i=0;i<MD_REL_SOURCE_FACT_LIMIT;++i) {
            MdJsonSpan span=origins->witness[i][doc];
            if (span.end<=span.begin || !(strength ? strength[i] : facts & (UINT64_C(1)<<i))) continue;
            unsigned weight=strength ?
                (unsigned)((uint64_t)strength[i]*origins->confidence[doc]/MD_DOCUMENT_CONFIDENCE_MAX) : 0;
            if (!best.position.end || weight>best.weight)
                best=(ResearchWeightedWitness){doc,span,weight};
        }
        if (!best.position.end) continue;
        size_t group=0;
        while (group<distinct && origins->group[doc]!=origins->group[unique[group].source])
            ++group;
        if (group==distinct) unique[distinct++]=best;
        else if (best.weight>unique[group].weight) unique[group]=best;
    }

    ResearchCorroboration result={.count=distinct};
    static const unsigned weights[RESEARCH_CORROBORATIONS]={100u,35u,15u};
    for (size_t i=0;i<distinct && i<RESEARCH_CORROBORATIONS;++i) {
        size_t best=i;
        for (size_t k=i+1u;k<distinct;++k)
            if (unique[k].weight>unique[best].weight) best=k;
        ResearchWeightedWitness item=unique[best];
        unique[best]=unique[i];
        unique[i]=item;
        result.source[i]=item.source;
        result.position[i]=item.position;
        result.score+=item.weight*weights[i];
    }
    return result;
}

static bool research_has_rated_support(const MdRelDirectMatches *direct,size_t queries,size_t facts,
                                       uint64_t rated_facts)
{
    for (size_t i=0;i<queries;++i)
        for (size_t k=0;k<facts;++k)
            if ((rated_facts & (UINT64_C(1)<<k)) && direct->strength[i][k]) return true;
    return false;
}

static unsigned research_direct_score(size_t sources)
{
    static const unsigned scores[]={0,RESEARCH_SCORE_SCALE,
                                    135u*MD_REL_MATCH_SCALE,150u*MD_REL_MATCH_SCALE};
    return scores[sources<RESEARCH_CORROBORATIONS ? sources : RESEARCH_CORROBORATIONS];
}

static bool research_offered_lookup(const MdJson *saved,int study)
{
    int options=field(saved,study,"候補");
    if (!kind(saved,options,MD_JSON_ARRAY)) return false;
    for (int i=saved->nodes[options].child;i>=0;i=saved->nodes[i].next)
        if (kind(saved,field(saved,i,"探索位置"),MD_JSON_OBJECT)) return true;
    return false;
}

static bool research_unresolved(const ResearchProof *proof)
{
    return !proof->support && !proof->positive_facts && !proof->direct.score &&
           !proof->refutation && !proof->negative_facts;
}

static MdStatus evaluate_research(const RequestContext *ctx,const MdJson *j,int op,
                                   DecisionDetails *details,MdMathResult *result,const char **reason)
{
    if (!(ctx->input_profile->surface.c70_revision >= 11)) return MD_REJECTED;
    int reference=field(j,op,"参照"), mode=field(j,op,"計算種別"), extra=field(j,op,"比較参照");
    bool revisit=str_is(j,field(j,op,"演算"),"根拠選択再判断");
    bool public_lookup=str_is(j,mode,"公開照会");
    bool corroborate=(ctx->input_profile->surface.c70_revision >= 14) && str_is(j,mode,"独立資料");
    if (!object_size(j,op,2u+(size_t)(mode>=0)+(size_t)(extra>=0)) ||
        !kind(j,reference,MD_JSON_OBJECT)) return MD_REJECTED;
    int type=field(j,reference,"種別");
    if (revisit) {
        if ((mode>=0 && (!(ctx->input_profile->surface.c70_revision >= 39) || !public_lookup || extra<0)) ||
            !str_is(j,type,"判断")) return MD_REJECTED;
    } else if (extra>=0 || (mode>=0 && !public_lookup && !corroborate) ||
               (!str_is(j,type,"原文") && !str_is(j,type,"資料"))) return MD_REJECTED;
    ChatSource question={0};
    MdJson previous;
    int before=-1, continued=-1;
    const char *basis=ctx->jid;
    if (revisit) {
        int node=field(j,reference,"識別");
        const char *wanted=identifier_node(j,node);
        if (!object_size(j,reference,1u+(size_t)(node>=0)) || (node>=0 && !wanted)) return MD_REJECTED;
        wanted=chat_recheck_target(ctx,wanted,details);
        const MdRecorded *prior=research_previous(ctx,wanted,&previous);
        if (prior) before=field(&previous,field(&previous,0,"本体"),"選択問題");
        if (before<0 || !research_subject(ctx,&previous,before,&question) ||
            (public_lookup && (!question.literal || !research_offered_lookup(&previous,before)))) {
            *reason="RESEARCH_QUESTION_UNAVAILABLE";
            return MD_OK;
        }
        basis=identifier_node(&previous,field(&previous,before,"初期判断"));
        continued=field(&previous,before,"追加資料");
        corroborate=(ctx->input_profile->surface.c70_revision >= 14) && str_is(&previous,field(&previous,before,"候補判定"),"独立資料");
        use_judgment(details,prior->id);
        if (!question.literal) details->document_id=question.id;
    } else {
        MdStatus status=chat_source(ctx,j,reference,&question,details,reason);
        if (status!=MD_OK || !question.text) return status;
        if (public_lookup && !question.literal) return MD_REJECTED;
    }

    const char *text=question.text+question.begin;
    size_t length=question.end-question.begin;
    ResearchScopes scopes;
    scopes.alias_count=scopes.context_count=0;
    scopes.declared=false;
    size_t question_scope=SIZE_MAX, question_body=0;
    bool bind_scopes=ctx->input_profile->surface.c70_revision >= 121;
    if (bind_scopes) {
        MdRelDocStatus status=research_scope_read(&scopes,text,length,RESEARCH_SOURCE_LIMIT,
                                                  &question_scope,&question_body);
        if (status!=MD_REL_DOC_OK) {
            *reason=status==MD_REL_DOC_LIMIT ? "SPECIALIZED_RESOURCE_LIMIT" : "RESEARCH_SCOPE_UNRESOLVED";
            return MD_OK;
        }
    }
    if (!scopes.declared && !revisit && !public_lookup && !corroborate && mode<0 && extra<0) {
        MdMathResult exact={0};
        const char *science_reason=NULL;
        bool solved=false;
        MdStatus numeric=evaluate_science_choice_source(ctx,&question,details,&exact,
                                                         &science_reason,&solved);
        if (numeric!=MD_OK) return numeric;
        if (solved) {
            *result=exact;
            *reason=science_reason;
            return MD_OK;
        }
    }
    char digest[65];
    if (!basis || !md_artifact_sha256(text,length,digest)) return MD_ERROR;
    if (revisit && !str_is(&previous,field(&previous,before,"問題SHA256"),digest)) return MD_ERROR;
    size_t choice_offset=question.begin+question_body;
    text+=question_body;
    length-=question_body;
    MdScienceEvidenceQuestion local;
    const MdScienceEvidenceQuestion *compiled=&local;
    struct MdChoiceMemo *memo=ctx->rechecking || question_body ? NULL : ctx->choice_memo;
    MdChoiceGrammar grammar=(ctx->input_profile->surface.c70_revision >= 43) ? MD_CHOICE_ROLE_SELECTORS :
                            (ctx->input_profile->surface.c70_revision >= 40) ? MD_CHOICE_COMPOSED :
                            (ctx->input_profile->surface.c70_revision >= 14) ? MD_CHOICE_CONVERSATIONAL :
                            (ctx->input_profile->surface.c70_revision >= 12) ? MD_CHOICE_RELATIONS : MD_CHOICE_PROPOSITIONS;
    if (memo && memo->question && memo->grammar==grammar && !strcmp(memo->sha256,digest)) compiled=memo->question;
    else {
        if (!md_science_evidence_prepare(text,length,grammar,&local)) {
            *reason="RESEARCH_FORM_UNRESOLVED";
            return MD_OK;
        }
        if (memo && !memo->question) {
            memo->question=malloc(sizeof *memo->question);
            if (!memo->question) return MD_ERROR;
            *memo->question=local;
            memo->grammar=grammar;
            memcpy(memo->sha256,digest,sizeof digest);
            compiled=memo->question;
        }
    }

    const MdRecorded *records[RESEARCH_SOURCE_LIMIT];
    const MdRecorded *carried[RESEARCH_WEB_LIMIT];
    size_t total=0, retained=0;
    if (continued>=0 && !kind(&previous,continued,MD_JSON_ARRAY)) return MD_ERROR;
    if (continued>=0) for (int i=previous.nodes[continued].child;i>=0;i=previous.nodes[i].next) {
        const char *id=identifier_node(&previous,i);
        const MdRecorded *r=id ? record_by_id(ctx->records,ctx->count,id) : NULL;
        if (!r || r->kind!=MD_SAVE_EVIDENCE) continue;
        if (retained==RESEARCH_WEB_LIMIT || !research_add_source(r,records,&total)) return MD_ERROR;
        carried[retained++]=r;
    }
    if (extra>=0) {
        const char *id=identifier_node(j,field(j,extra,"識別"));
        if (!id || !object_size(j,extra,2u) || !str_is(j,field(j,extra,"種別"),"資料")) return MD_REJECTED;
        const MdRecorded *r=record_by_id(ctx->records,ctx->count,id);
        if (!r || r->kind!=MD_SAVE_EVIDENCE || !strcmp(question.id,r->id) ||
            md_attachment_binary_only(r->attachment_kind)) {
            *reason="RESEARCH_SOURCE_UNAVAILABLE";
            return MD_OK;
        }
        size_t old=total;
        if (!research_add_source(r,records,&total) || (old!=total && retained==RESEARCH_WEB_LIMIT)) {
            *reason="SPECIALIZED_RESOURCE_LIMIT";
            return MD_OK;
        }
        if (old!=total) carried[retained++]=r;
    }
    const MdRecorded *attachments[DOCUMENT_COLLECTION_LIMIT];
    const char *attachment_reason=NULL;
    size_t count=0;
    MdStatus status=attached_records(ctx,false,attachments,&count,&attachment_reason);
    if (status!=MD_OK) return status;
    if (attachment_reason && !strcmp(attachment_reason,"SPECIALIZED_RESOURCE_LIMIT")) {
        *reason=attachment_reason;
        return MD_OK;
    }
    for (size_t i=count;i!=0;--i) {
        const MdRecorded *r=attachments[i-1u];
        if (!strcmp(question.id,r->id) || md_attachment_binary_only(r->attachment_kind)) continue;
        if (!research_add_source(r,records,&total)) {
            *reason="SPECIALIZED_RESOURCE_LIMIT";
            return MD_OK;
        }
    }

    char anchor[161];
    size_t anchor_bytes=compiled->anchor.end-compiled->anchor.begin;
    bool has_anchor=!(ctx->input_profile->surface.c70_revision >= 39) && anchor_bytes && compiled->anchor.end<=length && anchor_bytes<sizeof anchor;
    if (has_anchor) {
        memcpy(anchor,text+compiled->anchor.begin,anchor_bytes);
        anchor[anchor_bytes]='\0';
    }
    ResearchProof proof[MD_SCIENCE_EVIDENCE_LIMIT]={0};
    ResearchRelations relations={0};
    ResearchOrigins origins={0};
    MdRelSourceQuery queries[MD_REL_SOURCE_QUERY_LIMIT];
    size_t choices[MD_REL_SOURCE_QUERY_LIMIT], query_count=0;
    if ((ctx->input_profile->surface.c70_revision >= 12)) for (size_t i=0;i<compiled->count;++i) {
        if (!compiled->options[i].relation_bytes) continue;
        if (query_count==MD_REL_SOURCE_QUERY_LIMIT) return MD_ERROR;
        queries[query_count]=(MdRelSourceQuery){compiled->options[i].relation,compiled->options[i].relation_bytes};
        choices[query_count++]=i;
    }
    if (corroborate && query_count!=compiled->count) {
        *reason="RESEARCH_FORM_UNRESOLVED";
        return MD_OK;
    }
    bool rankable=(ctx->input_profile->surface.c70_revision >= 43) && !public_lookup && query_count==compiled->count;
    bool track_origins=corroborate || rankable;
    bool match_body=track_origins && ctx->input_profile->surface.c70_revision >= 120;
    for (size_t k=0;k<total;++k) {
        ChatSource source={0};
        MdScienceEvidenceMatch matches[MD_SCIENCE_EVIDENCE_LIMIT];
        if (!read_attached_source(ctx,records[k],&source)) return MD_ERROR;
        if (!source.length) continue;
        if (track_origins && !research_origin(&source,origins.identity[k])) return MD_ERROR;
        origins.confidence[k]=source.has_confidence ? source.confidence : MD_DOCUMENT_CONFIDENCE_MAX;
        ResearchSourcePass pass={.relations=query_count ? &relations : NULL,
                                 .origins=track_origins ? &origins : NULL,
                                 .scopes=bind_scopes ? &scopes : NULL,
                                 .record=(size_t)(records[k]-ctx->records),.slot=k,
                                 .rated=source.has_confidence};
        if (!research_match_source(compiled,has_anchor ? anchor : NULL,(ctx->input_profile->surface.c70_revision >= 39) ? text : NULL,length,
                                   &source,matches,query_count || bind_scopes ? &pass : NULL,
                                   match_body ? origins.content[k] : NULL)) {
            *reason=relations.limited ? "SPECIALIZED_RESOURCE_LIMIT" : "RESEARCH_SOURCE_UNRESOLVED";
            return MD_OK;
        }
        for (size_t i=0;i<compiled->count;++i) {
            if ((ctx->input_profile->surface.c70_revision >= 12) && compiled->options[i].relation_bytes) continue;
            if (!proof[i].support && matches[i].support.end>matches[i].support.begin) {
                proof[i].support=records[k];
                proof[i].positive=matches[i].support;
            }
            if (!proof[i].refutation && matches[i].refutation.end>matches[i].refutation.begin) {
                proof[i].refutation=records[k];
                proof[i].negative=matches[i].refutation;
            }
        }
    }
    if (track_origins) research_origin_groups(&origins,total);
    bool scope_unresolved=false;
    char bound_queries[MD_REL_SOURCE_QUERY_LIMIT][MD_SCIENCE_RELATION_WIRE_CAP];
    if (scopes.declared) {
        memset(proof,0,sizeof proof);
        bool bound=false;
        if (query_count==compiled->count) {
            MdRelStatus bound_status=research_bind_queries(&scopes,question_scope,queries,query_count,
                                                           bound_queries,&bound);
            if (bound_status==MD_REL_LIMIT) {
                *reason="SPECIALIZED_RESOURCE_LIMIT";
                return MD_OK;
            }
            if (bound_status!=MD_REL_OK) return MD_ERROR;
        }
        scope_unresolved=!bound;
    }
    bool score_direct=!scope_unresolved && rankable && (corroborate || origins.rated_facts);
    MdRelDirectMatches direct={.opposite=compiled->negative_question,
                              .script_components=(ctx->input_profile->surface.c70_revision >= 44),
                              .exact_terms=scopes.declared};
    MdRelStatus closure=scope_unresolved ? MD_REL_OK :
        research_relation_support(ctx,compiled,queries,choices,query_count,
                                  &relations,proof,details,score_direct ? &direct : NULL);
    if (closure==MD_REL_LIMIT) {
        *reason="SPECIALIZED_RESOURCE_LIMIT";
        return MD_OK;
    }
    if (closure!=MD_REL_OK) return MD_ERROR;
    if (score_direct && !corroborate)
        corroborate=research_has_rated_support(&direct,query_count,relations.count,origins.rated_facts);
    bool ranked=rankable && corroborate;
    bool relation_selection=(ctx->input_profile->surface.c70_revision >= 12) && compiled->relation_selection;
    size_t selected=0,supports=0,open=0;
    bool conflict=false, corroborated=false;
    unsigned best=0, second=0;
    for (size_t i=0;i<compiled->count;++i) {
        if (corroborate)
            proof[i].direct=research_corroboration(&origins,total,proof[i].direct_facts,
                                                  ranked ? direct.strength[i] : NULL);
        if (ranked && !proof[i].negative_facts) proof[i].negative_facts=direct.refutation[i];
        bool support=proof[i].support || proof[i].positive_facts || proof[i].direct.score;
        bool refutation=proof[i].refutation || proof[i].negative_facts;
        if (research_unresolved(&proof[i])) ++open;
        if (proof[i].scope_conflict || (support && refutation)) conflict=true;
        if (support) {if (!corroborate) selected=i;++supports;}
        if (!corroborate) continue;
        unsigned score=ranked ? proof[i].direct.score :
                       support ? research_direct_score(proof[i].direct.count) : 0;
        if (score>best) { second=best; best=score; selected=i; }
        else if (score>second) second=score;
    }
    if (corroborate) {
        size_t minimum=relation_selection ? 1u : 2u;
        unsigned threshold=ranked ? 60u*MD_REL_MATCH_SCALE : research_direct_score(minimum);
        unsigned margin=15u*MD_REL_MATCH_SCALE;
        bool eligible=best>=threshold && (!ranked || proof[selected].direct.count>=minimum);
        corroborated=eligible && best-second>=margin;
        if (eligible && !corroborated) conflict=true;
    }

    MdWriter evidence={result->evidence,0,sizeof result->evidence,true};
    md_write(&evidence,"{\"初期判断\":"); md_quote_n(&evidence,basis,strlen(basis));
    md_write(&evidence,",\"原資料\":"); md_quote_n(&evidence,question.id,strlen(question.id));
    write_language_span(&evidence,"問題位置",(MdChatSpan){question.begin,question.end});
    md_write(&evidence,",\"問題SHA256\":"); md_quote_n(&evidence,digest,64u);
    md_write(&evidence,",\"追加資料\":[");
    for (size_t i=0;i<retained;++i) {
        if (i) md_write(&evidence,",");
        md_quote_n(&evidence,carried[i]->id,strlen(carried[i]->id));
    }
    md_write(&evidence,"]");
    if (corroborate) md_write(&evidence,",\"候補判定\":\"独立資料\"");
    else if (relation_selection) md_write(&evidence,",\"候補判定\":\"関係\"");
    bool can_lookup=!scope_unresolved && public_lookup && open && !conflict && supports<2u &&
                    (!relation_selection || !supports);
    if (can_lookup && !(ctx->input_profile->surface.c70_revision >= 39) && has_anchor) {
        md_write(&evidence,",\"探索語\":");
        md_quote_n(&evidence,anchor,anchor_bytes);
    }
    size_t lookup_bytes=0;
    md_write(&evidence,",\"候補\":[");
    for (size_t i=0;i<compiled->count;++i) {
        if (i) md_write(&evidence,",");
        char label=(char)('A'+i);
        md_write(&evidence,"{\"記号\":"); md_quote_n(&evidence,&label,1u);
        MdJsonSpan span=compiled->options[i].span;
        write_language_span(&evidence,"候補位置",(MdChatSpan){choice_offset+span.begin,choice_offset+span.end});
        MdJsonSpan lookup=compiled->options[i].anchor;
        if ((ctx->input_profile->surface.c70_revision >= 39) && can_lookup && retained<RESEARCH_WEB_LIMIT &&
            research_unresolved(&proof[i]) && research_lookup_title(lookup,length)) {
            size_t start=evidence.len;
            write_language_span(&evidence,"探索位置",(MdChatSpan){choice_offset+lookup.begin,
                                                                  choice_offset+lookup.end});
            lookup_bytes+=evidence.len-start;
        }
        if (proof[i].scope_conflict && (!proof[i].positive_facts || !proof[i].negative_facts))
            md_write(&evidence,",\"関係競合\":true");
        if (corroborate) {
            char quantity[48];
            int written=snprintf(quantity,sizeof quantity,",\"独立支持数\":%zu",proof[i].direct.count);
            if (written<0 || (size_t)written>=sizeof quantity) evidence.ok=false;
            else md_write(&evidence,quantity);
            if (ranked) {
                char score[64];
                unsigned points=proof[i].direct.score;
                int bytes=snprintf(score,sizeof score,",\"独立支持点\":%u.%08u",
                                    points/RESEARCH_SCORE_SCALE,points%RESEARCH_SCORE_SCALE);
                if (bytes<0 || (size_t)bytes>=sizeof score) evidence.ok=false;
                else md_write(&evidence,score);
            }
            if (proof[i].direct.count) {
                md_write(&evidence,",\"独立根拠\":[");
                for (size_t k=0;k<proof[i].direct.count && k<RESEARCH_CORROBORATIONS;++k) {
                    if (k) md_write(&evidence,",");
                    if (!write_research_witness(ctx,&evidence,records[proof[i].direct.source[k]],proof[i].direct.position[k]))
                        evidence.ok=false;
                }
                md_write(&evidence,"]");
            }
        } else if (proof[i].support || proof[i].positive_facts) {
            md_write(&evidence,",\"支持\":");
            bool written=proof[i].support ?
                write_research_witness(ctx,&evidence,proof[i].support,proof[i].positive) :
                write_research_relation(ctx,&evidence,&relations,proof[i].positive_facts);
            if (!written) evidence.ok=false;
        }
        if (proof[i].refutation || proof[i].negative_facts) {
            md_write(&evidence,",\"反証\":");
            bool written=proof[i].refutation ?
                write_research_witness(ctx,&evidence,proof[i].refutation,proof[i].negative) :
                write_research_relation(ctx,&evidence,&relations,proof[i].negative_facts);
            if (!written) evidence.ok=false;
        }
        md_write(&evidence,"}");
    }
    md_write(&evidence,"]}");
    if (!evidence.ok || evidence.len-lookup_bytes>3900u) {
        *reason="SPECIALIZED_RESOURCE_LIMIT";
        return MD_OK;
    }
    details->research=result->evidence;
    for (size_t i=0;i<total;++i) details->source_ids[i]=records[i]->id;
    if (scope_unresolved) *reason="RESEARCH_SCOPE_UNRESOLVED";
    else if (conflict || (!corroborate && supports>1u)) *reason="RESEARCH_EVIDENCE_CONFLICT";
    else if (corroborate ? !corroborated : open && (!relation_selection || !supports)) {
        const char *gate_reason=web_gate_reason(ctx,details);
        if (gate_reason) *reason=gate_reason;
        else {
            details->retrieval_pending=true;
            *reason="RESEARCH_MORE_EVIDENCE";
        }
    } else if (!supports) *reason="RESEARCH_NO_SUPPORTED_CHOICE";
    else {
        char label=(char)('A'+selected);
        MdJsonSpan span=compiled->options[selected].span;
        MdWriter w={details->quote,0,sizeof details->quote,true};
        md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"選択\":");
        md_quote_n(&w,&label,1u);
        md_write(&w,",\"選択肢\":");
        md_quote_n(&w,text+span.begin,span.end-span.begin);
        md_write(&w,"}}");
        return complete_specialized_block(ctx,details,result,&w,reason,"RESEARCH_EVIDENCE_SUFFICIENT");
    }
    return MD_OK;
}

enum { RELATION_DOCUMENT_LIMIT=8 };

typedef struct {
    ChatSource source;
    MdRelDocHeader scope;
    char digest[65];
    bool usable;
} ScopedRelationSource;

typedef struct {
    MdRelDocumentPremise claims[MD_REL_DOCUMENT_LIMIT];
    MdJsonSpan positions[MD_REL_DOCUMENT_LIMIT];
    uint32_t identities[MD_REL_DOCUMENT_LIMIT];
    size_t documents[MD_REL_DOCUMENT_LIMIT], count, document;
    bool allocation_failed;
} ScopedRelationClaims;

static bool scoped_document_label(const char *name,MdChatSpan wanted,const MdJsonNode *label)
{
    size_t bytes=wanted.end-wanted.begin, ceiling=label->text_len;
    if (bytes==ceiling && !memcmp(name+wanted.begin,label->text,bytes)) return true;
    if (ceiling<4u || bytes!=ceiling-4u || memcmp(name+wanted.begin,label->text,bytes))
        return false;
    const char *suffix=label->text+bytes;
    return suffix[0]=='.' && (suffix[1]=='t'||suffix[1]=='T') &&
           (suffix[2]=='x'||suffix[2]=='X') && (suffix[3]=='t'||suffix[3]=='T');
}

static bool collect_scoped_relation(void *opaque,const char *wire,size_t bytes,
                                    MdJsonSpan position,uint32_t identities)
{
    ScopedRelationClaims *found=opaque;
    if (found->count==MD_REL_DOCUMENT_LIMIT) return false;
    char *copy=malloc(bytes+1u);
    if (!copy) { found->allocation_failed=true; return false; }
    memcpy(copy,wire,bytes);
    copy[bytes]='\0';
    size_t at=found->count++;
    found->claims[at]=(MdRelDocumentPremise){copy,bytes};
    found->positions[at]=position;
    found->identities[at]=identities;
    found->documents[at]=found->document;
    return true;
}

static void scope_witnesses(const ScopedRelationClaims *set,const MdRelDocumentProof *proof,
                            MdTruth roles[MD_REL_DOCUMENT_LIMIT],uint32_t *masks)
{
    for (size_t i=0;i<set->count;++i) {
        MdTruth role=(MdTruth)((proof->support_used[i] ? MD_TRUTH_TRUE : 0) |
                               (proof->refutation_used[i] ? MD_TRUTH_FALSE : 0));
        if (role==MD_TRUTH_UNKNOWN) continue;
        size_t slot=set->documents[i];
        MdJsonSpan span=set->positions[i];
        masks[slot]|=set->identities[i];
        size_t k=0;
        for (;k<i;++k)
            if (roles[k]!=MD_TRUTH_UNKNOWN && set->documents[k]==slot &&
                set->positions[k].begin==span.begin && set->positions[k].end==span.end) break;
        roles[k]=(MdTruth)(roles[k] | role);
    }
}

static void write_scoped_proof(MdWriter *w,const ScopedRelationSource *docs,size_t count,
                               const ScopedRelationClaims *set,const MdTruth *roles,MdTruth polarity)
{
    md_write(w,"[");
    bool first=true;
    for (size_t slot=0;slot<count;++slot) {
        bool empty=true;
        for (size_t i=0;i<set->count;++i) {
            if (set->documents[i]!=slot || roles[i]!=polarity) continue;
            if (empty) {
                if (!first) md_write(w,",");
                first=false;
                empty=false;
                const char *id=docs[slot].source.id;
                md_write(w,"{\"資料ID\":"); md_quote_n(w,id,strlen(id));
                md_write(w,",\"原文位置列\":[");
            } else md_write(w,",");
            MdJsonSpan span=set->positions[i];
            char pair[48];
            int n=snprintf(pair,sizeof pair,"%zu,%zu",span.begin,span.end);
            if (n<0 || (size_t)n>=sizeof pair) {w->ok=false;return;}
            md_write(w,pair);
        }
        if (!empty) md_write(w,"]}");
    }
    md_write(w,"]");
}

static void write_scoped_declarations(MdWriter *w,const ScopedRelationSource *docs,
                                      size_t count,const uint32_t *masks)
{
    md_write(w,"[");
    bool first=true;
    for (size_t i=0;i<count;++i) {
        if (!masks[i]) continue;
        if (!first) md_write(w,",");
        first=false;
        const ChatSource *source=&docs[i].source;
        const MdRelDocHeader *scope=&docs[i].scope;
        char digest[65];
        if (!md_artifact_sha256(source->text,source->length,digest)) {w->ok=false;return;}
        md_write(w,"{\"資料ID\":");
        md_quote_n(w,source->id,strlen(source->id));
        md_write(w,",\"出所\":");
        md_quote_n(w,source->citation,strlen(source->citation));
        md_write(w,",\"内容SHA256\":");
        md_quote_n(w,digest,64u);
        write_language_span(w,"識別体系位置",(MdChatSpan){scope->system.witness.begin,scope->system.witness.end});
        write_language_span(w,"時点位置",(MdChatSpan){scope->time.witness.begin,scope->time.witness.end});
        write_language_span(w,"適用条件位置",(MdChatSpan){scope->condition.witness.begin,scope->condition.witness.end});
        md_write(w,",\"対象宣言位置\":[");
        bool first_identity=true;
        for (size_t k=0;k<scope->alias_count;++k) {
            if (!(masks[i] & (UINT32_C(1)<<k))) continue;
            if (!first_identity) md_write(w,",");
            first_identity=false;
            MdJsonSpan span=scope->aliases[k].id.witness;
            md_write(w,"{");
            char number[85];
            int len=snprintf(number,sizeof number,"\"開始\":%zu,\"終了\":%zu",span.begin,span.end);
            if (len<0 || (size_t)len>=sizeof number) {w->ok=false;return;}
            md_write(w,number);
            md_write(w,"}");
        }
        md_write(w,"]}");
    }
    md_write(w,"]");
}

static void write_scoped_candidates(MdWriter *writer,const ScopedRelationSource *docs,
                                     const ScopedRelationClaims *set,const MdRelDocumentReview *review)
{
    bool limited=review->candidates_limited;
    size_t emitted=0;
    char content[1000];
    MdWriter candidates={content,0,sizeof content,true};
    if (writer->len>3000u) limited|=review->candidate_count!=0u;
    else {
        for (size_t i=0;i<review->candidate_count;++i) {
            const MdRelDocumentCandidate *candidate=&review->candidates[i];
            if (candidate->source>=set->count) {writer->ok=false;return;}
            const ChatSource *source=&docs[set->documents[candidate->source]].source;
            MdJsonSpan span=set->positions[candidate->source];
            const char *verdict=candidate->truth==MD_TRUTH_FALSE ? "反証" :
                                candidate->truth==MD_TRUTH_CONFLICT ? "矛盾" : "未確定";
            char item[900];
            MdWriter row={item,0,sizeof item,true};
            md_write(&row,"{\"資料ID\":"); md_quote_n(&row,source->id,strlen(source->id));
            md_write(&row,",\"出所\":"); md_quote_n(&row,source->citation,strlen(source->citation));
            write_language_span(&row,"原文位置",(MdChatSpan){span.begin,span.end});
            if (span.end<=source->length && span.end>span.begin && span.end-span.begin<=240u) {
                md_write(&row,",\"原文\":");
                md_quote_n(&row,source->text+span.begin,span.end-span.begin);
            }
            md_write(&row,",\"前件判定\":"); md_quote_n(&row,verdict,strlen(verdict));
            md_write(&row,",\"位置づけ\":\"この規則を用いる場合の確認候補\"}");
            if (!row.ok || row.len+1u>=candidates.cap-candidates.len) {limited=true;break;}
            if (emitted) md_write(&candidates,",");
            md_write(&candidates,item);
            ++emitted;
        }
    }
    if (emitted) {
        md_write(writer,",\"不足候補\":["); md_write(writer,content); md_write(writer,"]");
    }
    if (limited) md_write(writer,",\"不足候補制限\":true");
}

static const char *document_trace_operation(MdRelTraceOperation operation)
{
    switch (operation) {
        case MD_REL_TRACE_DOCUMENT: return "資料前提";
        case MD_REL_TRACE_CONDITION: return "条件適用";
        case MD_REL_TRACE_AND_INTRO: return "連言導入";
        case MD_REL_TRACE_AND_ELIM: return "連言除去";
        case MD_REL_TRACE_OR_INTRO: return "選言導入";
        case MD_REL_TRACE_QUERY_ASSUME: return "仮定";
        case MD_REL_TRACE_CASE_ASSUME: return "場合の仮定";
        case MD_REL_TRACE_IF_INTRO: return "含意導入";
        case MD_REL_TRACE_OR_ELIM: return "場合分け";
        case MD_REL_TRACE_ALL_INSTANCE: return "全称具体化";
        case MD_REL_TRACE_LOCAL_WITNESS: return "存在の局所証人";
        case MD_REL_TRACE_EXISTS_INTRO: return "存在導入";
        case MD_REL_TRACE_ALL_INTRO: return "全称導入";
        case MD_REL_TRACE_NEGATIVE_OR: return "否定変換";
        default: return NULL;
    }
}

typedef struct {
    char key[65];
    char *text;
    size_t bytes;
    bool predicate;
} DocumentTraceLabel;

typedef struct {
    DocumentTraceLabel *entries;
    size_t count,capacity;
    bool limited;
} DocumentTraceLabels;

static bool collect_document_label(void *context,const char key[65],const char *label,size_t label_bytes,
                                   const char *suffix,const char *time,size_t time_bytes,bool predicate)
{
    DocumentTraceLabels *labels=context;
    if (labels->limited) return true;
    for (size_t i=0;i<labels->count;++i) {
        const DocumentTraceLabel *entry=&labels->entries[i];
        if (entry->predicate==predicate && !strcmp(entry->key,key)) return true;
    }
    if (labels->count==labels->capacity) {
        const size_t limit=2u*MD_REL_DOC_LOCAL_NAME_LIMIT;
        size_t capacity=labels->capacity ? 2u*labels->capacity : 16u;
        if (capacity>limit) { labels->limited=true; return true; }
        DocumentTraceLabel *entries=realloc(labels->entries,capacity*sizeof *entries);
        if (!entries) { labels->limited=true; return true; }
        labels->entries=entries;
        labels->capacity=capacity;
    }
    size_t suffix_bytes=suffix ? strlen(suffix) : 0;
    size_t bytes=label_bytes+suffix_bytes+(time_bytes ? time_bytes+2u : 0u);
    char *text=malloc(bytes+1u);
    if (!text) { labels->limited=true; return true; }
    memcpy(text,label,label_bytes);
    if (suffix_bytes) memcpy(text+label_bytes,suffix,suffix_bytes);
    if (time_bytes) {
        text[label_bytes+suffix_bytes]='[';
        memcpy(text+label_bytes+suffix_bytes+1u,time,time_bytes);
        text[bytes-1u]=']';
    }
    text[bytes]='\0';
    DocumentTraceLabel *entry=&labels->entries[labels->count++];
    memcpy(entry->key,key,sizeof entry->key);
    entry->text=text;
    entry->bytes=bytes;
    entry->predicate=predicate;
    return true;
}

static const char *find_document_label(void *context,const char *key,bool predicate,size_t *bytes)
{
    const DocumentTraceLabels *labels=context;
    for (size_t i=0;i<labels->count;++i) {
        const DocumentTraceLabel *entry=&labels->entries[i];
        if (entry->predicate!=predicate || strcmp(entry->key,key)) continue;
        *bytes=entry->bytes;
        return entry->text;
    }
    return NULL;
}

static void write_document_index(MdWriter *w,size_t index)
{
    char number[32];
    int length=snprintf(number,sizeof number,"%zu",index);
    if (length<0 || (size_t)length>=sizeof number) w->ok=false;
    else md_write(w,number);
}

static bool write_document_trace(MdWriter *w,const ScopedRelationSource *docs,const ScopedRelationClaims *claims,
                                 const MdRelDocumentTrace *trace,MdTruth truth,const size_t *document_numbers)
{
    if (trace->support>trace->count || trace->refutation>trace->count ||
        (trace->support!=0)!=((truth & MD_TRUTH_TRUE)!=0) ||
        (trace->refutation!=0)!=((truth & MD_TRUTH_FALSE)!=0)) return false;
    md_write(w,",\"導出\":{\"支持根\":"); write_document_index(w,trace->support);
    md_write(w,",\"反証根\":"); write_document_index(w,trace->refutation);
    md_write(w,",\"工程\":[");
    for (size_t i=0;i<trace->count && w->ok;++i) {
        const MdRelTraceNode *node=&trace->nodes[i];
        const char *operation=document_trace_operation(node->operation);
        bool material=node->operation==MD_REL_TRACE_DOCUMENT;
        if (!operation || !node->formula || !*node->formula || node->scope>i ||
            (material ? node->source>=claims->count : node->source!=MD_REL_DOCUMENT_LIMIT)) return false;
        if (i) md_write(w,",");
        md_write(w,"{\"工程\":"); write_document_index(w,i+1u);
        md_write(w,",\"作用\":"); md_quote_n(w,operation,strlen(operation));
        md_write(w,",\"命題\":"); md_quote_n(w,node->formula,strlen(node->formula));
        md_write(w,",\"依存工程\":[");
        for (size_t p=0;p<node->parent_count;++p) {
            size_t parent=node->parents[p];
            if (!parent || parent>i) return false;
            if (p) md_write(w,",");
            write_document_index(w,parent);
        }
        md_write(w,"]");
        if (material) {
            MdJsonSpan position=claims->positions[node->source];
            size_t document=claims->documents[node->source];
            const ChatSource *source=&docs[document].source;
            if (position.begin>=position.end || position.end>source->length) return false;
            size_t document_number=document_numbers ? document_numbers[document] : document+1u;
            if (!document_number) return false;
            md_write(w,",\"前提資料\":["); write_document_index(w,document_number);
            md_write(w,","); write_document_index(w,position.begin);
            md_write(w,","); write_document_index(w,position.end);
            md_write(w,"],\"原文\":");
            md_quote_n(w,source->text+position.begin,position.end-position.begin);
        }
        if (node->scope) {
            md_write(w,",\"仮定範囲\":"); write_document_index(w,node->scope);
        }
        md_write(w,"}");
    }
    md_write(w,"]}");
    return true;
}

static bool document_evidence_fits(const MdWriter *writer,MdJson *parsed)
{
    return writer->ok && writer->len<=4800u && md_json_parse(parsed,writer->buf,writer->len) &&
           parsed->count<=MD_JSON_NODES-86u;
}

static bool finish_document_trace(MdWriter *writer,const ScopedRelationSource *docs,const ScopedRelationClaims *claims,
                                  const MdRelDocumentTrace *trace,MdTruth truth)
{
    MdWriter base=*writer;
    if (!trace->limited) {
        if (!write_document_trace(writer,docs,claims,trace,truth,NULL)) return false;
        md_write(writer,"}");
        MdJson record;
        if (document_evidence_fits(writer,&record)) return true;
        *writer=base;
        writer->buf[writer->len]='\0';
    }
    md_write(writer,",\"工程制限\":true}");
    return true;
}

typedef struct {
    MdRelDocIssue kind;
    MdJsonSpan raw;
    size_t document;
} ScopedDocumentIssue;

typedef struct {
    ScopedDocumentIssue entries[128];
    size_t count, document;
    bool limited;
} ScopedDocumentIssues;

static void collect_document_issue(void *context,MdRelDocIssue kind,MdJsonSpan raw)
{
    ScopedDocumentIssues *issues=context;
    if (issues->count==sizeof issues->entries/sizeof issues->entries[0]) {
        issues->limited=true;
        return;
    }
    issues->entries[issues->count++]=(ScopedDocumentIssue){kind,raw,issues->document};
}

static const char *document_issue_label(MdRelDocIssue issue)
{
    switch (issue) {
        case MD_REL_DOC_ISSUE_HEADING: return "見出し";
        case MD_REL_DOC_ISSUE_UNREAD: return "解釈不能";
        case MD_REL_DOC_ISSUE_PRECEDING_CONDITION: return "後続例外の作用域未確定";
        case MD_REL_DOC_ISSUE_UNADOPTED_EXCEPTION: return "例外節を採用しない";
        case MD_REL_DOC_ISSUE_INLINE_EXCEPTION: return "例外付き記載を採用しない";
    }
    return NULL;
}

static bool write_document_explanation(MdWriter *w,const ScopedRelationSource *docs,size_t count,
                                       const bool *scanned,const ScopedRelationClaims *claims,
                                       const MdRelDocumentTrace *trace,MdTruth truth,
                                       const ScopedDocumentIssues *issues)
{
    if (!trace->count && !trace->limited && !issues->count) return true;
    size_t document_numbers[RELATION_DOCUMENT_LIMIT]={0}, source_count=0;
    md_write(w,",\"資料説明\":{\"資料出典\":[");
    for (size_t i=0;i<count;++i) {
        if (!scanned[i]) continue;
        const ChatSource *source=&docs[i].source;
        if (source_count) md_write(w,",");
        document_numbers[i]=++source_count;
        md_write(w,"{\"資料ID\":"); md_quote_n(w,source->id,strlen(source->id));
        md_write(w,",\"出所\":"); md_quote_n(w,source->citation,strlen(source->citation));
        md_write(w,",\"内容SHA256\":"); md_quote_n(w,docs[i].digest,64u);
        md_write(w,"}");
    }
    md_write(w,"]");
    if (trace->limited) md_write(w,",\"工程制限\":true");
    else if (trace->count && !write_document_trace(w,docs,claims,trace,truth,document_numbers)) return false;
    if (issues->count) {
        md_write(w,",\"未採用原文\":[");
        for (size_t i=0;i<issues->count && w->ok;++i) {
            const ScopedDocumentIssue *issue=&issues->entries[i];
            if (issue->document>=count || !document_numbers[issue->document]) return false;
            const ChatSource *source=&docs[issue->document].source;
            const char *label=document_issue_label(issue->kind);
            MdJsonSpan raw=issue->raw;
            if (!label || raw.begin>=raw.end || raw.end>source->length) return false;
            if (i) md_write(w,",");
            md_write(w,"{\"資料番号\":"); write_document_index(w,document_numbers[issue->document]);
            md_write(w,",\"原文位置\":["); write_document_index(w,raw.begin);
            md_write(w,","); write_document_index(w,raw.end);
            md_write(w,"],\"分類\":"); md_quote_n(w,label,strlen(label));
            md_write(w,",\"原文\":"); md_quote_n(w,source->text+raw.begin,raw.end-raw.begin);
            md_write(w,"}");
        }
        md_write(w,"]");
    }
    md_write(w,"}");
    return true;
}

typedef struct {
    MdWriter text;
    char *allocated;
    bool expandable;
} DocumentWriter;

/* Retry only the current serialization. Its source and proof are still in scope. */
static bool retry_document_write(DocumentWriter *document,size_t start)
{
    MdWriter *w=&document->text;
    const size_t limit=MD_STRUCTURED_REPORT_LIMIT+1u;
    if (w->ok || !document->expandable || w->cap>=limit) return false;
    size_t capacity=w->cap>limit/2u ? limit : w->cap*2u;
    bool was_inline=document->allocated==NULL;
    char *grown=realloc(document->allocated,capacity);
    if (!grown) return false;
    if (was_inline) memcpy(grown,w->buf,start);
    grown[start]='\0';
    document->allocated=grown;
    *w=(MdWriter){grown,start,capacity,true};
    return true;
}

static MdStatus scoped_relation_verdict(const RequestContext *ctx,
                                        const MdRecorded *const *inputs,size_t count,size_t target,
                                        size_t begin,size_t end,const char *scope,const char *premise_set,
                                        DocumentWriter *base,DocumentWriter *full,MdTruth *truth,const char **reason)
{
    MdWriter *writer=&base->text;
    MdWriter *explanation=full ? &full->text : NULL;
    const bool single=count==1u, formal=premise_set!=NULL;
    const bool formal_trace=(ctx->input_profile->surface.c70_revision >= 29) && formal;
    const bool ordinary_trace=!formal && explanation && explanation->ok;
    const bool traced=formal_trace || ordinary_trace;
    const size_t record_start=writer->len;
    bool scanned[RELATION_DOCUMENT_LIMIT]={0};
    ScopedDocumentIssues issues={0};
    MdRelDocumentTrace trace={0};
    DocumentTraceLabels trace_labels={0};
    MdStatus status=MD_OK;
    ScopedRelationSource *docs=calloc(count,sizeof *docs);
    if (!docs) return MD_ERROR;
    ScopedRelationClaims set={0};
    size_t characters=0, skipped=0;
    for (size_t i=0;i<count;++i) {
        ScopedRelationSource *item=&docs[i];
        if (!read_attached_source(ctx,inputs[i],&item->source)) {status=MD_ERROR;goto finish;}
        for (size_t k=0;k<item->source.length;++k)
            if (((unsigned char)item->source.text[k] & 0xc0u)!=0x80u && ++characters>32000u) {
                *reason="SPECIALIZED_RESOURCE_LIMIT";goto finish;
            }
        MdRelDocStatus parsed=md_rel_doc_header(item->source.text,item->source.length,&item->scope);
        if ((single || formal) && parsed==MD_REL_DOC_INCOMPLETE)
            parsed=md_rel_doc_local_header(item->source.text,item->source.length,&item->scope);
        if (parsed==MD_REL_DOC_LIMIT) { *reason="SPECIALIZED_RESOURCE_LIMIT"; goto finish; }
        item->usable=parsed==MD_REL_DOC_OK;
        if (formal && (!item->usable || !item->scope.local)) {
            *reason="RELATION_DOCUMENT_FORMAL_UNREAD";
            goto finish;
        }
        if ((single || formal || (ordinary_trace && item->usable)) &&
            !md_artifact_sha256(item->source.text,item->source.length,item->digest)) {
            status=MD_ERROR; goto finish;
        }
        if (item->usable && (ctx->input_profile->surface.c70_revision >= 27))
            md_rel_doc_enable_extended_quantification(&item->scope);
        else if (item->usable && (ctx->input_profile->surface.c70_revision >= 26))
            md_rel_doc_enable_multiple_quantification(&item->scope);
        else if (item->usable && (ctx->input_profile->surface.c70_revision >= 17)) md_rel_doc_enable_quantification(&item->scope);
        if (item->usable && (ctx->input_profile->surface.c70_revision >= 22)) md_rel_doc_enable_nullary(&item->scope);
        if (item->usable && (ctx->input_profile->surface.c70_revision >= 23)) md_rel_doc_enable_attribution(&item->scope);
        if (item->usable && traced) md_rel_doc_enable_labels(&item->scope,collect_document_label,&trace_labels);
    }
    char set_digest[65];
    if (formal) {
        /* Bind exact names only inside this sealed premise set. Each document
           otherwise retains its own parser state and immutable proof origin. */
        char seal[RELATION_DOCUMENT_LIMIT*(MD_ID_LIMIT+68u)+64u];
        MdWriter manifest={seal,0,sizeof seal,true};
        md_write(&manifest,"document-premise-set.v1");
        for (size_t i=0;i<count;++i) {
            md_write(&manifest,"/"); md_write(&manifest,inputs[i]->id);
            md_write(&manifest,":"); md_write(&manifest,docs[i].digest);
        }
        if (!manifest.ok || !md_artifact_sha256(seal,manifest.len,set_digest)) {status=MD_ERROR;goto finish;}
        for (size_t i=0;i<count;++i) {
            if (md_rel_doc_set_premise_scope(&docs[i].scope,set_digest)) continue;
            status=MD_ERROR; goto finish;
        }
    }
    if (!docs[target].usable) { *reason="RELATION_DOCUMENT_SCOPE_UNRESOLVED";goto finish; }
    char goal[MD_REL_DOC_WIRE_CAP];
    size_t goal_bytes=0;
    uint32_t masks[RELATION_DOCUMENT_LIMIT]={0};
    MdRelDocStatus prepared=(ctx->input_profile->surface.c70_revision >= 15) ?
        md_rel_doc_formula_goal(&docs[target].scope,ctx->source+begin,end-begin,goal,&goal_bytes,&masks[target]) :
        md_rel_doc_goal(&docs[target].scope,ctx->source+begin,end-begin,goal,&goal_bytes,&masks[target]);
    if (prepared!=MD_REL_DOC_OK) {
        *reason=prepared==MD_REL_DOC_LIMIT ? "SPECIALIZED_RESOURCE_LIMIT" : "RELATION_DOCUMENT_QUERY_UNRESOLVED";
        goto finish;
    }

    size_t usable=0;
    bool eligible[RELATION_DOCUMENT_LIMIT]={0};
    for (size_t i=0;i<count;++i) {
        if (!docs[i].usable || (!formal && !single &&
            !md_rel_doc_scope_equal(&docs[target].scope,&docs[i].scope))) continue;
        set.document=i;
        if (ordinary_trace) {
            issues.document=i;
            md_rel_doc_enable_issues(&docs[i].scope,collect_document_issue,&issues);
        }
        scanned[i]=true;
        size_t omitted=0, before=set.count;
        MdRelDocStatus parsed=(ctx->input_profile->surface.c70_revision >= 15) ?
            md_rel_doc_each_formula(&docs[i].scope,collect_scoped_relation,&set,&omitted) :
            md_rel_doc_each(&docs[i].scope,collect_scoped_relation,&set,&omitted);
        if (set.allocation_failed) { status=MD_ERROR; goto finish; }
        if (parsed!=MD_REL_DOC_OK) {
            *reason=parsed==MD_REL_DOC_LIMIT ? "SPECIALIZED_RESOURCE_LIMIT" :
                    formal ? "RELATION_DOCUMENT_FORMAL_UNREAD" :
                    parsed==MD_REL_DOC_INVALID && docs[i].scope.quantifier_depth>1u ?
                    "RELATION_DOCUMENT_FORMULA_UNSUPPORTED" : "RELATION_DOCUMENT_SCOPE_UNRESOLVED";
            goto finish;
        }
        if (formal && (omitted || set.count==before)) {
            *reason="RELATION_DOCUMENT_FORMAL_UNREAD"; goto finish;
        }
        skipped+=omitted;
        if (set.count>before) ++usable;
        eligible[i]=i==target || set.count>before;
    }
    bool shared=false;
    for (size_t i=0;!formal && !single && i<count && !shared;++i) {
        if (!eligible[i]) continue;
        for (size_t k=0;k<i && !shared;++k)
            if (eligible[k] && md_rel_doc_share_id(&docs[k].scope,&docs[i].scope)) shared=true;
    }
    bool connected=formal ? usable==count : single ? usable==1u : usable>=2u && shared;
    MdRelDocumentProof proof={0};
    MdRelDocumentReview review={0};
    if (connected) {
        bool local=docs[target].scope.local;
        bool allow_nullary=local && (ctx->input_profile->surface.c70_revision >= 22);
        MdRelStatus evaluated=traced && !trace_labels.limited ?
            md_rel_support_document_review_traced(goal,goal_bytes,set.claims,set.count,
                docs[target].scope.quantifier_depth,allow_nullary,find_document_label,&trace_labels,&review,&trace) :
            (ctx->input_profile->surface.c70_revision >= 20) ?
            md_rel_support_document_review(goal,goal_bytes,set.claims,set.count,
                                           docs[target].scope.quantifier_depth,allow_nullary,&review) :
            ((ctx->input_profile->surface.c70_revision >= 17) && local) ?
            md_rel_support_document_quantified(goal,goal_bytes,set.claims,set.count,allow_nullary,&proof) :
            (ctx->input_profile->surface.c70_revision >= 15) ?
            md_rel_support_document_formula(goal,goal_bytes,set.claims,set.count,&proof) :
            md_rel_support_document(goal,goal_bytes,set.claims,set.count,&proof);
        if (evaluated==MD_REL_LIMIT) { *reason="SPECIALIZED_RESOURCE_LIMIT";goto finish; }
        if (evaluated!=MD_REL_OK) { status=MD_ERROR;goto finish; }
        if ((ctx->input_profile->surface.c70_revision >= 20)) proof=review.proof;
    }
    const char *label;
    switch (proof.truth) {
        case MD_TRUTH_TRUE: label="支持"; *reason="RELATION_DOCUMENT_SUPPORTED"; break;
        case MD_TRUTH_FALSE: label="反証"; *reason="RELATION_DOCUMENT_REFUTED"; break;
        case MD_TRUTH_CONFLICT: label="矛盾"; *reason="RELATION_DOCUMENT_CONFLICT"; break;
        default: label="未確定"; *reason="RELATION_DOCUMENT_UNRESOLVED"; break;
    }
    MdTruth roles[MD_REL_DOCUMENT_LIMIT]={0};
    scope_witnesses(&set,&proof,roles,masks);
    do {
        md_write(writer,"{\"判定\":"); md_quote_n(writer,label,strlen(label));
        md_write(writer,",\"照会資料\":"); md_quote_n(writer,inputs[target]->id,strlen(inputs[target]->id));
        md_write(writer,",\"資料接続\":"); md_write(writer,connected ? "true" : "false");
        if (formal) {
            md_write(writer,",\"資料範囲\":\"前提集合\",\"資料集合\":");
            md_quote_n(writer,premise_set,strlen(premise_set));
            md_write(writer,",\"資料集合SHA256\":");
            md_quote_n(writer,set_digest,64u);
            md_write(writer,",\"資料出典\":[");
            for (size_t i=0;i<count;++i) {
                const ChatSource *source=&docs[i].source;
                if (i) md_write(writer,",");
                md_write(writer,"{\"資料ID\":"); md_quote_n(writer,source->id,strlen(source->id));
                md_write(writer,",\"出所\":"); md_quote_n(writer,source->citation,strlen(source->citation));
                md_write(writer,",\"内容SHA256\":"); md_quote_n(writer,docs[i].digest,64u);
                md_write(writer,"}");
            }
            md_write(writer,"]");
        } else if (single) {
            const ChatSource *source=&docs[0].source;
            md_write(writer,",\"資料範囲\":"); md_quote_n(writer,scope,strlen(scope));
            md_write(writer,",\"出所\":");
            md_quote_n(writer,source->citation,strlen(source->citation));
            md_write(writer,",\"内容SHA256\":");
            md_quote_n(writer,docs[0].digest,64u);
        }
        write_language_span(writer,"問い位置",(MdChatSpan){begin,end});
        char counts[112];
        int written=snprintf(counts,sizeof counts,",\"対象資料数\":%zu,\"未抽出文数\":%zu",usable,skipped);
        if (written<0 || (size_t)written>=sizeof counts) writer->ok=false;
        else md_write(writer,counts);
        md_write(writer,",\"支持\":"); write_scoped_proof(writer,docs,count,&set,roles,MD_TRUTH_TRUE);
        md_write(writer,",\"反証\":"); write_scoped_proof(writer,docs,count,&set,roles,MD_TRUTH_FALSE);
        md_write(writer,",\"共通根拠\":"); write_scoped_proof(writer,docs,count,&set,roles,MD_TRUTH_CONFLICT);
        md_write(writer,",\"宣言根拠\":"); write_scoped_declarations(writer,docs,count,masks);
        if ((ctx->input_profile->surface.c70_revision >= 20) && connected) write_scoped_candidates(writer,docs,&set,&review);
        if (!(formal_trace && !explanation)) md_write(writer,"}");
    } while (retry_document_write(base,record_start));
    if (formal_trace && !explanation) {
        trace.limited|=trace_labels.limited;
        if (!finish_document_trace(writer,docs,&set,&trace,proof.truth)) { status=MD_ERROR; goto finish; }
    } else if (explanation && writer->ok) {
        if (issues.limited) explanation->ok=false;
        const size_t explanation_start=explanation->len;
        trace.limited|=connected && trace_labels.limited;
        if (explanation->ok) do {
            md_write(explanation,writer->buf+record_start);
            if (!explanation->ok) continue;
            --explanation->len; /* Replace the copied row's closing brace. */
            explanation->buf[explanation->len]='\0';
            bool serialized;
            if (formal_trace) {
                serialized=trace.limited || write_document_trace(explanation,docs,&set,&trace,proof.truth,NULL);
                if (trace.limited) md_write(explanation,",\"工程制限\":true");
            } else serialized=write_document_explanation(explanation,docs,count,scanned,&set,&trace,proof.truth,&issues);
            if (!serialized) { status=MD_ERROR; goto finish; }
            md_write(explanation,"}");
        } while (retry_document_write(full,explanation_start));
    }
    *truth=proof.truth;
finish:
    md_rel_document_trace_free(&trace);
    for (size_t i=0;i<trace_labels.count;++i) free(trace_labels.entries[i].text);
    free(trace_labels.entries);
    for (size_t i=0;i<set.count;++i) free((void *)set.claims[i].wire);
    free(docs);
    return status;
}

static void write_document_separator(DocumentWriter *document,const char *text)
{
    const size_t start=document->text.len;
    if (document->text.ok) do {
        md_write(&document->text,text);
    } while (retry_document_write(document,start));
}

static const char *document_verdict_label(bool collection,MdTruth truth)
{
    if (collection) return "資料別";
    switch (truth) {
        case MD_TRUTH_TRUE: return "支持";
        case MD_TRUTH_FALSE: return "反証";
        case MD_TRUTH_CONFLICT: return "矛盾";
        default: return "未確定";
    }
}

static void write_document_summary(MdWriter *summary,const MdWriter *base,bool formal,
                                    const char *label,bool compact)
{
    if (!compact) {
        md_write(summary,base->buf);
        if (summary->ok) summary->buf[--summary->len]='\0';
        return;
    }
    md_write(summary,"{\"判定\":"); md_quote_n(summary,label,strlen(label));
    if (formal) md_write(summary,",\"資料範囲\":\"前提集合\"");
}

static bool write_document_report_summary(MdWriter *small,const MdWriter *base,const MdWriter *report,
                                           bool formal,const char *label,bool base_fits,MdJson *verified)
{
    for (size_t pass=0;pass<(base_fits ? 2u : 1u);++pass) {
        small->len=0;
        small->ok=true;
        write_document_summary(small,base,formal,label,!base_fits || pass>0u);
        if (report->len>MD_STRUCTURED_REPORT_LIMIT ||
            !record_output_descriptor(small,md_document_report_name,report->buf,report->len)) small->ok=false;
        md_write(small,"}");
        if (document_evidence_fits(small,verified)) return true;
    }
    return false;
}

static bool write_document_limit_summary(MdWriter *small,const MdWriter *base,bool formal,
                                          const char *label,bool base_fits,MdJson *verified)
{
    small->len=0;
    small->ok=true;
    write_document_summary(small,base,formal,label,!base_fits);
    md_write(small,formal ? ",\"工程制限\":true}" : ",\"資料説明制限\":true}");
    if (document_evidence_fits(small,verified)) return true;
    if (!base_fits) return false;
    small->len=0;
    small->ok=true;
    write_document_summary(small,base,formal,label,true);
    md_write(small,formal ? ",\"工程制限\":true}" : ",\"資料説明制限\":true}");
    return document_evidence_fits(small,verified);
}

static MdStatus evaluate_scoped_relation(const RequestContext *ctx,const MdJson *j,int op,
                                         DecisionDetails *details,MdMathResult *result,const char **reason)
{
    if (!(ctx->input_profile->surface.c70_revision >= 13) || ctx->parts) return MD_REJECTED;
    int mode=field(j,op,"計算種別"), display=field(j,op,"表示");
    bool unique_formal=(ctx->input_profile->surface.c70_revision >= 29) && str_is(j,mode,"一資料前提");
    bool unique=unique_formal || str_is(j,mode,"唯一資料"), registered=str_is(j,mode,"登録資料");
    bool named_collection=(ctx->input_profile->surface.c70_revision >= 28) && str_is(j,mode,"指定資料別");
    bool collection=registered || named_collection;
    bool formal=unique_formal || str_is(j,mode,"前提集合");
    bool formal_named=formal && !unique_formal && field(j,op,"入力位置列")>=0;
    bool automatic=unique || registered || (formal && !formal_named);
    size_t fields=(formal ? (formal_named ? 4u : 3u) : (automatic ? 3u : 4u))+(size_t)(display>=0);
    if (!object_size(j,op,fields) || (formal && !(ctx->input_profile->surface.c70_revision >= 20)) ||
        (automatic && !(ctx->input_profile->surface.c70_revision >= 17)) || (display>=0 && !(ctx->input_profile->surface.c70_revision >= 28))) return MD_REJECTED;
    int question=field(j,op,"参照"), designation=field(j,op,"比較参照");
    size_t begin,end,name_begin=0,name_end=0,count=0;
    MdChatSpan names[RELATION_DOCUMENT_LIMIT];
    if (!object_size(j,question,2u) || !str_is(j,field(j,question,"種別"),"原文") ||
        !span_value(j,field(j,question,"原文位置"),ctx->source,ctx->source_len,&begin,&end) ||
        begin<ctx->begin || end>ctx->end ||
        (!automatic && (!input_spans(ctx,j,op,names,RELATION_DOCUMENT_LIMIT,&count) ||
                        (!(ctx->input_profile->surface.c70_revision >= 16) && count<2u))) ||
        (!automatic && !formal && !named_collection && (!object_size(j,designation,2u) ||
            !str_is(j,field(j,designation,"種別"),"原文") ||
            !span_value(j,field(j,designation,"原文位置"),ctx->source,ctx->source_len,&name_begin,&name_end) ||
            name_begin<ctx->begin || name_end>ctx->end)))
        return MD_REJECTED;
    const char *format=NULL;
    if (display>=0) {
        int style=field(j,display,"形式"), limit=field(j,display,"最大文字数"), issue=field(j,display,"問題");
        int locale=field(j,display,"言語");
        if (issue>=0) {
            if (!object_size(j,display,1u)) return MD_REJECTED;
            if (str_is(j,issue,"競合")) *reason="RELATION_DOCUMENT_DISPLAY_CONFLICT";
            else if (str_is(j,issue,"未対応")) *reason="RELATION_DOCUMENT_DISPLAY_UNSUPPORTED";
            else return MD_REJECTED;
            return MD_OK;
        }
        bool proof_style=(ctx->input_profile->surface.c70_revision >= 29) && formal && (str_is(j,style,"表") || str_is(j,style,"手順"));
        if ((style<0 && limit<0) || !object_size(j,display,(size_t)(style>=0)+(size_t)(limit>=0)+(size_t)(locale>=0)) ||
            (locale>=0 && (!(ctx->input_profile->surface.c70_revision >= 30) || limit<0 || !(str_is(j,locale,"ja") || str_is(j,locale,"en")))) ||
            (style>=0 && !(proof_style || str_is(j,style,"文") || str_is(j,style,"箇条書き") || str_is(j,style,"引用"))))
            return MD_REJECTED;
        if (limit>=0) {
            size_t maximum;
            if (!nonnegative_index(j,limit,MD_STRUCTURED_DISPLAY_LIMIT,&maximum) || maximum<100u) return MD_REJECTED;
            if (!(ctx->input_profile->surface.c70_revision >= 30)) {
                *reason="RELATION_DOCUMENT_DISPLAY_BUDGET_UNAVAILABLE";
                return MD_OK;
            }
            details->locale=locale>=0 ? j->nodes[locale].text : "ja";
            details->document_maximum=maximum;
        }
        if (style>=0) format=j->nodes[style].text;
    }
    size_t target=formal || named_collection ? 0u : count;
    for (size_t i=0;i<count;++i) {
        size_t len=names[i].end-names[i].begin;
        if (!len || len>256u) return MD_REJECTED;
        for (size_t k=0;k<i;++k)
            if (names[k].end-names[k].begin==len &&
                !memcmp(ctx->source+names[i].begin,ctx->source+names[k].begin,len)) {
                *reason="RELATION_DOCUMENT_AMBIGUOUS";
                return MD_OK;
            }
        if (len==name_end-name_begin &&
            !memcmp(ctx->source+names[i].begin,ctx->source+name_begin,len)) target=i;
    }
    if (!automatic && target==count) { *reason="RELATION_DOCUMENT_UNAVAILABLE"; return MD_OK; }

    const MdRecorded *visible[DOCUMENT_COLLECTION_LIMIT],*inputs[RELATION_DOCUMENT_LIMIT]={0};
    size_t available=ctx->count<ctx->turn ? ctx->count : ctx->turn-1u;
    if (automatic && ctx->rechecking) {
        /* Extend a saved selection within its original topic only. */
        available=ctx->turn-1u;
        while (available<ctx->count && !ctx->records[available].topic_break) ++available;
    }
    MdStatus status=MD_OK;
    if (!(ctx->input_profile->surface.c70_revision >= 16)) {
        status=attached_records(ctx,false,visible,&available,reason);
        if (status!=MD_OK || (*reason && !strcmp(*reason,"SPECIALIZED_RESOURCE_LIMIT"))) return status;
    }
    for (size_t i=0;i<available;++i) {
        /* Resolve explicitly named references without limiting unrelated stored material. */
        const MdRecorded *record=(ctx->input_profile->surface.c70_revision >= 16) ? &ctx->records[available-i-1u] : visible[i];
        if (record->topic_break) break;
        if (!record->active || record->kind!=MD_SAVE_EVIDENCE || !record->wire ||
            md_attachment_binary_only(record->attachment_kind)) continue;
        MdJson loaded;
        if (!md_json_parse(&loaded,record->wire,strlen(record->wire)) ||
            !header(&loaded,"根拠",record->id,ctx->scope)) return MD_ERROR;
        int body=field(&loaded,0,"本体");
        if (!str_is(&loaded,field(&loaded,body,"情報源区分"),"資料入力")) continue;
        MdDocumentView material;
        if (!md_document_read(&loaded,&material)) return MD_ERROR;
        if (material.projection>=0) continue;
        if (automatic) {
            if (unique && count) {
                details->source_ids[0]=inputs[0]->id;
                details->source_ids[1]=record->id;
                *reason="RELATION_DOCUMENT_UNIQUE_AMBIGUOUS";
                return MD_OK;
            }
            if (count==RELATION_DOCUMENT_LIMIT) {
                for (size_t k=0;k<count;++k) details->source_ids[k]=inputs[k]->id;
                details->source_ids[count]=record->id;
                *reason="SPECIALIZED_RESOURCE_LIMIT";
                return MD_OK;
            }
            inputs[count++]=record;
            continue;
        }
        for (size_t k=0;k<count;++k) {
            if (!scoped_document_label(ctx->source,names[k],material.label)) continue;
            if (inputs[k]) { *reason="RELATION_DOCUMENT_AMBIGUOUS"; return MD_OK; }
            inputs[k]=record;
        }
    }
    if (!count) { *reason="RELATION_DOCUMENT_NONE_REGISTERED"; return MD_OK; }
    if (automatic) target=0;
    for (size_t i=0;i<count;++i) {
        if (!inputs[i]) { *reason="RELATION_DOCUMENT_UNAVAILABLE"; return MD_OK; }
        for (size_t k=0;k<i;++k) if (inputs[k]==inputs[i]) {
            *reason="RELATION_DOCUMENT_AMBIGUOUS"; return MD_OK;
        }
    }
    for (size_t i=0;i<count;++i) details->source_ids[i]=inputs[i]->id;
    char base_inline[sizeof result->evidence], enriched[sizeof result->evidence];
    bool wide=(ctx->input_profile->surface.c70_revision >= 37);
    DocumentWriter base={{wide ? base_inline : result->evidence,0,sizeof result->evidence,true},NULL,wide};
    DocumentWriter report={{enriched,0,sizeof enriched,true},NULL,wide};
    MdWriter *w=&base.text, *extra=&report.text;
    DocumentWriter *explanation=wide || ((ctx->input_profile->surface.c70_revision >= 34) && !formal) ? &report : NULL;
    MdWriter small={result->evidence,0,sizeof result->evidence,true};
    if (wide) {
        md_write(extra,"{\"版\":1,\"判断ID\":"); md_quote_n(extra,ctx->jid,strlen(ctx->jid));
        md_write(extra,",\"資料横断\":");
    }
    const size_t report_header=extra->len;
    MdTruth truth=MD_TRUTH_UNKNOWN;
    const char *scope=unique ? "唯一資料" : "単独";
    const char *premise_set=unique_formal ? "唯一資料" : formal ? (formal_named ? "指定資料" : "全資料") : NULL;
    if (collection) {
        const char *opening=named_collection ? "{\"判定\":\"資料別\",\"資料範囲\":\"指定資料別\",\"資料別判定\":[" :
                                               "{\"判定\":\"資料別\",\"資料範囲\":\"登録資料\",\"資料別判定\":[";
        md_write(w,opening);
        if (explanation) md_write(extra,opening);
        for (size_t i=0;i<count;++i) {
            if (i) {
                write_document_separator(&base,",");
                if (explanation) write_document_separator(explanation,",");
            }
            /* Each member has its own identifiers, premises and proof closure. */
            size_t offset=w->len;
            MdTruth verdict=MD_TRUTH_UNKNOWN;
            status=scoped_relation_verdict(ctx,inputs+i,1u,0u,begin,end,scope,NULL,&base,explanation,&verdict,reason);
            if (status!=MD_OK) goto done;
            if (w->len!=offset || !w->ok) continue;
            /* One unresolvable source cannot suppress an independent result. */
            ChatSource source;
            if (!read_attached_source(ctx,inputs[i],&source)) { status=MD_ERROR; goto done; }
            char digest[65];
            if (!md_artifact_sha256(source.text,source.length,digest)) { status=MD_ERROR; goto done; }
            do {
                md_write(w,"{\"判定\":\"未評価\",\"照会資料\":");
                md_quote_n(w,source.id,strlen(source.id));
                md_write(w,",\"出所\":");
                md_quote_n(w,source.citation,strlen(source.citation));
                md_write(w,",\"内容SHA256\":");
                md_quote_n(w,digest,64u);
                md_write(w,",\"理由\":");
                md_quote_n(w,*reason,strlen(*reason));
                md_write(w,"}");
            } while (retry_document_write(&base,offset));
            if (explanation && w->ok) write_document_separator(explanation,w->buf+offset);
        }
        write_document_separator(&base,"]}");
        if (explanation) write_document_separator(explanation,"]}");
        *reason="RELATION_DOCUMENT_COLLECTION_EVALUATED";
    } else {
        status=scoped_relation_verdict(ctx,inputs,count,target,begin,end,scope,premise_set,&base,explanation,&truth,reason);
        if (status!=MD_OK || !w->len) goto done;
    }
    MdJson verified;
    bool base_fits=document_evidence_fits(w,&verified);
    const char *label=document_verdict_label(collection,truth);
    bool attached_report=false;
    size_t relation_bytes=0;
    if (wide) {
        MdWriter expanded={extra->buf+report_header,extra->len-report_header,extra->cap-report_header,
                           w->ok && extra->ok};
        if (document_evidence_fits(&expanded,&verified)) memcpy(small.buf,expanded.buf,expanded.len+1u);
        else if (expanded.ok) {
            relation_bytes=expanded.len;
            write_document_separator(&report,"}\n");
            /* A binding may be created only for the exact payload sealed by this decision. */
            attached_report=extra->ok && matches_binary_result(ctx,extra->buf,extra->len) &&
                            write_document_report_summary(&small,w,extra,formal,label,base_fits,&verified);
        }
        if (!attached_report && (relation_bytes || !expanded.ok) &&
            !write_document_limit_summary(&small,w,formal,label,base_fits,&verified)) {
            *reason="SPECIALIZED_RESOURCE_LIMIT";
            goto done;
        }
    } else {
        if (!base_fits) { *reason="SPECIALIZED_RESOURCE_LIMIT"; goto done; }
        if (explanation) {
            if (document_evidence_fits(extra,&verified)) memcpy(w->buf,enriched,extra->len+1u);
            else {
                /* An optional explanation cannot displace any independent verdict. */
                MdWriter summary=*w;
                --summary.len;
                md_write(&summary,",\"資料説明制限\":true}");
                if (!document_evidence_fits(&summary,&verified)) {
                    w->buf[w->len-1u]='}';
                    w->buf[w->len]='\0';
                    if (!document_evidence_fits(w,&verified)) { status=MD_ERROR; goto done; }
                }
            }
        }
    }
    if (details->document_maximum) {
        bool english=!strcmp(details->locale,"en");
        char *rendered=attached_report ? md_output_document_relation_wide(extra->buf+report_header,relation_bytes,english,format) :
                                         md_output_document_relation(&verified,0,english,format);
        if (!rendered) { *reason="SPECIALIZED_RESOURCE_LIMIT"; goto done; }
        size_t characters=0;
        /* Count the actual rendered Unicode code points, including layout. */
        for (const unsigned char *p=(const unsigned char *)rendered;*p;++p)
            if ((*p & 0xc0u)!=0x80u) ++characters;
        free(rendered);
        if (characters>details->document_maximum) {
            *reason="RELATION_DOCUMENT_DISPLAY_BUDGET_TOO_SMALL";
            goto done;
        }
    }
    details->document_relation=result->evidence;
    details->document_format=format;
    if (collection || truth==MD_TRUTH_TRUE || truth==MD_TRUTH_FALSE) {
        MdWriter answer={details->quote,0,sizeof details->quote,true};
        md_write(&answer,"{\"種別\":\"JSON\",\"値\":{\"判定\":");
        md_quote_n(&answer,label,strlen(label));
        md_write(&answer,"}}");
        status=complete_specialized_block(ctx,details,result,&answer,reason,*reason);
        if (status!=MD_OK || !result->adopted) goto done;
    }
    if (attached_report && ctx->binary_output && !ctx->rechecking) {
        if (!report.allocated) {
            report.allocated=malloc(extra->len);
            if (!report.allocated) { status=MD_ERROR; goto done; }
            memcpy(report.allocated,extra->buf,extra->len);
        }
        *ctx->binary_output=(MdBinaryOutput){report.allocated,extra->len};
        report.allocated=NULL;
    }
done:
    free(base.allocated);
    free(report.allocated);
    return status;
}

typedef MdStatus (*SpecializedEvaluator)(const RequestContext *, const MdJson *, int,
                                          DecisionDetails *, MdMathResult *, const char **);

typedef struct {
    const char *input_type;
    const char *precision;
    const char *output_type;
    const char *permission_scope;
    const char *failure_states[5];
    size_t failure_state_count;
} CapabilityContractProfile;

struct SpecializedCapability {
    const char *operation, *target, *purpose, *id, *version;
    const char *applicability_ref;
    const CapabilityContractProfile *contract;
    const char *invoker;
    const char *continuation_from;
    SpecializedEvaluator evaluate;
};

static const CapabilityContractProfile capability_text = {
    "意味形式と原文参照", "意味単位・原文位置を保持", "構造化文章または命題",
    "外部作用なし", {"適用外","根拠不足","資源上限","技術失敗"}, 4u
};
static const CapabilityContractProfile capability_quantity = {
    "型付き数量・単位", "有理数の厳密値", "型付き数値と計算根拠",
    "外部作用なし", {"適用外","単位不明","精度不足","資源上限","技術失敗"}, 5u
};
static const CapabilityContractProfile capability_arithmetic = {
    "型付き数値演算", "有理数の厳密値", "型付き数値と演算根拠",
    "外部作用なし", {"適用外","演算不能","ゼロ除算","資源上限","技術失敗"}, 5u
};
static const CapabilityContractProfile capability_document = {
    "資料参照と型付き操作", "UTF-8原文位置・セル範囲を保持", "構造化値と資料根拠",
    "保存・送信はコアの作用許可を経由", {"適用外","資料不足","未対応形式","資源上限","技術失敗"}, 5u
};
static const CapabilityContractProfile capability_analysis = {
    "型付き数理・科学入力", "可能な範囲で厳密値を保持", "型付き解析結果と導出根拠",
    "外部作用なし", {"適用外","前提不足","精度不足","資源上限","技術失敗"}, 5u
};
static const CapabilityContractProfile capability_code = {
    "有限プログラムまたはWASM参照", "構文・命令・計算量を上限内で評価", "有限評価結果または検証状態",
    "任意ホスト実行なし", {"適用外","未対応構文","検証未完了","資源上限","技術失敗"}, 5u
};
static const CapabilityContractProfile capability_state = {
    "会話内状態参照", "会話・主体・記録IDで範囲を固定", "会話内状態差と判断根拠",
    "同一会話の状態境界を維持", {"適用外","対象不明","競合","資源上限","技術失敗"}, 5u
};
static const CapabilityContractProfile capability_evidence = {
    "出典付き資料・取得参照", "資料版・時点・本文位置を保持", "根拠付き選択または照合結果",
    "通信・保存はコアの許可と作用記録を経由", {"適用外","本文未取得","根拠不足","資源上限","技術失敗"}, 5u
};
static const CapabilityContractProfile capability_web_catalog = {
    "意味形式の書誌候補要求", "provider順位・原応答位置を保持", "本文と区別した出典付き候補一覧",
    "コアが許可した公開先への必要時通信", {"適用外","通信不許可","候補なし","資源上限","取得失敗"}, 5u
};
static const CapabilityContractProfile capability_web_source = {
    "許可済み公開HTTPS原典取得要求", "起点・転送先・応答位置・本文範囲を同一作用IDで保持",
    "最終出典・本文参照・HTTP状態と受領結果",
    "各通信・転送先をコアが許可した作用IDと範囲で照合",
    {"適用外","通信不許可","転送先不許可","資源上限","取得失敗"}, 5u
};
static const CapabilityContractProfile capability_media = {
    "型付き媒体または描画要求", "出力寸法・長さ・バイト数を制限", "媒体成果と形式情報",
    "ファイル保存はコアの作用許可を経由", {"適用外","資材不足","形式不一致","資源上限","技術失敗"}, 5u
};
static const CapabilityContractProfile capability_control = {
    "型付き目標・依存または選択肢", "値型・依存・制約を保持", "判断可能な計画・選択結果",
    "外部作用なし", {"適用外","前提不足","型不一致","資源上限","技術失敗"}, 5u
};
static const CapabilityContractProfile capability_delivery = {
    "確定済み成果または作用要求", "結果型・作用ID・UTF-8 JSONLの順序を保持",
    "成果参照または作用ID付き受渡し要求と受領状態",
    "コアの一回許可と作用受領を必須", {"適用外","未確定成果","許可不足","作用結果不明","資源・技術失敗"}, 5u
};

typedef struct {
    const char *capability_id;
    const char *history_id;
} CapabilityHistoryLink;

/* Shared many-to-many links keep lineage out of per-capability fixed arrays. */
static const CapabilityHistoryLink capability_history_links[] = {
    {"actor-memory","RS-ACTOR-MEMORY-SHARING"},
    {"authorized-output-delivery","RS-V5-SAME-GOAL-CONCURRENT"},
    {"authorized-output-delivery","RS-V61-COMPOSITE-DELIVERY"},
    {"answer-speech-output","RS-LOCAL-VOICE-OUTPUT"},
    {"bounded-goal-calculation","PY-BETA-PROGRESS-BOUNDS"},
    {"bounded-goal-calculation","PY-GOAL-PROGRESS"},
    {"bounded-image-edit","RS-IMAGE-ARTIFACT"},
    {"bounded-png-drawing","RS-IMAGE-ARTIFACT"},
    {"bounded-wasm-inspection","RS-LOCAL-WASM"},
    {"complex-matrix-classification","PY-SCIENCE-MATRIX"},
    {"contextual-dialogue-event","RS-V62-ACTIVITY-CONTEXT"},
    {"contextual-dialogue-event","RS-V62-CONSULTATION"},
    {"contextual-dialogue-event","RS-V62-PARTIAL-FOLLOWUP"},
    {"contextual-dialogue-event","RS-V6-LOOPBACK-CONSUMER"},
    {"context-result-selection","RS-V62-PARTIAL-FOLLOWUP"},
    {"context-result-selection","RS-CASE-FORK"},
    {"contextual-dialogue-event","RS-V5-PRONOUN-PREMISE"},
    {"csv-group-statistics","RS-CSV-EXACT-GROUP"},
    {"csv-group-statistics","RS-DOCUMENT-BOUND-CSV-AGGREGATION"},
    {"csv-group-statistics","RS-V5-STATISTICS-REUSE"},
    {"csv-group-statistics","RS-XLSX-CELL-AGGREGATE"},
    {"csv-inner-join","RS-CSV-FORMAT-AND-JOIN"},
    {"csv-structure","RS-DOCUMENT-CSV"},
    {"csv-structure","RS-CSV-FORMAT-AND-JOIN"},
    {"csv-wasm-generation","RS-CSV-WASM"},
    {"dated-news-evidence","RS-V5-BODY-SOURCE-SELECTION"},
    {"dated-news-evidence","RS-V62-NEWS-FRESHNESS"},
    {"dated-news-evidence","RS-V62-PARTIAL-FOLLOWUP"},
    {"dated-news-source-selection","RS-V62-NEWS-FRESHNESS"},
    {"density-matrix-similarity","PY-SCIENCE-MATRIX"},
    {"document-field-review","RS-DOCUMENT-FIELD-REVIEW"},
    {"document-guidance-comparison","PY-PROTO-EXTERNAL"},
    {"evidence-choice","PY-RESEARCH-CORE"},
    {"evidence-choice","PY-RESEARCH-SPECIAL"},
    {"web-metadata-candidates","RS-WEB-METADATA-CANDIDATES"},
    {"web-metadata-candidates","RS-WEB-RESUME-SAVED-LISTING"},
    {"bounded-web-source-retrieval","RS-WEB-BOUNDED-REDIRECTION"},
    {"evidence-choice","PY-HDS-DIRECT-CORROBORATION"},
    {"evidence-choice","PY-PROTO-EXTERNAL"},
    {"evidence-choice","PY-RESEARCH-30"},
    {"evidence-choice","PY-CLOUD-EVIDENCE"},
    {"evidence-choice","RS-V5-UNKNOWN-RECONCILE"},
    {"grounded-scientific-choice","PY-RESEARCH-SPECIAL"},
    {"exact-csv-svg","RS-CSV-SVG-CHART"},
    {"exact-dependency-plan","RS-DEPENDENCY-PLAN"},
    {"exact-finite-distribution","RS-EXACT-FINITE-DISTRIBUTION"},
    {"exact-linear-system","RS-EXACT-LINEAR"},
    {"exact-polynomial-algebra","RS-EXACT-POLYNOMIAL-EVAL"},
    {"exact-polynomial-algebra","RS-EXACT-POLYNOMIAL-TRANSFORM"},
    {"exact-polynomial-algebra","RS-EXACT-SCALAR-EQUATION"},
    {"exact-option-decision","RS-OPTION-DECISION"},
    {"exact-projective-probability","PY-SCIENCE-QUANTUM"},
    {"exact-quantum-expectation","PY-SCIENCE-QUANTUM"},
    {"exact-rational-arithmetic","RS-RATIONAL"},
    {"exact-rational-arithmetic","RS-P10-ARITH"},
    {"exact-rational-arithmetic","RS-V61-WEB-JSON-CHAIN"},
    {"exact-spectral-probability","PY-SCIENCE-QUANTUM"},
    {"exact-scientific-model","PY-SCIENCE-ASTRONOMY"},
    {"exact-scientific-model","PY-SCIENCE-CHEMISTRY"},
    {"exact-scientific-model","PY-SCIENCE-EXTENSION"},
    {"exact-scientific-model","PY-SCIENCE-FIELD"},
    {"exact-scientific-model","PY-SCIENCE-FISSION"},
    {"exact-scientific-model","PY-SCIENCE-PROBABILITY"},
    {"exact-scientific-model","PY-SCIENCE-QUANTUM"},
    {"exact-scientific-model","PY-SCIENCE-RELATIVITY"},
    {"exact-scientific-model","PY-SCIENCE-STRUCTURE"},
    {"exact-scientific-model","PY-SCIENCE-MATRIX"},
    {"exact-statistics","RS-V5-STATISTICS-REUSE"},
    {"fiction-composition","RS-SHORT-FICTION"},
    {"fiction-revision","RS-SHORT-FICTION"},
    {"finite-function-boundary-repair","RS-LIMITED-CODE-REPAIR"},
    {"finite-function-evaluation","RS-CODE-FINITE"},
    {"finite-function-evaluation","RS-CODE-FINITE-INSPECTION"},
    {"finite-function-generation","RS-CODE-FINITE"},
    {"finite-function-inspection","RS-CODE-FINITE-INSPECTION"},
    {"finite-function-verification","RS-CODE-FINITE"},
    {"json-array-statistics","RS-JSON-ARRAY-STATISTICS"},
    {"json-object-project","RS-JSON-OBJECT-PROJECTION"},
    {"json-pointer","RS-JSON-EXACT-SOURCE"},
    {"json-pointer","RS-V61-ITEM-DEPENDENCY"},
    {"json-pointer","RS-V61-WEB-JSON-CHAIN"},
    {"json-table-group-statistics","RS-JSON-GROUPED-STATISTICS"},
    {"json-table-inner-join","RS-JSON-TABLE-INNER-JOIN"},
    {"json-table-keyed-comparison","RS-JSON-TABLE-KEYED-COMPARE"},
    {"json-structural-comparison","RS-JSON-STRUCTURAL-COMPARE"},
    {"json-table-select","RS-JSON-TABLE-SELECT"},
    {"json-table-project","RS-JSON-TABLE-PROJECT"},
    {"json-table-filter","RS-JSON-TABLE-FILTER"},
    {"json-table-sort-ascending","RS-JSON-TABLE-SORT"},
    {"json-table-sort-descending","RS-JSON-TABLE-SORT"},
    {"json-table-count-by","RS-JSON-TABLE-COUNT"},
    {"json-table-to-csv","RS-JSON-TABLE-PRIOR-CSV"},
    {"local-document-search","RS-READ-LOCAL"},
    {"local-document-search","PY-PDF-PAGE-PROVENANCE"},
    {"local-document-search","RS-ATTACH-PAGED"},
    {"local-document-search","RS-ATTACH-OCR"},
    {"local-voice-input","RS-LOCAL-VOICE-INPUT"},
    {"purpose-document-review","RS-PURPOSE-PROFILE"},
    {"scoped-document-relations","PY-HDS-DOC-SCOPE"},
    {"scoped-document-relations","PY-PROPOSITION-CONSTRUCTIVE"},
    {"scoped-document-relations","PY-PROPOSITION-SINGLE"},
    {"scoped-document-relations","PY-PROPOSITION-REGISTERED"},
    {"scoped-document-relations","PY-PROPOSITION-QUANTIFIED"},
    {"scoped-document-relations","PY-PROPOSITION-EXPLICIT-PREMISES"},
    {"scoped-document-relations","PY-PROPOSITION-REPORT-GUIDANCE"},
    {"scoped-document-relations","PY-PROPOSITION-NULLARY"},
    {"scoped-document-relations","PY-PROPOSITION-ATTRIBUTION"},
    {"short-notice-translation","RS-SPANISH-SHORT-TRANSLATION"},
    {"table-group-mean-maximum","RS-V5-STATISTICS-REUSE"},
    {"table-group-mean-maximum","RS-TABLE-GROUP-MEAN-MAXIMUM"},
    {"unit-conversion","RS-RATIONAL"},
    {"virtual-wasi-execution","RS-LOCAL-WASM"}
};

bool md_core_write_capability_history(MdWriter *w,const char *capability_id)
{
    if (!w || !capability_id) return false;
    md_write(w,"[");
    bool first=true;
    for (size_t i=0;i<sizeof capability_history_links/sizeof *capability_history_links;++i) {
        const CapabilityHistoryLink *link=&capability_history_links[i];
        if (strcmp(link->capability_id,capability_id)) continue;
        if (!first) md_write(w,",");
        md_quote_n(w,link->history_id,strlen(link->history_id));
        first=false;
    }
    md_write(w,"]");
    return w->ok;
}

#define REGISTER_SPECIALIZED(op, target, id, fn, profile) \
    {op, target, "専門処理", id, "1", "core.specialized.operation-target.v1", &profile, #fn, NULL, fn}
#define REGISTER_CONTINUATION(op, target, id, from, fn, profile) \
    {op, target, "専門処理", id, "1", "core.specialized.operation-target.v1", &profile, #fn, from, fn}
#define REGISTER_PORT(op, target, purpose, id, ref, fn, profile) \
    {op, target, purpose, id, "1", ref, &profile, #fn, NULL, NULL}

/* Core-selected operations use a pure evaluator or a registered action port.
 * Network retrieval and result export retain their separate authority checks. */
static const SpecializedCapability specialized_capabilities[] = {
    REGISTER_SPECIALIZED("創作文数変更","文章","fiction-revision",evaluate_fiction,capability_text),
    REGISTER_SPECIALIZED("短編創作","文章","fiction-composition",evaluate_fiction,capability_text),
    REGISTER_SPECIALIZED("単位換算","数量","unit-conversion",evaluate_unit_conversion,capability_quantity),
    REGISTER_SPECIALIZED("厳密計算","数値","exact-rational-arithmetic",evaluate_exact_calculation,capability_arithmetic),
    REGISTER_SPECIALIZED("厳密代数","資料","exact-polynomial-algebra",evaluate_algebra,capability_analysis),
    REGISTER_SPECIALIZED("CSV構造化","資料","csv-structure",evaluate_csv,capability_document),
    REGISTER_SPECIALIZED("JSON値選択","資料","json-pointer",evaluate_json_selection,capability_document),
    REGISTER_SPECIALIZED("JSONオブジェクト抽出","資料","json-object-project",evaluate_json_document_analysis,capability_document),
    REGISTER_SPECIALIZED("JSON配列統計","資料","json-array-statistics",evaluate_json_document_analysis,capability_analysis),
    REGISTER_SPECIALIZED("JSON表列選択","資料","json-table-select",evaluate_json_table_query,capability_document),
    REGISTER_SPECIALIZED("JSON表列抽出","資料","json-table-project",evaluate_json_table_query,capability_document),
    REGISTER_SPECIALIZED("JSON表行選択","資料","json-table-filter",evaluate_json_table_query,capability_document),
    REGISTER_SPECIALIZED("JSON表昇順整列","資料","json-table-sort-ascending",evaluate_json_table_query,capability_document),
    REGISTER_SPECIALIZED("JSON表降順整列","資料","json-table-sort-descending",evaluate_json_table_query,capability_document),
    REGISTER_SPECIALIZED("JSON表件数集計","資料","json-table-count-by",evaluate_json_table_query,capability_document),
    REGISTER_SPECIALIZED("JSON表CSV化","資料","json-table-to-csv",evaluate_json_table_csv,capability_document),
    REGISTER_SPECIALIZED("CSV集計","資料","csv-group-statistics",evaluate_csv_extended,capability_analysis),
    REGISTER_SPECIALIZED("JSON集計","資料","json-table-group-statistics",evaluate_csv_extended,capability_analysis),
    REGISTER_SPECIALIZED("JSON内部結合","資料",table_join_capability,evaluate_json_table_join,capability_document),
    REGISTER_SPECIALIZED("CSV表比較","資料",csv_diff_capability,evaluate_table_diff,capability_document),
    REGISTER_SPECIALIZED("JSON表比較","資料",json_diff_capability,evaluate_table_diff,capability_document),
    REGISTER_SPECIALIZED("JSON構造比較","資料",structure_diff_capability,evaluate_structure_diff,capability_document),
    REGISTER_SPECIALIZED("群平均比較","資料","table-group-mean-maximum",evaluate_table_group_mean,capability_analysis),
    REGISTER_SPECIALIZED("CSV内部結合","資料","csv-inner-join",evaluate_csv_extended,capability_document),
    REGISTER_SPECIALIZED("記述統計","資料","exact-statistics",evaluate_specialized_analysis,capability_analysis),
    REGISTER_SPECIALIZED("有限分布","資料","exact-finite-distribution",evaluate_specialized_analysis,capability_analysis),
    REGISTER_SPECIALIZED("連立一次方程式","資料","exact-linear-system",evaluate_specialized_analysis,capability_analysis),
    REGISTER_SPECIALIZED("関数読取","資料","finite-function-inspection",evaluate_specialized_code,capability_code),
    REGISTER_SPECIALIZED("関数評価","資料","finite-function-evaluation",evaluate_specialized_code,capability_code),
    REGISTER_SPECIALIZED("関数修正","資料","finite-function-boundary-repair",evaluate_specialized_code,capability_code),
    REGISTER_SPECIALIZED("関数検算","資料","finite-function-verification",evaluate_specialized_code,capability_code),
    REGISTER_SPECIALIZED("関数生成","資料","finite-function-generation",evaluate_specialized_code,capability_code),
    REGISTER_SPECIALIZED("会話文脈更新","会話文脈","contextual-dialogue-event",evaluate_discourse,capability_state),
    REGISTER_SPECIALIZED("会話結果選択","会話文脈","context-result-selection",evaluate_context_result_selection,capability_state),
    REGISTER_SPECIALIZED("主体記憶","会話文脈","actor-memory",evaluate_actor_memory,capability_state),
    REGISTER_PORT("書誌候補探索","公開資料","原典候補の探索","web-metadata-candidates","web.catalog.query.v1",dispatch_web,capability_web_catalog),
    REGISTER_PORT("ウェブ取得","公開資料","原典の取得","bounded-web-source-retrieval","web.source.fetch.v1",dispatch_web,capability_web_source),
    REGISTER_PORT("作用送出","出力受渡し","外部作用","authorized-output-delivery","effect.artifact.delivery.v1",observe_effect,capability_delivery),
    REGISTER_PORT("複合","処理集合","複合依頼","authorized-output-delivery","compound.result.delivery.v1",observe_effect,capability_delivery),
    REGISTER_SPECIALIZED("ニュース本文選択","資料","dated-news-evidence",evaluate_saved_news,capability_evidence),
    REGISTER_CONTINUATION("ニュース記事照会","資料","dated-news-source-selection","dated-news-evidence",evaluate_news_article,capability_evidence),
    REGISTER_SPECIALIZED("複素行列判定","資料","complex-matrix-classification",evaluate_specialized_science,capability_analysis),
    REGISTER_SPECIALIZED("密度行列の変換保存","資料","density-matrix-similarity",evaluate_specialized_science,capability_analysis),
    REGISTER_SPECIALIZED("量子期待値","資料","exact-quantum-expectation",evaluate_specialized_science,capability_analysis),
    REGISTER_SPECIALIZED("量子射影確率","資料","exact-projective-probability",evaluate_specialized_science,capability_analysis),
    REGISTER_SPECIALIZED("固有空間確率","資料","exact-spectral-probability",evaluate_specialized_science,capability_analysis),
    REGISTER_SPECIALIZED("科学モデル計算","資料","exact-scientific-model",evaluate_specialized_science,capability_analysis),
    REGISTER_SPECIALIZED("科学選択判定","資料","grounded-scientific-choice",evaluate_specialized_science,capability_evidence),
    REGISTER_SPECIALIZED("根拠選択判定","資料","evidence-choice",evaluate_research,capability_evidence),
    REGISTER_SPECIALIZED("根拠選択再判断","資料","evidence-choice",evaluate_research,capability_evidence),
    REGISTER_SPECIALIZED("資料関係照合","資料","scoped-document-relations",evaluate_scoped_relation,capability_document),
    REGISTER_SPECIALIZED("資料内検索","資料","local-document-search",evaluate_document_search,capability_document),
    REGISTER_SPECIALIZED("応答音声化","応答","answer-speech-output",evaluate_speech,capability_media),
    REGISTER_SPECIALIZED("資料項目比較","資料","document-field-review",evaluate_field_review,capability_evidence),
    REGISTER_SPECIALIZED("資料範囲変化","資料","document-guidance-comparison",evaluate_guidance,capability_evidence),
    REGISTER_SPECIALIZED("短文多言語訳","資料","short-notice-translation",evaluate_spanish,capability_text),
    REGISTER_SPECIALIZED("用途資料","資料","purpose-document-review",evaluate_purpose,capability_evidence),
    REGISTER_SPECIALIZED("段階計算","資料","bounded-goal-calculation",evaluate_goal,capability_control),
    REGISTER_SPECIALIZED("工程計画","資料","exact-dependency-plan",evaluate_specialized_decision,capability_control),
    REGISTER_SPECIALIZED("候補比較","資料","exact-option-decision",evaluate_specialized_decision,capability_control),
    REGISTER_SPECIALIZED("画像描画","資料","bounded-png-drawing",evaluate_graphics,capability_media),
    REGISTER_SPECIALIZED("画像塗り替え","資料","bounded-image-edit",evaluate_graphics,capability_media),
    REGISTER_SPECIALIZED("CSV図表","資料","exact-csv-svg",evaluate_graphics,capability_document),
    REGISTER_SPECIALIZED("WASM読取","資料","bounded-wasm-inspection",evaluate_wasm,capability_code),
    REGISTER_SPECIALIZED("WASM実行","資料","virtual-wasi-execution",evaluate_wasm,capability_code),
    REGISTER_SPECIALIZED("WASM CSV集計","資料","csv-wasm-generation",evaluate_wasm,capability_code)
};

#undef REGISTER_SPECIALIZED
#undef REGISTER_CONTINUATION
#undef REGISTER_PORT

static bool write_capability_contract(MdWriter *w,const SpecializedCapability *capability)
{
    if (!w || !capability || !capability->contract) return false;
    md_write(w,"\"適用条件参照\":");
    md_quote_n(w,capability->applicability_ref,strlen(capability->applicability_ref));
    md_write(w,",\"適用条件\":{\"演算\":");
    md_quote_n(w,capability->operation,strlen(capability->operation));
    md_write(w,",\"対象\":");
    md_quote_n(w,capability->target,strlen(capability->target));
    md_write(w,"},\"入力型\":");
    md_quote_n(w,capability->contract->input_type,strlen(capability->contract->input_type));
    md_write(w,",\"精度\":");
    md_quote_n(w,capability->contract->precision,strlen(capability->contract->precision));
    md_write(w,",\"実出力型\":");
    md_quote_n(w,capability->contract->output_type,strlen(capability->contract->output_type));
    md_write(w,",\"失敗状態\":[");
    for (size_t i=0;i<capability->contract->failure_state_count;++i) {
        if (i) md_write(w,",");
        const char *failure=capability->contract->failure_states[i];
        md_quote_n(w,failure,strlen(failure));
    }
    md_write(w,"],\"権限\":");
    md_quote_n(w,capability->contract->permission_scope,strlen(capability->contract->permission_scope));
    md_write(w,",\"呼出関数\":");
    md_quote_n(w,capability->invoker,strlen(capability->invoker));
    md_write(w,",\"履歴能力ID\":");
    return md_core_write_capability_history(w,capability->id);
}

static void write_specialized_capability(MdWriter *w,
                                         const SpecializedCapability *capability,
                                         const char *state)
{
    md_write(w,",\"専門能力\":{\"識別\":");
    md_quote_n(w,capability->id,strlen(capability->id));
    md_write(w,",\"版\":");
    md_write(w,capability->version);
    md_write(w,",");
    if (!write_capability_contract(w,capability)) w->ok=false;
    md_write(w,",\"結果状態\":");
    md_quote_n(w,state ? state : "結果不明",strlen(state ? state : "結果不明"));
    md_write(w,"}");
}

static const SpecializedCapability *select_specialized(const MdJson *j, int name,
                                                        int purpose, int target,
                                                        const MdInputProfile *profile, bool *recognized)
{
    *recognized=false;
    bool c70=profile->surface.c70_revision!=0u;
    if (!c70 && !profile->conversation_state) return NULL;
    for (size_t i = 0; i < sizeof specialized_capabilities/sizeof *specialized_capabilities; ++i)
        if (str_is(j,name,specialized_capabilities[i].operation)) {
            if (!c70 && specialized_capabilities[i].contract!=&capability_state) return NULL;
            *recognized=true;
            if (!str_is(j,purpose,specialized_capabilities[i].purpose) ||
                !str_is(j,target,specialized_capabilities[i].target)) return NULL;
            return &specialized_capabilities[i];
        }
    return NULL;
}

static MdStatus evaluate_registered_capability(const SpecializedCapability *capability,
                                                const RequestContext *ctx,const MdJson *j,int op,
                                                DecisionDetails *details,MdMathResult *result,
                                                const char **reason)
{
    if (!capability || !capability->contract || !capability->evaluate || !ctx ||
        !ctx->input_profile || !j || op<0 || !details || !result || !reason)
        return MD_REJECTED;
    return capability->evaluate(ctx,j,op,details,result,reason);
}

static const SpecializedCapability *specialized_by_id(const char *id)
{
    if (!id) return NULL;
    for (size_t i=0;i<sizeof specialized_capabilities/sizeof *specialized_capabilities;++i)
        if (!strcmp(id,specialized_capabilities[i].id)) return &specialized_capabilities[i];
    return NULL;
}

static const char *science_question_operation(const MdScienceQuestion *question)
{
    if (question->model) return "科学モデル計算";
    switch (question->operation) {
    case MD_SCIENCE_MATRIX_CLASSIFY: return "複素行列判定";
    case MD_SCIENCE_DENSITY_SIMILARITY: return "密度行列の変換保存";
    case MD_SCIENCE_QUANTUM_EXPECTATION: return "量子期待値";
    case MD_SCIENCE_PROJECTIVE_PROBABILITY: return "量子射影確率";
    case MD_SCIENCE_SPECTRAL_PROBABILITY: return "固有空間確率";
    }
    return NULL;
}

static MdStatus evaluate_registered_science_question(const RequestContext *ctx,
                                                       const MdScienceQuestion *question,
                                                       DecisionDetails *details,
                                                       MdMathResult *result,const char **reason)
{
    const char *operation=science_question_operation(question);
    if (!operation || !question->selected || !question->input_length || !question->item[0])
        return MD_REJECTED;
    char wire[MD_WIRE_CAP];
    MdWriter writer={wire,0,sizeof wire,true};
    md_write(&writer,"{\"本体\":{\"目的\":\"専門処理\",\"対象\":\"資料\",\"操作\":{\"演算\":");
    md_quote_n(&writer,operation,strlen(operation));
    md_write(&writer,",\"参照\":{\"種別\":\"JSON\",\"値\":");
    md_write_n(&writer,question->input,question->input_length);
    md_write(&writer,"},\"結果項目\":");
    md_quote_n(&writer,question->item,strlen(question->item));
    md_write(&writer,"}}}");
    if (!writer.ok) {
        *reason="SPECIALIZED_RESOURCE_LIMIT";
        result->reason=*reason;
        return MD_OK;
    }
    MdJson request;
    if (!md_json_parse(&request,wire,writer.len)) return MD_ERROR;
    int body=field(&request,0,"本体"), op=field(&request,body,"操作");
    bool recognized=false;
    const SpecializedCapability *capability=select_specialized(&request,field(&request,op,"演算"),
        field(&request,body,"目的"),field(&request,body,"対象"),ctx->input_profile,&recognized);
    if (!capability || !recognized) return MD_ERROR;
    details->capability=capability;
    MdStatus status=evaluate_registered_capability(capability,ctx,&request,op,details,result,reason);
    if (status==MD_REJECTED) {
        *reason="ANALYSIS_INPUT_INVALID";
        return MD_OK;
    }
    return status;
}

static bool write_goal_capability_value(MdGoalStorage *storage,const char *requested_id,
                                        const SpecializedCapability *capability,const char *state,
                                        const char *failure,const DecisionDetails *details,
                                        const MdMathResult *answer,MdGoalValue *value,MdWriter *evidence)
{
    char output[MD_RECORD_LIMIT+1u];
    MdWriter writer={output,0,sizeof output,true};
    md_write(&writer,"{\"能力ID\":");
    md_quote_n(&writer,requested_id,strlen(requested_id));
    if (capability) {
        md_write(&writer,",\"版\":");
        md_quote_n(&writer,capability->version,strlen(capability->version));
        md_write(&writer,",\"登録契約\":{");
        if (!write_capability_contract(&writer,capability)) writer.ok=false;
        md_write(&writer,"}");
    }
    md_write(&writer,",\"状態\":");
    md_quote_n(&writer,state,strlen(state));
    if (failure) {
        md_write(&writer,",\"理由\":");
        md_quote_n(&writer,failure,strlen(failure));
    }
    if (answer && answer->adopted) {
        const char *surface=details && details->quote[0] ? details->quote : answer->value;
        size_t surface_bytes=strlen(surface);
        MdJson structured;
        md_write(&writer,",\"結果\":");
        if (surface_bytes && md_json_parse_document(&structured,surface,surface_bytes,NULL))
            md_write_json(&writer,&structured,0);
        else {
            md_write(&writer,"{\"種別\":\"文\",\"本文\":");
            md_quote_n(&writer,surface,surface_bytes);
            md_write(&writer,"}");
        }
    }
    if (answer && answer->evidence[0]) {
        size_t bytes=strlen(answer->evidence);
        MdJson structured;
        md_write(&writer,",\"根拠\":");
        if (md_json_parse_document(&structured,answer->evidence,bytes,NULL))
            md_write_json(&writer,&structured,0);
        else md_quote_n(&writer,answer->evidence,bytes);
    }
    md_write(&writer,"}");
    if (!writer.ok || writer.len>(size_t)MD_RECORD_LIMIT) return false;
    md_write(evidence,"{\"能力ID\":");
    md_quote_n(evidence,requested_id,strlen(requested_id));
    if (capability) {
        md_write(evidence,",\"版\":");
        md_quote_n(evidence,capability->version,strlen(capability->version));
    }
    md_write(evidence,",\"状態\":");
    md_quote_n(evidence,state,strlen(state));
    md_write(evidence,"}");
    return evidence->ok && md_goal_value_set(storage,value,MD_GOAL_JSON,output,writer.len);
}

static MdStatus goal_execute_capability(void *context,MdGoalStorage *storage,const char *capability_id,
                                       const MdGoalValue *request,MdGoalValue *value,MdWriter *evidence,
                                       const char **reason)
{
    GoalReadContext *call=context;
    if (!call || !call->request || !call->details || !storage || !capability_id || !request ||
        request->kind!=MD_GOAL_JSON || request->data_bytes>(size_t)MD_RECORD_LIMIT ||
        !md_identifier(capability_id,strlen(capability_id))) {
        *reason="GOAL_CAPABILITY_UNAVAILABLE";
        return MD_OK;
    }
    const char *state="未登録", *failure="GOAL_CAPABILITY_UNAVAILABLE";
    MdJson input;
    const SpecializedCapability *capability=NULL;
    DecisionDetails nested={0};
    MdMathResult answer={0};
    bool ran=false;
    const char *wire=md_goal_value_data(storage,request);
    int operation=-1;
    if (md_json_parse(&input,wire,request->data_bytes) && kind(&input,0,MD_JSON_OBJECT)) {
        operation=field(&input,0,"操作");
        if (kind(&input,operation,MD_JSON_OBJECT)) {
            bool recognized=false;
            MdInputProfile current_profile=md_input_profile(MD_INPUT_CURRENT);
            capability=select_specialized(&input,field(&input,operation,"演算"),
                field(&input,0,"目的"),field(&input,0,"対象"),&current_profile,&recognized);
            if (capability && strcmp(capability->id,capability_id)) capability=NULL;
            if (capability && capability->contract && capability->evaluate) {
                if (call->request->capability_depth>=MD_GOAL_STEP_LIMIT) {
                    state="利用不可";failure="SPECIALIZED_RESOURCE_LIMIT";
                } else {
                    RequestContext nested_request=*call->request;
                    nested_request.binary_output=NULL;
                    nested_request.capability_depth++;
                    nested.blocks=nested_request.grammar>=MD_INPUT_C40_R2;
                    nested.quantity_relation=-1;
                    nested.capability=capability;
                    nested.answer=nested_request.answer;
                    nested.answer_origin=nested_request.answer_origin;
                    const char *nested_reason=NULL;
                    MdStatus status=evaluate_registered_capability(capability,&nested_request,&input,operation,
                                                                    &nested,&answer,&nested_reason);
                    if (status==MD_REJECTED) {
                        state="適用外";failure="GOAL_CAPABILITY_INAPPLICABLE";
                    } else if (status!=MD_OK) return status;
                    else if (nested_reason || !answer.adopted) {
                        state="未採用";failure=nested_reason ? nested_reason : "GOAL_CAPABILITY_NOT_ADOPTED";
                    } else {
                        state="採用";failure=NULL;
                    }
                    ran=true;
                }
            } else if (capability) {
                state="利用不可";failure="GOAL_CAPABILITY_UNAVAILABLE";
            } else {
                state=recognized ? "適用外" : "未登録";
                failure=recognized ? "GOAL_CAPABILITY_INAPPLICABLE" : "GOAL_CAPABILITY_UNAVAILABLE";
            }
        } else {
            state="適用外";failure="GOAL_CAPABILITY_INAPPLICABLE";
        }
    } else {
        state="適用外";failure="GOAL_CAPABILITY_INAPPLICABLE";
    }
    if (ran) {
        for (size_t i=0;i<DOCUMENT_COLLECTION_LIMIT;++i)
            if (nested.source_ids[i] && !add_goal_source(call->details,nested.source_ids[i])) {
                *reason="SPECIALIZED_RESOURCE_LIMIT";return MD_OK;
            }
        if (nested.document_id && !add_goal_source(call->details,nested.document_id)) {
            *reason="SPECIALIZED_RESOURCE_LIMIT";return MD_OK;
        }
        for (size_t i=0;i<sizeof nested.used/sizeof *nested.used;++i)
            if (nested.used[i] && !add_goal_dependency(call->judgments,MD_GOAL_STEP_LIMIT,nested.used[i])) {
                *reason="SPECIALIZED_RESOURCE_LIMIT";return MD_OK;
            }
        for (size_t i=0;i<MD_GOAL_STEP_LIMIT;++i)
            if (nested.goal_judgments[i] &&
                !add_goal_dependency(call->judgments,MD_GOAL_STEP_LIMIT,nested.goal_judgments[i])) {
                *reason="SPECIALIZED_RESOURCE_LIMIT";return MD_OK;
            }
    }
    if (!write_goal_capability_value(storage,capability_id,capability,state,failure,&nested,
                                     ran ? &answer : NULL,value,evidence))
        *reason="SPECIALIZED_RESOURCE_LIMIT";
    return MD_OK;
}

static MdStatus evaluate_contextual_selection(const RequestContext *ctx,const MdJson *j,int op,
                                              DecisionDetails *details,MdMathResult *result,
                                              const char **reason)
{
    MdJson saved;
    const MdRecorded *previous=NULL;
    MdStatus status=latest_adopted_judgment(ctx,&saved,&previous,reason);
    if (status!=MD_OK || *reason) return status;
    if (!previous) { *reason="CONTEXT_SELECTION_NOT_APPLICABLE"; return MD_OK; }
    int body=field(&saved,0,"本体"), blocks=field(&saved,body,"成果ブロック");
    const SpecializedCapability *continuation=NULL;
    if (kind(&saved,blocks,MD_JSON_ARRAY)) {
        for (int block=saved.nodes[blocks].child;block>=0;block=saved.nodes[block].next) {
            int capability=field(&saved,field(&saved,block,"専門能力"),"識別");
            if (!nonempty_string(&saved,capability)) continue;
            for (size_t i=0;i<sizeof specialized_capabilities/sizeof *specialized_capabilities;++i) {
                const SpecializedCapability *candidate=&specialized_capabilities[i];
                if (!candidate->continuation_from ||
                    strcmp(candidate->continuation_from,saved.nodes[capability].text)) continue;
                if (continuation && continuation!=candidate) {
                    use_judgment(details,previous->id);
                    *reason="CONTEXT_SELECTION_AMBIGUOUS";
                    return MD_OK;
                }
                continuation=candidate;
            }
        }
    }
    bool c50_generic_selection=ctx->input_profile->core_c50_revision >= 61 && ctx->input_profile->surface.c70_revision < 1;
    bool extraction=ctx->input_profile->surface.c70_revision >= 116 &&
                    str_is(j,field(j,op,"機能"),"項目抽出");
    const SpecializedCapability *generic=specialized_by_id("context-result-selection");
    bool generic_attempted=false;
    if (extraction && generic) {
        *reason=NULL;
        status=evaluate_registered_capability(generic,ctx,j,op,details,result,reason);
        generic_attempted=true;
        if (status!=MD_REJECTED &&
            (!*reason || strcmp(*reason,"CONTEXT_SELECTION_NOT_APPLICABLE"))) {
            if (status==MD_OK) details->capability=generic;
            return status;
        }
        *reason=NULL;
    }
    if (continuation && !c50_generic_selection) {
        *reason=NULL;
        const MdJson *continuation_input=j;
        int continuation_op=op;
        if (extraction) {
            static const char selection[] =
                "{\"操作\":{\"発話行為\":\"選択\",\"参照\":{\"種別\":\"判断\"}}}";
            if (!md_json_parse(&saved,selection,sizeof selection-1u)) return MD_ERROR;
            continuation_input=&saved;
            continuation_op=field(&saved,0,"操作");
            if (continuation_op<0) return MD_ERROR;
        }
        status=evaluate_registered_capability(continuation,ctx,continuation_input,continuation_op,
                                              details,result,reason);
        if (status!=MD_REJECTED &&
            (!*reason || strcmp(*reason,"CONTEXT_SELECTION_NOT_APPLICABLE"))) {
            if (status==MD_OK) details->capability=continuation;
            return status;
        }
        *reason=NULL;
    }
    if (!generic) { *reason="CONTEXT_SELECTION_NOT_APPLICABLE"; return MD_OK; }
    if (generic_attempted) { *reason="CONTEXT_SELECTION_NOT_APPLICABLE"; return MD_OK; }
    *reason=NULL;
    status=evaluate_registered_capability(generic,ctx,j,op,details,result,reason);
    if (status==MD_OK && (!*reason || strcmp(*reason,"CONTEXT_SELECTION_NOT_APPLICABLE")))
        details->capability=generic;
    return status;
}

static void write_language_basis(MdWriter *w, const ChatSource *source, const MdLanguagePiece *piece) {
    struct { const char *position, *kind; MdChatSpan span; } basis[] = {
        {"先行文位置","先行文",piece->antecedent},
        {"先行節位置","先行節",piece->antecedent_clause},
        {"時制根拠位置","時制根拠",piece->tense_basis}
    };
    bool external[sizeof basis/sizeof *basis] = {0};
    for (size_t i = 0; i < sizeof basis/sizeof *basis; ++i) {
        if (!basis[i].span.end) continue;
        MdChatSpan local = basis[i].span;
        if (language_local_span(source,&local)) write_language_span(w,basis[i].position,local);
        else external[i] = true;
    }
    bool output = false;
    for (size_t i = 0; i < sizeof basis/sizeof *basis; ++i) {
        if (!external[i]) continue;
        bool found = false;
        for (size_t k = 0; k < source->language_source_count; ++k) {
            const LanguageSourceMap *block = &source->language_sources[k];
            size_t begin = basis[i].span.begin > block->span.begin ? basis[i].span.begin : block->span.begin;
            size_t end = basis[i].span.end < block->span.end ? basis[i].span.end : block->span.end;
            if (begin >= end) continue;
            md_write(w,output ? "," : ",\"再処理根拠\":[");
            md_write(w,"{\"種別\":");
            md_quote_n(w,basis[i].kind,strlen(basis[i].kind));
            md_write(w,",\"成果位置\":");
            md_quote_n(w,block->path,strlen(block->path));
            write_language_span(w,"原文位置",(MdChatSpan){begin-block->span.begin,end-block->span.begin});
            md_write(w,"}");
            output = found = true;
        }
        if (!found) { w->ok = false; return; }
    }
    if (output) md_write(w,"]");
}

static void write_language_connector(MdWriter *w, const ChatSource *source,
                                     const MdLanguagePiece *piece, const MdJson *prior, int connector) {
    if (piece->leading_link == MD_LANGUAGE_LINK_NONE) {
        if (prior && kind(prior,connector,MD_JSON_OBJECT)) {
            md_write(w,",\"接続\":");
            md_write_json(w,prior,connector);
        }
        return;
    }
    const char *relation = piece->leading_link == MD_LANGUAGE_LINK_AND ? "並列" :
                           piece->leading_link == MD_LANGUAGE_LINK_BUT ? "対比" :
                           piece->leading_link == MD_LANGUAGE_LINK_THEN ? "順序" : "選言";
    MdChatSpan position = piece->link_source;
    if (!language_local_span(source,&position)) { w->ok = false; return; }
    md_write(w,",\"接続\":{\"関係\":");
    md_quote_n(w,relation,strlen(relation));
    md_write(w,",\"資料ID\":");
    md_quote_n(w,source->id,strlen(source->id));
    write_language_span(w,"原文位置",position);
    md_write(w,"}");
}

static const char *language_term_role(MdLanguageTermRole role) {
    switch (role) {
    case MD_LANGUAGE_TERM_SUBJECT: return "主体";
    case MD_LANGUAGE_TERM_OBJECT: return "対象";
    case MD_LANGUAGE_TERM_PREDICATE: return "述語";
    case MD_LANGUAGE_TERM_RECIPIENT: return "相手";
    case MD_LANGUAGE_TERM_DESTINATION: return "着点";
    case MD_LANGUAGE_TERM_SITE: return "活動場所";
    case MD_LANGUAGE_TERM_LOCATION: return "所在";
    case MD_LANGUAGE_TERM_ATTACHMENT: return "連体参照";
    case MD_LANGUAGE_TERM_TOPIC: return "話題";
    case MD_LANGUAGE_TERM_INTERLOCUTOR: return "会話相手";
    case MD_LANGUAGE_TERM_SOURCE: return "情報源";
    }
    return NULL;
}

static void write_language_terms(MdWriter *w, const ChatSource *source, const MdLanguagePiece *piece,
                                 const char *text) {
    if (!piece->term_count) return;
    if (piece->term_count > MD_LANGUAGE_TERM_LIMIT) { w->ok = false; return; }
    static const struct {
        MdLanguageTermState state;
        const char *field;
    } groups[] = {
        {MD_LANGUAGE_TERM_UNTRANSLATED,"未変換語"},
        {MD_LANGUAGE_TERM_SENSE_UNRESOLVED,"語義未確定"}
    };
    for (size_t group = 0; group < sizeof groups / sizeof *groups; ++group) {
        size_t count = 0;
        for (size_t i = 0; i < piece->term_count; ++i)
            if (piece->terms[i].state == groups[group].state) ++count;
        if (!count) continue;
        md_write(w,",\"");
        md_write(w,groups[group].field);
        md_write(w,"\":[");
        bool first = true;
        for (size_t i = 0; i < piece->term_count; ++i) {
            const MdLanguageTerm *term = &piece->terms[i];
            if (term->state != groups[group].state) continue;
            MdChatSpan range = term->source;
            const char *role = language_term_role(term->role);
            if (!role || range.begin >= range.end || range.begin < piece->source.begin ||
                range.end > piece->source.end || !language_local_span(source,&range)) {
                w->ok = false;
                return;
            }
            if (!first) md_write(w,",");
            first = false;
            md_write(w,"{\"役割\":");
            md_quote_n(w,role,strlen(role));
            md_write(w,",\"原語\":");
            md_quote_n(w,text+range.begin,range.end-range.begin);
            write_language_span(w,"原文位置",range);
            md_write(w,"}");
        }
        md_write(w,"]");
    }
}

static void language_block(MdWriter *w, const ChatSource *source, const MdLanguagePiece *piece,
                            const MdJson *prior, int connector) {
    MdChatSpan position = piece->source;
    if (!language_local_span(source,&position)) { w->ok = false; return; }
    size_t begin = position.begin, end = position.end;
    const char *text = source->language_sources
        ? source->text+source->language_sources[source->language_source_index].span.begin : source->text;
    const MdJson *record = source->literal || source->derived ? NULL : &source->saved;
    if (!piece->resolved) {
        md_write(w,"{\"種別\":\"未変換\",\"原文\":");
        quote_block(w,text,begin,end,source->id,source->citation,source->literal,record);
        write_language_result_path(w,source);
        write_language_connector(w,source,piece,prior,connector);
        md_write(w,"}");
        return;
    }
    bool partial=piece->term_count || source->partial_result;
    md_write(w,partial ? "{\"種別\":\"部分文\",\"本文\":" : "{\"種別\":\"文\",\"本文\":");
    md_quote_n(w,piece->text,strlen(piece->text));
    if (piece->shared_subject) md_write(w,",\"共通主語\":true");
    md_write(w,",\"資料ID\":");
    md_quote_n(w,source->id,strlen(source->id));
    write_language_result_path(w,source);
    write_language_span(w,"原文位置",position);
    write_language_basis(w,source,piece);
    if (piece->unexpressed_agent) md_write(w,",\"動作主\":\"原文で省略\"");
    write_language_terms(w,source,piece,text);
    if (source->citation) {
        md_write(w,",\"出所\":");
        md_quote_n(w,source->citation,strlen(source->citation));
    }
    quote_source_ranges(w,record,begin,end,false);
    write_language_connector(w,source,piece,prior,connector);
    md_write(w,"}");
}

typedef enum { DRAFT_ROLE_AUDIENCE, DRAFT_ROLE_PURPOSE, DRAFT_ROLE_DEADLINE } DraftRole;

typedef struct {
    DraftRole role;
    const char *value;
    size_t bytes;
} DraftRoleEdit;

typedef struct {
    MdWriter *wire;
    const MdLanguageOptions *options;
    const MdLanguageRoleEdit *role_edit;
    const DraftRoleEdit *draft_role_edit;
    const LanguageProhibition *prohibition;
    const RequestContext *restore_context;
    MdLanguageOperation operation;
    const char *source_id;
    size_t output_count, text_count, unknown, chars;
    size_t role_edits;
    size_t selected_part, part_index;
    bool copied, bullet, shared_result;
} LanguageProjection;

static bool projection_path(char out[192], const char *parent, const char *field_name, size_t index) {
    int n = snprintf(out,192,"%s/%s/%zu",parent,field_name,index);
    return n > 0 && n < 192;
}

static bool projection_separator(LanguageProjection *p) {
    if (p->output_count == MD_LANGUAGE_PIECE_LIMIT) return false;
    if (p->output_count++) md_write(p->wire,",");
    return p->wire->ok;
}

static const char *project_language_piece(LanguageProjection *p, const ChatSource *source,
                                           const MdLanguagePiece *piece, const MdJson *j, int connector) {
    const char *violation = language_prohibition_failure(p->prohibition,piece);
    if (violation) return violation;
    if (!projection_separator(p)) return "CHAT_RESOURCE_LIMIT";
    if (piece->resolved) {
        ++p->text_count;
        p->chars += scalar_count(piece->text);
    }
    if (!piece->resolved || piece->term_count) ++p->unknown;
    language_block(p->wire,source,piece,j,connector);
    return p->wire->ok ? NULL : "CHAT_RESOURCE_LIMIT";
}

static const char *project_selected_language_piece(LanguageProjection *p,const ChatSource *source,
                                                    const MdLanguagePiece *piece,const MdJson *j,
                                                    int connector) {
    size_t index=++p->part_index;
    if (p->selected_part && index!=p->selected_part) {
        size_t begin=piece->source.begin, end=piece->source.end;
        if (!source->text || begin>=end || end>source->length || end-begin>=sizeof piece->text)
            return "CHAT_LANGUAGE_UNSUPPORTED";
        MdLanguagePiece unchanged=*piece;
        size_t bytes=end-begin;
        memcpy(unchanged.text,source->text+begin,bytes);
        unchanged.text[bytes]='\0';
        unchanged.resolved=true;
        unchanged.term_count=0;
        unchanged.analysis_complete=false;
        return project_language_piece(p,source,&unchanged,j,connector);
    }
    return project_language_piece(p,source,piece,j,connector);
}

static const char *project_language_text(LanguageProjection *p, const MdJson *j, int block,
                                         int text_node, const char *path) {
    const MdJsonNode *text = &j->nodes[text_node];
    int connector = p->options->partial_clauses ? field(j,block,"接続") : -1;
    ChatSource source = {0};
    source.derived = true;
    source.partial_result = str_is(j,field(j,block,"種別"),"部分文");
    source.id = p->source_id;
    source.text = text->text;
    source.length = source.end = text->text_len;
    source.result_path = path;
    source.shared_result = p->shared_result;
    if (p->options->composite_predicates) {
        source.origin_record = j;
        source.origin_block = block;
    }
    MdLanguageResult result = {0};
    MdLanguageStatus status = source.length > MD_TEXT_LIMIT ? MD_LANGUAGE_LIMIT :
        p->role_edit ? md_language_rewrite_role(source.text,source.length,0,source.end,p->options,p->role_edit,&result) :
                       md_language_generate(p->operation,source.text,source.length,0,source.end,p->options,&result);
    if (status == MD_LANGUAGE_LIMIT) return "CHAT_RESOURCE_LIMIT";
    if (status == MD_LANGUAGE_INVALID) return "CHAT_LANGUAGE_INPUT_INVALID";
    if (p->role_edit && status==MD_LANGUAGE_UNSUPPORTED && !result.count) return "CHAT_LANGUAGE_UNSUPPORTED";
    p->role_edits+=result.role_edits;
    if (p->role_edits>1u) return "CHAT_LANGUAGE_UNSUPPORTED";
    if (!result.count) {
        if (!projection_separator(p)) return "CHAT_RESOURCE_LIMIT";
        MdLanguagePiece unparsed = {.source = {0,source.length}};
        if (p->prohibition->literal || p->prohibition->categories) return "CHAT_PROHIBITION_UNSUPPORTED";
        ++p->unknown;
        language_block(p->wire,&source,&unparsed,j,connector);
    }
    for (size_t i = 0; i < result.count; ++i) {
        const char *failure = project_selected_language_piece(p,&source,&result.pieces[i],j,i ? -1 : connector);
        if (failure) return failure;
    }
    return p->wire->ok ? NULL : "CHAT_RESOURCE_LIMIT";
}

typedef struct {
    char text[MD_TEXT_LIMIT+1u];
    char paths[MD_LANGUAGE_PIECE_LIMIT][192];
    int blocks[MD_LANGUAGE_PIECE_LIMIT];
    LanguageSourceMap map[MD_LANGUAGE_PIECE_LIMIT];
    MdChatSpan spans[MD_LANGUAGE_PIECE_LIMIT];
    const char *source, *id, *citation;
    size_t source_length, base, end;
    bool has_record;
    size_t count, bytes;
} LanguageRun;

static int language_block_origin(const MdJson *j,int block,bool source_mode) {
    int type=field(j,block,"種別");
    if (!(str_is(j,type,"文") || (!source_mode && str_is(j,type,"部分文")) ||
          (source_mode && str_is(j,type,"引用"))) ||
        !nonempty_string(j,field(j,block,"本文"))) return -1;
    int translated = field(j,block,"変換元");
    if (translated < 0) return block;
    int root = field(j,translated,"原資料");
    return root >= 0 ? root : translated;
}

static const char *language_origin_source_details(const RequestContext *ctx, const char *id,
                                                   MdJson *archive, size_t *length,
                                                   const char **citation, bool *has_record) {
    if (citation) *citation = NULL;
    if (has_record) *has_record = false;
    if (!strcmp(id,ctx->oid)) {
        *length = ctx->source_len;
        return ctx->source;
    }
    if (!strncmp(id,"origin-",7u)) {
        size_t visible = ctx->count < ctx->turn ? ctx->count : ctx->turn-1u;
        for (size_t turn = visible; turn != 0; --turn) {
            char expected[MD_ID_LIMIT+1];
            if (!md_make_id(expected,"origin",turn) || strcmp(expected,id)) continue;
            const MdRecorded *record = &ctx->records[turn-1u];
            const char *wire = record->origin_wire;
            if (!record->active || !wire || !md_json_parse(archive,wire,strlen(wire)) ||
                !header(archive,"原文",id,ctx->scope)) return NULL;
            int raw = field(archive,field(archive,0,"本体"),"原文");
            if (!kind(archive,raw,MD_JSON_STRING)) return NULL;
            *length = archive->nodes[raw].text_len;
            return archive->nodes[raw].text;
        }
        return NULL;
    }
    MdDocumentView document;
    const MdRecorded *record;
    if (find_document(ctx,id,archive,&document,&record) != MD_OK || !record || !record->active)
        return NULL;
    const char *source = document_source_bytes(record,&document,length);
    if (source) {
        if (citation) *citation = document.source ? document.source->text : document.label->text;
        if (has_record) *has_record = true;
    }
    return source;
}

static const char *language_origin_source(const RequestContext *ctx,const char *id,
                                           MdJson *archive,size_t *length) {
    return language_origin_source_details(ctx,id,archive,length,NULL,NULL);
}

static bool collect_language_run(LanguageRun *run,const RequestContext *ctx,const MdJson *j,
                                 int first,size_t ordinal,const char *parent,const char *key,
                                 bool source_mode,bool edit_source,MdJson *archive) {
    int origin=language_block_origin(j,first,source_mode);
    const char *id=identifier_node(j,field(j,origin,"資料ID"));
    if (!id) return false;
    MdJson local_archive={0};
    MdJson *source_archive=source_mode ? archive : &local_archive;
    const char *citation=NULL;
    bool has_record=false;
    const char *source=language_origin_source_details(ctx,id,source_archive,&run->source_length,
                                                      source_mode ? &citation : NULL,
                                                      source_mode ? &has_record : NULL);
    if (!source) return false;
    if (source_mode) {
        run->source=source;
        run->id=id;
        run->citation=citation;
        run->has_record=has_record;
    }
    size_t previous_end=0;
    for (int block=first; block>=0 && run->count<MD_LANGUAGE_PIECE_LIMIT;
         block=j->nodes[block].next,++ordinal) {
        origin=language_block_origin(j,block,source_mode);
        size_t begin,end;
        if (origin<0 || !str_is(j,field(j,origin,"資料ID"),id) ||
            !span_value(j,field(j,origin,"原文位置"),source,run->source_length,&begin,&end) ||
            (run->count && !md_chat_source_gap_clear(source,run->source_length,previous_end,begin))) break;
        if (source_mode && !edit_source) {
            const MdJsonNode *body=&j->nodes[field(j,block,"本文")];
            if (end-begin!=body->text_len || memcmp(source+begin,body->text,body->text_len)) return false;
        }
        size_t index=run->count;
        run->blocks[index]=block;
        if (source_mode) {
            size_t append=run->count ? previous_end : begin;
            if (begin<append || end<=append || end-append>MD_TEXT_LIMIT-run->bytes) break;
            if (!run->count) run->base=begin;
            size_t start=run->bytes;
            size_t bytes=end-append;
            memcpy(run->text+start,source+append,bytes);
            run->bytes+=bytes;
            run->text[run->bytes]='\0';
            run->spans[index]=(MdChatSpan){begin-run->base,end-run->base};
        } else {
            const MdJsonNode *text=&j->nodes[field(j,block,"本文")];
            size_t separator=run->count!=0u;
            if (separator+text->text_len>MD_TEXT_LIMIT-run->bytes ||
                !projection_path(run->paths[index],parent,key,ordinal)) break;
            if (separator) run->text[run->bytes++]='\n';
            size_t start=run->bytes;
            memcpy(run->text+start,text->text,text->text_len);
            run->bytes+=text->text_len;
            run->text[run->bytes]='\0';
            run->map[index]=(LanguageSourceMap){.path=run->paths[index],.span={start,run->bytes},.origin=origin};
            run->spans[index]=run->map[index].span;
        }
        ++run->count;
        previous_end=end;
    }
    run->end=previous_end;
    return run->count!=0;
}

static size_t language_run_piece(const LanguageRun *run,MdChatSpan piece) {
    for (size_t i=0;i<run->count;++i) {
        MdChatSpan span=run->spans[i];
        if (piece.begin>=span.begin && piece.begin<piece.end && piece.end<=span.end) return i;
    }
    return run->count;
}

static bool language_run_piece_cover(const LanguageRun *run,MdChatSpan piece,bool included[]) {
    if (piece.begin>=piece.end || piece.end>run->bytes) return false;
    for (size_t first=0;first<run->count;++first) {
        MdChatSpan span=run->spans[first];
        if (piece.begin>=span.begin && piece.end<=span.end) {
            included[first]=true;
            return true;
        }
        if (piece.begin!=span.begin) continue;
        for (size_t last=first;last<run->count;++last) {
            if (piece.end==run->spans[last].end) {
                for (size_t index=first;index<=last;++index) included[index]=true;
                return true;
            }
            if (piece.end<run->spans[last].end) break;
        }
    }
    return false;
}

static bool language_rebase_piece(MdLanguagePiece *piece,size_t offset,size_t local_length,size_t source_length);

static const char *project_language_run(LanguageProjection *p,const MdJson *j,int first,size_t ordinal,
                                        const char *parent,const char *key,bool source_mode,size_t *consumed) {
    *consumed=0;
    MdJson archive={0};
    LanguageRun run={0};
    if (!collect_language_run(&run,p->restore_context,j,first,ordinal,parent,key,source_mode,
                              p->role_edit!=NULL,&archive))
        return NULL;
    if (!source_mode && run.count<2) return NULL;
    MdLanguageResult result={0};
    MdLanguageStatus status=p->role_edit ?
        md_language_rewrite_role(run.text,run.bytes,0,run.bytes,p->options,p->role_edit,&result) :
        md_language_generate(p->operation,run.text,run.bytes,0,run.bytes,p->options,&result);
    if (status==MD_LANGUAGE_LIMIT) return source_mode ? "CHAT_RESOURCE_LIMIT" : NULL;
    if (status==MD_LANGUAGE_INVALID) return source_mode ? "CHAT_LANGUAGE_INPUT_INVALID" : NULL;
    if (p->role_edit && status==MD_LANGUAGE_UNSUPPORTED && !result.count)
        return "CHAT_LANGUAGE_UNSUPPORTED";
    p->role_edits+=result.role_edits;
    if (p->role_edits>1u) return "CHAT_LANGUAGE_UNSUPPORTED";
    if (!result.count) return source_mode ? "CHAT_LANGUAGE_UNSUPPORTED" : NULL;
    bool included[MD_LANGUAGE_PIECE_LIMIT]={false};
    size_t indices[MD_LANGUAGE_PIECE_LIMIT];
    for (size_t i=0;i<result.count;++i) {
        if (source_mode) {
            if (!language_run_piece_cover(&run,result.pieces[i].source,included))
                return "CHAT_LANGUAGE_UNSUPPORTED";
        } else {
            size_t index=language_run_piece(&run,result.pieces[i].source);
            if (index==run.count) return NULL;
            indices[i]=index;
            included[index]=true;
        }
    }
    for (size_t i=0;i<run.count;++i)
        if (!included[i]) return source_mode ? "CHAT_LANGUAGE_UNSUPPORTED" : NULL;
    if (source_mode) {
        ChatSource source={0};
        source.saved=archive;
        source.text=run.source;
        source.id=run.id;
        source.citation=run.citation;
        source.length=run.source_length;
        source.begin=run.base;
        source.end=run.end;
        source.derived=!run.has_record;
        for (size_t i=0;i<result.count;++i) {
            size_t part=++p->part_index;
            if (p->selected_part && part!=p->selected_part) {
                size_t index=language_run_piece(&run,result.pieces[i].source);
                if (index==run.count) return "CHAT_LANGUAGE_UNSUPPORTED";
                if (!projection_separator(p)) return "CHAT_RESOURCE_LIMIT";
                md_write_json(p->wire,j,run.blocks[index]);
                ++p->text_count;
                p->copied=true;
                if (!p->wire->ok) return "CHAT_RESOURCE_LIMIT";
                continue;
            }
            MdLanguagePiece piece=result.pieces[i];
            if (!language_rebase_piece(&piece,run.base,run.bytes,run.source_length))
                return "CHAT_LANGUAGE_UNSUPPORTED";
            const char *failure=project_language_piece(p,&source,&piece,j,-1);
            if (failure) return failure;
        }
    } else for (size_t i=0;i<result.count;++i) {
        size_t index=indices[i];
        ChatSource source={.text=run.text,.id=p->source_id,.length=run.bytes,.end=run.bytes,.derived=true,
            .partial_result=str_is(j,field(j,run.blocks[index],"種別"),"部分文"),
            .shared_result=p->shared_result,.result_path=run.map[index].path,.origin_record=j,
            .origin_block=run.blocks[index],.language_sources=run.map,
            .language_source_count=run.count,.language_source_index=index};
        const char *failure=project_selected_language_piece(p,&source,&result.pieces[i],j,-1);
        if (failure) return failure;
    }
    *consumed=run.count;
    return NULL;
}

static bool language_shift_span(MdChatSpan *span,size_t offset,size_t local_length,size_t source_length) {
    if (!span->begin && !span->end) return true;
    if (span->begin>=span->end || span->end>local_length || offset>source_length ||
        span->end>source_length-offset) return false;
    span->begin+=offset;
    span->end+=offset;
    return true;
}

static bool language_rebase_piece(MdLanguagePiece *piece,size_t offset,size_t local_length,size_t source_length) {
    if (!language_shift_span(&piece->source,offset,local_length,source_length) ||
        !language_shift_span(&piece->antecedent,offset,local_length,source_length) ||
        !language_shift_span(&piece->antecedent_clause,offset,local_length,source_length) ||
        !language_shift_span(&piece->tense_basis,offset,local_length,source_length) ||
        !language_shift_span(&piece->link_source,offset,local_length,source_length) ||
        piece->term_count>MD_LANGUAGE_TERM_LIMIT) return false;
    for (size_t i=0; i<piece->term_count; ++i)
        if (!language_shift_span(&piece->terms[i].source,offset,local_length,source_length)) return false;
    return true;
}

static const char *project_language_blocks(LanguageProjection *p, const MdJson *j, int blocks,
                                            const char *parent, const char *key, unsigned depth) {
    if (!kind(j,blocks,MD_JSON_ARRAY)) return "CHAT_TARGET_UNSUPPORTED";
    if (depth > 3) return "CHAT_RESOURCE_LIMIT";
    size_t ordinal = 0;
    for (int i = j->nodes[blocks].child; i >= 0; i = j->nodes[i].next, ++ordinal) {
        int type=field(j,i,"種別");
        bool source_mode=p->operation==MD_LANGUAGE_TRANSLATE && p->restore_context &&
                         p->restore_context->input_profile->core_c50_revision>=36u &&
                         (str_is(j,type,"文") || str_is(j,type,"引用"));
        if (p->restore_context && (source_mode || j->nodes[i].next>=0)) {
            size_t consumed = 0;
            const char *failure = project_language_run(p,j,i,ordinal,parent,key,source_mode,&consumed);
            if (failure) return failure;
            if (consumed) {
                while (--consumed) {
                    i = j->nodes[i].next;
                    ++ordinal;
                }
                continue;
            }
        }
        char path[192];
        if (!projection_path(path,parent,key,ordinal)) return "CHAT_RESOURCE_LIMIT";
        int text = field(j,i,"本文");
        const char *failure = NULL;
        if ((str_is(j,type,"文") || str_is(j,type,"部分文") || str_is(j,type,"引用")) &&
            nonempty_string(j,text)) {
            failure = project_language_text(p,j,i,text,path);
        } else if (str_is(j,type,"一覧")) {
            failure = project_language_blocks(p,j,field(j,i,"項目"),path,"項目",depth+1u);
        } else {
            if (!projection_separator(p)) return "CHAT_RESOURCE_LIMIT";
            md_write_json(p->wire,j,i);
            p->copied = true;
            if (str_is(j,type,"未変換") || str_is(j,type,"部分文") || str_is(j,type,"表")) ++p->unknown;
            else if (p->restore_context &&
                     p->restore_context->input_profile->core_c50_revision >= 84u &&
                     p->restore_context->input_profile->surface.c70_revision < 1u &&
                     str_is(j,type,"値") && field(j,i,"知識照会") >= 0 &&
                     str_is(j,field(j,field(j,i,"値"),"種別"),"定義")) ++p->text_count;
        }
        if (failure) return failure;
    }
    return p->wire->ok ? NULL : "CHAT_RESOURCE_LIMIT";
}

static const char *project_language_judgment(LanguageProjection *p, const MdJson *j, int judgment,
                                               const char *path, const char *only_part) {
    int body = field(j,judgment,"本体"), blocks = field(j,body,"成果ブロック");
    int result = field(j,body,"成果"), parts = field(j,result,"部分");
    if (kind(j,parts,MD_JSON_ARRAY)) {
        size_t ordinal = 0;
        bool selected = false;
        const char *base = "/本体/成果";
        for (int i = j->nodes[parts].child; i >= 0; i = j->nodes[i].next, ++ordinal) {
            int child = field(j,i,"判断");
            if (only_part && !str_is(j,field(j,child,"識別"),only_part)) continue;
            selected = true;
            char prefix[192], position[192], next[192];
            int n = snprintf(prefix,sizeof(prefix),"%s%s",path,base);
            if (n < 0 || n >= (int)sizeof(prefix) || !projection_path(position,prefix,"部分",ordinal))
                return "CHAT_RESOURCE_LIMIT";
            n = snprintf(next,sizeof(next),"%s/判断",position);
            if (n < 0 || n >= (int)sizeof(next)) return "CHAT_RESOURCE_LIMIT";
            const char *failure = project_language_judgment(p,j,child,next,NULL);
            if (failure) return failure;
        }
        return selected ? NULL : "CHAT_TARGET_MISSING";
    }
    if (only_part) return "CHAT_TARGET_MISSING";
    if (kind(j,blocks,MD_JSON_ARRAY)) {
        char parent[192];
        int n = snprintf(parent,sizeof(parent),"%s/本体",path);
        if (n < 0 || n >= (int)sizeof(parent)) return "CHAT_RESOURCE_LIMIT";
        return project_language_blocks(p,j,blocks,parent,"成果ブロック",0);
    }
    if (!projection_separator(p)) return "CHAT_RESOURCE_LIMIT";
    int type = field(j,result,"種別");
    if (str_is(j,type,"整数") || str_is(j,type,"数量") ||
        str_is(j,type,"定義") || str_is(j,type,"概念")) {
        md_write(p->wire,"{\"種別\":\"値\",\"値\":");
        md_write_json(p->wire,j,result);
    } else {
        int id = field(j,judgment,"識別");
        if (!nonempty_string(j,id)) return "CHAT_TARGET_UNSUPPORTED";
        md_write(p->wire,"{\"種別\":\"出典\",\"名称\":");
        md_write_json(p->wire,j,id);
        ++p->unknown;
    }
    md_write(p->wire,",\"成果位置\":");
    md_quote_n(p->wire,path,strlen(path));
    md_write(p->wire,"}");
    p->copied = true;
    return p->wire->ok ? NULL : "CHAT_RESOURCE_LIMIT";
}

static MdStatus restyle_archived_draft(const RequestContext *ctx, const MdRecorded *prior,
                                       const MdJson *saved, const MdLanguageOptions *view,
                                       const DraftRoleEdit *draft_role_edit,
                                       bool *handled, DecisionDetails *details, const char **reason);

static MdStatus rewrite_judgment(const RequestContext *ctx, const MdJson *j, int target,
                                 LanguageProjection *projection, size_t limit, bool characters,
                                 size_t selected_part,
                                 DecisionDetails *d, const char **reason) {
    int named = field(j,target,"識別"), expected = field(j,target,"成果操作");
    if (!object_size(j,target,1u+(named >= 0 ? 1u : 0u)+(expected >= 0 ? 1u : 0u)) ||
        (expected >= 0 && (!(ctx->input_profile->core_c50_revision >= 14) || named >= 0 || !nonempty_string(j,expected))) ||
        (named >= 0 && (!nonempty_string(j,named) ||
                        !md_identifier(j->nodes[named].text,j->nodes[named].text_len)))) return MD_REJECTED;
    const char *id = named >= 0 ? j->nodes[named].text : NULL;
    if (ctx->bound_id && !ctx->bound_document &&
        (!id || (ctx->replacement_from && !strcmp(id,ctx->replacement_from)))) id = ctx->bound_id;
    id = chat_recheck_target(ctx,id,d);
    bool known = preserve_chat_dependency(ctx,id,d);
    char root_id[MD_ID_LIMIT+1];
    const char *part = id ? strchr(id,'.') : NULL;
    const char *root = id;
    if (part) {
        size_t n = (size_t)(part-id);
        memcpy(root_id,id,n);
        root_id[n] = '\0';
        root = root_id;
    }
    bool local = local_chat_result(ctx,id) != NULL;
    const MdRecorded *prior = root || expected < 0 ? latest_judgment(ctx,local ? id : root) :
                                                    latest_typed_result(ctx,"会話",j->nodes[expected].text);
    if (!prior) { *reason = known ? "CHAT_TARGET_PARTIAL" : "CHAT_TARGET_MISSING"; return MD_OK; }
    const char *wire = md_record_wire(prior);
    MdJson saved;
    if (!wire || !md_json_parse(&saved,wire,strlen(wire)) || !header(&saved,"判断",prior->id,ctx->scope))
        return MD_ERROR;
    int saved_body = field(&saved,0,"本体");
    if (local && !str_is(&saved,field(&saved,saved_body,"状態"),"回答確定")) {
        *reason = "CHAT_TARGET_PARTIAL";
        return MD_OK;
    }
    const MdLanguageOptions *view = projection->options;
    if (projection->draft_role_edit) {
        if (part) { *reason = "CHAT_TARGET_UNSUPPORTED"; return MD_OK; }
        bool handled = false;
        MdStatus status = restyle_archived_draft(ctx,prior,&saved,view,projection->draft_role_edit,
                                                &handled,d,reason);
        if (!handled && status == MD_OK) *reason = "CHAT_TARGET_UNSUPPORTED";
        return status;
    }
    if ((ctx->input_profile->core_c50_revision >= 13) && !part && !limit && !projection->bullet &&
        projection->operation != MD_LANGUAGE_TRANSLATE && view->keep_source_language &&
        view->polite && !view->concise &&
        !projection->prohibition->literal && !projection->prohibition->categories) {
        bool handled = false;
        MdStatus status = restyle_archived_draft(ctx,prior,&saved,view,NULL,&handled,d,reason);
        if (handled || status != MD_OK) return status;
    }
    MdLanguageOptions inherited_view;
    if (ctx->input_profile->core_c50_revision >= 36 && view->keep_source_language) {
        int display=field(&saved,saved_body,"表示制約");
        int language=field(&saved,display,"言語");
        if (str_is(&saved,language,"en") || str_is(&saved,language,"ja")) {
            inherited_view=*view;
            inherited_view.english=str_is(&saved,language,"en");
            inherited_view.keep_source_language=false;
            projection->options=&inherited_view;
            d->locale=inherited_view.english ? "en" : "ja";
        }
    }
    MdWriter output = {d->quote,0,sizeof(d->quote),true};
    projection->wire = &output;
    projection->source_id = prior->id;
    projection->shared_result = (ctx->input_profile->core_c50_revision >= 24) && local;
    projection->selected_part = selected_part;
    if (projection->bullet) md_write(&output,"{\"種別\":\"一覧\",\"項目\":[");
    const char *failure = project_language_judgment(projection,&saved,0,"",part && !local ? id : NULL);
    if (!failure && projection->role_edit && projection->role_edits!=1u)
        failure="CHAT_LANGUAGE_UNSUPPORTED";
    if (!failure && selected_part && projection->part_index<selected_part) failure="CHAT_TARGET_MISSING";
    if (projection->bullet && !failure) md_write(&output,"]}");
    bool has_prohibition = projection->prohibition->literal || projection->prohibition->categories;
    size_t separators = projection->output_count ? projection->output_count-1u : 0u;
    size_t emitted = projection->chars + separators +
                     (projection->bullet ? 2u*projection->output_count : 0u);
    if (!failure && has_prohibition && projection->copied) failure = "CHAT_PROHIBITION_UNSUPPORTED";
    if (!failure && limit && (characters ? projection->copied || projection->unknown || emitted > limit :
                                           projection->output_count > limit))
        failure = "CHAT_CONSTRAINT_UNAVAILABLE";
    if (!failure && (!output.ok || output.len > MD_WIRE_CAP-1200)) failure = "CHAT_RESOURCE_LIMIT";
    if (!failure && !projection->text_count && !projection->unknown) failure = "CHAT_TARGET_UNSUPPORTED";
    if (failure) {
        d->quote[0] = '\0';
        *reason = failure;
        return MD_OK;
    }
    use_judgment(d,(ctx->input_profile->core_c50_revision >= 4) && part ? id : prior->id);
    d->content_id = id ? id : prior->id;
    if ((ctx->input_profile->core_c50_revision >= 14) && (!part || local) && str_is(&saved,field(&saved,saved_body,"選択範囲"),"一部"))
        d->partial_selection = true;
    d->language_partial = projection->text_count && projection->unknown;
    d->language_unresolved = !projection->text_count;
    *reason = d->language_unresolved ? "CHAT_LANGUAGE_UNSUPPORTED" :
              d->language_partial ? "CHAT_LANGUAGE_PARTIAL" : "CHAT_LANGUAGE_READY";
    return MD_OK;
}

static bool draft_locale(const RequestContext *ctx, const char *locale) {
    if (locale) return !strcmp(locale,"en");
    for (size_t i = ctx->begin; i < ctx->end; ++i) {
        unsigned char c = (unsigned char)ctx->source[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) return true;
        if (c >= 0x80u) return false;
    }
    return false;
}

static const char *draft_name_constraint(const MdCompositionInput *input, bool grounded_headings) {
    const char *fields[] = {input->audience,input->purpose,
                            input->deadline_kind ? NULL : input->deadline,
                            input->message,input->action};
    bool complete = true;
    for (size_t i = 0; i < sizeof(fields)/sizeof(*fields); ++i) {
        const char *field = fields[i];
        if (!field) continue;
        bool named = false;
        bool proved = md_language_check_names(field,strlen(field),i >= 3,grounded_headings,&named);
        if (named) return "CHAT_PROHIBITION_CONFLICT";
        if (!proved) complete = false;
    }
    return complete ? NULL : "CHAT_PROHIBITION_UNSUPPORTED";
}

static const char *draft_target_language(MdCompositionInput *input, char message[1025],
                                        const MdLanguageOptions *grammar, bool use_shared_grammar) {
    const int target = input->english ? 1 : 0;
    if (input->action) {
        int found = md_language_locale_hint(input->action,strlen(input->action));
        if (found >= 0 && found != target) return "CHAT_CONSTRAINT_UNAVAILABLE";
    }
    if (!input->message) return NULL;
    size_t bytes = strlen(input->message);
    int found = md_language_locale_hint(input->message,bytes);
    if (found < 0 || found == target) return NULL;
    MdLanguageOptions options = {
        .extended=true, .contextual=true, .discourse=grammar->discourse,
        .semantic_roles=grammar->semantic_roles, .aspectual=grammar->aspectual,
        .noun_morphology=grammar->noun_morphology
    };
    if (use_shared_grammar) options = *grammar;
    options.english = input->english;
    options.keep_source_language = options.partial_clauses = options.polite = options.concise = false;
    MdLanguageResult result;
    MdLanguageStatus status = md_language_generate(MD_LANGUAGE_TRANSLATE,input->message,bytes,0,bytes,&options,&result);
    if (status != MD_LANGUAGE_COMPLETE || !result.count) return "CHAT_DRAFT_TRANSLATION_REQUIRED";
    MdWriter w = {message,0,1025,true};
    for (size_t i = 0; i < result.count; ++i) {
        if (i && input->english) md_write(&w," ");
        md_write(&w,result.pieces[i].text);
    }
    if (!w.ok) return "CHAT_RESOURCE_LIMIT";
    input->message = message;
    return NULL;
}

static MdStatus compose_draft(const MdCompositionInput *input,
                               const DraftMessage *provenance,
                               const LanguageProhibition *prohibition, size_t limit,
                               bool characters, bool bullet, bool grounded_headings,
                               DecisionDetails *d, const char **reason) {
    char text[MD_COMPOSITION_CAP];
    MdCompositionStatus built = md_composition_render(input,text);
    if (built != MD_COMPOSE_COMPLETE) {
        *reason = built == MD_COMPOSE_LIMIT ? "CHAT_RESOURCE_LIMIT" :
                  built == MD_COMPOSE_NEEDS_CONTENT ? "CHAT_DRAFT_MESSAGE_REQUIRED" :
                  built == MD_COMPOSE_CONSTRAINT ? "CHAT_CONSTRAINT_UNAVAILABLE" :
                  built == MD_COMPOSE_UNSUPPORTED_CONTENT ? "CHAT_LANGUAGE_UNSUPPORTED" :
                                                            "CHAT_LANGUAGE_INPUT_INVALID";
        return MD_OK;
    }
    if ((prohibition->literal && prohibited_literal(text,prohibition->literal,prohibition->whole_word)) ||
        ((prohibition->categories & PROHIBIT_DIGIT) && contains_digit(text))) {
        *reason = "CHAT_PROHIBITION_CONFLICT";
        return MD_OK;
    }
    if (prohibition->categories & PROHIBIT_NAME) {
        const char *violation = draft_name_constraint(input,grounded_headings);
        if (violation) {
            *reason = input->preview && !strcmp(violation,"CHAT_PROHIBITION_UNSUPPORTED") ?
                      "CHAT_DRAFT_MESSAGE_REQUIRED" : violation;
            return MD_OK;
        }
    }
    size_t bytes = strlen(text);
    if (bullet || (limit && (characters ? scalar_count(text) > limit : !input->sentences))) {
        *reason = "CHAT_CONSTRAINT_UNAVAILABLE";
        return MD_OK;
    }
    MdWriter w = {d->quote,0,sizeof(d->quote),true};
    md_write(&w,"{\"種別\":\"文\",\"本文\":");
    md_quote_n(&w,text,bytes);
    md_write(&w,",\"資料ID\":");
    md_quote_n(&w,provenance->origin_id,strlen(provenance->origin_id));
    char position[90];
    int n = snprintf(position,sizeof(position),",\"原文位置\":{\"開始\":%zu,\"終了\":%zu}}",
                     provenance->begin,provenance->end);
    if (n < 1 || (size_t)n >= sizeof(position)) return MD_ERROR;
    md_write(&w,position);
    if (!w.ok || w.len > MD_WIRE_CAP-1200) {
        d->quote[0] = '\0';
        *reason = "CHAT_RESOURCE_LIMIT";
        return MD_OK;
    }
    d->content_id = provenance->origin_id;
    d->locale = input->english ? "en" : "ja";
    d->language_partial = input->preview;
    *reason = input->preview ? "CHAT_DRAFT_MESSAGE_REQUIRED" : "CHAT_LANGUAGE_READY";
    return MD_OK;
}

static MdLanguageOptions chat_language_options(const RequestContext *ctx, const char *locale,
                                              bool polite, bool concise, const char *purpose,
                                              const char *audience, const char *deadline,
                                              const char *deadline_kind) {
    MdLanguageOptions options=ctx->input_profile->language;
    options.english=locale && !strcmp(locale,"en");
    options.polite=polite;
    options.concise=concise;
    options.purpose=purpose;
    options.audience=audience;
    options.deadline=deadline;
    options.keep_source_language=!locale;
    options.deadline_kind=deadline_kind;
    return options;
}

static bool stored_semantic_role(const MdJson *j,int node,MdLanguageSemanticRole *out) {
    if (!nonempty_string(j,node) || !out) return false;
    const char *name=j->nodes[node].text;
    size_t bytes=j->nodes[node].text_len;
    for (MdLanguageSemanticRole role=MD_LANGUAGE_ROLE_SUBJECT;
         role<=MD_LANGUAGE_ROLE_TIME;role++) {
        const char *canonical=md_language_semantic_role_name(role);
        if (canonical && strlen(canonical)==bytes && !memcmp(name,canonical,bytes)) {
            *out=role;
            return true;
        }
    }
    return false;
}

static int stored_activity_roles(const MdJson *j,int body) {
    int event=conversation_event_block(j,body);
    if (event<0 || !str_is(j,field(j,event,"発話行為"),"活動") ||
        !str_is(j,field(j,field(j,event,"会話記述"),"種類"),"活動")) return -1;
    int roles=field(j,field(j,event,"会話記述"),"意味役割");
    if (!kind(j,roles,MD_JSON_ARRAY) || j->nodes[roles].child<0) return -1;
    bool referent=false;
    for (int item=j->nodes[roles].child;item>=0;item=j->nodes[item].next) {
        MdLanguageSemanticRole role;
        if (!kind(j,item,MD_JSON_OBJECT) ||
            !stored_semantic_role(j,field(j,item,"役割"),&role) ||
            !nonempty_string(j,field(j,item,"値"))) return -1;
        if (role!=MD_LANGUAGE_ROLE_UNRESOLVED && role!=MD_LANGUAGE_ROLE_TIME) referent=true;
    }
    return referent ? roles : -1;
}

static bool remember_stored_activity_roles(MdLanguageDiscourse *discourse,const MdJson *j,int roles,
                                           bool source_english,bool current_focus,bool *used) {
    for (int item=j->nodes[roles].child;item>=0;item=j->nodes[item].next) {
        MdLanguageSemanticRole role;
        (void)stored_semantic_role(j,field(j,item,"役割"),&role);
        if (role==MD_LANGUAGE_ROLE_UNRESOLVED || role==MD_LANGUAGE_ROLE_TIME) continue;
        const MdJsonNode *value=&j->nodes[field(j,item,"値")];
        if (!md_language_discourse_remember_role_at_focus(discourse,value->text,value->text_len,
                                                          source_english,role,current_focus)) return false;
        *used=true;
    }
    return true;
}

static MdStatus chat_language_history_discourse(const RequestContext *ctx,const ChatSource *source,
                                                DecisionDetails *details,
                                                MdLanguageDiscourse **out) {
    *out=NULL;
    if (!source || !source->text || source->begin>=source->end || source->end>source->length)
        return MD_OK;
    MdLanguageDiscourse *discourse=md_language_discourse_open();
    if (!discourse) return MD_ERROR;
    size_t visible=ctx->count<ctx->turn ? ctx->count : ctx->turn ? ctx->turn-1u : 0u;
    bool populated=false, full=false;
    for (size_t at=visible;at>0u && !full;--at) {
        const MdRecorded *record=&ctx->records[at-1u];
        if (record->topic_break) break;
        if (!record->active || record->cancelled || record->kind!=MD_SAVE_JUDGMENT) continue;
        const char *wire=presented_judgment_wire(record);
        if (!wire) continue;
        MdJson saved;
        if (!md_json_parse(&saved,wire,strlen(wire)) || !header(&saved,"判断",record->id,ctx->scope)) {
            md_language_discourse_close(discourse);
            return MD_ERROR;
        }
        ConversationReportIterator latest_reports;
        conversation_report_iterator_init(&latest_reports,&saved);
        int latest_focus_body=-1;
        for (int candidate=conversation_report_iterator_next_body(&latest_reports);
             candidate>=0;candidate=conversation_report_iterator_next_body(&latest_reports))
            if (stored_activity_roles(&saved,candidate)>=0) latest_focus_body=candidate;
        if (latest_focus_body<0) continue;
        MdJson origin;
        const char *prior_source=NULL;
        size_t prior_bytes=0;
        if (!chat_natural_source(ctx,record,&origin,&prior_source,&prior_bytes)) continue;
        int prior_language=md_language_locale_hint(prior_source,prior_bytes);
        if (prior_language<0) continue;
        bool prior_english=prior_language!=0;
        bool used_record=false;
        int focus_roles=stored_activity_roles(&saved,latest_focus_body);
        if (focus_roles>=0 && !remember_stored_activity_roles(discourse,&saved,focus_roles,
                                                               prior_english,!populated,&used_record))
            full=true;
        ConversationReportIterator reports;
        conversation_report_iterator_init(&reports,&saved);
        for (int body=conversation_report_iterator_next_body(&reports);
             body>=0 && !full;body=conversation_report_iterator_next_body(&reports)) {
            if (body==latest_focus_body) continue;
            int roles=stored_activity_roles(&saved,body);
            if (roles>=0 && !remember_stored_activity_roles(discourse,&saved,roles,
                                                            prior_english,false,&used_record)) full=true;
        }
        if (used_record) {
            use_judgment(details,record->id);
            populated=true;
        }
    }
    if (!populated) {
        md_language_discourse_close(discourse);
        return MD_OK;
    }
    md_language_discourse_anchor(discourse,source->begin);
    *out=discourse;
    return MD_OK;
}

static MdStatus chat_language(const RequestContext *ctx, const MdJson *j, int op, int target,
                               int display, MdLanguageOperation operation,
                               const MdLanguageRoleEdit *role_edit,
                               const DraftRoleEdit *draft_role_edit,
                               const MdLanguageOptions *draft_view, DecisionDetails *d,
                               const char **reason) {
    int lang = field(j,display,"言語"), count = field(j,display,"量");
    int unit = field(j,display,"量種別"), format = field(j,display,"形式");
    int style = field(j,display,"文体"), composition = field(j,op,"作文");
    int semantic_constraints = field(j,op,"意味制約");
    int result_part_node = field(j,op,"参照部分");
    d->language_data = ctx->input_profile->language_data_version;
    size_t display_fields = (lang >= 0 ? 1u : 0u)+(count >= 0 ? 1u : 0u)+(unit >= 0 ? 1u : 0u)+
                            (format >= 0 ? 1u : 0u)+(style >= 0 ? 1u : 0u);
    if (!object_size(j,display,display_fields)) return MD_REJECTED;
    size_t selected_part=0;
    if (result_part_node>=0 &&
        (operation==MD_LANGUAGE_DRAFT || !str_is(j,field(j,target,"種別"),"判断") ||
         !nonnegative_index(j,result_part_node,MD_LANGUAGE_PIECE_LIMIT,&selected_part) || !selected_part))
        return MD_REJECTED;
    bool bullet = str_is(j,format,"箇条書き"), characters = str_is(j,unit,"文字");
    const char *const role_keys[] = {"目的","読者","期限","禁止事項","伝達内容","依頼行動"};
    char values[4][MD_DRAFT_ROLE_VALUE_CAP+1u] = {{0}};
    char direct_message[1025], direct_action[513];
    size_t content_begin = 0, content_end = 0;
    const char *roles[6] = {0};
    LanguageProhibition prohibition = {0};
    MdCompositionFormat draft_format = MD_COMPOSE_NOTE;
    const char *deadline_kind = NULL;
    bool literal_deadline = false, declared_message = false;
    if (composition >= 0) {
        int message_form = field(j,composition,"伝達形式"), ban_form = field(j,composition,"禁止形式");
        int attachment = field(j,composition,"付帯指示位置");
        bool new_forms = message_form >= 0 || ban_form >= 0 || attachment >= 0;
        if (new_forms && (!(ctx->input_profile->core_c50_revision >= 17) || operation != MD_LANGUAGE_DRAFT)) return MD_REJECTED;
        if (message_form >= 0 &&
            (!str_is(j,message_form,"報告") || field(j,composition,"伝達内容") < 0)) return MD_REJECTED;
        if (ban_form >= 0 &&
            (!str_is(j,ban_form,"語") || field(j,composition,"禁止事項") < 0)) return MD_REJECTED;
        declared_message = message_form >= 0;
        size_t fields = (declared_message ? 1u : 0u)+(ban_form >= 0 ? 1u : 0u);
        for (size_t i = 0; i < sizeof(roles)/sizeof(*roles); ++i) {
            int node = field(j,composition,role_keys[i]);
            if (node < 0) continue;
            size_t begin, end;
            if (!span_value(j,node,ctx->source,ctx->source_len,&begin,&end) ||
                begin < ctx->begin || end > ctx->end) return MD_REJECTED;
            if (i >= 4) {
                if (!(ctx->input_profile->core_c50_revision >= 4) || operation != MD_LANGUAGE_DRAFT ||
                    (!(i == 4 && declared_message) && i != 5 && !quoted_constraint(ctx,begin,end)))
                    return MD_REJECTED;
                if (!content_end || begin < content_begin) content_begin = begin;
                if (end > content_end) content_end = end;
            }
            ++fields;
            char *value = i < 4 ? values[i] : i == 4 ? direct_message : direct_action;
            size_t capacity = i < 4 ? sizeof(values[0]) : i == 4 ? sizeof(direct_message) : sizeof(direct_action);
            if (end-begin >= capacity) {
                *reason = "CHAT_CONSTRAINT_UNAVAILABLE";
                return MD_OK;
            }
            memcpy(value,ctx->source+begin,end-begin);
            value[end-begin] = '\0';
            if (i == 3) {
                if (ban_form >= 0 || quoted_constraint(ctx,begin,end)) {
                    prohibition.literal = value;
                    prohibition.whole_word = ban_form >= 0;
                } else if (!(ctx->input_profile->core_c50_revision >= 3) || !prohibition_categories(value,&prohibition.categories)) {
                    *reason = "CHAT_PROHIBITION_UNSUPPORTED";
                    return MD_OK;
                }
            } else {
                roles[i] = value;
                if (i == 2 && (ctx->input_profile->core_c50_revision >= 13)) literal_deadline = quoted_constraint(ctx,begin,end);
            }
        }
        int genre = field(j,composition,"文書形式");
        if (genre >= 0) {
            if (!(ctx->input_profile->core_c50_revision >= 4) || operation != MD_LANGUAGE_DRAFT) return MD_REJECTED;
            if (str_is(j,genre,"メール")) draft_format = MD_COMPOSE_EMAIL;
            else if (str_is(j,genre,"案内")) draft_format = MD_COMPOSE_NOTICE;
            else if (!str_is(j,genre,"メモ") && !((ctx->input_profile->core_c50_revision >= 17) && str_is(j,genre,"文面")))
                return MD_REJECTED;
            ++fields;
        }
        int deadline = field(j,composition,"期限区分");
        if (deadline >= 0) {
            if (!roles[2] || (!str_is(j,deadline,"today") && !str_is(j,deadline,"tomorrow") &&
                !str_is(j,deadline,"yesterday") && !str_is(j,deadline,"now"))) return MD_REJECTED;
            deadline_kind = j->nodes[deadline].text;
            ++fields;
        }
        if (attachment >= 0) {
            size_t begin, end;
            if (!span_value(j,attachment,ctx->source,ctx->source_len,&begin,&end) ||
                begin < ctx->begin || begin < content_end || end > ctx->end) return MD_REJECTED;
            ++fields;
        }
        if (!object_size(j,composition,fields)) return MD_REJECTED;
    }
    if (draft_role_edit && operation == MD_LANGUAGE_DRAFT) {
        size_t index = draft_role_edit->role == DRAFT_ROLE_PURPOSE ? 0u :
                       draft_role_edit->role == DRAFT_ROLE_AUDIENCE ? 1u : 2u;
        if (!draft_role_edit->value || !draft_role_edit->bytes ||
            draft_role_edit->bytes >= sizeof(values[index])) {
            *reason = "CHAT_CONSTRAINT_UNAVAILABLE";
            return MD_OK;
        }
        memcpy(values[index],draft_role_edit->value,draft_role_edit->bytes);
        values[index][draft_role_edit->bytes] = '\0';
        roles[index] = values[index];
        if (index == 2u) { deadline_kind = NULL; literal_deadline = false; }
    }
    const char *locale = lang >= 0 ? j->nodes[lang].text : ctx->bound_locale;
    if (operation == MD_LANGUAGE_TRANSLATE && !locale) {
        *reason = "CHAT_LANGUAGE_REQUIRED";
        return MD_OK;
    }
    if (!(ctx->input_profile->core_c50_revision >= 4) && operation == MD_LANGUAGE_DRAFT && !(roles[0] || roles[1] || roles[2])) {
        *reason = "CHAT_DRAFT_CONTEXT_REQUIRED";
        return MD_OK;
    }
    if (operation != MD_LANGUAGE_DRAFT && (roles[0] || roles[1] || roles[2])) {
        *reason = "CHAT_CONSTRAINT_UNAVAILABLE";
        return MD_OK;
    }

    size_t limit = 0;
    if ((format >= 0 && !bullet && !str_is(j,format,"文")) ||
        (style >= 0 && !str_is(j,style,"簡潔") && !str_is(j,style,"平易") && !str_is(j,style,"丁寧") &&
         !str_is(j,style,"親しみやすい") &&
         !(ctx->input_profile->surface.c70_revision >= 69 && str_is(j,style,"自然"))) ||
        (unit >= 0 && !characters && !str_is(j,unit,"文") && !str_is(j,unit,"項目")) ||
        (count >= 0 && (!nonnegative_index(j,count,characters ? MD_TEXT_LIMIT : MD_LANGUAGE_PIECE_LIMIT,&limit) ||
                       !limit))) {
        *reason = "CHAT_CONSTRAINT_UNAVAILABLE";
        return MD_OK;
    }

    MdLanguageOptions options = chat_language_options(ctx,locale,str_is(j,style,"丁寧"),
                                                      str_is(j,style,"簡潔"),roles[0],roles[1],
                                                      roles[2],deadline_kind);
    options.friendly = str_is(j,style,"親しみやすい");
    options.preserve_names = semantic_constraints >= 0 &&
                             field(j,semantic_constraints,"固有名詞保持") >= 0;
    options.preserve_tense = semantic_constraints >= 0 &&
                             field(j,semantic_constraints,"時制保持") >= 0;
    int type = field(j,target,"種別");
    if ((ctx->input_profile->core_c50_revision >= 4) && operation == MD_LANGUAGE_DRAFT &&
        (str_is(j,type,"話題") ||
         ((roles[4] || roles[5] || ctx->draft_message) && !str_is(j,type,"未確定")))) {
        *reason = "CHAT_CONSTRAINT_UNAVAILABLE";
        return MD_OK;
    }
    size_t quoted_begin = 0, quoted_end = 0;
    bool quoted_draft = (ctx->input_profile->core_c50_revision >= 11) && operation == MD_LANGUAGE_DRAFT && str_is(j,type,"原文") &&
        span_value(j,field(j,target,"原文位置"),ctx->source,ctx->source_len,&quoted_begin,&quoted_end) &&
        quoted_begin >= ctx->begin && quoted_end <= ctx->end &&
        quoted_constraint(ctx,quoted_begin,quoted_end);
    bool have_draft_content = roles[4] || roles[5] || ctx->draft_message || quoted_draft;
    bool preview = (ctx->input_profile->core_c50_revision >= 11) && !have_draft_content &&
                   str_is(j,type,"未確定") && (roles[0] || roles[1] || roles[2]);
    if ((ctx->input_profile->core_c50_revision >= 4) && operation == MD_LANGUAGE_DRAFT && (have_draft_content || preview)) {
        DraftMessage content = {.origin_id=ctx->oid,.begin=preview ? ctx->begin : content_begin,
                                .end=preview ? ctx->end : content_end};
        char supplied[1025];
        const char *message = roles[4];
        if (ctx->draft_message || quoted_draft) {
            content = quoted_draft ? (DraftMessage){.origin_id=ctx->oid,.source=ctx->source,
                                                    .begin=quoted_begin,.end=quoted_end}
                                   : *ctx->draft_message;
            size_t bytes = content.end-content.begin;
            if (bytes >= sizeof(supplied)) {
                *reason = "CHAT_RESOURCE_LIMIT";
                return MD_OK;
            }
            memcpy(supplied,content.source+content.begin,bytes);
            supplied[bytes] = '\0';
            message = supplied;
        }
        bool english = draft_locale(ctx,locale);
        const char *resolved_deadline = (ctx->input_profile->core_c50_revision >= 13) && roles[2] && !deadline_kind && !literal_deadline ?
                                        md_language_time_label(roles[2],strlen(roles[2]),english) : NULL;
        MdCompositionInput input = {
            .english = english, .polite = draft_view ? draft_view->polite : str_is(j,style,"丁寧"),
            .concise = draft_view ? draft_view->concise : str_is(j,style,"簡潔"),
            .friendly = draft_view ? draft_view->friendly : str_is(j,style,"親しみやすい"),
            .format = draft_format,
            .audience = roles[1], .purpose = roles[0],
            .deadline = resolved_deadline ? resolved_deadline : roles[2],
            .deadline_kind = resolved_deadline ? resolved_deadline : deadline_kind,
            .message = message, .action = roles[5], .preview = preview,
            .sentences = (ctx->input_profile->core_c50_revision >= 17) && str_is(j,unit,"文") ? limit : 0u,
            .analyze_message = declared_message, .grammar = (ctx->input_profile->core_c50_revision >= 17) ? &options : NULL
        };
        char translated[1025];
        if (locale && !declared_message) {
            const char *mismatch = draft_target_language(&input,translated,&options,(ctx->input_profile->core_c50_revision >= 11));
            if (mismatch) { *reason = mismatch; return MD_OK; }
        }
        return compose_draft(&input,&content,&prohibition,limit,characters,bullet,(ctx->input_profile->core_c50_revision >= 13),d,reason);
    }
    if ((ctx->input_profile->core_c50_revision >= 3) && operation != MD_LANGUAGE_DRAFT &&
        (str_is(j,type,"判断") || (ctx->bound_id && !ctx->bound_document && str_is(j,type,"未確定")))) {
        if (locale) d->locale = locale;
        LanguageProjection projection = {
            .options = &options, .role_edit = role_edit, .prohibition = &prohibition,
            .draft_role_edit = draft_role_edit,
            .operation = role_edit ? MD_LANGUAGE_TRANSLATE : operation, .bullet = bullet,
            .restore_context = (ctx->input_profile->core_c50_revision >= 27) ? ctx : NULL
        };
        return rewrite_judgment(ctx,j,target,&projection,limit,characters,selected_part,d,reason);
    }
    char result_text[MD_TEXT_LIMIT+1u];
    ChatSource source = {.result_buffer=result_text,.result_buffer_capacity=sizeof result_text};
    source.prefer_result = true;
    source.allow_partial_result = true;
    MdStatus selected = chat_source(ctx,j,target,&source,d,reason);
    if (selected != MD_OK) return selected;
    if (!source.text) {
        if ((ctx->input_profile->core_c50_revision >= 4) && operation == MD_LANGUAGE_DRAFT && str_is(j,type,"未確定"))
            *reason = "CHAT_DRAFT_MESSAGE_REQUIRED";
        return MD_OK;
    }
    if (source.partial_result) {
        d->partial_selection=true;
        d->source_incomplete=true;
    }
    if (locale) d->locale = locale;
    MdLanguageResult result = {0};
    MdLanguageDiscourse *history_discourse=NULL;
    MdLanguageOptions generation=options;
    bool current_natural_source=ctx->natural_input && ctx->oid && source.id &&
        !strcmp(source.id,ctx->oid) && options.discourse && options.cross_sentence_role_resolution &&
        (operation==MD_LANGUAGE_TRANSLATE || operation==MD_LANGUAGE_REWRITE);
    if (current_natural_source) {
        MdStatus history_status=chat_language_history_discourse(ctx,&source,d,&history_discourse);
        if (history_status!=MD_OK) return history_status;
        if (history_discourse) generation.discourse_context=history_discourse;
    }
    MdLanguageStatus status = source.length > MD_TEXT_LIMIT ? MD_LANGUAGE_LIMIT :
        md_language_generate(operation,source.text,source.length,source.begin,source.end,&generation,&result);
    md_language_discourse_close(history_discourse);
    if (status == MD_LANGUAGE_LIMIT) { *reason = "CHAT_RESOURCE_LIMIT"; return MD_OK; }
    if (status == MD_LANGUAGE_INVALID) { *reason = "CHAT_LANGUAGE_INPUT_INVALID"; return MD_OK; }
    if (status == MD_LANGUAGE_CONSTRAINT) { *reason = "CHAT_INPUT_CONSTRAINT_UNRESOLVED"; return MD_OK; }
    if (limit && (!characters ? result.count > limit : result.unresolved != 0)) {
        *reason = "CHAT_CONSTRAINT_UNAVAILABLE";
        return MD_OK;
    }
    if ((prohibition.literal || prohibition.categories) && result.unresolved) {
        *reason = "CHAT_PROHIBITION_UNSUPPORTED";
        return MD_OK;
    }
    size_t emitted = result.count ? result.count-1u+(bullet ? 2u*result.count : 0u) : 0u;
    for (size_t i = 0; i < result.count; ++i) {
        const MdLanguagePiece *piece = &result.pieces[i];
        const char *violation = language_prohibition_failure(&prohibition,piece);
        if (violation) { *reason = violation; return MD_OK; }
        if (piece->resolved) emitted += scalar_count(piece->text);
    }
    if (limit && characters && emitted > limit) {
        *reason = "CHAT_CONSTRAINT_UNAVAILABLE";
        return MD_OK;
    }

    MdWriter w = {d->quote,0,sizeof(d->quote),true};
    if (bullet && result.count) md_write(&w,"{\"種別\":\"一覧\",\"項目\":[");
    for (size_t i = 0; i < result.count; ++i) {
        if (i) md_write(&w,",");
        language_block(&w,&source,&result.pieces[i],NULL,-1);
    }
    if (bullet && result.count) md_write(&w,"]}");
    if (!w.ok || w.len > MD_WIRE_CAP-1200) {
        d->quote[0] = '\0';
        *reason = "CHAT_RESOURCE_LIMIT";
    } else {
        d->content_id = source.id;
        d->language_partial = status == MD_LANGUAGE_PARTIAL;
        d->language_unresolved = status == MD_LANGUAGE_UNSUPPORTED;
        *reason = d->language_unresolved ? "CHAT_LANGUAGE_UNSUPPORTED" :
                  d->language_partial ? "CHAT_LANGUAGE_PARTIAL" : "CHAT_LANGUAGE_READY";
    }
    return MD_OK;
}


static const char *archived_draft_dependency(const MdJson *saved, const char *role) {
    int deps = field(saved,0,"依存");
    const char *match = NULL;
    if (!kind(saved,deps,MD_JSON_ARRAY)) return NULL;
    for (int i = saved->nodes[deps].child; i >= 0; i = saved->nodes[i].next) {
        if (!str_is(saved,field(saved,i,"役割"),role)) continue;
        if (match) return NULL;
        match = identifier_node(saved,field(saved,i,"対象ID"));
        if (!match) return NULL;
    }
    return match;
}

static MdStatus restyle_archived_draft(const RequestContext *ctx, const MdRecorded *prior,
                                       const MdJson *saved, const MdLanguageOptions *view,
                                       const DraftRoleEdit *draft_role_edit,
                                       bool *handled, DecisionDetails *details, const char **reason) {
    int result = field(saved,0,"本体");
    const MdRecorded *draft = prior;
    MdJson original_draft;
    if ((ctx->input_profile->core_c50_revision >= 17) && field(saved,result,"起草元参照") >= 0) {
        const char *id = identifier_node(saved,field(saved,result,"起草元参照"));
        if (!id || !strcmp(id,prior->id)) return MD_REJECTED;
        draft = latest_judgment(ctx,id);
        const char *wire = draft ? md_record_wire(draft) : NULL;
        if (!wire) { *handled = true; *reason = "CHAT_TARGET_MISSING"; return MD_OK; }
        if (!md_json_parse(&original_draft,wire,strlen(wire)) ||
            !header(&original_draft,"判断",id,ctx->scope)) return MD_ERROR;
        saved = &original_draft;
        result = field(saved,0,"本体");
        if (field(saved,result,"起草元参照") >= 0) return MD_REJECTED;
    }
    int blocks = field(saved,result,"成果ブロック");
    if (!str_is(saved,field(saved,result,"状態"),"回答確定") || !kind(saved,blocks,MD_JSON_ARRAY))
        return MD_OK;
    int block = saved->nodes[blocks].child;
    if (block < 0 || saved->nodes[block].next >= 0 || !str_is(saved,field(saved,block,"種別"),"文"))
        return MD_OK;
    const char *request_id = archived_draft_dependency(saved,"要求");
    const char *origin_id = archived_draft_dependency(saved,"原文");
    const char *answer_id = archived_draft_dependency(saved,"回答原文");
    if (!request_id || !origin_id || strncmp(request_id,"request-",8)) return MD_OK;
    char owner_id[MD_ID_LIMIT+1];
    int bytes = snprintf(owner_id,sizeof(owner_id),"judgment-%s",request_id+8);
    if (bytes < 0 || bytes >= (int)sizeof(owner_id)) return MD_OK;
    const MdRecorded *owner = latest_judgment(ctx,owner_id);
    if (!owner || !owner->request_wire || !owner->origin_wire) return MD_OK;

    MdJson request, origin;
    if (!md_json_parse(&request,owner->request_wire,strlen(owner->request_wire)) ||
        !md_json_parse(&origin,owner->origin_wire,strlen(owner->origin_wire)) ||
        !header(&request,"要求",request_id,ctx->scope) || !header(&origin,"原文",origin_id,ctx->scope))
        return MD_ERROR;
    int branch = field(&request,0,"本体"), op = field(&request,branch,"操作");
    int conditions = field(&request,branch,"条件参照");
    int origin_body = field(&origin,0,"本体"), source = field(&origin,origin_body,"原文");
    int version = field(&origin,origin_body,"入力版");
    MdInputGrammar archived = nonempty_string(&origin,version) ?
        md_input_grammar_from_version(origin.nodes[version].text) : MD_INPUT_LEGACY;
    MdInputProfile archived_profile=md_input_profile(archived);
    bool supported = archived_profile.core_c50_revision==13u ||
                     (ctx->input_profile->core_c50_revision>=17u && archived_profile.core_c50_revision>=14u);
    if (!str_is(&request,field(&request,op,"機能"),"起草") ||
        !kind(&request,conditions,MD_JSON_ARRAY) || request.nodes[conditions].child >= 0 ||
        !object_size(&request,field(&request,branch,"制約"),0) ||
        !supported || !kind(&origin,source,MD_JSON_STRING)) return MD_OK;

    RequestContext rerun = *ctx;
    rerun.oid = origin_id;
    rerun.source = origin.nodes[source].text;
    rerun.source_len = origin.nodes[source].text_len;
    rerun.draft_message = NULL;
    if (!span_value(&request,field(&request,branch,"原文位置"),rerun.source,rerun.source_len,
                    &rerun.begin,&rerun.end)) return MD_ERROR;

    MdJson answer;
    DraftMessage message = {0};
    if (answer_id) {
        if (!draft->origin_wire || !md_json_parse(&answer,draft->origin_wire,strlen(draft->origin_wire)) ||
            !header(&answer,"原文",answer_id,ctx->scope) ||
            !str_is(saved,field(saved,block,"資料ID"),answer_id)) return MD_OK;
        int text = field(&answer,field(&answer,0,"本体"),"原文");
        if (!kind(&answer,text,MD_JSON_STRING)) return MD_ERROR;
        message = (DraftMessage){.source=answer.nodes[text].text,.bytes=answer.nodes[text].text_len,
                                 .origin_id=answer_id};
        if (!span_value(saved,field(saved,block,"原文位置"),message.source,message.bytes,
                        &message.begin,&message.end)) return MD_ERROR;
        rerun.draft_message = &message;
    }

    *handled = true;
    MdStatus status = chat_language(&rerun,&request,op,field(&request,op,"参照"),
                                    field(&request,op,"表示"),MD_LANGUAGE_DRAFT,NULL,
                                    draft_role_edit,view,details,reason);
    if (status == MD_OK && details->content_id) {
        use_judgment(details,prior->id);
        if ((ctx->input_profile->core_c50_revision >= 17)) {
            details->draft_basis = draft->id;
            if (draft != prior) use_judgment(details,draft->id);
        }
        details->content_id = prior->id;
    }
    return status;
}

static void quote_summary(MdWriter *w, const ChatSource *source, MdChatSpan selected,
                          const MdChatSpan *equivalents, size_t equivalent_count, bool compact) {
    quote_fields(w,source->text,selected.begin,selected.end,source->id,source->citation,
                 source->literal,source->literal ? NULL : &source->saved);
    if (equivalent_count) {
        md_write(w,compact ? ",\"同内容の範囲列\":[" : ",\"同内容の原文位置\":[");
        for (size_t i = 0; i < equivalent_count; ++i) {
            char range[80];
            int n = snprintf(range,sizeof(range),compact ? "%s%zu,%zu" : "%s{\"開始\":%zu,\"終了\":%zu}",
                             i ? "," : "",equivalents[i].begin,equivalents[i].end);
            if (n < 1 || (size_t)n >= sizeof(range)) { w->ok = false; return; }
            md_write(w,range);
        }
        md_write(w,"]");
    }
    md_write(w,"}");
}

typedef struct {
    MdLanguageMeaning meaning;
    const char *category;
    size_t group;
    bool known;
} ChatOrganizationItem;

static bool equal_chat_span(const ChatSource *a, MdChatSpan x, const ChatSource *b, MdChatSpan y);

static bool comparison_meaning_for_grammar(const char *source,size_t bytes,
                                           MdInputGrammar grammar,MdLanguageMeaning *out) {
    MdInputProfile profile=md_input_profile(grammar);
    if (profile.language.verb_profile_type_refinement)
        return md_language_comparison_meaning_with_verb_profile_refinement(source,bytes,out);
    return profile.verb_role_meaning ?
           md_language_comparison_meaning_with_verb_roles(source,bytes,out) :
           md_language_comparison_meaning(source,bytes,out);
}

static bool write_chat_organization(MdWriter *w, const ChatSource *source,
                                    const MdChatResult *selected, bool json,
                                    bool exact_text, MdKnowledge *knowledge,
                                    bool compare_quantities, MdInputGrammar grammar,
                                    bool *partial)
{
    ChatOrganizationItem items[MD_CHAT_RESULT_LIMIT] = {0};
    size_t groups=0;
    for (size_t i=0; i<selected->count; ++i) {
        MdChatSpan span=selected->spans[i];
        ChatOrganizationItem *item=&items[i];
        item->known=comparison_meaning_for_grammar(source->text+span.begin,
            span.end-span.begin,grammar,&item->meaning);
        if (item->known && compare_quantities)
            item->known=md_meaning_collect_quantities(knowledge,source->text+span.begin,
                                                   span.end-span.begin,&item->meaning);
        if (!item->known) item->meaning=(MdLanguageMeaning){0};
        item->category=item->known ? "独立内容" : "比較不能";
        size_t best=selected->count;
        ChatMeaningMatch best_match=CHAT_MEANING_DIFFERENT;
        bool best_polarity=false;
        bool best_text=false;
        bool incomparable=false;
        bool value_difference=false;
        size_t value_difference_peer=selected->count;
        for (size_t k=0; k<i; ++k) {
            if (exact_text && equal_chat_span(source,span,source,selected->spans[k])) {
                best=k;
                best_match=CHAT_MEANING_EQUAL;
                best_polarity=true;
                best_text=true;
                break;
            }
            if (!item->known || !items[k].known) continue;
            ChatMeaningMatch match=chat_meaning_match(knowledge,&item->meaning,&items[k].meaning,
                                                       compare_quantities);
            if (match==CHAT_MEANING_INCOMPARABLE) { incomparable=true; continue; }
            if (match==CHAT_MEANING_VALUE_DIFFERENT) {
                value_difference=true;
                if (value_difference_peer==selected->count) value_difference_peer=k;
                continue;
            }
            bool same_polarity=item->meaning.negative==items[k].meaning.negative;
            if (match!=CHAT_MEANING_DIFFERENT &&
                (match>best_match || (match==best_match && same_polarity && !best_polarity))) {
                best=k;
                best_match=match;
                best_polarity=same_polarity;
                best_text=false;
            }
        }
        if (best<selected->count) {
            item->group=items[best].group;
            if (best_text) item->category=item->known ? "内容一致" : "表記一致";
            else if (best_match==CHAT_MEANING_QUALIFIED) {
                item->category=best_polarity ?
                    "述語と役割は一致・一部条件は未確定" :
                    "肯否の違い・一部条件は未確定";
                *partial=true;
            } else item->category=best_polarity ? "内容一致" : "肯否の違い";
        } else {
            if (incomparable) {
                item->group=++groups;
                item->category="比較不能";
                *partial=true;
            } else if (value_difference) {
                item->group=items[value_difference_peer].group;
                items[value_difference_peer].category="値の違い";
                item->category="値の違い";
            } else item->group=++groups;
        }
        if (!item->known) *partial=true;
    }

    md_write(w,json ? "{\"種別\":\"JSON\",\"値\":{\"項目\":[" :
                "{\"種別\":\"表\",\"見出し\":[\"整理区分\",\"群\",\"内容\"],\"行\":[");
    for (size_t i=0; i<selected->count; ++i) {
        if (i) md_write(w,",");
        size_t group=items[i].group;
        char number[24];
        int n=snprintf(number,sizeof number,"%zu",group);
        if (n<1 || (size_t)n>=sizeof number) { w->ok=false; return false; }
        if (json) {
            md_write(w,"{\"整理区分\":");
            md_quote_n(w,items[i].category,strlen(items[i].category));
            md_write(w,",\"群\":");
            md_write(w,number);
            md_write(w,",\"内容\":");
        } else {
            md_write(w,"[{\"種別\":\"ラベル\",\"値\":");
            md_quote_n(w,items[i].category,strlen(items[i].category));
            md_write(w,"},{\"種別\":\"ラベル\",\"値\":");
            md_quote_n(w,number,strlen(number));
            md_write(w,"},");
        }
        MdChatSpan span=selected->spans[i];
        quote_block(w,source->text,span.begin,span.end,source->id,source->citation,
                    source->literal,source->literal ? NULL : &source->saved);
        md_write(w,json ? "}" : "]");
    }
    md_write(w,json ? "],\"未表示あり\":" : "]}");
    if (json) md_write(w,selected->more ? "true}}" : "false}}");
    return w->ok;
}

static MdStatus chat_extract(const RequestContext *ctx, const MdJson *j, int target,
                              MdChatOperation operation, size_t limit, bool table, bool json,
                              const char *topic, size_t topic_length, DecisionDetails *d, const char **reason) {
    char result_text[MD_TEXT_LIMIT+1u];
    ChatSource source = {.result_buffer=result_text,.result_buffer_capacity=sizeof result_text};
    int expected_node=field(j,target,"成果操作"), id_node=field(j,target,"識別");
    bool local_part=id_node>=0 && nonempty_string(j,id_node) &&
                    local_chat_result(ctx,j->nodes[id_node].text)!=NULL;
    if ((operation==MD_CHAT_SUMMARY || operation==MD_CHAT_ORGANIZE) &&
        expected_node<0 && !local_part) source.prefer_source=true;
    else {
        source.prefer_result=true;
        source.allow_partial_result=true;
    }
    MdStatus resolved = chat_source(ctx,j,target,&source,d,reason);
    if (resolved != MD_OK || !source.text) return resolved;
    if (source.partial_result) {
        d->partial_selection=true;
        d->source_incomplete=true;
    }

    bool extractive_summary=false;
    if (operation == MD_CHAT_SUMMARY && !table && !json && ctx->input_profile->core_c50_revision >= 23) {
        const char *locale = ctx->bound_locale;
        if (!locale && ctx->source && ctx->end > ctx->begin) {
            int hint = md_language_locale_hint(ctx->source+ctx->begin,ctx->end-ctx->begin);
            if (hint >= 0) locale = hint ? "en" : "ja";
        }
        MdLanguageOptions options = chat_language_options(ctx,locale,false,true,NULL,NULL,NULL,NULL);
        MdLanguageResult composed = {0};
        d->language_data = ctx->input_profile->language_data_version;
        MdLanguageStatus status = source.accepted_source_count
            ? md_language_summarize_ranges(source.text,source.length,source.accepted_source_spans,
                                           source.accepted_source_count,topic,topic_length,&options,&composed)
            : md_language_summarize(source.text,source.length,source.begin,source.end,
                                    topic,topic_length,&options,&composed);
        if (status == MD_LANGUAGE_LIMIT || status == MD_LANGUAGE_INVALID) {
            *reason = status == MD_LANGUAGE_LIMIT ? "CHAT_RESOURCE_LIMIT" : "CHAT_LANGUAGE_INPUT_INVALID";
            return MD_OK;
        }
        if (status != MD_LANGUAGE_COMPLETE || composed.count != 1u) extractive_summary=true;
        if (!extractive_summary) {
            const MdLanguagePiece *piece = &composed.pieces[0];
            if (!source.id || !*source.id || !composed.grounding_count ||
                composed.grounding_count>MD_LANGUAGE_GROUNDING_LIMIT) {
                *reason = "CHAT_TARGET_UNSUPPORTED";
                return MD_OK;
            }
            for (size_t i=0;i<composed.grounding_count;++i) {
                MdChatSpan span=composed.grounding[i];
                if (span.begin>=span.end || span.end>source.length ||
                    ((unsigned char)source.text[span.begin]&0xc0u)==0x80u ||
                    (span.end<source.length && ((unsigned char)source.text[span.end]&0xc0u)==0x80u) ||
                    (i && composed.grounding[i-1u].end>=span.begin)) {
                    *reason = "CHAT_TARGET_UNSUPPORTED";
                    return MD_OK;
                }
            }
            MdWriter generated = {d->quote,0,sizeof d->quote,true};
            md_write(&generated,"{\"種別\":\"文\",\"本文\":");
            md_quote_n(&generated,piece->text,strlen(piece->text));
            md_write(&generated,",\"資料ID\":");
            md_quote_n(&generated,source.id,strlen(source.id));
            if (composed.grounding_count==1u) {
                write_language_span(&generated,"原文位置",composed.grounding[0]);
            } else {
                md_write(&generated,",\"原文位置列\":[");
                for (size_t i=0;i<composed.grounding_count;++i) {
                    if (i) md_write(&generated,",");
                    char pair[48];
                    int bytes=snprintf(pair,sizeof pair,"%zu,%zu",
                                       composed.grounding[i].begin,composed.grounding[i].end);
                    if (bytes<0 || (size_t)bytes>=sizeof pair) generated.ok=false;
                    else md_write(&generated,pair);
                }
                md_write(&generated,"]");
            }
            md_write(&generated,"}");
            if (!generated.ok || generated.len > MD_WIRE_CAP-1200) {
                d->quote[0] = '\0';
                *reason = "CHAT_RESOURCE_LIMIT";
                return MD_OK;
            }
            d->content_id = source.id;
            d->locale = locale;
            *reason = "CHAT_EXTRACTED";
            return MD_OK;
        }
    }

    MdChatSummary summary = {0};
    MdChatResult *selected = &summary.selected;
    MdChatStatus found;
    if ((ctx->input_profile->core_c50_revision >= 23) && operation == MD_CHAT_SUMMARY && !extractive_summary)
        found=md_chat_summarize_semantic(source.text,source.length,source.begin,source.end,
                                         topic,topic_length,limit,&summary);
    else if (source.accepted_source_count)
        found=md_chat_select_ranges(operation,source.text,source.length,source.accepted_source_spans,
                                    source.accepted_source_count,topic,topic_length,limit,selected);
    else found=md_chat_select(operation,source.text,source.length,source.begin,source.end,
                              topic,topic_length,limit,selected);
    if (found != MD_CHAT_FOUND) {
        *reason = found == MD_CHAT_LIMIT ? "CHAT_RESOURCE_LIMIT" : "CHAT_NO_EXTRACT";
        return MD_OK;
    }
    if (operation == MD_CHAT_ORGANIZE) {
        MdWriter organized={d->quote,0,sizeof d->quote,true};
        bool semantic_partial=false;
        if (!write_chat_organization(&organized,&source,selected,json,
                                     ctx->input_profile->exact_text_organization,
                                     ctx->knowledge,ctx->input_profile->typed_quantities,
                                     ctx->grammar,
                                     &semantic_partial) ||
            organized.len > MD_WIRE_CAP-1200) {
            d->quote[0]='\0';
            *reason="CHAT_RESOURCE_LIMIT";
            return MD_OK;
        }
        d->content_id=source.id;
        d->partial_selection=selected->more;
        d->language_partial=semantic_partial || selected->more || source.partial_result;
        *reason="CHAT_EXTRACTED";
        return MD_OK;
    }
    MdWriter w = {d->quote,0,sizeof(d->quote),true};
    md_write(&w,json ? "{\"種別\":\"JSON\",\"値\":{\"項目\":[" :
                table ? "{\"種別\":\"表\",\"見出し\":[\"抜粋\"],\"行\":[" :
                        "{\"種別\":\"一覧\",\"項目\":[");
    size_t equivalent_offset = 0;
    for (size_t i = 0; i < selected->count; ++i) {
        if (i) md_write(&w,",");
        if (table) md_write(&w,"[");
        quote_summary(&w,&source,selected->spans[i],summary.equivalents + equivalent_offset,
                      summary.equivalent_count[i],(ctx->input_profile->core_c50_revision >= 24));
        equivalent_offset += summary.equivalent_count[i];
        if (table) md_write(&w,"]");
    }
    if (json) {
        md_write(&w,selected->more ? "],\"未表示あり\":true}}" : "],\"未表示あり\":false}}");
    } else md_write(&w,"]}");
    if (!w.ok || w.len > MD_WIRE_CAP-1200) {
        d->quote[0] = '\0';
        *reason = "CHAT_RESOURCE_LIMIT";
    } else {
        d->content_id = source.id;
        d->partial_selection = selected->more;
        *reason = "CHAT_EXTRACTED";
    }
    return MD_OK;
}

typedef struct {
    char origin[MD_ID_LIMIT+1];
    size_t begin, end;
} QuantityMark;

typedef struct {
    int64_t value;
    char group_text[257];
    QuantityMark group, evidence;
} QuantityPremise;

typedef enum { QUANTITY_MISSING, QUANTITY_FOUND, QUANTITY_AMBIGUOUS, QUANTITY_INVALID } QuantityLookup;

static bool corrected_quantity(const MdJson *j, int root) {
    int reason = field(j,field(j,root,"本体"),"理由");
    return adopted_quantity(j,root) &&
           (str_is(j,reason,"EXACT_QUANTITY_RESULT") || str_is(j,reason,"EXACT_QUANTITY_CORRECTED"));
}

typedef enum { QUANTITY_ACTIVE, QUANTITY_CONTEXT, QUANTITY_TOTAL } QuantitySelection;

static bool pending_quantity_goal(const MdJson *j, int leaf) {
    return kind(j,field(j,field(j,leaf,"本体"),"数量目標"),MD_JSON_OBJECT);
}

static bool known_counted_topic(const MdJson *j, int leaf) {
    int body = field(j,leaf,"本体");
    return str_is(j,field(j,body,"状態"),"回答確定") &&
           str_is(j,field(j,body,"採否"),"採用") &&
           str_is(j,field(j,body,"理由"),"KNOWLEDGE_SELECTED") &&
           str_is(j,field(j,field(j,body,"数量目標"),"種別"),"合計") &&
           kind(j,field(j,body,"知識照会"),MD_JSON_OBJECT);
}

static unsigned quantity_match(const MdJson *j, int leaf, const char *wanted, QuantitySelection selection,
                               bool counted_topics) {
    if (wanted && !str_is(j,field(j,leaf,"識別"),wanted)) return 0;
    if (selection == QUANTITY_ACTIVE) return corrected_quantity(j,leaf);
    if (counted_topics && selection == QUANTITY_TOTAL && known_counted_topic(j,leaf)) return 2u;
    int operation = field(j,field(j,leaf,"本体"),"数量演算");
    bool difference = str_is(j,operation,"減算");
    if (corrected_quantity(j,leaf))
        return selection == QUANTITY_TOTAL && !difference ? 2u : 1u;
    return difference || str_is(j,operation,"全体量") || pending_quantity_goal(j,leaf);
}

/* A missing implicit result cannot cross a topic boundary. A caller with an
   explicit judgment ID still needs a scoped, active result in this topic. */
static QuantityLookup lookup_quantity(const RequestContext *ctx, const char *wanted,
                                      bool include_parts, QuantitySelection selection, MdJson *result,
                                      const MdRecorded **owner, int *selected) {
    bool typed = selection != QUANTITY_ACTIVE;
    size_t visible = ctx->count < ctx->turn ? ctx->count : ctx->turn-1;
    for (size_t i = include_parts ? ctx->part_count : 0; ctx->parts && i != 0; --i) {
        const MdRecorded *part = &ctx->parts[i-1];
        const char *wire = md_record_wire(part);
        if ((!part->active && !typed) || part->cancelled || !wire || !strcmp(part->id,ctx->jid)) continue;
        if (!md_json_parse(result,wire,strlen(wire)) || !header(result,"判断",part->id,ctx->scope))
            return QUANTITY_INVALID;
        if (quantity_match(result,0,wanted,selection,(ctx->input_profile->core_c50_revision >= 34))) {
            *owner = part;
            *selected = 0;
            return QUANTITY_FOUND;
        }
    }
    for (size_t i = visible; i; --i) {
        const MdRecorded *record = &ctx->records[i-1];
        if (record->topic_break) break;
        const char *wire = md_record_wire(record);
        if ((!record->active && !typed) || record->cancelled || record->kind != MD_SAVE_JUDGMENT || !wire) continue;
        if (!md_json_parse(result,wire,strlen(wire)) || !header(result,"判断",record->id,ctx->scope))
            return QUANTITY_INVALID;
        unsigned best = quantity_match(result,0,wanted,selection,(ctx->input_profile->core_c50_revision >= 34));
        int leaf = best ? 0 : -1;
        bool ambiguous = false;
        int parts = md_judgment_parts(result,0);
        if (parts >= 0)
            for (int i_part = result->nodes[parts].child; i_part >= 0; i_part = result->nodes[i_part].next) {
                int part = field(result,i_part,"判断");
                unsigned match = quantity_match(result,part,wanted,selection,(ctx->input_profile->core_c50_revision >= 34));
                if (match && typed && !wanted && pending_quantity_goal(result,part) &&
                    (!(ctx->input_profile->core_c50_revision >= 34) || !known_counted_topic(result,part))) {
                    best = match;
                    leaf = part;
                    ambiguous = false;
                    continue;
                }
                if (match == 0 || match < best) continue;
                if (match == best) ambiguous = true;
                else {
                    best = match;
                    leaf = part;
                    ambiguous = false;
                }
            }
        if (leaf >= 0) {
            if (ambiguous) return QUANTITY_AMBIGUOUS;
            *owner = record;
            *selected = leaf;
            return QUANTITY_FOUND;
        }
    }
    return QUANTITY_MISSING;
}

static bool read_revised_mark(const MdJson *j, int node, QuantityMark *mark) {
    const char *origin = identifier_node(j,field(j,node,"原文参照"));
    int pos = field(j,node,"原文位置");
    if (!origin || !object_size(j,pos,2) ||
        !nonnegative_index(j,field(j,pos,"開始"),MD_TEXT_LIMIT,&mark->begin) ||
        !nonnegative_index(j,field(j,pos,"終了"),MD_TEXT_LIMIT,&mark->end) ||
        mark->begin >= mark->end) return false;
    memcpy(mark->origin,origin,strlen(origin)+1);
    return true;
}

static size_t read_quantity_revision(const RequestContext *ctx, const MdJson *decision,
                                     int premises, QuantityPremise *values) {
    if (!kind(decision,premises,MD_JSON_ARRAY)) return 0;
    size_t arity = children(decision,premises);
    if (!valid_quantity_arity(ctx,arity)) return 0;
    int term = decision->nodes[premises].child;
    for (size_t i = 0; i < arity; ++i) {
        QuantityPremise *p = &values[i];
        int group = field(decision,term,"群"), label = field(decision,group,"表記");
        if (!object_size(decision,term,3) || !object_size(decision,group,3) ||
            !md_integer_term(decision,field(decision,term,"値"),&p->value) || p->value < 0 ||
            !nonempty_string(decision,label) || decision->nodes[label].text_len >= sizeof(p->group_text) ||
            !read_revised_mark(decision,group,&p->group) ||
            !read_revised_mark(decision,field(decision,term,"根拠"),&p->evidence)) return 0;
        memcpy(p->group_text,decision->nodes[label].text,decision->nodes[label].text_len+1);
        term = decision->nodes[term].next;
    }
    return arity;
}

/* Older quantity requests carry the two operand ranges but not their group
   descriptors. Recover only the input layer's verified parse of those ranges. */
static bool recover_r15_groups(const char *text, size_t length, const char *unit,
                               QuantityPremise values[2]) {
    MdSurfaceDocument input;
    MdSurfaceProfile profile={.dialogue_revision=15u,.chat=true,.dialogue=true};
    if (!md_surface_parse_profile(text,length,profile,&input) || input.ambiguous) return false;
    const MdSurface *selected = NULL;
    for (size_t i = 0; i < input.count; ++i) {
        const MdSurface *clause = &input.clauses[i];
        if (clause->kind != MD_SURFACE_ARITHMETIC || strcmp(clause->operation,"加算")) continue;
        const MdSurfaceOperand *terms[] = {&clause->left,&clause->right};
        bool same = true;
        for (size_t k = 0; k < 2; ++k) {
            char decimal[32];
            int n = snprintf(decimal,sizeof(decimal),"%" PRId64,values[k].value);
            if (n <= 0 || (size_t)n >= sizeof(decimal) ||
                strcmp(terms[k]->integer,decimal) || !terms[k]->unit_id ||
                strcmp(terms[k]->unit_id,unit) ||
                terms[k]->quantity_span.begin != values[k].evidence.begin ||
                terms[k]->quantity_span.end != values[k].evidence.end ||
                !terms[k]->quantity_group.end) same = false;
        }
        if (!same) continue;
        if (selected) return false;
        selected = clause;
    }
    if (!selected) return false;
    values[0].group.begin = selected->left.quantity_group.begin;
    values[0].group.end = selected->left.quantity_group.end;
    values[1].group.begin = selected->right.quantity_group.begin;
    values[1].group.end = selected->right.quantity_group.end;
    return true;
}

static size_t read_quantity_inputs(const RequestContext *ctx, const MdRecorded *owner,
                                 const char *unit,
                                 const char *leaf, QuantityPremise *values) {
    if (!owner->request_wire || !owner->origin_wire) return 0;
    MdJson request, origin;
    if (!md_json_parse(&request,owner->request_wire,strlen(owner->request_wire)) ||
        !md_json_parse(&origin,owner->origin_wire,strlen(owner->origin_wire))) return 0;
    const char *origin_id = identifier_node(&origin,field(&origin,0,"識別"));
    int raw = field(&origin,field(&origin,0,"本体"),"原文");
    if (!origin_id || !header(&origin,"原文",origin_id,ctx->scope) ||
        !kind(&origin,raw,MD_JSON_STRING)) return 0;
    int current = field(&request,0,"本体");
    const char *part = strchr(leaf,'.');
    if (part) {
        int group = field(&request,field(&request,current,"操作"),"部分");
        if (!kind(&request,group,MD_JSON_ARRAY)) return 0;
        int matched = -1;
        for (int q = request.nodes[group].child; q >= 0; q = request.nodes[q].next)
            if (str_is(&request,field(&request,q,"部分ID"),part+1)) matched = q;
        if (matched < 0) return 0;
        current = matched;
    }
    int op = field(&request,current,"操作"), args = field(&request,op,"被演算子");
    int constraint = field(&request,current,"制約");
    int ranges = field(&request,constraint,"数量根拠"), groups = field(&request,constraint,"数量群");
    if (!str_is(&request,field(&request,op,"演算"),"加算") ||
        !kind(&request,args,MD_JSON_ARRAY) || !kind(&request,ranges,MD_JSON_ARRAY)) return 0;
    size_t arity = children(&request,args);
    if (!valid_quantity_arity(ctx,arity) || children(&request,ranges) != arity ||
        (groups < 0 && arity != 2u) ||
        (groups >= 0 && (!kind(&request,groups,MD_JSON_ARRAY) || children(&request,groups) != arity))) return 0;
    int a = request.nodes[args].child, r = request.nodes[ranges].child;
    int g = groups >= 0 ? request.nodes[groups].child : -1;
    const char *text = origin.nodes[raw].text;
    size_t length = origin.nodes[raw].text_len;
    for (size_t i = 0; i < arity; ++i) {
        QuantityPremise *p = &values[i];
        if (!md_integer_term(&request,a,&p->value) || p->value < 0 ||
            !span_value(&request,r,text,length,&p->group.begin,&p->group.end)) return 0;
        memcpy(p->group.origin,origin_id,strlen(origin_id)+1);
        p->evidence = p->group;
        if (g >= 0) {
            if (!span_value(&request,g,text,length,&p->group.begin,&p->group.end)) return 0;
            g = request.nodes[g].next;
        }
        a = request.nodes[a].next;
        r = request.nodes[r].next;
    }
    if (groups < 0) {
        int source = field(&origin,0,"本体");
        if (!str_is(&origin,field(&origin,source,"入力版"),MD_INPUT_VERSION_C50_R15) ||
            !str_is(&origin,field(&origin,source,"入力種別"),"自然文") ||
            !recover_r15_groups(text,length,unit,values)) return 0;
    }
    for (size_t i = 0; i < arity; ++i) {
        QuantityPremise *p = &values[i];
        if (p->group.begin < p->evidence.begin || p->group.end > p->evidence.end ||
            p->group.begin >= p->group.end) return 0;
        size_t n = p->group.end-p->group.begin;
        if (n >= sizeof(p->group_text)) return 0;
        memcpy(p->group_text,text+p->group.begin,n);
        p->group_text[n] = '\0';
    }
    return arity;
}

static unsigned char quantity_fold(unsigned char ch) {
    return ch >= 'A' && ch <= 'Z' ? (unsigned char)(ch + ('a'-'A')) : ch;
}

static bool same_quantity_group(const char *group, const char *selector, size_t length) {
    if (strlen(group) != length) return false;
    for (size_t i = 0; i < length; ++i)
        if (quantity_fold((unsigned char)selector[i]) != quantity_fold((unsigned char)group[i])) return false;
    return true;
}

static bool write_quantity_mark(MdWriter *w, const QuantityMark *mark) {
    char position[96];
    int n = snprintf(position,sizeof(position),",\"原文位置\":{\"開始\":%zu,\"終了\":%zu}",
                     mark->begin,mark->end);
    if (n <= 0 || (size_t)n >= sizeof(position)) return false;
    md_write(w,"\"原文参照\":");
    md_quote_n(w,mark->origin,strlen(mark->origin));
    md_write(w,position);
    return w->ok;
}

static bool write_quantity_revision(DecisionDetails *d, const QuantityPremise *values, size_t arity) {
    MdWriter w = {d->quantity_premises,0,sizeof(d->quantity_premises),true};
    md_write(&w,"[");
    for (size_t i = 0; i < arity; ++i) {
        const QuantityPremise *p = &values[i];
        char value[32];
        int n = snprintf(value,sizeof(value),"%" PRId64,p->value);
        if (n <= 0 || (size_t)n >= sizeof(value)) return false;
        if (i) md_write(&w,",");
        md_write(&w,"{\"値\":");
        write_exact_value(&w,NULL,value,(size_t)n);
        md_write(&w,",\"群\":{\"表記\":");
        md_quote_n(&w,p->group_text,strlen(p->group_text));
        md_write(&w,",");
        if (!write_quantity_mark(&w,&p->group)) return false;
        md_write(&w,"},\"根拠\":{");
        if (!write_quantity_mark(&w,&p->evidence)) return false;
        md_write(&w,"}}");
    }
    md_write(&w,"]");
    return w.ok;
}

static MdStatus correct_quantity(const RequestContext *ctx, const MdJson *j, int op, int selection,
                                 DecisionDetails *d, int64_t *value, const char **reason) {
    int target = field(j,op,"判断ID"), unit = field(j,selection,"単位ID");
    int old = field(j,selection,"元値"), old_unit = field(j,old,"単位ID");
    const char *wanted = identifier_node(j,target);
    size_t start, finish, begin, end;
    int64_t amount, expected = 0;
    if (!object_size(j,op,target >= 0 ? 3u : 2u) || (target >= 0 && !wanted) ||
        !object_size(j,selection,5u+(old >= 0 ? 1u : 0u)) || !nonempty_string(j,unit) ||
        !md_integer_term(j,field(j,selection,"値"),&amount) || amount < 0 ||
        !span_value(j,field(j,selection,"群位置"),ctx->source,ctx->source_len,&start,&finish) ||
        !span_value(j,field(j,selection,"原文位置"),ctx->source,ctx->source_len,&begin,&end) ||
        start < ctx->begin || finish > ctx->end || begin < ctx->begin || end > ctx->end) return MD_REJECTED;
    if (old >= 0) {
        size_t old_begin, old_end;
        if (!object_size(j,old,3) || !nonempty_string(j,old_unit) ||
            !md_integer_term(j,field(j,old,"値"),&expected) || expected < 0 ||
            !span_value(j,field(j,old,"原文位置"),ctx->source,ctx->source_len,&old_begin,&old_end) ||
            old_begin < ctx->begin || old_end > ctx->end || (old_begin < end && begin < old_end))
            return MD_REJECTED;
    }

    const MdRecorded *owner = NULL;
    MdJson prior;
    int leaf;
    QuantitySelection search = (ctx->input_profile->core_c50_revision >= 30) && !wanted ? QUANTITY_CONTEXT : QUANTITY_ACTIVE;
    QuantityLookup lookup = lookup_quantity(ctx,wanted,false,search,&prior,&owner,&leaf);
    if (lookup == QUANTITY_INVALID) return MD_ERROR;
    if (lookup != QUANTITY_FOUND || !owner->active) {
        *reason = lookup == QUANTITY_AMBIGUOUS ? "DIALOGUE_CORRECTION_AMBIGUOUS" :
                                               "DIALOGUE_CORRECTION_TARGET_MISSING";
        return MD_OK;
    }
    const char *id = identifier_node(&prior,field(&prior,leaf,"識別"));
    int body = field(&prior,leaf,"本体"), result = field(&prior,body,"成果");
    if (!id || !str_is(&prior,field(&prior,result,"単位ID"),j->nodes[unit].text)) {
        *reason = "DIALOGUE_CORRECTION_TARGET_MISSING";
        return MD_OK;
    }
    QuantityPremise terms[MD_SURFACE_QUANTITY_LIMIT] = {0};
    int premises = field(&prior,body,"数量前提");
    size_t arity = premises >= 0 ? read_quantity_revision(ctx,&prior,premises,terms) :
                                   read_quantity_inputs(ctx,owner,j->nodes[unit].text,id,terms);
    if (!arity) { *reason = "DIALOGUE_CORRECTION_UNAVAILABLE"; return MD_OK; }
    int chosen = -1;
    for (size_t i = 0; i < arity; ++i) {
        if (!same_quantity_group(terms[i].group_text,ctx->source+start,finish-start)) continue;
        if (chosen >= 0) { *reason = "DIALOGUE_CORRECTION_AMBIGUOUS"; return MD_OK; }
        chosen = (int)i;
    }
    int label = field(&prior,field(&prior,body,"計数対象"),"表記");
    if (chosen < 0) {
        *reason = nonempty_string(&prior,label) &&
            same_quantity_group(prior.nodes[label].text,ctx->source+start,finish-start) ?
            "DIALOGUE_CORRECTION_AMBIGUOUS" : "DIALOGUE_CORRECTION_TARGET_MISSING";
        return MD_OK;
    }
    if (old >= 0 && (terms[chosen].value != expected || !str_is(j,old_unit,j->nodes[unit].text))) {
        *reason = "DIALOGUE_CORRECTION_PREMISE_CONFLICT";
        return MD_OK;
    }
    if (terms[chosen].value == amount) { *reason = "DIALOGUE_CORRECTION_UNCHANGED"; return MD_OK; }
    terms[chosen].value = amount;
    QuantityMark *marker = &terms[chosen].evidence;
    memcpy(marker->origin,ctx->oid,strlen(ctx->oid)+1);
    marker->begin = begin;
    marker->end = end;
    int64_t operands[MD_SURFACE_QUANTITY_LIMIT];
    for (size_t i = 0; i < arity; ++i) operands[i] = terms[i].value;
    if (!fold_calculation(OP_ADD,operands,arity,value)) {
        *reason = "EXACT_INTEGER_RANGE_EXCEEDED";
        return MD_OK;
    }
    if (nonempty_string(&prior,label)) {
        size_t n = prior.nodes[label].text_len;
        if (n >= sizeof(d->quantity_label)) { *reason = "DIALOGUE_CORRECTION_UNAVAILABLE"; return MD_OK; }
        memcpy(d->quantity_label,prior.nodes[label].text,n+1);
        d->counted_subject = d->quantity_label;
        d->counted_subject_length = n;
    }
    if (!write_quantity_revision(d,terms,arity)) {
        d->quantity_premises[0] = '\0';
        *reason = "DIALOGUE_CORRECTION_UNAVAILABLE";
        return MD_OK;
    }
    memcpy(d->quantity_owner,id,strlen(id)+1);
    d->corrected_id = d->quantity_owner;
    d->quantity_unit = j->nodes[unit].text;
    d->quantity_ranges = -1;
    d->counted_range = -1;
    *reason = "EXACT_QUANTITY_CORRECTED";
    return MD_OK;
}

static MdStatus redisplay_quantity(const RequestContext *ctx, const char *wanted,
                                    DecisionDetails *d, const char **reason) {
    const MdRecorded *owner = NULL;
    MdJson saved;
    int leaf;
    QuantitySelection selection = (ctx->input_profile->core_c50_revision >= 30) ? QUANTITY_TOTAL : QUANTITY_ACTIVE;
    QuantityLookup outcome = lookup_quantity(ctx,wanted,true,selection,&saved,&owner,&leaf);
    if (outcome == QUANTITY_INVALID) return MD_ERROR;
    if (outcome != QUANTITY_FOUND) {
        if (outcome == QUANTITY_AMBIGUOUS) *reason = "DIALOGUE_CORRECTION_AMBIGUOUS";
        else *reason = preserve_chat_dependency(ctx,wanted,d) ? "CHAT_TARGET_PARTIAL" : "CHAT_TARGET_MISSING";
        return MD_OK;
    }
    const char *id = identifier_node(&saved,field(&saved,leaf,"識別"));
    if (!id) return MD_ERROR;
    int body = field(&saved,leaf,"本体"), result = field(&saved,body,"成果");
    memcpy(d->quantity_owner,id,strlen(id)+1);
    bool counted_topic = (ctx->input_profile->core_c50_revision >= 34) && known_counted_topic(&saved,leaf);
    if ((ctx->input_profile->core_c50_revision >= 30)) {
        bool available = owner->active && (counted_topic || corrected_quantity(&saved,leaf));
        if (!available || str_is(&saved,field(&saved,body,"数量演算"),"減算")) {
            use_judgment(d,d->quantity_owner);
            *reason = wanted && !available ? "CHAT_TARGET_PARTIAL" : "CHAT_TARGET_MISSING";
            return MD_OK;
        }
    }
    int title = field(&saved,field(&saved,body,"計数対象"),"表記");
    int grounding = field(&saved,body,"知識照会");
    MdWriter w = {d->quote,0,sizeof(d->quote),true};
    if (counted_topic) md_write(&w,"{\"種別\":\"一覧\",\"項目\":[");
    md_write(&w,"{\"種別\":\"値\",\"値\":");
    md_write_json(&w,&saved,result);
    if (nonempty_string(&saved,title)) {
        md_write(&w,",\"計数対象\":");
        md_write_json(&w,&saved,title);
    }
    if (counted_topic) write_history_knowledge(&w,&saved,grounding,false);
    md_write(&w,"}");
    if (counted_topic) {
        write_history_sources(&w,&saved,grounding);
        md_write(&w,"]}");
    }
    if (!w.ok) return MD_ERROR;
    use_judgment(d,d->quantity_owner);
    d->content_id = d->quantity_owner;
    *reason = "CHAT_REDISPLAYED";
    return MD_OK;
}

static MdStatus cite_prior_answer(const RequestContext *ctx, DecisionDetails *details,const char **reason)
{
    const MdRecorded *prior=latest_judgment(ctx,ctx->bound_id);
    *reason="CHAT_TARGET_MISSING";
    if (!prior || !md_record_wire(prior) || (!ctx->bound_id &&
        (ctx->turn<2 || ctx->turn-1u>ctx->count || prior!=&ctx->records[ctx->turn-2u]))) return MD_OK;
    MdJson saved;
    if (!md_json_parse(&saved,md_record_wire(prior),strlen(md_record_wire(prior)))) return MD_ERROR;
    int body=field(&saved,0,"本体"), blocks=field(&saved,body,"成果ブロック");
    int block=kind(&saved,blocks,MD_JSON_ARRAY) ? saved.nodes[blocks].child : -1;
    if (block<0 || saved.nodes[block].next>=0) return MD_OK;
    if (str_is(&saved,field(&saved,block,"種別"),"出典引用")) block=field(&saved,block,"採用箇所");
    int type=field(&saved,block,"種別");
    if (!str_is(&saved,type,"出典定義") && !(str_is(&saved,type,"引用") &&
        nonempty_string(&saved,field(&saved,block,"出所")))) return MD_OK;
    int id=field(&saved,block,"資料ID");
    if (!nonempty_string(&saved,id)) return MD_ERROR;
    const MdRecorded *document=record_by_id(ctx->records,ctx->count,saved.nodes[id].text);
    if (!document || document->kind!=MD_SAVE_EVIDENCE || !document->active) return MD_OK;
    MdWriter w={details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"出典引用\",\"採用箇所\":");md_write_json(&w,&saved,block);md_write(&w,"}");
    if (!w.ok) return MD_ERROR;
    details->document_id=document->id;use_judgment(details,prior->id);
    *reason="DEFINITION_CITATION_READY";
    return MD_OK;
}

static MdStatus project_document_judgment(const RequestContext *ctx,const char *format,bool detail,
                                           DecisionDetails *details,MdMathResult *scratch,const char **reason)
{
    size_t visible=chat_judgment_horizon(ctx,NULL);
    if (!visible) return MD_OK;
    const MdRecorded *prior=&ctx->records[visible-1u];
    if (prior->topic_break || prior->cancelled || prior->kind!=MD_SAVE_JUDGMENT) return MD_OK;
    const char *wire=md_record_wire(prior);
    MdJson saved;
    if (!wire || !md_json_parse(&saved,wire,strlen(wire)) ||
        !header(&saved,"判断",prior->id,ctx->scope)) return MD_ERROR;
    int body=field(&saved,0,"本体"), relation=field(&saved,body,"資料横断"), label=field(&saved,relation,"判定");
    if (!kind(&saved,relation,MD_JSON_OBJECT) || !nonempty_string(&saved,label) ||
        (!prior->active && !str_is(&saved,label,"未確定") && !str_is(&saved,label,"矛盾")) ||
        (detail && str_is(&saved,field(&saved,body,"理由"),"CHAT_EXPLANATION_READY"))) return MD_OK;
    int descriptor=(ctx->input_profile->surface.c70_revision >= 37) ? field(&saved,relation,"記録出力") : -1;
    const MdRecorded *owner=NULL;
    if (descriptor>=0) {
        MdDocumentReport report;
        if (!md_document_report_resolve(ctx->scope,ctx->records,ctx->count,visible,&saved,NULL,false,&report) ||
            !report.owner) {
            use_judgment(details,prior->id);
            *reason="RELATION_DOCUMENT_REPORT_UNAVAILABLE";
            return MD_OK;
        }
        owner=report.owner;
    }
    if ((ctx->input_profile->surface.c70_revision >= 29)) {
        bool traced=field(&saved,relation,"導出")>=0 || field(&saved,relation,"工程制限")>=0 ||
                    (owner && str_is(&saved,field(&saved,relation,"資料範囲"),"前提集合"));
        if (detail && traced) format="手順";
        if ((!strcmp(format,"表") || !strcmp(format,"手順")) && !traced) {
            use_judgment(details,prior->id);
            *reason="RELATION_DOCUMENT_TRACE_UNAVAILABLE";
            return MD_OK;
        }
    }

    MdWriter proof={scratch->evidence,0,sizeof scratch->evidence,true};
    md_write_json(&proof,&saved,relation);
    if (proof.ok && owner && field(&saved,relation,"資料説明元")<0) {
        --proof.len;
        md_write(&proof,",\"資料説明元\":"); md_quote_n(&proof,owner->id,strlen(owner->id));
        md_write(&proof,"}");
    }
    if (!proof.ok) return MD_ERROR;
    MdWriter view={details->quote,0,sizeof details->quote,true};
    md_write(&view,"{\"種別\":\"JSON\",\"値\":{\"判定\":");
    md_write_json(&view,&saved,label);
    md_write(&view,"}}");
    finish_chat_history(prior->id,&view,false,details,reason);
    if (details->quote[0]) {
        if (owner) use_judgment(details,owner->id);
        details->document_relation=scratch->evidence;
        details->document_format=format;
        if (detail) *reason="CHAT_EXPLANATION_READY";
    }
    return MD_OK;
}

static MdStatus contextual_evidence_answer(const RequestContext *ctx,const MdJson *j,int target,
                                           DecisionDetails *details,const char **reason)
{
    ChatSource source={0};
    MdStatus selected=chat_source(ctx,j,target,&source,details,reason);
    if (selected!=MD_OK || !source.text) return selected;
    if (!reusable_evidence_fresh(ctx,&source.saved)) {
        *reason="WEB_EVIDENCE_EXPIRED";
        return MD_OK;
    }
    if (source.begin>=source.end || source.end>source.length) {
        *reason="CHAT_CONTEXT_UNAVAILABLE";
        return MD_OK;
    }
    const char *statement=source.text+source.begin;
    size_t statement_bytes=source.end-source.begin;
    char answer[MD_LANGUAGE_PIECE_CAP];
    MdLanguageContextualAnswer detail={0};
    if (!contextual_answer_text(ctx->knowledge,statement,statement_bytes,
                                ctx->source+ctx->begin,ctx->end-ctx->begin,
                                ctx->input_profile->surface.contextual_question_features,
                                NULL,NULL,
                                answer,sizeof answer,&detail) ||
        detail.source_begin>=detail.source_end || detail.source_end>statement_bytes) {
        *reason="CHAT_CONTEXT_UNAVAILABLE";
        return MD_OK;
    }
    MdWriter writer={details->quote,0,sizeof details->quote,true};
    md_write(&writer,"{\"種別\":\"一覧\",\"項目\":[{\"種別\":\"文\",\"本文\":");
    md_quote_n(&writer,answer,strlen(answer));
    md_write(&writer,"},");
    quote_block(&writer,statement,detail.source_begin,detail.source_end,
                source.id,source.citation,false,&source.saved);
    md_write(&writer,"]}");
    if (!writer.ok) return MD_ERROR;
    details->content_id=source.id;
    *reason="CHAT_CONTEXTUAL_ANSWER";
    return MD_OK;
}

static bool json_string_equal(const MdJson *left,int left_node,const MdJson *right,int right_node)
{
    return kind(left,left_node,MD_JSON_STRING) && kind(right,right_node,MD_JSON_STRING) &&
           left->nodes[left_node].text_len==right->nodes[right_node].text_len &&
           !memcmp(left->nodes[left_node].text,right->nodes[right_node].text,
                   left->nodes[left_node].text_len);
}

static MdStatus sourced_topic(const RequestContext *ctx,const char *words,size_t length,
                              const char *action,DecisionDetails *details,const char **reason);

static bool typed_question_source_anchor(const RequestContext *ctx,const MdJson *j,int meaning,
                                        const char **words,size_t *length)
{
    int asked=field(j,meaning,"質問役割"), constraints=field(j,meaning,"条件役割");
    if (!nonempty_string(j,asked) || !kind(j,constraints,MD_JSON_ARRAY)) return false;
    const char *preferred=str_is(j,asked,"主語") ? "対象" : "主語";
    int selected=-1, topical=-1;
    size_t matches=0, topical_matches=0;
    for (int item=j->nodes[constraints].child;item>=0;item=j->nodes[item].next) {
        int role=field(j,item,"役割"), value=field(j,item,"値");
        size_t begin=0,end=0;
        if (!object_size(j,item,3u) || !nonempty_string(j,role) || !nonempty_string(j,value) ||
            !span_value(j,field(j,item,"位置"),ctx->source,ctx->source_len,&begin,&end) ||
            begin<ctx->begin || begin>=end || end>ctx->end ||
            j->nodes[value].text_len!=end-begin ||
            memcmp(j->nodes[value].text,ctx->source+begin,end-begin)) return false;
        if (str_is(j,role,preferred)) { selected=item; ++matches; }
        else if (str_is(j,role,"話題")) { topical=item; ++topical_matches; }
    }
    if (matches>1u || (!matches && topical_matches!=1u)) return false;
    if (!matches) selected=topical;
    int span=field(j,selected,"位置");
    size_t begin=0,end=0;
    if (!span_value(j,span,ctx->source,ctx->source_len,&begin,&end)) return false;
    *words=ctx->source+begin;
    *length=end-begin;
    return true;
}

static bool typed_question_condition_roles(const RequestContext *ctx,const MdJson *j,int roles,
                                           size_t source_begin,size_t source_end,
                                           MdLanguageQuestionConditionNode *node)
{
    if (!kind(j,roles,MD_JSON_ARRAY) || children(j,roles)>MD_CHAT_SEMANTIC_ROLE_LIMIT)
        return false;
    for (int item=j->nodes[roles].child;item>=0;item=j->nodes[item].next) {
        int role=field(j,item,"役割"),value=field(j,item,"値");
        size_t begin=0,end=0;
        if (!object_size(j,item,3u) || !nonempty_string(j,role) || !nonempty_string(j,value) ||
            !md_language_semantic_role_valid(j->nodes[role].text,j->nodes[role].text_len) ||
            !span_value(j,field(j,item,"位置"),ctx->source,ctx->source_len,&begin,&end) ||
            begin<source_begin || begin>=end || end>source_end ||
            j->nodes[value].text_len!=end-begin ||
            memcmp(j->nodes[value].text,ctx->source+begin,end-begin)) return false;
        MdLanguageSemanticRole semantic_role=MD_LANGUAGE_ROLE_UNRESOLVED;
        for (MdLanguageSemanticRole candidate=MD_LANGUAGE_ROLE_SUBJECT;
             candidate<=MD_LANGUAGE_ROLE_TIME;candidate++) {
            const char *name=md_language_semantic_role_name(candidate);
            if (name && strlen(name)==j->nodes[role].text_len &&
                !memcmp(name,j->nodes[role].text,j->nodes[role].text_len)) {
                semantic_role=candidate;
                break;
            }
        }
        if (semantic_role==MD_LANGUAGE_ROLE_UNRESOLVED ||
            node->role_count==MD_CHAT_SEMANTIC_ROLE_LIMIT) return false;
        node->roles[node->role_count++]=(MdLanguageQuestionRole){
            .role=semantic_role,.source_begin=begin-ctx->begin,.source_end=end-ctx->begin
        };
        for (int earlier=j->nodes[roles].child;earlier!=item;earlier=j->nodes[earlier].next)
            if (json_string_equal(j,role,j,field(j,earlier,"役割"))) return false;
    }
    return true;
}

static bool typed_question_condition_atom(const RequestContext *ctx,const MdJson *j,int atom,
                                          size_t condition_begin,size_t condition_end,
                                          size_t extra_members,
                                          MdLanguageQuestionConditionNode *typed)
{
    int predicate=field(j,atom,"述語ID"),negative=field(j,atom,"否定");
    int roles=field(j,atom,"意味役割");
    size_t begin=0,end=0;
    if (!kind(j,atom,MD_JSON_OBJECT) ||
        (predicate>=0 && !nonempty_string(j,predicate)) ||
        (!kind(j,negative,MD_JSON_TRUE) && !kind(j,negative,MD_JSON_FALSE)) ||
        !span_value(j,field(j,atom,"原文位置"),ctx->source,ctx->source_len,&begin,&end) ||
        begin<condition_begin || begin>=end || end>condition_end ||
        !object_size(j,atom,3u+extra_members+(size_t)(predicate>=0))) return false;
    MdLanguageQuestionConditionNode value={
        .kind=MD_LANGUAGE_CONDITION_ATOM,
        .predicate_id=predicate>=0 ? j->nodes[predicate].text : NULL,
        .negative=kind(j,negative,MD_JSON_TRUE),
        .source={begin-ctx->begin,end-ctx->begin}
    };
    if (!typed_question_condition_roles(ctx,j,roles,begin,end,&value) ||
        (!value.predicate_id && !value.role_count)) return false;
    *typed=value;
    return true;
}

static bool typed_question_condition_expression(const RequestContext *ctx,const MdJson *j,int expression,
                                                size_t condition_begin,size_t condition_end,
                                                MdLanguageQuestionConditionMeaning *meaning,
                                                size_t depth,size_t *result)
{
    if (!kind(j,expression,MD_JSON_OBJECT) || !meaning || !result ||
        depth>=MD_LANGUAGE_CONDITION_NODE_LIMIT ||
        meaning->node_count==MD_LANGUAGE_CONDITION_NODE_LIMIT) return false;
    size_t index=meaning->node_count++;
    *result=index;
    int operation=field(j,expression,"演算");
    if (operation<0) {
        return typed_question_condition_atom(ctx,j,expression,condition_begin,condition_end,0u,
                                             &meaning->nodes[index]);
    }
    int span=field(j,expression,"原文位置"),terms=field(j,expression,"項");
    size_t begin=0,end=0;
    if (!nonempty_string(j,operation) ||
        (!str_is(j,operation,"論理積") && !str_is(j,operation,"論理和")) ||
        !object_size(j,expression,3u) ||
        !span_value(j,span,ctx->source,ctx->source_len,&begin,&end) ||
        begin<condition_begin || begin>=end || end>condition_end ||
        !kind(j,terms,MD_JSON_ARRAY) || children(j,terms)!=2u) return false;
    meaning->nodes[index]=(MdLanguageQuestionConditionNode){
        .kind=str_is(j,operation,"論理積") ? MD_LANGUAGE_CONDITION_AND : MD_LANGUAGE_CONDITION_OR,
        .source={begin-ctx->begin,end-ctx->begin}
    };
    int left=j->nodes[terms].child;
    int right=left>=0 ? j->nodes[left].next : -1;
    size_t left_index=0u,right_index=0u;
    if (left<0 || right<0 ||
        !typed_question_condition_expression(ctx,j,left,condition_begin,condition_end,
                                             meaning,depth+1u,&left_index) ||
        !typed_question_condition_expression(ctx,j,right,condition_begin,condition_end,
                                             meaning,depth+1u,&right_index)) return false;
    meaning->nodes[index].left=left_index;
    meaning->nodes[index].right=right_index;
    return true;
}

static bool typed_question_condition_scope(const RequestContext *ctx,const MdJson *j,int object,
                                           bool allow_legacy_atom,
                                           MdLanguageQuestionConditionMeaning *meaning)
{
    if (!kind(j,object,MD_JSON_OBJECT) || !meaning ||
        meaning->scope_count==MD_LANGUAGE_CONDITION_NODE_LIMIT) return false;
    int relation=field(j,object,"関係ID"),expression=field(j,object,"条件式");
    size_t begin=0,end=0;
    if (!nonempty_string(j,relation) ||
        !span_value(j,field(j,object,"原文位置"),ctx->source,ctx->source_len,&begin,&end) ||
        begin<ctx->begin || begin>=end || end>ctx->end) return false;
    MdLanguageQuestionConditionScope *scope=&meaning->scopes[meaning->scope_count];
    scope->relation_id=j->nodes[relation].text;
    scope->source=(MdChatSpan){begin-ctx->begin,end-ctx->begin};
    if (expression<0) {
        if (!allow_legacy_atom ||
            !object_size(j,object,4u+(size_t)(field(j,object,"述語ID")>=0)) ||
            meaning->node_count==MD_LANGUAGE_CONDITION_NODE_LIMIT ||
            !typed_question_condition_atom(ctx,j,object,begin,end,1u,
                &meaning->nodes[meaning->node_count])) return false;
        scope->root=meaning->node_count++;
    } else {
        if (!object_size(j,object,3u) ||
            !typed_question_condition_expression(ctx,j,expression,begin,end,meaning,0u,
                                                  &scope->root)) return false;
    }
    if (scope->root>=meaning->node_count) return false;
    ++meaning->scope_count;
    return true;
}

static bool typed_question_condition(const RequestContext *ctx,const MdJson *j,int meaning,
                                     MdLanguageQuestionConditionMeaning *condition)
{
    *condition=(MdLanguageQuestionConditionMeaning){0};
    int value=field(j,meaning,"条件意味");
    if (value<0) return true;
    if (kind(j,value,MD_JSON_OBJECT))
        return typed_question_condition_scope(ctx,j,value,true,condition);
    if (!kind(j,value,MD_JSON_ARRAY) || children(j,value)<2u ||
        children(j,value)>MD_LANGUAGE_CONDITION_NODE_LIMIT) return false;
    for (int item=j->nodes[value].child;item>=0;item=j->nodes[item].next)
        if (!typed_question_condition_scope(ctx,j,item,false,condition)) return false;
    return condition->scope_count>=2u;
}

static MdStatus contextual_typed_question_validate(const RequestContext *ctx,const MdJson *j,
                                                    int meaning,
                                                    MdLanguageQuestionConditionMeaning *condition_meaning)
{
    if (!condition_meaning) return MD_ERROR;
    *condition_meaning=(MdLanguageQuestionConditionMeaning){0};
    int predicate=field(j,meaning,"述語ID"), asked_role=field(j,meaning,"質問役割");
    int inherited_node=field(j,meaning,"述語継承");
    int question_form=field(j,meaning,"質問形式");
    bool polar=str_is(j,question_form,"真偽");
    int negative=field(j,meaning,"否定"), referential=field(j,meaning,"主語参照");
    int condition_node=field(j,meaning,"条件意味");
    int question_span=field(j,meaning,"質問位置");
    int constraints=field(j,meaning,polar ? "意味役割" : "条件役割");
    size_t begin=0,end=0;
    size_t expected=(polar ? 7u : (kind(j,inherited_node,MD_JSON_TRUE) ? 4u : 5u))+
                    (size_t)(condition_node>=0);
    MdLanguageQuestionConditionMeaning question_condition={0};
    bool inherited=kind(j,inherited_node,MD_JSON_TRUE);
    if (inherited_node>=0 && !inherited) return MD_REJECTED;
    if ((polar && (!expected || !object_size(j,meaning,expected) ||
                   !nonempty_string(j,predicate) || inherited_node>=0 || asked_role>=0 ||
                   (!kind(j,negative,MD_JSON_TRUE) && !kind(j,negative,MD_JSON_FALSE)) ||
                   (!kind(j,referential,MD_JSON_TRUE) && !kind(j,referential,MD_JSON_FALSE)))) ||
        (!polar && (!object_size(j,meaning,expected) ||
                    (inherited ? (predicate>=0 || asked_role>=0) :
                                 (!nonempty_string(j,predicate) || inherited_node>=0 ||
                                  !nonempty_string(j,asked_role) ||
                                  !md_language_semantic_role_valid(j->nodes[asked_role].text,
                                                                   j->nodes[asked_role].text_len))))) ||
        !span_value(j,question_span,ctx->source,ctx->source_len,&begin,&end) ||
        begin<ctx->begin || begin>=end || end>ctx->end ||
        !kind(j,constraints,MD_JSON_ARRAY) ||
        children(j,constraints)>MD_CHAT_SEMANTIC_ROLE_LIMIT) return MD_REJECTED;
    if (inherited && children(j,constraints)) return MD_REJECTED;
    if (!typed_question_condition(ctx,j,meaning,&question_condition))
        return MD_REJECTED;
    for (size_t i=0;i<question_condition.scope_count;++i) {
        const MdLanguageQuestionConditionScope *scope=&question_condition.scopes[i];
        size_t scope_begin=ctx->begin+scope->source.begin;
        size_t scope_end=ctx->begin+scope->source.end;
        if (scope_begin<begin || scope_begin>=scope_end || scope_end>end) return MD_REJECTED;
    }
    bool subject=false;
    for (int item=j->nodes[constraints].child;item>=0;item=j->nodes[item].next) {
        int role=field(j,item,"役割"),value=field(j,item,"値");
        size_t value_begin=0,value_end=0;
        if (!object_size(j,item,3u) || !nonempty_string(j,role) || !nonempty_string(j,value) ||
            !md_language_semantic_role_valid(j->nodes[role].text,j->nodes[role].text_len) ||
            (!polar && json_string_equal(j,role,j,asked_role)) ||
            !span_value(j,field(j,item,"位置"),ctx->source,ctx->source_len,
                        &value_begin,&value_end) ||
            value_begin<begin || value_begin>=value_end || value_end>end ||
            j->nodes[value].text_len!=value_end-value_begin ||
            memcmp(j->nodes[value].text,ctx->source+value_begin,value_end-value_begin))
            return MD_REJECTED;
        if (polar) {
            if (str_is(j,role,"主語") && subject) return MD_REJECTED;
            if (str_is(j,role,"主語")) subject=true;
            for (int earlier=j->nodes[constraints].child;earlier!=item;earlier=j->nodes[earlier].next)
                if (json_string_equal(j,role,j,field(j,earlier,"役割"))) return MD_REJECTED;
        }
    }
    if (polar && !subject) return MD_REJECTED;
    *condition_meaning=question_condition;
    return MD_OK;
}

typedef struct {
    const MdRecorded *record;
    char origin_id[MD_ID_LIMIT+1u];
    size_t origin_bytes, result_bytes, result_passages, begin, end;
} ContextualHistorySource;

typedef struct { size_t bytes, passages; } ContextualHistoryMeasure;

static bool contextual_history_append(ContextualHistoryMeasure *measure,
                                      char *history,size_t *used,size_t group_start,
                                      const char *value,size_t bytes)
{
    while (bytes && (value[bytes-1u]=='\r' || value[bytes-1u]=='\n')) --bytes;
    if (!bytes) return true;
    size_t separator=measure->passages ? 1u : 0u;
    if (memchr(value,'\0',bytes) || measure->bytes>MD_TEXT_LIMIT ||
        separator>MD_TEXT_LIMIT-measure->bytes ||
        bytes>MD_TEXT_LIMIT-measure->bytes-separator ||
        measure->passages>=MD_CHAT_PASSAGE_LIMIT) return false;
    if (history) {
        if (!used || *used<group_start || *used>MD_TEXT_LIMIT ||
            separator>MD_TEXT_LIMIT-*used || bytes>MD_TEXT_LIMIT-*used-separator) return false;
        if (separator) history[(*used)++]='\n';
        memcpy(history+*used,value,bytes);
        *used+=bytes;
    }
    measure->bytes+=separator+bytes;
    ++measure->passages;
    return true;
}

static bool contextual_history_number(const MdJson *j,int number,char out[256])
{
    int type=field(j,number,"種別"),value=field(j,number,"値");
    char source[256],normalized_wire[256];
    size_t source_bytes=0u;
    if (str_is(j,type,"整数") || str_is(j,type,"有限十進")) {
        if (!object_size(j,number,2u) || !kind(j,value,MD_JSON_STRING) ||
            !j->nodes[value].text_len || j->nodes[value].text_len>=sizeof source) return false;
        source_bytes=j->nodes[value].text_len;
        memcpy(source,j->nodes[value].text,source_bytes);
        bool fraction=memchr(source,'/',source_bytes)!=NULL;
        bool decimal=memchr(source,'.',source_bytes)!=NULL;
        if ((str_is(j,type,"整数") && (fraction || decimal)) ||
            (str_is(j,type,"有限十進") && (fraction || !decimal))) return false;
    } else if (str_is(j,type,"有理数")) {
        int numerator=field(j,number,"分子"),denominator=field(j,number,"分母");
        if (!object_size(j,number,3u) || !kind(j,numerator,MD_JSON_STRING) ||
            !kind(j,denominator,MD_JSON_STRING) || !j->nodes[numerator].text_len ||
            !j->nodes[denominator].text_len) return false;
        int written=snprintf(source,sizeof source,"%.*s/%.*s",
            (int)j->nodes[numerator].text_len,j->nodes[numerator].text,
            (int)j->nodes[denominator].text_len,j->nodes[denominator].text);
        if (written<1 || (size_t)written>=sizeof source) return false;
        source_bytes=(size_t)written;
    } else return false;

    if (!md_math_amount_from_text(source,source_bytes,normalized_wire)) return false;
    memcpy(out,source,source_bytes);
    out[source_bytes]='\0';
    return true;
}

static bool contextual_history_value(const MdJson *j,int block,
                                     ContextualHistoryMeasure *measure,
                                     char *history,size_t *used,size_t group_start)
{
    int value=field(j,block,"値");
    const char *unit=NULL;
    if (str_is(j,field(j,value,"種別"),"数量")) {
        int unit_node=field(j,value,"単位ID");
        if (!object_size(j,value,3u) || !kind(j,unit_node,MD_JSON_STRING) ||
            !j->nodes[unit_node].text_len) return true;
        unit=j->nodes[unit_node].text;
        value=field(j,value,"値");
    }
    char amount[256],rendered[384];
    if (!contextual_history_number(j,value,amount)) return true;
    const char *symbol=unit ? md_knowledge_unit_symbol(unit) : NULL;
    if (symbol && strcmp(symbol,unit)) {
        int written=snprintf(rendered,sizeof rendered,"%s %s",amount,symbol);
        if (written<1 || (size_t)written>=sizeof rendered) return false;
        return contextual_history_append(measure,history,used,group_start,
                                         rendered,(size_t)written);
    }
    return contextual_history_append(measure,history,used,group_start,amount,strlen(amount));
}

static bool contextual_history_result_blocks(const MdJson *j,int blocks,
                                             ContextualHistoryMeasure *measure,
                                             char *history,size_t *used,
                                             size_t group_start,unsigned depth);
static bool contextual_history_result_judgment(const MdJson *j,int judgment,
                                               ContextualHistoryMeasure *measure,
                                               char *history,size_t *used,size_t group_start,
                                               unsigned depth,bool include_utterances);

static bool contextual_history_result_block(const MdJson *j,int block,
                                            ContextualHistoryMeasure *measure,
                                            char *history,size_t *used,
                                            size_t group_start,unsigned depth)
{
    if (depth>3u) return false;
    int type=field(j,block,"種別");
    if (str_is(j,type,"一覧"))
        return contextual_history_result_blocks(j,field(j,block,"項目"),measure,
                                                history,used,group_start,depth+1u);
    if (str_is(j,type,"値"))
        return contextual_history_value(j,block,measure,history,used,group_start);

    /* Evidence wrappers expose only the adopted passage to conversation history.
       Search candidates and the rest of a fetched document never become context. */
    int adopted=field(j,block,"採用箇所");
    if (adopted>=0)
        return contextual_history_result_block(j,adopted,measure,history,used,group_start,depth+1u);

    int text=field(j,block,"本文");
    return !kind(j,text,MD_JSON_STRING) ||
           contextual_history_append(measure,history,used,group_start,
                                     j->nodes[text].text,j->nodes[text].text_len);
}

static bool contextual_history_result_blocks(const MdJson *j,int blocks,
                                             ContextualHistoryMeasure *measure,
                                             char *history,size_t *used,
                                             size_t group_start,unsigned depth)
{
    if (!kind(j,blocks,MD_JSON_ARRAY) || depth>3u) return false;
    for (int block=j->nodes[blocks].child;block>=0;block=j->nodes[block].next)
        if (!contextual_history_result_block(j,block,measure,history,used,group_start,depth)) return false;
    return true;
}

static bool contextual_history_result_judgment(const MdJson *j,int judgment,
                                               ContextualHistoryMeasure *measure,
                                               char *history,size_t *used,size_t group_start,
                                               unsigned depth,bool include_utterances)
{
    if (depth>3u) return false;
    int body=field(j,judgment,"本体");
    if (!kind(j,body,MD_JSON_OBJECT)) return false;
    int state=field(j,body,"状態"),adoption=field(j,body,"採否");
    bool adopted=(str_is(j,state,"回答確定") && str_is(j,adoption,"採用")) ||
                 (str_is(j,state,"部分確定") && str_is(j,adoption,"条件付き"));
    bool utterance=include_utterances && str_is(j,state,"応答") &&
        (str_is(j,field(j,body,"理由"),"CHAT_ACTIVITY") ||
         str_is(j,field(j,body,"理由"),"CHAT_OBSERVATION"));
    if (!adopted && !utterance) return true;

    int blocks=field(j,body,"成果ブロック");
    if (kind(j,blocks,MD_JSON_ARRAY))
        return contextual_history_result_blocks(j,blocks,measure,history,used,group_start,depth);
    int result=field(j,body,"成果");
    if (!str_is(j,field(j,result,"種別"),"複合結果")) return true;
    int parts=field(j,result,"部分");
    if (!kind(j,parts,MD_JSON_ARRAY)) return false;
    for (int part=j->nodes[parts].child;part>=0;part=j->nodes[part].next) {
        int child=field(j,part,"判断");
        if (!kind(j,part,MD_JSON_OBJECT) || !kind(j,child,MD_JSON_OBJECT) ||
            !contextual_history_result_judgment(j,child,measure,history,used,
                                                 group_start,depth+1u,include_utterances)) return false;
    }
    return true;
}

static MdStatus contextual_history_answer(const RequestContext *ctx,bool include_utterances,
                                          const MdLanguageQuestionConditionMeaning *condition_meaning,
                                          char *answer,size_t capacity,
                                          const MdRecorded **prior)
{
    *prior=NULL;
    if (!answer || !capacity) return MD_ERROR;
    answer[0]='\0';
    ContextualHistorySource sources[MD_CHAT_PASSAGE_LIMIT]={0};
    size_t source_count=0u,total_bytes=0u,total_passages=0u;
    size_t cursor=chat_judgment_horizon(ctx,NULL);
    const MdRecorded *record;
    while ((record=previous_active_record_in_topic(ctx->records,&cursor))) {
        if (record->kind!=MD_SAVE_JUDGMENT || !record->origin_wire) continue;
        const char *wire=presented_judgment_wire(record);
        MdJson judgment,origin;
        if (!wire || !md_json_parse(&judgment,wire,strlen(wire)) ||
            !header(&judgment,"判断",record->id,ctx->scope)) return MD_ERROR;
        int body=field(&judgment,0,"本体");
        int state=field(&judgment,body,"状態"),adoption=field(&judgment,body,"採否");
        bool accepted=(str_is(&judgment,state,"回答確定") && str_is(&judgment,adoption,"採用")) ||
                      (str_is(&judgment,state,"部分確定") && str_is(&judgment,adoption,"条件付き"));
        bool utterance=include_utterances &&
            str_is(&judgment,field(&judgment,body,"状態"),"応答") &&
            (str_is(&judgment,field(&judgment,body,"理由"),"CHAT_ACTIVITY") ||
             str_is(&judgment,field(&judgment,body,"理由"),"CHAT_OBSERVATION"));
        if (!accepted && !utterance) continue;
        const char *origin_id=identifier_node(&judgment,field(&judgment,body,"原文参照"));
        if (!origin_id) return MD_ERROR;
        bool duplicate=false;
        for (size_t i=0;i<source_count;++i)
            if (!strcmp(sources[i].origin_id,origin_id)) { duplicate=true; break; }
        if (duplicate) continue;
        if (!md_json_parse(&origin,record->origin_wire,strlen(record->origin_wire)) ||
            !header(&origin,"原文",origin_id,ctx->scope)) return MD_ERROR;
        int origin_body=field(&origin,0,"本体"),raw=field(&origin,origin_body,"原文");
        if (!str_is(&origin,field(&origin,origin_body,"入力種別"),"自然文") ||
            !str_is(&origin,field(&origin,origin_body,"主体"),ctx->scope->actor) ||
            !nonempty_string(&origin,raw)) continue;
        size_t origin_bytes=origin.nodes[raw].text_len;
        while (origin_bytes && (origin.nodes[raw].text[origin_bytes-1u]=='\r' ||
                                origin.nodes[raw].text[origin_bytes-1u]=='\n')) --origin_bytes;
        if (!origin_bytes || origin_bytes>MD_TEXT_LIMIT ||
            memchr(origin.nodes[raw].text,'\0',origin_bytes)) continue;
        ContextualHistoryMeasure result={0};
        if (!contextual_history_result_judgment(&judgment,0,&result,NULL,NULL,0u,0u,include_utterances)) break;
        size_t entry_bytes=origin_bytes;
        if (result.passages) {
            if (entry_bytes>=MD_TEXT_LIMIT || result.bytes>MD_TEXT_LIMIT-entry_bytes-1u) break;
            entry_bytes+=1u+result.bytes;
        }
        size_t entry_passages=1u+result.passages;
        if (source_count==MD_CHAT_PASSAGE_LIMIT || entry_passages>MD_CHAT_PASSAGE_LIMIT-total_passages)
            break;
        size_t separator=source_count ? 1u : 0u;
        if (separator>MD_TEXT_LIMIT-total_bytes || entry_bytes>MD_TEXT_LIMIT-total_bytes-separator)
            break;
        size_t origin_id_bytes=strlen(origin_id);
        if (!origin_id_bytes || origin_id_bytes>MD_ID_LIMIT) return MD_ERROR;
        ContextualHistorySource *source=&sources[source_count++];
        source->record=record;
        memcpy(source->origin_id,origin_id,origin_id_bytes);
        source->origin_id[origin_id_bytes]='\0';
        source->origin_bytes=origin_bytes;
        source->result_bytes=result.bytes;
        source->result_passages=result.passages;
        total_bytes+=separator+entry_bytes;
        total_passages+=entry_passages;
    }
    if (!source_count) return MD_OK;

    char history[MD_TEXT_LIMIT+1u];
    size_t history_bytes=0u;
    for (size_t i=source_count;i>0u;--i) {
        ContextualHistorySource *source=&sources[i-1u];
        if (history_bytes) {
            if (history_bytes>=MD_TEXT_LIMIT) return MD_ERROR;
            history[history_bytes++]='\n';
        }
        source->begin=history_bytes;
        MdJson saved_origin;
        const char *origin_wire=source->record->origin_wire;
        if (!origin_wire || !md_json_parse(&saved_origin,origin_wire,strlen(origin_wire)) ||
            !header(&saved_origin,"原文",source->origin_id,ctx->scope)) return MD_ERROR;
        int saved_origin_body=field(&saved_origin,0,"本体");
        int saved_raw=field(&saved_origin,saved_origin_body,"原文");
        if (!str_is(&saved_origin,field(&saved_origin,saved_origin_body,"入力種別"),"自然文") ||
            !str_is(&saved_origin,field(&saved_origin,saved_origin_body,"主体"),ctx->scope->actor) ||
            !nonempty_string(&saved_origin,saved_raw)) return MD_ERROR;
        size_t origin_bytes=saved_origin.nodes[saved_raw].text_len;
        while (origin_bytes && (saved_origin.nodes[saved_raw].text[origin_bytes-1u]=='\r' ||
                                saved_origin.nodes[saved_raw].text[origin_bytes-1u]=='\n')) --origin_bytes;
        if (origin_bytes!=source->origin_bytes || memchr(saved_origin.nodes[saved_raw].text,'\0',origin_bytes) ||
            origin_bytes>MD_TEXT_LIMIT-history_bytes) return MD_ERROR;
        memcpy(history+history_bytes,saved_origin.nodes[saved_raw].text,origin_bytes);
        history_bytes+=origin_bytes;
        if (source->result_passages) {
            if (history_bytes>=MD_TEXT_LIMIT) return MD_ERROR;
            history[history_bytes++]='\n';
            size_t result_begin=history_bytes;
            const char *wire=presented_judgment_wire(source->record);
            MdJson saved;
            if (!wire || !md_json_parse(&saved,wire,strlen(wire)) ||
                !header(&saved,"判断",source->record->id,ctx->scope)) return MD_ERROR;
            ContextualHistoryMeasure appended={0};
            if (!contextual_history_result_judgment(&saved,0,&appended,history,
                                                    &history_bytes,result_begin,0u,include_utterances) ||
                appended.bytes!=source->result_bytes ||
                appended.passages!=source->result_passages) return MD_ERROR;
        }
        source->end=history_bytes;
    }
    history[history_bytes]='\0';
    MdLanguageContextualQuestion *question=md_language_contextual_question_open(
        ctx->source+ctx->begin,ctx->end-ctx->begin,
        ctx->input_profile->surface.contextual_question_features);
    if (!question) return MD_OK;
    MdLanguageContextualAnswer detail={0};
    bool rendered=contextual_answer_text(ctx->knowledge,history,history_bytes,
        ctx->source+ctx->begin,ctx->end-ctx->begin,
        ctx->input_profile->surface.contextual_question_features,question,
        condition_meaning,answer,capacity,&detail);
    md_language_contextual_question_close(question);
    if (!rendered || detail.source_begin>=detail.source_end || detail.source_end>history_bytes) {
        answer[0]='\0';
        return MD_OK;
    }
    for (size_t i=0;i<source_count;++i) {
        if (detail.source_begin>=sources[i].begin && detail.source_end<=sources[i].end) {
            *prior=sources[i].record;
            return MD_OK;
        }
    }
    answer[0]='\0';
    return MD_OK;
}

static MdStatus contextual_role_answer(const RequestContext *ctx, const MdJson *j, int op,
                                      DecisionDetails *details, const char **reason) {
    int target=field(j,op,"参照"), display=field(j,op,"表示");
    int meaning=field(j,op,"意味");
    int meaning_kind=field(j,meaning,"意味種別");
    bool typed_question=str_is(j,meaning_kind,"質問");
    bool typed_polar_question=typed_question &&
                              str_is(j,field(j,meaning,"質問形式"),"真偽");
    bool judgment_target=str_is(j,field(j,target,"種別"),"判断");
    bool evidence_target=str_is(j,field(j,target,"種別"),"資料") &&
                         ctx->input_profile->surface.c70_revision >= 167;
    if (!object_size(j,op,4u+(meaning>=0 ? 1u : 0u)) || !object_size(j,target,1u) ||
        (!judgment_target && !evidence_target) || !object_size(j,display,0u))
        return MD_REJECTED;

    if (!ctx->source || ctx->begin>=ctx->end || ctx->end>ctx->source_len) {
        *reason="CHAT_CONTEXT_UNAVAILABLE";
        return MD_OK;
    }
    if (evidence_target) return contextual_evidence_answer(ctx,j,target,details,reason);
    MdLanguageQuestionConditionMeaning condition_meaning={0};
    if (typed_question) {
        MdStatus typed_status=contextual_typed_question_validate(ctx,j,meaning,&condition_meaning);
        if (typed_status!=MD_OK) return typed_status;
    }
    bool contextual_conversation=ctx->natural_input && ctx->input_profile->core_c50_revision >= 60 &&
                                 ctx->input_profile->surface.c70_revision < 1;
    bool polar_query=typed_polar_question;
    if (!typed_question)
        polar_query=ctx->natural_input && ctx->input_profile->core_c50_revision >= 59 &&
                    !contextual_conversation &&
                    md_language_polar_question(ctx->source+ctx->begin,ctx->end-ctx->begin);
    bool conversation_context=typed_question || contextual_conversation || polar_query;
    const MdRecorded *prior=NULL;
    char answer[MD_LANGUAGE_PIECE_CAP];
    MdStatus history_status=contextual_history_answer(ctx,conversation_context,
        typed_question ? &condition_meaning : NULL,answer,sizeof answer,&prior);
    if (history_status!=MD_OK) return history_status;
    if (!prior) {
        if (ctx->input_profile->surface.c70_revision >= 167) {
            const char *source_reason=NULL;
            MdStatus source_status=contextual_evidence_answer(ctx,j,target,details,&source_reason);
            if (source_status!=MD_OK) return source_status;
            if (source_reason && strcmp(source_reason,"CHAT_TARGET_MISSING") &&
                strcmp(source_reason,"CHAT_TARGET_UNSUPPORTED")) {
                *reason=source_reason;
                return MD_OK;
            }
        }
        if (ctx->input_profile->typed_question_source_lookup && typed_question) {
            const char *anchor=NULL;
            size_t anchor_length=0;
            if (typed_question_source_anchor(ctx,j,meaning,&anchor,&anchor_length)) {
                *reason="CHAT_CONTEXT_UNAVAILABLE";
                return sourced_topic(ctx,anchor,anchor_length,"質問",details,reason);
            }
        }
        *reason="CHAT_CONTEXT_UNAVAILABLE";
        return MD_OK;
    }
    MdWriter writer={details->quote,0,sizeof details->quote,true};
    md_write(&writer,"{\"種別\":\"文\",\"本文\":");
    md_quote_n(&writer,answer,strlen(answer));
    md_write(&writer,"}");
    if (!writer.ok) return MD_ERROR;
    use_judgment(details,prior->id);
    details->content_id=prior->id;
    *reason="CHAT_CONTEXTUAL_ANSWER";
    return MD_OK;
}

static MdStatus evaluate_chat(const RequestContext *ctx, const MdJson *j, int op,
                              DecisionDetails *details,MdMathResult *scratch,const char **reason) {
    int action = field(j,op,"機能"), target = field(j,op,"参照"), display = field(j,op,"表示");
    int meaning = field(j,op,"意味");
    int peer = field(j,op,"比較先"), composition = field(j,op,"作文"), focus = field(j,op,"抽出焦点");
    int unresolved = field(j,op,"未解決制約位置");
    int semantic_constraints = field(j,op,"意味制約");
    int result_part = field(j,op,"参照部分");
    int role_edit_node = field(j,op,"役割変更");
    MdLanguageOperation language_task = MD_LANGUAGE_TRANSLATE;
    bool language = (ctx->input_profile->core_c50_revision >= 2) && chat_language_operation(j,action,&language_task);
    if (!language && ctx->input_profile->core_c50_revision >= 84u &&
        ctx->input_profile->surface.c70_revision < 1u && str_is(j,action,"説明") &&
        str_is(j,field(j,target,"種別"),"判断") && field(j,display,"言語") >= 0) {
        language = true;
        language_task = MD_LANGUAGE_TRANSLATE;
    }
    bool focused_selection = focus >= 0 &&
        ((ctx->input_profile->core_c50_revision >= 13 && str_is(j,action,"項目抽出")) ||
         (ctx->input_profile->core_c50_revision >= 23 && str_is(j,action,"要約")));
    if (!object_size(j,op,4u+(meaning >= 0 ? 1u : 0u)+(peer >= 0 ? 1u : 0u)+(composition >= 0 ? 1u : 0u)+
                     (focus >= 0 ? 1u : 0u)+(unresolved >= 0 ? 1u : 0u)+
                     (semantic_constraints >= 0 ? 1u : 0u)+(result_part >= 0 ? 1u : 0u)+
                     (role_edit_node >= 0 ? 1u : 0u)) ||
        !nonempty_string(j,action) || !kind(j,target,MD_JSON_OBJECT) || !kind(j,display,MD_JSON_OBJECT) ||
        (composition >= 0 && (!language || !kind(j,composition,MD_JSON_OBJECT))) ||
        (focus >= 0 && !focused_selection) ||
        (result_part >= 0 && !language) ||
        (language && peer >= 0)) return MD_REJECTED;
    MdLanguageRoleEdit role_edit={0};
    const MdLanguageRoleEdit *role_edit_ptr=NULL;
    DraftRoleEdit draft_role_edit={0};
    const DraftRoleEdit *draft_role_edit_ptr=NULL;
    if (role_edit_node>=0) {
        int composition_role_node=field(j,role_edit_node,"作文項目");
        int question_node=field(j,role_edit_node,"質問位置");
        int replacement_node=field(j,role_edit_node,"置換位置");
        size_t question_begin=0,question_end=0,replacement_begin=0,replacement_end=0;
        if (!language || language_task!=MD_LANGUAGE_REWRITE || unresolved>=0 ||
            !str_is(j,action,"書換え") || !str_is(j,field(j,target,"種別"),"判断") ||
            !object_size(j,role_edit_node,2u) ||
            !span_value(j,replacement_node,ctx->source,ctx->source_len,&replacement_begin,&replacement_end) ||
            replacement_begin<ctx->begin || replacement_begin>=replacement_end || replacement_end>ctx->end)
            return MD_REJECTED;
        if (composition_role_node>=0) {
            if (!ctx->input_profile->surface.draft_role_edits || question_node>=0 ||
                replacement_end-replacement_begin>MD_DRAFT_ROLE_VALUE_CAP) return MD_REJECTED;
            if (str_is(j,composition_role_node,"読者")) draft_role_edit.role=DRAFT_ROLE_AUDIENCE;
            else if (str_is(j,composition_role_node,"目的")) draft_role_edit.role=DRAFT_ROLE_PURPOSE;
            else if (str_is(j,composition_role_node,"期限")) draft_role_edit.role=DRAFT_ROLE_DEADLINE;
            else return MD_REJECTED;
            draft_role_edit.value=ctx->source+replacement_begin;
            draft_role_edit.bytes=replacement_end-replacement_begin;
            draft_role_edit_ptr=&draft_role_edit;
        } else {
            if (!ctx->input_profile->surface.role_replacements ||
                !span_value(j,question_node,ctx->source,ctx->source_len,&question_begin,&question_end) ||
                question_begin<ctx->begin || question_begin>=question_end || question_end>ctx->end ||
                replacement_begin<question_end ||
                question_end-question_begin>=MD_LANGUAGE_PIECE_CAP-1u ||
                replacement_end-replacement_begin>=MD_LANGUAGE_PIECE_CAP) return MD_REJECTED;
            role_edit=(MdLanguageRoleEdit){.question=ctx->source+question_begin,
                .question_length=question_end-question_begin,.replacement=ctx->source+replacement_begin,
                .replacement_length=replacement_end-replacement_begin};
            role_edit_ptr=&role_edit;
        }
    }
    if (semantic_constraints >= 0) {
        int names = field(j,semantic_constraints,"固有名詞保持");
        int tense = field(j,semantic_constraints,"時制保持");
        size_t expected = (names >= 0 ? 1u : 0u)+(tense >= 0 ? 1u : 0u);
        if (!object_size(j,semantic_constraints,expected) || !expected ||
            (names >= 0 && !kind(j,names,MD_JSON_TRUE)) ||
            (tense >= 0 && !kind(j,tense,MD_JSON_TRUE))) return MD_REJECTED;
        if (!language || language_task != MD_LANGUAGE_TRANSLATE) {
            *reason = "CHAT_CONSTRAINT_UNAVAILABLE";
            return MD_OK;
        }
    }
    int lang = field(j,display,"言語"), count = field(j,display,"量");
    if (lang >= 0) {
        if (!str_is(j,lang,"ja") && !str_is(j,lang,"en")) return MD_REJECTED;
        details->locale = j->nodes[lang].text;
    }
    if (unresolved >= 0) {
        size_t begin, end;
        if (!span_value(j,unresolved,ctx->source,ctx->source_len,&begin,&end) ||
            begin < ctx->begin || end > ctx->end || begin >= end) return MD_REJECTED;
        if (language && language_task == MD_LANGUAGE_TRANSLATE && lang < 0 && !ctx->bound_locale)
            return chat_language(ctx,j,op,target,display,language_task,role_edit_ptr,
                                 draft_role_edit_ptr,NULL,details,reason);
        if (!details->locale && ctx->bound_locale) details->locale = ctx->bound_locale;
        *reason = "CHAT_INPUT_CONSTRAINT_UNRESOLVED";
        return MD_OK;
    }
    if (language) return chat_language(ctx,j,op,target,display,language_task,role_edit_ptr,
                                       draft_role_edit_ptr,NULL,details,reason);
    size_t limit = 0;
    if (count >= 0 && (!nonnegative_index(j,count,MD_CHAT_RESULT_LIMIT,&limit) || limit == 0)) {
        *reason = "CHAT_CONSTRAINT_UNAVAILABLE";
        return MD_OK;
    }
    int type = field(j,target,"種別");
    if (str_is(j,action,"文脈回答") &&
        (ctx->input_profile->surface.contextual_dialogue_answers ||
         (ctx->input_profile->typed_question_source_lookup &&
          str_is(j,field(j,meaning,"意味種別"),"質問"))))
        return contextual_role_answer(ctx,j,op,details,reason);
    if ((ctx->input_profile->surface.c70_revision >= 31) && str_is(j,field(j,display,"形式"),"差分JSON")) {
        if (ctx->parts || !str_is(j,action,"再表示") || !str_is(j,type,"判断") ||
            !object_size(j,target,1u) || !object_size(j,display,1u+(size_t)(lang>=0))) return MD_REJECTED;
        return project_table_diff(ctx,latest_judgment(ctx,NULL),true,details,reason);
    }
    if ((ctx->input_profile->surface.c70_revision >= 20) && !ctx->parts && str_is(j,type,"判断") && object_size(j,target,1u)) {
        int format=field(j,display,"形式"), style=field(j,display,"文体");
        bool detail=str_is(j,action,"説明") && str_is(j,style,"詳細") &&
                    object_size(j,display,1u+(size_t)(lang>=0));
        bool formats=str_is(j,action,"形式変換") &&
                     (str_is(j,format,"文") || str_is(j,format,"箇条書き") || str_is(j,format,"引用"));
        bool json=(ctx->input_profile->surface.c70_revision >= 28) && str_is(j,format,"JSON") &&
                  (str_is(j,action,"形式変換") || str_is(j,action,"再表示"));
        bool proof=(ctx->input_profile->surface.c70_revision >= 29) && (str_is(j,format,"表") || str_is(j,format,"手順")) &&
                   (str_is(j,action,"形式変換") || str_is(j,action,"再表示"));
        bool reformat=(formats || json || proof) && object_size(j,display,1u+(size_t)(lang>=0));
        if (detail || reformat) {
            MdStatus status=project_document_judgment(ctx,detail ? "文" : j->nodes[format].text,
                                                       detail,details,scratch,reason);
            if (status!=MD_OK || details->document_relation || ((proof || (ctx->input_profile->surface.c70_revision >= 37)) && *reason)) return status;
        }
    }
    if ((ctx->input_profile->surface.c70_revision >= 8) && str_is(j,action,"形式変換") && str_is(j,field(j,display,"形式"),"引用") &&
        str_is(j,type,"判断") && object_size(j,target,1) && object_size(j,display,1))
        return cite_prior_answer(ctx,details,reason);
    if (ctx->input_profile->contextual_result_selection && str_is(j,action,"項目抽出") &&
        str_is(j,type,"判断") && object_size(j,target,1u)) {
        MdStatus selected=evaluate_contextual_selection(ctx,j,op,details,scratch,reason);
        if (selected!=MD_OK || !*reason || strcmp(*reason,"CONTEXT_SELECTION_NOT_APPLICABLE"))
            return selected;
        *reason=NULL;
    }
    bool redisplay = str_is(j,action,"再表示");
    bool explain = str_is(j,action,"説明") || str_is(j,action,"理由");
    bool detail = (ctx->input_profile->core_c50_revision >= 20) && str_is(j,action,"説明") && str_is(j,field(j,display,"文体"),"詳細");
    bool history_json=(ctx->input_profile->core_c50_revision >= 13) && (str_is(j,action,"形式変換") || ((ctx->input_profile->surface.c70_revision >= 36) && redisplay)) &&
                      str_is(j,field(j,display,"形式"),"JSON");
    bool bound_judgment = ctx->bound_id && !ctx->bound_document;
    if (ctx->input_profile->surface.c70_revision >= 137 && explain && str_is(j,type,"成果未確定"))
        return chat_history(ctx,j,bound_judgment ? ctx->bound_id : NULL,NULL,true,false,false,details,reason);
    bool missing_detail = detail && str_is(j,type,"成果未確定");
    if (missing_detail && !bound_judgment) { *reason = "CHAT_TARGET_MISSING"; return MD_OK; }
    if ((redisplay || explain || history_json) && (str_is(j,type,"判断") ||
        (bound_judgment && (str_is(j,type,"未確定") || missing_detail)))) {
        int id = field(j,target,"識別"), expected = field(j,target,"成果操作");
        bool total = (ctx->input_profile->core_c50_revision >= 16) && redisplay && str_is(j,expected,"数量合計");
        if (!object_size(j,target,1u+(id >= 0 ? 1u : 0u)+(expected >= 0 ? 1u : 0u)) ||
            (expected >= 0 && (!(ctx->input_profile->core_c50_revision >= 14) || (id >= 0 && !((ctx->input_profile->core_c50_revision >= 30) && total)) ||
                               !nonempty_string(j,expected))) ||
            (id >= 0 && (!nonempty_string(j,id) ||
             !md_identifier(j->nodes[id].text,j->nodes[id].text_len)))) return MD_REJECTED;
        if (history_json && !object_size(j,display,1)) {
            *reason = "CHAT_CONSTRAINT_UNAVAILABLE";
            return MD_OK;
        }
        if (total && ((ctx->input_profile->core_c50_revision >= 30) || !bound_judgment))
            return redisplay_quantity(ctx,id >= 0 ? j->nodes[id].text : NULL,details,reason);
        return chat_history(ctx,j,id >= 0 ? j->nodes[id].text : bound_judgment ? ctx->bound_id : NULL,
                            expected >= 0 ? j->nodes[expected].text : NULL,explain,history_json,detail,details,reason);
    }
    if (str_is(j,action,"要約") || str_is(j,action,"項目抽出") ||
        str_is(j,action,"整理") || str_is(j,action,"形式変換")) {
        int unit = field(j,display,"量種別"), format = field(j,display,"形式");
        bool json = str_is(j,format,"JSON");
        if (str_is(j,unit,"文字") || (json && !(ctx->input_profile->core_c50_revision >= 13))) {
            *reason = "CHAT_CONSTRAINT_UNAVAILABLE";
            return MD_OK;
        }
        bool organize=str_is(j,action,"整理") && ctx->input_profile->semantic_organization;
        MdChatOperation task = str_is(j,action,"要約") ? MD_CHAT_SUMMARY :
                               str_is(j,action,"項目抽出") ? MD_CHAT_EXTRACT :
                               organize ? MD_CHAT_ORGANIZE : MD_CHAT_LINES;
        size_t begin = 0, end = 0;
        if (focus >= 0 && (!span_value(j,focus,ctx->source,ctx->source_len,&begin,&end) ||
            begin < ctx->begin || end > ctx->end || end == begin)) return MD_REJECTED;
        return chat_extract(ctx,j,target,task,limit,str_is(j,format,"表") || organize,json,
                            focus >= 0 ? ctx->source+begin : NULL,end-begin,details,reason);
    }
    *reason = "CHAT_OPERATION_UNAVAILABLE";
    return MD_OK;
}

typedef struct {
    char text[257];
    size_t length;
    const char *judgment_id;
} TopicAnchor;

static MdStatus context_topic_record(const MdRecorded *entry, TopicAnchor *topic) {
    if (!entry || entry->kind!=MD_SAVE_JUDGMENT || !topic) return MD_OK;
    const char *wire=md_record_wire(entry);
    MdJson record;
    if (!wire || !md_json_parse(&record,wire,strlen(wire))) return MD_ERROR;
    topic->judgment_id=entry->id;
    int grounding=field(&record,field(&record,0,"本体"),"知識照会");
    int concept=field(&record,grounding,"概念ID");
    if (!nonempty_string(&record,concept)) return MD_OK;
    size_t length=record.nodes[concept].text_len;
    if (length>=sizeof topic->text) return MD_OK;
    memcpy(topic->text,record.nodes[concept].text,length);
    topic->text[length]='\0';
    topic->length=length;
    return MD_OK;
}

static MdStatus context_topic(const RequestContext *ctx, const char *id, TopicAnchor *topic) {
    if (id) {
        const MdRecorded *entry=latest_judgment(ctx,id);
        return entry ? context_topic_record(entry,topic) : MD_REJECTED;
    }
    size_t visible = ctx->count < ctx->turn ? ctx->count : ctx->turn-1;
    for (size_t i = visible; i; --i) {
        const MdRecorded *entry = &ctx->records[i-1];
        const char *words = NULL;
        size_t length = 0;
        MdJson record, request;
        if (entry->topic_break) {
            if (!entry->request_wire || !entry->origin_wire || entry->cancelled) return MD_OK;
            if (!md_json_parse(&request,entry->request_wire,strlen(entry->request_wire)) ||
                !md_json_parse(&record,entry->origin_wire,strlen(entry->origin_wire))) return MD_ERROR;
            int selection = field(&request,field(&request,field(&request,0,"本体"),"操作"),"選択");
            if (!str_is(&request,field(&request,selection,"種別"),"話題") &&
                !str_is(&request,field(&request,selection,"種別"),"原文")) return MD_OK;
            int raw = field(&record,field(&record,0,"本体"),"原文");
            size_t begin, end;
            if (!nonempty_string(&record,raw) ||
                !span_value(&request,field(&request,selection,"原文位置"),record.nodes[raw].text,
                            record.nodes[raw].text_len,&begin,&end)) return MD_ERROR;
            words = record.nodes[raw].text+begin;
            length = end-begin;
        } else {
            if (!entry->active || entry->kind != MD_SAVE_JUDGMENT) continue;
            const char *wire = md_record_wire(entry);
            if (!wire || !md_json_parse(&record,wire,strlen(wire))) return MD_ERROR;
            int grounding = field(&record,field(&record,0,"本体"),"知識照会");
            int key = field(&record,grounding,"概念ID");
            if (!nonempty_string(&record,key)) return MD_OK;
            words = record.nodes[key].text;
            length = record.nodes[key].text_len;
        }
        if (length >= sizeof(topic->text)) return MD_OK;
        memcpy(topic->text,words,length);
        topic->text[length] = '\0';
        topic->length = length;
        topic->judgment_id = entry->id;
        return MD_OK;
    }
    return MD_OK;
}

static MdStatus ground_topic(MdKnowledge *knowledge, const char *concept, const char *relation,
                             MdGrounding *grounded) {
    char wire[256];
    MdWriter w = {wire,0,sizeof(wire),true};
    md_write(&w,"{\"演算\":\"知識参照\",\"概念ID\":");
    md_quote_n(&w,concept,strlen(concept));
    md_write(&w,",\"関係ID\":");
    md_quote_n(&w,relation,strlen(relation));
    md_write(&w,"}");
    MdJson query;
    if (!w.ok || !md_json_parse(&query,wire,w.len)) return MD_ERROR;
    MdStatus result = md_ground_knowledge(knowledge,&query,0,grounded);
    grounded->concept = concept;
    grounded->relation = relation;
    return result;
}

/* Prefer an installed canonical heading. A newer natural-input contract may
   use only its parsed target span when the local index has no match. */
static bool definition_heading(const char *words,size_t length,bool allow_unindexed,
                               char heading[MD_WIKI_TITLE_LIMIT+1u],bool *english)
{
    if (!length) return false;
    if (allow_unindexed) {
        while (length && (unsigned char)words[0]<=0x20u) { ++words;--length; }
        while (length && (unsigned char)words[length-1u]<=0x20u) --length;
        if (!length || !md_utf8_valid(words,length)) return false;
        for (size_t i=0;i<length;++i)
            if ((unsigned char)words[i]<0x20u || (unsigned char)words[i]==0x7fu) return false;
    }
    const char *ja=md_senses_common_heading(false,words,length);
    const char *query=words;
    size_t query_length=length;
    const char *article[]={"a ","an ","the "};
    for (size_t i=0;i<3u;++i) {
        size_t n=strlen(article[i]);
        if (length>n && !memcmp(words,article[i],n)) {
            query=words+n;query_length=length-n;
            while (query_length && *query==' ') { ++query;--query_length; }
            break;
        }
    }
    const char *en=md_senses_common_heading(true,query,query_length);
    if (!!en==!!ja) {
        if (en || ja || !allow_unindexed || !query_length || query_length>MD_WIKI_TITLE_LIMIT)
            return false;
        *english=(unsigned char)query[0]<0x80u;
        memcpy(heading,query,query_length);
        heading[query_length]='\0';
        return true;
    }
    const char *canonical=en ? en : ja;
    size_t canonical_length=strlen(canonical);
    if (canonical_length>MD_WIKI_TITLE_LIMIT) return false;
    *english=en!=NULL;
    memcpy(heading,canonical,canonical_length+1u);
    return true;
}

static void write_topic_article_quote(MdWriter *w,const MdJson *saved,int body,int stamp,int sha,
                                     const MdRecorded *record,const MdWikiDefinition *entry)
{
    char position[100];
    snprintf(position,sizeof position,",\"原文位置\":{\"開始\":%zu,\"終了\":%zu}",entry->begin,entry->end);
    md_write(w,"{\"種別\":\"出典引用\",\"採用箇所\":{\"種別\":\"引用\",\"本文\":");
    md_quote_n(w,entry->text,strlen(entry->text));
    md_write(w,",\"資料ID\":"); md_quote_n(w,record->id,strlen(record->id));
    md_write(w,",\"出所\":"); md_write_json(w,saved,field(saved,field(saved,body,"資料"),"出所"));
    md_write(w,",\"取得時点\":"); md_write_json(w,saved,stamp);
    md_write(w,",\"内容SHA256\":"); md_write_json(w,saved,sha);
    md_write(w,position);
    md_write(w,",\"原典符号化\":\"JSON文字列\",\"認識種別\":\"資料記載\"}}");
}

static MdStatus sourced_topic(const RequestContext *ctx,const char *words,size_t length,
                              const char *action,DecisionDetails *details,const char **reason)
{
    char heading[MD_WIKI_TITLE_LIMIT+1u];
    bool english;
    bool definition=action && !strcmp(action,"定義");
    bool allow_unindexed=ctx->input_profile->unindexed_topic_lookup;
    if (!definition_heading(words,length,allow_unindexed,heading,&english) ||
        !ctx->reference_time || !strcmp(heading,ctx->scope->actor) ||
        !strcmp(heading,ctx->scope->conversation)) return MD_OK;
    const char *term=heading;
    bool role_question=action && !strcmp(action,"質問");
    details->reference_time=ctx->reference_time;
    size_t visible=ctx->turn-1u<ctx->count ? ctx->turn-1u : ctx->count;
    for (size_t i=visible;i;--i) {
        const MdRecorded *r=&ctx->records[i-1u];
        if (r->topic_break) break;
        if (r->kind!=MD_SAVE_EVIDENCE || !r->wire) continue;
        MdJson saved;
        MdDocumentView doc;
        if (!md_json_parse(&saved,r->wire,strlen(r->wire))) return MD_ERROR;
        int body=field(&saved,0,"本体"), meta=field(&saved,body,"取得");
        int stamp=field(&saved,meta,"取得時点"), sha=field(&saved,meta,"内容SHA256");
        if (!str_is(&saved,field(&saved,body,"情報源区分"),"外部取得") ||
            !str_is(&saved,field(&saved,field(&saved,body,"資料"),"媒体"),"application/json") ||
            !nonempty_string(&saved,stamp) || !nonempty_string(&saved,sha) ||
            !md_document_read(&saved,&doc) || !doc.source || !doc.label ||
            strcmp(doc.label->text,english ? "en.wikipedia.org" : "ja.wikipedia.org")) continue;
        MdWikiDefinition entry;
        bool found=definition ?
                   md_web_catalog_definition(doc.source->text,doc.text->text,doc.text->text_len,term,&entry) :
                   md_web_catalog_article(doc.source->text,doc.text->text,doc.text->text_len,&entry) &&
                   md_web_title_equal(entry.title,term);
        if (!found) continue;
        if (!r->active || !reusable_evidence_fresh(ctx,&saved)) break;
        char contextual_answer[MD_LANGUAGE_PIECE_CAP];
        MdLanguageContextualAnswer contextual_detail={0};
        bool contextual=false;
        if (!definition && role_question && ctx->source && ctx->begin<ctx->end &&
            ctx->end<=ctx->source_len) {
            contextual=contextual_answer_text(ctx->knowledge,entry.text,strlen(entry.text),
                ctx->source+ctx->begin,ctx->end-ctx->begin,
                ctx->input_profile->surface.contextual_question_features,NULL,NULL,
                contextual_answer,sizeof contextual_answer,&contextual_detail) &&
                contextual_detail.source_begin<contextual_detail.source_end &&
                contextual_detail.source_end<=strlen(entry.text);
        } else {
            unsigned contextual_feature=!strcmp(action,"理由") ? MD_LANGUAGE_CONTEXT_REASON_QUESTION :
                                        !strcmp(action,"仕組み") ? MD_LANGUAGE_CONTEXT_MANNER_QUESTION : 0u;
            if (!definition && contextual_feature && ctx->input_profile->contextual_topic_answers &&
                ctx->source && ctx->begin<ctx->end && ctx->end<=ctx->source_len &&
                (ctx->input_profile->surface.contextual_question_features&contextual_feature)) {
                contextual=contextual_answer_text(ctx->knowledge,entry.text,strlen(entry.text),
                    ctx->source+ctx->begin,ctx->end-ctx->begin,contextual_feature,NULL,NULL,
                    contextual_answer,sizeof contextual_answer,NULL);
            }
        }
        char position[100];
        MdWriter w={details->quote,0,sizeof details->quote,true};
        if (definition) {
            snprintf(position,sizeof position,",\"原文位置\":{\"開始\":%zu,\"終了\":%zu}",entry.begin,entry.end);
            md_write(&w,"{\"種別\":\"出典定義\",\"見出し\":");
            md_quote_n(&w,entry.title,strlen(entry.title));
            md_write(&w,",\"本文\":"); md_quote_n(&w,entry.text,strlen(entry.text));
            md_write(&w,",\"資料ID\":"); md_quote_n(&w,r->id,strlen(r->id));
            md_write(&w,",\"出所\":"); md_write_json(&w,&saved,field(&saved,field(&saved,body,"資料"),"出所"));
            md_write(&w,",\"取得時点\":"); md_write_json(&w,&saved,stamp);
            md_write(&w,",\"内容SHA256\":"); md_write_json(&w,&saved,sha);
            md_write(&w,position);
            md_write(&w,",\"原典符号化\":\"JSON文字列\",\"認識種別\":\"資料記載\"}");
        } else {
            if (contextual && role_question) {
                md_write(&w,"{\"種別\":\"一覧\",\"項目\":[{\"種別\":\"文\",\"本文\":");
                md_quote_n(&w,contextual_answer,strlen(contextual_answer));
                md_write(&w,"},");
                quote_block(&w,entry.text,contextual_detail.source_begin,
                    contextual_detail.source_end,r->id,doc.source->text,false,&saved);
                md_write(&w,"]}");
            } else if (contextual) {
                md_write(&w,"{\"種別\":\"一覧\",\"項目\":[{\"種別\":\"文\",\"本文\":");
                md_quote_n(&w,contextual_answer,strlen(contextual_answer));
                md_write(&w,"},");
            }
            write_topic_article_quote(&w,&saved,body,stamp,sha,r,&entry);
            if (contextual) md_write(&w,"]}");
            if (!w.ok && contextual) {
                contextual=false;
                w=(MdWriter){details->quote,0,sizeof details->quote,true};
                write_topic_article_quote(&w,&saved,body,stamp,sha,r,&entry);
            }
        }
        if (!w.ok) return MD_ERROR;
        details->document_id=r->id;
        if (role_question && contextual) details->content_id=r->id;
        *reason=definition ? "DEFINITION_FROM_SOURCE" :
                role_question && contextual ? "CHAT_CONTEXTUAL_ANSWER" :
                contextual ? "TOPIC_SOURCE_CONTEXTUAL" : "TOPIC_SOURCE_EXCERPT";
        return MD_OK;
    }
    const MdWebAccess *outcome=ctx->web_access;
    if (outcome && outcome->outcome_complete && outcome->outcome_record_id && outcome->outcome_url) {
        MdWebCatalog catalog=definition ?
            (english ? MD_CATALOG_DEFINITION_EN : MD_CATALOG_DEFINITION_JA) :
            (english ? MD_CATALOG_WIKIPEDIA_EN : MD_CATALOG_WIKIPEDIA_JA);
        char requested[MD_WEB_URL_LIMIT+1];
        bool same_catalog=md_web_catalog_request(catalog,heading,strlen(heading),requested) &&
                          !strcmp(outcome->outcome_url,requested);
        if ((outcome->outcome_mode==MD_WEB_CATALOG && same_catalog) ||
            outcome->outcome_mode==MD_WEB_SOURCE) {
            use_judgment(details,outcome->outcome_record_id);
            *reason=outcome->outcome_status==MD_WEB_DENIED ? "WEB_NOT_ALLOWED" :
                    outcome->outcome_status==MD_WEB_LIMIT || outcome->outcome_interpreted==MD_WEB_LIMIT ?
                    "WEB_RESOURCE_LIMIT" :
                    outcome->outcome_mode==MD_WEB_CATALOG && outcome->outcome_status==MD_WEB_OK &&
                    outcome->outcome_interpreted==MD_WEB_OK ? "WEB_SELECTION_UNAVAILABLE" :
                    "WEB_SOURCE_UNAVAILABLE";
            return MD_OK;
        }
    }
    if (!md_private_allows(ctx->web_disclosure,term,false)) {
        *reason="WEB_DISCLOSURE_WITHHELD";
        return MD_OK;
    }
    const char *gate_reason=web_gate_reason(ctx,details);
    if (gate_reason) {
        *reason=gate_reason;
        return MD_OK;
    }
    memcpy(details->source_heading,term,strlen(term)+1u);
    details->source_article=!definition;
    details->definition_language=english ? "en" : "ja";
    details->retrieval_pending=true;
    *reason=definition ? "DEFINITION_SOURCE_NEEDED" : "TOPIC_SOURCE_NEEDED";
    return MD_OK;
}

static MdStatus evaluate_topic(const RequestContext *ctx, const MdJson *j, int op,
                               const TopicAnchor *topic, char concept[64], char relation[64],
                               MdGrounding *grounded, MdGrounding *explanation,
                               DecisionDetails *details, const char **reason) {
    int target = field(j,op,"参照"), display = field(j,op,"表示");
    int action = field(j,op,"機能"), lang = field(j,display,"言語");
    int relation_field=field(j,op,"関係ID");
    int freshness=field(j,op,"鮮度要求");
    bool requires_fresh_source=freshness>=0;
    if (!object_size(j,op,4u+(size_t)(relation_field>=0)+(size_t)requires_fresh_source) ||
        !kind(j,display,MD_JSON_OBJECT) ||
        (lang >= 0 && !str_is(j,lang,"ja") && !str_is(j,lang,"en"))) return MD_REJECTED;
    if (requires_fresh_source && (ctx->input_profile->surface.c70_revision<230u ||
        !str_is(j,freshness,"最新") || !str_is(j,field(j,target,"種別"),"話題") ||
        relation_field>=0)) return MD_REJECTED;
    if (!object_size(j,display,lang >= 0 ? 1u : 0u)) {
        if (!(ctx->input_profile->core_c50_revision >= 3)) return MD_REJECTED;
        *reason = "CHAT_CONSTRAINT_UNAVAILABLE";
        return MD_OK;
    }
    const char *words = topic->text;
    size_t length = topic->length;
    if (topic->length) {
        int reference_id=field(j,target,"識別");
        bool unnamed=object_size(j,target,1) && str_is(j,field(j,target,"種別"),"判断");
        bool named=object_size(j,target,2) && str_is(j,field(j,target,"種別"),"判断") &&
                   topic->judgment_id && nonempty_string(j,reference_id) &&
                   !strcmp(j->nodes[reference_id].text,topic->judgment_id);
        if (!unnamed && !named) return MD_REJECTED;
        use_judgment(details,topic->judgment_id);
    } else if (relation_field>=0 && str_is(j,field(j,target,"種別"),"判断")) {
        int reference_id=field(j,target,"識別");
        bool unnamed=object_size(j,target,1) && str_is(j,field(j,target,"種別"),"判断");
        bool named=object_size(j,target,2) && str_is(j,field(j,target,"種別"),"判断") &&
                   topic->judgment_id && nonempty_string(j,reference_id) &&
                   !strcmp(j->nodes[reference_id].text,topic->judgment_id);
        if (!unnamed && !named) return MD_REJECTED;
        if (topic->judgment_id) use_judgment(details,topic->judgment_id);
        *reason=ctx->knowledge ? "KNOWLEDGE_TOPIC_UNAVAILABLE" : "KNOWLEDGE_NOT_CONFIGURED";
        return MD_OK;
    } else {
        size_t begin, end;
        bool topic_reference=str_is(j,field(j,target,"種別"),"話題") ||
                             str_is(j,field(j,target,"種別"),"原文");
        if (!object_size(j,target,2) ||
            (relation_field>=0 && !topic_reference) ||
            !span_value(j,field(j,target,"原文位置"),ctx->source,ctx->source_len,&begin,&end) ||
            begin < ctx->begin || end > ctx->end) return MD_REJECTED;
        words = ctx->source+begin;
        length = end-begin;
    }
    if (lang >= 0) details->locale = j->nodes[lang].text;
    if (requires_fresh_source)
        return sourced_topic(ctx,words,length,j->nodes[action].text,details,reason);
    if (!ctx->knowledge) {
        *reason = "KNOWLEDGE_NOT_CONFIGURED";
        return ctx->input_profile->topic_source_lookup && !topic->length ?
               sourced_topic(ctx,words,length,j->nodes[action].text,details,reason) : MD_OK;
    }
    bool inverse_relation=false;
    if (relation_field>=0) {
        const MdJsonNode *requested_node=&j->nodes[relation_field];
        const char *requested=requested_node->text;
        size_t requested_length=requested_node->text_len;
        if (requested_node->kind!=MD_JSON_STRING || !requested ||
            memchr(requested,'\0',requested_length) || length>=64u || requested_length>=64u ||
            !md_identifier(requested,requested_length)) return MD_REJECTED;
        if (topic->length) {
            if (!md_identifier(words,length)) return MD_REJECTED;
            memcpy(concept,words,length);
            concept[length]='\0';
        } else {
            char alias_relation[64];
            if (!md_knowledge_topic(ctx->knowledge,words,length,"説明",false,concept,alias_relation)) {
                *reason="KNOWLEDGE_TOPIC_UNAVAILABLE";
                return MD_OK;
            }
        }
        memcpy(relation,requested,requested_length);
        relation[requested_length]='\0';
        inverse_relation=!strcmp(requested,"part-of");
    } else if (!md_knowledge_topic(ctx->knowledge,words,length,j->nodes[action].text,
                                   (ctx->input_profile->core_c50_revision >= 13),concept,relation)) {
        *reason = "KNOWLEDGE_TOPIC_UNAVAILABLE";
        return ctx->input_profile->topic_source_lookup && !topic->length ?
               sourced_topic(ctx,words,length,j->nodes[action].text,details,reason) : MD_OK;
    }
    MdStatus st = inverse_relation ? md_ground_knowledge_inverse(ctx->knowledge,concept,relation,
                                      NULL,NULL,NULL,grounded) :
                                    ground_topic(ctx->knowledge,concept,relation,grounded);
    *reason = grounded->reason;
    if (st==MD_OK && ctx->input_profile->topic_source_lookup && !topic->length &&
        !grounded->adopted && !strcmp(*reason,"KNOWLEDGE_UNKNOWN")) {
        st=sourced_topic(ctx,words,length,j->nodes[action].text,details,reason);
        if (details->quote[0]) *grounded=(MdGrounding){0};
        return st;
    }
    if (st != MD_OK || !(ctx->input_profile->core_c50_revision >= 13) || !grounded->adopted ||
        (strcmp(relation,"contributing-cause") && strcmp(relation,"prior-process"))) return st;

    /* Resolve the related concept in the same pack. The accepted relation
       and each definition keep their own evidence and applicability. */
    MdJson value;
    if (!md_json_parse(&value,grounded->value,strlen(grounded->value))) return MD_ERROR;
    int id = field(&value,0,"識別");
    if (!str_is(&value,field(&value,0,"種別"),"概念") || !nonempty_string(&value,id)) return MD_OK;
    char wire[256];
    MdWriter w = {wire,0,sizeof(wire),true};
    MdJson query;
    md_write(&w,"{\"演算\":\"知識参照\",\"関係ID\":\"definition\",\"概念ID\":");
    md_quote_n(&w,value.nodes[id].text,value.nodes[id].text_len);
    md_write(&w,"}");
    if (!w.ok || !md_json_parse(&query,wire,w.len)) return MD_ERROR;
    st = md_ground_knowledge(ctx->knowledge,&query,0,explanation);
    if (st != MD_OK) return st;
    if (explanation->adopted) {
        size_t id_size = value.nodes[id].text_len;
        if (id_size > MD_ID_LIMIT) return MD_ERROR;
        memcpy(details->explanation_concept,value.nodes[id].text,id_size+1);
        explanation->concept = details->explanation_concept;
        explanation->relation = "definition";
        if (!md_json_parse(&value,explanation->value,strlen(explanation->value))) return MD_ERROR;
        if (str_is(&value,field(&value,0,"種別"),"定義")) details->explanation = explanation;
    }
    return MD_OK;
}

static MdStatus grounded_relation_evidence(const RequestContext *ctx,const MdJson *j,int atom,
                                           bool retain_unresolved,MdGrounding *grounded,
                                           MdTruth *truth,const char **reason)
{
    *truth=MD_TRUTH_UNKNOWN;
    *reason=NULL;
    if (!ctx->knowledge) return MD_OK;
    int roles=field(j,atom,"役割"),subject=field(j,roles,"subject"),object=field(j,roles,"object");
    int subject_name=field(j,subject,"識別"),object_name=field(j,object,"識別");
    int relation_node=field(j,atom,"関係");
    if (!nonempty_string(j,subject_name) || !nonempty_string(j,object_name) ||
        !nonempty_string(j,relation_node)) return MD_OK;
    const MdJsonNode *subject_text=&j->nodes[subject_name],*object_text=&j->nodes[object_name];
    char concept[64],subject_relation[64],object_concept[64],object_relation[64];
    if (!md_knowledge_topic(ctx->knowledge,subject_text->text,subject_text->text_len,
                            "説明",false,concept,subject_relation) ||
        !md_knowledge_topic(ctx->knowledge,object_text->text,object_text->text_len,
                            "説明",false,object_concept,object_relation)) return MD_OK;
    char wire[256];
    MdWriter w={wire,0,sizeof wire,true};
    md_write(&w,"{\"演算\":\"知識参照\",\"概念ID\":");
    md_quote_n(&w,concept,strlen(concept));
    md_write(&w,",\"関係ID\":");
    md_quote_n(&w,j->nodes[relation_node].text,j->nodes[relation_node].text_len);
    md_write(&w,"}");
    MdJson request;
    if (!w.ok || !md_json_parse(&request,wire,w.len)) return MD_ERROR;
    MdGrounding candidate={0};
    MdStatus status=md_ground_knowledge(ctx->knowledge,&request,0,&candidate);
    if (status!=MD_OK) return status;
    if (!candidate.adopted) {
        if (retain_unresolved) {
            *grounded=candidate;
            *reason=candidate.reason;
        }
        return MD_OK;
    }
    MdJson value;
    if (!candidate.value[0] || !md_json_parse(&value,candidate.value,strlen(candidate.value))) return MD_ERROR;
    int value_id=field(&value,0,"識別");
    if (!str_is(&value,field(&value,0,"種別"),"概念") || !nonempty_string(&value,value_id) ||
        strcmp(value.nodes[value_id].text,object_concept)) return MD_OK;
    *grounded=candidate;
    *truth=str_is(j,field(j,atom,"極性"),"否定") ? MD_TRUTH_FALSE : MD_TRUTH_TRUE;
    return MD_OK;
}

static MdStatus evaluate_counted_topic(const RequestContext *ctx,
                                       size_t scope_begin, size_t scope_end,
                                       size_t property_begin, size_t property_end,
                                       char concept[64], char relation[64],
                                       MdGrounding *grounded, const char **reason) {
    char unit[64];
    if (!ctx->knowledge ||
        !md_knowledge_quantity_topic(ctx->knowledge,ctx->source+scope_begin,scope_end-scope_begin,
                                     ctx->source+property_begin,property_end-property_begin,
                                     concept,relation,unit)) return MD_OK;
    MdStatus result = ground_topic(ctx->knowledge,concept,relation,grounded);
    if (result != MD_OK) return result;
    *reason = grounded->reason;
    if (grounded->adopted && grounded->conditions_unresolved) {
        grounded->adopted = false;
        *reason = "KNOWLEDGE_CONDITIONS_UNRESOLVED";
    } else if (grounded->adopted && !md_knowledge_quantity_value(grounded->value,unit)) {
        grounded->adopted = false;
        *reason = "QUANTITY_PREMISE_REQUIRED";
    }
    return MD_OK;
}

static const char *identifier_node(const MdJson *j, int i);

static bool equal_chat_span(const ChatSource *a, MdChatSpan x, const ChatSource *b, MdChatSpan y) {
    size_t n = x.end-x.begin;
    return n == y.end-y.begin && !memcmp(a->text+x.begin,b->text+y.begin,n);
}

static void compare_cell(MdWriter *w, const char *value) {
    md_write(w,"{\"種別\":\"文\",\"本文\":");
    md_quote_n(w,value,strlen(value));
    md_write(w,"}");
}

static void comparison_label(MdWriter *w, const char *meaning, const char *localized,
                             bool english, bool canonical) {
    if (!canonical) {
        compare_cell(w,english ? localized : meaning);
        return;
    }
    md_write(w,"{\"種別\":\"ラベル\",\"値\":");
    md_quote_n(w,meaning,strlen(meaning));
    md_write(w,"}");
}

static void compare_rows(MdWriter *w, const ChatSource *left, const MdChatResult *a,
                         const ChatSource *right, const MdChatResult *b, bool english,
                         bool canonical) {
    bool matched[MD_CHAT_RESULT_LIMIT] = {0};
    bool first = true;
    for (size_t i = 0; i < a->count; ++i) {
        size_t peer = b->count;
        for (size_t k = 0; k < b->count; ++k) {
            if (!matched[k] && equal_chat_span(left,a->spans[i],right,b->spans[k])) {
                peer = k;
                matched[k] = true;
                break;
            }
        }
        if (!first) md_write(w,",");
        first = false;
        md_write(w,"[");
        bool shared = peer < b->count;
        comparison_label(w,shared ? "共通" : "左のみ",shared ? "Shared" : "Left only",
                         english,canonical);
        md_write(w,",");
        quote_block(w,left->text,a->spans[i].begin,a->spans[i].end,left->id,left->citation,
                    left->literal,left->literal ? NULL : &left->saved);
        md_write(w,",");
        if (peer < b->count) {
            quote_block(w,right->text,b->spans[peer].begin,b->spans[peer].end,right->id,right->citation,
                        right->literal,right->literal ? NULL : &right->saved);
        } else compare_cell(w,"—");
        md_write(w,"]");
    }
    for (size_t k = 0; k < b->count; ++k) {
        if (matched[k]) continue;
        if (!first) md_write(w,",");
        first = false;
        md_write(w,"[");
        comparison_label(w,"右のみ","Right only",english,canonical);
        md_write(w,",");
        compare_cell(w,"—");
        md_write(w,",");
        quote_block(w,right->text,b->spans[k].begin,b->spans[k].end,right->id,right->citation,
                    right->literal,right->literal ? NULL : &right->saved);
        md_write(w,"]");
    }
}

typedef struct {
    const ChatSource *source;
    MdChatResult passages;
    MdLanguageMeaning meaning[MD_CHAT_RESULT_LIMIT];
    bool known, unknown;
} ComparisonSide;

static bool comparison_passages(const ChatSource *source, bool qualified,
                                MdKnowledge *knowledge, bool compare_quantities,
                                MdInputGrammar grammar,
                                ComparisonSide *side) {
    side->source = source;
    if (md_chat_select(MD_CHAT_EXTRACT,source->text,source->length,source->begin,source->end,
                       NULL,0,MD_CHAT_RESULT_LIMIT,&side->passages) != MD_CHAT_FOUND) return false;
    for (size_t i = 0; i < side->passages.count; ++i) {
        MdChatSpan span = side->passages.spans[i];
        bool known = qualified ?
            comparison_meaning_for_grammar(source->text+span.begin,span.end-span.begin,
                                           grammar,&side->meaning[i]) :
            md_language_meaning(source->text+span.begin,span.end-span.begin,&side->meaning[i]);
        if (known && compare_quantities)
            known=md_meaning_collect_quantities(knowledge,source->text+span.begin,
                                             span.end-span.begin,&side->meaning[i]);
        if (!known) side->meaning[i] = (MdLanguageMeaning){0};
        side->known |= known;
        side->unknown |= !known;
    }
    return true;
}

typedef enum {
    COMPARE_NONE, COMPARE_INCOMPARABLE, COMPARE_DIFFERENCE,
    COMPARE_QUALIFIED_POLARITY, COMPARE_QUALIFIED_CONTENT, COMPARE_TEXT,
    COMPARE_POLARITY, COMPARE_CONTENT
} ComparisonMatch;

static ComparisonMatch compare_passages(const ComparisonSide *left, size_t a,
                                          const ComparisonSide *right, size_t b, bool qualified,
                                          MdKnowledge *knowledge, bool compare_quantities) {
    const MdLanguageMeaning *l = &left->meaning[a], *r = &right->meaning[b];
    ChatMeaningMatch meaning = CHAT_MEANING_DIFFERENT;
    if (l->key[0] && r->key[0]) {
        if (qualified) meaning = chat_meaning_match(knowledge,l,r,compare_quantities);
        else if (!strcmp(l->key,r->key)) meaning = CHAT_MEANING_EQUAL;
    }
    if (meaning == CHAT_MEANING_VALUE_DIFFERENT) return COMPARE_DIFFERENCE;
    if (meaning == CHAT_MEANING_INCOMPARABLE) {
        return equal_chat_span(left->source,left->passages.spans[a],
                               right->source,right->passages.spans[b]) ? COMPARE_TEXT : COMPARE_INCOMPARABLE;
    }
    if (meaning == CHAT_MEANING_EQUAL)
        return l->negative == r->negative ? COMPARE_CONTENT : COMPARE_POLARITY;
    if (meaning == CHAT_MEANING_QUALIFIED)
        return l->negative == r->negative ? COMPARE_QUALIFIED_CONTENT : COMPARE_QUALIFIED_POLARITY;
    return equal_chat_span(left->source,left->passages.spans[a],right->source,right->passages.spans[b]) ?
           COMPARE_TEXT : COMPARE_NONE;
}

static void write_comparison_passage(MdWriter *w, const ComparisonSide *side, size_t at) {
    if (at >= side->passages.count) { compare_cell(w,"—"); return; }
    const ChatSource *source = side->source;
    MdChatSpan span = side->passages.spans[at];
    quote_block(w,source->text,span.begin,span.end,source->id,source->citation,
                source->literal,source->literal ? NULL : &source->saved);
}

static void write_meaning_row(MdWriter *w, bool *first, const char *category,
                              const ComparisonSide *left, size_t a, const ComparisonSide *right, size_t b) {
    if (!*first) md_write(w,",");
    *first = false;
    md_write(w,"[");
    comparison_label(w,category,NULL,false,true);
    md_write(w,",");
    write_comparison_passage(w,left,a);
    md_write(w,",");
    write_comparison_passage(w,right,b);
    md_write(w,"]");
}

static const char *meaning_category(ComparisonMatch match, bool unknown, const char *only) {
    if (match == COMPARE_INCOMPARABLE) return "比較不能";
    if (match == COMPARE_DIFFERENCE) return "差異";
    if (match == COMPARE_CONTENT) return "内容一致";
    if (match == COMPARE_POLARITY) return "肯否の違い";
    if (match == COMPARE_QUALIFIED_CONTENT) return "述語と役割は一致・一部条件は未確定";
    if (match == COMPARE_QUALIFIED_POLARITY) return "肯否の違い・一部条件は未確定";
    if (match == COMPARE_TEXT) return "表記一致";
    return unknown ? "比較不能" : only;
}

static bool compare_meaning_rows(MdWriter *w, const ComparisonSide *left, const ComparisonSide *right,
                                 bool qualified, MdKnowledge *knowledge, bool compare_quantities) {
    bool partial = false;
    bool used[MD_CHAT_RESULT_LIMIT] = {0};
    bool first = true;
    for (size_t i = 0; i < left->passages.count; ++i) {
        size_t peer = right->passages.count;
        ComparisonMatch best = COMPARE_NONE;
        for (size_t k = 0; k < right->passages.count; ++k) {
            ComparisonMatch match = compare_passages(left,i,right,k,qualified,knowledge,compare_quantities);
            if (match > best) { peer = k; best = match; }
            if (best == COMPARE_CONTENT) break;
        }
        const char *category = meaning_category(best,!left->meaning[i].key[0] || right->unknown,"左のみ");
        if (best != COMPARE_NONE) used[peer] = true;
        partial |= best == COMPARE_INCOMPARABLE || best == COMPARE_QUALIFIED_CONTENT ||
                   best == COMPARE_QUALIFIED_POLARITY;
        write_meaning_row(w,&first,category,left,i,right,peer);
    }
    for (size_t k = 0; k < right->passages.count; ++k) {
        if (used[k]) continue;
        size_t peer = left->passages.count;
        ComparisonMatch best = COMPARE_NONE;
        for (size_t i = 0; i < left->passages.count; ++i) {
            ComparisonMatch match = compare_passages(left,i,right,k,qualified,knowledge,compare_quantities);
            if (match > best) { peer = i; best = match; }
            if (best == COMPARE_CONTENT) break;
        }
        const char *category = meaning_category(best,!right->meaning[k].key[0] || left->unknown,"右のみ");
        partial |= best == COMPARE_INCOMPARABLE || best == COMPARE_QUALIFIED_CONTENT ||
                   best == COMPARE_QUALIFIED_POLARITY;
        write_meaning_row(w,&first,category,left,peer,right,k);
    }
    return partial;
}

static MdStatus evaluate_comparison(const RequestContext *ctx, const MdJson *j, int op,
                                    DecisionDetails *d, const char **reason) {
    int display = field(j,op,"表示"), lang = field(j,display,"言語"), format = field(j,display,"形式");
    if (!object_size(j,op,5) || !kind(j,display,MD_JSON_OBJECT) ||
        (lang >= 0 && !str_is(j,lang,"ja") && !str_is(j,lang,"en"))) return MD_REJECTED;
    if (lang >= 0) d->locale = j->nodes[lang].text;
    if (!object_size(j,display,(lang >= 0 ? 1u : 0u)+(format >= 0 ? 1u : 0u)) ||
        (format >= 0 && !str_is(j,format,"表"))) {
        *reason = "CHAT_CONSTRAINT_UNAVAILABLE";
        return MD_OK;
    }
    int left = field(j,op,"参照"), right = field(j,op,"比較先");
    if (!kind(j,left,MD_JSON_OBJECT) || !kind(j,right,MD_JSON_OBJECT)) return MD_REJECTED;
    ChatSource a = {0}, b = {0};
    RequestContext lhs = *ctx, rhs = *ctx;
    if (ctx->bound_id) {
        lhs.bound_id = ctx->bound_slot == 2 ? NULL : ctx->bound_id;
        rhs.bound_id = ctx->bound_slot == 1 ? NULL : ctx->bound_id;
        if (ctx->replacement_from) {
            const char *lid = identifier_node(j,field(j,left,"識別"));
            const char *rid = identifier_node(j,field(j,right,"識別"));
            if ((!lid || strcmp(lid,ctx->replacement_from)) && rid && !strcmp(rid,ctx->replacement_from))
                lhs.bound_id = NULL;
            if ((!rid || strcmp(rid,ctx->replacement_from)) && lid && !strcmp(lid,ctx->replacement_from))
                rhs.bound_id = NULL;
        }
    }
    MdStatus st = chat_source(&lhs,j,left,&a,d,reason);
    if (st != MD_OK || !a.text) { d->comparison_slot = 1; return st; }
    const char *left_id = d->document_id;
    d->document_id = NULL;
    st = chat_source(&rhs,j,right,&b,d,reason);
    d->other_document = d->document_id;
    d->document_id = left_id;
    if (st != MD_OK || !b.text) { d->comparison_slot = 2; return st; }
    ComparisonSide semantics[2] = {0};
    bool compare_quantities=ctx->input_profile->typed_quantities;
    bool semantic = (ctx->input_profile->core_c50_revision >= 22) &&
                    comparison_passages(&a,(ctx->input_profile->core_c50_revision >= 34),ctx->knowledge,
                                        compare_quantities,ctx->grammar,&semantics[0]) &&
                    comparison_passages(&b,(ctx->input_profile->core_c50_revision >= 34),ctx->knowledge,
                                        compare_quantities,ctx->grammar,&semantics[1]) &&
                    (semantics[0].known || semantics[1].known);
    MdChatResult x = {0}, y = {0};
    if (!semantic && (md_chat_select(MD_CHAT_LINES,a.text,a.length,a.begin,a.end,NULL,0,MD_CHAT_RESULT_LIMIT,&x) != MD_CHAT_FOUND ||
        md_chat_select(MD_CHAT_LINES,b.text,b.length,b.begin,b.end,NULL,0,MD_CHAT_RESULT_LIMIT,&y) != MD_CHAT_FOUND)) {
        *reason = "CHAT_COMPARISON_UNAVAILABLE";
        return MD_OK;
    }
    if (x.more || y.more || (semantic && (semantics[0].passages.more || semantics[1].passages.more))) {
        *reason = "CHAT_RESOURCE_LIMIT";
        return MD_OK;
    }
    bool english = !(ctx->input_profile->core_c50_revision >= 15) && str_is(j,lang,"en");
    MdWriter w = {d->quote,0,sizeof(d->quote),true};
    bool qualified = false;
    if (semantic) {
        md_write(&w,"{\"種別\":\"表\",\"見出し\":[\"意味内容の比較\",\"左\",\"右\"],\"行\":[");
        qualified = compare_meaning_rows(&w,&semantics[0],&semantics[1],(ctx->input_profile->core_c50_revision >= 34),
                                         ctx->knowledge,compare_quantities);
    } else {
        md_write(&w,english ? "{\"種別\":\"表\",\"見出し\":[\"Exact line comparison\",\"Left\",\"Right\"],\"行\":[" :
                             "{\"種別\":\"表\",\"見出し\":[\"行の完全一致\",\"左\",\"右\"],\"行\":[");
        compare_rows(&w,&a,&x,&b,&y,english,(ctx->input_profile->core_c50_revision >= 15));
    }
    md_write(&w,"]}");
    if (!w.ok || w.len > MD_WIRE_CAP-1200) {
        d->quote[0] = '\0';
        *reason = "CHAT_RESOURCE_LIMIT";
    } else {
        d->content_id = ctx->jid;
        d->language_partial = semantic && (qualified || semantics[0].unknown || semantics[1].unknown);
        *reason = d->language_partial ? "CHAT_COMPARED_PARTIAL" : "CHAT_COMPARED";
    }
    return MD_OK;
}

typedef struct {
    const MdRecorded *owner;
    char id[MD_ID_LIMIT+1], leaf[MD_ID_LIMIT+1];
    char choices[CONTEXT_CHOICES][MD_ID_LIMIT+1];
    size_t n, slot;
    bool wants_document, wants_language, wants_condition, wants_message, wants_meaning;
} OpenQuestion;

static const char *identifier_node(const MdJson *j, int i) {
    return nonempty_string(j,i) && md_identifier(j->nodes[i].text,j->nodes[i].text_len) ?
           j->nodes[i].text : NULL;
}

static bool answered_before(const RequestContext *ctx, size_t visible, const char *id) {
    for (size_t i = 0; i < visible; ++i) {
        const MdRecorded *r = &ctx->records[i];
        for (size_t a = 0; a < r->answer_count; ++a)
            if (!strcmp(r->answers[a],id)) return true;
    }
    for (size_t i = 0; i < ctx->part_count; ++i) {
        const MdRecorded *r = &ctx->parts[i];
        for (size_t a = 0; a < r->answer_count; ++a)
            if (!strcmp(r->answers[a],id)) return true;
    }
    return false;
}

static bool question_read(const MdJson *j, int root, const MdRecorded *owner, OpenQuestion *out) {
    int q = field(j,field(j,root,"本体"),"質問");
    const char *id = identifier_node(j,field(j,q,"識別"));
    const char *leaf = identifier_node(j,field(j,root,"識別"));
    int type = field(j,q,"対象種別"), list = field(j,q,"候補");
    if (!id || !leaf || !kind(j,list,MD_JSON_ARRAY) ||
        (!str_is(j,type,"資料") && !str_is(j,type,"判断") && !str_is(j,type,"意味") &&
         !str_is(j,type,"言語") && !str_is(j,type,"文章") && !str_is(j,type,"相談"))) return false;
    *out = (OpenQuestion){0};
    memcpy(out->id,id,strlen(id)+1);
    memcpy(out->leaf,leaf,strlen(leaf)+1);
    out->owner = owner;
    int role = field(j,q,"役割");
    out->slot = str_is(j,role,"比較元") ? 1u : str_is(j,role,"比較先") ? 2u : 0u;
    out->wants_document = str_is(j,type,"資料");
    out->wants_language = str_is(j,type,"言語");
    out->wants_meaning = str_is(j,type,"意味");
    out->wants_message = str_is(j,type,"文章") || str_is(j,type,"相談");
    for (int i = j->nodes[list].child; i >= 0; i = j->nodes[i].next) {
        const char *ref = identifier_node(j,i);
        if (!ref || out->n == CONTEXT_CHOICES) return false;
        memcpy(out->choices[out->n++],ref,strlen(ref)+1);
    }
    return true;
}

static size_t find_questions(const RequestContext *ctx, const char *wanted, bool messages_only,
                              OpenQuestion *question, DecisionDetails *details) {
    size_t visible = ctx->count < ctx->turn ? ctx->count : ctx->turn-1;
    size_t found = 0;
    for (size_t i = visible; i != 0; --i) {
        const MdRecorded *owner = &ctx->records[i-1];
        if (owner->topic_break && !wanted) break;
        if (!owner->wire || owner->cancelled || owner->kind != MD_SAVE_JUDGMENT) continue;
        MdJson j;
        if (!md_json_parse(&j,owner->wire,strlen(owner->wire))) continue;
        int body = field(&j,0,"本体"), result = field(&j,body,"成果"), parts = field(&j,result,"部分");
        int part = kind(&j,parts,MD_JSON_ARRAY) ? j.nodes[parts].child : -1;
        for (;;) {
            int root = part < 0 ? 0 : field(&j,part,"判断");
            OpenQuestion q;
            if (question_read(&j,root,owner,&q) && (!messages_only || q.wants_message) &&
                (!wanted || !strcmp(wanted,q.id)) &&
                !answered_before(ctx,visible,q.id)) {
                if (!found) *question = q;
                if (found < CONTEXT_CHOICES) {
                    memcpy(details->choices[found],q.id,strlen(q.id)+1);
                    ++details->choice_count;
                }
                if (++found > CONTEXT_CHOICES || wanted) return found;
            }
            if (part < 0) break;
            part = j.nodes[part].next;
            if (part < 0) break;
        }
    }
    return found;
}

/* A complete natural request can answer the immediately preceding open
   clarification about an otherwise unbound intent. Keep that relation in the
   judgment state instead of treating the clarification as unrelated text. */
static void bind_pending_intent_answer(RequestContext *ctx,const MdJson *j,int op,
                                      char answer_id[MD_ID_LIMIT+1])
{
    if (!ctx || !ctx->natural_input || !ctx->records || !ctx->count || ctx->count>=ctx->turn ||
        !j || op<0 || !answer_id) return;
    int operation=field(j,op,"演算"), function=field(j,op,"機能");
    if (str_is(j,operation,"未解決") || str_is(j,operation,"話題転換") ||
        str_is(j,operation,"確認回答") || field(j,op,"解釈候補")>=0 ||
        str_is(j,function,"挨拶") || str_is(j,function,"感謝")) return;

    OpenQuestion pending={0};
    DecisionDetails ignored={0};
    if (find_questions(ctx,NULL,false,&pending,&ignored)!=1u || !pending.wants_meaning || pending.n ||
        pending.owner!=&ctx->records[ctx->count-1u]) return;
    memcpy(answer_id,pending.id,strlen(pending.id)+1u);
    ctx->resolves_question=answer_id;
}

static bool dialogue_greeting_from_json(const RequestContext *ctx,const MdJson *j,int op,
                                       MdLanguageGreeting *greeting,bool *source_english) {
    int meaning=field(j,op,"意味"), kind_node=field(j,meaning,"意味種別");
    int greeting_node=field(j,meaning,"挨拶種別"), language_node=field(j,meaning,"原文言語");
    size_t begin,end;
    if (meaning<0 || !kind(j,meaning,MD_JSON_OBJECT) || !object_size(j,meaning,4u) ||
        !str_is(j,kind_node,"挨拶") || !str_is(j,field(j,op,"機能"),"挨拶") ||
        !span_value(j,field(j,meaning,"原文位置"),ctx->source,ctx->source_len,&begin,&end) ||
        begin<ctx->begin || begin>=end || end>ctx->end) return false;
    if (str_is(j,greeting_node,"中立")) *greeting=MD_LANGUAGE_GREETING_NEUTRAL;
    else if (str_is(j,greeting_node,"朝")) *greeting=MD_LANGUAGE_GREETING_MORNING;
    else if (str_is(j,greeting_node,"午後")) *greeting=MD_LANGUAGE_GREETING_AFTERNOON;
    else if (str_is(j,greeting_node,"夜")) *greeting=MD_LANGUAGE_GREETING_EVENING;
    else return false;
    if (str_is(j,language_node,"en")) *source_english=true;
    else if (str_is(j,language_node,"ja")) *source_english=false;
    else return false;
    return true;
}

static MdStatus chat_greeting(const RequestContext *ctx, const MdJson *j, int op,
                              DecisionDetails *d, const char **reason) {
    int target = field(j,op,"参照"), display = field(j,op,"表示"), lang = field(j,display,"言語");
    int meaning=field(j,op,"意味");
    bool thanks = (ctx->input_profile->core_c50_revision >= 13) && str_is(j,field(j,op,"機能"),"感謝");
    bool feedback = thanks && str_is(j,field(j,target,"種別"),"判断");
    if (!object_size(j,op,4u+(size_t)(meaning>=0)) || !object_size(j,target,1) ||
        (thanks && meaning>=0) ||
        (!feedback && !str_is(j,field(j,target,"種別"),"未確定")) || !object_size(j,display,1) ||
        (!str_is(j,lang,"ja") && !str_is(j,lang,"en"))) return MD_REJECTED;
    bool english = str_is(j,lang,"en");
    d->locale = j->nodes[lang].text;
    OpenQuestion pending;
    size_t count = find_questions(ctx,NULL,false,&pending,d);
    d->choice_count = 0;
    MdWriter w = {d->quote,0,sizeof(d->quote),true};
    const MdRecorded *prior = feedback ? latest_judgment(ctx,NULL) : NULL;
    if (prior) use_judgment(d,prior->id);
    char greeting_message[512];
    const char *message;
    if (thanks) {
        message=prior ? (english ? "I'm glad the answer helped. What else would you like to know about it?" :
                                    "先ほどの回答が役に立ったようで何よりです。補足が必要なところはありますか？") :
                        (english ? "You're welcome. What would you like to do next?" :
                                   "どういたしまして。次は何をしましょうか？");
    } else {
        const char *salutation=english ? "Hello." : "こんにちは。";
        MdLanguageGreeting kind=MD_LANGUAGE_GREETING_NEUTRAL;
        bool source_english=false;
        bool recognized=ctx->natural_input && ctx->input_profile->surface.normalized_greeting ?
                        dialogue_greeting_from_json(ctx,j,op,&kind,&source_english) :
                        ctx->source && ctx->begin<=ctx->end &&
                        md_language_greeting(ctx->source+ctx->begin,ctx->end-ctx->begin,&kind,&source_english);
        if (ctx->natural_input && ctx->input_profile->surface.normalized_greeting && !recognized)
            return MD_REJECTED;
        if (recognized) {
            const char *localized=md_language_greeting_text(kind,english);
            if (localized) salutation=localized;
        }
        const char *continuation=count==1 ?
            (english ? "We can pick up the question I asked earlier, or start with something new." :
                       "先ほどの質問から続けることも、新しい話題を始めることもできます。") :
            count>1 ? (english ? "A few questions are still open. Which would you like to return to?" :
                                 "確認待ちの質問がいくつかあります。どの話から続けますか？") :
                       (english ? "What would you like to talk about?" : "今日は何について話しましょうか？");
        int written=snprintf(greeting_message,sizeof(greeting_message),"%s%s%s",salutation,
                             english ? " " : "",continuation);
        if (written<0 || (size_t)written>=sizeof greeting_message) return MD_ERROR;
        message=greeting_message;
    }
    md_write(&w,"{\"種別\":\"文\",\"本文\":");
    md_quote_n(&w,message,strlen(message));
    md_write(&w,"}");
    if (!w.ok) return MD_ERROR;
    *reason = thanks ? "CHAT_ACKNOWLEDGEMENT" : "CHAT_GREETING";
    return MD_OK;
}

static bool conversation_source(const RequestContext *ctx, const MdJson *j, int op, int *lang,
                                size_t *begin, size_t *end) {
    int target = field(j,op,"参照"), display = field(j,op,"表示");
    int meaning = field(j,op,"意味");
    *lang = field(j,display,"言語");
    return object_size(j,op,4u+(size_t)(meaning>=0)) && object_size(j,target,2) &&
           str_is(j,field(j,target,"種別"),"原文") && object_size(j,display,1) &&
           span_value(j,field(j,target,"原文位置"),ctx->source,ctx->source_len,begin,end) &&
           *begin >= ctx->begin && *end == ctx->end;
}

static bool dialogue_tense_from_json(const MdJson *j, int node, MdLanguageObservationTense *out) {
    if (str_is(j,node,"現在")) *out=MD_LANGUAGE_TENSE_PRESENT;
    else if (str_is(j,node,"過去")) *out=MD_LANGUAGE_TENSE_PAST;
    else if (str_is(j,node,"未来")) *out=MD_LANGUAGE_TENSE_FUTURE;
    else return false;
    return true;
}

static bool dialogue_subject_from_json(const MdJson *j, int node, MdLanguageObservationSubject *out) {
    if (str_is(j,node,"未特定")) *out=MD_LANGUAGE_SUBJECT_UNSTATED;
    else if (str_is(j,node,"話者")) *out=MD_LANGUAGE_SUBJECT_SPEAKER;
    else if (str_is(j,node,"話者集団")) *out=MD_LANGUAGE_SUBJECT_SPEAKER_GROUP;
    else if (str_is(j,node,"聞き手")) *out=MD_LANGUAGE_SUBJECT_ADDRESSEE;
    else return false;
    return true;
}

static bool dialogue_span_from_json(const RequestContext *ctx, const MdJson *j, int meaning,
                                    const char *key, size_t begin, size_t end, bool required,
                                    MdChatSpan *out) {
    int node=field(j,meaning,key);
    if (node<0) {
        *out=(MdChatSpan){0};
        return !required;
    }
    size_t first,last;
    if (!span_value(j,node,ctx->source,ctx->source_len,&first,&last) || first<begin ||
        first>=last || last>end) return false;
    *out=(MdChatSpan){first-begin,last-begin};
    return true;
}

static bool dialogue_optional_text(const MdJson *j, int meaning, const char *key, const char **out) {
    int node=field(j,meaning,key);
    *out=node>=0 ? j->nodes[node].text : NULL;
    return node<0 || (kind(j,node,MD_JSON_STRING) && nonempty_string(j,node));
}

static bool read_interaction_meaning(const RequestContext *ctx, const MdJson *j, int op, int lang,
                                    size_t begin, size_t end, MdLanguageInteractionKind expected,
                                    MdLanguageInteraction *out) {
    int meaning=field(j,op,"意味");
    int action=field(j,op,"機能"), kind_node=field(j,meaning,"意味種別");
    int act_node=field(j,meaning,"行為"), subject_node=field(j,meaning,"主語");
    int tense_node=field(j,meaning,"時制"), topic_node=field(j,meaning,"話題");
    int negative_node=field(j,meaning,"否定"), ability_node=field(j,meaning,"能力");
    bool modalities=expected==MD_LANGUAGE_INTERACTION_ACTIVITY &&
                    ctx->input_profile->language.interaction_modalities;
    const char *expected_action=expected==MD_LANGUAGE_INTERACTION_CHECKIN ? "近況照会" :
                                expected==MD_LANGUAGE_INTERACTION_LISTEN ? "会話継続" : "活動共有";
    if (meaning<0 || !kind(j,meaning,MD_JSON_OBJECT) || !str_is(j,kind_node,"会話") ||
        !str_is(j,act_node,expected_action) || !str_is(j,action,expected_action) ||
        !nonempty_string(j,act_node) || !dialogue_subject_from_json(j,subject_node,&out->subject) ||
        !dialogue_tense_from_json(j,tense_node,&out->tense) ||
        !kind(j,topic_node,MD_JSON_STRING)) return false;
    if (str_is(j,topic_node,"任意")) out->topic=MD_LANGUAGE_TOPIC_ANY;
    else if (str_is(j,topic_node,"状態")) out->topic=MD_LANGUAGE_TOPIC_STATE;
    else if (str_is(j,topic_node,"活動")) out->topic=MD_LANGUAGE_TOPIC_ACTIVITY;
    else if (str_is(j,topic_node,"明示")) out->topic=MD_LANGUAGE_TOPIC_EXPLICIT;
    else return false;
    const char *time=NULL, *label=NULL, *label_english=NULL;
    if (!dialogue_optional_text(j,meaning,"時点",&time) ||
        !dialogue_optional_text(j,meaning,"ラベル",&label) ||
        !dialogue_optional_text(j,meaning,"ラベル英語",&label_english)) return false;
    size_t fields=5u+(modalities ? 2u : 0u);
    if (modalities &&
        ((!kind(j,negative_node,MD_JSON_TRUE) && !kind(j,negative_node,MD_JSON_FALSE)) ||
         (!kind(j,ability_node,MD_JSON_TRUE) && !kind(j,ability_node,MD_JSON_FALSE)))) return false;
    const char *const text_keys[]={"時点","ラベル","ラベル英語"};
    for (size_t i=0;i<sizeof text_keys/sizeof *text_keys;++i)
        if (field(j,meaning,text_keys[i])>=0) ++fields;
    const char *const span_keys[]={"主語位置","対象位置","相手位置","時点位置"};
    for (size_t i=0;i<sizeof span_keys/sizeof *span_keys;++i)
        if (field(j,meaning,span_keys[i])>=0) ++fields;
    if (!object_size(j,meaning,fields) ||
        !dialogue_span_from_json(ctx,j,meaning,"主語位置",begin,end,false,&out->subject_source) ||
        !dialogue_span_from_json(ctx,j,meaning,"対象位置",begin,end,false,&out->term_source) ||
        !dialogue_span_from_json(ctx,j,meaning,"相手位置",begin,end,false,&out->counterpart_source) ||
        !dialogue_span_from_json(ctx,j,meaning,"時点位置",begin,end,false,&out->time_source) ||
        (!str_is(j,lang,"en") && !str_is(j,lang,"ja"))) return false;
    out->kind=expected;
    out->source=(MdChatSpan){0,end-begin};
    out->source_english=str_is(j,lang,"en");
    out->negative=modalities && kind(j,negative_node,MD_JSON_TRUE);
    out->ability=modalities && kind(j,ability_node,MD_JSON_TRUE);
    out->time=time;
    out->label=label;
    out->label_english=label_english;
    return true;
}

static bool read_observation_meaning(const RequestContext *ctx, const MdJson *j, int op, int lang,
                                    size_t begin, size_t end, MdLanguageObservation *out) {
    int meaning=field(j,op,"意味");
    int action=field(j,op,"機能"), kind_node=field(j,meaning,"意味種別");
    int action_node=field(j,meaning,"行為"), class_node=field(j,meaning,"分類");
    int state_node=field(j,meaning,"状態"), english_node=field(j,meaning,"状態英語");
    int subject_node=field(j,meaning,"主語"), tense_node=field(j,meaning,"時制");
    int negative_node=field(j,meaning,"否定");
    size_t fields=9u;
    if (field(j,meaning,"時点")>=0) ++fields;
    if (field(j,meaning,"主語位置")>=0) ++fields;
    if (field(j,meaning,"時点位置")>=0) ++fields;
    if (meaning<0 || !kind(j,meaning,MD_JSON_OBJECT) || !str_is(j,kind_node,"状態") ||
        !str_is(j,action_node,"近況共有") || !str_is(j,action,"近況共有") ||
        !dialogue_subject_from_json(j,subject_node,&out->subject) ||
        !dialogue_tense_from_json(j,tense_node,&out->tense) ||
        !nonempty_string(j,state_node) || !nonempty_string(j,english_node) ||
        (!kind(j,negative_node,MD_JSON_TRUE) && !kind(j,negative_node,MD_JSON_FALSE)) ||
        (!str_is(j,lang,"en") && !str_is(j,lang,"ja"))) return false;
    if (str_is(j,class_node,"体調")) out->kind=MD_LANGUAGE_STATE_WELLBEING;
    else if (str_is(j,class_node,"気分")) out->kind=MD_LANGUAGE_STATE_MOOD;
    else if (str_is(j,class_node,"仕事量")) out->kind=MD_LANGUAGE_STATE_WORKLOAD;
    else if (str_is(j,class_node,"準備")) out->kind=MD_LANGUAGE_STATE_READINESS;
    else return false;
    if (!object_size(j,meaning,fields) ||
        !dialogue_span_from_json(ctx,j,meaning,"主語位置",begin,end,false,&out->subject_source) ||
        !dialogue_span_from_json(ctx,j,meaning,"述語位置",begin,end,true,&out->predicate_source) ||
        !dialogue_span_from_json(ctx,j,meaning,"時点位置",begin,end,false,&out->time_source) ||
        !dialogue_optional_text(j,meaning,"時点",&out->time)) return false;
    out->state=j->nodes[state_node].text;
    out->state_english=j->nodes[english_node].text;
    out->negative=kind(j,negative_node,MD_JSON_TRUE);
    out->source=(MdChatSpan){0,end-begin};
    out->source_english=str_is(j,lang,"en");
    return true;
}

static bool write_conversation_origin(MdWriter *w, const char *origin, size_t begin, size_t end) {
    char position[92];
    int n = snprintf(position,sizeof(position),",\"原文位置\":{\"開始\":%zu,\"終了\":%zu}",begin,end);
    if (n < 1 || (size_t)n >= sizeof(position)) return false;
    md_write(w,",\"資料ID\":");
    md_quote_n(w,origin,strlen(origin));
    md_write(w,position);
    return w->ok;
}


static void conversation_excerpt(char out[257], const char *source, size_t bytes);
static bool write_conversation_event(DecisionDetails *details,const char *act,const char *kind,
                                    const char *topic,const char *focus,const char *statement,
                                    const char *reply_focus,const MdLanguageInteraction *interaction,
                                    const MdLanguageObservation *observation,
                                    const char *role_source,size_t role_source_bytes,
                                    const char *origin,size_t begin,size_t end);

static MdStatus chat_observation(const RequestContext *ctx, const MdJson *j, int op,
                                 DecisionDetails *d, const char **reason) {
    int lang;
    size_t begin, end;
    if (!conversation_source(ctx,j,op,&lang,&begin,&end)) return MD_REJECTED;

    MdLanguageObservation observation={0};
    const char *source = ctx->source+begin;
    bool recognized = ctx->natural_input && ctx->input_profile->surface.normalized_dialogue ?
                      read_observation_meaning(ctx,j,op,lang,begin,end,&observation) :
                      (ctx->input_profile->core_c50_revision >= 18 ? md_language_observe_dialogue(source,end-begin,NULL,&observation) :
                                                         md_language_observe(source,end-begin,NULL,&observation));
    if (!recognized || !str_is(j,lang,observation.source_english ? "en" : "ja")) return MD_REJECTED;

    bool english = observation.source_english;
    if (ctx->input_profile->surface.normalized_dialogue) {
        char statement[257] = {0}, predicate[257] = {0};
        if (!observation.state || !observation.state_english) return MD_ERROR;
        conversation_excerpt(statement,source,end-begin);
        if (observation.predicate_source.begin>=observation.predicate_source.end ||
            observation.predicate_source.end>end-begin) return MD_ERROR;
        conversation_excerpt(predicate,source+observation.predicate_source.begin,
                             observation.predicate_source.end-observation.predicate_source.begin);
        if (!statement[0] || !predicate[0] ||
            !write_conversation_event(d,"近況","状態",observation.state,predicate,
                                      statement,NULL,NULL,&observation,NULL,0u,ctx->oid,begin,end))
            return MD_ERROR;
        d->locale = j->nodes[lang].text;
        d->observation_begin = begin;
        d->observation_end = end;
        *reason = "CHAT_OBSERVATION";
        return MD_OK;
    } else {
        char message[640] = "";
        MdWriter reply = {message,0,sizeof(message),true};
        /* Keep the response contract of saved input versions. */
        static const struct {
            MdLanguageObservationKind kind;
            const char *en, *ja;
        } openings[] = {
            {MD_LANGUAGE_STATE_WELLBEING,
             "Would it help to talk about how you've been feeling physically?",
             "体の調子について、気になることがあれば聞かせてください。"},
            {MD_LANGUAGE_STATE_MOOD,
             "Would you like to talk about what brought up that feeling?",
             "その気持ちについて、話せるところから聞かせてください。"},
            {MD_LANGUAGE_STATE_WORKLOAD,
             "Would you like to talk through what's been on your mind about your schedule?",
             "予定や抱えていることを、一緒に整理しましょうか？"},
            {MD_LANGUAGE_STATE_READINESS,
             "What are you getting ready for?",
             "何に向けた準備か、よければ聞かせてください。"}
        };
        const char *opening = NULL;
        for (size_t i = 0; i < sizeof openings / sizeof openings[0]; ++i) {
            if (openings[i].kind != observation.kind) continue;
            opening = english ? openings[i].en : openings[i].ja;
            break;
        }
        if (!opening || !observation.state_english) return MD_ERROR;
        if (observation.negative) {
            if (english) {
                md_write(&reply,"You said you ");
                md_write(&reply,observation.tense == MD_LANGUAGE_TENSE_PAST ? "didn't feel " :
                               observation.tense == MD_LANGUAGE_TENSE_FUTURE ? "won't feel " : "don't feel ");
                md_write(&reply,observation.state_english);
                md_write(&reply,". ");
            }
            opening = english ? "Is there anything about how you do feel that you'd like to share?" :
                                "どんな調子か、もう少し聞いてもいいですか？";
        } else if (observation.tense == MD_LANGUAGE_TENSE_FUTURE) {
            opening = english ? "What are you expecting from that situation?" :
                                "これからのことについて、よければもう少し聞かせてください。";
        } else if (english) {
            md_write(&reply,"You mentioned feeling ");
            md_write(&reply,observation.state_english);
            md_write(&reply,". ");
        } else if (observation.kind == MD_LANGUAGE_STATE_WELLBEING &&
                   (!strcmp(observation.state,"疲労") || !strcmp(observation.state,"眠気"))) {
            opening = observation.tense == MD_LANGUAGE_TENSE_PAST ?
                      "疲れのこと、話したいことがあれば聞かせてください。" :
                      "少し休める時間はありそうですか？ 話したいことがあれば聞かせてください。";
        } else if (observation.kind == MD_LANGUAGE_STATE_MOOD &&
                   (!strcmp(observation.state,"喜び") || !strcmp(observation.state,"安心"))) {
            opening = "よかったですね。どんなことがあったのか、よければ聞かせてください。";
        }
        md_write(&reply,opening);
        if (!reply.ok) return MD_ERROR;

        d->locale = j->nodes[lang].text;
        MdWriter w = {d->quote,0,sizeof(d->quote),true};
        md_write(&w,"{\"種別\":\"文\",\"本文\":");
        md_quote_n(&w,message,reply.len);
        if ((ctx->input_profile->core_c50_revision >= 18) && !write_conversation_origin(&w,ctx->oid,begin,end)) return MD_ERROR;
        d->observation_begin = begin;
        d->observation_end = end;
        md_write(&w,"}");
        if (!w.ok) return MD_ERROR;
        *reason = "CHAT_OBSERVATION";
        return MD_OK;
    }
}

static void conversation_excerpt(char out[257], const char *source, size_t bytes) {
    if (!source || !bytes) return;
    bool truncated = bytes > 256u;
    size_t count = truncated ? 253u : bytes;
    if (truncated)
        while (count && ((unsigned char)source[count] & 0xc0u) == 0x80u) --count;
    if (!truncated && source[count-1u] == '.') --count;
    else if (!truncated && source[count-1u] == '!') --count;
    else if (!truncated && count >= sizeof("。")-1u &&
             !memcmp(source+count-(sizeof("。")-1u),"。",sizeof("。")-1u))
        count -= sizeof("。")-1u;
    memcpy(out,source,count);
    if (truncated) {
        memcpy(out+count,"…",sizeof("…")-1u);
        count += sizeof("…")-1u;
    }
    out[count] = '\0';
}

typedef struct {
    const char *judgment;
    char origin[MD_ID_LIMIT+1], excerpt[257], reply_focus[257];
    char state[257], state_english[257], time[64];
    MdLanguageObservationSubject subject;
    MdLanguageObservationTense tense;
    size_t begin, end;
    bool activity, has_observation, observation_negative, ambiguous;
} ConversationReport;

static bool conversation_report_copy_text(const MdJson *j,int object,const char *key,
                                          char *out,size_t capacity,bool required) {
    if (!out || !capacity) return false;
    out[0]='\0';
    int value=field(j,object,key);
    if (value<0) return !required;
    if (j->nodes[value].kind!=MD_JSON_STRING || !j->nodes[value].text ||
        j->nodes[value].text_len>=capacity ||
        memchr(j->nodes[value].text,'\0',j->nodes[value].text_len) ||
        (required && !j->nodes[value].text_len)) return false;
    memcpy(out,j->nodes[value].text,j->nodes[value].text_len);
    out[j->nodes[value].text_len]='\0';
    return true;
}

static bool conversation_report_details(const MdJson *j,int block,ConversationReport *report) {
    int frame=field(j,block,"会話記述");
    if (report->activity &&
        !conversation_report_copy_text(j,frame,"返信焦点",report->reply_focus,
                                       sizeof report->reply_focus,false)) return false;
    if (!str_is(j,field(j,block,"発話行為"),"近況") ||
        !str_is(j,field(j,frame,"種類"),"状態")) return true;
    int subject=field(j,frame,"主語"), tense=field(j,frame,"時制"), negative=field(j,frame,"否定");
    if (subject<0 || tense<0 || negative<0 ||
        (!kind(j,negative,MD_JSON_TRUE) && !kind(j,negative,MD_JSON_FALSE)) ||
        !conversation_report_copy_text(j,frame,"状態",report->state,sizeof report->state,true) ||
        !conversation_report_copy_text(j,frame,"状態英語",report->state_english,
                                       sizeof report->state_english,true) ||
        !conversation_report_copy_text(j,frame,"時点",report->time,sizeof report->time,false)) return false;
    if (str_is(j,subject,"話者")) report->subject=MD_LANGUAGE_SUBJECT_SPEAKER;
    else if (str_is(j,subject,"話者集団")) report->subject=MD_LANGUAGE_SUBJECT_SPEAKER_GROUP;
    else if (str_is(j,subject,"聞き手")) report->subject=MD_LANGUAGE_SUBJECT_ADDRESSEE;
    else if (str_is(j,subject,"未特定")) report->subject=MD_LANGUAGE_SUBJECT_UNSTATED;
    else return false;
    if (str_is(j,tense,"過去")) report->tense=MD_LANGUAGE_TENSE_PAST;
    else if (str_is(j,tense,"未来")) report->tense=MD_LANGUAGE_TENSE_FUTURE;
    else if (str_is(j,tense,"現在")) report->tense=MD_LANGUAGE_TENSE_PRESENT;
    else return false;
    report->observation_negative=kind(j,negative,MD_JSON_TRUE);
    report->has_observation=true;
    return true;
}

static int conversation_event_block(const MdJson *j,int body) {
    int state=field(j,body,"状態"), adoption=field(j,body,"採否");
    bool response=str_is(j,state,"応答");
    bool adopted=str_is(j,state,"回答確定") && str_is(j,adoption,"採用");
    if (!response && !adopted) return -1;
    int blocks=field(j,body,"成果ブロック");
    if (!kind(j,blocks,MD_JSON_ARRAY) || children(j,blocks)!=1u) return -1;
    int block=j->nodes[blocks].child;
    if (!str_is(j,field(j,block,"種別"),"会話")) return -1;
    int frame=field(j,block,"会話記述");
    if (!kind(j,frame,MD_JSON_OBJECT)) return -1;
    int event_kind=field(j,frame,"種類"), act=field(j,block,"発話行為");
    if (str_is(j,event_kind,"活動") && str_is(j,act,"活動")) return block;
    if (response && str_is(j,event_kind,"状態") && str_is(j,act,"近況")) return block;
    return -1;
}

static bool conversation_report_from_source(ConversationReport *report,const char *source,size_t source_bytes,
                                            size_t begin,size_t end,const char *origin,
                                            const char *judgment,bool activity)
{
    if (!report || !source || begin>=end || end>source_bytes || !origin || !*origin ||
        strlen(origin)>MD_ID_LIMIT || !judgment || !*judgment || strlen(judgment)>MD_ID_LIMIT ||
        !md_utf8_valid(source+begin,end-begin) || memchr(source+begin,'\0',end-begin)) return false;
    report->begin=begin;
    report->end=end;
    report->activity=activity;
    report->judgment=judgment;
    memcpy(report->origin,origin,strlen(origin)+1u);
    conversation_excerpt(report->excerpt,source+begin,end-begin);
    return true;
}

static bool is_conversation_report(const MdJson *j, int body) {
    return conversation_event_block(j,body)>=0;
}

static void conversation_report_iterator_init(ConversationReportIterator *iterator,const MdJson *j) {
    if (!iterator) return;
    *iterator=(ConversationReportIterator){.json=j,.next_part=-1,.root_body=-1};
    if (!j) return;
    int body=field(j,0,"本体");
    if (is_conversation_report(j,body)) {
        iterator->root_body=body;
        iterator->root_pending=true;
        return;
    }
    int parts=md_judgment_parts(j,0);
    if (parts>=0) iterator->next_part=j->nodes[parts].child;
}

static int conversation_report_iterator_next_body(ConversationReportIterator *iterator) {
    if (!iterator || !iterator->json) return -1;
    if (iterator->root_pending) {
        iterator->root_pending=false;
        return iterator->root_body;
    }
    while (iterator->next_part>=0) {
        int part=iterator->next_part;
        iterator->next_part=iterator->json->nodes[part].next;
        int candidate=field(iterator->json,field(iterator->json,part,"判断"),"本体");
        if (is_conversation_report(iterator->json,candidate)) return candidate;
    }
    return -1;
}

static int conversation_report_body(const MdJson *j) {
    ConversationReportIterator iterator;
    conversation_report_iterator_init(&iterator,j);
    int first=conversation_report_iterator_next_body(&iterator);
    if (first<0) return -1;
    return conversation_report_iterator_next_body(&iterator)<0 ? first : -2;
}

static bool describe_report(const MdJson *j, int body, const char *source, size_t bytes,
                            const char *origin, const char *judgment, ConversationReport *report) {
    int blocks = field(j,body,"成果ブロック");
    if (!kind(j,blocks,MD_JSON_ARRAY) || children(j,blocks) != 1) return false;
    int block = j->nodes[blocks].child;
    bool legacy = field(j,block,"資料ID") < 0;
    size_t begin,end;
    if (!origin || !str_is(j,field(j,legacy ? body : block,legacy ? "原文参照" : "資料ID"),origin) ||
        !span_value(j,field(j,legacy ? body : block,"原文位置"),source,bytes,
                    &begin,&end)) return false;
    int frame=field(j,block,"会話記述");
    return conversation_report_from_source(report,source,bytes,begin,end,origin,judgment,
                                           str_is(j,field(j,frame,"種類"),"活動")) &&
           conversation_report_details(j,block,report);
}

static bool archived_observation_report(const MdScope *scope, const MdRecorded *record,
                                        ConversationReport *report) {
    MdJson origin;
    const char *wire = record->observation_origin;
    if (!md_json_parse(&origin,wire,strlen(wire))) return false;
    const char *id = identifier_node(&origin,field(&origin,0,"識別"));
    int raw = field(&origin,field(&origin,0,"本体"),"原文");
    if (!id || !header(&origin,"原文",id,scope) || !nonempty_string(&origin,raw) ||
        record->observation_begin >= record->observation_end ||
        record->observation_end > origin.nodes[raw].text_len || !record->observation_id[0]) return false;
    return conversation_report_from_source(report,origin.nodes[raw].text,origin.nodes[raw].text_len,
                                           record->observation_begin,record->observation_end,
                                           id,record->observation_id,false);
}

static MdStatus recent_conversation_report(const RequestContext *ctx, ConversationReport *report) {
    MdJson saved;
    size_t nearest = 0;
    for (size_t i = 0; i < ctx->part_count; ++i) {
        const MdRecorded *prior = &ctx->parts[i];
        const char *wire = md_record_wire(prior);
        if (prior->cancelled || !wire) continue;
        if (!md_json_parse(&saved,wire,strlen(wire)) ||
            !header(&saved,"判断",prior->id,ctx->scope)) return MD_ERROR;
        int body = conversation_report_body(&saved);
        if (body < 0) continue;
        ConversationReport candidate = {0};
        if (!describe_report(&saved,body,ctx->source,ctx->source_len,ctx->oid,prior->id,&candidate))
            return MD_ERROR;
        if (candidate.end <= ctx->begin && candidate.end > nearest) {
            *report = candidate;
            nearest = candidate.end;
        }
    }
    if (nearest) return MD_OK;

    size_t visible = ctx->count < ctx->turn ? ctx->count : ctx->turn-1;
    for (size_t i = visible; i != 0; --i) {
        const MdRecorded *prior = &ctx->records[i-1];
        if (prior->topic_break) break;
        if (!prior->cancelled && prior->observation_origin)
            return archived_observation_report(ctx->scope,prior,report) ? MD_OK : MD_ERROR;
        const char *wire = md_record_wire(prior);
        if (prior->cancelled || prior->kind != MD_SAVE_JUDGMENT || !wire || !prior->origin_wire) continue;
        if (!md_json_parse(&saved,wire,strlen(wire)) ||
            !header(&saved,"判断",prior->id,ctx->scope)) return MD_ERROR;
        int body = conversation_report_body(&saved);
        if (body == -2) { report->ambiguous = true; return MD_OK; }
        if (body < 0) {
            if (prior->active) break;
            continue;
        }
        MdJson origin;
        if (!md_json_parse(&origin,prior->origin_wire,strlen(prior->origin_wire))) return MD_ERROR;
        const char *id = identifier_node(&origin,field(&origin,0,"識別"));
        int raw = field(&origin,field(&origin,0,"本体"),"原文");
        if (!id || !header(&origin,"原文",id,ctx->scope) || !nonempty_string(&origin,raw)) return MD_ERROR;
        if (!describe_report(&saved,body,origin.nodes[raw].text,origin.nodes[raw].text_len,id,prior->id,report))
            *report = (ConversationReport){0};
        return MD_OK;
    }
    return MD_OK;
}

static bool write_conversation_event(DecisionDetails *details,const char *act,const char *kind,
                                     const char *topic,const char *focus,const char *statement,
                                     const char *reply_focus,const MdLanguageInteraction *interaction,
                                     const MdLanguageObservation *observation,
                                     const char *role_source,size_t role_source_bytes,
                                     const char *origin,size_t begin,size_t end)
{
    if (!details || !act || !*act || !kind || !*kind || !topic || !*topic || !focus || !*focus ||
        !statement || !*statement || !origin || begin>=end || (interaction && observation) ||
        (interaction && interaction->role_count>MD_CHAT_SEMANTIC_ROLE_LIMIT) ||
        (interaction && interaction->role_count && (!role_source || !role_source_bytes))) return false;
    MdWriter w={details->quote,0,sizeof details->quote,true};
    md_write(&w,"{\"種別\":\"会話\",\"発話行為\":");
    md_quote_n(&w,act,strlen(act));
    md_write(&w,",\"会話記述\":{\"種類\":");
    md_quote_n(&w,kind,strlen(kind));
    md_write(&w,",\"話題\":");
    md_quote_n(&w,topic,strlen(topic));
    md_write(&w,",\"焦点\":");
    md_quote_n(&w,focus,strlen(focus));
    md_write(&w,",\"発話\":");
    md_quote_n(&w,statement,strlen(statement));
    if (reply_focus) {
        md_write(&w,",\"返信焦点\":");
        md_quote_n(&w,reply_focus,strlen(reply_focus));
    }
    if (interaction || observation) {
        MdLanguageObservationTense tense = interaction ? interaction->tense : observation->tense;
        const char *tense_text=tense==MD_LANGUAGE_TENSE_PAST ? "過去" :
                               tense==MD_LANGUAGE_TENSE_FUTURE ? "未来" : "現在";
        md_write(&w,",\"時制\":");
        md_quote_n(&w,tense_text,strlen(tense_text));
        bool negative = interaction ? interaction->negative : observation->negative;
        md_write(&w,negative ? ",\"否定\":true" : ",\"否定\":false");
    }
    if (interaction) {
        if (interaction->predicate_id && interaction->role_count) {
            md_write(&w,",\"述語ID\":");
            md_quote_n(&w,interaction->predicate_id,strlen(interaction->predicate_id));
        }
        if (interaction->role_count) {
            md_write(&w,",\"意味役割\":[");
            for (size_t i=0;i<interaction->role_count;++i) {
                const MdLanguageEventRole *role=&interaction->roles[i];
                const char *name=md_language_semantic_role_name(role->role);
                if (!name || role->source.begin>=role->source.end ||
                    role->source.end>role_source_bytes) return false;
                if (i) md_write(&w,",");
                md_write(&w,"{\"役割\":");
                md_quote_n(&w,name,strlen(name));
                md_write(&w,",\"値\":");
                md_quote_n(&w,role_source+role->source.begin,role->source.end-role->source.begin);
                md_write(&w,",\"位置\":");
                dialogue_position(&w,role->source.begin,role->source.end);
                md_write(&w,"}");
            }
            md_write(&w,"]");
        }
        md_write(&w,interaction->ability ? ",\"能力\":true" : ",\"能力\":false");
        if (interaction->time) {
            md_write(&w,",\"時点\":");
            md_quote_n(&w,interaction->time,strlen(interaction->time));
        }
        if (interaction->label) {
            md_write(&w,",\"述語ラベル\":");
            md_quote_n(&w,interaction->label,strlen(interaction->label));
        }
        if (interaction->label_english) {
            md_write(&w,",\"述語ラベル英語\":");
            md_quote_n(&w,interaction->label_english,strlen(interaction->label_english));
        }
    } else if (observation) {
        if (!observation->state || !observation->state_english) return false;
        const char *subject=observation->subject==MD_LANGUAGE_SUBJECT_SPEAKER ? "話者" :
                            observation->subject==MD_LANGUAGE_SUBJECT_SPEAKER_GROUP ? "話者集団" :
                            observation->subject==MD_LANGUAGE_SUBJECT_ADDRESSEE ? "聞き手" :
                            observation->subject==MD_LANGUAGE_SUBJECT_UNSTATED ? "未特定" : NULL;
        if (!subject) return false;
        md_write(&w,",\"主語\":");
        md_quote_n(&w,subject,strlen(subject));
        if (observation->time) {
            md_write(&w,",\"時点\":");
            md_quote_n(&w,observation->time,strlen(observation->time));
        }
        md_write(&w,",\"状態\":");
        md_quote_n(&w,observation->state,strlen(observation->state));
        md_write(&w,",\"状態英語\":");
        md_quote_n(&w,observation->state_english,strlen(observation->state_english));
    }
    md_write(&w,"}");
    if (!write_conversation_origin(&w,origin,begin,end)) return false;
    md_write(&w,"}");
    return w.ok;
}

static MdStatus chat_interaction(const RequestContext *ctx, const MdJson *j, int op,
                                 MdLanguageInteractionKind expected, DecisionDetails *d,
                                 const char **reason) {
    int lang;
    size_t begin, end;
    MdLanguageInteraction act={0};
    if (!conversation_source(ctx,j,op,&lang,&begin,&end) ||
        !(ctx->natural_input && ctx->input_profile->surface.normalized_dialogue ?
          read_interaction_meaning(ctx,j,op,lang,begin,end,expected,&act) :
          (md_language_interact(ctx->source+begin,end-begin,&ctx->input_profile->language,&act) &&
           act.kind==expected)) ||
        !str_is(j,lang,act.source_english ? "en" : "ja")) return MD_REJECTED;
    const bool english = act.source_english;
    d->locale = j->nodes[lang].text;
    ConversationReport report = {0};
    if (act.kind == MD_LANGUAGE_INTERACTION_LISTEN) {
        MdStatus read = recent_conversation_report(ctx,&report);
        if (read != MD_OK) return read;
        if (report.judgment && (act.topic == MD_LANGUAGE_TOPIC_EXPLICIT ||
            (act.topic == MD_LANGUAGE_TOPIC_STATE && report.activity) ||
            (act.topic == MD_LANGUAGE_TOPIC_ACTIVITY && !report.activity)))
            report = (ConversationReport){.ambiguous = true};
    }

    if (act.kind == MD_LANGUAGE_INTERACTION_ACTIVITY) {
        char excerpt[257]={0},focus[257]={0},counterpart[257]={0};
        const char *source=ctx->source+begin;
        size_t source_bytes=end-begin;
        conversation_excerpt(excerpt,source,source_bytes);
        const char *topic=excerpt,*focus_text=excerpt,*reply_focus=NULL;
        if (act.term_source.begin<act.term_source.end && act.term_source.end<=source_bytes) {
            conversation_excerpt(focus,source+act.term_source.begin,act.term_source.end-act.term_source.begin);
            if (focus[0]) {
                topic=focus_text=focus;
                reply_focus=focus_text;
            }
        } else if (act.label) {
            topic=focus_text=act.label;
            reply_focus=focus_text;
        }
        if (act.counterpart_source.begin<act.counterpart_source.end &&
            act.counterpart_source.end<=source_bytes) {
            conversation_excerpt(counterpart,source+act.counterpart_source.begin,
                                 act.counterpart_source.end-act.counterpart_source.begin);
            if (counterpart[0]) reply_focus=counterpart;
        }
        *reason="CHAT_ACTIVITY";
        return write_conversation_event(d,"活動","活動",topic,focus_text,excerpt,reply_focus,
                                        &act,NULL,source,source_bytes,ctx->oid,begin,end) ? MD_OK : MD_ERROR;
    }
    if (act.kind == MD_LANGUAGE_INTERACTION_LISTEN && report.judgment) {
        use_judgment(d,report.judgment);
        *reason="CHAT_CONTINUED";
        if (!report.activity && report.has_observation) {
            MdLanguageObservation observation={
                .subject=report.subject,.tense=report.tense,.state=report.state,
                .time=report.time[0] ? report.time : NULL,
                .state_english=report.state_english,.negative=report.observation_negative
            };
            const char *focus=english ? report.state_english : report.state;
            return write_conversation_event(d,"近況","状態",report.state,focus,
                                            report.excerpt,NULL,NULL,&observation,NULL,0u,
                                            report.origin,report.begin,report.end) ? MD_OK : MD_ERROR;
        }
        return write_conversation_event(d,"活動",report.activity ? "活動" : "状態",
                                        report.excerpt,report.excerpt,report.excerpt,
                                        report.reply_focus[0] ? report.reply_focus : NULL,NULL,NULL,
                                        NULL,0u,report.origin,report.begin,report.end) ? MD_OK : MD_ERROR;
    }

    const char *prompt;
    char text[800] = {0};
    MdWriter message = {text,0,sizeof(text),true};
    if (act.kind == MD_LANGUAGE_INTERACTION_CHECKIN) {
        prompt = english ? "I’m here and ready to talk. How are things going for you?" :
                           "お話しできます。最近はいかがですか？";
        *reason = "CHAT_CHECKIN";
    } else {
        prompt = report.ambiguous ?
            (english ? "Which earlier topic would you like to talk about?" :
                       "どの話題を続けたいですか？") :
            (english ? "I’m listening. What would you like to talk about?" :
                       "聞かせてください。どんなことから話しましょうか？");
        *reason = "CHAT_CONTINUATION_NEEDS_TOPIC";
    }
    md_write(&message,prompt);
    if (!message.ok) return MD_ERROR;

    MdWriter output = {d->quote,0,sizeof(d->quote),true};
    md_write(&output,"{\"種別\":\"文\",\"本文\":");
    md_quote_n(&output,text,message.len);
    md_write(&output,"}");
    return output.ok ? MD_OK : MD_ERROR;
}

static bool question_id(const char *judgment, char out[MD_ID_LIMIT+1]) {
    if (strncmp(judgment,"judgment-",9) || strlen(judgment) > MD_ID_LIMIT) return false;
    memcpy(out,"question-",9);
    memcpy(out+9,judgment+9,strlen(judgment+9)+1);
    return true;
}

static MdStatus rerun_reference(const RequestContext *ctx, const OpenQuestion *ref,
                                const char *selected, const char *replacement_from,
                                char decision[MD_WIRE_CAP], MdChange *change) {
    if (!ref->owner->origin_wire || !ref->owner->request_wire) return MD_ERROR;
    MdJson previous, origin;
    const char *old_origin = ref->owner->origin_wire, *old_request = ref->owner->request_wire;
    if (!md_json_parse(&origin,old_origin,strlen(old_origin)) ||
        !md_json_parse(&previous,old_request,strlen(old_request))) return MD_ERROR;
    int input = field(&origin,field(&origin,0,"本体"),"原文");
    const char *origin_id = identifier_node(&origin,field(&origin,0,"識別"));
    const char *request_id = identifier_node(&previous,field(&previous,0,"識別"));
    if (!origin_id || !request_id || !kind(&origin,input,MD_JSON_STRING)) return MD_ERROR;
    RequestContext rerun = *ctx;
    rerun.answer = ref->id[0] ? ref->id : NULL;
    rerun.bound_slot = ref->slot;
    rerun.replacement_from = replacement_from;
    rerun.corrected_id = replacement_from ? ref->leaf : NULL;
    rerun.bound_id = ref->wants_language || ref->wants_condition ? NULL : selected;
    rerun.bound_meaning = ref->wants_meaning;
    rerun.bound_locale = ref->wants_language ? selected : NULL;
    rerun.bound_condition = ref->wants_condition ? selected : NULL;
    rerun.condition_owner = (ctx->input_profile->core_c50_revision >= 4) && ref->wants_condition ? ref->leaf : NULL;
    rerun.bound_document = ref->wants_document;
    rerun.answer_origin = ctx->oid;
    rerun.oid = origin_id;
    rerun.qid = request_id;
    rerun.source = origin.nodes[input].text;
    rerun.source_len = origin.nodes[input].text_len;
    /* A condition change keeps the original conversational lookup window.
       Its explicitly selected replacement remains visible in the full state. */
    if (ref->wants_condition) rerun.turn = (size_t)(ref->owner-ctx->records)+1;
    rerun.effect_access = NULL;
    rerun.web_access = NULL;
    int branch = field(&previous,0,"本体");
    int inputs = field(&previous,0,"依存");
    if (strcmp(ref->owner->id,ref->leaf)) {
        const char *dot = strchr(ref->leaf,'.');
        if (!dot) return MD_ERROR;
        int parts = field(&previous,field(&previous,branch,"操作"),"部分");
        if (!kind(&previous,parts,MD_JSON_ARRAY)) return MD_ERROR;
        branch = previous.nodes[parts].child;
        while (branch >= 0 && !str_is(&previous,field(&previous,branch,"部分ID"),dot+1))
            branch = previous.nodes[branch].next;
        if (branch < 0) return MD_ERROR;
        inputs = field(&previous,branch,"依存");
    }
    int action = field(&previous,branch,"操作"), name = field(&previous,action,"演算");
    bool review_follow=(ctx->input_profile->surface.c70_revision >= 59) && !ref->wants_condition && !ref->wants_document &&
                       selected && str_is(&previous,name,"資料項目比較") &&
                       str_is(&previous,field(&previous,action,"選択"),"前回比較");
    bool pure_guarded_action = (ctx->input_profile->core_c50_revision >= 4) && ref->wants_condition &&
        (str_is(&previous,name,"複合") || str_is(&previous,name,"関係照会") ||
         str_is(&previous,name,"知識参照"));
    bool message_follow = ref->wants_message && str_is(&previous,name,"会話文脈更新");
    bool meaning_follow = ref->wants_meaning && str_is(&previous,name,"未解決") &&
                         field(&previous,action,"解釈候補")>=0;
    if (!str_is(&previous,name,"会話") && !str_is(&previous,name,"加算") &&
        !str_is(&previous,name,"減算") && !str_is(&previous,name,"乗算") &&
        !str_is(&previous,name,"引用") && !pure_guarded_action && !review_follow &&
        !message_follow && !meaning_follow)
        return MD_REJECTED;
    if (!span_value(&previous,field(&previous,branch,"原文位置"),rerun.source,rerun.source_len,
                    &rerun.begin,&rerun.end)) return MD_ERROR;
    return evaluate_operation(&rerun,&previous,field(&previous,branch,"目的"),field(&previous,branch,"対象"),
                              field(&previous,branch,"条件参照"),field(&previous,branch,"制約"),
                              action,inputs,decision,change);
}

static MdStatus resume_question(const RequestContext *ctx, const MdJson *j, int op,
                                 DecisionDetails *d, MdChange *change, const char **reason,
                                 char decision[MD_WIRE_CAP], bool *completed) {
    int ref = field(j,op,"質問ID"), opt = field(j,op,"番号"), pick = field(j,op,"選択");
    const char *wanted = identifier_node(j,ref);
    bool numeric = opt >= 0;
    if (!object_size(j,op,2u+(ref >= 0 ? 1u : 0u)+(numeric ? 1u : 0u)) ||
        (ref >= 0 && !wanted) || !kind(j,pick,MD_JSON_OBJECT)) return MD_REJECTED;
    OpenQuestion question;
    size_t count = find_questions(ctx,wanted,false,&question,d);
    if (!count || count > 1) {
        *reason = count ? "DIALOGUE_MULTIPLE_QUESTIONS" : "DIALOGUE_QUESTION_MISSING";
        d->context_ambiguous = count > 1;
        return MD_OK;
    }
    d->choice_count = 0;
    if (question.wants_message) {
        DraftMessage message = {.source=ctx->source,.origin_id=ctx->oid,.bytes=ctx->source_len};
        int type = field(j,pick,"種別");
        if (!(ctx->input_profile->core_c50_revision >= 4) || numeric || !object_size(j,pick,2) ||
            (!str_is(j,type,"原文") && !str_is(j,type,"話題")) ||
            !span_value(j,field(j,pick,"原文位置"),ctx->source,ctx->source_len,&message.begin,&message.end) ||
            message.begin < ctx->begin || message.end > ctx->end) {
            *reason = "DIALOGUE_SELECTION_INVALID";
            return MD_OK;
        }
        RequestContext supplied = *ctx;
        supplied.draft_message = &message;
        MdStatus st = rerun_reference(&supplied,&question,NULL,NULL,decision,change);
        if (st == MD_OK) *completed = true;
        return st;
    }
    const char *selected = NULL;
    if (numeric) {
        size_t ordinal;
        if (!str_is(j,field(j,pick,"種別"),"未確定") ||
            !nonnegative_index(j,opt,question.n,&ordinal) || ordinal == 0) {
            *reason = "DIALOGUE_SELECTION_INVALID";
            return MD_OK;
        }
        selected = question.choices[ordinal-1];
    } else {
        int type = field(j,pick,"種別");
        if (question.wants_language && str_is(j,type,"言語") && object_size(j,pick,2))
            selected = identifier_node(j,field(j,pick,"値"));
        else if (!question.wants_language && object_size(j,pick,2) &&
                 str_is(j,type,question.wants_meaning ? "意味" : question.wants_document ? "資料" : "判断"))
            selected = identifier_node(j,field(j,pick,"識別"));
        if (selected && question.n) {
            size_t i = 0;
            while (i < question.n && strcmp(question.choices[i],selected)) ++i;
            if (i == question.n) selected = NULL;
        }
        if (!selected) { *reason = "DIALOGUE_SELECTION_INVALID"; return MD_OK; }
    }
    MdStatus st = rerun_reference(ctx,&question,selected,NULL,decision,change);
    if (st == MD_OK) *completed = true;
    return st;
}

static MdStatus resume_natural_message(const RequestContext *ctx, const OpenQuestion *question,
                                       char decision[MD_WIRE_CAP], MdChange *change) {
    if (!question || !question->wants_message || !ctx->source ||
        ctx->begin >= ctx->end || ctx->end > ctx->source_len) return MD_REJECTED;
    DraftMessage message = {.source=ctx->source,.origin_id=ctx->oid,.bytes=ctx->source_len,
                            .begin=ctx->begin,.end=ctx->end};
    RequestContext supplied = *ctx;
    supplied.draft_message = &message;
    return rerun_reference(&supplied,question,NULL,NULL,decision,change);
}

static bool judgment_uses_source(const MdJson *j, int root, const char *id, bool document) {
    int list = field(j,root,"依存");
    if (!kind(j,list,MD_JSON_ARRAY)) return false;
    for (int i = j->nodes[list].child; i >= 0; i = j->nodes[i].next)
        if (str_is(j,field(j,i,"対象ID"),id) && str_is(j,field(j,i,"役割"),document ? "根拠" : "判断"))
            return true;
    return false;
}

static MdStatus correct_condition(const RequestContext *ctx, const MdJson *j, int op,
                                  int from, int to, const char **reason, char decision[MD_WIRE_CAP],
                                  MdChange *change, bool *completed) {
    const char *leaf = identifier_node(j,field(j,op,"判断ID"));
    const char *old = identifier_node(j,field(j,from,"識別"));
    const char *replacement = identifier_node(j,field(j,to,"識別"));
    if (!(ctx->input_profile->core_c50_revision >= 3) || !object_size(j,op,4) || !object_size(j,from,2) ||
        !object_size(j,to,2) || !leaf || !old || !replacement ||
        !str_is(j,field(j,to,"種別"),"条件")) return MD_REJECTED;
    if ((ctx->input_profile->core_c50_revision >= 4) && ctx->parts) {
        *reason = "DIALOGUE_CORRECTION_UNAVAILABLE";
        return MD_OK;
    }
    if (!strcmp(old,replacement)) { *reason = "DIALOGUE_CORRECTION_UNCHANGED"; return MD_OK; }

    size_t visible = ctx->count < ctx->turn ? ctx->count : ctx->turn-1;
    const MdRecorded *new_condition = record_by_id(ctx->records,visible,replacement);
    if (!new_condition || new_condition->kind != MD_SAVE_CONDITION) {
        *reason = "DIALOGUE_CORRECTION_TARGET_MISSING";
        return MD_OK;
    }
    size_t n = parent_length(leaf);
    const MdRecorded *owner = NULL;
    for (size_t i = 0; i < visible; ++i) {
        const MdRecorded *record = &ctx->records[i];
        if (record->kind == MD_SAVE_JUDGMENT && !record->cancelled && record->origin_wire &&
            record->request_wire && strlen(record->id) == n && !memcmp(record->id,leaf,n)) {
            owner = record;
            break;
        }
    }
    if (!owner) { *reason = "DIALOGUE_CORRECTION_TARGET_MISSING"; return MD_OK; }
    if (leaf[n]) {
        MdJson prior;
        const char *wire = md_record_wire(owner);
        if (!wire || !md_json_parse(&prior,wire,strlen(wire))) return MD_ERROR;
        int parts = field(&prior,field(&prior,field(&prior,0,"本体"),"成果"),"部分");
        bool found = false;
        if (kind(&prior,parts,MD_JSON_ARRAY))
            for (int p = prior.nodes[parts].child; p >= 0; p = prior.nodes[p].next)
                if (str_is(&prior,field(&prior,field(&prior,p,"判断"),"識別"),leaf)) {
                    found = true;
                    break;
                }
        if (!found) { *reason = "DIALOGUE_CORRECTION_TARGET_MISSING"; return MD_OK; }
    }

    OpenQuestion ref = {0};
    ref.owner = owner;
    ref.wants_condition = true;
    memcpy(ref.leaf,leaf,strlen(leaf)+1);
    MdStatus result = rerun_reference(ctx,&ref,replacement,old,decision,change);
    if (result == MD_REJECTED) {
        *reason = "DIALOGUE_CORRECTION_UNAVAILABLE";
        return MD_OK;
    }
    if (result == MD_OK) {
        if ((ctx->input_profile->core_c50_revision >= 4)) {
            change->kind = MD_REVISE_JUDGMENT;
            change->track_judgment = false;
            memcpy(change->condition_revision.leaf,leaf,strlen(leaf)+1);
            memcpy(change->condition_revision.from,old,strlen(old)+1);
            memcpy(change->condition_revision.to,replacement,strlen(replacement)+1);
        }
        *completed = true;
    }
    return result;
}

static MdStatus correct_reference(const RequestContext *ctx, const MdJson *j, int op,
                                  const char **reason, char decision[MD_WIRE_CAP], MdChange *change,
                                  bool *completed) {
    int from = field(j,op,"元対象"), to = field(j,op,"選択");
    if (str_is(j,field(j,from,"種別"),"条件"))
        return correct_condition(ctx,j,op,from,to,reason,decision,change,completed);
    bool document = str_is(j,field(j,from,"種別"),"資料");
    bool judgment = str_is(j,field(j,from,"種別"),"判断");
    int old_node = field(j,from,"識別");
    const char *old = identifier_node(j,old_node);
    const char *replacement = identifier_node(j,field(j,to,"識別"));
    if (!object_size(j,op,3) || !object_size(j,to,2) || !replacement ||
        (!document && !judgment) ||
        (document && !str_is(j,field(j,to,"種別"),"資料")) ||
        (judgment && !str_is(j,field(j,to,"種別"),"判断"))) return MD_REJECTED;
    if (old_node >= 0) {
        if (!object_size(j,from,2) || !old) return MD_REJECTED;
    } else {
        if (!object_size(j,from,1) || !judgment) return MD_REJECTED;
        const MdRecorded *prior = latest_judgment(ctx,NULL);
        old = prior ? prior->id : NULL;
        if (!old) { *reason = "DIALOGUE_CORRECTION_TARGET_MISSING"; return MD_OK; }
    }
    if (!strcmp(old,replacement)) { *reason = "DIALOGUE_CORRECTION_UNCHANGED"; return MD_OK; }
    if (document) {
        MdJson saved;
        MdDocumentView view;
        const MdRecorded *doc = NULL;
        MdStatus st = find_document(ctx,replacement,&saved,&view,&doc);
        if (st != MD_OK) return st;
        if (!doc || !doc->active) { *reason = "DIALOGUE_CORRECTION_TARGET_MISSING"; return MD_OK; }
    } else if (!latest_judgment(ctx,replacement)) {
        *reason = "DIALOGUE_CORRECTION_TARGET_MISSING";
        return MD_OK;
    }
    size_t visible = ctx->count < ctx->turn ? ctx->count : ctx->turn-1;
    for (size_t i = visible; i; --i) {
        const MdRecorded *r = &ctx->records[i-1];
        if (r->topic_break) break;
        if (!r->active || !r->origin_wire || !r->request_wire || !r->wire || r->kind != MD_SAVE_JUDGMENT)
            continue;
        MdJson result;
        if (!md_json_parse(&result,r->wire,strlen(r->wire))) return MD_ERROR;
        int product = field(&result,field(&result,0,"本体"),"成果"), parts = field(&result,product,"部分");
        int p = kind(&result,parts,MD_JSON_ARRAY) ? result.nodes[parts].child : -1;
        int match = -1;
        for (;;) {
            int root = p < 0 ? 0 : field(&result,p,"判断");
            if (str_is(&result,field(&result,field(&result,root,"本体"),"状態"),"回答確定") &&
                judgment_uses_source(&result,root,old,document)) {
                if (match >= 0) { *reason = "DIALOGUE_CORRECTION_AMBIGUOUS"; return MD_OK; }
                match = root;
            }
            if (p < 0 || (p=result.nodes[p].next) < 0) break;
        }
        if (match < 0) continue;
        const char *leaf = identifier_node(&result,field(&result,match,"識別"));
        if (!leaf) return MD_ERROR;
        OpenQuestion ref = {0};
        ref.owner = r;
        ref.wants_document = document;
        memcpy(ref.leaf,leaf,strlen(leaf)+1);
        MdStatus st = rerun_reference(ctx,&ref,replacement,old,decision,change);
        if (st != MD_REJECTED) {
            if (st == MD_OK) *completed = true;
            return st;
        }
        *reason = "DIALOGUE_CORRECTION_UNAVAILABLE";
        return MD_OK;
    }
    *reason = "DIALOGUE_CORRECTION_TARGET_MISSING";
    return MD_OK;
}

static int result_artifact(const MdJson *j, int blocks)
{
    if (!kind(j,blocks,MD_JSON_ARRAY)) return -1;
    int selected = -1;
    for (int item = j->nodes[blocks].child; item >= 0; item = j->nodes[item].next) {
        int asset = field(j,field(j,item,"値"),"成果資材");
        if (asset < 0) continue;
        if (selected >= 0) return -2;
        selected = asset;
    }
    return selected;
}


static void set_artifact_send(const RequestContext *ctx,MdArtifactFormat format,
                              const void *data,size_t size,MdChange *change)
{
    change->effect_format=format;
    change->effect_payload_ref=data;
    change->effect_bytes=size;
    change->effect=MD_EFFECT_SEND;
    change->effect_access=ctx->effect_access;
}

static MdStatus export_recorded_artifact(const RequestContext *ctx,const MdRecorded *producer,
                                          MdArtifactFormat format,MdChange *change,const char **reason)
{
    if (ctx->effect_access->replay_preflight) return MD_REJECTED;
    set_artifact_send(ctx,format,producer->binary,producer->binary_size,change);
    *reason="EFFECT_INTENT";
    return MD_OK;
}

static MdStatus choose_result_export(const RequestContext *ctx, const MdJson *j, int op,
                                      DecisionDetails *details, MdChange *change, const char **reason)
{
    int selection = field(j,op,"保存成果"), id = field(j,selection,"識別");
    if (!object_size(j,op,2) || !object_size(j,selection,id < 0 ? 1u : 2u) ||
        !str_is(j,field(j,selection,"種別"),"判断") || (id >= 0 && !identifier_node(j,id)))
        return MD_REJECTED;
    if (ctx->parts) {
        *reason = "EFFECT_SEPARATE_REQUEST_REQUIRED";
        return MD_OK;
    }
    if (!ctx->effect_access) {
        *reason = "EFFECT_AUTHORITY_REQUIRED";
        return MD_OK;
    }
    if ((ctx->input_profile->surface.c70_revision >= 3)) details->effect_preflight = ctx->effect_access->boundary;
    const char *wanted = id < 0 ? NULL : j->nodes[id].text;
    size_t horizon = chat_judgment_horizon(ctx,wanted);
    const MdRecorded *prior = wanted ? ((ctx->input_profile->surface.c70_revision >= 4) ? explanation_record(ctx,wanted) :
                                                     latest_judgment(ctx,wanted)) :
        (horizon ? &ctx->records[horizon-1u] : NULL);
    if (!prior || !prior->active || prior->kind != MD_SAVE_JUDGMENT || prior->topic_break) {
        (void)preserve_chat_dependency(ctx,wanted,details);
        *reason = "EFFECT_RESULT_UNAVAILABLE";
        return MD_OK;
    }
    MdJson saved;
    const char *wire = md_record_wire(prior);
    if (!md_json_parse(&saved,wire,strlen(wire)) || !header(&saved,"判断",prior->id,ctx->scope))
        return MD_ERROR;
    int leaf = (ctx->input_profile->surface.c70_revision >= 4) && wanted && strcmp(prior->id,wanted) ?
               explanation_leaf(ctx,&saved,wanted,details) : 0;
    int body = field(&saved,leaf,"本体"), result = field(&saved,body,"成果");
    int blocks = field(&saved,body,"成果ブロック"), grounding = field(&saved,body,"知識照会");
    int math = field(&saved,body,"換算根拠");
    use_judgment(details,leaf > 0 ? wanted : prior->id);
    if (!kind(&saved,result,MD_JSON_OBJECT) ||
        !str_is(&saved,field(&saved,body,"状態"),"回答確定") ||
        !str_is(&saved,field(&saved,body,"採否"),"採用")) {
        *reason = "EFFECT_RESULT_UNAVAILABLE";
        return MD_OK;
    }
    if ((ctx->input_profile->surface.c70_revision >= 47) && leaf==0 && str_is(&saved,field(&saved,body,"理由"),"SPEECH_OUTPUT_READY")) {
        int contents=-1;
        int output=report_descriptor(&saved,body,&contents,speech_output_name);
        if (!verify_output_descriptor(prior,&saved,output,MD_WAVE_OUTPUT_LIMIT) ||
            !md_artifact_valid(MD_ARTIFACT_WAV,prior->binary,prior->binary_size)) {
            *reason="EFFECT_RESULT_UNAVAILABLE";
            return MD_OK;
        }
        return export_recorded_artifact(ctx,prior,MD_ARTIFACT_WAV,change,reason);
    }
    if ((ctx->input_profile->surface.c70_revision >= 46) && leaf==0 && str_is(&saved,field(&saved,body,"理由"),"DOCUMENT_LINE_SEARCHED")) {
        int contents=-1;
        int output=report_descriptor(&saved,body,&contents,md_document_search_report_name);
        if (!verify_binary_descriptor(prior,&saved,output) ||
            !md_artifact_valid(MD_ARTIFACT_JSONL,prior->binary,prior->binary_size)) {
            *reason="EFFECT_RESULT_UNAVAILABLE";
            return MD_OK;
        }
        return export_recorded_artifact(ctx,prior,MD_ARTIFACT_JSONL,change,reason);
    }
    if ((ctx->input_profile->surface.c70_revision >= 21) && leaf==0) {
        int contents=-1;
        int output=report_descriptor(&saved,body,&contents,math_report_name);
        const MdRecorded *producer=prior;
        if (output<0) {
            int reference=field(&saved,contents,"記録参照");
            if (str_is(&saved,field(&saved,reference,"名称"),math_report_name)) {
                output=reference;
                const char *original=identifier_node(&saved,field(&saved,contents,"元判断"));
                producer=original ? record_by_id(ctx->records,ctx->count,original) : NULL;
                if (producer && producer>=prior) producer=NULL;
            }
        }
        if (output>=0) {
            MdJson index;
            int operation=field(&saved,contents,"演算");
            if (!producer || !producer->active || producer->cancelled || producer->kind!=MD_SAVE_JUDGMENT ||
                !nonempty_string(&saved,operation) ||
                !verify_math_report(producer,&saved,output,saved.nodes[operation].text,&index) ||
                !md_artifact_valid(MD_ARTIFACT_JSONL,producer->binary,producer->binary_size)) {
                *reason="EFFECT_RESULT_UNAVAILABLE";
                return MD_OK;
            }
            if (producer!=prior) use_judgment(details,producer->id);
            return export_recorded_artifact(ctx,producer,MD_ARTIFACT_JSONL,change,reason);
        }
    }
    int asset = (ctx->input_profile->surface.c70_revision >= 4) ? result_artifact(&saved,blocks) : -1;
    if (asset != -1) {
        if (asset < 0) {
            *reason = "EFFECT_RESULT_UNAVAILABLE";
            return MD_OK;
        }
        if (!read_artifact(&saved,asset,&change->effect_format,
                           change->effect_payload,&change->effect_bytes)) return MD_ERROR;
        if (ctx->effect_access->replay_preflight) return MD_REJECTED;
        change->effect = MD_EFFECT_SEND;
        change->effect_access = ctx->effect_access;
        *reason = "EFFECT_INTENT";
        return MD_OK;
    }
    if ((ctx->input_profile->surface.c70_revision >= 10) && leaf==0 && kind(&saved,blocks,MD_JSON_ARRAY) &&
        str_is(&saved,field(&saved,body,"理由"),"GRAPHICS_ARTIFACT_READY")) {
        int first=saved.nodes[blocks].child;
        int value=field(&saved,first,"値");
        int output=field(&saved,value,"記録出力");
        if (output>=0 && kind(&saved,field(&saved,value,"図表定義"),MD_JSON_OBJECT) &&
            str_is(&saved,field(&saved,output,"名称"),"chart.svg")) {
            size_t bytes;
            char digest[65];
            if (!prior->binary || !nonnegative_index(&saved,field(&saved,output,"バイト数"),
                                                     MD_BINARY_OUTPUT_LIMIT,&bytes) ||
                bytes!=prior->binary_size || !md_artifact_valid(MD_ARTIFACT_SVG,prior->binary,bytes) ||
                !md_artifact_sha256(prior->binary,bytes,digest) ||
                !str_is(&saved,field(&saved,output,"SHA256"),digest)) {
                *reason="EFFECT_RESULT_UNAVAILABLE";
                return MD_OK;
            }
            return export_recorded_artifact(ctx,prior,MD_ARTIFACT_SVG,change,reason);
        }
    }
    MdWriter payload = {change->effect_payload,0,MD_EFFECT_CONTENT_CAP,true};
    md_write(&payload,"{\"判断ID\":");
    md_quote_n(&payload,prior->id,strlen(prior->id));
    md_write(&payload,",\"成果\":");
    md_write_json(&payload,&saved,result);
    if (kind(&saved,blocks,MD_JSON_ARRAY)) {
        md_write(&payload,",\"成果ブロック\":");
        md_write_json(&payload,&saved,blocks);
    }
    if (kind(&saved,grounding,MD_JSON_OBJECT)) {
        md_write(&payload,",\"知識照会\":");
        md_write_json(&payload,&saved,grounding);
    }
    if (kind(&saved,math,MD_JSON_ARRAY)) {
        md_write(&payload,",\"換算根拠\":");
        md_write_json(&payload,&saved,math);
    }
    md_write(&payload,"}\n");
    if (!payload.ok) {
        change->effect_payload[0] = '\0';
        *reason = "EFFECT_RESULT_LIMIT";
        return MD_OK;
    }
    if (ctx->effect_access->replay_preflight) return MD_REJECTED;
    change->effect = MD_EFFECT_SEND;
    change->effect_access = ctx->effect_access;
    *reason = "EFFECT_INTENT";
    return MD_OK;
}

static MdStatus choose_effect(const RequestContext *ctx, const MdJson *j, int op,
                              int purpose, int target, MdChange *change) {
    if (ctx->parts || !str_is(j,purpose,"外部作用") || !str_is(j,target,"出力受渡し"))
        return MD_REJECTED;
    int method = field(j,op,"演算");
    bool lookup = str_is(j,method,"作用照合");
    int content = field(j,op,lookup ? "作用ID" : "内容");
    int cancel = field(j,op,"取消");
    if (!object_size(j,op,cancel >= 0 && !lookup ? 3u : 2u) || !nonempty_string(j,content) ||
        (cancel >= 0 && !kind(j,cancel,MD_JSON_TRUE) && !kind(j,cancel,MD_JSON_FALSE)))
        return MD_REJECTED;
    size_t n = j->nodes[content].text_len;
    const char *text = j->nodes[content].text;
    if (lookup ? !md_identifier(text,n) : n >= MD_EFFECT_CONTENT_CAP) return MD_REJECTED;
    if (!ctx->effect_access || !ctx->effect_access->id ||
        (lookup && strcmp(ctx->effect_access->id,text))) return MD_OK;
    change->effect = lookup ? MD_EFFECT_LOOKUP :
                     kind(j,cancel,MD_JSON_TRUE) ? MD_EFFECT_CANCEL : MD_EFFECT_SEND;
    change->effect_access = ctx->effect_access;
    if (!lookup) memcpy(change->effect_payload,text,n+1);
    return MD_OK;
}

static bool claim_edge(const MdJson *j, int edge, const char *role, const char *id) {
    return object_size(j,edge,2) && str_is(j,field(j,edge,"役割"),role) &&
           str_is(j,field(j,edge,"対象ID"),id);
}

static bool received_claim(const MdScope *scope, const MdRecorded *records, size_t count,
                           const MdJson *j, int body, MdRelDocument *ref) {
    if (!md_rel_web_evidence(j,body,ref)) return false;
    int dependencies = field(j,0,"依存");
    if (!kind(j,dependencies,MD_JSON_ARRAY)) return false;
    int edge = j->nodes[dependencies].child;
    if (!claim_edge(j,edge,"原典",ref->id)) return false;
    edge = j->nodes[edge].next;
    for (int i = j->nodes[ref->conditions].child; i >= 0; i = j->nodes[i].next) {
        const char *id = j->nodes[i].text;
        const MdRecorded *r = record_by_id(records,count,id);
        if (!r || r->kind != MD_SAVE_CONDITION ||
            !claim_edge(j,edge,"適用条件",id)) return false;
        edge = j->nodes[edge].next;
    }
    if (edge >= 0) return false;

    const MdRecorded *r = record_by_id(records,count,ref->id);
    if (!r || !r->wire || r->kind != MD_SAVE_EVIDENCE) return false;
    MdJson source;
    if (!md_json_parse(&source,r->wire,strlen(r->wire)) || !header(&source,"根拠",ref->id,scope))
        return false;
    int metadata = field(&source,0,"本体");
    int media = field(&source,field(&source,metadata,"資料"),"媒体");
    MdDocumentView view;
    return str_is(&source,field(&source,metadata,"情報源区分"),"外部取得") &&
           (str_is(&source,media,"application/json") || str_is(&source,media,"text/plain")) &&
           md_document_read(&source,&view) &&
           md_rel_web_claim_matches(j,body,ref,view.text->text,view.text->text_len);
}

static bool core_turn_valid(size_t turn) {
    return turn > 0 && turn <= MD_MAX_TURNS;
}

MdStatus md_core_reevaluate(const MdScope *scope, size_t turn, const MdInput *input,
                            const MdRecorded *records, size_t count, const char *prior,
                            const MdChangedJudgments *changed, char decision[MD_WIRE_CAP],
                            MdChange *change) {
    char oid[MD_ID_LIMIT + 1], qid[MD_ID_LIMIT + 1], pid[MD_ID_LIMIT + 1], jid[MD_ID_LIMIT + 1];
    if (!scope || !input || !decision || !change) return MD_ERROR;
    *change = (MdChange){0};
    decision[0] = '\0';
    if (!core_turn_valid(turn) || count > MD_MAX_TURNS || (count && !records)) return MD_REJECTED;
    if (!md_make_id(oid,"origin",turn) || !md_make_id(qid,"request",turn) ||
        !md_make_id(pid,"process",turn) || !md_make_id(jid,"judgment",turn)) return MD_ERROR;
    MdJson j;
    if (!md_json_parse(&j,input->origin,strlen(input->origin)) || !header(&j,"原文",oid,scope))
        return MD_ERROR;
    int body = field(&j,0,"本体");
    int raw = field(&j,body,"原文");
    if (!kind(&j,raw,MD_JSON_STRING) || !str_is(&j,field(&j,body,"主体"),scope->actor)) return MD_ERROR;
    size_t source_len = j.nodes[raw].text_len;
    bool natural_discourse=str_is(&j,field(&j,body,"入力種別"),"自然文");
    int version = field(&j,body,"入力版");
    MdInputGrammar grammar = nonempty_string(&j,version) ?
        md_input_grammar_from_version(j.nodes[version].text) : MD_INPUT_LEGACY;
    MdInputProfile input_profile=md_input_profile(grammar);
    if (source_len != input->source_len || memcmp(j.nodes[raw].text,input->source,source_len))
        return MD_ERROR;
    if (!md_json_parse(&j,input->request,strlen(input->request))) return MD_REJECTED;
    if (str_is(&j,field(&j,0,"種別"),"条件")) {
        char cid[MD_ID_LIMIT + 1];
        if (!md_make_id(cid,"condition",turn)) return MD_ERROR;
        MdTruth validation;
        if (!header(&j,"条件",cid,scope) || !object_size(&j,0,5) ||
            !object_size(&j,field(&j,0,"本体"),1) ||
            !md_condition_eval(&j,field(&j,field(&j,0,"本体"),"式"),NULL,NULL,
                               input->knowledge,&validation))
            return MD_REJECTED;
        if (input->condition_replaces) {
            size_t length=strlen(input->condition_replaces);
            const MdRecorded *old=record_by_id(records,count,input->condition_replaces);
            if (!md_identifier(input->condition_replaces,length) || !old ||
                old->kind!=MD_SAVE_CONDITION) return MD_REJECTED;
            memcpy(change->replaces,input->condition_replaces,length+1u);
        }
        change->kind = MD_SAVE_CONDITION;
        memcpy(change->id,cid,strlen(cid)+1);
        return make_judgment(scope,jid,cid,pid,oid,NULL,"回答確定","CONDITION_REGISTERED",
                             0,source_len,NULL,change,&j,-1,MD_TRUTH_TRUE,NULL,NULL,NULL,decision) ? MD_OK : MD_ERROR;
    }
    if (str_is(&j,field(&j,0,"種別"),"根拠")) {
        char eid[MD_ID_LIMIT+1];
        if (!md_make_id(eid,"evidence",turn)) return MD_ERROR;
        int eb = field(&j,0,"本体");
        if (!header(&j,"根拠",eid,scope)) return MD_REJECTED;
        if (str_is(&j,field(&j,eb,"情報源区分"),"外部取得")) {
            MdRelDocument source;
            if (!object_size(&j,0,6) || !received_claim(scope,records,count,&j,eb,&source))
                return MD_REJECTED;
            change->kind = MD_SAVE_EVIDENCE;
            change->relation_revision = true;
            memcpy(change->id,eid,strlen(eid)+1);
            DecisionDetails details = {0};
            details.document_id = source.id;
            return make_judgment(scope,jid,eid,pid,oid,&details,"回答確定","WEB_CLAIM_REGISTERED",
                                 0,source_len,NULL,change,&j,-1,MD_TRUTH_TRUE,NULL,NULL,NULL,decision)
                ? MD_OK : MD_ERROR;
        }
        int anchors=field(&j,0,"依存");
        const MdRecorded *anchor=NULL;
        if (anchors>=0) {
            if (!natural_discourse || input_profile.surface.c70_revision<7u || turn<2 || turn-1>count ||
                !object_size(&j,0,6) || !kind(&j,anchors,MD_JSON_ARRAY) || children(&j,anchors)!=1 ||
                !str_is(&j,field(&j,eb,"認識種別"),"仮定")) return MD_REJECTED;
            int edge=j.nodes[anchors].child;
            MdJson previous;
            int prior_subject=prior_discourse_subject(scope,records,turn-1u,&previous,&anchor);
            int bound=discourse_subject(&j,field(&j,eb,"命題"));
            if (prior_subject<0 || !anchor || !object_size(&j,edge,2) ||
                !str_is(&j,field(&j,edge,"対象ID"),anchor->id) ||
                !str_is(&j,field(&j,edge,"役割"),anchor->kind==MD_SAVE_EVIDENCE ? "根拠" : "判断")) return MD_REJECTED;
            const char *key=field(&previous,prior_subject,"識別")>=0 ? "識別" : "表記";
            int name=field(&previous,prior_subject,key);
            if (!nonempty_string(&previous,name) || !str_is(&j,field(&j,bound,key),previous.nodes[name].text)) return MD_REJECTED;
        } else if (!object_size(&j,0,5)) return MD_REJECTED;
        if (str_is(&j,field(&j,eb,"情報源区分"),"資料入力")) {
            MdDocumentView document;
            if (!md_document_read(&j,&document)) return MD_REJECTED;
            bool unreadable=false;
            if (document.has_confidence) {
                MdJson origin;
                unsigned confidence;
                if (input_profile.surface.c70_revision<43u || document.projection>=0 || !document.source ||
                    !md_json_parse(&origin,input->origin,strlen(input->origin))) return MD_REJECTED;
                int provenance=field(&origin,0,"本体");
                if (!str_is(&origin,field(&origin,provenance,"入力種別"),"資料本文") ||
                    !md_document_confidence_node(&origin,field(&origin,provenance,"信頼度"),&confidence) ||
                    confidence!=document.confidence ||
                    !str_is(&origin,field(&origin,provenance,"資料名称"),document.label->text) ||
                    !str_is(&origin,field(&origin,provenance,"出所"),document.source->text) ||
                    document.text->text_len!=source_len ||
                    memcmp(document.text->text,input->source,source_len)) return MD_REJECTED;
            }
            if (document.projection >= 0) {
                MdJson origin;
                MdDocumentProjection physical, projected;
                if (!md_json_parse(&origin,input->origin,strlen(input->origin))) return MD_REJECTED;
                int provenance = field(&origin,0,"本体");
                if (!str_is(&origin,field(&origin,provenance,"入力種別"),"資料本文") ||
                    !md_document_projection_read(&origin,field(&origin,provenance,"資料構造"),&physical) ||
                    !md_document_projection_read(&j,document.projection,&projected) ||
                    strcmp(physical.sha256,projected.sha256) || physical.page_number != projected.page_number ||
                    physical.page_count != projected.page_count || physical.page_status != projected.page_status ||
                    physical.external_text_bytes != projected.external_text_bytes ||
                    (projected.external_text_bytes && (source_len || document.text->text_len)) ||
                    memcmp(&physical.ocr,&projected.ocr,sizeof physical.ocr) ||
                    (physical.part!=NULL)!=(projected.part!=NULL) ||
                    (physical.part && (strcmp(physical.part,projected.part) ||
                      physical.first_row != projected.first_row || physical.last_row != projected.last_row ||
                      physical.first_column != projected.first_column || physical.last_column != projected.last_column)))
                    return MD_REJECTED;
                unreadable=md_document_projection_unreadable(&projected);
            }
            change->kind = MD_SAVE_EVIDENCE;
            memcpy(change->id,eid,strlen(eid)+1);
            return make_judgment(scope,jid,eid,pid,oid,NULL,"回答確定",
                                 unreadable ? "DOCUMENT_UNREADABLE_REGISTERED" : "DOCUMENT_REGISTERED",
                                 0,source_len,NULL,change,&j,-1,MD_TRUTH_TRUE,NULL,NULL,NULL,decision)
                ? MD_OK : MD_ERROR;
        }
        if (!str_is(&j,field(&j,eb,"情報源区分"),"明示入力") ||
            !str_is(&j,field(&j,eb,"認識種別"),"仮定")) return MD_REJECTED;
        int correction = field(&j,eb,"訂正対象");
        bool numeric = numeric_material(&j,eb);
        if (!numeric && !md_rel_material_valid(&j,eb)) return MD_REJECTED;
        if (correction >= 0) {
            if (!nonempty_string(&j,correction) ||
                !md_identifier(j.nodes[correction].text,j.nodes[correction].text_len))
                return MD_REJECTED;
            const char *old_id = j.nodes[correction].text;
            const MdRecorded *old = record_by_id(records,count,old_id);
            if (!old || old->kind != MD_SAVE_EVIDENCE ||
                !same_material_target(scope,old,&j,eb,numeric)) return MD_REJECTED;
            memcpy(change->replaces,old_id,j.nodes[correction].text_len+1);
        }
        change->kind = MD_SAVE_EVIDENCE;
        change->relation_revision = correction >= 0 || !numeric;
        memcpy(change->id,eid,strlen(eid)+1);
        const char *reason = correction >= 0 ? "ASSUMPTION_CORRECTED" :
                             numeric ? "ASSUMPTION_REGISTERED" : "RELATION_MATERIAL_REGISTERED";
        DecisionDetails binding={0};
        if (anchor) {
            if (anchor->kind==MD_SAVE_EVIDENCE) binding.source_ids[0]=anchor->id;
            else use_judgment(&binding,anchor->id);
        }
        return make_judgment(scope,jid,eid,pid,oid,anchor ? &binding : NULL,"回答確定",reason,
                             0,source_len,NULL,change,&j,-1,MD_TRUTH_TRUE,NULL,NULL,NULL,decision) ? MD_OK : MD_ERROR;
    }
    if (!header(&j,"要求",qid,scope)) return MD_REJECTED;

    body = field(&j,0,"本体");
    int deps = field(&j,0,"依存"), named_pid = field(&j,body,"処理ID");
    int purpose = field(&j,body,"目的"), target = field(&j,body,"対象");
    int conditions = field(&j,body,"条件参照"), constraint = field(&j,body,"制約");
    int span = field(&j,body,"原文位置"), op = field(&j,body,"操作");
    size_t begin, end;
    if (!object_size(&j,0,deps >= 0 ? 6u : 5u) ||
        !str_is(&j,named_pid,pid) || !str_is(&j,field(&j,body,"原文参照"),oid) ||
        !str_is(&j,field(&j,body,"主語"),scope->actor) || !nonempty_string(&j,purpose) ||
        !nonempty_string(&j,target) || !kind(&j,conditions,MD_JSON_ARRAY) ||
        !kind(&j,constraint,MD_JSON_OBJECT) || !kind(&j,op,MD_JSON_OBJECT) ||
        !object_size(&j,span,2) ||
        !nonnegative_index(&j,field(&j,span,"開始"),source_len,&begin) ||
        !nonnegative_index(&j,field(&j,span,"終了"),source_len,&end) || begin >= end ||
        !object_size(&j,body,9) ||
        ((unsigned char)input->source[begin] & 0xc0u) == 0x80u ||
        (end < source_len && ((unsigned char)input->source[end] & 0xc0u) == 0x80u))
        return MD_REJECTED;

    if (natural_discourse && input_profile.discourse_reference_binding &&
        (str_is(&j,field(&j,op,"演算"),"代名詞提示") || str_is(&j,field(&j,op,"演算"),"代名詞照会")))
        return make_judgment(scope,jid,qid,pid,oid,NULL,"確認待ち","DISCOURSE_RELATION_SUBJECT_UNRESOLVED",
                             begin,end,NULL,change,&j,-1,MD_TRUTH_UNKNOWN,NULL,NULL,NULL,decision) ? MD_OK : MD_ERROR;
    ArchivedCsvViews csv_views={0};
    char resolved_question[MD_ID_LIMIT+1]={0};
    RequestContext context = {
        .scope = scope, .records = records, .count = count, .rechecking = input->rechecking,
        .effect_access = input->effect_access, .knowledge = input->knowledge,
        .jid = jid, .qid = qid, .pid = pid, .oid = oid, .begin = begin, .end = end, .turn = turn,
        .source = input->source, .source_len = source_len, .natural_input = natural_discourse,
        .web_access = input->web_access, .compound_web = input->compound_web,
        .web_disclosure = input->web_disclosure, .reference_time = input->reference_time,
        .grammar = grammar, .input_profile=&input_profile, .speech_port = input->speech_port,
        .csv_text = input_profile.surface.c70_revision >= 41u ? MD_CSV_UTF8_TEXT : MD_CSV_LEGACY_TEXT,
        .csv_views = input_profile.surface.c70_revision >= 42u ? &csv_views : NULL,
        .choice_memo=input->choice_memo,
        .prior_judgment = prior, .changed_judgments = changed, .actor_view=input->actor_view,
        .binary_output=input->binary_output
    };
    bind_pending_intent_answer(&context,&j,op,resolved_question);
    MdStatus status=evaluate_operation(&context,&j,purpose,target,conditions,constraint,op,deps,decision,change);
    if (status==MD_OK && context.resolves_question && change->kind==MD_SAVE_JUDGMENT &&
        !change->answer_count) {
        change->answer_count=1;
        memcpy(change->answers[0],context.resolves_question,strlen(context.resolves_question)+1);
    }
    for (size_t i=0;i<csv_views.count;++i) free(csv_views.rows[i].arena);
    return status;
}

static bool science_local_reference(const MdJson *j,int reference)
{
    int type=field(j,reference,"種別");
    return reference<0 || str_is(j,type,"原文") || str_is(j,type,"話題") ||
           str_is(j,type,"未確定");
}

static bool meaning_candidates_read(const MdJson *j,int operation,size_t *count,bool *truncated)
{
    int list=field(j,operation,"解釈候補"), overflow=field(j,operation,"候補超過");
    *count=0;
    *truncated=overflow>=0;
    if (list<0) return overflow<0;
    if ((overflow>=0 && !kind(j,overflow,MD_JSON_TRUE)) ||
        !object_size(j,operation,2u+(size_t)(overflow>=0)) || !kind(j,list,MD_JSON_ARRAY)) return false;
    for (int item=j->nodes[list].child;item>=0;item=j->nodes[item].next) {
        const char *id=identifier_node(j,field(j,item,"識別"));
        int candidate_operation=field(j,item,"操作");
        if (!id || *count==CONTEXT_CHOICES || !nonempty_string(j,field(j,item,"目的")) ||
            !nonempty_string(j,field(j,item,"対象")) || !kind(j,field(j,item,"依存"),MD_JSON_ARRAY) ||
            !kind(j,candidate_operation,MD_JSON_OBJECT) ||
            !nonempty_string(j,field(j,candidate_operation,"演算")) ||
            !kind(j,field(j,item,"条件参照"),MD_JSON_ARRAY) ||
            !kind(j,field(j,item,"制約"),MD_JSON_OBJECT) ||
            !kind(j,field(j,item,"原文位置"),MD_JSON_OBJECT)) return false;
        for (int earlier=j->nodes[list].child;earlier!=item;earlier=j->nodes[earlier].next)
            if (str_is(j,field(j,earlier,"識別"),id)) return false;
        ++*count;
    }
    return *count>=2u;
}

static MdStatus evaluate_operation(const RequestContext *context, const MdJson *j,
                                    int purpose, int target, int conditions, int constraint, int op,
                                    int deps, char decision[MD_WIRE_CAP], MdChange *change) {
    const MdScope *scope = context->scope;
    const MdRecorded *records = context->records;
    size_t count = context->count;
    const char *jid = context->jid, *qid = context->qid, *pid = context->pid, *oid = context->oid;
    size_t begin = context->begin, end = context->end;
    int op_name = field(j,op,"演算");
    if (!nonempty_string(j,op_name)) return MD_REJECTED;
    if (context->bound_meaning) {
        size_t candidates=0;
        bool truncated=false;
        int list=field(j,op,"解釈候補");
        if (!context->natural_input || !str_is(j,op_name,"未解決") || !context->bound_id ||
            !meaning_candidates_read(j,op,&candidates,&truncated) || truncated) return MD_REJECTED;
        int selected=-1;
        for (int item=j->nodes[list].child;item>=0;item=j->nodes[item].next)
            if (str_is(j,field(j,item,"識別"),context->bound_id)) { selected=item; break; }
        if (selected<0) return MD_REJECTED;
        size_t selected_begin,selected_end;
        if (!span_value(j,field(j,selected,"原文位置"),context->source,context->source_len,
                        &selected_begin,&selected_end) || selected_begin<begin || selected_end>end)
            return MD_REJECTED;
        RequestContext chosen=*context;
        chosen.begin=selected_begin;
        chosen.end=selected_end;
        chosen.bound_id=NULL;
        chosen.bound_meaning=false;
        return evaluate_operation(&chosen,j,field(j,selected,"目的"),field(j,selected,"対象"),
                                  field(j,selected,"条件参照"),field(j,selected,"制約"),
                                  field(j,selected,"操作"),field(j,selected,"依存"),decision,change);
    }
    Operation operation = OP_UNKNOWN;
    if (str_is(j,op_name,"加算")) operation = OP_ADD;
    else if (str_is(j,op_name,"減算")) operation = OP_SUBTRACT;
    else if (str_is(j,op_name,"乗算")) operation = OP_MULTIPLY;
    else if ((context->input_profile->core_c50_revision >= 30) && str_is(j,op_name,"全体量")) operation = OP_WHOLE;
    int operands = field(j,op,"被演算子");
    int64_t args[MD_SURFACE_QUANTITY_LIMIT] = {0};
    size_t arity = 0;
    const char *explicit_prior[2] = {NULL,NULL};
    size_t explicit_count = 0;
    DecisionDetails details = {0};
    details.blocks = (context->grammar >= MD_INPUT_C40_R2);
    details.quantity_relation = -1;
    int pending_quantity = field(j,op,"数量目標");
    size_t property_begin = 0, property_end = 0, scope_begin = 0, scope_end = 0;
    if (pending_quantity >= 0) {
        int goal = field(j,pending_quantity,"種別");
        int position = field(j,pending_quantity,"原文位置");
        int property = field(j,pending_quantity,"性質位置"), scope_position = field(j,pending_quantity,"範囲位置");
        bool scoped = property >= 0 || scope_position >= 0;
        size_t goal_begin, goal_end;
        if (!(context->input_profile->core_c50_revision >= 31) || !str_is(j,op_name,"未解決") ||
            !str_is(j,purpose,"意味の確定") || !str_is(j,target,"未確定") ||
            !object_size(j,op,2) || !object_size(j,pending_quantity,scoped ? 4u : 2u) ||
            (!str_is(j,goal,"残数") && !str_is(j,goal,"合計")) ||
            !span_value(j,position,context->source,context->source_len,&goal_begin,&goal_end) ||
            goal_begin < begin || goal_end > end)
            return MD_REJECTED;
        if (scoped && (!(context->input_profile->core_c50_revision >= 34) || !str_is(j,goal,"合計") ||
            !span_value(j,property,context->source,context->source_len,&property_begin,&property_end) ||
            !span_value(j,scope_position,context->source,context->source_len,&scope_begin,&scope_end) ||
            property_begin < goal_begin || property_end > goal_end ||
            scope_begin < goal_begin || scope_end > goal_end ||
            (property_begin < scope_end && scope_begin < property_end)))
            return MD_REJECTED;
        details.quantity_goal = j->nodes[goal].text;
        details.quantity_goal_range = position;
        change->track_judgment = true;
    }
    if ((context->input_profile->core_c50_revision >= 30) && (operation == OP_SUBTRACT || operation == OP_WHOLE) &&
        kind(j,field(j,constraint,"数量単位"),MD_JSON_ARRAY)) {
        details.quantity_operation = j->nodes[op_name].text;
        change->track_judgment = true;
    }
    details.answer = context->answer ? context->answer : context->resolves_question;
    details.answer_origin = context->answer_origin;
    details.corrected_id = context->corrected_id;
    details.condition_to = context->bound_condition;
    details.condition_from = details.condition_to ? context->replacement_from : NULL;
    if ((context->input_profile->core_c50_revision >= 4) || context->rechecking) {
        details.condition_history = context->records;
        details.condition_history_count = context->count;
        details.condition_owner = context->condition_owner ? context->condition_owner : context->jid;
        details.track_condition_dependencies = (context->input_profile->core_c50_revision >= 4) || context->changed_judgments;
        if (!details.track_condition_dependencies)
            for (size_t i = 0; i < context->count; ++i)
                if (!strcmp(context->records[i].condition_revision.leaf,details.condition_owner))
                    details.track_condition_dependencies = true;
    }
    bool have_bound = true;
    bool explicit_wait = false, invalid_wait = false;
    bool cancel = str_is(j,op_name,"取消");
    bool query = str_is(j,op_name,"関係照会");
    bool condition_query = str_is(j,op_name,"条件評価");
    int condition_expression = field(j,op,"式");
    bool hypotheses=(context->input_profile->surface.c70_revision >= 11) && str_is(j,op_name,"仮説候補");
    bool reply = str_is(j,op_name,"確認回答") && children(j,op) > 1;
    bool correction = str_is(j,op_name,"訂正") && children(j,op) > 1;
    int correction_selection = field(j,op,"選択");
    bool quantity_correction = (context->input_profile->core_c50_revision >= 16) && correction &&
        str_is(j,field(j,correction_selection,"種別"),"数量前提");
    bool topic = str_is(j,op_name,"話題転換") && children(j,op) > 1;
    bool chat = str_is(j,op_name,"会話") && children(j,op) > 1;
    bool quote = str_is(j,op_name,"引用") && children(j,op) > 1;
    bool web = md_web_operation(j->nodes[op_name].text) ||
               ((context->input_profile->surface.c70_revision >= 8) && str_is(j,op_name,"公開送信保留"));
    bool compound = str_is(j,op_name,"複合");
    int save_complete=field(j,op,"全件保存");
    bool save=compound && (context->input_profile->surface.c70_revision >= 10) && kind(j,save_complete,MD_JSON_TRUE);
    int direct_flag = compound ? field(j,op,"連続取得") : -1;
    bool direct = direct_flag >= 0;
    bool knowledge = str_is(j,op_name,"知識参照") && children(j,op) > 1;
    bool specialized_recognized=false;
    const SpecializedCapability *specialized = select_specialized(
        j,op_name,purpose,target,context->input_profile,&specialized_recognized);
    OpenQuestion pending_message={0};
    bool natural_message_reply=false;
    if (context->input_profile->conversation_state && context->natural_input && !context->parts &&
        specialized && specialized->evaluate==evaluate_discourse &&
        str_is(j,op_name,"会話文脈更新") &&
        str_is(j,field(j,op,"発話行為"),"活動")) {
        DecisionDetails pending_details={0};
        size_t pending=find_questions(context,NULL,true,&pending_message,&pending_details);
        natural_message_reply=pending==1u;
    }
    bool effect = str_is(j,op_name,"作用送出") || str_is(j,op_name,"作用照合");
    bool export = (context->input_profile->surface.c70_revision >= 1) && str_is(j,op_name,"作用送出") && field(j,op,"保存成果") >= 0;
    RelationDecision relation = {0};
    const char *cancel_id = NULL;
    if (effect) {
        if (context->parts && !export) return MD_REJECTED;
    } else if (compound) {
        if (context->parts || !object_size(j,op,2u+(size_t)save+(size_t)direct) ||
            !str_is(j,purpose,"複合依頼") || !str_is(j,target,"処理集合") ||
            (direct && (!(context->input_profile->surface.c70_revision >= 51) || save || !kind(j,direct_flag,MD_JSON_TRUE))))
            return MD_REJECTED;
        if (direct) {
            int items=field(j,op,"部分");
            if (!kind(j,items,MD_JSON_ARRAY) || children(j,items)>MD_COMPOUND_LIMIT) return MD_REJECTED;
            for (int item=j->nodes[items].child; item>=0; item=j->nodes[item].next) {
                int child=field(j,item,"操作");
                bool withheld=object_size(j,child,1) && str_is(j,field(j,child,"演算"),"公開送信保留");
                MdWebQuery source;
                if (!str_is(j,field(j,item,"目的"),"原典の取得") ||
                    !str_is(j,field(j,item,"対象"),"公開資料") ||
                    children(j,field(j,item,"条件参照")) || children(j,field(j,item,"制約")) ||
                    children(j,field(j,item,"依存")) || field(j,item,"順序") >= 0 ||
                    (!withheld && (!md_web_query_read(j,child,&source) || source.mode!=MD_WEB_SOURCE ||
                                   !source.url)))
                    return MD_REJECTED;
            }
        }
    } else if (query || hypotheses) {
        change->track_judgment = true;
        change->relation_revision = query;
        relation.atom = field(j,op,"命題");
        if (!object_size(j,op,2) || !str_is(j,purpose,"関係の判断") ||
            !str_is(j,target,"命題") || !md_rel_goal_valid(j,relation.atom)) return MD_REJECTED;
    } else if (condition_query) {
        if (context->parts || !object_size(j,op,2) ||
            !str_is(j,purpose,"条件評価") || !str_is(j,target,"条件式") ||
            condition_expression<0 || children(j,conditions) || children(j,constraint))
            return MD_REJECTED;
        change->track_judgment=true;
    } else if (cancel) {
        if (context->parts) return MD_REJECTED;
        int id = field(j,op,"対象ID");
        if (!object_size(j,op,2) || !str_is(j,purpose,"会話状態") ||
            !str_is(j,target,"記録") || !nonempty_string(j,id) ||
            !md_identifier(j->nodes[id].text,j->nodes[id].text_len) ||
            !record_by_id(records,count,j->nodes[id].text)) return MD_REJECTED;
        cancel_id = j->nodes[id].text;
    } else if (operation != OP_UNKNOWN) {
        if (!object_size(j,op,2) || !str_is(j,purpose,"算術結果") ||
            !str_is(j,target,"整数") || !kind(j,operands,MD_JSON_ARRAY)) return MD_REJECTED;
        arity = children(j,operands);
        if (!valid_quantity_arity(context,arity) ||
            (arity > 2u && (operation != OP_ADD || children(j,conditions) != 0 ||
                            field(j,constraint,"数量群") < 0))) return MD_REJECTED;
        int item = j->nodes[operands].child;
        for (size_t i = 0; i < arity; ++i) {
            int t = field(j,item,"種別");
            if (arity > 2u && !str_is(j,t,"整数")) return MD_REJECTED;
            if (str_is(j,t,"判断参照")) {
                int id = field(j,item,"識別");
                if (!object_size(j,item,2) || !nonempty_string(j,id) ||
                    !md_identifier(j->nodes[id].text,j->nodes[id].text_len)) return MD_REJECTED;
                const char *prior = j->nodes[id].text;
                if (!explicit_count || strcmp(explicit_prior[0],prior))
                    explicit_prior[explicit_count++] = prior;
                const char *effective = context->replacement_from && context->bound_id &&
                                        !context->bound_document && !strcmp(context->replacement_from,prior) ?
                                        context->bound_id : prior;
                use_judgment(&details,effective);
                if (!bound_integer(context,effective,&args[i])) {
                    have_bound = false;
                    if ((context->input_profile->core_c50_revision >= 5)) {
                        if (can_wait_for_judgment(context,effective)) explicit_wait = true;
                        else invalid_wait = true;
                    }
                }
            } else if (str_is(j,t,"文脈参照")) {
                if (!object_size(j,item,2) || !str_is(j,field(j,item,"対象"),"直近の結果"))
                    return MD_REJECTED;
                if (context->bound_id && !context->bound_document) {
                    use_judgment(&details,context->bound_id);
                    if (!bound_integer(context,context->bound_id,&args[i])) {
                        details.context_missing = true;
                        have_bound = false;
                    }
                    item = j->nodes[item].next;
                    continue;
                }
                if (!contextual_candidates(context,&details,j,operands)) return MD_ERROR;
                if (details.choice_count == 1) {
                    const char *prior = details.choices[0];
                    use_judgment(&details,prior);
                    if (!bound_integer(context,prior,&args[i])) details.context_missing = true;
                } else {
                    details.context_missing = details.choice_count == 0;
                    details.context_ambiguous = details.choice_count > 1;
                }
                if (details.context_missing || details.context_ambiguous) have_bound = false;
            } else if (!md_integer_term(j,item,&args[i])) {
                return MD_REJECTED;
            }
            item = j->nodes[item].next;
        }
    } else if (!knowledge && !quote && !web && !chat && !reply && !topic && !correction && !specialized &&
               pending_quantity < 0) {
        int candidates=field(j,op,"解釈候補"), overflow=field(j,op,"候補超過");
        size_t fields=1u+(size_t)(candidates>=0)+(size_t)(overflow>=0);
        /* A shared unresolved-meaning request carries its candidates in this same operation. */
        if ((overflow>=0 && candidates<0) || !object_size(j,op,fields)) return MD_REJECTED;
    }

    if (specialized && (context->input_profile->surface.c70_revision >= 4) && str_is(j,op_name,"厳密計算")) {
        const char *id = identifier_node(j,field(j,field(j,op,"数値参照"),"識別"));
        if (id) explicit_prior[explicit_count++] = id;
    }
    int source_reference=field(j,op,"参照");
    if (specialized && ((context->input_profile->surface.c70_revision >= 49 && str_is(j,op_name,"JSON値選択")) ||
        (context->input_profile->surface.c70_revision >= 119 && field(j,source_reference,"ポインター")>=0) ||
        (context->input_profile->surface.c70_revision >= 124 &&
         (json_table_query(j,op_name) || str_is(j,op_name,"JSON表CSV化"))))) {
        int reference = source_reference;
        if (str_is(j,field(j,reference,"種別"),"判断")) {
            const char *id = identifier_node(j,field(j,reference,"識別"));
            if (id) explicit_prior[explicit_count++] = id;
        }
    }
    if (chat && (context->input_profile->core_c50_revision >= 14) && kind(j,deps,MD_JSON_ARRAY)) {
        int named = field(j,field(j,op,"参照"),"識別");
        const char *id = identifier_node(j,named);
        if (id && (local_chat_result(context,id) || latest_judgment(context,id))) {
            for (int i = j->nodes[deps].child; i >= 0; i = j->nodes[i].next) {
                if (!str_is(j,field(j,i,"役割"),"判断") || !str_is(j,field(j,i,"対象ID"),id)) continue;
                explicit_prior[explicit_count++] = id;
                break;
            }
        }
    }
    bool seen_source = false, seen_prior[2] = {false,false};
    if (deps >= 0) {
        if (!kind(j,deps,MD_JSON_ARRAY)) return MD_REJECTED;
        for (int i = j->nodes[deps].child; i >= 0; i = j->nodes[i].next) {
            if (!object_size(j,i,2)) return MD_REJECTED;
            int role = field(j,i,"役割"), id = field(j,i,"対象ID");
            if (!seen_source && str_is(j,role,"原文") && str_is(j,id,oid)) seen_source = true;
            else {
                size_t index = 0;
                while (index < explicit_count && !str_is(j,id,explicit_prior[index])) ++index;
                if (!str_is(j,role,"判断") || index == explicit_count || seen_prior[index]) return MD_REJECTED;
                seen_prior[index] = true;
            }
        }
    }
    for (size_t i = 0; i < explicit_count; ++i) if (!seen_prior[i]) return MD_REJECTED;
    MdTruth truth = MD_TRUTH_TRUE;
    Evaluation domain = {.scope=scope,.records=records,.count=count,
                         .operands=operation != OP_UNKNOWN && have_bound ? args : NULL,
                         .knowledge=context->knowledge};
    if (condition_query && !md_condition_eval(j,condition_expression,local_term,&domain,
                                              context->knowledge,&truth))
        return MD_REJECTED;
    size_t count_conditions = 0;
    bool replaced_condition = false;
    for (int i = j->nodes[conditions].child; i >= 0; i = j->nodes[i].next) {
        bool negated;
        const char *id = effective_condition(&details,j,i,&negated);
        if (!id || ++count_conditions > MD_CONDITION_REFERENCE_LIMIT) return MD_REJECTED;
        if (details.condition_to && id == details.condition_to) replaced_condition = true;
        for (int k = j->nodes[conditions].child; k != i; k = j->nodes[k].next) {
            bool prior_negated;
            const char *prior = effective_condition(&details,j,k,&prior_negated);
            if (prior_negated == negated && !strcmp(prior,id)) return MD_REJECTED;
        }
        MdTruth found;
        if (!evaluate_condition(&domain,id,&found)) return MD_REJECTED;
        if (negated) found = (MdTruth)(((found & MD_TRUTH_TRUE) << 1) | ((found & MD_TRUTH_FALSE) >> 1));
        truth = md_truth_and(truth,found);
    }
    int guard_expression=field(j,constraint,"条件式");
    if (guard_expression>=0) {
        MdTruth found;
        if (!md_condition_eval(j,guard_expression,local_term,&domain,context->knowledge,&found))
            return MD_REJECTED;
        truth=md_truth_and(truth,found);
    }
    if (details.condition_to && !replaced_condition) return MD_REJECTED;
    if ((context->input_profile->core_c50_revision >= 3) && count_conditions && (operation != OP_UNKNOWN || chat || quote ||
        ((context->input_profile->core_c50_revision >= 4) && (query || knowledge || specialized))))
        change->track_judgment = true;

    if (explicit_wait && !invalid_wait) change->track_judgment = true;
    /* Keep the unresolved requirement without adopting it as an available value. */
    if (!have_bound && !context->parts && !context->rechecking &&
        !details.context_missing && !details.context_ambiguous && (!explicit_wait || invalid_wait))
        return MD_REJECTED;
    MdGrounding grounded = {0}, explanation = {0};
    MdMathResult converted = {0};
    char concept[64], relation_key[64];
    const char *reason = NULL, *status = "確認待ち";
    bool science_candidate=false;
    int64_t value;
    const int64_t *adopted_value = NULL;
    if (condition_query) {
        status = truth == MD_TRUTH_TRUE || truth == MD_TRUTH_FALSE ? "回答確定" : "確認待ち";
        reason = truth == MD_TRUTH_TRUE ? "CONDITION_EVALUATION_TRUE" :
                 truth == MD_TRUTH_FALSE ? "CONDITION_EVALUATION_FALSE" :
                 truth == MD_TRUTH_CONFLICT ? "CONDITION_EVALUATION_CONFLICT" :
                 "CONDITION_EVALUATION_UNKNOWN";
        change->kind=MD_SAVE_JUDGMENT;
        memcpy(change->id,jid,strlen(jid)+1);
    } else if (!have_bound) {
        reason = details.context_ambiguous ? "CONTEXT_REFERENCE_AMBIGUOUS" :
                 details.context_missing ? "CONTEXT_REFERENCE_UNAVAILABLE" : "DEPENDENCY_UNAVAILABLE";
    } else if (truth == MD_TRUTH_FALSE) {
        status = "局所停止";
        reason = "CONDITION_FALSE";
    } else if (truth != MD_TRUTH_TRUE) {
        reason = truth == MD_TRUTH_CONFLICT ? "CONDITION_CONFLICT" : "CONDITION_UNKNOWN";
    } else if ((field(j,constraint,"数量単位")>=0 || field(j,constraint,"数量根拠")>=0 ||
                field(j,constraint,"数量群")>=0 || field(j,constraint,"数量関係")>=0 ||
                field(j,constraint,"計数対象")>=0 || arity > 2u || operation == OP_WHOLE) &&
               !bind_quantity(context,j,constraint,operation,operands,args,arity,&details)) {
        reason = "CONDITIONS_OR_CONSTRAINTS_NOT_BOUND";
    } else if (details.quantity_conflict) {
        status = "局所停止";
        reason = "QUANTITY_RELATION_CONFLICT";
    } else if (reply || topic || correction) {
        if (!str_is(j,purpose,"会話状態") || !str_is(j,target,"処理参照")) return MD_REJECTED;
        int selected = field(j,op,"選択");
        if (quantity_correction) {
            MdStatus s = correct_quantity(context,j,op,selected,&details,&value,&reason);
            if (s != MD_OK) return s;
            if (details.quantity_unit) {
                status = "回答確定";
                adopted_value = &value;
                change->kind = MD_SAVE_JUDGMENT;
                memcpy(change->id,jid,strlen(jid)+1);
            } else if (!strcmp(reason,"EXACT_INTEGER_RANGE_EXCEEDED")) status = "局所停止";
        } else if (reply || correction) {
            bool completed = false;
            MdStatus st = reply ? resume_question(context,j,op,&details,change,&reason,decision,&completed) :
                                   correct_reference(context,j,op,&reason,decision,change,&completed);
            if (st != MD_OK || completed) return st;
        } else {
            if (!object_size(j,op,2) || !kind(j,field(j,op,"選択"),MD_JSON_OBJECT)) return MD_REJECTED;
            reason = context->parts ? "DIALOGUE_TOPIC_IN_GROUP" : "DIALOGUE_TOPIC_CHANGED";
            if (!context->parts) {
                change->track_judgment = true;
                change->topic_break = true;
            }
        }
    } else if (chat) {
        if (!str_is(j,purpose,"会話応答") || !str_is(j,target,"意味対象")) return MD_REJECTED;
        int verb = field(j,op,"機能"), ref = field(j,op,"参照");
        bool topic_action = str_is(j,verb,"定義") || str_is(j,verb,"説明") ||
                            str_is(j,verb,"理由") || str_is(j,verb,"仕組み");
        int ref_id=field(j,ref,"識別");
        bool relation_followup=field(j,op,"関係ID")>=0 &&
                               str_is(j,field(j,ref,"種別"),"判断") &&
                               (ref_id<0 || nonempty_string(j,ref_id));
        if (context->input_profile->surface.c70_revision >= 125) {
            int peer=field(j,op,"比較先");
            /* The generic question parser uses an unnamed history slot. */
            bool implicit_question=str_is(j,verb,"文脈回答") && object_size(j,ref,1u) &&
                                   str_is(j,field(j,ref,"種別"),"判断");
            science_candidate=(topic_action || str_is(j,verb,"比較") || implicit_question) &&
                              object_size(j,op,4u+(size_t)(peer>=0)) &&
                              object_size(j,field(j,op,"表示"),0u) &&
                              (implicit_question || science_local_reference(j,ref)) &&
                              science_local_reference(j,peer);
        }
        bool explanation_followup = (context->input_profile->core_c50_revision >= 20) && str_is(j,verb,"説明") &&
                                    str_is(j,field(j,field(j,op,"表示"),"文体"),"詳細");
        TopicAnchor anchor = {0};
        bool contextual_reference=str_is(j,field(j,ref,"種別"),"判断") &&
                                  (ref_id<0 || relation_followup);
        if (!explanation_followup && (context->input_profile->core_c50_revision >= 3) && topic_action && !context->bound_id && !context->changed_judgments &&
            contextual_reference) {
            const char *named_id=relation_followup && ref_id>=0 ? j->nodes[ref_id].text : NULL;
            MdStatus looked_up = context_topic(context,named_id,&anchor);
            if (looked_up != MD_OK) return looked_up;
        }
        bool topical = anchor.length || (relation_followup && topic_action) ||
                       ((context->input_profile->core_c50_revision >= 2) && topic_action &&
                                         (str_is(j,field(j,ref,"種別"),"話題") ||
                                          ((context->input_profile->surface.c70_revision >= 89) &&
                                           str_is(j,field(j,ref,"種別"),"原文"))));
        bool observation = (context->input_profile->core_c50_revision >= 15) && str_is(j,verb,"近況共有");
        bool greeting = (context->input_profile->core_c50_revision >= 2) && (str_is(j,verb,"挨拶") ||
                         ((context->input_profile->core_c50_revision >= 13) && str_is(j,verb,"感謝")));
        bool checkin = (context->input_profile->core_c50_revision >= 18) && str_is(j,verb,"近況照会");
        bool listen = (context->input_profile->core_c50_revision >= 18) && str_is(j,verb,"会話継続");
        bool activity = (context->input_profile->core_c50_revision >= 18) && str_is(j,verb,"活動共有");
        MdStatus outcome = observation ? chat_observation(context,j,op,&details,&reason) :
                           greeting ? chat_greeting(context,j,op,&details,&reason) :
                           (checkin || listen || activity) ? chat_interaction(context,j,op,
                               checkin ? MD_LANGUAGE_INTERACTION_CHECKIN : listen ?
                               MD_LANGUAGE_INTERACTION_LISTEN : MD_LANGUAGE_INTERACTION_ACTIVITY,
                               &details,&reason) :
                           topical ? evaluate_topic(context,j,op,&anchor,concept,relation_key,&grounded,&explanation,&details,&reason) :
                           (context->input_profile->core_c50_revision >= 2) && str_is(j,verb,"比較") ?
                               evaluate_comparison(context,j,op,&details,&reason) :
                               evaluate_chat(context,j,op,&details,&converted,&reason);
        if (outcome != MD_OK) return outcome;
        if (explanation_followup) change->track_judgment = true;
        if (observation || greeting || checkin || listen || activity) {
            status = "応答";
            if (observation) {
                change->observation_begin = details.observation_begin;
                change->observation_end = details.observation_end;
            }
            if ((context->input_profile->core_c50_revision >= 18) && (observation || activity)) change->track_judgment = true;
        } else if (grounded.adopted || (details.quote[0] && !details.language_unresolved)) {
            status = (details.language_partial || !strcmp(reason,"TOPIC_SOURCE_EXCERPT")) ? "部分確定" : "回答確定";
            change->kind = MD_SAVE_JUDGMENT;
            memcpy(change->id,jid,strlen(jid)+1);
        } else if (details.language_unresolved || !strcmp(reason,"KNOWLEDGE_RESOURCE_LIMIT")) {
            status = "局所停止";
        } else if (!strcmp(reason,"KNOWLEDGE_READ_FAILED")) {
            status = "失敗";
        }
        if ((context->input_profile->core_c50_revision >= 4) && details.used_count && !strcmp(reason,"CHAT_TARGET_PARTIAL"))
            change->track_judgment = true;
    } else if (web && str_is(j,op_name,"公開送信保留")) {
        if (!(context->input_profile->surface.c70_revision >= 8) || !object_size(j,op,1) || !str_is(j,target,"公開資料")) return MD_REJECTED;
        status="局所停止";
        reason="WEB_DISCLOSURE_WITHHELD";
    } else if (web) {
        MdWebQuery query_action;
        if (!md_web_query_read(j,op,&query_action) || !str_is(j,target,"公開資料") ||
            !str_is(j,purpose,query_action.mode != MD_WEB_SOURCE ? "原典候補の探索" : "原典の取得"))
            return MD_REJECTED;
        if (specialized) details.capability=specialized;
        const MdWebAccess *access = context->web_access;
        if (query_action.next_direct) {
            if (!(context->input_profile->surface.c70_revision >= 51) || context->parts) return MD_REJECTED;
            if (access && access->next.plan) details.web_next=&access->next;
        }
        const MdCompoundWeb *compound_web = context->parts ? context->compound_web : NULL;
        if (query_action.next_direct && (!access || access->next.reason)) {
            reason = access && access->next.reason ? access->next.reason : "SOURCE_CONTEXT_INVALID";
            status = !strcmp(reason,"WEB_OUTCOME_UNKNOWN") ? "作用結果不明" : "局所停止";
        } else if (compound_web && query_action.mode==MD_WEB_SOURCE && query_action.url) {
            const MdCompoundSource *source = &compound_web->sources[context->compound_slot];
            details.web_retry=&source->retry;
            const MdRecorded *evidence=source->document ?
                                       record_by_id(records,count,source->document) : NULL;
            if (evidence && evidence->active && evidence->kind==MD_SAVE_EVIDENCE) {
                details.document_id = source->document;
                status = "回答確定";
                reason = source->reason && !strcmp(source->reason,"WEB_CACHED") ?
                         "WEB_CACHED" : "WEB_COMPOUND_ACQUIRED";
                change->kind = MD_SAVE_JUDGMENT;
                memcpy(change->id,jid,strlen(jid)+1);
            } else {
                status = "局所停止";
                reason = source->document ? "WEB_SOURCE_UNAVAILABLE" : source->reason ? source->reason :
                         compound_web->plan_turn == context->turn ? "WEB_SOURCE_REQUIRED" : "WEB_NOT_ALLOWED";
            }
        } else if (context->parts || !access || !md_web_url_allowed(access->url,access->host)) {
            const char *gate_reason=query_action.url ? web_gate_reason(context,&details) : NULL;
            reason = gate_reason ? gate_reason :
                     (query_action.index_id || query_action.latest_catalog) ?
                     "WEB_SELECTION_UNAVAILABLE" : "WEB_NOT_ALLOWED";
            status = "局所停止";
        } else {
            change->web = access;
            if (access->cached_document && query_action.reuse) {
                details.document_id = access->cached_document;
                status = "回答確定";
                reason = "WEB_CACHED";
                change->kind = MD_SAVE_JUDGMENT;
                memcpy(change->id,jid,strlen(jid)+1);
            } else if (access->pending) {
                status = "作用結果不明";
                reason = "WEB_OUTCOME_UNKNOWN";
            } else if (access->deferred) {
                status = "局所停止";
                reason = "WEB_RETRY_DEFERRED";
            } else if (access->start_exhausted) {
                status = "局所停止";
                reason = "WEB_START_LIMIT";
            } else {
                memcpy(change->web_url,access->url,strlen(access->url)+1);
                change->web_mode = query_action.mode;
                change->fetch_web = true;
                status = "継続";
                reason = "WEB_INTENT";
            }
        }
        if (specialized) details.capability_state=status;
    } else if (quote) {
        if (!str_is(j,purpose,"引用") || !str_is(j,target,"資料")) return MD_REJECTED;
        MdStatus extracted = make_quote(context,j,op,&details,&reason);
        if (extracted != MD_OK) return extracted;
        if (!strcmp(reason,"DOCUMENT_SELECTED")) {
            status = "回答確定";
            change->kind = MD_SAVE_JUDGMENT;
            memcpy(change->id,jid,strlen(jid)+1);
        }
    } else if (specialized_recognized && !specialized) {
        return MD_REJECTED;
    } else if (specialized) {
        details.capability=specialized;
        if (natural_message_reply) {
            return resume_natural_message(context,&pending_message,decision,change);
        } else {
            MdStatus evaluated = evaluate_registered_capability(specialized,context,j,op,
                                                                 &details,&converted,&reason);
            if (evaluated != MD_OK) return evaluated;
            change->track_judgment = true;
            if (converted.adopted) {
                details.capability_id = specialized->id;
                details.capability_version = specialized->version;
                if (specialized->evaluate==evaluate_speech && kind(j,field(j,op,"保存"),MD_JSON_TRUE) &&
                    context->effect_access && context->binary_output->data) {
                    set_artifact_send(context,MD_ARTIFACT_WAV,context->binary_output->data,
                                      context->binary_output->size,change);
                    change->effect_compound=true;
                }
                status = details.language_partial ? "部分確定" : "回答確定";
                change->kind = MD_SAVE_JUDGMENT;
                memcpy(change->id,jid,strlen(jid)+1);
            } else if (!strcmp(reason,"CONVERSION_RESOURCE_LIMIT") || !strcmp(reason,"ARITHMETIC_RESOURCE_LIMIT") ||
                       !strcmp(reason,"CSV_RESOURCE_LIMIT") || !strcmp(reason,"ARITHMETIC_DIVISION_BY_ZERO") ||
                       !strcmp(reason,"SPECIALIZED_RESOURCE_LIMIT") || !strcmp(reason,"CODE_RESOURCE_LIMIT") ||
                       !strcmp(reason,"ALGEBRA_RESOURCE_LIMIT") || !strcmp(reason,"ALGEBRA_ZERO_DIVISOR") ||
                       !strcmp(reason,"SPEECH_OUTPUT_LIMIT") || !strcmp(reason,"SPEECH_OUTPUT_UNAVAILABLE") ||
                       !strcmp(reason,"SPEECH_SOURCE_CHANGED"))
                status = "局所停止";
            else if (!strcmp(reason,"KNOWLEDGE_READ_FAILED") || !strcmp(reason,"CSV_READ_FAILED") ||
                     !strcmp(reason,"ALGEBRA_VERIFICATION_FAILED") ||
                     !strcmp(reason,"CODE_ASSERTION_FAILED")) status = "失敗";
            details.capability_state=status;
        }
    } else if (knowledge) {
        if (!str_is(j,purpose,"基盤知識の参照") || !str_is(j,target,"根拠")) return MD_REJECTED;
        MdStatus looked_up = md_ground_knowledge(context->knowledge,j,op,&grounded);
        if (looked_up != MD_OK) return looked_up;
        reason = grounded.reason;
        if (!strcmp(reason,"KNOWLEDGE_READ_FAILED")) status = "失敗";
        if (!strcmp(reason,"KNOWLEDGE_RESOURCE_LIMIT")) status = "局所停止";
        if (grounded.adopted) {
            status = "回答確定";
            change->kind = MD_SAVE_JUDGMENT;
            memcpy(change->id,jid,strlen(jid)+1);
        }
    } else if (export) {
        if (!str_is(j,purpose,"外部作用") || !str_is(j,target,"出力受渡し")) return MD_REJECTED;
        MdStatus selected = choose_result_export(context,j,op,&details,change,&reason);
        if (selected != MD_OK) return selected;
        status = change->effect == MD_EFFECT_SEND ? "継続" : "局所停止";
    } else if (effect) {
        MdStatus selected = choose_effect(context,j,op,purpose,target,change);
        if (selected != MD_OK) return selected;
        if (change->effect == MD_EFFECT_NONE) {
            status = "局所停止";
            reason = "EFFECT_AUTHORITY_REQUIRED";
        } else {
            status = "継続";
            reason = change->effect == MD_EFFECT_LOOKUP ? "EFFECT_LOOKUP" :
                     change->effect == MD_EFFECT_CANCEL ? "EFFECT_CANCEL_INTENT" : "EFFECT_INTENT";
        }
    } else if (compound) {
        if (save && specialized) {
            details.capability=specialized;
            details.capability_state="作用条件を照合";
        }
        return evaluate_compound(context,j,field(j,op,"部分"),save,conditions,&domain,&details,decision,change);
    } else if (cancel) {
        status = "取消";
        reason = "RECORD_CANCELLED";
        change->kind = MD_CANCEL_RECORD;
        memcpy(change->id,cancel_id,strlen(cancel_id)+1);
    } else if (hypotheses) {
        MdRelExplanations result;
        MdRelStatus evaluated=md_rel_explanations_scoped(j,relation.atom,records,count,
                                                        scoped_claim_conditions,&domain,&result);
        if (evaluated==MD_REL_INVALID) return MD_REJECTED;
        if (evaluated==MD_REL_ERROR) return MD_ERROR;
        if (evaluated==MD_REL_LIMIT) {
            status="局所停止";
            reason="RELATION_RESOURCE_LIMIT";
        } else {
            for (size_t i=0;i<count;++i) domain.used[i]|=result.used[i];
            if (result.observation!=MD_TRUTH_TRUE) reason="HYPOTHESIS_OBSERVATION_REQUIRED";
            else if (!result.count && !result.ungrounded) reason="HYPOTHESIS_RULE_REQUIRED";
            else {
                char counts[100];
                int n=snprintf(counts,sizeof counts,",\"未束縛規則数\":%zu}",result.ungrounded);
                if (n<=0 || (size_t)n>=sizeof counts) return MD_ERROR;
                MdWriter w={details.quote,0,sizeof details.quote,true};
                md_write(&w,"{\"種別\":\"JSON\",\"値\":{\"仮説候補\":");
                md_write(&w,result.candidates);
                md_write(&w,counts);
                md_write(&w,"}");
                MdJson check;
                if (!w.ok || w.len>MD_WIRE_CAP-2000u ||
                    !md_json_parse(&check,details.quote,w.len) || check.count>MD_JSON_NODES-80u) {
                    details.quote[0]='\0';
                    status="局所停止";
                    reason="RELATION_RESOURCE_LIMIT";
                } else {
                    status="応答";
                    reason="HYPOTHESES_AVAILABLE";
                }
            }
        }
    } else if (query) {
        if (context->input_profile->surface.c70_revision >= 124) change->track_judgment=true;
        MdRelStatus matched = md_rel_support_scoped(j,relation.atom,records,count,
                                                    scoped_claim_conditions,&domain,&relation.result);
        if (matched == MD_REL_INVALID) return MD_REJECTED;
        if (matched == MD_REL_ERROR) return MD_ERROR;
        const char *knowledge_reason=NULL;
        if (matched==MD_REL_OK) {
            MdTruth knowledge_truth=MD_TRUTH_UNKNOWN;
            MdStatus knowledge_status=grounded_relation_evidence(context,j,relation.atom,
                relation.result.truth==MD_TRUTH_UNKNOWN,&grounded,&knowledge_truth,&knowledge_reason);
            if (knowledge_status!=MD_OK) return knowledge_status;
            relation.result.truth=(MdTruth)(relation.result.truth|knowledge_truth);
        }
        if (matched == MD_REL_LIMIT) {
            status = "局所停止";
            reason = "RELATION_RESOURCE_LIMIT";
        } else if (relation.result.truth == MD_TRUTH_UNKNOWN) {
            reason = knowledge_reason ? knowledge_reason : "RELATION_UNKNOWN";
            if (!strcmp(reason,"KNOWLEDGE_READ_FAILED")) status="失敗";
            if (!strcmp(reason,"KNOWLEDGE_RESOURCE_LIMIT")) status="局所停止";
        } else if (relation.result.truth == MD_TRUTH_CONFLICT) {
            reason = "RELATION_CONFLICT";
        } else {
            status = "回答確定";
            reason = relation.result.truth == MD_TRUTH_TRUE ? "RELATION_SUPPORTED" : "RELATION_REFUTED";
            change->kind = MD_SAVE_JUDGMENT;
            memcpy(change->id,jid,strlen(jid)+1);
        }
    } else if (operation == OP_UNKNOWN) {
        science_candidate=true;
        reason = details.quantity_goal ? "QUANTITY_PREMISE_REQUIRED" :
                 str_is(j,op_name,"未解決") ? "MEANING_NOT_BOUND" : "OPERATION_NOT_AVAILABLE";
        if (field(j,op,"解釈候補")>=0) {
            size_t candidate_count=0;
            bool truncated=false;
            if (!context->natural_input || !str_is(j,op_name,"未解決") ||
                !meaning_candidates_read(j,op,&candidate_count,&truncated)) return MD_REJECTED;
            if (!truncated && !context->answer) {
                details.question_type="意味";
                details.choice_count=candidate_count;
                int alternatives=field(j,op,"解釈候補");
                int item=j->nodes[alternatives].child;
                for (size_t i=0;i<candidate_count && item>=0;++i,item=j->nodes[item].next) {
                    const char *id=identifier_node(j,field(j,item,"識別"));
                    if (!id || strlen(id)>MD_ID_LIMIT) return MD_REJECTED;
                    memcpy(details.choices[i],id,strlen(id)+1u);
                }
                status="確認待ち";
                change->track_judgment=true;
            }
        }
        if (property_end) {
            MdStatus result = evaluate_counted_topic(context,scope_begin,scope_end,property_begin,property_end,
                                                     concept,relation_key,&grounded,&reason);
            if (result != MD_OK) return result;
            if (!strcmp(reason,"KNOWLEDGE_READ_FAILED")) status = "失敗";
            if (!strcmp(reason,"KNOWLEDGE_RESOURCE_LIMIT")) status = "局所停止";
            if (grounded.adopted) {
                status = "回答確定";
                change->kind = MD_SAVE_JUDGMENT;
                memcpy(change->id,jid,strlen(jid)+1);
            }
        }
    } else if (!fold_calculation(operation,args,arity,&value)) {
        status = "局所停止";
        reason = "EXACT_INTEGER_RANGE_EXCEEDED";
    } else {
        status = "回答確定";
        reason = details.quantity_unit ? "EXACT_QUANTITY_RESULT" : "EXACT_INTEGER_RESULT";
        adopted_value = &value;
        change->kind = MD_SAVE_JUDGMENT;
        memcpy(change->id,jid,strlen(jid)+1);
    }
    bool unique_science=context->input_profile->surface.c70_revision >= 125;
    bool science_eligible=field(j,op,"解釈候補")<0 &&
        context->input_profile->surface.c70_revision >= 118 && context->natural_input &&
        (unique_science ? science_candidate && !strcmp(status,"確認待ち") && !details.quote[0] && !grounded.adopted &&
        !details.context_missing && !details.context_ambiguous && !details.used_count &&
        !explicit_count && !count_conditions && object_size(j,constraint,0u) &&
        !context->parts && !context->rechecking && !context->answer && !context->corrected_id &&
        !context->bound_id && !context->bound_locale && !context->bound_condition &&
        change->kind==MD_KEEP_STATE && change->effect==MD_EFFECT_NONE && !change->fetch_web :
        (!strcmp(reason,"MEANING_NOT_BOUND") ||
         (chat && str_is(j,field(j,op,"機能"),"文脈回答") && !strcmp(reason,"CHAT_CONTEXT_UNAVAILABLE")) ||
         (chat && str_is(j,field(j,op,"機能"),"定義") && !strcmp(reason,"KNOWLEDGE_TOPIC_UNAVAILABLE"))));
    if (science_eligible) {
        MdScienceQuestion question={0};
        MdStatus evaluated=md_science_question_prepare(context->knowledge,context->source+begin,end-begin,
            science_observations(context->input_profile->surface.c70_revision),
            science_input_profile(context->input_profile->surface.c70_revision),&question,&converted);
        if (evaluated!=MD_OK) return evaluated;
        if (question.recognized) {
            reason=converted.reason;
            change->track_judgment=true;
            if (question.selected) {
                evaluated=evaluate_registered_science_question(context,&question,&details,&converted,&reason);
                if (evaluated!=MD_OK) return evaluated;
            }
            if (converted.adopted) {
                status="回答確定";
                change->kind=MD_SAVE_JUDGMENT;
                memcpy(change->id,jid,strlen(jid)+1);
            } else if (!strcmp(reason,"SCIENCE_RESOURCE_LIMIT") || !strcmp(reason,"SPECIALIZED_RESOURCE_LIMIT"))
                status="局所停止";
            details.capability_state=status;
        }
    }
    if (context->input_profile->conversation_state && !strcmp(reason,"CONVERSATION_PREMISE_NEGATED"))
        change->track_judgment = true;
    bool no_quantity_update = kind(j,field(j,constraint,"操作否定"),MD_JSON_TRUE) &&
                              !kind(j,field(j,constraint,"数量前提否定"),MD_JSON_TRUE);
    if ((context->input_profile->core_c50_revision >= 31) && quantity_correction && !no_quantity_update &&
        change->kind != MD_SAVE_JUDGMENT && strcmp(reason,"DIALOGUE_CORRECTION_UNCHANGED")) {
        int group = field(j,correction_selection,"群位置");
        size_t group_begin, group_end;
        if (!span_value(j,group,context->source,context->source_len,&group_begin,&group_end) ||
            group_begin < begin || group_end > end) return MD_REJECTED;
        details.quantity_goal = "訂正";
        details.quantity_goal_range = group;
        change->track_judgment = true;
    }
    if ((context->input_profile->core_c50_revision >= 2) && !context->answer && !context->corrected_id && !reply && !topic &&
        !correction) {
        if (details.context_missing || details.context_ambiguous) details.question_type = "判断";
        else if (!strcmp(reason,"DOCUMENT_NOT_AVAILABLE")) details.question_type = "資料";
        else if (context->natural_input && context->input_profile->core_c50_revision >= 2 &&
                 str_is(j,op_name,"未解決") && field(j,op,"解釈候補")<0 &&
                 !strcmp(reason,"MEANING_NOT_BOUND")) details.question_type = "意味";
        else if ((context->input_profile->core_c50_revision >= 4) && !strcmp(reason,"CHAT_DRAFT_MESSAGE_REQUIRED"))
            details.question_type = "文章";
        else if (!strcmp(reason,"CHAT_LANGUAGE_REQUIRED")) {
            details.question_type = "言語";
            memcpy(details.choices[0],"ja",3);
            memcpy(details.choices[1],"en",3);
            details.choice_count = 2;
        }
        else if (!strcmp(reason,"CHAT_TARGET_MISSING")) {
            int type = field(j,field(j,op,details.comparison_slot == 2 ? "比較先" : "参照"),"種別");
            details.question_type = (str_is(j,type,"判断") ||
                ((context->input_profile->core_c50_revision >= 14) && str_is(j,type,"成果未確定"))) ? "判断" : "資料";
        }
        if (details.question_type) {
            if (!question_id(jid,details.question)) return MD_ERROR;
            change->track_judgment = true;
        }
    }
    if ((context->input_profile->surface.c70_revision >= 140) &&
        (!strcmp(reason,"DIALOGUE_ADVICE_OPENED") || !strcmp(reason,"DIALOGUE_ADVICE_CONTINUED"))) {
        details.question_type="相談";
        if (!question_id(jid,details.question)) return MD_ERROR;
        change->track_judgment=true;
    }
    if (context->answer && change->kind == MD_SAVE_JUDGMENT) {
        change->answer_count = 1;
        memcpy(change->answers[0],context->answer,strlen(context->answer)+1);
    }
    if ((export || effect) && specialized) {
        details.capability=specialized;
        details.capability_state=status;
    }
    if (!make_judgment(scope,jid,qid,pid,oid,&details,status,reason,begin,end,adopted_value,change,
                       j,conditions,truth,&domain,query ? &relation : NULL,grounded.concept ? &grounded : NULL,decision)) return MD_ERROR;
    return MD_OK;
}

enum { PART_ID_LIMIT = 24 };

typedef struct {
    int node;
    const char *name;
    size_t begin, end;
    char process[MD_ID_LIMIT+1];
    char wire[MD_WIRE_CAP];
    int previous;
    bool changed;
} CompoundPart;

static bool part_dependencies_ready(const MdJson *j, int deps, const MdRecorded *parts, size_t n) {
    if (!kind(j,deps,MD_JSON_ARRAY)) return true;
    for (int i = j->nodes[deps].child; i >= 0; i = j->nodes[i].next) {
        if (!str_is(j,field(j,i,"役割"),"判断")) continue;
        int target = field(j,i,"対象ID");
        for (size_t k = 0; k < n; ++k)
            if (!parts[k].wire && str_is(j,target,parts[k].id)) return false;
    }
    return true;
}

static void collect_dependencies(const MdJson *j, int root, const RequestContext *context,
                                 bool used[MD_MAX_TURNS]) {
    int deps = field(j,root,"依存");
    if (!kind(j,deps,MD_JSON_ARRAY)) return;
    for (int d = j->nodes[deps].child; d >= 0; d = j->nodes[d].next) {
        int id = field(j,d,"対象ID");
        if (!nonempty_string(j,id)) continue;
        const char *ref = j->nodes[id].text;
        size_t n = parent_length(ref);
        for (size_t i = 0; i < context->count; ++i) {
            const MdRecorded *record = &context->records[i];
            if (record->active && strlen(record->id) == n && !memcmp(record->id,ref,n)) {
                used[i] = true;
                break;
            }
        }
    }
}

static bool part_uses_changed_sibling(const MdJson *j, int root, const CompoundPart *parts,
                                      const MdRecorded *results, size_t count) {
    int deps = field(j,root,"依存");
    if (!kind(j,deps,MD_JSON_ARRAY)) return false;
    for (int d = j->nodes[deps].child; d >= 0; d = j->nodes[d].next)
        for (size_t i = 0; i < count; ++i)
            if (parts[i].changed && str_is(j,field(j,d,"対象ID"),results[i].id)) return true;
    return false;
}

static bool write_compound(const RequestContext *context, const MdJson *j, int conditions,
                           const DecisionDetails *details, const CompoundPart *parts, size_t n,
                           const bool used[MD_MAX_TURNS], size_t adopted, size_t responded,
                           const char *const wires[MD_COMPOUND_LIMIT], char decision[MD_WIRE_CAP]) {
    MdWriter w = {decision,0,MD_WIRE_CAP,true};
    md_record_start(&w,"判断",context->jid,context->scope);
    md_write(&w,"\"依存\":[");
    dependency(&w,"要求",context->qid);
    md_write(&w,",");
    dependency(&w,"原文",context->oid);
    for (int ci = j->nodes[conditions].child; ci >= 0; ci = j->nodes[ci].next) {
        md_write(&w,",");
        bool negated;
        dependency(&w,"条件",effective_condition(details,j,ci,&negated));
    }
    for (size_t i = 0; i < context->count; ++i) if (used[i]) {
        const MdRecorded *record = &context->records[i];
        md_write(&w,",");
        dependency(&w,record->kind == MD_SAVE_JUDGMENT ? "判断" :
                      record->kind == MD_SAVE_CONDITION ? "条件" : "根拠",record->id);
    }
    md_write(&w,"],\"本体\":{\"処理ID\":");
    md_quote_n(&w,context->pid,strlen(context->pid));
    const size_t completed = adopted+responded;
    md_write(&w,responded == n ? ",\"状態\":\"応答\",\"採否\":\"未確定\"" :
                completed == n ? ",\"状態\":\"回答確定\",\"採否\":\"採用\"" :
                completed != 0 ? ",\"状態\":\"部分確定\",\"採否\":\"条件付き\"" :
                                 ",\"状態\":\"確認待ち\",\"採否\":\"未確定\"");
    md_write(&w,",\"理由\":\"COMPOUND_RESULT\"");
    if (details->capability)
        write_specialized_capability(&w,details->capability,details->capability_state);
    md_write(&w,",\"原文参照\":");
    md_quote_n(&w,context->oid,strlen(context->oid));
    char span[70];
    int len = snprintf(span,sizeof(span),",\"原文位置\":{\"開始\":%zu,\"終了\":%zu}",context->begin,context->end);
    if (len <= 0 || (size_t)len >= sizeof(span)) return false;
    md_write(&w,span);
    if (context->reference_time) {
        md_write(&w,",\"日時基準\":");
        md_quote_n(&w,context->reference_time,strlen(context->reference_time));
    }
    md_write(&w,",\"次操作\":\"出力\",\"成果\":{\"種別\":\"複合結果\",\"部分\":[");
    for (size_t i = 0; i < n; ++i) {
        if (i) md_write(&w,",");
        md_write(&w,"{\"部分ID\":");
        md_quote_n(&w,parts[i].name,strlen(parts[i].name));
        md_write(&w,",\"判断\":");
        md_write(&w,wires ? wires[i] : parts[i].wire);
        md_write(&w,"}");
    }
    md_write(&w,"]}}}");
    MdJson checked;
    return w.ok && md_json_parse(&checked,decision,w.len);
}

static bool stop_compound_part(const RequestContext *context, const CompoundPart *part, const char *id,
                               const MdJson *evaluated, bool unavailable, char out[MD_WIRE_CAP]) {
    MdChange stopped = {0};
    if (!make_judgment(context->scope,id,context->qid,part->process,context->oid,NULL,
                       unavailable ? "確認待ち" : "局所停止",
                       unavailable ? "DEPENDENCY_UNAVAILABLE" : "CHAT_RESOURCE_LIMIT",
                       part->begin,part->end,NULL,&stopped,NULL,-1,MD_TRUTH_UNKNOWN,NULL,NULL,NULL,out))
        return false;
    if (!evaluated) return true;

    /* Keep the evaluated dependency edges; the over-limit result itself is not adopted. */
    MdJson base;
    if (!md_json_parse(&base,out,strlen(out))) return false;
    MdWriter w = {out,0,MD_WIRE_CAP,true};
    md_record_start(&w,"判断",id,context->scope);
    md_write(&w,"\"依存\":");
    md_write_json(&w,evaluated,field(evaluated,0,"依存"));
    md_write(&w,",\"本体\":");
    md_write_json(&w,&base,field(&base,0,"本体"));
    md_write(&w,"}");
    return w.ok;
}

static bool compound_response(const MdJson *j) {
    return str_is(j,field(j,field(j,0,"本体"),"状態"),"応答");
}

static bool compound_live_state(const MdJson *j, int operation) {
    int name = field(j,operation,"演算");
    /* Reply/correction can change which questions are visible. The continuation
       can consult a sibling report and reject it without a judgment edge. */
    return str_is(j,name,"確認回答") || str_is(j,name,"訂正") ||
           (str_is(j,name,"会話") && str_is(j,field(j,operation,"機能"),"会話継続"));
}

typedef struct {
    unsigned bit, dependencies;
    bool responded, useful;
    char limited[MD_WIRE_CAP], unavailable[MD_WIRE_CAP];
} CompoundCandidate;

static unsigned compound_dependencies(const MdJson *j, int deps, const MdRecorded *results,
                                      size_t n, size_t own) {
    unsigned found = 0;
    if (!kind(j,deps,MD_JSON_ARRAY)) return found;
    for (int d = j->nodes[deps].child; d >= 0; d = j->nodes[d].next) {
        if (!str_is(j,field(j,d,"役割"),"判断")) continue;
        const char *id = identifier_node(j,field(j,d,"対象ID"));
        if (!id) continue;
        for (size_t i = 0; i < n; ++i)
            if (i != own && !strcmp(id,results[i].id)) found |= 1u << (n-i-1u);
    }
    return found;
}

static bool compound_reports_fit(const MdBinaryOutput reports[MD_COMPOUND_LIMIT],size_t count,
                                 unsigned kept)
{
    size_t remaining=MD_STRUCTURED_REPORT_LIMIT;
    for (size_t i=0;i<count;++i) {
        if (!(kept & (1u << (count-i-1u)))) continue;
        if (reports[i].size>remaining) return false;
        remaining-=reports[i].size;
    }
    return true;
}

static bool select_compound_parts(const RequestContext *context, const MdJson *j, int conditions,
                                  const DecisionDetails *details, const CompoundPart *parts,
                                  const MdRecorded *results, size_t n, const bool used[MD_MAX_TURNS],
                                  const MdBinaryOutput reports[MD_COMPOUND_LIMIT],
                                  size_t *adopted, char decision[MD_WIRE_CAP]) {
    CompoundCandidate candidates[MD_COMPOUND_LIMIT] = {0};
    for (size_t i = 0; i < n; ++i) {
        MdJson response;
        const CompoundPart *part = &parts[i];
        if (!md_json_parse(&response,part->wire,strlen(part->wire))) return false;
        CompoundCandidate *candidate = &candidates[i];
        candidate->bit = 1u << (n-i-1u);
        candidate->responded = !results[i].active && compound_response(&response);
        int body = field(&response,0,"本体");
        candidate->useful = results[i].active || candidate->responded ||
                            str_is(&response,field(&response,body,"状態"),"部分確定") ||
                            str_is(&response,field(&response,body,"採否"),"不採用");
        candidate->dependencies = compound_dependencies(j,field(j,part->node,"依存"),results,n,i) |
                                  compound_dependencies(&response,field(&response,0,"依存"),results,n,i);
        if (!stop_compound_part(context,part,results[i].id,&response,false,candidate->limited) ||
            !stop_compound_part(context,part,results[i].id,&response,true,candidate->unavailable)) return false;
    }

    bool found = false;
    size_t best_useful = 0, best_kept = 0;
    unsigned all = (1u << n)-1u;
    for (unsigned mask = all; mask-- != 0u;) {
        bool closed = true;
        const char *wires[MD_COMPOUND_LIMIT];
        size_t kept = 0, useful = 0, accepted = 0, responded = 0;
        unsigned excluded = all & ~mask;
        for (size_t i = 0; i < n; ++i) {
            const CompoundCandidate *candidate = &candidates[i];
            bool unavailable = (candidate->dependencies & excluded) != 0u;
            if (!(mask & candidate->bit)) {
                wires[i] = unavailable ? candidate->unavailable : candidate->limited;
                continue;
            }
            if (unavailable) { closed = false; break; }
            wires[i] = parts[i].wire;
            ++kept;
            useful += candidate->useful;
            accepted += results[i].active;
            responded += candidate->responded;
        }
        if (!closed || (found && (useful < best_useful || (useful == best_useful && kept <= best_kept))) ||
            !compound_reports_fit(reports,n,mask)) continue;
        char trial[MD_WIRE_CAP];
        if (!write_compound(context,j,conditions,details,parts,n,used,accepted,responded,wires,trial))
            continue;
        memcpy(decision,trial,strlen(trial)+1u);
        *adopted = accepted;
        best_useful = useful;
        best_kept = kept;
        found = true;
    }
    return found;
}

static MdStatus finish_compound_save(const RequestContext *ctx,size_t adopted,size_t count,
                                     char decision[MD_WIRE_CAP],MdChange *change)
{
    const char *status="項目未確定";
    MdJson complete;
    const size_t length=strlen(decision);
    if (length<2u || !md_json_parse(&complete,decision,length)) return MD_ERROR;
    bool all=adopted==count;
    int parts=md_judgment_parts(&complete,0);
    if (parts<0) return MD_ERROR;
    for (int item=complete.nodes[parts].child;all && item>=0;item=complete.nodes[item].next) {
        int leaf=field(&complete,item,"判断");
        int body=field(&complete,leaf,"本体");
        all=str_is(&complete,field(&complete,body,"状態"),"回答確定") &&
            str_is(&complete,field(&complete,body,"採否"),"採用");
    }
    if (ctx->rechecking || ctx->prior_judgment) status="再実行なし";
    else if (all && ctx->effect_access && !ctx->effect_access->replay_preflight) status="作用予約";
    else if (all) status="許可なし";
    /* Commit an intent only if both the result and the intent fit the
       durable, replay-validated decision. */
    MdWriter w={decision,length-2u,MD_WIRE_CAP,true};
    md_write(&w,",\"保存状態\":");
    md_quote_n(&w,status,strlen(status));
    bool pending=!strcmp(status,"作用予約");
    if (pending) {
        md_write(&w,",\"作用ID\":");
        md_quote_n(&w,ctx->effect_access->id,strlen(ctx->effect_access->id));
        md_write(&w,",\"権限境界\":");
        md_quote_n(&w,ctx->effect_access->boundary,strlen(ctx->effect_access->boundary));
        const char *method=md_artifact_method(MD_ARTIFACT_JSONL);
        md_write(&w,",\"手段\":");
        md_quote_n(&w,method,strlen(method));
    }
    md_write(&w,"}}");
    if (!w.ok || !md_json_parse(&complete,decision,w.len)) {
        decision[length-2u]='}';
        decision[length-1u]='}';
        decision[length]='\0';
        return MD_OK;
    }
    if (pending) {
        change->effect=MD_EFFECT_SEND;
        change->effect_format=MD_ARTIFACT_JSONL;
        change->effect_access=ctx->effect_access;
        change->effect_compound=true;
    }
    return MD_OK;
}

/* Historical bytes are framed by the original saved leaves, even when a
   later reevaluation has narrowed the effective result. */
static bool archived_compound_reports(const RequestContext *ctx,MdReportView views[MD_COMPOUND_LIMIT])
{
    if (!ctx->turn || ctx->turn>ctx->count) return true;
    const MdRecorded *prior=&ctx->records[ctx->turn-1u];
    if (strcmp(prior->id,ctx->jid) || prior->cancelled || !prior->binary) return true;
    MdJson original;
    return prior->wire && md_json_parse(&original,prior->wire,strlen(prior->wire)) &&
           md_compound_reports(&original,0,prior->binary,prior->binary_size,views);
}

static bool append_compound_document(const RequestContext *ctx,const char *id,
                                     const MdRecorded *documents[DOCUMENT_COLLECTION_LIMIT],size_t *count)
{
    const MdRecorded *record=compound_document(ctx,id);
    if (!record) {
        record=record_by_id(ctx->records,ctx->count,id);
        if (!record || record->kind!=MD_SAVE_EVIDENCE || !record->active || record->cancelled || !record->wire)
            return true;
    }
    for (size_t i=0;i<*count;++i) if (!strcmp(documents[i]->id,record->id)) return true;
    if (*count==DOCUMENT_COLLECTION_LIMIT) return false;
    documents[(*count)++]=record;
    return true;
}

static bool compound_result_documents(const RequestContext *ctx,const MdRecorded *part,
                                      const MdRecorded *documents[DOCUMENT_COLLECTION_LIMIT],size_t *count)
{
    const char *wire=md_record_wire(part);
    MdJson judgment;
    if (!wire || !md_json_parse(&judgment,wire,strlen(wire)) || !header(&judgment,"判断",part->id,ctx->scope))
        return false;
    int dependencies=field(&judgment,0,"依存");
    if (!kind(&judgment,dependencies,MD_JSON_ARRAY)) return false;
    for (int edge=judgment.nodes[dependencies].child;edge>=0;edge=judgment.nodes[edge].next) {
        if (!str_is(&judgment,field(&judgment,edge,"役割"),"根拠")) continue;
        const char *id=identifier_node(&judgment,field(&judgment,edge,"対象ID"));
        if (!id || !append_compound_document(ctx,id,documents,count)) return false;
    }
    return true;
}

static bool compound_dependency_documents(const RequestContext *ctx,const MdJson *j,int dependencies,
                                         const MdRecorded *parts,size_t count,size_t own,
                                         const MdRecorded *documents[DOCUMENT_COLLECTION_LIMIT],size_t *used)
{
    *used=0;
    for (int edge=j->nodes[dependencies].child;edge>=0;edge=j->nodes[edge].next) {
        const char *id=identifier_node(j,field(j,edge,"対象ID"));
        if (!id) return false;
        if (str_is(j,field(j,edge,"役割"),"根拠")) {
            if (!append_compound_document(ctx,id,documents,used)) return false;
            continue;
        }
        if (!str_is(j,field(j,edge,"役割"),"判断")) continue;
        for (size_t i=0;i<count;++i) {
            if (i==own || strcmp(parts[i].id,id) || !parts[i].wire) continue;
            if (!compound_result_documents(ctx,&parts[i],documents,used)) return false;
            break;
        }
    }
    return true;
}

static MdStatus evaluate_compound_parts(const RequestContext *context, const MdJson *j, int items,bool save,
                                        int conditions, const Evaluation *domain,const DecisionDetails *details,
                                        char decision[MD_WIRE_CAP], MdChange *change,
                                        MdBinaryOutput reports[MD_COMPOUND_LIMIT]) {
    if (!kind(j,items,MD_JSON_ARRAY)) return MD_REJECTED;
    size_t n = children(j,items);
    if (n < 2 || n > MD_COMPOUND_LIMIT) return MD_REJECTED;
    CompoundPart parts[MD_COMPOUND_LIMIT] = {0};
    MdRecorded results[MD_COMPOUND_LIMIT] = {0};
    MdReportView archived[MD_COMPOUND_LIMIT] = {0};
    if ((context->input_profile->surface.c70_revision >= 59) && context->rechecking && !archived_compound_reports(context,archived))
        return MD_ERROR;
    unsigned all=(1u << n)-1u;
    bool arbitrate = (context->input_profile->core_c50_revision >= 29) && !context->prior_judgment && !context->changed_judgments &&
                     !context->rechecking && !context->answer && !context->bound_condition &&
                     !context->compound_web;
    bool planning = context->compound_web && context->compound_web->plan_turn==context->turn;
    bool acquiring = false;
    MdJson old;
    int old_parts = -1;
    if (context->prior_judgment) {
        if (!md_json_parse(&old,context->prior_judgment,strlen(context->prior_judgment))) return MD_ERROR;
        old_parts = md_judgment_parts(&old,0);
    }
    int node = j->nodes[items].child;
    for (size_t i = 0; i < n; ++i, node = j->nodes[node].next) {
        int key = field(j,node,"部分ID"), span = field(j,node,"原文位置");
        int order = field(j,node,"順序");
        if ((order >= 0 && !str_is(j,order,"前の部分の後")) ||
            !object_size(j,node,7u+(span >= 0 ? 1u : 0u)+(order >= 0 ? 1u : 0u)) || !nonempty_string(j,key) ||
            j->nodes[key].text_len > PART_ID_LIMIT || strchr(j->nodes[key].text,'.') ||
            !md_identifier(j->nodes[key].text,j->nodes[key].text_len) ||
            !nonempty_string(j,field(j,node,"目的")) || !nonempty_string(j,field(j,node,"対象")) ||
            !kind(j,field(j,node,"条件参照"),MD_JSON_ARRAY) ||
            !kind(j,field(j,node,"制約"),MD_JSON_OBJECT) ||
            !kind(j,field(j,node,"操作"),MD_JSON_OBJECT) ||
            !kind(j,field(j,node,"依存"),MD_JSON_ARRAY)) return MD_REJECTED;
        CompoundPart *part = &parts[i];
        part->node = node;
        part->previous = -1;
        part->begin = context->begin;
        part->end = context->end;
        if (span >= 0 && (!span_value(j,span,context->source,context->source_len,&part->begin,&part->end) ||
                          part->begin < context->begin || part->end > context->end)) return MD_REJECTED;
        part->name = j->nodes[key].text;
        if (compound_live_state(j,field(j,node,"操作"))) arbitrate = false;
        for (size_t k = 0; k < i; ++k) if (!strcmp(parts[k].name,part->name)) return MD_REJECTED;
        int ji = snprintf(results[i].id,sizeof(results[i].id),"%s.%s",context->jid,part->name);
        int pi = snprintf(part->process,sizeof(part->process),"%s.%s",context->pid,part->name);
        if (ji <= 0 || (size_t)ji >= sizeof(results[i].id) ||
            pi <= 0 || (size_t)pi >= sizeof(part->process)) return MD_ERROR;
        if (old_parts >= 0)
            for (int at = old.nodes[old_parts].child; at >= 0; at = old.nodes[at].next) {
                int response = field(&old,at,"判断");
                if (str_is(&old,field(&old,response,"識別"),results[i].id)) part->previous = response;
            }
        if ((context->input_profile->core_c50_revision >= 24)) {
            if (part->previous >= 0) {
                MdWriter reserved = {part->wire,0,sizeof part->wire,true};
                md_write_json(&reserved,&old,part->previous);
                if (!reserved.ok) return MD_ERROR;
            } else if (!stop_compound_part(context,part,results[i].id,NULL,false,part->wire)) {
                return MD_ERROR;
            }
        }
    }
    size_t remaining = n;
    size_t adopted = 0, responded = 0;
    bool unresolved_cycle = false;
    bool used[MD_MAX_TURNS];
    memcpy(used,domain->used,sizeof(used));
    while (remaining) {
        size_t before = remaining;
        for (size_t i = 0; i < n; ++i) {
            if (results[i].wire) continue;
            CompoundPart *p = &parts[i];
            int b = p->node, deps = field(j,b,"依存");
            if (!unresolved_cycle && !part_dependencies_ready(j,deps,results,n)) continue;
            RequestContext child = *context;
            child.parts = results;
            child.part_count = n;
            child.compound_slot = i;
            const MdRecorded *dependency_documents[DOCUMENT_COLLECTION_LIMIT];
            size_t dependency_document_count=0;
            if (!compound_dependency_documents(context,j,deps,results,n,i,
                                               dependency_documents,&dependency_document_count)) return MD_REJECTED;
            CompoundDocumentScope dependency_scope={context->compound_documents,
                                                     dependency_documents,dependency_document_count};
            child.compound_documents=&dependency_scope;
            child.jid = results[i].id;
            child.pid = p->process;
            child.begin = p->begin;
            child.end = p->end;
            char condition_owner[MD_ID_LIMIT+1];
            if (context->bound_condition) {
                child.bound_condition = NULL;
                child.replacement_from = NULL;
                child.corrected_id = NULL;
                if (context->condition_owner) {
                    int required = snprintf(condition_owner,sizeof condition_owner,"%s.%s",
                                            context->condition_owner,p->name);
                    if (required < 0 || (size_t)required >= sizeof condition_owner) return MD_ERROR;
                    child.condition_owner = condition_owner;
                }
            }
            MdChange branch = {0};
            char previous[MD_WIRE_CAP] = {0};
            if (p->previous >= 0) {
                MdWriter saved = {previous,0,sizeof previous,true};
                md_write_json(&saved,&old,p->previous);
                if (!saved.ok) return MD_ERROR;
            }
            bool retained = p->previous >= 0 && context->changed_judgments &&
                            !md_judgment_affected(&old,p->previous,context->changed_judgments) &&
                            !part_uses_changed_sibling(&old,p->previous,parts,results,n);
            if (retained) {
                memcpy(p->wire,previous,strlen(previous)+1);
                int body = field(&old,p->previous,"本体");
                if (str_is(&old,field(&old,body,"採否"),"採用")) branch.kind = MD_SAVE_JUDGMENT;
            } else {
                child.prior_judgment = previous[0] ? previous : NULL;
                MdBinaryOutput prior_report={0};
                if ((context->input_profile->surface.c70_revision >= 59)) {
                    child.binary_output=NULL;
                    if (context->rechecking) {
                        const MdReportView *view=&archived[i];
                        const MdRecorded proof={.binary=view->data,.binary_size=view->size};
                        if (view->data && p->previous>=0 &&
                            verify_output_descriptor(&proof,&old,md_decision_binary_descriptor(&old,p->previous),
                                                     MD_STRUCTURED_REPORT_LIMIT)) {
                            prior_report=(MdBinaryOutput){(void *)view->data,view->size};
                            child.binary_output=&prior_report;
                        }
                    } else if (context->binary_output) child.binary_output=&reports[i];
                }
                MdStatus st = evaluate_operation(&child,j,field(j,b,"目的"),field(j,b,"対象"),
                                                 field(j,b,"条件参照"),field(j,b,"制約"),
                                                 field(j,b,"操作"),deps,p->wire,&branch);
                if (st != MD_OK) return st;
            }
            MdJson response;
            if (!md_json_parse(&response,p->wire,strlen(p->wire))) return MD_REJECTED;
            if (reports[i].data && md_decision_binary_descriptor(&response,0)<0) {
                free(reports[i].data);
                reports[i]=(MdBinaryOutput){0};
            }
            if (arbitrate && (branch.answer_count || branch.effect != MD_EFFECT_NONE ||
                branch.fetch_web || (branch.kind != MD_KEEP_STATE && branch.kind != MD_SAVE_JUDGMENT)))
                return MD_REJECTED;
            if ((context->input_profile->core_c50_revision >= 24) && !arbitrate) {
                bool reserved[MD_MAX_TURNS];
                memcpy(reserved,used,sizeof reserved);
                size_t reserved_adopted = adopted, reserved_responded = responded;
                for (size_t k = 0; k < n; ++k) {
                    if (k == i || results[k].wire || parts[k].previous < 0) continue;
                    int root = parts[k].previous;
                    int body = field(&old,root,"本体");
                    collect_dependencies(&old,root,context,reserved);
                    if (str_is(&old,field(&old,body,"採否"),"採用")) ++reserved_adopted;
                    else if (str_is(&old,field(&old,body,"状態"),"応答")) ++reserved_responded;
                }
                bool proposed[MD_MAX_TURNS];
                memcpy(proposed,reserved,sizeof proposed);
                collect_dependencies(&response,0,context,proposed);
                bool adopting = branch.kind == MD_SAVE_JUDGMENT;
                bool responding = !adopting && compound_response(&response);
                if (!compound_reports_fit(reports,n,all) ||
                    !write_compound(context,j,conditions,details,parts,n,proposed,
                                    reserved_adopted + adopting,reserved_responded + responding,NULL,decision)) {
                    if (retained) return MD_REJECTED;
                    if (!stop_compound_part(context,p,results[i].id,&response,false,p->wire) ||
                        !md_json_parse(&response,p->wire,strlen(p->wire))) return MD_ERROR;
                    if (!write_compound(context,j,conditions,details,parts,n,proposed,
                                        reserved_adopted,reserved_responded,NULL,decision)) return MD_REJECTED;
                    branch = (MdChange){0};
                    free(reports[i].data);
                    reports[i]=(MdBinaryOutput){0};
                }
            }
            if (!retained) p->changed = strcmp(previous,p->wire) != 0;
            if (planning && str_is(&response,field(&response,field(&response,0,"本体"),"理由"),
                                   "WEB_SOURCE_REQUIRED")) acquiring = true;
            collect_dependencies(&response,0,context,used);
            results[i].wire = p->wire;
            results[i].binary=reports[i].data;
            results[i].binary_size=reports[i].size;
            if (archived[i].data) {
                const MdRecorded proof={.binary=archived[i].data,.binary_size=archived[i].size};
                if (verify_output_descriptor(&proof,&response,md_decision_binary_descriptor(&response,0),
                                             MD_STRUCTURED_REPORT_LIMIT)) {
                    results[i].binary=proof.binary;
                    results[i].binary_size=proof.binary_size;
                }
            }
            results[i].kind = branch.kind;
            results[i].answer_count = branch.answer_count;
            memcpy(results[i].answers,branch.answers,sizeof(results[i].answers));
            for (size_t a = 0; a < branch.answer_count; ++a) {
                if (change->answer_count == MD_MAX_ANSWERS) return MD_ERROR;
                memcpy(change->answers[change->answer_count++],branch.answers[a],MD_ID_LIMIT+1);
            }
            results[i].active = branch.kind == MD_SAVE_JUDGMENT;
            if (results[i].active) ++adopted;
            else if ((context->input_profile->core_c50_revision >= 18) && compound_response(&response))
                ++responded;
            --remaining;
        }
        if (remaining == before) {
            if (!(context->input_profile->core_c50_revision >= 5) || unresolved_cycle) return MD_REJECTED;
            unresolved_cycle = true;
        }
    }
    if ((!compound_reports_fit(reports,n,all) ||
         !write_compound(context,j,conditions,details,parts,n,used,adopted,responded,NULL,decision)) &&
        (!arbitrate || !select_compound_parts(context,j,conditions,details,parts,results,n,
                                             used,reports,&adopted,decision))) return MD_REJECTED;
    change->track_judgment = true;
    /* The validated plan is durable. Its evaluated partials are not a second
       answer and do not update the conversation before acquisition. */
    if (acquiring) {
        *change = (MdChange){.track_judgment = true};
        return MD_OK;
    }
    if (adopted) {
        change->kind = MD_SAVE_JUDGMENT;
        memcpy(change->id,context->jid,strlen(context->jid)+1);
    }
    return save ? finish_compound_save(context,adopted,n,decision,change) : MD_OK;
}

/* An arbitrated response may drop a staged leaf. Only descriptors in the
   selected judgment own bytes in the final payload. */
static bool pack_compound_reports(const char *decision,const MdBinaryOutput reports[MD_COMPOUND_LIMIT],
                                  MdBinaryOutput *binary)
{
    MdJson final;
    if (!md_json_parse(&final,decision,strlen(decision))) return false;
    int parts=md_judgment_parts(&final,0);
    if (parts<0) return false;
    size_t sizes[MD_COMPOUND_LIMIT]={0};
    size_t total=0, slot=0;
    for (int part=final.nodes[parts].child;part>=0;part=final.nodes[part].next,++slot) {
        int leaf=field(&final,part,"判断");
        if (slot==MD_COMPOUND_LIMIT || !md_compound_report_size(&final,leaf,&sizes[slot])) return false;
        const size_t size=sizes[slot];
        if (!size) continue;
        if (size!=reports[slot].size || !reports[slot].data || size>MD_STRUCTURED_REPORT_LIMIT-total)
            return false;
        total+=size;
    }
    if (!total) return true;
    unsigned char *data=malloc(total);
    if (!data) return false;
    size_t offset=0;
    for (size_t i=0;i<slot;++i) {
        if (!sizes[i]) continue;
        memcpy(data+offset,reports[i].data,sizes[i]);
        offset+=sizes[i];
    }
    *binary=(MdBinaryOutput){data,total};
    return true;
}

static MdStatus evaluate_compound(const RequestContext *context, const MdJson *j, int items,bool save,
                                  int conditions, const Evaluation *domain, const DecisionDetails *details,
                                  char decision[MD_WIRE_CAP], MdChange *change)
{
    MdBinaryOutput reports[MD_COMPOUND_LIMIT]={0};
    MdStatus st=evaluate_compound_parts(context,j,items,save,conditions,domain,details,decision,change,reports);
    if (st==MD_OK && (context->input_profile->surface.c70_revision >= 59) && !context->rechecking && context->binary_output &&
        !pack_compound_reports(decision,reports,context->binary_output)) st=MD_ERROR;
    for (size_t i=0;i<MD_COMPOUND_LIMIT;++i) free(reports[i].data);
    return st;
}

MdStatus md_core_evaluate(const MdScope *scope, size_t turn, const MdInput *input,
                          const MdRecorded *records, size_t count, char decision[MD_WIRE_CAP],
                          MdChange *change) {
    return md_core_reevaluate(scope,turn,input,records,count,NULL,NULL,decision,change);
}

MdStatus md_core_step(const MdScope *scope, size_t turn, const MdInput *input,
                      const MdRecorded *records, char decision[MD_WIRE_CAP], MdChange *change) {
    if (!core_turn_valid(turn)) return MD_REJECTED;
    return md_core_evaluate(scope,turn,input,records,turn-1,decision,change);
}
