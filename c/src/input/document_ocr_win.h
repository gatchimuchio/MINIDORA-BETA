#ifndef MD_DOCUMENT_OCR_WIN_H
#define MD_DOCUMENT_OCR_WIN_H

#include "document_media.h"

/* Called only in the time- and memory-bounded native reader worker. */
MdMediaStatus md_ocr_grayscale(const char *assets,const unsigned char *gray,size_t width,size_t height,
                               char text[MD_DOCUMENT_LIMIT+1],size_t *length,MdOcrLayout *layout);
#endif
