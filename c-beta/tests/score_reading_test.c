/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_exp_repair.h"
#include <stdio.h>
bool reading_score_profile(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct {const char*body,*q,*want;} Case;
static const Case fixture[]={
 {"Maven sketched a lighthouse beside the harbor.","What did Maven sketch?","lighthouse"},
 {"Tavon repaired the bicycle after the storm.","What did Tavon repair?","bicycle"},
 {"Eline collected old coins with her friends.","What did Eline collect?","old coins"},
 {"Riva planted three tulips in the garden.","What did Riva plant?","three tulips"},
 {"Kaven painted the door. Tessa repaired the roof.","What did Tessa repair?","roof"},
 {"Laris carved a bowl from oak.","What did Laris carve?","bowl"},
 {"Ralen borrowed books from the library.","From where did Ralen borrow books?","library"},
 {"Orla deposited her bag in the locker.","Where did Orla deposit her bag?","locker"},
 {"Tevan met the guide on Monday.","When did Tevan meet the guide?","Monday"},
 {"The vessel arrived in April.","When did the vessel arrive?","April"},
 {"Mina stayed in the village for six weeks.","How long did Mina stay in the village?","six weeks"},
 {"Talia opened the box with a key.","How did Talia open the box?","key"},
 {"Arel walked home because the bus was late.","Why did Arel walk home?","the bus was late"},
 {"Kira bought a violin because she loved music.","Why did Kira buy a violin?","she loved music"},
 {"Mira borrowed the drill.","Did Mira borrow the drill?","一致"},
 {"Mira did not borrow the drill.","Did Mira borrow the drill?","反証"},
 {"She repaired the wagon.","Did she repair the wagon?","一致"},
 {"The engineer did not inspect the tank.","Did the engineer inspect the tank?","反証"},
 {"Mira repaired the bike.","Did Mira repair the car?",NULL},
 {"Mira repaired the bike. Mira did not repair the bike.","Did Mira repair the bike?",NULL},
 {"Arlen might inspect the tank.","Did Arlen inspect the tank?",NULL},
 {"If Arlen inspected the tank, he would leave.","Did Arlen inspect the tank?",NULL},
 {"Kalin locked the shed. Tessa opened the gate.","Who opened the gate?","Tessa"},
 {"Petra sold a bicycle to Taro.","Who sold a bicycle to Taro?","Petra"},
 {"The worker welded four brackets.","How many brackets did the worker weld?","four"},
 {"Nara ate two plums. Teva ate three plums.","How many plums did Teva eat?","three"},
 {"Nara ate two plums. Teva ate three pears.","How many plums did Teva eat?",NULL},
 {"Nara ate two plums. Nara ate three plums.","How many plums did Nara eat?",NULL},
 {"There were seven bicycles in the shed.","How many bicycles were there?","seven"},
 {"Lena was 24 years old when she graduated.","How old was Lena?","24"},
 {"Miro, 37, lived in a mountain village.","How old was Miro?","37"},
 {"Tora was 19 years old. Rena was 31 years old.","How old was Rena?","31"},
 {"The baker was a musician.","What was the baker?","musician"},
 {"Orin is the manager.","Who is the manager?","Orin"},
 {"The house was blue.","What was the house?","blue"},
 {"The manager, Talen, opened the office.","Who is the manager?","Talen"},
 {"Javin, the captain, greeted the crew.","Who is Javin?","captain"},
 {"The dog was not noisy.","Was the dog noisy?","反証"},
 {"Nira watched the show.","Did Nira watch the show?","一致"},
 {"Nira watched the show. Nira did not watch the show.","Did Nira watch the show?",NULL},
 {"The bridge was painted green.","Was the bridge painted green?","一致"},
 {"Tavi sent a postcard to Rian.","What did Tavi send?","postcard"},
 {"Rian received a parcel from Sora.","From whom did Rian receive a parcel?","Sora"},
 {"The lantern was carried by the courier to the station.","Who was the lantern carried to?",NULL},
 {"The lantern was carried by the courier to the station.","Who was the lantern carried by?","courier"},
 {"The lantern was carried by the courier to Sora.","Who was the lantern carried to?","Sora"},
 {"Veda danced quietly.","How did Veda dance?","quietly"},
 {"Mara left the theater at noon.","When did Mara leave the theater?","noon"},
 {"Kalen left the city in September.","When did Kalen leave the city?","September"},
 {"The trader sold a blue wagon.","What kind of wagon did the trader sell?","blue wagon"},
 {"Joran described the machine as fragile.","How did Joran describe the machine?","fragile"},
 {"Tavi bought a lamp. Bera bought a lamp.","Who bought a lamp?",NULL},
 {"Tali did not buy a lantern.","What did Tali buy?",NULL},
 {"Mira liked the red scarf.","Did Mira like the red scarf?","一致"},
 {"Mira liked the red scarf.","Did Mira like the blue scarf?",NULL},
 {"The children carried supplies to the shelter.","What did the children carry?","supplies"},
 {"Galen folded a map on the table.","Where did Galen fold the map?","table"},
 {"Tane poured juice into the cup.","Into what did Tane pour juice?","cup"},
 {"Sienna moved to the mountains.","Where did Sienna move?","mountains"},
 {"Miran is a dentist.","Is Miran a dentist?","一致"},
 {"Miran is not a dentist.","Is Miran a dentist?","反証"},
 {"The teacher carried a notebook.","Did the teacher carry a notebook?","一致"},
 {"The teacher carried a notebook.","Did the pupil carry a notebook?",NULL},
 {"Neri cleaned a lens or Dario polished a rail.","Did Dario polish a rail?",NULL},
 {"Neri cleaned a lens or Dario polished a rail.","Did Neri clean a lens?",NULL},
 {"Nara either bought a coat or sold a hat.","Did Nara buy a coat?",NULL},
 {"Nora allegedly said, \"Hi.\"","Did Nora say \"Hi\"?",NULL},
 {"Nora reportedly repaired the gate.","Did Nora repair the gate?",NULL},
 {"The elderly red-haired gardener carried a watering can. The young red-haired gardener carried a suitcase.","Did the red-haired gardener carry a watering can?",NULL},
 {"The elderly red-haired gardener carried a watering can. The young red-haired gardener carried a suitcase.","Did the elderly red-haired gardener carry a watering can?","一致"},
 {"Nora purportedly repaired the gate.","Did Nora repair the gate?",NULL},
 {"The gate is not painted blue.","What color is the gate?",NULL},
 {"Dario thinks that the room is empty.","Is the room empty?",NULL},
 {"Nora claimed that the gate was open.","Was the gate open?",NULL},
 {"Dario said the room was empty.","Was the room empty?",NULL},
 {"Dario thinks the room is empty.","Is the room empty?",NULL},
 {"Nara thought that Dario repaired the stand and Emil cleaned the lens.","Did Emil clean the lens?",NULL},
 {"Nara thought Dario repaired the stand and Emil cleaned the lens.","Did Emil clean the lens?",NULL},
 {"Nara thought that Dario repaired the stand but Emil cleaned the lens.","Did Emil clean the lens?",NULL},
 {"Nara thought that Dario repaired the stand. Emil cleaned the lens.","Did Emil clean the lens?","一致"},
 {"Dario repaired the stand and Emil cleaned the lens.","Did Emil clean the lens?","一致"},
 {"Nora said, \"The gate is open.\"","Is the gate open?",NULL},
 {"\"The latch is broken,\" said Mira to Dario.","Is the latch broken?",NULL},
 {"\"The latch is broken. The bolt is missing,\" said Mira to Dario.","Is the bolt missing?",NULL},
 {"\"The latch is broken,\" said Mira to Dario. Mira opened the gate.","Did Mira open the gate?","一致"},
 {"Nora said the room was empty.","What did Nora say?","the room was empty"},
 {"Dario thinks the room is empty.","What does Dario think?","the room is empty"},
 {"There once was a donkey.","There once was a what?","donkey"},
 {"There are four chairs beside the table.","How many chairs are there?","four"},
 {"One of the twelve gardens hosts a festival.","How many gardens are there?","twelve"},
 {"The population of Nevara is 12000.","What is the population of Nevara?","12000"},
 {"Nevara has a population of 12000.","What is the population of Nevara?","12000"},
 {"Nevara's population is 12000.","What is Nevara's population?","12000"},
 {"Ciro wanted to carry fresh water.","What did Ciro want to do?","to carry fresh water"},
 {"Mira didn't borrow the drill.","Did Mira borrow the drill?","反証"},
 {"They weren't tired.","Were they tired?","反証"},
 {"The cabin is beside the river.","Where's the cabin?","river"},
 {"Orin's manager is Talia.","Who's Orin's manager?","Talia"},
 {"The club has a population of 100. The city has a population of 200.","What is the population of the city?","200"},
 {"The city has a population of 200. The city has a population of 300.","What is the population of the city?",NULL},
 {"Vela wanted to make a lantern.","Did Vela make a lantern?",NULL},
 {"Mara saw a horse.","Did Mara see a horse?","一致"},
 {"The courier from the station delivered a parcel.","What did the station deliver?",NULL},
 {"The courier delivered a parcel.","What did the courier deliver?","parcel"},
 {"The gardener repaired a fence. He washed the car. He purchased a compass. The teacher walked home.","Did he buy a compass?",NULL},
 {"The gardener repaired a fence. He met a doctor. He purchased a compass.","Did he buy a compass?",NULL},
 {"The engineer repaired a valve. He is tired.","Is he tired?",NULL},
 {"The engineer was repairing the valve.","Did the engineer repair the valve?",NULL},
 {"The engineer was repairing the valve.","Was the engineer repairing the valve?","一致"},
 {"The engineer was repairing the valve.","What was the engineer repairing?","valve"},
 {"The engineer had been repairing the valve.","Did the engineer repair the valve?",NULL},
 {"The engineer is repairing the valve.","Does the engineer repair the valve?",NULL},
 {"The engineer had repaired the valve.","Did the engineer repair the valve?","一致"},
 {"The engineer repaired the valve.","Was the engineer repairing the valve?",NULL},
 {"The valve was being repaired.","Was the valve repaired?",NULL},
 {"The workers' shift ended. Rina repaired the valve.","What did Rina repair?","valve"},
 {"Mira said that Talia was 27 years old.","How old was Talia?",NULL},
 {"Talia was not 27 years old.","How old was Talia?",NULL},
 {"\"Talia was 27 years old,\" claimed Mira.","How old was Talia?",NULL},
 {"Mira claimed that the population of the city is 7000.","What is the population of the city?",NULL},
 {"\"The population of the city is 7000,\" said Mira.","What is the population of the city?",NULL},
 {"Mira claimed there were nine gardens.","How many gardens were there?",NULL},
 {"Mira said the city had a population of 7000. The city has a population of 9000.","What is the population of the city?","9000"}
    ,{"«The city has a population of 7000.»","What is the population of the city?",NULL}
    ,{"「Talia was 27 years old.」","How old was Talia?",NULL}
    ,{"『The gate is open.』","Is the gate open?",NULL}
    ,{"Lena was 24 years old.","How old is Lena?",NULL}
    ,{"Lena is 24 years old.","How old was Lena?",NULL}
    ,{"Lena is 24 years old.","How old is Lena?","24"}
    ,{"The population of the city was 7000.","What is the population of the city?",NULL}
    ,{"The city had a population of 7000.","What is the population of the city?",NULL}
    ,{"The city has a population of 9000.","What was the population of the city?",NULL}
    ,{"The city had a population of 7000.","What was the population of the city?","7000"}
    ,{"The city had a population of 7000. The city has a population of 9000.","What is the population of the city?","9000"}
    ,{"There were four chairs. There are six chairs.","How many chairs are there?","six"}
    ,{"There were four chairs. There are six chairs.","How many chairs were there?","four"}
    ,{"There were four chairs.","How many chairs are there?",NULL}
    ,{"There are six chairs.","How many chairs were there?",NULL}
    ,{"There are four chairs. There are six chairs.","How many chairs are there?",NULL}
    ,{"Neri turned 28.","How old was Neri?","28"}
    ,{"Neri turned 28.","How old is Neri?",NULL}
    ,{"Neri turned 28 valves.","How old was Neri?",NULL}
    ,{"Neri turns 28.","How old is Neri?","28"}
    ,{"Neri claimed there were four chairs. There are six chairs.","How many chairs are there?","six"}
    ,{"There once were four chairs. There are six chairs.","How many chairs were there?","four"}
    ,{"There formerly were four chairs.","How many chairs are there?",NULL}
    ,{"There used to be four chairs.","How many chairs were there?","four"}
    ,{"There were four chairs. There will be six chairs.","How many chairs will there be?","six"}
    ,{"There will be six chairs.","How many chairs are there?",NULL}
    ,{"There were four chairs, and there are six chairs.","How many chairs are there?","six"}
    ,{"There will soon be twelve lamps.","How many lamps will there soon be?","twelve"}
    ,{"There are going to be eight desks.","How many desks are there going to be?","eight"}
    ,{"There are going to be eight desks.","How many desks are there?",NULL}
    ,{"There had been seven doors.","How many doors were there?","seven"}
    ,{"There currently are five rooms.","How many rooms are there currently?","five"}
    ,{"There were four rooms.","How many rooms are there currently?",NULL}
    ,{"The capacity of the tank will be 80 liters.","What will the capacity of the tank be?","80 liters"}
    ,{"The tank's capacity will be 80 liters.","What will the tank's capacity be?","80 liters"}
    ,{"The capacity of the tank was 40 liters. The capacity of the tank will be 80 liters.","What will the capacity of the tank be?","80 liters"}
    ,{"The tank's capacity will be 80 liters.","What is the tank's capacity?",NULL}
    ,{"The capacity of the tank was 40 liters.","What will the capacity of the tank be?",NULL}
    ,{"There had been nine benches.","How many benches had there been?","nine"}
    ,{"There are five benches.","How many benches had there been?",NULL}
    ,{"The tank will have a capacity of 80 liters.","What will the capacity of the tank be?","80 liters"}
    ,{"The tank will have a capacity of 80 liters.","What is the capacity of the tank?",NULL}
    ,{"The tank had a capacity of 40 liters. The tank will have a capacity of 80 liters.","What will the capacity of the tank be?","80 liters"}
    ,{"The tank's capacity will soon be 80 liters.","What will the tank's capacity soon be?","80 liters"}
    ,{"The tank's capacity will be 80 liters.","What will the tank's capacity be eventually?","80 liters"}
    ,{"The tank will eventually have a capacity of 80 liters.","What will the tank's capacity be?","80 liters"}
    ,{"The tank might have a capacity of 80 liters.","What will the tank's capacity be?",NULL}
    ,{"There are going to be eight desks. There are three desks.","How many desks are there?","three"}
    ,{"There are going to be eight desks. There are three desks.","How many desks are there going to be?","eight"}
    ,{"The capacity of the main tank will be 90 liters.","What will the capacity of the main tank be?","90 liters"}
    ,{"The capacity of the main tank will be 90 liters.","What will the capacity of the spare tank be?",NULL}
    ,{"The capacity of the tank had been 60 liters.","What had the capacity of the tank been?","60 liters"}
    ,{"The tank's capacity had been 60 liters.","What had the tank's capacity been?","60 liters"}
    ,{"The tank's capacity is 60 liters.","What had the tank's capacity been?",NULL}
    ,{"The width of a doorway will be 80 centimeters.","What will the width of the doorway be?","80 centimeters"},
 {"Mira repaired the bicycle.","What did Mira do?","repaired the bicycle"},
 {"Mira repairs the bicycle.","What does Mira do?","repairs the bicycle"},
 {"Mira was repairing the bicycle.","What was Mira doing?","repairing the bicycle"},
 {"Mira had repaired the bicycle.","What had Mira done?","repaired the bicycle"},
 {"Mira will repair the bicycle.","What will Mira do?","repair the bicycle"},
 {"Mira did not repair the bicycle.","What did Mira not do?","did not repair the bicycle"},
 {"Mira repaired the bicycle with a wrench.","What did Mira do with a wrench?","repaired the bicycle with a wrench"},
 {"Mira repaired the bicycle in the garage. Mira washed the wagon outside.","What did Mira do in the garage?","repaired the bicycle in the garage"},
 {"The bicycle fell.","What happened to the bicycle?","The bicycle fell"},
 {"The bicycle was repaired by Mira.","What happened to the bicycle?","The bicycle was repaired by Mira"},
 {"Mira repaired the bicycle.","What happened to the bicycle?","Mira repaired the bicycle"},
 {"Mira repaired the bicycle.","What happened?","Mira repaired the bicycle"},
 {"The bicycle fell in the garage.","What happened in the garage?","The bicycle fell in the garage"},
 {"Mira repaired the bicycle. Mira washed the wagon.","What did Mira do?",NULL},
 {"Talia repaired the bicycle.","What did Mira do?",NULL},
 {"Mira might repair the bicycle.","What did Mira do?",NULL},
 {"Mira was repairing the bicycle.","What did Mira do?",NULL},
 {"Mira did not repair the bicycle.","What did Mira do?",NULL},
 {"If Mira repaired the bicycle, she would leave.","What did Mira do?",NULL},
 {"Nora said Mira repaired the bicycle.","What did Mira do?",NULL},
 {"Mira repaired the bicycle with a wrench.","What did Mira do with a hammer?",NULL},
 {"Mira repaired the bicycle.","What happened to the wagon?",NULL},
 {"Mira repaired the bicycle.","What happened to Mira?",NULL},
 {"Mira repaired the bicycle.","What did Mira do in the garage?",NULL},
 {"The bicycle was being repaired.","What happened to the bicycle?",NULL},
 {"The bicycle will fall.","What happened to the bicycle?",NULL},
 {"Mira repaired the bicycle or washed the wagon.","What did Mira do?",NULL},
 {"Mira repaired the bicycle if it broke.","What did Mira do?",NULL},
 {"\"Mira repaired the bicycle,\" said Talia.","What did Mira do?",NULL},
 {"Mira repaired the bicycle.","What was Mira doing?",NULL},
 {"Mira repaired the bicycle.","What had Mira done?",NULL},
 {"Mira repaired the bicycle.","What did Mira do to the bicycle?","repaired the bicycle"},
 {"Mira saw the bicycle.","What happened to the bicycle?",NULL},
 {"The workers repair the bicycle.","What do the workers do?","repair the bicycle"},
 {"Mira feels happy.","How does Mira feel?","happy"},
 {"Mira felt very tired.","How did Mira feel?","very tired"},
 {"Mira was feeling sad.","How was Mira feeling?","sad"},
 {"The fabric felt rough.","How did the fabric feel?","rough"},
 {"The soup tasted salty.","How did the soup taste?","salty"},
 {"The bell sounded loud.","How did the bell sound?","loud"},
 {"The garden smelled fresh.","How did the garden smell?","fresh"},
 {"Mira looked nervous.","How did Mira look?","nervous"},
 {"Mira felt the cloth.","How did Mira feel?",NULL},
 {"Mira felt happy. Mira felt sad.","How did Mira feel?",NULL},
 {"Mira was feeling sad.","How did Mira feel?",NULL},
 {"Mira felt sad.","How does Mira feel?",NULL},
 {"Nora said Mira felt happy.","How did Mira feel?",NULL},
 {"Talia looked tired.","How did Mira look?",NULL},
 {"Mira felt happy and calm.","How did Mira feel?","happy and calm"}
};
bool reading_source_views(const Knowledge*,const char*,const char*,Evidence*,bool*);
static const Case view_fixture[]={
    {"It was Mira who repaired the valve.","What did Mira repair?","valve"},
    {"It was Mira who repaired the valve.","Who repaired the valve?","Mira"},
    {"It was Mira who repaired the valve.","Did Mira repair the valve?","一致"},
    {"It was the engineer who repaired the valve.","What did the engineer repair?","valve"},
    {"It was Nora who painted the door.","What did Nora paint?","door"},
    {"It was Omar who opened the window.","Who opened the window?","Omar"},
    {"It was the mechanic who cleaned the filter.","Did the mechanic clean the filter?","一致"},
    {"It was on Monday that Mira repaired the valve.","When did Mira repair the valve?","Monday"},
    {"It was in April that Mira repaired the valve.","When did Mira repair the valve?","April"},
    {"It was in the library that Mira found the book.","Where did Mira find the book?","library"},
    {"It was near the station that Nora opened the shop.","Where did Nora open the shop?","station"},
    {"On Monday, Mira repaired the valve.","When did Mira repair the valve?","Monday"},
    {"In April, Nora painted the door.","When did Nora paint the door?","April"},
    {"In the library, Mira found the book.","Where did Mira find the book?","library"},
    {"At the station, Omar opened the shop.","Where did Omar open the shop?","station"},
    {"Mira, an engineer, repaired the valve.","What did Mira repair?","valve"},
    {"Mira (an engineer) repaired the valve.","What did Mira repair?","valve"},
    {"Nora, the technician, cleaned the filter.","Did Nora clean the filter?","一致"},
    {"Omar (a mechanic) opened the window.","Who opened the window?","Omar"},
    {"Mira, who repaired the valve, painted the door.","What did Mira repair?","valve"},
    {"Mira, who repaired the valve, painted the door.","What did Mira paint?","door"},
    {"Mira (who repaired the valve) painted the door.","Did Mira repair the valve?","一致"},
    {"The valve was repaired by Mira.","What did Mira repair?","valve"},
    {"The valve was repaired by Mira.","Who repaired the valve?","Mira"},
    {"The door was painted by Nora.","Did Nora paint the door?","一致"},
    {"The filter was cleaned by the engineer.","What did the engineer clean?","filter"},
    {"The window was opened by Omar.","Who opened the window?","Omar"},
    {"The filter was cleaned by the engineer.","Did the engineer clean the filter?","一致"},
    {"The gate was opened by the key.","What did the key open?",NULL},
    {"The gate was opened by the station.","What did the station open?",NULL},
    {"The filter was cleaned by the engineer.","What did the doctor clean?",NULL},
    {"The gate was opened by Monday.","What did Monday open?",NULL},
    {"It was Mira who repaired the valve.","Did Nora repair the valve?",NULL},
    {"It was Mira who repaired the valve.","Did Mira repair the door?",NULL},
    {"It was Mira who repaired the valve.","Does Mira repair the valve?",NULL},
    {"It was not Mira who repaired the valve.","Did Mira repair the valve?",NULL},
    {"It might be Mira who repaired the valve.","Did Mira repair the valve?",NULL},
    {"Nora said it was Mira who repaired the valve.","Did Mira repair the valve?",NULL},
    {"\"It was Mira who repaired the valve,\" Nora said.","Did Mira repair the valve?",NULL},
    {"It was Mira who repaired the valve or painted the door.","Did Mira repair the valve?",NULL},
    {"It was Mira who repaired the valve. It was Nora who repaired the valve.","Who repaired the valve?",NULL},
    {"It was on Monday that Mira repaired the valve. It was on Friday that Mira repaired the valve.","When did Mira repair the valve?",NULL},
    {"On Monday, Mira might repair the valve.","Did Mira repair the valve?",NULL},
    {"On Monday, Mira repaired the valve. On Friday, Mira repaired the valve.","When did Mira repair the valve?",NULL},
    {"Mira, an engineer, did not repair the valve.","Did Mira repair the valve?",NULL},
    {"Mira, an engineer, repaired the valve. Mira did not repair the valve.","Did Mira repair the valve?",NULL},
    {"Mira, an engineer repaired the valve.","Did Mira repair the valve?",NULL},
    {"Mira (an engineer, repaired the valve.","Did Mira repair the valve?",NULL},
    {"Mira who repaired the valve painted the door.","Did Mira repair the valve?",NULL},
    {"Mira, who repaired the valve, painted the door.","Did Nora repair the valve?",NULL},
    {"Mira, who repaired the valve, painted the door.","Did Mira paint the valve?",NULL},
    {"The valve was repaired by Monday.","Who repaired the valve?",NULL},
    {"The valve was repaired.","Who repaired the valve?",NULL},
    {"The valve might be repaired by Mira.","Did Mira repair the valve?",NULL},
    {"The valve was repaired by Mira.","Did Mira repair the door?",NULL},
    {"The valve was repaired by Mira.","Does Mira repair the valve?",NULL},
    {"The valve was repaired by Mira. The valve was repaired by Nora.","Who repaired the valve?",NULL},
    {"The valve was repaired by Mira. Nora claimed that Mira repaired the valve.","Did Mira repair the valve?",NULL},
    {"It was the valve that Mira repaired.","What did Mira repair?","valve"},
    {"It was the valve that Mira repaired.","Who repaired the valve?","Mira"},
    {"It was the door that Nora painted.","Did Nora paint the door?","一致"},
    {"It was the window which Omar opened.","What did Omar open?","window"},
    {"What Mira repaired was the valve.","What did Mira repair?","valve"},
    {"What Mira repaired was the valve.","Who repaired the valve?","Mira"},
    {"What Nora painted was the door.","Did Nora paint the door?","一致"},
    {"What Omar opened was the window.","What did Omar open?","window"},
    {"The valve, which Mira repaired, broke.","What did Mira repair?","valve"},
    {"The door (which Nora painted) closed.","Who painted the door?","Nora"},
    {"The filter, which the engineer cleaned, broke.","Did the engineer clean the filter?","一致"},
    {"The library, in which Mira found the book, closed.","Where did Mira find the book?","library"},
    {"The station (at which Omar opened the shop) closed.","Where did Omar open the shop?","station"},
    {"The library, in which Mira found the book, closed.","What did Mira find?","book"},
    {"It was the valve that Mira repaired.","Did Nora repair the valve?",NULL},
    {"It was the valve that Mira repaired.","Did Mira repair the door?",NULL},
    {"What Mira might repair was the valve.","Did Mira repair the valve?",NULL},
    {"What Mira repaired was the valve. What Mira repaired was the door.","What did Mira repair?",NULL},
    {"The valve which Mira repaired broke.","Did Mira repair the valve?",NULL},
    {"The valve, which Mira might repair, broke.","Did Mira repair the valve?",NULL},
    {"The library, in which Mira found the book, closed.","Where did Nora find the book?",NULL},
    {"The library, in which Mira found the book, closed.","Where did Mira find the valve?",NULL},
};

bool reading_source_assertions(const Knowledge*,const char*,const char*,Evidence*,bool*);
static const Case assertion_fixture[]={
    {"The chamber is cold and dry.","Is the chamber cold?","一致"},
    {"The chamber is cold and dry.","Is the chamber both cold and dry?","一致"},
    {"The chamber is cold but not dry.","Is the chamber dry?","反証"},
    {"The chamber is cold but not dry.","Is the chamber not dry?","一致"},
    {"The chamber is neither cold nor dry.","Is the chamber cold?","反証"},
    {"The chamber is neither cold nor dry.","Is the chamber neither cold nor dry?","一致"},
    {"The chamber is cold. The chamber is dry.","Is the chamber both cold and dry?","一致"},
    {"The chamber is cold.","Is the chamber both cold and dry?",NULL},
    {"The chamber is not cold and dry.","Is the chamber cold?",NULL},
    {"The chamber is cold. The chamber is not cold.","Is the chamber cold?",NULL},
    {"The chamber is cold or dry.","Is the chamber cold?",NULL},
    {"The chamber is cold.","Was the chamber cold?",NULL},
    {"The fabric is soft and smooth.","Is the fabric soft?","一致"},
    {"The fabric is soft and smooth.","Is the fabric both soft and smooth?","一致"},
    {"The fabric is soft but not smooth.","Is the fabric smooth?","反証"},
    {"The fabric is soft but not smooth.","Is the fabric not smooth?","一致"},
    {"The fabric is neither soft nor smooth.","Is the fabric soft?","反証"},
    {"The fabric is neither soft nor smooth.","Is the fabric neither soft nor smooth?","一致"},
    {"The fabric is soft. The fabric is smooth.","Is the fabric both soft and smooth?","一致"},
    {"The fabric is soft.","Is the fabric both soft and smooth?",NULL},
    {"The fabric is not soft and smooth.","Is the fabric soft?",NULL},
    {"The fabric is soft. The fabric is not soft.","Is the fabric soft?",NULL},
    {"The fabric is soft or smooth.","Is the fabric soft?",NULL},
    {"The fabric is soft.","Was the fabric soft?",NULL},
    {"The corridor is dark and quiet.","Is the corridor dark?","一致"},
    {"The corridor is dark and quiet.","Is the corridor both dark and quiet?","一致"},
    {"The corridor is dark but not quiet.","Is the corridor quiet?","反証"},
    {"The corridor is dark but not quiet.","Is the corridor not quiet?","一致"},
    {"The corridor is neither dark nor quiet.","Is the corridor dark?","反証"},
    {"The corridor is neither dark nor quiet.","Is the corridor neither dark nor quiet?","一致"},
    {"The corridor is dark. The corridor is quiet.","Is the corridor both dark and quiet?","一致"},
    {"The corridor is dark.","Is the corridor both dark and quiet?",NULL},
    {"The corridor is not dark and quiet.","Is the corridor dark?",NULL},
    {"The corridor is dark. The corridor is not dark.","Is the corridor dark?",NULL},
    {"The corridor is dark or quiet.","Is the corridor dark?",NULL},
    {"The corridor is dark.","Was the corridor dark?",NULL},
    {"The soup is hot and salty.","Is the soup hot?","一致"},
    {"The soup is hot and salty.","Is the soup both hot and salty?","一致"},
    {"The soup is hot but not salty.","Is the soup salty?","反証"},
    {"The soup is hot but not salty.","Is the soup not salty?","一致"},
    {"The soup is neither hot nor salty.","Is the soup hot?","反証"},
    {"The soup is neither hot nor salty.","Is the soup neither hot nor salty?","一致"},
    {"The soup is hot. The soup is salty.","Is the soup both hot and salty?","一致"},
    {"The soup is hot.","Is the soup both hot and salty?",NULL},
    {"The soup is not hot and salty.","Is the soup hot?",NULL},
    {"The soup is hot. The soup is not hot.","Is the soup hot?",NULL},
    {"The soup is hot or salty.","Is the soup hot?",NULL},
    {"The soup is hot.","Was the soup hot?",NULL},
    {"The patient is tired and hungry.","Is the patient tired?","一致"},
    {"The patient is tired and hungry.","Is the patient both tired and hungry?","一致"},
    {"The patient is tired but not hungry.","Is the patient hungry?","反証"},
    {"The patient is tired but not hungry.","Is the patient not hungry?","一致"},
    {"The patient is neither tired nor hungry.","Is the patient tired?","反証"},
    {"The patient is neither tired nor hungry.","Is the patient neither tired nor hungry?","一致"},
    {"The patient is tired. The patient is hungry.","Is the patient both tired and hungry?","一致"},
    {"The patient is tired.","Is the patient both tired and hungry?",NULL},
    {"The patient is not tired and hungry.","Is the patient tired?",NULL},
    {"The patient is tired. The patient is not tired.","Is the patient tired?",NULL},
    {"The patient is tired or hungry.","Is the patient tired?",NULL},
    {"The patient is tired.","Was the patient tired?",NULL},
    {"The surface is rough and wet.","Is the surface rough?","一致"},
    {"The surface is rough and wet.","Is the surface both rough and wet?","一致"},
    {"The surface is rough but not wet.","Is the surface wet?","反証"},
    {"The surface is rough but not wet.","Is the surface not wet?","一致"},
    {"The surface is neither rough nor wet.","Is the surface rough?","反証"},
    {"The surface is neither rough nor wet.","Is the surface neither rough nor wet?","一致"},
    {"The surface is rough. The surface is wet.","Is the surface both rough and wet?","一致"},
    {"The surface is rough.","Is the surface both rough and wet?",NULL},
    {"The surface is not rough and wet.","Is the surface rough?",NULL},
    {"The surface is rough. The surface is not rough.","Is the surface rough?",NULL},
    {"The surface is rough or wet.","Is the surface rough?",NULL},
    {"The surface is rough.","Was the surface rough?",NULL},
    {"The room is warm and bright.","Is the room warm?","一致"},
    {"The room is warm and bright.","Is the room both warm and bright?","一致"},
    {"The room is warm but not bright.","Is the room bright?","反証"},
    {"The room is warm but not bright.","Is the room not bright?","一致"},
    {"The room is neither warm nor bright.","Is the room warm?","反証"},
    {"The room is neither warm nor bright.","Is the room neither warm nor bright?","一致"},
    {"The room is warm. The room is bright.","Is the room both warm and bright?","一致"},
    {"The room is warm.","Is the room both warm and bright?",NULL},
    {"The room is not warm and bright.","Is the room warm?",NULL},
    {"The room is warm. The room is not warm.","Is the room warm?",NULL},
    {"The room is warm or bright.","Is the room warm?",NULL},
    {"The room is warm.","Was the room warm?",NULL},
    {"The bell is loud and clear.","Is the bell loud?","一致"},
    {"The bell is loud and clear.","Is the bell both loud and clear?","一致"},
    {"The bell is loud but not clear.","Is the bell clear?","反証"},
    {"The bell is loud but not clear.","Is the bell not clear?","一致"},
    {"The bell is neither loud nor clear.","Is the bell loud?","反証"},
    {"The bell is neither loud nor clear.","Is the bell neither loud nor clear?","一致"},
    {"The bell is loud. The bell is clear.","Is the bell both loud and clear?","一致"},
    {"The bell is loud.","Is the bell both loud and clear?",NULL},
    {"The bell is not loud and clear.","Is the bell loud?",NULL},
    {"The bell is loud. The bell is not loud.","Is the bell loud?",NULL},
    {"The bell is loud or clear.","Is the bell loud?",NULL},
    {"The bell is loud.","Was the bell loud?",NULL},
    {"The workshop has a lathe and a drill.","Does the workshop have a lathe?","一致"},
    {"The workshop has a lathe and a drill.","Does the workshop have both a lathe and a drill?","一致"},
    {"The workshop has no lathe.","Does the workshop have a lathe?","反証"},
    {"The workshop does not have a lathe.","Doesn't the workshop have a lathe?","一致"},
    {"The workshop has a lathe.","Does the workshop have a drill?",NULL},
    {"The workshop has a lathe.","Did the workshop have a lathe?",NULL},
    {"The workshop has a lathe. The workshop does not have a lathe.","Does the workshop have a lathe?",NULL},
    {"The laboratory has a freezer and a cabinet.","Does the laboratory have a freezer?","一致"},
    {"The laboratory has a freezer and a cabinet.","Does the laboratory have both a freezer and a cabinet?","一致"},
    {"The laboratory has no freezer.","Does the laboratory have a freezer?","反証"},
    {"The laboratory does not have a freezer.","Doesn't the laboratory have a freezer?","一致"},
    {"The laboratory has a freezer.","Does the laboratory have a cabinet?",NULL},
    {"The laboratory has a freezer.","Did the laboratory have a freezer?",NULL},
    {"The laboratory has a freezer. The laboratory does not have a freezer.","Does the laboratory have a freezer?",NULL},
    {"The clinic has a thermometer and a stretcher.","Does the clinic have a thermometer?","一致"},
    {"The clinic has a thermometer and a stretcher.","Does the clinic have both a thermometer and a stretcher?","一致"},
    {"The clinic has no thermometer.","Does the clinic have a thermometer?","反証"},
    {"The clinic does not have a thermometer.","Doesn't the clinic have a thermometer?","一致"},
    {"The clinic has a thermometer.","Does the clinic have a stretcher?",NULL},
    {"The clinic has a thermometer.","Did the clinic have a thermometer?",NULL},
    {"The clinic has a thermometer. The clinic does not have a thermometer.","Does the clinic have a thermometer?",NULL},
    {"The kitchen has an oven and a sink.","Does the kitchen have an oven?","一致"},
    {"The kitchen has an oven and a sink.","Does the kitchen have both an oven and a sink?","一致"},
    {"The kitchen has no oven.","Does the kitchen have an oven?","反証"},
    {"The kitchen does not have an oven.","Doesn't the kitchen have an oven?","一致"},
    {"The kitchen has an oven.","Does the kitchen have a sink?",NULL},
    {"The kitchen has an oven.","Did the kitchen have an oven?",NULL},
    {"The kitchen has an oven. The kitchen does not have an oven.","Does the kitchen have an oven?",NULL},
    {"The mechanic repaired the lift.","Did the mechanic repair the lift?","一致"},
    {"The mechanic didn't repair the lift.","Did the mechanic repair the lift?","反証"},
    {"The mechanic did not repair the lift.","Did the mechanic not repair the lift?","一致"},
    {"The mechanic repaired the lift.","Didn't the mechanic repair the lift?","反証"},
    {"The mechanic repaired the lift.","Does the mechanic repair the lift?",NULL},
    {"The mechanic repaired the lift.","Did the mechanic repair the other object?",NULL},
    {"If the mechanic repaired the lift, the job ended.","Did the mechanic repair the lift?",NULL},
    {"Nora said the mechanic repaired the lift.","Did the mechanic repair the lift?",NULL},
    {"The mechanic repaired the lift. The mechanic did not repair the lift.","Did the mechanic repair the lift?",NULL},
    {"The artist painted the wall.","Did the artist paint the wall?","一致"},
    {"The artist didn't paint the wall.","Did the artist paint the wall?","反証"},
    {"The artist did not paint the wall.","Did the artist not paint the wall?","一致"},
    {"The artist painted the wall.","Didn't the artist paint the wall?","反証"},
    {"The artist painted the wall.","Does the artist paint the wall?",NULL},
    {"The artist painted the wall.","Did the artist paint the other object?",NULL},
    {"If the artist painted the wall, the job ended.","Did the artist paint the wall?",NULL},
    {"Nora said the artist painted the wall.","Did the artist paint the wall?",NULL},
    {"The artist painted the wall. The artist did not paint the wall.","Did the artist paint the wall?",NULL},
    {"The driver opened the gate.","Did the driver open the gate?","一致"},
    {"The driver didn't open the gate.","Did the driver open the gate?","反証"},
    {"The driver did not open the gate.","Did the driver not open the gate?","一致"},
    {"The driver opened the gate.","Didn't the driver open the gate?","反証"},
    {"The driver opened the gate.","Does the driver open the gate?",NULL},
    {"The driver opened the gate.","Did the driver open the other object?",NULL},
    {"If the driver opened the gate, the job ended.","Did the driver open the gate?",NULL},
    {"Nora said the driver opened the gate.","Did the driver open the gate?",NULL},
    {"The driver opened the gate. The driver did not open the gate.","Did the driver open the gate?",NULL},
    {"The worker cleaned the filter.","Did the worker clean the filter?","一致"},
    {"The worker didn't clean the filter.","Did the worker clean the filter?","反証"},
    {"The worker did not clean the filter.","Did the worker not clean the filter?","一致"},
    {"The worker cleaned the filter.","Didn't the worker clean the filter?","反証"},
    {"The worker cleaned the filter.","Does the worker clean the filter?",NULL},
    {"The worker cleaned the filter.","Did the worker clean the other object?",NULL},
    {"If the worker cleaned the filter, the job ended.","Did the worker clean the filter?",NULL},
    {"Nora said the worker cleaned the filter.","Did the worker clean the filter?",NULL},
    {"The worker cleaned the filter. The worker did not clean the filter.","Did the worker clean the filter?",NULL},
    {"There is a leak.","Is there a leak?","一致"},
    {"There is no leak.","Is there a leak?","反証"},
    {"There was no leak.","Was there a leak?","反証"},
    {"There is a leak.","Isn't there a leak?","反証"},
    {"There is no leak.","Is there a crack?",NULL},
    {"There was a leak.","Is there a leak?",NULL},
    {"The chamber is not cold but dry.","Is the chamber dry?","一致"},
    {"The chamber is not cold and is dry.","Is the chamber cold?","反証"},
    {"The chamber is cold but not dry.","Is the chamber both cold and dry?","反証"},
    {"The chamber is cold.","Is the chamber neither cold nor dry?","反証"},
    {"The chamber is not cold.","Is the chamber both cold and dry?","反証"},
    {"The chamber is cold.","Is the chamber not cold?","反証"},
    {"The chamber is cold.","Isn't the chamber cold?","反証"},
    {"The chamber is cold.","Is the warehouse cold?",NULL},
    {"The chamber is cold.","Is the chamber very cold?",NULL},
    {"The chamber is very cold.","Is the chamber cold?",NULL},
    {"\"The chamber is cold,\" Nora said.","Is the chamber cold?",NULL},
    {"The chamber might be cold.","Is the chamber cold?",NULL},
    {"The chamber is only cold.","Is the chamber cold?",NULL},
    {"The chamber is cold and dry.","Isn't the chamber cold and dry?",NULL},
    {"The chamber is not cold.","Is the chamber dry?",NULL},
    {"The chamber is cold. The chamber is not dry. The chamber is dry.","Is the chamber both cold and dry?",NULL},
};


/* Independent synthetic grammar/scope validation. The same operations
 * are crossed with unrelated occupations, objects and domains. */
bool reading_source_clausegraph(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct {const char*actor,*other,*past,*base,*object,*past2,*base2,*object2;} GraphDomain;
static const GraphDomain graph_domains[]={
 {"Mira","Nora","repaired","repair","the valve","opened","open","the gate"},
 {"Kera","Toma","painted","paint","the door","cleaned","clean","the window"},
 {"The gardener","The baker","planted","plant","the tree","baked","bake","the cake"},
 {"The driver","The mechanic","parked","park","the truck","checked","check","the engine"},
 {"The artist","The teacher","drew","draw","the picture","wrote","write","the letter"},
 {"The nurse","The doctor","carried","carry","the bag","examined","examine","the patient"},
 {"The carpenter","The engineer","cut","cut","the board","tested","test","the motor"},
 {"The musician","The singer","played","play","the violin","recorded","record","the song"},
};
static bool graph_check(const Knowledge*k,const char*b,const char*q,const char*v,bool expect_polar){
    Evidence out={0};ReadIndex index={0};bool polar=false;
    bool ok=reading_source_clausegraph(k,b,&index,q,&out,&polar);
    const char*got=out.n?out.e[0].value:NULL;
    bool match=ok&&((!v&&!got)||(v&&got&&polar==expect_polar&&
                chat_equal(v,got)&&reading_raw_proof_valid(b,&out)));
    if(!match)fprintf(stderr,"FAIL graph %s / %s => %s wanted %s\n",b,q,got?got:"",v?v:"");
    evidence_free(&out);return match;
}
static void graph_matrix(const Knowledge*k,size_t*pass,size_t*total){
    char b[512],q[256];
#define GC(V,P) do{(*total)++;*pass+=graph_check(k,b,q,V,P);}while(0)
    for(size_t i=0;i<sizeof graph_domains/sizeof *graph_domains;i++){
        const GraphDomain*d=&graph_domains[i];
        snprintf(b,sizeof b,"%s %s %s, and %s %s %s.",d->actor,d->past,d->object,d->other,d->past2,d->object2);
        snprintf(q,sizeof q,"Did %s %s %s?",d->actor,d->base,d->object);GC("一致",true);
        snprintf(q,sizeof q,"Did %s %s %s?",d->other,d->base2,d->object2);GC("一致",true);
        snprintf(q,sizeof q,"Did %s %s %s?",d->actor,d->base2,d->object2);GC(NULL,true);
        snprintf(q,sizeof q,"Did %s not %s %s?",d->other,d->base2,d->object2);GC("反証",true);
        snprintf(b,sizeof b,"%s %s %s, but %s did not %s %s.",d->actor,d->past,d->object,d->other,d->base2,d->object2);
        snprintf(q,sizeof q,"Did %s %s %s?",d->other,d->base2,d->object2);GC("反証",true);
        snprintf(q,sizeof q,"Did %s %s %s?",d->actor,d->base,d->object);GC("一致",true);
        snprintf(b,sizeof b,"Because %s %s %s, %s %s %s.",d->actor,d->past,d->object,d->other,d->past2,d->object2);
        snprintf(q,sizeof q,"Did %s %s %s?",d->actor,d->base,d->object);GC("一致",true);
        snprintf(q,sizeof q,"Did %s %s %s?",d->other,d->base2,d->object2);GC("一致",true);
        snprintf(b,sizeof b,"%s %s %s because %s %s %s.",d->other,d->past2,d->object2,d->actor,d->past,d->object);
        snprintf(q,sizeof q,"Did %s %s %s?",d->actor,d->base,d->object);GC("一致",true);
        snprintf(b,sizeof b,"If %s %s %s, %s %s %s.",d->actor,d->past,d->object,d->other,d->past2,d->object2);
        GC(NULL,true);
        snprintf(b,sizeof b,"%s said that %s %s %s.",d->other,d->actor,d->past,d->object);GC(NULL,true);
        snprintf(b,sizeof b,"%s can %s %s.",d->actor,d->base,d->object);
        snprintf(q,sizeof q,"Can %s %s %s?",d->actor,d->base,d->object);GC("一致",true);
        snprintf(q,sizeof q,"Did %s %s %s?",d->actor,d->base,d->object);GC(NULL,true);
        /* The normalized contractions supported by this source tokenizer
           are explicitly exercised with can't rather than an invented token. */
        snprintf(b,sizeof b,"%s can't %s %s.",d->actor,d->base,d->object);
        snprintf(q,sizeof q,"Can %s %s %s?",d->actor,d->base,d->object);GC("反証",true);
        snprintf(b,sizeof b,"%s %s %s, and %s %s %s. %s did not %s %s.",d->actor,d->past,d->object,d->other,d->past2,d->object2,d->actor,d->base,d->object);
        snprintf(q,sizeof q,"Did %s %s %s?",d->actor,d->base,d->object);GC(NULL,true);
    }
    const Case cases[]={
      {"Mira repaired the valve and opened the gate.","Did Mira open the gate?","一致"},
      {"Mira repaired the valve but did not open the gate.","Did Mira open the gate?","反証"},
      {"Mira did not repair the valve and open the gate.","Did Mira open the gate?",NULL},
      {"Mira repaired the valve or opened the gate.","Did Mira open the gate?",NULL},
      {"Mira repaired the valve and opened the gate.","Did Nora open the gate?",NULL},
      {"Mira repaired the valve and opened the gate.","Does Mira open the gate?",NULL},
      {"Mira repaired the valve and opened the gate.","Did Mira open the window?",NULL},
      {"Mira repaired the valve and opened the gate.","What did Mira open?","gate"},
      {"The gardener planted a tree, and the baker baked a cake.","What did the baker bake?","cake"},
      {"Because the gardener planted a tree, the baker baked a cake.","What did the gardener plant?","tree"},
      {"Because the gardener planted a tree, the baker baked a cake.","What did the baker bake?","cake"},
      {"Mira repaired the valve and opened the gate on Monday.","Did Mira open the gate?","一致"},
      {"Mira repaired the valve and opened the gate on Monday.","Did Mira open the gate on Tuesday?",NULL},
      {"Mira repaired the valve and opened the gate on Monday.","When did Mira open the gate?","Monday"},
      {"Mira was painting the door, and Nora opened the gate.","Was Mira painting the door?","一致"},
      {"Mira was painting the door, and Nora opened the gate.","Did Mira paint the door?",NULL},
      {"Mira has painted the door, and Nora has opened the gate.","Has Nora opened the gate?","一致"},
      {"Mira has painted the door, and Nora has opened the gate.","Did Nora open the gate?",NULL},
      {"The door was painted by Mira, and the gate was opened by Nora.","Was the gate opened by Nora?","一致"},
      {"The door was painted by Mira, and the gate was opened by Nora.","Was the gate opened by Mira?",NULL},
      {"After Mira repaired the valve, Nora opened the gate.","Did Mira repair the valve?","一致"},
      {"Before Mira repaired the valve, Nora left.","Did Mira repair the valve?",NULL},
      {"Mira died before Nora opened the gate.","Did Nora open the gate?",NULL},
      {"Although Mira repaired the valve, Nora opened the gate.","Did Nora open the gate?","一致"},
      {"Mira did not leave because Nora opened the gate.","Did Nora open the gate?",NULL},
      {"Nora said, \"Mira repaired the valve and opened the gate.\"","Did Mira open the gate?",NULL},
      {"Mira repaired the valve and opened the gate?","Did Mira open the gate?",NULL},
      {"Mira repaired the valve and opened the gate. Mira opened the door.","What did Mira open?",NULL},
      {"Mira might repair the valve.","Might Mira repair the valve?","一致"},
      {"Mira might repair the valve.","Did Mira repair the valve?",NULL},
      {"Mira might repair the valve.","Must Mira repair the valve?",NULL},
      {"Mira repaired the valve, cleaned the window, and opened the gate.","Did Mira clean the window?","一致"},
      {"Mira repaired the valve, cleaned the window, and opened the gate.","What did Mira clean?","window"},
      {"Mira repaired the valve, cleaned the window, and opened the gate.","Did Mira open the gate?","一致"},
      {"Mira repaired the valve, cleaned the window, and opened the gate.","Did Mira clean the door?",NULL},
      {"Mira repaired the valve, and Nora wrote that Mira opened the gate.","Did Mira open the gate?",NULL},
      {"Mira repaired the valve, and Nora wrote a letter.","Did Nora write a letter?","一致"},
      {"Mira repaired the valve, and Nora wrote a letter.","Did Mira write a letter?",NULL},
      {"The teacher wrote the letter because the driver opened the gate.","Did the driver open the gate?","一致"},
      {"The teacher wrote the letter although the mechanic repaired the lift.","Did the mechanic repair the lift?","一致"},
      {"After the driver opened the gate, the teacher wrote the letter.","Did the driver open the gate?","一致"},
      {"The teacher wrote the driver opened the gate because the mechanic repaired the lift.","Did the driver open the gate?",NULL},
      {"The teacher wrote that the driver opened the gate because the mechanic repaired the lift.","Did the mechanic repair the lift?",NULL},
      {"The teacher wrote the letter because the driver opened the gate.","Did the teacher open the gate?",NULL},
    };
    for(size_t j=0;j<sizeof cases/sizeof *cases;j++){
        const Case*x=&cases[j];bool p=x->want&&
          (chat_equal(x->want,"一致")||chat_equal(x->want,"反証"));
        (*total)++;*pass+=graph_check(k,x->body,x->q,x->want,p);
    }
#undef GC
}

int main(void){
    Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
    size_t pass=0;
    for(size_t j=0;j<sizeof fixture/sizeof *fixture;j++){
        Evidence out={0};bool polar=false;ReadIndex index={0};const Case*c=fixture+j;
        bool ok=reading_score_profile(&k,c->body,&index,c->q,&out,&polar);
        const char*v=out.n?out.e[0].value:NULL;
        bool matched=ok&&((!c->want&&!v)||(c->want&&v&&chat_equal(c->want,v)&&reading_raw_proof_valid(c->body,&out)));
        printf("%s %zu %s => [%s] wanted [%s]\n",matched?"OK":"FAIL",j+1,c->q,v?v:"",c->want?c->want:"");
        pass+=matched;evidence_free(&out);
    }
    for(size_t j=0;j<sizeof view_fixture/sizeof *view_fixture;j++){
        Evidence out={0};bool polar=false;const Case*c=view_fixture+j;
        bool ok=reading_source_views(&k,c->body,c->q,&out,&polar);
        const char*v=out.n?out.e[0].value:NULL;
        bool matched=ok&&((!c->want&&!v)||(c->want&&v&&chat_equal(c->want,v)&&reading_raw_proof_valid(c->body,&out)));
        printf("%s view %zu %s => [%s] wanted [%s]\n",matched?"OK":"FAIL",j+1,c->q,v?v:"",c->want?c->want:"");
        pass+=matched;evidence_free(&out);
    }
    for(size_t j=0;j<sizeof assertion_fixture/sizeof *assertion_fixture;j++){
        Evidence out={0};bool polar=false;const Case*c=assertion_fixture+j;
        bool ok=reading_source_assertions(&k,c->body,c->q,&out,&polar);
        const char*v=out.n?out.e[0].value:NULL;
        bool matched=ok&&((!c->want&&!v)||(c->want&&v&&polar&&chat_equal(c->want,v)&&reading_raw_proof_valid(c->body,&out)));
        printf("%s assertion %zu %s => [%s] wanted [%s]\n",matched?"OK":"FAIL",j+1,c->q,v?v:"",c->want?c->want:"");
        pass+=matched;evidence_free(&out);
    }
    size_t total=sizeof fixture/sizeof *fixture+sizeof view_fixture/sizeof *view_fixture+sizeof assertion_fixture/sizeof *assertion_fixture;
    graph_matrix(&k,&pass,&total);
    printf("%zu/%zu\n",pass,total);
    kb_close(&k);return pass==total?0:1;
}

