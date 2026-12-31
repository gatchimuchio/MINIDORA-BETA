/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_JA_TABLE_H
#define MD_CHAT_JA_TABLE_H
#include "chat_ja_quant.h"
#define JTB_TABLES 8u
#define JTB_COLS 32u
#define JTB_ROWS 256u
#define JTB_NAME 128u
#define JTB_VALUE 512u
#define JTB_TERMS 16u
#define JTB_ANSWER 16384u

typedef struct {char *s; JqSpan raw;} JtbCell;
typedef struct {char *name,*base,*qual;const char *unit;JqSpan raw;} JtbCol;
typedef struct {JtbCell v[JTB_COLS];JqSpan raw;} JtbRow;
typedef struct {char name[JTB_NAME];JtbCol c[JTB_COLS];JtbRow *r;size_t nc,nr;JqSpan raw;} JtbTable;
typedef struct {JtbTable t[JTB_TABLES];size_t n;} JtbData;
typedef enum {JTB_FALSE,JTB_TRUE,JTB_UNKNOWN} JtbTruth;
typedef enum {JTB_EQ,JTB_NE,JTB_GT,JTB_GE,JTB_LT,JTB_LE,JTB_RANGE,JTB_MISSING,JTB_PRESENT} JtbCmp;
typedef struct {size_t col;JtbCmp op;JqSpan a,b;unsigned group;} JtbTerm;
typedef struct {JtbTerm term[JTB_TERMS];size_t n;unsigned groups;} JtbFilter;
typedef struct {JqSpan a,b,key,op;int join;bool named;} JtbQuery;
void jtb_free_table(JtbTable*);
void jtb_free_data(JtbData*);
bool jtb_parse(const char*,JtbData*);
bool jtb_query(const char*,JtbQuery*);
int jtb_col(const JtbTable*,JqSpan);
int jtb_table(const JtbData*,JqSpan);
bool jtb_missing(const char*);
bool jtb_measure(const JtbCol*,const char*,JqMeasure*);
bool jtb_numeric(const JtbCol*,const char*,const char*,long double*);
int jtb_bool(const char*);
bool jtb_filter(const JtbTable*,JqSpan,JtbFilter*);
JtbTruth jtb_match(const JtbTable*,size_t,const JtbFilter*);
bool jtb_selection(const JtbTable*,JqSpan*,size_t[JTB_ROWS],size_t*);
bool jtb_join(const JtbTable*,const JtbTable*,JqSpan,int,JtbTable*);
bool jtb_operate(const JtbTable*,JqSpan,ChatBuf*);
bool reading_ja_table_scope(const char*);
bool reading_ja_table_source_scope(const char*,const char*);
bool reading_ja_table_coordinates(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
#endif
