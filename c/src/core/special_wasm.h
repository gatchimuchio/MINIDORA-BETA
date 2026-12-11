#ifndef MD_SPECIAL_WASM_H
#define MD_SPECIAL_WASM_H

#include "minidora.h"
#include "special_csv.h"
#include <stdint.h>

#define MD_WASM_FILE_LIMIT 4u
#define MD_WASM_NAME_LIMIT 64u
#define MD_WASM_CSV_FILE "summary.csv"

typedef struct {
    size_t types, functions, imports, exports;
    uint32_t initial_pages, maximum_pages;
    bool has_memory, wasi_start;
} MdWasmInfo;
typedef struct {
    const uint8_t *stdin_bytes;
    size_t stdin_length;
    const char *files[MD_WASM_FILE_LIMIT];
    size_t file_count;
    uint64_t fuel;
} MdWasmRequest;

typedef struct { uint8_t *bytes; size_t length; } MdWasmBytes;
typedef struct { char name[MD_WASM_NAME_LIMIT+1u]; MdWasmBytes data; } MdWasmArtifact;
typedef struct {
    MdWasmBytes stdout_data, stderr_data;
    MdWasmArtifact files[MD_WASM_FILE_LIMIT];
    size_t file_count;
    bool exited;
    uint32_t exit_code;
    uint64_t instructions;
} MdWasmObservation;
typedef struct {
    MdWasmBytes module, stdin_data;
    size_t rows, groups;
} MdWasmProgram;

/* These functions operate solely on supplied bytes. Results own their buffers.
   Release an observation even when evaluation traps or reaches a limit. */
MdWasmStatus md_wasm_inspect(const uint8_t *module, size_t bytes, MdWasmInfo *info);
MdWasmStatus md_wasm_evaluate(const uint8_t *module, size_t bytes, const char *export_name,
                             const MdWasmValue *arguments, size_t argument_count, uint64_t fuel,
                             MdWasmValue *out, uint64_t *instructions);
MdWasmStatus md_wasm_run(const uint8_t *module, size_t bytes, const MdWasmRequest *request,
                        MdWasmObservation *out);
void md_wasm_observation_release(MdWasmObservation *out);
MdWasmStatus md_wasm_csv_compile(const MdCsvTable *table, size_t group_column,
                               const size_t *sum_column, MdWasmProgram *out);
void md_wasm_program_release(MdWasmProgram *out);

#endif
