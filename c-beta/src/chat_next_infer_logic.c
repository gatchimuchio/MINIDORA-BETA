/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_infer_private.h"

/* Quantified propositions: classes and individuals remain different
 * coordinates. Universal inclusion does not imply existence, and the
 * absence of a membership assertion is not a negative membership. */
#define NL_C 48u
#define NL_E 64u
#define NL_X 96u
typedef struct{NiSpan a,b,proof;int kind;bool universal,negative,valid;int tense;} NlFact;
typedef struct{NiSpan name;NiSpan yes[NL_C],no[NL_C];} NlEntity;
typedef struct{size_t a,b;NiSpan proof;} NlWitness;
typedef struct{
    NiSpan cls[NL_C],inc[NL_C][NL_C],dis[NL_C][NL_C];
    NlEntity ent[NL_E];NlWitness witness[NL_X];size_t cn,en,wn;bool bad;
} NlGraph;
typedef enum{NL_MEMBER,NL_ALL,NL_SOME,NL_NONE,NL_SOME_NOT} NlMode;
typedef struct{NlMode mode;NiSpan a,b;bool negative;int tense;} NlQuery;
static bool nl_class(NiSpan s){
    NiText t=ni_tokens(s);if(!ni_nominal(s)||t.n>5)return false;
    for(size_t j=0;j<t.n;j++)if(NI_IS(t.w+j,"only","most","many","few","several","at","least","almost","exactly","not","both","some","any","all","every","none")||isdigit((unsigned char)t.w[j].key[0]))return false;
    return true;
}
static bool nl_entity(NiSpan s){
    if(!ni_nominal(s))return false;
    NiText t=ni_tokens(s);
    if(t.n>6||!t.n)return false;
    if(ni_eq(t.w,"the"))return t.n>1;
    return isupper((unsigned char)*t.w[0].s.a)!=0;
}
static NlFact nl_parse(const NiText*t,NiSpan proof,int tense){
    NlFact f={0};const NiWord*w=t->w;
    if(t->bad||t->n<3)return f;
    for(size_t j=0;j<t->n;j++)if(ni_prohibited(w+j)||NI_IS(w+j,"most","many","few","several","usually","often","sometimes","almost","never","possibly","except"))return f;
    size_t a=0;
    int quant=0; /* 1 all, 2 some, 3 no, 4 only */
    if(NI_IS(w,"all","every","each"))quant=1,a=1;
    else if(NI_IS(w,"some","certain"))quant=2,a=1;
    else if(ni_eq(w,"no"))quant=3,a=1;
    else if(ni_eq(w,"only"))quant=4,a=1;
    for(size_t j=a+1;j+1<t->n;j++)if(ni_be(w+j)&&ni_tense(w+j)==tense){
        size_t b=j+1;bool neg=ni_eq(w+b,"not");if(neg)b++;
        NiSpan left=ni_range(t,a,j),right=ni_range(t,b,t->n);
        if(!nl_class(right))continue;
        if(quant){
            if(!nl_class(left))continue;
            if(quant==2&&neg)continue; /* existential complement is a different relation */
            if((quant==3||quant==4)&&neg)continue;
            if(quant==4){NiSpan tmp=left;left=right;right=tmp;}
            return(NlFact){left,right,proof,quant==2?2:1,true,neg||quant==3,true,tense};
        }
        /* "A dog is a mammal" is ambiguous generic/individual, so only
         * a definite entity or proper name contributes a named witness.
         * A/an marker is necessary for a class membership assertion. */
        if(!nl_entity(left)||b>=t->n||!NI_IS(w+b,"a","an"))continue;
        return(NlFact){left,right,proof,0,false,neg,true,tense};
    }
    return f;
}
static bool nl_query(const char*q,NlQuery*out){
    NiText t=ni_tokens(ni_str(q));const NiWord*w=t.w;if(t.bad||t.n<3||!ni_be(w))return false;
    NlQuery r={0};r.tense=ni_tense(w);
    size_t a=1;
    if(ni_eq(w+a,"all")||ni_eq(w+a,"every")||ni_eq(w+a,"each")){r.mode=NL_ALL;a++;}
    else if(NI_IS(w+a,"any","some")){r.mode=NL_SOME;a++;}
    else if(ni_eq(w+a,"no")){r.mode=NL_NONE;a++;}
    else r.mode=NL_MEMBER;
    if(a+2>t.n)return false;
    if(r.mode==NL_MEMBER){
        for(size_t j=a+1;j+1<t.n;j++){
            size_t b=j;bool neg=ni_eq(w+b,"not");if(neg)b++;
            if(b>=t.n||!NI_IS(w+b,"a","an"))continue;
            NiSpan left=ni_range(&t,a,j),right=ni_range(&t,b,t.n);
            if(nl_entity(left)&&nl_class(right)){
                r.a=left;r.b=right;r.negative=neg;*out=r;return true;
            }
        }
        return false;
    }
    /* Copular inversion has no delimiter between its two nominals.
     * To avoid choosing arbitrary noun-phrase boundaries only the simple
     * singleton class question, or a determiner-delimited second nominal,
     * binds here. */
    for(size_t j=a+1;j<t.n;j++){
        size_t b=j;bool neg=ni_eq(w+b,"not");if(neg)b++;
        if(b>=t.n)continue;
        if(j!=a+1&&!ni_det(w+b))continue;
        if(j==a+1&&!ni_det(w+b)&&t.n!=b+1)continue;
        NiSpan left=ni_range(&t,a,j),right=ni_range(&t,b,t.n);
        if(!nl_class(left)||!nl_class(right))continue;
        r.a=left;r.b=right;
        if(neg){r.mode=r.mode==NL_ALL?NL_NONE:r.mode==NL_NONE?NL_ALL:NL_SOME_NOT;}
        *out=r;return true;
    }
    return false;
}
static size_t nl_cls(NlGraph*g,NiSpan s){
    for(size_t j=0;j<g->cn;j++)if(ni_noun_same(s,g->cls[j]))return j;
    if(g->cn==NL_C){g->bad=true;return SIZE_MAX;}
    size_t n=g->cn++;g->cls[n]=s;return n;
}
static size_t nl_ent(NlGraph*g,NiSpan s){
    for(size_t j=0;j<g->en;j++)if(ni_same(s,g->ent[j].name))return j;
    if(g->en==NL_E){g->bad=true;return SIZE_MAX;}
    size_t n=g->en++;g->ent[n].name=s;return n;
}
static void nl_record(NiSpan*dst,NiSpan proof){if(ni_empty(*dst))*dst=proof;}
static void nl_add(NlGraph*g,NlFact f){
    if(!f.valid||g->bad)return;
    size_t b=nl_cls(g,f.b);if(b==SIZE_MAX)return;
    if(!f.universal){
        size_t a=nl_ent(g,f.a);if(a==SIZE_MAX)return;
        nl_record(f.negative?g->ent[a].no+b:g->ent[a].yes+b,f.proof);
        return;
    }
    size_t a=nl_cls(g,f.a);if(a==SIZE_MAX)return;
    if(f.kind==2){
        if(g->wn==NL_X){g->bad=true;return;}
        g->witness[g->wn++]=(NlWitness){a,b,f.proof};return;
    }
    if(f.negative){
        nl_record(&g->dis[a][b],f.proof);nl_record(&g->dis[b][a],f.proof);
    }else nl_record(&g->inc[a][b],f.proof);
}
static void nl_close(NlGraph*g){
    /* Inclusion closure, then inherit disjointness downward along both
     * class axes. Empty intersection alone never proves a class empty. */
    for(size_t m=0;m<g->cn;m++)for(size_t a=0;a<g->cn;a++)for(size_t b=0;b<g->cn;b++)
        if(!ni_empty(g->inc[a][m])&&!ni_empty(g->inc[m][b]))
            nl_record(&g->inc[a][b],ni_union(g->inc[a][m],g->inc[m][b]));
    for(size_t a=0;a<g->cn;a++)for(size_t b=0;b<g->cn;b++)for(size_t m=0;m<g->cn;m++){
        if(!ni_empty(g->inc[a][m])&&!ni_empty(g->dis[m][b])){
            NiSpan s=ni_union(g->inc[a][m],g->dis[m][b]);nl_record(&g->dis[a][b],s);nl_record(&g->dis[b][a],s);
        }
    }
    /* A second pass covers inheritance along both dimensions regardless
     * of node insertion order, using the already transitively closed inc. */
    for(size_t a=0;a<g->cn;a++)for(size_t b=0;b<g->cn;b++)for(size_t m=0;m<g->cn;m++){
        if(!ni_empty(g->inc[a][m])&&!ni_empty(g->dis[m][b])){
            NiSpan s=ni_union(g->inc[a][m],g->dis[m][b]);nl_record(&g->dis[a][b],s);nl_record(&g->dis[b][a],s);
        }
    }
    for(size_t e=0;e<g->en;e++){
        NlEntity*n=g->ent+e;
        for(size_t a=0;a<g->cn;a++)if(!ni_empty(n->yes[a]))for(size_t b=0;b<g->cn;b++){
            if(!ni_empty(g->inc[a][b]))nl_record(n->yes+b,ni_union(n->yes[a],g->inc[a][b]));
            if(!ni_empty(g->dis[a][b]))nl_record(n->no+b,ni_union(n->yes[a],g->dis[a][b]));
        }
        for(size_t b=0;b<g->cn;b++)if(!ni_empty(n->no[b]))for(size_t a=0;a<g->cn;a++)if(!ni_empty(g->inc[a][b]))nl_record(n->no+a,ni_union(n->no[b],g->inc[a][b]));
    }
}
static size_t nl_find_cls(const NlGraph*g,NiSpan s){
    for(size_t j=0;j<g->cn;j++)if(ni_noun_same(s,g->cls[j]))return j;
    return SIZE_MAX;
}
static size_t nl_find_ent(const NlGraph*g,NiSpan s){
    for(size_t j=0;j<g->en;j++)if(ni_same(s,g->ent[j].name))return j;
    return SIZE_MAX;
}
static bool nl_witness_has(const NlGraph*g,const NlWitness*w,size_t cls,NiSpan*proof){
    if(w->a==cls||w->b==cls){*proof=w->proof;return true;}
    if(!ni_empty(g->inc[w->a][cls])){*proof=ni_union(w->proof,g->inc[w->a][cls]);return true;}
    if(!ni_empty(g->inc[w->b][cls])){*proof=ni_union(w->proof,g->inc[w->b][cls]);return true;}
    return false;
}
static void nl_overlap(const NlGraph*g,size_t a,size_t b,NiSpan*some,NiSpan*counter){
    for(size_t j=0;j<g->en;j++){
        const NlEntity*n=g->ent+j;
        if(!ni_empty(n->yes[a])&&!ni_empty(n->yes[b]))nl_record(some,ni_union(n->yes[a],n->yes[b]));
        if(!ni_empty(n->yes[a])&&!ni_empty(n->no[b]))nl_record(counter,ni_union(n->yes[a],n->no[b]));
    }
    for(size_t j=0;j<g->wn;j++){
        NiSpan pa={0},pb={0};const NlWitness*w=g->witness+j;
        if(nl_witness_has(g,w,a,&pa)&&nl_witness_has(g,w,b,&pb))nl_record(some,ni_union(pa,pb));
        if(nl_witness_has(g,w,a,&pa)){
            for(size_t c=0;c<g->cn;c++)if(!ni_empty(g->dis[c][b])&&nl_witness_has(g,w,c,&pb)){
                nl_record(counter,ni_union(ni_union(pa,pb),g->dis[c][b]));break;
            }
        }
    }
}
bool reading_next_infer_logic(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)k;(void)i;*polar=false;
    if(!ni_safe_source(body,q))return true;
    NlQuery query={0};if(!nl_query(q,&query))return true;
    NlGraph*g=calloc(1,sizeof*g);if(!g)return false;
    const char*p=body;NiSpan s;
    while(ni_next(&p,&s)){
        if(ni_empty(s)||ni_quoted(s))continue;
        NiText t=ni_tokens(s);nl_add(g,nl_parse(&t,s,query.tense));
        if(g->bad){free(g);return true;}
    }
    nl_close(g);
    size_t b=nl_find_cls(g,query.b);
    if(b==SIZE_MAX){free(g);return true;}
    NiSpan yes={0},no={0},some={0},counter={0};
    if(query.mode==NL_MEMBER){
        size_t a=nl_find_ent(g,query.a);
        if(a!=SIZE_MAX){yes=g->ent[a].yes[b];no=g->ent[a].no[b];}
    }else{
        size_t a=nl_find_cls(g,query.a);
        if(a!=SIZE_MAX){
            nl_overlap(g,a,b,&some,&counter);
            if(query.mode==NL_ALL){yes=g->inc[a][b];no=counter;}
            else if(query.mode==NL_SOME){yes=some;no=g->dis[a][b];}
            else if(query.mode==NL_NONE){yes=g->dis[a][b];no=some;}
            else {yes=counter;no=g->inc[a][b];}
        }
    }
    if(query.negative){NiSpan swap=yes;yes=no;no=swap;}
    bool ok=true;
    if(!ni_empty(yes)&&ni_empty(no))ok=ni_polar(out,1,yes,"提示資料（個体・類・量化関係の証拠）","reading-next-logic-v1",polar);
    else if(ni_empty(yes)&&!ni_empty(no))ok=ni_polar(out,-1,no,"提示資料（個体・類・量化関係の証拠）","reading-next-logic-v1",polar);
    free(g);return ok;
}
