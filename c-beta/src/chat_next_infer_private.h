/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_NEXT_INFER_PRIVATE_H
#define MD_NEXT_INFER_PRIVATE_H
#include "chat_internal.h"

/* Lexical coordinates and bounded parsing shared by the explicit proof
 * providers. Each emitted answer carries exact document text, never a
 * synthetic statement masquerading as a source. */
#define NI_WORDS 96u
typedef struct {const char *a,*z;} NiSpan;
typedef struct {NiSpan s;char key[80];} NiWord;
typedef struct {NiWord w[NI_WORDS];size_t n;bool bad;} NiText;
static inline bool ni_empty(NiSpan s){return !s.a||!s.z||s.a>=s.z;}
static inline bool ni_eq(const NiWord*w,const char*s){return w&&!strcmp(w->key,s);}
static inline bool ni_in(const NiWord*w,const char*const*v){for(;*v;v++)if(ni_eq(w,*v))return true;return false;}
#define NI_IS(w,...) ni_in((w),(const char*const[]){__VA_ARGS__,NULL})
static inline bool ni_letter(unsigned char c){return isalnum(c)||c>=128;}
static inline NiSpan ni_union(NiSpan a,NiSpan b){
    if(ni_empty(a))return b;
    if(ni_empty(b))return a;
    return(NiSpan){a.a<b.a?a.a:b.a,a.z>b.z?a.z:b.z};
}
static inline NiSpan ni_str(const char*s){return(NiSpan){s,s?s+strlen(s):NULL};}
static inline NiText ni_tokens(NiSpan s){
    NiText t={0};if(ni_empty(s))return t;
    const char*p=s.a;
    while(p<s.z){
        while(p<s.z&&!ni_letter((unsigned char)*p))p++;
        if(p==s.z)break;
        if(t.n==NI_WORDS){t.bad=true;break;}
        NiWord*w=t.w+t.n++;w->s.a=p;size_t n=0;
        bool number=isdigit((unsigned char)*p)!=0;
        while(p<s.z&&(ni_letter((unsigned char)*p)||
           ((*p=='-'||*p=='\'')&&p+1<s.z&&ni_letter((unsigned char)p[1]))||
           (number&&(*p=='.'||*p==',')&&p+1<s.z&&isdigit((unsigned char)p[1])))){
            if(n+1<sizeof w->key)w->key[n++]=(char)tolower((unsigned char)*p);else t.bad=true;
            p++;
        }
        w->key[n]=0;w->s.z=p;
    }
    return t;
}
static inline NiSpan ni_range(const NiText*t,size_t a,size_t z){
    return(a<z&&z<=t->n)?(NiSpan){t->w[a].s.a,t->w[z-1].s.z}:(NiSpan){0};
}
static inline bool ni_gap(const NiWord*a,const NiWord*b,char c){
    for(const char*p=a->s.z;p<b->s.a;p++)if(*p==c)return true;
    return false;
}
static inline bool ni_punct_between(const NiWord*a,const NiWord*b){
    return ni_gap(a,b,',')||ni_gap(a,b,':')||ni_gap(a,b,'(')||ni_gap(a,b,')');
}
static inline bool ni_det(const NiWord*w){return NI_IS(w,"the","a","an");}
static inline bool ni_be(const NiWord*w){return NI_IS(w,"is","are","am","was","were");}
static inline int ni_tense(const NiWord*w){
    if(NI_IS(w,"was","were","did","had"))return 1;
    if(NI_IS(w,"is","are","am","does","do","has","have"))return 2;
    return 0;
}
static inline bool ni_pron(const NiWord*w){return NI_IS(w,"i","you","he","she","it","we","they","me","him","her","them","my","his","hers","our","their","your","its","someone","something");}
static inline bool ni_prohibited(const NiWord*w){
    return NI_IS(w,"unless","if","would","could","might","should","perhaps","possibly","probably","whether","or","either","said","says","told","claimed","claims","thought","thinks","believed","believes","wanted","hoped","wished","imagined","pretended","seemed","seems","maybe","estimated","approximately","roughly","almost")||
      (ni_eq(w,"may")&&!isupper((unsigned char)*w->s.a))||strstr(w->key,"n't")!=NULL;
}
static inline bool ni_clean(const NiText*t,bool allow_negative){
    if(t->bad||!t->n)return false;
    for(size_t j=0;j<t->n;j++)if(ni_prohibited(t->w+j)||(!allow_negative&&NI_IS(t->w+j,"not","never","no","neither")))return false;
    return true;
}
static inline bool ni_quoted(NiSpan s){
    if(ni_empty(s))return false;
    for(const char*p=s.a;p<s.z;p++)if(*p=='"'||((size_t)(s.z-p)>=3&&(!strncmp(p,"“",3)||!strncmp(p,"”",3))))return true;
    return false;
}
static inline bool ni_next(const char**cursor,NiSpan*out){
    const char*a=*cursor;
    while(*a&&isspace((unsigned char)*a))a++;
    if(!*a){*cursor=a;return false;}
    const char*p=a;bool quote=false;
    while(*p){
        if(*p=='"'){quote=!quote;p++;continue;}
        if(!strncmp(p,"“",3)){quote=true;p+=3;continue;}
        if(!strncmp(p,"”",3)){quote=false;p+=3;continue;}
        if(quote){p++;continue;}
        if(*p=='!'||*p=='?'||*p=='\n'||*p==';')break;
        if(*p=='.'){
            if(p>a&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)p[1])){p++;continue;}
            const char*q=p;while(q>a&&isalpha((unsigned char)q[-1]))q--;
            if((p-q==1&&isupper((unsigned char)*q))||(p-q==2&&(!strncmp(q,"Mr",2)||!strncmp(q,"Ms",2)||!strncmp(q,"Dr",2)))||(p-q==3&&(!strncmp(q,"Mrs",3)||!strncmp(q,"Jan",3)||!strncmp(q,"Feb",3)||!strncmp(q,"Mar",3)||!strncmp(q,"Apr",3)||!strncmp(q,"Jun",3)||!strncmp(q,"Jul",3)||!strncmp(q,"Aug",3)||!strncmp(q,"Sep",3)||!strncmp(q,"Oct",3)||!strncmp(q,"Nov",3)||!strncmp(q,"Dec",3)))){p++;continue;}
            break;
        }
        p++;
    }
    *out=(NiSpan){a,p};*cursor=*p?p+1:p;return true;
}
static inline bool ni_same(NiSpan a,NiSpan b){
    if(ni_empty(a)||ni_empty(b))return false;
    NiText x=ni_tokens(a),y=ni_tokens(b);size_t i=0,j=0;
    while(i<x.n&&ni_det(x.w+i))i++;
    while(j<y.n&&ni_det(y.w+j))j++;
    if(x.bad||y.bad||i==x.n||x.n-i!=y.n-j)return false;
    while(i<x.n)if(strcmp(x.w[i++].key,y.w[j++].key))return false;
    return true;
}
/* Nominal coordinates intentionally exclude unbound pronouns, conjunctions,
 * modifiers that change the target's quantificational scope, and clauses. */
static inline bool ni_nominal(NiSpan s){
    NiText t=ni_tokens(s);if(!t.n||t.bad||t.n>10)return false;
    if(ni_det(t.w+t.n-1))return false;
    for(size_t j=0;j<t.n;j++)if(ni_pron(t.w+j)||ni_be(t.w+j)||NI_IS(t.w+j,"and","or","but","who","which","when","where","why","that","because","than","some","any","all","every","each","no","not","never","to","from","with","at","on","in","for","by","if","then","as")||ni_prohibited(t.w+j))return false;
    return true;
}
static inline bool ni_word_number(const NiWord*w,long double*out){
    static const char*const numbers[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty"};
    for(size_t j=0;j<sizeof numbers/sizeof *numbers;j++)if(ni_eq(w,numbers[j])){*out=(long double)j;return true;}
    if(!isdigit((unsigned char)w->key[0]))return false;
    char raw[80];size_t n=0;
    for(size_t j=0;w->key[j];j++)if(w->key[j]!=',')raw[n++]=w->key[j];
    raw[n]=0;char*z=NULL;long double v=strtold(raw,&z);
    if(!z||*z||!isfinite(v)||v<0||v>1.0e15L)return false;
    *out=v;return true;
}
static inline bool ni_read_number(const NiText*t,size_t a,size_t z,long double*out,size_t*next){
    if(a>=z)return false;
    long double v;
    if(ni_word_number(t->w+a,&v)){
        *out=v;*next=a+1;
        if(v==20&&a+1<z){
            long double term;
            if(ni_word_number(t->w+a+1,&term)&&term>=1&&term<=9){*out=v+term;*next=a+2;return true;}
        }
        if(a+1<z&&NI_IS(t->w+a+1,"hundred","thousand","million")){
            v*=ni_eq(t->w+a+1,"hundred")?100.L:ni_eq(t->w+a+1,"thousand")?1000.L:1000000.L;
            if(a+2<z){long double tail;if(ni_word_number(t->w+a+2,&tail)&&tail<100){v+=tail;*next=a+3;}else *next=a+2;}
            else *next=a+2;
            *out=v;
        }
        return true;
    }
    static const char*const tens[]={"twenty","thirty","forty","fifty","sixty","seventy","eighty","ninety"};
    for(size_t j=0;j<8;j++){
        size_t n=strlen(tens[j]);const char*s=t->w[a].key;
        if(!strcmp(s,tens[j])||(!strncmp(s,tens[j],n)&&s[n]=='-')){
            *out=(long double)(j+2)*10;*next=a+1;long double unit;
            if(s[n]=='-'){
                NiWord w={0};snprintf(w.key,sizeof w.key,"%s",s+n+1);
                if(!ni_word_number(&w,&unit)||unit<1||unit>9)return false;
                *out+=unit;
            }
            else if(a+1<z&&ni_word_number(t->w+a+1,&unit)&&unit>=1&&unit<=9){*out+=unit;*next=a+2;}
            return true;
        }
    }
    return false;
}
static inline bool ni_noun_same(NiSpan a,NiSpan b){
    if(ni_same(a,b))return true;
    NiText x=ni_tokens(a),y=ni_tokens(b);size_t i=0,j=0;
    while(i<x.n&&ni_det(x.w+i))i++;
    while(j<y.n&&ni_det(y.w+j))j++;
    if(x.bad||y.bad||i==x.n||x.n-i!=y.n-j)return false;
    for(;i+1<x.n;i++,j++)if(strcmp(x.w[i].key,y.w[j].key))return false;
    return lexical_noun_equal(x.w[i].key,y.w[j].key);
}
static inline bool ni_verb(const Knowledge*k,const NiWord*w,unsigned forms,char out[80]){
    if(!w||ni_pron(w)||ni_be(w))return false;
    LexVerbs v={0};LexVerb pick={0};
    if(!lexical_verbs(k,w->key,&v)||v.limited||!lexical_select(&v,forms,NULL,&pick)||!pick.known)return false;
    snprintf(out,80,"%s",pick.lemma);return true;
}
static inline bool ni_answer(Evidence*out,const char*value,NiSpan proof,const char*label,const char*version){
    if(ni_empty(proof)||!value||!*value)return true;
    char*s=chat_slice(proof.a,(size_t)(proof.z-proof.a));
    if(!s)return false;
    bool ok=evidence_add(out,value,label,s,version);free(s);return ok;
}
static inline bool ni_answer_span(Evidence*out,NiSpan value,NiSpan proof,const char*label,const char*version){
    if(ni_empty(value))return true;
    char*s=chat_slice(value.a,(size_t)(value.z-value.a));if(!s)return false;
    bool ok=ni_answer(out,s,proof,label,version);free(s);return ok;
}
static inline bool ni_answer_number(Evidence*out,long double value,const char*unit,NiSpan proof,const char*label,const char*version){
    char raw[160];int n=snprintf(raw,sizeof raw,"%.15Lg%s%s",value,unit&&*unit?" ":"",unit?unit:"");
    if(n<0||(size_t)n>=sizeof raw)return false;
    return ni_answer(out,raw,proof,label,version);
}
static inline bool ni_polar(Evidence*out,int value,NiSpan proof,const char*label,const char*version,bool*polar){
    if(!value)return true;
    bool ok=ni_answer(out,value>0?"一致":"反証",proof,label,version);if(ok&&out->n)*polar=true;return ok;
}
/* Do not leak statements inside quotations that span multiple sentences. */
static inline bool ni_safe_source(const char*body,const char*q){
    if(!body||!q||strlen(body)>CHAT_DOCUMENT_MAX||strlen(q)>CHAT_QUERY_MAX)return false;
    if(!chat_is_english(q))return false;
    return true;
}
#endif
