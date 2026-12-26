/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* Source-grounded implications of explicit grammatical constructions.
 * The old proposition matcher and decision system are not modified. A
 * projected clause is never emitted as its own evidence. */
bool reading_broad_polar(const Knowledge*,const char*,const char*,Evidence*,bool*);
#define PI_WORDS 128u
#define PI_MAX 64u
typedef struct {const char*a,*z;char t[80];bool upper;} PiWord;
typedef struct {PiWord w[PI_WORDS];size_t n;} PiTokens;
typedef struct {const char*a,*z;} PiSpan;
typedef struct {char*clause;PiSpan original;} PiItem;
typedef struct {PiItem v[PI_MAX];size_t n;bool limited;} PiSet;
static bool pi_eq(const PiWord*w,const char*s){return !strcmp(w->t,s);}
static bool pi_in(const PiWord*w,const char*const*v){for(size_t j=0;v[j];j++)if(pi_eq(w,v[j]))return true;return false;}
#define PI_IS(w,...) pi_in((w),(const char*const[]){__VA_ARGS__,NULL})
static bool pi_char(unsigned char c){return isalnum(c)||c>=128||c=='\''||c=='-';}
static bool pi_tokens(PiSpan s,PiTokens*t){
    *t=(PiTokens){0};const char*p=s.a;
    while(p<s.z){
        while(p<s.z&&!pi_char((unsigned char)*p))p++;
        if(p==s.z)break;
        if(t->n==PI_WORDS)return false;
        PiWord*w=t->w+t->n++;w->a=p;w->upper=isupper((unsigned char)*p)!=0;
        size_t n=0;while(p<s.z&&pi_char((unsigned char)*p)){if(n+1==sizeof w->t)return false;w->t[n++]=(char)tolower((unsigned char)*p++);}
        w->t[n]=0;w->z=p;
    }
    return true;
}
static bool pi_sentence(const char**cursor,PiSpan*s){
    const char*p=*cursor;while(*p&&isspace((unsigned char)*p))p++;if(!*p)return false;
    s->a=p;
    while(*p){
        if(*p=='!'||*p=='?'||*p=='\n'){p++;break;}
        if(*p=='.'&&!(p>s->a&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)p[1]))){p++;break;}
        p++;
    }
    s->z=p;*cursor=p;return true;
}
static bool pi_gap(const PiWord*a,const PiWord*b,const char*marks){for(const char*p=a->z;p<b->a;p++)if(strchr(marks,*p))return true;return false;}
static bool pi_add(ChatBuf*b,const PiTokens*t,size_t a,size_t z){return a<z&&z<=t->n&&cb_addn(b,t->w[a].a,(size_t)(t->w[z-1].z-t->w[a].a));}
static bool pi_be(const PiWord*w){return PI_IS(w,"am","is","are","was","were");}
static bool pi_prep(const PiWord*w){return PI_IS(w,"in","on","at","near","beside","under","over","inside","outside","behind","before","after","with","without","by","from","to","for","of","between","among","through","around","as","next","above","below");}
static bool pi_article(const PiWord*w){return PI_IS(w,"a","an","the");}
static bool pi_pron(const PiWord*w){return PI_IS(w,"i","he","she","it","we","you","they","his","her","their","my","our","your","its","this","that","these","those");}
static bool pi_neg(const PiWord*w){return PI_IS(w,"not","never","no","neither","none")||strstr(w->t,"n't")!=NULL;}
static bool pi_risk(const PiTokens*t,PiSpan s){
    if(memchr(s.a,'?',(size_t)(s.z-s.a))||memchr(s.a,'"', (size_t)(s.z-s.a))||memchr(s.a,';', (size_t)(s.z-s.a)))return true;
    for(size_t j=0;j<t->n;j++)if(PI_IS(t->w+j,"or","nor","if","unless","whether","perhaps","maybe","possibly","probably","allegedly","supposedly","would","might","pretend","pretended","imagine","imagined","seems","seemed","appears","appeared","say","says","said","tell","tells","told","think","thought","believe","believed","claim","claimed","report","reported","wanted","wants","hoped","hopes","planned","plans","expected","expects","suspected","suspects","asked","asks","wished","wishes"))return true;
    return false;
}
static bool pi_finite(const Knowledge*k,const PiWord*w){
    return pi_be(w)||PI_IS(w,"has","had","have","does","do","did","can","could","will","shall","must","may")||
        (!pi_article(w)&&!pi_prep(w)&&!pi_pron(w)&&lexical_verb_known(k,w->t,LX_PAST|LX_THIRD));
}
static int pi_time(const Knowledge*k,const PiWord*w){
    if(PI_IS(w,"was","were","had","did","could"))return 1;
    if(PI_IS(w,"is","am","are","has","have","do","does","can"))return 2;
    LexVerbs x={0};if(!lexical_verbs(k,w->t,&x)||x.limited)return 0;
    bool past=false,other=false;
    for(size_t j=0;j<x.count;j++){
        unsigned f=x.candidates[j].forms;
        if(f&LX_PAST)past=true;
        if(f&(LX_BASE|LX_THIRD))other=true;
    }
    return past&&!other?1:other&&!past?2:0;
}
static bool pi_lemma(const Knowledge*k,const PiWord*w,unsigned form,char out[80]){
    LexVerbs x={0};LexVerb v={0};
    if(!lexical_verbs(k,w->t,&x)||!lexical_select(&x,form,NULL,&v))return false;
    strcpy(out,v.lemma);return true;
}
static bool pi_subject(const PiTokens*t,size_t z){
    if(!z||z>10||pi_pron(t->w)||pi_prep(t->w))return false;
    for(size_t j=0;j<z;j++){
        if(pi_neg(t->w+j)||PI_IS(t->w+j,"and","or","but","who","which","that","because","while","when","before","after","all","every","some","any","many","several","only"))return false;
        if(j>0&&pi_gap(t->w+j-1,t->w+j,",:"))return false;
    }
    return true;
}
static bool pi_plural(const PiTokens*t,size_t z){
    return z&&lexical_nominal_plural(t->w[z-1].t)&&!t->w[z-1].upper;
}
static const char*pi_copula(int time,bool plural){return time==1?(plural?" were ":" was "):(plural?" are ":" is ");}
static size_t pi_tail(const PiTokens*t,size_t a){
    size_t j=a;for(;j<t->n;j++){
        if(j>a&&(pi_gap(t->w+j-1,t->w+j,",:")||PI_IS(t->w+j,"and","but","because","although","though","when","while","if","until")))break;
    }return j;
}
static void pi_put(PiSet*s,ChatBuf*b,PiSpan original){
    if(!b->s||!b->n){free(b->s);return;}
    if(!cb_add(b,".")){free(b->s);s->limited=true;return;}
    for(size_t j=0;j<s->n;j++)if(chat_equal(b->s,s->v[j].clause)){free(b->s);return;}
    if(s->n==PI_MAX){free(b->s);s->limited=true;return;}
    s->v[s->n++]=(PiItem){cb_take(b),original};
}
static void pi_cop(PiSet*s,const PiTokens*t,size_t sub,size_t a,size_t z,int time,PiSpan src){
    ChatBuf b={0};if(pi_add(&b,t,0,sub)&&cb_add(&b,pi_copula(time,pi_plural(t,sub)))&&pi_add(&b,t,a,z))pi_put(s,&b,src);else free(b.s);
}
static bool pi_intrans_sem(const char*l){
    static const char*const verbs[]={"live","reside","stay","remain","sit","stand","lie","sleep","wait","work","rest","arrive","dwell","kneel","camp","linger","settle",NULL};
    for(size_t j=0;verbs[j];j++)if(!strcmp(l,verbs[j]))return true;
    return false;
}
static bool pi_location(const PiWord*w){return PI_IS(w,"in","on","at","inside","outside","near","beside","behind","under","above","below","between","among","next");}
static bool pi_role(const char*s){
    static const char*const r[]={"mother","father","parent","daughter","son","child","sister","brother","sibling","wife","husband","spouse","partner","friend","neighbor","neighbour","teacher","student","employee","employer","owner",NULL};
    for(size_t i=0;r[i];i++)if(!strcmp(s,r[i]))return true;
    return false;
}
static const char*pi_inverse(const char*s){
    if(!strcmp(s,"mother")||!strcmp(s,"father")||!strcmp(s,"parent"))return "child";
    if(!strcmp(s,"daughter")||!strcmp(s,"son")||!strcmp(s,"child"))return "parent";
    if(!strcmp(s,"sister")||!strcmp(s,"brother")||!strcmp(s,"sibling"))return "sibling";
    if(!strcmp(s,"wife")||!strcmp(s,"husband")||!strcmp(s,"spouse"))return "spouse";
    if(!strcmp(s,"teacher"))return "student";
    if(!strcmp(s,"student"))return "teacher";
    if(!strcmp(s,"employee"))return "employer";
    if(!strcmp(s,"employer"))return "employee";
    if(!strcmp(s,"friend")||!strcmp(s,"partner")||!strcmp(s,"neighbor")||!strcmp(s,"neighbour"))return s;
    return NULL;
}
static bool pi_genitive(const PiWord*w){
    size_t n=strlen(w->t);return n>2&&w->t[n-2]=='\''&&w->t[n-1]=='s';
}
static void pi_relationships(PiSet*s,const PiTokens*t,size_t p,int time,PiSpan src){
    /* X was Y's R.  Y had an R.  Y was X's reciprocal R. */
    if(!pi_be(t->w+p)||p+2>=t->n||pi_neg(t->w+p+1))return;
    size_t role=p+2;
    if(pi_genitive(t->w+p+1)&&t->w[p+1].upper&&pi_role(t->w[role].t)&&role+1==pi_tail(t,role)){
        const PiWord*owner=t->w+p+1;const char*r=t->w[role].t;
        ChatBuf b={0};
        if(cb_addn(&b,owner->a,(size_t)(owner->z-owner->a)-2)&&cb_add(&b,time==1?" had a ":" has a ")&&cb_add(&b,r))pi_put(s,&b,src);else free(b.s);
        const char*inv=pi_inverse(r);
        if(inv){
            ChatBuf x={0};
            if(cb_addn(&x,owner->a,(size_t)(owner->z-owner->a)-2)&&cb_add(&x,pi_copula(time,false))&&pi_add(&x,t,0,p)&&cb_add(&x,"'s ")&&cb_add(&x,inv))pi_put(s,&x,src);else free(x.s);
        }
    }
}
static bool pi_property(const PiWord*w){
    /* Intersective physical/material/colour descriptors only. "former",
       "fake", "alleged", "likely", age/size comparison are not licensed. */
    return PI_IS(w,"red","blue","green","yellow","black","white","brown","orange","purple","pink","gray","grey","wet","dry","wooden","metallic","glass","plastic","golden","silver","broken","closed","open","empty","full","round","square","striped","spotted","frozen","damaged","painted","dirty","clean","rusty");
}
static void pi_attribute(PiSet*s,const PiTokens*t,size_t p,int time,PiSpan src){
    if(p!=3||!pi_article(t->w)||!pi_property(t->w+1)||pi_pron(t->w+2)||pi_prep(t->w+2)||t->w[2].upper)return;
    if(pi_neg(t->w+p))return;
    /* Retain the complete identifying description rather than merging
       another entity which happens to have the same head noun. */
    ChatBuf b={0};
    if(pi_add(&b,t,0,p)&&cb_add(&b,pi_copula(time,pi_plural(t,p)))&&pi_add(&b,t,1,2))pi_put(s,&b,src);else free(b.s);
}
static void pi_action(PiSet*s,const Knowledge*k,const PiTokens*t,size_t p,int time,size_t a,size_t z,bool neg,PiSpan src){
    if(a>=z)return;
    char lemma[80];
    unsigned form=lexical_verb_known(k,t->w[a].t,LX_BASE)?LX_BASE:LX_ING;
    if(!pi_lemma(k,t->w+a,form,lemma))return;
    ChatBuf b={0};bool ok=pi_add(&b,t,0,p);
    if(neg)ok=ok&&cb_add(&b,time==1?" did not ":pi_plural(t,p)?" do not ":" does not ")&&cb_add(&b,lemma);
    else{
        char*surface=NULL;unsigned to=time==1?LX_PAST:pi_plural(t,p)?LX_BASE:LX_THIRD;
        ok=ok&&lexical_realize(k,lemma,to,&surface)&&surface&&cb_add(&b," ")&&cb_add(&b,surface);
        free(surface);
    }
    if(ok&&a+1<z)ok=cb_add(&b," ")&&pi_add(&b,t,a+1,z);
    if(ok)pi_put(s,&b,src);else free(b.s);
}
static void pi_ability(PiSet*s,const Knowledge*k,const PiTokens*t,size_t p,size_t a,size_t z,int time,bool neg,PiSpan src){
    if(a>=z)return;
    char lemma[80];
    if(!pi_lemma(k,t->w+a,lexical_verb_known(k,t->w[a].t,LX_BASE)?LX_BASE:LX_ING,lemma))return;
    ChatBuf b={0};bool ok=pi_add(&b,t,0,p)&&cb_add(&b,time==1?" could ":" can ");
    if(ok&&neg)ok=cb_add(&b,"not ");
    if(ok)ok=cb_add(&b,lemma);
    if(ok&&a+1<z)ok=cb_add(&b," ")&&pi_add(&b,t,a+1,z);
    if(ok)pi_put(s,&b,src);else free(b.s);
}
static void pi_sentence_rules(const Knowledge*k,const PiTokens*t,PiSpan src,PiSet*s){
    if(t->n<3||pi_risk(t,src))return;
    /* Attributive clauses may have an intransitive final finite verb. */
    if(t->n>=4&&pi_article(t->w)&&pi_property(t->w+1)&&pi_finite(k,t->w+3)&&pi_subject(t,3)){
        int time=pi_time(k,t->w+3);if(time)pi_attribute(s,t,3,time,src);
    }
    for(size_t p=1;p+1<t->n&&p<=10;p++){
        if(p==1&&pi_article(t->w))continue;
        if(!pi_subject(t,p))break;
        if(!pi_finite(k,t->w+p))continue;
        int time=pi_time(k,t->w+p);if(!time)return;
        bool negative=pi_neg(t->w+p+1);
        size_t a=p+1,z=pi_tail(t,a);
        char lemma[80]={0};
        (void)pi_lemma(k,t->w+p,time==1?LX_PAST:LX_BASE|LX_THIRD,lemma);
        if(!negative&&pi_intrans_sem(lemma)&&pi_location(t->w+a)&&a+1<z)pi_cop(s,t,p,a,z,time,src);
        if(!negative&&(!strcmp(lemma,"become")||!strcmp(lemma,"remain"))&&a<z)pi_cop(s,t,p,a,z,time,src);
        if(!negative&&(!strcmp(lemma,"work")||!strcmp(lemma,"serve"))&&pi_eq(t->w+a,"as")&&a+1<z)pi_cop(s,t,p,a+1,z,time,src);
        if(!negative&&(!strcmp(lemma,"lack")||(pi_be(t->w+p)&&pi_eq(t->w+a,"without")))){
            size_t obj=!strcmp(lemma,"lack")?a:a+1;
            ChatBuf b={0};if(obj<z&&pi_add(&b,t,0,p)&&cb_add(&b,time==1?" did not have ":pi_plural(t,p)?" do not have ":" does not have ")&&pi_add(&b,t,obj,z))pi_put(s,&b,src);else free(b.s);
        }
        if(!negative&&(!strcmp(lemma,"manage")||!strcmp(lemma,"fail"))&&pi_eq(t->w+a,"to")&&a+1<z)
            pi_action(s,k,t,p,time,a+1,z,!strcmp(lemma,"fail"),src);
        if(!negative&&!strcmp(lemma,"succeed")&&pi_eq(t->w+a,"in")&&a+1<z)
            pi_action(s,k,t,p,time,a+1,z,false,src);
        if(pi_be(t->w+p)){
            size_t x=a+(negative?1u:0u);
            if(x+2<z&&PI_IS(t->w+x,"capable","incapable")&&pi_eq(t->w+x+1,"of")&&!(negative&&pi_eq(t->w+x,"incapable")))
                pi_ability(s,k,t,p,x+2,z,time,negative!=pi_eq(t->w+x,"incapable"),src);
            if(!negative&&x+1<z&&PI_IS(t->w+x,"alongside","beside","near","with")&&t->w[x+1].upper){
                ChatBuf b={0};if(pi_add(&b,t,x+1,z)&&cb_add(&b,pi_copula(time,false))&&pi_add(&b,t,x,x+1)&&cb_add(&b," ")&&pi_add(&b,t,0,p))pi_put(s,&b,src);else free(b.s);
            }
            pi_relationships(s,t,p,time,src);
        }
        pi_attribute(s,t,p,time,src);
        return; /* never reinterpret objects or embedded verbs as the subject */
    }
}
/* Class assertion: every lexical sense of an explicitly asserted type must
 * fall under one requested taxonomy node. Mere overlapping senses and
 * adjectivally modified/fake or hypothetical type assertions do not count. */
static bool pi_same_subject(const PiTokens*a,size_t az,const PiTokens*b,size_t ba,size_t bz){
    size_t x=0,y=ba;
    if(x<az&&pi_article(a->w+x))x++;
    if(y<bz&&pi_article(b->w+y))y++;
    if(az-x!=bz-y||az==x)return false;
    for(;x<az;x++,y++)if(strcmp(a->w[x].t,b->w[y].t))return false;
    return true;
}
static void pi_class_rule(const Knowledge*k,const PiTokens*t,const PiTokens*q,PiSpan src,PiSet*s){
    if(!k->lexicon||!pi_be(q->w)||q->n<4||!pi_article(q->w+q->n-2)||pi_risk(t,src))return;
    size_t qend=q->n-2;if(qend>1&&pi_eq(q->w+qend-1,"not"))qend--;
    for(size_t j=1;j+2<t->n;j++){
        if(!pi_be(t->w+j)||!pi_subject(t,j)||!pi_same_subject(t,j,q,1,qend)||
           !pi_article(t->w+j+1)||j+3!=t->n||pi_time(k,t->w+j)!=pi_time(k,q->w))continue;
        LexClassResult r=LEX_UNOBSERVED;ChatBuf proof={0};
        bool ok=lexicon_classify(k->lexicon,t->w[j+2].t,q->w[q->n-1].t,&r,&proof);
        free(proof.s);
        if(ok&&r==LEX_CONFIRMED){ChatBuf b={0};
            if(pi_add(&b,t,0,j+1)&&cb_add(&b," ")&&pi_add(&b,q,q->n-2,q->n))pi_put(s,&b,src);else free(b.s);
        }
        return;
    }
}
static int pi_value(const Evidence*e,bool polar){
    if(!polar||!e->n)return 0;
    int r=0;
    for(size_t j=0;j<e->n;j++){
        int v=chat_equal(e->e[j].value,"一致")?1:chat_equal(e->e[j].value,"反証")?-1:0;
        if(!v||(r&&v!=r))return 0;
        r=v;
    }return r;
}
static bool pi_free_set(PiSet*s,bool result){for(size_t i=0;i<s->n;i++)free(s->v[i].clause);return result;}
bool reading_polar_inference(const Knowledge*k,const char*body,const char*q,Evidence*out,bool*polar){
    *polar=false;if(!body||!q||out->n)return true;
    PiTokens qt;if(!pi_tokens((PiSpan){q,q+strlen(q)},&qt)||qt.n<3||!PI_IS(qt.w,"is","am","are","was","were","do","does","did","can","could","have","has","had"))return true;
    PiSet s={0};const char*cur=body;PiSpan span;
    size_t n=0;
    while(pi_sentence(&cur,&span)){
        if(++n>4096)return pi_free_set(&s,true);
        PiTokens t;if(pi_tokens(span,&t)){pi_sentence_rules(k,&t,span,&s);pi_class_rule(k,&t,&qt,span,&s);}
        if(s.limited)return pi_free_set(&s,true);
    }
    if(!s.n)return true;
    /* A projection is not independently privileged over source assertions.
       Aggregate original and derived propositions for conflict checking. */
    ChatBuf combined={0};bool ok=cb_add(&combined,body);
    for(size_t j=0;j<s.n&&ok;j++)ok=cb_add(&combined,"\n")&&cb_add(&combined,s.v[j].clause);
    Evidence aggregate={0};bool ag=false;
    if(ok)ok=reading_broad_polar(k,combined.s,q,&aggregate,&ag);
    int agreed=pi_value(&aggregate,ag);evidence_free(&aggregate);free(combined.s);
    if(!ok||!agreed)return pi_free_set(&s,ok);
    for(size_t j=0;j<s.n&&ok;j++){
        Evidence x={0};bool p=false;ok=reading_broad_polar(k,s.v[j].clause,q,&x,&p);
        int value=pi_value(&x,p);evidence_free(&x);
        if(value==agreed){
            char*proof=chat_slice(s.v[j].original.a,(size_t)(s.v[j].original.z-s.v[j].original.a));
            if(!proof)ok=false;
            else{ok=evidence_add(out,value==1?"一致":"反証","提示資料（明示構文の関係・状態・動作含意）",proof,"reading-polar-inference-v1");free(proof);}
            if(ok)*polar=true;
            break;
        }
    }
    return pi_free_set(&s,ok);
}
