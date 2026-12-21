/* SPDX-License-Identifier: Apache-2.0 */
#include "移植.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define LIST(...) ((MdStrings){(const char *const[]){__VA_ARGS__},sizeof((const char *const[]){__VA_ARGS__})/sizeof(char*)})
static bool valid(const char *node,void *ctx){return !ctx||strcmp(node,ctx);}
static bool approved(const void *v,void *ctx){(void)ctx;return v!=NULL;}
static bool proved(const void *a,const void *b,void *ctx){(void)a;(void)b;return ctx!=NULL;}
static const void *produce(void *ctx){return ctx;}
int main(void){
    MdEdge edges[]={{"資料:a","認識:b"},{"認識:b","成果:c"},{"成果:c","認識:b"}};
    MdSet result;bool ok;
    assert(md_reachable(LIST("資料:a"),edges,3,false,&result)==MD_OK&&result.count==2);
    md_set_free(&result);
    assert(md_graph_closed(LIST("成果:c"),edges,3,valid,NULL,&ok)==MD_OK&&!ok);
    assert(md_graph_closed(LIST("成果:c"),edges,2,valid,NULL,&ok)==MD_OK&&ok);
    assert(md_graph_closed(LIST("成果:c"),edges,2,valid,"資料:a",&ok)==MD_OK&&!ok);
    MdDocument doc={"D","v1","sig"};
    MdSource evidence={"D","v1","sig"};
    MdRecognition facts[]={
        {.id="a",.kind=MD_CONFIRMED,.evidence=&evidence,.evidence_count=1,.verification_contract="v1"},
        {.id="b",.kind=MD_CONFIRMED,.dependencies=LIST("a"),.verification_contract="v1"}};
    MdRecognitionState state={facts,2,&doc,1,{0}};
    assert(md_recognition_valid(&state,"b",&ok)==MD_OK&&ok);
    doc.version="v2";
    assert(md_recognition_valid(&state,"b",&ok)==MD_OK&&!ok);
    doc.version="v1";state.reevaluation=LIST("認識:a");
    assert(md_recognition_valid(&state,"b",&ok)==MD_OK&&!ok);
    assert(md_permission("read",LIST("read"),LIST("network"),(MdStrings){0})==MD_POLICY_RESTRICTION);
    assert(md_permission("read",(MdStrings){0},LIST("network"),(MdStrings){0})==MD_PERMISSION_RESTRICTION);
    assert(md_permission("read",(MdStrings){0},LIST("network"),LIST("network"))==MD_ALLOWED);
    MdEnvelope envelope;int baseline=1,extension=2;
    assert(md_nonregression(&baseline,approved,produce,approved,proved,&extension,&envelope)==MD_OK);
    assert(envelope.baseline_locked&&!envelope.extension_adopted&&envelope.extension==NULL);
    assert(md_nonregression(NULL,approved,produce,approved,proved,&extension,&envelope)==MD_OK&&envelope.extension_adopted);
    assert(md_superior_evidence(&baseline,&extension,approved,approved,proved,NULL,&envelope)==MD_OK&&envelope.baseline_locked);
    assert(md_superior_evidence(&baseline,&extension,approved,approved,proved,&extension,&envelope)==MD_OK&&envelope.extension_adopted);
    MdActionSpec specs[]={
        {.id="make",.outputs=LIST("成果:intermediate"),.cost=2},
        {.id="consume",.inputs=LIST("成果:intermediate"),.outputs=LIST("状態:done","残差:missing"),.cost=1},
        {.id="unrelated",.outputs=LIST("状態:other"),.complete_contract=true,.cost=1},
        {.id="unmapped"}};
    MdPurposeRoute route;
    assert(md_purpose_route(LIST("状態:done"),specs,4,&route)==MD_OK&&route.related.count==2&&route.unrelated.count==1&&route.unconstructed.count==1);
    md_purpose_route_free(&route);
    MdPlan plan;
    assert(md_plan((MdStrings){0},LIST("残差:missing"),LIST("状態:done"),(MdStrings){0},(MdStrings){0},
                   specs,4,12,100,10,NULL,NULL,&plan)==MD_OK);
    assert(plan.actions.count==2&&strcmp(plan.actions.items[0],"make")==0&&strcmp(plan.actions.items[1],"consume")==0&&plan.cost==3);
    md_plan_free(&plan);
    assert(md_plan((MdStrings){0},LIST("残差:missing"),LIST("状態:done"),(MdStrings){0},(MdStrings){0},
                   specs,4,12,100,2,NULL,NULL,&plan)==MD_OK&&plan.actions.count==0&&plan.truncated);
    md_plan_free(&plan);
    puts("C17 port contract tests passed");
}
