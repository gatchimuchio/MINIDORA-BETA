/* SPDX-License-Identifier: Apache-2.0 */
/* Local host transport. Neither browser automation nor a model/API proxy. */
#include "chat_internal.h"
#ifdef MD_WITH_WINHTTP
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#elif defined(MD_WITH_CURL)
#include <curl/curl.h>
#endif
#define WEB_BODY_MAX 524288u
static bool loopback(const char *url){
    const char *prefix="http://127.0.0.1:";
    if(strncmp(url,prefix,strlen(prefix)))return false;
    const char *p=url+strlen(prefix);unsigned port=0,size=0;
    while(isdigit((unsigned char)*p)){if(++size>5)return false;port=port*10u+(unsigned)(*p++-'0');}
    return port>0&&port<=65535&&*p=='/';
}
bool web_endpoint_valid(const char *url){
    if(!url)return true;
    if(!*url||strlen(url)>2048||strpbrk(url,"\r\n\t @#\\")||!chat_utf8(url))return false;
    return (!strncmp(url,"https://",8)&&url[8]&&url[8]!='/'&&url[8]!='?')||loopback(url);
}
const char *web_transport(void){
#if defined(MD_WITH_WINHTTP)
    return "winhttp";
#elif defined(MD_WITH_CURL)
    return "libcurl";
#else
    return "none";
#endif
}
bool web_available(void){
#if defined(MD_WITH_WINHTTP) || defined(MD_WITH_CURL)
    return true;
#else
    return false;
#endif
}
#if defined(MD_WITH_CURL)
static size_t receive(char *ptr,size_t size,size_t nmemb,void *ctx){
    ChatBuf *b=ctx;if(size&&nmemb>SIZE_MAX/size)return 0;size_t n=size*nmemb;
    if(n>WEB_BODY_MAX-b->n||!cb_addn(b,ptr,n))return 0;
    return n;
}
#endif
bool web_http_get(const char *url,ChatBuf *body,long *status,char *error,size_t cap){
    *status=0;
    /* Query URLs contain already escaped input; unencrypted HTTP is allowed
       only on the exact, user-configured numeric loopback endpoint. */
    bool local=loopback(url);
    if(!local&&strncmp(url,"https://",8)){snprintf(error,cap,"HTTPS or explicit HTTP loopback required");return false;}
#if defined(MD_WITH_WINHTTP)
    HINTERNET session=NULL,connection=NULL,request=NULL;bool ok=false;
    DWORD failure=0,code=0,code_size=sizeof(code);
    WCHAR host[256],path[8192],extra[8192];
    int chars=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,url,-1,NULL,0);
    WCHAR *wide=chars>0&&chars<=16384?malloc((size_t)chars*sizeof(*wide)):NULL;
    if(!wide||!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,url,-1,wide,chars)){failure=ERROR_INVALID_PARAMETER;goto done;}
    URL_COMPONENTS parts={0};parts.dwStructSize=sizeof(parts);parts.lpszHostName=host;parts.dwHostNameLength=(DWORD)(sizeof(host)/sizeof(*host));
    parts.lpszUrlPath=path;parts.dwUrlPathLength=(DWORD)(sizeof(path)/sizeof(*path));parts.lpszExtraInfo=extra;parts.dwExtraInfoLength=(DWORD)(sizeof(extra)/sizeof(*extra));
    if(!WinHttpCrackUrl(wide,0,0,&parts)){failure=GetLastError();goto done;}
    if(parts.dwHostNameLength>=sizeof(host)/sizeof(*host)||parts.dwUrlPathLength+parts.dwExtraInfoLength+2>=sizeof(path)/sizeof(*path)){failure=ERROR_INVALID_PARAMETER;goto done;}
    host[parts.dwHostNameLength]=0;path[parts.dwUrlPathLength]=0;
    if(!parts.dwUrlPathLength){path[0]=L'/';path[1]=0;parts.dwUrlPathLength=1;}
    if(parts.dwExtraInfoLength){memcpy(path+parts.dwUrlPathLength,extra,(size_t)parts.dwExtraInfoLength*sizeof(*extra));path[parts.dwUrlPathLength+parts.dwExtraInfoLength]=0;}
    if((local&&parts.nScheme!=INTERNET_SCHEME_HTTP)||(!local&&parts.nScheme!=INTERNET_SCHEME_HTTPS)){failure=ERROR_INVALID_PARAMETER;goto done;}
    session=WinHttpOpen(L"MiniDora-C-Beta/0.3 (https://github.com/gatchimuchio/MINIDORA-BETA)",
        local?WINHTTP_ACCESS_TYPE_NO_PROXY:WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0);
    if(!session){failure=GetLastError();goto done;}
    if(!WinHttpSetTimeouts(session,5000,5000,5000,10000)){failure=GetLastError();goto done;}
    connection=WinHttpConnect(session,host,parts.nPort,0);if(!connection){failure=GetLastError();goto done;}
    request=WinHttpOpenRequest(connection,L"GET",path,NULL,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,local?0:WINHTTP_FLAG_SECURE);
    if(!request){failure=GetLastError();goto done;}
    DWORD disable=WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;
    if(!WinHttpSetOption(request,WINHTTP_OPTION_DISABLE_FEATURE,&disable,sizeof(disable))){failure=GetLastError();goto done;}
    if(!WinHttpSendRequest(request,WINHTTP_NO_ADDITIONAL_HEADERS,0,WINHTTP_NO_REQUEST_DATA,0,0,0)||!WinHttpReceiveResponse(request,NULL)){failure=GetLastError();goto done;}
    if(!WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,WINHTTP_HEADER_NAME_BY_INDEX,&code,&code_size,WINHTTP_NO_HEADER_INDEX)){failure=GetLastError();goto done;}
    *status=(long)code;
    if(code!=200)goto done;
    ULONGLONG start=GetTickCount64();char buffer[8192];DWORD count=0;
    do{
        if(GetTickCount64()-start>15000){failure=ERROR_WINHTTP_TIMEOUT;goto done;}
        if(!WinHttpReadData(request,buffer,(DWORD)sizeof(buffer),&count)){failure=GetLastError();goto done;}
        if((size_t)count>WEB_BODY_MAX-body->n||!cb_addn(body,buffer,(size_t)count)){failure=ERROR_INSUFFICIENT_BUFFER;goto done;}
    }while(count);
    ok=true;
done:
    if(request)WinHttpCloseHandle(request);if(connection)WinHttpCloseHandle(connection);if(session)WinHttpCloseHandle(session);free(wide);
    if(!ok){if(failure)snprintf(error,cap,"HTTP %ld; WinHTTP error %lu",*status,(unsigned long)failure);else snprintf(error,cap,"HTTP %ld; response rejected",*status);}
    return ok;
#elif defined(MD_WITH_CURL)
    if(curl_global_init(CURL_GLOBAL_DEFAULT)!=CURLE_OK){snprintf(error,cap,"libcurl initialization failed");return false;}
    CURL *c=curl_easy_init();if(!c){curl_global_cleanup();snprintf(error,cap,"libcurl initialization failed");return false;}
    curl_easy_setopt(c,CURLOPT_URL,url);curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,receive);curl_easy_setopt(c,CURLOPT_WRITEDATA,body);
    curl_easy_setopt(c,CURLOPT_USERAGENT,"MiniDora-C-Beta/0.3 (https://github.com/gatchimuchio/MINIDORA-BETA)");
    curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,5L);curl_easy_setopt(c,CURLOPT_TIMEOUT,15L);
    curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,0L);curl_easy_setopt(c,CURLOPT_SSL_VERIFYPEER,1L);curl_easy_setopt(c,CURLOPT_SSL_VERIFYHOST,2L);
    if(local)curl_easy_setopt(c,CURLOPT_NOPROXY,"127.0.0.1");
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(c,CURLOPT_PROTOCOLS_STR,local?"http":"https");
#else
    curl_easy_setopt(c,CURLOPT_PROTOCOLS,local?(long)CURLPROTO_HTTP:(long)CURLPROTO_HTTPS);
#endif
    CURLcode rc=curl_easy_perform(c);curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,status);
    bool ok=rc==CURLE_OK&&*status==200;
    if(!ok)snprintf(error,cap,"HTTP %ld; %s",*status,rc==CURLE_OK?"response rejected":curl_easy_strerror(rc));
    curl_easy_cleanup(c);curl_global_cleanup();return ok;
#else
    (void)body;(void)local;snprintf(error,cap,"network support is not built");return false;
#endif
}
