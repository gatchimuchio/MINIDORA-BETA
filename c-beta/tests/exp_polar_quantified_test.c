/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
bool reading_exp_polar_quantified(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*a;} Case;
#define Y "一致"
#define N "反証"
int main(void){
 Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
 const Case c[]={
 {"Mara has three children.","Does Mara have any children?",Y},
 {"Mara has three children.","Does Mara have children?",Y},
 {"Mara has three children.","Does Mara have three children?",Y},
 {"Mara has three children.","Does Mara have two children?",N},
 {"Mara has three children.","Does Mara have four children?",NULL},
 {"Mara has exactly three children.","Does Mara have four children?",N},
 {"Mara has three children.","Does Mara have at least two children?",Y},
 {"Mara has three children.","Does Mara have more than two children?",Y},
 {"Mara has three children.","Does Mara have fewer than two children?",N},
 {"Mara has exactly three children.","Does Mara have at most three children?",Y},
 {"Mara has at most three children.","Does Mara have four children?",N},
 {"Mara has at least three children.","Does Mara have two children?",N},
 {"Mara has no children.","Does Mara have any children?",N},
 {"Mara has no children.","Does Mara have no children?",Y},
 {"Mara does not have children.","Does Mara have any children?",N},
 {"Mara doesn't have any children.","Does Mara have children?",N},
 {"Mara doesn’t have any children.","Doesn't Mara have children?",Y},
 {"Mara has got two cats.","Has Mara got cats?",Y},
 {"Mara had two cats.","Did Mara have any cats?",Y},
 {"Mara had two cats.","Does Mara have cats?",NULL},
 {"Mara owns a car.","Does Mara have a car?",Y},
 {"Mara does not own a car.","Does Mara have a car?",NULL},
 {"Mara has a car.","Does Mara own a car?",NULL},
 {"Mara owns three red cars.","Does Mara have any cars?",Y},
 {"Mara owns three red cars.","Does Mara have exactly three cars?",NULL},
 {"Mara has no dogs.","Does Mara have a black dog?",N},
 {"Mara has no black dogs.","Does Mara have a dog?",NULL},
 {"Mara has three cats.","Does Mina have any cats?",NULL},
 {"There were three apples on the table.","Were there any apples on the table?",Y},
 {"There were three apples on the table.","Were there apples?",Y},
 {"There were three apples on the table.","Were there apples on the shelf?",NULL},
 {"There were no apples on the table.","Were there any apples on the table?",N},
 {"There were no apples on the table.","Were there any apples?",NULL},
 {"There aren't any apples on the table.","Are there any apples on the table?",N},
 {"There were three apples on the table.","Are there some apples on the table?",NULL},
 {"Three apples were on the table.","Were there any apples on the table?",Y},
 {"No apples were on the table.","Were there apples on the table?",N},
 {"A book is on the desk.","Is there a book on the desk?",Y},
 {"A book is on the desk.","Is there a book on the floor?",NULL},
 {"There may be apples on the table.","Are there any apples on the table?",NULL},
 {"If Mara has three cats, Nora will visit.","Does Mara have any cats?",NULL},
 {"Mara has a cat or a dog.","Does Mara have any cats?",NULL},
 {"Mara has a cat. Mara does not have a cat.","Does Mara have a cat?",NULL},
 {"Mara does not have three cats.","Does Mara have any cats?",NULL},
 {"Mara has exactly zero cats.","Does Mara have any cats?",N},
 {"Mara has several cats.","Does Mara have cats?",Y},
 {"Mara has several cats.","Does Mara have three cats?",NULL},
 };
 size_t pass=0;
 for(size_t j=0;j<sizeof c/sizeof*c;j++){Evidence e={0};bool p=false;bool ok=reading_exp_polar_quantified(&k,c[j].b,NULL,c[j].q,&e,&p);bool good=ok&&(c[j].a?p&&e.n==1&&chat_equal(e.e[0].value,c[j].a):!e.n&&!p);
 if(!good)fprintf(stderr,"%zu %s => %s expected %s\n",j,c[j].q,e.n?e.e[0].value:"unresolved",c[j].a?c[j].a:"unresolved");
 pass+=good;evidence_free(&e);}
 kb_close(&k);printf("exp-polar-quantified %zu/%zu\n",pass,sizeof c/sizeof*c);return pass==sizeof c/sizeof*c?0:1;
}
