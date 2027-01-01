/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include "../src/chat_hds_meaning.h"
#include <assert.h>
static size_t total,failures;
static void turn(MdChat*c,const char*input,const char*value){
 MdChatReply reply={0};bool ok=md_chat_turn(c,input,&reply);
 bool pass=ok&&reply.resolved&&reply.text&&hm_same(reply.text,value);
 total++;if(!pass){failures++;printf("FAIL %zu [%s] <= [%s] expected [%s]\n",total,reply.text?reply.text:"",input,value);}
 md_chat_reply_free(&reply);
}
static MdChat*open_chat(void){
 MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
 MdChat*c=md_chat_open(&cfg);assert(c);return c;
}
static void passage(const char*b,const char*q,const char*v){
 MdChat*c=open_chat();ChatBuf input={0};assert(cb_fmt(&input,"Passage: %s\nQuestion: %s",b,q));
 turn(c,input.s,v);free(input.s);md_chat_close(c);
}
int main(void){
 const char*causal="The motor failed. Therefore, the rotor stopped. Consequently, the machine shut down. As a result, the operator evacuated the room.";
 passage(causal,"What was the final consequence of The motor failed?","the operator evacuated the room");
 passage(causal,"What was the original cause of the operator evacuated the room?","The motor failed");
 const char*sequence="Initially, Mara inspected a pipe. Next, Mara installed a gasket. Later, Mara tested a valve. Finally, Mara closed the cabinet.";
 passage(sequence,"What happened two steps after Mara inspected a pipe?","Mara tested a valve");
 passage(sequence,"What happened between Mara inspected a pipe and Mara closed the cabinet?","Mara installed a gasket; Mara tested a valve");
 passage(sequence,"How many events are described between Mara inspected a pipe and Mara closed the cabinet?","2");
 passage("If the motor fails, the rotor stops. If the rotor stops, the air cools. The motor fails.",
  "What ultimately follows from The motor fails?","the air cools");
 passage("Mara is also known as Leto. Leto is also called Siri. Siri lives in Rome.","Where does Mara live?","in Rome");
 /* Repeat against a separate source with different operands. The answer
  * must follow the new source, not the previous test/session state. */
 passage("Kira is also known as Noma. Noma is also called Asha. Asha lives in Lima.","Where does Kira live?","in Lima");
 printf("%zu/%zu universal discourse ordinary-entry checks passed\n",total-failures,total);
 return failures?1:0;
}
