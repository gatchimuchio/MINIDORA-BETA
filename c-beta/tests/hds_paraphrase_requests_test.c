/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
bool hm_paraphrase_requests(const Knowledge*,const HmGraph*,const HmRequests*,HmRequests*);
bool hm_classfield_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_query_projection_requests(const Knowledge*,const HmRequests*,HmRequests*);
typedef enum{LEXICAL,PROPERTY,CLASS} Method;
typedef struct{Method method;const char*body,*question,*want,*proof;} Spec;
/* Independent synthetic observations, not scored examples. */
static const Spec cases[]={
    {LEXICAL,"The physician bought a radio.","What did the doctor buy?","a radio",NULL},
    {LEXICAL,"The doctor bought a radio.","What did the physician buy?",NULL,NULL},
    {LEXICAL,"Mira bought the automobile.","Who bought the car?","Mira",NULL},
    {LEXICAL,"Mira bought the red automobile.","Who bought the blue car?",NULL,NULL},
    {LEXICAL,"Mira bought an automobile.","Who bought the car?",NULL,NULL},
    {LEXICAL,"Mira bought the automobile yesterday.","Who bought the car yesterday?","Mira","yesterday"},
    {LEXICAL,"Mira bought the automobile yesterday.","Who bought the car tomorrow?",NULL,NULL},
    {LEXICAL,"Mira bought the automobile.","Who buys the car?",NULL,NULL},
    {LEXICAL,"Mira did not buy the automobile.","Who bought the car?",NULL,NULL},
    {LEXICAL,"Mira invented the radio.","Who is the inventor of the radio?","Mira",NULL},
    {LEXICAL,"Mira wrote the book.","Who was the author of the book?","Mira",NULL},
    {LEXICAL,"Mira is the inventor of the radio.","Who invented the radio?","Mira",NULL},
    {LEXICAL,"Mira invented a radio.","Who is the inventor of the radio?",NULL,NULL},
    {LEXICAL,"Mira will invent the radio.","Who is the inventor of the radio?",NULL,NULL},
    {LEXICAL,"Mira is the translator of the poem.","Who translated the poem?",NULL,NULL},
    {LEXICAL,"Mira invented the radio. Mira did not invent the radio.","Who is the inventor of the radio?",NULL,NULL},
    {LEXICAL,"Mira bought the automobile. Mira did not buy the automobile.","Who bought the car?",NULL,NULL},
    {LEXICAL,"Mira is the owner of the radio.","Who bought the radio?",NULL,NULL},
    {LEXICAL,"Mira invented the radio.","Who is the inventor of the lamp?",NULL,NULL},
    {LEXICAL,"Mira is the inventor of the radio.","Who invented the radio in Berlin?",NULL,NULL},
    {CLASS,"Lena observed a spotted giraffe in Berlin.","What kind of animal did Lena observe in Berlin?","a spotted giraffe",NULL},
    {CLASS,"Lena observed a spotted giraffe in Rome.","What kind of animal did Lena observe in Berlin?",NULL,NULL},
    {CLASS,"Lena observed a toy horse in Berlin.","What kind of animal did Lena observe in Berlin?",NULL,NULL},
    {CLASS,"Zorba is a kind of instrument. Lena buys Zorba in Berlin.","What kind of instrument does Lena buy in Berlin?","Zorba","Zorba is a kind of instrument"},
    {CLASS,"Zorba is a kind of instrument. Lena buys Zorba in Rome.","What kind of instrument does Lena buy in Berlin?",NULL,NULL},
    {CLASS,"Zorba is not a kind of instrument. Lena buys Zorba in Berlin.","What kind of instrument does Lena buy in Berlin?",NULL,NULL},
    {CLASS,"Lena observed a spotted giraffe in Berlin.","What kind of animal did Lena observe in Berlin if Mira arrived?",NULL,NULL},
    {PROPERTY,"The tower is 12 meters high.","What is the height of the tower?","12 meters",NULL},
    {PROPERTY,"The tower is 12 meters high.","What is the weight of the tower?",NULL,NULL},
    {PROPERTY,"The tower is 12 meters high.","What was the height of the tower?",NULL,NULL},
    {PROPERTY,"The wind is 20 kilometers per hour.","What is the speed of the wind?","20 kilometers per hour",NULL},
    {PROPERTY,"The tower is in Berlin.","What is the location of the tower?","in Berlin",NULL}
};
static bool run(const Knowledge*k,const Spec*s){
    DocGraph*d=NULL;HmGraph g={.body=s->body};HmRequests r={0},x={0};Evidence e={0};bool p=false,c=false;
    bool ok=doc_graph_build(k,s->body,&d)&&hm_observe_docgraph(d,&g)&&hm_expand_nominals(k,&g);
    if(ok&&s->method==CLASS)ok=hm_classfield_project(k,&g,s->question,&e,&p);
    else if(ok){
        ok=hm_request_docgraph(k,d,s->question,&r)&&hm_nominal_requests(k,&r);
        if(ok)ok=s->method==LEXICAL?hm_paraphrase_requests(k,&g,&r,&x):hm_query_projection_requests(k,&r,&x);
        for(size_t j=0;j<x.n&&ok;j++)if(!x.v[j].frame.source||strcmp(x.v[j].frame.source,s->question))ok=false;
        if(ok)ok=hm_project_requests(k,&g,&x,&e,&p,&c);
    }
    bool good=ok&&!p&&!c&&(s->want?e.n==1&&hm_same(e.e[0].value,s->want)&&
        hm_source_valid(s->body,e.e[0].document)&&(!s->proof||strstr(e.e[0].document,s->proof)):!e.n);
    if(!good)fprintf(stderr,"FAIL %s / %s expected %s observed %s\n",s->body,s->question,s->want?s->want:"<abstain>",e.n?e.e[0].value:"<abstain>");
    hm_requests_free(&r);hm_requests_free(&x);evidence_free(&e);hm_graph_free(&g);doc_graph_free(d);return good;
}
static bool ordinary_speed(void){
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*chat=md_chat_open(&cfg);if(!chat)return false;
    MdChatReply reply={0};
    bool ok=md_chat_turn(chat,"Passage: The wind is 20 kilometers per hour.\nQuestion: What is the speed of the wind?",&reply)&&
        reply.resolved&&reply.text&&chat_equal(reply.text,"20 kilometers per hour")&&reply.decision_actions&&!reply.web_searches;
    if(!ok)fprintf(stderr,"FAIL ordinary speed: %s\n",reply.text?reply.text:"<none>");
    md_chat_reply_free(&reply);md_chat_close(chat);return ok;
}
int main(void){
    Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 1;
    size_t n=sizeof cases/sizeof*cases,pass=0;
    for(size_t j=0;j<n;j++)if(run(&k,cases+j))pass++;
    n++;if(ordinary_speed())pass++;
    kb_close(&k);printf("HDS lexical and request projection %zu/%zu\n",pass,n);return pass==n?0:1;
}
