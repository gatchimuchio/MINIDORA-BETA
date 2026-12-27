/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
typedef bool (*Provider)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp5_wh_calendar(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp5_wh_classfield(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{int p;const char*b,*q,*a;} Case;
static const Case cases[]={
 {0,"Mira opened the shop on May 4 2020.","What year did Mira open the shop?","2020"},
 {0,"Mira opened the shop on May 4 2020.","What month did Mira open the shop?","May"},
 {0,"Mira opened the shop on May 4 2020.","What weekday did Mira open the shop?","Monday"},
 {0,"Mira opened the shop on May 4 2020.","What day of the week did Mira open the shop?","Monday"},
 {0,"Mira opened the shop on May 4 2020.","What day of the month did Mira open the shop?","4"},
 {0,"Mira opened the shop on May 4 2020.","What date did Mira open the shop?","May 4 2020"},
 {0,"Mira opened the shop in 2020.","In which year did Mira open the shop?","2020"},
 {0,"Mira opened the shop in January 2020.","Which month did Mira open the shop?","January"},
 {0,"Mira opened the shop on Friday.","On which weekday did Mira open the shop?","Friday"},
 {0,"Mira opened the shop in winter.","What season did Mira open the shop?","winter"},
 {0,"Mira opened the shop in 1901.","What century did Mira open the shop?","20th century"},
 {0,"Mira opened the shop on 2024-02-29.","What weekday did Mira open the shop?","Thursday"},
 {0,"Mira opened the shop on 2023-02-29.","What weekday did Mira open the shop?",NULL},
 {0,"Mira opened the shop in 2020.","What month did Mira open the shop?",NULL},
 {0,"Mira opened the shop in May.","What year did Mira open the shop?",NULL},
 {0,"Mira opened the shop before 2020.","What year did Mira open the shop?",NULL},
 {0,"Mira opened the shop by 2020.","What year did Mira open the shop?",NULL},
 {0,"Mira opened the shop in 2020. Mira opened the shop in 2021.","What year did Mira open the shop?",NULL},
 {0,"Nora opened the shop in 2020.","What year did Mira open the shop?",NULL},
 {0,"Mira did not open the shop in 2020.","What year did Mira open the shop?",NULL},
 {0,"Mira might open the shop in 2020.","What year did Mira open the shop?",NULL},
 {1,"A zorbit is a type of device. Mira bought a zorbit.","What kind of device did Mira buy?","zorbit"},
 {1,"A nerbin is a kind of instrument. Mira bought a nerbin.","What type of instrument did Mira buy?","nerbin"},
 {1,"Mira bought a velin. A velin is a sort of container.","What sort of container did Mira buy?","velin"},
 {1,"Mira saw a frindle. A frindle is a category of animal.","What kind of animal did Mira see?","frindle"},
 {1,"A pilter is a tool. Mira carried a pilter.","What kind of tool did Mira carry?","pilter"},
 {1,"Fenna is a zorbit. A zorbit is a type of device.","What type of device is Fenna?","zorbit"},
 {1,"Nora was a nerbin. A nerbin is a kind of worker.","What kind of worker was Nora?","nerbin"},
 {1,"Mira drove a red vehicle.","What kind of vehicle did Mira drive?","red vehicle"},
 {1,"The path was a gravel path.","What kind of path was the path?","gravel path"},
 {1,"A zorbit is a type of device. A nerbin is a type of device. Mira bought a zorbit. Mira bought a nerbin.","What kind of device did Mira buy?",NULL},
 {1,"Mira bought a zorbit. A zorbit is a type of animal.","What kind of device did Mira buy?",NULL},
 {1,"Mira bought a zorbit.","What kind of device did Mira buy?",NULL},
 {1,"A zorbit might be a type of device. Mira bought a zorbit.","What kind of device did Mira buy?",NULL},
 {1,"A zorbit is not a type of device. Mira bought a zorbit.","What kind of device did Mira buy?",NULL},
 {1,"A zorbit is a type of device. Nora bought a zorbit.","What kind of device did Mira buy?",NULL},
 {1,"A zorbit is a type of device. Mira did not buy a zorbit.","What kind of device did Mira buy?",NULL},
 {1,"Mira drove a vehicle.","What kind of vehicle did Mira drive?",NULL},
 {0,"Mira opened the shop in 2020 if the permit arrived.","What year did Mira open the shop?",NULL}
};
int main(void){static const Provider f[]={reading_exp5_wh_calendar,reading_exp5_wh_classfield};Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));size_t pass=0;
for(size_t j=0;j<sizeof cases/sizeof*cases;j++){const Case*c=cases+j;ReadIndex i={0};Evidence e={0};bool p=false;bool ok=f[c->p](&k,c->b,&i,c->q,&e,&p);bool good=ok&&!p&&(c->a?e.n==1&&chat_equal(c->a,e.e[0].value)&&strstr(c->b,e.e[0].document):!e.n);if(!good)printf("FAIL %zu [%d] %s got [%s] expected [%s]\n",j+1,c->p,c->q,e.n?e.e[0].value:"",c->a?c->a:"");pass+=good;evidence_free(&e);}
printf("Extra calendar and class %zu/%zu\n",pass,sizeof cases/sizeof*cases);kb_close(&k);return pass==sizeof cases/sizeof*cases?0:1;}
