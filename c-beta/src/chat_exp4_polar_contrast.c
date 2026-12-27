/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_polar_private.h"

/* Contrastive replacement is not mere mention of alternatives.
 * Reconstruct the actual and explicitly excluded alternatives at the
 * same grammatical role; never negate a generalization of a narrower
 * rejected object. */
typedef struct{EpRange actor;size_t arg,verb;int time;bool copula,neg;char lemma[80];} R4Frame;
static bool r4_frame(const Knowledge*k,const EpTokens*t,size_t end,R4Frame*f){
    for(size_t v=1;v<end&&v<=10;v++){
        if(!p4_subject(t,(EpRange){0,v}))continue;
        size_t p=v;while(p<end&&p4_adv(t->w[p].k))p++;
        unsigned forms=LX_PAST|LX_THIRD|LX_BASE;
        if(p>=end)continue;
        P4Time tm=p4_aux(t->w[p].k);
        bool neg=false;char lemma[80]={0};
        if(tm.aspect==P4_COPULA){strcpy(lemma,"be");p++;}
        else if(tm.aspect==P4_SIMPLE){p++;forms=LX_BASE;}
        else if(tm.aspect)continue;
        if(p<end&&ep_eq(t,p,"not")){neg=true;p++;}
        if(p>=end)continue;
        if(strcmp(lemma,"be")){
            if(!ep_lemma(k,t->w[p].k,forms,NULL,lemma)||!p4_action_safe(lemma))continue;
            if(!tm.aspect){
                bool past=ep_lemma(k,t->w[p].k,LX_PAST,lemma,NULL);
                bool pres=ep_lemma(k,t->w[p].k,LX_THIRD|LX_BASE,lemma,NULL);
                if(past==pres)continue;
                tm=(P4Time){past?1:2,P4_SIMPLE,false};
            }
            p++;
        }
        if(p>end)continue;
        f->actor=(EpRange){0,v};f->arg=p;f->verb=v;f->time=tm.tense;
        f->copula=tm.aspect==P4_COPULA;f->neg=neg;strcpy(f->lemma,lemma);
        return true;
    }
    return false;
}
static bool r4_safe(const EpTokens*t){
    if(t->bad)return false;
    for(size_t j=0;j<t->n;j++){
        const char*s=t->w[j].k;
        if((p4_block(s)&&!EP_IS(s,"rather","instead"))||ep_report(s)||EP_IS(s,"if","unless","whether","or","nor","only","also","just","almost","although","because","which","who","that"))return false;
    }
    return true;
}
static bool r4_np(const EpTokens*t,EpRange r){
    if(r.a>=r.z)return false;
    /* The segment's first comma flag denotes the separation boundary;
       the noun phrase itself may contain no internal commas. */
    if(ep_prep(t->w[r.a].k)){r.a++;if(r.a>=r.z)return false;}
    return ep_np(t,r,false);
}
static bool r4_realize(const Knowledge*k,const EpTokens*t,const R4Frame*f,const char*verb,bool neg,EpRange arg,const char*prep,ChatBuf*b){
    if(!ep_range_add(b,t,f->actor)||!cb_add(b," "))return false;
    bool plural=lexical_nominal_plural(t->w[f->actor.z-1].k)&&!t->w[f->actor.z-1].name;
    if(!strcmp(verb,"be")){
        if(!cb_add(b,f->time==1?(plural?"were":"was"):(plural?"are":"is")))return false;
        if(neg&&!cb_add(b," not"))return false;
    }else if(neg){
        if(!cb_add(b,f->time==1?"did not ":(plural?"do not ":"does not "))||!cb_add(b,verb))return false;
    }else{
        char*surface=NULL;unsigned form=f->time==1?LX_PAST:plural?LX_BASE:LX_THIRD;
        if(!lexical_realize(k,verb,form,&surface)||!surface){free(surface);return false;}
        bool ok=cb_add(b,surface);free(surface);if(!ok)return false;
    }
    if(prep&&(!cb_add(b," ")||!cb_add(b,prep)))return false;
    return arg.a==arg.z||(cb_add(b," ")&&ep_range_add(b,t,arg));
}
static void r4_eval(const Knowledge*k,const EpTokens*t,const R4Frame*f,const char*v,bool neg,EpRange arg,const char*prep,const char*q,EpSpan s,EpPick*pick){
    ChatBuf b={0};if(r4_realize(k,t,f,v,neg,arg,prep,&b))p4_project(k,&b,q,s,pick);
    /* An unsupported irregular realization is an unresolved coordinate,
       not an assertion or request failure. */
    free(b.s);
}
static void r4_pair(const Knowledge*k,const EpTokens*t,const R4Frame*f,EpRange actual,EpRange excluded,const char*q,EpSpan proof,EpPick*pick){
    if(!r4_np(t,actual)||!r4_np(t,excluded))return;
    const char*prep=NULL;
    if(ep_prep(t->w[actual.a].k)){
        prep=t->w[actual.a++].k;
        if(ep_prep(t->w[excluded.a].k)){
            if(strcmp(prep,t->w[excluded.a].k))return;
            excluded.a++;
        }
    }else if(ep_prep(t->w[excluded.a].k))return;
    r4_eval(k,t,f,f->lemma,false,actual,prep,q,proof,pick);
    r4_eval(k,t,f,f->lemma,true,excluded,prep,q,proof,pick);
}
static void r4_source(const Knowledge*k,const EpTokens*t,const char*q,EpSpan s,EpPick*pick){
    if(t->n<5||!r4_safe(t))return;
    size_t marker=t->n,alt=t->n;int kind=0;
    for(size_t j=1;j<t->n;j++){
        if(ep_eq(t,j,"instead")&&ep_eq(t,j+1,"of")){marker=j;alt=j+2;kind=1;break;}
        if(ep_eq(t,j,"rather")&&ep_eq(t,j+1,"than")){marker=j;alt=j+2;kind=1;break;}
        if(ep_eq(t,j,"not")&&t->w[j].comma){marker=j;alt=j+1;kind=1;break;}
        if(ep_eq(t,j,"but")){marker=j;alt=j+1;kind=2;break;}
    }
    if(alt>=t->n)return;
    R4Frame f={0};
    if(!r4_frame(k,t,marker,&f))return;
    if(kind==2){
        if(f.neg&&f.arg<marker){r4_pair(k,t,&f,(EpRange){alt,t->n},(EpRange){f.arg,marker},q,s,pick);return;}
        if(!f.neg&&ep_eq(t,f.arg,"not")&&f.arg+1<marker){r4_pair(k,t,&f,(EpRange){alt,t->n},(EpRange){f.arg+1,marker},q,s,pick);return;}
        return;
    }
    if(f.neg)return;
    char alternative[80]={0};
    bool is_action=(ep_eq(t,marker,"instead")||ep_eq(t,marker,"rather"))&&
         ep_lemma(k,t->w[alt].k,LX_ING,NULL,alternative)&&p4_action_safe(alternative);
    if(is_action){
        if(alt+1<t->n&&!r4_np(t,(EpRange){alt+1,t->n}))return;
        if(f.arg<marker&&!r4_np(t,(EpRange){f.arg,marker}))return;
        ChatBuf b={0};if(ep_range_add(&b,t,(EpRange){0,marker}))p4_project(k,&b,q,s,pick);else pick->failed=true;free(b.s);
        r4_eval(k,t,&f,alternative,true,(EpRange){alt+1,t->n},NULL,q,s,pick);return;
    }
    if(f.arg<marker)r4_pair(k,t,&f,(EpRange){f.arg,marker},(EpRange){alt,t->n},q,s,pick);
}
bool reading_exp4_polar_contrast(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!p4_input(k,body,q,out,polar))return true;*polar=false;
    EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});if(qt.n<3||!p4_aux(qt.w[0].k).aspect)return true;
    const char*p=body;EpSpan s;EpPick pick={0};size_t count=0;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s))continue;
        EpTokens t=ep_tokens(s);r4_source(k,&t,q,s,&pick);
        if(pick.failed||pick.conflict)break;
    }
    if(pick.truth&&!pick.conflict&&!pick.failed){p=body;count=0;while(ep_sentence(&p,&s)&&++count<=1024)if(ep_clean(s))p4_original(k,s,q,&pick);}
    return ep_finish(&pick,out,polar,"提示資料（選択・対比における明示的排他）","reading-exp4-polar-contrast-v1");
}
