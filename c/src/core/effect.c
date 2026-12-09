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

#include "effect.h"
#include "minidora.h"
#include "../common/json.h"

#include <inttypes.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <winternl.h>

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "ntdll.lib")
#else
#include <errno.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

enum { ID_LIMIT = 64, NONCE_SIZE = 16, NAME_CAP = 7 + 2 * ID_LIMIT + 5 + 1 };

struct MdEffectPort {
#ifdef _WIN32
    HANDLE directory;
#else
    int directory;
#endif
    char boundary[96];
    char *target;
};

static void hex_bytes(char *out, const unsigned char *bytes, size_t count)
{
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < count; ++i) {
        out[i * 2] = digits[bytes[i] >> 4];
        out[i * 2 + 1] = digits[bytes[i] & 0x0fu];
    }
    out[count * 2] = '\0';
}

static bool target_name(char out[NAME_CAP], const char *id, MdArtifactFormat format)
{
    const char *suffix = md_artifact_suffix(format);
    if (!id || !suffix) return false;
    size_t n = 0;
    for (; n <= ID_LIMIT && id[n] != '\0'; ++n) {
        unsigned char c = (unsigned char)id[n];
        bool alnum = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                     (c >= '0' && c <= '9');
        if (!alnum && (n == 0 || (c != '-' && c != '_' && c != '.'))) return false;
    }
    if (n == 0 || n > ID_LIMIT) return false;

    /* An ASCII hex name avoids path syntax and case-folding aliases. */
    memcpy(out, "effect-", 7);
    hex_bytes(out + 7, (const unsigned char *)id, n);
    memcpy(out + 7 + n * 2, suffix, strlen(suffix)+1u);
    return true;
}

static bool split_file_path(const char *path,char **parent,char **leaf)
{
    *parent=NULL;*leaf=NULL;
    if (!path || !*path || !md_utf8_valid(path,strlen(path))) return false;
#ifdef _WIN32
    if (strlen(path)<3u) return false;
    if (!(((path[0]>='A' && path[0]<='Z') || (path[0]>='a' && path[0]<='z')) &&
          path[1]==':' && (path[2]=='\\' || path[2]=='/'))) return false;
    const char *slash=strrchr(path,'/'),*backslash=strrchr(path,'\\');
    const char *last=slash;
    if (backslash && (!last || backslash>last)) last=backslash;
#else
    if (path[0]!='/') return false;
    const char *last=strrchr(path,'/');
#endif
    if (!last || !last[1]) return false;
    size_t parent_size=(size_t)(last-path);
#ifdef _WIN32
    if (last==path+2 && path[1]==':') parent_size=3u;
#else
    if (!parent_size) parent_size=1u;
#endif
    const char *name=last+1;
    if (!strcmp(name,".") || !strcmp(name,"..")) return false;
#ifdef _WIN32
    if (strpbrk(name,"/\\:*?\"<>|") || name[strlen(name)-1u]=='.' || name[strlen(name)-1u]==' ')
        return false;
#endif
    size_t leaf_size=strlen(name);
    char *directory=malloc(parent_size+1u);
    char *filename=malloc(leaf_size+1u);
    if (!directory || !filename) { free(directory);free(filename);return false; }
    memcpy(directory,path,parent_size);directory[parent_size]='\0';
    memcpy(filename,name,leaf_size+1u);
    *parent=directory;*leaf=filename;
    return true;
}

static bool install_file_target(MdEffectPort *port,char *leaf)
{
    size_t boundary_size=strlen(port->boundary),leaf_size=strlen(leaf);
    if (leaf_size>SIZE_MAX-boundary_size-1u) return false;
    size_t identity_size=boundary_size+1u+leaf_size;
    char *identity=malloc(identity_size);
    if (!identity) return false;
    memcpy(identity,port->boundary,boundary_size);identity[boundary_size]='\0';
    for (size_t i=0;i<leaf_size;++i) {
        unsigned char c=(unsigned char)leaf[i];
#ifdef _WIN32
        if (c>='A' && c<='Z') c=(unsigned char)(c-'A'+'a');
#endif
        identity[boundary_size+1u+i]=(char)c;
    }
    char hash[65];
    bool ok=md_artifact_sha256(identity,identity_size,hash);
    free(identity);
    if (!ok) return false;
    memcpy(port->boundary,"file-",5u);memcpy(port->boundary+5u,hash,sizeof hash);
    port->target=leaf;
    return true;
}


#ifdef _WIN32
static bool system_random(unsigned char bytes[NONCE_SIZE])
{
    return BCryptGenRandom(NULL, bytes, (ULONG)NONCE_SIZE,
                           BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
}

static bool local_volume(HANDLE handle)
{
    /* A network file share has no mounted volume GUID. */
    return GetFinalPathNameByHandleW(handle, NULL, 0,
                                    FILE_NAME_OPENED | VOLUME_NAME_GUID) != 0;
}

static bool open_directory(MdEffectPort *port, const char *path)
{
    int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    if (count <= 0) return false;
    wchar_t *wide = malloc((size_t)count * sizeof(*wide));
    if (wide == NULL) return false;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, count) != count) {
        free(wide);
        return false;
    }
    /* Reject explicit network/device namespaces before attempting to open. */
    if ((wide[0] == L'\\' || wide[0] == L'/') &&
        (wide[1] == L'\\' || wide[1] == L'/')) {
        free(wide);
        return false;
    }
    HANDLE directory = CreateFileW(wide, FILE_READ_ATTRIBUTES | FILE_TRAVERSE | SYNCHRONIZE,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                                   OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS |
                                   FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    free(wide);
    if (directory == INVALID_HANDLE_VALUE) return false;

    BY_HANDLE_FILE_INFORMATION info;
    FILE_ID_INFO id;
    if (GetFileType(directory) != FILE_TYPE_DISK ||
        !GetFileInformationByHandle(directory, &info) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 ||
        !local_volume(directory) ||
        !GetFileInformationByHandleEx(directory, FileIdInfo, &id, (DWORD)sizeof(id))) {
        CloseHandle(directory);
        return false;
    }

    int n = snprintf(port->boundary, sizeof(port->boundary), "win-%016" PRIx64 "-",
                     (uint64_t)id.VolumeSerialNumber);
    if (n < 0 || (size_t)n + 2 * sizeof(id.FileId.Identifier) >= sizeof(port->boundary)) {
        CloseHandle(directory);
        return false;
    }
    hex_bytes(port->boundary + n, id.FileId.Identifier, sizeof(id.FileId.Identifier));
    port->directory = directory;
    return true;
}

static HANDLE open_target(const MdEffectPort *port, const char *name, bool create,
                          ULONG *error)
{
    int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name,-1,NULL,0);
    if (count<=1 || (unsigned)count>USHRT_MAX/sizeof(wchar_t)) {
        *error=ERROR_INVALID_NAME;
        return INVALID_HANDLE_VALUE;
    }
    wchar_t *wide=malloc((size_t)count*sizeof *wide);
    if (!wide || MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name,-1,wide,count)!=count) {
        free(wide);*error=ERROR_INVALID_NAME;
        return INVALID_HANDLE_VALUE;
    }
    size_t units=(size_t)count-1u;
    UNICODE_STRING relative = {(USHORT)(units * sizeof(wchar_t)),
                              (USHORT)((units + 1u) * sizeof(wchar_t)), wide};
    OBJECT_ATTRIBUTES attr = {0};
    attr.Length = (ULONG)sizeof(attr);
    attr.RootDirectory = port->directory;
    attr.ObjectName = &relative;
    attr.Attributes = OBJ_CASE_INSENSITIVE;
    IO_STATUS_BLOCK io = {0};
    HANDLE file = INVALID_HANDLE_VALUE;
    ACCESS_MASK access = create ? FILE_GENERIC_WRITE | FILE_READ_ATTRIBUTES : FILE_GENERIC_READ;
    NTSTATUS status = NtCreateFile(&file, access,
                                  &attr, &io, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ,
                                  create ? FILE_CREATE : FILE_OPEN,
                                  FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE |
                                  FILE_OPEN_REPARSE_POINT,
                                  NULL, 0);
    free(wide);
    if (status < 0) {
        *error = RtlNtStatusToDosError(status);
        return INVALID_HANDLE_VALUE;
    }
    if (io.Information != (create ? FILE_CREATED : FILE_OPENED)) {
        CloseHandle(file);
        *error = ERROR_INVALID_DATA;
        return INVALID_HANDLE_VALUE;
    }
    return file;
}

static bool regular_size(HANDLE file, size_t expected)
{
    BY_HANDLE_FILE_INFORMATION info;
    LARGE_INTEGER length;
    return GetFileType(file) == FILE_TYPE_DISK &&
           GetFileInformationByHandle(file, &info) &&
           (info.dwFileAttributes &
            (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) == 0 &&
           info.nNumberOfLinks == 1 &&
           GetFileSizeEx(file, &length) && length.QuadPart >= 0 &&
           (uint64_t)length.QuadPart == (uint64_t)expected;
}

static bool write_payload(HANDLE file, const char *payload, size_t length)
{
    while (length != 0) {
        DWORD amount;
        if (!WriteFile(file, payload, (DWORD)length, &amount, NULL) || amount == 0) return false;
        payload += (size_t)amount;
        length -= (size_t)amount;
    }
    return true;
}

static bool read_matches(HANDLE file, const char *payload, size_t length)
{
    char block[1024];
    while (length != 0) {
        DWORD wanted = (DWORD)(length < sizeof(block) ? length : sizeof(block));
        DWORD amount;
        if (!ReadFile(file, block, wanted, &amount, NULL) || amount == 0 ||
            memcmp(block, payload, (size_t)amount) != 0) return false;
        payload += (size_t)amount;
        length -= (size_t)amount;
    }
    DWORD amount;
    return ReadFile(file, block, 1, &amount, NULL) && amount == 0;
}

static bool no_creation(ULONG error)
{
    switch (error) {
        case ERROR_ACCESS_DENIED:
        case ERROR_INVALID_NAME:
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
        case ERROR_WRITE_PROTECT:
        case ERROR_DISK_FULL:
        case ERROR_TOO_MANY_OPEN_FILES:
            return true;
        default:
            return false;
    }
}

static MdEffectStatus dispatch_target(const MdEffectPort *port, const char *name,
                                      const char *payload, size_t length)
{
    ULONG error = 0;
    HANDLE file = open_target(port, name, true, &error);
    if (file == INVALID_HANDLE_VALUE) {
        return no_creation(error) ? MD_EFFECT_FAILED : MD_EFFECT_UNKNOWN;
    }
    bool ok = regular_size(file, 0) && write_payload(file, payload, length) &&
              FlushFileBuffers(file) && regular_size(file, length);
    if (!CloseHandle(file)) ok = false;
    return ok ? MD_EFFECT_SUCCESS : MD_EFFECT_UNKNOWN;
}

static MdEffectStatus inspect_target(const MdEffectPort *port, const char *name,
                                     const char *payload, size_t length)
{
    ULONG error = 0;
    HANDLE file = open_target(port, name, false, &error);
    if (file == INVALID_HANDLE_VALUE) return MD_EFFECT_UNKNOWN;
    bool match = regular_size(file, length) && read_matches(file, payload, length) &&
                 regular_size(file, length);
    if (!CloseHandle(file)) match = false;
    return match ? MD_EFFECT_SUCCESS : MD_EFFECT_UNKNOWN;
}

static void close_directory(MdEffectPort *port)
{
    CloseHandle(port->directory);
}
#else
static ssize_t read_once(int fd, void *data, size_t length)
{
    ssize_t n;
    do {
        n = read(fd, data, length);
    } while (n < 0 && errno == EINTR);
    return n;
}

static bool system_random(unsigned char bytes[NONCE_SIZE])
{
    int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;

    size_t used = 0;
    while (used < NONCE_SIZE) {
        ssize_t n = read_once(fd, bytes + used, (size_t)NONCE_SIZE - used);
        if (n <= 0) break;
        used += (size_t)n;
    }
    int closed = close(fd);
    return used == NONCE_SIZE && closed == 0;
}

static bool open_directory(MdEffectPort *port, const char *path)
{
    int flags = O_RDONLY | O_DIRECTORY | O_CLOEXEC;
#ifdef O_NOFOLLOW
    flags |= O_NOFOLLOW;
#endif
    int directory = open(path, flags);
    if (directory < 0) return false;
    struct stat info, named;
    if (fstat(directory, &info) != 0 || !S_ISDIR(info.st_mode) ||
        lstat(path, &named) != 0 || !S_ISDIR(named.st_mode) ||
        info.st_dev != named.st_dev || info.st_ino != named.st_ino) {
        close(directory);
        return false;
    }

    int n = snprintf(port->boundary, sizeof(port->boundary), "posix-%" PRIxMAX "-%" PRIxMAX,
                     (uintmax_t)info.st_dev, (uintmax_t)info.st_ino);
    if (n < 0 || (size_t)n >= sizeof(port->boundary)) {
        close(directory);
        return false;
    }
    port->directory = directory;
    return true;
}

static bool sync_fd(int fd)
{
    int result;
    do {
        result = fsync(fd);
    } while (result < 0 && errno == EINTR);
    return result == 0;
}

static bool lock_file(int fd, int kind)
{
    int result;
    do {
        result = flock(fd, kind | LOCK_NB);
    } while (result < 0 && errno == EINTR);
    return result == 0;
}

static bool regular_size(int fd, size_t size)
{
    struct stat st;
    return fstat(fd, &st) == 0 && S_ISREG(st.st_mode) &&
           st.st_nlink == 1 && st.st_size == (off_t)size;
}

static bool write_payload(int fd, const char *payload, size_t length)
{
    while (length != 0) {
        ssize_t n = write(fd, payload, length);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        payload += (size_t)n;
        length -= (size_t)n;
    }
    return true;
}

static bool read_matches(int fd, const char *payload, size_t length)
{
    char block[1024];
    while (length != 0) {
        size_t wanted = length < sizeof(block) ? length : sizeof(block);
        ssize_t n = read_once(fd, block, wanted);
        if (n <= 0 || memcmp(block, payload, (size_t)n) != 0) return false;
        payload += (size_t)n;
        length -= (size_t)n;
    }
    return read_once(fd, block, 1) == 0;
}

static bool no_creation(int error)
{
    switch (error) {
        case ENOENT:
        case ENOTDIR:
        case EACCES:
        case EPERM:
        case EROFS:
        case ENOSPC:
        case ENAMETOOLONG:
        case EMFILE:
        case ENFILE:
            return true;
        default:
            return false;
    }
}

static MdEffectStatus dispatch_target(const MdEffectPort *port, const char *name,
                                      const char *payload, size_t length)
{
    int fd = openat(port->directory, name, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0) return no_creation(errno) ? MD_EFFECT_FAILED : MD_EFFECT_UNKNOWN;
    bool ok = lock_file(fd, LOCK_EX) && regular_size(fd, 0) &&
              write_payload(fd, payload, length) && sync_fd(fd) &&
              regular_size(fd, length) && sync_fd(port->directory);
    if (close(fd) != 0) ok = false;
    return ok ? MD_EFFECT_SUCCESS : MD_EFFECT_UNKNOWN;
}

static MdEffectStatus inspect_target(const MdEffectPort *port, const char *name,
                                     const char *payload, size_t length)
{
    struct stat expected;
    if (fstatat(port->directory, name, &expected, AT_SYMLINK_NOFOLLOW) != 0 ||
        !S_ISREG(expected.st_mode)) return MD_EFFECT_UNKNOWN;
    int flags = O_RDONLY | O_CLOEXEC | O_NONBLOCK;
#ifdef O_NOFOLLOW
    flags |= O_NOFOLLOW;
#endif
    int fd = openat(port->directory, name, flags);
    if (fd < 0) return MD_EFFECT_UNKNOWN;
    struct stat opened, named;
    bool match = lock_file(fd, LOCK_SH) &&
                 fstat(fd, &opened) == 0 && opened.st_dev == expected.st_dev &&
                 opened.st_ino == expected.st_ino &&
                 regular_size(fd, length) && read_matches(fd, payload, length) &&
                 regular_size(fd, length) &&
                 fstatat(port->directory, name, &named, AT_SYMLINK_NOFOLLOW) == 0 &&
                 S_ISREG(named.st_mode) && named.st_dev == opened.st_dev &&
                 named.st_ino == opened.st_ino;
    if (close(fd) != 0) match = false;
    return match ? MD_EFFECT_SUCCESS : MD_EFFECT_UNKNOWN;
}

static void close_directory(MdEffectPort *port)
{
    close(port->directory);
}
#endif

MdEffectPort *md_effect_open(const char *utf8_existing_local_directory)
{
    const char *path = utf8_existing_local_directory;
    if (path == NULL || *path == '\0' || !md_utf8_valid(path, strlen(path))) return NULL;
    MdEffectPort *port = calloc(1,sizeof(*port));
    if (port != NULL && !open_directory(port, path)) {
        free(port);
        port = NULL;
    }
    return port;
}

MdEffectPort *md_effect_open_file(const char *utf8_exact_local_file)
{
    char *parent=NULL,*leaf=NULL;
    if (!split_file_path(utf8_exact_local_file,&parent,&leaf)) return NULL;
    MdEffectPort *port=calloc(1,sizeof *port);
    bool directory_opened=port && open_directory(port,parent);
    bool opened=directory_opened && install_file_target(port,leaf);
    free(parent);
    if (!opened) {
        free(leaf);
        if (port) { if(directory_opened) close_directory(port);free(port); }
        return NULL;
    }
    return port;
}

const char *md_effect_boundary(const MdEffectPort *port)
{
    return port == NULL ? NULL : port->boundary;
}

void md_effect_close(MdEffectPort *port)
{
    if (port != NULL) {
        close_directory(port);
        free(port->target);
        free(port);
    }
}

bool md_effect_id(char out[65])
{
    if (out == NULL) return false;
    out[0] = '\0';
    unsigned char bytes[NONCE_SIZE];
    if (!system_random(bytes)) return false;
    memcpy(out, "effect-", 7);
    hex_bytes(out + 7, bytes, sizeof(bytes));
    return true;
}

MdEffectStatus md_effect_dispatch(MdEffectPort *port, const char *effect_id,
                                  MdArtifactFormat format, const char *payload, size_t length)
{
    char generated[NAME_CAP];
    if (!port || !target_name(generated,effect_id,format) || !md_artifact_valid(format,payload,length)) {
        return MD_EFFECT_FAILED;
    }
    return dispatch_target(port,port->target?port->target:generated,payload,length);
}

MdEffectStatus md_effect_reconcile(MdEffectPort *port, const char *effect_id,
                                   MdArtifactFormat format, const char *payload, size_t length)
{
    char generated[NAME_CAP];
    if (!port || !target_name(generated,effect_id,format) || !md_artifact_valid(format,payload,length)) {
        return MD_EFFECT_UNKNOWN;
    }
    return inspect_target(port,port->target?port->target:generated,payload,length);
}
