/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <assert.h>

typedef struct {const char*body,*question,*answer;const char*proof1,*proof2;} Case;
static size_t checks,passed;
static void check(bool ok,const char*msg){checks++;passed+=ok;if(!ok)fprintf(stderr,"FAIL %s\n",msg);}
static void run(const Knowledge*k,const Case*c,bool times){
    HmGraph g={.body=c->body};DocGraph*doc=NULL;Evidence e={0};bool polar=false;
    bool observed=times?hm_observe_time(k,c->body,&g):
        doc_graph_build(k,c->body,&doc)&&hm_observe_docgraph(doc,&g);
    check(observed,c->body);
    bool ok=observed&&(times?hm_time_project(k,&g,c->question,&e,&polar):hm_quantity_surface_project(k,&g,c->question,&e,&polar));
    bool wantpolar=c->answer&&(!strcmp(c->answer,"一致")||!strcmp(c->answer,"反証"));
    bool match=ok&&(c->answer?e.n==1&&polar==wantpolar&&hm_same(e.e[0].value,c->answer)&&
        hm_source_valid(c->body,e.e[0].document)&&(!c->proof1||strstr(e.e[0].document,c->proof1))&&
        (!c->proof2||strstr(e.e[0].document,c->proof2)):!e.n&&!polar);
    if(!match)fprintf(stderr,"  expected %s, got %s (%zu, polar=%d)\n",c->answer?c->answer:"unresolved",e.n?e.e[0].value:"unresolved",e.n,polar);
    check(match,c->question);evidence_free(&e);hm_graph_free(&g);doc_graph_free(doc);
}
static void public_entry(const Case*c,size_t n){
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*chat=md_chat_open(&cfg);assert(chat);
    for(size_t j=0;j<n;j++){
        ChatBuf input={0};MdChatReply reply={0};
        bool ok=cb_fmt(&input,"Passage: %s\nQuestion: %s",c[j].body,c[j].question)&&md_chat_turn(chat,input.s,&reply);
        check(ok&&reply.resolved&&reply.text&&chat_equal(reply.text,c[j].answer)&&reply.decision_actions&&!reply.web_searches,c[j].question);
        bool proof=false;
        for(size_t a=0;a<chat->reading_index.accepted.n;a++){
            const ResultItem*v=chat->reading_index.accepted.items+a;
            if(v->kind==RESULT_SOURCE_ANSWER&&v->document&&hm_source_valid(c[j].body,v->document)&&
               (!c[j].proof1||strstr(v->document,c[j].proof1))&&(!c[j].proof2||strstr(v->document,c[j].proof2)))proof=true;
        }
        check(proof,c[j].body);md_chat_reply_free(&reply);free(input.s);
    }
    md_chat_close(chat);
}
#define Q "Mara had six chairs. Vera had four chairs. Lena had three chairs. Neri had no chairs."
#define R "Mara had at least six chairs. Vera had at most four chairs."
#define D "Mara opened the shop in 1992. Vera opened the shop in 1997."
#define B "Mara was born on May 5, 1980. Mara graduated on May 4, 2001."
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const Case quantity[]={
        {Q,"What was the ratio of chairs Mara had to chairs Vera had?","3:2","Mara had six","Vera had four"},
        {Q,"What was the ratio of chairs Vera had to chairs Mara had?","2:3","Mara had six","Vera had four"},
        {Q,"What was the ratio of chairs Neri had to chairs Vera had?","0:1","Neri had no","Vera had four"},
        {Q,"What was the ratio of chairs Vera had to chairs Neri had?",NULL,NULL,NULL},
        {Q,"How many times as many chairs did Mara have as Lena?","2","Mara had six","Lena had three"},
        {Q,"How many times as many chairs did Mara have as Vera?","1.5","Mara had six","Vera had four"},
        {Q,"How many times as many chairs did Vera have as Mara?","2/3","Mara had six","Vera had four"},
        {Q,"How many times as many chairs did Neri have as Vera?","0","Neri had no","Vera had four"},
        {Q,"How many times as many chairs did Mara have as Neri?",NULL,NULL,NULL},
        {Q,"Did Mara have more chairs than Vera?","一致","Mara had six","Vera had four"},
        {Q,"Did Vera have more chairs than Mara?","反証","Mara had six","Vera had four"},
        {Q,"Did Vera have fewer chairs than Mara?","一致","Mara had six","Vera had four"},
        {Q,"Did Mara have fewer chairs than Vera?","反証","Mara had six","Vera had four"},
        {Q,"Did Mara have twice as many chairs as Lena?","一致","Mara had six","Lena had three"},
        {Q,"Did Mara have twice as many chairs as Vera?","反証","Mara had six","Vera had four"},
        {Q,"Did Lena have half as many chairs as Mara?","一致","Mara had six","Lena had three"},
        {Q,"Did Lena have half as many chairs as Vera?","反証","Lena had three","Vera had four"},
        {Q,"Did Mara have two times as many chairs as Lena?","一致","Mara had six","Lena had three"},
        {Q,"Did Mara have three times as many chairs as Lena?","反証","Mara had six","Lena had three"},
        {Q,"How many chairs did Mara and Vera have altogether?","10","Mara had six","Vera had four"},
        {Q,"How many chairs did Mara and Vera have combined?","10","Mara had six","Vera had four"},
        {Q,"How many chairs did Mara and Vera and Lena have together?","13","Mara had six","Lena had three"},
        {R,"Did Mara have more chairs than Vera?","一致","at least six","at most four"},
        {R,"Did Vera have more chairs than Mara?","反証","at least six","at most four"},
        {R,"Did Mara have twice as many chairs as Vera?",NULL,NULL,NULL},
        {R,"What was the ratio of chairs Mara had to chairs Vera had?",NULL,NULL,NULL},
        {"Mara had at least nine chairs. Vera had at most four chairs.","Did Mara have twice as many chairs as Vera?","反証","at least nine","at most four"},
        {"Mara had four chairs. Vera had four chairs.","Did Mara have more chairs than Vera?","反証",NULL,NULL},
        {"Mara had four chairs. Vera had four chairs.","Did Mara have fewer chairs than Vera?","反証",NULL,NULL},
        {"Mara had six chairs. Vera had four lamps.","Did Mara have more chairs than Vera?",NULL,NULL,NULL},
        {"Mara had six chairs. Vera has four chairs.","Did Mara have more chairs than Vera?",NULL,NULL,NULL},
        {"Mara had six chairs. Vera bought four chairs.","Did Mara have more chairs than Vera?",NULL,NULL,NULL},
        {"Mara had six chairs. Mara had seven chairs. Vera had four chairs.","Did Mara have more chairs than Vera?",NULL,NULL,NULL},
        {"Mara had six chairs in London. Vera had four chairs in Paris.","Did Mara have more chairs than Vera?",NULL,NULL,NULL},
        {"Mara had six chairs. If Vera arrived, Vera had four chairs.","Did Mara have more chairs than Vera?",NULL,NULL,NULL}
    };
    const Case time[]={
        {"Mara worked for two hours.","How many minutes did Mara work?","120",NULL,NULL},
        {"Mara worked for thirty minutes.","How many seconds did Mara work?","1800",NULL,NULL},
        {"Mara worked for two weeks.","How many days did Mara work?","14",NULL,NULL},
        {"Mara worked for three days.","How many hours did Mara work?","72",NULL,NULL},
        {"Mara worked for two years.","How many months did Mara work?","24",NULL,NULL},
        {"Mara worked for eighteen months.","How many years did Mara work?","1.5",NULL,NULL},
        {"Mara worked for a month.","How many days did Mara work?",NULL,NULL,NULL},
        {"Mara worked for one month.","How many days did Mara work?",NULL,NULL,NULL},
        {"Mara worked for two months.","How many weeks did Mara work?",NULL,NULL,NULL},
        {"Mara worked for one year.","How many days did Mara work?",NULL,NULL,NULL},
        {"In 1992, Mara opened the shop.","What year did Mara open the shop?","1992",NULL,NULL},
        {"On May 3, 1992, Mara opened the shop.","When did Mara open the shop?","May 3, 1992",NULL,NULL},
        {"Mara opened the shop in 1992 and Vera opened the shop in 1997.","What year did Mara open the shop?","1992",NULL,NULL},
        {"Mara opened the shop in 1992 and Vera opened the shop in 1997.","What year did Vera open the shop?","1997",NULL,NULL},
        {"Mara opened the shop in 1992 and closed the shop in 1997.","What year did Mara close the shop?","1997",NULL,NULL},
        {"Mara opened the shop in 1992 and then closed the shop in 1997.","What year did Mara close the shop?","1997",NULL,NULL},
        {"Mara opened the shop in 1992 and perhaps closed the shop in 1997.","What year did Mara close the shop?",NULL,NULL,NULL},
        {D,"How many years elapsed between Mara opened the shop and Vera opened the shop?","5","Mara opened","Vera opened"},
        {D,"How many years passed between Mara opening the shop and Vera opening the shop?","5","Mara opened","Vera opened"},
        {D,"How long between Mara opening the shop and Vera opening the shop?","5 years","Mara opened","Vera opened"},
        {D,"How many years after Mara opened the shop did Vera open the shop?","5","Mara opened","Vera opened"},
        {D,"How many years before Vera opened the shop did Mara open the shop?","5","Mara opened","Vera opened"},
        {D,"How many years after Vera opened the shop did Mara open the shop?",NULL,NULL,NULL},
        {D,"How many years before Mara opened the shop did Vera open the shop?",NULL,NULL,NULL},
        {D,"How many days passed between Mara opening the shop and Vera opening the shop?",NULL,NULL,NULL},
        {D,"How many years after Mara opened the shop did Lena open the shop?",NULL,NULL,NULL},
        {B,"How old was Mara when Mara graduated?","20","Mara was born","Mara graduated"},
        {B,"How old was Mara when she graduated?","20","Mara was born","Mara graduated"},
        {"Mara was born on May 5, 1980. Vera graduated on May 4, 2001.","How old was Mara when Vera graduated?",NULL,NULL,NULL},
        {"Mara was born in 1980. Mara graduated in 2001.","How old was Mara when Mara graduated?",NULL,NULL,NULL},
        {"Mara was born in 1980. Vera was born in 1990.","Who was born earlier, Mara or Vera?","Mara","Mara was born","Vera was born"},
        {"Mara was born in 1980. Vera was born in 1990.","Who was born later, Mara or Vera?","Vera","Mara was born","Vera was born"},
        {"Mara was born in 1980. Vera was born in 1980.","Who was born earlier, Mara or Vera?",NULL,NULL,NULL},
        {"Mara was born in 1980. Vera was born in 1990. Vera was born in 1991.","Who was born later, Mara or Vera?",NULL,NULL,NULL},
        {"Mara opened the shop on February 28, 2020. Vera opened the shop on March 1, 2020.","How many days after Mara opened the shop did Vera open the shop?","2","February 28","March 1"},
        {"Mara opened the shop on February 28, 2021. Vera opened the shop on March 1, 2021.","How many days after Mara opened the shop did Vera open the shop?","1","February 28","March 1"},
        {"Mara opened the shop in 1992. Vera opened the school in 1997.","How many years after Mara opened the shop did Vera open the shop?",NULL,NULL,NULL},
        {"Mara opened the shop in 1992. If Vera arrived, Vera opened the shop in 1997.","How many years after Mara opened the shop did Vera open the shop?",NULL,NULL,NULL}
    };
    for(size_t j=0;j<sizeof quantity/sizeof*quantity;j++)run(&k,quantity+j,false);
    for(size_t j=0;j<sizeof time/sizeof*time;j++)run(&k,time+j,true);
    const Case public_cases[]={
        {Q,"What was the ratio of chairs Mara had to chairs Vera had?","3:2","Mara had six","Vera had four"},
        {Q,"How many times as many chairs did Mara have as Vera?","1.5","Mara had six","Vera had four"},
        {Q,"Did Mara have more chairs than Vera?","Yes","Mara had six","Vera had four"},
        {Q,"Did Mara have twice as many chairs as Vera?","No","Mara had six","Vera had four"},
        {Q,"How many chairs did Mara and Vera have altogether?","10","Mara had six","Vera had four"},
        {"Mara worked for two hours.","How many minutes did Mara work?","120","two hours",NULL},
        {"In 1992, Mara opened the shop.","What year did Mara open the shop?","1992","In 1992",NULL},
        {"Mara opened the shop in 1992 and closed the shop in 1997.","What year did Mara close the shop?","1997","closed the shop",NULL},
        {D,"How many years after Mara opened the shop did Vera open the shop?","5","Mara opened","Vera opened"},
        {B,"How old was Mara when she graduated?","20","Mara was born","Mara graduated"},
        {"Mara was born in 1980. Vera was born in 1990.","Who was born earlier, Mara or Vera?","Mara","Mara was born","Vera was born"}
    };
    public_entry(public_cases,sizeof public_cases/sizeof*public_cases);
    kb_close(&k);
    printf("HDS quantity/calendar capability growth %zu/%zu\n",passed,checks);
    return checks==passed?0:1;
}
