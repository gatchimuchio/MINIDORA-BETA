#include "special_graphics.h"
#include "graphics_codec.h"

#include "../common/json.h"

#include <stdbool.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MD_GRAPHICS_DRAW_BUDGET 16777216u
#define MD_GRAPHICS_SVG_LIMIT 262144u

static bool rectangle_fits(size_t image_width,size_t image_height,size_t x,size_t y,
                           size_t width,size_t height)
{
    return width && height && x < image_width && y < image_height &&
        width <= image_width-x && height <= image_height-y;
}

static void write_color(unsigned char *pixel,uint32_t rgba)
{
    pixel[0] = (unsigned char)(rgba>>24);
    pixel[1] = (unsigned char)(rgba>>16);
    pixel[2] = (unsigned char)(rgba>>8);
    pixel[3] = (unsigned char)rgba;
}

static bool shape_covers(MdGraphicsShapeKind kind,size_t x,size_t y,size_t width,size_t height)
{
    int64_t px = (int64_t)(2u*x+1u)-(int64_t)width, py = (int64_t)(2u*y+1u);
    if (kind == MD_GRAPHICS_CIRCLE) {
        int64_t delta_y = py-(int64_t)height;
        return px*px+delta_y*delta_y <= (int64_t)(width*width);
    }
    if (kind == MD_GRAPHICS_TRIANGLE)
        return 2*(int64_t)height*(px < 0 ? -px : px) <= (int64_t)width*py;
    return true;
}

static void paint(MdGraphicsRaster *image,const MdGraphicsShape *shape)
{
    for (size_t y=0;y<shape->height;++y) {
        unsigned char *pixel = image->pixels+4u*((shape->y+y)*image->width+shape->x);
        for (size_t x=0;x<shape->width;++x,pixel+=4)
            if (shape_covers(shape->kind,x,y,shape->width,shape->height)) write_color(pixel,shape->rgba);
    }
}

MdGraphicsStatus md_graphics_draw(size_t width,size_t height,uint32_t background,
                                  const MdGraphicsShape *shapes,size_t count,MdGraphicsBytes *out)
{
    if (!out) return MD_GRAPHICS_INVALID;
    *out = (MdGraphicsBytes){0};
    if (!width || !height || (count && !shapes)) return MD_GRAPHICS_INVALID;
    if (width > MD_GRAPHICS_SIDE_LIMIT || height > MD_GRAPHICS_SIDE_LIMIT || count > MD_GRAPHICS_SHAPE_LIMIT)
        return MD_GRAPHICS_LIMIT;
    size_t remaining = MD_GRAPHICS_DRAW_BUDGET;
    for (size_t i=0;i<count;++i) {
        const MdGraphicsShape *shape = &shapes[i];
        if (shape->kind < MD_GRAPHICS_RECTANGLE || shape->kind > MD_GRAPHICS_TRIANGLE ||
            !rectangle_fits(width,height,shape->x,shape->y,shape->width,shape->height) ||
            (shape->kind == MD_GRAPHICS_CIRCLE && shape->width != shape->height)) return MD_GRAPHICS_INVALID;
        size_t candidates = shape->width*shape->height;
        if (candidates > remaining) return MD_GRAPHICS_LIMIT;
        remaining -= candidates;
    }
    MdGraphicsRaster image = {malloc(4u*width*height),width,height};
    if (!image.pixels) return MD_GRAPHICS_NO_MEMORY;
    const MdGraphicsShape canvas = {MD_GRAPHICS_RECTANGLE,0,0,width,height,background};
    paint(&image,&canvas);
    for (size_t i=0;i<count;++i) paint(&image,&shapes[i]);
    MdGraphicsStatus status = md_graphics_encode_png(&image,out);
    free(image.pixels);
    return status;
}

MdGraphicsStatus md_graphics_fill_image(const void *data,size_t length,size_t x,size_t y,
                                        size_t width,size_t height,uint32_t rgba,MdGraphicsBytes *out)
{
    if (!out) return MD_GRAPHICS_INVALID;
    *out = (MdGraphicsBytes){0};
    if (!data || !length || !width || !height) return MD_GRAPHICS_INVALID;
    if (length > MD_GRAPHICS_INPUT_LIMIT) return MD_GRAPHICS_LIMIT;
    MdGraphicsRaster image = {0};
    MdGraphicsStatus status = md_graphics_decode(data,length,&image);
    if (status != MD_GRAPHICS_OK) return status;
    if (rectangle_fits(image.width,image.height,x,y,width,height)) {
        const MdGraphicsShape shape = {MD_GRAPHICS_RECTANGLE,x,y,width,height,rgba};
        paint(&image,&shape);
        status = md_graphics_encode_png(&image,out);
    } else {
        status = MD_GRAPHICS_INVALID;
    }
    free(image.pixels);
    return status;
}

typedef struct {
    char *text;
    size_t length, capacity;
    MdGraphicsStatus status;
} Svg;

static bool append_svg(Svg *svg,const char *text,size_t length)
{
    if (svg->status != MD_GRAPHICS_OK) return false;
    if (length > MD_GRAPHICS_SVG_LIMIT-svg->length) {
        svg->status = MD_GRAPHICS_LIMIT;
        return false;
    }
    size_t wanted = svg->length+length+1;
    if (wanted > svg->capacity) {
        size_t capacity = svg->capacity ? svg->capacity*2u : 1024u;
        if (capacity < wanted) capacity = wanted;
        if (capacity > MD_GRAPHICS_SVG_LIMIT+1u) capacity = MD_GRAPHICS_SVG_LIMIT+1u;
        char *next = realloc(svg->text,capacity);
        if (!next) {
            svg->status = MD_GRAPHICS_NO_MEMORY;
            return false;
        }
        svg->text = next;
        svg->capacity = capacity;
    }
    memcpy(svg->text+svg->length,text,length);
    svg->length += length;
    svg->text[svg->length] = '\0';
    return true;
}

static bool svg_literal(Svg *svg,const char *text)
{
    return append_svg(svg,text,strlen(text));
}

static void svg_format(Svg *svg,const char *format,...)
{
    char buffer[224];
    va_list args;
    va_start(args,format);
    int n = vsnprintf(buffer,sizeof(buffer),format,args);
    va_end(args);
    if (n < 0 || (size_t)n >= sizeof(buffer)) svg->status = MD_GRAPHICS_LIMIT;
    else (void)append_svg(svg,buffer,(size_t)n);
}

static bool xml_text_valid(const char *text,size_t limit)
{
    size_t n = strlen(text);
    if (n > limit || !md_utf8_valid(text,n)) return false;
    for (size_t i=0;i<n;++i) {
        unsigned char ch = (unsigned char)text[i];
        if (ch < 0x20u && ch != '\t' && ch != '\r' && ch != '\n') return false;
        if (i+2 < n && ch == 0xefu && (unsigned char)text[i+1] == 0xbfu &&
            (unsigned char)text[i+2] >= 0xbeu) return false;
    }
    return true;
}

static void svg_escape(Svg *svg,const char *s,size_t visual_width)
{
    size_t at = 0, width = 0;
    while (s[at] && svg->status == MD_GRAPHICS_OK) {
        unsigned char c = (unsigned char)s[at];
        size_t bytes = c < 0x80u ? 1u : c < 0xe0u ? 2u : c < 0xf0u ? 3u : 4u;
        width += bytes == 1 ? 1u : 2u;
        if (visual_width && width > visual_width) {
            (void)svg_literal(svg,"…");
            return;
        }
        const unsigned char *encoded = (const unsigned char *)s+at;
        const char *escaped = NULL;
        if (bytes == 3 && encoded[0] == 0xe2u &&
            ((encoded[1] == 0x80u && encoded[2] >= 0xaau && encoded[2] <= 0xaeu) ||
             (encoded[1] == 0x81u && encoded[2] >= 0xa6u && encoded[2] <= 0xa9u))) escaped = "�";
        switch (c) {
            case '&': escaped = "&amp;"; break;
            case '<': escaped = "&lt;"; break;
            case '>': escaped = "&gt;"; break;
            case '"': escaped = "&quot;"; break;
            case '\'': escaped = "&apos;"; break;
            case '\t': escaped = "&#9;"; break;
            case '\r': escaped = "&#13;"; break;
            case '\n': escaped = "&#10;"; break;
            default: break;
        }
        if (escaped) (void)svg_literal(svg,escaped);
        else (void)append_svg(svg,s+at,bytes);
        at += bytes;
    }
}

static void svg_bar(Svg *svg,const MdGraphicsBar *bar,size_t row)
{
    const char *label = *bar->label ? bar->label : "(empty)";
    const char *exact = bar->count ? bar->exact : "—";
    int signed_width = bar->permille*236/1000;
    int left = signed_width < 0 ? 516+signed_width : 516;
    int width = signed_width < 0 ? -signed_width : signed_width;
    size_t y = 76u+row*36u;
    svg_format(svg,"<g><title>");
    svg_escape(svg,label,0);
    svg_literal(svg," · ");
    svg_escape(svg,exact,0);
    svg_format(svg," · n=%zu, missing=%zu</title><text x=\"20\" y=\"%zu\">",
               bar->count,bar->missing,y+15u);
    svg_escape(svg,label,25);
    svg_format(svg,"</text><rect x=\"%d\" y=\"%zu\" width=\"%d\" height=\"22\" fill=\"%s\"/>",
               left,y,width,signed_width < 0 ? "#b75042" : "#256783");
    svg_format(svg,"<text x=\"766\" y=\"%zu\" data-exact=\"",y+15u);
    svg_escape(svg,exact,0);
    svg_literal(svg,"\">");
    svg_escape(svg,exact,30);
    svg_format(svg,"</text><text x=\"1036\" y=\"%zu\" text-anchor=\"end\">%zu / %zu</text></g>\n",
               y+15u,bar->count,bar->missing);
}

MdGraphicsStatus md_graphics_chart(const char *title,const MdGraphicsBar *bars,size_t count,
                                   MdGraphicsBytes *out)
{
    return md_graphics_chart_with_omitted(title,bars,count,0,out);
}

MdGraphicsStatus md_graphics_chart_with_omitted(const char *title,const MdGraphicsBar *bars,size_t count,
                                                size_t omitted_missing,MdGraphicsBytes *out)
{
    if (!out) return MD_GRAPHICS_INVALID;
    *out = (MdGraphicsBytes){0};
    if (!title || !*title || !bars || !count || !xml_text_valid(title,512u)) return MD_GRAPHICS_INVALID;
    if (count > MD_GRAPHICS_GROUP_LIMIT) return MD_GRAPHICS_LIMIT;
    size_t missing = omitted_missing, samples = 0;
    for (size_t i=0;i<count;++i) {
        const MdGraphicsBar *bar = &bars[i];
        if (!bar->label || !xml_text_valid(bar->label,4096u) ||
            bar->permille < -1000 || bar->permille > 1000 ||
            (bar->count ? !bar->exact || !*bar->exact || !xml_text_valid(bar->exact,4096u) : bar->permille != 0))
            return MD_GRAPHICS_INVALID;
        if (bar->count > SIZE_MAX-samples || bar->missing > SIZE_MAX-missing) return MD_GRAPHICS_LIMIT;
        samples += bar->count;
        missing += bar->missing;
    }
    Svg svg = {0};
    size_t height = 92u+count*36u;
    svg_format(&svg,"<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 1056 %zu\" role=\"img\">\n<title>",height);
    svg_escape(&svg,title,0);
    svg_literal(&svg,"</title>\n<rect width=\"100%\" height=\"100%\" fill=\"white\"/>\n"
                     "<g font-family=\"sans-serif\" font-size=\"14\" fill=\"#20303c\">"
                     "<text x=\"20\" y=\"30\" font-size=\"21\" font-weight=\"bold\">");
    svg_escape(&svg,title,65);
    svg_format(&svg,"</text><text x=\"20\" y=\"60\">n=%zu, missing=%zu</text>",samples,missing);
    svg_format(&svg,"<text x=\"516\" y=\"60\" text-anchor=\"middle\">0</text>"
               "<text x=\"1036\" y=\"60\" text-anchor=\"end\">n / missing</text>"
               "<line x1=\"516\" x2=\"516\" y1=\"69\" y2=\"%zu\" stroke=\"#9ca9b1\"/>\n",height-14u);
    for (size_t i=0;i<count;++i) svg_bar(&svg,&bars[i],i);
    svg_literal(&svg,"</g></svg>\n");
    if (svg.status != MD_GRAPHICS_OK) {
        free(svg.text);
        return svg.status;
    }
    *out = (MdGraphicsBytes){(unsigned char *)svg.text,svg.length};
    return MD_GRAPHICS_OK;
}

void md_graphics_release(MdGraphicsBytes *bytes)
{
    if (bytes) {
        free(bytes->data);
        *bytes = (MdGraphicsBytes){0};
    }
}
