/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
static size_t count,passed;
static void check(MdChat*c,const char*input,const char*want,bool resolved){
    MdChatReply r={0};bool ok=md_chat_turn(c,input,&r);
    bool good=ok&&r.resolved==resolved&&r.decision_actions&&!r.web_searches&&r.text&&
      (resolved?strstr(r.text,want):strstr(r.text,"cannot be established"));
    count++;if(good)passed++;else fprintf(stderr,"next runtime %s -> %s expected %s\n",input,r.text?r.text:"none",want);
    md_chat_reply_free(&r);
}
int main(void){
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);assert(c);
    check(c,"Passage: Kara was given a small lantern by Noah. The lantern was then returned.\nQuestion: Who was the lantern given to?","Kara",true);
    check(c,"Passage: Nils traveled from Oslo to Vienna.\nQuestion: Where did Nils travel to?","Vienna",true);
    check(c,"Passage: The apprentice transported the panel from the warehouse to the shed.\nQuestion: Where did the apprentice transport the panel from?","from the warehouse",true);
    check(c,"Passage: Marin bought a silver kettle.\n\nMarin bought a red scarf.\nQuestion: In the second paragraph, what did Marin buy?","red scarf",true);
    check(c,"Passage: Section 1: Tools\nMarin bought a chisel.\nSection 2: Fabrics\nMarin bought a scarf.\nQuestion: In the section titled Fabrics, what did Marin buy?","scarf",true);
    check(c,"Passage: Marin bought a silver kettle.\n\nMarin bought a red scarf.\nQuestion: In the third paragraph, what did Marin buy?","",false);
    check(c,"Passage: Vera is taller than Arlo. Arlo is taller than Finn.\nQuestion: Is Vera taller than Finn?","Yes",true);
    check(c,"Passage: If the switch is open then the motor is disconnected. The switch is open.\nQuestion: Is the motor disconnected?","Yes",true);
    check(c,"Passage: Name: North Station\nPlatform count: 5\nOperator: Midland Transit\nQuestion: What is the operator of North Station?","Midland Transit",true);
    check(c,"Passage: Mira was a teacher and was preparing to retire. Helena lives in Paris. Helena works in a library.\nQuestion: Where does Helena live?","Paris",true);
    check(c,"Where does she work?","library",true);
    check(c,"Passage: Mara painted the wall very carefully.\nQuestion: How did Mara paint the wall?","carefully",true);
    check(c,"Passage: Mara washed the cup and then dried the plate.\nQuestion: What did Mara dry?","plate",true);
    check(c,"Passage: Mira is the owner of the bakery. Mira bought a radio.\nQuestion: What did the bakery's owner buy?","radio",true);
    check(c,"Passage: Nora failed to cross because the bridge collapsed.\nQuestion: Why did Nora fail to cross?","bridge collapsed",true);
    md_chat_close(c);printf("next runtime %zu/%zu\n",passed,count);return passed==count?0:1;
}
