/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
bool reading_next_partial_context(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_raw_completion(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool);
bool reading_registry_next(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool);
bool reading_registry_later(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool);
bool reading_registry_extensions(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool);
size_t reading_discourse_reformulations(const Knowledge*,const char*,const ReadIndex*,const char*,char**,size_t);
size_t reading_semantic_query_views(const Knowledge*,const char*,const char*,char**,size_t);
size_t reading_request_projections(const Knowledge*,const char*,char**,size_t);
bool reading_registry_direct(const Knowledge*k,const char*b,const char*q,Evidence*e,bool*p);
bool reading_registry_advanced(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p,bool context_only);

/* 資料からの意味候補を既存採否へ供給する。別の採否機構ではない。
 * 先行経路に答えがなく、競合停止でもない場合にのみ作用する。 */
static bool wide_direct(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*p){
    return reading_registry_direct(k,body,q,e,p);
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
/* New transforms reuse all applicable source operators. Do not close
 * a question on an ambiguous set of transformed coordinates. */
static bool wide_extended_collect(const Knowledge*k,const char*body,const ReadIndex*index,char**alts,size_t n,Evidence*out,bool*p,bool*conflict){
    bool ok=true;
    for(size_t j=0;j<n&&ok&&!*conflict;j++){
        Evidence x={0};bool xp=false;
        ok=wide_variant(k,body,alts[j],&x,&xp);
        if(ok&&!x.n)ok=reading_registry_advanced(k,body,index,alts[j],&x,&xp,false);
        if(ok&&!x.n)ok=reading_registry_extensions(k,body,index,alts[j],&x,&xp,false);
        if(ok&&x.n){
            if(!out->n){*out=x;x=(Evidence){0};*p=xp;}
            else if(*p!=xp||!wide_agree(out,&x))*conflict=true;
        }
        evidence_free(&x);
    }
    return ok;
}
static bool wide_semantic_collect(const Knowledge*k,const char*body,const ReadIndex*index,char**alts,size_t n,Evidence*out,bool*p,bool*conflict){
    bool ok=true;
    for(size_t j=0;j<n&&ok&&!*conflict;j++){
        Evidence x={0};bool xp=false;
        ok=wide_variant(k,body,alts[j],&x,&xp);
        if(ok&&!x.n)ok=reading_registry_advanced(k,body,index,alts[j],&x,&xp,false);
        if(ok&&!x.n)ok=reading_registry_extensions(k,body,index,alts[j],&x,&xp,false);
        if(ok&&!x.n)ok=reading_registry_later(k,body,index,alts[j],&x,&xp,false);
        if(ok&&x.n){
            if(!out->n){*out=x;x=(Evidence){0};*p=xp;}
            else if(*p!=xp||!wide_agree(out,&x))*conflict=true;
        }
        evidence_free(&x);
    }
    return ok;
}
/* New providers also consume already available meaning transformations.
 * Distinct transformed answers must agree before evidence is forwarded. */
static bool wide_next_collect(const Knowledge*k,const char*body,const ReadIndex*index,char**alts,size_t n,Evidence*out,bool*p,bool*conflict){
    bool ok=true;
    for(size_t j=0;j<n&&ok&&!*conflict;j++){
        Evidence x={0};bool xp=false;
        ok=reading_registry_next(k,body,index,alts[j],&x,&xp,false);
        if(ok&&x.n){
            if(!out->n){*out=x;x=(Evidence){0};*p=xp;}
            else if(*p!=xp||!wide_agree(out,&x))*conflict=true;
        }
        evidence_free(&x);
    }
    return ok;
}
static bool wide_new_collect(const Knowledge*k,const char*body,const ReadIndex*index,char**alts,size_t n,Evidence*out,bool*p,bool*conflict){
    bool ok=true;
    for(size_t j=0;j<n&&ok&&!*conflict;j++){
        Evidence x={0};bool xp=false;
        ok=reading_registry_extensions(k,body,index,alts[j],&x,&xp,false);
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
    if(!body||!index||!question||!*question||out->n)return true;
    if(index->limited){
        if(!reading_raw_completion(k,body,index,question,out,p,context_only))return false;
        if(out->n)return true;
        return reading_next_partial_context(k,body,index,question,out,p);
    }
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
    if(ok&&!conflict&&!pick.n)
        ok=reading_registry_advanced(k,body,index,question,&pick,&polar,context_only);
    if(ok&&!conflict&&!pick.n&&!context_only)
        ok=reading_registry_extensions(k,body,index,question,&pick,&polar,false);
    /* Connect new providers to existing transformations as well. A
       lexical surface change can make a new proof available; repeat
       neither a successful old route nor a conflicting route. */
    if(ok&&!conflict&&!pick.n&&!context_only){
        n=reading_query_projections(k,question,alts,12);
        ok=wide_new_collect(k,body,index,alts,n,&pick,&polar,&conflict);
        for(size_t j=0;j<n;j++)free(alts[j]);
        n=0;
    }
    if(ok&&!conflict&&!pick.n){
        n=reading_discourse_alternatives(k,body,index,question,alts,12);
        ok=wide_new_collect(k,body,index,alts,n,&pick,&polar,&conflict);
        for(size_t j=0;j<n;j++)free(alts[j]);
        n=0;
    }
    if(ok&&!conflict&&!pick.n&&!context_only){
        n=reading_request_projections(k,question,alts,12);
        ok=wide_extended_collect(k,body,index,alts,n,&pick,&polar,&conflict);
        for(size_t j=0;j<n;j++)free(alts[j]);
        n=0;
    }
    if(ok&&!conflict&&!pick.n){
        n=reading_discourse_reformulations(k,body,index,question,alts,12);
        ok=wide_extended_collect(k,body,index,alts,n,&pick,&polar,&conflict);
        for(size_t j=0;j<n;j++)free(alts[j]);
    }
    if(ok&&!conflict&&!pick.n)
        ok=reading_registry_later(k,body,index,question,&pick,&polar,context_only);
    if(ok&&!conflict&&!pick.n&&!context_only){
        n=reading_semantic_query_views(k,body,question,alts,12);
        ok=wide_semantic_collect(k,body,index,alts,n,&pick,&polar,&conflict);
        for(size_t j=0;j<n;j++)free(alts[j]);
    }
    if(ok&&!conflict&&!pick.n)
        ok=reading_registry_next(k,body,index,question,&pick,&polar,context_only);
    if(ok&&!conflict&&!pick.n&&!context_only){
        n=reading_query_projections(k,question,alts,12);
        ok=wide_next_collect(k,body,index,alts,n,&pick,&polar,&conflict);
        for(size_t j=0;j<n;j++)free(alts[j]);
    }
    if(ok&&!conflict&&!pick.n){
        n=reading_discourse_alternatives(k,body,index,question,alts,12);
        ok=wide_next_collect(k,body,index,alts,n,&pick,&polar,&conflict);
        for(size_t j=0;j<n;j++)free(alts[j]);
    }
    if(ok&&!conflict&&!pick.n&&!context_only){
        n=reading_request_projections(k,question,alts,12);
        ok=wide_next_collect(k,body,index,alts,n,&pick,&polar,&conflict);
        for(size_t j=0;j<n;j++)free(alts[j]);
    }
    if(ok&&!conflict&&pick.n){*out=pick;*p=polar;return true;}
    evidence_free(&pick);return ok;
}
