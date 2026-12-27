/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <stdio.h>
/* Independent synthetic sources; not benchmark questions or labels. */
bool hm_context_reference_project(const Knowledge*,const ReadIndex*,const char*,Evidence*,bool*);
static unsigned checks,pass;
#define CK(x) do{checks++;if(x)pass++;else fprintf(stderr,"context22:%d: %s\n",__LINE__,#x);}while(0)
typedef struct {const char*body,*first,*first_answer,*follow,*answer;} Scene;
static const Scene cases[]={
 {"Lora baked a cake on Tuesday. She baked a pie on Thursday. Vera baked bread on Saturday.","What did Lora bake on Tuesday?","cake","What about Thursday?","pie"},
 {"Lora baked a cake on Tuesday. She baked a pie on Thursday. Vera baked bread on Saturday.","What did Lora bake on Tuesday?","cake","What about Saturday?",NULL},
 {"Nina painted a deck in Rome. Nina painted a different wall in Paris.","What did Nina paint in Rome?","deck","What about Paris?","wall"},
 {"Eva opened the gate in the morning. Bob opened the gate in the evening.","Who opened the gate in the morning?","Eva","What about in the evening?","Bob"},
 {"Rita bought a kite at noon. Rita bought a board at midnight.","What did Rita buy at noon?","kite","How about midnight?","board"},
 {"Ira repaired a chair in Rome. Ira repaired a lamp in Milan. Una repaired a door in Oslo.","What did Ira repair in Rome?","chair","What about in Oslo?",NULL},
 {"Nora bought a guitar on Tuesday. Nora bought a flute on Thursday.","What did Nora buy on Tuesday?","guitar","And on Thursday?","flute"},
 {"Gia worked in Rome on Monday. Gia worked in Oslo on Tuesday.","Where did Gia work on Monday?","Rome","And Tuesday?","Oslo"},
 {"Mira painted the door with a brush. Mira painted the wall with a roller.","What did Mira paint with a brush?","door","What about with a roller?","wall"},
 {"Kai sent a note to Vera. Kai sent a parcel to Nora.","What did Kai send to Vera?","note","What about to Nora?","parcel"},
 {"Gal traveled from Bath to York. Gal traveled from London to Leeds.","Where did Gal travel from Bath?","York","What about from London?","Leeds"},
 {"The yellow bus arrived in Paris. A red bus arrived in Lyon.","Which bus arrived in Paris?","yellow bus","Where did the other bus arrive?","Lyon"},
 {"The red bus arrived in Rome. The blue bus arrived in Paris.","Which bus arrived in Rome?","red bus","Where did the other one arrive?","Paris"},
 {"A red bus arrived in Rome. A blue bus arrived in Paris. A green bus arrived in London.","Which bus arrived in Rome?","red bus","Where did the other bus arrive?",NULL},
 {"A red bus arrived in Rome. A blue bus arrived in Paris. A blue bus arrived in London.","Which bus arrived in Rome?","red bus","Where did the other bus arrive?",NULL},
 {"Abe gave a book to Gia. Gia read the book in London.","Who received the book from Abe?","Gia","Where did the recipient read it?","London"},
 {"Ada bought a red kettle. Sam bought a blue kettle.","What did Ada buy?","red kettle","Who bought the other kettle?","Sam"},
 {"Mira was a carpenter. Mira repaired a window.","Who was a carpenter?","Mira","What did that carpenter repair?","window"},
 {"Jules found a green box. The green box held a mirror.","What did Jules find?","green box","What did that box hold?","a mirror"},
 {"Zoe found a shell. The shell was white.","What did Zoe find?","shell","What color was that shell?","white"},
 {"Ava baked a loaf. The loaf weighed two pounds.","What did Ava bake?","loaf","How much did that loaf weigh?","two pounds"},
 {"Timo repaired a metal fan. The fan was powered by batteries.","What did Timo repair?","metal fan","What powered that fan?","batteries"},
 {"Tina bought a camera in Berlin. June bought a camera in Tokyo.","Where did Tina buy a camera?","Berlin","And June?","Tokyo"},
 {"Ada traveled from Rome to Paris on Monday. Ada returned from Paris to Rome on Tuesday.","When did Ada travel?","Monday","To where?","Paris"},
 {"Mara hired a plumber. The plumber repaired a pipe. The pipe was steel.","Who did Mara hire?","plumber","What did that person repair?","pipe"},
 {"Theo bought a yellow car. The yellow car cost five dollars.","What did Theo buy?","yellow car","How much did that car cost?","five dollars"},
 {"Ada cut the ribbon with scissors. The scissors were steel.","What did Ada cut?","ribbon","With what?","scissors"},
};
static bool has_proof(MdChat*c,const char*value){
    ReadIndex*i=&c->reading_index;
    for(size_t j=0;j<i->accepted.n;j++){
        const ResultItem*r=i->accepted.items+j;
        if(r->kind==RESULT_SOURCE_ANSWER&&r->value&&strstr(r->value,value)&&
           r->document&&hm_source_valid(c->reading.text,r->document))return true;
    }
    return false;
}
static void turn(MdChat*c,const char*x,const char*answer){
    MdChatReply r={0};bool ok=md_chat_turn(c,x,&r);
    CK(ok&&r.text&&r.decision_actions&&!r.web_searches);
    bool match=answer?(r.resolved&&r.text&&strstr(r.text,answer)):!r.resolved;
    CK(match);
    if(answer)CK(has_proof(c,answer));
    if(!match)fprintf(stderr,"context22 public %s -> %s expected %s\n",x,r.text?r.text:"<none>",answer?answer:"<unresolved>");
    md_chat_reply_free(&r);
}
static void first(MdChat*c,const char*body,const char*q,const char*answer){
    ChatBuf b={0};CK(cb_fmt(&b,"Passage: %s\nQuestion: %s",body,q));
    turn(c,b.s,answer);free(b.s);
}
static void typed(MdChat*c,const char*body,const char*q,const char*a,const char*next,const char*want){
    first(c,body,q,a);
    Evidence e={0};bool p=false;
    bool ok=hm_context_reference_project(&c->knowledge,&c->reading_index,next,&e,&p);
    CK(ok&&!p);
    if(want){
        bool same=e.n==1&&hm_same(e.e[0].value,want);
        CK(same);
        CK(e.n==1&&hm_source_valid(body,e.e[0].document));
        CK(e.n==1&&chat_equal(e.e[0].version,"hds-context-reference-v2"));
        if(!same)fprintf(stderr,"context22 typed %s -> %s expected %s\n",next,e.n?e.e[0].value:"<unresolved>",want);
    }else CK(e.n==0);
    evidence_free(&e);
}
int main(void){
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);if(!c)return 1;
    for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
        const Scene*s=cases+j;
        first(c,s->body,s->first,s->first_answer);turn(c,s->follow,s->answer);
    }
    first(c,"Elia cleaned a window with a brush. The brush was made of bamboo.","What did Elia clean?","window");
    turn(c,"With what?","brush");
    turn(c,"What was that made of?","bamboo");
    first(c,"Nina painted a deck in Rome. Nina painted a wall in Paris.","What did Nina paint in Rome?","deck");
    turn(c,"What about Paris?","wall");
    turn(c,"Who?","Nina");
    typed(c,"Ada bought a red kettle. Sam bought a blue kettle.","What did Ada buy?","red kettle","Who bought the other kettle?","Sam");
    typed(c,"Ada bought a red kettle. Sam bought a blue kettle. Vera bought a green kettle.","What did Ada buy?","red kettle","Who bought the other kettle?",NULL);
    typed(c,"Ada bought a red kettle. Sam bought a red kettle.","What did Ada buy?","red kettle","Did Sam buy the same kettle?",NULL);
    typed(c,"A red bus arrived in Rome. A blue bus arrived in Paris. A blue bus arrived in London.","Which bus arrived in Rome?","red bus","Where did the other bus arrive?",NULL);
    typed(c,"Mira was a carpenter. Mira repaired a window.","Who was a carpenter?","Mira","What did that carpenter repair?","window");
    typed(c,"Zoe found a shell. The shell was white.","What did Zoe find?","shell","What color was that dog?",NULL);
    typed(c,"Abe gave a book to Gia. Gia read the book in London.","Who received the book from Abe?","Gia","Where did the recipient read it?","in London");
    typed(c,"The yellow bus arrived in Paris. A red bus arrived in Lyon.","Which bus arrived in Paris?","yellow bus","Where did the other bus arrive?","in Lyon");
    typed(c,"Jules found a green box. The green box held a mirror.","What did Jules find?","green box","What did that box hold?","mirror");
    first(c,"Elia cleaned a window with a brush. The brush was made of bamboo.","What did Elia clean?","window");
    turn(c,"With what?","brush");
    Evidence e={0};bool pol=false;
    CK(hm_context_reference_project(&c->knowledge,&c->reading_index,"What was that made of?",&e,&pol));
    CK(e.n==1&&!pol&&hm_same(e.e[0].value,"bamboo")&&hm_source_valid(c->reading.text,e.e[0].document));
    evidence_free(&e);
    md_chat_close(c);
    printf("HDS C22 contextual roles and reference proof %u/%u\n",pass,checks);
    return pass==checks?0:1;
}
