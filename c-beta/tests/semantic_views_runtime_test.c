/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
static int fails;
static void check(MdChat*c,const char*q,const char*expected,bool resolved){
    MdChatReply r={0};bool ok=md_chat_turn(c,q,&r);
    if(!ok||r.resolved!=resolved||!r.decision_actions||r.web_searches||!r.text||
       !(resolved?strstr(r.text,expected):strstr(r.text,"cannot be established"))){
        fprintf(stderr,"views runtime: %s -> %s (resolved=%d) expected %s/%d\n",q,r.text?r.text:"none",r.resolved,expected,resolved);fails++;
    }md_chat_reply_free(&r);
}
int main(void){
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);assert(c);
    check(c,"Passage: Helena lives in Paris. Matteo lives in Rome.\nQuestion: Where does Helena live?","Paris",true);
    MdChatReply r={0};assert(md_chat_turn(c,"Thanks.",&r));md_chat_reply_free(&r);
    check(c,"And Matteo","Rome",true);
    check(c,"Passage: At the harbor stood a lighthouse.\nQuestion: Where did a lighthouse stand?","harbor",true);
    check(c,"Passage: Nora discovered that the lamp was broken.\nQuestion: Was the lamp broken?","Yes",true);
    check(c,"Passage: The worker who repaired the gate opened a box.\nQuestion: What did the worker open?","box",true);
    check(c,"What did the worker repair?","gate",true);
    check(c,"Passage: A bridge was built by Mira.\nQuestion: Who built a bridge?","Mira",true);
    check(c,"Passage: The wagon was repaired by Nora and carried a package.\nQuestion: What did Nora carry?","",false);
    check(c,"Passage: Dario thinks that the room is empty.\nQuestion: Is the room empty?","",false);
    md_chat_close(c);
    if(fails)return 1;
    puts("semantic views runtime 9 dialogue fixtures passed");return 0;
}
