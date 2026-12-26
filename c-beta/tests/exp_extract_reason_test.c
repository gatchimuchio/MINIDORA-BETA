/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp_extract_reason(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*v;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    static const Case c[]={
        {"Mira stopped because the engine failed.","Why did Mira stop?","the engine failed"},
        {"Mira closed the gate because a storm was approaching.","Why did Mira close the gate?","a storm was approaching"},
        {"Because the engine failed, Mira stopped.","Why did Mira stop?","the engine failed"},
        {"Mira stopped because of a storm.","Why did Mira stop?","a storm"},
        {"Mira stopped owing to a storm.","Why did Mira stop?","a storm"},
        {"Mira stopped due to a storm.","Why did Mira stop?","a storm"},
        {"Mira stopped on account of a storm.","Why did Mira stop?","a storm"},
        {"Mira stopped as a result of a storm.","Why did Mira stop?","a storm"},
        {"Mira opened the gate in order to admit the visitors.","Why did Mira open the gate?","to admit the visitors"},
        {"Mira opened the gate so as to admit the visitors.","Why did Mira open the gate?","to admit the visitors"},
        {"Mira opened the gate so that visitors could enter.","Why did Mira open the gate?","visitors could enter"},
        {"Mira opened the gate to admit the visitors.","Why did Mira open the gate?","to admit the visitors"},
        {"The engine failed, so Mira stopped.","Why did Mira stop?","The engine failed"},
        {"The engine failed. Therefore, Mira stopped.","Why did Mira stop?","The engine failed"},
        {"The engine failed; consequently, Mira stopped.","Why did Mira stop?","The engine failed"},
        {"The engine failed. As a result, Mira stopped.","Why did Mira stop?","The engine failed"},
        {"The lamp was dark because the battery had failed.","Why was the lamp dark?","the battery had failed"},
        {"The driver was tired because the journey was long.","Why was the driver tired?","the journey was long"},
        {"Mira stayed because the bridge was not safe.","Why did Mira stay?","the bridge was not safe"},
        {"Mira stopped since the engine had failed.","Why did Mira stop?","the engine had failed"},
        {"Mira stopped since Tuesday.","Why did Mira stop?",NULL},
        {"Mira stopped. The engine failed.","Why did Mira stop?",NULL},
        {"The engine failed. Mira stopped.","Why did Mira stop?",NULL},
        {"Mira stopped because the engine failed. Mira stopped because the bridge collapsed.","Why did Mira stop?",NULL},
        {"Mira stopped because the engine failed.","Why did Jonas stop?",NULL},
        {"Mira stopped because the engine failed.","Why will Mira stop?",NULL},
        {"Mira did not stop because the engine failed.","Why did Mira stop?",NULL},
        {"If Mira stopped because the engine failed, Jonas opened the gate.","Why did Mira stop?",NULL},
        {"Mira said that Jonas stopped because the engine failed.","Why did Jonas stop?",NULL},
        {"Mira said \"Jonas stopped because the engine failed.\"","Why did Jonas stop?",NULL},
        {"Mira planned to stop.","Why did Mira plan?",NULL},
        {"Mira stopped on Tuesday.","Why did Mira stop?",NULL},
        {"Mira repaired the pump because the motor failed, but Jonas left.","Why did Mira repair the pump?","the motor failed"},
        {"Mira repaired the motor because a part broke.","Why did Mira repair the pump?",NULL},
        {"Mira stopped because the engine failed?","Why did Mira stop?",NULL},
    };
    size_t pass=0;for(size_t j=0;j<sizeof c/sizeof*c;j++){Evidence e={0};ReadIndex i={0};bool p=false;bool ok=reading_exp_extract_reason(&k,c[j].b,&i,c[j].q,&e,&p);
        bool good=ok&&!p&&(c[j].v?e.n==1&&chat_equal(e.e[0].value,c[j].v)&&strstr(c[j].b,e.e[0].document):!e.n);
        if(!good)printf("FAIL %zu %s got [%s] expected [%s]\n",j+1,c[j].q,e.n?e.e[0].value:"",c[j].v?c[j].v:"");
        pass+=good;evidence_free(&e);
    }printf("expanded reason %zu/%zu\n",pass,sizeof c/sizeof*c);kb_close(&k);return pass==sizeof c/sizeof*c?0:1;
}
