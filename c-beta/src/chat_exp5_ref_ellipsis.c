/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp5_ref_private.h"

/* Source VP ellipsis preserves the antecedent predicate and arguments,
 * while the new auxiliary explicitly supplies tense/polarity. "So did"
 * and "neither did" are not free assumptions about other participants. */
typedef enum{R5E_NONE,R5E_DO,R5E_BE,R5E_HAVE,R5E_MODAL} R5EAux;
typedef struct{NDSpan actor;const char*aux;R5EAux kind;bool negative,inherit,positive_only,negative_only;}R5EAsk;
typedef struct{NDSpan actor,tail;char lemma[80];R5EAux kind;bool negative;unsigned tense;const char*modal;}R5EVP;
static R5EAux r5e_kind(const char*s){
    if(ND_IS(s,"do","does","did","don't","doesn't","didn't"))return R5E_DO;
    if(ND_IS(s,"am","is","are","was","were","isn't","aren't","wasn't","weren't"))return R5E_BE;
    if(ND_IS(s,"has","have","had","hasn't","haven't","hadn't"))return R5E_HAVE;
    if(ND_IS(s,"can","can't","cannot","will","won't","must","mustn't","should","shouldn't"))return R5E_MODAL;
    return R5E_NONE;
}
static bool r5e_neg(const char*s){return strstr(s,"n't")||!strcmp(s,"cannot");}
static unsigned r5e_tense(const char*s){
    if(ND_IS(s,"did","didn't","was","were","wasn't","weren't","had","hadn't"))return LX_PAST;
    if(ND_IS(s,"does","doesn't","is","isn't","has","hasn't"))return LX_THIRD;
    return LX_BASE;
}
static const char*r5e_positive(const char*s){
    if(!strcmp(s,"didn't"))return "did";
    if(!strcmp(s,"doesn't"))return "does";
    if(!strcmp(s,"don't"))return "do";
    if(!strcmp(s,"isn't"))return "is";
    if(!strcmp(s,"aren't"))return "are";
    if(!strcmp(s,"wasn't"))return "was";
    if(!strcmp(s,"weren't"))return "were";
    if(!strcmp(s,"hasn't"))return "has";
    if(!strcmp(s,"haven't"))return "have";
    if(!strcmp(s,"hadn't"))return "had";
    if(ND_IS(s,"can't","cannot"))return "can";
    if(!strcmp(s,"won't"))return "will";
    if(!strcmp(s,"mustn't"))return "must";
    if(!strcmp(s,"shouldn't"))return "should";
    return s;
}
static bool r5e_ask(const Knowledge*k,const NDWord*w,size_t n,R5EAsk*r){
    memset(r,0,sizeof*r);if(n<2||n>18)return false;
    size_t a=0,z=n,aux=n;
    if(ND_IS(w[a].key,"so","neither","nor")){
        if(n<3||!r5e_kind(w[a+1].key)||r5e_neg(w[a+1].key)||!ec_np(k,w,a+2,n))return false;
        *r=(R5EAsk){r5_span(w,a+2,n),w[a+1].key,r5e_kind(w[a+1].key),false,true,!strcmp(w[a].key,"so"),strcmp(w[a].key,"so")!=0};return true;
    }
    bool plus=false,minus=false;
    if(ND_IS(w[z-1].key,"too","also")){plus=true;z--;}
    else if(!strcmp(w[z-1].key,"either")){minus=true;z--;}
    else if(z>=3&&!strcmp(w[z-2].key,"as")&&!strcmp(w[z-1].key,"well")){plus=true;z-=2;}
    bool explicit_not=z&& !strcmp(w[z-1].key,"not");
    if(explicit_not)z--;
    if(z<=a+1)return false;
    aux=z-1;R5EAux kind=r5e_kind(w[aux].key);if(!kind)return false;
    if(aux>a+1&&!strcmp(w[aux-1].key,"also")){plus=true;z=aux-1;}else z=aux;
    if(!ec_np(k,w,a,z))return false;
    bool neg=explicit_not||r5e_neg(w[aux].key);
    if((plus&&neg)||(minus&&!neg)||(!plus&&!minus&&!neg))return false;
    *r=(R5EAsk){r5_span(w,a,z),w[aux].key,kind,neg,plus||minus,plus,minus};return true;
}
static bool r5e_vp(const Knowledge*k,NDSpan s,const NDWord*w,size_t n,R5EVP*r){
    memset(r,0,sizeof*r);
    if(!r5_assertive(s))return false;
    size_t a=0;while(a<n&&r5_order(w[a].key))a++;
    if(a+1>=n)return false;
    size_t v=a+1;for(;v<n&&v-a<=12;v++)if(ec_np(k,w,a,v)&&(r5e_kind(w[v].key)||r5_finite(k,w+v)))break;
    if(v>=n||v-a>12)return false;
    r->actor=r5_span(w,a,v);
    R5EAux aux=r5e_kind(w[v].key);size_t pred=v;
    if(aux){
        r->negative=r5e_neg(w[v].key);
        if(v+1<n&&!strcmp(w[v+1].key,"not")){r->negative=true;pred=v+2;}
        else pred=v+1;
        r->kind=aux;r->tense=r5e_tense(w[v].key);
        if(aux==R5E_MODAL)r->modal=r5e_positive(w[v].key);
        if(aux==R5E_BE||aux==R5E_HAVE||aux==R5E_MODAL){
            if(pred>=n)return false;
            r->tail=r5_span(w,pred,n);
        }else{
            LexVerb lex={0};if(pred>=n||!ec_verb(k,w+pred,LX_BASE,&lex))return false;
            snprintf(r->lemma,sizeof r->lemma,"%s",lex.lemma);r->tail=r5_span(w,pred+1,n);
        }
    }else{
        LexVerb lex={0};if(!ec_verb(k,w+v,LX_PAST|LX_THIRD|LX_BASE,&lex))return false;
        r->kind=R5E_DO;r->tense=(lex.forms&LX_PAST)?LX_PAST:(lex.forms&LX_THIRD)?LX_THIRD:LX_BASE;
        snprintf(r->lemma,sizeof r->lemma,"%s",lex.lemma);r->tail=r5_span(w,v+1,n);
    }
    for(size_t j=pred+1;j<n;j++)if(ec_ref(w[j].key)||ND_IS(w[j].key,"and","or","but","that","which","who","not","never","either","too","also"))return false;
    return true;
}
static bool r5e_make(const Knowledge*k,const R5EAsk*q,const R5EVP*v,ChatBuf*synthetic){
    if(q->kind!=v->kind)return true;
    unsigned tense=r5e_tense(q->aux);
    if((tense==LX_PAST)!=(v->tense==LX_PAST)&&q->kind!=R5E_MODAL)return true;
    if(q->kind==R5E_MODAL&&(!v->modal||strcmp(v->modal,r5e_positive(q->aux))))return true;
    if(q->positive_only&&v->negative)return true;
    if(q->negative_only&&!v->negative)return true;
    bool neg=q->negative_only||q->negative;
    bool ok=ec_add_name(synthetic,q->actor)&&cb_add(synthetic," ");
    if(q->kind==R5E_DO){
        if(neg)ok=ok&&cb_add(synthetic,r5e_positive(q->aux))&&cb_add(synthetic," not ")&&cb_add(synthetic,v->lemma);
        else{
            char*verb=NULL;
            if(!lexical_realize(k,v->lemma,tense,&verb)||!verb){free(verb);free(synthetic->s);*synthetic=(ChatBuf){0};return true;}
            ok=ok&&cb_add(synthetic,verb);free(verb);
        }
    }else{
        ok=ok&&cb_add(synthetic,r5e_positive(q->aux));
        if(neg)ok=ok&&cb_add(synthetic," not");
    }
    if(ok&&v->tail.a)ok=cb_add(synthetic," ")&&cb_addn(synthetic,v->tail.a,(size_t)(v->tail.z-v->tail.a));
    return ok&&cb_add(synthetic,".");
}
bool reading_exp5_ref_ellipsis(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!r5_valid(k,b,i,q,out,p))return true;
    *p=false;
    if(!chat_ascii_word_match(b,"too")&&!chat_ascii_word_match(b,"either")&&!chat_ascii_word_match(b,"so")&&!chat_ascii_word_match(b,"neither")&&!chat_ascii_word_match(b,"nor")&&!chat_ascii_word_match(b,"also")&&!strstr(b,"n't")&&!chat_ascii_word_match(b,"not")&&!strstr(b,"as well"))return true;
    const char*cur=b,*end=b+strlen(b);NDSpan s={0},prev={0};ErPick pick={0};bool ok=true;
    while(ok&&!pick.conflict&&nd_next_sentence(&cur,end,&s)){
        NDWord w[R5_WORDS];size_t n=nd_words(s,w,R5_WORDS);R5EAsk ell={0};
        if(prev.a&&r5_same_paragraph(prev,s)&&!nd_suffix(s,"?")&&!memchr(s.a,'"',(size_t)(s.z-s.a))&&r5e_ask(k,w,n,&ell)){
            NDWord old[R5_WORDS];size_t m=nd_words(prev,old,R5_WORDS);R5EVP vp={0};
            if(r5e_vp(k,prev,old,m,&vp)&&!ec_exact(vp.actor,ell.actor)){
                ChatBuf projected={0};ok=r5e_make(k,&ell,&vp,&projected);
                if(ok&&projected.s)ok=r5_project(k,b,q,projected.s,(NDSpan){prev.a,s.z},&pick,"exp5-source-vp-ellipsis-v1");
                free(projected.s);
            }
        }
        prev=s;
    }
    return er_finish(&pick,out,p,ok);
}
