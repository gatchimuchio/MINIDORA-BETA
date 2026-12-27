/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
bool reading_exp2_polar_actuality(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*a;} Case;
#define Y "一致"
#define N "反証"
int main(void){
 Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
 const Case c[]={
 {"Mara managed to open the gate.","Did Mara open the gate?",Y},
 {"Mara succeeded in opening the gate.","Did Mara open the gate?",Y},
 {"Mara failed to open the gate.","Did Mara open the gate?",N},
 {"Mara did not manage to open the gate.","Did Mara open the gate?",N},
 {"Mara didn’t manage to open the gate.","Did Mara open the gate?",N},
 {"Mara tried to open the gate.","Did Mara open the gate?",NULL},
 {"Mara wanted to open the gate.","Did Mara open the gate?",NULL},
 {"Mara refused to open the gate.","Did Mara open the gate?",NULL},
 {"Mara failed to open the gate.","Did Mara try to open the gate?",NULL},
 {"Mara attempted to open the gate.","Did Mara try to open the gate?",Y},
 {"Mara refused to open the gate.","Did Mara refuse to open the gate?",Y},
 {"Mara planned to open the gate.","Did Mara intend to open the gate?",Y},
 {"Mara failed to open the gate.","Did Mara succeed in opening the gate?",N},
 {"Mara managed to open the gate.","Did Mara fail to open the gate?",N},
 {"Mara managed to open the gate.","Could Mara open the gate?",Y},
 {"Mara failed to open the gate.","Could Mara open the gate?",NULL},
 {"Mara was able to open the gate.","Could Mara open the gate?",Y},
 {"Mara was unable to open the gate.","Could Mara open the gate?",N},
 {"Mara is able to open the gate.","Can Mara open the gate?",Y},
 {"Mara is unable to open the gate.","Can Mara open the gate?",N},
 {"Mara is capable of opening the gate.","Can Mara open the gate?",Y},
 {"Mara is incapable of opening the gate.","Can Mara open the gate?",N},
 {"Mara could open the gate.","Was Mara able to open the gate?",Y},
 {"Mara could not open the gate.","Was Mara able to open the gate?",N},
 {"Mara is permitted to enter the hall.","May Mara enter the hall?",Y},
 {"Mara is prohibited from entering the hall.","May Mara enter the hall?",N},
 {"Mara is forbidden to enter the hall.","May Mara enter the hall?",N},
 {"Mara was not permitted to enter the hall.","Was Mara allowed to enter the hall?",N},
 {"Mara is allowed to enter the hall.","Can Mara enter the hall?",NULL},
 {"Mara was allowed to enter the hall.","Did Mara enter the hall?",NULL},
 {"Mara is required to enter the hall.","Must Mara enter the hall?",Y},
 {"Mara has to enter the hall.","Must Mara enter the hall?",Y},
 {"Mara is not required to enter the hall.","Must Mara enter the hall?",N},
 {"Mara has managed to open the gate.","Has Mara opened the gate?",Y},
 {"Mara has failed to open the gate.","Has Mara opened the gate?",N},
 {"Mara had succeeded in opening the gate.","Had Mara opened the gate?",Y},
 {"Mara had succeeded in opening the gate.","Has Mara opened the gate?",NULL},
 {"Mara managed to open the gate.","Did Mara open the door?",NULL},
 {"Nora managed to open the gate.","Did Mara open the gate?",NULL},
 {"If Mara managed to open the gate, Nora left.","Did Mara open the gate?",NULL},
 {"Mara may manage to open the gate.","Did Mara open the gate?",NULL},
 {"Mara managed to open the gate. Mara did not open the gate.","Did Mara open the gate?",NULL},
 {"Mara managed to open the gate.","Does Mara open the gate?",NULL},
 };
 size_t pass=0;
 for(size_t j=0;j<sizeof c/sizeof*c;j++){
   Evidence e={0};bool p=false;bool ok=reading_exp2_polar_actuality(&k,c[j].b,NULL,c[j].q,&e,&p);
   bool good=ok&&(c[j].a?p&&e.n==1&&chat_equal(e.e[0].value,c[j].a):!e.n&&!p);
   if(!good)fprintf(stderr,"%zu %s => %s expected %s\n",j,c[j].q,e.n?e.e[0].value:"unresolved",c[j].a?c[j].a:"unresolved");
   pass+=good;evidence_free(&e);
 }
 kb_close(&k);printf("exp2-polar-actuality %zu/%zu\n",pass,sizeof c/sizeof*c);return pass==sizeof c/sizeof*c?0:1;
}
