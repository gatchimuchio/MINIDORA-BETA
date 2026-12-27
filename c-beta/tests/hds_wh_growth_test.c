/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <assert.h>
bool reading_wh_growth(const Knowledge*,const char*,const char*,Evidence*,bool*);
typedef struct {const char*body,*q,*answer;} WhCase;
/* Independently authored source documents and requests; no benchmark
   question, reference answer, prediction or checker is used here. */
static const WhCase cases[]={
 {"The shift began before sunrise. The elderly maintenance technician repaired the damaged water pump in the station after lunch. The operator inspected the switch.","Who repaired the damaged water pump?","The elderly maintenance technician"},
 {"The shift began before sunrise. The elderly maintenance technician repaired the damaged water pump in the station after lunch. The operator inspected the switch.","What did the elderly maintenance technician repair?","the damaged water pump"},
 {"Mira surveyed the building. Vera repaired the rusty water pump in the workshop.","Which pump did Vera repair?","the rusty water pump"},
 {"Mira surveyed the building. Vera repaired the rusty water pump in the workshop.","Where did Vera repair the rusty water pump?","the workshop"},
 {"Mira surveyed the building. Vera repaired the rusty water pump in the workshop.","Who repaired the rusty water pump in the workshop?","Vera"},
 {"Vera repaired the rusty water pump in the workshop after lunch. Mira replaced the fuse.","When did Vera repair the rusty water pump in the workshop?","after lunch"},
 {"Vera repaired the rusty water pump in the workshop after lunch. Mira replaced the fuse.","Where did Vera repair the rusty water pump after lunch?","the workshop"},
 {"After breakfast, Vera repaired the rusty water pump. Mira carried equipment.","When did Vera repair the rusty water pump?","After breakfast"},
 {"In the large storage room, Vera repaired the rusty water pump. Mira carried equipment.","Where did Vera repair the rusty water pump?","the large storage room"},
 {"At noon, Vera repaired the rusty water pump. Mira carried equipment.","When did Vera repair the rusty water pump?","noon"},
 {"The rusty water pump was repaired by Vera in the workshop after lunch.","Who repaired the rusty water pump after lunch?","Vera"},
 {"The rusty water pump was repaired by Vera in the workshop after lunch.","Who was the rusty water pump repaired by?","Vera"},
 {"The rusty water pump was repaired by Vera in the workshop after lunch.","What was repaired by Vera after lunch?","The rusty water pump"},
 {"Vera repaired the rusty water pump in the workshop after lunch.","What was repaired by Vera after lunch?","the rusty water pump"},
 {"The rusty water pump was repaired by Vera in the workshop after lunch.","Where was the rusty water pump repaired?","the workshop"},
 {"Vera quickly repaired the rusty water pump in the workshop.","How did Vera repair the rusty water pump?","quickly"},
 {"Vera repaired the rusty water pump with a wrench in the workshop.","How did Vera repair the rusty water pump?","with a wrench"},
 {"Vera repaired the rusty water pump with a wrench in the workshop.","What did Vera repair the rusty water pump with?","a wrench"},
 {"Vera repaired the rusty water pump because the pressure dropped.","Why did Vera repair the rusty water pump?","because the pressure dropped"},
 {"Because the pressure dropped, Vera repaired the rusty water pump.","Why did Vera repair the rusty water pump?","Because the pressure dropped"},
 {"Vera checked the fuse, inspected the pipe, and repaired the damaged pump.","What did Vera inspect?","the pipe"},
 {"Vera checked the fuse, inspected the pipe, and repaired the damaged pump.","What did Vera repair?","the damaged pump"},
 {"Vera, the maintenance technician, repaired the damaged pump.","Who repaired the damaged pump?","Vera"},
 {"Vera picked up the heavy copper wrench after breakfast.","What did Vera pick up?","the heavy copper wrench"},
 {"Vera picked the heavy copper wrench up.","What did Vera pick up?","the heavy copper wrench"},
 {"Vera picked the heavy copper wrench up.","Who picked up the heavy copper wrench?","Vera"},
 {"Vera switched off the large exhaust fan in the workshop.","What did Vera switch off?","the large exhaust fan"},
 {"Vera switched the large exhaust fan off.","What did Vera switch off?","the large exhaust fan"},
 {"Vera turned on the water pump after lunch.","What did Vera turn on?","the water pump"},
 {"Vera turned the water pump on.","What did Vera turn on?","the water pump"},
 {"Vera took out the old wooden drawer.","What did Vera take out?","the old wooden drawer"},
 {"Vera wrote down the registration number.","What did Vera write down?","the registration number"},
 {"Vera wrote the registration number down.","What did Vera write down?","the registration number"},
 {"Vera picked up the wrench, not the hammer.","What did Vera pick up?","the wrench"},
 {"Vera did not repair the damaged pump.","What did Vera repair?",NULL},
 {"Vera repaired the damaged pump. Mira repaired the switch.","What did Vera repair?","the damaged pump"},
 {"Vera repaired the damaged pump. Vera repaired the fuse.","What did Vera repair?",NULL},
 {"Vera repaired the damaged pump. Mira repaired the fuse.","Who repaired the fuse?","Mira"},
 {"The old water pump was repaired by Vera. The steel valve was repaired by Mira.","What did Vera repair?","The old water pump"},
 {"Vera planned to repair the damaged pump.","What did Vera repair?",NULL},
 {"If Vera repaired the damaged pump, the unit would start.","What did Vera repair?",NULL},
 {"Mira claimed that Vera repaired the damaged pump.","What did Vera repair?",NULL},
 {"Vera repaired the damaged pump after lunch.","Where did Vera repair the damaged pump?",NULL},
 {"Vera repaired the damaged pump in the workshop.","When did Vera repair the damaged pump?",NULL},
 {"Mira repaired the damaged pump with Vera.","How did Mira repair the damaged pump?",NULL},
 {"Vera repaired the damaged pump with a wrench.","Where did Vera repair the damaged pump?",NULL},
 {"Vera left the station on Tuesday.","When did Vera leave the station?","Tuesday"},
 {"Vera traveled from the northern village to the southern city.","Where did Vera travel from?","the northern village"},
 {"Vera traveled from the northern village to the southern city.","Where did Vera travel to?","the southern city"},
 {"Vera traveled from the northern village to the southern city in winter.","When did Vera travel from the northern village to the southern city?","winter"},
 {"Vera photographed a brightly colored sparrow in the garden.","Which bird did Vera photograph?","a brightly colored sparrow"},
 {"Vera photographed a brightly colored sparrow in the garden.","Which fish did Vera photograph?",NULL},
 {"The old wooden bridge collapsed after the storm.","What collapsed after the storm?","The old wooden bridge"},
 {"The old wooden bridge collapsed after the storm.","When did the old wooden bridge collapse?","after the storm"},
 {"Mira has painted the southern wall.","What has Mira painted?","the southern wall"},
 {"Mira was painting the southern wall.","What was Mira painting?","the southern wall"},
 {"Mira will paint the southern wall.","What will Mira paint?","the southern wall"},
 {"Mira will paint the southern wall.","What did Mira paint?",NULL},
 {"The switch is in the southern room.","Where is the switch?","the southern room"},
 {"The southern wall was green.","What was green?","The southern wall"},
 {"The southern wall was green.","What was the southern wall?","green"},
 {"Mira had a brass key.","What did Mira have?","a brass key"},
 {"Mira had a brass key.","Who had a brass key?","Mira"},
 {"Vera repaired the rusty water pump with a wrench.","With what did Vera repair the rusty water pump?","a wrench"},
 {"Vera repaired the rusty water pump with a wrench.","What did Vera repair the rusty water pump with?","a wrench"},
 {"After the second inspection, Vera repaired the rusty water pump in the workshop.","Where did Vera repair the rusty water pump after the second inspection?","the workshop"},
};
static bool value_matches(const Evidence*e,const char*want){
 if(!want)return e->n!=1;
 if(e->n!=1)return false;
 return chat_equal(e->e[0].value,want);
}
int main(void){
 MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};MdChat*c=md_chat_open(&cfg);assert(c);size_t pass=0,total=0;
 for(size_t i=0;i<sizeof cases/sizeof *cases;i++){
   const WhCase*x=cases+i;Evidence e={0};bool polar=false;
   bool ok=reading_wh_growth(&c->knowledge,x->body,x->q,&e,&polar);
   bool good=ok&&!polar&&value_matches(&e,x->answer),proof=true;
   for(size_t j=0;j<e.n;j++)proof&=hm_source_valid(x->body,e.e[j].document);
   if(!good||!proof){fprintf(stderr,"wh growth %zu %s =>",i,x->q);for(size_t j=0;j<e.n;j++)fprintf(stderr," [%s]",e.e[j].value);fprintf(stderr," expected [%s] proof=%d\n",x->answer?x->answer:"",(int)proof);}
   total+=2;pass+=good;pass+=proof;evidence_free(&e);
 }
 md_chat_close(c);printf("HDS WH growth direct/source %zu/%zu\n",pass,total);return pass==total?0:1;
}
