/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <assert.h>
#include <stdio.h>
static unsigned checks,pass;
#define C(x) do{checks++;if(x)pass++;else fprintf(stderr,"discourse growth line %d: %s\n",__LINE__,#x);}while(0)
bool reading_next_discourse_followup(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static void add(ReadIndex*i,const char*q,const char*a,const char*proof){
    C(result_add_source_answer(&i->accepted,q,a,"fixture",proof));
    free(i->recent_question);i->recent_question=chat_dup(q);
    free(i->recent_answer);i->recent_answer=chat_dup(a);
    C(i->recent_question&&i->recent_answer);
}
static void direct(const Knowledge*k,const char*b,ReadIndex*i,const char*q,const char*want){
    Evidence e={0};bool p=false;bool ok=reading_next_discourse_followup(k,b,i,q,&e,&p);
    C(ok&&!p);
    if(want){C(e.n==1&&strstr(e.e[0].value,want));if(e.n)C(hm_source_valid(b,e.e[0].document));}
    else C(!e.n);
    if((want&&(!e.n||!strstr(e.e[0].value,want)))||(!want&&e.n))fprintf(stderr,"direct %s => %s\n",q,e.n?e.e[0].value:"unresolved");
    evidence_free(&e);
}
static void turn(MdChat*c,const char*q,const char*want){
    MdChatReply r={0};bool ok=md_chat_turn(c,q,&r);
    C(ok&&r.text&&!r.web_searches);
    if(want){
        C(r.resolved&&strstr(r.text,want)&&r.decision_actions);
        if(r.resolved){bool proof=false;for(size_t j=0;j<c->reading_index.accepted.n;j++){
            const ResultItem*x=c->reading_index.accepted.items+j;
            if(x->kind==RESULT_SOURCE_ANSWER&&x->value&&strstr(x->value,want)&&
               x->document&&hm_source_valid(c->reading.text,x->document))proof=true;
        }C(proof);}
    }else C(!r.resolved);
    if((want&&(!r.resolved||!strstr(r.text,want)))||(!want&&r.resolved))fprintf(stderr,"public %s => %s\n",q,r.text?r.text:"(none)");
    md_chat_reply_free(&r);
}
int main(void){
    Knowledge k={0};C(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const char*b="Rina opened the museum. Theo repaired the lift. Mira greeted the pupils. Rina worked in Paris. Theo worked in Rome. Mira worked in Oslo.";
    ReadIndex i={0};i.accepted.complete=true;
    add(&i,"Who opened the museum?","Rina","Rina opened the museum.");
    add(&i,"Who repaired the lift?","Theo","Theo repaired the lift.");
    direct(&k,b,&i,"Where did the first person you mentioned work?","Paris");
    direct(&k,b,&i,"Where did the second person we discussed work?","Rome");
    direct(&k,b,&i,"Where did the last person you mentioned work?","Rome");
    direct(&k,b,&i,"Where did the other person you mentioned work?","Paris");
    direct(&k,b,&i,"Where did the person mentioned earlier work?",NULL);
    direct(&k,b,&i,"Where did the third person you mentioned work?",NULL);
    direct(&k,b,&i,"Where did the first person work?",NULL);
    direct(&k,b,&i,"Where did the first woman you mentioned work?",NULL);
    direct(&k,b,&i,"Where did the first place you mentioned work?",NULL);
    direct(&k,b,&i,"Where did the first person you mentioned and the second person you mentioned work?",NULL);
    add(&i,"Who greeted the pupils?","Mira","Mira greeted the pupils.");
    direct(&k,b,&i,"Where did the third person you mentioned work?","Oslo");
    direct(&k,b,&i,"Where did the other person you mentioned work?",NULL);
    i.accepted.complete=false;
    direct(&k,b,&i,"Where did the first person you mentioned work?",NULL);
    i.accepted.complete=true;
    reading_index_free(&i);
    i.accepted.complete=true;
    add(&i,"Who opened the museum?","Rina","invented proof");
    direct(&k,b,&i,"Where did the first person you mentioned work?",NULL);
    add(&i,"Who repaired the lift?","Theo","Theo repaired the lift.");
    direct(&k,b,&i,"Where did the first person you mentioned work?",NULL);
    reading_index_free(&i);
    b="Marin bought a copper kettle. Marin purchased a silver lamp. Marin purchased a red scarf. Neri bought a blue hat.";
    i.accepted.complete=true;
    add(&i,"What did Marin buy?","copper kettle","Marin bought a copper kettle.");
    direct(&k,b,&i,"What were the other two?","silver lamp and red scarf");
    direct(&k,b,&i,"What were the other 2?","silver lamp and red scarf");
    direct(&k,b,&i,"What were the other three?",NULL);
    direct(&k,b,&i,"Who were the other two?",NULL);
    direct(&k,b,&i,"What else?",NULL);
    direct(&k,"Marin bought a copper kettle. Marin purchased a silver lamp.",&i,"What were the other two?",NULL);
    direct(&k,"Marin bought a copper kettle. Marin purchased a silver lamp. Marin planned to purchase a red scarf.",&i,"What were the other two?",NULL);
    direct(&k,"Marin bought a copper kettle. Marin purchased a silver lamp. Neri purchased a red scarf.",&i,"What were the other two?",NULL);
    direct(&k,"Marin bought a copper kettle. Marin purchased a silver lamp. Marin purchased a red scarf. Marin purchased a blue hat.",&i,"What were the other two?",NULL);
    reading_index_free(&i);
    /* The ordinary entry, not only the isolated provider, must retain
       accepted source evidence and invoke the existing decision engine. */
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);assert(c);
    turn(c,"Passage: Rina opened the museum on Monday. She greeted a group of students. Theo repaired the lift on Tuesday. He opened the workshop afterwards. Rina worked in Paris. Theo worked in Rome.\nQuestion: Who opened the museum?","Rina");
    turn(c,"Who repaired the lift?","Theo");
    turn(c,"Where did the first person you mentioned work?","Paris");
    turn(c,"Where did the second person you mentioned work?","Rome");
    turn(c,"Who opened the museum?","Rina");
    turn(c,"Where did the other person you mentioned work?","Rome");
    turn(c,"Where did the third person you mentioned work?",NULL);
    turn(c,"Passage: Theo gave a book to Alice in Paris. The library displayed the book in the following week.\nQuestion: What did Theo give?","book");
    turn(c,"To whom?","Alice");
    turn(c,"Where?","Paris");
    turn(c,"Passage: Nora traveled from Osaka to Kyoto on Friday. She then visited the museum. The train returned to Osaka on Sunday.\nQuestion: When did Nora travel?","Friday");
    turn(c,"Where from?","Osaka");
    turn(c,"Where to?","Kyoto");
    turn(c,"Who?","Nora");
    turn(c,"Passage: Mira bought a violin to perform at the concert. The violin was stored in a case.\nQuestion: What did Mira buy?","violin");
    turn(c,"What for?","perform at the concert");
    turn(c,"Passage: Nora painted a fence on Monday with a brush. She inspected the paint afterwards. The gardening club met on Tuesday.\nQuestion: What did Nora paint?","fence");
    turn(c,"What with?","brush");
    turn(c,"Why?",NULL);
    turn(c,"When?","Monday");
    turn(c,"Where?",NULL);
    turn(c,"Passage: Nora painted a fence on Monday with a brush.\nQuestion: What did Nora paint?","fence");
    turn(c,"With what?","brush");
    turn(c,"Passage: Neri bought a silver lamp. She placed it beside her desk. Marin bought a copper kettle. Marin purchased a silver lamp. Marin purchased a red scarf.\nQuestion: What did Marin buy?","copper kettle");
    turn(c,"What were the other two?","silver lamp and red scarf");
    turn(c,"Passage: Jules repaired the pump.\nQuestion: Who repaired the pump?","Jules");
    turn(c,"Where did the second person mentioned earlier work?",NULL);
    md_chat_close(c);kb_close(&k);printf("HDS discourse growth: %u/%u\n",pass,checks);return checks!=pass;
}
