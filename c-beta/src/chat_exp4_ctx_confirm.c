/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_ctx_private.h"

/* Follow-up verification names another coordinate of an adopted event or
 * asks whether the adopted WH value is the literal candidate. Preserve
 * the selected occurrence. A different candidate does NOT mean No unless
 * an explicit proposition supplies refuting evidence. */
static NDSpan cxc_unprep(NDSpan s){
    NDWord w[EC_LIMIT];size_t n=nd_words(s,w,EC_LIMIT);
    if(n>1&&ND_IS(w[0].key,"in","on","at","to","from","by"))return ec_words_span(w,1,n);
    return s;
}
static bool cxc_literal(const Knowledge*k,const char*b,const ECPrior*prior,const NDWord*w,size_t a,size_t n,Evidence*out,bool*p){
    if(n<=a+2||!ec_be(w[a].key)||!ND_IS(w[a+1].key,"it","that","this"))return true;
    NDWord old[EC_LIMIT];size_t m=nd_words(nd_question(nd_text(prior->question)),old,EC_LIMIT),start=cx_lead(old,m);
    if(start>=m||!ND_IS(old[start].key,"who","whom","what","which","where","when"))return true;
    if(!ec_literal(nd_text(prior->proof),nd_text(prior->answer)))return true;
    NDSpan val=nd_question(nd_text(prior->answer)),candidate=ec_words_span(w,a+2,n);
    bool adjunct=ND_IS(old[start].key,"where","when");
    if(adjunct){val=cxc_unprep(val);candidate=cxc_unprep(candidate);}
    else{
        NDWord value[EC_LIMIT];size_t vn=nd_words(val,value,EC_LIMIT);
        if(!vn||!ec_np(k,value,0,vn)||!ec_np(k,w,a+2,n))return true;
    }
    if(!ec_exact(val,candidate))return true;
    bool ok=nd_proof_in(b,prior->proof)&&evidence_add(out,"一致","採用回答の同一値確認",prior->proof,"exp4-context-value-confirmation-v1");
    if(ok&&out->n)*p=true;
    return ok;
}
static bool cxc_event(const Knowledge*k,const char*b,const ECPrior*prior,const NDWord*w,size_t a,size_t n,Evidence*out,bool*p){
    if(a+4>n)return true;
    bool event_ref=false;size_t adjunct=n;
    NDWord old[EC_LIMIT],ans[EC_LIMIT];size_t m=nd_words(nd_question(nd_text(prior->question)),old,EC_LIMIT),aux=ec_qaux(old,m),start=cx_lead(old,m);
    ECEntity actor=ec_question_actor(k,b,prior->question);
    if(start>=m||aux>=m||!actor.valid||!ec_do(old[aux].key))return true;
    if(ec_be(w[a].key)&&ND_IS(w[a+1].key,"that","this","it")&&ec_prep(w[a+2].key)){
        event_ref=true;adjunct=a+2;
    }else if(ec_do(w[a].key)&&ND_IS(w[a+1].key,"that","this","it")&&ND_IS(w[a+2].key,"happen","occur")&&ec_prep(w[a+3].key)){
        event_ref=true;adjunct=a+3;
    }else if(ec_do(w[a].key)){
        size_t j=a+1;
        unsigned ref=ec_ref(w[j].key),gender=cx_gender(actor.text);
        if(ref>=1&&ref<=4&&(!ec2_compatible(actor.type,ref)||(gender&&gender!=ref)))return true;
        if(ec_ref(w[j].key)>=1&&ec_ref(w[j].key)<=4)j++;
        else{
            while(j<n&&j-a<=12&&!ec_exact(ec_words_span(w,a+1,j+1),actor.text))j++;
            if(j>=n)return true;
            j++;
        }
        if(j+2<n&&!strcmp(w[j].key,"do")&&ND_IS(w[j+1].key,"that","this","it","so")&&ec_prep(w[j+2].key)){event_ref=true;adjunct=j+2;}
    }
    if(!event_ref||adjunct+1>=n||n-adjunct>12)return true;
    if(ND_IS(w[adjunct].key,"before","after","during","since","until","in","on","at","with","by","near","for","to","from")){}else return true;
    for(size_t j=adjunct+1;j<n;j++)if(ec_ref(w[j].key)||ec_join(w[j].key)||ec_aux(w[j].key)||ec_wh(w[j].key))return true;
    NDSpan condition=ec_words_span(w,adjunct,n);
    if(!ec_literal(nd_text(prior->proof),condition))return true;
    size_t v=aux+1;while(v<m&&old[v].s.z<=actor.text.z)v++;
    if(v>=m)return true;
    LexVerb action={0};if(!ec_verb(k,old+v,LX_BASE,&action))return true;
    bool polar_prior=nd_polar(prior->question),wh=ec_wh(old[start].key),objectgap=false,actiongap=false;
    if(polar_prior){if(!ec2_yes(prior->answer))return true;}
    else{
        if(!wh||!ec_literal(nd_text(prior->proof),nd_text(prior->answer)))return true;
        if(ND_IS(old[start].key,"what","who","whom","which")){
            if(v+1!=m)return true;
            actiongap=!strcmp(action.lemma,"do");
            objectgap=!actiongap;
        }else return true;
    }
    ChatBuf projected={0};bool ok=cb_add(&projected,old[aux].key)&&cb_add(&projected," ")&&ec_add_name(&projected,actor.text)&&cb_add(&projected," ");
    if(actiongap){
        size_t an=nd_words(nd_question(nd_text(prior->answer)),ans,EC_LIMIT);
        LexVerb actual={0};if(!an||!ec_verb(k,ans,LX_BASE|LX_PAST|LX_THIRD,&actual)){free(projected.s);return true;}
        for(size_t j=1;j<an;j++)if(ec_ref(ans[j].key)||ND_IS(ans[j].key,"or","but","if","unless","and","not","never")){free(projected.s);return true;}
        if(ok)ok=cb_add(&projected,actual.lemma);
        if(ok&&an>1)ok=cb_add(&projected," ")&&cx_add_words(&projected,ans,1,an);
    }else{
        if(ok)ok=cx_add_words(&projected,old,v,m);
        if(objectgap){
            size_t an=nd_words(nd_question(nd_text(prior->answer)),ans,EC_LIMIT);
            if(!an||!ec_np(k,ans,0,an)){free(projected.s);return true;}
            if(ok)ok=cb_add(&projected," ")&&ec_add_name(&projected,nd_question(nd_text(prior->answer)));
        }
    }
    if(ok&&!ec_literal(nd_text(projected.s),condition))ok=cb_add(&projected," ")&&cx_add_words(&projected,w,adjunct,n);
    if(ok)ok=cb_add(&projected,"?")&&cx_project(k,b,prior->proof,projected.s,nd_text(prior->proof),condition,out,p);
    free(projected.s);return ok;
}
bool reading_exp4_ctx_confirm(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!cx_valid(k,b,i,q,out,p))return true;
    *p=false;
    NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT),a=cx_lead(w,n);
    if(a+2>=n||!ec_aux(w[a].key))return true;
    ECPrior prior=cx_recent(i,b);if(!prior.accepted)return true;
    bool ok=cxc_literal(k,b,&prior,w,a,n,out,p);
    if(ok&&!out->n)ok=cxc_event(k,b,&prior,w,a,n,out,p);
    return ok;
}
