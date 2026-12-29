/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_HDS_VALENCY_H
#define MD_CHAT_HDS_VALENCY_H
#include "chat_hds_meaning.h"
/* A=agent, B=theme, C=selected participant/adjunct, D=second participant.
 * Relations are expressed by the schema key, not the surface word order. */
typedef struct {
    const char *id,*source,*negative,*ask[4],*polar;
    unsigned roles;
    const char *type[4],*marker[4];
} HmValencyRule;
typedef struct {const HmValencyRule *rules;size_t n;} HmValencyDomain;
#define HV_DOMAIN(name) HmValencyDomain hm_valency_##name(void)
#define HV_TABLE(name) HV_DOMAIN(name){return (HmValencyDomain){rules,sizeof rules/sizeof *rules};}
HV_DOMAIN(transfer);
HV_DOMAIN(movement);
HV_DOMAIN(creation);
HV_DOMAIN(communication);
HV_DOMAIN(social);
HV_DOMAIN(protection);
HV_DOMAIN(exchange);
HV_DOMAIN(physical);
HV_DOMAIN(change);
HV_DOMAIN(knowledge);
HV_DOMAIN(institution);
HV_DOMAIN(nature);
HV_DOMAIN(time);
HV_DOMAIN(purpose);
HV_DOMAIN(quad);
HV_DOMAIN(attachment);
HV_DOMAIN(evaluation);
HV_DOMAIN(compliance);
HV_DOMAIN(journey);
bool hm_valency_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_valency_growth_conflict(const Knowledge*,const char*,const char*);
bool hm_valency_growth_correction(const Knowledge*,const char*,const char*,const char*,Evidence*);
bool hm_valency_protection_conflict(const Knowledge*,const char*,const char*);
bool hm_valency_followup(const Knowledge*,const HmGraph*,const char*,const char*,const char*,const char*,Evidence*);
#endif
