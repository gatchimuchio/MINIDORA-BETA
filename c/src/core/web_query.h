#ifndef MD_WEB_QUERY_H
#define MD_WEB_QUERY_H

#include "../internal.h"

typedef struct {
    MdWebMode mode;
    const char *url, *index_id;
    unsigned candidate, maximum_age;
    bool reuse, has_age;
} MdWebQuery;

/* Selection is either an HTTPS URL or a numbered member of an observation. */
bool md_web_query_read(const MdJson *json, int operation, MdWebQuery *query);
bool md_web_operation(const char *name);
bool md_web_clock(char stamp[21]);
bool md_web_stamp_valid(const char *stamp);
bool md_web_fresh(const char *recorded, const char *evaluated, unsigned maximum);

#endif
