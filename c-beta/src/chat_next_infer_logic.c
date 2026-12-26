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

/* 共通意味座標上の量化作用。語彙・名詞・量化要求文法は既存の
 * nl_* を使用するが、原文全体を独立再走査せず、観測フレームを
 * 個体/類/存在証人へ変換する。根拠は独立原文断片の集合。 */
#include "chat_hds_meaning.h"
#define HL_PROOFS 256u
#define HL_FINITE 24u
typedef struct{uint64_t bits[4];} HlProof;
typedef struct{NiSpan name;HlProof yes[NL_C],no[NL_C];} HlEntity;
typedef struct{size_t a,b;bool negative;HlProof proof;} HlWitness;
typedef struct{size_t cls,n,member[NL_E];HlProof proof;bool conflict;} HlFinite;
typedef struct{
    NiSpan cls[NL_C];HlProof inc[NL_C][NL_C],dis[NL_C][NL_C];
    HlEntity ent[NL_E];HlWitness witnesses[NL_X];HlFinite finite[HL_FINITE];
    const char *proof[HL_PROOFS];size_t cn,en,wn,fn,pn;bool limited;
} HlGraph;

static bool hl_empty(HlProof a){return !(a.bits[0]|a.bits[1]|a.bits[2]|a.bits[3]);}
static HlProof hl_union(HlProof a,HlProof b){
    return(HlProof){{a.bits[0]|b.bits[0],a.bits[1]|b.bits[1],
                     a.bits[2]|b.bits[2],a.bits[3]|b.bits[3]}};
}
static void hl_record(HlProof *dest,HlProof p){if(hl_empty(*dest))*dest=p;}
static HlProof hl_proof(HlGraph *g,const char *s){
    HlProof p={0};size_t j=0;
    if(!s||!*s)return p;
    for(;j<g->pn;j++)if(!strcmp(g->proof[j],s))break;
    if(j==g->pn){
        if(g->pn==HL_PROOFS){g->limited=true;return p;}
        g->proof[g->pn++]=s;
    }
    p.bits[j/64]|=UINT64_C(1)<<(j%64);return p;
}
static size_t hl_find_cls(const HlGraph *g,NiSpan s){
    for(size_t j=0;j<g->cn;j++)if(ni_noun_same(s,g->cls[j]))return j;
    return SIZE_MAX;
}
static size_t hl_find_ent(const HlGraph *g,NiSpan s){
    for(size_t j=0;j<g->en;j++)if(ni_same(s,g->ent[j].name))return j;
    return SIZE_MAX;
}
static size_t hl_cls(HlGraph *g,NiSpan s){
    size_t j=hl_find_cls(g,s);if(j!=SIZE_MAX)return j;
    if(g->cn==NL_C){g->limited=true;return SIZE_MAX;}
    j=g->cn++;g->cls[j]=s;return j;
}
static size_t hl_ent(HlGraph *g,NiSpan s){
    size_t j=hl_find_ent(g,s);if(j!=SIZE_MAX)return j;
    if(g->en==NL_E){g->limited=true;return SIZE_MAX;}
    j=g->en++;g->ent[j].name=s;return j;
}
static int hl_tense(HmTime t){return t==HM_PAST?1:t==HM_PRESENT?2:0;}
static bool hl_atomic(const HmFrame *f,const NlQuery *q){
    if(f->scope!=HM_ASSERT||f->japanese||f->speech||f->modal||f->qualifier||
       f->relative_full||f->aspect||f->complement||f->derived||
       (f->relation!=HM_PREDICATE&&f->relation!=HM_CLASS)||hl_tense(f->tense)!=q->tense||
       !f->role[HM_SUBJECT]||!f->role[HM_OBJECT])return false;
    for(size_t r=0;r<HM_ROLES;r++)if(r!=HM_SUBJECT&&r!=HM_OBJECT&&f->role[r])return false;
    return true;
}
static bool hl_words_equal(const NiText *a,size_t at,const NiText *b){
    if(a->bad||b->bad||at+b->n>a->n)return false;
    for(size_t j=0;j<b->n;j++)if(strcmp(a->w[at+j].key,b->w[j].key))return false;
    return true;
}
static bool hl_clean_source(const NiText *t,NiSpan original){
    if(t->bad||!t->n||ni_quoted(original))return false;
    for(size_t j=0;j<t->n;j++)if(ni_prohibited(t->w+j)||
       NI_IS(t->w+j,"most","many","few","several","usually","often","sometimes",
             "almost","never","possibly","except"))return false;
    return true;
}
/* Full role agreement against the containing observed clause. No omitted
 * words can become hidden restrictions on a class or individual. */
static bool hl_literal_roles(const HmFrame *f,const NiText *raw,const NiText *a,const NiText *b){
    if(a->bad||b->bad||!a->n||!b->n||raw->n!=a->n+b->n+1+(f->negative?1u:0u)||
       !hl_words_equal(raw,0,a)||!ni_be(raw->w+a->n)||ni_tense(raw->w+a->n)!=hl_tense(f->tense))return false;
    size_t at=a->n+1;
    if(f->negative&&!ni_eq(raw->w+at++,"not"))return false;
    return hl_words_equal(raw,at,b);
}
static NlFact hl_fact(const HmFrame *f){
    NlFact empty={0};NiSpan proof=ni_str(f->source);NiText raw=ni_tokens(proof);
    if(!hl_clean_source(&raw,proof))return empty;
    NiText a=ni_tokens(ni_str(f->role[HM_SUBJECT])),b=ni_tokens(ni_str(f->role[HM_OBJECT]));
    /* The old quantifier parser is used only to resolve the exact
       observed clause and to verify both role spans. */
    if(!hm_same(f->predicate,"be")){
        if(!f->negative&&a.n==1&&ni_eq(a.w,"no")&&b.n>=2&&ni_be(b.w)){
            NlFact parsed=nl_parse(&raw,proof,hl_tense(f->tense));
            NiSpan target=ni_range(&b,1,b.n);
            if(parsed.valid&&parsed.universal&&parsed.negative&&parsed.kind==1&&
               ni_noun_same(parsed.a,ni_str(f->predicate))&&ni_same(target,parsed.b))return parsed;
        }
        return empty;
    }
    if(!hl_literal_roles(f,&raw,&a,&b))return empty;
    NlFact parsed=nl_parse(&raw,proof,hl_tense(f->tense));
    if(parsed.valid)return parsed;
    /* Old grammar intentionally omitted existential complement. Now
       retain a positive membership in A and explicit negative in B,
       rather than replacing 'some A are not B' by universal disjointness. */
    if(f->negative&&a.n>1&&NI_IS(a.w,"some","certain")){
        NiSpan left=ni_range(&a,1,a.n),right=ni_str(f->role[HM_OBJECT]);
        if(nl_class(left)&&nl_class(right))
            return(NlFact){left,right,proof,2,true,true,true,hl_tense(f->tense)};
    }
    return empty;
}
static void hl_add(HlGraph *g,NlFact f,const char *source){
    if(!f.valid||g->limited)return;
    HlProof p=hl_proof(g,source);if(hl_empty(p))return;
    size_t b=hl_cls(g,f.b);if(b==SIZE_MAX)return;
    if(!f.universal){
        size_t a=hl_ent(g,f.a);if(a!=SIZE_MAX)hl_record(f.negative?g->ent[a].no+b:g->ent[a].yes+b,p);
        return;
    }
    size_t a=hl_cls(g,f.a);if(a==SIZE_MAX)return;
    if(f.kind==2){
        for(size_t j=0;j<g->wn;j++)if(g->witnesses[j].a==a&&g->witnesses[j].b==b&&
            g->witnesses[j].negative==f.negative)return;
        if(g->wn==NL_X){g->limited=true;return;}
        g->witnesses[g->wn++]=(HlWitness){a,b,f.negative,p};return;
    }
    if(f.negative){
        hl_record(&g->dis[a][b],p);hl_record(&g->dis[b][a],p);
    }else hl_record(&g->inc[a][b],p);
}
/* Finite closure requires an explicitly exact cardinality plus an
 * exhaustive, distinct list. Open enumerations are not closed sets. */
static bool hl_member(const HlFinite *f,size_t e){
    for(size_t j=0;j<f->n;j++)if(f->member[j]==e)return true;
    return false;
}
static void hl_finite(HlGraph *g,const HmFrame *f){
    if(!hm_same(f->predicate,"be")||!hm_same(f->role[HM_SUBJECT],"there")||f->negative)return;
    NiSpan proof=ni_str(f->source);NiText raw=ni_tokens(proof),a=ni_tokens(ni_str(f->role[HM_SUBJECT])),
        list=ni_tokens(ni_str(f->role[HM_OBJECT]));
    if(!hl_clean_source(&raw,proof)||!hl_literal_roles(f,&raw,&a,&list))return;
    long double num=0;size_t next=0;
    size_t start=list.n&&ni_eq(list.w,"exactly")?1u:0u;
    if(!ni_read_number(&list,start,list.n,&num,&next)||num<1||num>NL_E||floorl(num)!=num)return;
    size_t sep=next+1;
    while(sep<list.n&&!ni_gap(list.w+sep-1,list.w+sep,','))sep++;
    if(sep==list.n)return;
    NiSpan cls=ni_range(&list,next,sep);if(!nl_class(cls))return;
    NiSpan members[NL_E];size_t n=0,a0=sep;
    for(size_t j=sep;j<=list.n;j++){
        bool end=j==list.n,conj=!end&&ni_eq(list.w+j,"and");
        bool cut=end||conj||(j>a0&&ni_gap(list.w+j-1,list.w+j,','));
        if(!cut)continue;
        if(j==a0){
            if(conj){a0=j+1;continue;}
            return;
        }
        NiSpan m=ni_range(&list,a0,j);
        if(!nl_entity(m)||n==NL_E)return;
        for(size_t z=0;z<n;z++)if(ni_same(m,members[z]))return;
        members[n++]=m;
        a0=conj?j+1:j;
    }
    if((long double)n!=num)return;
    size_t c=hl_cls(g,cls);if(c==SIZE_MAX)return;
    HlFinite candidate={0};candidate.cls=c;candidate.n=n;candidate.proof=hl_proof(g,f->source);
    if(hl_empty(candidate.proof))return;
    for(size_t j=0;j<n;j++){
        size_t e=hl_ent(g,members[j]);if(e==SIZE_MAX)return;
        candidate.member[j]=e;hl_record(&g->ent[e].yes[c],candidate.proof);
    }
    for(size_t j=0;j<g->fn;j++){
        HlFinite *old=g->finite+j;if(old->cls!=c)continue;
        bool same=old->n==n;
        for(size_t z=0;z<n&&same;z++)if(!hl_member(old,candidate.member[z]))same=false;
        if(!same)old->conflict=true;
        return;
    }
    if(g->fn==HL_FINITE){g->limited=true;return;}
    g->finite[g->fn++]=candidate;
}
static void hl_close(HlGraph *g){
    for(size_t m=0;m<g->cn;m++)for(size_t a=0;a<g->cn;a++)for(size_t b=0;b<g->cn;b++){
        if(!hl_empty(g->inc[a][m])&&!hl_empty(g->inc[m][b]))
            hl_record(&g->inc[a][b],hl_union(g->inc[a][m],g->inc[m][b]));
    }
    /* Propagate explicit disjointness down both closed inclusion axes.
       Reflexivity is used only to identify an existing class coordinate. */
    for(size_t a=0;a<g->cn;a++)for(size_t b=0;b<g->cn;b++)
        for(size_t x=0;x<g->cn;x++){
            if(a!=x&&hl_empty(g->inc[a][x]))continue;
            for(size_t y=0;y<g->cn;y++){
                if((b!=y&&hl_empty(g->inc[b][y]))||hl_empty(g->dis[x][y]))continue;
                HlProof p=hl_union(g->dis[x][y],hl_union(g->inc[a][x],g->inc[b][y]));
                hl_record(&g->dis[a][b],p);
            }
        }
    for(size_t j=0;j<g->en;j++){
        HlEntity *e=g->ent+j;
        for(size_t a=0;a<g->cn;a++)if(!hl_empty(e->yes[a]))for(size_t b=0;b<g->cn;b++){
            if(!hl_empty(g->inc[a][b]))hl_record(e->yes+b,hl_union(e->yes[a],g->inc[a][b]));
            if(!hl_empty(g->dis[a][b]))hl_record(e->no+b,hl_union(e->yes[a],g->dis[a][b]));
        }
        for(size_t b=0;b<g->cn;b++)if(!hl_empty(e->no[b]))for(size_t a=0;a<g->cn;a++)
            if(!hl_empty(g->inc[a][b]))hl_record(e->no+a,hl_union(e->no[b],g->inc[a][b]));
    }
    for(size_t j=0;j<g->fn;j++){
        HlFinite *f=g->finite+j;
        for(size_t e=0;e<g->en;e++){
            if(!hl_empty(g->ent[e].yes[f->cls])&&!hl_member(f,e))f->conflict=true;
            if(hl_member(f,e)&&!hl_empty(g->ent[e].no[f->cls]))f->conflict=true;
        }
        /* A separate existential proof in the closed class may denote
           a listed individual or another one. It does not prove that a
           named list omitted that anonymous witness. */
    }
}
static HlProof hl_witness_yes(const HlGraph *g,const HlWitness *w,size_t c){
    if(w->a==c||(!w->negative&&w->b==c))return w->proof;
    HlProof x=g->inc[w->a][c];if(!hl_empty(x))return hl_union(w->proof,x);
    if(!w->negative){x=g->inc[w->b][c];if(!hl_empty(x))return hl_union(w->proof,x);}
    return(HlProof){0};
}
static HlProof hl_witness_no(const HlGraph *g,const HlWitness *w,size_t c){
    if(w->negative){
        if(w->b==c)return w->proof;
        HlProof x=g->inc[c][w->b];if(!hl_empty(x))return hl_union(w->proof,x);
    }
    HlProof x=g->dis[w->a][c];if(!hl_empty(x))return hl_union(w->proof,x);
    if(!w->negative){x=g->dis[w->b][c];if(!hl_empty(x))return hl_union(w->proof,x);}
    return(HlProof){0};
}
static void hl_overlap(const HlGraph *g,size_t a,size_t b,HlProof *some,HlProof *counter,bool *conflict){
    for(size_t j=0;j<g->en;j++){
        const HlEntity *e=g->ent+j;
        if(hl_empty(e->yes[a]))continue;
        if(!hl_empty(e->no[a])||(!hl_empty(e->yes[b])&&!hl_empty(e->no[b]))){
            *conflict=true;continue;
        }
        if(!hl_empty(e->yes[b])&&hl_empty(e->no[b]))
            hl_record(some,hl_union(e->yes[a],e->yes[b]));
        if(!hl_empty(e->no[b])&&hl_empty(e->yes[b]))
            hl_record(counter,hl_union(e->yes[a],e->no[b]));
    }
    for(size_t j=0;j<g->wn;j++){
        const HlWitness *w=g->witnesses+j;
        HlProof pa=hl_witness_yes(g,w,a),na=hl_witness_no(g,w,a),
            pb=hl_witness_yes(g,w,b),nb=hl_witness_no(g,w,b);
        if(hl_empty(pa))continue;
        if(!hl_empty(na)||(!hl_empty(pb)&&!hl_empty(nb))){*conflict=true;continue;}
        if(!hl_empty(pb)&&hl_empty(nb))hl_record(some,hl_union(pa,pb));
        if(!hl_empty(nb)&&hl_empty(pb))hl_record(counter,hl_union(pa,nb));
    }
}
static void hl_closed_all(const HlGraph *g,size_t a,size_t b,HlProof *all,HlProof *none){
    for(size_t j=0;j<g->fn;j++){
        const HlFinite *f=g->finite+j;if(f->cls!=a||f->conflict)continue;
        bool yes=true,no=true;HlProof yp=f->proof,np=f->proof;
        for(size_t z=0;z<f->n;z++){
            const HlEntity *e=g->ent+f->member[z];
            if(hl_empty(e->yes[b])||!hl_empty(e->no[b]))yes=false;
            else yp=hl_union(yp,e->yes[b]);
            if(hl_empty(e->no[b])||!hl_empty(e->yes[b]))no=false;
            else np=hl_union(np,e->no[b]);
        }
        if(yes)hl_record(all,yp);
        if(no)hl_record(none,np);
    }
}
static bool hl_emit(const HmGraph *source,const HlGraph *g,HlProof p,bool yes,Evidence *out,bool *polar){
    if(hl_empty(p))return true;
    ChatBuf proof={0};bool ok=true;
    for(size_t j=0;j<g->pn&&ok;j++)if(p.bits[j/64]&(UINT64_C(1)<<(j%64))){
        const char *s=g->proof[j];if(!hm_source_valid(source->body,s)){free(proof.s);return true;}
        if(!proof.s||!strstr(proof.s,s))ok=(!proof.n||cb_add(&proof,"\n"))&&cb_add(&proof,s);
    }
    size_t before=out->n;
    if(ok&&proof.s)ok=evidence_add(out,yes?"一致":"反証","提示資料（共通意味量化・有限集合）",
                                  proof.s,"hds-meaning-logic-v1");
    if(ok&&out->n>before)*polar=true;
    free(proof.s);return ok;
}
bool hm_logic_project(const Knowledge *k,const HmGraph *source,const char *original,Evidence *out,bool *polar){
    if(!k||!source||!source->body||!original||!out||!polar)return false;
    if(source->limited||!ni_safe_source(source->body,original))return true;
    NlQuery q={0};if(!nl_query(original,&q))return true;
    HlGraph *g=calloc(1,sizeof *g);if(!g)return false;
    for(size_t j=0;j<source->n&&!g->limited;j++){
        const HmFrame *f=source->v+j;
        if(!f->source||!hm_source_valid(source->body,f->source)||!hl_atomic(f,&q))continue;
        NlFact fact=hl_fact(f);hl_add(g,fact,f->source);
        if(!fact.valid)hl_finite(g,f);
    }
    bool ok=true;if(g->limited)goto done;
    hl_close(g);size_t b=hl_find_cls(g,q.b);if(b==SIZE_MAX)goto done;
    HlProof yes={0},no={0};
    if(q.mode==NL_MEMBER){
        size_t a=hl_find_ent(g,q.a);if(a!=SIZE_MAX){yes=g->ent[a].yes[b];no=g->ent[a].no[b];}
    }else{
        size_t a=hl_find_cls(g,q.a);if(a!=SIZE_MAX){
            HlProof all=g->inc[a][b],none=g->dis[a][b],some={0},counter={0};
            bool conflict=false;
            hl_overlap(g,a,b,&some,&counter,&conflict);
            if(conflict)goto done;
            hl_closed_all(g,a,b,&all,&none);
            if(q.mode==NL_ALL){yes=all;no=counter;}
            else if(q.mode==NL_SOME){yes=some;no=none;}
            else if(q.mode==NL_NONE){yes=none;no=some;}
            else{yes=counter;no=all;}
        }
    }
    if(q.negative){HlProof p=yes;yes=no;no=p;}
    if(hl_empty(yes)!=hl_empty(no))ok=hl_emit(source,g,hl_empty(yes)?no:yes,!hl_empty(yes),out,polar);
done:
    free(g);return ok;
}
