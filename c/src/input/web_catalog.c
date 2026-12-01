#include "web_catalog.h"
#include "../common/json.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    const char *prefix, *suffix, *article;
} CatalogSettings;

static const CatalogSettings providers[] = {
    {"https://en.wikipedia.org/w/rest.php/v1/search/page?q=", "&limit=3",
     "https://en.wikipedia.org/w/api.php?action=query&prop=extracts&exintro=1&explaintext=1&exsentences=2&formatversion=2&format=json&titles="},
    {"https://ja.wikipedia.org/w/rest.php/v1/search/page?q=", "&limit=3",
     "https://ja.wikipedia.org/w/api.php?action=query&prop=extracts&exintro=1&explaintext=1&exsentences=2&formatversion=2&format=json&titles="},
    {"https://api.crossref.org/works?query.bibliographic=", "&rows=3&select=DOI,title",
     "https://doi.org/"},
    {"https://www.ebi.ac.uk/europepmc/webservices/rest/search?query=",
     "&format=json&resultType=lite&pageSize=2", "https://europepmc.org/article/"}
};

static bool ascii_alnum(unsigned char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

static bool append_url_part(char url[MD_WEB_URL_LIMIT+1], size_t *used, const char *text,
                           size_t length, bool keep_slash)
{
    static const char digits[] = "0123456789ABCDEF";
    for (size_t i = 0; i < length; ++i) {
        unsigned char ch = (unsigned char)text[i];
        bool literal = ascii_alnum(ch) || ch == '-' || ch == '_' || ch == '.' || ch == '~' ||
                       (keep_slash && ch == '/');
        if ((literal ? 1u : 3u) > MD_WEB_URL_LIMIT-*used) return false;
        if (literal) url[(*used)++] = (char)ch;
        else {
            url[(*used)++] = '%';
            url[(*used)++] = digits[ch >> 4];
            url[(*used)++] = digits[ch & 15u];
        }
    }
    url[*used] = '\0';
    return true;
}

bool md_web_catalog_request(MdWebCatalog catalog, const char *query, size_t length,
                            char url[MD_WEB_URL_LIMIT+1])
{
    if ((unsigned)catalog >= sizeof providers/sizeof *providers || !query || !length ||
        !md_utf8_valid(query,length)) return false;
    bool content = false;
    for (size_t i = 0; i < length; ++i) {
        unsigned char ch = (unsigned char)query[i];
        if (ch < ' ' || ch == 0x7f) return false;
        if (ch != ' ') content = true;
    }
    if (!content) return false;
    const CatalogSettings *settings = &providers[catalog];
    size_t used = strlen(settings->prefix);
    memcpy(url,settings->prefix,used+1u);
    if (!append_url_part(url,&used,query,length,false) ||
        strlen(settings->suffix) > MD_WEB_URL_LIMIT-used) return false;
    memcpy(url+used,settings->suffix,strlen(settings->suffix)+1u);
    return true;
}

static bool hex(unsigned char ch)
{
    return (ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'F');
}

static bool encoded_query(const char *text, size_t length)
{
    for (size_t i = 0; i < length; ++i) {
        unsigned char ch = (unsigned char)text[i];
        if (ascii_alnum(ch) || ch == '-' || ch == '_' || ch == '.' || ch == '~') continue;
        if (ch != '%' || length-i < 3u || !hex((unsigned char)text[i+1u]) ||
            !hex((unsigned char)text[i+2u])) return false;
        i += 2u;
    }
    return true;
}

static int provider(const char *url)
{
    if (!url) return -1;
    size_t length = strlen(url);
    for (size_t i = 0; i < sizeof providers/sizeof *providers; ++i) {
        const CatalogSettings *entry = &providers[i];
        size_t start = strlen(entry->prefix), tail = strlen(entry->suffix);
        if (length > start+tail && !memcmp(url,entry->prefix,start) &&
            !memcmp(url+length-tail,entry->suffix,tail) &&
            encoded_query(url+start,length-start-tail)) return (int)i;
    }
    return -1;
}

bool md_web_catalog_url(const char *url)
{
    return provider(url) >= 0;
}

static const MdJsonNode *string_node(const MdJson *json, int node)
{
    if (node < 0 || json->nodes[node].kind != MD_JSON_STRING || !json->nodes[node].text_len)
        return NULL;
    const MdJsonNode *item = &json->nodes[node];
    for (size_t i = 0; i < item->text_len; ++i)
        if ((unsigned char)item->text[i] < ' ' || item->text[i] == 0x7f) return NULL;
    return item;
}

static bool append_part(char url[MD_WEB_URL_LIMIT+1], size_t *n,
                         const MdJsonNode *node, bool path)
{
    if (!node || !strcmp(node->text,".") || !strcmp(node->text,"..")) return false;
    return append_url_part(url,n,node->text,node->text_len,path);
}

static bool pmc_segment(const MdJsonNode *node)
{
    if (!node || node->text_len > 32u) return false;
    for (size_t i = 0; i < node->text_len; ++i)
        if (!ascii_alnum((unsigned char)node->text[i])) return false;
    return true;
}

static bool catalog_row(const MdJson *json, int row, int type, MdWebCandidate *item)
{
    if (json->nodes[row].kind != MD_JSON_OBJECT) return false;
    int label_id = md_json_get(json,row,"title");
    if (type == MD_CATALOG_CROSSREF && label_id >= 0 && json->nodes[label_id].kind == MD_JSON_ARRAY)
        label_id = json->nodes[label_id].child;
    const MdJsonNode *label = string_node(json,label_id);
    if (!label || label->text_len >= sizeof item->label) return false;
    memcpy(item->label,label->text,label->text_len+1u);
    const CatalogSettings *settings = &providers[type];
    size_t n = strlen(settings->article);
    memcpy(item->url,settings->article,n+1u);
    if (type <= MD_CATALOG_WIKIPEDIA_JA)
        return append_part(item->url,&n,string_node(json,md_json_get(json,row,"key")),false);
    if (type == MD_CATALOG_CROSSREF) {
        const MdJsonNode *doi = string_node(json,md_json_get(json,row,"DOI"));
        return doi && doi->text_len > 4 && !memcmp(doi->text,"10.",3u) &&
               memchr(doi->text,'/',doi->text_len) && append_part(item->url,&n,doi,true);
    }
    const MdJsonNode *source = string_node(json,md_json_get(json,row,"source"));
    const MdJsonNode *id = string_node(json,md_json_get(json,row,"id"));
    if (!pmc_segment(source) || !pmc_segment(id) ||
        !append_part(item->url,&n,source,false) || n == MD_WEB_URL_LIMIT) return false;
    item->url[n++] = '/';
    return append_part(item->url,&n,id,false);
}

MdWebStatus md_web_catalog_content(const MdWebResult *response, MdWebContent *content)
{
    *content = (MdWebContent){0};
    int type = provider(response->final_url);
    if (type < 0 || strcmp(response->media_type,"application/json")) return MD_WEB_MEDIA;
    MdJson json;
    MdJsonSpan locations[MD_JSON_NODES];
    if (response->body_size > MD_WEB_BODY_LIMIT || !md_json_parse_document(&json,response->body,response->body_size,locations))
        return MD_WEB_INVALID;
    int rows = type <= MD_CATALOG_WIKIPEDIA_JA ? md_json_get(&json,0,"pages") :
               type == MD_CATALOG_CROSSREF ?
               md_json_get(&json,md_json_get(&json,0,"message"),"items") :
               md_json_get(&json,md_json_get(&json,0,"resultList"),"result");
    if (rows < 0 || json.nodes[rows].kind != MD_JSON_ARRAY) return MD_WEB_INVALID;
    for (int row = json.nodes[rows].child; row >= 0; row = json.nodes[row].next) {
        MdWebCandidate candidate = {0};
        if (!catalog_row(&json,row,type,&candidate)) {
            content->candidate_limit = true;
            continue;
        }
        bool duplicate = false;
        for (size_t i = 0; i < content->candidate_count; ++i)
            if (!strcmp(content->candidates[i].url,candidate.url)) duplicate = true;
        if (duplicate) continue;
        if (content->candidate_count == MD_WEB_CANDIDATE_LIMIT) {
            content->candidate_limit = true;
            break;
        }
        candidate.begin = locations[row].begin;
        candidate.end = locations[row].end;
        content->candidates[content->candidate_count++] = candidate;
    }
    return MD_WEB_OK;
}
