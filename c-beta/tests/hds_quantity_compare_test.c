/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <assert.h>
static size_t checks,passed;
#define CHECK(X) do{checks++;if(X)passed++;else fprintf(stderr,"FAIL quantity/compare line %d: %s\n",__LINE__,#X);}while(0)

typedef bool (*Typed)(const Knowledge*,const HmGraph*,const HmRequest*,Evidence*,bool*);
typedef bool (*Surface)(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
static HmFrame frame(char *pred,char *actor,char *obj,char *proof){
    HmFrame f={0};f.predicate=pred;f.role[HM_SUBJECT]=actor;f.role[HM_OBJECT]=obj;
    f.source=proof;f.tense=HM_PAST;f.relation=HM_PREDICATE;return f;
}
static HmRequest req(char *pred,char *actor,char *obj,int ask){
    HmRequest q={0};q.frame=frame(pred,actor,obj,"synthetic request");q.ask=ask;q.polar=ask==-1;return q;
}
static HmRequest count(char *verb,char *actor,char *noun,int ask){
    HmRequest q=req(verb,actor,NULL,ask);q.count=true;q.class_name=noun;return q;
}
static void add(HmGraph *g,HmFrame f){assert(hm_graph_add(g,&f));}
static void expect(const HmGraph *g,Evidence *e,bool got_p,const char *value,bool p,const char *must){
    bool ok=value?e->n==1&&hm_same(e->e[0].value,value)&&got_p==p&&
            hm_source_valid(g->body,e->e[0].document)&&(!must||strstr(e->e[0].document,must)):!e->n;
    checks++;if(ok)passed++;else fprintf(stderr,"FAIL expected %s got %s (polar %d)\n",
         value?value:"<none>",e->n?e->e[0].value:"<none>",got_p);
    evidence_free(e);
}
static void typed(const Knowledge *k,const HmGraph *g,Typed op,HmRequest q,const char *value,bool polar,const char *proof){
    Evidence e={0};bool p=false;CHECK(op(k,g,&q,&e,&p));expect(g,&e,p,value,polar,proof);
}
static void surface(const Knowledge *k,const HmGraph *g,Surface op,const char *q,const char *value,bool polar,const char *proof){
    Evidence e={0};bool p=false;CHECK(op(k,g,q,&e,&p));expect(g,&e,p,value,polar,proof);
}
static void quantity(const Knowledge *k){
    const char *body="Mara had three lamps and four chairs. Vera had five lamps. Neri had at least three lamps. Neri had at most three lamps. Neri had at least four lamps. Mara did not have three lamps. Mara had at least four lamps. There were six birds in the barn. Three birds flew. Mara bought two lamps in Paris. If someone arrived, Iona had eight lamps. Galen had at least two stamps. Galen had at most five stamps. Unknown had seven hats. Mara was in town.";
    HmGraph g={.body=body};
    add(&g,frame("have","Mara","three lamps and four chairs","Mara had three lamps and four chairs."));
    add(&g,frame("have","Vera","five lamps","Vera had five lamps."));
    HmFrame f=frame("have","Neri",NULL,"Neri had at least three lamps.");f.role[HM_PLACE]="at least three lamps";add(&g,f);
    f=frame("have","Neri",NULL,"Neri had at most three lamps.");f.role[HM_PLACE]="at most three lamps";add(&g,f);
    f=frame("be","There","six birds","There were six birds in the barn.");f.role[HM_PLACE]="in the barn";add(&g,f);
    add(&g,frame("fly","Three birds",NULL,"Three birds flew."));
    f=frame("buy","Mara","two lamps","Mara bought two lamps in Paris.");f.role[HM_PLACE]="in Paris";add(&g,f);
    f=frame("have","Iona","eight lamps","If someone arrived, Iona had eight lamps.");f.scope=HM_CONDITION;add(&g,f);
    add(&g,frame("have","Galen","at least two stamps","Galen had at least two stamps."));
    add(&g,frame("have","Galen","at most five stamps","Galen had at most five stamps."));
    HmRequest q=count("have","Mara","lamps",HM_OBJECT);
    CHECK(hm_quantity_applicable(&q));
    typed(k,&g,hm_quantity_project,q,"3",false,"Mara had three");
    typed(k,&g,hm_quantity_project,count("have","Mara","chairs",HM_OBJECT),"4",false,NULL);
    typed(k,&g,hm_quantity_project,count("have","Neri","lamps",HM_OBJECT),"3",false,"Neri had at least three");
    typed(k,&g,hm_quantity_project,count("have","Galen","stamps",HM_OBJECT),NULL,false,NULL);
    typed(k,&g,hm_quantity_project,req("have","Galen","at least two stamps",-1),"一致",true,NULL);
    typed(k,&g,hm_quantity_project,req("have","Galen","six stamps",-1),"反証",true,NULL);
    typed(k,&g,hm_quantity_project,req("have","Galen","four stamps",-1),NULL,false,NULL);
    q=req("have","Galen","six stamps",-1);q.frame.negative=true;
    typed(k,&g,hm_quantity_project,q,"一致",true,NULL);
    q=req("have","Neri",NULL,-1);q.frame.role[HM_PLACE]="at least two lamps";
    typed(k,&g,hm_quantity_project,q,"一致",true,NULL);
    typed(k,&g,hm_quantity_project,count("be","in the barn","birds",HM_OBJECT),"6",false,NULL);
    typed(k,&g,hm_quantity_project,count("fly",NULL,"birds",HM_SUBJECT),"3",false,NULL);
    q=count("buy","Mara","lamps",HM_OBJECT);q.frame.role[HM_PLACE]="in Paris";
    typed(k,&g,hm_quantity_project,q,"2",false,NULL);
    q.frame.role[HM_PLACE]="in Rome";typed(k,&g,hm_quantity_project,q,NULL,false,NULL);
    q.frame.role[HM_PLACE]=NULL;typed(k,&g,hm_quantity_project,q,NULL,false,NULL);
    q=count("have","Neri","lamps",HM_OBJECT);q.frame.role[HM_PLACE]="in Paris";
    typed(k,&g,hm_quantity_project,q,NULL,false,NULL); /* pseudo-count PLACE is not Paris */
    typed(k,&g,hm_quantity_project,count("have","Iona","lamps",HM_OBJECT),NULL,false,NULL);
    typed(k,&g,hm_quantity_project,count("have","Unknown","hats",HM_OBJECT),NULL,false,NULL);
    q=count("have","Mara","lamps",HM_OBJECT);q.frame.tense=HM_PRESENT;
    typed(k,&g,hm_quantity_project,q,NULL,false,NULL);
    q=count("have","Mara","lamps",HM_OBJECT);q.frame.negative=true;
    typed(k,&g,hm_quantity_project,q,NULL,false,NULL);
    q=count("have","Mara","lamps",HM_OBJECT);q.context_proof="Mara was in town.";
    typed(k,&g,hm_quantity_project,q,"3",false,"Mara was in town.");
    q.context_proof="fabricated dialogue proof";typed(k,&g,hm_quantity_project,q,NULL,false,NULL);
    surface(k,&g,hm_quantity_surface_project,"How many lamps did Mara and Vera have in total?","8",false,"Vera had five");
    surface(k,&g,hm_quantity_surface_project,"How many more lamps did Vera have than Mara?","2",false,NULL);
    surface(k,&g,hm_quantity_surface_project,"Who had more lamps, Mara or Vera?","Vera",false,"Mara had three");
    surface(k,&g,hm_quantity_surface_project,"How many birds were in the barn?","6",false,NULL);
    f=frame("have","Neri","at least four lamps","Neri had at least four lamps.");add(&g,f);
    typed(k,&g,hm_quantity_project,count("have","Neri","lamps",HM_OBJECT),NULL,false,NULL);
    f=frame("have","Mara","three lamps","Mara did not have three lamps.");f.negative=true;add(&g,f);
    typed(k,&g,hm_quantity_project,count("have","Mara","lamps",HM_OBJECT),NULL,false,NULL);
    surface(k,&g,hm_quantity_surface_project,"How many lamps did Mara and Vera have in total?",NULL,false,NULL);
    hm_graph_free(&g);
}
static void comparison(const Knowledge *k){
    const char *body="Mara was older than Vera. Vera was older than Neri. Cora was 40 years old. Lira was 31 years old. A rod is 120 cm long. A tile is 1 m long. Mara was not older than Galen. Galen was older than Mara. Neri was older than Mara. If they met, Iona was older than Neri. Cora was 41 years old. A rock weighs 2 kg. A bag weighs 500 g. Other was 9 years old.";
    HmGraph g={.body=body};
    add(&g,frame("be","Mara","older than Vera","Mara was older than Vera."));
    add(&g,frame("be","Vera","older than Neri","Vera was older than Neri."));
    add(&g,frame("be","Cora","40 years old","Cora was 40 years old."));
    add(&g,frame("be","Lira","31 years old","Lira was 31 years old."));
    HmFrame f=frame("be","A rod","120 cm long","A rod is 120 cm long.");f.tense=HM_PRESENT;add(&g,f);
    f=frame("be","A tile","1 m long","A tile is 1 m long.");f.tense=HM_PRESENT;add(&g,f);
    f=frame("be","Mara","older than Galen","Mara was not older than Galen.");f.negative=true;add(&g,f);
    f=frame("be","Iona","older than Neri","If they met, Iona was older than Neri.");f.scope=HM_CONDITION;add(&g,f);
    f=frame("weigh","A rock","2 kg","A rock weighs 2 kg.");f.tense=HM_PRESENT;add(&g,f);
    f=frame("weigh","A bag","500 g","A bag weighs 500 g.");f.tense=HM_PRESENT;add(&g,f);
    HmRequest q=req("be","Mara","older than Neri",-1);
    CHECK(hm_compare_applicable(&q));
    typed(k,&g,hm_compare_project,q,"一致",true,"Vera was older than Neri");
    typed(k,&g,hm_compare_project,req("be","Neri","older than Mara",-1),"反証",true,NULL);
    typed(k,&g,hm_compare_project,req("be","Mara","older than Galen",-1),"反証",true,NULL);
    typed(k,&g,hm_compare_project,req("be","Galen","older than Mara",-1),NULL,false,NULL);
    q=req("be","Mara","older than Neri",-1);q.frame.negative=true;
    typed(k,&g,hm_compare_project,q,"反証",true,NULL);
    typed(k,&g,hm_compare_project,req("be","Mara","taller than Vera",-1),NULL,false,NULL);
    typed(k,&g,hm_compare_project,req("be","Mara","older than Other",-1),NULL,false,NULL);
    typed(k,&g,hm_compare_project,req("be","Iona","older than Neri",-1),NULL,false,NULL);
    q=req("be","Mara","older than Neri",-1);q.frame.tense=HM_PRESENT;
    typed(k,&g,hm_compare_project,q,NULL,false,NULL);
    q=req("be","Cora","older than Lira",-1);
    typed(k,&g,hm_compare_project,q,"一致",true,"Lira was 31");
    surface(k,&g,hm_compare_surface_project,"Which person was older, Mara or Neri?","Mara",false,"Vera was older than Neri");
    surface(k,&g,hm_compare_surface_project,"How much older was Cora than Lira?","9 years",false,NULL);
    surface(k,&g,hm_compare_surface_project,"How much longer is the rod than the tile?","0.2 m",false,NULL);
    surface(k,&g,hm_compare_surface_project,"How much heavier is the rock than the bag?","1.5 kg",false,NULL);
    q=req("be","Cora","older than Lira",-1);q.context_proof="Other was 9 years old.";
    typed(k,&g,hm_compare_project,q,"一致",true,"Other was 9 years old.");
    q.context_proof="invented context";typed(k,&g,hm_compare_project,q,NULL,false,NULL);
    add(&g,frame("be","Cora","41 years old","Cora was 41 years old."));
    surface(k,&g,hm_compare_surface_project,"How much older was Cora than Lira?",NULL,false,NULL);
    add(&g,frame("be","Neri","older than Mara","Neri was older than Mara."));
    typed(k,&g,hm_compare_project,req("be","Mara","older than Neri",-1),NULL,false,NULL);
    hm_graph_free(&g);
}
static void parser(const Knowledge *k){
    const char *body="Mara had at least three lamps. Mara had at most three lamps. Vera had five lamps. Mara was older than Neri. Neri was older than Vera. Cora was 40 years old. Lira was 31 years old.";
    DocGraph *doc=NULL;CHECK(doc_graph_build(k,body,&doc));
    HmGraph g={.body=body};CHECK(hm_observe_docgraph(doc,&g));
    HmRequests r={0};Evidence e={0};bool p=false;
    CHECK(hm_request_docgraph(k,doc,"How many lamps did Mara have?",&r));
    for(size_t j=0;j<r.n;j++)CHECK(hm_quantity_project(k,&g,r.v+j,&e,&p));
    expect(&g,&e,p,"3",false,"Mara had at most three");hm_requests_free(&r);
    surface(k,&g,hm_quantity_surface_project,"How many lamps did Mara and Vera have in total?","8",false,NULL);
    CHECK(hm_request_docgraph(k,doc,"Was Mara older than Vera?",&r));
    p=false;for(size_t j=0;j<r.n;j++)CHECK(hm_compare_project(k,&g,r.v+j,&e,&p));
    expect(&g,&e,p,"一致",true,"Neri was older than Vera");hm_requests_free(&r);
    surface(k,&g,hm_compare_surface_project,"How much older was Cora than Lira?","9 years",false,NULL);
    hm_graph_free(&g);doc_graph_free(doc);
}
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    quantity(&k);comparison(&k);parser(&k);kb_close(&k);
    printf("HDS quantity and comparison structural %zu/%zu\n",passed,checks);
    return passed==checks?0:1;
}
