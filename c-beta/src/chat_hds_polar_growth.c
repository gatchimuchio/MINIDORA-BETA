/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_meaning.h"
#include "chat_exp_polar_private.h"

/* Source-bound proposition growth.  Grammatical normalization is only a
 * coordinate operation: all evidence is a complete immutable source unit.
 * No negative is inferred from missing observations or a different object.
 * Polarity is carried independently of subject, patient, time and aspect. */
#define PG_PARTS 12u
#define PG_QUERIES 24u
#define PG_DEPTH 5u
typedef enum {PG_NONE,PG_DO,PG_BE,PG_HAVE,PG_CAN,PG_COULD,PG_WILL,PG_WOULD,PG_MUST,PG_SHOULD,PG_MAY,PG_MIGHT} PgAux;
enum {PG_SIMPLE=0,PG_PROGRESS=1,PG_PERFECT=2};
typedef struct {EpRange words;char prep[24];} PgPart;
typedef struct {
    EpRange actor,patient;PgPart part[PG_PARTS];size_t count;
    char verb[80],particle[24];int tense,aspect;PgAux modal;
    bool negative,passive,copula,never,recipient_passive;
    unsigned derived_roles;
} PgProp;
typedef struct {PgProp v[PG_QUERIES];size_t n;bool limited;} PgProps;
typedef struct {int tense;PgAux kind;} PgHead;
typedef enum {PG_WH_ACTOR,PG_WH_PATIENT,PG_WH_PLACE,PG_WH_TIME,PG_WH_MANNER,PG_WH_PREP,PG_WH_CAUSE,PG_WH_INSTRUMENT,PG_WH_DIRECTION} PgWhRole;
enum {PG_TRANSFER=1u,PG_ACTION_ADJUNCT=2u,PG_RELATIVE=4u,PG_PARTICIPIAL=8u,PG_INVARIANT=16u};
typedef struct {PgProp prop;EpRange type;PgWhRole ask;char prep[24];bool person;} PgWh;
typedef struct {PgWh v[PG_QUERIES];size_t n;bool limited;} PgWhSet;
typedef struct {EpSpan yes,no;bool failed;const PgWhSet*wh;Evidence*answers;bool overflow;PgPart front;EpRange cause;const char*old;bool corrected;} PgProof;
static bool pg_nonempty(EpRange r){return r.a<r.z;}
static bool pg_sep(const char*s){return EP_IS(s,"and","but","yet","so","because","although","though","whereas","while","when","if","unless","whether","or","nor","that","which","who","whom","whose");}
static bool pg_risky(const char*s){return EP_IS(s,"if","unless","whether","or","nor","perhaps","maybe","possibly","probably","apparently","allegedly","supposedly","hypothetically","almost","hardly","rarely","seldom","only","former","formerly","instead","rather","except","sometimes","likely","unlikely","supposed","possible","imaginary","fake","alleged");}
static bool pg_report(const char*s){return ep_report(s)||EP_IS(s,"suggest","suggests","suggested","assume","assumes","assumed","suppose","supposes","supposed","deny","denies","denied","agree","agrees","agreed","declare","declares","declared","announce","announces","announced","promise","promises","promised","fear","fears","feared","suspect","suspects","suspected","intend","intends","intended","expect","expects","expected","rumor","rumors","rumored","claim","claims","claimed");}
static bool pg_pronoun(const char*s){return ep_pron(s)||EP_IS(s,"his","her","its","their","our","my","your","hers","theirs","mine","ours","yours","himself","herself","itself","themselves","ourselves","myself","yourself","here","there");}
static bool pg_preposition(const char*s);
static bool pg_np(const EpTokens*t,EpRange r){
    if(!pg_nonempty(r)||r.z>t->n||r.z-r.a>18||ep_det(t->w[r.z-1].k))return false;
    for(size_t i=r.a;i<r.z;i++){
        const char*s=t->w[i].k;
        if((i>r.a&&t->w[i].comma)||(i>r.a&&ep_det(s)&&strcmp(t->w[i-1].k,"of"))||pg_pronoun(s)||ep_aux(s)||ep_neg(s)||pg_sep(s)||pg_risky(s)||ep_adv(s)||
           pg_preposition(s)||EP_IS(s,"all","each","every","some","any","both","many","most","several","either","neither"))return false;
    }
    return true;
}
/* Overtly coordinated noun phrases are one requested participant
 * expression, not a partial first member of the set. Lexical verbs in the
 * following constituent are not detached as noun phrases. */
static bool pg_np_group(const EpTokens*t,EpRange range){
    size_t a=range.a;bool seen=false;
    for(size_t i=a;i<range.z;i++)if(ep_eq(t,i,"and")){
        if(!pg_np(t,(EpRange){a,i})||i+1>=range.z||!(ep_det(t->w[i+1].k)||t->w[i+1].name))return false;
        a=i+1;seen=true;
    }
    return seen&&pg_np(t,(EpRange){a,range.z});
}
static bool pg_adv(const char*s){return ep_adv(s)||EP_IS(s,"carefully","directly","personally","firmly","clearly","quietly","rapidly","gently","deliberately","accidentally","immediately","successfully","easily","promptly","regularly","patiently","politely","actually","ever","really","only");}
static bool pg_phase(const char*s){return EP_IS(s,"not","never");}
static bool pg_time(const char*s){return EP_IS(s,"yesterday","today","tomorrow","tonight","now","then","later","earlier","recently","last","next","this","every","eventually","immediately","already","again","always","often","sometimes","usually","once","twice","afterwards","previously","formerly","yet");}
static bool pg_preposition(const char*s){return (ep_prep(s)&&strcmp(s,"of"))||EP_IS(s,"toward","towards","onto","along","beyond","within","past","despite");}
static PgHead pg_head(const char*s){
    if(ep_do(s))return(PgHead){!strcmp(s,"did")?2:1,PG_DO};
    if(ep_be(s))return(PgHead){EP_IS(s,"was","were")?2:1,PG_BE};
    if(EP_IS(s,"have","has","had"))return(PgHead){!strcmp(s,"had")?2:1,PG_HAVE};
    const char*const m[]={"can","could","will","would","must","should","may","might"};
    for(size_t i=0;i<sizeof m/sizeof*m;i++)if(!strcmp(s,m[i]))return(PgHead){3,(PgAux)(PG_CAN+i)};
    return(PgHead){0,PG_NONE};
}
static bool pg_lemma(const Knowledge*k,const char*s,unsigned allowed,char out[80]){
    if(pg_pronoun(s)||pg_sep(s)||pg_risky(s)||ep_neg(s)||pg_adv(s)||pg_time(s)||ep_det(s)||pg_report(s))return false;
    if(ep_lemma(k,s,allowed,NULL,out))return true;
    /* Possession/modal auxiliaries can themselves be the observed lexical
       relation, even when the lexical dictionary does not list a form. */
    if((allowed&LX_BASE)&&EP_IS(s,"have","do")){snprintf(out,80,"%s",s);return true;}
    if((allowed&LX_THIRD)&&EP_IS(s,"has","does")){snprintf(out,80,"%s",!strcmp(s,"has")?"have":"do");return true;}
    if((allowed&LX_PAST)&&EP_IS(s,"had","did")){snprintf(out,80,"%s",!strcmp(s,"had")?"have":"do");return true;}
    return false;
}
static bool pg_add(PgProp*p,EpRange r,const char*prep){
    if(!pg_nonempty(r)||p->count==PG_PARTS||strlen(prep)>=sizeof p->part[0].prep)return false;
    PgPart*x=p->part+p->count++;x->words=r;snprintf(x->prep,sizeof x->prep,"%s",prep);return true;
}
/* Consume asserted negation and explicit manner qualifiers. A manner
 * coordinate cannot be silently discarded on a negative proposition. */
static bool pg_mods(const EpTokens*t,size_t*i,size_t z,PgProp*p){
    bool seen=false;
    while(*i<z){const char*s=t->w[*i].k;
        if(pg_phase(s)){
            if(seen||p->negative||ep_eq(t,*i+1,"only"))return false;
            seen=true;p->negative=true;p->never=!strcmp(s,"never");(*i)++;
        }else if(pg_adv(s)||pg_time(s)){
            if((pg_risky(s)&&strcmp(s,"only"))||EP_IS(s,"last","next","this","every","always","often","usually","once","twice","formerly","previously"))break;
            if(!pg_add(p,(EpRange){*i,*i+1},"@modifier"))return false;
            (*i)++;
        }else break;
    }
    return true;
}
/* The particle belongs to predicate identity (not direction or manner).
 * Both continuous and split-object inflections preserve the same pair. */
static bool pg_particle(const char*verb,const char*part){
    static const struct {const char*verb,*part;} known[]={
        {"pick","up"},{"put","down"},{"put","away"},{"put","on"},{"take","off"},{"take","out"},{"take","up"},
        {"turn","on"},{"turn","off"},{"switch","on"},{"switch","off"},{"turn","down"},{"turn","up"},
        {"set","up"},{"look","up"},{"give","up"},{"give","back"},{"hand","in"},{"hand","out"},
        {"bring","back"},{"call","back"},{"carry","out"},{"check","in"},{"check","out"},
        {"break","down"},{"shut","down"},{"cut","off"},{"move","out"},{"come","back"},
        {"go","back"},{"walk","away"},{"run","away"},{"run","out"},{"throw","away"},{"write","down"}
    };
    for(size_t i=0;i<sizeof known/sizeof *known;i++)if(!strcmp(known[i].verb,verb)&&!strcmp(known[i].part,part))return true;
    return false;
}
/* Ditransitive syntax: the recipient and transferred participant are
 * distinct roles even when the preposition is elided. The verb licenses
 * this alternation; the second noun phrase must have its own boundary. */
static const char*pg_transfer_prep(const char*v){
    if(EP_IS(v,"give","send","lend","offer","show","tell","hand","pass","sell","write","award","pay","teach","promise","deliver","return"))return "to";
    if(EP_IS(v,"buy","make","bring","fetch","get","cook","prepare","find","build","save","order"))return "for";
    return NULL;
}
static bool pg_named_np(const EpTokens*t,EpRange r){
    if(!pg_nonempty(r))return false;
    for(size_t i=r.a;i<r.z;i++)if(!t->w[i].name||ep_det(t->w[i].k))return false;
    return true;
}
static bool pg_transfer_split(const EpTokens*t,EpRange both,const char*prep,PgProp*p){
    if(!prep||!pg_nonempty(both))return false;
    size_t cut=0;
    for(size_t i=both.a+1;i<both.z;i++){
        EpRange receiver={both.a,i},item={i,both.z};
        if(!pg_np(t,receiver)||!pg_np(t,item))continue;
        bool edge=ep_det(t->w[i].k)||(pg_named_np(t,receiver)&&receiver.z-receiver.a==1&&!t->w[i].name);
        if(!edge)continue;
        if(cut)return false;
        cut=i;
    }
    if(!cut)return false;
    p->patient=(EpRange){cut,both.z};p->derived_roles|=PG_TRANSFER;
    return pg_add(p,(EpRange){both.a,cut},prep);
}
/* Nonfinite clauses have a separate semantic role. Neither a purpose
 * nor a privative adjunct can turn into the patient's noun phrase or an
 * independently performed event. Only explicit grammatical markers are
 * accepted; the original span of the action remains the proof. */
static bool pg_action_marker(const Knowledge*k,const EpTokens*t,size_t i,size_t z,const char**role){
    *role=NULL;if(i+1>=z)return false;
    const char*s=t->w[i].k;
    if(ep_eq(t,i,"using")){
        size_t j=i+1;
        while(j<z&&!pg_preposition(t->w[j].k)&&!pg_adv(t->w[j].k)&&!pg_time(t->w[j].k)&&!pg_sep(t->w[j].k)&&!t->w[j].comma)j++;
        if(pg_np(t,(EpRange){i+1,j})){*role="using";return true;}
    }
    if(ep_eq(t,i,"to")&&i+2<z&&pg_lemma(k,t->w[i+1].k,LX_BASE,(char[80]){0})){*role="@purpose";return true;}
    if(EP_IS(s,"by","without","before","after","while")&&pg_lemma(k,t->w[i+1].k,LX_ING,(char[80]){0})){*role=s;return true;}
    return false;
}
static bool pg_action_words(const EpTokens*t,size_t a,size_t z){
    if(a>=z)return false;
    for(size_t i=a;i<z;i++){
        const char*w=t->w[i].k;
        if(t->w[i].comma||pg_sep(w)||pg_risky(w)||pg_report(w)||ep_neg(w))return false;
        if(ep_aux(w)&&!EP_IS(w,"be","have"))return false;
    }
    return true;
}
static bool pg_tail(const Knowledge*k,const EpTokens*t,size_t a,size_t z,PgProp*p){
    if(a>z||z>t->n)return false;
    size_t i=a;
    if(i<z&&ep_eq(t,i,"no")){
        /* Explicit 'no <noun>' is equivalent to negating a single
           possession. It is not a global negative for an arbitrary verb. */
        if(strcmp(p->verb,"have")||p->negative||i+1==z)return false;
        p->negative=true;i++;
    }
    if(!pg_mods(t,&i,z,p))return false;
    if(!p->copula&&i<z&&pg_particle(p->verb,t->w[i].k)){
        /* 'put on a coat' is a particle construction; 'put a coat on
         * the table' retains an independent place when there is an NP. */
        snprintf(p->particle,sizeof p->particle,"%s",t->w[i].k);i++;
    }
    if(!p->copula&&z>i&&pg_particle(p->verb,t->w[z-1].k)){
        if(*p->particle)return false;
        snprintf(p->particle,sizeof p->particle,"%s",t->w[z-1].k);z--;
    }
    /* The first non-prepositional constituent is the patient / property.
       Relative/finite subordinate clauses are not accepted as its text. */
    size_t obj=i;
    for(;i<z;i++){
        const char*s=t->w[i].k;
        const char*mark=NULL;
        if(pg_preposition(s)||pg_adv(s)||pg_time(s)||pg_action_marker(k,t,i,z,&mark))break;
        if(ep_eq(t,i,"and")&&i+1<z&&(ep_det(t->w[i+1].k)||t->w[i+1].name)&&
           !lexical_verb_known(k,t->w[i+1].k,LX_PAST|LX_THIRD))continue;
        if(ep_neg(s)||pg_sep(s)||pg_risky(s)||ep_aux(s)||t->w[i].comma)return false;
    }
    if(obj<i){p->patient=(EpRange){obj,i};
        if(!pg_transfer_split(t,p->patient,p->passive?NULL:pg_transfer_prep(p->verb),p)&&!pg_np(t,p->patient)&&!pg_np_group(t,p->patient))return false;
    }
    while(i<z){
        const char*s=t->w[i].k;
        if(pg_adv(s)||pg_time(s)){
            if((pg_risky(s)&&strcmp(s,"only"))||EP_IS(s,"last","next","this","every","always","often","usually","once","twice","formerly","previously")){
                /* Preserve compound dates and frequencies as exact
                   coordinates, never weaken them to a single adverb. */
                size_t j=i+1;while(j<z&&!pg_preposition(t->w[j].k)&&!pg_sep(t->w[j].k)&&!t->w[j].comma)j++;
                if(!pg_add(p,(EpRange){i,j},"@modifier"))return false;
                i=j;continue;
            }
            if(!pg_add(p,(EpRange){i,i+1},"@modifier"))return false;
            i++;continue;
        }
        const char*action_role=NULL;
        if(pg_action_marker(k,t,i,z,&action_role)){
            /* This terminal adjunct may contain its own arguments and
               prepositions; never detach its purpose from the host. */
            size_t end=z;
            if(!strcmp(action_role,"using")){
                end=i+1;while(end<z&&!pg_preposition(t->w[end].k)&&!pg_adv(t->w[end].k)&&!pg_time(t->w[end].k)&&!pg_sep(t->w[end].k)&&!t->w[end].comma)end++;
            }
            if(!pg_action_words(t,i+1,end)||!pg_add(p,(EpRange){i+1,end},action_role))return false;
            p->derived_roles|=PG_ACTION_ADJUNCT;i=end;continue;
        }
        if(!pg_preposition(s)||EP_IS(s,"without","despite"))return false;
        size_t j=i+1;while(j<z&&!pg_preposition(t->w[j].k)&&!pg_adv(t->w[j].k)&&!pg_time(t->w[j].k)&&!t->w[j].comma&&!pg_sep(t->w[j].k))j++;
        if(!pg_np(t,(EpRange){i+1,j}))return false;
        if(p->passive&&!strcmp(s,"by")){
            if(pg_nonempty(p->actor))return false;
            p->actor=(EpRange){i+1,j};
        }else if(!pg_add(p,(EpRange){i+1,j},s))return false;
        if(!strcmp(s,"with"))while(j+1<z&&ep_eq(t,j,"and")&&(ep_det(t->w[j+1].k)||t->w[j+1].name)){
            size_t l=j+2;while(l<z&&!pg_preposition(t->w[l].k)&&!pg_adv(t->w[l].k)&&!pg_time(t->w[l].k)&&!t->w[l].comma&&!pg_sep(t->w[l].k))l++;
            if(!pg_np(t,(EpRange){j+1,l})||!pg_add(p,(EpRange){j+1,l},s))return false;
            j=l;
        }
        i=j;
    }
    return true;
}
/* Complete auxiliary chain. Subject inversion and active/passive voice
 * lead to the same actor/patient coordinates, not a shared token order. */
static bool pg_chain(const Knowledge*k,const EpTokens*t,PgHead h,size_t p,size_t z,EpRange subject,PgProp*out){
    PgProp q={0};q.actor=subject;q.tense=h.tense;
    if(!pg_mods(t,&p,z,&q))return false;
    if(p>=z)return false;
    PgAux head=h.kind;
    if(head>=PG_CAN){q.modal=head;head=PG_DO;}
    if(head==PG_HAVE){
        if(ep_eq(t,p,"been")){q.aspect|=PG_PERFECT;head=PG_BE;p++;if(!pg_mods(t,&p,z,&q)||p>=z)return false;}
        else if(pg_lemma(k,t->w[p].k,LX_PART,q.verb)){q.aspect|=PG_PERFECT;p++;if(!pg_tail(k,t,p,z,&q))return false;*out=q;return true;}
        else{strcpy(q.verb,"have");if(!pg_tail(k,t,p,z,&q)||!pg_nonempty(q.patient))return false;*out=q;return true;}
    }
    if(head==PG_DO&&ep_eq(t,p,"have")&&q.modal&&p+1<z){
        if(ep_eq(t,p+1,"been")){q.aspect|=PG_PERFECT;head=PG_BE;p+=2;if(p>=z)return false;}
        else if(pg_lemma(k,t->w[p+1].k,LX_PART,q.verb)){q.aspect|=PG_PERFECT;p+=2;if(!pg_tail(k,t,p,z,&q))return false;*out=q;return true;}
    }
    if(head==PG_DO&&ep_eq(t,p,"be")){head=PG_BE;p++;if(!pg_mods(t,&p,z,&q)||p>=z)return false;}
    if(head==PG_BE){
        if(ep_eq(t,p,"being")){p++;q.aspect|=PG_PROGRESS;if(p>=z)return false;}
        if(pg_lemma(k,t->w[p].k,LX_ING,q.verb)){
            q.aspect|=PG_PROGRESS;p++;
            if(!pg_tail(k,t,p,z,&q))return false;
        }else if(pg_lemma(k,t->w[p].k,LX_PART,q.verb)){
            q.passive=true;q.actor=(EpRange){0,0};p++;
            if(!pg_tail(k,t,p,z,&q))return false;
            if(pg_nonempty(q.patient)){
                const char*recipient=pg_transfer_prep(q.verb);
                if(!recipient)return false;
                q.recipient_passive=true;q.derived_roles|=PG_TRANSFER;
                if(pg_nonempty(subject)&&!pg_add(&q,subject,recipient))return false;
            }else q.patient=subject;
        }else{
            q.copula=true;strcpy(q.verb,"be");
            if(!pg_tail(k,t,p,z,&q)||(!pg_nonempty(q.patient)&&!q.count))return false;
        }
    }else{
        if(!pg_lemma(k,t->w[p].k,LX_BASE,q.verb))return false;
        p++;if(!pg_tail(k,t,p,z,&q))return false;
    }
    *out=q;return true;
}
static bool pg_simple(const Knowledge*k,const EpTokens*t,size_t p,size_t z,EpRange subject,PgProp*out){
    PgProp q={0};q.actor=subject;
    if(!pg_mods(t,&p,z,&q)||p>=z)return false;
    unsigned forms=LX_PAST|LX_BASE|LX_THIRD;
    char past[80]={0},now[80]={0};
    bool a=pg_lemma(k,t->w[p].k,LX_PAST,past),b=pg_lemma(k,t->w[p].k,LX_BASE|LX_THIRD,now);
    if(!a&&!b)return false;
    if(a&&b){
        if(strcmp(past,now))return false;
        /* The invariant finite form is past for an explicitly singular
           third-person subject unless its present-third form is the
           same. Plural subject gaps retain a genuine tense ambiguity. */
        bool third=pg_lemma(k,t->w[p].k,LX_THIRD,(char[80]){0}),marked_past=false;
        for(size_t j=p+1;j<z;j++)if(EP_IS(t->w[j].k,"yesterday","ago")||
            (ep_eq(t,j,"last")&&j+1<z&&EP_IS(t->w[j+1].k,"year","month","week","night","summer","winter","spring","autumn","fall","monday","tuesday","wednesday","thursday","friday","saturday","sunday")))marked_past=true;
        bool singular=pg_nonempty(subject)&&(pg_named_np(t,subject)||lexical_nominal_number(t->w[subject.z-1].k)==1);
        if((singular&&!third)||marked_past)q.tense=2;
        else q.tense=0; /* no tense assertion is manufactured from invariant form */
        q.derived_roles|=PG_INVARIANT;
    }else q.tense=a?2:1;
    (void)forms;snprintf(q.verb,sizeof q.verb,"%s",a?past:now);
    if(!pg_tail(k,t,p+1,z,&q))return false;
    *out=q;return true;
}
static bool pg_range_same(const EpTokens*a,EpRange x,const EpTokens*b,EpRange y,bool noun){
    if(!pg_nonempty(x)||!pg_nonempty(y))return !pg_nonempty(x)&&!pg_nonempty(y);
    /* Number is identity-bearing: the plural and the singular are not
       interchangeable participants. lexical_noun_equal alone would
       erroneously turn an event involving a set into a single event. */
    (void)noun;
    return ep_same(a,x,b,y,false);
}
/* Existential class queries can be fulfilled by an asserted narrower
 * participant. Definite identity and negative facts never use this
 * operator: an indefinite "a bird" is not "the bird". */
static bool pg_existential(const EpTokens*t,EpRange r){
    return pg_nonempty(r)&&EP_IS(t->w[r.a].k,"a","an");
}
static bool pg_entails_np(const Knowledge*k,const EpTokens*s,EpRange a,const EpTokens*q,EpRange b){
    if(!pg_nonempty(a)||!pg_nonempty(b)||!pg_existential(q,b))return false;
    if(ep_det(s->w[a.a].k))a.a++;
    b.a++;
    if(!pg_nonempty(a)||!pg_nonempty(b))return false;
    size_t i=a.a;
    /* Every explicitly requested modifier is retained in source order. */
    for(size_t j=b.a;j+1<b.z;j++){
        while(i+1<a.z&&strcmp(s->w[i].k,q->w[j].k))i++;
        if(i+1>=a.z)return false;
        i++;
    }
    const EpWord*x=s->w+a.z-1,*y=q->w+b.z-1;
    for(size_t h=a.a;h+1<a.z;h++)if(EP_IS(s->w[h].k,"toy","fake","imitation","model","mock","imaginary","fictional","pretend","virtual","artificial","replica","counterfeit","statue","picture","photograph","portrait","drawing")){
        bool retained=false;
        for(size_t j=b.a;j+1<b.z;j++)if(ep_eq(q,j,s->w[h].k))retained=true;
        if(!retained)return false;
    }
    if(!strcmp(x->k,y->k))return true;
    if(x->name||y->name||!k->lexicon||lexical_nominal_number(x->k)==2||lexical_nominal_number(y->k)==2)return false;
    LexClassResult c=LEX_UNOBSERVED;
    if(lexicon_classify(k->lexicon,x->k,y->k,&c,NULL)&&c==LEX_CONFIRMED)return true;
    /* All source senses must still be covered where the requested broad
       class itself has several compatible taxonomy entries. */
    if(!EP_IS(y->k,"person","human","animal","living thing","object","entity","physical entity","organism","device","vehicle"))return false;
    LexSenses all={0},narrow={0};
    return lexicon_nominal_senses(k->lexicon,x->k,LEX_EN,&all)&&!all.limited&&all.n&&
        lexicon_narrow(k->lexicon,x->k,y->k,&narrow)&&!narrow.limited&&all.n==narrow.n;
}
static bool pg_predicate_entails(const Knowledge*k,const char*actual,const char*wanted){
    if(hm_predicate_same(k,actual,wanted))return true;
    if(!k->lexicon)return false;
    if(lexicon_verb_entails(k->lexicon,actual,wanted))return true;
    LexSenses a={0},w={0};
    if(!lexicon_senses(k->lexicon,actual,LEX_EN,LEX_VERB,&a)||!lexicon_senses(k->lexicon,wanted,LEX_EN,LEX_VERB,&w)||!a.n||a.limited||w.limited)return false;
    /* All admissible source senses must belong to the query predicate;
       mere lexical overlap cannot license an affirmative assertion. */
    for(size_t i=0;i<a.n;i++){
        bool seen=false;for(size_t j=0;j<w.n;j++)if(a.id[i]==w.id[j])seen=true;
        if(!seen)return false;
    }
    return true;
}
static bool pg_prop_equal(const EpTokens*t,const PgProp*a,const PgProp*b){
    if(strcmp(a->verb,b->verb)||strcmp(a->particle,b->particle)||a->tense!=b->tense||a->aspect!=b->aspect||a->modal!=b->modal||a->negative!=b->negative||a->copula!=b->copula||a->count!=b->count||
       !pg_range_same(t,a->actor,t,b->actor,false)||!pg_range_same(t,a->patient,t,b->patient,false))return false;
    for(size_t j=0;j<a->count;j++)if(strcmp(a->part[j].prep,b->part[j].prep)||!pg_range_same(t,a->part[j].words,t,b->part[j].words,false))return false;
    return true;
}
static void pg_push(PgProps*r,const EpTokens*t,const PgProp*p){
    for(size_t i=0;i<r->n;i++)if(pg_prop_equal(t,r->v+i,p))return;
    if(r->n==PG_QUERIES){r->limited=true;return;}r->v[r->n++]=*p;
}
static bool pg_question(EpTokens*t,const Knowledge*k,const char*q,PgProps*r){
    const char*end=q+strlen(q);*t=ep_tokens((EpSpan){q,end});
    if(t->bad||t->n<3)return false;
    size_t a=0;if(ep_eq(t,a,"and"))a++;
    if(ep_eq(t,a,"question"))a++;
    if(ep_eq(t,a,"according")&&ep_eq(t,a+1,"to")){
        size_t j=a+2;while(j<t->n&&!t->w[j].comma)j++;
        if(j==t->n)return false;
        a=j;
    }
    if(a>=t->n)return false;
    PgHead h=pg_head(t->w[a].k);if(!h.kind)return false;
    a++;bool pre_neg=false;if(ep_eq(t,a,"not")){pre_neg=true;a++;}
    for(size_t j=a+1;j<t->n&&j<=a+18;j++){
        EpRange sub={a,j};if(!pg_np(t,sub))continue;
        PgProp x={0};if(!pg_chain(k,t,h,j,t->n,sub,&x))continue;
        if(pre_neg&&x.negative)continue;
        x.negative|=pre_neg;pg_push(r,t,&x);
    }
    return r->n&&!r->limited;
}
/* Request roles are all mandatory. In an affirmative proposition, an
 * extra asserted adjunct can specialize the event; the reverse direction
 * is not licensed for negation. Missing actor is allowed only for a
 * requested agentless passive, and not for a negative agent-specific fact. */
static bool pg_match(const Knowledge*k,const EpTokens*s,const PgProp*f,const EpTokens*q,const PgProp*r){
    if(strcmp(f->particle,r->particle)||(r->tense&&f->tense!=r->tense)||f->aspect!=r->aspect||f->modal!=r->modal||f->copula!=r->copula||!(f->negative?hm_predicate_same(k,f->verb,r->verb):pg_predicate_entails(k,f->verb,r->verb)))return false;
    if(pg_nonempty(r->actor)){
        if(!pg_range_same(s,f->actor,q,r->actor,true)&&(f->negative||!pg_entails_np(k,s,f->actor,q,r->actor)))return false;
    }else if(f->negative&&pg_nonempty(f->actor))return false;
    if(pg_nonempty(r->patient)){
        if(!pg_range_same(s,f->patient,q,r->patient,!f->copula)&&(f->negative||!pg_entails_np(k,s,f->patient,q,r->patient)))return false;
    }else if(f->negative&&pg_nonempty(f->patient))return false;
    bool used[PG_PARTS]={0};
    for(size_t i=0;i<r->count;i++){
        bool found=false;
        if(!strcmp(r->part[i].prep,"@modifier")&&r->part[i].words.z-r->part[i].words.a==1){
            const char*modifier=q->w[r->part[i].words.a].k;
            if(EP_IS(modifier,"actually","really")&&!f->negative)continue;
            if(EP_IS(modifier,"ever","yet")&&(!f->negative||f->never))continue;
        }
        for(size_t j=0;j<f->count;j++)if(!used[j]&&!strcmp(r->part[i].prep,f->part[j].prep)&&pg_range_same(s,f->part[j].words,q,r->part[i].words,true)){used[j]=true;found=true;break;}
        if(!found)return false;
    }
    if(f->negative&&!f->never)for(size_t j=0;j<f->count;j++)if(!used[j])return false;
    /* A particle may change lexical identity and never acts as an
       optional circumstantial adjunct. The tail parser rejects it unless
       it has an explicit argument and retains it as a role. */
    return true;
}
static bool pg_wh_add(PgWhSet*set,const EpTokens*q,const PgWh*w){
    for(size_t j=0;j<set->n;j++)if(set->v[j].ask==w->ask&&set->v[j].person==w->person&&!strcmp(set->v[j].prep,w->prep)&&
        pg_range_same(q,set->v[j].type,q,w->type,false)&&pg_prop_equal(q,&set->v[j].prop,&w->prop))return true;
    if(set->n>=PG_QUERIES){set->limited=true;return true;}
    set->v[set->n++]=*w;return true;
}
static bool pg_wh_person(const Knowledge*k,const EpTokens*s,EpRange r);
static bool pg_manner_part(const Knowledge*k,const EpTokens*s,const PgPart*p);
static bool pg_wh_kind(const char*s){return EP_IS(s,"who","whom","what","which","where","when","how","why");}
static bool pg_wh_question(const Knowledge*k,const char*raw,EpTokens*t,PgWhSet*out){
    *t=ep_tokens((EpSpan){raw,raw+strlen(raw)});if(t->bad||t->n<2)return false;
    size_t a=0,z=t->n;if(ep_eq(t,a,"and"))a++;
    if(ep_eq(t,a,"question"))a++;
    if(ep_eq(t,a,"according")&&ep_eq(t,a+1,"to")){
        size_t j=a+2;while(j<z&&!t->w[j].comma)j++;if(j==z)return false;a=j;
    }
    char prep[24]={0};
    if(a+1<z&&pg_preposition(t->w[a].k)&&pg_wh_kind(t->w[a+1].k)){snprintf(prep,sizeof prep,"%s",t->w[a].k);a++;}
    if(a>=z||!pg_wh_kind(t->w[a].k))return false;
    const char*wh=t->w[a++].k;bool nominal=EP_IS(wh,"what","which","who","whom"),person=EP_IS(wh,"who","whom");
    PgWhRole kind=!strcmp(wh,"where")?PG_WH_PLACE:!strcmp(wh,"when")?PG_WH_TIME:!strcmp(wh,"how")?PG_WH_MANNER:!strcmp(wh,"why")?PG_WH_CAUSE:PG_WH_PATIENT;
    if(*prep){kind=PG_WH_PREP;}
    /* These preposition-fronted questions ask for a semantic coordinate,
       not a lexical preposition spelling. Calendar and direction terms
       retain their requested subtype. */
    if(*prep&&nominal&&a<z&&!person){
        if(EP_IS(prep,"at","on","in","during")&&EP_IS(t->w[a].k,"time","date","day","year","month","season","hour","period")){kind=PG_WH_TIME;prep[0]=0;}
        else if(EP_IS(prep,"in","to")&&EP_IS(t->w[a].k,"direction")){kind=PG_WH_DIRECTION;prep[0]=0;}
    }
    if(z>a+1&&pg_preposition(t->w[z-1].k)){
        /* A predicate particle at the end may belong to the lexical verb;
           keep it until the parse if a known pair is present. */
        bool particle=false;
        for(size_t i=a;i+1<z;i++){char verb[80];if(pg_lemma(k,t->w[i].k,LX_BASE|LX_THIRD|LX_PAST,verb)&&pg_particle(verb,t->w[z-1].k))particle=true;}
        if(!particle){if(*prep)return false;snprintf(prep,sizeof prep,"%s",t->w[z-1].k);z--;kind=PG_WH_PREP;}
    }
    if(nominal&&EP_IS(wh,"what","which")&&a+2<z&&EP_IS(t->w[a].k,"kind","type","sort")&&ep_eq(t,a+1,"of"))a+=2;
    /* The requested class ends at a proved finite predicate or auxiliary,
       not a fixed token count after 'which'. Every parse retains it. */
    for(size_t j=a;j<z&&j<=a+12;j++){
        EpRange type={a,j};
        if(j>a&&(!nominal||person||!pg_np(t,type)))continue;
        if(!nominal&&j!=a)continue;
        PgHead h=pg_head(t->w[j].k);
        if(nominal&&!*prep&&kind==PG_WH_PATIENT){
            PgProp p={0};EpRange empty={0};
            bool ok=h.kind?pg_chain(k,t,h,j+1,z,empty,&p):pg_simple(k,t,j,z,empty,&p);
            if(ok){PgWh w={p,type,p.passive?PG_WH_PATIENT:PG_WH_ACTOR,{0},person};
                if(p.recipient_passive){w.ask=PG_WH_PREP;snprintf(w.prep,sizeof w.prep,"%s",pg_transfer_prep(p.verb));}
                pg_wh_add(out,t,&w);
            }
        }
        if(!h.kind)continue;
        for(size_t v=j+2;v<=z&&v<=j+19;v++){
            EpRange actor={j+1,v};if(!pg_np(t,actor))continue;
            PgProp p={0};bool ok=false;
            /* Instrument question written as 'what did X use to V Y'.
               The finite auxiliary and source actor carry tense while
               the controlled infinitive supplies the host predicate. */
            if(nominal&&!person&&kind==PG_WH_PATIENT&&h.kind==PG_DO&&ep_eq(t,v,"use")&&ep_eq(t,v+1,"to")&&v+2<z&&
               pg_chain(k,t,h,v+2,z,actor,&p)){
                PgWh w={p,type,PG_WH_INSTRUMENT,{0},false};w.prop.derived_roles|=PG_ACTION_ADJUNCT;pg_wh_add(out,t,&w);
            }
            if(v<z)ok=pg_chain(k,t,h,v,z,actor,&p);
            else if(h.kind==PG_BE){p.actor=actor;p.tense=h.tense;p.copula=true;strcpy(p.verb,"be");ok=true;}
            else if(h.kind==PG_HAVE){p.actor=actor;p.tense=h.tense;strcpy(p.verb,"have");ok=true;}
            if(!ok)continue;
            PgWhRole ask=kind;
            if(ask==PG_WH_PREP&&p.passive&&!strcmp(prep,"by"))ask=PG_WH_ACTOR;
            char roleprep[24];snprintf(roleprep,sizeof roleprep,"%s",prep);
            if(ask==PG_WH_PATIENT&&pg_nonempty(p.patient)&&*p.particle&&pg_preposition(p.particle)){
                PgProp role=p;
                if(pg_add(&role,role.patient,role.particle)){
                    role.patient=(EpRange){0,0};role.particle[0]=0;
                    PgWh w={role,type,PG_WH_PATIENT,{0},person};pg_wh_add(out,t,&w);
                }
            }
            if(ask==PG_WH_PATIENT&&pg_nonempty(p.patient)){
                const char*recipient=pg_transfer_prep(p.verb);
                if(!recipient||p.count||(p.passive&&person))continue;
                if(person){ask=PG_WH_PREP;snprintf(roleprep,sizeof roleprep,"%s",recipient);}
                else{
                    if(!pg_wh_person(k,t,p.patient))continue;
                    EpRange rec=p.patient;p.patient=(EpRange){0,0};
                    if(!pg_add(&p,rec,recipient))continue;
                }
                p.derived_roles|=PG_TRANSFER;
            }
            if(ask==PG_WH_ACTOR&&pg_nonempty(p.actor))continue;
            PgWh w={p,type,ask,{0},person};snprintf(w.prep,sizeof w.prep,"%s",roleprep);pg_wh_add(out,t,&w);
        }
        if(!nominal||person)break;
    }
    return out->n&&!out->limited;
}
static bool pg_wh_person(const Knowledge*k,const EpTokens*s,EpRange r){
    if(!pg_nonempty(r))return false;
    if(pg_named_np(s,r))return true;
    size_t end=r.z;
    for(size_t j=r.a;j<r.z;j++){
        if(EP_IS(s->w[j].k,"toy","fake","imitation","model","mock","imaginary","fictional","pretend","virtual","artificial","replica","counterfeit","statue","picture","photograph","portrait","drawing"))return false;
        if(ep_eq(s,j,"of")){end=j;break;}
    }
    if(end<=r.a)return false;
    const char*head=s->w[end-1].k;
    const char*const roles[]={"person","man","woman","boy","girl","student","teacher","worker","doctor","engineer","captain","driver","officer","friend","mother","father","sister","brother","son","daughter","owner","manager","director","author","writer","artist","scientist","actor","actress","leader","president","king","queen","child","technician","mechanic","nurse","clerk","guard","visitor","traveler","traveller","painter","carpenter","seamstress","principal","librarian","merchant","electrician","plumber","developer","programmer","researcher","architect","journalist","firefighter","chef","baker","farmer","porter","courier","surgeon","dentist","lawyer","accountant","sailor","pilot","receptionist","inspector","tailor","weaver","jeweler","jeweller","builder","bartender","waiter","waitress","editor","poet","novelist","musician","composer","dancer","paramedic","veterinarian"};
    for(size_t j=0;j<sizeof roles/sizeof*roles;j++)if(lexical_noun_equal(head,roles[j]))return true;
    LexClassResult c=LEX_UNOBSERVED;return k->lexicon&&lexicon_classify(k->lexicon,head,"person",&c,NULL)&&c==LEX_CONFIRMED;
}
static bool pg_wh_type(const Knowledge*k,const EpTokens*s,EpRange value,const EpTokens*q,const PgWh*w){
    if(!pg_nonempty(value)||value.z>s->n)return false;
    if(w->person&&!pg_wh_person(k,s,value))return false;
    if(!pg_nonempty(w->type))return true;
    if(pg_np_group(s,value))return false; /* no last-member class inference */
    EpRange a=value,b=w->type;if(ep_det(s->w[a.a].k))a.a++;
    if(!pg_nonempty(a))return false;
    size_t x=a.a;
    for(size_t j=b.a;j+1<b.z;j++){
        while(x+1<a.z&&strcmp(s->w[x].k,q->w[j].k))x++;
        if(x+1>=a.z)return false;
        x++;
    }
    const char*actual=s->w[a.z-1].k,*wanted=q->w[b.z-1].k;
    if(w->ask==PG_WH_DIRECTION&&EP_IS(wanted,"direction"))return true;
    if(w->ask==PG_WH_TIME){
        if(EP_IS(wanted,"time","date","period"))return true;
        for(size_t j=a.a;j<a.z;j++){
            const char*h=s->w[j].k;
            if(!strcmp(wanted,"season")&&EP_IS(h,"spring","summer","autumn","fall","winter"))return true;
            if(!strcmp(wanted,"month")&&EP_IS(h,"january","february","march","april","may","june","july","august","september","october","november","december"))return true;
            if(!strcmp(wanted,"day")&&EP_IS(h,"monday","tuesday","wednesday","thursday","friday","saturday","sunday","yesterday","today","tomorrow","day"))return true;
            if(!strcmp(wanted,"year")&&strlen(h)==4&&strspn(h,"0123456789")==4)return true;
            if(!strcmp(wanted,"hour")&&EP_IS(h,"hour","hours","am","pm","noon","midnight"))return true;
        }
    }
    bool nonliteral=false,material=false;
    for(size_t j=a.a;j+1<a.z;j++){
        if(EP_IS(s->w[j].k,"toy","fake","imitation","model","mock","imaginary","fictional","pretend","virtual","artificial","replica","counterfeit","statue","picture","photograph","portrait","drawing"))nonliteral=true;
        if(EP_IS(s->w[j].k,"ceramic","porcelain","wooden","wood","metal","silver","gold","golden","steel","copper","brass","plastic","glass","iron","stone","leather","paper","cardboard","rubber","cloth"))material=true;
    }
    if(chat_equal(actual,wanted))return !nonliteral||b.z-b.a>1;
    if(nonliteral)return false;
    if((w->ask==PG_WH_PREP&&!strcmp(w->prep,"with"))||w->ask==PG_WH_INSTRUMENT){
        if(EP_IS(wanted,"tool","instrument","device","implement","means","equipment","object")){
            PgPart part={.words=value};snprintf(part.prep,sizeof part.prep,"with");
            if(pg_manner_part(k,s,&part))return true;
        }
    }
    if(s->w[a.z-1].name||q->w[b.z-1].name||!k->lexicon)return false;
    LexClassResult c=LEX_UNOBSERVED;
    if(lexicon_classify(k->lexicon,actual,wanted,&c,NULL)&&c==LEX_CONFIRMED)return true;
    /* A material adjective independently selects a physical-artifact
       reading of a polysemous head before taxonomy is examined. */
    if(material&&EP_IS(wanted,"container","tool","instrument","device","implement","object","artifact","vehicle","furniture","vessel")){
        LexSenses n={0};return lexicon_narrow(k->lexicon,actual,wanted,&n)&&!n.limited&&n.n;
    }
    return false;
}
static bool pg_temporal_part(const EpTokens*t,const PgPart*p){
    if(EP_IS(p->prep,"before","after","during","since","until"))return true;
    for(size_t j=p->words.a;j<p->words.z;j++){
        const char*s=t->w[j].k;size_t n=strlen(s);
        if(pg_time(s)||EP_IS(s,"monday","tuesday","wednesday","thursday","friday","saturday","sunday","january","february","march","april","may","june","july","august","september","october","november","december","morning","afternoon","evening","night","noon","midnight","dawn","dusk","sunrise","sunset","spring","summer","autumn","fall","winter","day","week","month","year","hours","minutes","seconds","days","weeks","months","years","hour","minute","second","am","pm","lunch","breakfast","dinner"))return true;
        bool number=n==4;for(size_t i=0;i<n;i++)if(!isdigit((unsigned char)s[i]))number=false;
        if(number)return true;
    }
    return false;
}
static bool pg_place_part(const Knowledge*k,const EpTokens*s,const PgPart*p,const PgProp*f){
    if(pg_temporal_part(s,p)||!EP_IS(p->prep,"in","on","at","inside","outside","near","beside","behind","under","over","within","across","into","onto","to","from","through","around","between","along","beyond","beneath","toward","towards","past"))return false;
    if(pg_wh_person(k,s,p->words)&&EP_IS(p->prep,"to","from")){
        if(!EP_IS(f->verb,"go","come","travel","move","walk","run","arrive","return","drive","fly","sail","ride","leave","visit"))return false;
    }
    const char*head=s->w[p->words.z-1].k;
    return !EP_IS(head,"trouble","danger","need","love","pain","mind","hurry","doubt","addition","order","case","detail","way","time","mood","surprise","silence","public","private");
}
static bool pg_manner_part(const Knowledge*k,const EpTokens*s,const PgPart*p){
    if(!strcmp(p->prep,"@modifier"))return p->words.z-p->words.a==1&&pg_adv(s->w[p->words.a].k)&&!EP_IS(s->w[p->words.a].k,"ever","actually","really","only");
    if(!strcmp(p->prep,"by"))return lexical_verb_known(k,s->w[p->words.a].k,LX_ING)||EP_IS(s->w[p->words.z-1].k,"bus","train","car","bicycle","bike","ship","boat","plane","airplane","aircraft","rail","road","foot","email","telephone","phone","radio");
    if(!strcmp(p->prep,"using"))return true;
    if(strcmp(p->prep,"with")||pg_wh_person(k,s,p->words))return false;
    const char*h=s->w[p->words.z-1].k;
    if(EP_IS(h,"key","wrench","hammer","screwdriver","rope","tool","knife","brush","pen","pencil","ladder","machine","device","instrument","saw","lever","crowbar","shovel","computer","gun","motor","engine","scissors","tongs","pliers","bar","pedal","bucket","net","hook","cutter","chisel","rake","spanner","file","needle","wheel","pulley","clamp","clippers","router","drill","sander","spade","spoon","fork","brush","telescope","microscope","scale","thermometer","compass","camera","phone","microphone"))return true;
    LexClassResult c=LEX_UNOBSERVED;return k->lexicon&&lexicon_classify(k->lexicon,h,"instrumentality",&c,NULL)&&c==LEX_CONFIRMED;
}
static bool pg_wh_emit(const EpTokens*s,EpRange v,EpSpan proof,bool include_prep,const char*prep,PgProof*p){
    if(!pg_nonempty(v)||v.z>s->n||p->overflow)return true;
    const char*a=s->w[v.a].raw.a,*z=s->w[v.z-1].raw.z;
    if(include_prep&&v.a>0&&ep_eq(s,v.a-1,prep))a=s->w[v.a-1].raw.a;
    if(a<proof.a||z>proof.z||a>=z)return true;
    char*value=chat_slice(a,(size_t)(z-a)),*raw=chat_slice(proof.a,(size_t)(proof.z-proof.a));
    if(!value||!raw){free(value);free(raw);return false;}
    bool duplicate=false;for(size_t j=0;j<p->answers->n;j++)if(chat_equal(value,p->answers->e[j].value))duplicate=true;
    if(!duplicate&&p->answers->n==CHAT_EVIDENCE_MAX){p->overflow=true;evidence_free(p->answers);}
    bool ok=duplicate||p->overflow||evidence_add(p->answers,value,"原文内の要求された意味役割と一致する作用座標",raw,"hds-wh-growth-v1");
    free(value);free(raw);return ok;
}
/* Role correction is a separate proof, not a preference for concise
 * wording. The compatibility span must denote a different role of this
 * independently parsed event or visibly cross a preserved role boundary.
 * Semantically equivalent articles/prepositions never trigger it. */
static bool pg_old_same(const EpTokens*s,EpRange v,const EpTokens*old){
    if(!pg_nonempty(v)||!old->n)return false;
    EpRange o={0,old->n};
    if(ep_same(s,v,old,o,false))return true;
    if(pg_preposition(old->w[o.a].k)||ep_eq(old,o.a,"using")){
        o.a++;if(ep_same(s,v,old,o,false))return true;
    }
    return false;
}
static bool pg_old_role_boundary(const EpTokens*s,EpRange value,EpRange other,const EpTokens*old){
    if(!pg_nonempty(value)||!pg_nonempty(other)||pg_old_same(s,value,old))return false;
    EpRange together={value.a<other.a?value.a:other.a,value.z>other.z?value.z:other.z};
    if(together.z-together.a<=value.z-value.a)return false;
    return pg_old_same(s,together,old);
}
static void pg_role_correction(const EpTokens*s,const PgProp*f,const PgWh*r,EpRange value,size_t part,PgProof*p){
    if(!p->old||!pg_nonempty(value)||p->corrected)return;
    unsigned derived=f->derived_roles|r->prop.derived_roles;
    EpTokens old=ep_tokens((EpSpan){p->old,p->old+strlen(p->old)});
    if(old.bad||!old.n||pg_old_same(s,value,&old))return;
    if(derived&PG_TRANSFER){
        /* Both recipient-passive and active ditransitive forms have a
           recipient and a transferred patient. No person may be replaced
           by the transferred object or a recipient+object fragment. */
        if(r->ask==PG_WH_PREP&&EP_IS(r->prep,"to","for")){
            if(pg_old_same(s,f->patient,&old)||pg_old_role_boundary(s,value,f->patient,&old))p->corrected=true;
        }else if(r->ask==PG_WH_PATIENT)
            for(size_t j=0;j<f->count;j++)if(EP_IS(f->part[j].prep,"to","for")&&
               (pg_old_same(s,f->part[j].words,&old)||pg_old_role_boundary(s,value,f->part[j].words,&old)))p->corrected=true;
    }
    if((derived&PG_ACTION_ADJUNCT)&&r->ask==PG_WH_PATIENT){
        for(size_t j=0;j<f->count;j++)
            if(EP_IS(f->part[j].prep,"@purpose","without","by","using")&&pg_old_role_boundary(s,value,f->part[j].words,&old))p->corrected=true;
    }
    if(r->ask==PG_WH_MANNER&&part<f->count&&!strcmp(f->part[part].prep,"with"))
        for(size_t j=0;j<f->count;j++)if(j!=part&&!strcmp(f->part[j].prep,"with")&&
           (pg_old_same(s,f->part[j].words,&old)||pg_old_role_boundary(s,value,f->part[j].words,&old)))p->corrected=true;
}
static void pg_wh_vote(const Knowledge*k,const EpTokens*s,const PgProp*source,const EpTokens*q,EpSpan proof,PgProof*p){
    if(p->failed||p->overflow||source->negative)return;
    PgProp f=*source;
    if(pg_nonempty(p->front.words)&&f.count<PG_PARTS){
        f.part[f.count++]=p->front;
        if(!f.tense&&ep_eq(s,p->front.words.a,"yesterday"))f.tense=2;
    }
    for(size_t j=0;j<p->wh->n&&!p->failed;j++){
        const PgWh*r=p->wh->v+j;
        if(r->prop.negative||!pg_match(k,s,&f,q,&r->prop))continue;
        if(r->ask==PG_WH_ACTOR||r->ask==PG_WH_PATIENT){
            EpRange v=r->ask==PG_WH_ACTOR?f.actor:f.patient;
            if(pg_wh_type(k,s,v,q,r)){pg_role_correction(s,&f,r,v,PG_PARTS,p);p->failed=!pg_wh_emit(s,v,proof,false,"",p);}
        }else if(r->ask==PG_WH_CAUSE){
            if(pg_nonempty(p->cause))p->failed=!pg_wh_emit(s,p->cause,proof,false,"",p);
            else for(size_t i=0;i<f.count&&!p->failed;i++)if(!strcmp(f.part[i].prep,"@purpose"))p->failed=!pg_wh_emit(s,f.part[i].words,proof,true,"to",p);
        }else for(size_t i=0;i<f.count&&!p->failed;i++){
            const PgPart*x=f.part+i;bool match=false,include=false;
            if(r->ask==PG_WH_PREP)match=!strcmp(x->prep,r->prep);
            else if(r->ask==PG_WH_TIME)match=pg_temporal_part(s,x);
            else if(r->ask==PG_WH_PLACE)match=pg_place_part(k,s,x,&f);
            else if(r->ask==PG_WH_MANNER){match=pg_manner_part(k,s,x);include=strcmp(x->prep,"@modifier")!=0;}
            else if(r->ask==PG_WH_INSTRUMENT){match=EP_IS(x->prep,"with","using")&&pg_manner_part(k,s,x);}
            else if(r->ask==PG_WH_DIRECTION){match=EP_IS(x->prep,"toward","towards","to","into","onto","along","across","through");include=match;}
            if(!match||!pg_wh_type(k,s,x->words,q,r))continue;
            /* A requested preposition's value is the role itself. Manner
               and relative temporal expressions retain their relation. */
            if(r->ask==PG_WH_TIME&&EP_IS(x->prep,"before","after","during","since","until"))include=true;
            pg_role_correction(s,&f,r,x->words,i,p);
            p->failed=!pg_wh_emit(s,x->words,proof,include,x->prep,p);
        }
    }
}
static void pg_vote(const Knowledge*k,const EpTokens*s,PgProp*f,const EpTokens*q,const PgProps*r,EpSpan proof,PgProof*p){
    if(p->wh){pg_wh_vote(k,s,f,q,proof,p);return;}
    for(size_t j=0;j<r->n;j++)if(pg_match(k,s,f,q,r->v+j)){
        bool yes=f->negative==r->v[j].negative;
        if(yes&&!p->yes.a)p->yes=proof;
        if(!yes&&!p->no.a)p->no=proof;
    }
}
/* Explicit source clause, with a possibly inherited subject only from a
 * positive independent coordinated clause. A subordinate or report
 * complement is never used as an asserted proposition. */
static bool pg_clause(const Knowledge*k,const EpTokens*s,size_t a,size_t z,EpRange inherit,const EpTokens*q,const PgProps*r,EpSpan proof,PgProof*p,EpRange*subject){
    if(a>=z)return false;
    bool complete=false;
    size_t first=a+1;
    if(pg_nonempty(inherit))first=a;
    for(size_t j=first;j<z&&j<=a+18;j++){
        EpRange actor=j==a?inherit:(EpRange){a,j};
        if(!pg_np(s,actor)||(j!=a&&s->w[j].comma))continue;
        PgProp f={0};PgHead h=pg_head(s->w[j].k);
        bool ok=false;
        if(h.kind)ok=pg_chain(k,s,h,j+1,z,actor,&f);
        else ok=pg_simple(k,s,j,z,actor,&f);
        if(!ok)continue;
        complete=true;pg_vote(k,s,&f,q,r,proof,p);
        if(subject&&(!pg_nonempty(*subject)||pg_range_same(s,*subject,s,actor,false)))*subject=actor;
        if(subject&&pg_nonempty(*subject)&&!pg_range_same(s,*subject,s,actor,false))*subject=(EpRange){0,0};
    }
    return complete;
}
static bool pg_source_clean(const EpTokens*t,size_t a,size_t z){
    for(size_t j=a;j<z;j++)if((pg_risky(t->w[j].k)&&(!ep_eq(t,j,"only")||j==a||(j>a&&ep_eq(t,j-1,"not"))))||pg_report(t->w[j].k)||EP_IS(t->w[j].k,"try","tried","tries","attempt","attempts","attempted","intend","intended","desire","desires","desired","fail","failed","fails","avoid","avoided","avoids","despite"))return false;
    return true;
}
/* Positive/negative contrast has one preserved predicate and one changed
 * coordinate. No ordinary unmatched object is treated as a refutation. */
static bool pg_contrast(const Knowledge*k,const EpTokens*s,size_t a,size_t z,const EpTokens*q,const PgProps*r,EpSpan proof,PgProof*p){
    for(size_t cut=a+2;cut+1<z;cut++){
        size_t b=cut;bool explicit_no=false,but=ep_eq(s,b,"but");
        if(but)b++;
        if(ep_eq(s,b,"not")&&(but||s->w[b].comma)){explicit_no=true;b++;}
        if(!but&&!explicit_no)continue;
        if(b>=z)continue;
        EpRange alt={b,z};bool nominal=ep_det(s->w[b].k)||s->w[b].name;
        const char*prep=NULL;if(pg_preposition(s->w[b].k)){prep=s->w[b].k;alt.a++;nominal=true;}
        if(!nominal||!pg_np(s,alt)||!pg_source_clean(s,a,cut)||!pg_source_clean(s,b,z))continue;
        bool matched=false;
        for(size_t j=a+1;j<cut&&j<=a+18;j++){
            EpRange actor={a,j};if(!pg_np(s,actor))continue;
            PgProp left={0};PgHead h=pg_head(s->w[j].k);
            bool ok=h.kind?pg_chain(k,s,h,j+1,cut,actor,&left):pg_simple(k,s,j,cut,actor,&left);
            if(!ok||left.passive||left.never||(!explicit_no&&!left.negative)||(explicit_no&&left.negative))continue;
            PgProp right=left;
            if(!prep){
                if(!pg_nonempty(left.patient)||left.patient.z!=cut)continue;
                right.patient=alt;
            }else{
                if(!left.count||strcmp(left.part[left.count-1].prep,prep)||left.part[left.count-1].words.z!=cut)continue;
                right.part[left.count-1].words=alt;
            }
            right.negative=explicit_no;
            matched=true;pg_vote(k,s,&left,q,r,proof,p);pg_vote(k,s,&right,q,r,proof,p);
        }
        if(matched)return true;
    }
    return false;
}
/* Reconstruct a relative or participial projection only when both the
 * modifying clause and the matrix clause parse over the same explicit
 * nominal boundary. A dropped relative marker cannot create an event
 * independent of the containing assertion. */
static bool pg_at(const Knowledge*k,const EpTokens*t,size_t a,size_t z,EpRange actor,PgProp*out){
    if(a>=z)return false;
    PgHead h=pg_head(t->w[a].k);
    return h.kind?pg_chain(k,t,h,a+1,z,actor,out):pg_simple(k,t,a,z,actor,out);
}
static bool pg_asserted(const PgProp*f){return !f->negative&&!f->modal&&f->tense;}
static bool pg_relative(const Knowledge*k,const EpTokens*s,size_t a,size_t z,const EpTokens*q,const PgProps*r,EpSpan proof,PgProof*p){
    if(!p->wh||!pg_source_clean(s,a,z))return false;
    PgProp left={0},main={0};bool found=false,ambiguous=false;
    for(size_t rel=a+1;rel+2<z;rel++){
        if(!EP_IS(s->w[rel].k,"who","whom","which","that")||!pg_np(s,(EpRange){a,rel}))continue;
        EpRange head={a,rel};bool object=ep_eq(s,rel,"whom");
        for(size_t end=rel+2;end<z;end++){
            PgProp m={0};if(!pg_at(k,s,end,z,head,&m)||!pg_asserted(&m))continue;
            if(!object){
                PgProp f={0};
                if(pg_at(k,s,rel+1,end,head,&f)&&pg_asserted(&f)){
                    if(found&&(!pg_prop_equal(s,&main,&m)||!pg_prop_equal(s,&left,&f)))ambiguous=true;
                    else{found=true;main=m;left=f;}
                }
            }
            if(ep_eq(s,rel,"who"))continue;
            for(size_t verb=rel+2;verb<end;verb++){
                EpRange actor={rel+1,verb};PgProp f={0};
                if(!pg_np(s,actor)||!pg_at(k,s,verb,end,actor,&f)||!pg_asserted(&f)||f.passive||f.copula||pg_nonempty(f.patient))continue;
                f.patient=head;
                if(found&&(!pg_prop_equal(s,&main,&m)||!pg_prop_equal(s,&left,&f)))ambiguous=true;
                else{found=true;main=m;left=f;}
            }
        }
    }
    if(!found||ambiguous)return false;
    left.derived_roles|=PG_RELATIVE;main.derived_roles|=PG_RELATIVE;
    pg_vote(k,s,&left,q,r,proof,p);pg_vote(k,s,&main,q,r,proof,p);return true;
}
static bool pg_participle(const Knowledge*k,const EpTokens*s,size_t a,size_t z,EpRange actor,int tense,PgProp*out){
    if(a>=z||!pg_nonempty(actor)||!tense)return false;
    PgProp f={.actor=actor,.tense=tense,.aspect=PG_PROGRESS,.derived_roles=PG_PARTICIPIAL};
    if(pg_lemma(k,s->w[a].k,LX_ING,f.verb)){
        if(!pg_tail(k,s,a+1,z,&f)||f.negative)return false;
    }else{
        /* Past participial modifier needs an overt by-agent; an
           adjectival reading alone does not establish a prior action. */
        if(!pg_lemma(k,s->w[a].k,LX_PART,f.verb)||tense!=2)return false;
        f.actor=(EpRange){0,0};f.aspect=PG_SIMPLE;f.passive=true;
        if(!pg_tail(k,s,a+1,z,&f)||!pg_nonempty(f.actor)||pg_nonempty(f.patient)||f.negative)return false;
        f.patient=actor;
    }
    *out=f;return true;
}
static bool pg_participial(const Knowledge*k,const EpTokens*s,size_t a,size_t z,const EpTokens*q,const PgProps*r,EpSpan proof,PgProof*p){
    if(!p->wh||!pg_source_clean(s,a,z))return false;
    PgProp left={0},main={0};bool found=false,ambiguous=false;
    for(size_t mark=a+1;mark+2<z&&mark<=a+18;mark++){
        EpRange subject={a,mark};
        if(!pg_np(s,subject))continue;
        LexSenses noun={0};
        if(!pg_named_np(s,subject)&&(!k->lexicon||!lexicon_nominal_senses(k->lexicon,s->w[subject.z-1].k,LEX_EN,&noun)||!noun.n))continue;
        char stem[80]={0};
        bool pre=pg_lemma(k,s->w[mark].k,LX_ING,stem);
        if(!pre&&pg_lemma(k,s->w[mark].k,LX_PART,stem))for(size_t b=mark+1;b<z;b++)if(ep_eq(s,b,"by"))pre=true;
        for(size_t end=mark+1;pre&&end<z;end++){
            PgProp m={0},f={0};
            if(s->w[mark].comma!=s->w[end].comma||!pg_at(k,s,end,z,subject,&m)||!pg_asserted(&m)||
               !pg_participle(k,s,mark,end,subject,m.tense,&f))continue;
            if(found&&(!pg_prop_equal(s,&main,&m)||!pg_prop_equal(s,&left,&f)))ambiguous=true;
            else{found=true;main=m;left=f;}
        }
        /* In postposed supplements, motion/intransitive host predicates
           attach the accompanying action to the mover. A perception or
           transitive observation could instead modify its patient. */
        if(!pg_lemma(k,s->w[mark].k,LX_BASE|LX_THIRD|LX_PAST,stem)||!EP_IS(stem,"enter","leave","arrive","return","walk","run","travel","come","go","stand","sit","wait","stay"))continue;
        for(size_t end=mark+1;end<z;end++){
            PgProp m={0},f={0};
            if(!pg_lemma(k,s->w[end].k,LX_ING,stem)||!pg_at(k,s,mark,end,subject,&m)||!pg_asserted(&m)||!EP_IS(m.verb,"enter","leave","arrive","return","walk","run","travel","come","go","stand","sit","wait","stay")||
               !pg_participle(k,s,end,z,subject,m.tense,&f)||f.passive)continue;
            if(found&&(!pg_prop_equal(s,&main,&m)||!pg_prop_equal(s,&left,&f)))ambiguous=true;
            else{found=true;main=m;left=f;}
        }
    }
    if(!found||ambiguous)return false;
    left.derived_roles|=PG_PARTICIPIAL;main.derived_roles|=PG_PARTICIPIAL;
    pg_vote(k,s,&left,q,r,proof,p);pg_vote(k,s,&main,q,r,proof,p);return true;
}
static void pg_segment(const Knowledge*k,const EpTokens*s,size_t a,size_t z,EpRange inherit,const EpTokens*q,const PgProps*r,EpSpan proof,PgProof*p,unsigned depth){
    if(a>=z||depth>=PG_DEPTH)return;
    /* A conditional/disjunctive scope can govern more than one clause.
       Retain it unresolved rather than splitting it into fact fragments. */
    for(size_t i=a;i<z;i++)if(EP_IS(s->w[i].k,"if","unless","whether","or","nor"))return;
    if(p->wh&&a+1<z&&EP_IS(s->w[a].k,"yesterday","today","tomorrow","tonight","later","earlier","recently","then","afterwards","previously")){
        PgPart prior=p->front;p->front=(PgPart){.words={a,a+1}};snprintf(p->front.prep,sizeof p->front.prep,"@modifier");
        pg_segment(k,s,a+1,z,inherit,q,r,proof,p,depth+1);p->front=prior;return;
    }
    /* Fronted temporal/location phrase and independent main clause. A
       qualifier is retained by its complete proof, but negative statements
       are not projected across a discarded temporal/modality condition. */
    if(EP_IS(s->w[a].k,"in","on","at","after","before","during","when","while","although","though","because","later","then","eventually","finally")){
        size_t c=a+1;while(c<z&&!s->w[c].comma)c++;
        if(c<z){
            bool neg=false;for(size_t j=c;j<z;j++)if(ep_neg(s->w[j].k))neg=true;
            if(!neg){
                PgPart prior=p->front;EpRange cause=p->cause;
                if(p->wh&&pg_preposition(s->w[a].k)&&pg_np(s,(EpRange){a+1,c})){
                    p->front=(PgPart){.words={a+1,c}};snprintf(p->front.prep,sizeof p->front.prep,"%s",s->w[a].k);
                }else if(p->wh&&ep_eq(s,a,"because"))p->cause=(EpRange){a,c};
                pg_segment(k,s,c,z,(EpRange){0,0},q,r,proof,p,depth+1);p->front=prior;p->cause=cause;
            }
            return;
        }
    }
    if(pg_relative(k,s,a,z,q,r,proof,p)||pg_participial(k,s,a,z,q,r,proof,p))return;
    if(pg_contrast(k,s,a,z,q,r,proof,p))return;
    EpRange found={0};
    if(pg_source_clean(s,a,z)&&pg_clause(k,s,a,z,inherit,q,r,proof,p,&found))return;
    /* Cut only independently asserted coordinates. For shared subjects,
       the first clause must be parsed and affirmative; a negative or a
       conditional auxiliary never scopes over a reconstructed clause. */
    for(size_t j=a+1;j+1<z;j++){
        const char*w=s->w[j].k;
        if(EP_IS(w,"and","but","yet")){
            bool neg=false;for(size_t i=a;i<j;i++)if(ep_neg(s->w[i].k))neg=true;
            EpRange actor={0};
            if(pg_source_clean(s,a,j)&&pg_clause(k,s,a,j,inherit,q,r,proof,p,&actor)){
                EpRange next={0};
                if((!pg_source_clean(s,j+1,z)||!pg_clause(k,s,j+1,z,(EpRange){0,0},q,r,proof,p,&next))&&!neg&&pg_nonempty(actor))
                    pg_segment(k,s,j+1,z,actor,q,r,proof,p,depth+1);
                return;
            }
        }
        if(EP_IS(w,"because","although","though","when","while","whereas")){
            bool neg=false;for(size_t i=a;i<j;i++)if(ep_neg(s->w[i].k))neg=true;
            if(!neg){EpRange prior=p->cause;if(p->wh&&ep_eq(s,j,"because"))p->cause=(EpRange){j,z};
                pg_segment(k,s,a,j,inherit,q,r,proof,p,depth+1);p->cause=prior;}
            return;
        }
    }
    /* A narrated series may contain several explicitly asserted finite
       clauses sharing one named actor, separated by commas and a final
       conjunction. Commas inside nominal modifiers do not fit this rule. */
    for(size_t cut=a+2;cut+1<z;cut++)if(s->w[cut].comma){
        size_t b=cut;if(EP_IS(s->w[b].k,"and","but","yet"))b++;
        if(b>=z||!pg_source_clean(s,a,cut)||!pg_source_clean(s,b,z))continue;
        bool neg=false;for(size_t j=a;j<cut;j++)if(ep_neg(s->w[j].k))neg=true;
        if(neg)continue;
        char verb[80];bool verb_start=pg_head(s->w[b].k).kind||pg_lemma(k,s->w[b].k,LX_BASE|LX_THIRD|LX_PAST,verb);
        if(!verb_start)continue;
        EpRange actor={0};
        if(pg_clause(k,s,a,cut,inherit,q,r,proof,p,&actor)&&pg_nonempty(actor)){
            pg_segment(k,s,b,z,actor,q,r,proof,p,depth+1);return;
        }
    }
    /* Comma-delimited apposition: parse material after the second comma
       with the exact subject before the first. No other sentence's noun
       or pronoun can be promoted to the participant. */
    size_t left=a+1;while(left<z&&!s->w[left].comma)left++;
    if(left>=z||!pg_np(s,(EpRange){a,left}))return;
    size_t right=left+1;while(right<z&&!s->w[right].comma)right++;
    if(right>=z||!pg_np(s,(EpRange){left,right}))return;
    if(pg_source_clean(s,a,z))pg_clause(k,s,right,z,(EpRange){a,left},q,r,proof,p,NULL);
}
static bool pg_sentence(const char**cursor,EpSpan*x){
    const char*p=*cursor;while(*p&&isspace((unsigned char)*p))p++;
    if(!*p){*cursor=p;return false;}
    x->a=p;bool quote=false;
    for(;*p;p++){
        if(*p=='"'){quote=!quote;continue;}
        if(!strncmp(p,"“",3)){quote=true;p+=2;continue;}
        if(!strncmp(p,"”",3)){quote=false;p+=2;continue;}
        if(!quote&&(*p==';'||*p=='?'||*p=='!'||*p=='\n'||(*p=='.'&&!lang_nonterminal_period(x->a,p)))){p++;break;}
    }
    x->z=p;*cursor=p;return x->a<x->z;
}
bool reading_polar_growth(const Knowledge*k,const char*body,const char*q,Evidence*out,bool*polar){
    if(!k||!body||!q||!out||out->n||!polar)return false;
    *polar=false;if(strlen(body)>CHAT_DOCUMENT_MAX||strlen(q)>CHAT_TEXT_MAX||!chat_is_english(q))return true;
    EpTokens query={0};PgProps requests={0};if(!pg_question(&query,k,q,&requests))return true;
    PgProof proof={0};const char*cursor=body;EpSpan unit={0};
    while(pg_sentence(&cursor,&unit)){
        if(!ep_clean(unit))continue;
        EpTokens s=ep_tokens(unit);if(s.bad||s.n<2)continue;
        pg_segment(k,&s,0,s.n,(EpRange){0,0},&query,&requests,unit,&proof,0);
    }
    bool ok=true;const EpSpan records[]={proof.yes,proof.no};
    for(size_t i=0;i<2&&ok;i++)if(records[i].a){
        char*raw=chat_slice(records[i].a,(size_t)(records[i].z-records[i].a));
        ok=raw&&hm_source_valid(body,raw)&&evidence_add(out,i?"反証":"一致","原文内の主体・述語・目的語・極性・範囲",raw,"hds-polar-growth-v1");
        free(raw);
    }
    if(ok&&out->n)*polar=true;
    return ok;
}
bool hm_polar_growth_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    return g&&g->body?reading_polar_growth(k,g->body,q,out,polar):true;
}

/* Public ordinary reading and shared graph operation use the same source
 * sentence observations and the same typed request coordinates. */
static bool pg_read_wh(const Knowledge*k,const char*body,const char*q,const char*old,Evidence*out,bool*polar){
    if(!k||!body||!q||!out||out->n||!polar)return false;
    *polar=false;if(strlen(body)>CHAT_DOCUMENT_MAX||strlen(q)>CHAT_TEXT_MAX||!chat_is_english(q))return true;
    EpTokens query={0};PgWhSet requests={0};if(!pg_wh_question(k,q,&query,&requests))return true;
    if(old){
        bool applicable=false,adjunct=false,coordinated=false;
        EpTokens answer=ep_tokens((EpSpan){old,old+strlen(old)});
        for(size_t j=0;j<answer.n;j++){
            if(EP_IS(answer.w[j].k,"to","by","using","without"))adjunct=true;
            if(ep_eq(&answer,j,"and"))coordinated=true;
        }
        for(size_t j=0;j<requests.n;j++){
            const PgWh*r=requests.v+j;
            if((pg_transfer_prep(r->prop.verb)&&(r->ask==PG_WH_PATIENT||(r->ask==PG_WH_PREP&&EP_IS(r->prep,"to","for"))))||
               (adjunct&&r->ask==PG_WH_PATIENT)||(coordinated&&r->ask==PG_WH_MANNER))applicable=true;
        }
        if(!applicable)return true;
    }
    PgProps unused={0};PgProof proof={.wh=&requests,.answers=out,.old=old};const char*cursor=body;EpSpan unit={0};
    while(!proof.failed&&!proof.overflow&&pg_sentence(&cursor,&unit)){
        if(!ep_clean(unit))continue;
        EpTokens source=ep_tokens(unit);if(source.bad||source.n<2)continue;
        pg_segment(k,&source,0,source.n,(EpRange){0,0},&query,&unused,unit,&proof,0);
    }
    if(proof.failed||proof.overflow||(old&&(!proof.corrected||out->n!=1)))evidence_free(out);
    return !proof.failed;
}
bool reading_wh_growth(const Knowledge*k,const char*body,const char*q,Evidence*out,bool*polar){
    return pg_read_wh(k,body,q,NULL,out,polar);
}
bool reading_wh_role_correction(const Knowledge*k,const char*body,const char*q,const char*old,Evidence*out){
    if(!old)return true;
    bool polar=false;
    return pg_read_wh(k,body,q,old,out,&polar);
}
bool hm_wh_growth_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    return g&&g->body?reading_wh_growth(k,g->body,q,out,polar):true;
}


/* A single explicit lexical occurrence is a precondition for rejecting
 * legacy projected actuality. Competing mentions in an unparsed or
 * alternative source event keep the result outside this narrow veto. */
static size_t pg_verb_mentions(const Knowledge*k,const char*body,const char*verb){
    size_t n=0;const char*cursor=body;EpSpan unit={0};
    while(pg_sentence(&cursor,&unit)){
        EpTokens t=ep_tokens(unit);
        if(t.bad)return SIZE_MAX;
        for(size_t i=0;i<t.n;i++)
            if(ep_lemma(k,t.w[i].k,LX_BASE|LX_PAST|LX_PART|LX_ING|LX_THIRD,verb,NULL)){if(n==SIZE_MAX-1)return SIZE_MAX;n++;}
    }
    return n;
}
bool reading_wh_privative_rejected(const Knowledge*k,const char*body,const char*q,const char*old){
    if(!k||!body||!q||!old||!chat_is_english(q)||strlen(body)>CHAT_DOCUMENT_MAX||strlen(q)>CHAT_TEXT_MAX)return false;
    bool privative=false;
    for(const char*p=body;*p;p++)if((p==body||!isalpha((unsigned char)p[-1]))&&tolower((unsigned char)*p)=='w'){
        const char*mark="without";size_t j=0;while(mark[j]&&p[j]&&tolower((unsigned char)p[j])==mark[j])j++;
        if(!mark[j]&&!isalpha((unsigned char)p[j])){privative=true;break;}
    }
    if(!privative)return false;
    EpTokens query={0},answer=ep_tokens((EpSpan){old,old+strlen(old)});
    PgWhSet requests={0};
    if(answer.bad||!answer.n||!pg_wh_question(k,q,&query,&requests))return false;
    for(size_t i=0;i<requests.n;i++){
        const PgWh*r=requests.v+i;
        if(r->prop.negative||r->prop.modal||r->prop.aspect||!(r->ask==PG_WH_ACTOR||r->ask==PG_WH_PATIENT)||pg_verb_mentions(k,body,r->prop.verb)!=1)continue;
        const char*cursor=body;EpSpan unit={0};
        while(pg_sentence(&cursor,&unit)){
            if(!ep_clean(unit))continue;
            EpTokens s=ep_tokens(unit);if(s.bad||!pg_source_clean(&s,0,s.n))continue;
            for(size_t a=1;a<s.n&&a<=18;a++){
                EpRange actor={0,a};PgProp host={0};
                if(!pg_np(&s,actor)||!pg_at(k,&s,a,s.n,actor,&host)||!pg_asserted(&host)||host.passive)continue;
                for(size_t j=0;j<host.count;j++){
                    const PgPart*part=host.part+j;char lemma[80];
                    if(strcmp(part->prep,"without")||!pg_lemma(k,s.w[part->words.a].k,LX_ING,lemma)||strcmp(lemma,r->prop.verb))continue;
                    PgProp withheld={.actor=host.actor,.tense=host.tense};
                    snprintf(withheld.verb,sizeof withheld.verb,"%s",lemma);
                    if(!pg_tail(k,&s,part->words.a+1,part->words.z,&withheld)||!pg_match(k,&s,&withheld,&query,&r->prop))continue;
                    EpRange value=r->ask==PG_WH_ACTOR?withheld.actor:withheld.patient;
                    if(pg_old_same(&s,value,&answer)&&pg_wh_type(k,&s,value,&query,r))return true;
                }
            }
        }
    }
    return false;
}
/* Lexical narrowing of a typed WH answer must not remove 'toy/model/
 * imitation' or other explicit nonliteral modifiers. This validity
 * rejection is deliberately limited to a unique source predicate and
 * an old answer whose precise literal span is that nonliteral object. */
bool reading_wh_nonliteral_rejected(const Knowledge*k,const char*body,const char*q,const char*old){
    if(!k||!body||!q||!old||!chat_is_english(q)||strlen(body)>CHAT_DOCUMENT_MAX||strlen(q)>CHAT_TEXT_MAX)return false;
    EpTokens query={0},answer=ep_tokens((EpSpan){old,old+strlen(old)});PgWhSet requests={0};
    bool modifier=false;
    for(size_t j=0;j<answer.n;j++)if(EP_IS(answer.w[j].k,"toy","fake","imitation","model","mock","imaginary","fictional","pretend","virtual","artificial","replica","counterfeit","statue","picture","photograph","portrait","drawing"))modifier=true;
    if(!modifier||answer.bad||!answer.n||!pg_wh_question(k,q,&query,&requests))return false;
    for(size_t i=0;i<requests.n;i++){
        const PgWh*r=requests.v+i;
        if(r->prop.negative||r->prop.modal||r->ask!=PG_WH_PATIENT||!pg_nonempty(r->type)||r->type.z-r->type.a!=1||
           pg_verb_mentions(k,body,r->prop.verb)!=1)continue;
        const char*w=query.w[r->type.a].k;const char*cursor=body;EpSpan unit={0};
        if(EP_IS(w,"toy","model","replica","imitation","picture","photograph","drawing","portrait","statue"))continue;
        while(pg_sentence(&cursor,&unit)){
            if(!ep_clean(unit))continue;
            EpTokens s=ep_tokens(unit);if(s.bad||!pg_source_clean(&s,0,s.n))continue;
            for(size_t a=1;a<s.n&&a<=18;a++){
                PgProp f={0};EpRange actor={0,a};
                if(!pg_np(&s,actor)||!pg_at(k,&s,a,s.n,actor,&f)||!pg_asserted(&f)||!pg_match(k,&s,&f,&query,&r->prop)||
                   !pg_old_same(&s,f.patient,&answer)||pg_wh_type(k,&s,f.patient,&query,r))continue;
                EpRange v=f.patient;bool nonliteral=false;
                for(size_t j=v.a;j+1<v.z;j++)if(EP_IS(s.w[j].k,"toy","fake","imitation","model","mock","imaginary","fictional","pretend","virtual","artificial","replica","counterfeit","statue","picture","photograph","portrait","drawing"))nonliteral=true;
                if(!nonliteral)continue;
                LexSenses narrow={0};const char*head=s.w[v.z-1].k;
                if(!strcmp(w,head)||(k->lexicon&&lexicon_narrow(k->lexicon,head,w,&narrow)&&!narrow.limited&&narrow.n))return true;
            }
        }
    }
    return false;
}
