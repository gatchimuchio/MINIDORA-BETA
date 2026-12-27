/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_wh_private.h"

/* Matrix predicate and the proposition it takes as its complement are
 * separate meaning coordinates. General WH projection retrieves an
 * asserted speech, cognition, plan, attempt or result without asserting
 * the embedded content. Tense, recipient, and complement marker are kept. */
typedef struct{const char*verb;unsigned allowed;} W4Complement;
enum{C4_THAT=1,C4_TO=2,C4_GERUND=4,C4_WH=8,C4_ABOUT=16,C4_RECEIVER=32};
static const W4Complement c4_verbs[]={
    {"agree",C4_THAT|C4_TO},{"accept",C4_THAT},{"acknowledge",C4_THAT|C4_GERUND},{"admit",C4_THAT|C4_GERUND},
    {"announce",C4_THAT},{"answer",C4_THAT|C4_WH},{"argue",C4_THAT|C4_ABOUT},{"arrange",C4_TO},
    {"ask",C4_TO|C4_WH|C4_ABOUT|C4_RECEIVER},{"assume",C4_THAT},{"attempt",C4_TO},{"avoid",C4_GERUND},
    {"begin",C4_TO|C4_GERUND},{"believe",C4_THAT},{"claim",C4_THAT|C4_TO},{"comment",C4_THAT|C4_ABOUT},
    {"complain",C4_THAT|C4_ABOUT},{"conclude",C4_THAT},{"confirm",C4_THAT|C4_WH},
    {"consider",C4_GERUND|C4_WH},{"continue",C4_TO|C4_GERUND},{"convince",C4_THAT|C4_TO|C4_RECEIVER},
    {"decide",C4_THAT|C4_TO|C4_WH},{"declare",C4_THAT},{"deny",C4_THAT|C4_GERUND},
    {"determine",C4_THAT|C4_TO|C4_WH},{"discover",C4_THAT|C4_WH},{"discuss",C4_WH},
    {"doubt",C4_THAT|C4_WH},{"dream",C4_ABOUT},{"expect",C4_THAT|C4_TO},
    {"explain",C4_THAT|C4_WH},{"fail",C4_TO},{"fear",C4_THAT|C4_GERUND},
    {"feel",C4_THAT},{"finish",C4_GERUND},{"forget",C4_TO|C4_THAT|C4_WH},
    {"guess",C4_THAT|C4_WH},{"hear",C4_THAT|C4_ABOUT},{"hesitate",C4_TO},
    {"hope",C4_THAT|C4_TO},{"imagine",C4_THAT|C4_GERUND},{"inform",C4_THAT|C4_RECEIVER},
    {"insist",C4_THAT},{"intend",C4_TO},{"invite",C4_TO|C4_RECEIVER},
    {"know",C4_THAT|C4_WH},{"learn",C4_THAT|C4_TO|C4_WH},{"manage",C4_TO},
    {"mention",C4_THAT|C4_GERUND},{"notice",C4_THAT|C4_WH},
    {"offer",C4_TO},{"order",C4_TO|C4_THAT|C4_RECEIVER},{"persuade",C4_TO|C4_RECEIVER},
    {"plan",C4_TO},{"prefer",C4_TO|C4_GERUND},{"prepare",C4_TO},{"pretend",C4_THAT|C4_TO},
    {"promise",C4_THAT|C4_TO},{"propose",C4_THAT|C4_TO|C4_GERUND},
    {"prove",C4_THAT},{"realize",C4_THAT|C4_WH},{"realise",C4_THAT|C4_WH},
    {"recall",C4_THAT|C4_GERUND|C4_WH},{"refuse",C4_TO},{"regret",C4_THAT|C4_GERUND},
    {"remember",C4_THAT|C4_TO|C4_GERUND|C4_WH},{"remind",C4_THAT|C4_TO|C4_RECEIVER},
    {"reply",C4_THAT},{"report",C4_THAT|C4_WH},{"request",C4_THAT|C4_TO|C4_RECEIVER},
    {"resolve",C4_TO},{"respond",C4_THAT},{"reveal",C4_THAT|C4_WH},{"say",C4_THAT|C4_WH},
    {"see",C4_THAT|C4_WH},{"seem",C4_TO},{"show",C4_THAT|C4_WH},
    {"start",C4_TO|C4_GERUND},{"state",C4_THAT},{"stop",C4_GERUND},
    {"suggest",C4_THAT|C4_GERUND},{"suspect",C4_THAT},{"swear",C4_THAT|C4_TO},
    {"tell",C4_THAT|C4_TO|C4_WH|C4_RECEIVER},{"think",C4_THAT|C4_ABOUT},
    {"threaten",C4_TO},{"try",C4_TO|C4_GERUND},{"urge",C4_TO|C4_RECEIVER},
    {"volunteer",C4_TO},{"vow",C4_TO},{"want",C4_TO},
    {"warn",C4_THAT|C4_TO|C4_ABOUT|C4_RECEIVER},{"wish",C4_THAT|C4_TO},
    {"wonder",C4_WH|C4_ABOUT},{"worry",C4_THAT|C4_ABOUT}
};
typedef struct{const W4Complement*v;NrxSpan actor,recip,content;unsigned form,tense,mark;bool who;} C4Query;
static unsigned c4_marker(const Knowledge*k,const NrxTokens*t,size_t j,unsigned allowed){
    if(j>=t->n)return 0;
    unsigned m=nrx_eq(t,j,"that")?C4_THAT:nrx_eq(t,j,"to")?C4_TO:
        NRX_IS(t->w[j].k,"whether","if","what","who","when","where","why","how")?C4_WH:
        nrx_eq(t,j,"about")?C4_ABOUT:lexical_verb_known(k,t->w[j].k,LX_ING)?C4_GERUND:0;
    if(j+1>=t->n&&m!=C4_GERUND)return 0;
    if(m==C4_TO&&!lexical_verb_known(k,t->w[j+1].k,LX_BASE))return 0;
    return m&allowed;
}
static bool c4_match(const Knowledge*k,const NrxTokens*t,size_t j,unsigned forms,const W4Complement*c){
    return nrx_match(k,t,j,forms,c->verb);
}
static bool c4_matrix(const NrxTokens*t,size_t end){
    for(size_t j=0;j<end;j++)if(ex_risk(t->w[j].k)||ex_modal(t->w[j].k)||ex_unasserted(t->w[j].k)||
        NRX_IS(t->w[j].k,"tried","attempted","failed","refused","allowed","managed","seemed","appeared","pretended","promised"))return false;
    return true;
}
static size_t c4_parse(const Knowledge*k,const NrxTokens*q,C4Query out[48]){
    if(q->overflow||q->n<3||!NRX_IS(q->w[0].k,"what","who","whom"))return 0;
    bool who=NRX_IS(q->w[0].k,"who","whom"),inversion=nrx_aux(q->w[1].k);
    if(!who&&!inversion)return 0;
    size_t n=0;
    for(size_t j=inversion?2:1;j<q->n&&n<48;j++){
        if(!inversion&&j!=1)break;
        NrxSpan actor={inversion?2:0,j};
        if(inversion&&(!w4_nominal(k,q,actor)||!c4_matrix(q,j)))continue;
        unsigned f=!inversion?LX_PAST|LX_THIRD|LX_BASE:nrx_do(q->w[1].k)?LX_BASE:
            nrx_cop(q->w[1].k)?LX_ING:LX_PART;
        unsigned tense=!inversion?0:NRX_IS(q->w[1].k,"did","was","were","had")?LX_PAST:LX_THIRD|LX_BASE;
        for(size_t z=0;z<sizeof c4_verbs/sizeof*c4_verbs&&n<48;z++){
            const W4Complement*c=c4_verbs+z;
            if(!c4_match(k,q,j,f,c))continue;
            unsigned form=f;
            if(!inversion)form=nrx_match(k,q,j,LX_PAST,c->verb)?LX_PAST:LX_THIRD|LX_BASE;
            if(inversion&&nrx_do(q->w[1].k))form=tense;
            C4Query r={c,actor,{0},{0},form,tense,0,who};
            size_t a=j+1,end=q->n;
            if(who){
                if(inversion)continue; /* recipient gap handled by separate role providers */
                size_t m=a;
                while(m<end&&!c4_marker(k,q,m,c->allowed))m++;
                if(m==end)continue;
                if(m>a){if(!(c->allowed&C4_RECEIVER)||!w4_nominal(k,q,(NrxSpan){a,m}))continue;r.recip=(NrxSpan){a,m};}
                r.mark=c4_marker(k,q,m,c->allowed);
                r.content=(NrxSpan){m+(r.mark==C4_THAT||r.mark==C4_TO||r.mark==C4_ABOUT),end};
                if(!ex_span(r.content))continue;
            }else{
                /* 'What did X want [Y] to do?', 'What was X thinking about?' */
                if(end>=a+2&&nrx_eq(q,end-2,"to")&&nrx_eq(q,end-1,"do")){
                    if(!(c->allowed&C4_TO))continue;
                    r.mark=C4_TO;end-=2;
                }else if(end>a&&nrx_eq(q,end-1,"about")){
                    if(!(c->allowed&C4_ABOUT))continue;
                    r.mark=C4_ABOUT;end--;
                }
                if(end>a){
                    if(!(c->allowed&C4_RECEIVER)||!w4_nominal(k,q,(NrxSpan){a,end}))continue;
                    r.recip=(NrxSpan){a,end};
                }
            }
            out[n++]=r;
        }
    }
    return n;
}
static void c4_source(const Knowledge*k,const NrxTokens*q,const NrxTokens*t,const C4Query*r,ExText s,NrxPick*p){
    if(t->overflow||t->n<3)return;
    for(size_t v=1;v+1<t->n&&!p->conflict;v++){
        if(t->w[v].name||!c4_match(k,t,v,r->form,r->v))continue;
        size_t end=v;
        while(end&&ex_adverb(t->w[end-1].k))end--;
        if(r->form==LX_ING||r->form==LX_PART){
            if(!end)continue;
            bool correct=r->form==LX_ING?nrx_cop(t->w[end-1].k):ex_have(t->w[end-1].k);
            bool past=NRX_IS(t->w[end-1].k,"was","were","had");
            if(!correct||past!=(r->tense==LX_PAST))continue;
            end--;
        }
        NrxSpan actor={0};
        if(!c4_matrix(t,v)||!w4_start(k,t,0,end,&actor))continue;
        if(!r->who&&!w4_anchor(k,t,actor,q,r->actor))continue;
        size_t a=v+1,m=a;
        while(m<t->n&&!c4_marker(k,t,m,r->v->allowed)){
            if(nrx_gap(t,m,",;:")||nrx_aux(t->w[m].k)||ex_join(t->w[m].k))break;
            m++;
        }
        if(m>=t->n)continue;
        unsigned mark=c4_marker(k,t,m,r->v->allowed);
        if(!mark||(r->mark&&mark!=r->mark))continue;
        NrxSpan recipient={a,m};
        if(m>a&&(!(r->v->allowed&C4_RECEIVER)||!w4_nominal(k,t,recipient)))continue;
        if(ex_span(r->recip)&&!w4_anchor(k,t,recipient,q,r->recip))continue;
        size_t start=m+(mark==C4_THAT||mark==C4_ABOUT||(mark==C4_TO&&r->mark==C4_TO));
        if(start>=t->n)continue;
        size_t z=t->n;
        for(size_t j=start+1;j<z;j++)if(nrx_gap(t,j,";:")||(nrx_gap(t,j,",")&&NRX_IS(t->w[j].k,"but","although","however","and","then","yet"))){z=j;break;}
        if(z<=start)continue;
        NrxSpan content={start,z};
        if(mark==C4_THAT){
            bool finite=false;
            for(size_t j=start+1;j<z;j++)if(nrx_finite(k,t,j)||ex_modal(t->w[j].k))finite=true;
            if(!finite)continue;
        }
        if(r->who){
            size_t first=m+(mark==C4_THAT||mark==C4_TO||mark==C4_ABOUT);
            if(!xp_equal(t,(NrxSpan){first,z},q,r->content))continue;
            ex_add_span(p,t,actor,s,false);
        }else {
            ex_add_span(p,t,content,s,true);
        }
    }
}
bool reading_exp4_wh_complement(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!b||!q||!out||!polar||out->n)return true;*polar=false;
    NrxTokens t=nrx_tokenize(q,q+strlen(q));C4Query plans[48]={0};size_t n=c4_parse(k,&t,plans);
    if(!n)return true;
    ExScan scan={b,b+strlen(b),false,false};ExText s;NrxPick p={0};
    while(!p.conflict&&!p.failed&&ex_next(&scan,&s)){
        NrxTokens x=nrx_tokenize(s.a,s.z);
        for(size_t j=0;j<n&&!p.conflict;j++)c4_source(k,&t,&x,plans+j,s,&p);
    }
    return nrx_finish(&p,out,"reading-expanded-wh-complement-v4");
}
