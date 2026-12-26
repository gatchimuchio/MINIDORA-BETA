/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
bool reading_exp2_polar_counterfactual(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*a;} Case;
#define Y "一致"
#define N "反証"
int main(void){
 Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
 const Case c[]={
 {"If Mara missed the train, Mara would take a bus.","Would Mara take a bus if Mara missed the train?",Y},
 {"If Mara missed the train, she would take a bus.","Would Mara take a bus if Mara missed the train?",Y},
 {"If Mara missed the train, Mara would take a bus.","Would she take a bus if Mara missed the train?",Y},
 {"Mara would take a bus if Mara missed the train.","If Mara missed the train, would Mara take a bus?",Y},
 {"If Mara missed the train, then Mara would take a bus.","Would Mara take a bus if Mara missed the train?",Y},
 {"If Mara missed the train, Mara would not take a bus.","Would Mara take a bus if Mara missed the train?",N},
 {"If Mara missed the train, Mara would not take a bus.","Wouldn't Mara take a bus if Mara missed the train?",Y},
 {"If Mara missed the train, Mara would take a bus.","Wouldn't Mara take a bus if Mara missed the train?",N},
 {"If Mara missed the train, Mara would take a bus.","Did Mara take a bus?",NULL},
 {"If Mara missed the train, Mara would take a bus.","Would Mara take a bus if Nora missed the train?",NULL},
 {"If Mara missed the train, Mara would take a bus.","Would Nora take a bus if Mara missed the train?",NULL},
 {"If Mara missed the train, Mara would take a bus.","Would Mara take a tram if Mara missed the train?",NULL},
 {"If Mara missed the train, Mara would take a bus.","Will Mara take a bus if Mara missed the train?",NULL},
 {"If Mara misses the train, Mara will take a bus.","Will Mara take a bus if Mara misses the train?",Y},
 {"Mara will take a bus unless Mara catches the train.","Will Mara take a bus if Mara does not catch the train?",Y},
 {"Mara will take a bus unless Mara catches the train.","Will Mara take a bus if Mara catches the train?",NULL},
 {"Mara will take a bus if Mara does not catch the train.","Will Mara take a bus unless Mara catches the train?",Y},
 {"Mara will leave only if the gate opens.","Will Mara leave if the gate opens?",NULL},
 {"Mara will leave only if the gate opens.","Will Mara leave only if the gate opens?",Y},
 {"Mara will leave if and only if the gate opens.","Will Mara leave if the gate opens?",Y},
 {"Mara will leave if and only if the gate opens.","Will Mara leave only if the gate opens?",Y},
 {"Mara will leave if the gate opens.","Will Mara leave only if the gate opens?",NULL},
 {"Mara would have visited the park if the rain had stopped.","Would Mara have visited the park if the rain had stopped?",Y},
 {"Mara would not have visited the park if the rain had stopped.","Would Mara have visited the park if the rain had stopped?",N},
 {"If the road is blocked, the driver will turn back.","Will the driver turn back if the road is blocked?",Y},
 {"If the road is blocked, the driver might turn back.","Will the driver turn back if the road is blocked?",NULL},
 {"If the road is blocked, the driver might turn back.","Might the driver turn back if the road is blocked?",Y},
 {"The driver will turn back even if the road is clear.","Will the driver turn back if the road is clear?",Y},
 {"If the road is blocked, the driver turns back.","Does the driver turn back if the road is blocked?",Y},
 {"Mara may leave if the gate opens.","May Mara leave if the gate opens?",Y},
 {"If Mara missed the train, Mara would take a bus. If Mara missed the train, Mara would not take a bus.","Would Mara take a bus if Mara missed the train?",NULL},
 {"Mara said that if Nora missed the train, Nora would take a bus.","Would Nora take a bus if Nora missed the train?",NULL},
 {"Mara probably would take a bus if Mara missed the train.","Would Mara take a bus if Mara missed the train?",NULL},
 {"If Mara met Nora, she would take a bus.","Would Nora take a bus if Mara met Nora?",NULL},
 {"If Mara left, Nora would stay.","Would Mara leave if Nora stayed?",NULL},
 {"If Mara left, Nora would stay.","Would Mara not leave if Nora did not stay?",NULL},
 {"If Mara left, Nora would stay.","Would Nora stay if Mara did not leave?",NULL},
 {"If the switch is open, the motor will stop.","Will the motor stop if the switch is open?",Y},
 {"If the switch is open, the motor will stop.","Will the motor stop if the switch is not open?",NULL},
 };
 size_t pass=0;
 for(size_t j=0;j<sizeof c/sizeof*c;j++){
   Evidence e={0};bool polar=false;bool ok=reading_exp2_polar_counterfactual(&k,c[j].b,NULL,c[j].q,&e,&polar);
   bool good=ok&&(c[j].a?polar&&e.n==1&&chat_equal(e.e[0].value,c[j].a):!e.n&&!polar);
   if(!good)fprintf(stderr,"%zu %s => %s expected %s\n",j,c[j].q,e.n?e.e[0].value:"unresolved",c[j].a?c[j].a:"unresolved");
   pass+=good;evidence_free(&e);
 }
 kb_close(&k);printf("exp2-polar-counterfactual %zu/%zu\n",pass,sizeof c/sizeof*c);return pass==sizeof c/sizeof*c?0:1;
}
