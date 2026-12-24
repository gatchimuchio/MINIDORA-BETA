/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 資料内の数量座標を合成する。表層の疑問文を二つの独立した
 * 数量要求に分解し、既存の読解機構から供給された根拠だけを
 * 演算する。採否は通常のHDS判断境界に委ねる。 */
typedef enum {
    数量差, 数量合計, 数量比較大, 数量比較小
} QuantityOperation;
typedef struct {
    QuantityOperation op;
    bool fewer;
    char *noun,*actor[2],*verb;
    const char *aux;
} QuantityRequest;
typedef struct {const char *a,*z;} Word;
static void quantity_request_free(QuantityRequest *r){
    free(r->noun);free(r->actor[0]);free(r->actor[1]);free(r->verb);
}
static bool word_is(Word w,const char *s){
    size_t n=strlen(s);if((size_t)(w.z-w.a)!=n)return false;
    for(size_t j=0;j<n;j++)if(tolower((unsigned char)w.a[j])!=tolower((unsigned char)s[j]))return false;
    return true;
}
static size_t tokenize(const char *s,Word *w,size_t cap){
    size_t n=0;
    while(*s){
        if(isspace((unsigned char)*s)){s++;continue;}
        if(n==cap)return cap;
        const char *a=s++;
        if(isalnum((unsigned char)*a)||((unsigned char)*a>=128)){
            while(isalnum((unsigned char)*s)||(unsigned char)*s>=128||*s=='\''||*s=='-')s++;
        }
        w[n++]=(Word){a,s};
    }
    return n;
}
static bool auxiliary(Word w){return word_is(w,"did")||word_is(w,"does")||word_is(w,"do");}
static bool span_safe(const Word *w,size_t a,size_t z){
    if(a>=z||z-a>12)return false;
    for(size_t i=a;i<z;i++){
        if(!isalnum((unsigned char)*w[i].a)&&(unsigned char)*w[i].a<128)return false;
        static const char *const excluded[]={"not","never","or","and","than","if","unless","who","which","what","how","he","she","they","it","him","her","them","his","their","its","my","our","your","both","all","each"};
        for(size_t j=0;j<sizeof excluded/sizeof *excluded;j++)if(word_is(w[i],excluded[j]))return false;
    }
    return true;
}
static char *words(const Word *w,size_t a,size_t z){return chat_slice(w[a].a,(size_t)(w[z-1].z-w[a].a));}
static bool bind(QuantityRequest *r,const Word *w,size_t na,size_t nz,size_t a,size_t az,size_t b,size_t bz){
    if(!span_safe(w,na,nz)||!span_safe(w,a,az)||!span_safe(w,b,bz))return true;
    r->noun=words(w,na,nz);r->actor[0]=words(w,a,az);r->actor[1]=words(w,b,bz);
    return r->noun&&r->actor[0]&&r->actor[1];
}
static bool parse(const Knowledge *k,const char *question,QuantityRequest *r){
    Word w[80];size_t n=tokenize(question,w,80);
    if(n==80||n<7)return true;
    if(word_is(w[n-1],"?"))n--;else return true;
    if(word_is(w[0],"how")&&word_is(w[1],"many")){
        bool diff=word_is(w[2],"more")||word_is(w[2],"fewer")||word_is(w[2],"less");
        size_t na=diff?3:2,ax=na;
        while(ax<n&&!auxiliary(w[ax]))ax++;
        if(ax>=n||ax==na)return true;
        r->aux=word_is(w[ax],"did")?"did":word_is(w[ax],"does")?"does":"do";
        if(diff){
            size_t sep=ax+1;while(sep<n&&!word_is(w[sep],"than"))sep++;
            if(sep<=ax+2||sep+1>=n)return true;
            size_t v=sep-1;
            r->op=数量差;r->fewer=!word_is(w[2],"more");
            if(!bind(r,w,na,ax,ax+1,v,sep+1,n))return false;
            if(r->noun)r->verb=words(w,v,v+1);
        }else{
            if(n<ax+6||!word_is(w[n-2],"in")||!word_is(w[n-1],"total"))return true;
            size_t sep=ax+1;while(sep<n-3&&!word_is(w[sep],"and"))sep++;
            if(sep<=ax+1||sep>=n-4)return true;
            size_t v=n-3;
            r->op=数量合計;
            if(!bind(r,w,na,ax,ax+1,sep,sep+1,v))return false;
            if(r->noun)r->verb=words(w,v,v+1);
        }
        return !r->noun||r->verb!=NULL;
    }
    if(!word_is(w[0],"who")&&!word_is(w[0],"which"))return true;
    size_t v=word_is(w[0],"who")?1:2;
    if(v+3>=n)return true;
    if(!word_is(w[v+1],"more")&&!word_is(w[v+1],"fewer")&&!word_is(w[v+1],"less"))return true;
    size_t comma=v+2;while(comma<n&&!word_is(w[comma],","))comma++;
    if(comma==v+2||comma>=n)return true;
    size_t sep=comma+1;while(sep<n&&!word_is(w[sep],"or"))sep++;
    if(sep<=comma+1||sep+1>=n)return true;
    r->op=word_is(w[v+1],"more")?数量比較大:数量比較小;
    if(!bind(r,w,v+2,comma,comma+1,sep,sep+1,n))return false;
    if(!r->noun)return true;
    char *surface=words(w,v,v+1);if(!surface)return false;
    if(chat_equal(surface,"had")||chat_equal(surface,"has")||chat_equal(surface,"have")){
        r->aux=chat_equal(surface,"had")?"did":"does";r->verb=chat_dup("have");
    }else {
        LexVerbs all={0};LexVerb past={0},present={0};
        if(!lexical_verbs(k,surface,&all)){free(surface);return false;}
        bool p=lexical_select(&all,LX_PAST,NULL,&past),q=lexical_select(&all,LX_THIRD|LX_BASE,NULL,&present);
        if(p&&!q){r->aux="did";r->verb=chat_dup(past.lemma);}
        else if(q&&!p){r->aux="does";r->verb=chat_dup(present.lemma);}
    }
    free(surface);return true;
}
static bool quantity(const char *s,uint64_t *v){
    static const char *const small[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty"};
    for(size_t j=0;j<sizeof small/sizeof *small;j++)if(chat_equal(s,small[j])){*v=j;return true;}
    if(!isdigit((unsigned char)*s)||*chat_grouped_integer_end(s))return false;
    uint64_t n=0;for(;*s;s++){if(*s==',')continue;unsigned d=(unsigned)(*s-'0');if(n>(UINT64_MAX-d)/10)return false;n=n*10+d;}
    *v=n;return true;
}
static bool observe(const Knowledge*k,ReadIndex*index,const EventGraph*events,const QuantityRequest*r,size_t j,Evidence*e,uint64_t*v,bool*found){
    *found=false;
    ChatBuf query={0};
    bool ok=cb_fmt(&query,"How many %s %s %s %s?",r->noun,r->aux,r->actor[j],r->verb);
    ReadResult result={0};
    if(ok)ok=reading_index_query(k,index,events,query.s,e,&result);
    if(ok&&!result.conflict&&!result.blocked&&e->n){
        *found=true;
        for(size_t i=0;i<e->n;i++){
            uint64_t value=0;
            if(!quantity(e->e[i].value,&value)||(i&&value!=*v)){*found=false;break;}
            *v=value;
        }
    }
    reading_result_free(&result);free(query.s);return ok;
}
bool reading_quantity_reason(const Knowledge*k,ReadIndex*index,const EventGraph*events,const char*question,Evidence*out){
    QuantityRequest r={0};bool ok=parse(k,question,&r);
    if(!ok||!r.verb||!r.aux||!r.noun||chat_equal(r.actor[0],r.actor[1])){quantity_request_free(&r);return ok;}
    Evidence e[2]={0};uint64_t v[2]={0};bool found[2]={0};
    for(size_t j=0;j<2&&ok;j++)ok=observe(k,index,events,&r,j,&e[j],&v[j],&found[j]);
    if(ok&&found[0]&&found[1]){
        char number[32];const char *value=NULL;
        if(r.op==数量比較大||r.op==数量比較小){
            if(v[0]!=v[1])value=r.actor[(r.op==数量比較大)==(v[0]>v[1])?0:1];
        }else if(r.op==数量合計){
            if(UINT64_MAX-v[0]>=v[1]){snprintf(number,sizeof number,"%llu",(unsigned long long)(v[0]+v[1]));value=number;}
        }else if((r.fewer&&v[1]>=v[0])||(!r.fewer&&v[0]>=v[1])){
            snprintf(number,sizeof number,"%llu",(unsigned long long)(r.fewer?v[1]-v[0]:v[0]-v[1]));value=number;
        }
        if(value){
            ChatBuf proof={0};
            for(size_t j=0;j<2&&ok;j++)for(size_t i=0;i<e[j].n&&ok;i++){
                if(proof.n)ok=cb_add(&proof,"\n");
                if(ok)ok=cb_add(&proof,e[j].e[i].document);
            }
            if(ok)ok=evidence_add(out,value,"提示資料（個別数量座標の合成）",proof.s,"reading-quantity-reason-v1");
            free(proof.s);
        }
    }
    evidence_free(&e[0]);evidence_free(&e[1]);quantity_request_free(&r);return ok;
}

/* 明示的な列挙を数え上げる。修飾された個体を別々に保持し、
 * 対象の種類がすべて一致する場合にだけ要素数を供給する。
 * 単なる単語出現回数や不明な集合の推定は行わない。 */
bool reading_count_enumeration(const Knowledge*k,const char*theme,const char*noun,const char*doc,Evidence*out){
    Word w[80];size_t n=tokenize(theme,w,80);
    if(n<5||n==80)return true;
    size_t a=0,count=0;bool conjunction=false,ok=true,valid=true;
    char *items[16]={0};
    for(size_t z=0;z<=n&&ok&&valid;z++){
        bool comma=z<n&&word_is(w[z],","),and_word=z<n&&word_is(w[z],"and");
        if(z<n&&!comma&&!and_word)continue;
        if(conjunction&&z<n){valid=false;break;}
        if(z<=a+1||count==16||(!word_is(w[a],"a")&&!word_is(w[a],"an")&&!word_is(w[a],"one"))||!span_safe(w,a+1,z)){
            valid=false;break;
        }
        /* The complete nominal head is tried before its last word. */
        char *item=words(w,a+1,z),*head=words(w,z-1,z);
        if(!item||!head){free(item);free(head);ok=false;break;}
        bool descriptive=true;
        static const char *const modifiers[]={"red","blue","green","yellow","white","black","brown","orange","purple","pink","gray","grey","large","small","big","little","long","short","wooden","metal","brass","steel","copper","plastic","first","second","third","fourth"};
        for(size_t m=a+1;m+1<z;m++){
            bool observed=false;
            for(size_t j=0;j<sizeof modifiers/sizeof *modifiers;j++)if(word_is(w[m],modifiers[j]))observed=true;
            if(!observed)descriptive=false;
        }
        bool type=lexical_noun_equal(item,noun)||(descriptive&&lexical_noun_equal(head,noun));
        if(!type&&k->lexicon&&z==a+2){
            LexClassResult classification=LEX_UNOBSERVED;ChatBuf proof={0};
            ok=lexicon_classify(k->lexicon,item,noun,&classification,&proof);
            free(proof.s);type=ok&&classification==LEX_CONFIRMED;
        }
        free(head);
        for(size_t j=0;j<count;j++)if(chat_equal(item,items[j]))type=false;
        if(!type){free(item);valid=false;break;}
        items[count++]=item;
        if(comma&&z+1<n&&word_is(w[z+1],"and")){z++;and_word=true;}
        if(and_word)conjunction=true;
        a=z+1;
    }
    if(ok&&valid&&conjunction&&count>=2){
        char number[32];snprintf(number,sizeof number,"%zu",count);
        ok=evidence_add(out,number,"提示資料（種類の対応する明示的な個体列挙）",doc,"reading-enumeration-count-v1");
    }
    for(size_t j=0;j<count;j++)free(items[j]);
    return ok;
}
