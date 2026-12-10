#include "json.h"

#include <limits.h>
#include <stdint.h>
#include <string.h>

#define MD_JSON_DEPTH 31

typedef struct Parser {
    MdJsonStorage *storage;
    const char *input;
    size_t size, at;
    bool document;
    bool limited;
    bool duplicate_key;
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

static bool push_bytes(Parser *p, const char *bytes, size_t size)
{
    MdJsonStorage *storage = p->storage;
    if (size > storage->arena_cap - storage->used) {
        p->limited = true;
        return false;
    }
    memcpy(storage->arena + storage->used, bytes, size);
    storage->used += size;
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
    return push_bytes(p, (const char *)encoded, size);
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
    return push_bytes(p, &value, 1);
}

static bool read_string(Parser *p, const char **text, size_t *len)
{
    MdJsonStorage *storage = p->storage;
    size_t start = storage->used;
    if (!take(p, '"')) {
        return false;
    }
    while (p->at < p->size) {
        char c = p->input[p->at++];
        if (c == '"') {
            size_t length = storage->used - start;
            if (!push_bytes(p, "", 1)) {
                return false;
            }
            *text = storage->arena + start;
            *len = length;
            return true;
        }
        if (c == '\\') {
            if (!read_escape(p)) {
                return false;
            }
        } else if ((unsigned char)c < 0x20 || !push_bytes(p, &c, 1)) {
            return false;
        }
    }
    return false;
}

bool md_json_escaped_range(const char *source,size_t size,MdJsonSpan decoded,MdJsonSpan *original)
{
    if (!original || decoded.begin>decoded.end || !md_utf8_valid(source,size)) return false;
    char scratch[4];
    MdJsonStorage storage={.arena=scratch,.arena_cap=sizeof scratch};
    Parser parser={.storage=&storage,.input=source,.size=size};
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
            storage.used=0;
            if (!read_escape(&parser)) return false;
            offset+=storage.used;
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
    size_t arena_start = p->storage->used;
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
    if (!push_bytes(p, p->input + start, length) || !push_bytes(p, "", 1)) {
        return false;
    }
    node->text = p->storage->arena + arena_start;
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

static bool has_key(const MdJsonNode *nodes, int child, const char *key, size_t len)
{
    for (int i = child; i != -1; i = nodes[i].next) {
        const MdJsonNode *node = &nodes[i];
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
    size_t members = 0, member_limit = p->storage->object_member_limit;
    MdJsonNode *nodes = p->storage->nodes;

    ++p->at;
    skip_spaces(p);
    if (take(p, closing)) {
        return true;
    }
    while (true) {
        const char *key = NULL;
        size_t key_len = 0;
        MdJsonSpan key_span = {0, 0};
        if (object) {
            size_t begin = p->at;
            if ((member_limit && members == member_limit) || !read_string(p, &key, &key_len)) {
                return false;
            }
            key_span = (MdJsonSpan){begin, p->at};
            if (has_key(nodes, parent->child, key, key_len)) {
                p->duplicate_key = true;
                return false;
            }
            ++members;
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
        MdJsonNode *node = &nodes[child];
        node->key = key;
        node->key_len = key_len;
        if (p->storage->key_spans) p->storage->key_spans[child] = key_span;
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
    MdJsonStorage *storage = p->storage;
    if (depth > storage->depth_limit || storage->count == storage->node_cap) {
        p->limited = true;
        return -1;
    }

    int index = (int)storage->count++;
    MdJsonNode *node = &storage->nodes[index];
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
    if (value >= 0 && p->storage->spans)
        p->storage->spans[value] = (MdJsonSpan){begin,p->at};
    return value;
}

static MdJsonParseStatus parse(MdJsonStorage *storage, const char *input, size_t size,
                               bool document, size_t *fault)
{
    if (fault) *fault = 0;
    if (!storage) return MD_JSON_PARSE_INVALID;
    storage->count = 0;
    storage->used = 0;
    if (!storage->nodes || !storage->arena || !storage->node_cap ||
        storage->node_cap > INT_MAX ||
        storage->depth_limit > MD_JSON_WIDE_DEPTH_LIMIT || !input || !size)
        return MD_JSON_PARSE_INVALID;
    if (size > storage->byte_cap) return MD_JSON_PARSE_LIMIT;
    if (!md_utf8_valid(input, size) ||
        (!document && (memchr(input, '\n', size) != NULL || memchr(input, '\r', size) != NULL)))
        return MD_JSON_PARSE_INVALID;
    Parser p = {.storage=storage,.input=input,.size=size,.document=document};
    if (document && size >= 3u && !memcmp(input,"\xef\xbb\xbf",3u)) p.at = 3u;
    skip_spaces(&p);
    if ((document || peek(&p) == '{') && read_value(&p,0) == 0) {
        skip_spaces(&p);
        if (p.at == size) {
            if (storage->key_spans) storage->key_spans[0] = (MdJsonSpan){0, 0};
            if (fault) *fault = p.at;
            return MD_JSON_PARSE_OK;
        }
    }
    if (fault) *fault = p.at;
    storage->count = 0;
    storage->used = 0;
    if (p.duplicate_key) return MD_JSON_PARSE_DUPLICATE_KEY;
    return p.limited ? MD_JSON_PARSE_LIMIT : MD_JSON_PARSE_INVALID;
}

static bool parse_fixed(MdJson *json, const char *input, size_t size,
                        MdJsonSpan *spans, bool document)
{
    if (!json) return false;
    MdJsonStorage storage = {
        .nodes=json->nodes, .spans=spans, .arena=json->arena,
        .node_cap=MD_JSON_NODES, .arena_cap=sizeof json->arena,
        .byte_cap=MD_JSON_LIMIT, .depth_limit=MD_JSON_DEPTH
    };
    MdJsonParseStatus status = parse(&storage,input,size,document,NULL);
    json->count = storage.count;
    json->used = storage.used;
    return status == MD_JSON_PARSE_OK;
}

bool md_json_parse(MdJson *json, const char *input, size_t size)
{
    return parse_fixed(json,input,size,NULL,false);
}

bool md_json_parse_document(MdJson *json, const char *input, size_t size,
                           MdJsonSpan spans[MD_JSON_NODES])
{
    return parse_fixed(json,input,size,spans,true);
}

MdJsonParseStatus md_json_parse_document_into(MdJsonStorage *storage,
                                              const char *input, size_t size,
                                              size_t *fault)
{
    return parse(storage,input,size,true,fault);
}

static MdJsonPointerStatus json_pointer(const MdJsonNode *nodes, size_t count, int root,
                                        const char *path, size_t length, bool legacy,
                                        int *selected)
{
    if (!selected) return MD_POINTER_INVALID;
    *selected = -1;
    if (!nodes || root < 0 || (size_t)root >= count || length > MD_JSON_LIMIT ||
        !md_utf8_valid(path,length) ||
        (length && path[0] != '/')) return MD_POINTER_INVALID;
    size_t invalid_escape = length;
    for (size_t i = 0; i < length; ++i) {
        if (path[i] != '~') continue;
        if (i + 1 == length || (path[i + 1] != '0' && path[i + 1] != '1')) {
            invalid_escape = i;
            break;
        }
        ++i;
    }
    if (legacy && invalid_escape != length) return MD_POINTER_INVALID;
    int current = root;
    for (size_t at = 0; at < length;) {
        char token[MD_JSON_LIMIT];
        size_t n = 0;
        ++at;
        while (at < length && path[at] != '/') {
            if (at == invalid_escape) return MD_POINTER_INVALID;
            char c = path[at++];
            if (c == '~') c = path[at++] == '0' ? '~' : '/';
            token[n++] = c;
        }
        const MdJsonNode *parent = &nodes[current];
        current = parent->child;
        if (parent->kind == MD_JSON_OBJECT) {
            for (; current >= 0; current = nodes[current].next) {
                const MdJsonNode *member = &nodes[current];
                if (member->key_len == n && memcmp(member->key,token,n) == 0) break;
            }
        } else if (parent->kind == MD_JSON_ARRAY) {
            if (legacy && n == 1 && token[0] == '-') return MD_POINTER_MISSING;
            if (!n || (n > 1 && token[0] == '0')) return MD_POINTER_INVALID;
            size_t index = 0;
            for (size_t i = 0; i < n; ++i) {
                if (!digit(token[i])) return MD_POINTER_INVALID;
                size_t value = (size_t)(token[i] - '0');
                if (index > (SIZE_MAX - value) / 10u) index = count;
                else if (index < count) index = index * 10u + value;
            }
            if (index >= count) return MD_POINTER_MISSING;
            for (; index && current >= 0; --index) current = nodes[current].next;
        }
        if (current < 0) return MD_POINTER_MISSING;
    }
    *selected = current;
    return MD_POINTER_OK;
}

MdJsonPointerStatus md_json_pointer_at(const MdJson *json, int root, const char *path,
                                       size_t length, int *selected)
{
    return json_pointer(json ? json->nodes : NULL, json ? json->count : 0,root,
                        path,length,true,selected);
}

MdJsonPointerStatus md_json_pointer(const MdJson *json, const char *path,
                                    size_t length, int *selected)
{
    return md_json_pointer_at(json,0,path,length,selected);
}

MdJsonPointerStatus md_json_storage_pointer(const MdJsonStorage *storage, const char *path,
                                            size_t length, int *selected)
{
    return json_pointer(storage ? storage->nodes : NULL, storage ? storage->count : 0,0,
                        path,length,false,selected);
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
