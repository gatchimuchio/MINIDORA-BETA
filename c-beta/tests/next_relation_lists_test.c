/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_next_relation_lists(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct {const char*body,*q,*value;} Case;
static bool proof(const char*body,const char*document){
    while(*document){const char*z=strchr(document,'\n');if(!z)z=document+strlen(document);
        char*p=chat_slice(document,(size_t)(z-document));bool exists=p&&strstr(body,p);free(p);if(!exists)return false;document=*z?z+1:z;
    }return true;
}
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));ReadIndex idx={0};
    static const Case cases[]={
        {"Mara bought a lantern and a rope.","What things did Mara buy?","lantern and rope"},
        {"Mara bought a lantern, a rope, and a compass.","What things did Mara buy?","lantern, rope and compass"},
        {"Mara bought a lantern, a rope and a compass.","Name two things Mara bought.","lantern and rope"},
        {"Mara bought a lantern. Mara bought a rope.","What things did Mara buy?","lantern and rope"},
        {"Mara bought a lantern. Taro bought a cup. Mara bought a rope.","What things did Mara buy?","lantern and rope"},
        {"Mara bought a lantern. Mara bought a rope. Mara bought a lantern.","What things did Mara buy?","lantern and rope"},
        {"Mara bought a lantern. Mara bought a rope. Mara bought a cup.","Name two things Mara bought.","lantern and rope"},
        {"Mara bought a lantern. Mara bought a rope.","Name three things Mara bought.",NULL},
        {"Mara bought a lantern.","What things did Mara buy?",NULL},
        {"Mara bought a lantern or a rope.","What things did Mara buy?",NULL},
        {"Mara wanted to buy a lantern and a rope.","What things did Mara buy?",NULL},
        {"Mara did not buy a lantern and a rope.","What things did Mara buy?",NULL},
        {"Mara bought a lantern. Taro bought a rope.","What things did Mara buy?",NULL},
        {"Mara bought a lantern, and Taro bought a rope.","What things did Mara buy?",NULL},
        {"Mara bought a lantern. Mara gave away a rope.","What things did Mara buy?",NULL},
        {"Mara bought a lantern. Mara bought a rope.","What things does Mara buy?",NULL},
        {"Mara bought pictures of Sam and Lena.","What things did Mara buy?",NULL},
        {"Mara bought a red and blue chair.","What things did Mara buy?",NULL},
        {"Mara visited three countries: France, Italy and Spain.","Which countries did Mara visit?","France, Italy and Spain"},
        {"Mara visited two countries: France and Italy.","Which countries did Mara visit?","France and Italy"},
        {"Mara visited two countries: France, Italy and Spain.","Which countries did Mara visit?",NULL},
        {"Mara visited three countries: France, Italy and Spain.","Name two countries Mara visited.","France and Italy"},
        {"The flag's colors are red, yellow and green.","What are the colors of the flag?","red, yellow and green"},
        {"The colors of the flag are red and white.","What are the colors of the flag?","red and white"},
        {"The colors of the flag were red and white.","What are the colors of the flag?",NULL},
        {"The colors of the flag were red and white.","What were the colors of the flag?","red and white"},
        {"The colors of the flag are red and white.","What are the two colors of the flag?","red and white"},
        {"The colors of the flag are red, blue and white.","What are the two colors of the flag?",NULL},
        {"The colors of the flag are red, blue and white.","Name two colors of the flag.","red and blue"},
        {"The colors of the flag are red and white. The colors of the flag are blue and yellow.","What are the colors of the flag?",NULL},
        {"The ingredients of the soup include beans. The ingredients of the soup include carrots.","What are the ingredients of the soup?","beans and carrots"},
        {"The soup contains three ingredients: beans, carrots and salt.","What are the ingredients of the soup?","beans, carrots and salt"},
        {"The ingredients of the soup include beans and carrots. The ingredients of the stew include beef and potato.","What are the ingredients of the soup?","beans and carrots"},
        {"The ingredients of the soup include beans and carrots.","What are the ingredients of the cake?",NULL},
        {"The ingredients include beans and carrots.","Name two ingredients.","beans and carrots"},
        {"The ingredients include beans, carrots and salt.","What are the ingredients?","beans, carrots and salt"},
        {"Rina and Sora built the gate.","Who all built the gate?","Rina and Sora"},
        {"Rina built the gate. Sora built the gate.","Who all built the gate?","Rina and Sora"},
        {"Rina built the gate. Sora built the fence.","Who all built the gate?",NULL},
        {"Rina and Sora built the gate.","Who all built the fence?",NULL},
        {"Rina or Sora built the gate.","Who all built the gate?",NULL},
        {"The colors of the flag are red and white. The colors of the flag include red.","What are the colors of the flag?","red and white"},
        {"The colors of the flag are red and white. The colors of the flag include yellow.","What are the colors of the flag?",NULL},
        {"Mara bought a lantern, a rope, a compass.","What things did Mara buy?","lantern, rope and compass"},
        {"Mara bought apples and pears.","Which fruits did Mara buy?","apples and pears"}
    };
    size_t pass=0;
    for(size_t j=0;j<sizeof cases/sizeof cases[0];j++){
        Evidence e={0};bool polar=false;const Case*c=&cases[j];bool ok=reading_next_relation_lists(&k,c->body,&idx,c->q,&e,&polar);
        const char*ans=e.n?e.e[0].value:"";
        bool good=ok&&!polar&&(!e.n||proof(c->body,e.e[0].document))&&(c->value?e.n&&chat_equal(ans,c->value):!e.n);
        pass+=good;printf("%s %zu %s => [%s] expected [%s]\n",good?"OK":"FAIL",j+1,c->q,ans,c->value?c->value:"");evidence_free(&e);
    }
    printf("%zu/%zu\n",pass,sizeof cases/sizeof cases[0]);kb_close(&k);return pass==sizeof cases/sizeof cases[0]?0:1;
}
