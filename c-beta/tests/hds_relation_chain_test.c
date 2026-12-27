/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
extern bool hm_relation_chain_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
typedef struct{const char*body,*q,*want,*proof1,*proof2;bool polar;} Test;
static const Test tests[]={
 {"Mira's brother is Niko. Niko's job is carpenter.","What is the job of the brother of Mira?","carpenter","Mira's brother is Niko","Niko's job is carpenter",false},
 {"Mira's brother is Niko. Niko's job is carpenter.","What is Mira's brother's job?","carpenter","Mira's brother is Niko","Niko's job is carpenter",false},
 {"Mira's brother is Niko. Niko's daughter is Ada. Ada's job is carpenter.","What is the job of the daughter of the brother of Mira?","carpenter","Mira's brother is Niko","Ada's job is carpenter",false},
 {"Mira's brother is Niko. Niko's daughter is Ada. Ada's job is carpenter.","What is Mira's brother's daughter's job?","carpenter","Mira's brother is Niko","Ada's job is carpenter",false},
 {"The owner of the bicycle is Mira. The occupation of Mira is accountant. The building is next to the station.","What is the occupation of the owner of the bicycle?","accountant","The owner of the bicycle is Mira","The occupation of Mira is accountant",false},
 {"The color of the car is green. The owner of the bicycle is Mira. The color of Mira is green.","What is the job of the owner of the bicycle?",NULL,NULL,NULL,false},
 {"Mira's brother is Niko. Mira's brother is Ada. Niko's job is carpenter. Ada's job is gardener.","What is Mira's brother's job?",NULL,NULL,NULL,false},
 {"Mira's brother is Niko. Niko's job is carpenter. Niko's job is gardener.","What is Mira's brother's job?",NULL,NULL,NULL,false},
 {"Mira's brother is Niko. Ada's job is carpenter.","What is Mira's brother's job?",NULL,NULL,NULL,false},
 {"Mira's brother was Niko. Niko's job is carpenter.","What is Mira's brother's job?",NULL,NULL,NULL,false},
 {"Mira's brother is Niko. Niko's job was carpenter.","What is Mira's brother's job?",NULL,NULL,NULL,false},
 {"Mira's brother is a carpenter. The carpenter's job is teacher.","What is Mira's brother's job?",NULL,NULL,NULL,false},
 {"Ada is an engineer. Ada repaired the pump. Ada works in Berlin.","Where does the engineer who repaired the pump work?","in Berlin","Ada repaired the pump","Ada works in Berlin",false},
 {"Ada is an engineer. Ada repaired the pump. Ada works in Berlin. The town has two libraries.","Where does the engineer who repaired the pump work?","in Berlin","Ada repaired the pump","Ada works in Berlin",false},
 {"Ada is a painter. Ada repaired the pump. Ada works in Berlin.","Where does the engineer who repaired the pump work?",NULL,NULL,NULL,false},
 {"Ada is an engineer. Ada repaired the pump. Niko works in Berlin.","Where does the engineer who repaired the pump work?",NULL,NULL,NULL,false},
 {"Ada is an engineer. Ada repaired the pump. Ada worked in Berlin.","Where does the engineer who repaired the pump work?",NULL,NULL,NULL,false},
 {"Ada is an engineer. Niko is an engineer. Ada repaired the pump. Niko repaired the pump. Ada works in Berlin. Niko works in Rome.","Where does the engineer who repaired the pump work?",NULL,NULL,NULL,false},
 {"Ada is an engineer. Ada did not repair the pump. Ada works in Berlin.","Where does the engineer who repaired the pump work?",NULL,NULL,NULL,false},
 {"Ada is an engineer. Ada repaired the pump. Ada works in Berlin.","Where does the engineer who repaired the gate work?",NULL,NULL,NULL,false},
 {"Ada is an engineer. Ada repaired the pump. Ada works in Berlin.","Does the engineer who repaired the pump work in Berlin?","一致","Ada repaired the pump","Ada works in Berlin",true},
 {"Ada is an engineer. Ada repaired the pump. Ada does not work in Berlin.","Does the engineer who repaired the pump work in Berlin?","反証","Ada repaired the pump","Ada does not work in Berlin",true},
 {"Ada is an engineer. Ada repaired the pump. Ada works in Berlin.","Does the engineer who repaired the pump work in Rome?",NULL,NULL,NULL,false},
 {"The blue bicycle is a vehicle. Ada bought the blue bicycle. The blue bicycle was in the shed.","Where was the vehicle that Ada bought located?","in the shed","Ada bought the blue bicycle","The blue bicycle was in the shed",false},
};
static bool verify(const Knowledge*k,const Test*t){
    DocGraph*d=NULL;HmGraph g={.body=t->body};Evidence e={0};bool p=false;
    bool ok=doc_graph_build(k,t->body,&d)&&hm_observe_docgraph(d,&g)&&hm_expand_nominals(k,&g)&&hm_expand_relations(k,&g)&&hm_relation_chain_project(k,&g,t->q,&e,&p);
    bool pass=ok&&(!t->want?!e.n:e.n==1&&hm_same(t->want,e.e[0].value)&&p==t->polar&&hm_source_valid(t->body,e.e[0].document)&&strstr(e.e[0].document,t->proof1)&&strstr(e.e[0].document,t->proof2));
    if(!pass)fprintf(stderr,"FAIL %s / %s => %s expected %s [proof %s]\n",t->body,t->q,e.n?e.e[0].value:"<unresolved>",t->want?t->want:"<unresolved>",e.n?e.e[0].document:"");
    evidence_free(&e);hm_graph_free(&g);doc_graph_free(d);return pass;
}
/* Public entry: these former wrong or unresolved responses now have
 * independently established values and retained original proof. */
static const Test public_cases[]={
 {"Mira's brother is Niko. Niko's job is carpenter.","What is Mira's brother's job?","carpenter","Mira's brother is Niko","Niko's job is carpenter",false},
 {"Mira's brother is Niko. Niko's daughter is Ada. Ada's job is carpenter.","What is the job of the daughter of the brother of Mira?","carpenter","Mira's brother is Niko","Ada's job is carpenter",false},
 {"Ada is an engineer. Ada repaired the pump. Ada works in Berlin.","Where does the engineer who repaired the pump work?","in Berlin","Ada repaired the pump","Ada works in Berlin",false},
 {"Ada is an engineer. Ada repaired the pump. Ada works in Berlin.","Does the engineer who repaired the pump work in Berlin?","Yes","Ada repaired the pump","Ada works in Berlin",true},
 {"The blue bicycle is a vehicle. Ada bought the blue bicycle. The blue bicycle was in the shed.","Where was the vehicle that Ada bought located?","in the shed","Ada bought the blue bicycle","The blue bicycle was in the shed",false},
 {"Mira has checked the seals and packed the tools.","What has Mira packed?","the tools","Mira has checked the seals and packed the tools",NULL,false},
 {"Mira was washing the floor and cleaning the windows.","What was Mira cleaning?","the windows","Mira was washing the floor and cleaning the windows",NULL,false},
 {"The girl carrying the basket stood outside.","What was the girl carrying?","the basket","The girl carrying the basket stood outside",NULL,false}
};
static bool ordinary(const Test*t){
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};MdChat*c=md_chat_open(&cfg);if(!c)return false;
    ChatBuf b={0};MdChatReply r={0};bool ok=cb_fmt(&b,"Passage: %s\nQuestion: %s",t->body,t->q)&&md_chat_turn(c,b.s,&r)&&r.resolved&&r.text&&hm_same(r.text,t->want)&&r.decision_actions&&!r.web_searches;
    bool proof=false;for(size_t j=0;ok&&j<c->reading_index.accepted.n;j++){
        const ResultItem*x=c->reading_index.accepted.items+j;
        if(x->kind==RESULT_SOURCE_ANSWER&&x->value&&hm_same(x->value,t->want)&&x->document&&hm_source_valid(c->reading.text,x->document)&&
           strstr(x->document,t->proof1)&&(!t->proof2||strstr(x->document,t->proof2)))proof=true;
    }
    if(!ok||!proof)fprintf(stderr,"FAIL ordinary %s => %s; proof=%d\n",t->q,r.text?r.text:"<none>",proof);
    md_chat_reply_free(&r);md_chat_close(c);free(b.s);return ok&&proof;
}
int main(void){Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 1;size_t pass=0,n=sizeof tests/sizeof*tests;for(size_t i=0;i<n;i++)if(verify(&k,tests+i))pass++;kb_close(&k);size_t count=sizeof public_cases/sizeof*public_cases;for(size_t i=0;i<count;i++)if(ordinary(public_cases+i))pass++;n+=count;printf("HDS relation chains %zu/%zu\n",pass,n);return pass==n?0:1;}
