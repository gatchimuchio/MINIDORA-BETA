/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include "chat_hds_meaning.h"

/* 発話の主体・内容・受け手の座標。引用された命題を事実として
 * 扱わない。発話イベントを問う場合だけ資料根拠を供給する。 */
typedef struct {const char *a,*z;char key[64];} QRWord;
typedef struct {QRWord w[96];size_t n;} QRTokens;
typedef struct {const char *a,*z;} QRSpan;
typedef enum {QR_NONE,QR_SAY,QR_ASK,QR_TELL,QR_REPLY,QR_SHOUT,QR_WHISPER} QRVerb;
static bool qr_eq(const char *a,const char *b){return !strcmp(a,b);}
static bool qr_word(unsigned char c){return isalnum(c)||c>=128||c=='\'';}
static QRTokens qr_tokens(const char *a,const char *z){
    QRTokens t={0};
    while(a<z&&t.n<96){
        while(a<z&&!qr_word((unsigned char)*a))a++;
        if(a==z)break;
        QRWord *w=&t.w[t.n];w->a=a;size_t n=0;
        while(a<z&&qr_word((unsigned char)*a)){if(n<63)w->key[n++]=(char)tolower((unsigned char)*a);a++;}
        w->key[n]=0;w->z=a;t.n++;
    }return t;
}
static QRVerb qr_verb(const char *s){
    if(qr_eq(s,"say")||qr_eq(s,"says")||qr_eq(s,"said")||qr_eq(s,"saying")||qr_eq(s,"exclaim")||qr_eq(s,"exclaimed")||qr_eq(s,"remarked"))return QR_SAY;
    if(qr_eq(s,"ask")||qr_eq(s,"asks")||qr_eq(s,"asked")||qr_eq(s,"asking")||qr_eq(s,"inquired")||qr_eq(s,"enquired"))return QR_ASK;
    if(qr_eq(s,"tell")||qr_eq(s,"tells")||qr_eq(s,"told")||qr_eq(s,"telling"))return QR_TELL;
    if(qr_eq(s,"reply")||qr_eq(s,"replies")||qr_eq(s,"replied")||qr_eq(s,"answer")||qr_eq(s,"answered")||qr_eq(s,"responded"))return QR_REPLY;
    if(qr_eq(s,"shout")||qr_eq(s,"shouted")||qr_eq(s,"shouts")||qr_eq(s,"yelled")||qr_eq(s,"cried"))return QR_SHOUT;
    if(qr_eq(s,"whisper")||qr_eq(s,"whispered")||qr_eq(s,"whispers"))return QR_WHISPER;
    return QR_NONE;
}
static bool qr_matchverb(QRVerb a,QRVerb b){return a==b||(a==QR_SAY&&(b==QR_REPLY||b==QR_SHOUT||b==QR_WHISPER));}
static bool qr_in(const char*s,const char*const*v){for(size_t i=0;v[i];i++)if(qr_eq(s,v[i]))return true;return false;}
static bool qr_function(const char *s){
    static const char *const f[]={"a","an","the","who","what","whom","which","where","when","why","how","did","do","does","is","was","were","are","to","that","of","in","at","for","on","by","and","or","about","please","then",NULL};
    return qr_in(s,f);
}
static bool qr_pron(const char *s){static const char *const p[]={"he","she","they","it","i","you","we","him","her","them","me","us","someone","anyone",NULL};return qr_in(s,p);}
static bool qr_aux(const char*s){static const char*const a[]={"did","do","does","was","were","is","are","had","has","have","can","could","would","will","might","may","should","must","not","never","if","whether","wanted","want",NULL};return qr_in(s,a);}
static bool qr_break(const QRWord*a,const QRWord*b){for(const char*p=a->z;p<b->a;p++)if(strchr(".!?;:\n",*p))return true;return false;}
static bool qr_lit(QRSpan x,const char *term){QRTokens t=qr_tokens(x.a,x.z);size_t n=strlen(term);for(size_t i=0;i<t.n;i++){const char*s=t.w[i].key;size_t m=strlen(s);if(!strcmp(s,term)||(n>3&&m==n+1&&s[m-1]=='s'&&!strncmp(s,term,n))||(m>3&&n==m+1&&term[n-1]=='s'&&!strncmp(s,term,m)))return true;}return false;}
static QRSpan qr_subj(const QRTokens*t,size_t a,size_t z){
    if(a>=z)return (QRSpan){0};
    if(z-a>7)a=z-7;
    for(size_t i=a;i<z;i++)if(qr_aux(t->w[i].key)||qr_verb(t->w[i].key)||qr_eq(t->w[i].key,"and")||qr_eq(t->w[i].key,"but")||qr_eq(t->w[i].key,"to"))a=i+1;
    if(a>=z)return (QRSpan){0};
    if(qr_pron(t->w[z-1].key))return (QRSpan){t->w[z-1].a,t->w[z-1].z};
    /* Proper-name chain or explicitly introduced nominal phrase. */
    if(isupper((unsigned char)*t->w[z-1].a)){
        size_t j=z-1;while(j>a&&isupper((unsigned char)*t->w[j-1].a))j--;
        return (QRSpan){t->w[j].a,t->w[z-1].z};
    }
    for(size_t j=z;j>a;j--)if(qr_eq(t->w[j-1].key,"the")||qr_eq(t->w[j-1].key,"a")||qr_eq(t->w[j-1].key,"an")||qr_eq(t->w[j-1].key,"my")||qr_eq(t->w[j-1].key,"his")||qr_eq(t->w[j-1].key,"her"))return (QRSpan){t->w[j-1].a,t->w[z-1].z};
    return (QRSpan){0};
}
typedef struct {QRSpan speaker,listener,content,source;QRVerb verb;HmTime tense;} QREvent;
static bool qr_report(const QRTokens*t,bool before,QREvent *e){
    if(!t->n)return false;
    size_t lo=0,hi=t->n;
    if(before){for(size_t i=1;i<t->n;i++)if(qr_break(&t->w[i-1],&t->w[i]))lo=i;}
    else {for(size_t i=1;i<t->n;i++)if(qr_break(&t->w[i-1],&t->w[i])){hi=i;break;}}
    if(hi-lo>13){if(before)lo=hi-13;else hi=lo+13;}
    size_t v=hi;for(size_t i=lo;i<hi;i++)if(qr_verb(t->w[i].key)!=QR_NONE){if(v!=hi)return false;v=i;}
    if(v==hi)return false;
    for(size_t i=lo;i<hi;i++)if(qr_aux(t->w[i].key))return false;
    QRVerb verb=qr_verb(t->w[v].key);
    size_t end=hi,listener=hi;
    for(size_t i=v+1;i<hi;i++)if(qr_eq(t->w[i].key,"to")){end=i;listener=i+1;break;}
    QRSpan actor={0},receiver={0};
    if(v>lo){
        actor=qr_subj(t,lo,v);
        if(verb==QR_TELL||verb==QR_ASK){if(listener==hi&&v+1<hi)listener=v+1;}
        else if(v+1<end)return false;
    }else if(v+1<end){
        actor=qr_subj(t,v+1,end);
    }
    if(!actor.a)return false;
    if(listener<hi)receiver=qr_subj(t,listener,hi);
    const char*surface=t->w[v].key;size_t len=strlen(surface);
    if(len>=3&&!strcmp(surface+len-3,"ing"))return false;
    HmTime tense=qr_eq(surface,"said")||qr_eq(surface,"told")||(len>=2&&!strcmp(surface+len-2,"ed"))?HM_PAST:HM_PRESENT;
    e->speaker=actor;e->listener=receiver;e->verb=verb;e->tense=tense;
    e->source=(QRSpan){t->w[lo].a,t->w[hi-1].z};return true;
}
static const char *qr_open(const char*p,size_t *n,const char **close){
    for(;*p;p++){
        if(*p=='"'){*n=1;*close="\"";return p;}
        if(!strncmp(p,"“",3)){*n=3;*close="”";return p;}
        if(!strncmp(p,"「",3)){*n=3;*close="」";return p;}
    }return NULL;
}
static char *qr_copy(QRSpan s){
    if(!s.a||!s.z||s.a>=s.z)return NULL;
    while(s.z>s.a&&isspace((unsigned char)s.z[-1]))s.z--;
    while(s.a<s.z&&isspace((unsigned char)*s.a))s.a++;
    size_t n=(size_t)(s.z-s.a);char *v=malloc(n+1);if(v){memcpy(v,s.a,n);v[n]=0;}return v;
}
static bool qr_equal_span(QRSpan a,QRSpan b){char*x=qr_copy(a),*y=qr_copy(b);bool ok=x&&y&&chat_equal(x,y);free(x);free(y);return ok;}
static const char*qr_base(QRVerb verb){
    switch(verb){case QR_SAY:return "say";case QR_ASK:return "ask";case QR_TELL:return "tell";
        case QR_REPLY:return "reply";case QR_SHOUT:return "shout";case QR_WHISPER:return "whisper";default:return NULL;}
}
static QRSpan qr_text(const char*s){return s?(QRSpan){s,s+strlen(s)}:(QRSpan){0};}
static bool qr_fill(char**v,QRSpan s){*v=s.a?qr_copy(s):NULL;return !s.a||*v;}
static bool qr_observe(HmGraph*g,const QREvent*x){
    if(!x->speaker.a||!x->content.a||x->content.a>=x->content.z||!x->source.a||
       x->source.a>x->speaker.a||x->source.z<x->speaker.z||x->source.a>x->content.a||x->source.z<x->content.z||
       (x->listener.a&&(x->source.a>x->listener.a||x->source.z<x->listener.z)))return true;
    HmFrame f={.scope=HM_ASSERT,.relation=HM_PREDICATE,.speech=true,.tense=x->tense,
        .source_positioned=true,.source_offset=(size_t)(x->source.a-g->body)};
    f.predicate=chat_dup(qr_base(x->verb));f.qualifier=chat_dup("quote-matrix");
    bool ok=f.predicate&&f.qualifier&&qr_fill(&f.role[HM_SUBJECT],x->speaker)&&qr_fill(&f.role[HM_RECIPIENT],x->listener)&&
        qr_fill(&f.role[HM_COMPLEMENT],x->content)&&qr_fill(&f.source,x->source)&&strstr(g->body,f.source)&&hm_graph_add(g,&f);
    hm_frame_free(&f);return ok;
}
bool hm_observe_quote_roles(const Knowledge*k,const char*body,HmGraph*g){
    (void)k;
    if(!body||!g)return false;
    if(g->body&&strcmp(body,g->body))return false;
    if(!g->body)g->body=body;
    body=g->body;
    if(strlen(body)>65536)return true;
    const char*p=body,*close,*scan_end=body;size_t openlen;size_t checked=0;
    QREvent previous={0};const char *previous_end=NULL;
    while((p=qr_open(p,&openlen,&close))!=NULL){
        if(++checked>192){g->limited=true;break;}
        const char*a=p+openlen,*z=strstr(a,close);if(!z)break;size_t clen=strlen(close);
        const char*next=z+clen;
        const char*left=p;while(left>scan_end&&p-left<320&&left[-1]!='\n')left--;
        /* Observe no tokens from a different quote, including curly and
           Japanese delimiters, or from a subsequent source line. */
        const char*rz=next;size_t nwidth=0;const char*nclose=NULL;
        const char*opener=qr_open(next,&nwidth,&nclose);
        while(*rz&&rz!=opener&&*rz!='\n'&&rz-next<320)rz++;
        QRTokens l=qr_tokens(left,p),r=qr_tokens(next,rz);
        QREvent before={0},after={0};bool b=qr_report(&l,true,&before),c=qr_report(&r,false,&after);
        /* A reporting clause that introduces the next quote is not a
           postposed attribution of this quote. */
        if(c&&rz==opener&&r.n){
            const char *gap=r.w[r.n-1].z;bool ends=false;
            for(;gap<rz;gap++)if(strchr(".!?;",*gap))ends=true;
            if(!ends)c=false;
        }
        bool inherited=false;
        if(!b&&!c&&previous_end&&p>previous_end&&p-previous_end<32&&previous_end==scan_end){
            QRTokens join=qr_tokens(previous_end,p);
            if(join.n==1&&(qr_eq(join.w[0].key,"and")||qr_eq(join.w[0].key,"or"))){before=previous;b=true;inherited=true;}
        }
        scan_end=next;
        if(b&&c&&(!qr_equal_span(before.speaker,after.speaker)||before.verb!=after.verb||before.tense!=after.tense||
           (before.listener.a&&after.listener.a&&!qr_equal_span(before.listener,after.listener)))){p=next;continue;}
        QREvent x={0};if(c)x=after;else if(b)x=before;else{p=next;continue;}
        if(b&&!x.listener.a)x.listener=before.listener;
        while(z>a&&isspace((unsigned char)z[-1]))z--;
        while(z>a&&z[-1]==',')z--;
        x.content=(QRSpan){a,z};
        x.source=(QRSpan){inherited?previous.source.a:b?before.source.a:p,c?after.source.z:next};
        if(x.source.z<x.content.z)x.source.z=next;
        /* Previous implementation sometimes retained only quote text as
           proof although the answer was the speaker. Do not do so. */
        if((size_t)(x.source.z-x.source.a)<=1024){
            if(!qr_observe(g,&x))return false;
            previous=x;previous_end=next;
        }
        p=next;
    }
    return true;
}
static bool qr_request(const char*q,HmRequests*out){
    QRTokens qt=qr_tokens(q,q+strlen(q));if(qt.n<2||qt.n==96)return true;
    bool who=qr_eq(qt.w[0].key,"who")||qr_eq(qt.w[0].key,"whom");
    bool what=qr_eq(qt.w[0].key,"what");if(!who&&!what)return true;
    size_t v=qt.n;for(size_t i=1;i<qt.n;i++)if(qr_verb(qt.w[i].key)){v=i;break;}
    if(v==qt.n)return true;
    QRVerb verb=qr_verb(qt.w[v].key);bool asks_listener=who&&v>1&&qr_aux(qt.w[1].key);
    QRSpan target={0};if(what||asks_listener){
        size_t a=1;while(a<v&&qr_aux(qt.w[a].key))a++;
        if(a==v)return true;
        target=(QRSpan){qt.w[a].a,qt.w[v-1].z};
        if(qr_pron(qt.w[a].key)&&a+1==v)return true;
        /* Explicit aux must be compatible with a finite speech action. */
        if(a!=2||!qr_in(qt.w[1].key,(const char*const[]){"did","does","do",NULL}))return true;
    }
    bool to_listener=what&&v+1<qt.n&&qr_eq(qt.w[v+1].key,"to");
    HmRequest r={0};HmFrame*f=&r.frame;
    f->qualifier=chat_dup(to_listener?"quote-listener-request":"quote-request");f->speech=true;f->scope=HM_ASSERT;f->relation=HM_PREDICATE;
    const char*s=qt.w[v].key;size_t len=strlen(s);
    if(v>1&&qr_eq(qt.w[1].key,"did"))f->tense=HM_PAST;
    else if(v>1&&(qr_eq(qt.w[1].key,"do")||qr_eq(qt.w[1].key,"does")))f->tense=HM_PRESENT;
    else if(qr_eq(s,"said")||qr_eq(s,"told")||(len>=2&&!strcmp(s+len-2,"ed")))f->tense=HM_PAST;
    else f->tense=HM_PRESENT;
    f->predicate=chat_dup(qr_base(verb));r.ask=what?HM_COMPLEMENT:asks_listener?HM_RECIPIENT:HM_SUBJECT;
    QRSpan topic=v+1<qt.n?(QRSpan){qt.w[v+1].a,qt.w[qt.n-1].z}:(QRSpan){0};
    QRSpan content={0},bound_receiver={0};
    size_t width=0;const char*close=NULL;const char*open=qr_open(qt.w[v].z,&width,&close);
    if(open){
        const char*z=strstr(open+width,close);if(!z){hm_frame_free(f);return true;}
        const char*end=z+strlen(close);content=(QRSpan){open+width,z};
        QRTokens prefix=qr_tokens(qt.w[v].z,open),suffix=qr_tokens(end,q+strlen(q));
        if(prefix.n){
            if((prefix.n==2&&qr_eq(prefix.w[0].key,"the")&&qr_in(prefix.w[1].key,(const char*const[]){"words","phrase","sentence","question",NULL})))
                r.open=qr_eq(prefix.w[1].key,"words")||qr_eq(prefix.w[1].key,"phrase");
            else if(verb==QR_TELL||verb==QR_ASK)bound_receiver=(QRSpan){prefix.w[0].a,prefix.w[prefix.n-1].z};
            else {hm_frame_free(f);return true;}
        }
        if(suffix.n){
            if(!qr_eq(suffix.w[0].key,"to")||(suffix.n==1&&r.ask!=HM_RECIPIENT)||bound_receiver.a){hm_frame_free(f);return true;}
            if(suffix.n>1)bound_receiver=(QRSpan){suffix.w[1].a,suffix.w[suffix.n-1].z};
        }
        topic=(QRSpan){0};
    }else if(to_listener){
        if(v+2>=qt.n){hm_frame_free(f);return true;}
        bound_receiver=(QRSpan){qt.w[v+2].a,qt.w[qt.n-1].z};topic=(QRSpan){0};
    }
    bool ok=f->predicate&&f->qualifier&&qr_fill(&f->role[HM_SUBJECT],target)&&qr_fill(&f->role[HM_RECIPIENT],bound_receiver)&&
        qr_fill(&f->role[HM_COMPLEMENT],content)&&qr_fill(&f->role[HM_TOPIC],topic)&&hm_request_add(out,&r);
    hm_frame_free(f);return ok;
}
/* An explicit quotation is an utterance coordinate, not an unordered
   topic bag. Only a user-requested fragment can match a proper substring. */
static bool qr_quoted_match(const char*asked,const char*actual,bool fragment){
    QRTokens a=qr_tokens(asked,asked+strlen(asked)),b=qr_tokens(actual,actual+strlen(actual));
    if(!a.n||a.n==96||b.n==96||a.n>b.n||(!fragment&&a.n!=b.n))return false;
    if(!fragment&&asked[strlen(asked)-1]=='?'&&actual[strlen(actual)-1]!='?')return false;
    for(size_t i=0;i+a.n<=b.n;i++){
        bool same=true;for(size_t j=0;j<a.n;j++)if(!qr_eq(a.w[j].key,b.w[i+j].key)){same=false;break;}
        if(same)return true;
    }return false;
}
static bool qr_project(const HmGraph*g,const HmRequest*q,Evidence*out){
    const HmFrame*r=&q->frame;const char*best=NULL,*bestsource=NULL;
    QRVerb verb=qr_verb(r->predicate);bool to_listener=chat_equal(r->qualifier,"quote-listener-request");
    for(size_t j=0;j<g->n;j++){
        const HmFrame*f=g->v+j;
        if(!f->speech||!f->qualifier||!chat_equal(f->qualifier,"quote-matrix")||f->scope!=HM_ASSERT||f->negative||f->modal||
           f->relation!=HM_PREDICATE||r->tense!=f->tense||!qr_matchverb(verb,qr_verb(f->predicate))||
           !f->role[HM_SUBJECT]||!f->role[HM_COMPLEMENT])continue;
        QRSpan speaker=qr_text(f->role[HM_SUBJECT]),listener=qr_text(f->role[HM_RECIPIENT]),content=qr_text(f->role[HM_COMPLEMENT]);
        if(r->role[HM_RECIPIENT]&&!hm_same(r->role[HM_RECIPIENT],f->role[HM_RECIPIENT]))continue;
        if(r->role[HM_COMPLEMENT]&&!qr_quoted_match(r->role[HM_COMPLEMENT],f->role[HM_COMPLEMENT],q->open))continue;
        if(r->role[HM_SUBJECT]){
            QRSpan target=qr_text(r->role[HM_SUBJECT]);
            QRTokens tt=qr_tokens(target.a,target.z);size_t matched=0,needed=0;
            for(size_t i=0;i<tt.n;i++)if(!qr_function(tt.w[i].key)){needed++;matched+=qr_lit(speaker,tt.w[i].key);}
            if(!needed||needed!=matched)continue;
            /* Preserve named actor identity, not a bag of name tokens. */
            if(!hm_same(r->role[HM_SUBJECT],f->role[HM_SUBJECT]))continue;
        }
        /* Match explicit topic/receiver coordinates. A bare deictic
           "who said that" is not an utterance selector. */
        size_t needed=0,matched=0,listen=0;
        if(r->role[HM_TOPIC]){
            QRSpan topic=qr_text(r->role[HM_TOPIC]);QRTokens tt=qr_tokens(topic.a,topic.z);
            for(size_t i=0;i<tt.n;i++)if(!qr_function(tt.w[i].key)&&!qr_pron(tt.w[i].key)){
                needed++;if(listener.a&&qr_lit(listener,tt.w[i].key)){matched++;listen++;}
                else if(!to_listener&&qr_lit(content,tt.w[i].key))matched++;
            }
        }
        if(needed!=matched||(q->ask==HM_SUBJECT&&!needed&&!r->role[HM_COMPLEMENT]&&!r->role[HM_RECIPIENT])||(q->ask==HM_COMPLEMENT&&needed&&listen!=needed&&verb!=QR_SAY))continue;
        const char*answer=f->role[q->ask];
        if(!answer||!*answer||!f->source||!strstr(g->body,f->source)||!strstr(f->source,answer))continue;
        if(q->ask!=HM_COMPLEMENT){QRTokens at=qr_tokens(answer,answer+strlen(answer));if(at.n==1&&qr_pron(at.w[0].key))continue;}
        if(best&&!chat_equal(best,answer))return true;
        if(!best){best=answer;bestsource=f->source;}
    }
    return !best||evidence_add(out,best,"提示資料の発話主体・内容",bestsource,"reading-quote-roles-v1");
}
bool hm_quote_roles_surface_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    (void)k;
    if(!g||!g->body||!q||!out||!polar||out->n)return true;
    *polar=false;
    if(g->limited||strlen(q)>CHAT_QUERY_MAX)return true;
    HmRequests r={0};bool ok=qr_request(q,&r);
    for(size_t j=0;j<r.n&&ok&&!r.limited;j++)ok=qr_project(g,r.v+j,out);
    hm_requests_free(&r);return ok;
}
bool reading_quote_roles(const Knowledge*k,const char*body,const char*q,Evidence*out){
    if(!body||!q||!out||strlen(body)>65536)return true;
    HmRequests r={0};bool ok=qr_request(q,&r);
    if(ok&&r.n&&!r.limited){HmGraph g={.body=body};
        ok=hm_observe_quote_roles(k,body,&g)&&(g.limited||qr_project(&g,r.v,out));hm_graph_free(&g);
    }
    hm_requests_free(&r);return ok;
}

/* Narrative quotation is an event coordinate, not a search term. The
 * bounded scanner below treats a quoted region as opaque, observes explicit
 * reporting clauses and derives a response link only between neighbouring
 * dialogue turns. A proposition contained in a report is never an assertion
 * by the document narrator. */
typedef struct {
    const char *base,*past,*present,*gerund;
    bool receiver,reply;
} NQVerb;
static const NQVerb nq_verbs[]={
    {"say","said","says","saying",false,false},
    {"tell","told","tells","telling",true,false},
    {"ask","asked","asks","asking",true,false},
    {"reply","replied","replies","replying",false,true},
    {"answer","answered","answers","answering",true,true},
    {"respond","responded","responds","responding",false,true},
    {"add","added","adds","adding",false,false},
    {"continue","continued","continues","continuing",false,false},
    {"whisper","whispered","whispers","whispering",false,false},
    {"shout","shouted","shouts","shouting",false,false},
    {"yell","yelled","yells","yelling",false,false},
    {"exclaim","exclaimed","exclaims","exclaiming",false,false},
    {"cry","cried","cries","crying",false,false},
    {"remark","remarked","remarks","remarking",false,false},
    {"mutter","muttered","mutters","muttering",false,false},
    {"murmur","murmured","murmurs","murmuring",false,false},
    {"announce","announced","announces","announcing",false,false},
    {"explain","explained","explains","explaining",false,false},
    {"admit","admitted","admits","admitting",false,false},
    {"complain","complained","complains","complaining",false,false},
    {"warn","warned","warns","warning",true,false},
    {"promise","promised","promises","promising",true,false},
    {"reassure","reassured","reassures","reassuring",true,false},
    {"repeat","repeated","repeats","repeating",false,false},
    {"insist","insisted","insists","insisting",false,false},
    {"suggest","suggested","suggests","suggesting",false,false},
    {"inquire","inquired","inquires","inquiring",false,false},
    {"enquire","enquired","enquires","enquiring",false,false},
    {"report","reported","reports","reporting",false,false},
    {"declare","declared","declares","declaring",false,false},
    {"remind","reminded","reminds","reminding",true,false},
    {"urge","urged","urges","urging",true,false},
    {"beg","begged","begs","begging",true,false},
    {"order","ordered","orders","ordering",true,false},
    {"command","commanded","commands","commanding",true,false},
    {"request","requested","requests","requesting",false,false},
    {"interrupt","interrupted","interrupts","interrupting",true,false},
};
static const NQVerb*nq_verb(const char*s,HmTime*tense,bool*nonfinite){
    for(size_t i=0;i<sizeof nq_verbs/sizeof *nq_verbs;i++){
        const NQVerb*v=nq_verbs+i;
        if(qr_eq(s,v->base)||qr_eq(s,v->present)){if(tense)*tense=HM_PRESENT;return v;}
        if(qr_eq(s,v->past)){if(tense)*tense=HM_PAST;return v;}
        if(qr_eq(s,v->gerund)){if(nonfinite)*nonfinite=true;return v;}
    }
    return NULL;
}
static bool nq_same_verb(const NQVerb*q,const NQVerb*a){
    if(!q||!a)return false;
    return q==a||qr_eq(q->base,"say")||
        ((qr_eq(q->base,"reply")||qr_eq(q->base,"respond"))&&a->reply)||
        ((qr_eq(q->base,"inquire")||qr_eq(q->base,"enquire"))&&(qr_eq(a->base,"inquire")||qr_eq(a->base,"enquire")||qr_eq(a->base,"ask")));
}
typedef struct {QRSpan content,whole;const char*close;size_t width;} NQRegion;
static bool nq_apos_boundary(const char*p,const char*lo,const char*hi,bool opening){
    if(opening)return (p==lo||!qr_word((unsigned char)p[-1]))&&p+1<hi&&!isspace((unsigned char)p[1]);
    return p>lo&&!isspace((unsigned char)p[-1])&&(p+1==hi||!qr_word((unsigned char)p[1]));
}
static const char*nq_find_open(const char*lo,const char*hi,const char**close,size_t*w){
    for(const char*p=lo;p<hi;p++){
        if(*p=='"'||(*p=='\''&&nq_apos_boundary(p,lo,hi,true))){*close=*p=='"'?"\"":"'";*w=1;return p;}
        if(hi-p<3)continue;
        if(!memcmp(p,"“",3)){*close="”";*w=3;return p;}
        if(!memcmp(p,"‘",3)&&(p==lo||!qr_word((unsigned char)p[-1]))){*close="’";*w=3;return p;}
        if(!memcmp(p,"「",3)){*close="」";*w=3;return p;}
        if(!memcmp(p,"『",3)){*close="』";*w=3;return p;}
    }return NULL;
}
static bool nq_region(const char*lo,const char*hi,NQRegion*r){
    const char*close=NULL;size_t w=0;const char*p=nq_find_open(lo,hi,&close,&w);
    if(!p)return false;
    const char*z=p+w;
    for(;hi-z>=(ptrdiff_t)w;z++){
        if(memcmp(z,close,w))continue;
        if(w==1&&*close=='\''&&!nq_apos_boundary(z,p+w,hi,false))continue;
        if(w==3&&!strcmp(close,"’")&&z+3<hi&&isalnum((unsigned char)z[3]))continue;
        break;
    }
    r->whole=(QRSpan){p,hi};
    if(hi-z<(ptrdiff_t)w)return true; /* Unclosed region blocks nested interpretation. */
    r->whole.z=z+w;r->content=(QRSpan){p+w,z};r->close=close;r->width=w;return true;
}
static QRSpan nq_trim(QRSpan s){
    if(!s.a)return s;
    while(s.a<s.z&&isspace((unsigned char)*s.a))s.a++;
    while(s.z>s.a&&isspace((unsigned char)s.z[-1]))s.z--;
    return s.a<s.z?s:(QRSpan){0};
}
static QRSpan nq_words(const QRTokens*t,size_t lo,size_t hi){
    return lo<hi?(QRSpan){t->w[lo].a,t->w[hi-1].z}:(QRSpan){0};
}
static bool nq_adverb(const QRWord*w){
    size_t n=strlen(w->key);
    return (n>3&&n<25&&!strcmp(w->key+n-2,"ly")&&islower((unsigned char)*w->a))||
        qr_in(w->key,(const char*const[]){"then","finally","again","aloud","still","quietly","just","also","immediately","gently","softly","quickly","suddenly","later","first","once","now",NULL});
}
static bool nq_forbidden(const char*s){
    return qr_aux(s)||strchr(s,'\'')||
        qr_in(s,(const char*const[]){"because","although","while","unless","when","before","after","that","whether","which","who","whom","and","or","but","as","believed","thought","claimed","heard","pretended","seemed","hoped","supposed","imagined","dreamed","planned","maybe","perhaps","suppose","imagine",NULL});
}
static bool nq_nominal(const QRTokens*t,size_t lo,size_t hi,QRSpan*out){
    if(lo>=hi||hi-lo>7)return false;
    /* Pronouns are kept as coordinates; never answer a named-actor query
       from them without a separate local antecedent proof. */
    if(hi-lo==1&&qr_pron(t->w[lo].key)){*out=nq_words(t,lo,hi);return true;}
    bool nominal=qr_in(t->w[lo].key,(const char*const[]){"the","a","an","my","his","her","their","our","your",NULL});
    if(nominal&&hi-lo<2)return false;
    for(size_t i=lo;i<hi;i++){
        if(nq_forbidden(t->w[i].key)||nq_verb(t->w[i].key,NULL,NULL)||nq_adverb(t->w+i)||qr_pron(t->w[i].key))return false;
        if(i>lo&&qr_break(t->w+i-1,t->w+i))return false;
        if(!nominal&&!isupper((unsigned char)*t->w[i].a))return false;
        if(i>lo&&strchr(t->w[i].key,'\''))return false;
    }
    *out=nq_words(t,lo,hi);return true;
}
typedef struct {
    QRSpan actor,recipient,content,second,source,prior,before_action,after_action;
    const NQVerb*verb;
    HmTime tense;HmScope scope;
    bool negative,direct;
} NQEvent;
#define NQ_MAX 192u
typedef struct{NQEvent e[NQ_MAX];size_t n;bool limited;}NQEvents;

/* A reporting tag is parsed as finite verb + constrained participant
 * structure, with a same-subject coordinated action as an optional
 * preceding event. No nearest-name or bag-of-words attribution. */
static bool nq_tag(const QRTokens*t,size_t lo,size_t hi,bool inverted,NQEvent*e){
    if(lo>=hi||hi-lo>32)return false;
    size_t v=hi;HmTime tense=HM_TENSE_ANY;const NQVerb*verb=NULL;
    for(size_t i=lo;i<hi;i++){
        HmTime tm=HM_TENSE_ANY;bool nf=false;const NQVerb*k=nq_verb(t->w[i].key,&tm,&nf);
        if(k&&!nf){if(verb)return false;verb=k;v=i;tense=tm;}
    }
    if(!verb)return false;
    size_t actor_end=v;
    for(size_t i=lo;i<hi;i++)if(qr_in(t->w[i].key,(const char*const[]){"allegedly","supposedly","reportedly","apparently","possibly","perhaps",NULL}))e->scope=HM_REPORT;
    while(actor_end>lo&&nq_adverb(t->w+actor_end-1))actor_end--;
    if(actor_end>lo&&qr_in(t->w[actor_end-1].key,(const char*const[]){"not","never","didn't","doesn't","don't",NULL})){
        e->negative=true;
        if(qr_eq(t->w[actor_end-1].key,"didn't"))tense=HM_PAST;
        actor_end--;
    }
    if(actor_end>lo&&qr_in(t->w[actor_end-1].key,(const char*const[]){"did","do","does",NULL})){
        if(!qr_eq(t->w[v].key,verb->base))return false;
        tense=qr_eq(t->w[actor_end-1].key,"did")?HM_PAST:HM_PRESENT;actor_end--;
    }
    if(actor_end>lo&&qr_in(t->w[actor_end-1].key,(const char*const[]){"might","may","could","would","will","can","should","must",NULL})){
        if(!qr_eq(t->w[v].key,verb->base))return false;
        e->scope=HM_MODAL;if(qr_eq(t->w[actor_end-1].key,"will"))tense=HM_FUTURE;actor_end--;
    }
    while(actor_end>lo&&nq_adverb(t->w+actor_end-1))actor_end--;
    while(lo<actor_end&&nq_adverb(t->w+lo))lo++;
    size_t tail=v+1,end=hi;
    while(tail<end&&nq_adverb(t->w+tail))tail++;
    while(end>tail&&nq_adverb(t->w+end-1))end--;
    if(v==lo&&inverted){
        if(e->negative||e->scope!=HM_ASSERT)return false;
        size_t to=end;for(size_t i=tail;i<end;i++)if(qr_eq(t->w[i].key,"to")){to=i;break;}
        if(!nq_nominal(t,tail,to,&e->actor))return false;
        if(to<end&&!nq_nominal(t,to+1,end,&e->recipient))return false;
    }else{
        if(!nq_nominal(t,lo,actor_end,&e->actor)){
            /* Explicit coordination preserves the earlier actor; the suffix
               must end at the conjunction, and cannot add a second subject. */
            if(actor_end<=lo+2||!qr_eq(t->w[actor_end-1].key,"and"))return false;
            size_t a=lo+1;while(a<actor_end-1&&isupper((unsigned char)*t->w[a].a))a++;
            for(;a<actor_end-1;a++){
                QRSpan actor={0};if(!nq_nominal(t,lo,a,&actor))continue;
                const char*action=t->w[a].key;size_t len=strlen(action);
                if(len<3||(!(len>2&&!strcmp(action+len-2,"ed"))&&!qr_in(action,(const char*const[]){"stood","sat","smiled","laughed","took","looked","turned","went","came","rose","nodded","paused","opened","closed","shook","ran","stopped",NULL})))continue;
                bool blocked=false;for(size_t j=a;j<actor_end-1;j++)blocked|=nq_forbidden(t->w[j].key)&&!qr_in(t->w[j].key,(const char*const[]){"to","and",NULL});
                if(blocked)continue;
                e->actor=actor;
                for(size_t j=actor_end;j<v;j++)if(qr_eq(t->w[j].key,"then"))e->before_action=nq_words(t,a,actor_end-1);
                break;
            }
            if(!e->actor.a)return false;
        }
        if(tail<end&&qr_eq(t->w[tail].key,"to"))tail++;
        else if(tail<end&&!verb->receiver)return false;
        if(tail<end&&!nq_nominal(t,tail,end,&e->recipient))return false;
    }
    e->verb=verb;e->tense=tense;e->source=nq_words(t,lo,hi);return true;
}
static bool nq_report(QRSpan s,bool after,NQEvent*e){
    if(!s.a)return false;
    QRTokens t=qr_tokens(s.a,s.z);
    if(!t.n||t.n==96)return false;
    size_t lo=0,hi=t.n;
    if(after){
        /* Report tag ends at an explicit narrative adjunct or a clause
           boundary; the succeeding action is a different event. */
        for(size_t i=1;i<hi;i++){
            if(qr_break(t.w+i-1,t.w+i)){hi=i;break;}
            if(qr_in(t.w[i].key,(const char*const[]){"before","after","while","as","then","and",NULL})){
                size_t action=i+1;
                if(qr_eq(t.w[i].key,"and")&&action<hi&&qr_eq(t.w[action].key,"then"))action++;
                if((qr_eq(t.w[i].key,"then")||(qr_eq(t.w[i].key,"and")&&action==i+2))&&action<hi){
                    size_t end=action+1;while(end<hi&&!qr_break(t.w+end-1,t.w+end))end++;
                    e->after_action=nq_words(&t,action,end);
                }
                hi=i;break;
            }
        }
    }else{
        for(size_t i=1;i<t.n;i++)if(qr_break(t.w+i-1,t.w+i))lo=i;
    }
    return nq_tag(&t,lo,hi,after,e);
}
static void nq_add(NQEvents*set,const NQEvent*e){
    if(set->n==NQ_MAX){set->limited=true;return;}
    set->e[set->n++]=*e;
}
static bool nq_sentence_end(const char*a,const char*z){
    for(;a<z;a++)if(strchr(".!?;\n",*a))return true;
    return false;
}
static QRSpan nq_source_join(QRSpan a,QRSpan b){
    if(!a.a)return b;
    if(!b.a)return a;
    return (QRSpan){a.a<b.a?a.a:b.a,a.z>b.z?a.z:b.z};
}
static void nq_collect_direct(const char*body,NQEvents*set){
    const char*end=body+strlen(body),*p=body;
    NQRegion r={0};
    while(nq_region(p,end,&r)){
        if(!r.content.a){set->limited=true;break;}
        const char*l=r.whole.a;
        while(l>p&&r.whole.a-l<512&&!strchr(".!?;\n",l[-1]))l--;
        const char*z=r.whole.z,*next_end=end;
        const char*cl=NULL;size_t w=0;const char*next=nq_find_open(z,end,&cl,&w);
        if(next)next_end=next;
        while(z<next_end&&z-r.whole.z<512&&*z!='\n'&&!strchr(".!?;",*z))z++;
        NQEvent before={0},after={0};
        bool b=nq_report((QRSpan){l,r.whole.a},false,&before);
        bool a=false;
        if(r.content.z>r.content.a&&r.content.z[-1]!='.'&&
           r.whole.z<end&&!strchr(".!?;",*r.whole.z)){
            a=nq_report((QRSpan){r.whole.z,z},true,&after);
            /* A tag ahead of the next opening delimiter can introduce
               that quotation. A closing comma inside the previous quote
               permits a split utterance only when the tag ends with comma. */
            if(a&&next&&z==next&&r.content.z[-1]!=','&&!nq_sentence_end(after.source.z,next))a=false;
        }
        if(b&&a&&(!qr_equal_span(before.actor,after.actor)||before.verb!=after.verb||
                   before.tense!=after.tense||before.negative!=after.negative||before.scope!=after.scope||
                   (before.recipient.a&&after.recipient.a&&!qr_equal_span(before.recipient,after.recipient)))){
            p=r.whole.z;continue;
        }
        if(!a&&!b){p=r.whole.z;continue;}
        NQEvent e=a?after:before;
        if(b&&!e.recipient.a)e.recipient=before.recipient;
        e.direct=true;e.content=nq_trim(r.content);
        if(e.content.a&&e.content.z[-1]==',')e.content.z--;
        e.source=nq_source_join(r.whole,e.source);
        if(b)e.source=nq_source_join(e.source,before.source);
        if(e.after_action.a)e.source=nq_source_join(e.source,e.after_action);
        p=r.whole.z;
        /* Split reporting clause: "...," actor said, "...". The
           following segment stays within the same utterance coordinate. */
        if(a&&!b&&next&&z==next&&r.content.z[-1]==','&&after.source.z<next){
            QRSpan gap=nq_trim((QRSpan){after.source.z,next});
            NQRegion tail={0};
            if(gap.a&&gap.z-gap.a==1&&*gap.a==','&&nq_region(next,end,&tail)&&tail.content.a){
                e.second=nq_trim(tail.content);e.source=nq_source_join(e.source,tail.whole);
                p=tail.whole.z;
            }
        }
        if(e.content.a&&e.content.z>e.content.a&&e.source.z-e.source.a<=2048)nq_add(set,&e);
        if(set->limited)break;
    }
}
static void nq_collect_indirect(const char*body,NQEvents*set){
    const char*end=body+strlen(body),*a=body;
    NQRegion region={0};bool has=nq_region(body,end,&region);
    while(a<end){
        const char*z=a;while(z<end&&!strchr(".!?;\n",*z))z++;
        while(has&&region.whole.z<=a)has=nq_region(region.whole.z,end,&region);
        /* Quotes, including unmatched quotation starts, reserve this
           clause for the direct-quotation scanner. */
        if(!has||region.whole.a>=z){
            QRTokens t=qr_tokens(a,z);
            for(size_t i=2;i+1<t.n&&t.n<96;i++){
                bool that=qr_eq(t.w[i].key,"that");
                bool question=qr_in(t.w[i].key,(const char*const[]){"whether","if","where","when","why","how","what","who",NULL});
                bool infinitive=qr_eq(t.w[i].key,"to");
                if(!that&&!question&&!infinitive)continue;
                NQEvent e={0};
                if(nq_tag(&t,0,i,false,&e)){
                    if(question&&!qr_in(e.verb->base,(const char*const[]){"ask","inquire","enquire",NULL}))continue;
                    if(infinitive&&(!qr_in(e.verb->base,(const char*const[]){"ask","tell","promise","warn","remind","urge","beg","order","command",NULL})||
                       (!e.recipient.a&&!qr_eq(e.verb->base,"promise"))))continue;
                    e.content=(QRSpan){t.w[that?i+1:i].a,t.w[t.n-1].z};
                    e.source=nq_source_join(e.source,e.content);nq_add(set,&e);break;
                }
            }
        }
        a=z<end?z+1:end;
        /* Never tokenize an inner sentence of an opaque direct quote. */
        if(has&&a>region.whole.a&&a<region.whole.z){
            a=region.whole.z;
            while(a<end&&!strchr(".!?;\n",*a))a++;
            if(a<end)a++;
        }
        if(set->limited)break;
    }
}
static void nq_link(NQEvents*s){
    /* Direct turns were observed in textual order. Link only an immediately
       following reply to a question, without intervening narrative content.
       An inferred receiver is not an assertion from the quoted proposition. */
    for(size_t i=1;i<s->n;i++){
        NQEvent*e=s->e+i,*p=s->e+i-1;
        if(!e->direct||!p->direct||!e->verb->reply||e->scope!=HM_ASSERT||p->scope!=HM_ASSERT||
           e->negative||p->negative||e->recipient.a||!p->actor.a||qr_equal_span(p->actor,e->actor)||
           e->source.a<p->source.z||e->source.a-p->source.z>64)continue;
        if(!qr_eq(p->verb->base,"ask")&&!qr_eq(p->verb->base,"inquire")&&p->content.z[-1]!='?')continue;
        QRTokens gap=qr_tokens(p->source.z,e->source.a);
        if(gap.n)continue;
        if(p->recipient.a&&!qr_equal_span(p->recipient,e->actor))continue;
        e->recipient=p->actor;e->prior=p->source;
    }
}

/* Reuse the structured dialogue observer's script validation. Role spans
 * are reattached to the exact original row, never to an arbitrary match
 * elsewhere in the passage. */
static QRSpan nq_locate(QRSpan source,const char*value,const char*start){
    if(!value||!*value||!source.a)return (QRSpan){0};
    if(!start)start=source.a;
    const char*p=strstr(start,value);size_t n=strlen(value);
    if(!p||p<source.a||p+n>source.z)return (QRSpan){0};
    return (QRSpan){p,p+n};
}
static bool nq_collect_scripts(const Knowledge*k,const HmGraph*g,NQEvents*s){
    HmGraph local={.body=g->body};const HmGraph*frames=g;
    bool script=false;
    for(size_t j=0;j<g->n;j++)if(g->v[j].qualifier&&qr_eq(g->v[j].qualifier,"dialogue-script")){script=true;break;}
    if(!script&&strchr(g->body,':')){
        if(!hm_observe_dialogue(k,g->body,&local)){hm_graph_free(&local);return false;}
        frames=&local;
    }
    size_t begin=s->n;
    for(size_t j=0;j<frames->n;j++){
        const HmFrame*f=frames->v+j;
        if(!f->qualifier||!qr_eq(f->qualifier,"dialogue-script")||f->scope!=HM_ASSERT||!f->source_positioned||
            !f->source||!f->role[HM_SUBJECT]||!f->role[HM_COMPLEMENT])continue;
        size_t n=strlen(f->source),m=strlen(g->body);
        if(f->source_offset>m||n>m-f->source_offset||memcmp(g->body+f->source_offset,f->source,n))continue;
        NQEvent e={0};e.source=(QRSpan){g->body+f->source_offset,g->body+f->source_offset+n};
        e.actor=nq_locate(e.source,f->role[HM_SUBJECT],NULL);
        e.recipient=nq_locate(e.source,f->role[HM_RECIPIENT],e.actor.z);
        const char*colon=memchr(e.source.a,':',n);
        if(!colon||!e.actor.a)continue;
        e.content=nq_locate(e.source,f->role[HM_COMPLEMENT],colon+1);
        if(!e.content.a)continue;
        e.verb=nq_verb(f->predicate,NULL,NULL);if(!e.verb)continue;
        e.tense=HM_PAST;e.direct=true;
        if(s->n>begin){
            NQEvent*p=s->e+s->n-1;
            if(!e.recipient.a&&p->content.z[-1]=='?'&&p->source.z<=e.source.a&&e.source.a-p->source.z<8&&
                !qr_equal_span(e.actor,p->actor)&&(!p->recipient.a||qr_equal_span(e.actor,p->recipient))){
                QRTokens reply=qr_tokens(e.content.a,e.content.z),gap=qr_tokens(p->source.z,e.source.a);
                if(!gap.n&&reply.n&&qr_in(reply.w[0].key,(const char*const[]){"yes","no","certainly","sure","absolutely",NULL})){
                    e.verb=nq_verb("answer",NULL,NULL);e.recipient=p->actor;e.prior=p->source;
                }
            }
        }
        nq_add(s,&e);
    }
    hm_graph_free(&local);return true;
}

typedef struct {
    QRSpan actor,recipient,content;
    const NQVerb*verb;
    HmTime tense;
    int role; /* HM_SUBJECT/HM_RECIPIENT/HM_COMPLEMENT, -1 polar, -2 action */
    bool direct,negative,response,fragment,sequence,before,order_last;
} NQQuery;
static bool nq_query(const char*q,NQQuery*r){
    const char*z=q+strlen(q);NQRegion quote={0};bool quoted=nq_region(q,z,&quote);
    if(quoted&&!quote.content.a)return false;
    QRTokens t=qr_tokens(q,quoted?quote.whole.a:z);
    if(t.n<2||t.n==96)return false;
    bool who=qr_eq(t.w[0].key,"who")||qr_eq(t.w[0].key,"whom");
    bool what=qr_eq(t.w[0].key,"what");
    bool polar=!who&&!what;
    size_t aux=polar?0:1;
    bool finite=aux<t.n&&qr_in(t.w[aux].key,(const char*const[]){"did","do","does","didn't","doesn't","don't",NULL});
    if(polar&&!finite)return false;
    r->role=polar?-1:what?HM_COMPLEMENT:finite?HM_RECIPIENT:HM_SUBJECT;
    r->tense=finite&&qr_in(t.w[aux].key,(const char*const[]){"did","didn't",NULL})?HM_PAST:HM_PRESENT;
    r->negative=finite&&strchr(t.w[aux].key,'\'');
    size_t start=finite?aux+1:1,v=start;
    bool gerund=false;
    for(;v<t.n;v++){
        HmTime tm=HM_TENSE_ANY;bool nf=false;const NQVerb*verb=nq_verb(t.w[v].key,&tm,&nf);
        if(verb){r->verb=verb;gerund=nf;if(!finite)r->tense=tm;break;}
    }
    if(!r->verb)return false;
    if(finite){
        /* "What did Nora do before/after saying ‘...’?" retains the
           requested action and the separate speech anchor. */
        if(what&&gerund&&quoted&&v>=start+3&&qr_eq(t.w[v-2].key,"do")&&
           qr_in(t.w[v-1].key,(const char*const[]){"before","after",NULL})){
            r->role=-2;r->before=qr_eq(t.w[v-1].key,"before");
            if(!nq_nominal(&t,start,v-2,&r->actor))return false;
        }else{
            bool negative=v>start&&qr_eq(t.w[v-1].key,"not");
            if(negative)r->negative=true;
            if(gerund||!qr_eq(t.w[v].key,r->verb->base)||!nq_nominal(&t,start,v-(size_t)negative,&r->actor))return false;
        }
    }else if(v!=1||gerund)return false;
    size_t a=v+1,b=t.n;
    if(quoted){r->direct=true;r->content=nq_trim(quote.content);if(!r->content.a)return false;}
    if(a<b&&qr_eq(t.w[a].key,"in")&&a+2<b&&qr_eq(t.w[a+1].key,"response")&&qr_eq(t.w[a+2].key,"to")){
        r->response=true;a+=3;
        if(a==b||!nq_nominal(&t,a,b,&r->recipient))return false;
    }else if(r->role==HM_COMPLEMENT&&a<b&&qr_eq(t.w[a].key,"back")&&a+1<b&&qr_eq(t.w[a+1].key,"to")){
        r->response=true;a+=2;
        if(!nq_nominal(&t,a,b,&r->recipient))return false;
    }else if(r->role==HM_SUBJECT&&!quoted&&a+1==b&&qr_in(t.w[a].key,(const char*const[]){"first","last",NULL})){
        r->sequence=true;r->order_last=qr_eq(t.w[a].key,"last");
    }else if(quoted&&a+2==b&&qr_eq(t.w[a].key,"the")&&qr_in(t.w[a+1].key,(const char*const[]){"words","phrase","sentence","question",NULL})){
        r->fragment=qr_eq(t.w[a+1].key,"words")||qr_eq(t.w[a+1].key,"phrase");
    }else if(a<b&&qr_eq(t.w[a].key,"to")){
        a++;
        if(a==b){if(r->role!=HM_RECIPIENT)return false;}
        else if(!nq_nominal(&t,a,b,&r->recipient))return false;
    }else if(a<b&&qr_eq(t.w[a].key,"that")&&!quoted){
        if(a+1==b)return false;
        r->content=nq_words(&t,a+1,b);
    }else if(a<b){
        if(r->verb->receiver&&(r->role==HM_COMPLEMENT||r->role==HM_SUBJECT||polar)){
            /* "Did Mira tell Theo that ...?" */
            size_t split=b;
            if(!quoted)for(size_t i=a;i<b;i++)if(qr_eq(t.w[i].key,"that")){split=i;break;}
            if(!nq_nominal(&t,a,split,&r->recipient))return false;
            if(split<b){if(split+1==b)return false;r->content=nq_words(&t,split+1,b);}
        }else return false;
    }
    if(quoted){
        QRTokens suffix=qr_tokens(quote.whole.z,z);
        if(suffix.n){
            if(suffix.n==1&&r->role==HM_RECIPIENT&&qr_eq(suffix.w[0].key,"to")){}
            else if(r->recipient.a||suffix.n<2||!qr_eq(suffix.w[0].key,"to")||!nq_nominal(&suffix,1,suffix.n,&r->recipient))return false;
        }
    }
    if(r->role==HM_SUBJECT&&!r->recipient.a&&!r->content.a&&!r->sequence)return false;
    if(r->role==HM_RECIPIENT&&r->recipient.a)return false;
    if(r->negative&&!polar)return false;
    return true;
}
static bool nq_named(QRSpan s){
    if(!s.a)return false;
    QRTokens t=qr_tokens(s.a,s.z);
    return t.n>0&&!(t.n==1&&qr_pron(t.w[0].key));
}
static char*nq_content(const NQEvent*e){
    char*a=qr_copy(e->content);
    if(!e->second.a)return a;
    char*b=qr_copy(e->second);ChatBuf out={0};
    bool ok=a&&b&&cb_add(&out,a)&&cb_add(&out," ")&&cb_add(&out,b);
    free(a);free(b);
    if(!ok){free(out.s);return NULL;}return out.s;
}
static bool nq_match_content(const NQQuery*r,const NQEvent*e){
    if(!r->content.a)return true;
    if(r->direct!=e->direct)return false;
    char*q=qr_copy(r->content),*a=nq_content(e);
    bool same=q&&a&&qr_quoted_match(q,a,r->fragment);
    free(q);free(a);return same;
}
static bool nq_matches(const NQQuery*r,const NQEvent*e){
    if(e->scope!=HM_ASSERT||e->tense!=r->tense||!nq_same_verb(r->verb,e->verb))return false;
    if(r->actor.a&&(!nq_named(e->actor)||!qr_equal_span(r->actor,e->actor)))return false;
    if(r->recipient.a&&(!nq_named(e->recipient)||!qr_equal_span(r->recipient,e->recipient)))return false;
    if(r->response&&(!e->verb->reply||!e->recipient.a))return false;
    return nq_match_content(r,e);
}
static bool nq_action(QRSpan a){
    if(!a.a)return false;
    QRTokens t=qr_tokens(a.a,a.z);
    if(!t.n||isupper((unsigned char)*t.w[0].a)||qr_pron(t.w[0].key)||nq_forbidden(t.w[0].key))return false;
    size_t n=strlen(t.w[0].key);
    return (n>=3&&!strcmp(t.w[0].key+n-2,"ed"))||
        qr_in(t.w[0].key,(const char*const[]){"stood","sat","took","went","came","rose","shook","ran","picked","put","left","held","swept","slid","began","saw","gave","got","turned","walked",NULL});
}
static bool nq_reporter(const char*q,QRSpan*reporter,const char**inner){
    const char*end=q+strlen(q),*comma=strchr(q,',');
    if(!comma)return false;
    QRTokens t=qr_tokens(q,comma);
    if(t.n<3||!qr_eq(t.w[0].key,"according")||!qr_eq(t.w[1].key,"to")||!nq_nominal(&t,2,t.n,reporter))return false;
    *inner=comma+1;while(*inner<end&&isspace((unsigned char)**inner))(*inner)++;
    return *inner<end;
}
static bool nq_nested_project(const NQEvents*outer,QRSpan reporter,const NQQuery*r,const HmGraph*g,Evidence*out,bool*polar){
    char*best=NULL,*proof=NULL;bool conflict=false,ok=true;
    if(!r->content.a||(r->role!=HM_SUBJECT&&r->role!=-1))return true;
    for(size_t i=0;i<outer->n&&ok;i++){
        const NQEvent*p=outer->e+i;
        if(!p->direct||p->scope!=HM_ASSERT||p->negative||!qr_equal_span(reporter,p->actor))continue;
        char*text=nq_content(p);if(!text){ok=false;break;}
        NQEvents inside={0};nq_collect_direct(text,&inside);
        if(!inside.limited)for(size_t j=0;j<inside.n;j++){
            const NQEvent*e=inside.e+j;
            if(!nq_matches(r,e)||!nq_named(e->actor))continue;
            char*answer=r->role==-1?chat_dup(r->negative==e->negative?"一致":"反証"):e->negative?NULL:qr_copy(e->actor);
            if(!answer)continue;
            if(best&&!hm_same(best,answer))conflict=true;
            if(!best){best=answer;proof=qr_copy(p->source);if(!proof)ok=false;}else free(answer);
        }
        free(text);
    }
    if(ok&&best&&!conflict&&hm_source_valid(g->body,proof)){*polar=r->role==-1;ok=evidence_add(out,best,"提示資料内の入れ子の発話関係",proof,"hds-narrative-quote-v3");}
    free(best);free(proof);return ok;
}
bool hm_narrative_quote_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    (void)k;
    if(!g||!g->body||!q||!out||!polar||out->n)return true;
    *polar=false;
    if(strlen(g->body)>65536||strlen(q)>CHAT_QUERY_MAX)return true;
    NQQuery r={0};QRSpan reporter={0};const char*inner=q;
    (void)nq_reporter(q,&reporter,&inner);
    if(!nq_query(inner,&r))return true;
    NQEvents set={0};nq_collect_direct(g->body,&set);nq_link(&set);nq_collect_indirect(g->body,&set);
    if(!nq_collect_scripts(k,g,&set))return false;
    if(set.limited)return true;
    if(reporter.a)return nq_nested_project(&set,reporter,&r,g,out,polar);
    char*best=NULL,*proof=NULL;
    const NQEvent*order=NULL;QRSpan order_proof={0};size_t ordered=0;bool conflict=false;
    if(r.sequence){
        for(size_t j=0;j<set.n;j++){
            const NQEvent*e=set.e+j;
            if(!nq_matches(&r,e)||e->negative||!nq_named(e->actor))continue;
            order_proof=nq_source_join(order_proof,e->source);ordered++;
            if(!order||(r.order_last?e->source.a>order->source.a:e->source.a<order->source.a))order=e;
        }
    }
    for(size_t i=0;i<set.n;i++){
        const NQEvent*e=set.e+i;
        if((r.sequence&&(ordered<2||e!=order))||!nq_matches(&r,e))continue;
        char*answer=NULL;
        QRSpan source=nq_source_join(e->source,e->prior);
        if(r.sequence)source=nq_source_join(source,order_proof);
        if(r.role==-1)answer=chat_dup(r.negative==e->negative?"一致":"反証");
        else if(e->negative)continue;
        else if(r.role==HM_SUBJECT&&nq_named(e->actor))answer=qr_copy(e->actor);
        else if(r.role==HM_RECIPIENT&&nq_named(e->recipient))answer=qr_copy(e->recipient);
        else if(r.role==HM_COMPLEMENT)answer=nq_content(e);
        else if(r.role==-2){
            QRSpan action=r.before?e->before_action:e->after_action;
            if(nq_action(action))answer=qr_copy(action);
        }
        if(!answer)continue;
        char*doc=qr_copy(source);
        if(!doc){free(answer);free(best);free(proof);return false;}
        if(!hm_source_valid(g->body,doc)){free(doc);free(answer);continue;}
        if(best&&!hm_same(best,answer))conflict=true;
        if(!best){best=answer;proof=doc;}else{free(doc);free(answer);}
    }
    bool ok=true;
    if(best&&!conflict){
        *polar=r.role==-1;
        ok=evidence_add(out,best,"提示資料の発話・対話関係",proof,"hds-narrative-quote-v3");
    }
    free(best);free(proof);return ok;
}
