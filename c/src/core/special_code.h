#ifndef MD_SPECIAL_CODE_H
#define MD_SPECIAL_CODE_H

#include "../internal.h"

typedef enum { MD_CODE_INSPECT, MD_CODE_EVALUATE, MD_CODE_VERIFY, MD_CODE_GENERATE, MD_CODE_REPAIR } MdCodeOperation;

typedef struct {
    char value[MD_WIRE_CAP];
    char evidence[MD_WIRE_CAP];
    const char *reason;
    bool adopted;
} MdCodeResult;

/* Core supplies the authorized original source (unless generating) and the option object.
 * This module reads and evaluates a finite Python-syntax data grammar. */
MdStatus md_code_run(const char *source, size_t source_bytes, const MdJson *input,
                     int options, MdCodeOperation operation, MdCodeResult *result);
MdStatus md_code_run_version(const char *source, size_t source_bytes, const MdJson *input,
                             int options, MdCodeOperation operation, unsigned revision,
                             MdCodeResult *result);

bool md_code_canonical_identifier(const char *text,size_t bytes);

#endif
