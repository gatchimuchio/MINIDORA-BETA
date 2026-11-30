#ifndef MD_DOCUMENT_H
#define MD_DOCUMENT_H

#include "../internal.h"
#include "web_receipt.h"

typedef struct {
    const MdJsonNode *label, *source, *text;
} MdDocumentView;

bool md_document_read(const MdJson *record, MdDocumentView *document);
bool md_document_encode(const MdScope *scope, size_t turn, const char *label, const char *source,
                        const char *text, size_t n, char wire[MD_WIRE_CAP]);

bool md_document_encode_web(const MdScope *scope, size_t turn, const char *id,
                             const char *host, const MdWebObservation *observation, bool rich,
                             char wire[MD_WIRE_CAP]);

#endif
