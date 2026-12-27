/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <stdio.h>
bool hm_causal_growth_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_causal_legacy_rejected(const Knowledge*,const HmGraph*,const char*,const char*);
typedef struct{const char*body,*question,*answer,*proof;} Case;
static const Case cases[]={
 {"The bridge collapsed. This caused a traffic jam.","What caused the traffic jam?","The bridge collapsed","This caused"},
 {"The bridge collapsed. This caused Nora to miss the train.","Why did Nora miss the train?","The bridge collapsed","This caused"},
 {"The bridge collapsed. That is why Nora missed the train.","Why did Nora miss the train?","The bridge collapsed","That is why"},
 {"The bridge collapsed. As a consequence, Nora missed the train.","Why did Nora miss the train?","The bridge collapsed","As a consequence"},
 {"The bridge collapsed. For that reason, Nora missed the train.","Why did Nora miss the train?","The bridge collapsed","For that reason"},
 {"The bridge collapsed. This event led to a delay.","What caused the delay?","The bridge collapsed","This event led"},
 {"A fallen tree blocked the road. This led to the closure.","What caused the closure?","A fallen tree blocked the road","This led"},
 {"The road was blocked by a tree. A result of this was a delay.","What caused the delay?","The road was blocked by a tree","result of this"},
 {"A power failure occurred. It resulted in a delay.","What caused the delay?","A power failure occurred","It resulted"},
 {"The fuse melted. The pump failed. Both events caused the outage.","What caused the outage?","The fuse melted. The pump failed","Both events"},
 {"The train delay was caused by a broken signal.","What caused the train delay?","a broken signal","caused by"},
 {"The outage resulted from a broken switch.","What caused the outage?","a broken switch","resulted from"},
 {"The outage stemmed from a broken relay.","What caused the outage?","a broken relay","stemmed from"},
 {"The outage arose from a broken relay.","What caused the outage?","a broken relay","arose from"},
 {"The blackout was due to a broken switch.","What caused the blackout?","a broken switch","due to"},
 {"The blackout was attributable to a broken switch.","What caused the blackout?","a broken switch","attributable"},
 {"The blackout was a result of a broken switch.","What caused the blackout?","a broken switch","result of"},
 {"The reason for the delay was the snow.","What was the reason for the delay?","the snow","reason for"},
 {"The consequence of the storm was the closure.","What caused the closure?","the storm","consequence"},
 {"The delay was triggered by the storm.","What was the delay triggered by?","the storm","triggered by"},
 {"The blackout resulted from a broken switch.","What did the blackout result from?","a broken switch","resulted from"},
 {"The storm caused a closure.","What happened because of the storm?","a closure","caused"},
 {"The storm caused a closure.","What happened as a consequence of the storm?","a closure","caused"},
 {"Nora stayed at home on account of the snow.","Why did Nora stay at home?","the snow","on account"},
 {"On account of the snow, Nora stayed at home.","Why did Nora stay at home?","the snow","On account"},
 {"Nora stayed at home as a consequence of the snow.","Why did Nora stay at home?","the snow","as a consequence"},
 {"The bridge collapsed, causing Nora to miss her train.","What caused Nora to miss her train?","The bridge collapsed","causing"},
 {"The bridge collapsed, forcing Nora to walk home.","Why did Nora walk home?","The bridge collapsed","forcing"},
 {"The flood caused the bridge to collapse.","Why did the bridge collapse?","The flood","to collapse"},
 {"The alarm made Nora leave the room.","Why did Nora leave the room?","The alarm","made"},
 {"The storm forced Nora to stay home.","Why did Nora stay home?","The storm","forced"},
 {"The flood and the storm caused the closure.","What caused the closure?","The flood and the storm","caused"},
 {"Nora wore gloves for the purpose of protecting her hands.","Why did Nora wear gloves?","for the purpose of protecting her hands","purpose"},
 {"For the purpose of protecting her hands, Nora wore gloves.","Why did Nora wear gloves?","For the purpose of protecting her hands","purpose"},
 {"Nora closed the window so that the curtains would not move.","For what purpose did Nora close the window?","so that the curtains would not move","would not"},
 {"Nora worked in order to buy bread.","For what purpose did Nora work?","in order to buy bread","in order"},
 {"Nora repaired the radio by replacing the fuse.","How did Nora repair the radio?","by replacing the fuse","replacing"},
 {"By replacing the fuse, Nora repaired the radio.","How did Nora repair the radio?","By replacing the fuse","By replacing"},
 {"Using a wrench, Nora tightened the bolt.","How did Nora tighten the bolt?","Using a wrench","Using"},
 {"Nora tightened the bolt using a wrench.","How did Nora tighten the bolt?","using a wrench","using"},
 {"Nora contacted the office via email.","How did Nora contact the office?","via email","via email"},
 {"Nora opened the hatch by means of a lever.","How did Nora open the hatch?","by means of a lever","means of"},
 {"With the aid of a lever, Nora opened the hatch.","How did Nora open the hatch?","With the aid of a lever","aid of"},
 {"Nora opened the hatch with the help of a lever.","How did Nora open the hatch?","with the help of a lever","help of"},
 {"The outage resulted from a broken switch. The outage was also due to a failed relay.","What were the causes of the outage?","a broken switch and a failed relay","failed relay"},
 {"The outage resulted from a broken switch. The outage was also due to a failed relay.","What two factors caused the outage?","a broken switch and a failed relay","failed relay"},
 {"The flood and the storm caused the closure.","What were the two causes of the closure?","The flood and the storm","caused"},
 {"The fuse melted. The pump failed. Both events caused the outage.","What two events caused the outage?","The fuse melted. The pump failed","Both events"},
 {"The blackout was not due to a broken switch.","What caused the blackout?",NULL,NULL},
 {"The blackout was due to a broken switch. The blackout was not due to a broken switch.","What caused the blackout?",NULL,NULL},
 {"The outage resulted from a broken switch. The outage did not result from a broken switch.","What caused the outage?",NULL,NULL},
 {"The outage resulted from a broken switch. The outage was due to a failed relay. The relay did not cause the outage.","What were the three causes of the outage?",NULL,NULL},
 {"If the bridge collapsed, this caused the traffic jam.","What caused the traffic jam?",NULL,NULL},
 {"The bridge collapsed? This caused a traffic jam.","What caused the traffic jam?",NULL,NULL},
 {"The bridge collapsed.\n\nThis caused a traffic jam.","What caused the traffic jam?",NULL,NULL},
 {"Nora claimed the bridge collapsed. This caused a traffic jam.","What caused the traffic jam?",NULL,NULL},
 {"The bridge collapsed and the train stopped. This caused a traffic jam.","What caused the traffic jam?",NULL,NULL},
 {"The pump failed. It resulted in a flood.","What caused the flood?",NULL,NULL},
 {"The bridge collapsed. This caused Nora to miss the train.","Why did Mira miss the train?",NULL,NULL},
 {"The bridge collapsed. This caused Nora to miss the train.","Why does Nora miss the train?",NULL,NULL},
 {"The bridge collapsed. This caused Nora to miss the train.","Why did Nora catch the train?",NULL,NULL},
 {"The bridge collapsed. This caused the traffic jam. The traffic jam was due to the storm.","What caused the traffic jam?",NULL,NULL},
 {"The outage was due to a broken switch.","What caused the flood?",NULL,NULL},
 {"Nora would open the hatch using a wrench.","How did Nora open the hatch?",NULL,NULL},
 {"Nora claimed Mina opened the hatch using a wrench.","How did Mina open the hatch?",NULL,NULL},
 {"Nora met Mira with a colleague.","How did Nora meet Mira?",NULL,NULL},
 {"Nora opened the hatch by accident.","How did Nora open the hatch?",NULL,NULL},
 {"Nora repaired the radio by replacing the fuse.","Why did Nora repair the radio?",NULL,NULL},
 {"Nora wore gloves for the purpose of protecting her hands.","What caused Nora to wear gloves?",NULL,NULL},
 {"Nora wore gloves for the purpose of protecting her hands.","Why did Nora protect her hands?",NULL,NULL},
 {"Nora stayed at home since 2014.","Why did Nora stay at home?",NULL,NULL},
 {"Nora left after the bell rang.","Why did Nora leave?",NULL,NULL},
 {"The outage resulted from a broken switch. The outage was due to a failed relay.","What were the three causes of the outage?",NULL,NULL},
 {"The outage resulted from a broken switch.","What were the causes of the outage?",NULL,NULL}
};
typedef struct{const char*body,*question,*old;bool rejected;} Rejection;
static const Rejection rejections[]={
 {"Nora stayed at home since 2014.","Why did Nora stay at home?","2014",true},
 {"Nora stayed at home since Monday.","Why did Nora stay at home?","Monday",true},
 {"Nora stayed at home since last week.","Why did Nora stay at home?","last week",true},
 {"Nora stayed at home since 2014.","When did Nora stay at home?","2014",false},
 {"Nora stayed at home since 2014.","Why did Mira stay at home?","2014",false},
 {"Nora stayed at home since 2014.","Why did Nora stay at home?","Monday",false},
 {"Nora stayed at home since 2014. Nora stayed at home because the roads were icy.","Why did Nora stay at home?","2014",false},
 {"Nora stayed at home since the roads were icy.","Why did Nora stay at home?","the roads were icy",false}
};

/* Ordinary-entry cases are independently authored, not official items.
   Probe the adopted answer and its exact-source proof through md_chat_turn. */
static const Case ordinary[]={
 {"The bridge collapsed. This caused a traffic jam.","What caused the traffic jam?","The bridge collapsed","This caused"},
 {"A fallen tree blocked the road. This led to the closure.","What caused the closure?","A fallen tree blocked the road","This led"},
 {"The road was blocked by a tree. A result of this was a delay.","What caused the delay?","The road was blocked by a tree","result of this"},
 {"The outage resulted from a broken switch.","What caused the outage?","a broken switch","resulted from"},
 {"The blackout was due to a broken switch.","What caused the blackout?","a broken switch","due to"},
 {"Nora wore gloves for the purpose of protecting her hands.","Why did Nora wear gloves?","for the purpose of protecting her hands","purpose of"},
 {"Nora closed the window so that the curtains would not move.","For what purpose did Nora close the window?","so that the curtains would not move","would not"},
 {"Nora contacted the office via email.","How did Nora contact the office?","via email","via email"},
 {"Nora repaired the radio by replacing the fuse.","How did Nora repair the radio?","by replacing the fuse","replacing"},
 {"The outage resulted from a broken switch. The outage was also due to a failed relay.","What were the causes of the outage?","a broken switch and a failed relay","failed relay"},
 {"The outage resulted from a broken switch. The outage was also due to a failed relay.","What two factors caused the outage?","a broken switch and a failed relay","failed relay"},
 {"The fuse melted. The pump failed. Both events caused the outage.","What caused the outage?","The fuse melted. The pump failed","Both events"},
 {"Nora stayed at home since 2014.","Why did Nora stay at home?",NULL,NULL}
};
static size_t ordinary_tests(size_t*total){
 MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
 MdChat*c=md_chat_open(&cfg);size_t n=sizeof ordinary/sizeof*ordinary,pass=0;*total+=n*2;
 if(!c)return 0;
 for(size_t i=0;i<n;i++){
  const Case*f=ordinary+i;ChatBuf b={0};MdChatReply r={0};
  bool ok=cb_fmt(&b,"Passage: %s\nQuestion: %s",f->body,f->question)&&md_chat_turn(c,b.s,&r);
  bool value=ok&&r.decision_actions&&!r.web_searches&&(f->answer?r.resolved&&chat_equal(f->answer,r.text):!r.resolved);
  bool proof=false;
  if(f->answer)for(size_t j=0;j<c->reading_index.accepted.n;j++){
    const ResultItem*v=c->reading_index.accepted.items+j;
    if(v->kind==RESULT_SOURCE_ANSWER&&v->document&&hm_source_valid(f->body,v->document)&&strstr(v->document,f->proof))proof=true;
  }
  else proof=ok&&!r.resolved;
  if(!value||!proof)fprintf(stderr,"causal public %zu: %s -> %s expected %s proof=%d\n",i+1,f->question,r.text?r.text:"",f->answer?f->answer:"<unresolved>",proof);
  pass+=value+proof;md_chat_reply_free(&r);free(b.s);
 }
 md_chat_close(c);return pass;
}
int main(void){
 Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;size_t pass=0,total=0;
 for(size_t i=0;i<sizeof cases/sizeof*cases;i++){
  const Case*c=cases+i;HmGraph g={.body=c->body};Evidence e={0};bool p=false;
  bool ok=hm_observe_causal(&k,g.body,&g)&&hm_causal_growth_project(&k,&g,c->question,&e,&p);
  bool matches=ok&&!p&&(c->answer?e.n==1&&chat_equal(e.e[0].value,c->answer):e.n==0);
  bool proof=ok&&(c->answer?e.n==1&&hm_source_valid(c->body,e.e[0].document)&&strstr(e.e[0].document,c->proof)&&chat_equal(e.e[0].version,"hds-causal-growth-v2"):e.n==0);
  if(!matches||!proof)fprintf(stderr,"causal growth %zu: %s // %s => [%s] expected [%s], proof=%d\n",i+1,c->body,c->question,e.n?e.e[0].value:"",c->answer?c->answer:"",proof);
  pass+=matches+proof;total+=2;evidence_free(&e);hm_graph_free(&g);
 }
 for(size_t i=0;i<sizeof rejections/sizeof*rejections;i++){
  const Rejection*r=rejections+i;HmGraph g={.body=r->body};bool ok=hm_observe_causal(&k,r->body,&g);
  bool got=ok&&hm_causal_legacy_rejected(&k,&g,r->question,r->old);
  if(!ok||got!=r->rejected)fprintf(stderr,"rejection %zu got %d expected %d\n",i+1,got,r->rejected);
  pass+=ok&&got==r->rejected;total++;hm_graph_free(&g);
 }
 kb_close(&k);pass+=ordinary_tests(&total);printf("C22 causal meaning/proof/scope/entry %zu/%zu\n",pass,total);return pass==total?0:1;
}
