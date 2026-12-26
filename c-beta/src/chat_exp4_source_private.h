/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_EXP4_SOURCE_PRIVATE_H
#define MD_EXP4_SOURCE_PRIVATE_H
#include "chat_exp_repair.h"
#include "chat_next_relation_private.h"
/* 原文の明示命題だけを射影し、証拠は元の文を保持する。 */
#define SX4_MAX 12u
typedef struct {char *text[SX4_MAX];size_t count;bool limited;} SX4Views;
typedef bool (*SX4Project)(const Knowledge*,const NrxTokens*,SX4Views*);
static inline bool sx4_add(SX4Views*v,ChatBuf*b){
    if(b->failed){free(b->s);*b=(ChatBuf){0};return false;}
    char*s=cb_take(b);if(!s)return false;
    for(size_t j=0;j<v->count;j++)if(chat_equal(v->text[j],s)){free(s);return true;}
    if(v->count==SX4_MAX){v->limited=true;free(s);return true;}
    v->text[v->count++]=s;return true;
}
static inline bool sx4_slice(SX4Views*v,const NrxTokens*t,size_t a,size_t z){
    ChatBuf b={0};nrx_append(&b,t,(NrxSpan){a,z});cb_add(&b,".");return sx4_add(v,&b);
}
static inline bool sx4_join(SX4Views*v,const NrxTokens*t,size_t a,size_t z,const char*mid,size_t x,size_t y){
    ChatBuf b={0};nrx_append(&b,t,(NrxSpan){a,z});cb_add(&b,mid);nrx_append(&b,t,(NrxSpan){x,y});cb_add(&b,".");return sx4_add(v,&b);
}
static inline bool sx4_ref(const char*w){return NRX_IS(w,"he","she","they","it","we","you","i","him","her","them","this","that","these","those","there","here");}
static inline bool sx4_nominal(const Knowledge*k,const NrxTokens*t,size_t a,size_t z){
    if(!nrx_np(t,(NrxSpan){a,z})||sx4_ref(t->w[a].k)||z-a>10)return false;
    for(size_t j=a;j<z;j++){
        if(NRX_IS(t->w[j].k,"formerly","then","now","only","other","former","possible","alleged","several","many","all","some","more","less"))return false;
        if(j>a&&!t->w[j].name&&nrx_finite(k,t,j)&&!nrx_det(t->w[j-1].k))return false;
    }
    return true;
}
static inline size_t sx4_subject_end(const Knowledge*k,const NrxTokens*t,size_t a,size_t z){
    for(size_t j=a+1;j<z&&j<a+12;j++){
        if(nrx_finite(k,t,j)&&sx4_nominal(k,t,a,j))return j;
        if(nrx_conj(t->w[j].k)||nrx_gap(t,j,",;:"))break;
    }
    return 0;
}
bool sx4_coord(const Knowledge*,const NrxTokens*,SX4Views*);
bool sx4_appos(const Knowledge*,const NrxTokens*,SX4Views*);
bool sx4_supplement(const Knowledge*,const NrxTokens*,SX4Views*);
bool sx4_subord(const Knowledge*,const NrxTokens*,SX4Views*);
bool reading_exp4_source_project(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,SX4Project,const char*);
#endif
