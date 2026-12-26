/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_context_private.h"

/* Relative event coordinates require an actual antecedent proof and a
   source-marked transition. Text adjacency alone does not imply time. */
typedef struct {bool valid,previous,generic,activity;size_t a,z;} ECARelative;
typedef struct {NDSpan source,actor,predicate;} ECAEvent;
static bool ecr_order_word(const char*s){return ND_IS(s,"then","next","afterward","afterwards","later","subsequently","thereafter","finally");}
static size_t ecr_skip_order(const NDWord*w,size_t n){
    if(!n)return 0;
    if(n>=2&&!strcmp(w[0].key,"after")&&ND_IS(w[1].key,"that","this"))return 2;
    if(n>=2&&!strcmp(w[0].key,"before")&&ND_IS(w[1].key,"that","this"))return 2;
    if(ND_IS(w[0].key,"earlier","previously"))return 1;
    if(ecr_order_word(w[0].key)){
        size_t z=1;
        if(n>=4&&!strcmp(w[1].key,"that")&&ND_IS(w[2].key,"day","morning","evening","night","afternoon"))z=3;
        if(n>=3&&ND_IS(w[1].key,"morning","day","night","evening")&&!strcmp(w[0].key,"next"))z=2;
        return z;
    }
    if(n>=2&&!strcmp(w[0].key,"and")&&ecr_order_word(w[1].key))return 2;
    return 0;
}
static bool ecr_forward(NDSpan s){
    NDWord w[EC_LIMIT];size_t n=nd_words(s,w,EC_LIMIT);
    if(!n||!ecr_skip_order(w,n))return false;
    return !ND_IS(w[0].key,"earlier","previously","before");
}
static bool ecr_backward(NDSpan s){
    NDWord w[EC_LIMIT];size_t n=nd_words(s,w,EC_LIMIT);
    return n&&ND_IS(w[0].key,"earlier","previously","before")&&ecr_skip_order(w,n);
}
static bool ecr_event(const Knowledge*k,NDSpan s,ECAEvent*out){
    NDWord w[EC_LIMIT];size_t n=nd_words(s,w,EC_LIMIT);if(!n)return false;size_t a=ecr_skip_order(w,n);
    if(!n||a+2>n||nd_suffix(s,"?"))return false;
    for(const char*j=s.a;j<s.z;j++)if(*j=='"'||*j=='?'||*j=='('||*j==')')return false;
    for(size_t j=a;j<n;j++)if(ND_IS(w[j].key,"if","unless","whether","might","could","would","perhaps","probably","allegedly","claimed","reported","not","never","said","thought","supposed"))return false;
    size_t v=n;
    for(size_t j=a+1;j<n&&j-a<=12;j++){
        if(!ec_np(k,w,a,j))continue;
        if(ec_be(w[j].key)||ec_verb(k,w+j,LX_PAST|LX_THIRD,NULL)){v=j;break;}
    }
    if(v==n)return false;
    out->source=s;out->actor=ec_words_span(w,a,v);out->predicate=ec_words_span(w,v,n);return true;
}
static ECARelative ecr_parse(const NDWord*w,size_t n){
    ECARelative x={0};size_t a=0,z=n;
    if(n&&ND_IS(w[0].key,"and","also"))a++;
    if(a>=n)return x;
    if((n-a==1&&!strcmp(w[a].key,"then"))||(n-a==2&&
       ((!strcmp(w[a].key,"then")&&!strcmp(w[a+1].key,"what"))||
        (!strcmp(w[a].key,"what")&&ND_IS(w[a+1].key,"next","afterwards"))))){
        x.valid=x.generic=true;return x;
    }
    if(n-a>=3&&ND_IS(w[n-2].key,"after","before")&&ND_IS(w[n-1].key,"that","this")){
        x.previous=!strcmp(w[n-2].key,"before");z=n-2;
    }else if(ecr_order_word(w[n-1].key)||!strcmp(w[n-1].key,"before")){
        z=n-1;x.previous=!strcmp(w[n-1].key,"before");
    }else return x;
    if(z<=a||!ec_wh(w[a].key))return x;
    if(z==a+2&&!strcmp(w[a].key,"what")&&ND_IS(w[a+1].key,"happened","came","occurred")){
        x.valid=x.generic=true;return x;
    }
    if(z<a+4)return x;
    x.valid=true;x.a=a;x.z=z;
    x.activity=!strcmp(w[a].key,"what")&&ec_do(w[a+1].key)&&!strcmp(w[z-1].key,"do");
    return x;
}
/* A proof coordinate must select exactly one source sentence.
 * A prior answer's surface string alone cannot select another occurrence. */
static bool ecr_anchor_sentence(const char*b,const ECPrior*p,NDSpan*out){
    NDSpan s={0},picked={0};const char*cur=b,*end=b+strlen(b);
    const char*f=strstr(b,p->proof);
    if(f&&strstr(f+1,p->proof))return false;
    if(f){
        const char*z=f+strlen(p->proof);
        while(nd_next_sentence(&cur,end,&s))if(s.a<=f&&s.z>=z){*out=s;return true;}
    }
    /* Multi-line evidence: select the sentence which both contains
       a complete proof line and the actual accepted answer. */
    if(!p->answer||chat_equal(p->answer,"yes")||chat_equal(p->answer,"no"))return false;
    cur=b;
    while(nd_next_sentence(&cur,end,&s)){
        if(!ec_literal(s,nd_text(p->answer)))continue;
        const char*a=p->proof;bool found=false;
        while(*a){
            const char*z=strchr(a,'\n');if(!z)z=a+strlen(a);
            NDSpan line=nd_trim((NDSpan){a,z});
            if(line.a<line.z&&(size_t)(s.z-s.a)>=(size_t)(line.z-line.a)){
                char*t=nd_slice(line),*src=nd_slice(s);found=t&&src&&strstr(src,t);free(t);free(src);
            }
            if(found||!*z)break;
            a=z+1;
        }
        if(!found)continue;
        if(picked.a)return false;
        picked=s;
    }
    if(!picked.a)return false;
    *out=picked;return true;
}
static bool ecr_paragraph(NDSpan a,NDSpan b){
    const char*p=a.z,*end=b.a;bool newline=false;
    for(;p<end;p++){
        if(*p=='\n'){if(newline)return false;newline=true;}
        else if(!isspace((unsigned char)*p))newline=false;
    }
    return true;
}
static bool ecr_neighbor(const char*b,NDSpan anchor,bool previous,NDSpan*out){
    NDSpan s={0},before={0};const char*cur=b,*end=b+strlen(b);
    while(nd_next_sentence(&cur,end,&s)){
        if(s.a==anchor.a&&s.z==anchor.z){
            if(previous){
                if(!before.a||!ecr_paragraph(before,anchor)||(!ecr_forward(anchor)&&!ecr_backward(before)))return false;
                *out=before;return true;
            }
            NDSpan after={0};
            if(!nd_next_sentence(&cur,end,&after)||!ecr_paragraph(anchor,after)||!ecr_forward(after))return false;
            *out=after;return true;
        }
        before=s;
    }
    return false;
}
static bool ecr_ref_actor(const Knowledge*k,const char*b,const ECPrior*p,NDSpan anchor,NDSpan*actor){
    ECEntity e={0};if(ec_accepted_entity(p,k,b,&e)&&e.type==EC_HUMAN){*actor=e.text;return true;}
    e=ec_question_actor(k,b,p->question);if(e.valid){*actor=e.text;return true;}
    ECAEvent old={0};if(ecr_event(k,anchor,&old)){*actor=old.actor;return true;}
    return false;
}
static bool ecr_activity_actor(const Knowledge*k,const char*b,const NDWord*w,ECARelative r,const ECPrior*p,NDSpan anchor,NDSpan*actor){
    size_t a=r.a+2,z=r.z-1;
    if(a>=z)return false;
    if(z-a==1&&ec_ref(w[a].key)&&ec_ref(w[a].key)<=4)return ecr_ref_actor(k,b,p,anchor,actor);
    if(!ec_np(k,w,a,z))return false;
    *actor=ec_words_span(w,a,z);return true;
}
static bool ecr_join_proofs(const char*b,NDSpan anchor,NDSpan target,ChatBuf*out){
    bool ok=ec_proof_append(out,anchor)&&ec_proof_append(out,target);
    return ok&&nd_proof_in(b,out->s);
}
bool reading_exp_context_anchor(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!ec_valid(k,b,i,q,out,p))return true;
    *p=false;NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT);
    ECARelative r=ecr_parse(w,n);if(!r.valid)return true;
    ECPrior prior=ec_prior(i,b);NDSpan anchor={0},target={0};
    if(!prior.accepted||!ecr_anchor_sentence(b,&prior,&anchor)||!ecr_neighbor(b,anchor,r.previous,&target))return true;
    ECAEvent event={0};if(!ecr_event(k,target,&event))return true;
    ChatBuf proof={0};bool ok=ecr_join_proofs(b,anchor,target,&proof);
    if(!ok){free(proof.s);return false;}
    if(r.generic||r.activity){
        NDSpan answer={event.actor.a,event.predicate.z};
        if(r.activity){
            NDSpan actor={0};
            if(!ecr_activity_actor(k,b,w,r,&prior,anchor,&actor)||!ec_exact(event.actor,actor)){free(proof.s);return true;}
            answer=event.predicate;
        }
        char*val=nd_slice(answer);
        ok=val&&evidence_add(out,val,"明示時系列の前後事象",proof.s,"exp-context-event-neighbor-v1");
        free(val);free(proof.s);return ok;
    }
    /* Remove only the relative adjunct, retain every literal argument.
       Rebind a single pronoun using the antecedent event. Read the adjacent
       event alone and attach both original source coordinates. */
    ChatBuf expanded={0};NDSpan actor={0};unsigned ref=0;const char*at=w[r.a].s.a;
    for(size_t j=r.a;j<r.z&&ok;j++)if(ec_ref(w[j].key)){
        unsigned kind=ec_ref(w[j].key);
        if(kind>4||ND_IS(w[j].key,"his","her","their","its")||(ref&&ref!=kind)){ok=false;break;}
        if(!ref&&!ecr_ref_actor(k,b,&prior,anchor,&actor)){ok=false;break;}
        ref=kind;
        ok=cb_addn(&expanded,at,(size_t)(w[j].s.a-at))&&ec_add_name(&expanded,actor);at=w[j].s.z;
    }
    if(!ok){free(expanded.s);free(proof.s);return true;}
    ok=cb_addn(&expanded,at,(size_t)(w[r.z-1].s.z-at))&&cb_add(&expanded,"?");
    char*scope=nd_slice(target);Evidence temp={0};bool pol=false;
    if(ok&&scope&& !nd_reference(expanded.s))ok=reading_registry_raw(k,scope,expanded.s,&temp,&pol);
    if(ok&&scope&&temp.n&&reading_raw_proof_valid(scope,&temp)){
        bool agree=true;for(size_t j=1;j<temp.n;j++)if(!ec_same_value(temp.e[0].value,temp.e[j].value))agree=false;
        if(agree){ok=evidence_add(out,temp.e[0].value,"明示時系列の前後事象",proof.s,"exp-context-event-query-v1");if(ok&&out->n)*p=pol;}
    }
    evidence_free(&temp);free(scope);free(expanded.s);free(proof.s);return ok;
}
