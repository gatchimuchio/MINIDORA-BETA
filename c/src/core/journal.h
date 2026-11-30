#ifndef MD_JOURNAL_H
#define MD_JOURNAL_H

#include <stdbool.h>

typedef struct MdJournal MdJournal;

/* Each callback receives one full group. It must validate types, scope,
 * references and the terminal state delta before exposing recovered state.
 * An effect receipt is passed as decision with origin/request/delta null.
 * The strings belong to replay and are valid only during the callback. */
typedef bool (*MdJournalReplay)(void *context, const char *origin,
                                const char *request, const char *decision,
                                const char *delta);

MdJournal *md_journal_open(const char *utf8_path);

/* A journal must replay successfully once, including an empty journal,
 * before append. A false return can follow a valid committed prefix. */
bool md_journal_replay(MdJournal *journal, MdJournalReplay callback,
                       void *context);

/* Append the caller's validated records, with the state delta last. False
 * never authorizes success; an I/O error disables further appends. */
bool md_journal_append(MdJournal *journal, const char *origin,
                       const char *request, const char *decision,
                       const char *delta);

bool md_journal_append_receipt(MdJournal *journal, const char *receipt);

void md_journal_close(MdJournal *journal);

#endif
