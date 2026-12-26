/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 発話・認識・意図・感情の報告座標。補文を独立した事実とみなさず、
 * 報告者・述語・受け手・内容・時制・否定を保持する。 */
enum { RR_MAX=160 };
typedef struct { const char *a,*z; char key[64]; } RRWord;
typedef struct { RRWord w[RR_MAX]; size_t n; bool limited; } RRWords;
typedef struct { size_t a,z; } RRSpan;
typedef struct { const char *base,*past,*third; unsigned kind; } RRVerb;
enum { RR_REPORT=1,RR_RECEIVER=2,RR_THINK=4,RR_INTENT=8,RR_FEEL=16,RR_ASK=32 };
static const RRVerb verbs[]={
    {"say","said","says",RR_REPORT},{"tell","told","tells",RR_REPORT|RR_RECEIVER},
    {"report","reported","reports",RR_REPORT},{"state","stated","states",RR_REPORT},
    {"announce","announced","announces",RR_REPORT},{"explain","explained","explains",RR_REPORT},
    {"mention","mentioned","mentions",RR_REPORT},{"reply","replied","replies",RR_REPORT},
    {"answer","answered","answers",RR_REPORT},{"respond","responded","responds",RR_REPORT},
    {"claim","claimed","claims",RR_REPORT},{"admit","admitted","admits",RR_REPORT},
    {"agree","agreed","agrees",RR_REPORT},{"promise","promised","promises",RR_REPORT},
    {"warn","warned","warns",RR_REPORT|RR_RECEIVER},{"inform","informed","informs",RR_REPORT|RR_RECEIVER},
    {"remind","reminded","reminds",RR_REPORT|RR_RECEIVER},{"ask","asked","asks",RR_ASK|RR_RECEIVER},
    {"think","thought","thinks",RR_THINK},{"believe","believed","believes",RR_THINK},
    {"know","knew","knows",RR_THINK},{"realize","realized","realizes",RR_THINK},
    {"discover","discovered","discovers",RR_THINK},{"learn","learned","learns",RR_THINK},
    {"find","found","finds",RR_THINK},{"remember","remembered","remembers",RR_THINK},
    {"notice","noticed","notices",RR_THINK},{"suspect","suspected","suspects",RR_THINK},
    {"expect","expected","expects",RR_THINK},{"decide","decided","decides",RR_INTENT},
    {"want","wanted","wants",RR_INTENT},{"hope","hoped","hopes",RR_INTENT},
    {"plan","planned","plans",RR_INTENT},{"intend","intended","intends",RR_INTENT},
    {"try","tried","tries",RR_INTENT},{"wish","wished","wishes",RR_INTENT},
    {"feel","felt","feels",RR_FEEL},{"fear","feared","fears",RR_FEEL},
    {"worry","worried","worries",RR_FEEL},{"regret","regretted","regrets",RR_FEEL},
    {"love","loved","loves",RR_FEEL},{"hate","hated","hates",RR_FEEL},
    {"like","liked","likes",RR_FEEL},{"prefer","preferred","prefers",RR_FEEL}
};
static bool rr_one(const char*s,const char*const*v){for(size_t j=0;v[j];j++)if(!strcmp(s,v[j]))return true;return false;}
static bool rr_char(unsigned char c){return isalnum(c)||c>=128||c=='\''||c=='-';}
static RRWords rr_words(const char*a,const char*z){
    RRWords t={0};
    while(a<z){
        while(a<z&&!rr_char((unsigned char)*a))a++;
        if(a==z)break;
        if(t.n==RR_MAX){t.limited=true;break;}
        RRWord*w=t.w+t.n++;w->a=a;size_t n=0;
        while(a<z&&rr_char((unsigned char)*a)){if(n<63)w->key[n++]=(char)tolower((unsigned char)*a);a++;}
        w->key[n]=0;w->z=a;
    }
    return t;
}
static bool rr_eq(const RRWords*t,size_t i,const char*s){return i<t->n&&!strcmp(t->w[i].key,s);}
static const RRVerb *rr_verb(const RRWords*t,size_t i,unsigned*f){
    if(i>=t->n)return NULL;
    for(size_t j=0;j<sizeof verbs/sizeof *verbs;j++){
        const RRVerb*v=verbs+j;
        if(rr_eq(t,i,v->base)){*f=LX_BASE;return v;}
        if(rr_eq(t,i,v->past)){*f=LX_PAST;return v;}
        if(rr_eq(t,i,v->third)){*f=LX_THIRD;return v;}
    }
    return NULL;
}
static bool rr_pron(const char*s){
    static const char*const v[]={"i","me","you","he","she","it","him","her","we","us","them","they","this","that","someone","everybody",NULL};
    return rr_one(s,v);
}
static bool rr_det(const char*s){static const char*const v[]={"a","an","the",NULL};return rr_one(s,v);}
static bool rr_scope(const RRWords*t,size_t a,size_t z){
    static const char*const v[]={"if","unless","although","whether","maybe","perhaps","possibly","probably","allegedly","reportedly","would","could","might","may","should","must","will","can","or",NULL};
    for(size_t j=a;j<z;j++)if(rr_one(t->w[j].key,v))return false;
    return true;
}
static bool rr_nominal(const RRWords*t,size_t a,size_t z){
    static const char*const v[]={"because","that","whether","when","where","after","before","while","then","and","or","but","not","never","did","does","do","is","am","was","were","are","has","have","had","to","in","on","at","of","by","from",NULL};
    if(a>=z||z-a>10||!rr_scope(t,a,z))return false;
    for(size_t j=a;j<z;j++){
        unsigned f=0;if(rr_one(t->w[j].key,v)||rr_verb(t,j,&f))return false;
        if(j>a&&rr_pron(t->w[j].key))return false;
    }
    return true;
}
static bool rr_equal(const RRWords*a,RRSpan x,const RRWords*b,RRSpan y,bool nominal){
    if(nominal){while(x.a<x.z&&rr_det(a->w[x.a].key))x.a++;while(y.a<y.z&&rr_det(b->w[y.a].key))y.a++;}
    if(x.z-x.a!=y.z-y.a||x.a==x.z)return false;
    for(size_t j=0;j<x.z-x.a;j++)if(strcmp(a->w[x.a+j].key,b->w[y.a+j].key))return false;
    return true;
}
static char *rr_span(const RRWords*t,RRSpan s){
    if(s.a>=s.z||s.z>t->n)return NULL;
    return chat_slice(t->w[s.a].a,(size_t)(t->w[s.z-1].z-t->w[s.a].a));
}
typedef struct {RRSpan actor,receiver,content;const RRVerb*v;unsigned form;bool negative;} RRFrame;
static bool rr_frame(const RRWords*t,RRFrame*f){
    if(t->limited||t->n<3)return false;
    size_t v=t->n,subz=0;unsigned form=0;
    for(size_t j=1;j<t->n;j++){
        unsigned vf=0;const RRVerb*r=rr_verb(t,j,&vf);if(!r)continue;
        size_t a=j;bool neg=false;
        if(a>1&&rr_eq(t,a-1,"not")){neg=true;a--;}
        if(a>1&&(rr_eq(t,a-1,"did")||rr_eq(t,a-1,"does")||rr_eq(t,a-1,"do"))){
            if(vf!=LX_BASE)continue;
            vf=rr_eq(t,a-1,"did")?LX_PAST:rr_eq(t,a-1,"does")?LX_THIRD:LX_BASE;a--;
        }else if(neg)continue;
        if(!rr_nominal(t,0,a)||!rr_scope(t,0,a))continue;
        v=j;subz=a;form=vf;f->v=r;f->negative=neg;break;
    }
    if(v==t->n||v+1>=t->n)return false;
    f->actor=(RRSpan){0,subz};f->form=form;
    size_t a=v+1,marker=t->n;
    for(size_t j=a;j<t->n;j++)if(rr_eq(t,j,"that")||rr_eq(t,j,"whether")||rr_eq(t,j,"if")||rr_eq(t,j,"to")||
        ((f->v->kind&RR_ASK)&&(rr_eq(t,j,"what")||rr_eq(t,j,"where")||rr_eq(t,j,"when")||rr_eq(t,j,"why")||rr_eq(t,j,"how")||rr_eq(t,j,"who")))){marker=j;break;}
    if((f->v->kind&RR_RECEIVER)&&marker>a&&marker<t->n&&rr_nominal(t,a,marker)){
        f->receiver=(RRSpan){a,marker};a=marker;
    }else if((f->v->kind&RR_RECEIVER)&&marker==t->n){
        /* A receiver without an explicit complement is not an answerable report. */
        return false;
    }
    if(rr_eq(t,a,"that"))a++;
    /* Preserve whether/if/to and any negation inside the reported content. */
    if(a>=t->n)return false;
    f->content=(RRSpan){a,t->n};return true;
}
typedef enum {RR_UNKNOWN,RR_CONTENT,RR_ACTOR,RR_RECIPIENT,RR_POLAR} RRAsk;
typedef struct {RRFrame f;RRAsk ask;bool do_only;} RRQuery;
static bool rr_query(const RRWords*t,RRQuery*q){
    if(t->limited||t->n<3)return false;
    bool who=rr_eq(t,0,"who")||rr_eq(t,0,"whom"),what=rr_eq(t,0,"what"),how=rr_eq(t,0,"how");
    size_t a=(who||what||how)?1:0;
    if(a>=t->n)return false;
    bool inverted=rr_eq(t,a,"did")||rr_eq(t,a,"does")||rr_eq(t,a,"do");
    unsigned tense=inverted?(rr_eq(t,a,"did")?LX_PAST:rr_eq(t,a,"does")?LX_THIRD:LX_BASE):0;
    if(inverted)a++;
    else if(!who)return false;
    bool neg=false;size_t v=t->n;
    for(size_t j=a;j<t->n;j++){
        unsigned f=0;const RRVerb*r=rr_verb(t,j,&f);
        if(!r||(inverted&&f!=LX_BASE))continue;
        size_t z=j;if(z>a&&rr_eq(t,z-1,"not")){z--;neg=true;}
        if(inverted&&!rr_nominal(t,a,z))continue;
        if(!inverted&&j!=a)continue;
        v=j;q->f.v=r;q->f.form=inverted?tense:f;
        q->f.actor=(RRSpan){a,z};q->f.negative=neg;break;
    }
    if(v==t->n)return false;
    if(!rr_scope(t,0,v))return false;
    if(how&&!(q->f.v->kind&RR_FEEL))return false;
    q->ask=(what||how)?RR_CONTENT:who?(inverted?RR_RECIPIENT:RR_ACTOR):RR_POLAR;
    if(q->ask==RR_RECIPIENT&&!(q->f.v->kind&RR_RECEIVER))return false;
    if(inverted&&q->f.actor.z-q->f.actor.a==1&&rr_pron(t->w[q->f.actor.a].key))return false;
    size_t end=t->n,b=v+1;
    if(q->ask==RR_CONTENT&&end>=b+2&&rr_eq(t,end-1,"do")&&rr_eq(t,end-2,"to")&&(q->f.v->kind&RR_INTENT)){end-=2;q->do_only=true;}
    if(q->ask==RR_CONTENT&&b<end&&(q->f.v->kind&RR_RECEIVER)){
        if(!rr_nominal(t,b,end))return false;
        q->f.receiver=(RRSpan){b,end};b=end;
    }
    if((q->ask==RR_ACTOR||q->ask==RR_POLAR)&&(q->f.v->kind&RR_RECEIVER)){
        size_t m=b;while(m<end&&!rr_eq(t,m,"that")&&!rr_eq(t,m,"to")&&!rr_eq(t,m,"whether")&&!rr_eq(t,m,"if"))m++;
        if(m>b&&rr_nominal(t,b,m)){q->f.receiver=(RRSpan){b,m};b=m;}
    }
    if(rr_eq(t,b,"that"))b++;
    q->f.content=(RRSpan){b,end};
    if(q->ask==RR_CONTENT&&b<end)return false;
    if(q->ask==RR_POLAR&&b==end)return false;
    if(q->ask==RR_ACTOR&&b==end&&q->f.receiver.a==q->f.receiver.z)return false;
    return true;
}
static bool rr_match(const RRWords*t,const RRFrame*f,const RRWords*q,const RRQuery*r){
    if(f->v!=r->f.v||f->form!=r->f.form)return false;
    if(r->ask!=RR_ACTOR&&!rr_equal(t,f->actor,q,r->f.actor,true))return false;
    if(r->ask!=RR_POLAR&&f->negative!=r->f.negative)return false;
    if(r->f.receiver.a<r->f.receiver.z&&!rr_equal(t,f->receiver,q,r->f.receiver,true))return false;
    if(r->f.content.a<r->f.content.z&&!rr_equal(t,f->content,q,r->f.content,false))return false;
    if(r->do_only&&!rr_eq(t,f->content.a,"to"))return false;
    if(r->ask==RR_ACTOR&&(f->actor.z-f->actor.a==1&&rr_pron(t->w[f->actor.a].key)))return false;
    if(r->ask==RR_RECIPIENT&&(f->receiver.a==f->receiver.z||(f->receiver.z-f->receiver.a==1&&rr_pron(t->w[f->receiver.a].key))))return false;
    return true;
}
bool reading_report_projection(const Knowledge*k,const char*body,const char*question,Evidence*out,bool*polar){
    (void)k;*polar=false;
    if(!body||!question||strlen(body)>65536||strlen(question)>4096)return true;
    RRWords q=rr_words(question,question+strlen(question));RRQuery r={0};if(!rr_query(&q,&r))return true;
    const char*p=body;char*value=NULL,*source=NULL;bool conflict=false,ok=true;
    while(*p&&ok&&!conflict){
        while(*p&&isspace((unsigned char)*p))p++;
        const char*a=p;bool quoted=false;
        while(*p){if(*p=='"'||!strncmp(p,"“",3)||!strncmp(p,"”",3))quoted=true;
            if(strchr(".!?;\n",*p))break;
            p++;
        }
        const char*z=p;bool interrogative=*p=='?';if(*p)p++;
        if(quoted||interrogative||a==z)continue;
        RRWords t=rr_words(a,z);RRFrame f={0};
        if(!rr_frame(&t,&f)||!rr_match(&t,&f,&q,&r))continue;
        RRSpan answer=r.ask==RR_ACTOR?f.actor:r.ask==RR_RECIPIENT?f.receiver:f.content;
        if(r.do_only)answer.a++;
        if(r.ask!=RR_POLAR&&answer.a==answer.z)continue;
        char*v=r.ask==RR_POLAR?chat_dup(f.negative==r.f.negative?"一致":"反証"):rr_span(&t,answer);
        char*s=chat_slice(a,(size_t)(z-a));
        if(!v||!s){free(v);free(s);ok=false;break;}
        if(value){if(!chat_equal(value,v))conflict=true;free(v);free(s);}
        else{value=v;source=s;}
    }
    if(ok&&!conflict&&value){ok=evidence_add(out,value,"提示資料（報告・認識・意図の補文）",source,"reading-report-projection-v1");if(ok)*polar=r.ask==RR_POLAR;}
    free(value);free(source);return ok;
}
