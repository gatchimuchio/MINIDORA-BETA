#include "voice.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "../common/artifact.h"
#include "../core/effect.h"
#include "../common/json.h"

/* Optional official Japanese 60k GMM-HMM decoder kit. Nothing is searched on PATH. */
static const struct {const wchar_t *name; DWORD size; const char *digest;} assets[]={
    {L"bin\\windows\\julius.exe",1421066,"797f6fd618bc72032952be130577ec480fce34bc946be58ca1286794fd257438"},
    {L"main.jconf",15881,"0a62282d4da65fbe6862c6f30345ba8e40931ff9f76ab275416f8b0fb9b10335"},
    {L"am-gmm.jconf",316,"ef2eea000ef55ca0105318c20ebc56ee1cb9fc259a6906e1b9b665394dbac2ab"},
    {L"model\\phone_m\\jnas-tri-3k16-gid.binhmm",11287607,"5f427fa11189a4d49de9a9ef51e8b1159971ee1cf5e3656f42081cf69dbf0c98"},
    {L"model\\phone_m\\logicalTri-3k16-gid.bin",1213799,"bb4673040fd2691b53dea5bc411dead26732336a5c997fb0f86f93818bbfac66"},
    {L"model\\lang_m\\bccwj.60k.bingram",95946803,"76e0c8a675d63531f8cb1c3c22214d5c2e36c295c8f175624475e4efe0281228"},
    {L"model\\lang_m\\bccwj.60k.htkdic",2691767,"4ffa0555e815d70419bba551ab44c44d2c5153a0d83fe147b1336401a6175c55"}
};
#define ASSET_COUNT (sizeof assets/sizeof *assets)
enum {PATH_CAP=2048, CAPTURE_LIMIT=256*1024};

static bool local_path(const char *utf8,wchar_t path[PATH_CAP])
{
    wchar_t wide[PATH_CAP];
    if (!utf8 || !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,utf8,-1,wide,PATH_CAP) ||
        (wide[0]==L'\\' && wide[1]==L'\\') || (wide[0]==L'/' && wide[1]==L'/')) return false;
    DWORD n=GetFullPathNameW(wide,PATH_CAP,path,NULL);
    if (n<3 || n>=PATH_CAP || path[1]!=L':' || path[2]!=L'\\' || wcschr(path+3,L':')) return false;
    wchar_t drive[]={path[0],L':',L'\\',0};
    return GetDriveTypeW(drive)==DRIVE_FIXED;
}

static HANDLE regular_file(const wchar_t *path,DWORD limit,DWORD *bytes)
{
    HANDLE f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,
                         FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,NULL);
    BY_HANDLE_FILE_INFORMATION info;
    if (f!=INVALID_HANDLE_VALUE &&
        GetFileType(f)==FILE_TYPE_DISK && GetFileInformationByHandle(f,&info) &&
        !(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_DEVICE|FILE_ATTRIBUTE_REPARSE_POINT)) &&
        !info.nFileSizeHigh && info.nFileSizeLow && info.nFileSizeLow<=limit &&
        GetFinalPathNameByHandleW(f,NULL,0,VOLUME_NAME_GUID)!=0) {
        *bytes=info.nFileSizeLow;
        return f;
    }
    if (f!=INVALID_HANDLE_VALUE) CloseHandle(f);
    return NULL;
}

static bool pinned(HANDLE f,DWORD bytes,const char *expected)
{
    HANDLE map=CreateFileMappingW(f,NULL,PAGE_READONLY,0,0,NULL);
    if (!map) return false;
    const void *data=MapViewOfFile(map,FILE_MAP_READ,0,0,bytes);
    char hash[65];
    bool ok=data && md_artifact_sha256(data,bytes,hash) && !strcmp(hash,expected);
    if (data) UnmapViewOfFile(data);
    CloseHandle(map);
    return ok;
}

static uint32_t le32(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}

static bool wave_origin(const unsigned char *data,size_t n,MdVoiceOrigin *origin)
{
    if (n<44 || memcmp(data,"RIFF",4) || le32(data+4)!=n-8 || memcmp(data+8,"WAVE",4)) return false;
    bool format=false;
    unsigned frames=0;
    for (size_t pos=12;pos<n;) {
        if (n-pos<8) return false;
        const unsigned char *chunk=data+pos;
        uint32_t bytes=le32(chunk+4); pos+=8;
        if (bytes>n-pos || (bytes&1u)>n-pos-bytes) return false;
        if (!memcmp(chunk,"fmt ",4)) {
            if (format || bytes<16 || memcmp(data+pos,"\1\0\1\0",4) ||
                le32(data+pos+4)!=16000 || le32(data+pos+8)!=32000 ||
                memcmp(data+pos+12,"\2\0\x10\0",4)) return false;
            format=true;
        } else if (!memcmp(chunk,"data",4)) {
            if (!format || frames || !bytes || bytes%2 || bytes/2>MD_ASR_MAX_FRAMES) return false;
            frames=bytes/2;
        }
        pos+=bytes+(bytes&1u);
    }
    origin->frames=frames;
    return format && frames && md_artifact_sha256(data,n,origin->sha256);
}

static bool transcript(char *output,size_t bytes,char text[1025])
{
    if (!bytes || memchr(output,0,bytes) || !md_utf8_valid(output,bytes)) return false;
    output[bytes]='\0';
    size_t used=0;
    bool found=false;
    for (char *line=output;*line;) {
        char *end=strchr(line,'\n');
        if (end) *end++='\0'; else end=line+strlen(line);
        while (*line==' ' || *line=='\t') ++line;
        if (!strncmp(line,"sentence1:",10)) {
            if (found) return false;
            found=true;
            line+=10;
            while (*line) {
                line+=strspn(line," \t\r");
                size_t n=strcspn(line," \t\r");
                if (!n) break;
                if (!(n==3 && !memcmp(line,"<s>",3)) &&
                    !(n==4 && (!memcmp(line,"</s>",4) || !memcmp(line,"<sp>",4)))) {
                    if (n>1024-used) return false;
                    for (size_t i=0;i<n;++i) if ((unsigned char)line[i]<32 || line[i]==127) return false;
                    memcpy(text+used,line,n); used+=n;
                }
                line+=n;
            }
        }
        line=end;
    }
    text[used]='\0';
    return found && used;
}

static void close_handle(HANDLE h)
{
    if (h && h!=INVALID_HANDLE_VALUE) CloseHandle(h);
}

static bool decode(const wchar_t *exe,const wchar_t *root,const char *input,MdUtterance *utterance)
{
    SECURITY_ATTRIBUTES inherit={sizeof inherit,NULL,TRUE};
    HANDLE child_in=NULL,to_child=NULL,from_child=NULL,child_out=NULL,job=NULL;
    PROCESS_INFORMATION pi={0};
    STARTUPINFOEXW startup={0};
    bool ok=false, attributes=false;
    char *output=malloc(CAPTURE_LIMIT+1);
    wchar_t command[]=L"julius.exe -C main.jconf -C am-gmm.jconf -input file -fvad -1 -rejectshort 250";
    wchar_t system[MAX_PATH],environment[MAX_PATH*3+64];
    DWORD windows=GetWindowsDirectoryW(system,MAX_PATH);
    int env_len=windows && windows<MAX_PATH ? swprintf(environment,sizeof environment/sizeof *environment,
              L"PATH=%ls\\System32%lcSystemRoot=%ls%lc",system,(wint_t)0,system,(wint_t)0) : -1;
    if (!output || env_len<1 || !CreatePipe(&child_in,&to_child,&inherit,4096) ||
        !CreatePipe(&from_child,&child_out,&inherit,65536) ||
        !SetHandleInformation(to_child,HANDLE_FLAG_INHERIT,0) ||
        !SetHandleInformation(from_child,HANDLE_FLAG_INHERIT,0)) goto done;
    startup.StartupInfo.cb=sizeof startup;
    startup.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput=child_in;
    startup.StartupInfo.hStdOutput=child_out;
    startup.StartupInfo.hStdError=child_out;
    SIZE_T length=0;
    InitializeProcThreadAttributeList(NULL,2,0,&length);
    startup.lpAttributeList=malloc(length);
    if (!startup.lpAttributeList || !InitializeProcThreadAttributeList(startup.lpAttributeList,2,0,&length)) goto done;
    attributes=true;
    HANDLE handles[]={child_in,child_out};
    DWORD64 mitigation=PROCESS_CREATION_MITIGATION_POLICY_IMAGE_LOAD_PREFER_SYSTEM32_ALWAYS_ON |
                       PROCESS_CREATION_MITIGATION_POLICY_IMAGE_LOAD_NO_REMOTE_ALWAYS_ON |
                       PROCESS_CREATION_MITIGATION_POLICY_BLOCK_NON_MICROSOFT_BINARIES_ALWAYS_ON;
    if (!UpdateProcThreadAttribute(startup.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,handles,sizeof handles,NULL,NULL) ||
        !UpdateProcThreadAttribute(startup.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_MITIGATION_POLICY,&mitigation,sizeof mitigation,NULL,NULL)) goto done;
    job=CreateJobObjectW(NULL,NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits={0};
    limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE|JOB_OBJECT_LIMIT_ACTIVE_PROCESS|JOB_OBJECT_LIMIT_PROCESS_MEMORY;
    limits.BasicLimitInformation.ActiveProcessLimit=1;
    limits.ProcessMemoryLimit=512u*1024u*1024u;
    if (!job || !SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof limits) ||
        !CreateProcessW(exe,command,NULL,NULL,TRUE,CREATE_SUSPENDED|CREATE_NO_WINDOW|CREATE_UNICODE_ENVIRONMENT|
                        EXTENDED_STARTUPINFO_PRESENT,environment,root,&startup.StartupInfo,&pi)) goto done;
    if (!AssignProcessToJobObject(job,pi.hProcess) || ResumeThread(pi.hThread)==(DWORD)-1) goto done;
    close_handle(child_in); child_in=NULL;
    close_handle(child_out); child_out=NULL;
    DWORD written=0;
    size_t input_len=strlen(input);
    if (!WriteFile(to_child,input,(DWORD)input_len,&written,NULL) || written!=input_len) goto done;
    close_handle(to_child); to_child=NULL;
    ULONGLONG start=GetTickCount64();
    size_t captured=0;
    for (;;) {
        DWORD available=0,got=0;
        if (GetTickCount64()-start>=30000) goto done;
        if (!PeekNamedPipe(from_child,NULL,0,NULL,&available,NULL)) {
            if (GetLastError()==ERROR_BROKEN_PIPE) break;
            goto done;
        }
        if (available) {
            if (available>CAPTURE_LIMIT-captured ||
                !ReadFile(from_child,output+captured,available,&got,NULL) || !got) goto done;
            captured+=got;
        } else Sleep(10);
    }
    DWORD code=1;
    ok=WaitForSingleObject(pi.hProcess,1000)==WAIT_OBJECT_0 &&
       GetExitCodeProcess(pi.hProcess,&code) && code==0 &&
       transcript(output,captured,utterance->text);
done:
    if (pi.hProcess && WaitForSingleObject(pi.hProcess,0)==WAIT_TIMEOUT) {
        TerminateProcess(pi.hProcess,1);
        WaitForSingleObject(pi.hProcess,5000);
    }
    close_handle(pi.hThread); close_handle(pi.hProcess); close_handle(job);
    if (attributes) DeleteProcThreadAttributeList(startup.lpAttributeList);
    free(startup.lpAttributeList); free(output);
    close_handle(child_in); close_handle(to_child); close_handle(from_child); close_handle(child_out);
    return ok;
}

typedef struct {HANDLE dir[96];size_t count;} DirectoryLocks;

static bool hold_dirs(DirectoryLocks *locks,wchar_t *path)
{
    for (wchar_t *p=path+3;*p;++p) {
        if (*p!=L'\\') continue;
        *p=L'\0';
        HANDLE h=CreateFileW(path,FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,NULL,OPEN_EXISTING,
                             FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_BACKUP_SEMANTICS,NULL);
        *p=L'\\';
        BY_HANDLE_FILE_INFORMATION info;
        if (h==INVALID_HANDLE_VALUE) return false;
        if (!GetFileInformationByHandle(h,&info) || !(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) ||
            (info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT) || locks->count==sizeof locks->dir/sizeof *locks->dir) {
            CloseHandle(h); return false;
        }
        locks->dir[locks->count++]=h;
    }
    return true;
}

static bool decoder_input(const wchar_t *path,char input[PATH_CAP+3])
{
    wchar_t short_path[PATH_CAP];
    DWORD n=GetShortPathNameW(path,short_path,PATH_CAP);
    const wchar_t *name=n && n<PATH_CAP ? short_path : path;
    size_t i=0;
    for (;name[i];++i) {
        if (i>=PATH_CAP-1 || name[i]<32 || name[i]>126) return false;
        input[i]=(char)name[i];
    }
    memcpy(input+i,"\r\n",3);
    return true;
}

static MdStatus recognize_wave_data(const char *kit,const unsigned char *data,size_t bytes,
                                    MdUtterance *utterance)
{
    if (!kit || !data || !bytes || !utterance) return MD_ERROR;
    *utterance=(MdUtterance){0};
    wchar_t root[PATH_CAP],path[PATH_CAP],exe[PATH_CAP],temp[MAX_PATH]={0},dir[MAX_PATH]={0};
    if (bytes>MD_ASR_WAVE_LIMIT || !local_path(kit,root) || !wave_origin(data,bytes,&utterance->origin))
        return MD_REJECTED;
    size_t root_len=wcslen(root);
    while (root_len>3 && root[root_len-1]==L'\\') root[--root_len]=0;
    DWORD got=0;
    HANDLE snapshot=NULL;
    HANDLE pins[ASSET_COUNT]={0};
    DirectoryLocks locks={0};
    MdStatus status=MD_REJECTED;
    char input[PATH_CAP+3];
    for (size_t i=0;i<ASSET_COUNT;++i) {
        if (swprintf(path,PATH_CAP,L"%ls\\%ls",root,assets[i].name)<0 || !hold_dirs(&locks,path)) goto done;
        pins[i]=regular_file(path,assets[i].size,&got);
        if (!pins[i] || got!=assets[i].size || !pinned(pins[i],got,assets[i].digest)) goto done;
        if (!i) memcpy(exe,path,(wcslen(path)+1)*sizeof *path);
    }
    /* This decoder reads file names from stdin in its narrow encoding.
       Send only the name of our verified snapshot; never the attachment name. */
    DWORD n=GetTempPathW(MAX_PATH,dir);
    char nonce[65];
    wchar_t drive[]={dir[0],L':',L'\\',0};
    if (n<3 || n>=MAX_PATH || dir[1]!=L':' || dir[2]!=L'\\' || GetDriveTypeW(drive)!=DRIVE_FIXED ||
        !md_effect_id(nonce) ||
        swprintf(temp,MAX_PATH,L"%lsmdv-%hs.wav",dir,nonce)<0) goto done;
    if (!hold_dirs(&locks,temp)) goto done;
    snapshot=CreateFileW(temp,GENERIC_WRITE|GENERIC_READ,FILE_SHARE_READ,NULL,CREATE_NEW,
                         FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if (snapshot==INVALID_HANDLE_VALUE) goto done;
    if (!WriteFile(snapshot,data,(DWORD)bytes,&got,NULL) || got!=bytes ||
        !SetEndOfFile(snapshot) || !FlushFileBuffers(snapshot) || !decoder_input(temp,input)) goto done;
    if (decode(exe,root,input,utterance)) status=MD_OK;
done:
    for (size_t i=0;i<ASSET_COUNT;++i) close_handle(pins[i]);
    for (size_t i=0;i<locks.count;++i) close_handle(locks.dir[i]);
    close_handle(snapshot);
    if (snapshot && snapshot!=INVALID_HANDLE_VALUE && !DeleteFileW(temp)) status=MD_ERROR;
    return status;
}

MdStatus md_voice_recognize_bytes(const char *kit,const void *wave,size_t bytes,MdUtterance *utterance)
{
    return recognize_wave_data(kit,wave,bytes,utterance);
}

MdStatus md_voice_recognize(const char *kit,const char *wave_path,MdUtterance *utterance)
{
    if (!kit || !wave_path || !utterance) return MD_ERROR;
    *utterance=(MdUtterance){0};
    wchar_t path[PATH_CAP];
    if (!local_path(wave_path,path)) return MD_REJECTED;
    DWORD bytes=0,got=0;
    HANDLE wave=regular_file(path,MD_ASR_WAVE_LIMIT,&bytes);
    unsigned char *data=wave?malloc(bytes):NULL;
    if (!wave || !data || !ReadFile(wave,data,bytes,&got,NULL) || got!=bytes) {
        close_handle(wave);free(data);return MD_REJECTED;
    }
    close_handle(wave);
    MdStatus status=recognize_wave_data(kit,data,bytes,utterance);
    free(data);
    return status;
}
#else
MdStatus md_voice_recognize(const char *kit,const char *wave_path,MdUtterance *utterance)
{
    (void)kit;(void)wave_path;
    if (!utterance) return MD_ERROR;
    *utterance=(MdUtterance){0};
    return MD_REJECTED;
}
MdStatus md_voice_recognize_bytes(const char *kit,const void *wave,size_t bytes,MdUtterance *utterance)
{
    (void)kit;(void)wave;(void)bytes;
    if (!utterance) return MD_ERROR;
    *utterance=(MdUtterance){0};
    return MD_REJECTED;
}
#endif
