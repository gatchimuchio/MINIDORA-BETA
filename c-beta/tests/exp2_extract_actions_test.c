/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp2_extract_actions(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*v;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    static const Case c[]={
        {"Mira cleaned the room and washed the dishes.","What did Mira do?","cleaned the room and washed the dishes"},
        {"Mira cleaned the room and washed the dishes.","What two things did Mira do?","cleaned the room and washed the dishes"},
        {"Mira opened the door, entered the room, and sat down.","What three things did Mira do?","opened the door, entered the room, and sat down"},
        {"Mira cleaned the room and then washed the dishes.","What did Mira do?","cleaned the room and then washed the dishes"},
        {"Mira cleaned the room. Then Mira washed the dishes.","What two things did Mira do?","cleaned the room and washed the dishes"},
        {"Mira opened the door. Next Mira entered the room.","What two things did Mira do?","opened the door and entered the room"},
        {"Mira was cleaning the room and washing the dishes.","What was Mira doing?","cleaning the room and washing the dishes"},
        {"The package was wrapped and delivered.","What happened to the package?","was wrapped and delivered"},
        {"The mechanic repairs pumps and inspects motors.","What does the mechanic do?","repairs pumps and inspects motors"},
        {"Mira packed the bag and left the house, but Jonas stayed.","What did Mira do?","packed the bag and left the house"},
        {"Mira cleaned the room and washed the dishes; Jonas repaired the pump.","What did Mira do?","cleaned the room and washed the dishes"},
        {"Mira opened the door and closed the window because it was cold.","What did Mira do?","opened the door and closed the window"},
        {"Mira cleaned the room and Mira washed the dishes.","What did Mira do?","cleaned the room and Mira washed the dishes"},
        {"Mira cleaned the room and washed the dishes.","What three things did Mira do?",NULL},
        {"Mira cleaned the room.","What did Mira do?",NULL},
        {"Mira cleaned the room. Mira washed the dishes.","What two things did Mira do?",NULL},
        {"Mira cleaned the room and Jonas washed the dishes.","What did Mira do?",NULL},
        {"Mira bought apples and oranges.","What two things did Mira do?",NULL},
        {"Mira may clean the room and wash the dishes.","What did Mira do?",NULL},
        {"Mira did not clean the room and wash the dishes.","What did Mira do?",NULL},
        {"Mira cleaned the room and washed the dishes.","What did Jonas do?",NULL},
        {"Mira cleaned the room and washed the dishes.","What was Mira doing?",NULL},
        {"Mira was cleaning the room and washing the dishes.","What did Mira do?",NULL},
        {"The package was on the table and in the shed.","What happened to the package?",NULL},
        {"If Mira cleaned the room and washed the dishes, Jonas smiled.","What did Mira do?",NULL},
        {"Mira said that Jonas cleaned the room and washed the dishes.","What did Jonas do?",NULL},
        {"Mira cleaned the room and washed the dishes?","What did Mira do?",NULL},
        {"Mira cleaned the room and washed the dishes. Mira packed the bag and left the house.","What did Mira do?",NULL},
    };
    size_t pass=0;for(size_t j=0;j<sizeof c/sizeof*c;j++){Evidence e={0};ReadIndex i={0};bool p=false;bool ok=reading_exp2_extract_actions(&k,c[j].b,&i,c[j].q,&e,&p);
        bool good=ok&&!p&&(c[j].v?e.n==1&&chat_equal(e.e[0].value,c[j].v)&&strstr(c[j].b,e.e[0].document):!e.n);
        if(!good)printf("FAIL %zu %s got [%s] expected [%s]\n",j+1,c[j].q,e.n?e.e[0].value:"",c[j].v?c[j].v:"");
        pass+=good;evidence_free(&e);
    }printf("expanded actions %zu/%zu\n",pass,sizeof c/sizeof*c);kb_close(&k);return pass==sizeof c/sizeof*c?0:1;
}
