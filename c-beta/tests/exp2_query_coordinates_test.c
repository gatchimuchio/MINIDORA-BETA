/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
bool reading_exp2_query_coordinates(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
int main(void){
 Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
 const char*c[][3]={
 {"The bridge was built by Lila.","By whom was the bridge built?","Lila"},
 {"Mira gave the key to Jonas.","To whom did Mira give the key?","Jonas"},
 {"Mira traveled from Paris.","From what city did Mira travel?","Paris"},
 {"Mira spoke about the engine.","About what did Mira speak?","the engine"},
 {"Mira spoke to Jonas.","To whom did Mira speak?","Jonas"},
 {"Mira traveled with Jonas.","With whom did Mira travel?","Jonas"},
 {"The package was delivered by Thomas.","By whom was the package delivered?","Thomas"},
 {"Mira worked in the clinic.","In what place did Mira work?","clinic"},
 {"Mira bought a gift for Jonas.","For whom did Mira buy a gift?","Jonas"},
 {"The report was written by Mira.","With whom was the report written?",NULL},
 {"Mira gave the key to Jonas.","From whom did Mira receive the key?",NULL},
 {"Mira gave the key to Jonas.","To whom did she give the key?",NULL},
 {"Mira spoke to Jonas.","To whom did Mira speak yesterday?",NULL},
 {"Mira spoke to Jonas.","To whom did Mira not speak?",NULL},
 {"Mira spoke to Jonas and Ada.","To whom did Mira speak, Jonas or Ada?",NULL},
 {"Mira was working in the clinic.","In what year was Mira working?",NULL},
 {"Mira spoke to Jonas.","Who did Mira speak to?",NULL},
 {"The report was written by Mira.","By whom was the bridge written?",NULL},
 {"Mira spoke to Jonas.","By whom was Jonas examined?",NULL},
 {"The package was delivered by Thomas.","By whom was the package delivered or collected?",NULL},
 };
 size_t pass=0;for(size_t j=0;j<sizeof c/sizeof*c;j++){
  Evidence e={0};bool p=false;bool ok=reading_exp2_query_coordinates(&k,c[j][0],NULL,c[j][1],&e,&p);
  bool good=ok&&!p&&(c[j][2]?e.n==1&&chat_equal(e.e[0].value,c[j][2])&&strstr(c[j][0],e.e[0].document):!e.n);
  if(!good)printf("FAIL %zu %s => [%s]\n",j+1,c[j][1],e.n?e.e[0].value:"");
  pass+=good;evidence_free(&e);
 }
 printf("fronted question coordinates %zu/%zu\n",pass,sizeof c/sizeof*c);kb_close(&k);return pass==sizeof c/sizeof*c?0:1;
}
