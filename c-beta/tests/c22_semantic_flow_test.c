/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <stdio.h>
/* Independently authored semantic capability and ordinary-entry specimens. */
typedef struct {const char*body,*question,*answer;bool polar,compound,entry;} Case;
static const Case cases[]={
 {"The courier delivered the box to Nori.","Did Nori receive the box from the courier?","Yes",true,false,true},
 {"Mira donated the books to the library.","Did the library receive the books?","Yes",true,false,true},
 {"Nora lent the ladder to Mira.","Did Mira borrow the ladder from Nora?","Yes",true,false,true},
 {"Nora borrowed the ladder from Mira.","Did Mira lend the ladder to Nora?","Yes",true,false,true},
 {"The passengers departed from Delhi.","Did the passengers leave Delhi?","Yes",true,false,true},
 {"Mira passed away in April.","Did Mira die?","Yes",true,false,true},
 {"Mira reached the village.","Did Mira arrive at the village?","Yes",true,false,true},
 {"Mira arrived in the village.","Did Mira reach the village?","Yes",true,false,true},
 {"Mira entered the room.","Did Mira go into the room?","Yes",true,false,true},
 {"Mira exited the room.","Did Mira go out of the room?","Yes",true,false,true},
 {"Mira accepted the invitation.","Did Mira agree to the invitation?","Yes",true,false,true},
 {"The team won the match.","Did the team lose the match?","No",true,false,true},
 {"The team lost the match.","Did the team win the match?","No",true,false,true},
 {"The machine failed the inspection.","Did the machine pass the inspection?","No",true,false,true},
 {"Mira passed away in April.","When did Mira die?","April",false,false,true},
 {"The festival took place in June.","When did the festival occur?","June",false,false,true},
 {"The festival occurred in June.","When did the festival take place?","June",false,false,true},
 {"The concert took place in the hall.","Did the concert occur in the hall?","Yes",true,false,true},
 {"Nora took part in the workshop.","Did Nora participate in the workshop?","Yes",true,false,true},
 {"Nora took part in the workshop.","Who participated in the workshop?","Nora",false,false,true},
 {"Nora took part in the workshop.","Did Nora attend the workshop?","Yes",true,false,true},
 {"Mira made use of a ladder.","What did Mira use?","a ladder",false,false,false},
 {"The meeting came to an end at noon.","When did the meeting end?","noon",false,false,true},
 {"Mira did not pass away in April.","Did Mira die in April?","No",true,false,true},
 {"Mira thought Nora passed away.","Did Nora die?",NULL,true,false,true},
 {"Mira might pass away in April.","Did Mira die?",NULL,true,false,true},
 {"Mira reached the conclusion.","Did Mira arrive at the conclusion?",NULL,true,false,false},
 {"Mira reached the village.","Did Mira arrive at the town?",NULL,true,false,true},
 {"Mira reached the village.","Did Nora arrive at the village?",NULL,true,false,true},
 {"Mira arrived in the village on Monday.","Did Mira reach the village on Tuesday?",NULL,true,false,true},
 {"Mira did not reach the village.","Did Mira arrive at the village?",NULL,true,false,false},
 {"Mira was reaching the village.","Did Mira arrive at the village?",NULL,true,false,true},
 {"Mira reached the village.","Where did Mira arrive?","the village",false,false,false},
 {"Mira donated the books to the library.","What did the library receive?","the books",false,false,true},
 {"Mira donated the books to the library.","Who donated the books?","Mira",false,false,true},
 {"Mira donated the books to the library.","Did the school receive the books?",NULL,true,false,true},
 {"Mira donated the books to the library.","Did the library send the books?",NULL,true,false,true},
 {"Mira sent the books to Nora.","Did Nora receive the books?",NULL,true,false,false},
 {"Mira borrowed the ladder from Nora.","Did Mira lend the ladder to Nora?",NULL,true,false,true},
 {"Mira loaned a ladder to Nora.","Did Nora borrow the ladder?",NULL,true,false,false},
 {"The team won the match.","Did the team not lose the match?","Yes",true,false,true},
 {"The team did not win the match.","Did the team lose the match?",NULL,true,false,true},
 {"The team won a match.","Did the team lose the match?",NULL,true,false,true},
 {"The team won the match on Monday.","Did the team lose the match on Tuesday?",NULL,true,false,true},
 {"The machine passed the inspection.","Did the machine fail the inspection?","No",true,false,true},
 {"The machine did not pass the inspection.","Did the machine fail the inspection?",NULL,true,false,true},
 {"The team lost the keys.","Did the team win the keys?",NULL,true,false,true},
 {"Mira accepted the invitation.","Did Mira agree to the invitation?","Yes",true,false,true},
 {"Mira accepted the cash.","Did Mira agree to the cash?",NULL,true,false,true},
 {"Mira took a place in the line.","Did Mira occur in the line?",NULL,true,false,true},
 {"Mira took place in the line.","Did Mira occur in the line?",NULL,true,false,true},
 {"The festival took place in June.","Did the festival take place in June?","Yes",true,false,true},
 {"Mira opened the gate. Nora locked the door.","Did Mira open the gate and did Nora lock the door?","Yes",true,true,true},
 {"Mira opened the gate. Nora did not lock the door.","Did Mira open the gate and did Nora lock the door?","No",true,true,true},
 {"Mira opened the gate. Nora arrived.","Did Mira open the gate and did Nora lock the door?",NULL,true,true,true},
 {"Mira did not open the gate. Nora arrived.","Did Mira open the gate and did Nora lock the door?","No",true,true,true},
 {"The gate was open. The room was empty.","Was the gate open and was the room empty?","Yes",true,true,true},
 {"The gate was open. The room was empty.","Was the gate open and the room empty?","Yes",true,true,true},
 {"The tea was hot. The soup was cold.","Was the tea hot and was the soup cold?","Yes",true,true,true},
 {"Mira opened the gate. Nora locked the door. Sami closed the window.","Did Mira open the gate and did Nora lock the door and did Sami close the window?","Yes",true,true,true},
 {"Mira opened the gate. Nora did not lock the door. Sami closed the window.","Did Mira open the gate and did Nora lock the door and did Sami close the window?","No",true,true,true},
 {"Mira opened the gate. Nora did not lock the door.","Did Mira open the gate and did Nora not lock the door?","Yes",true,true,true},
 {"Mira opened the gate. Nora locked the door.","Did Mira open the gate and Nora lock the door?","Yes",true,true,true},
 {"Mira opened the gate. Nora locked the door.","Did either Mira open the gate or did Nora lock the door?","Yes",true,true,true},
 {"Mira did not open the gate. Nora did not lock the door.","Did either Mira open the gate or did Nora lock the door?","No",true,true,true},
 {"Mira did not open the gate. Nora arrived.","Did either Mira open the gate or did Nora lock the door?",NULL,true,true,true},
 {"Mira arrived. Nora locked the door.","Did either Mira open the gate or did Nora lock the door?","Yes",true,true,true},
 {"Mira opened the gate. Nora locked the door.","Did Mira open the gate or did Nora lock the door?",NULL,true,true,true},
 {"Mira reached the village. Nora donated the books to the library.","Did Mira arrive at the village and did the library receive the books?","Yes",true,true,true},
 {"The match ended at noon. The soup was cold.","Did the match end at noon and was the soup cold?","Yes",true,true,true},
 {"Mira opened the gate. Mira did not open the gate. Nora locked the door.","Did Mira open the gate and did Nora lock the door?",NULL,true,true,true},
 {"Mira opened the gate. Nora never locked the window.","Did Mira open the gate and did Nora lock the door?",NULL,true,true,true},
 {"Mira opened the gate. Nora had locked the door.","Did Mira open the gate and did Nora lock the door?",NULL,true,true,true},
 {"If Mira opened the gate, Nora locked the door.","Did Mira open the gate and did Nora lock the door?",NULL,true,true,true},
 {"Mira opened the gate. Nora said she locked the door.","Did Mira open the gate and did Nora lock the door?",NULL,true,true,true},
 {"Mira opened the gate. Nora locked the door yesterday.","Did Mira open the gate and did Nora lock the door today?",NULL,true,true,true},
 {"Mira opened the gate. Nora locked the door yesterday.","Did Mira open the gate and did Nora lock the door yesterday?","Yes",true,true,true},
};
static bool direct(const Knowledge*k,const Case*c,bool*proof){
 DocGraph*d=NULL;HmGraph g={.body=c->body};Evidence e={0};bool p=false;
 bool ok=doc_graph_build(k,c->body,&d)&&hm_observe_docgraph(d,&g)&&hm_observe_constructions(k,c->body,&g)&&hm_expand_nominals(k,&g)&&hm_expand_relations(k,&g);
 if(ok)ok=c->compound?hm_polar_compound_project(k,&g,c->question,&e,&p):hm_semantic_flow_project(k,&g,c->question,&e,&p);
 const char*expect=c->answer&&c->polar?chat_equal(c->answer,"Yes")?"一致":"反証":c->answer;
 bool value=ok&&(expect?e.n==1&&p==c->polar&&hm_same(e.e[0].value,expect):e.n==0);
 *proof=ok&&(expect?e.n==1&&hm_source_valid(c->body,e.e[0].document):e.n==0);
 if(!value||!*proof)fprintf(stderr,"DIRECT %s | %s => %s [%zu/%d] expected %s\n",c->body,c->question,e.n?e.e[0].value:"<unresolved>",e.n,p,expect?expect:"<unresolved>");
 evidence_free(&e);hm_graph_free(&g);doc_graph_free(d);return value;
}
static bool entry(MdChat*c,const Case*x){
 ChatBuf b={0};MdChatReply r={0};bool ok=cb_fmt(&b,"Passage: %s\nQuestion: %s",x->body,x->question)&&md_chat_turn(c,b.s,&r);
 bool pass=ok&&r.decision_actions&&!r.web_searches&&(x->answer?r.resolved&&hm_same(r.text,x->answer):!r.resolved);
 if(!pass)fprintf(stderr,"ENTRY %s | %s => %s expected %s\n",x->body,x->question,r.text?r.text:"<none>",x->answer?x->answer:"<unresolved>");
 md_chat_reply_free(&r);free(b.s);return pass;
}
int main(void){
 Knowledge k={0};MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
 MdChat*c=md_chat_open(&cfg);if(!c||!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 1;
 size_t pass=0,total=0;for(size_t j=0;j<sizeof cases/sizeof*cases;j++){bool proof=false;pass+=direct(&k,cases+j,&proof);pass+=proof;total+=2;if(cases[j].entry){pass+=entry(c,cases+j);total++;}}
 md_chat_close(c);kb_close(&k);printf("C22 semantic flow, complete polar relation, source and ordinary entry %zu/%zu\n",pass,total);return pass==total?0:1;
}
