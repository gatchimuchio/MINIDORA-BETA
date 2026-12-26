/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_infer_private.h"

/* Document-local implication graph. Rule coordinates require explicit
 * direction and exact subject/predicate identity; no world knowledge,
 * converse inference, or denial of the antecedent is introduced. */
#define ND_NODE 96u
#define ND_RULE 128u
#define ND_PREMISES 4u
typedef struct{NiSpan actor,object;char verb[80];int tense;bool state;} NdProposition;
typedef struct{NdProposition p;bool neg;bool valid;} NdLiteral;
typedef struct{NdProposition p;NiSpan yes,no;bool rule_yes,rule_no;} NdNode;
typedef struct{size_t premise[ND_PREMISES],consequence,n;bool neg[ND_PREMISES],not_consequence;NiSpan source;} NdRule;
typedef struct{NdNode nodes[ND_NODE];NdRule rules[ND_RULE];size_t nn,nr;bool bad;} NdGraph;
static bool nd_same(const NdProposition*a,const NdProposition*b){
    return a->state==b->state&&a->tense==b->tense&&!strcmp(a->verb,b->verb)&&ni_same(a->actor,b->actor)&&
      (ni_empty(a->object)?ni_empty(b->object):ni_same(a->object,b->object));
}
static bool nd_actor(NiSpan s){
    NiText t=ni_tokens(s);if(!ni_nominal(s))return false;
    for(size_t j=0;j<t.n;j++)if(NI_IS(t.w+j,"then","only","always","sometimes","everyone","nobody","nothing","everything","anyone","somebody","everyone"))return false;
    return true;
}
static bool nd_object(NiSpan s){
    if(ni_empty(s))return true;
    NiText t=ni_tokens(s);
    if(t.bad||!t.n||t.n>12)return false;
    for(size_t j=0;j<t.n;j++)if(ni_pron(t.w+j)||ni_be(t.w+j)||ni_prohibited(t.w+j)||NI_IS(t.w+j,"unless","only","then","and","but","not","never","no","because","after","before","when","while","always","sometimes","usually","whatever","wherever","whenever","except","that","who","which"))return false;
    return true;
}
static bool nd_clause_clean(const NiText*t,size_t a,size_t z){
    if(a>=z||t->bad)return false;
    for(size_t j=a;j<z;j++)if(ni_prohibited(t->w+j)||NI_IS(t->w+j,"unless","only","then","or","but","because","when","while","sometimes","usually","probably","always","except","wanted","planned","hoped","intended","tried","supposed","might","may"))return false;
    return true;
}
static bool nd_verb(const Knowledge*k,const NiWord*w,unsigned forms,char out[80]){
    if(NI_IS(w,"have","has","had")){strcpy(out,"have");return true;}
    return ni_verb(k,w,forms,out);
}
static int nd_surface_tense(const Knowledge*k,const NiWord*w,char verb[80]){
    if(NI_IS(w,"has","have","had")){strcpy(verb,"have");return ni_eq(w,"had")?1:2;}
    char pa[80],pr[80];bool p=ni_verb(k,w,LX_PAST,pa),r=ni_verb(k,w,LX_THIRD|LX_BASE,pr);
    if(p==r)return 0;
    strcpy(verb,p?pa:pr);return p?1:2;
}
static NdLiteral nd_declarative(const Knowledge*k,const NiText*t,size_t a,size_t z){
    NdLiteral l={0};if(!nd_clause_clean(t,a,z)||z-a<2)return l;
    const NiWord*w=t->w;
    for(size_t j=a+1;j<z;j++){
        NiSpan actor=ni_range(t,a,j);
        if(!nd_actor(actor))continue;
        if(ni_be(w+j)){
            size_t b=j+1;bool neg=b<z&&ni_eq(w+b,"not");if(neg)b++;
            NiSpan object=ni_range(t,b,z);if(ni_empty(object)||!nd_object(object))continue;
            return(NdLiteral){{actor,object,"be",ni_tense(w+j),true},neg,true};
        }
        if(NI_IS(w+j,"did","do","does")){
            size_t v=j+1;bool neg=v<z&&ni_eq(w+v,"not");if(neg)v++;
            char verb[80];NiSpan object=ni_range(t,v+1,z);
            if(v>=z||!nd_verb(k,w+v,LX_BASE,verb)||!nd_object(object))continue;
            NdLiteral r={{actor,object,"",ni_tense(w+j),false},neg,true};strcpy(r.p.verb,verb);return r;
        }
        char verb[80];NiSpan object=ni_range(t,j+1,z);
        int tense=nd_surface_tense(k,w+j,verb);
        if(!tense||!nd_object(object))continue;
        NdLiteral r={{actor,object,"",tense,false},false,true};strcpy(r.p.verb,verb);return r;
    }
    return l;
}
static NdLiteral nd_question(const Knowledge*k,const char*q){
    NiText t=ni_tokens(ni_str(q));const NiWord*w=t.w;NdLiteral l={0};
    if(t.n<3||t.bad||!NI_IS(w,"is","are","am","was","were","did","do","does"))return l;
    if(!nd_clause_clean(&t,1,t.n))return l;
    if(ni_be(w)){
        for(size_t v=2;v<t.n;v++){
            NiSpan actor=ni_range(&t,1,v);size_t b=v;bool neg=ni_eq(w+b,"not");if(neg)b++;
            NiSpan object=ni_range(&t,b,t.n);
            if(!nd_actor(actor)||ni_empty(object)||!nd_object(object))continue;
            /* Known one-token names and a definite noun phrase are accepted;
             * ambiguity among different boundaries is resolved only by
             * matching a graph coordinate during querying. */
            if(v!=2&&!ni_det(w+1)&&!neg)continue;
            return(NdLiteral){{actor,object,"be",ni_tense(w),true},neg,true};
        }
    }else{
        for(size_t v=2;v<t.n;v++){
            NiSpan actor=ni_range(&t,1,v);size_t b=v;bool neg=ni_eq(w+b,"not");if(neg)b++;
            char verb[80];NiSpan object=ni_range(&t,b+1,t.n);
            if(!nd_actor(actor)||b>=t.n||!nd_verb(k,w+b,LX_BASE,verb)||!nd_object(object))continue;
            NdLiteral r={{actor,object,"",ni_tense(w),false},neg,true};strcpy(r.p.verb,verb);return r;
        }
    }
    return l;
}
static size_t nd_node(NdGraph*g,NdProposition p){
    for(size_t j=0;j<g->nn;j++)if(nd_same(&g->nodes[j].p,&p))return j;
    if(g->nn==ND_NODE){g->bad=true;return SIZE_MAX;}
    size_t j=g->nn++;g->nodes[j].p=p;return j;
}
static void nd_fact(NdGraph*g,NdLiteral l,NiSpan proof){
    if(!l.valid||g->bad)return;
    size_t j=nd_node(g,l.p);if(j==SIZE_MAX)return;
    NiSpan*slot=l.neg?&g->nodes[j].no:&g->nodes[j].yes;
    if(ni_empty(*slot))*slot=proof;
}
static void nd_rule_add(NdGraph*g,const NdLiteral*prem,size_t n,NdLiteral c,NiSpan proof){
    if(!n||n>ND_PREMISES||!c.valid||g->bad)return;
    if(g->nr==ND_RULE){g->bad=true;return;}
    NdRule r={0};r.n=n;r.source=proof;r.not_consequence=c.neg;
    r.consequence=nd_node(g,c.p);if(r.consequence==SIZE_MAX)return;
    for(size_t j=0;j<n;j++){
        if(!prem[j].valid||prem[j].p.tense!=c.p.tense)return;
        r.premise[j]=nd_node(g,prem[j].p);r.neg[j]=prem[j].neg;
        if(r.premise[j]==SIZE_MAX)return;
    }
    g->rules[g->nr++]=r;
}
static size_t nd_premises(const Knowledge*k,const NiText*t,size_t a,size_t z,NdLiteral out[ND_PREMISES]){
    size_t n=0,p=a;
    for(size_t j=a;j<=z;j++)if(j==z||ni_eq(t->w+j,"and")){
        if(n==ND_PREMISES||p>=j)return 0;
        out[n]=nd_declarative(k,t,p,j);if(!out[n].valid)return 0;
        n++;p=j+1;
    }
    return n;
}
static bool nd_if_boundary(const NiText*t,size_t j){
    return j>0&&j<t->n&&(ni_eq(t->w+j,"then")||ni_gap(t->w+j-1,t->w+j,','));
}
static void nd_parse_sentence(const Knowledge*k,NdGraph*g,NiSpan proof){
    NiText t=ni_tokens(proof);const NiWord*w=t.w;
    if(t.n<2||t.bad||ni_quoted(proof))return;
    if(ni_eq(w,"if")){
        for(size_t j=3;j<t.n-1;j++)if(nd_if_boundary(&t,j)){
            size_t c=j+ni_eq(w+j,"then");
            NdLiteral prem[ND_PREMISES]={0},con=nd_declarative(k,&t,c,t.n);
            size_t n=nd_premises(k,&t,1,j,prem);
            if(n&&con.valid){nd_rule_add(g,prem,n,con,proof);return;}
        }
        return;
    }
    for(size_t j=2;j+2<t.n;j++)if(ni_eq(w+j,"if")){
        bool only=ni_eq(w+j-1,"only");
        bool iff=j+3<t.n&&NI_IS(w+j+1,"and")&&ni_eq(w+j+2,"only")&&ni_eq(w+j+3,"if");
        if(j+1<t.n&&ni_eq(w+j+1,"and")&&!iff)return;
        size_t z=only?j-1:j,p=j+(iff?4:1);
        NdLiteral con=nd_declarative(k,&t,0,z),prem[ND_PREMISES]={0};
        size_t n=nd_premises(k,&t,p,t.n,prem);
        if(!con.valid||!n)return;
        if(!only)nd_rule_add(g,prem,n,con,proof);
        if((only||iff)&&n==1)nd_rule_add(g,&con,1,prem[0],proof);
        return;
    }
    /* Only complete independent declarative observations. */
    nd_fact(g,nd_declarative(k,&t,0,t.n),proof);
}
static bool nd_conflict(const NdGraph*g){
    for(size_t j=0;j<g->nn;j++)if(!ni_empty(g->nodes[j].yes)&&!ni_empty(g->nodes[j].no))return true;
    return false;
}
static bool nd_close(NdGraph*g){
    if(nd_conflict(g))return false;
    for(size_t round=0;round<ND_NODE*2;round++){
        bool changed=false;
        for(size_t j=0;j<g->nr;j++){
            NdRule*r=g->rules+j;NiSpan proof=r->source;bool valid=true;
            for(size_t p=0;p<r->n;p++){
                NdNode*n=g->nodes+r->premise[p];NiSpan fact=r->neg[p]?n->no:n->yes;
                if(ni_empty(fact)){valid=false;break;}
                proof=ni_union(proof,fact);
            }
            if(!valid)continue;
            NdNode*n=g->nodes+r->consequence;
            NiSpan*slot=r->not_consequence?&n->no:&n->yes;
            bool*derived=r->not_consequence?&n->rule_no:&n->rule_yes;
            if(ni_empty(*slot)){*slot=proof;*derived=true;changed=true;}
        }
        if(nd_conflict(g))return false;
        if(!changed)return true;
    }
    return false;
}
bool reading_next_infer_conditional(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;*polar=false;
    if(!ni_safe_source(body,q))return true;
    NdLiteral query=nd_question(k,q);if(!query.valid)return true;
    NdGraph*g=calloc(1,sizeof*g);if(!g)return false;
    const char*p=body;NiSpan s;
    while(ni_next(&p,&s)){
        nd_parse_sentence(k,g,s);
        if(g->bad){free(g);return true;}
    }
    if(!g->nr||!nd_close(g)){free(g);return true;}
    bool ok=true;
    for(size_t j=0;j<g->nn;j++)if(nd_same(&g->nodes[j].p,&query.p)){
        NdNode*n=g->nodes+j;
        if(n->rule_yes&&ni_empty(n->no))ok=ni_polar(out,query.neg?-1:1,n->yes,"提示資料（明示条件と成立前件）","reading-next-conditional-v1",polar);
        else if(n->rule_no&&ni_empty(n->yes))ok=ni_polar(out,query.neg?1:-1,n->no,"提示資料（明示条件と成立前件）","reading-next-conditional-v1",polar);
        break;
    }
    free(g);return ok;
}
