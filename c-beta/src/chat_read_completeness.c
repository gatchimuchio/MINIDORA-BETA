/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 観測器の解析不足と原文そのものの取得不足を区別。
 * 不完全な既存索引から推論せず、明示質問を完全な原文へ
 * 再照合させる。採否は既存HDSのみが実施する。 */
bool reading_registry_raw(const Knowledge*,const char*,const char*,Evidence*,bool*);
static bool rc_prefix(const char*s,const char*p){
    while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;
}
static bool rc_explicit(const char*q){
    while(isspace((unsigned char)*q))q++;
    static const char*const head[]={"what ","who ","whom ","whose ","where ","when ","why ","which ","how ","did ","does ","do ","is ","are ","was ","were ","has ","have ","had ","can ","could ","would ","will ","should ","for how ","in what ","on what ","at what ",NULL};
    bool explicit=false;for(size_t j=0;head[j];j++)if(rc_prefix(q,head[j])){explicit=true;break;}
    if(!explicit||rc_prefix(q,"what about ")||rc_prefix(q,"how about "))return false;
    static const char*const reference[]={"he","she","him","her","they","them","his","their","it","its","these","those","this","there","here","else",NULL};
    for(size_t j=0;reference[j];j++)if(chat_ascii_word_match(q,reference[j]))return false;
    return true;
}
static bool rc_span(const char*body,const char*a,const char*z){
    while(a<z&&isspace((unsigned char)*a))a++;
    while(z>a&&isspace((unsigned char)z[-1]))z--;
    if(a==z)return true;
    char*token=chat_slice(a,(size_t)(z-a));
    if(!token)return false;
    bool found=strstr(body,token)!=NULL;
    free(token);return found;
}
bool reading_raw_proof_valid(const char*body,const Evidence*e){
    if(!body||!e||!e->n)return false;
    for(size_t j=0;j<e->n;j++){
        const char*d=e->e[j].document;if(!d||!*d)return false;
        if(strstr(body,d))continue;
        const char*p=d;size_t found=0;
        while(*p){
            const char*z=strchr(p,'\n');if(!z)z=p+strlen(p);
            if(!rc_span(body,p,z))return false;
            if(z>p)found++;
            p=*z?z+1:z;
        }
        if(!found)return false;
    }
    return true;
}
bool reading_raw_completion(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*p,bool context_only){
    if(!k||!body||!i||!q||!out||!p||out->n||!i->limited||i->hard_limited||
        context_only||strlen(body)>65536||!rc_explicit(q))return true;
    *p=false;
    /* A partial index cannot establish new truth, but observations it did
       establish must not be ignored when they contradict a raw candidate. */
    ReadIndex observed=*i;EventGraph no_events={0};Evidence prior={0};ReadResult status={0};
    bool ok=reading_index_query(k,&observed,&no_events,q,&prior,&status);
    bool conflict=status.conflict;
    if(status.polar)for(size_t j=1;j<prior.n;j++)if(!chat_equal(prior.e[0].value,prior.e[j].value))conflict=true;
    if(ok&&!conflict){
        ok=reading_registry_raw(k,body,q,out,p);
        if(ok&&*p&&status.polar&&out->n)
            for(size_t j=0;j<prior.n;j++)if(!chat_equal(prior.e[j].value,out->e[0].value))conflict=true;
    }
    if(conflict){evidence_free(out);*p=false;}
    evidence_free(&prior);reading_result_free(&status);return ok;
}
