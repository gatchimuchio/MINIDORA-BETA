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
