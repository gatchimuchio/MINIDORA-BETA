/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
bool reading_exp3_polar_frequency(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
#define Y "一致"
#define N "反証"
typedef struct{const char*b,*q,*a;}Case;
int main(void){Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;const Case c[]={
{"Mara always visits the museum.","Does Mara ever visit the museum?",Y},
{"Mara never visits the museum.","Does Mara ever visit the museum?",N},
{"Mara always visits the museum.","Does Mara always visit the museum?",Y},
{"Mara never visits the museum.","Does Mara always visit the museum?",N},
{"Mara sometimes visits the museum.","Does Mara ever visit the museum?",Y},
{"Mara sometimes visits the museum.","Does Mara always visit the museum?",NULL},
{"Mara only sometimes visits the museum.","Does Mara always visit the museum?",N},
{"Mara rarely visits the museum.","Does Mara ever visit the museum?",Y},
{"Mara rarely visits the museum.","Does Mara always visit the museum?",N},
{"Mara usually visits the museum.","Does Mara often visit the museum?",Y},
{"Mara often visits the museum.","Does Mara usually visit the museum?",NULL},
{"Mara never visits the museum.","Does Mara often visit the museum?",N},
{"Mara does not always visit the museum.","Does Mara always visit the museum?",N},
{"Mara does not always visit the museum.","Does Mara ever visit the museum?",NULL},
{"Mara never visits the museum.","Doesn't Mara ever visit the museum?",Y},
{"Mara visited the museum twice a week.","Did Mara visit the museum twice a week?",Y},
{"Mara visited the museum twice a week.","Did Mara visit the museum at least once a week?",Y},
{"Mara visited the museum twice a week.","Did Mara visit the museum more than twice a week?",N},
{"Mara visited the museum twice a week.","Did Mara visit the museum at most twice a week?",Y},
{"Mara visited the museum twice a week.","Did Mara visit the museum once a week?",N},
{"Mara visited the museum twice a week.","Did Mara visit the museum every day?",NULL},
{"Mara visited the museum at least twice a week.","Did Mara visit the museum exactly twice a week?",NULL},
{"Mara visited the museum every week.","Did Mara visit the museum at least once a week?",Y},
{"Mara visited the museum weekly.","Did Mara ever visit the museum?",Y},
{"Mara is always late.","Is Mara ever late?",Y},
{"Mara is never late.","Is Mara always late?",N},
{"Mara was often late.","Is Mara often late?",NULL},
{"Mara always visits the museum.","Does Nora ever visit the museum?",NULL},
{"Mara always visits the museum.","Does Mara ever visit the library?",NULL},
{"Mara always visits the museum. Mara never visits the museum.","Does Mara ever visit the museum?",NULL},
{"Mara visited the museum.","Did Mara always visit the museum?",NULL},
{"Mara always visits the museum.","Does Mara visit the museum?",NULL}
};size_t pass=0;for(size_t j=0;j<sizeof c/sizeof*c;j++){Evidence e={0};bool p=false;bool ok=reading_exp3_polar_frequency(&k,c[j].b,NULL,c[j].q,&e,&p);bool good=ok&&(c[j].a?p&&e.n==1&&chat_equal(e.e[0].value,c[j].a):!e.n&&!p);if(!good)fprintf(stderr,"%zu %s => %s expected %s\n",j,c[j].q,e.n?e.e[0].value:"unresolved",c[j].a?c[j].a:"unresolved");pass+=good;evidence_free(&e);}kb_close(&k);printf("exp3-polar-frequency %zu/%zu\n",pass,sizeof c/sizeof*c);return pass==sizeof c/sizeof*c?0:1;}
