/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_polar_private.h"

/* Existential and possession questions with explicit quantifier domains.
 * A missing matching assertion is not a negative fact. */
typedef enum {EPQ_EXIST=1,EPQ_HAVE,EPQ_OWN} EpqKind;
typedef enum {EPQ_ANY=1,EPQ_EXACT,EPQ_MIN,EPQ_MAX} EpqMode;
typedef struct {EpqKind kind;EpqMode mode;int tense;long count;bool negative,explicit_exact;EpRange actor,noun,adjunct;} EpqFrame;
static int epq_time(const char*s){
    if(EP_IS(s,"was","were","did","had"))return 1;
    if(EP_IS(s,"is","are","am","do","does","have","has"))return 2;
    return 0;
}
static bool epq_verb(const char*s){return EP_IS(s,"have","has","had","own","owns","owned");}
static bool epq_number(const char*s,long*out){
    static const char*const n[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty"};
    for(size_t i=0;i<sizeof n/sizeof*n;i++)if(!strcmp(s,n[i])){*out=(long)i;return true;}
    if(!*s)return false;
    long v=0;for(const char*p=s;*p;p++){if(!isdigit((unsigned char)*p))return false;v=v*10+(*p-'0');if(v>100000000L)return false;}
    *out=v;return true;
}
static bool epq_quant(const EpTokens*t,size_t a,size_t z,bool query,EpqFrame*f){
    if(a>=z)return false;
    if(ep_eq(t,a,"not")){f->negative=!f->negative;a++;}
    if(a>=z)return false;
    f->mode=EPQ_ANY;f->count=1;
    if(EP_IS(t->w[a].k,"a","an","any","some","several","many","multiple")){
        a++;
    }else if(ep_eq(t,a,"no")){
        f->mode=EPQ_EXACT;f->count=0;f->explicit_exact=true;a++;
    }else{
        bool quant=false;
        if(ep_eq(t,a,"exactly")){f->explicit_exact=true;a++;quant=true;}
        else if(a+1<z&&ep_eq(t,a,"at")&&EP_IS(t->w[a+1].k,"least","most")){
            f->mode=ep_eq(t,a+1,"least")?EPQ_MIN:EPQ_MAX;a+=2;quant=true;
        }else if(a+1<z&&EP_IS(t->w[a].k,"more","fewer","less")&&ep_eq(t,a+1,"than")){
            f->mode=ep_eq(t,a,"more")?EPQ_MIN:EPQ_MAX;
            long v=0;if(a+2>=z||!epq_number(t->w[a+2].k,&v))return false;
            f->count=f->mode==EPQ_MIN?v+1:v-1;if(f->count<0)return false;a+=3;goto noun;
        }
        if(a<z&&epq_number(t->w[a].k,&f->count)){
            if(f->mode==EPQ_ANY)f->mode=EPQ_EXACT;
            a++;
        }else if(quant)return false;
    }
noun:
    if(a>=z)return false;
    /* Existence of a bare singular indefinite entity still has a nominal
       coordinate. A determiner that was not evaluated is not a noun. */
    size_t end=a;while(end<z&&!ep_prep(t->w[end].k))end++;
    if(!ep_np(t,(EpRange){a,end},false)||ep_det(t->w[a].k))return false;
    if(end<z){
        if(end+1>=z)return false;
        for(size_t j=end;j<z;j++)if(ep_aux(t->w[j].k)||ep_conj(t->w[j].k)||ep_uncertain(t->w[j].k)||ep_neg(t->w[j].k))return false;
        f->adjunct=(EpRange){end,z};
    }
    f->noun=(EpRange){a,end};
    if(!query&&f->negative&&f->mode!=EPQ_ANY)return false; /* "not three" is not "zero" */
    return true;
}
static bool epq_query(const EpTokens*t,EpqFrame*f){
    if(t->n<3)return false;
    const char*first=t->w[0].k;f->tense=epq_time(first);if(!f->tense)return false;
    size_t a=1;if(ep_eq(t,a,"not")){f->negative=true;a++;}
    if(a>=t->n)return false;
    if(ep_be(first)&&ep_eq(t,a,"there")){
        f->kind=EPQ_EXIST;return epq_quant(t,a+1,t->n,true,f);
    }
    if(!ep_do(first)&&!EP_IS(first,"has","have","had"))return false;
    for(size_t j=a+1;j<t->n;j++){
        if(ep_do(first)&&!EP_IS(t->w[j].k,"have","own"))continue;
        if(!ep_do(first)&&!ep_eq(t,j,"got"))continue;
        size_t ae=j;if(ae>a&&ep_eq(t,ae-1,"not")){ae--;f->negative=!f->negative;}
        if(!ep_np(t,(EpRange){a,ae},false))continue;
        f->actor=(EpRange){a,ae};f->kind=ep_eq(t,j,"own")?EPQ_OWN:EPQ_HAVE;
        return epq_quant(t,j+1,t->n,true,f);
    }
    /* British-style direct possession inversion: "Has Mia a book?"
       Do not treat a past-participle perfect as a nominal possession. */
    if(EP_IS(first,"has","have","had"))for(size_t j=a+1;j<t->n;j++){
        long v=0;if(!EP_IS(t->w[j].k,"a","an","any","some","no")&&!epq_number(t->w[j].k,&v))continue;
        if(!ep_np(t,(EpRange){a,j},false))continue;
        f->actor=(EpRange){a,j};f->kind=EPQ_HAVE;return epq_quant(t,j,t->n,true,f);
    }return false;
}
static bool epq_source(const EpTokens*t,const EpqFrame*q,EpqFrame*f){
    size_t n=t->n;if(n<2)return false;
    if(ep_eq(t,0,"there")&&ep_be(t->w[1].k)){
        f->kind=EPQ_EXIST;f->tense=epq_time(t->w[1].k);
        return epq_quant(t,2,n,false,f);
    }
    if(q->kind==EPQ_EXIST){
        /* Equivalent overt locative assertion: "Three cups were on the
           shelf", including the quantified noun subject. */
        for(size_t j=1;j+2<=n;j++){
            if(!ep_be(t->w[j].k)||!ep_prep(t->w[j+1].k))continue;
            f->kind=EPQ_EXIST;f->tense=epq_time(t->w[j].k);
            if(!epq_quant(t,0,j,false,f)||f->adjunct.a<f->adjunct.z)return false;
            f->adjunct=(EpRange){j+1,n};return true;
        }
        return false;
    }
    for(size_t j=1;j<n;j++){
        if(!epq_verb(t->w[j].k)&&!ep_do(t->w[j].k))continue;
        if(!ep_np(t,(EpRange){0,j},false))continue;
        f->actor=(EpRange){0,j};const char*word=t->w[j].k;
        f->tense=epq_time(word);if(!f->tense){f->tense=ep_eq(t,j,"owned")?1:2;}
        size_t a=j+1;
        if(ep_do(word)){
            if(ep_eq(t,a,"not")){f->negative=true;a++;}
            if(a>=n||!EP_IS(t->w[a].k,"have","own"))return false;
            word=t->w[a++].k;
        }else{
            if(ep_eq(t,a,"not")){f->negative=true;a++;}
            if(ep_eq(t,a,"got"))a++;
        }
        f->kind=EP_IS(word,"own","owns","owned")?EPQ_OWN:EPQ_HAVE;
        return epq_quant(t,a,n,false,f);
    }return false;
}
static bool epq_full(const EpTokens*t,EpRange r,const EpTokens*u,EpRange s){return r.a==r.z&&s.a==s.z?true:ep_same(t,r,u,s,true);}
static bool epq_subsumes(const EpTokens*q,EpRange qr,const EpTokens*s,EpRange sr){
    if(ep_same(q,qr,s,sr,true))return true;
    if(qr.z-qr.a!=1||sr.a>=sr.z)return false;
    /* A more specific compound can support an existential head count,
       but never an exact count for the broader class. */
    return lexical_noun_equal(q->w[qr.a].k,s->w[sr.z-1].k);
}
static int epq_truth(const EpTokens*q,const EpqFrame*a,const EpTokens*s,const EpqFrame*b){
    if(a->tense!=b->tense||((a->kind==EPQ_EXIST)!=(b->kind==EPQ_EXIST)))return 0;
    if(a->kind!=EPQ_EXIST&&!ep_same(q,a->actor,s,b->actor,false))return 0;
    if(a->kind==EPQ_OWN&&b->kind!=EPQ_OWN)return 0;
    if(a->kind==EPQ_HAVE&&b->kind==EPQ_OWN&&(b->negative||(b->mode==EPQ_EXACT&&!b->count)))return 0;
    bool zero=b->negative||(b->mode==EPQ_EXACT&&!b->count);
    bool same=epq_full(q,a->noun,s,b->noun);
    if(!same){
        if(zero){if(!epq_subsumes(s,b->noun,q,a->noun))return 0;}
        else if(!epq_subsumes(q,a->noun,s,b->noun))return 0;
    }
    bool adj=epq_full(q,a->adjunct,s,b->adjunct);
    if(!adj&&(a->adjunct.a<a->adjunct.z||zero))return 0;
    int yes=0;
    long min=0,max=-1;
    if(zero){min=max=0;}
    else if(b->mode==EPQ_ANY){min=1;}
    else if(b->mode==EPQ_MIN){min=b->count;}
    else if(b->mode==EPQ_MAX){max=b->count;}
    else if(b->mode==EPQ_EXACT){min=b->count;if(b->explicit_exact)max=b->count;}
    if(!same||!adj){if(!zero)max=-1;}
    if(a->mode==EPQ_ANY){if(min>0)yes=1;else if(max==0)yes=-1;}
    else if(a->mode==EPQ_MIN){if(min>=a->count)yes=1;else if(max>=0&&max<a->count)yes=-1;}
    else if(a->mode==EPQ_MAX){if(max>=0&&max<=a->count)yes=1;else if(min>a->count)yes=-1;}
    else{
        if((max==min&&min==a->count)||(same&&adj&&!zero&&b->mode==EPQ_EXACT&&b->count==a->count))yes=1;
        else if(min>a->count||(max>=0&&max<a->count))yes=-1;
    }
    return a->negative?-yes:yes;
}
bool reading_exp_polar_quantified(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)k;(void)i;if(!body||!q||!out||!polar||out->n||strlen(body)>65536||strlen(q)>4096)return true;
    *polar=false;
    EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});EpqFrame a={0};
    if(qt.bad||!ep_safe_words(&qt,(EpRange){0,qt.n},false)||!epq_query(&qt,&a))return true;
    const char*p=body;EpSpan s;EpPick pick={0};size_t count=0;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s))continue;
        EpTokens t=ep_tokens(s);if(!ep_safe_words(&t,(EpRange){0,t.n},false))continue;
        bool bad=false;for(size_t j=0;j<t.n;j++)if(ep_conj(t.w[j].k)||t.w[j].comma){bad=true;break;}if(bad)continue;
        EpqFrame b={0};if(epq_source(&t,&a,&b))ep_pick(&pick,epq_truth(&qt,&a,&t,&b),s,(EpSpan){0});
    }
    return ep_finish(&pick,out,polar,"提示資料（明示存在・所有・数量の適用域）","reading-exp-polar-quantified-v1");
}
