/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
/* Synthetic source-local report observations. The report content must
 * never become a fact or lose its independent actor/receiver. */
typedef struct {const char*body,*question,*answer,*second;} Case;
static bool run(const Knowledge*k,const Case*c){
    DocGraph*d=NULL;HmGraph g={.body=c->body};HmRequests r={0};Evidence e={0};
    bool ok=doc_graph_build(k,c->body,&d)&&hm_observe_docgraph(d,&g)&&hm_observe_reports(k,c->body,&g)&&
        hm_request_docgraph(k,d,c->question,&r)&&hm_report_surface_request(k,c->question,&r);
    doc_graph_free(d);bool limited=false;
    for(size_t j=0;j<r.n&&ok;j++)if(hm_report_applicable(&r.v[j]))ok=hm_report_project(k,&g,r.v+j,&e,&limited);
    bool first=false,second=false;for(size_t j=0;j<e.n;j++){
        if(c->answer&&chat_equal(c->answer,e.e[j].value))first=true;
        if(c->second&&chat_equal(c->second,e.e[j].value))second=true;
        if(!hm_source_valid(c->body,e.e[j].document))ok=false;
    }
    ok=ok&&!limited&&(c->answer?(first&&(!c->second||second)&&e.n==(c->second?2u:1u)):!e.n);
    if(!ok){
        printf("FAIL %s | %s ->",c->body,c->question);
        for(size_t j=0;j<e.n;j++)printf(" [%s]",e.e[j].value);
        printf("\n");
    }
    evidence_free(&e);hm_requests_free(&r);hm_graph_free(&g);return ok;
}
static bool containment(const Knowledge*k){
    const char*s="Mira said that the lamp was on.";
    HmGraph g={.body=s};bool ok=hm_observe_reports(k,s,&g)&&g.n==1;
    if(ok){const HmFrame*f=g.v;
        ok=f->scope==HM_ASSERT&&f->speech&&f->tense==HM_PAST&&chat_equal(f->predicate,"say")&&
           chat_equal(f->role[HM_SUBJECT],"Mira")&&chat_equal(f->role[HM_COMPLEMENT],"that the lamp was on")&&
           hm_source_valid(s,f->source);
    }
    hm_graph_free(&g);return ok;
}
static bool no_quoted_inner(const Knowledge*k){
    const char*s="Nora said, \"The bell rang. Hana reported the bridge was open.\"";
    HmGraph g={.body=s};bool ok=hm_observe_reports(k,s,&g)&&!g.n;
    hm_graph_free(&g);return ok;
}
static const Case cases[]={
    {"Nora said that the gate was closed.","What did Nora say?","the gate was closed",NULL},
    {"Nora told Pat that the gate was closed.","What did Nora tell Pat?","the gate was closed",NULL},
    {"Nora told Pat that the gate was closed.","Who did Nora tell?","Pat",NULL},
    {"Nora said that the gate was closed.","Who said that the gate was closed?","Nora",NULL},
    {"Nora told Pat that the gate was closed.","Did Nora tell Pat that the gate was closed?","一致",NULL},
    {"Nora did not say that the gate was closed.","Did Nora say that the gate was closed?","反証",NULL},
    {"Nora did not say that the gate was closed.","Did Nora say?",NULL,NULL},
    {"Nora said nothing.","Did Nora say?",NULL,NULL},
    {"Nora told Pat that the gate was closed.","What did Nora tell Hana?",NULL,NULL},
    {"Nora told Pat that the gate was closed.","Did Nora tell Pat that the gate was open?",NULL,NULL},
    {"Nora said that the gate was closed.","What does Nora say?",NULL,NULL},
    {"Nora says that the gate is closed.","What does Nora say?","the gate is closed",NULL},
    {"Nora thought that the gate was closed.","What did Nora think?","the gate was closed",NULL},
    {"Nora decided to close the latch.","What did Nora decide to do?","close the latch",NULL},
    {"Nora promised to close the latch.","What did Nora promise?","to close the latch",NULL},
    {"Nora asked Pat whether the gate was closed.","What did Nora ask Pat?","whether the gate was closed",NULL},
    {"Nora felt upset.","How did Nora feel?","upset",NULL},
    {"If Mira arrived, Nora said that the gate was closed.","What did Nora say?",NULL,NULL},
    {"Nora might say that the gate was closed.","What did Nora say?",NULL,NULL},
    {"Nora said that the gate was closed.","Was the gate closed?",NULL,NULL},
    {"Nora said that the latch was broken. Nora said that the bell rang.","What did Nora say?","the latch was broken","the bell rang"},
    {"Nora said that the gate was closed. Pat thought that the latch was broken.","What did Pat think?","the latch was broken",NULL},
    {"Nora said that the gate was not closed.","What did Nora say?","the gate was not closed",NULL},
    {"Nora said that the gate was not closed.","Did Nora say that the gate was closed?",NULL,NULL},
    {"The guard who said that the gate was closed left.","What did the guard who say?",NULL,NULL},
    {"Nora said, \"The gate was closed.\"","What did Nora say?","The gate was closed.",NULL},
};
int main(void){
    Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 1;
    size_t n=0,pass=0;for(size_t j=0;j<sizeof cases/sizeof*cases;j++){n++;if(run(&k,cases+j))pass++;}
    n++;if(containment(&k))pass++;else puts("FAIL matrix/content observation");
    n++;if(no_quoted_inner(&k))pass++;else puts("FAIL inner quote observation");
    {const char*s="Nora said, \"Unclosed quotation";HmGraph g={.body=s};
     n++;if(hm_observe_reports(&k,s,&g)&&g.limited&&!g.n)pass++;else puts("FAIL incomplete quotation limit");hm_graph_free(&g);}
    printf("HDS report %zu/%zu\n",pass,n);kb_close(&k);return pass==n?0:1;
}
