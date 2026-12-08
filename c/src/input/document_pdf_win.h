#ifndef MD_DOCUMENT_PDF_WIN_H
#define MD_DOCUMENT_PDF_WIN_H

#include "document_media.h"

MdMediaStatus md_document_raster_read(const void *data,size_t bytes,const char *page,
                                      bool image,const char *ocr_assets,MdMediaDocument *out,char *pdf_text);
MdMediaStatus md_document_raster_read_pages(const void *data,size_t bytes,const char *ocr_assets,
                                            MdMediaDocument *out,size_t capacity,size_t *count,char *pdf_text);
/* Internal child-process entry. The handle grants access to one anonymous
   mapping only. OCR assets, when requested, are pinned local library/model files. */
int md_document_pdf_worker(const char *handle_text);

#endif
