/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"

/* Independent, synthetic specimens of the shared observation contract.
 * These assertions test coordinates and proof ownership, not scored answers. */
enum { F_NEG=1u,F_SPEECH=2u,F_PROJECT=4u,F_DATIVE=8u,F_JA=16u,F_DERIVED=32u };
enum { Q_POLAR=1u,Q_OPEN=2u,Q_PASSIVE=4u,Q_COUNT=8u,Q_PERSON=16u,Q_CONTAIN=32u };
typedef struct {
    const char *text,*predicate;
    HmRelation relation;
    HmTime tense;
    HmScope scope;
    unsigned aspect,flags,complement,multiple;
    const char *role[HM_ROLES],*qualifier,*modal,*alias,*relative_head,*relative_full,*action;
} Spec;
typedef struct {
    Spec f;
    int ask;
    unsigned flags,measure;
    const char *class_name,*time_prep;
    size_t min_hypotheses;
} QuerySpec;
static bool equal(const char*a,const char*b){return a&&b?strcmp(a,b)==0:a==b;}
static bool contains_expected(const char*actual,const char*expected){return !expected||equal(actual,expected);}
static unsigned flags(const HmFrame*f){
    return (f->negative?F_NEG:0)|(f->speech?F_SPEECH:0)|(f->projection?F_PROJECT:0)|
        (f->dative?F_DATIVE:0)|(f->japanese?F_JA:0)|(f->derived?F_DERIVED:0);
}
static unsigned qflags(const HmRequest*r){
    return (r->polar?Q_POLAR:0)|(r->open?Q_OPEN:0)|(r->passive?Q_PASSIVE:0)|
        (r->count?Q_COUNT:0)|(r->person?Q_PERSON:0)|(r->containment?Q_CONTAIN:0);
}
static bool frame_match(const HmFrame*f,const Spec*s){
    if(!equal(f->predicate,s->predicate)||f->relation!=s->relation||f->tense!=s->tense||
       f->scope!=s->scope||f->aspect!=s->aspect||flags(f)!=s->flags||
       f->complement!=s->complement||f->multiple_roles!=s->multiple||
       !equal(f->qualifier,s->qualifier)||!equal(f->modal,s->modal)||
       !equal(f->alias,s->alias)||!equal(f->relative_head,s->relative_head)||
       !equal(f->relative_full,s->relative_full)||!contains_expected(f->action,s->action))return false;
    for(size_t r=0;r<HM_ROLES;r++)if(!equal(f->role[r],s->role[r]))return false;
    return true;
}
static bool graph_valid(const HmGraph*g){
    for(size_t i=0;i<g->n;i++){
        const HmFrame*f=&g->v[i];
        if(!hm_source_valid(g->body,f->source))return false;
        if(f->derived){
            if(f->parent[0]>=i||f->parent[1]>=i||f->parent[0]==f->parent[1])return false;
            if(!strstr(f->source,g->v[f->parent[0]].source)||!strstr(f->source,g->v[f->parent[1]].source))return false;
        }else if(f->parent[0]!=SIZE_MAX||f->parent[1]!=SIZE_MAX)return false;
    }
    return true;
}
static bool document(const Knowledge*k,const Spec*s){
    DocGraph*d=NULL;HmGraph g={.body=s->text};
    bool ok=doc_graph_build(k,s->text,&d)&&hm_observe_docgraph(d,&g);
    /* Proof and every coordinate must survive removal of the parser's owner. */
    doc_graph_free(d);
    bool found=false;
    for(size_t i=0;i<g.n;i++)if(frame_match(&g.v[i],s))found=true;
    if(!s->predicate)found=!g.n;
    ok=ok&&found&&!g.limited&&graph_valid(&g);
    hm_graph_free(&g);return ok;
}
static bool request(const Knowledge*k,const QuerySpec*s){
    HmRequests q={0};
    /* Independently owned, temporary question string. */
    char*surface=chat_dup(s->f.text);
    bool ok=surface&&hm_request_docgraph(k,NULL,surface,&q);free(surface);
    bool found=false;
    for(size_t i=0;i<q.n;i++){
        HmRequest*r=&q.v[i];if(!equal(r->frame.source,s->f.text))ok=false;
        if(frame_match(&r->frame,&s->f)&&r->ask==s->ask&&qflags(r)==s->flags&&
           r->measure==s->measure&&equal(r->class_name,s->class_name)&&equal(r->time_prep,s->time_prep))found=true;
    }
    ok=ok&&found&&!q.limited&&q.n>=s->min_hypotheses;
    hm_requests_free(&q);return ok;
}
#define D(T,P,TIME,...) {.text=(T),.predicate=(P),.relation=HM_PREDICATE,.tense=(TIME),__VA_ARGS__}
static const Spec docs[]={
    D("Dena repaired the bicycle in the shed on Tuesday with a wrench.","repair",HM_PAST,
      .role={[HM_SUBJECT]="Dena",[HM_OBJECT]="the bicycle",[HM_PLACE]="in the shed",[HM_TIME]="on Tuesday",[HM_INSTRUMENT]="with a wrench"},
      .action="repaired the bicycle in the shed on Tuesday with a wrench"),
    D("Nora did not mend the coat.","mend",HM_PAST,.flags=F_NEG,.role={[HM_SUBJECT]="Nora",[HM_OBJECT]="the coat"}),
    D("The vase was painted red by Hana.","paint",HM_PAST,.aspect=HM_PASSIVE,.complement=5,.role={[HM_SUBJECT]="Hana",[HM_OBJECT]="The vase",[HM_COMPLEMENT]="red"}),
    D("Mira might deliver the parcel tomorrow.","deliver",HM_PRESENT,.scope=HM_MODAL,.modal="might",.role={[HM_SUBJECT]="Mira",[HM_OBJECT]="the parcel",[HM_TIME]="tomorrow"}),
    D("Nora said that Lila closed the door.","say",HM_PAST,.flags=F_SPEECH,.complement=2,.role={[HM_SUBJECT]="Nora",[HM_COMPLEMENT]="that Lila closed the door"}),
    D("If the alarm rings, Nora leaves.","leave",HM_PRESENT,.scope=HM_CONDITION,.role={[HM_SUBJECT]="Nora"}),
    D("Mira had repaired the lock.","repair",HM_PAST,.aspect=HM_PERFECT,.role={[HM_SUBJECT]="Mira",[HM_OBJECT]="the lock"}),
    D("Niko was still repairing the cabinet.","repair",HM_PAST,.aspect=HM_PROGRESS,.qualifier="was still repairing",.role={[HM_SUBJECT]="Niko",[HM_OBJECT]="the cabinet"}),
    D("Lena gave Toma a notebook.","give",HM_PAST,.flags=F_DATIVE,.role={[HM_SUBJECT]="Lena",[HM_OBJECT]="a notebook",[HM_RECIPIENT]="Toma"}),
    D("Nela traveled from London to York.","travel",HM_PAST,.role={[HM_SUBJECT]="Nela",[HM_DESTINATION]="to York",[HM_ORIGIN]="from London"}),
    D("The mechanic carefully adjusted the hinge.","adjust",HM_PAST,.role={[HM_SUBJECT]="The mechanic",[HM_OBJECT]="the hinge",[HM_MANNER]="carefully"}),
    D("Nela finished the work because of the deadline.","finish",HM_PAST,.role={[HM_SUBJECT]="Nela",[HM_OBJECT]="the work",[HM_CAUSE]="of the deadline"}),
    D("Dara walked to the shed to collect the bucket.","walk",HM_PAST,.role={[HM_SUBJECT]="Dara",[HM_DESTINATION]="to the shed",[HM_PURPOSE]="to collect the bucket"}),
    D("A mechanic named Dena repaired the engine.","repair",HM_PAST,.alias="A mechanic",.role={[HM_SUBJECT]="Dena",[HM_OBJECT]="the engine"}),
    D("Nela reportedly opened the gate.","open",HM_PAST,.scope=HM_REPORT,.role={[HM_SUBJECT]="Nela",[HM_OBJECT]="the gate",[HM_MANNER]="reportedly"}),
    D("The clerk will open the office tomorrow.","open",HM_FUTURE,.role={[HM_SUBJECT]="The clerk",[HM_OBJECT]="the office",[HM_TIME]="tomorrow"}),
    D("Omar opened the chest. He removed the key.","remove",HM_PAST,.flags=F_PROJECT,.role={[HM_SUBJECT]="Omar",[HM_OBJECT]="the key"}),
    D("The woman who repaired the watch left.","repair",HM_PAST,.flags=F_PROJECT,.relative_head="The woman",.relative_full="The woman who repaired the watch",.role={[HM_SUBJECT]="The woman who repaired the watch",[HM_OBJECT]="the watch"}),
    D("太郎は東京へ行った。","行く",HM_PAST,.flags=F_JA,.role={[HM_SUBJECT]="太郎",[HM_DESTINATION]="東京"}),
    D("The gate opens on Monday at noon.","open",HM_PRESENT,.multiple=1u<<HM_TIME,.role={[HM_SUBJECT]="The gate",[HM_TIME]="on Monday\nat noon"}),
    D("Mira promised to wash the dish.","promise",HM_PAST,.flags=F_SPEECH,.complement=1,.role={[HM_SUBJECT]="Mira",[HM_COMPLEMENT]="to wash the dish"}),
    {.text="Rina arrived before the bus departed.",.predicate="before",.relation=HM_BEFORE,.tense=HM_PAST,.flags=F_DERIVED|F_PROJECT,.role={[HM_SUBJECT]="Rina arrived",[HM_OBJECT]="the bus departed"}},
    {.text="The bus departed after Mira arrived.",.predicate="before",.relation=HM_BEFORE,.tense=HM_PAST,.flags=F_DERIVED|F_PROJECT,.role={[HM_SUBJECT]="Mira arrived",[HM_OBJECT]="The bus departed"}},
    {.text="The alarm rang because the battery failed.",.predicate="cause",.relation=HM_CAUSAL,.tense=HM_PAST,.flags=F_DERIVED|F_PROJECT,.role={[HM_SUBJECT]="the battery failed",[HM_OBJECT]="The alarm rang"}},
    {.text="Did the mechanic open the chest?",.predicate=NULL}
};
static const QuerySpec queries[]={
    {.f=D("Who repaired the bicycle?","repair",HM_PAST,.role={[HM_OBJECT]="the bicycle"}),.ask=HM_SUBJECT,.flags=Q_PERSON},
    {.f=D("What did Dena repair?","repair",HM_PAST,.role={[HM_SUBJECT]="Dena"},.action="did repair"),.ask=HM_OBJECT,.min_hypotheses=2},
    {.f=D("Did Dena repair the bicycle?","repair",HM_PAST,.role={[HM_SUBJECT]="Dena",[HM_OBJECT]="the bicycle"}),.ask=-1,.flags=Q_POLAR,.min_hypotheses=2},
    {.f=D("Did Nora not mend the coat?","mend",HM_PAST,.flags=F_NEG,.role={[HM_SUBJECT]="Nora",[HM_OBJECT]="the coat"}),.ask=-1,.flags=Q_POLAR},
    {.f=D("By whom was the vase painted?","paint",HM_PAST,.aspect=HM_PASSIVE,.role={[HM_OBJECT]="the vase"}),.ask=HM_SUBJECT,.flags=Q_PASSIVE|Q_PERSON,.min_hypotheses=2},
    {.f=D("Might Mira deliver the parcel tomorrow?","deliver",HM_PRESENT,.scope=HM_MODAL,.modal="might",.role={[HM_SUBJECT]="Mira",[HM_OBJECT]="the parcel",[HM_TIME]="tomorrow"}),.ask=-1,.flags=Q_POLAR},
    {.f=D("What did Nora say?","say",HM_PAST,.flags=F_SPEECH,.role={[HM_SUBJECT]="Nora"}),.ask=HM_OBJECT},
    {.f=D("What had Mira repaired?","repair",HM_PAST,.aspect=HM_PERFECT,.role={[HM_SUBJECT]="Mira"}),.ask=HM_OBJECT},
    {.f=D("What was Niko still repairing?","repair",HM_PAST,.aspect=HM_PROGRESS,.qualifier="was still repairing",.role={[HM_SUBJECT]="Niko"}),.ask=HM_OBJECT,.min_hypotheses=2},
    {.f=D("What did Lena give Toma?","give",HM_PAST,.role={[HM_SUBJECT]="Lena",[HM_RECIPIENT]="Toma"}),.ask=HM_OBJECT},
    {.f=D("Where did Dena repair the bicycle?","repair",HM_PAST,.role={[HM_SUBJECT]="Dena",[HM_OBJECT]="the bicycle"}),.ask=HM_PLACE},
    {.f={.text="What is in the trunk?",.predicate="contain",.relation=HM_CONTAIN,.tense=HM_PRESENT,.role={[HM_SUBJECT]="the trunk"}},.ask=HM_OBJECT,.flags=Q_CONTAIN,.min_hypotheses=2},
    {.f=D("How many books did Nela buy?","buy",HM_PAST,.role={[HM_SUBJECT]="Nela"}),.ask=HM_OBJECT,.flags=Q_COUNT,.class_name="books"},
    {.f=D("When did Dena work until?","work",HM_PAST,.role={[HM_SUBJECT]="Dena"}),.ask=HM_TIME,.time_prep="until"},
    {.f=D("How tall is the tower?","be",HM_PRESENT,.role={[HM_SUBJECT]="the tower"}),.ask=HM_MANNER,.measure=HM_MEASURE_HEIGHT},
    {.f=D("What did the clerk do?","do",HM_PAST,.role={[HM_SUBJECT]="the clerk"}),.ask=-2,.flags=Q_OPEN},
    {.f=D("太郎はどこへ行ったか？","行く",HM_PAST,.flags=F_JA,.role={[HM_SUBJECT]="太郎"}),.ask=HM_DESTINATION},
    {.f=D("Did Nora leave if the alarm rang?","leave",HM_PAST,.scope=HM_CONDITION,.role={[HM_SUBJECT]="Nora",[HM_OBJECT]="if the alarm rang"}),.ask=-1,.flags=Q_POLAR},
    {.f=D("Which instrument repaired the bicycle?","repair",HM_PAST,.role={[HM_OBJECT]="the bicycle"}),.ask=HM_SUBJECT,.class_name="instrument",.min_hypotheses=2}
};
#undef D
/* Edge kind, endpoint polarity and source boundaries remain separate.
 * A co-occurrence, condition, or statement without a connective cannot
 * become a causal/ordered edge through the adapter. */
static bool no_edges(const Knowledge*k,const char*body){
    DocGraph*d=NULL;HmGraph g={.body=body};bool ok=doc_graph_build(k,body,&d)&&hm_observe_docgraph(d,&g);
    doc_graph_free(d);for(size_t i=0;i<g.n;i++)if(g.v[i].relation==HM_CAUSAL||g.v[i].relation==HM_BEFORE)ok=false;
    hm_graph_free(&g);return ok;
}
static bool invalid_source(const Knowledge*k){
    DocGraph*d=NULL;HmGraph g={.body="The gate stayed closed."};
    bool ok=doc_graph_build(k,"Nela opened the gate.",&d)&&hm_observe_docgraph(d,&g)&&!g.n&&g.limited;
    doc_graph_free(d);hm_graph_free(&g);return ok;
}
static bool limited_request(const Knowledge*k){
    char q[900];q[0]='\0';for(size_t i=0;i<290;i++)strcat(q,"a ");
    HmRequests r={0};bool ok=hm_request_docgraph(k,NULL,q,&r)&&r.limited&&!r.n;
    hm_requests_free(&r);return ok;
}
static bool legacy_equivalent(const Knowledge*k){
    const char *body="Dena repaired the bicycle in the shed.";
    const char *question="What did Dena repair?";
    DocGraph*d=NULL;Evidence e={0};DocAnswer r={0};HmRequests q={0};
    bool ok=doc_graph_build(k,body,&d)&&hm_request_docgraph(k,d,question,&q)&&q.n>=2&&
        doc_graph_query(k,d,question,&e,&r)&&e.n==1&&equal(e.e[0].value,"bicycle");
    evidence_free(&e);free(r.focus);hm_requests_free(&q);doc_graph_free(d);return ok;
}
static bool measure_coordinate(unsigned kind,const char*expected){
    HmFrame f={.predicate="be",.role={[HM_SUBJECT]="The cabinet",[HM_OBJECT]="12 meters tall"}};
    char*v=hm_measure_value(&f,kind);bool ok=equal(v,expected);free(v);return ok;
}
int main(void){
    Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 1;
    size_t n=0,pass=0;
#define CHECK(C,NAME) do{bool good=(C);n++;if(good)pass++;else printf("FAIL %zu %s\n",n,(NAME));}while(0)
    for(size_t i=0;i<sizeof docs/sizeof*docs;i++)CHECK(document(&k,&docs[i]),docs[i].text);
    for(size_t i=0;i<sizeof queries/sizeof*queries;i++)CHECK(request(&k,&queries[i]),queries[i].f.text);
    CHECK(no_edges(&k,"Mira left when the bell rang."),"co-occurrence");
    CHECK(no_edges(&k,"If Mira left, the bell rang."),"condition");
    CHECK(no_edges(&k,"Mira left. The bell rang."),"separate assertions");
    CHECK(invalid_source(&k),"foreign body cannot ground observation");
    CHECK(limited_request(&k),"token capacity is explicit");
    CHECK(legacy_equivalent(&k),"query collector is independent of existing evaluation");
    CHECK(measure_coordinate(HM_MEASURE_HEIGHT,"12 meters"),"explicit height projection");
    CHECK(measure_coordinate(HM_MEASURE_WIDTH,NULL),"height does not entail width");
    CHECK(measure_coordinate(999,NULL),"undefined measure is unobserved");
#undef CHECK
    printf("HDS DocGraph adapter %zu/%zu\n",pass,n);kb_close(&k);return pass==n?0:1;
}
