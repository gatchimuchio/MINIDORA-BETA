/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 明示された測定属性の同一性・不一致。質問の数量を比較して
 * 理由となる資料座標を返す。集合の包含や観測の欠落から否定しない。 */
typedef struct {const char*a,*z;char s[64];} NTWord;
typedef struct {NTWord w[160];size_t n;} NTTokens;
typedef enum {NT_NONE,NT_AGE,NT_HEIGHT,NT_LENGTH,NT_WIDTH,NT_DEPTH,NT_MASS,NT_AMOUNT} NTAxis;
typedef struct {long double value;const char*unit;NTAxis axis;size_t a,z;bool valid;} NTMeasure;
static bool nt_eq(const NTWord*w,const char*s){return !strcmp(w->s,s);}
static bool nt_in(const NTWord*w,const char*const *v){for(size_t i=0;v[i];i++)if(nt_eq(w,v[i]))return true;return false;}
static bool nt_lex(unsigned char c){return isalnum(c)||c=='\''||c>=128;}
static NTTokens nt_tokens(const char*a,const char*z){
    NTTokens t={0};
    while(a<z&&t.n<160){
        while(a<z&&!nt_lex((unsigned char)*a))a++;
        if(a==z)break;
        NTWord*w=&t.w[t.n++];w->a=a;size_t n=0;
        bool number=isdigit((unsigned char)*a);
        while(a<z&&(nt_lex((unsigned char)*a)||(number&&(*a=='.'||*a==',')&&a+1<z&&isdigit((unsigned char)a[1])))){
            if(n<63)w->s[n++]=(char)tolower((unsigned char)*a);
            a++;
        }w->s[n]=0;w->z=a;
    }
    return t;
}
static bool nt_number(const NTWord*w,long double*out){
    static const char*const names[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty"};
    for(size_t i=0;i<sizeof names/sizeof*names;i++)if(nt_eq(w,names[i])){*out=(long double)i;return true;}
    if(!isdigit((unsigned char)w->s[0]))return false;
    char b[64];size_t j=0;for(size_t i=0;w->s[i];i++)if(w->s[i]!=',')b[j++]=w->s[i];b[j]=0;
    char*end=NULL;long double x=strtold(b,&end);if(!end||*end||!isfinite(x)||x<0)return false;*out=x;return true;
}
static const char*nt_unit(const NTWord*w){
    static const char*const pairs[][2]={{"year","year"},{"years","year"},{"yr","year"},{"month","month"},{"months","month"},{"week","week"},{"weeks","week"},{"day","day"},{"days","day"},{"meter","m"},{"meters","m"},{"metre","m"},{"metres","m"},{"m","m"},{"cm","cm"},{"centimeter","cm"},{"centimeters","cm"},{"mm","mm"},{"kilometer","km"},{"kilometers","km"},{"km","km"},{"inch","in"},{"inches","in"},{"foot","ft"},{"feet","ft"},{"ft","ft"},{"mile","mile"},{"miles","mile"},{"kg","kg"},{"kilogram","kg"},{"kilograms","kg"},{"g","g"},{"grams","g"},{"gram","g"},{"lb","lb"},{"lbs","lb"},{"pounds","lb"},{"pound","lb"},{"tonnes","t"},{"tonne","t"}};
    for(size_t i=0;i<sizeof pairs/sizeof*pairs;i++)if(nt_eq(w,pairs[i][0]))return pairs[i][1];
    return NULL;
}
static NTAxis nt_axis(const NTWord*w){
    if(nt_eq(w,"old"))return NT_AGE;
    if(nt_eq(w,"tall")||nt_eq(w,"high"))return NT_HEIGHT;
    if(nt_eq(w,"long"))return NT_LENGTH;
    if(nt_eq(w,"wide"))return NT_WIDTH;
    if(nt_eq(w,"deep"))return NT_DEPTH;
    if(nt_eq(w,"heavy"))return NT_MASS;
    return NT_NONE;
}
static NTMeasure nt_measure(const NTTokens*t,size_t a,size_t z,NTAxis implied){
    NTMeasure m={0};
    for(size_t i=a;i+1<z;i++){
        long double x;if(!nt_number(&t->w[i],&x))continue;
        const char*u=nt_unit(&t->w[i+1]);if(!u)continue;
        NTAxis axis=implied;size_t end=i+2;
        if(end<z&&nt_axis(&t->w[end])!=NT_NONE){axis=nt_axis(&t->w[end]);end++;}
        if(axis==NT_NONE||m.valid||end!=z)return (NTMeasure){0};
        if(axis==NT_AGE&&strcmp(u,"year")&&strcmp(u,"month")&&strcmp(u,"week")&&strcmp(u,"day"))return (NTMeasure){0};
        if(axis!=NT_AGE){
            bool mass=!strcmp(u,"kg")||!strcmp(u,"g")||!strcmp(u,"lb")||!strcmp(u,"t");
            bool time=!strcmp(u,"year")||!strcmp(u,"month")||!strcmp(u,"week")||!strcmp(u,"day");
            if(time||mass!=(axis==NT_MASS))return (NTMeasure){0};
        }
        m=(NTMeasure){x,u,axis,i,end,true};
    }
    return m;
}
static bool nt_article(const NTWord*w){return nt_eq(w,"the")||nt_eq(w,"a")||nt_eq(w,"an");}
static bool nt_same_subject(const NTTokens*q,size_t a,size_t z,const NTTokens*s,size_t b,size_t e){
    while(a<z&&nt_article(q->w+a))a++;
    while(b<e&&nt_article(s->w+b))b++;
    if(a==z||z-a!=e-b)return false;
    for(;a<z;a++,b++)if(strcmp(q->w[a].s,s->w[b].s))return false;
    return true;
}
static bool nt_person_pron(const NTWord*w){static const char*const p[]={"he","she","it","they","we","you","i","his","her","their","our","my",NULL};return nt_in(w,p);}
static bool nt_risky(const NTTokens*t){
    static const char*const w[]={"if","unless","might","may","could","would","should","about","approximately","nearly","almost","at","least","most","more","less","than","not","never","or","believe","believes","believed","thought","think","thinks","said","says","say","estimated","seems","seemed","probably",NULL};
    for(size_t i=0;i<t->n;i++)if(nt_in(t->w+i,w))return true;
    return false;
}
static int nt_time(const NTWord*w){
    if(nt_eq(w,"was")||nt_eq(w,"were")||nt_eq(w,"did")||nt_eq(w,"weighed"))return 1;
    if(nt_eq(w,"is")||nt_eq(w,"are")||nt_eq(w,"am")||nt_eq(w,"does")||nt_eq(w,"do")||nt_eq(w,"weigh")||nt_eq(w,"weighs"))return 2;
    return 0;
}
static bool nt_order(NTMeasure a,NTMeasure b,int*o){
    if(a.axis!=b.axis)return false;
    if(!strcmp(a.unit,b.unit)){*o=a.value<b.value?-1:a.value>b.value?1:0;return true;}
    if(a.axis==NT_AGE)return false; /* nonuniform calendar units */
    return quantity_order(a.value,a.unit,b.value,b.unit,o,NULL,NULL);
}
bool reading_numeric_truth(const Knowledge*k,const char*body,const char*q,Evidence*out,bool*polar){
    (void)k;*polar=false;
    if(!body||!q||strlen(body)>65536)return true;
    NTTokens qt=nt_tokens(q,q+strlen(q));if(qt.n<4||qt.n==160||nt_risky(&qt))return true;
    int tense=nt_time(qt.w);if(!tense||nt_person_pron(qt.w+1))return true;
    bool mass=nt_eq(qt.w,"did")||nt_eq(qt.w,"does")||nt_eq(qt.w,"do");
    NTMeasure wanted=nt_measure(&qt,2,qt.n,mass?NT_MASS:NT_NONE);
    if(!wanted.valid||wanted.a<=1)return true;
    size_t subjectend=wanted.a;
    if(mass){
        if(subjectend<3||!nt_eq(qt.w+subjectend-1,"weigh"))return true;
        subjectend--;
    }
    const char*p=body;bool found=false,conflict=false,inquote=false;NTMeasure actual={0};const char*proofa=NULL,*proofz=NULL;
    while(*p){
        while(*p&&isspace((unsigned char)*p))p++;
        const char*a=p,*z=p;bool quote=inquote;
        while(*z){if(*z=='"'||!strncmp(z,"“",3)||!strncmp(z,"”",3)){quote=true;inquote=!inquote;}
            if((*z=='.'&&!(z>a&&isdigit((unsigned char)z[-1])&&isdigit((unsigned char)z[1])))||*z=='!'||*z=='?'||*z=='\n'||*z==';')break;
            z++;}
        p=*z?z+1:z;if(quote||z==a)continue;
        NTTokens t=nt_tokens(a,z);if(t.n<4||t.n==160||nt_risky(&t))continue;
        for(size_t i=1;i<t.n;i++){
            if(nt_time(t.w+i)!=tense||!nt_same_subject(&qt,1,subjectend,&t,0,i))continue;
            bool srcmass=nt_eq(t.w+i,"weigh")||nt_eq(t.w+i,"weighed")||nt_eq(t.w+i,"weighs");
            if(srcmass!=mass)continue;
            NTMeasure m=nt_measure(&t,i+1,t.n,mass?NT_MASS:NT_NONE);if(!m.valid||m.a!=i+1||m.axis!=wanted.axis)continue;
            if(found){int ord=0;if(!nt_order(m,actual,&ord)||ord)conflict=true;}
            else {actual=m;found=true;proofa=a;proofz=z;}
        }
    }
    if(!found||conflict)return true;
    int order=0;if(!nt_order(actual,wanted,&order))return true;
    /* A conversion can certify equality; a different rounded numerical
       representation does not itself establish explicit contrary evidence. */
    if(order&&strcmp(actual.unit,wanted.unit))return true;
    char*proof=chat_slice(proofa,(size_t)(proofz-proofa));if(!proof)return false;
    bool ok=evidence_add(out,order?"反証":"一致","提示資料（明示測定値の同一性）",proof,"reading-numeric-truth-v1");free(proof);*polar=ok;return ok;
}
