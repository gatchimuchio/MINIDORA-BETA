#if defined(__linux__) && defined(__x86_64__)
#define _GNU_SOURCE
#endif

#include "document_pdf_win.h"
#include "document_ocr_win.h"
#include "../core/graphics_codec.h"

#include "../common/json.h"

#include <math.h>
#include <stdint.h>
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

#if defined(_WIN32) && defined(_WIN64)
#define MD_WINDOWS_PDF
#define PDF_CALL WINAPI
#include <windows.h>
#include <wchar.h>
#elif defined(__linux__) && defined(__x86_64__) && defined(__GLIBC__) && \
      (__GLIBC__>2 || (__GLIBC__==2 && __GLIBC_MINOR__>=34))
#define MD_LINUX_PDF
#define PDF_CALL
#endif

#if defined(MD_WINDOWS_PDF) || defined(MD_LINUX_PDF)
#define PDF_WORK_TIME_MS 5000u
#define PDF_WORK_MEMORY (128u*1024u*1024u)
#define PDF_EXCHANGE_MAGIC 0x4d445002u

typedef struct {
    size_t bytes, page_number;
    MdMediaStatus status;
    MdOcrLayout ocr;
} PdfPart;

typedef struct {
    unsigned magic, page;
    bool image, all_pages, wide_text;
    char assets[1024];
    size_t bytes, capacity, count;
    unsigned completed;
    MdMediaStatus status;
    PdfPart parts[PDF_PAGE_LIMIT];
    char text[MD_MEDIA_PDF_TEXT_LIMIT+PDF_PAGE_LIMIT];
    unsigned char data[MD_MEDIA_PDF_INPUT_LIMIT];
} PdfExchange;

typedef struct {
    void (PDF_CALL *init)(void);
    void (PDF_CALL *destroy)(void);
    void *(PDF_CALL *open)(const void *,size_t,const char *);
    void (PDF_CALL *close)(void *);
    unsigned long (PDF_CALL *error)(void);
    int (PDF_CALL *security)(void *);
    int (PDF_CALL *count)(void *);
    void *(PDF_CALL *load_page)(void *,int);
    void (PDF_CALL *close_page)(void *);
    void *(PDF_CALL *load_text)(void *);
    void (PDF_CALL *close_text)(void *);
#ifdef MD_WINDOWS_PDF
    float (PDF_CALL *width)(void *);
    float (PDF_CALL *height)(void *);
    void *(PDF_CALL *bitmap)(int,int,int,void *,int);
    void (PDF_CALL *free_bitmap)(void *);
    void (PDF_CALL *render)(void *,void *,int,int,int,int,int,int);
#endif
    int (PDF_CALL *count_chars)(void *);
    int (PDF_CALL *map_error)(void *,int);
    int (PDF_CALL *get_text)(void *,int,int,unsigned short *);
} PdfLibrary;

#ifdef MD_WINDOWS_PDF
#define PDF_PATH_LIMIT 32768u
#define PDF_DLL_SIZE 7846912u

/* NuGet bblanchon.PDFium.Win32 160.0.8165, win-x64, without V8 or XFA. */
static const char pdf_library_sha256[] =
    "31d249b8535dd5f351ae7f4b714dc4bb1d76b6069b321a309bc99271dd65f566";

typedef HMODULE PdfModule;
typedef FARPROC PdfSymbol;

static PdfSymbol find_symbol(PdfModule module,const char *name)
{
    return GetProcAddress(module,name);
}

static void close_library(PdfModule module)
{
    FreeLibrary(module);
}

static PdfModule pinned_library(void)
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

#else
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

typedef void *PdfModule;
typedef void *PdfSymbol;

#define PDF_LIBRARY_SIZE 8287344u

static const char pdf_library_sha256[] =
    "63b70290e3e88eff6b236a4c87cb58461b4fe9fae56217314eeda31aff741479";

static PdfSymbol find_symbol(PdfModule module,const char *name)
{
    return dlsym(module,name);
}

static void close_library(PdfModule module)
{
    (void)dlclose(module);
}

static bool copy_library(int source,int target)
{
    if (ftruncate(target,PDF_LIBRARY_SIZE)) return false;
    unsigned char *image=mmap(NULL,PDF_LIBRARY_SIZE,PROT_READ|PROT_WRITE,MAP_SHARED,target,0);
    if (image==MAP_FAILED) return false;
    size_t offset=0;
    while (offset<PDF_LIBRARY_SIZE) {
        ssize_t count=read(source,image+offset,PDF_LIBRARY_SIZE-offset);
        if (count<0 && errno==EINTR) continue;
        if (count<=0) break;
        offset+=(size_t)count;
    }
    return munmap(image,PDF_LIBRARY_SIZE)==0 && offset==PDF_LIBRARY_SIZE;
}

static PdfModule pinned_library(void)
{
    char path[4096];
    ssize_t size=readlink("/proc/self/exe",path,sizeof(path)-1u);
    if (size<=0 || (size_t)size>=sizeof(path)-1u) return NULL;
    path[size]='\0';
    char *name=strrchr(path,'/');
    static const char soname[]="libpdfium.so";
    if (!name || (size_t)(name+1-path)+sizeof(soname)>sizeof(path)) return NULL;
    memcpy(name+1,soname,sizeof(soname));
    int source=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if (source<0) return NULL;
    struct stat file;
    int copy=-1;
    PdfModule module=NULL;
    if (fstat(source,&file) || !S_ISREG(file.st_mode) || file.st_size!=PDF_LIBRARY_SIZE) goto done;
    copy=memfd_create("minidora-pdfium",MFD_CLOEXEC|MFD_ALLOW_SEALING);
    if (copy<0 || !copy_library(source,copy) ||
        fcntl(copy,F_ADD_SEALS,F_SEAL_WRITE|F_SEAL_GROW|F_SEAL_SHRINK|F_SEAL_SEAL)<0) goto done;
    /* Load the same immutable bytes that passed the digest check. */
    const void *image=mmap(NULL,PDF_LIBRARY_SIZE,PROT_READ,MAP_SHARED,copy,0);
    if (image==MAP_FAILED) goto done;
    char hash[65];
    bool valid=md_document_media_sha256(image,PDF_LIBRARY_SIZE,hash) && !strcmp(hash,pdf_library_sha256);
    (void)munmap((void *)image,PDF_LIBRARY_SIZE);
    if (!valid) goto done;
    char fd_path[48];
    int written=snprintf(fd_path,sizeof(fd_path),"/proc/self/fd/%d",copy);
    if (written>0 && (size_t)written<sizeof(fd_path)) module=dlopen(fd_path,RTLD_NOW|RTLD_LOCAL);
done:
    if (copy>=0) (void)close(copy);
    (void)close(source);
    return module;
}
#endif

static bool load_functions(PdfModule module,PdfLibrary *api)
{
#define PDF_SYMBOL(field,symbol) do { \
        PdfSymbol proc = find_symbol(module,symbol); \
        if (!proc) return false; \
        _Static_assert(sizeof(api->field) == sizeof(proc),"PDFium symbol size"); \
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
#ifdef MD_WINDOWS_PDF
    PDF_SYMBOL(width,"FPDF_GetPageWidthF");
    PDF_SYMBOL(height,"FPDF_GetPageHeightF");
    PDF_SYMBOL(bitmap,"FPDFBitmap_CreateEx");
    PDF_SYMBOL(free_bitmap,"FPDFBitmap_Destroy");
    PDF_SYMBOL(render,"FPDF_RenderPageBitmap");
#endif
    PDF_SYMBOL(count_chars,"FPDFText_CountChars");
    PDF_SYMBOL(map_error,"FPDFText_HasUnicodeMapError");
    PDF_SYMBOL(get_text,"FPDFText_GetText");
#undef PDF_SYMBOL
    return true;
}

#ifdef MD_WINDOWS_PDF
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
    PdfPart *part = &box->parts[0];
    MdMediaStatus status=md_ocr_grayscale(box->assets,raster.pixels,raster.width,raster.height,
                                          box->text,&part->bytes,&part->ocr);
    free(raster.pixels);
    if (status == MD_MEDIA_OK) box->count = 1;
    return status;
}

static MdMediaStatus read_scanned_page(PdfLibrary *api,void *page,const char *assets,
                                       PdfPart *part,char *text,size_t available)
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
        char recognized[MD_DOCUMENT_LIMIT+1];
        status=md_ocr_grayscale(assets,gray,(size_t)width,(size_t)height,
                                recognized,&part->bytes,&part->ocr);
        if (status==MD_MEDIA_OK) {
            if (part->bytes>available) status=MD_MEDIA_LIMIT;
            else memcpy(text,recognized,part->bytes+1u);
        }
    }
    free(gray);
    return status;
}
#endif

/* Keep the text-only page test identical across platforms. */
static bool pdf_space(unsigned short c)
{
    return (c>=9u && c<=13u) || c==0x20u || c==0x85u || c==0xa0u || c==0x1680u || c==0x180eu ||
           (c>=0x2000u && c<=0x200au) || (c>=0x2028u && c<=0x2029u) || c==0x202fu || c==0x205fu || c==0x3000u;
}

static MdMediaStatus pdf_text_utf8(const unsigned short *text,int length,
                                   char *out,size_t available,size_t *length_out)
{
    bool visible=false;
    for (int i=0;i<length;++i) {
        if (!text[i] || text[i]==0xfffdu) return MD_MEDIA_UNSUPPORTED;
        if (!pdf_space(text[i])) visible=true;
    }
    if (!visible) return MD_MEDIA_NO_TEXT;
    size_t bytes=0;
    for (int i=0;i<length;++i) {
        uint32_t code=text[i];
        if (code>=0xd800u && code<=0xdfffu) {
            if (code>0xdbffu || i+1==length || text[i+1]<0xdc00u || text[i+1]>0xdfffu)
                return MD_MEDIA_UNSUPPORTED;
            code=0x10000u+((code-0xd800u)<<10)+(text[++i]-0xdc00u);
        }
        size_t width=code<0x80u ? 1u : code<0x800u ? 2u : code<0x10000u ? 3u : 4u;
        if (width>available-bytes) return MD_MEDIA_LIMIT;
        static const unsigned char prefix[]={0,0,0xc0u,0xe0u,0xf0u};
        for (size_t remaining=width;remaining>1u;--remaining) {
            out[bytes+remaining-1u]=(char)(0x80u|(code&0x3fu));
            code>>=6;
        }
        out[bytes]=(char)(prefix[width]|code);
        bytes+=width;
    }
    out[bytes]='\0';
    *length_out=bytes;
    return MD_MEDIA_OK;
}

static MdMediaStatus read_page(PdfLibrary *api,void *document,unsigned chosen,
                               const char *assets,PdfPart *part,char *out,size_t available,
                               size_t char_limit)
{
    void *page = api->load_page(document,(int)chosen-1);
    if (!page) return MD_MEDIA_INVALID;
    MdMediaStatus outcome = MD_MEDIA_INVALID;
    void *text = api->load_text(page);
    if (!text) goto done;
    int count = api->count_chars(text);
    if (count < 0) goto done;
    if (!count) { outcome = MD_MEDIA_NO_TEXT; goto done; }
    if ((size_t)count>char_limit) { outcome=MD_MEDIA_LIMIT; goto done; }
    for (int i=0;i<count;++i) {
        if (api->map_error(text,i)) { outcome = MD_MEDIA_UNSUPPORTED; goto done; }
    }
    unsigned short *wide=malloc(((size_t)count+1u)*sizeof *wide);
    if (!wide) { outcome=MD_MEDIA_WORK_LIMIT; goto done; }
    int written = api->get_text(text,0,count,wide);
    if (written>0 && written<=count+1 && wide[written-1]==0)
        outcome=pdf_text_utf8(wide,written-1,out,available,&part->bytes);
    free(wide);
done:
    if (text) api->close_text(text);
#ifdef MD_WINDOWS_PDF
    if (outcome==MD_MEDIA_NO_TEXT && *assets) outcome=read_scanned_page(api,page,assets,part,out,available);
#else
    (void)assets;
#endif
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
    size_t used=0, text_bytes=0;
    size_t char_limit=box->wide_text ? MD_MEDIA_PDF_TEXT_LIMIT : MD_DOCUMENT_LIMIT;
    for (unsigned page = first;page <= last;++page) {
        PdfPart *part=&box->parts[page-first];
        size_t available=box->wide_text ? MD_MEDIA_PDF_TEXT_LIMIT-text_bytes : MD_DOCUMENT_LIMIT;
        MdMediaStatus result=read_page(api,document,page,box->assets,part,box->text+used,available,char_limit);
        if (result!=MD_MEDIA_OK) {
            if (!box->all_pages || result==MD_MEDIA_WORK_LIMIT) return result;
            if (result!=MD_MEDIA_NO_TEXT && result!=MD_MEDIA_LIMIT) result=MD_MEDIA_INVALID;
            *part=(PdfPart){.page_number=page,.status=result};
            box->text[used]='\0';
        }
        text_bytes+=part->bytes;
        used+=part->bytes+1u;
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
    if (box->image) {
#ifdef MD_WINDOWS_PDF
        if (box->assets[0] && !box->page && !box->all_pages) return read_image(box);
#endif
        return MD_MEDIA_UNAVAILABLE;
    }
    if (memcmp(box->data,"%PDF-",5)) return MD_MEDIA_UNAVAILABLE;
    PdfModule module = pinned_library();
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
    close_library(module);
    return outcome;
}

static bool prepare_exchange(PdfExchange *box,const void *data,size_t bytes,unsigned page,bool image,
                             bool all_pages,const char *assets,size_t capacity,bool wide_text)
{
    if (assets && (!*assets || strlen(assets)>=sizeof box->assets)) return false;
    box->magic=PDF_EXCHANGE_MAGIC;
    box->bytes=bytes;
    box->page=page;
    box->image=image;
    box->all_pages=all_pages;
    box->wide_text=wide_text;
    box->capacity=capacity;
    if (assets) memcpy(box->assets,assets,strlen(assets)+1u);
    memcpy(box->data,data,bytes);
    return true;
}

static MdMediaStatus project_exchange(const PdfExchange *box,const void *data,size_t bytes,
                                      unsigned page,bool image,bool all_pages,MdMediaDocument *out,
                                      size_t capacity,size_t *count,char *pdf_text)
{
    if (box->magic!=PDF_EXCHANGE_MAGIC || box->completed!=PDF_EXCHANGE_MAGIC ||
        box->status<MD_MEDIA_OK || box->status>MD_MEDIA_WORK_LIMIT) return MD_MEDIA_UNAVAILABLE;
    if (box->status!=MD_MEDIA_OK) return box->status;
    char digest[65];
    if (box->page!=page || box->image!=image || box->all_pages!=all_pages ||
        box->wide_text!=(pdf_text!=NULL) || !box->count || box->count>capacity ||
        (!all_pages && box->count!=1) ||
        !md_document_media_sha256(data,bytes,digest)) return MD_MEDIA_UNAVAILABLE;
    size_t offset=0, text_bytes=0;
    for (size_t i=0;i<box->count;++i) {
        const PdfPart *part=&box->parts[i];
        size_t expected_page=image ? 0 : page ? page : i+1u;
        bool readable=part->status==MD_MEDIA_OK;
        bool gap=all_pages && (part->status==MD_MEDIA_NO_TEXT ||
                               part->status==MD_MEDIA_LIMIT || part->status==MD_MEDIA_INVALID);
        size_t available=pdf_text ? MD_MEDIA_PDF_TEXT_LIMIT-text_bytes : MD_DOCUMENT_LIMIT;
        const char *text=box->text+offset;
        if ((!readable && !gap) || (readable!=(part->bytes!=0)) || (gap && part->ocr.count) ||
            part->bytes>available || part->page_number!=expected_page ||
            part->ocr.count>MD_OCR_LINES || (image && !part->ocr.count) || text[part->bytes] ||
            memchr(text,'\0',part->bytes) || !md_utf8_valid(text,part->bytes))
            return MD_MEDIA_UNAVAILABLE;
        text_bytes+=part->bytes;
        offset+=part->bytes+1u;
    }
    if (pdf_text) memcpy(pdf_text,box->text,offset);
    offset=0;
    for (size_t i=0;i<box->count;++i) {
        const PdfPart *part=&box->parts[i];
        out[i]=(MdMediaDocument){.kind=image ? MD_MEDIA_IMAGE_OCR : MD_MEDIA_PDF,
            .bytes=part->bytes,.text_offset=offset,.page_number=part->page_number,
            .page_count=all_pages ? box->count : 0,.page_status=part->status,.ocr=part->ocr};
        if (!pdf_text) memcpy(out[i].text,box->text+offset,part->bytes+1u);
        memcpy(out[i].raw_sha256,digest,sizeof digest);
        offset+=part->bytes+1u;
    }
    *count=box->count;
    return MD_MEDIA_OK;
}

#ifdef MD_WINDOWS_PDF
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
    if (wait==WAIT_OBJECT_0 && GetExitCodeProcess(process.hProcess,&code) && code==MD_OK)
        status=MD_MEDIA_OK;
done:
    if (process.hThread) CloseHandle(process.hThread);
    if (process.hProcess) CloseHandle(process.hProcess);
    CloseHandle(job);
    return status;
}

static MdMediaStatus read_pdf(const void *data,size_t bytes,unsigned page,bool image,bool all_pages,
                              const char *assets,MdMediaDocument *out,size_t capacity,size_t *count,char *pdf_text)
{
    SECURITY_ATTRIBUTES access = {sizeof(access),NULL,TRUE};
    HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE,&access,PAGE_READWRITE,0,sizeof(PdfExchange),NULL);
    if (!mapping) return MD_MEDIA_UNAVAILABLE;
    PdfExchange *box = MapViewOfFile(mapping,FILE_MAP_WRITE,0,0,sizeof(*box));
    MdMediaStatus status = MD_MEDIA_UNAVAILABLE;
    if (box) {
        if (prepare_exchange(box,data,bytes,page,image,all_pages,assets,capacity,pdf_text!=NULL)) {
            status=run_worker(mapping,box);
            if (status==MD_MEDIA_OK)
                status=project_exchange(box,data,bytes,page,image,all_pages,out,capacity,count,pdf_text);
        }
        UnmapViewOfFile(box);
    }
    CloseHandle(mapping);
    return status;
}
#else
#define PDF_WORK_FD 3

static PdfExchange *map_exchange(int fd)
{
    struct stat file;
    const int required=F_SEAL_GROW|F_SEAL_SHRINK;
    int seals=fcntl(fd,F_GET_SEALS);
    if (seals<0 || (seals&required)!=required || fstat(fd,&file) ||
        !S_ISREG(file.st_mode) || file.st_size!=(off_t)sizeof(PdfExchange)) return NULL;
    PdfExchange *box=mmap(NULL,sizeof(*box),PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    return box==MAP_FAILED ? NULL : box;
}

int md_document_pdf_worker(const char *handle_text)
{
    if (!handle_text || strcmp(handle_text,"3")) return MD_ERROR;
    struct rlimit memory;
    const struct rlimit core={0,0};
    if (getrlimit(RLIMIT_AS,&memory)) return MD_ERROR;
    if (memory.rlim_max>PDF_WORK_MEMORY) memory.rlim_max=PDF_WORK_MEMORY;
    if (memory.rlim_cur>memory.rlim_max) memory.rlim_cur=memory.rlim_max;
    pid_t parent=getppid();
    if (parent<=1 || prctl(PR_SET_PDEATHSIG,SIGKILL,0L,0L,0L) || getppid()!=parent ||
        prctl(PR_SET_NO_NEW_PRIVS,1L,0L,0L,0L) || setrlimit(RLIMIT_CORE,&core) ||
        setrlimit(RLIMIT_AS,&memory)) return MD_ERROR;
    PdfExchange *box=map_exchange(PDF_WORK_FD);
    (void)close(PDF_WORK_FD);
    if (!box) return MD_ERROR;
    bool valid=box->magic==PDF_EXCHANGE_MAGIC && !box->completed;
    if (valid) {
        box->status=pdf_worker_read(box);
        box->completed=PDF_EXCHANGE_MAGIC;
    }
    (void)munmap(box,sizeof(*box));
    return valid ? MD_OK : MD_ERROR;
}

static bool start_pdf_worker(int exchange,pid_t *process)
{
    /* A source descriptor above fd 3 also works when the parent had closed stdio. */
    int fd=fcntl(exchange,F_DUPFD_CLOEXEC,PDF_WORK_FD+1);
    if (fd<0) return false;
    posix_spawn_file_actions_t actions;
    bool initialized=posix_spawn_file_actions_init(&actions)==0;
    char *arguments[]={"minidora","--pdf-worker","3",NULL};
    char *environment[]={NULL};
    bool started=initialized &&
        posix_spawn_file_actions_adddup2(&actions,fd,PDF_WORK_FD)==0 &&
        posix_spawn_file_actions_addclosefrom_np(&actions,PDF_WORK_FD+1)==0 &&
        posix_spawn_file_actions_addopen(&actions,0,"/dev/null",O_RDONLY,0)==0 &&
        posix_spawn_file_actions_addopen(&actions,1,"/dev/null",O_WRONLY,0)==0 &&
        posix_spawn_file_actions_addopen(&actions,2,"/dev/null",O_WRONLY,0)==0 &&
        posix_spawn(process,"/proc/self/exe",&actions,NULL,arguments,environment)==0;
    if (initialized) (void)posix_spawn_file_actions_destroy(&actions);
    (void)close(fd);
    return started;
}

static int64_t worker_milliseconds(void)
{
    struct timespec time;
    if (clock_gettime(CLOCK_MONOTONIC,&time)) return -1;
    return (int64_t)time.tv_sec*1000+time.tv_nsec/1000000;
}

static MdMediaStatus run_pdf_worker(int fd)
{
    pid_t process;
    int64_t start=worker_milliseconds();
    if (start<0 || !start_pdf_worker(fd,&process)) return MD_MEDIA_UNAVAILABLE;
    int status;
    MdMediaStatus outcome=MD_MEDIA_UNAVAILABLE;
    for (;;) {
        pid_t observed=waitpid(process,&status,WNOHANG);
        if (observed==process)
            return WIFEXITED(status) && WEXITSTATUS(status)==MD_OK ? MD_MEDIA_OK : MD_MEDIA_UNAVAILABLE;
        if (observed<0 && errno==ECHILD) return MD_MEDIA_UNAVAILABLE;
        if (observed<0 && errno!=EINTR) break;
        int64_t now=worker_milliseconds();
        if (now<0) break;
        if (now-start>=PDF_WORK_TIME_MS) { outcome=MD_MEDIA_WORK_LIMIT; break; }
        const struct timespec interval={0,2000000};
        (void)nanosleep(&interval,NULL);
    }
    (void)kill(process,SIGKILL);
    while (waitpid(process,&status,0)<0 && errno==EINTR) {}
    return outcome;
}

static MdMediaStatus read_pdf(const void *data,size_t bytes,unsigned page,bool image,bool all_pages,
                              const char *assets,MdMediaDocument *out,size_t capacity,size_t *count,char *pdf_text)
{
    if (image) return MD_MEDIA_UNAVAILABLE;
    int exchange=memfd_create("minidora-pdf-exchange",MFD_CLOEXEC|MFD_ALLOW_SEALING);
    if (exchange<0) return MD_MEDIA_UNAVAILABLE;
    MdMediaStatus status=MD_MEDIA_UNAVAILABLE;
    if (!ftruncate(exchange,sizeof(PdfExchange)) &&
        fcntl(exchange,F_ADD_SEALS,F_SEAL_GROW|F_SEAL_SHRINK|F_SEAL_SEAL)>=0) {
        PdfExchange *box=map_exchange(exchange);
        if (box) {
            if (prepare_exchange(box,data,bytes,page,image,all_pages,assets,capacity,pdf_text!=NULL)) {
                status=run_pdf_worker(exchange);
                if (status==MD_MEDIA_OK)
                    status=project_exchange(box,data,bytes,page,image,all_pages,out,capacity,count,pdf_text);
            }
            (void)munmap(box,sizeof(*box));
        }
    }
    (void)close(exchange);
    return status;
}
#endif

#else
int md_document_pdf_worker(const char *handle_text)
{
    (void)handle_text;
    return MD_ERROR;
}
#endif

MdMediaStatus md_document_raster_read(const void *data,size_t bytes,const char *part,bool image,
                                      const char *assets,MdMediaDocument *out,char *pdf_text)
{
    unsigned page;
    if (!out || !data || bytes < 5 || bytes > MD_MEDIA_INPUT_LIMIT || !page_selector(part,&page) ||
        (image && pdf_text))
        return MD_MEDIA_INVALID;
#if defined(MD_WINDOWS_PDF) || defined(MD_LINUX_PDF)
    size_t count = 0;
    return read_pdf(data,bytes,page,image,false,assets,out,1,&count,pdf_text);
#else
    (void)image;
    (void)assets;
    (void)pdf_text;
    return MD_MEDIA_UNAVAILABLE;
#endif
}

MdMediaStatus md_document_raster_read_pages(const void *data,size_t bytes,const char *assets,
                                            MdMediaDocument *out,size_t capacity,size_t *count,char *pdf_text)
{
    if (!out || !count || !capacity || capacity > PDF_PAGE_LIMIT || !data ||
        bytes < 5 || bytes > MD_MEDIA_PDF_INPUT_LIMIT) return MD_MEDIA_UNAVAILABLE;
    *count = 0;
#if defined(MD_WINDOWS_PDF) || defined(MD_LINUX_PDF)
    return read_pdf(data,bytes,0,false,true,assets,out,capacity,count,pdf_text);
#else
    (void)assets;
    (void)pdf_text;
    return MD_MEDIA_UNAVAILABLE;
#endif
}
