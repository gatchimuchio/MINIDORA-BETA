#ifndef MINIDORA_H
#define MINIDORA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MINIDORA_C_API_VERSION "minidora-c/v1"
#define MD_RECORD_LIMIT 8192
#define MD_DOCUMENT_LIMIT 3072
#define MD_PDF_TEXT_LIMIT 256000u
#define MD_PLAINTEXT_DOCUMENT_LEGACY_LIMIT 192000u
#define MD_PLAINTEXT_DOCUMENT_LIMIT 256000u
#define MD_BINARY_DOCUMENT_LIMIT 65536u
#define MD_BINARY_OUTPUT_LIMIT 262144u
#define MD_STRUCTURED_REPORT_LIMIT (6u * 1024u * 1024u)
#define MD_ARTIFACT_JSONL_LIMIT ((((MD_STRUCTURED_REPORT_LIMIT + 2u)/3u)*4u) + 3u*MD_RECORD_LIMIT + 512u)
#define MD_WAVE_OUTPUT_LIMIT (44u + 2u * 48000u * 15u)
#define MD_DOCUMENT_LABEL_LIMIT 255
#define MD_DOCUMENT_SOURCE_LIMIT 512
#define MD_VOICE_TEXT_LIMIT 1024u

typedef struct MdSession MdSession;
MdSession *md_session_open_actor_memory(const char *actor,const char *conversation,const char *locale,
                                       const char *root,const char *knowledge_dir,bool existing,bool wait);
typedef enum { MD_OK = 0, MD_REJECTED = 1, MD_ERROR = 2 } MdStatus;

#define MD_WASM_BYTE_LIMIT 65536u
#define MD_WASM_DEFAULT_FUEL UINT64_C(1000000)
#define MD_WASM_MAX_FUEL UINT64_C(2000000)
#define MD_WASM_ARGUMENT_LIMIT 16u

typedef enum {
    MD_WASM_OK, MD_WASM_INVALID, MD_WASM_UNSUPPORTED, MD_WASM_LIMIT,
    MD_WASM_TRAP, MD_WASM_NO_MEMORY, MD_WASM_CSV_INVALID
} MdWasmStatus;
typedef enum {
    MD_WASM_VOID, MD_WASM_I32, MD_WASM_I64, MD_WASM_F32, MD_WASM_F64,
    MD_WASM_EXTERNREF
} MdWasmType;
/* Numeric values use their WASM bit pattern. For MD_WASM_EXTERNREF, bits is
 * a pointer converted through uintptr_t. The evaluator treats it as opaque,
 * never dereferences it, and never retains it. The caller owns its lifetime. */
typedef struct { MdWasmType type; uint64_t bits; } MdWasmValue;

/* Evaluate one export of an import-free module under a finite fuel limit.
 * Fuel 0 selects MD_WASM_DEFAULT_FUEL. An externref argument or result is
 * carried as an opaque pointer value in MdWasmValue.bits. */
MdWasmStatus md_wasm_evaluate(const uint8_t *module,size_t bytes,const char *export_name,
                              const MdWasmValue *arguments,size_t argument_count,uint64_t fuel,
                              MdWasmValue *out,uint64_t *instructions);

/* On every return the result may be passed to md_result_release. Non-null
 * fields are independent of the input and live until that call. */
typedef struct {
    char *text;
    char *wire;
    char *input_wire;
    char *origin_wire;
    char *state_wire;
    char *effect_wire;
} MdResult;

typedef struct {
    char sha256[65];
    unsigned frames;
} MdVoiceOrigin;

typedef struct {
    MdVoiceOrigin origin;
    char text[MD_VOICE_TEXT_LIMIT+1u];
} MdUtterance;

/* Loads the bundled ../data/knowledge pack relative to the host executable. */
MdSession *md_session_open(const char *actor, const char *conversation, const char *locale);
/* Read-only legacy-store path check, including damaged state.sqlite3 files. */
bool md_state_file_is_sqlite(const char *utf8_path);
MdSession *md_session_open_with_state(const char *actor, const char *conversation, const char *locale,
                                      const char *utf8_path);
/* A NULL knowledge directory selects the bundled pack. */
MdSession *md_session_open_configured(const char *actor, const char *conversation, const char *locale,
                                      const char *utf8_state, const char *utf8_knowledge_directory);
bool md_session_set_web_budget(MdSession *session, size_t bytes);
bool md_session_set_web_start_budget(MdSession *session, size_t starts);
bool md_session_set_news_feed(MdSession *session, const char *https_url);
bool md_session_grant_web_host(MdSession *session, const char *host);
MdSession *md_session_open_existing(const char *actor, const char *conversation, const char *locale,
                                    const char *utf8_state, const char *utf8_knowledge_directory);
/* Grant one exact local file target; its parent must exist and the target is never replaced. */
bool md_session_grant_effect_file(MdSession *session, const char *utf8_exact_local_file);
bool md_session_fork(MdSession *source, const char *new_case, const char *new_path,
                     const char *result_id, char marker[MD_RECORD_LIMIT+1]);
typedef bool (*MdHistoryVisitor)(void *context, bool inherited, const char *origin,
                                 const char *decision, const char *rendered);
const char *md_session_branch_info(const MdSession *session);
bool md_session_history(MdSession *session, bool inherited, size_t page, const char *result_id,
                        MdHistoryVisitor visit, void *context);
bool md_session_grant_effect_outbox(MdSession *session, const char *existing_local_directory);
MdStatus md_session_step(MdSession *session, const char *input, size_t n, bool structured, MdResult *result);
/* Cancels an adopted record and its dependent results through the core. */
MdStatus md_session_cancel(MdSession *session,const char *result_id,MdResult *result);
/* A keyed submission binds one external request to all of its internal turns. */
#define MD_CURRENT_TURN ((size_t)-1)
MdSession *md_session_open_request(const char *actor,const char *conversation,const char *locale,
                                   const char *state,const char *knowledge,bool existing_only);
MdStatus md_session_step_keyed(MdSession *session,const char *id,unsigned version,size_t expected_turn,
                               const char *input,size_t n,bool structured,MdResult *result);
MdStatus md_session_lookup_input(MdSession *session,const char *id,unsigned version,MdResult *result);
/* Voice input uses the same session judgment path and retains its source digest and frame count.
   Recognition assets and WAV input are read-only; md_session_submit_voice does not retain utterance. */
MdStatus md_voice_recognize(const char *utf8_assets_directory,const char *utf8_wave_path,
                            MdUtterance *utterance);
MdStatus md_voice_recognize_bytes(const char *utf8_assets_directory,const void *wave,size_t bytes,
                                 MdUtterance *utterance);
MdStatus md_session_submit_voice(MdSession *session,const MdUtterance *utterance,MdResult *result);
MdStatus md_session_submit_voice_keyed(MdSession *session,const MdUtterance *utterance,
                                       const char *id,unsigned version,size_t expected_turn,
                                       MdResult *result);
MdStatus md_session_submit_document(MdSession *session, const char *label, const char *source,
                                    const char *text, size_t bytes, MdResult *result);
MdStatus md_session_submit_binary(MdSession *session, const char *label, const char *source,
                                  const void *data, size_t bytes, bool wasm, MdResult *result);
MdStatus md_session_submit_pdf(MdSession *session,const char *label,const char *source,
                               const void *data,size_t bytes,MdResult *result);
/* The bytes belong to the session and are valid until the session closes. */
bool md_session_binary_result(const MdSession *session,const char *result_id,
                              const void **data,size_t *bytes);
/* Read the exact original from an active PDF attachment in this session. */
bool md_session_document_original(const MdSession *session,const char *evidence_id,
                                   const void **data,size_t *bytes);
/* Render a stored, currently adopted answer using the session output language.
   On success release text with md_memory_release. An unavailable or stale ID is rejected. */
MdStatus md_session_answer_text(const MdSession *session, const char *judgment_id, char resolved[65], char **text);
/* Render UTF-8 Japanese or English text as local RIFF/WAV. On success release wave with md_memory_release. */
MdStatus md_speech_wave(const char *utf8_text,bool english,unsigned char **wave,size_t *bytes,
                        char voice_id[256]);
/* Release a buffer returned by an API that explicitly transfers ownership. */
void md_memory_release(void *memory);
void md_result_release(MdResult *result);
void md_session_close(MdSession *session);
const char *md_version(void);

#endif
