/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
size_t reading_semantic_query_views(const Knowledge*,const char*,const char*,char**,size_t);
typedef struct {const char*body,*question,*expected;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const Case cases[]={
        {"Mara purchased a new lamp.","What did Mara buy?","What did Mara purchase?"},
        {"Mara bought a new lamp.","What did Mara purchase?","What did Mara buy?"},
        {"The team commenced the work on Tuesday.","When did the team begin the work?","When did the team commence the work?"},
        {"Nia selected a blue scarf.","What did Nia choose?","What did Nia select?"},
        {"Jo selected the blue scarf.","Who chose the blue scarf?","Who selected the blue scarf?"},
        {"Jo chooses the blue scarf.","Who selects the blue scarf?","Who chooses the blue scarf?"},
        {"The builder constructed a house.","What did the builder build?","What did the builder construct?"},
        {"Ari fixed the old clock.","What did Ari repair?","What did Ari fix?"},
        {"Nila assisted the pilot.","Who did Nila help?","Who did Nila assist?"},
        {"Ria resided in Lima.","Where did Ria live?","Where did Ria reside?"},
        {"The bus departed at noon.","When did the bus set off?","When did the bus depart?"},
        {"The bus set off at noon.","When did the bus depart?","When did the bus set off?"},
        {"Lio returned at dusk.","When did Lio go back?","When did Lio return?"},
        {"The team postponed the meeting.","What did the team put off?","What did the team postpone?"},
        {"The team called off the concert.","Why did the team cancel the concert?","Why did the team call off the concert?"},
        {"Lea searched for a ring.","What did Lea look for?","What did Lea search for?"},
        {"The doctor cared for Mia.","Who did the doctor look after?","Who did the doctor care for?"},
        {"Milo participated in the race.","What did Milo take part in?","What did Milo participate in?"},
        {"Niko submitted the report.","What did Niko hand in?","What did Niko submit?"},
        {"Niko handed in the report.","What did Niko submit?","What did Niko hand in?"},
        {"Dora stepped down in April.","When did Dora resign?","When did Dora step down?"},
        {"Mara's profession is teaching.","What is Mara's occupation?","What is Mara's profession?"},
        {"The colour of the lantern is blue.","What is the color of the lantern?","What is the colour of the lantern?"},
        {"Nuri's arrival was on Thursday.","When did Nuri arrive?","When was Nuri's arrival?"},
        {"Nuri arrived on Thursday.","When was Nuri's arrival?","When did Nuri arrive?"},
        {"Taro's decision was to leave early.","What did Taro decide?","What was Taro's decision?"},
        {"Taro decided to leave early.","What was Taro's decision?","What did Taro decide?"},
        {"The reason for Nina's departure was a storm.","Why did Nina depart?","What was the reason for Nina's departure?"},
        {"Nina departed because a storm began.","What was the reason for Nina's departure?","Why did Nina depart?"},
        {"Mira's construction of the bridge began in late April.","When did Mira construct the bridge?","When was Mira's construction of the bridge?"},
        {"Mira constructed the bridge in April.","When was Mira's construction of the bridge?","When did Mira construct the bridge?"},
        {"Lio was the author of The Quiet Harbor.","Who wrote The Quiet Harbor?","Who was the author of The Quiet Harbor?"},
        {"Lio wrote The Quiet Harbor.","Who was the author of The Quiet Harbor?","Who wrote The Quiet Harbor?"},
        {"Anika is the director of the film.","Who directs the film?","Who is the director of the film?"},
        {"Mara is purchasing a lamp.","What is Mara buying?","What is Mara purchasing?"},
        {"Mara had purchased a lamp.","What had Mara bought?","What had Mara purchased?"},
        {"A lamp was purchased by Mara.","What was bought by Mara?",NULL},
        {"Nico bought a lamp.","What did Mara purchase?",NULL},
        {"Mara intended to purchase a lamp.","What did Mara buy?",NULL},
        {"Mara purchased a lamp?","What did Mara buy?",NULL},
        {"Mara did not purchase a lamp.","What did Mara buy?",NULL},
        {"Mara purchased the lamp.","What did Mara not buy?",NULL},
        {"The nurse helped Lee.","Who did the doctor assist?",NULL},
        {"A dog chased a ball.","What animal chased a ball?",NULL},
        {"The team reached the coast.","When did the team arrive?",NULL},
        {"The team put off the hat.","What did the team postpone?",NULL},
        {"The woman bought a boat.","What did the man purchase?",NULL},
        {"Mara's purchase was expensive.","What did Mara buy?",NULL},
        {"The box's mass is 12 kg.","What is the box's temperature?",NULL}
    };
    size_t pass=0;
    for(size_t i=0;i<sizeof cases/sizeof *cases;i++){
        char*views[32]={0};size_t n=reading_semantic_query_views(&k,cases[i].body,cases[i].question,views,32);
        bool good=cases[i].expected?false:n==0;
        printf("%zu %s =>",i+1,cases[i].question);
        for(size_t j=0;j<n;j++){printf(" [%s]",views[j]);if(cases[i].expected&&!strcmp(cases[i].expected,views[j]))good=true;free(views[j]);}
        printf(" %s\n",good?"OK":"FAIL");if(good)pass++;
    }
    printf("%zu/%zu\n",pass,sizeof cases/sizeof *cases);kb_close(&k);return pass==sizeof cases/sizeof *cases?0:1;
}
