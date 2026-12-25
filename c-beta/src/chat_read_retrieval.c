/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 資料の字句観測から、質問が要求する意味座標の候補を抽出する。
 * 候補と原文根拠だけを返却。採用・状態更新は既存判断境界の責務。
 * 固有名詞、数量、時、場所、理由、行為、属性は同じ資料索引を使う。 */
#define RR_LEN 64u
#define RR_QMAX 96u
#define RR_LIMIT 65536u
typedef struct {
    const char *a,*z;
    char key[RR_LEN],stem[RR_LEN];
    bool cap,num;
} RRWord;
typedef struct {size_t a,z;} RRSpan;
typedef struct {RRWord *w;size_t n,cap;RRSpan *s;size_t ns,sc;} RRDoc;
typedef enum {RR_NONE,RR_WHO,RR_WHERE,RR_WHEN,RR_COUNT,RR_WHY,RR_HOW,RR_WHAT,RR_POLAR} RRKind;
typedef struct {
    RRWord w[RR_QMAX],context[RR_QMAX];
    size_t n,nc,terms[RR_QMAX],nt;
    int weight[RR_QMAX];
    RRKind kind;
    bool age,name,property,do_action,subject,person,negative,from,to,duration,pron,present,pastperfect,progressive,color,speech;
    size_t verb;
} RRQuery;
typedef struct {RRSpan span,source;int score;bool valid;} RRCandidate;
typedef struct {RRCandidate best,second;} RRBest;
static bool rr_eq(const char *a,const char *b){return strcmp(a,b)==0;}
static bool rr_same_lemma(const char *a,const char *b){
    size_t n=strlen(a),m=strlen(b);
    return rr_eq(a,b)||(n>=3&&m>=3&&((n==m+1&&a[n-1]=='e'&&!strncmp(a,b,m))||(m==n+1&&b[m-1]=='e'&&!strncmp(a,b,n))));
}
static bool rr_has(const char *w,const char *const *list){
    for(size_t i=0;list[i];i++)if(rr_eq(w,list[i]))return true;
    return false;
}
static bool rr_ends(const char *s,const char *suffix){
    size_t n=strlen(s),k=strlen(suffix);return n>=k&&!strcmp(s+n-k,suffix);
}
static void rr_stem(const char *key,char stem[RR_LEN]){
    static const char *const irregular[][2]={
        {"was","be"},{"were","be"},{"is","be"},{"am","be"},{"are","be"},{"been","be"},
        {"did","do"},{"does","do"},{"done","do"},{"went","go"},{"gone","go"},
        {"had","have"},{"has","have"},{"said","say"},{"told","tell"},{"saw","see"},{"seen","see"},
        {"got","get"},{"gotten","get"},{"gave","give"},{"given","give"},
        {"made","make"},{"took","take"},{"taken","take"},{"wrote","write"},{"written","write"},
        {"came","come"},{"became","become"},{"knew","know"},{"known","know"},{"thought","think"},
        {"bought","buy"},{"brought","bring"},{"found","find"},{"felt","feel"},{"left","leave"},
        {"ran","run"},{"wore","wear"},{"worn","wear"},{"ate","eat"},{"eaten","eat"},{"drank","drink"},{"drunk","drink"},
        {"slept","sleep"},{"stood","stand"},{"sat","sit"},{"met","meet"},{"lost","lose"},
        {"won","win"},{"held","hold"},{"heard","hear"},{"read","read"},{"paid","pay"},
        {"sent","send"},{"spent","spend"},{"built","build"},{"kept","keep"},{"fell","fall"},
        {"rose","rise"},{"drove","drive"},{"driven","drive"},{"sang","sing"},{"sung","sing"},
        {"flew","fly"},{"flown","fly"},{"swam","swim"},{"caught","catch"},{"taught","teach"},
        {"children","child"},{"men","man"},{"women","woman"},{"people","person"},{"mice","mouse"},
        {"feet","foot"},{"teeth","tooth"},{"doesn't","do"},{"didn't","do"},{"wasn't","be"},
        {"weren't","be"},{"isn't","be"},{"aren't","be"},{"hasn't","have"},{"hadn't","have"}
    };
    strcpy(stem,key);
    for(size_t i=0;i<sizeof irregular/sizeof *irregular;i++)
        if(rr_eq(key,irregular[i][0])){strcpy(stem,irregular[i][1]);return;}
    size_t n=strlen(stem);
    if(n>3&&rr_ends(stem,"'s")){stem[n-2]=0;n-=2;}
    if(n>4&&rr_ends(stem,"ies")){stem[n-3]='y';stem[n-2]=0;return;}
    if(n>5&&rr_ends(stem,"ing")){stem[n-3]=0;n-=3;}
    else if(n>4&&rr_ends(stem,"ed")){stem[n-2]=0;n-=2;if(n>2&&stem[n-1]=='i')stem[n-1]='y';}
    else if(n>4&&rr_ends(stem,"es")&&(rr_ends(stem,"sses")||rr_ends(stem,"shes")||rr_ends(stem,"ches")||rr_ends(stem,"xes")||rr_ends(stem,"zes"))){stem[n-2]=0;return;}
    else if(n>3&&rr_ends(stem,"s")&&!rr_ends(stem,"ss")&&!rr_ends(stem,"us")&&!rr_ends(stem,"is")){stem[n-1]=0;return;}
    else return;
    if(n>3&&stem[n-1]==stem[n-2]&&strchr("bdgmnprt",stem[n-1]))stem[n-1]=0;
}
static bool rr_aux(const char *s){
    static const char *const v[]={"am","is","are","was","were","be","been","being","do","does","did","done","have","has","had","will","would","shall","should","can","could","may","might","must","ought","isn't","aren't","wasn't","weren't","don't","doesn't","didn't","won't","wouldn't","can't","couldn't","hasn't","haven't","hadn't",NULL};
    return rr_has(s,v);
}
static bool rr_pron(const char *s){
    static const char *const v[]={"i","me","my","mine","you","your","yours","he","him","his","she","her","hers","it","its","they","them","their","theirs","we","us","our","ours","himself","herself","itself","themselves","this","that","these","those",NULL};
    return rr_has(s,v);
}
static bool rr_prep(const char *s){
    static const char *const v[]={"in","on","at","to","from","of","for","by","with","without","under","over","near","beside","behind","between","before","after","around","across","along","through","into","onto","toward","towards","among","inside","outside","above","below","about","until","during","against","upon","since","off","out","within","throughout","past",NULL};
    return rr_has(s,v);
}
static bool rr_det(const char *s){
    static const char *const v[]={"a","an","the","this","that","those","these","each","every","some","any","all","both","another","other","such","several","many","much","few","little","no","more","most","one",NULL};
    return rr_has(s,v);
}
static bool rr_conj(const char *s){
    static const char *const v[]={"and","or","but","yet","nor","so","because","although","though","while","whereas","if","unless","when","where","whether","which","who","whom","whose","that",NULL};
    return rr_has(s,v);
}
static bool rr_stop(const char *s){
    static const char *const v[]={"what","which","who","whom","whose","where","when","why","how","many","much","long","old","there","here","then","also","very","just","only","even","still","too","again","really","not","never","as","than","up","down","well","yes","no","please","tell","me","according","passage","text","paragraph","story","question","answer","say","said",NULL};
    return rr_has(s,v)||rr_aux(s)||rr_pron(s)||rr_prep(s)||rr_det(s)||rr_conj(s);
}
static bool rr_neg(const char *s){return rr_eq(s,"not")||rr_eq(s,"never")||rr_eq(s,"no")||rr_ends(s,"n't");}
static bool rr_time_word(const char *s){
    static const char *const v[]={
        "monday","tuesday","wednesday","thursday","friday","saturday","sunday",
        "january","february","march","april","may","june","july","august","september","october","november","december",
        "spring","summer","autumn","fall","winter","morning","afternoon","evening","night","midnight","noon","dawn","dusk",
        "today","tomorrow","yesterday","week","month","year","day","hour","minute","second","century","decade","a.m","p.m","am","pm",NULL};
    return rr_has(s,v);
}
static bool rr_month(const char *s){
    static const char *const v[]={"january","february","march","april","may","june","july","august","september","october","november","december",NULL};
    return rr_has(s,v);
}
static bool rr_unit(const char *s){
    static const char *const v[]={"year","month","week","day","hour","minute","second","century","decade","kilometer","meter","mile","inch","foot","pound","ounce","dollar","euro","cent","percent","age",NULL};
    return rr_has(s,v);
}
static bool rr_number(const RRWord *w){
    static const char *const v[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty","thirty","forty","fifty","sixty","seventy","eighty","ninety","hundred","thousand","million","billion","dozen","half","quarter","first","second","third","fourth","fifth",NULL};
    return w->num||rr_has(w->key,v);
}
static bool rr_title(const char *s){
    static const char *const v[]={"mr","mrs","ms","miss","dr","prof","professor","sir","lord","lady","saint","st","king","queen","prince","princess","captain","president","general","doctor","reverend",NULL};
    return rr_has(s,v);
}
static bool rr_wordchar(unsigned char c){return isalnum(c)||c>=128;}
static bool rr_next(const char **p,RRWord *w){
    const char *s=*p;while(*s&&!rr_wordchar((unsigned char)*s))s++;
    if(!*s){*p=s;return false;}
    w->a=s;w->cap=isupper((unsigned char)*s)!=0;w->num=isdigit((unsigned char)*s)!=0;
    size_t n=0; while(*s){
        unsigned char c=(unsigned char)*s;
        if(!rr_wordchar(c)&&!((c=='\''||c=='-')&&rr_wordchar((unsigned char)s[1]))&&!(w->num&&(c=='.'||c==','||c==':'||c=='/')&&isdigit((unsigned char)s[1])))break;
        if(n+1<RR_LEN){w->key[n++]=(char)tolower(c);}s++;
    }
    w->key[n]=0;w->z=s;*p=s;rr_stem(w->key,w->stem);return true;
}
static bool rr_gap(const RRWord *a,const RRWord *b,const char *marks){
    for(const char *p=a->z;p<b->a;p++)if(strchr(marks,*p))return true;
    return false;
}
static bool rr_sentence_end(const RRWord *a,const RRWord *b){
    if(rr_gap(a,b,"!?;\n\r"))return true;
    return rr_gap(a,b,".")&&!rr_title(a->key)&&strlen(a->key)>1&&!(b->cap&&rr_month(a->key));
}
static bool rr_match(const RRWord *a,const RRWord *b){
    if(rr_eq(a->key,b->key)||rr_eq(a->stem,b->stem))return true;
    size_t n=strlen(a->stem),m=strlen(b->stem);
    return n>=3&&m>=3&&((n==m+1&&a->stem[n-1]=='e'&&!strncmp(a->stem,b->stem,m))||(m==n+1&&b->stem[m-1]=='e'&&!strncmp(a->stem,b->stem,n)));
}
static bool rr_verb(const Knowledge *k,const RRWord *w){
    if(rr_aux(w->key))return true;
    if(rr_stop(w->key)||w->num)return false;
    if(rr_ends(w->key,"ed")||rr_ends(w->key,"ing")||(!rr_eq(w->key,w->stem)&&!rr_ends(w->key,"s")))return true;
    return k&&k->lexicon&&lexical_verb_known(k,w->key,LX_BASE|LX_THIRD|LX_PAST|LX_PART|LX_ING);
}
static bool rr_doc_span(RRDoc *d,size_t a,size_t z){
    if(z<=a)return true;
    if(d->ns==d->sc){size_t n=d->sc?d->sc*2:32;RRSpan *p=realloc(d->s,n*sizeof(*p));if(!p)return false;d->s=p;d->sc=n;}
    d->s[d->ns++]=(RRSpan){a,z};return true;
}
static bool rr_doc_build(const char *body,RRDoc *d){
    const char *p=body;RRWord w={0};size_t a=0;
    while(d->n<RR_LIMIT&&rr_next(&p,&w)){
        if(d->n==d->cap){size_t n=d->cap?d->cap*2:256;RRWord *v=realloc(d->w,n*sizeof(*v));if(!v)return false;d->w=v;d->cap=n;}
        if(d->n&&(rr_sentence_end(&d->w[d->n-1],&w)||d->n-a>=110)){if(!rr_doc_span(d,a,d->n))return false;a=d->n;}
        d->w[d->n++]=w;
    }
    return rr_doc_span(d,a,d->n);
}
static size_t rr_tokenize(const char *text,RRWord *w,size_t cap){
    size_t n=0;if(!text)return n;while(n<cap&&rr_next(&text,&w[n]))n++;return n;
}
static bool rr_query(const Knowledge *k,const char *question,const char *prior,const char *answer,RRQuery *q){
    q->n=rr_tokenize(question,q->w,RR_QMAX);if(!q->n)return false;
    size_t a=0;if(rr_eq(q->w[0].key,"and"))a++;
    if(a>=q->n)return false;
    const char *key=q->w[a].key;
    if(rr_eq(key,"who")||rr_eq(key,"whom")||rr_eq(key,"whose"))q->kind=RR_WHO;
    else if(rr_eq(key,"where"))q->kind=RR_WHERE;
    else if(rr_eq(key,"when"))q->kind=RR_WHEN;
    else if(rr_eq(key,"why"))q->kind=RR_WHY;
    else if(rr_eq(key,"how")){
        q->kind=RR_HOW;
        if(a+1<q->n){
            const char *next=q->w[a+1].key;
            q->age=rr_eq(next,"old");q->duration=rr_eq(next,"long");
            if(q->age||q->duration||rr_eq(next,"many")||rr_eq(next,"much")||rr_eq(next,"far"))q->kind=RR_COUNT;
        }
    }else if(rr_eq(key,"what")||rr_eq(key,"which"))q->kind=RR_WHAT;
    else if(rr_aux(key))q->kind=RR_POLAR;
    else return false;
    if(q->kind==RR_WHAT&&a+1<q->n){
        static const char *const properties[]={"color","colour","shape","size","kind","type","sort","job","occupation","nationality","profession","title","language","name","called","named",NULL};
        const char *next=q->w[a+1].key;
        if(rr_eq(next,"year")||rr_eq(next,"date")||rr_eq(next,"time")||rr_eq(next,"day")||rr_eq(next,"month"))q->kind=RR_WHEN;
        else if(rr_eq(next,"number")||rr_eq(next,"age")){q->kind=RR_COUNT;q->age=rr_eq(next,"age");}
        else if(rr_eq(next,"person")||rr_eq(next,"man")||rr_eq(next,"woman")){q->kind=RR_WHO;q->person=true;}
        else if(rr_eq(next,"place")||rr_eq(next,"city")||rr_eq(next,"country")||rr_eq(next,"town"))q->kind=RR_WHERE;
        if(rr_has(next,properties)){q->property=true;q->name=rr_eq(next,"name")||rr_eq(next,"title");}
    }
    q->verb=SIZE_MAX;
    for(size_t i=a+1;i<q->n;i++){
        RRWord *w=q->w+i;
        if(rr_neg(w->key))q->negative=true;
        if(rr_eq(w->key,"is")||rr_eq(w->key,"are")||rr_eq(w->key,"does")||rr_eq(w->key,"do"))q->present=true;
        if(rr_eq(w->key,"had"))q->pastperfect=true;
        if(rr_ends(w->key,"ing")&&strlen(w->key)>4)q->progressive=true;
        if(rr_pron(w->key))q->pron=true;
        if(rr_eq(w->key,"from"))q->from=true;
        if(rr_eq(w->key,"to"))q->to=true;
        if(rr_eq(w->key,"name")||rr_eq(w->key,"called")||rr_eq(w->key,"named"))q->name=true;
        if(rr_eq(w->key,"color")||rr_eq(w->key,"colour"))q->color=true;
        if(rr_eq(w->stem,"say")||rr_eq(w->stem,"tell")||rr_eq(w->stem,"speak"))q->speech=true;
        static const char *const properties[]={"color","colour","shape","size","kind","type","sort","job","occupation","nationality","profession","title","language","name","called","named",NULL};
        if(q->kind==RR_WHAT&&rr_has(w->key,properties))q->property=true;
        if(!rr_stop(w->key)){
            bool duplicate=false;for(size_t j=0;j<q->nt;j++)if(rr_match(w,&q->w[q->terms[j]]))duplicate=true;
            if(!duplicate){q->terms[q->nt]=i;q->weight[q->nt++]=(w->cap||w->num)?5:3;}
        }
        if(q->verb==SIZE_MAX&&i>a+1&&!w->cap&&rr_verb(k,w)&&!rr_aux(w->key))q->verb=i;
    }
    if(q->kind==RR_POLAR){
        q->present=rr_eq(key,"is")||rr_eq(key,"are")||rr_eq(key,"does")||rr_eq(key,"do");
        q->pastperfect=rr_eq(key,"had");
    }
    if(q->kind==RR_WHO||q->kind==RR_WHAT){
        size_t first=a+1;while(first<q->n&&rr_det(q->w[first].key))first++;
        q->subject=first<q->n&&!rr_aux(q->w[first].key)&&rr_verb(k,&q->w[first]);
        /* 'Who went ...', 'What happened ...', or relative WH subject. */
        if(first<q->n&&!rr_aux(q->w[first].key)&&(rr_ends(q->w[first].key,"ed")||rr_ends(q->w[first].key,"s")||!rr_eq(q->w[first].key,q->w[first].stem)))q->subject=true;
        if(q->subject&&first<q->n)q->verb=first;
        if(q->n>2&&rr_eq(q->w[q->n-1].stem,"do"))q->do_action=true;
    }
    if(q->pron||q->nt<2){
        /* Context supplies only retrieval anchors, not new answer evidence.
           Prefer a bounded prior answer; add prior question if necessary. */
        q->nc=rr_tokenize(answer,q->context,RR_QMAX);
        if(q->nc>16)q->nc=0;
        if(!q->nc)q->nc=rr_tokenize(prior,q->context,RR_QMAX);
    }
    return q->nt>0||q->nc>0;
}
static int rr_term(const RRQuery *q,const RRWord *w){
    for(size_t j=0;j<q->nt;j++)if(rr_match(&q->w[q->terms[j]],w))return (int)j;
    return -1;
}
static bool rr_context(const RRQuery *q,const RRWord *w){
    for(size_t j=0;j<q->nc;j++)if(!rr_stop(q->context[j].key)&&rr_match(q->context+j,w))return true;
    return false;
}
static bool rr_modal(const RRWord *w){
    static const char *const v[]={"if","unless","might","perhaps","possibly","probably","whether","could","would","may",NULL};
    return rr_has(w->key,v);
}
static bool rr_name_word(const RRWord *w){
    return w->cap&&!rr_pron(w->key)&&!rr_det(w->key)&&!rr_stop(w->key)&&!w->num&&!rr_time_word(w->key);
}
static size_t rr_np_end(const Knowledge *k,const RRDoc *d,size_t a,size_t z,size_t cap){
    if(a>=z)return a;
    size_t i=a+1;
    for(;i<z&&i-a<cap;i++){
        const RRWord *w=d->w+i;
        if(rr_gap(d->w+i-1,w,",:;!?()[]\""))break;
        if(rr_conj(w->key)||rr_aux(w->key))break;
        if(rr_prep(w->key)&&!(rr_eq(w->key,"of")&&i+1<z&&i+1-a<cap))break;
        if(w->cap||rr_number(w)||rr_det(w->key)||rr_pron(w->key))continue;
        if(rr_ends(w->key,"ed")||rr_ends(w->key,"ing")||rr_ends(w->key,"ly"))break;
        if(i>a+1&&rr_verb(k,w)&&i+1<z&&(rr_det(d->w[i+1].key)||rr_pron(d->w[i+1].key)))break;
    }
    return i;
}
static size_t rr_clause_end(const RRDoc *d,size_t a,size_t z,size_t cap){
    size_t i=a+1;for(;i<z&&i-a<cap;i++){
        if(rr_gap(d->w+i-1,d->w+i,",:;!?()[]\""))break;
        if(rr_eq(d->w[i].key,"but")||rr_eq(d->w[i].key,"although")||rr_eq(d->w[i].key,"whereas"))break;
    }
    return i;
}
static size_t rr_name_end(const RRDoc *d,size_t a,size_t z){
    size_t i=a+1;while(i<z&&i-a<6&&!rr_gap(d->w+i-1,d->w+i,",:;!?()[]\"")&&rr_name_word(d->w+i))i++;
    return i;
}
static bool rr_same_span(const RRDoc *d,RRSpan a,RRSpan b){
    if(a.z-a.a!=b.z-b.a)return false;
    for(size_t i=0;i<a.z-a.a;i++)if(!rr_eq(d->w[a.a+i].key,d->w[b.a+i].key))return false;
    return true;
}
static void rr_rank(RRBest *best,const RRDoc *d,RRCandidate x){
    if(!x.valid)return;
    if(best->best.valid&&rr_same_span(d,x.span,best->best.span)){
        if(x.score>best->best.score)best->best=x;
        return;
    }
    if(!best->best.valid||x.score>best->best.score){
        best->second=best->best;best->best=x;
    }else if(!best->second.valid||x.score>best->second.score)best->second=x;
}
typedef struct {int base,weight;size_t hits,first,last;bool context,negative,modal,question,past,pastperfect,progressive,reported,alternative,pronmatch,all_required;} RRRelevance;
static RRRelevance rr_rel(const RRDoc *d,const RRQuery *q,RRSpan s){
    RRRelevance r={0};bool seen[RR_QMAX]={0};r.first=SIZE_MAX;r.all_required=true;
    for(size_t i=s.a;i<s.z;i++){
        const RRWord *w=d->w+i;int term=rr_term(q,w);
        if(term>=0){if(!seen[term]){seen[term]=true;r.hits++;r.weight+=q->weight[term];}if(r.first==SIZE_MAX)r.first=i;r.last=i;}
        if(rr_context(q,w))r.context=true;
        if(rr_neg(w->key))r.negative=true;
        if(rr_modal(w))r.modal=true;
        if(rr_eq(w->key,"was")||rr_eq(w->key,"were")||rr_eq(w->key,"did")||rr_eq(w->key,"had"))r.past=true;
        if(rr_eq(w->key,"had"))r.pastperfect=true;
        if(rr_ends(w->key,"ing")&&strlen(w->key)>4)r.progressive=true;
        static const char *const qualified_verbs[]={"say","tell","think","believe","claim","report","hope","wish","want","plan","intend","try","attempt","promise","vote","suggest","suppose","pretend",NULL};
        for(size_t j=0;qualified_verbs[j];j++)if(rr_same_lemma(w->stem,qualified_verbs[j]))r.reported=true;
        if(rr_eq(w->key,"or"))r.alternative=true;
        for(size_t j=0;j<q->n;j++)if(rr_pron(q->w[j].key)&&rr_eq(q->w[j].key,w->key))r.pronmatch=true;

    }
    const char *end=d->w[s.z-1].z;
    while(*end&&isspace((unsigned char)*end)&&*end!='\n'&&*end!='\r')end++;
    if(*end=='?')r.question=true;
    for(size_t j=0;j<q->nt;j++)if(!seen[j]){
        const char *key=q->w[q->terms[j]].key;
        static const char *const properties[]={"color","colour","shape","size","kind","type","sort","job","occupation","nationality","profession","title","language","name","called","named","age",NULL};
        if(!rr_has(key,properties))r.all_required=false;
    }
    if(q->nt)r.base=(int)(r.hits*25/q->nt)+r.weight*3;
    if(r.context)r.base+=q->pron?7:3;
    if(r.modal)r.base-=5;
    return r;
}
static bool rr_relevant(const RRQuery *q,RRRelevance r){
    if(r.question||r.modal||r.alternative)return false;
    if(q->pron&&!r.pronmatch&&!r.context)return false;
    if(q->present&&r.past)return false;
    if(q->pastperfect&&!r.pastperfect)return false;
    if(q->progressive&&!r.progressive)return false;
    if(!r.all_required)return false;
    if(!r.hits)return q->nt==0&&r.context;
    if(q->nt==1)return true;
    if(r.hits>=2&&r.hits*3>=q->nt*2)return true;
    if(r.hits>=2&&r.context)return true;
    if(r.hits==1&&(r.context||q->property||q->age||q->kind==RR_COUNT)&&q->nt<=3)return true;
    return false;
}
static bool rr_passive_at(const RRDoc *d,RRSpan s,size_t v){
    if(v<=s.a)return false;
    return rr_eq(d->w[v-1].stem,"be")||
        (v>s.a+1&&rr_eq(d->w[v-2].stem,"be")&&rr_ends(d->w[v-1].key,"ly"));
}
static bool rr_clause_same(const RRDoc *d,size_t a,size_t z){
    for(size_t i=a+1;i<=z;i++){
        if(rr_gap(d->w+i-1,d->w+i,",:;!?"))return false;
        if(rr_conj(d->w[i].key))return false;
    }
    return true;
}
static bool rr_actor_candidate(const RRDoc *d,const RRQuery *q,RRSpan s,size_t a,size_t z){
    if(q->kind!=RR_WHO||!q->subject||q->verb==SIZE_MAX)return true;
    for(size_t v=s.a;v<s.z;v++){
        if(!rr_match(d->w+v,q->w+q->verb))continue;
        if(rr_passive_at(d,s,v)){
            if(a>v+1&&rr_eq(d->w[a-1].key,"by")&&rr_clause_same(d,v,a))return true;
        }else if(z<=v&&rr_clause_same(d,z-1,v))return true;
    }
    return false;
}
static bool rr_role_supported(const RRDoc *d,const RRQuery *q,RRSpan s){
    if(q->subject||q->verb==SIZE_MAX||q->property||q->kind==RR_COUNT||q->kind==RR_POLAR||q->kind==RR_WHY||q->kind==RR_HOW)return true;
    bool has_actor=false;
    for(size_t j=1;j<q->verb;j++)if(q->w[j].cap&&!rr_stop(q->w[j].key))has_actor=true;
    if(!has_actor)return true;
    for(size_t v=s.a;v<s.z;v++){
        if(!rr_match(d->w+v,q->w+q->verb))continue;
        bool all=true;
        for(size_t j=1;j<q->verb;j++)if(q->w[j].cap&&!rr_stop(q->w[j].key)){
            bool found=false;
            for(size_t i=s.a;i<v;i++)if(rr_match(d->w+i,q->w+j)&&rr_clause_same(d,i,v)){
                if(i>s.a&&(rr_eq(d->w[i-1].key,"by")||rr_eq(d->w[i-1].key,"of")||rr_eq(d->w[i-1].key,"to")||rr_eq(d->w[i-1].key,"from")||rr_eq(d->w[i-1].key,"with")))continue;
                found=true;
            }
            if(rr_passive_at(d,s,v)){
                for(size_t i=v+2;i<s.z;i++)if(rr_match(d->w+i,q->w+j)&&rr_eq(d->w[i-1].key,"by")&&rr_clause_same(d,v,i))found=true;
            }
            if(!found)all=false;
        }
        if(all)return true;
    }
    return false;
}
static void rr_candidate(const RRDoc *d,const RRQuery *q,RRSpan src,RRRelevance rel,
                         size_t a,size_t z,int quality,RRBest *best){
    if(a>=z||a<src.a||z>src.z||!rr_actor_candidate(d,q,src,a,z))return;
    while(a+1<z&&rr_det(d->w[a].key)&&!rr_number(d->w+a))a++;
    while(z>a+1&&(rr_det(d->w[z-1].key)||rr_prep(d->w[z-1].key)||rr_conj(d->w[z-1].key)))z--;
    if(a>=z||d->w[z-1].z-d->w[a].a>240)return;
    size_t overlap=0,good=0,dist=SIZE_MAX;
    for(size_t i=a;i<z;i++){
        int t=rr_term(q,d->w+i);if(t>=0)overlap++;
        if(!rr_stop(d->w[i].key)||rr_number(d->w+i))good++;
    }
    if(!good||overlap==good)return;
    for(size_t i=src.a;i<src.z;i++)if(rr_term(q,d->w+i)>=0){
        size_t delta=i<a?a-i:i>=z?i-z+1:0;if(delta<dist)dist=delta;
    }
    if(dist==SIZE_MAX)dist=5;
    int score=rel.base+quality-(int)(overlap*7)-(int)(dist>12?12:dist);
    if(z-a>10)score-=(int)(z-a-10);
    if(rr_pron(d->w[a].key)&&z-a==1)score-=18;
    if(q->nt==1&&!q->w[q->terms[0]].cap&&!rel.context&&quality<11)score-=10;
    RRCandidate x={{a,z},src,score,score>=36};
    rr_rank(best,d,x);
}
static bool rr_color(const char *s){
    static const char *const v[]={"red","green","blue","black","white","yellow","orange","pink","purple","brown","gray","grey","violet","gold","golden","silver","beige","tan","crimson","scarlet","turquoise","navy","maroon",NULL};
    return rr_has(s,v);
}
static bool rr_location_prep(const char *s){
    static const char *const v[]={"in","on","at","from","to","near","by","inside","outside","under","over","between","behind","beside","into","onto","through","across","within","around","above","below","along","among",NULL};
    return rr_has(s,v);
}
static bool rr_countyear(const RRWord *w){
    if(!w->num)return false;
    size_t n=strlen(w->key);return n==4&&w->key[0]>='1'&&w->key[0]<='2'&&isdigit((unsigned char)w->key[1])&&isdigit((unsigned char)w->key[2])&&isdigit((unsigned char)w->key[3]);
}
static void rr_typed(const Knowledge *k,const RRDoc *d,const RRQuery *q,RRSpan s,RRRelevance r,RRBest *best){
    bool color=false;
    for(size_t i=0;i<q->n;i++)if(rr_eq(q->w[i].key,"color")||rr_eq(q->w[i].key,"colour"))color=true;
    for(size_t i=s.a;i<s.z;i++){
        const RRWord *w=d->w+i;size_t z=i+1;
        if(q->kind==RR_WHO||q->name){
            if(rr_name_word(w)||rr_title(w->key)){
                z=rr_name_end(d,i,s.z);
                if(i>s.a&&rr_name_word(d->w+i-1)&&!rr_gap(d->w+i-1,w,",:;!?()[]\""))continue;
                int quality=13;
                if(q->subject&&r.first!=SIZE_MAX&&z<=r.first)quality+=11;
                if(!q->subject&&r.last!=SIZE_MAX&&i>r.last)quality+=6;
                if(i==s.a&&z==i+1&&i+1<s.z&&!rr_verb(k,d->w+i+1)&&!rr_title(w->key))quality-=8;
                if(i>s.a&&(rr_eq(d->w[i-1].key,"by")||rr_eq(d->w[i-1].key,"named")||rr_eq(d->w[i-1].key,"called")))quality+=7;
                if(q->name&&i>s.a&&rr_aux(d->w[i-1].key))quality+=7;
                rr_candidate(d,q,s,r,i,z,quality,best);
            }
        }
        if(q->kind==RR_WHERE){
            if(rr_location_prep(w->key)&&(!q->from||rr_eq(w->key,"from"))&&(!q->to||rr_eq(w->key,"to")||rr_eq(w->key,"into")||rr_eq(w->key,"onto"))&&i+1<s.z&&!rr_verb(k,d->w+i+1)&&!rr_time_word(d->w[i+1].key)&&!rr_countyear(d->w+i+1)){
                size_t a=i+1;z=rr_np_end(k,d,a,s.z,7);
                int quality=15;
                if(q->from&&rr_eq(w->key,"from"))quality+=10;
                if(q->to&&rr_eq(w->key,"to"))quality+=6;
                if(rr_eq(w->key,"to")&&!q->to)quality-=3;
                if(rr_name_word(d->w+a))quality+=4;
                if(rr_prep(d->w[a].key)||rr_pron(d->w[a].key))quality-=12;
                rr_candidate(d,q,s,r,a,z,quality,best);
            }
            if(!q->from&&!q->to&&rr_name_word(w)&&i>s.a&&rr_eq(d->w[i-1].key,"of")){
                z=rr_name_end(d,i,s.z);rr_candidate(d,q,s,r,i,z,9,best);
            }
        }
        if(q->kind==RR_WHEN){
            if(rr_countyear(w)||rr_time_word(w->key)||((w->num&&strchr(w->key,':')))){
                size_t a=i;z=i+1;
                if(rr_month(w->key)&&z<s.z&&d->w[z].num){z++;if(z<s.z&&rr_countyear(d->w+z))z++;}
                else if(i>s.a&&rr_month(d->w[i-1].key))continue;
                else if(rr_countyear(w)&&i>s.a&&d->w[i-1].num&&i>s.a+1&&rr_month(d->w[i-2].key))continue;
                else if(z<s.z&&(rr_unit(d->w[z].stem)||rr_eq(d->w[z].key,"am")||rr_eq(d->w[z].key,"pm")))z++;
                if(!rr_countyear(w)&&!rr_month(w->key)&&i>s.a&&(rr_number(d->w+i-1)||rr_eq(d->w[i-1].key,"next")||rr_eq(d->w[i-1].key,"last")||rr_eq(d->w[i-1].key,"this")||rr_eq(d->w[i-1].key,"early")||rr_eq(d->w[i-1].key,"late")))a--;
                rr_candidate(d,q,s,r,a,z,18,best);
            }
        }
        if(q->kind==RR_COUNT&&rr_number(w)){
            z=i+1;while(z<s.z&&z-i<5&&!rr_gap(d->w+z-1,d->w+z,",:;!?")&&(rr_number(d->w+z)||(rr_eq(d->w[z].key,"and")&&z+1<s.z&&rr_number(d->w+z+1))))z++;
            if(i>s.a&&rr_number(d->w+i-1)&&!rr_gap(d->w+i-1,w,",:;!?"))continue;
            int quality=12;
            for(size_t j=z;j<s.z&&j<z+3;j++)if(rr_term(q,d->w+j)>=0){quality+=12;break;}
            if(rr_countyear(w)&&!q->age&&!q->duration)quality-=11;
            if(q->age||q->duration){
                bool qualified=false;
                if(z<s.z&&rr_unit(d->w[z].stem)&&rr_time_word(d->w[z].stem)){
                    if(q->age){
                        if(rr_eq(d->w[z].stem,"year")&&z+1<s.z&&rr_eq(d->w[z+1].key,"old"))qualified=true;
                    }else qualified=true;
                    z++;quality+=13;
                }
                if(q->age&&i>s.a&&(rr_eq(d->w[i-1].key,"age")||rr_eq(d->w[i-1].key,"aged")))qualified=true;
                if(!qualified)continue;
            }
            rr_candidate(d,q,s,r,i,z,quality,best);
        }
        if(q->kind==RR_WHY){
            bool causal=rr_eq(w->key,"because")||rr_eq(w->key,"since")||
                (rr_eq(w->key,"so")&&i+1<s.z&&rr_eq(d->w[i+1].key,"that"))||
                (rr_eq(w->key,"in")&&i+2<s.z&&rr_eq(d->w[i+1].key,"order")&&rr_eq(d->w[i+2].key,"to"));
            if(causal&&i+1<s.z){
                z=rr_clause_end(d,i,s.z,24);
                rr_candidate(d,q,s,r,i,z,rr_eq(w->key,"because")?25:17,best);
            }else if(rr_eq(w->key,"to")&&i+1<s.z&&rr_verb(k,d->w+i+1)&&i>s.a){
                z=rr_clause_end(d,i,s.z,16);rr_candidate(d,q,s,r,i,z,10,best);
            }else if(rr_eq(w->key,"so")&&i>s.a&&i<r.first){
                rr_candidate(d,q,s,r,s.a,i,17,best);
            }
        }
        if(q->kind==RR_HOW){
            static const char *const method[]={"by","with","through","using","via","without",NULL};
            if(rr_has(w->key,method)&&i+1<s.z){z=rr_clause_end(d,i,s.z,13);rr_candidate(d,q,s,r,i,z,15,best);}
            if(rr_ends(w->key,"ly")&&strlen(w->key)>4&&!rr_stop(w->key))rr_candidate(d,q,s,r,i,i+1,14,best);
        }
        if(q->kind==RR_WHAT&&color&&rr_color(w->key)){
            /* If a color adjective modifies a compound noun, retain the
               head rather than silently transferring color to its modifier. */
            bool compound=false;
            if(i+2<s.z&&rr_term(q,d->w+i+1)>=0&&rr_term(q,d->w+i+2)<0&&!rr_stop(d->w[i+2].key)){
                if(!rr_verb(k,d->w+i+2)||(i+3<s.z&&rr_aux(d->w[i+3].key)))compound=true;
            }
            if(!compound)rr_candidate(d,q,s,r,i,i+1,26,best);
        }
    }
}
static bool rr_candidate_start(const RRWord *w){
    return !rr_prep(w->key)&&!rr_conj(w->key)&&!rr_aux(w->key)&&!rr_neg(w->key);
}
static void rr_generic(const Knowledge *k,const RRDoc *d,const RRQuery *q,RRSpan s,RRRelevance r,RRBest *best){
    if(q->kind!=RR_WHAT&&q->kind!=RR_WHO&&q->kind!=RR_HOW)return;
    if(q->color||q->speech)return;
    for(size_t i=s.a;i<s.z;i++){
        const RRWord *w=d->w+i;
        int term=rr_term(q,w);
        bool vb=rr_verb(k,w);
        bool pivot=vb&&(term>=0||rr_aux(w->key));
        if(pivot&&i+1<s.z){
            size_t a=i+1;
            if(rr_neg(d->w[a].key))continue;
            if(rr_aux(d->w[a].key))continue;
            if(rr_candidate_start(d->w+a)){
                size_t z=rr_np_end(k,d,a,s.z,12);
                int quality=term>=0?17:7;
                if(term>=0&&q->verb!=SIZE_MAX&&rr_match(q->w+q->verb,w))quality+=5;
                if(q->subject)quality-=13;
                if(q->property&&rr_aux(w->key))quality+=10;
                if(q->kind==RR_WHO&&!rr_name_word(d->w+a))quality-=7;
                if(q->do_action)quality-=8;
                rr_candidate(d,q,s,r,a,z,quality,best);
            }
            if(q->subject&&term>=0&&i>s.a){
                size_t a=s.a;
                for(size_t j=i;j>s.a;j--)if(rr_gap(d->w+j-1,d->w+j,",:;!?()[]\"")||rr_conj(d->w[j-1].key)){a=j;break;}
                if(i-a<=8)rr_candidate(d,q,s,r,a,i,20,best);
            }
        }
        if(term>=0&&q->do_action&&i+1<s.z){
            size_t a=i+1;if(rr_aux(d->w[a].key)&&a+1<s.z)a++;
            if(rr_verb(k,d->w+a)){
                size_t z=rr_clause_end(d,a,s.z,20);
                rr_candidate(d,q,s,r,a,z,21,best);
            }
        }
        if(q->name&&(rr_eq(w->key,"named")||rr_eq(w->key,"called"))&&i+1<s.z&&rr_name_word(d->w+i+1)){
            size_t a=i+1,z=rr_name_word(d->w+a)?rr_name_end(d,a,s.z):rr_np_end(k,d,a,s.z,6);
            rr_candidate(d,q,s,r,a,z,23,best);
        }
        if(q->kind==RR_WHAT&&term>=0){
            /* Class/member and descriptive noun-phrase coordinate. */
            size_t a=i;
            while(a>s.a&&i-a<4&&!rr_gap(d->w+a-1,d->w+a,",:;!?()[]\"")&&!rr_stop(d->w[a-1].key)&&!rr_verb(k,d->w+a-1)&&rr_term(q,d->w+a-1)<0)a--;
            if(a<i&&rr_eq(q->w[q->terms[term]].key,q->w[1].key))rr_candidate(d,q,s,r,a,i,15,best);
            if(i+1<s.z&&rr_gap(w,d->w+i+1,":")&&!rr_stop(d->w[i+1].key))
                rr_candidate(d,q,s,r,i+1,rr_np_end(k,d,i+1,s.z,8),17,best);
        }
        if((q->kind==RR_WHAT||q->kind==RR_HOW)&&r.first==i&&i+1<s.z&&q->nt==1&&!q->subject){
            size_t a=i+1;if(rr_aux(d->w[a].key)&&a+1<s.z)a++;
            if(rr_verb(k,d->w+a))rr_candidate(d,q,s,r,a,rr_clause_end(d,a,s.z,14),q->kind==RR_HOW?10:8,best);
        }
    }
}
static bool rr_polar_query(const Knowledge *k,const RRDoc *d,const RRQuery *q,Evidence *out,bool *polar){
    if(q->nt<2)return true;
    bool match=false,negative=false;RRSpan proof={0};
    for(size_t j=0;j<d->ns;j++){
        RRSpan s=d->s[j];RRRelevance r=rr_rel(d,q,s);
        if(r.hits!=q->nt||!rr_relevant(q,r)||r.reported||r.last-r.first>15)continue;
        bool role_mismatch=false;
        for(size_t qi=0;qi<q->n;qi++)if(rr_prep(q->w[qi].key)){
            bool present=false;for(size_t si=s.a;si<s.z;si++)if(rr_eq(q->w[qi].key,d->w[si].key))present=true;
            if(!present)role_mismatch=true;
        }
        if(role_mismatch)continue;
        /* A mere bag of words is insufficient: require ordered content
           coordinates with no intervening sentence or clause delimiter. */
        size_t term=0,previous=s.a;bool coherent=true;
        for(size_t i=s.a;i<s.z&&term<q->nt;i++){
            if(!rr_match(d->w+i,q->w+q->terms[term]))continue;
            if(term&&rr_gap(d->w+previous,d->w+i,";:!?")){coherent=false;break;}
            if(term&&i-previous>7){coherent=false;break;}
            previous=i;term++;
        }
        if(!coherent||term!=q->nt)continue;
        bool n=false;
        for(size_t i=r.first;i<=r.last;i++)if(rr_neg(d->w[i].key))n=true;
        if(r.first>s.a&&rr_neg(d->w[r.first-1].key))n=true;
        if(r.negative&&!n)continue; /* scope not established */
        if(match&&negative!=n)return true;
        match=true;negative=n;proof=s;
    }
    if(!match)return true;
    /* A definite subject may have several source identities. Compare the
       noun phrase immediately before the matched lexical action, rather
       than collapsing its distinct modifiers into the same referent. */
    size_t verbterm=SIZE_MAX;
    for(size_t j=0;j<q->nt;j++){
        size_t i=q->terms[j];
        if(j>0&&i>1&&rr_verb(k,q->w+i)&&!(i>0&&rr_det(q->w[i-1].key))){verbterm=j;break;}
    }
    if(verbterm==SIZE_MAX&&q->nt>=2)verbterm=q->nt-1;
    if(verbterm!=SIZE_MAX&&verbterm>0){
        RRSpan actor={0};bool actor_seen=false;
        for(size_t j=0;j<d->ns;j++){
            RRSpan s=d->s[j];size_t v=s.a;
            while(v<s.z&&!rr_match(d->w+v,q->w+q->terms[verbterm]))v++;
            if(v==s.z||v==s.a)continue;
            bool all=true;
            for(size_t t=0;t<verbterm;t++){
                bool found=false;
                for(size_t i=s.a;i<v;i++)if(rr_match(d->w+i,q->w+q->terms[t]))found=true;
                if(!found)all=false;
            }
            if(!all)continue;
            size_t z=v;while(z>s.a&&(rr_aux(d->w[z-1].key)||rr_neg(d->w[z-1].key)))z--;
            if(z<=s.a)continue;
            size_t a=s.a;while(a+1<z&&rr_det(d->w[a].key))a++;
            RRSpan current={a,z};
            if(actor_seen&&!rr_same_span(d,actor,current))return true;
            actor=current;actor_seen=true;
        }
    }
    const char *a=d->w[proof.a].a,*z=d->w[proof.z-1].z;
    char *source=chat_slice(a,(size_t)(z-a));if(!source)return false;
    bool ok=evidence_add(out,negative==q->negative?"一致":"不一致","提示資料の明示命題",source,"reading-retrieval-polar-v1");
    free(source);if(ok)*polar=true;return ok;
}
bool reading_retrieval_query(const Knowledge *k,const char *body,const char *question,
                             const char *previous_question,const char *previous_answer,
                             Evidence *out,bool *polar){
    if(!body||!question||!out||!polar)return false;
    if(out->n)return true;
    *polar=false;
    RRQuery q={0};
    if(!rr_query(k,question,previous_question,previous_answer,&q))return true;
    RRDoc d={0};bool ok=rr_doc_build(body,&d);
    if(!ok){free(d.w);free(d.s);return false;}
    if(q.kind==RR_POLAR)ok=rr_polar_query(k,&d,&q,out,polar);
    else {
        RRBest best={0};bool qualified_conflict=false;
        for(size_t i=0;i<d.ns;i++){
            RRSpan s=d.s[i];RRRelevance r=rr_rel(&d,&q,s);if(!rr_relevant(&q,r))continue;
            /* Do not extract an assertion from an explicit negation or
               qualifying clause unless the request itself carries it. */
            if(r.negative&&!q.negative){if(r.hits==q.nt)qualified_conflict=true;continue;}
            if(r.reported){
                bool asked_report=false;
                for(size_t j=0;j<q.n;j++){
                    static const char *const v[]={"say","tell","think","believe","claim","report","hope","wish","want","plan","intend","try","attempt","promise","vote","suggest","suppose","pretend",NULL};
                    if(rr_has(q.w[j].stem,v))asked_report=true;
                }
                if(!asked_report)continue;
            }
            bool role_mismatch=false;
            for(size_t j=0;j<q.n;j++){
                const char *word=q.w[j].key;
                if(!rr_eq(word,"before")&&!rr_eq(word,"after")&&!rr_eq(word,"with")&&!rr_eq(word,"without")&&!rr_eq(word,"from"))continue;
                bool present=false;for(size_t si=s.a;si<s.z;si++)if(rr_eq(word,d.w[si].key))present=true;
                if(!present)role_mismatch=true;
            }
            if(role_mismatch)continue;
            bool joint=false,former=false;
            for(size_t si=s.a;si<s.z;si++){
                if(q.present&&(rr_eq(d.w[si].key,"former")||rr_eq(d.w[si].key,"formerly")||rr_eq(d.w[si].key,"previously")))former=true;
                if(q.kind==RR_WHAT&&si>s.a&&si+1<s.z&&rr_eq(d.w[si].key,"and")&&rr_term(&q,d.w+si-1)>=0&&rr_term(&q,d.w+si+1)<0){
                    if(rr_name_word(d.w+si-1)&&rr_name_word(d.w+si+1))joint=true;
                }
            }
            if(joint||former||!rr_role_supported(&d,&q,s))continue;
            rr_typed(k,&d,&q,s,r,&best);
            rr_generic(k,&d,&q,s,r,&best);
        }
        if(best.best.valid&&!qualified_conflict){
            RRCandidate x=best.best;
            /* Competing different answers at equal lexical/role support
               are left unresolved rather than arbitrarily selected. */
            if(!best.second.valid||x.score>best.second.score||rr_same_span(&d,x.span,best.second.span)){
                const char *a=d.w[x.span.a].a,*z=d.w[x.span.z-1].z;
                const char *pa=d.w[x.source.a].a,*pz=d.w[x.source.z-1].z;
                if(*pz=='.'||*pz=='!'||*pz=='?')pz++;
                char *value=chat_slice(a,(size_t)(z-a)),*proof=chat_slice(pa,(size_t)(pz-pa));
                if(!value||!proof)ok=false;
                else ok=evidence_add(out,value,"提示資料の字句・意味座標",proof,"reading-retrieval-v1");
                free(value);free(proof);
            }
        }
    }
    free(d.w);free(d.s);return ok;
}
