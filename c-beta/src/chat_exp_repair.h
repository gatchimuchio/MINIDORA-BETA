/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_EXP_REPAIR_H
#define MD_EXP_REPAIR_H
#include "chat_internal.h"
/* 原文と結び付く根拠だけを集め、競合する回答を選ばない。 */
bool reading_raw_proof_valid(const char*,const Evidence*);
bool reading_registry_raw(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool reading_registry_raw_status(const Knowledge*,const char*,const char*,Evidence*,bool*,bool*);
static inline bool er_prefix(const char*s,const char*p){
    while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}
    return true;
}
static inline const char*er_skip(const char*s){while(isspace((unsigned char)*s))s++;return s;}
static inline bool er_one(const char*s,const char*const*v){
    for(size_t j=0;v[j];j++)if(!strcmp(s,v[j]))return true;
    return false;
}
static inline bool er_head(const char*s){
    static const char*const h[]={"what ","who ","whom ","whose ","where ","when ","why ","which ","how ","did ","does ","do ","is ","are ","was ","were ","has ","have ","had ","can ","could ","would ","will ","should ","must ","may ","might ","for how ","in what ","on what ","at what ","by whom ","with what ","to whom ","from whom ",NULL};
    s=er_skip(s);for(size_t j=0;h[j];j++)if(er_prefix(s,h[j]))return true;
    return false;
}
static inline bool er_ref(const char*q){
    static const char*const w[]={"he","she","him","her","they","them","his","their","it","its","this","that","these","those","here","there","else","former","latter",NULL};
    for(size_t j=0;w[j];j++)if(chat_ascii_word_match(q,w[j]))return true;
    return false;
}
static inline bool er_explicit(const char*q){
    q=er_skip(q);return er_head(q)&&!er_ref(q)&&!er_prefix(q,"what about ")&&!er_prefix(q,"how about ");
}
static inline bool er_scope(const char*q){
    static const char*const w[]={"first","last","next","previous","earliest","latest","before","after","then","all","both","every","each","most","least","other","else","paragraph","sentence","section","chapter","quote","quotation","according","only","also","total","altogether",NULL};
    if(er_prefix(er_skip(q),"how many ")||er_prefix(er_skip(q),"how much ")||er_prefix(er_skip(q),"how often ")||er_prefix(er_skip(q),"how long "))return true;
    for(size_t j=0;w[j];j++)if(chat_ascii_word_match(q,w[j]))return true;
    return false;
}
static inline bool er_polar_question(const char*q){
    static const char*const h[]={"did ","does ","do ","is ","are ","was ","were ","has ","have ","had ","can ","could ","would ","will ","should ","must ","may ","might ",NULL};
    q=er_skip(q);for(size_t j=0;h[j];j++)if(er_prefix(q,h[j]))return true;
    return false;
}
static inline const char*er_surface(const char*s){
    s=er_skip(s);
    if(er_prefix(s,"the "))return s+4;
    if(er_prefix(s,"an "))return s+3;
    if(er_prefix(s,"a "))return s+2;
    if(er_prefix(s,"in ")||er_prefix(s,"on ")||er_prefix(s,"at "))return s+3;
    return s;
}
typedef struct {Evidence pick;bool polar,conflict;} ErPick;
static inline bool er_unref(const char*v){
    static const char*const p[]={"he","she","it","they","him","her","them","his","hers","theirs","this","that","there","here",NULL};
    for(size_t j=0;p[j];j++)if(chat_equal(v,p[j]))return false;
    return true;
}
static inline void er_offer(ErPick*r,const char*body,Evidence*e,bool p){
    if(!e->n||!reading_raw_proof_valid(body,e))return;
    if(p&&(!chat_equal(e->e[0].value,"一致")&&!chat_equal(e->e[0].value,"反証")))return;
    if(!p&&!er_unref(e->e[0].value))return;
    for(size_t j=1;j<e->n;j++)if(!chat_equal(er_surface(e->e[0].value),er_surface(e->e[j].value))){r->conflict=true;return;}
    if(!r->pick.n){r->pick=*e;*e=(Evidence){0};r->polar=p;}
    else if(p!=r->polar||!chat_equal(er_surface(r->pick.e[0].value),er_surface(e->e[0].value)))r->conflict=true;
}
static inline bool er_finish(ErPick*r,Evidence*out,bool*p,bool ok){
    if(ok&&!r->conflict&&r->pick.n){*out=r->pick;r->pick=(Evidence){0};*p=r->polar;}
    evidence_free(&r->pick);return ok;
}
#endif
