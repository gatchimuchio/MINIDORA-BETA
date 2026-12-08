#include "web_query.h"
#include "../input/web_catalog.h"

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char *string_value(const MdJson *j, int object, const char *name) {
    int i = md_json_get(j,object,name);
    if (i < 0 || j->nodes[i].kind != MD_JSON_STRING || !j->nodes[i].text_len ||
        memchr(j->nodes[i].text,'\0',j->nodes[i].text_len)) return NULL;
    return j->nodes[i].text;
}

static size_t fields(const MdJson *j, int node) {
    if (node < 0 || j->nodes[node].kind != MD_JSON_OBJECT) return 0;
    size_t n = 0;
    for (int i = j->nodes[node].child; i >= 0; i = j->nodes[i].next) ++n;
    return n;
}

static bool unsigned_value(const MdJson *j, int node, unsigned max, unsigned *out) {
    if (node < 0 || j->nodes[node].kind != MD_JSON_NUMBER) return false;
    unsigned total = 0;
    for (size_t i = 0; i < j->nodes[node].text_len; ++i) {
        char c = j->nodes[node].text[i];
        if (c < '0' || c > '9') return false;
        unsigned digit = (unsigned)(c-'0');
        if (digit > max || total > (max-digit)/10u) return false;
        total = 10u*total+digit;
    }
    *out = total;
    return true;
}

bool md_web_operation(const char *name) {
    return name && (!strcmp(name,"ウェブ取得") || !strcmp(name,"ウェブ候補探索") ||
                    !strcmp(name,"書誌候補探索"));
}

bool md_web_query_read(const MdJson *j, int op, MdWebQuery *q) {
    *q = (MdWebQuery){0};
    const char *operation = string_value(j,op,"演算");
    if (!md_web_operation(operation)) return false;
    q->mode = !strcmp(operation,"書誌候補探索") ? MD_WEB_CATALOG :
              !strcmp(operation,"ウェブ候補探索") ? MD_WEB_DISCOVERY : MD_WEB_SOURCE;
    int url = md_json_get(j,op,"URL"), choice = md_json_get(j,op,"候補選択");
    int next = md_json_get(j,op,"続行"), previous = md_json_get(j,op,"前回判断ID");
    int reuse = md_json_get(j,op,"既取得可"), age = md_json_get(j,op,"鮮度秒");
    if (next >= 0) {
        if (q->mode != MD_WEB_SOURCE || j->nodes[next].kind != MD_JSON_TRUE ||
            fields(j,op) != 2u+(previous >= 0 ? 1u : 0u)) return false;
        q->next_direct = true;
        if (previous < 0) return true;
        q->previous_id = string_value(j,op,"前回判断ID");
        return q->previous_id && md_identifier(q->previous_id,strlen(q->previous_id));
    }
    if ((url >= 0) == (choice >= 0) ||
        fields(j,op) != 2u+(reuse >= 0 ? 1u : 0u)+(age >= 0 ? 1u : 0u)) return false;
    if (choice >= 0) {
        if (q->mode != MD_WEB_SOURCE || fields(j,choice) != 2) return false;
        q->index_id = string_value(j,choice,"作用ID");
        int latest = md_json_get(j,choice,"直近");
        q->latest_catalog = latest >= 0 && j->nodes[latest].kind == MD_JSON_TRUE;
        if (!!q->index_id == q->latest_catalog ||
            (q->index_id && !md_identifier(q->index_id,strlen(q->index_id))) ||
            !unsigned_value(j,md_json_get(j,choice,"番号"),8,&q->candidate) || !q->candidate) return false;
    } else {
        q->url = string_value(j,op,"URL");
        if (!q->url || strlen(q->url) > MD_DOCUMENT_SOURCE_LIMIT ||
            (q->mode == MD_WEB_CATALOG && !md_web_catalog_url(q->url))) return false;
    }
    if (reuse >= 0) {
        if (q->mode != MD_WEB_SOURCE ||
            (j->nodes[reuse].kind != MD_JSON_TRUE && j->nodes[reuse].kind != MD_JSON_FALSE)) return false;
        q->reuse = j->nodes[reuse].kind == MD_JSON_TRUE;
    }
    q->has_age = age >= 0;
    return !q->has_age || (q->reuse && unsigned_value(j,age,604800,&q->maximum_age));
}

static bool leap(unsigned year) {
    return year % 4u == 0 && (year % 100u != 0 || year % 400u == 0);
}

static unsigned pair(const char *s) {
    return 10u*(unsigned)(s[0]-'0')+(unsigned)(s[1]-'0');
}

static bool timestamp(const char *s, int64_t *out) {
    if (!s || strlen(s) != 20) return false;
    const char *pattern = "0000-00-00T00:00:00Z";
    for (size_t i = 0; i < 20; ++i)
        if (pattern[i] == '0' ? (s[i] < '0' || s[i] > '9') : s[i] != pattern[i]) return false;
    unsigned year = 100u*pair(s)+pair(s+2), month = pair(s+5), day = pair(s+8);
    unsigned hours = pair(s+11), minutes = pair(s+14), seconds = pair(s+17);
    if (!year || !month || month > 12 || !day || hours > 23 || minutes > 59 || seconds > 59)
        return false;
    const unsigned days_per_month[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (day > days_per_month[month-1]+(month == 2 && leap(year) ? 1u : 0u)) return false;
    unsigned years = year-1;
    int64_t days = ((int64_t)year-1970)*365 +
                   (int64_t)(years/4u-years/100u+years/400u)-477;
    for (unsigned at = 1; at < month; ++at) days += days_per_month[at-1];
    if (month > 2 && leap(year)) ++days;
    *out = (days+day-1)*86400 + (int64_t)hours*3600 + (int64_t)minutes*60+seconds;
    return true;
}

bool md_web_unix_seconds(const char *stamp, int64_t *seconds) {
    return timestamp(stamp,seconds) && *seconds >= 0;
}

static unsigned month_number(const char *name)
{
    static const char *const months[] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
    for (unsigned i = 0; i < sizeof months / sizeof months[0]; ++i)
        if (!memcmp(name,months[i],3)) return i+1u;
    return 0;
}

static bool retry_http_date(const char *value, int64_t *seconds)
{
    if (strlen(value) != 29u || memcmp(value+3,", ",2) || value[7] != ' ' ||
        value[11] != ' ' || value[16] != ' ' || strcmp(value+25," GMT")) return false;
    unsigned month = month_number(value+8);
    if (!month) return false;
    char iso[21];
    int n = snprintf(iso,sizeof iso,"%.4s-%02u-%.2sT%.8sZ",value+12,month,value+5,value+17);
    if (n != 20 || !timestamp(iso,seconds)) return false;
    static const char *const weekdays[] = {"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};
    int64_t days = *seconds/86400 - (*seconds%86400 < 0 ? 1 : 0);
    return !memcmp(value,weekdays[((days+4)%7+7)%7],3);
}

static MdWebRetryHeader retry_value_due(const MdWebResult *response,int64_t received,int64_t *due)
{
    const char *value=response->retry_value;
    const char *end=memchr(value,'\0',sizeof response->retry_value);
    if (!end || end==value) return MD_WEB_RETRY_INVALID;
    size_t digits=strspn(value,"0123456789");
    if (digits!=(size_t)(end-value))
        return retry_http_date(value,due) ? MD_WEB_RETRY_VALUE : MD_WEB_RETRY_INVALID;
    if (digits>12u) return MD_WEB_RETRY_RANGE;
    int64_t delay=0;
    for (size_t i=0; i<digits; ++i) delay=delay*10+value[i]-'0';
    *due=received+delay;
    return MD_WEB_RETRY_VALUE;
}

MdWebRetryHeader md_web_redirect_wait(const MdWebResult *response,int64_t *due)
{
    *due=0;
    int64_t received;
    if (response->status!=MD_WEB_REDIRECT || !md_web_redirect_status(response->http_status) ||
        !md_web_unix_seconds(response->retrieved_at,&received)) return MD_WEB_RETRY_UNOBSERVED;
    MdWebRetryHeader kind=response->retry_header;
    if (kind!=MD_WEB_RETRY_VALUE) return kind==MD_WEB_RETRY_MISSING ? MD_WEB_RETRY_UNOBSERVED : kind;
    kind=retry_value_due(response,received,due);
    if (kind==MD_WEB_RETRY_VALUE && *due<=received) {
        *due=0;
        return MD_WEB_RETRY_UNOBSERVED;
    }
    return kind;
}

MdWebRetryHeader md_web_retry_observe(const MdWebResult *response, int64_t *due)
{
    *due = 0;
    MdWebRetryHeader type = response->retry_header;
    int64_t received;
    if (type == MD_WEB_RETRY_UNOBSERVED ||
        (response->status != MD_WEB_HTTP && response->status != MD_WEB_LIMIT) ||
        (response->http_status != 429 &&
         (response->http_status != 503 || type == MD_WEB_RETRY_MISSING)) ||
        !md_web_unix_seconds(response->retrieved_at,&received)) return MD_WEB_RETRY_UNOBSERVED;
    if (type == MD_WEB_RETRY_RANGE) return type;
    if (type == MD_WEB_RETRY_MISSING || type == MD_WEB_RETRY_INVALID ||
        type == MD_WEB_RETRY_MULTIPLE) {
        *due = received+60;
        return type;
    }
    if (type != MD_WEB_RETRY_VALUE) return MD_WEB_RETRY_UNOBSERVED;

    type=retry_value_due(response,received,due);
    if (type==MD_WEB_RETRY_VALUE && *due<=received) *due=received+1;
    if (type==MD_WEB_RETRY_INVALID) *due=received+60;
    return type;
}

bool md_web_write_retry_reference(MdWriter *writer,const MdWebRetryReference *retry,const char *target)
{
    if (!retry || !retry->turn) return !target;
    char id[MD_ID_LIMIT+1], due[32];
    if (!md_make_id(id,"web-receipt",retry->turn)) return false;
    md_write(writer,",\"再取得判断\":{\"元受領ID\":");
    md_quote_n(writer,id,strlen(id));
    md_write(writer,",\"再開Unix秒\":");
    if (retry->due) {
        int size=snprintf(due,sizeof due,"%" PRId64,retry->due);
        if (size<=0 || (size_t)size>=sizeof due) return false;
        md_write(writer,due);
    } else md_write(writer,"null");
    if (retry->checked[0]) {
        md_write(writer,",\"確認時点\":");
        md_quote_n(writer,retry->checked,20);
    }
    if (target) {
        md_write(writer,",\"対象URL\":");
        md_quote_n(writer,target,strlen(target));
    }
    md_write(writer,"}");
    return writer->ok;
}

bool md_web_read_retry_reference(const MdJson *j,int body,MdWebRetryReference *retry)
{
    *retry=(MdWebRetryReference){0};
    int at=md_json_get(j,body,"再取得判断");
    if (at<0) return true;
    const char *id=string_value(j,at,"元受領ID");
    const char prefix[]="web-receipt-";
    if (!id || strncmp(id,prefix,sizeof prefix-1u)) return false;
    char *end;
    unsigned long ordinal=strtoul(id+sizeof prefix-1u,&end,10);
    char expected[MD_ID_LIMIT+1];
    if (*end || !ordinal || ordinal>MD_MAX_TURNS ||
        !md_make_id(expected,"web-receipt",(size_t)ordinal) || strcmp(id,expected)) return false;
    int due=md_json_get(j,at,"再開Unix秒");
    if (due<0) return false;
    if (j->nodes[due].kind==MD_JSON_NUMBER) {
        errno=0;
        intmax_t value=strtoimax(j->nodes[due].text,&end,10);
        if (*end || errno==ERANGE || value<=0 || (uintmax_t)value>INT64_MAX) return false;
        retry->due=(int64_t)value;
    } else if (j->nodes[due].kind!=MD_JSON_NULL) return false;
    int stamp=md_json_get(j,at,"確認時点");
    if (stamp>=0) {
        const char *checked=string_value(j,at,"確認時点");
        if (!md_web_stamp_valid(checked)) return false;
        memcpy(retry->checked,checked,sizeof retry->checked);
    }
    retry->turn=(size_t)ordinal;
    return true;
}

bool md_web_publication_time(const char *stamp, int64_t *seconds)
{
    size_t n = stamp ? strlen(stamp) : 0;
    if (n < 20u || n > 40u) return false;
    char utc[21];
    memcpy(utc,stamp,19u);
    utc[19] = 'Z';
    utc[20] = '\0';
    if (!md_web_unix_seconds(utc,seconds)) return false;
    size_t i = 19u;
    if (stamp[i] == '.') {
        ++i;
        size_t begin = i;
        while (i < n && stamp[i] >= '0' && stamp[i] <= '9') ++i;
        if (i == begin) return false;
    }
    if (i+1u == n && stamp[i] == 'Z') return true;
    if (n-i != 6u || (stamp[i] != '+' && stamp[i] != '-') || stamp[i+3u] != ':')
        return false;
    for (size_t digit = 1u; digit < 6u; ++digit)
        if (digit != 3u && (stamp[i+digit] < '0' || stamp[i+digit] > '9')) return false;
    unsigned hour = pair(stamp+i+1u), minute = pair(stamp+i+4u);
    if (hour > 23u || minute > 59u) return false;
    int64_t shift = (int64_t)hour*3600 + (int64_t)minute*60;
    *seconds += stamp[i] == '+' ? -shift : shift;
    return *seconds >= 0;
}

bool md_web_feed_time(const char *stamp, int64_t *seconds)
{
    if (md_web_publication_time(stamp,seconds)) return true;
    /* RSS uses RFC 822 dates. Unsupported forms remain undated candidates. */
    if (!stamp || !*stamp) return false;
    const char *start = strchr(stamp,',');
    if (start && start != stamp+3) return false;
    start = start ? start+1 : stamp;
    while (*start == ' ') ++start;
    char parts[5][9] = {{0}};
    for (unsigned i = 0; i < 5u; ++i) {
        size_t n = strcspn(start," ");
        if (!n || n >= sizeof parts[i]) return false;
        memcpy(parts[i],start,n);
        start += n;
        while (*start == ' ') ++start;
    }
    const char *day=parts[0], *month=parts[1], *year=parts[2], *clock=parts[3], *zone=parts[4];
    if (*start || strlen(day)>2u || strlen(year)!=4u || strlen(clock)!=8u || strlen(month)!=3u)
        return false;
    unsigned m = month_number(month);
    if (!m) return false;
    char offset[7] = "Z";
    if (strcmp(zone,"GMT") && strcmp(zone,"UT") && strcmp(zone,"UTC")) {
        if (strlen(zone)!=5u || (zone[0]!='+' && zone[0]!='-')) return false;
        memcpy(offset,zone,3u); offset[3]=':'; memcpy(offset+4,zone+3,3u);
    }
    char iso[34];
    int n = snprintf(iso,sizeof iso,"%s-%02u-%s%sT%s%s",year,m,
                     day[1] ? "" : "0",day,clock,offset);
    return n>0 && (size_t)n<sizeof iso && md_web_publication_time(iso,seconds);
}

bool md_web_stamp_from_seconds(int64_t seconds, char stamp[21])
{
    if (!stamp || seconds<0) return false;
    time_t value=(time_t)seconds;
    if ((int64_t)value!=seconds) return false;
    struct tm result;
#ifdef _WIN32
    if (gmtime_s(&result,&value)!=0) return false;
#else
    struct tm *native=gmtime(&value);
    if (!native) return false;
    result=*native;
#endif
    return strftime(stamp,21,"%Y-%m-%dT%H:%M:%SZ",&result)==20 && md_web_stamp_valid(stamp);
}

bool md_web_japan_day(const char *iso_date, int64_t *day)
{
    if (!iso_date || strlen(iso_date) != 10u) return false;
    char midnight[21];
    memcpy(midnight,iso_date,10u);
    memcpy(midnight+10,"T00:00:00Z",11u);
    int64_t offset;
    if (!md_web_unix_seconds(midnight,&offset)) return false;
    *day = offset/86400;
    return true;
}

bool md_web_stamp_valid(const char *stamp) {
    int64_t unused;
    return md_web_unix_seconds(stamp,&unused);
}

bool md_web_clock(char stamp[21]) {
    time_t now = time(NULL);
    struct tm result;
#ifdef _WIN32
    if (gmtime_s(&result,&now) != 0) return false;
#else
    struct tm *native = gmtime(&now);
    if (!native) return false;
    result = *native;
#endif
    return strftime(stamp,21,"%Y-%m-%dT%H:%M:%SZ",&result) == 20 && md_web_stamp_valid(stamp);
}

bool md_web_fresh(const char *recorded, const char *evaluated, unsigned maximum) {
    int64_t then, now;
    return md_web_unix_seconds(recorded,&then) && md_web_unix_seconds(evaluated,&now) &&
           then <= now && now-then <= (int64_t)maximum;
}
