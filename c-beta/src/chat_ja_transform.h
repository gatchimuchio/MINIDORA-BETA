/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_JA_TRANSFORM_H
#define MD_CHAT_JA_TRANSFORM_H
#include "chat_internal.h"
#define JT_UNITS 256
#define JT_GROUPS 12
typedef enum {JT_NONE,JT_BULLETS,JT_NUMBERED,JT_DEDUP,JT_MODAL,JT_NORM,JT_SPEAKER,JT_COORD,JT_DEFINE,JT_QUESTIONS,JT_RECORD,JT_STATUS} JtKind;
typedef struct {const char *a,*b;size_t line;} JtUnit;
typedef struct {const char *source;size_t source_length;JtKind kind;bool recognized,valid;} JtPlan;
typedef struct {JtUnit unit[JT_UNITS];size_t n;bool overflow,unbalanced;} JtUnits;
typedef struct {char *text,*proof;bool recognized,complete;} JtAnswer;
typedef struct {const char *name;int group;} JtGroup;
bool jt_parse(const char*,JtPlan*);
bool jt_split(const char*,bool,JtUnits*);
char *jt_span(const JtUnit*);
bool jt_bullets(const JtPlan*,const JtUnits*,ChatBuf*,ChatBuf*,bool*);
bool jt_classify(const JtPlan*,const JtUnits*,ChatBuf*,ChatBuf*,bool*);
bool jt_records(const JtPlan*,const JtUnits*,ChatBuf*,ChatBuf*,bool*);
bool jt_proof(ChatBuf*,const JtPlan*,const JtUnit*,const char*);
bool ja_transform_construct(const char*,JtAnswer*);
void ja_transform_free(JtAnswer*);
const char *ja_surface_end(const char*relation,const char*value);
#endif
