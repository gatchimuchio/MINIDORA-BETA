/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_u_event.h"
#include <stdio.h>
static unsigned total,passed;
static bool check_mode(const char *body,const char *q,const char *want,bool polar,bool conflict,const ReadIndex*i,bool complete_only){Evidence e={0};Knowledge k={0};bool p=false,r=false,c=false;bool ok=complete_only?reading_u_event_complete_status(&k,body,i,q,&e,&p,&r,&c):reading_u_event_status(&k,body,i,q,&e,&p,&r,&c);bool pass=ok&&(want?(r&&e.n>0&&p==polar&&c==conflict&&!strcmp(e.e[0].value,want)&&e.e[0].document&&strstr(body,e.e[0].document)):!r&&!e.n);if(!pass)fprintf(stderr,"FAIL %s / %s => %s (want %s; n=%zu p=%d r=%d c=%d)\n",body,q,e.n?e.e[0].value:"none",want?want:"none",e.n,p,r,c);passed+=pass;total++;evidence_free(&e);return pass;}
static bool check(const char *body,const char *q,const char *want,bool polar,bool conflict,const ReadIndex*i){return check_mode(body,q,want,polar,conflict,i,false);}
#define C(s,q,a) check(s,q,a,false,false,NULL)
#define G(s,q,a) check_mode(s,q,a,false,false,NULL,true)
#define P(s,q,a) check(s,q,a,true,false,NULL)
int main(void){
 struct Pair{const char *past,*question,*obj;} pairs[]={
 {"purchased","buy","the antique clock"},{"obtained","acquire","the silver ticket"},{"constructed","build","a new workshop"},{"invented","invent","a measuring device"},{"created","make","a model"},{"authored","write","the volume"},{"established","establish","the group"},{"issued","publish","the journal"},{"erected","build","the tower"},{"repaired","fix","the cabinet"},{"demolished","destroy","the factory"},{"injured","wound","the cyclist"},{"rescued","save","the trapped kitten"},{"safeguarded","protect","the archive"},{"discovered","find","the cave"},{"collected","gather","the seeds"},{"manufactured","produce","the helmet"},{"put","place","the frame"},{"concealed","hide","the jewel"},{"closed","shut","the door"},{"stated","say","the verdict"},{"notified","inform","the committee"},{"clarified","explain","the procedure"},{"answered","reply","the request"},{"discussed","debate","the proposal"},{"proposed","suggest","a route"},{"criticised","criticize","the policy"},{"met","meet","the artist"},{"elected","elect","the mayor"},{"married","wed","the farmer"},{"attended","attend","the lecture"},{"selected","choose","the blue notebook"},{"hired","employ","the technician"},{"dismissed","fire","the adviser"},{"released","free","the prisoner"},{"prohibited","ban","the activity"},{"allowed","permit","the experiment"},{"approved","authorize","the project"},{"researched","study","the mineral"},{"inspected","examine","the engine"},{"assessed","evaluate","the paper"},{"analysed","analyze","the sample"},{"verified","confirm","the claim"},{"recognized","recognise","the pattern"},{"owned","possess","the orchard"},{"washed","wash","the blanket"},{"sliced","cut","the loaf"},{"captured","catch","a moth"},{"removed","take away","the barrier"},{"utilized","utilise","the machine"},{"assisted","help","the student"},{"commenced","start","the task"},{"finished","complete","the test"},{"postponed","delay","the appointment"},{"refused","decline","the invitation"},{"transported","carry","the parcel"},{"dispatched","send","the report"},{"allocated","assign","the desk"},{"supplied","provide","the materials"},{"bestowed","award","the medal"},{"visited","visit","the museum"},{"crossed","cross","the river"},{"consumed","consume","the fruit"},{"confirmed","verify","the account"},{"taught","teach","the lesson"},{"warned","warn","the captain"},{"requested","request","the form"},{"designed","design","the bridge"},{"restored","restore","the mural"},{"rejected","reject","the offer"},{"replaced","replace","the cable"},{"prepared","prepare","the meal"},{"calculated","calculate","the distance"},{"converted","convert","the file"},{"connected","connect","the wires"},{"separated","separate","the groups"}
 };for(size_t j=0;j<sizeof pairs/sizeof*pairs;j++){char body[256],q[256];const struct Pair*p=pairs+j;
 snprintf(body,sizeof body,"Mira %s %s in 2019.",p->past,p->obj);
 snprintf(q,sizeof q,"What did Mira %s?",p->question);C(body,q,p->obj);
 snprintf(q,sizeof q,"Who %s %s?",p->past,p->obj);C(body,q,"Mira");
 snprintf(q,sizeof q,"When did Mira %s %s?",p->question,p->obj);C(body,q,"2019");
 snprintf(q,sizeof q,"Did Mira %s %s?",p->question,p->obj);P(body,q,"一致");
 snprintf(q,sizeof q,"Did Mira %s a helicopter?",p->question);C(body,q,NULL);
 }
 C("Nora purchased the blue automobile.","What did Nora buy?","the blue automobile");
 C("The mural was restored by Hana.","Who restored the mural?","Hana");
 C("The mural was restored by Hana.","What did Hana restore?","The mural");
 C("Mira handed Juno a small book.","Who did Mira hand a small book to?","Juno");
 C("Mira gave a small book to Juno.","What did Mira give to Juno?","a small book");
 C("Nora traveled from Oslo to Bergen.","Where did Nora travel?","Bergen");
 C("Nora traveled from Oslo to Bergen.","Where did Nora travel from?","Oslo");
 C("Nora traveled from Oslo to Bergen.","Where did Nora travel to?","Bergen");
 C("Nora repaired the clock with a wrench.","How did Nora repair the clock?","a wrench");
 C("Nora repaired the clock because it was broken.","Why did Nora repair the clock?","it was broken");
 C("Nora bought three notebooks.","How many notebooks did Nora buy?","3");
 P("Mira did not buy the clock.","Did Mira purchase the clock?","反証");
 P("Mira did not buy the clock.","Did Mira not buy the clock?","一致");
 C("Mira never bought the clock.","What did Mira purchase?",NULL);
 C("Mira might buy the clock.","What did Mira buy?",NULL);
 C("If Mira buys the clock, she will visit Rome.","What did Mira buy?",NULL);
 C("The mechanic said, \"Mira bought the clock.\"","What did Mira buy?",NULL);
 C("Mira purchased the clock.","What does Mira buy?",NULL);
 C("Mira purchased the clock. Hana purchased the phone.","What did Mira buy?","the clock");
 check("Mira bought the clock. Mira bought the phone.","What did Mira buy?","the clock",false,true,NULL);
 C("Mira bought the clock. Mira purchased the clock.","What did Mira buy?","the clock");
 C("Mira was the inventor of the measuring device.","Who invented the measuring device?","Mira");
 C("Nora's discovery of the hidden tunnel.","What did Nora discover?","the hidden tunnel");
 C("The demolition of the old factory by Hana.","Who destroyed the old factory?","Hana");
 C("The planned demolition of the old factory by Hana.","Who destroyed the old factory?",NULL);
 C("The purchase of the silver watch by Mira.","What did Mira buy?","the silver watch");
 C("Mira compró una bicicleta.","What did Mira buy?","una bicicleta");
 C("Mira écrivit le roman.","What did Mira write?","le roman");
 C("Mira baute die Brücke.","What did Mira build?","die Brücke");
 C("Mira bought the clock and Hana repaired the chair.","What did Hana fix?","the chair");
 C("Mira bought the clock and repaired the chair.","What did Mira fix?","the chair");
 C("Mira repaired the automobile.","Who fixed the car?","Mira");
 C("Mira bought the toy automobile.","Did Mira buy an automobile?",NULL);
 C("Mira purchased the red clock.","Who bought the blue clock?",NULL);
 C("Mira bought the clock in 2018.","Where did Mira buy the clock?",NULL);
 C("Mira bought the clock in Helsinki.","When did Mira buy the clock?",NULL);
 ReadIndex i={.recent_question="What did Mira purchase?",.recent_answer="the clock"};check("Mira bought the clock in 2018. Mira bought the phone in 2019.","When?","2018",false,false,&i);
 /* New split/contiguous particles and multi-role projections. */
 struct Phrasal{const char *verb,*particle,*query,*object;} phrasal[]={
 {"turned","down","decline","the invitation"},{"carried","out","execute","the task"},{"picked","up","retrieve","the package"},{"dropped","off","deliver","the parcel"},{"handed","in","submit","the document"},{"wrote","down","record","the number"},{"switched","on","turn on","the lamp"},{"turned","off","switch off","the heater"},{"put","together","assemble","the cabinet"},{"took","apart","disassemble","the engine"},{"looked","up","look up","the term"},{"called","off","call off","the match"},{"filled","out","fill in","the form"},{"put","away","store","the toys"},{"handed","out","distribute","the leaflets"},{"used","up","use up","the paper"},{"cut","off","cut off","the cable"},{"picked","out","pick out","the notebook"},{"gave","out","distribute","the awards"},{"noted","down","record","the address"},{"took","over","take over","the business"},{"shut","down","turn off","the device"},{"put","off","postpone","the event"},{"turned","in","submit","the application"}
 };for(size_t j=0;j<sizeof phrasal/sizeof*phrasal;j++){const struct Phrasal*p=phrasal+j;char body[256],q[256];snprintf(body,sizeof body,"Mira %s %s %s in 2016.",p->verb,p->object,p->particle);snprintf(q,sizeof q,"What did Mira %s?",p->query);C(body,q,p->object);snprintf(q,sizeof q,"Who %s %s %s?",p->verb,p->particle,p->object);C(body,q,"Mira");snprintf(body,sizeof body,"Mira %s %s %s in 2016.",p->verb,p->particle,p->object);snprintf(q,sizeof q,"When did Mira %s %s?",p->query,p->object);C(body,q,"2016");}
 C("Mira, a skilled technician, repaired the clock.","What did the skilled technician fix?","the clock");
 C("Mira, a skilled technician, repaired the clock.","Who fixed the clock?","Mira");
 C("The crew transported the parcel from Oslo to Bergen by train on Monday.","Where did the crew carry the parcel from?","Oslo");
 C("The crew transported the parcel from Oslo to Bergen by train on Monday.","Where did the crew carry the parcel to?","Bergen");
 C("The crew transported the parcel from Oslo to Bergen by train on Monday.","When did the crew carry the parcel?","Monday");
 C("The crew transported the parcel from Oslo to Bergen by train on Monday.","How did the crew carry the parcel?","train");
 C("Mira arrived in Oslo on Tuesday.","When did Mira reach Oslo?","Tuesday");
 C("Mira reached the city of Oslo by train.","Where did Mira arrive?","the city of Oslo");
 C("Mira paid 40 dollars for the shoes.","How much did Mira pay?","40 dollars");
 C("Mira lived in Oslo for three years.","How long did Mira live in Oslo?","three years");
 C("Mira wrote the article in May.","When did Mira author the article?","May");
 C("Mira bought the clock because she needed a gift.","Why did Mira purchase the clock?","she needed a gift");
 /* Independent explicit nominal relation families. */
 struct Property{const char*label,*value,*entity;} properties[]={
 {"color","red","the house"},{"colour","blue","the cabinet"},{"color","purple","the jacket"},{"shape","triangular","the sign"},{"shape","rectangular","the frame"},{"shape","oval","the mirror"},{"material","bronze","the statue"},{"material","silk","the scarf"},{"material","marble","the floor"},{"size","tiny","the figure"},{"size","large","the box"},{"size","compact","the device"},{"profession","an engineer","Nora"},{"occupation","a scientist","Mira"},{"job","a pharmacist","Inez"},{"nationality","Japanese","Mira"},{"nationality","Brazilian","Nora"},{"nationality","Canadian","Lina"},{"feeling","happy","Nora"},{"emotion","worried","Mira"},{"mood","calm","Lina"},{"condition","broken","the clock"},{"state","intact","the cabinet"},{"condition","clean","the blanket"},{"taste","sweet","the mango"},{"taste","sour","the lemonade"},{"taste","bitter","the tea"}
 };for(size_t j=0;j<sizeof properties/sizeof*properties;j++){const struct Property*p=properties+j;char body[256],q[256];const char*val=p->value;if(!strncmp(val,"a ",2))val+=2;else if(!strncmp(val,"an ",3))val+=3;
 snprintf(body,sizeof body,"%s was %s.",p->entity,p->value);snprintf(q,sizeof q,"What %s was %s?",p->label,p->entity);C(body,q,val);
 snprintf(body,sizeof body,"The %s of %s was %s.",p->label,p->entity,p->value);C(body,q,p->value);
 snprintf(q,sizeof q,"What was the %s of %s?",p->label,p->entity);C(body,q,p->value);
 }
 const char*relations[]={"father","mother","brother","sister","son","daughter","husband","wife","spouse","grandfather","grandmother","uncle","aunt","cousin","nephew","niece","friend","neighbor","teacher","mentor","supervisor","leader","owner","founder","author","designer","employer"};
 for(size_t j=0;j<sizeof relations/sizeof*relations;j++){char body[256],q[256];snprintf(body,sizeof body,"Mira's %s was Olin.",relations[j]);snprintf(q,sizeof q,"Who was Mira's %s?",relations[j]);C(body,q,"Olin");snprintf(body,sizeof body,"Olin was Mira's %s.",relations[j]);C(body,q,"Olin");snprintf(body,sizeof body,"Mira's %s, Olin, arrived yesterday.",relations[j]);C(body,q,"Olin");}
 C("Mira's red bicycle was kept in the garage.","What color was Mira's bicycle?","red");
 C("Mira's bicycle was blue.","Whose bicycle was blue?","Mira");
 C("The bicycle belonged to Mira.","Who was the owner of the bicycle?","Mira");
 C("The table was made of wood.","What was the table made of?","wood");
 C("The craft was called Aurora.","What was the craft called?","Aurora");
 C("Mira was 26 years old.","How old was Mira?","26");
 C("The tower was 80 meters tall.","How tall was the tower?","80 meters");
 C("The box was five kilograms.","How heavy was the box?","five kilograms");
 C("Mira felt relieved.","How did Mira feel?","relieved");
 C("Nora, a Canadian engineer, arrived early.","What nationality was Nora?","Canadian");
 C("Nora, a Canadian engineer, arrived early.","What was Nora's profession?","engineer");
 C("Mira's bicycle was not red.","What color was Mira's bicycle?",NULL);
 C("Mira's bicycle was blue.","What color was Lina's bicycle?",NULL);
 C("Mira owns the red bicycle.","What color was Lina's bicycle?",NULL);
 check("Mira's bicycle was blue. Mira's bicycle was green.","What color was Mira's bicycle?","blue",false,true,NULL);
 C("Nora said \"Mira bought a pen. Mira bought a clock. Nora left.\"","What did Mira buy?",NULL);
 /* Relative subject/object gaps with independently observed main events. */
 for(size_t j=0;j<20;j++){char body[300],q[256];const struct Pair*p=pairs+j;
 snprintf(body,sizeof body,"Mira, who %s %s, visited the city of Paris.",p->past,p->obj);snprintf(q,sizeof q,"What did Mira %s?",p->question);C(body,q,p->obj);C(body,"Where did Mira visit?","the city of Paris");
 snprintf(body,sizeof body,"The artist who %s %s was Mira.",p->past,p->obj);snprintf(q,sizeof q,"Who %s %s?",p->past,p->obj);C(body,q,"Mira");
 }
 C("The clock that Mira purchased won an award.","What did Mira buy?","The clock");
 C("The book that Mira wrote won a prize.","What won a prize?","The book");
 C("The mural, which was restored by Hana, won an award.","Who restored the mural?","Hana");
 C("Mira, who did not purchase the clock, visited Paris.","What did Mira purchase?",NULL);
 P("Mira, who did not purchase the clock, visited Paris.","Did Mira buy the clock?","反証");
 C("Mira claimed that Nora purchased the clock.","What did Nora buy?",NULL);
 C("Mira mentioned that Nora painted the mural.","Who painted the mural?",NULL);
 P("Mira bought a large red bicycle.","Did Mira buy a bicycle?","一致");
 C("Mira bought a toy bicycle.","Did Mira buy a bicycle?",NULL);
 C("Mira did not buy a red bicycle.","Did Mira buy a bicycle?",NULL);
 C("Mira's brother repaired the clock.","What did the brother of Mira fix?","the clock");
 C("Mira was standing near a red car.","What color was Mira?",NULL);
 /* Ordinary entry regressions: source questions are not assertions, and
  * an ongoing action does not entail completed achievement. */
 C("Mira was reaching the village.","Did Mira arrive at the village?",NULL);
 C("Mira was reaching the village.","Where did Mira arrive?",NULL);
 P("Mira was reaching the village.","Was Mira arriving at the village?","一致");
 C("Mira is building the house.","Did Mira construct the house?",NULL);
 C("Mira was buying the bicycle.","Did Mira purchase the bicycle?",NULL);
 C("Mira was repairing the clock.","What did Mira fix?",NULL);
 C("Mira was destroying the building.","Did Mira demolish the building?",NULL);
 C("Mira was finishing the report.","Did Mira complete the report?",NULL);
 C("Mira was not repairing the clock.","Did Mira repair the clock?",NULL);
 P("Mira was repairing the clock.","Was Mira repairing the clock?","一致");
 C("Mira was repairing the clock.","What was Mira doing?","was repairing the clock");
 C("Neri's color is violet?","What is Neri's color?",NULL);
 C("Neri purchased the clock?","What did Neri buy?",NULL);
 C("Neri's father was Olin?","Who was Neri's father?",NULL);
 C("Neri, the author of the book, arrived?","Who authored the book?",NULL);
 C("The mural was restored by Neri?","Who restored the mural?",NULL);
 C("Neri's discovery of the tunnel?","What did Neri discover?",NULL);
 C("Neri's color is violet? Neri's color is blue.","What is Neri's color?","blue");
 C("Neri bought the clock? Lina bought the chair.","What did Lina buy?","the chair");
 C("Neri bought the clock? Neri bought the chair.","What did Neri buy?","the chair");
 /* Restricted WH classes: a name or a generic case role cannot prove
  * a flower, profession, city, country, or other requested type. */
 C("Rose inspected a valve.","Which flower inspected a valve?",NULL);
 C("Rose inspected a valve.","What flower inspected a valve?",NULL);
 C("Rose inspected a valve.","Which engineer inspected a valve?",NULL);
 C("The engineer inspected a valve.","Which engineer inspected a valve?","The engineer");
 C("The engineer inspected a valve.","Which person inspected a valve?","The engineer");
 C("Rose, an engineer, inspected a valve.","Which engineer inspected a valve?","Rose");
 C("Rose, a doctor, inspected a valve.","Which engineer inspected a valve?",NULL);
 C("Nora purchased a vase.","Which flower did Nora purchase?",NULL);
 C("Nora purchased the red flower.","Which flower did Nora purchase?","the red flower");
 C("Nora purchased the red flower.","Which blue flower did Nora purchase?",NULL);
 C("Nora purchased the red flower.","Which red flower did Nora purchase?","the red flower");
 C("Nora purchased the toy flower.","Which flower did Nora purchase?",NULL);
 C("Nora visited Oslo.","Which city did Nora visit?",NULL);
 C("Nora visited the city of Oslo.","Which city did Nora visit?","the city of Oslo");
 C("Nora visited the city of Oslo.","Which country did Nora visit?",NULL);
 C("Nora visited the museum.","Which city did Nora visit?",NULL);
 C("Nora visited the museum.","Which place did Nora visit?","the museum");
 C("Nora bought a vase in 2019.","Which year did Nora purchase a vase?","2019");
 C("Nora bought a vase in March.","Which year did Nora purchase a vase?",NULL);
 C("Nora bought a vase in March.","Which month did Nora purchase a vase?","March");
 C("Nora bought a vase in 2019.","Which month did Nora purchase a vase?",NULL);
 C("The flower was purchased by Nora.","Which flower did Nora purchase?","The flower");
 C("The vase was purchased by Nora.","Which flower did Nora purchase?",NULL);
 C("Rose inspected a valve.","Who inspected a valve?","Rose");
 C("Nora purchased the vase.","What did Nora purchase?","the vase");
 /* Spatial roles: direct target type, direction, and independent location. */
 C("Mira visited a nurse.","Where did Mira visit?",NULL);
 C("Mira visited the station.","Where did Mira visit?","the station");
 C("Mira visited Paris.","Where did Mira visit?",NULL);
 C("Mira visited the city of Paris.","Where did Mira visit?","the city of Paris");
 C("Mira visited a nurse in Paris.","Where did Mira visit?","Paris");
 C("Mira visited a nurse.","Who did Mira visit?","a nurse");
 C("Mira reached an agreement.","Where did Mira arrive?",NULL);
 C("Mira reached the station.","Where did Mira arrive?","the station");
 C("Mira reached Nora.","Where did Mira arrive?",NULL);
 C("Mira entered the competition.","Where did Mira enter?",NULL);
 C("Mira traveled to a nurse.","Where did Mira travel to?",NULL);
 C("Mira got a parcel from the nurse.","Where did Mira get a parcel from?",NULL);
 C("Mira traveled from Paris to Rome.","Where did Mira travel from?","Paris");
 C("Mira traveled from Paris to Rome.","Where did Mira travel to?","Rome");
 C("Mira traveled from Paris.","Where did Mira travel to?",NULL);
 C("Mira traveled to Rome.","Where did Mira travel from?",NULL);
 C("Mira traveled to Rome in Italy.","Where did Mira travel?",NULL);
 C("Mira traveled to Rome in Italy.","Where did Mira travel to?","Rome");
 C("Mira hid a key under the pillow.","Where did Mira conceal a key?","the pillow");
 C("Mira purchased a clock in 2019.","Where did Mira purchase a clock?",NULL);
 /* Pronoun equality does not establish entity identity, including in polar queries. */
 C("The gardener repaired a fence. He washed the car. He purchased a compass. The teacher walked home.","Did he buy a compass?",NULL);
 C("The gardener repaired a fence. He met a doctor. He purchased a compass.","Did he buy a compass?",NULL);
 C("Nora washed her car.","Did Nora wash her car?",NULL);
 C("Nora bought it.","Did Nora buy it?",NULL);
 C("She bought a compass.","What did she buy?",NULL);
 C("Nora bought a compass.","Did she buy a compass?",NULL);
 C("Nora gave a compass to him.","Did Nora give a compass to him?",NULL);
 P("Nora bought a compass.","Did Nora buy a compass?","一致");
 /* Independent generated transformations: each distinct finite event
  * remains queryable, with its actor and object, across three or four
  * coordinated clauses. No official data used. */
 for(size_t j=0;j<20;j++){
  const struct Pair*p=pairs+j;
  char body[700],q[256];
  snprintf(body,sizeof body,"Mira repaired the clock and Nora %s %s and Lina wrote a report.",p->past,p->obj);
  snprintf(q,sizeof q,"What did Nora %s?",p->question);C(body,q,p->obj);
  snprintf(q,sizeof q,"Who %s %s?",p->past,p->obj);C(body,q,"Nora");
  C(body,"What did Lina write?","a report");
  P(body,"Did Mira repair the clock?","一致");
  snprintf(body,sizeof body,"Nora inspected a valve and %s %s and wrote a report.",p->past,p->obj);
  snprintf(q,sizeof q,"What did Nora %s?",p->question);
  if(strcmp(p->question,"write")){C(body,q,p->obj);C(body,"What did Nora write?","a report");}
 }
 C("Mira inspected the valve and Nora repaired the clock and Lina closed the door and Olin wrote a report.","What did Olin write?","a report");
 C("Mira inspected the valve and repaired the clock and closed the door.","What did Mira close?","the door");
 C("Mira did not inspect the valve and Nora repaired the clock and Lina wrote a report.","What did Mira inspect?",NULL);
 P("Mira did not inspect the valve and Nora repaired the clock and Lina wrote a report.","Did Mira inspect the valve?","反証");
 C("Mira inspected the valve and Nora repaired the clock or Lina wrote a report.","What did Lina write?",NULL);
 /* Shared actor, explicit actor and a noun phrase are separate alternatives.
  * The final action is never inferred from a noun homograph. */
 static const struct{const char*body,*question,*answer;} coord_cases[]={
  {"Nora inspected a valve and repaired a clock and wrote a report.","What did Nora write?","a report"},
  {"Nora inspected a valve and repaired a clock and wrote a report.","Who wrote a report?","Nora"},
  {"Nora inspected a valve and repaired a clock and wrote a report.","What did Nora repair?","a clock"},
  {"Nora inspected a valve and repaired a clock and wrote a report.","What did Nora inspect?","a valve"},
  {"Nora inspected a valve and repaired a clock and wrote a report.","What did Lina write?",NULL},
  {"Nora inspected a valve, repaired a clock, and wrote a report.","What did Nora write?","a report"},
  {"Nora inspected a valve, repaired a clock and wrote a report.","What did Nora repair?","a clock"},
  {"Nora inspected a valve, Mira repaired a clock, and Lina wrote a report.","Who wrote a report?","Lina"},
  {"Nora inspected a valve, Mira repaired a clock, and Lina wrote a report.","What did Nora write?",NULL},
  {"Nora inspected a valve, Mira repaired a clock, and Lina wrote a report.","What did Mira repair?","a clock"},
  {"Nora inspected a valve and Mira repaired a clock and Lina wrote a report.","What did Mira write?",NULL},
  {"Nora inspected a valve and Mira repaired a clock and Lina wrote a report.","What did Lina repair?",NULL},
  {"Nora inspected a valve and Rose repaired a clock and Lina wrote a report.","Who repaired a clock?","Rose"},
  {"Nora inspected a valve and Mira repaired a clock and wrote a report.","Who wrote a report?","Mira"},
  {"Nora inspected a valve and Mira repaired a clock and wrote a report.","What did Nora write?",NULL},
  {"Nora inspected a valve and Mira repaired a clock and wrote a report.","What did Mira write?","a report"}
 };
 for(size_t j=0;j<sizeof coord_cases/sizeof *coord_cases;j++)
  C(coord_cases[j].body,coord_cases[j].question,coord_cases[j].answer);
 static const struct{const char*words,*value;} nums[]={
  {"zero","0"},{"nine","9"},{"nineteen","19"},{"twenty-one","21"},{"thirty five","35"},
  {"ninety-nine","99"},{"one hundred","100"},{"two hundred and six","206"},
  {"three hundred forty two","342"},{"one thousand","1000"},{"one thousand and seven","1007"},
  {"twelve thousand five hundred","12500"},{"one million two thousand three","1002003"},
  {"a hundred","100"},{"a thousand","1000"},{"a million","1000000"},{"a billion","1000000000"},
  {"two billion three million four thousand five","2003004005"},
  {"1,234","1234"},{"12,345,678","12345678"},{"999,999","999999"},
  {"1,23",NULL},{"12,345,67",NULL},{"1.234",NULL},{"12 345",NULL},{"0,123",NULL},
  {"one thousand two billion",NULL},{"a hundred and",NULL},{"three hundred and zero",NULL},
  {"one two",NULL},{"twenty hundred",NULL},{"one thousand two million",NULL},
  {"one hundred and",NULL},{"about five",NULL},{"three or four",NULL}
 };
 for(size_t j=0;j<sizeof nums/sizeof *nums;j++){
  char b[300];
  snprintf(b,sizeof b,"Mira purchased %s notebooks.",nums[j].words);
  C(b,"How many notebooks did Mira buy?",nums[j].value);
  snprintf(b,sizeof b,"Mira purchased %s red notebooks.",nums[j].words);
  C(b,"How many red notebooks did Mira buy?",nums[j].value);
  C(b,"How many blue notebooks did Mira buy?",NULL);
  C(b,"How many red notebooks did Nora buy?",NULL);
 }
 /* 独立射影の正準値と通常入口の優先根拠は別の契約。
  * 単純な数詞・数字は正準化できても合成値の優先資格を持たない。 */
 static const struct{const char*words,*canonical,*priority;} ownership[]={
  {"zero","0",NULL},{"one","1",NULL},{"two","2",NULL},{"three","3",NULL},
  {"four","4",NULL},{"five","5",NULL},{"six","6",NULL},{"seven","7",NULL},
  {"eight","8",NULL},{"nine","9",NULL},{"ten","10",NULL},{"eleven","11",NULL},
  {"twelve","12",NULL},{"thirteen","13",NULL},{"fourteen","14",NULL},
  {"fifteen","15",NULL},{"sixteen","16",NULL},{"seventeen","17",NULL},
  {"eighteen","18",NULL},{"nineteen","19",NULL},{"twenty","20",NULL},
  {"thirty","30",NULL},{"forty","40",NULL},{"fifty","50",NULL},
  {"sixty","60",NULL},{"seventy","70",NULL},{"eighty","80",NULL},{"ninety","90",NULL},
  {"0","0",NULL},{"8","8",NULL},{"206","206",NULL},{"12345","12345",NULL},
  {"twenty-one","21","21"},{"thirty five","35","35"},{"ninety-nine","99","99"},
  {"two hundred and six","206","206"},{"a hundred","100","100"},
  {"twelve thousand five hundred","12500","12500"},{"one million two thousand three","1002003","1002003"},
  {"1,234","1234","1234"},{"12,345,678","12345678","12345678"},
  {"1,23",NULL,NULL},{"12 345",NULL,NULL},{"one two",NULL,NULL},
  {"three or four",NULL,NULL},{"about five",NULL,NULL}
 };
 for(size_t j=0;j<sizeof ownership/sizeof *ownership;j++){
  char b[300];snprintf(b,sizeof b,"Mira purchased %s red notebooks.",ownership[j].words);
  C(b,"How many red notebooks did Mira buy?",ownership[j].canonical);
  G(b,"How many red notebooks did Mira buy?",ownership[j].priority);
  G(b,"How many blue notebooks did Mira buy?",NULL);
  G(b,"How many red notebooks did Nora buy?",NULL);
 }
 G("Mira purchased a hundred notebooks. Mira purchased 100 notebooks.","How many notebooks did Mira buy?","100");
 G("Mira purchased 100 notebooks. Mira purchased a hundred notebooks.","How many notebooks did Mira buy?","100");
 check_mode("Mira purchased a hundred notebooks. Mira purchased 101 notebooks.","How many notebooks did Mira buy?","100",false,true,NULL,true);
 G("Mira inspected a valve and repaired a clock and wrote a report.","What did Mira write?","a report");
 printf("u_event %u/%u 独立根拠射影・正否・不成立 (predicate adapters %zu)\n",passed,total,ue_lexicon_count);return passed==total?0:1;
}
