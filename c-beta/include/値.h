/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MINIDORA_VALUE_H
#define MINIDORA_VALUE_H
#include "移植.h"

/* Python Beta 1 コア/値.py の明示型への射影。文字列は長さを伴うUTF-8。 */
typedef struct { const unsigned char *data; size_t size; } MdText;
typedef struct MdValue MdValue;
typedef struct { const MdValue *key, *value; } MdPair;
typedef struct { MdText name; const MdValue *value; bool semantic; } MdField;
typedef enum {
    MD_NULL, MD_BOOL, MD_INT, MD_FLOAT, MD_STRING, MD_BYTES,
    MD_TUPLE, MD_LIST, MD_SET, MD_MAPPING, MD_ENUM, MD_CONTRACT, MD_STRUCTURE
} MdValueType;
struct MdValue {
    MdValueType type;
    union {
        bool boolean;
        double real;
        MdText text; /* 整数は正準十進列、バイト列は任意バイト */
        struct { const MdValue *const *items; size_t count; } sequence;
        struct { const MdPair *items; size_t count; } mapping;
        struct { MdText name; const MdValue *value; } named;
        struct { MdText name; const MdField *fields; size_t count; } structure;
    } as;
};
/* normalized JSON is malloc-owned; release with free(). */
MdStatus md_normalize_value(const MdValue *value, char **json);
MdStatus md_value_signature(const MdValue *value, char hex[65]);
MdStatus md_sha256(const unsigned char *data,size_t bytes,char hex[65]);
/* 認識の値契約: 有限スカラーとそのtuple。 */
bool md_immutable_value(const MdValue *value);
#endif
