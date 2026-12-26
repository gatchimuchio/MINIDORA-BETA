/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_ctx_private.h"

/* A prior open action answer can fill the entire VP (not an NP gap).
 * Recover a new circumstance of that selected event using its verified
 * source occurrence. This also covers an accepted, explicitly negative
 * proposition followed by a causal question. */
static const char*cxa_want(const NDWord*w,size_t n,size_t a){
    if(a>=n||!ec_adjunct(w[a].key))return NULL;
    if(n-a==1||(n-a==2&&ND_IS(w[a+1].key,"exactly","so"))||(n-a==2&&!strcmp(w[a].key,"why")&&!strcmp(w[a+1].key,"not")))return w[a].key;
    if(n-a>=3&&n-a<=4&&ec_aux(w[a+1].key)&&ND_IS(w[a+2].key,"that","it","this")&&
       (n-a==3||ND_IS(w[a+3].key,"happen","occur","happened","occurred")))return w[a].key;
    return NULL;
}
static bool cxa_prep(const char*want,const char*t){
    if(!strcmp(want,"where"))return ND_IS(t,"in","on","at","to","near","inside","outside","under","over","beside");
    if(!strcmp(want,"when"))return ND_IS(t,"after","before","during","since","until","on","at","in");
    if(!strcmp(want,"why"))return ND_IS(t,"because","since");
    if(!strcmp(want,"how"))return ND_IS(t,"with","by");
    return false;
}
static bool cxa_temporal(const NDWord*w,size_t a,size_t z){
    for(size_t j=a;j<z;j++)if(isdigit((unsigned char)w[j].key[0])||ND_IS(w[j].key,"monday","tuesday","wednesday","thursday","friday","saturday","sunday","morning","afternoon","evening","night","noon","midnight","today","yesterday","tomorrow","january","february","march","april","may","june","july","august","september","october","november","december"))return true;
    return false;
}
static bool cxa_negwhy(const Knowledge*k,const char*b,const ECPrior*prior,const NDWord*old,size_t m,ECEntity actor,size_t aux,Evidence*out){
    if(!prior->accepted||!ec2_no(prior->answer)||aux+1>=m||!actor.valid||!ec_do(old[aux].key))return true;
    size_t verb=aux+1;while(verb<m&&old[verb].s.z<=actor.text.z)verb++;
    if(verb>=m)return true;
    LexVerb target={0};if(!ec_verb(k,old+verb,LX_BASE,&target))return true;
    NDSpan s,value={0},proof={0};const char*cur=prior->proof,*end=cur+strlen(cur);
    while(nd_next_sentence(&cur,end,&s)){
        NDWord w[EC_LIMIT];size_t n=nd_words(s,w,EC_LIMIT),v=0,cut=n;
        if(!cx_assertive(s)||!ec_literal(s,actor.text))continue;
        for(size_t j=1;j+2<n;j++)if(ec_exact(ec_words_span(w,0,j),actor.text)&&ec_do(w[j].key)&&!strcmp(w[j+1].key,"not")){
            LexVerb lex={0};if(ec_verb(k,w+j+2,LX_BASE,&lex)&&chat_equal(lex.lemma,target.lemma))v=j+2;
        }
        if(!v)continue;
        for(size_t j=v+1;j<n;j++)if(!strcmp(w[j].key,"because")){
            /* Without a comma a negative because-clause may deny only
               the purported cause; demand an explicit separated reason. */
            bool comma=false;for(const char*t=w[j-1].s.z;t<w[j].s.a;t++)if(*t==',')comma=true;
            if(comma)cut=j;
        }
        if(cut==n||cut+1>=n)continue;
        if(m-verb-1!=cut-v-1||(cut>v+1&&!nd_words_equal(old+verb+1,m-verb-1,w+v+1,cut-v-1)))continue;
        NDSpan candidate=ec_words_span(w,cut+1,n);
        if(value.a&&!ec_exact(value,candidate))return true;
        value=candidate;proof=s;
    }
    if(!value.a)return true;
    char*v=nd_slice(value),*d=nd_slice(proof);
    bool ok=v&&d&&nd_proof_in(b,d)&&evidence_add(out,v,"否定事象の明示原因",d,"exp4-context-negative-cause-v1");
    free(v);free(d);return ok;
}
static bool cxa_reason(const Knowledge*k,const char*b,const ECPrior*prior,ECEntity actor,const NDWord*ans,size_t an,size_t cut,Evidence*out){
    if(!cut||!an)return true;
    NDSpan s={0},value={0},proof={0};
    const char*cur=prior->proof,*end=cur+strlen(cur);
    LexVerb action={0};if(!ec_verb(k,ans,LX_BASE|LX_PAST|LX_THIRD,&action))return true;
    while(nd_next_sentence(&cur,end,&s)){
        NDWord w[EC_LIMIT];size_t n=nd_words(s,w,EC_LIMIT),v=0,cause=n;
        if(!cx_assertive(s))continue;
        for(size_t j=1;j<n&&j<=12;j++)if(ec_exact(ec_words_span(w,0,j),actor.text)){
            LexVerb x={0};
            if(ec_verb(k,w+j,LX_BASE|LX_PAST|LX_THIRD,&x)&&chat_equal(x.lemma,action.lemma)){v=j;break;}
        }
        if(!v)continue;
        for(size_t j=v+1;j+1<n;j++){
            if(ND_IS(w[j].key,"not","never","or","but","said","claimed")){cause=n;break;}
            if(!strcmp(w[j].key,"because")){cause=j;break;}
        }
        if(cause==n||cause-v!=cut||(cut>1&&!nd_words_equal(ans+1,cut-1,w+v+1,cause-v-1)))continue;
        NDSpan candidate=ec_words_span(w,cause+1,n);
        if(value.a&&!ec_exact(value,candidate))return true;
        value=candidate;proof=s;
    }
    if(!value.a)return true;
    char*v=nd_slice(value),*d=nd_slice(proof);
    bool ok=v&&d&&nd_proof_in(b,d)&&evidence_add(out,v,"採用動作の明示原因",d,"exp4-context-action-cause-v1");
    free(v);free(d);return ok;
}
bool reading_exp4_ctx_action(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!cx_valid(k,b,i,q,out,p))return true;
    *p=false;NDWord w[EC_LIMIT],old[EC_LIMIT],ans[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT),a=cx_lead(w,n);
    const char*want=cxa_want(w,n,a);if(!want)return true;
    ECPrior prior=cx_recent(i,b);if(!prior.accepted)return true;
    size_t m=nd_words(nd_question(nd_text(prior.question)),old,EC_LIMIT),aux=ec_qaux(old,m),start=cx_lead(old,m);
    ECEntity actor=ec_question_actor(k,b,prior.question);
    if(!actor.valid||aux>=m)return true;
    if(n-a==2&&!strcmp(w[a].key,"why")&&!strcmp(w[a+1].key,"not"))return cxa_negwhy(k,b,&prior,old,m,actor,aux,out);
    if(start>=m||strcmp(old[start].key,"what")||!ec_do(old[aux].key)||strcmp(old[m-1].key,"do")||!ec_literal(nd_text(prior.proof),nd_text(prior.answer)))return true;
    size_t v=aux+1;while(v<m&&old[v].s.z<=actor.text.z)v++;
    if(v+1!=m)return true;
    size_t an=nd_words(nd_question(nd_text(prior.answer)),ans,EC_LIMIT),cut=an;
    if(!an)return true;
    LexVerb action={0};
    if(!ec_verb(k,ans,LX_PAST|LX_THIRD|LX_BASE,&action))return true;
    for(size_t j=1;j<an;j++){
        if(ec_ref(ans[j].key)||ND_IS(ans[j].key,"or","but","if","unless","and","not","never","might","would","could"))return true;
        if(cut==an&&j+1<an&&cxa_prep(want,ans[j].key)){
            if((!strcmp(want,"where")&&cxa_temporal(ans,j+1,an))||(!strcmp(want,"when")&&!cxa_temporal(ans,j+1,an)&&ND_IS(ans[j].key,"in","on","at")))continue;
            cut=j;
        }
    }
    ChatBuf expanded={0};
    bool ok=cb_add(&expanded,want)&&cb_add(&expanded," ")&&cb_add(&expanded,old[aux].key)&&cb_add(&expanded," ")&&ec_add_name(&expanded,actor.text)&&cb_add(&expanded," ")&&cb_add(&expanded,action.lemma);
    if(ok&&cut>1)ok=cb_add(&expanded," ")&&cx_add_words(&expanded,ans,1,cut);
    if(ok)ok=cb_add(&expanded,"?")&&cx_project(k,b,prior.proof,expanded.s,nd_text(prior.proof),actor.text,out,p);
    free(expanded.s);
    if(ok&&!out->n&&!strcmp(want,"why"))ok=cxa_reason(k,b,&prior,actor,ans,an,cut,out);
    return ok;
}
