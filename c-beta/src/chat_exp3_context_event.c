/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_context_private.h"

/* Re-open an adopted event's different coordinate using explicit event
   descriptions, without choosing another occurrence of the same action. */
typedef enum {ECE_NONE,ECE_WHY,ECE_PURPOSE,ECE_WHEN,ECE_WHERE,ECE_HOW,ECE_AGENT,ECE_OBJECT} ECEWant;
static ECEWant ece_request(const NDWord*w,size_t n){
    bool anaphor=false;for(size_t j=0;j<n;j++)if(ND_IS(w[j].key,"that","this","it"))anaphor=true;
    if(!anaphor||n<3)return ECE_NONE;
    size_t a=ND_IS(w[0].key,"and","also")?1:0;
    if(a+2>=n)return ECE_NONE;
    if(a+5<n&&ND_IS(w[a].key,"what","which")&&ec_be(w[a+1].key)&&!strcmp(w[a+2].key,"the")&&ND_IS(w[a+4].key,"for","of")&&ND_IS(w[a+5].key,"that","this","it")){
        const char*s=w[a+3].key;
        if(ND_IS(s,"reason","cause","motive")&&n<=a+10)return ECE_WHY;
        if(!strcmp(s,"purpose")&&n<=a+10)return ECE_PURPOSE;
        if(ND_IS(s,"time","date")&&n<=a+10)return ECE_WHEN;
        if(ND_IS(s,"location","place")&&n<=a+10)return ECE_WHERE;
        if(ND_IS(s,"method","means","way")&&n<=a+10)return ECE_HOW;
        if(ND_IS(s,"object","target")&&n<=a+9)return ECE_OBJECT;
    }
    if(ND_IS(w[a].key,"for","at","in","by","on")&&ND_IS(w[a+1].key,"what","which")){
        const char*s=w[a+2].key;
        if(!strcmp(s,"reason"))return ECE_WHY;
        if(!strcmp(s,"purpose"))return ECE_PURPOSE;
        if(ND_IS(s,"time","date"))return ECE_WHEN;
        if(ND_IS(s,"place","location"))return ECE_WHERE;
        if(ND_IS(s,"means","method","way"))return ECE_HOW;
    }
    if(!strcmp(w[a].key,"who")&&ND_IS(w[a+1].key,"did","performed","carried")){
        if(n==a+3&&ND_IS(w[a+2].key,"that","this","it"))return ECE_AGENT;
        if(n<=a+6&&ND_IS(w[a+2].key,"that","this"))return ECE_AGENT;
    }
    if(ND_IS(w[a].key,"what")&&ec_be(w[a+1].key)&&ND_IS(w[a+2].key,"used")&&n<=a+8)return ECE_HOW;
    return ECE_NONE;
}
typedef struct {ECEntity actor;NDSpan aux,predicate,verb;bool object_gap;} ECEFrame;
static ECEFrame ece_frame(const Knowledge*k,const char*b,const ECPrior*p){
    ECEFrame f={0};NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(p->question)),w,EC_LIMIT),a=ec_qaux(w,n);
    if(n<3||a>=n||!ec_do(w[a].key))return f;
    ECEntity actor=ec_question_actor(k,b,p->question);
    if(!actor.valid||!ec_literal(nd_text(p->proof),actor.text))return f;
    size_t v=a+1;while(v<n&&w[v].s.z<=actor.text.z)v++;
    if(v>=n||!ec_verb(k,w+v,LX_BASE,NULL))return f;
    bool wh=ec_wh(w[0].key);
    if(!wh&&!ec2_yes(p->answer))return f;
    if(wh&&!ec_literal(nd_text(p->proof),nd_text(p->answer)))return f;
    bool gap=ND_IS(w[0].key,"what","who","whom","which")&&v+1==n;
    if(ND_IS(w[0].key,"what","who","whom","which")&&!gap)return f;
    if(gap){NDWord x[EC_LIMIT];size_t m=nd_words(nd_question(nd_text(p->answer)),x,EC_LIMIT);if(!m||!ec_np(k,x,0,m))return f;}
    f=(ECEFrame){actor,w[a].s,ec_words_span(w,v,n),w[v].s,gap};return f;
}
static bool ece_explicit_adjunct(const Knowledge*k,const char*b,const ECPrior*p,ECEFrame f,ECEWant want,Evidence*out){
    NDSpan s={0},value={0};const char*cur=p->proof,*end=cur+strlen(cur);
    char*base=nd_slice(f.verb);if(!base)return false;
    while(nd_next_sentence(&cur,end,&s)){
        NDWord w[EC_LIMIT];size_t n=nd_words(s,w,EC_LIMIT),v=n;
        for(size_t j=1;j<n;j++)if(ec_exact(ec_words_span(w,0,j),f.actor.text)){
            LexVerb l={0};if(ec_verb(k,w+j,LX_BASE|LX_PAST|LX_THIRD,&l)&&chat_equal(base,l.lemma)){v=j;break;}
        }
        if(v==n||nd_suffix(s,"?")||(!ec2_yes(p->answer)&&!ec_literal(s,nd_text(p->answer))))continue;
        if(!f.object_gap){
            NDWord pred[EC_LIMIT];size_t pn=nd_words(f.predicate,pred,EC_LIMIT);
            if(pn>1&&!ec_literal(s,ec_words_span(pred,1,pn)))continue;
        }
        bool blocked=false;
        for(size_t j=0;j<n;j++)if(ND_IS(w[j].key,"said","claimed","if","unless","might","probably","not","never","or","but"))blocked=true;
        if(blocked)continue;
        for(size_t j=v+1;j+1<n;j++){
            if(want==ECE_PURPOSE){
                if(j+3<n&&!strcmp(w[j].key,"in")&&!strcmp(w[j+1].key,"order")&&!strcmp(w[j+2].key,"to"))j++;
                else if(j+3<n&&!strcmp(w[j].key,"so")&&!strcmp(w[j+1].key,"as")&&!strcmp(w[j+2].key,"to"))j++;
                else if(j+2<n&&!strcmp(w[j].key,"so")&&!strcmp(w[j+1].key,"that"))j++;
                else if(j+1<n&&!strcmp(w[j].key,"to")&&ec_verb(k,w+j+1,LX_BASE,NULL))j--;
                else continue;
            }else if(want==ECE_WHY&&!strcmp(w[j].key,"because")){
                if(!strcmp(w[j+1].key,"of")&&j+2<n)j++;
            }else if(want==ECE_HOW&&!strcmp(w[j].key,"with")){
                NDWord *head=w+n-1;LexClassResult cl=LEX_UNOBSERVED;
                bool tool=ND_IS(head->key,"hammer","screwdriver","knife","scissors","brush","pen","pencil","tool","key","drill","saw","spoon","fork","rope","machine");
                if(!tool&&k->lexicon)tool=lexicon_classify(k->lexicon,head->key,"tool",&cl,NULL)&&cl==LEX_CONFIRMED;
                if(!tool||!ec_np(k,w,j+1,n))continue;
            }else continue;
            NDSpan x=ec_words_span(w,j+1,n);
            if(value.a&&!ec_exact(value,x)){free(base);return true;}
            value=x;break;
        }
    }
    free(base);if(!value.a)return true;
    char*v=nd_slice(value);bool ok=v&&ec2_same_proof(b,p->proof)&&evidence_add(out,v,"採用事象の明示付帯節",p->proof,"exp3-context-event-adjunct-v1");free(v);return ok;
}
bool reading_exp3_context_event(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!ec_valid(k,b,i,q,out,p))return true;
    *p=false;NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT);
    ECEWant want=ece_request(w,n);if(!want)return true;
    ECPrior prior=ec_prior(i,b);if(!prior.accepted)return true;
    ECEFrame f=ece_frame(k,b,&prior);if(!f.actor.valid)return true;
    /* Answer a participant only when the already adopted event and its
       explicit agent are present in the very same original proof. */
    if(want==ECE_AGENT){
        char*v=nd_slice(f.actor.text);bool ok=v&&evidence_add(out,v,"採用事象の明示主体",prior.proof,"exp3-context-event-agent-v1");free(v);return ok;
    }
    if(want==ECE_OBJECT&&f.object_gap)return true;
    if(want==ECE_PURPOSE)return ece_explicit_adjunct(k,b,&prior,f,want,out);
    const char*wh=want==ECE_WHY?"Why":want==ECE_WHEN?"When":want==ECE_WHERE?"Where":want==ECE_HOW?"How":"What";
    ChatBuf expanded={0};bool ok=cb_add(&expanded,wh)&&cb_add(&expanded," ")&&cb_addn(&expanded,f.aux.a,(size_t)(f.aux.z-f.aux.a))&&cb_add(&expanded," ")&&ec_add_name(&expanded,f.actor.text)&&cb_add(&expanded," ");
    NDSpan pred=want==ECE_OBJECT?f.verb:f.predicate;
    if(ok)ok=cb_addn(&expanded,pred.a,(size_t)(pred.z-pred.a));
    if(ok&&f.object_gap)ok=cb_add(&expanded," ")&&ec_add_name(&expanded,nd_question(nd_text(prior.answer)));
    if(ok)ok=cb_add(&expanded,"?")&&ec_take_read(k,prior.proof,expanded.s,nd_text(prior.proof),out,p);
    if(ok&&out->n&&!reading_raw_proof_valid(b,out))evidence_free(out);
    if(ok&&!out->n&&(want==ECE_WHY||want==ECE_HOW))ok=ece_explicit_adjunct(k,b,&prior,f,want,out);
    free(expanded.s);return ok;
}
