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
#include "../input/web.h"
#include "minidora.h"
#include "../common/artifact.h"
#include "effect.h"

#include <stdint.h>
#include <stdio.h>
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
#include <time.h>
#include <unistd.h>
#endif

enum { GROUP_LIMIT = 128, RECEIPT_LIMIT = GROUP_LIMIT * 2,
       RECORDS_PER_GROUP = 4, READ_BUFFER_SIZE = 4096 };
static const char receipt_prefix[] = "{\"版\":1,\"種別\":\"作用結果\",";
static const char fork_prefix[] = "{\"版\":1,\"種別\":\"会話分岐\",";
static const char admission_prefix[] = "{\"版\":1,\"種別\":\"入力受付\",";

struct MdJournal {
#ifdef _WIN32
    HANDLE file;
#else
    int file;
    int new_parent;
#endif
    size_t groups;
    size_t starts[GROUP_LIMIT], ends[GROUP_LIMIT], forks;
    const char *memory;
    size_t memory_size, memory_pos;
    size_t receipts;
    size_t bytes;
    bool replay_started, busy;
    bool append_allowed, observing;
};

#ifdef _WIN32
static bool observe_size(const char *path,size_t *bytes) {
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,NULL,0);
    wchar_t *wide=n>0?malloc((size_t)n*sizeof *wide):NULL;
    if (!wide) return false;
    bool encoded=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,wide,n)==n;
    HANDLE handle=encoded?CreateFileW(wide,FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                                      NULL,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,NULL):INVALID_HANDLE_VALUE;
    DWORD error=handle==INVALID_HANDLE_VALUE?GetLastError():ERROR_SUCCESS;
    free(wide);
    if (handle==INVALID_HANDLE_VALUE) { *bytes=0;return encoded && error==ERROR_FILE_NOT_FOUND; }
    BY_HANDLE_FILE_INFORMATION data={0};
    bool regular=GetFileType(handle)==FILE_TYPE_DISK && GetFileInformationByHandle(handle,&data) &&
                 !(data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));
    CloseHandle(handle);
    if (!regular) return false;
    uint64_t size=((uint64_t)data.nFileSizeHigh<<32)|data.nFileSizeLow;
    if (size>SIZE_MAX) return false;
    *bytes=(size_t)size;return true;
}

static bool open_file(MdJournal *journal, const char *path, bool existing_only)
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
    HANDLE file = CreateFileW(wide, journal->observing ? GENERIC_READ : GENERIC_READ | GENERIC_WRITE,
                              journal->observing ? FILE_SHARE_READ|FILE_SHARE_WRITE : FILE_SHARE_READ,
                              NULL, existing_only ? OPEN_EXISTING : OPEN_ALWAYS,
                              FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (file == INVALID_HANDLE_VALUE) journal->busy = GetLastError() == ERROR_SHARING_VIOLATION;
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
static bool observe_size(const char *path,size_t *bytes) {
    struct stat info;
    if (lstat(path,&info)) { *bytes=0;return errno==ENOENT; }
    if (!S_ISREG(info.st_mode) || info.st_size<0 || (uintmax_t)info.st_size>SIZE_MAX) return false;
    *bytes=(size_t)info.st_size;return true;
}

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

static bool open_file(MdJournal *journal, const char *path, bool existing_only)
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
        if (errno != ENOENT || existing_only) {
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

    int flags = (journal->observing ? O_RDONLY : O_RDWR | O_APPEND) | O_CLOEXEC | O_NONBLOCK;
#ifdef O_NOFOLLOW
    flags |= O_NOFOLLOW;
#endif
    if (create) {
        flags |= O_CREAT | O_EXCL;
    }
    int file = openat(parent, name, flags, 0600);
    if (file < 0 && create && errno == EEXIST) journal->busy = true;
    struct stat opened;
    struct stat named;
    bool ok = file >= 0 &&
              fstat(file, &opened) == 0 &&
              S_ISREG(opened.st_mode) &&
              (create || same_file(&opened, &existing)) &&
              fstatat(parent, name, &named, AT_SYMLINK_NOFOLLOW) == 0 &&
              S_ISREG(named.st_mode) &&
              same_file(&opened, &named);
    if (ok && !journal->observing && !lock_writer(file)) {
        journal->busy = errno == EWOULDBLOCK || errno == EAGAIN;
        ok = false;
    }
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
        if (reader->journal->memory) {
            MdJournal *j=reader->journal;
            size_t remaining=j->memory_size-j->memory_pos;
            reader->used=remaining<sizeof(reader->buffer) ? remaining : sizeof(reader->buffer);
            memcpy(reader->buffer,j->memory+j->memory_pos,reader->used);
            j->memory_pos+=reader->used;
        } else if (!read_file(reader->journal, reader->buffer, sizeof(reader->buffer),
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

static MdJournal *open_journal(const char *utf8_path, bool existing_only,bool *collision)
{
    if (utf8_path == NULL || *utf8_path == '\0' || md_journal_is_sqlite(utf8_path)) {
        return NULL;
    }
    MdJournal *journal = calloc(1, sizeof(*journal));
    size_t initial=0;
    bool observed=collision && observe_size(utf8_path,&initial);
    if (collision) *collision=false;
    if (journal != NULL) {
        for (unsigned tries=0;;++tries) {
            journal->busy=false;
            if (open_file(journal,utf8_path,existing_only)) {
                if (observed) *collision=!file_size_matches(journal,initial);
                break;
            }
            if (!collision || !journal->busy || tries>=600u) { free(journal);return NULL; }
            *collision=true;
#ifdef _WIN32
            Sleep(50);
#else
            struct timespec delay={0,50000000L};
            while (nanosleep(&delay,&delay) && errno==EINTR) {}
#endif
        }
    }
    return journal;
}

MdJournal *md_journal_open(const char *utf8_path) { return open_journal(utf8_path,false,NULL); }
MdJournal *md_journal_open_existing(const char *utf8_path) { return open_journal(utf8_path,true,NULL); }
MdJournal *md_journal_open_request(const char *path,bool existing,bool *collision) {
    return open_journal(path,existing,collision);
}

static bool sqlite_header_at(const char *path)
{
    MdJournal *reader=calloc(1,sizeof *reader);
    if (!reader) return false;
    reader->observing=true;
    if (!open_file(reader,path,true)) { free(reader); return false; }
    unsigned char header[16];
    size_t amount=0;
    bool read=read_file(reader,header,sizeof header,&amount);
    md_journal_close(reader);
    return read && amount==sizeof header && !memcmp(header,"SQLite format 3\0",sizeof header);
}

static bool regular_file_at(const char *path)
{
    MdJournal *reader=calloc(1,sizeof *reader);
    if (!reader) return false;
    reader->observing=true;
    if (!open_file(reader,path,true)) { free(reader);return false; }
    md_journal_close(reader);
    return true;
}

static bool sqlite_name(const char *path)
{
    size_t length=strlen(path);
    static const char suffix[]=".sqlite3";
    return length>=sizeof suffix-1u &&
           !memcmp(path+length-(sizeof suffix-1u),suffix,sizeof suffix-1u);
}

bool md_journal_is_sqlite(const char *path)
{
    if (!path || !*path) return false;
    if (sqlite_header_at(path) || sqlite_name(path)) return true;

    /* Rust stores the database under a state root; C callers may pass either
       that root or the database file itself. Probe the conventional child
       read-only. Its reserved name protects a damaged database from being
       mistaken for a writable JSONL journal. */
    size_t length=strlen(path);
    bool separator=path[length-1u]!='/' && path[length-1u]!='\\';
    static const char child[]="state.sqlite3";
    if (length>SIZE_MAX-sizeof child-(separator?1u:0u)) return false;
    size_t size=length+(separator?1u:0u)+sizeof child;
    char *candidate=malloc(size);
    if (!candidate) return false;
    memcpy(candidate,path,length);
    size_t at=length;
    if (separator) candidate[at++]='/';
    memcpy(candidate+at,child,sizeof child);
    bool found=sqlite_header_at(candidate) || regular_file_at(candidate);
    free(candidate);
    return found;
}

static bool finish_replay(MdJournal *journal, size_t consumed)
{
    if (journal->memory ? journal->memory_size != consumed : !file_size_matches(journal, consumed)) {
        return false;
    }
    journal->bytes = consumed;
    journal->append_allowed = true;
    return true;
}

/* Read from the locked file, preserving the buffered replay/append cursor. */
static bool copy_range(MdJournal *journal, size_t offset, char *out, size_t length)
{
    if (journal->memory) {
        if (offset>journal->memory_size || length>journal->memory_size-offset) return false;
        memcpy(out,journal->memory+offset,length);
        return true;
    }
#ifdef _WIN32
    LARGE_INTEGER zero = {0}, current, start;
    start.QuadPart = (LONGLONG)offset;
    if (!SetFilePointerEx(journal->file,zero,&current,FILE_CURRENT) ||
        !SetFilePointerEx(journal->file,start,NULL,FILE_BEGIN)) return false;
    size_t copied = 0;
    while (copied < length) {
        size_t count;
        if (!read_file(journal,(unsigned char *)out+copied,length-copied,&count) || !count) break;
        copied += count;
    }
    return SetFilePointerEx(journal->file,current,NULL,FILE_BEGIN) && copied == length;
#else
    for (size_t copied=0; copied < length;) {
        ssize_t count = pread(journal->file,out+copied,length-copied,(off_t)(offset+copied));
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return false;
        copied += (size_t)count;
    }
    return true;
#endif
}

char *md_journal_prefix(MdJournal *journal, size_t turn, size_t *length)
{
    if (!journal || !turn || turn > journal->groups || !length) return NULL;
    *length = journal->ends[turn-1];
    char *copy = malloc(*length);
    if (copy && !copy_range(journal,0,copy,*length)) { free(copy); return NULL; }
    return copy;
}

bool md_journal_turn(MdJournal *journal,size_t turn,char *origin,char *request,char *decision,char *delta)
{
    if (!journal || !turn || turn > journal->groups || !origin || !decision) return false;
    char frame[RECORDS_PER_GROUP*(MD_RECORD_LIMIT+1)];
    size_t start = journal->starts[turn-1];
    size_t length = journal->ends[turn-1]-start;
    if (length > sizeof frame) length = sizeof frame;
    if (!copy_range(journal,start,frame,length)) return false;
    const char *p=frame, *end=frame+length;
    char *fields[]={origin,request,decision,delta};
    for (unsigned i=0; i<RECORDS_PER_GROUP; ++i) {
        const char *next=memchr(p,'\n',(size_t)(end-p));
        if (!next || (size_t)(next-p)>MD_RECORD_LIMIT) return false;
        if (fields[i]) {
            char *out=fields[i];
            memcpy(out,p,(size_t)(next-p));
            out[next-p]='\0';
        }
        p=next+1;
    }
    return true;
}

bool md_journal_result(MdJournal *journal,size_t turn,char *origin,char *decision) {
    return md_journal_turn(journal,turn,origin,NULL,decision,NULL);
}

static const char segment_prefix[] = "{\"ウェブ原文断片\":\"";
static const char receipt_segment_prefix[] = "{\"ウェブ受領断片\":\"";
enum { RECEIPT_SEAL_CAP = 160 };
static const char binary_prefix[] = "{\"添付資材断片\":\"";
static const char wave_prefix[] = "{\"音声出力断片\":\"";

/* Decode a text or binary segment run, leaving the first following record in
 * line. Completeness is checked by the enclosing record and its digest. */
static bool read_segments(Reader *reader,char *line,const char *prefix,
                          char **data,size_t limit,size_t *bytes,size_t *record_start)
{
    const size_t start = strlen(prefix);
    size_t used = 0, chunk = MD_ARTIFACT_LIMIT, capacity = 0;
    do {
        size_t length = strlen(line);
        if (used==limit || chunk!=MD_ARTIFACT_LIMIT || length<=start+2u ||
            strcmp(line+length-2u,"\"}")) return false;
        size_t remaining=limit-used;
        size_t needed=used+(remaining<MD_ARTIFACT_LIMIT ? remaining : MD_ARTIFACT_LIMIT);
        if (needed>capacity) {
            size_t next=capacity>limit/2u ? limit : capacity*2u;
            if (next<needed) next=needed;
            char *grown=realloc(*data,next+1u);
            if (!grown) return false;
            *data=grown;
            capacity=next;
        }
        if (!md_artifact_decode(line+start,length-start-2u,*data+used,capacity-used,&chunk))
            return false;
        used += chunk;
        *record_start = reader->consumed;
        if (read_line(reader,line) != LINE_COMPLETE) return false;
    } while (!strncmp(line,prefix,start));
    *bytes = used;
    return true;
}

static bool seal_receipt(const char *receipt,size_t bytes,char seal[RECEIPT_SEAL_CAP])
{
    char digest[65];
    if (!md_artifact_sha256(receipt,bytes,digest)) return false;
    int used=snprintf(seal,RECEIPT_SEAL_CAP,
                      "{\"ウェブ受領バイト数\":%zu,\"ウェブ受領SHA256\":\"%s\"}",bytes,digest);
    return used>0 && (size_t)used<RECEIPT_SEAL_CAP;
}

static bool replay_segmented_receipt(Reader *reader,char *line,MdJournalReplay callback,void *context)
{
    char *entity=NULL, *receipt=NULL;
    const char *wire=line;
    size_t bytes=0, entity_bytes=0, start;
    bool valid=false;
    if (!strncmp(line,segment_prefix,sizeof segment_prefix-1u)) {
        if (!read_segments(reader,line,segment_prefix,&entity,MD_WEB_ENTITY_LIMIT,&bytes,&start) ||
            !bytes) goto done;
        entity_bytes=bytes;
        entity[bytes]='\0';
    }
    if (!strncmp(line,receipt_segment_prefix,sizeof receipt_segment_prefix-1u)) {
        char seal[RECEIPT_SEAL_CAP];
        if (!read_segments(reader,line,receipt_segment_prefix,&receipt,MD_WEB_RECEIPT_LIMIT,&bytes,&start) ||
            bytes<=MD_RECORD_LIMIT || memcmp(receipt,receipt_prefix,sizeof receipt_prefix-1u) ||
            memchr(receipt,0,bytes) || memchr(receipt,'\r',bytes) || memchr(receipt,'\n',bytes) ||
            !seal_receipt(receipt,bytes,seal) || strcmp(line,seal)) goto done;
        receipt[bytes]='\0';
        wire=receipt;
    } else if (strncmp(line,receipt_prefix,sizeof receipt_prefix-1u)) goto done;
    bool pdf=strstr(wire,"\"資料種別\":\"application/pdf\"")!=NULL &&
             strstr(wire,"\"受領原文分割\":true")!=NULL;
    if ((pdf && !entity) || (!pdf && entity && (entity_bytes<=MD_WEB_BODY_LIMIT || memchr(entity,0,entity_bytes)))) goto done;
    valid=callback(context,NULL,NULL,wire,entity,entity_bytes,NULL);
done:
    free(receipt);
    free(entity);
    return valid;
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
        size_t begin = reader.consumed;
        LineStatus first = read_line(&reader,lines[0]);
        if (first == LINE_EOF) return finish_replay(journal,reader.consumed);
        if (first != LINE_COMPLETE) return false;
        if (!strncmp(lines[0],admission_prefix,sizeof admission_prefix-1)) {
            if (!callback(context,NULL,lines[0],NULL,NULL,0,NULL)) return false;
            if (journal->groups && strstr(lines[0],",\"結果SHA256\":"))
                journal->ends[journal->groups-1]=reader.consumed;
            continue;
        }
        if (!strncmp(lines[0],fork_prefix,sizeof(fork_prefix)-1)) {
            if (!journal->groups || journal->forks >= GROUP_LIMIT ||
                journal->ends[journal->groups-1] != begin) return false;
            size_t size;
            char hash[65];
            char *prefix=md_journal_prefix(journal,journal->groups,&size);
            bool valid=prefix && md_artifact_sha256(prefix,size,hash) &&
                       callback(context,NULL,hash,lines[0],NULL,0,NULL);
            free(prefix);
            if (!valid) return false;
            ++journal->forks;
            continue;
        }
        if (!strncmp(lines[0],segment_prefix,sizeof segment_prefix-1u) ||
            !strncmp(lines[0],receipt_segment_prefix,sizeof receipt_segment_prefix-1u)) {
            if (journal->receipts >= RECEIPT_LIMIT ||
                !replay_segmented_receipt(&reader,lines[0],callback,context))
                return false;
            ++journal->receipts;
            if (journal->groups) journal->ends[journal->groups-1u] = reader.consumed;
            continue;
        }
        if (!strncmp(lines[0],receipt_prefix,sizeof(receipt_prefix)-1)) {
            if (journal->receipts >= RECEIPT_LIMIT ||
                !callback(context,NULL,NULL,lines[0],NULL,0,NULL)) return false;
            ++journal->receipts;
            if (journal->groups) journal->ends[journal->groups-1] = reader.consumed;
            continue;
        }
        if (journal->groups >= GROUP_LIMIT) return false;
        char *data = NULL;
        MdJournalBlob blob = {0};
        bool valid = true;
        bool wave = !strncmp(lines[0],wave_prefix,sizeof wave_prefix-1u);
        if (wave || !strncmp(lines[0],binary_prefix,sizeof binary_prefix-1u)) {
            const char *prefix = wave ? wave_prefix : binary_prefix;
            size_t limit = wave ? MD_WAVE_OUTPUT_LIMIT : MD_STRUCTURED_REPORT_LIMIT;
            valid = read_segments(&reader,lines[0],prefix,&data,limit,&blob.size,&begin);
            if (valid && wave) {
                valid = md_artifact_valid(MD_ARTIFACT_WAV,data,blob.size);
                blob.kind = MD_JOURNAL_BLOB_WAV;
            }
            blob.data = data;
        }
        for (size_t i=1; valid && i<RECORDS_PER_GROUP; ++i)
            valid = read_line(&reader,lines[i]) == LINE_COMPLETE;
        if (valid) valid = callback(context,lines[0],lines[1],lines[2],lines[3],
                                    strlen(lines[3]),data ? &blob : NULL);
        free(data);
        if (!valid) return false;
        journal->starts[journal->groups] = begin;
        journal->ends[journal->groups] = reader.consumed;
        ++journal->groups;
    }
}

bool md_journal_replay_prefix(const char *bytes, size_t length, MdJournalReplay callback,void *context)
{
    if (!bytes || !length) return false;
    MdJournal memory={0};
    memory.memory=bytes;
    memory.memory_size=length;
    return md_journal_replay(&memory,callback,context);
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
    size_t start = journal ? journal->bytes : 0;
    if (!journal || journal->groups >= GROUP_LIMIT ||
        !append_frame(journal,records,RECORDS_PER_GROUP)) return false;
    journal->starts[journal->groups] = start;
    journal->ends[journal->groups++] = journal->bytes;
    return true;
}

bool md_journal_append_admission(MdJournal *journal,const char *record,bool ends_request) {
    if (!append_frame(journal,&record,1)) return false;
    if (ends_request && journal->groups) journal->ends[journal->groups-1]=journal->bytes;
    return true;
}

typedef struct {
    const char *prefix;
    const void *data;
    size_t bytes;
} SegmentRun;

static bool append_segments(MdJournal *j,const SegmentRun *runs,size_t run_count,
                            const char *const *records,size_t count,size_t *record_start)
{
    if (!j || !j->append_allowed || !run_count || count>RECORDS_PER_GROUP) return false;
    size_t cap=0, lengths[RECORDS_PER_GROUP];
    for (size_t k=0;k<run_count;++k) {
        const SegmentRun *run=&runs[k];
        if (!run->data || !run->bytes) return false;
        size_t chunks=1u+(run->bytes-1u)/MD_ARTIFACT_LIMIT;
        size_t line_cap=strlen(run->prefix)+MD_ARTIFACT_ENCODED_CAP+3u;
        if (chunks>(SIZE_MAX-cap)/line_cap) return false;
        cap+=chunks*line_cap;
    }
    for (size_t i=0;i<count;++i) {
        if (!record_length(records[i],&lengths[i]) || lengths[i]>=SIZE_MAX-cap) return false;
        cap+=lengths[i]+1u;
    }
    if (cap>SIZE_MAX-j->bytes) return false;
    char *frame=malloc(cap);
    if (!frame) return false;
    size_t used=0;
    for (size_t k=0;k<run_count;++k) {
        const SegmentRun *run=&runs[k];
        size_t prefix_len=strlen(run->prefix);
        for (size_t i=0;i<run->bytes;) {
            size_t remaining=run->bytes-i;
            size_t length=remaining<MD_ARTIFACT_LIMIT ? remaining : MD_ARTIFACT_LIMIT;
            memcpy(frame+used,run->prefix,prefix_len);
            used+=prefix_len;
            if (!md_artifact_encode((const char *)run->data+i,length,frame+used)) {
                free(frame);
                return false;
            }
            used+=strlen(frame+used);
            memcpy(frame+used,"\"}\n",3u);
            used+=3u;
            i+=length;
        }
    }
    *record_start = j->bytes+used;
    for (size_t i=0; i<count; ++i) {
        memcpy(frame+used,records[i],lengths[i]);
        used += lengths[i];
        frame[used++] = '\n';
    }
    bool ok = file_size_matches(j,j->bytes) && write_file(j,frame,used) && sync_file(j) &&
              file_size_matches(j,j->bytes+used);
    free(frame);
    if (!ok) { j->append_allowed = false; return false; }
    j->bytes += used;
    return true;
}

bool md_journal_append_blob(MdJournal *j,const char *origin,const char *request,
                            const char *decision,const char *delta,const MdJournalBlob *blob)
{
    const char *records[]={origin,request,decision,delta};
    size_t start;
    if (!j || !blob || j->groups >= GROUP_LIMIT) return false;
    bool wave = blob->kind==MD_JOURNAL_BLOB_WAV;
    if (wave ? !md_artifact_valid(MD_ARTIFACT_WAV,blob->data,blob->size) :
        blob->kind!=MD_JOURNAL_BLOB_GENERIC || blob->size > MD_STRUCTURED_REPORT_LIMIT)
        return false;
    SegmentRun run={wave ? wave_prefix : binary_prefix,blob->data,blob->size};
    if (!append_segments(j,&run,1u,records,RECORDS_PER_GROUP,&start))
        return false;
    j->starts[j->groups] = start;
    j->ends[j->groups++] = j->bytes;
    return true;
}

bool md_journal_append_web_receipt(MdJournal *j,const char *receipt,const char *entity,size_t bytes)
{
    bool pdf=receipt && strstr(receipt,"\"資料種別\":\"application/pdf\"")!=NULL &&
             strstr(receipt,"\"受領原文分割\":true")!=NULL;
    if (!j || j->receipts>=RECEIPT_LIMIT || !receipt ||
        strncmp(receipt,receipt_prefix,sizeof receipt_prefix-1u) ||
        bytes>MD_WEB_ENTITY_LIMIT || (bytes>MD_WEB_BODY_LIMIT && !entity) ||
        (pdf && (!bytes || !entity)) ||
        (bytes>MD_WEB_BODY_LIMIT && !pdf && memchr(entity,0,bytes))) return false;
    size_t receipt_bytes=strlen(receipt);
    if (receipt_bytes>MD_WEB_RECEIPT_LIMIT) return false;
    SegmentRun runs[2];
    size_t run_count=0, start;
    if (bytes>MD_WEB_BODY_LIMIT || pdf) runs[run_count++]=(SegmentRun){segment_prefix,entity,bytes};
    char seal[RECEIPT_SEAL_CAP];
    const char *terminal=receipt;
    if (receipt_bytes>MD_RECORD_LIMIT) {
        if (strpbrk(receipt,"\r\n") || !seal_receipt(receipt,receipt_bytes,seal)) return false;
        runs[run_count++]=(SegmentRun){receipt_segment_prefix,receipt,receipt_bytes};
        terminal=seal;
    }
    if (!run_count) return md_journal_append_receipt(j,receipt);
    if (!append_segments(j,runs,run_count,&terminal,1u,&start)) return false;
    ++j->receipts;
    if (j->groups) j->ends[j->groups-1u] = j->bytes;
    return true;
}

bool md_journal_append_receipt(MdJournal *journal, const char *receipt)
{
    if (!journal || journal->receipts >= RECEIPT_LIMIT || !receipt ||
        strncmp(receipt,receipt_prefix,sizeof(receipt_prefix)-1) ||
        !append_frame(journal,&receipt,1)) return false;
    ++journal->receipts;
    if (journal->groups) journal->ends[journal->groups-1] = journal->bytes;
    return true;
}

void md_journal_close(MdJournal *journal)
{
    if (journal != NULL) {
        close_file(journal);
        free(journal);
    }
}

bool md_journal_frame_digest(const char *a,const char *b,const char *c,const char *d,char digest[65])
{
    const char *parts[]={a,b,c,d};char hashes[257];
    for(size_t i=0;i<4;++i)
        if(!parts[i] || !md_artifact_sha256(parts[i],strlen(parts[i]),hashes+64*i))return false;
    return md_artifact_sha256(hashes,256,digest);
}

typedef struct {size_t count,turns;const char *const *digests;} FrameProbe;
static bool probe_group(void *context,const char *a,const char *b,const char *c,const char *d,
                        size_t delta_bytes,const MdJournalBlob *blob)
{
    (void)delta_bytes;
    FrameProbe *p=context;
    if(!a || ++p->count>p->turns || !p->digests[p->count-1])return true;
    if (blob) return false;
    char hash[65];
    return md_journal_frame_digest(a,b,c,d,hash) && !strcmp(hash,p->digests[p->count-1]);
}

int md_journal_probe_frames(const char *path,const char *const *digests,size_t turns)
{
    MdJournal j={0};j.observing=true;
    if(!open_file(&j,path,true))return -1;
    FrameProbe probe={0,turns,digests};
    bool ok=md_journal_replay(&j,probe_group,&probe);
    close_file(&j);return ok ? (probe.count>=turns ? 1 : 0) : -1;
}

/* Commit the complete snapshot under a new name. Never expose a replayable
 * prefix at the destination if staging stops before the branch marker. */
bool md_journal_publish_snapshot(const char *path, const char *bytes, size_t length,
                             const char *marker)
{
    size_t marker_length;
    if (!path || !*path || !bytes || !length || !record_length(marker,&marker_length))
        return false;
    char nonce[65];
    if (!md_effect_id(nonce)) return false;
    size_t n = strlen(path);
    if (n > SIZE_MAX-strlen(nonce)-3) return false;
    char *temporary = malloc(n+strlen(nonce)+3);
    if (!temporary) return false;
    memcpy(temporary,path,n);
    temporary[n]='.';
    memcpy(temporary+n+1,nonce,strlen(nonce)+1);
    bool ok=false;
    MdJournal stage = {0};
#ifdef _WIN32
    int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,temporary,-1,NULL,0);
    wchar_t *tmp=count>0 ? malloc((size_t)count*sizeof(*tmp)) : NULL;
    wchar_t *dest=count>0 ? malloc((size_t)count*sizeof(*dest)) : NULL;
    if (tmp && dest && MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,temporary,-1,tmp,count) &&
        MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,dest,count)) {
        stage.file=CreateFileW(tmp,GENERIC_WRITE|DELETE,FILE_SHARE_DELETE,NULL,CREATE_NEW,
                               FILE_ATTRIBUTE_NORMAL,NULL);
        if (stage.file!=INVALID_HANDLE_VALUE) {
            ok=write_file(&stage,bytes,length) && write_file(&stage,marker,marker_length) &&
               write_file(&stage,"\n",1) && sync_file(&stage) &&
               MoveFileExW(tmp,dest,MOVEFILE_WRITE_THROUGH);
            if (!ok) {
                FILE_DISPOSITION_INFO discard={TRUE};
                (void)SetFileInformationByHandle(stage.file,FileDispositionInfo,&discard,sizeof discard);
            }
            CloseHandle(stage.file);
        }
    }
    free(tmp); free(dest);
#else
    char *dir=strdup(path);
    if (dir) {
        char *slash=strrchr(dir,'/');
        if (slash) *slash='\0';
        int parent=open(slash ? (*dir ? dir : "/") : ".",O_RDONLY|O_CLOEXEC|O_DIRECTORY);
        const char *target=slash ? strrchr(path,'/')+1 : path;
        const char *name=strrchr(temporary,'/');
        name=name ? name+1 : temporary;
        if (parent>=0 && *target) {
            stage.file=openat(parent,name,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);
            if (stage.file>=0) {
                ok=write_file(&stage,bytes,length) && write_file(&stage,marker,marker_length) &&
                   write_file(&stage,"\n",1) && sync_fd(stage.file) &&
                   linkat(parent,name,parent,target,0)==0;
                if (unlinkat(parent,name,0)!=0 || !sync_fd(parent)) ok=false;
                if (close(stage.file)!=0) ok=false;
            }
        }
        if (parent>=0) close(parent);
        free(dir);
    }
#endif
    free(temporary);
    return ok;
}

char *md_journal_read_snapshot(const char *path,size_t limit,size_t *bytes)
{
    MdJournal *reader=md_journal_open_existing(path);
    if (!reader || !bytes || limit==SIZE_MAX) { md_journal_close(reader); return NULL; }
    char *data=malloc(limit+1);
    size_t total=0;
    while (data && total<=limit) {
        size_t n;
        if (!read_file(reader,(unsigned char *)data+total,limit+1-total,&n)) {
            free(data); data=NULL; break;
        }
        if (!n) break;
        total+=n;
    }
    if (data && total<=limit && file_size_matches(reader,total)) { data[total]='\0'; *bytes=total; }
    else { free(data); data=NULL; }
    md_journal_close(reader);
    return data;
}
