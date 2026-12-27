/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <assert.h>
typedef struct{const char*body,*q,*want;} Spec;
static const Spec cases[]={
    {"Mira bought a lantern. Vera painted a wall. Mira repaired a radio.","What two things did Mira do?","bought a lantern; repaired a radio"},
    {"Mira was reading a book. Vera was painting. Mira was writing a letter.","What two things was Mira doing?","was reading a book; was writing a letter"},
    {"Mira swept the floor. Mira washed the window. Mira folded the towel.","What three things did Mira do?","swept the floor; washed the window; folded the towel"},
    {"The crane collapsed. Jonas repaired the crane. The crane moved.","What three things happened to the crane?","The crane collapsed; Jonas repaired the crane; The crane moved"},
    {"Mira bought a lantern. Vera painted a wall. Mira repaired a radio.","What three things did Mira do?",NULL},
    {"The bicycle broke. The bicycle fell.","What happened to the bicycle?",NULL},
    {"Mira bought a lantern. Mira did not buy a lantern. Mira repaired a radio.","What two things did Mira do?",NULL},
    {"Mira bought a lantern. Mira wanted to repair a radio.","What two things did Mira do?",NULL},
    {"Mira bought a lantern. Mira might repair a radio.","What two things did Mira do?",NULL},
    {"Mira was reading a book. Vera was painting.","What two things was Mira doing?",NULL},
    {"Mira bought a lantern on Monday. Mira repaired a radio on Tuesday.","What did Mira do on Wednesday?",NULL},
    {"Mira repaired a radio on Tuesday. Mira bought a lantern on Monday.","What two things did Mira do?","repaired a radio on Tuesday; bought a lantern on Monday"}
};
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    size_t n=0,pass=0;
    for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
        const Spec*x=cases+j;DocGraph*d=NULL;HmGraph g={.body=x->body};Evidence e={0};bool pol=false;
        bool ok=doc_graph_build(&k,x->body,&d)&&hm_observe_docgraph(d,&g)&&hm_activity_project(&k,&g,x->q,&e,&pol);
        bool good=ok&&!pol&&(x->want?e.n==1&&chat_equal(e.e[0].value,x->want)&&hm_source_valid(x->body,e.e[0].document):!e.n);
        n++;pass+=good;if(!good)fprintf(stderr,"activity %zu got %s\n",j,e.n?e.e[0].value:"(none)");
        evidence_free(&e);hm_graph_free(&g);doc_graph_free(d);
    }
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);assert(c);
    for(size_t j=0;j<4;j++){
        const Spec*x=cases+j;MdChatReply r={0};ChatBuf b={0};
        bool ok=cb_fmt(&b,"Passage: %s\nQuestion: %s",x->body,x->q)&&md_chat_turn(c,b.s,&r);
        bool good=ok&&r.resolved&&r.text&&chat_equal(r.text,x->want)&&r.decision_actions&&!r.web_searches;
        n++;pass+=good;if(!good)fprintf(stderr,"public activity %zu got %s\n",j,r.text?r.text:"(none)");
        bool proof=false;
        for(size_t h=0;h<c->reading_index.accepted.n;h++){
            const ResultItem*t=c->reading_index.accepted.items+h;
            if(t->kind==RESULT_SOURCE_ANSWER&&t->document&&hm_source_valid(x->body,t->document)&&chat_equal(t->value,x->want))proof=true;
        }
        n++;pass+=proof;if(!proof)fprintf(stderr,"public activity %zu missing proof\n",j);
        free(b.s);md_chat_reply_free(&r);
    }
    md_chat_close(c);kb_close(&k);printf("HDS activity collection %zu/%zu\n",pass,n);return pass==n?0:1;
}
