/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_next_discourse_dialogue(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct {const char*b,*q,*v;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const Case cases[]={
        {"Mara said, \"The gate is open.\"","Who said \"The gate is open\"?","Mara"},
        {"Mara said, \"The gate is open.\"","What did Mara say?","The gate is open."},
        {"Mara said, \"The gate is open.\"","Who said the words \"gate is open\"?","Mara"},
        {"Mara said, \"The gate is open.\"","Who said \"gate is open\"?",NULL},
        {"Mara said to Neri, \"The gate is open.\"","What did Mara say to Neri?","The gate is open."},
        {"Mara said to Neri, \"The gate is open.\"","Who did Mara say \"The gate is open\" to?","Neri"},
        {"Mara said to Neri, \"The gate is open.\"","What did Mara say to Jules?",NULL},
        {"Mara asked Neri, \"Where is the key?\"","What did Mara ask Neri?","Where is the key?"},
        {"Mara asked Neri, \"Where is the key?\"","Who asked \"Where is the key\"?","Mara"},
        {"Mara asked Neri, \"Where is the key?\"","Who did Mara ask?","Neri"},
        {"\"Where is the key?\" asked Mara.","Who asked \"Where is the key\"?","Mara"},
        {"\"The gate is open,\" replied Neri to Mara.","What did Neri reply to Mara?","The gate is open"},
        {"\"The gate is open,\" Neri replied softly to Mara.","Who did Neri reply to?","Mara"},
        {"Mara replied to Neri, “The gate is open.”","What was Mara's reply?","The gate is open."},
        {"Mara remarked, “The weather is pleasant.”","Who remarked “The weather is pleasant”?","Mara"},
        {"Mara whispered to Neri, ‘The baby is asleep.’","What did Mara whisper to Neri?","The baby is asleep."},
        {"Mara said, \"The gate is open.\" Neri said, \"The key is missing.\"","Who said \"The key is missing\"?","Neri"},
        {"Mara said, \"The gate is open.\" Neri said, \"The gate is open.\"","Who said \"The gate is open\"?",NULL},
        {"Mara may say, \"The gate is open.\"","Who said \"The gate is open\"?",NULL},
        {"Mara did not say, \"The gate is open.\"","Who said \"The gate is open\"?",NULL},
        {"Mara claimed Neri said, \"The gate is open.\"","Who said \"The gate is open\"?",NULL},
        {"\"The gate is open.\"","Who said \"The gate is open\"?",NULL},
        {"Mara said, \"The gate is open.\"","Was the gate open?",NULL},
        {"Mara told Neri that the gate was open.","What did Mara tell Neri?","the gate was open"},
        {"Mara told Neri that the gate might be open.","What did Mara tell Neri?","the gate might be open"},
        {"Mara told Neri that the gate was open.","Who told Neri that the gate was open?","Mara"},
        {"Mara told Neri that the gate was open.","Who did Mara tell?","Neri"},
        {"Mara asked Neri where the key was.","What did Mara ask Neri?","where the key was"},
        {"Mara asked whether the key was missing.","What did Mara ask?","whether the key was missing"},
        {"Mara asked Neri to close the gate.","What did Mara ask Neri to do?","to close the gate"},
        {"Mara asked Neri where the gate was.","What did Mara ask Neri to do?",NULL},
        {"Mara replied to Neri that the gate was open.","What did Mara reply to Neri?","the gate was open"},
        {"Mara replied to Neri that the gate was not open.","What did Mara reply to Neri?","the gate was not open"},
        {"Mara replied that the gate was open.","What was Mara's reply?","the gate was open"},
        {"Mara promised Neri to repair the gate.","What did Mara promise Neri?","to repair the gate"},
        {"Mara warned Neri that the road was slippery.","Who warned Neri that the road was slippery?","Mara"},
        {"Mara told Neri about the flooded road.","What did Mara tell Neri?","about the flooded road"},
        {"Mara said that the gate was open.","What did Mara say about the gate?","the gate was open"},
        {"Mara said that the gate was open.","What did Mara say about the bridge?",NULL},
        {"Mara said that the gate was open.","What did Mara tell Neri?",NULL},
        {"Mara said that the gate was open.","What does Mara say?",NULL},
        {"Mara says that the gate is open.","What does Mara say?","the gate is open"},
        {"Mara told Neri that the gate was open. Mara told Neri that the gate was closed.","What did Mara tell Neri?",NULL},
        {"Mara did not tell Neri that the gate was open.","What did Mara tell Neri?",NULL},
        {"Mara might tell Neri that the gate is open.","What did Mara tell Neri?",NULL},
        {"Mara asked Neri whether the road was safe.","Was the road safe?",NULL},
        {"Mara: The gate is open.\nNeri: Where is the key?","Who said \"The gate is open\"?","Mara"},
        {"Mara: The gate is open.\nNeri: Where is the key?","What did Neri ask?","Where is the key?"},
        {"Mara: The gate is open.\nNeri: Where is the key?","Who did Neri ask?",NULL},
        {"Mara (to Neri): The gate is open.","What did Mara say to Neri?","The gate is open."},
        {"Mara (to Neri): The gate is open.","Who did Mara say \"The gate is open\" to?","Neri"},
        {"Mara: \"The gate is open.\"","Who said \"The gate is open\"?","Mara"},
        {"Title: The Gate\nSummary: An open gate.","Who said \"An open gate\"?",NULL},
        {"Mara: The gate is open.","Who said \"The gate is open\"?",NULL},
        {"Mara: The gate is open.\nNeri: The gate is open.","Who said \"The gate is open\"?",NULL},
        {"Mara: The gate is open.\nNeri: The key is missing.","What did Mara reply?",NULL},
        {"Mara to Neri: Where is the key?\nNeri to Mara: The key is in the hall.","Who asked \"Where is the key\"?","Mara"}
    };
    size_t pass=0;
    for(size_t j=0;j<sizeof cases/sizeof *cases;j++){
        const Case*c=cases+j;Evidence e={0};bool p=false;
        bool ok=reading_next_discourse_dialogue(&k,c->b,NULL,c->q,&e,&p);
        bool good=ok&&!p&&(!c->v?!e.n:e.n==1&&chat_equal(e.e[0].value,c->v)&&e.e[0].document&&strstr(c->b,e.e[0].document));
        if(good)pass++;
        printf("%s %zu <%s> => <%s>, expected <%s>\n",good?"OK":"FAIL",j+1,c->q,e.n?e.e[0].value:"",c->v?c->v:"");
        evidence_free(&e);
    }
    kb_close(&k);printf("%zu/%zu dialogue fixtures passed\n",pass,sizeof cases/sizeof *cases);
    return pass==sizeof cases/sizeof *cases?0:1;
}
