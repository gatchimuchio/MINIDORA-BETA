/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 資料内の言及と直前質問・採用回答から、質問の省略・指示の候補を
 * 構成する。候補は事実でも判断でもない。原文への再照合を要求し、
 * 呼出側は既存の意味解析による採用済み回答を置換しない。 */
#define CTX_WORDS 96u
#define CTX_TERMS 12u
typedef struct {const char *a,*z;} CtxWord;
typedef struct {char *s;bool person,plural,answer;} CtxTerm;
static bool ctx_char(unsigned char c){return isalnum(c)||c>=128||c=='\''||c=='-';}
static bool ctx_ieq_n(const char *a,const char *b,size_t n){
    for(size_t i=0;i<n;i++)if(!a[i]||!b[i]||tolower((unsigned char)a[i])!=tolower((unsigned char)b[i]))return false;
    return true;
}
static bool ctx_word(CtxWord w,const char *s){
    return (size_t)(w.z-w.a)==strlen(s)&&ctx_ieq_n(w.a,s,strlen(s));
}
static bool ctx_in(CtxWord w,const char *const *items,size_t n){
    for(size_t i=0;i<n;i++)if(ctx_word(w,items[i]))return true;
    return false;
}
#define CTX_IN(w,a) ctx_in((w),(a),sizeof(a)/sizeof(*(a)))
static size_t ctx_words(const char *s,CtxWord *w,size_t cap){
    size_t n=0;
    while(*s){
        while(*s&&!ctx_char((unsigned char)*s))s++;
        if(!*s)break;
        if(n==cap)return cap;
        w[n].a=s;
        while(*s&&ctx_char((unsigned char)*s))s++;
        w[n++].z=s;
    }
    return n;
}
static bool ctx_equal_word(CtxWord a,CtxWord b){size_t n=(size_t)(a.z-a.a);return n==(size_t)(b.z-b.a)&&ctx_ieq_n(a.a,b.a,n);}
static bool ctx_wh(CtxWord w){
    static const char *const xs[]={"who","whom","whose","what","which","where","when","why","how"};
    return CTX_IN(w,xs);
}
static bool ctx_aux(CtxWord w){
    static const char *const xs[]={"is","am","are","was","were","do","does","did","have","has","had","will","would","can","could","shall","should","may","might","must"};
    return CTX_IN(w,xs);
}
static bool ctx_do(CtxWord w){return ctx_word(w,"do")||ctx_word(w,"does")||ctx_word(w,"did");}
static bool ctx_det(CtxWord w){static const char *const xs[]={"the","a","an","some","any","this","that","these","those","each","every","both","his","her","its","their"};return CTX_IN(w,xs);}
static bool ctx_connector(CtxWord w){static const char *const xs[]={"in","on","at","by","from","to","of","for","with","about","over","under","and","or","but","because","if","unless","when","where","which","who","that","then","there","than","before","after","during","as","while"};return CTX_IN(w,xs);}
static int ctx_pronoun(CtxWord w){
    static const char *const human[]={"he","she","him","her","his","hers"};
    static const char *const singular[]={"it","its","itself","this","that"};
    static const char *const plural[]={"they","them","their","theirs","themselves","these","those"};
    if(CTX_IN(w,human))return 1;
    if(CTX_IN(w,singular))return 2;
    if(CTX_IN(w,plural))return 3;
    return 0;
}
static bool ctx_possess(CtxWord w,CtxWord next){
    static const char *const xs[]={"his","its","their"};
    if(CTX_IN(w,xs))return true;
    if(ctx_word(w,"her")&&next.a&&!ctx_connector(next)&&!ctx_aux(next)&&!ctx_pronoun(next))return true;
    return false;
}
static bool ctx_source(const char *body,const char *term){
    CtxWord w[16];size_t n=ctx_words(term,w,16);
    if(!n||n==16)return false;
    const char *p=body;
    while(*p){
        while(*p&&!ctx_char((unsigned char)*p))p++;
        if(!*p)break;
        const char *a=p;
        while(*p&&ctx_char((unsigned char)*p))p++;
        if(!ctx_equal_word((CtxWord){a,p},w[0]))continue;
        const char *t=p;size_t i=1;
        for(;i<n;i++){
            /* A lexical name may be separated by spaces, not by a
             * sentence boundary or an independently introduced clause. */
            while(isspace((unsigned char)*t))t++;
            const char *b=t;while(ctx_char((unsigned char)*t))t++;
            if(!ctx_equal_word((CtxWord){b,t},w[i]))break;
        }
        if(i==n)return true;
    }
    return false;
}
static bool ctx_verb(const Knowledge*k,CtxWord w,unsigned allowed){
    char*s=chat_slice(w.a,(size_t)(w.z-w.a));if(!s)return false;
    bool v=lexical_verb_known(k,s,allowed);free(s);return v;
}
static bool ctx_np(const Knowledge*k,const char *s,bool *person,bool *plural){
    if(!s||!*s||strlen(s)>180||strpbrk(s,"\n\r?!;:(){}[]"))return false;
    CtxWord w[16];size_t n=ctx_words(s,w,16);if(!n||n>10||ctx_pronoun(w[0])||isdigit((unsigned char)*w[0].a))return false;
    if(ctx_connector(w[0])||ctx_aux(w[0])||ctx_wh(w[0])||ctx_det(w[n-1]))return false;
    for(size_t i=0;i<n;i++){
        if(ctx_pronoun(w[i])||ctx_aux(w[i])||ctx_wh(w[i]))return false;
        if(ctx_connector(w[i])&&!ctx_word(w[i],"of")&&!ctx_word(w[i],"and"))return false;
    }
    bool proper=isupper((unsigned char)*w[0].a)!=0&&!ctx_det(w[0]);
    if(!proper&&!ctx_det(w[0])&&n>1&&ctx_verb(k,w[0],LX_BASE|LX_PAST|LX_THIRD|LX_ING))return false;
    char *head=chat_slice(w[n-1].a,(size_t)(w[n-1].z-w[n-1].a));if(!head)return false;
    LexSenses possible={0};
    *person=proper||(k&&k->lexicon&&lexicon_narrow(k->lexicon,head,"person",&possible)&&possible.n&&!possible.limited);
    *plural=lexical_nominal_plural(head);
    for(size_t i=1;i<n;i++)if(ctx_word(w[i],"and"))*plural=true;
    free(head);return true;
}
static char *ctx_source_np(const Knowledge*k,const char *body,const char *s,bool *person,bool *plural){
    if(!s)return NULL;
    CtxWord w[16];size_t n=ctx_words(s,w,16);if(!n||n==16)return NULL;
    char *t=chat_slice(w[0].a,(size_t)(w[n-1].z-w[0].a));
    if(!t)return NULL;
    if(!ctx_np(k,t,person,plural)){free(t);return NULL;}
    if(ctx_source(body,t))return t;
    if(n>1&&ctx_det(w[0])){
        char *bare=chat_slice(w[1].a,(size_t)(w[n-1].z-w[1].a));
        bool found=bare&&ctx_source(body,bare);free(bare);
        if(found)return t;
    }
    free(t);return NULL;
}
static void ctx_add_term(const Knowledge*k,const char*body,CtxTerm *terms,size_t *n,const char *s,bool answer){
    if(*n==CTX_TERMS)return;
    bool person=false,plural=false;
    char*t=ctx_source_np(k,body,s,&person,&plural);if(!t)return;
    for(size_t i=0;i<*n;i++)if(chat_equal(terms[i].s,t)){terms[i].answer|=answer;free(t);return;}
    terms[(*n)++]=(CtxTerm){t,person,plural,answer};
}
/* Construct the prior subject from its grammatical slot even if the
 * preceding answer was not established. The phrase must occur in source. */
static char *ctx_subject(const Knowledge*k,const char*body,const CtxWord *w,size_t n,size_t *a,size_t *z){
    if(n<2||n==CTX_WORDS)return NULL;
    size_t p=0;while(p<n&&p<8&&!ctx_aux(w[p]))p++;
    if(p>=n||p>=8||p+1>=n||ctx_pronoun(w[p+1]))return NULL;
    size_t first=p+1,last=first+1;
    if(isupper((unsigned char)*w[first].a)&&!ctx_det(w[first])){
        while(last<n&&last-first<7&&isupper((unsigned char)*w[last].a)&&!ctx_connector(w[last])&&!ctx_aux(w[last]))last++;
    }else if(ctx_det(w[first])){
        /* Subject ending before a verb, complement preposition or
         * clause boundary. The source occurrence licenses the NP. */
        if(first+1>=n)return NULL;
        last++;
        char *best=NULL;size_t best_end=0;
        for(size_t e=last;e<=n&&e-first<=7;e++){
            if(e>last&&(ctx_connector(w[e-1])||ctx_aux(w[e-1])||ctx_verb(k,w[e-1],LX_PAST|LX_THIRD|LX_ING)))break;
            if(e<n&&ctx_do(w[p])&&!ctx_verb(k,w[e],LX_BASE))continue;
            if(e<n&&!ctx_do(w[p])&&!ctx_connector(w[e])&&!ctx_verb(k,w[e],LX_BASE|LX_PAST|LX_THIRD|LX_ING))continue;
            bool person=false,plural=false;
            char *phrase=chat_slice(w[first].a,(size_t)(w[e-1].z-w[first].a));
            char *found=phrase?ctx_source_np(k,body,phrase,&person,&plural):NULL;
            free(phrase);
            if(found){free(best);best=found;best_end=e;}
        }
        if(best){*a=first;*z=best_end;return best;}
    }
    if(last>n||last<=first||(last==n&&ctx_do(w[p])))return NULL;
    if(last<n&&ctx_do(w[p])&&!ctx_verb(k,w[last],LX_BASE))return NULL;
    char *phrase=chat_slice(w[first].a,(size_t)(w[last-1].z-w[first].a));
    bool person=false,plural=false;char *found=phrase?ctx_source_np(k,body,phrase,&person,&plural):NULL;free(phrase);
    if(found){*a=first;*z=last;}return found;
}
static bool ctx_prior_answer(const ReadIndex*index,const char **answer){
    *answer=NULL;
    if(index->recent_answer&&*index->recent_answer){*answer=index->recent_answer;return true;}
    /* Independently adopted source spans may not have a bound graph
       cursor. Recover their answer only when the exact prior question
       owns it, with a supplied-source document. */
    if(!index->recent_question)return false;
    for(size_t i=index->accepted.n;i;i--){
        const ResultItem*x=&index->accepted.items[i-1];
        if(x->kind!=RESULT_SOURCE_ANSWER||!x->supplied||!x->document||!*x->document||!x->subject||
           !chat_equal(x->subject,index->recent_question)||!x->value)continue;
        if(*answer&&!chat_equal(*answer,x->value)){*answer=NULL;return false;}
        *answer=x->value;
    }
    return *answer!=NULL;
}
static bool ctx_answer_np(const Knowledge*k,const char*s){
    if(!s||chat_equal(s,"Yes")||chat_equal(s,"No")||chat_equal(s,"unknown"))return false;
    bool person=false,plural=false;
    return ctx_np(k,s,&person,&plural);
}
static void ctx_output(char**out,size_t cap,size_t*n,const char*original,ChatBuf *b){
    char*s=cb_take(b);if(!s)return;
    size_t z=strlen(s);
    if(!z||z>1024||*n>=cap||chat_equal(s,original)){free(s);return;}
    for(size_t i=0;i<*n;i++)if(chat_equal(out[i],s)){free(s);return;}
    out[(*n)++]=s;
}
static bool ctx_prefix(ChatBuf*b,const CtxWord*w,size_t a,size_t z){
    return z>a&&cb_addn(b,w[a].a,(size_t)(w[z-1].z-w[a].a));
}
static bool ctx_simple_answer(const char*s){
    return s&&*s&&strlen(s)<=180&&!strpbrk(s,"\r\n?!;:()[]");
}
static const char *ctx_det_to_definite(const char*s){
    if(strlen(s)>2&&ctx_ieq_n(s,"a ",2))return s+2;
    if(strlen(s)>3&&ctx_ieq_n(s,"an ",3))return s+3;
    return s;
}
static bool ctx_add_np(ChatBuf*b,const char*s){
    const char*t=ctx_det_to_definite(s);
    return (t==s||cb_add(b,"the "))&&cb_add(b,t);
}
static bool ctx_compatible(CtxWord w,const CtxTerm *t){
    int kind=ctx_pronoun(w);
    if(kind==1)return t->person&&!t->plural;
    if(kind==2)return !t->plural;
    return kind==3&&t->plural;
}
static bool ctx_same_ref(CtxWord a,CtxWord b){
    int x=ctx_pronoun(a),y=ctx_pronoun(b);if(!x||x!=y)return false;
    if(x!=1)return true;
    static const char*const male[]={"he","him","his"};
    static const char*const female[]={"she","her","hers"};
    return (CTX_IN(a,male)&&CTX_IN(b,male))||(CTX_IN(a,female)&&CTX_IN(b,female));
}
static void ctx_replace_refs(const char*question,const CtxWord*w,size_t n,size_t p,const CtxTerm*t,size_t p2,const CtxTerm*t2,const char*location,bool place,char**out,size_t cap,size_t*used){
    ChatBuf b={0};const char *at=question;bool ok=true;
    for(size_t i=0;i<n&&ok;i++){
        const CtxTerm *term=ctx_same_ref(w[p],w[i])?t:(t2&&ctx_same_ref(w[p2],w[i])?t2:NULL);
        if(!term){
            if(location&&((place&&ctx_word(w[i],"there"))||(!place&&ctx_word(w[i],"then")))){
                CtxWord aw[16];size_t an=ctx_words(location,aw,16);
                ok=cb_addn(&b,at,(size_t)(w[i].a-at));
                if(ok&&an&&an<16&&!ctx_connector(aw[0]))ok=cb_add(&b,place?"in ":"at ");
                if(ok)ok=cb_add(&b,location);
                at=w[i].z;
            }
            continue;
        }
        /* Demonstratives used as determiners are not standalone
           referents: "this house" stays an explicit noun phrase. */
        if((ctx_word(w[i],"this")||ctx_word(w[i],"that")||ctx_word(w[i],"these")||ctx_word(w[i],"those"))&&i+1<n&&
           !ctx_aux(w[i+1])&&!ctx_connector(w[i+1])&&!ctx_wh(w[i+1])&&i>0&&!ctx_aux(w[i-1]))continue;
        CtxWord next={0};if(i+1<n)next=w[i+1];
        ok=cb_addn(&b,at,(size_t)(w[i].a-at))&&ctx_add_np(&b,term->s);
        if(ok&&ctx_possess(w[i],next)){size_t len=strlen(term->s);ok=cb_add(&b,(len&&term->s[len-1]=='s'&&term->plural)?"'":"'s");}
        at=w[i].z;
    }
    if(ok)ok=cb_add(&b,at);
    if(ok)ctx_output(out,cap,used,question,&b);else free(b.s);
}
static bool ctx_adjunct(CtxWord w){
    static const char*const xs[]={"where","when","why","how"};
    return CTX_IN(w,xs);
}
static void ctx_role(const Knowledge*k,const char*question,const CtxWord*w,size_t n,const CtxWord*old,size_t m,const char*answer,char**out,size_t cap,size_t*used){
    if(!m||m==CTX_WORDS||!n||!ctx_adjunct(w[0]))return;
    /* Only a role-only question or an event demonstrative continuation
       changes the requested coordinate of the same proposition. */
    bool bare=n==1||(n==2&&ctx_word(w[1],"so"));
    bool event=n>=4&&n<=6&&ctx_aux(w[1])&&ctx_pronoun(w[2])&&
        (ctx_word(w[3],"happen")||ctx_word(w[3],"occur")||ctx_word(w[3],"happened")||ctx_word(w[3],"occurred"));
    if(!bare&&!event)return;
    size_t a=ctx_adjunct(old[0])?1:0;
    bool old_wh=ctx_wh(old[0]);
    if(a<m&&ctx_aux(old[a])){
        ChatBuf b={0};bool ok=ctx_prefix(&b,w,0,1)&&cb_add(&b," ")&&ctx_prefix(&b,old,a,m);
        if(ok&&ctx_simple_answer(answer)&&ctx_adjunct(old[0])&&!ctx_equal_word(w[0],old[0])){
            CtxWord aw[16];size_t an=ctx_words(answer,aw,16);
            /* Preserve known temporal/location conditions in their
               literal prepositional form. */
            if(an&&an<16&&ctx_connector(aw[0])&&(ctx_word(old[0],"where")||ctx_word(old[0],"when")))ok=cb_add(&b," ")&&cb_add(&b,answer);
        }
        if(ok)ok=cb_add(&b,"?");
        if(ok)ctx_output(out,cap,used,question,&b);else free(b.s);
    }else if(old_wh&&m>2&&ctx_aux(old[1])){
        /* What/which did X acquire? -> When did X acquire [answer]? */
        if(!ctx_simple_answer(answer)||!ctx_answer_np(k,answer)||!ctx_do(old[1])||
           (!ctx_word(old[0],"what")&&!ctx_word(old[0],"which")))return;
        ChatBuf b={0};bool ok=ctx_prefix(&b,w,0,1)&&cb_add(&b," ")&&ctx_prefix(&b,old,1,m);
        if(ok&&ctx_word(old[m-1],"do")){free(b.s);return;}
        if(ok)ok=cb_add(&b," ")&&ctx_add_np(&b,answer)&&cb_add(&b,"?");
        if(ok)ctx_output(out,cap,used,question,&b);else free(b.s);
    }else if(old_wh&&ctx_word(old[0],"who")&&ctx_answer_np(k,answer)&&m>1){
        /* Subject-gap prior question: use the adopted noun and normalize
           the finite verb through the shared lexical morphology. */
        char *verb=chat_slice(old[1].a,(size_t)(old[1].z-old[1].a));
        LexVerbs v={0};LexVerb selected={0};unsigned form=0;
        if(verb&&lexical_verbs(k,verb,&v)&&!v.limited){
            if(lexical_select(&v,LX_PAST,NULL,&selected)&&selected.known)form=LX_PAST;
            else if(lexical_select(&v,LX_THIRD,NULL,&selected)&&selected.known)form=LX_THIRD;
            else if(lexical_select(&v,LX_BASE,NULL,&selected)&&selected.known)form=LX_BASE;
        }
        free(verb);if(!form)return;
        ChatBuf b={0};bool ok=ctx_prefix(&b,w,0,1)&&cb_fmt(&b," %s ",form==LX_PAST?"did":form==LX_THIRD?"does":"do")&&
            ctx_add_np(&b,answer)&&cb_fmt(&b," %s",selected.lemma);
        if(ok&&m>2)ok=cb_add(&b," ")&&ctx_prefix(&b,old,2,m);
        if(ok)ok=cb_add(&b,"?");
        if(ok)ctx_output(out,cap,used,question,&b);else free(b.s);
    }
}
static void ctx_parallel(const Knowledge*k,const char*body,const char*question,const CtxWord*w,size_t n,const char*prior,const CtxWord*old,size_t m,size_t a,size_t z,char**out,size_t cap,size_t*used){
    if(!a||z<=a||z>m||n<2||!prior)return;
    size_t p=0;
    if(ctx_word(w[0],"and"))p++;
    if(p+2<n&&(ctx_word(w[p],"what")||ctx_word(w[p],"how"))&&ctx_word(w[p+1],"about"))p+=2;
    else if(p==0)return;
    if(p>=n||n-p>8)return;
    char*s=chat_slice(w[p].a,(size_t)(w[n-1].z-w[p].a));bool person=false,plural=false;
    char *term=s?ctx_source_np(k,body,s,&person,&plural):NULL;free(s);if(!term)return;
    /* Adapt only auxiliary agreement in an explicit parallel-subject
       request. Preserve the prior predicate and all other conditions. */
    const char *aux=NULL;
    if(ctx_word(old[a-1],"is")||ctx_word(old[a-1],"are"))aux=plural?"are":"is";
    else if(ctx_word(old[a-1],"was")||ctx_word(old[a-1],"were"))aux=plural?"were":"was";
    else if(ctx_word(old[a-1],"do")||ctx_word(old[a-1],"does"))aux=plural?"do":"does";
    else if(ctx_word(old[a-1],"has")||ctx_word(old[a-1],"have"))aux=plural?"have":"has";
    ChatBuf b={0};bool ok=aux?(cb_addn(&b,prior,(size_t)(old[a-1].a-prior))&&cb_add(&b,aux)&&cb_add(&b," ")):
        cb_addn(&b,prior,(size_t)(old[a].a-prior));
    if(ok)ok=ctx_add_np(&b,term)&&cb_add(&b,old[z-1].z);
    if(ok)ctx_output(out,cap,used,question,&b);else free(b.s);free(term);
}
static void ctx_locative(const char*question,const CtxWord*w,size_t n,const CtxWord*old,size_t m,const char*answer,const char*body,char**out,size_t cap,size_t*used){
    if(!m||!ctx_simple_answer(answer)||!ctx_source(body,answer))return;
    bool place=ctx_word(old[0],"where"),time=ctx_word(old[0],"when");
    if(!place&&!time)return;
    CtxWord aw[16];size_t an=ctx_words(answer,aw,16);if(!an||an==16)return;
    for(size_t i=1;i<n;i++)if((place&&ctx_word(w[i],"there"))||(time&&ctx_word(w[i],"then"))){
        ChatBuf b={0};bool ok=cb_addn(&b,question,(size_t)(w[i].a-question));
        if(ok&&!ctx_connector(aw[0]))ok=cb_add(&b,place?"in ":"at ");
        if(ok)ok=cb_add(&b,answer)&&cb_add(&b,w[i].z);
        if(ok)ctx_output(out,cap,used,question,&b);else free(b.s);
    }
}
size_t reading_context_alternatives(const Knowledge*k,const char*body,const ReadIndex*index,const char*question,char**out,size_t cap){
    if(!k||!body||!index||!question||!out||!cap||!index->recent_question)return 0;
    CtxWord w[CTX_WORDS],old[CTX_WORDS];size_t n=ctx_words(question,w,CTX_WORDS),m=ctx_words(index->recent_question,old,CTX_WORDS),used=0;
    if(!n||n==CTX_WORDS||!m||m==CTX_WORDS)return 0;
    const char*answer=NULL;ctx_prior_answer(index,&answer);
    size_t a=0,z=0;char*subject=ctx_subject(k,body,old,m,&a,&z);
    ctx_role(k,question,w,n,old,m,answer,out,cap,&used);
    ctx_parallel(k,body,question,w,n,index->recent_question,old,m,a,z,out,cap,&used);
    CtxTerm terms[CTX_TERMS]={0};size_t nt=0;
    /* A WHO/object-gap answer denotes a newly addressed entity. Rank it
       before the old subject, but leave admissible competing bindings
       available for independent source verification. */
    if(ctx_answer_np(k,answer))ctx_add_term(k,body,terms,&nt,answer,true);
    ctx_add_term(k,body,terms,&nt,index->question_focus,false);
    ctx_add_term(k,body,terms,&nt,subject,false);
    ctx_add_term(k,body,terms,&nt,index->focus,false);
    ctx_add_term(k,body,terms,&nt,index->antecedent,false);
    /* Explicit capitalized participants in the immediately preceding
       question support object/possessor continuation as well as subject. */
    for(size_t i=1;i<m&&nt<CTX_TERMS;i++){
        if(!isupper((unsigned char)*old[i].a)||ctx_det(old[i])||ctx_aux(old[i])||ctx_pronoun(old[i]))continue;
        size_t e=i+1;
        while(e<m&&e-i<6&&isupper((unsigned char)*old[e].a)&&!ctx_aux(old[e])&&!ctx_connector(old[e]))e++;
        char*t=chat_slice(old[i].a,(size_t)(old[e-1].z-old[i].a));ctx_add_term(k,body,terms,&nt,t,false);free(t);i=e-1;
    }
    size_t g[8],ng=0;
    for(size_t i=0;i<n&&ng<8;i++){
        if(!ctx_pronoun(w[i]))continue;
        bool duplicate=false;
        for(size_t j=0;j<ng;j++)if(ctx_same_ref(w[i],w[g[j]]))duplicate=true;
        if(!duplicate)g[ng++]=i;
    }
    /* Resolve distinct pronoun roles jointly when possible. Assign
       different participating entities to distinct groups, and only
       synthesize candidates from the already source-bound terms. */
    if(ng==2){
        for(size_t j=0;j<nt&&used<cap;j++)if(ctx_compatible(w[g[0]],&terms[j])){
            if(ctx_pronoun(w[g[0]])==1&&terms[j].answer&&!ctx_word(old[0],"who")&&j+1<nt)continue;
            for(size_t h=0;h<nt&&used<cap;h++)if(h!=j&&ctx_compatible(w[g[1]],&terms[h])){
                if(ctx_pronoun(w[g[1]])==1&&terms[h].answer&&!ctx_word(old[0],"who")&&h+1<nt)continue;
                ctx_replace_refs(question,w,n,g[0],&terms[j],g[1],&terms[h],NULL,false,out,cap,&used);
            }
        }
    }
    const char *location=ctx_simple_answer(answer)&&ctx_source(body,answer)&&(ctx_word(old[0],"where")||ctx_word(old[0],"when"))?answer:NULL;
    for(size_t i=0;i<ng&&used<cap;i++){
        size_t p=g[i];
        for(size_t j=0;j<nt&&used<cap;j++)if(ctx_compatible(w[p],&terms[j])){
            /* Human pronouns after a WHAT-question normally continue
               the actor, unlike IT/THEY continuing an object answer. */
            if(ctx_pronoun(w[p])==1&&terms[j].answer&&!ctx_word(old[0],"who")&&!ctx_word(old[0],"whom")&&j+1<nt)continue;
            if(location)ctx_replace_refs(question,w,n,p,&terms[j],0,NULL,location,ctx_word(old[0],"where"),out,cap,&used);
            ctx_replace_refs(question,w,n,p,&terms[j],0,NULL,NULL,false,out,cap,&used);
        }
    }
    ctx_locative(question,w,n,old,m,answer,body,out,cap,&used);
    free(subject);for(size_t i=0;i<nt;i++)free(terms[i].s);return used;
}
