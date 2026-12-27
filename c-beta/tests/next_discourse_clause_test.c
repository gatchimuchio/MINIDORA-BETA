/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_next_discourse_clause(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*v;bool polar;}Case;
static size_t pass,count;
static void check(Knowledge*k,const Case*c,const ReadIndex*i){
    Evidence e={0};bool p=false;
    bool ok=reading_next_discourse_clause(k,c->b,i,c->q,&e,&p);
    bool good=ok&&p==c->polar&&(!c->v?!e.n:e.n==1&&chat_equal(e.e[0].value,c->v)&&e.e[0].document&&strstr(c->b,e.e[0].document));
    count++;if(good)pass++;
    printf("%s %zu <%s> => <%s>, expected <%s>\n",good?"OK":"FAIL",count,c->q,e.n?e.e[0].value:"",c->v?c->v:"");
    evidence_free(&e);
}
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const Case cases[]={
        {"Mara washed the cup and dried the plate.","What did Mara dry?","plate",false},
        {"Mara washed the cup and dried the plate.","Who dried the plate?","Mara",false},
        {"Mara washed the cup and then dried the plate.","What did Mara dry?","plate",false},
        {"Mara washed the cup, then dried the plate.","What did Mara dry?","plate",false},
        {"Mara washed the cup; dried the plate.","What did Mara dry?","plate",false},
        {"Mara washed the cup. Then dried the plate.","What did Mara dry?","plate",false},
        {"Mara washed the cup. Dried the plate.","What did Mara dry?",NULL,false},
        {"Mara washed the cup.\n\nThen dried the plate.","What did Mara dry?",NULL,false},
        {"Mara washed the cup and dried the plate.","Did Mara dry the plate?","一致",true},
        {"Mara painted the wall, and Neri the door.","What did Neri paint?","door",false},
        {"Mara painted the wall, and Neri the door.","Who painted the door?","Neri",false},
        {"Mara washed the cup; Neri the plate.","What did Neri wash?","plate",false},
        {"Mara painted the wall, and Neri did too.","What did Neri paint?","wall",false},
        {"Mara painted the wall. Neri did too.","What did Neri paint?","wall",false},
        {"Mara painted the wall. Neri does too.","What did Neri paint?",NULL,false},
        {"Mara painted the wall. Neri did too.","Who painted the ceiling?",NULL,false},
        {"Mara painted the wall, and Neri the door.","What did Mara paint?",NULL,false},
        {"Mara painted the wall, and Neri the door. Neri painted the table.","What did Neri paint?",NULL,false},
        {"Mara bought a kettle. She repaired it.","What did Mara repair?",NULL,false},
        {"Mara washed the cup. She dried the plate.","What did Mara dry?","plate",false},
        {"Mara washed the cup. She dried the plate.","What did she dry?","plate",false},
        {"Mara washed the cup. She dried the plate.","What did he dry?",NULL,false},
        {"Mara met Neri. She dried the plate.","What did she dry?",NULL,false},
        {"Mara worked with Neri. She dried the plate.","What did she dry?",NULL,false},
        {"Mara put the kettle on the table. It was red.","What color was it?",NULL,false},
        {"The mother washed the cup. She dried the plate.","What did the mother dry?","plate",false},
        {"The father washed the cup. She dried the plate.","What did the father dry?",NULL,false},
        {"Mara bought a kettle. It was red.","What color was it?","red",false},
        {"Mara bought a kettle. It was red.","What color was the kettle?","red",false},
        {"Mara bought a kettle. It was red.","What color was Mara?",NULL,false},
        {"Mara painted a table. It was blue.","What color was the table?","blue",false},
        {"Mara washes the cup and dried the plate.","What did Mara dry?",NULL,false},
        {"Mara might wash the cup and dry the plate.","What did Mara dry?",NULL,false},
        {"Mara did not wash the cup and dried the plate.","What did Mara dry?",NULL,false},
        {"Mara said Neri washed the cup and dried the plate.","What did Neri dry?",NULL,false},
        {"Mara washed the cup and then dried the plate. Jules washed the cup and then dried a bowl.","What did Mara dry?","plate",false},
        {"Mara washed the cup and then dried the plate. Mara washed a bowl and then dried the tray.","What did Mara dry?",NULL,false},
        {"Mara washed the cup and Neri dried the plate.","What did Mara dry?",NULL,false},
        {"Mara washed the cup and the plate.","Who washed the plate?",NULL,false}
    };
    for(size_t j=0;j<sizeof cases/sizeof*cases;j++)check(&k,cases+j,NULL);
    ReadIndex i={0};i.accepted.complete=true;i.recent_question=chat_dup("What did Mara wash?");i.recent_answer=chat_dup("cup");
    assert(result_add_source_answer(&i.accepted,i.recent_question,i.recent_answer,"fixture","Mara washed the cup."));
    const Case follow[]={
        {"Mara washed the cup. Then dried the plate.","Then what?","dried the plate",false},
        {"Mara washed the cup. Then dried the plate.","What happened next?","dried the plate",false},
        {"Mara washed the cup. Then Mara dried the plate.","What next?","dried the plate",false},
        {"Mara washed the cup. Neri dried the plate.","Then what?",NULL,false},
        {"Mara washed the cup.\n\nThen dried the plate.","Then what?",NULL,false},
        {"Mara washed the bowl. Then dried the plate.","Then what?",NULL,false}
    };
    for(size_t j=0;j<sizeof follow/sizeof*follow;j++)check(&k,follow+j,&i);
    reading_index_free(&i);
    kb_close(&k);printf("%zu/%zu clause fixtures passed\n",pass,count);return pass==count?0:1;
}
