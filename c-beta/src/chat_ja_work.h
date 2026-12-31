/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_JA_WORK_H
#define MD_CHAT_JA_WORK_H
#include "chat_ja_transform.h"
#include <math.h>
#define JW_MAX 192
#define JW_COLS 24
typedef enum {JW_NONE,JW_SCHEDULE,JW_TRACE,JW_ARGUMENT,JW_COMPARE,JW_RESOURCE,JW_RESPONSIBILITY,JW_COVER,JW_NETWORK,JW_STATE,JW_PATH,JW_MATCH,JW_KNAPSACK,JW_LINEAR,JW_PROBABILITY,JW_REGRESSION} JwKind;
typedef struct {char *v[JW_COLS];size_t n,line;JtUnit source;} JwRow;
typedef struct {JwKind kind;JwRow row[JW_MAX];size_t n;const char *source;bool recognized,valid;} JwInput;
typedef struct {char *text,*proof;bool recognized,complete;} JwAnswer;
bool jw_parse(const char*,JwInput*);
void jw_free(JwInput*);
bool jw_is(const JwRow*,const char*);
bool jw_number(const char*,long double*);
bool jw_nonneg(const char*,long double*);
size_t jw_id(char*const*,size_t,const char*);
bool jw_id_valid(const char*);
bool jw_prove(ChatBuf*,const JwInput*);
bool jw_schedule(const JwInput*,ChatBuf*,bool*);
bool jw_trace(const JwInput*,ChatBuf*,bool*);
bool jw_argument(const JwInput*,ChatBuf*,bool*);
bool jw_compare(const JwInput*,ChatBuf*,bool*);
bool jw_resource(const JwInput*,ChatBuf*,bool*);
bool jw_responsibility(const JwInput*,ChatBuf*,bool*);
bool jw_cover(const JwInput*,ChatBuf*,bool*);
bool jw_network(const JwInput*,ChatBuf*,bool*);
bool jw_state(const JwInput*,ChatBuf*,bool*);
bool jw_path(const JwInput*,ChatBuf*,bool*);
bool jw_match(const JwInput*,ChatBuf*,bool*);
bool jw_knapsack(const JwInput*,ChatBuf*,bool*);
bool jw_linear(const JwInput*,ChatBuf*,bool*);
bool jw_probability(const JwInput*,ChatBuf*,bool*);
bool jw_regression(const JwInput*,ChatBuf*,bool*);
bool ja_work_construct(const char*,JwAnswer*);
void ja_work_free(JwAnswer*);
#endif
