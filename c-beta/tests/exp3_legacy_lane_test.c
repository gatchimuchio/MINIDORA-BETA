/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
static size_t pass,total;
static void expect(bool x,const char*name){
    total++;if(x)pass++;else fprintf(stderr,"FAIL legacy lane %s\n",name);
}
static void run(MdChat*c,const char*q,const char*value,bool resolved){
    size_t n=c->turn_count;MdChatReply r={0};bool ok=md_chat_turn(c,q,&r);
    expect(ok&&r.resolved==resolved&&r.text&&strstr(r.text,value)&&r.decision_actions&&!r.web_searches,q);
    expect(c->turn_count==n+1,"exactly one visible turn");
    md_chat_reply_free(&r);
}
static bool accepted(const ReadIndex*i,const char*result){
    for(size_t j=0;j<i->accepted.n;j++)if(chat_equal(i->accepted.items[j].value,result))return true;
    return false;
}
int main(void){
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);assert(c);
    run(c,"Passage: Mara is taller than Nora. Nora is taller than Jules. Mara worked at the clinic.\nQuestion: Is Mara taller than Jules?","Yes",true);
    expect(c->legacy_reading&&c->legacy_reading->index.items!=c->reading_index.items&&c->legacy_reading->index.graph!=c->reading_index.graph,"independent source ownership");
    expect(!c->legacy_reading->index.accepted.n&&accepted(&c->reading_index,"Yes"),"extension success does not enter legacy acceptance");
    expect(c->legacy_reading_decision.prior.value&&c->decision.prior.value&&c->legacy_reading_decision.prior.value!=c->decision.prior.value,"independent decision session");
    run(c,"Where did Mara work?","clinic",true);
    expect(c->legacy_reading->index.accepted.n==1&&accepted(&c->legacy_reading->index,"clinic")&&!accepted(&c->legacy_reading->index,"Yes")&&accepted(&c->reading_index,"Yes")&&accepted(&c->reading_index,"clinic"),"legacy adopts its own answer and extension retains visible answer");
    run(c,"Passage: Kara was given a small lantern by Noah. The lantern was then returned.\nQuestion: Who was the lantern given to?","Kara",true);
    expect(accepted(&c->legacy_reading->index,"Noah")&&accepted(&c->reading_index,"Kara")&&!accepted(&c->reading_index,"Noah"),"proved wrong role is corrected without changing legacy");
    run(c,"Passage: Marin bought a silver kettle.\n\nMarin bought a red scarf.\nQuestion: In the third paragraph, what did Marin buy?","cannot be established",false);
    expect(c->legacy_reading->index.accepted.n==1&&c->reading_index.accepted.n==0,"explicit region constraint remains authoritative");
    run(c,"Passage: Jonas lives in Rome.\nQuestion: Where does Jonas live?","Rome",true);
    expect(accepted(&c->legacy_reading->index,"Rome")&&!accepted(&c->legacy_reading->index,"Noah")&&accepted(&c->reading_index,"Rome"),"fresh source discards old source coordinates");
    run(c,"Thank you.","Thank you",false);
    expect(!c->legacy_reading_active&&c->reading_active,"extended acknowledgment scope does not mutate legacy ownership");
    run(c,"Where does Jonas live?","Rome",true);
    expect(!c->legacy_reading_active&&c->legacy_reading->index.accepted.n==1,"extension-only continuation does not run legacy again");
    md_chat_close(c);printf("legacy reading preservation %zu/%zu\n",pass,total);return pass==total?0:1;
}
