/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_context_private.h"

/* Transfer event roles are asymmetric. A later role-label or anaphoric
   question must not turn the giver, the recipient and the theme into
   interchangeable nominal matches. */
typedef enum {ECT_NONE,ECT_AGENT,ECT_DEST,ECT_THEME,ECT_RECEIVE,ECT_SELLER,ECT_BUYER} ECTWant;
typedef struct {NDSpan from,to,theme,proof;char verb[80];bool valid;} ECTFrame;
static bool ect_verb(const char*s){return ND_IS(s,"give","hand","send","deliver","lend","sell","return","pass","transfer");}
static ECTWant ect_request(const NDWord*w,size_t n){
    size_t a=n&&ND_IS(w[0].key,"and","also")?1:0;
    if(n<a+3)return ECT_NONE;
    if(n==a+4&&ND_IS(w[a].key,"who","what")&&ec_be(w[a+1].key)&&!strcmp(w[a+2].key,"the")){
        const char*s=w[a+3].key;
        if(ND_IS(s,"giver","sender","donor"))return ECT_AGENT;
        if(ND_IS(s,"recipient","receiver","addressee"))return ECT_DEST;
        if(!strcmp(s,"seller"))return ECT_SELLER;
        if(!strcmp(s,"buyer"))return ECT_BUYER;
        if(ND_IS(s,"gift","object","item"))return ECT_THEME;
    }
    if(n==a+3&&!strcmp(w[a].key,"who")&&ND_IS(w[a+2].key,"it","that","this")){
        if(ND_IS(w[a+1].key,"gave","sent","handed","delivered","lent","passed"))return ECT_AGENT;
        if(ND_IS(w[a+1].key,"received","got"))return ECT_RECEIVE;
    }
    if(n==a+5&&!strcmp(w[a].key,"who")&&ec_do(w[a+1].key)&&ND_IS(w[a+2].key,"it","that")&&!strcmp(w[a+3].key,"go")&&!strcmp(w[a+4].key,"to"))return ECT_DEST;
    if(n==a+3&&!strcmp(w[a].key,"what")&&ec_be(w[a+1].key)&&ND_IS(w[a+2].key,"given","sent","handed","delivered","lent","sold","transferred"))return ECT_THEME;
    return ECT_NONE;
}
static bool ect_nominal(const Knowledge*k,const NDWord*w,size_t a,size_t z){return a<z&&ec_np(k,w,a,z)&&!ec_ref(w[a].key);}
static bool ect_parse(const Knowledge*k,NDSpan s,ECTFrame*f){
    NDWord w[EC_LIMIT];size_t n=nd_words(s,w,EC_LIMIT);if(n<4||nd_suffix(s,"?"))return false;
    for(size_t j=0;j<n;j++)if(ND_IS(w[j].key,"said","claimed","reported","if","unless","might","would","could","probably","not","never","or","but"))return false;
    for(const char*z=s.a;z<s.z;z++)if(*z=='"'||*z==';'||*z=='?')return false;
    for(size_t v=1;v<n&&v<=12;v++){
        if(!ect_nominal(k,w,0,v))continue;
        LexVerb lex={0};
        if(ec_be(w[v].key)&&v+5<n&&ec_verb(k,w+v+1,LX_PART|LX_PAST,&lex)&&ect_verb(lex.lemma)&&!strcmp(w[v+2].key,"to")){
            for(size_t j=v+4;j+1<n;j++)if(!strcmp(w[j].key,"by")&&ect_nominal(k,w,v+3,j)&&ect_nominal(k,w,j+1,n)){
                *f=(ECTFrame){ec_words_span(w,j+1,n),ec_words_span(w,v+3,j),ec_words_span(w,0,v),s,"",true};
                snprintf(f->verb,sizeof f->verb,"%s",lex.lemma);return true;
            }
        }
        if(!ec_verb(k,w+v,LX_BASE|LX_PAST|LX_THIRD,&lex)||!ect_verb(lex.lemma))continue;
        size_t cut=n;
        for(size_t j=v+2;j+1<n;j++)if(ND_IS(w[j].key,"on","during","at","in")&&ect_nominal(k,w,v+1,j)){cut=j;break;}
        size_t to=cut;
        for(size_t j=v+2;j+1<cut;j++)if(!strcmp(w[j].key,"to")){if(to!=cut)return false;to=j;}
        NDSpan dest={0},theme={0};
        if(to<cut){
            if(!ect_nominal(k,w,v+1,to)||!ect_nominal(k,w,to+1,cut))return false;
            theme=ec_words_span(w,v+1,to);dest=ec_words_span(w,to+1,cut);
        }else{
            size_t split=0;
            for(size_t j=v+2;j<cut;j++)if(ect_nominal(k,w,v+1,j)&&ect_nominal(k,w,j,cut)){
                bool person=isupper((unsigned char)*w[v+1].s.a)||ec_type(k,ec_words_span(w,v+1,j),false)==EC_HUMAN;
                if(!person||(!ec_det(w[j].key)&&!isupper((unsigned char)*w[j].s.a)))continue;
                if(split)return false;
                split=j;
            }
            if(!split)return false;
            dest=ec_words_span(w,v+1,split);theme=ec_words_span(w,split,cut);
        }
        *f=(ECTFrame){ec_words_span(w,0,v),dest,theme,s,"",true};
        snprintf(f->verb,sizeof f->verb,"%s",lex.lemma);return true;
    }
    return false;
}
static bool ect_prior_match(const Knowledge*k,const ECPrior*p,ECTFrame f){
    NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(p->question)),w,EC_LIMIT);
    bool match=false;
    for(size_t j=0;j<n;j++){
        /* All explicit named participants in the adopted question must
           occur in this candidate's actual role coordinates. */
        if(j&&isupper((unsigned char)*w[j].s.a)&&!ec_wh(w[j].key)&&!ec_aux(w[j].key)&&
           !ec_literal(f.from,w[j].s)&&!ec_literal(f.to,w[j].s)&&!ec_literal(f.theme,w[j].s))return false;
        LexVerb l={0};if(ec_verb(k,w+j,LX_BASE|LX_PAST|LX_PART|LX_THIRD,&l)&&chat_equal(l.lemma,f.verb))match=true;
    }
    if(!match)return false;
    if(ec2_yes(p->answer))return true;
    NDSpan a=nd_question(nd_text(p->answer));
    return ec_exact(a,f.from)||ec_exact(a,f.to)||ec_exact(a,f.theme);
}
bool reading_exp3_context_transfer(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!ec_valid(k,b,i,q,out,p))return true;
    *p=false;NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT);
    ECTWant want=ect_request(w,n);if(!want)return true;
    ECPrior prior=ec_prior(i,b);if(!prior.accepted)return true;
    NDSpan s={0},value={0};const char*cur=prior.proof,*end=cur+strlen(cur);
    while(nd_next_sentence(&cur,end,&s)){
        ECTFrame f={0};if(!ect_parse(k,s,&f)||!ect_prior_match(k,&prior,f))continue;
        if((want==ECT_BUYER||want==ECT_SELLER)&&strcmp(f.verb,"sell"))continue;
        if(want==ECT_RECEIVE&&!ND_IS(f.verb,"give","hand","deliver","pass","return"))continue;
        NDSpan x=want==ECT_AGENT||want==ECT_SELLER?f.from:want==ECT_THEME?f.theme:f.to;
        if(value.a&&!ec_exact(value,x))return true;
        value=x;
    }
    if(!value.a)return true;
    char*v=nd_slice(value);bool ok=v&&evidence_add(out,v,"採用移転事象の役割",prior.proof,"exp3-context-transfer-v1");free(v);return ok;
}
