#ifndef MINIDORA_WEB_TRANSPORT_H
#define MINIDORA_WEB_TRANSPORT_H

#include "web.h"

#define WEB_TOTAL_MS 10000
#define WEB_DNS_MS 2000u
#define WEB_CONNECT_MS 3000
#define WEB_IDLE_MS 2500
#define WEB_RESPONSE_LIMIT 8192
#define WEB_PEER_LIMIT 32

bool md_web_public_ipv4(const unsigned char *address);
bool md_web_public_ipv6(const unsigned char *address);
bool md_web_entity_text(const char *media_type,const char *body,size_t bytes,bool ascii_only,bool markup);
void md_web_capture_location(MdWebResult *result, const char *value, size_t size);
MdWebStatus md_web_transport_failure(MdWebResult *result, MdWebStatus status,
                                      const char *stage, unsigned code);
#ifdef MD_USE_LIBCURL
MdWebStatus md_web_posix_fetch(const char *url, const char *host, MdWebResult *result,
                              unsigned remaining_ms);
#endif

#endif
