/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_relations_private.h"
#include <assert.h>
static unsigned cases,pass;
static HmFrame atom(HmRelation r,const char*p,const char*a,const char*b,const char*proof){
    HmFrame f={0};f.relation=r;f.predicate=(char*)p;f.role[HM_SUBJECT]=(char*)a;f.role[HM_OBJECT]=(char*)b;
    f.tense=HM_PRESENT;f.scope=HM_ASSERT;f.source=(char*)proof;f.parent[0]=f.parent[1]=SIZE_MAX;return f;
}
static void append(HmGraph*g,HmFrame f){assert(hm_graph_add(g,&f));}
static void expand(HmGraph*g){assert(hm_expand_relations(NULL,g));assert(!g->limited);}
static const HmFrame* find(const HmGraph*g,HmRelation r,const char*p,const char*a,const char*b,bool neg){
    for(size_t j=0;j<g->n;j++){
        const HmFrame*x=g->v+j;
        if(x->negative==neg&&x->relation==r&&chat_equal(x->predicate,p)&&hm_same(x->role[HM_SUBJECT],a)&&hm_same(x->role[HM_OBJECT],b))return x;
    }
    return NULL;
}
static void check(bool ok,const char*name){cases++;pass+=(unsigned)ok;if(!ok)printf("FAIL: %s\n",name);}
static void proof(const HmGraph*g,const HmFrame*f,const char*a,const char*b){
    check(f&&f->derived&&f->parent[0]<g->n&&f->parent[1]<g->n&&f->source&&strstr(f->source,a)&&strstr(f->source,b)&&hm_source_valid(g->body,f->source),"two-premise proof");
}
static void classes(void){
    HmGraph g={.body="Mira is a wren. Every wren is a bird. All birds are animals. Some birds are white. Nora is a bird."};
    append(&g,atom(HM_PREDICATE,"be","Mira","a wren","Mira is a wren."));
    append(&g,atom(HM_PREDICATE,"be","Every wren","a bird","Every wren is a bird."));
    append(&g,atom(HM_PREDICATE,"be","All birds","animals","All birds are animals."));
    append(&g,atom(HM_PREDICATE,"be","Some birds","white","Some birds are white."));
    append(&g,atom(HM_PREDICATE,"be","Nora","a bird","Nora is a bird."));
    expand(&g);const HmFrame*x=find(&g,HM_CLASS,"be","Mira","animals",false);
    check(x!=NULL,"multi-hop universal class");proof(&g,x,"Mira is a wren.","All birds are animals.");
    check(find(&g,HM_CLASS,"be","Mira","a bird",false)!=NULL,"intermediate class");
    check(!find(&g,HM_EQUAL,"equal","Mira","Nora",false),"same class is not identity");
    check(!find(&g,HM_CLASS,"be","Mira","white",false),"some is not all");
    hm_graph_free(&g);
}
static void identity(void){
    HmGraph g={.body="Mira is the director. The director owns Pine House. Robin is Nora. Nora is Elara. Mira is a writer."};
    append(&g,atom(HM_PREDICATE,"be","Mira","the director","Mira is the director."));
    append(&g,atom(HM_PREDICATE,"own","The director","Pine House","The director owns Pine House."));
    append(&g,atom(HM_PREDICATE,"be","Robin","Nora","Robin is Nora."));
    append(&g,atom(HM_PREDICATE,"be","Nora","Elara","Nora is Elara."));
    append(&g,atom(HM_PREDICATE,"be","Mira","a writer","Mira is a writer."));
    expand(&g);
    check(find(&g,HM_EQUAL,"equal","the director","Mira",false)!=NULL,"equality inverse");
    proof(&g,find(&g,HM_PREDICATE,"own","Mira","Pine House",false),"Mira is the director.","The director owns Pine House.");
    check(find(&g,HM_EQUAL,"equal","Robin","Elara",false)!=NULL,"equality transitivity");
    check(!find(&g,HM_EQUAL,"equal","Mira","a writer",false),"indefinite copula not identity");
    hm_graph_free(&g);
    g=(HmGraph){.body="Mira is the director. Nora is the director. The director owns Pine House."};
    append(&g,atom(HM_PREDICATE,"be","Mira","the director","Mira is the director."));
    append(&g,atom(HM_PREDICATE,"be","Nora","the director","Nora is the director."));
    append(&g,atom(HM_PREDICATE,"own","The director","Pine House","The director owns Pine House."));
    expand(&g);
    check(!find(&g,HM_PREDICATE,"own","Mira","Pine House",false),"ambiguous description blocked");
    check(!find(&g,HM_EQUAL,"equal","Mira","Nora",false),"ambiguous identity not transitive");
    hm_graph_free(&g);
    g=(HmGraph){.body="Mira is Nora. Mira is not Nora. Nora owns Pine House."};
    append(&g,atom(HM_PREDICATE,"be","Mira","Nora","Mira is Nora."));
    HmFrame f=atom(HM_PREDICATE,"be","Mira","Nora","Mira is not Nora.");f.negative=true;append(&g,f);
    append(&g,atom(HM_PREDICATE,"own","Nora","Pine House","Nora owns Pine House."));expand(&g);
    check(!find(&g,HM_PREDICATE,"own","Mira","Pine House",false),"opposed binding cannot transport");
    check(find(&g,HM_EQUAL,"equal","Mira","Nora",true)&&find(&g,HM_EQUAL,"equal","Mira","Nora",false),"retain identity contradiction");
    hm_graph_free(&g);
}
static void containment(void){
    HmGraph g={.body="Lamp is in Chest. Chest is inside Loft. Shelf is near Loft. Key was in Chest."};
    HmFrame a=atom(HM_PREDICATE,"be","Lamp",NULL,"Lamp is in Chest.");a.role[HM_PLACE]="in Chest";append(&g,a);
    a=atom(HM_PREDICATE,"be","Chest",NULL,"Chest is inside Loft.");a.role[HM_PLACE]="inside Loft";append(&g,a);
    a=atom(HM_PREDICATE,"be","Shelf",NULL,"Shelf is near Loft.");a.role[HM_PLACE]="near Loft";append(&g,a);
    a=atom(HM_PREDICATE,"be","Key",NULL,"Key was in Chest.");a.role[HM_PLACE]="in Chest";a.tense=HM_PAST;append(&g,a);
    expand(&g);
    proof(&g,find(&g,HM_CONTAIN,"contain","Loft","Lamp",false),"Lamp is in Chest.","Chest is inside Loft.");
    bool place=false;for(size_t j=0;j<g.n;j++){HmFrame*x=g.v+j;if(x->role[HM_PLACE]&&hm_same(x->role[HM_SUBJECT],"Lamp")&&chat_equal(x->predicate,"be")&&chat_equal(x->role[HM_PLACE],"in Loft"))place=true;}
    check(place,"composed inverse place");
    check(!find(&g,HM_CONTAIN,"contain","Loft","Shelf",false),"near is not in");
    check(!find(&g,HM_CONTAIN,"contain","Loft","Key",false),"past/present kept separate");
    hm_graph_free(&g);
    g=(HmGraph){.body="Lamp is in Chest. Chest is in Loft. Chest is not in Loft."};
    a=atom(HM_PREDICATE,"be","Lamp",NULL,"Lamp is in Chest.");a.role[HM_PLACE]="in Chest";append(&g,a);
    a=atom(HM_PREDICATE,"be","Chest",NULL,"Chest is in Loft.");a.role[HM_PLACE]="in Loft";append(&g,a);
    a.source="Chest is not in Loft.";a.negative=true;append(&g,a);
    expand(&g);check(!find(&g,HM_CONTAIN,"contain","Loft","Lamp",false),"opposed containment premise");hm_graph_free(&g);
}
static void kin(void){
    HmGraph g={.body="Mira is mother of Nora. Nora is Robin's father. Mira is Elara's parent. Robin is Ken's child. Ken is married to Miko."};
    append(&g,atom(HM_PREDICATE,"be","Mira","mother of Nora","Mira is mother of Nora."));
    append(&g,atom(HM_PREDICATE,"be","Nora","Robin's father","Nora is Robin's father."));
    append(&g,atom(HM_PREDICATE,"be","Mira","Elara's parent","Mira is Elara's parent."));
    append(&g,atom(HM_PREDICATE,"be","Robin","Ken's child","Robin is Ken's child."));
    append(&g,atom(HM_PREDICATE,"be","Ken","married to Miko","Ken is married to Miko."));
    expand(&g);
    check(find(&g,HM_KINSHIP,"parent","Mira","Nora",false)!=NULL,"mother implies parent");
    check(find(&g,HM_KINSHIP,"child","Nora","Mira",false)!=NULL,"parent inverse");
    check(find(&g,HM_KINSHIP,"grandparent","Mira","Robin",false)!=NULL,"grandparent");
    check(find(&g,HM_KINSHIP,"grandchild","Robin","Mira",false)!=NULL,"grandchild inverse");
    check(find(&g,HM_KINSHIP,"sibling","Elara","Nora",false)!=NULL,"shared parent sibling");
    check(find(&g,HM_KINSHIP,"ancestor","Mira","Robin",false)!=NULL,"ancestral composition");
    check(find(&g,HM_KINSHIP,"spouse","Miko","Ken",false)!=NULL,"spouse symmetric");
    check(!find(&g,HM_KINSHIP,"parent","Miko","Robin",false),"spouse does not imply parent");
    check(!find(&g,HM_KINSHIP,"father","Ken","Robin",false),"no gender inference");
    hm_graph_free(&g);
    g=(HmGraph){.body="Mira is not mother of Nora."};HmFrame x=atom(HM_PREDICATE,"be","Mira","mother of Nora","Mira is not mother of Nora.");x.negative=true;append(&g,x);expand(&g);
    check(find(&g,HM_KINSHIP,"mother","Mira","Nora",true)!=NULL,"negative exact kinship");
    check(!find(&g,HM_KINSHIP,"parent","Mira","Nora",true),"negative narrow class does not deny broad class");
    hm_graph_free(&g);
}
static void events(void){
    HmGraph g={.body="Mira gave a key to Nora. Nora lent the book to Elara. Robin bought an apple from Miko. Ken sent a letter to Zane."};
    HmFrame a=atom(HM_PREDICATE,"give","Mira","a key","Mira gave a key to Nora.");a.role[HM_RECIPIENT]="Nora";a.tense=HM_PAST;append(&g,a);
    a=atom(HM_PREDICATE,"lend","Nora","the book","Nora lent the book to Elara.");a.role[HM_RECIPIENT]="Elara";a.tense=HM_PAST;append(&g,a);
    a=atom(HM_PREDICATE,"buy","Robin","an apple","Robin bought an apple from Miko.");a.role[HM_ORIGIN]="from Miko";a.tense=HM_PAST;append(&g,a);
    a=atom(HM_PREDICATE,"send","Ken","a letter","Ken sent a letter to Zane.");a.role[HM_RECIPIENT]="Zane";a.tense=HM_PAST;append(&g,a);
    expand(&g);
    const HmFrame*x=find(&g,HM_TRANSFER,"receive","Nora","a key",false);
    check(x!=NULL,"give inverse");
    check(x&&x->role[HM_ORIGIN]&&chat_equal(x->role[HM_ORIGIN],"from Mira")&&x->tense==HM_PAST,"inverse origin and tense");
    x=find(&g,HM_TRANSFER,"borrow","Elara","the book",false);check(x&&chat_equal(x->role[HM_ORIGIN],"from Nora"),"lend/borrow");
    x=find(&g,HM_TRANSFER,"sell","Miko","an apple",false);check(x&&chat_equal(x->role[HM_RECIPIENT],"Robin"),"buy/sell");
    check(!find(&g,HM_TRANSFER,"receive","Zane","a letter",false),"send does not imply receive");
    hm_graph_free(&g);
    g=(HmGraph){.body="A precedes B. B precedes C. Smoke causes alarm. Alarm causes evacuation."};
    append(&g,atom(HM_BEFORE,"before","A","B","A precedes B."));
    append(&g,atom(HM_BEFORE,"before","B","C","B precedes C."));
    append(&g,atom(HM_CAUSAL,"cause","Smoke","Alarm","Smoke causes alarm."));
    append(&g,atom(HM_CAUSAL,"cause","Alarm","Evacuation","Alarm causes evacuation."));
    expand(&g);proof(&g,find(&g,HM_BEFORE,"before","A","C",false),"A precedes B.","B precedes C.");
    check(find(&g,HM_BEFORE,"after","C","A",false)!=NULL,"temporal inverse");
    check(find(&g,HM_CAUSAL,"effect","Alarm","Smoke",false)!=NULL,"causal inverse");
    check(!find(&g,HM_CAUSAL,"cause","Smoke","Evacuation",false),"causal chain not universal transitivity");
    hm_graph_free(&g);
}
static void boundaries(void){
    HmGraph g={.body="Mira may be in Loft. Nora is near Loft. Robin is certainly in Loft. Mira was called by Nora."};
    HmFrame x=atom(HM_PREDICATE,"be","Mira",NULL,"Mira may be in Loft.");x.role[HM_PLACE]="in Loft";x.scope=HM_MODAL;x.modal="may";append(&g,x);
    x=atom(HM_PREDICATE,"be","Nora",NULL,"Nora is near Loft.");x.role[HM_PLACE]="near Loft";append(&g,x);
    x=atom(HM_PREDICATE,"be","Robin",NULL,"Robin is certainly in Loft.");x.role[HM_PLACE]="in Loft";x.qualifier="certainly";append(&g,x);
    x=atom(HM_PREDICATE,"call","Nora","Mira","Mira was called by Nora.");x.aspect=HM_PASSIVE;x.tense=HM_PAST;append(&g,x);expand(&g);
    check(!find(&g,HM_CONTAIN,"contain","Loft","Mira",false),"modal boundary");
    check(!find(&g,HM_CONTAIN,"contain","Loft","Robin",false),"qualifier boundary");
    bool active=false;for(size_t j=0;j<g.n;j++){const HmFrame*f=g.v+j;if(chat_equal(f->predicate,"call")&&f->derived&&!f->aspect&&hm_same(f->role[HM_SUBJECT],"Nora")&&hm_same(f->role[HM_OBJECT],"Mira"))active=true;}
    check(active,"active/passive semantic participants unchanged");
    hm_graph_free(&g);
}
static void cycles(void){
    HmGraph g={.body="Chest contains Lamp. Lamp contains Chest. Loft contains Chest."};
    append(&g,atom(HM_CONTAIN,"contain","Chest","Lamp","Chest contains Lamp."));
    append(&g,atom(HM_CONTAIN,"contain","Lamp","Chest","Lamp contains Chest."));
    append(&g,atom(HM_CONTAIN,"contain","Loft","Chest","Loft contains Chest."));
    expand(&g);check(!find(&g,HM_CONTAIN,"contain","Loft","Lamp",false),"circular containment blocked");hm_graph_free(&g);
    g=(HmGraph){.body="Mira is Nora's parent. Nora is Mira's parent. Mira is Robin's parent."};
    append(&g,atom(HM_PREDICATE,"be","Mira","Nora's parent","Mira is Nora's parent."));
    append(&g,atom(HM_PREDICATE,"be","Nora","Mira's parent","Nora is Mira's parent."));
    append(&g,atom(HM_PREDICATE,"be","Mira","Robin's parent","Mira is Robin's parent."));
    expand(&g);check(!find(&g,HM_KINSHIP,"grandparent","Nora","Robin",false),"cyclic parentage not composed");hm_graph_free(&g);
    g=(HmGraph){.body="A before B. B before C. C not after B."};
    append(&g,atom(HM_BEFORE,"before","A","B","A before B."));
    append(&g,atom(HM_BEFORE,"before","B","C","B before C."));
    HmFrame x=atom(HM_BEFORE,"after","C","B","C not after B.");x.negative=true;append(&g,x);
    expand(&g);check(!find(&g,HM_BEFORE,"before","A","C",false),"inverse denial visible before composition");hm_graph_free(&g);
}
int main(void){classes();identity();containment();kin();events();boundaries();cycles();printf("HDS relation structures %u/%u\n",pass,cases);return pass==cases?0:1;}
