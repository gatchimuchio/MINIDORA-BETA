/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_extract_private.h"

/* Copular, locative and existential subject gaps retain both the predicate
 * and the existence marker. "What was in X?" is not an action question. */
typedef struct{ExQuery q;NrxSpan pred;bool past,contain,reverse;} EpQuery;
static bool ep_parse(const Knowledge*k,const char*s,EpQuery*r){
    NrxTokens t=nrx_tokenize(s,s+strlen(s));if(t.overflow||t.n<3||!NRX_IS(t.w[0].k,"what","who","which"))return false;
    size_t a=1;while(a<t.n&&!nrx_cop(t.w[a].k)&&!nrx_do(t.w[a].k))a++;
    if(a>=t.n||a>8)return false;
    if(a>1){if(!NRX_IS(t.w[0].k,"what","which")||!ex_noun(k,&t,(NrxSpan){1,a}))return false;r->q.type=(NrxSpan){1,a};}
    r->q.t=t;r->q.who=nrx_eq(&t,0,"who");r->past=NRX_IS(t.w[a].k,"was","were","did");
    if(nrx_do(t.w[a].k)){
        if(!nrx_eq(&t,0,"what")||t.n<a+3||!NRX_IS(t.w[t.n-1].k,"contain","hold","include"))return false;
        NrxSpan x={a+1,t.n-1};if(!ex_noun(k,&t,x))return false;r->q.agent=x;r->contain=true;return true;
    }
    size_t p=a+1;if(p<t.n&&nrx_eq(&t,p,"there"))p++;
    if(p>=t.n)return false;
    r->pred=(NrxSpan){p,t.n};
    if(!xp_relation(&t,r->pred)||ex_pronoun(t.w[p].k))return false;
    if(!nrx_prep(t.w[p].k)&&!nrx_det(t.w[p].k)&&!NRX_IS(t.w[p].k,"next","available","present","missing","absent","ready","empty","full","open","closed","broken","lost","stuck","near","inside","outside","responsible","involved","awake","asleep","alive","dead")&&!ex_span(r->q.type)&&!lexical_verb_known(k,t.w[p].k,LX_ING|LX_PART))return false;
    for(size_t j=p;j<t.n;j++)if(nrx_aux(t.w[j].k))return false;
    r->reverse=r->q.who&&nrx_eq(&t,p,"the");return true;
}
static bool ep_inside(const char*s){return NRX_IS(s,"in","inside","within");}
static void ep_offer(const Knowledge*k,const char*body,const EpQuery*q,const NrxTokens*t,NrxSpan value,ExText x,NrxPick*p){
    if(!ex_span(value)||!ex_noun(k,t,value)||ex_pronoun(t->w[value.a].k))return;
    if(ex_type_match(k,t,value,&q->q,body,&x)){ex_add_span(p,t,value,x,false);return;}
    /* A small concrete noun class resolves ambiguous tool dictionary senses
       only for ordinary tool-head nouns, not names or compounds of other types. */
    NrxSpan cls=q->q.type;const NrxWord*head=t->w+value.z-1;
    if(cls.z==cls.a+1&&nrx_eq(&q->q.t,cls.a,"tool")&&!head->name&&
       NRX_IS(head->k,"wrench","spanner","screwdriver","pliers","chisel","mallet","clamp","hammer","trowel","file","hacksaw","saw")){
        if(!NRX_IS(head->k,"file","saw","clamp","hammer")||nrx_eq(&q->q.t,q->pred.a,"missing")||nrx_eq(&q->q.t,q->pred.a,"available"))ex_add_span(p,t,value,x,false);
    }
}
bool reading_exp2_extract_predicate(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!q||out->n)return true;*polar=false;EpQuery ask={0};if(!ep_parse(k,q,&ask))return true;
    ExScan scan={body,body+strlen(body),false,false};ExText x;NrxPick p={0};
    while(!p.conflict&&!p.failed&&ex_next(&scan,&x)){
        NrxTokens t=nrx_tokenize(x.a,x.z);if(t.overflow||t.n<3)continue;
        for(size_t v=1;v+1<t.n;v++){
            bool cop=nrx_cop(t.w[v].k),contain=NRX_IS(t.w[v].k,"contains","contained","contain","includes","included","include");
            if(!cop&&!contain)continue;
            if(ask.past!=NRX_IS(t.w[v].k,"was","were","contained","included"))continue;
            size_t l=v-1;while(l&&!ex_prev_boundary(&t,l,v))l--;
            size_t z=v+1;while(z<t.n&&!ex_join(t.w[z].k)&&!nrx_gap(&t,z,",;:()[]"))z++;
            if(z<=v+1||!ex_safe_coord(&t,l,z))continue;
            NrxSpan a={l,v},b={v+1,z};
            if(contain){
                if(ask.contain&&ex_np_equal(&t,a,&ask.q.t,ask.q.agent))ep_offer(k,body,&ask,&t,b,x,&p);
                else if(!ask.contain&&ep_inside(ask.q.t.w[ask.pred.a].k)&&ex_np_equal(&t,a,&ask.q.t,(NrxSpan){ask.pred.a+1,ask.pred.z}))ep_offer(k,body,&ask,&t,b,x,&p);
                continue;
            }
            if(a.z-a.a==1&&nrx_eq(&t,a.a,"there")){
                NrxSpan sub=ex_object(&t,b.a,b.z),pred={sub.z,b.z};if(!ex_span(sub)||!ex_span(pred))continue;
                if(ask.contain){if(ep_inside(t.w[pred.a].k)&&ex_np_equal(&t,(NrxSpan){pred.a+1,pred.z},&ask.q.t,ask.q.agent))ep_offer(k,body,&ask,&t,sub,x,&p);}
                else if(xp_equal(&t,pred,&ask.q.t,ask.pred))ep_offer(k,body,&ask,&t,sub,x,&p);
                continue;
            }
            if(ask.contain){if(ep_inside(t.w[b.a].k)&&ex_np_equal(&t,(NrxSpan){b.a+1,b.z},&ask.q.t,ask.q.agent))ep_offer(k,body,&ask,&t,a,x,&p);continue;}
            if(xp_equal(&t,b,&ask.q.t,ask.pred))ep_offer(k,body,&ask,&t,a,x,&p);
            if(ask.reverse&&xp_equal(&t,a,&ask.q.t,ask.pred))ep_offer(k,body,&ask,&t,b,x,&p);
        }
    }
    return nrx_finish(&p,out,"reading-expanded-predicate-v2");
}
