/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_extract_private.h"

/* Explicit quantities for dimensions, frequencies, elapsed spans, counts,
 * costs and speed. No inferred total from repeated mentions and no unit
 * conversion: preserve the reported scale, modifiers, and units. */
typedef enum{EM_FREQ,EM_TIMES,EM_DURATION,EM_DISTANCE,EM_AGE,EM_HEIGHT,EM_WIDTH,EM_LENGTH,EM_DEPTH,EM_WEIGHT,EM_SPEED,EM_COST,EM_COUNT} EmKind;
typedef struct{NrxTokens t;NrxSpan anchor,type;EmKind kind;size_t suffix;bool cop,past;} EmQuery;
static bool em_numword(const char*s){return ex_num(s)||NRX_IS(s,"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty","thirty","forty","fifty","sixty","seventy","eighty","ninety","hundred","thousand","million","billion","trillion","dozen","half","quarter","a","an");}
static bool em_modifier(const char*s){return NRX_IS(s,"about","approximately","roughly","nearly","almost","exactly","around","over","under","more","less","at","least","most","just","only");}
static size_t em_number(const NrxTokens*t,size_t a,size_t z){
    size_t j=a;
    while(j<z&&em_modifier(t->w[j].k)){if(nrx_eq(t,j,"at")&&!(j+1<z&&NRX_IS(t->w[j+1].k,"least","most")))return a;j++;}
    size_t b=j;
    if(j>=z||!em_numword(t->w[j].k))return a;
    if(NRX_IS(t->w[j].k,"a","an")&&(j+1>=z||!NRX_IS(t->w[j+1].k,"hundred","thousand","million","billion","dozen","half","quarter")))return a;
    j++;
    while(j<z&&(em_numword(t->w[j].k)||(nrx_eq(t,j,"and")&&j+1<z&&em_numword(t->w[j+1].k)))){
        if(NRX_IS(t->w[j].k,"a","an"))break;
        if(nrx_gap(t,j,",;:()[]")&&!nrx_gap(t,j,","))break;
        j++;
    }
    return j>b?j:a;
}
static bool em_timeunit(const char*s){return NRX_IS(s,"second","seconds","minute","minutes","hour","hours","day","days","week","weeks","month","months","year","years","decade","decades","century","centuries");}
static bool em_lengthunit(const char*s){return NRX_IS(s,"m","meter","meters","metre","metres","km","kilometer","kilometers","kilometre","kilometres","cm","centimeter","centimeters","centimetre","centimetres","mm","millimeter","millimeters","millimetre","millimetres","mile","miles","foot","feet","ft","inch","inches","yard","yards");}
static bool em_weightunit(const char*s){return NRX_IS(s,"g","gram","grams","kg","kilogram","kilograms","lb","lbs","pound","pounds","ounce","ounces","ton","tons","tonne","tonnes","metric-ton","metric-tons");}
static bool em_currency(const char*s){return NRX_IS(s,"yen","dollar","dollars","euro","euros","pound","pounds","rupee","rupees","cent","cents","yuan","won","pesos","pence","usd","eur","jpy","gbp");}
static bool em_unit(EmKind kind,const char*s){
    if(kind==EM_DURATION||kind==EM_AGE)return em_timeunit(s);
    if(kind==EM_DISTANCE||kind==EM_HEIGHT||kind==EM_WIDTH||kind==EM_LENGTH||kind==EM_DEPTH||kind==EM_SPEED)return em_lengthunit(s)||NRX_IS(s,"mph","kph","km/h");
    if(kind==EM_WEIGHT)return em_weightunit(s);
    if(kind==EM_COST)return em_currency(s);
    if(kind==EM_TIMES)return NRX_IS(s,"times","time");
    return false;
}
static bool em_descriptor(EmKind kind,const char*s){
    switch(kind){case EM_AGE:return ex_eq(s,"old");case EM_HEIGHT:return NRX_IS(s,"tall","high");case EM_WIDTH:return NRX_IS(s,"wide","width");case EM_LENGTH:return NRX_IS(s,"long","length");case EM_DEPTH:return NRX_IS(s,"deep","depth");case EM_WEIGHT:return NRX_IS(s,"heavy","weight");case EM_DISTANCE:return NRX_IS(s,"far","away");case EM_SPEED:return NRX_IS(s,"fast","speed");default:return false;}
}
static bool em_parse(const Knowledge*k,const char*q,EmQuery*r){
    NrxTokens t=nrx_tokenize(q,q+strlen(q));if(t.overflow||t.n<4||!nrx_eq(&t,0,"how")||!ex_safe_coord(&t,0,t.n))return false;
    const char*s=t.w[1].k;size_t a=2;
    if(ex_eq(s,"often"))r->kind=EM_FREQ;
    else if(ex_eq(s,"many")&&nrx_eq(&t,2,"times")){r->kind=EM_TIMES;a=3;}
    else if(ex_eq(s,"many")){
        r->kind=EM_COUNT;size_t j=3;while(j<t.n&&!nrx_aux(t.w[j].k)&&!ex_modal(t.w[j].k)&&!lexical_verb_known(k,t.w[j].k,LX_PAST|LX_THIRD))j++;
        if(j==t.n||!ex_noun(k,&t,(NrxSpan){2,j}))return false;
        r->type=(NrxSpan){2,j};a=j;
    }else if(ex_eq(s,"long"))r->kind=EM_DURATION;
    else if(ex_eq(s,"far"))r->kind=EM_DISTANCE;
    else if(ex_eq(s,"old"))r->kind=EM_AGE;
    else if(NRX_IS(s,"tall","high"))r->kind=EM_HEIGHT;
    else if(ex_eq(s,"wide"))r->kind=EM_WIDTH;
    else if(ex_eq(s,"deep"))r->kind=EM_DEPTH;
    else if(ex_eq(s,"heavy"))r->kind=EM_WEIGHT;
    else if(ex_eq(s,"fast"))r->kind=EM_SPEED;
    else if(ex_eq(s,"much"))r->kind=EM_COST;
    else return false;
    if(a>=t.n)return false;
    r->t=t;r->suffix=a;
    if(nrx_cop(t.w[a].k)&&r->kind!=EM_COUNT&&r->kind!=EM_FREQ&&r->kind!=EM_TIMES&&ex_noun(k,&t,(NrxSpan){a+1,t.n})){
        if(r->kind==EM_DURATION)r->kind=EM_LENGTH;
        r->cop=true;r->past=NRX_IS(t.w[a].k,"was","were");r->anchor=(NrxSpan){a+1,t.n};
    }
    return true;
}
static NrxSpan em_frequency(const NrxTokens*t,size_t a,size_t z,EmKind kind){
    if(a>=z)return (NrxSpan){0};
    if(NRX_IS(t->w[a].k,"daily","weekly","monthly","yearly","annually","hourly","nightly","regularly","often","frequently","occasionally","sometimes","rarely","seldom")&&kind==EM_FREQ)return (NrxSpan){a,a+1};
    if(NRX_IS(t->w[a].k,"once","twice","thrice")){
        size_t j=a+1;
        if(kind==EM_TIMES)return (NrxSpan){a,j};
        if(j+1<z&&NRX_IS(t->w[j].k,"a","per","each","every")&&em_timeunit(t->w[j+1].k))return (NrxSpan){a,j+2};
        if(j==z)return (NrxSpan){a,j};
    }
    if(kind==EM_FREQ&&NRX_IS(t->w[a].k,"every","each")&&a+1<z){
        size_t j=em_number(t,a+1,z);
        if(j>a+1&&j<z&&em_timeunit(t->w[j].k))return (NrxSpan){a,j+1};
        if(em_timeunit(t->w[a+1].k)||NRX_IS(t->w[a+1].k,"morning","afternoon","evening","night","monday","tuesday","wednesday","thursday","friday","saturday","sunday","weekend"))return (NrxSpan){a,a+2};
    }
    size_t j=em_number(t,a,z);
    if(j>a&&j<z&&NRX_IS(t->w[j].k,"time","times")){
        if(kind==EM_TIMES)return (NrxSpan){a,j+1};
        if(j+2<z&&NRX_IS(t->w[j+1].k,"a","per","each","every")&&em_timeunit(t->w[j+2].k))return (NrxSpan){a,j+3};
    }
    return (NrxSpan){0};
}
static NrxSpan em_quantity(const NrxTokens*t,size_t a,size_t z,EmKind kind,bool cop){
    if(a>=z)return (NrxSpan){0};
    if(kind==EM_FREQ||kind==EM_TIMES)return em_frequency(t,a,z,kind);
    size_t j=em_number(t,a,z);if(j<=a)return (NrxSpan){0};
    if(j>=z||!em_unit(kind,t->w[j].k))return (NrxSpan){0};
    size_t e=j+1;
    if(kind==EM_SPEED&&e+1<z&&NRX_IS(t->w[e].k,"per","an","a")&&em_timeunit(t->w[e+1].k))e+=2;
    else if(kind==EM_SPEED&&!NRX_IS(t->w[j].k,"mph","kph","km/h"))return (NrxSpan){0};
    if(cop&&(kind==EM_HEIGHT||kind==EM_WIDTH||kind==EM_LENGTH||kind==EM_DEPTH||kind==EM_AGE)&&!(e<z&&em_descriptor(kind,t->w[e].k)))return (NrxSpan){0};
    return (NrxSpan){a,e};
}
static bool em_count_type(const NrxTokens*t,NrxSpan answer,const EmQuery*q,NrxSpan*number){
    if(!ex_span(answer))return false;
    size_t j=em_number(t,answer.a,answer.z);if(j<=answer.a||j>=answer.z)return false;
    NrxSpan target=nrx_strip(&q->t,q->type);size_t n=target.z-target.a;
    if(!n||n>answer.z-j)return false;
    if(!ex_np_equal(t,(NrxSpan){answer.z-n,answer.z},&q->t,target))return false;
    *number=(NrxSpan){answer.a,j};return true;
}
static bool em_source_event(const Knowledge*k,const EmQuery*q,const ExQuery*plan,const NrxTokens*t,size_t v,ExText proof,NrxPick*p){
    if(q->kind==EM_COUNT){
        ExMatch m={0};if(!ex_match(k,plan,t,v,&m))return true;
        NrxSpan ans=plan->gap==EX_AGENT?m.actor:m.obj,n={0};
        if(em_count_type(t,ans,q,&n))ex_add_span(p,t,n,proof,true);
        return true;
    }
    /* Validate an event coordinate before extracting a trailing measure.
       The measure is removed from the token view only, not from the proof. */
    for(size_t j=v+1;j<t->n;j++){
        NrxSpan value=em_quantity(t,j,t->n,q->kind,false);
        if(!ex_span(value))continue;
        size_t cut=j;if(cut>v+1&&NRX_IS(t->w[cut-1].k,"for","at","about","over","within"))cut--;
        NrxTokens view=*t;view.n=cut;ExMatch m={0};
        if(ex_match(k,plan,&view,v,&m)){ex_add_span(p,t,value,proof,true);j=value.z-1;}
    }
    /* A fronted, comma-delimited duration/frequency follows the same
       event coordinate as its trailing equivalent. */
    ExMatch m={0};if(ex_match(k,plan,t,v,&m)&&m.left>0&&nrx_gap(t,m.left,",")){
        size_t a=NRX_IS(t->w[0].k,"for","at","over","within")?1:0;
        NrxSpan value=em_quantity(t,a,m.left,q->kind,false);
        if(ex_span(value)&&value.z==m.left)ex_add_span(p,t,value,proof,true);
    }
    return true;
}
bool reading_exp_extract_measure(const Knowledge*k,const char*body,const ReadIndex*i,const char*question,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!question||out->n)return true;*polar=false;
    EmQuery q={0};if(!em_parse(k,question,&q))return true;
    ExQuery plan[EX_MAX_QUERY];size_t n=0;
    if(!q.cop){ChatBuf b={0};if(!cb_add(&b,q.kind==EM_COUNT?"What ":"How ")||!cb_add(&b,q.t.w[q.suffix].a)){free(b.s);return false;}n=ex_queries(k,b.s,plan,EX_MAX_QUERY);/* plans retain token byte spans; retain b until done */
        if(!n){free(b.s);return true;}
        ExScan scan={body,body+strlen(body),false,false};ExText x;NrxPick p={0};
        while(!p.conflict&&!p.failed&&ex_next(&scan,&x)){
            NrxTokens t=nrx_tokenize(x.a,x.z);if(t.overflow)continue;
            for(size_t j=0;j<n&&!p.conflict;j++)for(size_t v=1;v<t.n&&!p.conflict;v++)em_source_event(k,&q,&plan[j],&t,v,x,&p);
        }
        free(b.s);return nrx_finish(&p,out,"reading-extended-measure-v1");
    }
    ExScan scan={body,body+strlen(body),false,false};ExText x;NrxPick p={0};
    while(!p.conflict&&!p.failed&&ex_next(&scan,&x)){
        NrxTokens t=nrx_tokenize(x.a,x.z);if(t.overflow||!ex_safe_coord(&t,0,t.n))continue;
        for(size_t j=1;j+1<t.n;j++){
            bool cop=nrx_cop(t.w[j].k),measured=NRX_IS(t.w[j].k,"measured","measures","stood","stands","weighs","weighed","spans","spanned");
            if(!cop&&!measured)continue;
            bool past=NRX_IS(t.w[j].k,"was","were","measured","stood","weighed","spanned");if(past!=q.past)continue;
            size_t l=j-1;while(l&&!ex_prev_boundary(&t,l,j))l--;
            if(!ex_np_equal(&t,(NrxSpan){l,j},&q.t,q.anchor))continue;
            size_t a=j+1;if(nrx_eq(&t,a,"at"))a++;
            NrxSpan v=em_quantity(&t,a,t.n,q.kind,cop);
            if(!cop&&q.kind==EM_HEIGHT&&!NRX_IS(t.w[j].k,"stood","stands")&&!(v.z<t.n&&em_descriptor(q.kind,t.w[v.z].k)))continue;
            if(!cop&&q.kind==EM_WEIGHT&&!NRX_IS(t.w[j].k,"weighs","weighed"))continue;
            if(ex_span(v))ex_add_span(&p,&t,v,x,true);
        }
    }
    return nrx_finish(&p,out,"reading-extended-measure-v1");
}
