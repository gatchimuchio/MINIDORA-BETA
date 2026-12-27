/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp_extract_adjunct(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*v;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    static const Case c[]={
        {"In 1999, Mara opened the workshop.","When did Mara open the workshop?","1999"},
        {"In June, Mara opened the workshop.","When did Mara open the workshop?","June"},
        {"On Tuesday, Mara repaired the motor.","When did Mara repair the motor?","Tuesday"},
        {"In a shed, Mara repaired the motor.","Where did Mara repair the motor?","shed"},
        {"Mara repaired the motor in a shed.","Where did Mara repair the motor?","shed"},
        {"Mara repaired the motor on Tuesday.","When did Mara repair the motor?","Tuesday"},
        {"Yesterday, Mara repaired the motor.","When did Mara repair the motor?","Yesterday"},
        {"Mara repaired the motor yesterday.","When did Mara repair the motor?","yesterday"},
        {"Mara has lived in Cairo.","Where has Mara lived?","Cairo"},
        {"Mara was working in Cairo.","Where was Mara working?","Cairo"},
        {"Mara will travel to Osaka.","Where will Mara travel?","Osaka"},
        {"The workshop was in Cairo.","Where was the workshop?","Cairo"},
        {"The ceremony was on Tuesday.","When was the ceremony?","Tuesday"},
        {"The engineers repaired the motor using a spanner.","How did the engineers repair the motor?","using a spanner"},
        {"With a spanner, Mara repaired the motor.","How did Mara repair the motor?","With a spanner"},
        {"Mara repaired the motor by replacing the belt.","How did Mara repair the motor?","by replacing the belt"},
        {"Mara carefully repaired the motor.","How did Mara repair the motor?","carefully"},
        {"Mara repaired the motor carefully.","How did Mara repair the motor?","carefully"},
        {"Mara repaired the motor. Jonas repaired the motor in Cairo.","Where did Jonas repair the motor?","Cairo"},
        {"Mara repaired the motor in Cairo; Jonas repaired the motor in Osaka.","Where did Jonas repair the motor?","Osaka"},
        {"Mara repaired the motor in Cairo and Jonas repaired the motor in Osaka.","Where did Jonas repair the motor?","Osaka"},
        {"Mara repaired the motor in Cairo. Mara repaired the motor in Osaka.","Where did Mara repair the motor?",NULL},
        {"Mara repaired the motor on Tuesday.","Where did Mara repair the motor?",NULL},
        {"Mara repaired the motor in a shed.","When did Mara repair the motor?",NULL},
        {"Mara did not repair the motor in Cairo.","Where did Mara repair the motor?",NULL},
        {"Mara claimed that Jonas repaired the motor in Cairo.","Where did Jonas repair the motor?",NULL},
        {"If Mara repaired the motor in Cairo, Jonas worked in Osaka.","Where did Jonas work?",NULL},
        {"Mara repaired the motor in Cairo?","Where did Mara repair the motor?",NULL},
        {"The motor was repaired by Mara.","How was the motor repaired?",NULL},
        {"Mara repaired the pump in Cairo.","Where did Mara repair the motor?",NULL},
        {"Mara said \"Jonas worked in Osaka.\"","Where did Jonas work?",NULL},
        {"Mara has lived in Cairo.","Where did Mara live?",NULL},
        {"Mara worked in Cairo.","Where will Mara work?",NULL},
        {"Mara will work in Cairo.","Where will Mara work?","Cairo"},
        {"On a rooftop, Mara repaired the antenna.","Where did Mara repair the antenna?","rooftop"},
        {"Mara repaired the antenna on a rooftop.","Who repaired the antenna?",NULL}
    };
    size_t pass=0;for(size_t j=0;j<sizeof c/sizeof*c;j++){Evidence e={0};ReadIndex i={0};bool p=false;bool ok=reading_exp_extract_adjunct(&k,c[j].b,&i,c[j].q,&e,&p);
        bool good=ok&&!p&&(c[j].v?e.n==1&&chat_equal(e.e[0].value,c[j].v)&&strstr(c[j].b,e.e[0].document):!e.n);
        if(!good)printf("FAIL %zu %s got [%s] expected [%s]\n",j+1,c[j].q,e.n?e.e[0].value:"",c[j].v?c[j].v:"");
        pass+=good;evidence_free(&e);
    }printf("expanded adjunct %zu/%zu\n",pass,sizeof c/sizeof*c);kb_close(&k);return pass==sizeof c/sizeof*c?0:1;
}
