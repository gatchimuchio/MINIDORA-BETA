/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
bool reading_exp3_polar_measure(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*a;} Case;
#define Y "一致"
#define N "反証"
int main(void){Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
const Case c[]={
{"The tower is 20 meters tall.","Is the tower more than 10 meters tall?",Y},
{"The tower is 20 meters tall.","Is the tower less than 10 meters tall?",N},
{"The tower is 20 meters tall.","Is the tower at least 20 meters tall?",Y},
{"The tower is 20 meters tall.","Is the tower over 20 meters tall?",N},
{"The tower is 20 meters tall.","Is the tower at most 20 meters tall?",Y},
{"The tower is 20 meters tall.","Isn't the tower over 20 meters tall?",Y},
{"The tower is at least 20 meters tall.","Is the tower 20 meters tall?",NULL},
{"The tower is more than 20 meters tall.","Is the tower 20 meters tall?",N},
{"The tower is between 10 and 20 meters tall.","Is the tower at least 10 meters tall?",Y},
{"The tower is between 10 and 20 meters tall.","Is the tower at most 20 meters tall?",Y},
{"The tower is between 10 and 20 meters tall.","Is the tower more than 15 meters tall?",NULL},
{"The tower is at least 20 meters tall. The tower is at most 20 meters tall.","Is the tower exactly 20 meters tall?",Y},
{"The tower is at least 20 meters tall. The tower is under 20 meters tall.","Is the tower 20 meters tall?",NULL},
{"The tower is 20 meters tall.","Is the tower at least 1000 cm tall?",Y},
{"The tower is 2.5 meters tall.","Is the tower over 250 cm tall?",N},
{"The tower is 2.5 meters tall.","Is the tower 250 cm tall?",Y},
{"The tower is 36 metres high.","Is the tower 36 feet high?",NULL},
{"The tower is 36 metres high.","Is the tower more than 36 feet high?",Y},
{"The tower is 20 meters tall.","Is the tower more than 10 meters wide?",NULL},
{"The tower is 20 meters tall.","Was the tower more than 10 meters tall?",NULL},
{"The tower is about 20 meters tall.","Is the tower more than 10 meters tall?",NULL},
{"The tower is 20 meters tall.","Is the bridge more than 10 meters tall?",NULL},
{"Mara weighs 50 kg.","Does Mara weigh more than 40 kg?",Y},
{"Mara weighed 50 kg.","Did Mara weigh less than 40 kg?",N},
{"Mara weighs 50 kg.","Does Mara weigh at least 50000 grams?",Y},
{"The film lasted 2 hours.","Did the film last more than 90 minutes?",Y},
{"The temperature of the room is 20 degrees celsius.","Is the temperature of the room above 50 degrees fahrenheit?",NULL},
{"The temperature of the room is 20 degrees celsius.","Is the temperature of the room more than 50 degrees fahrenheit?",Y},
{"The tower's height is 20 meters.","Is the tower more than 10 meters tall?",Y},
{"The price of the book is 10 dollars.","Is the price of the book at least 10 dollars?",Y},
{"The population of the town is 10 people.","Is the population of the town more than 8 people?",Y},
{"The tower is not more than 20 meters tall.","Is the tower over 20 meters tall?",N},
{"The tower is no more than 20 meters tall.","Is the tower under 10 meters tall?",NULL},
{"The tower is 20 meters tall.","Is the tower not more than 10 meters tall?",N}
};size_t pass=0;for(size_t j=0;j<sizeof c/sizeof*c;j++){Evidence e={0};bool p=false;bool ok=reading_exp3_polar_measure(&k,c[j].b,NULL,c[j].q,&e,&p);bool good=ok&&(c[j].a?p&&e.n==1&&chat_equal(e.e[0].value,c[j].a):!e.n&&!p);if(!good)fprintf(stderr,"%zu %s => %s expected %s\n",j,c[j].q,e.n?e.e[0].value:"unresolved",c[j].a?c[j].a:"unresolved");pass+=good;evidence_free(&e);}kb_close(&k);printf("exp3-polar-measure %zu/%zu\n",pass,sizeof c/sizeof*c);return pass==sizeof c/sizeof*c?0:1;}
