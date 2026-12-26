/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_next_discourse_activity(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*v;}Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const Case cases[]={
        {"Mara baked a loaf of bread.","What did Mara do?","baked a loaf of bread"},
        {"Neri visited the doctor. Mara baked bread.","What did Mara do?","baked bread"},
        {"Mara bakes bread each morning.","What does Mara do?","bakes bread each morning"},
        {"The mechanic repaired a broken pump.","What did the mechanic do?","repaired a broken pump"},
        {"The two technicians replaced the motor.","What did the two technicians do?","replaced the motor"},
        {"Then Mara opened the box.","What did Mara do?","opened the box"},
        {"Mara immediately opened the box.","What did Mara do?","immediately opened the box"},
        {"Mara opened the box on Monday.","What did Mara do on Monday?","opened the box"},
        {"On Monday, Mara opened the box.","What did Mara do on Monday?","opened the box"},
        {"Mara opened the box after Neri arrived.","What did Mara do after Neri arrived?","opened the box"},
        {"After Neri arrived, Mara opened the box.","What did Mara do after Neri arrived?","opened the box"},
        {"Mara opened the box on Monday. Mara closed the gate on Tuesday.","What did Mara do on Tuesday?","closed the gate"},
        {"Mara opened the box on Monday.","What did Mara do on Tuesday?",NULL},
        {"Mara opened the box.","What does Mara do?",NULL},
        {"Mara opens the box.","What did Mara do?",NULL},
        {"Mara opened the box. Mara closed the gate.","What did Mara do?",NULL},
        {"Mara planned to open the box.","What did Mara do?",NULL},
        {"Mara did not open the box.","What did Mara do?",NULL},
        {"Mara might open the box.","What did Mara do?",NULL},
        {"Someone said that Mara opened the box.","What did Mara do?",NULL},
        {"Mara's sister opened the box.","What did Mara do?",NULL},
        {"Mara was repairing the pump.","What was Mara doing?","repairing the pump"},
        {"Mara was still repairing the pump.","What was Mara doing?","still repairing the pump"},
        {"Mara was repairing the pump when Neri arrived.","What was Mara doing when Neri arrived?","repairing the pump"},
        {"When Neri arrived, Mara was repairing the pump.","What was Mara doing when Neri arrived?","repairing the pump"},
        {"Mara is repairing the pump.","What is Mara doing?","repairing the pump"},
        {"Mara repaired the pump.","What was Mara doing?",NULL},
        {"Mara was repaired by Neri.","What was Mara doing?",NULL},
        {"Mara was not repairing the pump.","What was Mara doing?",NULL},
        {"The glass shattered.","What happened to the glass?","shattered"},
        {"The glass was shattered by a falling branch.","What happened to the glass?","was shattered by a falling branch"},
        {"The glass fell from the table.","What happened to the glass?","fell from the table"},
        {"A falling branch broke the glass.","What happened to the glass?","A falling branch broke the glass"},
        {"Mara dropped the glass.","What happened to the glass?","Mara dropped the glass"},
        {"The glass cracked on Monday.","What happened to the glass on Monday?","cracked"},
        {"Mara saw the glass.","What happened to the glass?",NULL},
        {"Mara looked at the glass.","What happened to the glass?",NULL},
        {"Mara did not break the glass.","What happened to the glass?",NULL},
        {"The glass might crack.","What happened to the glass?",NULL},
        {"The glass shattered. The glass was repaired.","What happened to the glass?",NULL},
        {"Mara felt nervous.","How did Mara feel?","nervous"},
        {"Mara was very nervous.","How did Mara feel?","very nervous"},
        {"Mara feels happy.","How does Mara feel?","happy"},
        {"Mara was extremely grateful.","How did Mara feel?","extremely grateful"},
        {"Mara felt a wave of relief.","How did Mara feel?","a wave of relief"},
        {"Mara felt nervous on Friday.","How did Mara feel on Friday?","nervous"},
        {"Mara was tall.","How did Mara feel?",NULL},
        {"Mara felt the wall.","How did Mara feel?",NULL},
        {"Mara opened the gate and Neri cleaned a window.","What did Mara do?",NULL},
        {"Mara was not happy.","How did Mara feel?",NULL},
        {"Mara felt happy. Mara felt sad.","How did Mara feel?",NULL},
        {"Mara wanted to visit Neri.","What did Mara want?","to visit Neri"},
        {"Mara planned to repair the pump.","What did Mara plan?","to repair the pump"},
        {"Mara decided to wait until noon.","What did Mara decide?","to wait until noon"},
        {"Mara thought that the gate was locked.","What did Mara think?","the gate was locked"},
        {"Mara believed that the gate might be locked.","What did Mara believe?","the gate might be locked"},
        {"Mara noticed that the gate was not locked.","What did Mara notice?","the gate was not locked"},
        {"Mara hoped to leave before dawn.","What did Mara hope?","to leave before dawn"},
        {"Mara wishes to return.","What does Mara wish?","to return"},
        {"Mara realized the wire was broken.","What did Mara realize?","the wire was broken"},
        {"Mara discovered a hidden room.","What did Mara discover?","a hidden room"},
        {"Mara decided to wait on Monday.","What did Mara decide on Monday?","to wait"},
        {"Mara did not want to visit Neri.","What did Mara want?",NULL},
        {"Mara might want to visit Neri.","What did Mara want?",NULL},
        {"Mara hoped to visit Neri.","What did Mara decide?",NULL},
        {"Neri noticed the gate was open.","What did Mara notice?",NULL},
        {"Mara thought the door was open. Mara thought the door was locked.","What did Mara think?",NULL},
        {"Mara responded calmly.","How did Mara respond?","calmly"},
        {"Mara reacted by calling a doctor.","How did Mara react?","calling a doctor"},
        {"Mara reacted with anger.","How did Mara react?","with anger"},
        {"Mara reacted by closing the gate.","What did Mara do in response?","closing the gate"},
        {"In response, Mara closed the gate.","What did Mara do in response?","closed the gate"},
        {"Mara closed the gate.","What did Mara do in response?",NULL},
        {"Mara wanted to react by closing the gate.","How did Mara react?",NULL},
        {"Mara reacted by calling a doctor on Monday.","How did Mara react on Monday?","calling a doctor"},
        {"Mara responded with a shrug.","How did Mara react?","with a shrug"},
        {"Mara responded calmly. Mara responded angrily.","How did Mara respond?",NULL},
        {"Mara wanted to visit Neri.","What did Mara want to do?","to visit Neri"},
        {"Mara wanted a new radio.","What did Mara want to do?",NULL},
        {"Mara planned to repair the pump.","What did Mara plan to do?","to repair the pump"},
        {"Mara decided to wait until noon.","What did Mara decide to do?","to wait until noon"},
        {"Mara decided against opening the gate.","What did Mara decide to do?",NULL},
        {"Mara hoped to be a nurse.","What did Mara hope to do?","to be a nurse"},
        {"Mara tried to close the gate.","What did Mara try to do?","to close the gate"},
        {"Mara was trying to repair the pump.","What was Mara trying to do?","to repair the pump"},
        {"Mara was still trying to repair the pump.","What was Mara trying to do?","to repair the pump"},
        {"Mara was planning to repair the pump.","What was Mara planning to do?","to repair the pump"},
        {"Mara is planning to repair the pump.","What is Mara planning to do?","to repair the pump"},
        {"Mara was not trying to repair the pump.","What was Mara trying to do?",NULL},
        {"Mara was planning a vacation.","What was Mara planning to do?",NULL},
        {"Mara tried to repair the pump.","What was Mara trying to do?",NULL},
        {"Mara was trying to repair the pump.","What did Mara try to do?",NULL},
        {"Mara wanted to open the gate after Neri arrived.","What did Mara want to do after Neri arrived?","to open the gate"},
        {"Mara wanted to open the gate before Neri arrived.","What did Mara want to do after Neri arrived?",NULL},
        {"Mara decided to repair the pump. Mara decided to sell the pump.","What did Mara decide to do?",NULL}
    };
    size_t pass=0;
    for(size_t j=0;j<sizeof cases/sizeof *cases;j++){
        const Case*c=cases+j;Evidence e={0};bool p=false;
        bool ok=reading_next_discourse_activity(&k,c->b,NULL,c->q,&e,&p);
        bool good=ok&&!p&&(!c->v?!e.n:e.n==1&&chat_equal(e.e[0].value,c->v)&&e.e[0].document&&strstr(c->b,e.e[0].document));
        if(good)pass++;
        printf("%s %zu <%s> => <%s>, expected <%s>\n",good?"OK":"FAIL",j+1,c->q,e.n?e.e[0].value:"",c->v?c->v:"");
        evidence_free(&e);
    }
    kb_close(&k);
    printf("%zu/%zu activity fixtures passed\n",pass,sizeof cases/sizeof *cases);
    return pass==sizeof cases/sizeof *cases?0:1;
}
