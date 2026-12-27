/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_extract_private.h"

/* An explicitly requested indirect/root cause traverses a chain of
 * asserted causal edges with exact nominal endpoint identity. A direct
 * cause is not automatically an ultimate cause; multiple parents,
 * uncertain links, and cycles cause abstention. */
typedef struct{char*a,*b;ExText proof;} X3Edge;
static bool x3g_parse(const Knowledge*k,const char*q,NrxTokens*t,NrxSpan*anchor){
    *t=nrx_tokenize(q,q+strlen(q));if(t->overflow||t->n<4||!nrx_eq(t,0,"what"))return false;
    size_t a=0;
    if(NRX_IS(t->w[1].k,"ultimately","originally","indirectly")&&nrx_eq(t,2,"caused"))a=3;
    else if(t->n>=7&&NRX_IS(t->w[1].k,"was","is")&&nrx_eq(t,2,"the")&&NRX_IS(t->w[3].k,"root","ultimate","original","indirect")&&nrx_eq(t,4,"cause")&&nrx_eq(t,5,"of"))a=6;
    if(!a||!ex_noun(k,t,(NrxSpan){a,t->n})||ex_pronoun(t->w[a].k))return false;
    *anchor=(NrxSpan){a,t->n};return true;
}
static char*x3g_name(const Knowledge*k,const NrxTokens*t,NrxSpan s){
    if(!ex_noun(k,t,s)||ex_pronoun(t->w[s.a].k))return NULL;
    return nrx_slice(t,s);
}
static bool x3g_edge(const Knowledge*k,const NrxTokens*t,ExText p,X3Edge*e){
    if(t->overflow||t->n<3||!ex_safe_coord(t,0,t->n))return false;
    for(size_t j=0;j<t->n;j++)if(ex_unasserted(t->w[j].k)||ex_modal(t->w[j].k))return false;
    for(size_t j=1;j+1<t->n;j++){
        size_t z=j+1;
        if(NRX_IS(t->w[j].k,"caused","causes","triggered","triggers")){}
        else if(NRX_IS(t->w[j].k,"led","leads")&&nrx_eq(t,z,"to"))z++;
        else if(NRX_IS(t->w[j].k,"resulted","results")&&nrx_eq(t,z,"in"))z++;
        else continue;
        char*a=x3g_name(k,t,(NrxSpan){0,j}),*b=x3g_name(k,t,(NrxSpan){z,t->n});
        if(!a||!b){free(a);free(b);return false;}
        *e=(X3Edge){a,b,p};return true;
    }
    return false;
}
bool reading_exp3_extract_causalchain(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!q||out->n)return true;*polar=false;NrxTokens ask;NrxSpan target={0};
    if(!x3g_parse(k,q,&ask,&target))return true;
    char*anchor=nrx_slice(&ask,target);if(!anchor)return false;
    ExScan scan={body,body+strlen(body),false,false};ExText x,proof={0};X3Edge edges[64]={0};size_t n=0,depth=0;bool bad=false,seen[64]={0};const char*current=anchor;
    while(!bad&&ex_next(&scan,&x)){
        NrxTokens t=nrx_tokenize(x.a,x.z);X3Edge e={0};if(!x3g_edge(k,&t,x,&e))continue;
        if(n>=sizeof edges/sizeof*edges){free(e.a);free(e.b);bad=true;break;}
        edges[n++]=e;
    }
    while(!bad){
        size_t at=n;for(size_t j=0;j<n;j++)if(chat_equal(edges[j].b,current)){
            if(at!=n&&!chat_equal(edges[at].a,edges[j].a)){bad=true;break;}
            at=j;
        }
        if(bad||at==n)break;
        if(seen[at]||depth>=8){bad=true;break;}seen[at]=true;depth++;
        current=edges[at].a;ExText p=edges[at].proof;
        if(!proof.a||p.a<proof.a)proof.a=p.a;
        if(!proof.z||p.z>proof.z)proof.z=p.z;
    }
    NrxPick p={0};if(!bad&&depth>=2)nrx_accept_value(&p,current,proof.a,proof.z);
    for(size_t j=0;j<n;j++){free(edges[j].a);free(edges[j].b);}free(anchor);
    return nrx_finish(&p,out,"reading-expanded-causalchain-v3");
}
