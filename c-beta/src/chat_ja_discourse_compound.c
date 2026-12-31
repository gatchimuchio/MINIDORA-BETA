/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_discourse_private.h"

typedef struct {const char*mark;JdRelation type;bool reverse,te,ambiguous_tame;} Link;
static const Link links[]={
    {"した結果、",JD_CAUSE,false,false,false}, /* 有限述語の終端を下で保持 */
    {"ので、",JD_CAUSE,false,false,false},{"ので",JD_CAUSE,false,false,false},
    {"ために、",JD_PURPOSE,false,false,true},{"ために",JD_PURPOSE,false,false,true},
    {"ため、",JD_CAUSE,false,false,true},
    {"後に、",JD_BEFORE,false,false,false},{"後で、",JD_BEFORE,false,false,false},{"後、",JD_BEFORE,false,false,false},
    {"あとに、",JD_BEFORE,false,false,false},{"あと、",JD_BEFORE,false,false,false},
    {"てから、",JD_BEFORE,false,true,false},{"でから、",JD_BEFORE,false,true,false},
    {"前に、",JD_BEFORE,true,false,false},{"前に",JD_BEFORE,true,false,false},{"前、",JD_BEFORE,true,false,false},
    {"、そして、",JD_PARALLEL,false,false,false},{"、そして",JD_PARALLEL,false,false,false},
    {"、かつ、",JD_PARALLEL,false,false,false},{"、かつ",JD_PARALLEL,false,false,false},
    {"、さらに",JD_PARALLEL,false,false,false},{"、また、",JD_PARALLEL,false,false,false},
    {"けれども、",JD_CONTRAST,false,false,false},{"けれど、",JD_CONTRAST,false,false,false},
    {"が、しかし",JD_CONTRAST,false,false,false},{"が、",JD_CONTRAST,false,false,false}
};
static bool condition_visible(JaReadSpan t){
    const char*const forms[]={"もし","仮に","ならば","であれば","の場合","場合は","でなければ","すれば","したら","なら、"};
    for(size_t i=0;i<sizeof forms/sizeof*forms;i++)if(jr_contains(t,forms[i]))return true;
    return false;
}
static bool finite_left(const Knowledge*k,JaReadSpan left,const Link*l,JdAtom*out){
    if(l->te){
        const char*tail=!strncmp(l->mark,"て",3)?"た":"だ";
        return jd_atom_parse(k,left,(JaReadSpan){0},tail,out);
    }
    if(!strcmp(l->mark,"した結果、"))return jd_atom_parse(k,left,(JaReadSpan){0},"した",out);
    return jd_atom_parse(k,left,(JaReadSpan){0},NULL,out);
}
static bool complete_pair(JdGraph*g,JaReadSpan raw,JaReadSpan proof,const Link*l,size_t pos){
    size_t n=strlen(l->mark);
    JaReadSpan left=jd_trim_clause((JaReadSpan){raw.s,pos}),right=jd_trim_clause((JaReadSpan){raw.s+pos+n,raw.n-pos-n});
    if(!left.n||!right.n)return false;
    JdAtom a={0},b={0};
    if(!finite_left(g->k,left,l,&a))return false;
    JaReadSpan actor=jd_head(&a.f);
    if(!jd_atom_parse(g->k,right,actor,NULL,&b)){jd_atom_free(&a);return false;}
    /* 元の有限事象と目的・予定を区別する。未来の目的から
       達成を導出しない。過去形を伴う「ため」は明示因果。 */
    JdRelation type=l->type;
    if(l->ambiguous_tame)type=a.f.tense==EV_PAST?JD_CAUSE:JD_PURPOSE;
    bool aa=type!=JD_PURPOSE;
    if(type==JD_BEFORE&&l->reverse)aa=a.f.tense==EV_PAST;
    if(type==JD_BEFORE&&!l->reverse&&a.f.tense!=EV_PAST){jd_atom_free(&a);jd_atom_free(&b);return false;}
    if(type==JD_PURPOSE&&a.f.tense==EV_PAST){jd_atom_free(&a);jd_atom_free(&b);return false;}
    size_t x=jd_atom_add(g,&a,aa,true,!aa,proof),y=jd_atom_add(g,&b,true,true,false,proof);
    if(x==JD_NONE||y==JD_NONE)return true;
    JaReadSpan lt=left,rt=right;
    if(l->te||!strcmp(l->mark,"した結果、"))lt=(JaReadSpan){raw.s,pos+3};
    if(type==JD_PURPOSE||l->reverse){
        jd_edge_add(g,type,y,x,rt,lt,proof);
    }else jd_edge_add(g,type,x,y,lt,rt,proof);
    /* 先行句の複数主体に対する外部照応を一意と仮定しない。 */
    JaReadSpan s1=jd_head(&g->atoms[x].f),s2=jd_head(&g->atoms[y].f);
    g->previous=s1.n&&jr_eq(s1,s2)?y:JD_NONE;
    return true;
}
bool jd_extract_compound(JdGraph*g,JaReadSpan surface,JaReadSpan proof,bool*handled){
    *handled=false;
    JaReadSpan raw=jd_trim_clause(surface);
    if(!jd_context_clean(raw)||condition_visible(raw))return true;
    /* 複文境界の候補を左から列挙。格助詞「が」とは異なり、
       前後がそれぞれ意味上完結した節であることを要求。 */
    for(size_t i=0;i<raw.n;){
        uint32_t cp;size_t z;if(!jr_codepoint(raw,i,&cp,&z)){g->limited=true;return true;}
        (void)cp;
        if(i){
            JaReadSpan tail={raw.s+i,raw.n-i};
            for(size_t j=0;j<sizeof links/sizeof*links;j++){
                if(!jr_prefix(tail,links[j].mark))continue;
                *handled=true;
                if(complete_pair(g,raw,proof,links+j,i))return true;
            }
        }
        i+=z;
    }
    return true;
}

typedef struct{const char*text;JdRelation kind;} Lead;
static const Lead leads[]={
    {"その後、",JD_BEFORE},{"その後",JD_BEFORE},{"続いて、",JD_BEFORE},{"続いて",JD_BEFORE},
    {"次に、",JD_BEFORE},{"次に",JD_BEFORE},{"それから、",JD_BEFORE},{"それから",JD_BEFORE},
    {"そのため、",JD_CAUSE},{"そのため",JD_CAUSE},{"したがって、",JD_CAUSE},{"したがって",JD_CAUSE},
    {"その結果、",JD_CAUSE},{"その結果",JD_CAUSE},
    {"そして、",JD_PARALLEL},{"そして",JD_PARALLEL},{"さらに、",JD_PARALLEL},{"さらに",JD_PARALLEL},
    {"また、",JD_PARALLEL},{"しかし、",JD_CONTRAST},{"しかし",JD_CONTRAST}
};
static bool actor_safe(const JaReadFrame*f){
    return jd_head(f).n&&!f->role[JR_DESTINATION].n&&!f->role[JR_ORIGIN].n&&!f->role[JR_COMPANION].n;
}
static bool inherited_atom(JdGraph*g,JaReadSpan raw,const JdAtom*prev,JdAtom*out,bool*inherited){
    *inherited=false;
    const char*const same_actor[]={"同じ主体は","同じ担当者は","同じ作業者は","同人は","その人は","その担当者は","その作業者は"};
    bool explicit_actor=false;
    for(size_t j=0;j<sizeof same_actor/sizeof*same_actor;j++)if(jr_prefix(raw,same_actor[j]))explicit_actor=true;
    bool explicit_object=jr_contains(raw,"同じ対象を")||jr_contains(raw,"同じ物品を")||jr_contains(raw,"同じ装置を")||jr_contains(raw,"同装置を");
    if(!explicit_actor&&!explicit_object&&jd_atom_parse(g->k,raw,(JaReadSpan){0},NULL,out))return true;
    if(actor_safe(&prev->f)){
        for(size_t j=0;j<sizeof same_actor/sizeof*same_actor;j++){
            JaReadSpan tail=raw;
            if(jr_cut_head(&tail,same_actor[j])&&jd_atom_parse(g->k,tail,jd_head(&prev->f),NULL,out)){
                *inherited=true;out->surface=raw;return true;
            }
        }
        if(!explicit_actor&&!explicit_object&&jd_atom_parse(g->k,raw,jd_head(&prev->f),NULL,out)){*inherited=true;return true;}
    }
    /* 対象照応は同一対象の明示がある場合に限る。単なる「それ」
       は上一節に複数候補が存在し得るため採用しない。 */
    const char*const objmark[]={"同じ対象を","同じ物品を","同じ装置を","同装置を"};
    if(!prev->f.role[JR_OBJECT].n)return false;
    for(size_t j=0;j<sizeof objmark/sizeof*objmark;j++){
        const char*m=jr_find(raw,objmark[j]);
        if(!m)continue;
        if(jr_find((JaReadSpan){m+strlen(objmark[j]),(size_t)(raw.s+raw.n-m-strlen(objmark[j]))},objmark[j]))return false;
        ChatBuf b={0};cb_addn(&b,raw.s,(size_t)(m-raw.s));
        cb_addn(&b,prev->f.role[JR_OBJECT].s,prev->f.role[JR_OBJECT].n);cb_add(&b,"を");
        size_t z=strlen(objmark[j]);cb_addn(&b,m+z,(size_t)(raw.s+raw.n-m-z));
        char*t=cb_take(&b);if(!t)return false;
        bool ok=jd_atom_parse(g->k,jr_cspan(t),actor_safe(&prev->f)?jd_head(&prev->f):(JaReadSpan){0},NULL,out);
        free(t);if(ok){*inherited=true;out->surface=raw;return true;}
    }
    return false;
}
bool jd_follow_clause(JdGraph*g,JaReadSpan surface,JaReadSpan proof,bool*handled){
    *handled=false;
    JaReadSpan raw=jd_trim_clause(surface),tail=raw;
    if(!jd_context_clean(raw)||condition_visible(raw))return true;
    const Lead*lead=NULL;
    for(size_t j=0;j<sizeof leads/sizeof*leads;j++){
        if(jr_cut_head(&tail,leads[j].text)){lead=leads+j;break;}
    }
    bool same_person=jr_prefix(raw,"同じ主体は")||jr_prefix(raw,"同じ担当者は")||jr_prefix(raw,"同じ作業者は")||
                     jr_prefix(raw,"同人は")||jr_prefix(raw,"その人は")||jr_prefix(raw,"その担当者は");
    bool same_object=jr_contains(raw,"同じ対象を")||jr_contains(raw,"同じ物品を")||jr_contains(raw,"同じ装置を")||jr_contains(raw,"同装置を");
    if(!lead&&!same_person&&!same_object)return true;
    *handled=true;
    if(g->previous==JD_NONE||!g->atoms[g->previous].direct)return true;
    size_t previous=g->previous;
    JdAtom b={0};bool inherited=false;
    if(!inherited_atom(g,tail,&g->atoms[previous],&b,&inherited))return true;
    size_t j=jd_atom_add(g,&b,true,true,false,proof);
    if(j==JD_NONE)return true;
    JdAtom*a=g->atoms+previous,*current=g->atoms+j;
    if(inherited&&!jd_proof_merge(&current->proof,&a->proof))g->limited=true;
    if(lead){
        /* 原文の両段が揃って初めて連結関係が観測される。 */
        jd_edge_add(g,lead->kind,previous,j,a->surface,tail,proof);
    }
    g->previous=j;
    return true;
}
