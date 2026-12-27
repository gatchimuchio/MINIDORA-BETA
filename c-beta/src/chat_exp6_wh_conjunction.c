/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_repair.h"
#include "chat_exp_context_private.h"
bool reading_exp5_direct(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool*);
bool reading_exp4_direct(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool*);
bool reading_registry_expanded_raw(const Knowledge*,const char*,const char*,Evidence*,bool*,bool*);
typedef struct{char*q1,*q2;} Conj6;
static bool c6_parse(const char*q,Conj6*p){
    static const char*const heads[]={"when","where","why","how",NULL};
    q=er_skip(q);
    for(size_t j=0;heads[j];j++){
        size_t a=strlen(heads[j]);if(!er_prefix(q,heads[j])||!er_prefix(q+a," and "))continue;
        const char*s=q+a+5;
        for(size_t k=0;heads[k];k++){
            if(j==k)continue;
            size_t b=strlen(heads[k]);if(!er_prefix(s,heads[k])||s[b]!=' ')continue;
            const char*tail=er_skip(s+b);if(!*tail)continue;
            if(!(er_prefix(tail,"did ")||er_prefix(tail,"does ")||er_prefix(tail,"do ")||er_prefix(tail,"was ")||er_prefix(tail,"were ")||er_prefix(tail,"is ")||er_prefix(tail,"are ")))continue;
            ChatBuf x={0},y={0};bool ok=cb_fmt(&x,"%s %s",heads[j],tail)&&cb_fmt(&y,"%s %s",heads[k],tail);
            if(!ok){free(x.s);free(y.s);return false;}
            p->q1=cb_take(&x);p->q2=cb_take(&y);return true;
        }
    }
    return false;
}
static bool c6_one(const Knowledge*k,const char*b,const char*q,Evidence*e,bool*conf){
    ReadIndex local={0};bool polar=false;
    bool ok=reading_exp5_direct(k,b,&local,q,e,&polar,conf);
    if(ok&&!*conf&&!e->n)ok=reading_exp4_direct(k,b,&local,q,e,&polar,conf);
    if(ok&&!*conf&&!e->n)ok=reading_registry_raw_status(k,b,q,e,&polar,conf);
    if(ok&&!*conf&&!e->n)ok=reading_registry_expanded_raw(k,b,q,e,&polar,conf);
    if(e->n&&(*conf||polar||!reading_raw_proof_valid(b,e)))evidence_free(e);
    for(size_t j=1;j<e->n;j++)if(!chat_equal(er_surface(e->e[0].value),er_surface(e->e[j].value)))*conf=true;
    return ok;
}
/* Two distinct roles of one event must be proved inside the SAME
 * original sentence; never cross-join independent incomplete events. */
bool reading_exp6_wh_conjunction(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!k||!b||!q||!out||!p||out->n||(i&&i->hard_limited)||strlen(b)>65536||strlen(q)>1024||!er_explicit(q))return true;
    *p=false;Conj6 plan={0};if(!c6_parse(q,&plan))return true;
    ErPick pick={0},all1={0},all2={0};bool ok=true;const char*cur=b,*end=b+strlen(b);NDSpan s;
    while(ok&&!pick.conflict&&nd_next_sentence(&cur,end,&s)){
        char*sentence=nd_slice(s);if(!sentence){ok=false;break;}
        Evidence a={0},z={0};bool ca=false,cz=false;
        ok=c6_one(k,sentence,plan.q1,&a,&ca)&&c6_one(k,sentence,plan.q2,&z,&cz);
        if(ok&&!ca&&!cz&&a.n&&z.n&&!strchr(sentence,';')&&!strchr(sentence,'"')&&!chat_ascii_word_match(sentence,"and")&&!chat_ascii_word_match(sentence,"or")&&!chat_ascii_word_match(sentence,"but")&&!chat_ascii_word_match(sentence,"while")&&!chat_ascii_word_match(sentence,"if")&&!chat_equal(er_surface(a.e[0].value),er_surface(z.e[0].value))){
            ChatBuf v={0};ok=cb_fmt(&v,"%s; %s",a.e[0].value,z.e[0].value);
            Evidence e={0};if(ok)ok=evidence_add(&e,v.s,"提示資料（同一事象の二つの質問役割）",sentence,"reading-exp6-conjunction-v1");
            if(ok)er_offer(&pick,b,&e,false);
            free(v.s);evidence_free(&e);
        }
        if(ok){er_offer(&all1,b,&a,false);er_offer(&all2,b,&z,false);}
        if(ca||cz||all1.conflict||all2.conflict)pick.conflict=true;
        evidence_free(&a);evidence_free(&z);free(sentence);
    }
    evidence_free(&all1.pick);evidence_free(&all2.pick);free(plan.q1);free(plan.q2);return er_finish(&pick,out,p,ok);
}
/* Completing a proved requested conjunction is a correction only when
 * the old answer is one of its independently proved coordinates. */
bool reading_exp6_conj_correction(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,const Evidence*old,Evidence*out){
    if(!old||!old->n||out->n)return true;
    Evidence e={0};bool polar=false;
    if(!reading_exp6_wh_conjunction(k,b,i,q,&e,&polar)){evidence_free(&e);return false;}
    if(e.n==1){
        const char*sep=strstr(e.e[0].value,"; ");
        if(sep){
            char*first=chat_slice(e.e[0].value,(size_t)(sep-e.e[0].value));bool match=first!=NULL;
            for(size_t j=0;j<old->n&&match;j++)if(!chat_equal(er_surface(old->e[j].value),er_surface(first))&&!chat_equal(er_surface(old->e[j].value),er_surface(sep+2)))match=false;
            if(match){*out=e;e=(Evidence){0};}
            free(first);
        }
    }
    evidence_free(&e);return true;
}

#include "chat_hds_meaning.h"
/* Compile both gaps from the original shared predicate phrase. Evaluate each
 * against a single semantic frame, not merely a common source sentence.
 * Full-graph comparison catches competing event observations before pairing. */
static bool h6_role_pair(const HmRequests*a,const HmRequests*b,const HmFrame*f){
    for(size_t j=0;j<a->n;j++)for(size_t z=0;z<b->n;z++){
        const HmRequest*x=a->v+j,*y=b->v+z;
        if(x->ask<0||y->ask<0||x->ask>=HM_ROLES||y->ask>=HM_ROLES||x->ask==y->ask||
            x->polar||y->polar||x->open||y->open||x->edge_query||y->edge_query||
            x->measure||y->measure||x->count||y->count||
            !f->role[x->ask]||!f->role[y->ask]||
            (f->multiple_roles&((1u<<x->ask)|(1u<<y->ask))))continue;
        if(!chat_equal(x->frame.predicate,y->frame.predicate)||!chat_equal(f->predicate,x->frame.predicate))continue;
        bool same=true;
        for(size_t r=0;r<HM_ROLES;r++)if(r!=(size_t)x->ask&&r!=(size_t)y->ask&&!hm_same(x->frame.role[r],y->frame.role[r]))same=false;
        if(same)return true;
    }
    return false;
}
static bool h6_project(const Knowledge*k,const HmGraph*g,const HmRequests*q,Evidence*e,bool*unique){
    bool p=false,c=false;bool ok=hm_project_requests(k,g,q,e,&p,&c);
    *unique=ok&&!p&&!c&&e->n==1&&hm_source_valid(g->body,e->e[0].document);
    return ok;
}
static bool h6_opposed(const HmGraph*g,const HmFrame*f){
    for(size_t j=0;j<g->n;j++){
        const HmFrame*x=g->v+j;
        if(!x->negative||x->scope!=HM_ASSERT||x->modal||x->qualifier||x->speech||
            x->relation!=f->relation||x->tense!=f->tense||x->aspect!=f->aspect||
            !chat_equal(x->predicate,f->predicate))continue;
        bool match=true;
        for(size_t r=0;r<HM_ROLES;r++)if(x->role[r]&&!hm_same(x->role[r],f->role[r]))match=false;
        if(match&&x->role[HM_SUBJECT])return true;
    }
    return false;
}
static const char*h6_surface(const char*q,const char*v){
    /* Keep the graph's role/preposition in the proof, but use the legacy
       WH value surface for location/time (not for manner or cause). */
    if(er_prefix(q,"where ")||er_prefix(q,"when ")){
        const char*next;
        while((next=er_surface(v))!=v)v=next;
    }
    return v;
}
bool hm_conjunction_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    if(!k||!g||!g->body||!q||!out||!polar||out->n)return false;
    *polar=false;if(g->limited||strlen(q)>1024||!er_explicit(q))return true;
    Conj6 plan={0};if(!c6_parse(q,&plan))return true;
    HmRequests a={0},b={0};Evidence ea={0},eb={0};bool ua=false,ub=false;
    bool ok=hm_request_docgraph(k,NULL,plan.q1,&a)&&hm_request_docgraph(k,NULL,plan.q2,&b)&&
        h6_project(k,g,&a,&ea,&ua)&&h6_project(k,g,&b,&eb,&ub);
    for(size_t j=0;ok&&ua&&ub&&!out->n&&j<g->n;j++){
        const HmFrame*f=g->v+j;
        if(f->relation!=HM_PREDICATE||f->scope!=HM_ASSERT||f->negative||f->speech||f->qualifier||
            f->modal||f->derived||h6_opposed(g,f)||!h6_role_pair(&a,&b,f)||!hm_source_valid(g->body,f->source))continue;
        HmGraph view={.v=g->v+j,.n=1,.body=g->body};
        Evidence x={0},y={0};bool ux=false,uy=false;
        ok=h6_project(k,&view,&a,&x,&ux)&&h6_project(k,&view,&b,&y,&uy);
        if(ok&&ux&&uy&&hm_same(x.e[0].value,ea.e[0].value)&&hm_same(y.e[0].value,eb.e[0].value)&&
            !hm_same(x.e[0].value,y.e[0].value)){
            ChatBuf v={0};ok=cb_fmt(&v,"%s; %s",h6_surface(plan.q1,x.e[0].value),h6_surface(plan.q2,y.e[0].value))&&
                evidence_add(out,v.s,"提示資料（同一事象フレームの複数質問座標）",f->source,"hds-conjunction-v1");
            free(v.s);
        }
        evidence_free(&x);evidence_free(&y);
    }
    hm_requests_free(&a);hm_requests_free(&b);evidence_free(&ea);evidence_free(&eb);
    free(plan.q1);free(plan.q2);return ok;
}
