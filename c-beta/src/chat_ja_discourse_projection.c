/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_discourse_private.h"

typedef struct{const char*mark;JdRelation kind;bool from_left;bool prefix;} Request;
static const Request requests[]={
    {"なぜ",JD_CAUSE,false,true},{"何故",JD_CAUSE,false,true},{"どうして",JD_CAUSE,false,true},{"何が原因で",JD_CAUSE,false,true},
    {"何のために",JD_PURPOSE,true,true},{"何を目的として",JD_PURPOSE,true,true},
    {"理由は何です",JD_CAUSE,false,false},{"理由は何",JD_CAUSE,false,false},
    {"の理由は何です",JD_CAUSE,false,false},{"の理由は何",JD_CAUSE,false,false},
    {"のはなぜです",JD_CAUSE,false,false},{"のはなぜ",JD_CAUSE,false,false},
    {"原因は何です",JD_CAUSE,false,false},{"原因は何",JD_CAUSE,false,false},
    {"目的は何です",JD_PURPOSE,true,false},{"目的は何",JD_PURPOSE,true,false},
    {"の目的は何です",JD_PURPOSE,true,false},{"の目的は何",JD_PURPOSE,true,false},
    {"のは何のためです",JD_PURPOSE,true,false},{"のは何のため",JD_PURPOSE,true,false},
    {"後に何が起きた",JD_BEFORE,true,false},{"後、何が起きた",JD_BEFORE,true,false},
    {"後に何が起きました",JD_BEFORE,true,false},{"後はどうなった",JD_BEFORE,true,false},
    {"後に何をした",JD_BEFORE,true,false},{"後に何をしました",JD_BEFORE,true,false},{"後、何をした",JD_BEFORE,true,false},
    {"後に何があった",JD_BEFORE,true,false},{"後の出来事は何です",JD_BEFORE,true,false},{"後の出来事は何",JD_BEFORE,true,false},
    {"前に何が起きた",JD_BEFORE,false,false},{"前、何が起きた",JD_BEFORE,false,false},{"前に何が起きました",JD_BEFORE,false,false},
    {"前に何をした",JD_BEFORE,false,false},{"前に何をしました",JD_BEFORE,false,false},{"前、何をした",JD_BEFORE,false,false},
    {"前の出来事は何です",JD_BEFORE,false,false},{"前の出来事は何",JD_BEFORE,false,false},
    {"結果は何です",JD_CAUSE,true,false},{"結果は何",JD_CAUSE,true,false},
    {"結果、何が起きた",JD_CAUSE,true,false},{"結果、何が起きました",JD_CAUSE,true,false},
    {"結果として何が起きた",JD_CAUSE,true,false}
};
static JaReadSpan strip_q(JaReadSpan q){
    q=jr_trim(q);
    if(!jr_cut_tail(&q,"？"))jr_cut_tail(&q,"?");
    if(jr_cut_tail(&q,"か")){
        if(!jr_cut_tail(&q,"のです"))jr_cut_tail(&q,"んです");
    }
    jr_cut_tail(&q,"。");return q;
}
static JaReadSpan event_value(const JdAtom*a){return jr_cspan(a->storage);}
static bool edge_proof(const JdGraph*g,const JdEdge*e,JdProof*p){
    const JdAtom*a=g->atoms+e->left,*b=g->atoms+e->right;
    return jd_proof_merge(p,&a->proof)&&jd_proof_add(p,e->source)&&jd_proof_merge(p,&b->proof);
}
static bool usable_edge(const JdGraph*g,const JdEdge*e){
    const JdAtom*a=g->atoms+e->left,*b=g->atoms+e->right;
    if(e->type==JD_PURPOSE)return (a->direct||a->derived)&&!a->conflict;
    return !a->conflict&&!b->conflict;
}
static bool explicit_query_frame(const Knowledge*k,JaReadSpan s,JdAtom*a){
    s=jd_trim_clause(s);
    if(jd_atom_parse(k,s,(JaReadSpan){0},NULL,a))return true;
    if(jr_cut_tail(&s,"の"))return jd_atom_parse(k,s,(JaReadSpan){0},NULL,a);
    return false;
}
/* 時間関係のみを合成する。因果の推移や条件の逆方向を
   暗黙に推論しない。明示グラフの経路に根拠を積む。 */
static bool before_path(const JdGraph*g,size_t from,size_t to,JdProof*proof){
    if(from==to)return false;
    size_t queue[JD_ATOM_MAX],parent[JD_ATOM_MAX];
    bool seen[JD_ATOM_MAX]={0};for(size_t j=0;j<g->n;j++)parent[j]=JD_NONE;
    size_t head=0,tail=0;queue[tail++]=from;seen[from]=true;
    while(head<tail&&!seen[to]){
        size_t at=queue[head++];
        for(size_t j=0;j<g->e;j++){
            const JdEdge*e=g->edges+j;
            if(e->type!=JD_BEFORE||e->left!=at||seen[e->right]||!usable_edge(g,e))continue;
            parent[e->right]=j;seen[e->right]=true;queue[tail++]=e->right;
        }
    }
    if(!seen[to])return false;
    size_t path[JD_ATOM_MAX],n=0,at=to;
    while(at!=from&&n<JD_ATOM_MAX){
        size_t j=parent[at];if(j==JD_NONE)return false;
        path[n++]=j;at=g->edges[j].left;
    }
    for(size_t j=n;j>0;j--)if(!edge_proof(g,g->edges+path[j-1],proof))return false;
    return at==from;
}
static bool polar_order(const JdGraph*g,JaReadSpan q,JdAnswer*a){
    bool after=false;
    if(jr_cut_tail(&q,"後です")||jr_cut_tail(&q,"後だ"))after=true;
    else if(!jr_cut_tail(&q,"前です")&&!jr_cut_tail(&q,"前だ"))return true;
    const char*split=jr_find(q,"のは");if(!split)return true;
    JaReadSpan lhs={q.s,(size_t)(split-q.s)},rhs={split+6,(size_t)(q.s+q.n-split-6)};
    JdAtom x={0},y={0};
    if(!explicit_query_frame(g->k,lhs,&x))return true;
    if(!explicit_query_frame(g->k,rhs,&y)){jd_atom_free(&x);return true;}
    a->recognized=true;
    /* 「XしたのはYする前」の連体節の非過去形はYの絶対時制
       ではない。出来事を時間関係で束縛する場合に限って未指定化。 */
    if(!after&&y.f.tense==EV_NONPAST)y.f.tense=EV_UNSPEC;
    const JaReadFrame*f=after?&y.f:&x.f,*t=after?&x.f:&y.f;
    for(size_t j=0;j<g->n;j++)if(jd_match(f,&g->atoms[j].f,true))for(size_t h=0;h<g->n;h++)if(jd_match(t,&g->atoms[h].f,true)){
        JdProof forward={0},reverse={0};
        bool yes=before_path(g,j,h,&forward),no=before_path(g,h,j,&reverse);
        if(yes&&no){a->contrary=true;a->have=false;}
        else if(yes)jd_answer_offer(a,jr_cspan("一致"),true,&forward);
        else if(no)jd_answer_offer(a,jr_cspan("反証"),true,&reverse);
    }
    jd_atom_free(&x);jd_atom_free(&y);return true;
}
bool jd_query_relation(const JdGraph*g,JaReadSpan question,JdAnswer*a){
    JaReadSpan raw=strip_q(question);
    if(!polar_order(g,raw,a)||a->recognized)return true;
    for(size_t i=0;i<sizeof requests/sizeof*requests;i++){
        const Request*r=requests+i;JaReadSpan ref=raw;
        bool match=r->prefix?jr_cut_head(&ref,r->mark):jr_cut_tail(&ref,r->mark);
        if(!match)continue;
        JdAtom anchor={0};
        if(!explicit_query_frame(g->k,ref,&anchor))continue;
        a->recognized=true;
        /* 「〜する前」は時間節の相対形。既に観測した過去事象
           を非過去という字面だけで除外しない。 */
        if(r->kind==JD_BEFORE&&!r->from_left&&anchor.f.tense==EV_NONPAST)anchor.f.tense=EV_UNSPEC;
        for(size_t j=0;j<g->e;j++){
            const JdEdge*e=g->edges+j;
            if(r->kind!=e->type)continue;
            size_t bound=r->from_left?e->left:e->right,target=r->from_left?e->right:e->left;
            if(!jd_match(&anchor.f,&g->atoms[bound].f,true))continue;
            if(!usable_edge(g,e)){a->contrary=true;a->have=false;break;}
            JdProof proof={0};
            if(edge_proof(g,e,&proof))jd_answer_offer(a,event_value(g->atoms+target),false,&proof);
        }
        jd_atom_free(&anchor);
        return true;
    }
    return true;
}
static JaReadSpan condition_text(const JdRule*r,const JdGraph*g){
    if(r->n==1)return event_value(g->atoms+r->antecedent[0]);
    /* 複数前提は一つずつに分離せず、原文の条件節全体を
       連続区間として提示する（条件の所有を保持）。 */
    const char*s=r->antecedent_text[0].s,*end=r->consequent_text.s;
    if(!s||!end||end<=s)return (JaReadSpan){0};
    return jd_trim_clause((JaReadSpan){s,(size_t)(end-s)});
}
bool jd_query_condition(const JdGraph*g,JaReadSpan question,JdAnswer*a){
    JaReadSpan raw=strip_q(question),ref=raw;
    const char*const suffix[]={"の条件は何です","の条件は何","条件は何です","条件は何","のための条件は何です","のための条件は何"};
    for(size_t j=0;j<sizeof suffix/sizeof*suffix;j++)if(jr_cut_tail(&ref,suffix[j])){
        JdAtom q={0};if(!explicit_query_frame(g->k,ref,&q))return true;
        a->recognized=true;
        for(size_t h=0;h<g->r;h++){
            const JdRule*r=g->rules+h;
            if(!jd_match(&q.f,&g->atoms[r->consequent].f,true))continue;
            JdProof proof={0};jd_proof_add(&proof,r->source);
            jd_answer_offer(a,condition_text(r,g),false,&proof);
        }
        jd_atom_free(&q);return true;
    }
    const char*const tails[]={"ならば何が起きる","ならば、何が起きる","なら何が起きる","なら、何が起きる","場合、何が起きる","場合は何が起きる","場合、何をする","場合は何をする"};
    for(size_t j=0;j<sizeof tails/sizeof*tails;j++){
        ref=raw;
        if(!jr_cut_tail(&ref,tails[j]))continue;
        JdAtom q={0};
        if(!explicit_query_frame(g->k,ref,&q)&&!jd_atom_parse(g->k,ref,(JaReadSpan){0},"である",&q))return true;
        a->recognized=true;
        for(size_t h=0;h<g->r;h++){
            const JdRule*r=g->rules+h;
            /* 条件の一構成要素の一致だけでは全条件が一致した
               ことにならない。複数前提のある規則はここでは保留。 */
            if(r->n!=1||!jd_match(&q.f,&g->atoms[r->antecedent[0]].f,true))continue;
            JdProof proof={0};jd_proof_add(&proof,r->source);
            jd_answer_offer(a,event_value(g->atoms+r->consequent),false,&proof);
        }
        jd_atom_free(&q);return true;
    }
    return true;
}
