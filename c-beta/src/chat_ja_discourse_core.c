/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_discourse_private.h"

bool jd_japanese(JaReadSpan s){
    for(size_t i=0;i<s.n;){
        uint32_t c;size_t n;if(!jr_codepoint(s,i,&c,&n))return false;
        if((c>=0x3040&&c<=0x30ff)||(c>=0x3400&&c<=0x9fff))return true;
        i+=n;
    }
    return false;
}
JaReadSpan jd_trim_clause(JaReadSpan s){
    s=jr_trim(s);
    while(jr_cut_tail(&s,"。")||jr_cut_tail(&s,"、")||jr_cut_tail(&s,",")){}
    while(jr_cut_head(&s,"、")||jr_cut_head(&s,",")){}
    return s;
}
bool jd_context_clean(JaReadSpan s){
    static const char*const markers[]={
        "「","」","『","』","【","】","“","”","\"","（","）","(",")","[","]",
        "かもしれ","かも知れ","おそらく","たぶん","多分","恐らく","可能性","推定","推測","未確認","らしい","そうだ","ようだ",
        "と思","と考","と仮定","と聞","とされ","とのこと","と述べ","と言","と報","という","と主張","と信",
        "する予定","したい","するつもり","はず","べき","でしょう","だろう","未確定","不明","未定",
        "または","あるいは","もしくは","どちらか","か否か","のみならず","だけでなく","に限り","とは限ら","にかかわらず",
        "？","?","！","!","：",":","；",";"
    };
    for(size_t j=0;j<sizeof markers/sizeof*markers;j++)if(jr_contains(s,markers[j]))return false;
    return s.n>0&&s.n<=JR_CLAUSE_MAX;
}
bool jd_same(const JaReadFrame*a,const JaReadFrame*b,bool sign){
    if(a->kind!=b->kind||a->tense!=b->tense||a->aspect!=b->aspect||strcmp(a->predicate,b->predicate)||
        (sign&&a->negative!=b->negative)||!jr_eq(a->attribute,b->attribute))return false;
    for(int j=0;j<JR_ROLE_COUNT;j++)if(!jr_eq(a->role[j],b->role[j]))return false;
    return true;
}
bool jd_match(const JaReadFrame*q,const JaReadFrame*f,bool sign){
    if(q->kind!=f->kind||q->aspect!=f->aspect||strcmp(q->predicate,f->predicate)||
       (q->tense!=EV_UNSPEC&&q->tense!=f->tense)||(sign&&q->negative!=f->negative)||!jr_eq(q->attribute,f->attribute))return false;
    for(int j=0;j<JR_ROLE_COUNT;j++)if(q->role[j].n&&!jr_eq(q->role[j],f->role[j]))return false;
    return q->ask<0||q->ask>=JR_ROLE_COUNT||f->role[q->ask].n;
}
bool jd_extra(const JaReadFrame*q,const JaReadFrame*f){
    for(int j=0;j<JR_ROLE_COUNT;j++)if(j!=q->ask&&!q->role[j].n&&f->role[j].n)return true;
    return false;
}
JaReadSpan jd_head(const JaReadFrame*f){
    return f->kind==JR_EXISTENCE?(JaReadSpan){0}:f->role[JR_SUBJECT];
}
bool jd_parse_frame(const Knowledge*k,JaReadSpan t,bool query,JaReadFrame*f){
    if(!t.n||t.n>JR_CLAUSE_MAX||!jd_japanese(t))return false;
    return jr_exist_parse(k,t,query,f)||jr_nominal_parse(k,t,query,f)||jr_event_parse(k,t,query,f);
}
void jd_atom_free(JdAtom*a){free(a->storage);*a=(JdAtom){0};}
static bool make_atom(const Knowledge*k,JaReadSpan t,JaReadSpan surface,JaReadSpan actor,const char*suffix,JdAtom*out){
    ChatBuf b={0};
    if(actor.n){cb_addn(&b,actor.s,actor.n);cb_add(&b,"は");}
    cb_addn(&b,t.s,t.n);if(suffix)cb_add(&b,suffix);
    out->storage=cb_take(&b);
    if(!out->storage)return false;
    bool valid=jd_parse_frame(k,jr_cspan(out->storage),false,&out->f);
    if(!valid){jd_atom_free(out);return false;}
    out->surface=surface;return true;
}
bool jd_atom_parse(const Knowledge*k,JaReadSpan surface,JaReadSpan actor,const char*suffix,JdAtom*out){
    *out=(JdAtom){0};
    JaReadSpan t=jd_trim_clause(surface);
    if(!jd_context_clean(t))return false;
    if(make_atom(k,t,surface,(JaReadSpan){0},suffix,out))return true;
    if(!actor.n||!jr_nominal_atom(k,actor,false)||t.n>=JR_CLAUSE_MAX-actor.n-16)return false;
    /* 別主体の格が存在する断片へ前主体を補わない。独立した
       先行主体を保持する作用で、未解決参照への名前の生成は禁止。 */
    if(jr_contains(t,"は")||jr_contains(t,"が")||jr_prefix(t,"誰")||jr_prefix(t,"何者"))return false;
    return make_atom(k,t,surface,actor,suffix,out);
}
bool jd_proof_add(JdProof*p,JaReadSpan s){
    s=jr_trim(s);
    if(!s.n)return true;
    for(size_t j=0;j<p->n;j++)if(jr_eq(s,p->v[j]))return true;
    if(p->n==JD_PROOF_MAX){p->limited=true;return false;}
    p->v[p->n++]=s;return true;
}
bool jd_proof_merge(JdProof*p,const JdProof*q){
    if(q->limited){p->limited=true;return false;}
    for(size_t j=0;j<q->n;j++)if(!jd_proof_add(p,q->v[j]))return false;
    return true;
}
size_t jd_atom_add(JdGraph*g,JdAtom*a,bool direct,bool dependent,bool nonactual,JaReadSpan proof){
    if(g->limited){jd_atom_free(a);return JD_NONE;}
    size_t found=JD_NONE;
    for(size_t j=0;j<g->n;j++)if(jd_same(&a->f,&g->atoms[j].f,true)){found=j;break;}
    if(found==JD_NONE){
        if(g->n==JD_ATOM_MAX){g->limited=true;jd_atom_free(a);return JD_NONE;}
        found=g->n++;g->atoms[found]=*a;*a=(JdAtom){0};
    }else jd_atom_free(a);
    JdAtom*f=g->atoms+found;
    if(direct&&!f->direct){f->direct=true;if(!jd_proof_add(&f->proof,proof))g->limited=true;}
    f->dependent|=dependent;f->nonactual|=nonactual;
    return found;
}
size_t jd_parse_add(JdGraph*g,JaReadSpan surface,JaReadSpan actor,const char*suffix,bool direct,bool dependent,bool nonactual,JaReadSpan proof){
    JdAtom a={0};if(!jd_atom_parse(g->k,surface,actor,suffix,&a))return JD_NONE;
    return jd_atom_add(g,&a,direct,dependent,nonactual,proof);
}
bool jd_edge_add(JdGraph*g,JdRelation type,size_t a,size_t b,JaReadSpan at,JaReadSpan bt,JaReadSpan proof){
    if(a==JD_NONE||b==JD_NONE)return true;
    for(size_t j=0;j<g->e;j++)if(g->edges[j].type==type&&g->edges[j].left==a&&g->edges[j].right==b)return true;
    if(g->e==JD_EDGE_MAX){g->limited=true;return true;}
    g->edges[g->e++]=(JdEdge){type,a,b,at,bt,proof};return true;
}
void jd_answer_offer(JdAnswer*a,JaReadSpan value,bool polar,const JdProof*proof){
    if(!value.n||!proof->n||proof->limited||a->contrary)return;
    if(a->have&&(a->polar!=polar||!jr_eq(value,a->value))){
        a->contrary=true;a->have=false;return;
    }
    if(!a->have){a->have=true;a->value=value;a->polar=polar;a->proof=*proof;}
}
bool jd_answer_emit(const JdAnswer*a,Evidence*out,bool*polar,bool*recognized,bool*contrary){
    *recognized=a->recognized;*contrary=a->contrary;*polar=false;
    if(!a->have||a->contrary||a->proof.limited)return true;
    ChatBuf b={0};
    for(size_t j=0;j<a->proof.n;j++){if(j)cb_add(&b,"\n");cb_addn(&b,a->proof.v[j].s,a->proof.v[j].n);}
    char *proof=cb_take(&b),*value=chat_slice(a->value.s,a->value.n);
    bool ok=proof&&value;
    if(ok)ok=evidence_add(out,value,"提示資料（日本語の複文・条件・発話帰属・根拠連鎖）",proof,"ja-discourse-v1");
    if(ok)*polar=a->polar;
    free(proof);free(value);return ok;
}
void jd_graph_free(JdGraph*g){
    if(!g)return;
    for(size_t j=0;j<g->n;j++)jd_atom_free(g->atoms+j);
    free(g);
}
