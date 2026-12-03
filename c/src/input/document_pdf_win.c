#include "document_pdf_win.h"
#include "document_ocr_win.h"
#include "../core/graphics_codec.h"

#include "../common/json.h"

#include <stdlib.h>
#include <string.h>

#define PDF_PAGE_LIMIT MD_MEDIA_PART_LIMIT

static bool page_selector(const char *text,unsigned *page)
{
    *page = 0;
    if (!text) return true;
    if (*text < '1' || *text > '9') return false;
    for (;*text;++text) {
        if (*text < '0' || *text > '9') return false;
        *page = 10u**page+(unsigned)(*text-'0');
        if (*page > PDF_PAGE_LIMIT) return false;
    }
    return true;
}

#ifdef _WIN32
#ifdef _WIN64
#include <windows.h>
#include <stdint.h>
#include <wchar.h>
#include <math.h>

#define PDF_PATH_LIMIT 32768u
#define PDF_DLL_SIZE 7846912u
#define PDF_WORK_TIME_MS 5000u
#define PDF_WORK_MEMORY (128u*1024u*1024u)
#define PDF_EXCHANGE_MAGIC 0x4d445001u

/* NuGet bblanchon.PDFium.Win32 160.0.8165, win-x64, without V8 or XFA.
   Packaging, license notices and the original NuGet digest are separate from
   the runtime pin of the one DLL that the reader can load. */
static const char pdf_library_sha256[] =
    "31d249b8535dd5f351ae7f4b714dc4bb1d76b6069b321a309bc99271dd65f566";

typedef struct {
    unsigned magic, page;
    bool image, all_pages;
    char assets[1024];
    size_t bytes, capacity, count;
    unsigned completed;
    MdMediaStatus status;
    MdMediaDocument parts[PDF_PAGE_LIMIT];
    unsigned char data[MD_MEDIA_PDF_INPUT_LIMIT];
} PdfExchange;

typedef struct {
    void (WINAPI *init)(void);
    void (WINAPI *destroy)(void);
    void *(WINAPI *open)(const void *,size_t,const char *);
    void (WINAPI *close)(void *);
    unsigned long (WINAPI *error)(void);
    int (WINAPI *security)(void *);
    int (WINAPI *count)(void *);
    void *(WINAPI *load_page)(void *,int);
    void (WINAPI *close_page)(void *);
    void *(WINAPI *load_text)(void *);
    void (WINAPI *close_text)(void *);
    float (WINAPI *width)(void *);
    float (WINAPI *height)(void *);
    void *(WINAPI *bitmap)(int,int,int,void *,int);
    void (WINAPI *free_bitmap)(void *);
    void (WINAPI *render)(void *,void *,int,int,int,int,int,int);
    int (WINAPI *count_chars)(void *);
    int (WINAPI *map_error)(void *,int);
    int (WINAPI *get_text)(void *,int,int,unsigned short *);
} PdfLibrary;

static bool load_functions(HMODULE module,PdfLibrary *api)
{
#define PDF_SYMBOL(field,symbol) do { \
        FARPROC proc = GetProcAddress(module,symbol); \
        if (!proc) return false; \
        _Static_assert(sizeof(api->field) == sizeof(proc),"Windows procedure size"); \
        memcpy(&api->field,&proc,sizeof(proc)); \
    } while (0)
    PDF_SYMBOL(init,"FPDF_InitLibrary");
    PDF_SYMBOL(destroy,"FPDF_DestroyLibrary");
    PDF_SYMBOL(open,"FPDF_LoadMemDocument64");
    PDF_SYMBOL(close,"FPDF_CloseDocument");
    PDF_SYMBOL(error,"FPDF_GetLastError");
    PDF_SYMBOL(security,"FPDF_GetSecurityHandlerRevision");
    PDF_SYMBOL(count,"FPDF_GetPageCount");
    PDF_SYMBOL(load_page,"FPDF_LoadPage");
    PDF_SYMBOL(close_page,"FPDF_ClosePage");
    PDF_SYMBOL(load_text,"FPDFText_LoadPage");
    PDF_SYMBOL(close_text,"FPDFText_ClosePage");
    PDF_SYMBOL(width,"FPDF_GetPageWidthF");
    PDF_SYMBOL(height,"FPDF_GetPageHeightF");
    PDF_SYMBOL(bitmap,"FPDFBitmap_CreateEx");
    PDF_SYMBOL(free_bitmap,"FPDFBitmap_Destroy");
    PDF_SYMBOL(render,"FPDF_RenderPageBitmap");
    PDF_SYMBOL(count_chars,"FPDFText_CountChars");
    PDF_SYMBOL(map_error,"FPDFText_HasUnicodeMapError");
    PDF_SYMBOL(get_text,"FPDFText_GetText");
#undef PDF_SYMBOL
    return true;
}

static HMODULE pinned_library(void)
{
    wchar_t *names = malloc(2u*PDF_PATH_LIMIT*sizeof(*names));
    if (!names) return NULL;
    wchar_t *path = names, *actual = names+PDF_PATH_LIMIT;
    HANDLE file = INVALID_HANDLE_VALUE, view_handle = NULL;
    void *view = NULL;
    HMODULE module = NULL;
    static const wchar_t dll[] = L"pdfium.dll";
    DWORD length = GetModuleFileNameW(NULL,path,PDF_PATH_LIMIT);
    if (!length || length >= PDF_PATH_LIMIT) goto done;
    wchar_t *name = wcsrchr(path,L'\\');
    if (!name || (size_t)(name+1-path)+sizeof(dll)/sizeof(*dll) > PDF_PATH_LIMIT) goto done;
    memcpy(name+1,dll,sizeof(dll));
    file = CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,
                        FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if (file == INVALID_HANDLE_VALUE || GetFileType(file) != FILE_TYPE_DISK) goto done;
    BY_HANDLE_FILE_INFORMATION info;
    if (!GetFileInformationByHandle(file,&info) || info.nFileSizeHigh || info.nFileSizeLow != PDF_DLL_SIZE ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))) goto done;
    view_handle = CreateFileMappingW(file,NULL,PAGE_READONLY,0,0,NULL);
    if (!view_handle) goto done;
    view = MapViewOfFile(view_handle,FILE_MAP_READ,0,0,PDF_DLL_SIZE);
    char hash[65];
    if (!view || !md_document_media_sha256(view,PDF_DLL_SIZE,hash) || strcmp(hash,pdf_library_sha256)) goto done;
    DWORD resolved = GetFinalPathNameByHandleW(file,actual,PDF_PATH_LIMIT,FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);
    if (!resolved || resolved >= PDF_PATH_LIMIT) goto done;
    module = LoadLibraryExW(actual,NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);
done:
    if (view) UnmapViewOfFile(view);
    if (view_handle) CloseHandle(view_handle);
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    free(names);
    return module;
}

/* Composite transparent pixels against white before legacy grayscale OCR. */
static MdMediaStatus read_image(PdfExchange *box)
{
    MdGraphicsRaster raster={0};
    MdGraphicsStatus rc=md_graphics_decode(box->data,box->bytes,&raster);
    if (rc!=MD_GRAPHICS_OK) return rc==MD_GRAPHICS_LIMIT ? MD_MEDIA_LIMIT : MD_MEDIA_INVALID;
    for (size_t i=0;i<raster.width*raster.height;++i) {
        const unsigned char *p=raster.pixels+4u*i;
        unsigned luma=(77u*p[0]+150u*p[1]+29u*p[2]+128u)/256u;
        raster.pixels[i]=(unsigned char)((p[3]*luma+(255u-p[3])*255u+127u)/255u);
    }
    MdMediaDocument *part = &box->parts[0];
    MdMediaStatus status=md_ocr_grayscale(box->assets,raster.pixels,raster.width,raster.height,
                                          part->text,&part->bytes,&part->ocr);
    free(raster.pixels);
    if (status == MD_MEDIA_OK) box->count = 1;
    return status;
}

static MdMediaStatus read_scanned_page(PdfLibrary *api,void *page,const char *assets,MdMediaDocument *part)
{
    double w=api->width(page),h=api->height(page);
    if (!isfinite(w) || !isfinite(h) || w<=0 || h<=0) return MD_MEDIA_INVALID;
    /* Aim at 288 dpi, reducing both axes together for the bounded page raster. */
    double longer=w>h ? w : h;
    double scale=longer>450.0 ? 1800.0/longer : 4.0;
    int width=(int)(w*scale+0.5),height=(int)(h*scale+0.5);
    if (width<1 || height<1 || width>1800 || height>1800) return MD_MEDIA_LIMIT;
    int stride=(width+3)&~3;
    size_t bytes=(size_t)stride*(size_t)height;
    unsigned char *gray=malloc(bytes);
    if (!gray) return MD_MEDIA_LIMIT;
    memset(gray,255,bytes);
    void *bitmap=api->bitmap(width,height,1,gray,stride); /* FPDFBitmap_Gray */
    MdMediaStatus status=MD_MEDIA_INVALID;
    if (bitmap) {
        api->render(bitmap,page,0,0,width,height,0,8); /* FPDF_GRAYSCALE */
        api->free_bitmap(bitmap);
        if (stride!=width) for (int y=1;y<height;++y)
            memmove(gray+(size_t)y*(size_t)width,gray+(size_t)y*(size_t)stride,(size_t)width);
        status=md_ocr_grayscale(assets,gray,(size_t)width,(size_t)height,
                                part->text,&part->bytes,&part->ocr);
    }
    free(gray);
    return status;
}

static MdMediaStatus read_page(PdfLibrary *api,void *document,unsigned chosen,
                               const char *assets,MdMediaDocument *part)
{
    void *page = api->load_page(document,(int)chosen-1);
    if (!page) return MD_MEDIA_INVALID;
    MdMediaStatus outcome = MD_MEDIA_INVALID;
    void *text = api->load_text(page);
    if (!text) goto done;
    int count = api->count_chars(text);
    if (count < 0) goto done;
    if (!count) { outcome = MD_MEDIA_NO_TEXT; goto done; }
    if (count > MD_DOCUMENT_LIMIT) { outcome = MD_MEDIA_LIMIT; goto done; }
    for (int i=0;i<count;++i) {
        if (api->map_error(text,i)) { outcome = MD_MEDIA_UNSUPPORTED; goto done; }
    }
    unsigned short wide[MD_DOCUMENT_LIMIT+1];
    int written = api->get_text(text,0,count,wide);
    if (written <= 0 || written > count+1 || wide[written-1] != L'\0') goto done;
    if (written == 1) { outcome = MD_MEDIA_NO_TEXT; goto done; }
    for (int i=0;i<written-1;++i) {
        if (wide[i] == 0 || wide[i] == 0xfffdu) { outcome = MD_MEDIA_UNSUPPORTED; goto done; }
    }
    WORD types[MD_DOCUMENT_LIMIT];
    if (!GetStringTypeW(CT_CTYPE1,(const wchar_t *)wide,written-1,types)) goto done;
    int first = 0;
    while (first < written-1 && (types[first]&C1_SPACE)) ++first;
    if (first == written-1) { outcome = MD_MEDIA_NO_TEXT; goto done; }
    int bytes = WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,(const wchar_t *)wide,written-1,
                                    part->text,MD_DOCUMENT_LIMIT,NULL,NULL);
    if (bytes <= 0) {
        outcome = GetLastError() == ERROR_INSUFFICIENT_BUFFER ? MD_MEDIA_LIMIT : MD_MEDIA_UNSUPPORTED;
        goto done;
    }
    part->text[bytes] = '\0';
    part->bytes = (size_t)bytes;
    outcome = MD_MEDIA_OK;
done:
    if (text) api->close_text(text);
    if (outcome==MD_MEDIA_NO_TEXT && *assets) outcome=read_scanned_page(api,page,assets,part);
    api->close_page(page);
    if (outcome == MD_MEDIA_OK) part->page_number = chosen;
    return outcome;
}

static MdMediaStatus read_pages(PdfLibrary *api,void *document,PdfExchange *box)
{
    int pages = api->count(document);
    if (pages <= 0) return MD_MEDIA_INVALID;
    if ((unsigned)pages > PDF_PAGE_LIMIT) return MD_MEDIA_LIMIT;
    if (pages > 1 && !box->page && !box->all_pages) return MD_MEDIA_PART_REQUIRED;
    unsigned first = box->page ? box->page : 1u;
    if (first > (unsigned)pages) return MD_MEDIA_PART_NOT_FOUND;
    unsigned last = box->all_pages ? (unsigned)pages : first;
    if (last-first+1u > box->capacity) return MD_MEDIA_WORK_LIMIT;
    for (unsigned page = first;page <= last;++page) {
        MdMediaDocument *part = &box->parts[page-first];
        MdMediaStatus result = read_page(api,document,page,box->assets,part);
        if (result == MD_MEDIA_OK) continue;
        if (!box->all_pages) return result;
        if (result != MD_MEDIA_NO_TEXT && result != MD_MEDIA_LIMIT) result = MD_MEDIA_INVALID;
        *part = (MdMediaDocument){.page_number=page,.page_status=result};
    }
    box->count = last-first+1u;
    return MD_MEDIA_OK;
}

static MdMediaStatus pdf_worker_read(PdfExchange *box)
{
    size_t limit=box->all_pages ? MD_MEDIA_PDF_INPUT_LIMIT : MD_MEDIA_INPUT_LIMIT;
    if (box->bytes < 5 || box->bytes > limit || box->page > PDF_PAGE_LIMIT ||
        !box->capacity || box->capacity > PDF_PAGE_LIMIT || (box->page && box->all_pages) ||
        !memchr(box->assets,0,sizeof box->assets)) return MD_MEDIA_UNAVAILABLE;
    if (box->image) return box->assets[0] && !box->page && !box->all_pages ? read_image(box) : MD_MEDIA_UNAVAILABLE;
    if (memcmp(box->data,"%PDF-",5)) return MD_MEDIA_UNAVAILABLE;
    HMODULE module = pinned_library();
    if (!module) return MD_MEDIA_UNAVAILABLE;
    PdfLibrary api;
    MdMediaStatus outcome = MD_MEDIA_UNAVAILABLE;
    if (load_functions(module,&api)) {
        api.init();
        void *document = api.open(box->data,box->bytes,NULL);
        if (document) {
            outcome = api.security(document) >= 0 ? MD_MEDIA_ENCRYPTED : read_pages(&api,document,box);
            api.close(document);
        } else {
            enum { PDF_FORMAT_ERROR = 3, PDF_PASSWORD_ERROR = 4, PDF_SECURITY_ERROR = 5 };
            unsigned long error = api.error();
            if (error == PDF_PASSWORD_ERROR || error == PDF_SECURITY_ERROR) outcome = MD_MEDIA_ENCRYPTED;
            else if (error == PDF_FORMAT_ERROR) outcome = MD_MEDIA_INVALID;
        }
        api.destroy();
    }
    FreeLibrary(module);
    return outcome;
}

static HANDLE worker_handle(const char *text)
{
    uintptr_t value = 0;
    if (!text) return NULL;
    for (;*text;++text) {
        unsigned digit;
        if (*text >= '0' && *text <= '9') digit = (unsigned)(*text-'0');
        else if (*text >= 'a' && *text <= 'f') digit = (unsigned)(*text-'a')+10u;
        else return NULL;
        if (value > (UINTPTR_MAX-digit)/16u) return NULL;
        value = 16u*value+digit;
    }
    return (HANDLE)value;
}

int md_document_pdf_worker(const char *handle_text)
{
    HANDLE handle = worker_handle(handle_text);
    if (!handle) return MD_ERROR;
    PdfExchange *box = MapViewOfFile(handle,FILE_MAP_WRITE,0,0,sizeof(*box));
    if (!box) return MD_ERROR;
    bool valid = box->magic == PDF_EXCHANGE_MAGIC && !box->completed;
    if (valid) {
        box->status = pdf_worker_read(box);
        box->completed = PDF_EXCHANGE_MAGIC;
    }
    UnmapViewOfFile(box);
    CloseHandle(handle);
    return valid ? MD_OK : MD_ERROR;
}

static bool start_worker(HANDLE mapping,PROCESS_INFORMATION *process)
{
    wchar_t *names = malloc((2u*PDF_PATH_LIMIT+64u)*sizeof(*names));
    if (!names) return false;
    wchar_t *image = names, *command = names+PDF_PATH_LIMIT;
    DWORD length = GetModuleFileNameW(NULL,image,PDF_PATH_LIMIT);
    SIZE_T bytes = 0;
    STARTUPINFOEXW startup = {0};
    startup.StartupInfo.cb = sizeof(startup);
    bool started = false, attributes = false;
    if (!length || length >= PDF_PATH_LIMIT || swprintf_s(command,PDF_PATH_LIMIT+64u,
            L"\"%ls\" --pdf-worker %llx",image,(unsigned long long)(uintptr_t)mapping) < 0) goto done;
    (void)InitializeProcThreadAttributeList(NULL,2,0,&bytes);
    if (!bytes) goto done;
    startup.lpAttributeList = malloc(bytes);
    if (!startup.lpAttributeList || !InitializeProcThreadAttributeList(startup.lpAttributeList,2,0,&bytes))
        goto done;
    attributes = true;
    DWORD64 mitigations = PROCESS_CREATION_MITIGATION_POLICY_PROHIBIT_DYNAMIC_CODE_ALWAYS_ON |
        PROCESS_CREATION_MITIGATION_POLICY_IMAGE_LOAD_NO_REMOTE_ALWAYS_ON |
        PROCESS_CREATION_MITIGATION_POLICY_IMAGE_LOAD_NO_LOW_LABEL_ALWAYS_ON;
    if (!UpdateProcThreadAttribute(startup.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                   &mapping,sizeof(mapping),NULL,NULL) ||
        !UpdateProcThreadAttribute(startup.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_MITIGATION_POLICY,
                                   &mitigations,sizeof(mitigations),NULL,NULL)) goto done;
    started = CreateProcessW(image,command,NULL,NULL,TRUE,
                CREATE_SUSPENDED|CREATE_NO_WINDOW|EXTENDED_STARTUPINFO_PRESENT,
                NULL,NULL,&startup.StartupInfo,process) != FALSE;
done:
    if (attributes) DeleteProcThreadAttributeList(startup.lpAttributeList);
    free(startup.lpAttributeList);
    free(names);
    return started;
}

static MdMediaStatus run_worker(HANDLE mapping,PdfExchange *box)
{
    HANDLE job = CreateJobObjectW(NULL,NULL);
    if (!job) return MD_MEDIA_UNAVAILABLE;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {0};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE |
        JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION | JOB_OBJECT_LIMIT_ACTIVE_PROCESS |
        JOB_OBJECT_LIMIT_PROCESS_MEMORY;
    limits.BasicLimitInformation.ActiveProcessLimit = 1;
    limits.ProcessMemoryLimit = box->assets[0] ? 384u*1024u*1024u : PDF_WORK_MEMORY;
    MdMediaStatus status = MD_MEDIA_UNAVAILABLE;
    PROCESS_INFORMATION process = {0};
    if (!SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof(limits)) ||
        !start_worker(mapping,&process)) goto done;
    if (!AssignProcessToJobObject(job,process.hProcess) || ResumeThread(process.hThread) == (DWORD)-1) {
        (void)TerminateProcess(process.hProcess,MD_ERROR);
        goto done;
    }
    DWORD wait = WaitForSingleObject(process.hProcess,box->assets[0] ? 20000u : PDF_WORK_TIME_MS);
    if (wait == WAIT_TIMEOUT) {
        (void)TerminateJobObject(job,MD_ERROR);
        status = MD_MEDIA_WORK_LIMIT;
        goto done;
    }
    DWORD code = MD_ERROR;
    if (wait == WAIT_OBJECT_0 && GetExitCodeProcess(process.hProcess,&code) && code == MD_OK &&
        box->magic == PDF_EXCHANGE_MAGIC && box->completed == PDF_EXCHANGE_MAGIC &&
        box->status >= MD_MEDIA_OK && box->status <= MD_MEDIA_WORK_LIMIT) status = box->status;
done:
    if (process.hThread) CloseHandle(process.hThread);
    if (process.hProcess) CloseHandle(process.hProcess);
    CloseHandle(job);
    return status;
}

static MdMediaStatus read_pdf(const void *data,size_t bytes,unsigned page,bool image,bool all_pages,
                              const char *assets,MdMediaDocument *out,size_t capacity,size_t *count)
{
    if (assets && (!*assets || strlen(assets)>=sizeof(((PdfExchange *)0)->assets))) return MD_MEDIA_UNAVAILABLE;
    SECURITY_ATTRIBUTES access = {sizeof(access),NULL,TRUE};
    HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE,&access,PAGE_READWRITE,0,sizeof(PdfExchange),NULL);
    if (!mapping) return MD_MEDIA_UNAVAILABLE;
    PdfExchange *box = MapViewOfFile(mapping,FILE_MAP_WRITE,0,0,sizeof(*box));
    MdMediaStatus status = MD_MEDIA_UNAVAILABLE;
    if (box) {
        box->magic = PDF_EXCHANGE_MAGIC;
        box->bytes = bytes;
        box->page = page;
        box->image = image;
        box->all_pages = all_pages;
        box->capacity = capacity;
        if (assets) memcpy(box->assets,assets,strlen(assets)+1u);
        memcpy(box->data,data,bytes);
        status = run_worker(mapping,box);
        if (status == MD_MEDIA_OK) {
            char digest[65];
            if (!box->count || box->count > capacity || (!all_pages && box->count != 1) ||
                !md_document_media_sha256(data,bytes,digest)) status = MD_MEDIA_UNAVAILABLE;
            for (size_t i=0;status == MD_MEDIA_OK && i<box->count;++i) {
                const MdMediaDocument *part = &box->parts[i];
                size_t expected_page = image ? 0 : page ? page : i+1u;
                bool readable = part->page_status == MD_MEDIA_OK;
                bool gap = all_pages && (part->page_status == MD_MEDIA_NO_TEXT ||
                                         part->page_status == MD_MEDIA_LIMIT ||
                                         part->page_status == MD_MEDIA_INVALID);
                if ((!readable && !gap) || (readable != (part->bytes != 0)) ||
                    (gap && part->ocr.count) ||
                    part->bytes > MD_DOCUMENT_LIMIT || part->page_number != expected_page ||
                    part->ocr.count > MD_OCR_LINES || (image && !part->ocr.count) ||
                    part->text[part->bytes] || memchr(part->text,'\0',part->bytes) ||
                    !md_utf8_valid(part->text,part->bytes)) status = MD_MEDIA_UNAVAILABLE;
            }
            if (status == MD_MEDIA_OK) {
                for (size_t i=0;i<box->count;++i) {
                    const MdMediaDocument *part = &box->parts[i];
                    out[i] = (MdMediaDocument){.kind=image ? MD_MEDIA_IMAGE_OCR : MD_MEDIA_PDF,
                        .bytes=part->bytes,.page_number=part->page_number,
                        .page_count=all_pages ? box->count : 0,.page_status=part->page_status,.ocr=part->ocr};
                    memcpy(out[i].text,part->text,part->bytes+1u);
                    memcpy(out[i].raw_sha256,digest,sizeof digest);
                }
                *count = box->count;
            }
        }
        UnmapViewOfFile(box);
    }
    CloseHandle(mapping);
    return status;
}
#endif
#endif

#if !defined(_WIN32) || !defined(_WIN64)
int md_document_pdf_worker(const char *handle_text)
{
    (void)handle_text;
    return MD_ERROR;
}
#endif

MdMediaStatus md_document_raster_read(const void *data,size_t bytes,const char *part,bool image,
                                      const char *assets,MdMediaDocument *out)
{
    unsigned page;
    if (!out || !data || bytes < 5 || bytes > MD_MEDIA_INPUT_LIMIT || !page_selector(part,&page))
        return MD_MEDIA_INVALID;
#if defined(_WIN32) && defined(_WIN64)
    size_t count = 0;
    return read_pdf(data,bytes,page,image,false,assets,out,1,&count);
#else
    (void)image;
    (void)assets;
    return MD_MEDIA_UNAVAILABLE;
#endif
}

MdMediaStatus md_document_raster_read_pages(const void *data,size_t bytes,const char *assets,
                                            MdMediaDocument *out,size_t capacity,size_t *count)
{
    if (!out || !count || !capacity || capacity > PDF_PAGE_LIMIT || !data ||
        bytes < 5 || bytes > MD_MEDIA_PDF_INPUT_LIMIT) return MD_MEDIA_UNAVAILABLE;
    *count = 0;
#if defined(_WIN32) && defined(_WIN64)
    return read_pdf(data,bytes,0,false,true,assets,out,capacity,count);
#else
    (void)assets;
    return MD_MEDIA_UNAVAILABLE;
#endif
}
