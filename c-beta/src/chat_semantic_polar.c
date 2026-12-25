/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 明示された同一性および全語義一致から既存命題照合を再適用する。
 * 語の置換による肯否生成は行わない。出典は変換前の原文を保持する。 */
#define SP_WORDS 128u
#define SP_ALIASES 32u
#define SP_VARIANTS 24u
typedef struct {const char*a,*z;char key[64];bool cap,acronym;} SPWord;
typedef struct {const char*a,*z;} SPSpan;
typedef struct {SPSpan x,y,proof,omit;bool local;} SPAlias;
typedef struct {char*q;const SPAlias*alias;bool lexical;} SPVariant;
typedef struct {bool yes,no,transformed;SPSpan fact,definition;} SPResult;
static bool sp_eq(const SPWord*w,const char*s){return !strcmp(w->key,s);}
static bool sp_in(const SPWord*w,const char*const*v){for(size_t i=0;v[i];i++)if(sp_eq(w,v[i]))return true;return false;}
static bool sp_wordchar(unsigned char c){return isalnum(c)||c>=128;}
static bool sp_alpha(const SPWord*w){return isalpha((unsigned char)w->key[0])!=0;}
static bool sp_connect(const SPWord*w){static const char*const v[]={"of","the","and","for","in","to","de","van","von",NULL};return sp_in(w,v);}
static bool sp_barrier(const SPWord*w){
    static const char*const v[]={"if","unless","whether","might","may","could","would","not","never","no","perhaps","maybe","allegedly","or","wanted","wants","wished","hoped","thought","believed","claimed","pretended","said","reported","supposed","seemed","appeared","formerly","previously",NULL};return sp_in(w,v)||strstr(w->key,"n't")!=NULL;
}
static bool sp_aux(const SPWord*w){
    static const char*const v[]={"is","are","am","was","were","do","does","did","has","have","had","can","cannot","could","will","would","should","must","may","might","isn't","aren't","wasn't","weren't","don't","doesn't","didn't","hasn't","haven't","hadn't","can't","couldn't","won't","wouldn't","shouldn't","mustn't",NULL};return sp_in(w,v);
}
static bool sp_sentence(const char**cursor,SPSpan*s){
    const char*p=*cursor;while(*p&&isspace((unsigned char)*p))p++;
    if(!*p){*cursor=p;return false;}
    const char*a=p;
    while(*p){
        if(*p=='!'||*p=='?'||*p=='\n'){p++;break;}
        if(*p=='.'){
            if(p>a&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)p[1])){p++;continue;}
            if(p[1]&&!isspace((unsigned char)p[1])&&p[1]!='"'){p++;continue;}
            const char*b=p;while(b>a&&isalpha((unsigned char)b[-1]))b--;
            if((p-b==1&&isupper((unsigned char)*b))||(p-b==2&&(!strncmp(b,"Mr",2)||!strncmp(b,"Ms",2)||!strncmp(b,"Dr",2)))||(p-b==3&&!strncmp(b,"Mrs",3))){p++;continue;}
            p++;break;
        }
        p++;
    }
    *s=(SPSpan){a,p};*cursor=p;return true;
}
static size_t sp_words(SPSpan s,SPWord*w){
    size_t n=0;const char*p=s.a;
    while(p<s.z){
        if(isspace((unsigned char)*p)){p++;continue;}
        if(n==SP_WORDS)return SP_WORDS;
        SPWord*x=&w[n++];*x=(SPWord){0};x->a=p;x->cap=isupper((unsigned char)*p)!=0;
        if(sp_wordchar((unsigned char)*p)){
            p++;while(p<s.z&&(sp_wordchar((unsigned char)*p)||((*p=='\''||*p=='-')&&p+1<s.z&&sp_wordchar((unsigned char)p[1]))))p++;
        }else p++;
        x->z=p;size_t z=(size_t)(p-x->a);if(z>=sizeof x->key)continue;
        x->acronym=z>=2&&z<=12;
        for(size_t j=0;j<z;j++){
            unsigned char c=(unsigned char)x->a[j];x->key[j]=(char)tolower(c);if(!isupper(c))x->acronym=false;
        }
    }
    return n;
}
static SPSpan sp_span(const SPWord*w,size_t a,size_t z){return (SPSpan){w[a].a,w[z-1].z};}
static bool sp_valid(SPSpan s){return s.a&&s.z>s.a;}
static bool sp_same(SPSpan a,SPSpan b){
    if(!sp_valid(a)||!sp_valid(b)||a.z-a.a!=b.z-b.a)return false;
    for(size_t i=0;i<(size_t)(a.z-a.a);i++)if(tolower((unsigned char)a.a[i])!=tolower((unsigned char)b.a[i]))return false;
    return true;
}
static bool sp_initials(const SPWord*w,size_t a,size_t z,const SPWord*ac){
    if(!ac->acronym||z-a<2||z-a>12)return false;
    for(unsigned skip=0;skip<2;skip++){
        size_t j=0;bool ok=true;
        for(size_t i=a;i<z;i++){
            if(!sp_alpha(w+i)){ok=false;break;}
            if(skip&&sp_connect(w+i))continue;
            if(!ac->key[j]||w[i].key[0]!=ac->key[j]){ok=false;break;}
            j++;
        }
        if(ok&&!ac->key[j])return true;
    }
    return false;
}
static void sp_add(SPAlias*v,size_t*n,SPAlias p,bool*limited){
    if(!sp_valid(p.x)||!sp_valid(p.y)||sp_same(p.x,p.y)||p.x.z-p.x.a>120||p.y.z-p.y.a>120)return;
    for(size_t i=0;i<*n;i++)if(v[i].proof.a==p.proof.a&&((sp_same(v[i].x,p.x)&&sp_same(v[i].y,p.y))||(sp_same(v[i].x,p.y)&&sp_same(v[i].y,p.x))))return;
    if(*n==SP_ALIASES){*limited=true;return;}
    v[(*n)++]=p;
}
static bool sp_scope(const SPWord*w,size_t from,size_t to){
    for(size_t j=from;j<to;j++)if(sp_barrier(w+j)||sp_eq(w+j,"\"")||sp_eq(w+j,"?")||strstr(w[j].key,"“")||strstr(w[j].key,"”"))return false;
    return true;
}
static size_t sp_name_left(const SPWord*w,size_t z){
    if(!z||!w[z-1].cap||!sp_alpha(w+z-1))return z;
    size_t a=z-1;
    while(a&&z-a<7&&((w[a-1].cap&&sp_alpha(w+a-1))||(sp_connect(w+a-1)&&a>=2&&w[a-2].cap)))a--;
    if(a+1<z&&sp_eq(w+a,"the"))a++;
    return a;
}
static size_t sp_name_right(const SPWord*w,size_t a,size_t n){
    if(a>=n||!w[a].cap||!sp_alpha(w+a))return a;
    size_t z=a+1;
    while(z<n&&z-a<7&&((w[z].cap&&sp_alpha(w+z))||(sp_connect(w+z)&&z+1<n&&w[z+1].cap)))z++;
    return z;
}
static bool sp_definite(const Knowledge*k,const SPWord*w,size_t a,size_t z){
    if(z<=a+1||z-a>6||!sp_eq(w+a,"the"))return false;
    for(size_t i=a+1;i<z;i++){
        if(!sp_alpha(w+i)||sp_aux(w+i)||sp_barrier(w+i))return false;
        if(lexical_verb_known(k,w[i].key,LX_PAST|LX_PART|LX_ING|LX_THIRD))return false;
    }
    return true;
}
static void sp_collect(const Knowledge*k,SPSpan s,SPAlias*v,size_t*n,bool*limited){
    SPWord w[SP_WORDS];size_t nw=sp_words(s,w);
    if(nw<3||nw==SP_WORDS||sp_eq(w+nw-1,"?"))return;
    for(size_t j=0;j<nw;j++)if(sp_eq(w+j,"\"")||strstr(w[j].key,"“")||strstr(w[j].key,"”"))return;
    for(size_t i=1;i+1<nw;i++){
        /* Abbreviations require the entire initials sequence in the
           parenthetical expansion. Parenthetical locations/ages are not aliases. */
        if(sp_eq(w+i,"(")){
            size_t close=i+1;while(close<nw&&!sp_eq(w+close,")")&&close-i<=13)close++;
            if(close>=nw||!sp_eq(w+close,")")||!sp_scope(w,0,close))continue;
            if(close==i+2&&w[i+1].acronym){
                size_t found=SIZE_MAX;
                for(size_t a=i;a>0;){
                    a--;if(!sp_alpha(w+a)||i-a>12)break;
                    if(sp_initials(w,a,i,w+i+1)){if(found==SIZE_MAX||(!sp_connect(w+a)&&sp_connect(w+found)))found=a;}
                }
                if(found!=SIZE_MAX)sp_add(v,n,(SPAlias){sp_span(w,found,i),sp_span(w,i+1,close),s,sp_span(w,i,close+1),false},limited);
            }else if(w[i-1].acronym&&sp_initials(w,i+1,close,w+i-1))
                sp_add(v,n,(SPAlias){sp_span(w,i-1,i),sp_span(w,i+1,close),s,sp_span(w,i,close+1),false},limited);
            continue;
        }
        /* Explicit abbreviation definitions, validated by initials. */
        size_t expansion=0;
        if(i+1<nw&&((sp_eq(w+i,"stands")&&sp_eq(w+i+1,"for"))||(sp_eq(w+i,"short")&&sp_eq(w+i+1,"for"))))expansion=i+2;
        if(expansion&&expansion<nw){
            size_t left=i;if(left&&sp_aux(w+left-1))left--;
            size_t end=expansion;while(end<nw&&sp_alpha(w+end)&&end-expansion<12)end++;
            if(left==1&&w[0].acronym&&end>expansion&&sp_scope(w,0,end)&&sp_initials(w,expansion,end,w))
                sp_add(v,n,(SPAlias){sp_span(w,0,1),sp_span(w,expansion,end),s,{0},false},limited);
        }
        size_t width=0;
        if(i+2<nw&&sp_eq(w+i,"also")&&sp_eq(w+i+1,"known")&&sp_eq(w+i+2,"as"))width=3;
        else if(i+1<nw&&((sp_eq(w+i,"known")&&sp_eq(w+i+1,"as"))||(sp_eq(w+i,"also")&&sp_eq(w+i+1,"called"))))width=2;
        else if(i+2<nw&&sp_eq(w+i,"referred")&&sp_eq(w+i+1,"to")&&sp_eq(w+i+2,"as"))width=3;
        else if(sp_eq(w+i,"nicknamed")||sp_eq(w+i,"aka"))width=1;
        else if(sp_eq(w+i,"called")&&i&&sp_aux(w+i-1))width=1;
        if(width&&i+width<nw){
            size_t z=i;
            bool comma=z&&sp_eq(w+z-1,",");if(comma)z--;
            if(z&&sp_aux(w+z-1))z--;
            size_t a=sp_name_left(w,z),r=i+width,rz=sp_name_right(w,r,nw);
            if(a==z&&sp_definite(k,w,0,z))a=0;
            if(a==z||rz==r||!sp_scope(w,0,rz))continue;
            if(rz<nw&&!sp_eq(w+rz,",")&&!sp_eq(w+rz,".")&&!sp_eq(w+rz,")")&&!sp_eq(w+rz,";")&&!sp_eq(w+rz,"!"))continue;
            SPSpan omit={0};
            if(comma&&rz<nw&&sp_eq(w+rz,","))omit=(SPSpan){w[i-1].a,w[rz].z};
            sp_add(v,n,(SPAlias){sp_span(w,a,z),sp_span(w,r,rz),s,omit,false},limited);
        }
        /* A definite descriptive apposition identifies its neighbour only
           in this sentence; indefinite class membership is not identity. */
        if(sp_eq(w+i,",")){
            size_t r=i+1,rz=r;while(rz<nw&&!sp_eq(w+rz,",")&&rz-r<=7)rz++;
            if(rz>=nw||!sp_eq(w+rz,",")||!sp_scope(w,0,rz))continue;
            size_t a=sp_name_left(w,i);
            if(a<i&&sp_definite(k,w,r,rz))
                sp_add(v,n,(SPAlias){sp_span(w,a,i),sp_span(w,r,rz),s,sp_span(w,i,rz+1),true},limited);
            else if(i>1&&sp_definite(k,w,0,i)&&sp_name_right(w,r,rz)==rz)
                sp_add(v,n,(SPAlias){sp_span(w,0,i),sp_span(w,r,rz),s,sp_span(w,i,rz+1),true},limited);
        }
    }
}
static const char*sp_find(const char*q,SPSpan s){
    size_t n=(size_t)(s.z-s.a);if(!n)return NULL;
    const char*hit=NULL;for(const char*p=q;*p;p++){
        if(p!=q&&(sp_wordchar((unsigned char)p[-1])||p[-1]=='\''||p[-1]=='-'))continue;
        size_t j=0;while(j<n&&p[j]&&tolower((unsigned char)p[j])==tolower((unsigned char)s.a[j]))j++;
        if(j!=n||sp_wordchar((unsigned char)p[j])||p[j]=='\''||p[j]=='-')continue;
        if(hit)return NULL;
        hit=p;
    }
    return hit;
}
static char*sp_replace(const char*q,SPSpan from,SPSpan to){
    const char*p=sp_find(q,from);if(!p)return NULL;
    ChatBuf b={0};cb_addn(&b,q,(size_t)(p-q));cb_addn(&b,to.a,(size_t)(to.z-to.a));cb_add(&b,p+(from.z-from.a));return cb_take(&b);
}
static bool sp_conflicting(const SPAlias*v,size_t n,size_t i,SPSpan from,SPSpan to){
    for(size_t j=0;j<n;j++){
        if(i==j||v[j].local||v[i].local)continue;
        if((sp_same(v[j].x,from)&&!sp_same(v[j].y,to))||(sp_same(v[j].y,from)&&!sp_same(v[j].x,to))||
           (sp_same(v[j].x,to)&&!sp_same(v[j].y,from))||(sp_same(v[j].y,to)&&!sp_same(v[j].x,from)))return true;
    }
    return false;
}
static bool sp_variant(SPVariant*v,size_t*n,char*q,const SPAlias*a,bool lexical){
    if(!q)return true;
    for(size_t i=0;i<*n;i++)if(chat_equal(v[i].q,q)&&v[i].alias==a){free(q);return true;}
    if(*n==SP_VARIANTS){free(q);return false;}
    v[(*n)++]=(SPVariant){q,a,lexical};return true;
}
static bool sp_editable(const SPWord*w){
    static const char*const words[]={"the","a","an","some","any","this","that","those","these","all","both","each","every","he","she","it","they","we","you","i","him","her","them","his","their","our","your","its","my","not","never","no","only","before","after","in","on","at","from","to","of","for","with","without","by","and","but","or","than","more","less","most","least","first","last","next","earlier","later","true","false","yes","no","same","different","old","new","now","then",NULL};
    size_t n=strlen(w->key);if(n<3||w->cap||sp_aux(w)||sp_in(w,words)||sp_barrier(w))return false;
    for(size_t i=0;i<n;i++)if(w->key[i]<'a'||w->key[i]>'z')return false;
    return true;
}
static bool sp_lexical(const Knowledge*k,const char*body,const char*q,const SPWord*w,size_t nw,SPVariant*v,size_t*n){
    if(!k->lexicon)return true;
    for(size_t i=1;i<nw;i++){
        if(!sp_editable(w+i)||chat_ascii_word_match(body,w[i].key))continue;
        /* One complete dictionary sense across all POS; no polysemy
           intersection, hypernym inversion or label-based entity claim. */
        LexSenses a={0};if(!lexicon_senses(k->lexicon,w[i].key,LEX_EN,LEX_ANY,&a)||a.limited||a.n!=1)continue;
        ChatBuf labels={0};if(!lexicon_labels(k->lexicon,a.id[0],LEX_EN,&labels)){free(labels.s);continue;}
        if(!labels.s)continue;
        char*p=labels.s;
        while(*p){
            char*z=strchr(p,',');if(z)*z=0;while(*p==' ')p++;
            size_t m=strlen(p);while(m&&p[m-1]==' ')p[--m]=0;
            SPWord label={0};if(m<sizeof label.key)strcpy(label.key,p);
            if(m&&sp_editable(&label)&&!sp_eq(w+i,p)&&chat_ascii_word_match(body,p)&&lexicon_equivalent(k->lexicon,w[i].key,p,LEX_EN,LEX_ANY)){
                if(!sp_variant(v,n,sp_replace(q,(SPSpan){w[i].a,w[i].z},(SPSpan){p,p+m}),NULL,true)){free(labels.s);return false;}
            }
            if(!z)break;
            p=z+1;
        }
        free(labels.s);
    }
    return true;
}
static bool sp_observe(const Knowledge*k,const char*q,SPSpan fact,SPSpan definition,const char*body,bool transformed,SPResult*r){
    Evidence e={0};bool polar=false;
    bool ok=reading_grounded_reason(k,body,q,&e,&polar);
    if(ok&&e.n&&polar){
        bool yes=false,no=false;
        for(size_t i=0;i<e.n;i++){if(chat_equal(e.e[i].value,"一致"))yes=true;else if(chat_equal(e.e[i].value,"反証"))no=true;}
        r->yes|=yes;r->no|=no;
        if(transformed&&(yes||no)&&!r->transformed){r->transformed=true;r->fact=fact;r->definition=definition;}
    }
    evidence_free(&e);return ok;
}
bool reading_semantic_polar(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*polar){
    if(!k||!body||!q||!e||!polar)return false;
    *polar=false;if(e->n||strlen(q)>CHAT_QUERY_MAX||strlen(body)>CHAT_DOCUMENT_MAX||!chat_is_english(q))return true;
    SPWord qw[SP_WORDS];size_t qn=sp_words((SPSpan){q,q+strlen(q)},qw);
    if(qn<3||qn==SP_WORDS||!sp_aux(qw))return true;
    for(size_t i=1;i<qn;i++)if(sp_eq(qw+i,"or")||sp_eq(qw+i,"\"")||sp_eq(qw+i,"if"))return true;
    SPAlias aliases[SP_ALIASES];size_t na=0;bool limited=false;const char*cur=body;SPSpan s;
    while(sp_sentence(&cur,&s))sp_collect(k,s,aliases,&na,&limited);
    if(limited)return true;
    /* A name with competing declared identities cannot be made unique
       by simply removing its parenthetical description. */
    for(size_t i=0;i<na;i++){
        SPAlias*a=aliases+i;
        if((sp_find(q,a->x)||sp_find(q,a->y))&&sp_conflicting(aliases,na,i,a->x,a->y))return true;
    }
    SPVariant variants[SP_VARIANTS];size_t nv=0;bool ok=true;
    for(size_t i=0;i<na&&ok;i++){
        SPAlias*a=aliases+i;
        if(!sp_conflicting(aliases,na,i,a->x,a->y))ok=sp_variant(variants,&nv,sp_replace(q,a->x,a->y),a,false);
        if(ok&&!sp_conflicting(aliases,na,i,a->y,a->x))ok=sp_variant(variants,&nv,sp_replace(q,a->y,a->x),a,false);
    }
    if(ok)ok=sp_lexical(k,body,q,qw,qn,variants,&nv);
    if(!ok){for(size_t i=0;i<nv;i++)free(variants[i].q);return true;}
    if(!nv&&!na)return true;
    SPResult r={0};cur=body;
    while(ok&&sp_sentence(&cur,&s)){
        char*original=chat_slice(s.a,(size_t)(s.z-s.a));if(!original){ok=false;break;}
        /* Require an actual transformed proof; original propositions are
           still checked to catch conflicting identities/polarities. */
        ok=sp_observe(k,q,s,(SPSpan){0},original,false,&r);
        for(size_t j=0;j<nv&&ok;j++){
            const SPAlias*a=variants[j].alias;
            if(a&&a->local&&a->proof.a!=s.a)continue;
            ok=sp_observe(k,variants[j].q,s,a?a->proof:(SPSpan){0},original,true,&r);
        }
        free(original);
        /* Remove only an explicitly declared parenthesis/apposition from
           this sentence's syntactic view. Evidence remains the original. */
        for(size_t i=0;i<na&&ok;i++){
            SPAlias*a=aliases+i;if(a->proof.a!=s.a||!sp_valid(a->omit))continue;
            ChatBuf b={0};cb_addn(&b,s.a,(size_t)(a->omit.a-s.a));cb_add(&b," ");cb_addn(&b,a->omit.z,(size_t)(s.z-a->omit.z));char*projection=cb_take(&b);
            if(!projection){ok=false;break;}
            ok=sp_observe(k,q,s,s,projection,true,&r);
            for(size_t j=0;j<nv&&ok;j++){
                const SPAlias*x=variants[j].alias;if(x&&x->local&&x->proof.a!=s.a)continue;
                ok=sp_observe(k,variants[j].q,s,x?x->proof:s,projection,true,&r);
            }
            free(projection);
        }
        if(r.yes&&r.no)break;
    }
    for(size_t i=0;i<nv;i++)free(variants[i].q);
    if(!ok||!r.transformed||r.yes==r.no)return ok;
    ChatBuf proof={0};
    if(sp_valid(r.definition)&&r.definition.a!=r.fact.a){cb_addn(&proof,r.definition.a,(size_t)(r.definition.z-r.definition.a));cb_add(&proof,"\n");}
    cb_addn(&proof,r.fact.a,(size_t)(r.fact.z-r.fact.a));
    char*p=cb_take(&proof);if(!p)return false;
    ok=evidence_add(e,r.yes?"一致":"反証","提示資料（明示同一性・厳密語義の命題照合）",p,"reading-semantic-polar-v1");free(p);
    *polar=ok;return ok;
}
