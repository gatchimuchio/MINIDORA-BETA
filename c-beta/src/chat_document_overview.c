/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 文書全域の意味抽出。明示メタデータ、列挙、文書主題、時空間の
 * 座標を区別する。候補および原文根拠だけを既存判断入口へ返す。 */
#define DO_WORD 64u
#define DO_LIMIT 24000u
#define DO_SENT_LIMIT 4096u
#define DO_ACTOR_LIMIT 256u
typedef struct {const char *a,*z;char key[DO_WORD];bool upper;} DOWord;
typedef struct {size_t a,z;} DOSpan;
typedef struct {DOWord *w;size_t n,cap;DOSpan *s;size_t ns,sc;} DODoc;
typedef struct {DOSpan answer,proof;bool have,conflict;} DOSingle;
typedef enum {DO_NONE,DO_TOPIC,DO_PERSON,DO_ANIMAL,DO_TITLE,DO_AUTHOR,DO_PLACE,DO_TIME,DO_LIST,DO_DESCRIBE} DOType;
typedef struct {DOType kind;DOWord w[100];size_t n,term_a,term_z;unsigned count;} DOQuery;

static bool do_wordchar(unsigned char c){return isalnum(c)!=0||c>=128;}
static bool do_next(const char **p,DOWord *w){
    const char*a=*p;while(*a&&!do_wordchar((unsigned char)*a))a++;
    if(!*a){*p=a;return false;}
    size_t n=0;const char*z=a;
    while(do_wordchar((unsigned char)*z)||((*z=='\''||*z=='-')&&do_wordchar((unsigned char)z[1]))){
        if(n+1<sizeof w->key)w->key[n++]=(char)tolower((unsigned char)*z);
        z++;
    }
    w->key[n]=0;w->a=a;w->z=z;w->upper=isupper((unsigned char)*a)!=0;*p=z;return true;
}
static bool do_is(const DOWord *w,const char*s){return strcmp(w->key,s)==0;}
static bool do_one(const DOWord*w,const char *const *s){for(;*s;s++)if(do_is(w,*s))return true;return false;}
static bool do_gap(const DOWord*a,const DOWord*b,const char*marks){for(const char*p=a->z;p<b->a;p++)if(strchr(marks,*p))return true;return false;}
static bool do_boundary(const DOWord *a,const DOWord*b){
    static const char*const abbrev[]={"mr","mrs","ms","dr","prof","st","sr","jr",NULL};
    return do_gap(a,b,"!?\n\r;")||(do_gap(a,b,".")&&!do_one(a,abbrev)&&strlen(a->key)>1);
}
static bool do_sentence(DODoc*d,size_t a,size_t z){
    if(a>=z)return true;
    if(d->ns>=DO_SENT_LIMIT)return false;
    if(d->ns>=d->sc){size_t cap=d->sc?d->sc*2:32;DOSpan*p=realloc(d->s,cap*sizeof(*p));if(!p)return false;d->s=p;d->sc=cap;}
    d->s[d->ns++]=(DOSpan){a,z};return true;
}
static bool do_document(const char*body,DODoc*d){
    const char*p=body;DOWord w;size_t a=0;
    while(do_next(&p,&w)){
        if(d->n>=DO_LIMIT)return false;
        if(d->n==d->cap){size_t cap=d->cap?d->cap*2:128;DOWord*v=realloc(d->w,cap*sizeof(*v));if(!v)return false;d->w=v;d->cap=cap;}
        if(d->n&&do_boundary(d->w+d->n-1,&w)){if(!do_sentence(d,a,d->n))return false;a=d->n;}
        d->w[d->n++]=w;
    }
    return do_sentence(d,a,d->n);
}
static bool do_contains(const DOWord*w,size_t n,const char*s){for(size_t i=0;i<n;i++)if(do_is(w+i,s))return true;return false;}
static bool do_determiner(const DOWord*w){static const char*const s[]={"a","an","the","some","any","this","that","these","those",NULL};return do_one(w,s);}
static bool do_pron(const DOWord*w){static const char*const s[]={"he","she","they","it","i","we","you","him","her","them","us","his","its","their","my","our","your","who","what","which","someone","something","there","here","one",NULL};return do_one(w,s);}
static bool do_aux(const DOWord*w){static const char*const s[]={"is","are","was","were","am","be","been","being","have","has","had","do","does","did","will","would","shall","should","can","could","may","might","must",NULL};return do_one(w,s);}
static bool do_intro(const DOWord*w){static const char*const s[]={"in","on","at","during","after","before","once","when","while","if","because","as","although","despite","with","through","for","one","then","later","finally","yesterday","today","first","last",NULL};return do_one(w,s);}
static bool do_rel(const DOWord*w){static const char*const s[]={"and","or","but","of","in","on","at","to","from","for","with","about","because","as","near","by","that","who","which","when","where","while","whose",NULL};return do_one(w,s);}
static bool do_docword(const DOWord*w){static const char*const s[]={"story","article","passage","text","book","novel","poem","tale","document","report","paragraph","narrative","piece","essay","section","account","chapter","reading",NULL};return do_one(w,s);}
static bool do_personword(const DOWord*w){static const char*const s[]={"character","person","protagonist","hero","heroine","participant","speaker","narrator",NULL};return do_one(w,s);}
static bool do_meta(const DOWord*w){static const char*const s[]={"main","central","primary","principal","leading","chief","overall","mostly","mainly","primarily","chiefly",NULL};return do_one(w,s);}
static bool do_verb(const Knowledge*k,const DOWord*w){
    if(do_aux(w))return true;
    if(do_rel(w)||do_determiner(w)||do_pron(w)||w->upper||isdigit((unsigned char)w->key[0]))return false;
    size_t n=strlen(w->key);
    if(n>3&&(!strcmp(w->key+n-2,"ed")||!strcmp(w->key+n-3,"ing")))return true;
    return k&&k->lexicon&&lexical_verb_known(k,w->key,LX_THIRD|LX_PAST|LX_PART);
}
static unsigned do_number(const DOWord*w){
    static const char*const names[]={"","one","two","three","four","five","six","seven","eight","nine","ten"};
    for(unsigned i=1;i<sizeof names/sizeof *names;i++)if(do_is(w,names[i]))return i;
    if(isdigit((unsigned char)w->key[0])){char*end=NULL;unsigned long x=strtoul(w->key,&end,10);if(end&&!*end&&x<=30)return (unsigned)x;}
    return 0;
}
static DOQuery do_query(const char*q){
    DOQuery r={0};const char*p=q;
    while(r.n<100&&do_next(&p,r.w+r.n))r.n++;
    if(!r.n)return r;
    DOWord *w=r.w;size_t n=r.n;
    if(do_is(w,"and")&&n>1){memmove(w,w+1,(--n)*sizeof *w);r.n=n;}
    bool doc=false,main=false,person=false,animal=false,about=false,setting=false,author=false,title=false,where=false,when=false;
    for(size_t i=0;i<n;i++){
        doc|=do_docword(w+i);main|=do_meta(w+i);person|=do_personword(w+i);
        animal|=do_is(w+i,"animal");about|=do_is(w+i,"about")||do_is(w+i,"topic")||do_is(w+i,"subject")||do_is(w+i,"theme")||do_is(w+i,"focus");
        setting|=do_is(w+i,"setting")||do_is(w+i,"set")||(do_is(w+i,"take")&&i+1<n&&do_is(w+i+1,"place"));
        author|=do_is(w+i,"author")||do_is(w+i,"writer")||do_is(w+i,"wrote")||do_is(w+i,"written")||do_is(w+i,"write")||do_is(w+i,"composed");
        title|=do_is(w+i,"title")||do_is(w+i,"headline");
        where|=do_is(w+i,"where")||do_is(w+i,"location")||(i==1&&do_is(w+i,"place"));
        when|=do_is(w+i,"when")||do_is(w+i,"date")||do_is(w+i,"year")||do_is(w+i,"time")||do_is(w+i,"period");
    }
    bool who=do_is(w,"who")||do_is(w,"whom");
    bool what=do_is(w,"what")||do_is(w,"which");
    bool ask=who||what||do_is(w,"where")||do_is(w,"when")||do_is(w,"name")||do_is(w,"list")||do_is(w,"describe");
    if(!ask)return r;
    /* A document-level marker is required, rather than using this provider
       for local event or named-object questions. */
    if((who||what)&&author&&(doc||(n<=4&&(do_contains(w,n,"this")||do_contains(w,n,"author")||do_contains(w,n,"writer"))))){r.kind=DO_AUTHOR;return r;}
    if(what&&title&&(doc||n<=5)){r.kind=DO_TITLE;return r;}
    if(what&&doc&&n<=11&&(do_contains(w,n,"called")||do_contains(w,n,"named")||do_contains(w,n,"name"))){r.kind=DO_TITLE;return r;}
    if(doc&&(where||when||setting)&&n<=13&&
       (setting||do_contains(w,n,"occur")||do_contains(w,n,"happen")||do_contains(w,n,"happened")||
        do_contains(w,n,"takes")||do_contains(w,n,"published")||do_contains(w,n,"place"))){
        r.kind=when&&!where?DO_TIME:DO_PLACE;return r;
    }
    if((who||what)&&n<=14&&((doc&&(about||main||person))||(main&&person))){
        /* Distinguish "What did the main character..." from a request for
           identity: identity queries contain no arbitrary action verb. */
        bool extra=false;
        for(size_t i=1;i<n;i++){
            if(do_aux(w+i)||do_docword(w+i)||do_meta(w+i)||do_personword(w+i)||do_rel(w+i)||do_determiner(w+i)||do_pron(w+i)||
              do_is(w+i,"topic")||do_is(w+i,"theme")||do_is(w+i,"subject")||do_is(w+i,"focus")||do_is(w+i,"animal")||
              do_is(w+i,"idea")||do_is(w+i,"most")||do_is(w+i,"kind")||do_is(w+i,"type"))continue;
            extra=true;
        }
        if(!extra&&(about||person||main)){r.kind=animal?DO_ANIMAL:who||person?DO_PERSON:DO_TOPIC;return r;}
    }
    if(do_is(w,"describe")&&n>1&&n<=12){r.term_a=1;r.term_z=n;}
    else if(what&&n>=4&&do_is(w+1,"was")&&do_is(w+n-1,"like")){r.term_a=2;r.term_z=n-1;}
    else if(what&&n>=4&&do_is(w+1,"is")&&do_is(w+n-1,"like")){r.term_a=2;r.term_z=n-1;}
    if(r.term_z>r.term_a){
        while(r.term_a<r.term_z&&do_determiner(w+r.term_a))r.term_a++;
        if(r.term_z>r.term_a&&!do_pron(w+r.term_a))r.kind=DO_DESCRIBE;
        return r;
    }
    if((what&&n>=4&&do_is(w+1,"are"))||do_is(w,"list")||do_is(w,"name")){
        size_t a=what?2:1;
        if(a<n&&do_determiner(w+a))a++;
        if(a<n&&(r.count=do_number(w+a)))a++;
        if(a<n&&do_is(w+a,"different"))a++;
        size_t z=a;while(z<n&&!do_rel(w+z)&&!do_aux(w+z)&&!do_pron(w+z))z++;
        if(z>a&&z-a<=5&&!do_docword(w+z-1)&&
           (r.count||lexical_nominal_plural(w[z-1].key))){
            /* Subject constraints are retained, not thrown away. The
               simple list relation covers noun group followed by an
               optional document scope, not a location/person qualifier. */
            bool suffix=z==n;
            if(!suffix&&z+2<n&&(do_is(w+z,"in")||do_is(w+z,"mentioned"))){
                size_t j=z;for(;j<n;j++)if(do_docword(w+j)){suffix=j==n-1;break;}
            }
            if(suffix){r.kind=DO_LIST;r.term_a=a;r.term_z=z;}
        }
    }
    return r;
}
static bool do_same_span(const DODoc*d,DOSpan a,DOSpan b){
    if(a.z-a.a!=b.z-b.a)return false;
    while(a.a<a.z){if(strcmp(d->w[a.a++].key,d->w[b.a++].key))return false;}
    return true;
}
static void do_candidate(const DODoc*d,DOSingle*r,DOSpan answer,DOSpan proof){
    if(answer.a>=answer.z)return;
    if(r->have&&!do_same_span(d,r->answer,answer)){r->conflict=true;return;}
    if(!r->have){r->have=true;r->answer=answer;r->proof=proof;}
}
static bool do_evidence(Evidence*e,const char*a,const char*z,const char*p,const char*pz,const char*kind){
    while(a<z&&isspace((unsigned char)*a))a++;
    while(z>a&&isspace((unsigned char)z[-1]))z--;
    if(a>=z||z-a>1400||p>=pz||pz-p>8192)return true;
    char*value=chat_slice(a,(size_t)(z-a)),*proof=chat_slice(p,(size_t)(pz-p));
    bool ok=value&&proof&&evidence_add(e,value,"提示資料の文書全域意味座標",proof,kind);
    free(value);free(proof);return ok;
}
static bool do_single(const DODoc*d,const DOSingle*r,Evidence*e,const char*kind){
    if(!r->have||r->conflict)return true;
    return do_evidence(e,d->w[r->answer.a].a,d->w[r->answer.z-1].z,d->w[r->proof.a].a,d->w[r->proof.z-1].z,kind);
}
static bool do_prefix(const char*p,const char*z,const char*s){
    size_t n=strlen(s);if((size_t)(z-p)<n)return false;
    for(size_t i=0;i<n;i++)if(tolower((unsigned char)p[i])!=tolower((unsigned char)s[i]))return false;
    return true;
}
static bool do_metadata(const char*body,DOType kind,Evidence*e){
    static const char *const title[]={"title:","headline:","タイトル:","タイトル：","題名:","題名：",NULL};
    static const char *const author[]={"author:","written by:","written by ","by:","by ","authors:","著者:","著者：","筆者:","筆者：",NULL};
    const char *const*labels=kind==DO_TITLE?title:author;
    const char *p=body,*chosen=NULL,*chosen_z=NULL,*proof=NULL,*proof_z=NULL;
    size_t lines=0;
    while(*p&&lines<8){
        const char*z=strchr(p,'\n');if(!z)z=p+strlen(p);
        const char*a=p;while(a<z&&isspace((unsigned char)*a))a++;
        const char*end=z;while(end>a&&isspace((unsigned char)end[-1]))end--;
        if(a<end)lines++;
        for(size_t i=0;labels[i];i++)if(do_prefix(a,end,labels[i])){
            const char*v=a+strlen(labels[i]);while(v<end&&isspace((unsigned char)*v))v++;
            if(v>=end||end-v>200)continue;
            /* A plain "By ..." is a byline only at the head of a
               document and in isolation, not an arbitrary clause. */
            if(!strcmp(labels[i],"by ")&&
                (lines>3||memchr(v,',',(size_t)(end-v))||memchr(v,';',(size_t)(end-v))))continue;
            unsigned words=0;const char*tmp=v;DOWord w;bool suitable=true;
            while(tmp<end&&do_next(&tmp,&w)&&w.a<end){
                words++;
                if(!strcmp(labels[i],"by ")&&!w.upper&&!do_is(&w,"and")&&!do_is(&w,"de")&&!do_is(&w,"van"))suitable=false;
            }
            if(!suitable||!words||words>25)continue;
            if(chosen&&((end-v!=chosen_z-chosen)||strncmp(chosen,v,(size_t)(end-v))))return true;
            chosen=v;chosen_z=end;proof=a;proof_z=end;
        }
        if(!*z)break;
        p=z+1;
    }
    if(chosen)return do_evidence(e,chosen,chosen_z,proof,proof_z,kind==DO_TITLE?"reading-document-title-v1":"reading-document-author-v1");
    return true;
}
static size_t do_trim_end(const DODoc*d,size_t a,size_t z){
    while(z>a&&(do_rel(d->w+z-1)||do_aux(d->w+z-1)))z--;
    return z;
}
static bool do_explicit_overview(const DODoc*d,DOType kind,Evidence*e,bool*had){
    DOSingle r={0};
    for(size_t s=0;s<d->ns;s++){
        DOSpan p=d->s[s];DOWord*w=d->w;
        for(size_t i=p.a;i<p.z;i++){
            size_t a=SIZE_MAX;bool title=false,writer=false,topic=false,person=false,setting=false,when=false;
            if(do_docword(w+i)&&i+1<p.z){
                size_t t=i+1;
                if(do_aux(w+t))t++;
                if(t<p.z&&do_meta(w+t))t++;
                if(t<p.z&&(do_is(w+t,"about")||do_is(w+t,"concerns"))){a=t+1;topic=true;}
                else if(t+1<p.z&&do_is(w+t,"focuses")&&do_is(w+t+1,"on")){a=t+2;topic=true;}
                else if(t<p.z&&(do_is(w+t,"called")||do_is(w+t,"titled")||do_is(w+t,"entitled"))){a=t+1;title=true;}
                else if(t+1<p.z&&do_is(w+t,"written")&&do_is(w+t+1,"by")){a=t+2;writer=true;}
                else if(t+2<p.z&&do_is(w+t,"takes")&&do_is(w+t+1,"place")){a=t+2;setting=true;}
                else if(t<p.z&&do_is(w+t,"set")){a=t+1;setting=true;}
            }
            if((do_personword(w+i)||do_is(w+i,"topic")||do_is(w+i,"subject")||do_is(w+i,"author")||do_is(w+i,"title")||do_is(w+i,"setting"))&&i+1<p.z&&do_aux(w+i+1)){
                a=i+2;person=do_personword(w+i);topic=do_is(w+i,"topic")||do_is(w+i,"subject");writer=do_is(w+i,"author");title=do_is(w+i,"title");setting=do_is(w+i,"setting");
            }
            if(a==SIZE_MAX||a>=p.z)continue;
            if(setting&&(do_is(w+a,"in")||do_is(w+a,"on")||do_is(w+a,"at")||do_is(w+a,"during")))a++;
            if(a>=p.z)continue;
            if(setting){
                static const char*const dates[]={"monday","tuesday","wednesday","thursday","friday","saturday","sunday","spring","summer","autumn","winter","january","february","march","april","may","june","july","august","september","october","november","december","morning","afternoon","night","evening","century","year",NULL};
                for(size_t j=a;j<p.z;j++)if(isdigit((unsigned char)w[j].key[0])||do_one(w+j,dates))when=true;
            }
            if(!(kind==DO_TITLE&&title)&&!(kind==DO_AUTHOR&&writer)&&!(kind==DO_PERSON&&(person||topic))&&
                !(kind==DO_TOPIC&&(topic||person))&&!(kind==DO_ANIMAL&&topic)&&
                !(kind==DO_PLACE&&setting&&!when)&&!(kind==DO_TIME&&setting&&when))continue;
            /* Only contiguous direct predicate complements; preserve
               modifier phrases, not subsequent independent clauses. */
            size_t z=a+1;
            while(z<p.z&&!do_gap(w+z-1,w+z,";:!?")&&
                !(do_gap(w+z-1,w+z,",")&&(do_rel(w+z)||do_pron(w+z))))z++;
            z=do_trim_end(d,a,z);if(z>a&&z-a<=26)do_candidate(d,&r,(DOSpan){a,z},p);
        }
    }
    *had=r.have;return do_single(d,&r,e,"reading-document-explicit-v1");
}
static bool do_lemma(const DOWord*a,const DOWord*b){
    return !strcmp(a->key,b->key)||lexical_noun_equal(a->key,b->key);
}
static bool do_query_phrase(const DODoc*d,size_t a,size_t z,const DOQuery*q){
    if(q->term_z-q->term_a!=z-a)return false;
    for(size_t i=0;i<z-a;i++)if(!do_lemma(d->w+a+i,q->w+q->term_a+i))return false;
    return true;
}
static bool do_list(const DODoc*d,const DOQuery*q,Evidence*e){
    DOSingle r={0};DOWord*w=d->w;
    for(size_t i=0;i<d->ns;i++){
        DOSpan s=d->s[i];size_t a=s.a;
        if(do_is(w+a,"there")&&a+1<s.z&&do_aux(w+a+1))a+=2;
        if(a<s.z&&do_determiner(w+a))a++;
        unsigned cnt=0;if(a<s.z&&(cnt=do_number(w+a)))a++;
        if(a<s.z&&do_is(w+a,"different"))a++;
        size_t n=q->term_z-q->term_a;
        if(a+n>=s.z||!do_query_phrase(d,a,a+n,q))continue;
        size_t v=a+n;bool colon=do_gap(w+v-1,w+v,":");
        if(!colon&&(do_aux(w+v)||do_is(w+v,"include")||do_is(w+v,"includes")||do_is(w+v,"included")))v++;
        else if(!colon&&do_is(w+v,"consist")&&v+1<s.z&&do_is(w+v+1,"of"))v+=2;
        else if(!colon)continue;
        if(v>=s.z)continue;
        if(do_is(w+v,"not")||do_is(w+v,"only")||do_is(w+v,"possibly"))continue;
        unsigned items=1;bool separated=false,or_seen=false;size_t z=s.z;
        for(size_t j=v+1;j<z;j++){
            if(do_is(w+j,"or"))or_seen=true;
            bool comma=do_gap(w+j-1,w+j,",");
            if(do_is(w+j,"and")||comma){
                if(!do_is(w+j-1,"and")&&!do_is(w+j-1,"or"))items++;
                separated=true;
                if(do_is(w+j,"and")&&(j+1>=z||do_aux(w+j+1)))or_seen=true;
            }
        }
        if(!separated||or_seen||(cnt&&cnt!=items)||(q->count&&q->count!=items)||z-v>35)continue;
        do_candidate(d,&r,(DOSpan){v,z},s);
    }
    return do_single(d,&r,e,"reading-document-list-v1");
}
static bool do_description(const DODoc*d,const DOQuery*q,Evidence*e){
    DOSingle r={0};
    for(size_t i=0;i<d->ns;i++){
        DOSpan s=d->s[i];size_t a=s.a;
        while(a<s.z&&do_determiner(d->w+a))a++;
        size_t v=a+q->term_z-q->term_a;
        if(v+1>=s.z||!do_query_phrase(d,a,v,q))continue;
        if(!do_is(d->w+v,"is")&&!do_is(d->w+v,"are")&&!do_is(d->w+v,"was")&&!do_is(d->w+v,"were"))continue;
        if(do_pron(d->w+v+1)||do_is(d->w+v+1,"not")||do_is(d->w+v+1,"never")||s.z-v>25)continue;
        do_candidate(d,&r,(DOSpan){v+1,s.z},s);
    }
    return do_single(d,&r,e,"reading-document-description-v1");
}
typedef struct{DOSpan name,proof;size_t subjects,mentions,first;bool proper;} DOActor;
static DOSpan do_subject(const Knowledge*k,const DODoc*d,DOSpan s,bool*proper){
    DOWord*w=d->w;size_t a=s.a,z=0;*proper=false;
    if(do_intro(w+a)){
        for(size_t j=a+1;j<s.z&&j-a<20;j++)if(do_gap(w+j-1,w+j,",")){a=j;break;}
        if(a==s.a)return (DOSpan){0};
    }
    while(a<s.z&&do_determiner(w+a))a++;
    if(a>=s.z||do_pron(w+a)||do_aux(w+a)||do_intro(w+a)||isdigit((unsigned char)w[a].key[0])||do_docword(w+a))return (DOSpan){0};
    if(w[a].upper){
        z=a+1;
        while(z<s.z&&z-a<6&&w[z].upper&&!do_gap(w+z-1,w+z,",!?;:")&&!do_determiner(w+z)&&!do_pron(w+z)&&!do_aux(w+z))z++;
        if(z<s.z&&do_verb(k,w+z)){
            *proper=true;
            if(z==a+1&&k&&k->lexicon){
                LexSenses senses={0};if(lexicon_nominal_senses(k->lexicon,w[a].key,LEX_EN,&senses)&&senses.n&&!senses.limited)*proper=false;
            }
            return (DOSpan){a,z};
        }
    }
    /* Find a bounded nominal subject preceding an explicit finite verb. */
    for(size_t j=a+1;j<s.z&&j-a<=8;j++){
        if(do_gap(w+j-1,w+j,",:;!?"))break;
        if(do_verb(k,w+j)){z=j;break;}
        if(do_pron(w+j)||(do_rel(w+j)&&!do_is(w+j,"of")))break;
    }
    if(z<=a)return (DOSpan){0};
    /* A singleton capitalized sentence subject is not necessarily a name.
       Verify lexical category if available; unknown capitalization remains
       tentative identity, with whole-document recurrence required below. */
    *proper=w[a].upper;
    if(*proper&&z==a+1&&k&&k->lexicon){LexSenses senses={0};if(lexicon_nominal_senses(k->lexicon,w[a].key,LEX_EN,&senses)&&senses.n)*proper=false;}
    return (DOSpan){a,z};
}
static bool do_actor_same(const DODoc*d,DOSpan a,DOSpan b){
    if(a.z-a.a!=b.z-b.a)return false;
    for(size_t i=0;i<a.z-a.a;i++)if(!do_lemma(d->w+a.a+i,d->w+b.a+i))return false;
    return true;
}
static size_t do_mentions(const DODoc*d,DOSpan name){
    size_t n=0,len=name.z-name.a;
    if(!len)return 0;
    for(size_t i=0;i+len<=d->n;i++){
        bool ok=true;
        for(size_t j=0;j<len;j++){
            if(j&&do_gap(d->w+i+j-1,d->w+i+j,",:;.!?\n\r")){ok=false;break;}
            if(!do_lemma(d->w+name.a+j,d->w+i+j)){ok=false;break;}
        }
        if(ok){n++;i+=len-1;}
    }
    return n;
}
static bool do_competing_referent(const Knowledge*k,const DODoc*d,DOSpan name,DOSpan s){
    /* A following pronoun does not identify the opening subject if the
       same clause introduced another possible person. Preserve that
       uncertainty; recurrence of an explicit name is assessed separately. */
    for(size_t i=name.z;i<s.z;i++){
        const DOWord*w=d->w+i;
        if(w->upper&&!do_aux(w)&&!do_determiner(w))return true;
        if(!k||!k->lexicon)continue;
        if(do_determiner(w)||(do_pron(w)&&!do_is(w,"it"))){
            for(size_t j=i+1;j<s.z&&j-i<=4;j++){
                const DOWord*next=d->w+j;
                if(do_rel(next)||do_aux(next)||do_determiner(next)||do_pron(next)||do_gap(next-1,next,",:;!?"))break;
                LexClassResult c=LEX_UNOBSERVED;ChatBuf proof={0};
                bool ok=lexicon_classify(k->lexicon,next->key,"person",&c,&proof);free(proof.s);
                if(ok&&c!=LEX_UNOBSERVED)return true;
            }
        }
        else if(do_is(w,"him")||do_is(w,"her")||do_is(w,"them"))return true;
    }
    return false;
}
static bool do_main_actor(const Knowledge*k,const DODoc*d,DOType kind,Evidence*e){
    DOActor a[DO_ACTOR_LIMIT];size_t n=0,human_pron=0;
    for(size_t i=0;i<d->ns;i++){
        DOSpan s=d->s[i];DOWord*w=d->w;
        if(do_is(w+s.a,"he")||do_is(w+s.a,"she")||do_is(w+s.a,"they")||do_is(w+s.a,"it")){if(do_is(w+s.a,"he")||do_is(w+s.a,"she"))human_pron++;continue;}
        bool proper=false;DOSpan name=do_subject(k,d,s,&proper);
        if(name.z<=name.a)continue;
        size_t j=0;while(j<n&&!do_actor_same(d,a[j].name,name))j++;
        if(j<n){a[j].subjects++;continue;}
        if(n==DO_ACTOR_LIMIT)return true;
        a[n++]=(DOActor){name,s,1,0,i,proper};
    }
    if(!n)return true;
    int best=-1,second=-1;size_t index=0,eligible=0;
    for(size_t j=0;j<n;j++){
        DOSpan name=a[j].name;
        if(kind==DO_PERSON&&!a[j].proper){
            if(!k||!k->lexicon)continue;
            LexClassResult c=LEX_UNOBSERVED;ChatBuf proof={0};
            bool ok=lexicon_classify(k->lexicon,d->w[name.z-1].key,"person",&c,&proof);free(proof.s);
            if(!ok||c!=LEX_CONFIRMED){
                /* A dictionary common-noun sense of a capitalized name
                   need not describe this discourse entity (e.g. homonyms).
                   Opening subject plus a personal-pronoun chain supplies
                   a separate document-local identity cue. */
                if(!human_pron||a[j].first!=0||!d->w[name.a].upper||name.z-name.a!=1)continue;
            }
        }
        if(kind==DO_ANIMAL){
            if(!k||!k->lexicon)continue;
            LexClassResult c=LEX_UNOBSERVED;ChatBuf proof={0};
            bool ok=lexicon_classify(k->lexicon,d->w[name.z-1].key,"animal",&c,&proof);free(proof.s);
            if(!ok||c!=LEX_CONFIRMED)continue;
        }
        a[j].mentions=do_mentions(d,name);eligible++;
        /* Repetition of a subject and explicit subject position outweigh
           mere occurrence. Opening subject gets a small structural cue. */
        int score=(int)(4*a[j].subjects+2*a[j].mentions)+(a[j].first==0?3:0);
        if(score>best){second=best;best=score;index=j;}else if(score>second)second=score;
    }
    if(best<0)return true;
    DOActor x=a[index];
    bool repeated=x.subjects>=2||x.mentions>=2;
    bool chain=kind==DO_PERSON&&eligible==1&&x.first==0&&human_pron>=1&&!do_competing_referent(k,d,x.name,x.proof);
    if(!repeated&&!chain)return true;
    if(second>=0&&best-second<4)return true;
    if(x.first>0&&!repeated)return true;
    return do_evidence(e,d->w[x.name.a].a,d->w[x.name.z-1].z,d->w[x.proof.a].a,d->w[x.proof.z-1].z,"reading-document-main-subject-v1");
}
static bool do_is_date(const DOWord*w){
    static const char*const s[]={"monday","tuesday","wednesday","thursday","friday","saturday","sunday","january","february","march","april","may","june","july","august","september","october","november","december","spring","summer","winter","autumn","fall","morning","evening","afternoon","night","century","era",NULL};
    if(do_one(w,s))return true;
    return strlen(w->key)==4&&isdigit((unsigned char)w->key[0])&&isdigit((unsigned char)w->key[1])&&isdigit((unsigned char)w->key[2])&&isdigit((unsigned char)w->key[3]);
}
static bool do_initial_setting(const DODoc*d,DOType kind,Evidence*e){
    /* When the narrative opens with an explicit temporal/location frame,
       keep that frame; do not confuse later actions/locations with the
       setting. No fabricated dates or geographical facts. */
    if(!d->ns)return true;
    DOSpan s=d->s[0];DOWord*w=d->w;size_t a=s.a;
    if(s.z-a<4)return true;
    if(!do_is(w+a,"in")&&!do_is(w+a,"on")&&!do_is(w+a,"at")&&!do_is(w+a,"during")&&!do_is(w+a,"near"))return true;
    size_t z=a+1;
    for(;z<s.z&&z-a<=12;z++)if(z>a+1&&do_gap(w+z-1,w+z,","))break;
    if(z==s.z||z-a>12||!do_gap(w+z-1,w+z,","))return true;
    bool when=false;for(size_t j=a+1;j<z;j++)when|=do_is_date(w+j);
    if((kind==DO_TIME)!=when)return true;
    if(kind==DO_PLACE){
        bool place=false;
        for(size_t j=a+1;j<z;j++)if(w[j].upper||do_is(w+j,"village")||do_is(w+j,"town")||do_is(w+j,"city")||do_is(w+j,"forest")||do_is(w+j,"house")||do_is(w+j,"room")||do_is(w+j,"school")||do_is(w+j,"country")||do_is(w+j,"park")||do_is(w+j,"farm")||do_is(w+j,"castle"))place=true;
        if(!place)return true;
    }
    return do_evidence(e,w[a+1].a,w[z-1].z,w[s.a].a,w[s.z-1].z,"reading-document-initial-setting-v1");
}
bool reading_document_overview(const Knowledge*k,const char*body,const char*q,Evidence*e){
    if(!body||!q||!e)return false;
    if(e->n)return true;
    DOQuery query=do_query(q);
    /* 日本語の文書メタデータ要求は同じ原文座標を使う。 */
    if(query.kind==DO_NONE){
        if((strstr(q,"文書")||strstr(q,"記事")||strstr(q,"物語")||strstr(q,"本文"))&&(strstr(q,"著者")||strstr(q,"筆者")))query.kind=DO_AUTHOR;
        else if((strstr(q,"文書")||strstr(q,"記事")||strstr(q,"物語")||strstr(q,"本文"))&&(strstr(q,"題名")||strstr(q,"タイトル")))query.kind=DO_TITLE;
    }
    if(query.kind==DO_NONE)return true;
    if((query.kind==DO_TITLE||query.kind==DO_AUTHOR)&&(!do_metadata(body,query.kind,e)||e->n))return e->n!=0;
    DODoc d={0};bool ok=do_document(body,&d);
    if(ok){
        if(query.kind==DO_LIST)ok=do_list(&d,&query,e);
        else if(query.kind==DO_DESCRIBE)ok=do_description(&d,&query,e);
        else{
            bool had=false;ok=do_explicit_overview(&d,query.kind,e,&had);
            if(ok&&!e->n&&!had){
                if(query.kind==DO_TOPIC||query.kind==DO_PERSON||query.kind==DO_ANIMAL)ok=do_main_actor(k,&d,query.kind,e);
                else if(query.kind==DO_TIME||query.kind==DO_PLACE)ok=do_initial_setting(&d,query.kind,e);
            }
        }
    }
    free(d.w);free(d.s);return ok;
}

/* A document request is a different operation from a local fact lookup.
 * These source-local observations represent explicit metadiscourse relations
 * (document -> topic, document -> participants, document -> endpoint) and
 * multiple independently asserted properties of the same named/nominal
 * subject. No word-frequency or inferred topic preference is used here.
 * Generated descriptions contain the actual source sentences, not inferred
 * attributes; a proof records each exact source coordinate.
 */
#include "chat_hds_meaning.h"
#define DM_DESC_LIMIT 12u
typedef enum {DM_NONE,DM_TOPIC,DM_CAST,DM_OPEN,DM_CLOSE,DM_DESC,DM_ABOUT,DM_TITLE,DM_NARRATIVE} DMKind;
typedef struct {DMKind kind;size_t a,z,doc;unsigned count;bool past,present,main;} DMQuery;
static bool dm_be(const DOWord*w){return do_is(w,"is")||do_is(w,"are")||do_is(w,"was")||do_is(w,"were");}
static bool dm_cast(const DOWord*w){static const char*const v[]={"character","characters","protagonist","protagonists","hero","heroes","heroine","heroines",NULL};return do_one(w,v);}
static bool dm_plural(const DOWord*w){static const char*const v[]={"characters","protagonists","heroes","heroines",NULL};return do_one(w,v);}
static bool dm_trim_subject(const DOQuery*q,DMQuery*r,size_t a,size_t z){
    while(a<z&&do_determiner(q->w+a))a++;
    if(a>=z||z-a>8||do_pron(q->w+a))return false;
    for(size_t j=a;j<z;j++)if(do_aux(q->w+j)||do_rel(q->w+j)||do_gap(q->w+j-1,q->w+j,";:!?,"))return false;
    r->a=a;r->z=z;return true;
}
static DMQuery dm_query(const DOQuery*q){
    DMQuery r={.doc=SIZE_MAX};const DOWord*w=q->w;size_t n=q->n;
    if(n<2||n>18)return r;
    bool what=do_is(w,"what"),who=do_is(w,"who"),how=do_is(w,"how");
    if((what||who)&&dm_be(w+1)){
        r.past=do_is(w+1,"was")||do_is(w+1,"were");r.present=!r.past;
        if(what&&n>=4&&do_is(w+n-1,"like")&&dm_trim_subject(q,&r,2,n-1)){r.kind=DM_DESC;return r;}
        if(what&&n>=4&&do_is(w+n-1,"about")){
            size_t a=2;while(a<n-1&&do_determiner(w+a))a++;
            if(do_docword(w+a)&&(a+1==n-1||(a+2==n-1&&do_meta(w+a+1)))){r.kind=DM_TOPIC;r.doc=a;return r;}
        }
        if(what&&n>=5){
            size_t a=2;while(a<n&&do_determiner(w+a))a++;
            if(a<n&&do_meta(w+a))a++;
            if(a+2<n&&(do_is(w+a,"title")||do_is(w+a,"headline"))&&do_is(w+a+1,"of")){
                size_t j=a+2;while(j<n&&do_determiner(w+j))j++;
                if(j+1==n&&do_docword(w+j)){r.kind=DM_TITLE;r.doc=j;return r;}
            }
            if(a+3==n&&(do_is(w+a,"topic")||do_is(w+a,"subject")||do_is(w+a,"theme")||do_is(w+a,"idea"))&&do_is(w+a+1,"of")&&do_docword(w+a+2)){
                r.kind=DM_TOPIC;r.doc=a+2;return r;
            }
            if(a+4==n&&(do_is(w+a,"topic")||do_is(w+a,"subject")||do_is(w+a,"theme")||do_is(w+a,"idea"))&&do_is(w+a+1,"of")&&do_determiner(w+a+2)&&do_docword(w+a+3)){
                r.kind=DM_TOPIC;r.doc=a+3;return r;
            }
        }
        size_t a=2;while(a<n&&do_determiner(w+a))a++;
        if(a<n&&(r.count=do_number(w+a)))a++;
        if(a<n&&do_meta(w+a)){r.main=true;a++;}
        if(a<n&&dm_cast(w+a)){
            r.main|=do_is(w+a,"protagonist")||do_is(w+a,"protagonists")||do_is(w+a,"hero")||do_is(w+a,"heroes")||do_is(w+a,"heroine")||do_is(w+a,"heroines");
            size_t z=a+1;
            bool right=z==n;
            if(z+1<n&&(do_is(w+z,"in")||do_is(w+z,"of"))){
                z++;while(z<n&&do_determiner(w+z))z++;
                if(z+1==n&&do_docword(w+z)){r.doc=z;right=true;}
            }
            if(right){
                bool plural=dm_plural(w+a);
                if(!r.count)r.count=plural?0:1;
                if((plural&&r.count==1)||(!plural&&r.count>1))return r;
                r.kind=DM_CAST;return r;
            }
        }
    }
    if(how&&n>=4&&dm_be(w+1)&&do_is(w+n-1,"described")&&dm_trim_subject(q,&r,2,n-1)){
        r.kind=DM_DESC;r.past=do_is(w+1,"was")||do_is(w+1,"were");r.present=!r.past;return r;
    }
    if(do_is(w,"describe")&&dm_trim_subject(q,&r,1,n)){r.kind=DM_DESC;return r;}
    if(n>=4&&do_is(w,"tell")&&do_is(w+1,"me")&&do_is(w+2,"about")&&dm_trim_subject(q,&r,3,n)){r.kind=DM_ABOUT;return r;}
    if(what&&n>=5&&(do_is(w+1,"does")||do_is(w+1,"did"))){
        size_t a=2;while(a<n&&do_determiner(w+a))a++;
        if(a+2==n&&do_docword(w+a)&&(do_is(w+a+1,"discuss")||do_is(w+a+1,"describe")||do_is(w+a+1,"explain"))){r.kind=DM_TOPIC;r.doc=a;return r;}
        if(a+3==n&&do_docword(w+a)&&(do_is(w+a+1,"focus")||do_is(w+a+1,"report"))&&do_is(w+a+2,"on")){r.kind=DM_TOPIC;r.doc=a;return r;}
    }
    if(what&&n>=7&&(do_is(w+1,"does")||do_is(w+1,"did"))){
        size_t a=2;while(a<n&&do_determiner(w+a))a++;
        if(a+3<n&&do_docword(w+a)&&(do_is(w+a+1,"say")||do_is(w+a+1,"tell"))&&do_is(w+a+2,"about")&&dm_trim_subject(q,&r,a+3,n)){
            r.kind=DM_ABOUT;r.doc=a;return r;
        }
    }
    if(what&&n>=5&&(do_is(w+1,"happened")||do_is(w+1,"happens")||do_is(w+1,"occurs")||do_is(w+1,"occurred"))){
        size_t a=2;
        if(a<n&&(do_is(w+a,"at")||do_is(w+a,"in")))a++;else return r;
        if(a<n&&do_determiner(w+a))a++;
        if(a+1==n&&do_docword(w+a)&&(do_is(w+a,"story")||do_is(w+a,"narrative")||do_is(w+a,"tale"))){r.kind=DM_NARRATIVE;r.doc=a;return r;}
        if(a<n){
            bool opening=do_is(w+a,"beginning")||do_is(w+a,"start");
            bool closing=do_is(w+a,"end")||do_is(w+a,"conclusion");
            if(!opening&&!closing)return r;
            a++;
            if(a<n&&do_is(w+a,"of"))a++;
            if(a<n&&do_determiner(w+a))a++;
            if(a+1==n&&do_docword(w+a)){r.doc=a;r.kind=opening?DM_OPEN:DM_CLOSE;}
        }
    }
    return r;
}
static bool dm_uncertain(const DOWord*w){
    static const char*const v[]={"if","unless","might","may","would","could","should","probably","perhaps","possibly","supposedly","allegedly","whether","claimed","claims","believed","believes","thought","thinks","wanted","wants","imagined","pretended","or",NULL};
    return do_one(w,v);
}
static bool dm_negative(const DOWord*w){
    size_t z=strlen(w->key);
    return do_is(w,"not")||do_is(w,"never")||do_is(w,"no")||do_is(w,"neither")||do_is(w,"nor")||(z>3&&!strcmp(w->key+z-3,"n't"));
}
static const char*dm_sentence_end(const DODoc*d,DOSpan s){
    const char*z=d->w[s.z-1].z;
    while(*z&&strchr(".!?\"')]",*z))z++;
    return z;
}
static bool dm_asserted(const DODoc*d,DOSpan s){
    const char*e=dm_sentence_end(d,s);
    for(const char*p=d->w[s.a].a;p<e;p++)if(*p=='?'||*p=='"'||*p==';')return false;
    for(size_t i=s.a;i<s.z;i++)if(dm_uncertain(d->w+i)||dm_negative(d->w+i))return false;
    return true;
}
static bool dm_result(Evidence*e,const char*body,const char*a,const char*z,ChatBuf*proof){
    if(!proof->s||a>=z||z-a>1400||proof->n>8192||!hm_source_valid(body,proof->s))return true;
    char*v=chat_slice(a,(size_t)(z-a));if(!v)return false;
    bool ok=evidence_add(e,v,"提示資料の文書対象・記述・集合意味作用",proof->s,"hds-document-meaning-v2");
    free(v);return ok;
}
static bool dm_proof(const DODoc*d,DOSpan s,ChatBuf*p){
    const char*a=d->w[s.a].a,*z=dm_sentence_end(d,s);
    return (!p->s||cb_add(p,"\n"))&&cb_addn(p,a,(size_t)(z-a));
}
static bool dm_single(const DODoc*d,const char*body,const DOSingle*r,Evidence*e){
    if(!r->have||r->conflict)return true;
    ChatBuf p={0};
    bool ok=dm_proof(d,r->proof,&p)&&dm_result(e,body,d->w[r->answer.a].a,d->w[r->answer.z-1].z,&p);
    free(p.s);return ok;
}
/* Restrict explicit scope to the same document kind, except for generic
   passage/text/document labels, which denote the supplied document. */
static bool dm_docmatch(const DOQuery*q,const DMQuery*r,const DOWord*w){
    if(r->doc==SIZE_MAX)return true;
    const DOWord*x=q->w+r->doc;
    return do_is(x,"passage")||do_is(x,"text")||do_is(x,"document")||do_is(x,"reading")||do_is(w,"passage")||do_is(w,"text")||do_is(w,"document")||do_is(w,x->key);
}
static bool dm_topic(const DODoc*d,const char*body,const DOQuery*q,const DMQuery*r,Evidence*e){
    DOSingle out={0};DOWord*w=d->w;
    DOSpan denied[DM_DESC_LIMIT];size_t nd=0;
    for(size_t i=0;i<d->ns;i++){
        DOSpan s=d->s[i];size_t a=s.a,z=s.z;bool negative=false;
        while(a<z&&do_determiner(w+a))a++;
        if(a>=z)continue;
        bool doc=do_docword(w+a)&&dm_docmatch(q,r,w+a);
        if(doc){
            a++;if(a<z&&dm_be(w+a))a++;
            else if(a<z&&(do_is(w+a,"does")||do_is(w+a,"did")))a++;
            if(a<z&&dm_negative(w+a)){negative=true;a++;}
            if(a<z&&do_meta(w+a))a++;
            if(a>=z)continue;
            if(do_is(w+a,"about")||do_is(w+a,"concerns")||do_is(w+a,"concerned")||do_is(w+a,"discusses")||do_is(w+a,"discussed")||do_is(w+a,"discuss")||do_is(w+a,"describes")||do_is(w+a,"described")||do_is(w+a,"describe")||do_is(w+a,"explains")||do_is(w+a,"explained")||do_is(w+a,"examines")||do_is(w+a,"examined")||do_is(w+a,"explores")||do_is(w+a,"explored")||do_is(w+a,"reviews")||do_is(w+a,"reviewed")||do_is(w+a,"outlines")||do_is(w+a,"outlined")||do_is(w+a,"addresses")||do_is(w+a,"addressed")||do_is(w+a,"covers")||do_is(w+a,"covered"))a++;
            else if(a+1<z&&(do_is(w+a,"focuses")||do_is(w+a,"focused")||do_is(w+a,"focus")||do_is(w+a,"reports")||do_is(w+a,"reported")||do_is(w+a,"centers")||do_is(w+a,"centred"))&&do_is(w+a+1,"on"))a+=2;
            else if(a+2<z&&do_determiner(w+a)&&(do_is(w+a+1,"explanation")||do_is(w+a+1,"description")||do_is(w+a+1,"account"))&&do_is(w+a+2,"of"))a+=3;
            else continue;
        }else{
            if(do_meta(w+a))a++;
            if(a+1>=z||(!do_is(w+a,"topic")&&!do_is(w+a,"subject")&&!do_is(w+a,"theme")&&!do_is(w+a,"idea")))continue;
            if(do_gap(w+a,w+a+1,":"))a++;
            else if(dm_be(w+a+1))a+=2;
            else continue;
            if(a<z&&dm_negative(w+a)){negative=true;a++;}
        }
        if(a>=z||z-a>35)continue;
        if(negative){
            if(nd==DM_DESC_LIMIT)return true;
            denied[nd++]=(DOSpan){a,z};
            continue;
        }
        if(!dm_asserted(d,s))continue;
        bool subordinate=false;
        for(size_t j=a+1;j<z;j++)if(do_gap(w+j-1,w+j,",")&&(do_pron(w+j)||do_is(w+j,"but")||do_is(w+j,"and")))subordinate=true;
        if(subordinate)continue;
        do_candidate(d,&out,(DOSpan){a,z},s);
    }
    for(size_t j=0;j<nd;j++)if(out.have&&do_same_span(d,out.answer,denied[j]))out.conflict=true;
    return dm_single(d,body,&out,e);
}
/* A cast heading/list has an explicitly asserted membership relation.
   Proper-name sequences are bounded; no local person mentions, relative
   popularity, or cast counts inferred from unrelated story events. */
static bool dm_cast_names(const DODoc*d,size_t a,size_t z,unsigned*count){
    DOWord*w=d->w;bool need=true;unsigned n=0,words=0;
    for(size_t j=a;j<z;j++){
        if(do_is(w+j,"and")){
            if(need||!words)return false;
            need=true;words=0;continue;
        }
        if(!w[j].upper||do_pron(w+j)||do_aux(w+j)||do_rel(w+j)||do_determiner(w+j))return false;
        if(j>a&&do_gap(w+j-1,w+j,",")&&!do_is(w+j-1,"and")){need=true;words=0;}
        if(need){n++;need=false;}
        if(++words>6)return false;
    }
    *count=n;return !need&&n>0;
}
static bool dm_cast_members(const DODoc*d,const char*body,const DOQuery*q,const DMQuery*r,Evidence*e){
    DOWord*w=d->w;DOSingle out={0};
    for(size_t i=0;i<d->ns;i++){
        DOSpan s=d->s[i];size_t a=s.a,z=s.z;unsigned stated=0;
        if(!dm_asserted(d,s))continue;
        while(a<z&&do_determiner(w+a))a++;
        if(a<z&&do_docword(w+a)&&dm_docmatch(q,r,w+a)){
            a++;if(a<z&&do_is(w+a,"has"))a++;else continue;
            if(a<z&&(stated=do_number(w+a)))a++;
            if(a>=z||(!do_meta(w+a)&&!do_is(w+a,"protagonists")))continue;
        }else if(a<z&&(stated=do_number(w+a)))a++;
        bool main=false;if(a<z&&do_meta(w+a)){main=true;a++;}
        if(a+1>=z||!dm_cast(w+a))continue;
        main|=do_is(w+a,"protagonist")||do_is(w+a,"protagonists")||do_is(w+a,"hero")||do_is(w+a,"heroes")||do_is(w+a,"heroine")||do_is(w+a,"heroines");
        if(main!=r->main)continue;
        size_t c=a++;
        if(do_gap(w+c,w+a,":")){}
        else if(dm_be(w+a))a++;
        else if(do_gap(w+c,w+a,",")){}
        else continue;
        if(a>=z)continue;
        /* Name marker in a singular explicitly described character. */
        size_t name=a;
        if(r->count==1)for(size_t j=a+1;j+1<z;j++)if(do_is(w+j,"called")||do_is(w+j,"named"))name=j+1;
        size_t end=z;
        for(size_t j=name+1;j<z;j++)if(do_gap(w+j-1,w+j,",")&&!w[j].upper&&!do_is(w+j,"and")){end=j;break;}
        unsigned count=0;
        if(!dm_cast_names(d,name,end,&count)||(stated&&stated!=count)||(r->count&&r->count!=count)||(!r->count&&count<2))continue;
        do_candidate(d,&out,(DOSpan){name,end},s);
    }
    return dm_single(d,body,&out,e);
}
static bool dm_endpoints(const DODoc*d,const char*body,const DOQuery*q,const DMQuery*r,Evidence*e){
    DOWord*w=d->w;DOSingle out={0};
    for(size_t i=0;i<d->ns;i++){
        DOSpan s=d->s[i];size_t a=s.a,z=s.z;
        while(a<z&&do_determiner(w+a))a++;
        if(a+2>=z||!do_docword(w+a)||!dm_docmatch(q,r,w+a)||!dm_asserted(d,s))continue;
        a++;
        bool open=do_is(w+a,"begins")||do_is(w+a,"began")||do_is(w+a,"starts")||do_is(w+a,"started")||do_is(w+a,"opens")||do_is(w+a,"opened");
        bool close=do_is(w+a,"ends")||do_is(w+a,"ended")||do_is(w+a,"closes")||do_is(w+a,"closed")||do_is(w+a,"concludes")||do_is(w+a,"concluded");
        if((r->kind==DM_OPEN&&!open)||(r->kind==DM_CLOSE&&!close))continue;
        if(!do_is(w+a+1,"with"))continue;
        a+=2;
        if(a<z&&z-a<=30)do_candidate(d,&out,(DOSpan){a,z},s);
    }
    return dm_single(d,body,&out,e);
}
static bool dm_title(const DODoc*d,const char*body,const DOQuery*q,const DMQuery*r,Evidence*e){
    DOWord*w=d->w;DOSingle out={0};
    for(size_t i=0;i<d->ns;i++){
        DOSpan s=d->s[i];size_t a=s.a,z=s.z;
        while(a<z&&do_determiner(w+a))a++;
        if(a+1>=z||!dm_asserted(d,s))continue;
        if(do_docword(w+a)&&dm_docmatch(q,r,w+a)){
            a++;if(a<z&&dm_be(w+a))a++;
            if(a>=z||(!do_is(w+a,"titled")&&!do_is(w+a,"entitled")))continue;
            a++;
        }else if(do_is(w+a,"title")||do_is(w+a,"headline")){
            if(do_gap(w+a,w+a+1,":"))a++;
            else if(do_is(w+a+1,"of")){
                a+=2;while(a<z&&do_determiner(w+a))a++;
                if(a+1>=z||!do_docword(w+a)||!dm_docmatch(q,r,w+a)||!dm_be(w+a+1))continue;
                a+=2;
            }else if(dm_be(w+a+1))a+=2;
            else continue;
        }else continue;
        if(a<z&&z-a<=25)do_candidate(d,&out,(DOSpan){a,z},s);
    }
    return dm_single(d,body,&out,e);
}
/* For a short, explicitly requested event synopsis, retain a closed source
   collection in document order. Do not label that order as chronological,
   causal, or a complete world history. An omitted, uncertain, or non-event
   sentence makes this bounded operation inapplicable. */
static bool dm_narrative(const Knowledge*k,const DODoc*d,const char*body,Evidence*e){
    if(d->ns<2||d->ns>5||strlen(body)>700)return true;
    ChatBuf answer={0},proof={0};bool ok=true;
    for(size_t i=0;i<d->ns;i++){
        DOSpan s=d->s[i];size_t a=s.a;
        while(a<s.z&&(do_determiner(d->w+a)||do_is(d->w+a,"then")||do_is(d->w+a,"later")||do_is(d->w+a,"finally")))a++;
        if(a>=s.z||do_docword(d->w+a)||!dm_asserted(d,s)){ok=true;goto done;}
        size_t v=a+1;
        while(v<s.z&&v-a<=8&&!do_verb(k,d->w+v)&&!do_rel(d->w+v)&&!do_gap(d->w+v-1,d->w+v,",:"))v++;
        if(v>=s.z||!do_verb(k,d->w+v)){ok=true;goto done;}
        if(dm_be(d->w+v)){
            if(v+1>=s.z||!do_verb(k,d->w+v+1)){ok=true;goto done;}
        }else if(do_aux(d->w+v)){
            if(v+1>=s.z||!do_verb(k,d->w+v+1)){ok=true;goto done;}
        }
        const char*b=d->w[s.a].a,*z=dm_sentence_end(d,s);
        ok=dm_proof(d,s,&proof)&&(!answer.s||cb_add(&answer," "))&&cb_addn(&answer,b,(size_t)(z-b));
        if(!ok)goto done;
    }
    if(hm_source_valid(body,proof.s))ok=evidence_add(e,answer.s,"提示資料の短い物語の事象記述集合",proof.s,"hds-document-meaning-v2");
done:
    free(answer.s);free(proof.s);return ok;
}
static bool dm_subject(const DODoc*d,DOSpan s,const DOQuery*q,const DMQuery*r,size_t*verb){
    size_t a=s.a;
    while(a<s.z&&do_determiner(d->w+a))a++;
    size_t z=a+r->z-r->a;
    if(z>=s.z)return false;
    for(size_t j=a;j<z;j++)if(!do_is(d->w+j,q->w[r->a+j-a].key))return false;
    *verb=z;return true;
}
/* Explicit alias relation, not spelling similarity or a guessed nickname.
   A second owner/alias or a conflicting identity declaration invalidates
   the small local identity component. */
typedef struct {DOSpan from,to,source;bool have,conflict;} DMAlias;
static bool dm_name_span(const DODoc*d,DOSpan s){
    if(s.a>=s.z||s.z-s.a>6)return false;
    for(size_t i=s.a;i<s.z;i++)if(!d->w[i].upper||do_aux(d->w+i)||do_pron(d->w+i)||do_rel(d->w+i)||do_determiner(d->w+i))return false;
    return true;
}
static bool dm_alias_decl(const Knowledge*k,const DODoc*d,DOSpan s,DOSpan*from,DOSpan*to){
    DOWord*w=d->w;size_t a=s.a,z=s.z,v=a;
    if(!dm_asserted(d,s))return false;
    while(v<z&&w[v].upper&&!do_aux(w+v)&&!do_pron(w+v)&&!do_rel(w+v))v++;
    if(v>=z||!dm_name_span(d,(DOSpan){a,v}))return false;
    *from=(DOSpan){a,v};
    bool cop=dm_be(w+v);
    if(cop)v++;
    else if(!do_gap(w+v-1,w+v,",")&&!do_gap(w+v-1,w+v,"("))return false;
    if(v<z&&do_is(w+v,"also"))v++;
    if(v+1<z&&do_is(w+v,"known")&&do_is(w+v+1,"as"))v+=2;
    else if(v<z&&(do_is(w+v,"called")||do_is(w+v,"nicknamed")))v++;
    else return false;
    size_t end=v;
    while(end<z&&w[end].upper&&!do_aux(w+end)&&!do_pron(w+end)&&!do_rel(w+end))end++;
    if(!dm_name_span(d,(DOSpan){v,end}))return false;
    if(end!=z&&(cop||(!do_gap(w+end-1,w+end,",)")&&!do_verb(k,w+end))))return false;
    *to=(DOSpan){v,end};return true;
}
static bool dm_query_is(const DODoc*d,DOSpan s,const DOQuery*q,const DMQuery*r){
    if(s.z-s.a!=r->z-r->a)return false;
    for(size_t i=0;i<s.z-s.a;i++)if(!do_is(d->w+s.a+i,q->w[r->a+i].key))return false;
    return true;
}
static DMAlias dm_alias_for(const Knowledge*k,const DODoc*d,const DOQuery*q,const DMQuery*r){
    DMAlias a={0};
    for(size_t i=0;i<d->ns;i++){
        DOSpan from={0},to={0},s=d->s[i];
        if(!dm_alias_decl(k,d,s,&from,&to))continue;
        if(dm_query_is(d,from,q,r)||dm_query_is(d,to,q,r)){
            if(a.have&&(!do_same_span(d,a.from,from)||!do_same_span(d,a.to,to)))a.conflict=true;
            else if(!a.have)a=(DMAlias){from,to,s,true,false};
        }
    }
    if(a.have)for(size_t i=0;i<d->ns;i++){
        DOSpan from={0},to={0};
        if(!dm_alias_decl(k,d,d->s[i],&from,&to))continue;
        bool touches=do_same_span(d,a.from,from)||do_same_span(d,a.from,to)||do_same_span(d,a.to,from)||do_same_span(d,a.to,to);
        if(touches&&(!do_same_span(d,a.from,from)||!do_same_span(d,a.to,to)))a.conflict=true;
    }
    return a;
}
static bool dm_alias_subject(const DODoc*d,DOSpan s,DOSpan alias,size_t*v){
    size_t n=alias.z-alias.a;
    if(!n||s.a+n>=s.z)return false;
    for(size_t i=0;i<n;i++)if(!do_is(d->w+s.a+i,d->w[alias.a+i].key))return false;
    *v=s.a+n;return true;
}
static bool dm_paragraph_break(const DOWord*a,const DOWord*b){
    unsigned n=0;for(const char*p=a->z;p<b->a;p++)if(*p=='\n'&&++n>=2)return true;
    return false;
}
static bool dm_competitor(const DODoc*d,size_t a,DOSpan s){
    /* A pronoun chain is allowed only when the preceding source sentence
       introduced no other explicit possible referent in its complement.
       Conservative nominal detection avoids guessing entity identity. */
    for(size_t j=a;j<s.z;j++){
        const DOWord*w=d->w+j;
        if(w->upper||do_is(w,"him")||do_is(w,"her")||do_is(w,"them"))return true;
        if((do_determiner(w)||do_is(w,"his")||do_is(w,"their")||do_is(w,"its"))&&j+1<s.z){
            /* A new explicit nominal phrase can be a competing thing,
               person or group. Do not narrow the check to people. */
            return true;
        }
    }
    return false;
}
static unsigned dm_property(const DODoc*d,size_t v,DOSpan s,bool*past,bool*additive){
    const DOWord*w=d->w;size_t a=v;
    *past=do_is(w+a,"was")||do_is(w+a,"were")||do_is(w+a,"had")||do_is(w+a,"looked")||do_is(w+a,"seemed")||do_is(w+a,"appeared");
    unsigned kind=dm_be(w+a)?1:(do_is(w+a,"has")||do_is(w+a,"have")||do_is(w+a,"had"))?2:(do_is(w+a,"looks")||do_is(w+a,"looked")||do_is(w+a,"seems")||do_is(w+a,"seemed")||do_is(w+a,"appears")||do_is(w+a,"appeared"))?4:0;
    if(!kind||++a>=s.z)return 0;
    if(do_is(w+a,"also")){*additive=true;a++;}
    if(a>=s.z||do_pron(w+a)||do_rel(w+a))return 0;
    if(kind==1&&a+1<s.z&&do_is(w+a+1,"by"))kind=8; /* passive state */
    return kind;
}
static bool dm_description(const Knowledge*k,const DODoc*d,const char*body,const DOQuery*q,const DMQuery*r,Evidence*e){
    DOSpan selected[DM_DESC_LIMIT];size_t n=0;bool continuation=false,additive=false,explicit_anchor=false,used_alias=false;unsigned kinds=0;
    DMAlias aliases=dm_alias_for(k,d,q,r);
    if(aliases.conflict)return true;
    DOSpan alias=aliases.have?(dm_query_is(d,aliases.from,q,r)?aliases.to:aliases.from):(DOSpan){0};
    for(size_t i=0;i<d->ns;i++){
        DOSpan s=d->s[i];size_t v=0;
        if(aliases.have&&s.a==aliases.source.a){continuation=false;continue;}
        bool direct=dm_subject(d,s,q,r,&v);
        if(direct&&n&&(do_is(d->w+s.a,"a")||do_is(d->w+s.a,"an")||do_is(d->w+s.a,"some")||do_is(d->w+s.a,"any")))return true;
        bool via_alias=!direct&&dm_alias_subject(d,s,alias,&v);
        direct|=via_alias;
        bool pron=false;
        if(!direct&&continuation&&i>0&&!dm_paragraph_break(d->w+s.a-1,d->w+s.a)&&
           (do_is(d->w+s.a,"he")||do_is(d->w+s.a,"she")||do_is(d->w+s.a,"it")||do_is(d->w+s.a,"they"))){
            bool plural=lexical_nominal_plural(q->w[r->z-1].key);
            bool they=do_is(d->w+s.a,"they"),personal=do_is(d->w+s.a,"she")||do_is(d->w+s.a,"he");
            bool compatible=plural?they:!they;
            if(compatible&&personal&&!q->w[r->a].upper&&k->lexicon){
                LexClassResult c=LEX_UNOBSERVED;
                compatible=lexicon_classify(k->lexicon,q->w[r->z-1].key,"person",&c,NULL)&&c==LEX_CONFIRMED;
            }
            if(compatible){pron=true;v=s.a+1;}
        }
        continuation=false;
        if(!direct&&!pron)continue;
        if(v>=s.z||!dm_asserted(d,s))return true;
        bool past=false,plus=false;
        unsigned kind=dm_property(d,v,s,&past,&plus);
        if(!kind&&r->kind==DM_DESC)continue;
        if(!kind&&!do_verb(k,d->w+v))continue;
        if(r->kind==DM_DESC&&((r->past&&!past)||(r->present&&past)))continue;
        if(n>=DM_DESC_LIMIT)return true;
        selected[n++]=s;explicit_anchor|=direct;additive|=plus;kinds|=kind;used_alias|=via_alias;
        /* For a personal or demonstrative pronoun, the complete previous
           sentence must still be a unique possible antecedent. */
        continuation=kind&&!dm_competitor(d,v,s);
    }
    if(n<2||!explicit_anchor)return true;
    if(r->kind==DM_DESC&&!additive&&(kinds&(kinds-1))==0)return true;
    /* Return a collection of original observations (not a paraphrase
       that erases the tense, polarity, or subject). */
    ChatBuf val={0},proof={0};bool ok=true;
    if(used_alias)ok=dm_proof(d,aliases.source,&proof);
    for(size_t j=0;j<n&&ok;j++){
        DOSpan s=selected[j];const char*a=d->w[s.a].a,*z=dm_sentence_end(d,s);
        ok=dm_proof(d,s,&proof)&&(!val.s||cb_add(&val," "))&&cb_addn(&val,a,(size_t)(z-a));
    }
    if(ok&&val.n<=1400&&proof.n<=8192&&hm_source_valid(body,proof.s))
        ok=evidence_add(e,val.s,"提示資料の主語・記述関係の複数原文照合",proof.s,"hds-document-meaning-v2");
    free(val.s);free(proof.s);return ok;
}
bool hm_document_meaning_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*e,bool*p){
    if(!k||!g||!g->body||!q||!e||!p)return false;
    *p=false;
    if(g->limited||e->n||strlen(g->body)>CHAT_DOCUMENT_MAX)return true;
    DOQuery raw=do_query(q);
    for(size_t j=0;j<raw.n;j++)if((size_t)(raw.w[j].z-raw.w[j].a)>=DO_WORD)return true;
    DMQuery a=dm_query(&raw);
    if(a.kind==DM_NONE)return true;
    DODoc d={0};bool ok=do_document(g->body,&d);
    if(!ok&&(d.n>=DO_LIMIT||d.ns>=DO_SENT_LIMIT)){free(d.w);free(d.s);return true;}
    if(ok)for(size_t j=0;j<d.n;j++)if((size_t)(d.w[j].z-d.w[j].a)>=DO_WORD){free(d.w);free(d.s);return true;}
    if(ok){
        if(a.kind==DM_TOPIC)ok=dm_topic(&d,g->body,&raw,&a,e);
        else if(a.kind==DM_CAST)ok=dm_cast_members(&d,g->body,&raw,&a,e);
        else if(a.kind==DM_OPEN||a.kind==DM_CLOSE)ok=dm_endpoints(&d,g->body,&raw,&a,e);
        else if(a.kind==DM_TITLE)ok=dm_title(&d,g->body,&raw,&a,e);
        else if(a.kind==DM_NARRATIVE)ok=dm_narrative(k,&d,g->body,e);
        else ok=dm_description(k,&d,g->body,&raw,&a,e);
    }
    free(d.w);free(d.s);return ok;
}
