/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <stdio.h>

typedef struct{const char*body,*q,*answer,*proof;bool polar;} Case;
#define W(b,q,a,p) {b,q,a,p,false}
#define P(b,q,a,p) {b,q,a,p,true}
#define N(b,q) {b,q,NULL,NULL,false}
static const Case cases[]={
 W("\"Bring the boots,\" Nora said softly.","Who said \"Bring the boots\"?","Nora","said softly"),
 W("Nora smiled and announced, \"Dinner is ready.\"","What did Nora announce?","Dinner is ready.","Nora smiled"),
 W("\"Wait at the station,\" explained Nora.","Who explained \"Wait at the station\"?","Nora","explained Nora"),
 W("Nora softly murmured, \"It is getting late.\"","What did Nora murmur?","It is getting late.","softly murmured"),
 W("Nora replied, \"I am afraid.\"","What did Nora reply?","I am afraid.","Nora replied"),
 W("Nora announced that the bus had departed.","What did Nora announce?","the bus had departed","announced that"),
 W("\"I will go,\" Nora told Theo, before grabbing her hat.","Who did Nora tell?","Theo","Nora told Theo"),
 W("Theo asked, \"Where is the key?\" Nora answered, \"On the shelf.\"","Who answered Theo?","Nora","Theo asked"),
 W("Theo asked, \"Where is the key?\" Nora answered, \"On the shelf.\"","What did Nora say in response to Theo?","On the shelf.","Theo asked"),
 W("\"The laptop is broken,\" Nora admitted.","Who admitted \"The laptop is broken\"?","Nora","Nora admitted"),
 W("Nora exclaimed, 'Look at the moon!'","Who exclaimed 'Look at the moon!'?","Nora","Nora exclaimed"),
 W("Nora said, “Theo said 'No'.”","According to Nora, who said 'No'?","Theo","Nora said"),
 P("Nora said, “Theo said 'No'.”","According to Nora, did Theo say 'No'?","一致","Nora said"),
 W("\"I need,\" Nora said, \"your help.\"","What did Nora say?","I need your help.","Nora said, \"your help."),
 W("\"I need,\" Nora said, \"your help.\"","Who said \"I need your help\"?","Nora","Nora said, \"your help."),
 W("Nora smiled and then said, \"Dinner is ready.\"","What did Nora do before saying \"Dinner is ready\"?","smiled","Nora smiled"),
 W("\"Dinner is ready,\" Nora said and then picked up a bowl.","What did Nora do after saying \"Dinner is ready\"?","picked up a bowl","said and then"),
 W("Nora said, \"Good morning.\" Theo said, \"Good night.\"","Who said first?","Nora","Theo said"),
 W("Nora said, \"Good morning.\" Theo said, \"Good night.\"","Who said last?","Theo","Nora said"),
 W("Nora asked Theo where the key was.","What did Nora ask Theo?","where the key was","asked Theo"),
 W("Nora told Theo to turn off the lights.","What did Nora tell Theo?","to turn off the lights","told Theo"),
 W("Mina reassured Theo that the path was safe.","What did Mina reassure Theo?","the path was safe","reassured Theo"),
 W("Mina complained to Noah, \"The room is cold.\"","Who did Mina complain to?","Noah","complained to"),
 W("\"The sky was pink,\" Ava whispered to Leon.","Who did Ava whisper to?","Leon","whispered to"),
 W("Lina asked Toma, \"Have you eaten?\" Toma answered softly, \"Not yet.\"","Who did Toma answer?","Lina","Lina asked"),
 W("Lina asked Toma, \"Have you eaten?\" Toma answered softly, \"Not yet.\"","What did Toma reply to Lina?","Not yet.","Lina asked"),
 W("Kira: Are you ready?\nMiro: Yes, I am.","Who answered Kira?","Miro","Kira: Are you ready?"),
 W("Kira: Are you ready?\nMiro: Yes, I am.","What did Miro reply to Kira?","Yes, I am.","Kira: Are you ready?"),
 P("Nora whispered to Theo, \"The door is open.\"","Did Nora whisper \"The door is open\"?","一致","Nora whispered"),
 P("Nora told Theo, \"The door is open.\"","Did Nora tell Theo \"The door is open\"?","一致","Nora told Theo"),
 P("Nora never said, \"The gate is locked.\"","Did Nora say \"The gate is locked\"?","反証","never said"),
 P("Nora did not tell Theo that the gate was shut.","Did Nora tell Theo that the gate was shut?","反証","did not tell"),
 P("Nora spoke to Theo. \"We won,\" Theo added quietly.","Did Theo add \"We won\"?","一致","added quietly"),
 P("Herbert explained, 'The wheel was loose.'","Did Herbert explain 'The wheel was loose'?","一致","Herbert explained"),
 P("\"No chance,\" Jonas murmured gently to Petar.","Did Jonas murmur \"No chance\" to Petar?","一致","murmured gently"),
 P("Bruno added, \"I forgot the map.\"","Did Bruno add \"I forgot the map\"?","一致","Bruno added"),
 P("\"No,\" Ren answered to Yuki.","Did Ren answer Yuki \"No\"?","一致","answered to Yuki"),
 P("Neri had the key. \"The latch is jammed,\" Neri explained softly.","Did Neri explain \"The latch is jammed\"?","一致","explained softly"),
 P("Lina asked Toma, \"Have you eaten?\" Toma answered softly, \"Not yet.\"","Did Toma respond to Lina?","一致","Lina asked"),
 P("Lina asked Toma, \"Have you eaten?\" Toma answered softly, \"Not yet.\"","Did Toma answer Lina \"Not yet\"?","一致","Lina asked"),
 P("Mira told Hal, \"I'll wait.\"","Did Mira tell Hal \"I'll wait\"?","一致","Mira told Hal"),
 P("Mira said, ‘I won.’","Did Mira say ‘I won’?","一致","Mira said"),
 P("Mira said, “I won.”","Did Mira say “I won”?","一致","Mira said"),
 P("Ruth did not whisper, \"Open up.\"","Did Ruth whisper \"Open up\"?","反証","did not whisper"),
 P("Ruth does not whisper, \"Open up.\"","Does Ruth whisper \"Open up\"?","反証","does not whisper"),
 P("Talia warned Mia that the trail was icy.","Did Talia warn Mia that the trail was icy?","一致","warned Mia"),
 P("\"Look,\" Ada whispered, \"at the sky.\"","Did Ada whisper \"Look at the sky\"?","一致","Ada whispered"),
 P("Kira: Are you ready?\nMiro: Yes, I am.","Did Miro answer Kira?","一致","Kira: Are you ready?"),
 N("Nora said, “Theo said 'No'.”","Who said 'No'?"),
 N("Nora said, “Theo said 'No'.”","According to Mira, who said 'No'?"),
 N("Nora might tell Theo, \"Hi.\"","Did Nora tell Theo \"Hi\"?"),
 N("Nora allegedly said, \"Hi.\"","Did Nora say \"Hi\"?"),
 N("Nora said, \"Mira: Where is the book? Theo: Here.\"","Who said \"Here\"?"),
 N("Nora said, \"Mira announced that the gate was open. Theo answered that he agreed.\"","What did Theo answer?"),
 N("Nora said, \"The gate is locked.\"","Was the gate locked?"),
 N("Nora claimed Theo said, \"The gate is locked.\"","Who said \"The gate is locked\"?"),
 N("If Nora said, \"Stop!\", Theo would listen.","Who said \"Stop!\"?"),
 N("Nora said, \"Stop!\"","Did Theo say \"Stop!\"?"),
 N("Nora said, \"Stop!\"","Did Nora tell Theo \"Stop!\"?"),
 N("Nora said, \"Stop!\"","Who did Nora say to?"),
 N("Nora said, \"Stop!\"","Who said first?"),
 N("Nora said, \"Stop!\"","Who said last?"),
 N("Nora said, \"Stop!\" Theo said, \"Stop!\"","Who said \"Stop!\"?"),
 N("Nora said, \"The gate is locked.\"","Who said \"gate is locked\"?"),
 N("Nora said, \"The gate is locked.\"","Does Nora say \"The gate is locked\"?"),
 N("Nora blinked and said, \"Stop!\"","What did Nora do before saying \"Stop!\"?"),
 N("\"Stop!,\" Nora said and waved.","What did Nora do after saying \"Stop!\"?"),
 N("Lina asked Toma, \"Have you eaten?\" Toma looked away. Mira answered, \"Not yet.\"","Who answered Lina?"),
 N("Lina asked Toma, \"Have you eaten?\" Mira answered, \"Not yet.\"","Who answered Lina?"),
 N("Lina said, \"The gate is closed.\" Toma said, \"I know.\"","Who answered Lina?"),
 N("Nora did not say, \"Stop!\"","Who said \"Stop!\"?"),
 N("Nora said, \"Stop!\" Nora never said, \"Stop!\"","Did Nora say \"Stop!\"?"),
 N("Title: The Lantern\nSummary: At night","Who said \"At night\"?"),
 N("Name: Mila\nOccupation: pilot","Did Name say \"Mila\"?"),
 N("Nora said, \"Kira: Are you ready?\nMiro: Yes, I am.\"","Who answered Kira?"),
 N("Nora said, “Theo said 'No'.”","According to Nora, did Theo say 'Yes'?"),
};

static const Case ordinary[]={
 W("Nora whispered to Theo, \"The door is open.\"","Did Nora whisper \"The door is open\"?","Yes","Nora whispered"),
 W("Nora told Theo, \"The door is open.\"","Did Nora tell Theo \"The door is open\"?","Yes","Nora told"),
 W("Theo asked, \"Where is the key?\" Nora answered, \"On the shelf.\"","Who answered Theo?","Nora","Theo asked"),
 W("Theo asked, \"Where is the key?\" Nora answered, \"On the shelf.\"","What did Nora say in response to Theo?","On the shelf.","Theo asked"),
 W("\"Dinner is ready,\" Nora said and then picked up a bowl.","What did Nora do after saying \"Dinner is ready\"?","picked up a bowl","said and then"),
 W("Nora spoke to Theo. \"We won,\" Theo added quietly.","Did Theo add \"We won\"?","Yes","added quietly"),
 W("Nora said, \"Good morning.\" Theo said, \"Good night.\"","Who said first?","Nora","Theo said"),
 W("Nora said, \"Good morning.\" Theo said, \"Good night.\"","Who said last?","Theo","Nora said"),
 W("\"No chance,\" Jonas murmured gently to Petar.","Did Jonas murmur \"No chance\" to Petar?","Yes","murmured gently"),
 W("Bruno added, \"I forgot the map.\"","Did Bruno add \"I forgot the map\"?","Yes","Bruno added"),
 W("\"No,\" Ren answered to Yuki.","Did Ren answer Yuki \"No\"?","Yes","answered to Yuki"),
 W("Neri had the key. \"The latch is jammed,\" Neri explained softly.","Did Neri explain \"The latch is jammed\"?","Yes","explained softly"),
 W("Lina asked Toma, \"Have you eaten?\" Toma answered softly, \"Not yet.\"","Who answered Lina?","Toma","Lina asked"),
 W("Lina asked Toma, \"Have you eaten?\" Toma answered softly, \"Not yet.\"","What did Toma reply to Lina?","Not yet.","Lina asked"),
 W("Lina asked Toma, \"Have you eaten?\" Toma answered softly, \"Not yet.\"","Did Toma respond to Lina?","Yes","Lina asked"),
 W("Lina asked Toma, \"Have you eaten?\" Toma answered softly, \"Not yet.\"","Who did Toma answer?","Lina","Lina asked"),
 W("Lina asked Toma, \"Have you eaten?\" Toma answered softly, \"Not yet.\"","Did Toma answer Lina \"Not yet\"?","Yes","Lina asked"),
 W("Mira told Hal, \"I'll wait.\"","Did Mira tell Hal \"I'll wait\"?","Yes","Mira told"),
 W("Ruth did not whisper, \"Open up.\"","Did Ruth whisper \"Open up\"?","No","did not whisper"),
 W("Ruth does not whisper, \"Open up.\"","Does Ruth whisper \"Open up\"?","No","does not whisper"),
 W("\"Look,\" Ada whispered, \"at the sky.\"","Did Ada whisper \"Look at the sky\"?","Yes","Ada whispered"),
 N("Nora might tell Theo, \"Hi.\"","Did Nora tell Theo \"Hi\"?"),
 N("Nora allegedly said, \"Hi.\"","Did Nora say \"Hi\"?"),
 N("Nora said, \"Mira: Where is the book? Theo: Here.\"","Who said \"Here\"?"),
};

static size_t direct(const Knowledge*k,const Case*c){
 HmGraph g={.body=c->body};Evidence e={0};bool p=false;
 bool ok=hm_narrative_quote_project(k,&g,c->q,&e,&p);
 bool value=ok&&p==c->polar&&(c->answer?e.n==1&&chat_equal(c->answer,e.e[0].value):e.n==0);
 bool proof=ok&&(c->answer?e.n==1&&e.e[0].document&&hm_source_valid(c->body,e.e[0].document)&&
     strstr(e.e[0].document,c->proof)&&chat_equal(e.e[0].version,"hds-narrative-quote-v3"):e.n==0);
 if(!value||!proof)fprintf(stderr,"quote direct: %s | %s -> %s expected %s p=%d proof=%d\n",c->body,c->q,
    e.n?e.e[0].value:"<none>",c->answer?c->answer:"<none>",p,proof);
 evidence_free(&e);return value+proof;
}
static size_t ordinary_check(MdChat*c,const Case*f){
 ChatBuf b={0};MdChatReply r={0};
 bool ok=cb_fmt(&b,"Passage: %s\nQuestion: %s",f->body,f->q)&&md_chat_turn(c,b.s,&r);
 bool value=ok&&r.decision_actions&&!r.web_searches&&(f->answer?r.resolved&&chat_equal(f->answer,r.text):!r.resolved);
 bool proof=false;
 if(f->answer)for(size_t j=0;j<c->reading_index.accepted.n;j++){
   const ResultItem*v=c->reading_index.accepted.items+j;
   if(v->kind==RESULT_SOURCE_ANSWER&&v->document&&hm_source_valid(f->body,v->document)&&strstr(v->document,f->proof))proof=true;
 }else proof=ok&&!r.resolved;
 if(!value||!proof)fprintf(stderr,"quote public: %s | %s -> %s expected %s proof=%d\n",f->body,f->q,r.text?r.text:"",f->answer?f->answer:"<none>",proof);
 md_chat_reply_free(&r);free(b.s);return value+proof;
}
int main(void){
 Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
 size_t pass=0,n=0;
 for(size_t i=0;i<sizeof cases/sizeof*cases;i++){pass+=direct(&k,cases+i);n+=2;}
 /* Mutate matrix participants and time independently; exact quoted content
    remains constant, so success cannot be explained by a content match. */
 const char*past[]={"declared","muttered","exclaimed","whispered","repeated","announced"};
 const char*base[]={"declare","mutter","exclaim","whisper","repeat","announce"};
 for(size_t i=0;i<sizeof past/sizeof*past;i++){
   char b[256],q[256];snprintf(b,sizeof b,"Tess %s softly, \"Fetch my coat.\"",past[i]);
   snprintf(q,sizeof q,"Did Tess %s \"Fetch my coat\"?",base[i]);Case yes=P(b,q,"一致",past[i]);pass+=direct(&k,&yes);n+=2;
   snprintf(q,sizeof q,"Did Ruth %s \"Fetch my coat\"?",base[i]);Case wrong=N(b,q);pass+=direct(&k,&wrong);n+=2;
   snprintf(q,sizeof q,"Does Tess %s \"Fetch my coat\"?",base[i]);Case wrongtime=N(b,q);pass+=direct(&k,&wrongtime);n+=2;
   snprintf(q,sizeof q,"Did Tess %s \"Fetch the coat\"?",base[i]);Case wrongquote=N(b,q);pass+=direct(&k,&wrongquote);n+=2;
 }
 kb_close(&k);
 MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
 MdChat*c=md_chat_open(&cfg);if(!c)return 2;
 for(size_t i=0;i<sizeof ordinary/sizeof*ordinary;i++){pass+=ordinary_check(c,ordinary+i);n+=2;}
 md_chat_close(c);printf("C23 narrative quotation/response/scope/entry %zu/%zu\n",pass,n);return pass==n?0:1;
}
