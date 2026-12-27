/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_infer_private.h"
#include "chat_hds_meaning.h"

/* Document-local implication graph. Rule coordinates require explicit
 * direction and exact subject/predicate identity; no world knowledge,
 * converse inference, or denial of the antecedent is introduced. */
#define ND_NODE 96u
#define ND_RULE 128u
#define ND_PREMISES 4u
typedef struct{NiSpan actor,object;char verb[80];int tense;bool state;} NdProposition;
typedef struct{NdProposition p;bool neg;bool valid;} NdLiteral;
typedef struct{NdProposition p;NiSpan yes,no;bool rule_yes,rule_no;size_t generator[2];} NdNode;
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
            if(ni_empty(*slot)){*slot=proof;*derived=true;n->generator[r->not_consequence?1:0]=j;changed=true;}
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


/* HDS observation adapter. A conditional is a relation between signed
 * propositions, never a standalone assertion of its consequent. The source
 * and action identify one direction of one rule. The complement records its
 * premise cardinality and multiple_roles the ordinal (0 for consequent).
 * Exact structural completion is required even when the graph is truncated.
 * The original parser is reused for each observed clause, not for requests. */
static char* nd_owned(NiSpan s){return ni_empty(s)?NULL:chat_slice(s.a,(size_t)(s.z-s.a));}
static bool nd_observe_literal(HmGraph*g,const NdProposition*p,bool neg,NiSpan proof,
                               const char*part,const char*rule,size_t n,size_t ordinal){
    HmFrame f={0};f.relation=HM_CONDITIONAL;
    f.scope=rule?HM_CONDITION:HM_ASSERT;
    f.tense=p->tense==1?HM_PAST:HM_PRESENT;f.negative=neg;
    f.complement=(unsigned)n;f.multiple_roles=(unsigned)ordinal;
    f.predicate=chat_dup(p->verb);f.role[HM_SUBJECT]=nd_owned(p->actor);
    f.role[HM_OBJECT]=nd_owned(p->object);f.source=nd_owned(proof);f.qualifier=chat_dup(part);
    f.action=rule?chat_dup(rule):NULL;
    bool ok=f.predicate&&f.role[HM_SUBJECT]&&f.source&&f.qualifier&&
        (ni_empty(p->object)||f.role[HM_OBJECT])&&(!rule||f.action)&&hm_graph_add(g,&f);
    hm_frame_free(&f);return ok;
}
bool hm_observe_conditions(const Knowledge*k,const char*body,HmGraph*g){
    if(!k||!body||!g)return false;
    if(strlen(body)>CHAT_DOCUMENT_MAX)return true;
    NdGraph*parsed=calloc(1,sizeof*parsed);if(!parsed)return false;
    const char*cursor=body;NiSpan s;bool ok=true,has_rule=false;
    /* Keep facts only when there is an observed rule. This avoids
     * duplicating independent proof material in non-conditional documents. */
    while(ok&&ni_next(&cursor,&s)){
        memset(parsed,0,sizeof*parsed);
        nd_parse_sentence(k,parsed,s);
        if(parsed->bad)continue;
        for(size_t j=0;j<parsed->nr&&ok;j++){
            NdRule*r=parsed->rules+j;char rule[48];snprintf(rule,sizeof rule,"if-direction-%zu",j);
            has_rule=true;
            ok=nd_observe_literal(g,&parsed->nodes[r->consequence].p,
                r->not_consequence,r->source,"consequent",rule,r->n,0);
            for(size_t a=0;a<r->n&&ok;a++)
                ok=nd_observe_literal(g,&parsed->nodes[r->premise[a]].p,
                      r->neg[a],r->source,"antecedent",rule,r->n,a+1);
        }
    }
    cursor=body;
    while(ok&&has_rule&&ni_next(&cursor,&s)){
        memset(parsed,0,sizeof*parsed);
        nd_parse_sentence(k,parsed,s);
        if(parsed->bad||parsed->nr)continue;
        for(size_t j=0;j<parsed->nn&&ok;j++){
            NdNode*n=parsed->nodes+j;
            if(!ni_empty(n->yes))ok=nd_observe_literal(g,&n->p,false,n->yes,"fact",NULL,0,0);
            if(ok&&!ni_empty(n->no))ok=nd_observe_literal(g,&n->p,true,n->no,"fact",NULL,0,0);
        }
    }
    free(parsed);return ok;
}
static NiSpan nd_graph_proof(const HmGraph*g,const HmFrame*f){
    if(!g->body||!f->source||!*f->source)return(NiSpan){0};
    const char*p=strstr(g->body,f->source);
    return p?(NiSpan){p,p+strlen(f->source)}:(NiSpan){0};
}
static NdLiteral nd_graph_literal(const HmFrame*f){
    NdLiteral l={0};
    if(!f||f->relation!=HM_CONDITIONAL||!f->predicate||strlen(f->predicate)>=sizeof l.p.verb||
       f->japanese||f->speech||f->modal||f->aspect||f->derived||
       (f->tense!=HM_PRESENT&&f->tense!=HM_PAST))return l;
    l.p.actor=ni_str(f->role[HM_SUBJECT]);l.p.object=ni_str(f->role[HM_OBJECT]);
    if(!nd_actor(l.p.actor)||!nd_object(l.p.object))return l;
    strcpy(l.p.verb,f->predicate);l.p.state=!strcmp(l.p.verb,"be");
    l.p.tense=f->tense==HM_PAST?1:2;l.neg=f->negative;l.valid=true;return l;
}
static bool nd_matching_rule(const HmFrame*a,const HmFrame*b){
    return b->relation==HM_CONDITIONAL&&b->scope==HM_CONDITION&&a->action&&b->action&&
      !strcmp(a->action,b->action)&&a->source&&b->source&&!strcmp(a->source,b->source);
}
typedef struct {NiSpan v[ND_RULE+ND_NODE*2];size_t n;} NdSupports;
static bool nd_support_add(NdSupports*p,NiSpan s){
    if(ni_empty(s))return false;
    for(size_t j=0;j<p->n;j++)if(p->v[j].a==s.a&&p->v[j].z==s.z)return true;
    if(p->n==sizeof p->v/sizeof*p->v)return false;
    p->v[p->n++]=s;return true;
}
/* Derivation indices come from forward closure. Expanding their supports
 * gives precisely the input rule and established premises, rather than
 * an unstructured slice including unrelated intervening statements. */
static bool nd_supports(const NdGraph*g,size_t j,bool neg,NdSupports*p,unsigned char visited[ND_NODE][2],size_t depth){
    if(j>=g->nn||depth>ND_NODE*2)return false;
    size_t side=neg?1:0;const NdNode*n=g->nodes+j;
    if(visited[j][side]==2)return true;
    if(visited[j][side])return false;
    visited[j][side]=1;
    bool ok;
    if(!(neg?n->rule_no:n->rule_yes))ok=nd_support_add(p,neg?n->no:n->yes);
    else{
        size_t k=n->generator[side];if(k>=g->nr)return false;
        const NdRule*r=g->rules+k;
        if(r->consequence!=j||r->not_consequence!=neg)return false;
        ok=nd_support_add(p,r->source);
        for(size_t i=0;i<r->n&&ok;i++)ok=nd_supports(g,r->premise[i],r->neg[i],p,visited,depth+1);
    }
    if(ok)visited[j][side]=2;
    return ok;
}
bool hm_conditional_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    if(!k||!g||!q||!out||!polar)return false;
    if(out->n||!ni_safe_source(g->body,q))return true;
    *polar=false;
    if(g->limited)return true;
    NdLiteral query=nd_question(k,q);if(!query.valid)return true;
    NdGraph*graph=calloc(1,sizeof*graph);if(!graph)return false;
    bool ok=true;
    /* Reconstruct directed rule coordinates from shared graph frames.
     * Source text is looked up only for provenance, not reparsed. */
    for(size_t j=0;j<g->n&&!graph->bad;j++){
        const HmFrame*f=g->v+j;NdLiteral c;
        if(f->relation!=HM_CONDITIONAL||f->scope!=HM_CONDITION||
           !f->qualifier||strcmp(f->qualifier,"consequent")||!f->action||
           !f->complement||f->complement>ND_PREMISES||f->multiple_roles||
           !(c=nd_graph_literal(f)).valid)continue;
        NdLiteral p[ND_PREMISES]={0};bool complete=true;
        for(size_t a=0;a<g->n&&complete;a++){
            const HmFrame*x=g->v+a;
            if(!nd_matching_rule(f,x)||a==j)continue;
            if(!x->qualifier||strcmp(x->qualifier,"antecedent")||
               x->complement!=f->complement||!x->multiple_roles||x->multiple_roles>f->complement){complete=false;break;}
            size_t i=x->multiple_roles-1;
            if(p[i].valid||!(p[i]=nd_graph_literal(x)).valid)complete=false;
        }
        for(size_t a=0;a<f->complement;a++)if(!p[a].valid)complete=false;
        NiSpan proof=nd_graph_proof(g,f);
        if(complete&&!ni_empty(proof))nd_rule_add(graph,p,f->complement,c,proof);
    }
    if(!graph->nr||graph->bad){free(graph);return true;}
    for(size_t j=0;j<g->n&&!graph->bad;j++){
        const HmFrame*f=g->v+j;
        if(f->scope!=HM_ASSERT||!f->qualifier||strcmp(f->qualifier,"fact")||
          f->action||f->complement||f->multiple_roles)continue;
        NdLiteral l=nd_graph_literal(f);NiSpan proof=nd_graph_proof(g,f);
        if(l.valid&&!ni_empty(proof))nd_fact(graph,l,proof);
    }
    if(graph->bad||!nd_close(graph)){free(graph);return true;}
    for(size_t j=0;j<graph->nn;j++)if(nd_same(&graph->nodes[j].p,&query.p)){
        const NdNode*n=graph->nodes+j;bool neg=n->rule_no;
        if(!(n->rule_yes&&ni_empty(n->no))&&!(n->rule_no&&ni_empty(n->yes)))break;
        NdSupports p={0};unsigned char visited[ND_NODE][2]={{0}};
        if(!nd_supports(graph,j,neg,&p,visited,0))break;
        ChatBuf proof={0};
        for(size_t a=0;a<p.n&&ok;a++){
            char*s=nd_owned(p.v[a]);
            ok=s&&(a==0||cb_add(&proof,"\n"))&&cb_add(&proof,s);free(s);
        }
        if(ok&&proof.s&&hm_source_valid(g->body,proof.s)){
            ok=evidence_add(out,query.neg==neg?"一致":"反証",
                "提示資料（条件関係・成立前件・根拠継承）",proof.s,"hds-conditional-v1");
            if(ok&&out->n)*polar=true;
        }
        free(proof.s);break;
    }
    free(graph);return ok;
}
