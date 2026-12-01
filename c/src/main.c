#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "md.h"
#include "common/json.h"
#include "core/document.h"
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

/* Read one physical record. Allow one additional unit for the CR in CRLF. */
static LineStatus read_line(char bytes[MD_RECORD_LIMIT + 2], size_t *length)
{
    size_t count = 0;
    size_t discarded = 0;
    bool too_long = false;
    bool failed = false;
    int last = 0;
#ifdef _WIN32
    wchar_t wide[MD_RECORD_LIMIT + 1];
#endif
    int unit;
    while ((unit = read_unit(&failed)) != EOF && unit != '\n') {
        if (count > (size_t)MD_RECORD_LIMIT) {
            too_long = true;
            /* Stop an unterminated oversized stream instead of draining it forever. */
            if (++discarded == (size_t)MD_RECORD_LIMIT * 4u) return LINE_DISCARD_LIMIT;
            continue;
        }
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
    if (unit == '\n' && count != 0 && last == '\r') {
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
    if (memchr(bytes, '\0', count) != NULL) {
        return LINE_INVALID;
    }
    bytes[count] = '\0';
    *length = count;
    return LINE_OK;
}

static bool document_text_valid(const char *text, size_t size, bool multiline)
{
    if (!md_utf8_valid(text, size) ||
        (size >= 3 && memcmp(text, "\xef\xbb\xbf", 3) == 0)) return false;
    for (size_t i = 0; i < size; ++i) {
        unsigned char ch = (unsigned char)text[i];
        if (ch < 0x20 && !(multiline && (ch == '\t' || ch == '\r' || ch == '\n'))) {
            return false;
        }
        if (ch == 0x7f || (ch == 0xc2 && i + 1 < size &&
                           (unsigned char)text[i + 1] >= 0x80 &&
                           (unsigned char)text[i + 1] <= 0x9f)) return false;
    }
    return true;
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

static MdStatus read_document(const char *path, char text[MD_MEDIA_INPUT_LIMIT + 1],
                              size_t *size)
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
        if (length.QuadPart <= 0 || length.QuadPart > MD_MEDIA_INPUT_LIMIT) {
            status = MD_REJECTED;
        } else if (ReadFile(file, text, MD_MEDIA_INPUT_LIMIT + 1, &count, NULL) &&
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
        if (info.st_size <= 0 || info.st_size > MD_MEDIA_INPUT_LIMIT) {
            status = MD_REJECTED;
        } else {
            while (total <= MD_MEDIA_INPUT_LIMIT) {
                ssize_t count = read(file, text + total, MD_MEDIA_INPUT_LIMIT + 1 - total);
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
    return put_line(stream, "Usage: minidora [--jsonl] [--trace] [--actor ID] [--case ID] [--lang ja|en] [--output text|jsonl]") &&
           put_line(stream, "                [--state FILE] [--knowledge DIR] [--effect-outbox DIR] [--allow-web HOST]") &&
           put_line(stream, "                [--document FILE [--document-sheet NAME | --document-page N] [--source URI]] ...") &&
           put_line(stream, "       minidora --version") &&
           put_line(stream, "Read one UTF-8 request per line. Close input to exit.") &&
           put_line(stream, "--jsonl reads structured records. --output changes the output format.") &&
           put_line(stream, "--document registers local UTF-8 text or a supported worksheet before reading requests.") &&
           put_line(stream, "--source records the supplied attribution without fetching it.") &&
           put_line(stream, "--trace writes decision records to stderr.");
}

static const char *diagnostic(const char *locale, const char *ja, const char *en)
{
    return strcmp(locale, "ja") == 0 ? ja : en;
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
    const char *response = output_json
        ? (result->effect_wire ? result->effect_wire : result->wire)
        : result->text;
    return response != NULL && put_line(stdout, response);
}

typedef struct {
    const char *path, *source, *part, *label;
    bool page;
    MdMediaDocument media;
} Attachment;

static int run_cli(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1],"--pdf-worker"))
        return md_document_pdf_worker(argv[2]);
    const char *actor = "local";
    const char *conversation = "default";
    const char *locale = "ja";
    const char *state_path = NULL;
    const char *effect_outbox = NULL;
    const char *web_host = NULL;
    const char *output_format = NULL;
    const char *knowledge_dir = NULL;
    const char *leading_source = NULL;
    Attachment attachments[8] = {0};
    size_t document_count = 0;
    bool structured = false;
    bool trace = false;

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
        } else if (strcmp(arg, "--trace") == 0) {
            trace = true;
        } else if (i + 1 < argc && strcmp(arg, "--actor") == 0) {
            actor = argv[++i];
        } else if (i + 1 < argc && strcmp(arg, "--case") == 0) {
            conversation = argv[++i];
        } else if (i + 1 < argc && strcmp(arg, "--lang") == 0) {
            locale = argv[++i];
        } else if (i + 1 < argc && strcmp(arg, "--output") == 0) {
            output_format = argv[++i];
        } else if (i + 1 < argc && strcmp(arg, "--state") == 0) {
            state_path = argv[++i];
        } else if (i + 1 < argc && strcmp(arg, "--knowledge") == 0) {
            knowledge_dir = argv[++i];
        } else if (i + 1 < argc && !web_host && strcmp(arg,"--allow-web") == 0) {
            web_host = argv[++i];
        } else if (i + 1 < argc && strcmp(arg, "--effect-outbox") == 0) {
            effect_outbox = argv[++i];
        } else if (i + 1 < argc && document_count < sizeof attachments/sizeof *attachments &&
                   !strcmp(arg, "--document")) {
            attachments[document_count].path = argv[++i];
            if (document_count == 0) attachments[0].source = leading_source;
            ++document_count;
        } else if (i + 1 < argc && !strcmp(arg,"--source") &&
                   !(document_count ? attachments[document_count-1u].source : leading_source)) {
            const char *attribution = argv[++i];
            if (document_count) attachments[document_count-1u].source = attribution;
            else leading_source = attribution;
        } else if (i + 1 < argc && document_count && !attachments[document_count-1u].part &&
                   (!strcmp(arg,"--document-sheet") || !strcmp(arg,"--document-page"))) {
            attachments[document_count-1u].part = argv[++i];
            attachments[document_count-1u].page = !strcmp(arg,"--document-page");
        } else {
            (void)usage(stderr);
            return MD_ERROR;
        }
    }
    if ((strcmp(locale,"ja") && strcmp(locale,"en")) ||
        (output_format && strcmp(output_format,"text") && strcmp(output_format,"jsonl"))) {
        (void)usage(stderr);
        return MD_ERROR;
    }

    if ((effect_outbox || web_host) && !state_path) {
        (void)put_line(stderr,diagnostic(locale,"作用には会話の保存先が必要です。",
                                          "Effects require a session journal."));
        return MD_ERROR;
    }
    if (leading_source && !document_count) {
        (void)usage(stderr);
        return MD_ERROR;
    }
    for (size_t i = 0; i < document_count; ++i) {
        Attachment *a = &attachments[i];
        a->label = document_label(a->path);
        size_t label_size = strlen(a->label);
        size_t source_size = a->source ? strlen(a->source) : 0;
        size_t part_size = a->part ? strlen(a->part) : 0;
        if (!label_size || label_size > MD_DOCUMENT_LABEL_LIMIT ||
            !document_text_valid(a->label,label_size,false) ||
            (a->source && (!source_size || source_size > MD_DOCUMENT_SOURCE_LIMIT ||
                           !document_text_valid(a->source,source_size,false))) ||
            (a->part && (!part_size || part_size > MD_DOCUMENT_LABEL_LIMIT ||
                          !document_text_valid(a->part,part_size,false)))) {
            (void)put_line(stderr,diagnostic(locale,"資料名・シート名または出典の指定が不正です。",
                                              "The document name, worksheet name or source is invalid."));
            return MD_REJECTED;
        }
        char *original = malloc(MD_MEDIA_INPUT_LIMIT+1u);
        if (!original) return MD_ERROR;
        size_t length = 0;
        MdStatus status = read_document(a->path,original,&length);
        MdMediaStatus media = status == MD_OK ?
                              md_document_media_extract(a->label,original,length,a->part,&a->media) :
                              MD_MEDIA_INVALID;
        free(original);
        if (media == MD_MEDIA_OK && a->part && a->page != (a->media.kind == MD_MEDIA_PDF))
            media = MD_MEDIA_INVALID;
        if (status != MD_OK || media != MD_MEDIA_OK) {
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
    }

    MdSession *session = md_session_open_configured(actor,conversation,locale,state_path,knowledge_dir);
    if (session == NULL) {
        (void)put_line(stderr, diagnostic(locale, "会話を開始できません。",
                                          "The session could not be opened."));
        return MD_ERROR;
    }

    if (web_host && !md_session_grant_web_host(session,web_host)) {
        (void)put_line(stderr,diagnostic(locale,"ウェブ取得先のホストを設定できませんでした。",
                                          "The web acquisition host could not be configured."));
        md_session_close(session);
        return MD_ERROR;
    }
    if (effect_outbox && !md_session_grant_effect_outbox(session,effect_outbox)) {
        (void)put_line(stderr,diagnostic(locale,"作用の出力先を開くか照合することができませんでした。",
                                          "The effect outbox could not be opened or reconciled."));
        md_session_close(session);
        return MD_ERROR;
    }

    bool output_json = output_format ? !strcmp(output_format,"jsonl") : structured;
    for (size_t i = 0; i < document_count; ++i) {
        const Attachment *a = &attachments[i];
        MdResult result = {0};
        MdDocumentProjection p = {
            a->media.part,a->media.raw_sha256,a->media.first_row,a->media.first_column,
            a->media.last_row,a->media.last_column,a->media.page_number
        };
        MdStatus status = a->media.kind != MD_MEDIA_TEXT ?
            md_session_submit_projected(session,a->label,a->source,a->media.text,a->media.bytes,&p,&result) :
            md_session_submit_document(session,a->label,a->source,a->media.text,a->media.bytes,&result);
        bool written = report_result(&result,status,trace,output_json,locale);
        md_result_release(&result);
        if (!written || status != MD_OK) {
            md_session_close(session);
            return written ? status : MD_ERROR;
        }
    }

    int exit_status = MD_OK;
    char line[MD_RECORD_LIMIT + 2];
    for (;;) {
        size_t length = 0;
        LineStatus read_status = read_line(line, &length);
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

        MdResult result = {0};
        MdStatus status = md_session_step(session, line, length, structured, &result);
        bool written = report_result(&result,status,trace,output_json,locale);
        md_result_release(&result);
        if (!written || status == MD_ERROR) {
            exit_status = MD_ERROR;
            break;
        }
        if (status == MD_REJECTED) {
            exit_status = MD_REJECTED;
        }
    }

    md_session_close(session);
    return exit_status;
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

