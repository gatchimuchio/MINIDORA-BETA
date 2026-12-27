/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <assert.h>
typedef struct{const char*body,*question,*answer,*proof2;} Case;
static const Case fixtures[]={
 {"Mira stayed because Nora slept.","Why did Mira stay?","Nora slept",NULL},
 {"Because Nora slept, Mira stayed.","Why did Mira stay?","Nora slept",NULL},
 {"Nora slept. Therefore, Mira stayed.","Why did Mira stay?","Nora slept","Therefore"},
 {"Mira stayed because Nora did not leave.","Why did Mira stay?","Nora did not leave",NULL},
 {"Because Nora slept, Mira did not leave.","Why did Mira not leave?","Nora slept",NULL},
 {"Mira did not leave because Nora slept.","Why did Mira not leave?",NULL,NULL},
 {"Mira stayed because Nora slept.","Why did Nora sleep?",NULL,NULL},
 {"Mira stayed because Nora slept.","Why does Mira stay?",NULL,NULL},
 {"Mira stayed because Nora slept.","Why did Mira not stay?",NULL,NULL},
 {"Mira can sleep because Nora left.","Why does Mira sleep?",NULL,NULL},
 {"Nora slept? Therefore, Mira stayed.","Why did Mira stay?",NULL,NULL},
 {"If Nora slept, Mira stayed because Robin left.","Why did Mira stay?",NULL,NULL},
 {"Mira worked in order to buy bread.","Why did Mira work?","in order to buy bread",NULL},
 {"Mira worked in order to buy bread.","What did Mira do to buy bread?","worked",NULL},
 {"Mira worked in order to buy bread.","What caused Mira to work?",NULL,NULL},
 {"Mira worked in order to buy bread.","What happened as a result of Mira worked?",NULL,NULL},
 {"Mira worked in order to buy bread.","Why ultimately did Mira work?",NULL,NULL},
 {"Mira worked so that Nora could buy bread.","Why did Mira work?","so that Nora could buy bread",NULL},
 {"The key enabled Nora to open the door.","What enabled Nora to open the door?","The key",NULL},
 {"The key enabled Nora to open the door.","What caused Nora to open the door?",NULL,NULL},
 {"The key enabled Nora to open the door.","Why did Nora open the door?",NULL,NULL},
 {"The storm prevented Nora from leaving.","What prevented Nora from leaving?","The storm",NULL},
 {"The storm prevented Nora from leaving.","What caused Nora to leave?",NULL,NULL},
 {"The storm prevented Nora from leaving.","Why did Nora leave?",NULL,NULL},
 {"The storm caused a delay.","What did the storm cause?","a delay",NULL},
 {"The storm caused a delay.","What does the storm cause?",NULL,NULL},
 {"The storm caused a delay.","What was the cause of a delay?","The storm",NULL},
 {"The storm caused a delay.","What was the purpose of a delay?",NULL,NULL},
 {"Mira stayed because Nora slept. Nora slept because Robin left.","Why ultimately did Mira stay?","Robin left","Nora slept because Robin left"},
 {"Mira stayed because Nora slept. Nora slept because Robin left.","Why did Mira stay?","Nora slept",NULL},
 {"Mira stayed because Nora slept. Nora slept because Mira stayed.","Why ultimately did Mira stay?",NULL,NULL},
 {"Mira stayed because Nora slept. Mira stayed because Robin left.","Why did Mira stay?",NULL,NULL},
 {"Mira bought bread because Nora slept.","Why did Mira buy bread?","Nora slept",NULL},
 {"Mira bought bread because Nora slept.","Why did Mira buy milk?",NULL,NULL},
 {"Mira stayed at school because Nora slept.","Why did Mira stay at home?",NULL,NULL},
 {"Mira stayed at school because Nora slept.","Why did Mira stay at school?","Nora slept",NULL},
 {"Mira stayed because Nora slept. Nora slept because Robin left.","What happened as a result of Robin left?","Nora slept",NULL},
 {"Mira stayed because Nora slept. Nora slept because Robin left.","What ultimately happened as a result of Robin left?","Mira stayed","Mira stayed because Nora slept"},
 {"A worker left because Nora slept.","Why did the worker leave?",NULL,NULL},
 {"The worker left because Nora slept.","Why did the worker leave?","Nora slept",NULL},
 {"Mira left because a storm caused a delay. A delay resulted in a closure.","What ultimately happened as a result of a storm?",NULL,NULL},
 {"The storm caused a delay. A delay caused a closure.","What ultimately did the storm cause?",NULL,NULL},
};
int main(void){
 Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));size_t pass=0,total=sizeof fixtures/sizeof*fixtures;
 for(size_t j=0;j<total;j++){
   const Case*c=fixtures+j;HmGraph g={.body=c->body};Evidence e={0};bool polar=false;
   assert(hm_observe_causal(&k,c->body,&g));
   bool ok=hm_causal_project(&k,&g,c->question,&e,&polar);
   bool good=ok&&!polar&&(c->answer?e.n==1&&chat_equal(e.e[0].value,c->answer)&&hm_source_valid(g.body,e.e[0].document)&&(!c->proof2||strstr(e.e[0].document,c->proof2)):e.n==0);
   if(!good)printf("FAIL %zu %s -> [%s] expected [%s]\n",j+1,c->question,e.n?e.e[0].value:"",c->answer?c->answer:"");
   pass+=good;evidence_free(&e);hm_graph_free(&g);
 }
 /* Explicitly prove the operation consumes graph observations; a raw
    document with no observed causal edge cannot answer this request. */
 HmGraph g={.body="Mira stayed because Nora slept."};Evidence e={0};bool p=false;total++;
 bool ok=hm_causal_project(&k,&g,"Why did Mira stay?",&e,&p);pass+=ok&&!p&&!e.n;evidence_free(&e);hm_graph_free(&g);
 g=(HmGraph){.body="Mira stayed because Nora slept."};assert(hm_observe_causal(&k,g.body,&g));g.limited=true;total++;
 ok=hm_causal_project(&k,&g,"Why did Mira stay?",&e,&p);pass+=ok&&!p&&!e.n;evidence_free(&e);hm_graph_free(&g);
 printf("Common causal projection %zu/%zu\n",pass,total);kb_close(&k);return pass==total?0:1;
}
