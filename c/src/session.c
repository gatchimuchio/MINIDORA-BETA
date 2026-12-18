#include "internal.h"
#include "core/journal.h"
#include "core/actor_memory.h"
#include "core/purpose.h"
#include "input/voice.h"
#include "core/document.h"
#include "core/web_receipt.h"
#include "core/web_query.h"
#include "input/web_catalog.h"
#include "core/choice_memo.h"
#include "core/effect.h"
#include "core/knowledge.h"
#include "core/legacy_state.h"
#include "core/relation.h"
#include "input/input.h"
#include "output/speech.h"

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
    size_t plan, part, bytes;
} MdCompoundFrame;

typedef struct {
    char id[MD_ID_LIMIT+1];
    char boundary[MD_EFFECT_BOUNDARY_CAP];
    char *payload;
    char payload_hash[65];
    MdArtifactFormat format;
    size_t bytes;
    size_t turn;
    size_t lookup_turn;
    size_t read_turn;
    MdEffectStatus status;
    bool cancelled;
    bool premises[MD_MAX_TURNS];
    char premise_digest[65];
} MdEffectRecord;

typedef enum { EFFECT_DISPATCHED, EFFECT_RECOVERED, EFFECT_INSPECTED, EFFECT_WITHHELD } MdEffectObservation;

typedef struct {
    char id[MD_ID_LIMIT+1];
    char *url, *host, *route_hosts, *observed_urls;
    bool completed, rich, metered, interpreted, candidate_limit, wait_evidence, redirect_deferred;
    MdWebMode mode;
    MdWebStatus status, interpreted_status;
    char hash[65], retrieved_at[21];
    MdWebCandidate *candidates;
    size_t candidate_count, entity_bytes;
    char published[41];
    char candidate_published[21], candidate_listing_action[MD_ID_LIMIT+1];
    size_t invocation, candidate_number, route_limit, route_host_count, starts, observed_count;
    const char *retry_url;
    MdWebRetryReference retry;
    MdCompoundFrame compound;
    MdWebNext next;
    const char *compound_reason, *compound_document;
} MdWebAttempt;

enum { ADMISSION_LIMIT=MD_MAX_TURNS*2, RESPONSE_LIMIT=MD_MAX_TURNS*3 };
typedef enum { INPUT_ACTIVE, INPUT_CONFLICT, INPUT_FINISHED, INPUT_DECLINED, INPUT_UNKNOWN } AdmissionState;
typedef struct {
    char id[97], digest[65];
    unsigned version;
    size_t first, last, response_turn;
    bool structured,receipt;
    AdmissionState state;
    char *response;
} MdAdmission;
typedef struct {
    char *wire;
    size_t turn;
    bool receipt;
} MdObservedResponse;

struct MdSession {
    MdAdmission admissions[ADMISSION_LIMIT];
    size_t admission_count, observed_count;
    MdAdmission *pending;
    MdObservedResponse observed[RESPONSE_LIMIT];
    bool submitting, writer_collision, request_port;
    MdScope scope;
    const MdVoiceOrigin *voice_origin;
    size_t voice_turn;
    size_t invocation_turn;
    MdCompoundFrame compound;
    size_t accepted_turns;
    size_t inherited_turns;
    char *branch_info;
    const MdPurpose *purpose;
    const char *purpose_utterance;
    bool purpose_wasm_allowed, wasm_grant_pending, wasm_grant_current;
    char *ancestors[MD_MAX_TURNS];
    size_t branch_turns[MD_MAX_TURNS];
    size_t ancestor_count;
    bool committed[MD_MAX_TURNS], cancelled_head;
    size_t generation;
    bool english;
    MdJournal *journal;
    MdJournalBlob attachment;
    MdAttachmentKind attachment_kind;
    MdBinaryOutput binary_output;
    const MdJournalBlob *replay_output;
    const char *replay_presentation_locale;
    const char *replay_request;
    MdActorMemory *actor_memory;
    MdActorLease *actor_lease;
    char actor_views[MD_MAX_TURNS][MD_ACTOR_VIEW];
    MdKnowledge *knowledge;
    MdRecorded records[MD_MAX_TURNS];
    MdRetainedInput retained[MD_MAX_TURNS];
    bool legacy_rechecks;
    bool dependency_replay;
    bool replaying_effects;
    MdLegacyState *legacy_state;
    struct MdChoiceMemo *choice_memo;
    MdEffectPort *effect_port;
    MdEffectRecord effects[MD_MAX_TURNS];
    size_t effect_count, receipt_count;
    char web_hosts[MD_WEB_GRANT_LIMIT][MD_WEB_HOST_LIMIT+1];
    char news_feeds[MD_WEB_GRANT_LIMIT][MD_DOCUMENT_SOURCE_LIMIT+1];
    size_t web_host_count, news_feed_count, web_byte_limit, web_request_limit;
    MdWebGate web_gate_feedback;
    MdWebRetryReference web_retry_feedback;
    size_t web_start_limit;
    int64_t web_deadline_ms;
    bool web_start_limited;
    MdWebAttempt web[MD_MAX_TURNS];
    MdPrivateTurn protected_turn[MD_MAX_TURNS];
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

static MdSession *session_create(const char *actor,const char *conversation,const char *locale) {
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

MdSession *md_session_open(const char *actor,const char *conversation,const char *locale) {
    MdSession *s=session_create(actor,conversation,locale);
    if (!s) return NULL;
    s->knowledge=md_knowledge_open_default();
    if (!s->knowledge) { md_session_close(s); return NULL; }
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
    if (!method || !s->journal || !s->effect_port || (s->purpose && !s->purpose->write_files)) return true;
    const char *boundary = md_effect_boundary(s->effect_port);
    int complete=md_json_get(j,op,"全件保存");
    int save=md_json_get(j,op,"保存");
    if (!strcmp(method,"作用送出") ||
        (!strcmp(method,"応答音声化") && save>=0 && j->nodes[save].kind==MD_JSON_TRUE) ||
        (!strcmp(method,"複合") && complete>=0 && j->nodes[complete].kind==MD_JSON_TRUE)) {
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
static const char *const effect_observations[] = {"送出","再開照合","要求照合","前提失効保留"};

/* Follow the result's existing dependency edges. Revisions are observed once
   at intent time; a later effective judgment cannot substitute for the
   source whose result was originally authorized for export. */
static bool effect_dependencies(const MdSession *s,const char *wire,bool selected[MD_MAX_TURNS]) {
    MdJson j;
    if(!wire || !md_json_parse(&j,wire,strlen(wire)))return false;
    int deps=md_json_get(&j,0,"依存");
    if(deps<0)return true;
    if(j.nodes[deps].kind!=MD_JSON_ARRAY)return false;
    for(int d=j.nodes[deps].child;d>=0;d=j.nodes[d].next) {
        const char *id=text_field(&j,d,"対象ID");
        if(!id)return false;
        for(size_t k=0;k<s->accepted_turns;++k) {
            const MdRecorded *r=&s->records[k];size_t n=strlen(r->id);
            if(n && !strncmp(id,r->id,n) && (!id[n] || (r->kind==MD_SAVE_JUDGMENT && id[n]=='.')))selected[k]=true;
            if (!n && r->presented_wire) {
                char presented[MD_ID_LIMIT+1];
                if (md_make_id(presented,"judgment",k+1u) && !strcmp(id,presented)) selected[k]=true;
            }
        }
    }
    return true;
}
static bool premise_digest(const MdSession *s,const MdEffectRecord *record,const MdActorLease *lease,
                           bool check,char hash[65]) {
    char digests[MD_MAX_TURNS*65+1];size_t used=0;
    for(size_t i=0;i<s->accepted_turns;++i)if(record->premises[i]) {
        const MdRecorded *r=&s->records[i];const char *wire=md_record_wire(r);
        if (!wire) wire=r->presented_wire;
        bool current=r->active || (r->presented_wire && !r->effective_wire);
        if(!wire || (check && (!current || r->cancelled || r->replacement_turn)))return false;
        if(check && s->actor_views[i][0] && !md_actor_guard(lease,s->actor_views[i]))return false;
        if(!md_artifact_sha256(wire,strlen(wire),digests+used))return false;
        used+=64;
    }
    if(!used){hash[0]=0;return true;}
    return md_artifact_sha256(digests,used,hash);
}
static bool bind_effect_premises(const MdSession *s,MdEffectRecord *r,const char *wire) {
    memset(r->premises,0,sizeof r->premises);r->premise_digest[0]='\0';
    if(!effect_dependencies(s,wire,r->premises))return false;
    bool done[MD_MAX_TURNS]={false};
    for(;;) {
        size_t i=0;while(i<s->accepted_turns && (!r->premises[i] || done[i]))++i;
        if(i==s->accepted_turns)break;
        done[i]=true;
        const MdRecorded *premise=&s->records[i];
        const char *referenced=md_record_wire(premise);
        if(!effect_dependencies(s,referenced ? referenced : premise->presented_wire,r->premises))return false;
    }
    return premise_digest(s,r,NULL,false,r->premise_digest);
}

static bool make_receipt(const MdSession *s, MdEffectRecord *record,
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
    if(observation==EFFECT_WITHHELD) {
        md_write(&w,",");field_string(&w,"元前提SHA256",record->premise_digest);
    }
    if (record->format != MD_ARTIFACT_TEXT) {
        char count[64];
        int n = snprintf(count,sizeof count,",\"バイト数\":%zu,",record->bytes);
        if (n < 1 || (size_t)n >= sizeof count ||
            (!record->payload_hash[0] &&
             !md_artifact_sha256(record->payload,record->bytes,record->payload_hash)))
            return false;
        md_write(&w,count);
        field_string(&w,"SHA256",record->payload_hash);
    }
    md_write(&w,"}}");
    return w.ok;
}

static void apply_receipt(MdSession *s, MdEffectRecord *record, MdEffectStatus status) {
    record->status = status;
    record->read_turn = s->accepted_turns;
    ++s->receipt_count;
    if (status != MD_EFFECT_UNKNOWN) {
        free(record->payload);
        record->payload=NULL;
    }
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
    while (mode < 4 && strcmp(source,effect_observations[mode])) ++mode;
    if(mode==EFFECT_WITHHELD) {
        char expected[MD_WIRE_CAP];
        if(status!=MD_EFFECT_UNKNOWN || !record->premise_digest[0] || record->cancelled ||
           (record->turn!=s->accepted_turns && record->lookup_turn!=s->accepted_turns) ||
           record->read_turn==s->accepted_turns || !make_receipt(s,record,MD_EFFECT_UNKNOWN,EFFECT_WITHHELD,expected) ||
           strcmp(expected,wire))return false;
        ++s->receipt_count;record->read_turn=s->accepted_turns;return true;
    }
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
    MdActorLease *temporary=NULL;
    bool held=false;
    if(!record->cancelled && record->premise_digest[0]) {
        if(!s->actor_lease && s->actor_memory)temporary=md_actor_lease(s->actor_memory);
        char digest[65];
        held=!premise_digest(s,record,s->actor_lease ? s->actor_lease : temporary,true,digest) ||
             strcmp(digest,record->premise_digest)!=0;
    }
    if (record->cancelled) status = MD_EFFECT_CANCELLED;
    else if (held) status=MD_EFFECT_UNKNOWN;
    else if (mode == EFFECT_DISPATCHED)
        status = md_effect_dispatch(s->effect_port,record->id,record->format,record->payload,record->bytes);
    else if (status == MD_EFFECT_UNKNOWN)
        status = md_effect_reconcile(s->effect_port,record->id,record->format,record->payload,record->bytes);
    md_actor_release(temporary);
    if (mode == EFFECT_RECOVERED && status == MD_EFFECT_UNKNOWN) return MD_OK;
    if(held)mode=EFFECT_WITHHELD;
    char wire[MD_WIRE_CAP];
    if (!make_receipt(s,record,status,mode,wire) || !md_journal_append_receipt(s->journal,wire)) {
        record->status = MD_EFFECT_UNKNOWN;
        return line_error(out,s->english ? "The effect result was not recorded. Reconcile its ID before any retry." :
                          "作用結果を記録できませんでした。作用IDを再照合してください。",MD_ERROR);
    }
    if(held){++s->receipt_count;record->read_turn=s->accepted_turns;}
    else apply_receipt(s,record,status);
    if (!out) return MD_OK;
    out->effect_wire = md_copy(wire);
    free(out->text);
    out->text = md_output_render(wire,s->english);
    return out->effect_wire && out->text ? MD_OK : MD_ERROR;
}

static const MdWebCandidate *selected_web_candidate(const MdSession *s,const MdWebQuery *query,
                                                     const MdWebAttempt **listing) {
    if (listing) *listing=NULL;
    if (!query->index_id && !query->latest_catalog) return NULL;
    for (size_t i = s->accepted_turns; i != 0; --i) {
        const MdWebAttempt *a = &s->web[i-1];
        if (query->latest_catalog && s->records[i-1].topic_break) break;
        if (!a->url || a->mode == MD_WEB_SOURCE) continue;
        if (query->index_id && strcmp(a->id,query->index_id)) continue;
        if (s->records[i-1].cancelled) return NULL;
        /* A newer search with no usable candidates cannot resolve into an older one. */
        if (!a->completed || !query->candidate || query->candidate>a->candidate_count) return NULL;
        if (listing) *listing=a;
        return &a->candidates[query->candidate-1];
    }
    return NULL;
}

static const char *granted_web_host(const MdSession *s, const char *url) {
    for (size_t i = 0; i < s->web_host_count; ++i)
        if (md_web_url_allowed(url,s->web_hosts[i])) return s->web_hosts[i];
    return NULL;
}

static MdWebGate session_web_gate(const MdSession *s) {
    if (!s->journal) return MD_WEB_GATE_STORAGE_UNAVAILABLE;
    for (size_t i=0;i<s->web_host_count;++i)
        if (md_purpose_host(s->purpose,s->web_hosts[i])) return MD_WEB_GATE_NONE;
    return MD_WEB_GATE_DENIED;
}

static bool web_withheld(const MdSession *s,const MdJson *j,int op,const MdWebDisclosure *policy)
{
    MdWebQuery query;
    if (op<0 || !md_web_query_read(j,op,&query)) return false;
    const MdWebCandidate *item=selected_web_candidate(s,&query,NULL);
    const char *url=item ? item->url : query.url;
    return url && (!md_private_allows(policy,url,true) ||
                   (item && !md_private_allows(policy,item->label,false)));
}

static bool withhold_web_operation(MdInput *input,MdJsonSpan span)
{
    const char safe[]="{\"演算\":\"公開送信保留\"}";
    size_t start=span.begin,stop=span.end,rest=strlen(input->request+stop)+1u;
    if (start+sizeof safe-1u+rest>sizeof input->request) return false;
    memmove(input->request+start+sizeof safe-1u,input->request+stop,rest);
    memcpy(input->request+start,safe,sizeof safe-1u);
    return true;
}

static int compound_parts(const MdJson *request);

/* Rewrite derived public operations in reverse span order. User originals
   stay in the journal; withheld URLs do not survive in derived requests. */
static bool protect_web_request(const MdSession *s,MdInput *input,const MdWebDisclosure *policy,bool compound)
{
    if (!strstr(input->request,"公開資料")) return true;
    MdJson j;
    MdJsonSpan spans[MD_JSON_NODES];
    if (!md_json_parse_document(&j,input->request,strlen(input->request),spans)) return false;
    int body=md_json_get(&j,0,"本体"),op=md_json_get(&j,body,"操作");
    int parts=compound ? compound_parts(&j) : -1;
    if (parts<0) return !web_withheld(s,&j,op,policy) || withhold_web_operation(input,spans[op]);
    MdJson saved;
    int prior=-1;
    if (policy->replay) {
        if (!s->replay_request || !md_json_parse(&saved,s->replay_request,strlen(s->replay_request)))
            return false;
        int array=compound_parts(&saved);
        if (array<0) return false;
        prior=saved.nodes[array].child;
    }
    MdJsonSpan blocked[MD_COMPOUND_LIMIT];
    size_t count=0, fields=0;
    for (int item=j.nodes[parts].child;item>=0;item=j.nodes[item].next) {
        if (++fields>MD_COMPOUND_LIMIT) return false;
        int child=md_json_get(&j,item,"操作");
        MdWebDisclosure branch=*policy;
        if (policy->replay) {
            if (prior<0) return false;
            const char *name=text_field(&saved,md_json_get(&saved,prior,"操作"),"演算");
            branch.withheld=name && !strcmp(name,"公開送信保留");
            prior=saved.nodes[prior].next;
        }
        if (web_withheld(s,&j,child,&branch)) blocked[count++]=spans[child];
    }
    while (count) if (!withhold_web_operation(input,blocked[--count])) return false;
    return prior<0;
}

static bool admission_number(const MdJson *j,int body,const char *key,unsigned *value);

static bool web_route_hosts(const MdSession *s,const MdJson *stored,int metadata,
                            const char *initial,MdWebAccess *access)
{
    size_t count=0;
    if (stored) {
        int list=md_json_get(stored,metadata,"転送許可");
        if (list<0 || stored->nodes[list].kind!=MD_JSON_ARRAY) return false;
        for (int item=stored->nodes[list].child;item>=0;item=stored->nodes[item].next) {
            const MdJsonNode *node=&stored->nodes[item];
            char probe[MD_WEB_HOST_LIMIT+10];
            if (count==MD_WEB_GRANT_LIMIT || node->kind!=MD_JSON_STRING || !node->text_len ||
                node->text_len>MD_WEB_HOST_LIMIT || strlen(node->text)!=node->text_len) return false;
            int size=snprintf(probe,sizeof probe,"https://%s/",node->text);
            if (size<1 || (size_t)size>=sizeof probe || !md_web_url_allowed(probe,node->text) ||
                !md_purpose_host(s->purpose,node->text)) return false;
            for (size_t h=0;h<count;++h)
                if (md_web_url_allowed(probe,access->route_hosts[h])) return false;
            memcpy(access->route_hosts[count++],node->text,node->text_len+1u);
        }
    } else {
        for (size_t i=0;i<s->web_host_count;++i)
            if (md_purpose_host(s->purpose,s->web_hosts[i]))
                memcpy(access->route_hosts[count++],s->web_hosts[i],strlen(s->web_hosts[i])+1u);
    }
    access->route_host_count=count;
    for (size_t i=0;i<count;++i)
        if (md_web_url_allowed(initial,access->route_hosts[i])) return true;
    return false;
}

static bool route_reusable(const MdWebAttempt *attempt,const MdWebAccess *access)
{
    const char *url=attempt->observed_urls;
    for (size_t i=0;i<attempt->observed_count;++i) {
        size_t h=0;
        while (h<access->route_host_count && !md_web_url_allowed(url,access->route_hosts[h])) ++h;
        if (h==access->route_host_count) return false;
        url+=strlen(url)+1u;
    }
    return true;
}

static char *pack_web_route(const MdWebAccess *access)
{
    size_t bytes=0;
    for (size_t i=0;i<access->route_host_count;++i) bytes+=strlen(access->route_hosts[i])+1u;
    if (!bytes) return NULL;
    char *packed=malloc(bytes);
    if (!packed) return NULL;
    char *out=packed;
    for (size_t i=0;i<access->route_host_count;++i) {
        size_t count=strlen(access->route_hosts[i])+1u;
        memcpy(out,access->route_hosts[i],count);
        out+=count;
    }
    return packed;
}

/* A verified observation belongs to a host and conversation. A directive
   without a finite time only stops the invocation that received it. */
static bool inspect_web_retry(const MdSession *s,const char *host,size_t through,bool replay,MdWebAccess *access)
{
    const MdWebAttempt *bound=NULL;
    for (size_t i=through;i>0;--i) {
        const MdWebAttempt *attempt=&s->web[i-1u];
        if (attempt->retry.turn!=i || !attempt->completed || !attempt->url ||
            !md_web_url_allowed(attempt->retry_url ? attempt->retry_url : attempt->url,host)) continue;
        if (!attempt->retry.due) {
            if (access->invocation && access->invocation==attempt->invocation) {
                bound=attempt;
                break;
            }
        } else if (!bound || attempt->retry.due>bound->retry.due) bound=attempt;
    }
    if (!bound) return !access->retry.checked[0];
    if (!replay && !md_web_clock(access->retry.checked)) return false;
    int64_t checked;
    if (!md_web_unix_seconds(access->retry.checked,&checked)) return false;
    access->retry.turn=bound->retry.turn;
    access->retry.due=bound->retry.due;
    access->deferred=!bound->retry.due || checked<bound->retry.due;
    if (access->deferred) access->id=bound->id;
    return true;
}

static bool resolve_next_direct(const MdSession *s, const MdWebQuery *query, MdWebNext *next,
                                char requested[MD_DOCUMENT_SOURCE_LIMIT+1]);

static bool inspect_web_access(const MdSession *s, const char *request, const char *replay,
                               const MdWebDisclosure *disclosure,MdInputGrammar grammar,
                               MdWebAccess *access, char fresh[MD_ID_LIMIT+1],
                               char host[MD_WEB_HOST_LIMIT+1], char saved_id[MD_ID_LIMIT+1],
                               char requested[MD_DOCUMENT_SOURCE_LIMIT+1]) {
    MdJson j;
    if (!md_json_parse(&j,request,strlen(request))) return false;
    int op = md_json_get(&j,md_json_get(&j,0,"本体"),"操作");
    if (!md_web_operation(text_field(&j,op,"演算"))) return true;
    MdWebQuery query;
    if (!md_web_query_read(&j,op,&query)) return true;
    if (query.next_direct) {
        if (!resolve_next_direct(s,&query,&access->next,requested)) return false;
        if (access->next.reason) return true;
        if (!md_private_allows(disclosure,requested,true)) {
            access->next.reason="WEB_DISCLOSURE_WITHHELD";
            return true;
        }
    } else {
        const MdWebAttempt *listing=NULL;
        const MdWebCandidate *item=selected_web_candidate(s,&query,&listing);
        const char *url = item ? item->url : query.url;
        if (!url || strlen(url) > MD_DOCUMENT_SOURCE_LIMIT) return true;
        memcpy(requested,url,strlen(url)+1);
        if (item && listing) {
            memcpy(access->candidate_listing_action,listing->id,strlen(listing->id)+1u);
            access->candidate_number=query.candidate;
            if (item->published[0]) {
                int64_t seconds;
                if (!md_web_feed_time(item->published,&seconds) ||
                    !md_web_stamp_from_seconds(seconds,access->candidate_published))
                    access->candidate_published[0]='\0';
            }
        }
    }
    if (!replay && (!s->journal || !s->web_host_count)) return true;
    MdJson stored;
    int metadata=-1;
    if (replay) {
        if (!md_json_parse(&stored,replay,strlen(replay))) return false;
        int body=md_json_get(&stored,0,"本体");
        metadata=md_json_get(&stored,body,"外部取得");
        if (metadata < 0) return true;
        const char *recorded_host = text_field(&stored,metadata,"許可ホスト");
        const char *id = text_field(&stored,metadata,"作用ID");
        if (!effect_id_valid(id) || !recorded_host || strlen(recorded_host) > MD_WEB_HOST_LIMIT)
            return false;
        memcpy(host,recorded_host,strlen(recorded_host)+1);
        memcpy(saved_id,id,strlen(id)+1);
        int version = md_json_get(&stored,metadata,"観測版");
        if (version >= 0 && (stored.nodes[version].kind != MD_JSON_NUMBER ||
            (strcmp(stored.nodes[version].text,"2") && strcmp(stored.nodes[version].text,"3")))) return false;
        access->rich = version >= 0;
        access->wait_evidence=version>=0 && !strcmp(stored.nodes[version].text,"3");
        if (md_json_get(&stored,metadata,"処理開始ターン")>=0) {
            unsigned invocation;
            if (!admission_number(&stored,metadata,"処理開始ターン",&invocation) ||
                !invocation || invocation>s->accepted_turns+1u) return false;
            access->invocation=invocation;
        }
        if (md_json_get(&stored,metadata,"接続上限")>=0) {
            unsigned starts;
            if (!access->invocation || !admission_number(&stored,metadata,"接続上限",&starts) ||
                starts>MD_MAX_TURNS) return false;
            access->start_limited=true;
            access->starts=starts;
        }
        int retry=md_json_get(&stored,body,"再取得判断");
        if (retry>=0) {
            const char *checked=text_field(&stored,retry,"確認時点");
            if (!md_web_stamp_valid(checked)) return false;
            memcpy(access->retry.checked,checked,sizeof access->retry.checked);
        }
        if (query.has_age) {
            const char *stamp = text_field(&stored,metadata,"鮮度基準");
            if (!access->rich || !md_web_stamp_valid(stamp)) return false;
            memcpy(access->evaluated_at,stamp,21);
        }
    } else {
        access->rich = true;
        access->wait_evidence=true;
        access->invocation = s->invocation_turn;
        const char *grant = granted_web_host(s,requested);
        if (!grant || !md_purpose_host(s->purpose,grant)) return true;
        access->start_limited=s->web_start_limited;
        access->starts=s->web_start_limit;
        memcpy(host,grant,strlen(grant)+1);
        if (query.has_age && !md_web_clock(access->evaluated_at)) return false;
    }
    if (!md_web_url_allowed(requested,host)) return replay == NULL;
    access->host = host;
    access->url = requested;
    bool routed=!replay || md_input_profile(grammar).routed_web_retrieval ||
                 md_json_get(&stored,metadata,"転送許可")>=0;
    if (routed &&
        !web_route_hosts(s,replay ? &stored : NULL,metadata,requested,access)) return false;
    for (size_t i = s->accepted_turns; i != 0; --i) {
        const MdWebAttempt *prior = &s->web[i-1];
        if (!prior->url || prior->mode != query.mode ||
            !md_web_same_resource(prior->url,requested,host)) continue;
        if (!prior->completed) {
            access->pending = true;
            access->id = prior->id;
            return true;
        }
        /* Only interpreted acquisitions are reusable evidence. Failed receipts
           return through the existing retry and Retry-After policy. */
        if (query.reuse && prior->interpreted && s->records[i-1].active && route_reusable(prior,access)) {
            if (!query.has_age || md_web_fresh(prior->retrieved_at,access->evaluated_at,query.maximum_age)) {
                access->id = prior->id;
                access->cached_document = s->records[i-1].id;
                return true;
            }
            /* An older snapshot of the same resource cannot be fresher than this one. */
            break;
        }
    }
    if (!inspect_web_retry(s,host,s->accepted_turns,replay!=NULL,access)) return false;
    if (access->deferred) return true;
    size_t available=MD_WEB_HOP_LIMIT;
    if (access->start_limited) {
        size_t used=0;
        for (size_t i=0; i<s->accepted_turns; ++i)
            if (s->web[i].url && s->web[i].invocation==access->invocation)
                used+=s->web[i].starts ? s->web[i].starts : 1u;
        access->start_exhausted=used>=access->starts;
        size_t remaining=access->start_exhausted ? 0u : access->starts-used;
        if (remaining<available) available=remaining;
    }
    if (routed) access->route_limit=available;
    if (!replay && !md_effect_id(fresh)) return false;
    access->id = replay ? saved_id : fresh;
    return true;
}

static void inspect_invocation_web_outcome(const MdSession *s,MdWebAccess *access)
{
    if (!s || !access || !s->invocation_turn) return;
    for (size_t i=s->accepted_turns;i;--i) {
        const MdWebAttempt *attempt=&s->web[i-1u];
        const MdRecorded *record=&s->records[i-1u];
        if (!attempt->completed || !attempt->url || attempt->invocation!=s->invocation_turn ||
            !md_identifier(record->id,strlen(record->id))) continue;
        access->outcome_record_id=record->id;
        access->outcome_url=attempt->url;
        access->outcome_mode=attempt->mode;
        access->outcome_status=attempt->status;
        access->outcome_interpreted=attempt->interpreted_status;
        access->outcome_complete=true;
        return;
    }
}

static MdWebReceiptPolicy web_policy(const MdSession *s,size_t turn,const MdWebAttempt *attempt,
                                    const char *hosts[MD_WEB_GRANT_LIMIT]) {
    const char *host=attempt->route_hosts;
    for (size_t i=0;i<attempt->route_host_count;++i) {
        hosts[i]=host;
        host+=strlen(host)+1u;
    }
    MdWebReceiptPolicy policy = {
        .mode=attempt->mode,.rich=attempt->rich,.metered=attempt->metered,
        .route_hosts=hosts,.route_host_count=attempt->route_host_count,.route_limit=attempt->route_limit,
        .wait_evidence=attempt->wait_evidence
    };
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
                               MdWebCandidate **candidates,size_t *candidate_count,char **observed) {
    *material = NULL;
    *candidates = NULL;
    *candidate_count = 0;
    *observed=NULL;
    if (md_web_has_material(observation,attempt->mode)) {
        char wire[MD_WIRE_CAP];
        const char *host=attempt->host;
        const char *grant=attempt->route_hosts;
        for (size_t i=0;i<attempt->route_host_count;++i) {
            if (md_web_url_allowed(observation->response.final_url,grant)) {
                host=grant;
                break;
            }
            grant+=strlen(grant)+1u;
        }
        if (!md_document_encode_web(&s->scope,turn,attempt->id,host,observation,
                                    attempt->rich,attempt->candidate_published,
                                    attempt->candidate_listing_action,attempt->candidate_number,wire)) return false;
        *material = md_copy(wire);
        if (!*material) return false;
    } else if (attempt->rich && attempt->mode!=MD_WEB_SOURCE &&
               observation->interpreted==MD_WEB_OK && observation->content.candidate_count) {
        *candidate_count=observation->content.candidate_count;
        *candidates=malloc(*candidate_count*sizeof(**candidates));
        if (!*candidates) return false;
        memcpy(*candidates,observation->content.candidates,*candidate_count*sizeof(**candidates));
    }
    const MdWebResult *response=&observation->response;
    if (response->hop_count>1u) {
        size_t bytes=0;
        for (size_t i=0;i<response->hop_count;++i)
            if (response->hops[i].status) bytes+=strlen(response->hops[i].url)+1u;
        *observed=malloc(bytes);
        if (!*observed) return false;
        char *out=*observed;
        for (size_t i=0;i<response->hop_count;++i) {
            if (!response->hops[i].status) continue;
            size_t size=strlen(response->hops[i].url)+1u;
            memcpy(out,response->hops[i].url,size);
            out+=size;
        }
    }
    return true;
}

static void accept_web_result(MdSession *s, size_t turn, const MdWebObservation *o, char *material,
                              MdWebCandidate *candidates,size_t count,char *observed) {
    MdWebAttempt *attempt = &s->web[turn-1];
    attempt->completed = true;
    attempt->status=o->response.status;
    attempt->interpreted_status=o->interpreted;
    attempt->interpreted = o->interpreted==MD_WEB_OK && o->response.status==MD_WEB_OK;
    attempt->candidate_limit = o->content.candidate_limit;
    attempt->candidates = candidates;
    attempt->candidate_count = count;
    attempt->entity_bytes = o->response.bytes_read;
    attempt->starts=o->response.hop_count;
    attempt->observed_urls=observed;
    const char *last_observed=observed;
    if (observed) for (size_t i=0;i<o->response.hop_count;++i) {
        if (!o->response.hops[i].status) break;
        if (attempt->observed_count++) last_observed+=strlen(last_observed)+1u;
    }
    if (md_web_retry_observe(&o->response,&attempt->retry.due)!=MD_WEB_RETRY_UNOBSERVED) {
        attempt->retry.turn=turn;
        attempt->retry_url=last_observed;
    }
    attempt->redirect_deferred=attempt->wait_evidence && !strcmp(o->response.stage,"redirect-retry");
    if (o->redirect_wait.turn) attempt->retry=o->redirect_wait;
    if (attempt->compound.plan) {
        attempt->compound_reason = attempt->redirect_deferred ?
                                   (o->redirect_wait.turn ? "WEB_RETRY_DEFERRED" : "WEB_REDIRECT_RETRY_DEFERRED") :
                                   o->response.status==MD_WEB_LIMIT || o->interpreted==MD_WEB_LIMIT ?
                                   "WEB_RESOURCE_LIMIT" : o->response.http_status==429u ?
                                   "WEB_RATE_LIMIT" : attempt->retry.turn ?
                                   "WEB_RETRY_OBSERVED" : "WEB_SOURCE_UNAVAILABLE";
    }
    memcpy(attempt->retrieved_at,o->response.retrieved_at,sizeof(attempt->retrieved_at));
    memcpy(attempt->published,o->content.published,sizeof(attempt->published));
    if (material) {
        memcpy(attempt->hash,o->response.content_sha256,sizeof(attempt->hash));
        MdRecorded *r = &s->records[turn-1];
        (void)md_make_id(r->id,"evidence",turn);
        r->wire = material;
        r->kind = MD_SAVE_EVIDENCE;
        r->active = true;
        if (attempt->compound.plan) attempt->compound_document=r->id;
        ++s->generation;
    }
}

static const char *route_host(const MdWebReceiptPolicy *policy,const char *url)
{
    for (size_t i=0;i<policy->route_host_count;++i)
        if (md_web_url_allowed(url,policy->route_hosts[i])) return policy->route_hosts[i];
    return NULL;
}

static bool replay_redirect_wait(const MdSession *s,size_t turn,const MdWebReceiptPolicy *policy,
                                 const MdWebObservation *observation)
{
    const MdWebRetryReference *reference=&observation->redirect_wait;
    if (!reference->turn) return true;
    const char *target=observation->response.location;
    const char *host=route_host(policy,target);
    MdWebDisclosure disclosure={s->protected_turn,turn,false,false};
    if (!host || reference->turn>=turn || !md_private_allows(&disclosure,target,true)) return false;
    int64_t observed, checked;
    if (!md_web_unix_seconds(s->web[reference->turn-1u].retrieved_at,&observed) ||
        !md_web_unix_seconds(reference->checked,&checked) || observed>checked) return false;
    MdWebAccess wait={.invocation=s->web[turn-1u].invocation};
    memcpy(wait.retry.checked,reference->checked,sizeof wait.retry.checked);
    return inspect_web_retry(s,host,turn-1u,true,&wait) && wait.deferred &&
           wait.retry.turn==reference->turn && wait.retry.due==reference->due;
}

static bool replay_web_result(MdSession *s,const char *wire,const MdJson *parsed,
                              const char *id,const char *entity,size_t entity_bytes) {
    for (size_t i = 0; i < s->accepted_turns; ++i) {
        MdWebAttempt *attempt = &s->web[i];
        if (!attempt->url || strcmp(attempt->id,id)) continue;
        const char *hosts[MD_WEB_GRANT_LIMIT];
        MdWebReceiptPolicy policy = web_policy(s,i+1,attempt,hosts);
        MdWebObservation observation;
        if (attempt->completed ||
            !md_web_receipt_decode(&s->scope,i+1,id,attempt->url,attempt->host,
                                    wire,parsed,&policy,entity,entity_bytes,&observation) ||
            !replay_redirect_wait(s,i+1,&policy,&observation))
            return false;
        char *material,*observed;
        MdWebCandidate *candidates;
        size_t count;
        if (!prepare_web_record(s,i+1,attempt,&observation,&material,&candidates,&count,&observed)) {
            free(material); free(candidates); free(observed);
            return false;
        }
        accept_web_result(s,i+1,&observation,material,candidates,count,observed);
        return true;
    }
    return false;
}

static bool route_seen(const MdWebAttempt *attempt,const char *url,const char *host)
{
    if (!attempt->url) return false;
    if (md_web_same_resource(attempt->url,url,host)) return true;
    const char *seen=attempt->observed_urls;
    for (size_t i=0;i<attempt->observed_count;++i) {
        if (md_web_same_resource(seen,url,host)) return true;
        seen+=strlen(seen)+1u;
    }
    return false;
}

static const char *route_stop(const MdSession *s,size_t turn,const MdWebReceiptPolicy *policy,
                              MdWebObservation *observation,const char *from,char target[MD_WEB_URL_LIMIT+1],
                              const char **host)
{
    MdWebResult *response=&observation->response;
    if (!md_web_redirect_url(from,response->location,target)) return "redirect-location";
    *host=route_host(policy,target);
    MdWebDisclosure disclosure={s->protected_turn,turn,false,false};
    if (!*host || !md_private_allows(&disclosure,target,true)) return "redirect-authority";
    for (size_t i=0;i<response->hop_count;++i)
        if (md_web_same_resource(response->hops[i].url,target,*host)) return "redirect-cycle";
    for (size_t i=0;i+1u<turn;++i)
        if (!s->web[i].completed && route_seen(&s->web[i],target,*host)) return "redirect-pending";
    int64_t due;
    if (md_web_redirect_wait(response,&due)!=MD_WEB_RETRY_UNOBSERVED) return "redirect-retry";
    MdWebAccess wait={.invocation=s->web[turn-1u].invocation};
    if (!inspect_web_retry(s,*host,turn-1u,false,&wait)) return "redirect-time";
    if (wait.deferred) {
        if (policy->wait_evidence) {
            int64_t received, checked, prior;
            if (!md_web_unix_seconds(response->retrieved_at,&received) ||
                !md_web_unix_seconds(s->web[wait.retry.turn-1u].retrieved_at,&prior) ||
                !md_web_unix_seconds(wait.retry.checked,&checked) ||
                received>checked || prior>checked) return "redirect-time";
            observation->redirect_wait=wait.retry;
            memcpy(response->location,target,strlen(target)+1u);
        }
        return "redirect-retry";
    }
    return response->hop_count>=policy->route_limit ? "redirect-limit" : NULL;
}

static unsigned web_remaining_ms(const MdSession *s)
{
    if (s->web_deadline_ms<0) return 0;
    if (!s->web_deadline_ms) return MD_WEB_TOTAL_MS;
    int64_t now=md_web_monotonic_ms();
    if (now<0 || now>=s->web_deadline_ms) return 0;
    int64_t remaining=s->web_deadline_ms-now;
    return remaining>MD_WEB_TOTAL_MS ? MD_WEB_TOTAL_MS : (unsigned)remaining;
}

static void fetch_route(const MdSession *s,size_t turn,const MdWebReceiptPolicy *policy,
                        MdWebObservation *observation,char *entity,size_t byte_limit,
                        unsigned remaining_ms)
{
    MdWebResult *out=&observation->response;
    const MdWebAttempt *attempt=&s->web[turn-1u];
    if (!policy->route_limit) {
        md_web_fetch_limited(attempt->url,attempt->host,out,entity,byte_limit,remaining_ms);
        return;
    }
    int64_t start=md_web_monotonic_ms();
    if (start<0) {
        out->status=MD_WEB_UNAVAILABLE;
        memcpy(out->stage,"platform",sizeof "platform");
        return;
    }
    if (!remaining_ms) {
        out->status=MD_WEB_TIMEOUT;
        memcpy(out->stage,"deadline",sizeof "deadline");
        return;
    }
    MdWebResult step;
    char target[MD_WEB_URL_LIMIT+1];
    char current[MD_WEB_URL_LIMIT+1];
    memcpy(current,attempt->url,strlen(attempt->url)+1u);
    const char *host=attempt->host;
    for (;;) {
        int64_t now=md_web_monotonic_ms(), elapsed=now-start;
        if (now<0 || elapsed<0 || elapsed>=remaining_ms) {
            out->status=MD_WEB_TIMEOUT;
            memcpy(out->stage,"redirect-time",sizeof "redirect-time");
            return;
        }
        md_web_fetch_limited(current,host,&step,entity,byte_limit,remaining_ms-(unsigned)elapsed);
        size_t count=out->hop_count;
        step.hops[count].status=step.http_status;
        if (!step.http_status) {
            step.http_status=out->http_status;
            memcpy(step.final_url,out->final_url,strlen(out->final_url)+1u);
            memcpy(step.retrieved_at,out->retrieved_at,sizeof step.retrieved_at);
        }
        memcpy(step.hops,out->hops,count*sizeof step.hops[0]);
        memcpy(step.hops[count].url,current,strlen(current)+1u);
        step.hop_count=count+1u;
        *out=step;
        if (out->status!=MD_WEB_REDIRECT || !md_web_redirect_status(out->http_status)) return;
        const char *stop=route_stop(s,turn,policy,observation,current,target,&host);
        if (stop) {
            memcpy(out->stage,stop,strlen(stop)+1u);
            if (!strcmp(stop,"redirect-limit")) out->status=MD_WEB_LIMIT;
            if (!strcmp(stop,"redirect-time")) out->status=MD_WEB_TIMEOUT;
            return;
        }
        memcpy(current,target,strlen(target)+1u);
    }
}

static MdStatus dispatch_web(MdSession *s, size_t turn, MdResult *out) {
    MdWebAttempt *attempt = &s->web[turn-1];
    const char *hosts[MD_WEB_GRANT_LIMIT];
    MdWebReceiptPolicy policy = web_policy(s,turn,attempt,hosts);
    MdWebObservation observation = {0};
    size_t byte_limit = s->web_byte_limit ? s->web_byte_limit : MD_WEB_ENTITY_LIMIT;
    if (s->web_request_limit && s->web_request_limit < byte_limit) byte_limit = s->web_request_limit;
    char *entity = malloc(byte_limit+1u);
    if (!entity) return MD_ERROR;
    if (s->web_deadline_ms<0) {
        observation.response.status=MD_WEB_UNAVAILABLE;
        memcpy(observation.response.stage,"platform",sizeof "platform");
    } else {
        fetch_route(s,turn,&policy,&observation,entity,byte_limit,web_remaining_ms(s));
    }
    observation.response.prioritize_articles = attempt->metered && attempt->mode == MD_WEB_DISCOVERY;
    const char *observed_host=md_web_result_host(&observation.response,hosts,policy.route_host_count);
    if (!observed_host) observed_host=attempt->host;
    md_web_observe(&observation,observed_host,attempt->mode);
    char *material,*observed;
    MdWebCandidate *candidates;
    size_t count;
    char *receipt=NULL;
    if (!prepare_web_record(s,turn,attempt,&observation,&material,&candidates,&count,&observed) ||
        !(receipt=md_web_receipt_encode(&s->scope,turn,attempt->id,attempt->url,attempt->host,
                                        &observation,&policy))) {
        free(material); free(candidates); free(observed);
        observation.response.status = MD_WEB_LIMIT;
        observation.response.body_size = 0;
        observation.response.content_sha256[0] = '\0';
        observation.redirect_wait=(MdWebRetryReference){0};
        if (!strcmp(observation.response.stage,"redirect-retry")) observation.response.stage[0]='\0';
        memset(&observation.content,0,sizeof(observation.content));
        md_web_observe(&observation,observed_host,attempt->mode);
        if (!prepare_web_record(s,turn,attempt,&observation,&material,&candidates,&count,&observed) ||
            !(receipt=md_web_receipt_encode(&s->scope,turn,attempt->id,attempt->url,attempt->host,
                                            &observation,&policy))) {
            free(material); free(candidates); free(observed); free(entity);
            return MD_ERROR;
        }
    }
    bool recorded = md_journal_append_web_receipt(s->journal,receipt,entity,observation.response.body_size);
    free(entity);
    observation.response.extended = NULL;
    if (!recorded) {
        free(receipt);
        free(material);
        free(candidates);
        free(observed);
        return line_error(out,s->english ? "The acquisition outcome was not recorded." :
                                      "ウェブ取得の結果を保存できませんでした。",MD_ERROR);
    }
    accept_web_result(s,turn,&observation,material,candidates,count,observed);
    out->effect_wire = receipt;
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
    *structured = !strcmp(j->nodes[mode].text,"構造入力") || !strcmp(j->nodes[mode].text,"用途入力");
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

static bool restore_compound_sources(MdJson *judgment,const char *wire,size_t plan,
                                     const MdRecorded *records,size_t count,
                                     MdCompoundWeb *web,bool *pending)
{
    if (!wire || !md_json_parse(judgment,wire,strlen(wire))) return false;
    int array=md_judgment_parts(judgment,0);
    if (array<0) return false;
    size_t slot=0;
    web->plan_turn=plan;
    for (int item=judgment->nodes[array].child;item>=0;item=judgment->nodes[item].next) {
        if (slot==MD_COMPOUND_LIMIT) return false;
        MdCompoundSource *source=&web->sources[slot++];
        int decision=md_json_get(judgment,item,"判断");
        int body=md_json_get(judgment,decision,"本体");
        const char *why=text_field(judgment,body,"理由");
        if (why && !strcmp(why,"WEB_SOURCE_REQUIRED")) *pending=true;
        if (!md_web_read_retry_reference(judgment,body,&source->retry)) return false;
        if (source->retry.turn && why) {
            if (!strcmp(why,"WEB_RETRY_DEFERRED")) source->reason="WEB_RETRY_DEFERRED";
            if (!strcmp(why,"WEB_RATE_LIMIT")) source->reason="WEB_RATE_LIMIT";
            if (!strcmp(why,"WEB_RETRY_OBSERVED")) source->reason="WEB_RETRY_OBSERVED";
        }
        int result=md_json_get(judgment,body,"成果");
        const char *type=text_field(judgment,result,"種別");
        if (type && !strcmp(type,"取得資料参照")) {
            const char *id=text_field(judgment,result,"識別");
            if (!id) return false;
            source->reason=why && !strcmp(why,"WEB_CACHED") ? "WEB_CACHED" : "WEB_SOURCE_UNAVAILABLE";
            for (size_t i=0;i<count;++i)
                if (records[i].kind==MD_SAVE_EVIDENCE && !strcmp(records[i].id,id)) {
                    source->document=records[i].id;
                    break;
                }
        }
    }
    return true;
}

static MdStatus evaluate_saved(const MdSession *s, size_t i, const MdRecorded *records, size_t count,
                               const char *prior_wire, const MdChangedJudgments *changed,
                               char decision[MD_WIRE_CAP], MdChange *outcome) {
    const MdRetainedInput *prior = &s->retained[i];
    MdJson parsed;
    const MdJsonNode *source;
    bool structured;
    if (!prior->request || !read_origin(&parsed,prior->origin,&source,&structured))
        return MD_ERROR;
    size_t origin_len = strlen(prior->origin), request_len = strlen(prior->request);
    MdInput original={0};
    if (origin_len >= sizeof original.origin || request_len >= sizeof original.request)
        return MD_ERROR;
    memcpy(original.origin,prior->origin,origin_len+1);
    memcpy(original.request,prior->request,request_len+1);
    char source_text[MD_WIRE_CAP];
    if (source->text_len>=sizeof source_text) return MD_ERROR;
    memcpy(source_text,source->text,source->text_len);
    source_text[source->text_len]='\0';
    original.source = source_text;
    original.source_len = source->text_len;
    original.rechecking = true;
    original.effect_access = NULL;
    original.web_access = NULL;
    MdCompoundWeb compound={0};
    int marker=md_json_get(&parsed,md_json_get(&parsed,0,"本体"),"複合取得");
    if (!structured && marker>=0) {
        unsigned plan;
        bool pending=false;
        const char *frozen=s->records[i].wire;
        if (!admission_number(&parsed,marker,"計画",&plan) || !plan || plan>i+1u ||
            !restore_compound_sources(&parsed,frozen,plan,records,count,&compound,&pending)) return MD_ERROR;
        if (plan==i+1u && pending) {
            memcpy(decision,frozen,strlen(frozen)+1u);
            *outcome=(MdChange){.track_judgment=true};
            return MD_OK;
        }
        if (plan<i+1u) original.compound_web=&compound;
    }
    original.reference_time = NULL;
    if (prior_wire && strstr(prior_wire,"日時基準") && md_json_parse(&parsed,prior_wire,strlen(prior_wire)))
        original.reference_time = text_field(&parsed,md_json_get(&parsed,0,"本体"),"日時基準");
    original.knowledge = s->knowledge;
    return md_core_reevaluate(&s->scope,i+1,&original,records,count,prior_wire,changed,decision,outcome);
}

static void add_prospective_material(const MdSession *s,MdRecorded *entry, const MdChange *change, const MdInput *input) {
    memcpy(entry->id,change->id,strlen(change->id)+1);
    entry->wire = input->request;
    entry->kind = change->kind;
    entry->active = true;
    entry->binary = s->attachment.data;
    entry->binary_size = s->attachment.size;
    entry->attachment_kind = s->attachment_kind;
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

static bool affected_material_conditions(const MdSession *s, const MdChange *change,
                                         const MdJson *material, int conditions, bool *affected) {
    *affected = false;
    for (int i = material->nodes[conditions].child; i >= 0; i = material->nodes[i].next) {
        const char *id = material->nodes[i].text;
        if (change->kind == MD_SAVE_CONDITION) {
            if (!strcmp(change->id,id) ||
                (change->replaces[0] && scalar_changes_reference(s,change,id))) {
                *affected = true;
                return true;
            }
            continue;
        }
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
                                   const MdInput *input, bool track_document_set, bool invalid[MD_MAX_TURNS]) {
    MdJson material;
    if (!md_json_parse(&material,input->request,strlen(input->request))) return false;
    int body = md_json_get(&material,0,"本体");
    bool relation = md_json_get(&material,body,"命題") >= 0 || md_json_get(&material,body,"規則") >= 0;
    bool text_document=false;
    const char *source_type=track_document_set ? text_field(&material,body,"情報源区分") : NULL;
    if (source_type && !strcmp(source_type,"資料入力")) {
        MdDocumentView view;
        if (!md_document_read(&material,&view)) return false;
        text_document=view.projection<0;
    }
    bool changed_materials[MD_MAX_TURNS] = {false};
    if (!relation && !text_document) {
        bool new_condition = change->kind == MD_SAVE_CONDITION;
        if (!new_condition && md_json_get(&material,body,"値") < 0) return true;
        bool any = false;
        for (size_t i = 0; i < s->accepted_turns; ++i) {
            const MdRecorded *r = &s->records[i];
            if (!r->active || r->kind != MD_SAVE_EVIDENCE || !r->wire) continue;
            MdJson stored;
            if (!md_json_parse(&stored,r->wire,strlen(r->wire))) return false;
            int stored_body=md_json_get(&stored,0,"本体");
            /* A newly defined condition can activate a previously dormant rule.
               Keep the historical registration behavior of external claims. */
            if (new_condition && md_json_get(&stored,stored_body,"規則")<0) continue;
            int conditions=md_rel_applicability(&stored,stored_body);
            if (conditions<0) continue;
            if (!affected_material_conditions(s,change,&stored,conditions,&changed_materials[i]))
                return false;
            any |= changed_materials[i];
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
    add_prospective_material(s,&prospective[turn-1],change,input);
    size_t topic_start=s->accepted_turns;
    if (text_document)
        while (topic_start && !s->records[topic_start-1u].topic_break) --topic_start;
    for (size_t i = 0; i < s->accepted_turns; ++i) {
        const MdRecorded *record = &s->records[i];
        if (invalid[i] || record->kind != MD_SAVE_JUDGMENT || record->cancelled) continue;
        const char *old = md_record_wire(record);
        MdJson decision;
        if (!md_json_parse(&decision,old,strlen(old))) return false;
        bool affected = false;
        if (text_document) {
            if (i<topic_start || !s->retained[i].request) continue;
            MdJson requested;
            const char *wire=s->retained[i].request;
            if (!md_json_parse(&requested,wire,strlen(wire))) return false;
            int operation=md_json_get(&requested,md_json_get(&requested,0,"本体"),"操作");
            const char *verb=text_field(&requested,operation,"演算");
            const char *scope=text_field(&requested,operation,"計算種別");
            affected=verb && !strcmp(verb,"資料関係照合") && scope &&
                     (!strcmp(scope,"登録資料") || !strcmp(scope,"唯一資料") ||
                      (!strcmp(scope,"前提集合") && md_json_get(&requested,operation,"入力位置列")<0));
        } else if (relation) {
            affected = md_rel_material_may_affect(&material,&decision,prospective,turn);
        } else {
            for (size_t k = 0; k < s->accepted_turns && !affected; ++k) {
                if (!changed_materials[k]) continue;
                const char *wire = s->records[k].wire;
                MdJson affected_material;
                if (!md_json_parse(&affected_material,wire,strlen(wire))) return false;
                affected = md_rel_material_may_affect(&affected_material,&decision,prospective,turn);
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
    if (change->kind == MD_SAVE_EVIDENCE || change->kind == MD_SAVE_CONDITION)
        add_prospective_material(s,&prospective[turn-1],change,input);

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
        if (input->binary_output && md_judgment_parts(&candidate,0)>=0) {
            entry->binary=input->binary_output->data;
            entry->binary_size=input->binary_output->size;
        }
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

static bool source_reference_time_needed(const MdInputProfile *profile,const MdJson *request)
{
    int body=md_json_get(request,0,"本体");
    int op=md_json_get(request,body,"操作");
    const char *operation=text_field(request,op,"演算");
    if (!operation) return false;
    if (md_input_has_session_feature(profile,MD_INPUT_SESSION_RELATIVE_NEWS_TIME) &&
        relative_news(request,op)) return true;
    if (!profile->topic_source_lookup || strcmp(operation,"会話")) return false;
    int target=md_json_get(request,op,"参照");
    const char *target_kind=text_field(request,target,"種別");
    const char *function=text_field(request,op,"機能");
    int meaning=md_json_get(request,op,"意味");
    const char *meaning_kind=text_field(request,meaning,"意味種別");
    bool typed_question=profile->typed_question_source_lookup && meaning_kind &&
                        !strcmp(meaning_kind,"質問");
    return (target_kind && !strcmp(target_kind,"話題")) ||
           (function && !strcmp(function,"定義")) || typed_question;
}

static bool voice_origin_write(MdInput *input,const MdVoiceOrigin *voice)
{
    if (strlen(voice->sha256)!=64 || strspn(voice->sha256,"0123456789abcdef")!=64 ||
        !voice->frames || voice->frames>MD_ASR_MAX_FRAMES) return false;
    size_t end=strlen(input->origin);
    if (end<2 || strcmp(input->origin+end-2,"}}")) return false;
    char *tail=input->origin+end-2;
    size_t room=sizeof input->origin-end+2;
    MdWriter writer={tail,0,room,true};
    md_write(&writer,",\"音声入力\":{\"能力ID\":\"local-voice-input\",\"版\":\"1\",\"履歴能力ID\":");
    if (!md_core_write_capability_history(&writer,"local-voice-input")) return false;
    md_write(&writer,",\"認識版\":");
    md_quote_n(&writer,MD_ASR_MODEL,strlen(MD_ASR_MODEL));
    md_write(&writer,",\"原音SHA256\":");
    md_quote_n(&writer,voice->sha256,64u);
    md_write(&writer,",\"標本化周波数\":16000,\"開始フレーム\":0,\"終了フレーム\":");
    char frames[16];
    int n=snprintf(frames,sizeof frames,"%u",voice->frames);
    if (n<=0 || (size_t)n>=sizeof frames) return false;
    md_write(&writer,frames);
    md_write(&writer,"}}}");
    return writer.ok;
}

static bool executes_wasm(const MdJson *j,int op)
{
    const char *name=text_field(j,op,"演算");
    if (!name) return false;
    if (!strcmp(name,"WASM実行")) return true;
    if (!strcmp(name,"WASM CSV集計")) {
        int definition=md_json_get(j,op,"定義");
        int run=md_json_get(j,definition,"実行");
        if (run>=0 && j->nodes[run].kind==MD_JSON_TRUE) return true;
    }
    if (strcmp(name,"複合")) return false;
    int parts=md_json_get(j,op,"部分");
    if (parts<0 || j->nodes[parts].kind!=MD_JSON_ARRAY) return false;
    for (int i=j->nodes[parts].child;i>=0;i=j->nodes[i].next)
        if (executes_wasm(j,md_json_get(j,i,"操作"))) return true;
    return false;
}

static bool stop_admission(MdSession *s,AdmissionState state);

static bool actor_request(MdSession *s,size_t turn,size_t bytes,MdInput *input)
{
    char q[65],o[65],p[65],end[32];
    if(!md_make_id(q,"request",turn)||!md_make_id(o,"origin",turn)||!md_make_id(p,"process",turn))return false;
    MdWriter origin={input->origin,0,sizeof input->origin,true};
    md_record_start(&origin,"原文",o,&s->scope);
    md_write(&origin,"\"本体\":{");field_string(&origin,"主体",s->scope.actor);
    md_write(&origin,",\"入力種別\":\"自然文\",\"原文\":");md_quote_n(&origin,input->source,bytes);
    md_write(&origin,",\"入力版\":\"" MD_INPUT_VERSION_C70_R8 "\"}}");
    if(!origin.ok)return false;
    MdWriter w={input->request,0,sizeof input->request,true};
    md_record_start(&w,"要求",q,&s->scope);md_write(&w,"\"依存\":[");emit_dependency(&w,"原文",o);
    md_write(&w,"],\"本体\":{");field_string(&w,"処理ID",p);
    md_write(&w,",");field_string(&w,"原文参照",o);md_write(&w,",");field_string(&w,"主語",s->scope.actor);
    md_write(&w,",\"目的\":\"専門処理\",\"対象\":\"会話文脈\",\"操作\":{\"演算\":\"主体記憶\"},"
               "\"条件参照\":[],\"制約\":{},\"原文位置\":{\"開始\":0,\"終了\":");
    snprintf(end,sizeof end,"%zu",bytes);md_write(&w,end);md_write(&w,"}}}");
    input->actor_view=s->actor_views[turn-1];return w.ok;
}

static const char attachment_prefix[]="{\"保管\":\"添付資材.v1\",\"形式\":\"";

static bool pdf_evidence_page(const void *data,size_t bytes,size_t page_number,
                              MdPdfBundle *bundle,MdPdfPage *page)
{
    if (!md_pdf_bundle_read(data,bytes,bundle) ||
        !md_pdf_bundle_page(bundle,page_number ? page_number-1u : bundle->count-1u,page))
        return false;
    md_pdf_page_externalize(page);
    return true;
}

static bool attachment_manifest(const char *text,size_t bytes)
{
    return text && bytes>=sizeof attachment_prefix-1u &&
           !memcmp(text,attachment_prefix,sizeof attachment_prefix-1u);
}

static bool seal_pdf_origin(MdInput *input,const MdJournalBlob *blob)
{
    size_t length=strlen(input->origin);
    char digest[65], bytes[32];
    int n=snprintf(bytes,sizeof bytes,"%zu",blob->size);
    if (length<2u || n<=0 || (size_t)n>=sizeof bytes ||
        !md_artifact_sha256(blob->data,blob->size,digest)) return false;
    MdWriter w={input->origin,length-2u,sizeof input->origin,true};
    md_write(&w,",\"原本保管\":{\"版\":\"PDF.v1\",\"バイト数\":");
    md_write(&w,bytes);
    md_write(&w,",");
    field_string(&w,"SHA256",digest);
    md_write(&w,"}}}");
    return w.ok;
}

static bool binary_matches(const MdJson *record,int proof,const void *bytes,size_t size)
{
    int count=md_json_get(record,proof,"バイト数");
    const char *digest=text_field(record,proof,"SHA256");
    char expected[65], number[32];
    int n=snprintf(number,sizeof number,"%zu",size);
    return digest && count>=0 && record->nodes[count].kind==MD_JSON_NUMBER &&
           n>0 && (size_t)n<sizeof number && (size_t)n==record->nodes[count].text_len &&
           !memcmp(number,record->nodes[count].text,(size_t)n) &&
           md_artifact_sha256(bytes,size,expected) && !strcmp(digest,expected);
}

static bool decision_binary(const MdJson *record,const void *bytes,size_t size)
{
    return binary_matches(record,md_decision_binary_descriptor(record,0),bytes,size);
}

static bool decision_wave_output(const MdJson *record)
{
    const char *reason=text_field(record,md_json_get(record,0,"本体"),"理由");
    const char *name=text_field(record,md_decision_binary_descriptor(record,0),"名称");
    return reason && !strcmp(reason,"SPEECH_OUTPUT_READY") && name && !strcmp(name,"answer.wav");
}

static bool decision_named_report(const MdJson *record,const char *name,const char *reason)
{
    const char *stored_name=text_field(record,md_decision_binary_descriptor(record,0),"名称");
    const char *stored_reason=text_field(record,md_json_get(record,0,"本体"),"理由");
    return stored_name && stored_reason && !strcmp(stored_name,name) && !strcmp(stored_reason,reason);
}

static bool decision_readable_report(const MdJson *record)
{
    int descriptor=md_decision_binary_descriptor(record,0);
    return decision_named_report(record,md_document_search_report_name,"DOCUMENT_LINE_SEARCHED") ||
           md_document_output_limit(record,0,descriptor)>MD_BINARY_OUTPUT_LIMIT;
}

static bool project_compound_reports(const MdJson *original,const MdReportView stored[MD_COMPOUND_LIMIT],
                                     const MdJson *projected,MdReportView views[MD_COMPOUND_LIMIT])
{
    int source=md_judgment_parts(original,0), target=md_judgment_parts(projected,0);
    if (source<0 || target<0) return false;
    size_t slot=0;
    for (int p=projected->nodes[target].child;p>=0;p=projected->nodes[p].next,++slot) {
        int leaf=md_json_get(projected,p,"判断");
        const char *id=text_field(projected,leaf,"識別");
        size_t bytes;
        if (slot==MD_COMPOUND_LIMIT || !id || !md_compound_report_size(projected,leaf,&bytes)) return false;
        if (!bytes) continue;
        int proof=md_decision_binary_descriptor(projected,leaf);
        const char *name=text_field(projected,proof,"名称"), *digest=text_field(projected,proof,"SHA256");
        if (!name || !digest) return false;
        size_t index=0;
        for (int q=original->nodes[source].child;q>=0;q=original->nodes[q].next,++index) {
            if (index==MD_COMPOUND_LIMIT) return false;
            int peer=md_json_get(original,q,"判断");
            const char *stored_id=text_field(original,peer,"識別");
            if (!stored_id || strcmp(id,stored_id)) continue;
            int stored_proof=md_decision_binary_descriptor(original,peer);
            const char *stored_name=text_field(original,stored_proof,"名称");
            const char *stored_digest=text_field(original,stored_proof,"SHA256");
            if (stored[index].size==bytes && stored_name && !strcmp(name,stored_name) &&
                stored_digest && !strcmp(digest,stored_digest)) views[slot]=stored[index];
            break;
        }
    }
    return true;
}

static bool stored_compound_reports(const MdRecorded *record,const char *wire,const MdJson *decision,
                                    MdReportView views[MD_COMPOUND_LIMIT])
{
    if (!record->binary || !record->wire) return true;
    if (!strcmp(record->wire,wire))
        return md_compound_reports(decision,0,record->binary,record->binary_size,views);
    MdJson original;
    MdReportView stored[MD_COMPOUND_LIMIT]={0};
    return md_json_parse(&original,record->wire,strlen(record->wire)) &&
           md_compound_reports(&original,0,record->binary,record->binary_size,stored) &&
           project_compound_reports(&original,stored,decision,views);
}

static bool finalize_compound_reports(const MdJson *original,const char *wire,MdBinaryOutput *output,
                                      MdReportView views[MD_COMPOUND_LIMIT])
{
    MdJson final;
    MdReportView projected[MD_COMPOUND_LIMIT]={0};
    if (!md_json_parse(&final,wire,strlen(wire)) ||
        !project_compound_reports(original,views,&final,projected)) return false;
    char *data=output->data;
    size_t used=0;
    for (size_t i=0;i<MD_COMPOUND_LIMIT;++i) {
        if (!projected[i].data) continue;
        if ((const char *)projected[i].data<data+used) return false;
        memmove(data+used,projected[i].data,projected[i].size);
        used+=projected[i].size;
    }
    output->size=used;
    if (!used) {
        free(output->data);
        output->data=NULL;
    }
    memset(views,0,MD_COMPOUND_LIMIT*sizeof *views);
    return md_compound_reports(&final,0,output->data,output->size,views);
}

static bool replay_binary_matches(const MdSession *s,bool wave)
{
    const MdJournalBlob *saved=s->replay_output;
    return !s->replaying_effects ||
           (saved ? (saved->kind==MD_JOURNAL_BLOB_WAV)==wave &&
                    s->binary_output.data && saved->size==s->binary_output.size &&
                    !memcmp(saved->data,s->binary_output.data,saved->size) :
                    !s->binary_output.size);
}

static int document_relation(const MdJson *json)
{
    return md_json_get(json,md_json_get(json,0,"本体"),"資料横断");
}

static bool resolve_saved_document_report(const MdSession *s,const char *wire,size_t turn,
                                          const MdJson *decision,MdDocumentReport *report)
{
    int descriptor=md_json_get(decision,document_relation(decision),"記録出力");
    if (descriptor>=0) {
        if (turn<=s->inherited_turns || turn>s->accepted_turns) return false;
        const char *effective=md_record_wire(&s->records[turn-1u]);
        if (!effective || strcmp(wire,effective)) return false;
    }
    return md_document_report_resolve(&s->scope,s->records,s->accepted_turns,turn,decision,NULL,false,report);
}

static char *render_parsed_answer(const MdSession *s,const char *wire,size_t turn,
                                  const MdJson *decision,bool english,bool archived,bool history)
{
    MdDocumentReport report;
    if (!resolve_saved_document_report(s,wire,turn,decision,&report)) {
        if (!history) return NULL;
        report=(MdDocumentReport){0};
    }
    MdReportView parts[MD_COMPOUND_LIMIT]={0};
    if (!report.data && turn && turn<=s->accepted_turns) {
        const MdRecorded *r=&s->records[turn-1u];
        bool active=r->active && !r->cancelled && !r->replacement_turn;
        if (r->binary && md_judgment_parts(decision,0)>=0) {
            if ((archived || active) && !stored_compound_reports(r,wire,decision,parts)) {
                if (!history) return NULL;
                memset(parts,0,sizeof parts);
            }
        } else if (r->binary && active && decision_readable_report(decision) &&
                   decision_binary(decision,r->binary,r->binary_size)) {
            report.data=r->binary;
            report.size=r->binary_size;
        }
    }
    return md_output_render_with_report(wire,english,report.data,report.size,parts);
}

typedef struct {
    const MdSession *session;
    const char *historical;
} SessionSpeech;

static int saved_speech_metadata(const MdJson *record)
{
    int body=md_json_get(record,0,"本体");
    int blocks=md_json_get(record,body,"成果ブロック");
    if (blocks<0 || record->nodes[blocks].kind!=MD_JSON_ARRAY) return -1;
    return md_json_get(record,record->nodes[blocks].child,"値");
}

static MdSpeechStatus restore_speech(const SessionSpeech *call,const MdJson *saved,int value,
                                     MdSpeechResult *out)
{
    const MdJournalBlob *blob=call->session->replay_output;
    const char *text_digest=text_field(saved,value,"本文SHA256");
    const char *engine=text_field(saved,value,"音声器"), *voice=text_field(saved,value,"声");
    if (!blob || blob->kind!=MD_JOURNAL_BLOB_WAV || !decision_wave_output(saved) ||
        !text_digest || strcmp(text_digest,out->text_sha256) ||
        !engine || strcmp(engine,"windows-sapi.v1") ||
        !voice || strlen(voice)>=sizeof out->voice || !md_document_text_valid(voice,strlen(voice),false) ||
        !md_artifact_valid(MD_ARTIFACT_WAV,blob->data,blob->size) ||
        !decision_binary(saved,blob->data,blob->size)) return MD_SPEECH_ERROR;
    out->wave=malloc(blob->size);
    if (!out->wave) return MD_SPEECH_ERROR;
    memcpy(out->wave,blob->data,blob->size);
    out->size=blob->size;
    memcpy(out->voice,voice,strlen(voice)+1u);
    return MD_SPEECH_READY;
}

static MdSpeechStatus render_speech(void *opaque,size_t turn,const char *wire,MdSpeechResult *out)
{
    const SessionSpeech *call=opaque;
    const MdSession *s=call->session;
    MdJson response, archived;
    if (!md_json_parse(&response,wire,strlen(wire))) return MD_SPEECH_ERROR;
    int body=md_json_get(&response,0,"本体");
    const char *source_locale=text_field(&response,md_json_get(&response,body,"表示制約"),"言語");
    if (source_locale && strcmp(source_locale,"ja") && strcmp(source_locale,"en")) source_locale=NULL;
    bool english=source_locale ? !strcmp(source_locale,"en") : s->english;
    int value=-1;
    if (call->historical) {
        if (!md_json_parse(&archived,call->historical,strlen(call->historical))) return MD_SPEECH_ERROR;
        if (!s->replay_output) {
            const char *reason=text_field(&archived,md_json_get(&archived,0,"本体"),"理由");
            if (reason && !strcmp(reason,"SPEECH_OUTPUT_UNAVAILABLE")) return MD_SPEECH_UNAVAILABLE;
            if (reason && !strcmp(reason,"SPEECH_OUTPUT_LIMIT")) return MD_SPEECH_LIMIT;
            if (reason && !strcmp(reason,"SPEECH_SOURCE_CHANGED")) return MD_SPEECH_CHANGED;
            return MD_SPEECH_ERROR;
        }
        value=saved_speech_metadata(&archived);
        const char *locale=text_field(&archived,value,"言語");
        if (!locale || (strcmp(locale,"ja") && strcmp(locale,"en")) ||
            (source_locale && strcmp(locale,source_locale))) return MD_SPEECH_ERROR;
        english=!strcmp(locale,"en");
    }
    char *text=render_parsed_answer(s,wire,turn,&response,english,false,false);
    if (!text) return MD_SPEECH_ERROR;
    out->english=english;
    MdSpeechStatus status=MD_SPEECH_ERROR;
    if (!md_speech_text_supported(text)) {
        status=MD_SPEECH_LIMIT;
    } else if (md_artifact_sha256(text,strlen(text),out->text_sha256)) {
        if (call->historical) status=restore_speech(call,&archived,value,out);
        else {
            MdStatus built=md_speech_wave(text,english,&out->wave,&out->size,out->voice);
            status=built==MD_OK ? MD_SPEECH_READY : built==MD_REJECTED ?
                   MD_SPEECH_UNAVAILABLE : MD_SPEECH_ERROR;
        }
    }
    free(text);
    return status;
}

static char *render_saved_answer(const MdSession *s,const char *wire,size_t turn,bool history)
{
    MdJson decision;
    if (!wire || !md_json_parse(&decision,wire,strlen(wire))) return NULL;
    return render_parsed_answer(s,wire,turn,&decision,s->english,true,history);
}

typedef struct {
    const char *label, *source;
    const MdDocumentProjection *projection;
    const unsigned *confidence;
} DocumentInput;

static int request_operation(const MdJson *request)
{
    return md_json_get(request,md_json_get(request,0,"本体"),"操作");
}

static int compound_parts(const MdJson *request)
{
    int op=request_operation(request);
    const char *name=text_field(request,op,"演算");
    int parts=name && !strcmp(name,"複合") ? md_json_get(request,op,"部分") : -1;
    return parts>=0 && request->nodes[parts].kind==MD_JSON_ARRAY ? parts : -1;
}

static size_t compound_source_count(const char *wire)
{
    MdJson request;
    if (!md_json_parse(&request,wire,strlen(wire))) return 0;
    int parts=compound_parts(&request);
    if (parts<0) return 0;
    size_t count=0;
    for (int item=request.nodes[parts].child;item>=0;item=request.nodes[item].next) {
        MdWebQuery query;
        if (md_web_query_read(&request,md_json_get(&request,item,"操作"),&query) &&
            query.mode==MD_WEB_SOURCE && query.url) ++count;
    }
    return count;
}

typedef struct {
    MdJson request;
    int operations[MD_COMPOUND_LIMIT];
    size_t next, remaining;
    unsigned pending;
    bool serial, observed, terminal, unknown;
    MdCompoundWeb web;
} MdCompoundProgress;

/* Walk the sealed plan and its contiguous source turns. Each successful part
   is bound to that turn's verified receipt, irrespective of other documents. */
static bool compound_progress(const MdSession *s,size_t plan,size_t through,MdCompoundProgress *progress)
{
    if (!plan || through<plan || through>s->accepted_turns) return false;
    const MdCompoundFrame *pin=&s->web[plan-1u].compound;
    const MdRecorded *record=&s->records[plan-1u];
    if (pin->plan!=plan || pin->part || !record->request_wire || !record->wire ||
        !md_json_parse(&progress->request,record->request_wire,strlen(record->request_wire))) return false;
    MdJson judgment;
    if (!md_json_parse(&judgment,record->wire,strlen(record->wire))) return false;
    int request=compound_parts(&progress->request), parts=md_judgment_parts(&judgment,0);
    if (request<0 || parts<0) return false;
    int serial=md_json_get(&progress->request,request_operation(&progress->request),"連続取得");
    progress->serial=serial>=0 && progress->request.nodes[serial].kind==MD_JSON_TRUE;
    progress->web.plan_turn=plan;
    progress->remaining=pin->bytes;
    size_t next_turn=plan;
    int operation=progress->request.nodes[request].child;
    size_t slot=0;
    const MdWebAttempt *paused=NULL;
    for (int item=judgment.nodes[parts].child;item>=0;item=judgment.nodes[item].next) {
        if (operation<0 || slot==MD_COMPOUND_LIMIT) return false;
        int decision=md_json_get(&judgment,item,"判断");
        const char *reason=text_field(&judgment,md_json_get(&judgment,decision,"本体"),"理由");
        int op=md_json_get(&progress->request,operation,"操作");
        progress->operations[slot]=op;
        operation=progress->request.nodes[operation].next;
        ++slot;
        if (!reason || strcmp(reason,"WEB_SOURCE_REQUIRED")) {
            if (reason && !strcmp(reason,"WEB_DISCLOSURE_WITHHELD")) progress->terminal=true;
            continue;
        }
        MdCompoundSource *source=&progress->web.sources[slot-1u];
        unsigned part=1u<<(slot-1u);
        if (progress->serial && progress->terminal) {
            source->reason=progress->unknown ? "WEB_OUTCOME_UNKNOWN" : "WEB_CONTINUATION_SOURCE_FAILED";
            continue;
        }
        if (!progress->remaining || (progress->serial && paused)) {
            progress->pending|=part;
            source->reason=paused ? paused->compound_reason : "WEB_RESOURCE_LIMIT";
            if (paused) source->retry=paused->retry;
            continue;
        }
        if (next_turn==through) { progress->next=slot; break; }
        const MdWebAttempt *attempt=&s->web[next_turn++];
        if (attempt->compound.plan!=plan || attempt->compound.part!=slot ||
            attempt->compound.bytes!=pin->bytes || attempt->entity_bytes>progress->remaining)
            return false;
        progress->remaining-=attempt->entity_bytes;
        source->document=attempt->compound_document;
        source->reason=attempt->compound_reason;
        source->retry=attempt->retry;
        if (source->document) {
            progress->observed=true;
        } else if (!attempt->url && source->reason &&
                   (!strcmp(source->reason,"WEB_START_LIMIT") || !strcmp(source->reason,"WEB_RETRY_DEFERRED"))) {
            progress->pending|=part;
            if (progress->serial) paused=attempt;
        } else {
            progress->terminal=true;
            if (source->reason && !strcmp(source->reason,"WEB_OUTCOME_UNKNOWN"))
                progress->unknown=true;
        }
    }
    return next_turn==through;
}

static size_t first_pending_part(unsigned pending)
{
    for (size_t part=1; part<=MD_COMPOUND_LIMIT; ++part)
        if (pending&(1u<<(part-1u))) return part;
    return 0;
}

static bool previous_direct_plan(const MdSession *s,size_t end,MdWebNext *next,
                                 MdCompoundProgress *progress,
                                 char requested[MD_DOCUMENT_SOURCE_LIMIT+1])
{
    size_t plan=s->web[end-1u].compound.plan;
    if (!plan || plan>=end || s->web[end-1u].compound.part ||
        !compound_progress(s,plan,end-1u,progress) || progress->next) return false;
    int parts=compound_parts(&progress->request);
    for (int item=progress->request.nodes[parts].child; item>=0; item=progress->request.nodes[item].next) {
        int operation=md_json_get(&progress->request,item,"操作");
        const char *action=text_field(&progress->request,operation,"演算");
        MdWebQuery query;
        if (action && !strcmp(action,"公開送信保留")) continue;
        if (!md_web_query_read(&progress->request,operation,&query) || query.mode!=MD_WEB_SOURCE ||
            !query.url || query.next_direct) return true;
    }
    next->plan=end;
    if (progress->terminal) {
        next->reason=progress->unknown ? "WEB_OUTCOME_UNKNOWN" : "WEB_CONTINUATION_SOURCE_FAILED";
        return true;
    }
    if (!progress->observed) {
        next->reason="NO_PENDING_DIRECT_URL";
        return true;
    }
    unsigned pending=progress->pending;
    for (size_t prior=end; prior<s->accepted_turns; ++prior) {
        const MdWebAttempt *stage=&s->web[prior];
        size_t part=first_pending_part(pending);
        if (stage->next.plan!=end || stage->next.previous!=prior || stage->next.part!=part)
            return false;
        next->part=part;
        if (!stage->url) {
            if (stage->next.reason && !strcmp(stage->next.reason,"WEB_CONTINUATION_ALREADY_OBSERVED")) {
                next->reason=stage->next.reason;
                return true;
            }
            continue;
        }
        if (!stage->completed) {
            next->reason="WEB_OUTCOME_UNKNOWN";
            return true;
        }
        if (!part || s->records[prior].kind!=MD_SAVE_EVIDENCE || !s->records[prior].active) {
            next->reason="WEB_CONTINUATION_SOURCE_FAILED";
            return true;
        }
        pending&=~(1u<<(part-1u));
    }
    next->part=first_pending_part(pending);
    if (!next->part) {
        next->reason="NO_PENDING_DIRECT_URL";
        return true;
    }
    MdWebQuery query;
    if (!md_web_query_read(&progress->request,progress->operations[next->part-1u],&query) ||
        !query.url || strlen(query.url)>MD_DOCUMENT_SOURCE_LIMIT) return false;
    for (size_t i=plan; i<s->accepted_turns; ++i) {
        const MdWebAttempt *stage=&s->web[i];
        if (!stage->completed ||
            !((stage->compound.plan==plan && stage->compound.part) || stage->next.plan==end)) continue;
        bool matched=stage->host && route_seen(stage,query.url,stage->host);
        const char *grant=stage->route_hosts;
        for (size_t n=0;!matched && n<stage->route_host_count;++n) {
            matched=route_seen(stage,query.url,grant);
            grant+=strlen(grant)+1u;
        }
        if (matched) {
            next->reason="WEB_CONTINUATION_ALREADY_OBSERVED";
            return true;
        }
    }
    next->reason=NULL;
    memcpy(requested,query.url,strlen(query.url)+1u);
    return true;
}

static bool resolve_next_direct(const MdSession *s,const MdWebQuery *query,MdWebNext *next,
                                char requested[MD_DOCUMENT_SOURCE_LIMIT+1])
{
    next->reason="SOURCE_CONTEXT_INVALID";
    size_t last=s->accepted_turns;
    if (!last) return true;
    if (query->previous_id) {
        char judgment[MD_ID_LIMIT+1];
        if (!md_make_id(judgment,"judgment",last) || strcmp(judgment,query->previous_id)) return true;
    }
    const MdWebAttempt *previous=&s->web[last-1u];
    size_t end=previous->next.plan ? previous->next.plan :
        previous->compound.plan && previous->compound.plan<last && !previous->compound.part ? last : 0u;
    if (!end) return true;
    MdCompoundProgress *progress=calloc(1,sizeof *progress);
    if (!progress) return false;
    next->previous=last;
    bool valid=previous_direct_plan(s,end,next,progress,requested);
    free(progress);
    return valid;
}

static bool same_compound_operation(const MdJson *expected,int op,const char *wire)
{
    MdJson request;
    if (!md_json_parse(&request,wire,strlen(wire))) return false;
    int actual=request_operation(&request);
    if (op<0 || actual<0) return false;
    char left[MD_WIRE_CAP], right[MD_WIRE_CAP];
    MdWriter a={left,0,sizeof left,true}, b={right,0,sizeof right,true};
    md_write_json(&a,expected,op);
    md_write_json(&b,&request,actual);
    return a.ok && b.ok && !strcmp(left,right);
}

static bool compound_frame_write(MdInput *input,const MdCompoundFrame *frame)
{
    size_t len=strlen(input->origin);
    if (len<2u || strcmp(input->origin+len-2u,"}}")) return false;
    int size=snprintf(input->origin+len-2u,sizeof input->origin-len+2u,
                      ",\"複合取得\":{\"計画\":%zu,\"部分\":%zu,\"予算\":%zu}}}",
                      frame->plan,frame->part,frame->bytes);
    return size>0 && (size_t)size<sizeof input->origin-len+2u;
}

static bool prepare_compound_web(const MdSession *s,size_t turn,MdCompoundFrame *frame,
                                 MdInput *input,MdCompoundWeb *web)
{
    if (frame->plan==turn) {
        if (frame->part || !compound_source_count(input->request)) return false;
        web->plan_turn=turn;
        input->compound_web=web;
    } else {
        MdCompoundProgress progress={0};
        if (frame->bytes!=s->web[frame->plan-1u].compound.bytes ||
            !compound_progress(s,frame->plan,s->accepted_turns,&progress) || progress.next!=frame->part)
            return false;
        if (frame->part) {
            if (!same_compound_operation(&progress.request,progress.operations[frame->part-1u],input->request))
                return false;
        } else {
            MdJson origin;
            const MdJsonNode *text;
            bool structured;
            if (!read_origin(&origin,s->records[frame->plan-1u].origin_wire,&text,&structured) ||
                structured || text->text_len!=input->source_len ||
                memcmp(text->text,input->source,input->source_len)) return false;
            *web=progress.web;
            input->compound_web=web;
        }
    }
    return compound_frame_write(input,frame);
}

static void effect_base64(MdWriter *w,const MdReportView *report)
{
    static const char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const unsigned char *bytes=report->data;
    char chunk[4096];
    size_t used=0;
    for (size_t i=0;i<report->size && w->ok;i+=3u) {
        unsigned a=bytes[i], b=i+1u<report->size ? bytes[i+1u] : 0u;
        unsigned c=i+2u<report->size ? bytes[i+2u] : 0u;
        if (used+4u>=sizeof chunk) {
            chunk[used]='\0';
            md_write(w,chunk);
            used=0;
        }
        chunk[used++]=alphabet[a>>2];
        chunk[used++]=alphabet[((a&3u)<<4)|(b>>4)];
        chunk[used++]=i+1u<report->size ? alphabet[((b&15u)<<2)|(c>>6)] : '=';
        chunk[used++]=i+2u<report->size ? alphabet[c&63u] : '=';
    }
    if (used && w->ok) {
        chunk[used]='\0';
        md_write(w,chunk);
    }
}

static char *compound_effect_payload(const MdJson *j,const char *wire,
                                     const MdReportView reports[MD_COMPOUND_LIMIT],size_t *bytes)
{
    int body=md_json_get(j,0,"本体"), result=md_json_get(j,body,"成果");
    int parts=md_judgment_parts(j,0), id=md_json_get(j,0,"識別");
    if (parts<0 || result<0 || j->nodes[result].kind!=MD_JSON_OBJECT || id<0 ||
        j->nodes[id].kind!=MD_JSON_STRING || !wire || !reports || !bytes) return NULL;

    size_t encoded=0, slot=0, attached=0;
    for (int item=j->nodes[parts].child;item>=0;item=j->nodes[item].next,++slot) {
        if (slot>=MD_COMPOUND_LIMIT) return NULL;
        int leaf=md_json_get(j,item,"判断");
        int descriptor=md_decision_binary_descriptor(j,leaf);
        if (descriptor<0) {
            if (reports[slot].data || reports[slot].size) return NULL;
            continue;
        }
        size_t size=0;
        if (!reports[slot].data || !reports[slot].size ||
            !md_compound_report_size(j,leaf,&size) || size!=reports[slot].size) return NULL;
        size_t groups=size/3u+(size%3u!=0u);
        if (groups>(SIZE_MAX-encoded)/4u) return NULL;
        encoded+=groups*4u;
        ++attached;
    }
    if (slot<2u) return NULL;

    size_t source_bytes=strlen(wire), capacity;
    if (attached) {
        const size_t overhead=MD_RECORD_LIMIT+512u;
        if (source_bytes>(SIZE_MAX-overhead)/2u) return NULL;
        capacity=source_bytes*2u+overhead;
        if (encoded>SIZE_MAX-capacity) return NULL;
        capacity+=encoded;
    } else {
        if (source_bytes>SIZE_MAX-512u) return NULL;
        capacity=source_bytes+512u;
    }
    char *payload=malloc(capacity);
    if (!payload) return NULL;
    MdWriter w={payload,0,capacity,true};
    md_write(&w,"{\"判断ID\":");
    md_quote_n(&w,j->nodes[id].text,j->nodes[id].text_len);
    md_write(&w,",\"成果\":");
    md_write_json(&w,j,result);
    if (attached) {
        md_write(&w,",\"成果データ\":[");
        slot=0;
        for (int item=j->nodes[parts].child;item>=0;item=j->nodes[item].next,++slot) {
            int leaf=md_json_get(j,item,"判断");
            int descriptor=md_decision_binary_descriptor(j,leaf);
            if (descriptor<0) continue;
            if (w.len && w.buf[w.len-1u]!='[') md_write(&w,",");
            md_write(&w,"{\"部分ID\":");
            md_write_json(&w,j,md_json_get(j,item,"部分ID"));
            md_write(&w,",\"記録出力\":");
            md_write_json(&w,j,descriptor);
            md_write(&w,",\"Base64\":\"");
            effect_base64(&w,&reports[slot]);
            md_write(&w,"\"}");
        }
        md_write(&w,"]");
    }
    md_write(&w,"}\n");
    if (!w.ok) {
        free(payload);
        return NULL;
    }
    *bytes=w.len;
    return payload;
}

static const char *latest_context_judgment(const MdSession *s)
{
    if (!s) return NULL;
    for (size_t i=s->accepted_turns;i;i--) {
        const MdRecorded *record=&s->records[i-1u];
        if (record->topic_break) return NULL;
        if (record->kind==MD_SAVE_JUDGMENT && record->active && !record->cancelled &&
            !record->replacement_turn && record->id[0]) return record->id;
    }
    return NULL;
}

static bool latest_context_reference(const MdSession *s, MdInputContext *context)
{
    if (!s || !context) return false;
    for (size_t i=s->accepted_turns;i;i--) {
        const MdRecorded *record=&s->records[i-1u];
        if (record->topic_break) break;
        if (!context->condition_id && record->kind==MD_SAVE_CONDITION && record->active &&
            !record->cancelled && !record->replacement_turn && record->id[0])
            context->condition_id=record->id;
        if ((record->kind==MD_SAVE_JUDGMENT || record->kind==MD_SAVE_EVIDENCE) &&
            record->active && !record->cancelled && !record->replacement_turn &&
            record->id[0] && md_record_wire(record) && !context->id) {
            context->id=record->id;
            context->kind=record->kind==MD_SAVE_EVIDENCE ?
                          MD_INPUT_CONTEXT_EVIDENCE : MD_INPUT_CONTEXT_JUDGMENT;
        }
        if (context->condition_id && context->id) break;
    }
    return context->condition_id || context->id;
}

static MdStatus session_step_inner(MdSession *s, const char *text, size_t n, bool structured,
                             const char *replay_decision, MdInputGrammar grammar,
                             const DocumentInput *document, bool compact_replay, MdResult *out) {
    if (!out) return MD_ERROR;
    *out = (MdResult){0};
    if (!s) return MD_ERROR;
    const MdInputProfile profile=md_input_profile(grammar);
    bool pdf=s->attachment_kind==MD_ATTACHMENT_PDF;
    if ((s->attachment.data && (!document || structured || pdf!=(document->projection!=NULL))) ||
        (document && document->projection && document->projection->external_text_bytes && !pdf) ||
        (document && !pdf && attachment_manifest(text,n)!=(s->attachment.data!=NULL))) return MD_REJECTED;
    if (s->journal && s->pending && !s->submitting && !stop_admission(s,INPUT_UNKNOWN)) return MD_ERROR;
    if (s->accepted_turns >= MD_MAX_TURNS)
        return line_error(out,s->english ? "Session record limit reached." :
                          "会話の記録上限に達しました。",MD_REJECTED);

    size_t turn = s->accepted_turns + 1;
    MdInput input={0};
    MdStatus st;
    if (s->purpose_utterance) {
        char oid[MD_ID_LIMIT+1];
        input.source=s->purpose_utterance;
        input.source_len=strlen(input.source);
        if (!structured || document || !input.source_len || input.source_len>MD_TEXT_LIMIT ||
            !md_purpose_request(input.source) || n>=sizeof input.request || !md_make_id(oid,"origin",turn))
            return MD_REJECTED;
        memcpy(input.request,text,n); input.request[n]='\0';
        MdWriter w={input.origin,0,sizeof input.origin,true};
        md_record_start(&w,"原文",oid,&s->scope);
        md_write(&w,"\"本体\":{"); field_string(&w,"主体",s->scope.actor);
        md_write(&w,",\"入力種別\":\"用途入力\","); field_string(&w,"原文",input.source);
        md_write(&w,",\"入力版\":\"" MD_INPUT_VERSION_C70_R4 "\"}}");
        st=w.ok?MD_OK:MD_REJECTED;
    } else {
        const char *locale=replay_decision ? s->replay_presentation_locale : s->english ? "en" : "ja";
        MdInputContext context={0};
        const MdInputContext *previous_context=NULL;
        if (!document && !structured) {
            if (profile.typed_context_source) {
                if (latest_context_reference(s,&context)) previous_context=&context;
            } else {
                const char *judgment=latest_context_judgment(s);
                if (judgment) {
                    context.id=judgment;
                    context.kind=MD_INPUT_CONTEXT_JUDGMENT;
                    previous_context=&context;
                }
            }
        }
        st=document ? md_input_prepare_document_with_confidence(&s->scope,turn,document->label,
                         document->source,text,n,document->projection,document->confidence,grammar,&input) :
                      md_input_prepare_version_with_context(&s->scope,turn,text,n,structured,grammar,locale,
                                                            previous_context,&input);
    }
    if (st==MD_OK && pdf && !seal_pdf_origin(&input,&s->attachment)) return MD_REJECTED;
    MdActorInput actor_input;
    unsigned actor_input_revision=md_input_has_session_feature(&profile,MD_INPUT_SESSION_ACTOR_INPUT_V85) ? 85u : 84u;
    if (st==MD_OK && s->actor_lease && !document && !structured &&
        md_input_has_session_feature(&profile,MD_INPUT_SESSION_ACTOR_MEMORY) &&
        md_surface_actor_input_versioned(text,n,actor_input_revision,&actor_input)) {
        if (!md_actor_exchange(s->actor_lease,turn,text,n,&actor_input,replay_decision!=NULL,s->actor_views[turn-1]) ||
            !actor_request(s,turn,n,&input)) return MD_REJECTED;
    } else if (s->actor_lease && !md_actor_turn_available(s->actor_lease,turn)) return MD_REJECTED;
    else if (st==MD_OK && !document && !structured && profile.discourse_reference_binding)
        st=md_core_bind_discourse(&s->scope,turn,s->records,&input);
    if (st==MD_OK && s->voice_origin && s->voice_turn==turn &&
        (document || structured || !voice_origin_write(&input,s->voice_origin))) return MD_REJECTED;
    input.knowledge = s->knowledge;
    if (st==MD_OK && !replay_decision &&
        (!s->wasm_grant_current || (s->purpose && !s->purpose_wasm_allowed))) {
        MdJson j;
        if (md_json_parse(&j,input.request,strlen(input.request)) &&
            executes_wasm(&j,md_json_get(&j,md_json_get(&j,0,"本体"),"操作")))
            return line_error(out,s->english ?
                "WASM execution needs a one-turn grant via /allow-exec or --allow-wasm-execution; the selected profile must also permit WASM." :
                "WASMの実行には今回の許可が必要です。次の発話前に/allow-execまたは--allow-wasm-executionを指定してください。用途選択中はWASM許可も必要です。",MD_REJECTED);
    }
    /* Old records also contribute their local declarations to future R8
       turns. Replaying a decision uses the historical disclosure outcome. */
    md_private_read(&s->protected_turn[turn-1u],(!structured && !document) ? text : "",
                    (!structured && !document) ? n : 0u);
    MdWebDisclosure disclosure={s->protected_turn,turn,replay_decision!=NULL,false};
    if (replay_decision) {
        MdJson historical;
        if (!md_json_parse(&historical,replay_decision,strlen(replay_decision))) return MD_REJECTED;
        const char *why=text_field(&historical,md_json_get(&historical,0,"本体"),"理由");
        disclosure.withheld=why && !strcmp(why,"WEB_DISCLOSURE_WITHHELD");
    }
    input.web_disclosure=&disclosure;
    bool compound_sources=md_input_has_session_feature(&profile,MD_INPUT_SESSION_COMPOUND_WEB_SOURCES) &&
                          !structured && !document;
    MdCompoundFrame frame=s->compound;
    MdCompoundWeb compound_web={0};
    if (frame.part && (st!=MD_OK ||
        !md_input_has_session_feature(&profile,MD_INPUT_SESSION_COMPOUND_WEB_SOURCES) || !structured || document ||
        !frame.plan || frame.plan>=turn || frame.part>MD_COMPOUND_LIMIT ||
        !prepare_compound_web(s,turn,&frame,&input,&compound_web))) return MD_REJECTED;
    if (st==MD_OK && (structured || profile.routed_web_retrieval || profile.topic_source_lookup) &&
        !protect_web_request(s,&input,&disclosure,compound_sources)) return MD_ERROR;
    if (st==MD_OK && compound_sources && !frame.plan && !replay_decision && s->journal) {
        size_t sources=compound_source_count(input.request);
        if (sources && turn+sources+1u<=MD_MAX_TURNS)
            frame=(MdCompoundFrame){turn,0,s->web_byte_limit ? s->web_byte_limit : MD_WEB_ENTITY_LIMIT};
    }
    if (frame.plan && !frame.part && (st!=MD_OK || !compound_sources ||
        !prepare_compound_web(s,turn,&frame,&input,&compound_web))) return MD_REJECTED;
    input.reference_time = NULL;
    char reference_time[21];
    if (st==MD_OK && !structured &&
        (profile.topic_source_lookup ||
         md_input_has_session_feature(&profile,MD_INPUT_SESSION_RELATIVE_NEWS_TIME))) {
        MdJson request_record;
        if (!md_json_parse(&request_record,input.request,strlen(input.request))) return MD_ERROR;
        if (source_reference_time_needed(&profile,&request_record)) {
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
    if (st == MD_OK && (structured ||
        md_input_has_session_feature(&profile,MD_INPUT_SESSION_EFFECT_ACCESS)) &&
        (replay_decision || s->effect_port)) {
        if (!inspect_access(s,replay_decision ? replay_decision : input.request,&access,&access_json,fresh))
            return replay_decision ? MD_REJECTED : MD_ERROR;
        if (access.id || access.replay_preflight) input.effect_access = &access;
    }
    MdWebAccess web_access = {0};
    char web_fresh[MD_ID_LIMIT+1], web_id[MD_ID_LIMIT+1], web_host[MD_WEB_HOST_LIMIT+1];
    char web_requested[MD_DOCUMENT_SOURCE_LIMIT+1];
    if (st == MD_OK && (structured || profile.routed_web_retrieval ||
                        md_input_has_session_feature(&profile,MD_INPUT_SESSION_WEB_ACCESS))) {
        if (!inspect_web_access(s,input.request,replay_decision,&disclosure,grammar,&web_access,
                                web_fresh,web_host,web_id,web_requested))
            return MD_REJECTED;
        inspect_invocation_web_outcome(s,&web_access);
    }
    if (st==MD_OK && s->web_gate_feedback!=MD_WEB_GATE_NONE)
        web_access.gate=s->web_gate_feedback;
    else if (st==MD_OK && !replay_decision)
        web_access.gate=session_web_gate(s);
    if (s->web_retry_feedback.turn) {
        web_access.deferred=true;
        web_access.retry=s->web_retry_feedback;
    }
    if (web_access.id || web_access.next.plan || web_access.next.reason ||
        web_access.outcome_complete || web_access.deferred || web_access.gate!=MD_WEB_GATE_NONE)
        input.web_access=&web_access;
    input.binary_output=&s->binary_output;
    SessionSpeech speech={s,replay_decision};
    const MdSpeechPort speech_port={&speech,render_speech,s->inherited_turns};
    if (md_input_has_session_feature(&profile,MD_INPUT_SESSION_SPEECH_OUTPUT))
        input.speech_port=&speech_port;
    input.choice_memo=s->choice_memo;
    if (st == MD_OK)
        st = md_core_step(&s->scope,turn,&input,s->records,result,&change);
    if (st == MD_REJECTED)
        return line_error(out,s->english ? "Invalid input, scope or reference. State unchanged." :
                          "入力・範囲・参照が不正です。会話状態は変わりません。",st);
    if (st != MD_OK) return st;
    MdJson judgment;
    if (!md_json_parse(&judgment,result,strlen(result))) return MD_ERROR;
    MdDocumentReport document_report;
    if (!md_document_report_resolve(&s->scope,s->records,s->accepted_turns,turn,&judgment,
                                    &s->binary_output,change.kind!=MD_KEEP_STATE,&document_report) ||
        (document_report.data && change.kind!=MD_SAVE_JUDGMENT && !change.track_judgment))
        return MD_ERROR;
    MdReportView part_reports[MD_COMPOUND_LIMIT]={0};
    bool compound=md_input_has_session_feature(&profile,MD_INPUT_SESSION_COMPOUND_RESULTS) &&
                  md_judgment_parts(&judgment,0)>=0;
    if (compound) {
        if (!md_compound_reports(&judgment,0,s->binary_output.data,
                                 s->binary_output.size,part_reports)) return MD_ERROR;
    } else if (s->binary_output.data && !document_report.data &&
               !decision_binary(&judgment,s->binary_output.data,s->binary_output.size)) {
        free(s->binary_output.data);
        s->binary_output=(MdBinaryOutput){0};
    }
    bool wave=decision_wave_output(&judgment);
    if (wave && !md_artifact_valid(MD_ARTIFACT_WAV,s->binary_output.data,s->binary_output.size)) return MD_ERROR;
    size_t output_limit=md_document_output_limit(&judgment,0,md_decision_binary_descriptor(&judgment,0));
    if (!compound && !wave && s->binary_output.size>MD_BINARY_OUTPUT_LIMIT &&
        (!md_input_has_session_feature(&profile,MD_INPUT_SESSION_LARGE_BINARY_RESULTS) ||
         s->binary_output.size>output_limit)) return MD_ERROR;
    if (!compound && !replay_binary_matches(s,wave)) return MD_ERROR;
    bool withdrawn=false;
    if(s->actor_lease && change.kind==MD_CANCEL_RECORD &&
       !md_actor_withdraw(s->actor_lease,turn,change.id,replay_decision!=NULL,&withdrawn))return MD_REJECTED;
    bool invalid[MD_MAX_TURNS] = {false};
    const char *deactivate = change.kind == MD_CANCEL_RECORD ? change.id :
                             change.replaces[0] ? change.replaces : NULL;
    if (deactivate && !dependency_invalidation(s,deactivate,invalid)) return MD_ERROR;
    if (!s->legacy_rechecks && (change.kind == MD_SAVE_EVIDENCE ||
        (md_input_has_session_feature(&profile,MD_INPUT_SESSION_CONDITION_RECHECKS) &&
         change.kind == MD_SAVE_CONDITION))) {
        if (!mark_related_judgments(s,turn,&change,&input,
                md_input_has_session_feature(&profile,MD_INPUT_SESSION_RELATED_JUDGMENT_RECHECKS),invalid) ||
            !dependency_invalidation(s,NULL,invalid)) return MD_ERROR;
    }
    bool refresh = change.kind == MD_REVISE_JUDGMENT;
    if (!s->legacy_rechecks)
        for (size_t i = 0; i < s->accepted_turns && !refresh; ++i) refresh = invalid[i];
    MdRecheckPlan recheck_plan = {0};
    bool converged = false;
    if ((md_input_has_session_feature(&profile,MD_INPUT_SESSION_CONVERGED_RECHECKS) || s->dependency_replay) &&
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
    if (compound && ((recheck_plan.effective[turn-1] &&
        (!finalize_compound_reports(&judgment,result,&s->binary_output,part_reports) ||
         !md_json_parse(&judgment,result,strlen(result)))) || !replay_binary_matches(s,false))) {
        release_rechecks(&recheck_plan);
        return MD_ERROR;
    }
    bool prepared = refresh && !converged && change.kind != MD_REVISE_JUDGMENT;
    MdDeltaStatus serialized = DELTA_INVALID;
    if (!prepared || plan_rechecks(s,turn,&change,&input,invalid,&recheck_plan))
        serialized = state_delta(s,turn,&change,&input,invalid,refresh,converged,
                                 &recheck_plan,false,delta);
    if (serialized == DELTA_CAPACITY && (converged || prepared) && !recheck_plan.has_effect &&
        change.effect == MD_EFFECT_NONE &&
        !change.fetch_web &&
        (md_input_has_session_feature(&profile,MD_INPUT_SESSION_COMPACT_RECHECKS) || compact_replay))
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
    char *web_url=NULL, *web_grant=NULL, *web_route=NULL;
    if (change.effect != MD_EFFECT_NONE) {
        effect = effect_record(s,access.id);
        if (change.effect == MD_EFFECT_LOOKUP) {
            if (!effect || strcmp(effect->boundary,access.boundary)) {
                release_rechecks(&recheck_plan);
                return MD_REJECTED;
            }
        } else {
            if (effect || s->effect_count >= MD_MAX_TURNS) {
                release_rechecks(&recheck_plan);
                return MD_ERROR;
            }
            if (change.effect_compound && change.effect_format==MD_ARTIFACT_JSONL) {
                new_payload=compound_effect_payload(&judgment,result,part_reports,&payload_bytes);
                if (!new_payload) {
                    release_rechecks(&recheck_plan);
                    return MD_ERROR;
                }
            } else {
                payload_bytes=change.effect_format==MD_ARTIFACT_TEXT && !change.effect_payload_ref ?
                              strlen(change.effect_payload) : change.effect_bytes;
                if (!(new_payload=malloc(payload_bytes+1u))) {
                    release_rechecks(&recheck_plan);
                    return MD_ERROR;
                }
                memcpy(new_payload,change.effect_payload_ref ?
                       change.effect_payload_ref : change.effect_payload,payload_bytes);
                new_payload[payload_bytes]='\0';
            }
            effect = &s->effects[s->effect_count];
            if(md_input_has_session_feature(&profile,MD_INPUT_SESSION_EFFECT_PREMISES) &&
               !bind_effect_premises(s,effect,result)) {
                free(new_payload);release_rechecks(&recheck_plan);return MD_ERROR;
            }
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
        web_route = pack_web_route(change.web);
    }
    MdResult formed = {0};
    if (!document_report.data && s->binary_output.data && decision_readable_report(&judgment)) {
        document_report.data=s->binary_output.data;
        document_report.size=s->binary_output.size;
    }
    formed.text = md_output_render_with_report(result,s->english,document_report.data,document_report.size,
                                                part_reports);
    formed.wire = md_copy(result);
    formed.input_wire = md_copy(input.request);
    formed.origin_wire = md_copy(input.origin);
    formed.state_wire = md_copy(delta);
    bool store_judgment = change.kind == MD_SAVE_JUDGMENT || change.track_judgment;
    bool retain_observation = !store_judgment && change.observation_end > change.observation_begin;
    bool store_wire = store_judgment || change.kind == MD_SAVE_CONDITION || change.kind == MD_SAVE_EVIDENCE;
    int response_body=md_json_get(&judgment,0,"本体");
    const char *response_state=text_field(&judgment,response_body,"状態");
    bool presented=response_state && !strcmp(response_state,"応答");
    char *next = store_wire ? md_copy(store_judgment ? result : input.request) : NULL;
    char *presented_copy=presented && !store_judgment ? md_copy(result) : NULL;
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
        (presented && !store_judgment && !presented_copy) ||
        ((store_judgment || retain_observation) && (!retain.origin || !saved_id[0])) ||
        (store_judgment && !retain.request) ||
        (change.fetch_web && (!web_url || !web_grant || (change.web->route_limit && !web_route)))) {
        md_result_release(&formed);
        free(next);
        free(presented_copy);
        free(retain.origin);
        free(retain.request);
        free(new_payload);
        free(web_url);
        free(web_grant);
        free(web_route);
        release_rechecks(&recheck_plan);
        return MD_ERROR;
    }

    bool actor_transaction=input.actor_view || withdrawn;
    MdJournalBlob payload=s->attachment;
    if (s->binary_output.data && s->binary_output.size)
        payload=(MdJournalBlob){.data=s->binary_output.data,.size=s->binary_output.size,
                                .kind=wave ? MD_JOURNAL_BLOB_WAV : MD_JOURNAL_BLOB_GENERIC};
    if (s->journal && ((actor_transaction && !md_actor_prepare(s->actor_lease,input.origin,input.request,result,delta)) ||
        !(payload.data ?
          md_journal_append_blob(s->journal,input.origin,input.request,result,delta,&payload) :
          md_journal_append(s->journal,input.origin,input.request,result,delta)) ||
        (actor_transaction && !md_actor_publish(s->actor_lease)))) {
        md_result_release(&formed);
        free(next);
        free(presented_copy);
        free(retain.origin);
        free(retain.request);
        free(new_payload);
        free(web_url);
        free(web_grant);
        free(web_route);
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
        r->binary = s->attachment.data;
        r->binary_size = s->attachment.size;
        r->attachment_kind = s->attachment_kind;
        if (s->binary_output.data) {
            r->binary=s->binary_output.data;
            r->binary_size=s->binary_output.size;
            s->binary_output=(MdBinaryOutput){0};
        }
    }
    if (presented)
        s->records[turn-1].presented_wire=store_judgment ? next : presented_copy;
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
    int body=md_json_get(&judgment,0,"本体");
    s->web[turn-1u].next=web_access.next;
    if (frame.plan) {
        MdWebAttempt *stage=&s->web[turn-1u];
        stage->compound=frame;
        if (frame.part) {
            const char *reason=text_field(&judgment,body,"理由");
            stage->compound_reason=reason && !strcmp(reason,"WEB_DISCLOSURE_WITHHELD") ? "WEB_DISCLOSURE_WITHHELD" :
                                   reason && !strcmp(reason,"WEB_NOT_ALLOWED") ? "WEB_NOT_ALLOWED" :
                                   reason && !strcmp(reason,"WEB_RETRY_DEFERRED") ? "WEB_RETRY_DEFERRED" :
                                   reason && !strcmp(reason,"WEB_START_LIMIT") ? "WEB_START_LIMIT" :
                                   "WEB_OUTCOME_UNKNOWN";
            if (web_access.deferred) stage->retry=web_access.retry;
            if (web_access.cached_document && reason && !strcmp(reason,"WEB_CACHED")) {
                stage->compound_reason="WEB_CACHED";
                stage->compound_document=web_access.cached_document;
            }
        }
    }
    const char *state=text_field(&judgment,body,"状態"), *adoption=text_field(&judgment,body,"採否");
    s->committed[turn-1]=state && !strcmp(state,"回答確定") && adoption && !strcmp(adoption,"採用");
    s->cancelled_head=state && !strcmp(state,"取消");
    *out = formed;
    if (change.fetch_web) {
        MdWebAttempt *attempt = &s->web[turn-1];
        memcpy(attempt->id,change.web->id,strlen(change.web->id)+1);
        attempt->url = web_url;
        attempt->host = web_grant;
        attempt->route_hosts=web_route;
        attempt->route_host_count=change.web->route_host_count;
        attempt->route_limit=change.web->route_limit;
        attempt->mode = change.web_mode;
        attempt->invocation = web_access.invocation;
        attempt->rich = change.web->rich;
        attempt->wait_evidence=change.web->wait_evidence;
        memcpy(attempt->candidate_published,web_access.candidate_published,
               sizeof(attempt->candidate_published));
        memcpy(attempt->candidate_listing_action,web_access.candidate_listing_action,
               sizeof(attempt->candidate_listing_action));
        attempt->candidate_number=web_access.candidate_number;
        attempt->metered = md_input_has_session_feature(&profile,MD_INPUT_SESSION_METERED_WEB);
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
        if (!replay_decision) {
            char *compound_text=change.effect_compound ? out->text : NULL;
            if (compound_text) out->text=NULL;
            MdStatus observed=observe_effect(s,effect,new_payload ? EFFECT_DISPATCHED : EFFECT_INSPECTED,out);
            if (compound_text && observed==MD_OK && out->text) {
                size_t before=strlen(compound_text), after=strlen(out->text);
                char *merged=malloc(before+after+2u);
                if (merged) {
                    memcpy(merged,compound_text,before);
                    merged[before]='\n';
                    memcpy(merged+before+1u,out->text,after+1u);
                    free(out->text);
                    out->text=merged;
                }
            }
            free(compound_text);
            return observed;
        }
    }
    return MD_OK;
}

static MdStatus session_step(MdSession *s,const char *text,size_t n,bool structured,const char *replay_decision,
                             MdInputGrammar grammar,const DocumentInput *document,
                             bool compact_replay,MdResult *out)
{
    bool acquire=s && s->actor_memory && !s->actor_lease;
    if(acquire && !(s->actor_lease=md_actor_lease(s->actor_memory))) return MD_ERROR;
    MdStatus st=session_step_inner(s,text,n,structured,replay_decision,grammar,document,compact_replay,out);
    if (s) {
        free(s->binary_output.data);
        s->binary_output=(MdBinaryOutput){0};
    }
    if(acquire){md_actor_release(s->actor_lease);s->actor_lease=NULL;}
    return st;
}

static bool start_session_request(MdWriter *w, const MdScope *scope, size_t turn,
                                  const char *purpose, const char *target)
{
    char qid[MD_ID_LIMIT+1], oid[MD_ID_LIMIT+1], pid[MD_ID_LIMIT+1];
    if (!md_make_id(qid,"request",turn) || !md_make_id(oid,"origin",turn) ||
        !md_make_id(pid,"process",turn)) return false;
    md_record_start(w,"要求",qid,scope);
    md_write(w,"\"依存\":[");
    emit_dependency(w,"原文",oid);
    md_write(w,"],\"本体\":{");
    field_string(w,"処理ID",pid);
    md_write(w,","); field_string(w,"原文参照",oid);
    md_write(w,","); field_string(w,"主語",scope->actor);
    md_write(w,","); field_string(w,"目的",purpose);
    md_write(w,","); field_string(w,"対象",target);
    md_write(w,",\"操作\":{");
    return w->ok;
}

static bool finish_session_request(MdWriter *w, size_t begin)
{
    char tail[128];
    int length=snprintf(tail,sizeof tail,"},\"条件参照\":[],\"制約\":{},\"原文位置\":{\"開始\":%zu,\"終了\":%zu}}}",
                        begin,w->len);
    if (length<=0 || (size_t)length>=sizeof tail) return false;
    md_write(w,tail);
    return w->ok;
}

MdStatus md_session_cancel(MdSession *s,const char *result_id,MdResult *out)
{
    if (!out) return MD_ERROR;
    *out=(MdResult){0};
    if (!s || !result_id || !md_identifier(result_id,strlen(result_id))) return MD_REJECTED;
    char wire[MD_WIRE_CAP];
    MdWriter w={wire,0,sizeof wire,true};
    if (!start_session_request(&w,&s->scope,s->accepted_turns+1u,"会話状態","記録")) return MD_ERROR;
    size_t begin=w.len;
    field_string(&w,"演算","取消");
    md_write(&w,",");
    field_string(&w,"対象ID",result_id);
    if (!finish_session_request(&w,begin)) return MD_ERROR;
    return md_session_step(s,wire,w.len,true,out);
}

static MdStatus finish_compound_sources(MdSession *s,const char *text,size_t n,bool structured,
                                        size_t plan,MdResult *out)
{
    size_t budget=s->web[plan-1u].compound.bytes;
    bool conclude_without_sources=false;
    for (;;) {
        MdCompoundProgress progress={0};
        if (!compound_progress(s,plan,s->accepted_turns,&progress)) return MD_ERROR;
        if (!progress.next) {
            conclude_without_sources=progress.serial && progress.terminal;
            break;
        }
        const MdJson *request=&progress.request;
        int operation=progress.operations[progress.next-1u];
        char wire[MD_WIRE_CAP];
        MdWriter writer={wire,0,sizeof wire,true};
        if (!start_session_request(&writer,&s->scope,s->accepted_turns+1u,"原典の取得","公開資料"))
            return MD_ERROR;
        size_t begin=writer.len;
        for (int field=request->nodes[operation].child;field>=0;field=request->nodes[field].next) {
            if (writer.len!=begin) md_write(&writer,",");
            md_quote_n(&writer,request->nodes[field].key,request->nodes[field].key_len);
            md_write(&writer,":");
            md_write_json(&writer,request,field);
        }
        if (!finish_session_request(&writer,begin)) return MD_ERROR;
        MdResult source={0};
        s->web_request_limit=progress.remaining;
        s->compound=(MdCompoundFrame){plan,progress.next,budget};
        MdStatus status=session_step(s,wire,writer.len,true,NULL,MD_INPUT_C70_R72,NULL,false,&source);
        s->compound=(MdCompoundFrame){0};
        s->web_request_limit=0;
        md_result_release(&source);
        if (status!=MD_OK) return status;
    }
    if (s->accepted_turns==plan && !conclude_without_sources) return MD_OK;
    MdResult composed={0};
    s->compound=(MdCompoundFrame){plan,0,budget};
    MdStatus status=session_step(s,text,n,structured,NULL,MD_INPUT_CURRENT,NULL,false,&composed);
    s->compound=(MdCompoundFrame){0};
    if (status==MD_OK) { md_result_release(out); *out=composed; }
    else md_result_release(&composed);
    return status;
}

/* Build the next typed operation using the same request, judgment and receipt
 * path as a user-selected source. The listing identifies each candidate. */
static MdStatus acquire_public_source(MdSession *s, const char *feed, MdWebMode index_mode,
                                      const MdWebAttempt *listing, size_t ordinal, size_t *remaining,
                                      const MdRecorded **evidence,MdWebRetryReference *retry,
                                      MdWebGate *gate)
{
    if (evidence) *evidence=NULL;
    if (retry) *retry=(MdWebRetryReference){0};
    if (gate) *gate=MD_WEB_GATE_NONE;
    if (!web_remaining_ms(s)) {
        MdWebAccess prior={0};
        inspect_invocation_web_outcome(s,&prior);
        if (prior.outcome_complete && prior.outcome_status==MD_WEB_TIMEOUT) return MD_OK;
    }
    MdWebDisclosure consent={s->protected_turn,s->accepted_turns,false,false};
    const char *resource=listing && ordinal && ordinal<=listing->candidate_count ?
                         listing->candidates[ordinal-1u].url : feed;
    if (!md_private_allows(&consent,resource,true) ||
        (listing && ordinal && ordinal<=listing->candidate_count &&
         !md_private_allows(&consent,listing->candidates[ordinal-1u].label,false))) return MD_OK;
    size_t turn = s->accepted_turns+1u;
    char request[MD_WIRE_CAP];
    MdWriter w={request,0,sizeof request,true};
    if (!start_session_request(&w,&s->scope,turn,listing ? "原典の取得" : "原典候補の探索","公開資料"))
        return MD_ERROR;
    size_t begin = w.len;
    field_string(&w,"演算",listing ? "ウェブ取得" :
                 index_mode==MD_WEB_CATALOG ? "書誌候補探索" : "ウェブ候補探索");
    if (listing) {
        char number[16], freshness[16];
        int length = snprintf(number,sizeof number,"%zu",ordinal);
        int freshness_length = snprintf(freshness,sizeof freshness,"%u",
                                        MD_WEB_DEFAULT_FRESHNESS_SECONDS);
        if (length <= 0 || (size_t)length >= sizeof number || freshness_length <= 0 ||
            (size_t)freshness_length >= sizeof freshness) return MD_ERROR;
        md_write(&w,",\"既取得可\":true,\"鮮度秒\":");
        md_write_n(&w,freshness,(size_t)freshness_length);
        md_write(&w,",\"候補選択\":{");
        field_string(&w,"作用ID",listing->id);
        md_write(&w,",\"番号\":"); md_write(&w,number); md_write(&w,"}");
    } else {
        md_write(&w,","); field_string(&w,"URL",feed);
    }
    if (!finish_session_request(&w,begin)) return MD_ERROR;
    MdResult result = {0};
    s->web_request_limit = *remaining < MD_WEB_DOCUMENT_LIMIT ? *remaining : MD_WEB_DOCUMENT_LIMIT;
    MdStatus status = session_step(s,request,w.len,true,NULL,MD_INPUT_C70_R37,NULL,false,&result);
    s->web_request_limit = 0;
    if (s->accepted_turns == turn) {
        size_t used = s->web[turn-1u].entity_bytes;
        if (used > *remaining) status = MD_ERROR;
        else *remaining -= used;
    }
    if (status==MD_OK && evidence && ordinal && s->accepted_turns==turn) {
        const MdRecorded *current=&s->records[turn-1u];
        if (current->active && current->kind==MD_SAVE_EVIDENCE) *evidence=current;
        else if (result.wire) {
            MdJson saved;
            if (!md_json_parse(&saved,result.wire,strlen(result.wire))) status=MD_ERROR;
            else {
                int body=md_json_get(&saved,0,"本体");
                const char *reason=text_field(&saved,body,"理由");
                const char *found=text_field(&saved,md_json_get(&saved,body,"成果"),"識別");
                if (reason && !strcmp(reason,"WEB_CACHED") && found) {
                    for (size_t k=0;k<turn-1u;++k) {
                        const MdRecorded *existing=&s->records[k];
                        if (existing->active && existing->kind==MD_SAVE_EVIDENCE && !strcmp(existing->id,found)) {
                            *evidence=existing;
                            break;
                        }
                    }
                }
            }
        }
    }
    if (status==MD_OK && gate && result.wire) {
        MdJson decision;
        if (md_json_parse(&decision,result.wire,strlen(result.wire))) {
            int body=md_json_get(&decision,0,"本体");
            const char *reason=text_field(&decision,body,"理由");
            if (reason && !strcmp(reason,"WEB_NOT_ALLOWED")) *gate=MD_WEB_GATE_DENIED;
            else if (reason && !strcmp(reason,"WEB_DISCLOSURE_WITHHELD")) *gate=MD_WEB_GATE_DISCLOSURE_WITHHELD;
            else if (reason && (!strcmp(reason,"WEB_START_LIMIT") || !strcmp(reason,"WEB_RESOURCE_LIMIT")))
                *gate=MD_WEB_GATE_RESOURCE_LIMIT;
            else if (reason && !strcmp(reason,"WEB_RETRY_DEFERRED")) {
                *gate=MD_WEB_GATE_RETRY_DEFERRED;
                if (retry && !md_web_read_retry_reference(&decision,body,retry)) status=MD_ERROR;
                if (retry && status==MD_OK && !retry->turn) status=MD_ERROR;
            }
            else if (reason && !strcmp(reason,"WEB_SELECTION_UNAVAILABLE")) *gate=MD_WEB_GATE_NO_SELECTION;
        }
    }
    md_result_release(&result);
    return status;
}

static bool news_window(const MdResult *result, int64_t *day, char clock[21])
{
    MdJson j;
    if (!result->wire || !md_json_parse(&j,result->wire,strlen(result->wire))) return false;
    int body = md_json_get(&j,0,"本体");
    const char *next = text_field(&j,body,"次操作");
    int plan = md_json_get(&j,body,"取得計画");
    const char *kind = text_field(&j,plan,"種別");
    if (!next || strcmp(next,"外部取得") || plan < 0 || j.nodes[plan].kind != MD_JSON_OBJECT ||
        !kind || strcmp(kind,"ニュース記事一覧")) return false;
    const char *period = text_field(&j,plan,"対象日");
    if (!period) return false;
    const char *stamp = text_field(&j,body,"日時基準");
    int64_t now = 0;
    bool has_clock = md_web_stamp_valid(stamp) && md_web_publication_time(stamp,&now);
    if (has_clock) memcpy(clock,stamp,21);
    else if (!md_web_clock(clock)) return false;
    if (!strcmp(period,"当日") || !strcmp(period,"前日")) {
        if (!has_clock) return false;
        *day = (now+32400)/86400 - (!strcmp(period,"前日") ? 1 : 0);
        return true;
    }
    return md_web_japan_day(period,day);
}

typedef struct {
    const MdWebAttempt *listing;
    char source[MD_WEB_URL_LIMIT+1];
    size_t ordinal[MD_WEB_CANDIDATE_LIMIT], count;
} NewsReview;

/* Only a dated, active article from this listing covers its publisher.
   A failed or pending source remains eligible on a later request. */
static bool covered_listing(const MdSession *s, const MdWebAttempt *listing, int64_t day) {
    for (size_t i = s->accepted_turns; i; --i) {
        const MdWebAttempt *article = &s->web[i-1u];
        int64_t published;
        if (!s->records[i-1u].active || article->mode != MD_WEB_SOURCE || !article->url ||
            (!md_web_publication_time(article->published,&published) &&
             !md_web_publication_time(article->candidate_published,&published)) ||
            (published+32400)/86400 != day) continue;
        for (size_t j = 0; j < listing->candidate_count; ++j)
            if (md_web_same_resource(article->url,listing->candidates[j].url,listing->host)) return true;
    }
    return false;
}

static const MdWebAttempt *latest_listing(const MdSession *s, const char *feed, const char *host) {
    for (size_t i = s->accepted_turns; i; --i) {
        const MdWebAttempt *item = &s->web[i-1u];
        if (s->records[i-1u].topic_break) break;
        if (item->url && item->mode != MD_WEB_SOURCE && md_web_same_resource(item->url,feed,host))
            return item;
    }
    return NULL;
}

static void order_news_candidates(NewsReview *review, int64_t day) {
    const MdWebAttempt *listing = review->listing;
    for (unsigned pass = 0; pass < 2u; ++pass) {
        for (size_t i = 0; i < listing->candidate_count; ++i) {
            if (listing->candidates[i].feed) continue;
            int64_t offered;
            bool dated = md_web_feed_time(listing->candidates[i].published,&offered);
            if ((pass == 0u) == dated && (!dated || (offered+32400)/86400 == day))
                review->ordinal[review->count++] = i+1u;
        }
    }
}

static size_t first_feed_candidate(const MdWebAttempt *listing) {
    for (size_t i=0; i<listing->candidate_count; ++i)
        if (listing->candidates[i].feed) return i+1u;
    return 0;
}

static MdStatus fetch_catalog_article(MdSession *s,const char *title,MdWebCatalog catalog,
                                     const char *clock,size_t *remaining,
                                      const MdRecorded **evidence,bool *redirect_deferred,
                                      MdWebRetryReference *retry,
                                      MdWebGate *gate)
{
    if (evidence) *evidence=NULL;
    if (redirect_deferred) *redirect_deferred=false;
    if (retry) *retry=(MdWebRetryReference){0};
    if (gate) *gate=MD_WEB_GATE_NONE;
    if (!s || !title || !clock || !remaining || !md_web_stamp_valid(clock)) return MD_ERROR;
    if (!s->journal) {
        if (gate) *gate=MD_WEB_GATE_STORAGE_UNAVAILABLE;
        return MD_OK;
    }
    if (!s->web_host_count) {
        if (gate) *gate=MD_WEB_GATE_DENIED;
        return MD_OK;
    }
    if (!*remaining) {
        if (gate) *gate=MD_WEB_GATE_RESOURCE_LIMIT;
        return MD_OK;
    }

    char url[MD_WEB_URL_LIMIT+1];
    if (!md_web_catalog_request(catalog,title,strlen(title),url)) {
        if (gate) *gate=MD_WEB_GATE_NO_SELECTION;
        return MD_OK;
    }
    const char *host=granted_web_host(s,url);
    if (!host || !md_purpose_host(s->purpose,host)) {
        if (gate) *gate=MD_WEB_GATE_DENIED;
        return MD_OK;
    }

    const MdWebAttempt *listing=latest_listing(s,url,host);
    if (listing && !listing->completed) {
        if (gate) *gate=MD_WEB_GATE_NO_SELECTION;
        return MD_OK;
    }
    if (!listing || !listing->interpreted ||
        !md_web_fresh(listing->retrieved_at,clock,MD_WEB_DEFAULT_FRESHNESS_SECONDS)) {
        size_t index=s->accepted_turns;
        MdStatus status=acquire_public_source(s,url,MD_WEB_CATALOG,NULL,0,remaining,NULL,retry,gate);
        if (status!=MD_OK) return status;
        if (gate && *gate!=MD_WEB_GATE_NONE) return MD_OK;
        if (s->accepted_turns==index) {
            if (gate && *gate==MD_WEB_GATE_NONE) *gate=MD_WEB_GATE_NO_SELECTION;
            return MD_OK;
        }
        listing=&s->web[index];
    }
    if (listing->redirect_deferred) {
        if (redirect_deferred) *redirect_deferred=true;
        if (retry) *retry=listing->retry;
        if (gate) *gate=MD_WEB_GATE_RETRY_DEFERRED;
        if (!listing->retry.turn) return MD_ERROR;
        return MD_OK;
    }
    if (listing->candidate_limit || !*remaining) {
        if (gate) *gate=MD_WEB_GATE_RESOURCE_LIMIT;
        return MD_OK;
    }

    size_t selected=0;
    if (!md_web_catalog_select_unique_title(listing->candidates,listing->candidate_count,
                                            title,&selected)) {
        if (gate) *gate=MD_WEB_GATE_NO_SELECTION;
        return MD_OK;
    }
    return acquire_public_source(s,url,MD_WEB_CATALOG,listing,selected,remaining,evidence,retry,gate);
}

static MdStatus recheck_user_request_with_gate(MdSession *s,const char *text,size_t size,bool structured,
                                               MdInputGrammar grammar,MdWebGate gate,MdResult *out)
{
    MdWebGate previous=s->web_gate_feedback;
    s->web_gate_feedback=gate;
    MdResult answer={0};
    MdStatus status=session_step(s,text,size,structured,NULL,grammar,NULL,false,&answer);
    s->web_gate_feedback=previous;
    if (status==MD_OK) { md_result_release(out); *out=answer; }
    else md_result_release(&answer);
    return status;
}

static MdStatus recheck_user_request(MdSession *s,const char *text,size_t size,bool structured,
                                     MdInputGrammar grammar,MdResult *out)
{
    return recheck_user_request_with_gate(s,text,size,structured,grammar,MD_WEB_GATE_NONE,out);
}

static MdStatus recheck_user_request_with_retry(MdSession *s,const char *text,size_t size,bool structured,
                                                MdInputGrammar grammar,const MdWebRetryReference *retry,
                                                MdResult *out)
{
    if (!retry || !retry->turn) return MD_ERROR;
    MdWebRetryReference previous=s->web_retry_feedback;
    s->web_retry_feedback=*retry;
    MdStatus status=recheck_user_request(s,text,size,structured,grammar,out);
    s->web_retry_feedback=previous;
    return status;
}

/* A topic request can spend at most one catalog and one exact-title read.
   Authority is checked again by the regular port on both legs. */
static MdStatus fetch_topic_source(MdSession *s,const char *text,size_t n,bool structured,
                                  MdInputGrammar grammar,MdResult *out)
{
    MdJson decision;
    if (!out->wire || !md_json_parse(&decision,out->wire,strlen(out->wire))) return MD_ERROR;
    int body=md_json_get(&decision,0,"本体"), lookup=md_json_get(&decision,body,"出典照会");
    if (lookup<0) return MD_OK;
    const char *term=text_field(&decision,lookup,"検索語"), *lang=text_field(&decision,lookup,"言語");
    const char *kind=text_field(&decision,lookup,"種別");
    const char *clock=text_field(&decision,body,"日時基準");
    if (!term || !lang || !kind || (strcmp(kind,"定義") && strcmp(kind,"記事")) ||
        (strcmp(lang,"ja") && strcmp(lang,"en")) || !md_web_stamp_valid(clock)) return MD_ERROR;
    bool definition=!strcmp(kind,"定義");
    MdWebCatalog catalog=definition ?
        (!strcmp(lang,"ja") ? MD_CATALOG_DEFINITION_JA : MD_CATALOG_DEFINITION_EN) :
        (!strcmp(lang,"ja") ? MD_CATALOG_WIKIPEDIA_JA : MD_CATALOG_WIKIPEDIA_EN);
    if (!s->journal)
        return recheck_user_request_with_gate(s,text,n,structured,grammar,
                                              MD_WEB_GATE_STORAGE_UNAVAILABLE,out);
    if (s->accepted_turns+3u>MD_MAX_TURNS)
        return recheck_user_request_with_gate(s,text,n,structured,grammar,
                                              MD_WEB_GATE_RESOURCE_LIMIT,out);
    size_t remaining=s->web_byte_limit ? s->web_byte_limit : MD_WEB_ENTITY_LIMIT;
    size_t before=s->accepted_turns;
    MdWebRetryReference retry={0};
    MdWebGate gate=MD_WEB_GATE_NONE;
    MdStatus status=fetch_catalog_article(s,term,catalog,clock,&remaining,NULL,NULL,&retry,&gate);
    if (status!=MD_OK) return status;
    if (gate==MD_WEB_GATE_RETRY_DEFERRED && retry.turn)
        return recheck_user_request_with_retry(s,text,n,structured,grammar,&retry,out);
    if (gate!=MD_WEB_GATE_NONE)
        return recheck_user_request_with_gate(s,text,n,structured,grammar,gate,out);
    if (s->accepted_turns==before) return MD_OK;
    return recheck_user_request(s,text,n,structured,grammar,out);
}


static MdStatus recheck_research(MdSession *s, const char *prior, const char *evidence, MdResult *out)
{
    char request[MD_WIRE_CAP];
    MdWriter w={request,0,sizeof request,true};
    if (!start_session_request(&w,&s->scope,s->accepted_turns+1u,"専門処理","資料")) return MD_ERROR;
    size_t begin=w.len;
    field_string(&w,"演算","根拠選択再判断");
    md_write(&w,",\"参照\":{\"種別\":\"判断\",");
    field_string(&w,"識別",prior);
    md_write(&w,"},\"計算種別\":\"公開照会\",\"比較参照\":{\"種別\":\"資料\",");
    field_string(&w,"識別",evidence);
    md_write(&w,"}");
    if (!finish_session_request(&w,begin)) return MD_ERROR;
    return session_step(s,request,w.len,true,NULL,MD_INPUT_C70_R48,NULL,false,out);
}

/* The decision identifies which exact spans of the original input may be
 * searched. Each catalog is tried once for an eligible term in this turn. */
static MdStatus fetch_research_evidence(MdSession *s,const char *text,size_t size,bool structured,
                                        MdInputGrammar grammar,MdResult *out)
{
    if (!s->journal)
        return recheck_user_request_with_gate(s,text,size,structured,grammar,
                                              MD_WEB_GATE_STORAGE_UNAVAILABLE,out);
    if (!s->web_host_count)
        return recheck_user_request_with_gate(s,text,size,structured,grammar,
                                              MD_WEB_GATE_DENIED,out);
    static const MdWebCatalog catalogs[]={MD_CATALOG_DEFINITION_EN,MD_CATALOG_DEFINITION_JA};
    enum { CATALOG_COUNT=sizeof catalogs/sizeof *catalogs };
    struct {
        char title[MD_WIKI_TITLE_LIMIT+1u];
        size_t next_catalog;
    } attempts[MD_SCIENCE_EVIDENCE_LIMIT];
    size_t attempt_count=0;
    MdWebGate blocked=MD_WEB_GATE_NONE;
    MdWebRetryReference blocked_retry={0};
    size_t remaining=s->web_byte_limit ? s->web_byte_limit : MD_WEB_ENTITY_LIMIT;
    while (remaining && s->accepted_turns+3u<=MD_MAX_TURNS) {
        MdJson saved;
        if (!out->wire || !md_json_parse(&saved,out->wire,strlen(out->wire))) return MD_ERROR;
        int body=md_json_get(&saved,0,"本体");
        const char *next=text_field(&saved,body,"次操作");
        if (!next || strcmp(next,"外部取得")) break;
        int study=md_json_get(&saved,body,"選択問題");
        int choices=md_json_get(&saved,study,"候補");
        int carried=md_json_get(&saved,study,"追加資料");
        const char *prior=text_field(&saved,0,"識別");
        if (choices<0 || carried<0 || !prior || !md_identifier(prior,strlen(prior)) ||
            saved.nodes[choices].kind!=MD_JSON_ARRAY || saved.nodes[carried].kind!=MD_JSON_ARRAY)
            return MD_ERROR;

        size_t planned=attempt_count;
        bool found_plan=false;
        char title[MD_WIKI_TITLE_LIMIT+1u];
        for (int candidate=saved.nodes[choices].child;candidate>=0;candidate=saved.nodes[candidate].next) {
            int span=md_json_get(&saved,candidate,"探索位置");
            if (span<0) continue;
            unsigned begin,end;
            if (saved.nodes[span].kind!=MD_JSON_OBJECT ||
                !admission_number(&saved,span,"開始",&begin) || !admission_number(&saved,span,"終了",&end) ||
                begin>=end || end>size || end-begin>MD_WIKI_TITLE_LIMIT ||
                !md_utf8_valid(text+begin,end-begin)) return MD_ERROR;
            memcpy(title,text+begin,end-begin);
            title[end-begin]='\0';
            planned=0;
            while (planned<attempt_count && !md_web_title_equal(title,attempts[planned].title))
                ++planned;
            if (planned==attempt_count) {
                if (attempt_count==MD_SCIENCE_EVIDENCE_LIMIT) return MD_ERROR;
                memcpy(attempts[attempt_count].title,title,end-begin+1u);
                attempts[attempt_count++].next_catalog=0;
            }
            if (attempts[planned].next_catalog<CATALOG_COUNT) {
                found_plan=true;
                break;
            }
        }
        if (!found_plan) {
            if (blocked==MD_WEB_GATE_NONE) blocked=MD_WEB_GATE_NO_SELECTION;
            break;
        }
        const char *anchor=attempts[planned].title;
        MdWebCatalog catalog=catalogs[attempts[planned].next_catalog++];
        MdWebDisclosure consent={s->protected_turn,s->accepted_turns,false,false};
        if (!md_private_allows(&consent,anchor,false)) {
            blocked=MD_WEB_GATE_DISCLOSURE_WITHHELD;
            continue;
        }
        char clock[21];
        if (!md_web_clock(clock)) return MD_ERROR;
        const MdRecorded *record=NULL;
        bool redirect_deferred=false;
        MdWebRetryReference retry={0};
        MdWebGate gate=MD_WEB_GATE_NONE;
        size_t attempt_turn=s->accepted_turns;
        MdStatus status=fetch_catalog_article(s,anchor,catalog,clock,&remaining,
                                              &record,&redirect_deferred,&retry,&gate);
        if (status!=MD_OK) return status;
        if (gate!=MD_WEB_GATE_NONE) {
            if (gate==MD_WEB_GATE_RESOURCE_LIMIT) {
                blocked=gate;
                blocked_retry=(MdWebRetryReference){0};
                break;
            }
            if (gate==MD_WEB_GATE_RETRY_DEFERRED) {
                if (blocked!=MD_WEB_GATE_RETRY_DEFERRED) {
                    blocked=gate;
                    blocked_retry=retry;
                }
                continue;
            }
            if (blocked==MD_WEB_GATE_NONE) blocked=gate;
            continue;
        }
        if (s->accepted_turns>attempt_turn && (redirect_deferred || !record)) {
            status=recheck_user_request(s,text,size,structured,grammar,out);
            if (status!=MD_OK) return status;
        }
        if (redirect_deferred) break;
        if (!record) continue;

        bool duplicate=false;
        for (int i=saved.nodes[carried].child;i>=0;i=saved.nodes[i].next) {
            if (saved.nodes[i].kind!=MD_JSON_STRING) return MD_ERROR;
            if (!strcmp(saved.nodes[i].text,record->id)) { duplicate=true; break; }
        }
        if (duplicate) continue;
        MdResult reassessed={0};
        status=recheck_research(s,prior,record->id,&reassessed);
        if (status!=MD_OK) { md_result_release(&reassessed); return status; }
        md_result_release(out);
        *out=reassessed;
    }
    if (blocked==MD_WEB_GATE_NONE && !remaining) blocked=MD_WEB_GATE_RESOURCE_LIMIT;
    if (blocked==MD_WEB_GATE_NONE && s->accepted_turns+3u>MD_MAX_TURNS)
        blocked=MD_WEB_GATE_RESOURCE_LIMIT;
    if (blocked==MD_WEB_GATE_RETRY_DEFERRED && blocked_retry.turn)
        return recheck_user_request_with_retry(s,text,size,structured,grammar,&blocked_retry,out);
    if (blocked!=MD_WEB_GATE_NONE)
        return recheck_user_request_with_gate(s,text,size,structured,grammar,blocked,out);
    return MD_OK;
}

typedef enum {
    SESSION_EVIDENCE_NONE,
    SESSION_EVIDENCE_TOPIC,
    SESSION_EVIDENCE_RESEARCH,
    SESSION_EVIDENCE_NEWS
} SessionEvidenceRequest;

static SessionEvidenceRequest session_evidence_request(const MdResult *out)
{
    if (!out || !out->wire) return SESSION_EVIDENCE_NONE;
    MdJson decision;
    if (!md_json_parse(&decision,out->wire,strlen(out->wire))) return SESSION_EVIDENCE_NONE;
    int body=md_json_get(&decision,0,"本体");
    const char *next=text_field(&decision,body,"次操作");
    if (!next || strcmp(next,"外部取得")) return SESSION_EVIDENCE_NONE;
    int topic_source=md_json_get(&decision,body,"出典照会");
    int research=md_json_get(&decision,body,"選択問題");
    int retrieval=md_json_get(&decision,body,"取得計画");
    bool has_topic_source=topic_source>=0, has_research=research>=0, has_retrieval=retrieval>=0;
    if ((has_topic_source && decision.nodes[topic_source].kind!=MD_JSON_OBJECT) ||
        (has_research && decision.nodes[research].kind!=MD_JSON_OBJECT) ||
        (has_retrieval && decision.nodes[retrieval].kind!=MD_JSON_OBJECT) ||
        (unsigned)has_topic_source+(unsigned)has_research+(unsigned)has_retrieval!=1u)
        return SESSION_EVIDENCE_NONE;
    if (has_topic_source) return SESSION_EVIDENCE_TOPIC;
    if (has_research) return SESSION_EVIDENCE_RESEARCH;
    const char *kind=text_field(&decision,retrieval,"種別");
    const char *target=text_field(&decision,retrieval,"対象日");
    return kind && !strcmp(kind,"ニュース記事一覧") && target ? SESSION_EVIDENCE_NEWS : SESSION_EVIDENCE_NONE;
}

static MdStatus session_step_user(MdSession *s, const char *text, size_t n, bool structured, MdResult *out)
{
    size_t plan=s ? s->accepted_turns+1u : 0;
    MdInputGrammar grammar=MD_INPUT_CURRENT;
    MdStatus status = session_step(s,text,n,structured,NULL,grammar,NULL,false,out);
    if (status==MD_OK && s->web[plan-1u].compound.plan==plan) {
        status=finish_compound_sources(s,text,n,structured,plan,out);
        if (status==MD_OK) return status;
        md_result_release(out);
        return line_error(out,s->english ? "The compound result could not be completed. Check the recorded history." :
            "複合依頼の結果を確定できませんでした。記録した履歴を確認してください。",status);
    }
    SessionEvidenceRequest evidence_request=SESSION_EVIDENCE_NONE;
    if (status==MD_OK && out->wire) {
        evidence_request=session_evidence_request(out);
        if (evidence_request==SESSION_EVIDENCE_TOPIC && s->web_host_count)
            return fetch_topic_source(s,text,n,structured,grammar,out);
        if (evidence_request==SESSION_EVIDENCE_RESEARCH && s->web_host_count)
            return fetch_research_evidence(s,text,n,structured,grammar,out);
    }
    int64_t target_day;
    char clock[21];
    if (status != MD_OK || evidence_request!=SESSION_EVIDENCE_NEWS ||
        (!s->news_feed_count && !s->web_host_count) ||
        !news_window(out,&target_day,clock))
        return status;
    size_t remaining = s->web_byte_limit ? s->web_byte_limit : MD_WEB_ENTITY_LIMIT;
    NewsReview reviews[MD_WEB_GRANT_LIMIT] = {0};
    bool attempted=false;
    MdWebGate blocked=MD_WEB_GATE_NONE;
    MdWebRetryReference blocked_retry={0};
    size_t source_count=s->news_feed_count ? s->news_feed_count : s->web_host_count;
    for (size_t f = 0; f < source_count && remaining; ++f) {
        char root[MD_WEB_URL_LIMIT+1];
        const char *feed;
        if (s->news_feed_count) feed=s->news_feeds[f];
        else {
            int root_length=snprintf(root,sizeof root,"https://%s/",s->web_hosts[f]);
            if (root_length<=0 || (size_t)root_length>=sizeof root) continue;
            feed=root;
        }
        const char *host = granted_web_host(s,feed);
        if (!host || !md_purpose_host(s->purpose,host)) {
            blocked=MD_WEB_GATE_DENIED;
            continue;
        }
        memcpy(reviews[f].source,feed,strlen(feed)+1u);
        const MdWebAttempt *listing = latest_listing(s,feed,host);
        if (!listing || !listing->candidate_count ||
            !md_web_fresh(listing->retrieved_at,clock,MD_WEB_DEFAULT_FRESHNESS_SECONDS)) {
            if (s->accepted_turns+3u > MD_MAX_TURNS) {
                blocked=MD_WEB_GATE_RESOURCE_LIMIT;
                break;
            }
            size_t index = s->accepted_turns;
            MdWebRetryReference retry={0};
            MdWebGate gate=MD_WEB_GATE_NONE;
            status = acquire_public_source(s,feed,MD_WEB_DISCOVERY,NULL,0,&remaining,NULL,&retry,&gate);
            if (status != MD_OK) return status;
            if (gate!=MD_WEB_GATE_NONE) {
                blocked=gate;
                blocked_retry=gate==MD_WEB_GATE_RETRY_DEFERRED ? retry : (MdWebRetryReference){0};
            }
            if (s->accepted_turns>index) attempted=true;
            if (s->accepted_turns>index) listing = &s->web[index];
        }
        if (!listing) continue;
        size_t feed_ordinal=first_feed_candidate(listing);
        if (feed_ordinal) {
            const MdWebAttempt *page=listing;
            const char *feed_url=page->candidates[feed_ordinal-1u].url;
            const MdWebAttempt *feed_listing=latest_listing(s,feed_url,host);
            if (!feed_listing || !feed_listing->candidate_count ||
                !md_web_fresh(feed_listing->retrieved_at,clock,MD_WEB_DEFAULT_FRESHNESS_SECONDS)) {
                if (s->accepted_turns+3u<=MD_MAX_TURNS && remaining) {
                    size_t index=s->accepted_turns;
                    MdWebRetryReference retry={0};
                    MdWebGate gate=MD_WEB_GATE_NONE;
                    status=acquire_public_source(s,feed,MD_WEB_DISCOVERY,page,feed_ordinal,&remaining,NULL,&retry,&gate);
                    if (status!=MD_OK) return status;
                    if (gate!=MD_WEB_GATE_NONE) {
                        blocked=gate;
                        blocked_retry=gate==MD_WEB_GATE_RETRY_DEFERRED ? retry : (MdWebRetryReference){0};
                    }
                    if (s->accepted_turns>index) attempted=true;
                    if (s->accepted_turns>index) feed_listing=&s->web[index];
                } else blocked=MD_WEB_GATE_RESOURCE_LIMIT;
            }
            if (feed_listing && feed_listing->candidate_count) listing=feed_listing;
        }
        if (covered_listing(s,listing,target_day)) continue;
        reviews[f].listing = listing;
        order_news_candidates(&reviews[f],target_day);
    }
    /* Visit each publisher once per round so one large source cannot consume
       all evidence bytes before another publisher's first article. */
    for (size_t rank = 0; rank < 4u && remaining; ++rank) {
        for (size_t f = 0; f < source_count && remaining; ++f) {
            if (rank >= reviews[f].count) continue;
            if (s->accepted_turns+2u > MD_MAX_TURNS) {
                blocked=MD_WEB_GATE_RESOURCE_LIMIT;
                continue;
            }
            size_t index = s->accepted_turns;
            MdWebRetryReference retry={0};
            MdWebGate gate=MD_WEB_GATE_NONE;
            status = acquire_public_source(s,reviews[f].source,MD_WEB_DISCOVERY,
                                           reviews[f].listing,reviews[f].ordinal[rank],&remaining,NULL,&retry,&gate);
            if (status != MD_OK) return status;
            if (gate!=MD_WEB_GATE_NONE) {
                blocked=gate;
                blocked_retry=gate==MD_WEB_GATE_RETRY_DEFERRED ? retry : (MdWebRetryReference){0};
            }
            if (s->accepted_turns>index) {
                attempted=true;
                if (s->web[index].redirect_deferred) reviews[f].count=0;
            }
        }
    }
    if (blocked==MD_WEB_GATE_NONE && !remaining) blocked=MD_WEB_GATE_RESOURCE_LIMIT;
    if (!attempted && blocked==MD_WEB_GATE_NONE) blocked=MD_WEB_GATE_NO_SELECTION;
    if (blocked==MD_WEB_GATE_RETRY_DEFERRED && blocked_retry.turn)
        return recheck_user_request_with_retry(s,text,n,structured,MD_INPUT_CURRENT,&blocked_retry,out);
    return recheck_user_request_with_gate(s,text,n,structured,MD_INPUT_CURRENT,blocked,out);
}

static bool wasm_turn_enter(MdSession *s)
{
    bool previous=s->wasm_grant_current;
    s->wasm_grant_current=previous || s->wasm_grant_pending;
    s->wasm_grant_pending=false;
    return previous;
}

static void wasm_turn_leave(MdSession *s,bool previous)
{
    s->wasm_grant_current=previous;
}

MdStatus md_session_step(MdSession *s,const char *text,size_t n,bool structured,MdResult *out)
{
    if (!s) return session_step_user(s,text,n,structured,out);
    int64_t previous_deadline=s->web_deadline_ms;
    if (!previous_deadline) {
        int64_t start=md_web_monotonic_ms();
        s->web_deadline_ms=start>=0 && start<=INT64_MAX-(int64_t)MD_WEB_TOTAL_MS ?
                           start+(int64_t)MD_WEB_TOTAL_MS : -1;
    }
    bool previous=wasm_turn_enter(s);
    struct MdChoiceMemo memo={0};
    s->choice_memo=&memo;
    s->invocation_turn=s->accepted_turns+1u;
    MdStatus status=session_step_user(s,text,n,structured,out);
    s->invocation_turn=0;
    s->choice_memo=NULL;
    free(memo.question);
    wasm_turn_leave(s,previous);
    s->web_deadline_ms=previous_deadline;
    return status;
}

MdStatus md_session_submit_voice(MdSession *s,const MdUtterance *utterance,MdResult *out)
{
    if (!out) return MD_ERROR;
    *out=(MdResult){0};
    if (!s || !utterance || s->voice_origin) return MD_ERROR;
    s->voice_origin=&utterance->origin;
    s->voice_turn=s->accepted_turns+1;
    MdStatus result=md_session_step(s,utterance->text,strlen(utterance->text),false,out);
    s->voice_origin=NULL;
    return result;
}

MdStatus md_session_submit_voice_keyed(MdSession *s,const MdUtterance *utterance,const char *input_id,
                                       unsigned input_version,size_t expected_turn,MdResult *out)
{
    if (!out) return MD_ERROR;
    *out=(MdResult){0};
    if (!s || !utterance || s->voice_origin || !utterance->text[0]) return MD_ERROR;
    s->voice_origin=&utterance->origin;
    s->voice_turn=s->accepted_turns+1u;
    MdStatus status=md_session_step_keyed(s,input_id,input_version,expected_turn,
        utterance->text,strlen(utterance->text),false,out);
    s->voice_origin=NULL;
    s->voice_turn=0;
    return status;
}

bool md_document_text_valid(const char *text,size_t bytes,bool multiline)
{
    if (!text || !md_utf8_valid(text,bytes)) return false;
    size_t start=md_document_content_start(text,bytes);
    if (start && (!multiline || bytes==start)) return false;
    for (size_t i=start;i<bytes;++i) {
        unsigned char ch=(unsigned char)text[i];
        if (ch<0x20 && !(multiline && (ch=='\t' || ch=='\r' || ch=='\n'))) return false;
        if (ch==0x7f || (ch==0xc2 && i+1u<bytes &&
                        (unsigned char)text[i+1u]>=0x80 && (unsigned char)text[i+1u]<=0x9f)) return false;
    }
    return true;
}

static MdInputGrammar plaintext_document_grammar(size_t bytes,bool csv)
{
    if (csv) return MD_INPUT_C70_R41;
    return bytes>MD_PLAINTEXT_DOCUMENT_LEGACY_LIMIT ? MD_INPUT_C70_R33 : MD_INPUT_C70_R17;
}

static size_t attachment_descriptor(const void *data,size_t bytes,MdAttachmentKind kind,bool csv,char out[192])
{
    char hash[65];
    if (!data || !bytes || kind==MD_ATTACHMENT_NONE) return 0;
    const char *format;
    if (kind==MD_ATTACHMENT_TEXT) {
        if (bytes<=MD_DOCUMENT_LIMIT || bytes>MD_PLAINTEXT_DOCUMENT_LIMIT ||
            !(csv ? md_document_csv_text(data,bytes) : md_document_text_valid(data,bytes,true))) return 0;
        format="TEXT";
    } else {
        if (bytes>MD_BINARY_DOCUMENT_LIMIT || (kind==MD_ATTACHMENT_WASM &&
            (bytes<8u || !md_artifact_valid(MD_ARTIFACT_WASM,data,8u)))) return 0;
        format=kind==MD_ATTACHMENT_WASM ? "WASM" : "BIN";
    }
    if (!md_artifact_sha256(data,bytes,hash)) return 0;
    int n=snprintf(out,192,"{\"保管\":\"添付資材.v1\",\"形式\":\"%s\","
                   "\"バイト数\":%zu,\"SHA256\":\"%s\"}",format,bytes,hash);
    return n>0 && n<192 ? (size_t)n : 0;
}

static void *attachment_copy(const void *data,size_t bytes,MdAttachmentKind kind)
{
    bool text=kind==MD_ATTACHMENT_TEXT;
    char *copy=malloc(bytes+(text ? 1u : 0u));
    if (!copy) return NULL;
    memcpy(copy,data,bytes);
    if (text) copy[bytes]='\0';
    return copy;
}

static MdStatus submit_attachment(MdSession *s,const DocumentInput *document,
                                  const void *data,size_t bytes,MdAttachmentKind kind,
                                  const char *text,size_t length,MdInputGrammar grammar,MdResult *out)
{
    if (!s || !document->label || s->attachment.data) return MD_REJECTED;
    void *copy=attachment_copy(data,bytes,kind);
    if (!copy) return MD_ERROR;
    s->attachment=(MdJournalBlob){.data=copy,.size=bytes};
    s->attachment_kind=kind;
    size_t before=s->accepted_turns;
    MdStatus status=session_step(s,text,length,false,NULL,grammar,document,false,out);
    s->attachment=(MdJournalBlob){0};
    s->attachment_kind=MD_ATTACHMENT_NONE;
    if (s->accepted_turns==before || s->records[before].binary!=copy) free(copy);
    return status;
}

static MdStatus submit_attachment_manifest(MdSession *s,const DocumentInput *document,
                                           const void *data,size_t bytes,MdAttachmentKind kind,MdResult *out)
{
    if (!out) return MD_ERROR;
    *out=(MdResult){0};
    char wire[192];
    bool csv=kind==MD_ATTACHMENT_TEXT && md_document_csv_name(document->label);
    size_t length=attachment_descriptor(data,bytes,kind,csv,wire);
    if (!length) return MD_REJECTED;
    MdInputGrammar grammar=document->confidence ? MD_INPUT_C70_R43 :
                           kind==MD_ATTACHMENT_TEXT ? plaintext_document_grammar(bytes,csv) : MD_INPUT_C40_R2;
    return submit_attachment(s,document,data,bytes,kind,wire,length,grammar,out);
}

static MdStatus submit_document(MdSession *s,const DocumentInput *document,
                                 const char *text,size_t bytes,MdResult *out)
{
    if (!out) return MD_ERROR;
    *out=(MdResult){0};
    if (!s) return MD_ERROR;
    bool csv=md_document_csv_name(document->label);
    if (!document->label ||
        (document->confidence && (!document->source || !document->source[0] || csv ||
                                  *document->confidence>MD_DOCUMENT_CONFIDENCE_MAX))) return MD_REJECTED;
    if (bytes>MD_DOCUMENT_LIMIT)
        return submit_attachment_manifest(s,document,text,bytes,MD_ATTACHMENT_TEXT,out);
    MdInputGrammar grammar=document->confidence ? MD_INPUT_C70_R43 :
                           csv ? MD_INPUT_C70_R41 : MD_INPUT_C70_R17;
    return session_step(s,text,bytes,false,NULL,grammar,document,false,out);
}

MdStatus md_session_submit_document(MdSession *s,const char *label,const char *source,
                                    const char *text,size_t bytes,MdResult *out)
{
    const DocumentInput document={.label=label,.source=source};
    return submit_document(s,&document,text,bytes,out);
}

MdStatus md_session_submit_document_confidence(MdSession *s,const char *label,const char *source,
                                               const char *text,size_t bytes,unsigned confidence,MdResult *out)
{
    const DocumentInput document={.label=label,.source=source,.confidence=&confidence};
    return submit_document(s,&document,text,bytes,out);
}

MdStatus md_session_submit_binary(MdSession *s,const char *label,const char *source,
                                  const void *data,size_t bytes,bool wasm,MdResult *out)
{
    const DocumentInput document={.label=label,.source=source};
    return submit_attachment_manifest(s,&document,data,bytes,wasm ? MD_ATTACHMENT_WASM : MD_ATTACHMENT_BIN,out);
}

MdStatus md_session_submit_pdf(MdSession *s,const char *label,const char *source,
                               const void *data,size_t bytes,MdResult *out)
{
    if (!out) return MD_ERROR;
    *out=(MdResult){0};
    MdPdfBundle bundle;
    MdPdfPage page;
    if (!pdf_evidence_page(data,bytes,0,&bundle,&page)) return MD_REJECTED;
    const DocumentInput document={.label=label,.source=source,.projection=&page.projection};
    return submit_attachment(s,&document,data,bytes,MD_ATTACHMENT_PDF,page.bytes ? page.text : "",
                             page.bytes,MD_INPUT_C40_R2,out);
}

MdStatus md_session_submit_projected(MdSession *s, const char *label, const char *source,
                                     const char *text, size_t n, const MdDocumentProjection *projection,
                                     MdResult *out)
{
    if (!label || !projection) return MD_REJECTED;
    const DocumentInput document={.label=label,.source=source,.projection=projection};
    return session_step(s,text,n,false,NULL,MD_INPUT_C40_R2,&document,false,out);
}

/* Only contract headers change scope in the child's working view. Original
 * inputs, quoted user JSON, document contents and the journal stay intact. */
static bool mark_case_headers(const MdJson *j,int root,const MdScope *source,bool edits[MD_JSON_NODES])
{
    int scope=md_json_get(j,root,"範囲");
    const char *actor=text_field(j,scope,"主体"), *conversation=text_field(j,scope,"会話");
    if (!actor || strcmp(actor,source->actor) || !conversation || strcmp(conversation,source->conversation))
        return false;
    edits[md_json_get(j,scope,"会話")]=true;
    const char *kind=text_field(j,root,"種別");
    if (kind && !strcmp(kind,"判断")) {
        int result=md_json_get(j,md_json_get(j,root,"本体"),"成果");
        const char *type=text_field(j,result,"種別");
        if (type && !strcmp(type,"複合結果")) {
            int parts=md_json_get(j,result,"部分");
            if (parts<0 || j->nodes[parts].kind!=MD_JSON_ARRAY) return false;
            for (int i=j->nodes[parts].child;i>=0;i=j->nodes[i].next) {
                int child=md_json_get(j,i,"判断");
                if (child<0 || !mark_case_headers(j,child,source,edits)) return false;
            }
        }
    }
    return true;
}

static char *project_case(const char *wire,const MdScope *source,const char *target)
{
    MdJson j;
    MdJsonSpan spans[MD_JSON_NODES];
    bool edits[MD_JSON_NODES]={false};
    size_t n=strlen(wire);
    if (!md_json_parse_document(&j,wire,n,spans) || !mark_case_headers(&j,0,source,edits))
        return NULL;
    char buffer[MD_WIRE_CAP];
    size_t last=0, used=0;
    for (size_t i=0;i<j.count;++i) {
        if (!edits[i]) continue;
        size_t begin=spans[i].begin, end=spans[i].end;
        if (begin<last || end<begin || end>n || begin-last>=sizeof(buffer)-used) return NULL;
        memcpy(buffer+used,wire+last,begin-last);
        used+=begin-last;
        if (!md_json_quote(buffer,sizeof(buffer),&used,target,strlen(target))) return NULL;
        last=end;
    }
    if (n-last>=sizeof(buffer)-used) return NULL;
    memcpy(buffer+used,wire+last,n-last+1);
    return md_copy(buffer);
}

static bool replace_case_wire(const char **wire,const MdScope *source,const char *target)
{
    if (!*wire) return true;
    char *projected=project_case(*wire,source,target);
    if (!projected) return false;
    free((void *)*wire);
    *wire=projected;
    return true;
}

static const char *const admission_states[]={"受付済み","CASE_CHANGED_BEFORE_ADMISSION",
    "INPUT_RESULT_RECORDED","INPUT_REJECTED_BEFORE_EXECUTION","INPUT_OUTCOME_UNKNOWN"};

static bool external_id_valid(const char *id) {
    size_t n=id?strlen(id):0;
    if (!n || n>=sizeof(((MdAdmission *)0)->id) || !md_utf8_valid(id,n)) return false;
    for (size_t i=0;i<n;++i) if ((unsigned char)id[i]<32u || id[i]==127) return false;
    return true;
}

static bool positive_version(unsigned version) {return version && version<=2147483647u;}

static MdStatus unsealed_response(MdSession *s,MdResult *out) {
    md_result_release(out);
    return line_error(out,s->english?"The final outcome could not be sealed.":
                                     "最終結果を記録できませんでした。",MD_ERROR);
}

static bool valid_digest(const char *s) {
    return s && strlen(s)==64 && strspn(s,"0123456789abcdef")==64;
}

static MdAdmission *find_admission(MdSession *s,const char *id,unsigned version) {
    for (size_t i=0;i<s->admission_count;++i) {
        MdAdmission *entry=&s->admissions[i];
        if (entry->version==version && !strcmp(entry->id,id)) return entry;
    }
    return NULL;
}

static void clear_observed(MdSession *s) {
    while (s->observed_count) free(s->observed[--s->observed_count].wire);
}

static void forget_admissions(MdSession *s) {
    clear_observed(s);
    while (s->admission_count) free(s->admissions[--s->admission_count].response);
    s->pending=NULL;
}

static bool admission_wire(const MdScope *scope,const MdAdmission *entry,AdmissionState state,
                           size_t at,const char *response_digest,char wire[MD_WIRE_CAP]) {
    char numeric[128];
    int n=snprintf(numeric,sizeof numeric,"\"依頼版\":%u,\"開始ターン\":%zu,\"終点ターン\":%zu,",
                   entry->version,entry->first,at);
    if (n<0 || (size_t)n>=sizeof numeric) return false;
    MdWriter w={wire,0,MD_WIRE_CAP,true};
    md_record_start(&w,"入力受付",entry->id,scope);
    md_write(&w,"\"本体\":{");md_write(&w,numeric);
    field_string(&w,"入力SHA256",entry->digest);md_write(&w,",");
    field_string(&w,"形式",entry->structured?"構造入力":"自然文");md_write(&w,",");
    field_string(&w,"状態",admission_states[state]);
    if (response_digest) {md_write(&w,",");field_string(&w,"結果SHA256",response_digest);}
    md_write(&w,"}}");
    return w.ok;
}

static bool stop_admission(MdSession *s,AdmissionState state) {
    MdAdmission *entry=s->pending;
    if (!entry) return true;
    char wire[MD_WIRE_CAP];
    if (!admission_wire(&s->scope,entry,state,s->accepted_turns,NULL,wire) ||
        !md_journal_append_admission(s->journal,wire,false)) return false;
    entry->state=state;
    entry->last=s->accepted_turns;
    s->pending=NULL;
    clear_observed(s);
    return true;
}

static MdStatus stored_response(MdSession *s,MdAdmission *entry,MdResult *out) {
    if (entry->state==INPUT_FINISHED) {
        char origin[MD_WIRE_CAP],request[MD_WIRE_CAP],decision[MD_WIRE_CAP],delta[MD_WIRE_CAP];
        if (!md_journal_turn(s->journal,entry->response_turn,origin,request,decision,delta)) return MD_ERROR;
        out->origin_wire=md_copy(origin);out->input_wire=md_copy(request);
        out->wire=md_copy(decision);out->state_wire=md_copy(delta);
        if (entry->receipt) out->effect_wire=md_copy(entry->response);
        out->text=entry->receipt ? md_output_render(entry->response,s->english) :
                                    render_saved_answer(s,entry->response,entry->response_turn,false);
        if (!out->origin_wire || !out->input_wire || !out->state_wire || (entry->receipt && !out->effect_wire))
            return MD_ERROR;
    } else {
        char wire[MD_WIRE_CAP];
        AdmissionState state=entry->state==INPUT_ACTIVE?INPUT_UNKNOWN:entry->state;
        if (!admission_wire(&s->scope,entry,state,
                            entry->first,NULL,wire)) return MD_ERROR;
        out->wire=md_copy(wire);
        out->text=md_copy(state==INPUT_CONFLICT?
          (s->english?"Another request advanced this case. This input was held without execution.":
                      "会話の別入力が先に受理されたため、この依頼は実行せず保留しました。"):
          state==INPUT_DECLINED?
          (s->english?"The input was rejected before execution.":
                      "この依頼は実行前に拒否されました。"):
          (s->english?"This input was accepted and its final outcome is unknown.":
                      "この依頼は受理済みです。最終結果を確認できないため保留しています。"));
    }
    return out->wire && out->text ? MD_OK : MD_ERROR;
}

MdStatus md_session_lookup_input(MdSession *s,const char *id,unsigned version,MdResult *out) {
    if (!out) return MD_ERROR;
    *out=(MdResult){0};
    if (!s || (!s->journal && !s->legacy_state) || !external_id_valid(id) || !positive_version(version))
        return MD_REJECTED;
    MdAdmission *entry=s->journal?find_admission(s,id,version):NULL;
    if (entry) return stored_response(s,entry,out);
    if (s->legacy_state) {
        MdStatus legacy=md_legacy_state_lookup_input(s->legacy_state,id,version,out);
        if (legacy!=MD_REJECTED) return legacy;
    }
    out->text=md_copy("null");
    out->wire=md_copy("null");
    if (!out->text || !out->wire) {
        md_result_release(out);
        return MD_ERROR;
    }
    return MD_OK;
}

static bool keyed_input_digest(const MdSession *s,const char *input,size_t bytes,
                               const DocumentInput *document,const void *attachment_data,
                               size_t attachment_bytes,char digest[65])
{
    if (!document && !s->voice_origin) return md_artifact_sha256(input,bytes,digest);
    if (document) {
        if (s->voice_origin) return false;
        char binding[MD_RECORD_LIMIT+MD_DOCUMENT_LABEL_LIMIT+MD_DOCUMENT_SOURCE_LIMIT+4096];
        char projection[4096],attachment_digest[65];
        MdWriter writer={projection,0,sizeof projection,true};
        size_t at=0;
        if (bytes>MD_RECORD_LIMIT || bytes+1u>sizeof binding) return false;
        memcpy(binding+at,input,bytes);at+=bytes;binding[at++]=0;
        if (document->label) {
            size_t n=strlen(document->label);
            if (n>MD_DOCUMENT_LABEL_LIMIT || n+1u>sizeof binding-at) return false;
            memcpy(binding+at,document->label,n);at+=n;
        }
        binding[at++]=0;
        if (document->source) {
            size_t n=strlen(document->source);
            if (n>MD_DOCUMENT_SOURCE_LIMIT || n+1u>sizeof binding-at) return false;
            memcpy(binding+at,document->source,n);at+=n;
        }
        binding[at++]=0;
        if (document->projection) {
            md_document_projection_write(&writer,document->projection);
            if (!writer.ok || writer.len+1u>sizeof binding-at) return false;
            memcpy(binding+at,projection,writer.len);at+=writer.len;
        }
        binding[at++]=0;
        if (attachment_data && attachment_bytes) {
            if (!md_artifact_sha256(attachment_data,attachment_bytes,attachment_digest) ||
                sizeof attachment_digest>sizeof binding-at) return false;
            memcpy(binding+at,attachment_digest,sizeof attachment_digest);at+=sizeof attachment_digest;
        }
        return md_artifact_sha256(binding,at,digest);
    }
    char binding[MD_RECORD_LIMIT+192],frames[24];
    size_t at=0,model_size=sizeof MD_ASR_MODEL-1u;
    int count=snprintf(frames,sizeof frames,"%u",s->voice_origin->frames);
    const char *sha_end=memchr(s->voice_origin->sha256,'\0',sizeof s->voice_origin->sha256);
    if (count<=0 || (size_t)count>=sizeof frames || bytes>MD_RECORD_LIMIT ||
        bytes+1u+64u+1u+model_size+1u+(size_t)count>sizeof binding ||
        !sha_end || (size_t)(sha_end-s->voice_origin->sha256)!=64u ||
        !s->voice_origin->frames || s->voice_origin->frames>MD_ASR_MAX_FRAMES) return false;
    for (size_t i=0;i<64u;++i)
        if (!((s->voice_origin->sha256[i]>='0' && s->voice_origin->sha256[i]<='9') ||
              (s->voice_origin->sha256[i]>='a' && s->voice_origin->sha256[i]<='f'))) return false;
    memcpy(binding+at,input,bytes);at+=bytes;binding[at++]=0;
    memcpy(binding+at,s->voice_origin->sha256,64u);at+=64u;binding[at++]=0;
    memcpy(binding+at,MD_ASR_MODEL,model_size);at+=model_size;binding[at++]=0;
    memcpy(binding+at,frames,(size_t)count);at+=(size_t)count;
    return md_artifact_sha256(binding,at,digest);
}

static MdStatus session_step_keyed_document(MdSession *s,const char *id,unsigned version,size_t expected_turn,
                                             const char *input,size_t n,bool structured,
                                             MdInputGrammar grammar,const DocumentInput *document,
                                             const void *attachment_data,size_t attachment_bytes,
                                             MdResult *out) {
    if (!out) return MD_ERROR;
    *out=(MdResult){0};
    if (!s || !external_id_valid(id) || !positive_version(version) || !input ||
        !n || n>MD_RECORD_LIMIT || memchr(input,0,n) || !md_utf8_valid(input,n)) return MD_REJECTED;
    if (s->voice_origin && s->legacy_state) return MD_REJECTED;
    if (s->legacy_state) {
        bool found=false;
        bool matches=md_legacy_state_input_matches(s->legacy_state,id,version,input,n,structured,&found);
        if (found && document) return line_error(out,s->english?"The input ID already exists with different document content.":
                                                       "この入力IDは既存の文書内容と異なるため使用できません。",MD_REJECTED);
        if (found) return matches ? md_session_lookup_input(s,id,version,out) :
            line_error(out,s->english?"The input ID and version already bind different content.":
                                      "この入力IDと版には別の内容が登録されています。",MD_REJECTED);
    }
    if (!s->journal) return MD_REJECTED;
    char digest[65],wire[MD_WIRE_CAP];
    if (!keyed_input_digest(s,input,n,document,attachment_data,attachment_bytes,digest)) return MD_ERROR;
    MdAdmission *entry=find_admission(s,id,version);
    if (entry) {
        if (strcmp(entry->digest,digest) || entry->structured!=structured)
            return line_error(out,s->english?"The input ID and version already bind different content.":
                                          "この入力IDと版には別の内容が登録されています。",MD_REJECTED);
        return stored_response(s,entry,out);
    }
    if (s->admission_count==ADMISSION_LIMIT) return MD_REJECTED;
    if (!stop_admission(s,INPUT_UNKNOWN)) return MD_ERROR;
    bool conflict=s->writer_collision || (expected_turn!=MD_CURRENT_TURN && expected_turn!=s->accepted_turns);
    s->writer_collision=false;
    MdAdmission created={0};
    memcpy(created.id,id,strlen(id)+1); memcpy(created.digest,digest,65);
    created.version=version; created.first=created.last=s->accepted_turns;
    created.structured=structured; created.state=conflict?INPUT_CONFLICT:INPUT_ACTIVE;
    if (!admission_wire(&s->scope,&created,created.state,created.first,NULL,wire) ||
        !md_journal_append_admission(s->journal,wire,false)) return MD_ERROR;
    entry=&s->admissions[s->admission_count++];
    *entry=created;
    if (conflict) return stored_response(s,entry,out);
    s->pending=entry;
    s->submitting=true;
    MdStatus status=session_step(s,input,n,structured,NULL,grammar,document,false,out);
    s->submitting=false;
    if (status!=MD_OK) {
        AdmissionState terminal=status==MD_REJECTED && s->accepted_turns==entry->first?INPUT_DECLINED:INPUT_UNKNOWN;
        md_result_release(out);
        if (!stop_admission(s,terminal)) return MD_ERROR;
        return stored_response(s,entry,out);
    }
    const char *response=out->effect_wire?out->effect_wire:out->wire;
    MdJson origin;
    if (!out->origin_wire || !md_json_parse(&origin,out->origin_wire,strlen(out->origin_wire)))
        return unsealed_response(s,out);
    const char *origin_id=text_field(&origin,0,"識別");
    for (size_t i=entry->first+1;i<=s->accepted_turns && origin_id;++i) {
        char ref[MD_ID_LIMIT+1];
        if (md_make_id(ref,"origin",i) && !strcmp(ref,origin_id)) {entry->response_turn=i;break;}
    }
    entry->receipt=out->effect_wire!=NULL;
    char result_hash[65];
    if (!entry->response_turn || !response || !md_artifact_sha256(response,strlen(response),result_hash) ||
        !(entry->response=md_copy(response)) ||
        !admission_wire(&s->scope,entry,INPUT_FINISHED,s->accepted_turns,result_hash,wire) ||
        !md_journal_append_admission(s->journal,wire,true)) return unsealed_response(s,out);
    entry->state=INPUT_FINISHED;entry->last=s->accepted_turns;s->pending=NULL;
    return MD_OK;
}

MdStatus md_session_step_keyed(MdSession *s,const char *id,unsigned version,size_t expected_turn,
                               const char *input,size_t n,bool structured,MdResult *out)
{
    if (!s) return session_step_keyed_document(s,id,version,expected_turn,input,n,structured,
                                                MD_INPUT_C40_R2,NULL,NULL,0,out);
    bool previous=wasm_turn_enter(s);
    MdStatus status=session_step_keyed_document(s,id,version,expected_turn,input,n,structured,
                                                MD_INPUT_C40_R2,NULL,NULL,0,out);
    wasm_turn_leave(s,previous);
    return status;
}

static MdStatus session_step_keyed_attachment(MdSession *s,const char *id,unsigned version,size_t expected_turn,
                                               const char *input,size_t n,const DocumentInput *document,
                                               MdInputGrammar grammar,const void *data,size_t bytes,
                                               MdAttachmentKind kind,MdResult *out)
{
    if (!s || !document || !data || !bytes || s->attachment.data) return MD_REJECTED;
    void *copy=attachment_copy(data,bytes,kind);
    if (!copy) return MD_ERROR;
    s->attachment=(MdJournalBlob){.data=copy,.size=bytes};
    s->attachment_kind=kind;
    size_t before=s->accepted_turns;
    MdStatus status=session_step_keyed_document(s,id,version,expected_turn,input,n,false,grammar,
                                                 document,data,bytes,out);
    s->attachment=(MdJournalBlob){0};
    s->attachment_kind=MD_ATTACHMENT_NONE;
    if (s->accepted_turns==before || s->records[before].binary!=copy) free(copy);
    return status;
}

MdStatus md_session_submit_document_keyed(MdSession *s,const char *label,const char *source,
                                          const char *text,size_t bytes,const char *id,
                                          unsigned version,size_t expected_turn,MdResult *out)
{
    if (!out) return MD_ERROR;
    *out=(MdResult){0};
    if (!s || !label || !text || !bytes || bytes>MD_PLAINTEXT_DOCUMENT_LIMIT ||
        !md_document_text_valid(text,bytes,true)) return MD_REJECTED;
    const DocumentInput document={.label=label,.source=source};
    bool csv=md_document_csv_name(label);
    MdInputGrammar grammar=csv?MD_INPUT_C70_R41:plaintext_document_grammar(bytes,false);
    if (bytes<=MD_DOCUMENT_LIMIT)
        return session_step_keyed_document(s,id,version,expected_turn,text,bytes,false,grammar,
                                            &document,NULL,0,out);
    char wire[192];
    size_t n=attachment_descriptor(text,bytes,MD_ATTACHMENT_TEXT,csv,wire);
    if (!n) return MD_REJECTED;
    return session_step_keyed_attachment(s,id,version,expected_turn,wire,n,&document,grammar,
                                          text,bytes,MD_ATTACHMENT_TEXT,out);
}

MdStatus md_session_submit_projected_keyed(MdSession *s,const char *label,const char *source,
                                           const char *text,size_t bytes,const MdDocumentProjection *projection,
                                           const void *content,size_t content_bytes,const char *id,
                                           unsigned version,size_t expected_turn,MdResult *out)
{
    if (!out) return MD_ERROR;
    *out=(MdResult){0};
    if (!label || !projection || !text || !content || !content_bytes || !md_document_text_valid(text,bytes,true))
        return MD_REJECTED;
    const DocumentInput document={.label=label,.source=source,.projection=projection};
    return session_step_keyed_document(s,id,version,expected_turn,text,bytes,false,MD_INPUT_C40_R2,
                                        &document,content,content_bytes,out);
}

MdStatus md_session_submit_pdf_keyed(MdSession *s,const char *label,const char *source,
                                     const void *data,size_t bytes,const char *id,
                                     unsigned version,size_t expected_turn,MdResult *out)
{
    if (!out) return MD_ERROR;
    *out=(MdResult){0};
    if (!label || !data || !bytes) return MD_REJECTED;
    MdPdfBundle bundle;
    MdPdfPage page;
    if (!pdf_evidence_page(data,bytes,0,&bundle,&page)) return MD_REJECTED;
    const DocumentInput document={.label=label,.source=source,.projection=&page.projection};
    return session_step_keyed_attachment(s,id,version,expected_turn,page.text?page.text:"",page.bytes,
                                          &document,MD_INPUT_C40_R2,data,bytes,MD_ATTACHMENT_PDF,out);
}

static bool enter_branch(MdSession *s,const char *target)
{
    if (s->ancestor_count>=MD_MAX_TURNS) return false;
    for (size_t i=0;i<s->ancestor_count;++i)
        if (!strcmp(s->ancestors[i],target)) return false;
    char *parent=md_copy(s->scope.conversation);
    if (!parent) return false;
    s->ancestors[s->ancestor_count]=parent;
    s->branch_turns[s->ancestor_count++]=s->accepted_turns;
    for (size_t i=0;i<s->accepted_turns;++i) {
        MdRecorded *r=&s->records[i];
        MdRetainedInput *retained=&s->retained[i];
        if (r->kind==MD_SAVE_JUDGMENT && r->wire && r->binary) {
            MdJson original;
            if (!md_json_parse(&original,r->wire,strlen(r->wire))) return false;
            int descriptor=md_json_get(&original,document_relation(&original),"記録出力");
            const char *name=text_field(&original,descriptor,"名称");
            if (name && !strcmp(name,md_document_report_name)) {
                free((void *)r->binary);
                r->binary=NULL;
                r->binary_size=0;
            }
        }
        bool same_presentation=r->presented_wire && r->presented_wire==r->wire;
        if (!replace_case_wire(&r->wire,&s->scope,target)) return false;
        if (same_presentation) r->presented_wire=r->wire;
        else if (!replace_case_wire(&r->presented_wire,&s->scope,target)) return false;
        if (!replace_case_wire(&r->effective_wire,&s->scope,target)) return false;
        if (retained->origin) {
            char *projected=project_case(retained->origin,&s->scope,target);
            if (!projected) return false;
            free(retained->origin);
            retained->origin=projected;
            if (r->origin_wire) r->origin_wire=projected;
            if (r->observation_origin) r->observation_origin=projected;
        }
        if (retained->request) {
            char *projected=project_case(retained->request,&s->scope,target);
            if (!projected) return false;
            free(retained->request);
            retained->request=projected;
            r->request_wire=projected;
        }
        /* Captured documents are evidence. Network attempts and file receipts
         * are never capabilities in the new case, even with a later grant. */
        free(s->web[i].url); free(s->web[i].host); free(s->web[i].candidates);
        free(s->web[i].route_hosts); free(s->web[i].observed_urls);
        s->web[i]=(MdWebAttempt){0};
    }
    for (size_t i=0;i<s->effect_count;++i) free(s->effects[i].payload);
    memset(s->effects,0,s->effect_count*sizeof(*s->effects));
    s->effect_count=0; s->receipt_count=0;
    s->inherited_turns=s->accepted_turns;
    forget_admissions(s);
    memcpy(s->scope.conversation,target,strlen(target)+1);
    return true;
}

static bool branch_marker(const MdScope *source,const char *target,size_t turn,
                          const char *hash,char out[MD_WIRE_CAP])
{
    char anchor[MD_ID_LIMIT+1];
    if (!md_make_id(anchor,"judgment",turn) || !target || !md_identifier(target,strlen(target)) ||
        !strcmp(source->conversation,target)) return false;
    MdWriter w={out,0,MD_WIRE_CAP,true};
    md_record_start(&w,"会話分岐",anchor,source);
    md_write(&w,"\"本体\":{");
    field_string(&w,"分岐先",target);
    md_write(&w,",");
    field_string(&w,"状態SHA256",hash);
    md_write(&w,"}}");
    return w.ok;
}

void md_session_restrict_purpose(MdSession *s,const MdPurpose *p,bool allow_wasm)
{
    if (s) {
        s->purpose=p;
        s->purpose_wasm_allowed=p && p->wasm && allow_wasm;
        s->wasm_grant_pending=false;
    }
}

void md_session_allow_wasm_once(MdSession *s)
{
    if (s) s->wasm_grant_pending=true;
}

bool md_session_use_documents(MdSession *s,const MdPurpose *p,char ids[MD_PURPOSE_DOCUMENTS][MD_ID_LIMIT+1])
{
    if (!s || !p || !p->count || p->count>MD_PURPOSE_DOCUMENTS) return false;
    size_t missing=0;
    for (size_t i=0;i<p->count;++i) {
        MdJson j; MdDocumentView doc; MdDocumentProjection projection;
        if (!md_json_parse(&j,p->documents[i],strlen(p->documents[i])) || !md_document_read(&j,&doc) ||
            doc.has_confidence ||
            (doc.projection>=0 && !md_document_projection_read(&j,doc.projection,&projection))) return false;
        ids[i][0]='\0';
        for (size_t k=0;k<s->accepted_turns;++k) {
            const MdRecorded *r=&s->records[k];
            if (!r->active || r->kind!=MD_SAVE_EVIDENCE || !r->wire) continue;
            char candidate[MD_WIRE_CAP];
            if (md_document_encode(&s->scope,k+1,doc.label->text,doc.source?doc.source->text:NULL,
                                   doc.text->text,doc.text->text_len,doc.projection>=0?&projection:NULL,doc.csv,candidate) &&
                !strcmp(candidate,r->wire)) { memcpy(ids[i],r->id,strlen(r->id)+1); break; }
        }
        if (!ids[i][0]) ++missing;
    }
    if (s->accepted_turns+missing>=MD_MAX_TURNS) return false;
    for (size_t i=0;i<p->count;++i) {
        if (ids[i][0]) continue;
        MdJson j; MdDocumentView doc; MdDocumentProjection projection; MdResult result={0};
        if (!md_json_parse(&j,p->documents[i],strlen(p->documents[i])) || !md_document_read(&j,&doc) ||
            doc.has_confidence ||
            (doc.projection>=0 && !md_document_projection_read(&j,doc.projection,&projection))) return false;
        const DocumentInput document={.label=doc.label->text,.source=doc.source?doc.source->text:NULL,
                                      .projection=doc.projection>=0?&projection:NULL};
        const MdPurposePdfBundle *pdf_source=NULL;
        MdPdfPage pdf_page;
        unsigned char *pdf_copy=NULL;
        if (doc.external_text_bytes) {
            if (doc.projection<0 || !md_purpose_pdf_source(p,&projection,&pdf_source,&pdf_page) ||
                pdf_source->size>MD_STRUCTURED_REPORT_LIMIT) return false;
            pdf_copy=malloc(pdf_source->size);
            if (!pdf_copy) return false;
            memcpy(pdf_copy,pdf_source->data,pdf_source->size);
            s->attachment=(MdJournalBlob){pdf_copy,pdf_source->size,MD_JOURNAL_BLOB_GENERIC};
            s->attachment_kind=MD_ATTACHMENT_PDF;
        }
        size_t prior_turns=s->accepted_turns;
        MdStatus status=session_step(s,doc.text->text,doc.text->text_len,false,NULL,
                                     doc.csv ? MD_INPUT_C70_R41 : MD_INPUT_C40_R2,&document,false,&result);
        s->attachment=(MdJournalBlob){0};
        s->attachment_kind=MD_ATTACHMENT_NONE;
        bool adopted=pdf_copy && s->accepted_turns>prior_turns &&
                     s->records[prior_turns].binary==pdf_copy;
        if (pdf_copy && !adopted) free(pdf_copy);
        md_result_release(&result);
        if (status!=MD_OK || !md_make_id(ids[i],"evidence",s->accepted_turns)) return false;
    }
    return true;
}

MdStatus md_session_run_purpose(MdSession *s,const MdPurpose *p,char ids[MD_PURPOSE_DOCUMENTS][MD_ID_LIMIT+1],
                                const char *utterance,MdResult *out)
{
    if (!out) return MD_ERROR;
    *out=(MdResult){0};
    if (!s || !p || s->purpose!=p || !utterance || !*utterance) return MD_REJECTED;
    bool previous=wasm_turn_enter(s);
    char header[MD_WIRE_CAP],wire[MD_WIRE_CAP],qid[65],oid[65],pid[65];
    size_t turn=s->accepted_turns+1;
    if (!md_purpose_header(s->scope.actor,p,header) || !md_make_id(qid,"request",turn) ||
        !md_make_id(oid,"origin",turn) || !md_make_id(pid,"process",turn)) {
        wasm_turn_leave(s,previous);
        return MD_REJECTED;
    }
    MdWriter w={wire,0,sizeof wire,true};
    md_record_start(&w,"要求",qid,&s->scope);
    md_write(&w,"\"依存\":["); emit_dependency(&w,"原文",oid);
    md_write(&w,"],\"本体\":{"); field_string(&w,"処理ID",pid); md_write(&w,",");
    field_string(&w,"原文参照",oid); md_write(&w,","); field_string(&w,"主語",s->scope.actor);
    md_write(&w,",\"目的\":\"専門処理\",\"対象\":\"資料\",\"操作\":{\"演算\":\"用途資料\",");
    field_string(&w,"発話",utterance); md_write(&w,","); field_string(&w,"用途版",p->version);
    md_write(&w,",\"設定\":"); md_write(&w,header); md_write(&w,",\"資料\":[");
    for (size_t i=0;i<p->count;++i) { if (i) md_write(&w,","); md_quote_n(&w,ids[i],strlen(ids[i])); }
    char end[100];
    snprintf(end,sizeof end,"]},\"条件参照\":[],\"制約\":{},\"原文位置\":{\"開始\":0,\"終了\":%zu}}}",strlen(utterance));
    md_write(&w,end);
    if (!w.ok) {
        wasm_turn_leave(s,previous);
        return MD_REJECTED;
    }
    s->purpose_utterance=utterance;
    MdStatus status=session_step(s,wire,w.len,true,NULL,MD_INPUT_C70_R37,NULL,false,out);
    s->purpose_utterance=NULL;
    wasm_turn_leave(s,previous);
    return status;
}

static bool replay_records(MdSession *s,MdJson *j, const char *origin, const char *request,
                         const char *decision, const char *delta,size_t delta_bytes,
                         const MdJournalBlob *blob) {
    if (!origin) {
        if (blob) return false;
        size_t size=strlen(decision);
        char *arena=NULL;
        if (size>MD_RECORD_LIMIT) {
            if (request || !md_web_receipt_parse(j,decision,&arena)) return false;
        } else if (!md_json_parse(j,decision,size)) return false;
        int b = md_json_get(j,0,"本体");
        const char *kind=text_field(j,0,"種別");
        if (request && kind && !strcmp(kind,"会話分岐")) {
            const char *target=text_field(j,b,"分岐先");
            char expected[MD_WIRE_CAP];
            if (s->accepted_turns<=s->inherited_turns || !s->committed[s->accepted_turns-1] ||
                !branch_marker(&s->scope,target,s->accepted_turns,request,expected) ||
                strcmp(expected,decision) || !enter_branch(s,target)) return false;
            free(s->branch_info);
            s->branch_info=md_copy(decision);
            return s->branch_info!=NULL;
        }
        const char *method = text_field(j,b,"手段"), *id = text_field(j,b,"作用ID");
        bool valid=method && !strcmp(method,MD_WEB_METHOD)
            ? id && replay_web_result(s,decision,j,id,delta,delta_bytes)
            : !arena && !delta && replay_receipt(s,decision);
        free(arena);
        return valid;
    }
    const MdJsonNode *text;
    bool structured;
    if (!read_origin(j,origin,&text,&structured)) return false;
    if (!s->accepted_turns && !s->admission_count) {
        int scope=md_json_get(j,0,"範囲");
        const char *actor=text_field(j,scope,"主体"), *name=text_field(j,scope,"会話");
        if (!actor || strcmp(actor,s->scope.actor) || !name || !md_identifier(name,strlen(name))) return false;
        memcpy(s->scope.conversation,name,strlen(name)+1);
    }
    int origin_body = md_json_get(j,0,"本体");
    MdInputGrammar grammar = MD_INPUT_LEGACY;
    const char *document = NULL, *source = NULL;
    int confidence_node=md_json_get(j,origin_body,"信頼度");
    unsigned confidence=0;
    MdDocumentProjection projection={0};
    int projected = md_json_get(j,origin_body,"資料構造");
    const char *mode = text_field(j,origin_body,"入力種別");
    if (mode && !strcmp(mode,"資料本文")) {
        document = text_field(j,origin_body,"資料名称");
        source = text_field(j,origin_body,"出所");
        if (!document || (projected >= 0 && !md_document_projection_read(j,projected,&projection)))
            return false;
    } else if (projected >= 0) return false;
    char binary_wire[192];
    MdAttachmentKind format=MD_ATTACHMENT_NONE;
    const int pdf_marker=md_json_get(j,origin_body,"原本保管");
    const bool pdf=pdf_marker>=0;
    const bool manifest=document && !pdf && attachment_manifest(text->text,text->text_len);
    if ((manifest && !blob) || (blob && document && !manifest && !pdf) ||
        (manifest && (projected>=0 || s->attachment.data))) return false;
    if (manifest) {
        const char *type=text->text+sizeof attachment_prefix-1u;
        format=!strncmp(type,"TEXT\"",5) ? MD_ATTACHMENT_TEXT :
               !strncmp(type,"WASM\"",5) ? MD_ATTACHMENT_WASM : MD_ATTACHMENT_BIN;
    }
    MdPdfBundle pdf_bundle;
    MdPdfPage pdf_page;
    if (pdf) {
        const char *version=text_field(j,pdf_marker,"版");
        if (!document || structured || projected<0 || !version || strcmp(version,"PDF.v1") ||
            !blob || blob->kind!=MD_JOURNAL_BLOB_GENERIC || s->attachment.data ||
            !pdf_evidence_page(blob->data,blob->size,projection.page_number,&pdf_bundle,&pdf_page) ||
            pdf_page.projection.external_text_bytes!=projection.external_text_bytes ||
            pdf_page.bytes!=text->text_len ||
            (pdf_page.bytes && memcmp(pdf_page.text,text->text,pdf_page.bytes))) return false;
        projection=pdf_page.projection;
        format=MD_ATTACHMENT_PDF;
    }
    bool csv=false;
    const char *version=text_field(j,origin_body,"入力版");
    if (md_json_get(j,origin_body,"入力版") >= 0) {
        if (!version) return false;
        grammar = md_input_grammar_from_version(version);
    }
    const MdInputProfile profile=md_input_profile(grammar);
    if (version) {
        csv=document && grammar==MD_INPUT_C70_R41 && md_document_csv_name(document);
        if (document && (projected>=0 || (manifest && format!=MD_ATTACHMENT_TEXT) ||
            (!manifest && grammar!=MD_INPUT_C70_R17 && grammar!=MD_INPUT_C70_R43 && !csv))) return false;
        if (grammar == MD_INPUT_LEGACY ||
            (structured && !md_input_has_session_feature(&profile,MD_INPUT_SESSION_TYPED_STRUCTURED_REPLAY)))
            return false;
    }
    bool attributed=document && grammar==MD_INPUT_C70_R43;
    if (attributed!=(confidence_node>=0) ||
        (attributed && (!source || md_document_csv_name(document) || projected>=0 ||
                        !md_document_confidence_node(j,confidence_node,&confidence)))) return false;
    if (manifest) {
        if (format==MD_ATTACHMENT_TEXT && !attributed &&
            grammar!=plaintext_document_grammar(blob->size,csv)) return false;
        size_t n=attachment_descriptor(blob->data,blob->size,format,csv,binary_wire);
        if (!n || text->text_len!=n || memcmp(text->text,binary_wire,n)) return false;
    }

    MdCompoundFrame frame={0};
    int compound=md_json_get(j,origin_body,"複合取得");
    if (compound>=0) {
        unsigned plan, part, bytes;
        if (!md_input_has_session_feature(&profile,MD_INPUT_SESSION_COMPOUND_REPLAY) || document ||
            j->nodes[compound].kind!=MD_JSON_OBJECT ||
            !admission_number(j,compound,"計画",&plan) || !plan || plan>s->accepted_turns+1u ||
            !admission_number(j,compound,"部分",&part) || part>MD_COMPOUND_LIMIT ||
            !admission_number(j,compound,"予算",&bytes) || !bytes || bytes>MD_WEB_ENTITY_LIMIT)
            return false;
        frame=(MdCompoundFrame){plan,part,bytes};
    }
    const char *presentation_locale=NULL;
    if (md_json_get(j,origin_body,"表示言語")>=0) {
        presentation_locale=text_field(j,origin_body,"表示言語");
        if (!md_input_has_session_feature(&profile,MD_INPUT_SESSION_LOCALE_REPLAY) || document ||
            structured || !presentation_locale ||
            (strcmp(presentation_locale,"ja") && strcmp(presentation_locale,"en"))) return false;
    }

    /* The journal is still detached. Recompute through the same input/core
     * path, then bind every record before attaching it to the live session. */
    /* This marker selects only the historical recheck behavior. Exact
       comparison of all four recomputed records still validates the input. */
    bool compact = strstr(delta,",\"能力版\":\"" MD_COMPACT_RECHECK_VERSION "\",\"更新\":[") != NULL;
    /* Structured input and bare arithmetic can have no recorded input grammar. */
    bool compact_replay = compact && grammar == MD_INPUT_LEGACY && !document;
    s->dependency_replay = (compact &&
        (md_input_has_session_feature(&profile,MD_INPUT_SESSION_COMPACT_RECHECKS) || compact_replay)) ||
        strstr(delta,",\"能力版\":\"" MD_DEPENDENCY_VERSION "\",\"更新\":[") != NULL;
    s->legacy_rechecks = !s->dependency_replay &&
                        strstr(delta,",\"能力版\":\"" MD_RECHECK_VERSION "\",\"更新\":[") == NULL;
    MdResult out;
    MdVoiceOrigin voice={0};
    int audio=md_json_get(j,origin_body,"音声入力");
    if (audio>=0) {
        const char *digest=text_field(j,audio,"原音SHA256");
        int frames=md_json_get(j,audio,"終了フレーム");
        if (document || structured || !digest || strlen(digest)!=64 || frames<0 ||
            j->nodes[frames].kind!=MD_JSON_NUMBER || j->nodes[frames].text_len>6) return false;
        memcpy(voice.sha256,digest,65);
        voice.frames=(unsigned)strtoul(j->nodes[frames].text,NULL,10);
        s->voice_origin=&voice;
        s->voice_turn=s->accepted_turns+1;
    }
    void *binary=NULL;
    if (manifest || pdf) {
        if (blob->kind!=MD_JOURNAL_BLOB_GENERIC) return false;
        binary=attachment_copy(blob->data,blob->size,format);
        if (!binary) return false;
        s->attachment=(MdJournalBlob){.data=binary,.size=blob->size};
        s->attachment_kind=format;
    }
    size_t before=s->accepted_turns;
    s->replay_output=(manifest || pdf) ? NULL : blob;
    s->replay_presentation_locale=presentation_locale;
    s->replaying_effects = true;
    s->replay_request=request;
    bool purpose=mode && !strcmp(mode,"用途入力");
    if (purpose) s->purpose_utterance=text->text;
    const DocumentInput submission={.label=document,.source=source,.projection=projected>=0?&projection:NULL,
                                    .confidence=attributed?&confidence:NULL};
    s->compound=frame;
    MdStatus st = session_step(s,purpose?request:text->text,purpose?strlen(request):text->text_len,
                               structured,decision,grammar,document?&submission:NULL,compact_replay,&out);
    s->compound=(MdCompoundFrame){0};
    s->replay_request=NULL;
    s->purpose_utterance=NULL;
    s->voice_origin=NULL;
    s->replaying_effects = false;
    s->replay_output=NULL;
    s->replay_presentation_locale=NULL;
    s->dependency_replay = false;
    s->legacy_rechecks = false;
    s->attachment=(MdJournalBlob){0};
    s->attachment_kind=MD_ATTACHMENT_NONE;
    if (binary && (s->accepted_turns==before || s->records[before].binary!=binary)) free(binary);
    bool matches = st == MD_OK && !strcmp(out.origin_wire,origin) &&
                   !strcmp(out.input_wire,request) && !strcmp(out.wire,decision) &&
                   !strcmp(out.state_wire,delta);
    md_result_release(&out);
    return matches;
}

static bool admission_number(const MdJson *j,int body,const char *key,unsigned *value) {
    int n=md_json_get(j,body,key);
    if(n<0 || j->nodes[n].kind!=MD_JSON_NUMBER || !j->nodes[n].text_len ||
       j->nodes[n].text_len>10) return false;
    const char *p=j->nodes[n].text;
    unsigned v=0;
    while (*p) {
        if (*p<'0' || *p>'9') return false;
        unsigned digit=(unsigned)(*p++-'0');
        if (v>(2147483647u-digit)/10u) return false;
        v=v*10u+digit;
    }
    *value=v;return true;
}

static bool replay_admission(MdSession *s,const char *wire) {
    MdJson j;
    if (!md_json_parse(&j,wire,strlen(wire))) return false;
    int scope=md_json_get(&j,0,"範囲"),body=md_json_get(&j,0,"本体");
    const char *actor=text_field(&j,scope,"主体"), *conversation=text_field(&j,scope,"会話");
    const char *id=text_field(&j,0,"識別"), *digest=text_field(&j,body,"入力SHA256");
    const char *mode=text_field(&j,body,"形式"), *state=text_field(&j,body,"状態");
    const char *result_hash=text_field(&j,body,"結果SHA256");
    unsigned version,first,last;
    if (!actor || strcmp(actor,s->scope.actor) || !conversation || !md_identifier(conversation,strlen(conversation)) ||
        !external_id_valid(id) || !valid_digest(digest) || !mode || !state ||
        (strcmp(mode,"自然文") && strcmp(mode,"構造入力")) ||
        !admission_number(&j,body,"依頼版",&version) || !positive_version(version) ||
        !admission_number(&j,body,"開始ターン",&first) || !admission_number(&j,body,"終点ターン",&last) ||
        last!=s->accepted_turns) return false;
    if (!s->accepted_turns && !s->admission_count) memcpy(s->scope.conversation,conversation,strlen(conversation)+1);
    if (strcmp(s->scope.conversation,conversation)) return false;
    AdmissionState type=INPUT_ACTIVE;
    while (type<=INPUT_UNKNOWN && strcmp(admission_states[type],state)) type=(AdmissionState)(type+1);
    if (type>INPUT_UNKNOWN || (type==INPUT_FINISHED ? !valid_digest(result_hash) : result_hash!=NULL))
        return false;
    MdAdmission parsed={0};
    memcpy(parsed.id,id,strlen(id)+1); memcpy(parsed.digest,digest,65);
    parsed.version=version;parsed.first=first;parsed.last=last;parsed.structured=!strcmp(mode,"構造入力");parsed.state=type;
    char canonical[MD_WIRE_CAP];
    if (!admission_wire(&s->scope,&parsed,type,last,result_hash,canonical) || strcmp(wire,canonical)) return false;
    MdAdmission *e=find_admission(s,id,version);
    if (type==INPUT_ACTIVE || type==INPUT_CONFLICT) {
        if (e || s->pending || s->admission_count>=ADMISSION_LIMIT || first!=last) return false;
        e=&s->admissions[s->admission_count++];*e=parsed;
        if (type==INPUT_ACTIVE) s->pending=e;
        return true;
    }
    if (!e || s->pending!=e || (type==INPUT_DECLINED && first!=last) ||
        e->structured!=parsed.structured || e->first!=first ||
        strcmp(e->digest,digest)) return false;
    if (type==INPUT_FINISHED) {
        for (size_t i=0;i<s->observed_count;++i) {
            MdObservedResponse *seen=&s->observed[i];
            char h[65];
            if (!md_artifact_sha256(seen->wire,strlen(seen->wire),h)) return false;
            if (!strcmp(result_hash,h)) {
                e->response=seen->wire;e->response_turn=seen->turn;e->receipt=seen->receipt;
                seen->wire=NULL;break;
            }
        }
        if (!e->response) return false;
    }
    e->state=type;e->last=last;s->pending=NULL;clear_observed(s);
    return true;
}

static bool replay_group(void *context,const char *origin,const char *request,const char *decision,
                         const char *delta,size_t delta_bytes,const MdJournalBlob *blob) {
    MdSession *s=context;
    if (!decision) return !blob && request && replay_admission(s,request);
    /* The origin parser stays live during re-evaluation. Keep it outside the
       call stack and reuse it for the admission check and the actual replay. */
    MdJson *parsed=malloc(sizeof *parsed);
    if (!parsed) return false;
    bool valid=true;
    if (s->pending && origin && s->accepted_turns==s->pending->first) {
        const MdJsonNode *text;
        bool structured;
        char digest[65];
        valid=read_origin(parsed,origin,&text,&structured) && structured==s->pending->structured &&
              md_artifact_sha256(text->text,text->text_len,digest) && !strcmp(digest,s->pending->digest);
    }
    if (valid) valid=replay_records(s,parsed,origin,request,decision,delta,delta_bytes,blob);
    free(parsed);
    if (!valid) return false;
    if (s->pending && (origin || !request)) {
        if (s->observed_count>=RESPONSE_LIMIT) return false;
        char *response=md_copy(decision);
        if (!response) return false;
        s->observed[s->observed_count++]=(MdObservedResponse){response,s->accepted_turns,!origin};
    }
    return true;
}

static MdSession *open_configured(const char *actor, const char *conversation, const char *locale,
                                  const char *utf8_path, const char *knowledge_dir, bool existing,bool wait,
                                  const char *actor_root) {
    MdSession *s = session_create(actor,conversation,locale);
    if (!s) return NULL;
    s->knowledge=knowledge_dir ? md_knowledge_open(knowledge_dir) :
                                 md_knowledge_open_default();
    if (!s->knowledge) {
        md_session_close(s);
        return NULL;
    }
    if(actor_root) {
        s->actor_memory=md_actor_memory_open(actor_root,actor,conversation);
        if(!s->actor_memory){md_session_close(s);return NULL;}
        utf8_path=md_actor_state_path(s->actor_memory);
    }
    if (!utf8_path) return s;
    MdLegacyState *legacy=NULL;
    char *legacy_path=NULL;
    if (!actor_root && md_state_file_is_sqlite(utf8_path)) {
        legacy=md_legacy_state_open(utf8_path,actor,conversation,&legacy_path);
        if (!legacy) { free(legacy_path);md_session_close(s);return NULL; }
        utf8_path=legacy_path;
    }
    bool existing_only=existing && !legacy;
    MdJournal *journal = wait ? md_journal_open_request(utf8_path,existing_only,&s->writer_collision) :
                         existing_only ? md_journal_open_existing(utf8_path) : md_journal_open(utf8_path);
    bool journal_ready=journal && md_journal_replay(journal,replay_group,s);
    free(legacy_path);
    if (!journal_ready || (actor_root && !(s->actor_lease=md_actor_lease(s->actor_memory))) ||
        strcmp(s->scope.conversation,conversation)) {
        md_journal_close(journal);
        md_legacy_state_close(legacy);
        md_session_close(s);
        return NULL;
    }
    s->journal = journal;
    s->legacy_state=legacy;
    md_actor_release(s->actor_lease);s->actor_lease=NULL;
    s->request_port=wait;
    return s;
}

MdSession *md_session_open_configured(const char *actor,const char *conversation,const char *locale,
                                      const char *state,const char *knowledge) {
    return open_configured(actor,conversation,locale,state,knowledge,false,false,NULL);
}

bool md_state_file_is_sqlite(const char *path) { return md_journal_is_sqlite(path); }

MdSession *md_session_open_existing(const char *actor,const char *conversation,const char *locale,
                                    const char *state,const char *knowledge) {
    return state ? open_configured(actor,conversation,locale,state,knowledge,true,false,NULL) : NULL;
}

MdSession *md_session_open_request(const char *actor,const char *conversation,const char *locale,
                                   const char *state,const char *knowledge,bool existing_only) {
    return state ? open_configured(actor,conversation,locale,state,knowledge,existing_only,true,NULL) : NULL;
}

MdSession *md_session_open_actor_memory(const char *actor,const char *conversation,const char *locale,
                                       const char *root,const char *knowledge,bool existing,bool wait) {
    return root ? open_configured(actor,conversation,locale,NULL,knowledge,existing,wait,root) : NULL;
}

static size_t history_turn(const MdSession *s,const char *result_id)
{
    if (!result_id) return s->accepted_turns;
    for (size_t i=1;i<=s->accepted_turns;++i) {
        char id[MD_ID_LIMIT+1];
        if (md_make_id(id,"judgment",i) && !strcmp(id,result_id)) return i;
    }
    return 0;
}

bool md_session_binary_result(const MdSession *s,const char *id,const void **data,size_t *bytes)
{
    if (!s || !id || !data || !bytes) return false;
    const char *dot=strchr(id,'.');
    char parent[MD_ID_LIMIT+1];
    if (dot) {
        size_t prefix=(size_t)(dot-id);
        if (!prefix || !md_identifier(id,strlen(id))) return false;
        memcpy(parent,id,prefix);
        parent[prefix]='\0';
    }
    size_t turn=history_turn(s,dot ? parent : strcmp(id,"last") ? id : NULL);
    if (!turn) return false;
    const MdRecorded *record=&s->records[turn-1u];
    if (record->kind!=MD_SAVE_JUDGMENT) return false;
    const char *wire=md_record_wire(record);
    MdJson decision;
    if (!wire || !md_json_parse(&decision,wire,strlen(wire))) return false;
    int compound=md_judgment_parts(&decision,0);
    if (compound>=0) {
        MdReportView views[MD_COMPOUND_LIMIT]={0};
        if (!record->active || record->cancelled || record->replacement_turn ||
            !record->binary || !stored_compound_reports(record,wire,&decision,views)) return false;
        const MdReportView *selected=NULL;
        size_t index=0;
        for (int part=decision.nodes[compound].child;part>=0;part=decision.nodes[part].next,++index) {
            if (index==MD_COMPOUND_LIMIT) return false;
            if (!views[index].data) continue;
            int leaf=md_json_get(&decision,part,"判断");
            const char *judgment_id=text_field(&decision,leaf,"識別");
            int body=md_json_get(&decision,leaf,"本体");
            const char *state=text_field(&decision,body,"状態"), *adoption=text_field(&decision,body,"採否");
            if (!state || strcmp(state,"回答確定") || !adoption || strcmp(adoption,"採用") ||
                (dot && (!judgment_id || strcmp(judgment_id,id)))) continue;
            if (selected) return false;
            selected=&views[index];
        }
        if (!selected) return false;
        *data=selected->data;
        *bytes=selected->size;
        return true;
    }
    MdDocumentReport report;
    if (dot || !resolve_saved_document_report(s,wire,turn,&decision,&report)) return false;
    if (report.data) {
        *data=report.data;
        *bytes=report.size;
        return true;
    }
    if (!s->committed[turn-1u] || !record->active || record->cancelled ||
        !record->binary || !decision_binary(&decision,record->binary,record->binary_size)) return false;
    *data=record->binary;
    *bytes=record->binary_size;
    return true;
}

bool md_session_document_original(const MdSession *s,const char *id,const void **data,size_t *bytes)
{
    if (!s || !id || !data || !bytes) return false;
    for (size_t i=0;i<s->accepted_turns;++i) {
        const MdRecorded *r=&s->records[i];
        if (r->kind!=MD_SAVE_EVIDENCE || r->attachment_kind!=MD_ATTACHMENT_PDF ||
            !r->active || r->cancelled || r->replacement_turn || strcmp(r->id,id)) continue;
        MdPdfBundle bundle;
        if (!md_pdf_bundle_read(r->binary,r->binary_size,&bundle)) return false;
        *data=bundle.original;
        *bytes=bundle.original_size;
        return true;
    }
    return false;
}

const char *md_session_branch_info(const MdSession *s) { return s ? s->branch_info : NULL; }

static const char *branch_source_case(const MdSession *s,size_t turn)
{
    for (size_t i=0;i<s->ancestor_count;++i)
        if (turn<=s->branch_turns[i]) return s->ancestors[i];
    return s->scope.conversation;
}

bool md_session_can_fork(const MdSession *s)
{
    if (!s || !s->journal || s->cancelled_head) return false;
    for (size_t i=0;i<s->accepted_turns;++i)
        if (s->committed[i]) return true;
    return false;
}

bool md_session_fork(MdSession *s,const char *target,const char *path,const char *result_id,
                     char marker[MD_RECORD_LIMIT+1])
{
    if (!s || !s->journal || !path || !marker || !target || !md_identifier(target,strlen(target)) ||
        !strcmp(s->scope.conversation,target) || s->cancelled_head) return false;
    for (size_t i=0;i<s->ancestor_count;++i)
        if (!strcmp(s->ancestors[i],target)) return false;
    size_t turn=history_turn(s,result_id);
    if (!turn || !s->committed[turn-1]) return false;
    MdScope source=s->scope;
    const char *source_case=branch_source_case(s,turn);
    if (!source_case || strlen(source_case)>MD_ID_LIMIT) return false;
    memcpy(source.conversation,source_case,strlen(source_case)+1u);
    size_t bytes;
    char hash[65];
    char *prefix=md_journal_prefix(s->journal,turn,&bytes);
    bool valid=prefix && md_artifact_sha256(prefix,bytes,hash) &&
               branch_marker(&source,target,turn,hash,marker);
    /* Validate the complete destination projection before making it visible.
     * A longer case name may make an inherited record unrepresentable. */
    MdSession *preview=valid ? session_create(source.actor,source.conversation,s->english?"en":"ja") : NULL;
    if (preview) {
        preview->knowledge=s->knowledge;
        valid=md_journal_replay_prefix(prefix,bytes,replay_group,preview) &&
              !strcmp(preview->scope.conversation,source.conversation) &&
              replay_group(preview,NULL,hash,marker,NULL,0,NULL);
        preview->knowledge=NULL;
        md_session_close(preview);
    } else valid=false;
    bool ok=valid && md_journal_publish_snapshot(path,prefix,bytes,marker);
    free(prefix);
    return ok;
}

bool md_session_history(MdSession *s,bool inherited,size_t page,const char *result_id,
                        MdHistoryVisitor visit,void *context)
{
    if (!s || !visit || !page) return false;
    if (inherited && s->legacy_state)
        return md_legacy_state_history(s->legacy_state,page,result_id,visit,context);
    if (!s->journal) return s->legacy_state && !inherited;
    size_t first=inherited ? 1 : s->inherited_turns+1;
    size_t last=inherited ? s->inherited_turns : s->accepted_turns;
    if (result_id) {
        first=last=history_turn(s,result_id);
        if (!last || (last<=s->inherited_turns && !s->committed[last-1])) return false;
    }
    size_t position=0;
    for (size_t i=last;i>=first && i>0;--i) {
        if (!result_id && inherited && !s->committed[i-1]) continue;
        if (position++/20+1 != page) continue;
        char origin[MD_WIRE_CAP], decision[MD_WIRE_CAP];
        if (!md_journal_result(s->journal,i,origin,decision)) return false;
        char *rendered=render_saved_answer(s,decision,i,true);
        bool ok=rendered && visit(context,i<=s->inherited_turns,origin,decision,rendered);
        free(rendered);
        if (!ok) return false;
    }
    return true;
}

MdSession *md_session_open_with_state(const char *actor, const char *conversation, const char *locale,
                                      const char *utf8_path) {
    return utf8_path ? md_session_open_configured(actor,conversation,locale,utf8_path,NULL) : NULL;
}

static bool append_news_feed(MdSession *s, const char *url) {
    const char *host = granted_web_host(s,url);
    if (!host || strlen(url) > MD_DOCUMENT_SOURCE_LIMIT) return false;
    for (size_t i = 0; i < s->news_feed_count; ++i)
        if (md_web_same_resource(url,s->news_feeds[i],host)) return true;
    if (s->news_feed_count >= MD_WEB_GRANT_LIMIT) return false;
    memcpy(s->news_feeds[s->news_feed_count++],url,strlen(url)+1u);
    return true;
}

bool md_session_grant_web_host(MdSession *s, const char *host) {
    if (!s || !s->journal || !host || !*host || strlen(host) > MD_WEB_HOST_LIMIT) return false;
    char probe[MD_WEB_HOST_LIMIT+12];
    int written = snprintf(probe,sizeof(probe),"https://%s/",host);
    if (written <= 0 || (size_t)written >= sizeof(probe) || !md_web_url_allowed(probe,host))
        return false;
    if (granted_web_host(s,probe)) return true;
    if (s->web_host_count >= MD_WEB_GRANT_LIMIT) return false;
    memcpy(s->web_hosts[s->web_host_count++],host,strlen(host)+1u);
    return true;
}

bool md_session_set_web_budget(MdSession *s, size_t bytes) {
    if (!s || !s->journal || !s->web_host_count || !bytes || bytes > MD_WEB_ENTITY_LIMIT) return false;
    s->web_byte_limit = bytes;
    return true;
}

bool md_session_set_web_start_budget(MdSession *s,size_t starts) {
    if (!s || !s->journal || !s->web_host_count || starts>MD_MAX_TURNS) return false;
    s->web_start_limited=true;
    s->web_start_limit=starts;
    return true;
}

bool md_session_set_news_feed(MdSession *s, const char *url) {
    if (!s || !s->journal || !url || !granted_web_host(s,url) || strlen(url) > MD_DOCUMENT_SOURCE_LIMIT)
        return false;
    return append_news_feed(s,url);
}

static bool reconcile_effect_boundary(MdSession *s,MdEffectPort *port)
{
    const char *boundary=md_effect_boundary(port);
    for (size_t i=0;i<s->effect_count;++i) {
        MdEffectRecord *effect=&s->effects[i];
        if (effect->status==MD_EFFECT_UNKNOWN && !strcmp(effect->boundary,boundary) &&
            observe_effect(s,effect,EFFECT_RECOVERED,NULL)!=MD_OK) return false;
    }
    return true;
}

static bool effect_outcome_unknown(const MdSession *s)
{
    for (size_t i=0;i<s->effect_count;++i)
        if (s->effects[i].status==MD_EFFECT_UNKNOWN) return true;
    return false;
}

static bool grant_effect_port(MdSession *s,MdEffectPort *port)
{
    if (!s || !s->journal || s->effect_port || !port) {
        md_effect_close(port);
        return false;
    }
    s->effect_port=port;
    /* A duplicate keyed request may only read its old outcome. Explicit
       reconciliation remains available as a new, authorized request. */
    if (s->request_port) return true;
    if (!reconcile_effect_boundary(s,port)) {
        md_effect_close(s->effect_port);
        s->effect_port=NULL;
        return false;
    }
    return true;
}

bool md_session_select_effect_file(MdSession *s,const char *path)
{
    if (!s || !s->journal || s->request_port) return false;
    if (!path) {
        if (effect_outcome_unknown(s)) return false;
        md_effect_close(s->effect_port);
        s->effect_port=NULL;
        return true;
    }
    MdEffectPort *port=md_effect_open_file(path);
    if (!port) return false;
    MdEffectPort *previous=s->effect_port;
    s->effect_port=port;
    if (!reconcile_effect_boundary(s,port)) {
        s->effect_port=previous;
        md_effect_close(port);
        return false;
    }
    md_effect_close(previous);
    return !effect_outcome_unknown(s);
}

bool md_session_grant_effect_outbox(MdSession *s, const char *path)
{
    if (!s || !s->journal || s->effect_port || !path) return false;
    return grant_effect_port(s,md_effect_open(path));
}

bool md_session_grant_effect_file(MdSession *s,const char *path)
{
    if (!s || !s->journal || s->effect_port || !path) return false;
    return grant_effect_port(s,md_effect_open_file(path));
}

void md_memory_release(void *memory) {
    free(memory);
}

void md_result_release(MdResult *r) {
    if (r) {
        md_memory_release(r->text);
        md_memory_release(r->wire);
        md_memory_release(r->input_wire);
        md_memory_release(r->origin_wire);
        md_memory_release(r->state_wire);
        md_memory_release(r->effect_wire);
        *r = (MdResult){0};
    }
}

void md_session_close(MdSession *s) {
    if (s) {
        forget_admissions(s);
        free(s->branch_info);
        for (size_t i=0;i<s->ancestor_count;++i) free(s->ancestors[i]);
        md_journal_close(s->journal);
        md_legacy_state_close(s->legacy_state);
        for (size_t i=0;i<MD_MAX_TURNS;++i) md_private_release(&s->protected_turn[i]);
        md_actor_release(s->actor_lease);
        md_actor_memory_close(s->actor_memory);
        md_effect_close(s->effect_port);
        md_knowledge_close(s->knowledge);
        for (size_t i = 0; i < s->effect_count; ++i) free(s->effects[i].payload);
        for (size_t i = 0; i < s->accepted_turns; ++i) {
            if (s->records[i].presented_wire!=s->records[i].wire)
                free((void *)s->records[i].presented_wire);
            free((void *)s->records[i].wire);
            free((void *)s->records[i].binary);
            free((void *)s->records[i].effective_wire);
            free(s->retained[i].origin);
            free(s->retained[i].request);
            free(s->web[i].url);
            free(s->web[i].host);
            free(s->web[i].candidates);
            free(s->web[i].route_hosts);
            free(s->web[i].observed_urls);
        }
        free(s);
    }
}

MdStatus md_session_answer_text(const MdSession *session, const char *judgment_id, char resolved[65], char **text)
{
    if (!text) return MD_ERROR;
    *text=NULL;
    if (!session || !judgment_id || !resolved) return MD_ERROR;
    resolved[0]='\0';
    char last[MD_ID_LIMIT+1];
    if (!strcmp(judgment_id,"last")) {
        if (!session->accepted_turns || !md_make_id(last,"judgment",session->accepted_turns)) return MD_REJECTED;
        judgment_id=last;
    }
    for (size_t i=0;i<session->accepted_turns;++i) {
        const MdRecorded *record=&session->records[i];
        if (!record->active || record->cancelled || record->replacement_turn ||
            record->kind!=MD_SAVE_JUDGMENT || strcmp(record->id,judgment_id)) continue;
        const char *wire=md_record_wire(record);
        MdJson json;
        if (!wire || !md_json_parse(&json,wire,strlen(wire))) return MD_ERROR;
        int body=md_json_get(&json,0,"本体");
        const char *state=text_field(&json,body,"状態"), *adoption=text_field(&json,body,"採否");
        if (!state || !adoption || strcmp(state,"回答確定") || strcmp(adoption,"採用")) return MD_REJECTED;
        memcpy(resolved,record->id,strlen(record->id)+1);
        *text=render_parsed_answer(session,wire,i+1u,&json,session->english,false,false);
        return *text && **text ? MD_OK : MD_ERROR;
    }
    return MD_REJECTED;
}

const char *md_version(void) { return "MINIDORA C 0.1.0-dev.C90 (JSONL 1)"; }
