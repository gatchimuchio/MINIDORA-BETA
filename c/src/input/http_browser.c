#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "http_browser.h"
#include "../common/json.h"
#include "../core/document.h"
#include "../internal.h"
#include "document_media.h"
#include "voice.h"

#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
typedef SOCKET HttpSocket;
#define HTTP_INVALID_SOCKET INVALID_SOCKET
static void http_close(HttpSocket socket) { (void)closesocket(socket); }
static bool http_interrupted(void) { return WSAGetLastError()==WSAEINTR; }
#else
#include <errno.h>
#include <dirent.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <utime.h>
#include <unistd.h>
typedef int HttpSocket;
#define HTTP_INVALID_SOCKET (-1)
static void http_close(HttpSocket socket) { (void)close(socket); }
static bool http_interrupted(void) { return errno==EINTR; }
#endif

enum { HTTP_HEADER_LIMIT=8192, HTTP_TOKEN_LIMIT=256, HTTP_BODY_LIMIT=MD_RECORD_LIMIT,
       HTTP_WAVE_BODY_LIMIT=4*MD_ASR_WAVE_LIMIT+MD_RECORD_LIMIT,
       HTTP_ATTACHMENT_BODY_LIMIT=4*1024*1024,
       HTTP_RESPONSE_CAP=512*1024, HTTP_BROWSER_PAGE_CAP=16384, HTTP_HISTORY_PAGE=20,
       HTTP_PREVIEW_VISITOR_LIMIT=16, HTTP_PREVIEW_INPUT_LIMIT=4096,
       HTTP_PREVIEW_STATE_LIMIT=1024*1024, HTTP_PREVIEW_IDLE_SECONDS=1800,
       HTTP_ATTACHMENT_COUNT=8, HTTP_ATTACHMENT_TOTAL_LIMIT=2*1024*1024,
       HTTP_SESSION_ID_LIMIT=64, HTTP_CASE_PREVIEW_CHARS=256 };

typedef struct {
    char *data;
    size_t size,capacity;
    bool ok;
} HttpWriter;

typedef struct {
    char method[8],path[64],host[256],origin[320],token[HTTP_TOKEN_LIMIT+1],authorization[HTTP_TOKEN_LIMIT+8],content_type[64],accept[64],cookie[1024],forwarded_host[256],forwarded_proto[16];
    size_t content_length;
    bool has_length,has_host,has_origin,has_token,has_authorization,has_content_type,has_accept,has_cookie,has_forwarded_host,has_forwarded_proto;
} HttpRequest;

typedef struct { HttpWriter *writer; MdSession *session; bool first; } HistoryWriter;

static void writer_bytes(HttpWriter *writer,const char *text,size_t size)
{
    if (!writer->ok) return;
    if (size>=writer->capacity-writer->size) { writer->ok=false; return; }
    memcpy(writer->data+writer->size,text,size);
    writer->size+=size;
    writer->data[writer->size]='\0';
}

static void writer_text(HttpWriter *writer,const char *text)
{
    if (text) writer_bytes(writer,text,strlen(text));
}

static void writer_json(HttpWriter *writer,const char *text)
{
    if (!text) { writer_text(writer,"null"); return; }
    writer_text(writer,"\"");
    for (const unsigned char *p=(const unsigned char *)text;*p && writer->ok;++p) {
        char escape[7];
        switch (*p) {
        case '"': writer_text(writer,"\\\""); break;
        case '\\': writer_text(writer,"\\\\"); break;
        case '\b': writer_text(writer,"\\b"); break;
        case '\f': writer_text(writer,"\\f"); break;
        case '\n': writer_text(writer,"\\n"); break;
        case '\r': writer_text(writer,"\\r"); break;
        case '\t': writer_text(writer,"\\t"); break;
        default:
            if (*p<0x20u) {
                int n=snprintf(escape,sizeof escape,"\\u%04x",(unsigned)*p);
                if (n!=6) { writer->ok=false; break; }
                writer_bytes(writer,escape,6);
            } else writer_bytes(writer,(const char *)p,1);
            break;
        }
    }
    writer_text(writer,"\"");
}

static bool equal_ascii(const char *left,size_t size,const char *right)
{
    if (strlen(right)!=size) return false;
    for (size_t i=0;i<size;++i)
        if (tolower((unsigned char)left[i])!=tolower((unsigned char)right[i])) return false;
    return true;
}

static char *find_bytes(char *data,size_t size,const char *needle,size_t needle_size)
{
    if (needle_size>size) return NULL;
    for (size_t i=0;i<=size-needle_size;++i)
        if (!memcmp(data+i,needle,needle_size)) return data+i;
    return NULL;
}

static bool decimal_size(const char *text,size_t size,size_t limit,size_t *out)
{
    if (!size) return false;
    size_t value=0;
    for (size_t i=0;i<size;++i) {
        if (text[i]<'0' || text[i]>'9') return false;
        size_t digit=(size_t)(text[i]-'0');
        if (value>(limit-digit)/10u) return false;
        value=value*10u+digit;
    }
    *out=value;
    return true;
}

static bool copy_header(char *destination,size_t capacity,const char *value,size_t size)
{
    while (size && (*value==' ' || *value=='\t')) { ++value; --size; }
    while (size && (value[size-1u]==' ' || value[size-1u]=='\t')) --size;
    if (!size || size>=capacity) return false;
    memcpy(destination,value,size);
    destination[size]='\0';
    return true;
}

static bool parse_content_length(const char *data,size_t header_bytes,size_t body_limit,
                                 size_t *length,bool *present,bool *oversized)
{
    char *line_end=find_bytes((char *)data,header_bytes,"\r\n",2);
    if (!line_end) return false;
    size_t offset=(size_t)(line_end-data)+2u;
    size_t stop=header_bytes>=2u ? header_bytes-2u : 0u;
    *present=false;
    *oversized=false;
    while (offset<stop) {
        char *end=find_bytes((char *)data+offset,stop-offset,"\r\n",2);
        if (!end) return false;
        size_t line_size=(size_t)(end-(data+offset));
        if (!line_size) break;
        char *colon=memchr(data+offset,':',line_size);
        if (!colon) return false;
        size_t name_size=(size_t)(colon-(data+offset));
        if (equal_ascii(data+offset,name_size,"transfer-encoding")) return false;
        if (equal_ascii(data+offset,name_size,"content-length")) {
            if (*present || !decimal_size(colon+1u,line_size-name_size-1u,(size_t)-1,length)) return false;
            if (*length>body_limit) { *oversized=true; return false; }
            *present=true;
        }
        offset+=line_size+2u;
    }
    return true;
}

static bool wave_request_line(const char *data,size_t header_bytes)
{
    char *line_end=find_bytes((char *)data,header_bytes,"\r\n",2);
    if (!line_end) return false;
    char *first=memchr(data,' ',(size_t)(line_end-data));
    char *second=first?memchr(first+1u,' ',(size_t)(line_end-first-1u)):NULL;
    static const char path[]="/v1/execute/wave/stream";
    return first && (size_t)(first-data)==4u && !memcmp(data,"POST",4u) && second &&
           (size_t)(second-first-1u)==sizeof path-1u &&
           !memcmp(first+1u,path,sizeof path-1u);
}

static bool attachment_request_line(const char *data,size_t header_bytes)
{
    char *line_end=find_bytes((char *)data,header_bytes,"\r\n",2);
    if (!line_end) return false;
    char *first=memchr(data,' ',(size_t)(line_end-data));
    char *second=first?memchr(first+1u,' ',(size_t)(line_end-first-1u)):NULL;
    static const char modern[]="/api/turn";
    size_t path_size=second&&first?(size_t)(second-first-1u):0;
    return first && (size_t)(first-data)==4u && !memcmp(data,"POST",4u) && second &&
           path_size==sizeof modern-1u && !memcmp(first+1u,modern,sizeof modern-1u);
}

static bool read_http_request(HttpSocket client,char **request,size_t *used,
                              size_t *header_end,size_t *body_size,bool *oversized)
{
    char header[HTTP_HEADER_LIMIT];
    *request=NULL;
    *used=0;
    *oversized=false;
    char *separator=NULL;
    while (!separator) {
        if (*used>=HTTP_HEADER_LIMIT) return false;
#ifdef _WIN32
        int count=recv(client,header+(int)*used,(int)(HTTP_HEADER_LIMIT-*used),0);
#else
        ssize_t count=recv(client,header+*used,HTTP_HEADER_LIMIT-*used,0);
#endif
        if (count<=0) return false;
        *used+=(size_t)count;
        separator=find_bytes(header,*used,"\r\n\r\n",4);
    }
    *header_end=(size_t)(separator-header)+4u;
    if (*header_end>HTTP_HEADER_LIMIT) return false;
    size_t content_length=0;
    bool has_length=false;
    size_t body_limit=wave_request_line(header,*header_end)?HTTP_WAVE_BODY_LIMIT:
                      attachment_request_line(header,*header_end)?HTTP_ATTACHMENT_BODY_LIMIT:HTTP_BODY_LIMIT;
    if (!parse_content_length(header,*header_end-2u,body_limit,&content_length,&has_length,oversized)) return false;
    *body_size=has_length?content_length:0;
    if (*header_end>SIZE_MAX-*body_size-1u) return false;
    size_t target=*header_end+*body_size;
    if (*used>target) return false;
    char *data=malloc(target+1u);
    if (!data) return false;
    memcpy(data,header,*used);
    while (*used<target) {
#ifdef _WIN32
        int count=recv(client,data+(int)*used,(int)(target-*used),0);
#else
        ssize_t count=recv(client,data+*used,target-*used,0);
#endif
        if (count<=0) { free(data); return false; }
        *used+=(size_t)count;
    }
    data[*used]='\0';
    *request=data;
    return *used==target;
}

static bool parse_request(char *data,size_t header_end,size_t body_size,HttpRequest *request)
{
    memset(request,0,sizeof *request);
    char *line_end=find_bytes(data,header_end,"\r\n",2);
    if (!line_end) return false;
    char *first=memchr(data,' ',(size_t)(line_end-data));
    if (!first) return false;
    char *second=memchr(first+1u,' ',(size_t)(line_end-first-1u));
    if (!second || memchr(second+1u,' ',(size_t)(line_end-second-1u))) return false;
    if (!copy_header(request->method,sizeof request->method,data,(size_t)(first-data)) ||
        !copy_header(request->path,sizeof request->path,first+1u,(size_t)(second-first-1u)) ||
        !equal_ascii(second+1u,(size_t)(line_end-second-1u),"HTTP/1.1")) return false;
    char *cursor=line_end+2u;
    char *stop=data+header_end-2u;
    while (cursor<stop) {
        char *end=find_bytes(cursor,(size_t)(stop-cursor),"\r\n",2);
        if (!end) return false;
        size_t line_size=(size_t)(end-cursor);
        if (!line_size) break;
        if (*cursor==' ' || *cursor=='\t') return false;
        char *colon=memchr(cursor,':',line_size);
        if (!colon) return false;
        size_t name_size=(size_t)(colon-cursor);
        const char *value=colon+1u;
        size_t value_size=line_size-name_size-1u;
        if (equal_ascii(cursor,name_size,"host")) {
            if (request->has_host || !copy_header(request->host,sizeof request->host,value,value_size)) return false;
            request->has_host=true;
        } else if (equal_ascii(cursor,name_size,"origin")) {
            if (request->has_origin || !copy_header(request->origin,sizeof request->origin,value,value_size)) return false;
            request->has_origin=true;
        } else if (equal_ascii(cursor,name_size,"x-minidora-token")) {
            if (request->has_token || !copy_header(request->token,sizeof request->token,value,value_size)) return false;
            request->has_token=true;
        } else if (equal_ascii(cursor,name_size,"authorization")) {
            if (request->has_authorization || !copy_header(request->authorization,sizeof request->authorization,value,value_size)) return false;
            request->has_authorization=true;
        } else if (equal_ascii(cursor,name_size,"content-type")) {
            if (request->has_content_type || !copy_header(request->content_type,sizeof request->content_type,value,value_size)) return false;
            request->has_content_type=true;
        } else if (equal_ascii(cursor,name_size,"accept")) {
            if (request->has_accept || !copy_header(request->accept,sizeof request->accept,value,value_size)) return false;
            request->has_accept=true;
        } else if (equal_ascii(cursor,name_size,"cookie")) {
            if (request->has_cookie || !copy_header(request->cookie,sizeof request->cookie,value,value_size)) return false;
            request->has_cookie=true;
        } else if (equal_ascii(cursor,name_size,"x-forwarded-host")) {
            if (request->has_forwarded_host || !copy_header(request->forwarded_host,sizeof request->forwarded_host,value,value_size)) return false;
            request->has_forwarded_host=true;
        } else if (equal_ascii(cursor,name_size,"x-forwarded-proto")) {
            if (request->has_forwarded_proto || !copy_header(request->forwarded_proto,sizeof request->forwarded_proto,value,value_size)) return false;
            request->has_forwarded_proto=true;
        } else if (equal_ascii(cursor,name_size,"expect")) return false;
        cursor=end+2u;
    }
    request->content_length=body_size;
    return request->has_host;
}

static bool send_all(HttpSocket socket,const char *data,size_t size)
{
    size_t sent=0;
    while (sent<size) {
#ifdef _WIN32
        int amount=send(socket,data+(int)sent,(int)(size-sent),0);
#else
        #ifdef MSG_NOSIGNAL
        ssize_t amount=send(socket,data+sent,size-sent,MSG_NOSIGNAL);
        #else
        ssize_t amount=send(socket,data+sent,size-sent,0);
        #endif
#endif
        if (amount<=0) return false;
        sent+=(size_t)amount;
    }
    return true;
}

static bool send_response_extra(HttpSocket socket,unsigned status,const char *reason,
                                const char *content_type,const char *body,size_t body_size,
                                const char *token,const char *set_cookie)
{
    char header[1600];
    int count=snprintf(header,sizeof header,
        "HTTP/1.1 %u %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
        "Connection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
        "X-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\n"
        "Permissions-Policy: camera=(), microphone=(self), geolocation=()\r\n"
        "Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; media-src blob:; "
        "script-src 'self' 'nonce-%s'; connect-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'\r\n"
        "%s%s%s\r\n",
        status,reason,content_type,body_size,token,
        set_cookie?"Set-Cookie: ":"",set_cookie?set_cookie:"",set_cookie?"\r\n":"");
    return count>0 && (size_t)count<sizeof header && send_all(socket,header,(size_t)count) &&
           send_all(socket,body,body_size);
}

static bool send_response(HttpSocket socket,unsigned status,const char *reason,
                          const char *content_type,const char *body,size_t body_size,
                          const char *token)
{
    return send_response_extra(socket,status,reason,content_type,body,body_size,token,NULL);
}

static bool send_error(HttpSocket socket,unsigned status,const char *reason,const char *message,
                       const char *token)
{
    char body[512];
    HttpWriter writer={body,0,sizeof body,true};
    const char *code=status==400u?"BAD_REQUEST":status==403u?"FORBIDDEN":status==429u?"RESOURCE_LIMIT":
        status==503u?"SERVICE_UNAVAILABLE":
        status==404u?"NOT_FOUND":status==409u?"CONFLICT":
        status==413u?"CONTENT_TOO_LARGE":status==415u?"UNSUPPORTED_MEDIA_TYPE":
        status==422u?"UNSUPPORTED_REQUEST":"INTERNAL_ERROR";
    writer_text(&writer,"{\"status\":1,\"code\":");
    writer_json(&writer,code);
    writer_text(&writer,",\"text\":");
    writer_json(&writer,message);
    writer_text(&writer,"}");
    return writer.ok && send_response(socket,status,reason,"application/json; charset=utf-8",
                                      body,writer.size,token);
}

static bool request_token(const HttpRequest *request,const char *token,const char *origin,
                          bool require_origin)
{
    size_t token_size=strlen(token);
    unsigned header_difference=0,bearer_difference=0;
    for (size_t i=0;i<HTTP_TOKEN_LIMIT;++i) {
        unsigned char expected=i<token_size?(unsigned char)token[i]:0;
        unsigned char supplied_header=i<token_size?(unsigned char)request->token[i]:0;
        unsigned char supplied_bearer=i<token_size?(unsigned char)request->authorization[i+7u]:0;
        header_difference|=(unsigned)(expected^supplied_header);
        bearer_difference|=(unsigned)(expected^supplied_bearer);
    }
    bool header=request->has_token && strlen(request->token)==token_size && !header_difference;
    bool bearer=request->has_authorization && strlen(request->authorization)==token_size+7u &&
        equal_ascii(request->authorization,7,"Bearer ") && !bearer_difference;
    bool authenticated=request->has_token && request->has_authorization ? header && bearer : header || bearer;
    return authenticated && (request->has_origin ? !strcmp(request->origin,origin) : !require_origin);
}

static bool required_id(const MdJson *json,int root,const char *key,const char **out)
{
    int node=md_json_get(json,root,key);
    if (node<0 || json->nodes[node].kind!=MD_JSON_STRING ||
        !json->nodes[node].text_len || memchr(json->nodes[node].text,'\0',json->nodes[node].text_len)) return false;
    *out=json->nodes[node].text;
    return true;
}

static bool positive_version(const MdJson *json,int root,unsigned *version)
{
    int node=md_json_get(json,root,"version");
    if (node<0 || json->nodes[node].kind!=MD_JSON_NUMBER) return false;
    const char *text=json->nodes[node].text;
    size_t size=json->nodes[node].text_len;
    size_t value=0;
    if (!size) return false;
    for (size_t i=0;i<size;++i) {
        if (text[i]<'0' || text[i]>'9') return false;
        size_t digit=(size_t)(text[i]-'0');
        if (value>(2147483647u-digit)/10u) return false;
        value=value*10u+digit;
    }
    if (!value) return false;
    *version=(unsigned)value;
    return true;
}

static bool positive_integer(const MdJson *json,int root,const char *key,unsigned *value)
{
    int node=md_json_get(json,root,key);
    if (node<0 || json->nodes[node].kind!=MD_JSON_NUMBER) return false;
    const char *text=json->nodes[node].text;
    size_t size=json->nodes[node].text_len,number=0;
    if (!size) return false;
    for (size_t i=0;i<size;++i) {
        if (text[i]<'0' || text[i]>'9') return false;
        size_t digit=(size_t)(text[i]-'0');
        if (number>(UINT_MAX-digit)/10u) return false;
        number=number*10u+digit;
    }
    if (!number) return false;
    *value=(unsigned)number;
    return true;
}

static bool empty_array(const MdJson *json,int node)
{
    return node>=0 && json->nodes[node].kind==MD_JSON_ARRAY && json->nodes[node].child<0;
}

static bool null_or_missing(const MdJson *json,int node)
{
    return node<0 || json->nodes[node].kind==MD_JSON_NULL;
}

static bool envelope_keys(const MdJson *json,int object,const char *const *keys,size_t count)
{
    if (object<0 || json->nodes[object].kind!=MD_JSON_OBJECT) return false;
    for (int node=json->nodes[object].child;node>=0;node=json->nodes[node].next) {
        bool found=false;
        for (size_t i=0;i<count;++i) {
            size_t n=strlen(keys[i]);
            if (json->nodes[node].key_len==n && !memcmp(json->nodes[node].key,keys[i],n)) {
                found=true;
                break;
            }
        }
        if (!found) return false;
    }
    return true;
}

static bool default_permissions(const MdJson *json,int node)
{
    static const char *const keys[]={"read_hosts","write_paths","wasm_execution"};
    if (!envelope_keys(json,node,keys,sizeof keys/sizeof keys[0])) return false;
    int hosts=md_json_get(json,node,"read_hosts"),paths=md_json_get(json,node,"write_paths");
    int wasm=md_json_get(json,node,"wasm_execution");
    return empty_array(json,hosts) && empty_array(json,paths) &&
           (wasm<0 || json->nodes[wasm].kind==MD_JSON_FALSE);
}

static bool default_budget(const MdJson *json,int node)
{
    static const char *const keys[]={"max_input_bytes","max_evidence_bytes","max_actions","deadline_ms"};
    if (!envelope_keys(json,node,keys,sizeof keys/sizeof keys[0])) return false;
    int input=md_json_get(json,node,"max_input_bytes"),evidence=md_json_get(json,node,"max_evidence_bytes");
    int actions=md_json_get(json,node,"max_actions"),deadline=md_json_get(json,node,"deadline_ms");
    return input>=0 && json->nodes[input].kind==MD_JSON_NUMBER && !strcmp(json->nodes[input].text,"256000") &&
           evidence>=0 && json->nodes[evidence].kind==MD_JSON_NUMBER && !strcmp(json->nodes[evidence].text,"2000000") &&
           actions>=0 && json->nodes[actions].kind==MD_JSON_NUMBER && !strcmp(json->nodes[actions].text,"32") &&
           deadline>=0 && json->nodes[deadline].kind==MD_JSON_NUMBER && !strcmp(json->nodes[deadline].text,"30000");
}

typedef struct {
    MdJsonStorage parsed;
    MdJsonNode *nodes;
    char *arena;
} HttpJsonDoc;

static void http_json_close(HttpJsonDoc *doc);

static bool http_json_open(HttpJsonDoc *doc,const char *data,size_t bytes)
{
    memset(doc,0,sizeof *doc);
    if (!data || !bytes || bytes>HTTP_ATTACHMENT_BODY_LIMIT ||
        bytes>SIZE_MAX-(MD_JSON_NODES*2u+1u)) return false;
    size_t arena_bytes=bytes+MD_JSON_NODES*2u+1u;
    doc->nodes=calloc(MD_JSON_NODES,sizeof *doc->nodes);
    doc->arena=malloc(arena_bytes);
    if (!doc->nodes || !doc->arena) { http_json_close(doc); return false; }
    doc->parsed=(MdJsonStorage){.nodes=doc->nodes,.arena=doc->arena,
        .node_cap=MD_JSON_NODES,.arena_cap=arena_bytes,.byte_cap=bytes,
        .object_member_limit=32u,.depth_limit=16u};
    if (md_json_parse_document_into(&doc->parsed,data,bytes,NULL)==MD_JSON_PARSE_OK) return true;
    http_json_close(doc);
    return false;
}

static void http_json_close(HttpJsonDoc *doc)
{
    if (!doc) return;
    free(doc->nodes);free(doc->arena);*doc=(HttpJsonDoc){0};
}

static int http_json_get(const HttpJsonDoc *json,int object,const char *key)
{
    if (!json || object<0 || (size_t)object>=json->parsed.count ||
        json->nodes[object].kind!=MD_JSON_OBJECT || !key) return -1;
    size_t length=strlen(key);
    for (int node=json->nodes[object].child;node>=0;node=json->nodes[node].next)
        if (json->nodes[node].key_len==length && json->nodes[node].key &&
            !memcmp(json->nodes[node].key,key,length)) return node;
    return -1;
}

static bool http_json_keys(const HttpJsonDoc *json,int object,const char *const *keys,size_t key_count)
{
    if (!json || object<0 || (size_t)object>=json->parsed.count ||
        json->nodes[object].kind!=MD_JSON_OBJECT) return false;
    size_t count=0;
    for (int node=json->nodes[object].child;node>=0;node=json->nodes[node].next) {
        bool found=false;
        for (size_t i=0;i<key_count;++i) {
            size_t n=strlen(keys[i]);
            if (json->nodes[node].key_len==n && json->nodes[node].key &&
                !memcmp(json->nodes[node].key,keys[i],n)) { found=true;break; }
        }
        if (!found) return false;
        ++count;
    }
    return count<=key_count;
}

static bool http_json_string(const HttpJsonDoc *json,int object,const char *key,
                             const char **text,size_t *bytes)
{
    int node=http_json_get(json,object,key);
    if (node<0 || json->nodes[node].kind!=MD_JSON_STRING) return false;
    *text=json->nodes[node].text;*bytes=json->nodes[node].text_len;
    return *text!=NULL;
}

static bool http_json_positive_version(const HttpJsonDoc *json,int object,unsigned *version)
{
    int node=http_json_get(json,object,"version");
    if (node<0 || json->nodes[node].kind!=MD_JSON_NUMBER) return false;
    const char *text=json->nodes[node].text;
    size_t size=json->nodes[node].text_len,value=0;
    if (!size) return false;
    for (size_t i=0;i<size;++i) {
        if (text[i]<'0' || text[i]>'9') return false;
        size_t digit=(size_t)(text[i]-'0');
        if (value>(2147483647u-digit)/10u) return false;
        value=value*10u+digit;
    }
    if (!value) return false;
    *version=(unsigned)value;
    return true;
}

typedef struct {
    char label[MD_DOCUMENT_LABEL_LIMIT+1];
    const void *raw;
    size_t raw_bytes,media_count;
    void *owned_raw;
    bool plain_text,pdf;
    MdMediaDocument *media;
    char *pdf_text;
    MdBinaryOutput pdf_bundle;
} BrowserAttachment;

static bool http_label_suffix(const char *label,const char *suffix)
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

static void browser_attachments_release(BrowserAttachment attachments[HTTP_ATTACHMENT_COUNT],size_t count)
{
    for (size_t i=0;i<count;++i) {
        free(attachments[i].owned_raw);
        free(attachments[i].media);
        free(attachments[i].pdf_text);
        free(attachments[i].pdf_bundle.data);
    }
}

static MdMediaStatus prepare_browser_attachments(const HttpJsonDoc *json,int node,const char *ocr_assets,
                                                 BrowserAttachment out[HTTP_ATTACHMENT_COUNT],size_t *count)
{
    *count=0;
    if (node<0) return MD_MEDIA_OK;
    if (json->nodes[node].kind!=MD_JSON_ARRAY) return MD_MEDIA_INVALID;
    size_t total=0;
    for (int child=json->nodes[node].child;child>=0;child=json->nodes[child].next) {
        if (*count==HTTP_ATTACHMENT_COUNT) return MD_MEDIA_WORK_LIMIT;
        BrowserAttachment *attachment=&out[*count];
        ++*count;
        static const char *const keys[]={"name","text","binary_base64","data_base64"};
        if (!http_json_keys(json,child,keys,sizeof keys/sizeof keys[0])) return MD_MEDIA_INVALID;
        const char *name=NULL,*text=NULL,*encoded=NULL;
        size_t name_bytes=0,text_bytes=0,encoded_bytes=0;
        int text_node=http_json_get(json,child,"text");
        int binary_node=http_json_get(json,child,"binary_base64");
        int data_node=http_json_get(json,child,"data_base64");
        bool has_text=text_node>=0,has_binary=binary_node>=0,has_data=data_node>=0;
        if ((has_text&&json->nodes[text_node].kind!=MD_JSON_STRING) ||
            (has_binary&&json->nodes[binary_node].kind!=MD_JSON_STRING) ||
            (has_data&&json->nodes[data_node].kind!=MD_JSON_STRING)) return MD_MEDIA_INVALID;
        if (has_text) {text=json->nodes[text_node].text;text_bytes=json->nodes[text_node].text_len;}
        if (has_binary) {encoded=json->nodes[binary_node].text;encoded_bytes=json->nodes[binary_node].text_len;}
        if (has_data) {encoded=json->nodes[data_node].text;encoded_bytes=json->nodes[data_node].text_len;}
        if (!http_json_string(json,child,"name",&name,&name_bytes) ||
            !name_bytes || name_bytes>MD_DOCUMENT_LABEL_LIMIT || !md_utf8_valid(name,name_bytes) ||
            memchr(name,0,name_bytes) || memchr(name,'/',name_bytes) || memchr(name,'\\',name_bytes) ||
            (unsigned)has_text+(unsigned)has_binary+(unsigned)has_data!=1u ||
            (has_text&&(!text_bytes || memchr(text,0,text_bytes))) || (!has_text&&!encoded_bytes))
            return MD_MEDIA_INVALID;
        for (size_t i=0;i<name_bytes;++i)
            if ((unsigned char)name[i]<0x20u || (unsigned char)name[i]==0x7fu) return MD_MEDIA_INVALID;
        memcpy(attachment->label,name,name_bytes);attachment->label[name_bytes]='\0';
        attachment->plain_text=md_document_media_plain_text(attachment->label);
        attachment->pdf=http_label_suffix(attachment->label,".pdf");
        size_t per_file_limit=attachment->pdf?MD_MEDIA_PDF_INPUT_LIMIT:
                              attachment->plain_text?MD_PLAINTEXT_DOCUMENT_LIMIT:MD_MEDIA_INPUT_LIMIT;
        if (has_text) {
            attachment->raw=text;attachment->raw_bytes=text_bytes;
        } else {
            if (!encoded_bytes || encoded_bytes>HTTP_ATTACHMENT_BODY_LIMIT || encoded_bytes%4u) return MD_MEDIA_INVALID;
            size_t cap=encoded_bytes/4u*3u;
            if (cap>per_file_limit) cap=per_file_limit;
            if (!cap) return MD_MEDIA_INVALID;
            attachment->owned_raw=malloc(cap);
            if (!attachment->owned_raw) return MD_MEDIA_UNAVAILABLE;
            if (!md_base64_decode(encoded,encoded_bytes,attachment->owned_raw,cap,&attachment->raw_bytes))
                return MD_MEDIA_INVALID;
            attachment->raw=attachment->owned_raw;
        }
        if (!attachment->raw_bytes || attachment->raw_bytes>per_file_limit ||
            attachment->raw_bytes>HTTP_ATTACHMENT_TOTAL_LIMIT-total) return MD_MEDIA_LIMIT;
        total+=attachment->raw_bytes;
        if (attachment->plain_text) {
            bool valid=md_document_csv_name(attachment->label)?
                md_document_csv_text(attachment->raw,attachment->raw_bytes):
                md_document_text_valid(attachment->raw,attachment->raw_bytes,true);
            if (!valid) return MD_MEDIA_INVALID;
            continue;
        }
        size_t capacity=attachment->pdf?MD_MEDIA_PART_LIMIT:1u;
        attachment->media=calloc(capacity,sizeof *attachment->media);
        if (!attachment->media) return MD_MEDIA_UNAVAILABLE;
        if (attachment->pdf) {
            attachment->pdf_text=malloc(MD_MEDIA_PDF_TEXT_LIMIT+MD_MEDIA_PART_LIMIT);
            if (!attachment->pdf_text) return MD_MEDIA_UNAVAILABLE;
        }
        MdMediaStatus status=md_document_media_read_parts(attachment->label,attachment->raw,
            attachment->raw_bytes,NULL,ocr_assets,attachment->media,capacity,&attachment->media_count,
            attachment->pdf_text);
        if (status!=MD_MEDIA_OK) return status;
        for (size_t i=0;i<attachment->media_count;++i) {
            MdMediaDocument *part=&attachment->media[i];
            const char *part_text=md_document_media_text(part,attachment->pdf_text);
            bool valid=md_document_csv_name(attachment->label)?
                md_document_csv_text(part_text,part->bytes):md_document_text_valid(part_text,part->bytes,true);
            if (valid) continue;
            if (!part->page_count) return MD_MEDIA_INVALID;
            part->page_status=MD_MEDIA_INVALID;part->text[0]='\0';part->bytes=0;
            part->ocr=(MdOcrLayout){0};
        }
        if (attachment->pdf) {
            if (!attachment->media_count || attachment->media_count>MD_DOCUMENT_PDF_PAGES) return MD_MEDIA_WORK_LIMIT;
            MdPdfPage pages[MD_DOCUMENT_PDF_PAGES];
            for (size_t i=0;i<attachment->media_count;++i) {
                MdMediaDocument *part=&attachment->media[i];
                pages[i]=(MdPdfPage){md_document_media_text(part,attachment->pdf_text),part->bytes,
                                      md_document_media_projection(part)};
            }
            if (!md_pdf_bundle_pack(attachment->raw,attachment->raw_bytes,pages,attachment->media_count,
                                    &attachment->pdf_bundle)) return MD_MEDIA_UNAVAILABLE;
            free(attachment->media);attachment->media=NULL;
            free(attachment->pdf_text);attachment->pdf_text=NULL;
            attachment->media_count=0;
        } else if (attachment->media_count!=1u) return MD_MEDIA_WORK_LIMIT;
    }
    return MD_MEDIA_OK;
}

static bool browser_attachment_id(const char *request_id,size_t index,char out[65])
{
    char binding[HTTP_SESSION_ID_LIMIT+24],ordinal[24],digest[65];
    int n=snprintf(ordinal,sizeof ordinal,"%zu",index);
    if (!request_id || n<=0 || (size_t)n>=sizeof ordinal) return false;
    size_t id_size=strlen(request_id);
    if (id_size>=HTTP_SESSION_ID_LIMIT || id_size+1u+(size_t)n>=sizeof binding) return false;
    memcpy(binding,request_id,id_size);binding[id_size]=':';
    memcpy(binding+id_size+1u,ordinal,(size_t)n);
    if (!md_artifact_sha256(binding,id_size+1u+(size_t)n,digest)) return false;
    int written=snprintf(out,65,"upload-%.*s",32,digest);
    return written>0 && written<65;
}

static MdStatus submit_browser_attachments(MdSession *session,const BrowserAttachment attachments[HTTP_ATTACHMENT_COUNT],
                                           size_t count,const char *request_id,unsigned version)
{
    for (size_t i=0;i<count;++i) {
        const BrowserAttachment *attachment=&attachments[i];
        char id[65];
        if (!browser_attachment_id(request_id,i,id)) return MD_REJECTED;
        MdResult result={0};
        MdStatus status;
        if (attachment->pdf) {
            status=md_session_submit_pdf_keyed(session,attachment->label,"browser",attachment->pdf_bundle.data,
                attachment->pdf_bundle.size,id,version,MD_CURRENT_TURN,&result);
        } else if (attachment->plain_text) {
            status=md_session_submit_document_keyed(session,attachment->label,"browser",attachment->raw,
                attachment->raw_bytes,id,version,MD_CURRENT_TURN,&result);
        } else {
            const MdMediaDocument *media=&attachment->media[0];
            MdDocumentProjection projection=md_document_media_projection(media);
            const char *text=md_document_media_text(media,NULL);
            status=md_session_submit_projected_keyed(session,attachment->label,"browser",text,media->bytes,
                &projection,attachment->raw,attachment->raw_bytes,id,version,MD_CURRENT_TURN,&result);
        }
        md_result_release(&result);
        if (status!=MD_OK) return status;
    }
    return MD_OK;
}

static unsigned validate_legacy_envelope(const MdJson *json,const char *actor,const char *conversation,
                                         const char *locale,const char **id,unsigned *version,
                                         const char **text,size_t *text_size)
{
    static const char *const keys[]={"case_id","input_id","input_version","actor_id","text","locale",
        "permissions","attachments","speech","purpose","output_path","context_ref","budget"};
    if (json->nodes[0].kind!=MD_JSON_OBJECT ||
        !envelope_keys(json,0,keys,sizeof keys/sizeof keys[0])) return 400u;
    const char *case_id=NULL,*actor_id=NULL,*request_locale=NULL;
    if (!required_id(json,0,"case_id",&case_id) || !required_id(json,0,"actor_id",&actor_id) ||
        !required_id(json,0,"input_id",id) || !positive_integer(json,0,"input_version",version) ||
        !required_id(json,0,"text",text) || !required_id(json,0,"locale",&request_locale)) return 400u;
    if (strcmp(actor_id,actor) || strcmp(case_id,conversation)) return 403u;
    if (strcmp(request_locale,locale)) return 409u;
    int permissions=md_json_get(json,0,"permissions"),attachments=md_json_get(json,0,"attachments");
    int budget=md_json_get(json,0,"budget");
    if (permissions<0 || !default_permissions(json,permissions)) return 403u;
    if ((attachments>=0 && !empty_array(json,attachments)) ||
        !null_or_missing(json,md_json_get(json,0,"speech")) ||
        !null_or_missing(json,md_json_get(json,0,"purpose")) ||
        !null_or_missing(json,md_json_get(json,0,"output_path")) ||
        !null_or_missing(json,md_json_get(json,0,"context_ref")) ||
        budget<0 || !default_budget(json,budget)) return 422u;
    int input=md_json_get(json,0,"text");
    *text_size=json->nodes[input].text_len;
    if (!*text_size || *text_size>MD_RECORD_LIMIT || memchr(*text,'\0',*text_size)) return 413u;
    return 0;
}

static void json_space(const char **cursor,const char *end)
{
    while (*cursor<end && (**cursor==' ' || **cursor=='\t' || **cursor=='\r' || **cursor=='\n')) ++*cursor;
}

static int json_hex(unsigned char c)
{
    if (c>='0' && c<='9') return c-'0';
    if (c>='a' && c<='f') return c-'a'+10;
    if (c>='A' && c<='F') return c-'A'+10;
    return -1;
}

static const char *json_string_end(const char *cursor,const char *end)
{
    if (cursor>=end || *cursor!='"') return NULL;
    for (++cursor;cursor<end;++cursor) {
        unsigned char c=(unsigned char)*cursor;
        if (c=='"') return cursor+1u;
        if (c<0x20u) return NULL;
        if (c!='\\') continue;
        if (++cursor>=end) return NULL;
        c=(unsigned char)*cursor;
        if (c=='"' || c=='\\' || c=='/') continue;
        if (c=='b' || c=='f' || c=='n' || c=='r' || c=='t') continue;
        if (c!='u' || (size_t)(end-cursor)<5u) return NULL;
        for (unsigned i=1;i<=4u;++i) if (json_hex((unsigned char)cursor[i])<0) return NULL;
        cursor+=4u;
    }
    return NULL;
}

static bool json_key_is(const char *start,const char *end,const char *expected)
{
    char decoded[32];
    size_t used=0;
    if (start>=end || *start!='"' || end-start<2) return false;
    const char *p=start+1u,*stop=end-1u;
    while (p<stop) {
        unsigned char c=(unsigned char)*p++;
        if (c=='\\') {
            c=(unsigned char)*p++;
            if (c=='u') {
                unsigned code=0;
                for (unsigned i=0;i<4u;++i) code=code*16u+(unsigned)json_hex((unsigned char)*p++);
                if (code>0x7fu) return false;
                c=(unsigned char)code;
            } else if (c=='"' || c=='\\' || c=='/') { }
            else if (c=='b') c='\b';
            else if (c=='f') c='\f';
            else if (c=='n') c='\n';
            else if (c=='r') c='\r';
            else if (c=='t') c='\t';
            else return false;
        } else if (c>=0x80u) return false;
        if (used==sizeof decoded) return false;
        decoded[used++]=(char)c;
    }
    size_t expected_size=strlen(expected);
    return used==expected_size && !memcmp(decoded,expected,used);
}

static const char *json_value_end(const char *cursor,const char *end)
{
    if (cursor>=end) return NULL;
    if (*cursor=='"') return json_string_end(cursor,end);
    if (*cursor=='{' || *cursor=='[') {
        char closing[32];
        size_t depth=1;
        closing[0]=*cursor=='{'?'}':']';
        for (++cursor;cursor<end;++cursor) {
            if (*cursor=='"') {
                cursor=json_string_end(cursor,end);
                if (!cursor) return NULL;
                --cursor;
            } else if (*cursor=='{' || *cursor=='[') {
                if (depth==sizeof closing) return NULL;
                closing[depth++]=*cursor=='{'?'}':']';
            } else if (*cursor=='}' || *cursor==']') {
                if (*cursor!=closing[depth-1u]) return NULL;
                if (!--depth) return cursor+1u;
            }
        }
        return NULL;
    }
    const char *start=cursor;
    while (cursor<end && *cursor!=',' && *cursor!=']' && *cursor!='}' &&
           *cursor!=' ' && *cursor!='\t' && *cursor!='\r' && *cursor!='\n') ++cursor;
    return cursor==start?NULL:cursor;
}

static bool parse_wave_array(const char **cursor,const char *end,unsigned char *wave,size_t *wave_size)
{
    *wave_size=0;
    json_space(cursor,end);
    if (*cursor>=end || *(*cursor)++!='[') return false;
    json_space(cursor,end);
    if (*cursor<end && **cursor==']') { ++*cursor; return true; }
    for (;;) {
        json_space(cursor,end);
        if (*cursor>=end || **cursor<'0' || **cursor>'9' || *wave_size>=MD_ASR_WAVE_LIMIT) return false;
        unsigned value=0;
        const char *start=*cursor;
        while (*cursor<end && **cursor>='0' && **cursor<='9') {
            unsigned digit=(unsigned)(**cursor-'0');
            if (value>(255u-digit)/10u) return false;
            value=value*10u+digit;
            ++*cursor;
        }
        if (*cursor-start>1u && *start=='0') return false;
        wave[(*wave_size)++]=(unsigned char)value;
        json_space(cursor,end);
        if (*cursor>=end) return false;
        if (**cursor==']') { ++*cursor; return true; }
        if (*(*cursor)++!=',') return false;
        json_space(cursor,end);
        if (*cursor>=end || **cursor==']') return false;
    }
}

typedef struct { const char *text; size_t size; } WaveJsonValue;

static bool append_json_value(char *out,size_t capacity,size_t *used,const char *text,size_t size)
{
    if (size>=capacity-*used) return false;
    memcpy(out+*used,text,size);
    *used+=size;
    out[*used]='\0';
    return true;
}

static unsigned parse_wave_request(const char *body,size_t body_size,MdJson *json,
                                   const char **actor,const char **case_id,const char **input_id,
                                   unsigned *version,unsigned char *wave,size_t *wave_size)
{
    static const char *const names[]={"actor_id","case_id","input_id","input_version","budget"};
    enum { ALL_FIELDS=(1u<<6)-1u };
    WaveJsonValue values[5]={{0}};
    const char *cursor=body,*end=body+body_size;
    unsigned seen=0;
    json_space(&cursor,end);
    if (cursor>=end || *cursor++!='{') return 400u;
    json_space(&cursor,end);
    if (cursor<end && *cursor=='}') return 400u;
    for (;;) {
        const char *key=cursor,*key_end=json_string_end(cursor,end);
        if (!key_end) return 400u;
        int field=-1;
        for (size_t i=0;i<sizeof names/sizeof names[0];++i)
            if (json_key_is(key,key_end,names[i])) { field=(int)i; break; }
        if (field<0 && json_key_is(key,key_end,"wave")) field=5;
        if (field<0 || (seen&(1u<<(unsigned)field))) return 400u;
        seen|=1u<<(unsigned)field;
        cursor=key_end;
        json_space(&cursor,end);
        if (cursor>=end || *cursor++!=':') return 400u;
        json_space(&cursor,end);
        if (field==5) {
            if (!parse_wave_array(&cursor,end,wave,wave_size)) return 400u;
        } else {
            const char *value_end=json_value_end(cursor,end);
            if (!value_end) return 400u;
            values[field]=(WaveJsonValue){cursor,(size_t)(value_end-cursor)};
            cursor=value_end;
        }
        json_space(&cursor,end);
        if (cursor>=end) return 400u;
        if (*cursor=='}') { ++cursor; break; }
        if (*cursor++!=',') return 400u;
        json_space(&cursor,end);
        if (cursor>=end || *cursor=='}') return 400u;
    }
    json_space(&cursor,end);
    if (cursor!=end || seen!=ALL_FIELDS) return 400u;
    char compact[MD_RECORD_LIMIT+1u];
    size_t used=0;
    compact[0]='\0';
    if (!append_json_value(compact,sizeof compact,&used,"{",1u)) return 400u;
    for (size_t i=0;i<sizeof names/sizeof names[0];++i) {
        if (i && !append_json_value(compact,sizeof compact,&used,",",1u)) return 400u;
        if (!append_json_value(compact,sizeof compact,&used,"\"",1u) ||
            !append_json_value(compact,sizeof compact,&used,names[i],strlen(names[i])) ||
            !append_json_value(compact,sizeof compact,&used,"\":",2u) ||
            !append_json_value(compact,sizeof compact,&used,values[i].text,values[i].size)) return 400u;
    }
    if (!append_json_value(compact,sizeof compact,&used,",\"wave\":[]}",11u) ||
        !md_json_parse(json,compact,used) ||
        !required_id(json,0,"actor_id",actor) || !required_id(json,0,"case_id",case_id) ||
        !required_id(json,0,"input_id",input_id) || !positive_integer(json,0,"input_version",version) || !*wave_size)
        return 400u;
    return default_budget(json,md_json_get(json,0,"budget"))?0u:422u;
}

static bool stored_wave_result(const MdSession *session,const char *wire,char result_id[MD_ID_LIMIT+1u])
{
    if (!session || !wire || !result_id) return false;
    MdJson json;
    if (!md_json_parse(&json,wire,strlen(wire))) return false;
    int node=md_json_get(&json,0,"識別");
    if (node<0 || json.nodes[node].kind!=MD_JSON_STRING || !json.nodes[node].text_len ||
        json.nodes[node].text_len>MD_ID_LIMIT ||
        memchr(json.nodes[node].text,'\0',json.nodes[node].text_len)) return false;
    memcpy(result_id,json.nodes[node].text,json.nodes[node].text_len);
    result_id[json.nodes[node].text_len]='\0';
    const void *data=NULL;
    size_t bytes=0;
    return md_session_binary_result(session,result_id,&data,&bytes) &&
           md_artifact_valid(MD_ARTIFACT_WAV,data,bytes);
}

static bool write_result(HttpSocket socket,MdSession *session,MdStatus status,
                         MdResult *result,const char *token)
{
    char *body=malloc(HTTP_RESPONSE_CAP);
    if (!body) return send_error(socket,500,"Internal Server Error","Response allocation failed",token);
    HttpWriter writer={body,0,HTTP_RESPONSE_CAP,true};
    char number[24];
    char audio_id[MD_ID_LIMIT+1u];
    bool has_audio=stored_wave_result(session,result->wire,audio_id);
    int n=snprintf(number,sizeof number,"%u",(unsigned)status);
    writer_text(&writer,"{\"api_version\":");
    writer_json(&writer,MINIDORA_C_API_VERSION);
    writer_text(&writer,",\"status\":");
    if (n<=0 || (size_t)n>=sizeof number) writer.ok=false;
    else writer_bytes(&writer,number,(size_t)n);
    writer_text(&writer,",\"text\":"); writer_json(&writer,result->text);
    writer_text(&writer,",\"input\":"); writer_json(&writer,result->input_wire);
    writer_text(&writer,",\"origin\":"); writer_json(&writer,result->origin_wire);
    writer_text(&writer,",\"wire\":"); writer_json(&writer,result->wire);
    writer_text(&writer,",\"state\":"); writer_json(&writer,result->state_wire);
    writer_text(&writer,",\"effect\":"); writer_json(&writer,result->effect_wire);
    writer_text(&writer,",\"audio_result\":");
    if (has_audio) writer_json(&writer,audio_id); else writer_text(&writer,"null");
    writer_text(&writer,"}");
    bool ok=writer.ok && send_response(socket,200,"OK","application/json; charset=utf-8",
                                       body,writer.size,token);
    free(body);
    return ok;
}

static bool json_text(const MdJson *json,int object,const char *key,const char **value)
{
    if (object<0) return false;
    int node=md_json_get(json,object,key);
    if (node<0 || json->nodes[node].kind!=MD_JSON_STRING ||
        memchr(json->nodes[node].text,'\0',json->nodes[node].text_len)) return false;
    *value=json->nodes[node].text;
    return true;
}

static bool write_stream_record(HttpWriter *writer,MdSession *session,MdStatus status,
                                const MdResult *result,
                                const char *input_id,unsigned input_version)
{
    if (!result->wire || !result->text || status==MD_ERROR) return false;
    MdJson decision;
    const char *id=NULL,*state=NULL,*adoption=NULL,*reason=NULL,*lifecycle="SUSPEND";
    if (!md_json_parse(&decision,result->wire,strlen(result->wire)) ||
        !json_text(&decision,0,"識別",&id)) return false;
    int body=md_json_get(&decision,0,"本体");
    if (body<0 || !json_text(&decision,body,"状態",&state) ||
        !json_text(&decision,body,"採否",&adoption)) return false;
    (void)json_text(&decision,body,"理由",&reason);
    if (status==MD_REJECTED || !strcmp(adoption,"不採用")) lifecycle="REJECT";
    else if (!strcmp(state,"取消") || !strcmp(state,"取消済み")) lifecycle="CANCEL";
    else if (!strcmp(state,"回答確定") && !strcmp(adoption,"採用")) lifecycle="COMMIT";
    char audio_id[MD_ID_LIMIT+1u];
    bool has_audio=stored_wave_result(session,result->wire,audio_id);
    writer_text(writer,"{\"id\":"); writer_json(writer,id);
    writer_text(writer,",\"input_id\":"); writer_json(writer,input_id);
    writer_text(writer,",\"input_version\":");
    char number[24];
    int count=snprintf(number,sizeof number,"%u",input_version);
    if (count<=0 || (size_t)count>=sizeof number) writer->ok=false;
    else writer_bytes(writer,number,(size_t)count);
    writer_text(writer,",\"lifecycle\":"); writer_json(writer,lifecycle);
    writer_text(writer,",\"text\":"); writer_json(writer,result->text);
    writer_text(writer,",\"reason\":"); writer_json(writer,reason);
    writer_text(writer,",\"audio_result\":");
    if (has_audio) writer_json(writer,audio_id); else writer_text(writer,"null");
    writer_text(writer,",\"guarantee\":\"UNKNOWN\",\"calculation\":null,\"content_plan\":null,\"render\":null,\"receipts\":[],\"evidence\":[],\"dependencies\":[],\"actor_memory_revision\":null,\"execution_graph_ref\":null,\"branch_outcomes\":[],\"c_wire\":");
    writer_text(writer,result->wire);
    writer_text(writer,"}");
    return writer->ok;
}

static bool send_stream_result(HttpSocket socket,MdSession *session,MdStatus status,
                               const MdResult *result,
                               const char *case_id,const char *input_id,unsigned input_version,
                               const MdUtterance *utterance,const char *token)
{
    char *body=malloc(HTTP_RESPONSE_CAP);
    if (!body) return send_error(socket,500,"Internal Server Error","Response allocation failed",token);
    HttpWriter writer={body,0,HTTP_RESPONSE_CAP,true};
    char stream_id[2u*HTTP_SESSION_ID_LIMIT+2u];
    int size=snprintf(stream_id,sizeof stream_id,"%s:%s",case_id,input_id);
    if (size<=0 || (size_t)size>=sizeof stream_id || status==MD_ERROR) {
        free(body);
        return send_error(socket,409,"Conflict","The C session did not produce a final result",token);
    }
    writer_text(&writer,"event: provisional\ndata: {\"api_version\":\"minidora-stream/v1\",\"stream_id\":");
    writer_json(&writer,stream_id);
    writer_text(&writer,",\"input_id\":"); writer_json(&writer,input_id);
    writer_text(&writer,",\"phase\":\"PROVISIONAL\",\"authority\":\"NONE\",\"content\":null}\n\n");
    MdJson decision;
    const char *id=NULL,*state=NULL,*adoption=NULL;
    const char *lifecycle="SUSPEND";
    if (!result->wire || !result->text || !md_json_parse(&decision,result->wire,strlen(result->wire)) ||
        !json_text(&decision,0,"識別",&id) ||
        !json_text(&decision,md_json_get(&decision,0,"本体"),"状態",&state) ||
        !json_text(&decision,md_json_get(&decision,0,"本体"),"採否",&adoption)) writer.ok=false;
    if (writer.ok) {
        if (status==MD_REJECTED || !strcmp(adoption,"不採用")) lifecycle="REJECT";
        else if (!strcmp(state,"取消") || !strcmp(state,"取消済み")) lifecycle="CANCEL";
        else if (!strcmp(state,"回答確定") && !strcmp(adoption,"採用")) lifecycle="COMMIT";
    }
    if (writer.ok && strcmp(lifecycle,"COMMIT")) {
        writer_text(&writer,"event: invalidated\ndata: {\"api_version\":\"minidora-stream/v1\",\"stream_id\":");
        writer_json(&writer,stream_id);
        writer_text(&writer,",\"phase\":\"INVALIDATED\",\"authority\":\"NONE\",\"reason\":\"CORE_TERMINAL_RESULT_NOT_COMMIT\"}\n\n");
    }
    if (writer.ok) {
        writer_text(&writer,"event: final\ndata: {\"api_version\":\"minidora-stream/v1\",\"stream_id\":");
        writer_json(&writer,stream_id);
        writer_text(&writer,",\"phase\":\"FINAL\",\"result\":");
        (void)write_stream_record(&writer,session,status,result,input_id,input_version);
        if (utterance) {
            writer_text(&writer,",\"recognition\":{\"text\":");
            writer_json(&writer,utterance->text);
            writer_text(&writer,",\"recognizer\":"); writer_json(&writer,MD_ASR_MODEL);
            writer_text(&writer,",\"wave_sha256\":"); writer_json(&writer,utterance->origin.sha256);
            writer_text(&writer,",\"sample_rate\":16000,\"start_frame\":0,\"end_frame\":");
            char frames[24];
            int count=snprintf(frames,sizeof frames,"%u",utterance->origin.frames);
            if (count<=0 || (size_t)count>=sizeof frames) writer.ok=false;
            else writer_bytes(&writer,frames,(size_t)count);
            writer_text(&writer,"}");
        }
        writer_text(&writer,"}\n\n");
    }
    bool ok=writer.ok && send_response(socket,200,"OK","text/event-stream; charset=utf-8",body,writer.size,token);
    free(body);
    if (!ok && !writer.ok) return send_error(socket,409,"Conflict","The C session result could not be represented by the stream contract",token);
    return ok;
}

static bool send_stream_error(HttpSocket socket,const char *case_id,const char *input_id,
                              const char *token)
{
    char *body=malloc(HTTP_RESPONSE_CAP);
    if (!body) return send_error(socket,500,"Internal Server Error","Response allocation failed",token);
    HttpWriter writer={body,0,HTTP_RESPONSE_CAP,true};
    char stream_id[2u*HTTP_SESSION_ID_LIMIT+2u];
    int size=snprintf(stream_id,sizeof stream_id,"%s:%s",case_id,input_id);
    if (size<=0 || (size_t)size>=sizeof stream_id) {
        free(body);
        return send_error(socket,409,"Conflict","The C session identity cannot be represented by the stream contract",token);
    }
    writer_text(&writer,"event: provisional\ndata: {\"api_version\":\"minidora-stream/v1\",\"stream_id\":");
    writer_json(&writer,stream_id);
    writer_text(&writer,",\"input_id\":"); writer_json(&writer,input_id);
    writer_text(&writer,",\"phase\":\"PROVISIONAL\",\"authority\":\"NONE\",\"content\":null}\n\n");
    writer_text(&writer,"event: invalidated\ndata: {\"api_version\":\"minidora-stream/v1\",\"stream_id\":");
    writer_json(&writer,stream_id);
    writer_text(&writer,",\"phase\":\"INVALIDATED\",\"authority\":\"NONE\",\"reason\":\"CORE_EXECUTION_ERROR\"}\n\n");
    writer_text(&writer,"event: error\ndata: {\"api_version\":\"minidora-stream/v1\",\"stream_id\":");
    writer_json(&writer,stream_id);
    writer_text(&writer,",\"phase\":\"ERROR\",\"status\":409,\"error\":\"engine rejected request; inspect durable state with the trusted local CLI\"}\n\n");
    bool ok=writer.ok && send_response(socket,200,"OK","text/event-stream; charset=utf-8",body,writer.size,token);
    free(body);
    return ok;
}

static bool history_row(void *context,bool inherited,const char *origin,const char *decision,
                        const char *rendered)
{
    HistoryWriter *history=context;
    MdJson json;
    int body,input;
    if (!origin || !md_json_parse(&json,origin,strlen(origin))) return false;
    body=md_json_get(&json,0,"本体");
    if (body<0) return true;
    input=md_json_get(&json,body,"原文");
    if (input<0 || json.nodes[input].kind!=MD_JSON_STRING) return true;
    HttpWriter *writer=history->writer;
    char audio_id[MD_ID_LIMIT+1u];
    bool has_audio=stored_wave_result(history->session,decision,audio_id);
    if (!history->first) writer_text(writer,",");
    history->first=false;
    writer_text(writer,"{\"input\":");
    writer_json(writer,json.nodes[input].text);
    writer_text(writer,",\"text\":");
    writer_json(writer,rendered);
    writer_text(writer,",\"decision\":");
    writer_json(writer,decision);
    writer_text(writer,",\"audio_result\":");
    if (has_audio) writer_json(writer,audio_id); else writer_text(writer,"null");
    writer_text(writer,inherited?",\"inherited\":true}":",\"inherited\":false}");
    return writer->ok;
}

static void writer_json_preview(HttpWriter *writer,const char *text);

static bool inherited_history_row(void *context,bool inherited,const char *origin,
                                  const char *decision,const char *rendered)
{
    if (!inherited) return true;
    HistoryWriter *history=context;
    MdJson json;
    if (!origin || !md_json_parse(&json,origin,strlen(origin))) return false;
    int body=md_json_get(&json,0,"本体"),input=md_json_get(&json,body,"原文");
    if (input<0 || json.nodes[input].kind!=MD_JSON_STRING) return false;
    HttpWriter *writer=history->writer;
    char audio_id[MD_ID_LIMIT+1u];
    bool has_audio=stored_wave_result(history->session,decision,audio_id);
    if (!history->first) writer_text(writer,",");
    history->first=false;
    writer_text(writer,"{\"input\":");writer_json_preview(writer,json.nodes[input].text);
    writer_text(writer,",\"text\":");writer_json_preview(writer,rendered);
    writer_text(writer,",\"audio_result\":");
    if (has_audio) writer_json(writer,audio_id); else writer_text(writer,"null");
    writer_text(writer,"}");
    return writer->ok;
}

static bool send_history(HttpSocket socket,MdSession *session,const char *token)
{
    char *body=malloc(HTTP_RESPONSE_CAP);
    if (!body) return send_error(socket,500,"Internal Server Error","History allocation failed",token);
    HttpWriter writer={body,0,HTTP_RESPONSE_CAP,true};
    writer_text(&writer,"{\"rows\":[");
    HistoryWriter history={&writer,session,true};
    bool read=md_session_history(session,false,1,NULL,history_row,&history);
    if (!read) {
        free(body);
        return send_error(socket,409,"Conflict","History could not be read",token);
    }
    writer_text(&writer,"],\"inherited\":[");
    HistoryWriter inherited={&writer,session,true};
    read=md_session_history(session,true,1,NULL,inherited_history_row,&inherited);
    if (!read) {
        free(body);
        return send_error(socket,409,"Conflict","Inherited history could not be read",token);
    }
    writer_text(&writer,"]}");
    if (!writer.ok) {
        free(body);
        return send_error(socket,500,"Internal Server Error","History response exceeded its limit",token);
    }
    bool ok=send_response(socket,200,"OK","application/json; charset=utf-8",body,writer.size,token);
    free(body);
    return ok;
}

static bool send_empty_history(HttpSocket socket,const char *token)
{
    static const char body[]="{\"rows\":[]}";
    return send_response(socket,200,"OK","application/json; charset=utf-8",body,sizeof body-1u,token);
}

typedef enum { CASE_ROW_COUNT, CASE_ROW_ENTRY, CASE_ROW_INHERITED, CASE_ROW_RESULT } CaseRowMode;
typedef struct { HttpWriter *writer; CaseRowMode mode; bool first; size_t count; } CaseHistoryWriter;

static void writer_json_preview(HttpWriter *writer,const char *text)
{
    if (!text) { writer_json(writer,NULL); return; }
    size_t length=strlen(text),bytes=0,characters=0;
    while (bytes<length && characters<HTTP_CASE_PREVIEW_CHARS) {
        unsigned char lead=(unsigned char)text[bytes];
        size_t width=lead<0x80u?1u:lead<0xe0u?2u:lead<0xf0u?3u:4u;
        if (width>length-bytes) width=1u;
        for (size_t i=1;i<width;++i)
            if (((unsigned char)text[bytes+i]&0xc0u)!=0x80u) { width=1u; break; }
        bytes+=width;
        ++characters;
    }
    if (bytes==length) { writer_json(writer,text); return; }
    char preview[4u*HTTP_CASE_PREVIEW_CHARS+4u];
    memcpy(preview,text,bytes);
    memcpy(preview+bytes,"…",4u);
    writer_json(writer,preview);
}

static bool case_revision_number(const char *result_id,size_t *revision)
{
    static const char prefix[]="judgment-";
    if (!result_id || strncmp(result_id,prefix,sizeof prefix-1u)) return false;
    const char *p=result_id+sizeof prefix-1u;
    if (!*p || (*p=='0' && p[1])) return false;
    size_t value=0;
    for (;*p;++p) {
        if (*p<'0' || *p>'9') return false;
        size_t digit=(size_t)(*p-'0');
        if (value>(SIZE_MAX-digit)/10u) return false;
        value=value*10u+digit;
    }
    if (!value) return false;
    *revision=value;
    return true;
}

static bool write_case_branch(HttpWriter *writer,const char *marker,const char *expected_case)
{
    if (!marker) { writer_text(writer,"null"); return true; }
    MdJson json;
    const char *result_id=NULL,*source_case=NULL,*case_id=NULL,*state_hash=NULL;
    if (!md_json_parse(&json,marker,strlen(marker)) || !json_text(&json,0,"識別",&result_id)) return false;
    int scope=md_json_get(&json,0,"範囲"),body=md_json_get(&json,0,"本体");
    if (!json_text(&json,scope,"会話",&source_case) ||
        !json_text(&json,body,"分岐先",&case_id) ||
        !json_text(&json,body,"状態SHA256",&state_hash) ||
        (expected_case && strcmp(case_id,expected_case))) return false;
    size_t revision=0;
    char number[32];
    if (!case_revision_number(result_id,&revision)) return false;
    int n=snprintf(number,sizeof number,"%zu",revision);
    if (n<=0 || (size_t)n>=sizeof number) return false;
    writer_text(writer,"{\"case_id\":"); writer_json(writer,case_id);
    writer_text(writer,",\"source_case_id\":"); writer_json(writer,source_case);
    writer_text(writer,",\"source_result_id\":"); writer_json(writer,result_id);
    writer_text(writer,",\"source_revision\":"); writer_bytes(writer,number,(size_t)n);
    writer_text(writer,",\"source_state_sha256\":"); writer_json(writer,state_hash);
    writer_text(writer,"}");
    return writer->ok;
}

static bool case_record_fields(const char *decision,MdJson *json,const char **id,
                               const char **lifecycle,const char **reason)
{
    const char *state=NULL,*adoption=NULL;
    if (!decision || !md_json_parse(json,decision,strlen(decision)) ||
        !json_text(json,0,"識別",id)) return false;
    int body=md_json_get(json,0,"本体");
    if (json_text(json,body,"旧状態",lifecycle)) {
        if (!json_text(json,body,"理由",reason)) *reason=NULL;
        return true;
    }
    if (!json_text(json,body,"状態",&state) || !json_text(json,body,"採否",&adoption)) return false;
    if (!json_text(json,body,"理由",reason)) *reason=NULL;
    *lifecycle="SUSPEND";
    if (!strcmp(state,"取消") || !strcmp(state,"取消済み")) *lifecycle="CANCEL";
    else if (!strcmp(adoption,"不採用")) *lifecycle="REJECT";
    else if (!strcmp(state,"回答確定") && !strcmp(adoption,"採用")) *lifecycle="COMMIT";
    return true;
}

static bool case_history_row(void *context,bool inherited,const char *origin,
                             const char *decision,const char *rendered)
{
    CaseHistoryWriter *history=context;
    if (history->mode==CASE_ROW_COUNT) { ++history->count; return true; }
    HttpWriter *writer=history->writer;
    MdJson judgment;
    const char *id=NULL,*lifecycle=NULL,*reason=NULL;
    if (!case_record_fields(decision,&judgment,&id,&lifecycle,&reason)) return false;
    if (history->mode==CASE_ROW_INHERITED) {
        MdJson input;
        const char *source_case=NULL,*input_text=NULL;
        if (!inherited || !origin || !md_json_parse(&input,origin,strlen(origin)) ||
            !json_text(&input,md_json_get(&input,0,"範囲"),"会話",&source_case) ||
            !json_text(&input,md_json_get(&input,0,"本体"),"原文",&input_text)) return false;
        if (!history->first) writer_text(writer,",");
        history->first=false;
        writer_text(writer,"{\"source_case_id\":"); writer_json(writer,source_case);
        writer_text(writer,",\"result_id\":"); writer_json(writer,id);
        writer_text(writer,",\"input_text\":"); writer_json_preview(writer,input_text);
        writer_text(writer,",\"text\":"); writer_json_preview(writer,rendered);
        writer_text(writer,"}");
    } else {
        if (history->mode==CASE_ROW_ENTRY) {
            if (!history->first) writer_text(writer,",");
            history->first=false;
        }
        writer_text(writer,"{\"id\":"); writer_json(writer,id);
        writer_text(writer,",\"lifecycle\":"); writer_json(writer,lifecycle);
        writer_text(writer,",\"text\":"); writer_json_preview(writer,rendered);
        writer_text(writer,",\"reason\":"); writer_json_preview(writer,reason);
        if (history->mode==CASE_ROW_RESULT) {
            writer_text(writer,",\"guarantee\":\"UNKNOWN\",\"input_id\":null,\"c_wire\":");
            writer_text(writer,decision);
        }
        writer_text(writer,"}");
    }
    ++history->count;
    return writer->ok;
}

static char *case_state_path(const char *base,const char *base_case,const char *case_id)
{
    if (!base || !*base || !case_id || !md_identifier(case_id,strlen(case_id))) return NULL;
    if (!strcmp(base_case,case_id)) return md_copy(base);
    size_t base_size=strlen(base),id_size=strlen(case_id);
    if (base_size>SIZE_MAX-id_size-13u) return NULL;
    size_t capacity=base_size+id_size+13u;
    char *path=malloc(capacity);
    if (!path) return NULL;
    int size=snprintf(path,capacity,"%s.case-%s.jsonl",base,case_id);
    if (size<=0 || (size_t)size>=capacity) { free(path); return NULL; }
    return path;
}

static int http_state_file_status(const char *path)
{
#ifdef _WIN32
    int length=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,NULL,0);
    if (length<=0) return -1;
    wchar_t *wide=malloc((size_t)length*sizeof(*wide));
    if (!wide) return -1;
    int status=-1;
    if (MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,wide,length)) {
        DWORD attributes=GetFileAttributesW(wide);
        if (attributes!=INVALID_FILE_ATTRIBUTES && !(attributes&FILE_ATTRIBUTE_DIRECTORY)) status=1;
        else if (attributes==INVALID_FILE_ATTRIBUTES &&
                 (GetLastError()==ERROR_FILE_NOT_FOUND || GetLastError()==ERROR_PATH_NOT_FOUND)) status=0;
    }
    free(wide);
    return status;
#else
    struct stat info;
    if (stat(path,&info)==0) return S_ISREG(info.st_mode)?1:-1;
    return errno==ENOENT || errno==ENOTDIR ? 0 : -1;
#endif
}

static MdSession *case_open_session(MdSession *root,const char *actor,const char *conversation,
                                    const char *locale,const char *state,const char *knowledge,
                                    const char *case_id,MdSession **owned,bool *missing)
{
    *owned=NULL; *missing=false;
    if (!strcmp(case_id,conversation)) return root;
    bool legacy=state && md_state_file_is_sqlite(state);
    char *path=legacy?md_copy(state):case_state_path(state,conversation,case_id);
    if (!path) return NULL;
    int file_status=legacy?1:http_state_file_status(path);
    if (file_status==0) { *missing=true; free(path); return NULL; }
    if (file_status<0) { free(path); return NULL; }
    MdSession *session=md_session_open_request(actor,case_id,locale,path,knowledge,true);
    free(path);
    if (session) *owned=session;
    return session;
}

static bool writer_size(HttpWriter *writer,size_t value)
{
    char number[32];
    int size=snprintf(number,sizeof number,"%zu",value);
    if (size<=0 || (size_t)size>=sizeof number) return false;
    writer_bytes(writer,number,(size_t)size);
    return writer->ok;
}

static bool send_case_history(HttpSocket socket,MdSession *root,const char *locale,
                              const char *actor,const char *conversation,const char *state,
                              const char *knowledge,const char *body,size_t body_size,const char *token)
{
    static const char *const keys[]={"actor_id","case_id","page","inherited_page","result_id"};
    MdJson request;
    const char *requested_actor=NULL,*case_id=NULL,*result_id=NULL;
    unsigned page=1,inherited_page=1;
    if (!md_json_parse(&request,body,body_size) || request.nodes[0].kind!=MD_JSON_OBJECT ||
        !envelope_keys(&request,0,keys,sizeof keys/sizeof keys[0]) ||
        !required_id(&request,0,"actor_id",&requested_actor) ||
        !required_id(&request,0,"case_id",&case_id) || !md_identifier(case_id,strlen(case_id)))
        return send_error(socket,400,"Bad Request","Case history fields are invalid or unsupported",token);
    if (strcmp(requested_actor,actor))
        return send_error(socket,403,"Forbidden","Requested actor does not match the local session",token);
    int page_node=md_json_get(&request,0,"page"),inherited_node=md_json_get(&request,0,"inherited_page");
    if ((page_node>=0 && !positive_integer(&request,0,"page",&page)) ||
        (inherited_node>=0 && !positive_integer(&request,0,"inherited_page",&inherited_page)))
        return send_error(socket,400,"Bad Request","History pages must be positive integers",token);
    int result_node=md_json_get(&request,0,"result_id");
    if (result_node>=0 && request.nodes[result_node].kind!=MD_JSON_NULL &&
        (!json_text(&request,0,"result_id",&result_id) || !md_identifier(result_id,strlen(result_id))))
        return send_error(socket,400,"Bad Request","Result ID is invalid for the C session",token);

    MdSession *owned=NULL;
    bool missing=false;
    MdSession *session=case_open_session(root,actor,conversation,locale,state,knowledge,case_id,&owned,&missing);
    if (!session && !missing) return send_error(socket,409,"Conflict","Case state could not be opened",token);
    if (!session && result_id) return send_error(socket,404,"Not Found","Result was not found in this case",token);
    bool has_more=false,inherited_has_more=false;
    if (session && page<UINT_MAX) {
        CaseHistoryWriter more={NULL,CASE_ROW_COUNT,true,0};
        if (!md_session_history(session,false,(size_t)page+1u,NULL,case_history_row,&more)) {
            md_session_close(owned);
            return send_error(socket,409,"Conflict","Case history could not be read",token);
        }
        has_more=more.count!=0;
    }
    if (session && inherited_page<UINT_MAX) {
        CaseHistoryWriter more={NULL,CASE_ROW_COUNT,true,0};
        if (!md_session_history(session,true,(size_t)inherited_page+1u,NULL,case_history_row,&more)) {
            md_session_close(owned);
            return send_error(socket,409,"Conflict","Inherited history could not be read",token);
        }
        inherited_has_more=more.count!=0;
    }

    char *response=malloc(HTTP_RESPONSE_CAP);
    if (!response) { md_session_close(owned); return send_error(socket,500,"Internal Server Error","History allocation failed",token); }
    HttpWriter writer={response,0,HTTP_RESPONSE_CAP,true};
    writer_text(&writer,"{\"api_version\":\"minidora-cases/v1\",\"case_id\":"); writer_json(&writer,case_id);
    writer_text(&writer,",\"registered\":"); writer_text(&writer,session?"true":"false");
    writer_text(&writer,",\"can_fork\":"); writer_text(&writer,session && md_session_can_fork(session)?"true":"false");
    writer_text(&writer,",\"branch\":");
    if (!write_case_branch(&writer,session?md_session_branch_info(session):NULL,case_id)) writer.ok=false;
    writer_text(&writer,",\"page\":"); (void)writer_size(&writer,page);
    writer_text(&writer,",\"entries\":[");
    CaseHistoryWriter entries={&writer,CASE_ROW_ENTRY,true,0};
    bool read=!session || md_session_history(session,false,page,NULL,case_history_row,&entries);
    if (!read) {
        bool ok=writer.ok; free(response); md_session_close(owned);
        return send_error(socket,ok?409:500,ok?"Conflict":"Internal Server Error",
                          ok?"Case history could not be read":"History response exceeded its limit",token);
    }
    writer_text(&writer,"],\"has_more\":"); writer_text(&writer,has_more?"true":"false");
    writer_text(&writer,",\"inherited_page\":"); (void)writer_size(&writer,inherited_page);
    writer_text(&writer,",\"inherited\":[");
    CaseHistoryWriter inherited={&writer,CASE_ROW_INHERITED,true,0};
    if (session) read=md_session_history(session,true,inherited_page,NULL,case_history_row,&inherited);
    if (!read) {
        bool ok=writer.ok; free(response); md_session_close(owned);
        return send_error(socket,ok?409:500,ok?"Conflict":"Internal Server Error",
                          ok?"Inherited history could not be read":"History response exceeded its limit",token);
    }
    writer_text(&writer,"],\"inherited_has_more\":"); writer_text(&writer,inherited_has_more?"true":"false");
    writer_text(&writer,",\"result\":");
    if (!session || !result_id) writer_text(&writer,"null");
    else {
        CaseHistoryWriter result={&writer,CASE_ROW_RESULT,true,0};
        bool found=md_session_history(session,false,1,result_id,case_history_row,&result);
        if ((!found || !result.count) && writer.ok) {
            result.count=0;
            result.first=true;
            found=md_session_history(session,true,1,result_id,case_history_row,&result);
        }
        if (!found || !result.count) {
            bool ok=writer.ok; free(response); md_session_close(owned);
            return send_error(socket,ok?404:500,ok?"Not Found":"Internal Server Error",
                              ok?"Result was not found in this case":"History response exceeded its limit",token);
        }
    }
    writer_text(&writer,"}");
    md_session_close(owned);
    if (!writer.ok) { free(response); return send_error(socket,500,"Internal Server Error","History response exceeded its limit",token); }
    bool sent=send_response(socket,200,"OK","application/json; charset=utf-8",response,writer.size,token);
    free(response);
    return sent;
}

static bool send_case_fork(HttpSocket socket,MdSession *root,const char *locale,
                           const char *actor,const char *conversation,const char *state,
                           const char *knowledge,const char *body,size_t body_size,const char *token)
{
    static const char *const keys[]={"actor_id","source_case_id","case_id","source_result_id"};
    MdJson request;
    const char *requested_actor=NULL,*source_case=NULL,*case_id=NULL,*result_id=NULL;
    if (!md_json_parse(&request,body,body_size) || request.nodes[0].kind!=MD_JSON_OBJECT ||
        !envelope_keys(&request,0,keys,sizeof keys/sizeof keys[0]) ||
        !required_id(&request,0,"actor_id",&requested_actor) ||
        !required_id(&request,0,"source_case_id",&source_case) ||
        !required_id(&request,0,"case_id",&case_id) ||
        !md_identifier(source_case,strlen(source_case)) || !md_identifier(case_id,strlen(case_id)))
        return send_error(socket,400,"Bad Request","Case fork fields are invalid or unsupported",token);
    if (strcmp(requested_actor,actor))
        return send_error(socket,403,"Forbidden","Requested actor does not match the local session",token);
    if (!strcmp(source_case,case_id))
        return send_error(socket,400,"Bad Request","Fork destination must differ from its source",token);
    int result_node=md_json_get(&request,0,"source_result_id");
    if (result_node>=0 && request.nodes[result_node].kind!=MD_JSON_NULL &&
        (!json_text(&request,0,"source_result_id",&result_id) || !md_identifier(result_id,strlen(result_id))))
        return send_error(socket,400,"Bad Request","Source result ID is invalid for the C session",token);

    char *destination=case_state_path(state,conversation,case_id);
    if (!destination) return send_error(socket,400,"Bad Request","Fork destination path is invalid",token);
    int destination_status=http_state_file_status(destination);
    if (destination_status>0) { free(destination); return send_error(socket,409,"Conflict","Fork destination is already registered",token); }
    if (destination_status<0) { free(destination); return send_error(socket,500,"Internal Server Error","Fork destination could not be checked",token); }
    MdSession *owned=NULL;
    bool missing=false;
    MdSession *source=case_open_session(root,actor,conversation,locale,state,knowledge,source_case,&owned,&missing);
    if (!source) {
        free(destination); md_session_close(owned);
        return missing ? send_error(socket,404,"Not Found","Source case was not found",token) :
                         send_error(socket,409,"Conflict","Source case state could not be opened",token);
    }
    char marker[MD_RECORD_LIMIT+1]={0};
    bool forked=md_session_fork(source,case_id,destination,result_id,marker);
    free(destination);
    md_session_close(owned);
    if (!forked) return send_error(socket,409,"Conflict","Source result cannot be forked or destination is in use",token);
    char *response=malloc(4096);
    if (!response) return send_error(socket,500,"Internal Server Error","Fork response allocation failed",token);
    HttpWriter writer={response,0,4096,true};
    writer_text(&writer,"{\"api_version\":\"minidora-cases/v1\",\"branch\":");
    if (!write_case_branch(&writer,marker,case_id)) writer.ok=false;
    writer_text(&writer,"}");
    if (!writer.ok) { free(response); return send_error(socket,500,"Internal Server Error","Fork result could not be represented",token); }
    bool sent=send_response(socket,200,"OK","application/json; charset=utf-8",response,writer.size,token);
    free(response);
    return sent;
}

static bool javascript_literal(char *out,size_t capacity,const char *text)
{
    char quoted[HTTP_TOKEN_LIMIT*6u+3u];
    size_t size=0,used=0;
    if (!md_json_quote(quoted,sizeof quoted,&size,text,strlen(text))) return false;
    for (size_t i=0;i<size;++i) {
        if (quoted[i]=='<') {
            static const char escape[]="\\u003c";
            if (sizeof escape-1u>=capacity-used) return false;
            memcpy(out+used,escape,sizeof escape-1u);used+=sizeof escape-1u;
        } else {
            if (used+1u>=capacity) return false;
            out[used++]=quoted[i];
        }
    }
    out[used]='\0';
    return true;
}

static const char browser_microphone_script[]=
    "const micMaxFrames=Math.min(160000,Math.floor((256000-44-2048)/2));let microphone=null,microphoneFile=null,waveSending=false;"
    "function updateMicrophoneControls(){const active=!!microphone,staged=!!microphoneFile;micStart.disabled=!waveEnabled||active||staged||waveSending||wave.files.length>0;"
    "micStop.disabled=!active||!microphone.node||microphone.stopping;micDiscard.disabled=(!active&&!staged)||waveSending;wave.disabled=active||staged||waveSending;waveButton.disabled=!waveEnabled||active||waveSending;}"
    "function encodeMicrophoneWav(samples){const waveBytes=new Uint8Array(44+samples.length*2),view=new DataView(waveBytes.buffer);"
    "waveBytes.set(new TextEncoder().encode('RIFF'),0);view.setUint32(4,waveBytes.length-8,true);waveBytes.set(new TextEncoder().encode('WAVEfmt '),8);"
    "view.setUint32(16,16,true);view.setUint16(20,1,true);view.setUint16(22,1,true);view.setUint32(24,16000,true);view.setUint32(28,32000,true);"
    "view.setUint16(32,2,true);view.setUint16(34,16,true);waveBytes.set(new TextEncoder().encode('data'),36);view.setUint32(40,samples.length*2,true);"
    "for(let i=0;i<samples.length;i++){const sample=Math.max(-1,Math.min(1,samples[i]));view.setInt16(44+i*2,Math.round(sample*(sample<0?32768:32767)),true);}"
    "return new File([waveBytes],'microphone.wav',{type:'audio/wav'});}"
    "function cleanupMicrophone(capture){clearTimeout(capture.timer);capture.node?.disconnect();capture.source?.disconnect();capture.stream?.getTracks().forEach(track=>track.stop());"
    "if(capture.context&&capture.context.state!=='closed')void capture.context.close().catch(()=>{});}"
    "function microphoneError(capture,message){if(microphone!==capture)return;microphone=null;cleanupMicrophone(capture);micStatus.textContent=message;updateMicrophoneControls();}"
    "function microphoneReady(capture,data){if(microphone!==capture)return;microphone=null;cleanupMicrophone(capture);const samples=data&&data.samples;"
    "if(!(samples instanceof Float32Array)||!samples.length||samples.length>micMaxFrames){micStatus.textContent=labels.micEmpty;updateMicrophoneControls();return;}"
    "try{microphoneFile=encodeMicrophoneWav(samples);wave.value='';micStatus.textContent=data.full?labels.micFull:labels.micReady;}catch(e){micStatus.textContent=labels.micFailed;}updateMicrophoneControls();}"
    "function stopMicrophone(){const capture=microphone;if(!capture||!capture.node||capture.stopping)return;clearTimeout(capture.timer);capture.stopping=true;capture.node.port.postMessage('stop');"
    "capture.stream.getTracks().forEach(track=>track.stop());capture.timer=setTimeout(()=>microphoneError(capture,labels.micFailed),1500);updateMicrophoneControls();}"
    "function discardMicrophone(){const capture=microphone;if(capture){microphone=null;cleanupMicrophone(capture);}microphoneFile=null;micStatus.textContent='';updateMicrophoneControls();}"
    "async function startMicrophone(){if(!waveEnabled||microphone||microphoneFile||waveSending||wave.files.length)return;"
    "if(!navigator.mediaDevices?.getUserMedia||typeof AudioContext!=='function'||typeof AudioWorkletNode!=='function'){micStatus.textContent=labels.micUnsupported;return;}"
    "const capture={stream:null,context:null,source:null,node:null,timer:null,stopping:false};microphone=capture;micStatus.textContent=labels.micStarting;updateMicrophoneControls();"
    "try{capture.stream=await navigator.mediaDevices.getUserMedia({audio:{channelCount:1},video:false});if(microphone!==capture){cleanupMicrophone(capture);return;}"
    "capture.context=new AudioContext({sampleRate:16000});if(capture.context.sampleRate!==16000)throw new Error('16 kHz capture is unavailable');"
    "await capture.context.audioWorklet.addModule('/microphone-worklet.js');if(microphone!==capture){cleanupMicrophone(capture);return;}"
    "capture.source=capture.context.createMediaStreamSource(capture.stream);capture.node=new AudioWorkletNode(capture.context,'minidora-microphone',{numberOfInputs:1,numberOfOutputs:1,channelCount:1,channelCountMode:'explicit',processorOptions:{maxFrames:micMaxFrames}});"
    "capture.node.port.onmessage=({data})=>microphoneReady(capture,data);capture.node.addEventListener('processorerror',()=>microphoneError(capture,labels.micFailed),{once:true});"
    "capture.stream.getAudioTracks().forEach(track=>track.addEventListener('ended',()=>{if(!capture.stopping)microphoneError(capture,labels.micFailed);},{once:true}));"
    "capture.source.connect(capture.node);capture.node.connect(capture.context.destination);await capture.context.resume();if(microphone!==capture)return;"
    "micStatus.textContent=labels.micRecording;capture.timer=setTimeout(stopMicrophone,Math.ceil(micMaxFrames/16000*1000)+700);updateMicrophoneControls();}"
    "catch(error){microphoneError(capture,error&&(error.name==='NotAllowedError'||error.name==='PermissionDeniedError')?labels.micDenied:labels.micFailed);}}"
    "micStart.addEventListener('click',startMicrophone);micStop.addEventListener('click',stopMicrophone);micDiscard.addEventListener('click',discardMicrophone);"
    "wave.addEventListener('change',()=>{if(wave.files.length)micStatus.textContent='';updateMicrophoneControls();});updateMicrophoneControls();";

static const char *browser_page_template=
    "<!doctype html><html lang=\"%s\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
    "<title>MINIDORA</title><style>body{font:16px system-ui;margin:2rem auto;max-width:52rem;padding:0 1rem;color:#17202a}"
    "#log{min-height:16rem;border:1px solid #ccd1d1;border-radius:.5rem;padding:1rem;white-space:pre-wrap}"
    ".row{padding:.5rem;margin:.4rem 0;border-radius:.4rem;background:#f4f6f7}.user{background:#e8f6f3}"
    "form,.speech,.attachments{display:flex;gap:.5rem;margin-top:1rem}.speech,.attachments{align-items:center;flex-wrap:wrap}textarea{flex:1;min-height:4rem;font:inherit}button{font:inherit;padding:.5rem 1rem}</style></head>"
    "<body data-actor=\"%s\" data-case=\"%s\"><h1>MINIDORA</h1><div id=\"log\" aria-live=\"polite\"></div>"
    "<form id=\"form\"><textarea id=\"input\" aria-label=\"%s\" placeholder=\"%s\" required></textarea><button id=\"send\" type=\"submit\">%s</button></form>"
    "<div class=\"attachments\"%s><label for=\"attachments\">%s</label><input id=\"attachments\" type=\"file\" multiple accept=\".txt,.md,.csv,.json,.pdf,.xlsx,.png,.jpg,.jpeg\"></div>"
    "<div class=\"speech\"%s><label for=\"wave\">%s</label><input id=\"wave\" type=\"file\" accept=\".wav,audio/wav,audio/x-wav\"><button id=\"wave-send\" type=\"button\">%s</button>"
    "<button id=\"mic-start\" type=\"button\">%s</button><button id=\"mic-stop\" type=\"button\" disabled>%s</button><button id=\"mic-discard\" type=\"button\" disabled>%s</button><span id=\"mic-status\" role=\"status\"></span></div>"
    "<script nonce=\"%s\">const token=%s,english=%s,waveEnabled=%s,log=document.getElementById('log'),input=document.getElementById('input'),button=document.getElementById('send'),attachments=document.getElementById('attachments'),wave=document.getElementById('wave'),waveButton=document.getElementById('wave-send');"
    "const micStart=document.getElementById('mic-start'),micStop=document.getElementById('mic-stop'),micDiscard=document.getElementById('mic-discard'),micStatus=document.getElementById('mic-status');"
    "const labels=english?{retry:'Network response unknown. Retry the same input.',error:'Could not reach MiniDora.',attachments:'Choose up to 8 supported files within 2 MiB total.',wave:'Choose a 16 kHz, 16-bit mono PCM WAV no longer than ten seconds.',micUnsupported:'Microphone recording is unavailable in this browser.',micDenied:'Microphone access was not granted.',micFailed:'Could not record audio.',micEmpty:'No audio was recorded.',micReady:'Recording ready to send.',micFull:'Recording limit reached. Ready to send.',micRecording:'Recording. Select stop when finished.',micStarting:'Waiting for microphone access.'}:{retry:'通信結果が不明です。同じ入力を再送してください。',error:'ミニドラに接続できません。',attachments:'対応ファイルを8件以内、合計2 MiB以内で選択してください。',wave:'16 kHz・16 bit・モノラルPCM WAV（最長10秒）を選択してください。',micUnsupported:'このブラウザーではマイク録音を使えません。',micDenied:'マイクへのアクセスが許可されませんでした。',micFailed:'録音できませんでした。',micEmpty:'音声が録音されていません。',micReady:'録音しました。送信できます。',micFull:'録音上限に達しました。送信できます。',micRecording:'録音中です。話し終えたら停止してください。',micStarting:'マイクの使用許可を待っています。'};"
    "const waveUrls=new Set();addEventListener('pagehide',()=>{for(const url of waveUrls)URL.revokeObjectURL(url);waveUrls.clear();});"
    "function audioOutput(parent,id){if(!id)return;const controls=document.createElement('div'),play=document.createElement('button'),status=document.createElement('span');controls.style.marginTop='.5rem';play.type='button';play.textContent=english?'Play or save WAV':'WAVを再生／保存';"
    "play.addEventListener('click',async()=>{play.disabled=true;status.textContent='';try{const r=await fetch('/api/wave',{method:'POST',cache:'no-store',headers:{'Content-Type':'application/json','X-MiniDora-Token':token},body:JSON.stringify({id})});if(!r.ok)throw new Error(english?'Saved WAV is unavailable.':'保存済みWAVが見つかりません。');const url=URL.createObjectURL(await r.blob());waveUrls.add(url);const audio=document.createElement('audio');audio.controls=true;audio.src=url;const save=document.createElement('a');save.href=url;save.download='minidora.wav';save.textContent=english?'Download WAV':'WAVを保存';save.style.marginInlineStart='.5rem';controls.replaceChildren(audio,save);}catch(e){status.textContent=e instanceof Error?e.message:(english?'Could not retrieve the saved WAV.':'保存済みWAVを取得できません。');play.disabled=false;}});controls.append(play,status);parent.appendChild(controls);}"
    "function row(cls,text,audioId){const d=document.createElement('div');d.className='row '+cls;d.textContent=text;log.appendChild(d);audioOutput(d,audioId);log.scrollTop=log.scrollHeight;}"
    "let pending=null,pendingWave=null;try{pending=JSON.parse(sessionStorage.getItem('minidora.pending')||'null');}catch(e){}"
    "async function history(){try{const r=await fetch('/api/history',{headers:{'X-MiniDora-Token':token}});if(!r.ok)return;const d=await r.json();for(const x of (d.inherited||[]).reverse()){row('user',x.input);row('bot',x.text,x.audio_result);}for(const x of d.rows.reverse()){row('user',x.input);row('bot',x.text,x.audio_result);}}catch(e){}}"
    "history();if(pending){input.value=pending.input;row('user',pending.input);row('bot',labels.retry);}"
    "async function encodeAttachments(files){if(files.length>8)throw new Error(labels.attachments);let total=0;const out=[];for(const file of files){total+=file.size;if(!file.size||total>2097152)throw new Error(labels.attachments);const bytes=new Uint8Array(await file.arrayBuffer()),chunks=[];for(let i=0;i<bytes.length;i+=32768)chunks.push(String.fromCharCode(...bytes.subarray(i,i+32768)));out.push({name:file.name,binary_base64:btoa(chunks.join(''))});}return out;}"
    "document.getElementById('form').addEventListener('submit',async e=>{e.preventDefault();if(!pending){const text=input.value;if(!text.trim())return;try{const files=await encodeAttachments(Array.from(attachments.files||[]));pending={id:'browser-'+crypto.randomUUID(),input:text,attachments:files};const saved=JSON.stringify(pending);if(new TextEncoder().encode(JSON.stringify({id:pending.id,version:1,input:text,attachments:files})).length>4194304)throw new Error(labels.attachments);sessionStorage.setItem('minidora.pending',saved);row('user',text+(files.length?'\\n'+files.map(f=>f.name).join(', '):''));}catch(e){row('bot',e instanceof Error?e.message:labels.attachments);pending=null;return;}}"
    "button.disabled=true;try{const r=await fetch('/api/turn',{method:'POST',headers:{'Content-Type':'application/json','X-MiniDora-Token':token},body:JSON.stringify({id:pending.id,version:1,input:pending.input,attachments:pending.attachments||[]})});"
    "const d=await r.json();if(r.status<500){row('bot',d.text||'',d.audio_result);pending=null;sessionStorage.removeItem('minidora.pending');input.value='';attachments.value='';}else row('bot',labels.retry);}"
    "catch(e){row('bot',labels.error);}finally{button.disabled=false;input.focus();}});"
    "waveButton.disabled=!waveEnabled;if(waveEnabled)waveButton.addEventListener('click',async()=>{const file=microphoneFile||wave.files[0];if(!file||waveButton.disabled||waveSending)return;waveSending=true;updateMicrophoneControls();try{const bytes=new Uint8Array(await file.arrayBuffer());if(!bytes.length||bytes.length>324096)throw new Error(labels.wave);"
    "const digest=Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256',bytes)),x=>x.toString(16).padStart(2,'0')).join(''),inputId=pendingWave&&pendingWave.digest===digest?pendingWave.id:'browser-'+crypto.randomUUID();pendingWave={digest,id:inputId};"
    "const response=await fetch('/v1/execute/wave/stream',{method:'POST',cache:'no-store',credentials:'omit',referrerPolicy:'no-referrer',headers:{Authorization:'Bearer '+token,Accept:'text/event-stream','Content-Type':'application/json'},"
    "body:JSON.stringify({actor_id:document.body.dataset.actor,case_id:document.body.dataset.case,input_id:inputId,input_version:1,wave:Array.from(bytes),budget:{max_input_bytes:256000,max_evidence_bytes:2000000,max_actions:32,deadline_ms:30000}})}),raw=await response.text();"
    "if(!response.ok){let message=raw;try{message=JSON.parse(raw).text||raw;}catch(e){}throw new Error(message);}let final=null,failure=null;for(const block of raw.trim().split(/\\r?\\n\\r?\\n/)){let event='',data=[];for(const line of block.split(/\\r?\\n/)){if(line.startsWith('event:'))event=line.slice(6).trim();else if(line.startsWith('data:'))data.push(line.slice(5).trim());}if(event==='final')final=JSON.parse(data.join('\\n'));else if(event==='error')failure=JSON.parse(data.join('\\n'));}"
    "if(failure)throw new Error(failure.error||labels.error);if(!final||!final.result||final.result.input_id!==inputId)throw new Error(labels.error);row('user',final.recognition&&final.recognition.text||file.name);row('bot',final.result.text||'',final.result.audio_result);pendingWave=null;if(file===microphoneFile){microphoneFile=null;micStatus.textContent='';}else wave.value='';}catch(e){row('bot',e instanceof Error?e.message:labels.error);}finally{waveSending=false;updateMicrophoneControls();}});"
    "%s</script></body></html>";

static bool make_browser_page(char page[HTTP_BROWSER_PAGE_CAP],const char *locale,const char *token,const char *nonce,
                              const char *actor,const char *conversation,bool wave_enabled,
                              bool attachments_enabled)
{
    bool english=!strcmp(locale,"en");
    char safe_token[HTTP_TOKEN_LIMIT*6u+3u];
    if (!javascript_literal(safe_token,sizeof safe_token,token) ||
        (wave_enabled && (!actor || !conversation || !md_identifier(actor,strlen(actor)) ||
                          !md_identifier(conversation,strlen(conversation))))) return false;
    int size=snprintf(page,HTTP_BROWSER_PAGE_CAP,browser_page_template,
        english?"en":"ja",
        actor?actor:"",conversation?conversation:"",
        english?"Message":"メッセージ",
        english?"Type a message":"メッセージを入力",
        english?"Send":"送信",
        attachments_enabled?"":" hidden",
        english?"Attach files":"資料を添付",
        wave_enabled?"":" hidden",
        english?"Japanese speech WAV":"日本語の音声WAV",
        english?"Send speech":"音声を送信",
        english?"Start microphone":"録音開始",
        english?"Stop":"停止",
        english?"Discard":"破棄",
        nonce,safe_token,english?"true":"false",wave_enabled?"true":"false",
        browser_microphone_script);
    return size>0 && size<HTTP_BROWSER_PAGE_CAP;
}

static const char microphone_worklet[]=
    "\"use strict\";class MinidoraMicrophone extends AudioWorkletProcessor{" 
    "constructor({processorOptions}={}){super();const n=processorOptions?.maxFrames;"
    "if(!Number.isSafeInteger(n)||n<1||n>160000)throw new RangeError('invalid frame limit');"
    "this.samples=new Float32Array(n);this.length=0;this.port.onmessage=({data})=>{if(data==='stop')this.finish(false);};}"
    "finish(full){if(this.samples===null)return;const samples=this.samples.slice(0,this.length);this.samples=null;"
    "this.port.postMessage({samples,full},[samples.buffer]);}"
    "process(inputs,outputs){for(const channels of outputs)for(const channel of channels)channel.fill(0);"
    "if(this.samples===null)return false;const mono=inputs[0]?.[0];if(!mono)return true;"
    "const n=Math.min(mono.length,this.samples.length-this.length);this.samples.set(mono.subarray(0,n),this.length);"
    "this.length+=n;if(this.length<this.samples.length)return true;this.finish(true);return false;}}"
    "registerProcessor('minidora-microphone',MinidoraMicrophone);";

static bool make_random_token(char token[65])
{
    unsigned char bytes[32];
#ifdef _WIN32
    if (BCryptGenRandom(NULL,bytes,(ULONG)sizeof bytes,BCRYPT_USE_SYSTEM_PREFERRED_RNG)!=0) return false;
#else
    int source=open("/dev/urandom",O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if (source<0) return false;
    size_t used=0;
    while (used<sizeof bytes) {
        ssize_t count=read(source,bytes+used,sizeof bytes-used);
        if (count<0 && errno==EINTR) continue;
        if (count<=0) { (void)close(source); return false; }
        used+=(size_t)count;
    }
    if (close(source)!=0) return false;
#endif
    static const char hex[]="0123456789abcdef";
    for (size_t i=0;i<sizeof bytes;++i) {
        token[i*2u]=hex[bytes[i]>>4];
        token[i*2u+1u]=hex[bytes[i]&15u];
    }
    token[64]='\0';
    return true;
}

static bool make_browser_token(char token[HTTP_TOKEN_LIMIT+1])
{
    const char *configured=getenv("MINIDORA_API_TOKEN");
    if (!configured || !*configured) return make_random_token(token);
    size_t size=strlen(configured);
    if (size<32u || size>HTTP_TOKEN_LIMIT) return false;
    for (size_t i=0;i<size;++i) {
        unsigned char c=(unsigned char)configured[i];
        if (c<33u || c>126u) return false;
    }
    memcpy(token,configured,size+1u);
    return true;
}

#ifndef _WIN32
static bool preview_id_valid(const char *id)
{
    if (!id || strlen(id)!=64u) return false;
    for (size_t i=0;i<64u;++i)
        if (!((id[i]>='0' && id[i]<='9') || (id[i]>='a' && id[i]<='f'))) return false;
    return true;
}

static bool preview_cookie_id(const HttpRequest *request,char id[65])
{
    if (!request->has_cookie) return false;
    const char *cursor=request->cookie;
    bool found=false;
    while (*cursor) {
        while (*cursor==' ' || *cursor=='\t' || *cursor==';') ++cursor;
        const char *end=strchr(cursor,';');
        if (!end) end=cursor+strlen(cursor);
        const char *equals=memchr(cursor,'=',(size_t)(end-cursor));
        if (equals && (size_t)(equals-cursor)==16u && !memcmp(cursor,"minidora_session",16u)) {
            const char *value=equals+1u;
            while (value<end && (*value==' ' || *value=='\t')) ++value;
            while (end>value && (end[-1]==' ' || end[-1]=='\t')) --end;
            if (found || (size_t)(end-value)!=64u) return false;
            memcpy(id,value,64u);
            id[64]='\0';
            if (!preview_id_valid(id)) return false;
            found=true;
        }
        cursor=*end?end+1u:end;
    }
    return found;
}

static bool preview_path(char out[512],const char *root,const char *id,const char *suffix)
{
    if (!preview_id_valid(id)) return false;
    int n=snprintf(out,512,"%s/%s%s",root,id,suffix);
    return n>0 && n<512;
}

static bool preview_state_directory(char root[128])
{
    char path[]="/tmp/minidora-preview-XXXXXX";
    char *created=mkdtemp(path);
    if (!created || strlen(created)>=128u) return false;
    memcpy(root,created,strlen(created)+1u);
    return true;
}

static bool preview_marker_exists(const char *root,const char *id)
{
    char marker[512];
    struct stat status;
    if (!preview_path(marker,root,id,".visitor") || lstat(marker,&status)!=0 ||
        !S_ISREG(status.st_mode)) return false;
    time_t now=time(NULL);
    if (now>=status.st_mtime && now-status.st_mtime>HTTP_PREVIEW_IDLE_SECONDS) return false;
    return true;
}

static bool preview_expire_and_count(const char *root,size_t *count)
{
    DIR *directory=opendir(root);
    if (!directory) return false;
    *count=0;
    time_t now=time(NULL);
    struct dirent *entry;
    bool ok=true;
    while ((entry=readdir(directory))!=NULL) {
        size_t name_size=strlen(entry->d_name);
        if (name_size!=72u || strcmp(entry->d_name+64u,".visitor")) continue;
        char id[65],marker[512],state[512];
        memcpy(id,entry->d_name,64u);id[64]='\0';
        struct stat status;
        if (!preview_id_valid(id) || !preview_path(marker,root,id,".visitor") ||
            lstat(marker,&status)!=0 || !S_ISREG(status.st_mode)) continue;
        if (now>=status.st_mtime && now-status.st_mtime>HTTP_PREVIEW_IDLE_SECONDS) {
            if (!preview_path(state,root,id,".jsonl") ||
                (unlink(marker)!=0 && errno!=ENOENT) ||
                (unlink(state)!=0 && errno!=ENOENT)) ok=false;
        } else ++*count;
    }
    if (closedir(directory)!=0) ok=false;
    return ok;
}

static bool preview_create_visitor(const char *root,char id[65])
{
    size_t count=0;
    if (!preview_expire_and_count(root,&count) || count>=HTTP_PREVIEW_VISITOR_LIMIT) return false;
    for (unsigned attempt=0;attempt<4u;++attempt) {
        char marker[512];
        if (!make_random_token(id) || !preview_path(marker,root,id,".visitor")) return false;
        int fd=open(marker,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
        if (fd<0) {
            if (errno==EEXIST) continue;
            return false;
        }
        struct stat status;
        bool ok=fstat(fd,&status)==0 && S_ISREG(status.st_mode);
        if (close(fd)!=0) ok=false;
        if (!ok) { (void)unlink(marker); return false; }
        return true;
    }
    return false;
}

static bool preview_touch_visitor(const char *root,const char *id)
{
    char marker[512];
    if (!preview_path(marker,root,id,".visitor") || !preview_marker_exists(root,id)) return false;
    return utime(marker,NULL)==0;
}

static MdSession *preview_open_session(const char *root,const char *id,const char *locale,
                                       const char *knowledge,bool existing_only,bool *missing)
{
    char state[512];
    struct stat status;
    *missing=false;
    if (!preview_path(state,root,id,".jsonl")) return NULL;
    if (lstat(state,&status)!=0) {
        if (errno==ENOENT && existing_only) { *missing=true; return NULL; }
        if (errno!=ENOENT) return NULL;
    } else if (!S_ISREG(status.st_mode) || status.st_size<0 ||
               status.st_size>(off_t)HTTP_PREVIEW_STATE_LIMIT) return NULL;
    return md_session_open_request("preview",id,locale,state,knowledge,existing_only);
}

static void preview_remove_all(const char *root)
{
    DIR *directory=opendir(root);
    if (!directory) return;
    struct dirent *entry;
    while ((entry=readdir(directory))!=NULL) {
        size_t size=strlen(entry->d_name);
        if (size==72u && !strcmp(entry->d_name+64u,".visitor")) {
            char id[65],path[512];
            memcpy(id,entry->d_name,64u);id[64]='\0';
            if (preview_path(path,root,id,".visitor")) (void)unlink(path);
            if (preview_path(path,root,id,".jsonl")) (void)unlink(path);
        }
    }
    (void)closedir(directory);
    (void)rmdir(root);
}

static bool preview_origin(const HttpRequest *request,char origin[384],bool *secure)
{
    if (!request->host[0]) return false;
    const char *host=request->has_forwarded_host?request->forwarded_host:request->host;
    if (!*host) return false;
    for (const unsigned char *p=(const unsigned char *)host;*p;++p)
        if (!(isalnum(*p) || *p=='.' || *p=='-' || *p==':' || *p=='[' || *p==']')) return false;
    const char *scheme="http";
    *secure=false;
    if (request->has_forwarded_proto) {
        if (!strcmp(request->forwarded_proto,"https")) { scheme="https";*secure=true; }
        else if (strcmp(request->forwarded_proto,"http")) return false;
    } else if (request->has_origin) {
        if (!strncmp(request->origin,"https://",8u)) { scheme="https";*secure=true; }
        else if (strncmp(request->origin,"http://",7u)) return false;
    }
    int n=snprintf(origin,384,"%s://%s",scheme,host);
    return n>0 && n<384 && (!request->has_origin || !strcmp(request->origin,origin));
}

static volatile sig_atomic_t preview_stop_requested;

static void preview_request_stop(int signal_number)
{
    (void)signal_number;
    preview_stop_requested=1;
}

static bool preview_signals_install(struct sigaction *old_interrupt,struct sigaction *old_terminate)
{
    struct sigaction action;
    memset(&action,0,sizeof action);
    action.sa_handler=preview_request_stop;
    if (sigemptyset(&action.sa_mask)!=0 || sigaction(SIGINT,&action,old_interrupt)!=0) return false;
    if (sigaction(SIGTERM,&action,old_terminate)!=0) {
        (void)sigaction(SIGINT,old_interrupt,NULL);
        return false;
    }
    return true;
}
#else
static bool preview_cookie_id(const HttpRequest *request,char id[65])
{ (void)request;(void)id;return false; }
static bool preview_marker_exists(const char *root,const char *id)
{ (void)root;(void)id;return false; }
static bool preview_create_visitor(const char *root,char id[65])
{ (void)root;(void)id;return false; }
static bool preview_touch_visitor(const char *root,const char *id)
{ (void)root;(void)id;return false; }
static MdSession *preview_open_session(const char *root,const char *id,const char *locale,
                                       const char *knowledge,bool existing_only,bool *missing)
{ (void)root;(void)id;(void)locale;(void)knowledge;(void)existing_only;*missing=false;return NULL; }
static void preview_remove_all(const char *root) { (void)root; }
static bool preview_origin(const HttpRequest *request,char origin[384],bool *secure)
{ (void)request;(void)origin;(void)secure;return false; }
#endif

static bool set_socket_timeout(HttpSocket socket)
{
#ifdef _WIN32
    DWORD timeout=10000;
    return setsockopt(socket,SOL_SOCKET,SO_RCVTIMEO,(const char *)&timeout,sizeof timeout)==0 &&
           setsockopt(socket,SOL_SOCKET,SO_SNDTIMEO,(const char *)&timeout,sizeof timeout)==0;
#else
    struct timeval timeout={10,0};
    return setsockopt(socket,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof timeout)==0 &&
           setsockopt(socket,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof timeout)==0;
#endif
}

static bool handle_client_request(HttpSocket client,MdSession *session,unsigned port,
                                  const char *locale,const char *actor,const char *conversation,
                                  const char *state,const char *knowledge,const char *ocr_assets,
                                  const char *asr_assets,
                                  const char *nonce,const char *token,const char *page,
                                  const char *preview_root,char *data,size_t header_end,size_t body_size)
{
    HttpRequest request;
    if (!parse_request(data,header_end,body_size,&request))
        return send_error(client,400,"Bad Request","Malformed request headers",token);
    char expected_host[96],expected_origin[384];
    bool secure=false;
    if (preview_root) {
        if (!preview_origin(&request,expected_origin,&secure))
            return send_error(client,403,"Forbidden","Preview origin is invalid",token);
    } else {
        int host_size=snprintf(expected_host,sizeof expected_host,"127.0.0.1:%u",port);
        int origin_size=snprintf(expected_origin,sizeof expected_origin,"http://127.0.0.1:%u",port);
        if (host_size<=0 || (size_t)host_size>=sizeof expected_host ||
            origin_size<=0 || (size_t)origin_size>=sizeof expected_origin ||
            strcmp(request.host,expected_host))
            return send_error(client,403,"Forbidden","Host is outside the loopback origin",token);
    }
    if (!strcmp(request.method,"GET") && !strcmp(request.path,"/")) {
        if (body_size) return send_error(client,400,"Bad Request","GET body is unsupported",token);
        if (preview_root) {
            char id[65],cookie[192];
            bool created=false;
            if (!preview_cookie_id(&request,id) || !preview_marker_exists(preview_root,id)) {
                if (!preview_create_visitor(preview_root,id))
                    return send_error(client,429,"Too Many Requests","Preview visitor capacity is full",token);
                created=true;
            } else if (!preview_touch_visitor(preview_root,id)) {
                return send_error(client,503,"Service Unavailable","Preview visitor state is unavailable",token);
            }
            const char *set_cookie=NULL;
            if (created) {
                int cookie_size=snprintf(cookie,sizeof cookie,
                    "minidora_session=%s; Path=/; HttpOnly; SameSite=Strict; Max-Age=%u%s",
                    id,(unsigned)HTTP_PREVIEW_IDLE_SECONDS,secure?"; Secure":"");
                if (cookie_size<=0 || (size_t)cookie_size>=sizeof cookie)
                    return send_error(client,500,"Internal Server Error","Preview cookie could not be prepared",token);
                set_cookie=cookie;
            }
            return send_response_extra(client,200,"OK","text/html; charset=utf-8",page,strlen(page),nonce,set_cookie);
        }
        return send_response(client,200,"OK","text/html; charset=utf-8",page,strlen(page),nonce);
    }
    if (!strcmp(request.method,"GET") && !strcmp(request.path,"/microphone-worklet.js")) {
        if (preview_root || !asr_assets || body_size)
            return send_error(client,404,"Not Found","Route not found",token);
        return send_response(client,200,"OK","application/javascript; charset=utf-8",
                             microphone_worklet,strlen(microphone_worklet),nonce);
    }
    if (!strcmp(request.method,"GET") && !strcmp(request.path,"/api/history")) {
        if (body_size) return send_error(client,400,"Bad Request","GET body is unsupported",token);
        if (!request_token(&request,token,expected_origin,false))
            return send_error(client,403,"Forbidden","Same-origin token required",token);
        if (preview_root) {
            char id[65];
            if (!preview_cookie_id(&request,id) || !preview_touch_visitor(preview_root,id))
                return send_error(client,409,"Conflict","Preview visitor session is missing or expired",token);
            bool missing=false;
            MdSession *visitor=preview_open_session(preview_root,id,locale,knowledge,true,&missing);
            if (missing) return send_empty_history(client,token);
            if (!visitor) return send_error(client,503,"Service Unavailable","Preview visitor state could not be opened",token);
            bool sent=send_history(client,visitor,token);
            md_session_close(visitor);
            return sent;
        }
        return send_history(client,session,token);
    }
    bool legacy_wave_stream=!strcmp(request.path,"/v1/execute/wave/stream");
    bool legacy_stream=!strcmp(request.path,"/v1/execute/stream") || legacy_wave_stream;
    bool legacy_execute=!strcmp(request.path,"/v1/execute") || legacy_stream;
    bool legacy_health=!strcmp(request.path,"/health");
    if (legacy_health) {
        if (preview_root || strcmp(request.method,"GET") || body_size)
            return send_error(client,404,"Not Found","Route not found",token);
        char body[160];
        int size=snprintf(body,sizeof body,"{\"status\":\"ok\",\"api_version\":\"%s\",\"version\":\"%s\"}",
                          MINIDORA_C_API_VERSION,md_version());
        return size>0 && (size_t)size<sizeof body ?
            send_response(client,200,"OK","application/json; charset=utf-8",body,(size_t)size,token) :
            send_error(client,500,"Internal Server Error","Health response could not be prepared",token);
    }
    if (!request_token(&request,token,expected_origin,!legacy_execute))
        return send_error(client,403,"Forbidden","Same-origin token or bearer authorization required",token);
    bool case_fork=!strcmp(request.path,"/v1/cases/fork");
    bool case_history=!strcmp(request.path,"/v1/cases/history");
    if (!strcmp(request.path,"/api/wave")) {
        if (preview_root || strcmp(request.method,"POST"))
            return send_error(client,404,"Not Found","Route not found",token);
        if (!request.has_content_type || strcmp(request.content_type,"application/json") || !body_size)
            return send_error(client,415,"Unsupported Media Type","Expected a WAV result ID",token);
        MdJson json;
        const char *id=NULL;
        const void *wave=NULL;
        size_t wave_size=0;
        if (!md_json_parse(&json,data+header_end,body_size) || !required_id(&json,0,"id",&id))
            return send_error(client,400,"Bad Request","WAV result ID is invalid",token);
        if (!md_session_binary_result(session,id,&wave,&wave_size) ||
            !md_artifact_valid(MD_ARTIFACT_WAV,wave,wave_size))
            return send_error(client,404,"Not Found","Stored WAV result was not found",token);
        return send_response(client,200,"OK","audio/wav",wave,wave_size,token);
    }
    if (case_fork || case_history) {
        if (preview_root) return send_error(client,404,"Not Found","Route not found",token);
        if (strcmp(request.method,"POST")) return send_error(client,404,"Not Found","Route not found",token);
        if (!request.has_content_type || strcmp(request.content_type,"application/json") || !body_size)
            return send_error(client,415,"Unsupported Media Type","Expected a JSON case request",token);
        const char *body=data+header_end;
        return case_fork ? send_case_fork(client,session,locale,actor,conversation,state,knowledge,
                                          body,body_size,token) :
                           send_case_history(client,session,locale,actor,conversation,state,knowledge,
                                             body,body_size,token);
    }
    if (legacy_wave_stream) {
        if (preview_root) return send_error(client,404,"Not Found","Route not found",token);
        if (strcmp(request.method,"POST")) return send_error(client,404,"Not Found","Route not found",token);
        if (!request.has_content_type || strcmp(request.content_type,"application/json") || !body_size)
            return send_error(client,415,"Unsupported Media Type","Expected a wave request JSON body",token);
        if (!request.has_accept || strcmp(request.accept,"text/event-stream"))
            return send_error(client,406,"Not Acceptable","The stream route requires Accept: text/event-stream",token);
        unsigned char *wave=malloc(MD_ASR_WAVE_LIMIT);
        if (!wave) return send_error(client,500,"Internal Server Error","Wave allocation failed",token);
        MdJson json;
        const char *wave_actor=NULL,*case_id=NULL,*id=NULL;
        unsigned version=0;
        size_t wave_size=0;
        unsigned invalid=parse_wave_request(data+header_end,body_size,&json,&wave_actor,&case_id,&id,
                                            &version,wave,&wave_size);
        if (invalid) {
            free(wave);
            const char *message=invalid==422u ?
                "This C endpoint accepts the default resource budget for wave requests." :
                "Wave request fields or byte array are invalid or unsupported.";
            return send_error(client,invalid,invalid==422u?"Unprocessable Content":"Bad Request",message,token);
        }
        if (strcmp(wave_actor,actor) || strcmp(case_id,conversation)) {
            free(wave);
            return send_error(client,403,"Forbidden","Request identity exceeds this local session.",token);
        }
        if (!asr_assets) {
            free(wave);
            return send_stream_error(client,case_id,id,token);
        }
        MdUtterance utterance={0};
        MdStatus status=md_voice_recognize_bytes(asr_assets,wave,wave_size,&utterance);
        free(wave);
        if (status!=MD_OK) return send_stream_error(client,case_id,id,token);
        MdResult result={0};
        status=md_session_submit_voice_keyed(session,&utterance,id,version,MD_CURRENT_TURN,&result);
        bool sent=send_stream_result(client,session,status,&result,case_id,id,version,&utterance,token);
        md_result_release(&result);
        return sent;
    }
    if (legacy_execute) {
        if (preview_root) return send_error(client,404,"Not Found","Route not found",token);
        if (strcmp(request.method,"POST")) return send_error(client,404,"Not Found","Route not found",token);
        if (!request.has_content_type || strcmp(request.content_type,"application/json") || !body_size)
            return send_error(client,415,"Unsupported Media Type","Expected a RequestEnvelope JSON body",token);
        if (legacy_stream && (!request.has_accept || strcmp(request.accept,"text/event-stream")))
            return send_error(client,406,"Not Acceptable","The stream route requires Accept: text/event-stream",token);
        MdJson json;
        const char *id=NULL,*input=NULL;
        unsigned version=0;
        size_t input_size=0;
        const char *body=data+header_end;
        if (!md_json_parse(&json,body,body_size))
            return send_error(client,400,"Bad Request","RequestEnvelope JSON is invalid or exceeds the supported limit",token);
        unsigned invalid=validate_legacy_envelope(&json,actor,conversation,locale,&id,&version,&input,&input_size);
        if (invalid) {
            const char *message=invalid==403u ? "Request identity or permissions exceed this local session." :
                invalid==409u ? "Request locale differs from the configured session." :
                invalid==413u ? "Text input exceeds the C session limit." :
                invalid==422u ? "This C endpoint accepts text-only requests with its default resource budget." :
                "RequestEnvelope fields are invalid or unsupported.";
            const char *reason=invalid==403u?"Forbidden":invalid==409u?"Conflict":
                invalid==413u?"Content Too Large":invalid==422u?"Unprocessable Content":"Bad Request";
            return send_error(client,invalid,reason,message,token);
        }
        MdResult result={0};
        MdStatus status=md_session_step_keyed(session,id,version,MD_CURRENT_TURN,input,input_size,false,&result);
        bool sent=legacy_stream ? send_stream_result(client,session,status,&result,conversation,id,version,NULL,token) :
                                 write_result(client,session,status,&result,token);
        md_result_release(&result);
        return sent;
    }
    if (strcmp(request.method,"POST") || strcmp(request.path,"/api/turn"))
        return send_error(client,404,"Not Found","Route not found",token);
    if (!request.has_content_type || strcmp(request.content_type,"application/json") || !body_size)
        return send_error(client,415,"Unsupported Media Type","Expected a JSON input",token);
    static const char *const keys[]={"id","version","input","attachments"};
    HttpJsonDoc json={0};
    BrowserAttachment attachments[HTTP_ATTACHMENT_COUNT]={0};
    size_t attachment_count=0;
    const char *id=NULL,*input=NULL;
    unsigned version=0;
    size_t header_bytes=header_end;
    const char *body=data+header_bytes;
    size_t id_size=0,input_size=0;
    if (!http_json_open(&json,body,body_size) ||
        !http_json_keys(&json,0,keys,sizeof keys/sizeof keys[0]) ||
        !http_json_string(&json,0,"id",&id,&id_size) || !id_size ||
        id_size>MD_ID_LIMIT || !md_identifier(id,id_size) ||
        !http_json_positive_version(&json,0,&version) ||
        !http_json_string(&json,0,"input",&input,&input_size)) {
        http_json_close(&json);
        return send_error(client,400,"Bad Request","Input, request ID or version is invalid",token);
    }
    if (!input_size || input_size>(preview_root?HTTP_PREVIEW_INPUT_LIMIT:MD_RECORD_LIMIT) ||
        memchr(input,'\0',input_size) || !md_utf8_valid(input,input_size)) {
        http_json_close(&json);
        return send_error(client,413,"Content Too Large","Input exceeds the supported limit",token);
    }
    int attachments_node=http_json_get(&json,0,"attachments");
    MdMediaStatus media_status=prepare_browser_attachments(&json,attachments_node,ocr_assets,
                                                          attachments,&attachment_count);
    if (media_status!=MD_MEDIA_OK) {
        browser_attachments_release(attachments,attachment_count);
        http_json_close(&json);
        unsigned code=media_status==MD_MEDIA_UNAVAILABLE?503u:
                      media_status==MD_MEDIA_LIMIT || media_status==MD_MEDIA_WORK_LIMIT?413u:422u;
        const char *reason=code==503u?"Service Unavailable":
                           code==413u?"Content Too Large":"Unprocessable Content";
        const char *message=code==503u?"The local attachment reader is unavailable.":
                            code==413u?"Attachment count or size exceeds the supported limit.":
                            "One or more attachments are invalid or unsupported.";
        return send_error(client,code,reason,message,token);
    }
    if (preview_root && attachment_count) {
        browser_attachments_release(attachments,attachment_count);
        http_json_close(&json);
        return send_error(client,422,"Unprocessable Content","Attachments are unavailable in preview mode.",token);
    }
    MdSession *visitor=NULL;
    if (preview_root) {
        char visitor_id[65];
        if (!preview_cookie_id(&request,visitor_id) || !preview_touch_visitor(preview_root,visitor_id))
            { browser_attachments_release(attachments,attachment_count);http_json_close(&json);
              return send_error(client,409,"Conflict","Preview visitor session is missing or expired",token); }
        bool missing=false;
        visitor=preview_open_session(preview_root,visitor_id,locale,knowledge,false,&missing);
        if (!visitor) { browser_attachments_release(attachments,attachment_count);http_json_close(&json);
            return send_error(client,503,"Service Unavailable","Preview visitor state could not be opened",token); }
        session=visitor;
    }
    MdResult result={0};
    MdStatus status=submit_browser_attachments(session,attachments,attachment_count,id,version);
    if (status==MD_OK)
        status=md_session_step_keyed(session,id,version,MD_CURRENT_TURN,input,input_size,false,&result);
    browser_attachments_release(attachments,attachment_count);
    http_json_close(&json);
    if (status!=MD_OK) {
        md_result_release(&result);
        if (visitor) md_session_close(visitor);
        return status==MD_REJECTED ?
            send_error(client,409,"Conflict","The input ID is already bound to another request.",token) :
            send_error(client,503,"Service Unavailable","The input was not fully recorded. Retry the same request.",token);
    }
    bool sent=write_result(client,session,status,&result,token);
    md_result_release(&result);
    if (visitor) md_session_close(visitor);
    (void)locale;
    return sent;
}

static bool handle_client(HttpSocket client,MdSession *session,unsigned port,
                          const char *locale,const char *actor,const char *conversation,
                          const char *state,const char *knowledge,const char *ocr_assets,
                          const char *asr_assets,
                          const char *nonce,const char *token,const char *page,
                          const char *preview_root)
{
    char *data=NULL;
    size_t used=0,header_end=0,body_size=0;
    bool oversized=false;
    if (!set_socket_timeout(client))
        return send_error(client,400,"Bad Request","Malformed or oversized request",token);
    if (!read_http_request(client,&data,&used,&header_end,&body_size,&oversized))
        return send_error(client,oversized?413u:400u,oversized?"Content Too Large":"Bad Request",
                          oversized?"Request body exceeds the route limit":"Malformed or oversized request",token);
    bool sent=handle_client_request(client,session,port,locale,actor,conversation,state,knowledge,
                                    ocr_assets,asr_assets,nonce,token,page,preview_root,data,header_end,body_size);
    free(data);
    return sent;
}

static MdStatus http_browser_serve(MdSession *session,unsigned port,const char *locale,
                                   const char *actor,const char *conversation,
                                   const char *state,const char *knowledge,
                                   const char *ocr_assets,const char *asr_assets,bool preview)
{
    if ((!preview && !session) || !port || port>65535u || !locale ||
        (strcmp(locale,"ja") && strcmp(locale,"en")) ||
        (!preview && (!actor || !conversation || !state || !*state))) return MD_REJECTED;
#ifdef _WIN32
    if (preview) return MD_REJECTED;
#endif
    char state_root[128]={0};
#ifndef _WIN32
    if (preview && !preview_state_directory(state_root)) return MD_ERROR;
#endif
    char token[HTTP_TOKEN_LIMIT+1],nonce[65],page[HTTP_BROWSER_PAGE_CAP];
    MdStatus status=MD_ERROR;
#ifdef _WIN32
    bool winsock_started=false;
#else
    struct sigaction old_interrupt,old_terminate;
    bool signals_installed=false;
#endif
    HttpSocket listener=HTTP_INVALID_SOCKET;
    if (!make_browser_token(token) || !make_random_token(nonce) ||
        !make_browser_page(page,locale,token,nonce,actor,conversation,asr_assets!=NULL,!preview)) goto done;
#ifdef _WIN32
    WSADATA winsock;
    if (WSAStartup(MAKEWORD(2,2),&winsock)!=0) goto done;
    winsock_started=true;
#else
    if (preview) {
        preview_stop_requested=0;
        if (!preview_signals_install(&old_interrupt,&old_terminate)) goto done;
        signals_installed=true;
    }
#endif
    listener=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if (listener==HTTP_INVALID_SOCKET) goto done;
#ifdef _WIN32
    BOOL exclusive=TRUE;
    bool socket_ready=setsockopt(listener,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,
                                 (const char *)&exclusive,sizeof exclusive)==0;
#else
    bool socket_ready=true;
#endif
    struct sockaddr_in address;
    memset(&address,0,sizeof address);
    address.sin_family=AF_INET;
    address.sin_port=htons((unsigned short)port);
    address.sin_addr.s_addr=htonl(preview?INADDR_ANY:INADDR_LOOPBACK);
    if (!socket_ready || bind(listener,(struct sockaddr *)&address,sizeof address)!=0 ||
        listen(listener,8)!=0) goto done;
    if (preview) {
        if (printf("MINIDORA preview candidate listening on port %u\n",port)<0 || fflush(stdout)!=0) goto done;
    } else {
        char url[96];
        int url_size=snprintf(url,sizeof url,"http://127.0.0.1:%u/",port);
        if (url_size<=0 || (size_t)url_size>=sizeof url ||
            printf("MINIDORA browser: %s\n",url)<0 || fflush(stdout)!=0) goto done;
    }
    status=MD_OK;
    for (;;) {
#ifndef _WIN32
        if (preview && preview_stop_requested) break;
#endif
        struct sockaddr_in peer;
#ifdef _WIN32
        int peer_size=(int)sizeof peer;
#else
        socklen_t peer_size=(socklen_t)sizeof peer;
#endif
        HttpSocket client=accept(listener,(struct sockaddr *)&peer,&peer_size);
        if (client==HTTP_INVALID_SOCKET) {
            if (http_interrupted()) {
#ifndef _WIN32
                if (preview && preview_stop_requested) break;
#endif
                continue;
            }
            status=MD_ERROR;
            break;
        }
        if (!preview && (peer.sin_family!=AF_INET || ntohl(peer.sin_addr.s_addr)!=INADDR_LOOPBACK)) {
            (void)send_error(client,403,"Forbidden","Loopback clients only",token);
        } else {
            (void)handle_client(client,session,port,locale,actor,conversation,state,knowledge,ocr_assets,asr_assets,
                                nonce,token,page,preview?state_root:NULL);
        }
        http_close(client);
    }
done:
    if (listener!=HTTP_INVALID_SOCKET) http_close(listener);
#ifdef _WIN32
    if (winsock_started) (void)WSACleanup();
#else
    if (preview && state_root[0]) preview_remove_all(state_root);
    if (signals_installed) {
        (void)sigaction(SIGINT,&old_interrupt,NULL);
        (void)sigaction(SIGTERM,&old_terminate,NULL);
    }
#endif
    return status;
}

MdStatus md_http_browser_serve(MdSession *session,unsigned port,const char *locale,
                               const char *actor,const char *conversation,
                               const char *state,const char *knowledge,const char *ocr_assets,
                               const char *asr_assets)
{
    return http_browser_serve(session,port,locale,actor,conversation,state,knowledge,ocr_assets,asr_assets,false);
}

MdStatus md_http_browser_serve_preview(unsigned port,const char *locale,const char *knowledge)
{
    return http_browser_serve(NULL,port,locale,NULL,NULL,NULL,knowledge,NULL,NULL,true);
}
