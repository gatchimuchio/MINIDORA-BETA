/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_context_private.h"
#include <assert.h>

static size_t checks,passed;
#define CHECK(X) do{checks++;if(X)passed++;else fprintf(stderr,"FAIL context structural line %d: %s\n",__LINE__,#X);}while(0)
static HmFrame frame(char *pred,char *subject,char *obj,char *source){
    HmFrame f={0};f.predicate=pred;f.role[HM_SUBJECT]=subject;f.role[HM_OBJECT]=obj;
    f.source=source;f.tense=HM_PAST;f.relation=HM_PREDICATE;return f;
}
static HmRequest request(char *pred,char *subject,char *obj,int ask,char *text){
    HmRequest q={0};q.frame=frame(pred,subject,obj,text);q.ask=ask;q.polar=ask==-1;q.open=ask==-2;
    return q;
}
static void add(HmRequests *r,HmRequest q){assert(hm_request_add(r,&q));}
static const HmRequest *last(const HmRequests *r){return r->n?r->v+r->n-1:NULL;}
static bool role(const HmRequest *q,HmRole r,const char *v){
    return q&&(v?hmc_same(q->frame.role[r],v):!q->frame.role[r]);
}
static bool predicate(const HmRequest *q,const char *v){return q&&hmc_same(q->frame.predicate,v);}
static void run(const Knowledge *k,const HmGraph *g,const HmRequests *p,HmcAccepted a,
                const char *text,HmRequests *out){
    CHECK(hmc_context_apply(k,g,p,&a,text,out));
}
static HmcAccepted adopted(const char *a,const char *p){return (HmcAccepted){a,p,true,false};}
static void archive_tests(const HmGraph *g,const char *p){
    ReadIndex i={0};i.recent_question=chat_dup(p);i.accepted.complete=true;
    CHECK(hmc_accepted(&i,g).accepted==false);
    i.recent_answer=chat_dup("a lamp"); /* a cursor alone cannot prove adoption */
    CHECK(!hmc_accepted(&i,g).accepted);
    CHECK(result_add_source_answer(&i.accepted,p,"a lamp","fixture","Galen bought a lamp on Monday."));
    CHECK(hmc_accepted(&i,g).accepted);
    CHECK(result_add_source_answer(&i.accepted,p,"a vase","fixture","Galen inspected a vase."));
    CHECK(hmc_accepted(&i,g).ambiguous&&!hmc_accepted(&i,g).accepted);
    reading_index_free(&i);
    i.accepted.complete=true;i.recent_question=chat_dup(p);
    CHECK(result_add_source_answer(&i.accepted,"What did Galen buy? (buy; actor: Galen)",
                                    "a lamp","fixture","Galen bought a lamp on Monday."));
    CHECK(hmc_accepted(&i,g).accepted);
    reading_index_free(&i);
    i.accepted.complete=true;i.recent_question=chat_dup(p);
    CHECK(result_add_source_answer(&i.accepted,p,"a lamp","fixture","Outside document."));
    CHECK(!hmc_accepted(&i,g).accepted&&hmc_accepted(&i,g).ambiguous);
    reading_index_free(&i);
}
static void core_tests(const Knowledge *k){
    const char *body="Galen was a man. Vera was a woman. Galen greeted Vera. Galen bought a lamp on Monday. Galen inspected a vase. Vera bought a vase on Tuesday. Galen's coat tore. Galen did not leave because the bridge collapsed. Galen repaired a chair in Hall A. Galen repaired a desk in Hall B.";
    HmGraph g={.body=body};
    HmFrame f=frame("be","Galen","a man","Galen was a man.");assert(hm_graph_add(&g,&f));
    f=frame("be","Vera","a woman","Vera was a woman.");assert(hm_graph_add(&g,&f));
    f=frame("greet","Galen","Vera","Galen greeted Vera.");assert(hm_graph_add(&g,&f));
    f=frame("buy","Galen","a lamp","Galen bought a lamp on Monday.");
    f.action="bought a lamp on Monday";f.role[HM_TIME]="Monday";assert(hm_graph_add(&g,&f));
    f=frame("inspect","Galen","a vase","Galen inspected a vase.");assert(hm_graph_add(&g,&f));
    f=frame("buy","Vera","a vase","Vera bought a vase on Tuesday.");f.role[HM_TIME]="Tuesday";assert(hm_graph_add(&g,&f));
    f=frame("tear","Galen's coat",NULL,"Galen's coat tore.");assert(hm_graph_add(&g,&f));
    f=frame("leave","Galen",NULL,"Galen did not leave because the bridge collapsed.");
    f.negative=true;f.role[HM_CAUSE]="the bridge collapsed";assert(hm_graph_add(&g,&f));
    f=frame("repair","Galen","a chair","Galen repaired a chair in Hall A.");
    f.role[HM_PLACE]="Hall A";assert(hm_graph_add(&g,&f));
    f=frame("repair","Galen","a desk","Galen repaired a desk in Hall B.");
    f.role[HM_PLACE]="Hall B";assert(hm_graph_add(&g,&f));

    const char *ptext="What did Galen buy?";
    archive_tests(&g,ptext);
    HmRequests p={0},r={0};HmRequest prev=request("buy","Galen",NULL,HM_OBJECT,(char*)ptext);
    HmRequest cur=request("inspect","he",NULL,HM_OBJECT,"What did he inspect?");
    add(&p,prev);add(&r,cur);
    run(k,&g,&p,(HmcAccepted){0},cur.frame.source,&r);
    CHECK(r.n==2&&role(last(&r),HM_SUBJECT,"Galen")&&role(r.v,HM_SUBJECT,"he"));
    CHECK(last(&r)&&last(&r)->frame.tense==HM_PAST&&hm_source_valid(body,last(&r)->context_proof));
    CHECK(hmc_same(last(&r)->frame.source,cur.frame.source));
    hm_requests_free(&r);

    /* Source proof from accepted answer supplies only the requested role;
       its original actor remains another possible human referent. */
    add(&r,request("tear","his coat",NULL,HM_SUBJECT,"What happened to his coat?"));
    /* asked subject cannot be overwritten by previous context */
    run(k,&g,&p,(HmcAccepted){0},"What happened to his coat?",&r);CHECK(r.n==1);
    hm_requests_free(&r);
    add(&r,request("tear","his coat",NULL,HM_CAUSE,"Why did his coat tear?"));
    run(k,&g,&p,(HmcAccepted){0},"Why did his coat tear?",&r);
    CHECK(r.n==2&&role(last(&r),HM_SUBJECT,"Galen's coat"));
    hm_requests_free(&r);

    add(&r,request("inspect","Vera","it",-1,"Did Vera inspect it?"));
    HmcAccepted lamp=adopted("a lamp","Galen bought a lamp on Monday.");
    run(k,&g,&p,lamp,"Did Vera inspect it?",&r);
    CHECK(r.n==2&&role(last(&r),HM_SUBJECT,"Vera")&&role(last(&r),HM_OBJECT,"a lamp"));
    CHECK(last(&r)&&last(&r)->polar);
    hm_requests_free(&r);
    add(&r,request("inspect","Vera","it",-1,"Did Vera inspect it?"));
    run(k,&g,&p,(HmcAccepted){0},"Did Vera inspect it?",&r);CHECK(r.n==1);
    hm_requests_free(&r);

    run(k,&g,&p,lamp,"When?",&r);
    CHECK(r.n==1&&last(&r)->ask==HM_TIME&&predicate(last(&r),"buy")&&
          role(last(&r),HM_SUBJECT,"Galen")&&role(last(&r),HM_OBJECT,"a lamp")&&
          role(last(&r),HM_TIME,NULL));
    CHECK(last(&r)&&last(&r)->frame.tense==HM_PAST&&hm_source_valid(body,last(&r)->context_proof));
    hm_requests_free(&r);
    run(k,&g,&p,(HmcAccepted){0},"When?",&r);
    CHECK(r.n==1&&role(last(&r),HM_OBJECT,NULL)); /* unanswered old object stays unknown */
    hm_requests_free(&r);
    run(k,&g,&p,(HmcAccepted){.answer="a lamp",.proof="Outside.",.ambiguous=true},"When?",&r);
    CHECK(!r.n);hm_requests_free(&r);

    add(&r,request("happen","that",NULL,HM_TIME,"When did that happen?"));
    run(k,&g,&p,lamp,"When did that happen?",&r);
    CHECK(r.n==2&&predicate(last(&r),"buy")&&role(last(&r),HM_SUBJECT,"Galen")&&role(last(&r),HM_OBJECT,"a lamp"));
    hm_requests_free(&r);
    cur=request("happen","that",NULL,HM_TIME,"When will that happen?");cur.frame.tense=HM_FUTURE;add(&r,cur);
    run(k,&g,&p,lamp,"When will that happen?",&r);CHECK(r.n==1);
    hm_requests_free(&r);

    run(k,&g,&p,lamp,"What about Vera?",&r);
    CHECK(r.n==1&&role(last(&r),HM_SUBJECT,"Vera")&&role(last(&r),HM_OBJECT,NULL)&&last(&r)->ask==HM_OBJECT);
    hm_requests_free(&r);hm_requests_free(&p);

    prev=request("greet","Galen","Vera",-1,"Did Galen greet Vera?");add(&p,prev);
    add(&r,request("inspect","she",NULL,HM_OBJECT,"What did she inspect?"));
    run(k,&g,&p,(HmcAccepted){0},"What did she inspect?",&r);
    CHECK(r.n==2&&role(last(&r),HM_SUBJECT,"Vera"));
    CHECK(last(&r)&&strstr(last(&r)->context_proof,"Vera was a woman.")&&
          strstr(last(&r)->context_proof,"Galen was a man."));
    hm_requests_free(&r);
    add(&r,request("inspect","they",NULL,HM_OBJECT,"What did they inspect?"));
    run(k,&g,&p,(HmcAccepted){0},"What did they inspect?",&r);CHECK(r.n==1);
    hm_requests_free(&r);
    run(k,&g,&p,(HmcAccepted){0},"What about Neri?",&r);CHECK(!r.n);
    hm_requests_free(&r);hm_requests_free(&p);

    prev=request("leave","Galen",NULL,-1,"Did Galen leave?");add(&p,prev);
    run(k,&g,&p,adopted("No","Galen did not leave because the bridge collapsed."),"Why not?",&r);
    CHECK(r.n==1&&last(&r)->ask==HM_CAUSE&&last(&r)->frame.negative&&predicate(last(&r),"leave"));
    hm_requests_free(&r);
    run(k,&g,&p,(HmcAccepted){0},"Why not?",&r);CHECK(!r.n);
    hm_requests_free(&r);hm_requests_free(&p);

    prev=request("do","Galen",NULL,-2,"What did Galen do?");add(&p,prev);
    run(k,&g,&p,adopted("bought a lamp","Galen bought a lamp on Monday."),"When?",&r);
    CHECK(r.n==1&&predicate(last(&r),"buy")&&role(last(&r),HM_OBJECT,"a lamp")&&role(last(&r),HM_TIME,NULL));
    hm_requests_free(&r);
    run(k,&g,&p,(HmcAccepted){0},"When?",&r);CHECK(!r.n);
    hm_requests_free(&r);hm_requests_free(&p);

    prev=request("repair","Galen",NULL,HM_OBJECT,"What did Galen repair?");add(&p,prev);
    run(k,&g,&p,(HmcAccepted){0},"Where?",&r);CHECK(!r.n); /* two eligible operations */
    hm_requests_free(&r);
    run(k,&g,&p,adopted("a desk","Galen repaired a desk in Hall B."),"Where?",&r);
    CHECK(r.n==1&&role(last(&r),HM_OBJECT,"a desk")&&role(last(&r),HM_PLACE,NULL));
    hm_requests_free(&r);hm_requests_free(&p);

    prev=request("buy","Unknown visitor",NULL,HM_OBJECT,"What did Unknown visitor buy?");add(&p,prev);
    cur=request("inspect","he",NULL,HM_OBJECT,"What did he inspect?");add(&r,cur);
    run(k,&g,&p,(HmcAccepted){0},cur.frame.source,&r);CHECK(r.n==1);
    hm_requests_free(&r);hm_requests_free(&p);
    hm_graph_free(&g);
}
static void ambiguity_tests(const Knowledge *k){
    const char *body="A boy greeted a girl. A boy repaired a lamp. The boy crossed a road. If a pilot left, Mira smiled.";
    HmGraph g={.body=body};HmFrame f=frame("greet","a boy","a girl","A boy greeted a girl.");assert(hm_graph_add(&g,&f));
    f=frame("repair","a boy","a lamp","A boy repaired a lamp.");assert(hm_graph_add(&g,&f));
    f=frame("cross","the boy","a road","The boy crossed a road.");assert(hm_graph_add(&g,&f));
    f=frame("leave","a pilot",NULL,"If a pilot left, Mira smiled.");f.scope=HM_CONDITION;assert(hm_graph_add(&g,&f));
    CHECK(!hmc_role_proof(&g,"the boy",HM_SUBJECT));
    CHECK(!hmc_role_proof(&g,"a pilot",HM_SUBJECT));
    HmRequests p={0},r={0};add(&p,request("cross","the boy",NULL,HM_OBJECT,"What did the boy cross?"));
    add(&r,request("repair","he",NULL,HM_OBJECT,"What did he repair?"));
    run(k,&g,&p,(HmcAccepted){0},"What did he repair?",&r);CHECK(r.n==1);
    hm_requests_free(&r);hm_requests_free(&p);hm_graph_free(&g);
}
static void parsed_tests(const Knowledge *k){
    const char *body="Galen bought a lamp on Monday. Galen inspected a vase.";
    DocGraph *doc=NULL;CHECK(doc_graph_build(k,body,&doc));
    HmGraph g={.body=body};CHECK(hm_observe_docgraph(doc,&g));CHECK(g.n>0);
    ReadIndex i={0};i.recent_question=chat_dup("What did Galen buy?");i.accepted.complete=true;
    CHECK(result_add_source_answer(&i.accepted,i.recent_question,"a lamp","fixture","Galen bought a lamp on Monday."));
    HmRequests r={0};CHECK(hm_request_docgraph(k,doc,"When?",&r));
    CHECK(hm_context_requests(k,&i,&g,doc,"When?",&r));
    bool found=false;for(size_t j=0;j<r.n;j++)
        if(r.v[j].ask==HM_TIME&&predicate(r.v+j,"buy")&&role(r.v+j,HM_SUBJECT,"Galen")&&
           role(r.v+j,HM_OBJECT,"a lamp")&&hm_source_valid(body,r.v[j].context_proof))found=true;
    CHECK(found);hm_requests_free(&r);
    CHECK(hm_request_docgraph(k,doc,"What did he inspect?",&r));
    CHECK(hm_context_requests(k,&i,&g,doc,"What did he inspect?",&r));found=false;
    for(size_t j=0;j<r.n;j++)
        if(r.v[j].ask==HM_OBJECT&&predicate(r.v+j,"inspect")&&role(r.v+j,HM_SUBJECT,"Galen")&&
           hm_source_valid(body,r.v[j].context_proof))found=true;
    CHECK(found);hm_requests_free(&r);
    reading_index_free(&i);hm_graph_free(&g);doc_graph_free(doc);
}
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    core_tests(&k);ambiguity_tests(&k);parsed_tests(&k);kb_close(&k);
    printf("HDS context structural %zu/%zu\n",passed,checks);return passed==checks?0:1;
}
