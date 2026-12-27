/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"

typedef struct {
    const char*text,*predicate,*subject,*object;
    HmRelation rel;HmTime tense;HmScope scope;bool negative;
    unsigned required,forbidden;
    const char*modal,*qualifier,*time;
} Check;
enum { P_PROJECTION=1u,P_DERIVED=2u,P_JAPANESE=4u };
static bool eq(const char*a,const char*b){return a&&b?chat_equal(a,b):a==b;}
static unsigned flags(const HmFrame*f){return (f->projection?P_PROJECTION:0)|(f->derived?P_DERIVED:0)|(f->japanese?P_JAPANESE:0);}
static bool matches(const HmFrame*f,const Check*c){
    return f->relation==c->rel&&eq(f->predicate,c->predicate)&&eq(f->role[HM_SUBJECT],c->subject)&&
        eq(f->role[HM_OBJECT],c->object)&&f->tense==c->tense&&f->scope==c->scope&&f->negative==c->negative&&
        (flags(f)&c->required)==c->required&&!(flags(f)&c->forbidden)&&
        eq(f->modal,c->modal)&&eq(f->qualifier,c->qualifier)&&eq(f->role[HM_TIME],c->time);
}
static bool valid_graph(const HmGraph*g){
    for(size_t j=0;j<g->n;j++){
        const HmFrame*f=&g->v[j];
        if(!hm_source_valid(g->body,f->source)||strstr(f->source,"Antecedent (same document):"))return false;
        if(f->derived){
            if(f->parent[0]>=j)return false;
            if(!strstr(f->source,g->v[f->parent[0]].source))return false;
        }
    }
    return true;
}
static bool observe(const Knowledge*k,const char*doc,HmGraph*g,ReadIndex*i,EventGraph*events,bool expand){
    g->body=doc;
    return reading_index_build(k,doc,i,events)&&hm_observe_docgraph(i->graph,g)&&
        hm_observe_index(k,i,g)&&(!expand||hm_expand_nominals(k,g));
}
static bool test_document(const Knowledge*k,const Check*c,bool expand){
    ReadIndex i={0};EventGraph ev={0};HmGraph g={0};bool ok=observe(k,c->text,&g,&i,&ev,expand);
    /* The graph is independently owned: drop ReadIndex and event storage. */
    reading_index_free(&i);event_graph_free(&ev);
    bool found=false;for(size_t j=0;j<g.n;j++)if(matches(g.v+j,c))found=true;
    ok=ok&&found&&valid_graph(&g);
    hm_graph_free(&g);return ok;
}
static bool no_relation(const Knowledge*k,const char*body,HmRelation rel,const char*predicate){
    ReadIndex i={0};EventGraph ev={0};HmGraph g={0};bool ok=observe(k,body,&g,&i,&ev,true);
    for(size_t j=0;j<g.n;j++)if(g.v[j].relation==rel&&(!predicate||eq(g.v[j].predicate,predicate)))ok=false;
    reading_index_free(&i);event_graph_free(&ev);hm_graph_free(&g);return ok;
}
typedef struct {Check f;int ask;bool polar,person;bool surface_only;} QCheck;
static bool test_request(const Knowledge*k,const QCheck*c){
    HmRequests r={0};bool ok=(!c->surface_only?hm_request_docgraph(k,NULL,c->f.text,&r):true)&&
        hm_nominal_surface_request(k,c->f.text,&r)&&hm_nominal_requests(k,&r);
    bool found=false;
    for(size_t j=0;j<r.n;j++){
        const HmRequest*q=r.v+j;
        if(!eq(q->frame.source,c->f.text))ok=false;
        if(matches(&q->frame,&c->f)&&q->ask==c->ask&&q->polar==c->polar&&q->person==c->person)found=true;
    }
    ok=ok&&found&&!r.limited;
    hm_requests_free(&r);return ok;
}
#define C(T,L,P,S,O,TIME,...) {.text=(T),.rel=(L),.predicate=(P),.subject=(S),.object=(O),.tense=(TIME),__VA_ARGS__}
static const Check index_cases[]={
    C("Mira's favorite color is amber.",HM_PROPERTY,"好きな色","Mira","amber",HM_PRESENT,.forbidden=P_DERIVED),
    C("The shed's roof is red.",HM_PROPERTY,"roof","The shed","red",HM_PRESENT,.forbidden=P_DERIVED),
    C("Nela has a book.",HM_PREDICATE,"have","Nela","a book",HM_PRESENT,.forbidden=P_DERIVED),
    C("Nela owns the bike.",HM_PREDICATE,"own","Nela","the bike",HM_PRESENT,.forbidden=P_DERIVED),
    C("Mira's name was not Poppy.",HM_PROPERTY,"名前","Mira","Poppy",HM_PAST,.negative=true,.forbidden=P_DERIVED),
    C("Nora is a skilled tailor.",HM_CLASS,"be","Nora","a skilled tailor",HM_PRESENT,.forbidden=P_DERIVED),
    C("Nora was not a skilled tailor.",HM_CLASS,"be","Nora","a skilled tailor",HM_PAST,.negative=true,.forbidden=P_DERIVED),
    C("The station is named Brook.",HM_PROPERTY,"名前","The station","Brook",HM_PRESENT,.forbidden=P_DERIVED),
    C("Mira is a teacher. Her nickname is Sparrow.",HM_PROPERTY,"nickname","Mira","Sparrow",HM_PRESENT,.required=P_PROJECTION,.forbidden=P_DERIVED),
    C("太郎の職業は教師です。",HM_PROPERTY,"職業","太郎","教師",HM_PRESENT,.required=P_JAPANESE,.forbidden=P_DERIVED),
    C("太郎の職業は教師ではありませんでした。",HM_PROPERTY,"職業","太郎","教師",HM_PAST,.required=P_JAPANESE,.negative=true,.forbidden=P_DERIVED),
    C("Nela had a dog.",HM_PREDICATE,"have","Nela","a dog",HM_PAST,.forbidden=P_DERIVED),
    C("Nela does not have a dog.",HM_PREDICATE,"have","Nela","a dog",HM_PRESENT,.negative=true,.forbidden=P_DERIVED),
    C("Nela has two notebooks.",HM_PREDICATE,"have","Nela","two notebooks",HM_PRESENT,.forbidden=P_DERIVED)
};
static const Check derived_cases[]={
    C("Amber is the favorite color of Mira.",HM_PROPERTY,"好きな色","Mira","Amber",HM_PRESENT,.required=P_DERIVED|P_PROJECTION),
    C("The shed's roof is red.",HM_PROPERTY,"roof","The shed","red",HM_PRESENT,.required=P_DERIVED|P_PROJECTION),
    C("Dena’s hat is green.",HM_PROPERTY,"hat","Dena","green",HM_PRESENT,.required=P_DERIVED|P_PROJECTION),
    C("The owner of the yacht was Mira.",HM_PROPERTY,"owner","the yacht","Mira",HM_PAST,.required=P_DERIVED|P_PROJECTION),
    C("Mira is the owner of the yacht.",HM_PREDICATE,"own","Mira","the yacht",HM_PRESENT,.required=P_DERIVED|P_PROJECTION),
    C("Mira is not the owner of the yacht.",HM_PROPERTY,"owner","the yacht","Mira",HM_PRESENT,.negative=true,.required=P_DERIVED|P_PROJECTION),
    C("Nela owns the bike.",HM_PROPERTY,"owner","the bike","Nela",HM_PRESENT,.required=P_DERIVED|P_PROJECTION),
    C("If the lamp is on, Mira's name is Poppy.",HM_PROPERTY,"名前","Mira","Poppy",HM_PRESENT,.scope=HM_CONDITION,.required=P_DERIVED|P_PROJECTION),
    C("Mira's name might be Poppy.",HM_PROPERTY,"名前","Mira","Poppy",HM_PRESENT,.scope=HM_MODAL,.modal="might",.required=P_DERIVED|P_PROJECTION),
    C("Mira's name was not Poppy.",HM_PROPERTY,"名前","Mira","Poppy",HM_PAST,.negative=true,.required=P_DERIVED|P_PROJECTION),
    C("Mara, the director of the film, opened the gate.",HM_PROPERTY,"director","the film","Mara",HM_PAST,.required=P_DERIVED|P_PROJECTION),
    C("Mira's name will be Poppy.",HM_PROPERTY,"名前","Mira","Poppy",HM_FUTURE,.required=P_DERIVED|P_PROJECTION),
};
static const QCheck requests[]={
    {.f=C("What is Mira's favorite color?",HM_PROPERTY,"好きな色","Mira",NULL,HM_PRESENT,.required=P_PROJECTION),.ask=HM_OBJECT},
    {.f=C("What was the color of the lantern?",HM_PROPERTY,"color","the lantern",NULL,HM_PAST,.required=P_PROJECTION),.ask=HM_OBJECT},
    {.f=C("Is the roof of the shed red?",HM_PROPERTY,"roof","the shed","red",HM_PRESENT,.required=P_PROJECTION),.ask=-1,.polar=true},
    {.f=C("Was Mira's name not Poppy?",HM_PROPERTY,"名前","Mira","Poppy",HM_PAST,.required=P_PROJECTION,.negative=true),.ask=-1,.polar=true},
    {.f=C("Whose favorite color was amber?",HM_PROPERTY,"好きな色",NULL,"amber",HM_PAST,.required=P_PROJECTION),.ask=HM_SUBJECT,.surface_only=true},
    {.f=C("Whose name is not Poppy?",HM_PROPERTY,"名前",NULL,"Poppy",HM_PRESENT,.required=P_PROJECTION,.negative=true),.ask=HM_SUBJECT,.surface_only=true},
    {.f=C("Who owns the yacht?",HM_PROPERTY,"owner","the yacht",NULL,HM_PRESENT,.required=P_PROJECTION),.ask=HM_OBJECT,.person=true},
    {.f=C("What's the color of the shed?",HM_PROPERTY,"color","the shed",NULL,HM_PRESENT,.required=P_PROJECTION),.ask=HM_OBJECT,.surface_only=true},
    {.f=C("What is Dena’s hat?",HM_PROPERTY,"hat","Dena",NULL,HM_PRESENT,.required=P_PROJECTION),.ask=HM_OBJECT},
    {.f=C("Who is the owner of the yacht?",HM_PROPERTY,"owner","the yacht",NULL,HM_PRESENT,.required=P_PROJECTION),.ask=HM_OBJECT,.person=true}
};
#undef C
static bool no_surface_request(const Knowledge*k,const char*s){
    HmRequests r={0};bool ok=hm_nominal_surface_request(k,s,&r)&&!r.n;
    hm_requests_free(&r);return ok;
}
static bool proof_guard(const Knowledge*k){
    ReadObservation o={.kind=RD_PROPERTY,.subject="Mira",.relation="name",.value="Poppy",.source="Mira's name is Poppy.",.tense=EV_NONPAST};
    ReadIndex i={.items=&o,.count=1};HmGraph g={.body="Mira's name is Lily."};
    bool ok=hm_observe_index(k,&i,&g)&&!g.n;hm_graph_free(&g);return ok;
}
static bool time_guard(const Knowledge*k){
    const char*body="Mira's name was Lily on Friday.";
    HmFrame f={.predicate="be",.relation=HM_PREDICATE,.source=(char*)body,.tense=HM_PAST,.role={[HM_SUBJECT]="Mira's name",[HM_OBJECT]="Lily",[HM_TIME]="on Friday"},.parent={SIZE_MAX,SIZE_MAX}};
    HmGraph g={.body=body};bool ok=hm_graph_add(&g,&f)&&hm_expand_nominals(k,&g);
    bool found=false;
    for(size_t j=0;j<g.n;j++)if(g.v[j].relation==HM_PROPERTY&&eq(g.v[j].role[HM_TIME],"on Friday"))found=true;
    ok=ok&&found&&valid_graph(&g);hm_graph_free(&g);return ok;
}
static bool split_guard(void){
    char*a=NULL,*b=NULL;bool ok=hm_nominal_split("The shed's roof",&a,&b)&&eq(a,"The shed")&&eq(b,"roof");
    free(a);free(b);a=b=NULL;
    ok=ok&&!hm_nominal_split("The name of Nela's dog",&a,&b);free(a);free(b);return ok;
}
int main(void){
    Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 1;
    size_t n=0,pass=0;
#define CHECK(X,NAME) do{bool good=(X);n++;if(good)pass++;else printf("FAIL %zu %s\n",n,(NAME));}while(0)
    for(size_t j=0;j<sizeof index_cases/sizeof*index_cases;j++)CHECK(test_document(&k,index_cases+j,false),index_cases[j].text);
    for(size_t j=0;j<sizeof derived_cases/sizeof*derived_cases;j++)CHECK(test_document(&k,derived_cases+j,true),derived_cases[j].text);
    for(size_t j=0;j<sizeof requests/sizeof*requests;j++)CHECK(test_request(&k,requests+j),requests[j].f.text);
    CHECK(no_relation(&k,"Nela had repaired a chair.",HM_PREDICATE,"have"),"perfect is not possession");
    CHECK(no_relation(&k,"Nela has a book.",HM_PREDICATE,"own"),"HAVE does not imply OWN");
    CHECK(no_relation(&k,"Mira is not the owner of the yacht.",HM_PREDICATE,"own"),"negative definite ownership not sole co-ownership");
    CHECK(no_relation(&k,"The name of Nela's dog is Moss.",HM_PROPERTY,NULL),"nested ambiguous relation");
    CHECK(no_relation(&k,"Mira's friend is Nora's sister.",HM_PROPERTY,NULL),"two incomplete nominal referents");
    CHECK(no_relation(&k,"A child's name is Fred.",HM_PROPERTY,NULL),"indefinite owner stays unbound");
    CHECK(no_relation(&k,"Mira's boat is in the garage.",HM_PROPERTY,NULL),"locative is not arbitrary property value");
    CHECK(no_surface_request(&k,"Whose name is Poppy if the lamp is on?"),"conditional request not assertion");
    CHECK(no_surface_request(&k,"Whose name is Poppy or Lily?"),"alternatives not one property value");
    CHECK(proof_guard(&k),"foreign source proof");
    CHECK(time_guard(&k),"temporal adjunct kept");
    CHECK(split_guard(),"possessor determiner and nested boundary");
#undef CHECK
    printf("HDS nominal %zu/%zu\n",pass,n);kb_close(&k);return pass==n?0:1;
}
