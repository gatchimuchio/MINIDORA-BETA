/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>

/* Authored independent fixtures; nothing in the runtime is conditioned on
 * these examples. All turns must reach the established decision mechanism
 * and must stay inside the supplied document. */
static int failures;
static void turn(MdChat*c,const char*q,bool resolved,const char*expected,const char*alternative){
    MdChatReply r={0};bool ok=md_chat_turn(c,q,&r);
    bool text=r.text&&(resolved?
        (chat_equal(r.text,expected)||(alternative&&chat_equal(r.text,alternative))):
        strstr(r.text,"cannot be established")!=NULL);
    if(!ok||r.resolved!=resolved||!r.decision_actions||r.web_searches||!text){
        fprintf(stderr,"WIDE_RUNTIME FAIL: %s -> %s (resolved=%d, expected=%d, actions=%zu, web=%zu)\n",
            q,r.text?r.text:"(no response)",r.resolved,resolved,r.decision_actions,r.web_searches);
        failures++;
    }
    md_chat_reply_free(&r);
}
int main(void){
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);assert(c);
    /* An unsuccessful first question still carries a reference coordinate,
       but its missing location must not itself become an asserted fact. */
    turn(c,"Passage: Rowan purchased a ticket on Saturday. Rowan arrived at the station on Monday.\nQuestion: Where did Rowan purchase a ticket?",false,NULL,NULL);
    turn(c,"When did he purchase a ticket?",true,"Saturday","on Saturday");

    /* Follow-up role switch from the known object to the time of the same
       purchase, rather than the unrequested later event. */
    turn(c,"Passage: Mavis purchased a copper key on Monday. Mavis carried the key home.\nQuestion: What did Mavis purchase?",true,"copper key","a copper key");
    turn(c,"When?",true,"on Monday","Monday");

    /* Parallel question: the second participant must not inherit the first
       participant's answer. */
    turn(c,"Passage: Helena lives in Paris. Matteo lives in Rome.\nQuestion: Where does Helena live?",true,"Paris","in Paris");
    turn(c,"And Matteo?",true,"Rome","in Rome");

    /* Preface projection plus a subject-gap relative clause. The matrix
       and embedded verb each have their distinct object slot. */
    turn(c,"Passage: The engineer, who inspected a ladder, repaired a window.\nQuestion: According to the story, what did the engineer repair?",true,"window","a window");
    turn(c,"What did the engineer inspect?",true,"ladder","a ladder");

    turn(c,"Passage: Alina cleaned a statue and polished a frame.\nQuestion: Did Alina polish a frame?",true,"Yes",NULL);
    turn(c,"Passage: Tara did not fix the lock.\nQuestion: Did Tara fix the lock?",true,"No",NULL);
    turn(c,"Passage: Because a storm damaged the roof, the office closed.\nQuestion: Why did the office close?",true,"a storm damaged the roof","Because a storm damaged the roof");
    turn(c,"Passage: The tram might stop because its brake failed.\nQuestion: Did the tram stop?",false,NULL,NULL);
    turn(c,"Passage: Ada is 43 years old.\nQuestion: What is Ada's age?",true,"43","43 years old");
    turn(c,"Passage: Mina opened a door using a brass key.\nQuestion: How did Mina open a door?",true,"using a brass key","a brass key");
    md_chat_close(c);

    /* Also observe the actual source-projection provider: the selected
       clause is derived, but its evidence document remains the original
       compound sentence including the coordinate markers. */
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const char*b="While Dorian repaired a lock, Faye inspected a lamp.";
    Evidence e={0};bool polar=false;
    assert(reading_source_projection_query(&k,b,"What did Faye inspect?",&e,&polar));
    if(polar||e.n!=1||!e.e[0].document||
       (!chat_equal(e.e[0].value,"lamp")&&!chat_equal(e.e[0].value,"a lamp"))||
       !strstr(e.e[0].document,"While Dorian repaired a lock, Faye inspected a lamp")){
        fprintf(stderr,"WIDE_RUNTIME FAIL: original compound evidence not retained\n");failures++;
    }
    evidence_free(&e);kb_close(&k);
    if(failures)return 1;
    puts("wide runtime: 14 dialogue turns and source-projection evidence passed");return 0;
}
