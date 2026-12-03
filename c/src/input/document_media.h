#ifndef MD_DOCUMENT_MEDIA_H
#define MD_DOCUMENT_MEDIA_H

#include "../md.h"
#include "../common/ocr_layout.h"

#define MD_MEDIA_INPUT_LIMIT 192000u
#define MD_MEDIA_PDF_INPUT_LIMIT 256000u
#define MD_MEDIA_PART_LIMIT 64u

typedef enum {
    MD_MEDIA_OK, MD_MEDIA_INVALID, MD_MEDIA_UNSUPPORTED, MD_MEDIA_LIMIT,
    MD_MEDIA_PART_REQUIRED, MD_MEDIA_PART_NOT_FOUND, MD_MEDIA_NO_TEXT,
    MD_MEDIA_UNAVAILABLE, MD_MEDIA_ENCRYPTED, MD_MEDIA_WORK_LIMIT
} MdMediaStatus;

typedef enum { MD_MEDIA_TEXT, MD_MEDIA_XLSX, MD_MEDIA_PDF, MD_MEDIA_IMAGE_OCR } MdMediaKind;

bool md_document_media_plain_text(const char *label);

typedef struct {
    MdMediaKind kind;
    char part[MD_DOCUMENT_LABEL_LIMIT+1];
    char text[MD_DOCUMENT_LIMIT+1];
    size_t bytes;
    size_t first_row, first_column, last_row, last_column;
    size_t page_number, page_count;
    MdMediaStatus page_status;
    char raw_sha256[65];
    MdOcrLayout ocr;
} MdMediaDocument;

/* Decode a caller-authorized, bounded local snapshot in memory. XLSX text
   is RFC 4180 CSV for one worksheet. The original 1-based cell is the
   projection's origin plus its zero-based CSV row and column. */
MdMediaStatus md_document_media_extract(const char *label, const void *data, size_t bytes,
                                        const char *part, MdMediaDocument *out);
MdMediaStatus md_document_media_read(const char *label,const void *data,size_t bytes,const char *part,
                                     const char *ocr_assets,MdMediaDocument *out);
/* A numeric PDF selector reads one page. "all" or no selector reads a PDF's
   pages in order from one snapshot, retaining a status for every page.
   A rejected whole PDF snapshot is retained as one part without page coordinates
   if its structure, encryption or source page count prevented extraction. */
MdMediaStatus md_document_media_read_parts(const char *label,const void *data,size_t bytes,
                                          const char *part,const char *ocr_assets,
                                          MdMediaDocument *out,size_t capacity,size_t *count);
bool md_document_media_sha256(const void *data,size_t bytes,char out[65]);

#endif
