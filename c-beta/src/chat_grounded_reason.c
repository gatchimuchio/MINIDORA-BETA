/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 文の根拠を読解する補助作用。質問の反転を主語・作用・対象へ戻し、
 * 原文の語順・関係を照合する。明示否定、因果接続、選択肢を別々に
 * 扱い、根拠を通常の判断境界へ供給する。 */
#define GR_WORDS 384u
#define GR_QUESTION 96u
typedef struct { const char *a,*z; char text[64]; } GrWord;
typedef struct { const char *a,*z; } GrSpan;
typedef struct { bool yes,no; GrSpan positive,negative; } GrPolarity;
typedef struct { const char *name,*base; } GrAuxAlias;
static const GrAuxAlias gr_negaux[]={
    {"isn't","is"},{"aren't","are"},{"wasn't","was"},{"weren't","were"},
    {"don't","do"},{"doesn't","does"},{"didn't","did"},{"hasn't","has"},{"haven't","have"},{"hadn't","had"},
    {"can't","can"},{"cannot","can"},{"couldn't","could"},{"won't","will"},{"wouldn't","would"},
    {"shouldn't","should"},{"mustn't","must"},{"mayn't","may"},{"mightn't","might"}
};
static bool gr_eq(const GrWord*w,const char*s){return !strcmp(w->text,s);}
static bool gr_one(const GrWord*w,const char*const*v,size_t n){for(size_t i=0;i<n;i++)if(gr_eq(w,v[i]))return true;return false;}
#define GR_IS(w,...) gr_one((w),(const char *const[]){__VA_ARGS__},sizeof((const char *const[]){__VA_ARGS__})/sizeof(char *))
static bool gr_punctuation(const GrWord*w){return w->text[0]&&!w->text[1]&&!isalnum((unsigned char)w->text[0]);}
static size_t gr_words(GrSpan span,GrWord*w,size_t cap){
    size_t n=0;const char *p=span.a;
    while(p<span.z){
        unsigned char c=(unsigned char)*p;if(isspace(c)){p++;continue;}
        if(n==cap)return cap;
        GrWord*t=&w[n++];t->a=p;
        if(isalnum(c)||c>=128){
            p++;
            while(p<span.z){
                unsigned char d=(unsigned char)*p;
                if(isalnum(d)||d>=128){p++;continue;}
                if((*p=='\''||*p=='-')&&p+1<span.z&&isalnum((unsigned char)p[1])){p++;continue;}
                break;
            }
        }else p++;
        t->z=p;
        size_t len=(size_t)(p-t->a);
        if(len>=sizeof t->text){t->text[0]=0;continue;}
        for(size_t i=0;i<len;i++)t->text[i]=(char)tolower((unsigned char)t->a[i]);
        t->text[len]=0;
    }
    return n;
}
static GrSpan gr_trim(GrSpan x){
    while(x.a<x.z&&(isspace((unsigned char)*x.a)||strchr(",;:\"''",*x.a)))x.a++;
    while(x.a<x.z&&(isspace((unsigned char)x.z[-1])||strchr(".?!,;:\"'",x.z[-1])))x.z--;
    return x;
}
static bool gr_next_sentence(const char **cursor,GrSpan*out){
    const char*p=*cursor;
    while(*p&&isspace((unsigned char)*p))p++;
    if(!*p){*cursor=p;return false;}
    const char*a=p;
    while(*p){
        if(*p=='\n'||*p=='!'||*p=='?'){p++;break;}
        if(*p=='.'){
            /* Decimal point and internal dotted initial are not boundaries. */
            if(p>a&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)p[1])){p++;continue;}
            if(p[1]&&!isspace((unsigned char)p[1])&&p[1]!='"'&&p[1]!='\''){p++;continue;}
            const char *x=p;while(x>a&&isalpha((unsigned char)x[-1]))x--;
            size_t len=(size_t)(p-x);
            if((len==1&&isupper((unsigned char)*x))||
               (len==2&&(!strncmp(x,"Mr",2)||!strncmp(x,"Ms",2)||!strncmp(x,"Dr",2)))||
               (len==3&&!strncmp(x,"Mrs",3))){p++;continue;}
            p++;while(*p&&(*p=='"'||*p=='\''))p++;break;
        }
        p++;
    }
    *cursor=p;*out=(GrSpan){a,p};return true;
}
static bool gr_article(const GrWord*w){return GR_IS(w,"the","a","an");}
static bool gr_adverb(const GrWord*w){
    return GR_IS(w,"really","actually","just","only","still","already","also","even","directly","straight","immediately","suddenly","very","rather","quite","too","finally","eventually","then");
}
static bool gr_negative(const GrWord*w){return GR_IS(w,"not","never","no");}
static bool gr_barrier(const GrWord*w){
    return GR_IS(w,"if","unless","whether","might","may","would","could","perhaps","maybe","possibly","wanted","wants","wish","wished","hope","hoped","planned","plans","tried","tries","claimed","claims","thought","thinks","supposed","imagined","believed","believes","pretended","seemed","appeared");
}
static const char *gr_aux(const GrWord*w,bool*negative){
    *negative=false;
    for(size_t i=0;i<sizeof gr_negaux/sizeof *gr_negaux;i++)if(gr_eq(w,gr_negaux[i].name)){
        *negative=true;return gr_negaux[i].base;
    }
    if(GR_IS(w,"do","does","did","is","are","am","was","were","has","have","had","can","could","will","would","should","must","may","might"))return w->text;
    return NULL;
}
static bool gr_do(const char*s){return !strcmp(s,"do")||!strcmp(s,"does")||!strcmp(s,"did");}
static bool gr_have(const char*s){return !strcmp(s,"has")||!strcmp(s,"have")||!strcmp(s,"had");}
static bool gr_be(const char*s){return !strcmp(s,"is")||!strcmp(s,"are")||!strcmp(s,"am")||!strcmp(s,"was")||!strcmp(s,"were");}
static bool gr_match_word(const Knowledge*k,const GrWord*a,const GrWord*b,bool verbal){
    if(!a->text[0]||!b->text[0])return false;
    if(gr_eq(a,b->text))return true;
    if(gr_punctuation(a)||gr_punctuation(b)||!isalpha((unsigned char)a->text[0])||!isalpha((unsigned char)b->text[0]))return false;
    if(!verbal)return lexical_noun_equal(a->text,b->text);
    LexVerbs av={0},bv={0};
    if(lexical_verbs(k,a->text,&av)&&lexical_verbs(k,b->text,&bv)){
        for(size_t i=0;i<av.count;i++)for(size_t j=0;j<bv.count;j++)if(!strcmp(av.candidates[i].lemma,bv.candidates[j].lemma))return true;
        /* Equal inflection coordinates or exact lexical entailment, not mere synonym-set overlap. */
        if(k->lexicon)for(size_t i=0;i<av.count;i++)for(size_t j=0;j<bv.count;j++){
            const char*x=av.candidates[i].lemma,*y=bv.candidates[j].lemma;
            if(av.count==1&&bv.count==1&&lexicon_verb_entails(k->lexicon,x,y))return true;
        }
    }
    return false;
}
/* Articles are realization details, but prepositions, quantifiers, ownership
 * and argument order must survive. Adverb mobility is allowed only within
 * an otherwise matched proposition. */
static bool gr_align(const Knowledge*k,const GrWord*q,size_t a,size_t z,const GrWord*w,size_t n,size_t *i,bool*neg,bool subject){
    size_t p=*i;
    for(size_t j=a;j<z;j++){
        if(gr_article(q+j))continue;
        if(gr_negative(q+j))continue;
        if(gr_punctuation(q+j))return false;
        while(p<n&&(gr_article(w+p)||(!subject&&gr_adverb(w+p)))&&!gr_eq(w+p,q[j].text))p++;
        if(p<n&&gr_negative(w+p)&&!gr_eq(w+p,q[j].text)){
            if(subject)return false;
            *neg=true;p++;
            while(p<n&&gr_article(w+p))p++;
        }
        if(p<n&&gr_eq(q+j,"any")&&*neg){continue;}
        if(p>=n||!gr_match_word(k,w+p,q+j,false))return false;
        p++;
    }
    *i=p;return true;
}
static bool gr_scope(const GrWord*w,size_t start,size_t at){
    /* A proposition embedded under a conditional/unactualized matrix is
       not evidence for an unqualified event. */
    for(size_t j=start;j<at;j++)if(gr_barrier(w+j)||GR_IS(w+j,"said","says","asked","reported","reports"))return false;
    return true;
}
/* Match inverted question to an explicit source proposition. For each
 * potential subject boundary, verify the exact nominal first, finite
 * predicate second, and all requested complements last. */
static bool gr_proposition(const Knowledge*k,const GrWord*q,size_t nq,const GrWord*w,size_t nw,
                           bool*positive,bool*negative,size_t *end){
    *positive=*negative=false;*end=0;
    if(nq<3||nw<2)return false;
    /* A disjunction does not assert either operand independently. */
    for(size_t j=0;j<nw;j++)if(gr_eq(w+j,"or"))return false;
    bool quote=false,report=false;
    for(size_t j=0;j<nw;j++){
        if(gr_eq(w+j,"\"")||strstr(w[j].text,"“")||strstr(w[j].text,"”"))quote=true;
        if(GR_IS(w+j,"said","says","asked","reported","reports","claimed","claims"))report=true;
    }
    if(quote&&report)return false;
    bool qneg=false;const char*aux=gr_aux(q,&qneg);
    if(!aux)return false;
    /* A still-pronominal subject is not a source identity coordinate.
       The ordinary conversation resolver may supply the bound noun. */
    if(GR_IS(q+1,"he","she","it","they","i","we","you","him","her","them"))return false;
    for(size_t j=1;j<nq;j++)if(gr_negative(q+j))qneg=true;
    bool doq=gr_do(aux),beq=gr_be(aux),haveq=gr_have(aux);
    for(size_t s=2;s<nq;s++){
        if(gr_punctuation(q+s))continue;
        size_t qpred=s;while(qpred<nq&&(gr_negative(q+qpred)||gr_adverb(q+qpred)))qpred++;
        if(qpred>=nq)continue;
        for(size_t a=0;a<nw;a++){
            size_t pred=qpred;
            if(gr_punctuation(w+a))continue;
            if(!gr_scope(w,0,a))continue;
            /* Start the requested subject at a complete coordinate, not
               inside another subject's possessive/object phrase. */
            if(a>0&&(gr_article(w+a-1)||gr_negative(w+a-1)))continue;
            if(a>0&&!gr_punctuation(w+a-1)&&!GR_IS(w+a-1,"and","but","because","since","so","then","however"))continue;
            if(a>0&&!gr_punctuation(w+a-1)&&GR_IS(w+a-1,"of","to","for","with","by","from","at","on","in","about"))continue;
            size_t p=a;bool neg=false;
            if(!gr_align(k,q,1,s,w,nw,&p,&neg,true)||p<=a||p>=nw)continue;
            while(p<nw&&(gr_adverb(w+p)||gr_negative(w+p))){
                if(gr_negative(w+p))neg=true;
                p++;
            }
            if(p>=nw)continue;
            bool aneg=false;const char*as=gr_aux(w+p,&aneg);
            if(doq){
                if(as&&gr_do(as)){
                    if(strcmp(aux,as))continue;
                    neg=neg||aneg;p++;
                    while(p<nw&&(gr_adverb(w+p)||gr_negative(w+p))){if(gr_negative(w+p))neg=true;p++;}
                    if(p>=nw)continue;
                }
                if(!gr_match_word(k,w+p,q+pred,true))continue;
                p++;pred++;
            }else{
                if(!as||strcmp(aux,as)){
                    /* Possession state can be realized with a matching
                       finite have-form. Modal and tense distinctions stay. */
                    if(!(haveq&&as&&gr_have(as)&&!strcmp(aux,as)))continue;
                }
                if(beq&&pred<nq&&GR_IS(q+pred,"been","being")&&p+1>=nw)continue;
                neg=neg||aneg;p++;
            }
            while(p<nw&&(gr_adverb(w+p)||gr_negative(w+p))){if(gr_negative(w+p))neg=true;p++;}
            size_t complement=p;
            bool predicate_neg=neg;
            if(!gr_align(k,q,pred,nq,w,nw,&p,&neg,false)){
                /* An explicitly conjunctive object list licenses each item.
                   A disjunctive list or a new finite clause does not. */
                bool matched=false;
                if(pred<nq&&!GR_IS(q+pred,"at","on","in","from","with","to","for","by","about","before","after")){
                    for(size_t j=complement;j+1<nw;j++){
                        if(GR_IS(w+j,"or","but","because","since",";"))break;
                        if(!gr_eq(w+j,"and"))continue;
                        size_t next=j+1;bool localneg=predicate_neg;
                        if(gr_align(k,q,pred,nq,w,nw,&next,&localneg,false)){
                            p=next;neg=localneg;matched=true;break;
                        }
                    }
                }
                if(!matched)continue;
            }
            if(p<nw&&gr_eq(w+p,"or"))continue;
            /* Do not extract a shorter positive proposition from a
               contrastive "not ...". Negation is recorded separately. */
            if(p<nw&&GR_IS(w+p,"instead")&&p>0&&gr_negative(w+p-1))neg=true;
            if(neg==qneg)*positive=true;else *negative=true;
            if(p>*end)*end=p;
        }
    }
    return *positive||*negative;
}
static size_t gr_q_end(const GrWord*w,size_t n){while(n&&GR_IS(w+n-1,"?",".","!","\"","'"))n--;return n;}
static void gr_observe(const Knowledge*k,const char*body,const GrWord*q,size_t nq,GrPolarity*out){
    const char*cur=body;GrSpan s;
    while(gr_next_sentence(&cur,&s)){
        GrWord w[GR_WORDS];size_t n=gr_words(s,w,GR_WORDS);
        if(n==GR_WORDS||!n)continue;
        n=gr_q_end(w,n);
        /* A quotation containing an explicit question is not assertion. */
        if(s.z>s.a&&s.z[-1]=='?')continue;
        bool pos=false,neg=false;size_t end=0;
        if(gr_proposition(k,q,nq,w,n,&pos,&neg,&end)){
            if(pos&&!out->yes){out->yes=true;out->positive=s;}
            if(neg&&!out->no){out->no=true;out->negative=s;}
        }
    }
}
static bool gr_emit(Evidence*e,const char*value,GrSpan proof,const char*source,const char*version){
    if(!value||proof.z<=proof.a)return true;
    char*p=chat_slice(proof.a,(size_t)(proof.z-proof.a));if(!p)return false;
    bool ok=evidence_add(e,value,source,p,version);free(p);return ok;
}
static bool gr_emit_span(Evidence*e,GrSpan answer,GrSpan proof,const char*source,const char*version){
    answer=gr_trim(answer);
    if(answer.a>=answer.z||answer.z-answer.a>1200)return true;
    char*v=chat_slice(answer.a,(size_t)(answer.z-answer.a));if(!v)return false;
    bool ok=gr_emit(e,v,proof,source,version);free(v);return ok;
}
static bool gr_same_span(GrSpan a,GrSpan b){
    a=gr_trim(a);b=gr_trim(b);if(a.z-a.a!=b.z-b.a)return false;
    for(size_t j=0;j<(size_t)(a.z-a.a);j++)if(tolower((unsigned char)a.a[j])!=tolower((unsigned char)b.a[j]))return false;
    return true;
}
static bool gr_select_span(GrSpan a,GrSpan proof,GrSpan*chosen,GrSpan*used,bool*conflict){
    a=gr_trim(a);if(a.z<=a.a)return false;
    if(!chosen->a){*chosen=a;*used=proof;}else if(!gr_same_span(a,*chosen))*conflict=true;
    return true;
}
static bool gr_match_effect(const Knowledge*k,const GrWord*q,size_t nq,const GrWord*w,size_t n,size_t *used){
    bool pos=false,neg=false;size_t last=0;
    if(!gr_proposition(k,q,nq,w,n,&pos,&neg,&last)||!pos||neg)return false;
    if(used)*used=last;
    return true;
}
/* Explicit relation directions. The cause is not guessed from co-occurrence:
 * connective syntax binds the original effect to a source cause/purpose. */
static bool gr_causal(const Knowledge*k,const char*body,const GrWord*q,size_t nq,bool how,Evidence*e){
    if(nq<3)return true;
    const char*cur=body;GrSpan s,prior={0},answer={0},proof={0};bool conflict=false;
    while(gr_next_sentence(&cur,&s)){
        GrWord w[GR_WORDS];size_t n=gr_words(s,w,GR_WORDS);
        if(n==GR_WORDS||n<3){prior=s;continue;}
        n=gr_q_end(w,n);
        for(size_t j=0;j<n;j++){
            size_t width=0;bool cause_after=false,effect_after=false,purpose=false;
            if(!how&&GR_IS(w+j,"because","since")){width=1;cause_after=true;if(j+1<n&&gr_eq(w+j+1,"of"))width++;}
            else if(!how&&j+1<n&&((gr_eq(w+j,"due")&&gr_eq(w+j+1,"to"))||(gr_eq(w+j,"owing")&&gr_eq(w+j+1,"to")))){width=2;cause_after=true;}
            else if(!how&&GR_IS(w+j,"so","therefore","thus","hence")){
                width=1;
                if(j+1<n&&gr_eq(w+j+1,"that")&&gr_eq(w+j,"so")){width=2;purpose=true;}
                else effect_after=true;
            }
            else if(!how&&j+2<n&&gr_eq(w+j,"in")&&gr_eq(w+j+1,"order")&&gr_eq(w+j+2,"to")){width=3;purpose=true;}
            else if(how&&gr_eq(w+j,"by")&&j+1<n&&lexical_verb_known(k,w[j+1].text,LX_ING)){width=1;purpose=true;}
            else if(how&&gr_eq(w+j,"using")){width=1;purpose=true;}
            if(!width||j+width>=n)continue;
            if(cause_after||purpose){
                if(j>0&&gr_match_effect(k,q,nq,w,j,NULL)){
                    GrSpan a={w[j+width].a,w[n-1].z};
                    if(how&&gr_eq(w+j,"using"))a.a=w[j].a;
                    gr_select_span(a,s,&answer,&proof,&conflict);
                }else if(cause_after&&j==0){
                    for(size_t i=j+width;i+1<n;i++)if(gr_eq(w+i,",")){
                        if(gr_match_effect(k,q,nq,w+i+1,n-i-1,NULL))
                            gr_select_span((GrSpan){w[j+width].a,w[i-1].z},s,&answer,&proof,&conflict);
                        break;
                    }
                }
            }else if(effect_after){
                size_t a=j+width;while(a<n&&gr_eq(w+a,","))a++;
                if(a<n&&gr_match_effect(k,q,nq,w+a,n-a,NULL)){
                    if(j)gr_select_span((GrSpan){w[0].a,w[j-1].z},s,&answer,&proof,&conflict);
                    else if(prior.a)gr_select_span(prior,(GrSpan){prior.a,s.z},&answer,&proof,&conflict);
                }
            }
        }
        /* Infinitival purpose only after the requested event and with a
           finite source assertion before it, not a requested destination. */
        if(!how){
            size_t used=0;
            if(gr_match_effect(k,q,nq,w,n,&used)&&used+1<n&&gr_eq(w+used,"to")&&
               lexical_verb_known(k,w[used+1].text,LX_BASE)){
                gr_select_span((GrSpan){w[used].a,w[n-1].z},s,&answer,&proof,&conflict);
            }
        }
        prior=s;
    }
    if(answer.a&&!conflict)return gr_emit_span(e,answer,proof,"提示資料（明示因果・目的座標）","reading-grounded-causal-v1");
    return true;
}
static size_t gr_significant(const GrWord*w,size_t a,size_t z){size_t n=0;for(size_t i=a;i<z;i++)if(!gr_article(w+i)&&!gr_punctuation(w+i))n++;return n;}
static bool gr_choice(const Knowledge*k,const char*body,const GrWord*q,size_t n,Evidence*e){
    size_t join=SIZE_MAX;
    for(size_t j=1;j<n;j++)if(gr_eq(q+j,"or")){if(join!=SIZE_MAX)return true;join=j;}
    if(join==SIZE_MAX||join<3||join+1>=n)return true;
    GrSpan chosen={0},proof={0};bool conflict=false;
    bool qneg=false;
    if(gr_aux(q,&qneg)&&!qneg){
        size_t rightn=gr_significant(q,join+1,n);
        if(!rightn||rightn>12)return true;
        /* Keep the common subject/predicate; vary the two proposed
           operand spans. An exact source assertion must bind one. */
        for(size_t start=2;start<join;start++){
            size_t leftn=gr_significant(q,start,join);
            if(leftn!=rightn||!leftn||join-start+1>12)continue;
            if(start>2&&gr_article(q+start-1))continue;
            GrWord right[GR_QUESTION];size_t nr=start+n-join-1;if(nr>=GR_QUESTION)continue;
            memcpy(right,q,start*sizeof(*q));memcpy(right+start,q+join+1,(n-join-1)*sizeof(*q));
            GrPolarity l={0},r={0};
            gr_observe(k,body,q,join,&l);gr_observe(k,body,right,nr,&r);
            if(l.yes&&!l.no&&!r.yes)gr_select_span((GrSpan){q[start].a,q[join-1].z},l.positive,&chosen,&proof,&conflict);
            else if(r.yes&&!r.no&&!l.yes)gr_select_span((GrSpan){q[join+1].a,q[n-1].z},r.positive,&chosen,&proof,&conflict);
        }
    }else if(GR_IS(q,"who","which","what")){
        /* Subject alternatives following an interrogative comma:
           "Who repaired it, Alice or Bob?" -> two subject propositions. */
        size_t comma=SIZE_MAX;for(size_t j=1;j<join;j++)if(gr_eq(q+j,","))comma=j;
        if(comma==SIZE_MAX||comma<2||comma+1>=join)return true;
        size_t p=gr_eq(q,"who")?1:2;
        if(p>=comma)return true;
        bool x=false;const char*aux=gr_aux(q+p,&x);
        GrPolarity results[2]={{0}};GrSpan options[2]={{q[comma+1].a,q[join-1].z},{q[join+1].a,q[n-1].z}};
        size_t starts[2]={comma+1,join+1},ends[2]={join,n};
        for(size_t j=0;j<2;j++){
            GrWord test[GR_QUESTION];size_t m=0;
            if(aux)test[m++]=q[p];
            else{test[m]=q[p];strcpy(test[m++].text,"did");}
            for(size_t a=starts[j];a<ends[j]&&m<GR_QUESTION;a++)test[m++]=q[a];
            for(size_t a=p+(aux?1:0);a<comma&&m<GR_QUESTION;a++)test[m++]=q[a];
            if(m<GR_QUESTION)gr_observe(k,body,test,m,&results[j]);
        }
        for(size_t j=0;j<2;j++)if(results[j].yes&&!results[j].no&&!results[1-j].yes)
            gr_select_span(options[j],results[j].positive,&chosen,&proof,&conflict);
    }
    if(chosen.a&&!conflict)return gr_emit_span(e,chosen,proof,"提示資料（選択肢の作用・対象照合）","reading-grounded-choice-v1");
    return true;
}
/* Independent exact scalar observations can be composed without assuming
 * that the graph has already recognized each nominal measurement. */
typedef enum {
    GR_AXIS_NONE,GR_AXIS_AGE,GR_AXIS_HEIGHT,GR_AXIS_LENGTH,
    GR_AXIS_WIDTH,GR_AXIS_DEPTH,GR_AXIS_MASS
} GrAxis;
typedef struct {bool found,ambiguous;long double v;const char*unit;GrSpan proof;GrAxis axis;} GrMeasure;
static GrAxis gr_comparative(const GrWord*w,bool*greater){
    *greater=true;
    if(GR_IS(w,"older","younger")){*greater=gr_eq(w,"older");return GR_AXIS_AGE;}
    if(GR_IS(w,"taller","higher","shorter","lower")){*greater=GR_IS(w,"taller","higher");return GR_AXIS_HEIGHT;}
    if(gr_eq(w,"longer"))return GR_AXIS_LENGTH;
    if(GR_IS(w,"wider","narrower")){*greater=gr_eq(w,"wider");return GR_AXIS_WIDTH;}
    if(GR_IS(w,"deeper","shallower")){*greater=gr_eq(w,"deeper");return GR_AXIS_DEPTH;}
    if(GR_IS(w,"heavier","lighter")){*greater=gr_eq(w,"heavier");return GR_AXIS_MASS;}
    return GR_AXIS_NONE;
}
static GrAxis gr_axis(const GrWord*w){
    if(gr_eq(w,"old"))return GR_AXIS_AGE;
    if(GR_IS(w,"tall","high"))return GR_AXIS_HEIGHT;
    if(gr_eq(w,"long"))return GR_AXIS_LENGTH;
    if(gr_eq(w,"wide"))return GR_AXIS_WIDTH;
    if(gr_eq(w,"deep"))return GR_AXIS_DEPTH;
    if(gr_eq(w,"heavy"))return GR_AXIS_MASS;
    return GR_AXIS_NONE;
}
static const char *gr_measure_unit(GrAxis axis,const GrWord*w){
    if(axis==GR_AXIS_AGE){
        if(GR_IS(w,"year","years","yr","yrs"))return "year";
        if(GR_IS(w,"month","months"))return "month";
        if(GR_IS(w,"day","days"))return "day";
        if(GR_IS(w,"week","weeks"))return "week";
        return NULL;
    }
    if(axis==GR_AXIS_MASS){
        if(GR_IS(w,"kg","kilogram","kilograms"))return "kg";
        if(GR_IS(w,"g","gram","grams"))return "g";
        if(GR_IS(w,"lb","lbs","pound","pounds"))return "lb";
        if(GR_IS(w,"tonne","tonnes","t"))return "t";
        return NULL;
    }
    if(GR_IS(w,"mm","millimeter","millimeters","millimetre","millimetres"))return "mm";
    if(GR_IS(w,"cm","centimeter","centimeters","centimetre","centimetres"))return "cm";
    if(GR_IS(w,"m","meter","meters","metre","metres"))return "m";
    if(GR_IS(w,"km","kilometer","kilometers","kilometre","kilometres"))return "km";
    if(GR_IS(w,"in","inch","inches"))return "in";
    if(GR_IS(w,"ft","foot","feet"))return "ft";
    if(GR_IS(w,"mile","miles"))return "mile";
    if(GR_IS(w,"yard","yards"))return "yard";
    return NULL;
}
static bool gr_number(const GrWord*w,size_t a,size_t z,long double*value,size_t*end){
    *end=a;if(a>=z)return false;
    static const char*const names[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty"};
    for(size_t j=0;j<sizeof names/sizeof *names;j++)if(gr_eq(w+a,names[j])){*value=(long double)j;*end=a+1;return true;}
    size_t b=a;const char*p=w[a].a;const char*x=p;
    if(!isdigit((unsigned char)*p))return false;
    while(b+1<z&&w[b].z==w[b+1].a&&
          (gr_eq(w+b+1,".")||gr_eq(w+b+1,",")||isdigit((unsigned char)*w[b+1].a)))b++;
    size_t length=(size_t)(w[b].z-x);if(length>=64)return false;
    char buf[64];size_t m=0;
    for(;p<w[b].z;p++)if(*p!=',')buf[m++]=*p;
    buf[m]=0;char*tail=NULL;long double v=strtold(buf,&tail);
    if(!tail||*tail||!isfinite(v)||v<0)return false;
    *value=v;*end=b+1;return true;
}
static bool gr_same_time(const char*s,const GrWord*w){
    if(!strcmp(s,"is")||!strcmp(s,"are")||!strcmp(s,"am"))return GR_IS(w,"is","are","am");
    if(!strcmp(s,"was")||!strcmp(s,"were"))return GR_IS(w,"was","were");
    return false;
}
static void gr_measure(const Knowledge*k,const char*body,const GrWord*subject,size_t nsub,
                       const char*tense,GrAxis wanted,bool short_axis,GrMeasure*r){
    const char*cur=body;GrSpan s;
    while(gr_next_sentence(&cur,&s)){
        GrWord w[GR_WORDS];size_t n=gr_words(s,w,GR_WORDS);
        if(n==GR_WORDS||n<4)continue;
        n=gr_q_end(w,n);
        bool disjunction=false;for(size_t j=0;j<n;j++)if(gr_eq(w+j,"or"))disjunction=true;
        if(disjunction)continue;
        for(size_t a=0;a<n;a++){
            if(gr_punctuation(w+a)||!gr_scope(w,0,a))continue;
            if(a>0&&!(GR_IS(w+a-1,",",";","and","but")))continue;
            size_t p=a;bool neg=false;
            if(!gr_align(k,subject,0,nsub,w,n,&p,&neg,true)||p<=a||p>=n)continue;
            bool massverb=wanted==GR_AXIS_MASS&&
                ((!strcmp(tense,"was")||!strcmp(tense,"were"))?gr_eq(w+p,"weighed"):GR_IS(w+p,"weighs","weigh"));
            if(!massverb&&!gr_same_time(tense,w+p))continue;
            p++;
            if(p<n&&gr_eq(w+p,"exactly"))p++;
            if(p<n&&gr_negative(w+p)){neg=true;p++;}
            long double v=0;size_t end=0;
            if(!gr_number(w,p,n,&v,&end)||end+1>=n+(massverb?1:0))continue;
            GrAxis axis=massverb?GR_AXIS_MASS:gr_axis(w+end+1);
            if(axis!=wanted&&!(short_axis&&axis==GR_AXIS_LENGTH))continue;
            const char*unit=gr_measure_unit(axis,w+end);
            if(!unit)continue;
            size_t last=end+(massverb?1:2);
            if(last<n&&!GR_IS(w+last,",",";","and","but"))continue;
            if(neg){r->ambiguous=true;continue;}
            if(r->found){
                if(r->axis!=axis||strcmp(r->unit,unit)||r->v!=v)r->ambiguous=true;
            }else{
                r->found=true;r->v=v;r->unit=unit;r->axis=axis;r->proof=s;
            }
        }
    }
}
static bool gr_scalars(const Knowledge*k,const char*body,const GrWord*q,size_t n,Evidence*e,bool*polar){
    size_t a=0,az=0,b=0,bz=n,comp=SIZE_MAX,ti=0;
    bool ispolar=false,neg=false,greater=false;
    GrAxis axis=GR_AXIS_NONE;
    const char*tense=gr_aux(q,&neg);
    if(tense&&gr_be(tense)){
        for(size_t i=2;i+2<n;i++)if((axis=gr_comparative(q+i,&greater))!=GR_AXIS_NONE&&gr_eq(q+i+1,"than")){
            a=1;az=i;b=i+2;comp=i;ispolar=true;break;
        }
    }else if(GR_IS(q,"who","which","what")&&n>=6){
        ti=1;tense=gr_aux(q+ti,&neg);axis=gr_comparative(q+2,&greater);
        if(!tense||!gr_be(tense)||axis==GR_AXIS_NONE)return true;
        comp=2;a=3;if(gr_eq(q+a,","))a++;
        for(size_t j=a+1;j+1<n;j++)if(gr_eq(q+j,"or")){az=j;b=j+1;break;}
    }
    if(comp==SIZE_MAX||a>=az||b>=bz||!tense||axis==GR_AXIS_NONE)return true;
    if(az-a==1&&bz-b==1&&gr_eq(q+a,q[b].text))return true;
    if(GR_IS(q+a,"he","she","it","they","we","you","i")||GR_IS(q+b,"he","she","it","they","we","you","i"))return true;
    GrMeasure x={0},y={0};
    bool short_axis=gr_eq(q+comp,"shorter");
    gr_measure(k,body,q+a,az-a,tense,axis,short_axis,&x);
    gr_measure(k,body,q+b,bz-b,tense,axis,short_axis,&y);
    if(!x.found||!y.found||x.ambiguous||y.ambiguous||x.axis!=y.axis)return true;
    int order=0;
    if(x.axis==GR_AXIS_AGE&&strcmp(x.unit,y.unit))return true;
    if(!quantity_order(x.v,x.unit,y.v,y.unit,&order,NULL,NULL))return true;
    if(!ispolar&&!order)return true;
    bool cmp=greater?order>0:order<0;
    char *answer=NULL;
    if(!ispolar){
        size_t i=cmp?a:b,j=cmp?az:bz;
        answer=chat_slice(q[i].a,(size_t)(q[j-1].z-q[i].a));
        if(!answer)return false;
    }
    char *px=chat_slice(x.proof.a,(size_t)(x.proof.z-x.proof.a)),*py=chat_slice(y.proof.a,(size_t)(y.proof.z-y.proof.a));
    if(!px||!py){free(px);free(py);free(answer);return false;}
    ChatBuf proof={0};bool ok=cb_fmt(&proof,"%s\n%s",px,py)&&
        evidence_add(e,ispolar?((cmp!=neg)?"一致":"反証"):answer,"提示資料（独立数値座標の比較）",proof.s,"reading-grounded-scalar-v1");
    free(px);free(py);free(answer);free(proof.s);
    *polar=ispolar&&ok;return ok;
}
bool reading_grounded_reason(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*polar){
    *polar=false;
    if(!body||!q||!chat_is_english(q)||e->n)return true;
    GrWord w[GR_QUESTION];size_t n=gr_words((GrSpan){q,q+strlen(q)},w,GR_QUESTION);
    if(n==GR_QUESTION||n<3)return true;
    n=gr_q_end(w,n);if(n<3)return true;
    if(!gr_scalars(k,body,w,n,e,polar))return false;
    if(e->n)return true;
    if(gr_eq(w,"why"))return gr_causal(k,body,w+1,n-1,false,e);
    if(gr_eq(w,"how")&&!GR_IS(w+1,"many","much","old","far","long","often","big","tall"))return gr_causal(k,body,w+1,n-1,true,e);
    for(size_t j=1;j<n;j++)if(gr_eq(w+j,"or"))return gr_choice(k,body,w,n,e);
    bool neg=false;if(!gr_aux(w,&neg))return true;
    GrPolarity r={0};gr_observe(k,body,w,n,&r);
    if(r.yes&&r.no)return true; /* competing evidence remains unclosed */
    if(r.yes||r.no){
        *polar=true;
        return gr_emit(e,r.yes?"一致":"反証",r.yes?r.positive:r.negative,
                       "提示資料（主語・述語・対象・否定の照合）","reading-grounded-polar-v1");
    }
    return true;
}
