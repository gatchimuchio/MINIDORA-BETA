#ifndef MINIDORA_WEB_CONTENT_H
#define MINIDORA_WEB_CONTENT_H

#include "web.h"

#define MD_WEB_SPAN_LIMIT 64
#define MD_WEB_CANDIDATE_LIMIT 8

typedef struct {
    size_t begin, end;
    size_t text_begin, text_end;
    size_t page_number;
} MdWebSpan;

typedef struct {
    char url[MD_WEB_URL_LIMIT + 1];
    char label[129], published[80];
    size_t begin, end;
    bool feed;
} MdWebCandidate;

typedef struct {
    char text[MD_WEB_BODY_LIMIT + 1];
    char published[41], version[65];
    size_t published_begin, published_end, version_begin, version_end;
    size_t text_size, span_count, candidate_count;
    MdWebSpan spans[MD_WEB_SPAN_LIMIT];
    MdWebCandidate candidates[MD_WEB_CANDIDATE_LIMIT];
    bool candidate_invalid, candidate_limit, candidate_feed_limit;
} MdWebContent;

/* A pure parser over a verified, complete entity. All source ranges use
   half-open byte offsets in the raw body. Candidate extraction never fetches. */
MdWebStatus md_web_content(const MdWebResult *response, const char *allowed_host,
                            MdWebContent *content);

#endif
