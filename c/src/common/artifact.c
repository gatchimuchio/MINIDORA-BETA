#include "artifact.h"
#include "json.h"
#include "minidora.h"

#include <stdint.h>
#include <string.h>

static const struct { const char *name, *suffix, *method; } formats[] = {
    {"UTF-8",".utf8","local-create-utf8.v1"},
    {"PNG",".png","local-create-png.v1"},
    {"SVG",".svg","local-create-svg.v1"},
    {"WASM",".wasm","local-create-wasm.v1"},
    {"CSV",".csv","local-create-csv.v1"},
    {"JPEG",".jpg","local-create-jpeg.v1"},
    {"JSONL",".jsonl","local-create-jsonl.v1"},
    {"WAV",".wav","local-create-wav.v1"}
};
static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

const char *md_artifact_name(MdArtifactFormat format)
{
    return (size_t)format < sizeof formats/sizeof *formats ? formats[format].name : NULL;
}

const char *md_artifact_suffix(MdArtifactFormat format)
{
    return (size_t)format < sizeof formats/sizeof *formats ? formats[format].suffix : NULL;
}

const char *md_artifact_method(MdArtifactFormat format)
{
    return (size_t)format < sizeof formats/sizeof *formats ? formats[format].method : NULL;
}

MdArtifactFormat md_artifact_format(const char *name)
{
    if (name)
        for (size_t i = 1; i < sizeof formats/sizeof *formats; ++i)
            if (!strcmp(name,formats[i].name)) return (MdArtifactFormat)i;
    return MD_ARTIFACT_TEXT;
}

bool md_artifact_encode(const void *data, size_t bytes, char out[MD_ARTIFACT_ENCODED_CAP])
{
    if (!data || !out || !bytes || bytes > MD_ARTIFACT_LIMIT) return false;
    const unsigned char *p = data;
    size_t written = 0;
    for (size_t i = 0; i < bytes; i += 3u) {
        unsigned a = p[i], b = i+1u < bytes ? p[i+1u] : 0u, c = i+2u < bytes ? p[i+2u] : 0u;
        out[written++] = alphabet[a >> 2];
        out[written++] = alphabet[((a & 3u) << 4) | (b >> 4)];
        out[written++] = i+1u < bytes ? alphabet[((b & 15u) << 2) | (c >> 6)] : '=';
        out[written++] = i+2u < bytes ? alphabet[c & 63u] : '=';
    }
    out[written] = '\0';
    return true;
}

static int sextet(char c)
{
    if (!c) return -1;
    const char *digit = strchr(alphabet,c);
    return digit ? (int)(digit-alphabet) : -1;
}

bool md_base64_decode(const char *text,size_t length,void *out,size_t cap,size_t *bytes)
{
    if (!text || !out || !bytes || !length || length % 4u)
        return false;
    unsigned char *p = out;
    size_t n = 0;
    for (size_t i = 0; i < length; i += 4u) {
        int a = sextet(text[i]), b = sextet(text[i+1u]);
        bool padded_c = text[i+2u] == '=', padded_d = text[i+3u] == '=';
        int c = padded_c ? 0 : sextet(text[i+2u]), d = padded_d ? 0 : sextet(text[i+3u]);
        if (a < 0 || b < 0 || c < 0 || d < 0 ||
            ((padded_c || padded_d) && i+4u != length) ||
            (padded_c && (!padded_d || (b & 15))) || (!padded_c && padded_d && (c & 3)))
            return false;
        size_t add = padded_c ? 1u : padded_d ? 2u : 3u;
        if (n+add > cap) return false;
        p[n++] = (unsigned char)((a << 2) | (b >> 4));
        if (add > 1u) p[n++] = (unsigned char)((b << 4) | (c >> 2));
        if (add > 2u) p[n++] = (unsigned char)((c << 6) | d);
    }
    *bytes = n;
    return true;
}

bool md_artifact_decode(const char *text, size_t length, void *out, size_t cap, size_t *bytes)
{
    size_t limit=cap<MD_ARTIFACT_LIMIT?cap:MD_ARTIFACT_LIMIT;
    return length<MD_ARTIFACT_ENCODED_CAP && md_base64_decode(text,length,out,limit,bytes);
}

static uint32_t rotate_right(uint32_t value,unsigned count)
{
    return (value >> count) | (value << (32u-count));
}

static void digest_block(uint32_t state[8],const unsigned char block[64])
{
    static const uint32_t constants[64] = {
        0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
        0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
        0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
        0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
        0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
        0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
        0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
        0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
    };
    uint32_t words[64];
    for (size_t i = 0; i < 16; ++i)
        words[i] = ((uint32_t)block[i*4u] << 24) | ((uint32_t)block[i*4u+1u] << 16) |
                   ((uint32_t)block[i*4u+2u] << 8) | block[i*4u+3u];
    for (size_t i = 16; i < 64; ++i) {
        uint32_t x = words[i-15u], y = words[i-2u];
        uint32_t s0 = rotate_right(x,7) ^ rotate_right(x,18) ^ (x >> 3);
        uint32_t s1 = rotate_right(y,17) ^ rotate_right(y,19) ^ (y >> 10);
        words[i] = words[i-16u] + s0 + words[i-7u] + s1;
    }
    uint32_t a=state[0],b=state[1],c=state[2],d=state[3],e=state[4],f=state[5],g=state[6],h=state[7];
    for (size_t i = 0; i < 64; ++i) {
        uint32_t s1 = rotate_right(e,6) ^ rotate_right(e,11) ^ rotate_right(e,25);
        uint32_t first = h + s1 + ((e & f) ^ (~e & g)) + constants[i] + words[i];
        uint32_t s0 = rotate_right(a,2) ^ rotate_right(a,13) ^ rotate_right(a,22);
        uint32_t second = s0 + ((a & b) ^ (a & c) ^ (b & c));
        h=g; g=f; f=e; e=d+first; d=c; c=b; b=a; a=first+second;
    }
    state[0]+=a; state[1]+=b; state[2]+=c; state[3]+=d;
    state[4]+=e; state[5]+=f; state[6]+=g; state[7]+=h;
}

bool md_artifact_sha256(const void *data,size_t bytes,char out[65])
{
    if (!data || !out || bytes > UINT64_MAX/8u) return false;
    uint32_t state[8] = {0x6a09e667u,0xbb67ae85u,0x3c6ef372u,0xa54ff53au,
                         0x510e527fu,0x9b05688cu,0x1f83d9abu,0x5be0cd19u};
    const unsigned char *p = data;
    size_t blocks = bytes/64u, rest = bytes%64u;
    for (size_t i = 0; i < blocks; ++i) digest_block(state,p+i*64u);
    unsigned char tail[128] = {0};
    memcpy(tail,p+blocks*64u,rest);
    tail[rest] = 128u;
    size_t final = rest < 56u ? 64u : 128u;
    uint64_t bits = (uint64_t)bytes*8u;
    for (unsigned i = 0; i < 8; ++i) tail[final-1u-i] = (unsigned char)(bits >> (8u*i));
    digest_block(state,tail);
    if (final == 128u) digest_block(state,tail+64u);
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < 8u; ++i)
        for (unsigned j = 0; j < 8u; ++j) out[8u*i+j] = digits[(state[i] >> (28u-4u*j)) & 15u];
    out[64] = '\0';
    return true;
}

static uint32_t read_le32(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8u |
           (uint32_t)p[2] << 16u | (uint32_t)p[3] << 24u;
}

bool md_artifact_wav_frames(const void *data,size_t bytes,size_t *frames)
{
    static const unsigned char pcm_header[] = {
        'W','A','V','E','f','m','t',' ',
        16,0,0,0, 1,0, 1,0,                 /* PCM, one channel */
        0x80,0xbb,0,0, 0,0x77,1,0,         /* 48000 Hz, 96000 bytes/s */
        2,0, 16,0, 'd','a','t','a'          /* Two bytes per 16-bit frame */
    };
    const unsigned char *p = data;
    if (!p || bytes < 46u || bytes > MD_WAVE_OUTPUT_LIMIT || bytes % 2u ||
        memcmp(p,"RIFF",4u) || read_le32(p+4u) != bytes-8u ||
        memcmp(p+8u,pcm_header,sizeof pcm_header) || read_le32(p+40u) != bytes-44u)
        return false;
    if (frames) *frames = (bytes-44u)/2u;
    return true;
}

bool md_artifact_valid(MdArtifactFormat format, const void *data, size_t bytes)
{
    static const unsigned char png[] = {137,80,78,71,13,10,26,10};
    static const unsigned char wasm[] = {0,97,115,109,1,0,0,0};
    const unsigned char *p = data;
    size_t limit = format==MD_ARTIFACT_WAV ? MD_WAVE_OUTPUT_LIMIT :
        format==MD_ARTIFACT_JSONL ? MD_ARTIFACT_JSONL_LIMIT :
        format==MD_ARTIFACT_SVG ? MD_BINARY_OUTPUT_LIMIT : MD_ARTIFACT_LIMIT;
    if (!data || !bytes || bytes > limit)
        return false;
    switch (format) {
    case MD_ARTIFACT_WAV: return md_artifact_wav_frames(data,bytes,NULL);
    case MD_ARTIFACT_PNG: return bytes >= sizeof png && !memcmp(data,png,sizeof png);
    case MD_ARTIFACT_JPEG: return bytes >= 4 && p[0] == 255 && p[1] == 216;
    case MD_ARTIFACT_WASM: return bytes >= sizeof wasm && !memcmp(data,wasm,sizeof wasm);
    case MD_ARTIFACT_SVG:
        if (bytes < 5u || (memcmp(data,"<svg",4u) && memcmp(data,"<?xml",5u))) return false;
        /* Only locally generated SVG passes through the artifact writer. */
        /* fall through */
    case MD_ARTIFACT_JSONL:
        if (p[bytes-1u]!='\n') return false;
        /* Locally generated rows are sealed and checked by the producer. */
        /* fall through */
    case MD_ARTIFACT_TEXT: case MD_ARTIFACT_CSV:
        return !memchr(data,0,bytes) && md_utf8_valid(data,bytes);
    }
    return false;
}
