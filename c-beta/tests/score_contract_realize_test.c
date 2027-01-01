/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>

static unsigned passed,failed;
static void count(OutContract *c,int unit,size_t n){c->handled=true;c->range[unit]=(OutRange){n,n,true};}
static void rule(OutContract *c,OutScope scope,OutMeasure measure,int unit,const char *literal,size_t n){
    c->handled=true;
    assert(c->rule_count<OUT_RULE_MAX);
    c->rules[c->rule_count++]=(OutRule){scope,measure,unit,(char*)literal,{n,n,true}};
}
static void check(const char *name,OutContract *c,const char *source,bool expected,const char *must,const char *must2){
    char *out=NULL,*obs=NULL,*proof=NULL;bool pass=false,verify=false;
    bool ok=contract_realize(c,source,&out,&pass,&obs)&&out&&obs&&contract_verify(c,out,&verify,&proof)&&pass==verify&&pass==expected;
    if(ok&&must)ok=strstr(out,must)!=NULL;
    if(ok&&must2)ok=strstr(out,must2)!=NULL;
    if(ok){printf("PASS %s\n",name);passed++;}
    else{printf("FAIL %s\n%s\n%s\n",name,out?out:"(null)",obs?obs:"(null)");failed++;}
    free(out);free(obs);free(proof);
}
static void compose_check(const char*name,OutContract*c,SurfacePlan*p,bool want,const char*must){
 char*base=NULL,*out=NULL,*obs=NULL,*qc=NULL;bool pass=false,verify=false;
 bool ok=contract_compose(c,p,&base,&out,&pass,&obs)&&base&&out&&obs&&contract_verify(c,out,&verify,&qc)&&pass==verify&&pass==want;
 if(ok&&must)ok=strstr(out,must)!=NULL;
 if(ok){printf("PASS %s\n",name);passed++;}else{printf("FAIL %s\n%s\n%s\n",name,out?out:"(null)",obs?obs:"(null)");failed++;}
 free(base);free(out);free(obs);free(qc);
}
static void coupled_search_tests(void){
 OutContract c={.handled=true,.english=true};
 count(&c,OUT_LINES,4);count(&c,OUT_PARAGRAPHS,2);rule(&c,OS_PARAGRAPH,OM_UNIT,OUT_WORDS,NULL,6);
 check("uneven 3+1 paragraphs",&c,"Birds sing. Wind blows. Rain falls. The quiet river flows through town.",true,"Rain falls.\n\n",NULL);
 check("uneven 1+3 paragraphs",&c,"The quiet river flows through town. Birds sing. Wind blows. Rain falls.",true,"town.\n\n",NULL);
 check("contradictory paragraph quotas",&c,"Birds sing. Wind blows. Rain falls. The river flows.",false,NULL,NULL);
 c.bullets=true;count(&c,OUT_BULLETS,4);
 check("bullet grouping not balanced",&c,"Birds sing. Wind blows. Rain falls. The quiet river flows through town.",true,"- Rain falls.\n\n- The",NULL);
 c=(OutContract){.handled=true,.english=true,.numbered=true};count(&c,OUT_NUMBERED,4);count(&c,OUT_LINES,4);count(&c,OUT_PARAGRAPHS,2);rule(&c,OS_PARAGRAPH,OM_UNIT,OUT_WORDS,NULL,6);
 check("numbered markers included in unequal grouping",&c,"Go. Stop. Wait. Check the relay before startup.",true,"3. Wait.\n\n4.",NULL);
 c=(OutContract){.handled=true,.english=true,.bullets=true};count(&c,OUT_BULLETS,4);count(&c,OUT_LINES,6);count(&c,OUT_PARAGRAPHS,2);rule(&c,OS_ALL,OM_SECTION,0,"Stage",2);rule(&c,OS_PARAGRAPH,OM_UNIT,OUT_WORDS,NULL,8);
 check("sections plus uneven bullets plus paragraph words",&c,"Birds sing. Wind blows. Rain falls. The quiet river flows through town.",true,"Stage 2",NULL);
 c=(OutContract){.handled=true,.english=true};count(&c,OUT_LINES,4);count(&c,OUT_PARAGRAPHS,2);rule(&c,OS_PARAGRAPH,OM_WORD,0,"maple",1);
 check("one keyword per uneven paragraph",&c,"Maple grows. Maple bends. River flows. Wind blows.",true,"Maple grows.\n\n",NULL);
 c=(OutContract){.handled=true,.english=true};count(&c,OUT_LINES,4);count(&c,OUT_PARAGRAPHS,2);rule(&c,OS_LINE,OM_UNIT,OUT_WORDS,NULL,2);rule(&c,OS_PARAGRAPH,OM_UNIT,OUT_WORDS,NULL,4);
 check("word wrapping across independent paragraphs",&c,"Check the relay and inspect the red motor.",true,"relay and\n\n",NULL);
 c=(OutContract){.handled=true,.english=true};rule(&c,OS_ALL,OM_WORD,0,"cedar",20);
 SurfacePlan p={.n=20};for(size_t i=0;i<p.n;i++)p.units[i]=(SurfaceUnit){.alt={"maple","cedar"},.count=2,.join=i?" ":""};
 compose_check("20 independent keyword decisions",&c,&p,true,"cedar cedar");
 c=(OutContract){.handled=true,.english=true};rule(&c,OS_ALL,OM_WORD,0,"cedar",12);rule(&c,OS_ALL,OM_WORD,0,"maple",8);count(&c,OUT_WORDS,20);count(&c,OUT_CHARACTERS,119);
 compose_check("joint keyword and exact characters",&c,&p,true,NULL);
 c=(OutContract){.handled=true,.english=true};rule(&c,OS_ALL,OM_WORD,0,"cedar",21);
 compose_check("unsatisfiable keyword count",&c,&p,false,NULL);
 c=(OutContract){.handled=true,.english=true};count(&c,OUT_CHARACTERS,7);p=(SurfacePlan){.n=2};
 p.units[0]=(SurfaceUnit){.alt={"a","rose"},.count=2,.join=""};p.units[1]=(SurfaceUnit){.alt={"b","ivy"},.count=2,.join="\n\n"};
 compose_check("join characters included",&c,&p,true,"rose\n\nb");
 c=(OutContract){.handled=true,.english=true};rule(&c,OS_ALL,OM_TEXT,0,"red oak",1);p=(SurfacePlan){.n=2};
 p.units[0]=(SurfaceUnit){.alt={"blue","red"},.count=2,.join=""};p.units[1]=(SurfaceUnit){.alt={"pine","oak"},.count=2,.join=" "};
 compose_check("nonseparable literal remains fully verified",&c,&p,true,"red oak");
 c=(OutContract){.handled=true,.english=false};rule(&c,OS_ALL,OM_TEXT,0,"森",15);p=(SurfacePlan){.n=15};
 for(size_t i=0;i<p.n;i++)p.units[i]=(SurfaceUnit){.alt={"川","森"},.count=2,.join=i?" ":""};
 compose_check("Unicode literal", &c,&p,true,NULL);
}
static void ordinary(const char *name,const char *query,const OutContract *expected,const char *content,const char *content2){
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat *chat=md_chat_open(&cfg);MdChatReply reply={0};char *obs=NULL,*folded=NULL;bool verified=false;
    bool ok=chat&&md_chat_turn(chat,query,&reply)&&reply.resolved&&reply.text&&contract_verify(expected,reply.text,&verified,&obs)&&verified;
    if(ok){
        folded=chat_uc_map(reply.text,strlen(reply.text),UC_TO_FOLD);
        ok=folded&&(!content||strstr(folded,content))&&(!content2||strstr(folded,content2));
    }
    if(ok){printf("PASS ordinary %s\n",name);passed++;}
    else{printf("FAIL ordinary %s\n%s\n%s\n",name,reply.text?reply.text:"(null)",obs?obs:"(null)");failed++;}
    free(obs);free(folded);md_chat_reply_free(&reply);if(chat)md_chat_close(chat);
}
int main(void){
    OutContract c={.handled=true,.english=true};
    count(&c,OUT_UPPER_WORDS,2);count(&c,OUT_LOWER_WORDS,3);
    check("mixed-case lexical allocation",&c,"The relay opens the circuit.",true,NULL,NULL);
    check("mixed-case Cyrillic allocation",&c,"Красная лампа горит очень ярко.",true,NULL,NULL);
    check("mixed-case accented alphabet",&c,"Écouter cette phrase très claire.",true,NULL,NULL);

    c=(OutContract){.handled=true,.english=true,.prefix="NOTE"};count(&c,OUT_UPPER_WORDS,2);count(&c,OUT_LOWER_WORDS,3);
    check("fixed boundary participates in count",&c,"Check the red relay.",true,"NOTE ",NULL);
    c=(OutContract){.handled=true,.english=true};count(&c,OUT_UPPER_WORDS,2);
    check("embedded quotation remains unchanged",&c,"The \"Valve A\" opened and the circuit closed.",true,"\"Valve A\"",NULL);
    c=(OutContract){.handled=true,.english=true};count(&c,OUT_UPPER_WORDS,0);
    check("isolated lexical identity cannot be renamed",&c,"ÉLAN",false,"ÉLAN",NULL);
    c=(OutContract){.handled=true,.english=true,.prefix="NOTE"};count(&c,OUT_UPPER_WORDS,0);
    check("literal boundary cannot be silently changed",&c,"Check the relay.",false,"NOTE ",NULL);
    c=(OutContract){.handled=true,.english=true,.no_comma=true};
    check("comma presentation",&c,"The lamp lit, then the motor turned.",true,"The lamp lit;","then the motor turned.");
    check("integer grouping punctuation",&c,"There are 1,200 items.",true,"1200",NULL);
    check("unproved decimal notation remains protected",&c,"The measurement was 1,2 volts.",false,"1,2",NULL);
    check("verbatim quotation with comma remains protected",&c,"The label reads \"A,B\".",false,"\"A,B\"",NULL);
    c=(OutContract){.handled=true,.english=false,.no_comma=true};
    check("Japanese punctuation composition",&c,"弁を閉じ、記録を確認する。",true,"弁を閉じ；","記録を確認する。");
    c=(OutContract){.handled=true,.english=true,.no_comma=true};count(&c,OUT_UPPER_WORDS,2);
    check("case and comma simultaneously",&c,"The relay closed, and the lamp lit.",true,NULL,NULL);

    c=(OutContract){.handled=true,.english=true,.bullets=true};count(&c,OUT_BULLETS,3);
    check("independent semicolon clauses",&c,"Inspect the relay; check the motor; verify the alarm.",true,"- Inspect","- verify");
    check("explicit colon enumeration",&c,"Required materials: paper, ink, and folders.",true,"- Required","- and folders");
    check("quoted delimiter cannot create fabricated list items",&c,"The label reads \"alpha; beta; gamma\".",false,"alpha; beta; gamma",NULL);

    c=(OutContract){.handled=true,.english=true};count(&c,OUT_PARAGRAPHS,3);
    check("clause-based paragraph grouping",&c,"The relay closed; the lamp lit; the motor turned.",true,"\n\n","the motor turned.");
    c=(OutContract){.handled=true,.english=false};count(&c,OUT_PARAGRAPHS,3);
    check("Chinese explicit semicolon groups",&c,"继电器关闭；灯亮了；电机转动。",true,"\n\n","电机转动。");

    c=(OutContract){.handled=true,.english=true,.bullets=true};count(&c,OUT_BULLETS,4);count(&c,OUT_PARAGRAPHS,2);
    rule(&c,OS_ALL,OM_SECTION,0,"Stage",2);
    check("section and bullet hierarchy",&c,"Check the relay. Record the voltage. Inspect the lamp. Start the motor.",true,"Stage 1\n- ","Stage 2\n- ");
    count(&c,OUT_LINES,6);
    check("section bullet actual line count",&c,"Check the relay. Record the voltage. Inspect the lamp. Start the motor.",true,"Stage 1\n- ","Stage 2\n- ");
    c=(OutContract){.handled=true,.english=true,.numbered=true};count(&c,OUT_NUMBERED,4);count(&c,OUT_PARAGRAPHS,2);
    rule(&c,OS_ALL,OM_SECTION,0,"Phase",2);
    check("section and numbered-list hierarchy",&c,"Check the relay. Record the voltage. Inspect the lamp. Start the motor.",true,"Phase 1\n1. ","Phase 2\n3. ");
    c=(OutContract){.handled=true,.english=true};count(&c,OUT_PARAGRAPHS,4);rule(&c,OS_ALL,OM_SECTION,0,"Part",2);
    check("independent paragraph and section counts",&c,"Check the relay. Record voltage. Inspect the lamp. Start the motor.",true,"Part 1\n","Part 2\n");

    c=(OutContract){.handled=true,.english=true};count(&c,OUT_LINES,4);count(&c,OUT_PARAGRAPHS,1);
    rule(&c,OS_LINE,OM_UNIT,OUT_WORDS,NULL,2);
    check("line wrapping preserves all lexical units",&c,"Check the relay and inspect the red motor.",true,"Check the\n","red motor.");
    c=(OutContract){.handled=true,.english=true,.bullets=true};count(&c,OUT_BULLETS,2);
    rule(&c,OS_ITEM,OM_PREFIX,0,"Task:",1);rule(&c,OS_ITEM,OM_UNIT,OUT_WORDS,NULL,4);
    check("scoped literal counts before partition",&c,"Check the relay. Start the motor.",true,"- Task: Check","- Task: Start");

    c=(OutContract){.handled=true,.english=true,.no_comma=true,.prefix="BEGIN",.suffix="END"};count(&c,OUT_UPPER_WORDS,3);
    check("whole constraints compose with fixed boundaries",&c,"Inspect the relay, then check the lamp.",true,"BEGIN "," END");
    c=(OutContract){.handled=true,.english=true,.bullets=true,.no_comma=true};count(&c,OUT_BULLETS,3);
    check("bullet and punctuation with explicit inventory",&c,"Materials: wood, glass, and paper.",true,"- Materials: wood;","- and paper.");

    /* Ordinary public API uses the same decision boundary and verifies all
       output axes together; both factual coordinates remain present. */
    c=(OutContract){.handled=true,.english=true};count(&c,OUT_UPPER_WORDS,2);
    ordinary("factual composition with selected uppercase count",
        "Write an article about generator covering input and output. Use exactly two uppercase words.",
        &c,"mechanical energy","electrical energy");
    count(&c,OUT_LOWER_WORDS,6);
    ordinary("factual composition with both lexical quotas",
        "Write an article about generator covering input and output. Use exactly two uppercase words and exactly six lowercase words.",
        &c,"mechanical energy","electrical energy");
    c=(OutContract){.handled=true,.english=true};count(&c,OUT_UPPER_WORDS,2);
    ordinary("prefix control reaches adopted factual composition",
        "Use exactly two uppercase words. Explain generator including input and output.",
        &c,"mechanical energy","electrical energy");
    c=(OutContract){.handled=true,.english=true,.bullets=true};count(&c,OUT_BULLETS,4);
    rule(&c,OS_ALL,OM_SECTION,0,"Section",2);
    ordinary("four factual dimensions in two sections",
        "Write an article about generator covering definition, principle, input and output. Use exactly four bullet points. Divide your response into 2 numbered sections.",
        &c,"mechanical energy","electrical energy");
    c=(OutContract){.handled=true,.english=true,.bullets=true};count(&c,OUT_BULLETS,3);
    ordinary("supplied source clauses become explicit bullet items",
        "Write a report. Use exactly three bullet points. Notes:\nCheck the relay; start the motor; inspect the alarm.",
        &c,"check the relay","inspect the alarm");

    coupled_search_tests();
    printf("Score-oriented compositional realization: %u/%u\n",passed,passed+failed);
    return failed?1:0;
}

