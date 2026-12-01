#ifndef MD_DOCUMENT_PDF_WIN_H
#define MD_DOCUMENT_PDF_WIN_H

#include "document_media.h"

MdMediaStatus md_document_pdf_extract(const void *data, size_t bytes, const char *page,
                                      MdMediaDocument *out);
/* Internal child-process entry. The handle grants access to one anonymous
   mapping only. The worker does not accept paths, commands or network inputs. */
int md_document_pdf_worker(const char *handle_text);

#endif
