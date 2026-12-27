/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_meaning.h"
#include "chat_exp_polar_private.h"

/* Finite projection of observed event. Direction, participant, tense and
   restrictions remain explicit; the original source is the only proof. */
typedef enum {SF_NONE,SF_ARRIVE,SF_ENTER,SF_EXIT,SF_DEPART,SF_GIVE,SF_RECEIVE,SF_DONATE,SF_DELIVER,SF_LEND,SF_BORROW,SF_WIN,SF_LOSE,SF_PASS,SF_FAIL,SF_ACCEPT,SF_AGREE,SF_ATTEND,SF_PARTICIPATE,SF_OCCUR,SF_DIE,SF_CARE,SF_USE,SF_END} SfKind;
enum {SF_AGENT,SF_THEME,SF_ENDPOINT,SF_FIELDS};
typedef struct {SfKind kind;const HmFrame*f;const char*value[SF_FIELDS];int roles[HM_ROLES];unsigned consumed;} SfFlow;
static bool sf_prefix(const char*s,const char*p){
    if(!s)return false;
    while(*p)if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;
    return true;
}
static const char*sf_unprep(const char*s){
    const char*const p[]={"out of ","into ","from ","towards ","toward ","through ","at ","in ","to ","on ","for ","of ","by ",NULL};
    if(!s)return NULL;
    for(size_t j=0;p[j];j++)if(sf_prefix(s,p[j]))return s+strlen(p[j]);
    return s;
}
static bool sf_ref(const char*s){
    if(!s||!*s)return true;
    return EP_IS(s,"he","she","it","they","we","him","her","them","this","that","these","those","there","here","i","you","me","us")||
        sf_prefix(s,"his ")||sf_prefix(s,"their ")||sf_prefix(s,"her ")||sf_prefix(s,"its ")||sf_prefix(s,"some ")||sf_prefix(s,"another ")||sf_prefix(s,"any ");
}
static bool sf_nominal(const char*s){
    if(!s||sf_ref(s)||strlen(s)>180||strpbrk(s,"\n\r;:!?[]()\""))return false;
    EpTokens t=ep_tokens((EpSpan){s,s+strlen(s)});
    if(t.bad||!t.n||t.n>18)return false;
    for(size_t i=0;i<t.n;i++){
        const char*w=t.w[i].k;
        if(ep_conj(w)||ep_neg(w)||ep_aux(w)||ep_uncertain(w)||ep_report(w)||EP_IS(w,"who","where","which","that","whether","what","any","both","either","neither","fake","toy","imaginary","alleged","former")||(i&&t.w[i].comma))return false;
    }
    return true;
}
static bool sf_head(const char*s,char out[80]){
    if(!s||!sf_nominal(s))return false;
    EpTokens t=ep_tokens((EpSpan){s,s+strlen(s)});
    if(!t.n||t.bad)return false;
    for(size_t j=0;j<t.n;j++)if(ep_eq(&t,j,"of")&&j){snprintf(out,80,"%s",t.w[j-1].k);return true;}
    snprintf(out,80,"%s",t.w[t.n-1].k);return true;
}
static bool sf_class(const Knowledge*k,const char*s,const char*type){
    char h[80];if(!sf_head(s,h)||!k->lexicon)return false;
    LexClassResult c=LEX_UNOBSERVED;
    return lexicon_classify(k->lexicon,h,type,&c,NULL)&&c==LEX_CONFIRMED;
}
/* A transitive 'reach' object is spatial only with a location, never a
   conclusion, agreement, score, age or goal. */
static bool sf_location(const Knowledge*k,const char*s){
    char h[80];if(!sf_head(sf_unprep(s),h))return false;
    if(EP_IS(h,"room","hall","house","home","apartment","building","site","village","town","city","country","island","airport","station","port","harbor","harbour","dock","shore","beach","coast","school","college","university","hospital","library","museum","theater","theatre","shop","market","store","office","factory","warehouse","farm","forest","park","garden","camp","campus","bridge","gate","door","entrance","border","mountain","summit","valley","hotel","restaurant","church","temple","arena","stadium","street","road","square","avenue","river","lake","platform","terminal","destination","district","neighborhood","neighbourhood","cabin","hut","tent","shelter","garage","yard","floor","kitchen","bedroom","bathroom"))return true;
    return sf_class(k,sf_unprep(s),"location")||sf_class(k,sf_unprep(s),"geographical area");
}
static bool sf_contest(const Knowledge*k,const char*s){
    char h[80];if(!sf_head(s,h)||!sf_prefix(s,"the "))return false;
    return EP_IS(h,"match","game","race","contest","competition","tournament","election","battle","fight","duel","championship","final","semifinal","round")||sf_class(k,s,"contest");
}
static bool sf_assessment(const Knowledge*k,const char*s){
    char h[80];if(!sf_head(s,h)||!sf_prefix(s,"the "))return false;
    return EP_IS(h,"test","exam","examination","assessment","inspection","trial","evaluation","audit","quiz")||sf_class(k,s,"examination");
}
static bool sf_invitation(const char*s){
    char h[80];return sf_head(s,h)&&EP_IS(h,"invitation","offer","proposal","request","suggestion","terms","deal","agreement","conditions","plan");
}
static bool sf_plain(const HmFrame*f){
    return f&&f->scope==HM_ASSERT&&!f->modal&&!f->qualifier&&!f->speech&&!f->japanese&&!f->complement&&
        !(f->aspect&(HM_PROGRESS|HM_PERFECT|HM_PASSIVE))&&(f->relation==HM_PREDICATE||f->relation==HM_TRANSFER)&&f->predicate;
}
static void sf_map(SfFlow*x,int role,int field){
    x->roles[role]=field;x->consumed|=1u<<(unsigned)role;x->value[field]=sf_unprep(x->f->role[role]);
}
static bool sf_map_one(SfFlow*x,int field,const int*options,size_t n,int ask){
    int which=-1;
    for(size_t j=0;j<n;j++){int role=options[j];if(x->f->role[role]||ask==role){if(which>=0)return false;which=role;}}
    if(which>=0)sf_map(x,which,field);
    return which>=0;
}
static bool sf_normalize(const Knowledge*k,const HmFrame*f,int ask,SfFlow*x){
    if(!sf_plain(f))return false;
    *x=(SfFlow){0};x->f=f;for(size_t j=0;j<HM_ROLES;j++)x->roles[j]=-1;
    const char*v=f->predicate;
    const int to[]={HM_DESTINATION,HM_PLACE,HM_RECIPIENT,HM_OBJECT,HM_COMPLEMENT};
    const int from[]={HM_ORIGIN,HM_OBJECT,HM_PLACE,HM_COMPLEMENT};
    const int recipient[]={HM_RECIPIENT,HM_DESTINATION};const int origin[]={HM_ORIGIN};
    sf_map(x,HM_SUBJECT,SF_AGENT);
    if(EP_IS(v,"arrive","reach","enter","exit","depart","leave","go")){
        bool arrival=EP_IS(v,"arrive","reach"),entry=chat_equal(v,"enter"),exit=chat_equal(v,"exit"),depart=EP_IS(v,"depart","leave");
        if(chat_equal(v,"go")){
            const char*o=f->role[HM_OBJECT],*d=f->role[HM_DESTINATION],*p=f->role[HM_PLACE],*s=f->role[HM_ORIGIN];
            entry=sf_prefix(o,"into ")||sf_prefix(d,"into ")||sf_prefix(p,"into ");
            exit=sf_prefix(o,"out of ")||sf_prefix(d,"out of ")||sf_prefix(p,"out of ")||sf_prefix(s,"out of ");
            if(!entry&&!exit)return false;
        }
        x->kind=arrival?SF_ARRIVE:entry?SF_ENTER:exit?SF_EXIT:depart?SF_DEPART:SF_NONE;
        if(x->kind==SF_NONE)return false;
        bool toward=x->kind==SF_ARRIVE||x->kind==SF_ENTER;
        if(!sf_map_one(x,SF_ENDPOINT,toward?to:from,toward?sizeof to/sizeof*to:sizeof from/sizeof*from,ask))return false;
        const char*endpoint=x->value[SF_ENDPOINT];
        if(endpoint&&EP_IS(v,"reach","enter","exit","leave")&&!sf_location(k,endpoint))return false;
    }else if(EP_IS(v,"give","receive","get","donate","deliver","lend","borrow")){
        x->kind=chat_equal(v,"give")?SF_GIVE:EP_IS(v,"receive","get")?SF_RECEIVE:chat_equal(v,"donate")?SF_DONATE:chat_equal(v,"deliver")?SF_DELIVER:chat_equal(v,"lend")?SF_LEND:SF_BORROW;
        sf_map(x,HM_OBJECT,SF_THEME);
        if(x->kind==SF_RECEIVE||x->kind==SF_BORROW){
            x->roles[HM_SUBJECT]=SF_ENDPOINT;x->value[SF_ENDPOINT]=x->value[SF_AGENT];x->value[SF_AGENT]=NULL;
            (void)sf_map_one(x,SF_AGENT,origin,sizeof origin/sizeof*origin,ask);
        }else (void)sf_map_one(x,SF_ENDPOINT,recipient,sizeof recipient/sizeof*recipient,ask);
        if(x->kind==SF_RECEIVE&&chat_equal(v,"get")&&!x->value[SF_AGENT]&&ask!=HM_ORIGIN)return false;
        if(!x->value[SF_THEME]&&ask!=HM_OBJECT)return false;
    }else if(EP_IS(v,"win","lose","pass","fail")){
        x->kind=chat_equal(v,"win")?SF_WIN:chat_equal(v,"lose")?SF_LOSE:chat_equal(v,"pass")?SF_PASS:SF_FAIL;
        sf_map(x,HM_OBJECT,SF_THEME);
        if(!x->value[SF_THEME]||(x->kind==SF_WIN||x->kind==SF_LOSE?!sf_contest(k,x->value[SF_THEME]):!sf_assessment(k,x->value[SF_THEME])))return false;
    }else if(EP_IS(v,"accept","agree")){
        x->kind=chat_equal(v,"accept")?SF_ACCEPT:SF_AGREE;
        if(!sf_map_one(x,SF_THEME,to,sizeof to/sizeof*to,ask))return false;
        if(x->value[SF_THEME]&&!sf_invitation(x->value[SF_THEME]))return false;
    }else if(EP_IS(v,"attend","participate","occur","happen","die","care","use","end")){
        x->kind=chat_equal(v,"attend")?SF_ATTEND:chat_equal(v,"participate")?SF_PARTICIPATE:EP_IS(v,"occur","happen")?SF_OCCUR:chat_equal(v,"die")?SF_DIE:chat_equal(v,"care")?SF_CARE:chat_equal(v,"use")?SF_USE:SF_END;
        if(x->kind==SF_ATTEND||x->kind==SF_PARTICIPATE||x->kind==SF_CARE||x->kind==SF_USE)(void)sf_map_one(x,SF_THEME,to,sizeof to/sizeof*to,ask);
    }else return false;
    if(!x->kind||(!f->role[HM_SUBJECT]&&ask!=HM_SUBJECT))return false;
    for(size_t j=0;j<SF_FIELDS;j++)if(x->value[j]&&!sf_nominal(x->value[j]))return false;
    return true;
}
/* Relation direction is explicit. Receiving a donated/delivered item is
   entailed by completed transfer, but receipt never determines why. */
static int sf_relation(SfKind source,SfKind request){
    if(source==request)return 1;
    if((source==SF_ENTER&&request==SF_ARRIVE)||(source==SF_EXIT&&request==SF_DEPART))return 1;
    if((source==SF_GIVE||source==SF_DONATE||source==SF_DELIVER||source==SF_LEND||source==SF_BORROW)&&request==SF_RECEIVE)return 1;
    if((source==SF_LEND&&request==SF_BORROW)||(source==SF_BORROW&&request==SF_LEND))return 1;
    if(source==SF_DONATE&&request==SF_GIVE)return 1;
    if((source==SF_WIN&&request==SF_LOSE)||(source==SF_LOSE&&request==SF_WIN)||(source==SF_PASS&&request==SF_FAIL)||(source==SF_FAIL&&request==SF_PASS))return -1;
    if(source==SF_ACCEPT&&request==SF_AGREE)return 1;
    if(source==SF_PARTICIPATE&&request==SF_ATTEND)return 1;
    return 0;
}
static bool sf_equal(const char*a,const char*b){
    if(!a||!b)return a==b;
    if((sf_prefix(a,"a ")||sf_prefix(a,"an "))&&sf_prefix(b,"the "))return false;
    return hm_same(a,b);
}
static bool sf_match(const SfFlow*a,const SfFlow*b,int relation){
    if(a->f->tense!=b->f->tense&&b->f->tense!=HM_TENSE_ANY)return false;
    if(a->f->negative&&(relation<0||a->kind!=b->kind))return false;
    if(a->f->negative&&strcmp(a->f->predicate,b->f->predicate))return false;
    for(size_t j=0;j<SF_FIELDS;j++){
        if(b->value[j]&&!sf_equal(a->value[j],b->value[j]))return false;
        if(a->f->negative&&a->value[j]&&!b->value[j])return false;
    }
    for(size_t j=0;j<HM_ROLES;j++){
        bool ar=(a->consumed&(1u<<j))!=0,br=(b->consumed&(1u<<j))!=0;
        if(!br&&b->f->role[j]&&(ar||!sf_equal(a->f->role[j],b->f->role[j])))return false;
        if(a->f->negative&&!ar&&a->f->role[j]&&(br||!b->f->role[j]))return false;
        if(relation<0&&j==HM_TIME&&!hm_same(a->f->role[j],b->f->role[j])&&b->f->role[j])return false;
    }
    return true;
}
static bool sf_person(const Knowledge*k,const char*v){
    if(!v)return false;
    char h[80];if(!sf_head(v,h))return false;
    if(EP_IS(h,"person","man","woman","boy","girl","student","teacher","worker","friend","doctor","engineer","farmer","courier","mechanic","nurse","driver","captain","owner","leader","child","author","scientist","director","pilot","guard","clerk","carpenter","shopkeeper","father","mother","daughter","son","neighbor","neighbour","visitor","passenger"))return true;
    return (isupper((unsigned char)*v)&&!sf_prefix(v,"the ")&&!sf_prefix(v,"a ")&&!sf_prefix(v,"an "))||sf_class(k,v,"person");
}
static bool sf_class_match(const Knowledge*k,const char*v,const HmRequest*q){
    if(q->person&&!sf_person(k,v))return false;
    if(!q->class_name)return true;
    if(hm_same(v,q->class_name))return true;
    char h[80];return sf_head(v,h)&&(hm_same(h,q->class_name)||sf_class(k,v,q->class_name));
}
static bool sf_record(const HmGraph*g,Evidence*out,const char*v,const char*source){
    if(!v||!*v||!hm_source_valid(g->body,source))return true;
    for(size_t j=0;j<out->n;j++)if(hm_same(out->e[j].value,v))return true;
    return evidence_add(out,v,"提示資料（作用の意味座標・方向・結果）",source,"hds-semantic-flow-v1");
}
static bool sf_project_requests(const Knowledge*k,const HmGraph*g,const HmRequests*r,Evidence*out,bool*polar){
    bool seen=false,ok=true;
    for(size_t i=0;i<r->n&&ok;i++){
        const HmRequest*q=r->v+i;
        if(q->edge_query||q->measure||q->count||q->open||q->event_bound||q->containment)continue;
        SfFlow wanted={0};if(!sf_normalize(k,&q->frame,q->ask,&wanted))continue;
        if(q->ask>=HM_ROLES||(!q->polar&&q->ask<0)||(!q->polar&&q->frame.negative))continue;
        for(size_t j=0;j<g->n&&ok;j++){
            const HmFrame*f=g->v+j;SfFlow got={0};
            if(f->multiple_roles||!sf_normalize(k,f,-1,&got)||!hm_source_valid(g->body,f->source))continue;
            int relation=sf_relation(got.kind,wanted.kind);
            if(!relation||!sf_match(&got,&wanted,relation))continue;
            const char*v=NULL;
            if(q->polar){
                bool truth=relation>0&&!f->negative;
                v=truth!=q->frame.negative?"一致":"反証";
            }else{
                if(relation<0||f->negative)continue;
                int slot=wanted.roles[q->ask];
                v=slot>=0?got.value[slot]:f->role[q->ask];
                if(slot<0&&q->ask==HM_TIME&&v&&(sf_prefix(v,"in ")||sf_prefix(v,"at ")||sf_prefix(v,"on ")))v=sf_unprep(v);
                if(slot<0&&(got.kind==SF_DONATE||got.kind==SF_DELIVER||got.kind==SF_LEND||got.kind==SF_GIVE||got.kind==SF_BORROW)&&wanted.kind==SF_RECEIVE&&q->ask!=HM_TIME)continue;
                if(!v||!sf_class_match(k,v,q))continue;
            }
            if(seen&&*polar!=q->polar){evidence_free(out);return true;}
            if(out->n>=CHAT_EVIDENCE_MAX){evidence_free(out);return true;}
            seen=true;*polar=q->polar;ok=sf_record(g,out,v,f->source);
        }
    }
    return ok;
}
/* Multiword predicates form a lexical unit, not unrelated actions. */
typedef struct {const char *first,*rest,*verb;} SfConstruction;
static const SfConstruction constructions[]={
    {"pass","away","die"},{"passes","away","dies"},{"passed","away","died"},{"passing","away","dying"},
    {"take","part in","participate in"},{"takes","part in","participates in"},{"took","part in","participated in"},{"taken","part in","participated in"},{"taking","part in","participating in"},
    {"take","care of","care for"},{"takes","care of","cares for"},{"took","care of","cared for"},{"taken","care of","cared for"},{"taking","care of","caring for"},
    {"make","use of","use"},{"makes","use of","uses"},{"made","use of","used"},{"making","use of","using"},
    {"take","place","occur"},{"takes","place","occurs"},{"took","place","occurred"},{"taken","place","occurred"},{"taking","place","occurring"},
    {"come","to an end","end"},{"comes","to an end","ends"},{"came","to an end","ended"},{"coming","to an end","ending"}
};
static size_t sf_match_rest(const EpTokens*t,size_t start,const char*s){
    size_t i=start;const char*p=s;
    while(*p&&i<t->n){
        const char*z=strchr(p,' ');if(!z)z=p+strlen(p);
        if(strlen(t->w[i].k)!=(size_t)(z-p)||strncmp(t->w[i].k,p,(size_t)(z-p))||t->w[i].comma)return 0;
        i++;p=*z?z+1:z;
    }
    return *p?0:i;
}
static bool sf_event_noun(const Knowledge*k,const char*s){
    char h[80];if(!sf_head(s,h))return false;
    return EP_IS(h,"event","meeting","festival","concert","ceremony","competition","match","game","race","contest","tournament","party","wedding","funeral","conference","session","hearing","trial","interview","inspection","accident","incident","fire","explosion","earthquake","storm","exhibition","performance","demonstration","parade","debate","election","celebration","rehearsal","class","lesson","lecture")||sf_class(k,s,"event");
}
static char*sf_construction(const Knowledge*k,const EpTokens*t,EpSpan original,bool question){
    if(t->bad||t->n<2)return NULL;
    size_t a=0,z=0;const SfConstruction*match=NULL;
    for(size_t j=0;j<t->n;j++){
        const char*w=t->w[j].k;
        if(ep_uncertain(w)||ep_report(w)||ep_conj(w)||EP_IS(w,"who","which","that","unless","whether")){
            if(!question||j>0||!EP_IS(w,"who","which","what","where","when","how","why"))return NULL;
        }
        if(t->w[j].comma)return NULL;
        for(size_t i=0;i<sizeof constructions/sizeof*constructions;i++){
            const SfConstruction*c=constructions+i;
            if(strcmp(w,c->first))continue;
            size_t end=sf_match_rest(t,j+1,c->rest);
            if(!end)continue;
            if(match)return NULL;
            a=j;z=end;match=c;
        }
    }
    if(!match||!a||z<=a)return NULL;
    if(!strcmp(match->rest,"place")&&!question){
        ChatBuf b={0};bool good=ep_range_add(&b,t,(EpRange){0,a});
        if(!good||!sf_event_noun(k,b.s)){free(b.s);return NULL;}
        free(b.s);
    }
    const char*p=t->w[a].raw.a,*end=t->w[z-1].raw.z;
    ChatBuf b={0};bool ok=cb_addn(&b,original.a,(size_t)(p-original.a))&&cb_add(&b,match->verb)&&cb_addn(&b,end,(size_t)(original.z-end));
    if(!ok){free(b.s);return NULL;}
    return cb_take(&b);
}
/* Assessment sense of PASS is fixed by an explicit assessment object.
   A passed physical item or a number is not this proposition. */
static bool sf_observe_assessment(const Knowledge*k,const char*body,HmGraph*g,EpSpan span,const EpTokens*t){
    if(t->bad||t->n<3)return true;
    for(size_t i=0;i<t->n;i++)
        if(ep_conj(t->w[i].k)||ep_report(t->w[i].k)||ep_uncertain(t->w[i].k)||t->w[i].comma)return true;
    for(size_t i=1;i+1<t->n;i++){
        const char*v=t->w[i].k;bool negative=false;size_t end=i+1,actor=i;
        HmTime time=HM_TENSE_ANY;
        if(chat_equal(v,"passed"))time=HM_PAST;
        else if(chat_equal(v,"passes"))time=HM_PRESENT;
        else if(EP_IS(v,"did","does")&&i+3<t->n&&ep_eq(t,i+1,"not")&&ep_eq(t,i+2,"pass")){
            time=chat_equal(v,"did")?HM_PAST:HM_PRESENT;negative=true;end=i+3;
        }
        if(time==HM_TENSE_ANY||end>=t->n||!ep_np(t,(EpRange){0,actor},false)||!ep_np(t,(EpRange){end,t->n},false))continue;
        ChatBuf subject={0},object={0};
        bool ok=ep_range_add(&subject,t,(EpRange){0,actor})&&ep_range_add(&object,t,(EpRange){end,t->n});
        if(ok&&sf_assessment(k,object.s)&&sf_nominal(subject.s)){
            char*proof=chat_slice(span.a,(size_t)(span.z-span.a));if(!proof)ok=false;
            HmFrame f={0};f.predicate="pass";f.scope=HM_ASSERT;f.relation=HM_PREDICATE;f.tense=time;f.negative=negative;f.projection=true;
            f.source=proof;f.source_positioned=true;f.source_offset=(size_t)(span.a-body);
            f.role[HM_SUBJECT]=subject.s;f.role[HM_OBJECT]=object.s;
            if(ok)ok=hm_graph_add(g,&f);
            free(proof);
        }
        free(subject.s);free(object.s);if(!ok)return false;
    }
    return true;
}
bool hm_observe_constructions(const Knowledge*k,const char*body,HmGraph*g){
    if(!k||!body||!g||g->limited)return true;
    const char*p=body;EpSpan span;size_t n=0;bool ok=true;
    while(ok&&ep_sentence(&p,&span)&&++n<=4096){
        if(!ep_clean(span))continue;
        EpTokens t=ep_tokens(span);ok=sf_observe_assessment(k,body,g,span,&t);if(!ok)break;
        char*normalized=sf_construction(k,&t,span,false);
        if(!normalized)continue;
        DocGraph*d=NULL;HmGraph observed={.body=normalized};
        ok=doc_graph_build(k,normalized,&d)&&hm_observe_docgraph(d,&observed);
        char*proof=chat_slice(span.a,(size_t)(span.z-span.a));
        if(!proof)ok=false;
        for(size_t i=0;i<observed.n&&ok;i++){
            HmFrame f=observed.v[i];if(f.scope!=HM_ASSERT||f.speech||f.qualifier||f.modal||!f.role[HM_SUBJECT])continue;
            f.source=proof;f.source_positioned=true;f.source_offset=(size_t)(span.a-body);f.projection=true;
            f.action=NULL;f.alias=NULL;f.relative_head=NULL;f.relative_full=NULL;
            ok=hm_graph_add(g,&f);
        }
        free(proof);hm_graph_free(&observed);doc_graph_free(d);free(normalized);
    }
    return ok;
}
bool hm_semantic_flow_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    if(!k||!g||!q||!out||!polar||out->n||g->limited||strlen(q)>CHAT_TEXT_MAX||!chat_is_english(q))return true;
    *polar=false;HmRequests r={0};
    bool ok=hm_retrieval_requests(k,q,&r);
    if(ok&&!r.n)ok=hm_request_docgraph(k,NULL,q,&r);
    if(ok&&!r.limited)ok=sf_project_requests(k,g,&r,out,polar);
    hm_requests_free(&r);
    if(ok&&!out->n){
        EpSpan span={q,q+strlen(q)};EpTokens t=ep_tokens(span);char*normalized=sf_construction(k,&t,span,true);
        if(normalized){
            ok=hm_retrieval_requests(k,normalized,&r);
            if(ok&&!r.n)ok=hm_request_docgraph(k,NULL,normalized,&r);
            if(ok&&!r.limited)ok=sf_project_requests(k,g,&r,out,polar);
            if(ok&&!out->n&&!r.limited){bool conflict=false;ok=hm_project_requests(k,g,&r,out,polar,&conflict);}
            hm_requests_free(&r);free(normalized);
        }
    }
    return ok;
}

/* The time requested by WHEN is the temporal value, not its surface
   preposition. For newly observed multiword constructions, retain the
   established answer shape (April rather than in April) and exact proof. */
bool hm_constructed_time_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    if(!k||!g||!g->body||!q||out->n||!sf_prefix(q,"when "))return true;
    Evidence e={0};bool p=false,ok=hm_semantic_flow_project(k,g,q,&e,&p);
    if(ok&&e.n==1&&!p&&hm_source_valid(g->body,e.e[0].document)){
        const char*s=e.e[0].document;EpSpan span={s,s+strlen(s)};EpTokens t=ep_tokens(span);
        char*norm=sf_construction(k,&t,span,false);
        if(norm){*out=e;e=(Evidence){0};*polar=false;}
        free(norm);
    }
    evidence_free(&e);return ok;
}
