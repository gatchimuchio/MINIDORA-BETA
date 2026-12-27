/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <assert.h>
/* Independently authored ordinary-entry specimens. These are not scorer
   inputs and do not depend on an external reference answer or dataset. */
typedef struct {const char*body,*q,*want,*proof;} Growth;
static const Growth cases[]={
    {"If Ada is tired then Vera is ready. Ada is tired.","Is Vera ready?","Yes","Ada is tired"},
    {"If Ada is tired, Vera is not ready. Ada is tired.","Is Vera ready?","No","Vera is not ready"},
    {"If Ada is tired, Vera is not ready. Ada is tired.","Is Vera not ready?","Yes","Vera is not ready"},
    {"If Ada was tired, Vera was ready. Ada was tired.","Was Vera ready?","Yes","Ada was tired"},
    {"If Ada lifted the lid, Vera opened the box. Ada lifted the lid.","Did Vera open the box?","Yes","Ada lifted the lid"},
    {"If Ada lifted the lid, Vera did not open the box. Ada lifted the lid.","Did Vera open the box?","No","Vera did not open"},
    {"Mira visited the museum at least twice a week. Mira visited the museum at most twice a week.","Did Mira visit the museum exactly twice a week?","Yes","at most twice"},
    {"Mira never visits the museum.","How often does Mira visit the museum?","never","never visits"},
    {"Mira worked between 1990 and 1995.","How long did Mira work?","5 years","1990 and 1995"},
    {"Name: Mira\nAge: 30\nOccupation: pilot","What is Mira's job?","pilot","Occupation: pilot"},
    {"| City | Population | Color |\n| --- | --- | --- |\n| Newtown | 400 | blue |\n| Oldtown | 90 | green |","What is the population of Oldtown?","90","Oldtown | 90"}
};
int main(void){
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);assert(c);size_t pass=0,total=0;
    for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
        const Growth*x=cases+j;ChatBuf input={0};MdChatReply r={0};
        bool ok=cb_fmt(&input,"Passage: %s\nQuestion: %s",x->body,x->q)&&md_chat_turn(c,input.s,&r);
        bool valid=ok&&r.resolved&&r.text&&chat_equal(r.text,x->want)&&r.decision_actions&&!r.web_searches;
        bool proof=false;
        for(size_t a=0;a<c->reading_index.accepted.n;a++){
            const ResultItem*v=c->reading_index.accepted.items+a;
            if(v->kind==RESULT_SOURCE_ANSWER&&v->document&&strstr(v->document,x->proof)&&
               hm_source_valid(x->body,v->document))proof=true;
        }
        total+=2;pass+=valid;pass+=proof;
        if(!valid||!proof)fprintf(stderr,"growth %zu response %s valid=%d proof=%d\n",j,r.text?r.text:"(none)",valid,proof);
        md_chat_reply_free(&r);free(input.s);
    }
    md_chat_close(c);printf("HDS growth ordinary entry and source proof %zu/%zu\n",pass,total);return pass==total?0:1;
}
