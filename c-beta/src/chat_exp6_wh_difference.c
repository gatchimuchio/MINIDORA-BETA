/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_wh_private.h"

/* Compare two exact quantities of the same typed participant role and
 * predicate. Distinct source clauses can supply the two operands; an
 * approximate, incompatible, or conflicting operand cannot. */
typedef struct{NrxSpan type,actor[2];char verb[80];unsigned forms;bool fewer;} D6Query;
typedef struct{bool found,conflict;uint64_t value;ExText proof;} D6Value;
static bool d6_parse(const Knowledge*k,const NrxTokens*t,D6Query*q){
    if(t->overflow||t->n<8||!nrx_eq(t,0,"how")||!nrx_eq(t,1,"many")||!NRX_IS(t->w[2].k,"more","fewer","less"))return false;
    size_t a=4;while(a<t->n&&!nrx_do(t->w[a].k))a++;
    size_t j=a+1;while(j<t->n&&!nrx_eq(t,j,"than"))j++;
    if(a>=t->n||j>=t->n||j<a+3||j+1>=t->n)return false;
    size_t e=t->n;if(nrx_do(t->w[e-1].k)){if(!nrx_eq(t,e-1,t->w[a].k))return false;e--;}
    q->type=(NrxSpan){3,a};q->actor[0]=(NrxSpan){a+1,j-1};q->actor[1]=(NrxSpan){j+1,e};
    q->forms=nrx_eq(t,a,"did")?LX_PAST:LX_THIRD|LX_BASE;q->fewer=!nrx_eq(t,2,"more");
    return w4_nominal(k,t,q->type)&&w4_nominal(k,t,q->actor[0])&&w4_nominal(k,t,q->actor[1])&&
        !ex_np_equal(t,q->actor[0],t,q->actor[1])&&nrx_lemma(k,t,j-1,LX_BASE,q->verb);
}
static int d6_small(const char*s){
    static const char*const words[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen"};
    static const char*const tens[]={"twenty","thirty","forty","fifty","sixty","seventy","eighty","ninety"};
    for(int j=0;j<20;j++)if(ex_eq(s,words[j]))return j;
    for(int j=0;j<8;j++)if(ex_eq(s,tens[j]))return (j+2)*10;
    const char*h=strchr(s,'-');if(h&&h-s<24){
        char first[24]={0};memcpy(first,s,(size_t)(h-s));
        for(int j=0;j<8;j++)if(ex_eq(first,tens[j]))for(int z=1;z<10;z++)if(ex_eq(h+1,words[z]))return (j+2)*10+z;
    }
    return -1;
}
static bool d6_number(const NrxTokens*t,size_t a,size_t z,uint64_t*n,size_t*end){
    if(a>=z)return false;
    size_t j=a;if(nrx_eq(t,j,"exactly"))j++;
    if(j>=z)return false;
    if(isdigit((unsigned char)t->w[j].k[0])){
        const char*p=t->w[j].a,*stop=t->w[j].z;uint64_t v=0;
        for(;p<stop;p++){if(!isdigit((unsigned char)*p)||v>(UINT64_MAX-(unsigned)(*p-'0'))/10)return false;v=v*10+(unsigned)(*p-'0');}
        j++;
        while(j<z&&nrx_gap(t,j,",")&&strlen(t->w[j].k)==3){
            const char*p2=t->w[j].k;for(;*p2;p2++){if(!isdigit((unsigned char)*p2)||v>(UINT64_MAX-(unsigned)(*p2-'0'))/10)return false;v=v*10+(unsigned)(*p2-'0');}j++;
        }
        *n=v;*end=j;return true;
    }
    uint64_t total=0,part=0;int prior=-1;bool seen=false;
    for(;j<z;j++){
        const char*s=t->w[j].k;int small=d6_small(s);
        if(small>=0){if(prior>=0&&!(prior>=20&&prior%10==0&&small>0&&small<10))return false;part+=(unsigned)small;prior=small;seen=true;}
        else if(nrx_eq(t,j,"hundred")&&part>0&&part<10){part*=100;prior=-1;}
        else if(NRX_IS(s,"thousand","million")&&part>0&&part<1000){total+=part*(nrx_eq(t,j,"thousand")?1000U:1000000U);part=0;prior=-1;}
        else if(nrx_eq(t,j,"and")&&seen&&j+1<z&&d6_small(t->w[j+1].k)>=0&&prior==-1)continue;
        else break;
    }
    if(!seen)return false;
    *n=total+part;*end=j;return true;
}
static void d6_observe(const Knowledge*k,const NrxTokens*t,size_t a,size_t z,const NrxTokens*q,const D6Query*r,ExText s,D6Value*values){
    if(z<=a+2)return;
    for(size_t v=a+1;v+1<z;v++){
        if(!nrx_match(k,t,v,r->forms,r->verb))continue;
        size_t which=2;
        for(size_t j=0;j<2;j++)if(w4_anchor(k,t,(NrxSpan){a,v},q,r->actor[j]))which=j;
        if(which==2)continue;
        size_t cut=v+1;while(cut<z&&!nrx_prep(t->w[cut].k)&&!NRX_IS(t->w[cut].k,"but","yet","while","whereas","because","then","if","unless","or"))cut++;
        uint64_t n=0;size_t end=0;
        if(!d6_number(t,v+1,cut,&n,&end)){
            for(size_t h=v+1;h<cut;h++)if(w4_equiv(k,t->w+h,q->w+r->type.z-1))values[which].conflict=true;
            continue;
        }
        if(end>=cut||!w4_anchor(k,t,(NrxSpan){end,cut},q,r->type))continue;
        D6Value*x=values+which;
        if(x->found&&x->value!=n){x->conflict=true;return;}
        x->found=true;x->value=n;x->proof=s;
    }
}
bool reading_exp6_wh_difference(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!b||!q||!out||!polar||out->n)return true;
    *polar=false;NrxTokens ask=nrx_tokenize(q,q+strlen(q));D6Query r={0};if(!d6_parse(k,&ask,&r))return true;
    D6Value value[2]={0};ExScan scan={b,b+strlen(b),false,false};ExText s;
    while(!value[0].conflict&&!value[1].conflict&&ex_next(&scan,&s)){
        NrxTokens t=nrx_tokenize(s.a,s.z);if(!w4_asserted(&t))continue;
        size_t a=0;
        for(size_t j=1;j<=t.n;j++){
            bool split=j==t.n;
            if(j<t.n&&NRX_IS(t.w[j].k,"while","whereas","and","but")){
                for(size_t v=j+2;v<t.n;v++)if(nrx_match(k,&t,v,r.forms,r.verb)&&
                    (w4_anchor(k,&t,(NrxSpan){j+1,v},&ask,r.actor[0])||w4_anchor(k,&t,(NrxSpan){j+1,v},&ask,r.actor[1])))split=true;
            }
            if(split){d6_observe(k,&t,a,j,&ask,&r,s,value);a=j+1;}
        }
    }
    if(!value[0].found||!value[1].found||value[0].conflict||value[1].conflict)return true;
    if(r.fewer?value[0].value>value[1].value:value[0].value<value[1].value)return true;
    ExText proof={value[0].proof.a<value[1].proof.a?value[0].proof.a:value[1].proof.a,value[0].proof.z>value[1].proof.z?value[0].proof.z:value[1].proof.z};
    char result[40];snprintf(result,sizeof result,"%llu",(unsigned long long)(r.fewer?value[1].value-value[0].value:value[0].value-value[1].value));
    NrxPick p={0};nrx_accept_value(&p,result,proof.a,proof.z);return nrx_finish(&p,out,"reading-expanded-wh-difference-v6");
}
