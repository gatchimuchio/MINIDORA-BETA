#include "graphics_codec.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#if defined(MD_USE_LIBJPEG) && !defined(_WIN32)
#include <setjmp.h>
#include <stdio.h>
#include <jpeglib.h>
#include <jerror.h>
#if JPEG_LIB_VERSION >= 80 || defined(MEM_SRCDST_SUPPORTED)
#define MD_JPEG_MEMORY_SOURCE
#endif
#endif

static const unsigned char png_signature[] = {137,80,78,71,13,10,26,10};
static const unsigned short length_base[] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,
    35,43,51,59,67,83,99,115,131,163,195,227,258};
static const unsigned char length_bits[] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,
    4,4,4,4,5,5,5,5,0};
static const unsigned short distance_base[] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,
    257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
static const unsigned char distance_bits[] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,
    10,10,11,11,12,12,13,13};

static uint32_t big_endian(const unsigned char *p)
{
    return (uint32_t)p[0]<<24 | (uint32_t)p[1]<<16 | (uint32_t)p[2]<<8 | p[3];
}

static void put_big_endian(unsigned char *p,uint32_t n)
{
    p[0] = (unsigned char)(n>>24);
    p[1] = (unsigned char)(n>>16);
    p[2] = (unsigned char)(n>>8);
    p[3] = (unsigned char)n;
}

static void crc_table(uint32_t table[256])
{
    for (unsigned i=0;i<256u;++i) {
        uint32_t crc = i;
        for (unsigned bit=0;bit<8u;++bit)
            crc = (crc>>1) ^ ((crc&1u) ? UINT32_C(0xedb88320) : 0u);
        table[i] = crc;
    }
}

static uint32_t png_crc(const uint32_t table[256],const unsigned char *p,size_t n)
{
    uint32_t crc = UINT32_MAX;
    for (size_t i=0;i<n;++i) crc = (crc>>8)^table[(crc^p[i])&255u];
    return ~crc;
}

static uint32_t adler(const unsigned char *p,size_t n)
{
    uint32_t low = 1, high = 0;
    while (n) {
        size_t part = n < 5552u ? n : 5552u;
        for (size_t i=0;i<part;++i) {
            low += *p++;
            high += low;
        }
        low %= 65521u;
        high %= 65521u;
        n -= part;
    }
    return high<<16 | low;
}

typedef struct {
    const unsigned char *data;
    size_t bits,at;
    bool failed;
} BitsIn;

static unsigned read_bits(BitsIn *s,unsigned count)
{
    if (count > s->bits-s->at) {
        s->failed = true;
        return 0;
    }
    unsigned value = 0;
    for (unsigned i=0;i<count;++i,++s->at)
        value |= ((unsigned)(s->data[s->at/8u]>>(s->at%8u))&1u)<<i;
    return value;
}

typedef struct {
    unsigned short counts[16], symbols[288];
} Huffman;

/* Store symbols in canonical code order, grouped by bit length. */
static bool huffman_build(Huffman *h,const unsigned char *lengths,size_t n,bool allow_empty)
{
    *h = (Huffman){0};
    for (size_t i=0;i<n;++i) ++h->counts[lengths[i]];
    if (h->counts[0] == n) return allow_empty;
    unsigned short offsets[16] = {0};
    int slots = 1;
    for (size_t length=1;length<16;++length) {
        slots = 2*slots-h->counts[length];
        if (slots < 0) return false;
        if (length < 15) offsets[length+1] = (unsigned short)(offsets[length]+h->counts[length]);
    }
    if (slots && !(h->counts[1] == 1 && h->counts[0]+1u == n)) return false;
    for (size_t i=0;i<n;++i) {
        unsigned length = lengths[i];
        if (length) h->symbols[offsets[length]++] = (unsigned short)i;
    }
    return true;
}

static int huffman_next(BitsIn *s,const Huffman *h)
{
    unsigned code = 0, start = 0, offset = 0;
    for (unsigned length=1;length<16u;++length) {
        code = 2u*code+read_bits(s,1);
        if (s->failed) return -1;
        unsigned count = h->counts[length];
        if (code >= start && code-start < count) return h->symbols[offset+code-start];
        offset += count;
        start = 2u*(start+count);
    }
    return -1;
}

static bool fixed_codes(Huffman *literal,Huffman *distance)
{
    unsigned char sizes[288];
    memset(sizes,8,144);
    memset(sizes+144,9,112);
    memset(sizes+256,7,24);
    memset(sizes+280,8,8);
    if (!huffman_build(literal,sizes,288,false)) return false;
    memset(sizes,5,32);
    return huffman_build(distance,sizes,32,false);
}

static bool dynamic_codes(BitsIn *s,Huffman *literal,Huffman *distance)
{
    static const unsigned char order[] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    size_t literals = 257u+read_bits(s,5);
    size_t distances = 1u+read_bits(s,5);
    size_t codes = 4u+read_bits(s,4);
    if (s->failed || literals > 286u) return false;
    unsigned char sizes[19] = {0};
    for (size_t i=0;i<codes;++i) sizes[order[i]] = (unsigned char)read_bits(s,3);
    Huffman code_lengths;
    if (s->failed || !huffman_build(&code_lengths,sizes,19,false)) return false;
    unsigned char combined[320];
    const size_t total = literals+distances;
    size_t at = 0;
    while (at < total) {
        int symbol = huffman_next(s,&code_lengths);
        if (symbol < 0) return false;
        if (symbol < 16) {
            combined[at++] = (unsigned char)symbol;
            continue;
        }
        size_t repeat;
        unsigned char value = 0;
        if (symbol == 16) {
            if (!at) return false;
            value = combined[at-1];
            repeat = 3u+read_bits(s,2);
        } else if (symbol == 17) repeat = 3u+read_bits(s,3);
        else if (symbol == 18) repeat = 11u+read_bits(s,7);
        else return false;
        if (s->failed || repeat > total-at) return false;
        memset(combined+at,value,repeat);
        at += repeat;
    }
    return combined[256] && huffman_build(literal,combined,literals,false) &&
        huffman_build(distance,combined+literals,distances,true);
}

static bool decode_block(BitsIn *s,unsigned type,unsigned char *out,size_t cap,size_t *used,size_t window)
{
    if (!type) {
        s->at = (s->at+7u)&~(size_t)7u;
        unsigned length = read_bits(s,16), inverse = read_bits(s,16);
        if (s->failed || (length^inverse) != 65535u || length > cap-*used ||
            length > (s->bits-s->at)/8u) return false;
        memcpy(out+*used,s->data+s->at/8u,length);
        *used += length;
        s->at += 8u*length;
        return true;
    }
    Huffman literal,distance;
    if (type == 1 ? !fixed_codes(&literal,&distance) :
        type != 2 || !dynamic_codes(s,&literal,&distance)) return false;
    for (;;) {
        int symbol = huffman_next(s,&literal);
        if (symbol < 0) return false;
        if (symbol == 256) return true;
        if (symbol < 256) {
            if (*used == cap) return false;
            out[(*used)++] = (unsigned char)symbol;
            continue;
        }
        if (symbol > 285) return false;
        unsigned index = (unsigned)(symbol-257);
        size_t count = (unsigned)length_base[index]+read_bits(s,length_bits[index]);
        int code = huffman_next(s,&distance);
        if (code < 0 || code >= 30) return false;
        size_t back = (unsigned)distance_base[code]+read_bits(s,distance_bits[code]);
        if (s->failed || !back || back > *used || back > window || count > cap-*used) return false;
        for (size_t i=0;i<count;++i) {
            out[*used] = out[*used-back];
            ++*used;
        }
    }
}

static bool inflate_zlib(const unsigned char *p,size_t n,unsigned char *out,size_t expected)
{
    if (n < 6u || (p[0]&15u) != 8u || p[0]>>4 > 7u ||
        ((unsigned)p[0]*256u+p[1])%31u || (p[1]&32u)) return false;
    BitsIn data = {p+2,(n-6u)*8u,0,false};
    size_t used = 0, window = (size_t)1u<<((p[0]>>4)+8u);
    bool final;
    do {
        final = read_bits(&data,1) != 0;
        unsigned type = read_bits(&data,2);
        if (data.failed || !decode_block(&data,type,out,expected,&used,window)) return false;
    } while (!final);
    return used == expected && (data.at+7u)/8u == n-6u &&
        adler(out,expected) == big_endian(p+n-4u);
}

typedef struct {
    unsigned char *data;
    size_t capacity,length;
    unsigned holding,bits;
    bool failed;
} BitsOut;

static void write_bits(BitsOut *out,unsigned value,unsigned count)
{
    if (out->failed) return;
    out->holding |= value<<out->bits;
    out->bits += count;
    while (out->bits >= 8u) {
        if (out->length == out->capacity) {
            out->failed = true;
            return;
        }
        out->data[out->length++] = (unsigned char)out->holding;
        out->holding >>= 8;
        out->bits -= 8u;
    }
}

static unsigned reversed_code(unsigned value,unsigned count)
{
    unsigned reversed = 0;
    for (unsigned i=0;i<count;++i) {
        reversed = reversed*2u+(value&1u);
        value >>= 1;
    }
    return reversed;
}

static void write_fixed(BitsOut *out,unsigned symbol)
{
    unsigned code, bits;
    if (symbol <= 143u) { code=0x30u+symbol; bits=8; }
    else if (symbol <= 255u) { code=0x190u+symbol-144u; bits=9; }
    else if (symbol <= 279u) { code=symbol-256u; bits=7; }
    else { code=0xc0u+symbol-280u; bits=8; }
    write_bits(out,reversed_code(code,bits),bits);
}

static void write_match(BitsOut *out,size_t length,size_t distance)
{
    unsigned l = 0, d = 0;
    while (l+1u < sizeof length_bits && length >= length_base[l+1u]) ++l;
    while (d+1u < sizeof distance_bits && distance >= distance_base[d+1u]) ++d;
    write_fixed(out,257u+l);
    write_bits(out,(unsigned)(length-length_base[l]),length_bits[l]);
    write_bits(out,reversed_code(d,5),5);
    write_bits(out,(unsigned)(distance-distance_base[d]),distance_bits[d]);
}

static unsigned hash_three(const unsigned char *s)
{
    return ((unsigned)s[0]*251u*251u+(unsigned)s[1]*251u+s[2])&65535u;
}

/* A single previous match per three-byte hash keeps compression bounded. */
static bool deflate_fixed(const unsigned char *p,size_t n,unsigned char *out,size_t cap,size_t *used)
{
    uint32_t *last = calloc(65536u,sizeof(*last));
    if (!last) return false;
    BitsOut bits = {out,cap,0,0,0,false};
    write_bits(&bits,3,3);
    size_t at = 0;
    while (at < n && !bits.failed) {
        size_t count = 0, previous = 0;
        if (n-at >= 3u) {
            unsigned hash = hash_three(p+at);
            if (last[hash] && at-(last[hash]-1u) <= 32768u) {
                previous = last[hash]-1u;
                size_t max = n-at < 258u ? n-at : 258u;
                while (count < max && p[previous+count] == p[at+count]) ++count;
            }
            last[hash] = (uint32_t)(at+1u);
        }
        if (count < 3u) {
            write_fixed(&bits,p[at++]);
            continue;
        }
        write_match(&bits,count,at-previous);
        size_t next = at+count;
        for (++at;at<next && n-at>=3u;++at) last[hash_three(p+at)] = (uint32_t)(at+1u);
        at = next;
    }
    write_fixed(&bits,256);
    if (bits.bits) write_bits(&bits,0,8u-bits.bits);
    free(last);
    if (bits.failed) return false;
    *used = bits.length;
    return true;
}

static bool deflate_stored(const unsigned char *p,size_t n,unsigned char *out,size_t cap,size_t *used)
{
    size_t at = 0;
    while (n) {
        size_t part = n < 65535u ? n : 65535u;
        if (part+5u > cap-at) return false;
        unsigned inverse = (unsigned)part^65535u;
        out[at++] = part == n ? 1 : 0;
        out[at++] = (unsigned char)part;
        out[at++] = (unsigned char)(part>>8);
        out[at++] = (unsigned char)inverse;
        out[at++] = (unsigned char)(inverse>>8);
        memcpy(out+at,p,part);
        at += part;
        p += part;
        n -= part;
    }
    *used = at;
    return true;
}

typedef struct {
    size_t width,height;
    unsigned depth,color,interlace,channels;
    unsigned char palette[256][4];
    size_t colors,compressed_bytes;
    unsigned char *compressed;
    unsigned transparent[3];
    bool transparency;
} Png;

static bool png_depth(Png *image)
{
    switch (image->color) {
        case 0:
            image->channels = 1;
            return image->depth == 1 || image->depth == 2 || image->depth == 4 ||
                image->depth == 8 || image->depth == 16;
        case 3:
            image->channels = 1;
            return image->depth == 1 || image->depth == 2 || image->depth == 4 || image->depth == 8;
        case 2: image->channels = 3; break;
        case 4: image->channels = 2; break;
        case 6: image->channels = 4; break;
        default: return false;
    }
    return image->depth == 8 || image->depth == 16;
}

static bool legal_chunk_type(const unsigned char *type)
{
    for (size_t i=0;i<4u;++i)
        if (!((type[i] >= 'A' && type[i] <= 'Z') || (type[i] >= 'a' && type[i] <= 'z'))) return false;
    return !(type[2]&32u);
}

static bool read_palette(Png *image,const unsigned char *p,size_t n)
{
    if (image->colors || !n || n%3u || n > 768u || image->color == 0 || image->color == 4 ||
        (image->color == 3 && n/3u > ((size_t)1u<<image->depth))) return false;
    image->colors = n/3u;
    for (size_t i=0;i<image->colors;++i) {
        memcpy(image->palette[i],p+3u*i,3);
        image->palette[i][3] = 255;
    }
    return true;
}

static bool read_transparency(Png *image,const unsigned char *p,size_t n)
{
    if (image->transparency || !n) return false;
    if (image->color == 3) {
        if (n > image->colors) return false;
        for (size_t i=0;i<n;++i) image->palette[i][3] = p[i];
    } else {
        if (!((image->color == 0 && n == 2) || (image->color == 2 && n == 6))) return false;
        for (size_t i=0;i<n/2u;++i) {
            unsigned sample = (unsigned)p[2u*i]*256u+p[2u*i+1u];
            if (sample >= (1u<<image->depth)) return false;
            image->transparent[i] = sample;
        }
    }
    image->transparency = true;
    return true;
}

static MdGraphicsStatus scan_png(Png *image,const unsigned char *data,size_t length)
{
    if (length < 33u || memcmp(data,png_signature,sizeof png_signature) ||
        big_endian(data+8) != 13 || memcmp(data+12,"IHDR",4)) return MD_GRAPHICS_INVALID;
    uint32_t table[256];
    crc_table(table);
    if (png_crc(table,data+12,17) != big_endian(data+29)) return MD_GRAPHICS_INVALID;
    image->width = big_endian(data+16);
    image->height = big_endian(data+20);
    image->depth = data[24];
    image->color = data[25];
    image->interlace = data[28];
    if (!image->width || !image->height || !png_depth(image) || data[26] || data[27] || image->interlace > 1u)
        return MD_GRAPHICS_INVALID;
    if (image->width > MD_GRAPHICS_SIDE_LIMIT || image->height > MD_GRAPHICS_SIDE_LIMIT)
        return MD_GRAPHICS_LIMIT;
    image->compressed = malloc(length);
    if (!image->compressed) return MD_GRAPHICS_NO_MEMORY;
    bool idat = false, after_idat = false;
    size_t at = 33;
    while (length-at >= 12u) {
        size_t n = big_endian(data+at);
        const unsigned char *type = data+at+4, *p = type+4;
        if (n > length-at-12u || !legal_chunk_type(type) ||
            png_crc(table,type,n+4u) != big_endian(p+n)) return MD_GRAPHICS_INVALID;
        at += n+12u;
        if (!memcmp(type,"IEND",4))
            return !n && at == length && image->compressed_bytes ? MD_GRAPHICS_OK : MD_GRAPHICS_INVALID;
        if (!memcmp(type,"IDAT",4)) {
            if (after_idat || (image->color == 3 && !image->colors)) return MD_GRAPHICS_INVALID;
            memcpy(image->compressed+image->compressed_bytes,p,n);
            image->compressed_bytes += n;
            idat = true;
            continue;
        }
        if (idat) after_idat = true;
        if (!memcmp(type,"PLTE",4)) {
            if (idat || image->transparency || !read_palette(image,p,n)) return MD_GRAPHICS_INVALID;
        } else if (!memcmp(type,"tRNS",4)) {
            if (idat || !read_transparency(image,p,n)) return MD_GRAPHICS_INVALID;
        } else if (!memcmp(type,"IHDR",4)) return MD_GRAPHICS_INVALID;
        else if (!(type[0]&32u) || !memcmp(type,"acTL",4) || !memcmp(type,"fcTL",4) ||
                 !memcmp(type,"fdAT",4)) return MD_GRAPHICS_UNSUPPORTED;
    }
    return MD_GRAPHICS_INVALID;
}

typedef struct { size_t x,y,dx,dy; } Pass;

static const Pass passes[] = {{0,0,8,8}, {4,0,8,8}, {0,4,4,8}, {2,0,4,4},
                             {0,2,2,4}, {1,0,2,2}, {0,1,1,2}, {0,0,1,1}};

static size_t samples(size_t limit,size_t start,size_t delta)
{
    return start >= limit ? 0 : (limit-start+delta-1u)/delta;
}

static size_t packed_row(const Png *image,size_t width)
{
    return (width*image->channels*image->depth+7u)/8u;
}

static unsigned paeth(unsigned a,unsigned b,unsigned c)
{
    int pa = abs((int)b-(int)c), pb = abs((int)a-(int)c);
    int pc = abs((int)a+(int)b-2*(int)c);
    if (pa <= pb && pa <= pc) return a;
    return pb <= pc ? b : c;
}

static bool unfilter(unsigned char *p,size_t n,size_t step,const unsigned char *previous,unsigned filter)
{
    if (!filter) return true;
    if (filter > 4) return false;
    for (size_t i=0;i<n;++i) {
        unsigned a = i >= step ? p[i-step] : 0;
        unsigned b = previous ? previous[i] : 0;
        unsigned c = previous && i >= step ? previous[i-step] : 0;
        unsigned predictor;
        switch (filter) {
            case 1: predictor = a; break;
            case 2: predictor = b; break;
            case 3: predictor = (a+b)/2u; break;
            default: predictor = paeth(a,b,c); break;
        }
        p[i] = (unsigned char)((unsigned)p[i]+predictor);
    }
    return true;
}

static unsigned sample_value(const unsigned char *row,size_t at,unsigned depth)
{
    if (depth == 8) return row[at];
    if (depth == 16) return (unsigned)row[2u*at]*256u+row[2u*at+1u];
    size_t bit = at*depth;
    return ((unsigned)row[bit/8u]>>(8u-depth-bit%8u))&((1u<<depth)-1u);
}

static unsigned char sample_byte(unsigned value,unsigned depth)
{
    if (depth == 16) return (unsigned char)((value+128u)/257u);
    if (depth == 8) return (unsigned char)value;
    return (unsigned char)(value*255u/((1u<<depth)-1u));
}

static bool unpack_pixel(const Png *image,const unsigned char *row,size_t x,unsigned char *out)
{
    unsigned value[4];
    for (size_t i=0;i<image->channels;++i)
        value[i] = sample_value(row,x*image->channels+i,image->depth);
    if (image->color == 3) {
        if (value[0] >= image->colors) return false;
        memcpy(out,image->palette[value[0]],4);
        return true;
    }
    out[3] = 255;
    if (image->color == 0 || image->color == 4) {
        out[0] = out[1] = out[2] = sample_byte(value[0],image->depth);
        if (image->color == 4) out[3] = sample_byte(value[1],image->depth);
        else if (image->transparency && value[0] == image->transparent[0]) out[3] = 0;
    } else {
        for (size_t i=0;i<3u;++i) out[i] = sample_byte(value[i],image->depth);
        if (image->color == 6) out[3] = sample_byte(value[3],image->depth);
        else if (image->transparency && value[0] == image->transparent[0] &&
                 value[1] == image->transparent[1] && value[2] == image->transparent[2]) out[3] = 0;
    }
    return true;
}

static bool unpack_pass(const Png *image,Pass pass,size_t width,size_t height,unsigned char **source,
                        unsigned char *raster)
{
    size_t packed = packed_row(image,width);
    size_t step = (image->channels*image->depth+7u)/8u;
    const unsigned char *previous = NULL;
    for (size_t y=0;y<height;++y) {
        unsigned filter = *(*source)++;
        unsigned char *row = *source;
        if (!unfilter(row,packed,step,previous,filter)) return false;
        unsigned char *dest = raster+4u*((pass.y+y*pass.dy)*image->width+pass.x);
        for (size_t x=0;x<width;++x)
            if (!unpack_pixel(image,row,x,dest+4u*x*pass.dx)) return false;
        previous = row;
        *source += packed;
    }
    return true;
}

static MdGraphicsStatus decode_png(const unsigned char *data,size_t length,MdGraphicsRaster *out)
{
    Png image = {0};
    MdGraphicsStatus status = scan_png(&image,data,length);
    if (status != MD_GRAPHICS_OK) { free(image.compressed); return status; }
    size_t first = image.interlace ? 0u : 7u, end = image.interlace ? 7u : 8u;
    size_t width[8] = {0}, height[8] = {0}, bytes = 0;
    for (size_t i=first;i<end;++i) {
        width[i] = samples(image.width,passes[i].x,passes[i].dx);
        height[i] = samples(image.height,passes[i].y,passes[i].dy);
        if (width[i] && height[i]) bytes += (packed_row(&image,width[i])+1u)*height[i];
    }
    size_t rgba_bytes = 4u*image.width*image.height;
    if (bytes+rgba_bytes > 40u*1024u*1024u) { free(image.compressed); return MD_GRAPHICS_LIMIT; }
    unsigned char *raw = malloc(bytes), *raster = malloc(rgba_bytes);
    if (!raw || !raster) status = MD_GRAPHICS_NO_MEMORY;
    else if (!inflate_zlib(image.compressed,image.compressed_bytes,raw,bytes)) status = MD_GRAPHICS_INVALID;
    free(image.compressed);
    unsigned char *at = raw;
    for (size_t i=first;status == MD_GRAPHICS_OK && i<end;++i)
        if (width[i] && height[i] && !unpack_pass(&image,passes[i],width[i],height[i],&at,raster))
            status = MD_GRAPHICS_INVALID;
    free(raw);
    if (status == MD_GRAPHICS_OK) *out = (MdGraphicsRaster){raster,image.width,image.height};
    else free(raster);
    return status;
}

static void write_chunk(unsigned char *out,const char *type,const unsigned char *data,size_t size,
                        const uint32_t table[256])
{
    put_big_endian(out,(uint32_t)size);
    memcpy(out+4,type,4);
    if (size) memcpy(out+8,data,size);
    put_big_endian(out+8+size,png_crc(table,out+4,size+4u));
}

MdGraphicsStatus md_graphics_encode_png(const MdGraphicsRaster *image,MdGraphicsBytes *out)
{
    if (!image || !image->pixels || !image->width || !image->height ||
        image->width > MD_GRAPHICS_SIDE_LIMIT || image->height > MD_GRAPHICS_SIDE_LIMIT || !out)
        return MD_GRAPHICS_INVALID;
    size_t row = 4u*image->width, raw_bytes = (row+1u)*image->height;
    size_t maximum = raw_bytes+(raw_bytes/65535u+1u)*5u+63u;
    if (maximum > MD_GRAPHICS_PNG_LIMIT) maximum = MD_GRAPHICS_PNG_LIMIT;
    unsigned char *raw = malloc(raw_bytes), *png = malloc(maximum);
    if (!raw || !png) {
        free(raw);
        free(png);
        return MD_GRAPHICS_NO_MEMORY;
    }
    for (size_t y=0;y<image->height;++y) {
        unsigned char *dest = raw+y*(row+1u);
        const unsigned char *source = image->pixels+y*row;
        *dest++ = y ? 2 : 1;
        for (size_t i=0;i<row;++i) {
            unsigned prior = y ? image->pixels[(y-1u)*row+i] : i >= 4 ? source[i-4] : 0;
            dest[i] = (unsigned char)((unsigned)source[i]-prior);
        }
    }
    unsigned char *idat = png+33u, *zlib = idat+8u;
    zlib[0] = 0x78;
    zlib[1] = 0x01;
    size_t compressed = 0, capacity = maximum-63u;
    bool okay = deflate_fixed(raw,raw_bytes,zlib+2u,capacity,&compressed) ||
                deflate_stored(raw,raw_bytes,zlib+2u,capacity,&compressed);
    if (okay) put_big_endian(zlib+compressed+2u,adler(raw,raw_bytes));
    free(raw);
    if (!okay) { free(png); return MD_GRAPHICS_LIMIT; }
    size_t zsize = compressed+6u;
    unsigned char header[13] = {0};
    put_big_endian(header,(uint32_t)image->width);
    put_big_endian(header+4,(uint32_t)image->height);
    header[8] = 8;
    header[9] = 6;
    uint32_t table[256];
    crc_table(table);
    memcpy(png,png_signature,sizeof png_signature);
    write_chunk(png+8,"IHDR",header,sizeof header,table);
    put_big_endian(idat,(uint32_t)zsize);
    memcpy(idat+4,"IDAT",4);
    put_big_endian(zlib+zsize,png_crc(table,idat+4,zsize+4u));
    write_chunk(zlib+zsize+4u,"IEND",NULL,0,table);
    size_t result = 57u+zsize;
    unsigned char *trimmed = realloc(png,result);
    *out = (MdGraphicsBytes){trimmed ? trimmed : png,result};
    return MD_GRAPHICS_OK;
}

#ifdef _WIN32
#define COBJMACROS
#include <windows.h>
#include <wincodec.h>

#ifdef _MSC_VER
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"windowscodecs.lib")
#pragma comment(lib,"uuid.lib")
#endif

/* JPEG uses the Windows codec's decoded pixels, without its optional
   orientation or color-management transforms. PNG stays portable C17. */
static MdGraphicsStatus decode_jpeg_raster(const unsigned char *data,size_t length,MdGraphicsRaster *out)
{
    HRESULT com = CoInitializeEx(NULL,COINIT_MULTITHREADED);
    if (FAILED(com) && com != RPC_E_CHANGED_MODE) return MD_GRAPHICS_UNSUPPORTED;
    IWICImagingFactory *factory = NULL;
    IWICStream *stream = NULL;
    IWICBitmapDecoder *decoder = NULL;
    IWICBitmapFrameDecode *frame = NULL;
    IWICFormatConverter *converter = NULL;
    unsigned char *pixels = NULL;
    UINT width = 0,height = 0,frames = 0;
    MdGraphicsStatus status = MD_GRAPHICS_UNSUPPORTED;
    if (FAILED(CoCreateInstance(&CLSID_WICImagingFactory,NULL,CLSCTX_INPROC_SERVER,
                                &IID_IWICImagingFactory,(void **)&factory)) ||
        FAILED(CoCreateInstance(&CLSID_WICJpegDecoder,NULL,CLSCTX_INPROC_SERVER,
                                &IID_IWICBitmapDecoder,(void **)&decoder))) goto done;
    status = MD_GRAPHICS_INVALID;
    if (FAILED(IWICImagingFactory_CreateStream(factory,&stream)) ||
        FAILED(IWICStream_InitializeFromMemory(stream,(BYTE *)data,(DWORD)length)) ||
        FAILED(IWICBitmapDecoder_Initialize(decoder,(IStream *)stream,WICDecodeMetadataCacheOnDemand)) ||
        FAILED(IWICBitmapDecoder_GetFrameCount(decoder,&frames)) || frames != 1 ||
        FAILED(IWICBitmapDecoder_GetFrame(decoder,0,&frame)) ||
        FAILED(IWICBitmapFrameDecode_GetSize(frame,&width,&height)) || !width || !height) goto done;
    if (width > MD_GRAPHICS_SIDE_LIMIT || height > MD_GRAPHICS_SIDE_LIMIT) {
        status = MD_GRAPHICS_LIMIT;
        goto done;
    }
    if (FAILED(IWICImagingFactory_CreateFormatConverter(factory,&converter)) ||
        FAILED(IWICFormatConverter_Initialize(converter,(IWICBitmapSource *)frame,&GUID_WICPixelFormat32bppRGBA,
                WICBitmapDitherTypeNone,NULL,0.0,WICBitmapPaletteTypeCustom))) {
        status = MD_GRAPHICS_UNSUPPORTED;
        goto done;
    }
    UINT stride = 4u*width, bytes = stride*height;
    pixels = malloc(bytes);
    if (!pixels) { status = MD_GRAPHICS_NO_MEMORY; goto done; }
    if (FAILED(IWICFormatConverter_CopyPixels(converter,NULL,stride,bytes,pixels))) goto done;
    *out = (MdGraphicsRaster){pixels,width,height};
    pixels = NULL;
    status = MD_GRAPHICS_OK;
done:
    free(pixels);
    if (converter) IWICFormatConverter_Release(converter);
    if (frame) IWICBitmapFrameDecode_Release(frame);
    if (decoder) IWICBitmapDecoder_Release(decoder);
    if (stream) IWICStream_Release(stream);
    if (factory) IWICImagingFactory_Release(factory);
    if (SUCCEEDED(com)) CoUninitialize();
    return status;
}
#elif defined(MD_JPEG_MEMORY_SOURCE)
typedef struct {
    struct jpeg_error_mgr manager;
    jmp_buf escape;
} MdJpegError;

typedef struct {
    MdJpegError error;
    struct jpeg_decompress_struct codec;
    unsigned char *pixels;
} MdJpegDecode;

static void fail_jpeg(j_common_ptr codec)
{
    MdJpegError *error=(MdJpegError *)codec->err;
    longjmp(error->escape,1);
}

static void reject_jpeg_warning(j_common_ptr codec,int level)
{
    if (level<0) fail_jpeg(codec);
}

static void copy_jpeg_row(unsigned char *rgba,const unsigned char *row,size_t width,bool cmyk,bool adobe)
{
    for (size_t x=0;x<width;++x) {
        if (cmyk) {
            unsigned black=adobe ? row[3] : 255u-row[3];
            for (size_t channel=0;channel<3u;++channel) {
                unsigned ink=adobe ? row[channel] : 255u-row[channel];
                rgba[channel]=(unsigned char)((ink*black+127u)/255u);
            }
        } else memcpy(rgba,row,3u);
        rgba[3]=255u;
        row+=cmyk ? 4u : 3u;
        rgba+=4u;
    }
}

/* Keep libjpeg's mutable state off the stack so error recovery can release it. */
static MdGraphicsStatus decode_jpeg_raster(const unsigned char *data,size_t length,MdGraphicsRaster *out)
{
    MdJpegDecode *decode=calloc(1,sizeof *decode);
    if (!decode) return MD_GRAPHICS_NO_MEMORY;
    struct jpeg_decompress_struct *codec=&decode->codec;
    codec->err=jpeg_std_error(&decode->error.manager);
    codec->err->error_exit=fail_jpeg;
    codec->err->emit_message=reject_jpeg_warning;
    MdGraphicsStatus status=MD_GRAPHICS_INVALID;
    if (setjmp(decode->error.escape)) {
        int error=codec->err->msg_code;
        if (error==JERR_OUT_OF_MEMORY) status=MD_GRAPHICS_NO_MEMORY;
        else if (error==JERR_CONVERSION_NOTIMPL || error==JERR_NOT_COMPILED) status=MD_GRAPHICS_UNSUPPORTED;
        else status=MD_GRAPHICS_INVALID;
        goto done;
    }
    jpeg_create_decompress(codec);
    jpeg_mem_src(codec,data,(unsigned long)length);
    if (jpeg_read_header(codec,TRUE)!=JPEG_HEADER_OK || !codec->image_width || !codec->image_height) goto done;
    if (codec->image_width>MD_GRAPHICS_SIDE_LIMIT || codec->image_height>MD_GRAPHICS_SIDE_LIMIT) {
        status=MD_GRAPHICS_LIMIT;
        goto done;
    }
    bool cmyk=codec->jpeg_color_space==JCS_CMYK || codec->jpeg_color_space==JCS_YCCK;
    codec->out_color_space=cmyk ? JCS_CMYK : JCS_RGB;
    if (!jpeg_start_decompress(codec) || codec->output_components!=(cmyk ? 4 : 3)) goto done;
    size_t width=codec->output_width,height=codec->output_height;
    decode->pixels=malloc(4u*width*height);
    if (!decode->pixels) { status=MD_GRAPHICS_NO_MEMORY; goto done; }
    JSAMPARRAY row=codec->mem->alloc_sarray((j_common_ptr)codec,JPOOL_IMAGE,
                                          (JDIMENSION)(width*(size_t)codec->output_components),1u);
    while (codec->output_scanline<height) {
        size_t y=codec->output_scanline;
        if (jpeg_read_scanlines(codec,row,1u)!=1u) goto done;
        copy_jpeg_row(decode->pixels+4u*width*y,row[0],width,cmyk,codec->saw_Adobe_marker);
    }
    if (!jpeg_finish_decompress(codec)) goto done;
    *out=(MdGraphicsRaster){decode->pixels,width,height};
    decode->pixels=NULL;
    status=MD_GRAPHICS_OK;
done:
    jpeg_destroy_decompress(codec);
    free(decode->pixels);
    free(decode);
    return status;
}
#endif

MdGraphicsStatus md_graphics_decode(const void *data,size_t length,MdGraphicsRaster *out)
{
    if (!data || !length || !out) return MD_GRAPHICS_INVALID;
    if (length > MD_GRAPHICS_INPUT_LIMIT) return MD_GRAPHICS_LIMIT;
    const unsigned char *p = data;
    if (length >= sizeof png_signature && !memcmp(p,png_signature,sizeof png_signature))
        return decode_png(p,length,out);
#if defined(_WIN32) || defined(MD_JPEG_MEMORY_SOURCE)
    if (length>=2u && p[0]==0xffu && p[1]==0xd8u) {
        if (length<4u || p[length-2u]!=0xffu || p[length-1u]!=0xd9u) return MD_GRAPHICS_INVALID;
        return decode_jpeg_raster(p,length,out);
    }
#endif
    return MD_GRAPHICS_UNSUPPORTED;
}
