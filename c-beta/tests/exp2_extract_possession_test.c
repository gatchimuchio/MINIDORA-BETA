/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp2_extract_possession(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*v;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    static const Case c[]={
        {"Mira has a bicycle.","Who has a bicycle?","Mira"},
        {"Mira had the key.","Who had the key?","Mira"},
        {"Mira owns the bicycle.","Who owns the bicycle?","Mira"},
        {"The bicycle belongs to Mira.","Who owns the bicycle?","Mira"},
        {"The bicycle belonged to Mira.","Who owned the bicycle?","Mira"},
        {"Mira is the owner of the shop.","Who owns the shop?","Mira"},
        {"Mira was the owner of the shop.","Who owned the shop?","Mira"},
        {"The bicycle belongs to Mira.","Who does the bicycle belong to?","Mira"},
        {"The bicycle belonged to Mira.","Who did the bicycle belong to?","Mira"},
        {"Mira owns the bicycle.","What does Mira own?","bicycle"},
        {"The bicycle belongs to Mira.","What belongs to Mira?","bicycle"},
        {"The bicycle belonged to Mira.","What belonged to Mira?","bicycle"},
        {"Mira had a lantern.","What did Mira have?","lantern"},
        {"Mira holds the key.","Who has the key?","Mira"},
        {"Mira carried a bag.","Who had a bag?","Mira"},
        {"Mira's coat was red.","Whose coat was red?","Mira"},
        {"Jonas's bag was on the table.","Whose bag was on the table?","Jonas"},
        {"John Smith's bicycle was in the shed.","Whose bicycle was in the shed?","John Smith"},
        {"The coat is Mira's.","Whose is the coat?","Mira"},
        {"Mira's coat was red.","Whose coat was blue?",NULL},
        {"Mira's red bicycle cover was in the shed.","Whose bicycle was in the shed?",NULL},
        {"Mira had the bicycle.","Who owns the bicycle?",NULL},
        {"Mira owns the bicycle.","Who has the bicycle?",NULL},
        {"Mira's bicycle was in the shed.","Who owns the bicycle?",NULL},
        {"Mira owns the bicycle. Jonas owns the bicycle.","Who owns the bicycle?",NULL},
        {"Mira does not own the bicycle.","Who owns the bicycle?",NULL},
        {"Mira may own the bicycle.","Who owns the bicycle?",NULL},
        {"Mira had the key.","Who has the key?",NULL},
        {"Mira has repaired the bicycle.","Who has the bicycle?",NULL},
        {"Jonas claimed that Mira owned the bicycle.","Who owned the bicycle?",NULL},
        {"Mira owns the bicycle. Jonas owns the shop.","Who owns the shop?","Jonas"},
        {"Mira has a bicycle. Jonas has a lantern.","Who has a lantern?","Jonas"},
        {"The bag belonged to Jonas, but Mira held the bag.","Who had the bag?","Mira"},
        {"The bag belonged to Jonas, but Mira held the bag.","Who owned the bag?","Jonas"},
    };
    size_t pass=0;for(size_t j=0;j<sizeof c/sizeof*c;j++){Evidence e={0};ReadIndex i={0};bool p=false;bool ok=reading_exp2_extract_possession(&k,c[j].b,&i,c[j].q,&e,&p);
        bool good=ok&&!p&&(c[j].v?e.n==1&&chat_equal(e.e[0].value,c[j].v)&&strstr(c[j].b,e.e[0].document):!e.n);
        if(!good)printf("FAIL %zu %s got [%s] expected [%s]\n",j+1,c[j].q,e.n?e.e[0].value:"",c[j].v?c[j].v:"");
        pass+=good;evidence_free(&e);
    }printf("expanded possession %zu/%zu\n",pass,sizeof c/sizeof*c);kb_close(&k);return pass==sizeof c/sizeof*c?0:1;
}
