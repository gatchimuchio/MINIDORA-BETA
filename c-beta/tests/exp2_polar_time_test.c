/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
bool reading_exp2_polar_time(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*a;} Case;
#define Y "一致"
#define N "反証"
int main(void){
 Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
 const Case c[]={
 {"Mara left before Nora arrived.","Did Mara leave before Nora arrived?",Y},
 {"Mara left before Nora arrived.","Did Mara leave after Nora arrived?",N},
 {"Mara left after Nora arrived.","Did Nora arrive before Mara left?",Y},
 {"Before Nora arrived, Mara left.","Did Mara leave before Nora arrived?",Y},
 {"After Nora arrived, Mara left.","Did Mara leave after Nora arrived?",Y},
 {"Mara left before Nora arrived. Nora arrived before Luca returned.","Did Mara leave before Luca returned?",Y},
 {"Mara left before Nora arrived. Nora arrived before Luca returned.","Did Luca return before Mara left?",N},
 {"Mara left before Nora arrived. Nora arrived before Luca returned.","Didn't Mara leave before Luca returned?",N},
 {"Mara left before Nora arrived. Nora arrived before Luca returned.","Didn't Mara leave after Luca returned?",Y},
 {"Mara opened the gate before Nora closed the door. Nora closed the door before Luca returned.","Did Mara open the gate before Luca returned?",Y},
 {"Mara opened the gate before Nora closed the door. Nora closed the window before Luca returned.","Did Mara open the gate before Luca returned?",NULL},
 {"Mara left. Nora arrived.","Did Mara leave before Nora arrived?",NULL},
 {"Mara left, then Nora arrived.","Did Mara leave before Nora arrived?",Y},
 {"Mara left before Nora arrived. Nora arrived before Mara left.","Did Mara leave before Nora arrived?",NULL},
 {"Mara left before Nora arrived. Nora arrived before Luca returned. Luca returned before Mara left.","Did Mara leave before Luca returned?",NULL},
 {"Mara left when Nora arrived.","Did Mara leave before Nora arrived?",NULL},
 {"Mara left at the same time as Nora arrived.","Did Mara leave before Nora arrived?",N},
 {"Mara left at the same time as Nora arrived.","Did Mara leave at the same time as Nora arrived?",Y},
 {"Mara left at the same time as Nora arrived. Nora arrived before Luca returned.","Did Mara leave before Luca returned?",Y},
 {"Mara left at the same time as Nora arrived. Nora arrived at the same time as Luca returned.","Did Mara leave at the same time as Luca returned?",Y},
 {"Mara left before Nora arrived.","Did Mara leave at the same time as Nora arrived?",N},
 {"Mara left before Nora arrived. Mara left at the same time as Nora arrived.","Did Mara leave before Nora arrived?",NULL},
 {"The launch was before the meeting. The meeting was before the ceremony.","Was the launch before the ceremony?",Y},
 {"The launch occurred before the meeting. The meeting occurred after the ceremony.","Was the launch before the ceremony?",NULL},
 {"The launch happened after the meeting. The ceremony happened before the meeting.","Did the launch happen after the ceremony?",Y},
 {"The launch happened before the meeting.","Was the meeting before the launch?",N},
 {"The arrival was at the same time as the departure.","Was the departure before the arrival?",N},
 {"Mara left before Nora arrived.","Did Nora leave before Luca returned?",NULL},
 {"Mara left before Nora arrived.","Did Mara leave before Luca arrived?",NULL},
 {"Mara left before Nora arrived.","Did Mara leave before she arrived?",NULL},
 {"Mara might leave before Nora arrived.","Did Mara leave before Nora arrived?",NULL},
 {"Mara did not leave before Nora arrived.","Did Mara leave before Nora arrived?",NULL},
 {"If Mara left before Nora arrived, Luca returned.","Did Mara leave before Nora arrived?",NULL},
 {"Mara told Nora that Luca left before Rio arrived.","Did Luca leave before Rio arrived?",NULL},
 {"The red box was before the blue box.","Was the red box before the blue box?",NULL},
 {"Mara had left before Nora arrived.","Did Mara leave before Nora arrived?",Y},
 {"Mara left before Nora arrived.","Did Mara leave before Nora arrived and Luca returned?",NULL},
 };
 size_t pass=0;
 for(size_t j=0;j<sizeof c/sizeof*c;j++){
   Evidence e={0};bool p=false;bool ok=reading_exp2_polar_time(&k,c[j].b,NULL,c[j].q,&e,&p);
   bool good=ok&&(c[j].a?p&&e.n==1&&chat_equal(e.e[0].value,c[j].a):!e.n&&!p);
   if(!good)fprintf(stderr,"%zu %s / %s => %s expected %s\n",j,c[j].b,c[j].q,e.n?e.e[0].value:"unresolved",c[j].a?c[j].a:"unresolved");
   pass+=good;evidence_free(&e);
 }
 kb_close(&k);printf("exp2-polar-time %zu/%zu\n",pass,sizeof c/sizeof*c);return pass==sizeof c/sizeof*c?0:1;
}
