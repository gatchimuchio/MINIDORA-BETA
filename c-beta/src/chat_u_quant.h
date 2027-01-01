/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_U_QUANT_H
#define MD_CHAT_U_QUANT_H
#include "chat_internal.h"
#include "chat_growth_number.h"
#define UQ_MAX 128u
#define UQ_NAME 160u
/* 日本語正準関係。未知の品目は原文の名詞座標として別に保持。 */
typedef struct {const char *key,*verb,*dimension;bool count;} UqRelation;
typedef struct {const char *key,*dimension,*en;long double scale;} UqUnit;
typedef struct {
    char actor[UQ_NAME],item[UQ_NAME];
    const UqRelation *relation;
    const UqUnit *unit;
    const char *tense;
    long double value;
    const char *a,*z;
} UqFact;
typedef struct {UqFact rows[UQ_MAX];size_t n;bool limited;} UqTable;
typedef enum {UQ_NONE,UQ_VALUE,UQ_MAX_ACTOR,UQ_MIN_ACTOR,UQ_MAX_VALUE,UQ_MIN_VALUE,
    UQ_SUM,UQ_AVERAGE,UQ_DIFFERENCE,UQ_RANGE,UQ_ABOVE,UQ_BELOW,UQ_ATLEAST,UQ_ATMOST,
    UQ_EQUAL,UQ_GREATER,UQ_LESS,UQ_RATIO,UQ_COUNT_ABOVE,UQ_COUNT_BELOW,UQ_COUNT_EQUAL,UQ_MEDIAN,UQ_MIDRANGE,UQ_MAD,UQ_POP_SD,UQ_SAMPLE_SD,UQ_PERCENT_CHANGE,UQ_COUNT_ATLEAST,UQ_COUNT_ATMOST,UQ_EQUAL_ACTORS} UqOp;
typedef struct {
    UqOp op;const UqRelation *relation;const UqUnit*unit;const char*tense;
    char item[UQ_NAME],class_name[UQ_NAME],actor[8][UQ_NAME];size_t n;
    long double threshold;int direction;bool japanese,polar,person_request;
} UqQuery;
typedef struct {const UqFact *rows[UQ_MAX];size_t n;bool conflict;} UqSelection;
const UqRelation*uq_relation(const char*key);
const UqRelation*uq_verb(const char*surface,const char**tense);
const UqRelation*uq_attribute(const char*surface);
const UqUnit*uq_unit(const char*surface);
bool uq_alias_property(const char*surface,const UqRelation**rel,UqOp*op);
bool uq_name(const NrxTokens*t,size_t a,size_t z,char out[UQ_NAME]);
bool uq_item(const NrxTokens*t,size_t a,size_t z,char out[UQ_NAME]);
bool uq_risky(const NrxTokens*t);
bool uq_number(const NrxTokens*t,size_t a,size_t z,long double*v,size_t*end);
bool uq_collect(const char*body,UqTable*out);
bool uq_incomplete(const char*body,const UqTable*t,const UqQuery*q);
bool uq_source_en(const char*a,const char*z,UqFact*f);
bool uq_source_zero(const char*a,const char*z,UqFact*f);
size_t uq_source_parallel(const char*a,const char*z,UqFact*out,size_t cap);
bool uq_source_ja(const char*a,const char*z,UqFact*f);
bool uq_parse(const char*q,UqQuery*out);
bool uq_query_en(const char*q,UqQuery*out);
bool uq_query_ja(const char*q,UqQuery*out);
bool uq_select(const UqTable*t,const UqQuery*q,UqSelection*s);
bool uq_reduce(const UqQuery*q,const UqSelection*s,char value[512],bool*conflict);
bool uq_order(const UqQuery*q,const UqSelection*s,char value[512],bool*conflict);
bool uq_threshold(const UqQuery*q,const UqSelection*s,char value[512]);
bool uq_render_number(const UqQuery*q,const UqFact*f,long double value,char out[512]);
bool reading_u_quant_status(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool*,bool*);
#endif
