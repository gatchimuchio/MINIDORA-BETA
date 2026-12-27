/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_raw_proof_valid(const char*,const Evidence*);
#define P(x) bool reading_exp5_ref_##x(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*)
P(chain);P(possessive);P(definite);P(ellipsis);P(quote);
#undef P
typedef bool(*Fn)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*body,*query,*value;bool polar;}Case;
#define A(B,Q,V) {B,Q,V,false}
#define Y(B,Q) {B,Q,"一致",true}
#define N(B,Q) {B,Q,"反証",true}
#define X(B,Q) {B,Q,NULL,false}
static const Case chain[]={
 A("The boy met the woman. She repaired the lamp.","What did the woman repair?","lamp"),
 A("The boy met the woman. She repaired the lamp. He opened the door.","What did the boy open?","door"),
 A("Mara was a woman. The boy arrived. She repaired the lamp.","What did Mara repair?","lamp"),
 A("The boy found a lamp. Colin repaired it.","What did Colin repair?","lamp"),
 A("The boy met the woman. The boy thanked her.","Who did the boy thank?","woman"),
 A("The boy met the woman. She thanked him.","Who did the woman thank?","boy"),
 A("The boys arrived. They repaired a lamp.","What did the boys repair?","lamp"),
 A("The woman arrived. She repaired a lamp.","Who repaired a lamp?","woman"),
 A("The boy met the woman. She repaired a lamp. She sold a vase.","What did the woman sell?","vase"),
 Y("The boy met the woman. She repaired a lamp.","Did the woman repair a lamp?"),
 N("The boy met the woman. She did not repair a lamp.","Did the woman repair a lamp?"),
 A("The apprentice varnished a chair. It crumbled.","What crumbled?","chair"),
 X("Mara met Colin. She bought a lamp.","What did Mara buy?"),
 X("The teacher met the boy. He opened a door.","What did the boy open?"),
 X("The boy found a lamp and a vase. Colin repaired it.","What did Colin repair?"),
 X("The boy met the woman.\n\nShe repaired a lamp.","What did the woman repair?"),
 X("The boy met the woman. She might repair a lamp.","Did the woman repair a lamp?"),
 X("The boy met the woman. She repaired a lamp.","What did the boy repair?"),
};
static const Case possessive[]={
 A("The boy arrived. His father was a doctor.","What was the boy's father?","doctor"),
 A("Mara was a woman. Her son was Colin.","Who was Mara's son?","Colin"),
 A("The woman met the boy. His father was a doctor.","What was the boy's father?","doctor"),
 A("The boy arrived. His dog was black.","What color was the boy's dog?","black"),
 Y("The boy had a lamp. His lamp was broken.","Was the boy's lamp broken?"),
 A("The boy arrived. His father worked in Paris.","Where did the boy's father work?","Paris"),
 X("The teacher met the boy. His father was a doctor.","What was the boy's father?"),
 X("Mara met Colin. Her son was Finn.","Who was Mara's son?"),
 X("The boy arrived.\n\nHis father was a doctor.","What was the boy's father?"),
 X("The boy arrived. His father might be a doctor.","What was the boy's father?"),
 X("The boy arrived. His father was a doctor.","What was the woman's father?"),
};
static const Case definite[]={
 A("Mara was a doctor. The doctor bought a lamp.","What did Mara buy?","lamp"),
 A("Mara, a doctor, arrived. The doctor repaired a lamp.","What did Mara repair?","lamp"),
 A("Mara was a young doctor. The doctor bought a lamp.","What did Mara buy?","lamp"),
 A("Mara was a doctor. Colin visited the doctor.","Who did Colin visit?","Mara"),
 A("The doctor was Mara. The doctor bought a lamp.","What did Mara buy?","lamp"),
 A("Mara was a teacher. The teacher worked in Paris.","Where did Mara work?","Paris"),
 Y("Mara was a doctor. The doctor repaired a lamp.","Did Mara repair a lamp?"),
 N("Mara was a doctor. The doctor did not repair a lamp.","Did Mara repair a lamp?"),
 X("Mara was a doctor. Colin was a doctor. The doctor bought a lamp.","What did Mara buy?"),
 X("Mara was a doctor. A doctor arrived. The doctor bought a lamp.","What did Mara buy?"),
 X("Mara was a doctor. The young doctor bought a lamp.","What did Mara buy?"),
 X("Mara was a teacher. The doctor bought a lamp.","What did Mara buy?"),
 X("Mara was a doctor.\n\nThe doctor bought a lamp.","What did Mara buy?"),
 X("Mara might be a doctor. The doctor bought a lamp.","What did Mara buy?"),
 X("Neri was a technician. Neri was not a technician. The technician calibrated a compass.","What did Neri calibrate?"),
 X("Mara was a doctor. Mara wasn't a doctor. The doctor bought a lamp.","What did Mara buy?"),
 X("Iona is a supervisor. The supervisor inspected a valve.","What did Iona inspect?"),
};
static const Case ellipsis[]={
 Y("Mara bought a lamp. Colin did too.","Did Colin buy a lamp?"),
 Y("Mara bought a lamp. So did Colin.","Did Colin buy a lamp?"),
 N("Mara bought a lamp. Colin did not.","Did Colin buy a lamp?"),
 N("Mara bought a lamp. Colin didn't.","Did Colin buy a lamp?"),
 N("Mara did not buy a lamp. Colin didn't either.","Did Colin buy a lamp?"),
 N("Mara did not buy a lamp. Neither did Colin.","Did Colin buy a lamp?"),
 A("Mara was a doctor. Colin was too.","What was Colin?","doctor"),
 N("Mara is a doctor. Colin is not.","Is Colin a doctor?"),
 Y("Mara owns a lamp. Colin does too.","Does Colin own a lamp?"),
 Y("Mara can swim. Colin can too.","Can Colin swim?"),
 A("Mara repaired a lamp. Colin did too.","What did Colin repair?","lamp"),
 A("Mara lived in Paris. So did Colin.","Where did Colin live?","Paris"),
 X("Mara bought a lamp. Colin was too.","Did Colin buy a lamp?"),
 X("Mara bought a lamp and repaired a door. Colin did too.","Did Colin buy a lamp?"),
 X("Mara bought a lamp.\n\nColin did too.","Did Colin buy a lamp?"),
 X("Mara did not buy a lamp. So did Colin.","Did Colin buy a lamp?"),
 X("Mara bought a lamp. Colin did too.","Did Mara buy a lamp?"),
};
static const Case quote[]={
 A("Mara said, \"I bought a lamp.\"","What did Mara say she bought?","lamp"),
 A("\"I bought a lamp,\" Mara said.","What did Mara say she bought?","lamp"),
 A("\"I bought a lamp,\" said Mara.","What did Mara say she bought?","lamp"),
 A("Mara said, “I live in Rome.”","Where did Mara say she lived?","Rome"),
 A("Mara said, \"I am a doctor.\"","What did Mara say she was?","doctor"),
 A("Mara claimed, \"I bought a lamp.\"","What did Mara claim she bought?","lamp"),
 Y("Mara said, \"I bought a lamp.\"","Did Mara say she bought a lamp?"),
 N("Mara said, \"I did not buy a lamp.\"","Did Mara say she bought a lamp?"),
 A("Mara told Colin, \"I bought a lamp.\"","What did Mara tell Colin she bought?","lamp"),
 A("Mara said, \"I bought a lamp on Monday.\"","When did Mara say she bought a lamp?","Monday"),
 X("Mara said, \"I bought a lamp.\"","What did Mara buy?"),
 X("Mara said, \"I bought a lamp.\"","What did Colin say he bought?"),
 X("Mara said, \"Colin bought a lamp.\"","What did Mara say she bought?"),
 X("Mara said, \"I bought a lamp.\" Mara said, \"I bought a vase.\"","What did Mara say she bought?"),
 X("The girl said, \"I bought a lamp.\"","What did the girl say he bought?"),
 X("Mara told Colin, \"I bought a lamp.\"","What did Mara tell Finn she bought?"),
 X("Mara said, \"I bought a lamp,\" Colin said.","What did Mara say she bought?"),
};
static const char*strip(const char*s){if(!strncmp(s,"the ",4)||!strncmp(s,"The ",4))return s+4;if(!strncmp(s,"a ",2)||!strncmp(s,"A ",2))return s+2;if(!strncmp(s,"an ",3)||!strncmp(s,"An ",3))return s+3;if(!strncmp(s,"in ",3)||!strncmp(s,"on ",3)||!strncmp(s,"at ",3))return s+3;return s;}
static size_t test(Knowledge*k,const char*name,const Case*c,size_t n,Fn f){
    size_t pass=0;ReadIndex i={0};i.limited=true;
    for(size_t j=0;j<n;j++){
        Evidence e={0};bool p=false;bool ok=f(k,c[j].body,&i,c[j].query,&e,&p);
        bool good=ok&&(c[j].value?(p==c[j].polar&&e.n==1&&chat_equal(strip(e.e[0].value),strip(c[j].value))&&reading_raw_proof_valid(c[j].body,&e)):!e.n);
        if(!good)fprintf(stderr,"FAIL %s %zu [%s] => %s (%d) expected %s\n",name,j+1,c[j].query,e.n?e.e[0].value:"<none>",p,c[j].value?c[j].value:"<none>");
        pass+=good;evidence_free(&e);
    }
    printf("%s %zu/%zu\n",name,pass,n);return pass;
}
int main(void){
 Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));size_t total=0,pass=0;
 #define T(x) total+=sizeof x/sizeof*x;pass+=test(&k,#x,x,sizeof x/sizeof*x,reading_exp5_ref_##x)
 T(chain);T(possessive);T(definite);T(ellipsis);T(quote);
 #undef T
 kb_close(&k);printf("source reference %zu/%zu\n",pass,total);return pass==total?0:1;
}
