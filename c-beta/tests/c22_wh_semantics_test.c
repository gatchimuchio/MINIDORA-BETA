/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <assert.h>
bool reading_wh_growth(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool reading_wh_role_correction(const Knowledge*,const char*,const char*,const char*,Evidence*);
bool reading_wh_privative_rejected(const Knowledge*,const char*,const char*,const char*);
bool reading_wh_nonliteral_rejected(const Knowledge*,const char*,const char*,const char*);
/* Independent authored passages. These are ordinary API and source-role
 * tests, not official benchmark questions, gold labels or predictions. */
typedef struct {const char*body,*q,*answer;} Case;
static const Case direct[]={
 {"Mira put the copper vase on the shelf.","What did Mira put on the shelf?","the copper vase"},
 {"Mira put on a green coat.","What did Mira put on?","a green coat"},
 {"Mira put a green coat on.","What did Mira put on?","a green coat"},
 {"Mira put a vase on the shelf.","What did Mira put on?",NULL},
 {"The seamstress cut the red fabric with scissors.","What did the seamstress cut?","the red fabric"},
 {"The seamstress cut the red fabric with scissors.","How did the seamstress cut the red fabric?","with scissors"},
 {"Yesterday the workers put the copper vase on the shelf.","What did the workers put on the shelf?","the copper vase"},
 {"The workers cut the rope.","What did the workers cut?",NULL},
 {"The workers cut the rope yesterday.","What did the workers cut?","the rope"},
 {"The workers cut the rope.","Who cut the rope?","The workers"},
 {"The engineer shut the gate after the inspection.","Who shut the gate?","The engineer"},
 {"The engineer shuts the gate every evening.","What did the engineer shut?",NULL},
 {"Mira opened the cabinet by turning the brass handle.","How did Mira open the cabinet?","by turning the brass handle"},
 {"Mira cleaned the floor by moving the furniture first.","How did Mira clean the floor?","by moving the furniture first"},
 {"Mira cleaned the floor by moving the furniture first.","What did Mira move?",NULL},
 {"Mira opened the cabinet with a brass key.","What instrument did Mira open the cabinet with?","a brass key"},
 {"Mira opened the cabinet with Nora.","What tool did Mira open the cabinet with?",NULL},
 {"Mira opened the cabinet with Nora and a key.","How did Mira open the cabinet?","a key"},
 {"Mira opened the cabinet with a key and a screwdriver.","How did Mira open the cabinet?",NULL},
 {"Mira operated the pump using a foot pedal.","What did Mira use to operate the pump?","a foot pedal"},
 {"Mira operated the pump using a foot pedal in the workshop.","Where did Mira operate the pump?","the workshop"},
 {"Mira operated the pump using a foot pedal in the workshop.","How did Mira operate the pump?","using a foot pedal"},
 {"The train stopped beside the station to collect the passengers.","Why did the train stop beside the station?","to collect the passengers"},
 {"Mira closed the windows to keep the dust out.","Why did Mira close the windows?","to keep the dust out"},
 {"Mira closed the windows to keep the dust out.","What did Mira close?","the windows"},
 {"Mira went to school.","Where did Mira go?","school"},
 {"Mira gave the child a red blanket.","What did Mira give the child?","a red blanket"},
 {"Mira gave the child a red blanket.","Who did Mira give a red blanket to?","the child"},
 {"Mira gave the child a red blanket.","Who was given a red blanket?","the child"},
 {"Mira sent Nora a parcel.","What did Mira send Nora?","a parcel"},
 {"Mira sent Nora a parcel.","To whom did Mira send a parcel?","Nora"},
 {"Mira sent a parcel to Nora.","To whom did Mira send a parcel?","Nora"},
 {"Mira sent Nora a parcel. Mira sent Lena a parcel.","To whom did Mira send a parcel?",NULL},
 {"Mira sent Nora a parcel.","To whom did Lena send a parcel?",NULL},
 {"A red blanket was given to the child by Mira.","Who was given a red blanket?","the child"},
 {"Nora was given a red blanket by Mira.","What was Nora given?","a red blanket"},
 {"Nora was given a red blanket by Mira.","Who was given a red blanket?","Nora"},
 {"The carpenter gave a wooden box to Lena.","Who was given a wooden box?","Lena"},
 {"The wooden box was given to Lena.","Who was given the wooden box?","Lena"},
 {"The painter who decorated the hallway repaired the window.","Who repaired the window?","The painter"},
 {"The painter who decorated the hallway repaired the window.","Who decorated the hallway?","The painter"},
 {"The window that the painter repaired was blue.","What was blue?","The window"},
 {"The window that the painter repaired was blue.","What did the painter repair?","The window"},
 {"The window that the painter repaired was blue.","What did the engineer repair?",NULL},
 {"The painter who decorated the hallway repaired the window.","What did the painter decorate?","the hallway"},
 {"The damaged gate was inspected by Nora before dawn.","Who inspected the damaged gate?","Nora"},
 {"Nora, carrying a lantern, entered the basement.","Who entered the basement?","Nora"},
 {"Nora, carrying a lantern, entered the basement.","What was Nora carrying?","a lantern"},
 {"Nora entered the basement carrying a lantern.","What was Nora carrying?","a lantern"},
 {"Nora saw a man carrying a lantern.","What was Nora carrying?",NULL},
 {"Nora walked toward the eastern gate.","In which direction did Nora walk?","toward the eastern gate"},
 {"The small hatch was located beneath the platform.","Where was the small hatch located?","the platform"},
 {"Mira placed a ceramic bowl inside the cupboard.","Which container did Mira place inside the cupboard?","a ceramic bowl"},
 {"Mira placed a ceramic bowl inside the cupboard.","Which animal did Mira place inside the cupboard?",NULL},
 {"Mira received a letter from the school principal.","From whom did Mira receive a letter?","the school principal"},
 {"Mira wore a scarf because the wind was cold.","Why did Mira wear a scarf?","because the wind was cold"},
 {"Mira returned to the village in spring.","During which season did Mira return to the village?","spring"},
 {"Mira returned to the village in spring.","During which month did Mira return to the village?",NULL},
 {"Mira returned to the village in June.","In which month did Mira return to the village?","June"},
 {"Mira returned to the village in 1997.","In which year did Mira return to the village?","1997"},
 {"Mira replaced the valve without removing the pump.","What did Mira replace?","the valve"},
 {"Mira replaced the valve without removing the pump.","What did Mira remove?",NULL},
 {"Mira hoped to open the cabinet.","What did Mira open?",NULL},
 {"Mira shut the gate with a wooden bar. Nora shut the gate with a lever.","How did Mira shut the gate?","with a wooden bar"},
 {"Mira bought a toy dog at the store.","Which animal did Mira buy?",NULL},
 {"The cook repaired a chair and a bench.","What did the cook repair?","a chair and a bench"},
 {"The cook repaired a chair and polished a bench.","What did the cook polish?","a bench"},
 {"The workers moved the pump after obtaining permission.","When did the workers move the pump?","after obtaining permission"},
 {"Mira might send Nora a parcel.","Who was given a parcel?",NULL},
 {"If Mira sent Nora a parcel, the clerk was happy.","To whom did Mira send a parcel?",NULL},
 {"Mira claimed that the painter repaired the window.","What did the painter repair?",NULL},
};
typedef struct {const char*body,*q,*old,*answer;} Correct;
static const Correct correction[]={
 {"Mira sent Nora a parcel.","To whom did Mira send a parcel?","Nora a parcel","Nora"},
 {"Mira sent Nora a parcel.","To whom did Mira send a parcel?","Nora",NULL},
 {"Mira sent Nora a parcel.","To whom did Mira send a parcel?","to Nora",NULL},
 {"Mira sent Nora a parcel. Mira sent Lena a parcel.","To whom did Mira send a parcel?","Nora a parcel",NULL},
 {"Mira gave the child a red blanket.","Who was given a red blanket?","red blanket","the child"},
 {"Mira gave the child a red blanket.","Who was given a red blanket?","child",NULL},
 {"A red blanket was given to the child by Mira.","Who was given a red blanket?","a red blanket","the child"},
 {"The wooden box was given to Lena.","Who was given the wooden box?","wooden box","Lena"},
 {"Mira replaced the valve without removing the pump.","What did Mira replace?","valve without removing the pump","the valve"},
 {"Mira replaced the valve without removing the pump.","What did Mira replace?","valve",NULL},
 {"Mira opened the cabinet with Nora and a key.","How did Mira open the cabinet?","with Nora and a key","a key"},
 {"Mira opened the cabinet with Nora and a key.","How did Mira open the cabinet?","with a key",NULL},
 {"The window that the painter repaired was blue.","What was blue?","the window that the painter repaired",NULL},
};
typedef struct {const char*body,*q,*old;bool nonliteral,reject;} Reject;
static const Reject rejection[]={
 {"Mira replaced the valve without removing the pump.","What did Mira remove?","the pump",false,true},
 {"Mira replaced the valve without removing the pump.","Who removed the pump?","Mira",false,true},
 {"Mira replaced the valve without removing the pump.","What did Lena remove?","the pump",false,false},
 {"Mira replaced the valve without removing the pump.","What did Mira remove?","the valve",false,false},
 {"Mira replaced the valve without removing the pump. Mira removed the pump later.","What did Mira remove?","the pump",false,false},
 {"Mira replaced the valve without removing the pump. Lena removed the casing.","What did Mira remove?","the pump",false,false},
 {"Mira replaced the valve without removing the pump.","What did Mira replace?","the valve",false,false},
 {"Mira bought a toy dog at the store.","Which animal did Mira buy?","toy dog",true,true},
 {"Mira bought a toy dog at the store.","What did Mira buy?","toy dog",true,false},
 {"Mira bought a toy dog at the store. Mira bought a horse later.","Which animal did Mira buy?","toy dog",true,false},
 {"Mira bought a toy dog at the store.","Which animal did Lena buy?","toy dog",true,false},
 {"Mira bought a real dog at the store.","Which animal did Mira buy?","real dog",true,false},
 {"Mira bought a toy dog at the store.","Which animal did Mira buy?","toy cat",true,false},
};
/* Ordinary request entry for five previously unresolved classes. Existing
 * equivalent surface forms are deliberately not forced to change. */
static const Case entry[]={
 {"Mira opened the cabinet with a brass key.","What instrument did Mira open the cabinet with?","a brass key"},
 {"Mira operated the pump using a foot pedal.","What did Mira use to operate the pump?","a foot pedal"},
 {"Nora walked toward the eastern gate.","In which direction did Nora walk?","toward the eastern gate"},
 {"Mira placed a ceramic bowl inside the cupboard.","Which container did Mira place inside the cupboard?","a ceramic bowl"},
 {"Mira returned to the village in spring.","During which season did Mira return to the village?","spring"},
};
static bool values(const Evidence*e,const char*w){return w?e->n==1&&chat_equal(e->e[0].value,w):e->n!=1;}
static bool source_proof(const Evidence*e,const char*b){for(size_t j=0;j<e->n;j++)if(!hm_source_valid(b,e->e[j].document))return false;return true;}
int main(void){
 MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};MdChat*c=md_chat_open(&cfg);assert(c);size_t pass=0,total=0;
 for(size_t i=0;i<sizeof direct/sizeof*direct;i++){
    const Case*t=direct+i;Evidence e={0};bool polar=false;
    bool ok=reading_wh_growth(&c->knowledge,t->body,t->q,&e,&polar)&&!polar&&values(&e,t->answer);
    bool proof=source_proof(&e,t->body);total+=2;pass+=ok;pass+=proof;
    if(!ok||!proof){fprintf(stderr,"direct %zu [%s] expected [%s] got",i,t->q,t->answer?t->answer:"unresolved");for(size_t j=0;j<e.n;j++)fprintf(stderr," [%s]",e.e[j].value);fprintf(stderr,"\n");}
    evidence_free(&e);
 }
 for(size_t i=0;i<sizeof correction/sizeof*correction;i++){
    const Correct*t=correction+i;Evidence e={0};
    bool ok=reading_wh_role_correction(&c->knowledge,t->body,t->q,t->old,&e)&&values(&e,t->answer),proof=source_proof(&e,t->body);
    total+=2;pass+=ok;pass+=proof;if(!ok||!proof)fprintf(stderr,"correction %zu [%s] expected [%s] got [%s]\n",i,t->q,t->answer?t->answer:"none",e.n?e.e[0].value:"none");
    evidence_free(&e);
 }
 for(size_t i=0;i<sizeof rejection/sizeof*rejection;i++){
    const Reject*t=rejection+i;
    bool reject=t->nonliteral?reading_wh_nonliteral_rejected(&c->knowledge,t->body,t->q,t->old):reading_wh_privative_rejected(&c->knowledge,t->body,t->q,t->old);
    total++;pass+=reject==t->reject;if(reject!=t->reject)fprintf(stderr,"rejection %zu [%s] expected %d got %d\n",i,t->q,t->reject,reject);
 }
 for(size_t i=0;i<sizeof entry/sizeof*entry;i++){
    const Case*t=entry+i;ChatBuf input={0};MdChatReply r={0};cb_fmt(&input,"Passage: %s\nQuestion: %s",t->body,t->q);
    bool ok=md_chat_turn(c,input.s,&r)&&r.resolved&&r.text&&chat_equal(r.text,t->answer);
    bool proof=r.decision_actions>0&&r.web_searches==0;
    total+=2;pass+=ok;pass+=proof;if(!ok||!proof)fprintf(stderr,"entry %zu [%s] expected [%s] got [%s]\n",i,t->q,t->answer,r.text?r.text:"none");
    md_chat_reply_free(&r);free(input.s);
 }
 md_chat_close(c);printf("C22 WH semantic roles/source/correction/entry %zu/%zu\n",pass,total);return pass==total?0:1;
}
