/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_extract_private.h"
#include "chat_hds_meaning.h"

/* Explicit coordinated action lists. An omitted coordinate subject
 * inherits the asserted agent of the preceding action only inside a
 * coordination, or a separately marked continuation with the same name. */
typedef enum{EA_ACTION,EA_PROGRESS,EA_AFFECTED} EaKind;
typedef struct{NrxTokens t;NrxSpan actor;EaKind kind;unsigned forms;size_t count;bool past;} EaQuery;
typedef struct{NrxSpan value;size_t n;bool marked;} EaList;
static size_t ea_count(const char*s){if(NRX_IS(s,"two","both","2"))return 2;if(NRX_IS(s,"three","3"))return 3;if(NRX_IS(s,"four","4"))return 4;if(NRX_IS(s,"five","5"))return 5;return 0;}
static bool ea_parse(const Knowledge*k,const char*q,EaQuery*r){
    NrxTokens t=nrx_tokenize(q,q+strlen(q));if(t.overflow||t.n<4||!nrx_eq(&t,0,"what")||!ex_safe_coord(&t,0,t.n))return false;r->t=t;size_t a=1;
    if(a+2<t.n&&(r->count=ea_count(t.w[a].k))){if(!NRX_IS(t.w[a+1].k,"things","actions","tasks","activities"))return false;a+=2;}
    else if(a+1<t.n&&NRX_IS(t.w[a].k,"things","actions","tasks","activities"))a++;
    if(a+2<t.n&&NRX_IS(t.w[a].k,"happened","happens")&&nrx_eq(&t,a+1,"to")){
        r->kind=EA_AFFECTED;r->past=nrx_eq(&t,a,"happened");r->actor=(NrxSpan){a+2,t.n};
    }else if(a+2<t.n&&nrx_do(t.w[a].k)&&nrx_eq(&t,t.n-1,"do")){
        r->kind=EA_ACTION;r->past=nrx_eq(&t,a,"did");r->actor=(NrxSpan){a+1,t.n-1};
    }else if(a+2<t.n&&nrx_cop(t.w[a].k)&&nrx_eq(&t,t.n-1,"doing")){
        r->kind=EA_PROGRESS;r->past=NRX_IS(t.w[a].k,"was","were");r->actor=(NrxSpan){a+1,t.n-1};
    }else return false;
    r->forms=r->past?LX_PAST:LX_BASE|LX_THIRD;return ex_noun(k,&t,r->actor)&&!ex_pronoun(t.w[r->actor.a].k);
}
static bool ea_change(const char*s){return NRX_IS(s,"fall","collapse","break","crack","burn","explode","sink","die","disappear","vanish","freeze","melt","recover","heal","arrive","leave","move","escape","return","rise","drop","shatter","fail","stop");}
static bool ea_verb(const Knowledge*k,const NrxTokens*t,size_t j,const EaQuery*q,bool first,size_t*after){
    if(j>=t->n)return false;
    size_t v=j;unsigned f=q->forms;
    if(q->kind==EA_PROGRESS||q->kind==EA_AFFECTED){
        if(nrx_cop(t->w[v].k)){if(q->past!=NRX_IS(t->w[v].k,"was","were"))return false;v++;}
        else if(first&&q->kind==EA_PROGRESS)return false;
        f=q->kind==EA_PROGRESS?LX_ING:LX_PART;
        if(v==j&&first&&q->kind==EA_AFFECTED){char base[80];if(!nrx_lemma(k,t,v,q->forms,base)||!ea_change(base))return false;*after=v+1;return true;}
    }
    while(v<t->n&&ex_adverb(t->w[v].k)&&!ex_risk(t->w[v].k))v++;
    if(v>=t->n||nrx_aux(t->w[v].k)||ex_modal(t->w[v].k)||!lexical_verb_known(k,t->w[v].k,f))return false;
    *after=v+1;return true;
}
static bool ea_coord(const NrxTokens*t,size_t j){return NRX_IS(t->w[j].k,"and","then")||nrx_gap(t,j,",");}
static bool ea_list(const Knowledge*k,const EaQuery*q,const NrxTokens*t,EaList*out){
    if(t->overflow||t->n<3||!ex_safe_coord(t,0,t->n))return false;
    size_t actorlen=q->actor.z-q->actor.a;
    for(size_t a=0;a<t->n;a++){
        if(a&&!nrx_gap(t,a,",;")&&!NRX_IS(t->w[a-1].k,"then","next","afterwards","subsequently","finally"))continue;
        size_t b=a+actorlen;if(b>=t->n||!ex_np_equal(t,(NrxSpan){a,b},&q->t,q->actor))continue;
        size_t first=b,after=0;if(!ea_verb(k,t,b,q,true,&after))continue;
        if(q->kind==EA_PROGRESS&&nrx_cop(t->w[first].k))first++;
        size_t n=1,end=t->n;
        for(size_t j=after;j<t->n;j++){
            if(NRX_IS(t->w[j].k,"because","although","while","when","whereas","but","yet","who","which","unless","if")){end=j;break;}
            if(!ea_coord(t,j))continue;
            size_t v=NRX_IS(t->w[j].k,"and","then")?j+1:j;
            while(v<t->n&&nrx_eq(t,v,"then"))v++;
            if(v>=t->n){end=j;break;}
            size_t m=v+actorlen;
            if(m<t->n&&ex_np_equal(t,(NrxSpan){v,m},&q->t,q->actor))v=m;
            size_t next=0;
            if(ea_verb(k,t,v,q,false,&next)){n++;j=next-1;continue;}
            /* A new named or pronominal subject does not inherit the
               previous actor. A coordinated nominal object stays inside. */
            if(t->w[v].name||ex_pronoun(t->w[v].k)||nrx_aux(t->w[v].k)){end=j;break;}
        }
        if(end<=first)return false;
        while(end>first&&NRX_IS(t->w[end-1].k,"and","then"))end--;
        out->value=(NrxSpan){first,end};out->n=n;out->marked=a>0&&NRX_IS(t->w[0].k,"then","next","afterwards","subsequently","finally");
        return ex_span(out->value);
    }
    return false;
}
bool reading_exp2_extract_actions(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!q||out->n)return true;*polar=false;EaQuery ask={0};if(!ea_parse(k,q,&ask))return true;
    ExScan scan={body,body+strlen(body),false,false};ExText x,prior={0};NrxPick p={0};char*prior_action=NULL;size_t prior_n=0;
    while(!p.conflict&&!p.failed&&ex_next(&scan,&x)){
        NrxTokens t=nrx_tokenize(x.a,x.z);EaList a={0};
        if(!ea_list(k,&ask,&t,&a)){free(prior_action);prior_action=NULL;prior=(ExText){0};prior_n=0;continue;}
        char*value=chat_slice(t.w[a.value.a].a,(size_t)(t.w[a.value.z-1].z-t.w[a.value.a].a));if(!value){p.failed=true;break;}
        if(a.marked&&prior_action&&prior.a&&prior.z<=x.a&&x.a-prior.z<8&&nrx_span_valid(prior.a,x.z)){
            if(!ask.count||ask.count==prior_n+a.n){ChatBuf b={0};if(cb_add(&b,prior_action)&&cb_add(&b," and ")&&cb_add(&b,value))nrx_accept_value(&p,b.s,prior.a,x.z);else p.failed=true;free(b.s);}
        }else if(a.n>=2&&(!ask.count||ask.count==a.n))nrx_accept_value(&p,value,x.a,x.z);
        free(prior_action);prior_action=value;prior=x;prior_n=a.n;
    }
    free(prior_action);return nrx_finish(&p,out,"reading-expanded-actions-v2");
}


/* The existing enumeration grammar supplies the requested count and
   action/participant relation to the common operation. */
bool hm_explicit_action_request(const Knowledge*k,const char*q,char**actor,
                                HmTime*time,unsigned*aspect,bool*affected,size_t*count){
    EaQuery a={0};*actor=NULL;*count=0;
    if(!ea_parse(k,q,&a)||!a.count)return true;
    *actor=chat_slice(a.t.w[a.actor.a].a,(size_t)(a.t.w[a.actor.z-1].z-a.t.w[a.actor.a].a));
    if(!*actor)return false;
    *count=a.count;*time=a.past?HM_PAST:HM_PRESENT;
    *aspect=a.kind==EA_PROGRESS?HM_PROGRESS:0u;*affected=a.kind==EA_AFFECTED;
    return true;
}
