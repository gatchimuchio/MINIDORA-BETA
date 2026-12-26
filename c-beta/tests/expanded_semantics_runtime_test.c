/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
static int failures;
static void run(MdChat*c,const char*q,const char*expect,bool resolved){
    MdChatReply r={0};
    bool ok=md_chat_turn(c,q,&r);
    if(!ok||r.resolved!=resolved||!r.decision_actions||r.web_searches||
       !r.text||!(resolved?strstr(r.text,expect):strstr(r.text,"cannot be established"))){
        fprintf(stderr,"SEMANTIC_RUNTIME: %s -> %s (resolved=%d; expect=%s/%d)\n",q,r.text?r.text:"none",r.resolved,expect,resolved);failures++;
    }
    md_chat_reply_free(&r);
}
int main(void){
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);assert(c);
    run(c,"Passage: Mira explained that the bridge was closed.\nQuestion: What did Mira explain?","bridge was closed",true);
    run(c,"Passage: Kei wanted to repair the window.\nQuestion: What did Kei want to do?","repair the window",true);
    run(c,"Passage: Nora planned to travel to Paris.\nQuestion: What did Nora plan?","travel to Paris",true);
    run(c,"Passage: Mira believed that the bridge was closed.\nQuestion: Did Mira believe that the bridge was closed?","Yes",true);
    run(c,"Passage: Mavis was tired.\nQuestion: True or false: Mavis was tired","Yes",true);
    run(c,"True or false: Mavis was not tired","No",true);
    run(c,"Passage: The clinic is in Rome.\nQuestion: Where is the clinic?","Rome",true);
    run(c,"Please tell me the location of the clinic","Rome",true);
    run(c,"Passage: A man said the station was closed.\nQuestion: Was the station closed?","",false);
    run(c,"Passage: Ava bought a bicycle. The bicycle was red.\nQuestion: What did Ava buy?","bicycle",true);
    run(c,"What color was she?","",false);
    md_chat_close(c);
    if(failures)return 1;
    puts("expanded semantic runtime 11 dialogue fixtures passed");return 0;
}
