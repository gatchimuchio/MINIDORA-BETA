/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 原文の明示因果・目的・手段を、質問が求める作用座標へ照合する。
 * 区切りをまたぐ接続表現も扱う。関係のない先行文を原因にしない。 */
#define EX_QMAX 64u
#define EX_SMAX 384u
#define EX_WORDS 180u
typedef struct{const char*a,*z;} EXSpan;
typedef struct{EXSpan span;char key[72],lemma[72];bool cap,number,stop,verb;} EXWord;
typedef struct{EXWord w[EX_WORDS];size_t n;} EXTokens;
typedef enum{EX_NONE,EX_CAUSE,EX_PURPOSE,EX_METHOD,EX_RESULT} EXKind;
typedef struct{EXTokens words;EXKind kind;size_t terms[EX_QMAX],n;bool negative;size_t predicate;} EXQuery;
typedef struct{EXSpan effect,answer,proof;EXKind kind;} EXEdge;
typedef struct{EXSpan value,proof;int rank;bool found,conflict;} EXPick;
static bool ex_eq(const char*a,const char*b){return !strcmp(a,b);}
static bool ex_in(const char*s,const char*const*v){for(size_t i=0;v[i];i++)if(ex_eq(s,v[i]))return true;return false;}
static bool ex_char(unsigned char c){return isalnum(c)||c>=128||c=='\''||c=='-';}
static bool ex_aux(const char*s){static const char*const v[]={"am","is","are","was","were","be","been","do","does","did","have","has","had","will","would","can","could","shall","should","may","might","must",NULL};return ex_in(s,v);}
static bool ex_neg(const char*s){return ex_eq(s,"not")||ex_eq(s,"never")||ex_eq(s,"no")||(strlen(s)>3&&!strcmp(s+strlen(s)-3,"n't"));}
static bool ex_stop(const char*s){
    static const char*const v[]={"a","an","the","who","whom","what","which","why","how","when","where","i","you","he","she","it","they","we","him","her","them","his","its","their","our","this","that","these","those","of","in","on","at","to","from","for","by","with","and","but","or","as","so","because","since","therefore","then","please","according","text","story","passage","article","reason","cause","purpose","result","method","way","make","made","happen","happened","not","never","no",NULL};
    return ex_in(s,v)||ex_aux(s)||ex_neg(s);
}
static bool ex_pron(const char*s){static const char*const v[]={"he","she","it","they","we","i","you","him","her","them","his","its","their",NULL};return ex_in(s,v);}
static EXSpan ex_trim(EXSpan s){while(s.a<s.z&&(isspace((unsigned char)*s.a)||strchr(",;:",*s.a)))s.a++;while(s.z>s.a&&(isspace((unsigned char)s.z[-1])||strchr(".,;:!?",s.z[-1])))s.z--;return s;}
static bool ex_valid(EXSpan s){return s.a&&s.z>s.a;}
static bool ex_same(EXSpan a,EXSpan b){
    if(!ex_valid(a)||!ex_valid(b)||(size_t)(a.z-a.a)!=(size_t)(b.z-b.a))return false;
    for(size_t i=0;i<(size_t)(a.z-a.a);i++)if(tolower((unsigned char)a.a[i])!=tolower((unsigned char)b.a[i]))return false;
    return true;
}
static void ex_lemma(const Knowledge*k,EXWord*w){
    strcpy(w->lemma,w->key);w->verb=false;
    if(w->stop||w->number)return;
    LexVerbs v={0};LexVerb chosen={0};
    if(lexical_verbs(k,w->key,&v)&&lexical_select(&v,LX_BASE|LX_PAST|LX_THIRD|LX_PART|LX_ING,NULL,&chosen)&&chosen.lemma[0]){
        if(strlen(chosen.lemma)<sizeof w->lemma){strcpy(w->lemma,chosen.lemma);w->verb=true;}
    }
}
static EXTokens ex_tokens(const Knowledge*k,EXSpan s,bool lemmas){
    EXTokens t={0};
    const char*p=s.a;
    while(p<s.z&&t.n<EX_WORDS){
        while(p<s.z&&!ex_char((unsigned char)*p))p++;
        if(p==s.z)break;
        EXWord*w=t.w+t.n++;w->span.a=p;w->cap=isupper((unsigned char)*p)!=0;w->number=isdigit((unsigned char)*p)!=0;
        size_t n=0;while(p<s.z&&ex_char((unsigned char)*p)){if(n+1<sizeof w->key)w->key[n++]=(char)tolower((unsigned char)*p);p++;}
        w->span.z=p;w->key[n]=0;w->stop=ex_stop(w->key);if(lemmas)ex_lemma(k,w);else strcpy(w->lemma,w->key);
    }
    return t;
}
static bool ex_match(const EXWord*a,const EXWord*b){
    if(ex_eq(a->key,b->key)||ex_eq(a->lemma,b->lemma))return true;
    if(a->cap||a->number||b->number)return false;
    return lexical_noun_equal(a->key,b->key);
}
static bool ex_query(const Knowledge*k,const char*q,EXQuery*out){
    *out=(EXQuery){0};out->words=ex_tokens(k,(EXSpan){q,q+strlen(q)},true);
    EXTokens*t=&out->words;if(t->n<3||t->n>=EX_QMAX)return false;
    size_t a=0;if(ex_eq(t->w[0].key,"and"))a++;
    if(a>=t->n)return false;
    if(ex_eq(t->w[a].key,"why"))out->kind=EX_CAUSE;
    else if(ex_eq(t->w[a].key,"how")&&a+1<t->n){
        static const char*const exclude[]={"many","much","long","old","far","tall","wide","deep","heavy","often","late","soon","big","large","small","fast","well",NULL};
        if(ex_in(t->w[a+1].key,exclude))return false;
        out->kind=EX_METHOD;
    }else if(ex_eq(t->w[a].key,"what")){
        for(size_t j=a+1;j<t->n;j++){
            const char*s=t->w[j].key;
            if(ex_eq(s,"reason")||ex_eq(s,"cause")||ex_eq(s,"caused")||ex_eq(s,"made")){out->kind=EX_CAUSE;break;}
            if(ex_eq(s,"purpose")||ex_eq(s,"goal")){out->kind=EX_PURPOSE;break;}
            if(ex_eq(s,"result")||ex_eq(s,"consequence")||ex_eq(s,"effect")){out->kind=EX_RESULT;break;}
            if(ex_eq(s,"method")||ex_eq(s,"means")){out->kind=EX_METHOD;break;}
        }
    }
    if(out->kind==EX_NONE)return false;
    out->predicate=SIZE_MAX;
    for(size_t j=a+1;j<t->n;j++){
        EXWord*w=t->w+j;
        if(ex_neg(w->key))out->negative=true;
        if(w->stop)continue;
        if(out->predicate==SIZE_MAX&&w->verb&&!w->cap)out->predicate=j;
        bool duplicate=false;for(size_t i=0;i<out->n;i++)if(ex_match(w,t->w+out->terms[i]))duplicate=true;
        if(!duplicate)out->terms[out->n++]=j;
    }
    return out->n>0;
}
static bool ex_sentence(const char**cur,EXSpan*s){
    const char*p=*cur;while(*p&&isspace((unsigned char)*p))p++;if(!*p)return false;const char*a=p;
    for(;*p;p++){
        if(*p=='\n'||*p=='!'||*p=='?')break;
        if(*p=='.'&&(!(p>a&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)p[1])))){
            /* Initials and common short honorifics do not divide source coordinates. */
            const char*b=p;while(b>a&&isalpha((unsigned char)b[-1]))b--;
            size_t n=(size_t)(p-b);if(n==1&&isupper((unsigned char)*b))continue;
            if((n==2&&(!strncmp(b,"Mr",2)||!strncmp(b,"Dr",2)||!strncmp(b,"Ms",2)))||(n==3&&!strncmp(b,"Mrs",3)))continue;
            break;
        }
    }
    s->a=a;s->z=p;*cur=*p?p+1:p;return true;
}
static bool ex_gap(EXWord*a,EXWord*b,const char*marks){for(const char*p=a->span.z;p<b->span.a;p++)if(strchr(marks,*p))return true;return false;}
static EXSpan ex_words_span(const EXTokens*t,size_t a,size_t z){return a<z&&z<=t->n?(EXSpan){t->w[a].span.a,t->w[z-1].span.z}:(EXSpan){0};}
static size_t ex_delim(const EXTokens*t,size_t a,size_t z){
    for(size_t j=a+1;j<z;j++)if(ex_gap((EXWord*)t->w+j-1,(EXWord*)t->w+j,",;:"))return j;
    return z;
}
static bool ex_conditional(const EXTokens*t){
    static const char*const v[]={"if","unless","might","may","would","could","should","perhaps","possibly","suppose","hypothetically",NULL};
    for(size_t j=0;j<t->n;j++)if(ex_in(t->w[j].key,v))return true;
    return false;
}
static bool ex_explained_negation(const EXTokens*t){for(size_t j=0;j<t->n;j++)if(ex_neg(t->w[j].key))return true;return false;}
/* Rank evidence by matched content coordinates, including named entities,
   actual inflections and the focal predicate. A single unrelated word is
   insufficient unless it is an explicit actor and the requested action
   is a generic "happened" relation. */
static int ex_rank(const Knowledge*k,const EXQuery*q,EXSpan effect){
    EXTokens t=ex_tokens(k,effect,true);
    if(!t.n||t.n==EX_WORDS||ex_conditional(&t)||ex_explained_negation(&t)!=q->negative)return 0;
    size_t hits=0,anchors=0,verbs=0;int score=0;
    for(size_t i=0;i<q->n;i++){
        const EXWord*w=q->words.w+q->terms[i];bool found=false;
        for(size_t j=0;j<t.n;j++)if(ex_match(w,t.w+j)){found=true;break;}
        if(!found)return 0;
        hits++;score+=w->cap||w->number?7:3;if(w->cap||w->number)anchors++;
        if(w->verb)verbs++;
    }
    if(!hits||hits*2<q->n)return 0;
    if(q->predicate!=SIZE_MAX){
        const EXWord*v=q->words.w+q->predicate;bool match=false;
        for(size_t j=0;j<t.n;j++)if(ex_match(v,t.w+j)){match=true;break;}
        if(!match&&(!verbs||hits*3<q->n*2))return 0;
    }
    if(hits<2&&q->n>1)return 0;
    if(hits==1&&!anchors&&!verbs&&q->n!=1)return 0;
    /* All direct personal pronouns must be observed in the effect or
       replaced by the separate dialogue/source-identity provider. */
    for(size_t i=0;i<q->words.n;i++)if(ex_pron(q->words.w[i].key)){
        bool seen=false;for(size_t j=0;j<t.n;j++)if(ex_eq(q->words.w[i].key,t.w[j].key))seen=true;
        if(!seen)return 0;
    }
    return score+(int)(hits*20/q->n);
}
static void ex_pick(EXPick*p,EXSpan answer,EXSpan proof,int rank){
    answer=ex_trim(answer);proof=ex_trim(proof);
    if(!rank||!ex_valid(answer)||!ex_valid(proof)||answer.z-answer.a>800)return;
    if(!p->found||rank>p->rank){*p=(EXPick){answer,proof,rank,true,false};return;}
    if(rank==p->rank&&!ex_same(p->value,answer))p->conflict=true;
}
static void ex_edge(const Knowledge*k,const EXQuery*q,EXPick*p,EXEdge e){
    if(!ex_valid(e.effect)||!ex_valid(e.answer)||!ex_valid(e.proof))return;
    if(e.kind==EX_CAUSE&&q->kind==EX_PURPOSE)return;
    if(e.kind==EX_METHOD&&q->kind!=EX_METHOD)return;
    if(e.kind==EX_RESULT&&q->kind!=EX_RESULT)return;
    if(e.kind==EX_PURPOSE&&(q->kind!=EX_CAUSE&&q->kind!=EX_PURPOSE))return;
    if(e.kind==EX_CAUSE&&q->kind!=EX_CAUSE)return;
    int rank=ex_rank(k,q,e.effect);if(!rank)return;
    if(e.kind==q->kind)rank+=2;
    ex_pick(p,e.answer,e.proof,rank);
}
static bool ex_phrase(const EXTokens*t,size_t i,const char*a,const char*b){
    return i<t->n&&ex_eq(t->w[i].key,a)&&(!b||(i+1<t->n&&ex_eq(t->w[i+1].key,b)));
}
static void ex_sentence_edges(const Knowledge*k,const EXQuery*q,EXSpan s,EXSpan prior,EXPick*p){
    EXTokens t=ex_tokens(k,s,false);if(t.n<3||t.n==EX_WORDS)return;
    /* Quotes are statements about speech, not asserted causal premises.
       The dedicated speech module may establish their contents. */
    for(const char*a=s.a;a<s.z;a++)if(*a=='"'||!strncmp(a,"“",3)||!strncmp(a,"”",3))return;
    for(size_t i=0;i<t.n;i++){
        const char*w=t.w[i].key;size_t skip=1;bool cause=false,result=false,purpose=false,method=false;
        if(ex_eq(w,"because")){cause=true;if(i+1<t.n&&ex_eq(t.w[i+1].key,"of"))skip=2;}
        else if(ex_eq(w,"since")&&i+1<t.n&&!t.w[i+1].number){
            /* "Since" with a nominal date or duration is temporal. A
               subject and finite predicate is a usable explanatory clause. */
            size_t end=ex_delim(&t,i+1,t.n);for(size_t j=i+2;j<end;j++)if(ex_aux(t.w[j].key)||lexical_verb_known(k,t.w[j].key,LX_PAST|LX_THIRD))cause=true;
        }else if(ex_phrase(&t,i,"due","to")||ex_phrase(&t,i,"owing","to")){cause=true;skip=2;}
        else if(ex_phrase(&t,i,"on","account")&&i+2<t.n&&ex_eq(t.w[i+2].key,"of")){cause=true;skip=3;}
        else if(ex_eq(w,"therefore")||ex_eq(w,"thus")||ex_eq(w,"hence")||ex_eq(w,"consequently"))result=true;
        else if(ex_eq(w,"so")&&i+1<t.n){
            if(ex_eq(t.w[i+1].key,"that")){purpose=true;skip=2;}
            else if(i==0||(i>0&&ex_gap(t.w+i-1,t.w+i,",;")))result=true;
        }else if(ex_phrase(&t,i,"as","a")&&i+2<t.n&&ex_eq(t.w[i+2].key,"result")){
            if(i+3<t.n&&ex_eq(t.w[i+3].key,"of")){cause=true;skip=4;}else{result=true;skip=3;}
        }else if(ex_phrase(&t,i,"for","this")&&i+2<t.n&&ex_eq(t.w[i+2].key,"reason")){result=true;skip=3;}
        else if(ex_phrase(&t,i,"in","order")&&i+2<t.n&&ex_eq(t.w[i+2].key,"to")){purpose=true;skip=3;}
        else if(ex_eq(w,"to")&&i>1&&i+1<t.n&&!(ex_eq(t.w[i-2].key,"in")&&ex_eq(t.w[i-1].key,"order"))&&lexical_verb_known(k,t.w[i+1].key,LX_BASE)){
            /* Purpose interpretation is licensed by an overt action
               earlier in the clause, not by verbs of intention alone. */
            static const char*const attitude[]={"want","wanted","need","needed","hope","hoped","try","tried","decide","decided","plan","planned","promise","promised","intend","intended",NULL};
            bool action=false,nonactual=false;for(size_t j=1;j<i;j++){if(ex_in(t.w[j].key,attitude))nonactual=true;if(lexical_verb_known(k,t.w[j].key,LX_PAST|LX_THIRD|LX_BASE))action=true;}
            if(action&&!nonactual)purpose=true;
        }else if(ex_eq(w,"by")&&i>1&&i+1<t.n&&lexical_verb_known(k,t.w[i+1].key,LX_ING))method=true;
        else if(ex_eq(w,"using")||ex_eq(w,"through")||ex_eq(w,"via")||ex_eq(w,"with")){
            if(i>1&&i+1<t.n)method=true;
        }
        if((!cause&&!result&&!purpose&&!method)||i+skip>=t.n)continue;
        size_t end=ex_delim(&t,i+skip,t.n);
        EXSpan left=ex_words_span(&t,0,i),right=ex_words_span(&t,i+skip,t.n);
        if(i==0&&cause&&end<t.n){
            /* Because the road was flooded, the bus stopped. */
            ex_edge(k,q,p,(EXEdge){ex_words_span(&t,end,t.n),ex_words_span(&t,i+skip,end),s,EX_CAUSE});
        }else if(cause&&i>0){
            ex_edge(k,q,p,(EXEdge){left,right,s,EX_CAUSE});
            ex_edge(k,q,p,(EXEdge){right,left,s,EX_RESULT});
        }else if(result){
            EXSpan antecedent=i?left:prior;
            EXSpan proof=i?s:(EXSpan){prior.a,s.z};
            if(ex_valid(antecedent)){
                ex_edge(k,q,p,(EXEdge){right,antecedent,proof,EX_CAUSE});
                ex_edge(k,q,p,(EXEdge){antecedent,right,proof,EX_RESULT});
            }
        }else if((purpose||method)&&i>0){
            EXSpan answer=ex_words_span(&t,i,t.n);
            ex_edge(k,q,p,(EXEdge){left,answer,s,purpose?EX_PURPOSE:EX_METHOD});
        }
    }
}
bool reading_explanation_query(const Knowledge*k,const char*body,const char*q,Evidence*e){
    if(!k||!body||!q||!e||e->n||strlen(body)>CHAT_DOCUMENT_MAX)return true;
    EXQuery query;if(!ex_query(k,q,&query))return true;
    EXPick best={0};EXSpan now={0},prior={0};const char*cur=body;size_t n=0;
    while(ex_sentence(&cur,&now)&&n++<EX_SMAX){ex_sentence_edges(k,&query,now,prior,&best);prior=now;}
    if(!best.found||best.conflict)return true;
    char*value=chat_slice(best.value.a,(size_t)(best.value.z-best.value.a));char*proof=chat_slice(best.proof.a,(size_t)(best.proof.z-best.proof.a));
    if(!value||!proof){free(value);free(proof);return false;}
    bool ok=evidence_add(e,value,"提示資料（因果・目的・手段の意味座標）",proof,"reading-explanation-v1");free(value);free(proof);return ok;
}
