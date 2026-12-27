/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* A complete document and an accepted source proof can support a
 * follow-up without trusting a partially parsed observation index. */
bool reading_registry_raw(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool reading_raw_proof_valid(const char*,const Evidence*);
bool reading_next_discourse_followup(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static bool pc_proof(const char*body,const char*s){
    if(!s||!*s)return false;
    if(strstr(body,s))return true;
    size_t n=0;
    while(*s){
        const char*z=strchr(s,'\n');if(!z)z=s+strlen(s);
        char*t=chat_slice(s,(size_t)(z-s));if(!t)return false;
        bool found=*t&&strstr(body,t);free(t);if(!found)return false;
        n++;s=*z?z+1:z;
    }
    return n>0;
}
static bool pc_has_ref(const char*q){
    static const char*const ref[]={"he","she","him","her","they","them","his","their","it","its","these","those","this","that","there","here","else",NULL};
    for(size_t j=0;ref[j];j++)if(chat_ascii_word_match(q,ref[j]))return true;
    return false;
}
static bool pc_explicit(const char*q){
    while(isspace((unsigned char)*q))q++;
    static const char*const head[]={"what ","who ","whom ","whose ","where ","when ","why ","which ","how ","did ","does ","do ","is ","are ","was ","were ","has ","have ","had ","can ","could ","would ","will ","should ",NULL};
    if(pc_has_ref(q))return false;
    for(size_t j=0;head[j];j++){
        size_t l=strlen(head[j]),x=0;
        while(x<l&&q[x]&&tolower((unsigned char)q[x])==head[j][x])x++;
        if(x==l)return true;
    }
    return false;
}
static bool pc_prior(const ReadIndex*i,const char*body,ReadIndex*shadow){
    if(!i->accepted.complete||!i->recent_question||!pc_explicit(i->recent_question))return false;
    *shadow=(ReadIndex){0};shadow->accepted.complete=true;shadow->recent_question=i->recent_question;
    for(size_t j=0;j<i->accepted.n;j++){
        const ResultItem*r=i->accepted.items+j;
        if(r->kind!=RESULT_SOURCE_ANSWER||!r->supplied||!r->subject||!chat_equal(r->subject,i->recent_question))continue;
        if(!r->value||!*r->value||!pc_proof(body,r->document))return false;
        if(shadow->recent_answer&&!chat_equal(shadow->recent_answer,r->value))return false;
        shadow->recent_answer=r->value;
        shadow->accepted.items[shadow->accepted.n++]=*r;
    }
    return shadow->recent_answer&&shadow->accepted.n&&(!i->recent_answer||chat_equal(i->recent_answer,shadow->recent_answer));
}
static bool pc_agree(const Evidence*a,const Evidence*b){
    if(!a->n||!b->n)return false;
    for(size_t j=1;j<a->n;j++)if(!chat_equal(a->e[0].value,a->e[j].value))return false;
    for(size_t j=0;j<b->n;j++)if(!chat_equal(a->e[0].value,b->e[j].value))return false;
    return true;
}
bool reading_next_partial_context(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!k||!body||!i||!q||!out||!p||out->n||!i->limited||i->hard_limited||strlen(body)>65536||strlen(q)>1024)return true;
    *p=false;
    /* An explicit independent question belongs to the raw direct
       providers, never to the previous subject. */
    if(pc_explicit(q))return true;
    ReadIndex shadow;
    if(!pc_prior(i,body,&shadow))return true;
    if(!reading_next_discourse_followup(k,body,&shadow,q,out,p))return false;
    if(out->n){
        if(!reading_raw_proof_valid(body,out)){evidence_free(out);*p=false;}
        return true;
    }
    char*alts[12]={0};size_t n=reading_context_alternatives(k,body,&shadow,q,alts,12);
    Evidence pick={0};bool pp=false,conflict=false,ok=true;size_t resolved=0,explicit=0;
    for(size_t j=0;j<n&&ok&&!conflict;j++){
        if(!pc_explicit(alts[j]))continue;
        explicit++;
        Evidence e={0};bool polar=false;
        ok=reading_registry_raw(k,body,alts[j],&e,&polar);
        if(ok&&e.n&&reading_raw_proof_valid(body,&e)){
            resolved++;
            if(!pick.n){pick=e;e=(Evidence){0};pp=polar;}
            else if(pp!=polar||!pc_agree(&pick,&e))conflict=true;
        }
        evidence_free(&e);
    }
    for(size_t j=0;j<n;j++)free(alts[j]);
    /* Failure of a competing interpretation is not proof of its wrong
       identity. All complete candidate coordinates must agree. */
    if(ok&&!conflict&&pick.n&&explicit==resolved){*out=pick;*p=pp;return true;}
    evidence_free(&pick);return ok;
}

bool reading_scope_continuation(const Knowledge*,const char*,const ReadIndex*,const char*);
bool reading_next_partial_scope(const Knowledge*k,const char*body,const ReadIndex*i,const char*q){
    if(!k||!body||!i||!q||!i->limited||i->hard_limited||strlen(body)>65536)return false;
    ReadIndex shadow;
    return pc_prior(i,body,&shadow)&&reading_scope_continuation(k,body,&shadow,q);
}
