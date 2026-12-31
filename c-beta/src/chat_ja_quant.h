/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_JA_QUANT_H
#define MD_CHAT_JA_QUANT_H
#include "chat_internal.h"

/* 原文の部分範囲を保持する。正規化された数値は推論作用の入力だけに使う。
 * 採否は既存の読解登録器/HDS。未知・矛盾は空のEvidenceで返す。 */
typedef struct { const char *a,*z; } JqSpan;
typedef struct { JqSpan text,proof; } JqClause;
typedef struct { const char *body,*pos; unsigned quote; bool invalid; } JqScan;
typedef struct {
    long double value;
    const char *unit;
    const char *dimension;
    long double scale;
    bool discrete,affine;
} JqMeasure;
#define JQ_COORD_MAX 240u
#define JQ_COUNT_MAX 128u
#define JQ_INPUT_MAX 65536u
JqSpan jq_span(const char*);
JqSpan jq_trim(JqSpan);
size_t jq_len(JqSpan);
bool jq_eq(JqSpan,JqSpan);
bool jq_is(JqSpan,const char*);
bool jq_starts(JqSpan,const char*);
bool jq_ends(JqSpan,const char*);
const char *jq_find(JqSpan,const char*);
bool jq_split(JqSpan,const char*,JqSpan*,JqSpan*);
bool jq_cut_suffix(JqSpan*,const char*);
bool jq_coord(JqSpan);
bool jq_copy(JqSpan,char*,size_t);
bool jq_join_key(JqSpan,JqSpan,char[JQ_COORD_MAX]);
bool jq_japanese(const char*);
bool jq_safe(const char*,const char*);
bool jq_risky(JqSpan);
JqSpan jq_question(const char*);
JqSpan jq_assertion(JqSpan);
bool jq_next(JqScan*,JqClause*);
bool jq_number(JqSpan,long double*,JqSpan*);
bool jq_measure(JqSpan,JqMeasure*);
const char *jq_unit(JqSpan);
bool jq_convert(const JqMeasure*,const char*,long double*);
bool jq_comparable(const JqMeasure*,const JqMeasure*);
bool jq_same_measure(const JqMeasure*,const JqMeasure*);
bool jq_format(long double,const char*,char[128]);
bool jq_ratio(long double,long double,unsigned,const char*,char[128]);
JqSpan jq_proof_union(JqSpan,JqSpan);
bool jq_evidence(Evidence*,const char*,JqSpan,const char*,const char*,bool*,bool);
bool reading_ja_quant_measure(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_ja_quant_set(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_ja_quant_time(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_ja_quant_measure_scope(const char*);
bool reading_ja_quant_set_scope(const char*);
bool reading_ja_quant_time_scope(const char*);
#endif
