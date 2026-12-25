#include "../src/chat_internal.h"
#include <assert.h>
size_t reading_query_projections(const Knowledge*,const char*,char**,size_t);
bool reading_explanation_query(const Knowledge*,const char*,const char*,Evidence*);
int main(void){
 Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
 struct{const char*q,*expected;} p[]={
 {"According to the story, where did Nina go?","where did Nina go?"},
 {"Can you tell me where Nina was born?","where was Nina born?"},
 {"What is Ada's age?","How old is Ada?"},
 {"What is the height of the tower?","How tall is the tower?"},
 {"What is the name of the town?","What is the town called?"},
 {"What kind of animal was the creature?","What animal was the creature?"},
 {"Who was the person who closed the door?","Who closed the door?"},
 {"In which year did the factory open?","which year did the factory open?"},
 {"Where's the box?","Where is the box?"},
 {"Didn't Ada go?","did not Ada go?"},
 {"What is the age of the boy?","What is the boy's age?"},
 {"What did Mina buy in the market? ",NULL},
 {"What did Mina tell Riku about where Ada lived?",NULL}
 };
 int fail=0;for(size_t i=0;i<sizeof p/sizeof*p;i++){
 char*out[12]={0};size_t n=reading_query_projections(&k,p[i].q,out,12);bool found=false;
 for(size_t j=0;j<n;j++){if(p[i].expected&&chat_equal(p[i].expected,out[j]))found=true;free(out[j]);}
 bool pass=p[i].expected?found:n==0;printf("%s projection %s (%zu)\n",pass?"PASS":"FAIL",p[i].q,n);fail+=!pass;}
 struct{const char*b,*q,*v;} ca[]={
 {"Mira stayed home because the weather was awful.","Why did Mira stay home?","the weather was awful"},
 {"Because the road was flooded, the bus stopped.","Why did the bus stop?","the road was flooded"},
 {"The road was flooded. Therefore the bus stopped.","Why did the bus stop?","The road was flooded"},
 {"The office closed due to a shortage of staff.","Why did the office close?","a shortage of staff"},
 {"The road flooded. Consequently the bus stopped.","What was the result of the road flooding?","the bus stopped"},
 {"Nora went outside in order to catch the bus.","Why did Nora go outside?","in order to catch the bus"},
 {"Nora opened the crate by cutting the tape.","How did Nora open the crate?","by cutting the tape"},
 {"Nora opened the door using a small metal key.","How did Nora open the door?","using a small metal key"},
 {"Nora stayed home because she was ill. Mira stayed home because her car broke down.","Why did Mira stay home?","her car broke down"},
 {"The bus stopped. The road flooded.","Why did the bus stop?",NULL},
 {"The bus might stop because the road flooded.","Why did the bus stop?",NULL},
 {"Nora went outside because she was tired.","Why did Mira go outside?",NULL},
 {"Nora opened the crate by cutting the tape.","Where did Nora open the crate?",NULL},
 {"The truck failed because the motor broke. The truck failed because the battery died.","Why did the truck fail?",NULL},
 {"The worker spoke to the visitor, so he sat down.","Why did the worker sit down?",NULL}
 };
 for(size_t i=0;i<sizeof ca/sizeof*ca;i++){Evidence e={0};bool ok=reading_explanation_query(&k,ca[i].b,ca[i].q,&e);const char*v=e.n?e.e[0].value:NULL;bool pass=ok&&((!v&&!ca[i].v)||(v&&ca[i].v&&chat_equal(v,ca[i].v)));printf("%s explain %s -> %s expected %s\n",pass?"PASS":"FAIL",ca[i].q,v?v:"none",ca[i].v?ca[i].v:"none");fail+=!pass;evidence_free(&e);}
 kb_close(&k);return fail!=0;
}
