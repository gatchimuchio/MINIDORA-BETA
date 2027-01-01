/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_u_quant.h"
#include <assert.h>

static size_t checks;
static void check(const char *body,const char *q,const char *expected,bool conflict){
 Evidence e={0};bool polar=false,recognized=false,contrary=false;
 if(!reading_u_quant_status(NULL,body,NULL,q,&e,&polar,&recognized,&contrary))abort();
 if(contrary!=conflict||(expected?(!recognized||e.n!=1||strcmp(expected,e.e[0].value)):e.n!=0)){
    fprintf(stderr,"body: %s\nq: %s\nexpected: %s c=%d; got: %s r=%d c=%d\n",body,q,expected?expected:"<none>",conflict,e.n?e.e[0].value:"<none>",recognized,contrary);
    abort();
 }
 if(e.n&&!strstr(body,e.e[0].document))abort();
 evidence_free(&e);checks++;
}
int main(void){
 const struct {const char*past,*base,*noun;} families[]={
 {"collected","collect","shells"},{"purchased","purchase","books"},{"sold","sell","tickets"},
 {"received","receive","letters"},{"produced","produce","chairs"},{"won","win","medals"},
 {"lost","lose","keys"},{"found","find","coins"},{"wrote","write","reports"},
 {"visited","visit","museums"},{"planted","plant","trees"},{"delivered","deliver","parcels"},
 {"ate","eat","pears"},{"caught","catch","fish"},{"carried","carry","bags"},
 {"repaired","repair","radios"},{"harvested","harvest","pumpkins"},{"finished","finish","tasks"},
 {"printed","print","posters"},{"sent","send","messages"},{"ordered","order","pens"},
 {"built","build","sheds"},{"rescued","rescue","cats"},{"trained","train","dogs"},
 {"observed","observe","birds"},{"hired","hire","workers"},{"returned","return","baskets"},
 {"used","use","cups"},{"stored","store","boxes"},{"processed","process","forms"},
 {"tested","test","boards"},{"sorted","sort","cards"},{"transported","transport","crates"},
 {"brought","bring","bottles"},{"opened","open","doors"},{"photographed","photograph","flowers"},
 {"drew","draw","pictures"},{"sang","sing","songs"},{"donated","donate","coats"},
 {"borrowed","borrow","tools"},{"owned","own","bicycles"}
 };
 for(size_t i=0;i<sizeof families/sizeof *families;i++)for(int j=1;j<=6;j++){
    char body[512],q[256],num[32];const char*verb=families[i].past,*base=families[i].base,*noun=families[i].noun;
    snprintf(body,sizeof body,"Rina %s %d %s. Vera %s %d %s. Niko %s %d %s.",verb,j+12,noun,verb,j+4,noun,verb,j+8,noun);
    snprintf(q,sizeof q,"Who %s the most %s?",verb,noun);check(body,q,"Rina",false);
    snprintf(q,sizeof q,"Who %s the fewest %s?",verb,noun);check(body,q,"Vera",false);
    snprintf(q,sizeof q,"How many %s did Rina %s?",noun,base);snprintf(num,sizeof num,"%d",j+12);check(body,q,num,false);
    snprintf(q,sizeof q,"How many %s did Rina and Vera %s together?",noun,base);snprintf(num,sizeof num,"%d",2*j+16);check(body,q,num,false);
    snprintf(q,sizeof q,"Who %s more than %d %s?",verb,j+9,noun);check(body,q,"Rina",false);
    snprintf(q,sizeof q,"Who %s at most %d %s?",verb,j+4,noun);check(body,q,"Vera",false);
    snprintf(q,sizeof q,"Who %s exactly %d %s?",verb,j+8,noun);check(body,q,"Niko",false);
    snprintf(q,sizeof q,"Who %s fewer than %d %s?",verb,j+7,noun);check(body,q,"Vera",false);
    snprintf(q,sizeof q,"How many of Rina and Vera %s more than %d %s?",verb,j+9,noun);check(body,q,"1",false);
 }
 check("Alma was 17 years old. Sara was 14 years old.","Who was the oldest?","Alma",false);
 check("Alma was 17 years old. Sara was 14 years old.","Which of Alma and Sara was younger?","Sara",false);
 check("Alma was 17 years old. Sara was 14 years old.","Was Alma older than Sara?","一致",false);
 check("Alma was 17 years old. Sara was 14 years old.","Was Sara older than Alma?","反証",false);
 check("Alma was 17 years old. Sara was 14 years old.","What was the average age of Alma and Sara?","15.5",false);
 check("Alma was 17 years old. Sara was 14 years old.","How old was Alma?","17",false);
 check("The weight of a cylinder was 3 kilograms. The weight of a plate was 2500 grams.","What was the difference weight between cylinder and plate?","0.5 kg",false);
 check("The width of C was 1.5 meters. The width of D was 90 centimeters.","What was the range width of C and D?","0.6 m",false);
 check("Lara's score was 10 points. Mara's score was 15 points.","What was the total score of Lara and Mara?","25",false);
 check("Lara's score was 10 points. Mara's score was 15 points.","What was the maximum score?","15",false);
 check("Rita collected 10 medals and 4 shells.","How many shells did Rita collect?","4",false);
 check("Rita collected 10 medals and Tia collected 4 medals.","Who collected the most medals?","Rita",false);
 check("Rita collected 10 medals. Tia collected 10 medals.","Who collected the most medals?",NULL,true);
 check("Rita collected 10 medals. Rita collected 11 medals.","How many medals did Rita collect?",NULL,true);
 check("Rita collected 10 medals. Rita collected 10 medals.","How many medals did Rita collect?","10",false);
 check("Rita collected 10 medals. Tia collected 4 shells.","Who collected the most medals?",NULL,false);
 check("Rita may have collected 10 medals. Tia collected 4 medals.","How many medals did Rita collect?",NULL,false);
 check("Rita collected 10 medals.","How many coins did Rita collect?",NULL,false);
 check("Rita collected 10 medals.","How many medals does Rita collect?",NULL,false);
 check("The price of Arden was 12 dollars. The price of Beryl was 9 euros.","Which was the cheapest?",NULL,true);
 check("アオイの年齢は17歳です。ミナの年齢は14歳です。","アオイの年齢は何歳ですか？","17",false);
 check("アオイの年齢は17歳です。ミナの年齢は14歳です。","アオイとミナの年齢の平均は",NULL,false);
 check("アオイの年齢は17歳です。ミナの年齢は14歳です。","アオイとミナの年齢の平均","15.5",false);
 check("Alma was 17 years old. Sara was 14 years old.","How much older was Alma than Sara?","3",false);
 check("Blue team scored 13 points. Green team scored 19 points. Player Six scored 40 points.","Which team scored the most points?","Green team",false);
 check("Nilo scored 15 points. June scored 17 points.","Who scored the most points?","June",false);
 check("Nilo scored 15 points. June scored 17 points.","How many points did June score?","17",false);
 check("Mira weighed 9000 grams.","How many kilograms did Mira weigh?","9",false);
 check("The weight of a cylinder was 3 kilograms. The weight of a plate was 2500 grams.","What was the difference in weight between cylinder and plate?","0.5 kg",false);
 check("Ira had no pens. Dora had 7 pens.","How many pens did Ira have?","0",false);
 check("Ira did not collect any stamps. Dora collected 7 stamps.","Who collected the fewest stamps?","Ira",false);
 check("Ira didn't collect any stamps. Dora collected 7 stamps.","How many stamps did Ira collect?","0",false);
 check("Ira probably had no pens.","How many pens did Ira have?",NULL,false);
 check("The price of Copper was $12. The price of Zinc was $9.","Which was the cheapest?","Zinc",false);
 check("Mira was 5 feet 6 inches tall.","How tall was Mira?","5.5 feet",false);
 check("The duration of Act One was 1 hour and 30 minutes. The duration of Act Two was 60 minutes.","What was the total duration of Act One and Act Two?","2.5 hours",false);
 check("Mara bought 5% shares. Juno bought 7 shares.","How many shares did Mara and Juno buy together?",NULL,false);
 check("Mara bought $5 apples. Juno bought 7 apples.","How many apples did Mara and Juno buy together?",NULL,false);
 check("Mara bought -5 apples. Juno bought 7 apples.","How many apples did Mara and Juno buy together?",NULL,false);
 check("Mara was 150 cm tall. Juno was 175 cm tall.","How much taller was Mara than Juno?",NULL,true);
 check("The crate weighed 400 kg. Mara weighed 70 kg. Juno weighed 60 kg.","Who was the heaviest?","Mara",false);
 check("Mara is 12 years old. Juno is 16 years old. The building is 300 years old.","Who is the oldest?","Juno",false);
 check("Mara bought 3 apples. Juno bought 5 apples. Neri bought about 20 apples.","Who bought the most apples?",NULL,false);
 check("Mara bought 3 apples. Juno bought 5 apples. Either Neri bought 20 apples or Ana bought 30 apples.","Who bought the most apples?",NULL,false);
 check("Mara bought 3 apples. Juno bought 5 apples. Neri bought about 20 pears.","Who bought the most apples?","Juno",false);
 check("Lara's score was 10 points. Mara's score was 20 points. Nora's score was 30 points.","What was the median score of Lara, Mara and Nora?","20",false);
 check("Lara's score was 10 points. Mara's score was 20 points. Nora's score was 30 points.","What was the midrange score of Lara, Mara and Nora?","20",false);
 check("Lara's score was 10 points. Mara's score was 20 points.","What was the population standard deviation of score of Lara and Mara?","5",false);
 check("Lara's score was 10 points. Mara's score was 20 points.","What was the mean absolute deviation of score of Lara and Mara?","5",false);
 check("Lara's score was 10 points. Mara's score was 20 points.","What was the percentage change in score from Lara to Mara?","100%",false);
 check("Lara's score was 10 points. Mara's score was 20 points.","What was the percentage change in score from Mara to Lara?","-50%",false);
 check("Lara's score was 0 points. Mara's score was 20 points.","What was the percentage change in score from Lara to Mara?",NULL,false);
 check("Rita collected 10 medals. Tia collected 4 medals.","How many of Rita and Tia collected at least 4 medals?","2",false);
 check("Rita collected 10 medals. Tia collected 4 medals.","How many of Rita and Tia collected at most 4 medals?","1",false);
 check("The width of C was 1.5 meters. The width of D was 90 centimeters.","What was the median width of C and D?","1.2 m",false);
 /* Affine variations on the source quantities, not on benchmark prompts. */
 for(int j=1;j<=24;j++){
   char body[256],want[32];
   snprintf(body,sizeof body,"Ari's score was %d points. Beni's score was %d points. Cora's score was %d points.",j,j+2,j+4);
   snprintf(want,sizeof want,"%d",j+2);
   check(body,"What was the median score of Cora, Ari and Beni?",want,false);
   check(body,"What was the midrange score of Ari, Beni and Cora?",want,false);
   check(body,"What was the sample standard deviation of score of Ari, Beni and Cora?","2",false);
   check(body,"What was the population standard deviation of score of Ari and Cora?","2",false);
 }

 /* Vary item and event across the established source families. */
 for(size_t i=0;i<sizeof families/sizeof *families;i++){
  char body[512],q[256];
  const char *verb=families[i].past,*noun=families[i].noun,*base=families[i].base;
  snprintf(body,sizeof body,"Ari %s 4 %s. Beni %s 8 %s. Cora %s 12 %s.",verb,noun,verb,noun,verb,noun);
  snprintf(q,sizeof q,"What was the average number of %s that Ari and Beni %s?",noun,verb);check(body,q,"6",false);
  snprintf(q,sizeof q,"What was the median number of %s that Cora, Ari and Beni %s?",noun,verb);check(body,q,"8",false);
  snprintf(q,sizeof q,"What was the total number of %s that Beni and Cora %s?",noun,verb);check(body,q,"20",false);
  snprintf(q,sizeof q,"Did Cora %s more %s than Ari?",base,noun);check(body,q,"一致",false);
  snprintf(q,sizeof q,"Did Cora %s fewer %s than Ari?",base,noun);check(body,q,"反証",false);
  snprintf(q,sizeof q,"How many more %s did Cora %s than Ari?",noun,base);check(body,q,"8",false);
  snprintf(q,sizeof q,"How many fewer %s did Ari %s than Cora?",noun,base);check(body,q,"8",false);
  snprintf(q,sizeof q,"How many fewer %s did Cora %s than Ari?",noun,base);check(body,q,NULL,true);
  snprintf(q,sizeof q,"What was the mean absolute deviation of the number of %s that Ari and Cora %s?",noun,verb);check(body,q,"4",false);
  snprintf(q,sizeof q,"What was the population standard deviation of the number of %s that Ari and Cora %s?",noun,verb);check(body,q,"4",false);
  snprintf(q,sizeof q,"What was the sample standard deviation of the number of %s that Cora, Ari and Beni %s?",noun,verb);check(body,q,"4",false);

 }
 /* Cohort boundary, ratio orientation and equality are independent of
    both the actor spelling and the action/target family. */
 for(size_t i=0;i<sizeof families/sizeof *families;i++){
  char body[512],q[256];
  const char *verb=families[i].past,*noun=families[i].noun,*base=families[i].base;
  snprintf(body,sizeof body,"Ari %s 4 %s. Beni %s 8 %s. Cora %s 16 %s. Davi %s 4 %s.",verb,noun,verb,noun,verb,noun,verb,noun);
  snprintf(q,sizeof q,"Which of Ari and Beni %s the most %s?",verb,noun);check(body,q,"Beni",false);
  snprintf(q,sizeof q,"Who among Ari and Beni %s the fewest %s?",verb,noun);check(body,q,"Ari",false);
  snprintf(q,sizeof q,"Did Ari %s the same number of %s as Davi?",base,noun);check(body,q,"一致",false);
  snprintf(q,sizeof q,"Did Ari %s the same number of %s as Beni?",base,noun);check(body,q,"反証",false);
  snprintf(q,sizeof q,"How many times as many %s did Cora %s as Ari?",noun,base);check(body,q,"4",false);
  snprintf(q,sizeof q,"How many times as many %s did Ari %s as Beni?",noun,base);check(body,q,"0.5",false);
  snprintf(q,sizeof q,"What was the percentage change from the number of %s that Ari %s to the number of %s that Beni %s?",noun,verb,noun,verb);check(body,q,"100%",false);
  snprintf(q,sizeof q,"What was the percentage change from the number of %s that Beni %s to the number of %s that Ari %s?",noun,verb,noun,verb);check(body,q,"-50%",false);
  snprintf(q,sizeof q,"What was the ratio of the number of %s that Cora %s to the number of %s that Ari %s?",noun,verb,noun,verb);check(body,q,"4",false);
  snprintf(q,sizeof q,"What was the difference between the number of %s that Ari %s and the number of %s that Cora %s?",noun,verb,noun,verb);check(body,q,"12",false);
 }
 check("Ari collected 4 stones. Beni collected 4 stones. Cora collected 9 stones.","Which of Ari and Beni collected the most stones?",NULL,true);
 check("Ari collected 4 stones. Beni collected no stones.","How many times as many stones did Ari collect as Beni?",NULL,false);
 check("Ari collected 4 stones. Beni collected 8 shells.","What was the ratio of the number of stones that Ari collected to the number of shells that Beni collected?",NULL,false);
 check("Ari collected 4 stones. Beni bought 8 stones.","What was the ratio of the number of stones that Ari collected to the number of stones that Beni bought?",NULL,false);
 check("Ari collected 4 stones. Beni collected no stones.","What was the ratio of the number of stones that Ari collected to the number of stones that Beni collected?",NULL,false);
 check("Ari collected 4 stones. Beni collected 8 shells.","What was the average number of stones that Ari and Beni collected?",NULL,false);
 check("Ari collected 4 stones. Beni collected 8 stones. Beni collected 9 stones.","What was the average number of stones that Ari and Beni collected?",NULL,true);
 check("Ari collected 4 stones. Beni collected 8 stones.","Did Ari collect more stones than Beni?","反証",false);
 printf("universal quantity operations: %zu cases\n",checks);return 0;
}
