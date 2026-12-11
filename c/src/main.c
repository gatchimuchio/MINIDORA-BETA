#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "../include/minidora.h"
#include "internal.h"
#include "input/web.h"
#include "output/speech.h"
#include "input/http_browser.h"
#include "input/voice.h"
#include "input/voice_record.h"
#include "common/json.h"
#include "core/document.h"
#include "core/knowledge.h"
#include "core/purpose.h"
#include "input/document_media.h"
#include "input/document_pdf_win.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <wchar.h>

static HANDLE input_console;
static HANDLE output_console;
static HANDLE error_console;

static HANDLE console_handle(DWORD stream)
{
    HANDLE handle = GetStdHandle(stream);
    DWORD mode;
    if (handle == NULL || handle == INVALID_HANDLE_VALUE ||
        !GetConsoleMode(handle, &mode)) {
        return NULL;
    }
    return handle;
}
#else
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static bool configure_streams(void)
{
#ifdef _WIN32
    input_console = console_handle(STD_INPUT_HANDLE);
    output_console = console_handle(STD_OUTPUT_HANDLE);
    error_console = console_handle(STD_ERROR_HANDLE);
    if ((input_console == NULL && _setmode(_fileno(stdin), _O_BINARY) == -1) ||
        (output_console == NULL && _setmode(_fileno(stdout), _O_BINARY) == -1) ||
        (error_console == NULL && _setmode(_fileno(stderr), _O_BINARY) == -1)) {
        return false;
    }
#endif
    return true;
}

static bool write_bytes(FILE *stream, const char *bytes, size_t length)
{
    if (length == 0) {
        return true;
    }
#ifdef _WIN32
    HANDLE handle = stream == stdout ? output_console : error_console;
    if (handle != NULL) {
        if (length > (size_t)INT_MAX) {
            return false;
        }
        int units = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes,
                                       (int)length, NULL, 0);
        if (units <= 0) {
            return false;
        }
        wchar_t *wide = malloc((size_t)units * sizeof(*wide));
        if (wide == NULL) {
            return false;
        }
        bool ok = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes,
                                      (int)length, wide, units) == units;
        if (ok) {
            DWORD written = 0;
            ok = WriteConsoleW(handle, wide, (DWORD)units, &written, NULL) &&
                 written == (DWORD)units;
        }
        free(wide);
        return ok;
    }
#endif
    return fwrite(bytes, 1, length, stream) == length;
}

static bool put_line(FILE *stream, const char *text)
{
    if (text == NULL) {
        return true;
    }
    size_t length = strlen(text);
    if (!write_bytes(stream, text, length)) {
        return false;
    }
    if (length == 0 || text[length - 1] != '\n') {
#ifdef _WIN32
        HANDLE handle = stream == stdout ? output_console : error_console;
        if (handle != NULL && !write_bytes(stream, "\r", 1)) {
            return false;
        }
#endif
        if (!write_bytes(stream, "\n", 1)) {
            return false;
        }
    }
    return fflush(stream) == 0;
}

typedef enum {
    LINE_OK,
    LINE_EOF,
    LINE_TOO_LONG,
    LINE_INVALID,
    LINE_DISCARD_LIMIT,
    LINE_IO_ERROR
} LineStatus;

static int read_unit(bool *failed)
{
#ifdef _WIN32
    if (input_console != NULL) {
        wchar_t unit;
        DWORD count = 0;
        if (!ReadConsoleW(input_console, &unit, 1, &count, NULL)) {
            *failed = true;
            return EOF;
        }
        return count == 0 || unit == L'\x1a' ? EOF : (int)unit;
    }
#endif
    int unit = fgetc(stdin);
    if (unit == EOF && ferror(stdin)) {
        *failed = true;
    }
    return unit;
}

/* Read a physical line or one complete request, excluding its final line ending. */
static LineStatus read_request(char bytes[MD_RECORD_LIMIT + 2], size_t *length,
                               bool multiline)
{
    size_t count = 0;
    size_t discarded = 0;
    size_t limit = (size_t)MD_RECORD_LIMIT + (multiline ? 1u : 0u);
    bool too_long = false;
    bool failed = false;
    int last = 0, before_last = 0;
#ifdef _WIN32
    wchar_t wide[MD_RECORD_LIMIT + 2];
#endif
    int unit;
    while ((unit = read_unit(&failed)) != EOF && (multiline || unit != '\n')) {
        if (count > limit) {
            if (multiline) return LINE_TOO_LONG;
            too_long = true;
            /* Stop an unterminated oversized stream instead of draining it forever. */
            if (++discarded == (size_t)MD_RECORD_LIMIT * 4u) return LINE_DISCARD_LIMIT;
            continue;
        }
        before_last = last;
        last = unit;
#ifdef _WIN32
        if (input_console != NULL) {
            wide[count++] = (wchar_t)unit;
        } else
#endif
        {
            bytes[count++] = (char)unit;
        }
    }
    if (failed) {
        return LINE_IO_ERROR;
    }
    if (unit == EOF && count == 0) {
        return LINE_EOF;
    }
    if (multiline && last == '\n') {
        --count;
        if (before_last == '\r') --count;
    } else if (unit == '\n' && count != 0 && last == '\r') {
        --count;
    }
    if (too_long || count > (size_t)MD_RECORD_LIMIT) {
        return LINE_TOO_LONG;
    }
#ifdef _WIN32
    if (input_console != NULL && count != 0) {
        int encoded = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide,
                                          (int)count, NULL, 0, NULL, NULL);
        if (encoded <= 0) {
            return LINE_INVALID;
        }
        if (encoded > MD_RECORD_LIMIT) {
            return LINE_TOO_LONG;
        }
        if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, (int)count,
                                bytes, encoded, NULL, NULL) != encoded) {
            return LINE_IO_ERROR;
        }
        count = (size_t)encoded;
    }
#endif
    if (memchr(bytes, '\0', count) != NULL || (multiline && !md_utf8_valid(bytes,count))) {
        return LINE_INVALID;
    }
    bytes[count] = '\0';
    *length = count;
    return LINE_OK;
}

static const char *document_label(const char *path)
{
    const char *label = path;
    for (; *path != '\0'; ++path) {
        if (*path == '/'
#ifdef _WIN32
            || *path == '\\' || *path == ':'
#endif
        ) label = path + 1;
    }
    return label;
}

#ifdef _WIN32
static HANDLE open_document(const char *path)
{
    wchar_t input[32768];
    wchar_t full[32768];
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, input, 32768)) {
        return INVALID_HANDLE_VALUE;
    }
    DWORD count = GetFullPathNameW(input, 32768, full, NULL);
    if (count < 4 || count >= 32768 || full[1] != L':' || full[2] != L'\\' ||
        wcschr(full + 3, L':') != NULL) return INVALID_HANDLE_VALUE;
    wchar_t root[] = { full[0], L':', L'\\', L'\0' };
    UINT drive = GetDriveTypeW(root);
    if (drive != DRIVE_FIXED && drive != DRIVE_REMOVABLE &&
        drive != DRIVE_CDROM && drive != DRIVE_RAMDISK) return INVALID_HANDLE_VALUE;
    return CreateFileW(full, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                       FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, NULL);
}
#endif

static MdStatus read_document(const char *path,char *text,size_t limit,size_t *size)
{
#ifdef _WIN32
    HANDLE file = open_document(path);
    if (file == INVALID_HANDLE_VALUE) return MD_ERROR;
    FILE_ATTRIBUTE_TAG_INFO info;
    LARGE_INTEGER length;
    DWORD count = 0;
    MdStatus status = MD_ERROR;
    if (GetFileType(file) == FILE_TYPE_DISK &&
        GetFileInformationByHandleEx(file, FileAttributeTagInfo, &info, sizeof(info)) &&
        !(info.FileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT |
                                 FILE_ATTRIBUTE_DEVICE)) &&
        GetFileSizeEx(file, &length)) {
        if (length.QuadPart <= 0 || length.QuadPart > (LONGLONG)limit) {
            status = MD_REJECTED;
        } else if (ReadFile(file, text, (DWORD)(limit+1u), &count, NULL) &&
                   (LONGLONG)count == length.QuadPart) {
            *size = (size_t)count;
            status = MD_OK;
        }
    }
    if (!CloseHandle(file)) return MD_ERROR;
    if (status != MD_OK) return status;
#else
    int file = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (file < 0) return MD_ERROR;
    struct stat info;
    MdStatus status = MD_ERROR;
    size_t total = 0;
    if (fstat(file, &info) == 0 && S_ISREG(info.st_mode)) {
        if (info.st_size <= 0 || info.st_size > (off_t)limit) {
            status = MD_REJECTED;
        } else {
            while (total <= limit) {
                ssize_t count = read(file, text + total, limit+1u-total);
                if (count < 0 && errno == EINTR) continue;
                if (count < 0) break;
                if (count == 0) {
                    if ((off_t)total == info.st_size) status = MD_OK;
                    break;
                }
                total += (size_t)count;
            }
        }
    }
    if (close(file) != 0) return MD_ERROR;
    if (status != MD_OK) return status;
    *size = total;
#endif
    text[*size] = '\0';
    return MD_OK;
}

static bool usage(FILE *stream)
{
    return put_line(stream, "Usage: minidora [--jsonl | --multiline] [--trace] [--actor ID] [--case ID] [--lang ja|en] [--output text|jsonl|FILE]") &&
           put_line(stream, "                [--state FILE | --actor-memory DIR] [--knowledge DIR] [--effect-outbox DIR | --effect-file FILE | --allow-write EXACT_PATH...] [--allow-web HOST]... [--news-feed URL] [--web-max-bytes N] [--web-max-starts N]") &&
           put_line(stream, "                [--ocr-assets ABSOLUTE_DIR] [--document|--attach FILE [--document-sheet NAME | --document-page N|all]") &&
           put_line(stream, "                 [--source URI [--source-confidence NUMBER]]] ...") &&
           put_line(stream, "                [--asr-assets DIR] [--listen WAV]") &&
           put_line(stream, "       minidora --state FILE --speak-result last|JUDGMENT_ID [--lang ja|en] [--trace] > answer.wav") &&
           put_line(stream, "       minidora --state FILE --read-binary-result last|JUDGMENT_ID > output.bin") &&
           put_line(stream, "       minidora --state FILE --read-document-original EVIDENCE_ID > original.pdf") &&
           put_line(stream, "       minidora --version") &&
           put_line(stream, "       minidora --state FILE --input-id ID [--input-version N] [--expected-turn N] [--allow-wasm-execution] [--multiline]") &&
           put_line(stream, "       minidora --state FILE --lookup-input ID [--input-version N]") &&
           put_line(stream, "       minidora --profiles EXISTING_DIR [--profile-wasm] [--document FILE] [--state FILE]") &&
           put_line(stream, "       minidora [--allow-wasm-execution] [--jsonl | --multiline] [--state FILE]") &&
           put_line(stream, "       /profile save NAME summarize|find \"phrase\" [+save] [+web=HOST] [+wasm]") &&
           put_line(stream, "       /profile use NAME | /profile run | /profile off") &&
           put_line(stream, "       /listen WAV sends a local recording; /record [seconds] stages a Windows microphone recording (1-10 seconds).") &&
           put_line(stream, "       /record send submits the staged recording; /record off discards it. Requires --asr-assets DIR.") &&
           put_line(stream, "       /allow-exec permits WebAssembly execution for the next request only.") &&
           put_line(stream, "       --profile-wasm enables profile use; --allow-wasm-execution or /allow-exec grants one request.") &&
           put_line(stream, "       minidora --state FILE --case ID --fork-case NEW --fork-state NEWFILE [--at-result ID]") &&
           put_line(stream, "       minidora [--state FILE] [--actor ID] [--case ID] [--history own|inherited [--page N] | --result ID | --branch-info]") &&
           put_line(stream, "       minidora --browser [PORT] --state FILE [--actor ID] [--case ID] [--lang ja|en]") &&
           put_line(stream, "       minidora --preview [PORT] [--lang ja|en]") &&
           put_line(stream, "Read one UTF-8 request per line. Close input to exit.") &&
           put_line(stream, "--multiline reads standard input through EOF as one UTF-8 request.") &&
           put_line(stream, "--output text|jsonl selects a format; FILE must match a granted exact path.") &&
           put_line(stream, "/output PATH selects a granted file for one request; /output off disables exact-file output.") &&
           put_line(stream, "--document and the legacy --attach option register local text, worksheet, PDF page, image, WASM or .bin data.") &&
           put_line(stream, "--source records the supplied attribution without fetching it.") &&
           put_line(stream, "--source-confidence records 0 to 1 with up to six decimal places for a plain-text document with --source.") &&
           put_line(stream, "Without --state, ordinary CLI conversations are saved per actor and case in the local user state directory. Reopen with the same --case ID.") &&
           put_line(stream, "--trace writes decision records to stderr.");
}

static const char *diagnostic(const char *locale, const char *ja, const char *en)
{
    return strcmp(locale, "ja") == 0 ? ja : en;
}

static const char *exact_path_grant(const char *path,const char *const *paths,size_t count)
{
    if (!path) return NULL;
    for (size_t i=0;i<count;++i)
        if (!strcmp(path,paths[i])) return paths[i];
    return NULL;
}

static bool exact_path_granted(const char *path,const char *const *paths,size_t count)
{
    return exact_path_grant(path,paths,count)!=NULL;
}

static bool add_exact_path_grant(const char *path,const char **paths,size_t *count)
{
    if (!path || !*path) return false;
    if (exact_path_granted(path,paths,*count)) return true;
    if (*count==MD_WEB_GRANT_LIMIT) return false;
    paths[(*count)++]=path;
    return true;
}

static bool append_path_component(char *path,size_t capacity,const char *component,char separator)
{
    size_t length=strlen(path), size=strlen(component);
    if (length>=capacity) return false;
    bool needs_separator=length && path[length-1u]!=separator;
    size_t room=capacity-length;
    if (needs_separator) {
        if (room<2u) return false;
        --room;
    }
    if (size>=room) return false;
    if (needs_separator) path[length++]=separator;
    memcpy(path+length,component,size+1u);
    return true;
}

static bool ensure_state_directory(const char *path)
{
#ifdef _WIN32
    wchar_t wide[MD_KNOWLEDGE_PATH_LIMIT];
    int units=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,wide,
                                  (int)(sizeof wide/sizeof *wide));
    if (units<=0) return false;
    size_t length=(size_t)units-1u;
    bool unc=length>=2u && wide[0]==L'\\' && wide[1]==L'\\';
    for (size_t i=0;i<=length;++i) {
        if (i<length && wide[i]!=L'\\' && wide[i]!=L'/') continue;
        if (i==0u || (unc && i<2u) || (i==2u && wide[1]==L':')) continue;
        wchar_t saved=wide[i];
        wide[i]=L'\0';
        if (!CreateDirectoryW(wide,NULL) && GetLastError()!=ERROR_ALREADY_EXISTS) {
            wide[i]=saved;
            return false;
        }
        DWORD attributes=GetFileAttributesW(wide);
        wide[i]=saved;
        if (attributes==INVALID_FILE_ATTRIBUTES || !(attributes&FILE_ATTRIBUTE_DIRECTORY)) return false;
    }
    return true;
#else
    char copy[MD_KNOWLEDGE_PATH_LIMIT];
    size_t length=strlen(path);
    if (!length || length>=sizeof copy) return false;
    memcpy(copy,path,length+1u);
    for (char *at=copy+1; ; ++at) {
        if (*at!='/' && *at!='\0') continue;
        char saved=*at;
        *at='\0';
        if (*copy && mkdir(copy,0700)!=0 && errno!=EEXIST) return false;
        struct stat info;
        if (*copy && (stat(copy,&info)!=0 || !S_ISDIR(info.st_mode))) return false;
        if (!saved) break;
        *at=saved;
    }
    return true;
#endif
}

static bool default_state_path(char *out,size_t capacity,const char *actor,const char *conversation)
{
    if (!out || capacity<2u || !actor || !conversation ||
        !md_identifier(actor,strlen(actor)) || !md_identifier(conversation,strlen(conversation))) return false;
    out[0]='\0';
#ifdef _WIN32
    wchar_t root[MD_KNOWLEDGE_PATH_LIMIT];
    DWORD units=GetEnvironmentVariableW(L"LOCALAPPDATA",root,(DWORD)(sizeof root/sizeof *root));
    if (!units || units>=sizeof root/sizeof *root) return false;
    int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,root,-1,out,
                                  capacity>INT_MAX?INT_MAX:(int)capacity,NULL,NULL);
    if (bytes<=0) return false;
    const char separator='\\';
#else
    const char *root=getenv("XDG_STATE_HOME");
    if (!root || root[0]!='/') {
        const char *home=getenv("HOME");
        if (!home || home[0]!='/') return false;
        int written=snprintf(out,capacity,"%s/.local/state",home);
        if (written<0 || (size_t)written>=capacity) return false;
    } else {
        size_t length=strlen(root);
        if (length>=capacity) return false;
        memcpy(out,root,length+1u);
    }
    const char separator='/';
#endif
    if (!append_path_component(out,capacity,"MINIDORA-C-BETA",separator) ||
        !append_path_component(out,capacity,"state",separator) ||
        !append_path_component(out,capacity,actor,separator) ||
        !ensure_state_directory(out)) return false;
    char file[MD_ID_LIMIT+8u];
    int written=snprintf(file,sizeof file,"%s.jsonl",conversation);
    return written>0 && (size_t)written<sizeof file &&
           append_path_component(out,capacity,file,separator);
}

static bool report_result(const MdResult *result, MdStatus status, bool trace,
                          bool output_json, const char *locale)
{
    if (trace && !(put_line(stderr, result->origin_wire) &&
                   put_line(stderr, result->input_wire) &&
                   put_line(stderr, result->wire) &&
                   put_line(stderr, result->state_wire) &&
                   put_line(stderr, result->effect_wire))) return false;
    if (status != MD_OK) {
        const char *message = result->text != NULL
            ? result->text
            : diagnostic(locale, "入力行を処理できませんでした。",
                         "The input record could not be processed.");
        return put_line(stderr, message);
    }
    if (output_json && result->effect_wire && result->wire) {
        MdJson judgment;
        if (!md_json_parse(&judgment,result->wire,strlen(result->wire))) return false;
        int body=md_json_get(&judgment,0,"本体");
        if ((md_json_get(&judgment,body,"保存状態")>=0 || md_json_get(&judgment,body,"成果")>=0) &&
            !put_line(stdout,result->wire)) return false;
    }
    const char *response = output_json
        ? (result->effect_wire ? result->effect_wire : result->wire)
        : result->text;
    return response != NULL && put_line(stdout, response);
}

typedef struct {
    const char *path, *source, *part, *label;
    unsigned confidence;
    bool page, has_confidence;
} Attachment;

typedef struct {
    const Attachment *attachment;
    const MdMediaDocument *media;
    const void *binary;
    size_t binary_size;
    MdAttachmentKind format;
} AttachedPart;

static bool attachment_suffix(const char *label,const char *suffix)
{
    const char *dot=strrchr(label,'.');
    if (!dot) return false;
    while (*suffix) {
        char c=*dot++;
        if (c>='A' && c<='Z') c=(char)(c-'A'+'a');
        if (c!=*suffix++) return false;
    }
    return *dot=='\0';
}

static MdStatus speak_result(const MdSession *session,const char *id,const char *locale,bool trace)
{
#ifdef _WIN32
    if (output_console) {
#else
    if (isatty(STDOUT_FILENO)) {
#endif
        (void)put_line(stderr,diagnostic(locale,"WAVの受け取り先を標準出力に接続してください。",
                                         "Redirect standard output to receive the WAV."));
        return MD_REJECTED;
    }
    char *text=NULL, voice[256], resolved[65];
    unsigned char *wave=NULL;
    size_t bytes=0;
    MdStatus status=md_session_answer_text(session,id,resolved,&text);
    if (status==MD_OK) status=md_speech_wave(text,!strcmp(locale,"en"),&wave,&bytes,voice);
    if (status==MD_OK && (fwrite(wave,1,bytes,stdout)!=bytes || fflush(stdout)!=0)) status=MD_ERROR;
    if (status==MD_OK && trace) {
        char report[1024], hash[65], text_hash[65], size[32];
        MdWriter writer={report,0,sizeof report,true};
        if (!md_artifact_sha256(wave,bytes,hash) || !md_artifact_sha256(text,strlen(text),text_hash)) status=MD_ERROR;
        else {
            md_write(&writer,"{\"種別\":\"音声出力\",\"元判断\":"); md_quote_n(&writer,resolved,strlen(resolved));
            md_write(&writer,",\"音声\":"); md_quote_n(&writer,voice,strlen(voice));
            md_write(&writer,",\"本文SHA256\":"); md_quote_n(&writer,text_hash,64);
            md_write(&writer,",\"WAV_SHA256\":"); md_quote_n(&writer,hash,64);
            snprintf(size,sizeof size,"%zu",bytes);
            md_write(&writer,",\"バイト数\":"); md_write(&writer,size); md_write(&writer,"}");
            if (!writer.ok || !put_line(stderr,report)) status=MD_ERROR;
        }
    } else if (status!=MD_OK) {
        (void)put_line(stderr,diagnostic(locale,"元判断の確定、対応する音声、またはWAV出力を確認できませんでした。",
                                         "A confirmed answer, supported voice or WAV output was unavailable."));
    }
    free(wave); free(text);
    return status;
}

static bool print_history(void *context,bool inherited,const char *origin,const char *decision,
                          const char *rendered)
{
    bool json=*(const bool *)context;
    if (json) {
        const char *start=inherited ? "{\"区分\":\"継承\",\"原文\":" : "{\"区分\":\"自身\",\"原文\":";
        return write_bytes(stdout,start,strlen(start)) && write_bytes(stdout,origin,strlen(origin)) &&
               write_bytes(stdout,",\"判断\":",strlen(",\"判断\":")) &&
               write_bytes(stdout,decision,strlen(decision)) && put_line(stdout,"}");
    }
    MdJson j;
    if (!md_json_parse(&j,decision,strlen(decision))) return false;
    int id=md_json_get(&j,0,"識別");
    return id>=0 && j.nodes[id].kind==MD_JSON_STRING &&
           write_bytes(stdout,j.nodes[id].text,j.nodes[id].text_len) &&
           write_bytes(stdout,"  ",2) && put_line(stdout,rendered);
}

typedef struct {
    MdPurpose profile;
    bool selected, held, allow_wasm;
    char ids[MD_PURPOSE_DOCUMENTS][MD_ID_LIMIT+1];
} PurposeChoice;

static bool take_word(char **cursor,char **word)
{
    char *p=*cursor;
    while (*p==' ' || *p=='\t') ++p;
    if (!*p) { *cursor=p; *word=NULL; return true; }
    bool quoted=*p=='"';
    if (quoted) ++p;
    *word=p;
    while (*p && (quoted ? *p!='"' : *p!=' ' && *p!='\t')) ++p;
    if (quoted && (!*p || (p[1] && p[1]!=' ' && p[1]!='\t'))) return false;
    if (*p) *p++='\0';
    *cursor=p;
    return **word!='\0';
}

static bool profile_command(MdSession *s,PurposeChoice *choice,const char *directory,const char *actor,
                            const AttachedPart *parts,size_t count,char *command,const char *locale)
{
    char *action,*name,*task,*arg;
    if (!take_word(&command,&action)) return false;
    if (!action) return put_line(stderr,choice->selected ? choice->profile.name :
                                     diagnostic(locale,"用途は未選択です。","No profile selected."));
    choice->selected=false; choice->held=true;
    md_session_restrict_purpose(s,NULL,false);
    md_purpose_release(&choice->profile);
    if (!take_word(&command,&name)) return false;
    if (!strcmp(action,"off")) {
        if (name) return false;
        choice->held=false;
        return put_line(stderr,diagnostic(locale,"用途の選択を解除しました。","Profile cleared."));
    }
    if (!name || strlen(name)>=sizeof choice->profile.name || !take_word(&command,&task)) return false;
    MdPurpose *p=&choice->profile;
    if (!strcmp(action,"use")) {
        if (task || !md_purpose_load(directory,actor,name,p)) return false;
        choice->selected=true; choice->held=false;
        md_session_restrict_purpose(s,p,choice->allow_wasm);
        return put_line(stderr,p->name) && put_line(stderr,p->version);
    }
    if (strcmp(action,"save") || !task || !count || count>MD_PURPOSE_DOCUMENTS) return false;
    memset(p,0,sizeof *p);
    memcpy(p->name,name,strlen(name)+1);
    if (!strcmp(task,"find")) {
        if (!take_word(&command,&arg) || !arg || strlen(arg)>=sizeof p->query) return false;
        memcpy(p->query,arg,strlen(arg)+1);
    } else if (strcmp(task,"summarize")) return false;
    while (take_word(&command,&arg)) {
        if (!arg) break;
        if (!strcmp(arg,"+save") && !p->write_files) p->write_files=true;
        else if (!strcmp(arg,"+wasm") && !p->wasm) p->wasm=true;
        else if (!strncmp(arg,"+web=",5) && arg[5] && strlen(arg+5)<=MD_WEB_HOST_LIMIT &&
                 p->host_count<MD_PURPOSE_HOSTS)
            memcpy(p->hosts[p->host_count++],arg+5,strlen(arg+5)+1);
        else return false;
    }
    if (arg) return false;
    MdScope neutral={0};
    memcpy(neutral.actor,actor,strlen(actor)+1); memcpy(neutral.conversation,"profile",8);
    for (size_t i=0;i<count;++i) {
        const Attachment *a=parts[i].attachment;
        if (parts[i].format==MD_ATTACHMENT_PDF) {
            MdPdfBundle bundle;
            if (!md_pdf_bundle_read(parts[i].binary,parts[i].binary_size,&bundle) ||
                bundle.count>MD_PURPOSE_DOCUMENTS-p->count) return false;
            for (size_t page=0;page<bundle.count;++page) {
                MdPdfPage view;
                if (!md_pdf_bundle_page(&bundle,page,&view)) return false;
                md_pdf_page_externalize(&view);
                if ((view.projection.external_text_bytes &&
                     !md_purpose_add_pdf(p,parts[i].binary,parts[i].binary_size,view.projection.sha256)) ||
                    !md_document_encode(&neutral,p->count+1u,a->label,a->source,view.text,view.bytes,
                                        &view.projection,false,p->documents[p->count])) return false;
                ++p->count;
            }
            continue;
        }
        const MdMediaDocument *m=parts[i].media;
        MdDocumentProjection projection=md_document_media_projection(m);
        if (p->count==MD_PURPOSE_DOCUMENTS || !md_document_encode(&neutral,p->count+1u,a->label,a->source,m->text,m->bytes,
                                m->kind==MD_MEDIA_TEXT?NULL:&projection,
                                m->kind==MD_MEDIA_TEXT && md_document_csv_name(a->label),p->documents[p->count])) return false;
        ++p->count;
    }
    if (!md_purpose_save(directory,actor,p)) return false;
    choice->held=false;
    return put_line(stderr,p->name) && put_line(stderr,p->version);
}

static bool admission_argument(const char *text,unsigned *value) {
    if (!text || !*text || (text[0]=='0' && text[1])) return false;
    unsigned n=0;
    for (;*text;++text) {
        if (*text<'0' || *text>'9') return false;
        unsigned digit=(unsigned)(*text-'0');
        if (n>(2147483647u-digit)/10u) return false;
        n=n*10u+digit;
    }
    *value=n;return true;
}

static bool command_line(const char *line,const char *command)
{
    size_t length=strlen(command);
    return !strncmp(line,command,length) &&
           (!line[length] || line[length]==' ' || line[length]=='\t');
}

static bool command_exact(const char *line,const char *command)
{
    size_t length=strlen(command);
    if (strncmp(line,command,length)) return false;
    line+=length;
    while (*line==' ' || *line=='\t') ++line;
    return !*line;
}

static bool voice_path_argument(char *line,char **path)
{
    char *value=line+strlen("/listen");
    while (*value==' ' || *value=='\t') ++value;
    size_t length=strlen(value);
    while (length && (value[length-1u]==' ' || value[length-1u]=='\t')) value[--length]='\0';
    if (!length) return false;
    if (value[0]=='"') {
        if (length<2u || value[length-1u]!='"') return false;
        value[length-1u]='\0';
        ++value;
        if (!*value || strchr(value,'"')) return false;
    }
    *path=value;
    return true;
}

static bool record_seconds_argument(char *line,unsigned *seconds)
{
    char *value=line+strlen("/record");
    while (*value==' ' || *value=='\t') ++value;
    size_t length=strlen(value);
    while (length && (value[length-1u]==' ' || value[length-1u]=='\t')) value[--length]='\0';
    if (!length) {
        *seconds=5u;
        return true;
    }
    if (length>2u || strspn(value,"0123456789")!=length) return false;
    unsigned requested=(unsigned)strtoul(value,NULL,10);
    if (requested<1u || requested>10u) return false;
    *seconds=requested;
    return true;
}

static MdStatus submit_voice_input(MdSession *session,const char *asr_assets,const char *wave_path,
                                  const void *wave,size_t wave_bytes,bool *allow_wasm_next,
                                  bool trace,bool output_json,const char *locale)
{
    if (!asr_assets || (!wave_path && (!wave || !wave_bytes))) return MD_REJECTED;
    MdUtterance utterance={0};
    MdStatus status=wave_path ? md_voice_recognize(asr_assets,wave_path,&utterance) :
                               md_voice_recognize_bytes(asr_assets,wave,wave_bytes,&utterance);
    if (status!=MD_OK) {
        (void)put_line(stderr,diagnostic(locale,"WAVまたは固定認識資材を確認できず、音声入力を保留しました。",
                                          "The WAV or pinned recognition assets could not produce an utterance."));
        return status;
    }
    if (allow_wasm_next && *allow_wasm_next) {
        md_session_allow_wasm_once(session);
        *allow_wasm_next=false;
    }
    MdResult result={0};
    status=md_session_submit_voice(session,&utterance,&result);
    if (!report_result(&result,status,trace,output_json,locale)) status=MD_ERROR;
    md_result_release(&result);
    return status;
}

static int run_cli_owned(int argc, char **argv,MdMediaDocument **owned_media,void *owned_binary[8])
{
    if (argc == 3 && !strcmp(argv[1],"--pdf-worker"))
        return md_document_pdf_worker(argv[2]);
    const char *actor = "local";
    const char *conversation = "default";
    const char *locale = "ja";
    bool actor_explicit=false,conversation_explicit=false;
    const char *state_path = NULL, *actor_root=NULL;
    const char *input_id=NULL,*lookup_input=NULL;
    unsigned input_version=0,expected_turn=0;
    bool supplied_turn=false;
    const char *profiles=NULL;
    bool profile_wasm=false;
    bool allow_wasm_execution=false;
    bool allow_wasm_next=false;
    const char *fork_case=NULL, *fork_path=NULL, *at_result=NULL, *history=NULL, *result_id=NULL;
    size_t page=0;
    bool branch_info=false;
    const char *effect_outbox = NULL;
    const char *effect_file = NULL;
    const char *explicit_effect_file = NULL;
    const char *output_path = NULL;
    const char *allowed_effect_files[MD_WEB_GRANT_LIMIT]={0};
    size_t allowed_effect_file_count=0;
    const char *web_hosts[MD_WEB_GRANT_LIMIT], *news_feeds[MD_WEB_GRANT_LIMIT];
    size_t web_host_count = 0, news_feed_count = 0;
    size_t web_bytes=0, web_starts=0;
    bool web_start_limited=false;
    const char *output_format = NULL;
    const char *speech_id = NULL, *asr_assets = NULL, *wave_input = NULL;
    const char *binary_result = NULL, *document_original = NULL;
    const char *knowledge_dir = NULL;
    const char *leading_source = NULL;
    const char *ocr_assets = NULL;
    Attachment attachments[8] = {0};
    AttachedPart parts[sizeof attachments/sizeof *attachments];
    size_t document_count = 0;
    size_t part_count = 0;
    bool structured = false;
    bool multiline = false;
    bool trace = false;
    bool browser_mode = false;
    bool preview_mode = false;
    bool knowledge_explicit = false;
    unsigned browser_port = 17770u;
    unsigned preview_port = 7860u;

    if (!configure_streams()) {
        return MD_ERROR;
    }
    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        if (strcmp(arg, "--help") == 0) {
            return usage(stdout) ? MD_OK : MD_ERROR;
        }
        if (strcmp(arg, "--version") == 0) {
            return put_line(stdout, md_version()) ? MD_OK : MD_ERROR;
        }
        if (strcmp(arg, "--jsonl") == 0) {
            structured = true;
        } else if (strcmp(arg, "--multiline") == 0) {
            multiline = true;
        } else if (!browser_mode && !preview_mode && !strcmp(arg,"--browser")) {
            browser_mode=true;
            if (i+1<argc && argv[i+1][0]!='-') {
                unsigned port=0;
                if (!admission_argument(argv[++i],&port) || !port || port>65535u) return MD_REJECTED;
                browser_port=port;
            }
        } else if (!browser_mode && !preview_mode && !strcmp(arg,"--preview")) {
            preview_mode=true;
            if (i+1<argc && argv[i+1][0]!='-') {
                unsigned port=0;
                if (!admission_argument(argv[++i],&port) || !port || port>65535u) return MD_REJECTED;
                preview_port=port;
            }
        } else if (strcmp(arg, "--trace") == 0) {
            trace = true;
        } else if (i+1<argc && !input_id && !strcmp(arg,"--input-id")) {
            input_id=argv[++i];
        } else if (i+1<argc && !lookup_input && !strcmp(arg,"--lookup-input")) {
            lookup_input=argv[++i];
        } else if (i+1<argc && !input_version && !strcmp(arg,"--input-version")) {
            if (!admission_argument(argv[++i],&input_version) || !input_version) return MD_REJECTED;
        } else if (i+1<argc && !supplied_turn && !strcmp(arg,"--expected-turn")) {
            if (!admission_argument(argv[++i],&expected_turn)) return MD_REJECTED;
            supplied_turn=true;
        } else if (i+1<argc && !fork_case && !strcmp(arg,"--fork-case")) {
            fork_case=argv[++i];
        } else if (i+1<argc && !profiles && !strcmp(arg,"--profiles")) {
            profiles=argv[++i];
        } else if (!profile_wasm && !strcmp(arg,"--profile-wasm")) {
            profile_wasm=true;
        } else if (!allow_wasm_execution && !strcmp(arg,"--allow-wasm-execution")) {
            allow_wasm_execution=true;
            allow_wasm_next=true;
        } else if (i+1<argc && !fork_path && !strcmp(arg,"--fork-state")) {
            fork_path=argv[++i];
        } else if (i+1<argc && !at_result && !strcmp(arg,"--at-result")) {
            at_result=argv[++i];
        } else if (i+1<argc && !history && !strcmp(arg,"--history")) {
            history=argv[++i];
        } else if (i+1<argc && !result_id && !strcmp(arg,"--result")) {
            result_id=argv[++i];
        } else if (!branch_info && !strcmp(arg,"--branch-info")) {
            branch_info=true;
        } else if (i+1<argc && !page && !strcmp(arg,"--page")) {
            const char *value=argv[++i];
            if (!*value || strlen(value)>8 || strspn(value,"0123456789")!=strlen(value) ||
                !(page=(size_t)strtoul(value,NULL,10))) return MD_REJECTED;
        } else if (i + 1 < argc && strcmp(arg, "--actor") == 0) {
            actor = argv[++i];
            actor_explicit=true;
        } else if (i + 1 < argc && strcmp(arg, "--case") == 0) {
            conversation = argv[++i];
            conversation_explicit=true;
        } else if (i + 1 < argc && strcmp(arg, "--lang") == 0) {
            locale = argv[++i];
        } else if (i + 1 < argc && !asr_assets && !strcmp(arg,"--asr-assets")) {
            asr_assets=argv[++i];
        } else if (i + 1 < argc && !wave_input && !strcmp(arg,"--listen")) {
            wave_input=argv[++i];
        } else if (i + 1 < argc && !speech_id && !strcmp(arg,"--speak-result")) {
            speech_id=argv[++i];
        } else if (i + 1 < argc && !binary_result && !strcmp(arg,"--read-binary-result")) {
            binary_result=argv[++i];
        } else if (i + 1 < argc && !document_original && !strcmp(arg,"--read-document-original")) {
            document_original=argv[++i];
        } else if (i + 1 < argc && strcmp(arg, "--output") == 0) {
            const char *value=argv[++i];
            if (output_format || output_path) return MD_REJECTED;
            if (!strcmp(value,"text") || !strcmp(value,"jsonl")) output_format=value;
            else output_path=value;
        } else if (i + 1 < argc && !actor_root && !strcmp(arg,"--actor-memory")) {
            actor_root=argv[++i];
        } else if (i + 1 < argc && strcmp(arg, "--state") == 0) {
            state_path = argv[++i];
        } else if (i + 1 < argc && strcmp(arg, "--knowledge") == 0) {
            knowledge_dir = argv[++i];
            knowledge_explicit = true;
        } else if (i + 1 < argc && web_host_count < MD_WEB_GRANT_LIMIT && strcmp(arg,"--allow-web") == 0) {
            web_hosts[web_host_count++] = argv[++i];
        } else if (i+1 < argc && news_feed_count < MD_WEB_GRANT_LIMIT && !strcmp(arg,"--news-feed")) {
            news_feeds[news_feed_count++] = argv[++i];
        } else if (i+1 < argc && !web_bytes && !strcmp(arg,"--web-max-bytes")) {
            const char *limit = argv[++i];
            if (!*limit) return MD_REJECTED;
            for (; *limit; ++limit) {
                if (*limit < '0' || *limit > '9') return MD_REJECTED;
                web_bytes = 10u*web_bytes+(size_t)(*limit-'0');
                if (web_bytes > MD_WEB_ENTITY_LIMIT) return MD_REJECTED;
            }
            if (!web_bytes) return MD_REJECTED;
        } else if (i+1 < argc && !web_start_limited && !strcmp(arg,"--web-max-starts")) {
            const char *limit=argv[++i];
            if (!*limit) return MD_REJECTED;
            for (; *limit; ++limit) {
                if (*limit<'0' || *limit>'9') return MD_REJECTED;
                web_starts=10u*web_starts+(size_t)(*limit-'0');
                if (web_starts>MD_MAX_TURNS) return MD_REJECTED;
            }
            web_start_limited=true;
        } else if (i + 1 < argc && strcmp(arg, "--effect-outbox") == 0) {
            effect_outbox = argv[++i];
        } else if (i + 1 < argc && (!strcmp(arg,"--effect-file") || !strcmp(arg,"--allow-write"))) {
            const char *value=argv[++i];
            if (!add_exact_path_grant(value,allowed_effect_files,&allowed_effect_file_count))
                return MD_REJECTED;
            if (!strcmp(arg,"--effect-file")) {
                if (explicit_effect_file && strcmp(explicit_effect_file,value)) return MD_REJECTED;
                explicit_effect_file=value;
            }
        } else if (i + 1 < argc && !ocr_assets && !strcmp(arg,"--ocr-assets")) {
            ocr_assets = argv[++i];
        } else if (i + 1 < argc && document_count < sizeof attachments/sizeof *attachments &&
                   (!strcmp(arg, "--document") || !strcmp(arg, "--attach"))) {
            attachments[document_count].path = argv[++i];
            if (document_count == 0) attachments[0].source = leading_source;
            ++document_count;
        } else if (i + 1 < argc && !strcmp(arg,"--source") &&
                   !(document_count ? attachments[document_count-1u].source : leading_source)) {
            const char *attribution = argv[++i];
            if (document_count) attachments[document_count-1u].source = attribution;
            else leading_source = attribution;
        } else if (i + 1 < argc && document_count && !attachments[document_count-1u].has_confidence &&
                   !strcmp(arg,"--source-confidence")) {
            Attachment *a=&attachments[document_count-1u];
            const char *value=argv[++i];
            if (!md_document_confidence_parse(value,strlen(value),&a->confidence)) {
                (void)put_line(stderr,diagnostic(locale,"出所の信頼度は0から1までの十進数で小数点以下6桁まで指定してください。",
                                                  "Source confidence must be a decimal from 0 to 1 with up to six decimal places."));
                return MD_REJECTED;
            }
            a->has_confidence=true;
        } else if (i + 1 < argc && document_count && !attachments[document_count-1u].part &&
                   (!strcmp(arg,"--document-sheet") || !strcmp(arg,"--document-page"))) {
            attachments[document_count-1u].part = argv[++i];
            attachments[document_count-1u].page = !strcmp(arg,"--document-page");
        } else {
            (void)usage(stderr);
            return MD_ERROR;
        }
    }
    effect_file=output_path ? output_path : explicit_effect_file ? explicit_effect_file :
                allowed_effect_file_count ? allowed_effect_files[0] : NULL;
    char bundled_knowledge[MD_KNOWLEDGE_PATH_LIMIT];
    if (!knowledge_dir) {
        if (!md_knowledge_default_directory(bundled_knowledge,sizeof bundled_knowledge,
                                            argc > 0 ? argv[0] : NULL)) {
            (void)put_line(stderr,diagnostic(locale,
                "実行ファイルと同梱知識の位置を解決できません。",
                "The bundled knowledge location could not be resolved."));
            return MD_ERROR;
        }
        knowledge_dir = bundled_knowledge;
    }
    if ((strcmp(locale,"ja") && strcmp(locale,"en")) ||
        (output_format && strcmp(output_format,"text") && strcmp(output_format,"jsonl"))) {
        (void)usage(stderr);
        return MD_ERROR;
    }

    if (effect_outbox && allowed_effect_file_count) {
        (void)put_line(stderr,diagnostic(locale,
            "作用の出力先はディレクトリか正確なファイルのどちらか一つを指定してください。",
            "Grant either an effect outbox or one exact effect file, not both."));
        return MD_REJECTED;
    }
    if (output_path && !exact_path_granted(output_path,allowed_effect_files,allowed_effect_file_count)) {
        (void)put_line(stderr,diagnostic(locale,
            "--output の保存先は --effect-file または --allow-write で許可した同一パスを指定してください。",
            "--output must match an exact path granted with --effect-file or --allow-write."));
        return MD_REJECTED;
    }
    bool effect_requested=effect_outbox || allowed_effect_file_count;

    if (preview_mode) {
        if (browser_mode || actor_explicit || conversation_explicit || state_path || actor_root ||
            input_id || lookup_input || input_version || supplied_turn || fork_case || fork_path ||
            at_result || history || result_id || branch_info || page || profiles || profile_wasm || allow_wasm_execution ||
            structured || multiline || trace || output_format || speech_id || asr_assets || wave_input ||
            binary_result || document_original || effect_requested || web_host_count || news_feed_count ||
            web_bytes || web_start_limited || document_count || part_count || leading_source || ocr_assets ||
            knowledge_explicit) {
            (void)put_line(stderr,diagnostic(locale,
                "プレビューモードでは言語とポートだけを指定してください。",
                "Preview mode accepts only a language and a port."));
            return MD_REJECTED;
        }
#ifdef _WIN32
        (void)put_line(stderr,diagnostic(locale,
            "プレビュー候補はPOSIXコンテナ向けです。Windowsではローカルブラウザー入口を使用してください。",
            "The preview candidate targets a POSIX container. Use the local browser entry on Windows."));
        return MD_REJECTED;
#else
        return md_http_browser_serve_preview(preview_port,locale,knowledge_dir);
#endif
    }

    if(actor_root && (state_path || fork_case || fork_path || at_result)) {
        (void)put_line(stderr,diagnostic(locale,"主体記憶の会話は指定ディレクトリ内に保存されます。",
                                              "Actor memory owns its case journals in the selected directory."));
        return MD_REJECTED;
    }
    bool keyed=input_id || lookup_input;
    char default_state[MD_KNOWLEDGE_PATH_LIMIT];
    if (!state_path && !actor_root && !keyed && !browser_mode) {
        if (!default_state_path(default_state,sizeof default_state,actor,conversation)) {
            (void)put_line(stderr,diagnostic(locale,
                "既定の会話保存先を利用できません。--state で保存先を指定してください。",
                "The local conversation state directory is unavailable. Specify --state."));
            return MD_ERROR;
        }
        state_path=default_state;
    }
    bool stored=state_path || actor_root;
    if (browser_mode && (!stored || structured || multiline || keyed || input_version || supplied_turn ||
        profiles || fork_case || fork_path || at_result || history || result_id || branch_info || page || allow_wasm_execution ||
        speech_id || wave_input || binary_result || document_original || output_format || trace)) {
        (void)put_line(stderr,diagnostic(locale,
            "ブラウザーモードには保存先を指定し、単一会話の通常入力設定を使ってください。",
            "Browser mode requires stored state and a single ordinary conversation configuration."));
        return MD_REJECTED;
    }
    if (multiline && (structured || lookup_input || profiles || speech_id || binary_result ||
        wave_input || fork_case || fork_path || at_result || history || result_id || branch_info || page)) {
        (void)put_line(stderr,diagnostic(locale,"--multiline は標準入力から一つの自然文依頼を受け付けます。",
                                          "--multiline requires one natural-language request on standard input."));
        return MD_REJECTED;
    }
    const char *binary_read=binary_result ? binary_result : document_original;
    if (binary_read && (!stored || (binary_result && document_original) ||
        !md_identifier(binary_read,strlen(binary_read)) || multiline ||
        structured || keyed || input_version || supplied_turn || fork_case || fork_path || at_result ||
        history || result_id || branch_info || page || speech_id || asr_assets || wave_input ||
        document_count || leading_source || ocr_assets || profiles || profile_wasm || allow_wasm_execution ||
        effect_requested || web_host_count || news_feed_count || web_bytes || web_start_limited || output_format || trace)) {
        (void)usage(stderr);
        return MD_REJECTED;
    }
    if (((input_version || supplied_turn) && !keyed) || (keyed &&
        (!stored || (input_id && lookup_input) || profiles || wave_input || asr_assets || speech_id ||
         document_count || ocr_assets || leading_source || fork_case || fork_path || at_result || history ||
         result_id || branch_info || page || (lookup_input && (allow_wasm_execution || effect_requested || web_host_count || web_bytes || web_start_limited ||
         news_feed_count || supplied_turn || structured))))) {
        (void)usage(stderr);return MD_REJECTED;
    }
    if ((profile_wasm && !profiles) || (profiles && (structured || speech_id || wave_input))) {
        (void)usage(stderr); return MD_REJECTED;
    }
    if (fork_case || fork_path || at_result || history || result_id || branch_info || page) {
        unsigned modes=(fork_case!=NULL)+(history!=NULL)+(result_id!=NULL)+(branch_info?1u:0u);
        if (!stored || modes!=1 || ((fork_case==NULL)!=(fork_path==NULL)) ||
            (at_result && !fork_case) || (page && !history) || structured || trace ||
            (history && strcmp(history,"own") && strcmp(history,"inherited")) ||
            speech_id || asr_assets || wave_input || document_count || leading_source || ocr_assets || allow_wasm_execution ||
            effect_requested || web_host_count || news_feed_count || profiles) {
            (void)usage(stderr);
            return MD_REJECTED;
        }
        MdSession *prior=actor_root ? md_session_open_actor_memory(actor,conversation,locale,actor_root,knowledge_dir,true,false) :
                                     md_session_open_existing(actor,conversation,locale,state_path,knowledge_dir);
        bool json=output_format && !strcmp(output_format,"jsonl");
        bool ok=false;
        if (prior && fork_case) {
            char marker[MD_RECORD_LIMIT+1];
            ok=md_session_fork(prior,fork_case,fork_path,at_result,marker) && put_line(stdout,marker);
        } else if (prior && branch_info) {
            const char *marker=md_session_branch_info(prior);
            ok=put_line(stdout,marker ? marker : "null");
        } else if (prior) {
            ok=md_session_history(prior,history && !strcmp(history,"inherited"),page?page:1,
                                  result_id,print_history,&json);
        }
        md_session_close(prior);
        if (!ok) (void)put_line(stderr,diagnostic(locale,
            "指定の会話・確定結果・履歴または新規の分岐先を確認できませんでした。",
            "Could not verify the case, committed result, history or new branch destination."));
        return ok ? MD_OK : MD_REJECTED;
    }
    if ((effect_requested || web_host_count) && !stored) {
        (void)put_line(stderr,diagnostic(locale,"作用には会話の保存先が必要です。",
                                          "Effects require a session journal."));
        return MD_ERROR;
    }
    if ((!browser_mode && wave_input && !asr_assets) ||
        (browser_mode && wave_input) || (wave_input && (speech_id || structured))) {
        (void)usage(stderr);
        return MD_REJECTED;
    }
    if (speech_id && (!stored || !md_identifier(speech_id,strlen(speech_id)) ||
                       structured || output_format || document_count || effect_requested || web_host_count)) {
        (void)usage(stderr);
        return MD_REJECTED;
    }
    if (leading_source && !document_count) {
        (void)usage(stderr);
        return MD_ERROR;
    }
    if (document_count) {
        size_t capacity=document_count;
        for (size_t i=0;i<document_count;++i)
            if (attachment_suffix(document_label(attachments[i].path),".pdf")) {
                capacity+=MD_MEDIA_PART_LIMIT;
                break;
            }
        *owned_media=calloc(capacity,sizeof **owned_media);
        if (!*owned_media) return MD_ERROR;
    }
    for (size_t i = 0; i < document_count; ++i) {
        Attachment *a = &attachments[i];
        a->label = document_label(a->path);
        size_t label_size = strlen(a->label);
        size_t source_size = a->source ? strlen(a->source) : 0;
        size_t part_size = a->part ? strlen(a->part) : 0;
        if (!label_size || label_size > MD_DOCUMENT_LABEL_LIMIT ||
            !md_document_text_valid(a->label,label_size,false) ||
            (a->source && (!source_size || source_size > MD_DOCUMENT_SOURCE_LIMIT ||
                           !md_document_text_valid(a->source,source_size,false))) ||
            (a->part && (!part_size || part_size > MD_DOCUMENT_LABEL_LIMIT ||
                          !md_document_text_valid(a->part,part_size,false)))) {
            (void)put_line(stderr,diagnostic(locale,"資料名・シート名または出典の指定が不正です。",
                                              "The document name, worksheet name or source is invalid."));
            return MD_REJECTED;
        }
        bool csv=md_document_csv_name(a->label);
        bool plaintext=md_document_media_plain_text(a->label);
        if (a->has_confidence && (!a->source || !plaintext || csv || a->part || profiles)) {
            (void)put_line(stderr,diagnostic(locale,"--source-confidence は通常の平文資料に --source と組み合わせて指定してください。",
                                              "--source-confidence requires --source on a plain-text document in the standard session."));
            return MD_REJECTED;
        }
        bool pdf=attachment_suffix(a->label,".pdf");
        if (a->part && a->page!=pdf) {
            (void)put_line(stderr,diagnostic(locale,"資料形式とシートまたはページの指定が一致しません。",
                                              "The worksheet or page selector does not match the document format."));
            return MD_REJECTED;
        }
        bool whole_pdf=pdf && (!a->part || !strcmp(a->part,"all"));
        size_t read_limit=plaintext ? MD_PLAINTEXT_DOCUMENT_LIMIT :
            whole_pdf ? MD_MEDIA_PDF_INPUT_LIMIT : MD_MEDIA_INPUT_LIMIT;
        char *original = malloc(read_limit+1u);
        if (!original) return MD_ERROR;
        size_t length = 0;
        MdStatus status = read_document(a->path,original,read_limit,&length);
        bool wasm=attachment_suffix(a->label,".wasm");
        bool binary=attachment_suffix(a->label,".bin") ||
                    (wasm && length>(MD_DOCUMENT_LIMIT-168u)/4u*3u);
        if (binary && status==MD_OK) {
            if (!length || length>MD_BINARY_DOCUMENT_LIMIT || a->part || profiles ||
                (wasm && (length<8u || !md_artifact_valid(MD_ARTIFACT_WASM,original,8u)))) {
                free(original);
                (void)put_line(stderr,diagnostic(locale,"バイナリ資料の形式、容量または指定が不正です。",
                                                  "The binary attachment format, size or selection is invalid."));
                return MD_REJECTED;
            }
            owned_binary[i]=original;
            parts[part_count++]=(AttachedPart){.attachment=a,.binary=original,.binary_size=length,
                                               .format=wasm ? MD_ATTACHMENT_WASM : MD_ATTACHMENT_BIN};
            continue;
        }
        if (status==MD_OK && length>MD_DOCUMENT_LIMIT && plaintext) {
            if (length>MD_PLAINTEXT_DOCUMENT_LIMIT || a->part || profiles ||
                !(csv ? md_document_csv_text(original,length) :
                                                     md_document_text_valid(original,length,true))) {
                free(original);
                (void)put_line(stderr,diagnostic(locale,"テキスト資料の形式、容量または指定が不正です。",
                                                  "The text attachment format, size or selection is invalid."));
                return MD_REJECTED;
            }
            owned_binary[i]=original;
            parts[part_count++]=(AttachedPart){.attachment=a,.binary=original,.binary_size=length,
                                               .format=MD_ATTACHMENT_TEXT};
            continue;
        }
        MdMediaDocument *decoded=*owned_media+(pdf ? document_count : part_count);
        char *pdf_text=pdf && status==MD_OK ? malloc(MD_MEDIA_PDF_TEXT_LIMIT+MD_MEDIA_PART_LIMIT) : NULL;
        if (pdf && status==MD_OK && !pdf_text) { free(original); return MD_ERROR; }
        size_t count=0;
        MdMediaStatus media = status == MD_OK ?
                              md_document_media_read_parts(a->label,original,length,a->part,ocr_assets,
                                                           decoded,pdf ? MD_MEDIA_PART_LIMIT : 1u,&count,pdf_text) :
                              MD_MEDIA_INVALID;
        for (size_t n=0;media == MD_MEDIA_OK && n<count;++n) {
            MdMediaDocument *projected=&decoded[n];
            const char *text=md_document_media_text(projected,pdf_text);
            bool valid=csv ? md_document_csv_text(text,projected->bytes) :
                             md_document_text_valid(text,projected->bytes,true);
            if (valid) continue;
            if (!projected->page_count) { media=MD_MEDIA_INVALID; continue; }
            projected->page_status=MD_MEDIA_INVALID;
            projected->text[0]='\0'; projected->bytes=0;
            projected->ocr=(MdOcrLayout){0};
        }
        if (status != MD_OK || media != MD_MEDIA_OK) {
            free(original);
            free(pdf_text);
            if (status == MD_ERROR) {
                (void)put_line(stderr,diagnostic(locale,"資料ファイルを読み取れませんでした。",
                                                  "The document file could not be read."));
                return status;
            }
            if (media == MD_MEDIA_PART_REQUIRED)
                (void)put_line(stderr,diagnostic(locale,"--document-sheet または --document-page で対象を指定してください。",
                                                  "Select the worksheet or page with --document-sheet or --document-page."));
            else if (media == MD_MEDIA_PART_NOT_FOUND)
                (void)put_line(stderr,diagnostic(locale,"指定したシートまたはページは資料にありません。",
                                                  "The requested worksheet or page is absent."));
            else if (media == MD_MEDIA_NO_TEXT)
                (void)put_line(stderr,diagnostic(locale,"資料から引用可能な文字を読み取れませんでした。",
                                                  "No readable text was found in this document."));
            else if (media == MD_MEDIA_ENCRYPTED)
                (void)put_line(stderr,diagnostic(locale,"暗号化された資料は本文を読み込めません。",
                                                  "The encrypted document could not be read."));
            else if (media == MD_MEDIA_UNAVAILABLE || media == MD_MEDIA_UNSUPPORTED)
                (void)put_line(stderr,diagnostic(locale,"この実行環境では資料形式を読み込めません。",
                                                  "The document format is unavailable in this build."));
            else
                (void)put_line(stderr,diagnostic(locale,"資料の内容が不正か、読み取り範囲の上限を超えています。",
                                                  "The document is invalid or exceeds the supported limits."));
            return MD_REJECTED;
        }
        if (pdf) {
            MdPdfPage pages[MD_DOCUMENT_PDF_PAGES];
            if (count>MD_DOCUMENT_PDF_PAGES) { free(pdf_text); free(original); return MD_ERROR; }
            for (size_t n=0;n<count;++n)
                pages[n]=(MdPdfPage){md_document_media_text(&decoded[n],pdf_text),decoded[n].bytes,
                                     md_document_media_projection(&decoded[n])};
            MdBinaryOutput packed={0};
            bool ready=md_pdf_bundle_pack(original,length,pages,count,&packed);
            free(pdf_text);
            free(original);
            if (!ready) return MD_ERROR;
            owned_binary[i]=packed.data;
            parts[part_count++]=(AttachedPart){.attachment=a,.binary=packed.data,.binary_size=packed.size,
                                               .format=MD_ATTACHMENT_PDF};
        } else {
            free(original);
            if (count!=1) return MD_ERROR;
            parts[part_count++]=(AttachedPart){.attachment=a,.media=decoded};
        }
    }

    char line[MD_RECORD_LIMIT+2];
    size_t initial_length=0;
    if (input_id || multiline) {
        LineStatus read_status=read_request(line,&initial_length,multiline);
        if (read_status!=LINE_OK || !initial_length) {
            if (!multiline) return MD_REJECTED;
            const char *message=read_status==LINE_TOO_LONG ?
                diagnostic(locale,"入力が上限を超えました。","The input exceeds the record limit.") :
                read_status==LINE_INVALID ?
                diagnostic(locale,"入力の符号化が不正です。","The input has invalid encoding.") :
                read_status==LINE_IO_ERROR ?
                diagnostic(locale,"入力を読み取れません。","The input stream could not be read.") :
                diagnostic(locale,"標準入力に依頼がありません。","Standard input contained no request.");
            if (!put_line(stderr,message) || read_status==LINE_IO_ERROR) return MD_ERROR;
            return MD_REJECTED;
        }
    }
    MdSession *session = actor_root ? md_session_open_actor_memory(actor,conversation,locale,actor_root,knowledge_dir,
                                                     lookup_input!=NULL || speech_id!=NULL || binary_read!=NULL,
                                                     keyed || browser_mode) :
                         (keyed || browser_mode) ? md_session_open_request(actor,conversation,locale,state_path,knowledge_dir,lookup_input!=NULL) :
                         (speech_id || binary_read) ?
                             md_session_open_existing(actor,conversation,locale,state_path,knowledge_dir) :
                             md_session_open_configured(actor,conversation,locale,state_path,knowledge_dir);
    if (session == NULL) {
        (void)put_line(stderr, diagnostic(locale, "会話を開始できません。",
                                          "The session could not be opened."));
        return MD_ERROR;
    }

    if (speech_id) {
        MdStatus status=speak_result(session,speech_id,locale,trace);
        md_session_close(session);
        return status;
    }
    if (binary_read) {
        const void *data;
        size_t bytes;
        bool found=document_original ? md_session_document_original(session,binary_read,&data,&bytes) :
                                       md_session_binary_result(session,binary_read,&data,&bytes);
        MdStatus status=found ? ((fwrite(data,1,bytes,stdout)==bytes && fflush(stdout)==0) ?
                                MD_OK : MD_ERROR) : MD_REJECTED;
        if (!found) (void)put_line(stderr,document_original ? diagnostic(locale,
            "指定した資料の原本の保存記録が見つかりません。","No retained original matches that document.") :
            diagnostic(locale,"指定した出力の保存記録が見つかりません。",
                                                       "No retained binary output matches that result."));
        md_session_close(session);
        return status;
    }
    for (size_t i = 0; i < web_host_count; ++i) {
        if (md_session_grant_web_host(session,web_hosts[i])) continue;
        (void)put_line(stderr,diagnostic(locale,"ウェブ取得先のホストを設定できませんでした。",
                                          "The web acquisition host could not be configured."));
        md_session_close(session);
        return MD_ERROR;
    }
    if ((web_bytes && !md_session_set_web_budget(session,web_bytes)) ||
        (web_start_limited && !md_session_set_web_start_budget(session,web_starts))) {
        (void)put_line(stderr,diagnostic(locale,"ウェブ取得枠には許可ホストが必要です。",
                                         "A web acquisition budget requires a granted host."));
        md_session_close(session);
        return MD_ERROR;
    }
    for (size_t i = 0; i < news_feed_count; ++i) {
        if (md_session_set_news_feed(session,news_feeds[i])) continue;
        (void)put_line(stderr,diagnostic(locale,"ニュースの一覧URLは許可ホストに属するHTTPS URLを指定してください。",
                                         "The news listing requires an HTTPS URL on the granted host."));
        md_session_close(session);
        return MD_ERROR;
    }
    if ((effect_outbox && !md_session_grant_effect_outbox(session,effect_outbox)) ||
        (effect_file && !md_session_grant_effect_file(session,effect_file))) {
        (void)put_line(stderr,diagnostic(locale,"作用の出力先を開くか照合することができませんでした。",
                                          "The effect target could not be opened or reconciled."));
        md_session_close(session);
        return MD_ERROR;
    }

    bool output_json = output_format ? !strcmp(output_format,"jsonl") : structured;
    const char *selected_output_path=effect_file;
    const char *default_output_path=effect_file;
    bool output_unresolved=false,output_one_shot=false;
    if (keyed) {
        if (input_id && allow_wasm_next) {
            md_session_allow_wasm_once(session);
            allow_wasm_next=false;
        }
        MdResult result={0};
        unsigned version=input_version?input_version:1u;
        MdStatus status=lookup_input ? md_session_lookup_input(session,lookup_input,version,&result) :
                         md_session_step_keyed(session,input_id,version,supplied_turn?expected_turn:MD_CURRENT_TURN,
                                               line,initial_length,structured,&result);
        bool written=report_result(&result,status,trace,output_json,locale);
        md_result_release(&result);md_session_close(session);
        return written?status:MD_ERROR;
    }
    for (size_t i = 0; i < part_count; ++i) {
        const Attachment *a=parts[i].attachment;
        const MdMediaDocument *m=parts[i].media;
        MdResult result = {0};
        MdStatus status;
        if (parts[i].format==MD_ATTACHMENT_PDF) {
            status=md_session_submit_pdf(session,a->label,a->source,parts[i].binary,parts[i].binary_size,&result);
        } else if (parts[i].format==MD_ATTACHMENT_TEXT || (!parts[i].binary && m->kind==MD_MEDIA_TEXT)) {
            const char *text=parts[i].binary ? parts[i].binary : m->text;
            size_t bytes=parts[i].binary ? parts[i].binary_size : m->bytes;
            status=a->has_confidence ?
                md_session_submit_document_confidence(session,a->label,a->source,text,bytes,a->confidence,&result) :
                md_session_submit_document(session,a->label,a->source,text,bytes,&result);
        } else if (parts[i].binary) {
            status=md_session_submit_binary(session,a->label,a->source,parts[i].binary,
                                            parts[i].binary_size,parts[i].format==MD_ATTACHMENT_WASM,&result);
        } else {
            MdDocumentProjection p=md_document_media_projection(m);
            status=md_session_submit_projected(session,a->label,a->source,m->text,m->bytes,&p,&result);
        }
        bool written = report_result(&result,status,trace,output_json,locale);
        md_result_release(&result);
        if (!written || status != MD_OK) {
            md_session_close(session);
            return written ? status : MD_ERROR;
        }
    }

    if (wave_input) {
        MdStatus status=submit_voice_input(session,asr_assets,wave_input,NULL,0u,&allow_wasm_next,
                                           trace,output_json,locale);
        if (status!=MD_OK) {md_session_close(session);return status;}
    }

    if (browser_mode) {
        MdStatus status=md_http_browser_serve(session,browser_port,locale,actor,conversation,
                                              state_path,knowledge_dir,ocr_assets,asr_assets);
        md_session_close(session);
        return status;
    }

    PurposeChoice *choice=profiles ? calloc(1,sizeof *choice) : NULL;
    if (profiles && !choice) { md_session_close(session); return MD_ERROR; }
    if (choice) choice->allow_wasm=profile_wasm;
    int exit_status = MD_OK;
    unsigned char *pending_voice=NULL;
    size_t pending_voice_bytes=0;
    for (;;) {
        size_t length = initial_length;
        LineStatus read_status = multiline ? LINE_OK : read_request(line,&length,false);
        if (read_status == LINE_EOF) {
            break;
        }
        if (read_status == LINE_DISCARD_LIMIT) {
            (void)put_line(stderr, diagnostic(locale, "入力行の区切りがなく、読み取り上限に達しました。",
                                              "An unterminated input line exceeded the reading budget."));
            exit_status = MD_ERROR;
            break;
        }
        if (read_status == LINE_IO_ERROR) {
            (void)put_line(stderr, diagnostic(locale, "入力を読み取れません。",
                                              "The input stream could not be read."));
            exit_status = MD_ERROR;
            break;
        }
        if (read_status != LINE_OK) {
            allow_wasm_next=false;
            const char *message =
                read_status == LINE_TOO_LONG
                    ? diagnostic(locale, "入力行が上限を超えました。",
                                 "The input line exceeds the record limit.")
                    : diagnostic(locale, "入力行の符号化が不正です。",
                                 "The input line has invalid encoding.");
            if (!put_line(stderr, message)) {
                exit_status = MD_ERROR;
                break;
            }
            exit_status = MD_REJECTED;
            continue;
        }

        if (!strncmp(line,"/output",7) &&
            (!line[7] || line[7]==' ' || line[7]=='\t')) {
            char *path=line+7;
            while (*path==' ' || *path=='\t') ++path;
            size_t path_size=strlen(path);
            while (path_size && (path[path_size-1u]==' ' || path[path_size-1u]=='\t'))
                path[--path_size]='\0';
            if (path_size && path[0]=='"') {
                if (path_size<2u || path[path_size-1u]!='"') path_size=0;
                else {
                    memmove(path,path+1u,path_size-2u);
                    path_size-=2u;
                    path[path_size]='\0';
                }
            }
            const char *granted_path=path_size ? exact_path_grant(path,allowed_effect_files,
                                                                  allowed_effect_file_count) : NULL;
            if (!path_size) {
                if (output_unresolved)
                    (void)put_line(stderr,diagnostic(locale,
                        "保存先が未確定です。許可済みパスで /output PATH を再指定してください。",
                        "The output path is unresolved. Select a granted path with /output PATH."));
                else if (selected_output_path) {
                    char message[MD_RECORD_LIMIT+1];
                    int n=snprintf(message,sizeof message,"次の発話の保存先: %s",selected_output_path);
                    if (n>0 && (size_t)n<sizeof message) (void)put_line(stderr,message);
                } else
                    (void)put_line(stderr,diagnostic(locale,"保存先を指定するには /output PATH と入力してください。",
                                                      "Select a granted output path with /output PATH."));
            } else if (!allowed_effect_file_count) {
                (void)put_line(stderr,diagnostic(locale,
                    "保存先を使うには起動時に --allow-write PATH を指定してください。",
                    "Grant an exact output path at startup with --allow-write PATH."));
            } else if (!strcmp(path,"off")) {
                if (md_session_select_effect_file(session,NULL)) {
                    selected_output_path=NULL;
                    output_one_shot=false;
                    default_output_path=NULL;
                    output_unresolved=false;
                    (void)put_line(stderr,diagnostic(locale,"次の発話の保存指定を解除しました。",
                                                      "The next output selection was cleared."));
                } else {
                    output_unresolved=true;
                    (void)put_line(stderr,diagnostic(locale,
                        "作用結果が未確定です。照合する許可済みパスを /output PATH で選んでください。",
                        "An effect is unresolved. Select its granted path with /output PATH to reconcile it."));
                }
            } else if (!granted_path) {
                output_unresolved=true;
                (void)put_line(stderr,diagnostic(locale,
                    "WRITE_PERMISSION_MISSING: 起動時に --allow-write で許可した保存先を指定してください。",
                    "WRITE_PERMISSION_MISSING: select an exact path granted at startup with --allow-write."));
            } else {
                bool selected=md_session_select_effect_file(session,granted_path);
                selected_output_path=granted_path;
                output_one_shot=true;
                output_unresolved=!selected;
                (void)put_line(stderr,selected ? diagnostic(locale,"次の発話の保存先を選択しました。",
                                                            "Selected the output path for the next request.") :
                                                 diagnostic(locale,
                                                            "保存結果を照合できません。/output PATH で同じ許可先を再指定してください。",
                                                            "An output is unresolved. Re-select its granted path with /output PATH."));
            }
            continue;
        }

        if (command_exact(line,"/record off")) {
            if (pending_voice) {
                md_memory_release(pending_voice);
                pending_voice=NULL;
                pending_voice_bytes=0;
                (void)put_line(stderr,diagnostic(locale,"一時保持した音声を破棄しました。",
                                                  "Discarded the staged voice recording."));
            } else {
                (void)put_line(stderr,diagnostic(locale,"破棄する一時音声はありません。",
                                                  "There is no staged voice recording to discard."));
            }
            continue;
        }

        if (!strcmp(line,"/allow-exec")) {
            allow_wasm_next=false;
            if (choice && choice->held) {
                (void)put_line(stderr,diagnostic(locale,"先に用途を確定してください。","Select a profile before granting WASM execution."));
            } else if (choice && choice->selected && (!choice->profile.wasm || !choice->allow_wasm)) {
                (void)put_line(stderr,diagnostic(locale,"現在の用途ではWASM実行が許可されていません。",
                                                  "The selected profile does not permit WASM execution."));
            } else {
                allow_wasm_next=true;
                (void)put_line(stderr,diagnostic(locale,"次の発話1件だけWASM実行を許可しました。",
                                                  "WASM execution is allowed for the next request only."));
            }
            continue;
        }

        if (choice && choice->held &&
            (command_line(line,"/listen") || command_line(line,"/record"))) {
            (void)put_line(stderr,diagnostic(locale,"用途が未確定のため音声入力を送信できません。先に用途を確定してください。",
                                              "Voice input is held until the unresolved profile is selected or cleared."));
            exit_status=MD_REJECTED;
            continue;
        }

        if (command_exact(line,"/record send")) {
            if (!pending_voice) {
                (void)put_line(stderr,diagnostic(locale,"送信する一時音声がありません。先に /record を実行してください。",
                                                  "There is no staged voice recording. Start one with /record."));
                exit_status=MD_REJECTED;
                continue;
            }
            if (output_unresolved) {
                (void)put_line(stderr,diagnostic(locale,"入力を送信していません。保存先を /output PATH で確定してください。",
                                                  "Input was not sent. Resolve the output selection with /output PATH."));
                exit_status=MD_REJECTED;
                continue;
            }
            MdStatus status=submit_voice_input(session,asr_assets,NULL,pending_voice,pending_voice_bytes,
                                               &allow_wasm_next,trace,output_json,locale);
            md_memory_release(pending_voice);
            pending_voice=NULL;
            pending_voice_bytes=0;
            if (status==MD_ERROR) { exit_status=MD_ERROR; break; }
            if (status==MD_REJECTED) exit_status=MD_REJECTED;
            continue;
        }

        if (pending_voice) {
            (void)put_line(stderr,diagnostic(locale,"一時音声があります。/record send で送信するか /record off で破棄してください。",
                                              "A voice recording is staged. Use /record send or /record off before another request."));
            exit_status=MD_REJECTED;
            continue;
        }

        if (command_line(line,"/listen")) {
            char *path=NULL;
            if (output_unresolved) {
                (void)put_line(stderr,diagnostic(locale,"入力を送信していません。保存先を /output PATH で確定してください。",
                                                  "Input was not sent. Resolve the output selection with /output PATH."));
                exit_status=MD_REJECTED;
                continue;
            }
            if (!voice_path_argument(line,&path) || !asr_assets) {
                (void)put_line(stderr,diagnostic(locale,"使い方: --asr-assets DIR を付けて /listen WAV_PATH と入力してください。",
                                                  "Use --asr-assets DIR at startup, then enter /listen WAV_PATH."));
                exit_status=MD_REJECTED;
                continue;
            }
            MdStatus status=submit_voice_input(session,asr_assets,path,NULL,0u,&allow_wasm_next,
                                               trace,output_json,locale);
            if (status==MD_ERROR) { exit_status=MD_ERROR; break; }
            if (status==MD_REJECTED) exit_status=MD_REJECTED;
            continue;
        }

        if (command_line(line,"/record")) {
            unsigned seconds=0;
            if (output_unresolved) {
                (void)put_line(stderr,diagnostic(locale,"入力を送信していません。保存先を /output PATH で確定してください。",
                                                  "Input was not sent. Resolve the output selection with /output PATH."));
                exit_status=MD_REJECTED;
                continue;
            }
            if (!record_seconds_argument(line,&seconds) || !asr_assets) {
                (void)put_line(stderr,diagnostic(locale,"使い方: --asr-assets DIR を付けて /record [1-10秒] と入力してください。",
                                                  "Use --asr-assets DIR at startup, then enter /record [1-10 seconds]."));
                exit_status=MD_REJECTED;
                continue;
            }
#ifdef _WIN32
            if (!input_console) {
                (void)put_line(stderr,diagnostic(locale,"マイク録音には対話コンソールが必要です。",
                                                  "Microphone recording requires an interactive Windows console."));
                exit_status=MD_REJECTED;
                continue;
            }
#endif
            (void)put_line(stderr,diagnostic(locale,"録音を開始します。","Recording started."));
            unsigned char *recorded=NULL;
            size_t recorded_bytes=0;
            MdStatus status=md_voice_record_wav(seconds,&recorded,&recorded_bytes);
            if (status!=MD_OK) {
                md_memory_release(recorded);
                (void)put_line(stderr,diagnostic(locale,"マイクから音声を録音できませんでした。",
                                                  "The microphone recording could not be captured in this environment."));
                if (status==MD_ERROR) { exit_status=MD_ERROR; break; }
                exit_status=MD_REJECTED;
                continue;
            }
            pending_voice=recorded;
            pending_voice_bytes=recorded_bytes;
            (void)put_line(stderr,diagnostic(locale,"録音をメモリに一時保持しました。/record send で送信してください。",
                                              "Recording staged in memory. Use /record send to submit it."));
            continue;
        }
        bool purpose_request=choice && !document_count && !part_count && !leading_source &&
                             md_purpose_request(line);
        if (choice && !purpose_request && !strncmp(line,"/profile",8) &&
            (!line[8] || line[8]==' ' || line[8]=='\t')) {
            if (!profile_command(session,choice,profiles,actor,parts,part_count,line+8,locale)) {
                choice->selected=false;
                choice->held=true;
                md_session_restrict_purpose(session,NULL,false);
                md_purpose_release(&choice->profile);
                (void)put_line(stderr,diagnostic(locale,"用途を確定できません。選び直すか /profile off で解除してください。",
                                                  "Profile unresolved. Select a saved profile or use /profile off."));
                exit_status=MD_REJECTED;
            }
            continue;
        }
        if (output_unresolved) {
            (void)put_line(stderr,diagnostic(locale,"入力を送信していません。保存先を /output PATH で確定してください。",
                                              "Input was not sent. Resolve the output selection with /output PATH."));
            exit_status=MD_REJECTED;
            continue;
        }
        bool allow_wasm_turn=allow_wasm_next;
        allow_wasm_next=false;
        if (choice && (choice->held || (purpose_request && !choice->selected))) {
            (void)put_line(stderr,diagnostic(locale,"用途未確定のため送信を保留しました。","Input held until profile selection."));
            exit_status=MD_REJECTED; continue;
        }
        MdResult result = {0};
        MdStatus status;
        bool submitted=false;
        if (purpose_request && !md_session_use_documents(session,&choice->profile,choice->ids)) {
            status=MD_REJECTED;
        } else {
            if (allow_wasm_turn) md_session_allow_wasm_once(session);
            submitted=true;
            status=purpose_request ?
                md_session_run_purpose(session,&choice->profile,choice->ids,line,&result) :
                md_session_step(session,line,length,structured,&result);
        }
        if (submitted && output_one_shot) {
            output_one_shot=false;
            const char *restore=default_output_path;
            if (md_session_select_effect_file(session,restore)) selected_output_path=restore;
            else {
                output_unresolved=true;
                (void)put_line(stderr,diagnostic(locale,
                    "作用結果が未確定です。照合する許可済みパスを /output PATH で選んでください。",
                    "An effect is unresolved. Select its granted path with /output PATH to reconcile it."));
            }
        }
        bool written = report_result(&result,status,trace,output_json,locale);
        md_result_release(&result);
        if (!written || status == MD_ERROR) {
            exit_status = MD_ERROR;
            break;
        }
        if (status == MD_REJECTED) {
            exit_status = MD_REJECTED;
        }
        if (multiline) break;
    }

    md_session_close(session);
    md_memory_release(pending_voice);
    if (choice) md_purpose_release(&choice->profile);
    free(choice);
    return exit_status;
}

static int run_cli(int argc,char **argv)
{
    MdMediaDocument *owned_media=NULL;
    void *owned_binary[8]={0};
    int status=run_cli_owned(argc,argv,&owned_media,owned_binary);
    free(owned_media);
    for (size_t i=0;i<sizeof owned_binary/sizeof *owned_binary;++i) free(owned_binary[i]);
    return status;
}

#ifdef _WIN32
int wmain(int argc, wchar_t **wide_argv)
{
    if (argc < 1 || argc > 64) return MD_ERROR;
    char *utf8_argv[65] = {0};
    int result = MD_ERROR;
    int i = 0;
    for (; i < argc; ++i) {
        int count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide_argv[i],
                                        -1, NULL, 0, NULL, NULL);
        if (count < 1 || count > 32768) break;
        utf8_argv[i] = malloc((size_t)count);
        if (!utf8_argv[i] || !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
                                               wide_argv[i], -1, utf8_argv[i],
                                               count, NULL, NULL)) break;
    }
    if (i == argc) result = run_cli(argc, utf8_argv);
    for (int j = 0; j < argc; ++j) free(utf8_argv[j]);
    return result;
}
#else
int main(int argc, char **argv) { return run_cli(argc, argv); }
#endif

