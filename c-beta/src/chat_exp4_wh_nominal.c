/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_wh_private.h"

/* Derivational roles turn a noun-denoted event into the same ordinary
 * grammatical coordinates. The finite inventory is lexical knowledge,
 * not a corpus-answer inventory. A title such as "author" licenses its
 * argument only with an explicit of-phrase or possessive. */
typedef struct{const char*verb,*agent,*event;} W4Derivation;
static const W4Derivation derive[]={
    {"write","writer","writing"},{"write","author","authorship"},
    {"compose","composer","composition"},{"invent","inventor","invention"},
    {"discover","discoverer","discovery"},{"design","designer","design"},
    {"construct","constructor","construction"},{"build","builder","construction"},
    {"create","creator","creation"},{"found","founder","foundation"},
    {"establish","founder","establishment"},{"direct","director","direction"},
    {"produce","producer","production"},{"manufacture","manufacturer","manufacture"},
    {"publish","publisher","publication"},{"edit","editor","editing"},
    {"translate","translator","translation"},{"illustrate","illustrator","illustration"},
    {"paint","painter","painting"},{"photograph","photographer","photography"},
    {"own","owner","ownership"},{"manage","manager","management"},
    {"operate","operator","operation"},{"lead","leader","leadership"},
    {"control","controller","control"},{"organize","organizer","organization"},
    {"organise","organiser","organisation"},{"teach","teacher","instruction"},
    {"train","trainer","training"},{"coach","coach","coaching"},
    {"sing","singer","singing"},{"perform","performer","performance"},
    {"interpret","interpreter","interpretation"},{"sponsor","sponsor","sponsorship"},
    {"support","supporter","support"},{"promote","promoter","promotion"},
    {"represent","representative","representation"},{"serve","servant","service"},
    {"preside","president","presidency"},{"govern","governor","government"},
    {"rule","ruler","rule"},{"inhabit","inhabitant","habitation"},
    {"occupy","occupant","occupation"},{"reside","resident","residence"},
    {"visit","visitor","visit"},{"explore","explorer","exploration"},
    {"travel","traveller","travel"},{"win","winner","victory"},
    {"purchase","purchaser","purchase"},{"buy","buyer","purchase"},
    {"sell","seller","sale"},{"receive","recipient","receipt"},
    {"donate","donor","donation"},{"lend","lender","loan"},
    {"borrow","borrower","borrowing"},{"invest","investor","investment"},
    {"deliver","deliverer","delivery"},{"send","sender","sending"},
    {"report","reporter","report"},{"inspect","inspector","inspection"},
    {"examine","examiner","examination"},{"investigate","investigator","investigation"},
    {"research","researcher","research"},{"observe","observer","observation"},
    {"collect","collector","collection"},{"repair","repairer","repair"},
    {"restore","restorer","restoration"},{"maintain","maintainer","maintenance"},
    {"assemble","assembler","assembly"},{"install","installer","installation"},
    {"develop","developer","development"},{"program","programmer","programming"},
    {"test","tester","testing"},{"evaluate","evaluator","evaluation"},
    {"review","reviewer","review"},{"criticize","critic","criticism"},
    {"judge","judge","judgement"},{"judge","judge","judgment"},
    {"select","selector","selection"},{"choose","chooser","choice"},
    {"protect","protector","protection"},{"defend","defender","defence"},
    {"defend","defender","defense"},{"attack","attacker","attack"},
    {"rescue","rescuer","rescue"},{"save","saviour","salvation"},
    {"destroy","destroyer","destruction"},{"demolish","demolisher","demolition"},
    {"remove","remover","removal"},{"replace","replacer","replacement"},
    {"approve","approver","approval"},{"authorize","authorizer","authorization"},
    {"certify","certifier","certification"},{"allocate","allocator","allocation"},
    {"fund","funder","funding"},{"finance","financier","financing"}
};

bool reading_exp4_wh_frames(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_extract_frame(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_relation_roles(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_extract_paraphrase(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static bool w4n_verbal(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*e){
    bool p=false;
    return reading_exp_extract_frame(k,body,i,q,e,&p)&&
           (e->n||reading_next_relation_roles(k,body,i,q,e,&p))&&
           (e->n||reading_exp2_extract_paraphrase(k,body,i,q,e,&p))&&
           (e->n||reading_exp4_wh_frames(k,body,i,q,e,&p));
}
static void w4n_merge(NrxPick*p,const char*body,const Evidence*e){
    for(size_t j=0;j<e->n;j++){
        const char*a=strstr(body,e->e[j].document);
        if(!a||!strstr(e->e[j].document,e->e[j].value)){p->conflict=true;return;}
        nrx_accept_value(p,e->e[j].value,a,a+strlen(e->e[j].document));
    }
}
static bool w4n_role_question(const Knowledge*k,const char*b,const ReadIndex*i,const NrxTokens*t,NrxPick*p){
    if(t->n<4||!NRX_IS(t->w[0].k,"who","what")||!nrx_cop(t->w[1].k))return true;
    size_t a=2;
    if(a<t->n&&nrx_eq(t,a,"the"))a++;
    /* Responsibility may be supervisory, not the observed agent.
       Do not infer a legal or organizational responsibility from action. */
    if(a+2<t->n&&nrx_eq(t,a+1,"of")){
        NrxSpan obj={a+2,t->n};
        if(!w4_nominal(k,t,obj))return true;
        for(size_t z=0;z<sizeof derive/sizeof *derive&&!p->conflict;z++){
            const W4Derivation*d=derive+z;
            if(!nrx_eq(t,a,d->agent))continue;
            char*v=NULL;unsigned f=NRX_IS(t->w[1].k,"was","were")?LX_PAST:LX_THIRD;
            if(!lexical_realize(k,d->verb,f,&v)||!v){free(v);continue;}
            ChatBuf q={0};Evidence e={0};
            bool ok=cb_add(&q,t->w[0].k)&&cb_add(&q," ")&&cb_add(&q,v)&&cb_add(&q," ")&&nrx_append(&q,t,obj)&&cb_add(&q,"?");
            if(ok)ok=w4n_verbal(k,b,i,q.s,&e);
            if(ok)w4n_merge(p,b,&e);
            evidence_free(&e);free(q.s);free(v);
            if(!ok)return false;
        }
        return true;
    }
    /* Explicit possessive title; not a free responsibility inference. */
    if(t->n<=a+1)return true;
    size_t end=t->n-1;const char*pos=t->w[end-1].k;size_t len=strlen(pos);
    if(len<3||strcmp(pos+len-2,"'s"))return true;
    for(size_t z=0;z<sizeof derive/sizeof *derive&&!p->conflict;z++){
        if(!nrx_eq(t,end,derive[z].agent))continue;
        char*v=NULL;unsigned f=NRX_IS(t->w[1].k,"was","were")?LX_PAST:LX_THIRD;
        if(!lexical_realize(k,derive[z].verb,f,&v)||!v){free(v);continue;}
        ChatBuf q={0};Evidence e={0};
        const char*first=t->w[a].a,*last=t->w[end-1].z-2;
        bool ok=last>first&&cb_add(&q,t->w[0].k)&&cb_add(&q," ")&&cb_add(&q,v)&&cb_add(&q," ")&&cb_addn(&q,first,(size_t)(last-first))&&cb_add(&q,"?");
        if(ok)ok=w4n_verbal(k,b,i,q.s,&e);
        if(ok)w4n_merge(p,b,&e);
        evidence_free(&e);free(q.s);free(v);if(!ok)return false;
    }
    return true;
}
/* Event-bearing nominal subjects may explicitly identify the agent using
 * a by-phrase. A bare title, a plan/claim/attempt, or an unknown actor is
 * not an observation that the event took place. */
static bool w4n_event_asserted(const NrxTokens*t,size_t j){
    if(j>=t->n)return false;
    if(nrx_cop(t->w[j].k))j++;
    if(j>=t->n)return false;
    return NRX_IS(t->w[j].k,"occurred","happened","completed","finished","succeeded","ended","performed","accomplished","caused","resulted")||
           (nrx_eq(t,j,"took")&&nrx_eq(t,j+1,"place"));
}
static void w4n_source(const Knowledge*k,const char*body,const ExQuery*r,const NrxTokens*t,ExText s,NrxPick*p){
    if(r->gap!=EX_AGENT||r->passive||!ex_span(r->object)||!w4_asserted(t)||t->n<4)return;
    for(size_t a=0;a+3<t->n&&a<10;a++){
        if(!nrx_eq(t,a+1,"of"))continue;
        for(size_t n=0;n<sizeof derive/sizeof *derive&&!p->conflict;n++){
            const W4Derivation*d=derive+n;
            if(!nrx_eq(t,a,d->event)||!ex_eq(r->verb,d->verb)||!nrx_match(k,&r->t,1,LX_PAST,d->verb))continue;
            size_t end=a+2;
            while(end<t->n&&!nrx_eq(t,end,"by")&&!nrx_finite(k,t,end)&&!nrx_gap(t,end,",;:"))end++;
            if(end<=a+2)continue;
            NrxSpan obj={a+2,end};if(!w4_anchor(k,t,obj,&r->t,r->object))continue;
            if(a==0||(a==1&&nrx_det(t->w[0].k))){
                if(!nrx_eq(t,end,"by")||end+2>=t->n)continue;
                size_t z=end+1;
                while(z<t->n&&!nrx_finite(k,t,z)&&!nrx_gap(t,z,",;:")&&!nrx_prep(t->w[z].k))z++;
                if(z<=end+1||!w4n_event_asserted(t,z))continue;
                NrxSpan agent={end+1,z};
                if(w4_nominal(k,t,agent))w4_offer(k,body,t,agent,r,s,p);
            }else {
                const char*poss=t->w[a-1].k;size_t l=strlen(poss);
                if(l<3||strcmp(poss+l-2,"'s")||!w4n_event_asserted(t,end))continue;
                NrxTokens actor=*t;actor.w[a-1].k[l-2]=0;actor.w[a-1].z-=2;
                NrxSpan agent={0,a};
                if(w4_nominal(k,&actor,agent))w4_offer(k,body,&actor,agent,r,s,p);
            }
        }
    }
}
bool reading_exp4_wh_nominal(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    if(!k||!b||!q||!out||!polar||out->n)return true;
    *polar=false;NrxTokens ask=nrx_tokenize(q,q+strlen(q));if(ask.overflow||!w4_asserted(&ask))return true;
    NrxPick p={0};bool ok=w4n_role_question(k,b,i,&ask,&p);
    ExQuery plans[EX_MAX_QUERY];size_t n=ex_queries(k,q,plans,EX_MAX_QUERY);
    ExScan scan={b,b+strlen(b),false,false};ExText s;
    while(ok&&!p.conflict&&!p.failed&&n&&ex_next(&scan,&s)){
        NrxTokens t=nrx_tokenize(s.a,s.z);
        for(size_t j=0;j<n&&!p.conflict;j++)w4n_source(k,b,plans+j,&t,s,&p);
    }
    if(!ok)p.failed=true;
    return nrx_finish(&p,out,"reading-expanded-wh-nominal-v4");
}
