#ifndef MD_CHAT_H
#define MD_CHAT_H

#include <stdbool.h>
#include <stddef.h>

#define MD_CHAT_RESULT_LIMIT 8

typedef enum {
    MD_CHAT_SUMMARY,
    MD_CHAT_EXTRACT,
    MD_CHAT_LINES
} MdChatOperation;

typedef enum {
    MD_CHAT_FOUND,
    MD_CHAT_NOT_FOUND,
    MD_CHAT_LIMIT,
    MD_CHAT_INVALID
} MdChatStatus;

typedef struct {
    size_t begin, end;
} MdChatSpan;

typedef struct {
    size_t count;
    bool more;
    MdChatSpan spans[MD_CHAT_RESULT_LIMIT];
} MdChatResult;

/* Select source ranges in document order, in UTF-8 byte units [begin,end).
   Topic is optional. A zero limit selects the operation's standard limit.
   This layer never rewrites source text or asserts claims found in it. */
MdChatStatus md_chat_select(MdChatOperation operation, const char *source, size_t length,
                            size_t begin, size_t end, const char *topic, size_t topic_length,
                            size_t limit, MdChatResult *out);

#endif
