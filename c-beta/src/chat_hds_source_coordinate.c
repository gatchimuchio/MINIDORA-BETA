/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_meaning.h"
#include "chat_exp_polar_private.h"

/* Independent observation of matrix-event coordinates. Query anchoring
   does not turn a matching word into an asserted fact: each participant,
   predicate, polarity, adjunct and source position is checked together.
   This provider is deliberately independent of completeness of DocGraph. */
enum {SC_A, SC_OBJ, SC_TIME, SC_PLACE, SC_TO, SC_FROM, SC_WITH, SC_FOR, SC_ABOUT, SC_MANNER, SC_AFTER, SC_BEFORE, SC_SLOTS};
typedef struct {EpRange span[SC_SLOTS];bool negative,past;size_t verb;} ScFrame;
typedef struct {ScFrame f;int ask;char lemma[80];bool polar;} ScRequest;
typedef struct {char *value,*proof;bool conflict;} ScResult;
typedef struct {EpSpan proof;unsigned distance;} ScAnchor;

static char *sc_copy(const char *a,size_t n){char *p=malloc(n+1);if(p){memcpy(p,a,n);p[n]=0;}return p;}
static bool sc_suffix(const char*s,const char*x){
    size_t n=strlen(s),m=strlen(x);return n>m&&!strcmp(s+n-m,x);
}
static bool sc_adverb(const char*s){
    return ep_adv(s)||EP_IS(s,"well","badly","together","alone","away","again","straight")||
        (sc_suffix(s,"ly")&&!EP_IS(s,"family","only","friendly","early","likely","lonely","lovely","daily","weekly","monthly"));
}
static bool sc_timeword(const char*s){
    return EP_IS(s,"morning","afternoon","evening","night","midnight","noon","dawn","dusk","sunrise","sunset","day","days","week","weeks","month","months","year","years","hour","hours","minute","minutes","second","seconds","spring","summer","autumn","fall","winter","Monday","monday","tuesday","wednesday","thursday","friday","saturday","sunday","january","february","march","april","may","june","july","august","september","october","november","december","yesterday","today","tomorrow","weekend");
}
static bool sc_time(const EpTokens*t,size_t a,size_t z){
    if(a>=z)return false;
    if(EP_IS(t->w[a].k,"the","a","an","every","next","last","this","that","following","previous","early","late"))a++;
    for(size_t j=a;j<z;j++){
        if(sc_timeword(t->w[j].k))return true;
        if(strlen(t->w[j].k)==4&&strspn(t->w[j].k,"0123456789")==4)return true;
    }
    return false;
}
static bool sc_barrier(const EpTokens*t,size_t a,size_t z){
    for(size_t j=a;j<z;j++){
        const char*s=t->w[j].k;
        if(ep_uncertain(s)||EP_IS(s,"whether","if","unless","or","nor","although","though","whereas","because","instead","rather","otherwise","without","except","until","since","while","could","would","may","might","should","must","will","shall","can"))return true;
    }
    return false;
}
static bool sc_nominal(const EpTokens*t,size_t a,size_t z,bool pronoun){
    if(a>=z||z-a>20||sc_barrier(t,a,z))return false;
    if(ep_pron(t->w[a].k))return pronoun&&a+1==z;
    for(size_t j=a;j<z;j++){
        const char*s=t->w[j].k;
        if((j>a&&t->w[j].comma)||ep_aux(s)||ep_neg(s)||ep_conj(s)||ep_pron(s)||
            (ep_prep(s)&&!ep_eq(t,j,"of"))||sc_adverb(s)||EP_IS(s,"who","whom","which","where","when","what","why","how","there","here","that"))return false;
    }
    return !ep_det(t->w[z-1].k)&&!ep_eq(t,z-1,"of");
}
static bool sc_has(EpRange x){return x.z>x.a;}
static bool sc_set(ScFrame*f,int slot,size_t a,size_t z){
    if(a>=z||sc_has(f->span[slot]))return false;
    f->span[slot]=(EpRange){a,z};return true;
}
static int sc_marker(const EpTokens*t,size_t j,size_t end){
    const char*s=t->w[j].k;
    if(EP_IS(s,"to","into","onto","towards","toward"))return SC_TO;
    if(ep_eq(t,j,"from"))return SC_FROM;
    if(EP_IS(s,"in","on","at","during","around","by","before","after")){
        if(ep_eq(t,j,"before")||ep_eq(t,j,"after"))return ep_eq(t,j,"after")?SC_AFTER:SC_BEFORE;
        if(ep_eq(t,j,"during")||sc_time(t,j+1,end))return SC_TIME;
        return ep_eq(t,j,"by")?SC_WITH:SC_PLACE;
    }
    if(EP_IS(s,"under","over","near","inside","outside","beside","behind","beneath","across","through","between","among"))return SC_PLACE;
    if(ep_eq(t,j,"with"))return SC_WITH;
    if(ep_eq(t,j,"for"))return SC_FOR;
    if(ep_eq(t,j,"about"))return SC_ABOUT;
    return -1;
}
/* Temporal expressions are contiguous local groups; testing the entire
   remainder would confuse a later time with an earlier place. */
static size_t sc_next(const EpTokens*t,size_t j,size_t z){
    size_t x=j+1;
    while(x<z&&!t->w[x].comma&&!ep_conj(t->w[x].k)&&
          (sc_marker(t,x,x+1)<0||ep_eq(t,x,"of"))&&!sc_adverb(t->w[x].k)&&
          !(ep_eq(t,x,"every")&&sc_time(t,x,z)))x++;
    return x;
}
static bool sc_part(const Knowledge*k,const EpTokens*t,size_t a,size_t z){
    if(a>=z||sc_barrier(t,a,z)||!lexical_verb_known(k,t->w[a].k,LX_ING))return false;
    for(size_t j=a+1;j<z;j++)if(t->w[j].comma||ep_conj(t->w[j].k)||ep_aux(t->w[j].k)||ep_neg(t->w[j].k)||EP_IS(t->w[j].k,"who","which","that"))return false;
    return true;
}
/* Ordered suffix: one direct argument, zero or more explicitly marked
   coordinates. No omitted object or PP is manufactured. */
static bool sc_tail(const Knowledge*k,const EpTokens*t,size_t a,size_t z,ScFrame*f,bool request,int ask){
    while(a<z){
        if(t->w[a].comma||ep_conj(t->w[a].k)||ep_aux(t->w[a].k)||ep_neg(t->w[a].k))return false;
        if(sc_adverb(t->w[a].k)){
            if(!sc_set(f,SC_MANNER,a,a+1))return false;
            a++;continue;
        }
        if((EP_IS(t->w[a].k,"every","last","next","this","yesterday","today","tomorrow")||sc_timeword(t->w[a].k))&&sc_time(t,a,sc_next(t,a,z))){
            size_t e=sc_next(t,a,z);if(!sc_set(f,SC_TIME,a,e))return false;a=e;continue;
        }
        /* "home" is an explicitly unmarked destination, and not the
           possessed home in ordinary object expressions. */
        if(ep_eq(t,a,"home")&&a+1==z&&(sc_has(f->span[SC_OBJ])||(request&&ask==SC_OBJ))){
            if(!sc_set(f,SC_TO,a,a+1))return false;
            a++;continue;
        }
        size_t e=sc_next(t,a,z);int slot=sc_marker(t,a,e);
        if(slot>=0){
            if(a+1==z&&request&&ask==slot)return sc_set(f,slot,a,a+1);
            if(a+1>=e)return false;
            if(slot==SC_AFTER||slot==SC_BEFORE){
                if(!sc_part(k,t,a+1,e)&&!sc_nominal(t,a+1,e,false))return false;
            }else if(!sc_nominal(t,a+1,e,true))return false;
            if(slot==SC_TO&&ep_eq(t,a,"to")&&
               !t->w[a+1].name&&!ep_det(t->w[a+1].k)&&
               lexical_verb_known(k,t->w[a+1].k,LX_BASE))return false;
            if(!sc_set(f,slot,a,e))return false;
        }else{
            /* Split a trailing unmarked temporal adjunct from the theme. */
            for(size_t x=a+1;x<e;x++){
                if((EP_IS(t->w[x].k,"every","last","next","this","yesterday","today","tomorrow")&&sc_time(t,x,e))||
                   (x+1==z&&ep_eq(t,x,"home"))){e=x;break;}
            }
            if(!sc_nominal(t,a,e,true)||!sc_set(f,SC_OBJ,a,e))return false;
        }
        a=e;
    }
    return true;
}
static bool sc_request(const Knowledge*k,const EpTokens*t,size_t verb,ScRequest*r){
    *r=(ScRequest){0};r->ask=-1;
    if(t->n<3||t->bad||sc_barrier(t,0,t->n))return false;
    size_t aux=0;
    if(ep_eq(t,0,"what")||ep_eq(t,0,"who")||ep_eq(t,0,"whom")||ep_eq(t,0,"where")||ep_eq(t,0,"when")||ep_eq(t,0,"how")){
        aux=1;r->ask=ep_eq(t,0,"where")?SC_PLACE:ep_eq(t,0,"when")?SC_TIME:ep_eq(t,0,"how")?SC_MANNER:SC_OBJ;
    }else r->polar=true;
    if(aux==1&&verb==1&&EP_IS(t->w[0].k,"who","what")&&!ep_aux(t->w[1].k)){
        if(!ep_lemma(k,t->w[verb].k,LX_PAST,NULL,r->lemma)){
            if(!ep_lemma(k,t->w[verb].k,LX_BASE|LX_THIRD,NULL,r->lemma))return false;
        }else r->f.past=true;
        r->ask=SC_A;r->f.verb=verb;
        return sc_tail(k,t,verb+1,t->n,&r->f,true,r->ask);
    }
    if(!ep_do(t->w[aux].k)||verb<=aux+1||verb>=t->n)return false;
    if(!ep_lemma(k,t->w[verb].k,LX_BASE,t->w[verb].k,r->lemma))return false;
    size_t a=aux+1,z=verb;
    if(z>a&&ep_eq(t,z-1,"not")){r->f.negative=true;z--;}
    if(!sc_nominal(t,a,z,false))return false;
    r->f.verb=verb;r->f.past=ep_eq(t,aux,"did");r->f.span[SC_A]=(EpRange){a,z};
    if(!r->polar&&r->f.negative)return false;
    if(!r->polar&&r->ask==SC_OBJ&&verb+1<t->n){
        int last=sc_marker(t,t->n-1,t->n);
        if(last>=0&&(ep_eq(t,0,"who")||ep_eq(t,0,"whom")||ep_eq(t,0,"what")))r->ask=last;
    }
    if(!sc_tail(k,t,verb+1,t->n,&r->f,true,r->ask))return false;
    if(r->ask>=0&&sc_has(r->f.span[r->ask])&&r->f.span[r->ask].z-r->f.span[r->ask].a!=1)return false;
    /* Object/recipient WH requires the actual grammatical vacancy. */
    if(r->ask==SC_OBJ&&sc_has(r->f.span[SC_OBJ]))return false;
    return true;
}
static bool sc_measure_marker(int role,const EpTokens*t,EpRange a){
    return role!=SC_PLACE&&role!=SC_TIME&&role!=SC_MANNER&&sc_has(a)&&sc_marker(t,a.a,a.z)==role;
}
static EpRange sc_value_range(int role,const EpTokens*t,EpRange a){
    if(sc_has(a)&&sc_marker(t,a.a,a.z)==role&&a.a+1<a.z)a.a++;
    return a;
}
static bool sc_coord_same(int role,const EpTokens*q,EpRange a,const EpTokens*s,EpRange b){
    if(!sc_has(b))return false;
    /* Spatial prepositions are not generally interchangeable. */
    if(role==SC_PLACE||role==SC_TIME){
        bool am=sc_marker(q,a.a,a.z)==role,bm=sc_marker(s,b.a,b.z)==role;
        if(am!=bm||(am&&strcmp(q->w[a.a].k,s->w[b.a].k)))return false;
    }
    bool am=sc_measure_marker(role,q,a),bm=sc_measure_marker(role,s,b);
    if(am!=bm)return false;
    if(am&&strcmp(q->w[a.a].k,s->w[b.a].k))return false;
    a=sc_value_range(role,q,a);b=sc_value_range(role,s,b);
    return ep_same(q,a,s,b,false);
}
static bool sc_time_group(const EpTokens*t,size_t a,size_t z){
    if(z<=a||z-a>10||!sc_time(t,a,z))return false;
    for(size_t j=a;j<z;j++){
        const char*w=t->w[j].k;
        if(sc_timeword(w)||isdigit((unsigned char)w[0])||
           EP_IS(w,"the","a","an","of","every","next","last","this","that","following","previous","early","late","first","second","third","fourth","fifth","sixth","seventh","eighth","ninth","tenth","two","three","four","five","six","seven","eight","nine","ten","half","past","o'clock"))continue;
        return false;
    }
    return true;
}
static bool sc_front(const Knowledge*k,const EpTokens*t,size_t end,ScFrame*f){
    if(!end)return true;
    int slot=sc_marker(t,0,end);
    if(slot<0){if(!sc_time(t,0,end))return false;slot=SC_TIME;}
    if(slot!=SC_TIME&&slot!=SC_PLACE&&slot!=SC_BEFORE&&slot!=SC_AFTER&&slot!=SC_WITH)return false;
    if(slot==SC_BEFORE||slot==SC_AFTER){
        if(!sc_part(k,t,1,end)&&!sc_nominal(t,1,end,false))return false;
    }else{
        size_t a=sc_marker(t,0,end)==slot?1:0;
        if(slot==SC_TIME){if(!sc_time_group(t,a,end))return false;}
        else if(!sc_nominal(t,a,end,false))return false;
    }
    return sc_set(f,slot,0,end);
}
static bool sc_source(const Knowledge*k,const EpTokens*t,const EpTokens*q,const ScRequest*r,size_t actor,size_t verb,size_t end,ScFrame*f,const ScAnchor*anchor){
    *f=(ScFrame){0};f->past=r->f.past;
    if(actor>=verb||verb>=end||sc_barrier(t,0,end)||!sc_front(k,t,actor,f))return false;
    size_t z=verb;
    /* Local finite do-negation and explicit pre-verbal manner. */
    while(z>actor&&sc_adverb(t->w[z-1].k))z--;
    if(z<verb&&!sc_set(f,SC_MANNER,z,verb))return false;
    unsigned forms=r->f.past?LX_PAST:LX_BASE|LX_THIRD;
    if(z>=actor+2&&ep_eq(t,z-1,"not")&&ep_do(t->w[z-2].k)){
        if(ep_eq(t,z-2,"did")!=r->f.past)return false;
        forms=LX_BASE;f->negative=true;z-=2;
    }
    bool bound=anchor&&anchor->proof.a&&r->ask!=SC_A&&z==actor+1&&EP_IS(t->w[actor].k,"he","she");
    if(!ep_lemma(k,t->w[verb].k,forms,r->lemma,NULL)||
       (!bound&&!sc_nominal(t,actor,z,false))||
       (!bound&&r->ask!=SC_A&&!ep_same(q,r->f.span[SC_A],t,(EpRange){actor,z},false)))return false;
    f->span[SC_A]=(EpRange){actor,z};f->verb=verb;
    if(!sc_tail(k,t,verb+1,end,f,false,-1))return false;
    return true;
}
static char *sc_slice(const EpTokens*t,EpRange a){
    if(!sc_has(a))return NULL;
    return sc_copy(t->w[a.a].raw.a,(size_t)(t->w[a.z-1].raw.z-t->w[a.a].raw.a));
}
static bool sc_consider(const EpTokens*q,const ScRequest*r,const EpTokens*s,const ScFrame*f,EpSpan source,ScResult*pick,const ScAnchor*anchor){
    for(int j=1;j<SC_SLOTS;j++){
        if(j==r->ask){
            EpRange m=r->f.span[j];
            if(sc_has(m)&&(!sc_has(f->span[j])||strcmp(q->w[m.a].k,s->w[f->span[j].a].k)))return true;
            continue;
        }
        if(sc_has(r->f.span[j])&&!sc_coord_same(j,q,r->f.span[j],s,f->span[j]))return true;
    }
    if(!r->polar&&f->negative)return true;
    if(r->polar&&f->negative){
        /* An explicitly negated restricted event does not refute every
           event of that verb. Keep all restrictions in the negation. */
        for(int j=1;j<SC_SLOTS;j++)if(sc_has(f->span[j])&&!sc_has(r->f.span[j]))return true;
    }
    char*v=NULL;
    if(r->polar)v=chat_dup(f->negative==r->f.negative?"一致":"反証");
    else {
        int slot=r->ask;EpRange a=f->span[slot];
        if(slot==SC_PLACE&&!sc_has(a)&&sc_has(f->span[SC_TO])){slot=SC_TO;a=f->span[slot];}
        if(!sc_has(a))return true;
        a=sc_value_range(slot,s,a);
        if(a.z-a.a==1&&ep_pron(s->w[a.a].k))return true;
        v=sc_slice(s,a);
    }
    if(!v)return false;
    if(pick->value){if(!hm_same(pick->value,v))pick->conflict=true;free(v);return true;}
    pick->value=v;
    EpRange actor=f->span[SC_A];
    if(anchor&&anchor->proof.a&&actor.z==actor.a+1&&EP_IS(s->w[actor.a].k,"he","she")){
        ChatBuf proof={0};
        bool ok=cb_addn(&proof,anchor->proof.a,(size_t)(anchor->proof.z-anchor->proof.a))&&
                cb_add(&proof,"\n")&&cb_addn(&proof,source.a,(size_t)(source.z-source.a));
        if(!ok){free(proof.s);return false;}
        pick->proof=cb_take(&proof);
    }else pick->proof=sc_copy(source.a,(size_t)(source.z-source.a));
    return pick->proof!=NULL;
}
/* Same-subject coordination: the first complete asserted clause
   licenses the grammatical subject of the next finite conjunct. The
   source clause itself, not a generated paraphrase, is the evidence. */
static bool sc_conjuncts(const Knowledge*k,const EpTokens*q,const ScRequest*r,
                         const EpTokens*t,EpSpan source,ScResult*pick){
    if(!r->f.past)return true; /* avoid plural noun / present-verb homographs */
    unsigned forms=LX_PAST;
    for(size_t first=1;first+2<t->n;first++){
        if(!ep_lemma(k,t->w[first].k,forms,NULL,NULL)||
           !sc_nominal(t,0,first,false)||
           (r->ask!=SC_A&&!ep_same(q,r->f.span[SC_A],t,(EpRange){0,first},false)))continue;
        if(ep_report(t->w[first].k))continue;
        for(size_t j=first+1;j+2<t->n;j++){
            if(!ep_eq(t,j,"and")||!ep_lemma(k,t->w[j+1].k,forms,NULL,NULL))continue;
            ScFrame prior={0},next={0};
            prior.span[SC_A]=next.span[SC_A]=(EpRange){0,first};
            prior.verb=first;next.verb=j+1;prior.past=next.past=true;
            if(!sc_tail(k,t,first+1,j,&prior,false,-1)||
               !sc_tail(k,t,j+2,t->n,&next,false,-1))continue;
            /* An actual complement in the second clause distinguishes
               it from a coordinated nominal or particle. */
            bool filled=false;for(int x=1;x<SC_SLOTS;x++)filled|=sc_has(next.span[x]);
            if(!filled)continue;
            if(ep_lemma(k,t->w[first].k,forms,r->lemma,NULL)&&
               !sc_consider(q,r,t,&prior,source,pick,NULL))return false;
            if(ep_lemma(k,t->w[j+1].k,forms,r->lemma,NULL)&&
               !sc_consider(q,r,t,&next,source,pick,NULL))return false;
        }
    }
    return true;
}
/* A fronted adjunct must be an observed matrix coordinate, not a
   discarded prefix. A comma alone does not prove the actor boundary. */
static bool sc_sentence(const Knowledge*k,const EpTokens*q,const ScRequest*r,EpSpan source,ScResult*pick,const ScAnchor*anchor){
    if(!ep_clean(source))return true;
    EpTokens t=ep_tokens(source);if(t.bad||!t.n||sc_barrier(&t,0,t.n))return true;
    size_t starts[EP_MAX],ns=1;starts[0]=0;
    for(size_t j=1;j<t.n;j++)if(t.w[j].comma||
        (j<18&&sc_marker(&t,0,j)>=0&&r->ask!=SC_A))starts[ns++]=j;
    for(size_t j=0;j<ns;j++){
        size_t a=starts[j];if(a>=t.n)continue;
        for(size_t v=a+1;v<t.n&&v<a+22;v++){
            if(t.w[v].comma)break;
            ScFrame f;
            if(sc_source(k,&t,q,r,a,v,t.n,&f,anchor)&&!sc_consider(q,r,&t,&f,source,pick,anchor))return false;
        }
    }
    return sc_conjuncts(k,q,r,&t,source,pick);
}
/* A local antecedent is an observed matrix subject, not a name-gender
   lookup. Other explicit person mentions, names, report/conditional
   scope, paragraph changes and distance end the binding. */
static bool sc_person_candidate(const Knowledge*k,const EpTokens*t,size_t j){
    const char*w=t->w[j].k;
    if(t->w[j].name||EP_IS(w,"he","she","they","him","her","them","his","their","someone","somebody","anyone","anybody","person","people","man","woman","boy","girl","child","friend","sister","brother","mother","father","teacher","editor","director","doctor","nurse","manager","clerk","owner","worker","assistant","student"))return true;
    if(ep_det(w)||ep_prep(w)||ep_aux(w)||sc_adverb(w)||ep_conj(w)||ep_eq(t,j,"it"))return false;
    LexClassResult type=LEX_UNOBSERVED;
    return lexicon_classify(k->lexicon,w,"person",&type,NULL)&&type==LEX_CONFIRMED;
}
static bool sc_finite_observed(const Knowledge*k,const char*s){
    LexVerbs v={0};
    if(!lexical_verbs(k,s,&v)||v.limited)return false;
    for(size_t j=0;j<v.count;j++)if(v.candidates[j].known&&(v.candidates[j].forms&(LX_PAST|LX_THIRD|LX_BASE)))return true;
    return false;
}
static void sc_anchor_update(const Knowledge*k,const EpTokens*q,const ScRequest*r,
                             EpSpan source,ScAnchor*a){
    if(r->ask==SC_A||!sc_has(r->f.span[SC_A])||!ep_clean(source)){*a=(ScAnchor){0};return;}
    EpRange qr=r->f.span[SC_A];
    /* Explicit proper-name operand; do not resolve descriptions by rank. */
    for(size_t j=qr.a;j<qr.z;j++)if(!q->w[j].name){*a=(ScAnchor){0};return;}
    EpTokens t=ep_tokens(source);
    if(t.bad||!t.n||sc_barrier(&t,0,t.n)){*a=(ScAnchor){0};return;}
    for(size_t j=1;j<t.n&&j<12;j++){
        if(!ep_same(q,qr,&t,(EpRange){0,j},false)||
           !sc_finite_observed(k,t.w[j].k)||ep_report(t.w[j].k))continue;
        bool another=false;
        for(size_t x=j+1;x<t.n;x++)if(sc_person_candidate(k,&t,x)){another=true;break;}
        if(!another){*a=(ScAnchor){source,0};return;}
    }
    if(a->proof.a&&a->distance==0&&ep_eq(&t,0,"it")){
        for(size_t j=1;j<t.n;j++)if(sc_person_candidate(k,&t,j)){*a=(ScAnchor){0};return;}
        a->proof.z=source.z;a->distance++;return;
    }
    *a=(ScAnchor){0};
}
bool hm_source_coordinate_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    if(!k||!k->lexicon||!g||!g->body||!q||!out||out->n||!polar||strlen(q)>1024)return true;
    EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});if(qt.bad||qt.n<3)return true;
    ScResult pick={0};bool ok=true;size_t n=0;bool p=false;
    for(size_t v=1;v<qt.n&&ok;v++){
        ScRequest r;if(!sc_request(k,&qt,v,&r))continue;
        const char*cursor=g->body;EpSpan source;ScAnchor anchor={0};
        n=0;
        while(ok){
            const char *begin=cursor;
            if(!ep_sentence(&cursor,&source))break;
            if(++n>CHAT_DOCUMENT_SEGMENTS){pick.conflict=true;break;}
            for(const char*x=begin;x<source.a;x++)if(*x=='\n')anchor=(ScAnchor){0};
            ok=sc_sentence(k,&qt,&r,source,&pick,&anchor);
            sc_anchor_update(k,&qt,&r,source,&anchor);
        }
        if(pick.value)p=r.polar;
    }
    if(ok&&pick.value&&!pick.conflict&&pick.proof&&hm_source_valid(g->body,pick.proof)){
        ok=evidence_add(out,pick.value,"提示資料（原文の事象座標）",pick.proof,"hds-source-coordinate-v1");
        if(ok)*polar=p;
    }
    free(pick.value);free(pick.proof);return ok;
}
