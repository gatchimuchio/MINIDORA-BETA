/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <stdio.h>
typedef struct {const char *source,*q,*value;bool polar;} Case;
static const Case base[]={
 {"During the afternoon, Tarin took the report to the editor.","What did Tarin take to the editor?","the report",false},
 {"Under the porch, Aria hid an old chest.","What did Aria hide?","an old chest",false},
 {"Last week, Nera sent a red parcel to the office.","What did Nera send to the office?","a red parcel",false},
 {"The clerk placed a silver key inside the box.","Who placed a silver key inside the box?","The clerk",false},
 {"Under the porch, Aria hid an old chest.","Where did Aria hide an old chest?","the porch",false},
 {"During the afternoon, Tarin took the report to the editor.","When did Tarin take the report to the editor?","the afternoon",false},
 {"The clerk sent an urgent memo to the director.","Who did the clerk send an urgent memo to?","the director",false},
 {"The clerk brought an urgent memo home.","What did the clerk bring home?","an urgent memo",false},
 {"Tarin did not take the report to the editor.","Did Tarin take the report to the editor?","No",true},
 {"Tarin wrote the report and sent a blue envelope to the editor.","What did Tarin send to the editor?","a blue envelope",false},
 {"Tarin wrote the report and sent a blue envelope to the editor.","Who wrote the report?","Tarin",false},
 {"Tarin wrote the report and sent a blue envelope to the editor.","Did Tarin send a blue envelope to the editor?","Yes",true},
 {"In the afternoon the custodian took the ledger to the office.","What did the custodian take to the office?","the ledger",false},
 {"Tarin wrote a report. It described several unusual plants. During the afternoon, he took the report to the editor.","What did Tarin take to the editor?","the report",false},
 {"Tarin wrote a report. He sent the report to the office.","What did Tarin send to the office?","the report",false},
 {"Tarin wrote a report. He sent the report to the office.","Did Tarin send the report to the office?","Yes",true},
 {"Tarin wrote a report for Arlo. He sent a letter to the office.","What did Tarin send to the office?",NULL,false},
 {"Tarin wrote a report. The director arrived. He sent a letter to the office.","What did Tarin send to the office?",NULL,false},
 {"Tarin wrote a report.\n\nHe sent a letter to the office.","What did Tarin send to the office?",NULL,false},
 {"Tarin wrote a report. It described the editor. He sent the letter to the office.","What did Tarin send to the office?",NULL,false},
 {"Tarin wrote a report. It described the trees. It also contained notes. He sent a letter to the office.","What did Tarin send to the office?",NULL,false},
 {"In the morning Tarin said that Nera took the report to the office.","What did Nera take to the office?",NULL,false},
 {"In the morning, Tarin said that Nera took the report to the office.","What did Nera take to the office?",NULL,false},
 {"Tarin thought that the editor took the report.","What did the editor take?",NULL,false},
 {"Nora hoped Tarin wrote the report and sent a blue envelope to the editor.","What did Tarin send to the editor?",NULL,false},
 {"If Tarin took the report to the editor, the director waited.","What did Tarin take to the editor?",NULL,false},
 {"The editor took the report to the office. The editor took the envelope to the office.","What did the editor take to the office?",NULL,false},
 {"Tarin took an envelope to deliver the report.","What did Tarin take to deliver the report?",NULL,false},
 {"Tarin took a report to the editor.","Did Tarin take a report to the agency?",NULL,true},
 {"During the afternoon, Tarin did not take the report to the editor.","Did Tarin take the report to the editor?",NULL,true},
 {"Tarin took the report to the office. Tarin did not take the report to the office.","Did Tarin take the report to the office?",NULL,true},
 {"\"Tarin took the report to the office,\" Nera said.","Did Tarin take the report to the office?",NULL,true},
};
typedef struct {const char*n,*obj,*description,*v,*prep,*lemma,*pronoun;} Variant;
static const Variant subject[]={
 {"Tarin","report","It described several unusual plants","took","to the editor","take","he"},
 {"Marin","painting","It depicted a forest","carried","into the gallery","carry","she"},
 {"Kira","parcel","It contained a copper key","sent","to the archive","send","she"},
 {"Nori","notebook","It contained several diagrams","brought","to the laboratory","bring","she"},
 {"Aren","letter","It contained a short notice","delivered","to the office","deliver","he"},
 {"Elin","folder","It contained several sheets","placed","inside the cabinet","place","she"},
 {"Rina","sculpture","It depicted a tree","moved","into the hall","move","she"},
 {"Daren","envelope","It contained a receipt","carried","to the store","carry","he"},
 {"Lina","map","It showed several roads","took","to the museum","take","she"},
 {"Miro","box","It contained a lamp","sent","to the depot","send","he"},
 {"Nera","brochure","It listed the exhibits","brought","to the lobby","bring","she"},
 {"Lorin","document","It contained several signatures","delivered","to the courthouse","deliver","he"},
};
static size_t pass,total;
static void check(bool v,const Case*c,const char*what,const char*got){
 total++;if(v)pass++;else fprintf(stderr,"%s: %s | %s: '%s' expected '%s'\n",what,c->source,c->q,got?got:"(none)",c->value?c->value:"(none)");
}
static void direct(const Knowledge*k,const Case*c){
 HmGraph g={.body=c->source};Evidence e={0};bool polar=false;
 bool ok=hm_source_coordinate_project(k,&g,c->q,&e,&polar);
 const char *expect=c->value&&c->polar?chat_equal(c->value,"Yes")?"一致":"反証":c->value;
 check(ok&&(expect?e.n==1&&polar==c->polar&&hm_same(e.e[0].value,expect):!e.n),c,"coordinate",e.n?e.e[0].value:NULL);
 check(ok&&(expect?e.n==1&&hm_source_valid(c->source,e.e[0].document):!e.n),c,"source proof",e.n?e.e[0].document:NULL);
 evidence_free(&e);
}
static void ordinary(MdChat*c,const Case*x){
 ChatBuf b={0};MdChatReply r={0};
 bool ok=cb_fmt(&b,"Passage: %s\nQuestion: %s",x->source,x->q)&&md_chat_turn(c,b.s,&r);
 check(ok&&r.resolved&&r.text&&hm_same(r.text,x->value),x,"public entry",r.text);
 check(ok&&r.decision_actions&&!r.web_searches,x,"decision execution",r.text);
 md_chat_reply_free(&r);free(b.s);
}
int main(void){
 Knowledge k={0};MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
 MdChat*c=md_chat_open(&cfg);if(!c||!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 1;
 for(size_t j=0;j<sizeof base/sizeof*base;j++)direct(&k,base+j);
 for(size_t j=0;j<sizeof subject/sizeof*subject;j++){
   const Variant*v=subject+j;char body[1024],q[256],answer[100];
   snprintf(body,sizeof body,"The weather was mild. %s prepared a %s. %s. During the afternoon, %s %s the %s %s. The building remained quiet.",v->n,v->obj,v->description,v->pronoun,v->v,v->obj,v->prep);
   for(int i=0;i<3;i++){
     if(i==0){snprintf(q,sizeof q,"What did %s %s %s?",v->n,v->lemma,v->prep);snprintf(answer,sizeof answer,"the %s",v->obj);}
     if(i==1){snprintf(q,sizeof q,"Did %s %s the %s %s?",v->n,v->lemma,v->obj,v->prep);snprintf(answer,sizeof answer,"Yes");}
     if(i==2){snprintf(q,sizeof q,"When did %s %s the %s %s?",v->n,v->lemma,v->obj,v->prep);snprintf(answer,sizeof answer,"the afternoon");}
     Case x={body,q,answer,i==1};direct(&k,&x);ordinary(c,&x);
   }
 }
 md_chat_close(c);kb_close(&k);printf("C23 source-coordinate, scoped antecedent and ordinary chat: %zu/%zu\n",pass,total);return pass==total?0:1;
}
