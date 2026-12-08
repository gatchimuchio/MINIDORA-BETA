#include "document_ocr_win.h"

#if defined(_WIN32) && defined(_WIN64)
#include "../common/json.h"
#include <windows.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

/* Only the import closure of the optional x64 Tesseract 5.5.3 library is
   loaded. Every non-system import is preloaded by verified absolute name in
   dependency order, so the loader never searches an asset or working directory. */
typedef struct { const wchar_t *name; DWORD bytes; const char *hash; } AssetPin;
static const AssetPin libraries[] = {
    {L"bin\\libb2-1.dll",34653u,"77bab532b5421d6cdddb96c3ae9a4bde144eb481ccaf243336c9f8c690a50987"},
    {L"bin\\libbz2-1.dll",100964u,"b79cd3a7102e359ef6324e98966a67939e58ec2b651ae2847cae84a4dfa453f7"},
    {L"bin\\libexpat-1.dll",237603u,"92ae866c6c58dd2d8366aa0e6230ba8d434d5306e8d8c3a08b7e61750fc16153"},
    {L"bin\\libiconv-2.dll",1143148u,"7a282a854e01be726c6cccfe46f548c716aa45b3014818468253aaa4efbcd067"},
    {L"bin\\liblz4.dll",158649u,"35f917274bca8f19677ba66f1b3cc3c83568c3249fc43215fc16e76439c8e856"},
    {L"bin\\liblzma-5.dll",191836u,"dc9edb9bd83b0371fe68d96cb3e70cd17b7a5aba958326a18f8210cb812432e9"},
    {L"bin\\libzstd.dll",1218273u,"b95c223a9548a9ecf51377c962e0bc8f0c51eb0c6f67a296dbc885996f0dd40d"},
    {L"bin\\zlib1.dll",128488u,"93e9243a44c29200eeacaf9658efe2558581770e4b11ca4b500e18e424a6e3b5"},
    {L"bin\\libarchive-13.dll",972210u,"ddabddfdc98e1e1342ce4a7069fb4004de6c870d7bc9f4e95ef243dd18468e97"},
    {L"bin\\libbrotlicommon.dll",143429u,"ca7bc06ead80259971badf2cd0bfc688db9154dad65f139f49a38b4be9976f97"},
    {L"bin\\libbrotlidec.dll",62461u,"a142dc6cfa77cb907028aa9426f486f3d8de37855e8db2ae2894147908121881"},
    {L"bin\\libintl-8.dll",298731u,"0537c3dd2378218508ebe3cc416d72a99ee2d24ae1c5525e23458f32544ef861"},
    {L"bin\\libunistring-5.dll",2251328u,"b91e2850d3668d4931056a8f4d35783b8ec3eea3735485108a936a072cd16071"},
    {L"bin\\libidn2-0.dll",247081u,"9880b52651a0247640a2531d777380f7c35fac7efa7e3979b265ddcb78db8642"},
    {L"bin\\libpsl-5.dll",105304u,"b31fc70eda598a39b65fe2736d815518db0652d641346f75eac40c2a0499b058"},
    {L"bin\\libssh2-1.dll",271318u,"ee7fe3e749859334c99e9261689481dd879811122598d22585421f95d29fc7ae"},
    {L"bin\\libcurl-4.dll",1226963u,"3d302f9690e810fdfd950254e2f0663d0ff768737f350c602a4ed3a06e9b6b2b"},
    {L"bin\\libwinpthread-1.dll",65955u,"6a661d5846d80a91394dbb9b2dab87ba3cc705eac80ad45fe73677bff70cd6d2"},
    {L"bin\\libgcc_s_seh-1.dll",954773u,"172cfdc9d83703ec0a0ca2cee08f6cf2a166b801717ee51a56b3a63b36bc2f83"},
    {L"bin\\libgif-7.dll",45777u,"5b3d837ccaab84683dd93fbaddf2d98e1a9f90e0ddb8ea73dc70157adb4d26f1"},
    {L"bin\\libjpeg-8.dll",967968u,"b564d34adaca83e73af0e2231719dd0198ea6cd074c64b2ba85bfd7182f27db7"},
    {L"bin\\libopenjp2-7.dll",519082u,"123587086cb1a25d2a338fb9b7c1d6bda10bf9062625b4f08c6a92b3d9cafe47"},
    {L"bin\\libpng16-16.dll",264269u,"3737838ee8d6b893df7bdabf7439775371a57dce7e17ee6b35586023c64bd9ab"},
    {L"bin\\libdeflate.dll",99228u,"3f3fc3a73bc3623dc93b37bb321c484d3731d93006fd01c0495d15711826eb44"},
    {L"bin\\libjbig-0.dll",62083u,"275a827ba6839d47cfdbe059db1b1b403a92ff26e2b76a29362915487868bef2"},
    {L"bin\\libstdc++-6.dll",26390974u,"5fe5d4d8f6636eb6f2dc55be99dc5dc8a6c40db1abdf592e84480d1e6985abd0"},
    {L"bin\\libLerc.dll",804265u,"6887fb5aeabf382a835a4cb693025e8d48d9c90e82ca4eae5d2d8ffb70c6ca9a"},
    {L"bin\\libsharpyuv-0.dll",53757u,"ab0c9f61dc69b6bcdff1011e215f8d5fd6e5096aba9be3386ab87f217fbbeffe"},
    {L"bin\\libwebp-7.dll",749724u,"c6c21a10f8cfe13270832e64640b82709e1d87b956b5f15af435a6c25acd6bbf"},
    {L"bin\\libtiff-6.dll",625178u,"47fe69165bf8e211aaa84224f51f145dc894e330fe7ca167f7c99419e0c8c894"},
    {L"bin\\libwebpmux-3.dll",82858u,"2c8a2e9d7901ec65330f31f9989c2a07ef0506e903b485fcd8b241a6bab9b88f"},
    {L"bin\\libleptonica-6.dll",2850600u,"1869b44e3d46fd830620b042477e5d60a950779582f38f60291547efb27792f1"},
    {L"bin\\libtesseract-5.dll",3501048u,"54d54528b453ce3a5ba79487687f8df43e7b194b9ea97beba74200453fe1fb46"}
};
static const AssetPin model = {L"tessdata\\jpn.traineddata",35659159u,
    "6f416b902d129d8cc28e99c33244034b1cf52549e8560f6320b06d317852159a"};

typedef struct {
    const void *view;
    HANDLE file, mapping;
    wchar_t path[2048];
} LockedFile;

static void release_file(LockedFile *f)
{
    if (f->view) UnmapViewOfFile(f->view);
    if (f->mapping) CloseHandle(f->mapping);
    if (f->file && f->file != INVALID_HANDLE_VALUE) CloseHandle(f->file);
}

static bool lock_asset(const wchar_t *root,const AssetPin *pin,LockedFile *f)
{
    wchar_t name[2048];
    if (swprintf_s(name,2048,L"%ls\\%ls",root,pin->name) < 0) return false;
    f->file = CreateFileW(name,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,
                          FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    BY_HANDLE_FILE_INFORMATION info;
    if (f->file == INVALID_HANDLE_VALUE || GetFileType(f->file) != FILE_TYPE_DISK ||
        !GetFileInformationByHandle(f->file,&info) || info.nFileSizeHigh || info.nFileSizeLow != pin->bytes ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))) return false;
    DWORD n = GetFinalPathNameByHandleW(f->file,f->path,2048,FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);
    if (!n || n >= 2048u || wcsncmp(f->path,L"\\\\?\\",4) || _wcsicmp(f->path+4,name)) return false;
    f->mapping = CreateFileMappingW(f->file,NULL,PAGE_READONLY,0,0,NULL);
    if (!f->mapping) return false;
    f->view = MapViewOfFile(f->mapping,FILE_MAP_READ,0,0,pin->bytes);
    char hash[65];
    return f->view && md_document_media_sha256(f->view,pin->bytes,hash) && !strcmp(hash,pin->hash);
}

typedef struct {
    void *(*create)(void);
    void (*destroy)(void *);
    int (*init)(void *,const char *,int,const char *,int,char **,int,char **,char **,size_t,int);
    void (*psm)(void *,int);
    void (*image)(void *,const unsigned char *,int,int,int,int);
    int (*recognize)(void *,void *);
    void *(*iterator)(void *);
    void (*release_iterator)(void *);
    const void *(*page)(const void *);
    int (*begin)(const void *,int);
    int (*box)(const void *,int,int *,int *,int *,int *);
    float (*confidence)(const void *,int);
    char *(*text)(const void *,int);
    void (*release_text)(char *);
    int (*next)(void *,int);
} OcrApi;

static bool bind_ocr(HMODULE library,OcrApi *a)
{
#define SYMBOL(field,name) do { FARPROC p = GetProcAddress(library,name); if (!p) return false; \
    _Static_assert(sizeof p == sizeof a->field,"Windows procedure size"); memcpy(&a->field,&p,sizeof p); } while (0)
    SYMBOL(create,"TessBaseAPICreate");
    SYMBOL(destroy,"TessBaseAPIDelete");
    SYMBOL(init,"TessBaseAPIInit5");
    SYMBOL(psm,"TessBaseAPISetPageSegMode");
    SYMBOL(image,"TessBaseAPISetImage");
    SYMBOL(recognize,"TessBaseAPIRecognize");
    SYMBOL(iterator,"TessBaseAPIGetIterator");
    SYMBOL(release_iterator,"TessResultIteratorDelete");
    SYMBOL(page,"TessResultIteratorGetPageIteratorConst");
    SYMBOL(begin,"TessPageIteratorIsAtBeginningOf");
    SYMBOL(box,"TessPageIteratorBoundingBox");
    SYMBOL(confidence,"TessResultIteratorConfidence");
    SYMBOL(text,"TessResultIteratorGetUTF8Text");
    SYMBOL(release_text,"TessDeleteText");
    SYMBOL(next,"TessResultIteratorNext");
#undef SYMBOL
    return true;
}

static MdMediaStatus collect(OcrApi *a,void *it,char *text,size_t *length,MdOcrLayout *layout)
{
    enum { TEXT_LINE = 2, WORD = 3 };
    size_t used = 0, words = 0;
    bool known = false;
    if (!it) return MD_MEDIA_NO_TEXT;
    do {
        const void *page = a->page(it);
        int x=0,y=0,right=0,bottom=0;
        if (!page) return MD_MEDIA_INVALID;
        if (!a->box(page,WORD,&x,&y,&right,&bottom)) continue;
        if (x<0 || y<0 || right<=x || bottom<=y || (size_t)right>layout->width ||
            (size_t)bottom>layout->height) return MD_MEDIA_INVALID;
        if (++words > 512u) return MD_MEDIA_LIMIT;
        bool new_line = !layout->count || a->begin(page,TEXT_LINE);
        if (new_line) {
            if (layout->count == MD_OCR_LINES || used >= MD_DOCUMENT_LIMIT) return MD_MEDIA_LIMIT;
            if (layout->count) text[used++] = '\n';
            layout->line[layout->count++] = (MdOcrLine){used,used,(size_t)x,(size_t)y,
                                                          (size_t)(right-x),(size_t)(bottom-y)};
        }
        MdOcrLine *l = &layout->line[layout->count-1u];
        size_t rx = l->x+l->width, by = l->y+l->height;
        if ((size_t)x<l->x) l->x=(size_t)x;
        if ((size_t)y<l->y) l->y=(size_t)y;
        l->width=(rx>(size_t)right ? rx : (size_t)right)-l->x;
        l->height=(by>(size_t)bottom ? by : (size_t)bottom)-l->y;
        char *word = a->text(it,WORD);
        if (!word) return MD_MEDIA_INVALID;
        size_t n=strlen(word);
        const char *result = word;
        MdMediaStatus status = MD_MEDIA_OK;
        if (!n || n>384u || !md_utf8_valid(word,n)) status = MD_MEDIA_INVALID;
        for (size_t i=0;i<n && status==MD_MEDIA_OK;++i)
            if ((unsigned char)word[i] < 32u || (unsigned char)word[i]==127u) status = MD_MEDIA_INVALID;
        if (a->confidence(it,WORD) < 50.0f) { result="［不明］"; n=strlen(result); }
        else known=true;
        bool space = !new_line && isalnum((unsigned char)text[used-1u]) && isalnum((unsigned char)result[0]);
        if (n+(space ? 1u : 0u) > MD_DOCUMENT_LIMIT-used) status = MD_MEDIA_LIMIT;
        if (status == MD_MEDIA_OK) {
            if (space) text[used++]=' ';
            memcpy(text+used,result,n);
            used+=n;
            l->end=used;
        }
        a->release_text(word);
        if (status != MD_MEDIA_OK) return status;
    } while (a->next(it,WORD));
    if (!known || !used) return MD_MEDIA_NO_TEXT;
    text[used]='\0';
    *length=used;
    return MD_MEDIA_OK;
}

MdMediaStatus md_ocr_grayscale(const char *assets,const unsigned char *gray,size_t width,size_t height,
                               char text[MD_DOCUMENT_LIMIT+1],size_t *length,MdOcrLayout *layout)
{
    enum { LIBRARIES = sizeof libraries/sizeof *libraries };
    wchar_t root[1024];
    if (!assets || !gray || !width || !height || width>MD_OCR_SIDE || height>MD_OCR_SIDE ||
        !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,assets,-1,root,1024)) return MD_MEDIA_UNAVAILABLE;
    for (wchar_t *p=root;*p;++p) if (*p==L'/') *p=L'\\';
    if (!((root[0]>=L'A' && root[0]<=L'Z') || (root[0]>=L'a' && root[0]<=L'z')) ||
        root[1]!=L':' || root[2]!=L'\\') return MD_MEDIA_UNAVAILABLE;
    wchar_t drive[] = {root[0],L':',L'\\',0};
    if (GetDriveTypeW(drive)!=DRIVE_FIXED || !SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32))
        return MD_MEDIA_UNAVAILABLE;
    size_t path_size=wcslen(root);
    while (path_size>3u && root[path_size-1u]==L'\\') root[--path_size]=0;
    HMODULE loaded[LIBRARIES]={0};
    LockedFile trained={0};
    MdMediaStatus status=MD_MEDIA_UNAVAILABLE;
    if (!lock_asset(root,&model,&trained)) goto done;
    for (size_t i=0;i<LIBRARIES;++i) {
        LockedFile f={0};
        if (lock_asset(root,&libraries[i],&f))
            loaded[i]=LoadLibraryExW(f.path,NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);
        release_file(&f);
        if (!loaded[i]) goto done;
    }
    OcrApi a;
    if (!bind_ocr(loaded[LIBRARIES-1],&a)) goto done;
    void *reader=a.create();
    if (!reader) goto done;
    /* OEM 0 selects the legacy (non-LSTM) recognizer. Use verified model
       bytes directly, so no external configuration or fallback models load. */
    if (a.init(reader,trained.view,(int)model.bytes,"jpn",0,NULL,0,NULL,NULL,0,0)==0) {
        a.psm(reader,6);
        a.image(reader,gray,(int)width,(int)height,1,(int)width);
        if (a.recognize(reader,NULL)==0) {
            void *it=a.iterator(reader);
            layout->width=width;
            layout->height=height;
            status=collect(&a,it,text,length,layout);
            if (it) a.release_iterator(it);
        }
    }
    a.destroy(reader);
done:
    for (size_t i=LIBRARIES;i>0;--i) if (loaded[i-1u]) FreeLibrary(loaded[i-1u]);
    release_file(&trained);
    return status;
}
#endif
