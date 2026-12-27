/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <assert.h>
/* All specimens are independently authored synthetic propositions.
 * Test coordinate operations and proofs, never a benchmark answer list. */
bool hm_lists_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_count_list_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_conjunction_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_composition_project(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
bool hm_retrieval_requests(const Knowledge*,const char*,HmRequests*);
typedef bool(*Operation)(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
typedef struct{Operation op;const char*body,*question,*want,*premise;} Spec;
static const Spec cases[]={
    {hm_lists_project,"Mira bought a bell and a lantern. Mira bought a radio.","Name two things Mira bought.","bell and lantern","Mira bought a bell and a lantern"},
    {hm_lists_project,"Mira bought a bell and a lantern. Vera bought a radio.","Name three things Mira bought.",NULL,NULL},
    {hm_lists_project,"Mira buys a bell and a lantern. Mira bought a radio.","Name two things Mira bought.",NULL,NULL},
    {hm_lists_project,"The ingredients of the soup are salt, beans and rice.","What are the ingredients of the soup?","salt, beans and rice","ingredients of the soup"},
    {hm_lists_project,"The ingredients of the broth are salt and beans. The ingredients of the soup are rice and onions.","What are the ingredients of the soup?","rice and onions","ingredients of the soup"},
    {hm_lists_project,"The ingredients of the soup are salt and rice. The ingredients of the soup are salt and beans.","What are the ingredients of the soup?",NULL,NULL},
    {hm_lists_project,"Mira bought a bell or a lantern.","Name two things Mira bought.",NULL,NULL},
    {hm_lists_project,"Mira might buy a bell and a lantern.","Name two things Mira bought.",NULL,NULL},
    {hm_lists_project,"Mira bought a bell and a lantern. Mira did not buy a radio.","Name two things Mira bought.",NULL,NULL},
    {hm_count_list_project,"Mira bought a bell and a lantern. Mira bought a radio.","How many things did Mira buy?","3","Mira bought a radio"},
    {hm_count_list_project,"Mira bought some bells and a lantern.","How many things did Mira buy?",NULL,NULL},
    {hm_count_list_project,"Mira bought a bell and a lantern. Mira bought a bell and a lantern.","How many things did Mira buy?",NULL,NULL},
    {hm_count_list_project,"Mira bought a bell and a lantern. Vera bought a radio.","How many things did Mira buy?","2",NULL},
    {hm_conjunction_project,"Lena repaired a radio in Berlin on Monday.","Where and when did Lena repair a radio?","Berlin; Monday","Lena repaired a radio in Berlin on Monday"},
    {hm_conjunction_project,"Lena repaired a radio in Berlin on Monday.","When and where did Lena repair a radio?","Monday; Berlin",NULL},
    {hm_conjunction_project,"Lena repaired a radio in Berlin. Lena repaired a radio on Monday.","Where and when did Lena repair a radio?",NULL,NULL},
    {hm_conjunction_project,"Lena repaired a radio in Berlin. Lena repaired a bicycle on Monday.","Where and when did Lena repair a radio?",NULL,NULL},
    {hm_conjunction_project,"Lena repaired a radio in Berlin on Monday. Lena repaired a radio in Rome on Tuesday.","Where and when did Lena repair a radio?",NULL,NULL},
    {hm_conjunction_project,"Lena repaired a radio in Berlin on Monday. Lena did not repair a radio.","Where and when did Lena repair a radio?",NULL,NULL},
    {hm_composition_project,"Neri owns a car and a boat. Vera owns a bicycle. Vera owns a boat.","Who owns a car and a boat?","Neri","Neri owns a car and a boat"},
    {hm_composition_project,"Neri owns a car. Neri owns a boat. Vera owns a bicycle.","Who owns a car and a boat?","Neri","Neri owns a boat"},
    {hm_composition_project,"Neri owns a car. Vera owns a boat.","Who owns a car and a boat?",NULL,NULL},
    {hm_composition_project,"Neri owns a car and a boat. Vera owns a car and a boat.","Who owns a car and a boat?",NULL,NULL},
    {hm_composition_project,"Neri owns a car and a boat. Neri does not own a boat.","Who owns a car and a boat?",NULL,NULL},
    {hm_composition_project,"Neri is tall and kind. Vera is tall.","Who is tall and kind?","Neri","Neri is tall and kind"},
    {hm_composition_project,"The fox is red. The fox is hungry. The lamp is red.","What is red and hungry?","The fox","The fox is hungry"},
    {hm_composition_project,"The narwhal is brown. The narwhal is hungry. The shark is brown and hungry.","Which mammal is brown and hungry?","The narwhal","The narwhal is hungry"},
    {hm_composition_project,"Neri is tall. Vera is kind.","Who is tall and kind?",NULL,NULL},
    {hm_composition_project,"Neri owns a car. Neri owns a boat. Vera owns a boat.","What do Neri and Vera both own?","a boat","Vera owns a boat"},
    {hm_composition_project,"Neri owns a car. Vera owns a boat.","What do Neri and Vera both own?",NULL,NULL},
    {hm_composition_project,"Neri is red. Vera is blue.","What is the difference between Neri and Vera?","Neri: red; Vera: blue","Vera is blue"},
    {hm_composition_project,"Neri is red. Vera is tall.","What is the difference between Neri and Vera?",NULL,NULL},
};
static bool run(const Knowledge*k,const Spec*s){
    DocGraph*d=NULL;HmGraph g={.body=s->body};Evidence e={0};bool p=false;
    bool build=doc_graph_build(k,s->body,&d)&&hm_observe_docgraph(d,&g);
    bool ok=build&&s->op(k,&g,s->question,&e,&p);
    bool good=ok&&!p&&(s->want?e.n==1&&hm_same(e.e[0].value,s->want)&&
        hm_source_valid(s->body,e.e[0].document)&&(!s->premise||strstr(e.e[0].document,s->premise))&&
        strstr(e.e[0].version,"hds-"):!e.n);
    if(!good)fprintf(stderr,"FAIL %s / %s expected %s observed %s\n",s->body,s->question,
        s->want?s->want:"<abstain>",e.n?e.e[0].value:"<abstain>");
    evidence_free(&e);hm_graph_free(&g);doc_graph_free(d);return good;
}
static bool clipped_role(const Knowledge*k){
    const char*b="Mira bought a bell, a lantern and a radio.";HmGraph g={.body=b};
    HmFrame f={0};f.predicate="buy";f.role[HM_SUBJECT]="Mira";f.role[HM_OBJECT]="a bell, a lantern";f.source=(char*)b;
    f.tense=HM_PAST;f.scope=HM_ASSERT;f.relation=HM_PREDICATE;
    Evidence e={0};bool p=false;bool ok=hm_graph_add(&g,&f)&&hm_count_list_project(k,&g,"How many things did Mira buy?",&e,&p)&&!e.n;
    evidence_free(&e);hm_graph_free(&g);return ok;
}
static bool graph_guard(const Knowledge*k,Operation p,const char*q,bool limited){
    HmGraph g={.body="Mira bought a bell and a lantern. Lena repaired a radio in Berlin on Monday.",.limited=limited};
    Evidence e={0};bool polar=false;
    bool ok=p(k,&g,q,&e,&polar)&&!e.n;
    evidence_free(&e);hm_graph_free(&g);return ok;
}
static bool embedded(const Knowledge*k,const char*q,const char*want,bool polar){
    const char*b="Lena repaired a radio in Berlin on Monday. Lena repaired a bicycle in Rome on Tuesday.";
    DocGraph*d=NULL;HmGraph g={.body=b};HmRequests r={0};Evidence e={0};bool p=false,c=false;
    bool ok=doc_graph_build(k,b,&d)&&hm_observe_docgraph(d,&g)&&hm_retrieval_requests(k,q,&r);
    if(r.n>1)ok=false;
    for(size_t j=0;j<r.n;j++)if(!r.v[j].frame.source||strcmp(r.v[j].frame.source,q))ok=false;
    if(ok)ok=hm_project_requests(k,&g,&r,&e,&p,&c);
    bool pass=ok&&(want?e.n==1&&!c&&p==polar&&hm_same(e.e[0].value,want)&&hm_source_valid(b,e.e[0].document):e.n==0);
    if(!pass)fprintf(stderr,"FAIL embedded %s expected %s got %s\n",q,want?want:"<abstain>",e.n?e.e[0].value:"<abstain>");
    hm_requests_free(&r);evidence_free(&e);hm_graph_free(&g);doc_graph_free(d);return pass;
}
int main(void){
    Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 1;
    size_t n=0,pass=0;
    for(size_t j=0;j<sizeof cases/sizeof*cases;j++){n++;if(run(&k,cases+j))pass++;}
    const Operation ops[]={hm_lists_project,hm_count_list_project,hm_conjunction_project,hm_composition_project};
    const char*const questions[]={"Name two things Mira bought.","How many things did Mira buy?","Where and when did Lena repair a radio?","Who owns a car and a boat?"};
    for(size_t i=0;i<sizeof ops/sizeof*ops;i++)for(int lim=0;lim<2;lim++){
        n++;if(graph_guard(&k,ops[i],questions[i],lim!=0))pass++;
    }
    n++;if(clipped_role(&k))pass++;else fprintf(stderr,"FAIL clipped role coverage\n");
    n++;if(embedded(&k,"Can you tell me where Lena repaired a radio?","in Berlin",false))pass++;
    n++;if(embedded(&k,"Could you tell me when Lena repaired a bicycle in Rome?","on Tuesday",false))pass++;
    n++;if(embedded(&k,"Could you tell me when Lena repaired a bicycle in Berlin?",NULL,false))pass++;
    n++;if(embedded(&k,"Do you know whether Lena repaired a radio?","一致",true))pass++;
    n++;if(embedded(&k,"Where did Lena repair a radio?",NULL,false))pass++;
    kb_close(&k);printf("HDS list and composition %zu/%zu\n",pass,n);return pass==n?0:1;
}
