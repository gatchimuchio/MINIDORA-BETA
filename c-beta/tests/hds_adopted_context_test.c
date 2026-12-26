/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <assert.h>
static unsigned pass,checks;
#define C(x) do{checks++;if(x)pass++;else fprintf(stderr,"HDS adopted context line %d: %s\n",__LINE__,#x);}while(0)
static void ask(const Knowledge*k,ReadIndex*i,EventGraph*ev,const char*b,const char*q,const char*want,bool bound){
    Evidence e={0};bool p=false,c=false;
    bool ok=hm_reading_query(k,b,i,ev,q,&e,&p,&c);
    C(ok&&!p&&!c&&e.n==1&&hm_same(e.e[0].value,want));
    if(e.n)C(hm_source_valid(b,e.e[0].document));
    if(bound)C(hm_reading_bound(i));
    C(hm_reading_commit(i,want,true));
    C(i->meaning_recent!=NULL);
    C(reading_recent(k,i,b,q,NULL));
    evidence_free(&e);
}
static void public_turn(MdChat*c,const char*q,const char*want){
    MdChatReply r={0};bool ok=md_chat_turn(c,q,&r);
    C(ok&&r.resolved&&r.text&&strstr(r.text,want)&&r.decision_actions&&!r.web_searches);
    if(!ok||!r.resolved)fprintf(stderr,"public: %s => %s\n",q,r.text?r.text:"(none)");
    md_chat_reply_free(&r);
}
int main(void){
    Knowledge k={0};C(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const char*b="Galen bought a lantern on Monday in Berlin. Vera bought a vase on Tuesday in Rome.";
    ReadIndex i={0};EventGraph*ev=calloc(1,sizeof*ev);assert(ev);C(reading_index_build(&k,b,&i,ev));
    ask(&k,&i,ev,b,"What did Galen buy?","lantern",false);
    ask(&k,&i,ev,b,"When?","on Monday",true);
    ask(&k,&i,ev,b,"Where?","in Berlin",true);
    ask(&k,&i,ev,b,"Who?","Galen",true);
    /* An unrelated incomplete source observation may not erase an adopted
       exact event, and a competing new event cannot be fabricated. */
    i.meaning->limited=true;
    ask(&k,&i,ev,b,"When?","on Monday",true);
    Evidence e={0};bool pol=false,conf=false;
    C(hm_reading_query(&k,b,&i,ev,"What did Vera buy?",&e,&pol,&conf));
    C(e.n==1&&hm_same(e.e[0].value,"vase"));
    C(hm_reading_commit(&i,"lantern",true)); /* incompatible adopted surface */
    C(!i.meaning_recent&&!i.meaning_pending);
    evidence_free(&e);reading_index_free(&i);event_graph_free(ev);
    b="Mara bought a lamp, and Vera repaired a radio. Jules, a carpenter, opened the gate.";
    C(reading_index_build(&k,b,&i,ev));
    C(hm_reading_query(&k,b,&i,ev,"What did Vera repair?",&e,&pol,&conf));
    C(e.n==1&&strstr(e.e[0].value,"radio")&&hm_source_valid(b,e.e[0].document));
    evidence_free(&e);
    C(hm_reading_query(&k,b,&i,ev,"Who opened the gate?",&e,&pol,&conf));
    C(e.n==1&&strstr(e.e[0].value,"Jules")&&hm_source_valid(b,e.e[0].document));
    evidence_free(&e);reading_index_free(&i);event_graph_free(ev);free(ev);
    /* The public call must still use the existing decision engine and
       keep the actual source-bound adoption state. No test-only entry. */
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);assert(c);
    public_turn(c,"Passage: Galen bought a lantern on Monday in Berlin. Vera bought a vase on Tuesday in Rome.\nQuestion: What did Galen buy?","lantern");
    C(c->reading_index.meaning_recent!=NULL);
    public_turn(c,"When?","Monday");
    C(c->reading_index.meaning_recent!=NULL);
    public_turn(c,"Where?","Berlin");
    C(c->reading_index.meaning_recent!=NULL);
    public_turn(c,"Who?","Galen");
    C(c->reading_index.meaning_recent!=NULL);
    public_turn(c,"Passage: Lora painted a wall at noon.\nQuestion: What did Lora paint?","wall");
    C(c->reading_index.meaning&&strstr(c->reading_index.meaning->body,"Lora")&&!strstr(c->reading_index.meaning->body,"Galen"));
    md_chat_close(c);kb_close(&k);printf("HDS adopted context / runtime %u/%u\n",pass,checks);return pass==checks?0:1;
}
