/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"

/* External API, novel inputs independent of the provider test corpus.
 * observe argument permits observing the previous release without
 * asserting its capability. Neither this suite nor any other synthetic
 * test is an official benchmark. */
typedef struct{const char*body,*question,*answer;bool contains;} Case;
static const Case cases[]={
 {"The outage caused the shutdown. The shutdown resulted in the delay.","What is the stated causal chain from the outage to the delay?","The outage -> the shutdown -> the delay",false},
 {"The outage caused the shutdown. The shutdown resulted in the delay.","Is there a stated causal chain from the outage to the delay?","Yes",false},
 {"The outage caused the shutdown. The shutdown resulted in the delay.","What is the stated direct cause of the delay?","The shutdown",false},
 {"The pump test occurred after the inspection. The inspection occurred after the briefing.","What is the stated temporal chain from the briefing to the pump test?","the briefing -> The inspection -> The pump test",false},
 {"The valve is inside the cabinet. The cabinet is inside the workshop.","What is the stated containment chain from the valve to the workshop?","The valve -> the cabinet -> the workshop",false},
 {"The release requires the review. The review requires the report.","What is the stated prerequisite chain from the release to the report?","The release -> the review -> the report",false},
 {"The outage caused the shutdown. The shutdown occurred before the delay.","What is the stated causal chain from the outage to the delay?",NULL,false},
 {"The outage caused the shutdown. The shutdown resulted in the delay.","Is there a stated causal chain from the delay to the outage?",NULL,false},
 {"The outage caused the shutdown. The shutdown caused the delay. The outage caused the stoppage. The stoppage caused the delay.","What is the stated causal chain from the outage to the delay?",NULL,false},
 {"À condition que the window is shut, the room is warm. The window is shut.","What follows from The window is shut?","the room is warm",false},
 {"If the door is shut, the indicator is active. The door is shut. The door is shut.","What follows from The door is shut?","the indicator is active",false},
 {"If the pressure is high and the supply is connected, the motor is active. The pressure is low.","What condition is sufficient for the motor is active?","the pressure is high and the supply is connected",false},
 {"If the pressure is high, the motor is active. If the battery is charged, the motor is active.","What condition is sufficient for the motor is active?",NULL,false},
 {"If the pressure is high, the motor is active. The motor is active.","What condition is sufficient for the pressure is high?",NULL,false},
 {"If the pressure is high, the motor is active. If the pressure is high, the motor is active.","What condition is sufficient for the motor is active?","the pressure is high",false},
 {"Provided that the door is closed, the lamp is active. The door is closed.","What follows from The door is closed?","the lamp is active",false},
 {"The lamp is active provided that the door is closed. The door is closed.","What follows from The door is closed?","The lamp is active",false},
 {"On the condition that the gate is locked, the indicator is warm. The gate is locked.","Is the indicator warm?","Yes",false},
 {"Provided that the gate is locked, the indicator is warm. The gate is open.","Is the indicator warm?",NULL,false},
 {"If the pressure is low then the pump is active. The pressure is low.","Is the pump active?","Yes",false},
 {"The pump is active, if the pressure is low. The pressure is low.","Is the pump active?","Yes",false},
 {"The pump is active provided that the pressure is low. The pressure is high.","Is the pump active?",NULL,false},
 {"If both the gate is shut and the key is present, the panel is ready. The gate is shut. The key is present.","Is the panel ready?","Yes",false},
 {"If the gate is shut or the key is present, the panel is ready. The key is present.","Is the panel ready?","Yes",false},
 {"If both the gate is shut and the key is present, the panel is ready. The gate is shut.","Is the panel ready?",NULL,false},
 {"If the gate is shut and the key is present, the panel is ready. The gate is shut. The key is present. The key is present.","Is the panel ready?","Yes",false},
 {"If the relay is active and the circuit is closed, the motor is ready. The relay is active. The circuit is closed.","Is the motor ready?","Yes",false},
 {"If the relay is active and the circuit is closed, the motor is ready. The relay is active.","Is the motor ready?",NULL,false},
 {"If the relay is active, the motor is not ready. The relay is active.","Is the motor ready?","No",false},
 {"If the relay is active, the motor is ready. If the circuit is closed, the motor is not ready. The relay is active. The circuit is closed.","Is the motor ready?",NULL,false},
 {"If the relay is active, the motor is ready. The relay is active.","Can it be concluded that the motor is ready?","Yes",false},
 {"If the relay is active, the motor is ready. The relay is active.","Is the motor not ready?","No",false},
 {"If the lever is open, the lamp lights. The lever is open.","Does the lamp light?","Yes",false},
 {"If the switch is open and the circuit is closed and the supply is connected, the lamp lights. If the battery is charged, the circuit is closed. If the circuit is closed, the supply is connected. The switch is open. The battery is charged.","What follows from The switch is open?","the lamp lights",false},
 {"If the switch is open and the circuit is closed and the supply is connected, the lamp lights. If the battery is charged, the circuit is closed. If the circuit is closed, the supply is connected. The switch is open.","What follows from The switch is open?",NULL,false},
 {"If the switch is open and the circuit is closed, the lamp lights. If the battery is charged, the circuit is closed. If the generator runs, the circuit is closed. The switch is open. The battery is charged. The battery is not charged. The generator runs.","What follows from The switch is open?","the lamp lights",false},
 {"If the switch is open and the battery is charged, the lamp lights. The switch is open.","What follows from The battery is charged?",NULL,false},
 {"If the switch is open and the battery is charged, the lamp lights. The switch is open.","What follows from The lamp lights?",NULL,false},
 {"If the hatch is open and the supply is connected, the beacon glows. If the generator runs, the supply is connected. The hatch is open. The generator runs.","What follows from The hatch is open?","the beacon glows",false},
 {"If the hatch is open and the supply is connected, the beacon glows. If the generator runs, the supply is connected. The hatch is open.","What follows from The hatch is open?",NULL,false},
 {"If either the hatch is open or the supply is connected, the beacon glows. The hatch is open.","What follows from The hatch is open?","the beacon glows",false},
 {"If either the hatch is open or the supply is connected, the beacon glows. The supply is connected.","What follows from The supply is connected?","the beacon glows",false},
 {"If the hatch is open and the supply is connected, the beacon glows. If the beacon glows, the supply is connected. The hatch is open.","What follows from The hatch is open?",NULL,false},
 {"If the valve is open and the circuit is closed, the alarm sounds. The valve is open. The circuit is closed.","What follows from The valve is open?","the alarm sounds",false},
 {"If the valve is open and the circuit is closed, the alarm sounds. The valve is open. The circuit is closed. If the alarm sounds, the indicator flashes.","What ultimately follows from The valve is open?","the indicator flashes",false},
 {NULL,"Generate three titles about libraries. Use uppercase and one title per line.","LIBRARIES",true},
 {NULL,"Generate three titles about libraries; use uppercase; one title per line.","LIBRARIES",true},
 {NULL,"Generate three titles about libraries. Use exactly 2 words and use at least 5 words.",NULL,false},
 {NULL,"Keep items occurring exactly once: oak, elm, oak, ash","elm, ash",false},
 {NULL,"List repeated items once: oak, elm, oak, ash, elm","oak, elm",false},
 {NULL,"Keep numbers greater than 0 then sum the numbers: 3, -2, 5, 0","8",false},
 {NULL,"Calculate consecutive differences then calculate the mean: 2, 4, 10","4",false},
 {NULL,"Map each item to its character count then find the largest number: oak, birch, ash","5",false},
 {NULL,"Keep items occurring exactly once then convert to a JSON array: oak, elm, oak, ash","[\"elm\",\"ash\"]",false},
 {NULL,"Calculate the median: 10, 2, 8, 4","6",false},
 {NULL,"Calculate the population variance: 2, 6","4",false},
 {NULL,"Calculate cumulative sums: 4, -2, 7","4, 2, 9",false},
 {NULL,"Keep numbers greater than 9 then calculate the mean: 1, 2",NULL,false},
 {NULL,"Sum the numbers then reverse the list: 1, 2",NULL,false},

 {"Iris collected 4 shells. Nila collected 8 shells.","What was the ratio of the number of shells that Nila collected to the number of shells that Iris collected?","2",false},
 {"Iris collected 4 shells. Nila collected 8 shells.","What was the difference between the number of shells that Iris collected and the number of shells that Nila collected?","4",false},
 {"Iris collected 4 shells. Nila collected 8 shells. Pavo collected 16 shells.","Which of Iris and Nila collected the most shells?","Nila",false},
 {"Iris collected 4 shells. Nila collected 4 shells.","Did Iris collect the same number of shells as Nila?","Yes",true},
 {"Iris collected 4 shells. Nila collected 8 shells.","Did Iris collect the same number of shells as Nila?","No",true},
 {"Iris collected 4 shells. Nila collected 8 shells.","How many times as many shells did Nila collect as Iris?","2",false},
 {"Iris collected 4 shells. Nila collected 8 shells.","What was the percentage change from the number of shells that Iris collected to the number of shells that Nila collected?","100%",false},
 {NULL,"Keep numbers at most 5 then sort numerically: 9, 5, -2, 7, 3","-2, 3, 5",false},
 {NULL,"Keep items with length at least 4 then join with \" / \": oak, pine, birch","pine / birch",false},
 {NULL,"Exclude items equal to \"elm\" then reverse the list: elm, oak, elmwood","elmwood, oak",false},
 {NULL,"Keep numbers greater than 3: 4, amber, 9",NULL,false},
 {"Lina planted 18 roses and Mia planted 12 roses. Olav planted 23 roses.","Who planted the most roses?","Olav",false},
 {"Lina planted 18 roses and Mia planted 12 roses. Olav planted 23 roses.","How many roses did Lina and Olav plant altogether?","41",false},
 {"Hiro collected no tickets. Raya collected 9 tickets. Toma collected 11 tickets.","Who collected the fewest tickets?","Hiro",false},
 {"The width of Saturn Gate was 6 meters. The width of Cedar Gate was 400 centimeters.","What was the average width of Saturn Gate and Cedar Gate?","5 m",false},
 {"The length of trail north was 5 kilometers. The length of trail south was 1200 meters.","What was the difference in length between trail north and trail south?","3.8 km",false},
 {"Taro scored 21 points. Davin scored 34 points. Keiko scored 14 points.","Who scored the most points?","Davin",false},
 {"Laura purchased 11 red notebooks and 8 blue notebooks.","How many blue notebooks did Laura purchase?","8",false},
 {"Lago held 60 liters. Pico held 20000 ml.","What was the total capacity of Lago and Pico?","80 liters",false},
 {"The age of Han was 22 years. The age of Lia was 18 years.","Which of Han and Lia was younger?","Lia",false},
 {"Joan was 71 years old. Mary was 63 years old.","Was Mary older than Joan?","No",false},
 {"Nami collected 9 stamps. Miko collected 21 stamps. Elda collected 13 stamps.","How many of Nami and Miko collected more than 15 stamps?","1",false},
 {"Cedar team scored 22 points. Birch team scored 51 points. Olive player scored 90 points.","Which team scored the most points?","Birch team",false},
 {"The river swelled. Consequently, the bridge collapsed. Consequently, the village lost its road.","What was the final consequence of the river swelled?","the village lost its road",true},
 {"Tess washed the cup. Then, Tess dried the cup. Then, Tess packed the cup.","What happened between Tess washed the cup and Tess packed the cup?","Tess dried the cup",true},
 {"Jules repaired the lock. Then, Jules tested the lock. Then, Jules closed the gate. Then, Jules left.","How many events happened between Jules repaired the lock and Jules left?","2",false},
 {"Ezra authored the technical manual in 2017.","What did Ezra write?","technical manual",true},
 {"Nico transported the parcel from Madrid to Lisbon.","Where did Nico transport the parcel to?","Lisbon",true},
 {"Rika safeguarded the rare manuscript.","What did Rika protect?","rare manuscript",true},
 {"The wooden chair was restored by Pina.","Who repaired the wooden chair?","Pina",true},
 {"Omar purchased a camera because his old camera broke.","Why did Omar buy a camera?","his old camera broke",true},
 {NULL,"Sort by length: greenhouse, map, suns","map",true},
 {NULL,"Sort alphabetically: violet, amber, teal","amber",true},
 {NULL,"Convert to a JSON array: indigo, crimson, gold","[\"indigo\",\"crimson\",\"gold\"]",false},
 {NULL,"Remove duplicate items: coral, azure, coral, ivory","coral",true},
 {NULL,"Reverse the words: spring summer autumn winter","winter autumn summer spring",false},
 {NULL,"Take the first letter of each word: Navy Iris Coral Echo","NICE",false},
 {"Mara bought 5% shares. Juno bought 7 shares.","How many shares did Mara and Juno buy together?",NULL,false},
 {"Mara bought $5 apples. Juno bought 7 apples.","How many apples did Mara and Juno buy together?",NULL,false},
 {"Mara bought -5 apples. Juno bought 7 apples.","How many apples did Mara and Juno buy together?",NULL,false},
 {"Mara was 150 cm tall. Juno was 175 cm tall.","How much taller was Mara than Juno?",NULL,false},
 {"Mara bought 3 apples. Juno bought 5 apples. Neri bought about 20 apples.","Who bought the most apples?",NULL,false},
 {"The crate weighed 400 kg. Mara weighed 70 kg. Juno weighed 60 kg.","Who was the heaviest?","Mara",false},
 {"Lara's score was 10 points. Mara's score was 20 points. Nora's score was 30 points.","What was the median score of Lara, Mara and Nora?","20",false},
 {"Lara's score was 10 points. Mara's score was 20 points. Nora's score was 30 points.","What was the midrange score of Lara, Mara and Nora?","20",false},
 {"Lara's score was 10 points. Mara's score was 20 points.","What was the population standard deviation of score of Lara and Mara?","5",false},
 {"Lara's score was 10 points. Mara's score was 20 points.","What was the mean absolute deviation of score of Lara and Mara?","5",false},
 {"Lara's score was 10 points. Mara's score was 20 points.","What was the percentage change in score from Lara to Mara?","100%",false},
 {"Lara's score was 10 points. Mara's score was 20 points.","What was the percentage change in score from Mara to Lara?","-50%",false},
 {NULL,"Sort alphabetically then remove duplicates then convert to a JSON array: zebra, apple, zebra, pear","[\"apple\",\"pear\",\"zebra\"]",false},
 {NULL,"Reverse the list then take the first 2 items then join with \" / \": oak, elm, fir","fir / elm",false},
 {NULL,"Convert to uppercase then convert to lowercase: HeLLo","hello",false},
 {NULL,"Remove duplicate items then count items: oak, elm, oak","2",false},
 {NULL,"Sort alphabetically then take the first 4 items: oak, elm",NULL,false},
 {NULL,"Count items then reverse the list: oak, elm",NULL,false},
 {NULL,"Sort alphabetically then unknown operation: oak, elm",NULL,false},
 {NULL,"Sort numerically then take items from 2 to 3: 30, 2, 11, 4","4, 11",false},
 {NULL,"Drop the first 1 items then keep items ending with \"a\": delta, beta, elm, gamma","beta, gamma",false},
 {NULL,"Reverse the lines then join with \" / \": red\nblue\ngreen","green / blue / red",false},
 {NULL,"Reverse the list then join with \"-\" then convert to uppercase: elm, fir","FIR-ELM",false},
 {"Lina planted 18 roses. Mia planted 12 roses. Olav planted 24 roses.","What was the average number of roses that Lina and Mia planted?","15",false},
 {"Lina planted 18 roses. Mia planted 12 roses. Olav planted 24 roses.","Did Olav plant more roses than Mia?","Yes",true},
 {"Lina planted 18 roses. Mia planted 12 roses.","Did Mia plant more roses than Lina?","No",true},
 {"Dina wrote 8 reports. Faye wrote 12 reports.","What was the average number of reports that Dina and Faye wrote?","10",false},
 {"Dina wrote 8 reports. Faye wrote 12 reports.","Did Faye write more reports than Dina?","Yes",true},
 {"Dina wrote 8 reports. Faye wrote 12 reports.","How many more reports did Faye write than Dina?","4",false},
 {"Dina wrote 8 reports. Faye wrote 12 reports.","How many fewer reports did Dina write than Faye?","4",false},
 {"Dina wrote 8 reports. Faye wrote 12 reports.","What was the population standard deviation of the number of reports that Dina and Faye wrote?","2",false}

};
int main(int argc,char **argv){
 (void)argv;size_t pass=0;
 MdChatConfig config={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
 for(size_t i=0;i<sizeof cases/sizeof *cases;i++){
    MdChat*c=md_chat_open(&config);if(!c)return 2;
    ChatBuf b={0};
    bool ok=cases[i].body?cb_fmt(&b,"Passage: %s\nQuestion: %s",cases[i].body,cases[i].question):cb_add(&b,cases[i].question);
    MdChatReply r={0};
    ok=ok&&md_chat_turn(c,b.s,&r)&&r.decision_actions&&r.text;
    if(ok)ok=cases[i].answer?r.resolved&&
        (cases[i].contains?strstr(r.text,cases[i].answer)!=NULL:chat_equal(r.text,cases[i].answer)):!r.resolved;
    if(!ok)fprintf(stderr,"%zu %s => %s (wanted %s, resolved=%d)\n",i,cases[i].question,r.text?r.text:"<none>",cases[i].answer?cases[i].answer:"<unresolved>",r.resolved);
    else pass++;
    free(b.s);md_chat_reply_free(&r);md_chat_close(c);
 }
 printf("universal ordinary entry: %zu/%zu\n",pass,sizeof cases/sizeof *cases);
 return argc>1||pass==sizeof cases/sizeof *cases?0:1;
}
