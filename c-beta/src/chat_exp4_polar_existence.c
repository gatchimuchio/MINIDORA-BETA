/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_polar_private.h"

/* Existential, containment and location coordinates are related through
 * type-preserving projections. Existence does not entail ownership or
 * identity with an arbitrarily chosen member of a class. */
typedef struct {P4Time time;EpRange thing,host;const char*relation;bool definite,existential,neg;int number;} X4;
static int x4_num(const char*s){
    const char*const nums[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty"};
    for(size_t j=0;j<sizeof nums/sizeof*nums;j++)if(!strcmp(s,nums[j]))return(int)j;
    if(!*s)return -1;
    int n=0;
    for(const char*p=s;*p;p++){if(!isdigit((unsigned char)*p))return -1;n=10*n+(*p-'0');if(n>100000)return -1;}
    return n;
}
static bool x4_role(const char*s){return EP_IS(s,"in","inside","within","on","at","under","beneath","above","near","by","beside","behind","outside","around","between");}
static const char*x4_norm(const char*s){
    if(EP_IS(s,"in","inside","within"))return "in";
    if(EP_IS(s,"under","beneath"))return "under";
    if(EP_IS(s,"near","beside"))return s; /* proximity != adjacency */
    return s;
}
static bool x4_np(const EpTokens*t,EpRange r){
    if(!ep_np(t,r,false))return false;
    for(size_t j=r.a;j<r.z;j++)if(p4_block(t->w[j].k)||ep_report(t->w[j].k)||x4_num(t->w[j].k)>=0)return false;
    return true;
}
static bool x4_thing(const EpTokens*t,size_t a,size_t z,X4*f){
    if(a>=z)return false;
    f->number=-1;
    if(ep_eq(t,a,"no")||ep_eq(t,a,"zero")){if(f->neg)return false;f->neg=true;f->number=0;a++;}
    else if(EP_IS(t->w[a].k,"a","an","any","some")){a++;f->existential=true;}
    else if(ep_eq(t,a,"the")){f->definite=true;a++;}
    else{int n=x4_num(t->w[a].k);if(n>=0){f->number=n;a++;if(n==0)f->neg=true;}}
    if(a>=z||!x4_np(t,(EpRange){a,z}))return false;
    if(t->w[a].name&&!f->existential&&f->number<0)f->definite=true;
    f->thing=(EpRange){a,z};return true;
}
static bool x4_spatial(const EpTokens*t,size_t a,X4*f){
    size_t p=a;
    while(p<t->n&&!x4_role(t->w[p].k))p++;
    if(!x4_thing(t,a,p,f))return false;
    if(p==t->n){f->relation="";return true;}
    f->relation=x4_norm(t->w[p].k);f->host=(EpRange){p+1,t->n};
    return x4_np(t,f->host);
}
static bool x4_container(const Knowledge*k,const EpTokens*t,size_t a,size_t j,bool query,X4*f){
    if(j>=t->n||!x4_np(t,(EpRange){a,j}))return false;
    P4Time tm=query?p4_aux(t->w[0].k):(P4Time){0};
    size_t p=j;
    if(!query&&ep_do(t->w[p].k)){tm=p4_aux(t->w[p].k);p++;}
    bool neg=false;
    if(ep_eq(t,p,"not")||ep_eq(t,p,"never")){neg=true;p++;}
    if(p>=t->n)return false;
    /* "contain" is a spatial inclusion predicate; mere ownership/has,
       membership include and a part-of relation are not substituted. */
    unsigned form=query||tm.aspect?LX_BASE:LX_PAST|LX_THIRD|LX_BASE;
    if(!ep_lemma(k,t->w[p].k,form,"contain",NULL))return false;
    if(!tm.aspect){
        bool past=ep_lemma(k,t->w[p].k,LX_PAST,"contain",NULL);
        bool present=ep_lemma(k,t->w[p].k,LX_THIRD|LX_BASE,"contain",NULL);
        if(past==present)return false;
        tm=(P4Time){past?1:2,P4_SIMPLE,false};
    }
    if(tm.aspect!=P4_SIMPLE)return false;
    f->time=tm;f->time.aspect=P4_COPULA;f->neg=neg;
    f->relation="in";f->host=(EpRange){a,j};f->existential=true;
    return x4_thing(t,p+1,t->n,f);
}
static bool x4_parse(const Knowledge*k,const EpTokens*t,bool q,X4*all,size_t*count){
    *count=0;if(t->n<3||!p4_words_safe(t,0,t->n))return false;
    size_t a=q?1:0;
    P4Time tm={0};
    if(q)tm=p4_aux(t->w[0].k);
    bool initial_neg=false;if(q&&ep_eq(t,a,"not")){initial_neg=true;a++;}
    if(ep_eq(t,a,"there")){
        size_t p=a+1;
        if(!q){if(p>=t->n||!ep_be(t->w[p].k))return false;tm=p4_aux(t->w[p].k);p++;}
        if(tm.aspect!=P4_COPULA)return false;
        if(p<t->n&&ep_eq(t,p,"not")){if(initial_neg)return false;initial_neg=true;p++;}
        X4 f={0};f.time=tm;f.neg=initial_neg;f.existential=true;
        if(x4_spatial(t,p,&f)){all[(*count)++]=f;return true;}
        return false;
    }
    for(size_t j=a+1;j<t->n&&j<=a+10;j++){
        X4 f={0};
        if((!q||tm.aspect==P4_SIMPLE)&&x4_container(k,t,a,j,q,&f)){if(initial_neg)f.neg=!f.neg;all[(*count)++]=f;continue;}
        size_t p=j;P4Time ct=tm;
        if(!q){if(!ep_be(t->w[p].k))continue;ct=p4_aux(t->w[p].k);p++;}
        if(ct.aspect!=P4_COPULA)continue;
        f.time=ct;f.neg=initial_neg;
        if(p<t->n&&ep_eq(t,p,"not")){if(f.neg)continue;f.neg=true;p++;}
        if(p>=t->n||!x4_role(t->w[p].k))continue;
        if(!x4_thing(t,a,j,&f))continue;
        f.host=(EpRange){p+1,t->n};if(!x4_np(t,f.host))continue;
        f.relation=x4_norm(t->w[p].k);all[(*count)++]=f;
    }
    return *count>0;
}
static bool x4_nominal(const Knowledge*k,const EpTokens*q,const X4*a,const EpTokens*s,const X4*b){
    if(a->definite){
        if(!b->definite)return false;
        return p4_range_same(k,q,a->thing,s,b->thing,0);
    }
    if(p4_range_same(k,q,a->thing,s,b->thing,LEX_NOUN))return true;
    if(b->neg||a->thing.z-a->thing.a!=1||b->thing.a>=b->thing.z||q->w[a->thing.a].name||s->w[b->thing.z-1].name)return false;
    const char*ask=q->w[a->thing.a].k,*got=s->w[b->thing.z-1].k;
    if(p4_same_lex(k,ask,got,LEX_NOUN))return true;
    LexClassResult c=LEX_UNOBSERVED;
    return k->lexicon&&lexicon_classify(k->lexicon,got,ask,&c,NULL)&&c==LEX_CONFIRMED;
}
static int x4_match(const Knowledge*k,const EpTokens*q,const X4*a,const EpTokens*s,const X4*b){
    if(!p4_time_same(a->time,b->time)||!x4_nominal(k,q,a,s,b))return 0;
    if(*a->relation){
        if(strcmp(a->relation,b->relation)||!p4_range_same(k,q,a->host,s,b->host,0))return 0;
    }else if(b->neg&&*b->relation)return 0;
    /* An existential with a particular definite referent unmentioned
       cannot be refuted by a negative statement about one other member. */
    if(!a->definite&&b->neg&&b->definite)return 0;
    if(a->number>0){if(b->number<0||b->number!=a->number)return 0;}
    if(b->number==0&&!b->neg)return 0;
    return a->neg==b->neg?1:-1;
}
bool reading_exp4_polar_existence(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!p4_input(k,body,q,out,polar))return true;*polar=false;
    EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});X4 wants[12];size_t n=0;
    if(!x4_parse(k,&qt,true,wants,&n))return true;
    EpPick pick={0};const char*p=body;EpSpan s;size_t count=0;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s))continue;
        EpTokens st=ep_tokens(s);X4 facts[12];size_t m=0;if(!x4_parse(k,&st,false,facts,&m))continue;
        for(size_t j=0;j<n;j++)for(size_t l=0;l<m;l++)ep_pick(&pick,x4_match(k,&qt,wants+j,&st,facts+l),s,(EpSpan){0});
    }
    return ep_finish(&pick,out,polar,"提示資料（存在・所在・包含の関係変換）","reading-exp4-polar-existence-v1");
}
