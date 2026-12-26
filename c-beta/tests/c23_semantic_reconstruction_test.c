/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <assert.h>
#include <stdio.h>
bool hm_semantic_reconstruction_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_semantic_reconstruction_legacy_rejected(const Knowledge*,const HmGraph*,const char*,const char*);
/* Independently authored role/tense/scope contrasts. The expected role and
 * exact original proof are checked even when the normal API has another
 * equivalent presentation. No official benchmark item or label is used. */
typedef struct {const char*body,*question,*answer;bool public_api;} Case;
static const Case cases[]={
 {"Mira was an employee of the factory.","Who employed Mira?","the factory",true},
 {"Mira was an employee of the factory.","Where did Mira work?",NULL,false},
 {"Mira is a resident of Kyoto.","Where does Mira live?","Kyoto",true},
 {"Mira is a native of Kyoto.","Where is Mira from?","Kyoto",true},
 {"Nora is a graduate of Oxford University.","Which university did Nora graduate from?","Oxford University",true},
 {"Ada was the author of the novel.","Who wrote the novel?","Ada",false},
 {"Hector was the inventor of the telescope.","Who invented the telescope?","Hector",false},
 {"Nora was the founder of the bakery.","Who founded the bakery?","Nora",false},
 {"Sasha is the owner of the house.","Who owns the house?","Sasha",false},
 {"Kai is the manufacturer of the widgets.","Who manufactures the widgets?","Kai",true},
 {"Ira was the supplier of the machinery.","Who supplied the machinery?","Ira",true},
 {"Nora is the captain of the team.","Who captains the team?","Nora",false},
 {"Ari was a member of the council.","Which council did Ari belong to?","the council",true},
 {"The birthplace of Zoe was Lima.","Where was Zoe born?","Lima",false},
 {"Hana is the wife of Keiko.","Who is Keiko married to?","Hana",true},
 {"The Red River is a tributary of the Black River.","Which river does the Red River flow into?","the Black River",true},
 {"Belfast is the capital city of the region.","What is the capital city of the region?","Belfast",false},
 {"Nora's profession is dentistry.","What does Nora do for a living?","dentistry",true},
 {"The cause of the damage was a storm.","What caused the damage?","a storm",false},
 {"The destination of the train was Palermo.","Where was the train headed?","Palermo",true},
 {"The audience consisted of students.","Who made up the audience?","students",true},
 {"Hugo specializes in genetics.","What is Hugo's specialty?","genetics",true},
 {"Mina excels at fencing.","What is Mina good at?","fencing",true},
 {"Boris earns his living as a baker.","What is Boris's occupation?","a baker",true},
 {"Aster adjoins Birch.","What is adjacent to Aster?","Birch",true},
 {"The leather was fashioned into sandals.","What was made from the leather?","sandals",true},
 {"The red tower is twice the height of the blue tower.","Which tower is taller, the red tower or the blue tower?","The red tower",true},
 {"The red tower is twice the height of the blue tower.","Which of the red tower and the blue tower is taller?","The red tower",true},
 {"The red tower is twice the height of the blue tower.","Which tower is shorter than the red tower?","the blue tower",true},
 {"Nora is a graduate of Oxford University.","From which university did Nora graduate?","Oxford University",true},
 {"Mira was an employee of the factory.","For whom did Mira work?","the factory",true},
 {"The leather was fashioned into sandals.","Into what was the leather fashioned?","sandals",true},
 {"Hana is the wife of Keiko.","To whom is Keiko married?","Hana",true},
 {"Mira, an employee of the factory, inspected the door.","Who employed Mira?","the factory",true},
 {"The shop opened at noon. Mira was employed by the factory. Nora worked for the bakery.","Who employed Mira?","the factory",true},
 {"Nora is a resident of Quito. Nora is not a resident of Quito.","Where does Nora live?",NULL,false},
 {"Nora is a resident of Quito. Nora is a resident of Lima.","Where does Nora live?",NULL,false},
 {"The red tower is taller than the blue tower. The blue tower is taller than the red tower.","Which is taller, the red tower or the blue tower?",NULL,false},
 {"The clerk said that Mira was an employee of the factory.","Who employed Mira?",NULL,false},
 {"The clerk said, \"Mira was an employee of the factory.\"","Who employed Mira?",NULL,false},
 {"If Mira was an employee of the factory, the manager knew her.","Who employed Mira?",NULL,false},
 {"Mira worked for the factory.","Who employed Mira?",NULL,false},
 {"Mira was an employee of the factory.","Who employs Mira?",NULL,false},
 {"Hana is not the wife of Keiko. Hana is married to Keiko.","Who is Hana married to?","Keiko",false},
 {"The black box was made from copper.","What was copper fashioned into?",NULL,false},
 {"The black box was made from copper.","What was the black box made from?","copper",false},
 {"Hana is the wife of Keiko.","Who is Keiko's wife?","Hana",false},
 {"The cause of the damage was a storm.","What was caused by a storm?","the damage",true},
 {"Evan was a designer by profession.","What did Evan do for a living?","a designer",true},
 {"The company's headquarters is Osaka.","Where is the company headquartered?","Osaka",true},
 {"Lille was the birthplace of Rami.","Where was Rami born?","Lille",false},
 {"The blue tower is shorter than the red tower.","Which is taller, the blue tower or the red tower?","the red tower",true},
 {"The red carpet was wider than the blue carpet.","Which carpet was narrower than the red carpet?","the blue carpet",true},
 {"The top shelf was above the cupboard.","What was beneath the top shelf?","the cupboard",false},
 {"Rowan is north of Alder.","What is south of Rowan?","Alder",true},
 {"Rowan lies south of Alder.","What is north of Rowan?","Alder",true},
 {"Bram is located west of Iris.","What lies east of Bram?","Iris",true},
 {"The wooden box is lighter than the stone box.","Which box is heavier, the wooden box or the stone box?","the stone box",true},
 {"The bicycle was more expensive than the skateboard.","Which was cheaper, the bicycle or the skateboard?","the skateboard",true},
 {"The blue rope was longer than the red rope.","Which rope was shorter in length than the blue rope?","the red rope",true},
 {"The upper well was deeper than the lower well.","Which well was shallower than the upper well?","the lower well",true},
 {"Lena is older than Ada.","Who is younger than Lena?","Ada",true},
 {"The cabinet is larger than the locker.","Which is smaller, the cabinet or the locker?","the locker",true},
 {"The lock was fashioned from iron.","What was the lock made from?","iron",false},
 {"Jonah was the illustrator of the book.","Who illustrated the book?","Jonah",true},
 {"The manuscript was translated by Irene.","Who was the translator of the manuscript?","Irene",true},
 {"Mina was the composer of the quartet.","Who composed the quartet?","Mina",true},
 {"Eli was the photographer of the portrait.","Who photographed the portrait?","Eli",true},
 {"Nora was the organizer of the festival.","Who organized the festival?","Nora",true},
 {"Owen was a donor of the sculpture.","Who donated the sculpture?","Owen",true},
 {"Tala is a mentor of the apprentice.","Who mentors the apprentice?","Tala",true},
 {"The turbine is operated by the technician.","Who is the operator of the turbine?","the technician",true},
 {"Rina is the chief executive officer of the company.","Who is the CEO of the company?","Rina",true},
 {"Rina lives in Leeds.","What is Rina's residence?","Leeds",true},
 {"Mira was the employee of the bakery.","What was Mira's employer?","the bakery",true},
 {"The museum was named after Nora.","What was named after Nora?","The museum",false},
 {"The hall is adjacent to the library.","What adjoins the hall?","the library",true},
 {"The council appointed a clerk. Ira is the owner of the blue bicycle. Nora owns the red bicycle.","Who owns the blue bicycle?","Ira",true},
 {"The copper valve is a component of the engine.","What is the copper valve part of?","the engine",false},
 {"The gallery was sponsored by the bank.","Who was the sponsor of the gallery?","the bank",true},
 {"Lena is the mother of Kai.","Who is a parent of Kai?","Lena",true},
 {"Lena is the mother of Kai.","Who is Kai's mother?","Lena",true},
 {"Hugo is the father of Kai.","Who is a parent of Kai?","Hugo",true},
 {"Kai is the daughter of Hana.","Who is a parent of Kai?","Hana",true},
 {"Kai is the child of Hana.","Who is Kai's father?",NULL,false},
 {"Hans is a resident of Bonn.","Where was Hans born?",NULL,false},
 {"Trevor is native of Dublin.","Where does Trevor live?",NULL,false},
 {"Mira is a graduate of the college.","Which university did Mira graduate from?",NULL,false},
 {"Nora is an owner of the house.","Who rents the house?",NULL,false},
 {"The cloth was fashioned into curtains.","What was the cloth made from?",NULL,false},
 {"Mina is good at fencing.","What does Mina excel at?",NULL,false},
 {"Mira is a former employee of the factory.","Who employs Mira?",NULL,false},
 {"Mira might be an employee of the factory.","Who employs Mira?",NULL,false},
 {"Nora is the author of the novel.","Who invented the novel?",NULL,false},
 {"The tray was wider than the lid.","Which is heavier, the tray or the lid?",NULL,false},
 {"The red tower is taller than the blue tower.","Which is taller, the red tower or the green tower?",NULL,false},
 {"The red tower is taller than the blue tower.","Which is shorter than the green tower?",NULL,false},
 {"Alice is not a resident of Madrid.","Where does Alice live?",NULL,false},
 {"Alice is not a resident of Madrid. Alice is a resident of Vigo.","Where does Alice live?","Vigo",true},
 {"Mira was a resident of Rome. Mira is a resident of Genoa.","Where does Mira live?","Genoa",true},
 {"Mira was a resident of Rome. Mira is a resident of Genoa.","Where did Mira live?","Rome",true},
 {"Mira is a resident of Rome. Nora is a resident of Genoa.","Where does Nora live?","Genoa",true},
 {"Ari was a member of the red council.","Which blue council did Ari belong to?",NULL,false},
 {"Hugo is the father of Kai.","Who is Kai's mother?",NULL,false},
 {"The contractor said Nora was the owner of the house.","Who owns the house?",NULL,false},
 {"The girl was wearing a coat. Nora is a resident of Athens. The windows were open.","Where does Nora live?","Athens",true},
 {"Holly is a resident of Italy.","Where does Holly live?","Italy",false},
 {"The family was a member of the council.","Which council did the family belong to?","the council",false},
};
typedef struct {const char*body,*question,*legacy;bool reject;} Correction;
static const Correction correction[]={
 {"Ada was the author of the novel.","Who wrote the novel?","Ada was the",true},
 {"Ada was the author of the novel.","Who wrote the novel?","Ada",false},
 {"The cause of the damage was a storm.","What caused the damage?","The",true},
 {"The cause of the damage was a storm.","What caused the damage?","a storm",false},
 {"Mira is a native of Kyoto.","Where is Mira from?","native of Kyoto",true},
 {"Mira is a native of Kyoto.","Where is Mira from?","from Kyoto",false},
 {"Mira was an employee of the factory.","Who employed Mira?","Mira",true},
 {"Mira was an employee of the factory.","Who employed Mira?","the factory",false},
 {"Mira was an employee of the factory.","Who employed Mira?","factory",false},
 {"Mira was an employee of the factory.","Who employs Mira?","the factory",false},
 {"Mira was a resident of Rome. Mira was a resident of Milan.","Where did Mira live?","Rome",false},
 {"The black box was made from copper.","What was the black box made from?","from copper",false},
 {"Hana is the wife of Keiko.","Who is Hana married to?","to Keiko",false}
};
int main(void){
 Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
 unsigned positives=0,negatives=0,public_count=0;
 for(size_t i=0;i<sizeof cases/sizeof*cases;i++){
  const Case*c=cases+i;HmGraph g={.body=(char*)c->body};Evidence e={0};bool polar=false;
  assert(hm_semantic_reconstruction_project(&k,&g,c->question,&e,&polar));
  bool verified=!polar&&(c->answer?(e.n==1&&!strcmp(c->answer,e.e[0].value)&&
    !strcmp(e.e[0].version,"hds-semantic-reconstruction-v1")&&hm_source_valid(c->body,e.e[0].document)&&
    strstr(e.e[0].document,e.e[0].value)):!e.n);
  if(!verified)fprintf(stderr,"semantic reconstruction %zu: %s => %s, expected %s\n",i+1,c->question,
    e.n?e.e[0].value:"(unresolved)",c->answer?c->answer:"(unresolved)");
  assert(verified);
  if(c->answer)positives++;else negatives++;
  evidence_free(&e);
 }
 for(size_t i=0;i<sizeof correction/sizeof*correction;i++){
  const Correction*c=correction+i;HmGraph g={.body=(char*)c->body};
  assert(hm_semantic_reconstruction_legacy_rejected(&k,&g,c->question,c->legacy)==c->reject);
 }
 kb_close(&k);
 MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
 for(size_t i=0;i<sizeof cases/sizeof*cases;i++)if(cases[i].public_api){
  const Case*c=cases+i;MdChat*chat=md_chat_open(&cfg);assert(chat);
  ChatBuf input={0};MdChatReply r={0};
  assert(cb_fmt(&input,"Passage: %s\nQuestion: %s",c->body,c->question));
  assert(md_chat_turn(chat,input.s,&r));
  bool verified=c->answer?(r.resolved&&r.text&&hm_same(c->answer,r.text)):!r.resolved;
  if(!verified)fprintf(stderr,"semantic public %zu: %s => %s, expected %s\n",i+1,c->question,
    r.text?r.text:"(unresolved)",c->answer?c->answer:"(unresolved)");
  assert(verified);public_count++;
  md_chat_reply_free(&r);free(input.s);md_chat_close(chat);
 }
 printf("c23 semantic reconstruction: %u source-positive, %u refused, %zu corrections, %u ordinary API cases\n",
  positives,negatives,sizeof correction/sizeof*correction,public_count);
 return 0;
}
