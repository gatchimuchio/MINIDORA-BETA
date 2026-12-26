/* SPDX-License-Identifier: Apache-2.0 */
/* Source-attested question views. Only questions are transformed; source facts
 * and the decision/answer pipeline are unchanged. */
#include "chat_internal.h"

#define SQ_QMAX 96
#define SQ_DMAX 48000
#define SQ_KEY 80
#define SQ_MAX_OUTPUT 32
typedef struct {const char*a,*z;char key[SQ_KEY];int sentence;bool proper,possessive;} SqWord;
typedef struct {SqWord w[SQ_QMAX];int n,aux,verb,sub_a,sub_z,tail;unsigned form;bool past,passive;} SqQuery;
typedef struct {const char *left,*right;unsigned flags;} SqPair;
enum {SQ_INTRANSITIVE=1u,SQ_ABSTRACT=2u,SQ_NO_PASSIVE=4u};

/* These are contextual interchangeable predicate constructions, not a
 * thesaurus of related topics or inferred is-a categories. */
static const SqPair sq_verbs[]={
    {"begin","start",0},{"begin","commence",0},{"end","finish",0},
    {"buy","purchase",0},{"choose","select",0},{"depart","leave",SQ_INTRANSITIVE},
    {"reside","live",SQ_INTRANSITIVE},
    {"repair","fix",0},{"construct","build",0},{"construct","erect",0},
    {"assist","help",0},{"reply","respond",0},{"answer","reply to",SQ_ABSTRACT},
    {"postpone","put off",SQ_ABSTRACT},{"cancel","call off",SQ_ABSTRACT},
    {"depart","set off",SQ_INTRANSITIVE},{"depart","set out",SQ_INTRANSITIVE},
    {"return","go back",SQ_INTRANSITIVE},{"return","come back",SQ_INTRANSITIVE},
    {"discover","find out",SQ_ABSTRACT},{"search for","look for",SQ_NO_PASSIVE},
    {"care for","look after",SQ_NO_PASSIVE},{"participate in","take part in",SQ_NO_PASSIVE},
    {"submit","hand in",SQ_ABSTRACT},{"remove","take away",0},
    {"continue","carry on",SQ_INTRANSITIVE},{"resemble","look like",SQ_NO_PASSIVE},
    {"resign","step down",SQ_INTRANSITIVE},{"recover","get well",SQ_INTRANSITIVE},
    {"investigate","look into",SQ_ABSTRACT},{"perform","carry out",SQ_ABSTRACT},
    {"meet","encounter",0},{"obtain","acquire",0},
    {"recommend","suggest",SQ_ABSTRACT},{"announce","declare",SQ_ABSTRACT},
    {"marry","wed",0},{"die","pass away",SQ_INTRANSITIVE},
    {"escape","get away",SQ_INTRANSITIVE},{"collect","gather",0},
    {"divide","split",0},{"reduce","decrease",0},{"increase","raise",0},
    {"join","enlist in",SQ_ABSTRACT}
};
typedef struct {const char*verb,*noun;bool transitive,content;} SqNominal;
static const SqNominal sq_events[]={
    {"arrive","arrival",false,false},{"depart","departure",false,false},
    {"leave","departure",false,false},{"return","return",false,false},
    {"die","death",false,false},{"resign","resignation",false,false},
    {"appear","appearance",false,false},{"disappear","disappearance",false,false},
    {"collapse","collapse",false,false},{"graduate","graduation",false,false},
    {"retire","retirement",false,false},{"marry","marriage",false,false},
    {"begin","beginning",false,false},{"end","ending",false,false},
    {"decide","decision",false,true},{"choose","choice",false,true},
    {"recommend","recommendation",false,true},{"propose","proposal",false,true},
    {"announce","announcement",false,true},{"conclude","conclusion",false,true},
    {"construct","construction",true,false},{"build","construction",true,false},
    {"destroy","destruction",true,false},{"repair","repair",true,false},
    {"discover","discovery",true,false},{"publish","publication",true,false},
    {"open","opening",true,false},{"close","closure",true,false},
    {"introduce","introduction",true,false},{"approve","approval",true,false},
    {"reject","rejection",true,false}
};
typedef struct {const char*verb,*role;const char*of;} SqRole;
static const SqRole sq_roles[]={{"write","author","of"},{"direct","director","of"},{"compose","composer","of"},{"invent","inventor","of"},{"found","founder","of"},{"own","owner","of"},{"lead","leader","of"}};
typedef struct {const char*a,*b;} SqNoun;
static const SqNoun sq_nouns[]={
    {"occupation","profession"},{"occupation","job"},{"profession","job"},
    {"nickname","alias"},{"color","colour"},{"centre","center"},
    {"percentage","percent"},{"quantity","amount"},{"kind","type"},{"type","sort"},
    {"surname","last name"},{"first name","given name"},{"surname","family name"}
};

static bool sq_in(const char *s,const char *list){
    size_t n=strlen(s);for(const char*p=list;*p;){const char*e=strchr(p,'|');if(!e)e=p+strlen(p);if((size_t)(e-p)==n&&!memcmp(s,p,n))return true;p=*e?e+1:e;}return false;
}
static bool sq_char(unsigned char c){return isalnum(c)||c=='\''||c=='-';}
static bool sq_aux(const char*s){return sq_in(s,"is|are|am|was|were|do|does|did|have|has|had|can|could|will|would|shall|should|may|might|must");}
static bool sq_be(const char*s){return sq_in(s,"is|are|am|was|were");}
static bool sq_have(const char*s){return sq_in(s,"has|have|had");}
static bool sq_prep(const char*s){return sq_in(s,"to|in|on|at|from|for|by|with|about|of|into|onto|under|over|near|before|after|during|since|until|within|through|across|upon|toward|towards|between|among");}
static bool sq_article(const char*s){return sq_in(s,"a|an|the");}
static bool sq_stop(const char*s){return sq_aux(s)||sq_article(s)||sq_prep(s)||sq_in(s,"what|who|whom|whose|when|where|why|how|which|kind|type|sort|many|much|old|long|far|and|or|but|that|this|these|those|also|then|there|here|please");}
static bool sq_risk(const char*s){return sq_in(s,"not|never|no|neither|nor|didn't|doesn't|don't|isn't|wasn't|weren't|haven't|hadn't|cannot|can't|couldn't|wouldn't|shouldn't|if|unless|whether|may|might|could|would|should|possibly|perhaps|probably|allegedly|claim|claimed|believed|believe|think|thought|suppose|imagined|wanted|planned|hoped|tried|pretended|intend|intended|intends|plan|plans|hope|hopes|try|tries|attempt|attempted|attempts");}
static bool sq_pronoun(const char*s){return sq_in(s,"he|she|it|they|we|you|i|his|her|its|their|our|your|my");}
static int sq_scan(const char*s,SqWord*w,int cap){
    int n=0,sentence=0;
    for(const char*p=s;*p;){
        if(!sq_char((unsigned char)*p)){if(*p=='.'||*p=='?'||*p=='!'||*p=='\n')sentence++;p++;continue;}
        if(n>=cap)return -1;
        const char*a=p;while(sq_char((unsigned char)*p))p++;
        SqWord*t=w+n++;memset(t,0,sizeof(*t));t->a=a;t->z=p;t->sentence=sentence;t->proper=isupper((unsigned char)*a)!=0;
        size_t l=(size_t)(p-a);if(l>=SQ_KEY)l=SQ_KEY-1;for(size_t i=0;i<l;i++)t->key[i]=(char)tolower((unsigned char)a[i]);
        if(l>2&&!strcmp(t->key+l-2,"'s")){t->possessive=true;t->key[l-2]=0;}
    }return n;
}
static bool sq_equal(const SqWord*a,const SqWord*b){
    if(!strcmp(a->key,b->key))return true;
    if(a->proper||b->proper)return false;
    return lexical_noun_equal(a->key,b->key);
}
static bool sq_gap(const SqWord*a,const SqWord*b,const char*punct){for(const char*p=a->z;p<b->a;p++)if(strchr(punct,*p))return true;return false;}
static bool sq_suffix(const char*s,const char*tail){size_t n=strlen(s),m=strlen(tail);return n>m&&!strcmp(s+n-m,tail);}
static bool sq_regular(const char*lemma,unsigned form,char*out,size_t cap){
    size_t n=strlen(lemma);if(n<2||n+5>=cap)return false;
    strcpy(out,lemma);
    if(form==LX_BASE)return true;
    bool vowel_y=strchr("aeiou",lemma[n-2])!=NULL;
    bool y=lemma[n-1]=='y'&&!vowel_y;
    bool double_last=sq_in(lemma,"step|stop|plan|grab|drop|ship|slip|rip|trip|fit|chat|pat|tap|rub|hug|beg|nod|jog|pin|ban|trim|span|swap|plug|drag");
    if(form==LX_THIRD){
        if(y){strcpy(out+n-1,"ies");return true;}
        if(sq_suffix(lemma,"ch")||sq_suffix(lemma,"sh")||sq_suffix(lemma,"ss")||sq_suffix(lemma,"x")||sq_suffix(lemma,"z"))strcpy(out+n,"es");else strcpy(out+n,"s");
        return true;
    }
    if(form==LX_PAST||form==LX_PART){
        if(y){strcpy(out+n-1,"ied");return true;}
        if(lemma[n-1]=='e'){strcpy(out+n,"d");return true;}
        if(double_last){out[n]=lemma[n-1];out[n+1]=0;n++;}
        strcpy(out+n,"ed");return true;
    }
    if(form==LX_ING){
        if(sq_suffix(lemma,"ie")){strcpy(out+n-2,"ying");return true;}
        if(lemma[n-1]=='e'&&lemma[n-2]!='e'&&lemma[n-2]!='y')n--;
        else if(double_last){out[n]=lemma[n-1];n++;}
        strcpy(out+n,"ing");return true;
    }
    return false;
}
static bool sq_word_form(const Knowledge*k,const SqWord*w,const char*lemma,unsigned allowed,unsigned*form){
    if(!strcmp(w->key,lemma)&&(allowed&LX_BASE)){*form=LX_BASE;return true;}
    LexVerbs v={0};LexVerb out={0};if(!lexical_verbs(k,w->key,&v)||!lexical_select(&v,allowed,lemma,&out)){
        /* A recorded homographic inverse lemma must not erase a regular
         * spelling of this explicitly constrained relation. */
        if(!lexical_verb_known(k,lemma,LX_BASE))return false;
        const unsigned fs[]={LX_ING,LX_THIRD,LX_PAST,LX_PART};
        for(size_t i=0;i<sizeof(fs)/sizeof(*fs);i++)if(allowed&fs[i]){char x[SQ_KEY];if(sq_regular(lemma,fs[i],x,sizeof(x))&&!strcmp(w->key,x)){*form=fs[i];return true;}}
        return false;
    }
    unsigned x=out.forms&allowed;
    if((x&LX_ING)&&sq_suffix(w->key,"ing"))*form=LX_ING;
    else if((x&LX_PAST)&&!(allowed&LX_BASE))*form=LX_PAST;
    else if(x&LX_PART)*form=LX_PART;
    else if(x&LX_THIRD)*form=LX_THIRD;
    else if(x&LX_BASE)*form=LX_BASE;
    else if(x&LX_PAST)*form=LX_PAST;
    else return false;
    return true;
}
static int sq_parts(const char*phrase,char part[5][SQ_KEY]){
    int n=0;const char*p=phrase;
    while(*p&&n<5){while(*p==' ')p++;if(!*p)break;const char*z=strchr(p,' ');if(!z)z=p+strlen(p);size_t l=(size_t)(z-p);if(l>=SQ_KEY)return 0;memcpy(part[n],p,l);part[n++][l]=0;p=z;}
    return n;
}
static int sq_literal(const SqWord*w,int a,int z,const char*phrase){
    char part[5][SQ_KEY]={{0}};int n=sq_parts(phrase,part);
    if(n<=0||a+n>z)return 0;
    for(int i=0;i<n;i++)if(strcmp(w[a+i].key,part[i])||(i>0&&sq_gap(w+a+i-1,w+a+i,",;:!?.")))return 0;
    return n;
}
static int sq_lexical(const Knowledge*k,const SqWord*w,int a,int z,const char*phrase,unsigned allowed,unsigned*form){
    char part[5][SQ_KEY]={{0}};int n=sq_parts(phrase,part);
    if(n<=0||a+n>z||!sq_word_form(k,w+a,part[0],allowed,form))return 0;
    for(int i=1;i<n;i++)if(strcmp(w[a+i].key,part[i])||sq_gap(w+a+i-1,w+a+i,",;:!?."))return 0;
    return n;
}
static bool sq_append(ChatBuf*b,const SqWord*w,int a,int z){return a<z&&cb_addn(b,w[a].a,(size_t)(w[z-1].z-w[a].a));}
static void sq_add(char**out,size_t cap,size_t*n,ChatBuf*b,const char*original){
    char*s=cb_take(b);if(!s)return;
    if(*n>=cap||*n>=SQ_MAX_OUTPUT||strlen(s)>CHAT_QUERY_MAX||chat_equal(s,original)){free(s);return;}
    for(size_t i=0;i<*n;i++)if(chat_equal(out[i],s)){free(s);return;}
    out[(*n)++]=s;
}
static bool sq_question(const char*q,SqQuery*t){
    memset(t,0,sizeof(*t));t->n=sq_scan(q,t->w,SQ_QMAX);t->aux=t->verb=t->sub_a=t->sub_z=t->tail=-1;
    if(t->n<2||!sq_in(t->w[0].key,"what|who|whom|where|when|why|how|which"))return false;
    for(int i=0;i<t->n;i++)if(sq_risk(t->w[i].key))return false;
    for(int i=1;i<t->n;i++)if(sq_aux(t->w[i].key)){t->aux=i;break;}
    if(t->aux>=0){
        const char*a=t->w[t->aux].key;t->past=sq_in(a,"did|was|were|had");
        if(sq_be(a))t->form=LX_ING|LX_PART;
        else if(sq_have(a))t->form=LX_PART;
        else t->form=LX_BASE;
        t->sub_a=t->aux+1;
    }else t->form=LX_PAST|LX_THIRD|LX_BASE;
    return true;
}
static bool sq_nominal_span(const SqWord*w,int a,int z){
    if(a<0||a>=z||z-a>12)return false;
    for(int i=a;i<z;i++)if(sq_aux(w[i].key)||sq_in(w[i].key,"and|or|but|because|who|which|when|where|why"))return false;
    return true;
}
static bool sq_record_predicate(const Knowledge*k,SqQuery*q,int p,int len,unsigned form){
    if(p<1||len<1||p+len>q->n)return false;
    if(p>0&&(sq_article(q->w[p-1].key)||sq_prep(q->w[p-1].key)))return false;
    if(q->w[p].proper&&p>1)return false;
    if(q->aux>=0){
        if(p<=q->sub_a||!sq_nominal_span(q->w,q->sub_a,p))return false;
        /* Do not replace an earlier nominal in a longer definite subject
         * or treat a later embedded predicate as the questioned action. */
        if(p+len<q->n&&sq_aux(q->w[p+len].key))return false;
        for(int h=q->sub_a;h<p;h++)if(h>q->sub_a&&lexical_verb_known(k,q->w[h].key,LX_PAST|LX_THIRD|LX_ING)&&!q->w[h].proper&&!sq_article(q->w[h-1].key)&&!sq_prep(q->w[h-1].key)&&!sq_in(q->w[h].key,"red|green|blue|small|large|old|young"))return false;
        q->sub_z=p;q->passive=sq_be(q->w[q->aux].key)&&form==LX_PART;
    }else{
        if(!sq_in(q->w[0].key,"who|what|which")||p!=1)return false;
        q->sub_a=q->sub_z=-1;q->past=form==LX_PAST;
    }
    q->verb=p;q->tail=p+len;q->form=form;return true;
}
static bool sq_assertive(const SqWord*w,int a,int z,const char*body){
    for(int i=a;i<z;i++)if(sq_risk(w[i].key))return false;
    const char*p=w[z-1].z;while(*p&&isspace((unsigned char)*p)&&*p!='\n')p++;if(*p=='?')return false;
    (void)body;return true;
}
static bool sq_contains_word(const SqWord*w,int a,int z,const SqWord*q){for(int j=a;j<z;j++)if(sq_equal(w+j,q))return true;return false;}
static bool sq_anchors(const SqWord*w,int a,int z,const SqQuery*q){
    /* Every overt participant and nominal modifier must occur in the same
     * candidate source unit. Question interrogative slots are not anchors. */
    if(q->sub_a>=0&&q->sub_z>q->sub_a){
        for(int i=q->sub_a;i<q->sub_z;i++)if(!sq_stop(q->w[i].key)&&!sq_contains_word(w,a,z,q->w+i))return false;
    }
    if(q->tail>=0)for(int i=q->tail;i<q->n;i++)if(!sq_stop(q->w[i].key)&&!sq_contains_word(w,a,z,q->w+i))return false;
    return true;
}
static bool sq_abstract_word(const char*s){
    return sq_in(s,"meeting|event|appointment|plan|trip|journey|project|work|task|job|assignment|report|application|request|question|answer|proposal|decision|idea|truth|secret|information|problem|issue|matter|case|program|programme|ceremony|concert|class|party|visit|performance|operation|investigation|agreement|contract|message|competition|lesson|exam|examination|study|research|paper");
}
static bool sq_body_predicate(const Knowledge*k,const char*body,const SqWord*w,int n,const SqQuery*q,const char*target,unsigned flags){
    for(int a=0;a<n;){
        int z=a+1;while(z<n&&w[z].sentence==w[a].sentence)z++;
        if(sq_assertive(w,a,z,body)&&sq_anchors(w,a,z,q)){
            for(int i=a;i<z;i++){
                unsigned f=0;int len=sq_lexical(k,w,i,z,target,LX_BASE|LX_THIRD|LX_PAST|LX_PART|LX_ING,&f);
                if(!len)continue;
                if(i>a&&(sq_article(w[i-1].key)||w[i-1].possessive||sq_in(w[i-1].key,"his|her|its|my|your|our|their")))continue;
                if(flags&SQ_ABSTRACT){
                    bool abstract=false;
                    for(int j=i+len;j<z&&j<i+len+8;j++){if(sq_abstract_word(w[j].key)||!strcmp(w[j].key,"that"))abstract=true;if(j>i+len&&sq_gap(w+j-1,w+j,",;"))break;}
                    if(!abstract)continue;
                }
                return true;
            }
        }a=z;
    }return false;
}
static bool sq_body_literal(const char*body,const SqWord*w,int n,const SqQuery*q,const char*target){
    for(int a=0;a<n;){int z=a+1;while(z<n&&w[z].sentence==w[a].sentence)z++;
        if(sq_assertive(w,a,z,body)&&sq_anchors(w,a,z,q)){
            for(int i=a;i<z;i++)if(sq_literal(w,i,z,target))return true;
        }a=z;
    }return false;
}
static bool sq_intransitive(const SqQuery*q){
    /* A phrasal intransitive substitution must not discard an object. */
    return q->tail>=q->n||sq_prep(q->w[q->tail].key)||sq_in(q->w[q->tail].key,"then|there|here|again|today|yesterday|tomorrow|away|early|late");
}
static bool sq_abstract(const SqQuery*q){
    if(q->tail>=q->n)return sq_in(q->w[0].key,"why|when|what|how");
    for(int i=q->tail;i<q->n;i++)if(sq_abstract_word(q->w[i].key))return true;
    return false;
}
static char *sq_realize_phrase(const Knowledge*k,const char*target,unsigned form){
    char part[5][SQ_KEY]={{0}};int n=sq_parts(target,part);if(n<=0)return NULL;
    char*word=NULL;if(form==LX_BASE)word=chat_dup(part[0]);else if(!lexical_realize(k,part[0],form,&word)){
        char x[SQ_KEY];if(!lexical_verb_known(k,part[0],LX_BASE)||!sq_regular(part[0],form,x,sizeof(x)))return NULL;word=chat_dup(x);
    }
    if(!word)return NULL;
    ChatBuf b={0};cb_add(&b,word);free(word);for(int i=1;i<n;i++){cb_add(&b," ");cb_add(&b,part[i]);}
    return cb_take(&b);
}
static void sq_splice(const char*original,const SqQuery*q,int a,int z,const char*replacement,char**out,size_t cap,size_t*n){
    ChatBuf b={0};cb_addn(&b,original,(size_t)(q->w[a].a-original));cb_add(&b,replacement);cb_add(&b,q->w[z-1].z);sq_add(out,cap,n,&b,original);
}
static void sq_verb_views(const Knowledge*k,const char*body,const SqWord*w,int n,const SqQuery*raw,const char*original,char**out,size_t cap,size_t*count){
    for(size_t h=0;h<sizeof(sq_verbs)/sizeof(*sq_verbs);h++)for(int direction=0;direction<2;direction++){
        const SqPair*p=sq_verbs+h;const char*from=direction?p->right:p->left,*target=direction?p->left:p->right;
        for(int i=raw->aux>=0?raw->aux+1:1;i<raw->n;i++){
            unsigned form=0;int len=sq_lexical(k,raw->w,i,raw->n,from,raw->form,&form);if(!len)continue;
            SqQuery q=*raw;if(!sq_record_predicate(k,&q,i,len,form))continue;
            if((p->flags&SQ_INTRANSITIVE)&&!sq_intransitive(&q))continue;
            if((p->flags&SQ_ABSTRACT)&&!sq_abstract(&q))continue;
            if((p->flags&SQ_NO_PASSIVE)&&q.passive)continue;
            if(!sq_body_predicate(k,body,w,n,&q,target,p->flags))continue;
            char*replacement=sq_realize_phrase(k,target,form);if(!replacement)continue;
            sq_splice(original,&q,i,i+len,replacement,out,cap,count);free(replacement);
        }
    }
}
static void sq_noun_views(const char*body,const SqWord*w,int n,const SqQuery*raw,const char*original,char**out,size_t cap,size_t*count){
    /* Restrict to explicit property labels or "kind/type/sort of". */
    for(size_t h=0;h<sizeof(sq_nouns)/sizeof(*sq_nouns);h++)for(int direction=0;direction<2;direction++){
        const char*from=direction?sq_nouns[h].b:sq_nouns[h].a,*target=direction?sq_nouns[h].a:sq_nouns[h].b;
        for(int i=1;i<raw->n;i++){
            int len=sq_literal(raw->w,i,raw->n,from);if(!len)continue;
            bool kind=sq_in(from,"kind|type|sort")&&i==1&&i+len<raw->n&&!strcmp(raw->w[i+len].key,"of");
            bool label=i==1&&i+len==raw->aux;
            bool possessive=raw->aux>=0&&i>raw->aux+1&&raw->w[i-1].possessive&&i+len==raw->n;
            bool of=raw->aux>=0&&i==raw->aux+2&&sq_article(raw->w[i-1].key)&&i+len<raw->n&&!strcmp(raw->w[i+len].key,"of");
            if(!kind&&!label&&!possessive&&!of)continue;
            SqQuery q=*raw;q.sub_a=q.sub_z=-1;q.tail=-1;
            if(possessive){q.sub_a=raw->aux+1;q.sub_z=i;}
            else if(of){q.sub_a=i+len+1;q.sub_z=raw->n;}
            else if(raw->aux>=0){q.sub_a=raw->aux+1;q.sub_z=raw->n;}
            if(!sq_body_literal(body,w,n,&q,target))continue;
            sq_splice(original,&q,i,i+len,target,out,cap,count);
        }
    }
}
static bool sq_actor_phrase(const SqWord*w,int a,int z){
    if(!sq_nominal_span(w,a,z))return false;
    for(int i=a;i<z;i++)if(sq_pronoun(w[i].key)||w[i].possessive||sq_prep(w[i].key))return false;
    return true;
}
static bool sq_actor_append(ChatBuf*b,const SqWord*w,int a,int z,bool strip_possessive){
    if(a<0||a>=z)return false;
    if(!strip_possessive||!w[z-1].possessive)return sq_append(b,w,a,z);
    return cb_addn(b,w[a].a,(size_t)(w[z-1].z-w[a].a-2));
}
static void sq_nominal_forward(const Knowledge*k,const char*body,const SqWord*w,int n,const SqQuery*raw,const char*original,char**out,size_t cap,size_t*count){
    if(raw->aux<0||!sq_in(raw->w[raw->aux].key,"did|does|do")||!sq_in(raw->w[0].key,"when|why|what"))return;
    for(size_t h=0;h<sizeof(sq_events)/sizeof(*sq_events);h++){
        const SqNominal*p=sq_events+h;
        if(!strcmp(raw->w[0].key,"what")&&!p->content)continue;
        for(int i=raw->aux+2;i<raw->n;i++){
            unsigned f=0;int len=sq_lexical(k,raw->w,i,raw->n,p->verb,LX_BASE,&f);if(len!=1)continue;
            SqQuery q=*raw;if(!sq_record_predicate(k,&q,i,len,f)||!sq_actor_phrase(q.w,q.sub_a,q.sub_z))continue;
            bool object=q.tail<q.n;if(object!=p->transitive||(p->content&&object))continue;
            if(object&&!sq_nominal_span(q.w,q.tail,q.n))continue;
            if(!sq_body_literal(body,w,n,&q,p->noun))continue;
            ChatBuf b={0};
            if(!strcmp(q.w[0].key,"why"))cb_add(&b,q.past?"What was the reason for ":"What is the reason for ");
            else if(!strcmp(q.w[0].key,"when"))cb_add(&b,q.past?"When was ":"When is ");
            else cb_add(&b,q.past?"What was ":"What is ");
            sq_actor_append(&b,q.w,q.sub_a,q.sub_z,false);cb_add(&b,"'s ");cb_add(&b,p->noun);
            if(object){cb_add(&b," of ");sq_append(&b,q.w,q.tail,q.n);}
            cb_add(&b,"?");sq_add(out,cap,count,&b,original);
        }
    }
}
static void sq_nominal_reverse(const Knowledge*k,const char*body,const SqWord*w,int n,const SqQuery*raw,const char*original,char**out,size_t cap,size_t*count){
    if(raw->aux<0||!sq_in(raw->w[raw->aux].key,"was|is"))return;
    bool reason=raw->n>5&&!strcmp(raw->w[0].key,"what")&&raw->aux==1&&!strcmp(raw->w[2].key,"the")&&!strcmp(raw->w[3].key,"reason")&&!strcmp(raw->w[4].key,"for");
    if(!reason&&!sq_in(raw->w[0].key,"what|when"))return;
    int a=reason?5:raw->aux+1;
    for(size_t h=0;h<sizeof(sq_events)/sizeof(*sq_events);h++){
        const SqNominal*p=sq_events+h;
        if(!reason&&!strcmp(raw->w[0].key,"what")&&!p->content)continue;
        for(int i=a+1;i<raw->n;i++)if(!strcmp(raw->w[i].key,p->noun)&&raw->w[i-1].possessive){
            int tail=i+1;if(p->transitive){if(tail>=raw->n||strcmp(raw->w[tail].key,"of"))continue;tail++;if(tail>=raw->n||!sq_nominal_span(raw->w,tail,raw->n))continue;}else if(tail!=raw->n)continue;
            if(!sq_nominal_span(raw->w,a,i))continue;
            bool invalid=false;for(int j=a;j<i;j++)if(sq_pronoun(raw->w[j].key)||sq_prep(raw->w[j].key))invalid=true;if(invalid)continue;
            SqQuery q=*raw;q.sub_a=a;q.sub_z=i;q.tail=tail;
            if(!sq_body_predicate(k,body,w,n,&q,p->verb,0))continue;
            ChatBuf b={0};cb_add(&b,reason?"Why ":!strcmp(raw->w[0].key,"when")?"When ":"What ");
            cb_add(&b,raw->past?"did ":"does ");sq_actor_append(&b,raw->w,a,i,true);cb_add(&b," ");cb_add(&b,p->verb);
            if(p->transitive){cb_add(&b," ");sq_append(&b,raw->w,tail,raw->n);}
            cb_add(&b,"?");sq_add(out,cap,count,&b,original);
        }
    }
}
static void sq_role_views(const Knowledge*k,const char*body,const SqWord*w,int n,const SqQuery*raw,const char*original,char**out,size_t cap,size_t*count){
    if(strcmp(raw->w[0].key,"who"))return;
    for(size_t i=0;i<sizeof(sq_roles)/sizeof(*sq_roles);i++){
        const SqRole*r=sq_roles+i;
        if(raw->aux<0&&raw->n>2){
            unsigned f=0;if(sq_lexical(k,raw->w,1,raw->n,r->verb,LX_PAST|LX_THIRD,&f)!=1||!sq_nominal_span(raw->w,2,raw->n))continue;
            SqQuery q=*raw;q.sub_a=2;q.sub_z=q.n;q.tail=-1;
            if(!sq_body_literal(body,w,n,&q,r->role))continue;
            ChatBuf b={0};cb_add(&b,f==LX_PAST?"Who was the ":"Who is the ");cb_add(&b,r->role);cb_add(&b," ");cb_add(&b,r->of);cb_add(&b," ");sq_append(&b,raw->w,2,raw->n);cb_add(&b,"?");
            sq_add(out,cap,count,&b,original);
        }else if(raw->aux==1&&sq_be(raw->w[1].key)&&raw->n>5&&!strcmp(raw->w[2].key,"the")&&!strcmp(raw->w[3].key,r->role)&&!strcmp(raw->w[4].key,r->of)&&sq_nominal_span(raw->w,5,raw->n)){
            SqQuery q=*raw;q.sub_a=5;q.sub_z=q.n;q.tail=-1;
            if(!sq_body_predicate(k,body,w,n,&q,r->verb,0))continue;
            char*verb=sq_realize_phrase(k,r->verb,raw->past?LX_PAST:LX_THIRD);if(!verb)continue;
            ChatBuf b={0};cb_add(&b,"Who ");cb_add(&b,verb);free(verb);cb_add(&b," ");sq_append(&b,raw->w,5,raw->n);cb_add(&b,"?");
            sq_add(out,cap,count,&b,original);
        }
    }
}
size_t reading_semantic_query_views(const Knowledge*k,const char*body,const char*q,char**out,size_t cap){
    if(!k||!body||!q||!out||!cap||strlen(body)>CHAT_DOCUMENT_MAX||strlen(q)>CHAT_QUERY_MAX)return 0;
    SqQuery query;if(!sq_question(q,&query))return 0;
    size_t max=strlen(body)+1;if(max>SQ_DMAX)max=SQ_DMAX;
    SqWord*w=calloc(max,sizeof(*w));if(!w)return 0;
    int n=sq_scan(body,w,(int)max);if(n<=0){free(w);return 0;}
    size_t count=0;
    sq_verb_views(k,body,w,n,&query,q,out,cap,&count);
    sq_noun_views(body,w,n,&query,q,out,cap,&count);
    sq_nominal_forward(k,body,w,n,&query,q,out,cap,&count);
    sq_nominal_reverse(k,body,w,n,&query,q,out,cap,&count);
    sq_role_views(k,body,w,n,&query,q,out,cap,&count);
    free(w);return count;
}
