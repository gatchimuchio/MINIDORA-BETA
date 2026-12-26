/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_meaning.h"
#include <assert.h>
static unsigned n,pass;
#define C(x) do{n++;if(x)pass++;else fprintf(stderr,"FAIL HDS continuity line %d: %s\n",__LINE__,#x);}while(0)
static bool frame_proof(const HmGraph*g,const HmFrame*f){
    return f->source_positioned&&f->source_offset<=strlen(g->body)&&f->source&&
        strlen(f->source)<=strlen(g->body)-f->source_offset&&
        !memcmp(g->body+f->source_offset,f->source,strlen(f->source))&&
        (!f->derived||(f->parent[0]<(size_t)(f-g->v)&&f->parent[1]<(size_t)(f-g->v)));
}
static void query(const Knowledge*k,const char*body,const char*q,const char*old,const char*want){
    HmGraph g={.body=body};DocGraph*d=NULL;HmRequests r={0};Evidence e={0};bool p=false,c=false;
    C(doc_graph_build(k,body,&d)&&hm_observe_docgraph(d,&g)&&hm_request_docgraph(k,d,q,&r));
    C(hm_project_requests(k,&g,&r,&e,&p,&c));
    if(old)C(e.n==1&&chat_equal(e.e[0].value,old));else C(!e.n);
    evidence_free(&e);
    C(hm_observe_relative_views(k,body,&g)&&hm_expand_source_continuity(k,&g));
    C(hm_project_requests(k,&g,&r,&e,&p,&c));
    if(want)C(e.n==1&&!c&&chat_equal(e.e[0].value,want)&&hm_source_valid(body,e.e[0].document));else C(!e.n);
    for(size_t j=0;j<g.n;j++)if(g.v[j].derived&&g.v[j].source_positioned)C(frame_proof(&g,g.v+j));
    if(want&&(!e.n||!chat_equal(e.e[0].value,want)))fprintf(stderr,"%s | %s got %s\n",body,q,e.n?e.e[0].value:"(none)");
    evidence_free(&e);hm_requests_free(&r);hm_graph_free(&g);doc_graph_free(d);
}
static void relative(const Knowledge*k){
    const char*body="The lantern that Mira bought was red. She cleaned it.";
    HmGraph g={.body=body};DocGraph*d=NULL;C(doc_graph_build(k,body,&d)&&hm_observe_docgraph(d,&g)&&hm_observe_relative_views(k,body,&g)&&hm_expand_source_continuity(k,&g));
    bool rel=false,continuity=false;
    for(size_t j=0;j<g.n;j++){
        HmFrame*f=g.v+j;
        if(f->projection&&frame_proof(&g,f)&&chat_equal(f->predicate,"buy")&&chat_equal(f->role[HM_SUBJECT],"Mira")&&chat_equal(f->role[HM_OBJECT],"The lantern"))rel=true;
        if(f->derived&&frame_proof(&g,f)&&chat_equal(f->predicate,"clean")&&chat_equal(f->role[HM_SUBJECT],"Mira")&&chat_equal(f->role[HM_OBJECT],"The lantern"))continuity=true;
    }
    C(rel);C(continuity);hm_graph_free(&g);doc_graph_free(d);
}
static void barriers(const Knowledge*k){
    const char*cases[]={"Mira found a lamp.\n\nShe opened the gate.",
        "Mira found a lamp. \"Lani opened the door. She ran home.\" She opened the gate.",
        "Mira said that Lani carried the lamp. She opened the gate.",
        "Mira was a pilot. The pilot opens the gate.",
        "Mira is a pilot. Lani is a pilot. The pilot opened the gate.",
        "A painter found a lamp. A painter bought a key. He opened the gate."};
    for(size_t i=0;i<sizeof cases/sizeof*cases;i++){
        HmGraph g={.body=cases[i]};DocGraph*d=NULL;
        C(doc_graph_build(k,g.body,&d)&&hm_observe_docgraph(d,&g)&&hm_observe_relative_views(k,g.body,&g)&&hm_expand_source_continuity(k,&g));
        bool derived=false;for(size_t j=0;j<g.n;j++){const HmFrame*f=g.v+j;if(f->derived&&chat_equal(f->predicate,"open")&&chat_equal(f->role[HM_OBJECT],"the gate"))derived=true;}
        C(!derived);hm_graph_free(&g);doc_graph_free(d);
    }
    const char*s="Mira found a lamp. She opens the gate.";HmGraph g={.body=s};DocGraph*d=NULL;
    C(doc_graph_build(k,s,&d)&&hm_observe_docgraph(d,&g)&&hm_expand_source_continuity(k,&g));
    bool present=false,past=false;for(size_t j=0;j<g.n;j++){const HmFrame*f=g.v+j;if(f->derived&&chat_equal(f->predicate,"open")){present|=f->tense==HM_PRESENT;past|=f->tense==HM_PAST;}}
    C(present&&!past);hm_graph_free(&g);doc_graph_free(d);
}
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const char*b="Mira found a copper key. It was small. She opened the gate with it.";
    query(&k,b,"Who opened the gate?",NULL,"Mira");
    query(&k,b,"What did Mira open?",NULL,"the gate");
    query(&k,b,"Did a copper key open the gate?","一致",NULL);
    query(&k,"Mira is a sailor. The sailor owns a boat. She painted it.","What did Mira paint?",NULL,"a boat");
    query(&k,"Mira met Lani. She opened the door.","Who opened the door?",NULL,NULL);
    query(&k,"Mira carried a lamp. She did not open the door.","Did Mira open the door?","反証","反証");
    relative(&k);barriers(&k);
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};MdChat*c=md_chat_open(&cfg);assert(c);
    MdChatReply r={0};C(md_chat_turn(c,"Passage: Mira found a copper key. It was small. She opened the gate with it.\nQuestion: Who opened the gate?",&r)&&r.resolved&&r.text&&strstr(r.text,"Mira")&&r.decision_actions&&!r.web_searches);
    if(!r.resolved||!r.text||!strstr(r.text,"Mira"))fprintf(stderr,"public: %s\n",r.text?r.text:"(none)");
    md_chat_reply_free(&r);md_chat_close(c);kb_close(&k);printf("HDS source continuity %u/%u\n",pass,n);return pass==n?0:1;
}
