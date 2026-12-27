/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_EXP_POLAR_PRIVATE_H
#define MD_CHAT_EXP_POLAR_PRIVATE_H
#include "chat_internal.h"
/* Local proposition coordinates. Normalized tokens point back to immutable
 * source spans, including expanded English contractions. */
#define EP_MAX 128u
typedef struct {const char*a,*z;} EpSpan;
typedef struct {char k[80];EpSpan raw;bool name,comma;} EpWord;
typedef struct {EpWord w[EP_MAX];size_t n;bool bad;} EpTokens;
typedef struct {size_t a,z;} EpRange;
typedef struct {int truth;bool conflict,failed;EpSpan a,b;} EpPick;
static inline bool ep_in(const char*s,const char*const*a){for(size_t i=0;a[i];i++)if(!strcmp(s,a[i]))return true;return false;}
#define EP_IS(s,...) ep_in((s),(const char*const[]){__VA_ARGS__,NULL})
static inline bool ep_eq(const EpTokens*t,size_t i,const char*s){return i<t->n&&!strcmp(t->w[i].k,s);}
static inline bool ep_put(EpTokens*t,const char*a,const char*z,const char*s,size_t n,bool comma){
    if(t->n>=EP_MAX||n>=sizeof t->w[0].k)return false;
    EpWord*w=t->w+t->n++;w->raw=(EpSpan){a,z};w->name=isupper((unsigned char)*a)!=0;w->comma=comma;
    for(size_t i=0;i<n;i++)w->k[i]=(char)tolower((unsigned char)s[i]);
    w->k[n]=0;return true;
}
static inline bool ep_letter(unsigned char c){return isalnum(c)||c>=128;}
static inline EpTokens ep_tokens(EpSpan s){
    EpTokens t={0};const char*p=s.a;bool comma=false;
    while(p<s.z){
        while(p<s.z&&!ep_letter((unsigned char)*p)){if(*p==',')comma=true;p++;}
        if(p==s.z)break;
        const char*a=p;char k[80];size_t n=0;
        while(p<s.z){
            unsigned char c=(unsigned char)*p;
            if(p+2<s.z&&!memcmp(p,"’",3)){if(n+1>=sizeof k){t.bad=true;return t;}k[n++]='\'';p+=3;continue;}
            if(!ep_letter(c)&&!(p>a&&(c=='\''||c=='-')&&p+1<s.z&&ep_letter((unsigned char)p[1])))break;
            if(n+1>=sizeof k){t.bad=true;return t;}k[n++]=(char)tolower(c);p++;
        }
        k[n]=0;
        if(n>3&&!strcmp(k+n-3,"n't")){
            k[n-3]=0;const char*base=k;if(!strcmp(k,"ca"))base="can";if(!strcmp(k,"wo"))base="will";if(!strcmp(k,"sha"))base="shall";
            if(!ep_put(&t,a,p,base,strlen(base),comma)||!ep_put(&t,a,p,"not",3,false)){t.bad=true;return t;}
        }else if(!strcmp(k,"cannot")){
            if(!ep_put(&t,a,p,"can",3,comma)||!ep_put(&t,a,p,"not",3,false)){t.bad=true;return t;}
        }else if(!ep_put(&t,a,p,k,n,comma)){t.bad=true;return t;}
        comma=false;
    }return t;
}
static inline bool ep_sentence(const char**p,EpSpan*s){
    while(**p&&isspace((unsigned char)**p))(*p)++;
    if(!**p)return false;
    s->a=*p;bool quoted=false;
    while(**p){
        char c=**p;
        if(c=='"')quoted=!quoted;
        if(!strncmp(*p,"“",3)){quoted=true;*p+=3;continue;}
        if(!strncmp(*p,"”",3)){quoted=false;*p+=3;continue;}
        if(!quoted&&(c==';'||c=='!'||c=='?'||c=='\n'||c=='.')){
            if(c=='.'&&*p>s->a&&isdigit((unsigned char)(*p)[-1])&&isdigit((unsigned char)(*p)[1])){(*p)++;continue;}
            if(c=='.'&&(*p)[1]&&!isspace((unsigned char)(*p)[1])){(*p)++;continue;}
            (*p)++;break;
        }(*p)++;
    }s->z=*p;return s->a<s->z;
}
static inline bool ep_clean(EpSpan s){
    for(const char*p=s.a;p<s.z;p++){
        if(*p=='"'||*p=='?'||*p=='('||*p==')'||*p=='['||*p==']')return false;
        if(s.z-p>=3&&(!memcmp(p,"“",3)||!memcmp(p,"”",3)))return false;
    }return true;
}
static inline bool ep_aux(const char*s){return EP_IS(s,"do","does","did","is","are","am","was","were","be","being","been","have","has","had","can","could","would","will","may","might","must","shall","should");}
static inline bool ep_do(const char*s){return EP_IS(s,"do","does","did");}
static inline bool ep_be(const char*s){return EP_IS(s,"is","am","are","was","were");}
static inline bool ep_det(const char*s){return EP_IS(s,"a","an","the");}
static inline bool ep_pron(const char*s){return EP_IS(s,"he","she","it","they","we","you","i","him","her","them","us","me","this","that","these","those");}
static inline bool ep_prep(const char*s){return EP_IS(s,"in","on","at","with","by","for","from","to","into","of","about","over","under","near","before","after","during","through","around","between","among","without","as","beside","inside","outside","behind","while","since","until","beneath","across","against","upon");}
static inline bool ep_conj(const char*s){return EP_IS(s,"and","but","or","nor","yet","so","although","though","because","whereas","when","while","if","unless");}
static inline bool ep_uncertain(const char*s){return EP_IS(s,"perhaps","maybe","possibly","probably","apparently","allegedly","hypothetically","supposedly","almost","hardly","rarely","seldom","only","former","formerly","pretended","seemed","whether","if","unless","or","nor");}
static inline bool ep_report(const char*s){return EP_IS(s,"said","says","say","told","tell","tells","thought","thinks","think","believed","believes","believe","claimed","claims","claim","reported","reports","report","wanted","wants","want","hoped","hopes","hope","planned","plans","plan","wished","wishes","wish","asked","asks","ask","expected","expects","expect","imagined","imagines","imagine","seemed","seems","seem","pretended","pretends","pretend");}
static inline bool ep_adv(const char*s){
    return EP_IS(s,"also","just","really","quietly","quickly","slowly","suddenly","finally","then","already","carefully","immediately","eventually","silently","briefly","later","soon","still","again","recently","happily","eagerly","gently","loudly","successfully","accidentally");
}
static inline bool ep_neg(const char*s){return EP_IS(s,"not","never","no");}
static inline bool ep_np(const EpTokens*t,EpRange r,bool pron){
    if(r.a>=r.z||r.z>t->n||r.z-r.a>10)return false;
    if(ep_pron(t->w[r.a].k))return pron&&r.z-r.a==1;
    if(ep_det(t->w[r.z-1].k))return false;
    for(size_t j=r.a;j<r.z;j++){
        const char*s=t->w[j].k;
        if(ep_aux(s)||ep_uncertain(s)||ep_conj(s)||ep_neg(s)||ep_pron(s)||ep_adv(s)||(ep_prep(s)&&!EP_IS(s,"of"))||EP_IS(s,"who","whom","what","which","where","why","how","whose","there","here","all","each","every","some","any","many","most","several"))return false;
        if(j>r.a&&t->w[j].comma)return false;
    }return true;
}
static inline bool ep_same(const EpTokens*x,EpRange a,const EpTokens*y,EpRange b,bool noun){
    if(a.a<a.z&&ep_det(x->w[a.a].k))a.a++;
    if(b.a<b.z&&ep_det(y->w[b.a].k))b.a++;
    if(a.a==a.z||a.z-a.a!=b.z-b.a)return false;
    for(size_t j=0;j<a.z-a.a;j++){
        const EpWord*u=x->w+a.a+j,*v=y->w+b.a+j;
        if(strcmp(u->k,v->k)&&(!noun||u->name||v->name||!lexical_noun_equal(u->k,v->k)))return false;
    }return true;
}
static inline bool ep_lemma(const Knowledge*k,const char*s,unsigned forms,const char*expected,char out[80]){
    LexVerbs v={0};LexVerb chosen={0};
    if(!lexical_verbs(k,s,&v)||v.limited||!lexical_select(&v,forms,expected,&chosen)||!chosen.known)return false;
    if(out)snprintf(out,80,"%s",chosen.lemma);
    return true;
}
static inline bool ep_range_add(ChatBuf*b,const EpTokens*t,EpRange r){
    if(r.a>=r.z||r.z>t->n)return false;
    for(size_t j=r.a;j<r.z;j++){
        if(j>r.a&&!cb_add(b," "))return false;
        /* Preserve names, but store normalized lexical contractions. */
        if(t->w[j].raw.z-t->w[j].raw.a==(ptrdiff_t)strlen(t->w[j].k)){
            if(!cb_addn(b,t->w[j].raw.a,(size_t)(t->w[j].raw.z-t->w[j].raw.a)))return false;
        }else if(!cb_add(b,t->w[j].k))return false;
    }return true;
}
static inline bool ep_safe_words(const EpTokens*t,EpRange r,bool modal){
    if(t->bad||r.z>t->n)return false;
    for(size_t j=r.a;j<r.z;j++){
        const char*s=t->w[j].k;
        if(ep_uncertain(s)||(!modal&&EP_IS(s,"may","might","would","could","should","will","must"))||ep_report(s))return false;
    }return true;
}
static inline void ep_pick(EpPick*p,int v,EpSpan a,EpSpan b){
    if(!v)return;
    if(p->truth&&p->truth!=v){p->conflict=true;return;}
    if(!p->truth){p->truth=v;p->a=a;p->b=b;}
}
static inline bool ep_finish(EpPick*p,Evidence*out,bool*polar,const char*source,const char*version){
    if(p->failed)return false;
    if(!p->truth||p->conflict)return true;
    ChatBuf proof={0};
    bool ok=cb_addn(&proof,p->a.a,(size_t)(p->a.z-p->a.a));
    if(ok&&p->b.a&&p->b.a!=p->a.a)ok=cb_add(&proof,"\n")&&cb_addn(&proof,p->b.a,(size_t)(p->b.z-p->b.a));
    if(ok)ok=evidence_add(out,p->truth>0?"一致":"反証",source,proof.s,version);
    free(proof.s);if(ok)*polar=true;return ok;
}
/* Shared validator on a finite, reconstructed proposition. The caller must
 * retain original proof and establish the grammatical projection separately. */
bool reading_next_assertion(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_polar_event(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static inline int ep_validate(const Knowledge*k,const char*sentence,const char*q,bool*failed){
    Evidence x={0};bool p=false;
    bool ok=reading_next_assertion(k,sentence,NULL,q,&x,&p);
    if(ok&&!x.n)ok=reading_exp_polar_event(k,sentence,NULL,q,&x,&p);
    int v=0;if(ok&&x.n&&p){for(size_t i=0;i<x.n;i++){int a=chat_equal(x.e[i].value,"一致")?1:chat_equal(x.e[i].value,"反証")?-1:0;if(v&&a!=v){v=0;break;}v=a;}}
    evidence_free(&x);if(!ok)*failed=true;return v;
}
#endif
