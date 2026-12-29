/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_raw_proof_valid(const char*,const Evidence*);
#define F(x) bool reading_growth_##x(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*)
F(reciprocal);F(pair_source);F(pair_context);
#undef F
typedef bool(*Provider)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct {const char*b,*q,*v,*proof;bool polar;} Case;
#define A(B,Q,V,P) {B,Q,V,P,false}
#define Y(B,Q,P) {B,Q,"一致",P,true}
#define N(B,Q,P) {B,Q,"反証",P,true}
#define X(B,Q) {B,Q,NULL,NULL,false}

static const Case reciprocal[]={
 A("Nara and Kian greeted each other.","Who did Nara greet?","Kian","Nara and Kian greeted each other."),
 A("Nara and Kian greeted each other.","Who greeted Nara?","Kian","Nara and Kian greeted each other."),
 A("Nara and Kian greeted each other.","Who did Kian greet?","Nara","Nara and Kian greeted each other."),
 A("Nara and Kian greeted each other.","Who greeted Kian?","Nara","Nara and Kian greeted each other."),
 Y("Nara and Kian greeted each other.","Did Nara greet Kian?","Nara and Kian greeted each other."),
 Y("Nara and Kian greeted each other.","Did Kian greet Nara?","Nara and Kian greeted each other."),
 A("Tovin and Sena thanked one another.","Who did Tovin thank?","Sena","Tovin and Sena thanked one another."),
 A("Tovin and Sena thanked one another.","Who thanked Tovin?","Sena","Tovin and Sena thanked one another."),
 A("Nara and Kian talked to each other.","Who did Nara talk to?","Kian","Nara and Kian talked to each other."),
 A("Nara and Kian talked to each other.","To whom did Nara talk?","Kian","Nara and Kian talked to each other."),
 A("Nara and Kian talked to each other.","Who talked to Nara?","Kian","Nara and Kian talked to each other."),
 Y("Nara and Kian talked to each other.","Did Nara talk to Kian?","Nara and Kian talked to each other."),
 A("Nara and Kian cooperate with each other.","Who does Kian cooperate with?","Nara","Nara and Kian cooperate with each other."),
 A("Nara and Kian cooperate with each other.","With whom does Nara cooperate?","Kian","Nara and Kian cooperate with each other."),
 A("Nara and Kian cooperate with each other.","Who cooperates with Kian?","Nara","Nara and Kian cooperate with each other."),
 Y("Nara and Kian cooperate with each other.","Does Nara cooperate with Kian?","Nara and Kian cooperate with each other."),
 A("Neris and Mave wrote to one another.","Who did Neris write to?","Mave","Neris and Mave wrote to one another."),
 A("Neris and Mave wrote to one another.","Who wrote to Mave?","Neris","Neris and Mave wrote to one another."),
 Y("Neris and Mave wrote to one another.","Did Mave write to Neris?","Neris and Mave wrote to one another."),
 A("Dust covered the desk. Kian and Nara helped each other. Rain fell.","Who helped Kian?","Nara","Kian and Nara helped each other."),
 A("The curator and the printer greeted each other.","Who greeted the curator?","the printer","The curator and the printer greeted each other."),
 A("The curator and the printer greeted each other.","Who did the printer greet?","The curator","The curator and the printer greeted each other."),
 X("Nara and Kian greeted each other.","Who does Nara greet?"),
 X("Nara and Kian greeted each other.","Did Nara greet Nara?"),
 X("Nara and Kian greeted each other.","Did Nara greet Tovin?"),
 X("Nara and Kian greeted each other.","Who did Tovin greet?"),
 X("Nara and Kian greeted each other.","Did they greet one another?"),
 X("Nara and Kian talked to each other.","Who did Nara talk with?"),
 X("Nara and Kian talked to each other.","Who did Nara talk?"),
 X("Nara and Kian might greet each other.","Did Nara greet Kian?"),
 X("Nara and Kian did not greet each other.","Did Nara greet Kian?"),
 X("Nara and Kian never greet each other.","Who does Nara greet?"),
 X("Nara and Kian greeted each other. Kian and Nara did not greet each other.","Did Nara greet Kian?"),
 X("Nara and Kian didn't greet each other.","Did Nara greet Kian?"),
 X("Nara and Kian greeted each other. Kian and Nara didn't greet each other.","Did Nara greet Kian?"),
 X("Nara and Kian cooperate with each other. Kian and Nara don't cooperate with each other.","Who does Nara cooperate with?"),
 X("Nara and Kian greeted each other. Nara and Tovin greeted each other.","Who greeted Nara?"),
 X("Nara and Kian and Tovin greeted each other.","Who greeted Nara?"),
 X("Nara and Kian greeted one another. Nara and Tovin greeted one another.","Who did Nara greet?"),
 X("Nara and Nara greeted each other.","Who greeted Nara?"),
 X("Nara or Kian greeted each other.","Who greeted Nara?"),
 X("Nara and Kian greeted each other?","Who greeted Nara?"),
 X("Nara and Kian greeted each other, allegedly.","Who greeted Nara?"),
 X("Nara and Kian planned to greet each other.","Who greeted Nara?"),
};
static const Case pair_source[]={
 A("Kera and Sona visited the museum. The former bought a lantern.","What did Kera buy?","lantern","Kera and Sona visited the museum."),
 A("Kera and Sona visited the museum. The latter bought a lantern.","What did Sona buy?","lantern","The latter bought a lantern."),
 A("Kera and Sona visited the museum. The former bought a lantern. The latter opened the gate.","What did Sona open?","gate","Kera and Sona visited the museum."),
 A("Kera and Sona visited the museum. The former bought a lantern. The latter opened the gate.","What did Kera buy?","lantern","The former bought a lantern."),
 A("Kera and Sona visited the museum. The former bought a lantern. The latter opened the gate.","Who opened the gate?","Sona","The latter opened the gate."),
 A("Kera and Sona visited the museum. The guide thanked the latter.","Who did the guide thank?","Sona","The guide thanked the latter."),
 A("The guide welcomed Kera and Sona. The former repaired a lamp.","What did Kera repair?","lamp","The guide welcomed Kera and Sona."),
 A("The guide welcomed Kera and Sona. The latter repaired a lamp.","What did Sona repair?","lamp","The latter repaired a lamp."),
 A("The visitors were Kera and Sona. The latter repaired a lamp.","Who repaired a lamp?","Sona","The visitors were Kera and Sona."),
 A("The visitors were Kera and Sona. The former lived in Rome.","Where did Kera live?","Rome","The former lived in Rome."),
 Y("Kera and Sona visited the museum. The latter opened the gate.","Did Sona open the gate?","The latter opened the gate."),
 N("Kera and Sona visited the museum. The former did not buy a lantern.","Did Kera buy a lantern?","The former did not buy a lantern."),
 X("Kera and Sona visited the museum. The former bought a lantern.","What did Sona buy?"),
 X("Kera and Sona visited the museum. The latter bought a lantern.","What did Kera buy?"),
 X("Kera and Sona visited the museum. The former mayor bought a lantern.","What did Kera buy?"),
 X("Kera and Sona visited the museum. Rain fell. The former bought a lantern.","What did Kera buy?"),
 X("Kera and Sona visited the museum.\n\nThe former bought a lantern.","What did Kera buy?"),
 X("Kera and Sona and Lera visited the museum. The former bought a lantern.","What did Kera buy?"),
 X("Kera or Sona visited the museum. The former bought a lantern.","What did Kera buy?"),
 X("Kera and Sona might visit the museum. The former bought a lantern.","What did Kera buy?"),
 X("Kera and Sona visited the museum. The former might buy a lantern.","Did Kera buy a lantern?"),
 X("Kera and Sona visited the museum. The guide thanked the latter.","Who did Kera thank?"),
 X("Kera and Sona visited the museum. The former bought a lantern. The former bought a vase.","What did Kera buy?"),
 X("Kera and Sona visited the museum. The former bought a lantern. The former did not buy a lantern.","Did Kera buy a lantern?"),
};
typedef struct {Case x;const char*prior,*answer,*prior_proof;bool complete;} ContextCase;
#define C(B,Q,V,P,OLD,ANS,PROOF) {{B,Q,V,P,false},OLD,ANS,PROOF,true}
#define CY(B,Q,P,OLD,ANS,PROOF) {{B,Q,"一致",P,true},OLD,ANS,PROOF,true}
#define CX(B,Q,OLD,ANS,PROOF) {{B,Q,NULL,NULL,false},OLD,ANS,PROOF,true}
#define B "Kera and Sona visited the museum. Kera bought a lantern. Sona opened the gate."
#define OLD "Who visited the museum?"
#define PROOF "Kera and Sona visited the museum."
static const ContextCase pair_context[]={
 C(B,"What did the former buy?","lantern","Kera bought a lantern.",OLD,"Kera and Sona",PROOF),
 C(B,"What did the latter open?","gate","Sona opened the gate.",OLD,"Kera and Sona",PROOF),
 C(B,"What did the first person buy?","lantern","Kera bought a lantern.",OLD,"Kera and Sona",PROOF),
 C(B,"What did the second person open?","gate","Sona opened the gate.",OLD,"Kera and Sona",PROOF),
 C(B,"And what did the latter open?","gate","Sona opened the gate.",OLD,"Kera and Sona",PROOF),
 CY(B,"Did the former buy a lantern?","Kera bought a lantern.",OLD,"Kera and Sona",PROOF),
 CY(B,"Did the latter open the gate?","Sona opened the gate.",OLD,"Kera and Sona",PROOF),
 C("The lantern and the tray were on display. The lantern was red. The tray was green.","What color was the second item?","green","The tray was green.","What was on display?","The lantern and the tray","The lantern and the tray were on display."),
 C("The lantern and the tray were on display. The lantern was red. The tray was green.","What color was the former?","red","The lantern was red.","What was on display?","The lantern and the tray","The lantern and the tray were on display."),
 CX(B,"What did the former open?",OLD,"Kera and Sona",PROOF),
 CX(B,"What did the latter buy?",OLD,"Kera and Sona",PROOF),
 CX(B,"What did the former and the latter buy?",OLD,"Kera and Sona",PROOF),
 CX(B,"What did the former mayor buy?",OLD,"Kera and Sona",PROOF),
 CX(B,"What did the third person buy?",OLD,"Kera and Sona",PROOF),
 CX(B,"What did the former buy?","Who visited the museum, Kera or Sona?","Kera and Sona",PROOF),
 CX(B,"What did the former buy?",OLD,"Kera or Sona",PROOF),
 CX(B,"What did the former buy?",OLD,"Sona and Kera",PROOF),
 CX(B,"What did the former buy?",OLD,"Kera and Neris",PROOF),
 CX(B,"What did the former buy?",OLD,"Kera and Sona","Kera bought a lantern."),
 CX(B,"What did the former buy?",OLD,"Kera and Sona","Invented source."),
 CX(B,"What did Kera buy?",OLD,"Kera and Sona",PROOF),
 {{B,"What did the former buy?",NULL,NULL,false},OLD,"Kera and Sona",PROOF,false},
 CX("Kera and Sona might visit the museum. Kera bought a lantern.","What did the former buy?",OLD,"Kera and Sona","Kera and Sona might visit the museum."),
 CX("Kera and Sona did not visit the museum. Kera bought a lantern.","What did the former buy?",OLD,"Kera and Sona","Kera and Sona did not visit the museum."),
 CX("Kera and Sona and Neris visited the museum. Kera bought a lantern.","What did the former buy?",OLD,"Kera and Sona and Neris","Kera and Sona and Neris visited the museum."),
};
#undef B
#undef OLD
#undef PROOF
static const char*strip(const char*s){
    if(!strncmp(s,"the ",4)||!strncmp(s,"The ",4))return s+4;
    if(!strncmp(s,"a ",2)||!strncmp(s,"A ",2))return s+2;
    if(!strncmp(s,"an ",3)||!strncmp(s,"An ",3))return s+3;
    if(!strncmp(s,"in ",3)||!strncmp(s,"on ",3)||!strncmp(s,"at ",3))return s+3;
    return s;
}
static bool check(const Knowledge*k,const Case*c,Provider f,const ReadIndex*i,const char*extra){
    Evidence e={0};bool polar=false;const bool ok=f(k,c->b,i,c->q,&e,&polar);
    bool good=ok&&(c->v?(e.n==1&&polar==c->polar&&chat_equal(strip(e.e[0].value),strip(c->v))&&
       reading_raw_proof_valid(c->b,&e)&&strstr(e.e[0].document,c->proof)&&
       (!extra||strstr(e.e[0].document,extra))):!e.n);
    if(!good)fprintf(stderr,"FAIL %s | %s -> %s (%d), expected %s; proof %s\n",c->b,c->q,
        e.n?e.e[0].value:"none",polar,c->v?c->v:"none",e.n?e.e[0].document:"none");
    evidence_free(&e);return good;
}
typedef struct {const char*input,*question,*value,*proof,*binding;} RuntimeCase;
static bool check_ordinary(MdChat*c,const RuntimeCase*t){
    size_t before=c->turn_count;
    MdChatReply r={0};bool ok=md_chat_turn(c,t->input,&r);
    const ResultSet *accepted=&c->reading_index.accepted;
    bool proof=false;
    for(size_t j=0;j<accepted->n;j++){
        const ResultItem*x=accepted->items+j;
        if(x->kind!=RESULT_SOURCE_ANSWER||!x->supplied||!x->subject||
           !chat_equal(x->subject,t->question)||!x->value||!x->document)continue;
        if(chat_equal(strip(x->value),strip(t->value))&&strstr(x->document,t->proof)&&
           (!t->binding||strstr(x->document,t->binding)))proof=true;
    }
    bool good=ok&&r.resolved&&r.text&&chat_equal(strip(r.text),strip(t->value))&&
        r.decision_actions&&!r.web_searches&&c->turn_count==before+1&&accepted->complete&&proof;
    if(!good)fprintf(stderr,"FAIL ordinary %s -> %s, expected %s, resolved=%d, source proof match=%d\n",
        t->input,r.text?r.text:"none",t->value,r.resolved,proof);
    md_chat_reply_free(&r);return good;
}
#define O(B,Q,V,P) {"Passage: " B "\nQuestion: " Q,Q,V,P,NULL}
#define OP(B,Q,V,P,BIND) {"Passage: " B "\nQuestion: " Q,Q,V,P,BIND}
#define FOLLOW(Q,V,P,BIND) {Q,Q,V,P,BIND}
#define PAIR "Kera and Sona visited the museum. Kera bought a lantern. Sona opened the gate."
static const RuntimeCase ordinary[]={
 O("Nara and Kian greeted each other.","Who greeted Kian?","Nara","Nara and Kian greeted each other."),
 O("Nara and Kian greeted each other.","Who did Nara greet?","Kian","Nara and Kian greeted each other."),
 OP("Kera and Sona visited the museum. The former bought a lantern. The latter opened the gate.","Who opened the gate?","Sona","The latter opened the gate.","Kera and Sona visited the museum."),
 OP("Kera and Sona visited the museum. The guide thanked the latter.","Who did the guide thank?","Sona","The guide thanked the latter.","Kera and Sona visited the museum."),
 O("Nara and Kian greeted each other.","Did Nara greet Kian?","Yes","Nara and Kian greeted each other."),
 O("Nara and Kian talked to each other.","To whom did Nara talk?","Kian","Nara and Kian talked to each other."),
 OP("Kera and Sona visited the museum. The former bought a lantern.","What did Kera buy?","lantern","The former bought a lantern.","Kera and Sona visited the museum."),
 OP("Kera and Sona visited the museum. The former bought a lantern. The latter opened the gate.","What did Sona open?","gate","The latter opened the gate.","Kera and Sona visited the museum."),
 O(PAIR,"Who visited the museum?","Kera and Sona","Kera and Sona visited the museum"),
 FOLLOW("What did the former buy?","lantern","Kera bought a lantern.","Kera and Sona visited the museum"),
 O(PAIR,"Who visited the museum?","Kera and Sona","Kera and Sona visited the museum"),
 FOLLOW("What did the latter open?","gate","Sona opened the gate.","Kera and Sona visited the museum"),
};
#undef O
#undef OP
#undef FOLLOW
#undef PAIR
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    ReadIndex empty={0};size_t pass=0,total=0;
#define TEST(x) do{size_t local=0,n=sizeof x/sizeof *x;for(size_t j=0;j<n;j++)local+=check(&k,x+j,reading_growth_##x,&empty,NULL);printf(#x " %zu/%zu\n",local,n);pass+=local;total+=n;}while(0)
    TEST(reciprocal);TEST(pair_source);
#undef TEST
    size_t local=0,n=sizeof pair_context/sizeof *pair_context;
    for(size_t j=0;j<n;j++){
        const ContextCase*c=pair_context+j;ReadIndex i={0};i.limited=true;i.accepted.complete=c->complete;
        i.recent_question=chat_dup(c->prior);i.recent_answer=chat_dup(c->answer);
        assert(result_add_source_answer(&i.accepted,c->prior,c->answer,"fixture",c->prior_proof));
        local+=check(&k,&c->x,reading_growth_pair_context,&i,c->prior_proof);reading_index_free(&i);
    }
    printf("pair_context %zu/%zu\n",local,n);pass+=local;total+=n;
    kb_close(&k);
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);if(!c)return 2;
    local=0;n=sizeof ordinary/sizeof *ordinary;
    for(size_t j=0;j<n;j++)local+=check_ordinary(c,ordinary+j);
    md_chat_close(c);
    printf("ordinary context growth %zu/%zu\n",local,n);pass+=local;total+=n;
    printf("context growth %zu/%zu\n",pass,total);return pass==total?0:1;
}
