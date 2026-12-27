/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_wh_private.h"

/* Causal connectors and event-role alignment are independent of mere
 * sentence similarity. Causation, purpose and a source's stated reason
 * are extracted in their own scope, including inverse causative syntax. */
typedef struct{NrxTokens query;NrxSpan subject,predicate;bool past;} W5Copular;
static bool w5c_copular(const Knowledge*k,const NrxTokens*t,W5Copular*c){
    if(t->n<4||!nrx_eq(t,0,"why")||!nrx_cop(t->w[1].k))return false;
    for(size_t j=3;j<t->n;j++)if(w4_nominal(k,t,(NrxSpan){2,j})&&!nrx_aux(t->w[j].k)&&!ex_modal(t->w[j].k)){
        LexSenses adj={0};
        bool predicate=nrx_prep(t->w[j].k)||ex_adverb(t->w[j].k)||NRX_IS(t->w[j].k,"afraid","upset","happy","sad","angry","worried","tired","cold","hot","hungry","thirsty","lost","late","early","alone","ready","safe","unsafe","broken","closed","open","asleep","awake")||
           (k->lexicon&&lexicon_senses(k->lexicon,t->w[j].k,LEX_EN,LEX_ADJ,&adj)&&adj.n&&!adj.limited);
        if(!predicate)continue;
        c->query=*t;c->subject=(NrxSpan){2,j};c->predicate=(NrxSpan){j,t->n};
        c->past=NRX_IS(t->w[1].k,"was","were");return true;
    }
    return false;
}
static NrxTokens w5c_part(const NrxTokens*t,size_t a,size_t z){
    NrxTokens view={0};if(a>=z||z>t->n)return view;
    view.n=z-a;for(size_t j=0;j<view.n;j++)view.w[j]=t->w[a+j];return view;
}
static bool w5c_predicate(const Knowledge*k,const NrxTokens*t,NrxSpan a,const NrxTokens*q,NrxSpan b){
    if(ex_span(a)&&ex_span(b)&&xp_equal(t,a,q,b))return true;
    if(a.z-a.a!=b.z-b.a||!ex_span(a))return false;
    for(size_t j=0;j<a.z-a.a;j++){
        const char*x=t->w[a.a+j].k,*y=q->w[b.a+j].k;
        if(ex_eq(x,y))continue;
        if(!k->lexicon||!lexicon_equivalent(k->lexicon,x,y,LEX_EN,LEX_ADJ))return false;
    }
    return true;
}
static bool w5c_cop_match(const Knowledge*k,const NrxTokens*t,const W5Copular*c){
    if(!ex_span(c->subject))return false;
    for(size_t j=1;j+1<t->n;j++)if(nrx_cop(t->w[j].k)&&NRX_IS(t->w[j].k,"was","were")==c->past&&
        w4_anchor(k,t,(NrxSpan){0,j},&c->query,c->subject)&&w5c_predicate(k,t,(NrxSpan){j+1,t->n},&c->query,c->predicate))return true;
    return false;
}
static bool w5c_verb(const Knowledge*k,const NrxTokens*t,size_t v,const ExQuery*r,char*actual){
    unsigned form=r->passive?LX_PART:r->progressive?LX_ING:r->forms;
    if(nrx_match(k,t,v,form,r->verb)){strcpy(actual,r->verb);return true;}
    if(!nrx_lemma(k,t,v,form,actual))return false;
    if((NRX_IS(r->verb,"begin","start")&&NRX_IS(actual,"begin","start"))||
        (NRX_IS(r->verb,"buy","purchase")&&NRX_IS(actual,"buy","purchase"))||
        (NRX_IS(r->verb,"leave","depart")&&NRX_IS(actual,"leave","depart"))||
        (NRX_IS(r->verb,"fix","repair")&&NRX_IS(actual,"fix","repair"))||
        (NRX_IS(r->verb,"assist","help","aid")&&NRX_IS(actual,"assist","help","aid")))return true;
    return w4_tensed(k,t,v,form,r->verb);
}
static bool w5c_effect(const Knowledge*k,const NrxTokens*t,size_t a,size_t z,const ExQuery*plans,size_t n,const W5Copular*c){
    NrxTokens view=w5c_part(t,a,z);if(view.n<2||!w4_asserted(&view))return false;
    if(w5c_cop_match(k,&view,c))return true;
    for(size_t j=0;j<n;j++){
        const ExQuery*r=plans+j;
        if(r->perfect||*r->modal||!ex_span(r->agent))continue;
        for(size_t v=1;v<view.n;v++){
            ExQuery tmp=*r;if(!w5c_verb(k,&view,v,r,tmp.verb))continue;
            tmp.agent=(NrxSpan){0};tmp.object=(NrxSpan){0};tmp.tail=(NrxSpan){0};
            ExMatch m={0};if(!ex_match(k,&tmp,&view,v,&m)||!w4_anchor(k,&view,m.actor,&r->t,r->agent)||
               !w4_anchor(k,&view,m.obj,&r->t,r->object))continue;
            if(ex_span(r->tail)){
                bool hit=false;
                for(size_t h=v+1;h+1<view.n;h++)if(nrx_eq(&view,h,r->t.w[r->tail.a].k)&&
                    w4_anchor(k,&view,w4_adjunct(k,&view,h+1,view.n),&r->t,(NrxSpan){r->tail.a+1,r->tail.z}))hit=true;
                if(!hit)continue;
            }
            return true;
        }
    }
    return false;
}
static bool w5c_reason(const NrxTokens*t,NrxSpan s){
    if(!ex_span(s)||s.z-s.a>48)return false;
    for(size_t j=s.a;j<s.z;j++)if(NRX_IS(t->w[j].k,"if","unless","possibly","perhaps","maybe","allegedly","reportedly","whether"))return false;
    return !nrx_det(t->w[s.z-1].k);
}
static size_t w5c_reason_end(const NrxTokens*t,size_t start){
    for(size_t j=start+1;j<t->n;j++)if(nrx_gap(t,j,";:")||
        (nrx_gap(t,j,",")&&NRX_IS(t->w[j].k,"but","yet","although","however","then","and")))return j;
    return t->n;
}
static size_t w5c_link(const Knowledge*k,const NrxTokens*t,size_t j,size_t z){
    if(j+1>=z)return 0;
    if(nrx_eq(t,j,"because"))return j+1+(nrx_eq(t,j+1,"of"));
    if(NRX_IS(t->w[j].k,"due","owing","thanks")&&nrx_eq(t,j+1,"to"))return j+2;
    if(nrx_eq(t,j,"out")&&nrx_eq(t,j+1,"of")&&j+2<z){
        /* Out of a room is spatial; out of fear is causal. */
        size_t a=j+2;while(a<z&&nrx_det(t->w[a].k))a++;
        if(a>=z)return 0;
        const char*m=t->w[a].k;
        if(NRX_IS(m,"fear","curiosity","kindness","love","duty","habit","respect","anger","gratitude","sympathy","necessity","desperation","concern","pride","jealousy","boredom","generosity","guilt","pity","shame","relief","excitement","frustration","loyalty","compassion","self-interest","revenge","spite","admiration","affection"))return j+2;
        LexClassResult r=LEX_UNOBSERVED;
        if(k->lexicon&&lexicon_classify(k->lexicon,m,"emotion",&r,NULL)&&r==LEX_CONFIRMED)return j+2;
        return 0;
    }
    if(nrx_eq(t,j,"in")&&nrx_eq(t,j+1,"response")&&nrx_eq(t,j+2,"to"))return j+3;
    if(NRX_IS(t->w[j].k,"prompted","motivated","driven","induced")&&nrx_eq(t,j+1,"by")&&nrx_gap(t,j,","))return j+2;
    if(nrx_eq(t,j,"on")&&nrx_eq(t,j+1,"account")&&nrx_eq(t,j+2,"of"))return j+3;
    if(j+3<z&&nrx_eq(t,j,"as")&&nrx_eq(t,j+1,"a")&&NRX_IS(t->w[j+2].k,"result","consequence")&&nrx_eq(t,j+3,"of"))return j+4;
    if(nrx_eq(t,j,"in")&&nrx_eq(t,j+1,"order")&&nrx_eq(t,j+2,"to"))return j+2;
    if(nrx_eq(t,j,"so")&&nrx_eq(t,j+1,"as")&&nrx_eq(t,j+2,"to"))return j+2;
    if(nrx_eq(t,j,"so")&&nrx_eq(t,j+1,"that"))return j+2;
    if(nrx_eq(t,j,"for")&&nrx_gap(t,j,",")){
        for(size_t v=j+2;v<z;v++)if(nrx_finite(k,t,v))return j+1;
    }
    return 0;
}
static void w5c_causative(const Knowledge*k,const NrxTokens*t,const ExQuery*plans,size_t n,ExText s,NrxPick*p){
    if(!w4_asserted(t)||t->n<5)return;
    for(size_t j=1;j+2<t->n;j++)if(NRX_IS(t->w[j].k,"prompted","forced","caused","induced","led","made","compelled","prompts","forces","causes","induces","leads","makes","compels")){
        NrxSpan reason={0,j};if(!w5c_reason(t,reason)||!w4_nominal(k,t,reason))continue;
        size_t v=j+2;while(v<t->n&&!nrx_eq(t,v,"to")&&!lexical_verb_known(k,t->w[v].k,LX_BASE))v++;
        /* 'made' takes bare infinitive; other causatives require to. */
        bool bare=NRX_IS(t->w[j].k,"made","makes");
        if(v>=t->n||(!bare&&!nrx_eq(t,v,"to")))continue;
        if(bare&&nrx_eq(t,v,"to"))continue;
        NrxSpan actor={j+1,v};
        if(!w4_nominal(k,t,actor))continue;
        if(!bare)v++;
        if(v>=t->n)continue;
        for(size_t y=0;y<n&&!p->conflict;y++){
            const ExQuery*r=plans+y;
            if(r->passive||r->progressive||r->perfect||*r->modal||!ex_span(r->agent)||!w4_anchor(k,t,actor,&r->t,r->agent))continue;
            bool past=NRX_IS(t->w[j].k,"prompted","forced","caused","induced","led","made","compelled");
            if(past!=((r->forms&LX_PAST)!=0)||!w4_tensed(k,t,v,LX_BASE,r->verb)||
                !w4_anchor(k,t,ex_object(t,v+1,t->n),&r->t,r->object))continue;
            if(ex_span(r->tail))continue;
            ex_add_span(p,t,reason,s,true);
        }
    }
}
static size_t w5c_discourse(const NrxTokens*t){
    if(t->n>3&&NRX_IS(t->w[0].k,"for")&&NRX_IS(t->w[1].k,"this","that")&&nrx_eq(t,2,"reason"))return 3;
    if(t->n>3&&NRX_IS(t->w[0].k,"this","that")&&nrx_eq(t,1,"is")&&nrx_eq(t,2,"why"))return 3;
    if(t->n>3&&nrx_eq(t,0,"as")&&nrx_eq(t,1,"a")&&nrx_eq(t,2,"consequence"))return 3;
    if(t->n>1&&NRX_IS(t->w[0].k,"therefore","consequently","hence","thus","accordingly"))return 1;
    return 0;
}
bool reading_exp5_wh_causal(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!b||!q||!out||!polar||out->n)return true;
    *polar=false;NrxTokens ask=nrx_tokenize(q,q+strlen(q));if(ask.overflow||ask.n<3||!nrx_eq(&ask,0,"why"))return true;
    ExQuery plans[EX_MAX_QUERY];size_t n=ex_queries(k,q,plans,EX_MAX_QUERY);W5Copular c={0};w5c_copular(k,&ask,&c);
    if(!n&&!ex_span(c.subject))return true;
    ExScan scan={b,b+strlen(b),false,false};ExText s,prior={0};NrxPick p={0};
    while(!p.conflict&&!p.failed&&ex_next(&scan,&s)){
        NrxTokens t=nrx_tokenize(s.a,s.z);if(t.overflow||t.n<2){prior=(ExText){0};continue;}
        if(t.n<4){prior=s;continue;}
        size_t d=w5c_discourse(&t);
        if(d&&prior.a&&prior.z&&s.a-prior.z<8&&w5c_effect(k,&t,d,t.n,plans,n,&c)){
            NrxTokens before=nrx_tokenize(prior.a,prior.z);
            if(w4_asserted(&before)&&w5c_reason(&before,(NrxSpan){0,before.n})){
                char*v=chat_slice(prior.a,(size_t)(prior.z-prior.a));if(v){nrx_accept_value(&p,v,prior.a,s.z);free(v);}else p.failed=true;
            }
        }
        for(size_t j=0;j<t.n&&!p.conflict;j++){
            size_t a=w5c_link(k,&t,j,t.n);if(!a||a>=t.n)continue;
            if(j>0){
                size_t z=w5c_reason_end(&t,a);
                if(w5c_effect(k,&t,0,j,plans,n,&c)&&w5c_reason(&t,(NrxSpan){a,z}))ex_add_span(&p,&t,(NrxSpan){a,z},s,true);
            }else{
                for(size_t z=a+1;z<t.n;z++)if(nrx_gap(&t,z,",")&&w5c_reason(&t,(NrxSpan){a,z})&&
                    w5c_effect(k,&t,z,t.n,plans,n,&c))ex_add_span(&p,&t,(NrxSpan){a,z},s,true);
            }
        }
        /* An explicit reason clause reorders the two relation slots. */
        if(t.n>=7&&nrx_eq(&t,0,"the")&&nrx_eq(&t,1,"reason")){
            size_t a=nrx_eq(&t,2,"why")?3:2;
            for(size_t j=a+2;j+1<t.n;j++)if(nrx_cop(t.w[j].k)&&w5c_effect(k,&t,a,j,plans,n,&c)){
                size_t z=j+1;if(nrx_eq(&t,z,"that"))z++;
                if(w5c_reason(&t,(NrxSpan){z,t.n}))ex_add_span(&p,&t,(NrxSpan){z,t.n},s,true);
                break;
            }
        }
        w5c_causative(k,&t,plans,n,s,&p);prior=s;
    }
    return nrx_finish(&p,out,"reading-expanded-wh-causal-v5");
}
