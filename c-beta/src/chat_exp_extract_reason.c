/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_extract_private.h"

/* Causal markers, purpose markers, and reverse discourse-result connectors
 * bind an explicitly aligned event to its source reason. Temporal succession
 * without a causal connector is never converted to causation. */
static bool er_marker(const NrxTokens*t,size_t j,size_t z,size_t*start){
    if(j>=z)return false;
    if(nrx_eq(t,j,"because")){*start=j+1;if(*start<z&&nrx_eq(t,*start,"of"))(*start)++;return *start<z;}
    if(j+2<z&&NRX_IS(t->w[j].k,"due","owing","thanks")&&NRX_IS(t->w[j+1].k,"to")){*start=j+2;return true;}
    if(j+3<z&&nrx_eq(t,j,"on")&&nrx_eq(t,j+1,"account")&&nrx_eq(t,j+2,"of")){*start=j+3;return true;}
    if(j+3<z&&nrx_eq(t,j,"as")&&nrx_eq(t,j+1,"a")&&nrx_eq(t,j+2,"result")&&nrx_eq(t,j+3,"of")){*start=j+4;return *start<z;}
    if(j+1<z&&nrx_eq(t,j,"since")&&!ex_timeword(t->w[j+1].k)){*start=j+1;return true;}
    return false;
}
static bool er_purpose(const Knowledge*k,const ExQuery*q,const NrxTokens*t,size_t j,size_t z,size_t*start){
    if(j+3<z&&nrx_eq(t,j,"in")&&nrx_eq(t,j+1,"order")&&nrx_eq(t,j+2,"to")){*start=j+2;return true;}
    if(j+3<z&&nrx_eq(t,j,"so")&&nrx_eq(t,j+1,"as")&&nrx_eq(t,j+2,"to")){*start=j+2;return true;}
    if(j+2<z&&nrx_eq(t,j,"so")&&nrx_eq(t,j+1,"that")){*start=j+2;return true;}
    if(j+1<z&&nrx_eq(t,j,"to")&&lexical_verb_known(k,t->w[j+1].k,LX_BASE)&&NRX_IS(q->verb,"buy","purchase","open","close","go","walk","run","travel","leave","arrive","visit","drive","fly","take","bring","carry","save","collect","gather","prepare","build","make","repair","fix","write","call","contact","return","stop","wait","study","practice","train","learn","move","come","work","search","look")){*start=j;return true;}
    return false;
}
static bool er_reason_span(const Knowledge*k,const NrxTokens*t,NrxSpan s,bool since){
    if(!ex_span(s)||s.z-s.a>48)return false;
    bool finite=false;for(size_t j=s.a;j<s.z;j++){
        const char*w=t->w[j].k;
        if(NRX_IS(w,"if","unless","whether","perhaps","maybe","or","nor"))return false;
        if(nrx_aux(w)||nrx_finite(k,t,j)||ex_modal(w))finite=true;
    }
    if(since&&(!finite||ex_time(t,s)))return false;
    return !nrx_det(t->w[s.z-1].k);
}
static size_t er_tail(const NrxTokens*t,size_t a,size_t z){
    for(size_t j=a;j<z;j++)if(j>a&&(NRX_IS(t->w[j].k,"although","whereas","but","yet","however")||nrx_gap(t,j,";")))return j;
    return z;
}
static bool er_discourse(const NrxTokens*t,size_t*a){
    if(t->n&&NRX_IS(t->w[0].k,"therefore","thus","consequently","hence","accordingly")){*a=1;return true;}
    if(t->n>3&&nrx_eq(t,0,"as")&&nrx_eq(t,1,"a")&&nrx_eq(t,2,"result")){*a=3;return true;}return false;
}
static bool er_cop_queries(const Knowledge*k,const char*q,ExQuery*out,size_t cap,size_t*n){
    NrxTokens t=nrx_tokenize(q,q+strlen(q));if(t.overflow||t.n<4||!nrx_eq(&t,0,"why")||!nrx_cop(t.w[1].k))return true;
    for(size_t j=3;j<t.n&&*n<cap;j++){
        NrxSpan a={2,j},o={j,t.n};
        if(!ex_noun(k,&t,a)||!ex_noun(k,&t,o)||lexical_verb_known(k,t.w[j].k,LX_PART|LX_ING))continue;
        ExQuery r={0};r.t=t;r.agent=a;r.object=o;r.gap=EX_MANNER;r.be=true;r.forms=NRX_IS(t.w[1].k,"was","were")?LX_PAST:LX_THIRD|LX_BASE;strcpy(r.verb,"be");out[(*n)++]=r;
    }return true;
}
bool reading_exp_extract_reason(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!q||out->n)return true;*polar=false;
    NrxTokens qt=nrx_tokenize(q,q+strlen(q));if(qt.overflow||qt.n<3||!nrx_eq(&qt,0,"why"))return true;
    ExQuery plan[EX_MAX_QUERY];size_t n=ex_queries(k,q,plan,EX_MAX_QUERY);er_cop_queries(k,q,plan,EX_MAX_QUERY,&n);if(!n)return true;
    ExScan scan={body,body+strlen(body),false,false};ExText x,prior={0};NrxPick p={0};
    while(!p.conflict&&!p.failed&&ex_next(&scan,&x)){
        NrxTokens t=nrx_tokenize(x.a,x.z);if(t.overflow||t.n<2){prior=x;continue;}
        for(size_t r=0;r<n&&!p.conflict;r++)for(size_t v=1;v<t.n&&!p.conflict;v++){
            ExMatch m={0};if(!ex_match(k,&plan[r],&t,v,&m))continue;
            size_t start=0;
            if(er_marker(&t,0,m.left,&start)&&start<m.left&&nrx_gap(&t,m.left,",")){
                NrxSpan reason={start,m.left};if(er_reason_span(k,&t,reason,nrx_eq(&t,0,"since")))ex_add_span(&p,&t,reason,x,true);
            }
            for(size_t j=v+1;j<t.n;j++){
                bool since=nrx_eq(&t,j,"since");
                bool reason=er_marker(&t,j,t.n,&start),purpose=!reason&&er_purpose(k,&plan[r],&t,j,t.n,&start);
                if(!reason&&!purpose)continue;
                /* The connector must be attached to the event's clause,
                   not a later independently named subject. */
                if(j>m.right&&!nrx_gap(&t,j,","))continue;
                size_t z=er_tail(&t,start,t.n);
                if(er_reason_span(k,&t,(NrxSpan){start,z},since))ex_add_span(&p,&t,(NrxSpan){start,z},x,true);
                break;
            }
            /* Explicit result connection to the preceding main clause. */
            size_t a=0;
            if(er_discourse(&t,&a)&&a<=m.actor.a&&prior.a&&prior.z&&prior.z<=x.a&&x.a-prior.z<8&&nrx_span_valid(prior.a,x.z)){
                NrxTokens pt=nrx_tokenize(prior.a,prior.z);
                if(!pt.overflow&&er_reason_span(k,&pt,(NrxSpan){0,pt.n},false)&&ex_safe_coord(&pt,0,pt.n)){
                    char*value=chat_slice(prior.a,(size_t)(prior.z-prior.a));if(value){nrx_accept_value(&p,value,prior.a,x.z);free(value);}else p.failed=true;
                }
            }
            /* Same-sentence "cause, so consequence". */
            if(m.actor.a>1&&nrx_eq(&t,m.actor.a-1,"so")&&nrx_gap(&t,m.actor.a-1,",")){
                NrxSpan s={0,m.actor.a-1};if(er_reason_span(k,&t,s,false))ex_add_span(&p,&t,s,x,true);
            }
        }
        prior=x;
    }
    return nrx_finish(&p,out,"reading-extended-reason-v1");
}
