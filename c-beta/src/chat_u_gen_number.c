/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_gen_private.h"
#include "chat_cardinal.h"
bool ug_parse_count(const char *s,UgLocale l,size_t *count,size_t *bytes){
 static const MdCardLocale map[UG_LOCALES]={
 [UG_EN]=MD_CARD_EN,[UG_FR]=MD_CARD_FR,[UG_ES]=MD_CARD_ES,[UG_PT]=MD_CARD_PT,
 [UG_IT]=MD_CARD_IT,[UG_RU]=MD_CARD_RU,[UG_HI]=MD_CARD_HI,[UG_ZH]=MD_CARD_ZH,[UG_JA]=MD_CARD_JA};
 if((unsigned)l>=UG_LOCALES)return false;
 return md_cardinal_prefix(s,map[l],UG_MAX_ITEMS,count,bytes);
}
