#include "document_media.h"
#include "../common/artifact.h"
#include "document_pdf_win.h"

#include "../common/json.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool label_suffix(const char *label, const char *suffix)
{
    size_t n = strlen(label), s = strlen(suffix);
    if (n < s) return false;
    for (size_t i=0;i<s;++i) {
        char ch = label[n-s+i];
        if (ch >= 'A' && ch <= 'Z') ch = (char)(ch-'A'+'a');
        if (ch != suffix[i]) return false;
    }
    return true;
}

#ifdef _WIN32
#define COBJMACROS
#include <windows.h>
#include <bcrypt.h>
#include <msopc.h>
#include <shlwapi.h>
#include <xmllite.h>
#include <wchar.h>

#ifdef _MSC_VER
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"bcrypt.lib")
#pragma comment(lib,"shlwapi.lib")
#pragma comment(lib,"uuid.lib")
#pragma comment(lib,"xmllite.lib")
#endif

#define MEDIA_ZIP_ITEMS 512u
#define MEDIA_EXPANDED (4u*1024u*1024u)
#define MEDIA_XML_BYTES (1024u*1024u)
#define MEDIA_SHARED_VALUES 16384u
#define MEDIA_SHEET_COUNT 256u
#define MEDIA_ROWS 1048576u
#define MEDIA_COLUMNS 16384u
#define MEDIA_PROJECTION_ROWS 4097u
#define MEDIA_PROJECTION_COLUMNS 128u
#define MEDIA_PROJECTION_CELLS 16384u

static const wchar_t main_ns[] = L"http://schemas.openxmlformats.org/spreadsheetml/2006/main";
static const wchar_t strict_ns[] = L"http://purl.oclc.org/ooxml/spreadsheetml/main";
static const wchar_t relations_ns[] = L"http://schemas.openxmlformats.org/officeDocument/2006/relationships";
static const wchar_t strict_relations_ns[] = L"http://purl.oclc.org/ooxml/officeDocument/relationships";
static const wchar_t workbook_type[] = L"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml";
static const wchar_t worksheet_type[] = L"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml";
static const wchar_t strings_type[] = L"application/vnd.openxmlformats-officedocument.spreadsheetml.sharedStrings+xml";

typedef struct { size_t start,end; } ZipRange;

static unsigned zip_u16(const unsigned char *p)
{
    return (unsigned)p[0] | (unsigned)p[1]<<8;
}

static size_t zip_u32(const unsigned char *p)
{
    return (size_t)p[0] | (size_t)p[1]<<8 | (size_t)p[2]<<16 | (size_t)p[3]<<24;
}

static int compare_zip_range(const void *a,const void *b)
{
    const ZipRange *left = a, *right = b;
    return (left->start > right->start)-(left->start < right->start);
}

/* Check the non-ZIP64 directory and local byte ranges before asking OPC to
   open the package. OPC resolves parts from the memory stream without a cache. */
static MdMediaStatus zip_check(const unsigned char *p,size_t n)
{
    if (n < 22) return MD_MEDIA_INVALID;
    size_t footer = n-22;
    size_t oldest = footer > 65535u ? footer-65535u : 0;
    while (zip_u32(p+footer) != 0x06054b50u || zip_u16(p+footer+20) != n-footer-22) {
        if (footer == oldest) return MD_MEDIA_INVALID;
        --footer;
    }
    if (zip_u16(p+footer+4) || zip_u16(p+footer+6)) return MD_MEDIA_UNSUPPORTED;
    size_t count = zip_u16(p+footer+10), at = zip_u32(p+footer+16);
    if (!count || count != zip_u16(p+footer+8) || at > footer ||
        zip_u32(p+footer+12) != footer-at) return MD_MEDIA_INVALID;
    if (count > MEDIA_ZIP_ITEMS) return MD_MEDIA_LIMIT;
    size_t directory = at, total = 0;
    ZipRange entries[MEDIA_ZIP_ITEMS];
    for (size_t i=0;i<count;++i) {
        if (footer-at < 46 || zip_u32(p+at) != 0x02014b50u) return MD_MEDIA_INVALID;
        unsigned flags = zip_u16(p+at+8), method = zip_u16(p+at+10);
        if ((flags & ~0x080eu) || (method != 0 && method != 8) || zip_u16(p+at+34))
            return MD_MEDIA_UNSUPPORTED;
        size_t name = zip_u16(p+at+28), extra = zip_u16(p+at+30), comment = zip_u16(p+at+32);
        size_t raw = zip_u32(p+at+24), compressed = zip_u32(p+at+20);
        size_t local = zip_u32(p+at+42), full = 46+name+extra+comment;
        if (!name || full > footer-at || local > directory || directory-local < 30 ||
            zip_u32(p+local) != 0x04034b50u || flags != zip_u16(p+local+6) ||
            method != zip_u16(p+local+8) || name != zip_u16(p+local+26) ||
            (method == 0 && compressed != raw)) return MD_MEDIA_INVALID;
        size_t prefix = 30+name+zip_u16(p+local+28);
        if (prefix > directory-local || compressed > directory-local-prefix ||
            memcmp(p+at+46,p+local+30,name)) return MD_MEDIA_INVALID;
        size_t end = local+prefix+compressed;
        if (flags & 8u) {
            size_t remaining = directory-end, checksum = zip_u32(p+at+16);
            if (remaining >= 16 && zip_u32(p+end) == 0x08074b50u &&
                zip_u32(p+end+4) == checksum && zip_u32(p+end+8) == compressed &&
                zip_u32(p+end+12) == raw) end += 16;
            else if (remaining >= 12 && zip_u32(p+end) == checksum &&
                     zip_u32(p+end+4) == compressed && zip_u32(p+end+8) == raw) end += 12;
            else return MD_MEDIA_INVALID;
        } else if (zip_u32(p+local+14) != zip_u32(p+at+16) ||
                   zip_u32(p+local+18) != compressed || zip_u32(p+local+22) != raw) {
            return MD_MEDIA_INVALID;
        }
        if (raw > MEDIA_XML_BYTES || raw > MEDIA_EXPANDED-total) return MD_MEDIA_LIMIT;
        total += raw;
        entries[i] = (ZipRange){local,end};
        at += full;
    }
    if (at != footer) return MD_MEDIA_INVALID;
    qsort(entries,count,sizeof(*entries),compare_zip_range);
    for (size_t i=1;i<count;++i)
        if (entries[i-1].end > entries[i].start) return MD_MEDIA_INVALID;
    return MD_MEDIA_OK;
}

static bool xml_name(IXmlReader *xml,const wchar_t *local,const wchar_t *ns)
{
    const wchar_t *name = NULL, *uri = NULL;
    return SUCCEEDED(IXmlReader_GetLocalName(xml,&name,NULL)) && name && !wcscmp(name,local) &&
           SUCCEEDED(IXmlReader_GetNamespaceUri(xml,&uri,NULL)) && uri && !wcscmp(uri,ns);
}

/* A missing attribute has an empty value. The caller controls when that is legal. */
static bool xml_attribute(IXmlReader *xml,const wchar_t *local,const wchar_t *ns,
                          wchar_t *out,size_t cap)
{
    out[0] = L'\0';
    HRESULT hr = IXmlReader_MoveToAttributeByName(xml,local,ns);
    if (hr == S_FALSE) return true;
    if (FAILED(hr)) return false;
    const wchar_t *value = NULL;
    UINT length = 0;
    hr = IXmlReader_GetValue(xml,&value,&length);
    bool valid = SUCCEEDED(hr) && value && length < cap;
    if (valid) memcpy(out,value,(length+1u)*sizeof(*out));
    return valid && SUCCEEDED(IXmlReader_MoveToElement(xml));
}

static bool utf8_append(char *out,size_t cap,size_t *used,const wchar_t *source,UINT count)
{
    if (!count) return true;
    if (count > MEDIA_XML_BYTES || *used >= cap) return false;
    int available = (int)(cap-*used-1);
    if (!available) return false;
    int n = WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,source,(int)count,
                                out+*used,available,NULL,NULL);
    if (n <= 0) return false;
    *used += (size_t)n;
    out[*used] = '\0';
    return true;
}

static bool xml_root(IXmlReader *xml,const wchar_t *name,const wchar_t **ns)
{
    XmlNodeType node;
    HRESULT hr;
    while ((hr=IXmlReader_Read(xml,&node)) == S_OK && node != XmlNodeType_Element) {}
    if (hr != S_OK) return false;
    if (xml_name(xml,name,main_ns)) *ns = main_ns;
    else if (xml_name(xml,name,strict_ns)) *ns = strict_ns;
    else return false;
    return true;
}

static bool xml_for_part(IOpcPart *part,const wchar_t *wanted,IXmlReader **out)
{
    LPWSTR mime = NULL;
    IStream *stream = NULL;
    IXmlReader *xml = NULL;
    STATSTG stat;
    bool ok = SUCCEEDED(IOpcPart_GetContentType(part,&mime)) && mime && !wcscmp(mime,wanted) &&
        SUCCEEDED(IOpcPart_GetContentStream(part,&stream)) &&
        SUCCEEDED(IStream_Stat(stream,&stat,STATFLAG_NONAME)) && stat.cbSize.QuadPart <= MEDIA_XML_BYTES &&
        SUCCEEDED(CreateXmlReader(&IID_IXmlReader,(void **)&xml,NULL)) &&
        SUCCEEDED(IXmlReader_SetProperty(xml,XmlReaderProperty_DtdProcessing,DtdProcessing_Prohibit)) &&
        SUCCEEDED(IXmlReader_SetProperty(xml,XmlReaderProperty_MaxElementDepth,32)) &&
        SUCCEEDED(IXmlReader_SetInput(xml,(IUnknown *)stream));
    if (mime) CoTaskMemFree(mime);
    if (stream) IStream_Release(stream);
    if (!ok && xml) IXmlReader_Release(xml);
    if (ok) *out = xml;
    return ok;
}

static bool relation_type(const wchar_t *uri,const wchar_t *name)
{
    const wchar_t *bases[] = {relations_ns,strict_relations_ns};
    for (size_t i=0;i<sizeof(bases)/sizeof(bases[0]);++i) {
        size_t n = wcslen(bases[i]);
        if (!wcsncmp(uri,bases[i],n) && uri[n] == L'/' && !wcscmp(uri+n+1,name)) return true;
    }
    return false;
}

static bool relation_part(IOpcPartSet *parts,IOpcRelationship *relation,IOpcPart **out)
{
    OPC_URI_TARGET_MODE mode;
    IOpcUri *source = NULL;
    IUri *target = NULL;
    IOpcPartUri *uri = NULL;
    bool ok = SUCCEEDED(IOpcRelationship_GetTargetMode(relation,&mode)) &&
        mode == OPC_URI_TARGET_MODE_INTERNAL &&
        SUCCEEDED(IOpcRelationship_GetSourceUri(relation,&source)) &&
        SUCCEEDED(IOpcRelationship_GetTargetUri(relation,&target)) &&
        SUCCEEDED(IOpcUri_CombinePartUri(source,target,&uri)) &&
        SUCCEEDED(IOpcPartSet_GetPart(parts,uri,out));
    if (uri) IOpcPartUri_Release(uri);
    if (target) IUri_Release(target);
    if (source) IOpcUri_Release(source);
    return ok;
}

/* Resolve embedded workbook parts by their relationship type and optional ID. */
static bool find_part(IOpcPartSet *parts,IOpcRelationshipSet *set,const wchar_t *name,
                      const wchar_t *id,bool optional,IOpcPart **out)
{
    IOpcRelationshipEnumerator *items = NULL;
    IOpcRelationship *item = NULL;
    bool ok = false;
    if (id) {
        if (FAILED(IOpcRelationshipSet_GetRelationship(set,id,&item))) return false;
        LPWSTR type = NULL;
        ok = SUCCEEDED(IOpcRelationship_GetRelationshipType(item,&type)) && type &&
            relation_type(type,name) && relation_part(parts,item,out);
        if (type) CoTaskMemFree(type);
        IOpcRelationship_Release(item);
        return ok;
    }
    if (FAILED(IOpcRelationshipSet_GetEnumerator(set,&items))) return false;
    BOOL more = FALSE;
    HRESULT hr;
    while (SUCCEEDED(hr=IOpcRelationshipEnumerator_MoveNext(items,&more)) && more) {
        LPWSTR type = NULL;
        if (FAILED(IOpcRelationshipEnumerator_GetCurrent(items,&item))) break;
        HRESULT read = IOpcRelationship_GetRelationshipType(item,&type);
        bool match = SUCCEEDED(read) && type && relation_type(type,name);
        if (type) CoTaskMemFree(type);
        bool found = !match || (!*out && relation_part(parts,item,out));
        IOpcRelationship_Release(item);
        if (FAILED(read) || !found) break;
    }
    if (SUCCEEDED(hr) && !more) ok = optional || *out;
    IOpcRelationshipEnumerator_Release(items);
    return ok;
}

static MdMediaStatus read_sheet(IXmlReader *xml,const char *requested,
                                MdMediaDocument *out,wchar_t relation[256])
{
    const wchar_t *ns = NULL;
    if (!xml_root(xml,L"workbook",&ns)) return MD_MEDIA_INVALID;
    size_t count = 0;
    bool selection = false, in_sheets = false;
    XmlNodeType node;
    HRESULT hr;
    while ((hr=IXmlReader_Read(xml,&node)) == S_OK) {
        UINT depth = 0;
        if (FAILED(IXmlReader_GetDepth(xml,&depth))) return MD_MEDIA_INVALID;
        if (depth == 1 && node == XmlNodeType_Element)
            in_sheets = xml_name(xml,L"sheets",ns) && !IXmlReader_IsEmptyElement(xml);
        else if (depth == 1 && node == XmlNodeType_EndElement) in_sheets = false;
        if (depth != 2 || !in_sheets || node != XmlNodeType_Element || !xml_name(xml,L"sheet",ns)) continue;
        if (++count > MEDIA_SHEET_COUNT) return MD_MEDIA_LIMIT;
        wchar_t name[MD_DOCUMENT_LABEL_LIMIT+1], id[256];
        char utf8[MD_DOCUMENT_LABEL_LIMIT+1] = {0};
        size_t bytes = 0;
        const wchar_t *relations = ns == strict_ns ? strict_relations_ns : relations_ns;
        if (!xml_attribute(xml,L"name",L"",name,sizeof(name)/sizeof(*name)) || !name[0] ||
            !xml_attribute(xml,L"id",relations,id,sizeof(id)/sizeof(*id)) || !id[0] ||
            !utf8_append(utf8,sizeof(utf8),&bytes,name,(UINT)wcslen(name))) return MD_MEDIA_INVALID;
        if (requested ? strcmp(requested,utf8) != 0 : count != 1) continue;
        if (selection) return MD_MEDIA_INVALID;
        selection = true;
        memcpy(out->part,utf8,bytes+1);
        memcpy(relation,id,(wcslen(id)+1)*sizeof(*relation));
    }
    if (FAILED(hr) || !count) return MD_MEDIA_INVALID;
    if (!requested && count != 1) return MD_MEDIA_PART_REQUIRED;
    return selection ? MD_MEDIA_OK : MD_MEDIA_PART_NOT_FOUND;
}

static bool xml_text_node(XmlNodeType node)
{
    return node == XmlNodeType_Text || node == XmlNodeType_Whitespace || node == XmlNodeType_CDATA;
}

static MdMediaStatus read_text_run(IXmlReader *xml,UINT depth,char *out,size_t cap,size_t *bytes)
{
    if (IXmlReader_IsEmptyElement(xml)) return MD_MEDIA_OK;
    XmlNodeType node;
    while (IXmlReader_Read(xml,&node) == S_OK) {
        UINT at = 0;
        if (FAILED(IXmlReader_GetDepth(xml,&at))) break;
        /* XmlLite reports the end tag one level deeper than its start tag. */
        if (node == XmlNodeType_EndElement && at == depth+1) return MD_MEDIA_OK;
        if (node == XmlNodeType_Element) return MD_MEDIA_INVALID;
        if (!xml_text_node(node)) continue;
        const wchar_t *s = NULL;
        UINT size = 0;
        if (FAILED(IXmlReader_GetValue(xml,&s,&size)) || !s) return MD_MEDIA_INVALID;
        if (!utf8_append(out,cap,bytes,s,size)) return MD_MEDIA_LIMIT;
    }
    return MD_MEDIA_INVALID;
}

/* String items can have plain text or formatted runs. Phonetic hints are not
   part of the stored cell string. */
static MdMediaStatus read_rich_text(IXmlReader *xml,UINT depth,const wchar_t *ns,
                                    char *out,size_t cap,size_t *bytes)
{
    if (IXmlReader_IsEmptyElement(xml)) return MD_MEDIA_OK;
    bool rich = false;
    XmlNodeType node;
    while (IXmlReader_Read(xml,&node) == S_OK) {
        UINT at = 0;
        if (FAILED(IXmlReader_GetDepth(xml,&at))) break;
        if (node == XmlNodeType_EndElement && at == depth+1) return MD_MEDIA_OK;
        if (at == depth+1) {
            rich = node == XmlNodeType_Element && xml_name(xml,L"r",ns) && !IXmlReader_IsEmptyElement(xml);
        }
        if (node != XmlNodeType_Element || (at != depth+1 && !(rich && at == depth+2)) ||
            !xml_name(xml,L"t",ns)) continue;
        MdMediaStatus status = read_text_run(xml,at,out,cap,bytes);
        if (status != MD_MEDIA_OK) return status;
    }
    return MD_MEDIA_INVALID;
}

static bool escaped_unit(const char *text,size_t left,wchar_t *unit)
{
    if (left < 7 || memcmp(text,"_x",2) || text[6] != '_') return false;
    unsigned value = 0;
    for (size_t i=2;i<6;++i) {
        char ch = text[i];
        unsigned digit;
        if (ch >= '0' && ch <= '9') digit = (unsigned)(ch-'0');
        else if (ch >= 'A' && ch <= 'F') digit = (unsigned)(ch-'A')+10u;
        else if (ch >= 'a' && ch <= 'f') digit = (unsigned)(ch-'a')+10u;
        else return false;
        value = 16u*value+digit;
    }
    *unit = (wchar_t)value;
    return true;
}

static bool decode_xstring(char *text,size_t *bytes)
{
    size_t at = 0, written = 0;
    while (at < *bytes) {
        wchar_t units[2];
        if (!escaped_unit(text+at,*bytes-at,units)) {
            text[written++] = text[at++];
            continue;
        }
        at += 7;
        int count = 1;
        if (units[0] >= 0xd800u && units[0] <= 0xdbffu) {
            if (!escaped_unit(text+at,*bytes-at,units+1) || units[1] < 0xdc00u || units[1] > 0xdfffu)
                return false;
            at += 7;
            count = 2;
        }
        char encoded[4];
        int n = WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,units,count,encoded,
                                    (int)sizeof(encoded),NULL,NULL);
        if (n <= 0) return false;
        memcpy(text+written,encoded,(size_t)n);
        written += (size_t)n;
    }
    text[written] = '\0';
    *bytes = written;
    return true;
}

typedef struct {
    size_t offsets[MEDIA_SHARED_VALUES], count, used;
    char text[MEDIA_XML_BYTES+1u];
} SharedStrings;

static MdMediaStatus read_shared(IOpcPart *part,SharedStrings **out)
{
    IXmlReader *xml = NULL;
    const wchar_t *ns = NULL;
    if (!xml_for_part(part,strings_type,&xml)) return MD_MEDIA_INVALID;
    SharedStrings *strings = malloc(sizeof(*strings));
    MdMediaStatus status = strings ? MD_MEDIA_INVALID : MD_MEDIA_UNAVAILABLE;
    if (!strings || !xml_root(xml,L"sst",&ns)) goto done;
    strings->count = strings->used = 0;
    XmlNodeType node;
    HRESULT hr;
    status = MD_MEDIA_OK;
    while ((hr=IXmlReader_Read(xml,&node)) == S_OK) {
        UINT depth = 0;
        if (FAILED(IXmlReader_GetDepth(xml,&depth))) { status = MD_MEDIA_INVALID; break; }
        if (depth != 1 || node != XmlNodeType_Element || !xml_name(xml,L"si",ns)) continue;
        size_t start = strings->used, bytes = 0;
        if (strings->count == MEDIA_SHARED_VALUES || start >= sizeof(strings->text)) {
            status = MD_MEDIA_LIMIT;
            break;
        }
        strings->text[start] = '\0';
        status = read_rich_text(xml,depth,ns,strings->text+start,sizeof(strings->text)-start,&bytes);
        if (status != MD_MEDIA_OK) break;
        if (!decode_xstring(strings->text+start,&bytes)) { status = MD_MEDIA_INVALID; break; }
        /* A NUL in any item would otherwise truncate a referenced cell. */
        if (memchr(strings->text+start,'\0',bytes)) { status = MD_MEDIA_UNSUPPORTED; break; }
        strings->offsets[strings->count++] = start;
        strings->used += bytes+1;
    }
    if (FAILED(hr)) status = MD_MEDIA_INVALID;
done:
    IXmlReader_Release(xml);
    if (status == MD_MEDIA_OK) *out = strings;
    else free(strings);
    return status;
}

typedef struct { size_t row,column,offset,bytes; } MediaCell;

typedef struct {
    MediaCell *cells;
    size_t count,capacity,used;
    char values[MD_DOCUMENT_LIMIT+1];
} MediaGrid;

static bool unsigned_number(const wchar_t *text,size_t limit,size_t *value)
{
    if (!*text) return false;
    size_t result = 0;
    for (;*text;++text) {
        if (*text < L'0' || *text > L'9') return false;
        size_t digit = (size_t)(*text-L'0');
        if (digit > limit || result > (limit-digit)/10u) return false;
        result = 10u*result+digit;
    }
    *value = result;
    return true;
}

static bool cell_address(const wchar_t *text,size_t *row,size_t *column)
{
    size_t col = 0;
    while (*text >= L'A' && *text <= L'Z') {
        col = 26u*col+(size_t)(*text++-L'A')+1u;
        if (col > MEDIA_COLUMNS) return false;
    }
    if (!col || !unsigned_number(text,MEDIA_ROWS,row) || !*row) return false;
    *column = col;
    return true;
}

static bool csv_field_valid(const char *text,size_t count)
{
    for (size_t i=0;i<count;++i) {
        unsigned char ch = (unsigned char)text[i];
        if ((ch < 0x20u && ch != '\t' && ch != '\r' && ch != '\n') || ch == 0x7fu ||
            (ch == 0xc2u && i+1 < count && (unsigned char)text[i+1] < 0xa0u)) return false;
    }
    return true;
}

static MdMediaStatus store_cell(MediaGrid *grid,MdMediaDocument *out,size_t row,size_t column,
                                const char *value,size_t bytes)
{
    if (!bytes) return MD_MEDIA_OK;
    if (!csv_field_valid(value,bytes)) return MD_MEDIA_UNSUPPORTED;
    if (bytes > MD_DOCUMENT_LIMIT-grid->used) return MD_MEDIA_LIMIT;
    if (grid->count == grid->capacity) {
        size_t more = grid->capacity ? grid->capacity*2u : 32u;
        MediaCell *cells = realloc(grid->cells,more*sizeof(*cells));
        if (!cells) return MD_MEDIA_UNAVAILABLE;
        grid->cells = cells;
        grid->capacity = more;
    }
    if (!grid->count) {
        out->first_row = row;
        out->first_column = out->last_column = column;
    }
    out->last_row = row;
    if (column < out->first_column) out->first_column = column;
    if (column > out->last_column) out->last_column = column;
    grid->cells[grid->count++] = (MediaCell){row,column,grid->used,bytes};
    memcpy(grid->values+grid->used,value,bytes);
    grid->used += bytes;
    return MD_MEDIA_OK;
}

static MdMediaStatus read_cell(IXmlReader *xml,const wchar_t *ns,const SharedStrings *strings,
                                size_t row,size_t column,MediaGrid *grid,MdMediaDocument *out)
{
    wchar_t type[16];
    if (!xml_attribute(xml,L"t",L"",type,sizeof(type)/sizeof(*type))) return MD_MEDIA_INVALID;
    if (IXmlReader_IsEmptyElement(xml)) return MD_MEDIA_OK;
    bool inline_string = !wcscmp(type,L"inlineStr");
    char value[MD_DOCUMENT_LIMIT+1] = {0};
    size_t bytes = 0;
    bool found = false, complete = false;
    XmlNodeType node;
    while (IXmlReader_Read(xml,&node) == S_OK) {
        UINT depth = 0;
        if (FAILED(IXmlReader_GetDepth(xml,&depth))) return MD_MEDIA_INVALID;
        if (node == XmlNodeType_EndElement && depth == 4) { complete = true; break; }
        if (node != XmlNodeType_Element || depth != 4) continue;
        if (xml_name(xml,L"f",ns)) return MD_MEDIA_UNSUPPORTED;
        if (!xml_name(xml,inline_string ? L"is" : L"v",ns)) continue;
        if (found) return MD_MEDIA_INVALID;
        found = true;
        MdMediaStatus status = inline_string ? read_rich_text(xml,depth,ns,value,sizeof(value),&bytes) :
            read_text_run(xml,depth,value,sizeof(value),&bytes);
        if (status != MD_MEDIA_OK) return status;
    }
    if (!complete) return MD_MEDIA_INVALID;
    if (!found || !bytes) return MD_MEDIA_OK;
    const char *text = value;
    if (!wcscmp(type,L"s")) {
        if (!strings || !strings->count) return MD_MEDIA_INVALID;
        size_t index = 0, maximum = strings->count-1;
        for (size_t i=0;i<bytes;++i) {
            if (value[i] < '0' || value[i] > '9') return MD_MEDIA_INVALID;
            size_t digit = (size_t)(value[i]-'0');
            if (digit > maximum || index > (maximum-digit)/10u) return MD_MEDIA_INVALID;
            index = 10u*index+digit;
        }
        text = strings->text+strings->offsets[index];
        bytes = strlen(text);
    } else if (!wcscmp(type,L"b")) {
        if (strcmp(value,"1") && strcmp(value,"0")) return MD_MEDIA_INVALID;
        text = value[0] == '1' ? "TRUE" : "FALSE";
        bytes = strlen(text);
    } else if (inline_string || !wcscmp(type,L"str")) {
        if (!decode_xstring(value,&bytes)) return MD_MEDIA_INVALID;
    } else if (type[0] && wcscmp(type,L"n") && wcscmp(type,L"d") && wcscmp(type,L"e")) {
        return MD_MEDIA_UNSUPPORTED;
    }
    return store_cell(grid,out,row,column,text,bytes);
}

static MdMediaStatus read_grid(IXmlReader *xml,const SharedStrings *strings,MediaGrid *grid,
                                MdMediaDocument *out)
{
    const wchar_t *ns = NULL;
    if (!xml_root(xml,L"worksheet",&ns)) return MD_MEDIA_INVALID;
    size_t row = 0, column = 0;
    bool in_sheet_data = false, in_row = false;
    XmlNodeType node;
    HRESULT hr;
    while ((hr=IXmlReader_Read(xml,&node)) == S_OK) {
        UINT depth = 0;
        if (FAILED(IXmlReader_GetDepth(xml,&depth))) return MD_MEDIA_INVALID;
        if (depth == 1) {
            in_sheet_data = node == XmlNodeType_Element && xml_name(xml,L"sheetData",ns) &&
                !IXmlReader_IsEmptyElement(xml);
        }
        if (depth == 2 && in_sheet_data) {
            in_row = node == XmlNodeType_Element && xml_name(xml,L"row",ns);
            if (in_row) {
                wchar_t name[24];
                size_t next = row+1;
                if (!xml_attribute(xml,L"r",L"",name,sizeof(name)/sizeof(*name)) ||
                    (name[0] && !unsigned_number(name,MEDIA_ROWS,&next)) || next <= row || next > MEDIA_ROWS)
                    return MD_MEDIA_INVALID;
                row = next;
                column = 0;
                in_row = !IXmlReader_IsEmptyElement(xml);
            }
        }
        if (depth != 3 || !in_sheet_data || !in_row || node != XmlNodeType_Element || !xml_name(xml,L"c",ns))
            continue;
        wchar_t address[24];
        size_t r = row, c = column+1;
        if (!xml_attribute(xml,L"r",L"",address,sizeof(address)/sizeof(*address)) ||
            (address[0] && !cell_address(address,&r,&c)) || r != row || c <= column || c > MEDIA_COLUMNS)
            return MD_MEDIA_INVALID;
        column = c;
        MdMediaStatus status = read_cell(xml,ns,strings,row,column,grid,out);
        if (status != MD_MEDIA_OK) return status;
    }
    if (FAILED(hr)) return MD_MEDIA_INVALID;
    return grid->count ? MD_MEDIA_OK : MD_MEDIA_NO_TEXT;
}

static bool csv_append(MdMediaDocument *out,const char *text,size_t size)
{
    if (size > MD_DOCUMENT_LIMIT-out->bytes) return false;
    memcpy(out->text+out->bytes,text,size);
    out->bytes += size;
    return true;
}

static bool csv_append_field(MdMediaDocument *out,const char *p,size_t bytes)
{
    bool quote = bytes >= 3 && !memcmp(p,"\xef\xbb\xbf",3);
    for (size_t i=0;i<bytes && !quote;++i)
        quote = p[i] == '"' || p[i] == ',' || p[i] == '\r' || p[i] == '\n';
    if (!quote) return csv_append(out,p,bytes);
    if (!csv_append(out,"\"",1)) return false;
    size_t start = 0;
    for (size_t i=0;i<bytes;++i) {
        if (p[i] != '"') continue;
        if (!csv_append(out,p+start,i+1-start) || !csv_append(out,"\"",1)) return false;
        start = i+1;
    }
    return csv_append(out,p+start,bytes-start) && csv_append(out,"\"",1);
}

static MdMediaStatus grid_csv(const MediaGrid *grid,MdMediaDocument *out)
{
    size_t columns = out->last_column-out->first_column+1;
    size_t rows = out->last_row-out->first_row+1;
    if (columns > MEDIA_PROJECTION_COLUMNS || rows > MEDIA_PROJECTION_ROWS ||
        rows*columns > MEDIA_PROJECTION_CELLS) return MD_MEDIA_LIMIT;
    size_t i = 0;
    for (size_t r=out->first_row;r<=out->last_row;++r) {
        for (size_t c=out->first_column;c<=out->last_column;++c) {
            if (c != out->first_column && !csv_append(out,",",1)) return MD_MEDIA_LIMIT;
            if (i < grid->count && grid->cells[i].row == r && grid->cells[i].column == c) {
                const MediaCell *cell = &grid->cells[i++];
                if (!csv_append_field(out,grid->values+cell->offset,cell->bytes)) return MD_MEDIA_LIMIT;
            }
        }
        if (r != out->last_row && !csv_append(out,"\r\n",2)) return MD_MEDIA_LIMIT;
    }
    if (i != grid->count) return MD_MEDIA_INVALID;
    out->text[out->bytes] = '\0';
    return MD_MEDIA_OK;
}

static MdMediaStatus read_xlsx(const void *data,size_t bytes,const char *part,MdMediaDocument *out)
{
    MdMediaStatus status = zip_check(data,bytes);
    if (status != MD_MEDIA_OK) return status;
    HRESULT com = CoInitializeEx(NULL,COINIT_MULTITHREADED);
    if (FAILED(com) && com != RPC_E_CHANGED_MODE) return MD_MEDIA_UNAVAILABLE;
    IStream *snapshot = SHCreateMemStream(data,(UINT)bytes);
    IOpcFactory *factory = NULL;
    IOpcPackage *package = NULL;
    IOpcPartSet *parts = NULL;
    IOpcPart *book = NULL, *sheet = NULL, *shared = NULL;
    IOpcRelationshipSet *root = NULL, *relations = NULL;
    IXmlReader *xml = NULL;
    SharedStrings *strings = NULL;
    MediaGrid grid = {0};
    wchar_t sheet_id[256] = {0};
    status = MD_MEDIA_UNAVAILABLE;
    if (!snapshot || FAILED(CoCreateInstance(&CLSID_OpcFactory,NULL,CLSCTX_INPROC_SERVER,&IID_IOpcFactory,(void **)&factory)))
        goto done;
    status = MD_MEDIA_INVALID;
    if (FAILED(IOpcFactory_ReadPackageFromStream(factory,snapshot,OPC_READ_DEFAULT,&package)) ||
        FAILED(IOpcPackage_GetPartSet(package,&parts)) || FAILED(IOpcPackage_GetRelationshipSet(package,&root)) ||
        !find_part(parts,root,L"officeDocument",NULL,false,&book) ||
        !xml_for_part(book,workbook_type,&xml)) goto done;
    status = read_sheet(xml,part,out,sheet_id);
    IXmlReader_Release(xml);
    xml = NULL;
    if (status != MD_MEDIA_OK) goto done;
    status = MD_MEDIA_INVALID;
    if (FAILED(IOpcPart_GetRelationshipSet(book,&relations)) ||
        !find_part(parts,relations,L"worksheet",sheet_id,false,&sheet) ||
        !find_part(parts,relations,L"sharedStrings",NULL,true,&shared) ||
        !xml_for_part(sheet,worksheet_type,&xml)) goto done;
    if (shared) {
        status = read_shared(shared,&strings);
        if (status != MD_MEDIA_OK) goto done;
    }
    status = read_grid(xml,strings,&grid,out);
    if (status == MD_MEDIA_OK) status = grid_csv(&grid,out);
    if (status == MD_MEDIA_OK && !md_document_media_sha256(data,bytes,out->raw_sha256))
        status = MD_MEDIA_UNAVAILABLE;
done:
    free(grid.cells);
    free(strings);
    if (xml) IXmlReader_Release(xml);
    if (shared) IOpcPart_Release(shared);
    if (sheet) IOpcPart_Release(sheet);
    if (relations) IOpcRelationshipSet_Release(relations);
    if (book) IOpcPart_Release(book);
    if (root) IOpcRelationshipSet_Release(root);
    if (parts) IOpcPartSet_Release(parts);
    if (package) IOpcPackage_Release(package);
    if (factory) IOpcFactory_Release(factory);
    if (snapshot) IStream_Release(snapshot);
    if (SUCCEEDED(com)) CoUninitialize();
    return status;
}

#endif

bool md_document_media_sha256(const void *data,size_t bytes,char out[65])
{
    if (!out) return false;
    out[0] = '\0';
#ifdef _WIN32
    if (!data || (size_t)(ULONG)bytes != bytes) return false;
    BCRYPT_ALG_HANDLE algorithm = NULL;
    if (BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,NULL,0) < 0) return false;
    unsigned char hash[32];
    NTSTATUS status = BCryptHash(algorithm,NULL,0,(unsigned char *)data,(ULONG)bytes,hash,sizeof(hash));
    (void)BCryptCloseAlgorithmProvider(algorithm,0);
    if (status < 0) return false;
    const char hex[] = "0123456789abcdef";
    for (size_t i=0;i<sizeof(hash);++i) {
        out[2u*i] = hex[hash[i] >> 4];
        out[2u*i+1u] = hex[hash[i] & 15u];
    }
    out[64] = '\0';
    return true;
#else
    return md_artifact_sha256(data,bytes,out);
#endif
}

MdMediaStatus md_document_media_extract(const char *label,const void *data,size_t bytes,
                                        const char *part,MdMediaDocument *out)
{
    return md_document_media_read(label,data,bytes,part,NULL,out);
}

static bool workbook_unsupported(const char *label)
{
    return label_suffix(label,".xls") || label_suffix(label,".xlsm") || label_suffix(label,".xlsb");
}

static MdArtifactFormat attachment_media_format(const char *label)
{
    if (label_suffix(label,".png")) return MD_ARTIFACT_PNG;
    if (label_suffix(label,".jpg") || label_suffix(label,".jpeg")) return MD_ARTIFACT_JPEG;
    if (label_suffix(label,".wasm")) return MD_ARTIFACT_WASM;
    return MD_ARTIFACT_TEXT;
}

bool md_document_media_plain_text(const char *label)
{
    return label && !label_suffix(label,".pdf") && !label_suffix(label,".xlsx") &&
           !label_suffix(label,".bin") && !workbook_unsupported(label) &&
           attachment_media_format(label)==MD_ARTIFACT_TEXT;
}

MdDocumentProjection md_document_media_projection(const MdMediaDocument *m)
{
    MdDocumentPageStatus status=MD_DOCUMENT_PAGE_READABLE;
    if (m->kind==MD_MEDIA_PDF) {
        switch (m->page_status) {
        case MD_MEDIA_OK: break;
        case MD_MEDIA_NO_TEXT: status=MD_DOCUMENT_PAGE_NO_TEXT; break;
        case MD_MEDIA_LIMIT: status=MD_DOCUMENT_PAGE_LIMIT; break;
        case MD_MEDIA_ENCRYPTED: status=MD_DOCUMENT_PAGE_ENCRYPTED; break;
        default: status=m->page_count ? MD_DOCUMENT_PAGE_FAILED : MD_DOCUMENT_PAGE_INVALID; break;
        }
    }
    return (MdDocumentProjection){.part=m->part[0] ? m->part : NULL,.sha256=m->raw_sha256,
        .first_row=m->first_row,.first_column=m->first_column,.last_row=m->last_row,
        .last_column=m->last_column,.page_number=m->page_number,.ocr=m->ocr,
        .page_count=m->page_count,.page_status=status};
}

MdMediaStatus md_document_media_read_parts(const char *label,const void *data,size_t bytes,
                                          const char *part,const char *ocr_assets,
                                          MdMediaDocument *out,size_t capacity,size_t *count,char *pdf_text)
{
    if (!out || !count || capacity > MD_MEDIA_PART_LIMIT) return MD_MEDIA_INVALID;
    *count = 0;
    if (!capacity) return MD_MEDIA_WORK_LIMIT;
    if (label && label_suffix(label,".pdf")) {
        if (!data || !bytes) return MD_MEDIA_INVALID;
        bool pdf_header=bytes>=5u && !memcmp(data,"%PDF-",5);
        if (part && strcmp(part,"all")) {
            if (!pdf_header) return MD_MEDIA_INVALID;
            MdMediaStatus status=md_document_raster_read(data,bytes,part,false,ocr_assets,out,pdf_text);
            if (status==MD_MEDIA_OK) *count=1;
            return status;
        }
        if (bytes > MD_MEDIA_PDF_INPUT_LIMIT) return MD_MEDIA_LIMIT;
        MdMediaStatus status=!pdf_header ? MD_MEDIA_INVALID :
            md_document_raster_read_pages(data,bytes,ocr_assets,out,capacity,count,pdf_text);
        if (status!=MD_MEDIA_INVALID && status!=MD_MEDIA_ENCRYPTED && status!=MD_MEDIA_LIMIT) return status;
        *out=(MdMediaDocument){.kind=MD_MEDIA_PDF,.page_status=status};
        if (!md_artifact_sha256(data,bytes,out->raw_sha256)) return MD_MEDIA_UNAVAILABLE;
        *count=1;
        return MD_MEDIA_OK;
    }
    MdMediaStatus status=md_document_media_read(label,data,bytes,part,ocr_assets,out);
    if (status == MD_MEDIA_OK) *count=1;
    return status;
}

MdMediaStatus md_document_media_read(const char *label,const void *data,size_t bytes,const char *part,
                                     const char *ocr_assets,MdMediaDocument *out)
{
    if (!out) return MD_MEDIA_INVALID;
    *out = (MdMediaDocument){0};
    if (!label || !*label || !data || !bytes) return MD_MEDIA_INVALID;
    if (bytes > MD_MEDIA_INPUT_LIMIT) return MD_MEDIA_LIMIT;
    if (part && (!*part || strlen(part) > MD_DOCUMENT_LABEL_LIMIT || !md_utf8_valid(part,strlen(part))))
        return MD_MEDIA_INVALID;
    if (label_suffix(label,".pdf")) {
        out->kind = MD_MEDIA_PDF;
        if (bytes < 5 || memcmp(data,"%PDF-",5)) return MD_MEDIA_INVALID;
        MdMediaStatus status = md_document_raster_read(data,bytes,part,false,ocr_assets,out,NULL);
        if (status != MD_MEDIA_OK) *out = (MdMediaDocument){.kind=MD_MEDIA_PDF};
        return status;
    }
    if (label_suffix(label,".xlsx")) {
        out->kind = MD_MEDIA_XLSX;
#ifdef _WIN32
        MdMediaStatus status = read_xlsx(data,bytes,part,out);
        if (status != MD_MEDIA_OK) *out = (MdMediaDocument){.kind=MD_MEDIA_XLSX};
        return status;
#else
        return MD_MEDIA_UNAVAILABLE;
#endif
    }
    if (workbook_unsupported(label)) return MD_MEDIA_UNSUPPORTED;
    MdArtifactFormat format=attachment_media_format(label);
    if (ocr_assets && (format == MD_ARTIFACT_PNG || format == MD_ARTIFACT_JPEG)) {
        /* Check just the type signature here; the bounded decoder checks the full stream. */
        if (part || bytes < 8u || !md_artifact_valid(format,data,8u)) return MD_MEDIA_INVALID;
        out->kind = MD_MEDIA_IMAGE_OCR;
        return md_document_raster_read(data,bytes,NULL,true,ocr_assets,out,NULL);
    }
    if (format != MD_ARTIFACT_TEXT) {
        if (part || bytes > (MD_DOCUMENT_LIMIT-168u)/4u*3u) return MD_MEDIA_LIMIT;
        char encoded[MD_ARTIFACT_ENCODED_CAP], digest[65];
        if (!md_artifact_valid(format,data,bytes) || !md_artifact_encode(data,bytes,encoded) ||
            !md_artifact_sha256(data,bytes,digest)) return MD_MEDIA_INVALID;
        int n = snprintf(out->text,sizeof out->text,
                         "{\"形式\":\"%s\",\"バイト数\":%zu,\"SHA256\":\"%s\",\"Base64\":\"%s\"}",
                         md_artifact_name(format),bytes,digest,encoded);
        if (n < 1 || (size_t)n >= sizeof out->text) return MD_MEDIA_LIMIT;
        out->bytes = (size_t)n;
        return MD_MEDIA_OK;
    }
    if (part) return MD_MEDIA_INVALID;
    if (bytes > MD_DOCUMENT_LIMIT) return MD_MEDIA_LIMIT;
    if (memchr(data,'\0',bytes) || !md_utf8_valid(data,bytes)) return MD_MEDIA_INVALID;
    memcpy(out->text,data,bytes);
    out->bytes = bytes;
    return MD_MEDIA_OK;
}
