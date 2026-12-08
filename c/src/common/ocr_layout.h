#ifndef MD_OCR_LAYOUT_H
#define MD_OCR_LAYOUT_H

#include <stddef.h>

/* Bounded by the document/JSONL evidence envelope. Coordinates are half-open
   pixels on the source raster; byte spans refer to the joined OCR lines. */
#define MD_OCR_LINES 32u
#define MD_OCR_SIDE 2048u
typedef struct { size_t begin,end,x,y,width,height; } MdOcrLine;
typedef struct { size_t width,height,count; MdOcrLine line[MD_OCR_LINES]; } MdOcrLayout;
#endif
