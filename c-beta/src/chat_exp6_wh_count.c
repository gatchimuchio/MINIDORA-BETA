/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_wh_private.h"
#include "chat_hds_meaning.h"
bool hm_lists_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);

/* Count the already established set of explicit, distinct members. The
 * collection is not a word frequency; unbound or partial mentions and
 * plural bundles do not determine the number of individual members. */
bool reading_next_relation_lists(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static bool x6c_item(const Knowledge*k,const NrxTokens*t,NrxSpan x,bool types){
    if(!w4_nominal(k,t,x))return false;
    x=nrx_strip(t,x);if(!ex_span(x))return false;
    for(size_t j=x.a;j<x.z;j++){
        if(NRX_IS(t->w[j].k,"some","several","many","few","others","other","more","another","etc","various","multiple","unknown","both","all","including","among","such","example","examples")||ex_num(t->w[j].k))return false;
    }
    const NrxWord*h=t->w+x.z-1;
    if(!types&&!h->name&&lexical_nominal_plural(h->k))return false;
    return true;
}
static bool x6c_count(const Knowledge*k,const char*value,bool types,size_t*out){
    NrxTokens t=nrx_tokenize(value,value+strlen(value));if(t.overflow||!t.n)return false;
    size_t a=0,n=0;
    for(size_t j=0;j<=t.n;j++){
        bool and=j<t.n&&nrx_eq(&t,j,"and"),comma=j>a&&j<t.n&&nrx_gap(&t,j,",");
        if(j<t.n&&!and&&!comma)continue;
        if(j>a){
            if(!x6c_item(k,&t,(NrxSpan){a,j},types))return false;
            n++;
        }
        a=j+(and?1:0);
    }
    if(n<2||n>32)return false;
    *out=n;return true;
}
static bool x6c_related(const Knowledge*k,const NrxTokens*q,const NrxTokens*t,size_t type,size_t aux,size_t verb){
    if(t->overflow||t->n<2)return false;
    if(aux<q->n&&nrx_do(q->w[aux].k)){
        char base[80]={0};if(verb>=q->n||!nrx_lemma(k,q,verb,LX_BASE,base))return false;
        for(size_t j=1;j<t->n;j++)if(nrx_match(k,t,j,nrx_eq(q,aux,"did")?LX_PAST:LX_THIRD|LX_BASE,base)&&
            w4_anchor(k,t,(NrxSpan){0,j},q,(NrxSpan){aux+1,verb}))return true;
        return false;
    }
    /* Closed nominal set: same field head and explicitly the same owner,
       when a named owner was supplied. */
    for(size_t j=0;j<t->n;j++)if(w4_equiv(k,t->w+j,q->w+aux-1)){
        bool same=true;
        for(size_t z=aux+1;z<q->n;z++)if(!nrx_det(q->w[z].k)&&!nrx_prep(q->w[z].k)){
            bool hit=false;for(size_t h=0;h<t->n;h++)if(w4_equiv(k,t->w+h,q->w+z))hit=true;
            if(!hit)same=false;
        }
        if(same)return true;
    }
    (void)type;return false;
}
static bool x6c_coverage(const Knowledge*k,const char*b,const NrxTokens*q,size_t type,size_t aux,size_t verb,const char*proof){
    ExScan scan={b,b+strlen(b),false,false};ExText s,seen[32];size_t n=0;
    while(ex_next(&scan,&s)){
        NrxTokens t=nrx_tokenize(s.a,s.z);if(!x6c_related(k,q,&t,type,aux,verb))continue;
        if(n>=32)return false;
        for(size_t j=0;j<n;j++)if(s.z-s.a==seen[j].z-seen[j].a&&!memcmp(s.a,seen[j].a,(size_t)(s.z-s.a)))return false;
        seen[n++]=s;
        for(size_t j=0;j<t.n;j++)if(NRX_IS(t.w[j].k,"include","included","includes","including","some","several","many","few","others","etc","among","such","another","more","possibly","perhaps"))return false;
        char*line=chat_slice(s.a,(size_t)(s.z-s.a));if(!line)return false;
        bool observed=strstr(proof,line)!=NULL;free(line);
        if(!observed)return false; /* unparsed relevant event must not shrink the set */
    }
    return true;
}
static bool x6c_project(const Knowledge*k,const char*b,const ReadIndex*i,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    if(!k||!b||!q||!out||!polar||out->n)return true;
    *polar=false;NrxTokens t=nrx_tokenize(q,q+strlen(q));if(t.overflow||t.n<4||!nrx_eq(&t,0,"how")||!nrx_eq(&t,1,"many"))return true;
    bool types=t.n>5&&NRX_IS(t.w[2].k,"kinds","types","sorts")&&nrx_eq(&t,3,"of");size_t a=types?4:2,aux=a+1;
    while(aux<t.n&&!nrx_aux(t.w[aux].k))aux++;
    if(aux>=t.n||aux<=a)return true;
    size_t v=t.n-1;
    ChatBuf text={0};bool ok;
    if(nrx_cop(t.w[aux].k)){
        ok=cb_add(&text,"What ")&&nrx_append(&text,&t,(NrxSpan){aux,aux+1})&&cb_add(&text," the ")&&nrx_append(&text,&t,(NrxSpan){a,aux});
        if(ok&&aux+2<t.n&&NRX_IS(t.w[aux+1].k,"in","of"))ok=cb_add(&text," of ")&&cb_add(&text,t.w[aux+2].a);
        else if(ok&&aux+1<t.n)ok=cb_add(&text," ")&&cb_add(&text,t.w[aux+1].a);else if(ok)ok=cb_add(&text,"?");
    }else if(nrx_do(t.w[aux].k))ok=cb_add(&text,"What ")&&cb_add(&text,t.w[a].a);
    else return true;
    Evidence e={0};bool pol=false;
    if(ok)ok=g?hm_lists_project(k,g,text.s,&e,&pol):reading_next_relation_lists(k,b,i,text.s,&e,&pol);
    if(ok&&!pol&&e.n==1){
        size_t count=0;
        if(x6c_count(k,e.e[0].value,types,&count)&&x6c_coverage(k,b,&t,a,aux,v,e.e[0].document)){
            char n[32];snprintf(n,sizeof n,"%zu",count);
            ok=evidence_add(out,n,"同一意味役割の明示集合の要素数",e.e[0].document,g?"hds-role-count-v1":"reading-expanded-wh-count-v6");
        }
    }
    evidence_free(&e);free(text.s);return ok;
}

bool reading_exp6_wh_count(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    return x6c_project(k,b,i,NULL,q,out,polar);
}
bool hm_count_list_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    if(!g||!g->body||!polar)return false;
    *polar=false;if(g->limited)return true;
    return x6c_project(k,g->body,NULL,g,q,out,polar);
}
