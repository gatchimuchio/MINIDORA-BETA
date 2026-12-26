/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
bool reading_exp_polar_clause(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct {const char*b,*q,*a;} Case;
#define Y "一致"
#define N "反証"
int main(void){
    Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
    const Case c[]={
      {"Mara washed the cup and dried the plate.","Did Mara dry the plate?",Y},
      {"Mara washed the cup, then dried the plate.","Did Mara dry the plate?",Y},
      {"Mara washed the cup and dried the plate.","Did Mara wash the cup?",Y},
      {"Mara washed the cup, and Pedro dried the plate.","Did Pedro dry the plate?",Y},
      {"Mara washed the cup, but Pedro dried the plate.","Did Pedro dry the plate?",Y},
      {"Although Mara washed the cup, Pedro dried the plate.","Did Mara wash the cup?",Y},
      {"Although Mara washed the cup, Pedro dried the plate.","Did Pedro dry the plate?",Y},
      {"Mara stayed home because Pedro closed the gate.","Did Pedro close the gate?",Y},
      {"Mara stayed home because Pedro closed the gate.","Did Mara stay home?",Y},
      {"Mara did not wash the cup, but dried the plate.","Did Mara dry the plate?",Y},
      {"Mara did not wash the cup, but dried the plate.","Did Mara wash the cup?",N},
      {"Mara did not wash the cup and dry the plate.","Did Mara wash the cup?",NULL},
      {"Mara did not wash the cup and dry the plate.","Did Mara dry the plate?",NULL},
      {"The box is red and heavy.","Is the box heavy?",Y},
      {"The box is not red but blue.","Is the box blue?",Y},
      {"The box is not red but blue.","Is the box red?",N},
      {"The box is not red and heavy.","Is the box heavy?",NULL},
      {"Mara has repaired the radio and cleaned the shelf.","Has Mara cleaned the shelf?",Y},
      {"Mara will repair the radio and clean the shelf.","Will Mara clean the shelf?",Y},
      {"Mara bought apples and oranges.","Did Mara buy oranges?",Y},
      {"Mara bought apples and oranges.","Did Mara buy apples?",Y},
      {"Mara bought apples but not oranges.","Did Mara buy oranges?",N},
      {"Mara mixed flour and water.","Did Mara mix water?",NULL},
      {"Mara mixed flour and water.","Did Mara mix flour?",NULL},
      {"Mara bought a red and blue balloon.","Did Mara buy a red?",NULL},
      {"On Tuesday, Mara opened the gate.","Did Mara open the gate?",Y},
      {"After lunch, Mara opened the gate.","Did Mara open the gate?",Y},
      {"Yesterday, Mara opened the gate.","Did Mara open the gate?",Y},
      {"If Mara opened the gate, Pedro left.","Did Pedro leave?",NULL},
      {"Mara said that Pedro closed the gate and washed the plate.","Did Pedro wash the plate?",NULL},
      {"Mara bought apples or oranges.","Did Mara buy oranges?",NULL},
      {"Mara washed the cup and dried the plate. Mara did not dry the plate.","Did Mara dry the plate?",NULL},
      {"Mara washed the cup. Mara dried the plate.","Did Mara wash the cup and dry the plate?",Y},
      {"Mara washed the cup. Mara did not dry the plate.","Did Mara wash the cup and dry the plate?",N},
      {"Mara washed the cup.","Did Mara wash the cup and dry the plate?",NULL},
      {"The box is red. The box is heavy.","Is the box red and heavy?",Y},
      {"The box is red. The box is not heavy.","Is the box red and heavy?",N},
      {"The box is red.","Is the box red and heavy?",NULL},
      {"Mara washed the cup and dried the plate.","Didn't Mara wash the cup and dry the plate?",NULL},
      {"Mara washed the cup and dried the plate.","Did Mara wash the cup or dry the plate?",NULL},
    };
    size_t pass=0;
    for(size_t j=0;j<sizeof c/sizeof*c;j++){
      Evidence e={0};bool p=false;bool ok=reading_exp_polar_clause(&k,c[j].b,NULL,c[j].q,&e,&p);
      bool good=ok&&(c[j].a?p&&e.n==1&&chat_equal(e.e[0].value,c[j].a):!e.n&&!p);
      pass+=good;if(!good)fprintf(stderr,"%zu %s => %s expected %s\n",j,c[j].q,e.n?e.e[0].value:"unresolved",c[j].a?c[j].a:"unresolved");
      evidence_free(&e);
    }kb_close(&k);printf("exp-polar-clause %zu/%zu\n",pass,sizeof c/sizeof*c);return pass==sizeof c/sizeof*c?0:1;
}
