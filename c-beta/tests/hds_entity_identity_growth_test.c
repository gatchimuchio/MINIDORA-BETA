/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <stdio.h>
typedef struct {const char *body,*q,*want;bool polar;} Case;
static const Case cases[]={
 {"Mira was the owner of the bicycle. The owner of the bicycle repaired the pump.","Who repaired the pump?","Mira",false},
 {"The owner of the bicycle is Mira. The bicycle was blue.","What is the owner of the bicycle?","Mira",false},
 {"The owner of the bicycle is Mira. The owner of the bicycle is Nori.","What is the owner of the bicycle?",NULL,false},
 {"The tall engineer opened the gate.","Who opened the gate?","The tall engineer",false},
 {"The young woman repaired the lamp.","Who repaired the lamp?","The young woman",false},
 {"Mira bought a red bicycle.","Did Mira buy a vehicle?","一致",true},
 {"Mira observed a spotted giraffe.","Which animal did Mira observe?","a spotted giraffe",false},
 {"Mira bought a toy horse.","Did Mira buy an animal?",NULL,false},
 {"Mira bought an artificial horse.","Did Mira buy an animal?",NULL,false},
 {"Mira bought a fake horse.","Did Mira buy an animal?",NULL,false},
 {"Mira did not buy a red bicycle.","Did Mira buy a vehicle?",NULL,false},
 {"Mira bought a red bicycle in Paris.","Did Mira buy a vehicle in Rome?",NULL,false},
 {"Mira bought a red bicycle in Paris.","Did Mira buy a vehicle in Paris?","一致",true},
 {"Mira buys a red bicycle.","Did Mira buy a vehicle?",NULL,false},
 {"Mira was the owner of the bicycle. Nora was the owner of the bicycle. The owner of the bicycle repaired the pump.","Who repaired the pump?","The owner of the bicycle",false},
 {"Mira was the captain. The captain opened the gate. Mira was not the captain.","Who opened the gate?","The captain",false},
 {"Mira is the owner of the bicycle. The owner of the bicycle repaired the pump.","Who repaired the pump?","The owner of the bicycle",false},
 {"The engineer inspected the pump. The painter repaired the gate.","Who repaired the gate?","The painter",false},
 {"The photograph of the engineer was damaged.","Who was damaged?",NULL,false},
 {"The statue of the doctor broke.","Who broke?",NULL,false},
 {"The doctor of the village inspected the equipment.","Who inspected the equipment?","The doctor of the village",false},
 {"The doctor of the village inspected the equipment. Ada was the doctor of the village.","Who inspected the equipment?","Ada",false},
 {"The tall engineer opened the gate. The young woman opened the gate.","Who opened the gate?",NULL,false},
 {"Nori bought a red bicycle. Mira bought a model train.","Did Mira buy a vehicle?",NULL,false},
 {"Mira observed a spotted giraffe. Nori observed a young horse.","Which animal did Mira observe?","a spotted giraffe",false},
 {"Mira observed a spotted giraffe.","Which plant did Mira observe?",NULL,false},
 {"The mayor of the village is Ada. The mayor of the village opened the school.","Who opened the school?","The mayor of the village",false}
};
static bool check(const Knowledge*k,const Case*c){
 DocGraph*d=NULL;HmGraph g={.body=c->body};HmRequests r={0};Evidence e={0};bool p=false,conf=false;
 bool ok=doc_graph_build(k,c->body,&d)&&hm_observe_docgraph(d,&g)&&hm_expand_nominals(k,&g)&&hm_expand_relations(k,&g)&&hm_retrieval_requests(k,c->q,&r);
 if(ok&&!r.n)ok=hm_request_docgraph(k,d,c->q,&r);
 if(ok)ok=hm_nominal_requests(k,&r)&&hm_project_requests(k,&g,&r,&e,&p,&conf);
 bool yes=ok&&(c->want?!conf&&e.n==1&&p==c->polar&&hm_same(e.e[0].value,c->want)&&hm_source_valid(c->body,e.e[0].document):!e.n||conf);
 if(!yes)fprintf(stderr,"FAIL %s / %s -> %s [%zu %d] expected %s\n",c->body,c->q,e.n?e.e[0].value:"<unresolved>",e.n,conf,c->want?c->want:"<unresolved>");
 evidence_free(&e);hm_requests_free(&r);hm_graph_free(&g);doc_graph_free(d);return yes;
}
typedef struct {const char*body,*q,*old;bool rejected;} Rejection;
static const Rejection rejections[]={
 {"Mira bought a toy horse.","Did Mira buy an animal?","Yes",true},
 {"Mira bought an artificial horse.","Did Mira buy an animal?","Yes",true},
 {"Mira bought a fake horse.","Did Mira buy an animal?","Yes",true},
 {"Mira bought a red bicycle.","Did Mira buy a vehicle?","Yes",false},
 {"Mira bought a toy horse. Mira bought a dog.","Did Mira buy an animal?","Yes",false},
 {"Mira bought a toy horse. Nori bought a dog.","Did Mira buy an animal?","Yes",true},
 {"Mira bought a toy horse in Rome.","Did Mira buy an animal in Paris?","Yes",false},
 {"The photograph of the engineer was damaged.","Who was damaged?","The photograph of the engineer",true},
 {"The engineer was injured.","Who was injured?","The engineer",false}
};
static bool check_reject(const Knowledge*k,const Rejection*c){
 DocGraph*d=NULL;HmGraph g={.body=c->body};
 bool ok=doc_graph_build(k,c->body,&d)&&hm_observe_docgraph(d,&g)&&hm_expand_nominals(k,&g)&&hm_expand_relations(k,&g);
 bool got=ok&&hm_legacy_class_rejected(k,&g,c->q,c->old);
 if(!ok||got!=c->rejected)fprintf(stderr,"rejection FAIL %s %s (got %d expected %d)\n",c->body,c->q,got,c->rejected);
 hm_graph_free(&g);doc_graph_free(d);return ok&&got==c->rejected;
}
static size_t entry_tests(void){
 const Case entry[]={
  {"Mira bought a toy horse.","Did Mira buy an animal?",NULL,true},
  {"The photograph of the engineer was damaged.","Who was damaged?",NULL,false},
  {"Mira bought a red bicycle.","Did Mira buy a vehicle?","Yes",true},
  {"Mira bought a toy horse. Mira bought a dog.","Did Mira buy an animal?","Yes",true}};
 MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
 MdChat*c=md_chat_open(&cfg);if(!c)return 0;size_t pass=0;
 for(size_t j=0;j<sizeof entry/sizeof*entry;j++){
  ChatBuf in={0};MdChatReply r={0};bool ok=cb_fmt(&in,"Passage: %s\nQuestion: %s",entry[j].body,entry[j].q)&&md_chat_turn(c,in.s,&r);
  bool valid=ok&&r.decision_actions&&!r.web_searches&&(entry[j].want?r.resolved&&chat_equal(entry[j].want,r.text):!r.resolved);
  if(!valid)fprintf(stderr,"entry FAIL %s %s -> %s\n",entry[j].body,entry[j].q,r.text?r.text:"<none>");
  pass+=valid;md_chat_reply_free(&r);free(in.s);
 }
 md_chat_close(c);return pass;
}
int main(void){Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 1;size_t n=sizeof cases/sizeof*cases,pass=0,m=sizeof rejections/sizeof*rejections;for(size_t i=0;i<n;i++)if(check(&k,cases+i))pass++;for(size_t i=0;i<m;i++)if(check_reject(&k,rejections+i))pass++;kb_close(&k);pass+=entry_tests();m+=4;printf("HDS entity and type identity %zu/%zu\n",pass,n+m);return pass==n+m?0:1;}
