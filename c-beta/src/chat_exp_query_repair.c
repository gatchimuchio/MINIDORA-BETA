/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_repair.h"
/* 等価な質問表現を完全な原文に再照合する。 */
size_t reading_request_projections(const Knowledge*,const char*,char**,size_t);
bool reading_registry_expanded_raw(const Knowledge*,const char*,const char*,Evidence*,bool*,bool*);
#define ER_ALTS 12u
static void eqr_add(char**a,size_t*n,char*s,const char*orig){
    if(!s)return;
    if(!*s||chat_equal(s,orig)||*n>=ER_ALTS){free(s);return;}
    for(size_t j=0;j<*n;j++)if(chat_equal(s,a[j])){free(s);return;}
    a[(*n)++]=s;
}
static char*eqr_wrap(const char*q){
    const char*s=er_skip(q);size_t n=strlen(s);
    static const char*const pref[]={"according to the passage,","according to the text,","according to the article,","according to the story,","based on the passage,","based on the text,","in the passage,","in the text,","in the story,","in the article,","and ",NULL};
    bool changed=false;
    for(size_t j=0;pref[j];j++)if(er_prefix(s,pref[j])){s=er_skip(s+strlen(pref[j]));changed=true;break;}
    n=strlen(s);while(n&&(isspace((unsigned char)s[n-1])||s[n-1]=='?'))n--;
    static const char*const suffix[]={" in the passage"," in the text"," in the article"," in the story"," according to the passage"," according to the text"," according to the article"," according to the story",NULL};
    for(size_t j=0;suffix[j];j++){size_t len=strlen(suffix[j]);if(n>len&&er_prefix(s+n-len,suffix[j])){n-=len;changed=true;break;}}
    if(!changed)return NULL;
    ChatBuf b={0};cb_addn(&b,s,n);cb_add(&b,"?");return cb_take(&b);
}
bool reading_exp_query_repair(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    (void)i;if(!k||!body||!q||!out||!p||out->n||strlen(body)>65536||strlen(q)>1024)return true;
    if(chat_ascii_word_match(q,"paragraph")||chat_ascii_word_match(q,"section")||chat_ascii_word_match(q,"chapter")||chat_ascii_word_match(q,"sentence"))return true;
    char*a[ER_ALTS]={0};size_t n=0;eqr_add(a,&n,eqr_wrap(q),q);
    char*t[ER_ALTS]={0};size_t m=reading_query_projections(k,q,t,ER_ALTS);
    for(size_t j=0;j<m;j++)eqr_add(a,&n,t[j],q);
    m=reading_request_projections(k,q,t,ER_ALTS);
    for(size_t j=0;j<m;j++)eqr_add(a,&n,t[j],q);
    ErPick r={0};bool ok=true;
    for(size_t j=0;j<n&&ok&&!r.conflict;j++){
        if(!er_explicit(a[j]))continue;
        Evidence e={0};bool polar=false,conflict=false;
        ok=reading_registry_raw_status(k,body,a[j],&e,&polar,&conflict);
        if(ok&&!conflict&&!e.n)ok=reading_registry_expanded_raw(k,body,a[j],&e,&polar,&conflict);
        if(conflict)r.conflict=true;
        if(ok&&!r.conflict)er_offer(&r,body,&e,polar);
        evidence_free(&e);
    }
    for(size_t j=0;j<n;j++)free(a[j]);
    *p=false;return er_finish(&r,out,p,ok);
}
