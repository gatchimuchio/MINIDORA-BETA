/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
static int fails;
static void check(const MdChatConfig*cfg,const char*b,const char*q,const char*want){
    MdChat*c=md_chat_open(cfg);assert(c);ChatBuf input={0};cb_fmt(&input,"Passage: %s\nQuestion: %s",b,q);
    MdChatReply r={0};bool ok=md_chat_turn(c,input.s,&r);
    bool matched=want?(r.resolved&&r.text&&strstr(r.text,want)):(!r.resolved&&r.text&&strstr(r.text,"cannot be established"));
    if(!ok||!matched||!r.decision_actions||r.web_searches){fprintf(stderr,"partial runtime: %s => %s expected %s\n",q,r.text?r.text:"none",want?want:"unresolved");fails++;}
    md_chat_reply_free(&r);free(input.s);md_chat_close(c);
}
int main(void){
    MdChatConfig c={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    check(&c,"Mira owns a shop and is going to move. The shop opens at nine.","When does the shop open?","nine");
    check(&c,"Mira was a teacher and was preparing to retire. Omar was taller than Taro.","Was Taro shorter than Omar?","Yes");
    check(&c,"Mira was a teacher and was reading the book. Omar had no children.","Was Omar childless?","Yes");
    check(&c,"Mira was a teacher and was walking to school. The key is contained in the box.","Does the box contain the key?","Yes");
    check(&c,"Mira was a teacher and was reading the book. Omar designed the bridge.","Was Omar the designer of the bridge?","Yes");
    check(&c,"Mira washed the cup and had to rest. The cat slept under the bed.","Was the cat under the bed?","Yes");
    check(&c,"Omar bought a bicycle and had to leave. Mira has five pencils.","Does Mira have more than three pencils?","Yes");
    check(&c,"Omar bought a bicycle and had to leave. Mira was incapable of swimming.","Could Mira swim?","No");
    check(&c,"Omar bought a bicycle and had to leave. Mira is a member of the chess club.","Does Mira belong to the chess club?","Yes");
    check(&c,"Omar bought a bicycle and had to leave. Mira was a doctor. Taro was Mira's father.","Was Mira Taro's child?","Yes");
    check(&c,"Mira was a teacher and was going to retire. Mira was not a teacher.","Was Mira a teacher?",NULL);
    if(fails)return 1;
    puts("partial runtime 11 fixtures passed");return 0;
}
