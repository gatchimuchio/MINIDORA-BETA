/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <assert.h>

/* Synthetic observation and request specimens. Neither benchmark content
   nor scorer output is used. Each projection must point to the original. */
bool hm_mental_actuality_rejected(const Knowledge*,const HmGraph*,const char*,const char*);
typedef struct {const char*body,*question,*answer;bool polar;} Mental;
static const Mental cases[]={
 {"The train was late. Mira was nervous about the interview. She waited near the door.","How did Mira feel?","nervous",false},
 {"The train was late. Mira was nervous about the interview. She waited near the door.","What was Mira nervous about?","the interview",false},
 {"Mira was relieved because the train finally arrived. She sat near the window.","Why was Mira relieved?","the train finally arrived",false},
 {"Mira felt frightened because the dog barked loudly. A bicycle stood nearby.","Why did Mira feel frightened?","the dog barked loudly",false},
 {"The news made Mira happy. Nora closed the window.","What made Mira happy?","The news",false},
 {"Mira wanted Nora to repair the lamp. The house was dark.","What did Mira want Nora to do?","repair the lamp",false},
 {"Mira wanted Nora to repair the lamp. The house was dark.","Who did Mira want to repair the lamp?","Nora",false},
 {"Mira wanted Nora to repair the lamp. The house was dark.","Who wanted Nora to repair the lamp?","Mira",false},
 {"Mira wanted Nora to repair the lamp. The house was dark.","What did Mira repair?",NULL,false},
 {"Mira wanted Nora to repair the lamp. The house was dark.","What did Nora repair?",NULL,false},
 {"The tools lay on the bench. Mira told Nora not to open the gate. The garden was quiet.","What did Mira tell Nora to do?","not to open the gate",false},
 {"Mira asked Nora to bring the basket. The shops were closed.","What did Mira ask Nora to do?","bring the basket",false},
 {"Mira spoke with Nora about the missing key. The corridor was bright.","Who did Mira speak with?","Nora",false},
 {"Mira spoke with Nora about the missing key. The corridor was bright.","What did Mira speak with Nora about?","the missing key",false},
 {"Mira explained the delay to Nora. The door closed.","Who did Mira explain the delay to?","Nora",false},
 {"Mira explained the delay to Nora. The door closed.","What did Mira explain to Nora?","the delay",false},
 {"Mira thanked Nora for repairing the radio. A storm passed.","What did Mira thank Nora for?","repairing the radio",false},
 {"Mira complained to Nora about the noise. A bicycle stood nearby.","What did Mira complain about?","the noise",false},
 {"Mira was proud of her work. Nora waited.","What was Mira proud of?","her work",false},
 {"Mira was worried about Nora because Nora was sick. The rain stopped.","Who was Mira worried about?","Nora",false},
 {"Mira hoped to repair the lantern. It was made of copper.","What did Mira hope to do?","repair the lantern",false},
 {"Mira did not want Nora to open the gate.","Did Mira want Nora to open the gate?","反証",true},
 {"Mira wanted Nora to open the gate.","Did Mira want Nora to open the gate?","一致",true},
 {"Mira wanted Nora to open the gate.","Did Mira want Vera to open the gate?",NULL,false},
 {"Mira wanted Nora to open the gate.","Did Mira want Nora to close the gate?",NULL,false},
 {"Mira wanted Nora to open the gate. Mira did not want Nora to open the gate.","Did Mira want Nora to open the gate?",NULL,false},
 {"Mira is very proud of her work.","What is Mira proud of?","her work",false},
 {"Mira was very angry about the delay.","What was Mira angry about?","the delay",false},
 {"Mira was proud of her work. Nora was proud of the team.","What was Nora proud of?","the team",false},
 {"Mira was proud of her work. Mira was proud of the team.","What was Mira proud of?",NULL,false},
 {"Mira was proud of her work.","What is Mira proud of?",NULL,false},
 {"Mira was nervous about the interview.","What was Mira happy about?",NULL,false},
 {"Mira was nervous about the interview.","Why was Mira nervous?",NULL,false},
 {"Mira was nervous about the interview.","Who was Mira nervous about?",NULL,false},
 {"Mira was not nervous about the interview.","What was Mira nervous about?",NULL,false},
 {"If Mira was nervous about the interview, the train might wait.","What was Mira nervous about?",NULL,false},
 {"Mira might be nervous about the interview.","What was Mira nervous about?",NULL,false},
 {"Nora said that Mira was nervous about the interview.","What was Mira nervous about?",NULL,false},
 {"Mira spoke with Nora about the missing key.","What did Mira speak with Vera about?",NULL,false},
 {"Mira spoke with Nora about the missing key. Mira spoke with Vera about the old lock.","Who did Mira speak with?",NULL,false},
 {"Mira spoke with Nora about the missing key. Mira spoke with Vera about the old lock.","What did Mira speak with Vera about?","the old lock",false},
 {"Mira hoped to repair the lantern.","What does Mira hope to do?",NULL,false},
 {"Nora hoped to repair the lantern.","What did Mira hope to do?",NULL,false},
 {"Mira hoped to repair the lantern. Mira hoped to lock the gate.","What did Mira hope to do?",NULL,false},
 {"Mira promised to repair the lantern.","What did Mira promise to do?","repair the lantern",false},
 {"Mira refused to open the gate.","What did Mira refuse to do?","open the gate",false},
 {"Mira thanked Nora for repairing the radio.","Why did Mira thank Nora?","repairing the radio",false},
 {"Mira felt happy about the result.","How did Mira feel about the result?","happy",false},
 {"Mira felt happy about the result.","How did Mira feel about the weather?",NULL,false},
};
typedef struct {const char*body,*question,*old;bool reject;} Bound;
static const Bound bounds[]={
 {"Mira wanted Nora to repair the lamp. The house was dark.","What did Mira repair?","the lamp",true},
 {"Mira wanted Nora to repair the lamp. The house was dark.","What did Nora repair?","the lamp",true},
 {"Mira wanted Nora to repair the lamp. The house was dark.","Did Nora repair the lamp?","Yes",true},
 {"Mira wanted Nora to repair the lamp. The house was dark.","Who repaired the lamp?","Mira",true},
 {"Mira wanted Nora to repair the lamp. The house was dark.","Who repaired the lamp?","Nora",true},
 {"Mira wanted Nora to repair the lamp. The house was dark.","Did Nora repair the lamp?","No",false},
 {"Mira wanted Nora to repair the lamp. The house was dark.","What did Vera repair?","the lamp",false},
 {"Mira wanted Nora to repair the lamp. The house was dark.","What did Nora repair?","the gate",false},
 {"Mira wanted Nora to repair the lamp. The house was dark.","Who repaired the lamp?","Vera",false},
 {"Mira wanted Nora to repair the lamp. Nora repaired the lamp.","What did Nora repair?","the lamp",false},
 {"Mira wanted Nora to repair the lamp. Nora repaired the lamp.","Did Nora repair the lamp?","Yes",false},
 {"Mira wanted Nora to repair the lamp, but Nora repaired the lamp later.","What did Nora repair?","the lamp",false},
 {"Mira wanted Nora to repair the lamp. Nora did not repair the lamp.","Did Nora repair the lamp?","Yes",false},
 {"Mira wanted Nora to repair the lamp. The lamp was repaired.","Who repaired the lamp?","Nora",false},
 {"Mira hoped to repair the lamp.","What did Mira repair?","the lamp",true},
 {"Mira ordered Nora to close the gate.","Did Nora close the gate?","Yes",true},
 {"Mira told Nora not to open the gate.","Did Nora open the gate?","Yes",true},
 {"Mira helped Nora to repair the lamp.","What did Nora repair?","the lamp",false},
 {"Mira forced Nora to repair the lamp.","What did Nora repair?","the lamp",false},
 {"Mira wanted Nora to repair the lamp.","What did Mira want Nora to do?","repair the lamp",false},
 {"Mira wanted Nora to repair the lamp.","Did Mira want Nora to repair the lamp?","Yes",false},
};
int main(void){
 Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
 size_t pass=0,total=0;
 for(size_t i=0;i<sizeof cases/sizeof*cases;i++){
  const Mental*x=cases+i;HmGraph g={.body=x->body};Evidence e={0};bool p=false;
  bool ok=hm_observe_reports(&k,x->body,&g)&&hm_mental_growth_project(&k,&g,x->question,&e,&p);
  bool answer=ok&&p==x->polar&&(x->answer?(e.n==1&&chat_equal(e.e[0].value,x->answer)):e.n==0),proof=ok;
  for(size_t j=0;j<e.n;j++)proof&=hm_source_valid(x->body,e.e[j].document);
  if(!answer||!proof)fprintf(stderr,"mental %zu %s => [%s] expected [%s] polar=%d proof=%d\n",i,x->question,e.n?e.e[0].value:"",x->answer?x->answer:"",p,proof);
  total+=2;pass+=answer;pass+=proof;evidence_free(&e);hm_graph_free(&g);
 }
 for(size_t i=0;i<sizeof bounds/sizeof*bounds;i++){
  const Bound*x=bounds+i;HmGraph g={.body=x->body};
  bool ok=hm_observe_reports(&k,x->body,&g)&&hm_mental_actuality_rejected(&k,&g,x->question,x->old)==x->reject;
  if(!ok)fprintf(stderr,"scope %zu %s rejected=%d expected=%d\n",i,x->question,!x->reject,x->reject);
  total++;pass+=ok;hm_graph_free(&g);
 }
 kb_close(&k);printf("HDS mental/report growth source projection and scope %zu/%zu\n",pass,total);return pass==total?0:1;
}
