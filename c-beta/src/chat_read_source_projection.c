/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 資料の表面構文を、同一の節・参与者について複数の観測形へ
 * 射影する。射影文を根拠原本として保存せず、元の資料節を渡す。 */
bool reading_broad_extract(const Knowledge*,const char*,const char*,Evidence*);
bool reading_broad_polar(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool reading_explanation_query(const Knowledge*,const char*,const char*,Evidence*);
#define PX_WORDS 96u
#define PX_LIMIT 24u
typedef struct{const char*a,*z;char key[64];} PXWord;
typedef struct{PXWord w[PX_WORDS];size_t n;} PXTokens;
typedef struct{const char*a,*z;} PXSpan;
typedef struct{char*text;PXSpan source;} PXProjection;
typedef struct{PXProjection v[PX_LIMIT];size_t n;} PXSet;
static bool px_eq(const PXWord*w,const char*s){return !strcmp(w->key,s);}
static bool px_in(const PXWord*w,const char*const*v){for(size_t j=0;v[j];j++)if(px_eq(w,v[j]))return true;return false;}
static bool px_char(unsigned char c){return isalnum(c)||c>=128||c=='\''||c=='-';}
static PXTokens px_tokens(PXSpan x){
    PXTokens t={0};const char*p=x.a;
    while(p<x.z&&t.n<PX_WORDS){
        while(p<x.z&&!px_char((unsigned char)*p))p++;
        if(p==x.z)break;
        PXWord*w=&t.w[t.n++];w->a=p;size_t n=0;
        while(p<x.z&&px_char((unsigned char)*p)){if(n+1<sizeof w->key)w->key[n++]=(char)tolower((unsigned char)*p);p++;}
        w->key[n]=0;w->z=p;
    }return t;
}
static bool px_stop(const PXWord*w){
    static const char*const v[]={"a","an","the","what","who","whom","whose","where","how","why","which","when","and","or","not","never","in","on","at","by","for","with","from","to","of","is","was","were","are","am","be","do","does","did","have","has","had","will","would","can","could","may","might","must","he","she","it","they","we","you","i","him","her","them","his","its","their","this","that","these","those","story","passage","article","text",NULL};
    return px_in(w,v);
}
static bool px_aux(const PXWord*w){static const char*const v[]={"is","am","are","was","were","be","been","have","has","had","do","does","did","can","could","will","would","may","might","must","should",NULL};return px_in(w,v);}
static bool px_finite(const Knowledge*k,const PXWord*w){return px_aux(w)||lexical_verb_known(k,w->key,LX_PAST|LX_THIRD);}
static bool px_verb(const Knowledge*k,const PXWord*w){return px_aux(w)||lexical_verb_known(k,w->key,LX_BASE|LX_PAST|LX_THIRD|LX_PART|LX_ING);}
static bool px_risk(const PXTokens*t){
    static const char*const v[]={"if","unless","whether","could","may","might","would","should","must","perhaps","possibly","suppose","imagine","wanted","wants","hoped","believed","thought","suggested","claimed","reported","said","told","asked","seemed","appeared",NULL};
    for(size_t i=0;i<t->n;i++)if(px_in(t->w+i,v))return true;
    return false;
}
static PXSpan px_trim(PXSpan s){while(s.a<s.z&&(isspace((unsigned char)*s.a)||strchr(",;:",*s.a)))s.a++;while(s.z>s.a&&(isspace((unsigned char)s.z[-1])||strchr(".,;:!?",s.z[-1])))s.z--;return s;}
static PXSpan px_part(const PXTokens*t,size_t a,size_t z){return a<z&&z<=t->n?(PXSpan){t->w[a].a,t->w[z-1].z}:(PXSpan){0};}
static bool px_valid(PXSpan s){return s.a&&s.z>s.a;}
static bool px_add_span(ChatBuf*b,PXSpan s){return px_valid(s)&&cb_addn(b,s.a,(size_t)(s.z-s.a));}
static bool px_gap(const PXWord*a,const PXWord*b,const char*marks){for(const char*p=a->z;p<b->a;p++)if(strchr(marks,*p))return true;return false;}
static char *px_join(PXSpan a,const char*middle,PXSpan b){
    a=px_trim(a);b=px_trim(b);if(!px_valid(a)||!px_valid(b))return NULL;
    ChatBuf x={0};px_add_span(&x,a);cb_add(&x,middle);px_add_span(&x,b);cb_add(&x,".");return cb_take(&x);
}
static void px_append(PXSet*s,char*v,PXSpan proof){
    if(!v)return;
    if(strlen(v)>1200||s->n==PX_LIMIT){free(v);return;}
    for(size_t j=0;j<s->n;j++)if(chat_equal(s->v[j].text,v)){free(v);return;}
    s->v[s->n++]=(PXProjection){v,proof};
}
static char *px_simple(PXSpan a){a=px_trim(a);if(!px_valid(a))return NULL;ChatBuf b={0};px_add_span(&b,a);cb_add(&b,".");return cb_take(&b);}
static bool px_sentence(const char**cur,PXSpan*s){
    const char*p=*cur;while(*p&&isspace((unsigned char)*p))p++;if(!*p)return false;const char*a=p;
    while(*p){
        if(*p=='\n'||*p=='!'||*p=='?')break;
        if(*p=='.'&&!(p>a&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)p[1]))){
            const char*b=p;while(b>a&&isalpha((unsigned char)b[-1]))b--;
            size_t n=(size_t)(p-b);if(n==1&&isupper((unsigned char)*b)){p++;continue;}
            if(n==2&&(!strncmp(b,"Mr",2)||!strncmp(b,"Ms",2)||!strncmp(b,"Dr",2))){p++;continue;}
            break;
        }p++;
    }s->a=a;s->z=p;*cur=*p?p+1:p;return true;
}
static bool px_same_word(const Knowledge*k,const PXWord*a,const PXWord*b){
    if(!strcmp(a->key,b->key)||lexical_noun_equal(a->key,b->key))return true;
    LexVerbs x={0},y={0};
    if(!lexical_verbs(k,a->key,&x)||!lexical_verbs(k,b->key,&y))return false;
    for(size_t i=0;i<x.count;i++)for(size_t j=0;j<y.count;j++)if(!strcmp(x.candidates[i].lemma,y.candidates[j].lemma))return true;
    return false;
}
static bool px_relevant(const Knowledge*k,const PXTokens*q,const PXTokens*s){
    size_t total=0,hits=0;bool matched[PX_WORDS]={0};
    for(size_t j=0;j<q->n;j++){
        if(px_stop(q->w+j))continue;
        total++;
        for(size_t i=0;i<s->n;i++)if(!strcmp(q->w[j].key,s->w[i].key)||lexical_noun_equal(q->w[j].key,s->w[i].key)){matched[j]=true;break;}
        if(!matched[j]&&isupper((unsigned char)*q->w[j].a)&&j!=0)return false;
        if(matched[j])hits++;
    }
    /* Avoid exhaustive lexicon traversal for unrelated clauses. A shared
       literal participant or concept anchors morphological projection. */
    if(!hits||!total)return false;
    if(total<=2||hits*2>=total)return true;
    for(size_t j=0;j<q->n&&j<6;j++)if(!matched[j]&&!px_stop(q->w+j)){
        for(size_t i=0;i<s->n;i++)if(!px_stop(s->w+i)&&px_same_word(k,q->w+j,s->w+i)){hits++;break;}
    }
    return hits>=2&&hits*2>=total;
}
static bool px_appositive_nominal(const Knowledge*k,const PXTokens*t,size_t a,size_t z){
    if(a>=z||z-a>12)return false;
    static const char*const det[]={"a","an","the",NULL};
    if(!px_in(t->w+a,det))return false;
    for(size_t j=a+1;j<z;j++)if(px_aux(t->w+j)||lexical_verb_known(k,t->w[j].key,LX_THIRD|LX_PAST))return false;
    return z>a+1;
}
static const char *px_copula(const Knowledge*k,const PXTokens*t,size_t main,size_t subz){
    if(main>=t->n)return " is ";
    PXWord w=t->w[main];bool plural=subz&&lexical_nominal_plural(t->w[subz-1].key);
    if(px_eq(&w,"were"))return " were ";
    if(px_eq(&w,"was"))return " was ";
    if(px_eq(&w,"are"))return " are ";
    if(px_eq(&w,"is"))return " is ";
    LexVerbs verbs={0};LexVerb v={0};
    if(lexical_verbs(k,w.key,&verbs)&&lexical_select(&verbs,LX_PAST,NULL,&v))return plural?" were ":" was ";
    return plural?" are ":" is ";
}
static void px_apposition(const Knowledge*k,const PXTokens*t,PXSpan s,PXSet*out){
    size_t l=t->n,r=t->n;
    for(size_t i=1;i<t->n;i++)if(px_gap(t->w+i-1,t->w+i,",(")){l=i;break;}
    if(l==t->n||l>8)return;
    for(size_t j=l+1;j<t->n;j++)if(px_gap(t->w+j-1,t->w+j,",)")){r=j;break;}
    if(r==t->n||r==l||!px_verb(k,t->w+r))return;
    PXSpan head=px_part(t,0,l),tail=px_part(t,r,t->n);if(!px_valid(head)||!px_valid(tail))return;
    /* Main clause with an explicit nonrestrictive insertion removed. */
    if(px_appositive_nominal(k,t,l,r)){
        px_append(out,px_join(head," ",tail),s);
        px_append(out,px_join(head,px_copula(k,t,r,l),px_part(t,l,r)),s);
    }else if(px_eq(t->w+l,"who")||px_eq(t->w+l,"which")||px_eq(t->w+l,"that")){
        if(l+1>=r||!px_verb(k,t->w+l+1))return;
        px_append(out,px_join(head," ",tail),s);
        px_append(out,px_join(head," ",px_part(t,l+1,r)),s);
    }
}
static void px_coordination(const Knowledge*k,const PXTokens*t,PXSpan s,PXSet*out){
    if(t->n<5)return;
    size_t first=t->n;
    for(size_t j=1;j<t->n&&j<10;j++)if(px_finite(k,t->w+j)){first=j;break;}
    if(first==t->n)return;
    const PXWord*v=t->w+first;
    /* Shared active subject. Auxiliary chains and negative predicates
       must not be reset into unqualified positive assertions. */
    if(px_aux(v))return;
    for(size_t j=0;j<first;j++)if(px_eq(t->w+j,"and")||px_eq(t->w+j,"or")||px_eq(t->w+j,"not"))return;
    for(size_t j=first+1;j+1<t->n;j++){
        if(!(px_eq(t->w+j,"and")||px_eq(t->w+j,"but"))||!px_finite(k,t->w+j+1))continue;
        bool neg=false;for(size_t z=first;z<j;z++)if(px_eq(t->w+z,"not")||px_eq(t->w+z,"never"))neg=true;
        if(neg)continue;
        PXSpan head=px_part(t,0,first),a=px_part(t,0,j),b=px_part(t,j+1,t->n);
        px_append(out,px_simple(a),s);px_append(out,px_join(head," ",b),s);break;
    }
}
static void px_subordinate(const Knowledge*k,const PXTokens*t,PXSpan s,PXSet*out){
    if(t->n<5)return;
    static const char*const markers[]={"because","although","though","while",NULL};
    if(!px_in(t->w,markers))return;
    size_t comma=t->n;for(size_t j=2;j<t->n;j++)if(px_gap(t->w+j-1,t->w+j,",")){comma=j;break;}
    if(comma==t->n||comma+1==t->n)return;
    bool a=false,b=false;for(size_t j=1;j<comma;j++)if(px_finite(k,t->w+j))a=true;
    for(size_t j=comma+1;j<t->n;j++)if(px_finite(k,t->w+j))b=true;
    if(a&&b){px_append(out,px_simple(px_part(t,1,comma)),s);px_append(out,px_simple(px_part(t,comma,t->n)),s);}
}
static void px_possessive(const PXTokens*t,PXSpan s,PXSet*out){
    /* "Nora's garden is ..." -> "The garden of Nora is ..."
       This is a syntactic genitive, not an ownership inference. */
    size_t a=0;if(t->n<5)return;
    size_t own=t->n;for(size_t i=0;i<t->n&&i<5;i++){size_t n=strlen(t->w[i].key);if(n>2&&!strcmp(t->w[i].key+n-2,"'s")){own=i;break;}}
    if(own==t->n||own+2>=t->n)return;
    size_t verb=own+2;while(verb<t->n&&verb-own<6&&!px_aux(t->w+verb))verb++;
    if(verb==t->n||verb-own>=6)return;
    if(!(px_eq(t->w+verb,"is")||px_eq(t->w+verb,"are")||px_eq(t->w+verb,"was")||px_eq(t->w+verb,"were")))return;
    ChatBuf b={0};cb_add(&b,"The ");px_add_span(&b,px_part(t,own+1,verb));cb_add(&b," of ");px_add_span(&b,(PXSpan){t->w[a].a,t->w[own].z-2});cb_add(&b," ");px_add_span(&b,px_part(t,verb,t->n));cb_add(&b,".");px_append(out,cb_take(&b),s);
}
static void px_generate(const Knowledge*k,const char*body,const char*q,PXSet*out){
    PXTokens query=px_tokens((PXSpan){q,q+strlen(q)});if(query.n<2||query.n==PX_WORDS)return;
    const char*cur=body;PXSpan s;
    while(out->n<PX_LIMIT&&px_sentence(&cur,&s)){
        if(s.z-s.a>1600)continue;
        bool interesting=false,quote=false;
        for(const char*p=s.a;p<s.z;p++){if(strchr(",();:",*p))interesting=true;if(*p=='"'||!strncmp(p,"“",3)||!strncmp(p,"”",3))quote=true;}
        PXTokens t=px_tokens(s);if(t.n<4||t.n==PX_WORDS||quote||px_risk(&t))continue;
        for(size_t i=0;i<t.n&&!interesting;i++)if(px_eq(t.w+i,"and")||px_eq(t.w+i,"but")||strstr(t.w[i].key,"'s"))interesting=true;
        if(!interesting||!px_relevant(k,&query,&t))continue;
        px_apposition(k,&t,s,out);px_coordination(k,&t,s,out);px_subordinate(k,&t,s,out);px_possessive(&t,s,out);
    }
}
static bool px_polar(const char*q){
    PXTokens t=px_tokens((PXSpan){q,q+strlen(q)});
    if(!t.n)return false;
    return px_aux(t.w)||strstr(t.w[0].key,"n't")!=NULL;
}
bool reading_source_projection_query(const Knowledge*k,const char*body,const char*q,Evidence*out,bool*polar){
    if(!k||!body||!q||!out||!polar||out->n||strlen(body)>CHAT_DOCUMENT_MAX)return true;
    *polar=false;PXSet set={0};px_generate(k,body,q,&set);
    Evidence pick={0};bool p=false,conflict=false,ok=true,asked_polar=px_polar(q);
    for(size_t j=0;j<set.n&&ok&&!conflict;j++){
        PXProjection*x=set.v+j;Evidence e={0};bool ep=false;
        if(asked_polar){
            ok=reading_grounded_reason(k,x->text,q,&e,&ep);
            if(ok&&!e.n)ok=reading_broad_polar(k,x->text,q,&e,&ep);
        }else{
            ok=reading_retrieval_query(k,x->text,q,NULL,NULL,&e,&ep);
            if(ok&&ep){evidence_free(&e);ep=false;}
            if(ok&&!e.n)ok=reading_explanation_query(k,x->text,q,&e);
            if(ok&&!e.n)ok=reading_broad_extract(k,x->text,q,&e);
        }
        if(ok&&e.n&&ep==asked_polar){
            if(pick.n&&!chat_equal(pick.e[0].value,e.e[0].value))conflict=true;
            else if(!pick.n){
                char*proof=chat_slice(x->source.a,(size_t)(x->source.z-x->source.a));
                if(!proof)ok=false;else ok=evidence_add(&pick,e.e[0].value,"提示資料（節構造の意味保存射影）",proof,"reading-source-projection-v1");
                free(proof);p=ep;
            }
        }
        evidence_free(&e);
    }
    for(size_t j=0;j<set.n;j++)free(set.v[j].text);
    if(ok&&!conflict&&pick.n){*out=pick;*polar=p;return true;}
    evidence_free(&pick);return ok;
}
