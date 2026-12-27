/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_next_entity_composition(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*body,*q,*answer;} Case;
static bool proof(const char*b,const char*d){
    while(*d){const char*z=strchr(d,'\n');if(!z)z=d+strlen(d);char*s=chat_slice(d,(size_t)(z-d));bool ok=s&&strstr(b,s);free(s);if(!ok)return false;d=*z?z+1:z;}
    return true;
}
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));ReadIndex i={0};
    static const Case cases[]={
        {"Mira is the owner of the bakery. Mira bought a radio.","What did the owner of the bakery buy?","radio"},
        {"Mira is the owner of the bakery. Mira bought a radio.","What did the bakery's owner buy?","radio"},
        {"The bakery's owner is Mira. Mira bought a radio.","What did the owner of the bakery buy?","radio"},
        {"Mira owns the bakery. Mira bought a radio.","What did the bakery's owner buy?","radio"},
        {"The bakery belongs to Mira. Mira bought a radio.","What did the bakery's owner buy?","radio"},
        {"Rina is Lena's daughter. Rina traveled to Kyoto.","Where did the daughter of Lena travel?","Kyoto"},
        {"Rina is the eldest daughter of Lena. Rina traveled to Kyoto.","Where did Lena's eldest daughter travel?","Kyoto"},
        {"Rina, Lena's daughter, bought a radio.","What did Lena's daughter buy?","radio"},
        {"Lena's daughter, Rina, bought a radio.","What did the daughter of Lena buy?","radio"},
        {"Nora, a chemist from Lima, bought a radio.","What did the chemist from Lima buy?","radio"},
        {"Nora is a chemist from Lima. Nora met Taro.","Who did the chemist from Lima meet?","Taro"},
        {"Nora is a chemist from Lima. The chemist from Lima bought a radio.","What did Nora buy?","radio"},
        {"Mira is the owner of the bakery. The bakery's owner bought a radio.","What did the owner of the bakery buy?","radio"},
        {"Mira is the owner of the bakery. The owner of the bakery bought a radio.","What did Mira buy?","radio"},
        {"Taro designed the bridge. Taro bought a bicycle.","What did the bridge's designer buy?","bicycle"},
        {"The bridge was designed by Taro. Taro bought a bicycle.","What did the designer of the bridge buy?","bicycle"},
        {"Nora wrote the book. Nora moved to Tokyo.","Where did the author of the book move?","Tokyo"},
        {"The book was written by Nora. Nora moved to Tokyo.","Where did the book's author move?","Tokyo"},
        {"Mara founded the school. Mara traveled to Rome.","Where did the founder of the school travel?","Rome"},
        {"Mara is the captain of the ship. Mara met Rika.","Who did the ship's captain meet?","Rika"},
        {"Taro is the electrician from Eastport. Mira thanked Taro.","Who did the electrician from Eastport thank?",NULL},
        {"Taro is the electrician from Eastport. Mira met the electrician from Eastport.","Who did Mira meet?","Taro"},
        {"Taro is the electrician from Eastport. Mira delivered a letter to the electrician from Eastport.","What did Mira deliver to Taro?","letter"},
        {"Nora is the chemist from Lima. Aki is a chemist from Quito. Nora bought a radio. Aki bought a watch.","What did the chemist from Lima buy?","radio"},
        {"Mira is the owner of the bakery. Theo is the owner of the bakery. Mira bought a radio. Theo bought a watch.","What did the bakery's owner buy?",NULL},
        {"Rina is Lena's daughter. Rina bought a radio. Theo bought a watch.","What did Mara's daughter buy?",NULL},
        {"Mira is the owner of the bakery. Mira bought a radio.","What did the bakery's manager buy?",NULL},
        {"Mira is the owner of the bakery. Taro bought a radio.","What did the bakery's owner buy?",NULL},
        {"Mira may be the owner of the bakery. Mira bought a radio.","What did the bakery's owner buy?",NULL},
        {"Mira is not the owner of the bakery. Mira bought a radio.","What did the bakery's owner buy?",NULL},
        {"Mira was the owner of the bakery. Mira buys a radio.","What does the bakery's owner buy?",NULL},
        {"Mira was the owner of the bakery. Mira bought a radio.","What did the bakery's owner buy?","radio"},
        {"Mira owns the bakery. Mira bought a radio.","What did the bakery's owner sell?",NULL},
        {"Mira owns the bakery. Mira bought a radio. Mira bought a bicycle.","What did the bakery's owner buy?",NULL},
        {"Mira owns the bakery. Mira did not buy a radio.","What did the bakery's owner buy?",NULL},
        {"Mira owns the bakery. Mira wanted to buy a radio.","What did the bakery's owner buy?",NULL},
        {"Mira is the owner of the bakery. The bakery's owner bought a radio.","What did the owner of the library buy?",NULL},
        {"Aki is the teacher from North City. Aki repaired a radio.","What did the teacher from South City repair?",NULL},
        {"Taro was the manager of the shop. Taro opened a box.","What did the shop's manager open?","box"}
    };
    size_t pass=0;
    for(size_t j=0;j<sizeof cases/sizeof cases[0];j++){
        const Case*c=&cases[j];Evidence e={0};bool polar=false;bool ok=reading_next_entity_composition(&k,c->body,&i,c->q,&e,&polar);
        const char*v=e.n?e.e[0].value:"";
        bool good=ok&&!polar&&(!e.n||proof(c->body,e.e[0].document))&&(c->answer?e.n&&chat_equal(v,c->answer):!e.n);
        pass+=good;printf("%s %zu %s => [%s], expected [%s]\n",good?"OK":"FAIL",j+1,c->q,v,c->answer?c->answer:"");evidence_free(&e);
    }
    printf("%zu/%zu\n",pass,sizeof cases/sizeof cases[0]);kb_close(&k);return pass==sizeof cases/sizeof cases[0]?0:1;
}
