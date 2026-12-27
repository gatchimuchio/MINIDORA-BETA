/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include "chat_hds_meaning.h"
#include "chat_next_discourse.h"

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

/* HDS input adapter. The existing RR parser supplies source coordinates;
 * the new operation consumes those coordinates, never re-retrieves an
 * answer by running the legacy text-to-answer provider. */
enum { HRC_NONE=0,HRC_INFINITIVE=1,HRC_DECLARATIVE=2,HRC_INTERROGATIVE=3,HRC_QUOTATION=4 };
static const RRVerb*hm_rr_verb(const char*s){
    if(!s)return NULL;
    for(size_t j=0;j<sizeof verbs/sizeof *verbs;j++)if(chat_equal(s,verbs[j].base))return verbs+j;
    return NULL;
}
static bool hm_rr_speech(const RRVerb*v){return v&&(v->kind&(RR_REPORT|RR_ASK));}
static HmTime hm_rr_time(unsigned form){return form==LX_PAST?HM_PAST:HM_PRESENT;}
static bool hm_rr_tokens(const RRWords*t){
    if(t->limited)return false;
    for(size_t j=0;j<t->n;j++)if((size_t)(t->w[j].z-t->w[j].a)>=sizeof t->w[j].key)return false;
    return true;
}
static bool hm_rr_quoted(const char*s){
    return strpbrk(s,"\"?")||strstr(s,"“")||strstr(s,"”")||strstr(s,"「")||strstr(s,"『")||strstr(s,"？");
}
static bool hm_rr_subject(const RRWords*t,RRSpan s){
    if(s.a==s.z)return true;
    for(size_t j=s.a;j<s.z;j++){
        if(rr_eq(t,j,"who")||rr_eq(t,j,"which")||rr_eq(t,j,"whose")||rr_eq(t,j,"though"))return false;
        if(j>s.a)for(const char*p=t->w[j-1].z;p<t->w[j].a;p++)if(!isspace((unsigned char)*p))return false;
    }
    return true;
}
static unsigned hm_rr_content(const RRWords*t,const RRFrame*f,RRSpan*span){
    *span=f->content;
    if(span->a==span->z)return HRC_NONE;
    if(span->a&&rr_eq(t,span->a-1,"that")){span->a--;return HRC_DECLARATIVE;}
    if(rr_eq(t,span->a,"to"))return HRC_INFINITIVE;
    if(rr_eq(t,span->a,"whether")||rr_eq(t,span->a,"if")||
       ((f->v->kind&RR_ASK)&&(rr_eq(t,span->a,"what")||rr_eq(t,span->a,"who")||
         rr_eq(t,span->a,"where")||rr_eq(t,span->a,"when")||rr_eq(t,span->a,"why")||rr_eq(t,span->a,"how"))))
        return HRC_INTERROGATIVE;
    return HRC_NONE;
}
static bool hm_rr_infinitive(const Knowledge*k,const RRWords*t,size_t a){
    if(a>=t->n||!rr_eq(t,a,"to"))return false;
    if(++a>=t->n)return false;
    if(rr_eq(t,a,"not")&&++a>=t->n)return false;
    LexVerbs v={0};
    if(!lexical_verbs(k,t->w[a].key,&v)||v.limited)return false;
    for(size_t j=0;j<v.count;j++)if(v.candidates[j].forms&LX_BASE)return true;
    return false;
}
static bool hm_rr_source_equal(const char*a,const char*b){
    if(!a||!b)return false;
    while(isspace((unsigned char)*a))a++;
    while(isspace((unsigned char)*b))b++;
    size_t x=strlen(a),y=strlen(b);
    while(x&&(isspace((unsigned char)a[x-1])||a[x-1]=='.'||a[x-1]=='!'||a[x-1]==';'))x--;
    while(y&&(isspace((unsigned char)b[y-1])||b[y-1]=='.'||b[y-1]=='!'||b[y-1]==';'))y--;
    return x==y&&!memcmp(a,b,x);
}
/* Prefer the independently parsed grammatical receiver and scope when
 * the common DocGraph already contains the same source proposition.
 * This prevents treating a perfect auxiliary or a destination as a
 * plain asserted report. Do not publish conflicting narrower parses. */
static bool hm_rr_compatible(const HmGraph*g,const HmFrame*x){
    for(size_t j=0;j<g->n;j++){
        const HmFrame*f=g->v+j;
        if(f->relation!=HM_PREDICATE||!hm_rr_source_equal(f->source,x->source))continue;
        if(!chat_equal(f->predicate,x->predicate))continue;
        if(f->scope!=HM_ASSERT||f->aspect||f->modal||f->qualifier||f->negative!=x->negative||
           f->tense!=x->tense)return false;
        if(f->role[HM_SUBJECT]&&!hm_same(f->role[HM_SUBJECT],x->role[HM_SUBJECT]))return false;
        if(f->role[HM_RECIPIENT]&&!hm_same(f->role[HM_RECIPIENT],x->role[HM_RECIPIENT]))return false;
    }
    return true;
}
static bool hm_observe_mental_details(const Knowledge*,const char*,HmGraph*);
bool hm_observe_reports(const Knowledge*k,const char*body,HmGraph*g){
    if(!k||!body||!g||!g->body)return false;
    if(strlen(body)>CHAT_DOCUMENT_MAX){g->limited=true;return true;}
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof *parts);if(!parts)return false;
    size_t n=lang_notes(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true;
    if(n==CHAT_DOCUMENT_SEGMENTS)g->limited=true;
    if(!n){const char*p=body;while(isspace((unsigned char)*p))p++;if(*p)g->limited=true;}
    for(size_t j=0;j<n&&ok;j++){
        const char*s=parts[j];
        /* The quote-aware existing segmenter never emits a report inside
           quoted material as another top-level sentence. DocGraph's
           attributed quotation coordinate is retained independently. */
        if(!chat_is_english(s)||hm_rr_quoted(s))continue;
        RRWords t=rr_words(s,s+strlen(s));RRFrame f={0};
        if(!hm_rr_tokens(&t)){g->limited=true;continue;}
        if(!rr_frame(&t,&f)||!hm_rr_subject(&t,f.actor)||!hm_rr_subject(&t,f.receiver))continue;
        if(f.receiver.a<f.receiver.z&&rr_eq(&t,f.content.a,"to")&&!hm_rr_infinitive(k,&t,f.content.a))continue;
        RRSpan comp;unsigned kind=hm_rr_content(&t,&f,&comp);
        char*a=rr_span(&t,f.actor),*b=rr_span(&t,f.receiver),*c=rr_span(&t,comp),
            *act=rr_span(&t,(RRSpan){f.actor.z,t.n});
        if(!a||!c||!act||(f.receiver.a<f.receiver.z&&!b)){free(a);free(b);free(c);free(act);ok=false;break;}
        HmFrame x={0};
        x.predicate=(char*)f.v->base;x.relation=HM_PREDICATE;x.source=(char*)s;
        x.role[HM_SUBJECT]=a;x.role[HM_RECIPIENT]=b;x.role[HM_COMPLEMENT]=c;x.action=act;
        x.scope=HM_ASSERT;x.tense=hm_rr_time(f.form);x.negative=f.negative;x.speech=hm_rr_speech(f.v);
        x.complement=kind;x.projection=true;x.parent[0]=x.parent[1]=SIZE_MAX;
        if(hm_rr_compatible(g,&x))ok=hm_graph_add(g,&x);
        free(a);free(b);free(c);free(act);
    }
    for(size_t j=0;j<n;j++)free(parts[j]);
    free(parts);return ok&&hm_observe_mental_details(k,body,g);
}
bool hm_report_surface_request(const Knowledge*k,const char*question,HmRequests*out){
    if(!k||!question||!out)return false;
    if(hm_rr_quoted(question)){ /* trailing '?' is ordinary interrogative punctuation */
        size_t n=strlen(question);if(!n||question[n-1]!='?'||strpbrk(question,"\"")||
            strstr(question,"“")||strstr(question,"”")||strstr(question,"「")||strstr(question,"『")||
            strstr(question,"？")||strchr(question,'?')!=question+n-1)return true;
    }
    RRWords t=rr_words(question,question+strlen(question));RRQuery q={0};
    if(!hm_rr_tokens(&t)||!rr_query(&t,&q)||!hm_rr_subject(&t,q.f.actor)||!hm_rr_subject(&t,q.f.receiver))return true;
    RRSpan span;unsigned kind=hm_rr_content(&t,&q.f,&span);
    /* Actor interrogative replaces (rather than includes) the finite
       predicate in the logical subject slot. */
    char*a=q.ask!=RR_ACTOR?rr_span(&t,q.f.actor):NULL;
    char*b=rr_span(&t,q.f.receiver),*c=rr_span(&t,span);
    if((q.ask!=RR_ACTOR&&!a)||(q.f.receiver.a<q.f.receiver.z&&!b)||(span.a<span.z&&!c)){
        free(a);free(b);free(c);return false;
    }
    HmRequest r={0};r.frame.predicate=(char*)q.f.v->base;r.frame.source=(char*)question;
    r.frame.relation=HM_PREDICATE;r.frame.role[HM_SUBJECT]=a;r.frame.role[HM_RECIPIENT]=b;r.frame.role[HM_COMPLEMENT]=c;
    r.frame.scope=HM_ASSERT;r.frame.tense=hm_rr_time(q.f.form);r.frame.negative=q.f.negative;
    r.frame.speech=hm_rr_speech(q.f.v);r.frame.complement=q.do_only?HRC_INFINITIVE:kind;
    r.frame.projection=true;r.frame.parent[0]=r.frame.parent[1]=SIZE_MAX;
    r.polar=q.ask==RR_POLAR;r.person=q.ask==RR_ACTOR||q.ask==RR_RECIPIENT;
    r.ask=q.ask==RR_POLAR?-1:q.ask==RR_ACTOR?HM_SUBJECT:q.ask==RR_RECIPIENT?HM_RECIPIENT:HM_COMPLEMENT;
    bool ok=hm_request_add(out,&r);free(a);free(b);free(c);return ok;
}

/* Matrix/content observations remain distinct. Content is normalized
 * only for the explicit complementizer and outer quotation delimiters. */
typedef struct {const char*a;size_t n;bool quoted;} HmRrText;
static HmRrText hm_rr_text(const char*s,bool quote){
    HmRrText v={s,s?strlen(s):0,quote};
    while(v.n&&isspace((unsigned char)*v.a)){v.a++;v.n--;}
    while(v.n&&isspace((unsigned char)v.a[v.n-1]))v.n--;
    if(v.n>=2&&v.a[0]=='"'&&v.a[v.n-1]=='"'){v.a++;v.n-=2;v.quoted=true;}
    else if(v.n>=6&&!strncmp(v.a,"“",3)&&!memcmp(v.a+v.n-3,"”",3)){v.a+=3;v.n-=6;v.quoted=true;}
    if(!v.quoted&&v.n>5&&tolower((unsigned char)v.a[0])=='t'&&tolower((unsigned char)v.a[1])=='h'&&
       tolower((unsigned char)v.a[2])=='a'&&tolower((unsigned char)v.a[3])=='t'&&isspace((unsigned char)v.a[4])){
        v.a+=5;v.n-=5;
    }
    while(v.n&&isspace((unsigned char)*v.a)){v.a++;v.n--;}
    while(v.n&&isspace((unsigned char)v.a[v.n-1]))v.n--;
    return v;
}
static HmRrText hm_rr_observed_content(const HmFrame*f){
    const char*c=f->role[HM_COMPLEMENT],*o=f->role[HM_OBJECT];
    if(c&&o&&!f->speech&&!f->role[HM_RECIPIENT]&&f->source){
        /* An explicit controller may join the infinitive only when its
           original source spans are adjacent. */
        const char*a=strstr(f->source,o);
        if(a){const char*z=a+strlen(o);while(isspace((unsigned char)*z))z++;
            if(z>a+strlen(o)&&!strncmp(z,c,strlen(c))){
                HmRrText v={a,(size_t)(z-a)+strlen(c),false};return v;
            }}
    }
    if(!c)c=f->role[HM_TOPIC];
    if(!c)c=o;
    return hm_rr_text(c,f->complement==HRC_QUOTATION);
}
static bool hm_rr_text_equal(HmRrText a,HmRrText b){
    if(!a.n||!b.n||a.quoted!=b.quoted)return false;
    size_t i=0,j=0;
    while(i<a.n&&j<b.n){
        if(isspace((unsigned char)a.a[i])&&isspace((unsigned char)b.a[j])){
            while(i<a.n&&isspace((unsigned char)a.a[i]))i++;
            while(j<b.n&&isspace((unsigned char)b.a[j]))j++;
        }else if(tolower((unsigned char)a.a[i++])!=tolower((unsigned char)b.a[j++]))return false;
    }
    return i==a.n&&j==b.n;
}
static bool hm_rr_null_content(HmRrText c){
    /* Explicit zero speech content does not establish that someone
       uttered something. Keep the literal quantifier in a content
       answer, but don't infer affirmative existential report activity. */
    if(!c.n||c.quoted)return false;
    RRWords t=rr_words(c.a,c.a+c.n);
    return (t.n==1&&rr_eq(&t,0,"nothing"))||
        (t.n==2&&rr_eq(&t,0,"no")&&(rr_eq(&t,1,"words")||rr_eq(&t,1,"word")))||
        (t.n==3&&rr_eq(&t,0,"not")&&rr_eq(&t,1,"a")&&rr_eq(&t,2,"word"));
}
static bool hm_rr_exact(const char*a,const char*b){return a&&b?chat_equal(a,b):a==b;}
static bool hm_rr_unbound(const char*s){
    if(!s||!*s)return true;
    RRWords t=rr_words(s,s+strlen(s));
    return !t.n||(t.n==1&&rr_pron(t.w[0].key));
}
static bool hm_rr_role(const char*a,const char*b){
    return !b||(!hm_rr_unbound(a)&&!hm_rr_unbound(b)&&hm_same(a,b));
}
static bool hm_rr_person(const Knowledge*k,const char*s){
    if(hm_rr_unbound(s))return false;
    const char*p=s;RRWords t=rr_words(s,s+strlen(s));
    if(t.n>1&&rr_det(t.w[0].key))p=t.w[1].a;
    LexClassResult r=LEX_UNOBSERVED;
    if(lexicon_classify(k->lexicon,p,"person",&r,NULL)&&r==LEX_CONFIRMED)return true;
    if(p!=s||!isupper((unsigned char)*p))return false;
    if(lexicon_classify(k->lexicon,p,"location",&r,NULL)&&r==LEX_CONFIRMED)return false;
    return !strpbrk(s,"\r\n;:!?()[]\"");
}
static bool hm_rr_class(const Knowledge*k,const HmGraph*g,const char*v,const char*name,HmTime t,const char**proof){
    *proof=NULL;if(!name)return true;
    if(hm_same(v,name)||lexical_noun_equal(v,name))return true;
    LexClassResult r=LEX_UNOBSERVED;
    if(lexicon_classify(k->lexicon,v,name,&r,NULL)&&r==LEX_CONFIRMED)return true;
    bool negative=false;
    for(size_t j=0;j<g->n;j++){
        const HmFrame*f=g->v+j;
        if(f->relation!=HM_CLASS||f->scope!=HM_ASSERT||f->tense!=t||!hm_same(f->role[HM_SUBJECT],v)||!f->role[HM_OBJECT])continue;
        const char*s=f->role[HM_OBJECT];RRWords a=rr_words(s,s+strlen(s));
        if(a.n>1&&rr_det(a.w[0].key))s=a.w[1].a;
        if(!hm_same(s,name)&&!lexical_noun_equal(s,name)&&
           !(lexicon_classify(k->lexicon,s,name,&r,NULL)&&r==LEX_CONFIRMED))continue;
        if(f->negative)negative=true;else *proof=f->source;
    }
    return *proof&&!negative;
}
bool hm_report_applicable(const HmRequest*q){
    if(!q||!q->frame.predicate||q->frame.japanese||q->edge_query||q->open||q->count||q->measure||q->containment||
       q->frame.relation!=HM_PREDICATE||(q->frame.aspect&HM_PASSIVE))return false;
    const RRVerb*v=hm_rr_verb(q->frame.predicate);
    if(!v&&!q->frame.speech)return false;
    return q->polar||q->ask==HM_SUBJECT||q->ask==HM_RECIPIENT||q->ask==HM_OBJECT||
        q->ask==HM_COMPLEMENT||q->ask==HM_TOPIC||(q->ask==HM_MANNER&&v&&(v->kind&RR_FEEL));
}
static bool hm_rr_add(const HmGraph*g,const HmFrame*f,const HmRequest*q,const char*type_proof,
                      const char*value,Evidence*out,bool*limited){
    if(!value||!*value||!hm_source_valid(g->body,f->source))return true;
    if(q->context_proof&&!hm_source_valid(g->body,q->context_proof))return true;
    if(type_proof&&!hm_source_valid(g->body,type_proof))return true;
    for(size_t j=0;j<out->n;j++)if(chat_equal(out->e[j].value,value))return true;
    if(out->n==CHAT_EVIDENCE_MAX){*limited=true;return true;}
    ChatBuf b={0};bool ok=cb_add(&b,f->source);
    if(ok&&q->context_proof&&!chat_equal(q->context_proof,f->source))ok=cb_add(&b,"\n")&&cb_add(&b,q->context_proof);
    if(ok&&type_proof&&!chat_equal(type_proof,f->source)&&!hm_rr_exact(type_proof,q->context_proof))ok=cb_add(&b,"\n")&&cb_add(&b,type_proof);
    if(ok)ok=evidence_add(out,value,"提示資料（共通報告主体・受け手・内容）",b.s,"hds-report-projection-v1");
    free(b.s);return ok;
}
bool hm_report_project(const Knowledge*k,const HmGraph*g,const HmRequest*q,Evidence*out,bool*limited){
    if(!k||!g||!g->body||!q||!out||!limited)return false;
    if(!hm_report_applicable(q))return true;
    const HmFrame*x=&q->frame;const RRVerb*v=hm_rr_verb(x->predicate);
    bool receiver_verb=v&&(v->kind&RR_RECEIVER);
    for(size_t j=0;j<g->n&&!*limited;j++){
        const HmFrame*f=g->v+j;
        if(f->relation!=HM_PREDICATE||f->japanese||!hm_rr_exact(f->predicate,x->predicate)||
           f->scope!=x->scope||f->scope==HM_REPORT||f->scope==HM_CONDITION||
           (x->tense!=HM_TENSE_ANY&&x->tense!=f->tense)||f->aspect!=x->aspect||
           !hm_rr_exact(f->modal,x->modal)||!hm_rr_exact(f->qualifier,x->qualifier)||
           (!q->polar&&f->negative!=x->negative))continue;
        int ask=q->ask;
        if(!q->polar&&ask==HM_OBJECT&&q->person&&receiver_verb&&!x->role[HM_RECIPIENT]&&
           !x->role[HM_COMPLEMENT]&&!x->role[HM_TOPIC]&&!x->role[HM_OBJECT])ask=HM_RECIPIENT;
        HmRrText content=hm_rr_observed_content(f);
        const char*actor=f->role[HM_SUBJECT],*recipient=f->role[HM_RECIPIENT];
        if(hm_rr_unbound(actor)||!hm_rr_role(actor,x->role[HM_SUBJECT]))continue;
        const char*b=x->role[HM_RECIPIENT];
        bool object_as_receiver=q->polar&&receiver_verb&&!b&&!x->role[HM_COMPLEMENT]&&
            x->role[HM_OBJECT]&&hm_rr_person(k,x->role[HM_OBJECT])&&recipient;
        if(object_as_receiver)b=x->role[HM_OBJECT];
        if(!hm_rr_role(recipient,b))continue;
        const char*c=x->role[HM_COMPLEMENT]?x->role[HM_COMPLEMENT]:x->role[HM_TOPIC];
        bool object_as_content=!object_as_receiver&&!c&&x->role[HM_OBJECT]&&
            !f->role[HM_OBJECT]&&content.n;
        if(object_as_content)c=x->role[HM_OBJECT];
        if(c&&!hm_rr_text_equal(content,hm_rr_text(c,x->complement==HRC_QUOTATION)))continue;
        if(x->complement&&c&&f->complement&&x->complement!=f->complement&&
           !(x->complement==HRC_DECLARATIVE||f->complement==HRC_DECLARATIVE))continue;
        bool match=true;
        for(size_t r=0;r<HM_ROLES;r++){
            if(r==HM_SUBJECT||r==HM_RECIPIENT||r==HM_COMPLEMENT||r==HM_TOPIC||
               (r==HM_OBJECT&&(object_as_content||object_as_receiver)))continue;
            if(x->role[r]&&!hm_rr_role(f->role[r],x->role[r])){match=false;break;}
        }
        if(!match)continue;
        if(q->polar){
            if(!x->role[HM_SUBJECT])continue;
            if(!c&&!x->role[HM_OBJECT]&&hm_rr_null_content(content))continue;
            /* Denial of one content or addressee does not refute an
               unrestricted question about report activity. */
            if(f->negative){
                if((content.n&&!c&&!x->role[HM_OBJECT])||(recipient&&!b))continue;
                for(size_t r=0;r<HM_ROLES;r++)if(r!=HM_SUBJECT&&r!=HM_RECIPIENT&&r!=HM_COMPLEMENT&&r!=HM_TOPIC&&r!=HM_OBJECT&&f->role[r]&&!x->role[r])match=false;
                if(!match)continue;
            }
            if(!hm_rr_add(g,f,q,NULL,f->negative==x->negative?"一致":"反証",out,limited))return false;
            continue;
        }
        const char*answer=NULL;char*owned=NULL;const char*class_proof=NULL;
        if(ask==HM_SUBJECT)answer=actor;
        else if(ask==HM_RECIPIENT)answer=recipient;
        else if(content.n){
            if(receiver_verb&&!recipient&&!f->role[HM_COMPLEMENT]&&!f->role[HM_TOPIC])continue;
            if(x->complement==HRC_INFINITIVE&&!c){
                if(content.n<=3||tolower((unsigned char)content.a[0])!='t'||tolower((unsigned char)content.a[1])!='o'||!isspace((unsigned char)content.a[2]))continue;
                content.a+=3;content.n-=3;while(content.n&&isspace((unsigned char)*content.a)){content.a++;content.n--;}
            }
            owned=chat_slice(content.a,content.n);if(!owned)return false;answer=owned;
        }
        if(answer&&*answer&&(!(ask==HM_SUBJECT||ask==HM_RECIPIENT)||!hm_rr_unbound(answer))&&
           (!q->person||hm_rr_person(k,answer))&&hm_rr_class(k,g,answer,q->class_name,f->tense,&class_proof)){
            if(!hm_rr_add(g,f,q,class_proof,answer,out,limited)){free(owned);return false;}
        }
        free(owned);
    }
    return true;
}

/* Independent coordinates for mental state, explicit infinitive control,
 * and prepositional speaker/addressee/topic. The finite matrix event is
 * distinguished from the scoped content: hoping to act, ordering
 * someone to act, and asserting that an act occurred are not equivalent.
 * Use exact original source byte spans for every observation. */
typedef enum { MG_STATE,MG_CONTROL,MG_SPEECH } MgKind;
typedef struct{
    MgKind kind;RRSpan actor,controller,content,state,topic,cause;
    const char*verb;const char*prep;HmTime tense;unsigned aspect;
    bool negative;
} MgFrame;
#define MG_IS(s,...) rr_one((s),(const char*const[]){__VA_ARGS__,NULL})
static bool mg_span(RRSpan x){return x.a<x.z;}
static bool mg_np(const Knowledge*k,const RRWords*t,size_t a,size_t z){
    if(!rr_nominal(t,a,z)||rr_det(t->w[z-1].key))return false;
    for(size_t j=a;j<z;j++){
        const char*w=t->w[j].key;
        if(MG_IS(w,"who","whom","which","whose","how","what","if","with","about","into","during","without","for","to"))return false;
        if(j>a&&!isupper((unsigned char)*t->w[j].a)&&!rr_det(t->w[j-1].key)&&
           lexical_verb_known(k,w,LX_PAST)&&!lexical_verb_known(k,w,LX_THIRD))return false;
    }
    return true;
}
static bool mg_gap(const RRWords*t,size_t j){
    if(!j||j>=t->n)return false;
    for(const char*p=t->w[j-1].z;p<t->w[j].a;p++)if(strchr(";:[]()\"",*p))return true;
    return false;
}
static bool mg_scope(const RRWords*t,size_t a,size_t z){
    if(!rr_scope(t,a,z))return false;
    for(size_t j=a;j<z;j++)
        if(mg_gap(t,j)||MG_IS(t->w[j].key,"thought","believed","said","claimed","according","supposed","pretended","alleged","perhaps","seem","seemed","appeared"))return false;
    return true;
}
static bool mg_emotion(const char*s){
    return MG_IS(s,"afraid","alarmed","amazed","amused","angry","annoyed","anxious","ashamed","astonished","bitter","bored","calm","cheerful","confident","confused","content","delighted","depressed","disappointed","discouraged","disgusted","distressed","embarrassed","envious","excited","exhausted","frightened","frustrated","furious","glad","grateful","guilty","happy","heartbroken","helpless","homesick","hopeful","horrified","impatient","insecure","irritated","jealous","joyful","lonely","miserable","nervous","offended","overjoyed","panicked","pleased","proud","regretful","relieved","resentful","restless","sad","satisfied","scared","shocked","sorry","stressed","surprised","terrified","thrilled","uneasy","unhappy","upset","worried","wonderful","joy","fear","sadness","anger","happiness","grief","disappointment","relief","excitement","shame","anxiety","pride","sorrow","guilt");
}
static bool mg_intensity(const char*s){
    return MG_IS(s,"very","rather","quite","really","extremely","deeply","slightly","somewhat","particularly","especially","so","truly","terribly","incredibly","absolutely","utterly","too","completely","a","little");
}
static bool mg_state_value(const RRWords*t,size_t a,size_t z){
    if(a>=z||z-a>11)return false;
    while(a<z){
        while(a<z&&mg_intensity(t->w[a].key))a++;
        if(a>=z||!mg_emotion(t->w[a++].key))return false;
        if(a==z)return true;
        if(!rr_eq(t,a,"and"))return false;
        a++;
    }
    return false;
}
static const char*mg_prep(const char*s){
    static const char*const x[]={"about","of","at","by","for","with","over","to","from","because","that",NULL};
    for(size_t j=0;x[j];j++)if(!strcmp(s,x[j]))return x[j];
    return NULL;
}
static bool mg_inf(const Knowledge*k,const RRWords*t,size_t a,size_t z){
    if(a>=z)return false;
    if(rr_eq(t,a,"not"))a++;
    if(a>=z||!rr_eq(t,a,"to"))return false;
    if(++a<z&&rr_eq(t,a,"not"))a++;
    if(a>=z)return false;
    /* 'to' must introduce lexical action, not a destination or topic. */
    return lexical_verb_known(k,t->w[a].key,LX_BASE);
}
static bool mg_control_verb(const char*s){
    return MG_IS(s,"want","hope","wish","expect","prefer","need","intend","plan","decide","try","attempt","promise","agree","refuse","choose","offer","volunteer","ask","tell","order","instruct","request","urge","encourage","advise","remind","warn","invite","beg","command","require","allow","permit","persuade","convince","force","help","teach");
}
static bool mg_recipient_verb(const char*s){
    return MG_IS(s,"ask","tell","order","instruct","request","urge","encourage","advise","remind","warn","invite","beg","command","require","allow","permit","persuade","convince","force","help","teach");
}
static bool mg_speech_verb(const char*s){
    return MG_IS(s,"say","tell","speak","talk","report","mention","announce","explain","describe","reply","answer","respond","warn","inform","remind","complain","apologize","apologise","thank","congratulate","praise","criticize","criticise","discuss","argue","chat","whisper","shout","yell","call","write","read","confess","recommend","suggest","promise","ask","advise","request","invite","agree","disagree","boast","laugh");
}
static bool mg_direct_person(const char*s){
    return MG_IS(s,"tell","warn","inform","remind","thank","congratulate","praise","criticize","criticise","ask","advise","invite");
}
static const char*mg_lemma(const Knowledge*k,const RRWords*t,size_t a,unsigned forms){
    if(a>=t->n)return NULL;
    static const char*const all[]={"want","hope","wish","expect","prefer","need","intend","plan","decide","try","attempt","promise","agree","refuse","choose","offer","volunteer","ask","tell","order","instruct","request","urge","encourage","advise","remind","warn","invite","beg","command","require","allow","permit","persuade","convince","force","help","teach",
        "say","speak","talk","report","mention","announce","explain","describe","reply","answer","respond","inform","complain","apologize","apologise","thank","congratulate","praise","criticize","criticise","discuss","argue","chat","whisper","shout","yell","call","write","read","confess","recommend","suggest","disagree","boast","laugh",
        "feel","be","become","grow","get","make",NULL};
    LexVerbs v={0};if(!lexical_verbs(k,t->w[a].key,&v)||v.limited)return NULL;
    for(size_t j=0;all[j];j++){LexVerb chosen={0};if(lexical_select(&v,forms,all[j],&chosen))return all[j];}
    return NULL;
}
static bool mg_aux_do(const RRWords*t,size_t j,HmTime*time,bool*negative){
    if(j>=t->n)return false;
    const char*s=t->w[j].key;
    if(!MG_IS(s,"do","does","did","don't","doesn't","didn't"))return false;
    *time=MG_IS(s,"did","didn't")?HM_PAST:HM_PRESENT;
    *negative=MG_IS(s,"don't","doesn't","didn't");return true;
}
static bool mg_source_state(const RRWords*t,size_t a,size_t z,MgFrame*f){
    if(a>=z)return false;
    size_t m=a;while(m<z&&!mg_prep(t->w[m].key))m++;
    if(!mg_state_value(t,a,m))return false;
    f->state=(RRSpan){a,m};
    if(m==z)return true;
    const char*prep=mg_prep(t->w[m].key);size_t b=m+1,c=z;
    if(b>=z)return false;
    if(!strcmp(prep,"because")){f->cause=(RRSpan){m,z};return true;}
    if(!strcmp(prep,"that")){f->content=(RRSpan){m,z};return true;}
    for(size_t j=b+1;j<z;j++)if(rr_eq(t,j,"because")){c=j;break;}
    if(c==b)return false;
    f->topic=(RRSpan){b,c};f->prep=prep;
    if(c<z)f->cause=(RRSpan){c,z};
    return true;
}
static bool mg_source_control(const Knowledge*k,const RRWords*t,size_t a,size_t z,MgFrame*f){
    for(size_t m=a;m+1<z;m++){
        if(!mg_inf(k,t,m,z))continue;
        if(m>a&&!mg_np(k,t,a,m))continue;
        /* Recipient-oriented speech with no recipient is accepted only
           when the syntax explicitly permits the speaker's request. */
        if(m==a&&mg_recipient_verb(f->verb)&&!MG_IS(f->verb,"ask","request","beg"))continue;
        f->controller=(RRSpan){a,m};f->content=(RRSpan){m,z};
        return true;
    }
    return false;
}
static bool mg_source_speech(const Knowledge*k,const RRWords*t,size_t a,size_t z,MgFrame*f){
    if(a>=z)return false;
    size_t m=z;
    for(size_t j=a;j<z;j++)if(MG_IS(t->w[j].key,"about","for","of","over","to","with")){m=j;break;}
    if(m==z)return false; /* ordinary explicit report already covered */
    const char*prep=mg_prep(t->w[m].key);if(m+1>=z)return false;
    if(MG_IS(prep,"to","with")&&mg_inf(k,t,m,z))return false;
    if(m==a&&MG_IS(prep,"to","with")){
        size_t end=z;
        for(size_t j=m+2;j<z;j++)if(MG_IS(t->w[j].key,"about","for","that","over")){end=j;break;}
        if(!mg_np(k,t,m+1,end))return false;
        f->controller=(RRSpan){m+1,end};
        if(end<z){if(end+1>=z)return false;f->prep=mg_prep(t->w[end].key);f->topic=(RRSpan){end+1,z};}
        else f->prep=prep;
        return true;
    }
    if(MG_IS(prep,"to","with")){
        if(!mg_np(k,t,m+1,z)||m==a)return false;
        f->content=(RRSpan){a,m};f->controller=(RRSpan){m+1,z};f->prep=prep;return true;
    }
    if(m>a){
        if(mg_direct_person(f->verb)&&mg_np(k,t,a,m))f->controller=(RRSpan){a,m};
        else return false;
    }
    f->prep=prep;f->topic=(RRSpan){m+1,z};return true;
}
static bool mg_observation(const Knowledge*k,const RRWords*t,MgFrame*f){
    if(t->n<3||t->limited)return false;
    for(size_t j=1;j+1<t->n&&j<14;j++){
        HmTime time=HM_PRESENT;bool neg=false,aux=mg_aux_do(t,j,&time,&neg);
        size_t v=j;unsigned aspect=0;
        if(aux){v++;if(v<t->n&&rr_eq(t,v,"not")){neg=true;v++;}}
        bool perfect=!aux&&MG_IS(t->w[j].key,"has","have","had")&&j+2<t->n;
        if(perfect){time=rr_eq(t,j,"had")?HM_PAST:HM_PRESENT;v=j+1;aspect=HM_PERFECT;if(rr_eq(t,v,"not")){v++;neg=true;}}
        if(v+1>=t->n||!mg_np(k,t,0,j)||!mg_scope(t,0,j))continue;
        const char*base=mg_lemma(k,t,v,aux?LX_BASE:perfect?LX_PART:LX_PAST|LX_THIRD|LX_BASE);
        if(!base)continue;
        if(!aux&&!perfect)time=lexical_verb_known(k,t->w[v].key,LX_PAST)&&!lexical_verb_known(k,t->w[v].key,LX_THIRD)?HM_PAST:HM_PRESENT;
        size_t a=v+1,z=t->n;if(rr_eq(t,a,"not")&&MG_IS(base,"be","feel")){neg=true;a++;}
        MgFrame x={.actor={0,j},.verb=base,.tense=time,.negative=neg,.aspect=aspect};
        if(MG_IS(base,"be","feel","become","grow","get")){
            x.kind=MG_STATE;x.verb="feel";
            if(mg_source_state(t,a,z,&x)){*f=x;return true;}
        }else if(!strcmp(base,"make")&&!neg){
            size_t e=z;while(e>a&&mg_emotion(t->w[e-1].key)==false)e--;
            if(e==z&&e>a+1&&mg_np(k,t,a,e-1)&&mg_state_value(t,e-1,e)){
                x.kind=MG_STATE;x.verb="feel";x.cause=(RRSpan){0,j};x.actor=(RRSpan){a,e-1};x.state=(RRSpan){e-1,e};*f=x;return true;
            }
        }else{
            x.kind=MG_CONTROL;
            if(mg_control_verb(base)&&mg_source_control(k,t,a,z,&x)){*f=x;return true;}
            x.kind=MG_SPEECH;
            if(mg_speech_verb(base)&&mg_source_speech(k,t,a,z,&x)){*f=x;return true;}
        }
    }
    return false;
}
static const char*mg_kind(MgKind k){return k==MG_STATE?"mental-state":k==MG_CONTROL?"mental-control":"speech-role";}
static bool hm_observe_mental_details(const Knowledge*k,const char*body,HmGraph*g){
    const char*p=g->body,*end=p+strlen(p);NDSpan s;
    if(strcmp(body,g->body))return false;
    while(nd_next_sentence(&p,end,&s)){
        if(s.z-s.a>2048||nd_suffix(s,"?")||memchr(s.a,'"',(size_t)(s.z-s.a))||
           memchr(s.a,':',(size_t)(s.z-s.a))||memchr(s.a,';',(size_t)(s.z-s.a))||
           memchr(s.a,'(',(size_t)(s.z-s.a)))continue;
        char*source=nd_slice(s);if(!source)return false;
        if(hm_rr_quoted(source)||strstr(source,"‘")||strstr(source,"’ ")){free(source);continue;}
        RRWords t=rr_words(s.a,s.z);MgFrame x={0};
        if(!hm_rr_tokens(&t)||!mg_observation(k,&t,&x)){free(source);continue;}
        HmFrame f={.predicate=(char*)x.verb,.source=source,.source_offset=(size_t)(s.a-g->body),.source_positioned=true,
            .scope=HM_ASSERT,.relation=HM_PREDICATE,.tense=x.tense,.aspect=x.aspect,.negative=x.negative,.projection=true,
            .speech=x.kind==MG_SPEECH||(x.kind==MG_CONTROL&&mg_recipient_verb(x.verb)),
            .qualifier=(char*)mg_kind(x.kind),.alias=(char*)x.prep};
        f.role[HM_SUBJECT]=rr_span(&t,x.actor);
        f.role[x.kind==MG_STATE?HM_OBJECT:HM_RECIPIENT]=rr_span(&t,x.kind==MG_STATE?x.state:x.controller);
        f.role[HM_COMPLEMENT]=rr_span(&t,x.content);f.role[HM_TOPIC]=rr_span(&t,x.topic);f.role[HM_CAUSE]=rr_span(&t,x.cause);
        bool ok=f.role[HM_SUBJECT]&&hm_graph_add(g,&f);
        for(size_t r=0;r<HM_ROLES;r++)free(f.role[r]);
        free(source);if(!ok)return false;
    }
    return true;
}

typedef enum { MQA_NONE,MQA_ACTOR,MQA_CONTROLLER,MQA_CONTENT,MQA_STATE,MQA_TOPIC,MQA_CAUSE,MQA_POLAR } MgAsk;
typedef struct{
    MgKind kind;MgAsk ask;RRSpan actor,controller,content,state,topic;
    const char*verb,*prep;HmTime tense;unsigned aspect;
    bool negative,person,strip_inf;
} MgQuery;
static bool mg_qstate(const Knowledge*k,const RRWords*t,MgQuery*q){
    if(t->n<3)return false;
    bool how=rr_eq(t,0,"how"),why=rr_eq(t,0,"why"),what=rr_eq(t,0,"what"),who=rr_eq(t,0,"who");
    if(!how&&!why&&!what&&!who)return false;
    /* What made the participant emotional? The state and cause are
       separate coordinates, with no implicit actual event asserted. */
    if((what||who)&&rr_eq(t,1,"made")&&t->n>3&&mg_emotion(t->w[t->n-1].key)&&mg_np(k,t,2,t->n-1)){
        *q=(MgQuery){.kind=MG_STATE,.ask=MQA_CAUSE,.actor={2,t->n-1},.state={t->n-1,t->n},.verb="feel",.tense=HM_PAST,.person=who};
        return true;
    }
    size_t a=1;HmTime time=HM_PRESENT;bool neg=false,aux=mg_aux_do(t,a,&time,&neg);
    bool cop=MG_IS(t->w[a].key,"is","are","was","were","am");
    if(!aux&&!cop)return false;
    if(cop)time=MG_IS(t->w[a].key,"was","were")?HM_PAST:HM_PRESENT;
    size_t b=a+1,v=t->n;
    for(size_t j=b+1;j<t->n;j++){
        if(aux?rr_eq(t,j,"feel"):mg_emotion(t->w[j].key)||mg_intensity(t->w[j].key)){
            if(mg_np(k,t,b,j)){v=j;break;}
        }
    }
    if(v==t->n)return false;
    size_t e=aux?v+1:v;const char*prep=NULL;
    if(e<t->n&&mg_prep(t->w[e].key))prep=mg_prep(t->w[e].key);
    else if(e<t->n){
        size_t z=e;while(z<t->n&&!mg_prep(t->w[z].key))z++;
        if(!mg_state_value(t,e,z))return false;
        q->state=(RRSpan){e,z};e=z;
        if(e<t->n)prep=mg_prep(t->w[e].key);
    }
    q->kind=MG_STATE;q->actor=(RRSpan){b,v};q->verb="feel";q->tense=time;q->negative=neg;
    if(how&&aux){
        q->ask=MQA_STATE;
        if(prep){if(e+1>=t->n)return false;q->prep=prep;q->topic=(RRSpan){e+1,t->n};}
        return true;
    }
    if(why&&mg_span(q->state)&&!prep){q->ask=MQA_CAUSE;return true;}
    if((who||what)&&prep&&e+1==t->n&&mg_span(q->state)){
        q->ask=MQA_TOPIC;q->prep=prep;q->person=who;return true;
    }
    return false;
}
static bool mg_qparse(const Knowledge*k,const RRWords*t,MgQuery*q){
    if(t->n<3||t->limited)return false;
    if(mg_qstate(k,t,q))return true;
    *q=(MgQuery){0};bool who=rr_eq(t,0,"who")||rr_eq(t,0,"whom"),what=rr_eq(t,0,"what"),why=rr_eq(t,0,"why");
    size_t j=who||what||why?1:0;
    HmTime time=HM_PRESENT;bool neg=false,inv=mg_aux_do(t,j,&time,&neg),actor_gap=false;
    unsigned aspect=0;
    bool perfect=MG_IS(t->w[j].key,"has","have","had");
    if(perfect){inv=true;time=rr_eq(t,j,"had")?HM_PAST:HM_PRESENT;aspect=HM_PERFECT;}
    size_t a=j+(inv?1:0),v=t->n;const char*base=NULL;
    if(!inv){if(!who)return false;base=mg_lemma(k,t,a,LX_PAST|LX_THIRD|LX_BASE);v=a;actor_gap=true;
        if(base)time=lexical_verb_known(k,t->w[a].key,LX_PAST)&&!lexical_verb_known(k,t->w[a].key,LX_THIRD)?HM_PAST:HM_PRESENT;
    }else{
        for(size_t h=a+1;h<t->n;h++){
            size_t end=h;bool n=neg;
            if(h>a+1&&rr_eq(t,h-1,"not")){end--;n=true;}
            const char*b=mg_lemma(k,t,h,perfect?LX_PART:LX_BASE);
            if(!b||!mg_np(k,t,a,end))continue;
            base=b;v=h;neg=n;q->actor=(RRSpan){a,end};break;
        }
    }
    if(!base||v>=t->n||(!mg_control_verb(base)&&!mg_speech_verb(base)))return false;
    q->verb=base;q->tense=time;q->negative=neg;q->aspect=aspect;
    size_t b=v+1,z=t->n,m=z;
    if(mg_control_verb(base)){
        for(size_t h=b;h<z;h++)if(mg_inf(k,t,h,z)){m=h;break;}
        bool do_gap=what&&z>=b+2&&rr_eq(t,z-2,"to")&&rr_eq(t,z-1,"do");
        if(do_gap){
            m=z-2;if(m>b&&!mg_np(k,t,b,m))return false;
            if(m==b&&!MG_IS(base,"hope","plan","want","intend","try","decide","choose","attempt","promise","agree","refuse","offer","prefer","need"))return false;
            q->kind=MG_CONTROL;q->ask=MQA_CONTENT;q->controller=(RRSpan){b,m};q->strip_inf=true;return true;
        }
        if(m<z){
            q->kind=MG_CONTROL;q->content=(RRSpan){m,z};
            if(actor_gap){if(m>b&&!mg_np(k,t,b,m))return false;q->controller=(RRSpan){b,m};q->ask=MQA_ACTOR;q->person=true;return true;}
            if(who&&m==b){q->ask=MQA_CONTROLLER;q->person=true;return true;}
            if(!who&&!what&&!why&&m>b&&mg_np(k,t,b,m)){
                q->controller=(RRSpan){b,m};q->ask=MQA_POLAR;return true;
            }
        }
    }
    if(!mg_speech_verb(base))return false;
    q->kind=MG_SPEECH;
    const char*tail=z>b?mg_prep(t->w[z-1].key):NULL;
    if((who||what)&&tail&&MG_IS(tail,"to","with","about","for","of","over")){
        q->prep=tail;
        if(who&&MG_IS(tail,"to","with")){
            if(z-1>b)q->content=(RRSpan){b,z-1};
            q->ask=MQA_CONTROLLER;q->person=true;return true;
        }
        size_t a=b,end=z-1;
        if(a<end&&MG_IS(t->w[a].key,"to","with"))a++;
        if(a<end){
            if(!mg_np(k,t,a,end))return false;
            q->controller=(RRSpan){a,end};
        }
        q->ask=MQA_TOPIC;q->person=who;return true;
    }
    if(what&&b+1<z&&MG_IS(t->w[b].key,"to","with")&&mg_np(k,t,b+1,z)){
        q->controller=(RRSpan){b+1,z};q->ask=MQA_CONTENT;return true;
    }
    if(why&&mg_np(k,t,b,z)&&MG_IS(base,"thank","apologize","apologise","praise","criticize","criticise","complain")){
        q->controller=(RRSpan){b,z};q->ask=MQA_TOPIC;q->prep="for";return true;
    }
    return false;
}
static bool mg_match_span(const RRWords*t,RRSpan x,const char*s,bool nominal){
    if(!mg_span(x))return true;
    if(!s)return false;
    RRWords w=rr_words(s,s+strlen(s));
    return !w.limited&&rr_equal(t,x,&w,(RRSpan){0,w.n},nominal);
}
static bool mg_bound(const char*s){
    if(!s||!*s)return false;
    RRWords t=rr_words(s,s+strlen(s));
    return !(t.n==1&&rr_pron(t.w[0].key));
}
static bool mg_cause_answer(const HmFrame*f,const char**v){
    const char*s=f->role[HM_CAUSE];
    if(!s||!*s)return false;
    RRWords t=rr_words(s,s+strlen(s));
    if(rr_eq(&t,0,"because")&&t.n>1)s=t.w[1].a;
    *v=s;return true;
}
static bool mg_state_match(const RRWords*t,RRSpan x,const char*s){
    if(!mg_span(x))return true;
    if(!s)return false;
    if(mg_match_span(t,x,s,false))return true;
    /* An intensifier preserves the state but a compound or a different
       affect does not establish the requested exact state. */
    RRWords w=rr_words(s,s+strlen(s));size_t a=0,b=x.a;
    while(a<w.n&&mg_intensity(w.w[a].key))a++;
    while(b<x.z&&mg_intensity(t->w[b].key))b++;
    return a<w.n&&b<x.z&&rr_equal(t,(RRSpan){b,x.z},&w,(RRSpan){a,w.n},false);
}
bool hm_mental_growth_project(const Knowledge*k,const HmGraph*g,const char*question,Evidence*out,bool*polar){
    if(!k||!g||!g->body||!question||!out||!polar)return false;
    *polar=false;if(out->n||strlen(question)>1024)return true;
    RRWords t=rr_words(question,question+strlen(question));MgQuery q={0};
    if(!hm_rr_tokens(&t)||!mg_qparse(k,&t,&q))return true;
    Evidence found={0};bool limited=false;bool ok=true;
    for(size_t j=0;j<g->n&&ok&&!limited;j++){
        const HmFrame*f=g->v+j;
        if(!f->qualifier||!chat_equal(f->qualifier,mg_kind(q.kind))||!f->source_positioned||
           f->scope!=HM_ASSERT||!chat_equal(q.verb,f->predicate)||f->tense!=q.tense||f->aspect!=q.aspect||
           (q.ask!=MQA_POLAR&&f->negative!=q.negative))continue;
        const char*actor=f->role[HM_SUBJECT],*controller=f->role[HM_RECIPIENT],
            *content=f->role[HM_COMPLEMENT],*state=f->role[HM_OBJECT],*topic=f->role[HM_TOPIC];
        if(!mg_bound(actor)||!mg_match_span(&t,q.actor,actor,true)||!mg_match_span(&t,q.controller,controller,true)||
           !mg_match_span(&t,q.content,content,false)||!mg_match_span(&t,q.topic,topic,true)||
           !mg_state_match(&t,q.state,state))continue;
        if(q.prep&&q.kind==MG_STATE&&(!f->alias||strcmp(q.prep,f->alias)))continue;
        if(q.prep&&q.kind==MG_SPEECH&&q.ask==MQA_TOPIC&&(!f->alias||strcmp(q.prep,f->alias)))continue;
        if(q.kind==MG_CONTROL&&q.ask==MQA_CONTENT&&!mg_span(q.controller)&&controller)continue;
        const char*answer=NULL;
        if(q.ask==MQA_ACTOR)answer=actor;
        else if(q.ask==MQA_CONTROLLER)answer=mg_bound(controller)?controller:NULL;
        else if(q.ask==MQA_STATE)answer=state;
        else if(q.ask==MQA_TOPIC)answer=topic;
        else if(q.ask==MQA_CAUSE){
            if(!mg_cause_answer(f,&answer)&&f->role[HM_COMPLEMENT]){
                const char*x=f->role[HM_COMPLEMENT];
                if(!strncmp(x,"that ",5))answer=x+5; /* stated reason, not an independent fact */
            }
        }else if(q.ask==MQA_POLAR)answer=f->negative==q.negative?"一致":"反証";
        else if(q.ask==MQA_CONTENT){
            answer=content?content:topic;
            if(q.strip_inf&&answer){
                if(!strncmp(answer,"to ",3))answer+=3;
                else if(strncmp(answer,"not to ",7))answer=NULL;
            }
        }
        if(!answer||!*answer||(q.person&&!hm_rr_person(k,answer)))continue;
        bool duplicate=false;for(size_t n=0;n<found.n;n++)if(chat_equal(found.e[n].value,answer))duplicate=true;
        if(duplicate)continue;
        if(found.n==CHAT_EVIDENCE_MAX){limited=true;break;}
        ok=evidence_add(&found,answer,"提示資料（心的状態・制御補文・発話役割）",f->source,"hds-mental-report-v1");
    }
    if(ok&&!limited&&found.n==1){*out=found;*polar=q.ask==MQA_POLAR;return true;}
    evidence_free(&found);return ok;
}

/* A legacy result may accidentally treat the object of a controlled
 * infinitive as the object of an actual event. Reject only when the
 * exact old answer comes from that explicit non-factive scope and
 * there is no independent mention of the queried event in the source.
 * Lack of actuality evidence is not negative actuality evidence. */
static bool mg_nonfactive(const char*s){
    return s&&MG_IS(s,"want","hope","wish","expect","prefer","need","intend","plan","decide",
        "try","attempt","promise","agree","refuse","choose","offer","volunteer","ask","tell",
        "order","instruct","request","urge","encourage","advise","remind","warn","invite","beg",
        "command","require","allow","permit");
}
static bool mg_action_word(const Knowledge*k,const char*s,const char*base,unsigned forms,bool related){
    LexVerbs verbs={0};if(!lexical_verbs(k,s,&verbs)||verbs.limited)return false;
    LexVerb chosen={0};
    if(lexical_select(&verbs,forms,base,&chosen)&&chosen.known)return true;
    if(related)for(size_t j=0;j<verbs.count;j++){
        const LexVerb*x=verbs.candidates+j;
        if(x->known&&(x->forms&forms)&&hm_predicate_same(k,x->lemma,base))return true;
    }
    return false;
}
static bool mg_action_unique(const Knowledge*k,const HmGraph*g,const HmFrame*f,const char*base){
    size_t n=strlen(g->body),m=strlen(f->source);
    if(f->source_offset>n||m>n-f->source_offset||
       memcmp(g->body+f->source_offset,f->source,m))return false;
    const char*p=g->body,*end=p+n,*a=g->body+f->source_offset,*z=a+m;
    NDSpan s;size_t matches=0;
    while(nd_next_sentence(&p,end,&s)){
        RRWords t=rr_words(s.a,s.z);if(!hm_rr_tokens(&t))return false;
        for(size_t j=0;j<t.n;j++)if(mg_action_word(k,t.w[j].key,base,LX_BASE|LX_PAST|LX_THIRD|LX_PART|LX_ING,true)){
            if(t.w[j].a<a||t.w[j].z>z||++matches>1)return false;
        }
    }
    return matches==1;
}
static bool mg_frame_actor(const RRWords*t,RRSpan s,const HmFrame*f){
    if(!mg_span(s))return false;
    return mg_match_span(t,s,f->role[HM_SUBJECT],true)||mg_match_span(t,s,f->role[HM_RECIPIENT],true);
}
bool hm_mental_actuality_rejected(const Knowledge*k,const HmGraph*g,const char*question,const char*old){
    if(!k||!g||!g->body||g->limited||!question||!old||strlen(question)>1024)return false;
    RRWords q=rr_words(question,question+strlen(question)),o=rr_words(old,old+strlen(old));
    if(!hm_rr_tokens(&q)||!hm_rr_tokens(&o)||q.n<3||!o.n)return false;
    for(size_t j=0;j<g->n;j++){
        const HmFrame*f=g->v+j;
        if(!f->source_positioned||f->scope!=HM_ASSERT||!f->qualifier||
           !chat_equal(f->qualifier,"mental-control")||!mg_nonfactive(f->predicate)||
           !f->role[HM_COMPLEMENT]||!mg_bound(f->role[HM_SUBJECT]))continue;
        const char*s=f->role[HM_COMPLEMENT];RRWords c=rr_words(s,s+strlen(s));
        if(!hm_rr_tokens(&c))continue;
        size_t v=0;if(rr_eq(&c,v,"not"))v++;
        if(!rr_eq(&c,v,"to"))continue;
        if(rr_eq(&c,++v,"not"))v++;
        if(v+1>=c.n||!mg_np(k,&c,v+1,c.n)||
           !lexical_verb_known(k,c.w[v].key,LX_BASE))continue;
        /* Compound source clauses are not interpreted as a single
           controlled action by the refusal proof. */
        RRWords source=rr_words(f->source,f->source+strlen(f->source));bool compound=false;
        for(size_t h=0;h<source.n;h++)if(MG_IS(source.w[h].key,"and","or","but","though","although","while","after","before","then","when"))compound=true;
        if(compound)continue;
        char*obj=rr_span(&c,(RRSpan){v+1,c.n});if(!obj)continue;
        const char*base=c.w[v].key;bool matches=false;
        if(rr_eq(&q,0,"what")&&rr_eq(&q,1,"did")&&q.n>=4&&
           rr_eq(&q,q.n-1,base)&&mg_frame_actor(&q,(RRSpan){2,q.n-1},f)&&
           mg_match_span(&o,(RRSpan){0,o.n},obj,true))matches=true;
        else if(rr_eq(&q,0,"who")&&mg_action_word(k,q.w[1].key,base,LX_PAST|LX_THIRD|LX_BASE,false)&&
           mg_match_span(&q,(RRSpan){2,q.n},obj,true)&&mg_frame_actor(&o,(RRSpan){0,o.n},f))matches=true;
        else if(rr_eq(&q,0,"did")&&chat_equal(old,"Yes")){
            for(size_t h=2;h+1<q.n;h++)if(rr_eq(&q,h,base)&&mg_frame_actor(&q,(RRSpan){1,h},f)&&
                mg_match_span(&q,(RRSpan){h+1,q.n},obj,true))matches=true;
        }
        free(obj);
        if(matches&&mg_action_unique(k,g,f,base))return true;
    }
    return false;
}
