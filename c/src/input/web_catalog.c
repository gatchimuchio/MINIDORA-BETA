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
     "&format=json&resultType=lite&pageSize=2", "https://europepmc.org/article/"},
    {"https://en.wikipedia.org/w/rest.php/v1/search/page?q=", "&limit=2",
     "https://en.wikipedia.org/w/api.php?action=query&prop=extracts%7Cpageprops&ppprop=disambiguation&exintro=1&explaintext=1&exsentences=2&formatversion=2&format=json&pageids="},
    {"https://ja.wikipedia.org/w/rest.php/v1/search/page?q=", "&limit=2",
     "https://ja.wikipedia.org/w/api.php?action=query&prop=extracts%7Cpageprops&ppprop=disambiguation&exintro=1&explaintext=1&exsentences=2&formatversion=2&format=json&pageids="}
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
    return (ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'F') ||
           (ch >= 'a' && ch <= 'f');
}

static unsigned hex_value(unsigned char ch)
{
    if (ch >= '0' && ch <= '9') return (unsigned)(ch-'0');
    if (ch >= 'A' && ch <= 'F') return (unsigned)(ch-'A'+10);
    return (unsigned)(ch-'a'+10);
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

static bool wikipedia_article_request(const char *url,char title[MD_WIKI_TITLE_LIMIT+1u],
                                      char page_id[24])
{
    if (!url) return false;
    for (unsigned i=MD_CATALOG_WIKIPEDIA_EN; i<=MD_CATALOG_WIKIPEDIA_JA; ++i) {
        const char *prefix=providers[i].article;
        size_t n=strlen(prefix);
        if (strncmp(url,prefix,n)) continue;
        const char *encoded=url+n;
        size_t bytes=strlen(encoded), used=0;
        if (!bytes || !encoded_query(encoded,bytes)) return false;
        for (size_t at=0; at<bytes; ++at) {
            unsigned char ch=(unsigned char)encoded[at];
            if (ch=='%') {
                ch=(unsigned char)(16u*hex_value((unsigned char)encoded[at+1u])+hex_value((unsigned char)encoded[at+2u]));
                at+=2u;
            }
            if (ch=='_') ch=' ';
            if (!ch || ch<0x20u || ch==0x7fu || used>=MD_WIKI_TITLE_LIMIT) return false;
            title[used++]=(char)ch;
        }
        title[used]='\0';
        return md_utf8_valid(title,used);
    }
    for (unsigned i=MD_CATALOG_DEFINITION_EN; i<=MD_CATALOG_DEFINITION_JA; ++i) {
        const char *prefix=providers[i].article;
        size_t n=strlen(prefix);
        if (strncmp(url,prefix,n)) continue;
        const char *id=url+n;
        size_t bytes=strlen(id);
        if (!bytes || bytes>=24u || id[0]=='0' || strspn(id,"0123456789")!=bytes) return false;
        memcpy(page_id,id,bytes+1u);
        return true;
    }
    return false;
}

bool md_web_catalog_article_url(const char *url)
{
    char title[MD_WIKI_TITLE_LIMIT+1u]={0}, page_id[24]={0};
    return wikipedia_article_request(url,title,page_id);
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
    if (type >= MD_CATALOG_DEFINITION_EN) {
        int id = md_json_get(json,row,"id");
        if (id < 0 || json->nodes[id].kind != MD_JSON_NUMBER || !json->nodes[id].text_len ||
            json->nodes[id].text[0] == '0' || json->nodes[id].text_len >= 24u ||
            strspn(json->nodes[id].text,"0123456789") != json->nodes[id].text_len) return false;
        return append_url_part(item->url,&n,json->nodes[id].text,json->nodes[id].text_len,false);
    }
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
    if (!response || !content) return MD_WEB_INVALID;
    *content = (MdWebContent){0};
    int type = provider(response->final_url);
    if (type < 0 || strcmp(response->media_type,"application/json")) return MD_WEB_MEDIA;
    const char *raw=md_web_entity(response);
    if (!response->body_size) return MD_WEB_EMPTY;
    if (response->body_size>MD_JSON_LIMIT) return MD_WEB_LIMIT;
    if (!raw || memchr(raw,'\0',response->body_size) || !md_utf8_valid(raw,response->body_size))
        return MD_WEB_INVALID;
    MdJson json;
    MdJsonSpan locations[MD_JSON_NODES];
    if (!md_json_parse_document(&json,raw,response->body_size,locations))
        return MD_WEB_INVALID;
    int rows = (type <= MD_CATALOG_WIKIPEDIA_JA || type >= MD_CATALOG_DEFINITION_EN) ? md_json_get(&json,0,"pages") :
               type == MD_CATALOG_CROSSREF ?
               md_json_get(&json,md_json_get(&json,0,"message"),"items") :
               md_json_get(&json,md_json_get(&json,0,"resultList"),"result");
    if (rows < 0 || json.nodes[rows].kind != MD_JSON_ARRAY) return MD_WEB_INVALID;
    for (int row = json.nodes[rows].child; row >= 0; row = json.nodes[row].next) {
        MdWebCandidate candidate = {0};
        if (!catalog_row(&json,row,type,&candidate)) {
            content->candidate_invalid = true;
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

/* MediaWiki title comparison matches URL decoding: underscores are spaces;
   preserve all other spelling beyond the initial ASCII capitalization. */
bool md_web_title_equal(const char *left, const char *right)
{
    if (!left || !right || !*left || !*right) return false;
    for (size_t i=0; ; ++i) {
        unsigned char a=(unsigned char)left[i], b=(unsigned char)right[i];
        if (a=='_') a=' ';
        if (b=='_') b=' ';
        if (!i) {
            if (a>='A' && a<='Z') a=(unsigned char)(a+32);
            if (b>='A' && b<='Z') b=(unsigned char)(b+32);
        }
        if (a!=b) return false;
        if (!a) return true;
    }
}

bool md_web_catalog_select_unique_title(const MdWebCandidate *candidates, size_t count,
                                       const char *title, size_t *ordinal)
{
    if (ordinal) *ordinal=0;
    if (!candidates || !title || !*title || !ordinal) return false;
    size_t match=0;
    for (size_t i=0; i<count; ++i) {
        if (!md_web_title_equal(candidates[i].label,title)) continue;
        if (match) return false;
        match=i+1u;
    }
    if (!match) return false;
    *ordinal=match;
    return true;
}

static bool catalog_article(const char *url, const char *raw, size_t bytes,
                            const char *term, MdWikiDefinition *entry)
{
    if (!url || !raw || !entry) return false;
    char requested_title[MD_WIKI_TITLE_LIMIT+1u]={0}, requested_id[24]={0};
    if (!wikipedia_article_request(url,requested_title,requested_id)) return false;
    MdJson j;
    MdJsonSpan positions[MD_JSON_NODES];
    if (!md_json_parse_document(&j,raw,bytes,positions)) return false;
    int pages=md_json_get(&j,md_json_get(&j,0,"query"),"pages");
    if (pages<0 || j.nodes[pages].kind!=MD_JSON_ARRAY || j.nodes[pages].child<0) return false;
    int page=j.nodes[pages].child, pid=md_json_get(&j,page,"pageid"), ns=md_json_get(&j,page,"ns");
    int props=md_json_get(&j,page,"pageprops"), extract=md_json_get(&j,page,"extract");
    const MdJsonNode *title=string_node(&j,md_json_get(&j,page,"title"));
    if (j.nodes[page].next>=0 || pid<0 || j.nodes[pid].kind!=MD_JSON_NUMBER ||
        !j.nodes[pid].text_len || j.nodes[pid].text_len>=sizeof entry->page_id ||
        j.nodes[pid].text[0]=='0' || strspn(j.nodes[pid].text,"0123456789")!=j.nodes[pid].text_len ||
        (requested_id[0] && strcmp(j.nodes[pid].text,requested_id)) || ns<0 || j.nodes[ns].kind!=MD_JSON_NUMBER ||
        strcmp(j.nodes[ns].text,"0") || md_json_get(&j,page,"missing")>=0 ||
        md_json_get(&j,page,"invalid")>=0 || (props>=0 && (j.nodes[props].kind!=MD_JSON_OBJECT ||
        md_json_get(&j,props,"disambiguation")>=0)) || !title || title->text_len>MD_WIKI_TITLE_LIMIT ||
        (requested_title[0] && !md_web_title_equal(title->text,requested_title)) ||
        (term && !md_web_title_equal(title->text,term)) ||
        extract<0 || j.nodes[extract].kind!=MD_JSON_STRING) return false;
    const MdJsonNode *body=&j.nodes[extract];
    if (!body->text_len || body->text_len>=sizeof entry->text || memchr(body->text,'\0',body->text_len) ||
        strspn(body->text," \t\r\n")==body->text_len) return false;
    memcpy(entry->title,title->text,title->text_len+1u);
    memcpy(entry->text,body->text,body->text_len+1u);
    memcpy(entry->page_id,j.nodes[pid].text,j.nodes[pid].text_len+1u);
    entry->begin=positions[extract].begin+1u;
    entry->end=positions[extract].end-1u;
    return true;
}

bool md_web_catalog_article(const char *url, const char *raw, size_t bytes,
                            MdWikiDefinition *entry)
{
    return catalog_article(url,raw,bytes,NULL,entry);
}

bool md_web_catalog_definition(const char *url, const char *raw, size_t bytes,
                               const char *term, MdWikiDefinition *entry)
{
    return term && catalog_article(url,raw,bytes,term,entry);
}

MdWebStatus md_web_catalog_article_content(const MdWebResult *response,const char *allowed_host,
                                           MdWebContent *content)
{
    if (!response || !content) return MD_WEB_INVALID;
    *content=(MdWebContent){0};
    if (response->status!=MD_WEB_OK) return response->status;
    if (!md_web_url_allowed(response->final_url,allowed_host)) return MD_WEB_DENIED;
    if (strcmp(response->media_type,"application/json")) return MD_WEB_MEDIA;
    const char *raw=md_web_entity(response);
    if (!response->body_size) return MD_WEB_EMPTY;
    if (response->body_size>MD_WEB_ENTITY_LIMIT || !raw || memchr(raw,'\0',response->body_size) ||
        !md_utf8_valid(raw,response->body_size)) return MD_WEB_INVALID;
    MdWikiDefinition article={0};
    if (!md_web_catalog_article(response->final_url,raw,response->body_size,&article)) return MD_WEB_INVALID;
    size_t text_size=strlen(article.text);
    memcpy(content->text,article.text,text_size+1u);
    content->text_size=text_size;
    content->span_count=1u;
    content->spans[0]=(MdWebSpan){article.begin,article.end,0,text_size,0};
    return MD_WEB_OK;
}
