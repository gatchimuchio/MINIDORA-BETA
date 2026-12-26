/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_polar_private.h"

/* Conditional propositions themselves can be queried. A hypothetical
 * consequence is not emitted as a fact of the actual passage. */
typedef enum {C2_SUFF=1,C2_NEC,C2_BOTH} C2Relation;
typedef struct {char actor[320],verb[80],tail[512];int form;bool neg,valid;} C2Atom;
typedef struct {C2Atom premise,result;C2Relation rel;bool valid;} C2Rule;
typedef struct {size_t ca,cz,ra,rz;C2Relation rel;bool unless,inverted,valid;} C2Split;
static int c2_aux(const char*s){
    static const char*const a[]={"do","does","did","is","am","are","was","were","has","have","had","can","could","will","would","may","might","must","should","shall"};
    for(size_t j=0;j<sizeof a/sizeof*a;j++)if(!strcmp(s,a[j])){
        if(j==0||j==1)return 1;
        if(j==2)return 2;
        if(j>=3&&j<=5)return 3;
        if(j>=6&&j<=7)return 4;
        if(j==8||j==9)return 5;
        if(j==10)return 6;
        return (int)j+1;
    }return 0;
}
static bool c2_copy(const EpTokens*t,EpRange r,char*out,size_t cap,bool actor){
    if(r.a==r.z){*out=0;return !actor;}
    if(r.z>t->n||r.a>r.z)return false;
    if(actor&&!ep_np(t,r,true))return false;
    if(actor&&ep_det(t->w[r.a].k))r.a++;
    ChatBuf b={0};
    for(size_t j=r.a;j<r.z;j++){
        if(ep_uncertain(t->w[j].k)||ep_conj(t->w[j].k)||ep_neg(t->w[j].k)||EP_IS(t->w[j].k,"who","which","whom","that")){free(b.s);return false;}
        if((j>r.a&&!cb_add(&b," "))||!cb_add(&b,t->w[j].k)){free(b.s);return false;}
    }
    if(!b.s||b.n>=cap){free(b.s);return false;}
    snprintf(out,cap,"%s",b.s);free(b.s);return true;
}
static bool c2_pred(const Knowledge*k,const EpTokens*t,size_t v,size_t z,const char*aux,C2Atom*a){
    if(v>=z)return false;
    if(ep_eq(t,v,"not")||ep_eq(t,v,"never")){if(a->neg)return false;a->neg=true;v++;}
    while(v<z&&ep_adv(t->w[v].k))v++;
    if(v>=z)return false;
    if(ep_be(aux)){
        a->form=c2_aux(aux);snprintf(a->verb,sizeof a->verb,"be");
        return c2_copy(t,(EpRange){v,z},a->tail,sizeof a->tail,false);
    }
    unsigned forms=LX_BASE;
    if(EP_IS(aux,"has","have","had"))forms=LX_PART;
    else if(!*aux)forms=a->form==2?LX_PAST:LX_BASE|LX_THIRD;
    if(!ep_lemma(k,t->w[v].k,forms,NULL,a->verb))return false;
    return c2_copy(t,(EpRange){v+1,z},a->tail,sizeof a->tail,false);
}
static bool c2_declarative(const Knowledge*k,const EpTokens*t,size_t begin,size_t end,C2Atom*out){
    if(end<=begin+1)return false;
    for(size_t j=begin+1;j<end&&j-begin<=10;j++){
        C2Atom p={0};if(!c2_copy(t,(EpRange){begin,j},p.actor,sizeof p.actor,true))continue;
        const char*aux=t->w[j].k;size_t v=j;
        p.form=c2_aux(aux);
        if(p.form)v++;
        else{
            char past[80],now[80];
            bool a=ep_lemma(k,aux,LX_PAST,NULL,past),b=ep_lemma(k,aux,LX_BASE|LX_THIRD,NULL,now);
            if(a==b)continue;
            p.form=a?2:1;aux="";
        }
        if(c2_pred(k,t,v,end,aux,&p)){p.valid=true;*out=p;return true;}
    }return false;
}
static bool c2_interrogative(const Knowledge*k,const EpTokens*t,size_t begin,size_t end,C2Atom*out){
    if(end<=begin+2)return false;
    const char*aux=t->w[begin].k;int form=c2_aux(aux);if(!form)return false;
    size_t a=begin+1;bool neg=ep_eq(t,a,"not");if(neg)a++;
    for(size_t j=a+1;j<end&&j-a<=10;j++){
        C2Atom p={0};p.form=form;p.neg=neg;
        if(!c2_copy(t,(EpRange){a,j},p.actor,sizeof p.actor,true))continue;
        if(c2_pred(k,t,j,end,aux,&p)){p.valid=true;*out=p;return true;}
    }return false;
}
static C2Split c2_split(const EpTokens*t,bool question){
    C2Split s={0};if(t->bad||t->n<4)return s;
    size_t marker=t->n,after=t->n,before=t->n;
    for(size_t j=0;j<t->n;j++){
        if(!EP_IS(t->w[j].k,"if","unless"))continue;
        if(marker!=t->n)return s;
        marker=j;before=j;after=j+1;s.unless=ep_eq(t,j,"unless");s.rel=C2_SUFF;
        if(ep_eq(t,j,"if")&&ep_eq(t,j+1,"and")&&ep_eq(t,j+2,"only")&&ep_eq(t,j+3,"if")){s.rel=C2_BOTH;after=j+4;j+=3;}
        else if(j&&ep_eq(t,j-1,"only")){s.rel=C2_NEC;before=j-1;}
        else if(j&&ep_eq(t,j-1,"even"))before=j-1;
    }
    if(marker==t->n||after>=t->n)return s;
    if(before==0){
        size_t boundary=t->n;
        for(size_t j=after+1;j<t->n;j++)if(t->w[j].comma||ep_eq(t,j,"then")){boundary=j;break;}
        if(boundary==t->n)return s;
        s.ca=after;s.cz=boundary;s.ra=boundary+(ep_eq(t,boundary,"then")?1u:0u);s.rz=t->n;
    }else{
        s.ra=0;s.rz=before;s.ca=after;s.cz=t->n;
    }
    s.inverted=question;
    s.valid=s.ca<s.cz&&s.ra<s.rz;return s;
}
static bool c2_person_candidate(const Knowledge*k,const char*s){
    EpTokens t=ep_tokens((EpSpan){s,s+strlen(s)});
    if(!t.n)return false;
    const char*h=t.w[t.n-1].k;
    if(EP_IS(h,"man","woman","boy","girl","mother","father","person","teacher","worker","student","doctor","person","driver","child","friend","sister","brother"))return true;
    LexClassResult r=LEX_UNOBSERVED;
    return k->lexicon&&lexicon_classify(k->lexicon,h,"person",&r,NULL)&&r==LEX_CONFIRMED;
}
static void c2_resolve(const Knowledge*k,const EpTokens*t,C2Split s,C2Rule*r){
    if(!EP_IS(r->result.actor,"he","she","they","it")||ep_pron(r->premise.actor))return;
    if(ep_eq(t,s.ca,"there"))return;
    /* A same-clause pronoun inherits the sole compatible explicit
       antecedent, never a name's presumed sex. */
    if(EP_IS(r->result.actor,"he","she")){
        bool person=c2_person_candidate(k,r->premise.actor)||t->w[s.ca].name;
        if(!person)return;
        for(size_t j=s.ca+1;j<s.cz;j++){
            if(t->w[j].name||c2_person_candidate(k,t->w[j].k))return;
        }
    }else if(ep_in(r->result.actor,(const char*const[]){"they",NULL})){
        EpTokens a=ep_tokens((EpSpan){r->premise.actor,r->premise.actor+strlen(r->premise.actor)});
        if(!a.n||!lexical_nominal_plural(a.w[a.n-1].k))return;
    }else return; /* impersonal "it" and object antecedents are not guessed */
    snprintf(r->result.actor,sizeof r->result.actor,"%s",r->premise.actor);
}
static C2Rule c2_rule(const Knowledge*k,const EpTokens*t,bool question){
    C2Rule r={0};C2Split s=c2_split(t,question);if(!s.valid)return r;
    r.rel=s.rel;
    if(!c2_declarative(k,t,s.ca,s.cz,&r.premise))return r;
    if(s.unless)r.premise.neg=!r.premise.neg;
    if(question){if(!c2_interrogative(k,t,s.ra,s.rz,&r.result))return r;}
    else if(!c2_declarative(k,t,s.ra,s.rz,&r.result))return r;
    c2_resolve(k,t,s,&r);r.valid=true;return r;
}
static bool c2_same(const C2Atom*a,const C2Atom*b){
    return a->valid&&b->valid&&a->form==b->form&&!strcmp(a->actor,b->actor)&&!strcmp(a->verb,b->verb)&&!strcmp(a->tail,b->tail);
}
static int c2_match(const C2Rule*q,const C2Rule*s){
    if(!q->valid||!s->valid)return 0;
    if(q->rel!=s->rel&&s->rel!=C2_BOTH)return 0;
    if(!c2_same(&q->premise,&s->premise)||q->premise.neg!=s->premise.neg||!c2_same(&q->result,&s->result))return 0;
    /* For necessity, an opposite consequent is not a contradiction
       of the necessary condition. Sufficiency supports direct polarity. */
    if(q->rel==C2_NEC||q->rel==C2_BOTH)return q->result.neg==s->result.neg?1:0;
    return q->result.neg==s->result.neg?1:-1;
}
bool reading_exp2_polar_counterfactual(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!q||!out||!polar||out->n||strlen(body)>65536||strlen(q)>4096)return true;
    *polar=false;EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});C2Rule request=c2_rule(k,&qt,true);if(!request.valid)return true;
    EpPick pick={0};const char*p=body;EpSpan s;size_t count=0;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s))continue;
        EpTokens t=ep_tokens(s);bool bad=t.bad;
        for(size_t j=0;j<t.n;j++)if(ep_report(t.w[j].k)||EP_IS(t.w[j].k,"perhaps","probably","maybe","apparently","allegedly","supposedly")){bad=true;break;}
        if(bad)continue;
        C2Rule r=c2_rule(k,&t,false);ep_pick(&pick,c2_match(&request,&r),s,(EpSpan){0});
    }
    return ep_finish(&pick,out,polar,"提示資料（条件命題・反事実・必要十分の座標）","reading-exp2-polar-counterfactual-v1");
}
