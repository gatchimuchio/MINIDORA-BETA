/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_context_private.h"

/* Consecutive adopted, syntactically parallel questions introduce an
   ordered dialogue set. Its ordinal coordinates are independent of the
   order in which entities happen to occur in the supplied document. */
typedef struct {ECEntity actor;const char*question,*proof;} ECHItem;
static bool ech_parallel(const Knowledge*k,const char*b,const char*x,ECEntity target,const char*y,ECEntity candidate){
    (void)k;(void)b;
    NDWord a[EC_LIMIT],c[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(x)),a,EC_LIMIT),m=nd_words(nd_question(nd_text(y)),c,EC_LIMIT);
    size_t p=0,q=0;
    while(p<n&&q<m){
        if(a[p].s.a==target.text.a&&c[q].s.a==candidate.text.a){
            while(p<n&&a[p].s.z<=target.text.z)p++;
            while(q<m&&c[q].s.z<=candidate.text.z)q++;
        }else if(strcmp(a[p++].key,c[q++].key))return false;
    }
    return p==n&&q==m;
}
static bool ech_history(const Knowledge*k,const char*b,const ReadIndex*i,ECHItem*v,size_t*n){
    if(!i->accepted.complete||!i->recent_question)return false;
    ECEntity recent=ec_question_actor(k,b,i->recent_question);
    if(!recent.valid)return false;
    bool began=false;
    for(size_t j=i->accepted.n;j>0;j--){
        const ResultItem*r=i->accepted.items+j-1;
        if(r->kind!=RESULT_SOURCE_ANSWER||!r->supplied||!r->subject||!r->document||!ec2_same_proof(b,r->document))return false;
        if(!began){if(!chat_equal(r->subject,i->recent_question))return false;began=true;}
        ECEntity e=ec_question_actor(k,b,r->subject);
        if(!e.valid||!ec_literal(nd_text(r->document),e.text)||!ech_parallel(k,b,i->recent_question,recent,r->subject,e))break;
        bool seen=false;for(size_t l=0;l<*n;l++)if(ec_exact(v[l].actor.text,e.text)){seen=true;break;}
        if(seen)continue;
        if(*n>=8)return false;
        v[(*n)++]=(ECHItem){e,r->subject,r->document};
    }
    return *n>=2;
}
bool reading_exp3_context_history(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!ec_valid(k,b,i,q,out,p))return true;
    *p=false;NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT),a=0;
    if(n&&ND_IS(w[0].key,"and","also","but"))a++;
    if(a>=n||(!ec_wh(w[a].key)&&!ec_aux(w[a].key)))return true;
    size_t ref=n,z=0;const char*ordinal=NULL;
    for(size_t j=a+1;j+2<n;j++)if(!strcmp(w[j].key,"the")&&ND_IS(w[j+1].key,"first","second","third","previous","earlier","last")&&
       ND_IS(w[j+2].key,"one","person","item","object","animal","subject")){
        if(ref!=n)return true;
        ref=j;z=j+3;ordinal=w[j+1].key;
    }
    if(ref==n)return true;
    ECHItem hist[8]={0};size_t hn=0;if(!ech_history(k,b,i,hist,&hn))return true;
    size_t pick=0;
    if(!strcmp(ordinal,"first"))pick=hn-1;
    else if(!strcmp(ordinal,"second"))pick=hn-2;
    else if(!strcmp(ordinal,"third")){if(hn<3)return true;pick=hn-3;}
    else if(ND_IS(ordinal,"previous","earlier"))pick=1;
    ECEntity e=hist[pick].actor;
    if(!strcmp(w[z-1].key,"person")&&e.type==EC_INANIMATE)return true;
    if(ND_IS(w[z-1].key,"item","object")&&e.type==EC_HUMAN)return true;
    ChatBuf expanded={0},proof={0};
    bool ok=cb_addn(&expanded,w[a].s.a,(size_t)(w[ref].s.a-w[a].s.a))&&ec_add_name(&expanded,e.text)&&cb_add(&expanded,w[z-1].s.z);
    for(size_t j=0;j<hn&&ok;j++)if(!proof.s||!strstr(proof.s,hist[j].proof))ok=ec_proof_append(&proof,nd_text(hist[j].proof));
    if(ok&&proof.n<=EC_PROOF_LIMIT)ok=ec_take_read(k,b,expanded.s,nd_text(proof.s),out,p);
    free(expanded.s);free(proof.s);return ok;
}
