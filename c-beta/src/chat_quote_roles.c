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
