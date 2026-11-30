#ifndef _WIN32
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE
#endif
#endif

#include "journal.h"
#include "../md.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

enum { GROUP_LIMIT = 128, RECEIPT_LIMIT = GROUP_LIMIT * 2,
       RECORDS_PER_GROUP = 4, READ_BUFFER_SIZE = 4096 };
static const char receipt_prefix[] = "{\"版\":1,\"種別\":\"作用結果\",";

struct MdJournal {
#ifdef _WIN32
    HANDLE file;
#else
    int file;
    int new_parent;
#endif
    size_t groups;
    size_t receipts;
    size_t bytes;
    bool replay_started;
    bool append_allowed;
};

#ifdef _WIN32
static bool open_file(MdJournal *journal, const char *path)
{
    int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path,
                                     -1, NULL, 0);
    if (length <= 0) {
        return false;
    }
    wchar_t *wide = malloc((size_t)length * sizeof(*wide));
    if (wide == NULL) {
        return false;
    }
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide,
                            length) != length) {
        free(wide);
        return false;
    }
    HANDLE file = CreateFileW(wide, GENERIC_READ | GENERIC_WRITE,
                              FILE_SHARE_READ, NULL, OPEN_ALWAYS,
                              FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    free(wide);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    BY_HANDLE_FILE_INFORMATION info;
    if (GetFileType(file) != FILE_TYPE_DISK ||
        !GetFileInformationByHandle(file, &info) ||
        (info.dwFileAttributes &
         (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) != 0) {
        CloseHandle(file);
        return false;
    }
    journal->file = file;
    return true;
}

static bool read_file(MdJournal *journal, unsigned char *data, size_t capacity,
                      size_t *amount)
{
    DWORD got;
    if (!ReadFile(journal->file, data, (DWORD)capacity, &got, NULL)) {
        return false;
    }
    *amount = (size_t)got;
    return true;
}

static bool write_file(MdJournal *journal, const char *data, size_t length)
{
    while (length != 0) {
        DWORD amount;
        if (!WriteFile(journal->file, data, (DWORD)length, &amount, NULL) ||
            amount == 0) {
            return false;
        }
        data += (size_t)amount;
        length -= (size_t)amount;
    }
    return true;
}

static bool file_size_matches(MdJournal *journal, size_t expected)
{
    LARGE_INTEGER size;
    return GetFileSizeEx(journal->file, &size) && size.QuadPart >= 0 &&
           (uint64_t)size.QuadPart == (uint64_t)expected;
}

static bool sync_file(MdJournal *journal)
{
    return FlushFileBuffers(journal->file) != 0;
}

static void close_file(MdJournal *journal)
{
    CloseHandle(journal->file);
}
#else
static bool same_file(const struct stat *first, const struct stat *second)
{
    return first->st_dev == second->st_dev && first->st_ino == second->st_ino;
}

static bool lock_writer(int fd)
{
    /* A description-scoped lock also rejects a second open in this process.
     * Other POSIX writers must cooperate with the same advisory lock. */
    int status;
    do {
        status = flock(fd, LOCK_EX | LOCK_NB);
    } while (status < 0 && errno == EINTR);
    return status == 0;
}

static bool open_file(MdJournal *journal, const char *path)
{
    char *copy = strdup(path);
    if (copy == NULL) {
        return false;
    }
    const char *directory = ".";
    const char *name = copy;
    char *slash = strrchr(copy, '/');
    if (slash != NULL) {
        directory = slash == copy ? "/" : copy;
        name = slash + 1;
        *slash = '\0';
    }

    int parent = open(directory, O_RDONLY | O_CLOEXEC | O_DIRECTORY);
    if (parent < 0 || *name == '\0') {
        if (parent >= 0) {
            close(parent);
        }
        free(copy);
        return false;
    }

    struct stat existing;
    bool create = false;
    if (fstatat(parent, name, &existing, AT_SYMLINK_NOFOLLOW) < 0) {
        if (errno != ENOENT) {
            close(parent);
            free(copy);
            return false;
        }
        create = true;
    } else if (!S_ISREG(existing.st_mode)) {
        close(parent);
        free(copy);
        return false;
    }

    int flags = O_RDWR | O_APPEND | O_CLOEXEC | O_NONBLOCK;
#ifdef O_NOFOLLOW
    flags |= O_NOFOLLOW;
#endif
    if (create) {
        flags |= O_CREAT | O_EXCL;
    }
    int file = openat(parent, name, flags, 0600);
    struct stat opened;
    struct stat named;
    bool ok = file >= 0 &&
              fstat(file, &opened) == 0 &&
              S_ISREG(opened.st_mode) &&
              (create || same_file(&opened, &existing)) &&
              lock_writer(file) &&
              fstatat(parent, name, &named, AT_SYMLINK_NOFOLLOW) == 0 &&
              S_ISREG(named.st_mode) &&
              same_file(&opened, &named);
    free(copy);
    if (!ok) {
        if (file >= 0) {
            close(file);
        }
        close(parent);
        return false;
    }

    journal->file = file;
    journal->new_parent = create ? parent : -1;
    if (!create) {
        close(parent);
    }
    return true;
}

static bool read_file(MdJournal *journal, unsigned char *data, size_t capacity,
                      size_t *amount)
{
    ssize_t count;
    do {
        count = read(journal->file, data, capacity);
    } while (count < 0 && errno == EINTR);
    if (count < 0) {
        return false;
    }
    *amount = (size_t)count;
    return true;
}

static bool write_file(MdJournal *journal, const char *data, size_t length)
{
    while (length != 0) {
        ssize_t amount = write(journal->file, data, length);
        if (amount < 0 && errno == EINTR) {
            continue;
        }
        if (amount <= 0) {
            return false;
        }
        data += (size_t)amount;
        length -= (size_t)amount;
    }
    return true;
}

static bool file_size_matches(MdJournal *journal, size_t expected)
{
    struct stat info;
    return fstat(journal->file, &info) == 0 &&
           info.st_size == (off_t)expected;
}

static bool sync_fd(int fd)
{
    int result;
    do {
        result = fsync(fd);
    } while (result < 0 && errno == EINTR);
    return result == 0;
}

static bool sync_file(MdJournal *journal)
{
    if (!sync_fd(journal->file)) {
        return false;
    }
    if (journal->new_parent >= 0) {
        if (!sync_fd(journal->new_parent)) {
            return false;
        }
        close(journal->new_parent);
        journal->new_parent = -1;
    }
    return true;
}

static void close_file(MdJournal *journal)
{
    if (journal->new_parent >= 0) {
        close(journal->new_parent);
    }
    close(journal->file);
}
#endif

typedef struct {
    MdJournal *journal;
    unsigned char buffer[READ_BUFFER_SIZE];
    size_t used;
    size_t next;
    size_t consumed;
} Reader;

enum { READ_EOF = -1, READ_ERROR = -2 };

static int next_byte(Reader *reader)
{
    if (reader->next == reader->used) {
        if (!read_file(reader->journal, reader->buffer, sizeof(reader->buffer),
                       &reader->used)) {
            return READ_ERROR;
        }
        if (reader->used == 0) {
            return READ_EOF;
        }
        reader->next = 0;
    }
    ++reader->consumed;
    return reader->buffer[reader->next++];
}

typedef enum { LINE_COMPLETE, LINE_EOF, LINE_INVALID } LineStatus;

static LineStatus read_line(Reader *reader, char *line)
{
    size_t length = 0;
    for (;;) {
        int byte = next_byte(reader);
        if (byte == READ_EOF && length == 0) {
            return LINE_EOF;
        }
        if (byte == '\n' && length != 0) {
            line[length] = '\0';
            return LINE_COMPLETE;
        }
        if (byte < 0 || byte == '\0' || byte == '\r' || byte == '\n' ||
            length == (size_t)MD_RECORD_LIMIT) {
            return LINE_INVALID;
        }
        line[length++] = (char)byte;
    }
}

MdJournal *md_journal_open(const char *utf8_path)
{
    if (utf8_path == NULL || *utf8_path == '\0') {
        return NULL;
    }
    MdJournal *journal = calloc(1, sizeof(*journal));
    if (journal != NULL && !open_file(journal, utf8_path)) {
        free(journal);
        journal = NULL;
    }
    return journal;
}

static bool finish_replay(MdJournal *journal, size_t consumed)
{
    if (!file_size_matches(journal, consumed)) {
        return false;
    }
    journal->bytes = consumed;
    journal->append_allowed = true;
    return true;
}

bool md_journal_replay(MdJournal *journal, MdJournalReplay callback,
                       void *context)
{
    if (journal == NULL || callback == NULL || journal->replay_started) {
        return false;
    }
    journal->replay_started = true;
    Reader reader = {0};
    reader.journal = journal;
    char lines[RECORDS_PER_GROUP][MD_RECORD_LIMIT + 1];

    for (;;) {
        LineStatus first = read_line(&reader,lines[0]);
        if (first == LINE_EOF) return finish_replay(journal,reader.consumed);
        if (first != LINE_COMPLETE) return false;
        if (!strncmp(lines[0],receipt_prefix,sizeof(receipt_prefix)-1)) {
            if (journal->receipts >= RECEIPT_LIMIT ||
                !callback(context,NULL,NULL,lines[0],NULL)) return false;
            ++journal->receipts;
            continue;
        }
        if (journal->groups >= GROUP_LIMIT) return false;
        for (size_t i = 1; i < RECORDS_PER_GROUP; ++i)
            if (read_line(&reader,lines[i]) != LINE_COMPLETE) return false;
        if (!callback(context,lines[0],lines[1],lines[2],lines[3])) return false;
        ++journal->groups;
    }
}

static bool record_length(const char *record, size_t *length)
{
    if (record == NULL || *record == '\0') {
        return false;
    }
    for (size_t i = 0; i <= (size_t)MD_RECORD_LIMIT; ++i) {
        if (record[i] == '\0') {
            *length = i;
            return true;
        }
        if (record[i] == '\r' || record[i] == '\n') {
            return false;
        }
    }
    return false;
}

static bool append_frame(MdJournal *journal, const char *const *records, size_t count)
{
    if (journal == NULL || !journal->append_allowed) return false;

    char frame[RECORDS_PER_GROUP * (MD_RECORD_LIMIT + 1)];
    size_t offset = 0;
    for (size_t i = 0; i < count; ++i) {
        size_t length;
        if (!record_length(records[i], &length)) {
            return false;
        }
        memcpy(frame + offset, records[i], length);
        offset += length;
        frame[offset++] = '\n';
    }

    if (!file_size_matches(journal, journal->bytes) ||
        !write_file(journal, frame, offset) ||
        !sync_file(journal) ||
        !file_size_matches(journal, journal->bytes + offset)) {
        journal->append_allowed = false;
        return false;
    }
    journal->bytes += offset;
    return true;
}

bool md_journal_append(MdJournal *journal, const char *origin, const char *request,
                       const char *decision, const char *delta)
{
    const char *records[] = {origin,request,decision,delta};
    if (!journal || journal->groups >= GROUP_LIMIT ||
        !append_frame(journal,records,RECORDS_PER_GROUP)) return false;
    ++journal->groups;
    return true;
}

bool md_journal_append_receipt(MdJournal *journal, const char *receipt)
{
    if (!journal || journal->receipts >= RECEIPT_LIMIT || !receipt ||
        strncmp(receipt,receipt_prefix,sizeof(receipt_prefix)-1) ||
        !append_frame(journal,&receipt,1)) return false;
    ++journal->receipts;
    return true;
}

void md_journal_close(MdJournal *journal)
{
    if (journal != NULL) {
        close_file(journal);
        free(journal);
    }
}
