#ifndef MD_DOCUMENT_H
#define MD_DOCUMENT_H

#include "../internal.h"
#include "../common/ocr_layout.h"
#include "web_receipt.h"

typedef enum {
    MD_DOCUMENT_PAGE_READABLE,
    MD_DOCUMENT_PAGE_NO_TEXT,
    MD_DOCUMENT_PAGE_FAILED,
    MD_DOCUMENT_PAGE_LIMIT,
    MD_DOCUMENT_PAGE_INVALID,
    MD_DOCUMENT_PAGE_ENCRYPTED
} MdDocumentPageStatus;

typedef struct {
    const char *part, *sha256;
    size_t first_row, first_column, last_row, last_column, page_number;
    MdOcrLayout ocr;
    size_t page_count; /* Set only for a whole-document projection. */
    MdDocumentPageStatus page_status; /* Whole-file failures have no projection coordinates. */
    size_t external_text_bytes; /* PDF text referenced from the sealed bundle. */
} MdDocumentProjection;

enum { MD_DOCUMENT_PDF_PAGES = 64 };

typedef struct {
    const char *text;
    size_t bytes;
    MdDocumentProjection projection;
} MdPdfPage;

typedef struct {
    const void *original;
    size_t original_size, count;
    const unsigned char *data;
    size_t size, offsets[MD_DOCUMENT_PDF_PAGES];
    char sha256[65];
} MdPdfBundle;

/* All ranges are borrowed from the validated journal attachment. */
bool md_pdf_bundle_read(const void *data,size_t bytes,MdPdfBundle *out);
bool md_pdf_bundle_page(const MdPdfBundle *bundle,size_t index,MdPdfPage *page);
void md_pdf_page_externalize(MdPdfPage *page);
bool md_pdf_bundle_pack(const void *original,size_t bytes,const MdPdfPage *pages,size_t count,
                        MdBinaryOutput *output);

typedef struct {
    const MdJsonNode *label, *source, *text;
    int projection;
    size_t external_text_bytes, page_number;
    bool csv;
    unsigned confidence; /* Millionths, present only when has_confidence is true. */
    bool has_confidence;
} MdDocumentView;

enum { MD_DOCUMENT_CONFIDENCE_MAX = 1000000 };
bool md_document_confidence_parse(const char *text, size_t length, unsigned *confidence);
bool md_document_confidence_node(const MdJson *record, int node, unsigned *confidence);
void md_document_confidence_write(MdWriter *writer, unsigned confidence);
MdStatus md_session_submit_document_confidence(MdSession *session, const char *label, const char *source,
                                               const char *text, size_t bytes, unsigned confidence,
                                               MdResult *result);

bool md_document_projection_read(const MdJson *record, int node, MdDocumentProjection *projection);
void md_document_projection_write(MdWriter *writer, const MdDocumentProjection *projection);
const char *md_document_page_status_name(MdDocumentPageStatus status);
bool md_document_projection_unreadable(const MdDocumentProjection *projection);
MdStatus md_session_submit_projected(MdSession *session, const char *label, const char *source,
                                     const char *text, size_t bytes, const MdDocumentProjection *projection,
                                     MdResult *result);
MdStatus md_session_submit_document_keyed(MdSession *session,const char *label,const char *source,
                                          const char *text,size_t bytes,const char *input_id,
                                          unsigned input_version,size_t expected_turn,MdResult *result);
MdStatus md_session_submit_projected_keyed(MdSession *session,const char *label,const char *source,
                                           const char *text,size_t bytes,const MdDocumentProjection *projection,
                                           const void *content,size_t content_bytes,const char *input_id,
                                           unsigned input_version,size_t expected_turn,MdResult *result);
MdStatus md_session_submit_pdf_keyed(MdSession *session,const char *label,const char *source,
                                     const void *data,size_t bytes,const char *input_id,
                                     unsigned input_version,size_t expected_turn,MdResult *result);

enum { MD_REVIEW_FIELDS = 8, MD_REVIEW_WITNESSES = 4 };
enum { MD_DISCOVERED_FIELDS = 16 };
typedef struct { const char *text; size_t length; } MdDocumentFieldLabel;

/* Append distinct labels in source order, borrowing spans of retained text.
   Return false if a new label would exceed the shared capacity. */
bool md_document_discover_fields(const char *text, size_t bytes,
                                 MdDocumentFieldLabel labels[MD_DISCOVERED_FIELDS], size_t *count);

typedef struct { size_t line, begin, end, value_begin, value_end; } MdFieldWitness;
typedef struct {
    MdFieldWitness witness[MD_REVIEW_WITNESSES];
    size_t shown, matched, gaps;
    bool conflict;
} MdFieldObservation;

typedef void (*MdDocumentFieldVisitor)(void *context,const MdFieldWitness *witness);
/* Visit each hit in source order. The borrowed witness addresses the retained UTF-8
   bytes, or page text for a projection. An empty value span marks an uncertain hit. */
void md_document_visit_field(const char *text,size_t bytes,const char *label,size_t length,
                             MdDocumentFieldVisitor visit,void *context);

/* Ranges address the retained UTF-8 text (page text for projected documents). */
void md_document_field(const char *text, size_t bytes, const char *label, size_t length,
                       MdFieldObservation *result);
/* Inspect direct document-level records only. Ranges address the retained UTF-8 text. */
void md_document_direct_field(const char *text, size_t bytes, const char *label, size_t length,
                              MdFieldObservation *result);
/* Bind each observed field to its explicitly named subject and record both locations. */
enum { MD_BOUND_FIELD_WITNESSES = 16 };
enum { MD_BOUND_FIELD_VALUE_BYTES = 1536 };
typedef struct {
    struct {
        MdFieldWitness binding, value;
        char decoded_value[MD_BOUND_FIELD_VALUE_BYTES];
        size_t decoded_bytes;
    } pairs[MD_BOUND_FIELD_WITNESSES];
    size_t count;
    bool gap, limited;
} MdBoundFieldObservation;
bool md_document_bound_field(const char *text, size_t bytes, const char *subject, const char *label,
                             MdBoundFieldObservation *result);
bool md_document_bound_csv_field(const char *text, size_t bytes, const char *subject, const char *label,
                                 MdBoundFieldObservation *result);
typedef enum {
    MD_DOCUMENT_RANGE_ABSENT,
    MD_DOCUMENT_RANGE_FOUND,
    MD_DOCUMENT_RANGE_UNCERTAIN
} MdDocumentRangeStatus;

typedef struct {
    MdJsonSpan issuer, metric, period, issued, low, high, unit, statement;
    unsigned issue_date, scale;
    char currency;
} MdDocumentRange;

/* The spans address original text. Bounds contain only a signed decimal. */
MdDocumentRangeStatus md_document_range(const char *text, size_t bytes,
                                        const char *issuer, size_t issuer_bytes,
                                        const char *metric, size_t metric_bytes,
                                        unsigned year, MdDocumentRange *out);
bool md_document_metric_same(const char *left, MdJsonSpan a, const char *right, MdJsonSpan b);

/* An accepted UTF-8 attachment may retain a leading signature as source bytes. */
size_t md_document_content_start(const char *text,size_t bytes);

enum { MD_DOCUMENT_SEARCH_LINES = 4 };
typedef struct { size_t number; MdJsonSpan span; } MdDocumentLine;
typedef struct {
    MdDocumentLine lines[MD_DOCUMENT_SEARCH_LINES];
    size_t matched, shown, overlong;
} MdDocumentLineSearch;

/* Scan retained UTF-8 bytes once, with positions in the original byte space. */
MdDocumentLineSearch md_document_find_lines(const char *text,MdJsonSpan range,
                                            const char *term,size_t length,size_t show);
bool md_document_csv_name(const char *label);
bool md_document_csv_text(const char *text, size_t bytes);
bool md_document_read(const MdJson *record, MdDocumentView *document);
bool md_document_encode(const MdScope *scope, size_t turn, const char *label, const char *source,
                        const char *text, size_t n, const MdDocumentProjection *projection, bool csv,
                        char wire[MD_WIRE_CAP]);

bool md_document_encode_with_confidence(const MdScope *scope, size_t turn, const char *label, const char *source,
                                        const char *text, size_t n, const MdDocumentProjection *projection,
                                        bool csv, const unsigned *confidence, char wire[MD_WIRE_CAP]);

bool md_document_encode_web(const MdScope *scope, size_t turn, const char *id,
                             const char *host, const MdWebObservation *observation, bool rich,
                             const char *candidate_published, const char *candidate_listing_action,
                             size_t candidate_number,
                             char wire[MD_WIRE_CAP]);

typedef struct {
    const void *data;
    size_t size;
    const MdRecorded *owner;
} MdDocumentReport;

extern const char md_document_report_name[];
extern const char md_document_search_report_name[];
/* Select the ordinary artifact or established structured-report size bound. */
size_t md_document_output_limit(const MdJson *decision, int root, int descriptor);
/* Resolve the current judgment's documentary report within one scope.
   Saved decisions are parsed from the current effective record. A non-NULL
   fresh describes the not-yet-saved decision at count+1 (possibly empty).
   The returned original owner is NULL only for a fresh original. On no report
   or failure, out is empty. Report bytes are borrowed from the current owner. */
bool md_document_report_resolve(const MdScope *scope, const MdRecorded *records, size_t count,
                                size_t turn, const MdJson *decision, const MdBinaryOutput *fresh,
                                bool fresh_active, MdDocumentReport *out);

#endif
