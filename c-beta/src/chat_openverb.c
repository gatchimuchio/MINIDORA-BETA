/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
static bool at(const char *s,const char *p){while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;}
static bool last(const char *s,const char *p){size_t n=strlen(s),m=strlen(p);return n>=m&&at(s+n-m,p);}
static bool cut(char *s,const char *p){if(!last(s,p))return false;s[strlen(s)-strlen(p)]=0;return true;}
static const char *loc(const char *s,const char *p){for(;*s;s++)if(at(s,p))return s;return NULL;}
void openverb_free(OpenVerb *v){free(v->surface);free(v->identity);*v=(OpenVerb){0};}
bool openverb_is(const char *predicate){return predicate&&at(predicate,"@ov:");}
static bool make(OpenVerb *v,const char *kind,const char *prefix,const char *word,size_t n,const char *tail){
    ChatBuf wordbuf={0},id={0};cb_addn(&wordbuf,word,n);if(tail)cb_add(&wordbuf,tail);
    v->surface=cb_take(&wordbuf);if(!v->surface)return false;
    cb_fmt(&id,"@ov:%s:%s",prefix,v->surface);v->identity=cb_take(&id);
    if(!v->identity){openverb_free(v);return false;}
    v->alias=(Alias){(char*)kind,v->surface,v->identity};return true;
}
/* Explicit Sino-Japanese / loanword nominal + する is productive. Avoid
 * guessing arbitrary hiragana stems or treating a nominal as a verb. */
static bool nominal_stem(const char *a,const char *b){
    size_t n=0;while(a<b){
        const unsigned char *u=(const unsigned char*)a;
        if(b-a<3||u[0]<0xe3||u[0]>0xe9)return false;
        unsigned cp=((unsigned)(u[0]&15)<<12)|((unsigned)(u[1]&63)<<6)|(unsigned)(u[2]&63);
        if(!((cp>=0x3400&&cp<=0x9fff)||(cp>=0x30a1&&cp<=0x30ff)))return false;
        a+=3;n++;
    }return n>=2&&n<=40;
}
static bool raw_ja_verb(const char *p,const char *end){
    bool ideograph=false;
    for(const char *a=p;a<end;){
        const unsigned char *u=(const unsigned char*)a;
        if(end-a<3||u[0]<0xe3||u[0]>0xe9)return false;
        unsigned cp=((unsigned)(u[0]&15)<<12)|((unsigned)(u[1]&63)<<6)|(unsigned)(u[2]&63);
        if((cp>=0x3400&&cp<=0x9fff)||(cp>=0x30a1&&cp<=0x30ff))ideograph=true;
        else if(cp<0x3041||cp>0x3096)return false;
        a+=3;
    }
    return ideograph;
}
static bool ja(char *s,OpenVerb *v){
    const char *const endings[]={"しませんでした","しなかった","しました","しません","します","しない","した","する"};
    const char *end=NULL;for(size_t i=0;i<sizeof(endings)/sizeof(*endings);i++)if(last(s,endings[i])){end=s+strlen(s)-strlen(endings[i]);break;}
    const char *start=NULL;const char *const particles[]={"を","に","で","から","へ","が","は","いつ","なぜ"};
    if(end){
        for(const char *p=s;p<end;){size_t step=(unsigned char)*p<128?1:(unsigned char)*p<224?2:(unsigned char)*p<240?3:4;
            for(size_t i=0;i<sizeof(particles)/sizeof(*particles);i++){size_t n=strlen(particles[i]);if(p>s&&p+n<end&&at(p,particles[i])&&nominal_stem(p+n,end))start=p+n;}
            p+=step;
        }
        if(start&&(loc(s,"は")||loc(s,"が"))&&(loc(s,"を")||loc(s,"に")||loc(s,"で")||loc(s,"から")||loc(s,"いつ")||loc(s,"なぜ")))
            return make(v,"verb-ja-vs","ja",start,(size_t)(end-start),"する");
    }
    /* Arbitrary unknown conjugated verbs: keep exact surface identity, not
       a guessed dictionary form. Only explicit role-bound clauses qualify. */
    if(!loc(s,"を")&&!(loc(s,"いつ")||loc(s,"なぜ")))return false;
    if(!loc(s,"は")&&!loc(s,"が"))return false;
    const char *const past[]={"いた","いだ","った","んだ","した","た"},*const present[]={"る","く","ぐ","す","つ","ぬ","ぶ","む","う"};
    bool ispast=false,isverb=false;
    if(last(s,"かった")||last(s,"なかった")||last(s,"ていた")||last(s,"ている")||last(s,"たい"))return false;
    for(size_t i=0;i<sizeof(past)/sizeof(*past);i++)if(last(s,past[i])){ispast=true;isverb=true;break;}
    for(size_t i=0;!isverb&&i<sizeof(present)/sizeof(*present);i++)if(last(s,present[i]))isverb=true;
    if(!isverb)return false;
    const char *finish=s+strlen(s);start=NULL;
    for(const char *p=s;p<finish;){size_t step=(unsigned char)*p<128?1:(unsigned char)*p<224?2:(unsigned char)*p<240?3:4;
        for(size_t i=0;i<sizeof(particles)/sizeof(*particles);i++){
            size_t n=strlen(particles[i]);if(p>s&&p+n<finish&&at(p,particles[i]))start=p+n;
        }p+=step;
    }
    if(!start||finish-start<6||finish-start>120||!raw_ja_verb(start,finish))return false;
    return make(v,ispast?"verb-ja-open-past":"verb-ja-open","ja-surface",start,(size_t)(finish-start),NULL);
}
static bool alpha_word(const char *a,const char *b){if(b-a<2||b-a>64)return false;for(;a<b;a++)if(!isalpha((unsigned char)*a))return false;return true;}
static bool proper(const char *a,const char *b){
    if(a>=b)return false;
    if(isupper((unsigned char)*a)){for(const char *p=a;p<b;p++)if(!isalnum((unsigned char)*p)&&*p!='-'&&*p!='_')return false;return true;}
    size_t n=(size_t)(b-a);const char *const pronouns[]={"i","you","he","she","we","they","it"};
    for(size_t i=0;i<sizeof(pronouns)/sizeof(*pronouns);i++)if(strlen(pronouns[i])==n&&at(a,pronouns[i]))return true;
    return false;
}
static const char *wordend(const char *s){while(*s&&*s!=' ')s++;return s;}
static const char *space(const char *s){while(*s==' ')s++;return s;}
static bool en(char *s,OpenVerb *v){
    const char *p=s;bool wh=false,agent=false,aux=false,negative=false,modal=false;
    const char *const q[]={"who ","what ","where ","when ","why ","whom "};
    for(size_t i=0;i<6;i++)if(at(p,q[i])){wh=true;agent=i==0;p+=strlen(q[i]);break;}
    const char *const a[]={"did ","does ","do ","will ","can ","could ","would ","should ","may ","might "};
    for(size_t i=0;i<10;i++)if(at(p,a[i])){aux=true;modal=i>=4;p+=strlen(a[i]);break;}
    if(modal)return false;
    if(!agent||aux){
        const char *z=wordend(p);if(!proper(p,z)||!*z)return false;p=space(z);
        /* Allow proper names with multiple words but stop at auxiliaries. */
        while(isupper((unsigned char)*p)){z=wordend(p);if(!*z||!proper(p,z))return false;p=space(z);}
    }
    /* An explicitly auxiliary-marked predicate supplies a base form. */
    const char *const ta[]={"did not ","does not ","do not ","will not ","will "};
    for(size_t i=0;i<5;i++)if(at(p,ta[i])){aux=true;negative=i<4;p+=strlen(ta[i]);break;}
    (void)negative;
    const char *z=wordend(p);if(!alpha_word(p,z))return false;
    if(!*z&&!wh)return false;
    char *token=chat_slice(p,(size_t)(z-p));if(!token)return false;
    /* Reject auxiliary, copular, quantifier, connective and metalinguistic
       words. Open lexical inference is not a replacement for those grammars. */
    const char *const block[]={"is","are","was","were","am","be","been","being","has","have","had","did","do","does","will","would","can","could","should","might","may","must","not","never","always","only","also","and","or","if","then","that","this","the","a","an","to","from","in","on","at","with","about","think","feel","want","need","mean","means","said","say","says","know","believe","believes","like","prefer","agree","suppose"};
    bool valid=true;for(size_t i=0;i<sizeof(block)/sizeof(*block);i++)if(chat_equal(token,block[i]))valid=false;
    if(!valid){free(token);return false;}
    /* Without an explicit auxiliary, require an inflected regular past or
       third-person shape and an overt object. Do not guess a bare noun. */
    const char *kind=NULL,*id=NULL;
    if(aux){kind="verb-en";id="en-base";}
    else if(last(token,"ed")&&strlen(token)>4){kind="verb-en-past";id="en-past";}
    else if(last(token,"s")&&strlen(token)>3&&*z&&!at(space(z),"is ")&&!at(space(z),"are ")&&!at(space(z),"was ")&&!at(space(z),"were ")){kind="verb-en";id="en-third";}
    else {free(token);return false;}
    bool ok=make(v,kind,id,token,strlen(token),NULL);free(token);return ok;
}
bool openverb_candidate(const char *input,bool english,OpenVerb *v){
    *v=(OpenVerb){0};
    if(!input||strlen(input)>CHAT_QUERY_MAX||strpbrk(input,"\r\n:;\"")||chat_contains(input,"「")||chat_contains(input,"『"))return false;
    const char *const unsafe[]={"もし","なら","と思","と考え","かもしれ","べき","予定","ので","ために","けれど","しかし"," and "," or "," if "," because "," although "," but "," probably "," possibly "," perhaps "," said "," says "};
    for(size_t i=0;i<sizeof(unsafe)/sizeof(*unsafe);i++)if(loc(input,unsafe[i]))return false;
    char *s=chat_trim(input);if(!s)return false;
    cut(s,"?");cut(s,"？");cut(s,"。");cut(s,".");cut(s,"!");cut(s,"！");
    if(!english){cut(s,"か");cut(s,"ね");cut(s,"よ");}
    bool ok=english?en(s,v):ja(s,v);free(s);return ok;
}
static bool reg_past(const char *base,const char *past){
    const size_t n=strlen(base),m=strlen(past);if(n<2)return false;
    if(last(base,"e")&&m==n+1&&at(past,base)&&last(past,"d"))return true;
    if(m==n+2&&at(past,base)&&last(past,"ed"))return true;
    if(last(base,"y")&&n>2&&!strchr("aeiouAEIOU",base[n-2])&&m==n+2&&last(past,"ied")){
        for(size_t i=0;i<n-1;i++)if(tolower((unsigned char)base[i])!=tolower((unsigned char)past[i]))return false;
        return true;
    }
    /* Final-consonant doubling: permit only the observed inflection, not
       reverse stemming of unrelated words. */
    if(n>=3&&m==n+3&&at(past,base)&&tolower((unsigned char)past[n])==tolower((unsigned char)base[n-1])&&last(past,"ed")&&strchr("aeiouAEIOU",base[n-2])&&!strchr("aeiouAEIOUwyxWYX",base[n-1]))return true;
    return false;
}
static bool reg_third(const char *base,const char *third){
    size_t n=strlen(base),m=strlen(third);
    if(n<2)return false;
    if(m==n+1&&at(third,base)&&last(third,"s"))return true;
    if(m==n+2&&at(third,base)&&last(third,"es")&&(last(base,"s")||last(base,"sh")||last(base,"ch")||last(base,"x")||last(base,"z")||last(base,"o")))return true;
    if(n>2&&last(base,"y")&&!strchr("aeiouAEIOU",base[n-2])&&m==n+2&&last(third,"ies")){
        for(size_t i=0;i<n-1;i++)if(tolower((unsigned char)base[i])!=tolower((unsigned char)third[i]))return false;
        return true;
    }return false;
}
bool openverb_identity(const char *a,const char *b){
    if(!a||!b)return false;
    if(chat_equal(a,b))return true;
    const char *base="@ov:en-base:",*past="@ov:en-past:";
    if(at(a,base)&&at(b,past))return reg_past(a+strlen(base),b+strlen(past));
    if(at(b,base)&&at(a,past))return reg_past(b+strlen(base),a+strlen(past));
    const char *third="@ov:en-third:";
    if(at(a,base)&&at(b,third))return reg_third(a+strlen(base),b+strlen(third));
    if(at(b,base)&&at(a,third))return reg_third(b+strlen(base),a+strlen(third));
    return false;
}
