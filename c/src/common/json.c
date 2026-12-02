#include "json.h"

#include <stdint.h>
#include <string.h>

#define MD_JSON_DEPTH 32

typedef struct Parser {
    MdJson *json;
    const char *input;
    size_t size, at;
    MdJsonSpan *spans;
    bool document;
} Parser;

bool md_utf8_valid(const char *data, size_t size)
{
    size_t at = 0;
    if (data == NULL && size != 0) {
        return false;
    }
    while (at < size) {
        unsigned char first = (unsigned char)data[at++];
        size_t remaining;
        unsigned char minimum = 0x80;
        unsigned char maximum = 0xbf;

        if (first < 0x80) {
            continue;
        }
        if (first >= 0xc2 && first <= 0xdf) {
            remaining = 1;
        } else if (first >= 0xe0 && first <= 0xef) {
            remaining = 2;
            if (first == 0xe0) {
                minimum = 0xa0;
            } else if (first == 0xed) {
                maximum = 0x9f;
            }
        } else if (first >= 0xf0 && first <= 0xf4) {
            remaining = 3;
            if (first == 0xf0) {
                minimum = 0x90;
            } else if (first == 0xf4) {
                maximum = 0x8f;
            }
        } else {
            return false;
        }

        if (remaining > size - at) {
            return false;
        }
        while (remaining != 0) {
            unsigned char c = (unsigned char)data[at++];
            if (c < minimum || c > maximum) {
                return false;
            }
            minimum = 0x80;
            maximum = 0xbf;
            --remaining;
        }
    }
    return true;
}

static char peek(const Parser *p)
{
    return p->at < p->size ? p->input[p->at] : '\0';
}

static bool take(Parser *p, char expected)
{
    if (p->at == p->size || p->input[p->at] != expected) {
        return false;
    }
    ++p->at;
    return true;
}

static void skip_spaces(Parser *p)
{
    while (peek(p) == ' ' || peek(p) == '\t' ||
           (p->document && (peek(p) == '\r' || peek(p) == '\n'))) {
        ++p->at;
    }
}

static bool push_bytes(MdJson *json, const char *bytes, size_t size)
{
    if (size > sizeof json->arena - json->used) {
        return false;
    }
    memcpy(json->arena + json->used, bytes, size);
    json->used += size;
    return true;
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

static bool read_hex4(Parser *p, uint32_t *value)
{
    uint32_t result = 0;
    if (p->size - p->at < 4) {
        return false;
    }
    for (size_t i = 0; i < 4; ++i) {
        int digit = hex_digit(p->input[p->at++]);
        if (digit < 0) {
            return false;
        }
        result = result * 16u + (uint32_t)digit;
    }
    *value = result;
    return true;
}

static bool read_unicode_escape(Parser *p)
{
    uint32_t codepoint;
    unsigned char encoded[4];
    size_t size;

    if (!read_hex4(p, &codepoint)) {
        return false;
    }
    if (codepoint >= 0xd800u && codepoint <= 0xdbffu) {
        uint32_t low;
        if (!take(p, '\\') || !take(p, 'u') || !read_hex4(p, &low) ||
            low < 0xdc00u || low > 0xdfffu) {
            return false;
        }
        codepoint = 0x10000u + ((codepoint - 0xd800u) << 10) + (low - 0xdc00u);
    } else if (codepoint >= 0xdc00u && codepoint <= 0xdfffu) {
        return false;
    }

    if (codepoint <= 0x7fu) {
        encoded[0] = (unsigned char)codepoint;
        size = 1;
    } else if (codepoint <= 0x7ffu) {
        encoded[0] = (unsigned char)(0xc0u | (codepoint >> 6));
        encoded[1] = (unsigned char)(0x80u | (codepoint & 0x3fu));
        size = 2;
    } else if (codepoint <= 0xffffu) {
        encoded[0] = (unsigned char)(0xe0u | (codepoint >> 12));
        encoded[1] = (unsigned char)(0x80u | ((codepoint >> 6) & 0x3fu));
        encoded[2] = (unsigned char)(0x80u | (codepoint & 0x3fu));
        size = 3;
    } else {
        encoded[0] = (unsigned char)(0xf0u | (codepoint >> 18));
        encoded[1] = (unsigned char)(0x80u | ((codepoint >> 12) & 0x3fu));
        encoded[2] = (unsigned char)(0x80u | ((codepoint >> 6) & 0x3fu));
        encoded[3] = (unsigned char)(0x80u | (codepoint & 0x3fu));
        size = 4;
    }
    return push_bytes(p->json, (const char *)encoded, size);
}

static bool read_escape(Parser *p)
{
    char value;
    if (p->at == p->size) {
        return false;
    }
    switch (p->input[p->at++]) {
    case '"':  value = '"'; break;
    case '\\': value = '\\'; break;
    case '/':  value = '/'; break;
    case 'b':  value = '\b'; break;
    case 'f':  value = '\f'; break;
    case 'n':  value = '\n'; break;
    case 'r':  value = '\r'; break;
    case 't':  value = '\t'; break;
    case 'u':  return read_unicode_escape(p);
    default:   return false;
    }
    return push_bytes(p->json, &value, 1);
}

static bool read_string(Parser *p, const char **text, size_t *len)
{
    size_t start = p->json->used;
    if (!take(p, '"')) {
        return false;
    }
    while (p->at < p->size) {
        char c = p->input[p->at++];
        if (c == '"') {
            size_t length = p->json->used - start;
            if (!push_bytes(p->json, "", 1)) {
                return false;
            }
            *text = p->json->arena + start;
            *len = length;
            return true;
        }
        if (c == '\\') {
            if (!read_escape(p)) {
                return false;
            }
        } else if ((unsigned char)c < 0x20 || !push_bytes(p->json, &c, 1)) {
            return false;
        }
    }
    return false;
}

bool md_json_escaped_range(const char *source,size_t size,MdJsonSpan decoded,MdJsonSpan *original)
{
    if (!original || decoded.begin>decoded.end || !md_utf8_valid(source,size)) return false;
    MdJson scratch;
    Parser parser={.json=&scratch,.input=source,.size=size};
    size_t offset=0;
    MdJsonSpan range={SIZE_MAX,SIZE_MAX};
    for (;;) {
        if (offset==decoded.begin) range.begin=parser.at;
        if (offset==decoded.end) range.end=parser.at;
        if (parser.at==size) break;
        unsigned char ch=(unsigned char)source[parser.at++];
        if (ch=='"' || ch<0x20u) return false;
        if (ch!='\\') ++offset;
        else {
            scratch.used=0;
            if (!read_escape(&parser)) return false;
            offset+=scratch.used;
        }
    }
    if (range.begin==SIZE_MAX || range.end==SIZE_MAX ||
        (range.begin<size && ((unsigned char)source[range.begin]&0xc0u)==0x80u) ||
        (range.end<size && ((unsigned char)source[range.end]&0xc0u)==0x80u)) return false;
    *original=range;
    return true;
}

static bool digit(char c)
{
    return c >= '0' && c <= '9';
}

static bool read_digits(Parser *p)
{
    size_t start = p->at;
    while (digit(peek(p))) {
        ++p->at;
    }
    return p->at != start;
}

static bool read_number(Parser *p, MdJsonNode *node)
{
    size_t start = p->at;
    size_t arena_start = p->json->used;
    (void)take(p, '-');
    if (take(p, '0')) {
        if (digit(peek(p))) {
            return false;
        }
    } else if (!read_digits(p)) {
        return false;
    }
    if (take(p, '.') && !read_digits(p)) {
        return false;
    }
    if (take(p, 'e') || take(p, 'E')) {
        if (!take(p, '+')) {
            (void)take(p, '-');
        }
        if (!read_digits(p)) {
            return false;
        }
    }
    size_t length = p->at - start;
    if (!push_bytes(p->json, p->input + start, length) ||
        !push_bytes(p->json, "", 1)) {
        return false;
    }
    node->text = p->json->arena + arena_start;
    node->text_len = length;
    return true;
}

static bool read_literal(Parser *p, const char *literal, size_t len)
{
    if (len > p->size - p->at || memcmp(p->input + p->at, literal, len) != 0) {
        return false;
    }
    p->at += len;
    return true;
}

static int read_value(Parser *p, unsigned depth);

static bool has_key(const MdJson *json, int child, const char *key, size_t len)
{
    for (int i = child; i != -1; i = json->nodes[i].next) {
        const MdJsonNode *node = &json->nodes[i];
        if (node->key_len == len && memcmp(node->key, key, len) == 0) {
            return true;
        }
    }
    return false;
}

static bool read_collection(Parser *p, MdJsonNode *parent, unsigned depth)
{
    bool object = parent->kind == MD_JSON_OBJECT;
    char closing = object ? '}' : ']';
    int *link = &parent->child;

    ++p->at;
    skip_spaces(p);
    if (take(p, closing)) {
        return true;
    }
    while (true) {
        const char *key = NULL;
        size_t key_len = 0;
        if (object) {
            if (!read_string(p, &key, &key_len) ||
                has_key(p->json, parent->child, key, key_len)) {
                return false;
            }
            skip_spaces(p);
            if (!take(p, ':')) {
                return false;
            }
            skip_spaces(p);
        }
        int child = read_value(p, depth + 1);
        if (child == -1) {
            return false;
        }
        MdJsonNode *node = &p->json->nodes[child];
        node->key = key;
        node->key_len = key_len;
        *link = child;
        link = &node->next;

        skip_spaces(p);
        if (take(p, closing)) {
            return true;
        }
        if (!take(p, ',')) {
            return false;
        }
        skip_spaces(p);
    }
}

static int read_value_content(Parser *p, unsigned depth)
{
    if (depth >= MD_JSON_DEPTH || p->json->count == MD_JSON_NODES) {
        return -1;
    }

    int index = (int)p->json->count++;
    MdJsonNode *node = &p->json->nodes[index];
    *node = (MdJsonNode){ .child = -1, .next = -1 };

    switch (peek(p)) {
    case '{':
        node->kind = MD_JSON_OBJECT;
        return read_collection(p, node, depth) ? index : -1;
    case '[':
        node->kind = MD_JSON_ARRAY;
        return read_collection(p, node, depth) ? index : -1;
    case '"':
        node->kind = MD_JSON_STRING;
        return read_string(p, &node->text, &node->text_len) ? index : -1;
    case 't':
        node->kind = MD_JSON_TRUE;
        return read_literal(p, "true", 4) ? index : -1;
    case 'f':
        node->kind = MD_JSON_FALSE;
        return read_literal(p, "false", 5) ? index : -1;
    case 'n':
        node->kind = MD_JSON_NULL;
        return read_literal(p, "null", 4) ? index : -1;
    default:
        node->kind = MD_JSON_NUMBER;
        return read_number(p, node) ? index : -1;
    }
}

static int read_value(Parser *p, unsigned depth)
{
    size_t begin = p->at;
    int value = read_value_content(p,depth);
    if (value >= 0 && p->spans) p->spans[value] = (MdJsonSpan){begin,p->at};
    return value;
}

static bool parse(MdJson *json, const char *input, size_t size,
                  MdJsonSpan *spans, bool document)
{
    if (json == NULL) {
        return false;
    }
    json->count = 0;
    json->used = 0;
    if (size == 0 || size > MD_JSON_LIMIT || !md_utf8_valid(input, size) ||
        (!document && (memchr(input, '\n', size) != NULL || memchr(input, '\r', size) != NULL))) {
        return false;
    }
    Parser p = {.json=json,.input=input,.size=size,.spans=spans,.document=document};
    if (document && size >= 3u && !memcmp(input,"\xef\xbb\xbf",3u)) p.at = 3u;
    skip_spaces(&p);
    if ((document || peek(&p) == '{') && read_value(&p,0) == 0) {
        skip_spaces(&p);
        if (p.at == size) {
            return true;
        }
    }
    json->count = 0;
    json->used = 0;
    return false;
}

bool md_json_parse(MdJson *json, const char *input, size_t size)
{
    return parse(json,input,size,NULL,false);
}

bool md_json_parse_document(MdJson *json, const char *input, size_t size,
                           MdJsonSpan spans[MD_JSON_NODES])
{
    return parse(json,input,size,spans,true);
}

MdJsonPointerStatus md_json_pointer(const MdJson *json, const char *path,
                                    size_t length, int *selected)
{
    *selected = -1;
    if (!json || !json->count || length > MD_JSON_LIMIT || !md_utf8_valid(path,length) ||
        (length && path[0] != '/')) return MD_POINTER_INVALID;
    for (size_t i = 0; i < length; ++i) {
        if (path[i] != '~') continue;
        if (++i == length || (path[i] != '0' && path[i] != '1')) return MD_POINTER_INVALID;
    }
    int current = 0;
    for (size_t at = 0; at < length;) {
        char token[MD_JSON_LIMIT];
        size_t n = 0;
        ++at;
        while (at < length && path[at] != '/') {
            char c = path[at++];
            if (c == '~') c = path[at++] == '0' ? '~' : '/';
            token[n++] = c;
        }
        const MdJsonNode *parent = &json->nodes[current];
        current = parent->child;
        if (parent->kind == MD_JSON_OBJECT) {
            for (; current >= 0; current = json->nodes[current].next) {
                const MdJsonNode *member = &json->nodes[current];
                if (member->key_len == n && memcmp(member->key,token,n) == 0) break;
            }
        } else if (parent->kind == MD_JSON_ARRAY) {
            if (n == 1 && token[0] == '-') return MD_POINTER_MISSING;
            if (!n || (n > 1 && token[0] == '0')) return MD_POINTER_INVALID;
            size_t index = 0;
            for (size_t i = 0; i < n; ++i) {
                if (!digit(token[i])) return MD_POINTER_INVALID;
                if (index < MD_JSON_NODES) index = index*10u + (size_t)(token[i]-'0');
            }
            for (; index && current >= 0; --index) current = json->nodes[current].next;
        }
        if (current < 0) return MD_POINTER_MISSING;
    }
    *selected = current;
    return MD_POINTER_OK;
}

int md_json_get(const MdJson *json, int obj, const char *key)
{
    if (json == NULL || key == NULL || obj < 0 || (size_t)obj >= json->count ||
        json->nodes[obj].kind != MD_JSON_OBJECT) {
        return -1;
    }
    size_t len = strlen(key);
    for (int i = json->nodes[obj].child; i != -1; i = json->nodes[i].next) {
        const MdJsonNode *node = &json->nodes[i];
        if (node->key_len == len && memcmp(node->key, key, len) == 0) {
            return i;
        }
    }
    return -1;
}

bool md_json_quote(char *dst, size_t cap, size_t *position, const char *text,
                   size_t bytes)
{
    static const char hex[] = "0123456789abcdef";
    size_t available;
    if (dst == NULL || position == NULL || *position > cap ||
        cap - *position < 3) {
        return false;
    }
    available = cap - *position - 3;
    if (bytes > available || !md_utf8_valid(text, bytes)) {
        return false;
    }
    for (size_t i = 0; i < bytes; ++i) {
        unsigned char c = (unsigned char)text[i];
        size_t length = c < 0x20 ? 6 : (c == '"' || c == '\\' ? 2 : 1);
        if (length > available) {
            return false;
        }
        available -= length;
    }

    size_t at = *position;
    dst[at++] = '"';
    for (size_t i = 0; i < bytes; ++i) {
        unsigned char c = (unsigned char)text[i];
        if (c < 0x20) {
            memcpy(dst + at, "\\u00", 4);
            at += 4;
            dst[at++] = hex[c >> 4];
            dst[at++] = hex[c & 0x0f];
        } else {
            if (c == '"' || c == '\\') {
                dst[at++] = '\\';
            }
            dst[at++] = text[i];
        }
    }
    dst[at++] = '"';
    dst[at] = '\0';
    *position = at;
    return true;
}
