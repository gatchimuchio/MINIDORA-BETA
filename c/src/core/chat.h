#ifndef MD_CHAT_H
#define MD_CHAT_H

#include <stdbool.h>
#include <stddef.h>

#define MD_CHAT_RESULT_LIMIT 8
#define MD_CHAT_PASSAGE_LIMIT 128
enum { MD_CHAT_SEMANTIC_ROLE_LIMIT = 8 };

typedef enum {
    MD_CHAT_SUMMARY,
    MD_CHAT_EXTRACT,
    MD_CHAT_LINES,
    MD_CHAT_ORGANIZE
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

typedef struct {
    MdChatResult selected;
    size_t equivalent_count[MD_CHAT_RESULT_LIMIT];
    MdChatSpan equivalents[MD_CHAT_PASSAGE_LIMIT];
} MdChatSummary;

/* Select source ranges in document order, in UTF-8 byte units [begin,end).
   Topic is optional. A zero limit selects the operation's standard limit.
   This layer never rewrites source text or asserts claims found in it. */
MdChatStatus md_chat_select(MdChatOperation operation, const char *source, size_t length,
                            size_t begin, size_t end, const char *topic, size_t topic_length,
                            size_t limit, MdChatResult *out);

/* Select across accepted source ranges without making their gaps readable. */
MdChatStatus md_chat_select_ranges(MdChatOperation operation, const char *source, size_t length,
                                   const MdChatSpan *ranges, size_t range_count,
                                   const char *topic, size_t topic_length, size_t limit,
                                   MdChatResult *out);

typedef bool (*MdChatVisitPassage)(void *context, MdChatSpan span);

/* Visit every complete source passage in order without a result-count cap.
   Validate the source and return false on malformed grouping or visitor failure. */
bool md_chat_each_passage(const char *source, size_t bytes, MdChatVisitPassage visit, void *context);

/* Use proven equal declarative content and polarity within one scope to keep distinct units.
   Equivalents are packed in selected order, then source order within a group.
   Counts exclude the selected range itself. More means another matching unit
   remains. Every range is in the same source and within [begin,end). */
MdChatStatus md_chat_summarize_semantic(const char *source, size_t length, size_t begin, size_t end,
                                       const char *topic, size_t topic_length, size_t limit,
                                       MdChatSummary *out);

/* Two or more line breaks across a known UTF-8 range delimit paragraphs.
   CRLF counts as a single break. */
bool md_chat_paragraph_break(const char *source, size_t begin, size_t end);

/* A source gap preserves discourse only when it has no omitted passage and no paragraph boundary. */
bool md_chat_source_gap_clear(const char *source, size_t length, size_t begin, size_t end);

#endif
