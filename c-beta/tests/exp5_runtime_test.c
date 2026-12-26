/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
typedef struct{const char*b,*q,*a;bool resolved;}Case;
static const Case cases[]={
 {"The capital of Norvia is Elar.","What is the capital of Norvia?","Elar",true},
 {"Norvia's capital is Elar.","What is Norvia's capital?","Elar",true},
 {"The bridge built by Mira collapsed.","Who built the bridge?","Mira",true},
 {"Mira worked from March 2020 until May 2021.","How many months did Mira work?","14",true},
 {"The festival ran from 2020-02-28 until 2020-03-01.","How many days did the festival run?","2",true},
 {"70% of students passed.","What percentage of students passed?","70",true},
 {"The bicycle was priced at €25.","How much did the bicycle cost?","25",true},
 {"Mira was born in Paris.","Could you tell me where Mira was born?","Paris",true},
 {"Mira bought the lamp.","Do you know whether Mira bought the lamp?","Yes",true},
 {"Neri was a technician. Neri was not a technician. The technician calibrated a compass.","What did Neri calibrate?","cannot be established",false},
 {"Iona is a supervisor. The supervisor inspected a valve.","What did Iona inspect?","cannot be established",false},
 {"The apprentice varnished a chair. It crumbled.","What crumbled?","chair",true},
 {"Mira sold the bicycle to Rowan.","Did Rowan buy the bicycle from Mira?","Yes",true},
 {"Mira is the mother of Nora. Nora is the mother of Taro.","Is Mira the grandmother of Taro?","Yes",true},
 {"Mira lives in Redwood. Redwood is in Norvia.","Does Mira live in Norvia?","Yes",true}
};
int main(void){
 MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};MdChat*c=md_chat_open(&cfg);assert(c);size_t pass=0;
 for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
   ChatBuf b={0};cb_fmt(&b,"Passage: %s\nQuestion: %s",cases[j].b,cases[j].q);
   MdChatReply r={0};bool ok=md_chat_turn(c,b.s,&r);bool good=ok&&r.resolved==cases[j].resolved&&r.text&&strstr(r.text,cases[j].a)&&r.decision_actions&&!r.web_searches;
   if(!good)fprintf(stderr,"FAIL exp5 runtime %s => %s expected %s resolved %d/%d\n",b.s,r.text?r.text:"none",cases[j].a,r.resolved,cases[j].resolved);
   pass+=good;md_chat_reply_free(&r);free(b.s);
 }
 md_chat_close(c);printf("exp5 ordinary input %zu/%zu\n",pass,sizeof cases/sizeof*cases);return pass==sizeof cases/sizeof*cases?0:1;
}
