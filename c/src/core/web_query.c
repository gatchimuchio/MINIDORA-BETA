#include "web_query.h"

#include <stdio.h>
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
    return name && (!strcmp(name,"ウェブ取得") || !strcmp(name,"ウェブ候補探索"));
}

bool md_web_query_read(const MdJson *j, int op, MdWebQuery *q) {
    *q = (MdWebQuery){0};
    const char *operation = string_value(j,op,"演算");
    if (!md_web_operation(operation)) return false;
    q->mode = !strcmp(operation,"ウェブ候補探索") ? MD_WEB_DISCOVERY : MD_WEB_SOURCE;
    int url = md_json_get(j,op,"URL"), choice = md_json_get(j,op,"候補選択");
    int reuse = md_json_get(j,op,"既取得可"), age = md_json_get(j,op,"鮮度秒");
    if ((url >= 0) == (choice >= 0) ||
        fields(j,op) != 2u+(reuse >= 0 ? 1u : 0u)+(age >= 0 ? 1u : 0u)) return false;
    if (choice >= 0) {
        if (q->mode != MD_WEB_SOURCE || fields(j,choice) != 2) return false;
        q->index_id = string_value(j,choice,"作用ID");
        if (!q->index_id || !md_identifier(q->index_id,strlen(q->index_id)) ||
            !unsigned_value(j,md_json_get(j,choice,"番号"),8,&q->candidate) || !q->candidate) return false;
    } else {
        q->url = string_value(j,op,"URL");
        if (!q->url || strlen(q->url) > MD_DOCUMENT_SOURCE_LIMIT) return false;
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
    if (year < 1970 || !month || month > 12 || !day || hours > 23 || minutes > 59 || seconds > 59)
        return false;
    const unsigned days_per_month[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (day > days_per_month[month-1]+(month == 2 && leap(year) ? 1u : 0u)) return false;
    unsigned years = year-1;
    int64_t days = (int64_t)(year-1970)*365 +
                   (int64_t)(years/4u-years/100u+years/400u)-477;
    for (unsigned at = 1; at < month; ++at) days += days_per_month[at-1];
    if (month > 2 && leap(year)) ++days;
    *out = (days+day-1)*86400 + (int64_t)hours*3600 + (int64_t)minutes*60+seconds;
    return true;
}

bool md_web_stamp_valid(const char *stamp) {
    int64_t unused;
    return timestamp(stamp,&unused);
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
    return timestamp(recorded,&then) && timestamp(evaluated,&now) &&
           then <= now && now-then <= (int64_t)maximum;
}
