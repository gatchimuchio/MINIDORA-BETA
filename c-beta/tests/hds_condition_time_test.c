/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <assert.h>
typedef bool(*Observe)(const Knowledge*,const char*,HmGraph*);
typedef bool(*Project)(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
typedef struct{const char*body,*q,*want;} Case;
static size_t checks,passes;
static void check(bool ok,const char*msg){checks++;passes+=ok;if(!ok)fprintf(stderr,"FAIL %s\n",msg);}
#define CHECK(X) check((X),#X)
static void test(const Knowledge*k,const HmGraph*g,Project fn,const char*q,const char*want,const char*a,const char*b,const char*excluded){
    Evidence e={0};bool polar=false;
    bool ok=fn(k,g,q,&e,&polar),p=want&&(!strcmp(want,"一致")||!strcmp(want,"反証"));
    bool pass=ok&&(want?e.n==1&&polar==p&&chat_equal(e.e[0].value,want)&&
         hm_source_valid(g->body,e.e[0].document)&&(!a||strstr(e.e[0].document,a))&&
         (!b||strstr(e.e[0].document,b))&&(!excluded||!strstr(e.e[0].document,excluded)):!e.n&&!polar);
    if(!pass)fprintf(stderr,"  %s expected %s got %s\n",q,want?want:"unresolved",e.n?e.e[0].value:"unresolved");
    check(pass,q);evidence_free(&e);
}
static void run(const Knowledge*k,Observe observe,Project project,const Case*c,size_t n){
    for(size_t j=0;j<n;j++){
        HmGraph g={.body=c[j].body};
        CHECK(observe(k,c[j].body,&g));
        test(k,&g,project,c[j].q,c[j].want,NULL,NULL,NULL);hm_graph_free(&g);
    }
}
static void structural(const Knowledge*k){
    const char*body="If Ada is tired and Mira is hungry, Vera is ready. If Vera is ready, Neri is quiet. Ada is tired. An unrelated report. Mira is hungry.";
    HmGraph g={.body=body},part={.body=body};CHECK(hm_observe_conditions(k,body,&g));
    size_t ante=0,con=0,fact=0;
    for(size_t j=0;j<g.n;j++){
        const HmFrame*f=g.v+j;CHECK(f->relation==HM_CONDITIONAL&&hm_source_valid(body,f->source));
        if(f->scope==HM_CONDITION&&chat_equal(f->qualifier,"antecedent"))ante++;
        if(f->scope==HM_CONDITION&&chat_equal(f->qualifier,"consequent"))con++;
        if(f->scope==HM_ASSERT&&chat_equal(f->qualifier,"fact"))fact++;
        if(f->scope==HM_CONDITION&&chat_equal(f->qualifier,"antecedent")&&hm_same(f->role[HM_SUBJECT],"Mira"))continue;
        CHECK(hm_graph_add(&part,f));
    }
    CHECK(ante==3&&con==2&&fact>=2);
    test(k,&g,hm_conditional_project,"Is Neri quiet?","一致","Ada is tired","Mira is hungry","unrelated report");
    test(k,&part,hm_conditional_project,"Is Vera ready?",NULL,NULL,NULL,NULL);
    hm_graph_free(&part);part=(HmGraph){.body=body};
    for(size_t j=0;j<g.n;j++){
        const HmFrame*f=g.v+j;
        if(f->scope==HM_ASSERT&&hm_same(f->role[HM_SUBJECT],"Mira"))continue;
        CHECK(hm_graph_add(&part,f));
    }
    test(k,&part,hm_conditional_project,"Is Vera ready?",NULL,NULL,NULL,NULL);
    g.limited=true;test(k,&g,hm_conditional_project,"Is Neri quiet?",NULL,NULL,NULL,NULL);
    hm_graph_free(&g);hm_graph_free(&part);
    body="Ada was born on May 5, 1900. Mira worked from 1990 to 1995. Ada died on May 4, 1980.";
    g=(HmGraph){.body=body};part=(HmGraph){.body=body};CHECK(hm_observe_time(k,body,&g));
    size_t points=0,intervals=0;
    for(size_t j=0;j<g.n;j++){
        const HmFrame*f=g.v+j;CHECK(f->relation==HM_TEMPORAL&&hm_source_valid(body,f->source));
        if(chat_equal(f->qualifier,"date-interval")){intervals++;CHECK(f->role[HM_ORIGIN]&&f->role[HM_DESTINATION]);}
        if(chat_equal(f->qualifier,"date-point")){points++;CHECK(f->role[HM_TIME]);}
        if(!chat_equal(f->predicate,"die"))CHECK(hm_graph_add(&part,f));
    }
    CHECK(points==2&&intervals==1);
    test(k,&g,hm_time_project,"How old was Ada when Ada died?","79","Ada was born","Ada died","Mira worked");
    test(k,&part,hm_time_project,"How old was Ada when Ada died?",NULL,NULL,NULL,NULL);
    hm_graph_free(&g);hm_graph_free(&part);
    body="Ada visits the library at least twice a week. Mira walks daily. Ada visits the library at most twice a week.";
    g=(HmGraph){.body=body};part=(HmGraph){.body=body};CHECK(hm_observe_frequency(k,body,&g));
    CHECK(g.n==3);
    for(size_t j=0;j<g.n;j++){
        const HmFrame*f=g.v+j;CHECK(f->relation==HM_RECURRENCE&&f->role[HM_TIME]&&hm_source_valid(body,f->source));
        if(!strstr(f->source,"at most"))CHECK(hm_graph_add(&part,f));
    }
    test(k,&g,hm_frequency_project,"Does Ada visit the library exactly twice a week?","一致","at least","at most","Mira");
    test(k,&part,hm_frequency_project,"Does Ada visit the library exactly twice a week?",NULL,NULL,NULL,NULL);
    test(k,&part,hm_frequency_project,"How often does Ada visit the library?","at least twice a week","at least",NULL,NULL);
    hm_graph_free(&g);hm_graph_free(&part);
}
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const Case condition[]={
      {"If Ada is tired, Vera is ready. Ada is tired.","Is Vera ready?","一致"},
      {"If Ada is tired then Vera is ready. Ada is tired.","Is Vera ready?","一致"},
      {"Vera is ready only if Ada is tired. Vera is ready.","Is Ada tired?","一致"},
      {"Vera is ready only if Ada is tired. Ada is tired.","Is Vera ready?",NULL},
      {"Vera is ready if and only if Ada is tired. Ada is tired.","Is Vera ready?","一致"},
      {"Vera is ready if and only if Ada is tired. Vera is ready.","Is Ada tired?","一致"},
      {"Vera is ready if Ada is tired. Vera is ready.","Is Ada tired?",NULL},
      {"If Ada is not tired, Vera is ready. Ada is not tired.","Is Vera ready?","一致"},
      {"If Ada is tired, Vera is not ready. Ada is tired.","Is Vera ready?","反証"},
      {"If Ada is tired, Vera is not ready. Ada is tired.","Is Vera not ready?","一致"},
      {"If Ada is tired, Vera is not ready. Ada is not tired.","Is Vera ready?",NULL},
      {"If Ada is tired and Mira is hungry, Vera is ready. Ada is tired.","Is Vera ready?",NULL},
      {"If Ada is tired or Mira is hungry, Vera is ready. Ada is tired.","Is Vera ready?",NULL},
      {"If Ada is tired, Vera is ready. Ada is tired. Ada is not tired.","Is Vera ready?",NULL},
      {"If Ada is tired, Vera is ready. Ada is tired. Vera is not ready.","Is Vera ready?",NULL},
      {"If Ada was tired, Vera was ready. Ada is tired.","Was Vera ready?",NULL},
      {"If Ada was tired, Vera was ready. Ada was tired.","Was Vera ready?","一致"},
      {"If Ada lifted the lid, Vera opened the box. Ada lifted the lid.","Did Vera open the box?","一致"},
      {"If Ada lifted the lid, Vera did not open the box. Ada lifted the lid.","Did Vera open the box?","反証"},
      {"Ada said if Ada is tired, Vera is ready. Ada is tired.","Is Vera ready?",NULL},
      {"If Ada is tired, Vera might be ready. Ada is tired.","Is Vera ready?",NULL},
      {"If Ada is tired, Vera is ready. Mira is tired.","Is Vera ready?",NULL},
      {"If Ada is tired, Vera is ready. Ada is tired.","Is Vera ready at home?",NULL}
    };
    const Case time[]={
      {"Mira worked from 1990 to 1995.","How many years did Mira work?","5"},
      {"Mira worked from March 2010 to June 2010.","How many months did Mira work?","3"},
      {"Mira worked from February 28, 2020 to March 1, 2020.","How many days did Mira work?","2"},
      {"Mira worked from February 28, 2021 to March 1, 2021.","How many days did Mira work?","1"},
      {"Mira worked from February 29, 2021 to March 1, 2021.","How many days did Mira work?",NULL},
      {"Mira worked from 2020-02-28 to 2020-03-01.","How many days did Mira work?","2"},
      {"Mira worked from 1990 to 1995.","How many days did Mira work?",NULL},
      {"Mira worked from 1990 through 1995.","How many years did Mira work?",NULL},
      {"Mira worked from 1990 until 1995.","How long did Mira work?","5 years"},
      {"Mira worked between 1990 and 1995.","How long did Mira work?","5 years"},
      {"Mira was mayor from 1990 to 1995.","How many years was Mira mayor?","5"},
      {"Mira worked for 3 hours.","How many hours did Mira work?","3"},
      {"Mira worked for 30 minutes.","How long did Mira work?","30 minutes"},
      {"Mira worked for two weeks.","How many weeks did Mira work?","2"},
      {"Mira worked for ten seconds.","How many seconds did Mira work?","10"},
      {"Mira worked from April 1, 2020 to April 15, 2020.","How many weeks did Mira work?","2"},
      {"Mira worked from April 1, 2020 to April 15, 2020.","How many hours did Mira work?",NULL},
      {"Mira worked from 1990 to 1995. Mira worked for 7 years.","How long did Mira work?",NULL},
      {"Mira worked from 1990 to 1995. Mira worked for 5 years.","How long did Mira work?","5 years"},
      {"Mira was born in 1900. Mira died in 1980.","How old was Mira when Mira died?",NULL},
      {"Mira was born on May 5, 1900. Mira died on May 5, 1980.","How old was Mira when Mira died?","80"},
      {"Mira was born on May 5, 1900.","When was Mira born?","May 5, 1900"},
      {"Mira was born on May 5, 1900.","What year was Mira born?","1900"},
      {"Mira was born in 1900. Mira was born on May 5, 1900.","When was Mira born?","May 5, 1900"},
      {"Mira was born in 1900. Mira was born on May 5, 1901.","When was Mira born?",NULL},
      {"Mira was born on May 5, 1900.","Was Mira born in 1900?","一致"},
      {"Mira was born in 1900.","Was Mira born on May 5, 1900?",NULL},
      {"Mira was born on May 5, 1900.","Was Mira born after 1910?","反証"},
      {"Mira worked in 1900.","Did Mira work after 1910?",NULL},
      {"If Mira worked from 1990 to 1995, Mira was paid.","How many years did Mira work?",NULL},
      {"Mira reportedly worked from 1990 to 1995.","How many years did Mira work?",NULL}
    };
    const Case frequency[]={
      {"Mira always visits the museum.","Does Mira ever visit the museum?","一致"},
      {"Mira never visits the museum.","Does Mira ever visit the museum?","反証"},
      {"Mira never visits the museum.","Doesn't Mira ever visit the museum?","一致"},
      {"Mira often visits the museum.","Does Mira usually visit the museum?",NULL},
      {"Mira usually visits the museum.","Does Mira often visit the museum?","一致"},
      {"Mira only sometimes visits the museum.","Does Mira always visit the museum?","反証"},
      {"Mira rarely visits the museum.","Does Mira ever visit the museum?","一致"},
      {"Mira does not always visit the museum.","Does Mira ever visit the museum?",NULL},
      {"Mira did visit the museum twice a week.","Did Mira visit the museum at least once a week?","一致"},
      {"Mira visited the museum twice a week.","Did Mira visit the museum more than twice a week?","反証"},
      {"Mira visited the museum twice a week.","Did Mira visit the museum every day?",NULL},
      {"Mira visited the museum at least twice a week. Mira visited the museum at most twice a week.","Did Mira visit the museum exactly twice a week?","一致"},
      {"Mira visited the museum at least twice a week. Mira visited the museum at most once a week.","Did Mira ever visit the museum?",NULL},
      {"Mira always visits the museum. Mira never visits the museum.","Does Mira ever visit the museum?",NULL},
      {"Mira is always late.","Is Mira ever late?","一致"},
      {"Mira was often late.","Is Mira often late?",NULL},
      {"Mira visits the museum twice a week.","How often does Mira visit the museum?","twice a week"},
      {"Mira never visits the museum.","How often does Mira visit the museum?","never"},
      {"Mira visits the museum at least twice a week. Mira visits the museum at most twice a week.","How often does Mira visit the museum?","2 times per week"},
      {"Mira visits the museum twice a week. Mira visits the museum daily.","How often does Mira visit the museum?",NULL},
      {"Mira always visits the museum.","Does Ada ever visit the museum?",NULL},
      {"Mira always visits the museum.","Does Mira ever visit the library?",NULL},
      {"Mira said Ada always visits the museum.","Does Ada always visit the museum?",NULL}
    };
    run(&k,hm_observe_conditions,hm_conditional_project,condition,sizeof condition/sizeof*condition);
    run(&k,hm_observe_time,hm_time_project,time,sizeof time/sizeof*time);
    run(&k,hm_observe_frequency,hm_frequency_project,frequency,sizeof frequency/sizeof*frequency);
    structural(&k);kb_close(&k);printf("HDS conditional/time/frequency: %zu/%zu\n",passes,checks);
    return passes==checks?0:1;
}
