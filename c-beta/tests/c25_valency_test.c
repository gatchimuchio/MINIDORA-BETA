/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_valency.h"
#include <stdio.h>
typedef struct {const char *body,*q,*answer;} Case;
int main(void){
 Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
 Case v[]={
 {"Rina lent the telescope to Omar.","Who did Rina lend the telescope to?","Omar"},
 {"A technician built the frame from steel.","What did a technician build the frame from?","steel"},
 {"A scientist traveled from Oslo to Bergen.","Where did a scientist travel from?","Oslo"},
 {"A scientist traveled from Oslo to Bergen.","Where did a scientist travel from Oslo to?","Bergen"},
 {"Mira built a workshop in 2017.","When did Mira build a workshop?","2017"},
 {"Mira built a workshop in Helsinki.","When did Mira build a workshop?",NULL},
 {"Mira built a workshop in Helsinki.","Where did Mira build a workshop?","Helsinki"},
 {"Inez carried the crate from Prague to Vienna.","Where did Inez carry the crate from?","Prague"},
 {"Inez carried the crate from Prague to Vienna.","Where did Inez carry the crate from Prague to?","Vienna"},
 {"Ava sent the package to Niko.","Did Ava send the package to Niko?","一致"},
 {"Ava did not send the package to Niko.","Did Ava send the package to Niko?","反証"},
 {"Ava sent the package to Niko. Ava sent the package to Lina.","Who did Ava send the package to?",NULL},
 };
 unsigned good=0;for(size_t i=0;i<sizeof v/sizeof *v;i++){Evidence e={0};HmGraph g={.body=v[i].body};bool p=false;bool ok=hm_valency_project(&k,&g,v[i].q,&e,&p);bool match=ok&&(v[i].answer?(e.n==1&&hm_same(e.e[0].value,v[i].answer)):!e.n);printf("%s %s -> %s\n",match?"OK":"FAIL",v[i].q,e.n?e.e[0].value:"(none)");good+=match;evidence_free(&e);}
 HmGraph g={.body="Inez carried the crate from Prague to Vienna."};Evidence e={0};bool ok=hm_valency_followup(&k,&g,"Where did Inez carry the crate from?","Prague",g.body,"To where?",&e);bool follow=ok&&e.n==1&&hm_same(e.e[0].value,"Vienna");printf("%s followup -> %s\n",follow?"OK":"FAIL",e.n?e.e[0].value:"(none)");evidence_free(&e);
 printf("%u/%zu direct cases; %zu facts, %zu aliases\n",good,sizeof v/sizeof *v,k.count,k.alias_count);kb_close(&k);return good==sizeof v/sizeof *v&&follow?0:1;
}
