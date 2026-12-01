#ifndef MD_PURPOSE_H
#define MD_PURPOSE_H

#include "document.h"

#define MD_PURPOSE_DOCUMENTS 8
#define MD_PURPOSE_HOSTS 16
typedef struct {
    char name[97], query[513], version[65];
    char hosts[MD_PURPOSE_HOSTS][MD_WEB_HOST_LIMIT+1];
    size_t host_count, count;
    bool write_files, wasm;
    char documents[MD_PURPOSE_DOCUMENTS][MD_WIRE_CAP];
} MdPurpose;

bool md_purpose_load(const char *directory,const char *actor,const char *name,MdPurpose *out);
bool md_purpose_save(const char *directory,const char *actor,MdPurpose *profile);
bool md_purpose_host(const MdPurpose *profile,const char *host);
bool md_purpose_request(const char *text);
bool md_purpose_header(const char *actor,const MdPurpose *profile,char out[MD_WIRE_CAP]);
bool md_purpose_verify(const char *actor,const char *header,const char *expected,MdPurpose *materials);
bool md_purpose_review(const MdPurpose *profile,const char *const *ids,MdWriter *writer);
void md_session_restrict_purpose(MdSession *session,const MdPurpose *profile,bool allow_wasm);
bool md_session_use_documents(MdSession *session,const MdPurpose *profile,
                              char ids[MD_PURPOSE_DOCUMENTS][MD_ID_LIMIT+1]);
MdStatus md_session_run_purpose(MdSession *session,const MdPurpose *profile,
                                char ids[MD_PURPOSE_DOCUMENTS][MD_ID_LIMIT+1],
                                const char *utterance,MdResult *out);

#endif
