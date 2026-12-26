/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* Inverted interrogative -> finite proposition alignment. Unlike a
 * sentence-level similarity search this keeps actor, tense/aspect, polarity,
 * predicate and complement in separate coordinates. No absence-as-negation. */
#define NA_MAX 100u
typedef struct {const char*a,*z;char s[72];bool comma;} NaWord;
typedef struct {NaWord w[NA_MAX];size_t n;bool bad;} NaTokens;
typedef struct {const char*a,*z;} NaSpan;
typedef struct {int time,mode;bool neg;} NaAux;
enum {NA_SIMPLE=1,NA_COPULA,NA_PERFECT,NA_MODAL};
static bool na_is(const NaWord*w,const char*s){return !strcmp(w->s,s);}
static bool na_any(const NaWord*w,const char*const*a){for(;*a;a++)if(na_is(w,*a))return true;return false;}
#define NA_IS(w,...) na_any((w),(const char*const[]){__VA_ARGS__,NULL})
static bool na_word(unsigned char c){return isalnum(c)||c>=128;}
static NaTokens na_tokens(NaSpan s){
    NaTokens t={0};const char*p=s.a;bool comma=false;
    while(p<s.z){
        while(p<s.z&&!na_word((unsigned char)*p)){if(*p==',')comma=true;p++;}
        if(p>=s.z)break;
        if(t.n==NA_MAX){t.bad=true;break;}
        NaWord*w=t.w+t.n++;w->a=p;w->comma=comma;comma=false;size_t n=0;
        while(p<s.z&&(na_word((unsigned char)*p)||((*p=='\''||*p=='-')&&p+1<s.z&&na_word((unsigned char)p[1])))){
            if(n+1<sizeof w->s)w->s[n++]=(char)tolower((unsigned char)*p);else t.bad=true;p++;
        }w->s[n]=0;w->z=p;
    }
    return t;
}
static bool na_next(const char**p,NaSpan*s){
    while(**p&&isspace((unsigned char)**p))(*p)++;
    if(!**p)return false;
    s->a=*p;
    bool quoted=false;
    while(**p){
        char c=**p;
        if(c=='"')quoted=!quoted;
        if(!strncmp(*p,"“",3)||!strncmp(*p,"「",3)){quoted=true;*p+=3;continue;}
        if(!strncmp(*p,"”",3)||!strncmp(*p,"」",3)){quoted=false;*p+=3;continue;}
        if(!quoted&&(c=='?'||c=='!'||c=='\n'||c==';'||c=='.')){
            if(c=='.'&&*p>s->a&&isdigit((unsigned char)(*p)[-1])&&isdigit((unsigned char)(*p)[1])){(*p)++;continue;}
            break;
        }(*p)++;
    }
    s->z=*p;if(**p)(*p)++;
    return true;
}
static NaAux na_aux(const NaWord*w){
    NaWord x=*w;size_t n=strlen(x.s);bool neg=n>3&&!strcmp(x.s+n-3,"n't");
    if(neg){x.s[n-3]=0;if(!strcmp(x.s,"ca"))strcpy(x.s,"can");if(!strcmp(x.s,"wo"))strcpy(x.s,"will");}
    if(na_is(&x,"cannot")){strcpy(x.s,"can");neg=true;}
    NaAux a={0,0,neg};
    if(NA_IS(&x,"did","do","does")){a.mode=NA_SIMPLE;a.time=na_is(&x,"did")?1:2;}
    else if(NA_IS(&x,"is","am","are","was","were")){a.mode=NA_COPULA;a.time=NA_IS(&x,"was","were")?1:2;}
    else if(NA_IS(&x,"has","have","had")){a.mode=NA_PERFECT;a.time=na_is(&x,"had")?1:2;}
    else if(NA_IS(&x,"can","could","will","would","must","should","may","might","shall")){
        static const char*const modal[]={"can","could","will","would","must","should","may","might","shall"};
        a.mode=NA_MODAL;
        for(size_t j=0;j<sizeof modal/sizeof*modal;j++)if(na_is(&x,modal[j]))a.time=(int)j+1;
    }
    return a;
}
static bool na_pron(const NaWord*w){return NA_IS(w,"he","she","it","they","we","you","i","this","that","these","those","him","her","them","my","his","her","its","their","our","your");}
static bool na_article(const NaWord*w){return NA_IS(w,"a","an","the");}
static bool na_neg(const NaWord*w){return NA_IS(w,"not","never","no");}
static bool na_adverb(const NaWord*w){
    return NA_IS(w,"also","just","really","quietly","quickly","slowly","suddenly","finally","then","already","carefully","immediately","eventually","silently","briefly");
}
static bool na_join(const NaWord*w){return NA_IS(w,"and","but","yet","however","then");}
static bool na_clause_stop(const NaWord*w){return NA_IS(w,"and","but","yet","because","although","though","while","when","whereas","so","therefore","however");}
static bool na_risky(const NaWord*w){
    return NA_IS(w,"if","unless","whether","or","nor","perhaps","maybe","possibly","probably","apparently","allegedly","hypothetically","supposedly","only","almost","hardly","rarely","seldom","notwithstanding","rather","instead","former","formerly");
}
static bool na_subject(const NaTokens*t,size_t a,size_t z){
    if(z<=a||z-a>10)return false;
    if(na_article(t->w+a))a++;
    if(a>=z||na_pron(t->w+a))return false;
    for(size_t j=a;j<z;j++)if(na_neg(t->w+j)||na_risky(t->w+j)||na_aux(t->w+j).mode||na_join(t->w+j)||
      NA_IS(t->w+j,"who","which","that","in","on","at","of","as","by","from","to","for","with","without","all","every","some","any","many","most","several","each"))return false;
    return true;
}
static bool na_equal_np(const NaTokens*a,size_t x,size_t z,const NaTokens*b,size_t y,size_t e){
    if(x<z&&na_article(a->w+x))x++;
    if(y<e&&na_article(b->w+y))y++;
    if(z-x!=e-y||x==z)return false;
    for(;x<z;x++,y++)if(strcmp(a->w[x].s,b->w[y].s))return false;
    return true;
}
static bool na_lemma(const Knowledge*k,const NaWord*w,unsigned form,const char*expect){
    if(!strcmp(w->s,expect)&&(form&LX_BASE))return true;
    LexVerbs v={0};
    if(!lexical_verbs(k,w->s,&v)||v.limited)return false;
    for(size_t i=0;i<v.count;i++)if((v.candidates[i].forms&form)&&!strcmp(v.candidates[i].lemma,expect))return true;
    return false;
}
static bool na_verb_same(const Knowledge*k,const NaWord*q,const NaWord*s,unsigned sf,bool allow_entail){
    if(na_lemma(k,s,sf,q->s)||(!strcmp(q->s,s->s)&&lexical_verb_known(k,s->s,sf)))return true;
    LexVerbs a={0},b={0};
    if(!k->lexicon||!lexical_verbs(k,q->s,&a)||!lexical_verbs(k,s->s,&b)||a.limited||b.limited)return false;
    if(allow_entail){
        /* Every grammatically viable source reading must establish the
         * requested lemma. A single overlapping sense is not sufficient. */
        bool have=false;
        for(size_t j=0;j<b.count;j++)if(b.candidates[j].forms&sf){
            have=true;
            if(strcmp(b.candidates[j].lemma,q->s)&&!lexicon_verb_entails(k->lexicon,b.candidates[j].lemma,q->s))return false;
        }
        return have;
    }
    return false;
}
static bool na_noun_same(const NaWord*a,const NaWord*b){
    if(!strcmp(a->s,b->s))return true;
    return !isupper((unsigned char)*a->a)&&!isupper((unsigned char)*b->a)&&lexical_noun_equal(a->s,b->s);
}
static bool na_tail_prep(const NaWord*w){return NA_IS(w,"in","on","at","near","inside","outside","before","after","during","with","by","for","from","to","under","over","through","around","beside","behind");}
static bool na_time_word(const NaWord*w){return NA_IS(w,"today","yesterday","tomorrow","then","later","earlier","tonight","last","next","recently","now");}
/* A source may contain an extra factual adjunct or a more specific
 * object, but only conservative edge omissions are allowed. */
static bool na_complement(const NaTokens*q,size_t qa,const NaTokens*s,size_t sa,size_t sz,bool neg){
    size_t qz=q->n;
    if(qa==qz)return !neg||sa==sz; /* a negated restricted action does not refute all actions */
    bool indefinite=false;
    if(qa<qz&&NA_IS(q->w+qa,"a","an","any","some")){indefinite=true;qa++;}
    if(sa<sz&&na_article(s->w+sa)&&indefinite)sa++;
    if(qa==qz)return false;
    if(sa<sz&&na_neg(s->w+sa)){if(!indefinite)return false;sa++;}
    size_t qe=qa,se=sa;
    while(qe<qz&&se<sz&&na_noun_same(q->w+qe,s->w+se)){qe++;se++;}
    if(qe==qz)return se==sz||(!neg&&(na_tail_prep(s->w+se)||na_time_word(s->w+se)||na_adverb(s->w+se)));
    /* Positive existential: a blue ceramic mug is a mug. Only omit
       uninterrupted non-proper premodifiers of the same requested head. */
    if(!neg&&indefinite&&qz-qa==1){
        size_t stop=sa;
        while(stop<sz&&!na_tail_prep(s->w+stop)&&!na_time_word(s->w+stop)&&!na_adverb(s->w+stop)&&stop-sa<6){
            if(na_neg(s->w+stop)||na_join(s->w+stop)||na_pron(s->w+stop)||na_risky(s->w+stop))return false;
            if(na_noun_same(q->w+qa,s->w+stop))
                return stop+1==sz||na_tail_prep(s->w+stop+1)||na_time_word(s->w+stop+1);
            if(isupper((unsigned char)*s->w[stop].a))return false;
            stop++;
        }
    }
    return false;
}
static int na_opposite(const NaWord*a,const NaWord*b){
    static const char*const pairs[][2]={{"alive","dead"},{"asleep","awake"},{"open","closed"},{"present","absent"},{"married","unmarried"},{"visible","invisible"},{"possible","impossible"},{"available","unavailable"},{"legal","illegal"},{"occupied","vacant"},{"enabled","disabled"},{"connected","disconnected"}};
    for(size_t j=0;j<sizeof pairs/sizeof*pairs;j++)if((na_is(a,pairs[j][0])&&na_is(b,pairs[j][1]))||(na_is(a,pairs[j][1])&&na_is(b,pairs[j][0])))return -1;
    return 0;
}
static bool na_report(const NaWord*w){
    return NA_IS(w,"said","says","say","told","tell","claimed","claims","reported","reports","thought","thinks","believed","believes","wanted","wants","planned","plans","hoped","hopes","asked","asks","expected","expects","imagined","imagines","pretended","pretends");
}
static bool na_finite(const Knowledge*k,const NaWord*w){return na_aux(w).mode||lexical_verb_known(k,w->s,LX_PAST|LX_THIRD|LX_BASE);}
static int na_eval(const Knowledge*k,const NaTokens*q,size_t qa,NaAux want,const NaTokens*s,size_t sa,size_t sz){
    if(qa>=q->n||sa>=sz)return 0;
    bool neg=false,question_neg=want.neg;
    while(qa<q->n&&na_neg(q->w+qa)){question_neg=!question_neg;qa++;}
    while(sa<sz&&na_adverb(s->w+sa))sa++;
    if(qa>=q->n||sa>=sz)return 0;
    if(na_neg(s->w+sa)){neg=true;sa++;}
    if(sa>=sz)return 0;
    NaAux got=na_aux(s->w+sa);
    unsigned form=0;
    bool cop=false;
    if(want.mode==NA_SIMPLE){
        if(got.mode==NA_SIMPLE&&got.time==want.time){
            neg^=got.neg;sa++;form=LX_BASE;
        }else if(got.mode==NA_PERFECT&&na_is(q->w+qa,"have")){
            if(got.time!=want.time)return 0;
            neg^=got.neg;qa++;sa++;cop=true;
        }else if(got.mode==NA_PERFECT&&want.time==1&&!got.neg){
            sa++;form=LX_PART;
        }else if(got.mode)return 0;
        else form=want.time==1?LX_PAST:(LX_THIRD|LX_BASE);
    }else{
        if(got.mode!=want.mode||got.time!=want.time)return 0;
        neg^=got.neg;sa++;cop=want.mode==NA_COPULA;
        if(!cop)form=want.mode==NA_PERFECT?LX_PART:LX_BASE;
    }
    while(sa<sz&&na_adverb(s->w+sa))sa++;
    if(sa<sz&&na_neg(s->w+sa)&&!na_is(s->w+sa,"no")){neg=!neg;sa++;}
    if(sa>=sz&&qa<q->n)return 0;
    if(!cop){
        if(qa>=q->n||sa>=sz||!na_verb_same(k,q->w+qa,s->w+sa,form,!neg&&!question_neg))return 0;
        qa++;sa++;
        while(sa<sz&&na_adverb(s->w+sa))sa++;
    }
    if(sa<sz&&na_is(s->w+sa,"no")&&qa<q->n&&NA_IS(q->w+qa,"any","a","an","some")){neg=true;sa++;}
    if(cop&&qa+1==q->n&&sa+1==sz&&!neg&&na_opposite(q->w+qa,s->w+sa))
        return question_neg?1:-1;
    if(!na_complement(q,qa,s,sa,sz,neg))return 0;
    return neg==question_neg?1:-1;
}
bool reading_next_assertion(const Knowledge*k,const char*body,const ReadIndex*i,const char*question,Evidence*e,bool*polar){
    (void)i;*polar=false;
    if(!k||!body||!question||e->n||strlen(body)>65536||strlen(question)>4096)return true;
    NaTokens q=na_tokens((NaSpan){question,question+strlen(question)});
    if(q.bad||q.n<3)return true;
    NaAux want=na_aux(q.w);if(!want.mode)return true;
    for(size_t j=1;j<q.n;j++)if(na_risky(q.w+j)||na_join(q.w+j)||q.w[j].comma)return true;
    size_t qs=1;if(na_neg(q.w+qs)){want.neg=!want.neg;qs++;}
    const char*p=body;NaSpan sent={0},proof={0};int truth=0;size_t count=0;
    while(na_next(&p,&sent)){
        if(++count>1024)return true;
        if(*sent.z=='?'||memchr(sent.a,'"', (size_t)(sent.z-sent.a)))continue;
        bool quoted=false;for(const char*r=sent.a;sent.z-r>=3;r++)if(!memcmp(r,"“",3)||!memcmp(r,"”",3)||!memcmp(r,"「",3)||!memcmp(r,"」",3))quoted=true;
        if(quoted)continue;
        NaTokens t=na_tokens(sent);if(t.bad||t.n<2)continue;
        bool risky=false;for(size_t j=0;j<t.n;j++)if(na_risky(t.w+j)){risky=true;break;}
        if(risky)continue;
        for(size_t a=0;a+1<t.n;a++){
            /* A finite main clause or explicit independent coordination.
             * An arbitrary substring inside a report/infinitival clause
             * must not become an assertion. */
            if(a&&(!na_join(t.w+a-1)||na_is(t.w+a-1,"then")))continue;
            if(a){bool report=false;for(size_t j=0;j<a;j++)if(na_report(t.w+j))report=true;if(report)continue;}
            if(a&&na_is(t.w+a-1,"but")&&a>1&&na_is(t.w+a-2,"not"))continue;
            for(size_t qe=qs+1;qe<q.n&&qe<=qs+10;qe++){
                if(!na_subject(&q,qs,qe))continue;
                for(size_t se=a+1;se<t.n&&se<=a+11;se++){
                    if(!na_subject(&t,a,se)||!na_equal_np(&q,qs,qe,&t,a,se))continue;
                    size_t z=se+1;
                    while(z<t.n&&!na_clause_stop(t.w+z)&&!t.w[z].comma)z++;
                    if(!na_finite(k,t.w+se)&&!na_adverb(t.w+se)&&!na_neg(t.w+se))continue;
                    /* 'P and Q' may use shared material; don't derive
                     * a negative restricted proposition from such a group. */
                    int v=na_eval(k,&q,qe,want,&t,se,z);
                    if(v&&z<t.n&&na_is(t.w+z,"and")&&v<0)continue;
                    if(v){if(truth&&v!=truth)return true;truth=v;proof=sent;}
                }
            }
        }
    }
    if(!truth)return true;
    char*s=chat_slice(proof.a,(size_t)(proof.z-proof.a));if(!s)return false;
    bool ok=evidence_add(e,truth>0?"一致":"反証","提示資料（有限命題の主体・時制・作用・否定照合）",s,"reading-next-assertion-v1");
    free(s);if(ok)*polar=true;return ok;
}
