/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_JA_KNOWLEDGE_H
#define MD_CHAT_JA_KNOWLEDGE_H
#include "chat_internal.h"
#define JA_K_SUBJECTS 12
#define JA_K_AXES 16
#define JA_K_FILTERS 8
#define JA_K_LIST 128
typedef enum {
    JA_K_NONE, JA_K_MATRIX, JA_K_COMMON, JA_K_DIFFERENT, JA_K_ALL,
    JA_K_PATH, JA_K_CHILDREN, JA_K_DESCENDANTS, JA_K_PARENTS, JA_K_SELECT,
    JA_K_CHAIN, JA_K_REQUIREMENTS
} JaKKind;
typedef struct {
    JaKKind kind;
    char *subject[JA_K_SUBJECTS], *axis[JA_K_AXES], *value[JA_K_FILTERS];
    size_t subjects, axes, filters;
    bool recognized, valid, table;
} JaKPlan;
typedef struct {char *text,*proof;bool recognized,complete;} JaKAnswer;
typedef struct {const char *subject,*relation,*value,*source,*document;} JaKCell;
typedef struct {const char *subject,*value,*source,*document;} JaKLink;
typedef struct {JaKCell cell[JA_K_SUBJECTS][JA_K_AXES];size_t rows,cols;} JaKMatrix;
typedef struct {const char *name[JA_K_LIST];size_t n;bool overflow;} JaKNames;
typedef struct {const Fact *edge[JA_K_LIST];size_t n;bool overflow;} JaKPath;
bool jak_parse(const Knowledge*,const char*,JaKPlan*);
bool ja_exact_fact_plan(const Knowledge*,const char*,SemPlan*);
void jak_plan_free(JaKPlan*);
const char *jak_canonical(const Knowledge*,const char*);
const char *jak_relation(const Knowledge*,const char*);
bool jak_subject_exists(const Knowledge*,const char*);
bool jak_collect_cell(const Knowledge*,const char*,const char*,JaKCell*,bool*);
bool jak_matrix(const Knowledge*,const JaKPlan*,JaKMatrix*,bool*);
bool jak_all(const Knowledge*,JaKPlan*,bool*);
bool jak_matrix_render(const JaKPlan*,const JaKMatrix*,ChatBuf*,ChatBuf*,bool*);
bool jak_class_path(const Knowledge*,const char*,const char*,JaKPath*);
bool jak_hierarchy(const Knowledge*,const JaKPlan*,ChatBuf*,ChatBuf*,bool*);
bool jak_select(const Knowledge*,const JaKPlan*,ChatBuf*,ChatBuf*,bool*);
bool jak_chain(const Knowledge*,const JaKPlan*,ChatBuf*,ChatBuf*,bool*);
bool jak_names_add(JaKNames*,const char*);
bool jak_proof_fact(ChatBuf*,const char*,const char*,const char*,const char*,const char*);
bool ja_knowledge_construct(const Knowledge*,const char*,JaKAnswer*);
void ja_knowledge_answer_free(JaKAnswer*);
#endif
