/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_context_private.h"

/* A binary choice is a set of grammatical coordinates, not a truth
   assignment. The adopted answer selects one member; "the other one",
   "the former" and "the latter" identify a target for a new grounded read. */
typedef struct {ECEntity a,b;bool chose_first,valid;} ECChoice;
static ECChoice ecc_choice(const Knowledge*k,const char*b,const ECPrior*p){
    ECChoice r={0};
    if(!p->accepted||!ec_literal(nd_text(p->proof),nd_text(p->answer)))return r;
    NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(p->question)),w,EC_LIMIT);
    if(n<4||!ND_IS(w[0].key,"which","who","what"))return r;
    size_t split=n;
    for(size_t j=1;j<n;j++)if(!strcmp(w[j].key,"or")){if(split!=n)return r;split=j;}
    if(split>=n-1||split<2)return r;
    ECEntity second=ec_entity(k,b,ec_words_span(w,split+1,n),false);
    if(!second.valid)return r;
    for(size_t a=1;a<split;a++){
        ECEntity first=ec_entity(k,b,ec_words_span(w,a,split),false);
        if(!first.valid||ec_exact(first.text,second.text))continue;
        bool l=ec_exact(first.text,nd_text(p->answer)),rr=ec_exact(second.text,nd_text(p->answer));
        if(l==rr)continue;
        if(r.valid&&!ec_exact(r.a.text,first.text))return(ECChoice){0};
        r=(ECChoice){first,second,l,true};
    }
    return r;
}
typedef enum{ECC_OTHER=1,ECC_FORMER,ECC_LATTER,ECC_SELECTED} ECCPick;
typedef struct{size_t a,z;ECCPick which;} ECCRef;
static ECCRef ecc_reference(const NDWord*w,size_t n){
    ECCRef r={0};
    for(size_t j=0;j<n;j++){
        if(!strcmp(w[j].key,"the")&&j+1<n&&ND_IS(w[j+1].key,"other","former","latter","first","second","selected","chosen")){
            size_t z=j+2;
            if(z<n&&ND_IS(w[z].key,"one","person","item","object","choice","option","candidate"))z++;
            ECCPick p=!strcmp(w[j+1].key,"other")?ECC_OTHER:ND_IS(w[j+1].key,"former","first")?ECC_FORMER:ND_IS(w[j+1].key,"latter","second")?ECC_LATTER:ECC_SELECTED;
            if(r.which)return(ECCRef){0};
            r=(ECCRef){j,z,p};j=z-1;
        }
    }
    return r;
}
static bool ecc_age(const char*b,const char*t,ECEntity target,const ECPrior*prior,Evidence*out){
    NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(t)),w,EC_LIMIT);
    if(n<4||strcmp(w[0].key,"how")||strcmp(w[1].key,"old")||!ec_be(w[2].key))return true;
    bool past=ND_IS(w[2].key,"was","were");
    NDSpan s={0},value={0},proof={0};const char*cur=b,*end=b+strlen(b);
    while(nd_next_sentence(&cur,end,&s)){
        NDWord x[EC_LIMIT];size_t m=nd_words(s,x,EC_LIMIT);
        if(m<5||nd_suffix(s,"?"))continue;
        size_t j=m-4;
        if(!j||!ec_be(x[j].key)||past!=ND_IS(x[j].key,"was","were")||
           !ec_exact(ec_words_span(x,0,j),target.text)||!ND_IS(x[m-2].key,"year","years")||strcmp(x[m-1].key,"old"))continue;
        bool numeric=true;for(const char*z=x[j+1].key;*z;z++)if(!isdigit((unsigned char)*z))numeric=false;
        if(!numeric||!x[j+1].key[0])continue;
        if(value.a&&!ec_exact(value,x[j+1].s))return true;
        value=x[j+1].s;proof=s;
    }
    if(!value.a)return true;
    ChatBuf source={0};char*v=nd_slice(value);bool ok=v&&ec_proof_append(&source,nd_text(prior->proof));
    if(ok){char*z=nd_slice(proof);if(!z)ok=false;else{if(!strstr(source.s,z))ok=ec_proof_append(&source,proof);free(z);}}
    if(ok&&nd_proof_in(b,source.s))ok=evidence_add(out,v,"選択座標の原文年齢",source.s,"exp2-context-choice-age-v1");
    free(source.s);free(v);return ok;
}
bool reading_exp2_context_choice(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!ec_valid(k,b,i,q,out,p))return true;
    *p=false;NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT),a=0;
    if(n&&ND_IS(w[0].key,"and","also","but"))a++;
    if(a>=n||(!ec_wh(w[a].key)&&!ec_aux(w[a].key)))return true;
    ECCRef r=ecc_reference(w,n);if(!r.which||r.a<=a)return true;
    ECPrior prior=ec_prior(i,b);ECChoice choice=ecc_choice(k,b,&prior);if(!choice.valid)return true;
    ECEntity target=(r.which==ECC_FORMER||(r.which==ECC_OTHER&&!choice.chose_first)||(r.which==ECC_SELECTED&&choice.chose_first))?choice.a:choice.b;
    if(r.z-r.a==3&&ND_IS(w[r.z-1].key,"person")&&target.type==EC_INANIMATE)return true;
    if(r.z-r.a==3&&ND_IS(w[r.z-1].key,"item","object")&&target.type==EC_HUMAN)return true;
    ChatBuf expanded={0},proof={0};
    bool ok=cb_addn(&expanded,w[a].s.a,(size_t)(w[r.a].s.a-w[a].s.a))&&ec_add_name(&expanded,target.text)&&cb_add(&expanded,w[r.z-1].s.z)&&
      ec_proof_append(&proof,nd_text(prior.proof));
    if(ok)ok=ec_take_read(k,b,expanded.s,nd_text(proof.s),out,p);
    if(ok&&!out->n)ok=ecc_age(b,expanded.s,target,&prior,out);
    free(expanded.s);free(proof.s);return ok;
}
