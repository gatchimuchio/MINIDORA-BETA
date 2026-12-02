#ifndef MD_NOTICE_TIME_H
#define MD_NOTICE_TIME_H
#include "../internal.h"

typedef enum { JA, EN, ES } Locale;
typedef enum { MD_DATE_NONE, MD_DATE_RELATIVE, MD_DATE_WEEKDAY, MD_DATE_CALENDAR } MdDateKind;
typedef enum { MD_TIME_NONE, MD_TIME_CLOCK, MD_TIME_AFTER_HOURS } MdTimeKind;
typedef enum { MD_AT, MD_FROM, MD_BY, MD_UNTIL } MdTimeRelation;
typedef enum { MD_UNSPECIFIED, MD_AM, MD_PM } MdMeridian;
typedef struct {
    MdDateKind date;
    int relative, weekday, year, month, day;
    bool next_week;
    MdTimeKind time;
    MdTimeRelation relation;
    int hour, minute;
    bool explicit_minute;
    MdMeridian meridian;
} MdNoticeTime;

/* Returns consumed UTF-8 bytes of one expression at the start, or zero. */
size_t md_notice_time_read(const char *input, Locale l, MdNoticeTime *one);
bool md_notice_time_add(MdNoticeTime *combined, const MdNoticeTime *part);
void md_notice_time_render(const MdNoticeTime *slot, Locale l, bool copular, char date[96], char clock[96]);
void md_notice_time_basis(const MdNoticeTime *slot, MdWriter *w);
#endif
