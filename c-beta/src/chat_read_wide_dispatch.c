/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
bool reading_event_chain(const Knowledge*k,const char*body,const ReadIndex*index,const char*q,Evidence*out,bool*polar);
bool reading_broad_choice(const Knowledge*k,const char*body,const char*q,Evidence*out);
bool reading_composition_query(const Knowledge*k,const char*body,const char*q,Evidence*out);

/* 資料からの意味候補を既存採否へ供給する。別の採否機構ではない。
 * 先行経路に答えがなく、競合停止でもない場合にのみ作用する。 */
static bool wide_direct(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*p){
    *p=false;
    if(!reading_broad_polar(k,body,q,e,p))return false;
    if(e->n)return true;
    if(!reading_explanation_query(k,body,q,e))return false;
    if(e->n)return true;
    return reading_broad_extract(k,body,q,e);
}
static bool wide_variant(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*p){
    *p=false;
    if(!reading_grounded_reason(k,body,q,e,p))return false;
    if(e->n)return true;
    if(!wide_direct(k,body,q,e,p))return false;
    if(e->n)return true;
    if(!reading_retrieval_query(k,body,q,NULL,NULL,e,p))return false;
    if(*p){evidence_free(e);*p=false;}
    return true;
}
static bool wide_agree(const Evidence*a,const Evidence*b){
    if(!a->n||!b->n)return false;
    for(size_t j=0;j<a->n;j++)if(!chat_equal(a->e[0].value,a->e[j].value))return false;
    for(size_t j=0;j<b->n;j++)if(!chat_equal(a->e[0].value,b->e[j].value))return false;
    return true;
}
static bool wide_collect(const Knowledge*k,const char*body,char**alts,size_t n,Evidence*out,bool*p,bool*conflict){
    bool ok=true;
    for(size_t j=0;j<n&&ok&&!*conflict;j++){
        Evidence x={0};bool xp=false;
        ok=wide_variant(k,body,alts[j],&x,&xp);
        if(ok&&x.n){
            if(!out->n){*out=x;x=(Evidence){0};*p=xp;}
            else if(*p!=xp||!wide_agree(out,&x))*conflict=true;
        }
        evidence_free(&x);
    }
    return ok;
}
bool reading_wide_fallback(const Knowledge*k,const char*body,const ReadIndex*index,
                           const char*question,Evidence*out,bool*p,bool context_only){
    if(!body||!index||index->limited||!question||!*question||out->n)return true;
    bool ok=true,polar=false,conflict=false;
    Evidence pick={0};
    if(!context_only){
        ok=wide_direct(k,body,question,&pick,&polar);
        if(ok&&pick.n){*out=pick;*p=polar;return true;}
        evidence_free(&pick);
    }
    char *alts[12]={0};size_t n=0;
    if(ok&&!context_only){
        n=reading_query_projections(k,question,alts,12);
        ok=wide_collect(k,body,alts,n,&pick,&polar,&conflict);
        for(size_t j=0;j<n;j++)free(alts[j]);
        n=0;
    }
    if(ok&&!conflict&&!pick.n){
        n=reading_discourse_alternatives(k,body,index,question,alts,12);
        ok=wide_collect(k,body,alts,n,&pick,&polar,&conflict);
        for(size_t j=0;j<n;j++)free(alts[j]);
        n=0;
    }
    if(ok&&!conflict&&!pick.n&&!context_only)
        ok=reading_source_projection_query(k,body,question,&pick,&polar);
    if(ok&&!conflict&&!pick.n&&!context_only){
        ok=reading_broad_choice(k,body,question,&pick);
        if(ok&&!pick.n)ok=reading_composition_query(k,body,question,&pick);
        if(pick.n)polar=false;
    }
    if(ok&&!conflict&&!pick.n)
        ok=reading_event_chain(k,body,index,question,&pick,&polar);
    if(ok&&!conflict&&pick.n){*out=pick;*p=polar;return true;}
    evidence_free(&pick);return ok;
}
