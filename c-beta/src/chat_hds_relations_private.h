/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_HDS_RELATIONS_PRIVATE_H
#define MD_CHAT_HDS_RELATIONS_PRIVATE_H
#include "chat_hds_meaning.h"

/* Structural operations never choose an answer. Derived frames retain
 * the scope, time and source of their premises; graph ownership and
 * the parent links are supplied by the common meaning contract. */
#define HR_ROLE(r) (1u<<(r))
#define HR_PAIR (HR_ROLE(HM_SUBJECT)|HR_ROLE(HM_OBJECT)|HR_ROLE(HM_TIME))
bool hm_relation_view(const Knowledge*,const HmFrame*,HmFrame*);
bool hr_value_same(const char*,const char*);
const char *hr_after(const char*,const char*);
const char *hr_article(const char*);
bool hr_only(const HmFrame*,unsigned);
bool hr_atomic(const HmFrame*);
bool hr_domain(const HmFrame*,const HmFrame*);
bool hr_reference(const char*);
bool hr_asserted(const HmFrame*);
bool hr_pair(const HmFrame*);
bool hr_kin(const char*);
bool hr_kin_view(const HmFrame*,HmFrame*);
bool hr_class_match(const char*,const char*);
HmFrame hr_coordinates(const HmFrame*,HmRelation,const char*,const char*,const char*);
bool hr_insert(HmGraph*,const HmFrame*,size_t,size_t);
bool hr_opposed(const Knowledge*,const HmGraph*,const HmFrame*);
bool hr_single(const Knowledge*,HmGraph*,size_t);
bool hr_compose(const Knowledge*,HmGraph*,size_t,size_t);
#endif
