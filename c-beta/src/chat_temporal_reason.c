/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 時間関係は資料内の明示的な接続、順序標識、日付座標から構成する。
 * 行為の前後は文の記載順だけで決めない。明示的な前後関係と
 * 照合した行為を既存判断境界へ渡し、競合する根拠は確定しない。 */
#define TR_WORDS 256u
#define TR_QUERY 96u
typedef struct {const char *a,*z;char key[80];} TrWord;
typedef struct {const char *a,*z;} TrSpan;
typedef struct {TrSpan answer,proof;bool conflict;int polarity;} TrResult;
typedef enum {TR_NONE,TR_ANSWER,TR_POLAR,TR_CHOICE,TR_FIRST,TR_LAST,TR_DATE} TrMode;
typedef enum {TR_ANY_DATE,TR_YEAR,TR_MONTH,TR_DAY,TR_CLOCK} TrDateKind;
typedef struct {TrMode mode;TrDateKind date;TrSpan left,right,actor;bool before,verb_answer;} TrQuery;
typedef struct {TrSpan span,year,month,day,clock;int y,m,d,t;} TrDate;
typedef struct {TrDate date;TrSpan proof;bool found,conflict;} TrObservation;

static bool tr_eq(const TrWord*w,const char*s){return !strcmp(w->key,s);}
static bool tr_in(const TrWord*w,const char*const *v,size_t n){
    for(size_t i=0;i<n;i++)if(tr_eq(w,v[i]))return true;
    return false;
}
#define TR_IS(w,...) tr_in((w),(const char *const[]){__VA_ARGS__},sizeof((const char *const[]){__VA_ARGS__})/sizeof(char *))
static bool tr_letter(unsigned char c){return isalnum(c)||c>=128;}
static size_t tr_words(TrSpan s,TrWord*w,size_t cap){
    size_t n=0;const char*p=s.a;
    if(!p||!s.z)return 0;
    while(p<s.z){
        unsigned char c=(unsigned char)*p;
        if(isspace(c)){p++;continue;}
        if(n==cap)return cap;
        TrWord*t=w+n++;t->a=p;
        if(tr_letter(c)){
            p++;
            while(p<s.z){
                if(tr_letter((unsigned char)*p)){p++;continue;}
                if((*p=='-'||*p=='\'')&&p+1<s.z&&tr_letter((unsigned char)p[1])){p++;continue;}
                break;
            }
        }else p++;
        t->z=p;size_t k=(size_t)(p-t->a);
        if(k>=sizeof t->key){t->key[0]=0;continue;}
        for(size_t j=0;j<k;j++)t->key[j]=(char)tolower((unsigned char)t->a[j]);
        t->key[k]=0;
    }
    return n;
}
static bool tr_punct(const TrWord*w){return w->a&&w->z-w->a==1&&!tr_letter((unsigned char)*w->a);}
static TrSpan tr_range(const TrWord*w,size_t a,size_t z){
    while(a<z&&tr_punct(w+a))a++;
    while(a<z&&tr_punct(w+z-1))z--;
    if(a>=z)return (TrSpan){0};
    return (TrSpan){w[a].a,w[z-1].z};
}
static bool tr_empty(TrSpan s){return !s.a||s.a>=s.z;}
static bool tr_same(TrSpan a,TrSpan b){
    if(tr_empty(a)||tr_empty(b))return tr_empty(a)&&tr_empty(b);
    if(a.z-a.a!=b.z-b.a)return false;
    for(size_t i=0;i<(size_t)(a.z-a.a);i++)
        if(tolower((unsigned char)a.a[i])!=tolower((unsigned char)b.a[i]))return false;
    return true;
}
static bool tr_next_sentence(const char**c,TrSpan*s){
    const char*p=*c;while(*p&&isspace((unsigned char)*p))p++;
    if(!*p){*c=p;return false;}
    const char*a=p;
    while(*p){
        if(*p=='!'||*p=='?'||*p=='\n'){p++;break;}
        if(*p=='.'){
            if(p>a&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)p[1])){p++;continue;}
            if(p[1]&&!isspace((unsigned char)p[1])&&p[1]!='"'&&p[1]!='\''){p++;continue;}
            const char*q=p;while(q>a&&isalpha((unsigned char)q[-1]))q--;
            size_t m=(size_t)(p-q);
            if((m==1&&isupper((unsigned char)*q))||
               (m==2&&(!strncmp(q,"Mr",2)||!strncmp(q,"Ms",2)||!strncmp(q,"Dr",2)))||
               (m==3&&(!strncmp(q,"Mrs",3)||!strncmp(q,"Jan",3)||!strncmp(q,"Feb",3)||
                 !strncmp(q,"Mar",3)||!strncmp(q,"Apr",3)||!strncmp(q,"Jun",3)||!strncmp(q,"Jul",3)||
                 !strncmp(q,"Aug",3)||!strncmp(q,"Sep",3)||!strncmp(q,"Oct",3)||!strncmp(q,"Nov",3)||!strncmp(q,"Dec",3)))){p++;continue;}
            p++;while(*p=='"'||*p=='\'')p++;break;
        }
        p++;
    }
    *c=p;*s=(TrSpan){a,p};return true;
}
static bool tr_aux(const TrWord*w){return TR_IS(w,"do","does","did","has","have","had","is","are","am","was","were","will","shall");}
static bool tr_do(const TrWord*w){return TR_IS(w,"do","does","did");}
static bool tr_be(const TrWord*w){return TR_IS(w,"is","am","are","was","were","be","been","being");}
static bool tr_pronoun(const TrWord*w){return TR_IS(w,"he","she","it","they","we","i","you","him","her","them","us","me","his","hers","our","their","its");}
static bool tr_weak(const TrWord*w){
    return tr_punct(w)||TR_IS(w,"a","an","the","did","does","do","has","have","had","is","are","am","was","were","be","been","being","just","already","simply","immediately","really","very");
}
static bool tr_risky(const TrWord*w){
    return TR_IS(w,"if","unless","would","could","should","might","may","maybe","perhaps","possibly","whether","not","never","no","or","wanted","wants","hoped","hopes","planned","plans","tried","tries","claimed","claims","thought","thinks","imagined","pretended","wished","wishes")||
           strstr(w->key,"n't")!=NULL||tr_eq(w,"?");
}
static bool tr_clean(TrSpan s){
    TrWord w[TR_WORDS];size_t n=tr_words(s,w,TR_WORDS);
    if(!n||n==TR_WORDS)return false;
    for(size_t i=0;i<n;i++){
        if(tr_eq(w+i,"may")&&isupper((unsigned char)*w[i].a)&&
           ((i&&TR_IS(w+i-1,"in","on","during","of"))||
             (i+1<n&&isdigit((unsigned char)w[i+1].key[0]))))continue;
        if(tr_risky(w+i))return false;
    }
    return true;
}
static bool tr_verb(const Knowledge*k,const TrWord*w){
    return tr_be(w)||lexical_verb_known(k,w->key,LX_BASE|LX_THIRD|LX_PAST|LX_PART|LX_ING);
}
static bool tr_same_word(const Knowledge*k,const TrWord*a,const TrWord*b){
    if(!a->key[0]||!b->key[0])return false;
    if(tr_eq(a,b->key))return true;
    if(tr_pronoun(a)||tr_pronoun(b))return false;
    LexVerbs x={0},y={0};
    if(lexical_verbs(k,a->key,&x)&&lexical_verbs(k,b->key,&y)&&!x.limited&&!y.limited){
        for(size_t i=0;i<x.count;i++)if(x.candidates[i].known)
            for(size_t j=0;j<y.count;j++)if(y.candidates[j].known&&
                !strcmp(x.candidates[i].lemma,y.candidates[j].lemma))return true;
    }
    return lexical_noun_equal(a->key,b->key);
}
/* 比較する命題の内容語の順序と範囲を保つ。無関係な文章の
 * 共有語だけで出来事の同一性を認定しない。 */
static bool tr_match(const Knowledge*k,TrSpan query,TrSpan source,size_t*count){
    TrWord q[TR_QUERY],w[TR_WORDS];
    size_t nq=tr_words(query,q,TR_QUERY),n=tr_words(source,w,TR_WORDS);
    if(count)*count=0;
    if(nq==TR_QUERY||n==TR_WORDS||!nq||!n)return false;
    size_t qi[TR_QUERY],m=0;
    for(size_t j=0;j<nq;j++)if(!tr_weak(q+j))qi[m++]=j;
    if(!m)return false;
    for(size_t a=0;a<n;a++){
        if(tr_weak(w+a)||!tr_same_word(k,q+qi[0],w+a))continue;
        size_t p=a+1,j=1;
        for(;j<m;j++){
            while(p<n&&tr_weak(w+p))p++;
            if(p>=n||!tr_same_word(k,q+qi[j],w+p))break;
            p++;
        }
        if(j==m){
            /* 単一の語だけなら、出来事ではなく完全な名詞句に限る。 */
            if(m==1){
                for(size_t x=0;x<n;x++)if(x!=a&&!tr_weak(w+x))goto next;
            }
            if(count)*count=m;
            return true;
        }
next:;
    }
    return false;
}
static bool tr_actor_equal(const Knowledge*k,TrSpan expected,TrSpan actual){
    if(tr_empty(expected))return true;
    TrWord q[TR_QUERY],w[TR_QUERY];size_t a=tr_words(expected,q,TR_QUERY),b=tr_words(actual,w,TR_QUERY);
    if(!a||!b||a==TR_QUERY||b==TR_QUERY)return false;
    size_t i=0,j=0;
    while(i<a&&j<b){
        if(TR_IS(q+i,"the","a","an")){i++;continue;}
        if(TR_IS(w+j,"the","a","an")){j++;continue;}
        if(!tr_same_word(k,q+i,w+j))return false;
        i++;j++;
    }
    return i==a&&j==b;
}
static bool tr_add(TrResult*r,TrSpan answer,TrSpan proof,int polarity){
    if(!polarity&&tr_empty(answer))return true;
    if(r->answer.a||r->polarity){
        if(polarity!=r->polarity||(!polarity&&!tr_same(r->answer,answer)))r->conflict=true;
    }else {r->answer=answer;r->proof=proof;r->polarity=polarity;}
    return true;
}
static bool tr_emit(Evidence*e,const TrResult*r,bool*polar,const char*version){
    if(r->conflict||(!r->answer.a&&!r->polarity))return true;
    if(tr_empty(r->proof)||r->proof.z-r->proof.a>12000)return true;
    if(!r->polarity&&(tr_empty(r->answer)||r->answer.z-r->answer.a>1200))return true;
    char*p=chat_slice(r->proof.a,(size_t)(r->proof.z-r->proof.a));
    char*a=r->polarity?NULL:chat_slice(r->answer.a,(size_t)(r->answer.z-r->answer.a));
    if(!p||(!a&&!r->polarity)){free(p);free(a);return false;}
    bool ok=evidence_add(e,r->polarity?(r->polarity>0?"一致":"反証"):a,
        "提示資料（時間座標・明示順序）",p,version);
    *polar=ok&&r->polarity!=0;
    free(p);free(a);return ok;
}
static size_t tr_before_after(const TrWord*w,size_t n,size_t*width,bool*before){
    size_t mark=SIZE_MAX;
    for(size_t i=0;i<n;i++){
        size_t k=0;bool b=false;
        if(tr_eq(w+i,"before")){k=1;b=true;}
        else if(tr_eq(w+i,"after"))k=1;
        else if(i+1<n&&tr_eq(w+i,"prior")&&tr_eq(w+i+1,"to")){k=2;b=true;}
        if(k){
            if(mark!=SIZE_MAX)return SIZE_MAX;
            mark=i;*width=k;*before=b;i+=k-1;
        }
    }
    return mark;
}
static bool tr_do_prefix(const TrWord*w,size_t a,size_t z,TrQuery*q){
    /* what [did/does] [actor] do ... / what happened ... */
    if(a>=z)return false;
    if(z-a==1&&TR_IS(w+a,"happened","occurred"))return true;
    if(z-a==2&&tr_do(w+a)&&TR_IS(w+a+1,"happen","occur"))return true;
    if(z-a>=3&&tr_do(w+a)&&TR_IS(w+z-1,"do")){
        q->actor=tr_range(w,a+1,z-1);q->verb_answer=true;return !tr_empty(q->actor);
    }
    if(z-a>=3&&tr_be(w+a)&&TR_IS(w+z-1,"doing")){
        q->actor=tr_range(w,a+1,z-1);q->verb_answer=true;return !tr_empty(q->actor);
    }
    return false;
}
static bool tr_query(const char*question,TrQuery*q){
    TrWord w[TR_QUERY];size_t n=tr_words((TrSpan){question,question+strlen(question)},w,TR_QUERY);
    while(n&&tr_punct(w+n-1))n--;
    if(n<2||n>=TR_QUERY)return false;
    size_t width=0;bool before=false;size_t mark=tr_before_after(w,n,&width,&before);
    if(tr_eq(w,"when")){
        if(n<3||!tr_aux(w+1)||mark!=SIZE_MAX)return false;
        q->mode=TR_DATE;q->left=tr_range(w,1,n);return true;
    }
    if(n>=4&&TR_IS(w,"what","which")){
        if(tr_eq(w+1,"year"))q->date=TR_YEAR;
        else if(tr_eq(w+1,"month"))q->date=TR_MONTH;
        else if(tr_eq(w+1,"day"))q->date=TR_DAY;
        else if(tr_eq(w+1,"date")&&tr_aux(w+2)){q->mode=TR_DATE;q->left=tr_range(w,2,n);return true;}
        else if(tr_eq(w+1,"time"))q->date=TR_CLOCK;
        if(q->date!=TR_ANY_DATE&&tr_aux(w+2)&&mark==SIZE_MAX){
            q->mode=TR_DATE;q->left=tr_range(w,2,n);return true;
        }
    }
    if(tr_eq(w,"what")&&mark!=SIZE_MAX&&mark+width<n&&tr_do_prefix(w,1,mark,q)){
        q->mode=TR_ANSWER;q->left=tr_range(w,mark+width,n);q->before=before;
        return !tr_empty(q->left);
    }
    if(tr_aux(w)&&mark!=SIZE_MAX&&mark>2&&mark+width<n){
        q->mode=TR_POLAR;q->left=tr_range(w,1,mark);q->right=tr_range(w,mark+width,n);q->before=before;
        return !tr_empty(q->left)&&!tr_empty(q->right)&&tr_clean(q->left)&&tr_clean(q->right);
    }
    /* Explicit ordinal events, rather than ordinary positional sentences. */
    size_t ord=SIZE_MAX;bool first=false;
    for(size_t i=1;i<n;i++){
        if(TR_IS(w+i,"first","last")){
            if(ord!=SIZE_MAX)return false;
            ord=i;first=tr_eq(w+i,"first");
        }
    }
    if(ord!=SIZE_MAX&&tr_eq(w,"what")&&ord==n-1&&tr_do_prefix(w,1,ord,q)){
        q->mode=first?TR_FIRST:TR_LAST;return true;
    }
    if(ord!=SIZE_MAX&&TR_IS(w,"what","which")&&ord>=2&&
       (TR_IS(w+ord-1,"happened","came","occurred"))){
        size_t join=SIZE_MAX;
        for(size_t j=ord+2;j+1<n;j++)if(tr_eq(w+j,"or")){if(join!=SIZE_MAX)return false;join=j;}
        size_t a=ord+1;while(a<n&&tr_punct(w+a))a++;
        if(join!=SIZE_MAX&&join>a){
            q->mode=TR_CHOICE;q->left=tr_range(w,a,join);q->right=tr_range(w,join+1,n);q->before=first;
            return !tr_empty(q->left)&&!tr_empty(q->right);
        }
    }
    return false;
}
/* 文全体または質問された主語の述語座標を応答として切り出す。
 * source actor が別の主体なら、共有語だけで置き換えない。 */
static TrSpan tr_answer(const Knowledge*k,TrSpan source,const TrQuery*q){
    if(tr_empty(source)||!tr_clean(source))return (TrSpan){0};
    TrWord w[TR_WORDS];size_t n=tr_words(source,w,TR_WORDS);
    if(!q->verb_answer)return n<TR_WORDS?tr_range(w,0,n):(TrSpan){0};
    if(n>=TR_WORDS||n<2)return (TrSpan){0};
    for(size_t v=1;v<n;v++){
        if(tr_punct(w+v))continue;
        TrSpan actor=tr_range(w,0,v);
        if(tr_actor_equal(k,q->actor,actor)&&tr_verb(k,w+v))
            return tr_range(w,v,n);
    }
    return (TrSpan){0};
}
static void tr_edge(const Knowledge*k,const TrQuery*q,TrSpan a,TrSpan b,TrSpan proof,TrResult*r){
    if(tr_empty(a)||tr_empty(b)||!tr_clean(a)||!tr_clean(b))return;
    if(q->mode==TR_ANSWER){
        TrSpan target=q->before?b:a,other=q->before?a:b;
        if(tr_match(k,q->left,target,NULL)&&!tr_match(k,q->left,other,NULL))
            tr_add(r,tr_answer(k,other,q),proof,0);
    }else if(q->mode==TR_POLAR||q->mode==TR_CHOICE){
        bool ab=tr_match(k,q->left,a,NULL)&&tr_match(k,q->right,b,NULL);
        bool ba=tr_match(k,q->left,b,NULL)&&tr_match(k,q->right,a,NULL);
        if(ab&&ba){r->conflict=true;return;}
        if(ab||ba){
            bool correct=q->before==ab;
            if(q->mode==TR_POLAR)tr_add(r,(TrSpan){0},proof,correct?1:-1);
            else tr_add(r,correct?q->left:q->right,proof,0);
        }
    }
}
static bool tr_marker(const TrWord*w){
    return TR_IS(w,"then","next","afterward","afterwards","subsequently","later","finally");
}
static void tr_sentence_edges(const Knowledge*k,const TrQuery*q,TrSpan s,TrSpan prior,TrResult*r){
    TrWord w[TR_WORDS];size_t n=tr_words(s,w,TR_WORDS);
    while(n&&tr_punct(w+n-1))n--;
    if(n<2||n>=TR_WORDS)return;
    if(!tr_clean(tr_range(w,0,n)))return;
    size_t width=0;bool before=false;size_t mark=tr_before_after(w,n,&width,&before);
    if(n>2&&TR_IS(w,"after","following")&&tr_eq(w+1,"that")&&!tr_empty(prior)){
        tr_edge(k,q,prior,tr_range(w,2,n),(TrSpan){prior.a,s.z},r);
    }else if(mark!=SIZE_MAX&&mark+width<n){
        if(mark>0){
            TrSpan x=tr_range(w,0,mark),y=tr_range(w,mark+width,n);
            tr_edge(k,q,before?x:y,before?y:x,s,r);
        }else {
            size_t comma=SIZE_MAX;
            for(size_t j=width;j<n;j++)if(tr_eq(w+j,",")){comma=j;break;}
            if(comma!=SIZE_MAX&&comma+1<n){
                TrSpan x=tr_range(w,width,comma),y=tr_range(w,comma+1,n);
                tr_edge(k,q,before?y:x,before?x:y,s,r);
            }
        }
    }
    if(mark==SIZE_MAX){
        if(tr_marker(w)&&!tr_empty(prior)){
            tr_edge(k,q,prior,tr_range(w,1,n),(TrSpan){prior.a,s.z},r);
        }
        for(size_t i=1;i+1<n;i++){
            if(tr_marker(w+i)&&(TR_IS(w+i-1,",",";","and"))){
                size_t z=i-1;if(z&&tr_eq(w+z-1,","))z--;
                tr_edge(k,q,tr_range(w,0,z),tr_range(w,i+1,n),s,r);
            }else if(i+2<n&&tr_eq(w+i,"followed")&&tr_eq(w+i+1,"by")){
                tr_edge(k,q,tr_range(w,0,i),tr_range(w,i+2,n),s,r);
            }
        }
    }
    if(q->mode==TR_FIRST||q->mode==TR_LAST){
        if((q->mode==TR_FIRST&&TR_IS(w,"first","firstly","initially"))||
           (q->mode==TR_LAST&&TR_IS(w,"finally","lastly"))){
            tr_add(r,tr_answer(k,tr_range(w,1,n),q),s,0);
        }
        if(q->verb_answer&&n>3){
            for(size_t i=1;i+1<n;i++){
                if((q->mode==TR_FIRST&&tr_eq(w+i,"first"))||
                   (q->mode==TR_LAST&&tr_eq(w+i,"finally"))){
                    TrSpan actor=tr_range(w,0,i);
                    if(tr_actor_equal(k,q->actor,actor)&&tr_verb(k,w+i+1))
                        tr_add(r,tr_range(w,i+1,n),s,0);
                }
            }
        }
    }
}
/* 暦と時刻の座標を型付きで取り出す。年齢・数量の数字は時刻と
 * みなさず、暦の表記または明示した時間前置詞を要求する。 */
static int tr_int(const TrWord*w,int max){
    if(!isdigit((unsigned char)w->key[0]))return -1;
    int v=0;
    for(size_t i=0;w->key[i];i++){
        unsigned char c=(unsigned char)w->key[i];
        if(!isdigit(c)){
            if(i&&(!strcmp(w->key+i,"st")||!strcmp(w->key+i,"nd")||!strcmp(w->key+i,"rd")||!strcmp(w->key+i,"th")))return v;
            return -1;
        }
        if(v>max/10)return -1;
        v=v*10+(c-'0');if(v>max)return -1;
    }
    return v;
}
static int tr_month(const TrWord*w){
    static const char*const names[]={"january","february","march","april","may","june","july","august","september","october","november","december"};
    for(size_t i=0;i<12;i++)if(tr_eq(w,names[i])||(strlen(w->key)==3&&!strncmp(w->key,names[i],3)))return (int)i+1;
    return 0;
}
static bool tr_weekday(const TrWord*w){return TR_IS(w,"monday","tuesday","wednesday","thursday","friday","saturday","sunday");}
static bool tr_time_prep(const TrWord*w){return TR_IS(w,"on","in","at","during","by","since","around","before","after","until");}
static bool tr_time_unit(const TrWord*w){return TR_IS(w,"second","seconds","minute","minutes","hour","hours","day","days","week","weeks","month","months","year","years");}
static bool tr_relative(const TrWord*w){return TR_IS(w,"yesterday","today","tomorrow","tonight");}
static bool tr_year_word(const TrWord*w,int*y){int i=tr_int(w,2999);if(i<1000||strlen(w->key)!=4)return false;*y=i;return true;}
static size_t tr_noncomma(const TrWord*w,size_t n,size_t i){while(i<n&&(TR_IS(w+i,",",".")))i++;return i;}
static bool tr_date_at(const TrWord*w,size_t n,size_t a,TrDate*d,size_t*z){
    size_t p=a,mpos=SIZE_MAX;int m=0,y=0;
    *d=(TrDate){0};d->t=-1;*z=a;
    if(tr_punct(w+a))return false;
    bool prep=a>0&&tr_time_prep(w+a-1);
    /* ISO calendar dates, not scores or arbitrary hyphenated numbers. */
    int yy=0,mm=0,dd=0;char extra=0;
    if(strlen(w[a].key)==10&&sscanf(w[a].key,"%4d-%2d-%2d%c",&yy,&mm,&dd,&extra)==3&&
       yy>=1000&&yy<=2999&&mm>=1&&mm<=12&&dd>=1&&dd<=31){
        d->y=yy;d->m=mm;d->d=dd;
        d->span=tr_range(w,a,a+1);
        d->year=(TrSpan){w[a].a,w[a].a+4};d->month=(TrSpan){w[a].a+5,w[a].a+7};
        d->day=(TrSpan){w[a].a+8,w[a].z};*z=a+1;return true;
    }
    if(tr_weekday(w+p)){
        d->day=tr_range(w,p,p+1);p=tr_noncomma(w,n,p+1);
        if(p<n&&tr_eq(w+p,"the"))p++;
    }
    if(p<n&&(m=tr_month(w+p))){
        /* "may" is also a modal; March is a noun/verb. Distinguish the
           date interpretation by capitalization and an adjacent date cue. */
        if(!isupper((unsigned char)*w[p].a)&&!prep&&tr_empty(d->day))m=0;
        if(m)mpos=p;
    }
    if(mpos!=SIZE_MAX){
        d->m=m;d->month=tr_range(w,mpos,mpos+1);p=mpos+1;
        if(p<n&&tr_eq(w+p,"."))p++;
        if(p<n&&tr_eq(w+p,"the"))p++;
        int day=p<n?tr_int(w+p,31):-1;
        if(day>=1&&day<=31){
            d->d=day;
            if(tr_empty(d->day))d->day=tr_range(w,p,p+1);
            p++;
        }
        size_t after=tr_noncomma(w,n,p);
        if(after<n&&tr_year_word(w+after,&y)){
            d->y=y;d->year=tr_range(w,after,after+1);p=after+1;
        }
        if(!prep&&tr_empty(d->day)&&!d->y&&!d->d)return false;
        d->span=tr_range(w,a,p);*z=p;return true;
    }
    /* Day month year, including "the 3rd of July". */
    size_t b=p;if(b<n&&tr_eq(w+b,"the"))b++;
    int day=b<n?tr_int(w+b,31):-1;
    if(day>0){
        p=b+1;if(p<n&&tr_eq(w+p,"of"))p++;
        if(p<n&&(m=tr_month(w+p))&&isupper((unsigned char)*w[p].a)){
            d->m=m;d->d=day;d->month=tr_range(w,p,p+1);
            if(tr_empty(d->day))d->day=tr_range(w,b,b+1);
            p=tr_noncomma(w,n,p+1);
            if(p<n&&tr_year_word(w+p,&y)){d->y=y;d->year=tr_range(w,p,p+1);p++;}
            d->span=tr_range(w,a,p);*z=p;return true;
        }
    }
    if(!tr_empty(d->day)){
        *z=a+1;d->span=tr_range(w,a,*z);return true;
    }
    /* Single year requires an explicit cue or sentence-initial calendar. */
    if(tr_year_word(w+a,&y)&&(prep||(a>0&&tr_eq(w+a-1,"year"))||
        (a+1<n&&tr_eq(w+a+1,","))||(a+1<n&&TR_IS(w+a+1,"ad","ce")))){
        d->y=y;d->year=d->span=tr_range(w,a,a+1);*z=a+1;return true;
    }
    if(prep&&TR_IS(w+a,"noon","midnight","dawn","dusk","sunrise","sunset","night")){
        d->clock=d->span=tr_range(w,a,a+1);*z=a+1;
        if(tr_eq(w+a,"noon"))d->t=720;
        if(tr_eq(w+a,"midnight"))d->t=0;
        return true;
    }
    if(prep&&a+1<n&&tr_eq(w+a,"the")&&TR_IS(w+a+1,"morning","afternoon","evening","night")){
        d->clock=d->span=tr_range(w,a+1,a+2);*z=a+2;return true;
    }
    if(prep&&TR_IS(w+a,"morning","afternoon","evening","spring","summer","autumn","fall","winter")){
        d->span=tr_range(w,a,a+1);*z=a+1;
        if(TR_IS(w+a,"morning","afternoon","evening"))d->clock=d->span;
        return true;
    }
    /* Clock: hh:mm, hh:mm am/pm, or a numeric hour with am/pm. */
    int hour=tr_int(w+a,23);int minute=0,ap=0;p=a+1;
    if(hour>=0){
        bool clock=false;
        if(p+1<n&&tr_eq(w+p,":")&&strlen(w[p+1].key)==2){
            minute=tr_int(w+p+1,59);
            if(minute>=0){p+=2;clock=true;}
        }
        if(p<n&&TR_IS(w+p,"am","pm")){
            ap=tr_eq(w+p,"pm")?2:1;p++;clock=true;
        }else if(p+3<n&&TR_IS(w+p,"a","p")&&tr_eq(w+p+1,".")&&tr_eq(w+p+2,"m")&&tr_eq(w+p+3,".")){
            ap=tr_eq(w+p,"p")?2:1;p+=4;clock=true;
        }
        if(clock&&(!ap||(hour>=1&&hour<=12))){
            if(ap){hour%=12;if(ap==2)hour+=12;}
            d->t=hour*60+minute;d->clock=d->span=tr_range(w,a,p);*z=p;return true;
        }
    }
    size_t len=strlen(w[a].key);
    if(len>=3&&len<=4&&(!strcmp(w[a].key+len-2,"am")||!strcmp(w[a].key+len-2,"pm"))){
        int h=0;bool good=true;
        for(size_t i=0;i<len-2;i++){if(!isdigit((unsigned char)w[a].key[i]))good=false;else h=h*10+w[a].key[i]-'0';}
        if(good&&h>=1&&h<=12){
            d->t=(h%12+(w[a].key[len-2]=='p'?12:0))*60;
            d->clock=d->span=tr_range(w,a,a+1);*z=a+1;return true;
        }
    }
    if(tr_relative(w+a)){
        d->span=tr_range(w,a,a+1);*z=a+1;
        if(tr_eq(w+a,"tonight"))d->clock=d->span;
        return true;
    }
    if(a+1<n&&TR_IS(w+a,"last","next","this")&&
       (tr_time_unit(w+a+1)||tr_weekday(w+a+1)||tr_month(w+a+1)||
        TR_IS(w+a+1,"night","morning","evening","afternoon","spring","summer","winter","autumn","fall"))){
        d->span=tr_range(w,a,a+2);*z=a+2;return true;
    }
    if(a+2<n&&(tr_int(w+a,10000)>=0||TR_IS(w+a,"one","two","three","four","five","six","seven","eight","nine","ten","several","many"))&&
       tr_time_unit(w+a+1)&&tr_eq(w+a+2,"ago")){
        d->span=tr_range(w,a,a+3);*z=a+3;return true;
    }
    return false;
}
static TrSpan tr_date_answer(const TrDate*d,TrDateKind kind){
    switch(kind){
        case TR_YEAR:return d->year;
        case TR_MONTH:return d->month;
        case TR_DAY:return d->day;
        case TR_CLOCK:return d->clock;
        default:return d->span;
    }
}
static bool tr_date_same(const TrDate*a,const TrDate*b){
    return a->y==b->y&&a->m==b->m&&a->d==b->d&&a->t==b->t&&tr_same(a->span,b->span);
}
static void tr_date_observe(const Knowledge*k,TrSpan s,TrSpan event,TrDateKind kind,TrObservation*r){
    if(!tr_clean(s)||!tr_match(k,event,s,NULL))return;
    TrWord w[TR_WORDS];size_t n=tr_words(s,w,TR_WORDS);
    if(n>=TR_WORDS||n<2)return;
    /* A date must be assigned to one event rather than an entire compound
       statement with multiple independently dated actions. */
    TrDate chosen={0};bool found=false,conflict=false;
    for(size_t i=0;i<n;i++){
        TrDate d={0};size_t z=i;
        if(!tr_date_at(w,n,i,&d,&z))continue;
        bool qualified=i>0&&TR_IS(w+i-1,"before","after","since","by","until","around");
        /* A bounded/approximate date is not a precise calendar reading. */
        if(qualified){
            if(kind==TR_ANY_DATE){
                d.span.a=w[i-1].a;d.year=d.month=d.day=d.clock=(TrSpan){0};d.y=d.m=d.d=0;d.t=-1;
            }else {i=z-1;continue;}
        }
        if(tr_empty(tr_date_answer(&d,kind))){i=z-1;continue;}
        if(found&&!tr_date_same(&chosen,&d))conflict=true;
        if(!found){chosen=d;found=true;}
        i=z-1;
    }
    if(conflict){r->conflict=true;return;}
    if(!found)return;
    if(r->found&&!tr_date_same(&r->date,&chosen))r->conflict=true;
    else if(!r->found){r->date=chosen;r->proof=s;r->found=true;}
}
static void tr_dated_clauses(const Knowledge*k,TrSpan s,TrSpan event,TrDateKind kind,TrObservation*r){
    TrWord w[TR_WORDS];size_t n=tr_words(s,w,TR_WORDS);
    while(n&&tr_punct(w+n-1))n--;
    if(n<2||n>=TR_WORDS)return;
    size_t start=0;bool split=false;
    for(size_t i=1;i+1<n;i++){
        if(tr_eq(w+i,";")||(tr_marker(w+i)&&TR_IS(w+i-1,",","and"))){
            size_t end=i;if(tr_marker(w+i))end--;
            tr_date_observe(k,tr_range(w,start,end),event,kind,r);start=i+1;split=true;
        }
    }
    if(split){tr_date_observe(k,tr_range(w,start,n),event,kind,r);return;}
    /* Before/after event clauses can carry separate calendar coordinates. */
    size_t width=0;bool before=false;size_t mark=tr_before_after(w,n,&width,&before);
    if(mark!=SIZE_MAX&&mark+width<n){
        if(mark>0&&!isdigit((unsigned char)w[mark+width].key[0])&&
           !tr_month(w+mark+width)&&!tr_weekday(w+mark+width)){
            tr_date_observe(k,tr_range(w,0,mark),event,kind,r);
            tr_date_observe(k,tr_range(w,mark+width,n),event,kind,r);return;
        }
        if(mark==0){
            for(size_t j=width;j+1<n;j++)if(tr_eq(w+j,",")){
                tr_date_observe(k,tr_range(w,width,j),event,kind,r);
                tr_date_observe(k,tr_range(w,j+1,n),event,kind,r);return;
            }
        }
    }
    tr_date_observe(k,tr_range(w,0,n),event,kind,r);
}
static int tr_date_order(const TrDate*a,const TrDate*b){
    if(a->y&&b->y){
        if(a->y!=b->y)return a->y<b->y?-1:1;
        if(a->m&&b->m){
            if(a->m!=b->m)return a->m<b->m?-1:1;
            if(a->d&&b->d){
                if(a->d!=b->d)return a->d<b->d?-1:1;
                if(a->t>=0&&b->t>=0&&a->t!=b->t)return a->t<b->t?-1:1;
            }
        }
    }
    return 0;
}
bool reading_temporal_reason(const Knowledge*k,const char*body,const char*question,Evidence*e,bool*polar){
    *polar=false;
    if(!k||!body||!question||!chat_is_english(question)||e->n)return true;
    TrQuery q={0};if(!tr_query(question,&q))return true;
    const char*cur=body;TrSpan s={0},prior={0};TrResult r={0};
    TrObservation a={0},b={0};
    size_t seen=0;
    while(tr_next_sentence(&cur,&s)){
        if(++seen>CHAT_DOCUMENT_SEGMENTS)return true;
        if(q.mode!=TR_DATE)tr_sentence_edges(k,&q,s,prior,&r);
        if(q.mode==TR_DATE||q.mode==TR_POLAR||q.mode==TR_CHOICE)
            tr_dated_clauses(k,s,q.left,q.date,&a);
        if(q.mode==TR_POLAR||q.mode==TR_CHOICE)
            tr_dated_clauses(k,s,q.right,TR_ANY_DATE,&b);
        prior=s;
    }
    if(q.mode==TR_DATE&&a.found&&!a.conflict)
        tr_add(&r,tr_date_answer(&a.date,q.date),a.proof,0);
    if((q.mode==TR_POLAR||q.mode==TR_CHOICE)&&a.found&&b.found&&!a.conflict&&!b.conflict){
        int order=tr_date_order(&a.date,&b.date);
        if(order){
            bool correct=q.before==(order<0);
            TrSpan proof={a.proof.a<b.proof.a?a.proof.a:b.proof.a,a.proof.z>b.proof.z?a.proof.z:b.proof.z};
            if(q.mode==TR_POLAR)tr_add(&r,(TrSpan){0},proof,correct?1:-1);
            else tr_add(&r,correct?q.left:q.right,proof,0);
        }
    }
    return tr_emit(e,&r,polar,"reading-temporal-v1");
}
