/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_JA_ARTIFACT_H
#define MD_CHAT_JA_ARTIFACT_H
/* 日本語の文書種別・要求座標は意味正本を保持する。
 * 文書の不足欄は未知の事実ではなく未記入座標とする。 */
typedef enum {
    JA_D_PURPOSE,JA_D_SCOPE,JA_D_OWNER,JA_D_OBJECT,JA_D_CONDITION,JA_D_METHOD,
    JA_D_BOUNDARY,JA_D_REQUIREMENT,JA_D_INPUT,JA_D_OUTPUT,JA_D_SCHEDULE,
    JA_D_LOCATION,JA_D_PEOPLE,JA_D_STATUS,JA_D_CAUSE,JA_D_EFFECT,JA_D_ACTION,
    JA_D_EVIDENCE,JA_D_ACCEPT,JA_D_STOP,JA_D_RISK,JA_D_DECISION,JA_D_NEXT,
    JA_D_COST,JA_D_BENEFIT,JA_D_BACKGROUND,JA_D_CHANGE,JA_D_VERSION,
    JA_D_DATE,JA_D_ACCESS,JA_D_REMARK,JA_D_FIELDS
} JaDocField;
#define JA_DOC_COORD 16
typedef struct {const char *name;const char *aliases;JaDocField field[JA_DOC_COORD];size_t n;} JaDocSchema;
typedef struct {const JaDocSchema *schema;char *topic;char *values[JA_D_FIELDS];bool conflict,recognized;} JaDocPlan;
const JaDocSchema *ja_doc_schema(size_t i);
size_t ja_doc_schemas(void);
const char *ja_doc_field_label(JaDocField field);
bool ja_doc_parse(const char *text,JaDocPlan *plan);
void ja_doc_free(JaDocPlan *plan);
bool ja_doc_render(const JaDocPlan*plan,char **candidate,char **proof);
bool ja_doc_construct(const char *input,char **candidate,char **proof);
#endif
