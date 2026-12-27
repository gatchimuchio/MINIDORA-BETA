/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_extract_private.h"

/* Circumstantial query: identify the explicitly linked subordinate event
 * and then extract the requested role from the other clause. Before/after
 * inversion is allowed only when the same explicit edge is observed.
 * Sentence order alone never supplies a temporal premise. */
typedef enum{XC_FULL,XC_ACTION,XC_PROGRESS,XC_AFFECTED,XC_ROLE} XcKind;
typedef struct{NrxTokens t;NrxSpan anchor,actor;char link[16];XcKind kind;bool past;char*prefix;} XcQuery;
static bool xc_link(const char*s){return NRX_IS(s,"when","while","before","after","during");}
static bool xc_parse(const Knowledge*k,const char*q,XcQuery*r){
    NrxTokens t=nrx_tokenize(q,q+strlen(q));if(t.overflow||t.n<5||!ex_safe_coord(&t,0,t.n)||!NRX_IS(t.w[0].k,"what","who","where","which","how","when"))return false;
    size_t cut=2;while(cut<t.n&&!xc_link(t.w[cut].k))cut++;
    if(cut+1>=t.n)return false;
    r->t=t;r->anchor=(NrxSpan){cut+1,t.n};strcpy(r->link,t.w[cut].k);r->kind=XC_ROLE;
    if(nrx_eq(&t,0,"what")&&NRX_IS(t.w[1].k,"happened","happens")){
        r->past=nrx_eq(&t,1,"happened");
        if(cut==2)r->kind=XC_FULL;
        else if(cut>3&&nrx_eq(&t,2,"to")){r->kind=XC_AFFECTED;r->actor=(NrxSpan){3,cut};}
    }else if(nrx_eq(&t,0,"what")&&nrx_do(t.w[1].k)&&cut>3&&nrx_eq(&t,cut-1,"do")){r->kind=XC_ACTION;r->past=nrx_eq(&t,1,"did");r->actor=(NrxSpan){2,cut-1};}
    else if(nrx_eq(&t,0,"what")&&nrx_cop(t.w[1].k)&&cut>3&&nrx_eq(&t,cut-1,"doing")){r->kind=XC_PROGRESS;r->past=NRX_IS(t.w[1].k,"was","were");r->actor=(NrxSpan){2,cut-1};}
    if(r->kind!=XC_FULL&&r->kind!=XC_ROLE&&!ex_noun(k,&t,r->actor))return false;
    r->prefix=chat_slice(t.w[0].a,(size_t)(t.w[cut-1].z-t.w[0].a));return r->prefix!=NULL;
}
static bool xc_anchor_equal(const NrxTokens*t,NrxSpan a,const XcQuery*q){
    return xp_equal(t,a,&q->t,q->anchor);
}
static bool xc_opposite(const char*a,const char*b){return (ex_eq(a,"before")&&ex_eq(b,"after"))||(ex_eq(a,"after")&&ex_eq(b,"before"));}
static bool xc_concurrent(const char*a,const char*b){return ex_eq(a,b);/* do not infer after/before from overlap */}
/* A reporting/attitude complement can carry its own temporal adjunct.
 * Without an unambiguous matrix-attachment proof, do not lift that
 * relation to the report or treat the reported event as actual. This
 * applies symmetrically to the anchor side and the answer side. */
static bool xc_asserted_scope(const NrxTokens*t){
    for(size_t j=0;j<t->n;j++)if(ex_unasserted(t->w[j].k)||ex_modal(t->w[j].k))return false;
    return true;
}
static bool xc_event(const Knowledge*k,const NrxTokens*t,NrxSpan s){
    for(size_t j=s.a+1;j<s.z;j++)if(nrx_finite(k,t,j)||nrx_aux(t->w[j].k))return true;
    return false;
}
static bool xc_action(const Knowledge*k,const XcQuery*q,const NrxTokens*t,NrxSpan*value){
    for(size_t v=1;v<t->n;v++){
        NrxSpan actor={0,v};if(!ex_np_equal(t,actor,&q->t,q->actor))continue;
        unsigned forms=q->past?LX_PAST:LX_BASE|LX_THIRD;
        if(q->kind==XC_PROGRESS||q->kind==XC_AFFECTED){
            if(!nrx_cop(t->w[v].k)||q->past!=NRX_IS(t->w[v].k,"was","were"))continue;
            size_t j=v+1;while(j<t->n&&ex_adverb(t->w[j].k))j++;
            if(j>=t->n||!lexical_verb_known(k,t->w[j].k,q->kind==XC_PROGRESS?LX_ING:LX_PART))continue;
            *value=(NrxSpan){q->kind==XC_PROGRESS?v+1:v,t->n};return true;
        }
        if(!lexical_verb_known(k,t->w[v].k,forms))continue;
        *value=(NrxSpan){v,t->n};return true;
    }
    return false;
}
static void xc_extract(const Knowledge*k,const char*body,const XcQuery*q,const NrxTokens*t,NrxSpan target,ExText x,NrxPick*p){
    if(!ex_span(target)||!xc_event(k,t,target))return;
    const char*a=t->w[target.a].a,*z=t->w[target.z-1].z;NrxTokens c=nrx_tokenize(a,z);
    if(c.overflow||!ex_safe_coord(&c,0,c.n))return;
    if(q->kind==XC_FULL){ex_add_span(p,t,target,x,true);return;}
    if(q->kind!=XC_ROLE){NrxSpan v={0};if(xc_action(k,q,&c,&v))ex_add_span(p,&c,v,x,true);return;}
    ExQuery plans[EX_MAX_QUERY];size_t n=ex_queries(k,q->prefix,plans,EX_MAX_QUERY);
    for(size_t j=0;j<n&&!p->conflict;j++)for(size_t v=1;v<c.n&&!p->conflict;v++){
        ExQuery*r=plans+j;ExMatch m={0};if(!ex_match(k,r,&c,v,&m))continue;
        NrxSpan value={0};
        if(r->gap==EX_AGENT){
            if(r->passive&&ex_span(r->agent)){for(size_t z0=v+1;z0<m.right;z0++)if(nrx_eq(&c,z0,"by"))value=ex_preposition(&c,z0,m.right);}
            else value=m.actor;
        }else if(r->gap==EX_OBJECT)value=m.obj;
        else if(r->gap==EX_PREP){for(size_t z0=v+1;z0<m.right;z0++)if(ex_eq(c.w[z0].k,r->prep))value=ex_preposition(&c,z0,m.right);}
        else if(r->gap==EX_PLACE||r->gap==EX_TIME){
            for(size_t z0=v+1;z0<m.right;z0++)if(nrx_prep(c.w[z0].k)){
                NrxSpan w=ex_preposition(&c,z0,m.right);
                if(ex_span(w)&&ex_time(&c,w)==(r->gap==EX_TIME)){
                    if(ex_span(value)){value=(NrxSpan){0};break;}value=w;
                }
            }
        }
        if(ex_span(value)&&ex_type_match(k,&c,value,r,body,&x))ex_add_span(p,&c,value,x,false);
    }
}
bool reading_exp2_extract_circumstance(const Knowledge*k,const char*body,const ReadIndex*i,const char*question,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!question||out->n)return true;*polar=false;XcQuery q={0};if(!xc_parse(k,question,&q))return true;
    ExScan scan={body,body+strlen(body),false,false};ExText x;NrxPick p={0};
    while(!p.conflict&&!p.failed&&ex_next(&scan,&x)){
        NrxTokens t=nrx_tokenize(x.a,x.z);if(t.overflow||t.n<4||!ex_safe_coord(&t,0,t.n)||!xc_asserted_scope(&t))continue;
        for(size_t j=0;j+1<t.n;j++)if(xc_link(t.w[j].k)){
            NrxSpan main={0},sub={0};
            if(!j){size_t z=2;while(z<t.n&&!nrx_gap(&t,z,","))z++;if(z==t.n)continue;sub=(NrxSpan){1,z};main=(NrxSpan){z,t.n};}
            else {main=(NrxSpan){0,j};sub=(NrxSpan){j+1,t.n};}
            if(!xc_event(k,&t,main))continue;
            if(!nrx_eq(&t,j,"during")&&!xc_event(k,&t,sub))continue;
            if(xc_concurrent(q.link,t.w[j].k)&&xc_anchor_equal(&t,sub,&q))xc_extract(k,body,&q,&t,main,x,&p);
            else if(xc_opposite(q.link,t.w[j].k)&&xc_anchor_equal(&t,main,&q))xc_extract(k,body,&q,&t,sub,x,&p);
            break;
        }
    }
    free(q.prefix);return nrx_finish(&p,out,"reading-expanded-circumstance-v2");
}
