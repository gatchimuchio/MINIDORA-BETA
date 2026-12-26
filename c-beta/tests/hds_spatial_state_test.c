/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <assert.h>
typedef bool(*Observe)(const Knowledge*,const char*,HmGraph*);
typedef bool(*Project)(const Knowledge*,const HmGraph*,const char*,Evidence*,bool*);
typedef struct{const char*body,*q,*want;} Case;
static size_t checks,pass;
static void check(bool ok,const char*name){checks++;pass+=ok;if(!ok)fprintf(stderr,"FAIL %s\n",name);}
#define CHECK(x) check((x),#x)
static void ask(const Knowledge*k,const HmGraph*g,Project project,const char*q,const char*want,const char*a,const char*b){
    Evidence e={0};bool polar=false;bool ok=project(k,g,q,&e,&polar);
    bool p=want&&(!strcmp(want,"一致")||!strcmp(want,"反証"));
    bool good=ok&&(want?e.n==1&&polar==p&&chat_equal(e.e[0].value,want)&&
        hm_source_valid(g->body,e.e[0].document)&&(!a||strstr(e.e[0].document,a))&&(!b||strstr(e.e[0].document,b)):!e.n&&!polar);
    if(!good)fprintf(stderr,"  %s expected %s got %s\n",q,want?want:"<unresolved>",e.n?e.e[0].value:"<unresolved>");
    check(good,q);evidence_free(&e);
}
static void run(const Knowledge*k,Observe observe,Project project,const Case*c,size_t n){
    for(size_t j=0;j<n;j++){
        HmGraph g={.body=c[j].body};CHECK(observe(k,c[j].body,&g));
        ask(k,&g,project,c[j].q,c[j].want,NULL,NULL);hm_graph_free(&g);
    }
}
static void structural(const Knowledge*k){
    const char*body="The observatory is north of the bridge. The bridge is north of the park. The observatory is east of the park.";
    HmGraph g={.body=body},part={.body=body};CHECK(hm_observe_space(k,body,&g));CHECK(g.n==3);
    for(size_t j=0;j<g.n;j++){
        const HmFrame*f=g.v+j;CHECK(f->relation==HM_SPATIAL&&f->role[HM_SUBJECT]&&f->role[HM_OBJECT]);
        if(!strstr(f->source,"bridge is north"))CHECK(hm_graph_add(&part,f));
    }
    ask(k,&g,hm_space_project,"Where is the observatory relative to the park?","northeast of the park","observatory is north","bridge is north");
    ask(k,&part,hm_space_project,"Is the observatory north of the park?",NULL,NULL,NULL);
    hm_graph_free(&g);hm_graph_free(&part);
    body="Neri put the token in the box. Then Neri moved the token from the box into the drawer.";
    g=(HmGraph){.body=body};part=(HmGraph){.body=body};CHECK(hm_observe_state(k,body,&g));
    size_t effects=0,orders=0;
    for(size_t j=0;j<g.n;j++){
        const HmFrame*f=g.v+j;CHECK(f->relation==HM_TRANSITION&&hm_source_valid(body,f->source));
        if(chat_equal(f->qualifier,"state-location"))effects++;
        if(chat_equal(f->qualifier,"state-order"))orders++;
        else CHECK(hm_graph_add(&part,f));
    }
    CHECK(effects==3&&orders==1);
    ask(k,&g,hm_state_project,"Where was the token afterward?","in the drawer","put the token","moved the token");
    ask(k,&part,hm_state_project,"Where was the token afterward?",NULL,NULL,NULL);
    ask(k,&g,hm_state_project,"Where was the token before Neri moved the token from the box into the drawer?","in the box","put the token","moved the token");
    hm_graph_free(&g);hm_graph_free(&part);
    body="Neri lives in Aster. Aster is in Cygnus. Cygnus is a country.";
    g=(HmGraph){.body=body};part=(HmGraph){.body=body};CHECK(hm_observe_spatial(k,body,&g));
    size_t types=0,edges=0;
    for(size_t j=0;j<g.n;j++){
        const HmFrame*f=g.v+j;CHECK(f->relation==HM_SPATIAL&&hm_source_valid(body,f->source));
        if(chat_equal(f->qualifier,"spatial-type"))types++;
        else CHECK(hm_graph_add(&part,f));
        if(chat_equal(f->qualifier,"spatial-edge"))edges++;
    }
    CHECK(types==1&&edges==2);
    ask(k,&g,hm_spatial_project,"Does Neri live in Cygnus?","一致","lives in Aster","Aster is in Cygnus");
    /* The complete article contains a place type, but the operator may
       only use the observed classification record. */
    ask(k,&part,hm_spatial_project,"Which country does Neri live in?",NULL,NULL,NULL);
    hm_graph_free(&g);hm_graph_free(&part);
}
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const Case axis[]={
        {"Neri is north of Mira. Mira is north of Vera.","Is Neri north of Vera?","一致"},
        {"Neri is north of Mira. Mira is north of Vera.","Is Vera north of Neri?","反証"},
        {"Neri is north of Mira. Mira is north of Vera.","Is Vera west of Neri?",NULL},
        {"Neri is northeast of Mira.","Is Mira southwest of Neri?","一致"},
        {"Neri is north of Mira. Neri is east of Mira.","Where is Neri relative to Mira?","northeast of Mira"},
        {"Neri is southwest of Mira.","In which direction is Mira from Neri?","northeast of Neri"},
        {"Neri is not northeast of Mira.","Is Neri north of Mira?",NULL},
        {"Neri is not northeast of Mira.","Is Neri northeast of Mira?","反証"},
        {"Neri is north of Mira. Neri is not north of Mira. Mira is north of Vera.","Is Neri north of Vera?",NULL},
        {"Neri is north of Mira. Mira is north of Neri.","Is Neri north of Mira?",NULL},
        {"Neri is north of Mira. Neri is east of Mira. Neri is not northeast of Mira.","Where is Neri relative to Mira?",NULL},
        {"Neri is near Mira. Mira is near Vera.","Is Neri near Vera?",NULL},
        {"Neri is next to Mira.","Is Mira next to Neri?","一致"},
        {"Neri was east of Mira.","Is Neri east of Mira?",NULL},
        {"Neri is north of Mira. Neri is above Mira.","Where is Neri relative to Mira?",NULL},
        {"If Neri is north of Mira, Vera is west of Ada.","Is Neri north of Mira?",NULL}
    };
    const Case state[]={
        {"Neri put the key in the box.","Where was the key afterward?","in the box"},
        {"Neri placed the key on the table.","Where was the key afterward?","on the table"},
        {"Neri put the key in the box. Then Neri put the key in the drawer.","Where was the key afterward?","in the drawer"},
        {"Neri put the key in the box. Neri put the key in the drawer.","Where was the key afterward?",NULL},
        {"Neri moved the key from the box into the drawer.","Was the key in the box afterward?","反証"},
        {"Neri moved the key from the box into the drawer.","Where was the key afterward?","in the drawer"},
        {"Neri moved the key from the box into the drawer.","Where was the key before Neri moved the key from the box into the drawer?","in the box"},
        {"Neri moved the key from the box into the drawer.","Was the key in the box before Neri moved the key from the box into the drawer?","一致"},
        {"Neri placed the key in the drawer.","Where was the key before Neri placed the key in the drawer?",NULL},
        {"The door was open. Then Neri closed the door.","Was the door open before Neri closed the door?","一致"},
        {"Neri opened the door. Then Mira closed the door.","Was the door open afterward?","反証"},
        {"Neri opened the door. Mira closed the door.","Was the door open afterward?",NULL},
        {"Neri opened the door and then closed the door.","Was the door closed afterward?","一致"},
        {"Before Mira closed the door, Neri opened the door.","Was the door closed afterward?","一致"},
        {"Neri entered the room. Then Neri left the room.","Was Neri in the room afterward?","反証"},
        {"Neri gave the key to Mira. Then Mira gave the key to Vera.","Who had the key afterward?","Vera"},
        {"Neri gave information to Mira.","Who had information afterward?",NULL},
        {"Neri opened the door. Then Mira opened the window.","Was the door open after Mira opened the window?","一致"},
        {"Neri opened the door. Mira opened the window.","Was the door open after Mira opened the window?",NULL},
        {"Neri opened the door. Then Neri closed the door. Then Neri opened the door.","Was the door open after Neri opened the door?",NULL},
        {"Neri might open the door.","Was the door open afterward?",NULL},
        {"Neri opened the door.","Is the door open afterward?",NULL},
        {"Neri opens the door.","Is the door open afterward?","一致"},
        {"Neri turned the light on. Then Mira switched off the light.","Was the light on afterward?","反証"}
    };
    const Case spatial[]={
        {"Aster is in Cygnus. Cygnus is in Doran.","Is Aster in Doran?","一致"},
        {"Aster is near Cygnus. Cygnus is in Doran.","Is Aster in Doran?",NULL},
        {"Neri lives in Aster. Aster is in Cygnus.","Does Neri live in Cygnus?","一致"},
        {"Neri lives in Aster. Aster is in Cygnus.","Is Neri in Cygnus?",NULL},
        {"Neri was in Aster. Aster is in Cygnus.","Was Neri in Cygnus?",NULL},
        {"Aster is in Cygnus. Cygnus is in Aster.","Is Aster in Cygnus?",NULL},
        {"Neri moved from Aster to Cygnus.","Where did Neri move from?","Aster"},
        {"Neri moved from Aster to Cygnus.","Where did Neri move to?","Cygnus"},
        {"Neri put the key in the box.","Where did Neri put the key?","the box"},
        {"Neri put the key in the box.","Where did Neri put the map?",NULL},
        {"Neri lives in Aster. Aster is in Cygnus. Cygnus is a country.","Which country does Neri live in?","Cygnus"},
        {"Neri lives in Aster. Aster is in Cygnus. Cygnus was a country.","Which country does Neri live in?",NULL},
        {"The key is in the box. The box is in the drawer.","Where is the key?","the box"},
        {"If Neri is in Aster, Mira is in Cygnus.","Is Neri in Aster?",NULL},
        {"Neri is not in Aster.","Is Neri in Aster?","反証"}
    };
    run(&k,hm_observe_space,hm_space_project,axis,sizeof axis/sizeof*axis);
    run(&k,hm_observe_state,hm_state_project,state,sizeof state/sizeof*state);
    run(&k,hm_observe_spatial,hm_spatial_project,spatial,sizeof spatial/sizeof*spatial);
    structural(&k);kb_close(&k);printf("HDS spatial/state: %zu/%zu\n",pass,checks);return pass==checks?0:1;
}
