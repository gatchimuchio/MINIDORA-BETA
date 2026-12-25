/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 語義による資料照合候補。質問の役割、時制、数、否定、固有名を
 * 変更しない。辞書語義の共有だけでは真偽を認定しない。
 * 同じ文に質問の独立した照合座標がある場合に限り語義候補を渡す。 */
#define LP_QWORDS 64u
#define LP_DWORDS 8192u
#define LP_VARIANTS 32u
#define LP_WORD 64u
#define LP_LABELS 64u
typedef struct {char key[LP_WORD];const char *a,*z;size_t sentence;bool cap,num,stop;} LPWord;
typedef struct {char lemma[LP_WORD];unsigned pos,form;bool plural;} LPLemma;
typedef struct {size_t qi;char surface[LP_WORD];size_t sentence;unsigned support;} LPVariant;

static bool lp_eq(const char *a,const char *b){return !strcmp(a,b);}
static bool lp_ends(const char *a,const char *b){size_t n=strlen(a),m=strlen(b);return n>=m&&!strcmp(a+n-m,b);}
static bool lp_in(const char *a,const char *const *v){for(size_t i=0;v[i];i++)if(lp_eq(a,v[i]))return true;return false;}
static bool lp_stop(const char *s){
    static const char *const v[]={
        "a","an","the","what","which","who","whose","whom","where","when","why","how","is","am","are","was","were","be","been","being","do","did","does","done","have","had","has","can","could","will","would","shall","should","must","may","might","ought",
        "i","me","my","mine","we","us","our","ours","you","your","yours","he","his","him","she","her","hers","it","its","they","them","their","theirs","himself","herself","itself","themselves","myself","yourself","ourselves",
        "this","these","that","those","not","never","no","none","only","except","unless","if","whether","each","every","all","both","another","other","any","some","most","more","less","least","many","much","few","fewer","little","several",
        "in","on","at","to","from","for","of","by","with","without","about","under","over","near","beside","before","after","during","until","since","between","among","inside","outside","into","onto","through","around","across","within","against","above","below","off","out","as","than","and","or","but","yet","nor","because","so","although","while","there","here",
        "first","second","third","fourth","last","next","previous","earlier","later","old","long","far","ago","today","tomorrow","yesterday","now","then","again","once","twice","same","different","true","false","yes",
        "zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","hundred","thousand","million","billion","half","quarter","dozen","type","kind","sort","year","date","time","day","month","number","age","name","named","called","color","colour","person","place","city","country","town","occupation","profession","title","word","phrase","term","mean","meaning",NULL};
    return lp_in(s,v)||strchr(s,'\'')!=NULL;
}
static bool lp_alpha(unsigned char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z');}
static bool lp_char(unsigned char c){return lp_alpha(c)||(c>='0'&&c<='9')||c>=128;}
static bool lp_tokenize(const char *s,LPWord *w,size_t cap,size_t *count){
    size_t n=0,sentence=0;
    while(*s){
        if(!lp_char((unsigned char)*s)){
            if(*s=='.'||*s=='!'||*s=='?'||*s==';'||*s=='\n'||*s=='\r')sentence++;
            s++;continue;
        }
        const char *a=s;bool ascii=true,number=false;
        while(lp_char((unsigned char)*s)||((*s=='\''||*s=='-')&&lp_char((unsigned char)s[1]))){
            if((unsigned char)*s>=128)ascii=false;
            if(isdigit((unsigned char)*s))number=true;
            s++;
        }
        if(n==cap)return false;
        LPWord *x=w+n++;*x=(LPWord){0};x->a=a;x->z=s;x->sentence=sentence;
        x->cap=*a>='A'&&*a<='Z';x->num=number;
        size_t z=(size_t)(s-a);
        if(!ascii||z>=LP_WORD){x->stop=true;continue;}
        for(size_t i=0;i<z;i++)x->key[i]=(char)tolower((unsigned char)a[i]);
        x->key[z]=0;x->stop=lp_stop(x->key);
    }
    *count=n;return true;
}
static bool lp_determiner(const char *s){
    static const char *const v[]={"a","an","the","some","any","this","that","these","those","each","every","my","your","his","her","its","their","our","whose",NULL};
    return lp_in(s,v)||lp_ends(s,"'s");
}
static bool lp_wh(const char *s){
    static const char *const v[]={"who","whom","whose","what","which","when","where","why","how",NULL};return lp_in(s,v);
}
static bool lp_aux(const char *s){
    static const char *const v[]={"am","is","are","was","were","did","do","does","have","has","had","can","could","will","would","may","might","should","must",NULL};return lp_in(s,v);
}
static bool lp_senses(const Knowledge *k,const char *s,unsigned pos,LexSenses *v){
    return lexicon_senses(k->lexicon,s,LEX_EN,pos,v)&&v->n&&!v->limited;
}
static bool lp_word(const char *s){size_t n=strlen(s);if(n<2||n>=LP_WORD-5||lp_stop(s))return false;for(size_t i=0;i<n;i++)if(s[i]<'a'||s[i]>'z')return false;return true;}
static void lp_lemma(LPLemma *v,size_t *n,const char *s,unsigned pos,unsigned form,bool plural){
    if(!lp_word(s)||*n>=8)return;
    for(size_t i=0;i<*n;i++)if(lp_eq(v[i].lemma,s)&&v[i].pos==pos&&v[i].form==form&&v[i].plural==plural)return;
    LPLemma *x=v+(*n)++;strcpy(x->lemma,s);x->pos=pos;x->form=form;x->plural=plural;
}
static size_t lp_lemmas(const Knowledge *k,const LPWord *q,size_t n,size_t i,LPLemma *v){
    const char *w=q[i].key,*prev=i?q[i-1].key:"",*next=i+1<n?q[i+1].key:"";size_t m=0,z=strlen(w);
    bool nominal=lp_determiner(prev)||(i==1&&lp_wh(q[0].key)&&lp_aux(next));
    bool verbish=!nominal&&((i==1&&(lp_eq(q[0].key,"who")||lp_eq(q[0].key,"what"))&&!lp_aux(w))||
                 (i>1&&(q[i-1].cap||lp_eq(prev,"he")||lp_eq(prev,"she")||lp_eq(prev,"they")||lp_eq(prev,"it")||lp_eq(prev,"to"))));
    LexSenses s={0};
    if(!verbish){
        if(lp_senses(k,w,LEX_NOUN,&s))lp_lemma(v,&m,w,LEX_NOUN,0,false);
        if(z>3&&lexical_nominal_plural(w)){
            char b[LP_WORD];strcpy(b,w);b[z-1]=0;
            if(lp_senses(k,b,LEX_NOUN,&s))lp_lemma(v,&m,b,LEX_NOUN,0,true);
            if(lp_ends(w,"es")){b[z-2]=0;if(lp_senses(k,b,LEX_NOUN,&s))lp_lemma(v,&m,b,LEX_NOUN,0,true);}
            if(lp_ends(w,"ies")&&z>4){b[z-3]='y';b[z-2]=0;if(lp_senses(k,b,LEX_NOUN,&s))lp_lemma(v,&m,b,LEX_NOUN,0,true);}
        }
        static const char *const irregular[][2]={{"children","child"},{"people","person"},{"men","man"},{"women","woman"},{"mice","mouse"},{"geese","goose"},{"feet","foot"},{"teeth","tooth"},{"leaves","leaf"},{"knives","knife"}};
        for(size_t j=0;j<sizeof irregular/sizeof *irregular;j++)if(lp_eq(w,irregular[j][0]))lp_lemma(v,&m,irregular[j][1],LEX_NOUN,0,true);
        if(lp_senses(k,w,LEX_ADJ,&s))lp_lemma(v,&m,w,LEX_ADJ,0,false);
        if(lp_senses(k,w,LEX_ADV,&s))lp_lemma(v,&m,w,LEX_ADV,0,false);
    }
    if(!nominal){
        LexVerbs forms={0};
        if(lexical_verbs(k,w,&forms)&&!forms.limited){
            for(size_t j=0;j<forms.count;j++){
                LexVerb *x=&forms.candidates[j];
                if(!x->known)continue;
                unsigned f=x->forms;
                if(lp_eq(prev,"to"))f&=LX_BASE;
                else if(lp_eq(prev,"had")||lp_eq(prev,"has")||lp_eq(prev,"have"))f&=LX_PART;
                else if(lp_eq(prev,"did")||lp_eq(prev,"does")||lp_eq(prev,"do"))f&=LX_BASE;
                else if(f&LX_BASE)f=LX_BASE;
                else if(f&LX_PAST)f=LX_PAST;
                if(f&&lp_senses(k,x->lemma,LEX_VERB,&s)&&!(f&(f-1)))lp_lemma(v,&m,x->lemma,LEX_VERB,f,false);
            }
        }
    }
    return m;
}
static bool lp_plural(const char *s,char out[LP_WORD]){
    static const char *const irregular[][2]={{"child","children"},{"person","people"},{"man","men"},{"woman","women"},{"mouse","mice"},{"goose","geese"},{"foot","feet"},{"tooth","teeth"},{"leaf","leaves"},{"knife","knives"}};
    for(size_t j=0;j<sizeof irregular/sizeof *irregular;j++)if(lp_eq(s,irregular[j][0])){strcpy(out,irregular[j][1]);return true;}
    if(!lp_word(s))return false;
    size_t n=strlen(s);strcpy(out,s);
    if(n>1&&s[n-1]=='y'&&!strchr("aeiou",s[n-2]))strcpy(out+n-1,"ies");
    else if(lp_ends(s,"s")||lp_ends(s,"sh")||lp_ends(s,"ch")||lp_ends(s,"x")||lp_ends(s,"z"))strcat(out,"es");
    else strcat(out,"s");
    return true;
}
static bool lp_realize(const Knowledge *k,const LPLemma *l,const char *label,char out[LP_WORD]){
    if(l->pos==LEX_VERB&&l->form!=LX_BASE){
        char *p=NULL;bool ok=lexical_realize(k,label,l->form,&p)&&p&&strlen(p)<LP_WORD;
        if(ok)strcpy(out,p);
        free(p);return ok;
    }
    if(l->pos==LEX_NOUN&&l->plural)return lp_plural(label,out);
    strcpy(out,label);return true;
}
static size_t lp_doc_forms(const Knowledge *k,const LPLemma *l,const char *label,char f[6][LP_WORD]){
    strcpy(f[0],label);size_t n=1;
    if(l->pos==LEX_NOUN){
        char plural[LP_WORD];if(lp_plural(label,plural)&&!lp_eq(label,plural))strcpy(f[n++],plural);
    }else if(l->pos==LEX_VERB){
        const unsigned bits[]={LX_PAST,LX_PART,LX_THIRD,LX_ING};
        for(size_t j=0;j<sizeof bits/sizeof *bits;j++){
            char *p=NULL;
            if(lexical_realize(k,label,bits[j],&p)&&p&&strlen(p)<LP_WORD){
                bool exists=false;for(size_t x=0;x<n;x++)if(lp_eq(f[x],p))exists=true;
                if(!exists)strcpy(f[n++],p);
            }
            free(p);
        }
    }
    return n;
}
static bool lp_anchor(const LPWord *a,const LPWord *b){
    if(!*a->key||!*b->key)return false;
    if(lp_eq(a->key,b->key))return true;
    return !a->cap&&!a->num&&!a->stop&&!b->stop&&lexical_noun_equal(a->key,b->key);
}
/* 固有名・数は候補文の別座標として維持し、同じ候補文に原質問の
 * 別の観測語がない連想を排除する。 */
static unsigned lp_support(const LPWord *q,size_t qn,size_t qi,const LPWord *d,size_t dn,size_t di){
    size_t a=di,z=di+1;while(a&&d[a-1].sentence==d[di].sentence)a--;while(z<dn&&d[z].sentence==d[di].sentence)z++;
    unsigned found=0;
    for(size_t j=0;j<qn;j++){
        if(j==qi||q[j].stop||!*q[j].key)continue;
        bool seen=false;for(size_t h=a;h<z;h++)if(h!=di&&lp_anchor(q+j,d+h)){seen=true;break;}
        if((q[j].cap||q[j].num)&&!seen)return 0;
        if(seen)found++;
    }
    return found;
}
static bool lp_matches(const LPWord *d,char f[6][LP_WORD],size_t n){
    for(size_t j=0;j<n;j++)if(lp_eq(d->key,f[j]))return true;
    return false;
}
static void lp_variant(LPVariant *v,size_t *n,size_t qi,const char *word,size_t sent,unsigned support){
    if(!support)return;
    for(size_t j=0;j<*n;j++)if(v[j].qi==qi&&v[j].sentence==sent&&lp_eq(v[j].surface,word)){if(support>v[j].support)v[j].support=support;return;}
    if(*n==LP_VARIANTS)return;
    LPVariant *p=v+(*n)++;p->qi=qi;p->sentence=sent;p->support=support;strcpy(p->surface,word);
}
static void lp_labels(const Knowledge *k,const LPLemma *l,const LPWord *q,size_t qn,size_t qi,const LPWord *d,size_t dn,LPVariant *v,size_t *nv,bool *limited){
    LexSenses s={0};if(!lp_senses(k,l->lemma,l->pos,&s)||s.n>24)return;
    char visited[LP_LABELS][LP_WORD];size_t vn=0;
    for(size_t j=0;j<s.n;j++){
        ChatBuf labels={0};
        if(!lexicon_labels(k->lexicon,s.id[j],LEX_EN,&labels)){free(labels.s);continue;}
        if(!labels.s)continue;
        char *p=labels.s;
        while(*p){
            char *z=strchr(p,',');if(z)*z=0;
            while(*p==' ')p++;
            size_t n=strlen(p);while(n&&p[n-1]==' ')p[--n]=0;
            if(lp_word(p)&&!lp_eq(p,l->lemma)&&!lp_eq(p,q[qi].key)){
                bool exists=false;
                for(size_t x=0;x<vn;x++)if(lp_eq(p,visited[x]))exists=true;
                if(!exists&&vn<LP_LABELS){
                    strcpy(visited[vn++],p);
                    char surface[LP_WORD],f[6][LP_WORD];
                    /* In exact sense-sharing retrieval, the label is not
                       an asserted replacement unless the source supplies
                       both the lexical coordinate and independent context. */
                    if(lp_realize(k,l,p,surface)&&!lp_eq(surface,q[qi].key)){
                        size_t nf=lp_doc_forms(k,l,p,f);
                        for(size_t di=0;di<dn;di++){
                            if(!lp_matches(d+di,f,nf))continue;
                            unsigned support=lp_support(q,qn,qi,d,dn,di);
                            if(support&&*nv>=LP_VARIANTS)*limited=true;
                            lp_variant(v,nv,qi,surface,d[di].sentence,support);
                        }
                    }
                }else if(!exists)*limited=true;
            }
            if(!z)break;
            p=z+1;
        }
        free(labels.s);
    }
}
static char *lp_rewrite(const char *question,const LPWord *q,size_t qn,const LPVariant *a,const LPVariant *b){
    ChatBuf out={0};const char *p=question;
    for(size_t i=0;i<qn;i++){
        const LPVariant *r=a->qi==i?a:b&&b->qi==i?b:NULL;
        if(!r)continue;
        cb_addn(&out,p,(size_t)(q[i].a-p));cb_add(&out,r->surface);p=q[i].z;
    }
    cb_add(&out,p);return cb_take(&out);
}
static bool lp_add(char **out,size_t *n,size_t cap,char *candidate){
    if(!candidate)return false;
    for(size_t j=0;j<*n;j++)if(chat_equal(candidate,out[j])){free(candidate);return true;}
    if(*n==cap){free(candidate);return false;}
    out[(*n)++]=candidate;return true;
}
size_t reading_lexical_alternatives(const Knowledge *k,const char *body,const char *question,char **out,size_t cap){
    if(!k||!k->lexicon||!body||!question||!out||!cap||strlen(question)>CHAT_QUERY_MAX||strlen(body)>CHAT_DOCUMENT_MAX)return 0;
    LPWord q[LP_QWORDS];size_t qn=0;
    if(!lp_tokenize(question,q,LP_QWORDS,&qn)||qn<2||!lp_wh(q[0].key))return 0;
    /* Lexical alternatives never answer a quoted expression, lexical
       definition or an explicit choice by changing the requested terms. */
    if(strchr(question,'"'))return 0;
    size_t nt=0;
    for(size_t i=0;i<qn;i++){
        if(lp_eq(q[i].key,"or")||lp_eq(q[i].key,"mean")||lp_eq(q[i].key,"meaning")||lp_eq(q[i].key,"word")||lp_eq(q[i].key,"phrase")||lp_eq(q[i].key,"term"))return 0;
        if(!q[i].stop&&*q[i].key)nt++;
    }
    if(nt<2)return 0;
    LPWord *d=calloc(LP_DWORDS,sizeof *d);size_t dn=0,nv=0;LPVariant v[LP_VARIANTS];bool limited=false;
    if(!d||!lp_tokenize(body,d,LP_DWORDS,&dn)){free(d);return 0;}
    for(size_t i=1;i<qn;i++){
        if(q[i].stop||q[i].cap||q[i].num||!lp_word(q[i].key))continue;
        /* Prefer true missing lexical coordinates. When an original term
           already occurs anywhere, preserve its ordinary interpretation. */
        bool literal=false;for(size_t j=0;j<dn;j++)if(lp_anchor(q+i,d+j)){literal=true;break;}
        if(literal)continue;
        LPLemma lemmas[8];size_t nl=lp_lemmas(k,q,qn,i,lemmas);
        for(size_t j=0;j<nl;j++)lp_labels(k,lemmas+j,q,qn,i,d,dn,v,&nv,&limited);
    }
    free(d);if(limited)return 0;
    /* Prefer one replacement. Combine two missing coordinates only when
       both occur in the same independently anchored source sentence. */
    size_t n=0;
    for(size_t j=0;j<nv;j++)if(!lp_add(out,&n,cap,lp_rewrite(question,q,qn,v+j,NULL)))goto overflow;
    for(size_t j=0;j<nv;j++)for(size_t h=j+1;h<nv;h++){
        if(v[j].qi==v[h].qi||v[j].sentence!=v[h].sentence)continue;
        if(!lp_add(out,&n,cap,lp_rewrite(question,q,qn,v+j,v+h)))goto overflow;
    }
    return n;
overflow:
    /* Truncating competing interpretations could silently pick a sense. */
    for(size_t j=0;j<n;j++){free(out[j]);out[j]=NULL;}
    return 0;
}
