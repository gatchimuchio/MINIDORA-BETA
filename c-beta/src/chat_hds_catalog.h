/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_HDS_CATALOG_H
#define MD_CHAT_HDS_CATALOG_H
#include "chat_hds_meaning.h"
/* Ordered roles A/B, independent of grammatical voice. The Japanese key
   identifies the semantic coordinate. Alternatives are separated by '|'.
   Source patterns bind both roles; queries bind one (WH) or both (polar).
   No world fact is introduced by a construction. */
typedef struct {
    const char *id,*source,*negative,*ask_a,*ask_b,*polar;
} HmCatalogRule;
typedef struct {const HmCatalogRule *rules;size_t n;} HmCatalogDomain;
#define HC_DOMAIN(name) HmCatalogDomain hm_catalog_##name(void)
#define HC_TABLE(name) HC_DOMAIN(name){return (HmCatalogDomain){rules,sizeof rules/sizeof *rules};}
HC_DOMAIN(identity);
HC_DOMAIN(social);
HC_DOMAIN(place);
HC_DOMAIN(artifact);
HC_DOMAIN(transfer);
HC_DOMAIN(activity);
HC_DOMAIN(communication);
HC_DOMAIN(state);
HC_DOMAIN(knowledge);
HC_DOMAIN(phrasal);
HC_DOMAIN(institution);
HC_DOMAIN(nature);
HC_DOMAIN(properties1);
HC_DOMAIN(properties2);
HC_DOMAIN(properties3);
HC_DOMAIN(properties4);
bool hm_catalog_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
#endif
