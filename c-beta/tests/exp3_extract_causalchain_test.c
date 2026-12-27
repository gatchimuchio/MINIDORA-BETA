/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp3_extract_causalchain(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*v;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    static const Case c[]={
        {"Heavy rain caused flooding. Flooding caused the road closure.","What ultimately caused the road closure?","Heavy rain"},
        {"Flooding caused the road closure. Heavy rain caused flooding.","What ultimately caused the road closure?","Heavy rain"},
        {"A storm triggered flooding. Flooding led to the road closure.","What was the root cause of the road closure?","storm"},
        {"The storm resulted in flooding. Flooding triggered the road closure.","What was the ultimate cause of the road closure?","storm"},
        {"An outage caused darkness. Darkness caused panic. Panic caused the evacuation.","What originally caused the evacuation?","outage"},
        {"Heavy rain caused flooding. Flooding caused the road closure. Flooding caused the road closure.","What ultimately caused the road closure?","Heavy rain"},
        {"Heavy rain caused flooding. Flooding caused the road closure. Cold weather caused a delay.","What ultimately caused the road closure?","Heavy rain"},
        {"Flooding caused the road closure.","What ultimately caused the road closure?",NULL},
        {"Heavy rain caused flooding. Flooding caused the road closure.","What caused the road closure?",NULL},
        {"Heavy rain caused flooding. Flooding caused the road closure. Road closure caused heavy rain.","What ultimately caused the road closure?",NULL},
        {"Heavy rain caused flooding. A broken pipe caused flooding. Flooding caused the road closure.","What ultimately caused the road closure?",NULL},
        {"Heavy rain might have caused flooding. Flooding caused the road closure.","What ultimately caused the road closure?",NULL},
        {"Heavy rain did not cause flooding. Flooding caused the road closure.","What ultimately caused the road closure?",NULL},
        {"Mira claimed that heavy rain caused flooding. Flooding caused the road closure.","What ultimately caused the road closure?",NULL},
        {"Heavy rain caused severe flooding. Flooding caused the road closure.","What ultimately caused the road closure?",NULL}
    };
    size_t pass=0;for(size_t j=0;j<sizeof c/sizeof*c;j++){Evidence e={0};ReadIndex i={0};bool p=false;bool ok=reading_exp3_extract_causalchain(&k,c[j].b,&i,c[j].q,&e,&p);
        bool good=ok&&!p&&(c[j].v?e.n==1&&chat_equal(e.e[0].value,c[j].v)&&strstr(c[j].b,e.e[0].document):!e.n);
        if(!good)printf("FAIL %zu %s got [%s] expected [%s]\n",j+1,c[j].q,e.n?e.e[0].value:"",c[j].v?c[j].v:"");
        pass+=good;evidence_free(&e);
    }printf("expanded causalchain %zu/%zu\n",pass,sizeof c/sizeof*c);kb_close(&k);return pass==sizeof c/sizeof*c?0:1;
}
