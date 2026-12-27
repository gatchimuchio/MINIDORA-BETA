/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <assert.h>
static size_t checks,passed;
#define CHECK(X) do{checks++;if(X)passed++;else fprintf(stderr,"FAIL logic structural line %d: %s\n",__LINE__,#X);}while(0)
static HmFrame F(char *actor,char *obj,char *proof){
    HmFrame f={0};f.predicate="be";f.role[HM_SUBJECT]=actor;f.role[HM_OBJECT]=obj;f.source=proof;
    f.scope=HM_ASSERT;f.relation=HM_PREDICATE;f.tense=HM_PRESENT;return f;
}
static void add(HmGraph *g,HmFrame f){assert(hm_graph_add(g,&f));}
static void test(const Knowledge *k,HmGraph *g,const char *q,const char *expect,const char *must){
    Evidence e={0};bool polar=false;
    CHECK(hm_logic_project(k,g,q,&e,&polar));
    bool ok=expect?e.n==1&&polar&&hm_same(e.e[0].value,expect)&&
        hm_source_valid(g->body,e.e[0].document)&&(!must||strstr(e.e[0].document,must)):e.n==0;
    checks++;if(ok)passed++;else fprintf(stderr,"FAIL %s expected %s got %s\n",q,
                             expect?expect:"<abstain>",e.n?e.e[0].value:"<abstain>");
    evidence_free(&e);
}
static void universal(const Knowledge *k){
    const char *body="All blicks are birds. Every bird is an animal. No birds are reptiles. Some blicks are singers. Only artists are painters. Neri is a blick. Vera is not a bird. Each painter is a person. Some cats are not swimmers. All swimmers are not painters. If Mira arrives, all dogs are birds. Lira was a blick. Lira is a singer. Neri is not an animal. Some birds are not animals.";
    HmGraph g={.body=body};
    add(&g,F("All blicks","birds","All blicks are birds."));
    add(&g,F("Every bird","an animal","Every bird is an animal."));
    HmFrame f=F("No","are reptiles","No birds are reptiles.");f.predicate="bird";add(&g,f);
    add(&g,F("Some blicks","singers","Some blicks are singers."));
    add(&g,F("Only artists","painters","Only artists are painters."));
    add(&g,F("Neri","a blick","Neri is a blick."));
    f=F("Vera","a bird","Vera is not a bird.");f.negative=true;add(&g,f);
    add(&g,F("Each painter","a person","Each painter is a person."));
    f=F("Some cats","swimmers","Some cats are not swimmers.");f.negative=true;add(&g,f);
    f=F("All swimmers","painters","All swimmers are not painters.");f.negative=true;add(&g,f);
    f=F("All dogs","birds","If Mira arrives, all dogs are birds.");f.scope=HM_CONDITION;add(&g,f);
    f=F("Lira","a blick","Lira was a blick.");f.tense=HM_PAST;add(&g,f);
    test(k,&g,"Are all blicks animals?","一致","Every bird is an animal.");
    test(k,&g,"Are no blicks reptiles?","一致","No birds are reptiles.");
    test(k,&g,"Are some blicks reptiles?","反証","No birds are reptiles.");
    test(k,&g,"Is Neri an animal?","一致","Neri is a blick.");
    test(k,&g,"Is Neri a reptile?","反証","No birds are reptiles.");
    test(k,&g,"Is Vera a blick?","反証","Vera is not a bird.");
    test(k,&g,"Is Vera not a blick?","一致","Vera is not a bird.");
    test(k,&g,"Are some birds singers?","一致","Some blicks are singers.");
    test(k,&g,"Are all painters artists?","一致","Only artists are painters.");
    test(k,&g,"Are all artists painters?",NULL,NULL);
    test(k,&g,"Are some painters persons?",NULL,NULL); /* inclusion has no existential witness */
    test(k,&g,"Are some cats not swimmers?","一致","Some cats are not swimmers.");
    test(k,&g,"Are all cats swimmers?","反証","Some cats are not swimmers.");
    test(k,&g,"Are no cats swimmers?",NULL,NULL); /* some-not does not prove no */
    test(k,&g,"Are no swimmers painters?","一致","All swimmers are not painters.");
    test(k,&g,"Are all dogs birds?",NULL,NULL);
    test(k,&g,"Is Lira a blick?",NULL,NULL);
    test(k,&g,"Was Lira a blick?","一致","Lira was a blick.");
    test(k,&g,"Is Lira a singer?",NULL,NULL); /* literal body text absent from graph */
    f=F("Neri","an animal","Neri is not an animal.");f.negative=true;add(&g,f);
    test(k,&g,"Is Neri an animal?",NULL,NULL);
    test(k,&g,"Are all blicks animals?",NULL,NULL);
    f=F("Some birds","animals","Some birds are not animals.");f.negative=true;add(&g,f);
    test(k,&g,"Are all birds animals?",NULL,NULL); /* explicit inconsistent witness preserved */
    hm_graph_free(&g);
}
static void finite(const Knowledge *k){
    const char *body="There are exactly three members, Ada, Neri, and Vera. Ada is a painter. Neri is a painter. Vera is a painter. Ada is not a swimmer. Neri is not a swimmer. Vera is not a swimmer. Cora is a member. There are three guests, Galen and Lira. Galen is a doctor. Lira is a doctor. There are two pilots, Galen and Galen. There are two students, Galen and Lira. Galen is not a singer.";
    HmGraph g={.body=body};
    add(&g,F("There","exactly three members, Ada, Neri, and Vera","There are exactly three members, Ada, Neri, and Vera."));
    add(&g,F("Ada","a painter","Ada is a painter."));add(&g,F("Neri","a painter","Neri is a painter."));
    test(k,&g,"Are all members painters?",NULL,NULL); /* Vera still unknown */
    add(&g,F("Vera","a painter","Vera is a painter."));
    test(k,&g,"Are all members painters?","一致","There are exactly three members");
    test(k,&g,"Are some members painters?","一致","Ada is a painter.");
    test(k,&g,"Is Neri a member?","一致","There are exactly three members");
    HmFrame f=F("Ada","a swimmer","Ada is not a swimmer.");f.negative=true;add(&g,f);
    test(k,&g,"Are all members swimmers?","反証","Ada is not a swimmer.");
    test(k,&g,"Are no members swimmers?",NULL,NULL);
    f=F("Neri","a swimmer","Neri is not a swimmer.");f.negative=true;add(&g,f);
    f=F("Vera","a swimmer","Vera is not a swimmer.");f.negative=true;add(&g,f);
    test(k,&g,"Are no members swimmers?","一致","Vera is not a swimmer.");
    test(k,&g,"Are some members swimmers?","反証","Neri is not a swimmer.");
    add(&g,F("Cora","a member","Cora is a member."));
    test(k,&g,"Are all members painters?",NULL,NULL); /* fourth explicitly observed member */
    test(k,&g,"Are no members swimmers?",NULL,NULL);
    add(&g,F("There","three guests, Galen and Lira","There are three guests, Galen and Lira."));
    add(&g,F("Galen","a doctor","Galen is a doctor."));add(&g,F("Lira","a doctor","Lira is a doctor."));
    test(k,&g,"Are all guests doctors?",NULL,NULL); /* incomplete list */
    add(&g,F("There","two pilots, Galen and Galen","There are two pilots, Galen and Galen."));
    test(k,&g,"Are all pilots doctors?",NULL,NULL); /* duplicated identity */
    add(&g,F("There","two students, Galen and Lira","There are two students, Galen and Lira."));
    test(k,&g,"Are all students doctors?","一致","There are two students");
    f=F("Galen","a singer","Galen is not a singer.");f.negative=true;add(&g,f);
    test(k,&g,"Are some students not singers?","一致","Galen is not a singer.");
    hm_graph_free(&g);
}
static void parser(const Knowledge *k){
    const char *body="All blicks are birds. Every bird is an animal. No birds are reptiles. Some birds are not swimmers. Neri is a blick. There are three members, Ada, Neri, and Vera. Ada is a painter. Neri is a painter. Vera is a painter.";
    DocGraph *doc=NULL;CHECK(doc_graph_build(k,body,&doc));
    HmGraph g={.body=body};CHECK(hm_observe_docgraph(doc,&g));
    test(k,&g,"Are all blicks animals?","一致","Every bird is an animal");
    test(k,&g,"Are no blicks reptiles?","一致","No birds are reptiles");
    test(k,&g,"Are some birds not swimmers?","一致","Some birds are not swimmers");
    test(k,&g,"Is Neri a reptile?","反証","No birds are reptiles");
    test(k,&g,"Are all members painters?","一致","There are three members");
    hm_graph_free(&g);doc_graph_free(doc);
}
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    universal(&k);finite(&k);parser(&k);kb_close(&k);
    printf("HDS logic structural %zu/%zu\n",passed,checks);return checks==passed?0:1;
}
