/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
typedef struct{const char*b,*q,*v;} Case;
int main(void){
 static const Case cases[]={
 {"Mara managed to open the gate.","Did Mara open the gate?","Yes"},
 {"Mara failed to open the gate.","Did Mara open the gate?","No"},
 {"Mara tried to open the gate.","Did Mara open the gate?",NULL},
 {"Mira cleaned the room and washed the dishes.","What two things did Mira do?","cleaned the room and washed the dishes"},
 {"Mira gave the key to Jonas.","To whom did Mira give the key?","Jonas"},
 {"Mira [1] worked at the clinic.","Where did Mira work?","clinic"},
 {"Mira (a nurse) worked at the clinic.","Did Mira work at the clinic?","Yes"},
 {"Mira (if approved) purchased a radio.","What did Mira purchase?",NULL},
 {"Mira claimed that the valve was lubricated before the restart was approved.","What happened before the restart was approved?",NULL},
 {"Mira gave the key to Jonas.","From whom did Mira receive the key?",NULL},
 {"Mara is taller than Nora. Nora is taller than Jules.","Is Mara taller than Jules?","Yes"},
 {"Mara switched the light off.","Did Mara switch off the light?","Yes"},
 {"Mira bought a radio. Jonas bought a clock.","Did both Mira and Jonas buy a radio?",NULL},
 {"Mara is taller than Nora.","Is Nora taller than Mara?","No"},
 {"Mira opened the gate, and Jonas repaired the motor.","What did Jonas repair?","motor"},
 {"Mira is the owner of the shop.","Who owns the shop?","Mira"},
 {"Mira is not a mechanic.","What is Mira's job?",NULL},
 {"Mira is 32 years old.","How old is Mira?","32 years"}
 };
 size_t passed=0;
 for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);assert(c);
    ChatBuf in={0};assert(cb_add(&in,"Passage: ")&&cb_add(&in,cases[j].b)&&cb_add(&in,"\nQuestion: ")&&cb_add(&in,cases[j].q));
    MdChatReply r={0};bool ok=md_chat_turn(c,in.s,&r);bool good=ok&&r.resolved==(cases[j].v!=NULL)&&r.decision_actions&&!r.web_searches&&r.text&&strstr(r.text,cases[j].v?cases[j].v:"cannot be established");
    if(!good)fprintf(stderr,"FAIL %zu %s -> %s\n",j+1,cases[j].q,r.text?r.text:"none");
    passed+=good;md_chat_reply_free(&r);free(in.s);md_chat_close(c);
 }
 printf("expanded ordinary-entry %zu/%zu\n",passed,sizeof cases/sizeof*cases);
 return passed==sizeof cases/sizeof*cases?0:1;
}
