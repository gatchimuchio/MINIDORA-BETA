/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_discourse_private.h"

typedef struct {const char*mark,*suffix;bool nominal;} Boundary;
static const Boundary boundaries[]={
    {"でなければ、","ではない",false},{"でなければ","ではない",false},
    {"であれば、","である",false},{"であれば","である",false},
    {"ではなかったら、","ではなかった",false},{"ではなかったら","ではなかった",false},
    {"だったら、","だった",false},{"だったら","だった",false},
    {"の場合は、",NULL,true},{"場合は、",NULL,true},{"場合、",NULL,true},
    {"の場合は",NULL,true},{"場合は",NULL,true},{"の場合、",NULL,true},
    {"ならば、",NULL,true},{"ならば",NULL,true},{"なら、",NULL,true},
    {"しなければ、","しない",false},{"しなければ","しない",false},
    {"すれば、","する",false},{"すれば","する",false},
    {"したら、","した",false},{"したら","した",false},
    {"なら",NULL,true}
};
static bool parse_antecedent(const Knowledge*k,JaReadSpan s,const char*suffix,bool nominal,JdAtom*out){
    s=jd_trim_clause(s);
    if(jd_atom_parse(k,s,(JaReadSpan){0},suffix,out))return true;
    return !suffix&&nominal&&jd_atom_parse(k,s,(JaReadSpan){0},"である",out);
}
static bool parse_nonterminal_antecedent(const Knowledge*k,JaReadSpan s,JdAtom*out){
    s=jd_trim_clause(s);
    if(jd_atom_parse(k,s,(JaReadSpan){0},NULL,out))return true;
    /* 「であり」は同じ名詞述語の継続形であり、時制を
       推測して他の出来事へ取り替えることはしない。 */
    if(jr_cut_tail(&s,"であり"))return jd_atom_parse(k,s,(JaReadSpan){0},"である",out);
    return false;
}
static const char*const conj[]={"、かつ、","、かつ","かつ、","かつ","、および","および","、及び","及び"};
static size_t premises(const Knowledge*k,JaReadSpan raw,const Boundary*b,JdAtom out[JD_PREMISE_MAX],JaReadSpan text[JD_PREMISE_MAX]){
    size_t n=0,begin=0;
    for(size_t i=0;i<raw.n;){
        uint32_t cp;size_t z;if(!jr_codepoint(raw,i,&cp,&z))goto bad;
        (void)cp;
        size_t width=0;
        if(i>begin)for(size_t j=0;j<sizeof conj/sizeof*conj;j++)if(jr_prefix((JaReadSpan){raw.s+i,raw.n-i},conj[j])){width=strlen(conj[j]);break;}
        if(width){
            JaReadSpan s=jd_trim_clause((JaReadSpan){raw.s+begin,i-begin});
            if(n+1>=JD_PREMISE_MAX||!parse_nonterminal_antecedent(k,s,out+n))goto bad;
            text[n++]=s;begin=i+width;i=begin;continue;
        }
        i+=z;
    }
    if(n==JD_PREMISE_MAX||begin>=raw.n)goto bad;
    JaReadSpan last=jd_trim_clause((JaReadSpan){raw.s+begin,raw.n-begin});
    if(!parse_antecedent(k,last,b->suffix,b->nominal,out+n))goto bad;
    text[n++]=last;
    return n;
bad:
    for(size_t j=0;j<n;j++)jd_atom_free(out+j);
    return 0;
}
static bool condition_pair(JdGraph*g,JaReadSpan raw,JaReadSpan proof,size_t pos,const Boundary*b){
    size_t z=strlen(b->mark);
    JaReadSpan left=jd_trim_clause((JaReadSpan){raw.s,pos}),right=jd_trim_clause((JaReadSpan){raw.s+pos+z,raw.n-pos-z});
    if(!left.n||!right.n)return false;
    if(jr_prefix(right,"その場合"))jr_cut_head(&right,"その場合");
    if(jr_prefix(right,"そのとき"))jr_cut_head(&right,"そのとき");
    right=jd_trim_clause(right);
    JdAtom antecedent[JD_PREMISE_MAX]={0},con={0};JaReadSpan text[JD_PREMISE_MAX]={0};
    size_t n=premises(g->k,left,b,antecedent,text);
    if(!n)return false;
    JaReadSpan actor=jd_head(&antecedent[0].f);
    for(size_t j=1;j<n;j++)if(!jr_eq(actor,jd_head(&antecedent[j].f)))actor=(JaReadSpan){0};
    if(!jd_atom_parse(g->k,right,actor,NULL,&con)){
        for(size_t j=0;j<n;j++)jd_atom_free(antecedent+j);
        return false;
    }
    if(g->r==JD_RULE_MAX){
        for(size_t j=0;j<n;j++)jd_atom_free(antecedent+j);
        jd_atom_free(&con);g->limited=true;return true;
    }
    JdRule r={0};r.n=n;r.source=proof;r.consequent_text=right;
    for(size_t j=0;j<n;j++){
        r.antecedent[j]=jd_atom_add(g,antecedent+j,false,true,true,(JaReadSpan){0});
        r.antecedent_text[j]=text[j];
    }
    r.consequent=jd_atom_add(g,&con,false,true,true,(JaReadSpan){0});
    if(g->limited)return true;
    if(r.consequent==JD_NONE)return true;
    for(size_t j=0;j<n;j++)if(r.antecedent[j]==JD_NONE)return true;
    g->rules[g->r++]=r;
    if(n==1)jd_edge_add(g,JD_CONDITION,r.antecedent[0],r.consequent,text[0],right,proof);
    return true;
}
bool jd_extract_rule(JdGraph*g,JaReadSpan surface,JaReadSpan proof,bool*handled){
    *handled=false;JaReadSpan raw=jd_trim_clause(surface);
    bool initial=jr_cut_head(&raw,"もし")||jr_cut_head(&raw,"仮に");
    if(initial){raw=jd_trim_clause(raw);*handled=true;}
    if(!jd_context_clean(raw)){
        /* 仮定と不確実性が重なる文から規則や事実を抽出しない。 */
        return true;
    }
    for(size_t i=0;i<raw.n;){
        uint32_t cp;size_t n;
        if(!jr_codepoint(raw,i,&cp,&n)){g->limited=true;return true;}
        (void)cp;
        if(i){
            JaReadSpan tail={raw.s+i,raw.n-i};
            for(size_t j=0;j<sizeof boundaries/sizeof*boundaries;j++){
                const Boundary*b=boundaries+j;
                if(!jr_prefix(tail,b->mark))continue;
                *handled=true;
                if(condition_pair(g,raw,proof,i,b))return true;
            }
        }
        i+=n;
    }
    return true;
}
/* 符号付き命題の全到達可能性を先に閉じる。
   競合が後で見つかる命題を途中の決定根拠へ使用しない。 */
static bool functional_conflict(const JaReadFrame*a,const JaReadFrame*b){
    if(a->negative||b->negative||a->kind!=b->kind||a->tense!=b->tense||a->aspect!=b->aspect||
       strcmp(a->predicate,b->predicate)||!jr_eq(a->attribute,b->attribute))return false;
    int varying=-1;
    if(a->kind==JR_NOMINAL&&a->attribute.n)varying=JR_OBJECT;
    else if(a->kind==JR_EXISTENCE)varying=JR_RESULT;
    if(varying<0||!a->role[varying].n||!b->role[varying].n||jr_eq(a->role[varying],b->role[varying]))return false;
    for(int j=0;j<JR_ROLE_COUNT;j++)if(j!=varying&&!jr_eq(a->role[j],b->role[j]))return false;
    return true;
}
static bool reachable(JdGraph*g){
    for(size_t j=0;j<g->n;j++)g->atoms[j].reachable=g->atoms[j].direct;
    bool changed=true;
    for(size_t round=0;changed&&round<=g->n;round++){
        changed=false;
        for(size_t j=0;j<g->r;j++){
            JdRule*r=g->rules+j;
            if(g->atoms[r->consequent].reachable)continue;
            bool all=true;
            for(size_t h=0;h<r->n;h++)if(!g->atoms[r->antecedent[h]].reachable)all=false;
            if(all){g->atoms[r->consequent].reachable=true;changed=true;}
        }
    }
    for(size_t j=0;j<g->n;j++){
        JdAtom*a=g->atoms+j;
        if(!a->reachable)continue;
        for(size_t h=j+1;h<g->n;h++){
            JdAtom*b=g->atoms+h;
            if(b->reachable&&((a->f.negative!=b->f.negative&&jd_same(&a->f,&b->f,false))||functional_conflict(&a->f,&b->f)))a->conflict=b->conflict=true;
        }
    }
    return true;
}
bool jd_close_rules(JdGraph*g){
    if(g->limited)return true;
    if(!reachable(g))return false;
    bool changed=true;
    for(size_t round=0;changed&&round<=g->n;round++){
        changed=false;
        for(size_t j=0;j<g->r;j++){
            JdRule*r=g->rules+j;JdAtom*c=g->atoms+r->consequent;
            if(c->direct||c->derived||c->conflict)continue;
            bool accept=true;
            for(size_t h=0;h<r->n;h++){
                JdAtom*a=g->atoms+r->antecedent[h];
                if((!a->direct&&!a->derived)||a->conflict){accept=false;break;}
            }
            if(!accept)continue;
            JdProof proof={0};
            for(size_t h=0;h<r->n;h++)if(!jd_proof_merge(&proof,&g->atoms[r->antecedent[h]].proof)){accept=false;break;}
            if(accept&&jd_proof_add(&proof,r->source)){
                c->proof=proof;c->derived=true;changed=true;
            }
        }
    }
    return true;
}
