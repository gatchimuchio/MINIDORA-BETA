#ifndef MD_WEB_CATALOG_H
#define MD_WEB_CATALOG_H

#include "web_content.h"

typedef enum {
    MD_CATALOG_WIKIPEDIA_EN, MD_CATALOG_WIKIPEDIA_JA, MD_CATALOG_CROSSREF, MD_CATALOG_EUROPE_PMC,
    MD_CATALOG_DEFINITION_EN, MD_CATALOG_DEFINITION_JA
} MdWebCatalog;

bool md_web_catalog_request(MdWebCatalog catalog, const char *query, size_t length,
                            char url[MD_WEB_URL_LIMIT+1]);
typedef struct {
    char title[129], text[MD_WEB_BODY_LIMIT+1], page_id[24];
    size_t begin, end;
} MdWikiDefinition;
bool md_web_title_equal(const char *left, const char *right);
bool md_web_catalog_definition(const char *url, const char *json, size_t bytes,
                               const char *term, MdWikiDefinition *entry);
bool md_web_catalog_url(const char *url);
MdWebStatus md_web_catalog_content(const MdWebResult *response, MdWebContent *content);

#endif
