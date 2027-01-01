/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_u_discourse_private.h"
#include <assert.h>
static size_t total,failures;
static void verify(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,const char*expected,bool p,bool c){
 Evidence e={0};bool polar=false,recognized=false,conflict=false;
 bool ok=reading_u_discourse_status(k,b,i,q,&e,&polar,&recognized,&conflict);
 bool pass=ok&&conflict==c&&recognized==(expected||c)&&polar==p&&
    (expected?e.n==1&&hm_same(expected,e.e[0].value)&&hm_source_valid(b,e.e[0].document):!e.n);
 total++;if(!pass){failures++;printf("FAIL %zu [%s] <%s> actual <%s>, expected <%s> (r=%d p=%d c=%d)\n",
  total,b,q,e.n?e.e[0].value:"",expected?expected:"",recognized,polar,conflict);}
 evidence_free(&e);
}
static void prior(ReadIndex*i,const char*q,const char*a,const char*proof){
 *i=(ReadIndex){0};i->accepted.complete=true;i->recent_question=chat_dup(q);i->recent_answer=chat_dup(a);
 assert(result_add_source_answer(&i->accepted,q,a,"synthetic independent text",proof));
}
typedef struct{const char*left,*right,*q;} Pair;
/* Metamorphic independent combinations: a change of surface connector
 * leaves a relation's direction intact; changing the request's anchor or
 * removing the connector cannot preserve the proved answer. */
int main(void){
 Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
 const Pair pairs[]={
 {"The workshop lost power","The mechanic stopped the drill","Why did the mechanic stop the drill?"},
 {"The rain flooded the crossing","The driver avoided the crossing","Why did the driver avoid the crossing?"},
 {"The window broke","Kira repaired the window","Why did Kira repair the window?"},
 {"The battery failed","The technician replaced the battery","Why did the technician replace the battery?"},
 {"A storm struck the village","The inhabitants left the village","Why did the inhabitants leave the village?"},
 {"The baker heated the oven","The bread rose","Why did the bread rise?"},
 {"Mara lost the key","Mara opened the spare box","Why did Mara open the spare box?"},
 {"The river froze","The ferry stopped operating","Why did the ferry stop operating?"}
 };
 const char*effect[]={"As a result, ","Consequently, ","For this reason, ","Therefore, ","Hence, ","As a consequence, ","Because of this, ","Thus, "};
 const char*reason[]={"This was because ","This is because ","That was because ","The reason was that "};
 for(size_t a=0;a<sizeof pairs/sizeof *pairs;a++)for(size_t j=0;j<sizeof effect/sizeof *effect;j++){
  char b[1024],q[1024];
  snprintf(b,sizeof b,"%s. %s%s.",pairs[a].left,effect[j],pairs[a].right);
  snprintf(q,sizeof q,"What happened as a result of %s?",pairs[a].left);
  verify(&k,b,NULL,q,pairs[a].right,false,false);
  snprintf(q,sizeof q,"What was the reason for %s?",pairs[a].right);
  verify(&k,b,NULL,q,pairs[a].left,false,false);
  snprintf(q,sizeof q,"What happened as a result of %s?",pairs[a].right);
  verify(&k,b,NULL,q,NULL,false,false);
  /* An unrelated frame appended cannot become the causal premise. */
  strncat(b," Leto bought a hammer.",sizeof b-strlen(b)-1);
  snprintf(q,sizeof q,"What happened as a result of %s?",pairs[a].left);
  verify(&k,b,NULL,q,pairs[a].right,false,false);
 }
 for(size_t a=0;a<sizeof pairs/sizeof *pairs;a++)for(size_t j=0;j<sizeof reason/sizeof *reason;j++){
  char b[1024],q[1024];snprintf(b,sizeof b,"%s. %s%s.",pairs[a].right,reason[j],pairs[a].left);
  snprintf(q,sizeof q,"What caused %s?",pairs[a].right);verify(&k,b,NULL,q,pairs[a].left,false,false);
  snprintf(q,sizeof q,"What happened as a result of %s?",pairs[a].left);verify(&k,b,NULL,q,pairs[a].right,false,false);
 }
 const char*after[]={"Then, ","After that, ","Subsequently, ","Afterward, ","Later, ","Next, ","Thereafter, "};
 const char*before[]={"Before that, ","Prior to that, ","Earlier, ","Previously, "};
 for(size_t a=0;a<sizeof pairs/sizeof *pairs;a++){
  for(size_t j=0;j<sizeof after/sizeof *after;j++){
   char b[1024],q[1024];
   snprintf(b,sizeof b,"%s. %s%s.",pairs[a].left,after[j],pairs[a].right);
   snprintf(q,sizeof q,"What happened after %s?",pairs[a].left);verify(&k,b,NULL,q,pairs[a].right,false,false);
   snprintf(q,sizeof q,"What happened before %s?",pairs[a].right);verify(&k,b,NULL,q,pairs[a].left,false,false);
   verify(&k,b,NULL,"What happened next?",NULL,false,false);
  }
  for(size_t j=0;j<sizeof before/sizeof *before;j++){
   char b[1024],q[1024];snprintf(b,sizeof b,"%s. %s%s.",pairs[a].right,before[j],pairs[a].left);
   snprintf(q,sizeof q,"What happened before %s?",pairs[a].right);verify(&k,b,NULL,q,pairs[a].left,false,false);
   snprintf(q,sizeof q,"What happened after %s?",pairs[a].left);verify(&k,b,NULL,q,pairs[a].right,false,false);
  }
 }
 typedef struct{const char*mark,*question,*answer;} Rel;
 const Rel relationships[]={
  {"Instead, ","What happened instead?","Mara installed a wooden door"},
  {"In fact, ","What actually happened?","Mara installed a wooden door"},
  {"On the contrary, ","What really happened?","Mara installed a wooden door"},
  {"In contrast, ","What was the contrast?","Mara installed a wooden door"},
  {"On the other hand, ","What happened in contrast?","Mara installed a wooden door"},
  {"In other words, ","What does that mean?","Mara installed a wooden door"},
  {"Put differently, ","How was that restated?","Mara installed a wooden door"},
  {"For example, ","What example was given?","Mara installed a wooden door"},
  {"For instance, ","What was the example?","Mara installed a wooden door"},
  {"In addition, ","What else was mentioned?","Mara installed a wooden door"},
  {"Furthermore, ","What was added?","Mara installed a wooden door"},
  {"To that end, ","What was done to that end?","Mara installed a wooden door"},
  {"For that purpose, ","What was done for that purpose?","Mara installed a wooden door"},
  {"As a result, ","What happened as a result?","Mara installed a wooden door"},
  {"Therefore, ","What was the consequence?","Mara installed a wooden door"},
  {"This was because ","Why?","Mara installed a wooden door"},
  {"Then, ","What happened next?","Mara installed a wooden door"},
  {"Before that, ","What happened previously?","Mara installed a wooden door"}
 };
 for(size_t j=0;j<sizeof relationships/sizeof *relationships;j++){
  char b[1024];snprintf(b,sizeof b,"Mara sold a gate. %s%s.",relationships[j].mark,relationships[j].answer);
  ReadIndex i={0};prior(&i,"What did Mara sell?","a gate","Mara sold a gate.");
  verify(&k,b,&i,relationships[j].question,relationships[j].answer,false,false);
  verify(&k,b,NULL,relationships[j].question,NULL,false,false);
  verify(&k,b,&i,"Which sentence supports your answer?","Mara sold a gate.",false,false);
  /* Stale or fabricated proof cannot create an event. */
  free(i.recent_answer);i.recent_answer=chat_dup("a bridge");
  verify(&k,b,&i,relationships[j].question,NULL,false,false);
  reading_index_free(&i);
 }
 const char*initial[]={"At first, ","Initially, ","At the beginning, ","To begin with, "};
 const char*last[]={"Finally, ","In the end, ","Ultimately, "};
 for(size_t a=0;a<sizeof initial/sizeof *initial;a++)for(size_t z=0;z<sizeof last/sizeof *last;z++){
  char b[1024];snprintf(b,sizeof b,"%sKira inspected the pipe. Then, Kira ordered a new valve. %sKira replaced the valve.",initial[a],last[z]);
  verify(&k,b,NULL,"What happened initially?","Kira inspected the pipe",false,false);
  verify(&k,b,NULL,"What happened in the end?","Kira replaced the valve",false,false);
 }
 const char*former[]={"Formerly, ","In the past, "};
 const char*current[]={"Now, ","Currently, ","At present, ","Nowadays, "};
 for(size_t a=0;a<sizeof former/sizeof *former;a++)for(size_t z=0;z<sizeof current/sizeof *current;z++){
  char b[1024];snprintf(b,sizeof b,"%sMara worked in a bakery. %sMara works in a library.",former[a],current[z]);
  verify(&k,b,NULL,"What was the former state?","Mara worked in a bakery",false,false);
  verify(&k,b,NULL,"What is the current state?","Mara works in a library",false,false);
 }
 typedef struct{const char*b,*q,*a;} Case;
 const Case multilingual[]={
 {"El motor falló. Por lo tanto, Ana cerró la puerta.","¿Qué ocurrió como resultado de El motor falló?","Ana cerró la puerta"},
 {"El motor falló. Después, Ana cerró la puerta.","¿Qué pasó después de El motor falló?","Ana cerró la puerta"},
 {"El motor falló. Después, Ana cerró la puerta.","¿Qué pasó antes de Ana cerró la puerta?","El motor falló"},
 {"Al principio, Ana compró un cable. Finalmente, Ana instaló el cable.","¿Qué ocurrió finalmente?","Ana instaló el cable"},
 {"Le moteur est tombé en panne. Ensuite, Ana a fermé la porte.","Que s'est-il passé après Le moteur est tombé en panne ?","Ana a fermé la porte"},
 {"Le moteur est tombé en panne. Ensuite, Ana a fermé la porte.","Que s'est-il passé avant Ana a fermé la porte ?","Le moteur est tombé en panne"},
 {"Au début, Ana a acheté un câble. Finalement, Ana a installé le câble.","Que s'est-il passé finalement ?","Ana a installé le câble"},
 {"Zunächst kaufte Ana ein Kabel. Schließlich installierte Ana das Kabel.","Was geschah schließlich?","installierte Ana das Kabel"},
 {"最初、装置を確認した。当初、制御盤を調べた。最終的に、電源を復旧した。","最後に何が起きた？","電源を復旧した"}
 };
 for(size_t j=0;j<sizeof multilingual/sizeof *multilingual;j++)verify(&k,multilingual[j].b,NULL,multilingual[j].q,multilingual[j].a,false,false);
 /* Explicit source-world qualifiers, duplicate anchors, paragraphs, and
    absent premises must not yield adjacency hallucinations. */
 const Case blockers[]={
 {"The motor failed. Ana left.","What happened as a result of The motor failed?",NULL},
 {"The motor failed. If Ana leaves, the door closes.","What happened as a result of The motor failed?",NULL},
 {"The motor failed. As a result, Ana might leave.","What happened as a result of The motor failed?",NULL},
 {"The motor failed. As a result, Ana said the door closed.","What happened as a result of The motor failed?",NULL},
 {"The motor failed? As a result, Ana left.","What happened as a result of The motor failed?",NULL},
 {"The motor failed.\n\nAs a result, Ana left.","What happened as a result of The motor failed?",NULL},
 {"The motor failed. As a result, Ana left. The motor failed.","What happened as a result of The motor failed?",NULL},
 {"First, Mara worked in a bakery.","What happened at first?",NULL},
 {"Formerly, Mara worked in a bakery. Now, Juno works in a library.","What is the current state?",NULL},
 {"The motor failed. As a result, Ana left.","What happened as a result of The engine failed?",NULL},
 {"The motor failed. Afterward, Ana left.","What happened as a result of The motor failed?",NULL},
 {"The motor failed. As a result, Ana left.","What happened after The motor failed?",NULL},
 {"The motor failed. As a result, Ana left or Neri left.","What happened as a result of The motor failed?",NULL}
 };
 for(size_t j=0;j<sizeof blockers/sizeof *blockers;j++)verify(&k,blockers[j].b,NULL,blockers[j].q,NULL,false,false);
 /* Strong source role parsing, including direct causal question and
 * composition via alias chain. */
 verify(&k,"The motor failed. Therefore, Mara left the workshop.",NULL,"Why did Mara leave the workshop?","The motor failed",false,false);
 verify(&k,"Mara is also known as Leto. Leto lives in Paris.",NULL,"Where does Mara live?","in Paris",false,false);
 verify(&k,"Mara is also known as Leto. Leto is also called Siri. Siri lives in Rome.",NULL,"Where does Mara live?","in Rome",false,false);
 verify(&k,"Mara is also known as Leto. Leto lives in Paris. Mara lives in Rome.",NULL,"Where does Mara live?",NULL,false,true);
 verify(&k,"Mara is also known as Leto. Leto is also called Siri. Siri lives in Rome.",NULL,"Where does Neri live?",NULL,false,false);
 ReadIndex i={0};prior(&i,"What did Mara buy?","a lamp","Mara bought a lamp.");
 verify(&k,"Mara bought a lamp. Then, Mara visited Paris.",&i,"What did Mara visit next?","Paris",false,false);
 verify(&k,"Mara bought a lamp. Then, Mara repaired a kettle.",&i,"What did Mara repair next?","a kettle",false,false);
 verify(&k,"Mara bought a lamp. In fact, Mara repaired a kettle.",&i,"What did Mara actually repair?","a kettle",false,false);
 verify(&k,"Mara bought a lamp. In fact, Mara repaired a kettle.",&i,"What did Mara repair actually?","a kettle",false,false);
 reading_index_free(&i);

 /* Explicit graph paths, interval count, inverse order, and condition
  * firing under independently observed positive/negative premises. */
 const char*path="The motor failed. As a result, the rotor stopped. Consequently, the machine shut down. Therefore, the operator evacuated the room.";
 verify(&k,path,NULL,"What was the final consequence of The motor failed?","the operator evacuated the room",false,false);
 verify(&k,path,NULL,"What was the original cause of the operator evacuated the room?","The motor failed",false,false);
 verify(&k,path,NULL,"What ultimately happened because of the rotor stopped?","the operator evacuated the room",false,false);
 verify(&k,path,NULL,"What was the original cause of the rotor stopped?",NULL,false,false);
 verify(&k,path,NULL,"What happened two steps after The motor failed?",NULL,false,false);
 const char*order="Initially, Mara inspected a pipe. Next, Mara installed a gasket. Later, Mara tested a valve. Finally, Mara closed the cabinet.";
 verify(&k,order,NULL,"What ultimately happened after Mara inspected a pipe?","Mara closed the cabinet",false,false);
 verify(&k,order,NULL,"What was the first event before Mara closed the cabinet?","Mara inspected a pipe",false,false);
 verify(&k,order,NULL,"What happened between Mara inspected a pipe and Mara closed the cabinet?","Mara installed a gasket; Mara tested a valve",false,false);
 verify(&k,order,NULL,"What happened between Mara closed the cabinet and Mara inspected a pipe?","Mara installed a gasket; Mara tested a valve",false,false);
 verify(&k,order,NULL,"How many events are described between Mara inspected a pipe and Mara closed the cabinet?","2",false,false);
 verify(&k,order,NULL,"How many events happened between Mara installed a gasket and Mara tested a valve?","0",false,false);
 verify(&k,order,NULL,"Which happened first, Mara tested a valve or Mara installed a gasket?","Mara installed a gasket",false,false);
 verify(&k,order,NULL,"Which happened last, Mara tested a valve or Mara installed a gasket?","Mara tested a valve",false,false);
 verify(&k,order,NULL,"Did Mara inspected a pipe happen before Mara closed the cabinet?","一致",true,false);
 verify(&k,order,NULL,"Did Mara inspected a pipe happen after Mara closed the cabinet?","矛盾",true,false);
 verify(&k,order,NULL,"What happened two steps after Mara inspected a pipe?","Mara tested a valve",false,false);
 verify(&k,order,NULL,"What happened 2 steps before Mara closed the cabinet?","Mara installed a gasket",false,false);
 verify(&k,order,NULL,"What happened 7 steps after Mara inspected a pipe?",NULL,false,false);
 const char*backward="Mara closed a valve. Before that, Mara tightened a bolt. Earlier, Mara cleaned a pipe.";
 verify(&k,backward,NULL,"What ultimately happened after Mara cleaned a pipe?","Mara closed a valve",false,false);
 verify(&k,backward,NULL,"What was the first event before Mara closed a valve?","Mara cleaned a pipe",false,false);
 verify(&k,backward,NULL,"What happened between Mara cleaned a pipe and Mara closed a valve?","Mara tightened a bolt",false,false);
 verify(&k,"The motor failed. Therefore, the rotor stopped. This was because the fuse opened.",NULL,"What was the original cause of the rotor stopped?",NULL,false,true);
 verify(&k,"If the motor fails, the rotor stops. The motor fails.",NULL,"What follows from The motor fails?","the rotor stops",false,false);
 verify(&k,"If the motor fails, the rotor stops. If the rotor stops, the air cools. The motor fails.",NULL,"What ultimately follows from The motor fails?","the air cools",false,false);
 verify(&k,"If the motor fails, the rotor stops. If the rotor stops, the air cools. The motor fails.",NULL,"What follows from The motor fails?","the rotor stops",false,false);
 verify(&k,"If the motor fails, the rotor stops. The motor does not fail.",NULL,"What follows from The motor fails?",NULL,false,false);
 verify(&k,"If the motor fails, the rotor stops. The motor fails. The motor does not fail.",NULL,"What follows from The motor fails?",NULL,false,true);
 verify(&k,"If the motor fails, the rotor stops. The motor fails. The rotor does not stop.",NULL,"What follows from The motor fails?",NULL,false,true);
 verify(&k,"If the valve is not open, the pipe is blocked. The valve is not open.",NULL,"What follows from The valve is not open?","the pipe is blocked",false,false);
 verify(&k,"If the valve is not open, the pipe is blocked. The valve is open.",NULL,"What follows from The valve is not open?",NULL,false,false);
 verify(&k,"Only if the motor fails, the rotor stops. The motor fails.",NULL,"What follows from The motor fails?",NULL,false,false);
 verify(&k,"The motor fails. If the motor fails, the rotor stops or the fan stalls.",NULL,"What follows from The motor fails?",NULL,false,false);
 verify(&k,"If the motor fails, the rotor stops. The motor fails. If the motor fails, the fan stalls.",NULL,"What follows from The motor fails?",NULL,false,true);
 verify(&k,"Provided that the valve closes, the pressure rises. The valve closes.",NULL,"What can be concluded from The valve closes?","the pressure rises",false,false);
 verify(&k,"The gate was locked. Even so, the runner entered the yard.",NULL,"What happened despite The gate was locked?","the runner entered the yard",false,false);
 verify(&k,"The gate was locked. Nevertheless, the runner entered the yard.",NULL,"What happened in spite of The gate was locked?","the runner entered the yard",false,false);
 verify(&k,"The gate was locked. Despite this, the runner entered the yard.",NULL,"What happened as a result of The gate was locked?",NULL,false,false);
 verify(&k,"The motor failed. Therefore, Mara did not leave the workshop.",NULL,"Why did Mara not leave the workshop?","The motor failed",false,false);
 /* Adopted-person/thing/actor referent and another source event. */
 prior(&i,"Who repaired a lamp?","Mara","Mara repaired a lamp.");
 verify(&k,"Mara repaired a lamp. Mara worked in Paris.",&i,"Where did she work?","in Paris",false,false);
 verify(&k,"Mara repaired a lamp. Then, Mara worked in Paris.",&i,"Where did she work next?","in Paris",false,false);
 verify(&k,"Mara repaired a lamp. Mara worked in Paris. Mara worked in Rome.",&i,"Where did she work?",NULL,false,true);
 verify(&k,"Mara repaired a lamp. Neri worked in Paris.",&i,"Where did she work?",NULL,false,false);
 reading_index_free(&i);
 prior(&i,"What did Mara buy?","a lamp","Mara bought a lamp.");
 verify(&k,"Mara bought a lamp. The lamp was stored in the attic.",&i,"Where was it stored?","in the attic",false,false);
 verify(&k,"Mara bought a lamp. Mara lived in Paris.",&i,"Where did she live?","in Paris",false,false);
 verify(&k,"Mara bought a lamp. Mara sold the lamp.",&i,"Did she sell a lamp?","一致",true,false);
 reading_index_free(&i);
 prior(&i,"Who met Juno?","Mara","Mara met Juno.");
 verify(&k,"Mara met Juno. Mara worked in Paris. Juno worked in Rome.",&i,"Where did she work?",NULL,false,false);
 reading_index_free(&i);


 verify(&k,"Mara is also known as Leto. Juno is also called Leto. Juno lives in Paris.",NULL,"Where does Mara live?",NULL,false,false);
 verify(&k,"Mara is also known as Leto. Juno is also called Leto. Leto lives in Paris.",NULL,"Where does Mara live?",NULL,false,false);
 verify(&k,"Mara was the only mechanic. Mara repaired a lamp.",NULL,"What did the mechanic repair?","a lamp",false,false);
 verify(&k,"The sole mechanic was Mara. The mechanic repaired a lamp.",NULL,"What did Mara repair?","a lamp",false,false);
 verify(&k,"The only pilot of the vessel was Mara. Mara repaired a lamp.",NULL,"What did the pilot of the vessel repair?","a lamp",false,false);
 verify(&k,"The only pilot of the vessel was Mara. Mara repaired a lamp.",NULL,"What did the pilot repair?",NULL,false,false);
 verify(&k,"Mara was a mechanic. Mara repaired a lamp.",NULL,"What did the mechanic repair?",NULL,false,false);
 verify(&k,"Mara was the only mechanic. Juno was the sole mechanic. Mara repaired a lamp.",NULL,"What did the mechanic repair?",NULL,false,false);
 verify(&k,"Mara was the only mechanic. The mechanic repaired a lamp. Mara repaired a kettle.",NULL,"What did the mechanic repair?",NULL,false,true);
 const char*roles[]={"engineer","technician","mechanic","pilot","baker","doctor","carpenter"};
 const char*things[]={"a valve","a kettle","a lamp","an engine","a pipe","a cabinet"};
 const char*only[]={"only","sole","unique"};
 for(size_t a=0;a<sizeof roles/sizeof *roles;a++)for(size_t z=0;z<sizeof things/sizeof *things;z++)for(size_t t=0;t<sizeof only/sizeof *only;t++){
  char b[512],q[256];snprintf(b,sizeof b,"Mara was the %s %s. Mara repaired %s.",only[t],roles[a],things[z]);
  snprintf(q,sizeof q,"What did the %s repair?",roles[a]);verify(&k,b,NULL,q,things[z],false,false);
  snprintf(q,sizeof q,"What did the %s %s repair?",only[t],roles[a]);verify(&k,b,NULL,q,things[z],false,false);
 }

 /* Independent conjunctive rule families, operand removal, direction,
  * and paragraph separation. A chain counts rules, not proof lines. */
 const char *subjects[]={"valve","gate","relay","lever","switch","latch"};
 const char *outcomes[]={"the alarm sounds","the motor stops","the lamp lights","the fan turns"};
 for(size_t x=0;x<sizeof subjects/sizeof *subjects;x++)for(size_t y=0;y<sizeof outcomes/sizeof *outcomes;y++){
  char b[1024],q[256],first[128];
  snprintf(first,sizeof first,"The %s is open",subjects[x]);
  snprintf(q,sizeof q,"What follows from %s?",first);
  snprintf(b,sizeof b,"If %s and the circuit is closed, %s. %s. The circuit is closed.",first,outcomes[y],first);
  verify(&k,b,NULL,q,outcomes[y],false,false);
  snprintf(b,sizeof b,"If %s and the circuit is closed, %s. %s.",first,outcomes[y],first);
  verify(&k,b,NULL,q,NULL,false,false);
  snprintf(b,sizeof b,"If %s and the circuit is closed, %s. %s. The circuit is closed. The circuit is not closed.",first,outcomes[y],first);
  verify(&k,b,NULL,q,NULL,false,true);
  snprintf(b,sizeof b,"If %s and the circuit is closed, %s. %s.\n\nThe circuit is closed.",first,outcomes[y],first);
  verify(&k,b,NULL,q,NULL,false,false);
  snprintf(b,sizeof b,"If %s and the circuit is closed, %s. %s. The circuit is closed. If %s, the indicator flashes.",first,outcomes[y],first,outcomes[y]);
  snprintf(q,sizeof q,"What ultimately follows from %s?",first);
  verify(&k,b,NULL,q,"the indicator flashes",false,false);
 }
 verify(&k,"If the valve is open and the circuit is closed and the tank is full, the alarm sounds. The valve is open. The circuit is closed. The tank is full.",NULL,"What follows from The valve is open?","the alarm sounds",false,false);
 verify(&k,"If the valve is open and the circuit is closed and the tank is full, the alarm sounds. The valve is open. The tank is full.",NULL,"What follows from The valve is open?",NULL,false,false);
 verify(&k,"If the valve is open and the circuit is closed, the alarm sounds. The alarm sounds. The circuit is closed.",NULL,"What follows from The alarm sounds?",NULL,false,false);
 verify(&k,"If the valve is open and the circuit is closed, the alarm sounds. The valve is open. The circuit is closed.",NULL,"What ultimately follows from The valve is open?",NULL,false,false);
 /* Independent derived auxiliary proofs and explicit alternative clauses.
  * A rule cannot prove its own antecedent, and a disjunction does not
  * make either unobserved operand a fact. */
 const char *devices[]={"relay","latch","lever","switch","valve","gate"};
 const char *results[]={"the alarm sounds","the fan turns","the lamp lights","the motor stops"};
 for(size_t a=0;a<sizeof devices/sizeof *devices;a++)for(size_t z=0;z<sizeof results/sizeof *results;z++){
  char b[1024],q[256],anchor[128];
  snprintf(anchor,sizeof anchor,"The %s is open",devices[a]);
  snprintf(q,sizeof q,"What follows from %s?",anchor);
  snprintf(b,sizeof b,"If %s and the circuit is closed, %s. If the battery is charged, the circuit is closed. %s. The battery is charged.",anchor,results[z],anchor);
  verify(&k,b,NULL,q,results[z],false,false);
  snprintf(b,sizeof b,"If %s and the circuit is closed, %s. If the battery is charged, the circuit is closed. %s.",anchor,results[z],anchor);
  verify(&k,b,NULL,q,NULL,false,false);
  snprintf(b,sizeof b,"If %s and the circuit is closed, %s. If %s, the circuit is closed. %s.",anchor,results[z],results[z],anchor);
  verify(&k,b,NULL,q,NULL,false,false);
  snprintf(b,sizeof b,"If %s and the circuit is closed, %s. If the battery is charged, the circuit is closed. %s. The battery is charged. The circuit is not closed.",anchor,results[z],anchor);
  verify(&k,b,NULL,q,NULL,false,true);
  snprintf(b,sizeof b,"If %s and the circuit is closed, %s. %s.\n\nIf the battery is charged, the circuit is closed. The battery is charged.",anchor,results[z],anchor);
  verify(&k,b,NULL,q,NULL,false,false);
  snprintf(b,sizeof b,"If either %s or the circuit is closed, %s. %s.",anchor,results[z],anchor);
  verify(&k,b,NULL,q,results[z],false,false);
  snprintf(b,sizeof b,"If either %s or the circuit is closed, %s. The circuit is closed.",anchor,results[z]);
  verify(&k,b,NULL,"What follows from The circuit is closed?",results[z],false,false);
  verify(&k,b,NULL,q,NULL,false,false);
  snprintf(b,sizeof b,"If either %s or the circuit is closed, %s. %s. The circuit is not closed.",anchor,results[z],anchor);
  verify(&k,b,NULL,q,results[z],false,false);
 }
 verify(&k,"If the gate is open and the circuit is closed, the alarm sounds. If either the battery is charged or the generator runs, the circuit is closed. The gate is open. The generator runs.",NULL,"What follows from The gate is open?","the alarm sounds",false,false);
 verify(&k,"If the gate is open and the circuit is closed, the alarm sounds. If the battery is charged and the fuse is intact, the circuit is closed. The gate is open. The battery is charged. The fuse is intact.",NULL,"What follows from The gate is open?","the alarm sounds",false,false);
 verify(&k,"If the gate is open and the circuit is closed, the alarm sounds. If the battery is charged and the fuse is intact, the circuit is closed. The gate is open. The battery is charged.",NULL,"What follows from The gate is open?",NULL,false,false);
 verify(&k,"If the gate is open, the circuit is closed. If the circuit is closed, the alarm sounds. If the alarm sounds, the gate is open. The gate is open.",NULL,"What ultimately follows from The gate is open?",NULL,false,false);
 /* Shared derivation is evidence reuse, not a recursion cycle. */
 for(size_t a=0;a<sizeof devices/sizeof *devices;a++)for(size_t z=0;z<sizeof results/sizeof *results;z++){
  char b[1024],q[256],anchor[128];
  snprintf(anchor,sizeof anchor,"The %s is open",devices[a]);
  snprintf(q,sizeof q,"What follows from %s?",anchor);
  snprintf(b,sizeof b,"If %s and the circuit is closed and the supply is connected, %s. If the battery is charged, the circuit is closed. If the circuit is closed, the supply is connected. %s. The battery is charged.",anchor,results[z],anchor);
  verify(&k,b,NULL,q,results[z],false,false);
  snprintf(b,sizeof b,"If %s and the circuit is closed and the supply is connected, %s. If the battery is charged, the circuit is closed. If the circuit is closed, the supply is connected. %s.",anchor,results[z],anchor);
  verify(&k,b,NULL,q,NULL,false,false);
  snprintf(b,sizeof b,"If %s and the circuit is closed, %s. If the battery is charged, the circuit is closed. If the generator runs, the circuit is closed. %s. The battery is charged. The battery is not charged. The generator runs.",anchor,results[z],anchor);
  verify(&k,b,NULL,q,results[z],false,false);
 }
 const char *scope_body="If the switch is open and the battery is charged, the lamp lights. The switch is open.";
 const char *scope_queries[]={"What follows from The switch is open?","What follows from The battery is charged?","What follows from The lamp lights?","What color is the switch?"};
 for(size_t j=0;j<sizeof scope_queries/sizeof *scope_queries;j++){
  Evidence e={0};bool p=false,o=false,c=false;
  bool ok=reading_u_condition_status(&k,scope_body,NULL,scope_queries[j],&e,&p,&o,&c);
  total++;if(!ok||o!=(j<3)||e.n||p||c){failures++;printf("FAIL conditional scope %zu\n",j);}
  evidence_free(&e);
 }
 /* Truth queries against a derived proposition preserve polarity and
  * tense, and are never answered by affirming the rule itself. */
 const char *truth_subjects[]={"the lamp","the heater","the motor","the fan","the beacon","the pump"};
 const char *states[]={"ready","active","warm","stable"};
 for(size_t a=0;a<sizeof truth_subjects/sizeof *truth_subjects;a++)for(size_t z=0;z<sizeof states/sizeof *states;z++){
  char b[1024],q[256],target[128];
  snprintf(target,sizeof target,"%s is %s",truth_subjects[a],states[z]);
  snprintf(q,sizeof q,"Is %s %s?",truth_subjects[a],states[z]);
  snprintf(b,sizeof b,"If the switch is open and the battery is charged, %s. The switch is open. The battery is charged.",target);
  verify(&k,b,NULL,q,"一致",true,false);
  snprintf(q,sizeof q,"Can it be concluded that %s?",target);
  verify(&k,b,NULL,q,"一致",true,false);
  snprintf(q,sizeof q,"Is %s not %s?",truth_subjects[a],states[z]);
  verify(&k,b,NULL,q,"矛盾",true,false);
  snprintf(q,sizeof q,"Is %s %s?",truth_subjects[a],states[z]);
  snprintf(b,sizeof b,"If the switch is open and the battery is charged, %s. The switch is open.",target);
  verify(&k,b,NULL,q,NULL,false,false);
  snprintf(b,sizeof b,"If either the switch is open or the battery is charged, %s. The battery is charged.",target);
  verify(&k,b,NULL,q,"一致",true,false);
  snprintf(b,sizeof b,"If the switch is open, %s is not %s. The switch is open.",truth_subjects[a],states[z]);
  verify(&k,b,NULL,q,"矛盾",true,false);
  snprintf(b,sizeof b,"If the switch is open, %s. If the battery is charged, %s is not %s. The switch is open. The battery is charged.",target,truth_subjects[a],states[z]);
  verify(&k,b,NULL,q,NULL,false,true);
  snprintf(b,sizeof b,"If the switch is open, %s. The switch is open.\n\n%s is not %s.",target,truth_subjects[a],states[z]);
  verify(&k,b,NULL,q,NULL,false,true);
 }
 verify(&k,"If the lever is open, the lamp lights. The lever is open.",NULL,"Does the lamp light?","一致",true,false);
 verify(&k,"If the lever is open, the lamp lights. The lever is open.",NULL,"Does the lamp not light?","矛盾",true,false);
 verify(&k,"If the lever is open, the lamp lights. The lever is open.",NULL,"Did the lamp light?",NULL,false,false);
 verify(&k,"If the lever is open, the lamp does not light. The lever is open.",NULL,"Does the lamp light?","矛盾",true,false);
 verify(&k,"If the lever is open, the lamp lit. The lever is open.",NULL,"Did the lamp light?","一致",true,false);
 verify(&k,"If the switch is open, the battery is charged. If the battery is charged, the switch is open.",NULL,"Is the battery charged?",NULL,false,false);
 /* Independent transformations of implication direction and alternative
  * coordination. All premises and conclusions are novel synthetic facts. */
 const char *condition_forms[]={
  "If %s then %s. %s.",
  "%s, if %s. %s.",
  "%s provided that %s. %s.",
  "%s, providing that %s. %s."
 };
 const char *cond_inputs[]={"the hatch is locked","the supply is stable","the vessel is sealed","the sensor is active","the valve is closed","the relay is warm"};
 const char *cond_outputs[]={"the display is ready","the siren is active","the panel is warm","the motor is stable"};
 for(size_t a=0;a<sizeof cond_inputs/sizeof *cond_inputs;a++)for(size_t z=0;z<sizeof cond_outputs/sizeof *cond_outputs;z++){
  char b[1024],q[256];
  snprintf(q,sizeof q,"Can it be concluded that %s?",cond_outputs[z]);
  for(size_t j=0;j<sizeof condition_forms/sizeof *condition_forms;j++){
   snprintf(b,sizeof b,condition_forms[j],j?cond_outputs[z]:cond_inputs[a],j?cond_inputs[a]:cond_outputs[z],cond_inputs[a]);
   verify(&k,b,NULL,q,"一致",true,false);
  }
  snprintf(b,sizeof b,"If both %s and the battery is charged, %s. %s. The battery is charged.",cond_inputs[a],cond_outputs[z],cond_inputs[a]);
  verify(&k,b,NULL,q,"一致",true,false);
  snprintf(b,sizeof b,"If both %s and the battery is charged, %s. %s.",cond_inputs[a],cond_outputs[z],cond_inputs[a]);
  verify(&k,b,NULL,q,NULL,false,false);
  snprintf(b,sizeof b,"If %s or the battery is charged, %s. The battery is charged.",cond_inputs[a],cond_outputs[z]);
  verify(&k,b,NULL,q,"一致",true,false);
  snprintf(b,sizeof b,"If %s or the battery is charged, %s. The battery is not charged.",cond_inputs[a],cond_outputs[z]);
  verify(&k,b,NULL,q,NULL,false,false);
  snprintf(b,sizeof b,"If %s and the battery is charged, %s. %s. The battery is charged. The battery is charged.",cond_inputs[a],cond_outputs[z],cond_inputs[a]);
  verify(&k,b,NULL,q,"一致",true,false);
 }
 /* Condition source ownership is invariant under direction and language.
  * A rule is retained in the source units, but must not enter an
  * assertion-only evidence path. An adjacent fact remains eligible. */
 const char *scope_forms[]={
  "If %s, %s. %s.", "If %s then %s. %s.",
  "%s, if %s. %s.", "%s provided that %s. %s.",
  "Provided that %s, %s. %s.", "On the condition that %s, %s. %s."
 };
 for(size_t a=0;a<sizeof cond_inputs/sizeof *cond_inputs;a++)for(size_t z=0;z<sizeof cond_outputs/sizeof *cond_outputs;z++){
  for(size_t j=0;j<sizeof scope_forms/sizeof *scope_forms;j++){
   char body[1024],query[256];bool post=j==2||j==3;
   snprintf(body,sizeof body,scope_forms[j],post?cond_outputs[z]:cond_inputs[a],post?cond_inputs[a]:cond_outputs[z],cond_inputs[a]);
   UdDoc doc={0};bool good=ud_build(&doc,&k,body,NULL);
   total++;if(!good||doc.n!=2||doc.v[0].safe||!doc.v[1].safe){
    failures++;printf("FAIL conditional assertion boundary [%s]\n",body);
   }
   ud_free(&doc);
   snprintf(query,sizeof query,"What follows from %s?",cond_inputs[a]);
   verify(&k,body,NULL,query,cond_outputs[z],false,false);
  }
 }
 const char *scope_localized[]={
  "Si la puerta está cerrada, la alarma suena.",
  "Wenn die Tür geschlossen ist, der Alarm ertönt.",
  "Falls das Gerät aktiv ist, die Lampe leuchtet.",
  "À condition que la porte soit fermée, la lampe brille."
 };
 for(size_t j=0;j<sizeof scope_localized/sizeof *scope_localized;j++){
  UdDoc doc={0};bool good=ud_build(&doc,&k,scope_localized[j],NULL);
  total++;if(!good||doc.n!=1||doc.v[0].safe){
   failures++;printf("FAIL localized conditional scope [%s]\n",scope_localized[j]);
  }
  ud_free(&doc);
 }
 /* Conditional markers and repeated assertions: case, language, source
  * direction and paragraph scope are independent of the underlying rule. */
 const char *localized_forms[]={
  "À condition que %s, %s. %s.",
  "À CONDITION QUE %s, %s. %s.",
  "A condición de que %s, %s. %s.",
  "Wenn %s, %s. %s.",
  "Se %s, %s. %s.",
  "Если %s, %s. %s.",
  "%s, si %s. %s.",
  "%s à condition que %s. %s."
 };
 for(size_t a=0;a<sizeof cond_inputs/sizeof *cond_inputs;a++)for(size_t z=0;z<sizeof cond_outputs/sizeof *cond_outputs;z++){
  for(size_t j=0;j<sizeof localized_forms/sizeof *localized_forms;j++){
   char b[1024],q[256];bool post=j>=6;
   snprintf(b,sizeof b,localized_forms[j],post?cond_outputs[z]:cond_inputs[a],post?cond_inputs[a]:cond_outputs[z],cond_inputs[a]);
   snprintf(q,sizeof q,"What follows from %s?",cond_inputs[a]);
   verify(&k,b,NULL,q,cond_outputs[z],false,false);
   snprintf(q,sizeof q,"What condition is sufficient for %s?",cond_outputs[z]);
   verify(&k,b,NULL,q,cond_inputs[a],false,false);
  }
  char b[1024],q[256];snprintf(q,sizeof q,"What follows from %s?",cond_inputs[a]);
  snprintf(b,sizeof b,"If %s, %s. %s. %s.",cond_inputs[a],cond_outputs[z],cond_inputs[a],cond_inputs[a]);
  verify(&k,b,NULL,q,cond_outputs[z],false,false);
  snprintf(b,sizeof b,"If %s, %s. %s.\n\n%s.",cond_inputs[a],cond_outputs[z],cond_inputs[a],cond_inputs[a]);
  verify(&k,b,NULL,q,NULL,false,false);
  snprintf(q,sizeof q,"What condition is sufficient for %s?",cond_outputs[z]);
  snprintf(b,sizeof b,"If %s and the battery is charged, %s. The room is empty.",cond_inputs[a],cond_outputs[z]);
  char expected[256];snprintf(expected,sizeof expected,"%s and the battery is charged",cond_inputs[a]);
  verify(&k,b,NULL,q,expected,false,false);
  snprintf(b,sizeof b,"If %s or the battery is charged, %s. The room is empty.",cond_inputs[a],cond_outputs[z]);
  snprintf(expected,sizeof expected,"%s or the battery is charged",cond_inputs[a]);
  verify(&k,b,NULL,q,expected,false,false);
  snprintf(b,sizeof b,"If %s, %s. If the battery is charged, %s.",cond_inputs[a],cond_outputs[z],cond_outputs[z]);
  verify(&k,b,NULL,q,NULL,false,false);
  snprintf(q,sizeof q,"Which conditions are sufficient for %s?",cond_outputs[z]);
  snprintf(expected,sizeof expected,"%s\nthe battery is charged",cond_inputs[a]);
  verify(&k,b,NULL,q,expected,false,false);
  snprintf(b,sizeof b,"If %s, %s. If %s, %s.",cond_inputs[a],cond_outputs[z],cond_inputs[a],cond_outputs[z]);
  verify(&k,b,NULL,q,cond_inputs[a],false,false);
 }
 verify(&k,"À condition que le moteur fonctionne, le ventilateur tourne. Le moteur fonctionne.",NULL,
  "Que peut-on conclure de le moteur fonctionne?","le ventilateur tourne",false,false);
 verify(&k,"Si el motor funciona, el ventilador gira. El motor funciona.",NULL,
  "¿Qué se deduce de el motor funciona?","el ventilador gira",false,false);
 verify(&k,"If the gate is shut, the panel is ready. The panel is ready.",NULL,
  "What condition is sufficient for the gate is shut?",NULL,false,false);
 verify(&k,"If the gate is shut, the panel is ready. The gate is open.",NULL,
  "What condition is sufficient for the panel is ready?","the gate is shut",false,false);
 const char*unsupported_rules[]={
  "À condition que la porte soit fermée, la lampe brille, le voyant clignote.",
  "Wenn die Tür geschlossen ist, die Lampe leuchtet, der Motor läuft.",
  "Se il motore funziona, la ventola gira, la luce brilla."
 };
 for(size_t j=0;j<sizeof unsupported_rules/sizeof *unsupported_rules;j++){
  UdDoc doc={0};bool ok=ud_build(&doc,&k,unsupported_rules[j],NULL);
  total++;if(!ok||doc.n!=1||doc.v[0].safe){failures++;printf("FAIL unsupported rule assertion scope %zu\n",j);}
  ud_free(&doc);
 }
 /* Independent graph tests: type, direction, scope and path composition. */
 typedef struct{const char*name,*fwd,*rev,*other,*direct,*inverse;} GraphForm;
 const GraphForm graph_forms[]={
  {"causal","%s caused %s.","%s was caused by %s.","%s preceded %s.","direct consequence","direct cause"},
  {"temporal","%s occurred before %s.","%s occurred after %s.","%s caused %s.","direct successor","direct predecessor"},
  {"containment","%s is inside %s.","%s contains %s.","%s requires %s.","direct container","direct content"},
  {"prerequisite","%s requires %s.","%s is required by %s.","%s is inside %s.","direct prerequisite","direct dependent"}
 };
 const char*graph_labels[]={"Amber","Birch","Cedar","Dune","Elm","Flint"};
 for(size_t gidx=0;gidx<sizeof graph_forms/sizeof *graph_forms;gidx++)for(size_t j=0;j<6;j++){
  const GraphForm*f=graph_forms+gidx;const char*a=graph_labels[j],*b=graph_labels[(j+1)%6],*c=graph_labels[(j+2)%6],*z=graph_labels[(j+3)%6];
  char one[128],two[128],body[1024],q[256],expected[256];
  snprintf(expected,sizeof expected,"%s -> %s -> %s",a,b,c);
  for(size_t m=0;m<4;m++){
   snprintf(one,sizeof one,m&1?f->rev:f->fwd,m&1?b:a,m&1?a:b);
   snprintf(two,sizeof two,m&2?f->rev:f->fwd,m&2?c:b,m&2?b:c);
   snprintf(body,sizeof body,"%s %s",one,two);
   snprintf(q,sizeof q,"What is the stated %s chain from %s to %s?",f->name,a,c);
   verify(&k,body,NULL,q,expected,false,false);
   snprintf(q,sizeof q,"Is there a stated %s chain from %s to %s?",f->name,a,c);
   verify(&k,body,NULL,q,"一致",true,false);
   snprintf(q,sizeof q,"What is the stated %s chain from %s to %s?",f->name,c,a);
   verify(&k,body,NULL,q,NULL,false,false);
   snprintf(q,sizeof q,"What is the stated %s of %s?",f->direct,a);
   verify(&k,body,NULL,q,b,false,false);
   snprintf(q,sizeof q,"What is the stated %s of %s?",f->inverse,c);
   verify(&k,body,NULL,q,b,false,false);
   snprintf(body,sizeof body,"%s\n\n%s",one,two);
   snprintf(q,sizeof q,"What is the stated %s chain from %s to %s?",f->name,a,c);
   verify(&k,body,NULL,q,NULL,false,false);
  }
  snprintf(one,sizeof one,f->fwd,a,b);snprintf(two,sizeof two,f->other,b,c);
  snprintf(body,sizeof body,"%s %s",one,two);
  snprintf(q,sizeof q,"What is the stated %s chain from %s to %s?",f->name,a,c);
  verify(&k,body,NULL,q,NULL,false,false);
  snprintf(two,sizeof two,f->fwd,b,c);
  char three[128],four[128];snprintf(three,sizeof three,f->fwd,a,z);snprintf(four,sizeof four,f->fwd,z,c);
  snprintf(body,sizeof body,"%s %s %s %s",one,two,three,four);
  verify(&k,body,NULL,q,NULL,false,true);
  snprintf(q,sizeof q,"Is there a stated %s chain from %s to %s?",f->name,a,c);
  verify(&k,body,NULL,q,"一致",true,false);
  snprintf(body,sizeof body,"%s %s %s %s",one,two,one,two);
  snprintf(q,sizeof q,"What is the stated %s chain from %s to %s?",f->name,a,c);
  verify(&k,body,NULL,q,expected,false,false);
 }
 verify(&k,"Amber a causé Birch. Cedar résulte de Birch.",NULL,"What is the stated causal chain from Amber to Cedar?","Amber -> Birch -> Cedar",false,false);
 verify(&k,"Amber causó Birch. Cedar fue causado por Birch.",NULL,"¿Cuál es la cadena causal de Amber a Cedar?","Amber -> Birch -> Cedar",false,false);
 verify(&k,"Amber verursachte Birch. Cedar wurde verursacht durch Birch.",NULL,"Welche Kausalkette führt von Amber zu Cedar?","Amber -> Birch -> Cedar",false,false);
 verify(&k,"Amber did not cause Birch. Birch caused Cedar.",NULL,"What is the stated causal chain from Amber to Cedar?",NULL,false,false);
 verify(&k,"If Amber caused Birch, Cedar was warm. Birch caused Dune.",NULL,"What is the stated causal chain from Amber to Dune?",NULL,false,false);
 verify(&k,"Amber caused Birch. Birch caused Amber. Birch caused Cedar.",NULL,"What is the stated causal chain from Amber to Cedar?","Amber -> Birch -> Cedar",false,false);

 /* Ordinary relation operations use the same typed graph and proof.
    Vary entities independently of both query and source surface. */
 const struct{const char*fwd,*rev,*first,*second,*list,*polar;} oq[]={
  {"%s caused %s.","%s was caused by %s.","What resulted from %s?","What caused %s?","List all stated direct consequences of %s?","Did %s cause %s?"},
  {"%s occurred before %s.","%s occurred after %s.","What happened after %s?","What happened before %s?","List all stated direct successors of %s?","Did %s occur before %s?"},
  {"%s is inside %s.","%s contains %s.","What contains %s?","What is inside %s?","List all stated direct containers of %s?","Is %s inside %s?"},
  {"%s requires %s.","%s is required by %s.","What does %s require?","What depends on %s?","List all stated direct prerequisites of %s?","Does %s require %s?"}
 };
 const char*names[]={"Amber","Birch","Cedar","Dune","Elm","Fir","Grove","Hazel","Iris","Juniper"};
 for(size_t f=0;f<sizeof oq/sizeof *oq;f++)for(size_t n=0;n<sizeof names/sizeof *names;n++){
  const char*a=names[n],*b=names[(n+1)%10],*c=names[(n+2)%10];
  char one[128],two[128],body[512],question[256],expected[256];
  for(size_t orientation=0;orientation<2;orientation++){
   if(orientation)snprintf(one,sizeof one,oq[f].rev,b,a);
   else snprintf(one,sizeof one,oq[f].fwd,a,b);
   snprintf(body,sizeof body,"%s",one);
   snprintf(question,sizeof question,oq[f].first,a);
   verify(&k,body,NULL,question,b,false,false);
   snprintf(question,sizeof question,oq[f].second,b);
   verify(&k,body,NULL,question,a,false,false);
   snprintf(question,sizeof question,oq[f].polar,a,b);
   verify(&k,body,NULL,question,"一致",true,false);
   snprintf(two,sizeof two,oq[f].fwd,a,c);
   snprintf(body,sizeof body,"%s %s %s",one,two,one);
   snprintf(question,sizeof question,oq[f].list,a);
   snprintf(expected,sizeof expected,"%s, %s",b,c);
   verify(&k,body,NULL,question,expected,false,false);
   snprintf(body,sizeof body,"%s\n\n%s",one,two);
   verify(&k,body,NULL,question,NULL,false,true);
   /* Independent provider ownership: an unproved ordinary query must not
      monopolize a competing reading route. */
   snprintf(question,sizeof question,oq[f].polar,b,c);
   Evidence e={0};bool polar=false,owned=false,conflict=false;
   bool ok=reading_u_named_graph_status(&k,one,NULL,question,&e,&polar,&owned,&conflict);
   total++;if(!ok||owned||e.n||conflict||polar){failures++;printf("FAIL unbound ordinary graph %s\n",question);}
   evidence_free(&e);
  }
 }
 verify(&k,"Amber occurred before Birch. Birch occurred before Cedar.",NULL,"Did Amber occur before Cedar?","一致",true,false);
 verify(&k,"Amber occurred before Birch. Birch occurred before Cedar.",NULL,"Did Cedar happen after Amber?","一致",true,false);
 verify(&k,"Amber occurred before Birch. Birch occurred before Amber.",NULL,"Did Amber occur before Birch?",NULL,false,true);
 verify(&k,"Amber is inside Birch. Birch is inside Cedar.",NULL,"Is Amber inside Cedar?","一致",true,false);
 verify(&k,"Amber caused Birch. Birch caused Cedar.",NULL,"List all stated direct causes of Cedar?","Birch",false,false);
 verify(&k,"Amber caused Cedar. Birch caused Cedar.",NULL,"List all stated direct causes of Cedar?","Amber, Birch",false,false);
 verify(&k,"Amber a causé Birch.",NULL,"Qu'est-ce qui a causé Birch?","Amber",false,false);
 verify(&k,"Amber causó Birch.",NULL,"¿Qué causó Birch?","Amber",false,false);
 verify(&k,"Amber verursachte Birch.",NULL,"Was verursachte Birch?","Amber",false,false);
 {UdDoc doc={0};bool ok=ud_build(&doc,&k,"Se vende la casa.",NULL);
  total++;if(!ok||doc.n!=1||!doc.v[0].safe){failures++;printf("FAIL nonconditional clitic assertion\n");}ud_free(&doc);}
 /* Unresolved collective/anaphoric endpoints belong to the existing
    source-reference providers, not the named graph. */
 const char*referential[]={"Both events","The former","The latter","Each event","Another event","Such events","The same event","The other event","Ambos","Beide"};
 for(size_t j=0;j<sizeof referential/sizeof *referential;j++){
  char body[256];snprintf(body,sizeof body,"Amber stopped. Birch broke. %s caused Cedar.",referential[j]);
  Evidence e={0};bool polar=false,owned=false,conflict=false;
  bool ok=reading_u_named_graph_status(&k,body,NULL,"What caused Cedar?",&e,&polar,&owned,&conflict);
  total++;if(!ok||owned||conflict||e.n||polar){failures++;printf("FAIL unresolved collective coordinate %zu\n",j);}
  evidence_free(&e);
 }
 /* Independent polarity, direction, source scope and noninterference. */
 const struct{const char*name,*positive,*negative,*reverse,*request;} denial[]={
  {"causal","%s caused %s.","%s did not cause %s.","%s was not caused by %s.","Did %s cause %s?"},
  {"temporal","%s occurred before %s.","%s did not occur before %s.","%s did not occur after %s.","Did %s occur before %s?"},
  {"containment","%s is inside %s.","%s is not inside %s.","%s does not contain %s.","Is %s inside %s?"},
  {"prerequisite","%s requires %s.","%s does not require %s.","%s is not required by %s.","Does %s require %s?"}
 };
 for(size_t f=0;f<sizeof denial/sizeof *denial;f++)for(size_t j=0;j<sizeof names/sizeof *names;j++){
  const char*a=names[j],*b=names[(j+1)%10],*c=names[(j+2)%10];
  char one[128],two[128],body[512],q[256];
  snprintf(one,sizeof one,denial[f].positive,a,b);
  snprintf(q,sizeof q,denial[f].request,a,b);
  for(size_t mode=0;mode<2;mode++){
   snprintf(two,sizeof two,mode?denial[f].reverse:denial[f].negative,mode?b:a,mode?a:b);
   snprintf(body,sizeof body,"%s %s",one,two);
   verify(&k,body,NULL,q,NULL,false,true);
   snprintf(body,sizeof body,"%s\n\n%s",one,two);
   verify(&k,body,NULL,q,"一致",true,false);
  }
  snprintf(two,sizeof two,denial[f].negative,a,c);
  snprintf(body,sizeof body,"%s %s",one,two);
  verify(&k,body,NULL,q,"一致",true,false);
  snprintf(two,sizeof two,denial[f].negative,a,b);
  snprintf(q,sizeof q,"Is there a stated %s chain from %s to %s?",denial[f].name,a,b);
  verify(&k,two,NULL,q,NULL,false,false);
 }
 verify(&k,"Amber is inside Birch. Birch is inside Amber.",NULL,"Is Amber inside Birch?",NULL,false,true);
 verify(&k,"Amber caused Birch. Birch caused Cedar. Birch did not cause Cedar.",NULL,"Is there a stated causal chain from Amber to Cedar?",NULL,false,true);
 /* Independent typed typed_order and explicit negative source coordinates. */
 static const struct{const char*forward,*backward,*query,*reverse,*denial,*chain;} typed_order[]={
  {"%s is greater than %s.","%s is less than %s.","Is %s greater than %s?","Is %s less than %s?","%s is not greater than %s.","What is the stated magnitude chain from %s to %s?"},
  {"%s is longer than %s.","%s is shorter than %s.","Is %s longer than %s?","Is %s shorter than %s?","%s is not longer than %s.","What is the stated length chain from %s to %s?"},
  {"%s is older than %s.","%s is younger than %s.","Is %s older than %s?","Is %s younger than %s?","%s is not older than %s.","What is the stated age chain from %s to %s?"}
 };
 for(size_t f=0;f<sizeof typed_order/sizeof *typed_order;f++)for(size_t j=0;j<sizeof names/sizeof *names;j++){
  const char*a=names[j],*b=names[(j+1)%10],*c=names[(j+2)%10];
  char one[128],two[128],three[128],body[512],q[256],want[128];
  snprintf(one,sizeof one,typed_order[f].forward,a,b);
  snprintf(two,sizeof two,typed_order[f].backward,c,b);
  snprintf(body,sizeof body,"%s %s",one,two);
  snprintf(q,sizeof q,typed_order[f].query,a,c);verify(&k,body,NULL,q,"一致",true,false);
  snprintf(q,sizeof q,typed_order[f].reverse,c,a);verify(&k,body,NULL,q,"一致",true,false);
  snprintf(q,sizeof q,typed_order[f].chain,a,c);snprintf(want,sizeof want,"%s -> %s -> %s",a,b,c);
  verify(&k,body,NULL,q,want,false,false);
  snprintf(three,sizeof three,typed_order[f].denial,a,c);
  snprintf(q,sizeof q,typed_order[f].query,a,c);verify(&k,three,NULL,q,"不一致",true,false);
  snprintf(body,sizeof body,"%s %s %s",one,two,three);verify(&k,body,NULL,q,NULL,false,true);
  snprintf(body,sizeof body,"%s\n\n%s",one,two);verify(&k,body,NULL,q,NULL,false,false);
  snprintf(three,sizeof three,typed_order[f].forward,c,a);snprintf(body,sizeof body,"%s %s %s",one,two,three);
  verify(&k,body,NULL,q,NULL,false,true);
  snprintf(two,sizeof two,typed_order[(f+1)%3].forward,b,c);snprintf(body,sizeof body,"%s %s",one,two);
  verify(&k,body,NULL,q,NULL,false,false);
 }
 for(size_t f=0;f<sizeof denial/sizeof *denial;f++)for(size_t j=0;j<sizeof names/sizeof *names;j++){
  const char*a=names[j],*b=names[(j+1)%10],*c=names[(j+2)%10];
  char body[128],q[128];snprintf(body,sizeof body,denial[f].negative,a,b);
  snprintf(q,sizeof q,denial[f].request,a,b);verify(&k,body,NULL,q,"不一致",true,false);
  snprintf(q,sizeof q,denial[f].request,a,c);verify(&k,body,NULL,q,NULL,false,false);
 }
 /* A finite set comparison needs a proof against every alternative.
  * Explicit reverse order is a negative proof, not closed-world guessing. */
 static const struct {const char*edge,*inverse,*high,*low,*deny;} extrema[]={
  {"%s is greater than %s.","Is %s greater than %s?","is the greatest","is the smallest","%s is not greater than %s."},
  {"%s is longer than %s.","Is %s longer than %s?","is the longest","is the shortest","%s is not longer than %s."},
  {"%s is older than %s.","Is %s older than %s?","is the oldest","is the youngest","%s is not older than %s."}
 };
 for(size_t f=0;f<sizeof extrema/sizeof *extrema;f++)for(size_t j=0;j<sizeof names/sizeof *names;j++){
  const char*a=names[j],*b=names[(j+1)%10],*c=names[(j+2)%10],*d=names[(j+3)%10];
  char x[128],y[128],z[128],t[128],body[600],q[256];
  snprintf(x,sizeof x,extrema[f].edge,a,b);
  snprintf(y,sizeof y,extrema[f].edge,b,c);
  snprintf(z,sizeof z,extrema[f].edge,c,d);
  snprintf(body,sizeof body,"%s %s %s",x,y,z);
  snprintf(q,sizeof q,"Which of %s, %s, and %s %s?",c,a,b,extrema[f].high);
  verify(&k,body,NULL,q,a,false,false);
  snprintf(q,sizeof q,"Which of %s, %s and %s %s?",a,c,b,extrema[f].low);
  verify(&k,body,NULL,q,c,false,false);
  snprintf(q,sizeof q,"Which of %s or %s %s?",d,a,extrema[f].high);
  verify(&k,body,NULL,q,a,false,false);
  snprintf(q,sizeof q,extrema[f].inverse,c,a);
  verify(&k,body,NULL,q,"不一致",true,false);
  snprintf(body,sizeof body,"%s\n\n%s %s",x,y,z);
  snprintf(q,sizeof q,"Which of %s, %s and %s %s?",a,b,c,extrema[f].high);
  verify(&k,body,NULL,q,NULL,false,false);
  snprintf(t,sizeof t,extrema[f].deny,a,c);
  snprintf(body,sizeof body,"%s %s %s",x,y,t);
  verify(&k,body,NULL,q,NULL,false,true);
  snprintf(t,sizeof t,extrema[f].edge,c,a);
  snprintf(body,sizeof body,"%s %s %s",x,y,t);
  verify(&k,body,NULL,q,NULL,false,true);
  snprintf(body,sizeof body,"%s %s",x,y);
  snprintf(q,sizeof q,"Which of %s, %s and %s %s?",a,b,d,extrema[f].high);
  verify(&k,body,NULL,q,NULL,false,false);
 }

 /* Reachable sets, cardinalities and shortest edge distances are independent
    projections of one finite graph; a diamond must not double count. */
 static const struct{const char*kind,*edge,*deny;bool strict;} reach_cases[]={
  {"causal","%s caused %s.","%s did not cause %s.",false},
  {"temporal","%s occurred before %s.","%s did not occur before %s.",true},
  {"containment","%s is inside %s.","%s is not inside %s.",true},
  {"prerequisite","%s requires %s.","%s does not require %s.",false},
  {"magnitude","%s is greater than %s.","%s is not greater than %s.",true},
  {"length","%s is longer than %s.","%s is not longer than %s.",true},
  {"age","%s is older than %s.","%s is not older than %s.",true}
 };
 for(size_t f=0;f<sizeof reach_cases/sizeof *reach_cases;f++)
 for(size_t j=0;j<sizeof names/sizeof *names;j++){
  const char*a=names[j],*b=names[(j+1)%10],*c=names[(j+2)%10],*d=names[(j+3)%10];
  char x[128],y[128],z[128],w[128],bad[128],body[900],q[256],want[128];
  snprintf(x,sizeof x,reach_cases[f].edge,a,b);
  snprintf(y,sizeof y,reach_cases[f].edge,a,c);
  snprintf(z,sizeof z,reach_cases[f].edge,b,d);
  snprintf(w,sizeof w,reach_cases[f].edge,c,d);
  snprintf(body,sizeof body,"%s %s %s %s %s",x,y,z,w,x);
  snprintf(q,sizeof q,"List all nodes reachable by stated %s relations from %s?",reach_cases[f].kind,a);
  snprintf(want,sizeof want,"%s, %s, %s",b,c,d);
  verify(&k,body,NULL,q,want,false,false);
  snprintf(q,sizeof q,"How many distinct nodes are reachable by stated %s relations from %s?",reach_cases[f].kind,a);
  verify(&k,body,NULL,q,"3",false,false);
  snprintf(q,sizeof q,"List all predecessors in the stated %s graph of %s?",reach_cases[f].kind,d);
  snprintf(want,sizeof want,"%s, %s, %s",b,a,c);
  verify(&k,body,NULL,q,want,false,false);
  snprintf(q,sizeof q,"How many distinct predecessors are in the stated %s graph of %s?",reach_cases[f].kind,d);
  verify(&k,body,NULL,q,"3",false,false);
  snprintf(q,sizeof q,"What is the shortest stated %s distance from %s to %s?",reach_cases[f].kind,a,d);
  verify(&k,body,NULL,q,"2",false,false);
  snprintf(bad,sizeof bad,reach_cases[f].edge,a,d);
  snprintf(body,sizeof body,"%s %s %s %s %s",x,y,z,w,bad);
  verify(&k,body,NULL,q,"1",false,false);
  snprintf(body,sizeof body,"%s\n\n%s",x,z);
  verify(&k,body,NULL,q,NULL,false,false);
  snprintf(bad,sizeof bad,reach_cases[f].deny,a,b);
  snprintf(body,sizeof body,"%s %s %s %s %s",x,y,z,w,bad);
  verify(&k,body,NULL,q,NULL,false,true);
  snprintf(bad,sizeof bad,reach_cases[f].edge,d,a);
  snprintf(body,sizeof body,"%s %s %s %s %s",x,y,z,w,bad);
  verify(&k,body,NULL,q,reach_cases[f].strict?NULL:"2",false,reach_cases[f].strict);
  snprintf(bad,sizeof bad,reach_cases[f].deny,a,d);
  snprintf(body,sizeof body,"%s %s %s %s %s",x,y,z,w,bad);
  verify(&k,body,NULL,q,reach_cases[f].strict?NULL:"2",false,reach_cases[f].strict);
 }

 /* Common graph projection: independent roots, direction, repeated
    evidence, incompatible worlds and contradictory observations. */
 for(size_t f=0;f<sizeof reach_cases/sizeof *reach_cases;f++)
 for(size_t j=0;j<sizeof names/sizeof *names;j++){
  const char*a=names[j],*b=names[(j+1)%10],*c=names[(j+2)%10],*d=names[(j+3)%10],*e=names[(j+4)%10];
  char x[128],y[128],z[128],w[128],u[128],bad[128],body[900],q[256],want[128];
  snprintf(x,sizeof x,reach_cases[f].edge,a,c);
  snprintf(y,sizeof y,reach_cases[f].edge,b,c);
  snprintf(z,sizeof z,reach_cases[f].edge,c,d);
  snprintf(w,sizeof w,reach_cases[f].edge,b,e);
  snprintf(u,sizeof u,reach_cases[f].edge,e,d);
  snprintf(body,sizeof body,"%s %s %s %s %s %s",x,y,z,w,u,x);
  snprintf(q,sizeof q,"List the common reachable nodes in the stated %s graph of %s and %s?",reach_cases[f].kind,a,b);
  snprintf(want,sizeof want,"%s, %s",c,d);verify(&k,body,NULL,q,want,false,false);
  snprintf(q,sizeof q,"How many common reachable nodes are in the stated %s graph of %s and %s?",reach_cases[f].kind,b,a);
  verify(&k,body,NULL,q,"2",false,false);
  snprintf(q,sizeof q,"List the common predecessors in the stated %s graph of %s and %s?",reach_cases[f].kind,c,e);
  verify(&k,body,NULL,q,b,false,false);
  snprintf(q,sizeof q,"How many common predecessors are in the stated %s graph of %s and %s?",reach_cases[f].kind,c,e);
  verify(&k,body,NULL,q,"1",false,false);
  snprintf(q,sizeof q,"How many common reachable nodes are in the stated %s graph of %s and %s?",reach_cases[f].kind,a,b);
  snprintf(body,sizeof body,"%s %s",x,w);verify(&k,body,NULL,q,"0",false,false);
  snprintf(body,sizeof body,"%s\n\n%s %s",x,y,z);verify(&k,body,NULL,q,NULL,false,false);
  snprintf(bad,sizeof bad,reach_cases[f].deny,b,c);
  snprintf(body,sizeof body,"%s %s %s %s",x,y,z,bad);verify(&k,body,NULL,q,NULL,false,true);
 }
 kb_close(&k);printf("%zu/%zu universal cross-sentence discourse checks passed\n",total-failures,total);
 return failures?1:0;
}
