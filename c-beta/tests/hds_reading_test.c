/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <assert.h>
static unsigned checks,pass;
#define CHECK(x) do{checks++;if(x)pass++;else fprintf(stderr,"FAIL HDS integrated line %d: %s\n",__LINE__,#x);}while(0)
static void ask(const Knowledge*k,const char*b,ReadIndex*i,EventGraph*ev,const char*q,const char*want,bool polar){
    Evidence e={0};bool p=false,c=false;
    bool ok=hm_reading_query(k,b,i,ev,q,&e,&p,&c);
    bool result=false;
    for(size_t j=0;j<e.n;j++){
        CHECK(hm_source_valid(b,e.e[j].document));
        CHECK(strstr(e.e[j].version,"hds-")!=NULL);
        if(want&&strstr(e.e[j].value,want))result=true;
        if(!want)fprintf(stderr,"unexpected: %s => %s\n",q,e.e[j].value);
    }
    if(want&&!result)fprintf(stderr,"no expected proof for: %s (expected %s; %zu candidates)\n",q,want,e.n);
    CHECK(ok&&(want?result&&p==polar&&!c:e.n==0));
    evidence_free(&e);
}
int main(void){
    Knowledge k={0};CHECK(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const char*b="Galen bought a lantern on Monday. Vera repaired a radio in Berlin.";
    ReadIndex i={0};EventGraph*ev=calloc(1,sizeof*ev);assert(ev);CHECK(reading_index_build(&k,b,&i,ev));
    ask(&k,b,&i,ev,"What did Galen buy?","lantern",false);
    HmGraph*shared=i.meaning;CHECK(shared&&shared->n&&hm_source_valid(b,shared->v[0].source));
    ask(&k,b,&i,ev,"Where did Vera repair a radio?","Berlin",false);
    CHECK(i.meaning==shared);
    Evidence proof={0};CHECK(evidence_add(&proof,"a lantern","fixture","Galen bought a lantern on Monday.","fixture"));
    CHECK(reading_record(&i,"What did Galen buy?","a lantern","a lantern",&proof));
    CHECK(reading_recent(&k,&i,b,"What did Galen buy?","a lantern"));
    evidence_free(&proof);
    ask(&k,b,&i,ev,"When?","Monday",false);
    CHECK(i.meaning==shared);
    ask(&k,b,&i,ev,"Did Vera buy a lantern?",NULL,true);
    reading_index_free(&i);event_graph_free(ev);
    CHECK(i.meaning==NULL);
    b="Mira is the mother of Nora. Nora is the mother of Taro.";
    CHECK(reading_index_build(&k,b,&i,ev));
    ask(&k,b,&i,ev,"Is Mira the grandmother of Taro?","一致",true);
    reading_index_free(&i);event_graph_free(ev);
    b="After Galen closed the gate, Vera repaired the radio.";
    CHECK(reading_index_build(&k,b,&i,ev));
    ask(&k,b,&i,ev,"What happened after Galen closed the gate?","Vera repaired",false);
    ask(&k,b,&i,ev,"What happened before Vera repaired the radio?","Galen closed",false);
    ask(&k,b,&i,ev,"What happened after Vera repaired the radio?",NULL,false);
    reading_index_free(&i);event_graph_free(ev);
    b="Vera left because Galen called.";
    CHECK(reading_index_build(&k,b,&i,ev));
    ask(&k,b,&i,ev,"What happened because Galen called?","Vera left",false);
    reading_index_free(&i);event_graph_free(ev);
    /* An existential grammatical subject must not substitute an earlier
       location for a different explicitly requested location. */
    b="There are seventeen cabinets in the archive.";
    CHECK(reading_index_build(&k,b,&i,ev));
    CHECK(evidence_add(&proof,"17","fixture",b,"fixture"));
    CHECK(reading_record(&i,"How many cabinets are there in the archive?","17","17",&proof));
    CHECK(reading_recent(&k,&i,b,"How many cabinets are there in the archive?","17"));
    evidence_free(&proof);
    ask(&k,b,&i,ev,"How many cabinets are there in the garage?",NULL,false);
    reading_index_free(&i);event_graph_free(ev);free(ev);kb_close(&k);
    printf("HDS integrated source/query/proof %u/%u\n",pass,checks);
    return pass==checks?0:1;
}
