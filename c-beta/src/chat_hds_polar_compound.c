/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_meaning.h"
#include "chat_exp_polar_private.h"

/* Explicitly combined finite questions can be one logical operation.
   Each atom retains its complete predicate, actor, negation, time and its
   independently checked source evidence. No closed-world negation. */
#define PC_ATOMS 8u
typedef struct {char*text;int truth;char*proof;} PcAtom;
typedef struct {PcAtom atoms[PC_ATOMS];size_t n;bool any;} PcRequest;
static void pc_free(PcRequest*r){
    for(size_t j=0;j<r->n;j++){free(r->atoms[j].text);free(r->atoms[j].proof);}
    *r=(PcRequest){0};
}
static bool pc_aux(const char*s){return ep_aux(s)&&!EP_IS(s,"be","being","been");}
static bool pc_adjective(const Knowledge*k,const char*s){
    LexSenses x={0};return k->lexicon&&lexicon_senses(k->lexicon,s,LEX_EN,LEX_ADJ,&x)&&x.n&&!x.limited;
}
/* Allow elided second auxiliary only when the second clause has a
   separate explicit nominal subject and independently identified
   finite predicate/complement. Bare "red and blue" is not that form. */
static bool pc_independent(const Knowledge*k,const EpTokens*t,size_t a,size_t z,const char*aux){
    if(z-a<2)return false;
    size_t binds=0;
    for(size_t j=a+1;j<z;j++){
        if(!ep_np(t,(EpRange){a,j},false))continue;
        /* A proper-name subject ends before a lowercase predicate.
           An extended nominal may contain adjectives, but not another
           independent finite predicate or a stranded article. */
        bool subject_ok=true;
        for(size_t n=a+1;n<j;n++){
            if(t->w[a].name&&!ep_det(t->w[a].k)&&!t->w[n].name)subject_ok=false;
            if(ep_det(t->w[n].k)&&!ep_eq(t,n-1,"of"))subject_ok=false;
            if(ep_lemma(k,t->w[n].k,LX_PAST|LX_THIRD,NULL,NULL)&&!t->w[n].name)subject_ok=false;
        }
        if(!subject_ok)continue;
        size_t p=j;if(ep_eq(t,p,"not"))p++;
        if(p>=z)continue;
        if(ep_be(aux)){
            if(p+1==z&&pc_adjective(k,t->w[p].k))binds++;
        }else{
            unsigned forms=ep_do(aux)?LX_BASE:EP_IS(aux,"has","have","had")?LX_PART:LX_BASE;
            if(ep_lemma(k,t->w[p].k,forms,NULL,NULL))binds++;
        }
    }
    return binds==1;
}
static bool pc_emit(PcRequest*r,const EpTokens*t,size_t a,size_t z,const char*implicit){
    if(a>=z||r->n==PC_ATOMS)return false;
    ChatBuf b={0};bool ok=true;
    if(implicit)ok=cb_add(&b,implicit)&&cb_add(&b," ");
    if(ok)ok=ep_range_add(&b,t,(EpRange){a,z})&&cb_add(&b,"?");
    if(!ok){free(b.s);return false;}
    r->atoms[r->n++].text=cb_take(&b);
    return r->atoms[r->n-1].text!=NULL;
}
static bool pc_parse(const Knowledge*k,const char*q,PcRequest*r){
    EpTokens t=ep_tokens((EpSpan){q,q+strlen(q)});
    if(t.bad||t.n<6)return false;
    size_t a=0;if(ep_eq(&t,a,"and"))a++;
    if(a>=t.n||!pc_aux(t.w[a].k))return false;
    const char*aux=t.w[a].k;
    /* Bare disjunction can be a choice request. Only explicit either
       marks a Boolean disjunction. */
    r->any=ep_eq(&t,a+1,"either");
    if(r->any){
        /* Put the auxiliary back before the initial independently
           enumerated proposition; 'at least one' forms stay separate. */
        if(!ep_eq(&t,a+1,"either"))return false;
        a+=2;
    }
    size_t start=a;bool first=true;size_t joins=0;
    for(size_t j=a+1;j<=t.n;j++){
        bool end=j==t.n;
        if(!end){
            const char*w=t.w[j].k;
            if(EP_IS(w,"if","unless","whether","because","although","though","while","when","than","rather","instead","except")||ep_report(w))return false;
            if(!EP_IS(w,"and","or"))continue;
            if(strcmp(w,r->any?"or":"and"))return false;
        }
        if(start>=j)return false;
        bool explicit_aux=pc_aux(t.w[start].k);
        const char*implicit=!explicit_aux?aux:NULL;
        if(!first&&!explicit_aux&&!pc_independent(k,&t,start,j,aux))return false;
        if(first&&!explicit_aux&&!r->any)return false;
        if(first&&explicit_aux&&j-start<3)return false;
        if(!pc_emit(r,&t,start,j,implicit))return false;
        first=false;if(!end){joins++;start=j+1;}
    }
    return joins&&r->n>=2;
}
static bool pc_proof_add(ChatBuf*b,const char*s,const HmGraph*g){
    if(!s||!*s||!hm_source_valid(g->body,s))return false;
    if(b->s&&strstr(b->s,s))return true;
    return (!b->n||cb_add(b,"\n"))&&cb_add(b,s);
}
static bool pc_vote(Evidence*e,bool p,const HmGraph*g,int*value,ChatBuf*proof,bool*conflict){
    if(!e->n||!p)return true;
    for(size_t j=0;j<e->n;j++){
        const MdDecisionEvidence*x=e->e+j;
        int t=chat_equal(x->value,"一致")?1:chat_equal(x->value,"反証")?-1:0;
        if(!t||!hm_source_valid(g->body,x->document))continue;
        if(*value&&*value!=t){*conflict=true;return true;}
        *value=t;if(!pc_proof_add(proof,x->document,g))return false;
    }
    return true;
}
static bool pc_atom(const Knowledge*k,const HmGraph*g,PcAtom*a){
    HmRequests r={0};Evidence e={0};bool p=false,conf=false,ok=hm_retrieval_requests(k,a->text,&r);
    ChatBuf proof={0};int value=0;
    if(ok&&!r.n)ok=hm_request_docgraph(k,NULL,a->text,&r);
    if(ok&&!r.limited)ok=hm_nominal_requests(k,&r)&&hm_project_requests(k,g,&r,&e,&p,&conf);
    if(ok&&!conf)ok=pc_vote(&e,p,g,&value,&proof,&conf);
    hm_requests_free(&r);evidence_free(&e);
    typedef bool(*Op)(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
    static const Op ops[]={hm_semantic_flow_project,hm_polar_growth_project,hm_quantity_surface_project,hm_compare_surface_project,hm_logic_project,hm_conditional_project,hm_time_project,hm_frequency_project,hm_mental_growth_project};
    for(size_t j=0;j<sizeof ops/sizeof*ops&&ok&&!conf;j++){
        p=false;ok=ops[j](k,g,a->text,&e,&p);
        if(ok)ok=pc_vote(&e,p,g,&value,&proof,&conf);
        evidence_free(&e);
    }
    if(ok&&!conf&&value&&proof.n){a->truth=value;a->proof=cb_take(&proof);}
    free(proof.s);return ok;
}
bool hm_polar_compound_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    if(!k||!g||!q||!out||!polar||out->n||g->limited||strlen(q)>CHAT_TEXT_MAX||!chat_is_english(q))return true;
    *polar=false;PcRequest r={0};bool parsed=pc_parse(k,q,&r);
    if(!parsed){pc_free(&r);return true;}
    bool ok=true;int decisive=r.any?1:-1,other=-decisive;size_t proven=0;ChatBuf proof={0};
    for(size_t j=0;j<r.n&&ok;j++){
        ok=pc_atom(k,g,r.atoms+j);
        if(r.atoms[j].truth==decisive){
            ok=ok&&pc_proof_add(&proof,r.atoms[j].proof,g);
            if(ok)ok=evidence_add(out,decisive>0?"一致":"反証","提示資料（独立命題の論理合成）",proof.s,"hds-polar-compound-v2");
            if(ok)*polar=true;
            pc_free(&r);free(proof.s);return ok;
        }
        if(r.atoms[j].truth==other){proven++;ok=ok&&pc_proof_add(&proof,r.atoms[j].proof,g);}
    }
    if(ok&&proven==r.n){
        ok=evidence_add(out,other>0?"一致":"反証","提示資料（独立命題の論理合成）",proof.s,"hds-polar-compound-v2");
        if(ok)*polar=true;
    }
    pc_free(&r);free(proof.s);return ok;
}
