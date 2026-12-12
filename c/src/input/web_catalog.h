#ifndef MD_WEB_CATALOG_H
#define MD_WEB_CATALOG_H

#include "web_content.h"

typedef enum {
    MD_CATALOG_WIKIPEDIA_EN, MD_CATALOG_WIKIPEDIA_JA, MD_CATALOG_CROSSREF, MD_CATALOG_EUROPE_PMC,
    MD_CATALOG_DEFINITION_EN, MD_CATALOG_DEFINITION_JA
} MdWebCatalog;

bool md_web_catalog_request(MdWebCatalog catalog, const char *query, size_t length,
                            char url[MD_WEB_URL_LIMIT+1]);
#define MD_WIKI_TITLE_LIMIT 128u

typedef struct {
    char title[MD_WIKI_TITLE_LIMIT+1u], text[MD_WEB_BODY_LIMIT+1], page_id[24];
    size_t begin, end;
} MdWikiDefinition;
bool md_web_title_equal(const char *left, const char *right);
/* Resolve only a unique candidate whose canonical title matches the request. */
bool md_web_catalog_select_unique_title(const MdWebCandidate *candidates, size_t count,
                                       const char *title, size_t *ordinal);
/* Read one canonical article body and its original JSON string range. */
bool md_web_catalog_article(const char *url, const char *json, size_t bytes,
                            MdWikiDefinition *entry);
bool md_web_catalog_definition(const char *url, const char *json, size_t bytes,
                               const char *term, MdWikiDefinition *entry);
bool md_web_catalog_url(const char *url);
bool md_web_catalog_article_url(const char *url);
MdWebStatus md_web_catalog_content(const MdWebResult *response, MdWebContent *content);
MdWebStatus md_web_catalog_article_content(const MdWebResult *response, const char *allowed_host,
                                           MdWebContent *content);

#endif
