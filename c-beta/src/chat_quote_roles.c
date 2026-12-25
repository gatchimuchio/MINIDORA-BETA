/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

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
typedef struct {QRSpan speaker,listener,content,source;QRVerb verb;} QREvent;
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
    e->speaker=actor;e->listener=receiver;e->verb=verb;return true;
}
static const char *qr_open(const char*p,size_t *n,const char **close){
    for(;*p;p++){
        if(*p=='"'){*n=1;*close="\"";return p;}
        if(!strncmp(p,"“",3)){*n=3;*close="”";return p;}
        if(!strncmp(p,"「",3)){*n=3;*close="」";return p;}
    }return NULL;
}
static const char *qr_prev(const char *body,const char *p){
    const char*a=p;size_t n=0;while(a>body&&n<320){if(a[-1]=='"'||a[-1]=='\n')break;a--;n++;}return a;
}
static const char *qr_next(const char*p){
    const char*z=p;size_t n=0;while(*z&&*z!='"'&&*z!='\n'&&n<320){z++;n++;}return z;
}
static char *qr_copy(QRSpan s){
    if(!s.a||!s.z||s.a>=s.z)return NULL;
    while(s.z>s.a&&isspace((unsigned char)s.z[-1]))s.z--;
    while(s.a<s.z&&isspace((unsigned char)*s.a))s.a++;
    size_t n=(size_t)(s.z-s.a);char *v=malloc(n+1);if(v){memcpy(v,s.a,n);v[n]=0;}return v;
}
static bool qr_equal_span(QRSpan a,QRSpan b){char*x=qr_copy(a),*y=qr_copy(b);bool ok=x&&y&&chat_equal(x,y);free(x);free(y);return ok;}
bool reading_quote_roles(const Knowledge*k,const char*body,const char*q,Evidence*out){
    (void)k;
    if(!body||!q||strlen(body)>65536)return true;
    QRTokens qt=qr_tokens(q,q+strlen(q));if(qt.n<2)return true;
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
    }
    QRSpan best={0},bestsource={0};bool ambiguous=false;
    const char*p=body,*close;size_t openlen;size_t checked=0;
    QREvent previous={0};const char *previous_end=NULL;
    while((p=qr_open(p,&openlen,&close))!=NULL&&checked++<192){
        const char*a=p+openlen,*z=strstr(a,close);if(!z)break;size_t clen=strlen(close);
        const char*next=z+clen;
        const char *rz=qr_next(next);
        QRTokens l=qr_tokens(qr_prev(body,p),p),r=qr_tokens(next,rz);
        QREvent before={0},after={0};bool b=qr_report(&l,true,&before),c=qr_report(&r,false,&after);
        /* A reporting clause that introduces the next quote is not a
           postposed attribution of this quote. */
        if(c&&*rz=='"'&&r.n){
            const char *gap=r.w[r.n-1].z;bool ends=false;
            for(;gap<rz;gap++)if(strchr(".!?;",*gap))ends=true;
            if(!ends)c=false;
        }
        if(!b&&!c&&previous_end&&p>previous_end&&p-previous_end<32){
            QRTokens join=qr_tokens(previous_end,p);
            if(join.n==1&&(qr_eq(join.w[0].key,"and")||qr_eq(join.w[0].key,"or"))){before=previous;b=true;}
        }
        QREvent x={0};if(b&&c&&!qr_equal_span(before.speaker,after.speaker)){p=next;continue;}
        if(c)x=after;else if(b)x=before;else{p=next;continue;}
        x.content=(QRSpan){a,z};
        x.source=(QRSpan){b?before.speaker.a:p,c?r.w[r.n-1].z:next};
        if(x.source.z<x.content.z)x.source.z=next;
        if((size_t)(x.source.z-x.source.a)>1024)x.source=(QRSpan){p,next};
        previous=x;previous_end=next;
        if(!qr_matchverb(verb,x.verb)){p=next;continue;}
        if(target.a){
            QRTokens tt=qr_tokens(target.a,target.z);size_t matched=0,needed=0;
            for(size_t i=0;i<tt.n;i++)if(!qr_function(tt.w[i].key)){needed++;matched+=qr_lit(x.speaker,tt.w[i].key);}
            if(!needed||needed!=matched){p=next;continue;}
        }
        /* Match question's quoted/topic content or bound receiver. A bare
           deictic "who said that" does not identify an utterance. */
        size_t needed=0,matched=0,listen=0;bool to_listener=what&&v+1<qt.n&&qr_eq(qt.w[v+1].key,"to");
        for(size_t i=v+1;i<qt.n;i++)if(!qr_function(qt.w[i].key)&&!qr_pron(qt.w[i].key)){
            needed++;if(x.listener.a&&qr_lit(x.listener,qt.w[i].key)){matched++;listen++;}
            else if(!to_listener&&qr_lit(x.content,qt.w[i].key))matched++;
        }
        if(needed!=matched||(who&&!asks_listener&&!needed)||(what&&needed&&listen!=needed&&verb!=QR_SAY)){p=next;continue;}
        QRSpan answer=what?x.content:asks_listener?x.listener:x.speaker;
        if(!answer.a||answer.z<=answer.a){p=next;continue;}
        if(!what){QRTokens at=qr_tokens(answer.a,answer.z);if(at.n==1&&qr_pron(at.w[0].key)){p=next;continue;}}
        if(best.a&&!qr_equal_span(best,answer)){ambiguous=true;break;}
        best=answer;bestsource=x.source;p=next;
    }
    if(!best.a||ambiguous)return true;
    char*val=qr_copy(best),*src=qr_copy(bestsource);
    if(!val||!src){free(val);free(src);return false;}
    bool ok=evidence_add(out,val,"提示資料の発話主体・内容",src,"reading-quote-roles-v1");
    free(val);free(src);return ok;
}
