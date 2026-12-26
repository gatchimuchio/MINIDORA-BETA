/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_semantic_retrieval(const Knowledge*,const char*,const char*,Evidence*);
typedef struct {const char *body,*question,*answer;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const Case cases[]={
        {"Joel purchased a copper lamp. Emma purchased a silver kettle.","What did Emma buy?","silver kettle"},
        {"A merchant built a stone warehouse. The baker constructed a small oven.","What did the baker build?","small oven"},
        {"Ruth was rescued by two firefighters near the shore.","Who rescued Ruth?","two firefighters"},
        {"A loud dog chased the cat.","What chased the cat?","loud dog"},
        {"Leo handed the envelope to Clara.","Who did Leo give the envelope to?","Clara"},
        {"The package was delivered by courier to the lobby.","Where was the package delivered?","lobby"},
        {"The doctor works at a clinic. She travels to a market.","Where does the doctor work?","clinic"},
        {"Inez arrived in Madrid on March 24, 1999.","When did Inez reach Madrid?","March 24, 1999"},
        {"A team collected fourteen bottles. It gathered three papers.","How many bottles did the team collect?","fourteen"},
        {"The bridge was seventy years old.","How old was the bridge?","seventy years"},
        {"The project lasted four months.","How long did the project last?","four months"},
        {"Lara opened the window because the room was stuffy.","Why did Lara open the window?","the room was stuffy"},
        {"A branch fell, so the drivers stopped.","Why did the drivers stop?","A branch fell"},
        {"Mara changed her route. This was because the road flooded.","Why did Mara change her route?","the road flooded"},
        {"The entrance flooded. Therefore the visitors waited.","Why did the visitors wait?","The entrance flooded"},
        {"Sofia solved the puzzle by drawing a map.","How did Sofia solve the puzzle?","drawing a map"},
        {"Lino quietly packed the suitcase.","How did Lino pack the suitcase?","quietly"},
        {"The blanket was red and blue.","What color was the blanket?","red and blue"},
        {"The book is called The Amber Shore.","What was the title of the book?","Amber Shore"},
        {"Tia cooked a soup, and Lou cooked a loaf of bread.","What did Lou cook?","loaf of bread"},
        {"The guards remained in a cabin for five days.","How long did the guards stay?","five days"},
        {"The cook prepared potatoes and carrots.","What did the cook prepare?","potatoes and carrots"},
        {"The theater opened in 1905 and was closed in 1942.","When did the theater open?","1905"},
        {"Frank repaired a cart. Lina watered flowers.","Who repaired the roof?",NULL},
        {"Gina visited a nurse.","Where did Gina visit?",NULL},
        {"Sara bought a scarf. Taro bought a radio.","What did Jules buy?",NULL},
        {"The train arrived in 2001. The plane arrived in 2010.","When did the ship arrive?",NULL},
        {"Lola bought a red bag. Lola bought a green bag.","What did Lola buy?",NULL},
        {"The child did not close the gate.","What did the child close?",NULL},
        {"The archive stores three chairs.","How many radios are in the archive?",NULL},
        {"Dima's scarf is blue?","What color is Dima's scarf?",NULL},
        {"Lia painted the frame purple in 1998.","What color is the frame?",NULL},
        {"The carpenter had constructed a cabinet.","What was the carpenter constructing?",NULL},
        {"The boy was lifting a suitcase.","What had the boy lifted?",NULL},
        {"The box's mass is 8 grams.","What is the box's temperature?",NULL},
        {"Yumi planned to buy a lamp.","What did Yumi buy?",NULL},
        {"The green tent cover was packed in a bag.","What color was the tent?",NULL},
        {"The cat was called back to the room.","What is the name of the cat?",NULL},
        {"The wagon was cleaned by Ria and delivered a sack.","What did Ria deliver?",NULL},
        {"Finn and Bea wrote a story.","What did Finn write?",NULL},
        {"The worker from the terminal moved a bin.","What did the terminal move?",NULL},
        {"Lyn gave a cup to the teacher on Friday.","When did Lyn give a book to the teacher?",NULL},
        {"The tower is 45 meters high.","How old is the tower?",NULL},
        {"The boat was repaired by Noel.","Who was the boat repaired with?",NULL},
        {"Eastwood is the former capital of the region.","What is the capital of the region?",NULL},
        {"Jia claimed that the computer failed.","What did the computer do?",NULL},
        {"Kari, who might build a stall tomorrow, went to class.","When did Kari build a stall?",NULL}
    };
    size_t pass=0;
    for(size_t i=0;i<sizeof(cases)/sizeof(*cases);i++){
        Evidence ev={0};
        bool ok=reading_semantic_retrieval(&k,cases[i].body,cases[i].question,&ev);
        const char *got=ev.n?ev.e[0].value:"";
        bool good=ok&&(cases[i].answer?(ev.n==1&&strstr(got,cases[i].answer)!=NULL&&strstr(cases[i].body,got)!=NULL):ev.n==0);
        printf("%s %zu %s => [%s] (expected [%s])\n",good?"OK":"FAIL",i+1,cases[i].question,got,cases[i].answer?cases[i].answer:"");
        if(good)pass++;
        evidence_free(&ev);
    }
    printf("%zu/%zu\n",pass,sizeof(cases)/sizeof(*cases));kb_close(&k);
    return pass==sizeof(cases)/sizeof(*cases)?0:1;
}
