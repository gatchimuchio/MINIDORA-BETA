/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_polar_private.h"

/* Asserted accomplishment, attempt, capacity, permission, requirement
 * and intended result have separate truth coordinates. */
typedef enum {A2_NONE,A2_DONE,A2_ATTEMPT,A2_SUCCESS,A2_FAILURE,A2_ABLE,A2_PERMIT,A2_REQUIRE,A2_REFUSE,A2_INTEND} A2Mode;
typedef struct {EpRange actor,object;char verb[80];int time;A2Mode mode;bool neg;} A2Prop;
static int a2_time(const char*s){
    if(EP_IS(s,"did","was","were","could","had"))return 1;
    if(EP_IS(s,"do","does","is","am","are","can","may","must","has","have"))return 2;
    return 0;
}
static A2Mode a2_head(const Knowledge*k,const char*s,unsigned forms,bool*ing){
    *ing=false;
    static const struct{const char*v;A2Mode m;bool ing;} verbs[]={
      {"manage",A2_SUCCESS,false},{"succeed",A2_SUCCESS,true},{"fail",A2_FAILURE,false},
      {"try",A2_ATTEMPT,false},{"attempt",A2_ATTEMPT,false},{"refuse",A2_REFUSE,false},
      {"intend",A2_INTEND,false},{"plan",A2_INTEND,false}
    };
    for(size_t j=0;j<sizeof verbs/sizeof*verbs;j++)if(ep_lemma(k,s,forms,verbs[j].v,NULL)){*ing=verbs[j].ing;return verbs[j].m;}
    return A2_NONE;
}
static A2Mode a2_adj(const char*s,bool*negative,bool*ing){
    *ing=false;
    if(EP_IS(s,"able","capable","unable","incapable")){
        if(EP_IS(s,"unable","incapable"))*negative=!*negative;
        *ing=EP_IS(s,"capable","incapable");return A2_ABLE;
    }
    if(EP_IS(s,"allowed","permitted","authorized","authorised","forbidden","prohibited","barred")){
        if(EP_IS(s,"forbidden","prohibited","barred")){*negative=!*negative;*ing=true;}
        return A2_PERMIT;
    }
    if(EP_IS(s,"required","obliged","obligated"))return A2_REQUIRE;
    return A2_NONE;
}
static bool a2_complement(const Knowledge*k,const EpTokens*t,size_t v,unsigned forms,A2Prop*p){
    if(v>=t->n||!ep_lemma(k,t->w[v].k,forms,NULL,p->verb))return false;
    size_t a=v+1;
    if(a<t->n&&ep_neg(t->w[a].k))return false;
    while(a<t->n&&ep_adv(t->w[a].k))a++;
    for(size_t j=a;j<t->n;j++)if(ep_aux(t->w[j].k)||ep_conj(t->w[j].k)||ep_uncertain(t->w[j].k)||ep_report(t->w[j].k)||ep_neg(t->w[j].k)||EP_IS(t->w[j].k,"that","who","which","whom"))return false;
    p->object=(EpRange){a,t->n};return true;
}
static bool a2_wrapped(const Knowledge*k,const EpTokens*t,size_t v,unsigned forms,A2Prop*p,bool be){
    while(v<t->n&&ep_adv(t->w[v].k))v++;
    if(ep_eq(t,v,"not")||ep_eq(t,v,"never")){if(p->neg)return false;p->neg=true;v++;}
    if(v>=t->n)return false;
    bool ing=false;
    if(be)p->mode=a2_adj(t->w[v].k,&p->neg,&ing);
    else p->mode=a2_head(k,t->w[v].k,forms,&ing);
    if(!p->mode)return false;
    v++;
    if(ing&&p->mode==A2_PERMIT&&ep_eq(t,v,"to"))ing=false;
    if(ing){if(v>=t->n||!EP_IS(t->w[v].k,"of","in","from"))return false;}
    else if(!ep_eq(t,v,"to"))return false;
    return a2_complement(k,t,v+1,ing?LX_ING:LX_BASE,p);
}
static bool a2_question(const Knowledge*k,const EpTokens*t,size_t split,A2Prop*p){
    const char*aux=t->w[0].k;size_t a=1;
    if(ep_eq(t,a,"not")){p->neg=true;a++;}
    p->actor=(EpRange){a,split};if(split>=t->n||!ep_np(t,p->actor,false))return false;
    p->time=a2_time(aux);if(!p->time)return false;
    size_t v=split;if(ep_eq(t,v,"not")){if(p->neg)return false;p->neg=true;v++;}
    if(v>=t->n)return false;
    if(ep_be(aux))return a2_wrapped(k,t,v,0,p,true);
    if(EP_IS(aux,"can","could","may","must")){
        p->mode=EP_IS(aux,"can","could")?A2_ABLE:ep_eq(t,0,"may")?A2_PERMIT:A2_REQUIRE;
        /* Must not denotes prohibition, not a negated obligation. */
        if(p->mode==A2_REQUIRE&&p->neg)return false;
        return a2_complement(k,t,v,LX_BASE,p);
    }
    bool perfect=EP_IS(aux,"has","have","had");
    if(perfect)p->time=ep_eq(t,0,"had")?4:3;
    A2Prop w=*p;
    if(a2_wrapped(k,t,v,perfect?LX_PART:LX_BASE,&w,false)){*p=w;return true;}
    p->mode=A2_DONE;return a2_complement(k,t,v,perfect?LX_PART:LX_BASE,p);
}
static bool a2_source(const Knowledge*k,const EpTokens*t,size_t split,const A2Prop*q,A2Prop*p){
    p->actor=(EpRange){0,split};if(!ep_np(t,p->actor,false)||split>=t->n)return false;
    const char*head=t->w[split].k;size_t v=split;
    if(ep_aux(head)){
        p->time=a2_time(head);if(!p->time)return false;
        v++;if(ep_eq(t,v,"not")||ep_eq(t,v,"never")){p->neg=true;v++;}
        if(v>=t->n)return false;
        if(ep_be(head))return a2_wrapped(k,t,v,0,p,true);
        if(EP_IS(head,"can","could","may","must")){
            p->mode=EP_IS(head,"can","could")?A2_ABLE:EP_IS(head,"may")?A2_PERMIT:A2_REQUIRE;
            if(p->mode==A2_REQUIRE&&p->neg)return false;
            return a2_complement(k,t,v,LX_BASE,p);
        }
        if(EP_IS(head,"has","have","had")){
            if(ep_eq(t,v,"to")){
                p->mode=A2_REQUIRE;return a2_complement(k,t,v+1,LX_BASE,p);
            }
            p->time=EP_IS(head,"had")?4:3;
            if(ep_eq(t,v,"been"))return a2_wrapped(k,t,v+1,0,p,true);
            return a2_wrapped(k,t,v,LX_PART,p,false);
        }
        if(ep_do(head))return a2_wrapped(k,t,v,LX_BASE,p,false);
        return false;
    }
    if(q->time>2)return false;
    p->time=q->time;
    return a2_wrapped(k,t,v,p->time==1?LX_PAST:LX_THIRD|LX_BASE,p,false);
}
static bool a2_tail(const EpTokens*q,EpRange a,const EpTokens*s,EpRange b){
    if(a.a==a.z||b.a==b.z)return a.a==a.z&&b.a==b.z;
    return ep_same(q,a,s,b,true);
}
static int a2_match(const EpTokens*q,const A2Prop*a,const EpTokens*s,const A2Prop*b){
    if(a->time!=b->time||strcmp(a->verb,b->verb)||!ep_same(q,a->actor,s,b->actor,false)||!a2_tail(q,a->object,s,b->object))return 0;
    int v=0;
    if(a->mode==b->mode)v=b->neg?-1:1;
    else if(a->mode==A2_DONE){
        if(b->mode==A2_SUCCESS)v=b->neg?-1:1;
        if(b->mode==A2_FAILURE&&!b->neg)v=-1;
    }else if(a->mode==A2_SUCCESS&&b->mode==A2_FAILURE&&!b->neg)v=-1;
    else if(a->mode==A2_FAILURE&&b->mode==A2_SUCCESS&&!b->neg)v=-1;
    else if(a->mode==A2_ABLE&&b->mode==A2_SUCCESS&&!b->neg&&a->time==1)v=1;

    return a->neg?-v:v;
}
bool reading_exp2_polar_actuality(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!q||!out||!polar||out->n||strlen(body)>65536||strlen(q)>4096)return true;
    *polar=false;EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});
    if(qt.bad||qt.n<3||!ep_aux(qt.w[0].k))return true;
    for(size_t j=0;j<qt.n;j++)if(ep_conj(qt.w[j].k)||ep_uncertain(qt.w[j].k))return true;
    A2Prop requests[10];size_t n=0;
    for(size_t j=2;j<qt.n&&j<=10;j++){A2Prop f={0};if(a2_question(k,&qt,j,&f))requests[n++]=f;}
    if(!n)return true;
    const char*p=body;EpSpan s;EpPick pick={0};size_t count=0;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s))continue;
        EpTokens t=ep_tokens(s);bool bad=t.bad;
        for(size_t j=0;j<t.n;j++)if(ep_conj(t.w[j].k)||ep_uncertain(t.w[j].k)||t.w[j].comma){bad=true;break;}
        if(bad)continue;
        for(size_t j=1;j<t.n&&j<=10;j++)for(size_t r=0;r<n;r++){
            A2Prop f={0};if(a2_source(k,&t,j,requests+r,&f))ep_pick(&pick,a2_match(&qt,requests+r,&t,&f),s,(EpSpan){0});
        }
    }
    /* Independently asserted opposing literal defeats an inferred
       outcome. Only the directly asserted outcome uses this check. */
    if(pick.truth&&!pick.conflict&&!pick.failed){
        const char*z=body;EpSpan u;size_t n2=0;
        while(ep_sentence(&z,&u)&&++n2<=1024){
            if(!ep_clean(u))continue;
            char*raw=chat_slice(u.a,(size_t)(u.z-u.a));if(!raw){pick.failed=true;break;}
            int v=ep_validate(k,raw,q,&pick.failed);free(raw);
            if(v&&v!=pick.truth){pick.conflict=true;break;}
        }
    }
    return ep_finish(&pick,out,polar,"提示資料（実現・試行・可能・許可の区別）","reading-exp2-polar-actuality-v1");
}
