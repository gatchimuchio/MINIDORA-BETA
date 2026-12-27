/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_polar_private.h"

/* Class, state, explicit attributes and binary relational nouns. A
 * lexical class or inverse relation is used only with an asserted
 * source proposition and never as a named-world fact. */
typedef enum {EPA_STATE=1,EPA_CLASS,EPA_LOCATION,EPA_NAME,EPA_COLOR,EPA_SHAPE,EPA_SIZE,EPA_JOB,EPA_REL} EpaKind;
typedef enum {EPA_PARENT=1,EPA_MOTHER,EPA_FATHER,EPA_CHILD,EPA_SON,EPA_DAUGHTER,EPA_SIBLING,EPA_BROTHER,EPA_SISTER,EPA_SPOUSE,EPA_HUSBAND,EPA_WIFE,EPA_FRIEND,EPA_OWNER,EPA_PROPERTY,EPA_EMPLOYER,EPA_EMPLOYEE,EPA_ANCESTOR,EPA_DESCENDANT} EpaRel;
typedef struct {char actor[512],value[512];EpaKind kind;EpaRel rel;int tense;bool neg,valid;} Epa;
static bool epa_text(const EpTokens*t,EpRange r,char out[512],bool poss){
    if(r.a>=r.z||r.z>t->n)return false;
    ChatBuf b={0};if(!ep_range_add(&b,t,r)){free(b.s);return false;}
    size_t n=b.n;if(poss){
        if(n<3||strcmp(b.s+n-2,"'s")){free(b.s);return false;}n-=2;b.s[n]=0;
    }if(n>511){free(b.s);return false;}
    snprintf(out,512,"%s",b.s);free(b.s);return true;
}
static bool epa_same(const char*a,const char*b,bool noun){
    EpTokens x=ep_tokens((EpSpan){a,a+strlen(a)}),y=ep_tokens((EpSpan){b,b+strlen(b)});
    return ep_same(&x,(EpRange){0,x.n},&y,(EpRange){0,y.n},noun);
}
static bool epa_poss(const EpWord*w){size_t n=strlen(w->k);return n>2&&!strcmp(w->k+n-2,"'s");}
static EpaKind epa_attr(const char*s){
    if(EP_IS(s,"name","title","designation"))return EPA_NAME;
    if(EP_IS(s,"color","colour"))return EPA_COLOR;
    if(ep_in(s,(const char*const[]){"shape","form",NULL}))return EPA_SHAPE;
    if(ep_in(s,(const char*const[]){"size",NULL}))return EPA_SIZE;
    if(EP_IS(s,"profession","occupation","job"))return EPA_JOB;
    return 0;
}
static EpaRel epa_rel(const char*s){
    static const struct{const char*s;EpaRel r;} map[]={
        {"parent",EPA_PARENT},{"mother",EPA_MOTHER},{"father",EPA_FATHER},{"child",EPA_CHILD},{"son",EPA_SON},{"daughter",EPA_DAUGHTER},
        {"sibling",EPA_SIBLING},{"brother",EPA_BROTHER},{"sister",EPA_SISTER},{"spouse",EPA_SPOUSE},{"husband",EPA_HUSBAND},{"wife",EPA_WIFE},
        {"friend",EPA_FRIEND},{"owner",EPA_OWNER},{"property",EPA_PROPERTY},{"employer",EPA_EMPLOYER},{"employee",EPA_EMPLOYEE},{"ancestor",EPA_ANCESTOR},{"descendant",EPA_DESCENDANT}
    };for(size_t j=0;j<sizeof map/sizeof*map;j++)if(!strcmp(s,map[j].s))return map[j].r;return 0;
}
static EpaRel epa_general(EpaRel r){
    if(r==EPA_MOTHER||r==EPA_FATHER)return EPA_PARENT;
    if(r==EPA_SON||r==EPA_DAUGHTER)return EPA_CHILD;
    if(r==EPA_BROTHER||r==EPA_SISTER)return EPA_SIBLING;
    if(r==EPA_HUSBAND||r==EPA_WIFE)return EPA_SPOUSE;
    return r;
}
static EpaRel epa_reverse(EpaRel r){
    switch(epa_general(r)){
        case EPA_PARENT:return EPA_CHILD;
        case EPA_CHILD:return EPA_PARENT;
        case EPA_SIBLING:return EPA_SIBLING;
        case EPA_SPOUSE:return EPA_SPOUSE;
        case EPA_FRIEND:return EPA_FRIEND;
        case EPA_OWNER:return EPA_PROPERTY;
        case EPA_PROPERTY:return EPA_OWNER;
        case EPA_EMPLOYEE:return EPA_EMPLOYER;
        case EPA_EMPLOYER:return EPA_EMPLOYEE;
        case EPA_ANCESTOR:return EPA_DESCENDANT;
        case EPA_DESCENDANT:return EPA_ANCESTOR;
        default:return 0;
    }
}
static int epa_time(const char*s){
    if(EP_IS(s,"was","were","did","became","remained","stayed","turned","grew","owned"))return 1;
    if(EP_IS(s,"is","are","am","do","does","becomes","remains","stays","turns","grows","owns","own"))return 2;
    return 0;
}
static bool epa_color(const char*s){return EP_IS(s,"red","blue","green","yellow","white","black","orange","brown","purple","pink","gray","grey","golden","silver","violet","crimson","scarlet","beige","turquoise","indigo","navy","teal");}
static bool epa_shape(const char*s){return EP_IS(s,"round","square","triangular","rectangular","circular","oval","spherical","cylindrical","conical","hexagonal","pentagonal","flat");}
static bool epa_size(const char*s){return EP_IS(s,"small","large","big","tiny","huge","enormous","minuscule","gigantic","medium","little");}
static bool epa_actor(const EpTokens*t,EpRange r,Epa*f){
    if(!ep_np(t,r,false))return false;
    size_t a=r.a,z=r.z;
    if(z>=a+2&&epa_poss(&t->w[z-2])){
        EpaKind kind=epa_attr(t->w[z-1].k);
        if(kind){f->kind=kind;return epa_text(t,(EpRange){a,z-1},f->actor,true);}
    }
    if(ep_det(t->w[a].k))a++;
    if(a+2<z&&ep_eq(t,a+1,"of")){
        EpaKind kind=epa_attr(t->w[a].k);
        if(kind&&ep_np(t,(EpRange){a+2,z},false)){f->kind=kind;return epa_text(t,(EpRange){a+2,z},f->actor,false);}
    }
    return epa_text(t,r,f->actor,false);
}
static bool epa_pred(const EpTokens*t,size_t a,size_t z,Epa*f){
    while(a<z&&ep_adv(t->w[a].k))a++;
    if(a<z&&ep_eq(t,a,"not")){if(f->neg)return false;f->neg=true;a++;}
    if(a>=z)return false;
    /* Explicit attribute subject; its value is not a separate entity. */
    if(f->kind){
        if(!ep_np(t,(EpRange){a,z},false))return false;
        return epa_text(t,(EpRange){a,z},f->value,false);
    }
    if(EP_IS(t->w[a].k,"named","called")||((a+1<z)&&ep_eq(t,a,"known")&&ep_eq(t,a+1,"as"))){
        a+=ep_eq(t,a,"known")?2u:1u;f->kind=EPA_NAME;
        return ep_np(t,(EpRange){a,z},false)&&epa_text(t,(EpRange){a,z},f->value,false);
    }
    if(a+1<z&&EP_IS(t->w[a].k,"situated","located")&&ep_prep(t->w[a+1].k))a++;
    if(a+1==z&&EP_IS(t->w[a].k,"on","off")){
        f->kind=EPA_STATE;return epa_text(t,(EpRange){a,z},f->value,false);
    }
    if(ep_prep(t->w[a].k)){
        if(!EP_IS(t->w[a].k,"in","on","at","inside","outside","under","over","near","beside","behind","above","below","from"))return false;
        f->kind=EPA_LOCATION;
        return ep_np(t,(EpRange){a+1,z},false)&&epa_text(t,(EpRange){a,z},f->value,false);
    }
    size_t b=a;if(ep_det(t->w[b].k))b++;
    if(b>=z)return false;
    EpaRel rel=epa_rel(t->w[b].k);
    if(rel&&b+2<z&&ep_eq(t,b+1,"of")){
        f->kind=EPA_REL;f->rel=rel;
        return ep_np(t,(EpRange){b+2,z},false)&&epa_text(t,(EpRange){b+2,z},f->value,false);
    }
    if(z>=b+2&&epa_poss(&t->w[z-2])&&(rel=epa_rel(t->w[z-1].k))){
        f->kind=EPA_REL;f->rel=rel;
        return ep_np(t,(EpRange){b,z-1},false)&&epa_text(t,(EpRange){b,z-1},f->value,true);
    }
    if(!ep_np(t,(EpRange){a,z},false))return false;
    if(z-a==1&&epa_color(t->w[a].k))f->kind=EPA_COLOR;
    else if(z-a==1&&epa_shape(t->w[a].k))f->kind=EPA_SHAPE;
    else if(z-a==1&&epa_size(t->w[a].k))f->kind=EPA_SIZE;
    else if(ep_det(t->w[a].k)&&z-a>1)f->kind=EPA_CLASS;
    else f->kind=EPA_STATE;
    return epa_text(t,(EpRange){a,z},f->value,false);
}
static bool epa_query(const EpTokens*t,size_t split,Epa*f){
    if(!ep_be(t->w[0].k)&&!ep_do(t->w[0].k))return false;
    f->tense=epa_time(t->w[0].k);size_t a=1;
    if(ep_eq(t,a,"not")){f->neg=true;a++;}
    if(split<=a||split>=t->n||!epa_actor(t,(EpRange){a,split},f))return false;
    if(ep_do(t->w[0].k)){
        size_t p=split;if(ep_eq(t,p,"not")){if(f->neg)return false;f->neg=true;p++;}
        if(!ep_eq(t,p,"own")||p+1>=t->n)return false;
        f->kind=EPA_REL;f->rel=EPA_OWNER;
        return ep_np(t,(EpRange){p+1,t->n},false)&&epa_text(t,(EpRange){p+1,t->n},f->value,false);
    }
    return epa_pred(t,split,t->n,f);
}
static bool epa_source(const EpTokens*t,size_t split,Epa*f){
    if(split==0||split>=t->n||!epa_actor(t,(EpRange){0,split},f))return false;
    const char*v=t->w[split].k;f->tense=epa_time(v);if(!f->tense)return false;
    size_t a=split+1;
    if(EP_IS(v,"own","owns","owned","did","does","do")){
        if(ep_do(v)){
            if(ep_eq(t,a,"not")){f->neg=true;a++;}
            if(!ep_eq(t,a,"own"))return false;
            a++;
        }
        f->kind=EPA_REL;f->rel=EPA_OWNER;
        return ep_np(t,(EpRange){a,t->n},false)&&epa_text(t,(EpRange){a,t->n},f->value,false);
    }
    /* A completed transition or maintained asserted state entails its
       result at the same tense; a negated transition does not. */
    if(!ep_be(v)&&a<t->n&&ep_eq(t,a,"not"))return false;
    return epa_pred(t,a,t->n,f);
}
static bool epa_person_class(const char*s){return EP_IS(s,"mother","father","parent","child","son","daughter","brother","sister","sibling","husband","wife","spouse","man","woman","boy","girl","teacher","doctor","student","worker","nurse","scientist","driver","mechanic","employee","employer","person");}
static bool epa_subclass(const Knowledge*k,const char*actual,const char*query){
    EpTokens a=ep_tokens((EpSpan){actual,actual+strlen(actual)}),q=ep_tokens((EpSpan){query,query+strlen(query)});
    size_t j=0;if(q.n&&ep_det(q.w[0].k))j++;
    if(a.n==0||q.n-j!=1)return false;
    size_t ai=0;if(a.n&&ep_det(a.w[0].k))ai++;
    if(ai>=a.n)return false;
    /* Do not turn toy/model/fake X or a nested "description of X"
       into the class X. Only intersective explicit descriptors here. */
    for(size_t h=ai;h+1<a.n;h++)if(!epa_color(a.w[h].k)&&!epa_shape(a.w[h].k)&&!epa_size(a.w[h].k))return false;
    const char*s=a.w[a.n-1].k,*c=q.w[j].k;
    if(lexical_noun_equal(s,c))return true;
    if(epa_person_class(s)&&EP_IS(c,"person","human","individual"))return true;
    EpaRel r=epa_rel(s),want=epa_rel(c);
    if(r&&want&&epa_general(r)==want)return true;
    LexClassResult result=LEX_UNOBSERVED;
    if(!k->lexicon)return false;
    return lexicon_classify(k->lexicon,s,c,&result,NULL)&&result==LEX_CONFIRMED;
}
static bool epa_opposite(const char*a,const char*b){
    static const char*const pair[][2]={{"empty","full"},{"enabled","disabled"},{"visible","invisible"},{"legal","illegal"},{"possible","impossible"},{"present","absent"},{"employed","unemployed"},{"alive","dead"},{"open","closed"},{"awake","asleep"},{"on","off"},{"connected","disconnected"},{"married","unmarried"}};
    for(size_t j=0;j<sizeof pair/sizeof*pair;j++)if((chat_equal(a,pair[j][0])&&chat_equal(b,pair[j][1]))||(chat_equal(a,pair[j][1])&&chat_equal(b,pair[j][0])))return true;
    return false;
}
static int epa_eval(const Knowledge*k,const Epa*q,const Epa*s){
    if(q->tense!=s->tense)return 0;
    if(q->kind==EPA_REL||s->kind==EPA_REL){
        if(q->kind!=EPA_REL||s->kind!=EPA_REL)return 0;
        EpaRel r=s->rel;
        if(epa_same(q->actor,s->actor,false)&&epa_same(q->value,s->value,false)){
            if(q->rel==r||(!s->neg&&q->rel==epa_general(r))||(s->neg&&epa_general(q->rel)==r))return q->neg==s->neg?1:-1;
        }else if(epa_same(q->actor,s->value,false)&&epa_same(q->value,s->actor,false)){
            r=epa_reverse(r);
            if(r&&q->rel==r&&!s->neg)return q->neg?-1:1;
        }return 0;
    }
    if(!epa_same(q->actor,s->actor,false))return 0;
    bool cls=(q->kind==EPA_CLASS||q->kind==EPA_JOB)&&(s->kind==EPA_CLASS||s->kind==EPA_JOB);
    if(q->kind!=s->kind&&!cls)return 0;
    if(epa_same(q->value,s->value,true))return q->neg==s->neg?1:-1;
    if(cls&&!s->neg&&epa_subclass(k,s->value,q->value))return q->neg?-1:1;
    if(cls&&s->neg&&epa_subclass(k,q->value,s->value))return q->neg?1:-1;
    if(q->kind==EPA_STATE&&!s->neg&&epa_opposite(q->value,s->value))return q->neg?1:-1;
    if(q->kind==EPA_STATE&&k->lexicon&&lexicon_equivalent(k->lexicon,q->value,s->value,LEX_EN,LEX_ADJ))return q->neg==s->neg?1:-1;
    if(q->kind==EPA_LOCATION&&!s->neg){
        /* Inside entails in, not conversely when a boundary is material. */
        if(!strncmp(s->value,"inside ",7)&&!strncmp(q->value,"in ",3)&&epa_same(q->value+3,s->value+7,false))return q->neg?-1:1;
    }
    return 0;
}
bool reading_exp_polar_class(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!q||!out||!polar||out->n||strlen(body)>65536||strlen(q)>4096)return true;
    *polar=false;EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});
    if(qt.bad||qt.n<3||!ep_safe_words(&qt,(EpRange){0,qt.n},false))return true;
    Epa req[12];size_t nr=0;
    for(size_t j=2;j<qt.n&&j<=12;j++){Epa f={0};if(epa_query(&qt,j,&f))req[nr++]=f;}
    if(!nr)return true;
    EpPick pick={0};const char*p=body;EpSpan s;size_t count=0;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s))continue;
        EpTokens t=ep_tokens(s);if(!ep_safe_words(&t,(EpRange){0,t.n},false))continue;
        bool bad=false;for(size_t j=0;j<t.n;j++)if(ep_conj(t.w[j].k)||t.w[j].comma){bad=true;break;}if(bad)continue;
        for(size_t j=1;j<t.n&&j<=12;j++){
            Epa f={0};if(!epa_source(&t,j,&f))continue;
            for(size_t h=0;h<nr;h++)ep_pick(&pick,epa_eval(k,req+h,&f),s,(EpSpan){0});
        }
    }
    return ep_finish(&pick,out,polar,"提示資料（類別・明示属性・関係逆照合）","reading-exp-polar-class-v1");
}
