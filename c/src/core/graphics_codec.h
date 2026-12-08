#ifndef MD_GRAPHICS_CODEC_H
#define MD_GRAPHICS_CODEC_H

#include "special_graphics.h"

typedef struct {
    unsigned char *pixels;
    size_t width,height;
} MdGraphicsRaster;

MdGraphicsStatus md_graphics_decode(const void *data,size_t length,MdGraphicsRaster *out);
MdGraphicsStatus md_graphics_encode_png(const MdGraphicsRaster *image,MdGraphicsBytes *out);

#endif
