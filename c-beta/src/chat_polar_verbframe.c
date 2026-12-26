/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* Role-preserving clause projection. Only explicitly asserted actions and
 * distributive predications are projected; no unseen agent, object or event. */
bool reading_broad_polar(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool reading_polar_inference(const Knowledge*,const char*,const char*,Evidence*,bool*);
#define PV_WORDS 80
typedef struct{char v[80];const char *a,*z;bool name;} PvWord;
typedef struct{PvWord w[PV_WORDS];size_t n;} PvTokens;
typedef struct{const char*a,*z;int truth;bool conflict,failed;} PvResult;
static bool pv_eq(const PvWord*w,const char*s){return !strcmp(w->v,s);}
static bool pv_in(const PvWord*w,const char*const*v){for(size_t i=0;v[i];i++)if(pv_eq(w,v[i]))return true;return false;}
#define PV_IS(w,...) pv_in((w),(const char*const[]){__VA_ARGS__,NULL})
static bool pv_char(unsigned char c){return isalnum(c)||c>=128||c=='\''||c=='-';}
static bool pv_tok(const char*a,const char*z,PvTokens*t){
    *t=(PvTokens){0};const char*p=a;
    while(p<z){
        while(p<z&&!pv_char((unsigned char)*p))p++;
        if(p==z)break;
        if(t->n==PV_WORDS)return false;
        PvWord*w=t->w+t->n++;w->a=p;w->name=isupper((unsigned char)*p)!=0;size_t n=0;
        while(p<z&&pv_char((unsigned char)*p)){if(n+1==sizeof w->v)return false;w->v[n++]=(char)tolower((unsigned char)*p++);}
        w->z=p;w->v[n]=0;
    }return true;
}
static bool pv_sent(const char**p,const char**a,const char**z){
    while(**p&&isspace((unsigned char)**p))(*p)++;
    if(!**p)return false;
    *a=*p;
    while(**p){char c=**p;(*p)++;if(c=='!'||c=='?'||c=='\n'||c=='.')break;}*z=*p;return true;
}
static bool pv_cop(const PvWord*w){return PV_IS(w,"is","are","am","was","were");}
static bool pv_pron(const PvWord*w){return PV_IS(w,"i","he","she","we","you","they","it","him","her","them","us","me","this","that","those","these");}
static bool pv_aux(const PvWord*w){return pv_cop(w)||PV_IS(w,"do","does","did","has","have","had","can","could","will","must","may","might","would","should");}
static bool pv_safe(const PvTokens*t,const char*a,const char*z){
    if(memchr(a,'?',(size_t)(z-a))||memchr(a,'"', (size_t)(z-a))||memchr(a,',',(size_t)(z-a))||memchr(a,';', (size_t)(z-a)))return false;
    for(size_t i=0;i<t->n;i++)if(PV_IS(t->w+i,"if","unless","whether","or","nor","not","never","no","perhaps","maybe","possibly","probably","allegedly","apparently","would","may","might","should","said","says","say","told","tell","thought","thinks","think","believe","believed","claimed","claims","asked","asks","wanted","hoped","wished","planned","expected","seems","seemed","pretended","appeared","supposedly","only","each","both","former","fake","alleged","imaginary","together","collectively","although","because","when","before","after","while","who","which","than","that")||strstr(t->w[i].v,"n't"))return false;
    return true;
}
static size_t pv_find(const PvTokens*t,size_t a,const char*v){for(size_t i=a;i<t->n;i++)if(pv_eq(t->w+i,v))return i;return t->n;}
static bool pv_np(const PvTokens*t,size_t a,size_t z){
    if(a>=z||z-a>7)return false;
    for(size_t i=a;i<z;i++)if(PV_IS(t->w+i,"and","but","with","without","by","for","of","from","to","in","on","at","near","under","into","over","out","up","down","through","around","as","then","later","yesterday","today","now","every","all","some","many","most","more","few","less","another")||pv_aux(t->w+i))return false;
    return true;
}
static bool pv_add(ChatBuf*b,const PvTokens*t,size_t a,size_t z){return a<z&&z<=t->n&&cb_addn(b,t->w[a].a,(size_t)(t->w[z-1].z-t->w[a].a));}
static bool pv_lemma(const Knowledge*k,const PvWord*w,unsigned f,char out[80]){
    LexVerbs v={0};LexVerb one={0};if(!lexical_verbs(k,w->v,&v)||v.limited||!lexical_select(&v,f,NULL,&one))return false;strcpy(out,one.lemma);return true;
}
static bool pv_list(const char*v,const char*const*x){for(size_t i=0;x[i];i++)if(!strcmp(v,x[i]))return true;return false;}
#define PV_LEMMA(v,...) pv_list((v),(const char*const[]){__VA_ARGS__,NULL})
static void pv_eval(const Knowledge*k,const char*q,ChatBuf*b,const char*a,const char*z,PvResult*r){
    if(!b->s||r->failed){free(b->s);return;}
    if(!cb_add(b,".")){r->failed=true;free(b->s);return;}
    bool(*methods[])(const Knowledge*,const char*,const char*,Evidence*,bool*)={reading_broad_polar,reading_polar_inference};
    int val=0;
    for(size_t j=0;j<sizeof methods/sizeof methods[0];j++){
        Evidence e={0};bool p=false;
        if(!methods[j](k,b->s,q,&e,&p)){r->failed=true;evidence_free(&e);break;}
        if(p)for(size_t i=0;i<e.n;i++){int v=!strcmp(e.e[i].value,"一致")?1:!strcmp(e.e[i].value,"反証")?-1:0;if(val&&v&&val!=v)r->conflict=true;if(v)val=v;}
        evidence_free(&e);
    }
    if(val){if(r->truth&&r->truth!=val)r->conflict=true;else if(!r->truth){r->truth=val;r->a=a;r->z=z;}}
    free(b->s);
}
static void pv_clause(const Knowledge*k,const char*q,const PvTokens*t,size_t a,size_t z,size_t v,size_t end,const char*orig,const char*final,PvResult*r){
    ChatBuf b={0};if(pv_add(&b,t,a,z)&&cb_add(&b," ")&&pv_add(&b,t,v,end))pv_eval(k,q,&b,orig,final,r);else free(b.s);
}
static void pv_distribute(const Knowledge*k,const char*q,const PvTokens*t,const char*a,const char*z,PvResult*r){
    size_t j=pv_find(t,1,"and");if(j==t->n||pv_find(t,j+1,"and")!=t->n||j!=1||t->n<4||!t->w[0].name||!t->w[j+1].name||pv_pron(t->w)||pv_pron(t->w+j+1))return;
    size_t p=j+2;
    if(PV_IS(t->w+p,"are","were")){
        if(p+1>=t->n)return;
        if(!pv_np(t,p+1,t->n))return;
        /* Individually predicable adjective or state, not collective roles. */
        LexSenses adj={0};
        if(!k->lexicon||!lexicon_senses(k->lexicon,t->w[p+1].v,LEX_EN,LEX_ADJ,&adj)||!adj.n||adj.limited||p+2!=t->n)return;
        if(PV_IS(t->w+p+1,"married","related","equal","similar","opposite","close","different","separate","identical","compatible","united","adjacent"))return;
        for(size_t i=0;i<2;i++){
            size_t x=i?j+1:0;ChatBuf b={0};
            if(pv_add(&b,t,x,x+1)&&cb_add(&b,pv_eq(t->w+p,"were")?" was ":" is ")&&pv_add(&b,t,p+1,t->n))pv_eval(k,q,&b,a,z,r);else free(b.s);
        }
    }else if(PV_IS(t->w+p,"can","could")&&p+2==t->n&&PV_IS(t->w+p+1,"swim","walk","run","read","write","speak","sing","dance","fly","jump","drive","hear","see","breathe","climb","cook")){
        pv_clause(k,q,t,0,1,p,t->n,a,z,r);pv_clause(k,q,t,j+1,j+2,p,t->n,a,z,r);
    }else if(p+1==t->n){
        char lemma[80];if(!pv_lemma(k,t->w+p,LX_PAST,lemma)||!PV_LEMMA(lemma,"laugh","smile","cry","sleep","swim","run","walk","jump","sneeze","cough","breathe","sing","dance","die","sigh","wake","arrive","leave","rest","wait"))return;
        pv_clause(k,q,t,0,1,p,t->n,a,z,r);pv_clause(k,q,t,j+1,j+2,p,t->n,a,z,r);
    }
}
static void pv_roles(const Knowledge*k,const char*q,const PvTokens*t,const char*a,const char*z,PvResult*r){
    if(t->n<3)return;
    size_t v=SIZE_MAX;char lemma[80]={0};
    /* First finite verb after an uncomplicated nominal subject. */
    for(size_t i=1;i<t->n&&i<8;i++){
        if(i+1<t->n&&pv_lemma(k,t->w+i,LX_PAST,lemma)&&pv_np(t,0,i)&&!pv_pron(t->w)){v=i;break;}
        if(pv_aux(t->w+i))return;
    }
    if(v==SIZE_MAX)return;
    size_t o=v+1;
    size_t and=pv_find(t,o,"and"),to=pv_find(t,o,"to");
    bool transitive=PV_LEMMA(lemma,"open","close","build","demolish","destroy","fix","repair","paint","wash","dry","buy","sell","send","deliver","create","publish","release","design","discover","invent","write","read","carry","break","make","light","extinguish","hire","fire","praise","reward","arrest","find","eat","drink","take","accept","reject","collect","cut","cook","use","choose","visit","move","remove","replace","throw","catch","lift","finish","complete","record","photograph","clean","lock","unlock","pack","fill","empty");
    /* No agentless negative from a particular actor's negated action. */
    if(transitive&&pv_np(t,o,t->n)){
        char*part=NULL;if(lexical_realize(k,lemma,LX_PART,&part)&&part){
            ChatBuf b={0};bool plural=lexical_nominal_plural(t->w[t->n-1].v)&&!t->w[t->n-1].name;
            if(pv_add(&b,t,o,t->n)&&cb_add(&b,plural?" were ":" was ")&&cb_add(&b,part))pv_eval(k,q,&b,a,z,r);else free(b.s);
        }
        free(part);
    }
    /* Object conjunction only for semantically distributive verbs and
       ordinary distinct noun phrases, not relational collective predicates. */
    if(and<t->n&&pv_find(t,and+1,"and")==t->n&&PV_LEMMA(lemma,"buy","sell","wash","dry","paint","clean","read","write","visit","collect","eat","drink","repair","open","close","choose","pack","carry","find","take","remove","replace","accept","reject")&&pv_np(t,o,and)&&pv_np(t,and+1,t->n)){
        for(size_t i=0;i<2;i++){
            size_t x=i?and+1:o,y=i?t->n:and;ChatBuf b={0};
            if(pv_add(&b,t,0,o)&&cb_add(&b," ")&&pv_add(&b,t,x,y))pv_eval(k,q,&b,a,z,r);else free(b.s);
        }
    }
    /* Dative alternation preserves each original participant and the
       same lexical predicate rather than hypothesizing possession. */
    if(!PV_LEMMA(lemma,"give","send","offer","show","teach","hand","lend","sell","bring","write","mail","pass","read","pay","award"))return;
    if(to<t->n&&pv_np(t,o,to)&&to+2==t->n&&(t->w[to+1].name||pv_pron(t->w+to+1))){
        ChatBuf b={0};
        if(pv_add(&b,t,0,o)&&cb_add(&b," ")&&pv_add(&b,t,to+1,t->n)&&cb_add(&b," ")&&pv_add(&b,t,o,to))pv_eval(k,q,&b,a,z,r);else free(b.s);
    }else if(o+2<t->n&&(t->w[o].name||pv_pron(t->w+o))&&PV_IS(t->w+o+1,"a","an","the","his","her","their","my","our","some")&&pv_np(t,o+1,t->n)){
        ChatBuf b={0};
        if(pv_add(&b,t,0,o)&&cb_add(&b," ")&&pv_add(&b,t,o+1,t->n)&&cb_add(&b," to ")&&pv_add(&b,t,o,o+1))pv_eval(k,q,&b,a,z,r);else free(b.s);
    }
}
bool reading_polar_verbframe(const Knowledge*k,const char*body,const char*q,Evidence*out,bool*polar){
    *polar=false;PvTokens qt;
    if(!pv_tok(q,q+strlen(q),&qt)||qt.n<3||!pv_aux(qt.w))return true;
    const char*p=body,*a,*z;PvResult r={0};
    while(pv_sent(&p,&a,&z)&&!r.failed){PvTokens st;if(!pv_tok(a,z,&st)||st.n<3||!pv_safe(&st,a,z))continue;pv_distribute(k,q,&st,a,z,&r);pv_roles(k,q,&st,a,z,&r);}
    if(r.failed)return false;
    if(!r.truth||r.conflict)return true;
    /* A competing directly asserted proposition precludes a projection. */
    bool (*providers[])(const Knowledge*,const char*,const char*,Evidence*,bool*)={reading_broad_polar,reading_polar_inference};
    for(size_t j=0;j<sizeof providers/sizeof providers[0];j++){Evidence e={0};bool b=false;bool ok=providers[j](k,body,q,&e,&b);
        if(!ok){evidence_free(&e);return false;}
        if(b)for(size_t i=0;i<e.n;i++)if(!strcmp(e.e[i].value,r.truth==1?"反証":"一致"))r.conflict=true;
        evidence_free(&e);
    }
    if(r.conflict)return true;
    char*proof=chat_slice(r.a,(size_t)(r.z-r.a));if(!proof)return false;
    bool ok=evidence_add(out,r.truth==1?"一致":"反証","提示資料（明示動作の参与者・対象・態変換）",proof,"reading-polar-verbframe-v1");free(proof);if(ok)*polar=true;return ok;
}
