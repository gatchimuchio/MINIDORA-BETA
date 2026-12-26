/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
typedef bool(*Observe)(const Knowledge*,const char*,HmGraph*);
typedef bool(*Project)(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
typedef struct {unsigned provider;const char*body,*query,*answer;} Case;
static const Observe observe[]={hm_observe_dialogue,hm_observe_quote_roles,hm_observe_structured};
static const Project project[]={hm_dialogue_surface_project,hm_quote_roles_surface_project,hm_structured_surface_project};
static bool exact_source(const HmGraph*g,const HmFrame*f){
    return f->source&&f->source_positioned&&f->source_offset<=strlen(g->body)&&
        strlen(f->source)<=strlen(g->body)-f->source_offset&&
        !memcmp(g->body+f->source_offset,f->source,strlen(f->source));
}
static bool run(const Knowledge*k,const Case*c){
    HmGraph g={.body=c->body};Evidence e={0};bool polar=true;
    bool ok=observe[c->provider](k,c->body,&g)&&!g.limited;
    for(size_t j=0;j<g.n&&ok;j++)ok=exact_source(&g,g.v+j);
    ok=ok&&project[c->provider](k,&g,c->query,&e,&polar)&&!polar;
    if(c->answer)ok=ok&&e.n==1&&chat_equal(e.e[0].value,c->answer)&&strstr(c->body,e.e[0].document)&&strstr(e.e[0].document,e.e[0].value);
    else ok=ok&&!e.n;
    if(!ok){printf("FAIL provider %u %s | %s ->",c->provider,c->body,c->query);for(size_t j=0;j<e.n;j++)printf(" [%s]",e.e[j].value);puts("");}
    evidence_free(&e);hm_graph_free(&g);return ok;
}
static const Case cases[]={
    {0,"Mira told Lani, \"Wait here.\"","What did Mira tell Lani?","Wait here."},
    {0,"Mira told Lani, \"Wait here.\"","Who did Mira tell?","Lani"},
    {0,"Mira told Lani, \"Wait here.\"","What did Mira tell Hana?",NULL},
    {0,"Mira told Lani, \"Wait here.\"","What does Mira tell Lani?",NULL},
    {0,"“The latch is shut,” said Mira.","Who said \"The latch is shut\"?","Mira"},
    {0,"Mira to Lani: Hold the gate.\nLani: I will.","What did Mira say to Lani?","Hold the gate."},
    {0,"Mira to Lani: Hold the gate.\nLani: I will.","Who did Mira say to?","Lani"},
    {0,"Mira said that the gate was closed.","What did Mira say?","the gate was closed"},
    {0,"Mira said that the gate was closed.","Was the gate closed?",NULL},
    {0,"Mira said, “The gate shut. Lani reported the bell rang.”","What did Lani report?",NULL},
    {0,"Mira said, \"Open it.\" Lani said, \"Open it.\"","Who said \"Open it.\"?",NULL},
    {0,"Mira might say, \"Open it.\"","What did Mira say?",NULL},
    {0,"Mira said, \"Open it.\"","Who did Mira tell?",NULL},
    {0,"Name: Mira\nAge: 25\nOccupation: pilot","What did Name say?",NULL},
    {1,"Mira said to Lani, \"Open the gate.\"","What did Mira say to Lani?","Open the gate."},
    {1,"\"Open the gate,\" said Mira.","Who said open the gate?","Mira"},
    {1,"Mira said, \"Open the gate.\"","Who said that?",NULL},
    {1,"Mira said, \"Open the gate.\"","Did the gate open?",NULL},
    {1,"Mira said, \"Open the gate.\"","What does Mira say?",NULL},
    {1,"Mira said, \"Yes,\" and \"No.\"","Who said no?","Mira"},
    {1,"Mira said, \"Open the gate.\" Lani said, \"Open the gate.\"","Who said open the gate?",NULL},
    {1,"Mira said to Lani, \"Open the gate.\"","Who did Mira say to?","Lani"},
    {1,"Mira said to Lani, \"Open the gate.\"","What did Mira say to Hana?",NULL},
    {1,"Mira might say, \"Open the gate.\"","What did Mira say?",NULL},
    {1,"Mira said, \"The gate is open.\"","Who said \"gate is open\"?",NULL},
    {1,"Mira said, \"The gate is open.\"","Who said the words \"gate is open\"?","Mira"},
    {1,"Mira said to Lani Jones, \"The gate is open.\"","What did Mira say to Lani?",NULL},
    {0,"Mira said, \"Example dialogue:\nNeri: Hold the gate.\nLani: I will.\"","What did Neri say?",NULL},
    {2,"Mira said, \"Name: Mira\nAge: 25\nOccupation: pilot\"","How old is Mira?",NULL},
    {2,"Mira said, “A sample:\n| City | Population |\n| --- | --- |\n| Newtown | 400 |\n”","What is the population of Newtown?",NULL},
    {2,"# Mira\nAge: 25\nOccupation: pilot\n# Lani\nAge: 30\nOccupation: editor","What is Mira's job?","pilot"},
    {2,"# Mira\nAge: 25\nOccupation: pilot\n# Lani\nAge: 30\nOccupation: editor","How old is Lani?","30"},
    {2,"# Mira\nAge: 25\nOccupation: pilot\n# Lani\nAge: 30\nOccupation: editor","What is the occupation?",NULL},
    {2,"# Mira\nAge: 25\nOccupation: pilot\n# Lani\nAge: 30\nOccupation: editor","What is Hana's job?",NULL},
    {2,"Name: Mira\nAge: unknown\nOccupation: pilot\nName: Lani\nAge: 30\nOccupation: editor","What is Mira's job?","pilot"},
    {2,"Name: Mira\nAge: unknown\nOccupation: pilot\nName: Lani\nAge: 30\nOccupation: editor","What is the age?",NULL},
    {2,"Name: Mira\nAge: unknown\nOccupation: pilot","How old is Mira?",NULL},
    {2,"# Mira\nAge: 25\n\n# Mira\nAge: 25","What is the age?",NULL},
    {2,"# Mira\nAge: 25\n\n# Mira\nAge: 25","How old is Mira?","25"},
    {2,"# Mira\nAge: 25\n\n# Mira\nAge: 30","How old is Mira?",NULL},
    {2,"| City | Population | Color |\n| --- | --- | --- |\n| Newtown | 400 | blue |\n| Oldtown | 90 | green |","What is the population of Oldtown?","90"},
    {2,"| City | Population | Color |\n| --- | --- | --- |\n| Newtown | 400 | blue |\n| Oldtown | 90 | green |","What is the colour of Newtown?","blue"},
    {2,"| City | Population | Color |\n| --- | --- | --- |\n| Newtown | 400 | blue |\n| Oldtown | 90 | green |","What is the population?",NULL},
    {2,"| City | Population | Color |\n| --- | --- | --- |\n| Newtown | | blue |\n| Oldtown | 90 | green |","What is the population of Oldtown?","90"},
    {2,"| City | Population | Color |\n| --- | --- | --- |\n| Newtown | | blue |\n| Oldtown | 90 | green |","What is the population?",NULL},
    {2,"| City | Population | Population size | Color |\n| --- | --- | --- | --- |\n| Newtown | 400 | 410 | blue |","What is the population of Newtown?",NULL},
    {2,"| City | Population | Population size | Color |\n| --- | --- | --- | --- |\n| Newtown | 400 | 410 | blue |","What is the colour of Newtown?","blue"},
    {2,"City\tPopulation\tColor\nNewtown\t400\tblue\nOldtown\t90\tgreen","What is the population of Oldtown?","90"},
    {2,"Mira: Did you go?\nLani: No.","What is the age of Mira?",NULL},
};
static bool coordinates(const Knowledge*k){
    const char*s="Mira told Lani, \"Wait here.\"";HmGraph g={.body=s};
    bool ok=hm_observe_dialogue(k,s,&g)&&g.n==1;
    if(ok){const HmFrame*f=g.v;ok=exact_source(&g,f)&&f->scope==HM_ASSERT&&f->speech&&f->relation==HM_PREDICATE&&
       f->tense==HM_PAST&&chat_equal(f->predicate,"tell")&&chat_equal(f->role[HM_SUBJECT],"Mira")&&
       chat_equal(f->role[HM_RECIPIENT],"Lani")&&chat_equal(f->role[HM_COMPLEMENT],"Wait here.")&&!f->role[HM_OBJECT];}
    hm_graph_free(&g);return ok;
}
static bool reuse(const Knowledge*k){
    const char*s="# Mira\nAge: 25\nOccupation: pilot\n\n# Mira\nAge: 25\nOccupation: pilot";
    HmGraph g={.body=s};Evidence e={0};bool p=false;
    bool ok=hm_observe_structured(k,s,&g)&&g.n==4&&g.v[0].source_offset!=g.v[2].source_offset;
    ok=ok&&hm_structured_surface_project(k,&g,"What is Mira's job?",&e,&p)&&e.n==1&&chat_equal(e.e[0].value,"pilot");
    evidence_free(&e);ok=ok&&hm_structured_surface_project(k,&g,"What is the age?",&e,&p)&&!e.n;
    evidence_free(&e);hm_graph_free(&g);return ok;
}
int main(void){
    Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 1;
    size_t pass=0,n=0;for(size_t j=0;j<sizeof cases/sizeof*cases;j++){n++;if(run(&k,cases+j))pass++;}
    n++;if(coordinates(&k))pass++;else puts("FAIL matrix coordinates");
    n++;if(reuse(&k))pass++;else puts("FAIL distinct occurrences and graph reuse");
    printf("HDS quote/record %zu/%zu\n",pass,n);kb_close(&k);return pass==n?0:1;
}
