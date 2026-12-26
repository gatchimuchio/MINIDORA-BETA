/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
static size_t pass,count;
static void t(MdChat*c,const char*s,const char*want,bool resolved){
    size_t before=c->turn_count;
    MdChatReply r={0};bool ok=md_chat_turn(c,s,&r);
    bool good=ok&&r.resolved==resolved&&r.text&&strstr(r.text,want)&&r.decision_actions&&!r.web_searches&&c->turn_count==before+1;
    if(!good)fprintf(stderr,"FAIL context runtime %s => %s\n",s,r.text?r.text:"none");
    count++;pass+=good;md_chat_reply_free(&r);
}
int main(void){
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);assert(c);
    t(c,"Passage: Mara bought a lamp on Monday. Mara bought a vase on Tuesday.\nQuestion: What did Mara buy on Monday?","lamp",true);
    t(c,"And on Tuesday?","vase",true);
    t(c,"Passage: Mara bought a lamp in Paris.\nQuestion: What did Mara buy?","lamp",true);
    t(c,"Was that in Paris?","Yes",true);
    t(c,"Passage: Mara bought a lamp. Then Mara opened the door.\nQuestion: What did Mara buy?","lamp",true);
    t(c,"What happened next?","opened the door",true);
    t(c,"Passage: Mara said, \"Close the gate.\"\nQuestion: What did Mara say?","Close the gate",true);
    t(c,"Who said that?","Mara",true);
    t(c,"Passage: Mara bought a lamp on Monday.\nQuestion: What did Mara do?","bought a lamp",true);
    t(c,"When?","Monday",true);
    t(c,"Passage: Mara lived in Paris. Mara bought a lamp.\nQuestion: Where did Mara live?","Paris",true);
    t(c,"When did she live?","cannot be established",false);
    t(c,"What did she buy?","lamp",true);
    md_chat_close(c);printf("context public entry %zu/%zu\n",pass,count);return pass==count?0:1;
}
