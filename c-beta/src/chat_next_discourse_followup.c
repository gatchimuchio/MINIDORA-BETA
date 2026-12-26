/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_discourse.h"

/* 先行採用回答の根拠・問い・補集合を保持する。
 * 「ほかには？」は話題を新規生成する要求ではない。同一疑問の
 * 明示的な役割・制約を保持し、原資料の独立文に再照合する。 */
typedef struct{
    const char *value,*proof,*question;
    NDWord words[ND_WORD_LIMIT];
    size_t count;
} NDPrior;
static bool ndf_same(const char*a,const char*b){
    NDWord x[ND_WORD_LIMIT],y[ND_WORD_LIMIT];
    size_t n=nd_words(nd_text(a),x,ND_WORD_LIMIT),m=nd_words(nd_text(b),y,ND_WORD_LIMIT);
    size_t j=0,l=0;
    while(j<n&&ND_IS(x[j].key,"a","an","the"))j++;
    while(l<m&&ND_IS(y[l].key,"a","an","the"))l++;
    return nd_words_equal(x+j,n-j,y+l,m-l);
}
static bool ndf_prior(const ReadIndex*idx,const char*body,NDPrior*p){
    memset(p,0,sizeof *p);
    if(!idx||!idx->recent_question||idx->limited||!idx->accepted.complete)return false;
    p->question=idx->recent_question;
    p->count=nd_words(nd_text(p->question),p->words,ND_WORD_LIMIT);
    if(p->count<3||!nd_wh(p->question)||nd_reference(p->question))return false;
    if(!ND_IS(p->words[0].key,"who","whom","what","which","where","when"))return false;
    if(ND_IS(p->words[1].key,"else","other","another","many","much")||
        chat_ascii_word_match(p->question,"only")||chat_ascii_word_match(p->question,"first")||
        chat_ascii_word_match(p->question,"last")||chat_ascii_word_match(p->question,"not"))return false;
    /* Do not treat an unaccepted answer, or an answer from a different
       source, as a discourse coordinate. */
    for(size_t j=0;j<idx->accepted.n;j++){
        const ResultItem*r=idx->accepted.items+j;
        if(r->kind!=RESULT_SOURCE_ANSWER||!r->supplied||!r->value||!*r->value||
           !r->subject||!chat_equal(r->subject,p->question)||!nd_proof_in(body,r->document))continue;
        if(p->value&&!ndf_same(p->value,r->value))return false;
        p->value=r->value;p->proof=r->document;
    }
    if(!p->value||!p->proof||
       (idx->recent_answer&&*idx->recent_answer&&!ndf_same(idx->recent_answer,p->value)))return false;
    return strlen(p->value)<240&&nd_text_contains(nd_text(p->proof),nd_text(p->value));
}
typedef enum {NDF_NONE,NDF_ELSE,NDF_CONFIRM,NDF_COMPLETE} NDFKind;
typedef struct {NDFKind kind;NDSpan value;} NDFRequest;
static NDFRequest ndf_request(const NDPrior*p,const char*q){
    NDFRequest r={0};NDSpan s=nd_question(nd_text(q));NDWord w[ND_WORD_LIMIT];
    size_t n=nd_words(s,w,ND_WORD_LIMIT),a=0;
    if(n<2)return r;
    if(ND_IS(w[0].key,"and","also"))a++;
    if(a>=n)return r;
    if(n-a==2&&ND_IS(w[a+1].key,"else","other")){
        if(!strcmp(w[a].key,p->words[0].key)){r.kind=NDF_ELSE;return r;}
    }
    /* A fully repeated question with an additional "else" marker preserves
       every coordinate. No partial matching of a changed proposition. */
    if(n-a==p->count+1&&!strcmp(w[a].key,p->words[0].key)&&!strcmp(w[a+1].key,"else")&&
       nd_words_equal(w+a+2,n-a-2,p->words+1,p->count-1)){r.kind=NDF_ELSE;return r;}
    /* Confirmation of the already grounded entity: "Was it X?".
       This supplies a previously established identity only when the exact
       answer belongs to a person/thing/location question, never an event
       or a yes/no proposition. */
    if(n-a>=3&&ND_IS(w[a].key,"was","is","were","are")&&ND_IS(w[a+1].key,"it","that","they","he","she")){
        const char*head=p->words[0].key;
        if(!ND_IS(head,"who","whom","which","what","where"))return r;
        /* The surface phrase must be exactly the previously accepted
           literal value; confirmation does not infer negative answers
           from absence or a differing spelling. */
        r.value=(NDSpan){w[a+2].s.a,w[n-1].s.z};r.kind=NDF_CONFIRM;return r;
    }
    /* Complete listing follow-ups without an explicit additional item
       requirement. Restrict to "anyone/anything/anywhere else", matching
       the antecedent question's WH role. */
    if(n-a==2&&!strcmp(w[a+1].key,"else")){
        if((!strcmp(w[a].key,"anyone")&&ND_IS(p->words[0].key,"who","whom"))||
           (!strcmp(w[a].key,"anything")&&ND_IS(p->words[0].key,"what","which"))||
           (!strcmp(w[a].key,"anywhere")&&!strcmp(p->words[0].key,"where")))
            r.kind=NDF_COMPLETE;
    }
    return r;
}
static bool ndf_entity(const char*s){
    if(!s||!*s||strlen(s)>240||strpbrk(s,"?!;\n\r"))return false;
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(nd_text(s),w,ND_WORD_LIMIT);
    if(!n||n>14)return false;
    if(nd_reference(s))return false;
    for(size_t j=0;j<n;j++)if(ND_IS(w[j].key,"and","or","nor","not","never","because","if","unless","maybe","unknown","yes","no"))return false;
    return true;
}
static bool ndf_sentence_risk(NDSpan s){
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(s,w,ND_WORD_LIMIT);
    if(!n||nd_suffix(s,"?"))return true;
    for(size_t j=0;j<n;j++){
        if(ND_IS(w[j].key,"if","unless","might","may","would","could","perhaps","possibly","probably","whether",
            "claim","claims","claimed","plan","plans","planned","hope","hopes","hoped","not","never","without")||
            strstr(w[j].key,"n't"))return true;
    }
    return false;
}
bool reading_next_discourse_followup(const Knowledge*k,const char*body,const ReadIndex*idx,const char*q,Evidence*out,bool*polar){
    if(!k||!body||!q||!out||!polar||out->n)return true;
    *polar=false;
    NDPrior prior;
    if(!ndf_prior(idx,body,&prior)||!ndf_entity(prior.value))return true;
    NDFRequest r=ndf_request(&prior,q);
    if(r.kind==NDF_NONE)return true;
    if(r.kind==NDF_CONFIRM){
        char*name=nd_slice(r.value);if(!name)return false;
        bool match=ndf_same(name,prior.value);free(name);
        /* Tense of confirmation is not generally equivalent to the tense
           of the underlying action, so require a matching copular query. */
        if(!match)return true;
        if(prior.count<3||!ND_IS(prior.words[1].key,"was","were","is","are"))return true;
        NDWord w[ND_WORD_LIMIT];size_t n=nd_words(nd_text(q),w,ND_WORD_LIMIT),a=n&&ND_IS(w[0].key,"and","also")?1:0;
        if(a>=n||strcmp(w[a].key,prior.words[1].key))return true;
        *polar=true;
        return evidence_add(out,"一致","提示資料の先行採用回答との明示同一性",prior.proof,"reading-next-discourse-identification-v1");
    }
    if(strlen(body)>CHAT_DOCUMENT_MAX)return true;
    const char*p=body,*end=body+strlen(body);NDSpan s;
    char*value=NULL;char*proof=NULL;bool conflict=false,ok=true;
    size_t count=0;
    while(nd_next_sentence(&p,end,&s)){
        if(++count>ND_UNIT_LIMIT){conflict=true;break;}
        if((size_t)(s.z-s.a)>4096||ndf_sentence_risk(s))continue;
        char*line=nd_slice(s);if(!line){ok=false;break;}
        Evidence e={0};
        ok=reading_semantic_retrieval(k,line,prior.question,&e);
        if(ok&&e.n==1&&e.e[0].value&&ndf_entity(e.e[0].value)&&
           nd_proof_in(line,e.e[0].document)&&nd_text_contains(s,nd_text(e.e[0].value))&&
           !ndf_same(prior.value,e.e[0].value)){
            /* Do not silently select among multiple distinct alternatives.
               A non-exhaustive "else" answer is emitted only if all observed
               additional occurrences agree. */
            if(value&&!ndf_same(value,e.e[0].value))conflict=true;
            else if(!value){value=chat_dup(e.e[0].value);proof=chat_dup(e.e[0].document);ok=value&&proof;}
        }
        evidence_free(&e);free(line);
        if(!ok||conflict)break;
    }
    if(ok&&!conflict&&value){
        ChatBuf b={0};
        ok=cb_add(&b,prior.proof)&&cb_add(&b,"\n")&&cb_add(&b,proof);
        if(ok)ok=evidence_add(out,value,"提示資料の同一問いの追加・非重複座標",b.s,"reading-next-discourse-else-v1");
        free(b.s);
    }
    free(value);free(proof);return ok;
}
