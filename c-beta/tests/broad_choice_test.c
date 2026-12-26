#include "../src/chat_internal.h"
bool reading_broad_choice(const Knowledge*,const char*,const char*,Evidence*);
typedef struct {const char*s,*q,*a;} Case;
int main(void){
 Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
 const Case tests[]={
 {"Mira bought cherries.","Did Mira buy apples, pears, or cherries?","cherries"},
 {"Mira bought pears.","Did Mira buy apples or pears or cherries?","pears"},
 {"Mira bought both apples and pears.","Did Mira buy apples, pears, or cherries?",NULL},
 {"Mira did not buy apples.","Did Mira buy apples, pears, or cherries?",NULL},
 {"Mira bought a red scarf.","Did Mira buy a blue scarf or a red scarf?","a red scarf"},
 {"Mira bought a blue car.","Did Mira buy red or blue cars?","blue"},
 {"Mira drove to school.","Did Mira walk or drive to school?","drive"},
 {"Mira swam across the lake.","Did Mira swim or drive?","swim"},
 {"Mira can swim.","Can Mira swim or dive?","swim"},
 {"Mira is cold.","Is Mira hot, cold, or hungry?","cold"},
 {"Mira was in Paris.","Was Mira in Paris or in London?","in Paris"},
 {"Mira opened the door.","Did Mira or Dario open the door?","Mira"},
 {"Dario opened the door.","Did Mira, Dario or Leo open the door?","Dario"},
 {"Mira opened the door. Dario opened the door.","Did Mira or Dario open the door?",NULL},
 {"Mira did not open the door.","Did Mira open or not open the door?","not open"},
 {"Mira bought apples or pears.","Did Mira buy apples, pears, or cherries?",NULL},
 {"Mira wanted to buy pears.","Did Mira buy apples, pears, or cherries?",NULL},
 {"Mira bought pears. Mira did not buy pears.","Did Mira buy apples, pears, or cherries?",NULL},
 {"Mira bought pears.","What did Mira buy: apples, pears, or cherries?","pears"},
 {"The pole is 1.5 meters tall. The tower is 160 cm tall. The tree is 180 cm tall.","Which is taller, the pole, the tower, or the tree?","the tree"},
 {"The pole is 1.5 meters tall. The tower is 160 cm tall.","Which is taller, the pole, the tower, or the tree?",NULL},
 {"The pole is 1.5 meters tall. The tower is 150 cm tall. The tree is 150 cm tall.","Which is taller, the pole, the tower, or the tree?",NULL},
 {"Mira bought red scarves and blue scarves.","Did Mira buy red or blue scarves?",NULL},
 {"Mira built a shelf.","Did Mira buy a shelf or build a shelf?","build a shelf"},
 {"Mira bought a shelf.","Did Mira purchase a shelf or build a shelf?",NULL},
 {"Mira bought shoes.","Did Mira buy a coat or shoes?","shoes"},
 {"Mira bought a coat.","Did Mira buy shoes or a coat?","a coat"},
 {"Mira bought a coat and shoes.","Did Mira buy a coat or shoes?",NULL}
 };
 size_t fail=0;
 for(size_t i=0;i<sizeof tests/sizeof tests[0];i++){
    Evidence e={0};bool ok=reading_broad_choice(&k,tests[i].s,tests[i].q,&e);const char*g=e.n?e.e[0].value:NULL;
    bool pass=ok&&((!g&&!tests[i].a)||(g&&tests[i].a&&!strcmp(g,tests[i].a)));
    if(pass&&g)for(size_t j=0;j<e.n;j++)if(!e.e[j].document||!*e.e[j].document)pass=false;
    if(!pass){printf("FAIL %zu %s // %s expected %s got %s\n",i,tests[i].s,tests[i].q,tests[i].a?tests[i].a:"NULL",g?g:"NULL");fail++;}
    evidence_free(&e);
 }
 kb_close(&k);printf("%zu checks %zu failures\n",sizeof tests/sizeof tests[0],fail);return fail?1:0;
}
