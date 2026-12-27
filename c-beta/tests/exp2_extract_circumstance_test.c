/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp2_extract_circumstance(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*v;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    static const Case c[]={
        {"When the bell rang, Mira opened the door.","What happened when the bell rang?","Mira opened the door"},
        {"Mira opened the door when the bell rang.","What happened when the bell rang?","Mira opened the door"},
        {"Mira was repairing the radio when the bell rang.","What was Mira doing when the bell rang?","repairing the radio"},
        {"When the bell rang, Mira was repairing the radio.","What was Mira doing when the bell rang?","repairing the radio"},
        {"After Jonas arrived, Mira opened the door.","What did Mira do after Jonas arrived?","opened the door"},
        {"Mira opened the door after Jonas arrived.","What did Mira do after Jonas arrived?","opened the door"},
        {"Before Jonas arrived, Mira opened the door.","What did Mira do before Jonas arrived?","opened the door"},
        {"After Mira opened the door, Jonas arrived.","What did Mira do before Jonas arrived?","opened the door"},
        {"Before Mira opened the door, Jonas arrived.","What did Mira do after Jonas arrived?","opened the door"},
        {"Mira opened the door when Jonas arrived.","Who opened the door when Jonas arrived?","Mira"},
        {"When Jonas arrived, Mira opened the door.","What did Mira open when Jonas arrived?","door"},
        {"Mira was in the shed when the bell rang.","Where was Mira when the bell rang?","shed"},
        {"During the meeting, Mira repaired the radio.","What did Mira repair during the meeting?","radio"},
        {"Mira repaired the radio during the meeting.","What did Mira repair during the meeting?","radio"},
        {"Mira was reading the book while Jonas cooked dinner.","What was Mira doing while Jonas cooked dinner?","reading the book"},
        {"While Jonas cooked dinner, Mira was reading the book.","What was Mira doing while Jonas cooked dinner?","reading the book"},
        {"The package was delivered after the storm ended.","What happened to the package after the storm ended?","was delivered"},
        {"The package was delivered after the storm ended.","What happened after the storm ended?","The package was delivered"},
        {"The bell rang. Mira opened the door.","What happened when the bell rang?",NULL},
        {"Mira opened the door before Jonas arrived.","What did Mira do after Jonas arrived?",NULL},
        {"Mira opened the door when Jonas arrived.","What did Mira do when Kara arrived?",NULL},
        {"Mira opened the door when Jonas arrived.","What did Jonas do when Jonas arrived?",NULL},
        {"Mira opened the door while Jonas arrived.","What did Mira do when Jonas arrived?",NULL},
        {"If the bell rang, Mira opened the door.","What happened when the bell rang?",NULL},
        {"Mira did not open the door when Jonas arrived.","What did Mira do when Jonas arrived?",NULL},
        {"Mira opened the door when Jonas arrived. Mira closed the window when Jonas arrived.","What did Mira do when Jonas arrived?",NULL},
        {"Mira opened the door when Jonas arrived?","What did Mira do when Jonas arrived?",NULL},
        {"Mira said that Jonas opened the door when the bell rang.","Who opened the door when the bell rang?",NULL},
        {"When the bell rang, Mira opened the door. When the clock chimed, Jonas opened the door.","Who opened the door when the bell rang?","Mira"},
        {"Mira claimed that the valve was lubricated before the restart was approved.","What happened before the restart was approved?",NULL},
        {"Mira claimed the valve was lubricated before the restart was approved.","What happened before the restart was approved?",NULL},
        {"Mira claimed that the valve was lubricated before the restart was approved.","What happened after the valve was lubricated?",NULL},
        {"Mira believed that the valve was lubricated before the restart was approved.","What happened before the restart was approved?",NULL},
        {"Mira hoped that the valve was lubricated before the restart was approved.","What happened before the restart was approved?",NULL},
        {"The valve may have been lubricated before the restart was approved.","What happened before the restart was approved?",NULL},
        {"After Mira claimed that the valve was lubricated, the restart was approved.","What happened before the restart was approved?",NULL},
        {"Mira claimed that the valve was lubricated. The radio was repaired before the restart was approved.","What happened before the restart was approved?","The radio was repaired"},
    };
    size_t pass=0;for(size_t j=0;j<sizeof c/sizeof*c;j++){Evidence e={0};ReadIndex i={0};bool p=false;bool ok=reading_exp2_extract_circumstance(&k,c[j].b,&i,c[j].q,&e,&p);
        bool good=ok&&!p&&(c[j].v?e.n==1&&chat_equal(e.e[0].value,c[j].v)&&strstr(c[j].b,e.e[0].document):!e.n);
        if(!good)printf("FAIL %zu %s got [%s] expected [%s]\n",j+1,c[j].q,e.n?e.e[0].value:"",c[j].v?c[j].v:"");
        pass+=good;evidence_free(&e);
    }printf("expanded circumstance %zu/%zu\n",pass,sizeof c/sizeof*c);kb_close(&k);return pass==sizeof c/sizeof*c?0:1;
}
