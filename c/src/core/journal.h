#ifndef MD_JOURNAL_H
#define MD_JOURNAL_H

#include <stdbool.h>
#include <stddef.h>

typedef struct MdJournal MdJournal;
typedef enum { MD_JOURNAL_BLOB_GENERIC, MD_JOURNAL_BLOB_WAV } MdJournalBlobKind;
typedef struct { const void *data; size_t size; MdJournalBlobKind kind; } MdJournalBlob;

/* Each callback receives one full group. It must validate types, scope,
 * references and the terminal state delta before exposing recovered state.
 * An effect receipt is passed as decision with origin/request/delta null.
 * Replay-owned data is valid only during the callback; delta may contain
 * binary entity bytes, whose exact length is delta_bytes. */
typedef bool (*MdJournalReplay)(void *context, const char *origin,
                                const char *request, const char *decision,
                                const char *delta,size_t delta_bytes,const MdJournalBlob *blob);

MdJournal *md_journal_open(const char *utf8_path);
MdJournal *md_journal_open_existing(const char *utf8_path);
bool md_journal_is_sqlite(const char *utf8_path);
/* Wait for an active writer to release its turn; set contended on a real lock collision. */
MdJournal *md_journal_open_request(const char *utf8_path,bool existing_only,bool *contended);
bool md_journal_append_admission(MdJournal *journal,const char *record,bool ends_request);

/* Immutable bytes up to the selected complete turn, including its receipts. */
char *md_journal_prefix(MdJournal *journal, size_t turn, size_t *length);
bool md_journal_result(MdJournal *journal, size_t turn, char *origin, char *decision);
bool md_journal_turn(MdJournal *journal,size_t turn,char *origin,char *request,char *decision,char *delta);
bool md_journal_publish_snapshot(const char *path, const char *bytes, size_t length,
                             const char *marker);
char *md_journal_read_snapshot(const char *path,size_t limit,size_t *bytes);

/* A journal must replay successfully once, including an empty journal,
 * before append. A false return can follow a valid committed prefix. */
bool md_journal_replay(MdJournal *journal, MdJournalReplay callback,
                       void *context);
bool md_journal_replay_prefix(const char *bytes, size_t length, MdJournalReplay callback,
                              void *context);

/* Append the caller's validated records, with the state delta last. False
 * never authorizes success; an I/O error disables further appends. */
bool md_journal_append(MdJournal *journal, const char *origin,
                       const char *request, const char *decision,
                       const char *delta);
bool md_journal_append_blob(MdJournal *journal, const char *origin,
                            const char *request, const char *decision,
                            const char *delta, const MdJournalBlob *blob);

/* Replay supplies the complete logical web receipt as decision. If the
 * entity is stored in segments, replay supplies its exact bytes and length. */
bool md_journal_append_web_receipt(MdJournal *journal, const char *receipt,
                                   const char *entity, size_t bytes);
bool md_journal_append_receipt(MdJournal *journal, const char *receipt);
bool md_journal_frame_digest(const char *a,const char *b,const char *c,const char *d,char digest[65]);
/* Under the actor writer lease, examine a case's immutable four-record turn
 * without acquiring a second writer. 0 means a complete prefix lacks that
 * turn, 1 matches, -1 means unreadable, malformed or mismatched. */
int md_journal_probe_frames(const char *path,const char *const *digests,size_t turns);

void md_journal_close(MdJournal *journal);

#endif
