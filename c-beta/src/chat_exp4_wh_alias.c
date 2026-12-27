/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_wh_private.h"

/* Explicit aliases are an identity relation, never merely a shared noun
 * class or lexical synonym. Query coordinates can cross the alias edge
 * while the observed entity, original answer and both premises survive. */
typedef struct{char*a,*b;ExText proof;} W4Alias;
bool reading_exp4_wh_frames(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp4_wh_complement(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp4_wh_event(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_extract_frame(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_extract_adjunct(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_extract_reason(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_relation_roles(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static bool w4a_named(const NrxTokens*t,NrxSpan x){
    if(!ex_span(x)||x.z-x.a>9)return false;
    bool name=false;
    for(size_t j=x.a;j<x.z;j++){
        if(ex_pronoun(t->w[j].k)||nrx_aux(t->w[j].k)||ex_risk(t->w[j].k))return false;
        if(t->w[j].name)name=true;
        else if(!NRX_IS(t->w[j].k,"a","an","the","of","for","and","de","da","van","von","al"))return false;
    }
    return name;
}
static size_t w4a_end(const NrxTokens*t,size_t a){
    size_t j=a;
    while(j<t->n&&w4a_named(t,(NrxSpan){a,j+1})&&!(j>a&&nrx_gap(t,j,",;:()[]")))j++;
    return j;
}
static bool w4a_acronym(const NrxTokens*t,NrxSpan a,NrxSpan b){
    if(b.z-b.a!=1||a.z-a.a<2)return false;
    const NrxWord*w=t->w+b.a;
    size_t n=(size_t)(w->z-w->a),j=0;if(n<2||n>12)return false;
    for(size_t k=a.a;k<a.z;k++){
        if(NRX_IS(t->w[k].k,"the","of","and","for","a","an"))continue;
        if(!t->w[k].name||j>=n||!isupper((unsigned char)w->a[j])||
          tolower((unsigned char)w->a[j])!=(unsigned char)t->w[k].k[0])return false;
        j++;
    }
    return j==n;
}
static bool w4a_extract(const Knowledge*k,const NrxTokens*t,ExText s,W4Alias*out){
    if(t->n<3||!w4_asserted(t))return true;
    NrxSpan left={0},right={0};
    for(size_t j=1;j<t->n;j++){
        size_t start=j;
        if(nrx_cop(t->w[j].k))j++;
        if(j<t->n&&nrx_eq(t,j,"also"))j++;
        size_t b=0;
        if(j+2<t->n&&nrx_eq(t,j,"known")&&nrx_eq(t,j+1,"as"))b=j+2;
        else if(j+1<t->n&&start<j&&NRX_IS(t->w[j].k,"called","named"))b=j+1;
        else if(j+1<t->n&&NRX_IS(t->w[j].k,"aka"))b=j+1;
        else if(j+2<t->n&&nrx_eq(t,j,"referred")&&nrx_eq(t,j+1,"to")&&nrx_eq(t,j+2,"as"))b=j+3;
        if(b){
            size_t z=w4a_end(t,b);
            if(w4a_named(t,(NrxSpan){0,start})&&w4a_named(t,(NrxSpan){b,z})&&
               (z==t->n||nrx_gap(t,z,",;:")||nrx_finite(k,t,z))){
                left=(NrxSpan){0,start};right=(NrxSpan){b,z};break;
            }
        }
        j=start;
        if(nrx_gap(t,j,"(")&&j+1<t->n&&nrx_gap(t,j+1,")")&&w4a_named(t,(NrxSpan){0,j})&&
           w4a_acronym(t,(NrxSpan){0,j},(NrxSpan){j,j+1})){
            left=(NrxSpan){0,j};right=(NrxSpan){j,j+1};break;
        }
        if(j+1==t->n&&nrx_gap(t,j,"(")&&t->w[j].z<s.z&&*t->w[j].z==')'&&w4a_named(t,(NrxSpan){0,j})&&
           w4a_acronym(t,(NrxSpan){0,j},(NrxSpan){j,j+1})){
            left=(NrxSpan){0,j};right=(NrxSpan){j,j+1};break;
        }
    }
    if(!ex_span(left)||!ex_span(right))return true;
    out->a=nrx_slice(t,left);out->b=nrx_slice(t,right);out->proof=s;
    if(!out->a||!out->b){free(out->a);free(out->b);*out=(W4Alias){0};return false;}
    if(chat_equal(out->a,out->b)){free(out->a);free(out->b);*out=(W4Alias){0};}
    return true;
}
typedef bool (*W4AliasProvider)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static bool w4a_resolve(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,const W4Alias*a,NrxPick*p){
    static const W4AliasProvider providers[]={reading_exp_extract_frame,reading_next_relation_roles,reading_exp_extract_adjunct,reading_exp_extract_reason,reading_exp4_wh_frames,reading_exp4_wh_complement,reading_exp4_wh_event};
    for(size_t j=0;j<sizeof providers/sizeof *providers&&!p->conflict;j++){
        Evidence e={0};bool polar=false;
        bool ok=providers[j](k,b,i,q,&e,&polar);
        if(ok&&!polar)for(size_t z=0;z<e.n;z++){
            const char*s=strstr(b,e.e[z].document);
            if(!s||!strstr(e.e[z].document,e.e[z].value))continue;
            const char*l=s<a->proof.a?s:a->proof.a,*r=s+strlen(e.e[z].document);
            if(r<a->proof.z)r=a->proof.z;
            if(strstr(e.e[z].document,e.e[z].value)&&nrx_span_valid(l,r))nrx_accept_value(p,e.e[z].value,l,r);
        }
        evidence_free(&e);if(!ok)return false;
    }
    return true;
}
static bool w4a_rewrite(const Knowledge*k,const char*b,const ReadIndex*i,const NrxTokens*q,const char*question,const W4Alias*a,const char*old,const char*new,NrxPick*p){
    NrxTokens x=nrx_tokenize(old,old+strlen(old));if(!x.n||x.overflow)return true;
    size_t found=q->n;
    for(size_t j=1;j+x.n<=q->n;j++)if(nrx_same(q,(NrxSpan){j,j+x.n},&x,(NrxSpan){0,x.n})){
        if(found<q->n)return true;
        found=j;
    }
    if(found==q->n)return true;
    /* A partial proper name inside a longer name is not the alias. */
    if((found>1&&q->w[found-1].name&&!nrx_det(q->w[found-1].k))||
       (found+x.n<q->n&&q->w[found+x.n].name))return true;
    ChatBuf t={0};bool ok=cb_addn(&t,question,(size_t)(q->w[found].a-question))&&cb_add(&t,new)&&cb_add(&t,q->w[found+x.n-1].z);
    bool before=p->value!=NULL;
    if(ok)ok=w4a_resolve(k,b,i,t.s,a,p);
    if(ok&&!before&&p->value&&!p->conflict)ok=w4a_resolve(k,b,i,question,a,p);
    free(t.s);return ok;
}
bool reading_exp4_wh_alias(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    if(!k||!b||!q||!out||!polar||out->n)return true;
    *polar=false;
    NrxTokens ask=nrx_tokenize(q,q+strlen(q));
    if(ask.overflow||ask.n<3||!NRX_IS(ask.w[0].k,"who","whom","what","where","when","how","why","which"))return true;
    if(w4_range(&ask,1,ask.n,"called")||w4_range(&ask,1,ask.n,"named")||w4_range(&ask,1,ask.n,"known")||w4_range(&ask,1,ask.n,"alias"))return true;
    W4Alias a[48]={0};size_t n=0;ExScan scan={b,b+strlen(b),false,false};ExText s;NrxPick p={0};bool ok=true;
    while(n<sizeof a/sizeof*a&&ok&&ex_next(&scan,&s)){
        NrxTokens t=nrx_tokenize(s.a,s.z);if(t.overflow)continue;
        ok=w4a_extract(k,&t,s,a+n);if(a[n].a&&a[n].b)n++;
    }
    if(n==sizeof a/sizeof*a)p.conflict=true;
    for(size_t j=0;j<n&&ok&&!p.conflict;j++){
        bool unique=true;
        for(size_t z=0;z<n&&unique;z++)if(z!=j&&(chat_equal(a[j].a,a[z].a)||chat_equal(a[j].a,a[z].b)||chat_equal(a[j].b,a[z].a)||chat_equal(a[j].b,a[z].b))){
            if(!((chat_equal(a[j].a,a[z].a)&&chat_equal(a[j].b,a[z].b))||
                 (chat_equal(a[j].a,a[z].b)&&chat_equal(a[j].b,a[z].a))))unique=false;
        }
        if(!unique)continue; /* no transitive alias assumption or homonym merging */
        ok=w4a_rewrite(k,b,i,&ask,q,a+j,a[j].a,a[j].b,&p);
        if(ok&&!p.conflict)ok=w4a_rewrite(k,b,i,&ask,q,a+j,a[j].b,a[j].a,&p);
    }
    for(size_t j=0;j<n;j++){free(a[j].a);free(a[j].b);}
    if(!ok)p.failed=true;
    return nrx_finish(&p,out,"reading-expanded-wh-alias-v4");
}
