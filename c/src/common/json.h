#ifndef MINIDORA_COMMON_JSON_H
#define MINIDORA_COMMON_JSON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MD_JSON_LIMIT 8192
#define MD_JSON_NODES 512
#define MD_JSON_WIDE_BYTE_LIMIT 256000u
#define MD_JSON_WIDE_NODE_LIMIT 32768u
/* A bounded 32,768-step proof report needs at most 27 JSON value nodes per
   step, plus its document and report envelope. */
#define MD_JSON_STRUCTURED_REPORT_NODE_LIMIT 1048576u
#define MD_JSON_WIDE_DEPTH_LIMIT 64u

typedef enum MdJsonKind {
    MD_JSON_OBJECT,
    MD_JSON_ARRAY,
    MD_JSON_STRING,
    MD_JSON_NUMBER,
    MD_JSON_TRUE,
    MD_JSON_FALSE,
    MD_JSON_NULL
} MdJsonKind;

typedef struct MdJsonNode {
    MdJsonKind kind;
    int child, next;
    const char *key, *text;
    size_t key_len, text_len;
} MdJsonNode;

typedef struct MdJson {
    MdJsonNode nodes[MD_JSON_NODES];
    char arena[MD_JSON_LIMIT + MD_JSON_NODES * 2 + 1];
    size_t count, used;
} MdJson;

/* A successful parse has root 0. Links of -1 are absent. Key, string and
   number bytes live in the given MdJson until it is parsed into again.
   Decoded strings may contain NUL. Use their recorded lengths. */
bool md_json_parse(MdJson *json, const char *input, size_t size);
typedef struct { size_t begin, end; } MdJsonSpan;
/* Parse a document with any JSON root and record raw value ranges. */
bool md_json_parse_document(MdJson *json, const char *input, size_t size,
                            MdJsonSpan spans[MD_JSON_NODES]);

typedef enum {
    MD_JSON_PARSE_OK, MD_JSON_PARSE_INVALID, MD_JSON_PARSE_LIMIT, MD_JSON_PARSE_DUPLICATE_KEY
} MdJsonParseStatus;

typedef struct {
    MdJsonNode *nodes;
    MdJsonSpan *spans;
    char *arena;
    size_t node_cap, arena_cap, byte_cap;
    size_t object_member_limit;
    unsigned depth_limit;
    size_t count, used;
    MdJsonSpan *key_spans;
} MdJsonStorage;

/* The caller supplies disjoint, fixed buffers for node_cap nodes, optional
   node_cap raw value spans, optional node_cap raw key spans, and arena_cap
   bytes. Key spans are half-open byte ranges including the original quotes,
   or {0, 0} for the root and array elements. Value pointers borrow the arena.
   The root is 0 on success. Depth is measured from 0, with a limit of 64. A nonzero
   object_member_limit restricts object shape. Count and used are reset on
   failure. An optional fault receives the raw byte offset where parsing ends. */
MdJsonParseStatus md_json_parse_document_into(MdJsonStorage *storage,
                                              const char *input, size_t size,
                                              size_t *fault);

/* Map decoded UTF-8 byte boundaries back to the escaped content of a JSON
   string, excluding its defining quote characters. */
bool md_json_escaped_range(const char *source,size_t size,MdJsonSpan decoded,MdJsonSpan *original);
typedef enum { MD_POINTER_OK, MD_POINTER_INVALID, MD_POINTER_MISSING } MdJsonPointerStatus;
MdJsonPointerStatus md_json_pointer(const MdJson *json, const char *path,
                                    size_t length, int *selected);
/* Resolve a pointer from an existing node. An empty path selects that node. */
MdJsonPointerStatus md_json_pointer_at(const MdJson *json, int root, const char *path,
                                       size_t length, int *selected);
/* Resolve a pointer in a parsed document. Array indices must be canonical
   nonnegative decimal integers. */
MdJsonPointerStatus md_json_storage_pointer(const MdJsonStorage *storage, const char *path,
                                            size_t length, int *selected);
int md_json_get(const MdJson *json, int obj, const char *key);
bool md_utf8_valid(const char *data, size_t size);

/* Advance over a code point in already validated UTF-8. */
static inline uint32_t md_utf8_next(const unsigned char **cursor)
{
    const unsigned char *p=*cursor;
    uint32_t code=*p++;
    if (code>=0x80u) {
        unsigned tails=code<0xe0u ? 1u : code<0xf0u ? 2u : 3u;
        code&=0x7fu>>(tails+1u);
        while (tails--) code=(code<<6u)|(*p++&0x3fu);
    }
    *cursor=p;
    return code;
}

/* Append a complete JSON string and a trailing NUL. Source and destination
   must not overlap. On failure neither buffer nor position changes. */
bool md_json_quote(char *dst, size_t cap, size_t *position, const char *text,
                   size_t bytes);

#endif
