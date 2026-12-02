#include "notice_time.h"
#include <stdio.h>
#include <string.h>

static const char *const weekdays[][3] = {
    {"月曜日", "Monday", "lunes"},    {"火曜日", "Tuesday", "martes"}, {"水曜日", "Wednesday", "miércoles"},
    {"木曜日", "Thursday", "jueves"}, {"金曜日", "Friday", "viernes"}, {"土曜日", "Saturday", "sábado"},
    {"日曜日", "Sunday", "domingo"}};
static const char *const months[][2] = {
    {"January", "enero"},   {"February", "febrero"},   {"March", "marzo"},
    {"April", "abril"},     {"May", "mayo"},           {"June", "junio"},
    {"July", "julio"},      {"August", "agosto"},      {"September", "septiembre"},
    {"October", "octubre"}, {"November", "noviembre"}, {"December", "diciembre"}};
static const char *const relative[][3] = {{"今日", "today", "hoy"},
                                          {"昨日", "yesterday", "ayer"},
                                          {"明日", "tomorrow", "mañana"},
                                          {"明後日", "the day after tomorrow", "pasado mañana"},
                                          {"一昨日", "the day before yesterday", "anteayer"}};
static const char *const after_hours[] = {"営業時間外", "after hours", "fuera del horario"};
static const char *const prepositions[][3] = {
    {"に", "at", "a"}, {"から", "from", "desde"}, {"までに", "by", "para"}, {"まで", "until", "hasta"}};
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
static bool space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
static unsigned char fold(unsigned char c) { return c >= 'A' && c <= 'Z' ? c + 32u : c; }
static bool token(const char **s, const char *word)
{
    size_t n = strlen(word);
    for (size_t i = 0; i < n; ++i)
        if (!(*s)[i] || fold((unsigned char)(*s)[i]) != fold((unsigned char)word[i]))
            return false;
    *s += n;
    return true;
}
static int match_word(const char **s, const char *const dict[][3], size_t count, Locale l)
{
    for (size_t i = 0; i < count; i++)
        if (token(s, dict[i][l]))
            return (int)i;
    return -1;
}
static bool digits(const char **s, int min, int max, int *value)
{
    const char *p = *s;
    int v = 0, n = 0;
    while (*p >= '0' && *p <= '9') {
        if (n == max)
            return false;
        v = v * 10 + *p++ - '0';
        ++n;
    }
    if (n < min)
        return false;
    *s = p;
    *value = v;
    return true;
}
static bool valid_date(int y, int m, int d)
{
    static const int max_days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m < 1 || m > 12 || d <= 0)
        return false;
    bool leap = y == 0 || (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0));
    return d <= max_days[m - 1] + (m == 2 && leap);
}
static int month_name(const char **p, Locale l)
{
    for (size_t i = 0; i < COUNT(months); ++i)
        if (token(p, months[i][l == ES]))
            return (int)i + 1;
    return 0;
}
static bool calendar_date(const char **s, Locale l, MdNoticeTime *out)
{
    const char *p = *s;
    int year = 0, month = 0, day = 0;
    if (l == JA) {
        const char *start = p;
        if (digits(&p, 4, 4, &year)) {
            if (!year || !token(&p, "年"))
                return false;
        } else
            p = start;
        if (!digits(&p, 1, 2, &month) || !token(&p, "月") || !digits(&p, 1, 2, &day) || !token(&p, "日"))
            return false;
    } else if (l == EN) {
        (void)token(&p, "on ");
        month = month_name(&p, EN);
        if (!month || !token(&p, " ") || !digits(&p, 1, 2, &day))
            return false;
        const char *save = p;
        if (token(&p, ", ") && digits(&p, 4, 4, &year)) {
            if (!year)
                return false;
        } else
            p = save;
    } else {
        if (!token(&p, "el ") || !digits(&p, 1, 2, &day) || !token(&p, " de "))
            return false;
        month = month_name(&p, ES);
        if (!month)
            return false;
        if (token(&p, " de ") && (!digits(&p, 4, 4, &year) || !year))
            return false;
    }
    if (!valid_date(year, month, day))
        return false;
    out->date = MD_DATE_CALENDAR;
    out->year = year;
    out->month = month;
    out->day = day;
    *s = p;
    return true;
}
static bool calendar(const char **s, Locale l, MdNoticeTime *out)
{
    const char *p = *s;
    if (!calendar_date(&p, l, out)) {
        int rel = match_word(&p, relative, COUNT(relative), l);
        if (rel >= 0) {
            out->date = MD_DATE_RELATIVE;
            out->relative = rel;
        } else {
            bool next = token(&p, l == JA ? "来週の" : l == EN ? "next " : "el próximo ");
            if (!next && l == EN)
                (void)token(&p, "on ");
            if (!next && l == ES && !token(&p, "el "))
                return false;
            int day = match_word(&p, weekdays, COUNT(weekdays), l);
            if (day < 0)
                return false;
            out->date = MD_DATE_WEEKDAY;
            out->weekday = day;
            out->next_week = next;
        }
    }
    if (l == JA)
        (void)(token(&p, "に") || token(&p, "の"));
    *s = p;
    return true;
}

static bool japanese_number(const char **s, int *value)
{
    const char *const full[] = {"０", "１", "２", "３", "４", "５", "６", "７", "８", "９"};
    const char *const kanji[] = {"〇", "一", "二", "三", "四", "五", "六", "七", "八", "九"};
    const char *p = *s;
    if (digits(&p, 1, 2, value)) {
        *s = p;
        return true;
    }
    int total = 0, nd = 0;
    for (;;) {
        size_t n = 0;
        while (n < COUNT(full) && !token(&p, full[n]))
            ++n;
        if (n == COUNT(full))
            break;
        if (++nd > 2)
            return false;
        total = total * 10 + (int)n;
    }
    if (nd) {
        *value = total;
        *s = p;
        return true;
    }
    int first = -1;
    for (size_t i = 0; i < COUNT(kanji); ++i)
        if (token(&p, kanji[i])) {
            first = (int)i;
            break;
        }
    if (first < 0 && token(&p, "零"))
        first = 0;
    if (token(&p, "十")) {
        total = (first < 0 ? 1 : first) * 10;
        for (size_t i = 0; i < COUNT(kanji); ++i)
            if (token(&p, kanji[i])) {
                total += (int)i;
                break;
            }
    } else if (first >= 0)
        total = first;
    else
        return false;
    *s = p;
    *value = total;
    return true;
}
static bool english_hour(const char **s, int *hour)
{
    const char *const names[] = {"zero",    "one",        "two",        "three",        "four",
                                 "five",    "six",        "seven",      "eight",        "nine",
                                 "ten",     "eleven",     "twelve",     "thirteen",     "fourteen",
                                 "fifteen", "sixteen",    "seventeen",  "eighteen",     "nineteen",
                                 "twenty",  "twenty-one", "twenty-two", "twenty-three", "twenty-four"};
    if (digits(s, 1, 2, hour))
        return true;
    for (size_t i = COUNT(names); i; --i)
        if (token(s, names[i - 1])) {
            *hour = (int)i - 1;
            return true;
        }
    return false;
}
static bool spanish_meridian(const char **s, int hour, int minute, MdMeridian *out)
{
    if (token(s, " de la madrugada")) {
        if (!((hour >= 1 && hour <= 6) || hour == 12))
            return false;
        *out = MD_AM;
    } else if (token(s, " de la mañana")) {
        if (hour < 1 || hour > 11)
            return false;
        *out = MD_AM;
    } else if (token(s, " de la tarde")) {
        if (hour < 1 || hour > 11)
            return false;
        *out = MD_PM;
    } else if (token(s, " de la noche")) {
        if (hour < 7 || hour > 12)
            return false;
        *out = hour == 12 ? MD_AM : MD_PM;
    } else if (token(s, " de la medianoche")) {
        if (hour != 12 || minute)
            return false;
        *out = MD_AM;
    } else if (token(s, " del mediodía")) {
        if (hour != 12)
            return false;
        *out = MD_PM;
    }
    return true;
}
static bool clock_value(const char **s, Locale l, MdNoticeTime *v)
{
    const char *p = *s;
    if (token(&p, after_hours[l])) {
        if (l == JA)
            (void)(token(&p, "に") || token(&p, "の"));
        v->time = MD_TIME_AFTER_HOURS;
        *s = p;
        return true;
    }
    int h = 0, m = 0;
    bool explicit_minute = false;
    MdMeridian meridian = MD_UNSPECIFIED;
    MdTimeRelation rel = MD_AT;
    if (l == JA) {
        if (token(&p, "午前"))
            meridian = MD_AM;
        else if (token(&p, "午後"))
            meridian = MD_PM;
        if (!japanese_number(&p, &h) || !token(&p, "時"))
            return false;
        if (token(&p, "半")) {
            explicit_minute = true;
            m = 30;
        } else if (japanese_number(&p, &m)) {
            if (!token(&p, "分"))
                return false;
            explicit_minute = true;
        }
        if (token(&p, "までに"))
            rel = MD_BY;
        else if (token(&p, "まで"))
            rel = MD_UNTIL;
        else if (token(&p, "から"))
            rel = MD_FROM;
        else
            (void)token(&p, "に");
    } else {
        int r = match_word(&p, prepositions, COUNT(prepositions), l);
        if (r < 0 || !token(&p, " "))
            return false;
        rel = (MdTimeRelation)r;
        if (l == EN) {
            if (!english_hour(&p, &h))
                return false;
        } else {
            bool singular = token(&p, "la ");
            if (!singular && !token(&p, "las "))
                return false;
            if (token(&p, "una"))
                h = 1;
            else if (!digits(&p, 1, 2, &h))
                return false;
            if (singular != (h == 1))
                return false;
        }
        if (token(&p, ":")) {
            if (!digits(&p, 2, 2, &m))
                return false;
            explicit_minute = true;
        }
        if (l == ES) {
            if (!spanish_meridian(&p, h, m, &meridian))
                return false;
        } else if (token(&p, " A.M.") || token(&p, " A.M") || token(&p, " AM"))
            meridian = MD_AM;
        else if (token(&p, " P.M.") || token(&p, " P.M") || token(&p, " PM"))
            meridian = MD_PM;
    }
    if (m >= 60 || h > 24 || (h == 24 && m) || (meridian != MD_UNSPECIFIED && (h < 1 || h > 12)))
        return false;
    v->time = MD_TIME_CLOCK;
    v->hour = h;
    v->minute = m;
    v->explicit_minute = explicit_minute;
    v->relation = rel;
    v->meridian = meridian;
    *s = p;
    return true;
}
size_t md_notice_time_read(const char *s, Locale l, MdNoticeTime *one)
{
    MdNoticeTime value = {0};
    const char *p = s;
    if (!clock_value(&p, l, &value) && !calendar(&p, l, &value))
        return 0;
    if (l != JA && *p && !space(*p) && *p != ',')
        return 0;
    *one = value;
    return (size_t)(p - s);
}
bool md_notice_time_add(MdNoticeTime *out, const MdNoticeTime *one)
{
    if (one->date != MD_DATE_NONE) {
        if (out->date != MD_DATE_NONE)
            return false;
        out->date = one->date;
        out->relative = one->relative;
        out->weekday = one->weekday;
        out->next_week = one->next_week;
        out->year = one->year;
        out->month = one->month;
        out->day = one->day;
    }
    if (one->time != MD_TIME_NONE) {
        if (out->time != MD_TIME_NONE)
            return false;
        out->time = one->time;
        out->relation = one->relation;
        out->hour = one->hour;
        out->minute = one->minute;
        out->explicit_minute = one->explicit_minute;
        out->meridian = one->meridian;
    }
    return true;
}
static const char *meridian_word(const MdNoticeTime *v, Locale l)
{
    if (v->meridian == MD_UNSPECIFIED)
        return "";
    if (l == EN)
        return v->meridian == MD_AM ? " AM" : " PM";
    if (l == JA)
        return v->meridian == MD_AM ? "午前" : "午後";
    if (v->meridian == MD_AM)
        return v->hour == 12 ? (v->minute == 0 ? " de la medianoche" : " de la madrugada") : " de la mañana";
    return v->hour == 12 ? " del mediodía" : v->hour >= 7 ? " de la noche" : " de la tarde";
}
void md_notice_time_render(const MdNoticeTime *v, Locale l, bool copula, char date[96], char clock[96])
{
    date[0] = clock[0] = '\0';
    const char *particle = (l == JA && !copula) ? "に" : "";
    const char *calendar_particle = v->time == MD_TIME_NONE ? particle : "";
    if (v->date == MD_DATE_RELATIVE)
        snprintf(date, 96, "%s", relative[v->relative][l]);
    else if (v->date == MD_DATE_WEEKDAY) {
        const char *prefix = l == JA   ? (v->next_week ? "来週の" : "")
                             : l == EN ? (v->next_week ? "next " : "on ")
                                       : (v->next_week ? "el próximo " : "el ");
        snprintf(date, 96, "%s%s%s", prefix, weekdays[v->weekday][l], calendar_particle);
    } else if (v->date == MD_DATE_CALENDAR) {
        char year[24] = "";
        if (v->year)
            snprintf(year, sizeof year, l == JA ? "%d年" : l == EN ? ", %d" : " de %d", v->year);
        if (l == JA)
            snprintf(date, 96, "%s%d月%d日%s", year, v->month, v->day, calendar_particle);
        else if (l == EN)
            snprintf(date, 96, "on %s %d%s", months[v->month - 1][0], v->day, year);
        else
            snprintf(date, 96, "el %d de %s%s", v->day, months[v->month - 1][1], year);
    }
    if (v->time == MD_TIME_AFTER_HOURS)
        snprintf(clock, 96, "%s%s", after_hours[l], particle);
    else if (v->time == MD_TIME_CLOCK) {
        char minute[24] = "";
        if (v->explicit_minute)
            snprintf(minute, sizeof minute, l == JA ? "%02d分" : ":%02d", v->minute);
        const char *prep = prepositions[v->relation][l], *half = meridian_word(v, l);
        if (l == JA)
            snprintf(clock, 96, "%s%d時%s%s", half, v->hour, minute, v->relation == MD_AT ? particle : prep);
        else
            snprintf(clock, 96, "%s%s%d%s%s", prep,
                     l == EN        ? " "
                     : v->hour == 1 ? " la "
                                    : " las ",
                     v->hour, minute, half);
    }
}
void md_notice_time_basis(const MdNoticeTime *t, MdWriter *w)
{
    char fields[144];
    if (t->date == MD_DATE_RELATIVE) {
        md_write(w, ",\"暦\":{\"種別\":\"相対日\",\"日\":");
        md_quote_n(w, relative[t->relative][JA], strlen(relative[t->relative][JA]));
        md_write(w, "}");
    } else if (t->date == MD_DATE_WEEKDAY) {
        snprintf(fields, sizeof fields, ",\"暦\":{\"種別\":\"曜日\",\"曜日\":\"%s\",\"来週\":%s}",
                 weekdays[t->weekday][JA], t->next_week ? "true" : "false");
        md_write(w, fields);
    } else if (t->date == MD_DATE_CALENDAR) {
        snprintf(fields, sizeof fields, ",\"暦\":{\"種別\":\"日付\",\"月\":%d,\"日\":%d", t->month, t->day);
        md_write(w, fields);
        if (t->year) {
            snprintf(fields, sizeof fields, ",\"年\":%d", t->year);
            md_write(w, fields);
        }
        md_write(w, "}");
    }
    if (t->time == MD_TIME_AFTER_HOURS)
        md_write(w, ",\"時刻条件\":{\"種別\":\"営業時間外\"}");
    if (t->time == MD_TIME_CLOCK) {
        const char *const relation[] = {"時点", "開始", "期限", "終了"};
        snprintf(fields, sizeof fields, ",\"時刻条件\":{\"種別\":\"時計\",\"関係\":\"%s\",\"時\":%d",
                 relation[t->relation], t->hour);
        md_write(w, fields);
        if (t->explicit_minute) {
            snprintf(fields, sizeof fields, ",\"分\":%d", t->minute);
            md_write(w, fields);
        }
        if (t->meridian == MD_AM)
            md_write(w, ",\"時帯\":\"午前\"");
        if (t->meridian == MD_PM)
            md_write(w, ",\"時帯\":\"午後\"");
        md_write(w, "}");
    }
}
