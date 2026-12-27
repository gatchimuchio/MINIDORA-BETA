/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
bool reading_exp3_polar_space(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
#define Y "一致"
#define N "反証"
typedef struct{const char*b,*q,*a;}Case;
int main(void){Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;const Case c[]={
{"Mara is north of Nora.","Is Nora south of Mara?",Y},
{"Mara is north of Nora.","Is Nora north of Mara?",N},
{"Mara is north of Nora. Nora is north of Luca.","Is Mara north of Luca?",Y},
{"Mara is north of Nora. Nora is north of Luca.","Is Luca north of Mara?",N},
{"Mara is north of Nora. Nora is north of Luca.","Is Luca east of Mara?",NULL},
{"The station is east of the bridge. The bridge is east of the park.","Is the park west of the station?",Y},
{"The station is northeast of the bridge.","Is the station north of the bridge?",Y},
{"The station is northeast of the bridge.","Is the station east of the bridge?",Y},
{"The station is northeast of the bridge.","Is the bridge southwest of the station?",Y},
{"The station is northeast of the bridge.","Is the bridge northwest of the station?",N},
{"The station is north of the bridge. The station is east of the bridge.","Is the station northeast of the bridge?",Y},
{"The station is north of the bridge.","Is the station northeast of the bridge?",NULL},
{"The station is west of the bridge.","Is the station northeast of the bridge?",N},
{"The station is not northeast of the bridge.","Is the station northeast of the bridge?",N},
{"The station is not northeast of the bridge.","Is the station north of the bridge?",NULL},
{"The station is not north of the bridge.","Is the bridge south of the station?",N},
{"The station is not north of the bridge.","Is the station south of the bridge?",NULL},
{"The tower is above the roof. The roof is above the street.","Is the street below the tower?",Y},
{"The car is behind the truck. The truck is behind the bus.","Is the bus in front of the car?",Y},
{"The red box is to the left of the blue box. The blue box is to the left of the green box.","Is the green box to the right of the red box?",Y},
{"The dam is upstream of the bridge. The bridge is upstream of the village.","Is the village downstream of the dam?",Y},
{"The library is beside the station.","Is the station next to the library?",Y},
{"The library is next to the station. The station is next to the bridge.","Is the bridge next to the library?",NULL},
{"The library is near the station.","Is the station near the library?",Y},
{"The library is near the station. The station is near the bridge.","Is the library near the bridge?",NULL},
{"The library is not near the station.","Is the station near the library?",N},
{"Mara is north of Nora. Nora is north of Mara.","Is Mara north of Nora?",NULL},
{"Mara is northeast of Nora. Mara is not northeast of Nora.","Is Mara northeast of Nora?",NULL},
{"Mara was north of Nora.","Is Mara north of Nora?",NULL},
{"Mara lies north of Nora.","Does Mara lie north of Nora?",Y},
{"Mara is north of Nora.","Isn't Nora south of Mara?",N},
{"Mara may be north of Nora.","Is Mara north of Nora?",NULL},
{"If Mara is north of Nora, Luca is west of Rio.","Is Mara north of Nora?",NULL},
{"The station is located east of the bridge.","Is the bridge west of the station?",Y},
{"A is north of B. B is north of C.","Is A north of C?",Y}
};size_t pass=0;for(size_t j=0;j<sizeof c/sizeof*c;j++){Evidence e={0};bool p=false;bool ok=reading_exp3_polar_space(&k,c[j].b,NULL,c[j].q,&e,&p);bool good=ok&&(c[j].a?p&&e.n==1&&chat_equal(e.e[0].value,c[j].a):!e.n&&!p);if(!good)fprintf(stderr,"%zu %s => %s expected %s\n",j,c[j].q,e.n?e.e[0].value:"unresolved",c[j].a?c[j].a:"unresolved");pass+=good;evidence_free(&e);}kb_close(&k);printf("exp3-polar-space %zu/%zu\n",pass,sizeof c/sizeof*c);return pass==sizeof c/sizeof*c?0:1;}
