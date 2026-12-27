/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp6_wh_conjunction(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*a,*z;}Test;
static const Test tests[]={
 {"Mira bought the lamp in Paris on Monday.","When and where did Mira buy the lamp?","Monday","Paris"},
 {"Mira bought the lamp in Paris on Monday.","Where and when did Mira buy the lamp?","Paris","Monday"},
 {"Nora repaired the gate at the workshop on Tuesday.","When and where did Nora repair the gate?","Tuesday","workshop"},
 {"Mira bought the lamp in Paris. Mira bought the lamp on Monday.","When and where did Mira buy the lamp?",NULL,NULL},
 {"Mira bought the lamp in Paris on Monday. Mira bought the lamp in Rome on Tuesday.","When and where did Mira buy the lamp?",NULL,NULL},
 {"Mira bought the lamp in Paris on Monday. Mira bought the lamp in Rome.","When and where did Mira buy the lamp?",NULL,NULL},
 {"Mira bought the lamp in Paris on Monday.","When and where did Nora buy the lamp?",NULL,NULL},
 {"Mira bought the lamp in Paris.","When and where did Mira buy the lamp?",NULL,NULL},
 {"Mira bought the lamp in Paris on Monday.","Where did Mira buy the lamp?",NULL,NULL},
 {"Mira bought the lamp in Paris on Monday.","Which and when did Mira buy the lamp?",NULL,NULL},
 {"Mira bought the lamp in Paris on Monday.","Where and when did she buy the lamp?",NULL,NULL},
 {"Mira bought the lamp in Paris and Mira bought the lamp on Monday.","When and where did Mira buy the lamp?",NULL,NULL}
};
int main(void){
 MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};MdChat*c=md_chat_open(&cfg);assert(c);size_t pass=0;ReadIndex idx={0};
 for(size_t j=0;j<sizeof tests/sizeof*tests;j++){
    Evidence e={0};bool p=false;bool ok=reading_exp6_wh_conjunction(&c->knowledge,tests[j].b,&idx,tests[j].q,&e,&p);
    const char*a=e.n?strstr(e.e[0].value,tests[j].a?tests[j].a:""):NULL;
    bool good=ok&&!p&&(tests[j].a?(e.n==1&&a&&strstr(a,tests[j].z)):!e.n);
    if(!good)fprintf(stderr,"FAIL conjunction %zu %s => %s\n",j,tests[j].q,e.n?e.e[0].value:"none");
    pass+=good;evidence_free(&e);
 }
 size_t count=sizeof tests/sizeof*tests;printf("conjoined questions %zu/%zu\n",pass,count);
 static const struct{const char*q,*v;} ordinary[]={
  {"Passage: Mira bought the lamp in Paris on Monday.\nQuestion: When and where did Mira buy the lamp?","Monday; Paris"},
  {"Passage: Nora repaired the gate at the workshop on Tuesday.\nQuestion: When and where did Nora repair the gate?","Tuesday; workshop"},
  {"Passage: Mira bought a red book. Mira bought a blue book.\nQuestion: How many books did Mira buy?","2"},
  {"Passage: Mira bought seven books. Nora bought three books.\nQuestion: How many more books did Mira buy than Nora?","4"},
  {"Passage: Mira bought seven books. Nora bought three books.\nQuestion: How many fewer books did Nora buy than Mira?","4"},
  {"Passage: The members of the team were Mira, Nora and Robin.\nQuestion: How many members were in the team?","3"}
 };
 size_t actual=0;
 for(size_t j=0;j<sizeof ordinary/sizeof*ordinary;j++){
   MdChatReply r={0};bool ok=md_chat_turn(c,ordinary[j].q,&r);
   bool good=ok&&r.resolved&&r.text&&chat_equal(r.text,ordinary[j].v)&&r.decision_actions&&!r.web_searches;
   if(!good)fprintf(stderr,"FAIL exp6 ordinary %s => %s\n",ordinary[j].q,r.text?r.text:"none");
   actual+=good;md_chat_reply_free(&r);
 }
 md_chat_close(c);printf("exp6 ordinary entry %zu/%zu\n",actual,sizeof ordinary/sizeof*ordinary);
 return pass==count&&actual==sizeof ordinary/sizeof*ordinary?0:1;
}
