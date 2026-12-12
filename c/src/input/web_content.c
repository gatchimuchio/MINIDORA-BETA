#include "web_content.h"
#include "document_media.h"
#include "../common/json.h"

#include <stdlib.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    size_t begin, end;
} Range;

typedef enum {
    TOKEN_TEXT,
    TOKEN_TAG,
    TOKEN_CDATA,
    TOKEN_IGNORE,
    TOKEN_ERROR
} TokenKind;

typedef struct {
    TokenKind kind;
    Range source, name, attrs;
    bool closing, empty;
} Token;

typedef struct {
    char *bytes;
    size_t cap, size;
    bool gap;
} Text;

static bool space(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '\f';
}

static char lower(char ch)
{
    return ch >= 'A' && ch <= 'Z' ? (char)(ch - 'A' + 'a') : ch;
}

static bool alpha(char ch)
{
    ch = lower(ch);
    return ch >= 'a' && ch <= 'z';
}

static bool name_char(char ch)
{
    return alpha(ch) || (ch >= '0' && ch <= '9') ||
           ch == '-' || ch == '_' || ch == ':' || ch == '.';
}

static bool is_name(const char *raw, Range name, const char *wanted)
{
    const size_t n = name.end - name.begin;
    if (n != strlen(wanted)) return false;
    for (size_t i = 0; i < n; ++i) {
        if (lower(raw[name.begin + i]) != lower(wanted[i])) return false;
    }
    return true;
}

static bool same_name(const char *raw, Range a, Range b)
{
    const size_t n = a.end - a.begin;
    if (n != b.end - b.begin) return false;
    for (size_t i = 0; i < n; ++i) {
        if (lower(raw[a.begin + i]) != lower(raw[b.begin + i])) return false;
    }
    return true;
}

static Range trim(const char *raw, Range s)
{
    while (s.begin < s.end && space(raw[s.begin])) ++s.begin;
    while (s.end > s.begin && space(raw[s.end - 1])) --s.end;
    return s;
}

static bool starts(const char *raw, size_t n, size_t at, const char *prefix)
{
    const size_t bytes = strlen(prefix);
    return bytes <= n - at && memcmp(raw + at, prefix, bytes) == 0;
}

static size_t find_bytes(const char *raw, size_t n, size_t at, const char *end)
{
    for (; at < n; ++at) if (starts(raw, n, at, end)) return at;
    return n;
}

static Token next_token(const char *raw, size_t n, size_t at)
{
    Token t = {TOKEN_TEXT, {at, at + 1}, {0, 0}, {0, 0}, false, false};
    if (raw[at] != '<' || at + 1 == n) {
        while (t.source.end < n && raw[t.source.end] != '<') ++t.source.end;
        return t;
    }
    if (starts(raw, n, at, "<!--")) {
        size_t end = find_bytes(raw, n, at + 4, "-->");
        t.kind = end == n ? TOKEN_ERROR : TOKEN_IGNORE;
        t.source.end = end == n ? n : end + 3;
        return t;
    }
    if (starts(raw, n, at, "<![CDATA[")) {
        size_t end = find_bytes(raw, n, at + 9, "]]>");
        t.kind = end == n ? TOKEN_ERROR : TOKEN_CDATA;
        t.name = (Range){at + 9, end};
        t.source.end = end == n ? n : end + 3;
        return t;
    }
    size_t i = at + 1;
    if (raw[i] == '/') {
        t.closing = true;
        ++i;
    }
    if (i == n) return t;
    if (raw[i] == '!' || raw[i] == '?') {
        t.kind = TOKEN_IGNORE;
        ++i;
    } else {
        if (!alpha(raw[i])) return t;
        t.kind = TOKEN_TAG;
        t.name.begin = i;
        while (i < n && name_char(raw[i])) ++i;
        t.name.end = i;
        t.attrs.begin = i;
    }
    char quote = '\0';
    for (; i < n; ++i) {
        char ch = raw[i];
        if (quote != '\0') {
            if (ch == quote) quote = '\0';
        } else if (ch == '"' || ch == '\'') {
            quote = ch;
        } else if (ch == '>') {
            t.attrs.end = i;
            t.source.end = i + 1;
            t.empty = i > t.attrs.begin && raw[i - 1] == '/';
            return t;
        }
    }
    t.kind = TOKEN_ERROR;
    t.source.end = n;
    return t;
}

static bool attribute(const char *raw, Token t, const char *key, Range *value)
{
    size_t i = t.attrs.begin;
    while (i < t.attrs.end) {
        if (!name_char(raw[i])) {
            ++i;
            continue;
        }
        Range name = {i, i};
        while (i < t.attrs.end && name_char(raw[i])) ++i;
        name.end = i;
        while (i < t.attrs.end && space(raw[i])) ++i;
        Range v = {i, i};
        if (i < t.attrs.end && raw[i] == '=') {
            ++i;
            while (i < t.attrs.end && space(raw[i])) ++i;
            if (i < t.attrs.end && (raw[i] == '"' || raw[i] == '\'')) {
                char quote = raw[i++];
                v.begin = i;
                while (i < t.attrs.end && raw[i] != quote) ++i;
                v.end = i;
                if (i < t.attrs.end) ++i;
            } else {
                v.begin = i;
                while (i < t.attrs.end && !space(raw[i])) ++i;
                v.end = i;
            }
        }
        if (is_name(raw, name, key)) {
            *value = v;
            return true;
        }
    }
    return false;
}

static bool attribute_has_token(const char *raw, Range value, const char *wanted)
{
    for (size_t at = value.begin; at < value.end;) {
        while (at < value.end && space(raw[at])) ++at;
        size_t begin = at;
        while (at < value.end && !space(raw[at])) ++at;
        if (begin < at && is_name(raw,(Range){begin,at},wanted)) return true;
    }
    return false;
}

static bool feed_media_type(const char *raw, Range value)
{
    value = trim(raw,value);
    for (size_t at = value.begin; at < value.end; ++at) {
        if (raw[at] == ';') { value.end = at; break; }
    }
    value = trim(raw,value);
    return is_name(raw,value,"application/rss+xml") || is_name(raw,value,"application/atom+xml");
}

static size_t raw_close(const char *raw, size_t n, size_t at, Range name)
{
    for (; at + 2 < n; ++at) {
        if (raw[at] != '<' || raw[at + 1] != '/') continue;
        size_t end = at + 2;
        while (end < n && name_char(raw[end])) ++end;
        Range other = {at + 2, end};
        if (!same_name(raw, name, other)) continue;
        if (end < n && (space(raw[end]) || raw[end] == '>')) return at;
    }
    return n;
}

static int hex_value(char ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    ch = lower(ch);
    return ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : -1;
}

static uint32_t entity(const char *raw, size_t n, size_t *consumed)
{
    size_t end = 1;
    while (end < n && end < 16 && raw[end] != ';' &&
           (name_char(raw[end]) || raw[end] == '#')) ++end;
    if (end >= n || raw[end] != ';') return 0;
    uint32_t value = 0;
    if (raw[1] == '#') {
        size_t i = 2;
        unsigned base = 10;
        if (i < end && lower(raw[i]) == 'x') {
            ++i;
            base = 16;
        }
        if (i == end) return 0;
        for (; i < end; ++i) {
            int letter = hex_value(raw[i]);
            if (letter < 0 || (unsigned)letter >= base) return 0;
            value = value * base + (unsigned)letter;
            if (value > 0x10ffff) return 0;
        }
    } else {
        static const struct { const char *word; uint32_t value; } names[] = {
            {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'},
            {"apos", '\''}, {"nbsp", 0xa0}
        };
        for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i) {
            if (strlen(names[i].word) == end - 1 &&
                memcmp(raw + 1, names[i].word, end - 1) == 0) value = names[i].value;
        }
    }
    if ((value < 32 && value != 9 && value != 10 && value != 13) ||
        (value >= 127 && value <= 159) || (value >= 0xd800 && value <= 0xdfff)) return 0;
    *consumed = end + 1;
    return value;
}

static size_t encode_scalar(uint32_t value, char bytes[4])
{
    if (value < 0x80) {
        bytes[0] = (char)value;
        return 1;
    }
    size_t n = value < 0x800 ? 2u : value < 0x10000 ? 3u : 4u;
    size_t at = n - 1;
    while (at != 0) {
        bytes[at--] = (char)(0x80u | (value & 0x3fu));
        value >>= 6;
    }
    bytes[0] = (char)((n == 2 ? 0xc0u : n == 3 ? 0xe0u : 0xf0u) | value);
    return n;
}

static bool append(Text *t, const char *s, size_t n)
{
    if (n >= t->cap - t->size) return false;
    memcpy(t->bytes + t->size, s, n);
    t->size += n;
    t->bytes[t->size] = '\0';
    return true;
}

static bool decode(const char *raw, Range src, Text *out, Range *used, bool entities)
{
    for (size_t i = src.begin; i < src.end;) {
        size_t take = 1;
        const unsigned char ch = (unsigned char)raw[i];
        if (ch >= 0xc0) take = ch < 0xe0 ? 2u : ch < 0xf0 ? 3u : 4u;
        const char *data = raw + i;
        size_t bytes = take;
        char encoded[4];
        uint32_t value = entities && ch == '&' ? entity(data, src.end - i, &take) : 0;
        if (value != 0) {
            bytes = encode_scalar(value, encoded);
            data = encoded;
        }
        if (space(data[0]) || value == 0xa0) {
            out->gap = out->size > 0;
        } else {
            if (out->gap && !append(out, " ", 1)) return false;
            out->gap = false;
            if (!append(out, data, bytes)) return false;
            if (used != NULL) {
                if (used->end == 0) used->begin = i;
                used->end = i + take;
            }
        }
        i += take;
    }
    return true;
}

static bool decode_text(const char *raw, Range src, Text *out, Range *used)
{
    return decode(raw, src, out, used, true);
}

static size_t cut_path(char *out, size_t used)
{
    while (used != 0 && out[used - 1] != '/') --used;
    return used != 0 ? used - 1 : 0;
}

/* RFC 3986 path resolution. The authority is fixed independently by the
   approved index URL. Fragments do not identify a different HTTP entity. */
static bool resolve(const char *base, const char *host, char *href,
                    char target[MD_WEB_URL_LIMIT + 1])
{
    char *fragment = strchr(href, '#');
    if (fragment != NULL) *fragment = '\0';
    if (href[0] == '\0') return false;
    const char *base_path = base + 8 + strcspn(base + 8, "/?");
    size_t prefix = (size_t)(base_path - base);
    char merged[MD_WEB_URL_LIMIT + 1];
    Text url = {merged, sizeof merged, 0, false};
    size_t segment = strcspn(href, ":/?");
    if (href[segment] == ':') {
        if (!append(&url, href, strlen(href))) return false;
    } else if (href[0] == '/' && href[1] == '/') {
        if (!append(&url, "https:", 6) || !append(&url, href, strlen(href))) return false;
    } else {
        if (!append(&url, base, prefix)) return false;
        const char *end = base_path + strcspn(base_path, "?");
        const char *directory = end;
        while (directory > base_path && directory[-1] != '/') --directory;
        if (href[0] != '/') {
            const char *stop = href[0] == '?' ? end : directory;
            if (stop == base_path) {
                if (!append(&url, "/", 1)) return false;
            } else if (!append(&url, base_path, (size_t)(stop - base_path))) return false;
        }
        if (!append(&url, href, strlen(href))) return false;
    }
    if (!md_web_url_allowed(merged, host)) return false;
    char *path = merged + 8 + strcspn(merged + 8, "/?");
    const char *query = strchr(path, '?');
    size_t length = query != NULL ? (size_t)(query - path) : strlen(path);
    Text output = {target, MD_WEB_URL_LIMIT + 1, 0, false};
    if (!append(&output, merged, (size_t)(path - merged))) return false;
    size_t path_start = output.size;
    for (size_t at = 0; at < length;) {
        size_t remaining = length - at;
        if (remaining >= 3 && memcmp(path + at, "/./", 3) == 0) {
            at += 2;
        } else if (remaining == 2 && memcmp(path + at, "/.", 2) == 0) {
            if (!append(&output, "/", 1)) return false;
            break;
        } else if (remaining >= 4 && memcmp(path + at, "/../", 4) == 0) {
            output.size = path_start + cut_path(target + path_start, output.size - path_start);
            target[output.size] = '\0';
            at += 3;
        } else if (remaining == 3 && memcmp(path + at, "/..", 3) == 0) {
            output.size = path_start + cut_path(target + path_start, output.size - path_start);
            if (!append(&output, "/", 1)) return false;
            break;
        } else {
            size_t next = at + 1;
            while (next < length && path[next] != '/') ++next;
            if (!append(&output, path + at, next - at)) return false;
            at = next;
        }
    }
    if (query != NULL && !append(&output, query, strlen(query))) return false;
    return md_web_url_allowed(target, host) && !md_web_same_resource(base, target, host);
}

static bool link_url(const MdWebResult *response, const char *host, Range source,
                     char url[MD_WEB_URL_LIMIT + 1])
{
    char href[MD_WEB_URL_LIMIT + 1];
    Text buffer = {href, sizeof href, 0, false};
    source = trim(md_web_entity(response), source);
    return decode_text(md_web_entity(response), source, &buffer, NULL) && buffer.size != 0 &&
           resolve(response->final_url, host, href, url);
}

static MdWebCandidate *candidate(MdWebContent *out, const char *host, const char *url,
                                 Range range, bool feed)
{
    for (size_t i = 0; i < out->candidate_count; ++i) {
        if (md_web_same_resource(out->candidates[i].url, url, host)) return NULL;
    }
    if (out->candidate_count == MD_WEB_CANDIDATE_LIMIT) {
        out->candidate_limit = true;
        if (feed) out->candidate_feed_limit = true;
        return NULL;
    }
    MdWebCandidate *item = &out->candidates[out->candidate_count++];
    *item = (MdWebCandidate){0};
    memcpy(item->url, url, strlen(url) + 1);
    item->begin = range.begin;
    item->end = range.end;
    item->feed = feed;
    return item;
}

static bool clock_component(const char *time, unsigned maximum)
{
    if (time[0] < '0' || time[0] > '9' || time[1] < '0' || time[1] > '9') return false;
    unsigned value = 10u * (unsigned)(time[0] - '0') + (unsigned)(time[1] - '0');
    return value <= maximum;
}

static bool calendar_date(const char *date)
{
    if (strlen(date) < 10 || date[4] != '-' || date[7] != '-') return false;
    for (size_t i = 0; i < 10; ++i) {
        if (i != 4 && i != 7 && (date[i] < '0' || date[i] > '9')) return false;
    }
    unsigned year = 0;
    for (size_t i = 0; i < 4; ++i) year = year * 10u + (unsigned)(date[i] - '0');
    const int month = 10 * (date[5] - '0') + date[6] - '0';
    const int day = 10 * (date[8] - '0') + date[9] - '0';
    if (month < 1 || month > 12 || day < 1) return false;
    const int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    bool leap = month == 2 && year % 4u == 0 && (year % 100u != 0 || year % 400u == 0);
    if (day > days[month - 1] + (leap ? 1 : 0)) return false;
    if (date[10] == '\0') return true;
    if ((date[10] != 'T' && date[10] != 't') || strlen(date) < 20) return false;
    const char *time = date + 11;
    if (!clock_component(time, 23) || time[2] != ':' ||
        !clock_component(time + 3, 59) || time[5] != ':' ||
        !clock_component(time + 6, 60)) return false;
    time += 8;
    if (*time == '.') {
        ++time;
        const char *fraction = time;
        while (*time >= '0' && *time <= '9') ++time;
        if (time == fraction) return false;
    }
    if ((*time == 'Z' || *time == 'z') && time[1] == '\0') return true;
    return (*time == '+' || *time == '-') && strlen(time) == 6 &&
           clock_component(time + 1, 23) && time[3] == ':' &&
           clock_component(time + 4, 59);
}

static void metadata(const char *raw, Range at, char *value, size_t cap,
                     size_t *begin, size_t *end, bool *conflict, bool date)
{
    char field[65];
    Text text = {field, cap, 0, false};
    at = trim(raw, at);
    if (*conflict || !decode_text(raw, at, &text, NULL) || text.size == 0 ||
        (date && !calendar_date(field))) return;
    if (value[0] != '\0') {
        if (strcmp(field, value) != 0) {
            *conflict = true;
            value[0] = '\0';
            *begin = *end = 0;
        }
        return;
    }
    memcpy(value, field, text.size + 1);
    *begin = at.begin;
    *end = at.end;
}

static bool in_names(const char *raw, Range name, const char *const *names, size_t count)
{
    for (size_t i = 0; i < count; ++i) if (is_name(raw, name, names[i])) return true;
    return false;
}

static bool block_element(const char *raw, Range name)
{
    static const char *const names[] = {
        "article","aside","blockquote","br","caption","dd","div","dl","dt",
        "figcaption","figure","footer","form","h1","h2","h3","h4","h5","h6",
        "header","hr","li","main","nav","ol","p","pre","section","table",
        "td","th","tr","ul"
    };
    return in_names(raw, name, names, sizeof names / sizeof names[0]);
}

static bool void_element(const char *raw, Range name)
{
    static const char *const names[] = {
        "area","base","br","col","embed","hr","img","input","link","meta",
        "param","source","track","wbr"
    };
    return in_names(raw, name, names, sizeof names / sizeof names[0]);
}

static bool raw_element(const char *raw, Range name)
{
    static const char *const names[] = {"script","style","iframe","title","textarea"};
    return in_names(raw, name, names, sizeof names / sizeof names[0]);
}

static bool hidden_element(const char *raw, Token t)
{
    static const char *const names[] = {"noscript","template","svg","math","object"};
    Range value;
    return in_names(raw, t.name, names, sizeof names / sizeof names[0]) ||
           attribute(raw, t, "hidden", &value);
}

static bool flush(MdWebContent *out, Text *block, Range *raw)
{
    if (block->size == 0) return true;
    if (out->span_count == MD_WEB_SPAN_LIMIT) return false;
    Text text = {out->text, sizeof out->text, out->text_size, false};
    if (text.size > 0 && !append(&text, "\n", 1)) return false;
    size_t first = text.size;
    if (!append(&text, block->bytes, block->size)) return false;
    out->spans[out->span_count++] = (MdWebSpan){raw->begin, raw->end, first, text.size, 0};
    out->text_size = text.size;
    block->size = 0;
    block->gap = false;
    *raw = (Range){0, 0};
    return true;
}

static void html_metadata(const char *raw, Token t, MdWebContent *out,
                          bool *date_conflict, bool *version_conflict)
{
    Range key, value;
    if (is_name(raw, t.name, "time") && attribute(raw, t, "itemprop", &key) &&
        is_name(raw, trim(raw, key), "datePublished") &&
        attribute(raw, t, "datetime", &value)) {
        metadata(raw, value, out->published, sizeof out->published,
                 &out->published_begin, &out->published_end, date_conflict, true);
    }
    if (!is_name(raw, t.name, "meta") || !attribute(raw, t, "content", &value) ||
        !(attribute(raw, t, "property", &key) || attribute(raw, t, "itemprop", &key) ||
          attribute(raw, t, "name", &key))) return;
    key = trim(raw, key);
    static const char *const dates[] = {
        "article:published_time", "datePublished", "citation_publication_date", "dcterms.issued"
    };
    if (in_names(raw, key, dates, sizeof dates / sizeof dates[0])) {
        metadata(raw, value, out->published, sizeof out->published,
                 &out->published_begin, &out->published_end, date_conflict, true);
    } else if (is_name(raw, key, "version")) {
        metadata(raw, value, out->version, sizeof out->version,
                 &out->version_begin, &out->version_end, version_conflict, false);
    }
}

/* Article metadata is evidence only. Accept a publisher's typed JSON-LD article,
   never a date attached to an unrelated resource on the page. */
static void article_date(const char *raw, Range script, MdWebContent *out, bool *conflict)
{
    if (script.end-script.begin > MD_JSON_LIMIT) return;
    MdJson j;
    MdJsonSpan spans[MD_JSON_NODES];
    if (!md_json_parse_document(&j,raw+script.begin,script.end-script.begin,spans)) return;
    int type = md_json_get(&j,0,"@type"), date = md_json_get(&j,0,"datePublished");
    if (type < 0 || date < 0 || j.nodes[type].kind != MD_JSON_STRING ||
        j.nodes[date].kind != MD_JSON_STRING) return;
    static const char *const types[] = {"NewsArticle","Article","ReportageNewsArticle","BlogPosting"};
    for (size_t i = 0; i < sizeof types/sizeof *types; ++i) {
        if (strcmp(j.nodes[type].text,types[i])) continue;
        Range value = {script.begin+spans[date].begin+1u,script.begin+spans[date].end-1u};
        metadata(raw,value,out->published,sizeof out->published,&out->published_begin,
                 &out->published_end,conflict,true);
        return;
    }
}

typedef struct {
    char url[MD_WEB_URL_LIMIT + 1], label[129];
    Text text;
    size_t begin;
    bool valid, label_long;
} Anchor;

static void close_anchor(Anchor *a, MdWebContent *out, const char *host, size_t end)
{
    if (!a->valid) return;
    MdWebCandidate *link = candidate(out, host, a->url, (Range){a->begin, end},false);
    if (link != NULL && !a->label_long && a->text.size > 0) {
        memcpy(link->label, a->label, a->text.size + 1);
    }
    a->valid = false;
}

static MdWebStatus html(const MdWebResult *response, const char *host, size_t at,
                         MdWebContent *out)
{
    const char *raw = md_web_entity(response);
    const size_t size = response->body_size;
    char line[MD_WEB_BODY_LIMIT + 1];
    Text block = {line, sizeof line, 0, false};
    Range block_source = {0, 0}, hidden = {0, 0};
    size_t hidden_level = 0;
    bool extended = size > MD_WEB_BODY_LIMIT, paragraph = false, main_region = false;
    bool head = false, date_conflict = false, version_conflict = false;
    Anchor anchor = {0};
    unsigned article_depth = 0, heading_depth = 0, main_depth = 0, best_link_region = 0;
    for (; at < size;) {
        Token t = next_token(raw, size, at);
        at = t.source.end;
        if (t.kind == TOKEN_ERROR) return MD_WEB_INVALID;
        if (t.kind == TOKEN_IGNORE || t.kind == TOKEN_CDATA) continue;
        if (t.kind == TOKEN_TEXT) {
            if (!head && hidden_level == 0) {
                if (!extended) {
                    if (!decode_text(raw,t.source,&block,&block_source)) return MD_WEB_LIMIT;
                } else if (main_region && paragraph && out->span_count < 4u &&
                           out->text_size < 1500u && block.size < 450u) {
                    Range part = t.source;
                    if (part.end-part.begin > 450u-block.size) {
                        part.end = part.begin+450u-block.size;
                        while (part.end > part.begin && ((unsigned char)raw[part.end] & 0xc0u) == 0x80u) --part.end;
                    }
                    if (!decode_text(raw,part,&block,&block_source)) return MD_WEB_LIMIT;
                }
                if (anchor.valid && !anchor.label_long &&
                    !decode_text(raw, t.source, &anchor.text, NULL)) anchor.label_long = true;
            }
            continue;
        }
        if (!t.closing && raw_element(raw, t.name)) {
            size_t close = raw_close(raw, size, at, t.name);
            if (close == size) break;
            Range type;
            if (extended && is_name(raw,t.name,"script") && attribute(raw,t,"type",&type) &&
                is_name(raw,trim(raw,type),"application/ld+json"))
                article_date(raw,(Range){at,close},out,&date_conflict);
            Token ending = next_token(raw, size, close);
            if (ending.kind != TOKEN_TAG || !ending.closing) return MD_WEB_INVALID;
            at = ending.source.end;
            continue;
        }
        if (hidden_level != 0) {
            if (same_name(raw, hidden, t.name)) {
                if (t.closing) --hidden_level;
                else if (!t.empty) ++hidden_level;
            }
            continue;
        }
        if (is_name(raw, t.name, "head")) {
            head = !t.closing;
            continue;
        }
        if (is_name(raw, t.name, "body") && !t.closing) head = false;
        if (!t.closing && !void_element(raw, t.name) && hidden_element(raw, t)) {
            if (!t.empty) {
                hidden = t.name;
                hidden_level = 1;
            }
            continue;
        }
        if (!t.closing) html_metadata(raw, t, out, &date_conflict, &version_conflict);
        if (head && !t.closing && is_name(raw,t.name,"link")) {
            Range rel, type, href;
            if (attribute(raw,t,"rel",&rel) && attribute_has_token(raw,rel,"alternate") &&
                attribute(raw,t,"type",&type) && feed_media_type(raw,type) &&
                attribute(raw,t,"href",&href)) {
                char url[MD_WEB_URL_LIMIT+1];
                if (link_url(response,host,href,url)) {
                    (void)candidate(out,host,url,t.source,true);
                }
            }
        }
        if (head) continue;
        if (response->prioritize_articles) {
            unsigned *region = NULL;
            if (is_name(raw,t.name,"article")) region = &article_depth;
            else if (is_name(raw,t.name,"main")) region = &main_depth;
            else if (t.name.end-t.name.begin == 2u &&
                     (raw[t.name.begin] == 'h' || raw[t.name.begin] == 'H') &&
                     raw[t.name.begin+1u] >= '1' && raw[t.name.begin+1u] <= '6') region = &heading_depth;
            if (region && !t.empty) {
                if (!t.closing) ++*region;
                else if (*region) --*region;
            }
        }
        if (extended) {
            if (is_name(raw,t.name,"main") || is_name(raw,t.name,"article")) main_region = !t.closing;
            if (is_name(raw,t.name,"p")) paragraph = !t.closing;
            if (t.closing && (is_name(raw,t.name,"main") || is_name(raw,t.name,"article"))) paragraph = false;
        }
        if (block_element(raw, t.name) && !flush(out, &block, &block_source)) return MD_WEB_LIMIT;
        if (is_name(raw, t.name, "a")) {
            close_anchor(&anchor, out, host, t.closing ? t.source.end : t.source.begin);
            if (!t.closing) {
                Range href;
                if (attribute(raw, t, "href", &href) && link_url(response, host, href, anchor.url)) {
                    unsigned region = (main_depth ? 1u : 0u) + (article_depth ? 2u : 0u) +
                                      (heading_depth ? 4u : 0u);
                    if (region < best_link_region) continue;
                    if (region > best_link_region) {
                        best_link_region = region;
                        size_t feeds=0;
                        for (size_t i=0;i<out->candidate_count;++i)
                            if (out->candidates[i].feed) {
                                if (feeds!=i) out->candidates[feeds]=out->candidates[i];
                                ++feeds;
                            }
                        memset(out->candidates+feeds,0,(MD_WEB_CANDIDATE_LIMIT-feeds)*sizeof out->candidates[0]);
                        out->candidate_count=feeds;
                        out->candidate_limit=out->candidate_feed_limit;
                    }
                    anchor.valid = true;
                    anchor.label_long = false;
                    anchor.begin = t.source.begin;
                    anchor.text = (Text){anchor.label, sizeof anchor.label, 0, false};
                    if (t.empty) close_anchor(&anchor, out, host, t.source.end);
                }
            }
        }
    }
    close_anchor(&anchor, out, host, size);
    return flush(out, &block, &block_source) ? MD_WEB_OK : MD_WEB_LIMIT;
}

static Range local_name(const char *raw, Range name)
{
    for (size_t i = name.begin; i < name.end; ++i) {
        if (raw[i] == ':') name.begin = i + 1;
    }
    return name;
}

typedef enum { FEED_NONE, FEED_TITLE, FEED_URL, FEED_DATE, FEED_ITEM_DATE } FeedField;

static MdWebStatus feed(const MdWebResult *response, const char *host, size_t at,
                         MdWebContent *out, bool atom)
{
    const char *raw = md_web_entity(response);
    const size_t size = response->body_size;
    Range stack[32], field_source = {0, 0};
    size_t depth = 0, item_depth = 0, field_depth = 0, first_candidate = 0;
    size_t link_begin = 0;
    bool root = false, closed = false, field_long = false, date_conflict = false;
    char label[129] = {0}, published[80] = {0};
    char value[MD_WEB_URL_LIMIT + 1], url[MD_WEB_URL_LIMIT + 1];
    Text contents = {value, sizeof value, 0, false};
    FeedField field = FEED_NONE;
    for (; at < size;) {
        Token t = next_token(raw, size, at);
        at = t.source.end;
        if (t.kind == TOKEN_ERROR) return MD_WEB_INVALID;
        if (t.kind == TOKEN_IGNORE) continue;
        if (t.kind == TOKEN_TEXT || t.kind == TOKEN_CDATA) {
            Range data = t.kind == TOKEN_CDATA ? t.name : t.source;
            if (field != FEED_NONE && !field_long &&
                !decode(raw, data, &contents, &field_source, t.kind == TOKEN_TEXT)) field_long = true;
            if (depth == 0 && (t.kind == TOKEN_CDATA || trim(raw, data).begin != data.end)) {
                return MD_WEB_INVALID;
            }
            continue;
        }
        Range name = local_name(raw, t.name);
        if (closed) return MD_WEB_INVALID;
        if (!root) {
            if (t.closing || !is_name(raw, name, atom ? "feed" : "rss")) return MD_WEB_INVALID;
            root = true;
        }
        if (t.closing) {
            if (depth == 0 || !same_name(raw, stack[depth - 1], t.name)) return MD_WEB_INVALID;
            if (field_depth == depth) {
                if (!field_long && contents.size > 0) {
                    if (field == FEED_TITLE && contents.size < sizeof label) {
                        memcpy(label, value, contents.size + 1);
                    } else if (field == FEED_URL && resolve(response->final_url, host, value, url)) {
                        (void)candidate(out, host, url, (Range){link_begin, at},false);
                    } else if (field == FEED_ITEM_DATE && contents.size < sizeof published) {
                        memcpy(published,value,contents.size+1u);
                    } else if (field == FEED_DATE) {
                        metadata(raw, field_source, out->published, sizeof out->published,
                                 &out->published_begin, &out->published_end, &date_conflict, false);
                    }
                }
                field = FEED_NONE;
                field_depth = 0;
            }
            if (item_depth == depth) {
                for (size_t i = first_candidate; i < out->candidate_count; ++i) {
                    if (label[0]) memcpy(out->candidates[i].label,label,strlen(label)+1u);
                    memcpy(out->candidates[i].published,published,strlen(published)+1u);
                }
                item_depth = 0;
            }
            closed = --depth == 0;
            continue;
        }
        if (depth == sizeof stack / sizeof stack[0]) return MD_WEB_LIMIT;
        bool item = item_depth != 0 && depth == item_depth;
        if (item && atom && is_name(raw, name, "link")) {
            Range rel, href;
            if ((!attribute(raw, t, "rel", &rel) || is_name(raw, trim(raw, rel), "alternate")) &&
                attribute(raw, t, "href", &href) && link_url(response, host, href, url)) {
                (void)candidate(out, host, url, t.source,false);
            }
        }
        if (t.empty) {
            if (depth == 0) closed = true;
            continue;
        }
        if (field == FEED_NONE && item && is_name(raw, name, "title")) field = FEED_TITLE;
        else if (field == FEED_NONE && item && is_name(raw,name,atom ? "published" : "pubDate")) field = FEED_ITEM_DATE;
        else if (field == FEED_NONE && item && !atom && is_name(raw, name, "link")) field = FEED_URL;
        else if (field == FEED_NONE && !atom && depth == 2 &&
                 is_name(raw, local_name(raw, stack[1]), "channel") &&
                 is_name(raw, name, "pubDate")) field = FEED_DATE;
        if (field_depth == 0 && field != FEED_NONE) {
            field_depth = depth + 1;
            contents.size = 0;
            contents.gap = false;
            field_source = (Range){0, 0};
            field_long = false;
            link_begin = t.source.begin;
        }
        if (item_depth == 0 &&
            ((atom && depth == 1 && is_name(raw, name, "entry")) ||
             (!atom && depth == 2 && is_name(raw, local_name(raw, stack[1]), "channel") &&
              is_name(raw, name, "item")))) {
            item_depth = depth + 1;
            first_candidate = out->candidate_count;
            label[0] = published[0] = '\0';
        }
        stack[depth++] = t.name;
    }
    return root && closed ? MD_WEB_OK : MD_WEB_INVALID;
}

static MdWebStatus pdf_content(const MdWebResult *response,MdWebContent *out)
{
    MdMediaDocument *pages=calloc(MD_DOCUMENT_PDF_PAGES,sizeof *pages);
    char *text=malloc(MD_MEDIA_PDF_TEXT_LIMIT+MD_MEDIA_PART_LIMIT);
    if (!pages || !text) { free(pages);free(text);return MD_WEB_UNAVAILABLE; }
    size_t count=0;
    MdMediaStatus status=md_document_media_read_parts("web.pdf",md_web_entity(response),
        response->body_size,"all",NULL,pages,MD_DOCUMENT_PDF_PAGES,&count,text);
    if (status!=MD_MEDIA_OK) {
        free(pages);free(text);
        if (status==MD_MEDIA_LIMIT || status==MD_MEDIA_WORK_LIMIT) return MD_WEB_LIMIT;
        if (status==MD_MEDIA_UNAVAILABLE || status==MD_MEDIA_UNSUPPORTED) return MD_WEB_UNAVAILABLE;
        return MD_WEB_MEDIA;
    }
    if (!count || count>MD_WEB_SPAN_LIMIT) { free(pages);free(text);return MD_WEB_LIMIT; }
    for (size_t i=0;i<count;++i) {
        const MdMediaDocument *page=&pages[i];
        if (page->kind!=MD_MEDIA_PDF || page->page_status!=MD_MEDIA_OK ||
            page->page_number!=i+1u || !page->bytes ||
            strcmp(page->raw_sha256,response->content_sha256) ||
            page->text_offset>MD_MEDIA_PDF_TEXT_LIMIT+MD_MEDIA_PART_LIMIT ||
            page->bytes>MD_MEDIA_PDF_TEXT_LIMIT+MD_MEDIA_PART_LIMIT-page->text_offset) {
            *out=(MdWebContent){0};free(pages);free(text);return MD_WEB_MEDIA;
        }
        if (i) {
            if (out->text_size==MD_WEB_BODY_LIMIT) {
                *out=(MdWebContent){0};free(pages);free(text);return MD_WEB_LIMIT;
            }
            out->text[out->text_size++]='\n';
        }
        if (page->bytes>MD_WEB_BODY_LIMIT-out->text_size) {
            *out=(MdWebContent){0};free(pages);free(text);return MD_WEB_LIMIT;
        }
        const char *page_text=md_document_media_text(page,text);
        if (!page_text || memchr(page_text,'\0',page->bytes) || !md_utf8_valid(page_text,page->bytes)) {
            *out=(MdWebContent){0};free(pages);free(text);return MD_WEB_INVALID;
        }
        size_t begin=out->text_size;
        memcpy(out->text+begin,page_text,page->bytes);
        out->text_size+=page->bytes;
        out->spans[out->span_count++]=(MdWebSpan){0,response->body_size,begin,out->text_size,page->page_number};
    }
    out->text[out->text_size]='\0';
    free(pages);free(text);
    return out->text_size ? MD_WEB_OK : MD_WEB_EMPTY;
}

MdWebStatus md_web_content(const MdWebResult *response, const char *allowed_host,
                            MdWebContent *out)
{
    if (out == NULL) return MD_WEB_INVALID;
    *out = (MdWebContent){0};
    if (response == NULL) return MD_WEB_INVALID;
    if (response->status != MD_WEB_OK) return response->status;
    if (!md_web_url_allowed(response->final_url, allowed_host)) return MD_WEB_DENIED;
    const size_t size = response->body_size;
    if (size == 0) return MD_WEB_EMPTY;
    const char *media = response->media_type;
    if (size > MD_WEB_ENTITY_LIMIT || !md_web_entity(response)) return MD_WEB_INVALID;
    if (!strcmp(media,"application/pdf")) return pdf_content(response,out);
    if (memchr(md_web_entity(response),'\0',size) || !md_utf8_valid(md_web_entity(response),size))
        return MD_WEB_INVALID;
    size_t at = size >= 3 && memcmp(md_web_entity(response), "\xef\xbb\xbf", 3) == 0 ? 3u : 0u;
    MdWebStatus status;
    if (strcmp(media, "text/html") == 0) {
        status = html(response, allowed_host, at, out);
    } else if (strcmp(media, "application/atom+xml") == 0 ||
               strcmp(media, "application/rss+xml") == 0) {
        status = feed(response, allowed_host, at, out, strcmp(media, "application/atom+xml") == 0);
    } else if (!strcmp(media,"application/xml") || !strcmp(media,"text/xml")) {
        const char *raw = md_web_entity(response);
        size_t scan = at;
        bool atom = false, recognized = false;
        while (scan < size) {
            Token root = next_token(raw,size,scan);
            scan = root.source.end;
            if (root.kind == TOKEN_IGNORE || (root.kind == TOKEN_TEXT && trim(raw,root.source).begin == root.source.end)) continue;
            if (root.kind == TOKEN_TAG && !root.closing) {
                Range name = local_name(raw,root.name);
                atom = is_name(raw,name,"feed");
                recognized = atom || is_name(raw,name,"rss");
            }
            break;
        }
        status = recognized ? feed(response,allowed_host,at,out,atom) : MD_WEB_MEDIA;
    } else if (strcmp(media, "text/plain") == 0 || strcmp(media, "application/json") == 0) {
        if (size > MD_WEB_BODY_LIMIT && !strcmp(media,"application/json")) return MD_WEB_LIMIT;
        size_t bytes = size > MD_WEB_BODY_LIMIT ? MD_WEB_BODY_LIMIT : size;
        while (bytes < size && ((unsigned char)md_web_entity(response)[bytes] & 0xc0u) == 0x80u) --bytes;
        memcpy(out->text,md_web_entity(response),bytes);
        out->text_size = bytes;
        out->spans[out->span_count++] = (MdWebSpan){0,bytes,0,bytes,0};
        status = MD_WEB_OK;
    } else {
        status = MD_WEB_MEDIA;
    }
    if (status != MD_WEB_OK) *out = (MdWebContent){0};
    return status;
}
