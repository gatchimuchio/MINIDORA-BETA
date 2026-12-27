/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_wh_private.h"

/* Explicit fractional/percentage and price coordinates. Symbols are
 * preserved from raw byte spans, not lost to word tokenization.
 * A percentage of a group cannot be projected onto a different group. */
typedef enum{Q5_PERCENT,Q5_FRACTION,Q5_PROPORTION,Q5_PRICE,Q5_PAY,Q5_WORTH,Q5_SALE} W5QKind;
typedef struct{W5QKind kind;NrxSpan group,actor,object;char verb[80];unsigned forms;} W5Quantity;
static bool w5q_number(const char*s){
    if(!*s)return false;
    if(NRX_IS(s,"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty","thirty","forty","fifty","sixty","seventy","eighty","ninety","hundred","thousand","million","billion","a","an"))return true;
    for(;*s;s++)if(!isdigit((unsigned char)*s)&&*s!='-')return false;
    return true;
}
static bool w5q_fractionword(const char*s){
    return NRX_IS(s,"half","halves","quarter","quarters","third","thirds","fourth","fourths","fifth","fifths","sixth","sixths","seventh","sevenths","eighth","eighths","ninth","ninths","tenth","tenths");
}
static bool w5q_ratio(const NrxTokens*t,size_t a,size_t z,W5QKind kind,NrxSpan*number,size_t*of,const char**end){
    size_t j=a;
    if(j>=z)return false;
    while(j<z&&NRX_IS(t->w[j].k,"about","roughly","approximately","nearly","almost","exactly","over","under"))j++;
    size_t start=j;
    if(start>=z||!w5q_number(t->w[start].k))return false;
    bool fraction=false,percent=false;size_t last=start;
    j=start+1;
    if(j<z&&w5q_number(t->w[j].k)&&nrx_gap(t,j,"/")){
        if(NRX_IS(t->w[j].k,"0","00","000","zero"))return false;
        fraction=true;last=j;j++;
    }
    else if(j<z&&w5q_fractionword(t->w[j].k)){fraction=true;last=j;j++;}
    else{
        while(j<z&&w5q_number(t->w[j].k)&&!nrx_eq(t,j,"a")&&!nrx_eq(t,j,"an")){last=j;j++;}
        if(j<z&&NRX_IS(t->w[j].k,"percent","percentage")){percent=true;last=j;j++;}
        else if(j+1<z&&nrx_eq(t,j,"per")&&nrx_eq(t,j+1,"cent")){percent=true;last=j+1;j+=2;}
        else if(t->w[last].z[0]=='%')percent=true;
    }
    if((kind==Q5_PERCENT&&!percent)||(kind==Q5_FRACTION&&!fraction)||(!fraction&&!percent)||j>=z||!nrx_eq(t,j,"of"))return false;
    *number=(NrxSpan){a,last+1};*of=j;*end=t->w[last].z+(percent&&t->w[last].z[0]=='%');
    return true;
}
static bool w5q_parse(const Knowledge*k,const NrxTokens*t,W5Quantity*r){
    if(t->overflow||t->n<4||!w4_asserted(t))return false;
    if(nrx_eq(t,0,"what")&&NRX_IS(t->w[1].k,"percentage","percent","fraction","proportion")&&nrx_eq(t,2,"of")){
        r->kind=NRX_IS(t->w[1].k,"percentage","percent")?Q5_PERCENT:nrx_eq(t,1,"fraction")?Q5_FRACTION:Q5_PROPORTION;
        for(size_t j=4;j<t->n;j++){
            if(nrx_do(t->w[j].k)){
                if(j+2>=t->n||!nrx_lemma(k,t,t->n-1,LX_BASE,r->verb))return false;
                r->group=(NrxSpan){3,j};r->actor=(NrxSpan){j+1,t->n-1};r->forms=nrx_eq(t,j,"did")?LX_PAST:LX_THIRD|LX_BASE;
                return w4_nominal(k,t,r->group)&&w4_nominal(k,t,r->actor);
            }
            if(!nrx_lemma(k,t,j,LX_PAST|LX_THIRD|LX_BASE,r->verb))continue;
            if(!w4_nominal(k,t,(NrxSpan){3,j}))continue;
            r->group=(NrxSpan){3,j};r->object=(NrxSpan){j+1,t->n};
            if(ex_span(r->object)&&!w4_nominal(k,t,r->object))continue;
            r->forms=nrx_match(k,t,j,LX_PAST,r->verb)?LX_PAST:LX_THIRD|LX_BASE;return true;
        }
        return false;
    }
    if(nrx_eq(t,0,"what")&&nrx_cop(t->w[1].k)&&t->n>=6&&nrx_eq(t,2,"the")&&NRX_IS(t->w[3].k,"price","cost","value")&&nrx_eq(t,4,"of")){
        r->kind=nrx_eq(t,3,"value")?Q5_WORTH:Q5_PRICE;r->actor=(NrxSpan){5,t->n};
        r->forms=NRX_IS(t->w[1].k,"was","were")?LX_PAST:LX_THIRD|LX_BASE;
        return w4_nominal(k,t,r->actor);
    }
    if(!nrx_eq(t,0,"how")||!nrx_eq(t,1,"much"))return false;
    if(nrx_cop(t->w[2].k)){
        if(!NRX_IS(t->w[t->n-1].k,"worth","valued"))return false;
        r->kind=Q5_WORTH;r->actor=(NrxSpan){3,t->n-1};r->forms=NRX_IS(t->w[2].k,"was","were")?LX_PAST:LX_THIRD|LX_BASE;
        return w4_nominal(k,t,r->actor);
    }
    if(!nrx_do(t->w[2].k))return false;
    r->forms=nrx_eq(t,2,"did")?LX_PAST:LX_THIRD|LX_BASE;
    for(size_t j=4;j<t->n;j++)if(NRX_IS(t->w[j].k,"cost","pay","spend","sell")){
        r->actor=(NrxSpan){3,j};
        if(!w4_nominal(k,t,r->actor))continue;
        if(nrx_eq(t,j,"cost")&&j+1==t->n)r->kind=Q5_PRICE;
        else if(nrx_eq(t,j,"sell")&&j+2==t->n&&nrx_eq(t,j+1,"for"))r->kind=Q5_SALE;
        else if(NRX_IS(t->w[j].k,"pay","spend")&&j+2<t->n&&NRX_IS(t->w[j+1].k,"for","on")){
            r->kind=Q5_PAY;r->object=(NrxSpan){j+2,t->n};
            strcpy(r->verb,t->w[j].k);if(!w4_nominal(k,t,r->object))continue;
        }else continue;
        return true;
    }
    return false;
}
static void w5q_ratio_scan(const Knowledge*k,const NrxTokens*q,const W5Quantity*r,const NrxTokens*t,ExText s,NrxPick*p){
    if(!w4_asserted(t))return;
    for(size_t a=0;a<t->n&&!p->conflict;a++){
        NrxSpan amount={0};size_t of=0;const char*end=NULL;
        if(!w5q_ratio(t,a,t->n,r->kind,&amount,&of,&end))continue;
        if(ex_span(r->actor)){
            if(a<2||!nrx_match(k,t,a-1,r->forms,r->verb)||!w4_anchor(k,t,(NrxSpan){0,a-1},q,r->actor)||
               !w4_anchor(k,t,(NrxSpan){of+1,t->n},q,r->group))continue;
        }else{
            if(a!=0)continue;
            bool hit=false;
            for(size_t v=of+2;v<t->n;v++)if(nrx_match(k,t,v,r->forms,r->verb)&&
               w4_anchor(k,t,(NrxSpan){of+1,v},q,r->group)&&
               w4_anchor(k,t,(NrxSpan){v+1,t->n},q,r->object))hit=true;
            if(!hit)continue;
        }
        char*v=chat_slice(t->w[amount.a].a,(size_t)(end-t->w[amount.a].a));
        if(v){nrx_accept_value(p,v,s.a,s.z);free(v);}else p->failed=true;
    }
}
static bool w5q_currency(const char*s){return NRX_IS(s,"dollar","dollars","euro","euros","pound","pounds","yen","yuan","won","rupee","rupees","cent","cents","pesos","usd","eur","gbp","jpy","cny","cad","aud");}
static bool w5q_money(const NrxTokens*t,size_t a,ExText s,ExText*v,size_t*next){
    if(a>=t->n||!w5q_number(t->w[a].k))return false;
    const char*p=t->w[a].a,*l=p,*z=t->w[a].z;
    while(l>s.a&&isspace((unsigned char)l[-1]))l--;
    bool symbol=false;
    if(l>s.a&&l[-1]=='$'){l--;symbol=true;}
    else if(l-s.a>=2&&(!memcmp(l-2,"£",2)||!memcmp(l-2,"¥",2))){l-=2;symbol=true;}
    else if(l-s.a>=3&&!memcmp(l-3,"€",3)){l-=3;symbol=true;}
    else l=p;
    size_t e=a+1;
    if(symbol){
        /* UTF-8 currency glyph is part of the token in the existing
           tokenizer only when combined directly, handled in caller. */
        while(z<s.z&&(*z=='.'||*z==',')&&z+1<s.z&&isdigit((unsigned char)z[1])){
            z++;while(z<s.z&&isdigit((unsigned char)*z))z++;
        }
        while(e<t->n&&t->w[e].a<z)e++;
    }else{
        while(e<t->n&&w5q_number(t->w[e].k))e++;
        if(e>=t->n||!w5q_currency(t->w[e].k))return false;
        z=t->w[e].z;e++;
    }
    *next=e;*v=(ExText){l,z};return true;
}
static bool w5q_symbol_token(const NrxTokens*t,size_t a,ExText s,ExText*v,size_t*next){
    if(a>=t->n)return false;
    const char*p=t->w[a].a,*z=t->w[a].z;
    size_t n=(z-p>=2&&(!memcmp(p,"£",2)||!memcmp(p,"¥",2)))?2:z-p>=3&&!memcmp(p,"€",3)?3:0;
    if(!n)return false;
    const char*start=p+n;while(start<s.z&&isspace((unsigned char)*start))start++;
    if(start>=s.z||!isdigit((unsigned char)*start))return false;
    z=start;while(z<s.z&&isdigit((unsigned char)*z))z++;
    while(z<s.z&&(*z=='.'||*z==',')&&z+1<s.z&&isdigit((unsigned char)z[1])){z++;while(z<s.z&&isdigit((unsigned char)*z))z++;}
    size_t j=a+1;while(j<t->n&&t->w[j].a<z)j++;
    *v=(ExText){p,z};*next=j;return true;
}
static void w5q_money_scan(const Knowledge*k,const NrxTokens*q,const W5Quantity*r,const NrxTokens*t,ExText s,NrxPick*p){
    if(t->n<3||!w4_asserted(t))return;
    for(size_t j=1;j+1<t->n&&!p->conflict;j++){
        if(!w4_anchor(k,t,(NrxSpan){0,j},q,r->actor))continue;
        size_t a=j+1;
        if(r->kind==Q5_PRICE){
            if(nrx_match(k,t,j,r->forms,"cost")){}
            else if(nrx_cop(t->w[j].k)&&a+2<t->n&&nrx_eq(t,a,"priced")&&nrx_eq(t,a+1,"at")&&
                NRX_IS(t->w[j].k,"was","were")== (r->forms==LX_PAST))a+=2;
            else continue;
        }else if(r->kind==Q5_WORTH){
            if(!nrx_cop(t->w[j].k)||NRX_IS(t->w[j].k,"was","were")!=(r->forms==LX_PAST))continue;
            if(nrx_eq(t,a,"worth"))a++;
            else if(nrx_eq(t,a,"valued")&&nrx_eq(t,a+1,"at"))a+=2;else continue;
        }else if(r->kind==Q5_SALE){
            if(!nrx_match(k,t,j,r->forms,"sell")||!nrx_eq(t,a,"for"))continue;
            a++;
        }else if(r->kind==Q5_PAY){
            if(!nrx_match(k,t,j,r->forms,r->verb))continue;
        }
        ExText value={0};size_t e=0;
        if(!w5q_money(t,a,s,&value,&e)&&!w5q_symbol_token(t,a,s,&value,&e))continue;
        if(r->kind==Q5_PAY&&(e+1>=t->n||!NRX_IS(t->w[e].k,"on","for")||!w4_anchor(k,t,(NrxSpan){e+1,t->n},q,r->object)))continue;
        char*v=chat_slice(value.a,(size_t)(value.z-value.a));if(v){nrx_accept_value(p,v,s.a,s.z);free(v);}else p->failed=true;
    }
}
bool reading_exp5_wh_quantity(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!b||!q||!out||!polar||out->n)return true;
    *polar=false;NrxTokens ask=nrx_tokenize(q,q+strlen(q));W5Quantity r={0};if(!w5q_parse(k,&ask,&r))return true;
    ExScan scan={b,b+strlen(b),false,false};ExText s;NrxPick p={0};
    while(!p.conflict&&!p.failed&&ex_next(&scan,&s)){
        NrxTokens t=nrx_tokenize(s.a,s.z);
        if(r.kind<=Q5_PROPORTION)w5q_ratio_scan(k,&ask,&r,&t,s,&p);
        else w5q_money_scan(k,&ask,&r,&t,s,&p);
    }
    return nrx_finish(&p,out,"reading-expanded-wh-quantity-v5");
}
