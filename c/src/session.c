#include "internal.h"
#include "core/journal.h"
#include "core/document.h"
#include "core/web_receipt.h"
#include "core/web_query.h"
#include "core/effect.h"
#include "core/knowledge.h"
#include "core/relation.h"
#include "input/input.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MD_RECHECK_VERSION "0.1.0-dev.C20.r3"
#define MD_DEPENDENCY_VERSION "0.1.0-dev.C50.r5"
#define MD_COMPACT_RECHECK_VERSION MD_INPUT_VERSION_C50_R32

typedef struct {
    char *origin, *request;
} MdRetainedInput;

typedef struct {
    char *effective[MD_MAX_TURNS];
    bool adopted[MD_MAX_TURNS];
    bool unavailable[MD_MAX_TURNS];
    bool has_effect;
} MdRecheckPlan;

typedef struct {
    char id[MD_ID_LIMIT+1];
    char boundary[MD_EFFECT_BOUNDARY_CAP];
    char *payload;
    MdArtifactFormat format;
    size_t bytes;
    size_t turn;
    size_t lookup_turn;
    size_t read_turn;
    MdEffectStatus status;
    bool cancelled;
} MdEffectRecord;

typedef enum { EFFECT_DISPATCHED, EFFECT_RECOVERED, EFFECT_INSPECTED } MdEffectObservation;

typedef struct {
    char id[MD_ID_LIMIT+1];
    char *url, *host;
    bool completed, rich;
    MdWebMode mode;
    char hash[65], retrieved_at[21];
    MdWebCandidate *candidates;
    size_t candidate_count;
} MdWebAttempt;

struct MdSession {
    MdScope scope;
    size_t accepted_turns;
    size_t generation;
    bool english;
    MdJournal *journal;
    MdKnowledge *knowledge;
    MdRecorded records[MD_MAX_TURNS];
    MdRetainedInput retained[MD_MAX_TURNS];
    bool legacy_rechecks;
    bool dependency_replay;
    bool replaying_effects;
    MdEffectPort *effect_port;
    MdEffectRecord effects[MD_MAX_TURNS];
    size_t effect_count, receipt_count;
    char web_host[MD_WEB_HOST_LIMIT+1];
    MdWebAttempt web[MD_MAX_TURNS];
};

bool md_identifier(const char *s, size_t n) {
    if (!s || n == 0 || n > MD_ID_LIMIT) return false;
    for (size_t i = 0; i < n; ++i) {
        char c = s[i];
        bool alnum = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                     (c >= '0' && c <= '9');
        if (!alnum && (i == 0 || (c != '-' && c != '_' && c != '.'))) return false;
    }
    return true;
}

bool md_make_id(char out[MD_ID_LIMIT + 1], const char *prefix, size_t turn) {
    int written = snprintf(out, MD_ID_LIMIT + 1, "%s-%zu", prefix, turn);
    return written > 0 && (size_t)written <= MD_ID_LIMIT;
}

char *md_copy(const char *s) {
    size_t length = strlen(s) + 1;
    char *dest = malloc(length);
    if (dest) memcpy(dest, s, length);
    return dest;
}

void md_record_start(MdWriter *w, const char *kind, const char *id, const MdScope *scope) {
    md_write(w, "{\"版\":1,\"種別\":");
    md_quote_n(w, kind, strlen(kind));
    md_write(w, ",\"識別\":");
    md_quote_n(w, id, strlen(id));
    md_write(w, ",\"範囲\":{\"主体\":");
    md_quote_n(w, scope->actor, strlen(scope->actor));
    md_write(w, ",\"会話\":");
    md_quote_n(w, scope->conversation, strlen(scope->conversation));
    md_write(w, "},");
}

MdSession *md_session_open(const char *actor, const char *conversation, const char *locale) {
    if (!actor || !conversation || !locale ||
        !md_identifier(actor, strlen(actor)) || !md_identifier(conversation, strlen(conversation)) ||
        (strcmp(locale, "ja") && strcmp(locale, "en"))) return NULL;
    MdSession *s = calloc(1, sizeof(*s));
    if (s) {
        memcpy(s->scope.actor, actor, strlen(actor) + 1);
        memcpy(s->scope.conversation, conversation, strlen(conversation) + 1);
        s->english = strcmp(locale, "en") == 0;
    }
    return s;
}

static MdStatus line_error(MdResult *r, const char *text, MdStatus status) {
    if (!r) return status;
    free(r->text);
    r->text = md_copy(text);
    return r->text ? status : MD_ERROR;
}

static void field_string(MdWriter *w, const char *key, const char *value) {
    md_quote_n(w,key,strlen(key));
    md_write(w,":");
    md_quote_n(w,value,strlen(value));
}

static void emit_dependency(MdWriter *w, const char *role, const char *id) {
    md_write(w,"{");
    field_string(w,"役割",role);
    md_write(w,",");
    field_string(w,"対象ID",id);
    md_write(w,"}");
}

static const char *text_field(const MdJson *j, int object, const char *key) {
    int n = md_json_get(j,object,key);
    if (n < 0 || j->nodes[n].kind != MD_JSON_STRING || !j->nodes[n].text_len ||
        memchr(j->nodes[n].text,'\0',j->nodes[n].text_len)) return NULL;
    return j->nodes[n].text;
}

static bool effect_id_valid(const char *id) {
    return id && strlen(id) == 39 && !memcmp(id,"effect-",7) &&
           strspn(id+7,"0123456789abcdef") == 32;
}

static MdEffectRecord *effect_record(MdSession *s, const char *id) {
    if (id) for (size_t i = 0; i < s->effect_count; ++i)
        if (!strcmp(s->effects[i].id,id)) return &s->effects[i];
    return NULL;
}

static bool inspect_access(MdSession *s, const char *intent_wire, MdEffectAccess *access,
                           MdJson *j, char fresh[MD_ID_LIMIT+1]) {
    if (!md_json_parse(j,intent_wire,strlen(intent_wire))) return false;
    if (s->replaying_effects) {
        int b = md_json_get(j,0,"本体");
        const char *id = text_field(j,b,"作用ID"), *boundary = text_field(j,b,"権限境界");
        int preflight_node = md_json_get(j,b,"保存許可境界");
        const char *checked = text_field(j,b,"保存許可境界");
        if (preflight_node >= 0 && (!checked || id || boundary)) return false;
        if (!id && !boundary) {
            const char *reason = text_field(j,b,"理由");
            bool stopped_export = reason && (!strcmp(reason,"EFFECT_RESULT_LIMIT") ||
                                             !strcmp(reason,"EFFECT_RESULT_UNAVAILABLE"));
            if (checked && (!stopped_export || strlen(checked) >= MD_EFFECT_BOUNDARY_CAP ||
                strspn(checked,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-") != strlen(checked)))
                return false;
            /* Older journals recorded the stopped export but omitted the
               preflight observation. Recompute only a stopping decision. */
            if (stopped_export) *access = (MdEffectAccess){.boundary=checked,.replay_preflight=true};
            return true;
        }
        if (!effect_id_valid(id) || !boundary || strlen(boundary) >= MD_EFFECT_BOUNDARY_CAP ||
            strspn(boundary,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-") != strlen(boundary))
            return false;
        *access = (MdEffectAccess){.id=id,.boundary=boundary};
        return true;
    }
    int op = md_json_get(j,md_json_get(j,0,"本体"),"操作");
    const char *method = text_field(j,op,"演算");
    if (!method || !s->journal || !s->effect_port) return true;
    const char *boundary = md_effect_boundary(s->effect_port);
    if (!strcmp(method,"作用送出")) {
        if (!md_effect_id(fresh)) return false;
        *access = (MdEffectAccess){.id=fresh,.boundary=boundary};
    } else if (!strcmp(method,"作用照合")) {
        MdEffectRecord *existing = effect_record(s,text_field(j,op,"作用ID"));
        if (existing && !strcmp(existing->boundary,boundary))
            *access = (MdEffectAccess){.id=existing->id,.boundary=existing->boundary};
    }
    return true;
}

static const char *const effect_statuses[] = {"成功","失敗","取消","結果不明"};
static const char *const effect_observations[] = {"送出","再開照合","要求照合"};

static bool make_receipt(const MdSession *s, const MdEffectRecord *record,
                         MdEffectStatus status, MdEffectObservation observation,
                         char wire[MD_WIRE_CAP]) {
    char id[MD_ID_LIMIT+1], intent[MD_ID_LIMIT+1], query[MD_ID_LIMIT+1];
    if (!md_make_id(id,"receipt",s->receipt_count+1) ||
        !md_make_id(intent,"judgment",record->turn)) return false;
    MdWriter w = {wire,0,MD_WIRE_CAP,true};
    md_record_start(&w,"作用結果",id,&s->scope);
    md_write(&w,"\"依存\":[");
    emit_dependency(&w,"作用意図",intent);
    if (observation == EFFECT_INSPECTED) {
        if (!md_make_id(query,"judgment",record->lookup_turn)) return false;
        md_write(&w,",");
        emit_dependency(&w,"照合要求",query);
    }
    md_write(&w,"],\"本体\":{");
    field_string(&w,"作用ID",record->id);
    md_write(&w,",");
    field_string(&w,"権限境界",record->boundary);
    md_write(&w,",");
    field_string(&w,"手段",md_artifact_method(record->format));
    md_write(&w,",");
    field_string(&w,"結果状態",effect_statuses[status]);
    md_write(&w,",");
    field_string(&w,"観測区分",effect_observations[observation]);
    if (record->format != MD_ARTIFACT_TEXT) {
        char count[64], hash[65];
        int n = snprintf(count,sizeof count,",\"バイト数\":%zu,",record->bytes);
        if (n < 1 || (size_t)n >= sizeof count || !md_artifact_sha256(record->payload,record->bytes,hash))
            return false;
        md_write(&w,count);
        field_string(&w,"SHA256",hash);
    }
    md_write(&w,"}}");
    return w.ok;
}

static void apply_receipt(MdSession *s, MdEffectRecord *record, MdEffectStatus status) {
    record->status = status;
    record->read_turn = s->accepted_turns;
    ++s->receipt_count;
}

static bool replay_receipt(MdSession *s, const char *wire) {
    MdJson j;
    if (!md_json_parse(&j,wire,strlen(wire))) return false;
    int b = md_json_get(&j,0,"本体");
    MdEffectRecord *record = effect_record(s,text_field(&j,b,"作用ID"));
    const char *result = text_field(&j,b,"結果状態"), *source = text_field(&j,b,"観測区分");
    if (!record || !result || !source) return false;
    int status = 0, mode = 0;
    while (status < 4 && strcmp(result,effect_statuses[status])) ++status;
    while (mode < 3 && strcmp(source,effect_observations[mode])) ++mode;
    if (status >= 4 || mode >= 3 || (status == MD_EFFECT_CANCELLED) != record->cancelled ||
        (mode == EFFECT_DISPATCHED && (s->accepted_turns != record->turn || record->read_turn)) ||
        (mode == EFFECT_INSPECTED && (record->lookup_turn != s->accepted_turns ||
                                     record->read_turn == record->lookup_turn)) ||
        (mode != EFFECT_DISPATCHED && record->status != MD_EFFECT_UNKNOWN && (MdEffectStatus)status != record->status) ||
        (mode != EFFECT_DISPATCHED && !record->cancelled && status == MD_EFFECT_FAILED &&
         record->status != MD_EFFECT_FAILED) ||
        (mode == EFFECT_RECOVERED && (record->status != MD_EFFECT_UNKNOWN || status == MD_EFFECT_UNKNOWN)))
        return false;
    char expected[MD_WIRE_CAP];
    if (!make_receipt(s,record,(MdEffectStatus)status,(MdEffectObservation)mode,expected) ||
        strcmp(expected,wire)) return false;
    apply_receipt(s,record,(MdEffectStatus)status);
    return true;
}

static MdStatus observe_effect(MdSession *s, MdEffectRecord *record,
                               MdEffectObservation mode, MdResult *out) {
    MdEffectStatus status = record->status;
    if (record->cancelled) status = MD_EFFECT_CANCELLED;
    else if (mode == EFFECT_DISPATCHED)
        status = md_effect_dispatch(s->effect_port,record->id,record->format,record->payload,record->bytes);
    else if (status == MD_EFFECT_UNKNOWN)
        status = md_effect_reconcile(s->effect_port,record->id,record->format,record->payload,record->bytes);
    if (mode == EFFECT_RECOVERED && status == MD_EFFECT_UNKNOWN) return MD_OK;
    char wire[MD_WIRE_CAP];
    if (!make_receipt(s,record,status,mode,wire) || !md_journal_append_receipt(s->journal,wire)) {
        record->status = MD_EFFECT_UNKNOWN;
        return line_error(out,s->english ? "The effect result was not recorded. Reconcile its ID before any retry." :
                          "作用結果を記録できませんでした。作用IDを再照合してください。",MD_ERROR);
    }
    apply_receipt(s,record,status);
    if (!out) return MD_OK;
    out->effect_wire = md_copy(wire);
    free(out->text);
    out->text = md_output_render(wire,s->english);
    return out->effect_wire && out->text ? MD_OK : MD_ERROR;
}

static const char *selected_web_url(const MdSession *s, const MdWebQuery *query) {
    if (!query->index_id && !query->latest_catalog) return query->url;
    for (size_t i = s->accepted_turns; i != 0; --i) {
        const MdWebAttempt *a = &s->web[i-1];
        if (query->latest_catalog && s->records[i-1].topic_break) break;
        if (!a->url || a->mode == MD_WEB_SOURCE) continue;
        if (query->index_id && strcmp(a->id,query->index_id)) continue;
        /* A newer search with no usable candidates cannot resolve into an older one. */
        return a->completed && query->candidate <= a->candidate_count ?
               a->candidates[query->candidate-1].url : NULL;
    }
    return NULL;
}

static bool inspect_web_access(const MdSession *s, const char *request, const char *replay,
                               MdWebAccess *access, char fresh[MD_ID_LIMIT+1],
                               char host[MD_WEB_HOST_LIMIT+1], char saved_id[MD_ID_LIMIT+1],
                               char requested[MD_DOCUMENT_SOURCE_LIMIT+1]) {
    if (!replay && (!s->journal || !s->web_host[0])) return true;
    MdJson j;
    if (!md_json_parse(&j,request,strlen(request))) return false;
    int op = md_json_get(&j,md_json_get(&j,0,"本体"),"操作");
    if (!md_web_operation(text_field(&j,op,"演算"))) return true;
    MdWebQuery query;
    if (!md_web_query_read(&j,op,&query)) return true;
    const char *url = selected_web_url(s,&query);
    if (!url || strlen(url) > MD_DOCUMENT_SOURCE_LIMIT) return true;
    memcpy(requested,url,strlen(url)+1);
    if (replay) {
        MdJson stored;
        if (!md_json_parse(&stored,replay,strlen(replay))) return false;
        int metadata = md_json_get(&stored,md_json_get(&stored,0,"本体"),"外部取得");
        if (metadata < 0) return true;
        const char *recorded_host = text_field(&stored,metadata,"許可ホスト");
        const char *id = text_field(&stored,metadata,"作用ID");
        if (!effect_id_valid(id) || !recorded_host || strlen(recorded_host) > MD_WEB_HOST_LIMIT)
            return false;
        memcpy(host,recorded_host,strlen(recorded_host)+1);
        memcpy(saved_id,id,strlen(id)+1);
        int version = md_json_get(&stored,metadata,"観測版");
        if (version >= 0 && (stored.nodes[version].kind != MD_JSON_NUMBER ||
                            strcmp(stored.nodes[version].text,"2"))) return false;
        access->rich = version >= 0;
        if (query.has_age) {
            const char *stamp = text_field(&stored,metadata,"鮮度基準");
            if (!access->rich || !md_web_stamp_valid(stamp)) return false;
            memcpy(access->evaluated_at,stamp,21);
        }
    } else {
        access->rich = true;
        memcpy(host,s->web_host,strlen(s->web_host)+1);
        if (query.has_age && !md_web_clock(access->evaluated_at)) return false;
    }
    if (!md_web_url_allowed(requested,host)) return replay == NULL;
    access->host = host;
    access->url = requested;
    for (size_t i = s->accepted_turns; i != 0; --i) {
        const MdWebAttempt *prior = &s->web[i-1];
        if (!prior->url || prior->mode != query.mode ||
            !md_web_same_resource(prior->url,requested,host)) continue;
        if (!prior->completed) {
            access->pending = true;
            access->id = prior->id;
            return true;
        }
        if (query.reuse && s->records[i-1].active) {
            if (!query.has_age || md_web_fresh(prior->retrieved_at,access->evaluated_at,query.maximum_age)) {
                access->id = prior->id;
                access->cached_document = s->records[i-1].id;
                return true;
            }
            /* An older snapshot of the same resource cannot be fresher than this one. */
            break;
        }
    }
    if (!replay && !md_effect_id(fresh)) return false;
    access->id = replay ? saved_id : fresh;
    return true;
}

static MdWebReceiptPolicy web_policy(const MdSession *s, size_t turn, const MdWebAttempt *attempt) {
    MdWebReceiptPolicy policy = {attempt->mode,attempt->rich,NULL,NULL};
    if (!attempt->rich || attempt->mode != MD_WEB_SOURCE) return policy;
    for (size_t i = turn-1; i != 0; --i) {
        const MdWebAttempt *prior = &s->web[i-1];
        if (prior->url && prior->mode == MD_WEB_SOURCE && prior->hash[0] &&
            s->records[i-1].active && md_web_same_resource(prior->url,attempt->url,attempt->host)) {
            policy.previous_evidence = s->records[i-1].id;
            policy.previous_hash = prior->hash;
            break;
        }
    }
    return policy;
}

static bool prepare_web_record(const MdSession *s, size_t turn, const MdWebAttempt *attempt,
                               const MdWebObservation *observation, char **material,
                               MdWebCandidate **candidates, size_t *candidate_count) {
    *material = NULL;
    *candidates = NULL;
    *candidate_count = 0;
    if (md_web_has_material(observation,attempt->mode)) {
        char wire[MD_WIRE_CAP];
        if (!md_document_encode_web(&s->scope,turn,attempt->id,attempt->host,observation,
                                    attempt->rich,wire)) return false;
        *material = md_copy(wire);
        return *material != NULL;
    }
    if (!attempt->rich || attempt->mode == MD_WEB_SOURCE ||
        observation->interpreted != MD_WEB_OK || !observation->content.candidate_count) return true;
    *candidate_count = observation->content.candidate_count;
    *candidates = malloc(*candidate_count * sizeof(**candidates));
    if (!*candidates) return false;
    memcpy(*candidates,observation->content.candidates,*candidate_count * sizeof(**candidates));
    return true;
}

static void accept_web_result(MdSession *s, size_t turn, const MdWebObservation *o, char *material,
                              MdWebCandidate *candidates, size_t count) {
    MdWebAttempt *attempt = &s->web[turn-1];
    attempt->completed = true;
    attempt->candidates = candidates;
    attempt->candidate_count = count;
    if (material) {
        memcpy(attempt->hash,o->response.content_sha256,sizeof(attempt->hash));
        memcpy(attempt->retrieved_at,o->response.retrieved_at,sizeof(attempt->retrieved_at));
        MdRecorded *r = &s->records[turn-1];
        (void)md_make_id(r->id,"evidence",turn);
        r->wire = material;
        r->kind = MD_SAVE_EVIDENCE;
        r->active = true;
        ++s->generation;
    }
}

static bool replay_web_result(MdSession *s, const char *wire, const char *id) {
    for (size_t i = 0; i < s->accepted_turns; ++i) {
        MdWebAttempt *attempt = &s->web[i];
        if (!attempt->url || strcmp(attempt->id,id)) continue;
        MdWebReceiptPolicy policy = web_policy(s,i+1,attempt);
        MdWebObservation observation;
        if (attempt->completed ||
            !md_web_receipt_decode(&s->scope,i+1,id,attempt->url,attempt->host,wire,&policy,&observation))
            return false;
        char *material;
        MdWebCandidate *candidates;
        size_t count;
        if (!prepare_web_record(s,i+1,attempt,&observation,&material,&candidates,&count)) return false;
        accept_web_result(s,i+1,&observation,material,candidates,count);
        return true;
    }
    return false;
}

static MdStatus dispatch_web(MdSession *s, size_t turn, MdResult *out) {
    MdWebAttempt *attempt = &s->web[turn-1];
    MdWebReceiptPolicy policy = web_policy(s,turn,attempt);
    MdWebObservation observation = {0};
    observation.response.status = md_web_fetch(attempt->url,attempt->host,&observation.response);
    md_web_observe(&observation,attempt->host,attempt->mode);
    char *material;
    MdWebCandidate *candidates;
    size_t count;
    char receipt[MD_WIRE_CAP];
    if (!prepare_web_record(s,turn,attempt,&observation,&material,&candidates,&count) ||
        !md_web_receipt_encode(&s->scope,turn,attempt->id,attempt->url,attempt->host,
                               &observation,&policy,receipt)) {
        free(material);
        free(candidates);
        material = NULL;
        candidates = NULL;
        count = 0;
        observation.response.status = MD_WEB_LIMIT;
        observation.response.body_size = 0;
        observation.response.content_sha256[0] = '\0';
        memset(&observation.content,0,sizeof(observation.content));
        md_web_observe(&observation,attempt->host,attempt->mode);
        if (!md_web_receipt_encode(&s->scope,turn,attempt->id,attempt->url,attempt->host,
                                   &observation,&policy,receipt)) return MD_ERROR;
    }
    if (!md_journal_append_receipt(s->journal,receipt)) {
        free(material);
        free(candidates);
        return line_error(out,s->english ? "The acquisition outcome was not recorded." :
                                      "ウェブ取得の結果を保存できませんでした。",MD_ERROR);
    }
    accept_web_result(s,turn,&observation,material,candidates,count);
    out->effect_wire = md_copy(receipt);
    free(out->text);
    out->text = md_output_render(receipt,s->english);
    return out->effect_wire && out->text ? MD_OK : MD_ERROR;
}

static bool wire_depends_on(const char *wire, const char *id) {
    MdJson json;
    if (!md_json_parse(&json,wire,strlen(wire))) return false;
    int deps = md_json_get(&json,0,"依存");
    if (deps < 0 || json.nodes[deps].kind != MD_JSON_ARRAY) return false;
    size_t n = strlen(id);
    for (int i = json.nodes[deps].child; i >= 0; i = json.nodes[i].next) {
        int target = md_json_get(&json,i,"対象ID");
        if (target >= 0 && json.nodes[target].kind == MD_JSON_STRING &&
            json.nodes[target].text_len >= n && !memcmp(json.nodes[target].text,id,n) &&
            (json.nodes[target].text_len == n || json.nodes[target].text[n] == '.')) return true;
    }
    return false;
}

static bool legacy_cancellation(const MdSession *s, const char *id, bool invalid[MD_MAX_TURNS]) {
    bool found = false;
    for (size_t i = 0; i < s->accepted_turns; ++i) {
        const MdRecorded *r = &s->records[i];
        if (!r->active) continue;
        if (!strcmp(r->id,id)) {
            invalid[i] = true;
            found = true;
        }
        for (size_t j = 0; j < i && !invalid[i]; ++j)
            if (invalid[j] && wire_depends_on(r->wire,s->records[j].id)) invalid[i] = true;
    }
    return found;
}

static bool legacy_rechecks(MdWriter *w, const MdSession *s, size_t turn, const MdChange *change,
                     const MdInput *input, const bool invalid[MD_MAX_TURNS]) {
    MdRecorded prospective[MD_MAX_TURNS];
    memcpy(prospective,s->records,sizeof(prospective));
    for (size_t i = 0; i < s->accepted_turns; ++i)
        if (invalid[i]) prospective[i].active = false;
    MdRecorded *entry = &prospective[turn-1];
    memcpy(entry->id,change->id,strlen(change->id)+1);
    entry->wire = input->request;
    entry->kind = MD_SAVE_EVIDENCE;
    entry->active = true;

    md_write(w,",\"再評価\":[");
    bool first = true;
    for (size_t i = 0; i < s->accepted_turns; ++i) {
        const MdRecorded *record = &s->records[i];
        if (!invalid[i] || record->kind != MD_SAVE_JUDGMENT) continue;
        MdJson j;
        if (!md_json_parse(&j,record->wire,strlen(record->wire))) return false;
        int body = md_json_get(&j,0,"本体");
        int atom = md_json_get(&j,body,"照会命題");
        const char *result = "再入力待ち";
        MdRelResult support = {0};
        if (atom >= 0 && md_json_get(&j,body,"条件評価") < 0) {
            MdRelStatus status = md_rel_support(&j,atom,prospective,turn,&support);
            if (status == MD_REL_ERROR || status == MD_REL_INVALID) return false;
            if (status == MD_REL_LIMIT) result = "資源上限";
            else if (support.truth == MD_TRUTH_TRUE) result = "真";
            else if (support.truth == MD_TRUTH_FALSE) result = "偽";
            else if (support.truth == MD_TRUTH_CONFLICT) result = "矛盾";
            else result = "未知";
        }
        if (!first) md_write(w,",");
        first = false;
        md_write(w,"{");
        field_string(w,"対象ID",record->id);
        md_write(w,",");
        field_string(w,"判定",result);
        md_write(w,",\"根拠参照\":[");
        bool first_ref = true;
        for (size_t ri = 0; ri < turn; ++ri) if (support.used[ri]) {
            if (!first_ref) md_write(w,",");
            first_ref = false;
            md_quote_n(w,prospective[ri].id,strlen(prospective[ri].id));
        }
        md_write(w,"]}");
    }
    md_write(w,"]");
    return w->ok;
}


static bool dependency_invalidation(const MdSession *s, const char *id,
                                    bool invalid[MD_MAX_TURNS]) {
    if (s->legacy_rechecks) return !id || legacy_cancellation(s,id,invalid);
    size_t count = s->accepted_turns;
    if (id) {
        size_t changed = 0;
        while (changed < count && (!s->records[changed].active || strcmp(s->records[changed].id,id)))
            ++changed;
        if (changed == count) return false;
        invalid[changed] = true;
    }
    size_t queue[MD_MAX_TURNS];
    size_t queued = 0;
    for (size_t i = 0; i < count; ++i) if (invalid[i]) queue[queued++] = i;
    if (!queued) return true;

    /* A refreshed judgment may cite a later record. Establish transitive
       dependency reachability with explicit edges instead of assuming the
       originally recorded turn ordering for all source records. */
    bool edges[MD_MAX_TURNS][MD_MAX_TURNS] = {{false}};
    for (size_t i = 0; i < count; ++i) {
        if (!s->records[i].active &&
            (s->records[i].kind != MD_SAVE_JUDGMENT || s->records[i].cancelled)) continue;
        MdJson j;
        const char *wire = md_record_wire(&s->records[i]);
        if (!wire || !md_json_parse(&j,wire,strlen(wire))) return false;
        int deps = md_json_get(&j,0,"依存");
        if (deps < 0) continue;
        if (j.nodes[deps].kind != MD_JSON_ARRAY) return false;
        for (int d = j.nodes[deps].child; d >= 0; d = j.nodes[d].next) {
            int target = md_json_get(&j,d,"対象ID");
            if (target < 0 || j.nodes[target].kind != MD_JSON_STRING) return false;
            const MdJsonNode *key = &j.nodes[target];
            for (size_t x = 0; x < count; ++x) {
                const char *candidate = s->records[x].id;
                size_t n = strlen(candidate);
                if (n && n <= key->text_len && !memcmp(key->text,candidate,n) &&
                    (n == key->text_len || (s->records[x].kind == MD_SAVE_JUDGMENT && key->text[n] == '.')))
                    edges[x][i] = true;
            }
        }
    }

    for (size_t i = 0; i < queued; ++i) {
        for (size_t x = 0; x < count; ++x) {
            if (!invalid[x] && edges[queue[i]][x]) {
                invalid[x] = true;
                queue[queued++] = x;
            }
        }
    }
    return true;
}

static void release_rechecks(MdRecheckPlan *plan) {
    for (size_t i = 0; i < MD_MAX_TURNS; ++i) free(plan->effective[i]);
}

static bool read_origin(MdJson *j, const char *wire, const MdJsonNode **text,
                        bool *structured) {
    if (!wire || !md_json_parse(j,wire,strlen(wire))) return false;
    int b = md_json_get(j,0,"本体");
    int t = md_json_get(j,b,"原文"), mode = md_json_get(j,b,"入力種別");
    if (t < 0 || mode < 0 || j->nodes[t].kind != MD_JSON_STRING ||
        j->nodes[mode].kind != MD_JSON_STRING ||
        memchr(j->nodes[mode].text,'\0',j->nodes[mode].text_len)) return false;
    *structured = !strcmp(j->nodes[mode].text,"構造入力");
    if (!*structured && strcmp(j->nodes[mode].text,"自然文") &&
        strcmp(j->nodes[mode].text,"資料本文")) return false;
    *text = &j->nodes[t];
    return true;
}

void md_write_json(MdWriter *w, const MdJson *j, int at) {
    const MdJsonNode *node = &j->nodes[at];
    switch (node->kind) {
    case MD_JSON_OBJECT:
    case MD_JSON_ARRAY: {
        bool object = node->kind == MD_JSON_OBJECT;
        md_write(w,object ? "{" : "[");
        for (int i = node->child; i >= 0 && w->ok; i = j->nodes[i].next) {
            if (i != node->child) md_write(w,",");
            if (object) {
                md_quote_n(w,j->nodes[i].key,j->nodes[i].key_len);
                md_write(w,":");
            }
            md_write_json(w,j,i);
        }
        md_write(w,object ? "}" : "]");
        break;
    }
    case MD_JSON_STRING: md_quote_n(w,node->text,node->text_len); break;
    case MD_JSON_NUMBER: md_write(w,node->text); break;
    case MD_JSON_TRUE: md_write(w,"true"); break;
    case MD_JSON_FALSE: md_write(w,"false"); break;
    case MD_JSON_NULL: md_write(w,"null"); break;
    }
}

static const char *const recheck_required[] = {"状態","採否","理由"};

static bool recheck_fields(MdJson *j, const char *wire, int *body, int *dependencies) {
    if (!md_json_parse(j,wire,strlen(wire))) return false;
    *body = md_json_get(j,0,"本体");
    *dependencies = md_json_get(j,0,"依存");
    if (*dependencies < 0 || j->nodes[*dependencies].kind != MD_JSON_ARRAY) return false;
    for (size_t i = 0; i < sizeof recheck_required / sizeof recheck_required[0]; ++i) {
        int key = md_json_get(j,*body,recheck_required[i]);
        if (key < 0 || j->nodes[key].kind != MD_JSON_STRING) return false;
    }
    return true;
}

static bool recheck_result(MdWriter *w, const char *id, const char *decision) {
    md_write(w,"{");
    field_string(w,"対象ID",id);
    if (!decision) {
        md_write(w,",\"状態\":\"確認待ち\",\"採否\":\"未確定\","
                   "\"理由\":\"DEPENDENCY_NOT_AVAILABLE\",\"依存\":[]}");
        return w->ok;
    }

    MdJson j;
    int body, dependencies;
    if (!recheck_fields(&j,decision,&body,&dependencies)) return false;
    static const char *const optional[] = {"条件評価","成果"};
    for (size_t i = 0; i < sizeof recheck_required / sizeof recheck_required[0]; ++i) {
        int key = md_json_get(&j,body,recheck_required[i]);
        md_write(w,",");
        field_string(w,recheck_required[i],j.nodes[key].text);
    }
    md_write(w,",\"依存\":");
    md_write_json(w,&j,dependencies);
    for (size_t i = 0; i < sizeof optional / sizeof optional[0]; ++i) {
        int key = md_json_get(&j,body,optional[i]);
        if (key < 0) continue;
        md_write(w,",");
        md_quote_n(w,optional[i],strlen(optional[i]));
        md_write(w,":");
        md_write_json(w,&j,key);
    }
    md_write(w,"}");
    return w->ok;
}

static MdStatus evaluate_saved(const MdSession *s, size_t i, const MdRecorded *records, size_t count,
                               const char *prior_wire, const MdChangedJudgments *changed,
                               char decision[MD_WIRE_CAP], MdChange *outcome) {
    const MdRetainedInput *prior = &s->retained[i];
    MdJson origin;
    const MdJsonNode *source;
    bool structured;
    if (!prior->request || !read_origin(&origin,prior->origin,&source,&structured))
        return MD_ERROR;
    size_t origin_len = strlen(prior->origin), request_len = strlen(prior->request);
    MdInput original;
    if (origin_len >= sizeof original.origin || request_len >= sizeof original.request)
        return MD_ERROR;
    memcpy(original.origin,prior->origin,origin_len+1);
    memcpy(original.request,prior->request,request_len+1);
    original.source = source->text;
    original.source_len = source->text_len;
    original.rechecking = true;
    original.effect_access = NULL;
    original.web_access = NULL;
    original.reference_time = NULL;
    MdJson clock_reference;
    if (prior_wire && strstr(prior_wire,"日時基準") && md_json_parse(&clock_reference,prior_wire,strlen(prior_wire)))
        original.reference_time = text_field(&clock_reference,md_json_get(&clock_reference,0,"本体"),"日時基準");
    original.knowledge = s->knowledge;
    return md_core_reevaluate(&s->scope,i+1,&original,records,count,prior_wire,changed,decision,outcome);
}

static void add_prospective_evidence(MdRecorded *entry, const MdChange *change, const MdInput *input) {
    memcpy(entry->id,change->id,strlen(change->id)+1);
    entry->wire = input->request;
    entry->kind = MD_SAVE_EVIDENCE;
    entry->active = true;
}

static bool scalar_changes_reference(const MdSession *s, const MdChange *change,
                                     const char *ref) {
    if (!strcmp(ref,change->id)) return true;
    if (!change->replaces[0]) return false;
    for (size_t i = 0; i < s->accepted_turns; ++i) {
        if (strcmp(ref,s->records[i].id)) continue;
        size_t at = i;
        for (;;) {
            if (!strcmp(change->replaces,s->records[at].id)) return true;
            size_t next = s->records[at].replacement_turn;
            if (next <= at + 1 || next > s->accepted_turns) return false;
            at = next - 1;
        }
    }
    return false;
}

static bool affected_claim_conditions(const MdSession *s, const MdChange *change,
                                      const MdJson *claim, int conditions, bool *affected) {
    *affected = false;
    for (int i = claim->nodes[conditions].child; i >= 0; i = claim->nodes[i].next) {
        const char *id = claim->nodes[i].text;
        for (size_t k = 0; k < s->accepted_turns; ++k) {
            const MdRecorded *r = &s->records[k];
            if (!r->active || r->kind != MD_SAVE_CONDITION || strcmp(r->id,id)) continue;
            MdJson condition;
            if (!r->wire || !md_json_parse(&condition,r->wire,strlen(r->wire))) return false;
            for (size_t node = 0; node < condition.count; ++node) {
                if (condition.nodes[node].kind != MD_JSON_OBJECT) continue;
                const char *type = text_field(&condition,(int)node,"種別");
                const char *ref = text_field(&condition,(int)node,"識別");
                if (type && ref && !strcmp(type,"根拠参照") &&
                     scalar_changes_reference(s,change,ref)) {
                    *affected = true;
                    return true;
                }
            }
            break;
        }
    }
    return true;
}

static bool mark_related_judgments(const MdSession *s, size_t turn, const MdChange *change,
                                   const MdInput *input, bool invalid[MD_MAX_TURNS]) {
    MdJson material;
    if (!md_json_parse(&material,input->request,strlen(input->request))) return false;
    int body = md_json_get(&material,0,"本体");
    bool relation = md_json_get(&material,body,"命題") >= 0 || md_json_get(&material,body,"規則") >= 0;
    bool changed_claims[MD_MAX_TURNS] = {false};
    if (!relation) {
        if (md_json_get(&material,body,"値") < 0) return true;
        bool any = false;
        for (size_t i = 0; i < s->accepted_turns; ++i) {
            const MdRecorded *r = &s->records[i];
            if (!r->active || r->kind != MD_SAVE_EVIDENCE || !r->wire) continue;
            MdJson stored;
            if (!md_json_parse(&stored,r->wire,strlen(r->wire))) return false;
            MdRelDocument source;
            if (!md_rel_web_evidence(&stored,md_json_get(&stored,0,"本体"),&source)) continue;
            if (!affected_claim_conditions(s,change,&stored,source.conditions,&changed_claims[i]))
                return false;
            any |= changed_claims[i];
        }
        if (!any) return true;
    }

    MdRecorded prospective[MD_MAX_TURNS];
    memcpy(prospective,s->records,sizeof prospective);
    for (size_t i = 0; i < s->accepted_turns; ++i) {
        if (invalid[i]) prospective[i].active = false;
        if (change->replaces[0] && !strcmp(prospective[i].id,change->replaces))
            prospective[i].replacement_turn = turn;
    }
    add_prospective_evidence(&prospective[turn-1],change,input);
    for (size_t i = 0; i < s->accepted_turns; ++i) {
        const MdRecorded *record = &s->records[i];
        if (invalid[i] || record->kind != MD_SAVE_JUDGMENT || record->cancelled) continue;
        const char *old = md_record_wire(record);
        MdJson decision;
        if (!md_json_parse(&decision,old,strlen(old))) return false;
        bool affected = false;
        if (relation) {
            affected = md_rel_material_may_affect(&material,&decision,prospective,turn);
        } else {
            for (size_t k = 0; k < s->accepted_turns && !affected; ++k) {
                if (!changed_claims[k]) continue;
                const char *wire = s->records[k].wire;
                MdJson claim;
                if (!md_json_parse(&claim,wire,strlen(wire))) return false;
                affected = md_rel_material_may_affect(&claim,&decision,prospective,turn);
            }
        }
        if (!affected) continue;
        char next[MD_WIRE_CAP];
        MdChange outcome = {0};
        MdStatus status = evaluate_saved(s,i,prospective,turn,NULL,NULL,next,&outcome);
        if (status == MD_ERROR) return false;
        if (status == MD_OK && strcmp(old,next)) invalid[i] = true;
    }
    return true;
}

static bool plan_rechecks(const MdSession *s, size_t turn, const MdChange *change,
                          const MdInput *input, const bool invalid[MD_MAX_TURNS],
                          MdRecheckPlan *plan) {
    MdRecorded prospective[MD_MAX_TURNS];
    memcpy(prospective,s->records,sizeof prospective);
    for (size_t i = 0; i < s->accepted_turns; ++i) {
        if (invalid[i]) prospective[i].active = false;
        if (change->replaces[0] && !strcmp(prospective[i].id,change->replaces))
            prospective[i].replacement_turn = turn;
    }
    if (change->kind == MD_SAVE_EVIDENCE)
        add_prospective_evidence(&prospective[turn-1],change,input);

    for (size_t i = 0; i < s->accepted_turns; ++i) {
        const MdRecorded *record = &s->records[i];
        if (!invalid[i] || record->kind != MD_SAVE_JUDGMENT ||
            (change->kind == MD_CANCEL_RECORD && !strcmp(record->id,change->id))) continue;
        char decision[MD_WIRE_CAP];
        MdChange outcome = {0};
        MdStatus status = evaluate_saved(s,i,prospective,turn,NULL,NULL,decision,&outcome);
        if (status != MD_OK && status != MD_REJECTED) return false;
        plan->has_effect |= outcome.effect != MD_EFFECT_NONE || outcome.fetch_web;
        if (status == MD_REJECTED) {
            plan->unavailable[i] = true;
            continue;
        }
        if (outcome.kind != MD_KEEP_STATE &&
            (outcome.kind != MD_SAVE_JUDGMENT || strcmp(outcome.id,record->id))) return false;
        plan->effective[i] = md_copy(decision);
        if (!plan->effective[i]) return false;
        plan->adopted[i] = outcome.kind == MD_SAVE_JUDGMENT;
        prospective[i].effective_wire = plan->effective[i];
        prospective[i].active = plan->adopted[i];
    }
    return true;
}

static bool add_changed_id(MdChangedJudgments *changed, const char *id) {
    size_t i = 0;
    while (i < changed->count && strcmp(changed->ids[i],id)) ++i;
    if (i == changed->count) {
        if (i == MD_CHANGED_JUDGMENTS) return false;
        memcpy(changed->ids[i],id,strlen(id)+1);
        ++changed->count;
    }
    changed->revision[i] = ++changed->current;
    return true;
}

static bool add_changed_judgment(MdChangedJudgments *changed, const MdJson *j, int root) {
    int at = md_json_get(j,root,"識別");
    if (at < 0 || j->nodes[at].kind != MD_JSON_STRING ||
        !md_identifier(j->nodes[at].text,j->nodes[at].text_len)) return false;
    return add_changed_id(changed,j->nodes[at].text);
}

static bool same_judgment(const MdJson *before, int old_root, const MdJson *after, int new_root) {
    if (old_root < 0 || new_root < 0) return false;
    char a[MD_WIRE_CAP], b[MD_WIRE_CAP];
    MdWriter left = {a,0,sizeof a,true}, right = {b,0,sizeof b,true};
    md_write_json(&left,before,old_root);
    md_write_json(&right,after,new_root);
    return left.ok && right.ok && !strcmp(a,b);
}

static int part_judgment(const MdJson *j, int parts, const char *id) {
    if (parts < 0) return -1;
    for (int p = j->nodes[parts].child; p >= 0; p = j->nodes[p].next) {
        int child = md_json_get(j,p,"判断"), name = md_json_get(j,child,"識別");
        if (name >= 0 && j->nodes[name].kind == MD_JSON_STRING && !strcmp(j->nodes[name].text,id)) return child;
    }
    return -1;
}

static bool add_changed_parts(MdChangedJudgments *changed, const MdJson *a, const MdJson *b) {
    int left = md_judgment_parts(a,0), right = md_judgment_parts(b,0);
    if (left < 0) return true;
    for (int p = a->nodes[left].child; p >= 0; p = a->nodes[p].next) {
        int child = md_json_get(a,p,"判断"), id = md_json_get(a,child,"識別");
        if (id < 0 || a->nodes[id].kind != MD_JSON_STRING) return false;
        int peer = part_judgment(b,right,a->nodes[id].text);
        if (!same_judgment(a,child,b,peer) && !add_changed_judgment(changed,a,child)) return false;
    }
    return true;
}

static bool affected_judgment(const MdJson *j, const MdChangedJudgments *changed) {
    if (md_judgment_affected(j,0,changed)) return true;
    int parts = md_judgment_parts(j,0);
    if (parts >= 0)
        for (int p = j->nodes[parts].child; p >= 0; p = j->nodes[p].next)
            if (md_judgment_affected(j,md_json_get(j,p,"判断"),changed)) return true;
    return false;
}

static bool seed_adopted_judgment(MdChangedJudgments *changed, const MdJson *j) {
    if (!add_changed_judgment(changed,j,0)) return false;
    int parts = md_judgment_parts(j,0);
    if (parts >= 0)
        for (int p = j->nodes[parts].child; p >= 0; p = j->nodes[p].next) {
            int child = md_json_get(j,p,"判断");
            const char *adoption = text_field(j,md_json_get(j,child,"本体"),"採否");
            if (adoption && !strcmp(adoption,"採用") && !add_changed_judgment(changed,j,child))
                return false;
        }
    return true;
}

static bool converged_rechecks(const MdSession *s, size_t turn, const MdInput *input,
                               const MdChange *change, char current[MD_WIRE_CAP],
                               bool invalid[MD_MAX_TURNS], MdRecheckPlan *plan) {
    MdRecorded prospective[MD_MAX_TURNS];
    memcpy(prospective,s->records,sizeof prospective);
    MdChangedJudgments changed = {.dependency_roles_only=true};
    size_t viewed[MD_MAX_TURNS] = {0};
    bool incoming = change->kind == MD_SAVE_JUDGMENT;
    size_t visit_count = turn-1;
    if (incoming) {
        MdJson candidate;
        if (!md_json_parse(&candidate,current,strlen(current)) || !seed_adopted_judgment(&changed,&candidate))
            return false;
        MdRecorded *entry = &prospective[turn-1];
        memcpy(entry->id,change->id,strlen(change->id)+1);
        entry->wire = current;
        entry->kind = MD_SAVE_JUDGMENT;
        entry->active = true;
        viewed[turn-1] = changed.current;
        if (md_judgment_parts(&candidate,0) >= 0) visit_count = turn;
    } else {
        prospective[turn-1].condition_revision = change->condition_revision;
        if (!add_changed_id(&changed,change->condition_revision.leaf)) return false;
    }

    /* A later source can satisfy an earlier dependency. A judgment is revisited
       only when one of its exact references has changed since its last evaluation. */
    size_t evaluations = 0;
    bool progressed;
    do {
        progressed = false;
        for (size_t i = 0; i < visit_count; ++i) {
            MdRecorded *record = &prospective[i];
            if (record->kind != MD_SAVE_JUDGMENT || record->cancelled || viewed[i] == changed.current)
                continue;
            const char *prior = md_record_wire(record);
            MdJson old;
            if (!prior || !md_json_parse(&old,prior,strlen(prior))) return false;
            changed.after = viewed[i];
            viewed[i] = changed.current;
            if (!affected_judgment(&old,&changed)) continue;
            if (++evaluations > MD_CHANGED_JUDGMENTS) return false;

            char decision[MD_WIRE_CAP];
            MdChange outcome = {0};
            MdStatus status;
            if (i+1 == turn) {
                MdInput replay = *input;
                replay.rechecking = true;
                replay.effect_access = NULL;
                replay.web_access = NULL;
                status = md_core_reevaluate(&s->scope,turn,&replay,prospective,turn,prior,&changed,decision,&outcome);
            } else {
                status = evaluate_saved(s,i,prospective,turn,prior,&changed,decision,&outcome);
            }
            if (status != MD_OK || outcome.effect != MD_EFFECT_NONE || outcome.fetch_web ||
                (outcome.kind != MD_KEEP_STATE &&
                 (outcome.kind != MD_SAVE_JUDGMENT || strcmp(outcome.id,record->id)))) return false;
            if (!strcmp(prior,decision)) continue;

            MdJson next;
            if (!md_json_parse(&next,decision,strlen(decision)) || !add_changed_judgment(&changed,&next,0) ||
                !add_changed_parts(&changed,&old,&next) || !add_changed_parts(&changed,&next,&old)) return false;
            char *replacement = md_copy(decision);
            if (!replacement) return false;
            free(plan->effective[i]);
            plan->effective[i] = replacement;
            plan->adopted[i] = outcome.kind == MD_SAVE_JUDGMENT;
            record->effective_wire = replacement;
            record->active = plan->adopted[i];
            viewed[i] = changed.current;
            progressed = true;
        }
    } while (progressed);

    for (size_t i = 0; i < turn-1; ++i) {
        if (plan->effective[i] && !strcmp(md_record_wire(&s->records[i]),plan->effective[i]) &&
            s->records[i].active == plan->adopted[i]) {
            free(plan->effective[i]);
            plan->effective[i] = NULL;
        }
        invalid[i] = plan->effective[i] != NULL;
    }
    if (plan->effective[turn-1]) {
        if (!plan->adopted[turn-1]) return false;
        memcpy(current,plan->effective[turn-1],strlen(plan->effective[turn-1])+1);
    }
    return true;
}

static bool write_planned_rechecks(MdWriter *w, const MdSession *s, const MdRecheckPlan *plan) {
    md_write(w,",\"再評価\":[");
    bool first = true;
    for (size_t i = 0; i < s->accepted_turns && w->ok; ++i) {
        if (!plan->effective[i] && !plan->unavailable[i]) continue;
        if (!first) md_write(w,",");
        first = false;
        if (!recheck_result(w,s->records[i].id,plan->effective[i])) return false;
    }
    md_write(w,"]");
    return w->ok;
}

static bool dependent_invalidation(const MdChange *change, const char *id) {
    return strcmp(id,change->id) && strcmp(id,change->replaces);
}

static bool write_compact_rechecks(MdWriter *w, const MdSession *s, const MdChange *change,
                                   const MdRecheckPlan *plan, const bool *invalid) {
    uint64_t checksum = md_checksum64_update(MD_CHECKSUM64_INITIAL,s->scope.actor,strlen(s->scope.actor)+1);
    checksum = md_checksum64_update(checksum,s->scope.conversation,strlen(s->scope.conversation)+1);
    md_write(w,",\"再評価\":{\"対象ID列\":[");
    bool first = true;
    for (size_t i = 0; i < s->accepted_turns && w->ok; ++i) {
        const char *wire = plan->effective[i];
        if (!wire && !plan->unavailable[i]) continue;
        const char *id = s->records[i].id;
        size_t id_size = strlen(id);
        if (!md_identifier(id,id_size)) return false;
        if (wire) {
            MdJson j;
            int body, dependencies;
            if (!recheck_fields(&j,wire,&body,&dependencies)) return false;
            const char *result_id = text_field(&j,0,"識別");
            if (!result_id || strcmp(result_id,id)) return false;
        }
        if (!first) md_write(w,",");
        first = false;
        md_quote_n(w,id,id_size);

        /* IDs and exact wires are NUL-terminated, with one adoption byte per entry. */
        char adopted = !wire ? '-' : plan->adopted[i] ? '1' : '0';
        checksum = md_checksum64_update(checksum,id,id_size+1);
        checksum = md_checksum64_update(checksum,&adopted,1);
        checksum = md_checksum64_update(checksum,wire ? wire : "",wire ? strlen(wire)+1 : 1);
    }
    md_write(w,"]");
    bool invalidations = false;
    if (invalid) {
        md_write(w,",\"失効ID列\":[");
        for (size_t i = 0; i < s->accepted_turns && w->ok; ++i) {
            const char *id = s->records[i].id;
            if (!invalid[i] || !dependent_invalidation(change,id)) continue;
            size_t id_size = strlen(id);
            if (!md_identifier(id,id_size)) return false;
            if (invalidations) md_write(w,",");
            invalidations = true;
            md_quote_n(w,id,id_size);
        }
        md_write(w,"]");
    }
    if ((first && !invalidations) || !w->ok) return false;
    char encoded[17];
    if (snprintf(encoded,sizeof encoded,"%016" PRIx64,checksum) != 16) return false;
    md_write(w,",");
    field_string(w,"照合値",encoded);
    md_write(w,"}");
    return w->ok;
}

static bool condition_rechecks(MdWriter *w, const MdSession *s, size_t turn,
                               const MdConditionRevision *revision, bool invalid[MD_MAX_TURNS],
                               MdRecheckPlan *plan) {
    MdRecorded prospective[MD_MAX_TURNS];
    memcpy(prospective,s->records,sizeof prospective);
    prospective[turn-1].condition_revision = *revision;
    MdChangedJudgments changed = {0};
    memcpy(changed.ids[changed.count++],revision->leaf,strlen(revision->leaf)+1);
    md_write(w,",\"再評価\":[");
    bool first = true;
    for (size_t i = 0; i < s->accepted_turns && w->ok; ++i) {
        const MdRecorded *record = &s->records[i];
        if (record->kind != MD_SAVE_JUDGMENT || record->cancelled) continue;
        const char *prior = md_record_wire(record);
        MdJson old;
        if (!prior || !md_json_parse(&old,prior,strlen(prior))) return false;
        if (!affected_judgment(&old,&changed)) continue;

        char decision[MD_WIRE_CAP];
        MdChange outcome = {0};
        if (evaluate_saved(s,i,prospective,turn,prior,&changed,decision,&outcome) != MD_OK ||
            outcome.effect != MD_EFFECT_NONE || outcome.fetch_web ||
            (outcome.kind != MD_KEEP_STATE &&
             (outcome.kind != MD_SAVE_JUDGMENT || strcmp(outcome.id,record->id)))) return false;
        if (!strcmp(prior,decision)) continue;
        MdJson next;
        if (!md_json_parse(&next,decision,strlen(decision)) ||
            !add_changed_judgment(&changed,&next,0) ||
            !add_changed_parts(&changed,&old,&next) || !add_changed_parts(&changed,&next,&old)) return false;
        plan->effective[i] = md_copy(decision);
        if (!plan->effective[i]) return false;
        plan->adopted[i] = outcome.kind == MD_SAVE_JUDGMENT;
        prospective[i].effective_wire = plan->effective[i];
        prospective[i].active = plan->adopted[i];
        invalid[i] = true;
        if (!first) md_write(w,",");
        first = false;
        if (!recheck_result(w,record->id,decision)) return false;
    }
    md_write(w,"]");
    return !first && w->ok;
}

typedef enum { DELTA_INVALID, DELTA_READY, DELTA_CAPACITY } MdDeltaStatus;

static MdDeltaStatus state_delta(const MdSession *s, size_t turn, const MdChange *change,
                        const MdInput *input, bool invalid[MD_MAX_TURNS], bool refresh, bool converged,
                        MdRecheckPlan *plan, bool compact, char out[MD_WIRE_CAP]) {
    char sid[MD_ID_LIMIT+1], oid[MD_ID_LIMIT+1], rid[MD_ID_LIMIT+1], jid[MD_ID_LIMIT+1],
         pid[MD_ID_LIMIT+1];
    const char *input_prefix = change->kind == MD_SAVE_CONDITION ? "condition" :
                               change->kind == MD_SAVE_EVIDENCE ? "evidence" : "request";
    const char *input_role = change->kind == MD_SAVE_CONDITION ? "条件" :
                             change->kind == MD_SAVE_EVIDENCE ? "根拠" : "要求";
    if (!md_make_id(sid,"state",turn) || !md_make_id(oid,"origin",turn) ||
        !md_make_id(rid,input_prefix,turn) ||
        !md_make_id(jid,"judgment",turn) || !md_make_id(pid,"process",turn)) return DELTA_INVALID;
    char header[96];
    int n = snprintf(header,sizeof(header),
                     "\"旧世代\":%zu,\"新世代\":%zu,",
                     s->generation,s->generation + (change->kind != MD_KEEP_STATE ? 1u : 0u));
    if (n < 0 || (size_t)n >= sizeof(header)) return DELTA_INVALID;
    MdWriter w = {out,0,MD_WIRE_CAP,true};
    md_record_start(&w,"状態差",sid,&s->scope);
    md_write(&w,"\"依存\":[");
    emit_dependency(&w,"原文",oid);
    md_write(&w,",");
    emit_dependency(&w,input_role,rid);
    md_write(&w,",");
    emit_dependency(&w,"判断",jid);
    md_write(&w,"],\"本体\":{");
    md_write(&w,header);
    field_string(&w,"処理ID",pid);
    md_write(&w,",");
    field_string(&w,"更新根拠",jid);
    md_write(&w,compact ? ",\"能力版\":\"" MD_COMPACT_RECHECK_VERSION "\",\"更新\":[" :
                converged ? ",\"能力版\":\"" MD_DEPENDENCY_VERSION "\",\"更新\":[" :
                refresh ? ",\"能力版\":\"" MD_RECHECK_VERSION "\",\"更新\":[" :
                change->relation_revision ? ",\"能力版\":\"0.1.0-dev.C20.r2\",\"更新\":[" :
                                            ",\"能力版\":\"0.1.0-dev.C20\",\"更新\":[");
    if (change->kind == MD_SAVE_JUDGMENT || change->kind == MD_SAVE_CONDITION ||
        change->kind == MD_SAVE_EVIDENCE) {
        md_write(&w,"{");
        field_string(&w,"操作",change->replaces[0] ? "置換" : "追加");
        md_write(&w,",");
        field_string(&w,"対象ID",change->id);
        if (change->replaces[0]) {
            md_write(&w,",");
            field_string(&w,"訂正元ID",change->replaces);
        }
        md_write(&w,"}");
    }
    if (change->kind == MD_REVISE_JUDGMENT) {
        const MdConditionRevision *revision = &change->condition_revision;
        md_write(&w,"{");
        field_string(&w,"操作","判断条件差替え");
        md_write(&w,",");
        field_string(&w,"対象ID",revision->leaf);
        md_write(&w,",");
        field_string(&w,"旧条件ID",revision->from);
        md_write(&w,",");
        field_string(&w,"新条件ID",revision->to);
        md_write(&w,"}");
    } else if (!converged && (refresh || change->kind == MD_CANCEL_RECORD || change->replaces[0])) {
        bool first = change->kind == MD_CANCEL_RECORD;
        for (size_t i = 0; i < s->accepted_turns; ++i)
            if (invalid[i] && strcmp(s->records[i].id,change->replaces) &&
                (!compact || !dependent_invalidation(change,s->records[i].id))) {
            if (!first) md_write(&w,",");
            first = false;
            md_write(&w,"{");
            field_string(&w,"操作",!strcmp(s->records[i].id,change->id) ? "取消" : "依存失効");
            md_write(&w,",");
            field_string(&w,"対象ID",s->records[i].id);
            md_write(&w,"}");
        }
    }
    md_write(&w,"]");
    if (compact) {
        if (!write_compact_rechecks(&w,s,change,plan,converged ? NULL : invalid)) return DELTA_INVALID;
    } else if (converged) {
        if (!write_planned_rechecks(&w,s,plan)) return w.ok ? DELTA_INVALID : DELTA_CAPACITY;
    } else if (change->kind == MD_REVISE_JUDGMENT) {
        if (!condition_rechecks(&w,s,turn,&change->condition_revision,invalid,plan)) return DELTA_INVALID;
    } else if (refresh) {
        if (!write_planned_rechecks(&w,s,plan)) return w.ok ? DELTA_INVALID : DELTA_CAPACITY;
    } else if (change->replaces[0] && !legacy_rechecks(&w,s,turn,change,input,invalid)) {
        return DELTA_INVALID;
    }
    md_write(&w,"}}");
    if (!w.ok) return DELTA_CAPACITY;
    if (refresh) {
        /* Do not append a delta that this JSONL reader cannot replay. */
        MdJson valid;
        if (!md_json_parse(&valid,out,w.len)) return DELTA_CAPACITY;
    }
    return DELTA_READY;
}

static bool relative_news(const MdJson *request, int op)
{
    const char *name = text_field(request,op,"演算");
    if (!name) return false;
    if (!strcmp(name,"ニュース本文選択")) {
        const char *period = text_field(request,op,"対象日");
        return period && (!strcmp(period,"当日") || !strcmp(period,"前日"));
    }
    if (strcmp(name,"複合")) return false;
    int items = md_json_get(request,op,"部分");
    if (items < 0 || request->nodes[items].kind != MD_JSON_ARRAY) return false;
    for (int i = request->nodes[items].child; i >= 0; i = request->nodes[i].next) {
        int child = md_json_get(request,i,"操作");
        const char *child_name = text_field(request,child,"演算");
        if (child_name && !strcmp(child_name,"ニュース本文選択") && relative_news(request,child))
            return true;
    }
    return false;
}

static MdStatus session_step(MdSession *s, const char *text, size_t n, bool structured,
                             const char *replay_decision, MdInputGrammar grammar,
                             const char *document, const char *source, const MdDocumentProjection *projection,
                             bool compact_replay,
                             MdResult *out) {
    if (!out) return MD_ERROR;
    *out = (MdResult){0};
    if (!s) return MD_ERROR;
    if (s->accepted_turns >= MD_MAX_TURNS)
        return line_error(out,s->english ? "Session record limit reached." :
                          "会話の記録上限に達しました。",MD_REJECTED);

    size_t turn = s->accepted_turns + 1;
    MdInput input;
    MdStatus st = document ? md_input_prepare_document(&s->scope,turn,document,source,text,n,projection,&input) :
                             md_input_prepare_version(&s->scope,turn,text,n,structured,grammar,&input);
    input.knowledge = s->knowledge;
    input.reference_time = NULL;
    char reference_time[21];
    if (st == MD_OK && grammar >= MD_INPUT_C70_R3 && strstr(input.request,"ニュース本文選択")) {
        MdJson request_record;
        if (!md_json_parse(&request_record,input.request,strlen(input.request))) return MD_ERROR;
        int op = md_json_get(&request_record,md_json_get(&request_record,0,"本体"),"操作");
        if (relative_news(&request_record,op)) {
            if (replay_decision) {
                MdJson replay_record;
                if (!md_json_parse(&replay_record,replay_decision,strlen(replay_decision))) return MD_REJECTED;
                const char *stored = text_field(&replay_record,md_json_get(&replay_record,0,"本体"),"日時基準");
                if (stored) {
                    if (!md_web_stamp_valid(stored)) return MD_REJECTED;
                    memcpy(reference_time,stored,sizeof reference_time);
                    input.reference_time = reference_time;
                }
            } else if (md_web_clock(reference_time)) {
                input.reference_time = reference_time;
            }
        }
    }
    char result[MD_WIRE_CAP], delta[MD_WIRE_CAP];
    MdChange change = {0};
    MdEffectAccess access = {0};
    MdJson access_json;
    char fresh[MD_ID_LIMIT+1];
    if (st == MD_OK && (structured || grammar >= MD_INPUT_C70_R1) && (replay_decision || s->effect_port)) {
        if (!inspect_access(s,replay_decision ? replay_decision : input.request,&access,&access_json,fresh))
            return replay_decision ? MD_REJECTED : MD_ERROR;
        if (access.id || access.replay_preflight) input.effect_access = &access;
    }
    MdWebAccess web_access = {0};
    char web_fresh[MD_ID_LIMIT+1], web_id[MD_ID_LIMIT+1], web_host[MD_WEB_HOST_LIMIT+1];
    char web_requested[MD_DOCUMENT_SOURCE_LIMIT+1];
    if (st == MD_OK && (structured || grammar >= MD_INPUT_C70_R1)) {
        if (!inspect_web_access(s,input.request,replay_decision,&web_access,web_fresh,web_host,web_id,web_requested))
            return MD_REJECTED;
        if (web_access.id) input.web_access = &web_access;
    }
    if (st == MD_OK)
        st = md_core_step(&s->scope,turn,&input,s->records,result,&change);
    if (st == MD_REJECTED)
        return line_error(out,s->english ? "Invalid input, scope or reference. State unchanged." :
                          "入力・範囲・参照が不正です。会話状態は変わりません。",st);
    if (st != MD_OK) return st;
    bool invalid[MD_MAX_TURNS] = {false};
    const char *deactivate = change.kind == MD_CANCEL_RECORD ? change.id :
                             change.replaces[0] ? change.replaces : NULL;
    if (deactivate && !dependency_invalidation(s,deactivate,invalid)) return MD_ERROR;
    if (!s->legacy_rechecks && change.kind == MD_SAVE_EVIDENCE) {
        if (!mark_related_judgments(s,turn,&change,&input,invalid) ||
            !dependency_invalidation(s,NULL,invalid)) return MD_ERROR;
    }
    bool refresh = change.kind == MD_REVISE_JUDGMENT;
    if (!s->legacy_rechecks)
        for (size_t i = 0; i < s->accepted_turns && !refresh; ++i) refresh = invalid[i];
    MdRecheckPlan recheck_plan = {0};
    bool converged = false;
    if ((grammar >= MD_INPUT_C50_R5 || s->dependency_replay) &&
        (change.kind == MD_REVISE_JUDGMENT ||
         (change.kind == MD_SAVE_JUDGMENT && change.effect == MD_EFFECT_NONE && !change.fetch_web))) {
        if (!converged_rechecks(s,turn,&input,&change,result,invalid,&recheck_plan)) {
            release_rechecks(&recheck_plan);
            return line_error(out,s->english ? "The dependency update could not be recorded. State unchanged." :
                              "依存する判断の更新を確定できませんでした。会話状態は変わりません。",MD_REJECTED);
        }
        converged = refresh || recheck_plan.effective[turn-1] != NULL;
        for (size_t i = 0; i < s->accepted_turns && !converged; ++i) converged = invalid[i];
        refresh = converged;
    }
    bool prepared = refresh && !converged && change.kind != MD_REVISE_JUDGMENT;
    MdDeltaStatus serialized = DELTA_INVALID;
    if (!prepared || plan_rechecks(s,turn,&change,&input,invalid,&recheck_plan))
        serialized = state_delta(s,turn,&change,&input,invalid,refresh,converged,
                                 &recheck_plan,false,delta);
    if (serialized == DELTA_CAPACITY && (converged || prepared) && !recheck_plan.has_effect &&
        change.effect == MD_EFFECT_NONE &&
        !change.fetch_web && (grammar >= MD_INPUT_C50_R32 || compact_replay))
        serialized = state_delta(s,turn,&change,&input,invalid,refresh,converged,
                                 &recheck_plan,true,delta);
    if (serialized != DELTA_READY) {
        release_rechecks(&recheck_plan);
        if (refresh || deactivate)
            return line_error(out,s->english ? "The state change could not be recorded. State unchanged." :
                              "状態変更の結果を記録できませんでした。会話状態は変わりません。",MD_REJECTED);
        return MD_ERROR;
    }

    MdEffectRecord *effect = NULL;
    char *new_payload = NULL;
    size_t payload_bytes = 0;
    char *web_url = NULL, *web_grant = NULL;
    if (change.effect != MD_EFFECT_NONE) {
        effect = effect_record(s,access.id);
        if (change.effect == MD_EFFECT_LOOKUP) {
            if (!effect || strcmp(effect->boundary,access.boundary)) {
                release_rechecks(&recheck_plan);
                return MD_REJECTED;
            }
        } else {
            payload_bytes = change.effect_format == MD_ARTIFACT_TEXT ? strlen(change.effect_payload) :
                                                                         change.effect_bytes;
            if (effect || s->effect_count >= MD_MAX_TURNS || !(new_payload = malloc(payload_bytes+1u))) {
                release_rechecks(&recheck_plan);
                return MD_ERROR;
            }
            memcpy(new_payload,change.effect_payload,payload_bytes);
            new_payload[payload_bytes] = '\0';
            effect = &s->effects[s->effect_count];
        }
    }
    if (change.fetch_web) {
        for (size_t i = 0; i < s->accepted_turns; ++i)
            if (s->web[i].url && !strcmp(s->web[i].id,change.web->id)) {
                release_rechecks(&recheck_plan);
                free(new_payload);
                return MD_REJECTED;
            }
        web_url = md_copy(change.web_url);
        web_grant = md_copy(change.web->host);
    }
    MdResult formed = {0};
    formed.text = md_output_render(result,s->english);
    formed.wire = md_copy(result);
    formed.input_wire = md_copy(input.request);
    formed.origin_wire = md_copy(input.origin);
    formed.state_wire = md_copy(delta);
    bool store_judgment = change.kind == MD_SAVE_JUDGMENT || change.track_judgment;
    bool retain_observation = !store_judgment && change.observation_end > change.observation_begin;
    bool store_wire = store_judgment || change.kind == MD_SAVE_CONDITION || change.kind == MD_SAVE_EVIDENCE;
    char *next = store_wire ? md_copy(store_judgment ? result : input.request) : NULL;
    char saved_id[MD_ID_LIMIT+1];
    if (store_judgment || retain_observation) {
        if (!md_make_id(saved_id,"judgment",turn)) saved_id[0] = '\0';
    } else {
        memcpy(saved_id,change.id,strlen(change.id)+1);
    }
    MdRetainedInput retain = {0};
    if (store_judgment || retain_observation) retain.origin = md_copy(input.origin);
    if (store_judgment) retain.request = md_copy(input.request);
    if (!formed.text || !formed.wire || !formed.input_wire || !formed.origin_wire ||
        !formed.state_wire || (store_wire && !next) ||
        ((store_judgment || retain_observation) && (!retain.origin || !saved_id[0])) ||
        (store_judgment && !retain.request) ||
        (change.fetch_web && (!web_url || !web_grant))) {
        md_result_release(&formed);
        free(next);
        free(retain.origin);
        free(retain.request);
        free(new_payload);
        free(web_url);
        free(web_grant);
        release_rechecks(&recheck_plan);
        return MD_ERROR;
    }

    if (s->journal && !md_journal_append(s->journal,input.origin,input.request,result,delta)) {
        md_result_release(&formed);
        free(next);
        free(retain.origin);
        free(retain.request);
        free(new_payload);
        free(web_url);
        free(web_grant);
        release_rechecks(&recheck_plan);
        return line_error(out,s->english ? "Session storage did not confirm the write." :
                          "会話の書込みを確定できませんでした。",MD_ERROR);
    }
    if (store_wire) {
        MdRecorded *r = &s->records[turn-1];
        memcpy(r->id,saved_id,strlen(saved_id) + 1);
        r->wire = next;
        r->request_wire = retain.request;
        r->origin_wire = retain.origin;
        r->topic_break = change.topic_break;
        r->answer_count = change.answer_count;
        memcpy(r->answers,change.answers,sizeof(r->answers));
        r->kind = store_judgment ? MD_SAVE_JUDGMENT : change.kind;
        r->active = change.kind != MD_KEEP_STATE;
    }
    if (retain_observation) {
        MdRecorded *r = &s->records[turn-1];
        r->observation_origin = retain.origin;
        memcpy(r->observation_id,saved_id,strlen(saved_id)+1);
        r->observation_begin = change.observation_begin;
        r->observation_end = change.observation_end;
    }
    s->records[turn-1].condition_revision = change.condition_revision;
    s->retained[turn-1] = retain;
    if (refresh || deactivate) {
        for (size_t i = 0; i < s->accepted_turns; ++i) {
            if (!invalid[i]) continue;
            MdRecorded *r = &s->records[i];
            r->active = recheck_plan.adopted[i];
            if (change.kind == MD_CANCEL_RECORD && !strcmp(r->id,change.id)) r->cancelled = true;
            if (!s->legacy_rechecks && change.replaces[0] && !strcmp(r->id,change.replaces))
                r->replacement_turn = turn;
            if (recheck_plan.effective[i]) {
                free((void *)r->effective_wire);
                r->effective_wire = recheck_plan.effective[i];
                recheck_plan.effective[i] = NULL;
            }
        }
    }
    release_rechecks(&recheck_plan);
    if (change.kind != MD_KEEP_STATE) ++s->generation;
    s->accepted_turns = turn;
    *out = formed;
    if (change.fetch_web) {
        MdWebAttempt *attempt = &s->web[turn-1];
        memcpy(attempt->id,change.web->id,strlen(change.web->id)+1);
        attempt->url = web_url;
        attempt->host = web_grant;
        attempt->mode = change.web_mode;
        attempt->rich = change.web->rich;
        if (!replay_decision) return dispatch_web(s,turn,out);
    }
    if (effect) {
        if (new_payload) {
            memcpy(effect->id,access.id,strlen(access.id)+1);
            memcpy(effect->boundary,access.boundary,strlen(access.boundary)+1);
            effect->payload = new_payload;
            effect->format = change.effect_format;
            effect->bytes = payload_bytes;
            effect->turn = turn;
            effect->cancelled = change.effect == MD_EFFECT_CANCEL;
            effect->status = MD_EFFECT_UNKNOWN;
            ++s->effect_count;
        } else {
            effect->lookup_turn = turn;
        }
        if (!replay_decision)
            return observe_effect(s,effect,new_payload ? EFFECT_DISPATCHED : EFFECT_INSPECTED,out);
    }
    return MD_OK;
}

MdStatus md_session_step(MdSession *s, const char *text, size_t n, bool structured, MdResult *out) {
    return session_step(s,text,n,structured,NULL,MD_INPUT_C70_R4,NULL,NULL,NULL,false,out);
}

MdStatus md_session_submit_document(MdSession *s, const char *label, const char *source,
                                    const char *text, size_t n, MdResult *out) {
    if (!out) return MD_ERROR;
    *out = (MdResult){0};
    if (!s) return MD_ERROR;
    if (!label) return MD_REJECTED;
    return session_step(s,text,n,false,NULL,MD_INPUT_C40_R2,label,source,NULL,false,out);
}

MdStatus md_session_submit_projected(MdSession *s, const char *label, const char *source,
                                     const char *text, size_t n, const MdDocumentProjection *projection,
                                     MdResult *out)
{
    if (!label || !projection) return MD_REJECTED;
    return session_step(s,text,n,false,NULL,MD_INPUT_C40_R2,label,source,projection,false,out);
}

static bool replay_group(void *context, const char *origin, const char *request,
                         const char *decision, const char *delta) {
    MdSession *s = context;
    MdJson j;
    if (!origin) {
        if (!md_json_parse(&j,decision,strlen(decision))) return false;
        int b = md_json_get(&j,0,"本体");
        const char *method = text_field(&j,b,"手段"), *id = text_field(&j,b,"作用ID");
        if (method && !strcmp(method,MD_WEB_METHOD)) return id && replay_web_result(s,decision,id);
        return replay_receipt(s,decision);
    }
    const MdJsonNode *text;
    bool structured;
    if (!read_origin(&j,origin,&text,&structured)) return false;
    int origin_body = md_json_get(&j,0,"本体");
    MdInputGrammar grammar = MD_INPUT_LEGACY;
    const char *document = NULL, *source = NULL;
    MdDocumentProjection projection;
    int projected = md_json_get(&j,origin_body,"資料構造");
    const char *mode = text_field(&j,origin_body,"入力種別");
    if (mode && !strcmp(mode,"資料本文")) {
        document = text_field(&j,origin_body,"資料名称");
        source = text_field(&j,origin_body,"出所");
        if (!document || (projected >= 0 && !md_document_projection_read(&j,projected,&projection)))
            return false;
    } else if (projected >= 0) return false;
    if (md_json_get(&j,origin_body,"入力版") >= 0) {
        const char *version = text_field(&j,origin_body,"入力版");
        if (!version || document) return false;
        grammar = md_input_grammar_from_version(version);
        if (grammar == MD_INPUT_LEGACY || (structured && grammar < MD_INPUT_C70_R4)) return false;
    }

    /* The journal is still detached. Recompute through the same input/core
     * path, then bind every record before attaching it to the live session. */
    /* This marker selects only the historical recheck behavior. Exact
       comparison of all four recomputed records still validates the input. */
    bool compact = strstr(delta,",\"能力版\":\"" MD_COMPACT_RECHECK_VERSION "\",\"更新\":[") != NULL;
    /* Structured input and bare arithmetic can have no recorded input grammar. */
    bool compact_replay = compact && grammar == MD_INPUT_LEGACY && !document;
    s->dependency_replay = (compact && (grammar >= MD_INPUT_C50_R32 || compact_replay)) ||
        strstr(delta,",\"能力版\":\"" MD_DEPENDENCY_VERSION "\",\"更新\":[") != NULL;
    s->legacy_rechecks = !s->dependency_replay &&
                        strstr(delta,",\"能力版\":\"" MD_RECHECK_VERSION "\",\"更新\":[") == NULL;
    MdResult out;
    s->replaying_effects = true;
    MdStatus st = session_step(s,text->text,text->text_len,structured,decision,grammar,document,source,
                               projected >= 0 ? &projection : NULL,compact_replay,&out);
    s->replaying_effects = false;
    s->dependency_replay = false;
    s->legacy_rechecks = false;
    bool matches = st == MD_OK && !strcmp(out.origin_wire,origin) &&
                   !strcmp(out.input_wire,request) && !strcmp(out.wire,decision) &&
                   !strcmp(out.state_wire,delta);
    md_result_release(&out);
    return matches;
}

MdSession *md_session_open_configured(const char *actor, const char *conversation, const char *locale,
                                      const char *utf8_path, const char *knowledge_dir) {
    MdSession *s = md_session_open(actor,conversation,locale);
    if (!s) return NULL;
    if (knowledge_dir) {
        s->knowledge = md_knowledge_open(knowledge_dir);
        if (!s->knowledge) {
            md_session_close(s);
            return NULL;
        }
    }
    if (!utf8_path) return s;
    MdJournal *journal = md_journal_open(utf8_path);
    if (!journal || !md_journal_replay(journal,replay_group,s)) {
        md_journal_close(journal);
        md_session_close(s);
        return NULL;
    }
    s->journal = journal;
    return s;
}

MdSession *md_session_open_with_state(const char *actor, const char *conversation, const char *locale,
                                      const char *utf8_path) {
    return utf8_path ? md_session_open_configured(actor,conversation,locale,utf8_path,NULL) : NULL;
}

bool md_session_grant_web_host(MdSession *s, const char *host) {
    if (!s || !s->journal || s->web_host[0] || !host || !*host ||
        strlen(host) > MD_WEB_HOST_LIMIT) return false;
    char probe[MD_WEB_HOST_LIMIT+12];
    int written = snprintf(probe,sizeof(probe),"https://%s/",host);
    if (written <= 0 || (size_t)written >= sizeof(probe) || !md_web_url_allowed(probe,host))
        return false;
    memcpy(s->web_host,host,strlen(host)+1);
    return true;
}

bool md_session_grant_effect_outbox(MdSession *s, const char *path) {
    if (!s || !s->journal || s->effect_port || !path) return false;
    s->effect_port = md_effect_open(path);
    if (!s->effect_port) return false;
    const char *boundary = md_effect_boundary(s->effect_port);
    for (size_t i = 0; i < s->effect_count; ++i) {
        MdEffectRecord *effect = &s->effects[i];
        if (effect->status == MD_EFFECT_UNKNOWN && !strcmp(effect->boundary,boundary) &&
            observe_effect(s,effect,EFFECT_RECOVERED,NULL) != MD_OK) {
            md_effect_close(s->effect_port);
            s->effect_port = NULL;
            return false;
        }
    }
    return true;
}

void md_result_release(MdResult *r) {
    if (r) {
        free(r->text);
        free(r->wire);
        free(r->input_wire);
        free(r->origin_wire);
        free(r->state_wire);
        free(r->effect_wire);
        *r = (MdResult){0};
    }
}

void md_session_close(MdSession *s) {
    if (s) {
        md_journal_close(s->journal);
        md_effect_close(s->effect_port);
        md_knowledge_close(s->knowledge);
        for (size_t i = 0; i < s->effect_count; ++i) free(s->effects[i].payload);
        for (size_t i = 0; i < s->accepted_turns; ++i) {
            free((void *)s->records[i].wire);
            free((void *)s->records[i].effective_wire);
            free(s->retained[i].origin);
            free(s->retained[i].request);
            free(s->web[i].url);
            free(s->web[i].host);
            free(s->web[i].candidates);
        }
        free(s);
    }
}

const char *md_version(void) { return "MINIDORA C 0.1.0-dev.C70.4 (JSONL 1)"; }
