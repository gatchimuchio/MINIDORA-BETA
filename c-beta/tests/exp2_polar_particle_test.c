/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
bool reading_exp2_polar_particle(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*a;} Case;
#define Y "一致"
#define N "反証"
int main(void){
 Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
 const Case c[]={
 {"Mara picked the key up.","Did Mara pick up the key?",Y},
 {"Mara picked up the key.","Did Mara pick the key up?",Y},
 {"Mara did not pick the key up.","Did Mara pick up the key?",N},
 {"Mara didn't pick up the key.","Didn't Mara pick the key up?",Y},
 {"Mara picked up the key.","Didn't Mara pick the key up?",N},
 {"Mara picked up the key.","Did Mara pick out the key?",NULL},
 {"Mara picked up the key.","Did Nora pick the key up?",NULL},
 {"Mara picked up the key.","Did Mara pick up the book?",NULL},
 {"Mara picks the key up.","Does Mara pick up the key?",Y},
 {"Mara picked the key up.","Does Mara pick up the key?",NULL},
 {"Mara has picked the key up.","Has Mara picked up the key?",Y},
 {"Mara had picked the key up.","Has Mara picked up the key?",NULL},
 {"Mara has not picked the key up.","Has Mara picked up the key?",N},
 {"Mara was picking the key up.","Was Mara picking up the key?",Y},
 {"Mara is picking the key up.","Is Mara picking up the key?",Y},
 {"Mara is picking the key up.","Does Mara pick up the key?",NULL},
 {"Mara can pick the key up.","Can Mara pick up the key?",Y},
 {"Mara cannot pick the key up.","Can Mara pick up the key?",N},
 {"Mara can pick the key up.","Did Mara pick up the key?",NULL},
 {"Mara will turn the lamp on.","Will Mara turn on the lamp?",Y},
 {"Mara turned the lamp on.","Did Mara turn off the lamp?",NULL},
 {"Mara turned on the lamp.","Was the lamp turned on by Mara?",Y},
 {"Mara turned on the lamp.","Was the lamp turned on?",Y},
 {"Mara did not turn on the lamp.","Was the lamp turned on?",NULL},
 {"The lamp was turned on by Mara.","Did Mara turn the lamp on?",Y},
 {"The lamp was not turned on by Mara.","Did Mara turn the lamp on?",N},
 {"The lamp was turned on.","Did Mara turn the lamp on?",NULL},
 {"The lamp has been turned on by Mara.","Has Mara turned the lamp on?",Y},
 {"Mara is turning the lamp on.","Is the lamp being turned on by Mara?",Y},
 {"The lamp can be turned on by Mara.","Can Mara turn the lamp on?",Y},
 {"Mara threw the paper away.","Did Mara throw away the paper?",Y},
 {"Mara wrote the name down.","Did Mara write down the name?",Y},
 {"Mara took off the coat.","Did Mara take the coat off?",Y},
 {"Mara put the coat on.","Did Mara put on the coat?",Y},
 {"Nora handed the assignment in.","Did Nora hand in the assignment?",Y},
 {"Mara gave the book back.","Did Mara give back the book?",Y},
 {"Mara carried out the plan.","Did Mara carry the plan out?",Y},
 {"The plane took off.","Did the plane take off?",Y},
 {"The plane did not take off.","Did the plane take off?",N},
 {"Mara woke up.","Did Mara wake up?",Y},
 {"Mara woke the child up.","Did Mara wake up?",NULL},
 {"Mara went away.","Did Mara go away?",Y},
 {"Mara came back.","Did Mara come back?",Y},
 {"Mara sat down.","Did Mara sit down?",Y},
 {"Mara picked up the key. Mara did not pick the key up.","Did Mara pick up the key?",NULL},
 {"If Mara picked the key up, Nora left.","Did Mara pick up the key?",NULL},
 {"Mara might pick the key up.","Did Mara pick up the key?",NULL},
 {"Mara wanted to pick the key up.","Did Mara pick up the key?",NULL},
 {"Mara looked the word up.","Did Mara look up the word?",NULL},
 {"Mara turned the lamp on.","Did Mara turn up the lamp?",NULL},
 };
 size_t pass=0;
 for(size_t j=0;j<sizeof c/sizeof*c;j++){
   Evidence e={0};bool p=false;bool ok=reading_exp2_polar_particle(&k,c[j].b,NULL,c[j].q,&e,&p);
   bool good=ok&&(c[j].a?p&&e.n==1&&chat_equal(e.e[0].value,c[j].a)&&strstr(c[j].b,e.e[0].document)!=NULL:!e.n&&!p);
   if(!good)fprintf(stderr,"%zu %s / %s => %s expected %s\n",j,c[j].b,c[j].q,e.n?e.e[0].value:"unresolved",c[j].a?c[j].a:"unresolved");
   pass+=good;evidence_free(&e);
 }
 kb_close(&k);printf("exp2-polar-particle %zu/%zu\n",pass,sizeof c/sizeof*c);return pass==sizeof c/sizeof*c?0:1;
}
