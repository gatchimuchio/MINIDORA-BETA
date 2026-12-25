/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 質問列を事象・参与者・照応・未充足の意味座標に分解して、原資料に
 * 再照合可能な質問候補を供給する。質問の内容を既知の事実とは見なさない。
 * 候補の順位は言及と役割の近さで決まり、採否は既存の読解・判断系に委ねる。 */
#define DC_Q 96u
#define DC_D 20000u
#define DC_M 32u
#define DC_C 40u
typedef struct {const char *a,*z;char key[80];size_t sentence;bool cap;} DcWord;
typedef struct {size_t a,z;} DcSpan;
typedef struct {DcWord *w;size_t n;} DcDoc;
typedef struct {DcWord w[DC_Q];size_t n;size_t start,aux,sub_a,sub_z,pred,obj_a,obj_z;bool polar,sub_gap,adj,object_gap;} DcQuestion;
typedef struct {char *text;unsigned type;int rank;bool explicit_role;unsigned role_mask;} DcMention;
typedef struct {char *s;int rank;} DcCandidate;
enum { DC_PERSON=1u, DC_THING=2u, DC_PLURAL=4u, DC_PLACE=8u, DC_TIME=16u };
enum { DC_ROLE_SUB=1, DC_ROLE_OBJ=2, DC_ROLE_BOTH=3, DC_ROLE_PLACE=4, DC_ROLE_TIME=5 };
static bool dc_char(unsigned char c){return isalnum(c)!=0||c>=128;}
static bool dc_next(const char **src,DcWord *w){
    const char *a=*src;while(*a&&!dc_char((unsigned char)*a))a++;
    if(!*a){*src=a;return false;}
    const char *z=a;size_t n=0;
    while(dc_char((unsigned char)*z)||((*z=='\''||*z=='-')&&dc_char((unsigned char)z[1]))){
        if(n+1<sizeof w->key)w->key[n++]=(char)tolower((unsigned char)*z);
        z++;
    }
    w->key[n]=0;w->a=a;w->z=z;w->cap=isupper((unsigned char)*a)!=0;*src=z;return true;
}
static bool dc_eq(const DcWord *w,const char *s){return w&&!strcmp(w->key,s);}
static bool dc_in(const DcWord*w,const char*const*s){if(!w)return false;for(;*s;s++)if(dc_eq(w,*s))return true;return false;}
static bool dc_same(const DcWord*a,const DcWord*b){return a&&b&&!strcmp(a->key,b->key);}
static bool dc_gap(const DcWord*a,const DcWord*b,const char*chars){
    if(a->z>b->a)return false;
    for(const char*p=a->z;p<b->a;p++)if(strchr(chars,*p))return true;
    return false;
}
static bool dc_boundary(const DcWord*a,const DcWord*b){
    static const char *const title[]={"mr","mrs","ms","dr","prof","st","jr","sr",NULL};
    return dc_gap(a,b,"!?;\n\r")||(dc_gap(a,b,".")&&strlen(a->key)>1&&!dc_in(a,title));
}
static bool dc_doc(DcDoc*d,const char*body){
    size_t cap=128,ns=0;d->w=malloc(cap*sizeof*d->w);if(!d->w)return false;
    const char*p=body;DcWord w={0};
    while(dc_next(&p,&w)){
        if(d->n==DC_D)return false;
        if(d->n==cap){
            size_t c=cap*2;if(c>DC_D)c=DC_D;
            DcWord*v=realloc(d->w,c*sizeof*v);if(!v)return false;
            d->w=v;cap=c;
        }
        if(d->n&&dc_boundary(d->w+d->n-1,&w))ns++;
        w.sentence=ns;d->w[d->n++]=w;
    }
    return true;
}
static size_t dc_words(const char*s,DcWord*w,size_t cap){
    if(!s)return 0;
    size_t n=0;while(n<cap&&dc_next(&s,w+n))n++;
    return n;
}
static bool dc_det(const DcWord*w){
    static const char*const a[]={"a","an","the","some","any","each","every","another","both","all","this","that","these","those",NULL};
    return dc_in(w,a);
}
static bool dc_aux(const DcWord*w){
    static const char*const a[]={"is","am","are","was","were","be","been","being","did","do","does","has","have","had","can","could","would","will","may","might","must","shall","should","isn't","aren't","wasn't","weren't","didn't","don't","doesn't","hasn't","haven't","hadn't","can't","couldn't","wouldn't","won't","shouldn't",NULL};
    return dc_in(w,a);
}
static bool dc_be(const DcWord*w){
    static const char*const a[]={"is","am","are","was","were","be","been","being","isn't","aren't","wasn't","weren't",NULL};
    return dc_in(w,a);
}
static bool dc_do(const DcWord*w){static const char*const a[]={"do","does","did","don't","doesn't","didn't",NULL};return dc_in(w,a);}
static bool dc_prep(const DcWord*w){
    static const char*const a[]={"at","in","on","to","from","of","with","by","for","over","under","near","along","across","through","before","after","about","without","within","during","between","behind","inside","outside","above","below","as","around",NULL};
    return dc_in(w,a);
}
static bool dc_join(const DcWord*w){
    static const char*const a[]={"and","or","but","because","if","when","where","while","though","unless","since","until","although","whether",NULL};
    return dc_in(w,a);
}
static bool dc_wh(const DcWord*w){
    static const char*const a[]={"who","whom","whose","what","which","where","when","why","how",NULL};
    return dc_in(w,a);
}
static bool dc_adj(const DcWord*w){return dc_eq(w,"when")||dc_eq(w,"where")||dc_eq(w,"why")||dc_eq(w,"how");}
static bool dc_personal(const DcWord*w){
    static const char*const a[]={"he","him","his","himself","she","her","hers","herself","i","me","my","mine","myself","you","your","yours","yourself",NULL};
    return dc_in(w,a);
}
static int dc_ref(const DcWord*w){
    static const char*const male[]={"he","him","his","himself",NULL},*const female[]={"she","her","hers","herself",NULL};
    static const char*const thing[]={"it","its","itself","this","that",NULL},*const group[]={"they","them","their","theirs","themselves","these","those",NULL};
    return dc_in(w,male)?1:dc_in(w,female)?2:dc_in(w,thing)?3:dc_in(w,group)?4:0;
}
static bool dc_poss(const DcWord*w,const DcWord*next){
    static const char*const a[]={"his","its","their","my","our","your",NULL};
    return dc_in(w,a)||(dc_eq(w,"her")&&next&&!dc_prep(next)&&!dc_join(next)&&!dc_aux(next)&&!dc_wh(next));
}
static bool dc_filler(const DcWord*w){
    static const char*const a[]={"not","never","no","yes","please","also","too","then","there","here","really","very","just","instead","ever","even","now","only","well","so","again","else","later","earlier","finally","first","next","subsequently","meanwhile","eventually","suddenly","afterwards","beforehand","soon","sometimes","always","usually","often",NULL};
    return dc_in(w,a);
}
static bool dc_content(const DcWord*w){
    return !dc_det(w)&&!dc_aux(w)&&!dc_prep(w)&&!dc_join(w)&&!dc_wh(w)&&!dc_ref(w)&&!dc_personal(w)&&!dc_filler(w);
}
static bool dc_verb(const Knowledge*k,const DcWord*w,unsigned f){
    return w&&dc_content(w)&&!w->cap&&lexical_verb_known(k,w->key,f);
}
static bool dc_lemma(const Knowledge*k,const DcWord*w,unsigned mask,char out[80]){
    if(!w)return false;
    LexVerbs v={0};LexVerb s={0};
    if(!lexical_verbs(k,w->key,&v)||v.limited||!lexical_select(&v,mask,NULL,&s)||!s.known)return false;
    snprintf(out,80,"%s",s.lemma);return true;
}
static bool dc_match(const Knowledge*k,const DcWord*a,const DcWord*b){
    if(dc_same(a,b))return true;
    if(!dc_content(a)||!dc_content(b))return false;
    if(lexical_noun_equal(a->key,b->key))return true;
    char x[80],y[80];return dc_lemma(k,a,LX_BASE|LX_PAST|LX_THIRD|LX_PART|LX_ING,x)&&
        dc_lemma(k,b,LX_BASE|LX_PAST|LX_THIRD|LX_PART|LX_ING,y)&&!strcmp(x,y);
}
static bool dc_source_at(const DcDoc*d,size_t i,const DcWord*q,size_t a,size_t z){
    if(a>=z||i+z-a>d->n)return false;
    for(size_t j=a;j<z;j++)if(d->w[i+j-a].sentence!=d->w[i].sentence||
        !dc_same(d->w+i+j-a,q+j))return false;
    return true;
}
static bool dc_source(const DcDoc*d,const DcWord*q,size_t a,size_t z){
    if(a>=z)return false;
    for(size_t i=0;i<d->n;i++)if(dc_source_at(d,i,q,a,z))return true;
    while(a<z&&dc_det(q+a))a++;
    if(a>=z)return false;
    for(size_t i=0;i<d->n;i++)if(dc_source_at(d,i,q,a,z))return true;
    return false;
}
static bool dc_nominal(const DcWord*w,size_t a,size_t z){
    if(a>=z||z-a>10||dc_aux(w+a)||dc_wh(w+a)||dc_ref(w+a)||dc_personal(w+a)||dc_prep(w+a)||dc_join(w+a)||dc_filler(w+a)||dc_det(w+z-1))return false;
    if(isdigit((unsigned char)w[a].key[0])&&z-a==1)return false;
    for(size_t j=a;j<z;j++)if(dc_aux(w+j)||dc_wh(w+j)||dc_ref(w+j)||dc_personal(w+j)||dc_filler(w+j)||(dc_prep(w+j)&&!dc_eq(w+j,"of"))||
        (dc_join(w+j)&&!dc_eq(w+j,"and")))return false;
    return true;
}
static size_t dc_subject_end(const Knowledge*k,const DcDoc*d,DcWord*w,size_t a,size_t n,size_t aux){
    if(a>=n)return a;
    if(dc_ref(w+a)||dc_personal(w+a)){
        if(dc_poss(w+a,a+1<n?w+a+1:NULL)&&a+1<n){
            size_t z=a+2;while(z<n&&z-a<7&&!dc_aux(w+z)&&!dc_prep(w+z)&&!dc_join(w+z)&&!dc_verb(k,w+z,LX_BASE|LX_PAST|LX_THIRD|LX_ING))z++;
            return z;
        }
        return a+1;
    }
    size_t best=0;int score=-1;
    for(size_t z=a+1;z<=n&&z-a<=10;z++){
        if(!dc_nominal(w,a,z)||!dc_source(d,w,a,z))continue;
        int s=3;
        if(z==n){if(dc_do(w+aux))continue;s+=1;}
        else if(dc_verb(k,w+z,dc_do(w+aux)?LX_BASE:LX_BASE|LX_PAST|LX_THIRD|LX_PART|LX_ING))s+=5;
        else if(dc_aux(w+z)||dc_prep(w+z)||dc_join(w+z)||dc_filler(w+z))s+=3;
        else if(dc_be(w+aux))s+=2;
        else if(dc_do(w+aux))continue;
        if(w[a].cap&&!dc_det(w+a)&&z>a+1){
            bool upper=true;for(size_t i=a+1;i<z;i++)upper&=w[i].cap||dc_eq(w+i,"of")||dc_eq(w+i,"and");
            if(!upper)s-=4;
        }
        if(z> a+1&&dc_verb(k,w+z-1,LX_PAST|LX_THIRD|LX_ING))s-=3;
        if(s>score||(s==score&&z>best)){best=z;score=s;}
    }
    if(best)return best;
    if(w[a].cap&&!dc_det(w+a)){
        size_t z=a+1;while(z<n&&w[z].cap&&!dc_aux(w+z)&&!dc_join(w+z)&&!dc_prep(w+z)&&z-a<6)z++;
        return z;
    }
    if(dc_det(w+a)&&a+1<n){
        size_t z=a+2;while(z<n&&!dc_aux(w+z)&&!dc_prep(w+z)&&!dc_join(w+z)&&!dc_verb(k,w+z,LX_BASE|LX_PAST|LX_THIRD|LX_ING)&&z-a<5)z++;
        return z;
    }
    return a+1;
}
static bool dc_parse(const Knowledge*k,const DcDoc*d,const char*text,DcQuestion*q){
    memset(q,0,sizeof*q);q->aux=q->sub_a=q->sub_z=q->pred=q->obj_a=q->obj_z=SIZE_MAX;
    q->n=dc_words(text,q->w,DC_Q);if(!q->n||q->n==DC_Q)return false;
    while(q->start<q->n&&(dc_eq(q->w+q->start,"and")||dc_eq(q->w+q->start,"but")||dc_eq(q->w+q->start,"so")))q->start++;
    if(q->start>=q->n)return false;
    DcWord*w=q->w;size_t a=q->start;
    q->polar=dc_aux(w+a);q->adj=dc_adj(w+a);
    size_t i=a;
    while(i<q->n&&i-a<12&&!dc_aux(w+i)){
        if(i>a&&dc_verb(k,w+i,LX_PAST|LX_THIRD|LX_BASE)&&
            (dc_eq(w+a,"who")||dc_eq(w+a,"what")||dc_eq(w+a,"which"))){
            q->sub_gap=true;q->pred=i;q->obj_a=i+1;q->obj_z=q->n;return true;
        }
        i++;
    }
    if(i==q->n||i-a>=12)return true;
    q->aux=i;
    /* Subject-gap: "Who was carrying X?", "Which machine broke?". */
    if(dc_eq(w+a,"who")&&i==a+1&&i+1<q->n&&
       (dc_verb(k,w+i+1,LX_ING|LX_PART)||dc_filler(w+i+1))){
        q->sub_gap=true;q->pred=i+1;q->obj_a=i+2;q->obj_z=q->n;return true;
    }
    if(i+1>=q->n)return true;
    q->sub_a=i+1;
    if(dc_eq(w+q->sub_a,"not"))q->sub_a++;
    q->sub_z=dc_subject_end(k,d,w,q->sub_a,q->n,i);
    if(q->sub_z<=q->sub_a||q->sub_z>q->n){q->sub_a=q->sub_z=SIZE_MAX;return true;}
    q->pred=q->sub_z;
    while(q->pred<q->n&&dc_filler(w+q->pred))q->pred++;
    if(q->pred>=q->n){q->pred=SIZE_MAX;return true;}
    if(dc_be(w+i)&&!dc_verb(k,w+q->pred,LX_ING|LX_PART)){
        q->obj_a=q->pred;q->obj_z=q->n;
    }else{
        q->obj_a=q->pred+1;
        q->obj_z=q->n;
        for(size_t j=q->obj_a;j<q->n;j++)if(dc_prep(w+j)||dc_join(w+j)){q->obj_z=j;break;}
    }
    q->object_gap=(dc_eq(w+a,"what")||dc_eq(w+a,"which")||dc_eq(w+a,"whom")||dc_eq(w+a,"who"))&&!q->sub_gap;
    return true;
}
static char *dc_slice(const DcWord*w,size_t a,size_t z){
    return a<z?chat_slice(w[a].a,(size_t)(w[z-1].z-w[a].a)):NULL;
}
static unsigned dc_type(const Knowledge*k,const DcWord*w,size_t a,size_t z){
    while(a<z&&dc_det(w+a))a++;
    if(a>=z)return 0;
    unsigned t=0;
    if(!w[a].cap&&lexical_nominal_plural(w[z-1].key))t|=DC_PLURAL;
    for(size_t i=a;i<z;i++)if(dc_eq(w+i,"and"))t|=DC_PLURAL;
    if(k&&k->lexicon){
        LexSenses s={0};
        if(lexicon_narrow(k->lexicon,w[z-1].key,"person",&s)&&s.n){
            t|=DC_PERSON;
            /* A polysemous noun can denote a person or a nonperson. Keep
               both readings unless all nominal senses authorize the class. */
            LexClassResult cls=LEX_UNOBSERVED;
            if(!lexicon_classify(k->lexicon,w[z-1].key,"person",&cls,NULL)||
                cls!=LEX_CONFIRMED)t|=DC_THING;
        }
        s=(LexSenses){0};if(lexicon_narrow(k->lexicon,w[z-1].key,"location",&s)&&s.n)t|=DC_PLACE;
    }
    if(w[a].cap)t|=DC_PERSON|DC_THING;
    if(!(t&DC_PERSON)||t&DC_PLACE)t|=DC_THING;
    static const char*const times[]={"yesterday","today","tomorrow","morning","evening","afternoon","night","week","month","year","noon","midnight","monday","tuesday","wednesday","thursday","friday","saturday","sunday","january","february","march","april","may","june","july","august","september","october","november","december",NULL};
    if(dc_in(w+a,times)||isdigit((unsigned char)w[a].key[0]))t|=DC_TIME;
    return t;
}
static char *dc_canonical(const char*s){
    if(!s)return NULL;
    if((s[0]=='a'||s[0]=='A')&&s[1]==' '){ChatBuf b={0};if(cb_add(&b,"the ")&&cb_add(&b,s+2))return cb_take(&b);free(b.s);return NULL;}
    if((s[0]=='a'||s[0]=='A')&&s[1]=='n'&&s[2]==' '){ChatBuf b={0};if(cb_add(&b,"the ")&&cb_add(&b,s+3))return cb_take(&b);free(b.s);return NULL;}
    return chat_dup(s);
}
static void dc_add_mention(const Knowledge*k,const DcDoc*d,DcMention*m,size_t*n,const char*s,int rank,unsigned hint,unsigned role){
    if(!s||!*s||strlen(s)>180||strpbrk(s,"?!;\n\r{}[]"))return;
    DcWord w[16];size_t nw=dc_words(s,w,16);
    if(!nw||nw==16||!dc_nominal(w,0,nw)||!dc_source(d,w,0,nw))return;
    unsigned type=dc_type(k,w,0,nw)|hint;
    char *raw=dc_slice(w,0,nw);if(!raw)return;
    char *value=dc_canonical(raw);free(raw);if(!value)return;
    for(size_t i=0;i<*n;i++)if(chat_equal(m[i].text,value)){
        if(rank>m[i].rank){m[i].rank=rank;if(role)m[i].role_mask=role;}
        else if(rank==m[i].rank&&role)m[i].role_mask|=role;
        m[i].type|=type;m[i].explicit_role|=role!=0;free(value);return;
    }
    if(*n>=DC_M){free(value);return;}
    m[(*n)++]=(DcMention){value,type,rank,role!=0,role};
}
static void dc_mention_span(const Knowledge*k,const DcDoc*d,DcMention*m,size_t*n,const DcWord*w,size_t a,size_t z,int rank,unsigned hint,unsigned role){
    if(a==SIZE_MAX||z==SIZE_MAX||a>=z)return;
    char*s=dc_slice(w,a,z);if(s){dc_add_mention(k,d,m,n,s,rank,hint,role);free(s);}
}
static bool dc_answer_valid(const char*s){
    return s&&*s&&strlen(s)<=256&&!chat_equal(s,"Yes")&&!chat_equal(s,"No")&&!chat_equal(s,"unknown")&&!chat_equal(s,"一致")&&!chat_equal(s,"反証")&&!strpbrk(s,"?!;\n\r");
}
static bool dc_prior_equal(const char*old,const char*stored){
    if(!old||!stored)return false;
    if(chat_equal(old,stored))return true;
    DcWord a[DC_Q],b[DC_Q];size_t n=dc_words(old,a,DC_Q),m=dc_words(stored,b,DC_Q);
    if(!n||m<n||n==DC_Q||m==DC_Q)return false;
    for(size_t i=0;i<n;i++)if(!dc_same(a+i,b+i))return false;
    return m==n||(m>n&&dc_eq(b+n,"source"));
}
static const char *dc_answer(const ReadIndex*index){
    if(dc_answer_valid(index->recent_answer))return index->recent_answer;
    const char *v=NULL;
    for(size_t i=index->accepted.n;i>0;i--){
        const ResultItem*r=index->accepted.items+i-1;
        if(r->kind!=RESULT_SOURCE_ANSWER||!r->supplied||!r->document||!*r->document||!dc_prior_equal(index->recent_question,r->subject)||!dc_answer_valid(r->value))continue;
        if(v&&!chat_equal(v,r->value))return NULL;
        v=r->value;
    }
    return v;
}
/* Unlike a nominal answer, an adopted negative polar result is a
   constraint on whether the event is instantiated. It must survive even
   when the lexical antecedent slot is empty. */
static int dc_polar_value(const char*s){
    if(!s)return 0;
    if(chat_equal(s,"No")||chat_equal(s,"反証"))return -1;
    if(chat_equal(s,"Yes")||chat_equal(s,"一致"))return 1;
    return 0;
}
static int dc_prior_polar(const ReadIndex*index){
    int p=dc_polar_value(index->recent_answer);
    for(size_t i=index->accepted.n;i>0;i--){
        const ResultItem*r=index->accepted.items+i-1;
        if(r->kind!=RESULT_SOURCE_ANSWER||!r->supplied||!r->document||!*r->document||
           !dc_prior_equal(index->recent_question,r->subject))continue;
        int v=dc_polar_value(r->value);if(!v)continue;
        if(p&&p!=v)return -2; /* conflicting accepted coordinates */
        p=v;
    }
    return p;
}
static void dc_candidate(DcCandidate*c,size_t*n,ChatBuf*b,const char*q,int score){
    char *s=cb_take(b);if(!s)return;
    if(!*s||strlen(s)>CHAT_QUERY_MAX||chat_equal(s,q)){free(s);return;}
    for(size_t i=0;i<*n;i++)if(chat_equal(c[i].s,s)){if(score>c[i].rank)c[i].rank=score;free(s);return;}
    if(*n==DC_C){
        size_t low=0;for(size_t i=1;i<*n;i++)if(c[i].rank<c[low].rank)low=i;
        if(score<=c[low].rank){free(s);return;}free(c[low].s);c[low]=(DcCandidate){s,score};return;
    }
    c[(*n)++]=(DcCandidate){s,score};
}
static bool dc_span_add(ChatBuf*b,const DcWord*w,size_t a,size_t z){
    return a<z&&cb_addn(b,w[a].a,(size_t)(w[z-1].z-w[a].a));
}
static bool dc_qmark(ChatBuf*b){return cb_add(b,"?");}
static bool dc_source_text(const DcDoc*d,const char*s){
    DcWord w[DC_Q];size_t n=dc_words(s,w,DC_Q);return n&&n<DC_Q&&dc_source(d,w,0,n);
}
static int dc_role_hint(const DcQuestion*q){
    const DcWord*w=q->w;
    if(dc_eq(w+q->start,"who")||dc_eq(w+q->start,"whom")||dc_eq(w+q->start,"whose"))return DC_PERSON;
    if(dc_eq(w+q->start,"where"))return DC_PLACE;
    if(dc_eq(w+q->start,"when"))return DC_TIME;
    return 0;
}
static int dc_local_bonus(const DcDoc*d,const DcQuestion*q,const char*s){
    DcWord t[16];size_t n=dc_words(s,t,16),a=0;if(!n||n==16)return 0;
    while(a<n&&dc_det(t+a))a++;
    if(a>=n)return 0;
    int best=0;
    for(size_t i=0;i<d->n;i++){
        if(!dc_source_at(d,i,t,a,n))continue;
        size_t low=i,high=i+n-a;
        while(low&&d->w[low-1].sentence==d->w[i].sentence&&i-low<25)low--;
        while(high<d->n&&d->w[high].sentence==d->w[i].sentence&&high-i<50)high++;
        int v=0;
        for(size_t j=q->start;j<q->n;j++){
            if(!dc_content(q->w+j))continue;
            bool found=false;for(size_t h=low;h<high;h++){
                if((h<i||h>=i+n-a)&&(dc_same(q->w+j,d->w+h)||lexical_noun_equal(q->w[j].key,d->w[h].key))){found=true;break;}
            }
            if(found)v+=4;
        }
        if(v>best)best=v;
    }
    return best>16?16:best;
}
static bool dc_group_compatible(int g,const DcMention*m){
    if(g>4)g-=4;
    if(g==1||g==2)return (m->type&DC_PERSON)&&!(m->type&DC_PLURAL);
    if(g==3)return !(m->type&DC_PLURAL)&&(m->type&DC_THING)&&!(m->type&DC_TIME);
    return g==4&&(m->type&DC_PLURAL);
}
static bool dc_pronoun_at(const Knowledge*k,const DcQuestion*q,size_t i){
    const DcWord*w=q->w+i;int g=dc_ref(w);if(!g)return false;
    if((dc_eq(w,"this")||dc_eq(w,"that")||dc_eq(w,"these")||dc_eq(w,"those"))&&i+1<q->n&&dc_content(w+1)){
        /* A determiner is resolved through its head; an independent
           demonstrative before a finite predicate is a pronoun instead. */
        bool predicate=q->sub_a==i&&i+1==q->pred&&
            dc_verb(k,w+1,LX_PAST|LX_THIRD|LX_ING|
                ((q->aux!=SIZE_MAX&&dc_do(q->w+q->aux)&&i+2==q->n)?LX_BASE:0));
        if(!predicate)return false;
    }
    /* The conjunction in "said that ..." introduces a clause, not an
       entity reference. Do not call lexical functions without Knowledge. */
    if(dc_eq(w,"that")&&i>q->start&&i+1<q->n&&dc_ref(w+1))return false;
    return true;
}
/* A subject and its non-reflexive object are separate participants even
   when their grammatical gender/number is identical. Possessives and
   reflexives stay connected to the corresponding base participant. */
static int dc_slot(const DcQuestion*q,size_t i){
    const DcWord*w=q->w+i;int g=dc_ref(w);
    if(g&&q->sub_a!=SIZE_MAX&&q->pred!=SIZE_MAX&&i>q->pred&&
       dc_ref(q->w+q->sub_a)==g){
        bool object=dc_eq(w,"him")||dc_eq(w,"them")||dc_eq(w,"it")||
            (dc_eq(w,"her")&&!dc_poss(w,i+1<q->n?w+1:NULL));
        if(object)return g+4;
    }
    return g;
}
static int dc_slot_type(int group){return group>4?group-4:group;}
static bool dc_poss_suffix(ChatBuf*b,const DcMention*m){
    size_t n=strlen(m->text);
    return cb_add(b,(n&&m->text[n-1]=='s'&&(m->type&DC_PLURAL))?"'":"'s");
}
static const char*dc_agree(const DcWord*w,bool plural){
    if(dc_eq(w,"is")||dc_eq(w,"are"))return plural?"are":"is";
    if(dc_eq(w,"was")||dc_eq(w,"were"))return plural?"were":"was";
    if(dc_eq(w,"do")||dc_eq(w,"does"))return plural?"do":"does";
    if(dc_eq(w,"has")||dc_eq(w,"have"))return plural?"have":"has";
    if(dc_eq(w,"isn't")||dc_eq(w,"aren't"))return plural?"aren't":"isn't";
    if(dc_eq(w,"wasn't")||dc_eq(w,"weren't"))return plural?"weren't":"wasn't";
    return NULL;
}
static void dc_bind(const Knowledge*k,const DcQuestion*q,const char*text,const DcMention*m1,int g1,const DcMention*m2,int g2,const char*loc,bool place,DcCandidate*c,size_t*n,int score){
    ChatBuf b={0};const char *at=text;bool ok=true;size_t changed=0;
    for(size_t i=0;i<q->n&&ok;i++){
        const DcWord*w=q->w+i;
        const DcMention*m=NULL;int g=dc_slot(q,i);
        if(dc_pronoun_at(k,q,i))m=g==g1?m1:(g2&&g==g2?m2:NULL);
        const char*rep=NULL;
        if(i==q->aux&&q->sub_a!=SIZE_MAX&&q->sub_a<q->n){
            int sub=dc_ref(q->w+q->sub_a);
            const DcMention*sm=sub==g1?m1:(g2&&sub==g2?m2:NULL);
            if(sm)rep=dc_agree(w,(sm->type&DC_PLURAL)!=0);
        }
        if(loc&&((place&&dc_eq(w,"there"))||(!place&&dc_eq(w,"then")))){
            ok=cb_addn(&b,at,(size_t)(w->a-at));
            DcWord lw[4];size_t ln=dc_words(loc,lw,4);
            if(ok&&ln&&!dc_prep(lw))ok=cb_add(&b,place?"in ":"on ");
            if(ok)ok=cb_add(&b,loc);
            at=w->z;changed++;continue;
        }
        if(!m&&!rep)continue;
        ok=cb_addn(&b,at,(size_t)(w->a-at));
        if(ok&&rep)ok=cb_add(&b,rep);
        else if(ok){
            ok=cb_add(&b,m->text);
            if(ok&&dc_poss(w,i+1<q->n?q->w+i+1:NULL))ok=dc_poss_suffix(&b,m);
        }
        at=w->z;changed++;
    }
    if(ok&&changed)ok=cb_add(&b,at);
    if(ok&&changed)dc_candidate(c,n,&b,text,score);else free(b.s);
}
static int dc_score_mention(const DcDoc*d,const DcQuestion*q,const DcMention*m,int group,size_t at){
    int slot=group;
    group=dc_slot_type(group);
    int s=m->rank+dc_local_bonus(d,q,m->text);
    /* Same-gender/number subject and object are distinguishable through the
       corresponding source-bound prior roles, not through guessed identity. */
    if(slot>4){
        if(m->role_mask==DC_ROLE_OBJ)s+=13;
        if(m->role_mask==DC_ROLE_SUB)s-=12;
    }else if(at==q->sub_a&&q->pred!=SIZE_MAX){
        bool separate=false;for(size_t i=q->pred+1;i<q->n;i++)if(dc_slot(q,i)==slot+4)separate=true;
        if(separate){
            if(m->role_mask==DC_ROLE_SUB)s+=14;
            if(m->role_mask==DC_ROLE_OBJ)s-=14;
        }
    }
    if(group==3&&m->type&DC_PERSON&&!(m->type&DC_THING))s-=15;
    if((group==1||group==2)&&m->type&DC_PLACE)s-=10;
    if(at==q->sub_a&&m->explicit_role)s+=5;
    return s;
}
static void dc_pronoun_candidates(const Knowledge*k,const DcDoc*d,const DcQuestion*q,const char*text,DcMention*m,size_t nm,const char*loc,bool place,DcCandidate*c,size_t*n){
    size_t g_at[9]={0};bool groups[9]={0};size_t ng=0;
    for(size_t i=q->start;i<q->n;i++)if(dc_pronoun_at(k,q,i)){
        int g=dc_slot(q,i);if(!groups[g]){groups[g]=true;g_at[g]=i;ng++;}
    }
    int g1=0,g2=0;
    for(int g=1;g<=8;g++)if(groups[g]){if(!g1)g1=g;else if(!g2)g2=g;}
    if(!ng){if(loc)dc_bind(k,q,text,NULL,0,NULL,0,loc,place,c,n,65);return;}
    if(ng>2)return;
    size_t order[2][DC_M];size_t count[2]={0};
    int gg[2]={g1,g2};
    for(size_t x=0;x<ng;x++)for(size_t j=0;j<nm;j++)if(dc_group_compatible(gg[x],m+j)){
        int rank=dc_score_mention(d,q,m+j,gg[x],g_at[gg[x]]);size_t p=count[x];
        while(p&&dc_score_mention(d,q,m+order[x][p-1],gg[x],g_at[gg[x]])<rank){order[x][p]=order[x][p-1];p--;}
        order[x][p]=j;count[x]++;
    }
    if(!count[0]||(ng==2&&!count[1]))return;
    for(size_t a=0;a<count[0]&&a<5;a++){
        size_t i=order[0][a];int rank=dc_score_mention(d,q,m+i,g1,g_at[g1]);
        if(ng==1){
            if(loc)dc_bind(k,q,text,m+i,g1,NULL,0,loc,place,c,n,rank+3);
            dc_bind(k,q,text,m+i,g1,NULL,0,NULL,false,c,n,rank);
        }else for(size_t b=0;b<count[1]&&b<5;b++){
            size_t j=order[1][b];if(j==i)continue;
            int rank2=dc_score_mention(d,q,m+j,g2,g_at[g2]);
            dc_bind(k,q,text,m+i,g1,m+j,g2,loc,place,c,n,(rank+rank2)/2+4);
        }
    }
}
/* Predicate-local noun mentions: the source independently limits possible
 * actors. No character/sex inference from a name or global world knowledge. */
static size_t dc_nominal_end(const Knowledge*k,const DcWord*w,size_t a,size_t z){
    if(a>=z)return a;
    size_t i=a+(dc_det(w+a)?1:0);if(i>=z||!dc_content(w+i))return a;
    if(w[i].cap){
        size_t j=i+1;while(j<z&&j-i<5&&w[j].cap&&dc_content(w+j)&&!dc_gap(w+j-1,w+j,",;:!?()[]\""))j++;
        return j;
    }
    size_t j=i+1;
    while(j<z&&j-i<5&&dc_content(w+j)&&!dc_gap(w+j-1,w+j,",;:!?()[]\"")&&!dc_verb(k,w+j,LX_PAST|LX_THIRD|LX_ING|LX_BASE))j++;
    return j;
}
static void dc_sentence_mentions(const Knowledge*k,const DcDoc*d,size_t a,size_t z,int score,DcMention*m,size_t*n,bool primary){
    if(a>=z)return;
    const DcWord*w=d->w;
    for(size_t i=a;i<z&&*n<DC_M;i++){
        if(!dc_content(w+i)&&!dc_det(w+i))continue;
        bool subject=i==a||(i>a&&(dc_eq(w+i-1,"and")||dc_eq(w+i-1,"but")||dc_gap(w+i-1,w+i,",;")));
        bool named=w[i].cap&&!dc_det(w+i);
        if(!subject&&!named&&!dc_det(w+i))continue;
        size_t end=dc_nominal_end(k,w,i,z);if(end<=i||!dc_nominal(w,i,end))continue;
        unsigned type=0;
        if(i>a&&dc_prep(w+i-1)){
            if(dc_eq(w+i-1,"in")||dc_eq(w+i-1,"at")||dc_eq(w+i-1,"from")||dc_eq(w+i-1,"to"))type|=DC_PLACE;
        }
        int r=score+(subject&&primary?7:0)+(named?1:0)-(type&DC_PLACE?7:0);
        dc_mention_span(k,d,m,n,w,i,end,r,type,(subject&&primary)?DC_ROLE_SUB:0);
        if(end>i+1)i=end-1;
    }
}
static void dc_document_mentions(const Knowledge*k,const DcDoc*d,const DcQuestion*q,DcMention*m,size_t*n){
    bool has_ref=false,has_content=false;
    for(size_t i=q->start;i<q->n;i++){has_ref|=dc_pronoun_at(k,q,i);has_content|=dc_content(q->w+i);}
    if(!has_ref||!has_content||!d->n)return;
    size_t a=0,prev_a=0,prev_z=0,older_a=0,older_z=0;
    for(size_t z=1;z<=d->n&&*n<DC_M;z++){
        if(z<d->n&&d->w[z].sentence==d->w[a].sentence)continue;
        const DcWord*w=d->w;int count=0;
        bool pred=false;
        for(size_t i=q->start;i<q->n;i++){
            if(!dc_content(q->w+i))continue;
            bool matched=false;
            for(size_t j=a;j<z;j++){
                if(dc_same(q->w+i,w+j)||lexical_noun_equal(q->w[i].key,w[j].key)){
                    matched=true;break;
                }
                if(i==q->pred&&dc_match(k,q->w+i,w+j)){matched=true;break;}
            }
            if(matched){count++;pred|=i==q->pred;}
        }
        if(count>=2||pred){
            int score=43+(count>4?4:count)*4;
            dc_sentence_mentions(k,d,a,z,score,m,n,true);
            /* Explicit actor in the preceding source clause is relevant
             * only if the matched clause itself refers anaphorically. */
            bool anaphora=false;
            for(size_t j=a;j<z&&j<a+6;j++)if(dc_ref(w+j))anaphora=true;
            if(anaphora&&prev_z>prev_a){
                dc_sentence_mentions(k,d,prev_a,prev_z,score-3,m,n,true);
                if(dc_ref(w+prev_a)&&older_z>older_a)dc_sentence_mentions(k,d,older_a,older_z,score-7,m,n,true);
            }
        }
        older_a=prev_a;older_z=prev_z;prev_a=a;prev_z=z;a=z;
    }
}
static bool dc_role_only(const DcQuestion*q,const char**role,bool*negative){
    *role=NULL;*negative=false;size_t a=q->start,n=q->n;
    const DcWord*w=q->w;
    if(a>=n)return false;
    if(dc_eq(w+a,"in")&&a+2<n&&(dc_eq(w+a+1,"what")||dc_eq(w+a+1,"which"))&&dc_eq(w+a+2,"year")&&a+3==n){*role="When";return true;}
    if(dc_eq(w+a,"on")&&a+2<n&&(dc_eq(w+a+1,"what")||dc_eq(w+a+1,"which"))&&dc_eq(w+a+2,"day")&&a+3==n){*role="When";return true;}
    if(dc_eq(w+a,"at")&&a+2<n&&dc_eq(w+a+1,"what")&&dc_eq(w+a+2,"time")&&a+3==n){*role="When";return true;}
    if(dc_eq(w+a,"for")&&a+2<n&&dc_eq(w+a+1,"how")&&dc_eq(w+a+2,"long")&&a+3==n){*role="How long";return true;}
    if(!dc_wh(w+a))return false;
    if(dc_eq(w+a,"when"))*role="When";
    else if(dc_eq(w+a,"where"))*role="Where";
    else if(dc_eq(w+a,"why"))*role="Why";
    else if(dc_eq(w+a,"how"))*role="How";
    else if(dc_eq(w+a,"who"))*role="Who";
    else if(dc_eq(w+a,"what"))*role="What";
    else return false;
    if(n==a+1)return true;
    if(n==a+2&&(dc_eq(w+a+1,"so")||dc_eq(w+a+1,"then")||dc_eq(w+a+1,"exactly")))return true;
    if(n==a+2&&dc_eq(w+a,"why")&&dc_eq(w+a+1,"not")){*negative=true;return true;}
    if(dc_eq(w+a,"how")){
        if(dc_eq(w+a+1,"long"))*role="How long";
        else if(dc_eq(w+a+1,"many"))*role="How many";
        else if(dc_eq(w+a+1,"much"))*role="How much";
        else if(dc_eq(w+a+1,"old"))*role="How old";
        else if(dc_eq(w+a+1,"often"))*role="How often";
        else if(dc_eq(w+a+1,"far"))*role="How far";
        else return false;
        if(n==a+2)return true;
        if(n==a+4&&dc_eq(w+a+2,"of")&&dc_eq(w+a+3,"them"))return true;
        return false;
    }
    if(n>=a+4&&n<=a+6&&dc_aux(w+a+1)&&dc_ref(w+a+2)&&
       (dc_eq(w+a+3,"happen")||dc_eq(w+a+3,"occur")||dc_eq(w+a+3,"happened")||dc_eq(w+a+3,"occurred"))){
        return n==a+4||(n==a+5&&dc_filler(w+a+4));
    }
    return false;
}
static bool dc_prior_role_same(const DcQuestion*old,const char*role){
    const DcWord*w=old->w+old->start;
    char r[32]={0};size_t n=strlen(role);if(n>=sizeof r)return false;
    for(size_t i=0;i<n;i++)r[i]=(char)tolower((unsigned char)role[i]);
    return !strcmp(r,w->key);
}
static bool dc_answer_object(const DcDoc*d,const char*s){
    DcWord x[16];size_t n=dc_words(s,x,16);
    return dc_answer_valid(s)&&n&&n<16&&dc_nominal(x,0,n)&&dc_source(d,x,0,n);
}
static bool dc_append_answer(ChatBuf*b,const DcDoc*d,const char*answer){
    if(!dc_answer_object(d,answer))return false;
    char*s=dc_canonical(answer);if(!s)return false;
    bool ok=cb_add(b," ")&&cb_add(b,s);free(s);return ok;
}
static bool dc_count_noun(const DcDoc*d,const char*answer,const DcQuestion*old,const DcWord**w,size_t*a,size_t*z,DcWord*tmp){
    if(answer&&dc_answer_valid(answer)){
        size_t n=dc_words(answer,tmp,16);
        if(n&&n<16&&dc_source(d,tmp,0,n)){
            size_t x=0;while(x<n&&(dc_det(tmp+x)||isdigit((unsigned char)tmp[x].key[0])))x++;
            if(x<n&&lexical_nominal_plural(tmp[n-1].key)&&!dc_prep(tmp+x)&&dc_nominal(tmp,x,n)){
                *w=tmp;*a=x;*z=n;return true;
            }
        }
    }
    if(old->obj_a!=SIZE_MAX&&old->obj_z!=SIZE_MAX&&old->obj_z>old->obj_a){
        *w=old->w;*a=old->obj_a;*z=old->obj_z;
        while(*a<*z&&(dc_det(*w+*a)||isdigit((unsigned char)(*w+*a)->key[0])))++*a;
        return *a<*z&&lexical_nominal_plural((*w+*z-1)->key)&&dc_nominal(*w,*a,*z)&&dc_source(d,*w,*a,*z);
    }
    return false;
}
static void dc_ellipsis_role(const Knowledge*k,const DcDoc*d,const char*text,const DcQuestion*q,const DcQuestion*old,const char*answer,int prior_polar,DcCandidate*c,size_t*n){
    const char *role=NULL;bool negative=false;
    if(!dc_role_only(q,&role,&negative)||!old->n)return;
    bool count=!strcmp(role,"How many"),amount=!strcmp(role,"How much"),age=!strcmp(role,"How old");
    bool who=!strcmp(role,"Who"),what=!strcmp(role,"What");
    if(dc_prior_role_same(old,role))return;
    if(old->polar&&prior_polar<0){
        /* No event can be assigned a time, participant, location, amount
           or manner merely by converting a rejected proposition into a
           positive interrogative. A reason for the explicit negation is
           the one exception, and must itself retain the negative surface. */
        if(prior_polar==-2||strcmp(role,"Why"))return;
        for(size_t i=old->start;i<old->n;i++)
            if(dc_eq(old->w+i,"not")||dc_eq(old->w+i,"never")||strstr(old->w[i].key,"n't"))return;
        negative=true;
    }
    /* Adjective attribute queries have a separate entity slot. */
    if(age&&old->sub_a!=SIZE_MAX&&old->sub_z!=SIZE_MAX&&old->sub_a<old->sub_z){
        ChatBuf b={0};bool past=old->aux!=SIZE_MAX&&(dc_eq(old->w+old->aux,"did")||dc_eq(old->w+old->aux,"was")||dc_eq(old->w+old->aux,"were")||dc_eq(old->w+old->aux,"had"));
        bool ok=cb_fmt(&b,"How old %s ",past?"was":"is")&&dc_span_add(&b,old->w,old->sub_a,old->sub_z)&&dc_qmark(&b);
        if(ok)dc_candidate(c,n,&b,text,93);else free(b.s);return;
    }
    if(count||amount){
        DcWord tmp[16];const DcWord *w=NULL;size_t a=0,z=0;
        if(old->aux!=SIZE_MAX&&old->pred!=SIZE_MAX&&old->sub_a!=SIZE_MAX&&dc_count_noun(d,answer,old,&w,&a,&z,tmp)){
            ChatBuf b={0};bool ok=cb_fmt(&b,"%s ",role)&&dc_span_add(&b,w,a,z)&&cb_add(&b," ")&&
                dc_span_add(&b,old->w,old->aux,old->pred+1)&&dc_qmark(&b);
            if(ok)dc_candidate(c,n,&b,text,95);else free(b.s);
        }
        return;
    }
    if(old->sub_gap){
        if(!dc_answer_object(d,answer)||old->pred==SIZE_MAX)return;
        if(who||what)return;
        ChatBuf b={0};char lemma[80];bool ok=cb_fmt(&b,"%s ",role);
        if(old->aux!=SIZE_MAX){
            ok=ok&&dc_span_add(&b,old->w,old->aux,old->aux+1)&&cb_add(&b," ")&&cb_add(&b,answer)&&cb_add(&b," ")&&dc_span_add(&b,old->w,old->pred,old->n);
        }else if(dc_lemma(k,old->w+old->pred,LX_PAST,lemma)){
            ok=ok&&cb_fmt(&b,"did %s %s",answer,lemma);
            if(ok&&old->pred+1<old->n)ok=cb_add(&b," ")&&dc_span_add(&b,old->w,old->pred+1,old->n);
        }else if(dc_lemma(k,old->w+old->pred,LX_THIRD,lemma)||dc_lemma(k,old->w+old->pred,LX_BASE,lemma)){
            ok=ok&&cb_fmt(&b,"does %s %s",answer,lemma);
            if(ok&&old->pred+1<old->n)ok=cb_add(&b," ")&&dc_span_add(&b,old->w,old->pred+1,old->n);
        }else ok=false;
        if(ok&&dc_qmark(&b))dc_candidate(c,n,&b,text,95);else free(b.s);return;
    }
    if(old->aux==SIZE_MAX||old->sub_a==SIZE_MAX||old->sub_z==SIZE_MAX)return;
    if(who||what){
        /* A role switch deliberately removes the old object coordinate;
           it does not copy the old answer into the new requested slot. */
        if(old->pred==SIZE_MAX||!dc_do(old->w+old->aux))return;
        ChatBuf b={0};bool ok=cb_fmt(&b,"%s ",role)&&dc_span_add(&b,old->w,old->aux,old->pred+1)&&dc_qmark(&b);
        if(ok)dc_candidate(c,n,&b,text,88);else free(b.s);
        if(who&&!old->object_gap){
            char lemma[80],*surface=NULL;
            if(dc_lemma(k,old->w+old->pred,LX_BASE,lemma)&&lexical_realize(k,lemma,dc_eq(old->w+old->aux,"did")?LX_PAST:LX_THIRD,&surface)){
                ChatBuf a={0};ok=cb_fmt(&a,"Who %s",surface);
                if(ok&&old->pred+1<old->n)ok=cb_add(&a," ")&&dc_span_add(&a,old->w,old->pred+1,old->n);
                if(ok&&dc_qmark(&a))dc_candidate(c,n,&a,text,85);else free(a.s);free(surface);
            }
        }
        return;
    }
    ChatBuf b={0};bool ok=cb_fmt(&b,"%s ",role);
    bool old_action_gap=old->object_gap&&old->pred!=SIZE_MAX&&dc_eq(old->w+old->pred,"do")&&old->pred+1==old->n;
    if(old_action_gap&&dc_answer_valid(answer)){
        DcWord w[DC_Q];size_t an=dc_words(answer,w,DC_Q);char lemma[80];
        if(an&&an<DC_Q&&dc_source(d,w,0,an)&&dc_lemma(k,w,LX_BASE|LX_PAST|LX_THIRD|LX_ING,lemma)){
            ok=ok&&dc_span_add(&b,old->w,old->aux,old->pred)&&cb_fmt(&b," %s",lemma);
            if(ok&&an>1)ok=cb_add(&b," ")&&dc_span_add(&b,w,1,an);
        }else ok=false;
    }else{
        if(negative&&old->pred!=SIZE_MAX){
            ok=ok&&dc_span_add(&b,old->w,old->aux,old->pred)&&cb_add(&b," not ")&&dc_span_add(&b,old->w,old->pred,old->n);
        }else ok=ok&&dc_span_add(&b,old->w,old->aux,old->n);
        if(ok&&old->object_gap&&old->obj_a>=old->obj_z&&old->pred!=SIZE_MAX&&!old_action_gap)
            ok=dc_append_answer(&b,d,answer);
        if(ok&&old->adj&&dc_answer_valid(answer)&&dc_source_text(d,answer)&&
            (dc_eq(old->w+old->start,"where")||dc_eq(old->w+old->start,"when"))){
            DcWord a[16];size_t na=dc_words(answer,a,16);
            if(na&&na<16){ok=cb_add(&b," ");if(ok&&!dc_prep(a))ok=cb_add(&b,dc_eq(old->w+old->start,"where")?"in ":"on ");if(ok)ok=cb_add(&b,answer);}
        }
    }
    if(ok&&dc_qmark(&b))dc_candidate(c,n,&b,text,94);else free(b.s);
}
static bool dc_parallel_prefix(const DcQuestion*q,size_t*a){
    const DcWord*w=q->w;size_t i=q->start;
    bool intro=i>0;
    if(i+1<q->n&&(dc_eq(w+i,"what")||dc_eq(w+i,"how"))&&dc_eq(w+i+1,"about")){intro=true;i+=2;}
    if(!intro||i>=q->n)return false;
    *a=i;return true;
}
static void dc_parallel(const Knowledge*k,const DcDoc*d,const char*text,const DcQuestion*q,const DcQuestion*old,const char*answer,DcCandidate*c,size_t*n){
    size_t a;if(!dc_parallel_prefix(q,&a)||q->n-a>10||!old->n)return;
    const DcWord*w=q->w;
    if(dc_wh(w+a)||dc_aux(w+a))return;
    /* A coordinate such as "And in Paris?" retains the event, replacing
       only its explicitly specified place/time prepositional condition. */
    if(dc_prep(w+a)&&a+1<q->n&&dc_source(d,w,a+1,q->n)&&old->aux!=SIZE_MAX){
        size_t end=old->n;
        if(old->pred!=SIZE_MAX)for(size_t i=old->pred+1;i<old->n;i++)if(dc_prep(old->w+i)){end=i;break;}
        ChatBuf b={0};bool ok=dc_span_add(&b,old->w,old->start,end)&&cb_add(&b," ")&&dc_span_add(&b,w,a,q->n)&&dc_qmark(&b);
        if(ok)dc_candidate(c,n,&b,text,90);else free(b.s);return;
    }
    if(!dc_nominal(w,a,q->n)||!dc_source(d,w,a,q->n))return;
    char*s=dc_slice(w,a,q->n);if(!s)return;
    char*term=dc_canonical(s);free(s);if(!term)return;
    unsigned type=dc_type(k,w,a,q->n);
    /* A named alternative to a previously requested subject supplies the
       formerly open actor slot. Preserve the proposition and ask whether
       this new actor participates; do not replace the old object. */
    if(old->sub_gap&&old->pred!=SIZE_MAX&&dc_answer_object(d,answer)){
        DcWord prior[16];size_t na=dc_words(answer,prior,16);
        unsigned oldtype=dc_type(k,prior,0,na)|(unsigned)dc_role_hint(old);
        if((type&oldtype&(DC_PERSON|DC_THING))!=0){
            ChatBuf b={0};bool ok=true;char lemma[80];
            if(old->aux!=SIZE_MAX){
                const char*aux=dc_agree(old->w+old->aux,(type&DC_PLURAL)!=0);
                ok=aux?cb_add(&b,aux):dc_span_add(&b,old->w,old->aux,old->aux+1);
                if(ok)ok=cb_fmt(&b," %s ",term)&&dc_span_add(&b,old->w,old->pred,old->n);
            }else if(dc_lemma(k,old->w+old->pred,LX_PAST,lemma))ok=cb_fmt(&b,"Did %s %s",term,lemma);
            else if(dc_lemma(k,old->w+old->pred,LX_THIRD|LX_BASE,lemma))ok=cb_fmt(&b,"%s %s %s",type&DC_PLURAL?"Do":"Does",term,lemma);
            else ok=false;
            if(ok&&old->aux==SIZE_MAX&&old->pred+1<old->n)
                ok=cb_add(&b," ")&&dc_span_add(&b,old->w,old->pred+1,old->n);
            if(ok&&dc_qmark(&b))dc_candidate(c,n,&b,text,91);else free(b.s);
        }
        free(term);return;
    }
    if(old->sub_a!=SIZE_MAX&&old->sub_z>old->sub_a&&old->aux!=SIZE_MAX){
        ChatBuf b={0};bool ok=true;
        const char*aux=dc_agree(old->w+old->aux,(type&DC_PLURAL)!=0);
        if(old->aux>old->start)ok=dc_span_add(&b,old->w,old->start,old->aux)&&cb_add(&b," ");
        if(ok)ok=aux?cb_add(&b,aux):dc_span_add(&b,old->w,old->aux,old->aux+1);
        if(ok)ok=cb_add(&b," ")&&cb_add(&b,term);
        if(ok&&old->sub_z<old->n)ok=cb_add(&b," ")&&dc_span_add(&b,old->w,old->sub_z,old->n);
        int score=87;unsigned oldtype=dc_type(k,old->w,old->sub_a,old->sub_z);
        if((type&DC_PERSON)&&(oldtype&DC_PERSON))score+=8;
        if((type&DC_THING)&&(oldtype&DC_THING))score+=3;
        if(ok&&dc_qmark(&b))dc_candidate(c,n,&b,text,score);else free(b.s);
    }
    if(old->obj_a!=SIZE_MAX&&old->obj_z!=SIZE_MAX&&old->obj_z>old->obj_a){
        ChatBuf b={0};bool ok=dc_span_add(&b,old->w,old->start,old->obj_a)&&cb_fmt(&b," %s",term);
        if(ok&&old->obj_z<old->n)ok=cb_add(&b," ")&&dc_span_add(&b,old->w,old->obj_z,old->n);
        unsigned t=dc_type(k,old->w,old->obj_a,old->obj_z);
        int score=83;if(type&t&DC_PERSON)score+=7;if(type&t&DC_THING)score+=5;
        if(ok&&dc_qmark(&b))dc_candidate(c,n,&b,text,score);else free(b.s);
    }
    free(term);
}
static void dc_polar_fragment(const DcDoc*d,const char*text,const DcQuestion*q,const DcQuestion*old,const char*answer,DcCandidate*c,size_t*n){
    if(!q->polar||q->sub_a==SIZE_MAX||q->sub_z!=q->n||q->pred!=SIZE_MAX||old->pred==SIZE_MAX||old->pred>=old->n)return;
    if(q->n-q->sub_a>8)return;
    ChatBuf b={0};bool ok=dc_span_add(&b,q->w,q->start,q->n)&&cb_add(&b," ")&&dc_span_add(&b,old->w,old->pred,old->n);
    if(ok&&old->object_gap&&old->obj_a>=old->obj_z)ok=dc_append_answer(&b,d,answer);
    if(ok&&dc_qmark(&b))dc_candidate(c,n,&b,text,86);else free(b.s);
}
static void dc_choice_fragment(const DcDoc*d,const char*text,const DcQuestion*q,const DcQuestion*old,DcCandidate*c,size_t*n){
    size_t a=q->start,z=q->n;
    if(a>=z||dc_wh(q->w+a)||dc_aux(q->w+a)||old->pred==SIZE_MAX||old->obj_a==SIZE_MAX||old->obj_a>old->n)return;
    size_t split=z;for(size_t i=a+1;i+1<z;i++)if(dc_eq(q->w+i,"or")){split=i;break;}
    if(split==z||!dc_source(d,q->w,a,split)||!dc_source(d,q->w,split+1,z))return;
    if(old->aux==SIZE_MAX)return;
    ChatBuf b={0};bool ok=dc_span_add(&b,old->w,old->aux,old->obj_a)&&cb_add(&b," ")&&dc_span_add(&b,q->w,a,z)&&dc_qmark(&b);
    if(ok)dc_candidate(c,n,&b,text,92);else free(b.s);
}
static void dc_attribute_fragment(const DcQuestion*q,const char*text,DcMention*m,size_t nm,DcCandidate*c,size_t*n){
    size_t a=q->start,z=q->n;const DcWord*w=q->w;
    if(a>=z||z-a>3)return;
    if(dc_eq(w+a,"what")||dc_eq(w+a,"which"))a++;
    if(a>=z)return;
    static const char*const attrs[]={"name","age","color","colour","size","height","weight","length","width","job","occupation","address","nationality","birthday","birthplace","price","cost","temperature","shape","material",NULL};
    if(z-a!=1||!dc_in(w+a,attrs))return;
    for(size_t i=0;i<nm;i++){
        if(!m[i].explicit_role||m[i].rank<70)continue;
        ChatBuf b={0};bool ok=cb_fmt(&b,"What is %s",m[i].text)&&dc_poss_suffix(&b,m+i)&&cb_add(&b," ")&&dc_span_add(&b,w,a,z)&&dc_qmark(&b);
        if(ok)dc_candidate(c,n,&b,text,m[i].rank+1);else free(b.s);
    }
}
static void dc_determiner_reference(const Knowledge*k,const DcDoc*d,const DcQuestion*q,const char*text,DcMention*m,size_t nm,DcCandidate*c,size_t*n){
    const DcWord*w=q->w;
    for(size_t a=q->start;a+1<q->n;a++){
        if(!dc_eq(w+a,"this")&&!dc_eq(w+a,"that")&&!dc_eq(w+a,"these")&&!dc_eq(w+a,"those")&&!dc_eq(w+a,"the"))continue;
        size_t z=a+1;while(z<q->n&&z-a<5&&dc_content(w+z)&&!dc_verb(k,w+z,LX_PAST|LX_THIRD|LX_BASE|LX_ING))z++;
        if(z<=a+1)continue;
        if(dc_eq(w+a,"the")&&dc_source(d,w,a,z))continue; /* explicit phrase is already independent */
        for(size_t j=0;j<nm;j++){
            if(!m[j].explicit_role)continue;
            DcWord v[16];size_t nv=dc_words(m[j].text,v,16);
            if(!nv||nv==16)continue;
            bool match=dc_match(k,w+z-1,v+nv-1);
            if(!match&&k->lexicon){
                LexClassResult cl=LEX_UNOBSERVED;
                if(lexicon_classify(k->lexicon,v[nv-1].key,w[z-1].key,&cl,NULL)&&cl==LEX_CONFIRMED)match=true;
            }
            if(!match&&dc_eq(w+z-1,"one"))match=true;
            if(!match)continue;
            ChatBuf b={0};bool ok=cb_addn(&b,text,(size_t)(w[a].a-text))&&cb_add(&b,m[j].text)&&cb_add(&b,w[z-1].z);
            if(ok)dc_candidate(c,n,&b,text,m[j].rank+4);else free(b.s);
        }
    }
}
static void dc_previous_mentions(const Knowledge*k,const DcDoc*d,const ReadIndex*index,const DcQuestion*old,const char*answer,DcMention*m,size_t*n){
    int hint=old->n?dc_role_hint(old):0;
    if(answer)dc_add_mention(k,d,m,n,answer,(hint==DC_PERSON||old->object_gap)?100:83,
        (unsigned)hint,old->sub_gap?DC_ROLE_SUB:old->object_gap?DC_ROLE_OBJ:DC_ROLE_BOTH);
    if(old->sub_a!=SIZE_MAX&&old->sub_z!=SIZE_MAX)
        dc_mention_span(k,d,m,n,old->w,old->sub_a,old->sub_z,96,0,DC_ROLE_SUB);
    if(old->obj_a!=SIZE_MAX&&old->obj_z!=SIZE_MAX)
        dc_mention_span(k,d,m,n,old->w,old->obj_a,old->obj_z,89,0,DC_ROLE_OBJ);
    dc_add_mention(k,d,m,n,index->question_focus,90,0,DC_ROLE_BOTH);
    dc_add_mention(k,d,m,n,index->focus,77,0,DC_ROLE_BOTH);
    dc_add_mention(k,d,m,n,index->antecedent,75,0,DC_ROLE_BOTH);
    for(size_t i=old->start+1;i<old->n&&*n<DC_M;i++){
        if(!old->w[i].cap||!dc_content(old->w+i))continue;
        size_t j=i+1;while(j<old->n&&j-i<5&&old->w[j].cap&&dc_content(old->w+j))j++;
        dc_mention_span(k,d,m,n,old->w,i,j,81,0,DC_ROLE_BOTH);i=j-1;
    }
    size_t seen=0;
    for(size_t i=index->accepted.n;i>0&&seen<6;i--){
        const ResultItem*r=index->accepted.items+i-1;
        if(r->kind!=RESULT_SOURCE_ANSWER||!r->supplied||!r->subject||!r->document||!r->value||!dc_answer_valid(r->value))continue;
        if(dc_prior_equal(index->recent_question,r->subject))continue;
        seen++;
        DcQuestion prev={0};if(!dc_parse(k,d,r->subject,&prev))continue;
        int rank=71-(int)seen*3;
        dc_add_mention(k,d,m,n,r->value,rank,(unsigned)dc_role_hint(&prev),false);
        if(prev.sub_a!=SIZE_MAX&&prev.sub_z!=SIZE_MAX)
            dc_mention_span(k,d,m,n,prev.w,prev.sub_a,prev.sub_z,rank-2,0,false);
    }
}
/* An unanswered prior question with multiple compatible participants
   remains ambiguous, even if only one participant can be found in the
   document. Filtering inaccessible entities must not resolve identity. */
static bool dc_competing_prior(const Knowledge*k,const DcQuestion*q,const DcQuestion*old){
    unsigned groups=0;
    for(size_t i=q->start;i<q->n;i++)if(dc_pronoun_at(k,q,i))
        groups|=1u<<(unsigned)dc_ref(q->w+i);
    if(!groups)return false;
    DcSpan spans[18];size_t n=0;
    if(old->sub_a!=SIZE_MAX&&old->sub_z!=SIZE_MAX&&dc_nominal(old->w,old->sub_a,old->sub_z))
        spans[n++]=(DcSpan){old->sub_a,old->sub_z};
    if(old->obj_a!=SIZE_MAX&&old->obj_z!=SIZE_MAX&&dc_nominal(old->w,old->obj_a,old->obj_z))
        spans[n++]=(DcSpan){old->obj_a,old->obj_z};
    /* Explicit additional recipients, destinations, companions and other
       nominal complements are still possible discourse referents. */
    if(old->pred!=SIZE_MAX)for(size_t i=old->pred+1;i+1<old->n&&n<18;i++){
        if(!dc_prep(old->w+i)&&!dc_eq(old->w+i,"and"))continue;
        size_t a=i+1,z=dc_nominal_end(k,old->w,a,old->n);
        if(z>a&&dc_nominal(old->w,a,z)){
            bool embedded=false;
            for(size_t j=0;j<n;j++)if(a>=spans[j].a&&z<=spans[j].z)embedded=true;
            if(!embedded)spans[n++]=(DcSpan){a,z};
        }
    }
    for(int g=1;g<=4;g++)if(groups&(1u<<(unsigned)g)){
        size_t first=SIZE_MAX;
        for(size_t i=0;i<n;i++){
            unsigned type=dc_type(k,old->w,spans[i].a,spans[i].z);
            DcMention m={0};m.type=type;
            if(!dc_group_compatible(g,&m))continue;
            if(first==SIZE_MAX){first=i;continue;}
            size_t a=spans[first].a,b=spans[i].a;
            while(a<spans[first].z&&dc_det(old->w+a))a++;
            while(b<spans[i].z&&dc_det(old->w+b))b++;
            bool same=spans[first].z-a==spans[i].z-b;
            for(size_t j=0;same&&j<spans[first].z-a;j++)same=dc_same(old->w+a+j,old->w+b+j);
            if(!same)return true;
        }
    }
    return false;
}
static int dc_sort(const void*a,const void*b){
    const DcCandidate*x=a,*y=b;return y->rank-x->rank;
}
/* Return a bounded, ranked set of semantic alternatives. Equal rank does
 * not itself resolve a reference; every proposed surface is rechecked. */
size_t reading_discourse_alternatives(const Knowledge*k,const char*body,const ReadIndex*index,const char*question,char**out,size_t cap){
    if(!k||!body||!index||!question||!out||!cap)return 0;
    DcDoc d={0};if(!dc_doc(&d,body)){free(d.w);return 0;}
    DcQuestion q={0},old={0};if(!dc_parse(k,&d,question,&q)){free(d.w);return 0;}
    bool have_old=index->recent_question&&dc_parse(k,&d,index->recent_question,&old);
    DcCandidate c[DC_C]={0};size_t nc=0;DcMention m[DC_M]={0};size_t nm=0;
    const char*answer=have_old?dc_answer(index):NULL;
    int prior_polar=have_old&&old.polar?dc_prior_polar(index):0;
    bool prior_unanswered=have_old&&!answer&&!prior_polar;
    bool ambiguous=prior_unanswered&&dc_competing_prior(k,&q,&old);
    dc_previous_mentions(k,&d,index,&old,answer,m,&nm);
    dc_document_mentions(k,&d,&q,m,&nm);
    if(have_old){
        dc_ellipsis_role(k,&d,question,&q,&old,answer,prior_polar,c,&nc);
        dc_parallel(k,&d,question,&q,&old,answer,c,&nc);
        dc_polar_fragment(&d,question,&q,&old,answer,c,&nc);
        dc_choice_fragment(&d,question,&q,&old,c,&nc);
    }
    dc_attribute_fragment(&q,question,m,nm,c,&nc);
    dc_determiner_reference(k,&d,&q,question,m,nm,c,&nc);
    bool place=have_old&&dc_eq(old.w+old.start,"where");
    bool time=have_old&&dc_eq(old.w+old.start,"when");
    const char*loc=(place||time)&&dc_answer_valid(answer)&&dc_source_text(&d,answer)?answer:NULL;
    const char *ignored_role=NULL;bool ignored_negative=false;
    bool fragment=have_old&&(dc_role_only(&q,&ignored_role,&ignored_negative)||
        (q.polar&&q.pred==SIZE_MAX));
    if(!ambiguous&&(!fragment||!nc))dc_pronoun_candidates(k,&d,&q,question,m,nm,loc,place,c,&nc);
    /* Compose the two transformations (e.g. a temporal fragment followed
       by a pronominal actor) instead of choosing a fixed expansion order. */
    size_t base=nc;
    for(size_t i=0;i<base&&i<12;i++){
        char *surface=chat_dup(c[i].s);if(!surface)continue;
        DcQuestion bound={0};
        if(dc_parse(k,&d,surface,&bound)){
            bool ref=false;for(size_t j=bound.start;j<bound.n;j++)if(dc_pronoun_at(k,&bound,j))ref=true;
            if(ref&&!(prior_unanswered&&dc_competing_prior(k,&bound,&old)))
                dc_pronoun_candidates(k,&d,&bound,surface,m,nm,loc,place,c,&nc);
        }
        free(surface);
    }
    for(size_t i=0;i<nm;i++)free(m[i].text);
    free(d.w);qsort(c,nc,sizeof*c,dc_sort);
    size_t used=0;
    for(size_t i=0;i<nc;i++){
        /* Retain near-rank competing bindings, but do not allow a distant
         * document mention to compete with a locally identified role. */
        if(used<cap&&(i==0||c[0].rank-c[i].rank<=18)){out[used++]=c[i].s;}
        else free(c[i].s);
    }
    return used;
}
