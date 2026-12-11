#define _POSIX_C_SOURCE 200809L
#include "web_transport.h"

#include <arpa/inet.h>
#include <curl/curl.h>
#include <errno.h>
#include <netdb.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

typedef struct {
    int family;
    unsigned char address[16];
    MdWebStatus status;
    unsigned error;
} Peer;

int64_t md_web_monotonic_ms(void) {
    struct timespec now;
    return clock_gettime(CLOCK_MONOTONIC,&now) ? -1 :
           (int64_t)now.tv_sec*1000 + now.tv_nsec/1000000;
}

static bool utc_stamp(char stamp[21]) {
    time_t now = time(NULL);
    struct tm utc;
    return now != (time_t)-1 && gmtime_r(&now,&utc) && strftime(stamp,21,"%Y-%m-%dT%H:%M:%SZ",&utc)==20;
}

static Peer select_peer(const char *host) {
    struct addrinfo hints = {0}, *addresses = NULL;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    hints.ai_flags = AI_NUMERICSERV;
    int error = getaddrinfo(host,"443",&hints,&addresses);
    Peer result = {.status=MD_WEB_NETWORK,.error=(unsigned)error};
    if (error) return result;
    size_t count = 0;
    for (const struct addrinfo *item = addresses; item; item=item->ai_next) {
        if (++count > WEB_PEER_LIMIT) { result.status=MD_WEB_LIMIT; break; }
        const unsigned char *raw=NULL;
        size_t bytes=0;
        if (item->ai_addr && item->ai_family==AF_INET && item->ai_addrlen==sizeof(struct sockaddr_in)) {
            const struct sockaddr_in *p=(const struct sockaddr_in *)item->ai_addr;
            raw=(const unsigned char *)&p->sin_addr;
            if (ntohs(p->sin_port)==443 && md_web_public_ipv4(raw)) bytes=4;
        } else if (item->ai_addr && item->ai_family==AF_INET6 && item->ai_addrlen==sizeof(struct sockaddr_in6)) {
            const struct sockaddr_in6 *p=(const struct sockaddr_in6 *)item->ai_addr;
            raw=(const unsigned char *)&p->sin6_addr;
            if (ntohs(p->sin6_port)==443 && !p->sin6_scope_id && md_web_public_ipv6(raw)) bytes=16;
        }
        if (!bytes) { result.status=MD_WEB_DENIED; break; }
        if (!result.family || (result.family==AF_INET6 && item->ai_family==AF_INET)) {
            result.family=item->ai_family;
            memcpy(result.address,raw,bytes);
            result.status=MD_WEB_OK;
        }
    }
    freeaddrinfo(addresses);
    return result;
}

/* The resolver owns its buffers even if an NSS backend outlives the deadline.
   A bounded number of outstanding lookups may finish after the caller returns. */
typedef struct {
    pthread_mutex_t lock;
    pthread_cond_t ready;
    char host[MD_WEB_HOST_LIMIT+1];
    Peer peer;
    bool done, abandoned;
} Lookup;

static atomic_uint lookups;
static void free_lookup(Lookup *job) {
    pthread_cond_destroy(&job->ready);
    pthread_mutex_destroy(&job->lock);
    free(job);
}

static void *lookup_worker(void *context) {
    Lookup *job=context;
    Peer result=select_peer(job->host);
    pthread_mutex_lock(&job->lock);
    job->peer=result;
    job->done=true;
    bool abandoned=job->abandoned;
    pthread_cond_signal(&job->ready);
    pthread_mutex_unlock(&job->lock);
    if (abandoned) free_lookup(job);
    atomic_fetch_sub(&lookups,1u);
    return NULL;
}

static Peer resolve_peer(const char *host, int64_t end_ms) {
    Peer failed={.status=MD_WEB_UNAVAILABLE};
    if (atomic_fetch_add(&lookups,1u)>=8u) {
        atomic_fetch_sub(&lookups,1u);
        failed.status=MD_WEB_LIMIT;
        return failed;
    }
    Lookup *job=calloc(1,sizeof *job);
    pthread_condattr_t attributes;
    pthread_attr_t thread_attributes;
    pthread_t thread;
    struct timespec deadline;
    int error=ENOMEM;
    if (!job) goto leave;
    if ((error=pthread_mutex_init(&job->lock,NULL))!=0) goto release;
    if ((error=pthread_condattr_init(&attributes))!=0) goto mutex;
    error=pthread_condattr_setclock(&attributes,CLOCK_MONOTONIC);
    if (!error) error=pthread_cond_init(&job->ready,&attributes);
    pthread_condattr_destroy(&attributes);
    if (error) goto mutex;
    int64_t now = md_web_monotonic_ms();
    if (now < 0 || now >= end_ms) {
        error = now < 0 ? errno : ETIMEDOUT;
        if (now >= end_ms) failed.status=MD_WEB_TIMEOUT;
        goto condition;
    }
    int64_t dns_end = now + WEB_DNS_MS;
    if (dns_end > end_ms) dns_end=end_ms;
    deadline.tv_sec=(time_t)(dns_end/1000);
    deadline.tv_nsec=(long)(dns_end%1000)*1000000L;
    memcpy(job->host,host,strlen(host)+1);
    error=pthread_attr_init(&thread_attributes);
    if (error) goto condition;
    error=pthread_attr_setdetachstate(&thread_attributes,PTHREAD_CREATE_DETACHED);
    if (!error) error=pthread_create(&thread,&thread_attributes,lookup_worker,job);
    pthread_attr_destroy(&thread_attributes);
    if (error) goto condition;
    pthread_mutex_lock(&job->lock);
    while (!job->done && !error) error=pthread_cond_timedwait(&job->ready,&job->lock,&deadline);
    bool completed=job->done;
    if (completed) failed=job->peer;
    else {
        job->abandoned=true;
        failed.status=error==ETIMEDOUT ? MD_WEB_TIMEOUT : MD_WEB_NETWORK;
        failed.error=(unsigned)error;
    }
    pthread_mutex_unlock(&job->lock);
    if (completed) free_lookup(job);
    return failed;
condition:
    pthread_cond_destroy(&job->ready);
mutex:
    pthread_mutex_destroy(&job->lock);
release:
    free(job);
leave:
    atomic_fetch_sub(&lookups,1u);
    failed.error=(unsigned)error;
    return failed;
}

typedef struct {
    CURL *curl;
    const char *url, *host;
    Peer peer;
    MdWebResult *result;
    size_t headers, expected;
    int64_t last_body;
    unsigned code;
    bool have_type, have_length, have_encoding, have_location, ascii_only, body_ready;
    MdWebStatus status;
} Transfer;

static MdWebStatus verify_endpoint(Transfer *t) {
    char *ip=NULL, *effective=NULL;
    long port=0;
    unsigned char actual[16];
    if (curl_easy_getinfo(t->curl,CURLINFO_PRIMARY_IP,&ip)!=CURLE_OK || !ip ||
        curl_easy_getinfo(t->curl,CURLINFO_PRIMARY_PORT,&port)!=CURLE_OK || port!=443 ||
        inet_pton(t->peer.family,ip,actual)!=1 ||
        memcmp(actual,t->peer.address,t->peer.family==AF_INET ? 4u : 16u))
        return md_web_transport_failure(t->result,MD_WEB_DENIED,"peer",0);
    if (curl_easy_getinfo(t->curl,CURLINFO_EFFECTIVE_URL,&effective)!=CURLE_OK || !effective ||
        strlen(effective)>MD_WEB_URL_LIMIT || !md_web_same_resource(t->url,effective,t->host))
        return md_web_transport_failure(t->result,MD_WEB_DENIED,"metadata",0);
    memcpy(t->result->final_url,effective,strlen(effective)+1);
    return MD_WEB_OK;
}

static char *trim_value(char *text) {
    while (*text==' ' || *text=='\t') ++text;
    size_t n=strlen(text);
    while (n && (text[n-1]==' ' || text[n-1]=='\t')) text[--n]='\0';
    return text;
}

static bool read_type(Transfer *t, char *value) {
    if (t->have_type) return false;
    t->have_type=true;
    char *params=strchr(value,';');
    if (params) {
        *params++='\0';
        char *eq=strchr(params,'=');
        if (!eq) return false;
        *eq++='\0';
        if (strcasecmp(trim_value(params),"charset")) return false;
        eq=trim_value(eq);
        size_t n=strlen(eq);
        if (n>=2 && eq[0]=='"' && eq[n-1]=='"') { eq[n-1]='\0'; ++eq; }
        if (strcasecmp(eq,"utf-8")) {
            if (strcasecmp(eq,"us-ascii") && strcasecmp(eq,"iso-8859-1")) return false;
            t->ascii_only=true;
        }
    }
    value=trim_value(value);
    for (char *p=value; *p; ++p) if (*p>='A' && *p<='Z') *p=(char)(*p+('a'-'A'));
    if (!md_web_media_supported(value)) return false;
    memcpy(t->result->media_type,value,strlen(value)+1);
    return true;
}

static MdWebStatus header_line(Transfer *t, const char *line, size_t size) {
    if (size > WEB_RESPONSE_LIMIT-t->headers) return MD_WEB_LIMIT;
    t->headers+=size;
    if (size<2 || memcmp(line+size-2,"\r\n",2) || memchr(line,'\0',size)) return MD_WEB_INVALID;
    size-=2;
    if (size>=5 && !memcmp(line,"HTTP/",5)) {
        const char *space=memchr(line,' ',size);
        if (!space || (size_t)(line+size-space)<4u ||
            space[1]<'1' || space[1]>'5' || space[2]<'0' || space[2]>'9' || space[3]<'0' || space[3]>'9' ||
            ((size_t)(line+size-space)>4u && space[4]!=' ')) return MD_WEB_INVALID;
        t->code=(unsigned)(space[1]-'0')*100u+(unsigned)(space[2]-'0')*10u+(unsigned)(space[3]-'0');
        if (t->code<200) return t->code==101 ? MD_WEB_INVALID : MD_WEB_OK;
        MdWebStatus endpoint=verify_endpoint(t);
        if (endpoint!=MD_WEB_OK) return endpoint;
        t->result->http_status=t->code;
        if (!utc_stamp(t->result->retrieved_at)) return MD_WEB_INVALID;
        if (t->code>=300 && t->code<400)
            return md_web_redirect_status(t->code) ? MD_WEB_OK : MD_WEB_REDIRECT;
        return t->code==200 || t->code==429 || t->code==503 ? MD_WEB_OK : MD_WEB_HTTP;
    }
    if (t->code<200) return MD_WEB_OK;
    bool retry_status=t->code==429 || t->code==503;
    bool redirect=md_web_redirect_status(t->code);
    if (!size) {
        if (retry_status || redirect) {
            if (!utc_stamp(t->result->retrieved_at)) return MD_WEB_INVALID;
            md_web_read_retry_header(t->result,NULL,0);
            return redirect ? MD_WEB_REDIRECT : MD_WEB_HTTP;
        }
        if (!t->have_type) return MD_WEB_MEDIA;
        t->body_ready=true;
        return MD_WEB_OK;
    }
    if (t->body_ready) return MD_WEB_OK; /* Ignore transfer trailers as response metadata. */
    const char *colon=memchr(line,':',size);
    if (!colon || colon==line || line[0]==' ' || line[0]=='\t') return MD_WEB_INVALID;
    size_t key=(size_t)(colon-line);
    if (redirect && key==8u && !strncasecmp(line,"Location",8)) {
        if (t->have_location) t->result->location[0]='\0';
        else md_web_capture_location(t->result,colon+1,size-key-1u);
        t->have_location=true;
        return MD_WEB_OK;
    }
    if (retry_status || redirect) {
        if (key==11 && !strncasecmp(line,"Retry-After",11))
            md_web_read_retry_header(t->result,colon+1,size-key-1u);
        return MD_WEB_OK;
    }
    bool type=key==12 && !strncasecmp(line,"Content-Type",12);
    bool length=key==14 && !strncasecmp(line,"Content-Length",14);
    bool encoding=key==16 && !strncasecmp(line,"Content-Encoding",16);
    if (!type && !length && !encoding) return MD_WEB_OK;
    size_t bytes=size-key-1;
    char buf[256];
    if (bytes>=sizeof buf) return MD_WEB_LIMIT;
    memcpy(buf,colon+1,bytes); buf[bytes]='\0';
    char *v=trim_value(buf);
    if (type) return read_type(t,v) ? MD_WEB_OK : MD_WEB_MEDIA;
    if (encoding) {
        if (t->have_encoding || strcasecmp(v,"identity")) return MD_WEB_MEDIA;
        t->have_encoding=true;
    } else {
        if (t->have_length || !*v) return MD_WEB_INVALID;
        t->have_length=true;
        for (; *v; ++v) {
            if (*v<'0' || *v>'9') return MD_WEB_INVALID;
            t->expected=t->expected*10u+(size_t)(*v-'0');
            if (t->expected>t->result->byte_limit) return MD_WEB_LIMIT;
        }
    }
    return MD_WEB_OK;
}

static size_t receive_header(char *data, size_t unit, size_t count, void *context) {
    Transfer *t=context;
    if (unit!=1 || t->status!=MD_WEB_OK) return 0;
    t->status=header_line(t,data,count);
    t->last_body=md_web_monotonic_ms();
    return t->status==MD_WEB_OK ? count : 0;
}

static size_t receive_body(char *data, size_t unit, size_t count, void *context) {
    Transfer *t=context;
    MdWebResult *r=t->result;
    if (unit!=1 || !t->body_ready || t->status!=MD_WEB_OK) return 0;
    /* Keep the size gate on the entity. A libcurl Content-Length gate can
       abort a failed response before its last header has been observed. */
    size_t available=r->byte_limit-r->bytes_read;
    size_t accepted=count<available ? count : available;
    char *body=r->extended ? r->extended : r->body;
    memcpy(body+r->bytes_read,data,accepted);
    r->bytes_read+=accepted;
    t->last_body=md_web_monotonic_ms();
    if (accepted!=count) {
        t->status=md_web_transport_failure(r,MD_WEB_LIMIT,"body",0);
        return 0;
    }
    return count;
}

static int transfer_progress(void *context, curl_off_t dl, curl_off_t now, curl_off_t ul, curl_off_t sent) {
    Transfer *t=context;
    (void)dl; (void)now; (void)ul; (void)sent;
    if (t->body_ready && md_web_monotonic_ms()-t->last_body>=WEB_IDLE_MS) {
        t->status=md_web_transport_failure(t->result,MD_WEB_TIMEOUT,"body",0);
        return 1;
    }
    return 0;
}

static pthread_once_t curl_once=PTHREAD_ONCE_INIT;
static CURLcode curl_ready;
static void initialize_curl(void) { curl_ready=curl_global_init(CURL_GLOBAL_DEFAULT); }

static MdWebStatus acquire(Transfer *t, const char *binding, long remaining_ms) {
    struct curl_slist *pin=curl_slist_append(NULL,binding);
    if (!pin) return MD_WEB_UNAVAILABLE;
    CURLcode code=CURLE_OK;
#define OPTION(key,value) do { code=curl_easy_setopt(t->curl,key,value); if (code!=CURLE_OK) goto done; } while (0)
    OPTION(CURLOPT_URL,t->url);
    OPTION(CURLOPT_RESOLVE,pin);
    OPTION(CURLOPT_PROXY,"");
    OPTION(CURLOPT_NOPROXY,"*");
    OPTION(CURLOPT_NETRC,(long)CURL_NETRC_IGNORED);
    OPTION(CURLOPT_PROTOCOLS_STR,"https");
    OPTION(CURLOPT_FOLLOWLOCATION,0L);
    OPTION(CURLOPT_SSL_VERIFYPEER,1L);
    OPTION(CURLOPT_SSL_VERIFYHOST,2L);
    OPTION(CURLOPT_SSLVERSION,(long)CURL_SSLVERSION_TLSv1_2);
    OPTION(CURLOPT_HTTP_VERSION,(long)CURL_HTTP_VERSION_1_1);
    OPTION(CURLOPT_HTTP_CONTENT_DECODING,0L);
    OPTION(CURLOPT_PATH_AS_IS,1L);
    OPTION(CURLOPT_NOSIGNAL,1L);
    long connect_ms=remaining_ms < WEB_CONNECT_MS ? remaining_ms : WEB_CONNECT_MS;
    OPTION(CURLOPT_CONNECTTIMEOUT_MS,connect_ms);
    OPTION(CURLOPT_TIMEOUT_MS,remaining_ms);
    OPTION(CURLOPT_USERAGENT,"MINIDORA-C/1");
    OPTION(CURLOPT_HEADERFUNCTION,receive_header);
    OPTION(CURLOPT_HEADERDATA,t);
    OPTION(CURLOPT_WRITEFUNCTION,receive_body);
    OPTION(CURLOPT_WRITEDATA,t);
    OPTION(CURLOPT_NOPROGRESS,0L);
    OPTION(CURLOPT_XFERINFOFUNCTION,transfer_progress);
    OPTION(CURLOPT_XFERINFODATA,t);
    code=curl_easy_perform(t->curl);
done:
#undef OPTION
    curl_slist_free_all(pin);
    if (t->status!=MD_WEB_OK) return t->status;
    if (code==CURLE_OPERATION_TIMEDOUT) return md_web_transport_failure(t->result,MD_WEB_TIMEOUT,"deadline",(unsigned)code);
    if (code!=CURLE_OK) {
        const char *stage="request";
        if (code==CURLE_COULDNT_CONNECT || code==CURLE_PEER_FAILED_VERIFICATION ||
            code==CURLE_SSL_CONNECT_ERROR || code==CURLE_SSL_CACERT_BADFILE) stage="connect";
        else if (code==CURLE_RECV_ERROR || code==CURLE_PARTIAL_FILE || code==CURLE_GOT_NOTHING)
            stage=t->body_ready ? "body" : "headers";
        else if (code==CURLE_UNKNOWN_OPTION || code==CURLE_NOT_BUILT_IN)
            return md_web_transport_failure(t->result,MD_WEB_UNAVAILABLE,"request-options",(unsigned)code);
        return md_web_transport_failure(t->result,MD_WEB_NETWORK,stage,(unsigned)code);
    }
    MdWebStatus endpoint=verify_endpoint(t);
    if (endpoint!=MD_WEB_OK) return endpoint;
    MdWebResult *r=t->result;
    if (!t->body_ready || (t->have_length && r->bytes_read!=t->expected)) return MD_WEB_INVALID;
    if (!r->bytes_read) return MD_WEB_EMPTY;
    char *body=r->extended ? r->extended : r->body;
    bool markup=strcmp(r->media_type,"text/plain") && strcmp(r->media_type,"application/json");
    if (!md_web_entity_text(r->media_type,body,r->bytes_read,t->ascii_only,markup) ||
        !md_web_body_sha256(body,r->bytes_read,r->content_sha256)) return MD_WEB_INVALID;
    if (!utc_stamp(r->retrieved_at)) return MD_WEB_INVALID;
    r->body_size=r->bytes_read; body[r->body_size]='\0';
    if (r->extended && r->body_size<=MD_WEB_BODY_LIMIT) memcpy(r->body,body,r->body_size+1);
    return MD_WEB_OK;
}

MdWebStatus md_web_posix_fetch(const char *url, const char *host, MdWebResult *result,
                              unsigned remaining_ms) {
    int64_t started=md_web_monotonic_ms();
    if (started<0) return md_web_transport_failure(result,MD_WEB_UNAVAILABLE,"session",0);
    int64_t deadline=started+remaining_ms;
    Peer peer=resolve_peer(host,deadline);
    if (peer.status!=MD_WEB_OK) return md_web_transport_failure(result,peer.status,"dns",peer.error);
    char address[INET6_ADDRSTRLEN], binding[MD_WEB_HOST_LIMIT+INET6_ADDRSTRLEN+10];
    if (!inet_ntop(peer.family,peer.address,address,sizeof address)) return MD_WEB_INVALID;
    int n=snprintf(binding,sizeof binding,peer.family==AF_INET ? "%s:443:%s" : "%s:443:[%s]",host,address);
    if (n<1 || (size_t)n>=sizeof binding) return MD_WEB_INVALID;
    pthread_once(&curl_once,initialize_curl);
    if (curl_ready!=CURLE_OK) return md_web_transport_failure(result,MD_WEB_UNAVAILABLE,"session",(unsigned)curl_ready);
    const curl_version_info_data *version=curl_version_info(CURLVERSION_NOW);
    if (!version || version->version_num<0x080500 || !(version->features&CURL_VERSION_SSL))
        return md_web_transport_failure(result,MD_WEB_UNAVAILABLE,"session",0);
    CURL *curl=curl_easy_init();
    if (!curl) return MD_WEB_UNAVAILABLE;
    int64_t now=md_web_monotonic_ms();
    Transfer t={.curl=curl,.url=url,.host=host,.result=result,.peer=peer};
    MdWebStatus status=now<0 || now>=deadline ?
        md_web_transport_failure(result,MD_WEB_TIMEOUT,"deadline",0) : acquire(&t,binding,(long)(deadline-now));
    curl_easy_cleanup(curl);
    return status;
}
