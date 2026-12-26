/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp_extract_frame(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*v;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    static const Case c[]={
        {"Ada has finished the report.","Who has finished the report?","Ada"},
        {"Ada has finished the report.","What has Ada finished?","report"},
        {"The mechanic was repairing the engine.","What was the mechanic repairing?","engine"},
        {"Lina was carrying a lantern.","Who was carrying a lantern?","Lina"},
        {"The engineer will inspect the pump.","What will the engineer inspect?","pump"},
        {"Mira opened the door.","Who opened the door?","Mira"},
        {"Mira opened the door.","What did Mira open?","door"},
        {"In the evening, Mira opened the door.","Who opened the door?","Mira"},
        {"In the evening, Mira opened the door.","What did Mira open?","door"},
        {"Mira opened the gate, and Jonas repaired the motor.","Who repaired the motor?","Jonas"},
        {"Mira opened the gate, and Jonas repaired the motor.","What did Jonas repair?","motor"},
        {"Mira opened the gate, and Jonas repaired the motor.","What did Mira open?","gate"},
        {"The report was written by Mira.","Who was the report written by?","Mira"},
        {"The small bridge was built by Jonas.","What was built by Jonas?","small bridge"},
        {"Mira picked a green apple.","Which apple did Mira pick?","green apple"},
        {"Mira purchased a red bicycle.","Which bicycle did Mira purchase?","red bicycle"},
        {"Mira repaired a small machine.","What machine did Mira repair?","small machine"},
        {"The silver lamp was broken.","Which lamp was broken?","silver lamp"},
        {"Jonas repaired the engine with a spanner.","What did Jonas repair the engine with?","spanner"},
        {"Jonas spoke to Mira.","Who did Jonas speak to?","Mira"},
        {"Mira gave the key to Jonas.","Who did Mira give the key to?","Jonas"},
        {"\"Hello,\" said Mira, and Jonas opened the door.","Who opened the door?","Jonas"},
        {"Mira opened the door. \"Jonas opened the door.\"","Who opened the door?","Mira"},
        {"Mira opened the door. Jonas opened the door.","Who opened the door?",NULL},
        {"Mira did not open the door.","Who opened the door?",NULL},
        {"If Mira opened the door, Jonas repaired the motor.","Who repaired the motor?",NULL},
        {"Mira said that Jonas repaired the motor.","Who repaired the motor?",NULL},
        {"Mira repaired a pump.","What did Jonas repair?",NULL},
        {"Mira repaired the pump.","Which bird did Mira repair?",NULL},
        {"Mira might repair the pump.","Who repaired the pump?",NULL},
        {"Mira repaired the pump.","What will Mira repair?",NULL},
        {"\"Jonas repaired the engine.\"","Who repaired the engine?",NULL},
        {"Mira repaired the engine?","Who repaired the engine?",NULL},
        {"Mira bought a lantern. Jonas bought a radio.","What did Jonas buy?","radio"},
        {"Mira picked up the keys.","What did Mira pick?",NULL},
        {"Mira picked the apple.","What did Mira pick?","apple"},
        {"Mira has inspected the engine.","Has Mira inspected the engine?",NULL},
        {"Mira repaired the engine last year.","Which engine did Mira repair?",NULL}
    };
    size_t pass=0;
    for(size_t j=0;j<sizeof c/sizeof*c;j++){Evidence e={0};ReadIndex i={0};bool p=false;bool ok=reading_exp_extract_frame(&k,c[j].b,&i,c[j].q,&e,&p);
        bool good=ok&&!p&&(c[j].v?e.n==1&&chat_equal(e.e[0].value,c[j].v)&&strstr(c[j].b,e.e[0].document):!e.n);
        if(!good)printf("FAIL %zu %s got [%s] expected [%s]\n",j+1,c[j].q,e.n?e.e[0].value:"",c[j].v?c[j].v:"");
        pass+=good;evidence_free(&e);
    }printf("expanded frame %zu/%zu\n",pass,sizeof c/sizeof*c);kb_close(&k);return pass==sizeof c/sizeof*c?0:1;
}
