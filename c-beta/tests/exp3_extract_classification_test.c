/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp3_extract_classification(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*v;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    static const Case c[]={
        {"Mira contacted Noel. Noel, a teacher, lived in Rome.","Which teacher did Mira contact?","Noel"},
        {"Noel, a teacher, lived in Rome. Mira contacted Noel.","Which teacher did Mira contact?","Noel"},
        {"Noel contacted Mira. Noel, a teacher, lived in Rome.","Which teacher contacted Mira?","Noel"},
        {"Mira interviewed Noel. A teacher named Noel worked there.","Which teacher did Mira interview?","Noel"},
        {"Mira interviewed Noel. Noel worked as a teacher.","Which teacher did Mira interview?","Noel"},
        {"Mira contacted Noor. Noor served as a doctor.","Which doctor did Mira contact?","Noor"},
        {"Mira contacted Noor. Noor, a medical doctor, lived in Rome.","Which medical doctor did Mira contact?","Noor"},
        {"Mira contacted Noel and Jonas. Noel, a teacher, lived in Rome.","Which teacher did Mira contact?","Noel"},
        {"Mira contacted Noel. Jonas, a teacher, lived in Rome.","Which teacher did Mira contact?",NULL},
        {"Mira contacted Noel. Noel, a teacher, lived in Rome.","Which scientist did Mira contact?",NULL},
        {"Mira contacted Noel. Noel was not a teacher.","Which teacher did Mira contact?",NULL},
        {"Mira contacted Noel. Mira claimed that Noel worked as a teacher.","Which teacher did Mira contact?",NULL},
        {"Mira contacted Noel. Noel, a teacher, lived in Rome. Mira contacted Jonas. Jonas, a teacher, lived in Paris.","Which teacher did Mira contact?",NULL},
        {"Mira contacted Noel. An engineer named Mira worked there.","Which engineer did Mira contact?",NULL},
        {"Mira contacted Noor. Noor worked as a teacher. Mira contacted the teacher.","Which teacher did Mira contact?",NULL}
    };
    size_t pass=0;for(size_t j=0;j<sizeof c/sizeof*c;j++){Evidence e={0};ReadIndex i={0};bool p=false;bool ok=reading_exp3_extract_classification(&k,c[j].b,&i,c[j].q,&e,&p);
        bool good=ok&&!p&&(c[j].v?e.n==1&&chat_equal(e.e[0].value,c[j].v)&&strstr(c[j].b,e.e[0].document):!e.n);
        if(!good)printf("FAIL %zu %s got [%s] expected [%s]\n",j+1,c[j].q,e.n?e.e[0].value:"",c[j].v?c[j].v:"");
        pass+=good;evidence_free(&e);
    }printf("expanded classification %zu/%zu\n",pass,sizeof c/sizeof*c);kb_close(&k);return pass==sizeof c/sizeof*c?0:1;
}
