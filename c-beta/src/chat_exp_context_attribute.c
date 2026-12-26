/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_context_private.h"

/* Ask for a missing nominal attribute in the same previously adopted
   source coordinate. The requested value comes from that noun phrase,
   never from an adjacent participant, inferred absence or a guessed type. */
typedef enum { ECA_NONE,ECA_COLOR,ECA_SIZE,ECA_SHAPE,ECA_MATERIAL,ECA_AGE,ECA_COUNT,ECA_NAME,ECA_KIND } ECAKind;
typedef struct {ECAKind kind;NDSpan target,claim;bool polar;} ECARequest;
typedef struct {char value[200];bool valid,conflict;} ECAPick;
static ECAKind eca_kind(const char*s){
    if(ND_IS(s,"color","colour"))return ECA_COLOR;
    if(!strcmp(s,"size"))return ECA_SIZE;
    if(!strcmp(s,"shape"))return ECA_SHAPE;
    if(!strcmp(s,"material"))return ECA_MATERIAL;
    if(!strcmp(s,"age"))return ECA_AGE;
    if(!strcmp(s,"name"))return ECA_NAME;
    if(ND_IS(s,"type","kind","sort"))return ECA_KIND;
    return ECA_NONE;
}
static bool eca_number(const char*s){
    if(ND_IS(s,"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty","thirty","forty","fifty","sixty","seventy","eighty","ninety","hundred","thousand"))return true;
    if(!*s)return false;
    for(;*s;s++)if(!isdigit((unsigned char)*s))return false;
    return true;
}
static const char *eca_material(const char*s){
    if(!strcmp(s,"wooden"))return "wood";
    if(!strcmp(s,"woolen")||!strcmp(s,"woollen"))return "wool";
    if(!strcmp(s,"silken"))return "silk";
    if(!strcmp(s,"metallic"))return "metal";
    if(!strcmp(s,"golden"))return "gold";
    if(!strcmp(s,"earthen"))return "earth";
    if(ND_IS(s,"wood","oak","pine","cedar","bamboo","steel","iron","metal","aluminum","aluminium","gold","silver","copper","bronze","brass","tin","stone","marble","granite","glass","plastic","rubber","cotton","wool","silk","linen","leather","paper","cardboard","concrete","clay","ceramic","porcelain","nylon","polyester","fiberglass"))return s;
    return NULL;
}
static bool eca_term(ECAKind kind,const char*s){
    if(kind==ECA_COLOR)return ND_IS(s,"red","blue","green","yellow","orange","purple","pink","brown","black","white","gray","grey","gold","golden","silver","beige","tan","violet","indigo","turquoise","teal","navy","crimson","scarlet","maroon","burgundy","ivory","cream","cyan","magenta","lavender");
    if(kind==ECA_SIZE)return ND_IS(s,"tiny","small","medium","large","big","huge","enormous","gigantic","miniature","little","short","tall","wide","narrow");
    if(kind==ECA_SHAPE)return ND_IS(s,"round","circular","square","rectangular","triangular","oval","elliptical","spherical","cylindrical","conical","curved","straight","flat","oblong","diamond-shaped","heart-shaped","star-shaped");
    if(kind==ECA_MATERIAL)return eca_material(s)!=NULL;
    if(kind==ECA_COUNT)return eca_number(s);
    return false;
}
static ECARequest eca_parse(const char*q){
    ECARequest r={0};NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT),a=0;
    if(n&&ND_IS(w[0].key,"and","also"))a++;
    if(a>=n)return r;
    if(n>=a+2&&ND_IS(w[a].key,"what","which")){
        ECAKind k=eca_kind(w[a+1].key);
        if(k){
            if(n==a+2){r.kind=k;return r;}
            size_t j=a+2;
            if(k==ECA_KIND&&!strcmp(w[j].key,"of")&&j+1<n&&n-j<=5){
                r.kind=k;r.target=ec_words_span(w,j+1,n);return r;
            }
            if(ec_be(w[j].key)&&j+1<n&&ec_ref(w[j+1].key)&&ec_ref(w[j+1].key)<=4){
                if(n==j+2||(k==ECA_MATERIAL&&n==j+4&&!strcmp(w[j+2].key,"made")&&!strcmp(w[j+3].key,"of"))){r.kind=k;return r;}
                if(k==ECA_NAME&&n==j+3&&ND_IS(w[j+2].key,"name","called")){r.kind=k;return r;}
            }
        }
        if(n==a+3&&ec_be(w[a+1].key)&&ND_IS(w[a+2].key,"it","he","she","they"))return r;
        if(n==a+4&&ec_be(w[a+1].key)&&ND_IS(w[a+2].key,"its","his","her","their")&&!strcmp(w[a+3].key,"name")){
            r.kind=ECA_NAME;return r;
        }
        if(n==a+4&&ec_be(w[a+1].key)&&ND_IS(w[a+2].key,"it","he","she","they")&&ND_IS(w[a+3].key,"called","named")){
            r.kind=ECA_NAME;return r;
        }
    }
    if(n>=a+2&&!strcmp(w[a].key,"how")&&ND_IS(w[a+1].key,"old","many","much")){
        ECAKind k=!strcmp(w[a+1].key,"old")?ECA_AGE:ECA_COUNT;
        if(n==a+2||(n==a+4&&ec_be(w[a+2].key)&&ec_ref(w[a+3].key))){r.kind=k;return r;}
    }
    if(n==a+3&&ec_be(w[a].key)&&ec_ref(w[a+1].key)&&ec_ref(w[a+1].key)<=4){
        for(ECAKind k=ECA_COLOR;k<=ECA_MATERIAL;k++)if(eca_term(k,w[a+2].key)){
            r.kind=k;r.polar=true;r.claim=w[a+2].s;return r;
        }
    }
    return r;
}
static void eca_pick(ECAPick*out,NDSpan v){
    size_t n=(size_t)(v.z-v.a);if(!n||n>=sizeof out->value)return;
    char x[200];memcpy(x,v.a,n);x[n]=0;
    if(out->valid&&!chat_equal(out->value,x))out->conflict=true;
    else{snprintf(out->value,sizeof out->value,"%s",x);out->valid=true;}
}
static void eca_text_pick(ECAPick*out,const char*s){eca_pick(out,nd_text(s));}
static bool eca_number_age(const NDWord*w,ECAPick*out){
    const char*s=w->key;size_t n=0;while(s[n]&&isdigit((unsigned char)s[n]))n++;
    if(!n||n>=12||!ND_IS(s+n,"-year-old","-years-old"))return false;
    eca_pick(out,(NDSpan){w->s.a,w->s.a+n});return true;
}
static bool eca_mod_skip(const char*s){
    return eca_term(ECA_COLOR,s)||eca_term(ECA_SIZE,s)||eca_term(ECA_SHAPE,s)||eca_term(ECA_MATERIAL,s)||eca_number(s)||
        (isdigit((unsigned char)s[0])&&(strstr(s,"-year-old")||strstr(s,"-years-old")))||
        ND_IS(s,"light","dark","bright","pale","deep","young","old","new","beautiful","pretty","lovely","shiny","ancient","modern");
}
static void eca_scan_modifiers(const NDWord*w,size_t a,size_t z,ECAKind kind,ECAPick*out){
    for(size_t j=a;j<z;j++){
        const char*s=w[j].key;
        if(kind==ECA_AGE){eca_number_age(w+j,out);continue;}
        if(!eca_term(kind,s))continue;
        if(kind==ECA_MATERIAL){const char*m=eca_material(s);if(m)eca_text_pick(out,m);continue;}
        size_t lo=j,hi=j+1;
        if(kind==ECA_COLOR&&j>a&&ND_IS(w[j-1].key,"light","dark","bright","pale","deep"))lo--;
        if(kind==ECA_COUNT){
            /* Adjacent written number components form one coordinate. */
            if(j>a&&eca_number(w[j-1].key))continue;
            while(hi<z&&eca_number(w[hi].key))hi++;
        }
        eca_pick(out,ec_words_span(w,lo,hi));
    }
}
static bool eca_gap(const NDWord*w,size_t j){if(!j)return false;for(const char*p=w[j-1].s.z;p<w[j].s.a;p++)if(!isspace((unsigned char)*p))return true;return false;}
static void eca_find_name(const NDWord*w,size_t n,size_t z,ECAPick*out){
    size_t j=z;
    if(j<n&&ec_be(w[j].key))j++;
    if(j>=n||!ND_IS(w[j].key,"called","named"))return;
    j++;
    if(j>=n||!isupper((unsigned char)*w[j].s.a))return;
    size_t e=j+1;
    while(e<n&&e-j<6&&isupper((unsigned char)*w[e].s.a)&&!eca_gap(w,e)&&!ec_aux(w[e].key)&&!ec_join(w[e].key))e++;
    eca_pick(out,ec_words_span(w,j,e));
}
static void eca_find_post(const NDWord*w,size_t n,size_t z,ECAKind kind,ECAPick*out){
    size_t j=z;
    if(j<n&&ec_be(w[j].key))j++;
    if(kind==ECA_NAME){eca_find_name(w,n,z,out);return;}
    if(kind==ECA_MATERIAL&&j+2<n&&!strcmp(w[j].key,"made")&&!strcmp(w[j+1].key,"of")){
        const char*m=eca_material(w[j+2].key);if(m)eca_text_pick(out,m);return;
    }
    if(kind==ECA_AGE&&j+2<n&&eca_number(w[j].key)&&ND_IS(w[j+1].key,"year","years")&&!strcmp(w[j+2].key,"old")){
        eca_pick(out,w[j].s);return;
    }
    if(j>z&&j<n&&eca_term(kind,w[j].key))eca_scan_modifiers(w,j,j+1,kind,out);
}
static void eca_phrase(const Knowledge*k,const NDWord*w,size_t n,size_t a,size_t z,ECARequest r,ECAPick*out){
    size_t lo=a;
    while(lo&& !eca_gap(w,lo)&&eca_mod_skip(w[lo-1].key))lo--;
    if(r.kind==ECA_KIND){
        NDWord t[EC_LIMIT];size_t tn=r.target.a?nd_words(r.target,t,EC_LIMIT):0;
        size_t x=lo;while(x<z&&ec_det(w[x].key))x++;
        if(tn&&x<z){
            bool same=lexical_noun_equal(w[z-1].key,t[tn-1].key);
            if(!same&&k->lexicon){
                LexClassResult cl=LEX_UNOBSERVED;
                same=lexicon_classify(k->lexicon,w[z-1].key,t[tn-1].key,&cl,NULL)&&cl==LEX_CONFIRMED;
            }
            if(same&&(x+1<z||!lexical_noun_equal(w[z-1].key,t[tn-1].key)))eca_pick(out,ec_words_span(w,x,z));
        }else if(x+1<z)eca_pick(out,ec_words_span(w,x,z));
        return;
    }
    eca_scan_modifiers(w,lo,z-1,r.kind,out);
    eca_find_post(w,n,z,r.kind,out);
}
bool reading_exp_context_attribute(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!ec_valid(k,b,i,q,out,p))return true;
    *p=false;ECARequest r=eca_parse(q);
    if(!r.kind)return true;
    ECPrior prior=ec_prior(i,b);
    if(!prior.accepted)return true;
    ECEntity entity={0};bool from_answer=ec_accepted_entity(&prior,k,b,&entity);
    if(!from_answer){
        /* A prior accepted nominal phrase may begin with an explicit
           cardinal, which the generic entity binder refuses. */
        NDWord pq[EC_LIMIT],aw[EC_LIMIT];size_t pn=nd_words(nd_question(nd_text(prior.question)),pq,EC_LIMIT);
        size_t an=nd_words(nd_question(nd_text(prior.answer)),aw,EC_LIMIT);
        if(pn&&ND_IS(pq[0].key,"what","which","who")&&an>1&&ec_np(k,aw,0,an)&&ec_literal(nd_text(prior.proof),nd_text(prior.answer))){
            entity.text=nd_question(nd_text(prior.answer));entity.valid=true;
        }else entity=ec_question_actor(k,b,prior.question);
    }
    if(!entity.valid||!ec_literal(nd_text(prior.proof),entity.text))return true;
    NDWord term[EC_LIMIT];size_t tn=nd_words(entity.text,term,EC_LIMIT),t=0;
    while(t<tn&&ec_det(term[t].key))t++;
    if(tn<=t)return true;
    ECAPick pick={0};NDSpan s={0};const char*cur=prior.proof,*z=cur+strlen(cur);
    while(nd_next_sentence(&cur,z,&s)&&!pick.conflict){
        NDWord w[EC_LIMIT];size_t n=nd_words(s,w,EC_LIMIT);
        if(!n||nd_suffix(s,"?"))continue;
        for(size_t j=0;j+tn-t<=n;j++)if(nd_words_equal(w+j,tn-t,term+t,tn-t)){
            bool contiguous=true;
            for(size_t x=j+1;x<j+tn-t;x++)if(eca_gap(w,x))contiguous=false;
            if(contiguous)eca_phrase(k,w,n,j,j+tn-t,r,&pick);
        }
    }
    if(!pick.valid||pick.conflict)return true;
    const char*value=pick.value;
    if(r.polar){
        if(!ec_exact(nd_text(value),r.claim))return true;
        value="一致";
    }
    bool ok=evidence_add(out,value,"先行確定名詞句の明示属性",prior.proof,"exp-context-nominal-attribute-v1");
    if(ok&&out->n)*p=r.polar;
    return ok;
}
