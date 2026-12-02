#ifndef MD_SPECIAL_JSON_DIFF_H
#define MD_SPECIAL_JSON_DIFF_H

#include "../common/json.h"

#define MD_JSON_DIFF_SOURCE_LIMIT 256000u
#define MD_JSON_DIFF_REPORT_LIMIT 256000u

typedef enum {
    MD_JSON_DIFF_OK, MD_JSON_DIFF_INVALID, MD_JSON_DIFF_SHAPE, MD_JSON_DIFF_DUPLICATE_KEY,
    MD_JSON_DIFF_INPUT_LIMIT, MD_JSON_DIFF_PARSE_LIMIT, MD_JSON_DIFF_SCALAR_LIMIT,
    MD_JSON_DIFF_EXPONENT_LIMIT, MD_JSON_DIFF_NUMBER_LIMIT, MD_JSON_DIFF_DIFFERENCE_LIMIT,
    MD_JSON_DIFF_OUTPUT_LIMIT, MD_JSON_DIFF_NO_MEMORY
} MdJsonDiffStatus;

typedef enum { MD_JSON_CHANGE_ADDED, MD_JSON_CHANGE_REMOVED, MD_JSON_CHANGE_CHANGED } MdJsonChangeKind;
typedef struct {
    MdJsonChangeKind kind;
    const char *pointer;
    size_t pointer_bytes;
    bool has_left, has_right;
    MdJsonSpan left, right;
} MdJsonChange;

typedef struct { MdJsonSpan left, right; size_t count, fault; } MdJsonDiff;
typedef MdJsonDiffStatus (*MdJsonDiffVisit)(void *context, const MdJsonChange *change);

/* Compare one JSON wrapper with exactly the decoded members left and right.
   Raw spans are absolute offsets into source. The callback receives one
   borrowed RFC 6901 path whose explicit length includes any decoded NUL.
   Objects follow decoded key order and arrays follow index order.
   A missing side has no span, while a present null has its own raw range.
   A visitor may be NULL. On failure discard all visited changes. */
MdJsonDiffStatus md_json_diff(const char *source, size_t length, size_t begin, size_t end,
                             MdJsonDiffVisit visit, void *context, MdJsonDiff *out);

#endif
