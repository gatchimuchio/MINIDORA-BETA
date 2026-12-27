/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_next_manner(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct {const char *body,*q,*v;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    static const Case c[]={
        {"Mara painted the wall carefully.","How did Mara paint the wall?","carefully"},
        {"Mara carefully painted the wall.","How did Mara paint the wall?","carefully"},
        {"Mara very carefully painted the wall.","How did Mara paint the wall?","very carefully"},
        {"Mara painted the wall very carefully.","How did Mara paint the wall?","very carefully"},
        {"Taro spoke softly.","How did Taro speak?","softly"},
        {"Mika walks slowly.","How does Mika walk?","slowly"},
        {"The engine runs smoothly.","How does the engine run?","smoothly"},
        {"Rene opened the lid by turning the handle.","How did Rene open the lid?","by turning the handle"},
        {"Nora repaired the chair with great care.","How did Nora repair the chair?","with great care"},
        {"Mara danced in a graceful manner.","How did Mara dance?","in a graceful manner"},
        {"The package was wrapped neatly.","How was the package wrapped?","neatly"},
        {"The package was neatly wrapped.","How was the package wrapped?","neatly"},
        {"The components are securely fastened.","How are the components fastened?","securely"},
        {"Jules ran fast.","How did Jules run?","fast"},
        {"Mara painted the wall carefully. Taro painted the roof quickly.","How did Mara paint the wall?","carefully"},
        {"Mara painted the wall carefully. Mara painted the roof quickly.","How did Mara paint the wall?","carefully"},
        {"Mara painted the wall carefully. Mara painted the wall carefully.","How did Mara paint the wall?","carefully"},
        {"The crane lifted the load gently.","How did the crane lift the load?","gently"},
        {"Kei responded politely.","How did Kei respond?","politely"},
        {"Nora cleaned the windows skillfully.","How did Nora clean the windows?","skillfully"},
        {"Nora painted the wall.","How did Nora paint the wall?",NULL},
        {"Nora painted the wall yesterday.","How did Nora paint the wall?",NULL},
        {"Nora painted the wall daily.","How did Nora paint the wall?",NULL},
        {"Nora never painted the wall carefully.","How did Nora paint the wall?",NULL},
        {"Nora might paint the wall carefully.","How did Nora paint the wall?",NULL},
        {"If Nora painted the wall carefully, the owner smiled.","How did Nora paint the wall?",NULL},
        {"Nora painted the wall carefully. Nora painted the wall quickly.","How did Nora paint the wall?",NULL},
        {"Nora painted the wall carefully. Nora painted the wall.","How did Nora paint the wall?",NULL},
        {"Nora painted the roof carefully.","How did Nora paint the wall?",NULL},
        {"Mara painted the wall carefully.","How did Nora paint the wall?",NULL},
        {"Nora painted the wall carefully.","How does Nora paint the wall?",NULL},
        {"Nora carefully painted the wall quickly.","How did Nora paint the wall?",NULL},
        {"Nora painted the wall carefully and cleaned the room.","How did Nora paint the wall?",NULL},
        {"Nora painted the wall with a brush.","How did Nora paint the wall?",NULL},
        {"The wall was painted by Nora.","How was the wall painted?",NULL},
        {"Nora painted the wall recently.","How did Nora paint the wall?",NULL},
        {"Nora painted the wall in June.","How did Nora paint the wall?",NULL},
        {"Nora said she painted the wall carefully.","How did Nora paint the wall?",NULL},
        {"Nora painted the wall carefully.","How many walls did Nora paint?",NULL},
        {"Nora painted the wall carefully.","Did Nora paint the wall?",NULL},
    };
    size_t pass=0;
    for(size_t j=0;j<sizeof c/sizeof *c;j++){
        Evidence e={0};ReadIndex i={0};bool p=false;
        bool ok=reading_next_manner(&k,c[j].body,&i,c[j].q,&e,&p);
        bool good=ok&&!p&&(c[j].v?e.n==1&&chat_equal(e.e[0].value,c[j].v)&&strstr(c[j].body,e.e[0].document):!e.n);
        if(!good)printf("FAIL %zu %s got [%s] expected [%s]\n",j+1,c[j].q,e.n?e.e[0].value:"",c[j].v?c[j].v:"");
        pass+=good;evidence_free(&e);
    }
    printf("manner and means %zu/%zu\n",pass,sizeof c/sizeof *c);kb_close(&k);return pass==sizeof c/sizeof *c?0:1;
}
