#ifndef MD_WEB_RECEIPT_H
#define MD_WEB_RECEIPT_H

#include "../internal.h"
#include "../input/web_content.h"

#define MD_WEB_METHOD "https-get.v1"

typedef struct {
    MdWebResult response;
    MdWebContent content;
    MdWebStatus interpreted;
    MdWebRetryReference redirect_wait;
} MdWebObservation;

typedef struct {
    MdWebMode mode;
    bool rich;
    bool metered;
    bool wait_evidence;
    const char *previous_evidence, *previous_hash;
    const char *const *route_hosts;
    size_t route_host_count, route_limit;
} MdWebReceiptPolicy;


const char *md_web_status_label(MdWebStatus status);
void md_web_observe(MdWebObservation *observation, const char *host, MdWebMode mode);
bool md_web_has_material(const MdWebObservation *observation, MdWebMode mode);
void md_web_write_spans(MdWriter *writer, const MdWebContent *content);
/* Owned canonical wire. The caller releases it with free(). */
char *md_web_receipt_encode(const MdScope *scope,size_t turn,const char *id,
                            const char *url,const char *host,const MdWebObservation *observation,
                            const MdWebReceiptPolicy *policy);
/* Parsed node strings borrow the optional owned arena, or the fixed MdJson arena.
   The caller releases *arena after consuming the parse. */
bool md_web_receipt_parse(MdJson *parsed,const char *wire,char **arena);
bool md_web_receipt_decode(const MdScope *scope,size_t turn,const char *id,
                            const char *url,const char *host,const char *wire,const MdJson *parsed,
                            const MdWebReceiptPolicy *policy,const char *entity,size_t entity_bytes,
                            MdWebObservation *observation);

#endif
