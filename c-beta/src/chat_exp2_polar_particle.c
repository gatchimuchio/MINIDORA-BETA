/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_polar_private.h"

/* Particle-verb identity includes both the lexical verb and its particle,
 * not just co-occurrence. The patient coordinate can sit between them or
 * after them, and passive promotion preserves the same event coordinates. */
enum { P2_TRANS=1, P2_INTR=2 };
typedef struct {const char*v,*p;unsigned modes;} P2Lex;
static const P2Lex pairs[]={
 {"pick","up",P2_TRANS},{"put","down",P2_TRANS},{"put","away",P2_TRANS},
 {"put","on",P2_TRANS},{"put","back",P2_TRANS},{"put","off",P2_TRANS},
 {"turn","on",P2_TRANS},{"turn","off",P2_TRANS},{"turn","down",P2_TRANS},
 {"turn","up",P2_TRANS},{"switch","on",P2_TRANS},{"switch","off",P2_TRANS},
 {"take","off",P2_TRANS|P2_INTR},{"take","out",P2_TRANS},
 {"take","back",P2_TRANS},{"take","apart",P2_TRANS},{"take","down",P2_TRANS},
 {"hand","in",P2_TRANS},{"hand","out",P2_TRANS},{"hand","over",P2_TRANS},
 {"give","back",P2_TRANS},{"give","away",P2_TRANS},{"give","up",P2_TRANS|P2_INTR},
 {"bring","back",P2_TRANS},{"bring","up",P2_TRANS},{"bring","in",P2_TRANS},
 {"throw","away",P2_TRANS},{"throw","out",P2_TRANS},{"write","down",P2_TRANS},
 {"read","out",P2_TRANS},{"call","back",P2_TRANS|P2_INTR},{"call","off",P2_TRANS},
 {"carry","out",P2_TRANS},{"set","up",P2_TRANS},{"knock","down",P2_TRANS},
 {"break","down",P2_TRANS|P2_INTR},{"break","up",P2_TRANS|P2_INTR},
 {"tear","down",P2_TRANS},{"cut","off",P2_TRANS},{"cut","up",P2_TRANS},
 {"fill","in",P2_TRANS},{"fill","out",P2_TRANS},{"fill","up",P2_TRANS},
 {"pull","out",P2_TRANS|P2_INTR},{"pull","down",P2_TRANS},
 {"push","back",P2_TRANS},{"push","down",P2_TRANS},{"send","back",P2_TRANS},
 {"send","out",P2_TRANS},{"send","in",P2_TRANS},{"sort","out",P2_TRANS},
 {"figure","out",P2_TRANS},{"find","out",P2_TRANS},{"work","out",P2_TRANS|P2_INTR},
 {"point","out",P2_TRANS},{"clean","up",P2_TRANS},{"wash","up",P2_TRANS|P2_INTR},
 {"wipe","off",P2_TRANS},{"rub","out",P2_TRANS},{"cross","out",P2_TRANS},
 {"pack","up",P2_TRANS|P2_INTR},{"wrap","up",P2_TRANS|P2_INTR},
 {"open","up",P2_TRANS|P2_INTR},{"close","down",P2_TRANS|P2_INTR},
 {"lock","up",P2_TRANS},{"shut","down",P2_TRANS|P2_INTR},
 {"move","in",P2_INTR},{"move","out",P2_INTR},{"go","away",P2_INTR},
 {"go","back",P2_INTR},{"come","back",P2_INTR},{"come","in",P2_INTR},
 {"come","out",P2_INTR},{"get","up",P2_INTR},{"sit","down",P2_INTR},
 {"stand","up",P2_INTR},{"wake","up",P2_TRANS|P2_INTR},
 {"run","away",P2_INTR},{"fall","down",P2_INTR},{"fall","apart",P2_INTR}
};
enum { P2_SIMPLE=1,P2_PERFECT,P2_PROGRESS };
enum { P2_PAST=1,P2_PRESENT,P2_CAN,P2_COULD,P2_WILL,P2_WOULD,P2_MAY,P2_MIGHT,P2_MUST,P2_SHOULD,P2_SHALL };
typedef struct{
    const P2Lex*lex;EpRange actor,patient;
    int tense,aspect;bool negative,passive;
} P2Frame;
static bool p2_has(EpRange a){return a.a<a.z;}
static int p2_time(const char*s){
    if(EP_IS(s,"did","had","was","were"))return P2_PAST;
    if(EP_IS(s,"do","does","have","has","am","is","are"))return P2_PRESENT;
    if(EP_IS(s,"can"))return P2_CAN;
    if(EP_IS(s,"could"))return P2_COULD;
    if(EP_IS(s,"will"))return P2_WILL;
    if(EP_IS(s,"would"))return P2_WOULD;
    if(EP_IS(s,"may"))return P2_MAY;
    if(EP_IS(s,"might"))return P2_MIGHT;
    if(EP_IS(s,"must"))return P2_MUST;
    if(EP_IS(s,"should"))return P2_SHOULD;
    if(EP_IS(s,"shall"))return P2_SHALL;
    return 0;
}
static bool p2_safe(const EpTokens*t){
    if(t->bad||t->n<2)return false;
    for(size_t j=0;j<t->n;j++){
        const char*w=t->w[j].k;
        if(ep_uncertain(w)||ep_conj(w)||t->w[j].comma||ep_eq(t,j,"no"))return false;
        /* A reporting verb cannot establish its complement. "the plan"
           and "a report" are nominal patient coordinates, however. */
        if(ep_report(w)&&(!j||(!ep_det(t->w[j-1].k)&&!EP_IS(t->w[j-1].k,"my","his","her","our","their","your","its"))))return false;
    }
    return true;
}
static size_t p2_skip(const EpTokens*t,size_t j,bool*neg){
    if(j<t->n&&EP_IS(t->w[j].k,"not","never")){
        if(*neg)return t->n;
        *neg=true;j++;
    }
    return j;
}
static bool p2_predicate(const Knowledge*k,const EpTokens*t,size_t j,const char*aux,const P2Lex*required,P2Frame*f){
    j=p2_skip(t,j,&f->negative);
    if(j>=t->n)return false;
    unsigned forms=0;f->aspect=P2_SIMPLE;
    if(!*aux){forms=f->tense==P2_PAST?LX_PAST:LX_BASE|LX_THIRD;}
    else if(EP_IS(aux,"have","has","had")){
        f->aspect=P2_PERFECT;forms=LX_PART;
        if(ep_eq(t,j,"been")){f->passive=true;j++;}
    }else if(ep_be(aux)){
        if(ep_eq(t,j,"being")){f->passive=true;f->aspect=P2_PROGRESS;forms=LX_PART;j++;}
        else if(ep_lemma(k,t->w[j].k,LX_ING,required?required->v:NULL,NULL)){f->aspect=P2_PROGRESS;forms=LX_ING;}
        else{f->passive=true;forms=LX_PART;}
    }else{
        forms=LX_BASE;
        if(!ep_do(aux)&&ep_eq(t,j,"be")){f->passive=true;forms=LX_PART;j++;}
    }
    if(j+1>=t->n)return false;
    size_t a=j+1,z=t->n;
    if(f->passive){
        for(size_t n=a;n<z;n++)if(ep_eq(t,n,"by")){
            f->actor=(EpRange){n+1,z};if(!ep_np(t,f->actor,false))return false;
            z=n;break;
        }
        if(z-a!=1)return false;
    }
    const P2Lex*winner=NULL;EpRange patient={0};
    for(size_t n=0;n<sizeof pairs/sizeof*pairs;n++){
        const P2Lex*l=pairs+n;if(required&&required!=l)continue;
        if(!ep_eq(t,a,l->p)&&!ep_eq(t,z-1,l->p))continue;
        if(!ep_lemma(k,t->w[j].k,forms,l->v,NULL))continue;
        bool found=false;EpRange r={0};
        if(f->passive){
            if((l->modes&P2_TRANS)&&ep_eq(t,a,l->p))found=true;
        }else if(z==a+1&&ep_eq(t,a,l->p)&&(l->modes&P2_INTR))found=true;
        else if(l->modes&P2_TRANS){
            if(ep_eq(t,a,l->p)&&ep_np(t,(EpRange){a+1,z},false)){r=(EpRange){a+1,z};found=true;}
            if(ep_eq(t,z-1,l->p)&&ep_np(t,(EpRange){a,z-1},false)){
                if(found)return false;
                r=(EpRange){a,z-1};found=true;
            }
        }
        if(found){if(winner)return false;winner=l;patient=r;}
    }
    if(!winner)return false;
    f->lex=winner;if(!f->passive)f->patient=patient;
    return true;
}
static bool p2_parse(const Knowledge*k,const EpTokens*t,size_t split,bool query,const P2Frame*request,P2Frame*f){
    size_t start=query?1:0;const char*aux="";
    if(query){
        aux=t->w[0].k;f->tense=p2_time(aux);if(!f->tense)return false;
        if(ep_eq(t,start,"not")){f->negative=true;start++;}
    }
    if(!ep_np(t,(EpRange){start,split},false)||split>=t->n)return false;
    size_t a=split;
    if(!query){
        if(p2_time(t->w[split].k)){aux=t->w[split].k;f->tense=p2_time(aux);a++;}
        else f->tense=request->tense;
        if(f->tense!=request->tense||(!*aux&&f->tense>P2_PRESENT))return false;
    }
    if(!p2_predicate(k,t,a,aux,request?request->lex:NULL,f))return false;
    if(f->passive)f->patient=(EpRange){start,split};else f->actor=(EpRange){start,split};
    return true;
}
static int p2_match(const EpTokens*q,const P2Frame*a,const EpTokens*s,const P2Frame*b){
    if(a->lex!=b->lex||a->aspect!=b->aspect||a->tense!=b->tense)return 0;
    if(p2_has(a->patient)!=p2_has(b->patient))return 0;
    if(p2_has(a->patient)&&!ep_same(q,a->patient,s,b->patient,true))return 0;
    if(p2_has(a->actor)&&(!p2_has(b->actor)||!ep_same(q,a->actor,s,b->actor,false)))return 0;
    if(!p2_has(a->actor)&&p2_has(b->actor)&&b->negative)return 0;
    return a->negative==b->negative?1:-1;
}
bool reading_exp2_polar_particle(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!q||!out||!polar||out->n||strlen(body)>65536||strlen(q)>4096)return true;
    *polar=false;EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});
    if(!p2_safe(&qt)||qt.n<4||!p2_time(qt.w[0].k))return true;
    P2Frame request[10];size_t nr=0;
    for(size_t j=2;j<qt.n&&j<=10;j++){
        P2Frame f={0};if(p2_parse(k,&qt,j,true,NULL,&f))request[nr++]=f;
    }
    if(nr!=1)return true;
    EpPick pick={0};const char*p=body;EpSpan s;size_t count=0;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s))continue;
        EpTokens t=ep_tokens(s);if(!p2_safe(&t))continue;
        P2Frame match={0};size_t ns=0;
        for(size_t j=1;j<t.n&&j<=10;j++){
            P2Frame f={0};if(p2_parse(k,&t,j,false,request,&f)){match=f;ns++;}
        }
        if(ns==1)ep_pick(&pick,p2_match(&qt,request,&t,&match),s,(EpSpan){0});
    }
    return ep_finish(&pick,out,polar,"提示資料（句動詞・粒子・作用角色）","reading-exp2-polar-particle-v1");
}
