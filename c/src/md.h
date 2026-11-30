#ifndef MD_H
#define MD_H

#include <stdbool.h>
#include <stddef.h>

#define MD_RECORD_LIMIT 8192
#define MD_DOCUMENT_LIMIT 3072
#define MD_DOCUMENT_LABEL_LIMIT 255
#define MD_DOCUMENT_SOURCE_LIMIT 512

typedef struct MdSession MdSession;
typedef enum { MD_OK = 0, MD_REJECTED = 1, MD_ERROR = 2 } MdStatus;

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

MdSession *md_session_open(const char *actor, const char *conversation, const char *locale);
MdSession *md_session_open_with_state(const char *actor, const char *conversation, const char *locale,
                                      const char *utf8_path);
MdSession *md_session_open_configured(const char *actor, const char *conversation, const char *locale,
                                      const char *utf8_state, const char *utf8_knowledge_directory);
bool md_session_grant_web_host(MdSession *session, const char *host);
bool md_session_grant_effect_outbox(MdSession *session, const char *existing_local_directory);
MdStatus md_session_step(MdSession *session, const char *input, size_t n, bool structured, MdResult *result);
MdStatus md_session_submit_document(MdSession *session, const char *label, const char *source,
                                    const char *text, size_t bytes, MdResult *result);
void md_result_release(MdResult *result);
void md_session_close(MdSession *session);
const char *md_version(void);

#endif
