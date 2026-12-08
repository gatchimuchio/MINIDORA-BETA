#ifndef MD_WEB_PRIVACY_H
#define MD_WEB_PRIVACY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Derived in memory from this conversation's sealed originals, never journaled. */
typedef struct { uint16_t *values; size_t used; bool unavailable; } MdPrivateTurn;
typedef struct { const MdPrivateTurn *turns; size_t count; bool replay, withheld; } MdWebDisclosure;
void md_private_read(MdPrivateTurn *out,const char *text,size_t bytes);
void md_private_release(MdPrivateTurn *turn);
bool md_private_allows(const MdWebDisclosure *policy,const char *candidate,bool url);

#endif
