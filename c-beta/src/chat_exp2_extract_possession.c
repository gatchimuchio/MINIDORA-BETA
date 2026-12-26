/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_extract_private.h"

/* Possessor, possessed item, owner and association are different roles.
 * Explicit ownership may answer an owner query; transient carrying and
 * have-possession may not. Possessive syntax licenses "whose", not alone
 * a claim of legal ownership. */
typedef enum{PO_ASSOC,PO_HAVE,PO_OWN} PoKind;
typedef struct{NrxTokens t;NrxSpan anchor,qual;PoKind kind;bool who,past,whose;} PoQuery;
static bool po_parse(const Knowledge*k,const char*s,PoQuery*q){
    NrxTokens t=nrx_tokenize(s,s+strlen(s));if(t.overflow||t.n<2||!ex_safe_coord(&t,0,t.n))return false;q->t=t;
    if(nrx_eq(&t,0,"whose")){
        q->kind=PO_ASSOC;q->who=q->whose=true;size_t v=1;while(v<t.n&&!nrx_cop(t.w[v].k))v++;
        if(v==1){q->anchor=(NrxSpan){v+1,t.n};q->past=NRX_IS(t.w[v].k,"was","were");}
        else {q->anchor=(NrxSpan){1,v};if(v<t.n){q->past=NRX_IS(t.w[v].k,"was","were");q->qual=(NrxSpan){v+1,t.n};}}
        return ex_noun(k,&t,q->anchor);
    }
    bool who=nrx_eq(&t,0,"who"),what=nrx_eq(&t,0,"what");if(!who&&!what)return false;q->who=who;
    if(xp_possession(t.w[1].k)){
        q->anchor=(NrxSpan){2,t.n};q->past=NRX_IS(t.w[1].k,"had","owned","possessed","held","carried");
        q->kind=NRX_IS(t.w[1].k,"own","owns","owned","possess","possesses","possessed")?PO_OWN:PO_HAVE;
        return who&&ex_noun(k,&t,q->anchor);
    }
    if(nrx_do(t.w[1].k)&&t.n>=4){
        q->past=nrx_eq(&t,1,"did");
        if(who&&t.n>=5&&nrx_eq(&t,t.n-2,"belong")&&nrx_eq(&t,t.n-1,"to")){q->anchor=(NrxSpan){2,t.n-2};q->kind=PO_OWN;}
        else if(what&&xp_possession(t.w[t.n-1].k)){q->anchor=(NrxSpan){2,t.n-1};q->kind=NRX_IS(t.w[t.n-1].k,"own","possess")?PO_OWN:PO_HAVE;}
        else return false;
        return ex_noun(k,&t,q->anchor);
    }
    if(what&&t.n>=4&&NRX_IS(t.w[1].k,"belongs","belonged","belong")&&nrx_eq(&t,2,"to")){
        q->kind=PO_OWN;q->past=nrx_eq(&t,1,"belonged");q->anchor=(NrxSpan){3,t.n};return ex_noun(k,&t,q->anchor);
    }
    if(who&&t.n>=6&&nrx_cop(t.w[1].k)&&nrx_eq(&t,2,"the")&&nrx_eq(&t,3,"owner")&&nrx_eq(&t,4,"of")){
        q->kind=PO_OWN;q->past=NRX_IS(t.w[1].k,"was","were");q->anchor=(NrxSpan){5,t.n};return ex_noun(k,&t,q->anchor);
    }
    return false;
}
static bool po_accepts(PoKind ask,PoKind fact){
    if(ask==PO_ASSOC)return true;
    if(ask==PO_OWN)return fact==PO_OWN;
    return fact==PO_HAVE; /* ownership does not show current custody */
}
static void po_match(const Knowledge*k,const PoQuery*q,const NrxTokens*t,NrxSpan owner,NrxSpan item,PoKind fact,bool past,ExText x,NrxPick*p){
    if(!po_accepts(q->kind,fact)||(past!=q->past&&q->kind!=PO_ASSOC)||!ex_noun(k,t,owner)||!ex_noun(k,t,item)||ex_pronoun(t->w[owner.a].k)||ex_pronoun(t->w[item.a].k))return;
    NrxSpan anchor=q->who?item:owner;NrxSpan value=q->who?owner:item;
    if(xp_adjectival_prefix(k,t,anchor,q->anchor,&q->t))ex_add_span(p,t,value,x,false);
}
static bool po_qual(const NrxTokens*t,size_t after,const PoQuery*q){
    if(!ex_span(q->qual))return true;
    if(after>=t->n||!nrx_cop(t->w[after].k))return false;
    return xp_equal(t,(NrxSpan){after+1,t->n},&q->t,q->qual)&&q->past==NRX_IS(t->w[after].k,"was","were");
}
bool reading_exp2_extract_possession(const Knowledge*k,const char*body,const ReadIndex*i,const char*s,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!s||out->n)return true;*polar=false;PoQuery q={0};if(!po_parse(k,s,&q))return true;
    ExScan scan={body,body+strlen(body),false,false};ExText x;NrxPick p={0};
    while(!p.conflict&&!p.failed&&ex_next(&scan,&x)){
        NrxTokens t=nrx_tokenize(x.a,x.z);if(t.overflow||t.n<2)continue;
        for(size_t v=1;v<t.n;v++){
            const char*w=t.w[v].k;size_t l=v-1;while(l&&!ex_prev_boundary(&t,l,v))l--;
            size_t z=v+1;while(z<t.n&&!ex_join(t.w[z].k)&&!nrx_gap(&t,z,",;:()[]"))z++;
            if(!ex_safe_coord(&t,l,z))continue;
            if(xp_possession(w)&&v+1<z){
                if(ex_have(w)&&lexical_verb_known(k,t.w[v+1].k,LX_PART|LX_ING))continue;
                PoKind fact=NRX_IS(w,"own","owns","owned","possess","possesses","possessed")?PO_OWN:PO_HAVE;
                NrxSpan item=ex_object(&t,v+1,z);bool past=NRX_IS(w,"had","owned","possessed","held","carried");
                if(!ex_span(q.qual))po_match(k,&q,&t,(NrxSpan){l,v},item,fact,past,x,&p);
            }else if(NRX_IS(w,"belong","belongs","belonged")&&v+2<z&&nrx_eq(&t,v+1,"to")&&!ex_span(q.qual)){
                po_match(k,&q,&t,(NrxSpan){v+2,z},(NrxSpan){l,v},PO_OWN,ex_eq(w,"belonged"),x,&p);
            }else if(nrx_cop(w)&&v+4<z&&nrx_eq(&t,v+1,"the")&&nrx_eq(&t,v+2,"owner")&&nrx_eq(&t,v+3,"of")&&!ex_span(q.qual)){
                po_match(k,&q,&t,(NrxSpan){l,v},(NrxSpan){v+4,z},PO_OWN,NRX_IS(w,"was","were"),x,&p);
            }
        }
        /* Genitive assignment is accepted only for whose-association. The
         * token's possessive suffix is stripped from the literal answer,
         * not used as an ownership inference. */
        if(q.whose&&ex_safe_coord(&t,0,t.n)){
            for(size_t j=0;j<t.n;j++)if(xp_genitive(&t.w[j])){
                size_t a=j+1,z=a;while(z<t.n&&!nrx_aux(t.w[z].k)&&!ex_join(t.w[z].k)&&!nrx_prep(t.w[z].k)&&!(z>a&&nrx_finite(k,&t,z)))z++;
                if(a>=z||!xp_adjectival_prefix(k,&t,(NrxSpan){a,z},q.anchor,&q.t)||!po_qual(&t,z,&q))continue;
                size_t owner=j;while(owner&&t.w[owner-1].name&&!nrx_gap(&t,owner,",;:()[]"))owner--;
                if(ex_pronoun(t.w[owner].k))continue;
                const char*start=t.w[owner].a,*end=t.w[j].z-2;char*value=chat_slice(start,(size_t)(end-start));
                if(value){nrx_accept_value(&p,value,x.a,x.z);free(value);}else p.failed=true;
            }
            for(size_t j=1;j+1<t.n;j++)if(nrx_cop(t.w[j].k)&&xp_genitive(&t.w[j+1])&&j+2==t.n&&!ex_span(q.qual)&&xp_adjectival_prefix(k,&t,(NrxSpan){0,j},q.anchor,&q.t)){
                char*value=chat_slice(t.w[j+1].a,(size_t)(t.w[j+1].z-t.w[j+1].a-2));if(value){nrx_accept_value(&p,value,x.a,x.z);free(value);}else p.failed=true;
            }
        }
    }
    return nrx_finish(&p,out,"reading-expanded-possession-v2");
}
