/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp2_extract_modifier(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*v;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    static const Case c[]={
        {"Repairing the motor, Mira listened to music.","Who was repairing the motor?","Mira"},
        {"Repairing the motor, Mira listened to music.","What was Mira repairing?","motor"},
        {"Walking to school, Mira saw a fox.","Where was Mira walking?","school"},
        {"Carrying a blue basket, Mira entered the house.","What was Mira carrying?","blue basket"},
        {"While painting a picture, Mira listened to music.","What was Mira painting?","picture"},
        {"Reading a book, Mira drank tea.","Who was reading a book?","Mira"},
        {"Closing the shutters, the caretaker heard a noise.","Who was closing the shutters?","caretaker"},
        {"Holding the lamp, Mira examined the shelf.","What was Mira holding?","lamp"},
        {"Designed by Mira, the bridge opened last spring.","Who was the bridge designed by?","Mira"},
        {"Designed by Mira, the bridge opened last spring.","What was designed by Mira?","bridge"},
        {"Covered by a sheet, the piano stood in the room.","What was covered by a sheet?","piano"},
        {"Repairing the motor, Mira listens to music.","What is Mira repairing?","motor"},
        {"Repairing the motor, Mira listens to music.","What was Mira repairing?",NULL},
        {"Repairing the motor, Mira heard music.","What was Jonas repairing?",NULL},
        {"While Jonas was repairing the motor, Mira listened to music.","What was Mira repairing?",NULL},
        {"Mira listened to music.","What was Mira repairing?",NULL},
        {"Not repairing the motor, Mira listened to music.","What was Mira repairing?",NULL},
        {"Repairing a motor, Mira listened to music. Painting a fence, Mira walked away.","What was Mira repairing?","motor"},
        {"Repairing the motor, Mira worked. Repairing the clock, Mira rested.","What was Mira repairing?",NULL}
    };
    size_t pass=0;for(size_t j=0;j<sizeof c/sizeof*c;j++){Evidence e={0};ReadIndex i={0};bool p=false;bool ok=reading_exp2_extract_modifier(&k,c[j].b,&i,c[j].q,&e,&p);
        bool good=ok&&!p&&(c[j].v?e.n==1&&chat_equal(e.e[0].value,c[j].v)&&strstr(c[j].b,e.e[0].document):!e.n);
        if(!good)printf("FAIL %zu %s got [%s] expected [%s]\n",j+1,c[j].q,e.n?e.e[0].value:"",c[j].v?c[j].v:"");
        pass+=good;evidence_free(&e);
    }printf("expanded modifier %zu/%zu\n",pass,sizeof c/sizeof*c);kb_close(&k);return pass==sizeof c/sizeof*c?0:1;
}
