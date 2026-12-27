/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <assert.h>
static unsigned checks,passes;
static void check(bool yes,const char*msg){checks++;passes+=(unsigned)yes;if(!yes)printf("FAIL: %s\n",msg);}
static const HmFrame*edge(const HmGraph*g,const char*p,const char*a,const char*b){
    for(size_t j=0;j<g->n;j++){
        const HmFrame*f=g->v+j;
        if(f->relation==HM_CAUSAL&&chat_equal(f->predicate,p)&&f->role[HM_SUBJECT]&&f->role[HM_OBJECT]&&
           chat_equal(f->role[HM_SUBJECT],a)&&chat_equal(f->role[HM_OBJECT],b))return f;
    }
    return NULL;
}
static const HmFrame*parent(const HmGraph*g,const HmFrame*f,unsigned side){
    return f&&f->derived&&f->parent[side]<g->n?g->v+f->parent[side]:NULL;
}
static void proof(const HmGraph*g,const HmFrame*f,const char*fragment){
    const HmFrame*a=parent(g,f,0),*b=parent(g,f,1);
    check(f&&a&&b&&a!=b&&f->source&&strstr(f->source,fragment)&&hm_source_valid(g->body,f->source),"two original endpoint parents and edge proof");
}
static HmGraph observe(const Knowledge*k,const char*s){
    HmGraph g={.body=s};assert(hm_observe_causal(k,s,&g));return g;
}
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    HmGraph g=observe(&k,"Mira stayed because Nora slept.");
    const HmFrame*f=edge(&g,"cause","Nora slept","Mira stayed");
    check(f&&f->scope==HM_ASSERT&&f->tense==HM_PAST,"because direction and finite past");
    proof(&g,f,"because");
    const HmFrame*a=parent(&g,f,0),*b=parent(&g,f,1);
    check(a&&chat_equal(a->role[HM_SUBJECT],"Nora")&&chat_equal(a->predicate,"sleep")&&a->tense==HM_PAST,"cause actor and lemma");
    check(b&&chat_equal(b->role[HM_SUBJECT],"Mira")&&chat_equal(b->predicate,"stay")&&b->tense==HM_PAST,"effect actor and lemma");
    hm_graph_free(&g);
    g=observe(&k,"Because Nora slept, Mira stayed.");
    f=edge(&g,"cause","Nora slept","Mira stayed");check(f!=NULL,"fronted because");proof(&g,f,"Because");hm_graph_free(&g);
    g=observe(&k,"Nora slept. Therefore, Mira stayed.");
    f=edge(&g,"cause","Nora slept","Mira stayed");check(f!=NULL,"explicit cross-sentence result marker");proof(&g,f,"Therefore");hm_graph_free(&g);
    g=observe(&k,"Mira stayed because Nora did not leave.");
    f=edge(&g,"cause","Nora did not leave","Mira stayed");
    a=parent(&g,f,0);b=parent(&g,f,1);
    check(a&&a->negative&&b&&!b->negative&&!f->negative,"negative cause versus positive edge/effect");
    hm_graph_free(&g);
    g=observe(&k,"Mira worked in order to buy bread.");
    f=edge(&g,"purpose","Mira worked","in order to buy bread");proof(&g,f,"in order to");
    a=parent(&g,f,0);b=parent(&g,f,1);
    check(a&&a->scope==HM_ASSERT&&b&&b->scope==HM_MODAL&&chat_equal(b->modal,"purpose")&&b->tense==HM_TENSE_ANY,"actual action, unasserted goal");
    check(b&&chat_equal(b->predicate,"buy")&&chat_equal(b->role[HM_SUBJECT],"Mira"),"inherited goal actor");
    check(!edge(&g,"cause","in order to buy bread","Mira worked"),"goal not actual antecedent");
    hm_graph_free(&g);
    g=observe(&k,"Mira worked so that Nora could buy bread.");
    f=edge(&g,"purpose","Mira worked","so that Nora could buy bread");b=parent(&g,f,1);
    check(b&&chat_equal(b->role[HM_SUBJECT],"Nora")&&b->scope==HM_MODAL&&chat_equal(b->modal,"purpose")&&chat_equal(b->qualifier,"could"),"purpose has independent actor and modal");
    hm_graph_free(&g);
    g=observe(&k,"The storm prevented Nora from leaving.");
    f=edge(&g,"prevent","The storm","Nora from leaving");b=parent(&g,f,1);
    check(f&&f->tense==HM_PAST&&b&&b->negative&&b->scope==HM_MODAL&&chat_equal(b->modal,"prevented"),"prevention link and blocked target separated");
    check(!edge(&g,"cause","The storm","Nora from leaving"),"prevention not generic cause");
    hm_graph_free(&g);
    g=observe(&k,"The key enabled Nora to open the door.");
    f=edge(&g,"enable","The key","Nora to open the door");a=parent(&g,f,0);b=parent(&g,f,1);
    check(f&&f->tense==HM_PAST&&a&&chat_equal(a->predicate,"causal-nominal")&&b&&b->scope==HM_MODAL&&chat_equal(b->modal,"enabled"),"enabling condition not completed action");
    check(!edge(&g,"cause","The key","Nora to open the door"),"enable not cause");proof(&g,f,"enabled");
    hm_graph_free(&g);
    g=observe(&k,"The storm caused a delay.");
    f=edge(&g,"cause","The storm","a delay");a=parent(&g,f,0);b=parent(&g,f,1);
    check(f&&f->tense==HM_PAST&&a&&b&&chat_equal(a->role[HM_OBJECT],"The storm")&&chat_equal(b->role[HM_OBJECT],"a delay")&&!a->action&&!b->action,"literal nominal causal endpoints without invented action");
    hm_graph_free(&g);
    g=observe(&k,"Mira can sleep because Nora left.");
    f=edge(&g,"cause","Nora left","Mira can sleep");b=parent(&g,f,1);
    check(f&&f->scope==HM_MODAL&&b&&b->scope==HM_MODAL&&chat_equal(b->modal,"can"),"modal causal target not actual");
    hm_graph_free(&g);
    g=observe(&k,"Will stayed because Nora slept.");
    f=edge(&g,"cause","Nora slept","Will stayed");
    check(f&&f->scope==HM_ASSERT,"proper participant name not modal verb");
    hm_graph_free(&g);
    g=observe(&k,"Mira did not leave because Nora slept.");
    f=edge(&g,"cause","Nora slept","Mira did not leave");b=parent(&g,f,1);
    check(f&&f->scope==HM_MODAL&&b&&b->negative,"postposed cause under negation has unresolved scope");
    hm_graph_free(&g);
    g=observe(&k,"Because Nora slept, Mira did not leave.");
    f=edge(&g,"cause","Nora slept","Mira did not leave");b=parent(&g,f,1);
    check(f&&f->scope==HM_ASSERT&&b&&b->negative,"fronted explicit cause of negated event");
    hm_graph_free(&g);
    const char*bad[]={"If Nora slept, Mira stayed because Robin left.","Nora said \"Mira stayed because Robin left.\"","Mira stayed because Nora slept?","Nora slept. Mira stayed.","Nora slept? Therefore, Mira stayed.","Nora claimed Mira stayed because Robin left."};
    for(size_t j=0;j<sizeof bad/sizeof*bad;j++){
        g=observe(&k,bad[j]);bool factual=false;for(size_t n=0;n<g.n;n++)if(g.v[n].relation==HM_CAUSAL&&g.v[n].scope==HM_ASSERT)factual=true;
        check(!factual,"conditional, quoted, interrogative, unmarked or reported source not fact cause");hm_graph_free(&g);
    }
    /* A previously observed source role decomposition supplies a fully
       typed endpoint; the adapter never guesses that a tail is an object. */
    g=(HmGraph){.body="Mira bought bread because Nora slept."};
    HmFrame original={0};original.predicate="buy";original.relation=HM_PREDICATE;
    original.role[HM_SUBJECT]="Mira";original.role[HM_OBJECT]="bread";original.action="bought bread";
    original.tense=HM_PAST;original.scope=HM_ASSERT;original.source="Mira bought bread because Nora slept";
    original.parent[0]=original.parent[1]=SIZE_MAX;assert(hm_graph_add(&g,&original));
    assert(hm_observe_causal(&k,g.body,&g));f=edge(&g,"cause","Nora slept","Mira bought bread");b=parent(&g,f,1);
    check(b&&chat_equal(b->role[HM_OBJECT],"bread")&&!b->role[HM_COMPLEMENT],"reuse existing grammatical object role");
    size_t old=g.n;assert(hm_observe_causal(&k,g.body,&g));check(g.n==old,"idempotent observation");hm_graph_free(&g);
    kb_close(&k);printf("Causal adapter structures %u/%u\n",passes,checks);return passes==checks?0:1;
}
