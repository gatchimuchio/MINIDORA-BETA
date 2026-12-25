/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
bool reading_retrieval_query(const Knowledge *k,const char *body,const char *question,const char *previous_question,const char *previous_answer,Evidence *out,bool *polar);
typedef struct{const char *body,*question,*expected;} Test;
static int retrieval_test(void){
    Knowledge k={0};
    if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL)){fprintf(stderr,"kb open failed\n");return 1;}
    const Test cases[]={
        {"The robotics club met on Friday in the library. Morgan repaired a broken motor. Elena organised the spare parts.","Who repaired the motor?","Morgan"},
        {"Amos visited friends in November. On Tuesday, he met Marla in the cafe. He took his dog to the park on Thursday.","Where did he meet Marla?","cafe"},
        {"The tunnel opened in March 1993. The bridge was repaired in May 2007.","When was the tunnel opened?","March 1993"},
        {"Leah picked five pears and two peaches. Ada baked a loaf of bread.","How many pears did Leah pick?","five"},
        {"Tim wore a wool coat because the wind was freezing.","Why did Tim wear a wool coat?","because the wind was freezing"},
        {"Zoe packed a thick scarf and a flashlight. Miles packed a bowl.","What did Zoe pack?","thick scarf"},
        {"Iris finished the mural by mixing pigment with oil.","How did Iris finish the mural?","by mixing pigment with oil"},
        {"The employee named Rina manages the store. Her favorite color is blue.","What color is her favorite?","blue"},
        {"Emilia carried the basket across the field.","Did Emilia carry the basket?","一致"},
        {"Emilia did not carry the basket across the field.","Did Emilia carry the basket?","不一致"},
        {"Nadia brought a lamp. No evidence about any other person.","Where did Ben travel?",NULL},
        {"The ravens rested near the creek and the dogs waited by the porch.","Where did the ravens rest?","creek"},
        {"George was a mechanic for fifteen years.","What was George's job?","mechanic"},
    };
    int fails=0;
    for(size_t i=0;i<sizeof cases/sizeof *cases;i++){
        Evidence e={0};bool polar=false;
        bool ok=reading_retrieval_query(&k,cases[i].body,cases[i].question,NULL,NULL,&e,&polar);
        const char*v=e.n?e.e[0].value:NULL;
        bool pass=ok&&((!cases[i].expected&&!v)||(v&&cases[i].expected&&strstr(v,cases[i].expected)));
        printf("%s %s -> %s expected %s\n",pass?"PASS":"FAIL",cases[i].question,v?v:"<none>",cases[i].expected?cases[i].expected:"<none>");
        fails+=!pass;evidence_free(&e);
    }
    kb_close(&k);
    return fails?1:0;
}


bool reading_grounded_reason(const Knowledge*,const char*,const char*,Evidence*,bool*);
static int reason_test(void){
 Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 90;
 struct {const char*body,*q,*expect;bool polar;} cases[]={
 {"The pilot returned after sunset.","Did the pilot return?", "一致",true},
 {"The pilot did not return after sunset.","Did the pilot return?", "反証",true},
 {"The pilot never returned after sunset.","Did the pilot return?", "反証",true},
 {"The pilot did not return after sunset.","Didn't the pilot return?", "一致",true},
 {"The pilot stayed outside because the door was locked.","Why did the pilot stay outside?","the door was locked",false},
 {"Because the door was locked, the pilot stayed outside.","Why did the pilot stay outside?","the door was locked",false},
 {"The road was flooded, so the hikers turned around.","Why did the hikers turn around?","The road was flooded",false},
 {"The road was flooded. Therefore the hikers turned around.","Why did the hikers turn around?","The road was flooded",false},
 {"The pilot left early to catch the bus.","Why did the pilot leave early?","to catch the bus",false},
 {"Nora opened the crate by cutting the tape.","How did Nora open the crate?","cutting the tape",false},
 {"Nora bought tea in the market.","Did Nora buy tea or coffee?","tea",false},
 {"Nora bought coffee in the market.","Did Nora buy tea or coffee?","coffee",false},
 {"Nora was tired after work.","Was Nora tired or happy?","tired",false},
 {"Alice repaired the clock yesterday.","Who repaired the clock, Alice or Bob?","Alice",false},
 {"Nora wanted to buy coffee.","Did Nora buy coffee?",NULL,false},
 {"If Nora bought coffee, she would share it.","Did Nora buy coffee?",NULL,false},
 {"Nora bought coffee. Nora did not buy coffee.","Did Nora buy coffee?",NULL,false},
 {"Nora bought coffee and tea.","Did Nora buy tea or coffee?",NULL,false},
 {"Nora went from the market.","Did Nora go to the market?",NULL,false},
 {"Nora has no dog.","Does Nora have a dog?","反証",true},
 {"Neri cleaned a lens or Dario polished a rail.","Did Dario polish a rail?",NULL,false},
 {"Neri cleaned a lens or Dario polished a rail.","Did Neri clean a lens?",NULL,false},
 {"The engineer was repairing the valve.","Did the engineer repair the valve?",NULL,false},
 {"The artist hoped to restore the painting before winter.","Did the artist restore the painting?",NULL,false},
 {"The clerk believed that the parcel was lost.","Was the parcel lost?",NULL,false},
 {"Mira bought a red scarf.","Did Mira purchase a red scarf?",NULL,false},
 {"The elderly red-haired gardener carried a watering can. The young red-haired gardener carried a suitcase.","Did the red-haired gardener carry a watering can?",NULL,false},
 {"The gardener repaired a fence. He met a doctor. He purchased a compass.","Did he buy a compass?",NULL,false},
 {"\"The latch is broken,\" said Mira to Dario.","Is the latch broken?",NULL,false},
 {"Mira was 15 years old. Dario was 12 years old.","Was Mira older than Dario?","一致",true},
 {"Mira was 15 years old. Dario was 12 years old.","Was Dario older than Mira?","反証",true},
 {"Mira was 15 years old. Dario was 12 years old.","Who was older, Mira or Dario?","Mira",false},
 {"The pole is 1.5 meters tall. The tower is 160 cm tall.","Which is taller, the pole or the tower?","the tower",false},
 {"Mira weighed 60 kg. Dario weighed 72 kg.","Was Mira lighter than Dario?","一致",true},
 {"Mira was 15 years old. Dario was 12 months old.","Was Mira older than Dario?",NULL,false},
 {"Mira was 15 years old. Mira was 16 years old. Dario was 12 years old.","Was Mira older than Dario?",NULL,false},
 };
 size_t fail=0;
 for(size_t i=0;i<sizeof cases/sizeof *cases;i++){
 Evidence e={0};bool polar=false;
 bool ok=reading_grounded_reason(&k,cases[i].body,cases[i].q,&e,&polar);
 const char*got=e.n?e.e[0].value:NULL;
 bool pass=ok&&((!cases[i].expect&&!e.n)||(got&&cases[i].expect&&!strcmp(got,cases[i].expect)&&polar==cases[i].polar));
 printf("%s %s => %s [%s]\n",pass?"PASS":"FAIL",cases[i].q,got?got:"<unresolved>",cases[i].expect?cases[i].expect:"<unresolved>");
 fail+=!pass;evidence_free(&e);
 }
 kb_close(&k);return (int)fail;
}


#include <assert.h>
size_t reading_context_alternatives(const Knowledge*,const char*,const ReadIndex*,const char*,char**,size_t);
static size_t context_case(const Knowledge*k,const char*body,ReadIndex*i,const char*q,const char*expect){
    char*out[16]={0};size_t n=reading_context_alternatives(k,body,i,q,out,16);bool yes=false;
    printf("%s => %zu candidates\n",q,n);
    for(size_t j=0;j<n;j++){puts(out[j]);if(expect&&!strcmp(out[j],expect))yes=true;free(out[j]);}
    if(expect)assert(yes);
    return n;
}
static void context_test(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const char*body="Nina found a copper key. She gave Bruno the key. Bruno lived in Lyon. The red suitcase was opened on Tuesday.";
    ReadIndex i={.recent_question="Who found the copper key?",.recent_answer="Nina"};
    assert(context_case(&k,body,&i,"Where did she go?","Where did Nina go?"));
    i=(ReadIndex){.recent_question="What did Nina find?",.recent_answer="a copper key"};
    assert(context_case(&k,body,&i,"Who did she give it to?","Who did Nina give the copper key to?"));
    assert(context_case(&k,body,&i,"Where did it come from?","Where did the copper key come from?"));
    assert(context_case(&k,body,&i,"When?","When did Nina find the copper key?"));
    i=(ReadIndex){.recent_question="Where did Bruno live?",.recent_answer="Lyon"};
    assert(context_case(&k,body,&i,"How long did he stay there?","How long did Bruno stay in Lyon?"));
    i=(ReadIndex){.recent_question="Where did Nina live?",.recent_answer=NULL};
    assert(context_case(&k,body,&i,"And Bruno?","Where did Bruno live?"));
    i=(ReadIndex){.recent_question="When did the red suitcase open?",.recent_answer=NULL,.question_focus="the red suitcase"};
    assert(context_case(&k,body,&i,"Was it locked?","Was the red suitcase locked?"));
    i=(ReadIndex){.recent_question="Who found the copper key?",.recent_answer="NotInSource"};
    assert(context_case(&k,body,&i,"Did she go?",NULL)==0);
    i=(ReadIndex){.recent_question="Who found the copper key?"};
    i.accepted.n=1;i.accepted.items[0]=(ResultItem){RESULT_SOURCE_ANSWER,"Who found the copper key?","answer","Nina","trusted",true,"Nina found a copper key."};
    assert(context_case(&k,body,&i,"Where did she go?","Where did Nina go?"));
    kb_close(&k);
}

int main(void){int x=retrieval_test()+reason_test();context_test();return x!=0;}
