#ifndef MD_DOCUMENT_H
#define MD_DOCUMENT_H

#include "../internal.h"
#include "../common/ocr_layout.h"
#include "web_receipt.h"

typedef struct {
    const char *part, *sha256;
    size_t first_row, first_column, last_row, last_column, page_number;
    MdOcrLayout ocr;
} MdDocumentProjection;

typedef struct {
    const MdJsonNode *label, *source, *text;
    int projection;
} MdDocumentView;

bool md_document_projection_read(const MdJson *record, int node, MdDocumentProjection *projection);
void md_document_projection_write(MdWriter *writer, const MdDocumentProjection *projection);
MdStatus md_session_submit_projected(MdSession *session, const char *label, const char *source,
                                     const char *text, size_t bytes, const MdDocumentProjection *projection,
                                     MdResult *result);

enum { MD_REVIEW_FIELDS = 8, MD_REVIEW_WITNESSES = 4 };
typedef struct { size_t line, begin, end, value_begin, value_end; } MdFieldWitness;
typedef struct {
    MdFieldWitness witness[MD_REVIEW_WITNESSES];
    size_t shown, matched, gaps;
    bool conflict;
} MdFieldObservation;

/* Ranges address the retained UTF-8 text (page text for projected documents). */
void md_document_field(const char *text, size_t bytes, const char *label, size_t length,
                       MdFieldObservation *result);
bool md_document_read(const MdJson *record, MdDocumentView *document);
bool md_document_encode(const MdScope *scope, size_t turn, const char *label, const char *source,
                        const char *text, size_t n, const MdDocumentProjection *projection,
                        char wire[MD_WIRE_CAP]);

bool md_document_encode_web(const MdScope *scope, size_t turn, const char *id,
                             const char *host, const MdWebObservation *observation, bool rich,
                             char wire[MD_WIRE_CAP]);

#endif
