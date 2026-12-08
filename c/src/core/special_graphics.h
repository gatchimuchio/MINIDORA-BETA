#ifndef MD_SPECIAL_GRAPHICS_H
#define MD_SPECIAL_GRAPHICS_H

#include <stddef.h>
#include <stdint.h>

#define MD_GRAPHICS_SIDE_LIMIT 2048u
#define MD_GRAPHICS_SHAPE_LIMIT 16u
#define MD_GRAPHICS_GROUP_LIMIT 48u
#define MD_GRAPHICS_INPUT_LIMIT 192000u
#define MD_GRAPHICS_PNG_LIMIT (6u*1024u*1024u)

typedef enum {
    MD_GRAPHICS_OK, MD_GRAPHICS_INVALID, MD_GRAPHICS_UNSUPPORTED,
    MD_GRAPHICS_LIMIT, MD_GRAPHICS_NO_MEMORY
} MdGraphicsStatus;

typedef enum {
    MD_GRAPHICS_RECTANGLE, MD_GRAPHICS_CIRCLE, MD_GRAPHICS_TRIANGLE
} MdGraphicsShapeKind;

typedef struct {
    MdGraphicsShapeKind kind;
    size_t x, y, width, height;
    uint32_t rgba; /* 0xRRGGBBAA */
} MdGraphicsShape;

typedef struct {
    unsigned char *data;
    size_t length;
} MdGraphicsBytes;

typedef struct {
    const char *label, *exact;
    int permille; /* Signed geometry on one common magnitude scale. */
    size_t count, missing;
} MdGraphicsBar;

/* Use a fresh output or release it before reuse. These operations produce
   bytes only; their callers decide whether an authorized effect can save them. */
MdGraphicsStatus md_graphics_draw(size_t width,size_t height,uint32_t background,
                                  const MdGraphicsShape *shapes,size_t count,MdGraphicsBytes *out);
MdGraphicsStatus md_graphics_fill_image(const void *data,size_t length,size_t x,size_t y,
                                        size_t width,size_t height,uint32_t rgba,MdGraphicsBytes *out);
MdGraphicsStatus md_graphics_chart(const char *title,const MdGraphicsBar *bars,size_t count,
                                   MdGraphicsBytes *out);
MdGraphicsStatus md_graphics_chart_with_omitted(const char *title,const MdGraphicsBar *bars,size_t count,
                                                size_t omitted_missing,MdGraphicsBytes *out);
void md_graphics_release(MdGraphicsBytes *bytes);

#endif
