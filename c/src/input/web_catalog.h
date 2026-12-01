#ifndef MD_WEB_CATALOG_H
#define MD_WEB_CATALOG_H

#include "web_content.h"

typedef enum {
    MD_CATALOG_WIKIPEDIA_EN, MD_CATALOG_WIKIPEDIA_JA, MD_CATALOG_CROSSREF, MD_CATALOG_EUROPE_PMC
} MdWebCatalog;

bool md_web_catalog_request(MdWebCatalog catalog, const char *query, size_t length,
                            char url[MD_WEB_URL_LIMIT+1]);
bool md_web_catalog_url(const char *url);
MdWebStatus md_web_catalog_content(const MdWebResult *response, MdWebContent *content);

#endif
