/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_report_projection(const Knowledge*,const char*,const char*,Evidence*,bool*);
static int failures;
static void check(const Knowledge*k,const char*b,const char*q,const char*v,bool p){
    Evidence e={0};bool polar=false,ok=reading_report_projection(k,b,q,&e,&polar);
    if(!ok||(v?!(e.n==1&&chat_equal(e.e[0].value,v)&&polar==p&&strstr(b,e.e[0].document)):e.n!=0)){
        fprintf(stderr,"report: %s -> %s wanted %s\n",q,e.n?e.e[0].value:"none",v?v:"none");failures++;
    }evidence_free(&e);
}
int main(void){Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    check(&k,"Mira explained that the bridge was closed.","What did Mira explain?","the bridge was closed",false);
    check(&k,"Lina thought the box was empty.","What did Lina think?","the box was empty",false);
    check(&k,"A visitor reported that the door was open.","Who reported that the door was open?","A visitor",false);
    check(&k,"Kei wanted to repair the window.","What did Kei want to do?","repair the window",false);
    check(&k,"Nora planned to travel to Paris.","What did Nora plan?","to travel to Paris",false);
    check(&k,"Mira felt exhausted.","How did Mira feel?","exhausted",false);
    check(&k,"Haru told Mina that the bus was late.","What did Haru tell Mina?","the bus was late",false);
    check(&k,"Haru told Mina that the bus was late.","Who did Haru tell that the bus was late?","Mina",false);
    check(&k,"Haru asked Mina whether the bus arrived.","What did Haru ask Mina?","whether the bus arrived",false);
    check(&k,"Mira believed that the bridge was closed.","Did Mira believe that the bridge was closed?","一致",true);
    check(&k,"Mira did not believe that the bridge was closed.","Did Mira believe that the bridge was closed?","反証",true);
    check(&k,"Mira suspects that the bridge is closed.","Does Mira suspect that the bridge is closed?","一致",true);
    check(&k,"Mira suspected that the bridge was closed.","Does Mira suspect that the bridge was closed?",NULL,false);
    check(&k,"Mira said the bridge was closed.","Did the bridge close?",NULL,false);
    check(&k,"Mira thought the bridge was closed.","What did Mina think?",NULL,false);
    check(&k,"Mira thought the bridge was closed. Mira thought the bridge was open.","What did Mira think?",NULL,false);
    check(&k,"If Mira thought the bridge was closed.","What did Mira think?",NULL,false);
    check(&k,"Mira did not believe the bridge was closed.","What did Mira believe?",NULL,false);
    check(&k,"Mira said the bridge was closed.","What did she say?",NULL,false);
    check(&k,"Mira thought the box was empty. Ada thought the box was empty.","Who thought the box was empty?",NULL,false);
    kb_close(&k);if(failures)return 1;puts("report projection 20 fixtures passed");return 0;}
