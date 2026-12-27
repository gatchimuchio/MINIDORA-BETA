/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp2_extract_parallel(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*v;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    static const Case c[]={
        {"Mira was singing a song and repairing the motor.","What was Mira repairing?","motor"},
        {"Mira was singing a song and repairing the motor.","Who was repairing the motor?","Mira"},
        {"Mira was washing the cups and cleaning the room.","What was Mira cleaning?","room"},
        {"Mira had packed the bags and closed the door.","What had Mira closed?","door"},
        {"Mira carried the box and opened the gate.","What did Mira open?","gate"},
        {"Mira packed a bag, washed the cup and opened the window.","What did Mira open?","window"},
        {"Mira washed the cups and placed the plates on the shelf.","Where did Mira place the plates?","shelf"},
        {"Mira walked home and traveled to Rome.","Where did Mira travel?","Rome"},
        {"Mira washed the cups and placed the plates on the shelf.","Who placed the plates on the shelf?","Mira"},
        {"Mira was singing and Jonas was repairing the motor.","What was Mira repairing?",NULL},
        {"Mira sang a song but Jonas opened the gate.","What did Mira open?",NULL},
        {"Mira wanted to sing and open the gate.","What did Mira open?",NULL},
        {"Mira sang and did not repair the motor.","What did Mira repair?",NULL},
        {"Mira was singing and repairing the motor. Mira was dancing and repairing a clock.","What was Mira repairing?",NULL},
        {"Mira sang and opened the gate. Jonas danced and opened the door.","What did Mira open?","gate"},
        {"Mira packed bags and cups.","What did Mira open?",NULL},
        {"Mira washed cups and planned to repair a motor.","What did Mira repair?",NULL}
        ,{"Mira sang and the gardener washed and opened the gate.","What did Mira open?",NULL}
        ,{"Mira is singing and repairing the motor.","What was Mira repairing?",NULL}
        ,{"Mira was singing and repairing the motor.","What is Mira repairing?",NULL}
        ,{"Mira has packed the bags and closed the door.","What had Mira closed?",NULL}
        ,{"Mira bought the cups and the plates and opened the gate.","What did Mira open?","gate"}
    };
    size_t pass=0;for(size_t j=0;j<sizeof c/sizeof*c;j++){Evidence e={0};ReadIndex i={0};bool p=false;bool ok=reading_exp2_extract_parallel(&k,c[j].b,&i,c[j].q,&e,&p);
        bool good=ok&&!p&&(c[j].v?e.n==1&&chat_equal(e.e[0].value,c[j].v)&&strstr(c[j].b,e.e[0].document):!e.n);
        if(!good)printf("FAIL %zu %s got [%s] expected [%s]\n",j+1,c[j].q,e.n?e.e[0].value:"",c[j].v?c[j].v:"");
        pass+=good;evidence_free(&e);
    }printf("expanded parallel %zu/%zu\n",pass,sizeof c/sizeof*c);kb_close(&k);return pass==sizeof c/sizeof*c?0:1;
}
