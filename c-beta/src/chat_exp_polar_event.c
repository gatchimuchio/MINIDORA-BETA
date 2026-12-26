/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_polar_private.h"

/* Role-level active/passive coordinate transformation, including the actor-
 * omitted passive query. A negative active assertion cannot prove an
 * unconstrained passive negation. */
typedef struct{
    EpRange actor,patient,recipient;
    char lemma[80];
    int tense,aspect;
    bool negative,passive,valid;
} EpeFrame;
enum {EPE_SIMPLE=1,EPE_PERFECT,EPE_PROGRESS};
static int epe_time(const char*s){
    if(EP_IS(s,"did","was","were","had"))return 1;
    if(EP_IS(s,"do","does","is","are","am","have","has"))return 2;
    return 0;
}
static size_t epe_skip(const EpTokens*t,size_t i,bool*negative){
    while(i<t->n&&(ep_adv(t->w[i].k)||EP_IS(t->w[i].k,"not","never"))){
        if(EP_IS(t->w[i].k,"not","never")){if(*negative)return t->n;*negative=true;}i++;
    }return i;
}
static bool epe_ditransitive(const char*s){return EP_IS(s,"give","send","mail","ship","lend","offer","hand","pass","award","show","teach","tell","write","sell","deliver","bring","pay","return","assign","grant");}
/* Finite action and object spans. Query and source object must agree on
 * lexical roles, not merely word proximity. */
static bool epe_objects(const EpTokens*t,size_t a,size_t z,EpeFrame*f){
    if(a>=z)return false;
    size_t to=z,by=z;
    for(size_t j=a;j<z;j++){
        if(ep_eq(t,j,"by")){by=j;break;}
        if(ep_eq(t,j,"to")&&to==z)to=j;
    }
    if(f->passive){
        if(by<z){
            f->actor=(EpRange){by+1,z};
            if(!ep_np(t,f->actor,false))return false;
            z=by;
        }
        if(a<z){
            if(a!=to||!epe_ditransitive(f->lemma))return false;
            f->recipient=(EpRange){a+1,z};
            if(!ep_np(t,f->recipient,false))return false;
        }
    }else{
        if(by<z)return false;
        if(to<z&&epe_ditransitive(f->lemma)){
            f->recipient=(EpRange){to+1,z};
            if(!ep_np(t,f->recipient,false))return false;
            z=to;
        }
        f->patient=(EpRange){a,z};
        if(!ep_np(t,f->patient,false))return false;
    }return true;
}
static bool epe_pred(const Knowledge*k,const EpTokens*t,size_t a,size_t z,EpeFrame*f,const char*expected,bool query,const char*first){
    bool neg=f->negative;bool pass=false;
    size_t j=epe_skip(t,a,&neg);if(j>=z)return false;
    unsigned forms=0;
    if(EP_IS(first,"have","has","had")){
        f->aspect=EPE_PERFECT;
        if(ep_eq(t,j,"been")){
            pass=true;j=epe_skip(t,j+1,&neg);forms=LX_PART;
        }else forms=LX_PART;
    }else if(ep_be(first)){
        f->aspect=EPE_SIMPLE;pass=true;
        if(ep_eq(t,j,"being")){f->aspect=EPE_PROGRESS;j=epe_skip(t,j+1,&neg);}
        else if(j<z&&ep_lemma(k,t->w[j].k,LX_ING,expected,NULL)){pass=false;f->aspect=EPE_PROGRESS;forms=LX_ING;}
        if(pass)forms=LX_PART;
    }else if(ep_do(first)){forms=LX_BASE;f->aspect=EPE_SIMPLE;}
    else{forms=f->tense==1?LX_PAST:(LX_THIRD|LX_BASE);f->aspect=EPE_SIMPLE;}
    if(j>=z||!ep_lemma(k,t->w[j].k,forms,expected,f->lemma))return false;
    f->negative=neg;f->passive=pass;
    j++;while(j<z&&ep_adv(t->w[j].k))j++;
    while(z>j&&ep_adv(t->w[z-1].k))z--;
    /* When inversion supplies a passive patient, no expressed by-agent
       is a complete and meaningful (existential actor) question. */
    if(f->passive&&j==z)return true;
    if(!f->passive&&j>=z)return false;
    (void)query;
    return epe_objects(t,j,z,f);
}
static bool epe_query(const Knowledge*k,const EpTokens*t,size_t split,EpeFrame*f){
    const char*first=t->w[0].k;
    f->tense=epe_time(first);if(!f->tense)return false;
    size_t begin=1;if(ep_eq(t,begin,"not")){f->negative=true;begin++;}
    EpRange subj={begin,split};
    if(!ep_np(t,subj,false)||split>=t->n)return false;
    if(!epe_pred(k,t,split,t->n,f,NULL,true,first))return false;
    if(f->passive)f->patient=subj;else f->actor=subj;
    f->valid=true;return true;
}
static bool epe_source(const Knowledge*k,const EpTokens*t,size_t split,const EpeFrame*q,EpeFrame*f){
    EpRange subj={0,split};if(!ep_np(t,subj,false)||split>=t->n)return false;
    const char*first=t->w[split].k;size_t a=split;
    if(ep_aux(first)){
        f->tense=epe_time(first);if(f->tense!=q->tense)return false;
        a++;
    }else{f->tense=q->tense;first="";}
    if(!epe_pred(k,t,a,t->n,f,q->lemma,false,first))return false;
    if(f->passive)f->patient=subj;else f->actor=subj;
    f->valid=true;return true;
}
static bool epe_has(EpRange r){return r.a<r.z;}
static int epe_match(const EpTokens*q,const EpeFrame*a,const EpTokens*s,const EpeFrame*b){
    /* This provider is for changes in voice, not same-voice lexical guesses. */
    if(a->passive==b->passive||a->aspect!=b->aspect||a->tense!=b->tense)return 0;
    if(!ep_same(q,a->patient,s,b->patient,true))return 0;
    if(epe_has(a->actor)&&(!epe_has(b->actor)||!ep_same(q,a->actor,s,b->actor,false)))return 0;
    if(epe_has(a->recipient)&&(!epe_has(b->recipient)||!ep_same(q,a->recipient,s,b->recipient,false)))return 0;
    if(b->negative&&((!epe_has(a->actor)&&epe_has(b->actor))||(!epe_has(a->recipient)&&epe_has(b->recipient))))return 0;
    return a->negative==b->negative?1:-1;
}
bool reading_exp_polar_event(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!q||!out||!polar||out->n||strlen(body)>65536||strlen(q)>4096)return true;
    *polar=false;EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});
    if(qt.n<3||qt.bad||!epe_time(qt.w[0].k)||!ep_safe_words(&qt,(EpRange){1,qt.n},false))return true;
    for(size_t j=1;j<qt.n;j++)if(ep_conj(qt.w[j].k)||qt.w[j].comma)return true;
    EpeFrame requests[10];size_t nreq=0;
    for(size_t j=2;j<qt.n&&j<=10;j++){
        EpeFrame f={0};if(epe_query(k,&qt,j,&f))requests[nreq++]=f;
    }if(!nreq)return true;
    EpPick pick={0};const char*p=body;EpSpan s;size_t count=0;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s))continue;
        EpTokens t=ep_tokens(s);
        if(t.n<2||!ep_safe_words(&t,(EpRange){0,t.n},false))continue;
        bool bad=false;for(size_t j=0;j<t.n;j++)if(ep_conj(t.w[j].k)||t.w[j].comma){bad=true;break;}if(bad)continue;
        for(size_t r=0;r<nreq;r++)for(size_t j=1;j<t.n&&j<=10;j++){
            EpeFrame f={0};if(epe_source(k,&t,j,requests+r,&f))ep_pick(&pick,epe_match(&qt,requests+r,&t,&f),s,(EpSpan){0});
        }
    }
    return ep_finish(&pick,out,polar,"提示資料（態・作用角色の対応）","reading-exp-polar-event-v1");
}
