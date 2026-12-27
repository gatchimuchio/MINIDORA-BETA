/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <assert.h>
bool reading_polar_growth(const Knowledge*,const char*,const char*,Evidence*,bool*);
typedef struct {const char*body,*q;int expected;} Case;
/* Synthetic public-language specimens: neither questions nor reference
 * answers are sourced from any official benchmark. */
static const Case cases[]={
 {"The shift had begun before the fog cleared. Mira opened the gate in the morning. The second team inspected the crane.","Did Mira open the gate?",1},
 {"The lunch break ended. Mira didn't open the gate. The workshop remained quiet.","Did Mira open the gate?",-1},
 {"The lunch break ended. Mira didn’t open the gate. The workshop remained quiet.","Did Mira not open the gate?",1},
 {"The first group left. The crane operator doesn't inspect the pump. The technician works nearby.","Does the crane operator inspect the pump?",-1},
 {"The night was cold. The mechanic does not repair the fan. The next team checks the switch.","Does the mechanic repair the fan?",-1},
 {"Mira repaired the fan immediately after lunch. The crew checked its condition.","Did Mira repair the fan?",1},
 {"After lunch, Mira repaired the fan. The crew checked its condition.","Did Mira repair the fan?",1},
 {"At dusk, Vera locked the gate. The station was quiet.","Did Vera lock the gate?",1},
 {"Vera locked the gate after lunch.","Did Vera lock the gate after lunch?",1},
 {"Vera did not lock the gate after lunch.","Did Vera lock the gate?",0},
 {"Vera did not lock the gate after lunch.","Did Vera lock the gate after lunch?",-1},
 {"Vera locked the gate after lunch.","Did Vera lock the gate before lunch?",0},
 {"Vera locked the gate after lunch.","Did Vera lock the shed?",0},
 {"The crew finished the inspection. Mira opened the gate and Vera repaired the pump.","Did Vera repair the pump?",1},
 {"The crew finished the inspection. Mira opened the gate and repaired the pump.","Did Mira repair the pump?",1},
 {"Mira opened the gate, but Vera did not repair the pump.","Did Vera repair the pump?",-1},
 {"Mira didn't open the gate and repair the pump.","Did Mira repair the pump?",0},
 {"Mira repaired the pump because the switch failed.","Did Mira repair the pump?",1},
 {"Although the workshop was cold, Mira repaired the pump.","Did Mira repair the pump?",1},
 {"Mira, the night technician, repaired the pump.","Did Mira repair the pump?",1},
 {"Mira, the night technician, didn't repair the pump.","Did Mira repair the pump?",-1},
 {"The pump was repaired by Mira after the outage.","Did Mira repair the pump?",1},
 {"Mira repaired the pump after the outage.","Was the pump repaired by Mira?",1},
 {"Mira repaired the pump after the outage.","Was the pump repaired?",1},
 {"The pump was not repaired by Mira.","Was the pump repaired by Mira?",-1},
 {"The pump was not repaired by Mira.","Was the pump repaired?",0},
 {"The pump was not repaired.","Did Mira repair the pump?",0},
 {"The gate was closed when the machine started.","Was the gate closed?",1},
 {"The room was cold and the corridor was warm.","Was the room cold?",1},
 {"The room was cold and the corridor was warm.","Was the corridor warm?",1},
 {"The corridor wasn't warm. The door was shut.","Was the corridor warm?",-1},
 {"The crew is waiting outside the station.","Is the crew waiting outside the station?",1},
 {"The crew was waiting outside the station.","Did the crew wait outside the station?",0},
 {"Mira had repaired the pump before lunch.","Had Mira repaired the pump before lunch?",1},
 {"Mira had not repaired the pump before lunch.","Had Mira repaired the pump before lunch?",-1},
 {"Mira has repaired the pump.","Has Mira repaired the pump?",1},
 {"Mira has repaired the pump.","Did Mira repair the pump?",0},
 {"Mira can repair the pump.","Can Mira repair the pump?",1},
 {"Mira cannot repair the pump.","Can Mira repair the pump?",-1},
 {"Mira can repair the pump.","Did Mira repair the pump?",0},
 {"Mira will repair the pump.","Will Mira repair the pump?",1},
 {"Mira will repair the pump.","Did Mira repair the pump?",0},
 {"Mira had a key. Vera repaired the pump.","Did Mira have a key?",1},
 {"Mira has no key. Vera repaired the pump.","Does Mira have a key?",-1},
 {"Mira never visits the station.","Does Mira visit the station?",-1},
 {"Mira opened the gate. Mira did not open the gate.","Did Mira open the gate?",2},
 {"Mira opened the gate. Vera did not open the gate.","Did Mira open the gate?",1},
 {"Mira opened the gate. Vera opened the shed.","Did Mira open the shed?",0},
 {"If Mira repairs the pump, the crew leaves.","Does Mira repair the pump?",0},
 {"Mira might repair the pump.","Did Mira repair the pump?",0},
 {"Mira planned to repair the pump.","Did Mira repair the pump?",0},
 {"Vera claimed that Mira repaired the pump.","Did Mira repair the pump?",0},
 {"Vera said, \"Mira repaired the pump.\" The switch remained quiet.","Did Mira repair the pump?",0},
 {"The repair instructions were delivered to the station. Mira never visited the station.","Did Mira visit the station?",-1},
 {"Mira was in the workshop after lunch.","Was Mira in the workshop?",1},
 {"Mira wasn't in the workshop after lunch.","Was Mira in the workshop?",0},
 {"Mira wasn't in the workshop after lunch.","Was Mira in the workshop after lunch?",-1},
 {"Mira repaired the pump with a wrench.","Did Mira repair the pump?",1},
 {"Mira repaired the pump with a wrench.","Did Mira repair the pump with a hammer?",0},
 {"Mira did not repair the pump with a wrench.","Did Mira repair the pump?",0},
 {"Mira repaired the pump with a wrench.","Did Mira repair the pump with a wrench?",1},
 {"The mechanic repaired the pump in the workshop. The next shift prepared for a long day.","And did the mechanic repair the pump?",1},
 {"The crew checked the station. Vera opened the gate.","According to the passage, did Vera open the gate?",1},
 {"Mira repaired the pump.","Did the pump repair Mira?",0},
 {"Mira repaired the pump.","Did Vera repair the pump?",0},
 {"Mira repaired the pumps.","Did Mira repair the pump?",0},
 {"Mira repaired the pump yesterday.","Did Mira repair the pump today?",0},
 {"Mira did not repair the pump because Vera was there.","Did Mira repair the pump?",0},
 {"Mira bought the green bicycle, not the red bicycle. Her friend bought a pencil at the shop.","Did Mira buy the red bicycle?",-1},
 {"Mira bought the green bicycle, not the red bicycle. Her friend bought a pencil at the shop.","Did Mira buy the green bicycle?",1},
 {"Mira did not choose the green bicycle but the red bicycle.","Did Mira choose the red bicycle?",1},
 {"Mira did not choose the green bicycle but the red bicycle.","Did Mira choose the green bicycle?",-1},
 {"Mira opened the gate with a key, not with a wrench.","Did Mira open the gate with a wrench?",-1},
 {"Mira opened the gate with a key, not with a wrench.","Did Mira open the gate with a key?",1},
 {"Mira was not a clerk but a mechanic.","Was Mira a mechanic?",1},
 {"Mira was not a clerk but a mechanic.","Was Mira a clerk?",-1},
 {"The crew arrived at dawn. Mira opened the gate, inspected the pump, and repaired the switch. The next team entered the building.","Did Mira inspect the pump?",1},
 {"The crew arrived at dawn. Mira opened the gate, inspected the pump, and repaired the switch. The next team entered the building.","Did Mira repair the switch?",1},
 {"Mira opened the gate, inspected the pump, and repaired the switch.","Did Mira repair the pump?",0},
 {"The caretaker checked the shed. Mira repaired an enormous pump near the station. The fog soon cleared.","Did Mira repair a pump?",1},
 {"Mira repaired an enormous pump.","Did Mira repair a small pump?",0},
 {"Mira repaired a small water pump.","Did Mira repair a small pump?",1},
 {"The night mechanic inspected the pump.","Did a mechanic inspect the pump?",1},
 {"Mira photographed a sparrow at dawn.","Did Mira photograph a bird?",1},
 {"Mira did not photograph a sparrow.","Did Mira photograph a bird?",0},
 {"Mira purchased a new bicycle from the shop.","Did Mira purchase a bicycle?",1},
 {"The creature was a sparrow.","Was the creature a bird?",1},
 /* The installed taxonomy covers only one engineer sense as person. */
 {"Mira was an engineer.","Was Mira a person?",0},
 {"Mira was an engineer.","Was Mira a dog?",0},
 {"Mira only repaired the pump.","Did Mira repair the pump?",1},
 {"Mira repaired only the pump.","Did Mira repair the pump?",1},
 {"Mira repaired only the pump.","Did Mira repair the switch?",0},
 {"Mira did not only repair the pump.","Did Mira repair the pump?",0},
 {"Mira repaired the pump yesterday.","Did Mira ever repair the pump?",1},
 {"Mira did not repair the pump yesterday.","Did Mira ever repair the pump?",0},
 {"Mira never repaired the pump.","Did Mira ever repair the pump?",-1},
 {"The work proceeded unusually slowly. Mira repaired the pump.","Did Mira actually repair the pump?",1},
 {"Mira has repaired the pump.","Has Mira repaired the pump yet?",1},
 {"Mira has not repaired the pump yet.","Has Mira repaired the pump yet?",-1},
 {"Mira repaired the pump, not the switch. Vera checked the inventory.","Did Vera repair the switch?",0},
 {"Mira bought the green bicycle or the red bicycle.","Did Mira buy the green bicycle?",0},
 {"Vera claimed that Mira bought the green bicycle, not the red bicycle.","Did Mira buy the red bicycle?",0},
 {"Mira inspected the pump, but Vera did not repair the switch.","Did Mira repair the switch?",0},

};
static int answer(const Evidence*e,bool polar){
 if(!e->n)return 0;
 if(!polar)return 99;
 bool yes=false,no=false;for(size_t j=0;j<e->n;j++){yes|=chat_equal(e->e[j].value,"一致");no|=chat_equal(e->e[j].value,"反証");}
 return yes&&no?2:yes?1:no?-1:99;
}
int main(void){
 MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
 MdChat*c=md_chat_open(&cfg);assert(c);size_t pass=0,total=0;
 for(size_t i=0;i<sizeof cases/sizeof *cases;i++){
   const Case*x=cases+i;Evidence e={0};bool polar=false;
   bool ok=reading_polar_growth(&c->knowledge,x->body,x->q,&e,&polar);
   int got=answer(&e,polar);bool good=ok&&got==x->expected,proof=true;
   for(size_t j=0;j<e.n;j++)proof&=hm_source_valid(x->body,e.e[j].document);
   if(!good||!proof)fprintf(stderr,"growth %zu %s => %d expected %d (proof=%d)\n",i,x->q,got,x->expected,(int)proof);
   total+=2;pass+=good;pass+=proof;evidence_free(&e);
 }
 /* Public-entry adoption for previously unestablished operations. */
 const size_t growth[]={72,81,86,93,97};
 for(size_t i=0;i<sizeof growth/sizeof *growth;i++){
   size_t j=growth[i];const Case*x=cases+j;ChatBuf input={0};MdChatReply reply={0};
   bool ok=cb_fmt(&input,"Passage: %s\nQuestion: %s",x->body,x->q)&&md_chat_turn(c,input.s,&reply);
   bool good=ok&&reply.resolved&&reply.decision_actions&&!reply.web_searches&&
       chat_equal(reply.text,x->expected>0?"Yes":"No");
   bool proof=false;
   for(size_t l=0;l<c->reading_index.accepted.n;l++){
       const ResultItem*v=c->reading_index.accepted.items+l;
       if(v->kind==RESULT_SOURCE_ANSWER&&v->document&&chat_equal(v->value,reply.text)&&hm_source_valid(x->body,v->document))proof=true;
   }
   if(!good||!proof)fprintf(stderr,"public growth %zu %s => %s adopted=%d proof=%d\n",j,x->q,reply.text?reply.text:"(none)",(int)good,(int)proof);
   total+=2;pass+=good;pass+=proof;md_chat_reply_free(&reply);free(input.s);
 }
 md_chat_close(c);printf("HDS polar direct/source and public adoption %zu/%zu\n",pass,total);return pass==total?0:1;
}
