/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_polar_private.h"

/* Explicit possession, privation and mutually exclusive state
 * descriptions. A negative antonym is not automatically positive
 * evidence for the opposite (the intermediate state may be real). */
typedef struct{EpRange actor,object;P4Time time;const char*nominal;const char*state;bool negative,equipped;} H4;
static const struct{const char*word,*noun;} h4_privatives[]={
 {"childless","child"},{"homeless","home"},{"jobless","job"},{"roofless","roof"},
 {"windowless","window"},{"doorless","door"},{"sleeveless","sleeve"},{"strapless","strap"},
 {"handleless","handle"},{"boneless","bone"},{"seedless","seed"},{"leafless","leaf"},
 {"toothless","tooth"},{"hairless","hair"},{"beardless","beard"},{"sugarless","sugar"},
 {"saltless","salt"},{"waterless","water"},{"odorless","odor"},{"odourless","odour"},
 {"soundless","sound"},{"name-less","name"},{"nameless","name"}
};
static const char*h4_privative(const char*s){
    for(size_t j=0;j<sizeof h4_privatives/sizeof*h4_privatives;j++)if(!strcmp(s,h4_privatives[j].word))return h4_privatives[j].noun;
    return NULL;
}
static bool h4_opposite(const char*a,const char*b){
    const char*const pair[][2]={
        {"alive","dead"},{"asleep","awake"},{"open","closed"},{"locked","unlocked"},
        {"connected","disconnected"},{"married","unmarried"},{"present","absent"},
        {"enabled","disabled"},{"occupied","vacant"},{"empty","full"},
        {"transparent","opaque"},{"legal","illegal"},{"valid","invalid"},{"active","inactive"},
        {"visible","invisible"},{"wet","dry"},{"frozen","unfrozen"},{"frozen","melted"},
        {"lit","unlit"},{"armed","unarmed"},{"eligible","ineligible"},
        {"registered","unregistered"},{"available","unavailable"},{"paid","unpaid"},
        {"permitted","forbidden"},{"authorized","unauthorized"},{"licensed","unlicensed"},
        {"fertile","infertile"},{"literate","illiterate"},{"conscious","unconscious"},
        {"sealed","unsealed"},{"attached","detached"},{"fastened","unfastened"},
        {"covered","uncovered"},{"plugged","unplugged"},{"employed","unemployed"},
        {"accurate","inaccurate"},{"correct","incorrect"},{"finished","unfinished"},
        {"complete","incomplete"},{"possible","impossible"},{"necessary","unnecessary"},
        {"pleasant","unpleasant"},{"clean","dirty"},{"silent","noisy"},
        {"public","private"}
    };
    for(size_t j=0;j<sizeof pair/sizeof*pair;j++)if((!strcmp(a,pair[j][0])&&!strcmp(b,pair[j][1]))||(!strcmp(a,pair[j][1])&&!strcmp(b,pair[j][0])))return true;
    return false;
}
static bool h4_object(const EpTokens*t,size_t p,H4*f){
    if(p>=t->n)return false;
    if(ep_eq(t,p,"no")){if(f->negative)return false;f->negative=true;p++;}
    else if(EP_IS(t->w[p].k,"a","an","any","some","the"))p++;
    if(p>=t->n||!ep_np(t,(EpRange){p,t->n},false))return false;
    f->object=(EpRange){p,t->n};return true;
}
static bool h4_head(const EpTokens*t,size_t p,H4*f){
    if(p>=t->n)return false;
    const char*noun=h4_privative(t->w[p].k);
    if(noun&&p+1==t->n){f->nominal=noun;f->negative=!f->negative;return true;}
    if(ep_eq(t,p,"without")){
        f->negative=!f->negative;return h4_object(t,p+1,f);
    }
    if(EP_IS(t->w[p].k,"devoid","bereft")&&ep_eq(t,p+1,"of")){
        f->negative=!f->negative;return h4_object(t,p+2,f);
    }
    if(EP_IS(t->w[p].k,"equipped","furnished","supplied")&&ep_eq(t,p+1,"with")){
        /* Being equipped/furnished with a thing implies possession,
           absence from that equipment set does not negate possessing. */
        if(f->negative)return false;
        f->equipped=true;return h4_object(t,p+2,f);
    }
    if(p+1==t->n){f->state=t->w[p].k;return true;}
    return false;
}
static bool h4_parse(const Knowledge*k,const EpTokens*t,size_t j,bool q,H4*f){
    size_t a=q?1:0;P4Time tm=q?p4_aux(t->w[0].k):(P4Time){0};bool neg=false;
    if(q&&ep_eq(t,a,"not")){neg=true;a++;}
    if(j>=t->n||!p4_subject(t,(EpRange){a,j}))return false;
    f->actor=(EpRange){a,j};
    size_t p=j;
    if(!q){tm=p4_aux(t->w[p].k);if(tm.aspect&&tm.aspect!=P4_PERFECT)p++;}
    if(p<t->n&&EP_IS(t->w[p].k,"not","never")){if(neg)return false;neg=true;p++;}
    if(p>=t->n)return false;
    f->negative=neg;
    if(tm.aspect==P4_COPULA){f->time=tm;return h4_head(t,p,f);}
    /* "has/had X" is a lexical possession predicate. It is distinct
       from the perfect auxiliary; require a literal nominal object. */
    if(q&&tm.aspect!=P4_SIMPLE)return false;
    unsigned forms=q||tm.aspect==P4_SIMPLE?LX_BASE:LX_PAST|LX_THIRD|LX_BASE;
    const char*verb=NULL;
    static const char*const kinds[]={"have","possess","lack"};
    for(size_t v=0;v<sizeof kinds/sizeof*kinds;v++)if(ep_lemma(k,t->w[p].k,forms,kinds[v],NULL)){verb=kinds[v];break;}
    if(!verb)return false;
    if(!q&&tm.aspect!=P4_SIMPLE){
        bool past=ep_lemma(k,t->w[p].k,LX_PAST,verb,NULL);
        bool present=ep_lemma(k,t->w[p].k,LX_THIRD|LX_BASE,verb,NULL);
        if(past==present)return false;
        tm=(P4Time){past?1:2,P4_SIMPLE,false};
    }
    f->time=tm;f->time.aspect=P4_COPULA;
    if(!strcmp(verb,"lack"))f->negative=!f->negative;
    return h4_object(t,p+1,f);
}
static bool h4_same(const Knowledge*k,const EpTokens*q,const H4*a,const EpTokens*s,const H4*b){
    if(a->nominal&&b->nominal)return p4_same_lex(k,a->nominal,b->nominal,LEX_NOUN);
    if(a->nominal||b->nominal){
        const EpTokens*t=a->nominal?s:q;EpRange r=a->nominal?b->object:a->object;
        const char*word=a->nominal?a->nominal:b->nominal;
        if(r.z-r.a!=1)return false;
        return p4_same_lex(k,word,t->w[r.a].k,LEX_NOUN);
    }
    return p4_range_same(k,q,a->object,s,b->object,LEX_NOUN);
}
static int h4_match(const Knowledge*k,const EpTokens*q,const H4*a,const EpTokens*s,const H4*b){
    if(!p4_time_same(a->time,b->time)||!p4_range_same(k,q,a->actor,s,b->actor,0))return 0;
    if(a->state||b->state){
        if(!a->state||!b->state||!h4_opposite(a->state,b->state)||b->negative)return 0;
        return a->negative?1:-1;
    }
    if(!h4_same(k,q,a,s,b)|| (a->equipped&&!b->equipped&&!b->negative))return 0;
    return a->negative==b->negative?1:-1;
}
bool reading_exp4_polar_privation(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!p4_input(k,body,q,out,polar))return true;*polar=false;
    EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});
    if(qt.n<3||!p4_words_safe(&qt,0,qt.n)||!p4_aux(qt.w[0].k).aspect)return true;
    H4 requests[12];size_t n=0;
    for(size_t j=2;j<qt.n&&j<=12;j++){H4 a={0};if(h4_parse(k,&qt,j,true,&a))requests[n++]=a;}
    if(!n)return true;
    EpPick pick={0};const char*p=body;EpSpan s;size_t count=0;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s))continue;
        EpTokens t=ep_tokens(s);if(t.n<2||!p4_words_safe(&t,0,t.n))continue;
        for(size_t r=0;r<n;r++)for(size_t j=1;j<t.n&&j<=11;j++){
            H4 b={0};if(h4_parse(k,&t,j,false,&b))ep_pick(&pick,h4_match(k,&qt,requests+r,&t,&b),s,(EpSpan){0});
        }
    }
    if(pick.truth&&!pick.failed&&!pick.conflict){p=body;count=0;while(ep_sentence(&p,&s)&&++count<=1024)if(ep_clean(s))p4_original(k,s,q,&pick);}
    return ep_finish(&pick,out,polar,"提示資料（明示的保有・欠損・排他的状態）","reading-exp4-polar-privation-v1");
}
