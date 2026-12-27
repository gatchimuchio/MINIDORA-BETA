/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
bool reading_next_causal_link(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*source,*question,*answer;} Case;
int main(void){
    Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
    const Case cases[]={
        {"Nora failed to cross because the bridge collapsed.","Why did Nora fail to cross?","the bridge collapsed"},
        {"Nora failed to cross because the bridge collapsed.","Why didn't Nora cross?","the bridge collapsed"},
        {"Nora failed to cross because the bridge collapsed.","Why did Nora cross?",NULL},
        {"Nora couldn't cross because the bridge collapsed.","Why couldn't Nora cross?","the bridge collapsed"},
        {"Nora left because Ben arrived because the bell rang.","Why did Nora leave?","Ben arrived"},
        {"Nora left because Ben arrived because the bell rang.","Why ultimately did Nora leave?","the bell rang"},
        {"Nora left because Ben arrived. Ben arrived because the bell rang.","What ultimately caused Nora to leave?","the bell rang"},
        {"Nora left because Ben arrived. Ben arrived because the bell rang.","What caused Nora to leave?","Ben arrived"},
        {"Nora left because Ben arrived. Ben arrived because the bell rang.","What happened as a result of the bell ringing?","Ben arrived"},
        {"Nora left because Ben arrived. Ben arrived because the bell rang.","What ultimately resulted from the bell ringing?","Nora left"},
        {"Nora left because Ben arrived. Ben arrived because Nora left.","Why ultimately did Nora leave?",NULL},
        {"Nora left because Ben arrived. Nora left because the bell rang.","Why did Nora leave?",NULL},
        {"The bell rang, so Ben arrived, so Nora left.","Why ultimately did Nora leave?","The bell rang"},
        {"The bridge collapsed. Consequently Nora left.","Why did Nora leave?","The bridge collapsed"},
        {"Because the bridge collapsed, Nora left.","Why did Nora leave?","the bridge collapsed"},
        {"Because of the storm, Nora left.","Why did Nora leave?","the storm"},
        {"Nora left because of the storm.","Why did Nora leave?","the storm"},
        {"The storm forced Nora to stay home.","Why did Nora stay home?","The storm"},
        {"The storm forced Nora to stay home.","What forced Nora to stay home?","The storm"},
        {"The storm caused the ferry to stop.","What caused the ferry to stop?","The storm"},
        {"The alarm made Nora leave.","What made Nora leave?","The alarm"},
        {"The storm prevented Nora from leaving.","What prevented Nora from leaving?","The storm"},
        {"The storm prevented Nora from leaving.","Why didn't Nora leave?","The storm"},
        {"The storm prevented Nora from leaving.","Why did Nora leave?",NULL},
        {"The key enabled Nora to open the door.","What enabled Nora to open the door?","The key"},
        {"The key enabled Nora to open the door.","Why did Nora open the door?",NULL},
        {"The storm led to a delay.","What did the storm lead to?","a delay"},
        {"The storm led to a delay. The delay led to cancellation.","What ultimately caused cancellation?","The storm"},
        {"The storm led to a delay. The delay led to cancellation.","What did the storm lead to?","a delay"},
        {"The storm caused the delay.","What did the storm cause?","the delay"},
        {"To find shelter, Nora walked to the barn.","Why did Nora walk to the barn?","To find shelter"},
        {"In order to find shelter, Nora walked to the barn.","Why did Nora walk to the barn?","In order to find shelter"},
        {"Hoping to find shelter, Nora walked to the barn.","Why did Nora walk to the barn?","Hoping to find shelter"},
        {"Nora walked to the barn in order to find shelter.","Why did Nora walk to the barn?","in order to find shelter"},
        {"Nora walked to the barn in order to find shelter.","What did Nora do to find shelter?","walked to the barn"},
        {"In order to find shelter, Nora walked to the barn.","What did Nora do to find shelter?","walked to the barn"},
        {"Nora walked to the barn in order to find shelter.","What did Ben do to find shelter?",NULL},
        {"Ben closed the door so that Nora could relax.","Why did Ben close the door?","so that Nora could relax"},
        {"So that Nora could relax, Ben closed the door.","Why did Ben close the door?","So that Nora could relax"},
        {"Ben closed the door so that Nora could relax.","Why did Nora relax?",NULL},
        {"If the storm caused the delay, Nora left.","What caused the delay?",NULL},
        {"Nora imagined the storm caused the delay.","What caused the delay?",NULL},
        {"Nora said the storm forced Ben to leave.","Why did Ben leave?",NULL},
        {"Nora left because Ben arrived. Ben arrived because the bell rang.","Why did Ben arrive?","the bell rang"},
        {"Nora walked to the barn in order to find shelter and then read a book.","Why did Nora walk to the barn?","in order to find shelter"}
    };
    size_t fail=0;
    for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
        Evidence e={0};bool polar=false,ok=reading_next_causal_link(&k,cases[j].source,NULL,cases[j].question,&e,&polar);
        const char*v=e.n?e.e[0].value:NULL;
        bool pass=ok&&!polar&&((!v&&!cases[j].answer)||(v&&cases[j].answer&&!strcmp(v,cases[j].answer)));
        if(pass&&v)for(size_t z=0;z<e.n;z++)if(!e.e[z].document||!strstr(cases[j].source,e.e[z].document))pass=false;
        if(!pass){fprintf(stderr,"causal #%zu: %s // %s expected %s got %s\n",j,cases[j].source,cases[j].question,cases[j].answer?cases[j].answer:"NULL",v?v:"NULL");fail++;}
        evidence_free(&e);
    }
    kb_close(&k);printf("causal links: %zu checks, %zu failures\n",sizeof cases/sizeof*cases,fail);return fail?1:0;
}
