/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_ctx_private.h"

bool reading_next_discourse_dialogue(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_extract_splitquote(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);

/* Speech mention, utterance speaker and recipient are distinct. A prior
 * adopted utterance is inserted into a new question as quoted content,
 * never as an assertion about the world. */
static bool cxq_report(const char*s){return ND_IS(s,"say","said","ask","asked","reply","replied","answer","answered","tell","told","whisper","whispered","shout","shouted","remark","remarked","exclaim","exclaimed","state","stated","respond","responded","speak","spoke");}
static bool cxq_seen(const char*proof,const char*answer){
    NDSpan a=nd_question(nd_text(answer));const char*p=proof,*end=p+strlen(p);
    while(p<end){
        size_t width=0;const char*close=NULL;
        if(*p=='"'){width=1;close="\"";}
        else if(end-p>=3&&!strncmp(p,"“",3)){width=3;close="”";}
        else if(end-p>=3&&!strncmp(p,"‘",3)){width=3;close="’";}
        if(!width){p++;continue;}
        const char*z=strstr(p+width,close);if(!z)return false;
        NDSpan x=nd_question(nd_trim((NDSpan){p+width,z}));
        if(ec_exact(x,a))return true;
        p=z+strlen(close);
    }
    return false;
}
bool reading_exp4_ctx_quote(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!cx_valid(k,b,i,q,out,p))return true;
    *p=false;NDWord w[EC_LIMIT],old[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT),a=cx_lead(w,n);
    if(a+3>n||strcmp(w[a].key,"who"))return true;
    bool speaker=n-a==3&&cxq_report(w[a+1].key)&&ND_IS(w[a+2].key,"that","this","it");
    bool listener=false;size_t speech=n;
    if(!speaker&&n-a>=6&&ec_do(w[a+1].key)&&!strcmp(w[n-1].key,"to")&&ND_IS(w[n-2].key,"that","this","it")){
        speech=n-3;listener=cxq_report(w[speech].key);
    }
    if(!speaker&&!listener)return true;
    ECPrior prior=cx_recent(i,b);if(!prior.accepted||!cxq_seen(prior.proof,prior.answer)||strchr(prior.answer,'"'))return true;
    size_t m=nd_words(nd_question(nd_text(prior.question)),old,EC_LIMIT),start=cx_lead(old,m);
    if(start>=m||strcmp(old[start].key,"what"))return true;
    bool speech_prior=false;
    for(size_t j=start+1;j<m;j++)if(cxq_report(old[j].key))speech_prior=true;
    if(!speech_prior)return true;
    ChatBuf projected={0};bool ok=true;
    if(speaker)ok=cb_add(&projected,"Who ")&&cb_add(&projected,w[a+1].key);
    else{
        ECEntity actor={0};
        if(speech==a+3&&ec_ref(w[a+2].key)>=1&&ec_ref(w[a+2].key)<=4){
            actor=ec_question_actor(k,b,prior.question);
            unsigned ref=ec_ref(w[a+2].key),gender=actor.valid?cx_gender(actor.text):0;
            if(!actor.valid||!ec2_compatible(actor.type,ref)||(gender&&gender!=ref))return true;
        }
        else if(ec_np(k,w,a+2,speech))actor=ec_entity(k,b,ec_words_span(w,a+2,speech),false);
        if(!actor.valid)return true;
        ok=cb_add(&projected,"Who did ")&&ec_add_name(&projected,actor.text)&&cb_add(&projected," ")&&cb_add(&projected,w[speech].key);
    }
    if(ok)ok=cb_add(&projected," \"")&&cb_addn(&projected,prior.answer,strlen(prior.answer))&&cb_add(&projected,"\"?");
    Evidence e={0};ReadIndex empty={0};bool polar=false;
    if(ok)ok=reading_next_discourse_dialogue(k,prior.proof,&empty,projected.s,&e,&polar);
    if(ok&&!e.n&&speaker)ok=reading_exp2_extract_splitquote(k,prior.proof,&empty,projected.s,&e,&polar);
    if(ok&&e.n&&!polar&&reading_raw_proof_valid(b,&e)){
        bool same=true;for(size_t j=1;j<e.n;j++)if(!ec_same_value(e.e[0].value,e.e[j].value))same=false;
        if(same&&ec_literal(nd_text(prior.proof),nd_text(e.e[0].value)))ok=evidence_add(out,e.e[0].value,"採用発話内容の明示発話者・受話者",prior.proof,"exp4-context-utterance-v1");
    }
    evidence_free(&e);free(projected.s);return ok;
}
