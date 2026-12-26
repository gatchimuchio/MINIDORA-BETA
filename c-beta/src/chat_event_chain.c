/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* Explicit event-coordinate chains. Pairwise calendar/marker questions
 * already have a provider (temporal_reason); this provider retains the
 * identities of intermediate nodes and joins their role coordinates.
 * Mere sentence order is never a temporal edge. */
#define EC_N 64u
#define EC_W 96u
typedef struct {const char*a,*z;} EcSpan;
typedef struct {EcSpan s;char k[64];bool cap;} EcWord;
typedef struct {EcWord w[EC_W];size_t n;} EcText;
typedef struct {EcSpan actor,theme,where,from,when,action,clause,proof;char lemma[80];int date;bool personal;} EcEvent;
typedef struct {EcEvent v[EC_N];size_t n;EcSpan edge[EC_N][EC_N];bool bad;} EcChain;
typedef enum {EC_ACTION,EC_THEME,EC_WHERE,EC_FROM,EC_WHEN,EC_WHO,EC_POLAR} EcRole;
typedef enum {EC_AFTER,EC_BEFORE,EC_FIRST,EC_LAST} EcOrder;
typedef struct {EcRole role;EcOrder order;EcEvent select,anchor;bool closest,context,valid;} EcQuery;
static bool ec_empty(EcSpan s){return !s.a||!s.z||s.a>=s.z;}
static bool ec_eq(const EcWord*w,const char*s){return !strcmp(w->k,s);}
static bool ec_in(const EcWord*w,const char*const*v){for(;*v;v++)if(ec_eq(w,*v))return true;return false;}
#define EC_IS(w,...) ec_in(w,(const char*const[]){__VA_ARGS__,NULL})
static bool ec_char(unsigned char c){return isalnum(c)||c>=128;}
static EcText ec_text(EcSpan s){
    EcText t={0};const char*p=s.a;if(ec_empty(s))return t;
    while(p<s.z&&t.n<EC_W){while(p<s.z&&!ec_char((unsigned char)*p))p++;if(p>=s.z)break;
        EcWord*w=t.w+t.n++;w->s.a=p;w->cap=isupper((unsigned char)*p)!=0;size_t n=0;
        while(p<s.z&&(ec_char((unsigned char)*p)||((*p=='-'||*p=='\'')&&p+1<s.z&&ec_char((unsigned char)p[1])))){if(n+1<sizeof w->k)w->k[n++]=(char)tolower((unsigned char)*p);p++;}
        w->k[n]=0;w->s.z=p;
    }return t;
}
static EcSpan ec_part(const EcText*t,size_t a,size_t z){return a<z&&z<=t->n?(EcSpan){t->w[a].s.a,t->w[z-1].s.z}:(EcSpan){0};}
static EcSpan ec_union(EcSpan a,EcSpan b){if(ec_empty(a))return b;if(ec_empty(b))return a;return(EcSpan){a.a<b.a?a.a:b.a,a.z>b.z?a.z:b.z};}
static bool ec_gap(const EcWord*a,const EcWord*b,const char*m){for(const char*p=a->s.z;p<b->s.a;p++)if(strchr(m,*p))return true;return false;}
static bool ec_det(const EcWord*w){return EC_IS(w,"the","a","an");}
static bool ec_pron(const EcWord*w){return EC_IS(w,"he","she","they","him","her","them","his","their","it","its","we","i","you");}
static bool ec_aux(const EcWord*w){return EC_IS(w,"did","does","do","is","are","am","was","were","have","has","had","will","would","could","can","may","might","must","should");}
static bool ec_prep(const EcWord*w){return EC_IS(w,"in","on","at","to","from","with","by","for","under","over","near","inside","outside","during","before","after","through","into","of","around");}
static bool ec_risk(const EcWord*w){return EC_IS(w,"if","unless","whether","not","never","might","may","could","would","perhaps","possibly","probably","said","told","claimed","thought","believed","wanted","planned","hoped","tried","or","supposed")||strstr(w->k,"n't");}
static bool ec_marker(const EcWord*w){return EC_IS(w,"then","next","afterwards","afterward","subsequently","later","earlier","first","initially","finally","last","previously");}
static bool ec_time(const EcWord*w){return EC_IS(w,"monday","tuesday","wednesday","thursday","friday","saturday","sunday","january","february","march","april","may","june","july","august","september","october","november","december","morning","afternoon","evening","night","noon","midnight","today","yesterday","tomorrow","year","month","week","day");}
static int ec_year(const EcWord*w){if(strlen(w->k)!=4)return 0;for(size_t i=0;i<4;i++)if(!isdigit((unsigned char)w->k[i]))return 0;int n=atoi(w->k);return n>=1000&&n<=2500?n:0;}
static bool ec_nominal(EcSpan s){
    EcText t=ec_text(s);if(!t.n||t.n>=12||ec_det(t.w+t.n-1))return false;
    for(size_t i=0;i<t.n;i++)if(ec_aux(t.w+i)||ec_prep(t.w+i)||EC_IS(t.w+i,"and","or","but","because","who","which","when","where","what"))return false;
    return true;
}
static bool ec_same(EcSpan a,EcSpan b){
    if(ec_empty(a)||ec_empty(b))return ec_empty(a)&&ec_empty(b);
    EcText x=ec_text(a),y=ec_text(b);size_t i=0,j=0;
    while(i<x.n&&ec_det(x.w+i))i++;
    while(j<y.n&&ec_det(y.w+j))j++;
    if(x.n-i!=y.n-j||i==x.n)return false;
    while(i<x.n&&j<y.n)if(strcmp(x.w[i++].k,y.w[j++].k))return false;
    return true;
}
static bool ec_verb(const Knowledge*k,const EcWord*w,unsigned forms,char out[80]){
    if(w->cap||ec_aux(w)||ec_prep(w)||ec_marker(w)||ec_pron(w))return false;
    LexVerbs v={0};LexVerb x={0};
    if(!lexical_verbs(k,w->k,&v)||v.limited||!lexical_select(&v,forms,NULL,&x)||!x.known)return false;
    snprintf(out,80,"%s",x.lemma);return true;
}
static bool ec_person(const Knowledge*k,EcSpan s){
    EcText t=ec_text(s);size_t a=0;while(a<t.n&&ec_det(t.w+a))a++;
    if(a>=t.n)return false;
    if(t.w[a].cap&&!ec_time(t.w+a))return true;
    if(k->lexicon){LexSenses x={0};if(lexicon_narrow(k->lexicon,t.w[t.n-1].k,"person",&x)&&x.n)return true;}
    return false;
}
static bool ec_clean(const EcText*t){
    for(size_t i=0;i<t->n;i++)if(ec_risk(t->w+i)&&!(ec_eq(t->w+i,"may")&&t->w[i].cap&&(i&&ec_prep(t->w+i-1))))return false;
    return true;
}
static bool ec_ispron(EcSpan s){EcText t=ec_text(s);return t.n==1&&ec_pron(t.w);}
static bool ec_personpron(EcSpan s){EcText t=ec_text(s);return t.n==1&&EC_IS(t.w,"he","she","him","her");}
static bool ec_motion(const char*p){
    static const char*const verbs[]={"go","come","travel","leave","arrive","return","move","visit","fly","drive","walk","run","ride","sail","head","reach","enter","depart","escape","journey","cross","carry","take","bring","send","transfer","live","reside","stay","locate","settle",NULL};
    for(size_t i=0;verbs[i];i++)if(!strcmp(p,verbs[i]))return true;
    return false;
}
static bool ec_parse(const Knowledge*k,EcSpan clause,const EcEvent*prior,EcEvent*e){
    *e=(EcEvent){0};EcText t=ec_text(clause);if(t.n<2||t.n==EC_W||!ec_clean(&t))return false;
    const EcWord*w=t.w;size_t a=0;
    while(a<t.n&&(ec_marker(w+a)||EC_IS(w+a,"after","before","and","but")))a++;
    if(a>=t.n-1)return false;
    size_t v=SIZE_MAX,subz=SIZE_MAX;
    for(size_t i=a+1;i<t.n&&i-a<12;i++){
        char l[80];
        if(ec_aux(w+i)){
            if(i+1<t.n&&EC_IS(w+i,"had","has","have")&&ec_verb(k,w+i+1,LX_PART,l)){v=i+1;subz=i;strcpy(e->lemma,l);break;}
            /* Do not treat an auxiliary head or passive patient as an
               active agent merely to produce a new coordinate. */
            return false;
        }
        if(ec_verb(k,w+i,LX_PAST|LX_THIRD,l)){v=i;subz=i;strcpy(e->lemma,l);break;}
    }
    if(v==SIZE_MAX)return false;
    e->actor=ec_part(&t,a,subz);
    if(!ec_nominal(e->actor))return false;
    if(ec_ispron(e->actor)){
        if(!prior||!ec_personpron(e->actor)||!prior->personal||
           ec_person(k,prior->theme))return false;
        e->actor=prior->actor;
    }
    e->personal=ec_person(k,e->actor);
    e->action=ec_part(&t,v,t.n);e->clause=ec_part(&t,a,t.n);e->proof=clause;
    size_t end=v+1;
    while(end<t.n&&!ec_prep(w+end)&&!ec_marker(w+end)&&!EC_IS(w+end,"and","but","because","which","who","while"))end++;
    if(v+1<end&&ec_nominal(ec_part(&t,v+1,end)))e->theme=ec_part(&t,v+1,end);
    if(end<t.n&&EC_IS(w+end,"and","but","because","while","who","which"))return false;
    for(size_t i=end;i<t.n;i++){
        if(!ec_prep(w+i)||i+1>=t.n)continue;
        size_t z=i+1;while(z<t.n&&!ec_prep(w+z)&&!ec_marker(w+z)&&!EC_IS(w+z,"and","but","because","while"))z++;
        if(z<=i+1)continue;
        bool temporal=ec_time(w+i+1)||ec_year(w+i+1)||(isdigit((unsigned char)w[i+1].k[0])&&z>i+2&&ec_time(w+i+2));
        if(temporal&&EC_IS(w+i,"in","on","at","during")){
            if(!ec_empty(e->when))return false;
            e->when=ec_part(&t,i+1,z);
            int yr=0;for(size_t j=i+1;j<z;j++)if(ec_year(w+j))yr=ec_year(w+j);
            if(yr)e->date=yr;
        }else if(ec_eq(w+i,"from")&&ec_motion(e->lemma)&&ec_nominal(ec_part(&t,i+1,z))){
            if(!ec_empty(e->from))return false;
            e->from=ec_part(&t,i+1,z);
        }else if((EC_IS(w+i,"in","at","on","inside","outside","near")||
            (EC_IS(w+i,"to","into")&&ec_motion(e->lemma)))&&ec_nominal(ec_part(&t,i+1,z))){
            if(!ec_empty(e->where))return false;
            e->where=ec_part(&t,i+1,z);
        }
        i=z-1;
    }
    return true;
}
static bool ec_sentence(const char**p,EcSpan*s){
    const char*a=*p;while(*a&&isspace((unsigned char)*a))a++;
    if(!*a)return false;
    const char*z=a;while(*z){if(*z=='!'||*z=='?'||*z=='\n'||*z==';')break;if(*z=='.'&&!(z>a&&isdigit((unsigned char)z[-1])&&isdigit((unsigned char)z[1])))break;z++;}
    *p=*z?z+1:z;*s=(EcSpan){a,z};return true;
}
static bool ec_identity(const EcEvent*a,const EcEvent*b){
    return !strcmp(a->lemma,b->lemma)&&ec_same(a->actor,b->actor)&&ec_same(a->theme,b->theme)&&ec_same(a->where,b->where)&&ec_same(a->from,b->from)&&ec_same(a->when,b->when);
}
static size_t ec_add(EcChain*g,EcEvent e){
    for(size_t i=0;i<g->n;i++)if(ec_identity(g->v+i,&e))return i;
    if(g->n==EC_N){g->bad=true;return SIZE_MAX;}g->v[g->n]=e;return g->n++;
}
static void ec_link(EcChain*g,size_t a,size_t b,EcSpan proof){
    if(a==SIZE_MAX||b==SIZE_MAX)return;
    if(a==b){g->bad=true;return;}
    if(ec_empty(g->edge[a][b]))g->edge[a][b]=proof;
}
static void ec_build(const Knowledge*k,const char*body,EcChain*g){
    const char*p=body;EcSpan s;size_t prior=SIZE_MAX,first[EC_N],last[EC_N],nf=0,nl=0;
    while(ec_sentence(&p,&s)&&!g->bad){
        if(ec_empty(s)||s.z-s.a>1800)continue;
        EcText t=ec_text(s);if(!t.n||t.n==EC_W||!ec_clean(&t)){prior=SIZE_MAX;continue;}
        bool quoted=false;for(const char*z=s.a;z<s.z;z++)if(*z=='"'||!strncmp(z,"“",3)||!strncmp(z,"”",3))quoted=true;
        if(quoted){prior=SIZE_MAX;continue;}
        EcEvent a={0},b={0};bool split=false;
        for(size_t i=0;i<t.n;i++)if(EC_IS(t.w+i,"before","after")&&i+2<t.n){
            size_t mid=i;
            if(i==0){for(size_t j=2;j<t.n;j++)if(ec_gap(t.w+j-1,t.w+j,",")){mid=j;break;}}
            EcSpan left=i==0?ec_part(&t,1,mid):ec_part(&t,0,i),right=i==0?ec_part(&t,mid,t.n):ec_part(&t,i+1,t.n);
            if(ec_parse(k,left,prior==SIZE_MAX?NULL:g->v+prior,&a)&&ec_parse(k,right,&a,&b)){
                a.proof=b.proof=s;size_t x=ec_add(g,a),y=ec_add(g,b);
                bool direct=ec_eq(t.w+i,"before")!=(i==0);
                ec_link(g,direct?x:y,direct?y:x,s);prior=i==0?y:x;split=true;break;
            }
        }
        if(split)continue;
        if(!ec_parse(k,s,prior==SIZE_MAX?NULL:g->v+prior,&a)){prior=SIZE_MAX;continue;}
        size_t x=ec_add(g,a);if(x==SIZE_MAX)break;
        if(prior!=SIZE_MAX&&EC_IS(t.w,"then","next","afterwards","afterward","subsequently","later","finally"))
            ec_link(g,prior,x,ec_union(g->v[prior].proof,s));
        if(prior!=SIZE_MAX&&EC_IS(t.w,"earlier","previously"))
            ec_link(g,x,prior,ec_union(g->v[prior].proof,s));
        if(EC_IS(t.w,"first","initially")&&nf<EC_N)first[nf++]=x;
        if(EC_IS(t.w,"finally","last")&&nl<EC_N)last[nl++]=x;
        prior=x;
    }
    for(size_t i=0;i<g->n;i++)for(size_t j=0;j<g->n;j++)if(i!=j){
        EcEvent*a=g->v+i,*b=g->v+j;
        if(a->date&&b->date&&a->date<b->date)ec_link(g,i,j,ec_union(a->proof,b->proof));
    }
    for(size_t i=0;i<nf;i++)for(size_t j=0;j<g->n;j++)if(first[i]!=j&&ec_same(g->v[first[i]].actor,g->v[j].actor))
        ec_link(g,first[i],j,ec_union(g->v[first[i]].proof,g->v[j].proof));
    for(size_t i=0;i<nl;i++)for(size_t j=0;j<g->n;j++)if(last[i]!=j&&ec_same(g->v[last[i]].actor,g->v[j].actor))
        ec_link(g,j,last[i],ec_union(g->v[j].proof,g->v[last[i]].proof));
    for(size_t m=0;m<g->n;m++)for(size_t i=0;i<g->n;i++)for(size_t j=0;j<g->n;j++)if(!ec_empty(g->edge[i][m])&&!ec_empty(g->edge[m][j])){
        if(i==j){g->bad=true;return;}
        if(ec_empty(g->edge[i][j]))g->edge[i][j]=ec_union(g->edge[i][m],g->edge[m][j]);
    }
}
static bool ec_query_event(const Knowledge*k,const EcText*t,size_t a,size_t z,EcEvent*e,EcRole*role){
    *e=(EcEvent){0};if(a>=z)return false;const EcWord*w=t->w;size_t i=a;*role=EC_POLAR;
    if(EC_IS(w+i,"what","where","when","who")){
        *role=ec_eq(w+i,"where")?EC_WHERE:ec_eq(w+i,"when")?EC_WHEN:ec_eq(w+i,"who")?EC_WHO:EC_THEME;i++;
    }
    if(i>=z)return false;
    if(*role==EC_THEME&&EC_IS(w+i,"happened","occurred")&&i+1==z){*role=EC_ACTION;return true;}
    bool aux=EC_IS(w+i,"did","do","does");
    if(!aux&&*role==EC_WHO){
        if(!ec_verb(k,w+i,LX_PAST|LX_THIRD,e->lemma))return false;
        if(i+1<z)e->theme=ec_part(t,i+1,z);
        return ec_empty(e->theme)||ec_nominal(e->theme);
    }
    if(!aux)return false;
    size_t start=++i;if(start>=z)return false;
    size_t v=SIZE_MAX;
    for(;i<z;i++)if(i>start&&((ec_eq(w+i,"do")&&*role==EC_THEME)||ec_verb(k,w+i,LX_BASE,e->lemma))){v=i;break;}
    if(v==SIZE_MAX)return false;
    e->actor=ec_part(t,start,v);if(!ec_nominal(e->actor)||ec_ispron(e->actor))return false;
    e->personal=ec_person(k,e->actor);
    if(ec_eq(w+v,"do")&&*role==EC_THEME){*role=EC_ACTION;e->lemma[0]=0;}
    size_t end=v+1;while(end<z&&!ec_prep(w+end))end++;
    if(end>v+1){e->theme=ec_part(t,v+1,end);if(!ec_nominal(e->theme))return false;}
    for(size_t j=end;j<z;j++){
        if(!ec_prep(w+j))return false;
        if(j+1==z&&*role==EC_WHERE&&ec_eq(w+j,"from")){*role=EC_FROM;break;}
        if(j+1==z)return false;
        size_t q=j+1;while(q<z&&!ec_prep(w+q))q++;
        EcSpan s=ec_part(t,j+1,q);
        if(ec_time(w+j+1)||ec_year(w+j+1)){if(!ec_empty(e->when))return false;e->when=s;}
        else if(ec_eq(w+j,"from")&&ec_nominal(s)){if(!ec_empty(e->from))return false;e->from=s;}
        else if(EC_IS(w+j,"in","at","on","to","into","near")&&ec_nominal(s)){if(!ec_empty(e->where))return false;e->where=s;}
        else return false;
        j=q-1;
    }
    return true;
}
static bool ec_prior(const Knowledge*k,const ReadIndex*index,EcEvent*e){
    if(!index||!index->recent_question)return false;
    const char*value=index->recent_answer;
    if(!value||!*value){
        for(size_t i=index->accepted.n;i>0;i--){
            const ResultItem*r=index->accepted.items+i-1;
            if(r->kind==RESULT_SOURCE_ANSWER&&r->supplied&&r->document&&r->subject&&r->value&&chat_equal(r->subject,index->recent_question)){
                if(value&&!chat_equal(value,r->value))return false;
                value=r->value;
            }
        }
    }
    if(!value||! *value||chat_equal(value,"No")||chat_equal(value,"反証"))return false;
    EcText t=ec_text((EcSpan){index->recent_question,index->recent_question+strlen(index->recent_question)});EcRole role;
    if(!ec_query_event(k,&t,0,t.n,e,&role)||!e->lemma[0])return false;
    EcSpan answer={value,value+strlen(value)};
    if(role==EC_THEME&&ec_empty(e->theme)&&ec_nominal(answer))e->theme=answer;
    else if(role==EC_WHERE&&ec_empty(e->where))e->where=answer;
    else if(role==EC_FROM&&ec_empty(e->from))e->from=answer;
    else if(role==EC_WHEN&&ec_empty(e->when))e->when=answer;
    else if(role==EC_WHO&&ec_empty(e->actor)&&ec_nominal(answer))e->actor=answer;
    else if(role!=EC_POLAR||(!chat_equal(value,"Yes")&&!chat_equal(value,"一致")))return false;
    return true;
}
static bool ec_query(const Knowledge*k,const ReadIndex*index,const char*q,EcQuery*out){
    *out=(EcQuery){0};EcText t=ec_text((EcSpan){q,q+strlen(q)});if(t.n<2||t.n==EC_W||!ec_clean(&t))return false;
    size_t mark=SIZE_MAX,cut=t.n;
    for(size_t i=1;i<t.n;i++)if(EC_IS(t.w+i,"after","before","afterwards","afterward","next","first","last","finally","earlier")){
        mark=i;cut=i;break;
    }
    if(mark==SIZE_MAX)return false;
    const EcWord*w=t.w+mark;
    out->order=EC_IS(w,"before","earlier")?EC_BEFORE:EC_IS(w,"first")?EC_FIRST:EC_IS(w,"last","finally")?EC_LAST:EC_AFTER;
    if(cut&&ec_eq(t.w+cut-1,"immediately")){cut--;out->closest=true;}
    if(ec_eq(w,"next")||ec_eq(w,"afterwards")||ec_eq(w,"afterward"))out->closest=true;
    if(!ec_query_event(k,&t,0,cut,&out->select,&out->role))return false;
    if(out->role==EC_ACTION)out->closest=true;
    if(out->order==EC_FIRST||out->order==EC_LAST){
        if(mark+1!=t.n||ec_empty(out->select.actor))return false;
        out->valid=true;return true;
    }
    if(mark+1<t.n){
        EcSpan a=ec_part(&t,mark+1,t.n);
        if(!ec_parse(k,a,ec_empty(out->select.actor)?NULL:&out->select,&out->anchor))return false;
    }else{
        if(!ec_prior(k,index,&out->anchor))return false;
        out->context=true;
    }
    out->valid=true;return true;
}
static bool ec_match(const EcEvent*p,const EcEvent*e){
    return (!p->lemma[0]||!strcmp(p->lemma,e->lemma))&&
        (ec_empty(p->actor)||ec_same(p->actor,e->actor))&&
        (ec_empty(p->theme)||ec_same(p->theme,e->theme))&&
        (ec_empty(p->where)||ec_same(p->where,e->where))&&
        (ec_empty(p->from)||ec_same(p->from,e->from))&&
        (ec_empty(p->when)||ec_same(p->when,e->when));
}
static EcSpan ec_answer(EcRole r,const EcEvent*e){
    switch(r){case EC_ACTION:return e->action;case EC_THEME:return e->theme;case EC_WHERE:return e->where;case EC_FROM:return e->from;case EC_WHEN:return e->when;case EC_WHO:return e->actor;default:return(EcSpan){0};}
}
static bool ec_emit(Evidence*out,EcSpan answer,EcSpan proof,int polarity,bool*polar){
    if(ec_empty(proof)||proof.z-proof.a>12000)return true;
    if(!polarity&&(ec_empty(answer)||answer.z-answer.a>1200))return true;
    char *a=polarity?NULL:chat_slice(answer.a,(size_t)(answer.z-answer.a));
    char *p=chat_slice(proof.a,(size_t)(proof.z-proof.a));
    if(!p||(!polarity&&!a)){free(a);free(p);return false;}
    bool ok=evidence_add(out,polarity?(polarity>0?"一致":"反証"):a,"提示資料（事象連鎖・役割座標）",p,"reading-event-chain-v1");
    if(ok&&polarity)*polar=true;
    free(a);free(p);return ok;
}
bool reading_event_chain(const Knowledge*k,const char*body,const ReadIndex*index,const char*q,Evidence*out,bool*polar){
    if(!k||!body||!q||!out||!polar||out->n||strlen(body)>CHAT_DOCUMENT_MAX)return true;
    *polar=false;EcQuery query={0};if(!ec_query(k,index,q,&query))return true;
    EcChain*g=calloc(1,sizeof*g);if(!g)return false;ec_build(k,body,g);
    if(g->bad){free(g);return true;}
    size_t anchor=SIZE_MAX,anchors=0;bool choices[EC_N]={0};EcSpan proof[EC_N]={0};
    bool ordinal=query.order==EC_FIRST||query.order==EC_LAST;
    if(!ordinal){
        for(size_t i=0;i<g->n;i++)if(ec_match(&query.anchor,g->v+i)){anchor=i;anchors++;}
        if(anchors!=1){free(g);return true;}
    }
    int answer_polar=0;EcSpan polarity_proof={0};
    for(size_t i=0;i<g->n;i++)if(ec_match(&query.select,g->v+i)){
        if(!ordinal&&i==anchor)continue;
        if(ordinal){
            bool extreme=true,comparable=false;EcSpan p=g->v[i].proof;
            for(size_t j=0;j<g->n;j++)if(j!=i&&ec_match(&query.select,g->v+j)){
                EcSpan e=query.order==EC_FIRST?g->edge[i][j]:g->edge[j][i];
                if(ec_empty(e)){extreme=false;break;}comparable=true;p=ec_union(p,e);
            }
            if(extreme&&comparable){choices[i]=true;proof[i]=p;}
        }else{
            EcSpan e=query.order==EC_AFTER?g->edge[anchor][i]:g->edge[i][anchor];
            EcSpan other=query.order==EC_AFTER?g->edge[i][anchor]:g->edge[anchor][i];
            if(query.role==EC_POLAR){
                int p=!ec_empty(e)?1:!ec_empty(other)?-1:0;
                if(!p||(answer_polar&&answer_polar!=p)){free(g);return true;}
                answer_polar=p;polarity_proof=ec_union(polarity_proof,p>0?e:other);
            }else if(!ec_empty(e)){choices[i]=true;proof[i]=e;}
        }
    }
    if(query.role==EC_POLAR){bool ok=ec_emit(out,(EcSpan){0},polarity_proof,answer_polar,polar);free(g);return ok;}
    if(query.closest&&!ordinal){
        bool remove[EC_N]={0};
        for(size_t i=0;i<g->n;i++)if(choices[i])for(size_t j=0;j<g->n;j++)if(i!=j&&choices[j]){
            EcSpan s=query.order==EC_AFTER?g->edge[j][i]:g->edge[i][j];
            if(!ec_empty(s))remove[i]=true;
        }
        for(size_t i=0;i<g->n;i++)if(remove[i])choices[i]=false;
    }
    EcSpan selected={0},p={0};
    for(size_t i=0;i<g->n;i++)if(choices[i]){
        EcSpan a=ec_answer(query.role,g->v+i);if(ec_empty(a)){free(g);return true;}
        if(!ec_empty(selected)&&!ec_same(selected,a)){free(g);return true;}
        selected=a;p=ec_union(p,ec_union(proof[i],g->v[i].proof));
    }
    bool ok=ec_emit(out,selected,p,0,polar);free(g);return ok;
}
