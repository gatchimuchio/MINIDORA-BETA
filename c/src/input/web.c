#include "web_transport.h"
#include "../common/json.h"
#include "../common/artifact.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char host[MD_WEB_HOST_LIMIT + 1];
    const char *object;
} WebAddress;

static char ascii_lower(char ch)
{
    return ch >= 'A' && ch <= 'Z' ? (char)(ch - 'A' + 'a') : ch;
}

static bool letter(char ch)
{
    char lower = ascii_lower(ch);
    return lower >= 'a' && lower <= 'z';
}

static bool digit(char ch)
{
    return ch >= '0' && ch <= '9';
}

static bool retry_date_pattern(const char *value, size_t size, const char *pattern)
{
    if (size != strlen(pattern)) return false;
    for (size_t i = 0; i < size; ++i) {
        char ch = value[i];
        if (pattern[i] == '#') {
            if (!digit(ch)) return false;
        } else if (pattern[i] == '_') {
            if (ch != ' ' && !digit(ch)) return false;
        } else if (pattern[i] != '*' && ch != pattern[i]) return false;
    }
    return true;
}

static bool retry_date(const char *value, size_t size)
{
    static const char *const days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static const char *const long_days[] = {"Sunday", "Monday", "Tuesday", "Wednesday",
                                            "Thursday", "Friday", "Saturday"};
    static const char *const months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                         "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    size_t day_size = 3u, month;
    if (retry_date_pattern(value,size,"***, ## *** #### ##:##:## GMT")) month = 8u;
    else if (retry_date_pattern(value,size,"*** *** _# ##:##:## ####")) month = 4u;
    else {
        const char *comma = memchr(value,',',size);
        if (!comma) return false;
        day_size = (size_t)(comma-value);
        if (day_size < 6u || day_size > 9u ||
            !retry_date_pattern(comma,size-day_size,", ##-***-## ##:##:## GMT")) return false;
        month = day_size+5u;
    }
    const char *const *names = day_size == 3u ? days : long_days;
    bool day_found = false;
    for (size_t i = 0; i < sizeof days / sizeof days[0]; ++i)
        if (strlen(names[i]) == day_size && !memcmp(value,names[i],day_size)) day_found = true;
    if (!day_found) return false;
    for (size_t i = 0; i < sizeof months / sizeof months[0]; ++i)
        if (!memcmp(value+month,months[i],3u)) return true;
    return false;
}

void md_web_read_retry_header(MdWebResult *result, const char *value, size_t size)
{
    if (result->http_status != 429u && result->http_status != 503u &&
        !md_web_redirect_status(result->http_status)) return;
    if (!value) {
        if (result->http_status == 429u && result->retry_header == MD_WEB_RETRY_UNOBSERVED)
            result->retry_header = MD_WEB_RETRY_MISSING;
        return;
    }
    result->retry_value[0] = '\0';
    if (result->retry_header != MD_WEB_RETRY_UNOBSERVED) {
        result->retry_header = MD_WEB_RETRY_MULTIPLE;
        return;
    }
    while (size && (*value == ' ' || *value == '\t')) { ++value; --size; }
    while (size && (value[size-1u] == ' ' || value[size-1u] == '\t')) --size;
    size_t digits = 0;
    while (digits < size && digit(value[digits])) ++digits;
    if (size && digits == size && size > 12u) {
        result->retry_header = MD_WEB_RETRY_RANGE;
    } else if (size && size < sizeof result->retry_value &&
               (digits == size || retry_date(value,size))) {
        result->retry_header = MD_WEB_RETRY_VALUE;
        memcpy(result->retry_value,value,size);
        result->retry_value[size] = '\0';
    } else {
        result->retry_header = MD_WEB_RETRY_INVALID;
    }
}

static bool host_name(const char *host,size_t length,bool public_host)
{
    if (length < 3 || length > MD_WEB_HOST_LIMIT) return false;
    size_t label = 0, dots = 0;
    bool last_has_letter = false;
    for (size_t i = 0; i < length; ++i) {
        char ch = host[i];
        if (ch == '.') {
            if (label == 0 || host[i - 1] == '-') return false;
            ++dots;
            label = 0;
            last_has_letter = false;
            continue;
        }
        if (!letter(ch) && !digit(ch) && !(ch == '-' && label > 0)) return false;
        if (++label > 63) return false;
        last_has_letter |= letter(ch);
    }
    if (label == 0 || host[length - 1] == '-' || dots == 0 || !last_has_letter) return false;
    if (!public_host) return true;
    const char *top = host + length - label;
    const char *const blocked[] = {
        "local", "localhost", "lan", "home", "internal", "test",
        "invalid", "example", "onion", "arpa"
    };
    for (size_t i = 0; i < sizeof blocked / sizeof blocked[0]; ++i) {
        const char *name = blocked[i];
        if (strlen(name) != label) continue;
        size_t n = 0;
        while (n < label && ascii_lower(top[n]) == name[n]) ++n;
        if (n == label) return false;
    }
    return true;
}

static int hex_digit(char ch)
{
    if (digit(ch)) return ch - '0';
    ch = ascii_lower(ch);
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    return -1;
}

static bool valid_object(const char *object)
{
    for (size_t i = 0; object[i] != '\0'; ++i) {
        char ch = object[i];
        if (ch == '%') {
            if (object[i + 1] == '\0' || object[i + 2] == '\0') return false;
            int high = hex_digit(object[i + 1]), low = hex_digit(object[i + 2]);
            if (high < 0 || low < 0) return false;
            int decoded = 16 * high + low;
            if (decoded < 32 || decoded == 127 || decoded == '\\') return false;
            i += 2;
        } else if (!letter(ch) && !digit(ch) &&
                   strchr("-._~:/?[]@!$&'()*+,;=", ch) == NULL) {
            return false;
        }
    }
    return true;
}

static bool parse_address(const char *url,const char *allowed_host,bool public_host,WebAddress *out)
{
    if (url == NULL || allowed_host == NULL || strlen(url) > MD_WEB_URL_LIMIT ||
        strncmp(url, "https://", 8) != 0) return false;
    const char *host = url + 8;
    const size_t length = strcspn(host, ":/?#");
    if (!host_name(host,length,public_host) || strlen(allowed_host)!=length ||
        !host_name(allowed_host,length,public_host)) return false;
    for (size_t i = 0; i < length; ++i) {
        if (ascii_lower(host[i]) != ascii_lower(allowed_host[i])) return false;
        out->host[i] = ascii_lower(host[i]);
    }
    out->host[length] = '\0';
    const char *object = host + length;
    if (*object == ':') {
        if (strncmp(object, ":443", 4) != 0) return false;
        object += 4;
    }
    if (*object != '\0' && *object != '/' && *object != '?') return false;
    if (!valid_object(object)) return false;
    out->object = object;
    return true;
}

static bool address(const char *url,const char *allowed_host,WebAddress *out)
{
    return parse_address(url,allowed_host,true,out);
}

bool md_web_url_allowed(const char *url, const char *allowed_host)
{
    WebAddress parsed;
    return address(url, allowed_host, &parsed);
}

bool md_web_resource_key(const char *url,char key[MD_WEB_URL_LIMIT + 1])
{
    if (!url || !key || strncmp(url,"https://",8u)) return false;
    const char *name=url+8;
    size_t bytes=strcspn(name,":/?#");
    if (!bytes || bytes>MD_WEB_HOST_LIMIT) return false;
    char host[MD_WEB_HOST_LIMIT+1];
    memcpy(host,name,bytes); host[bytes]='\0';
    WebAddress parsed;
    if (!parse_address(url,host,false,&parsed)) return false;
    const char *separator=parsed.object[0]=='/' ? "" : "/";
    int used=snprintf(key,MD_WEB_URL_LIMIT+1,"https://%s%s%s",parsed.host,separator,parsed.object);
    return used>=0 && (size_t)used<=MD_WEB_URL_LIMIT;
}

bool md_web_redirect_status(unsigned status)
{
    return status==301u || status==302u || status==303u || status==307u || status==308u;
}

static void remove_dot_segments(char *path)
{
    char *read=path, *write=path;
    while (*read && *read!='?') {
        if (!strncmp(read,"/./",3u)) { read+=2; continue; }
        if (!strncmp(read,"/../",4u) || (read[0]=='/' && read[1]=='.' && read[2]=='.' &&
            (!read[3] || read[3]=='?'))) {
            while (write>path && *--write!='/') {}
            read+=3;
            if (*read=='/') continue;
            *write++='/';
            break;
        }
        if (read[0]=='/' && read[1]=='.' && (!read[2] || read[2]=='?')) {
            *write++='/';
            read+=2;
            break;
        }
        *write++=*read++;
        while (*read && *read!='/' && *read!='?') *write++=*read++;
    }
    memmove(write,read,strlen(read)+1u);
}

bool md_web_redirect_url(const char *base,const char *location,char out[MD_WEB_URL_LIMIT+1])
{
    char key[MD_WEB_URL_LIMIT+1], target[MD_WEB_URL_LIMIT+1];
    if (!location || !*location || !md_web_resource_key(base,key)) return false;
    size_t n=strcspn(location,"#");
    size_t prefix=0;
    const char *authority_end=strchr(key+8,'/');
    const char *path_end=authority_end+strcspn(authority_end,"?");
    size_t first=strcspn(location,":/?#");
    if (location[0]=='/' && location[1]=='/') {
        prefix=6u;
    } else if (location[first]==':') {
        if (first!=5u || ascii_lower(location[0])!='h' || ascii_lower(location[1])!='t' ||
            ascii_lower(location[2])!='t' || ascii_lower(location[3])!='p' ||
            ascii_lower(location[4])!='s' || strncmp(location+5,"://",3u)) return false;
        memcpy(target,"https",5u);
        location+=5; n-=5u; prefix=5u;
    } else {
        const char *end=authority_end;
        if (!n || location[0]=='?') end=!n ? key+strlen(key) : path_end;
        else if (location[0]!='/') {
            end=path_end;
            while (end>authority_end && end[-1]!='/') --end;
        }
        prefix=(size_t)(end-key);
    }
    if (prefix+n>MD_WEB_URL_LIMIT) return false;
    if (prefix!=5u) memcpy(target,key,prefix);
    memcpy(target+prefix,location,n);
    target[prefix+n]='\0';
    if (!md_web_resource_key(target,out)) return false;
    remove_dot_segments(strchr(out+8,'/'));
    return true;
}

const char *md_web_result_host(const MdWebResult *result,const char *const *hosts,size_t count)
{
    if (!result->final_url[0]) return NULL;
    for (size_t i=0; i<count; ++i)
        if (md_web_url_allowed(result->final_url,hosts[i])) return hosts[i];
    return NULL;
}

static bool same_object(const char *a, const char *b)
{
    if (*a != '/' && *b == '/') ++b;
    else if (*a == '/' && *b != '/') ++a;
    return strcmp(a, b) == 0;
}

bool md_web_same_resource(const char *a, const char *b, const char *allowed_host)
{
    WebAddress first, second;
    return address(a, allowed_host, &first) && address(b, allowed_host, &second) &&
           same_object(first.object, second.object);
}

bool md_web_media_supported(const char *media_type)
{
    static const char *const supported[] = {
        "text/plain", "application/json", "text/html", "application/atom+xml",
        "application/rss+xml", "application/xml", "text/xml", "application/pdf"
    };
    if (media_type == NULL) return false;
    for (size_t i = 0; i < sizeof supported / sizeof supported[0]; ++i) {
        if (strcmp(media_type, supported[i]) == 0) return true;
    }
    return false;
}

MdWebStatus md_web_transport_failure(MdWebResult *result, MdWebStatus status, const char *stage,
                           unsigned code)
{
    memcpy(result->stage, stage, strlen(stage) + 1);
    result->system_error = code;
    return status;
}

bool md_web_public_ipv4(const unsigned char *p)
{
    return p[0] != 0 && p[0] != 10 && p[0] != 127 && p[0] < 224 &&
           !(p[0] == 100 && p[1] >= 64 && p[1] <= 127) &&
           !(p[0] == 169 && p[1] == 254) &&
           !(p[0] == 172 && p[1] >= 16 && p[1] <= 31) &&
           !(p[0] == 192 && ((p[1] == 0 && (p[2] == 0 || p[2] == 2)) ||
                            (p[1] == 88 && p[2] == 99) || p[1] == 168)) &&
           !(p[0] == 198 && (p[1] == 18 || p[1] == 19 || (p[1] == 51 && p[2] == 100))) &&
           !(p[0] == 203 && p[1] == 0 && p[2] == 113);
}

bool md_web_public_ipv6(const unsigned char *p)
{
    return (p[0] & 0xe0) == 0x20 &&
           !(p[0] == 0x20 && p[1] == 0x01 &&
             (p[2] <= 1 || (p[2] == 0x0d && p[3] == 0xb8))) &&
           !(p[0] == 0x20 && p[1] == 0x02) &&
           !(p[0] == 0x3f && p[1] == 0xff && (p[2] & 0xf0) == 0);
}

bool md_web_entity_text(const char *media_type,const char *body,size_t bytes,bool ascii_only,bool markup)
{
    if (media_type && !strcmp(media_type,"application/pdf")) return body && bytes;
    if (!md_utf8_valid(body, bytes) ||
        (!markup && bytes >= 3 && memcmp(body, "\xef\xbb\xbf", 3) == 0)) return false;
    for (size_t i = 0; i < bytes; ++i) {
        unsigned char ch = (unsigned char)body[i];
        if ((ascii_only && ch >= 128) ||
            (ch < 32 && ch != '\r' && ch != '\n' && ch != '\t')) return false;
        if (ch == 127 || (ch == 0xc2 && i + 1 < bytes &&
                         (unsigned char)body[i + 1] >= 0x80 &&
                         (unsigned char)body[i + 1] <= 0x9f)) return false;
    }
    return true;
}

#ifdef _WIN32
#ifndef UNICODE
#define UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <stdlib.h>
#include <wchar.h>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "bcrypt.lib")

static bool public_peer(const SOCKADDR *peer)
{
    if (peer->sa_family == AF_INET) {
        const SOCKADDR_IN *v4 = (const SOCKADDR_IN *)peer;
        return ntohs(v4->sin_port) == 443 &&
               md_web_public_ipv4((const unsigned char *)&v4->sin_addr);
    }
    if (peer->sa_family == AF_INET6) {
        const SOCKADDR_IN6 *v6 = (const SOCKADDR_IN6 *)peer;
        return ntohs(v6->sin6_port) == 443 && v6->sin6_scope_id == 0 &&
               md_web_public_ipv6((const unsigned char *)&v6->sin6_addr);
    }
    return false;
}

static bool same_peer(const SOCKADDR *a, const SOCKADDR *b)
{
    if (a->sa_family != b->sa_family || !public_peer(a)) return false;
    if (a->sa_family == AF_INET) {
        const SOCKADDR_IN *va = (const SOCKADDR_IN *)a, *vb = (const SOCKADDR_IN *)b;
        return memcmp(&va->sin_addr, &vb->sin_addr, sizeof va->sin_addr) == 0;
    }
    if (a->sa_family == AF_INET6) {
        const SOCKADDR_IN6 *va = (const SOCKADDR_IN6 *)a, *vb = (const SOCKADDR_IN6 *)b;
        return memcmp(&va->sin6_addr, &vb->sin6_addr, sizeof va->sin6_addr) == 0;
    }
    return false;
}

typedef struct {
    OVERLAPPED pending;
    HANDLE ready;
    volatile LONG references;
    int error;
    ADDRINFOEXW hints;
    PADDRINFOEXW addresses;
    wchar_t host[MD_WEB_HOST_LIMIT + 2];
} DnsLookup;

static void release_lookup(DnsLookup *lookup)
{
    if (InterlockedDecrement(&lookup->references) != 0) return;
    if (lookup->addresses != NULL) FreeAddrInfoExW(lookup->addresses);
    (void)CloseHandle(lookup->ready);
    (void)WSACleanup();
    free(lookup);
}

static void CALLBACK dns_complete(DWORD error, DWORD bytes, OVERLAPPED *pending)
{
    (void)bytes;
    DnsLookup *lookup = CONTAINING_RECORD(pending, DnsLookup, pending);
    lookup->error = (int)error;
    (void)SetEvent(lookup->ready);
    release_lookup(lookup);
}

int64_t md_web_monotonic_ms(void)
{
    return (int64_t)GetTickCount64();
}

static MdWebStatus resolve_peer(const wchar_t *host, SOCKADDR_STORAGE *peer,
                               wchar_t ip[INET6_ADDRSTRLEN], ULONGLONG deadline,
                               MdWebResult *result)
{
    WSADATA ws;
    int started = WSAStartup(MAKEWORD(2, 2), &ws);
    if (started != 0) return md_web_transport_failure(result, MD_WEB_UNAVAILABLE, "dns", (unsigned)started);
    DnsLookup *lookup = calloc(1, sizeof *lookup);
    if (lookup == NULL) {
        (void)WSACleanup();
        return md_web_transport_failure(result, MD_WEB_NETWORK, "dns", ERROR_NOT_ENOUGH_MEMORY);
    }
    lookup->ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (lookup->ready == NULL) {
        unsigned error = GetLastError();
        (void)WSACleanup();
        free(lookup);
        return md_web_transport_failure(result, MD_WEB_NETWORK, "dns", error);
    }
    /* DNS owns one reference on WSA_IO_PENDING. A timed-out caller can
       cancel and return while its storage and Winsock remain live. */
    lookup->references = 2;
    size_t name_length = wcslen(host);
    memcpy(lookup->host, host, name_length * sizeof *lookup->host);
    lookup->host[name_length] = L'.';
    lookup->hints.ai_socktype = SOCK_STREAM;
    lookup->hints.ai_protocol = IPPROTO_TCP;
    ULONGLONG now = GetTickCount64();
    if (now >= deadline) {
        release_lookup(lookup);
        release_lookup(lookup);
        return md_web_transport_failure(result, MD_WEB_TIMEOUT, "dns", WAIT_TIMEOUT);
    }
    ULONGLONG dns_deadline = now + WEB_DNS_MS;
    if (dns_deadline > deadline) dns_deadline = deadline;
    HANDLE cancellation = NULL;
    int error = GetAddrInfoExW(lookup->host, L"443", NS_DNS, NULL, &lookup->hints,
                              &lookup->addresses, NULL, &lookup->pending,
                              dns_complete, &cancellation);
    if (error == WSA_IO_PENDING) {
        now = GetTickCount64();
        DWORD waited = now < dns_deadline ?
            WaitForSingleObject(lookup->ready, (DWORD)(dns_deadline - now)) : WAIT_TIMEOUT;
        if (waited == WAIT_OBJECT_0) error = lookup->error;
        else {
            error = waited == WAIT_TIMEOUT ? WSAETIMEDOUT : (int)GetLastError();
            if (cancellation != NULL) (void)GetAddrInfoExCancel(&cancellation);
        }
    } else {
        release_lookup(lookup);
    }
    if (error != 0) {
        release_lookup(lookup);
        return md_web_transport_failure(result, error == WSAETIMEDOUT || error == WSA_E_CANCELLED
                       ? MD_WEB_TIMEOUT : MD_WEB_NETWORK, "dns", (unsigned)error);
    }

    MdWebStatus status = MD_WEB_NETWORK;
    size_t count = 0;
    *peer = (SOCKADDR_STORAGE){0};
    for (PADDRINFOEXW at = lookup->addresses; at != NULL; at = at->ai_next) {
        if (++count > WEB_PEER_LIMIT) {
            status = MD_WEB_LIMIT;
            break;
        }
        size_t needed = at->ai_family == AF_INET ? sizeof(SOCKADDR_IN) :
                        at->ai_family == AF_INET6 ? sizeof(SOCKADDR_IN6) : 0;
        if (needed == 0 || at->ai_addr == NULL || at->ai_addrlen != needed ||
            !public_peer(at->ai_addr)) {
            status = MD_WEB_DENIED;
            break;
        }
        /* Prefer an IPv4 candidate on dual-stack systems. There is no retry
           or change of peer after any public address has been pinned. */
        if (peer->ss_family == 0 ||
            (peer->ss_family == AF_INET6 && at->ai_family == AF_INET)) {
            memcpy(peer, at->ai_addr, needed);
            status = MD_WEB_OK;
        }
    }
    if (status == MD_WEB_OK) {
        const void *bytes = peer->ss_family == AF_INET
            ? (const void *)&((const SOCKADDR_IN *)peer)->sin_addr
            : (const void *)&((const SOCKADDR_IN6 *)peer)->sin6_addr;
        if (InetNtopW(peer->ss_family, bytes, ip, INET6_ADDRSTRLEN) == NULL) {
            status = md_web_transport_failure(result, MD_WEB_NETWORK, "peer", (unsigned)WSAGetLastError());
        }
    } else {
        status = md_web_transport_failure(result, status, "peer", 0);
    }
    release_lookup(lookup);
    return status;
}

typedef struct {
    HANDLE ready;
    volatile LONG references;
    DWORD notification, error, amount;
    char chunk[MD_WEB_BODY_LIMIT + 1];
} WebAsync;

static void async_release(WebAsync *async)
{
    if (async != NULL && InterlockedDecrement(&async->references) == 0) {
        if (async->ready != NULL) (void)CloseHandle(async->ready);
        free(async);
    }
}

static void CALLBACK status_callback(HINTERNET handle, DWORD_PTR context, DWORD status,
                                     void *info, DWORD size)
{
    (void)handle;
    WebAsync *async = (WebAsync *)context;
    if (async == NULL) return;
    if (status == WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING) {
        async_release(async);
        return;
    }
    if (status != WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE &&
        status != WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE &&
        status != WINHTTP_CALLBACK_STATUS_READ_COMPLETE &&
        status != WINHTTP_CALLBACK_STATUS_DATA_AVAILABLE &&
        status != WINHTTP_CALLBACK_STATUS_REQUEST_ERROR) return;
    async->notification = status;
    async->amount = status == WINHTTP_CALLBACK_STATUS_READ_COMPLETE ? size : 0;
    if (status == WINHTTP_CALLBACK_STATUS_DATA_AVAILABLE && info && size == sizeof(DWORD))
        memcpy(&async->amount,info,sizeof(DWORD));
    async->error = ERROR_SUCCESS;
    if (status == WINHTTP_CALLBACK_STATUS_REQUEST_ERROR) {
        async->error = info != NULL && size == sizeof(WINHTTP_ASYNC_RESULT)
            ? ((const WINHTTP_ASYNC_RESULT *)info)->dwError : ERROR_WINHTTP_INTERNAL_ERROR;
    }
    (void)SetEvent(async->ready);
}

static MdWebStatus api_error(DWORD error)
{
    if (error == ERROR_WINHTTP_TIMEOUT) return MD_WEB_TIMEOUT;
    if (error == ERROR_WINHTTP_HEADER_SIZE_OVERFLOW ||
        error == ERROR_WINHTTP_CHUNKED_ENCODING_HEADER_SIZE_OVERFLOW ||
        error == ERROR_WINHTTP_RESPONSE_DRAIN_OVERFLOW) return MD_WEB_LIMIT;
    if (error == ERROR_WINHTTP_CLIENT_AUTH_CERT_NEEDED) return MD_WEB_DENIED;
    return MD_WEB_NETWORK;
}

static MdWebStatus await_operation(WebAsync *async, DWORD expected, ULONGLONG deadline,
                                    const char *stage, MdWebResult *result)
{
    ULONGLONG now = GetTickCount64();
    if (now >= deadline) return md_web_transport_failure(result, MD_WEB_TIMEOUT, "deadline", WAIT_TIMEOUT);
    DWORD waited = WaitForSingleObject(async->ready, (DWORD)(deadline - now));
    if (waited == WAIT_TIMEOUT || GetTickCount64() >= deadline) {
        return md_web_transport_failure(result, MD_WEB_TIMEOUT, stage, WAIT_TIMEOUT);
    }
    if (waited != WAIT_OBJECT_0) return md_web_transport_failure(result, MD_WEB_NETWORK, stage, GetLastError());
    if (async->notification == WINHTTP_CALLBACK_STATUS_REQUEST_ERROR) {
        return md_web_transport_failure(result, api_error(async->error), stage, async->error);
    }
    return async->notification == expected ? MD_WEB_OK :
        md_web_transport_failure(result, MD_WEB_NETWORK, stage, ERROR_WINHTTP_INCORRECT_HANDLE_STATE);
}

static bool request_controls(HINTERNET request, const wchar_t *ip)
{
    DWORD features = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_REDIRECTS |
                     WINHTTP_DISABLE_AUTHENTICATION | WINHTTP_DISABLE_KEEP_ALIVE;
    DWORD auth = WINHTTP_AUTOLOGON_SECURITY_LEVEL_HIGH;
    DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    BOOL reject_credentials = TRUE;
    /* Keep the certificate-name check bound to the originally configured
       DNS hostname while using only the single validated numeric peer. */
    return WinHttpSetOption(request, WINHTTP_OPTION_RESOLUTION_HOSTNAME,
                           (void *)ip, (DWORD)((wcslen(ip) + 1) * sizeof *ip)) &&
           WinHttpSetOption(request, WINHTTP_OPTION_DISABLE_FEATURE, &features, sizeof features) &&
           WinHttpSetOption(request, WINHTTP_OPTION_AUTOLOGON_POLICY, &auth, sizeof auth) &&
           WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof redirect) &&
           WinHttpSetOption(request, WINHTTP_OPTION_REJECT_USERPWD_IN_URL,
                            &reject_credentials, sizeof reject_credentials) &&
           WinHttpSetOption(request, WINHTTP_OPTION_CLIENT_CERT_CONTEXT,
                            WINHTTP_NO_CLIENT_CERT_CONTEXT, 0);
}

typedef enum { WEB_HEADER_MULTIPLE=-2, WEB_HEADER_INVALID=-1, WEB_HEADER_MISSING, WEB_HEADER_FOUND } WebHeader;

/* Keep absent, duplicated and unreadable singleton headers distinguishable. */
static WebHeader one_header(HINTERNET request, DWORD query, wchar_t *value, DWORD capacity,
                            DWORD *required)
{
    DWORD index = 0, size = capacity;
    if (!WinHttpQueryHeaders(request, query, WINHTTP_HEADER_NAME_BY_INDEX,
                             value, &size, &index)) {
        DWORD error = GetLastError();
        if (required && error == ERROR_INSUFFICIENT_BUFFER) *required = size;
        return error == ERROR_WINHTTP_HEADER_NOT_FOUND ? WEB_HEADER_MISSING : WEB_HEADER_INVALID;
    }
    size = 0;
    if (WinHttpQueryHeaders(request, query, WINHTTP_HEADER_NAME_BY_INDEX,
                            NULL, &size, &index)) return WEB_HEADER_MULTIPLE;
    DWORD error = GetLastError();
    if (error == ERROR_INSUFFICIENT_BUFFER) return WEB_HEADER_MULTIPLE;
    return error == ERROR_WINHTTP_HEADER_NOT_FOUND ? WEB_HEADER_FOUND : WEB_HEADER_INVALID;
}

static void capture_retry_header(HINTERNET request, MdWebResult *result)
{
    wchar_t local[128];
    wchar_t *wide = local;
    DWORD required = 0;
    WebHeader header = one_header(request,WINHTTP_QUERY_RETRY_AFTER,wide,sizeof local,&required);
    if (required > sizeof local && required <= (WEB_RESPONSE_LIMIT+1u)*sizeof *wide) {
        wchar_t *larger = malloc(required);
        if (larger) {
            wide = larger;
            header = one_header(request,WINHTTP_QUERY_RETRY_AFTER,wide,required,NULL);
        }
    }
    if (header == WEB_HEADER_FOUND) {
        /* The ASCII view needs one byte per character, so it fits in place. */
        char *value = (char *)wide;
        size_t size = wcslen(wide), i = 0;
        for (; i < size && (unsigned)wide[i] <= 127u; ++i) value[i] = (char)wide[i];
        if (i == size) md_web_read_retry_header(result,value,size);
        else result->retry_header = MD_WEB_RETRY_INVALID;
    } else if (header == WEB_HEADER_MISSING) {
        md_web_read_retry_header(result,NULL,0);
    } else {
        result->retry_header = header == WEB_HEADER_MULTIPLE ? MD_WEB_RETRY_MULTIPLE : MD_WEB_RETRY_INVALID;
    }
    if (wide != local) free(wide);
}

static void capture_location(HINTERNET request, MdWebResult *result)
{
    wchar_t wide[WEB_RESPONSE_LIMIT + 1];
    if (one_header(request, WINHTTP_QUERY_LOCATION, wide, sizeof wide, NULL) != WEB_HEADER_FOUND)
        return;
    /* The ASCII view occupies less space and can be written left to right. */
    char *value = (char *)wide;
    size_t size = wcslen(wide);
    for (size_t i = 0; i < size; ++i) {
        if ((unsigned)wide[i] > 127u) return;
        value[i] = (char)wide[i];
    }
    md_web_capture_location(result, value, size);
}

static wchar_t lower_wide(wchar_t ch)
{
    return ch >= L'A' && ch <= L'Z' ? (wchar_t)(ch - L'A' + L'a') : ch;
}

static void normalize_header(wchar_t *value)
{
    wchar_t *start = value;
    while (*start == L' ' || *start == L'\t') ++start;
    size_t length = wcslen(start);
    while (length != 0 && (start[length - 1] == L' ' || start[length - 1] == L'\t')) --length;
    for (size_t i = 0; i < length; ++i) value[i] = lower_wide(start[i]);
    value[length] = L'\0';
}

static bool media_type(wchar_t *header, char result[MD_WEB_MEDIA_LIMIT + 1],
                       bool *ascii_only)
{
    wchar_t *params = wcschr(header, L';');
    if (params != NULL) *params++ = L'\0';
    normalize_header(header);
    size_t length = wcslen(header);
    if (length > MD_WEB_MEDIA_LIMIT) return false;
    char type[MD_WEB_MEDIA_LIMIT + 1];
    for (size_t i = 0; i <= length; ++i) {
        if (header[i] > 127) return false;
        type[i] = (char)header[i];
    }
    if (!md_web_media_supported(type)) return false;
    if (params != NULL) {
        wchar_t *value = wcschr(params, L'=');
        if (value == NULL) return false;
        *value++ = L'\0';
        normalize_header(params);
        normalize_header(value);
        if (wcscmp(params, L"charset") != 0) return false;
        if (*value == L'"') {
            size_t bytes = wcslen(value);
            if (bytes < 2 || value[bytes - 1] != L'"') return false;
            value[bytes - 1] = L'\0';
            ++value;
        }
        if (wcscmp(value, L"utf-8") != 0) {
            if (wcscmp(value, L"us-ascii") != 0 && wcscmp(value, L"iso-8859-1") != 0) {
                return false;
            }
            *ascii_only = true;
        }
    }
    memcpy(result, type, length + 1);
    return true;
}

static bool set_time(MdWebResult *result)
{
    SYSTEMTIME utc;
    GetSystemTime(&utc);
    int n = snprintf(result->retrieved_at, sizeof result->retrieved_at,
                     "%04u-%02u-%02uT%02u:%02u:%02uZ", (unsigned)utc.wYear,
                     (unsigned)utc.wMonth, (unsigned)utc.wDay, (unsigned)utc.wHour,
                     (unsigned)utc.wMinute, (unsigned)utc.wSecond);
    return n == 20;
}

static MdWebStatus response_headers(HINTERNET request, const WebAddress *expected,
                                    const SOCKADDR_STORAGE *peer, MdWebResult *result,
                                    size_t *expected_size, bool *ascii_only)
{
    WINHTTP_CONNECTION_INFO confirmed = {0};
    confirmed.cbSize = sizeof confirmed;
    DWORD size = sizeof confirmed;
    if (!WinHttpQueryOption(request, WINHTTP_OPTION_CONNECTION_INFO, &confirmed, &size)) {
        return md_web_transport_failure(result, MD_WEB_NETWORK, "peer", GetLastError());
    }
    if (!same_peer((const SOCKADDR *)&confirmed.RemoteAddress, (const SOCKADDR *)peer)) {
        return md_web_transport_failure(result, MD_WEB_DENIED, "peer", 0);
    }
    wchar_t final[MD_WEB_URL_LIMIT + 1];
    size = sizeof final;
    if (!WinHttpQueryOption(request, WINHTTP_OPTION_URL, final, &size)) {
        unsigned error = GetLastError();
        return md_web_transport_failure(result, error == ERROR_INSUFFICIENT_BUFFER ? MD_WEB_LIMIT : MD_WEB_NETWORK,
                       "metadata", error);
    }
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, final, -1, result->final_url,
                             (int)sizeof result->final_url, NULL, NULL)) {
        unsigned error = GetLastError();
        result->final_url[0] = '\0';
        return md_web_transport_failure(result, MD_WEB_INVALID, "metadata", error);
    }
    WebAddress actual;
    if (!address(result->final_url, expected->host, &actual) ||
        !same_object(actual.object, expected->object)) {
        result->final_url[0] = '\0';
        return md_web_transport_failure(result, MD_WEB_DENIED, "metadata", 0);
    }

    DWORD code = 0;
    size = sizeof code;
    if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &code, &size,
                             WINHTTP_NO_HEADER_INDEX)) {
        return md_web_transport_failure(result, MD_WEB_NETWORK, "metadata", GetLastError());
    }
    if (!set_time(result)) return md_web_transport_failure(result, MD_WEB_INVALID, "metadata", 0);
    result->http_status = (unsigned)code;
    if (code >= 300 && code < 400) {
        if (md_web_redirect_status(result->http_status)) {
            capture_location(request, result);
            capture_retry_header(request, result);
        }
        return MD_WEB_REDIRECT;
    }
    if (code == 204 || code == 205) return MD_WEB_EMPTY;
    if (code == 429 || code == 503) capture_retry_header(request,result);
    if (code != 200) return MD_WEB_HTTP;

    wchar_t header[256];
    if (one_header(request, WINHTTP_QUERY_CONTENT_TYPE, header, sizeof header, NULL) != WEB_HEADER_FOUND ||
        !media_type(header, result->media_type, ascii_only)) return MD_WEB_MEDIA;
    const WebHeader encoding = one_header(request, WINHTTP_QUERY_CONTENT_ENCODING, header, sizeof header, NULL);
    if (encoding != WEB_HEADER_MISSING) {
        if (encoding != WEB_HEADER_FOUND) return MD_WEB_MEDIA;
        normalize_header(header);
        if (wcscmp(header, L"identity") != 0) return MD_WEB_MEDIA;
    }
    const WebHeader length = one_header(request, WINHTTP_QUERY_CONTENT_LENGTH, header, sizeof header, NULL);
    if (length < 0) return MD_WEB_INVALID;
    if (length == WEB_HEADER_FOUND) {
        normalize_header(header);
        if (header[0] == L'\0') return MD_WEB_INVALID;
        size_t bytes = 0;
        for (const wchar_t *at = header; *at != L'\0'; ++at) {
            if (*at < L'0' || *at > L'9') return MD_WEB_INVALID;
            bytes = 10 * bytes + (size_t)(*at - L'0');
            if (bytes > result->byte_limit) return MD_WEB_LIMIT;
        }
        *expected_size = bytes;
    }
    return MD_WEB_OK;
}

static MdWebStatus receive_body(HINTERNET request, WebAsync *async, ULONGLONG deadline,
                                 size_t expected, bool ascii_only, MdWebResult *result)
{
    size_t count = 0;
    size_t limit = result->byte_limit;
    char *body = result->extended ? result->extended : result->body;
    while (count <= limit) {
        if (GetTickCount64() >= deadline) {
            return md_web_transport_failure(result, MD_WEB_TIMEOUT, "deadline", WAIT_TIMEOUT);
        }
        size_t capacity_bytes = limit-count;
        DWORD capacity = (DWORD)(capacity_bytes < sizeof async->chunk ? capacity_bytes : sizeof async->chunk);
        BOOL started = capacity ? WinHttpReadData(request,async->chunk,capacity,NULL) :
                                  WinHttpQueryDataAvailable(request,NULL);
        if (!started) {
            unsigned error = GetLastError();
            return md_web_transport_failure(result,api_error(error),"body",error);
        }
        DWORD notification = capacity ? WINHTTP_CALLBACK_STATUS_READ_COMPLETE : WINHTTP_CALLBACK_STATUS_DATA_AVAILABLE;
        MdWebStatus status = await_operation(async,notification,deadline,"body",result);
        if (status != MD_WEB_OK) return status;
        const size_t amount = async->amount;
        if (amount > capacity) return MD_WEB_LIMIT;
        result->bytes_read = count+amount;
        if (amount == 0) {
            if (expected != SIZE_MAX && count != expected) return MD_WEB_INVALID;
            if (count == 0) return MD_WEB_EMPTY;
            bool markup = strcmp(result->media_type, "text/plain") != 0 &&
                          strcmp(result->media_type, "application/json") != 0;
            if (!md_web_entity_text(result->media_type,body,count,ascii_only,markup)) return MD_WEB_INVALID;
            if (!md_web_body_sha256(body, count, result->content_sha256)) {
                return md_web_transport_failure(result, MD_WEB_INVALID, "digest", 0);
            }
            if (!set_time(result)) return md_web_transport_failure(result, MD_WEB_INVALID, "metadata", 0);
            body[count] = '\0';
            if (result->extended && count <= MD_WEB_BODY_LIMIT) memcpy(result->body,body,count+1u);
            result->body_size = count;
            return MD_WEB_OK;
        }
        memcpy(body + count, async->chunk, amount);
        count += amount;
    }
    return MD_WEB_LIMIT;
}

static MdWebStatus request_https(HINTERNET request, const WebAddress *address,
                                  const SOCKADDR_STORAGE *peer, const wchar_t *ip,
                                  ULONGLONG deadline, MdWebResult *result)
{
    if (!request_controls(request, ip)) {
        return md_web_transport_failure(result, MD_WEB_UNAVAILABLE, "request-options", GetLastError());
    }
    WebAsync *async = calloc(1, sizeof *async);
    if (async == NULL) return md_web_transport_failure(result, MD_WEB_NETWORK, "request", ERROR_NOT_ENOUGH_MEMORY);
    async->references = 1;
    async->ready = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (async->ready == NULL ||
        WinHttpSetStatusCallback(request, status_callback,
            WINHTTP_CALLBACK_FLAG_SENDREQUEST_COMPLETE | WINHTTP_CALLBACK_FLAG_HEADERS_AVAILABLE |
            WINHTTP_CALLBACK_FLAG_READ_COMPLETE | WINHTTP_CALLBACK_FLAG_DATA_AVAILABLE | WINHTTP_CALLBACK_FLAG_REQUEST_ERROR |
            WINHTTP_CALLBACK_FLAG_HANDLES, 0) == WINHTTP_INVALID_STATUS_CALLBACK) {
        unsigned error = GetLastError();
        async_release(async);
        return md_web_transport_failure(result, MD_WEB_NETWORK, "request", error);
    }

    DWORD_PTR context = (DWORD_PTR)async;
    (void)InterlockedIncrement(&async->references);
    MdWebStatus status;
    if (!WinHttpSetOption(request, WINHTTP_OPTION_CONTEXT_VALUE, &context, sizeof context)) {
        status = md_web_transport_failure(result, MD_WEB_NETWORK, "request", GetLastError());
        async_release(async);
    } else if (GetTickCount64() >= deadline) {
        status = md_web_transport_failure(result, MD_WEB_TIMEOUT, "deadline", WAIT_TIMEOUT);
    } else if (!WinHttpSendRequest(request, L"Accept-Encoding: identity\r\n", (DWORD)-1,
                                    WINHTTP_NO_REQUEST_DATA, 0, 0, context)) {
        unsigned error = GetLastError();
        status = md_web_transport_failure(result, api_error(error), "send", error);
    } else {
        status = await_operation(async, WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE,
                                 deadline, "send", result);
        if (status == MD_WEB_OK) {
            if (!WinHttpReceiveResponse(request, NULL)) {
                unsigned error = GetLastError();
                status = md_web_transport_failure(result, api_error(error), "headers", error);
            } else {
                status = await_operation(async, WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE,
                                         deadline, "headers", result);
            }
        }
        if (status == MD_WEB_OK) {
            size_t expected = SIZE_MAX;
            bool ascii_only = false;
            status = response_headers(request, address, peer, result, &expected, &ascii_only);
            if (status != MD_WEB_OK && !result->stage[0]) {
                status = md_web_transport_failure(result, status, "metadata", 0);
            }
            if (status == MD_WEB_OK) {
                status = receive_body(request, async, deadline, expected, ascii_only, result);
                if (status != MD_WEB_OK && !result->stage[0]) {
                    status = md_web_transport_failure(result, status, "body", 0);
                }
            }
        }
    }
    async_release(async);
    return status;
}

static MdWebStatus fetch_https(const WebAddress *parsed, MdWebResult *result, unsigned remaining_ms)
{
    ULONGLONG deadline = GetTickCount64() + remaining_ms;
    wchar_t host[MD_WEB_HOST_LIMIT + 1], object[MD_WEB_URL_LIMIT + 2];
    size_t host_length = strlen(parsed->host);
    for (size_t i = 0; i <= host_length; ++i) host[i] = (wchar_t)(unsigned char)parsed->host[i];
    size_t start = *parsed->object == '/' ? 0 : 1;
    if (start != 0) object[0] = L'/';
    size_t object_length = strlen(parsed->object);
    for (size_t i = 0; i <= object_length; ++i) {
        object[start + i] = (wchar_t)(unsigned char)parsed->object[i];
    }

    SOCKADDR_STORAGE peer;
    wchar_t ip[INET6_ADDRSTRLEN];
    MdWebStatus status = resolve_peer(host, &peer, ip, deadline, result);
    HINTERNET session = NULL, connection = NULL, request = NULL;
    if (status == MD_WEB_OK && GetTickCount64() >= deadline) {
        status = md_web_transport_failure(result, MD_WEB_TIMEOUT, "deadline", WAIT_TIMEOUT);
    }
    if (status == MD_WEB_OK) {
        session = WinHttpOpen(L"MiniDora/1.0", WINHTTP_ACCESS_TYPE_NO_PROXY,
                             WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, WINHTTP_FLAG_ASYNC);
        DWORD header_limit = WEB_RESPONSE_LIMIT, drain_limit = MD_WEB_BODY_LIMIT, connect_retries = 1;
        DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
        if (session == NULL ||
            !WinHttpSetTimeouts(session, WEB_DNS_MS, WEB_CONNECT_MS,
                                WEB_IDLE_MS, WEB_IDLE_MS) ||
            !WinHttpSetOption(session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof protocols) ||
            !WinHttpSetOption(session, WINHTTP_OPTION_MAX_RESPONSE_HEADER_SIZE,
                             &header_limit, sizeof header_limit) ||
            !WinHttpSetOption(session, WINHTTP_OPTION_MAX_RESPONSE_DRAIN_SIZE,
                             &drain_limit, sizeof drain_limit) ||
            !WinHttpSetOption(session, WINHTTP_OPTION_CONNECT_RETRIES,
                             &connect_retries, sizeof connect_retries)) {
            status = md_web_transport_failure(result, MD_WEB_UNAVAILABLE, "session", GetLastError());
        } else {
            connection = WinHttpConnect(session, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
            if (connection != NULL) {
                const wchar_t *accept[] = {L"text/plain", L"application/json", L"text/html",L"application/pdf",
                                            L"application/atom+xml", L"application/rss+xml", NULL};
                request = WinHttpOpenRequest(connection, L"GET", object, NULL,
                                             WINHTTP_NO_REFERER, accept,
                                             WINHTTP_FLAG_SECURE | WINHTTP_FLAG_ESCAPE_DISABLE |
                                             WINHTTP_FLAG_ESCAPE_DISABLE_QUERY);
            }
            if (request != NULL) {
                status = request_https(request, parsed, &peer, ip, deadline, result);
            } else {
                unsigned error = GetLastError();
                status = md_web_transport_failure(result, api_error(error), connection ? "request" : "connect", error);
            }
        }
    }
    if (request != NULL) (void)WinHttpCloseHandle(request);
    if (connection != NULL) (void)WinHttpCloseHandle(connection);
    if (session != NULL) (void)WinHttpCloseHandle(session);
    return status;
}
#endif

#if !defined(_WIN32) && !defined(MD_USE_LIBCURL)
int64_t md_web_monotonic_ms(void)
{
    return -1;
}
#endif

bool md_web_body_sha256(const char *body, size_t n, char out[65])
{
    return n <= MD_WEB_ENTITY_LIMIT && md_artifact_sha256(body,n,out);
}

void md_web_capture_location(MdWebResult *result, const char *value, size_t size)
{
    while (size && (*value == ' ' || *value == '\t')) { ++value; --size; }
    while (size && (value[size-1u] == ' ' || value[size-1u] == '\t')) --size;
    if (!size || size > MD_WEB_URL_LIMIT) return;
    for (size_t i = 0; i < size; ++i) {
        unsigned char c = (unsigned char)value[i];
        if (c <= 32u || c >= 127u || c == '\\') return;
    }
    memcpy(result->location, value, size);
    result->location[size] = '\0';
}

MdWebStatus md_web_fetch_limited(const char *url, const char *allowed_host, MdWebResult *out,
                                char *workspace, size_t byte_limit, unsigned remaining_ms)
{
    if (out == NULL) return MD_WEB_INVALID;
    *out = (MdWebResult){0};
    if (!byte_limit || byte_limit > (workspace ? MD_WEB_ENTITY_LIMIT : MD_WEB_BODY_LIMIT)) return MD_WEB_INVALID;
    out->extended = workspace;
    out->byte_limit = byte_limit;
    WebAddress parsed;
    MdWebStatus status;
    if (!address(url, allowed_host, &parsed)) {
        status = md_web_transport_failure(out, MD_WEB_DENIED, "authority", 0);
    } else if (!remaining_ms) {
        status = md_web_transport_failure(out, MD_WEB_TIMEOUT, "deadline", 0);
    } else {
        if (remaining_ms > MD_WEB_TOTAL_MS) remaining_ms = MD_WEB_TOTAL_MS;
#ifdef _WIN32
        status = fetch_https(&parsed, out, remaining_ms);
#elif defined(MD_USE_LIBCURL)
        status = md_web_posix_fetch(url,parsed.host,out,remaining_ms);
#else
        status = md_web_transport_failure(out, MD_WEB_UNAVAILABLE, "platform", 0);
#endif
    }
    if (status != MD_WEB_OK) {
        memset(out->body, 0, sizeof out->body);
        out->body_size = 0;
        out->content_sha256[0] = '\0';
    }
    const bool redirect = status == MD_WEB_REDIRECT && md_web_redirect_status(out->http_status);
    if (!redirect) out->location[0] = '\0';
    if (!redirect && (status != MD_WEB_HTTP || (out->http_status != 429u && out->http_status != 503u))) {
        out->retry_header = MD_WEB_RETRY_UNOBSERVED;
        out->retry_value[0] = '\0';
    }
    out->status = status;
    return status;
}

MdWebStatus md_web_fetch_extended(const char *url, const char *allowed_host, MdWebResult *out,
                                  char *workspace, size_t byte_limit)
{
    return md_web_fetch_limited(url, allowed_host, out, workspace, byte_limit, MD_WEB_TOTAL_MS);
}

MdWebStatus md_web_fetch(const char *url, const char *allowed_host, MdWebResult *out)
{
    return md_web_fetch_extended(url,allowed_host,out,NULL,MD_WEB_BODY_LIMIT);
}
