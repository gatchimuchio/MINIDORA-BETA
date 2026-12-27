/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
bool reading_exp2_polar_boolean(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*a;} Case;
#define Y "一致"
#define N "反証"
int main(void){
 Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
 const Case c[]={
 {"Mara both opened the gate and closed the door.","Did Mara open the gate?",Y},
 {"Mara both opened the gate and closed the door.","Did Mara close the door?",Y},
 {"Mara opened both the gate and the door.","Did Mara open the door?",Y},
 {"Both Mara and Nora opened the gate.","Did Nora open the gate?",Y},
 {"Mara both opened the gate and closed the door.","Did Mara open the door?",NULL},
 {"Mara neither opened the gate nor closed the door.","Did Mara open the gate?",N},
 {"Mara neither opened the gate nor closed the door.","Did Mara close the door?",N},
 {"Mara neither opened the gate nor closed the door.","Didn't Mara close the door?",Y},
 {"Mara opened neither the gate nor the door.","Did Mara open the door?",N},
 {"Neither Mara nor Nora opened the gate.","Did Nora open the gate?",N},
 {"Mara neither bought a red dog nor fed a cat.","Did Mara buy a dog?",NULL},
 {"Mara either opened the gate or closed the door.","Did Mara open the gate?",NULL},
 {"Either Mara or Nora opened the gate.","Did Nora open the gate?",NULL},
 {"Mara opened the gate. Mara closed the door.","Did Mara both open the gate and close the door?",Y},
 {"Mara opened the gate.","Did Mara both open the gate and close the door?",NULL},
 {"Mara opened the gate. Mara did not close the door.","Did Mara both open the gate and close the door?",N},
 {"Mara did not open the gate.","Did Mara both open the gate and close the door?",N},
 {"Mara opened the gate.","Did Mara either open the gate or close the door?",Y},
 {"Mara did not open the gate. Mara did not close the door.","Did Mara either open the gate or close the door?",N},
 {"Mara did not open the gate.","Did Mara either open the gate or close the door?",NULL},
 {"Mara did not open the gate. Mara did not close the door.","Did Mara neither open the gate nor close the door?",Y},
 {"Mara opened the gate.","Did Mara neither open the gate nor close the door?",N},
 {"Mara either opened the gate or closed the door.","Did Mara either open the gate or close the door?",Y},
 {"Mara either opened the gate or closed the door.","Did Mara both open the gate and close the door?",NULL},
 {"Mara either opened the gate or closed the door.","Did Mara neither open the gate nor close the door?",N},
 {"Mara both opened the gate and closed the door.","Did Mara either close the door or open the gate?",Y},
 {"Mara neither opened the gate nor closed the door.","Did Mara either open the gate or close the door?",N},
 {"Mara neither opened the gate nor closed the door.","Did Mara both open the gate and close the door?",N},
 {"Mara neither opened the gate nor closed the door.","Did Mara neither close the door nor open the gate?",Y},
 {"Mara either opened the gate or closed the door.","Did Mara open the gate or close the door?",NULL},
 {"Mara opened the gate. Nora opened the gate.","Did both Mara and Nora open the gate?",Y},
 {"Mara opened the gate.","Did either Mara or Nora open the gate?",Y},
 {"Mara opened the gate. Nora did not open the gate.","Did both Mara and Nora open the gate?",N},
 {"Mara opened the gate. Mara did not open the gate.","Did Mara either open the gate or close the door?",NULL},
 {"Mara both opened the gate and closed the door. Mara did not open the gate.","Did Mara open the gate?",NULL},
 {"Mara neither opened the gate nor closed the door. Mara opened the gate.","Did Mara open the gate?",NULL},
 {"Mara may have both opened the gate and closed the door.","Did Mara open the gate?",NULL},
 {"If Mara both opened the gate and closed the door, Nora left.","Did Mara open the gate?",NULL},
 {"Mara both opened the gate and closed the door.","Did Nora open the gate?",NULL},
 {"Mara both opened the gate and closed the door.","Does Mara open the gate?",NULL},
 {"Mara is neither awake nor alert.","Is Mara awake?",N},
 {"Mara is both awake and alert.","Is Mara alert?",Y},
 {"Mara is either awake or alert.","Is Mara awake?",NULL},
 {"Mara is awake. Nora is awake.","Are both Mara and Nora awake?",Y},
 };
 size_t pass=0;
 for(size_t j=0;j<sizeof c/sizeof*c;j++){
   Evidence e={0};bool p=false;bool ok=reading_exp2_polar_boolean(&k,c[j].b,NULL,c[j].q,&e,&p);
   bool good=ok&&(c[j].a?p&&e.n==1&&chat_equal(e.e[0].value,c[j].a):!e.n&&!p);
   if(!good)fprintf(stderr,"%zu %s / %s => %s expected %s\n",j,c[j].b,c[j].q,e.n?e.e[0].value:"unresolved",c[j].a?c[j].a:"unresolved");
   pass+=good;evidence_free(&e);
 }
 kb_close(&k);printf("exp2-polar-boolean %zu/%zu\n",pass,sizeof c/sizeof*c);return pass==sizeof c/sizeof*c?0:1;
}
