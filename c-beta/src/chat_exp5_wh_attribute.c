/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_wh_private.h"

/* An explicit nominal field is a relation between the possessor, field
 * name, and value. The field grammar is open rather than a registry of
 * occupations, colors, dimensions, and other individual attributes. */
typedef struct{NrxSpan owner,field,type;bool who,past,genitive;} W5Field;
static bool w5a_field(const Knowledge*k,const NrxTokens*t,NrxSpan x){
    if(!w4_nominal(k,t,x)||x.z-x.a>8)return false;
    if(nrx_eq(t,x.a,"kind")||nrx_eq(t,x.a,"type")||nrx_eq(t,x.a,"sort"))return false;
    for(size_t j=x.a;j<x.z;j++)if(nrx_prep(t->w[j].k)||(nrx_finite(k,t,j)&&!t->w[j].name)){
        LexSenses n={0};
        if(!k->lexicon||!lexicon_senses(k->lexicon,t->w[j].k,LEX_EN,LEX_NOUN,&n)||!n.n||n.limited)return false;
    }
    return true;
}
static size_t w5a_gen(const NrxTokens*t,size_t j,size_t z){
    for(;j<z;j++)if(xp_genitive(t->w+j))return j+1;
    return 0;
}
static bool w5a_owner(const Knowledge*k,const NrxTokens*t,NrxSpan x,const NrxTokens*q,NrxSpan y,bool possessive){
    if(!ex_span(x)||!ex_span(y))return false;
    if(!possessive)return w4_anchor(k,t,x,q,y);
    NrxTokens copy=*t;
    size_t j=x.z-1,n=strlen(copy.w[j].k);
    if(n<3||strcmp(copy.w[j].k+n-2,"'s"))return false;
    copy.w[j].k[n-2]=0;copy.w[j].z-=2;
    return w4_anchor(k,&copy,x,q,y);
}
static bool w5a_parse(const Knowledge*k,NrxTokens*t,W5Field*r){
    if(t->overflow||t->n<4||!w4_asserted(t)||!NRX_IS(t->w[0].k,"who","what","which"))return false;
    r->who=nrx_eq(t,0,"who");
    size_t a=1;
    while(a<t->n&&!nrx_cop(t->w[a].k))a++;
    if(a>=t->n||a+2>=t->n)return false;
    if(a>1){if(r->who||!w5a_field(k,t,(NrxSpan){1,a}))return false;r->type=(NrxSpan){1,a};}
    r->past=NRX_IS(t->w[a].k,"was","were");a++;
    if(nrx_det(t->w[a].k))a++;
    size_t g=w5a_gen(t,a,t->n);
    if(g&&g<t->n){
        r->owner=(NrxSpan){a,g};r->field=(NrxSpan){g,t->n};
        size_t l=strlen(t->w[g-1].k);t->w[g-1].k[l-2]=0;t->w[g-1].z-=2;
        r->genitive=true;
        return w4_nominal(k,t,r->owner)&&w5a_field(k,t,r->field);
    }
    for(size_t j=a+1;j+1<t->n;j++)if(nrx_eq(t,j,"of")||nrx_eq(t,j,"for")){
        r->field=(NrxSpan){a,j};r->owner=(NrxSpan){j+1,t->n};
        return w4_nominal(k,t,r->owner)&&w5a_field(k,t,r->field);
    }
    return false;
}
static bool w5a_samefield(const Knowledge*k,const NrxTokens*t,NrxSpan a,const NrxTokens*q,NrxSpan b){
    if(!w5a_field(k,t,a))return false;
    a=nrx_strip(t,a);b=nrx_strip(q,b);
    if(a.z-a.a!=b.z-b.a)return false;
    for(size_t j=0;j<a.z-a.a;j++)if(!w4_equiv(k,t->w+a.a+j,q->w+b.a+j))return false;
    return true;
}
static bool w5a_tense(const NrxTokens*t,size_t j,const W5Field*r){
    return NRX_IS(t->w[j].k,"was","were","had","served","worked","included","contained") == r->past;
}
static size_t w5a_value_end(const Knowledge*k,const NrxTokens*t,size_t a){
    size_t z=a;
    while(z<t->n){
        if(z>a&&(nrx_gap(t,z,",;:()[]")||NRX_IS(t->w[z].k,"because","although","while","but","then","which","who","that")))break;
        if(z>a&&NRX_IS(t->w[z].k,"in","on","during","at","before","after")&&
           (t->w[z-1].name||(z+1<t->n&&ex_timeword(t->w[z+1].k))))break;
        if(z>a&&nrx_finite(k,t,z)&&!t->w[z].name&&!nrx_det(t->w[z-1].k)&&!ex_num(t->w[z-1].k)){
            LexSenses nouns={0},adj={0};if(!k->lexicon||
                !((lexicon_nominal_senses(k->lexicon,t->w[z].k,LEX_EN,&nouns)&&nouns.n&&!nouns.limited)||
                (lexicon_senses(k->lexicon,t->w[z].k,LEX_EN,LEX_ADJ,&adj)&&adj.n&&!adj.limited)))break;
        }
        z++;
    }
    return z;
}
static void w5a_emit(const Knowledge*k,const char*b,const NrxTokens*q,const W5Field*r,const NrxTokens*t,NrxSpan val,ExText s,NrxPick*p){
    if(!ex_span(val)||val.z-val.a>24||ex_pronoun(t->w[val.a].k))return;
    ExQuery type={0};type.t=*q;type.who=r->who;type.type=r->type;
    if((r->who||ex_span(r->type))&&!ex_type_match(k,t,val,&type,b,&s))return;
    ex_add_span(p,t,val,s,false);
}
static void w5a_scan(const Knowledge*k,const char*b,const NrxTokens*q,const W5Field*r,const NrxTokens*t,ExText s,NrxPick*p){
    if(!w4_asserted(t)||t->n<3)return;
    /* Field-of-owner / owner-genitive-field followed by a copular value. */
    for(size_t v=1;v+1<t->n&&!p->conflict;v++)if(nrx_cop(t->w[v].k)&&w5a_tense(t,v,r)){
        for(size_t j=1;j+1<v;j++)if(NRX_IS(t->w[j].k,"of","for")&&w5a_samefield(k,t,(NrxSpan){0,j},q,r->field)&&
            w5a_owner(k,t,(NrxSpan){j+1,v},q,r->owner,false))w5a_emit(k,b,q,r,t,(NrxSpan){v+1,w5a_value_end(k,t,v+1)},s,p);
        size_t g=w5a_gen(t,0,v);
        if(g&&g<v&&w5a_samefield(k,t,(NrxSpan){g,v},q,r->field)&&w5a_owner(k,t,(NrxSpan){0,g},q,r->owner,true)){
            w5a_emit(k,b,q,r,t,(NrxSpan){v+1,w5a_value_end(k,t,v+1)},s,p);
        }
        /* Reverse copular nominal: "Mira is the sister of Nina". */
        for(size_t j=v+2;j+1<t->n;j++)if(NRX_IS(t->w[j].k,"of","for")&&w5a_samefield(k,t,(NrxSpan){v+1,j},q,r->field)&&
            w5a_owner(k,t,(NrxSpan){j+1,w5a_value_end(k,t,j+1)},q,r->owner,false))w5a_emit(k,b,q,r,t,(NrxSpan){0,v},s,p);
        /* "Mira is Nina's sister". */
        g=w5a_gen(t,v+1,t->n);
        if(g&&g<t->n&&w5a_samefield(k,t,(NrxSpan){g,w5a_value_end(k,t,g)},q,r->field)&&
            w5a_owner(k,t,(NrxSpan){v+1,g},q,r->owner,true))w5a_emit(k,b,q,r,t,(NrxSpan){0,v},s,p);
    }
    /* Explicit object field of a subject, e.g. "Mira had a brother named
       Niko", "The bridge has a width of twelve metres". */
    for(size_t v=1;v+2<t->n&&!p->conflict;v++)if(NRX_IS(t->w[v].k,"has","have","had","includes","included","contains","contained")&&
        w5a_tense(t,v,r)&&w5a_owner(k,t,(NrxSpan){0,v},q,r->owner,false)){
        for(size_t j=v+2;j+1<t->n;j++)if(NRX_IS(t->w[j].k,"of","called","named")&&
           w5a_samefield(k,t,(NrxSpan){v+1,j},q,r->field)){
            w5a_emit(k,b,q,r,t,(NrxSpan){j+1,w5a_value_end(k,t,j+1)},s,p);
        }
    }
    /* Role phrase with a following name, explicitly set off by commas:
       "Mira's brother, Niko, repaired ..." */
    size_t g=w5a_gen(t,0,t->n);
    if(g&&g+1<t->n&&w5a_owner(k,t,(NrxSpan){0,g},q,r->owner,true)){
        for(size_t j=g+1;j+1<t->n;j++)if(nrx_gap(t,j,",")&&w5a_samefield(k,t,(NrxSpan){g,j},q,r->field)){
            size_t z=j+1;while(z<t->n&&t->w[z].name&&!nrx_gap(t,z,","))z++;
            if(z<t->n&&nrx_gap(t,z,",")&&ex_proper(t,(NrxSpan){j,z}))w5a_emit(k,b,q,r,t,(NrxSpan){j,z},s,p);
            break;
        }
    }
}
bool reading_exp5_wh_attribute(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!b||!q||!out||!polar||out->n)return true;
    *polar=false;NrxTokens ask=nrx_tokenize(q,q+strlen(q));W5Field r={0};
    if(!w5a_parse(k,&ask,&r))return true;
    ExScan scan={b,b+strlen(b),false,false};ExText s;NrxPick p={0};
    while(!p.conflict&&!p.failed&&ex_next(&scan,&s)){
        NrxTokens t=nrx_tokenize(s.a,s.z);w5a_scan(k,b,&ask,&r,&t,s,&p);
    }
    return nrx_finish(&p,out,"reading-expanded-wh-attribute-v5");
}
