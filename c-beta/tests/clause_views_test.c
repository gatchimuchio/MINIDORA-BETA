/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_clause_views(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static int failed;
static void check(const Knowledge*k,const char*b,const char*q,const char*want,const char*alt){
    ReadIndex i={0};Evidence e={0};bool p=false;
    bool ok=reading_clause_views(k,b,&i,q,&e,&p);
    if(!ok||(want?!(e.n==1&&(chat_equal(want,e.e[0].value)||(alt&&chat_equal(alt,e.e[0].value)))&&e.e[0].document&&strstr(b,e.e[0].document)):e.n!=0)){
        fprintf(stderr,"clause views: %s -> %s expected %s\n",q,e.n?e.e[0].value:"none",want?want:"none");failed++;
    }evidence_free(&e);
}
int main(void){Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    check(&k,"In 1998, Mira opened a clinic.","When did Mira open a clinic?","1998","in 1998");
    check(&k,"On Tuesday, Mira repaired a lamp.","When did Mira repair a lamp?","Tuesday","on Tuesday");
    check(&k,"At the station, Dario greeted a visitor.","Where did Dario greet a visitor?","the station","at the station");
    check(&k,"At the harbor stood a lighthouse.","Where did a lighthouse stand?","the harbor","at the harbor");
    check(&k,"In the garden sat a gardener.","Who sat in the garden?","a gardener","gardener");
    check(&k,"A bridge was built by Mira.","Who built a bridge?","Mira",NULL);
    check(&k,"A red door was painted by Nora.","What did Nora paint?","red door","A red door");
    check(&k,"The worker who repaired the gate opened a box.","What did the worker repair?","gate","the gate");
    check(&k,"The worker who repaired the gate opened a box.","What did the worker open?","box","a box");
    check(&k,"The dog that chased a cat broke a lamp.","What did the dog chase?","cat","a cat");
    check(&k,"Mira discovered that the bridge was closed.","Was the bridge closed?","一致",NULL);
    check(&k,"Mira realized that the lamp was broken.","Was the lamp broken?","一致",NULL);
    check(&k,"Mira learned that the room was empty.","Was the room empty?","一致",NULL);
    check(&k,"Mira thought that the bridge was closed.","Was the bridge closed?",NULL,NULL);
    check(&k,"If the bridge was built by Mira.","Who built the bridge?",NULL,NULL);
    check(&k,"The bridge was built by Mira?","Who built the bridge?",NULL,NULL);
    check(&k,"The bridge could be built by Mira.","Who built the bridge?",NULL,NULL);
    check(&k,"The boy who might repair a lamp opened a box.","What did the boy repair?",NULL,NULL);
    check(&k,"The red door was painted by Nora.","Who painted the blue door?",NULL,NULL);
    check(&k,"Mira never discovered that the bridge was closed.","Was the bridge closed?",NULL,NULL);
    check(&k,"The wagon was repaired by Nora and carried a package.","What did Nora carry?",NULL,NULL);
    kb_close(&k);if(failed)return 1;puts("clause views 21 fixtures passed");return 0;
}
