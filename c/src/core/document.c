#include "document.h"

#include <string.h>

static const MdJsonNode *string_value(const MdJson *j, int i) {
    if (i < 0 || j->nodes[i].kind != MD_JSON_STRING || !j->nodes[i].text_len) return NULL;
    return &j->nodes[i];
}

static bool equals(const MdJson *j, int obj, const char *key, const char *value) {
    const MdJsonNode *node = string_value(j,md_json_get(j,obj,key));
    return node && node->text_len == strlen(value) && !memcmp(node->text,value,node->text_len);
}

static bool safe_text(const char *s, size_t n, size_t max, bool multiline) {
    if (!s || !n || n > max || !md_utf8_valid(s,n) ||
        (n >= 3 && !memcmp(s,"\xef\xbb\xbf",3))) return false;
    for (size_t i = 0; i < n; ++i) {
        const unsigned char c = (unsigned char)s[i];
        if (c < 0x20u && !(multiline && (c == '\t' || c == '\n' || c == '\r'))) return false;
        if (c == 0x7fu || (c == 0xc2u && i + 1 < n &&
                           (unsigned char)s[i+1] >= 0x80u &&
                           (unsigned char)s[i+1] <= 0x9fu)) return false;
    }
    return true;
}

static size_t fields(const MdJson *j, int obj) {
    if (obj < 0 || j->nodes[obj].kind != MD_JSON_OBJECT) return 0;
    size_t count = 0;
    for (int k = j->nodes[obj].child; k >= 0; k = j->nodes[k].next) ++count;
    return count;
}

static bool valid_view(const MdDocumentView *d) {
    return d->label && safe_text(d->label->text,d->label->text_len,MD_DOCUMENT_LABEL_LIMIT,false) &&
           (!d->source || safe_text(d->source->text,d->source->text_len,MD_DOCUMENT_SOURCE_LIMIT,false)) &&
           d->text && safe_text(d->text->text,d->text->text_len,MD_DOCUMENT_LIMIT,true);
}

bool md_document_read(const MdJson *j, MdDocumentView *d) {
    int body = md_json_get(j,0,"本体"), doc = md_json_get(j,body,"資料");
    bool web = equals(j,body,"情報源区分","外部取得");
    if (!equals(j,0,"種別","根拠") || (!web && !equals(j,body,"情報源区分","資料入力")) ||
        !equals(j,body,"認識種別","資料記載") || fields(j,body) != (web ? 4u : 3u)) return false;
    int source = md_json_get(j,doc,"出所");
    d->label = string_value(j,md_json_get(j,doc,"名称"));
    d->text = string_value(j,md_json_get(j,doc,"本文"));
    d->source = string_value(j,source);
    const MdJsonNode *media = string_value(j,md_json_get(j,doc,"媒体"));
    return fields(j,doc) == (source < 0 ? 3u : 4u) &&
           (equals(j,doc,"媒体","text/plain") || (web && media && md_web_media_supported(media->text))) &&
           (source < 0 || d->source) && valid_view(d);
}

bool md_document_encode(const MdScope *scope, size_t turn, const char *label, const char *source,
                        const char *text, size_t n, char wire[MD_WIRE_CAP]) {
    size_t label_n = label ? strlen(label) : 0, source_n = source ? strlen(source) : 0;
    if (!safe_text(label,label_n,MD_DOCUMENT_LABEL_LIMIT,false) ||
        (source && !safe_text(source,source_n,MD_DOCUMENT_SOURCE_LIMIT,false)) ||
        !safe_text(text,n,MD_DOCUMENT_LIMIT,true)) return false;
    char id[MD_ID_LIMIT+1];
    if (!md_make_id(id,"evidence",turn)) return false;
    MdWriter w = {wire,0,MD_WIRE_CAP,true};
    md_record_start(&w,"根拠",id,scope);
    md_write(&w,"\"本体\":{\"情報源区分\":\"資料入力\",\"認識種別\":\"資料記載\",\"資料\":{\"名称\":");
    md_quote_n(&w,label,label_n);
    md_write(&w,",\"媒体\":\"text/plain\"");
    if (source) {
        md_write(&w,",\"出所\":");
        md_quote_n(&w,source,source_n);
    }
    md_write(&w,",\"本文\":");
    md_quote_n(&w,text,n);
    md_write(&w,"}}}");
    return w.ok;
}

bool md_document_encode_web(const MdScope *scope, size_t turn, const char *id,
                             const char *host, const MdWebObservation *observation, bool rich,
                             char wire[MD_WIRE_CAP]) {
    const MdWebResult *web = &observation->response;
    const MdWebContent *content = &observation->content;
    const char *text = rich ? content->text : web->body;
    size_t size = rich ? content->text_size : web->body_size;
    if (observation->interpreted != MD_WEB_OK || !safe_text(text,size,MD_DOCUMENT_LIMIT,true))
        return false;
    char evidence[MD_ID_LIMIT+1];
    if (!md_make_id(evidence,"evidence",turn)) return false;
    MdWriter w = {wire,0,MD_WIRE_CAP,true};
    md_record_start(&w,"根拠",evidence,scope);
    md_write(&w,"\"本体\":{\"情報源区分\":\"外部取得\",\"認識種別\":\"資料記載\",\"取得\":{\"作用ID\":");
    md_quote_n(&w,id,strlen(id));
    md_write(&w,",\"取得時点\":");
    md_quote_n(&w,web->retrieved_at,strlen(web->retrieved_at));
    md_write(&w,",\"内容SHA256\":");
    md_quote_n(&w,web->content_sha256,strlen(web->content_sha256));
    if (rich && content->span_count) {
        md_write(&w,",\"原典対応\":");
        md_web_write_spans(&w,content);
    }
    if (rich && content->published[0]) {
        md_write(&w,",\"情報時点\":");
        md_quote_n(&w,content->published,strlen(content->published));
    }
    if (rich && content->version[0]) {
        md_write(&w,",\"資料版\":");
        md_quote_n(&w,content->version,strlen(content->version));
    }
    md_write(&w,"},\"資料\":{\"名称\":");
    md_quote_n(&w,host,strlen(host));
    md_write(&w,",\"媒体\":");
    md_quote_n(&w,web->media_type,strlen(web->media_type));
    md_write(&w,",\"出所\":");
    md_quote_n(&w,web->final_url,strlen(web->final_url));
    md_write(&w,",\"本文\":");
    md_quote_n(&w,text,size);
    md_write(&w,"}}}");
    return w.ok;
}

