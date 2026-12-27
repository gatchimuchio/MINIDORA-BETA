/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <stdio.h>
typedef struct{const char*body,*question,*answer,*proof;} Case;
static const Case cases[]={
 {"The article discusses tidal energy. It mentions dams and turbines.","What is the article about?","tidal energy","discusses tidal energy"},
 {"The passage focuses on coastal erosion. It describes two experiments.","What is the passage about?","coastal erosion","focuses on"},
 {"The report describes how workers repair a railway. Workers fix the rails every day.","What is the report about?","how workers repair a railway","describes how workers repair a railway"},
 {"The text is an explanation of how tides work. It describes the sea.","What is the text about?","how tides work","explanation of"},
 {"The article examines coral growth.","What is the article mainly about?","coral growth","examines coral growth"},
 {"The report outlines changes in water quality.","What does the report describe?","changes in water quality","outlines changes"},
 {"The article reports on local bird migration.","What does the article focus on?","local bird migration","reports on"},
 {"Theme: cooperation through adversity\nThe villagers build a bridge.","What is the main theme of the story?","cooperation through adversity","Theme:"},
 {"The report is not about fish. The report is about pollution.","What is the report about?","pollution","report is about pollution"},
 {"The report is about fish. The report is not about fish.","What is the report about?",NULL,NULL},
 {"The story is about fish. The story is about pollution.","What is the story about?",NULL,NULL},
 {"The report focuses on fish. The report does not focus on fish.","What is the report about?",NULL,NULL},
 {"The writer claims the article is about eagles.","What is the article about?",NULL,NULL},
 {"If the report concerns soil, the results are useful.","What is the report about?",NULL,NULL},
 {"The report might discuss coral growth.","What is the report about?",NULL,NULL},
 {"The novel discusses storms.","What is the report about?",NULL,NULL},
 {"The report describes a river.","Who wrote the report?",NULL,NULL},
 {"The main character is a young fox called Luma. Luma travels through the forest.","Who is the main character?","Luma","young fox called Luma"},
 {"The three main characters are Rhea, Ada, and Pia.","Who are the three main characters?","Rhea, Ada, and Pia","three main characters"},
 {"The story has two main characters: Rhea and Omar.","Who are the main characters in the story?","Rhea and Omar","two main characters"},
 {"Main characters: Rhea and Omar. The story takes place on an island.","Who are the main characters in the story?","Rhea and Omar","Main characters:"},
 {"The protagonists are Ana and Omar.","Who are the protagonists?","Ana and Omar","protagonists"},
 {"The main characters are Rhea and Omar.","Who are the three main characters?",NULL,NULL},
 {"The main characters are Rhea and Omar.","Who are the characters?",NULL,NULL},
 {"The characters are Rhea and Omar.","Who are the main characters?",NULL,NULL},
 {"The two main characters are Rhea or Omar.","Who are the two main characters?",NULL,NULL},
 {"The main characters are Rhea and Omar. The main characters are Ada and Pia.","Who are the main characters?",NULL,NULL},
 {"Main characters: Rhea and Omar. The story takes place on an island.","What does the main character do?",NULL,NULL},
 {"The story begins with a flood. The village is rebuilt. The story ends with a celebration.","What happens at the beginning of the story?","a flood","story begins with"},
 {"The story begins with a flood. The village is rebuilt. The story ends with a celebration.","What happens at the end of the story?","a celebration","story ends with"},
 {"The tale started with the rescue of a boat.","What happened at the beginning of the tale?","the rescue of a boat","tale started with"},
 {"The article ends with a warning.","What happens at the end of the story?",NULL,NULL},
 {"The story begins with a storm. The story begins with a fire.","What happens at the beginning of the story?",NULL,NULL},
 {"The title of the report is Ocean Currents.","What is the title of the report?","Ocean Currents","title of the report"},
 {"The passage is entitled Blue Skies.","What is the title of the passage?","Blue Skies","entitled Blue Skies"},
 {"Title: The Quiet Harbor\nA ship enters the harbor.","What is the title of the passage?","The Quiet Harbor","Title:"},
 {"Title: Blue Skies\nTitle: Gray Seas","What is the title of the passage?",NULL,NULL},
 {"The report is entitled Blue Skies.","What is the title of the novel?",NULL,NULL},
 {"The village was quiet. The village was surrounded by hills. The village had narrow streets.","What was the village like?","The village was quiet. The village was surrounded by hills. The village had narrow streets.","The village had narrow streets."},
 {"The village was quiet. It was surrounded by hills. It had narrow streets.","Describe the village.","The village was quiet. It was surrounded by hills. It had narrow streets.","It had narrow streets."},
 {"Rhea was patient. Rhea was also generous. Omar was loud.","How was Rhea described?","Rhea was patient. Rhea was also generous.","Rhea was also generous."},
 {"Rhea was patient. She was generous. Omar was loud.","What does the passage say about Rhea?","Rhea was patient. She was generous.","She was generous."},
 {"The workshop is large. The workshop has seven windows.","What is the workshop like?","The workshop is large. The workshop has seven windows.","has seven windows"},
 {"The workshop was large. The workshop had seven windows.","Tell me about the workshop.","The workshop was large. The workshop had seven windows.","had seven windows"},
 {"Rhea is also known as Red. Rhea was patient. Red was also generous.","How was Rhea described?","Rhea was patient. Red was also generous.","also known as Red"},
 {"Rhea is also known as Red. Rhea was patient. Red was also generous.","What was Red like?","Rhea was patient. Red was also generous.","also known as Red"},
 {"Rhea is also known as Red. Omar is also known as Red. Rhea was patient. Red was also generous.","What was Rhea like?",NULL,NULL},
 {"Rhea is also known as Red. Rhea was patient. Red may be generous.","What was Rhea like?",NULL,NULL},
 {"The bridge was narrow. The bridge was broad.","What was the bridge like?",NULL,NULL},
 {"The village was quiet. The village has narrow streets.","What was the village like?",NULL,NULL},
 {"A village was quiet. A village had narrow streets.","What was the village like?",NULL,NULL},
 {"Rhea was patient. Omar was loud. She was also generous.","What was Rhea like?",NULL,NULL},
 {"Rhea was near a young woman. She was also generous.","What was Rhea like?",NULL,NULL},
 {"Rhea was patient.\n\nShe was also generous.","What was Rhea like?",NULL,NULL},
 {"Rhea was patient. Rhea was not generous.","What was Rhea like?",NULL,NULL},
 {"Rhea was patient. Rhea was perhaps generous.","What was Rhea like?",NULL,NULL},
 {"The garden was quiet. The garden had narrow paths.","What did the garden contain?",NULL,NULL},
 {"Nora restored the bridge. The restoration saved the village. The villagers celebrated.","What happened in the story?","Nora restored the bridge. The restoration saved the village. The villagers celebrated.","The villagers celebrated."},
 {"Rhea repaired the pump. Omar opened the gate.","What happened in the tale?","Rhea repaired the pump. Omar opened the gate.","Omar opened the gate."},
 {"Rhea repaired the pump. Omar might open the gate.","What happened in the tale?",NULL,NULL},
 {"Rhea repaired the pump. The pump was heavy.","What happened in the tale?",NULL,NULL},
 {"Rhea repaired the pump. Omar opened the gate.","What is the tale about?",NULL,NULL}
};
/* Ordinary fresh passage/question cases use the real decision wrapper.
   Baseline observation independently established wrong, incomplete, or
   unresolved results for several of these before the provider was wired. */
static const size_t public_cases[]={0,1,2,3,17,18,19,20,28,29,38,39,40,41,42,43,44,45,57,58};
static size_t public_tests(size_t*total){
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);size_t pass=0;
    *total+=2*sizeof public_cases/sizeof *public_cases;if(!c)return 0;
    for(size_t i=0;i<sizeof public_cases/sizeof *public_cases;i++){
        const Case*f=cases+public_cases[i];ChatBuf b={0};MdChatReply r={0};
        bool ok=cb_fmt(&b,"Passage: %s\nQuestion: %s",f->body,f->question)&&md_chat_turn(c,b.s,&r);
        bool value=ok&&r.resolved&&r.decision_actions&&!r.web_searches&&f->answer&&chat_equal(r.text,f->answer);
        bool proof=false;
        for(size_t j=0;j<c->reading_index.accepted.n;j++){
            const ResultItem*x=c->reading_index.accepted.items+j;
            if(x->kind==RESULT_SOURCE_ANSWER&&x->document&&hm_source_valid(f->body,x->document)&&strstr(x->document,f->proof))proof=true;
        }
        if(!value||!proof)fprintf(stderr,"document public %zu: %s -> [%s] expected [%s], proof=%d\n",public_cases[i]+1,f->question,r.text?r.text:"",f->answer?f->answer:"",proof);
        pass+=value+proof;md_chat_reply_free(&r);free(b.s);
    }
    md_chat_close(c);return pass;
}
int main(void){
    Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
    size_t pass=0,total=0;
    for(size_t i=0;i<sizeof cases/sizeof *cases;i++){
        const Case*c=cases+i;HmGraph g={.body=c->body};Evidence e={0};bool p=false;
        bool ok=hm_document_meaning_project(&k,&g,c->question,&e,&p);
        bool value=ok&&!p&&(c->answer?e.n==1&&chat_equal(e.e[0].value,c->answer):e.n==0);
        bool proof=ok&&(c->answer?e.n==1&&hm_source_valid(c->body,e.e[0].document)&&strstr(e.e[0].document,c->proof)&&chat_equal(e.e[0].version,"hds-document-meaning-v2"):e.n==0);
        if(!value||!proof)fprintf(stderr,"document meaning %zu: %s // %s -> [%s] expected [%s], proof=%d\n",i+1,c->body,c->question,e.n?e.e[0].value:"",c->answer?c->answer:"",proof);
        pass+=value+proof;total+=2;evidence_free(&e);
    }
    kb_close(&k);pass+=public_tests(&total);
    printf("document meaning: %zu/%zu assertions\n",pass,total);return pass==total?0:1;
}
