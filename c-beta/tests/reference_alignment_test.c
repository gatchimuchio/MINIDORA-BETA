/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_reference_alignment(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static int fails;
static void check(const Knowledge*k,const char*b,const char*old,const char*answer,const char*q,const char*expected){
    ReadIndex idx={0};idx.recent_question=(char*)old;idx.recent_answer=(char*)answer;Evidence e={0};bool p=false;
    bool ok=reading_reference_alignment(k,b,&idx,q,&e,&p);
    bool pass=ok&&((expected&&p&&e.n==1&&chat_equal(expected,e.e[0].value)&&e.e[0].document&&strstr(b,e.e[0].document))||(!expected&&!p&&!e.n));
    if(!pass){fprintf(stderr,"FAIL: %s -> %s, want %s\n",q,e.n?e.e[0].value:"none",expected?expected:"none");fails++;}
    evidence_free(&e);
}
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    check(&k,"Mira worked at the clinic on Tuesday.","What did Mira purchase?",NULL,"Did she work at the clinic on Tuesday?","一致");
    check(&k,"Mira worked at the clinic on Tuesday.","What did Mira tell Dario?",NULL,"Did she work at the clinic on Tuesday?",NULL);
    check(&k,"Mira worked at the clinic on Tuesday.","What did Mira tell the doctor?",NULL,"Did she work at the clinic on Tuesday?",NULL);
    check(&k,"Mira did not repair the lock.","Who repaired the lamp?","Mira","Did she repair the lock?","反証");
    check(&k,"Lena purchased a lantern. She repaired it.","What did Lena purchase?","a lantern","Did she repair it?","一致");
    check(&k,"Lena purchased a lantern. She repaired it.",NULL,NULL,"Did Lena repair a lantern?","一致");
    check(&k,"A boy greeted a girl. He purchased a lantern.",NULL,NULL,"Did the boy purchase a lantern?","一致");
    check(&k,"A boy greeted a girl. He purchased a lantern.",NULL,NULL,"Did the girl purchase a lantern?",NULL);
    check(&k,"A girl greeted a woman. She purchased a lantern.",NULL,NULL,"Did the girl purchase a lantern?",NULL);
    check(&k,"The gardener repaired a fence. He met a doctor. He bought a compass.",NULL,NULL,"Did the gardener buy a compass?",NULL);
    check(&k,"A woman walked to the park. She returned home. She purchased a lantern.",NULL,NULL,"Did the woman purchase a lantern?","一致");
    check(&k,"Mira was tired.","Who was tired?","Mira","Was she tired?","一致");
    check(&k,"The radio was broken.",NULL,NULL,"Was it broken?","一致");
    check(&k,"The workers repaired a gate.",NULL,NULL,"Did they repair a gate?","一致");
    check(&k,"Lena fixed a lock. Mira fixed a lock.",NULL,NULL,"Did she fix a lock?",NULL);
    check(&k,"A woman fixed a lock. A man fixed a gate.",NULL,NULL,"Did she fix a lock?","一致");
    check(&k,"Lena fixed a lock.","Where did Mira work?",NULL,"Did she fix a lock?",NULL);
    check(&k,"The boy repaired a lock.",NULL,NULL,"Did she repair a lock?",NULL);
    check(&k,"Lena's mother was a teacher.","What did Lena purchase?",NULL,"Was her mother a teacher?","一致");
    kb_close(&k);if(fails)return 1;puts("reference-alignment fixtures passed");return 0;
}
