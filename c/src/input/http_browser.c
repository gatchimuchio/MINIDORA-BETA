#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "http_browser.h"
#include "../common/json.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <bcrypt.h>
typedef SOCKET HttpSocket;
#define HTTP_INVALID_SOCKET INVALID_SOCKET
static void http_close(HttpSocket socket) { (void)closesocket(socket); }
static bool http_interrupted(void) { return WSAGetLastError()==WSAEINTR; }
#else
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
typedef int HttpSocket;
#define HTTP_INVALID_SOCKET (-1)
static void http_close(HttpSocket socket) { (void)close(socket); }
static bool http_interrupted(void) { return errno==EINTR; }
#endif

enum { HTTP_HEADER_LIMIT=8192, HTTP_BODY_LIMIT=MD_RECORD_LIMIT,
       HTTP_REQUEST_CAP=HTTP_HEADER_LIMIT+HTTP_BODY_LIMIT+4,
       HTTP_RESPONSE_CAP=512*1024, HTTP_HISTORY_PAGE=20 };

typedef struct {
    char *data;
    size_t size,capacity;
    bool ok;
} HttpWriter;

typedef struct {
    char method[8],path[64],host[96],origin[128],token[65],content_type[64];
    size_t content_length;
    bool has_length,has_host,has_origin,has_token,has_content_type;
} HttpRequest;

typedef struct { HttpWriter *writer; bool first; } HistoryWriter;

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

static bool parse_content_length(const char *data,size_t header_bytes,size_t *length,bool *present)
{
    char *line_end=find_bytes((char *)data,header_bytes,"\r\n",2);
    if (!line_end) return false;
    size_t offset=(size_t)(line_end-data)+2u;
    size_t stop=header_bytes>=2u ? header_bytes-2u : 0u;
    *present=false;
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
            if (*present || !decimal_size(colon+1u,line_size-name_size-1u,HTTP_BODY_LIMIT,length)) return false;
            *present=true;
        }
        offset+=line_size+2u;
    }
    return true;
}

static bool read_http_request(HttpSocket client,char request[HTTP_REQUEST_CAP],
                              size_t *used,size_t *header_end,size_t *body_size)
{
    *used=0;
    char *separator=NULL;
    while (!separator) {
        if (*used>=HTTP_HEADER_LIMIT) return false;
#ifdef _WIN32
        int count=recv(client,request+(int)*used,(int)(HTTP_HEADER_LIMIT-*used),0);
#else
        ssize_t count=recv(client,request+*used,HTTP_HEADER_LIMIT-*used,0);
#endif
        if (count<=0) return false;
        *used+=(size_t)count;
        separator=find_bytes(request,*used,"\r\n\r\n",4);
    }
    *header_end=(size_t)(separator-request)+4u;
    if (*header_end>HTTP_HEADER_LIMIT) return false;
    size_t content_length=0;
    bool has_length=false;
    if (!parse_content_length(request,*header_end-2u,&content_length,&has_length)) return false;
    *body_size=has_length?content_length:0;
    if (has_length && content_length>HTTP_BODY_LIMIT) return false;
    size_t target=*header_end+*body_size;
    if (target>=HTTP_REQUEST_CAP) return false;
    while (*used<target) {
#ifdef _WIN32
        int count=recv(client,request+(int)*used,(int)(target-*used),0);
#else
        ssize_t count=recv(client,request+*used,target-*used,0);
#endif
        if (count<=0) return false;
        *used+=(size_t)count;
    }
    request[*used]='\0';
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
        } else if (equal_ascii(cursor,name_size,"content-type")) {
            if (request->has_content_type || !copy_header(request->content_type,sizeof request->content_type,value,value_size)) return false;
            request->has_content_type=true;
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
        ssize_t amount=send(socket,data+sent,size-sent,0);
#endif
        if (amount<=0) return false;
        sent+=(size_t)amount;
    }
    return true;
}

static bool send_response(HttpSocket socket,unsigned status,const char *reason,
                          const char *content_type,const char *body,size_t body_size,
                          const char *token)
{
    char header[1200];
    int count=snprintf(header,sizeof header,
        "HTTP/1.1 %u %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
        "Connection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
        "X-Frame-Options: DENY\r\nContent-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; "
        "script-src 'nonce-%s'; connect-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'\r\n\r\n",
        status,reason,content_type,body_size,token);
    return count>0 && (size_t)count<sizeof header && send_all(socket,header,(size_t)count) &&
           send_all(socket,body,body_size);
}

static bool send_error(HttpSocket socket,unsigned status,const char *reason,const char *message,
                       const char *token)
{
    char body[512];
    HttpWriter writer={body,0,sizeof body,true};
    const char *code=status==400u?"BAD_REQUEST":status==403u?"FORBIDDEN":
        status==404u?"NOT_FOUND":status==409u?"CONFLICT":
        status==413u?"CONTENT_TOO_LARGE":status==415u?"UNSUPPORTED_MEDIA_TYPE":"INTERNAL_ERROR";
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
    return request->has_token && !strcmp(request->token,token) &&
           (request->has_origin ? !strcmp(request->origin,origin) : !require_origin);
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

static bool write_result(HttpSocket socket,MdStatus status,MdResult *result,const char *token)
{
    char *body=malloc(HTTP_RESPONSE_CAP);
    if (!body) return send_error(socket,500,"Internal Server Error","Response allocation failed",token);
    HttpWriter writer={body,0,HTTP_RESPONSE_CAP,true};
    char number[24];
    int n=snprintf(number,sizeof number,"%u",(unsigned)status);
    writer_text(&writer,"{\"status\":");
    if (n<=0 || (size_t)n>=sizeof number) writer.ok=false;
    else writer_bytes(&writer,number,(size_t)n);
    writer_text(&writer,",\"text\":"); writer_json(&writer,result->text);
    writer_text(&writer,",\"input\":"); writer_json(&writer,result->input_wire);
    writer_text(&writer,",\"origin\":"); writer_json(&writer,result->origin_wire);
    writer_text(&writer,",\"wire\":"); writer_json(&writer,result->wire);
    writer_text(&writer,",\"state\":"); writer_json(&writer,result->state_wire);
    writer_text(&writer,",\"effect\":"); writer_json(&writer,result->effect_wire);
    writer_text(&writer,"}");
    bool ok=writer.ok && send_response(socket,200,"OK","application/json; charset=utf-8",
                                       body,writer.size,token);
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
    if (!history->first) writer_text(writer,",");
    history->first=false;
    writer_text(writer,"{\"input\":");
    writer_json(writer,json.nodes[input].text);
    writer_text(writer,",\"text\":");
    writer_json(writer,rendered);
    writer_text(writer,",\"decision\":");
    writer_json(writer,decision);
    writer_text(writer,inherited?",\"inherited\":true}":",\"inherited\":false}");
    return writer->ok;
}

static bool send_history(HttpSocket socket,MdSession *session,const char *token)
{
    char *body=malloc(HTTP_RESPONSE_CAP);
    if (!body) return send_error(socket,500,"Internal Server Error","History allocation failed",token);
    HttpWriter writer={body,0,HTTP_RESPONSE_CAP,true};
    writer_text(&writer,"{\"rows\":[");
    HistoryWriter history={&writer,true};
    bool read=md_session_history(session,false,1,NULL,history_row,&history);
    if (!read) {
        free(body);
        return send_error(socket,409,"Conflict","History could not be read",token);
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

static const char *browser_page_template=
    "<!doctype html><html lang=\"%s\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
    "<title>MINIDORA</title><style>body{font:16px system-ui;margin:2rem auto;max-width:52rem;padding:0 1rem;color:#17202a}"
    "#log{min-height:16rem;border:1px solid #ccd1d1;border-radius:.5rem;padding:1rem;white-space:pre-wrap}"
    ".row{padding:.5rem;margin:.4rem 0;border-radius:.4rem;background:#f4f6f7}.user{background:#e8f6f3}"
    "form{display:flex;gap:.5rem;margin-top:1rem}textarea{flex:1;min-height:4rem;font:inherit}button{font:inherit;padding:.5rem 1rem}</style></head>"
    "<body><h1>MINIDORA</h1><div id=\"log\" aria-live=\"polite\"></div><form id=\"form\"><textarea id=\"input\" aria-label=\"%s\" placeholder=\"%s\" required></textarea>"
    "<button id=\"send\" type=\"submit\">%s</button></form><script nonce=\"%s\">"
    "const token='%s',english=%s,log=document.getElementById('log'),input=document.getElementById('input'),button=document.getElementById('send');"
    "const labels=english?{retry:'Network response unknown. Retry the same input.',error:'Could not reach MiniDora.'}:{retry:'通信結果が不明です。同じ入力を再送します。',error:'ミニドラに接続できません。'};"
    "function row(cls,text){const d=document.createElement('div');d.className='row '+cls;d.textContent=text;log.appendChild(d);log.scrollTop=log.scrollHeight;}"
    "let pending=null;try{pending=JSON.parse(sessionStorage.getItem('minidora.pending')||'null');}catch(e){}"
    "async function history(){try{const r=await fetch('/api/history',{headers:{'X-MiniDora-Token':token}});if(!r.ok)return;const d=await r.json();for(const x of d.rows.reverse()){row('user',x.input);row('bot',x.text);}}catch(e){}}"
    "history();if(pending){input.value=pending.input;row('user',pending.input);row('bot',labels.retry);}"
    "document.getElementById('form').addEventListener('submit',async e=>{e.preventDefault();if(!pending){const text=input.value;if(!text.trim())return;pending={id:'browser-'+crypto.randomUUID(),input:text};sessionStorage.setItem('minidora.pending',JSON.stringify(pending));row('user',text);}"
    "button.disabled=true;try{const r=await fetch('/api/turn',{method:'POST',headers:{'Content-Type':'application/json','X-MiniDora-Token':token},body:JSON.stringify({id:pending.id,version:1,input:pending.input})});"
    "const d=await r.json();if(r.status<500){row('bot',d.text||'');pending=null;sessionStorage.removeItem('minidora.pending');input.value='';}else row('bot',labels.retry);}"
    "catch(e){row('bot',labels.error);}finally{button.disabled=false;input.focus();}});</script></body></html>";

static bool make_browser_page(char page[8192],const char *locale,const char *token)
{
    bool english=!strcmp(locale,"en");
    int size=snprintf(page,8192,browser_page_template,
        english?"en":"ja",
        english?"Message":"メッセージ",
        english?"Type a message":"メッセージを入力",
        english?"Send":"送信",
        token,token,english?"true":"false");
    return size>0 && size<8192;
}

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

static bool handle_client(HttpSocket client,MdSession *session,unsigned port,
                          const char *locale,const char *token,const char *page)
{
    char data[HTTP_REQUEST_CAP];
    size_t used=0,header_end=0,body_size=0;
    if (!set_socket_timeout(client) || !read_http_request(client,data,&used,&header_end,&body_size))
        return send_error(client,400,"Bad Request","Malformed or oversized request",token);
    HttpRequest request;
    if (!parse_request(data,header_end,body_size,&request))
        return send_error(client,400,"Bad Request","Malformed request headers",token);
    char expected_host[96],expected_origin[128];
    int host_size=snprintf(expected_host,sizeof expected_host,"127.0.0.1:%u",port);
    int origin_size=snprintf(expected_origin,sizeof expected_origin,"http://127.0.0.1:%u",port);
    if (host_size<=0 || (size_t)host_size>=sizeof expected_host ||
        origin_size<=0 || (size_t)origin_size>=sizeof expected_origin ||
        strcmp(request.host,expected_host))
        return send_error(client,403,"Forbidden","Host is outside the loopback origin",token);
    if (!strcmp(request.method,"GET") && !strcmp(request.path,"/")) {
        if (body_size) return send_error(client,400,"Bad Request","GET body is unsupported",token);
        return send_response(client,200,"OK","text/html; charset=utf-8",page,strlen(page),token);
    }
    if (!strcmp(request.method,"GET") && !strcmp(request.path,"/api/history")) {
        if (body_size) return send_error(client,400,"Bad Request","GET body is unsupported",token);
        if (!request_token(&request,token,expected_origin,false))
            return send_error(client,403,"Forbidden","Same-origin token required",token);
        return send_history(client,session,token);
    }
    if (!request_token(&request,token,expected_origin,true))
        return send_error(client,403,"Forbidden","Same-origin token required",token);
    if (strcmp(request.method,"POST") || strcmp(request.path,"/api/turn"))
        return send_error(client,404,"Not Found","Route not found",token);
    if (!request.has_content_type || strcmp(request.content_type,"application/json") || !body_size)
        return send_error(client,415,"Unsupported Media Type","Expected a JSON input",token);
    MdJson json;
    const char *id=NULL,*input=NULL;
    unsigned version=0;
    size_t header_bytes=header_end;
    char *body=data+header_bytes;
    if (!md_json_parse(&json,body,body_size) || !required_id(&json,0,"id",&id) ||
        !positive_version(&json,0,&version) || !required_id(&json,0,"input",&input))
        return send_error(client,400,"Bad Request","Input, request ID or version is invalid",token);
    int input_node=md_json_get(&json,0,"input");
    size_t input_size=json.nodes[input_node].text_len;
    if (!input_size || input_size>MD_RECORD_LIMIT || memchr(input,'\0',input_size))
        return send_error(client,413,"Content Too Large","Input exceeds the supported limit",token);
    MdResult result={0};
    MdStatus status=md_session_step_keyed(session,id,version,MD_CURRENT_TURN,input,input_size,false,&result);
    bool sent=write_result(client,status,&result,token);
    md_result_release(&result);
    (void)locale;
    return sent;
}

MdStatus md_http_browser_serve(MdSession *session,unsigned port,const char *locale)
{
    if (!session || !port || port>65535u || !locale ||
        (strcmp(locale,"ja") && strcmp(locale,"en"))) return MD_REJECTED;
    char token[65],page[8192];
    if (!make_random_token(token) || !make_browser_page(page,locale,token)) return MD_ERROR;
#ifdef _WIN32
    WSADATA winsock;
    if (WSAStartup(MAKEWORD(2,2),&winsock)!=0) return MD_ERROR;
#endif
    HttpSocket listener=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if (listener==HTTP_INVALID_SOCKET) {
#ifdef _WIN32
        (void)WSACleanup();
#endif
        return MD_ERROR;
    }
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
    address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    if (!socket_ready || bind(listener,(struct sockaddr *)&address,sizeof address)!=0 ||
        listen(listener,8)!=0) {
        http_close(listener);
#ifdef _WIN32
        (void)WSACleanup();
#endif
        return MD_ERROR;
    }
    char url[96];
    int url_size=snprintf(url,sizeof url,"http://127.0.0.1:%u/",port);
    if (url_size<=0 || (size_t)url_size>=sizeof url ||
        printf("MINIDORA browser: %s\n",url)<0 || fflush(stdout)!=0) {
        http_close(listener);
#ifdef _WIN32
        (void)WSACleanup();
#endif
        return MD_ERROR;
    }
    MdStatus status=MD_OK;
    for (;;) {
        struct sockaddr_in peer;
#ifdef _WIN32
        int peer_size=(int)sizeof peer;
#else
        socklen_t peer_size=(socklen_t)sizeof peer;
#endif
        HttpSocket client=accept(listener,(struct sockaddr *)&peer,&peer_size);
        if (client==HTTP_INVALID_SOCKET) {
            if (http_interrupted()) continue;
            status=MD_ERROR;
            break;
        }
        if (peer.sin_family!=AF_INET || ntohl(peer.sin_addr.s_addr)!=INADDR_LOOPBACK) {
            (void)send_error(client,403,"Forbidden","Loopback clients only",token);
        } else {
            (void)handle_client(client,session,port,locale,token,page);
        }
        http_close(client);
    }
    http_close(listener);
#ifdef _WIN32
    (void)WSACleanup();
#endif
    return status;
}
