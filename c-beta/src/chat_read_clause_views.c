/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 同じ原文節の文法的視点を増やす。受動・倒置・前置修飾・
 * 関係節から独立に観測可能な命題を取り出し、質問は既存の
 * 読解作用へ再投入する。採否・真理は新しく実装しない。 */
#define CV_N 128
#define CV_MAX 40
typedef struct {const char*a,*z;char key[80];} CVWord;
typedef struct {CVWord w[CV_N];size_t n;bool limited;} CVTokens;
typedef struct {const char*a,*z;} CVSpan;
typedef struct {char*text;CVSpan source;} CVView;
typedef struct {CVView v[CV_MAX];size_t n;} CVViews;
bool reading_registry_direct(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool reading_registry_extensions(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool);
static bool cv_one(const char*s,const char*const*v){for(size_t j=0;v[j];j++)if(!strcmp(s,v[j]))return true;return false;}
static bool cv_char(unsigned char c){return isalnum(c)||c>=128||c=='\''||c=='-';}
static CVTokens cv_parse(CVSpan s){
    CVTokens t={0};
    while(s.a<s.z){
        while(s.a<s.z&&!cv_char((unsigned char)*s.a))s.a++;
        if(s.a==s.z)break;
        if(t.n==CV_N){t.limited=true;break;}
        CVWord*w=t.w+t.n++;w->a=s.a;size_t n=0;
        while(s.a<s.z&&cv_char((unsigned char)*s.a)){if(n<79)w->key[n++]=(char)tolower((unsigned char)*s.a);s.a++;}
        w->key[n]=0;w->z=s.a;
    }return t;
}
static bool cv_eq(const CVTokens*t,size_t i,const char*s){return i<t->n&&!strcmp(t->w[i].key,s);}
static bool cv_be(const char*s){static const char*const v[]={"is","am","are","was","were",NULL};return cv_one(s,v);}
static bool cv_aux(const char*s){static const char*const v[]={"is","am","are","was","were","do","does","did","has","have","had","will","would","should","could","can","may","might","must",NULL};return cv_one(s,v);}
static bool cv_prep(const char*s){static const char*const v[]={"in","on","at","by","with","to","from","near","inside","outside","through","along","over","under","during","before","after","since","until","for","around","beyond","beside","behind","between","within","across",NULL};return cv_one(s,v);}
static bool cv_verb(const Knowledge*k,const CVWord*w,unsigned f){return lexical_verb_known(k,w->key,f);}
static bool cv_finite(const Knowledge*k,const CVWord*w){return cv_aux(w->key)||cv_verb(k,w,LX_PAST|LX_THIRD);}
static bool cv_risk(const CVTokens*t){
    static const char*const v[]={"if","unless","whether","would","could","may","might","perhaps","possibly","probably","allegedly","reportedly","suppose","imagine","wanted","wants","hoped","believed","thought","suggested","claimed","reported","said","told","asked","seemed","appeared","planned","tried","intended","or","not","never",NULL};
    for(size_t j=0;j<t->n;j++)if(cv_one(t->w[j].key,v))return true;
    return false;
}
static CVSpan cv_part(const CVTokens*t,size_t a,size_t z){return a<z&&z<=t->n?(CVSpan){t->w[a].a,t->w[z-1].z}:(CVSpan){0};}
static bool cv_append(ChatBuf*b,CVSpan s){return s.a&&s.z>s.a&&cb_addn(b,s.a,(size_t)(s.z-s.a));}
static void cv_add(CVViews*r,ChatBuf*b,CVSpan proof){
    char*s=cb_take(b);if(!s)return;
    if(r->n>=CV_MAX||strlen(s)>1800){free(s);return;}
    for(size_t i=0;i<r->n;i++)if(chat_equal(s,r->v[i].text)){free(s);return;}
    r->v[r->n++]=(CVView){s,proof};
}
static bool cv_gap(const CVTokens*t,size_t i,const char*delims){
    if(i==0||i>=t->n)return false;
    for(const char*p=t->w[i-1].z;p<t->w[i].a;p++)if(strchr(delims,*p))return true;
    return false;
}
static bool cv_nominal(const Knowledge*k,const CVTokens*t,size_t a,size_t z){
    if(a>=z||z-a>12)return false;
    static const char*const ban[]={"not","never","who","which","that","because","while","if","when","where","why","but","then",NULL};
    for(size_t j=a;j<z;j++){
        if(cv_one(t->w[j].key,ban)||cv_aux(t->w[j].key))return false;
        if(j>a&&cv_verb(k,t->w+j,LX_PAST|LX_THIRD)&&!isupper((unsigned char)*t->w[j].a)&&strcmp(t->w[j-1].key,"the"))return false;
    }return true;
}
static void cv_fronted(const Knowledge*k,const CVTokens*t,CVSpan proof,CVViews*r){
    if(t->n<5||!cv_prep(t->w[0].key))return;
    size_t comma=t->n;
    for(size_t j=2;j<t->n;j++)if(cv_gap(t,j,",")){comma=j;break;}
    if(comma<t->n&&comma+2<t->n&&cv_nominal(k,t,1,comma)){
        bool finite=false;
        for(size_t j=comma+1;j<t->n;j++)if(cv_finite(k,t->w+j))finite=true;
        if(finite){
            ChatBuf b={0};cv_append(&b,cv_part(t,comma,t->n));cb_add(&b," ");cv_append(&b,cv_part(t,0,comma));cb_add(&b,".");cv_add(r,&b,proof);
        }
    }
    /* Locative inversion retains the place phrase and the actual subject. */
    static const char*const inv[]={"stood","sat","lay","lived","was","were","is","are","remained","rested",NULL};
    for(size_t j=2;j+1<t->n&&j<12;j++){
        if(!cv_one(t->w[j].key,inv)||!cv_nominal(k,t,1,j)||!cv_nominal(k,t,j+1,t->n))continue;
        ChatBuf b={0};cv_append(&b,cv_part(t,j+1,t->n));cb_add(&b," ");cv_append(&b,cv_part(t,j,j+1));cb_add(&b," ");cv_append(&b,cv_part(t,0,j));cb_add(&b,".");cv_add(r,&b,proof);
        break;
    }
}
static void cv_passive(const Knowledge*k,const CVTokens*t,CVSpan proof,CVViews*r){
    if(t->n<5)return;
    size_t cop=t->n;
    for(size_t j=1;j+2<t->n&&j<10;j++)if(cv_be(t->w[j].key)){cop=j;break;}
    if(cop==t->n||!cv_nominal(k,t,0,cop))return;
    size_t participle=cop+1;
    /* Keep the explicit singular/plural tense and the agent coordinate. */
    if(participle+2>=t->n)return;
    LexVerbs inf={0};LexVerb v={0};
    if(!lexical_verbs(k,t->w[participle].key,&inf)||!lexical_select(&inf,LX_PART,NULL,&v))return;
    size_t by=participle+1;
    /* A direct by-agent is necessary. Preceding modifiers may not be removed. */
    if(!cv_eq(t,by,"by")||by+1>=t->n)return;
    size_t end=by+1;
    while(end<t->n&&!cv_prep(t->w[end].key)&&!cv_eq(t,end,"and")&&!cv_eq(t,end,"but")&&!cv_gap(t,end,","))end++;
    if(!cv_nominal(k,t,by+1,end))return;
    bool past=cv_eq(t,cop,"was")||cv_eq(t,cop,"were");
    bool plural=lexical_nominal_plural(t->w[end-1].key)||cv_eq(t,by+1,"they");
    char*verb=NULL;if(!lexical_realize(k,v.lemma,past?LX_PAST:plural?LX_BASE:LX_THIRD,&verb)||!verb){free(verb);return;}
    ChatBuf b={0};cv_append(&b,cv_part(t,by+1,end));cb_add(&b," ");cb_add(&b,verb);cb_add(&b," ");cv_append(&b,cv_part(t,0,cop));
    /* The original patient remains subject of a coordinated active
       continuation; never attach it to the by-agent. Keep only explicit
       adjuncts before that coordination. */
    size_t tail=end;
    if(end<t->n&&cv_prep(t->w[end].key)){
        tail=end+1;
        while(tail<t->n&&!cv_eq(t,tail,"and")&&!cv_eq(t,tail,"but")&&!cv_gap(t,tail,","))tail++;
        cb_add(&b," ");cv_append(&b,cv_part(t,end,tail));
    }
    cb_add(&b,".");cv_add(r,&b,proof);free(verb);
}
static void cv_relative(const Knowledge*k,const CVTokens*t,CVSpan proof,CVViews*r){
    if(t->n<5)return;
    size_t rel=t->n;
    for(size_t j=1;j+2<t->n&&j<10;j++)if(cv_eq(t,j,"who")||cv_eq(t,j,"which")||cv_eq(t,j,"that")){rel=j;break;}
    if(rel==t->n||!cv_nominal(k,t,0,rel)||!cv_finite(k,t->w+rel+1))return;
    size_t end=t->n;
    /* The second finite verb closes a relative clause. Where morphology
       is ambiguous, require clause-separating punctuation or a clear verb
       that is not a preceding noun's plural suffix. */
    for(size_t j=rel+2;j<t->n;j++){
        if(!cv_finite(k,t->w+j)||cv_prep(t->w[j-1].key)||cv_aux(t->w[j-1].key)||
            cv_eq(t,j-1,"a")||cv_eq(t,j-1,"an")||cv_eq(t,j-1,"the")||cv_eq(t,j-1,"and")||cv_eq(t,j-1,"but"))continue;
        if(cv_gap(t,j,",")||cv_be(t->w[j].key)||cv_verb(k,t->w+j,LX_PAST)){end=j;break;}
    }
    if(end==t->n||end<rel+2)return;
    /* A unique source referent is still required by the downstream
       participant and candidate-agreement observations. */
    ChatBuf a={0},b={0};cv_append(&a,cv_part(t,0,rel));cb_add(&a," ");cv_append(&a,cv_part(t,rel+1,end));cb_add(&a,".");cv_add(r,&a,proof);
    cv_append(&b,cv_part(t,0,rel));cb_add(&b," ");cv_append(&b,cv_part(t,end,t->n));cb_add(&b,".");cv_add(r,&b,proof);
}
static void cv_factive(const Knowledge*k,const CVTokens*t,CVSpan proof,CVViews*r){
    /* Factive complement is only used when explicitly asserted; a
       reported belief/intent never reaches this path. */
    static const char*const words[]={"discovered","realized","realised","learned","learnt","noticed","found",NULL};
    for(size_t j=1;j+3<t->n&&j<8;j++){
        if(!cv_one(t->w[j].key,words)||!cv_eq(t,j+1,"that")||!cv_nominal(k,t,0,j))continue;
        bool finite=false;for(size_t z=j+3;z<t->n;z++)if(cv_finite(k,t->w+z))finite=true;
        if(!finite)return;
        ChatBuf b={0};cv_append(&b,cv_part(t,j+2,t->n));cb_add(&b,".");cv_add(r,&b,proof);break;
    }
}
static bool cv_relevant(const Knowledge*k,const CVTokens*q,const CVTokens*s){
    size_t hits=0;
    static const char*const stop[]={"the","a","an","what","where","when","who","whom","why","how","which","of","to","and","he","she","it","they","his","her","their","is","are","was","were","did","do","does","have","had","has","many","much","old","long","color","colour","name","location","year","time","day","number",NULL};
    for(size_t j=0;j<q->n;j++){
        if(cv_one(q->w[j].key,stop))continue;
        bool found=false;
        for(size_t i=0;i<s->n;i++){
            if(!strcmp(q->w[j].key,s->w[i].key)||lexical_noun_equal(q->w[j].key,s->w[i].key)){found=true;break;}
            if(cv_verb(k,q->w+j,LX_BASE)&&cv_verb(k,s->w+i,LX_PAST|LX_PART|LX_THIRD)){
                LexVerbs v={0};LexVerb chosen={0};
                if(lexical_verbs(k,s->w[i].key,&v)&&lexical_select(&v,LX_PAST|LX_PART|LX_THIRD,q->w[j].key,&chosen)){found=true;break;}
            }
        }
        if(!found)return false;
        hits++;
    }
    return hits>0;
}
static bool cv_answer(const Knowledge*k,const char*body,const ReadIndex*index,const char*q,Evidence*e,bool*polar){
    *polar=false;
    if(!reading_grounded_reason(k,body,q,e,polar))return false;
    if(e->n)return true;
    if(!reading_registry_direct(k,body,q,e,polar))return false;
    if(e->n)return true;
    if(!reading_registry_extensions(k,body,index,q,e,polar,false))return false;
    if(e->n)return true;
    if(!reading_retrieval_query(k,body,q,NULL,NULL,e,polar))return false;
    if(*polar){evidence_free(e);*polar=false;}
    return true;
}
bool reading_clause_views(const Knowledge*k,const char*body,const ReadIndex*index,const char*q,Evidence*out,bool*polar){
    if(!body||!q||!index||index->limited||strlen(body)>65536||strlen(q)>4096||out->n)return true;
    *polar=false;CVTokens query=cv_parse((CVSpan){q,q+strlen(q)});if(query.limited||query.n<2)return true;
    CVViews v={0};const char*p=body;
    while(*p&&v.n<CV_MAX){
        while(isspace((unsigned char)*p))p++;
        const char*a=p;bool quote=false;
        while(*p){
            if(*p=='"'||!strncmp(p,"“",3)||!strncmp(p,"”",3))quote=true;
            if(*p=='.'&&p>a&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)p[1])){p++;continue;}
            if(strchr(".!?;\n",*p))break;
            p++;
        }
        CVSpan proof={a,p};bool interrogative=*p=='?';if(*p)p++;
        if(quote||interrogative||proof.z-proof.a>1800||proof.z-proof.a<8)continue;
        CVTokens t=cv_parse(proof);if(t.n<4||t.limited||cv_risk(&t))continue;
        bool interesting=cv_prep(t.w[0].key);
        for(size_t j=1;j<t.n&&!interesting;j++)if(cv_eq(&t,j,"by")||cv_eq(&t,j,"who")||cv_eq(&t,j,"which")||cv_eq(&t,j,"that"))interesting=true;
        if(!interesting||!cv_relevant(k,&query,&t))continue;
        cv_fronted(k,&t,proof,&v);cv_passive(k,&t,proof,&v);cv_relative(k,&t,proof,&v);cv_factive(k,&t,proof,&v);
    }
    bool ok=true,conflict=false,pickpolar=false;Evidence pick={0};
    for(size_t j=0;j<v.n&&ok&&!conflict;j++){
        Evidence e={0};bool ep=false;CVView*x=v.v+j;
        ok=cv_answer(k,x->text,index,q,&e,&ep);
        if(ok&&e.n){
            for(size_t z=0;z<e.n;z++){
                if(pick.n&&(pickpolar!=ep||!chat_equal(pick.e[0].value,e.e[z].value))){conflict=true;break;}
                if(!pick.n){char*proof=chat_slice(x->source.a,(size_t)(x->source.z-x->source.a));
                    ok=proof&&evidence_add(&pick,e.e[z].value,"提示資料（独立節の文法視点）",proof,"reading-clause-views-v1");free(proof);pickpolar=ep;
                    if(!ok)break;}
            }
        }evidence_free(&e);
    }
    for(size_t j=0;j<v.n;j++)free(v.v[j].text);
    if(ok&&!conflict&&pick.n){*out=pick;*polar=pickpolar;return true;}
    evidence_free(&pick);return ok;
}
