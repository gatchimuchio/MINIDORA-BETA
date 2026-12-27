/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* Independent source-grounded operators: compositional conjunction,
 * reversible comparative relations, literal numeric comparisons and
 * explicitly asserted subordinate clauses. No answer priors. */
bool reading_broad_polar(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool reading_polar_inference(const Knowledge*,const char*,const char*,Evidence*,bool*);
#define PF_WORDS 96
typedef struct {const char *a,*z;char v[80];} PfWord;
typedef struct {PfWord w[PF_WORDS];size_t n;} PfTokens;
typedef struct {int truth;char *proof;bool conflict,failed;} PfResult;
static bool pf_eq(const PfWord*w,const char*v){return !strcmp(w->v,v);}
static bool pf_in(const PfWord*w,const char*const*v){for(size_t i=0;v[i];i++)if(pf_eq(w,v[i]))return true;return false;}
#define PF_IS(w,...) pf_in((w),(const char*const[]){__VA_ARGS__,NULL})
static bool pf_char(unsigned char c){return isalnum(c)||c>=128||c=='\''||c=='-'||c=='.';}
static bool pf_token(const char*a,const char*z,PfTokens*t){
    *t=(PfTokens){0};const char*p=a;
    while(p<z){
        while(p<z&&(!pf_char((unsigned char)*p)||*p=='.'))p++;
        if(p==z)break;
        if(t->n==PF_WORDS)return false;
        PfWord*w=t->w+t->n++;w->a=p;size_t n=0;
        while(p<z&&pf_char((unsigned char)*p)){
            if(*p=='.'&&!(p>w->a&&isdigit((unsigned char)p[-1])&&p+1<z&&isdigit((unsigned char)p[1])))break;
            if(n+1==sizeof w->v)return false;
            w->v[n++]=(char)tolower((unsigned char)*p++);
        }
        w->v[n]=0;w->z=p;
    }
    return true;
}
static bool pf_be(const PfWord*w){return PF_IS(w,"is","are","am","was","were");}
static bool pf_aux(const PfWord*w){return pf_be(w)||PF_IS(w,"do","does","did","has","have","had","can","could","will","would","may","might","must","shall","should");}
static int pf_tense(const PfWord*w){return PF_IS(w,"was","were","did","had","could")?1:PF_IS(w,"is","are","am","do","does","has","have","can")?2:0;}
static bool pf_risk(const PfTokens*t){
    for(size_t j=0;j<t->n;j++)if(PF_IS(t->w+j,"if","unless","whether","or","nor","perhaps","maybe","possibly","probably","would","might","should","could","allegedly","apparently","said","says","say","thought","thinks","think","believed","believes","believe","imagined","pretended","planned","wanted","wants","hopes","hoped","asked","asks","claimed","claims","seemed","seems","appeared","appears","reportedly","reported","suspected","expected","wished","wishes"))return true;
    return false;
}
static bool pf_valid_span(const PfTokens*t,size_t a,size_t z){
    if(a>=z||z>t->n||z-a>10)return false;
    for(size_t i=a;i<z;i++)if(PF_IS(t->w+i,"and","or","but","not","never","no","if","who","which","that","whether","some","every","all","any","more","less","than","in","at","to","with","from","for","by"))return false;
    return true;
}
static bool pf_add(ChatBuf*b,const PfTokens*t,size_t a,size_t z){return a<z&&z<=t->n&&cb_addn(b,t->w[a].a,(size_t)(t->w[z-1].z-t->w[a].a));}
static bool pf_same(const PfTokens*a,size_t x,size_t y,const PfTokens*b,size_t s,size_t t){
    if(x<y&&PF_IS(a->w+x,"the","a","an"))x++;
    if(s<t&&PF_IS(b->w+s,"the","a","an"))s++;
    if(y-x!=t-s||x==y)return false;
    while(x<y)if(strcmp(a->w[x++].v,b->w[s++].v))return false;
    return true;
}
static size_t pf_find(const PfTokens*t,size_t a,const char*v){for(size_t i=a;i<t->n;i++)if(pf_eq(t->w+i,v))return i;return t->n;}
static bool pf_sent(const char**p,const char**a,const char**z){
    while(**p&&isspace((unsigned char)**p))(*p)++;
    if(!**p)return false;
    *a=*p;
    while(**p){char c=**p;(*p)++;
        if(c=='?'||c=='!'||c=='\n'||(c=='.'&&!((*p)-2>=*a&&isdigit((unsigned char)(*p)[-2])&&isdigit((unsigned char)**p))))break;
    }
    *z=*p;return true;
}
static void pf_dispose(PfResult*r){free(r->proof);r->proof=NULL;}
static void pf_note(PfResult*r,int truth,const char*a,const char*z){
    if(!truth||r->failed)return;
    if(r->truth&&r->truth!=truth){r->conflict=true;return;}
    if(r->truth)return;
    r->proof=chat_slice(a,(size_t)(z-a));if(!r->proof){r->failed=true;return;}r->truth=truth;
}
static int pf_value(const Evidence*e){int truth=0;for(size_t i=0;i<e->n;i++){int v=!strcmp(e->e[i].value,"一致")?1:!strcmp(e->e[i].value,"反証")?-1:0;if(!v)continue;if(truth&&truth!=v)return 0;truth=v;}return truth;}
static PfResult pf_primitive(const Knowledge*k,const char*body,const char*q){
    PfResult r={0};
    bool (*providers[])(const Knowledge*,const char*,const char*,Evidence*,bool*)={reading_broad_polar,reading_polar_inference};
    for(size_t j=0;j<sizeof providers/sizeof providers[0];j++){
        Evidence e={0};bool polar=false;
        if(!providers[j](k,body,q,&e,&polar)){r.failed=true;evidence_free(&e);break;}
        int v=polar?pf_value(&e):0;
        if(v)for(size_t i=0;i<e.n;i++)if(e.e[i].document&&strstr(body,e.e[i].document)){pf_note(&r,v,e.e[i].document,e.e[i].document+strlen(e.e[i].document));break;}
        evidence_free(&e);
    }
    if(r.conflict)r.truth=0;
    return r;
}
typedef struct {int axis,sign;bool neg;size_t a,b,c,d;int tense;} PfCompare;
static bool pf_cmpword(const PfWord*w,int*axis,int*sign){
    static const char*const p[][2]={{"older","younger"},{"taller","shorter"},{"heavier","lighter"},{"larger","smaller"},{"faster","slower"},{"longer","shorter"},{"higher","lower"},{"earlier","later"},{"warmer","colder"},{"richer","poorer"},{"stronger","weaker"},{"wider","narrower"},{"deeper","shallower"},{"closer","farther"},{"above","below"},{"before","after"},{"inside","outside"}};
    /* shorter aliases length/height; comparative entailment is safe only
     * for a matched lexical pair, not cross-domain numerical inference. */
    for(size_t j=0;j<sizeof p/sizeof p[0];j++)for(size_t n=0;n<2;n++)if(pf_eq(w,p[j][n])){*axis=(int)j+1;*sign=n?-1:1;return true;}
    return false;
}
static bool pf_compare(const PfTokens*t,bool question,PfCompare*out){
    *out=(PfCompare){0};if(t->n<4)return false;
    size_t verb=0;if(question){if(!pf_be(t->w))return false;verb=1;}
    else{while(verb<t->n&&!pf_be(t->w+verb))verb++;if(!verb||verb==t->n)return false;}
    size_t v=question?verb:verb+1;
    if(question)while(v<t->n&&!PF_IS(t->w+v,"not","never")&&!pf_cmpword(t->w+v,&out->axis,&out->sign))v++;
    if(v<t->n&&PF_IS(t->w+v,"not","never")){if(!pf_eq(t->w+v,"not"))return false;out->neg=true;v++;}
    if(v>=t->n||!pf_cmpword(t->w+v,&out->axis,&out->sign))return false;
    out->a=question?1:0;out->b=question?(out->neg?v-1:v):verb;
    out->tense=pf_tense(t->w+(question?0:verb));v++;
    if(out->axis<15){if(v>=t->n||!pf_eq(t->w+v,"than"))return false;v++;}
    out->c=v;out->d=t->n;
    if(out->axis==17)return false; /* inside-outside is not reciprocal */
    return pf_valid_span(t,out->a,out->b)&&pf_valid_span(t,out->c,out->d);
}
static int pf_comparison(const PfTokens*q,const PfTokens*s){
    PfCompare a,b;if(!pf_compare(q,true,&a)||!pf_compare(s,false,&b)||a.axis!=b.axis||a.tense!=b.tense)return 0;
    bool same=pf_same(q,a.a,a.b,s,b.a,b.b)&&pf_same(q,a.c,a.d,s,b.c,b.d);
    bool rev=pf_same(q,a.a,a.b,s,b.c,b.d)&&pf_same(q,a.c,a.d,s,b.a,b.b);
    if(!same&&!rev)return 0;
    int sign=rev?-b.sign:b.sign;
    if(sign==a.sign)return b.neg==a.neg?1:-1;
    if(!b.neg)return a.neg?1:-1;
    return 0; /* not greater does not prove less */
}
static bool pf_number(const PfWord*w,long double*n){
    static const char*const names[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty"};
    for(size_t j=0;j<sizeof names/sizeof names[0];j++)if(pf_eq(w,names[j])){*n=(long double)j;return true;}
    char *z=NULL;*n=strtold(w->v,&z);return z!=w->v&&!*z&&isfinite(*n)&&*n>=0;
}
typedef struct {size_t a,b,c,d;long double num;int tense,op;bool be,neg;} PfAmount;
static bool pf_amount(const PfTokens*t,bool question,PfAmount*out){
    *out=(PfAmount){0};if(t->n<4)return false;
    size_t p=0;
    if(question){
        if(pf_be(t->w)){out->be=true;out->tense=pf_tense(t->w);p=1;out->a=p;while(p<t->n&&!PF_IS(t->w+p,"more","less","fewer","over","under","exactly","at","not")&&!pf_number(t->w+p,&out->num))p++;out->b=p;}
        else if(PF_IS(t->w,"did","do","does")){out->tense=pf_tense(t->w);out->a=1;p=pf_find(t,1,"have");out->b=p;if(p==t->n)return false;p++;}
        else return false;
    }else{
        out->a=0;while(p<t->n&&!pf_be(t->w+p)&&!PF_IS(t->w+p,"have","has","had"))p++;if(p==t->n)return false;
        out->b=p;out->be=pf_be(t->w+p);out->tense=pf_tense(t->w+p);p++;
    }
    if(!pf_valid_span(t,out->a,out->b)||!out->tense||p>=t->n)return false;
    if(question){
        if(PF_IS(t->w+p,"more","less","fewer")){out->op=pf_eq(t->w+p,"more")?1:-1;p++;if(p>=t->n||!pf_eq(t->w+p,"than"))return false;p++;}
        else if(PF_IS(t->w+p,"over","under")){out->op=pf_eq(t->w+p,"over")?1:-1;p++;}
        else if(pf_eq(t->w+p,"at")){p++;if(p>=t->n||!PF_IS(t->w+p,"least","most"))return false;out->op=pf_eq(t->w+p,"least")?2:-2;p++;}
        else if(PF_IS(t->w+p,"exactly"))p++;
        else if(PF_IS(t->w+p,"not")){out->neg=true;p++;}
    }
    if(!question&&p<t->n&&pf_eq(t->w+p,"exactly"))p++;
    if(p>=t->n||!pf_number(t->w+p,&out->num))return false;
    out->c=p+1;out->d=t->n;
    if(!pf_valid_span(t,out->c,out->d))return false;
    if(out->be&&!(out->d-out->c==2&&PF_IS(t->w+out->c,"year","years")&&pf_eq(t->w+out->c+1,"old")))return false;
    return true;
}
static int pf_amount_cmp(const PfTokens*q,const PfTokens*s){
    PfAmount a,b;if(!pf_amount(q,true,&a)||!pf_amount(s,false,&b)||!a.op||a.be!=b.be||a.tense!=b.tense||!pf_same(q,a.a,a.b,s,b.a,b.b)||!pf_same(q,a.c,a.d,s,b.c,b.d))return 0;
    bool yes=a.op==1?b.num>a.num:a.op==-1?b.num<a.num:a.op==2?b.num>=a.num:b.num<=a.num;
    return yes!=a.neg?1:-1;
}
static bool pf_clause_risk(const char*a,const char*z,const PfTokens*t){
    return pf_risk(t)||memchr(a,'?',(size_t)(z-a))||memchr(a,'"', (size_t)(z-a))||memchr(a,';', (size_t)(z-a));
}
static void pf_project(const Knowledge*k,const char*q,const char*a,const char*z,const char*original,const char*end,PfResult*r){
    if(a>=z||r->failed)return;
    char*slice=chat_slice(a,(size_t)(z-a));if(!slice){r->failed=true;return;}
    PfResult v=pf_primitive(k,slice,q);free(slice);
    if(v.failed)r->failed=true;
    if(v.truth)pf_note(r,v.truth,original,end);
    if(v.conflict)r->conflict=true;
    pf_dispose(&v);
}
static void pf_segments(const Knowledge*k,const char*q,const char*a,const char*z,const PfTokens*t,PfResult*r){
    if(t->n<5)return;
    /* Factual fronted temporal/concessive subordinate clauses. Exclude
     * until, conditionals, reported or hypothetical contexts. */
    if(PF_IS(t->w,"after","before","when","while","although","though","because","since")){
        const char*comma=memchr(a,',',(size_t)(z-a));
        if(comma){pf_project(k,q,t->w[1].a,comma,a,z,r);pf_project(k,q,comma+1,z,a,z,r);}
    } else {
        for(size_t i=2;i+2<t->n;i++)if(PF_IS(t->w+i,"after","before","when","while","although","though","because","since")){
            /* Only split a complete main clause followed by a finite
             * subject-predicate clause; a projected fragment has no truth. */
            pf_project(k,q,a,t->w[i].a,a,z,r);pf_project(k,q,t->w[i+1].a,z,a,z,r);
        }
    }
    /* Nonrestrictive relative clauses explicitly separated by comma. */
    for(size_t i=1;i+2<t->n;i++)if(PF_IS(t->w+i,"who","which")){
        const char*c1=memchr(t->w[i-1].z,',',(size_t)(t->w[i].a-t->w[i-1].z));
        const char*c2=memchr(t->w[i].z,',',(size_t)(z-t->w[i].z));
        if(!c1||!c2||!pf_valid_span(t,0,i))continue;
        bool finite=pf_aux(t->w+i+1)||lexical_verb_known(k,t->w[i+1].v,LX_PAST|LX_THIRD);
        if(!finite)continue;
        ChatBuf b={0};
        if(pf_add(&b,t,0,i)&&cb_add(&b," ")&&cb_addn(&b,t->w[i+1].a,(size_t)(c2-t->w[i+1].a))&&cb_add(&b,"."))pf_project(k,q,b.s,b.s+b.n,a,z,r);
        free(b.s);
        b=(ChatBuf){0};
        if(pf_add(&b,t,0,i)&&cb_add(&b," ")&&cb_addn(&b,c2+1,(size_t)(z-c2-1)))pf_project(k,q,b.s,b.s+b.n,a,z,r);
        free(b.s);
    }
}
static bool pf_out(Evidence*out,bool*polar,int val,const char*proof){
    if(!evidence_add(out,val==1?"一致":"反証","提示資料（明示命題の比較・構成）",proof,"reading-polar-frame-v1"))return false;
    *polar=true;return true;
}
static bool pf_conjunction(const Knowledge*k,const char*body,const PfTokens*t,Evidence*out,bool*polar){
    if(t->n<5||!pf_aux(t->w))return true;
    const size_t j=pf_find(t,1,"and");if(j==t->n||j<2||j+1==t->n||pf_find(t,j+1,"and")!=t->n||pf_find(t,1,"not")!=t->n||pf_find(t,1,"never")!=t->n||pf_find(t,1,"or")!=t->n)return true;
    size_t v=t->n;
    if(!pf_be(t->w))for(size_t i=2;i<j;i++)if(lexical_verb_known(k,t->w[i].v,LX_BASE)){v=i;break;}
    ChatBuf a={0},b={0};bool built=false;
    /* Shared-subject, explicitly coordinated verbal predicates. */
    if(v<j&&pf_valid_span(t,1,v)&&lexical_verb_known(k,t->w[j+1].v,LX_BASE)){
        built=pf_add(&a,t,0,j)&&cb_add(&a,"?")&&pf_add(&b,t,0,v)&&cb_add(&b," ")&&pf_add(&b,t,j+1,t->n)&&cb_add(&b,"?");
    }else if(pf_be(t->w)&&j==2&&j+2<t->n&&isupper((unsigned char)*t->w[1].a)&&isupper((unsigned char)*t->w[j+1].a)){
        /* Two named subjects with shared predication. */
        const char*cop=pf_tense(t->w)==1?"Was ":"Is ";
        built=cb_add(&a,cop)&&pf_add(&a,t,1,j)&&cb_add(&a," ")&&pf_add(&a,t,j+2,t->n)&&cb_add(&a,"?")&&cb_add(&b,cop)&&pf_add(&b,t,j+1,j+2)&&cb_add(&b," ")&&pf_add(&b,t,j+2,t->n)&&cb_add(&b,"?");
    }
    bool ok=true;
    if(built){
        PfResult x=pf_primitive(k,body,a.s),y=pf_primitive(k,body,b.s);
        if(x.failed||y.failed)ok=false;
        else if(!x.conflict&&!y.conflict){
            if(x.truth==1&&y.truth==1){ok=pf_out(out,polar,1,x.proof);if(ok&&strcmp(x.proof,y.proof))ok=pf_out(out,polar,1,y.proof);}
            else if(x.truth==-1||y.truth==-1)ok=pf_out(out,polar,-1,x.truth==-1?x.proof:y.proof);
        }
        pf_dispose(&x);pf_dispose(&y);
    }
    free(a.s);free(b.s);return ok;
}
bool reading_polar_frame(const Knowledge*k,const char*body,const char*q,Evidence*out,bool*polar){
    *polar=false;PfTokens qt;
    if(!pf_token(q,q+strlen(q),&qt)||qt.n<3||!pf_aux(qt.w))return true;
    if(!pf_conjunction(k,body,&qt,out,polar))return false;
    if(*polar)return true;
    PfResult r={0};const char*p=body,*a,*z;
    while(pf_sent(&p,&a,&z)&&!r.failed){
        PfTokens st;if(!pf_token(a,z,&st)||st.n<3||pf_clause_risk(a,z,&st))continue;
        int v=pf_comparison(&qt,&st);if(v)pf_note(&r,v,a,z);
        v=pf_amount_cmp(&qt,&st);if(v)pf_note(&r,v,a,z);
        pf_segments(k,q,a,z,&st,&r);
    }
    bool ok=!r.failed;
    if(ok&&r.truth&&!r.conflict){
        PfResult direct=pf_primitive(k,body,q);
        if(direct.failed)ok=false;
        else if(!direct.conflict&&(!direct.truth||direct.truth==r.truth))ok=pf_out(out,polar,r.truth,r.proof);
        pf_dispose(&direct);
    }
    pf_dispose(&r);return ok;
}
