/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <assert.h>
static size_t count,passed;
#define CHECK(X) do{count++;if(X)passed++;else fprintf(stderr,"FAIL event structural line %d: %s\n",__LINE__,#X);}while(0)

static const HmFrame *find(const HmGraph *g,const char *p,HmRelation relation,const char *actor){
    for(size_t j=0;j<g->n;j++){
        const HmFrame *f=g->v+j;
        if(hm_same(f->predicate,p)&&f->relation==relation&&(!actor||hm_same(f->role[HM_SUBJECT],actor)))return f;
    }
    return NULL;
}
static bool slot(const HmFrame *f,HmRole r,const char *v){return f&&(v?hm_same(f->role[r],v):f->role[r]==NULL);}
static void store(const Knowledge *k,EventGraph *e,const char *s){
    EventFrame f={0};assert(event_parse(k,s,&f));assert(f.ask==-2);assert(event_store(e,&f));event_frame_free(&f);
}
static EventFrame parse(const Knowledge *k,const char *s){
    EventFrame f={0};assert(event_parse(k,s,&f));assert(f.ask==-2);return f;
}
static void english(const Knowledge *k){
    const char *body="Mara bought a lamp on Monday. Mara gave a box to Neri in Paris. Neri received a box from Mara. Mara walked at noon. Mara walked on a bridge. Mara did not walk to Paris. Mara read a book with a lamp.";
    EventGraph e={0};HmGraph g={.body=body};
    store(k,&e,"Mara bought a lamp on Monday.");
    store(k,&e,"Mara gave a box to Neri in Paris.");
    store(k,&e,"Neri received a box from Mara.");
    store(k,&e,"Mara walked at noon.");
    store(k,&e,"Mara walked on a bridge.");
    store(k,&e,"Mara did not walk to Paris.");
    store(k,&e,"Mara read a book with a lamp.");
    store(k,&e,"Mara bought a vase on Tuesday."); /* outside body */
    CHECK(hm_observe_events(k,&e,NULL,&g));
    const HmFrame *f=find(&g,"buy",HM_PREDICATE,"Mara");
    CHECK(f&&slot(f,HM_OBJECT,"a lamp")&&slot(f,HM_TIME,"on Monday")&&f->tense==HM_PAST);
    CHECK(f&&!f->japanese&&hm_source_valid(body,f->source));
    f=find(&g,"give",HM_PREDICATE,"Mara");
    CHECK(f&&slot(f,HM_RECIPIENT,"Neri")&&slot(f,HM_DESTINATION,NULL)&&slot(f,HM_PLACE,"in Paris"));
    f=find(&g,"receive",HM_PREDICATE,"Neri");
    CHECK(f&&slot(f,HM_ORIGIN,"from Mara")&&slot(f,HM_OBJECT,"a box"));
    f=find(&g,"walk",HM_PREDICATE,"Mara");
    CHECK(f&&slot(f,HM_TIME,"at noon")&&slot(f,HM_PLACE,NULL));
    bool negative=false,bridge=false,read=false,outside=false;
    for(size_t j=0;j<g.n;j++){
        f=g.v+j;CHECK(hm_source_valid(body,f->source));
        if(hm_same(f->predicate,"walk")&&f->negative&&slot(f,HM_DESTINATION,"to Paris")&&f->tense==HM_PAST)negative=true;
        if(strstr(f->source,"on a bridge"))bridge=true;
        if(hm_same(f->predicate,"read"))read=true;
        if(strstr(f->source,"vase"))outside=true;
    }
    CHECK(negative);CHECK(!bridge);CHECK(!read);CHECK(!outside);
    /* An invalid polarity, absent actor or unsupported modal cannot
       manufacture a different fact despite literal source proof. */
    size_t n=g.n;
    e.frames[0].negative=true;e.frames[1].modal=true;
    free(e.frames[2].role[EV_AGENT]);e.frames[2].role[EV_AGENT]=NULL;
    CHECK(hm_observe_events(k,&e,NULL,&g));CHECK(g.n==n);
    hm_graph_free(&g);event_graph_free(&e);
}
static void competition(const Knowledge *k){
    const char *body="Mara bought a lamp on Monday.";
    EventGraph e={0};store(k,&e,body);
    HmGraph g={.body=body};
    HmFrame f={0};f.predicate="buy";f.role[HM_SUBJECT]="Mara";f.role[HM_OBJECT]="a lamp";
    f.role[HM_TIME]="on Monday";f.source="Mara bought a lamp on Monday";f.tense=HM_PAST;
    f.relation=HM_PREDICATE;assert(hm_graph_add(&g,&f));
    CHECK(hm_observe_events(k,&e,NULL,&g));CHECK(g.n==1);
    hm_graph_free(&g);g.body=body;f.negative=true;assert(hm_graph_add(&g,&f));
    CHECK(hm_observe_events(k,&e,NULL,&g));CHECK(g.n==1&&g.v[0].negative);
    hm_graph_free(&g);event_graph_free(&e);
}
static void japanese(const Knowledge *k){
    const char *body="太郎は本を読んだ。太郎は花子に本を渡した。花子は太郎から本を受け取った。";
    EventGraph e={0};HmGraph g={.body=body};
    store(k,&e,"太郎は本を読んだ。");
    store(k,&e,"太郎は花子に本を渡した。");
    store(k,&e,"花子は太郎から本を受け取った。");
    CHECK(hm_observe_events(k,&e,NULL,&g));
    const HmFrame *f=find(&g,"読む",HM_PREDICATE,"太郎");
    CHECK(f&&f->japanese&&slot(f,HM_OBJECT,"本")&&f->tense==HM_PAST&&f->scope==HM_ASSERT);
    f=find(&g,"渡す",HM_PREDICATE,"太郎");
    CHECK(f&&slot(f,HM_DESTINATION,"花子")&&slot(f,HM_OBJECT,"本"));
    f=find(&g,"渡す",HM_TRANSFER,"太郎");
    CHECK(f&&slot(f,HM_RECIPIENT,"花子")&&f->derived&&f->parent[0]<g.n);
    for(size_t j=0;j<g.n;j++)CHECK(hm_source_valid(body,g.v[j].source));
    hm_graph_free(&g);event_graph_free(&e);
}
static void edge(const Knowledge *k,const char *source,const char *a,const char *b,
                JaEdgeKind kind,bool fa,bool ta,bool expected){
    EventFrame from=parse(k,a),to=parse(k,b);
    JaEdge e={.from=from,.to=to,.source=(char*)source,.kind=kind,.from_asserted=fa,.to_asserted=ta};
    ReadIndex i={.ja_edges=&e,.ja_count=1,.ja_capacity=1};HmGraph g={.body=source};
    CHECK(hm_observe_events(k,NULL,&i,&g));
    const HmFrame *f=find(&g,kind==JA_EDGE_CAUSE?"cause":"before",kind==JA_EDGE_CAUSE?HM_CAUSAL:HM_BEFORE,NULL);
    CHECK((f!=NULL)==expected);
    if(f){
        CHECK(f->derived&&f->japanese&&f->parent[0]<g.n&&f->parent[1]<g.n);
        CHECK(f->scope==(fa&&ta?HM_ASSERT:HM_CONDITION));
        CHECK(slot(f,HM_SUBJECT,a)&&slot(f,HM_OBJECT,b));
        CHECK(g.v[f->parent[0]].scope==(fa?HM_ASSERT:HM_CONDITION));
        CHECK(g.v[f->parent[1]].scope==(ta?HM_ASSERT:HM_CONDITION));
        CHECK(hm_source_valid(source,f->source));
    }else CHECK(g.n==0);
    event_frame_free(&from);event_frame_free(&to);hm_graph_free(&g);
}
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    english(&k);competition(&k);japanese(&k);
    edge(&k,"太郎は駅に行った後、花子は本を読んだ","太郎は駅に行った","花子は本を読んだ",JA_EDGE_BEFORE,true,true,true);
    edge(&k,"太郎は駅に行ったので、花子は本を読んだ","太郎は駅に行った","花子は本を読んだ",JA_EDGE_CAUSE,true,true,true);
    edge(&k,"太郎は駅に行く前に、花子は本を読んだ","花子は本を読んだ","太郎は駅に行く",JA_EDGE_BEFORE,true,false,true);
    edge(&k,"太郎は駅に行った後、花子は本を読んだ","太郎は駅に行った","花子は本を読んだ",JA_EDGE_CAUSE,true,true,false);
    edge(&k,"太郎は駅に行く前に、花子は本を読んだ","花子は本を読んだ","太郎は駅に行く",JA_EDGE_BEFORE,true,true,false);
    kb_close(&k);printf("HDS event structural %zu/%zu\n",passed,count);return passed==count?0:1;
}
