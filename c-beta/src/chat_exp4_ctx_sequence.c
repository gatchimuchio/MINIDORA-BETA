/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_ctx_private.h"

/* Narrative continuation uses an actually adopted event occurrence
 * and an explicit chronological transition, not arbitrary passage order. */
static size_t cxs_order(const NDWord*w,size_t n){
    if(n&&ND_IS(w[0].key,"then","next","afterward","afterwards","thereafter","subsequently"))return 1;
    if(n>=2&&!strcmp(w[0].key,"after")&&ND_IS(w[1].key,"that","this","it"))return 2;
    if(n>=3&&!strcmp(w[0].key,"following")&&!strcmp(w[1].key,"that")&&ND_IS(w[2].key,"event","action"))return 3;
    return 0;
}
static bool cxs_neighbor(NDSpan x,NDSpan y){
    unsigned nl=0;for(const char*p=x.z;p<y.a;p++)if(*p=='\n'&&++nl>1)return false;
    return true;
}
static NDSpan cxs_anchor(const Knowledge*k,const char*b,const ECPrior*prior){
    NDSpan s={0},target={0};const char*cur=prior->proof,*end=cur+strlen(cur);
    ECEntity actor=ec_question_actor(k,b,prior->question);
    NDWord old[EC_LIMIT];size_t m=nd_words(nd_question(nd_text(prior->question)),old,EC_LIMIT),a=ec_qaux(old,m);
    bool polar=nd_polar(prior->question);
    if(polar&&!ec2_yes(prior->answer))return target;
    while(nd_next_sentence(&cur,end,&s)){
        if(!cx_assertive(s)||(!polar&&!ec_literal(s,nd_text(prior->answer)))||(actor.valid&&!ec_literal(s,actor.text)))continue;
        NDWord w[EC_LIMIT];size_t n=nd_words(s,w,EC_LIMIT);
        bool action=false;
        if(actor.valid&&a<m&&ec_do(old[a].key)){
            size_t v=a+1;while(v<m&&old[v].s.z<=actor.text.z)v++;
            LexVerb verb={0};if(v<m&&ec_verb(k,old+v,LX_BASE,&verb)){
                if(chat_equal(verb.lemma,"do"))action=true;
                for(size_t j=0;j<n;j++){
                    LexVerb x={0};if(ec_verb(k,w+j,LX_BASE|LX_PAST|LX_THIRD|LX_PART,&x)&&chat_equal(x.lemma,verb.lemma))action=true;
                }
            }
        }else for(size_t j=1;j<n;j++)if(ec_verb(k,w+j,LX_PAST|LX_THIRD,NULL))action=true;
        if(!action)continue;
        if(target.a)return (NDSpan){0};
        target=s;
    }
    return target;
}
bool reading_exp4_ctx_sequence(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!cx_valid(k,b,i,q,out,p))return true;
    *p=false;NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT),a=cx_lead(w,n);
    if(n-a<3||strcmp(w[a].key,"what"))return true;
    bool before=ND_IS(w[n-1].key,"before","previously")||(n-a>=4&&!strcmp(w[n-2].key,"before")&&ND_IS(w[n-1].key,"that","this"));
    bool after=ND_IS(w[n-1].key,"next","afterward","afterwards","then")||(n-a>=4&&!strcmp(w[n-2].key,"after")&&ND_IS(w[n-1].key,"that","this"));
    if(!before&&!after)return true;
    bool happen=ND_IS(w[a+1].key,"happened","occurred");
    ECEntity actor={0};ECPrior prior=cx_recent(i,b);
    if(!prior.accepted)return true;
    if(happen){if(n-a>4)return true;}
    else{
        if(a+4>=n||!ec_do(w[a+1].key))return true;
        size_t stop=n-1;if(ND_IS(w[n-1].key,"that","this"))stop--;
        if(stop<=a+2||strcmp(w[stop-1].key,"do"))return true;
        if(stop-1==a+3&&ec_ref(w[a+2].key)>=1&&ec_ref(w[a+2].key)<=4){
            actor=ec_question_actor(k,b,prior.question);
            unsigned ref=ec_ref(w[a+2].key),gender=actor.valid?cx_gender(actor.text):0;
            if(!actor.valid||!ec2_compatible(actor.type,ref)||(gender&&gender!=ref))return true;
        }
        else if(ec_np(k,w,a+2,stop-1))actor=ec_entity(k,b,ec_words_span(w,a+2,stop-1),false);
        if(!actor.valid)return true;
    }
    NDSpan anchor=cxs_anchor(k,b,&prior);if(!anchor.a)return true;
    char*anchor_text=nd_slice(anchor);if(!anchor_text)return false;
    const char*hit=strstr(b,anchor_text);
    if(!hit||strstr(hit+strlen(anchor_text),anchor_text)){free(anchor_text);return true;}
    const char*cur=b,*end=b+strlen(b);NDSpan s,prev={0},center={0},candidate={0};
    while(nd_next_sentence(&cur,end,&s)){
        if(center.a){if(after&&cxs_neighbor(center,s))candidate=s;break;}
        if(s.a==hit&&s.z==hit+strlen(anchor_text)){
            center=s;
            if(before&&prev.a&&cxs_neighbor(prev,s))candidate=prev;
            if(before)break;
        }
        prev=s;
    }
    free(anchor_text);if(!center.a||!candidate.a||!cx_assertive(candidate))return true;
    NDWord nw[EC_LIMIT],cw[EC_LIMIT];size_t nn=nd_words(candidate,nw,EC_LIMIT),cn=nd_words(center,cw,EC_LIMIT);
    size_t lead=cxs_order(nw,nn);
    if((after&&!lead)||(before&&!cxs_order(cw,cn))||lead>=nn)return true;
    NDSpan value={0};size_t v=lead;
    if(!happen){
        while(v<nn&&v-lead<=12&&!ec_exact(ec_words_span(nw,lead,v+1),actor.text))v++;
        if(v>=nn||v+1>=nn)return true;
        v++;
        if(!ec_verb(k,nw+v,LX_PAST|LX_THIRD,NULL)&&!ec_be(nw[v].key))return true;
    }
    for(size_t j=v;j<nn;j++)if(ND_IS(nw[j].key,"or","if","unless","might","would","could"))return true;
    value=ec_words_span(nw,v,nn);
    char*vtext=nd_slice(value),*proof=nd_slice(before?(NDSpan){candidate.a,center.z}:(NDSpan){center.a,candidate.z});
    bool ok=vtext&&proof&&evidence_add(out,vtext,"採用事象に接続する明示順序",proof,"exp4-context-event-order-v1");
    free(vtext);free(proof);return ok;
}
