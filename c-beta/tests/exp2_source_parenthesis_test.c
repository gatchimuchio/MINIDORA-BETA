/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
bool reading_exp2_source_parenthesis(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
int main(void){
 Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
 const char*c[][3]={
 {"Mira (a nurse) worked at the clinic.","Where did Mira work?","clinic"},
 {"Mira [1] worked at the clinic.","Where did Mira work?","clinic"},
 {"The bridge (1890) was built by Lila.","Who built the bridge?","Lila"},
 {"The bridge [2] was built by Lila.","By whom was the bridge built?","Lila"},
 {"Mira (an architect) bought a radio.","What did Mira buy?","a radio"},
 {"Mira (not Jonas) repaired the pump.","Did Mira repair the pump?",NULL},
 {"Mira (if approved) purchased a radio.","What did Mira purchase?",NULL},
 {"The station [2, 3] is in Rome.","Where is the station?","Rome"},
 {"Mira (a nurse) worked at the clinic. Mira worked at the station.","Where did Mira work?",NULL},
 {"Mira (a nurse) worked at the clinic.","Did Mira work at the clinic?","一致"},
 {"Mira worked at the clinic [1].","Where did Mira work?","clinic"},
 {"The bridge was built by Lila [2].","Who built the bridge?","Lila"},
 {"Mira (the director) worked at the clinic.","Who was the director?",NULL},
 {"Mira (not a nurse) worked at the clinic.","Where did Mira work?",NULL},
 {"Mira (reportedly a nurse) worked at the clinic.","Where did Mira work?",NULL},
 {"Mira [1900] worked at the clinic.","Where did Mira work?",NULL},
 {"Mira worked at the clinic.","Where did Mira work?",NULL},
 {"Mira (a nurse) worked at the clinic.","Where did she work?",NULL},
 {"Mira (a nurse) worked at the clinic.","Where did Jonas work?",NULL},
 {"Mira (a nurse) worked at the clinic.","When did Mira work?",NULL},
 };
 size_t pass=0;for(size_t j=0;j<sizeof c/sizeof*c;j++){
  Evidence e={0};bool p=false;bool ok=reading_exp2_source_parenthesis(&k,c[j][0],NULL,c[j][1],&e,&p);
  bool good=ok&&(c[j][2]?e.n==1&&chat_equal(e.e[0].value,c[j][2])&&p==chat_equal(c[j][2],"一致")&&strstr(c[j][0],e.e[0].document):!e.n);
  if(!good)printf("FAIL %zu %s => [%s]\n",j+1,c[j][1],e.n?e.e[0].value:"");
  pass+=good;evidence_free(&e);
 }
 printf("source annotation projection %zu/%zu\n",pass,sizeof c/sizeof*c);kb_close(&k);return pass==sizeof c/sizeof*c?0:1;
}
