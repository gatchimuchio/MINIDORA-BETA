/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp3_extract_total(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*v;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    static const Case c[]={
        {"Mira bought 3 apples on Monday. Mira bought 4 apples on Tuesday.","How many apples did Mira buy in total?","7"},
        {"Mira bought three apples on Monday. Mira bought four apples on Tuesday. Mira bought two apples on Friday.","How many apples did Mira buy in total?","9"},
        {"Mira bought 3 apples on Monday. Mira bought 3 apples on Monday. Mira bought 4 apples on Tuesday.","How many apples did Mira buy in total?","7"},
        {"Mira bought 3 apples on 12 March. Mira bought 4 apples on March 13.","How many apples did Mira buy in total?","7"},
        {"Mira bought 3 apples on 12 March 2020. Mira bought 4 apples on March 12 2021.","How many apples did Mira buy in total?","7"},
        {"Mira bought 3 apples on Monday. Jonas bought 8 apples on Tuesday. Mira bought 4 apples on Thursday.","How many apples did Mira buy in total?","7"},
        {"Mira bought 3 apples on Monday. Mira bought 4 pears on Tuesday. Mira bought 2 apples on Friday.","How many apples did Mira buy in total?","5"},
        {"Mira bought 3 apples on Monday. Mira bought 4 apples on Monday.","How many apples did Mira buy in total?",NULL},
        {"Mira bought 3 apples on Monday. Mira bought 3 apples on Monday.","How many apples did Mira buy in total?",NULL},
        {"Mira bought 3 apples. Mira bought 4 apples on Tuesday.","How many apples did Mira buy in total?",NULL},
        {"Mira bought 3 apples on Monday. Mira bought 4 apples on Tuesday. Mira bought several apples on Wednesday.","How many apples did Mira buy in total?",NULL},
        {"Mira bought 3 apples on Monday. Mira bought 4 apples on 12 March.","How many apples did Mira buy in total?",NULL},
        {"Mira bought 3 apples on 12 March 2020. Mira bought 4 apples on 13 March.","How many apples did Mira buy in total?",NULL},
        {"Mira bought 3 apples on Monday. Mira bought 4 apples on Tuesday.","How many apples did Mira buy?",NULL},
        {"Mira bought 3 apples on Monday. Mira bought 4 apples on Tuesday.","How many apples did Jonas buy in total?",NULL},
        {"Mira bought 3 apples on Monday. Mira sold 4 apples on Tuesday.","How many apples did Mira buy in total?",NULL}
    };
    size_t pass=0;for(size_t j=0;j<sizeof c/sizeof*c;j++){Evidence e={0};ReadIndex i={0};bool p=false;bool ok=reading_exp3_extract_total(&k,c[j].b,&i,c[j].q,&e,&p);
        bool good=ok&&!p&&(c[j].v?e.n==1&&chat_equal(e.e[0].value,c[j].v)&&strstr(c[j].b,e.e[0].document):!e.n);
        if(!good)printf("FAIL %zu %s got [%s] expected [%s]\n",j+1,c[j].q,e.n?e.e[0].value:"",c[j].v?c[j].v:"");
        pass+=good;evidence_free(&e);
    }printf("expanded total %zu/%zu\n",pass,sizeof c/sizeof*c);kb_close(&k);return pass==sizeof c/sizeof*c?0:1;
}
