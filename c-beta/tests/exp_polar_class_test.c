/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
bool reading_exp_polar_class(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*a;} Case;
#define Y "一致"
#define N "反証"
int main(void){
 Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
 const Case c[]={
 {"Mara is a teacher.","Is Mara a person?",Y},
 {"Mara is a mother.","Is Mara a parent?",Y},
 {"Mara is not a parent.","Is Mara a mother?",N},
 {"Mara is not a mother.","Is Mara a parent?",NULL},
 {"Mara is a mother.","Is Mara a father?",NULL},
 {"Mara was a teacher.","Is Mara a person?",NULL},
 {"Mara became a teacher.","Was Mara a teacher?",Y},
 {"Mara remained a teacher.","Was Mara a person?",Y},
 {"Mara did not become a teacher.","Was Mara a teacher?",NULL},
 {"Mara pretended to be a teacher.","Was Mara a teacher?",NULL},
 {"The animal was a dog.","Was the animal a cat?",NULL},
 {"The object is a toy dog.","Is the object a dog?",NULL},
 {"The object is a picture of a dog.","Is the object a dog?",NULL},
 {"The animal is a small dog.","Is the animal a dog?",Y},
 {"The gate remained open.","Was the gate open?",Y},
 {"The gate remained open.","Was the gate closed?",N},
 {"The lamp was on.","Was the lamp off?",N},
 {"The bird became alive.","Was the bird alive?",Y},
 {"The shop is closed.","Is the shop open?",N},
 {"The box is not empty.","Is the box full?",NULL},
 {"The station is located in Oslo.","Is the station in Oslo?",Y},
 {"The station is in Oslo.","Is the station located in Oslo?",Y},
 {"The station is inside the city.","Is the station in the city?",Y},
 {"The station is in Oslo.","Is the station in Paris?",NULL},
 {"The station was situated in Oslo.","Was the station in Oslo?",Y},
 {"The city is not located in Oslo.","Is the city in Oslo?",N},
 {"The dog is called Maple.","Is the dog named Maple?",Y},
 {"The dog is called Maple.","Is the dog known as Maple?",Y},
 {"The dog's name is Maple.","Is the dog named Maple?",Y},
 {"The name of the dog is Maple.","Is the dog named Maple?",Y},
 {"The dog is named Maple.","Is the dog's name Maple?",Y},
 {"The dog is named Maple.","Is the dog named Lotus?",NULL},
 {"The car's color is blue.","Is the car blue?",Y},
 {"The color of the car is blue.","Is the car's colour blue?",Y},
 {"The car is blue.","Is the car's color blue?",Y},
 {"The car is blue.","Is the car red?",NULL},
 {"The box's shape is square.","Is the box square?",Y},
 {"The horse's size is large.","Is the horse large?",Y},
 {"Mara's occupation is doctor.","Is Mara a doctor?",Y},
 {"Mara is a doctor.","Is Mara's occupation doctor?",Y},
 {"Mara is the mother of Nora.","Is Nora the child of Mara?",Y},
 {"Mara is Nora's mother.","Is Mara Nora's parent?",Y},
 {"Nora is Mara's daughter.","Is Mara Nora's parent?",Y},
 {"Nora is Mara's daughter.","Is Mara Nora's mother?",NULL},
 {"Mara is Nora's sister.","Is Nora Mara's sibling?",Y},
 {"Mara is Nora's friend.","Is Nora Mara's friend?",Y},
 {"Mara is Nora's husband.","Is Nora Mara's spouse?",Y},
 {"Mara is Nora's husband.","Is Nora Mara's wife?",NULL},
 {"Mara is Nora's employer.","Is Nora Mara's employee?",Y},
 {"Mara is the owner of the shop.","Does Mara own the shop?",Y},
 {"Mara owns the shop.","Is Mara the owner of the shop?",Y},
 {"Mara does not own the shop.","Is Mara the owner of the shop?",N},
 {"Mara is not Nora's parent.","Is Mara Nora's mother?",N},
 {"Mara was Nora's mother.","Is Mara Nora's parent?",NULL},
 {"Mara is Nora's mother. Mara is not Nora's parent.","Is Mara Nora's parent?",NULL},
 {"Mara may become a teacher.","Is Mara a teacher?",NULL},
 {"If Mara is Nora's mother, Nora is young.","Is Mara Nora's mother?",NULL},
 };
 size_t pass=0;
 for(size_t j=0;j<sizeof c/sizeof*c;j++){
   Evidence e={0};bool p=false;bool ok=reading_exp_polar_class(&k,c[j].b,NULL,c[j].q,&e,&p);
   bool good=ok&&(c[j].a?p&&e.n==1&&chat_equal(e.e[0].value,c[j].a):!e.n&&!p);
   if(!good)fprintf(stderr,"%zu %s => %s expected %s\n",j,c[j].q,e.n?e.e[0].value:"unresolved",c[j].a?c[j].a:"unresolved");
   pass+=good;evidence_free(&e);
 }
 kb_close(&k);printf("exp-polar-class %zu/%zu\n",pass,sizeof c/sizeof*c);return pass==sizeof c/sizeof*c?0:1;
}
