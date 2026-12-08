#ifndef MD_WEB_QUERY_H
#define MD_WEB_QUERY_H

#include "../internal.h"

typedef struct {
    MdWebMode mode;
    const char *url, *index_id, *previous_id;
    unsigned candidate, maximum_age;
    bool reuse, has_age, latest_catalog, next_direct;
} MdWebQuery;

/* A source selector names a URL, a discovery result or the next ordered URL. */
bool md_web_query_read(const MdJson *json, int operation, MdWebQuery *query);
bool md_web_operation(const char *name);
bool md_web_clock(char stamp[21]);
bool md_web_unix_seconds(const char *stamp, int64_t *seconds);
bool md_web_publication_time(const char *stamp, int64_t *seconds);
bool md_web_feed_time(const char *stamp, int64_t *seconds);
bool md_web_stamp_from_seconds(int64_t seconds, char stamp[21]);
bool md_web_japan_day(const char *iso_date, int64_t *day);
bool md_web_stamp_valid(const char *stamp);
bool md_web_fresh(const char *recorded, const char *evaluated, unsigned maximum);

/* Compute the normalized observation and deadline from the received header.
   A zero deadline denotes no finite timestamp. */
MdWebRetryHeader md_web_retry_observe(const MdWebResult *response, int64_t *due);
MdWebRetryHeader md_web_redirect_wait(const MdWebResult *response, int64_t *due);
bool md_web_write_retry_reference(MdWriter *writer, const MdWebRetryReference *retry,
                                  const char *target);
bool md_web_read_retry_reference(const MdJson *json, int body, MdWebRetryReference *retry);

#endif
