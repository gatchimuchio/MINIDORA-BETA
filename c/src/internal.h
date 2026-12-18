#ifndef MD_INTERNAL_H
#define MD_INTERNAL_H

#include "../include/minidora.h"
#include "common/json.h"
#include "common/artifact.h"
#include "input/web.h"
#include "core/web_privacy.h"
#include <stdint.h>

#define MD_ID_LIMIT 64
#define MD_MAX_TURNS 128
#define MD_TEXT_LIMIT 4096
#define MD_MAX_ANSWERS 4
#define MD_COMPOUND_LIMIT 4
#define MD_QUANTITY_TERM_LIMIT 8
#define MD_REL_DOCUMENT_PREMISES 8
#define MD_WIRE_CAP (MD_RECORD_LIMIT + 1)
#define MD_CONDITION_REFERENCE_LIMIT 16u
#define MD_CONDITION_EXPRESSION_LIMIT 24u
/* Wide-document display can expand a report up to sixfold, plus the fixed
   workspace used by the renderer. Keep requested character budgets in range. */
#define MD_STRUCTURED_DISPLAY_EXPANSION 6u
#define MD_STRUCTURED_DISPLAY_LIMIT \
    (MD_STRUCTURED_REPORT_LIMIT * MD_STRUCTURED_DISPLAY_EXPANSION + 2u * MD_WIRE_CAP - 1u)
#define MD_DOCUMENT_FIELD_REPORT "document-fields.jsonl"
#define MD_CHECKSUM64_INITIAL UINT64_C(14695981039346656037)

/* Checks consistency when replay regenerates a record. */
static inline uint64_t md_checksum64_update(uint64_t value, const char *bytes, size_t size) {
    for (size_t i = 0; i < size; ++i) {
        value ^= (unsigned char)bytes[i];
        value *= UINT64_C(1099511628211);
    }
    return value;
}

typedef struct {
    char actor[MD_ID_LIMIT + 1];
    char conversation[MD_ID_LIMIT + 1];
} MdScope;

typedef enum { MD_EFFECT_NONE, MD_EFFECT_SEND, MD_EFFECT_LOOKUP, MD_EFFECT_CANCEL } MdEffectCommand;
#define MD_EFFECT_BOUNDARY_CAP 96
#define MD_EFFECT_CONTENT_CAP 2049

typedef struct {
    const char *id;
    const char *boundary;
    bool replay_preflight;
} MdEffectAccess;

typedef struct MdKnowledge MdKnowledge;
typedef struct { void *data; size_t size; } MdBinaryOutput;
typedef struct { const void *data; size_t size; } MdReportView;

int md_decision_binary_descriptor(const MdJson *decision,int root);
bool md_compound_report_size(const MdJson *decision,int leaf,size_t *size);
bool md_compound_reports(const MdJson *decision,int root,const void *data,size_t size,
                         MdReportView views[MD_COMPOUND_LIMIT]);

typedef enum {
    MD_SPEECH_READY, MD_SPEECH_UNAVAILABLE, MD_SPEECH_LIMIT, MD_SPEECH_CHANGED, MD_SPEECH_ERROR
} MdSpeechStatus;

typedef struct {
    unsigned char *wave;
    size_t size;
    char text_sha256[65], voice[256];
    bool english;
} MdSpeechResult;

typedef struct {
    void *context;
    MdSpeechStatus (*render)(void *context,size_t turn,const char *wire,MdSpeechResult *out);
    size_t inherited_turns;
} MdSpeechPort;

typedef enum { MD_WEB_SOURCE, MD_WEB_DISCOVERY, MD_WEB_CATALOG } MdWebMode;
typedef enum {
    MD_WEB_GATE_NONE,
    MD_WEB_GATE_DENIED,
    MD_WEB_GATE_STORAGE_UNAVAILABLE,
    MD_WEB_GATE_DISCLOSURE_WITHHELD,
    MD_WEB_GATE_RESOURCE_LIMIT,
    MD_WEB_GATE_RETRY_DEFERRED,
    MD_WEB_GATE_NO_SELECTION
} MdWebGate;
typedef enum { MD_ATTACHMENT_NONE, MD_ATTACHMENT_BIN, MD_ATTACHMENT_WASM,
               MD_ATTACHMENT_TEXT, MD_ATTACHMENT_PDF } MdAttachmentKind;

static inline bool md_attachment_binary_only(MdAttachmentKind kind) {
    return kind==MD_ATTACHMENT_BIN || kind==MD_ATTACHMENT_WASM;
}

bool md_document_text_valid(const char *text,size_t bytes,bool multiline);
bool md_session_select_effect_file(MdSession *session,const char *utf8_exact_local_file);

typedef struct {
    size_t turn;
    int64_t due;
    char checked[21];
} MdWebRetryReference;

typedef struct {
    size_t plan, previous, part;
    const char *reason;
} MdWebNext;

typedef struct {
    const char *id, *host, *cached_document, *url;
    const char *outcome_record_id, *outcome_url;
    char evaluated_at[21];
    char candidate_published[21], candidate_listing_action[MD_ID_LIMIT+1];
    size_t invocation, candidate_number;
    MdWebMode outcome_mode;
    MdWebStatus outcome_status, outcome_interpreted;
    MdWebGate gate;
    MdWebRetryReference retry;
    MdWebNext next;
    char route_hosts[MD_WEB_GRANT_LIMIT][MD_WEB_HOST_LIMIT+1];
    size_t starts, route_host_count, route_limit;
    bool pending, deferred, rich, start_limited, start_exhausted, wait_evidence, outcome_complete;
} MdWebAccess;

typedef struct {
    const char *document, *reason;
    MdWebRetryReference retry;
} MdCompoundSource;

typedef struct {
    size_t plan_turn;
    MdCompoundSource sources[MD_COMPOUND_LIMIT];
} MdCompoundWeb;

typedef struct {
    struct MdChoiceMemo *choice_memo;
    char origin[MD_WIRE_CAP];
    char request[MD_WIRE_CAP];
    const char *source;
    const char *condition_replaces;
    size_t source_len;
    bool rechecking;
    const MdEffectAccess *effect_access;
    MdKnowledge *knowledge;
    const MdWebAccess *web_access;
    const MdCompoundWeb *compound_web;
    const MdWebDisclosure *web_disclosure;
    const char *reference_time;
    const char *actor_view;
    MdBinaryOutput *binary_output;
    const MdSpeechPort *speech_port;
} MdInput;

typedef enum { MD_KEEP_STATE, MD_SAVE_JUDGMENT, MD_SAVE_CONDITION, MD_SAVE_EVIDENCE,
               MD_CANCEL_RECORD, MD_REVISE_JUDGMENT } MdChangeKind;

typedef struct {
    char leaf[MD_ID_LIMIT+1], from[MD_ID_LIMIT+1], to[MD_ID_LIMIT+1];
} MdConditionRevision;

#define MD_CHANGED_JUDGMENTS (MD_MAX_TURNS * (MD_COMPOUND_LIMIT + 1))

typedef struct {
    char ids[MD_CHANGED_JUDGMENTS][MD_ID_LIMIT+1];
    size_t revision[MD_CHANGED_JUDGMENTS];
    size_t count, current, after;
    bool dependency_roles_only;
} MdChangedJudgments;

typedef struct {
    char id[MD_ID_LIMIT + 1];
    const char *wire;
    MdChangeKind kind;
    bool active;
    const void *binary;
    size_t binary_size;
    MdAttachmentKind attachment_kind;
    const char *effective_wire;
    const char *presented_wire;
    const char *request_wire, *origin_wire, *observation_origin;
    char observation_id[MD_ID_LIMIT+1];
    size_t observation_begin, observation_end;
    char answers[MD_MAX_ANSWERS][MD_ID_LIMIT+1];
    size_t answer_count;
    bool topic_break;
    size_t replacement_turn;
    bool cancelled;
    MdConditionRevision condition_revision;
} MdRecorded;

static inline const char *md_record_wire(const MdRecorded *r) {
    return r->effective_wire ? r->effective_wire : r->wire;
}

typedef struct {
    MdChangeKind kind;
    char id[MD_ID_LIMIT + 1];
    char replaces[MD_ID_LIMIT + 1];
    bool relation_revision;
    bool track_judgment, topic_break;
    size_t observation_begin, observation_end;
    char answers[MD_MAX_ANSWERS][MD_ID_LIMIT+1];
    size_t answer_count;
    MdEffectCommand effect;
    const MdEffectAccess *effect_access;
    MdArtifactFormat effect_format;
    size_t effect_bytes;
    const void *effect_payload_ref;
    char effect_payload[MD_ARTIFACT_LIMIT+1u];
    bool effect_compound;
    const MdWebAccess *web;
    bool fetch_web;
    MdWebMode web_mode;
    char web_url[MD_WEB_URL_LIMIT+1];
    MdConditionRevision condition_revision;
} MdChange;

typedef struct {
    char *buf;
    size_t len, cap;
    bool ok;
} MdWriter;

static inline void md_write(MdWriter *w, const char *s) {
    if (!w->ok) return;
    while (*s != '\0') {
        if (w->len + 1 >= w->cap) { w->ok = false; break; }
        w->buf[w->len++] = *s++;
    }
    w->buf[w->len] = '\0';
}

static inline void md_write_n(MdWriter *w, const char *s, size_t n) {
    if (!w->ok) return;
    if (w->len >= w->cap || n >= w->cap-w->len) { w->ok = false; return; }
    memcpy(w->buf+w->len,s,n);
    w->len += n;
    w->buf[w->len] = '\0';
}

static inline void md_quote_n(MdWriter *w, const char *s, size_t n) {
    if (w->ok) w->ok = md_json_quote(w->buf, w->cap, &w->len, s, n);
}

void md_write_json(MdWriter *w, const MdJson *j, int node);

bool md_core_write_capability_history(MdWriter *writer,const char *capability_id);
bool md_identifier(const char *s, size_t n);
bool md_session_can_fork(const MdSession *session);
bool md_make_id(char out[MD_ID_LIMIT + 1], const char *prefix, size_t turn);
char *md_copy(const char *s);
void md_record_start(MdWriter *w, const char *kind, const char *id, const MdScope *scope);
MdStatus md_input_prepare(const MdScope *scope, size_t turn, const char *source, size_t n, bool structured,
                          MdInput *input);
MdStatus md_core_step(const MdScope *scope, size_t turn, const MdInput *input, const MdRecorded *records,
                      char decision[MD_WIRE_CAP], MdChange *change);
MdStatus md_core_bind_discourse(const MdScope *scope,size_t turn,const MdRecorded *records,MdInput *input);
MdStatus md_core_evaluate(const MdScope *scope, size_t turn, const MdInput *input,
                          const MdRecorded *records, size_t count, char decision[MD_WIRE_CAP],
                          MdChange *change);
MdStatus md_core_reevaluate(const MdScope *scope, size_t turn, const MdInput *input,
                            const MdRecorded *records, size_t count, const char *prior,
                            const MdChangedJudgments *changed, char decision[MD_WIRE_CAP],
                            MdChange *change);
bool md_judgment_affected(const MdJson *j, int root, const MdChangedJudgments *changed);
int md_judgment_parts(const MdJson *j, int root);
char *md_output_render(const char *decision, bool english);
/* The caller has already matched any report to the recorded judgment. */
char *md_output_render_with_report(const char *decision,bool english,const void *report,size_t size,
                                   const MdReportView parts[MD_COMPOUND_LIMIT]);
char *md_output_document_relation(const MdJson *j,int relation,bool english,const char *format);
char *md_output_document_relation_wide(const char *relation,size_t size,bool english,const char *format);

#endif
