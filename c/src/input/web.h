#ifndef MINIDORA_WEB_H
#define MINIDORA_WEB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define MD_WEB_URL_LIMIT 1024
#define MD_WEB_HOST_LIMIT 253
#define MD_WEB_BODY_LIMIT 3072
#define MD_WEB_ENTITY_LIMIT 2000000u
#define MD_WEB_RECEIPT_LIMIT 65536u
#define MD_NEWS_DOCUMENT_LIMIT 1500000u
#define MD_WEB_GRANT_LIMIT 8u
#define MD_WEB_MEDIA_LIMIT 24
#define MD_WEB_HOP_LIMIT 5u
#define MD_WEB_TOTAL_MS 10000u
#define MD_WEB_DEFAULT_FRESHNESS_SECONDS 900u

typedef enum {
    MD_WEB_OK,
    MD_WEB_DENIED,
    MD_WEB_UNAVAILABLE,
    MD_WEB_TIMEOUT,
    MD_WEB_NETWORK,
    MD_WEB_HTTP,
    MD_WEB_REDIRECT,
    MD_WEB_MEDIA,
    MD_WEB_LIMIT,
    MD_WEB_EMPTY,
    MD_WEB_INVALID
} MdWebStatus;

typedef enum {
    MD_WEB_RETRY_UNOBSERVED,
    MD_WEB_RETRY_MISSING,
    MD_WEB_RETRY_VALUE,
    MD_WEB_RETRY_INVALID,
    MD_WEB_RETRY_MULTIPLE,
    MD_WEB_RETRY_RANGE
} MdWebRetryHeader;

typedef struct {
    char url[MD_WEB_URL_LIMIT+1];
    unsigned status;
} MdWebHop;

typedef struct {
    MdWebStatus status;
    unsigned http_status;
    unsigned system_error;
    char stage[24];
    char final_url[MD_WEB_URL_LIMIT + 1];
    char media_type[MD_WEB_MEDIA_LIMIT + 1];
    char retrieved_at[21];
    char location[MD_WEB_URL_LIMIT+1];
    MdWebHop hops[MD_WEB_HOP_LIMIT];
    size_t hop_count;
    MdWebRetryHeader retry_header;
    char retry_value[40];
    char content_sha256[65];
    char body[MD_WEB_BODY_LIMIT + 1];
    size_t body_size, byte_limit, bytes_read;
    /* Caller-owned acquisition workspace, used only for entities above the inline limit. */
    char *extended;
    bool prioritize_articles;
} MdWebResult;

/* Called by the bounded HTTPS header readers. NULL marks a complete response
   whose Retry-After field was absent. Unrecognized field text is discarded. */
void md_web_read_retry_header(MdWebResult *result, const char *value, size_t size);

/* Lexical check only. The configured host must be an exact DNS name. The
   fetch independently resolves, checks and pins the public peer address. */
bool md_web_url_allowed(const char *url, const char *allowed_host);

/* The host ignores ASCII case, implicit and explicit 443 are equivalent, and
   a missing path is "/" even before a query. Other path/query bytes must match. */
bool md_web_same_resource(const char *a, const char *b, const char *allowed_host);

/* Lexical HTTPS identity for already declared citations. This makes no request. */
bool md_web_resource_key(const char *url, char key[MD_WEB_URL_LIMIT + 1]);
bool md_web_redirect_url(const char *base, const char *location, char out[MD_WEB_URL_LIMIT+1]);
bool md_web_redirect_status(unsigned status);
const char *md_web_result_host(const MdWebResult *result, const char *const *hosts, size_t count);
int64_t md_web_monotonic_ms(void);

/* An OK result exposes complete supported entity bytes in [0, body_size),
   after transport framing. Text media is UTF-8; PDF is binary. Redirects
   are not followed. If known, response metadata is retained on failure. */
MdWebStatus md_web_fetch(const char *url, const char *allowed_host, MdWebResult *out);

MdWebStatus md_web_fetch_extended(const char *url, const char *allowed_host, MdWebResult *out,
                                  char *workspace, size_t byte_limit);
MdWebStatus md_web_fetch_limited(const char *url,const char *allowed_host,MdWebResult *out,
                                 char *workspace,size_t byte_limit,unsigned remaining_ms);
static inline const char *md_web_entity(const MdWebResult *r) {
    return r->extended && (r->body_size > MD_WEB_BODY_LIMIT ||
           !strcmp(r->media_type,"application/pdf")) ? r->extended : r->body;
}

bool md_web_media_supported(const char *media_type);

bool md_web_body_sha256(const char *body, size_t n, char out[65]);

#endif
