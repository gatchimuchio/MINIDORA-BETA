#ifndef MD_ARTIFACT_H
#define MD_ARTIFACT_H

#include <stdbool.h>
#include <stddef.h>

#define MD_ARTIFACT_LIMIT 4096u
#define MD_ARTIFACT_ENCODED_CAP (((MD_ARTIFACT_LIMIT + 2u)/3u)*4u + 1u)

typedef enum {
    MD_ARTIFACT_TEXT, MD_ARTIFACT_PNG, MD_ARTIFACT_SVG,
    MD_ARTIFACT_WASM, MD_ARTIFACT_CSV, MD_ARTIFACT_JPEG, MD_ARTIFACT_JSONL,
    MD_ARTIFACT_WAV
} MdArtifactFormat;

const char *md_artifact_name(MdArtifactFormat format);
const char *md_artifact_suffix(MdArtifactFormat format);
const char *md_artifact_method(MdArtifactFormat format);
MdArtifactFormat md_artifact_format(const char *name);
bool md_artifact_encode(const void *data, size_t bytes, char out[MD_ARTIFACT_ENCODED_CAP]);
bool md_artifact_decode(const char *text, size_t length, void *out, size_t cap, size_t *bytes);
bool md_base64_decode(const char *text,size_t length,void *out,size_t cap,size_t *bytes);
bool md_artifact_sha256(const void *data,size_t bytes,char out[65]);
/* Validate the canonical PCM output and optionally return the sample-frame count. */
bool md_artifact_wav_frames(const void *data,size_t bytes,size_t *frames);
bool md_artifact_valid(MdArtifactFormat format, const void *data, size_t bytes);

#endif
