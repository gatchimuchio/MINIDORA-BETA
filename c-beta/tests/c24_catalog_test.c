/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_catalog.h"
#include <assert.h>
#include <stdio.h>
/* Independent examples exercise meaning roles, not evaluation items. */
typedef struct {const char *body,*q,*value;bool polar;} Case;
static const Case cases[]={
 {"The repair crew came across a damaged valve.","What did the repair crew come across?","a damaged valve",false},
 {"Nell turned down the invitation.","What did Nell turn down?","the invitation",false},
 {"The stained panel was repaired by Quinn.","Who repaired the stained panel?","Quinn",false},
 {"The stained panel was repaired by Quinn.","What was repaired by Quinn?","The stained panel",false},
 {"The guide accompanied Lena.","Who did the guide accompany?","Lena",false},
 {"The clinic is headquartered in Bristol.","Where is the clinic headquartered?","Bristol",false},
 {"Ivo moved to a small coastal town.","Where did Ivo move?","a small coastal town",false},
 {"The endpoint is known as Willow.","What is the endpoint called?","Willow",false},
 {"The ancient bowl was named after Adele.","Who was the ancient bowl named after?","Adele",false},
 {"The committee's main goal is conservation. The goal of the team is education.","What is the goal of the team?","education",false},
 {"The venue of the recital is the old theater.","What is the venue of the recital?","the old theater",false},
 {"The robot's weight is 48 kilograms.","How heavy is the robot?","48 kilograms",false},
 {"The festival’s director is Tessa.","Who is the director of the festival?","Tessa",false},
 {"Dorian's employer was the workshop.","Who was Dorian's employer?","the workshop",false},
 {"The instrument is powered by compressed air.","What powers the instrument?","compressed air",false},
 {"The apprentice did not repair the switch.","Did the apprentice repair the switch?","反証",true},
 {"The switch was repaired by the apprentice.","Did the apprentice repair the switch?","一致",true},
 {"The apprentice repaired the switch. The apprentice did not repair the switch.","Did the apprentice repair the switch?",NULL,false},
 {"The apprentice might repair the switch.","Did the apprentice repair the switch?",NULL,false},
 {"The apprentice repaired the switch.","Does the apprentice repair the switch?",NULL,false},
 {"Mira reported the test results.","What did Mira report?","the test results",false},
 {"The workshop designed the red bracket. The workshop designed the blue bracket.","What did the workshop design?",NULL,false},
 {"The lamp is made of glass.","What is the lamp made of?","glass",false},
 {"The lamp is not made of glass.","Is the lamp made of glass?","反証",true},
 {"The technician gave up the project.","What did the technician give up?","the project",false},
 {"The analyst investigated the delay.","What did the analyst investigate?","the delay",false},
 {"The curator preserved the manuscript.","Was the manuscript preserved by the curator?","一致",true},
 {"The farmer harvested the potatoes.","What did the farmer harvest?","the potatoes",false},
 {"The report's author is Mina.","Who is the author of the report?","Mina",false},
 {"The report's author was Mina.","Who is the author of the report?",NULL,false},
 {"The museum is located in Oslo.","Where is the museum located?","Oslo",false},
 {"The museum was buried in Oslo.","Where was the museum located?",NULL,false},
};
int main(void){
    for(size_t i=0;i<sizeof cases/sizeof *cases;i++){
        const Case *c=cases+i;HmGraph g={.body=c->body};Evidence e={0};bool polar=false;
        assert(hm_catalog_project(NULL,&g,c->q,&e,&polar));
        bool ok=c->value?(e.n==1&&hm_same(c->value,e.e[0].value)&&polar==c->polar&&hm_source_valid(c->body,e.e[0].document)):!e.n;
        if(!ok)fprintf(stderr,"catalog %zu: %s => %s, expected %s\n",i+1,c->q,e.n?e.e[0].value:"(none)",c->value?c->value:"(none)");
        assert(ok);evidence_free(&e);
    }
    printf("relation catalog: %zu independently authored source/role cases\n",sizeof cases/sizeof *cases);
    return 0;
}
