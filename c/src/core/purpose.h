#ifndef MD_PURPOSE_H
#define MD_PURPOSE_H

#include "document.h"

#define MD_PURPOSE_DOCUMENTS 8
#define MD_PURPOSE_HOSTS 16
typedef struct {
    const void *data;
    size_t size;
    char original_sha256[65], bundle_sha256[65];
    bool owned;
} MdPurposePdfBundle;
typedef struct {
    char name[97], query[513], version[65];
    char hosts[MD_PURPOSE_HOSTS][MD_WEB_HOST_LIMIT+1];
    size_t host_count, count;
    unsigned storage_version;
    size_t pdf_count;
    MdPurposePdfBundle pdf[MD_PURPOSE_DOCUMENTS];
    bool write_files, wasm;
    char documents[MD_PURPOSE_DOCUMENTS][MD_WIRE_CAP];
} MdPurpose;

bool md_purpose_load(const char *directory,const char *actor,const char *name,MdPurpose *out);
bool md_purpose_save(const char *directory,const char *actor,MdPurpose *profile);
void md_purpose_release(MdPurpose *profile);
bool md_purpose_add_pdf(MdPurpose *profile,const void *data,size_t bytes,const char *original_sha256);
bool md_purpose_pdf_source(const MdPurpose *profile,const MdDocumentProjection *projection,
                           const MdPurposePdfBundle **bundle,MdPdfPage *page);
bool md_purpose_host(const MdPurpose *profile,const char *host);
bool md_purpose_request(const char *text);
bool md_purpose_header(const char *actor,const MdPurpose *profile,char out[MD_WIRE_CAP]);
bool md_purpose_verify(const char *actor,const char *header,const char *expected,MdPurpose *materials);
bool md_purpose_review(const MdPurpose *profile,const char *const *ids,MdWriter *writer);
void md_session_restrict_purpose(MdSession *session,const MdPurpose *profile,bool allow_wasm);
void md_session_allow_wasm_once(MdSession *session);
bool md_session_use_documents(MdSession *session,const MdPurpose *profile,
                              char ids[MD_PURPOSE_DOCUMENTS][MD_ID_LIMIT+1]);
MdStatus md_session_run_purpose(MdSession *session,const MdPurpose *profile,
                                char ids[MD_PURPOSE_DOCUMENTS][MD_ID_LIMIT+1],
                                const char *utterance,MdResult *out);

#endif
