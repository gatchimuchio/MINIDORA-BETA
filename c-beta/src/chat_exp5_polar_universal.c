/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp5_polar_private.h"

/* Quantifier-bound rule application beyond taxonomy: explicit universal
 * predicates (actions, abilities, properties and possession) are
 * instantiated only for textually grounded class members. */
#define U5_RULES 96u
#define U5_MEMBERS 48u
#define U5_CLASSES 48u
typedef struct {char cls[P5_KEY],to[P5_KEY],verb[80];size_t tail;P4Time tm;bool neg,include;EpSpan source;} U5Rule;
typedef struct {char actor[P5_KEY],cls[P5_KEY];EpRange name;int time;bool neg;EpSpan source;} U5Member;
typedef struct {char cls[P5_KEY];P5Proof proof;} U5Class;
static bool u5_class(const EpTokens*t,EpRange r,char out[P5_KEY]){
    if(!p5_key(t,r,out,false))return false;
    for(size_t j=r.a;j<r.z;j++)if(ep_neg(t->w[j].k)||ep_aux(t->w[j].k)||ep_adv(t->w[j].k)||EP_IS(t->w[j].k,"many","most","some","several","few","any","different","certain"))return false;
    return true;
}
static bool u5_quant(const char*s){return EP_IS(s,"all","every","each","no");}
static bool u5_marker(const EpTokens*t,size_t at,size_t end,char out[P5_KEY]){
    if(at>=end)return false;
    if(ep_eq(t,at,"a")||ep_eq(t,at,"an"))return at+1<end&&u5_class(t,(EpRange){at+1,end},out);
    if(lexical_nominal_plural(t->w[end-1].k)&&u5_class(t,(EpRange){at,end},out))return true;
    return false;
}
static bool u5_pred(const Knowledge*k,const EpTokens*t,size_t p,bool plural,bool universal,U5Rule*r){
    if(p>=t->n)return false;
    P4Time tm=p4_aux(t->w[p].k);unsigned forms=0;
    if(!tm.aspect||tm.aspect==P4_PERFECT){
        /* have/has/had can be lexical, not automatically perfect. */
        char lemma[80]={0};
        bool past=ep_lemma(k,t->w[p].k,LX_PAST,NULL,lemma);
        bool pres=ep_lemma(k,t->w[p].k,plural?LX_BASE:LX_THIRD,NULL,lemma);
        if(past==pres)return false;
        tm=(P4Time){past?1:2,P4_SIMPLE,false};
        forms=past?LX_PAST:plural?LX_BASE:LX_THIRD;
    }else if(tm.aspect==P4_SIMPLE){p++;forms=LX_BASE;}
    else if(tm.aspect==P4_COPULA||tm.aspect>=P4_MODAL_CAN){p++;forms=LX_BASE;}
    else return false;
    if(p<t->n&&ep_eq(t,p,"not")){if(r->neg)return false;r->neg=true;p++;}
    if(p>=t->n)return false;
    r->tm=tm;
    if(tm.aspect==P4_COPULA){
        strcpy(r->verb,"be");r->tail=p;
        if(u5_marker(t,p,t->n,r->to))r->include=true;
        return ep_np(t,(EpRange){p,t->n},false)||(ep_prep(t->w[p].k)&&p+1<t->n&&ep_np(t,(EpRange){p+1,t->n},false));
    }
    if(!ep_lemma(k,t->w[p].k,forms,NULL,r->verb)||!p4_action_safe(r->verb))return false;
    r->tail=p+1;
    /* Pronouns and scoped conditions require their own variable-binding
       mechanism. A universal rule's fixed complements remain literal. */
    for(size_t j=r->tail;j<t->n;j++)if(ep_pron(t->w[j].k)||ep_uncertain(t->w[j].k)||ep_report(t->w[j].k)||ep_aux(t->w[j].k))return false;
    (void)universal;return true;
}
static bool u5_rule(const Knowledge*k,const EpTokens*t,EpSpan s,U5Rule*r){
    if(t->n<3||!u5_quant(t->w[0].k)||!p5_clean(t))return false;
    bool all=ep_eq(t,0,"all"),each=EP_IS(t->w[0].k,"every","each");
    for(size_t p=2;p<t->n&&p<=11;p++){
        U5Rule x={0};bool plural=lexical_nominal_plural(t->w[p-1].k);
        if((all&&!plural)||(each&&plural))continue;
        if(!u5_class(t,(EpRange){1,p},x.cls))continue;
        x.neg=ep_eq(t,0,"no");x.source=s;
        if(!u5_pred(k,t,p,plural,true,&x))continue;
        *r=x;return true;
    }
    return false;
}
static bool u5_query_actor(const Knowledge*k,const EpTokens*q,const char*s){
    size_t a=1;if(ep_eq(q,a,"not"))a++;
    for(size_t j=a+1;j<q->n&&j<=a+10;j++){
        char key[P5_KEY];if(p5_key(q,(EpRange){a,j},key,true)&&!strcmp(s,key))return true;
    }
    (void)k;return false;
}
static bool u5_member(const Knowledge*k,const EpTokens*t,const EpTokens*q,EpSpan s,U5Member*m){
    if(t->n<4||u5_quant(t->w[0].k)||!p5_clean(t))return false;
    for(size_t j=1;j+2<t->n&&j<=10;j++){
        if(!ep_be(t->w[j].k))continue;
        U5Member x={0};
        if(!p5_key(t,(EpRange){0,j},x.actor,true)||!u5_query_actor(k,q,x.actor))continue;
        size_t p=j+1;x.neg=ep_eq(t,p,"not");if(x.neg)p++;
        if(p+1>=t->n||!EP_IS(t->w[p].k,"a","an"))continue;
        if(!u5_class(t,(EpRange){p+1,t->n},x.cls))continue;
        x.name=(EpRange){0,j};x.time=p4_aux(t->w[j].k).tense;x.source=s;*m=x;return true;
    }
    return false;
}
static bool u5_time(const U5Rule*r,int tm){return r->tm.aspect>=P4_MODAL_CAN?tm==2:r->tm.tense==tm;}
static bool u5_add_class(const Knowledge*k,U5Class*v,size_t*n,const char*cls,P5Proof proof){
    for(size_t j=0;j<*n;j++)if(p5_class_eq(k,v[j].cls,cls))return true;
    if(*n==U5_CLASSES)return false;
    snprintf(v[*n].cls,sizeof v[*n].cls,"%s",cls);v[*n].proof=proof;(*n)++;return true;
}
static bool u5_reachable(const Knowledge*k,const U5Member*m,const U5Rule*r,size_t rn,U5Class*v,size_t*n){
    P5Proof p={0};if(!p5_add(&p,m->source)||!u5_add_class(k,v,n,m->cls,p))return false;
    size_t pos=0;
    while(pos<*n){
        U5Class x=v[pos++];
        for(size_t j=0;j<rn;j++){
            if(!r[j].include||r[j].neg||!u5_time(r+j,m->time)||!p5_class_entails(k,x.cls,r[j].cls))continue;
            P5Proof proof=x.proof;if(!p5_add(&proof,r[j].source))return false;
            if(!u5_add_class(k,v,n,r[j].to,proof))return false;
        }
    }
    return true;
}
static bool u5_class_conflict(const Knowledge*k,const U5Member*m,const U5Member*members,size_t mn,const U5Rule*r,size_t rn,const U5Class*v,size_t n){
    for(size_t j=0;j<n;j++){
        for(size_t l=0;l<mn;l++)if(members[l].neg&&members[l].time==m->time&&!strcmp(members[l].actor,m->actor)&&
           p5_class_entails(k,v[j].cls,members[l].cls))return true;
        for(size_t l=0;l<rn;l++)if(r[l].include&&r[l].neg&&u5_time(r+l,m->time)&&p5_class_entails(k,v[j].cls,r[l].cls)){
            for(size_t h=0;h<n;h++)if(p5_class_entails(k,v[h].cls,r[l].to))return true;
        }
    }
    return false;
}
static const char*u5_modal(int m){
    static const char*const mod[]={"can","could","will","would","must","should","may","might"};
    return m>=P4_MODAL_CAN&&m<=P4_MODAL_MIGHT?mod[m-P4_MODAL_CAN]:NULL;
}
static bool u5_build(const Knowledge*k,const U5Member*m,const U5Rule*r,ChatBuf*b){
    EpTokens mt=ep_tokens(m->source),rt=ep_tokens(r->source);
    if(mt.bad||rt.bad||m->name.z>mt.n||r->tail>rt.n)return false;
    bool plural=lexical_nominal_plural(mt.w[m->name.z-1].k)&&!mt.w[m->name.z-1].name;
    if(!ep_range_add(b,&mt,m->name)||!cb_add(b," "))return false;
    if(r->tm.aspect==P4_COPULA){
        if(!cb_add(b,r->tm.tense==1?(plural?"were":"was"):(plural?"are":"is")))return false;
        if(r->neg&&!cb_add(b," not"))return false;
    }else if(r->tm.aspect>=P4_MODAL_CAN){
        const char*modal=u5_modal(r->tm.aspect);
        if(!modal||!cb_add(b,modal)||(r->neg&&!cb_add(b," not"))||!cb_add(b," ")||!cb_add(b,r->verb))return false;
    }else if(r->neg){
        if(!cb_add(b,r->tm.tense==1?"did not ":(plural?"do not ":"does not "))||!cb_add(b,r->verb))return false;
    }else{
        unsigned form=r->tm.tense==1?LX_PAST:plural?LX_BASE:LX_THIRD;char*word=NULL;
        if(!lexical_realize(k,r->verb,form,&word)||!word){free(word);return false;}
        bool ok=cb_add(b,word);free(word);if(!ok)return false;
    }
    if(r->tail<rt.n&&(!cb_add(b," ")||!ep_range_add(b,&rt,(EpRange){r->tail,rt.n})))return false;
    return cb_add(b,".");
}
bool reading_exp5_polar_universal(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!p4_input(k,body,q,out,polar))return true;*polar=false;
    EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});
    if(qt.n<3||!p4_aux(qt.w[0].k).aspect||!p5_clean(&qt))return true;
    U5Member members[U5_MEMBERS];U5Rule rules[U5_RULES];size_t mn=0,rn=0,count=0;const char*p=body;EpSpan s;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s))continue;
        EpTokens st=ep_tokens(s);U5Member m={0};U5Rule r={0};
        if(u5_rule(k,&st,s,&r)){if(rn==U5_RULES)return true;rules[rn++]=r;}
        else if(u5_member(k,&st,&qt,s,&m)){if(mn==U5_MEMBERS)return true;members[mn++]=m;}
    }
    if(!mn||!rn)return true;
    P5Result result={0};
    for(size_t x=0;x<mn;x++){
        U5Member*m=members+x;if(m->neg)continue;
        U5Class classes[U5_CLASSES];size_t cn=0;
        if(!u5_reachable(k,m,rules,rn,classes,&cn)||u5_class_conflict(k,m,members,mn,rules,rn,classes,cn))continue;
        for(size_t c=0;c<cn;c++)for(size_t j=0;j<rn;j++){
            U5Rule*r=rules+j;
            if(!u5_time(r,m->time)||!p5_class_entails(k,classes[c].cls,r->cls))continue;
            ChatBuf b={0};
            if(u5_build(k,m,r,&b)){
                int v=p5_vote(k,b.s,q,&result);
                P5Proof proof=classes[c].proof;if(p5_add(&proof,r->source))p5_note(&result,v,proof);
            }
            free(b.s);
        }
    }
    if((result.yes.n||result.no.n)&&!result.failed&&!result.conflict)p5_direct(k,body,q,&result);
    return p5_finish(&result,false,out,polar,"提示資料（全称述語・明示所属・型継承）","reading-exp5-polar-universal-v1");
}
