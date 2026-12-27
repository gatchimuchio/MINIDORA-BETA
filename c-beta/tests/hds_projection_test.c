/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <assert.h>
static unsigned cases,pass;
static void check(bool ok,const char*label){cases++;pass+=ok;if(!ok)fprintf(stderr,"FAIL HDS projection: %s\n",label);}
static HmFrame atom(char*p,char*a,char*b,char*s){
    HmFrame f={0};f.predicate=p;f.role[HM_SUBJECT]=a;f.role[HM_OBJECT]=b;f.source=s;
    f.tense=HM_PAST;f.relation=HM_PREDICATE;return f;
}
static void add(HmGraph*g,HmFrame f){assert(hm_graph_add(g,&f));}
static HmRequest ask(char*p,char*a,char*b,int role){
    HmRequest q={0};q.frame=atom(p,a,b,"request");q.ask=role;q.polar=role==-1;q.open=role==-2;return q;
}
static void query(const Knowledge*k,const HmGraph*g,HmRequest q,const char*want,bool conflict,const char*label){
    HmRequests r={0};Evidence e={0};bool p=false,c=false;
    assert(hm_request_add(&r,&q));bool ok=hm_project_requests(k,g,&r,&e,&p,&c);
    bool got=want?false:!e.n;
    for(size_t j=0;j<e.n;j++)if(want&&chat_equal(e.e[j].value,want))got=true;
    check(ok&&got&&c==conflict&&(!want||p==q.polar),label);
    for(size_t j=0;j<e.n;j++)check(hm_source_valid(g->body,e.e[j].document),"candidate source proof");
    evidence_free(&e);hm_requests_free(&r);
}
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    HmGraph g={.body="Mira bought a lamp on Monday in Paris. Rowan bought a desk on Tuesday. Mira repaired a chair. Mira did not repair a bicycle on Friday. Mira may sell her lamp. If Mira sells the desk, she will leave. Nora packed three boxes. Nora's route was 12 miles. The supervisor inspected a valve. Iona was a supervisor."};
    HmFrame f=atom("buy","Mira","a lamp","Mira bought a lamp on Monday in Paris.");
    f.role[HM_TIME]="on Monday";f.role[HM_PLACE]="in Paris";f.action="bought a lamp on Monday in Paris";add(&g,f);
    f=atom("buy","Rowan","a desk","Rowan bought a desk on Tuesday.");f.role[HM_TIME]="on Tuesday";add(&g,f);
    f=atom("repair","Mira","a chair","Mira repaired a chair.");add(&g,f);
    f=atom("repair","Mira","a bicycle","Mira did not repair a bicycle on Friday.");f.negative=true;f.role[HM_TIME]="on Friday";add(&g,f);
    f=atom("sell","Mira","her lamp","Mira may sell her lamp.");f.scope=HM_MODAL;f.modal="may";add(&g,f);
    f=atom("sell","Mira","the desk","If Mira sells the desk, she will leave.");f.scope=HM_CONDITION;add(&g,f);
    f=atom("pack","Nora","three boxes","Nora packed three boxes.");add(&g,f);
    f=atom("be","Nora's route","12 miles","Nora's route was 12 miles.");add(&g,f);
    f=atom("inspect","The supervisor","a valve","The supervisor inspected a valve.");add(&g,f);
    f=atom("be","Iona","a supervisor","Iona was a supervisor.");f.relation=HM_CLASS;add(&g,f);
    HmRequest q=ask("buy","Mira",NULL,HM_OBJECT);
    query(&k,&g,q,"a lamp",false,"object");
    q=ask("buy",NULL,"a desk",HM_SUBJECT);q.person=true;query(&k,&g,q,"Rowan",false,"person");
    q=ask("buy","Mira","a lamp",HM_TIME);query(&k,&g,q,"on Monday",false,"time");
    q.ask=HM_PLACE;query(&k,&g,q,"in Paris",false,"place");
    q.ask=HM_PURPOSE;query(&k,&g,q,NULL,false,"missing purpose");
    q=ask("buy","Rowan","a lamp",-1);query(&k,&g,q,NULL,false,"no cross-event role match");
    q=ask("buy","Mira","a lamp",-1);query(&k,&g,q,"一致",false,"positive proof");
    q.frame.role[HM_TIME]="on Tuesday";query(&k,&g,q,NULL,false,"wrong time");
    q=ask("buy","Mira",NULL,HM_OBJECT);q.frame.role[HM_PLACE]="in Rome";query(&k,&g,q,NULL,false,"wrong place");
    q=ask("repair","Mira","a bicycle",-1);q.frame.role[HM_TIME]="on Friday";query(&k,&g,q,"反証",false,"bounded explicit negation");
    q.frame.negative=true;query(&k,&g,q,"一致",false,"negative question");
    q.frame.role[HM_TIME]=NULL;query(&k,&g,q,NULL,false,"limited negation not global");
    q=ask("repair","Mira",NULL,-1);query(&k,&g,q,"一致",false,"limited negative cannot refute existing witness");
    q=ask("sell","Mira","the desk",-1);query(&k,&g,q,NULL,false,"conditional not actual");
    q=ask("sell","Mira",NULL,HM_OBJECT);query(&k,&g,q,NULL,false,"modal not actual");
    q=ask("pack","Nora",NULL,HM_OBJECT);q.class_name="box";q.count=true;query(&k,&g,q,"3",false,"explicit named quantity");
    q.class_name="lamp";query(&k,&g,q,NULL,false,"wrong count unit");
    q=ask("be","Nora's route",NULL,HM_OBJECT);q.measure=HM_MEASURE_DISTANCE;query(&k,&g,q,"12 miles",false,"explicit dimension");
    q.measure=HM_MEASURE_AGE;query(&k,&g,q,NULL,false,"wrong dimension");
    q=ask("inspect","Iona",NULL,HM_OBJECT);query(&k,&g,q,NULL,false,"class membership not identity");
    q=ask("do","Mira",NULL,-2);q.frame.role[HM_TIME]="on Monday";query(&k,&g,q,"bought a lamp on Monday in Paris",false,"complete action");
    q=ask("buy",NULL,NULL,HM_OBJECT);query(&k,&g,q,"a lamp",true,"no first-match selection");
    q=ask("buy","Mira",NULL,HM_OBJECT);q.context_proof="Rowan bought a desk on Tuesday.";query(&k,&g,q,"a lamp",false,"context proof retained");
    q.context_proof="Not in source.";query(&k,&g,q,NULL,false,"foreign proof rejected");
    hm_graph_free(&g);kb_close(&k);
    printf("HDS meaning projection %u/%u\n",pass,cases);return pass==cases?0:1;
}
