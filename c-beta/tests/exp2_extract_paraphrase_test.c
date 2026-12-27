/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp2_extract_paraphrase(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*v;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    static const Case c[]={
        {"Mira purchased a bicycle.","What did Mira buy?","bicycle"},
        {"Mira bought a bicycle.","What did Mira purchase?","bicycle"},
        {"Jonas mended the jacket.","Who repaired the jacket?","Jonas"},
        {"Mira constructed a bridge.","What did Mira build?","bridge"},
        {"Jonas chose the green book.","Who selected the green book?","Jonas"},
        {"Mira commenced the project.","What did Mira begin?","project"},
        {"Mira completed the report.","What did Mira finish?","report"},
        {"Mira resided in Cairo.","Where did Mira live?","Cairo"},
        {"Mira lived in Cairo.","Where did Mira reside?","Cairo"},
        {"Mira inspected the pump in June.","When did Mira examine the pump?","June"},
        {"Mira utilized a microscope.","What did Mira use?","microscope"},
        {"Mira permitted the visitors.","Who allowed the visitors?","Mira"},
        {"Mira set up the office.","What did Mira establish?","office"},
        {"Mira established the office.","What did Mira set up?","office"},
        {"Mira carried out the inspection.","What did Mira perform?","inspection"},
        {"Mira postponed the trip.","What did Mira put off?","trip"},
        {"Mira put off the trip.","What did Mira postpone?","trip"},
        {"Mira gave up the plan.","What did Mira abandon?","plan"},
        {"Mira found out the truth.","What did Mira discover?","truth"},
        {"Mira called off the meeting.","What did Mira cancel?","meeting"},
        {"Mira recorded the number.","What did Mira write down?","number"},
        {"Mira disassembled the device.","What did Mira take apart?","device"},
        {"Mira purchased a bicycle. Mira bought a bicycle.","What did Mira buy?","bicycle"},
        {"Mira purchased a bicycle. Mira bought a radio.","What did Mira buy?",NULL},
        {"Mira purchased a bicycle.","What did Jonas buy?",NULL},
        {"Mira bought a bicycle.","What did Mira buy?",NULL},
        {"Mira might purchase a bicycle.","What did Mira buy?",NULL},
        {"Mira did not purchase a bicycle.","What did Mira buy?",NULL},
        {"Mira purchased a bicycle.","What will Mira buy?",NULL},
        {"Mira said that Jonas purchased a bicycle.","What did Jonas buy?",NULL},
        {"Mira selected the green book.","What did Mira repair?",NULL},
        {"Mira will purchase a bicycle.","What will Mira buy?","bicycle"},
        {"Mira is purchasing a bicycle.","What is Mira buying?","bicycle"},
    };
    size_t pass=0;for(size_t j=0;j<sizeof c/sizeof*c;j++){Evidence e={0};ReadIndex i={0};bool p=false;bool ok=reading_exp2_extract_paraphrase(&k,c[j].b,&i,c[j].q,&e,&p);
        bool good=ok&&!p&&(c[j].v?e.n==1&&chat_equal(e.e[0].value,c[j].v)&&strstr(c[j].b,e.e[0].document):!e.n);
        if(!good)printf("FAIL %zu %s got [%s] expected [%s]\n",j+1,c[j].q,e.n?e.e[0].value:"",c[j].v?c[j].v:"");
        pass+=good;evidence_free(&e);
    }printf("expanded paraphrase %zu/%zu\n",pass,sizeof c/sizeof*c);kb_close(&k);return pass==sizeof c/sizeof*c?0:1;
}
