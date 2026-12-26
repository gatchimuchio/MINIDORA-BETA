/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_exp_repair.h"
#include <assert.h>
typedef bool (*Provider)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_query_repair(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_query_lexical(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_source_view(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_typography(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{Provider fn;const char*b,*q,*v;bool polar;} T;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const T cases[]={
        {reading_exp_query_repair,"Nora was tired.","According to the passage, was Nora tired?","一致",true},
        {reading_exp_query_repair,"Nora was tired.","Based on the text, was Nora tired?","一致",true},
        {reading_exp_query_repair,"Nora was tired.","Was Nora tired in the story?","一致",true},
        {reading_exp_query_repair,"Nora was tired.","And was Nora tired?","一致",true},
        {reading_exp_query_repair,"Nora was tired.","According to the passage, was Mira tired?",NULL,false},
        {reading_exp_query_repair,"Nora was tired. Nora was not tired.","According to the passage, was Nora tired?",NULL,false},
        {reading_exp_query_repair,"Nora was tired.","According to the second paragraph, was Nora tired?",NULL,false},
        {reading_exp_query_repair,"Nora was tired.","According to the passage, was she tired?",NULL,false},
        {reading_exp_source_view,"Nora bought a lantern.","What did Nora buy?","lantern",false},
        {reading_exp_source_view,"Nora bought a lantern. Nora repaired a lock.","What did Nora repair?","lock",false},
        {reading_exp_source_view,"Nora was tired.","Was Nora tired?","一致",true},
        {reading_exp_source_view,"Nora was not tired.","Was Nora tired?","反証",true},
        {reading_exp_source_view,"Nora was tired. Nora was not tired.","Was Nora tired?",NULL,false},
        {reading_exp_source_view,"Nora bought a lantern. Nora bought a radio.","What did Nora buy?",NULL,false},
        {reading_exp_source_view,"Nora bought a lantern. Mira bought a radio.","What did Nora buy?","lantern",false},
        {reading_exp_source_view,"If Nora bought a lantern, she smiled.","What did Nora buy?",NULL,false},
        {reading_exp_source_view,"\"Nora bought a lantern. Nora bought a radio. Nora is happy.\"","What did Nora buy?",NULL,false},
        {reading_exp_source_view,"Nora bought a lantern.","What did she buy?",NULL,false},
        {reading_exp_source_view,"Nora bought a lantern. She bought a radio.","What did Nora buy?",NULL,false},
        {reading_exp_source_view,"'Nora bought a lantern. Nora bought a radio. Nora is happy.'","What did Nora buy?",NULL,false},
        {reading_exp_source_view,"Nora bought two lamps.","How many lamps did Nora buy?",NULL,false},
        {reading_exp_source_view,"Nora bought a radio.","What did Nora buy in the first paragraph?",NULL,false},
        {reading_exp_typography,"Nora was\xc2\xa0" "tired.","Was Nora tired?","一致",true},
        {reading_exp_typography,"Nora was\t" "tired.","Was Nora tired?","一致",true},
        {reading_exp_typography,"Nora was tired.\r\nMira was happy.","Was Mira happy?","一致",true},
        {reading_exp_typography,"Nora was\xc2\xa0" "not tired.","Was Nora tired?","反証",true},
        {reading_exp_typography,"Nora was\xc2\xa0" "tired. Nora was not tired.","Was Nora tired?",NULL,false},
        {reading_exp_typography,"“Nora was tired. Nora bought a lantern. Nora was happy.”","What did Nora buy?",NULL,false},
        {reading_exp_typography,"Nora was tired.","Was Mira tired?",NULL,false},
        {reading_exp_typography,"Nora was tired.","Was Nora tired?",NULL,false},
        {reading_exp_query_lexical,"Nora bought a lantern.","What did Nora purchase?","lantern",false},
        {reading_exp_query_lexical,"Nora bought a lantern.","What did Mira purchase?",NULL,false},
        {reading_exp_query_lexical,"Nora bought a lantern.","Did Nora purchase a lantern?",NULL,false},
        {reading_exp_query_lexical,"Nora bought a lantern.","What did she purchase?",NULL,false}
    };
    size_t pass=0;ReadIndex i={0};i.limited=true;
    for(size_t j=0;j<sizeof cases/sizeof *cases;j++){
        const T*c=cases+j;Evidence e={0};bool p=false;
        bool ok=c->fn(&k,c->b,&i,c->q,&e,&p);
        const char*v=e.n?e.e[0].value:"";
        bool eq=c->v&&e.n&&(chat_equal(v,c->v)||chat_equal(er_surface(v),er_surface(c->v)));
        bool good=ok&&(c->v?eq&&p==c->polar&&reading_raw_proof_valid(c->b,&e):!e.n);
        if(!good)fprintf(stderr,"exp repair %zu %s -> [%s] want [%s]\n",j+1,c->q,v,c->v?c->v:"");
        pass+=good;evidence_free(&e);
    }
    printf("exp repair %zu/%zu\n",pass,sizeof cases/sizeof *cases);
    kb_close(&k);return pass==sizeof cases/sizeof *cases?0:1;
}
