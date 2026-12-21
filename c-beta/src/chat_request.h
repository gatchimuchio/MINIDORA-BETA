/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_REQUEST_H
#define MD_CHAT_REQUEST_H
/* Request interpretation is distinct from statements, evidence and surface
 * generation. An unfulfilled requested artifact must never be reported as
 * a confirmed fact or fulfilled merely because formatting was applied. */
typedef enum { R_EXPOSITION, R_SOURCE_SUMMARY, R_SOURCE_REWRITE, R_UNSUPPORTED } RequestKind;
typedef enum { R_PARAGRAPHS, R_BULLETS, R_TABLE } RequestLayout;
typedef struct {
    RequestKind kind;
    RequestLayout layout;
    bool handled,english,brief,missing,unsupported_constraint;
    char *topic,*source;
} RequestPlan;
bool request_parse(const Knowledge *k,const char *input,RequestPlan *p);
void request_free(RequestPlan *p);
bool request_evidence(const Knowledge *k,const RequestPlan *p,const char *input,Evidence *e);
#endif
