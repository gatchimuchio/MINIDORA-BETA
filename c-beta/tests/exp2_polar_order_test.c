/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
bool reading_exp2_polar_order(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*a;} Case;
#define Y "一致"
#define N "反証"
int main(void){
 Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
 const Case c[]={
 {"Mara is as tall as Nora.","Is Nora as tall as Mara?",Y},
 {"Mara is as tall as Nora.","Is Mara taller than Nora?",N},
 {"Mara is as tall as Nora.","Is Nora shorter than Mara?",N},
 {"Mara and Nora are equally tall.","Is Mara as tall as Nora?",Y},
 {"Mara and Nora are the same height.","Is Mara taller than Nora?",N},
 {"Mara is the same height as Nora.","Are Mara and Nora equally tall?",Y},
 {"Mara is the same height as Nora.","Are Mara and Nora the same height?",Y},
 {"Mara is not as tall as Nora.","Is Nora taller than Mara?",Y},
 {"Mara is not as tall as Nora.","Is Mara as tall as Nora?",N},
 {"Mara is not taller than Nora.","Is Nora at least as tall as Mara?",Y},
 {"Mara is no taller than Nora.","Is Nora at least as tall as Mara?",Y},
 {"Mara is no taller than Nora.","Is Nora taller than Mara?",NULL},
 {"Mara is at least as tall as Nora.","Is Mara taller than Nora?",NULL},
 {"Mara is at least as tall as Nora.","Is Nora taller than Mara?",N},
 {"Mara is at least as tall as Nora. Nora is at least as tall as Mara.","Is Mara as tall as Nora?",Y},
 {"Mara is taller than Nora.","Is Mara at least as tall as Nora?",Y},
 {"Mara is taller than Nora.","Is Nora at least as tall as Mara?",N},
 {"Mara is as tall as Nora. Nora is taller than Leo.","Is Mara taller than Leo?",Y},
 {"Mara is at least as tall as Nora. Nora is taller than Leo.","Is Mara taller than Leo?",Y},
 {"Mara is at least as tall as Nora. Nora is at least as tall as Leo.","Is Mara taller than Leo?",NULL},
 {"Mara is at least as tall as Nora. Nora is at least as tall as Leo.","Is Mara at least as tall as Leo?",Y},
 {"Mara is taller than Nora. Nora is taller than Mara.","Is Mara taller than Nora?",NULL},
 {"Mara is taller than Nora. Nora is as tall as Mara.","Is Mara taller than Nora?",NULL},
 {"Mara was as tall as Nora.","Is Mara as tall as Nora?",NULL},
 {"Mara was as tall as Nora.","Was Nora taller than Mara?",N},
 {"Mara is as old as Nora.","Is Nora younger than Mara?",N},
 {"Mara and Nora are the same age.","Is Nora as old as Mara?",Y},
 {"Mara is younger than Nora.","Is Nora older than Mara?",Y},
 {"Mara is not as young as Nora.","Is Mara older than Nora?",Y},
 {"The car is more expensive than the bicycle.","Is the bicycle cheaper than the car?",Y},
 {"The car is no more expensive than the bicycle.","Is the bicycle at least as expensive as the car?",Y},
 {"The car is less expensive than the bicycle.","Is the car cheaper than the bicycle?",Y},
 {"The car is as heavy as the bicycle.","Is the car as tall as the bicycle?",NULL},
 {"The load is as heavy as the bag.","Isn't the load as heavy as the bag?",N},
 {"The load is heavier than the bag.","Isn't the load lighter than the bag?",Y},
 {"X is equal to Y. Y is greater than Z.","Is X greater than Z?",Y},
 {"X is equal to Y.","Are X and Y equal?",Y},
 {"A is equal to B.","Is A greater than B?",N},
 {"Mara may be taller than Nora.","Is Mara taller than Nora?",NULL},
 {"If Mara is taller than Nora, Leo leaves.","Is Mara taller than Nora?",NULL},
 {"Mara is taller than Nora or Leo.","Is Mara taller than Nora?",NULL},
 {"The table is as long as the bench.","Is the bench longer than the table?",N},
 };
 size_t pass=0;
 for(size_t j=0;j<sizeof c/sizeof*c;j++){
   Evidence e={0};bool polar=false;bool ok=reading_exp2_polar_order(&k,c[j].b,NULL,c[j].q,&e,&polar);
   bool good=ok&&(c[j].a?polar&&e.n==1&&chat_equal(e.e[0].value,c[j].a):!e.n&&!polar);
   if(!good)fprintf(stderr,"%zu %s => %s expected %s\n",j,c[j].q,e.n?e.e[0].value:"unresolved",c[j].a?c[j].a:"unresolved");
   pass+=good;evidence_free(&e);
 }
 kb_close(&k);printf("exp2-polar-order %zu/%zu\n",pass,sizeof c/sizeof*c);return pass==sizeof c/sizeof*c?0:1;
}
