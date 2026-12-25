/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_quote_roles(const Knowledge*,const char*,const char*,Evidence*);
static int quote_tests(void){
 struct{const char*b,*q,*a;} c[]={
 {"Nora said, \"The shed is locked.\"","What did Nora say?","The shed is locked."},
 {"\"Bring the red lantern,\" said Mira.","Who said bring the red lantern?","Mira"},
 {"Mira asked Dario, \"Where is the blue lantern?\"","Who asked where the blue lantern is?","Mira"},
 {"\"Close the gate,\" Mira told Dario.","Who told Dario to close the gate?","Mira"},
 {"\"Close the gate,\" Mira told Dario.","Who did Mira tell?","Dario"},
 {"Nora said, \"The shed is locked.\"","Is the shed locked?",NULL},
 {"Nora said \"yes\" and \"no\".","What did Nora say?",NULL},
 {"Mira said, \"Take the red lantern.\" Dario said, \"Take the red lantern.\"","Who said take the red lantern?",NULL},
 {"\"Bring the red lantern,\" she said.","Who said bring the red lantern?",NULL},
 {"Mira said, \"The gate is closed.\"","Who said the roof is closed?",NULL},
 {"\"Open the blue door,\" whispered Ada.","Who whispered open the blue door?","Ada"},
 {"The clerk said, “The shop closes at eight.”","What did the clerk say?","The shop closes at eight."},
 };
 int n=0;for(size_t i=0;i<sizeof c/sizeof*c;i++){Evidence e={0};bool ok=reading_quote_roles(NULL,c[i].b,c[i].q,&e);const char*v=e.n?e.e[0].value:NULL;bool pass=ok&&((!v&&!c[i].a)||(v&&c[i].a&&!strcmp(v,c[i].a)));printf("%s %s -> %s expected %s\n",pass?"PASS":"FAIL",c[i].q,v?v:"none",c[i].a?c[i].a:"none");n+=!pass;evidence_free(&e);}return n!=0;
}

static int paraphrase_tests(void){
 Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
 struct {const char *body,*q,*expected;} cases[]={
 {"Marta bought a compass at the market.","What did Marta purchase?", "What did Marta buy?"},
 {"The mechanic repaired the automobile behind the workshop.","Who repaired the car?", "Who repaired the automobile?"},
 {"Inez met her physician in Lyon.","Where did Inez meet her doctor?", "Where did Inez meet her physician?"},
 {"The orchestra began its rehearsal in the theater.","Where did the orchestra commence its rehearsal?", "Where did the orchestra begin its rehearsal?"},
 {"Rina watched a film at the library.","Where did Rina watch a movie?", "Where did Rina watch a film?"},
 {"Inez met her physician in Lyon.","Where did Alice meet her doctor?",NULL},
 {"Inez met her physician in Lyon.","Did Inez meet a doctor?",NULL},
 {"Inez met her physician in Lyon.","Did Inez meet a doctor or dentist?",NULL},
 {"The physician waited in Lyon. Ben read a magazine.", "Where did Ben meet his doctor?",NULL},
 {"Marta bought a compass at the market.","What word means purchase?",NULL},
 {"The bank stood beside a pond. The bank accepted deposits from Salma.","Where did Salma put her savings?",NULL}
 };
 size_t fail=0;for(size_t i=0;i<sizeof cases/sizeof *cases;i++){
   char*out[24]={0};size_t n=reading_lexical_alternatives(&k,cases[i].body,cases[i].q,out,24);bool got=false;
   printf("%s -> %zu\n",cases[i].q,n);
   for(size_t j=0;j<n;j++){printf("  %s\n",out[j]);if(cases[i].expected&&chat_equal(out[j],cases[i].expected))got=true;free(out[j]);}
   bool pass=cases[i].expected?got:n==0;printf("%s\n",pass?"PASS":"FAIL");fail+=!pass;
 }
 kb_close(&k);return fail!=0;
}

typedef struct{const char *source,*q,*want;} Case;
static int temporal_tests(void){
  Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
  Case cases[]={
    {"After finishing school, Alice joined a band.","What did Alice do after finishing school?","joined a band"},
    {"Alice went home before Bob arrived.","What happened before Bob arrived?","Alice went home"},
    {"After dinner, boats departed.","What happened after dinner?","boats departed"},
    {"Alice walked. Then Alice collected stamps.","What did Alice do after Alice walked?","collected stamps"},
    {"Alice gathered samples. After that, Alice opened the envelope.","What did Alice do after Alice gathered samples?","opened the envelope"},
    {"Before Alice went home, Bob left the room.","Did Alice go home after Bob left the room?","一致"},
    {"Before Alice went home, Bob left the room.","Did Alice go home before Bob left the room?","反証"},
    {"Alice walked to the shop after Bob left. Alice walked to the shop before Bob left.","Did Alice walk to the shop after Bob left?",NULL},
    {"Alice departed in 1942. Bob arrived in 1961.","Did Alice depart before Bob arrived?","一致"},
    {"Alice departed in 1942. Bob arrived in 1961.","Which happened first, Alice departed or Bob arrived?","Alice departed"},
    {"In 1978, Alice registered.","When did Alice register?","1978"},
    {"Alice registered on March 12, 1978.","What year did Alice register?","1978"},
    {"Alice registered on March 12, 1978.","What month did Alice register?","March"},
    {"Alice registered on May 12, 1978.","What date did Alice register?","May 12, 1978"},
    {"Alice registered on Monday.","When did Alice register?","Monday"},
    {"Alice registered at 7:30 pm.","What time did Alice register?","7:30 pm"},
    {"Alice registered at noon.","What time did Alice register?","noon"},
    {"Alice first collected stamps.","What did Alice do first?","collected stamps"},
    {"Finally, Alice joined a band.","What did Alice do last?","joined a band"},
    {"It was the flood. The road opened.","What happened after the flood?",NULL},
    {"Alice left after dinner. Bob returned after dinner.","What happened after dinner?",NULL},
    {"Alice left after dinner. Bob returned after dinner.","What did Alice do after dinner?","left"},
    {"Alice left; Bob returned on Friday.","When did Alice leave?",NULL},
    {"Alice left before 1991.","When did Alice leave?","before 1991"},
    {"If Alice left before Bob came, he would be alone.","Did Alice leave before Bob came?",NULL},
    {"Alice collected stamps. Bob drove home.","What happened after Alice collected stamps?",NULL},
    {"The project began 2000 units behind schedule.","When did the project begin?",NULL},
    {"Alice joined a band in 1978 and registered in 1985.","When did Alice join a band?",NULL}
  };
  int err=0;
  for(size_t i=0;i<sizeof(cases)/sizeof(*cases);i++){
    Evidence e={0};bool polar=false;
    bool ok=reading_temporal_reason(&k,cases[i].source,cases[i].q,&e,&polar);
    const char *got=e.n?e.e[0].value:NULL;
    if(!ok||(!got!=!cases[i].want)||(got&&cases[i].want&&strcmp(got,cases[i].want))){
      fprintf(stderr,"%zu %s: want=%s got=%s\n",i,cases[i].q,cases[i].want?cases[i].want:"NULL",got?got:"NULL");err++;
    }
    evidence_free(&e);
  }
  kb_close(&k);
  printf("%zu checks, %d failures\n",sizeof(cases)/sizeof(*cases),err);return err?1:0;
}

static int overview_tests(void){
Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
const struct{const char*body,*q,*expect;} tests[]={
 {"Title: A Tale of Boats\nBy Ann Miller\nA wooden boat lies by a river.","What is the title of this passage?","A Tale of Boats"},
 {"Title: A Tale of Boats\nBy Ann Miller\nA wooden boat lies by a river.","Who wrote the passage?","Ann Miller"},
 {"The report is titled Ocean Currents. Waves carry energy.","What is the title of the report?","Ocean Currents"},
 {"The author is Sam Doyle. The article concerns water travel.","Who is the author? ","Sam Doyle"},
 {"The author is Sam Doyle. The article concerns water travel.","Who is the author of the article?","Sam Doyle"},
 {"The story is about a fox and a rabbit. They share food.","What is the story about?","a fox and a rabbit"},
 {"Maria worked in a factory. She went home slowly. Maria baked a cake for her sister.","Who is the main character in the story?","Maria"},
 {"Maria worked in a factory. She went home slowly. Maria baked a cake for her sister.","Who is the story about?","Maria"},
 {"Pollination allows plants to reproduce. Pollination depends on different animals. Many plants need insects.","What is the passage mainly about?","Pollination"},
 {"In 1995, Nia moved to a farm. She began growing rice.","When does the story take place?","1995"},
 {"In a small village, Nia lived with her aunt. She grew rice.","Where does the story take place?","a small village"},
 {"The story takes place in May 1992. A traveler came home.","When does the story take place?","May 1992"},
 {"The three minerals are quartz, mica, and feldspar. The map is old.","What are the three minerals?","quartz, mica, and feldspar"},
 {"The minerals include quartz and mica. The map is old.","List the minerals.","quartz and mica"},
 {"A bridge was narrow and unstable. The river ran below it.","What was the bridge like?","narrow and unstable"},
 {"The bridge was narrow. The bridge was broad.","What was the bridge like?",NULL},
 {"Maria went out. Omar went to work.","Who is the main character?",NULL},
 {"The three minerals are quartz, mica, and feldspar. The map is old.","What are the two minerals?",NULL},
 {"The three minerals are quartz, mica, and feldspar. The map is old.","What are the minerals in the cave?",NULL},
 {"In a hurry, Mira left the house.","Where does the story take place?",NULL},
 {"Title: First title\nTitle: Second title\nContent of article.","What is the title of this article?",NULL},
 {"By working hard, Amir made a boat. Ali helped him.","Who wrote the story?",NULL},
 {"Title: Test House\n本文です。","この記事のタイトルは何ですか？","Test House"},
 {"The report is about ice. The report is about sand.","What is the report about?",NULL},
 {"The red table is large. The red table is sturdy.","What did the main character buy?",NULL},
 {"Nora bought tea.","Did Nora buy tea?",NULL},
 {"Nila greeted a woman. She waited. She smiled.","Who is this story about?",NULL},
 {"Nila walked in a forest. She waited. She smiled.","Who is this story about?","Nila"},
 {"The story is about Maria. The story is about Omar. Maria walked home. Maria went to bed.","What is the story about?",NULL},
 {"The report was about coal.","Who wrote the report?",NULL},
 {"著者：山田花子\n記事の本文。","この記事の著者は誰？","山田花子"},
};
int failures=0;for(size_t i=0;i<sizeof tests/sizeof *tests;i++){
Evidence e={0};bool ok=reading_document_overview(&k,tests[i].body,tests[i].q,&e);
const char*v=e.n?e.e[0].value:NULL;bool pass=ok&&((!v&&!tests[i].expect)||(v&&tests[i].expect&&!strcmp(v,tests[i].expect)));
printf("%s %s -> %s (%s)\n",pass?"PASS":"FAIL",tests[i].q,v?v:"<none>",tests[i].expect?tests[i].expect:"<none>");if(!pass)failures++;evidence_free(&e);}
kb_close(&k);return failures?1:0;
}

int main(void){return (quote_tests()+paraphrase_tests()+temporal_tests()+overview_tests())!=0;}
