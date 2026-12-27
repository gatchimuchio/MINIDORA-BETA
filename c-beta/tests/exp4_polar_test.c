/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#define DECLARE(n) bool reading_exp4_polar_##n(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*)
DECLARE(alignment);DECLARE(existence);DECLARE(projection);DECLARE(contrast);DECLARE(privation);
#define YES "一致"
#define NO "反証"
typedef bool(*Provider)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*body,*q,*want;} Case;
#define C(b,q,a) {b,q,a}
static const Case alignment[]={
C("Mira purchased the lamp.","Did Mira buy the lamp?",YES),
C("Mira bought the lamp.","Did Mira purchase the lamp?",YES),
C("Mira did not purchase the lamp.","Did Mira buy the lamp?",NO),
C("Mira purchased the lamp.","Didn't Mira buy the lamp?",NO),
C("Mira purchases the lamp.","Did Mira buy the lamp?",NULL),
C("Mira bought the lamp.","Does Mira purchase the lamp?",NULL),
C("Mira bought the lamp.","Did Niko purchase the lamp?",NULL),
C("Mira purchased the lamp.","Did Mira buy the clock?",NULL),
C("Mira repaired the radio at the workshop on Monday.","Did Mira fix the radio on Monday at the workshop?",YES),
C("Mira repaired the radio at the workshop on Monday.","Did Mira fix the radio?",YES),
C("Mira did not repair the radio at the workshop on Monday.","Did Mira fix the radio?",NULL),
C("Mira did not repair the radio at the workshop on Monday.","Did Mira fix the radio on Monday at the workshop?",NO),
C("Mira repaired the radio at the workshop on Monday.","Did Mira fix the radio on Tuesday?",NULL),
C("Mira will repair the radio.","Did Mira fix the radio?",NULL),
C("Mira thought she had repaired the radio.","Did Mira fix the radio?",NULL),
C("Mira possibly purchased the lamp.","Did Mira buy the lamp?",NULL),
C("Mira repaired the radio. Mira did not fix the radio.","Did Mira repair the radio?",NULL),
C("The gate is large.","Is the gate big?",YES),
C("The gate is not large.","Is the gate big?",NO),
C("Mira was frightened.","Was Mira scared?",YES),
C("Mira was ill.","Was Mira sick?",YES),
C("Mira lives in Oslo.","Does Mira reside in Oslo?",YES),
C("Mira resided in Oslo.","Did Mira live in Oslo?",YES),
C("Mira did not live in Oslo.","Did Mira reside in Oslo?",NO),
C("Mira entered the room.","Did Mira go into the room?",YES),
C("Mira is a nurse.","Is Mira a doctor?",NULL),
C("Mira constructed the bridge.","Did Mira build the bridge?",YES),
C("Mira chose the red chair.","Did Mira select the red chair?",YES),
C("Mira chose the red chair.","Did Mira select the blue chair?",NULL),
C("Mira completed the puzzle.","Did Mira finish the puzzle?",YES),
C("Mira assisted the child.","Did Mira help the child?",YES),
C("Mira replied to the letter.","Did Mira respond to the letter?",YES),
C("Mira has purchased the lamp.","Has Mira bought the lamp?",YES),
C("Mira was purchasing the lamp.","Was Mira buying the lamp?",YES),
C("Mira can purchase the lamp.","Can Mira buy the lamp?",YES),
C("Mira can purchase the lamp.","Could Mira buy the lamp?",NULL),
C("Mira purchased the lamp.","Did Mira quickly buy the lamp?",NULL),
C("Mira did not quickly purchase the lamp.","Did Mira buy the lamp?",NULL),
C("Mira quickly purchased the lamp.","Did Mira buy the lamp?",YES)
};
static const Case existence[]={
C("There were two coins in the box.","Did the box contain coins?",YES),
C("There was a coin in the box.","Did the box contain a coin?",YES),
C("There were no coins in the box.","Did the box contain any coins?",NO),
C("The box contained no coins.","Were there any coins in the box?",NO),
C("The box contained coins.","Were there any coins inside the box?",YES),
C("There was a coin in the box.","Were there any coins in the drawer?",NULL),
C("There was a coin in the box.","Was the coin in the box?",NULL),
C("The coin was inside the box.","Was there a coin in the box?",YES),
C("The coin was not in the box.","Was there a coin in the box?",NULL),
C("There were no coins in the box.","Were there any coins?",NULL),
C("There were two coins in the box.","Were there any coins?",YES),
C("There were two coins in the box.","Were there two coins in the box?",YES),
C("There were two coins in the box.","Were there three coins in the box?",NULL),
C("There were no coins in the box.","Were there no coins in the box?",YES),
C("A bird was near the pond.","Was there a bird near the pond?",YES),
C("A bird was near the pond.","Was there a bird in the pond?",NULL),
C("The chest contains coins.","Were there coins in the chest?",NULL),
C("There is a bird on the roof.","Is there a bird on the roof?",YES),
C("There are no birds on the roof.","Is there a bird on the roof?",NO),
C("There were birds in the barn. There were no birds in the barn.","Were there birds in the barn?",NULL),
C("There may be a coin in the box.","Is there a coin in the box?",NULL),
C("Mira owns a car.","Is there a car in the garage?",NULL),
C("The trunk contained a package.","Was there a package within the trunk?",YES),
C("A silver coin was in the chest.","Was there a coin in the chest?",YES),
C("There was not a coin in the chest.","Was there a coin in the chest?",NO),
C("There are zero coins in the trunk.","Are there any coins in the trunk?",NO),
C("There was the coin in the box.","Was the coin in the box?",YES)
};
static const Case projection[]={
C("Mira discovered that Niko repaired the radio.","Did Niko repair the radio?",YES),
C("Mira learned that Niko purchased the lamp.","Did Niko buy the lamp?",YES),
C("Mira realized that Niko did not repair the radio.","Did Niko repair the radio?",NO),
C("Mira believed that Niko repaired the radio.","Did Niko repair the radio?",NULL),
C("Mira did not discover that Niko repaired the radio.","Did Niko repair the radio?",NULL),
C("Mira might discover that Niko repaired the radio.","Did Niko repair the radio?",NULL),
C("Mira found out that Niko repaired the radio.","Did Niko repair the radio?",YES),
C("It was true that Mira repaired the radio.","Did Mira repair the radio?",YES),
C("It was a fact that Mira repaired the radio.","Did Mira repair the radio?",YES),
C("It turned out that Mira purchased the lamp.","Did Mira buy the lamp?",YES),
C("Mira, who repaired the radio, left the workshop.","Did Mira repair the radio?",YES),
C("Mira, who repaired the radio, left the workshop.","Did Mira leave the workshop?",YES),
C("The radio, which Mira repaired, fell.","Did Mira repair the radio?",YES),
C("The radio, which Mira repaired, fell.","Did Mira buy the radio?",NULL),
C("The radio which Mira repaired fell.","Did Mira repair the radio?",NULL),
C("Mira, who did not repair the radio, left.","Did Mira repair the radio?",NO),
C("After Mira repaired the radio, Niko opened the gate.","Did Mira repair the radio?",YES),
C("After Mira repaired the radio, Niko opened the gate.","Did Niko open the gate?",YES),
C("After Mira repairs the radio, Niko will open the gate.","Did Mira repair the radio?",NULL),
C("Before Mira repaired the radio, Niko opened the gate.","Did Mira repair the radio?",NULL),
C("It was true that Mira repaired the radio. Mira did not repair the radio.","Did Mira repair the radio?",NULL),
C("Mira discovered that the chest contained no coins.","Were there any coins in the chest?",NO),
C("Mira discovered that Niko was scared.","Was Niko frightened?",YES)
};
static const Case contrast[]={
C("Mira bought the lamp instead of the clock.","Did Mira buy the lamp?",YES),
C("Mira bought the lamp instead of the clock.","Did Mira buy the clock?",NO),
C("Mira bought the lamp rather than the clock.","Did Mira purchase the clock?",NO),
C("Mira bought the lamp, not the clock.","Did Mira buy the clock?",NO),
C("Mira bought the lamp, not the clock.","Did Mira buy the lamp?",YES),
C("Mira did not buy the clock but the lamp.","Did Mira buy the lamp?",YES),
C("Mira did not buy the clock but the lamp.","Did Mira buy the clock?",NO),
C("Mira bought not the clock but the lamp.","Did Mira buy the lamp?",YES),
C("Mira walked instead of driving.","Did Mira drive?",NO),
C("Mira walked instead of driving.","Did Mira walk?",YES),
C("Mira walked instead of driving to the station.","Did Mira drive to the station?",NO),
C("Mira walked instead of driving to the station.","Did Mira drive?",NULL),
C("Mira traveled to Oslo instead of Bergen.","Did Mira travel to Bergen?",NO),
C("Mira traveled to Oslo instead of Bergen.","Did Mira travel to Oslo?",YES),
C("Mira bought a book instead of a red lamp.","Did Mira buy a lamp?",NULL),
C("Mira bought the lamp or the clock.","Did Mira buy the clock?",NULL),
C("Mira wanted to buy the lamp instead of the clock.","Did Mira buy the clock?",NULL),
C("Mira bought the lamp instead of the clock. Mira bought the clock.","Did Mira buy the clock?",NULL),
C("Mira bought the lamp instead of the clock.","Did Niko buy the clock?",NULL),
C("Mira can buy the lamp instead of the clock.","Did Mira buy the clock?",NULL)
};
static const Case privation[]={
C("Mira lacked a key.","Did Mira have a key?",NO),
C("Mira possessed a key.","Did Mira have a key?",YES),
C("Mira had no key.","Did Mira lack a key?",YES),
C("Mira was without a key.","Did Mira have a key?",NO),
C("Mira had no key.","Was Mira without a key?",YES),
C("Mira had a key.","Was Mira without a key?",NO),
C("Mira lacked a key.","Does Mira have a key?",NULL),
C("Mira had a key.","Did Niko lack a key?",NULL),
C("Mira lacked a key.","Did Mira have a lamp?",NULL),
C("The jacket was sleeveless.","Did the jacket have sleeves?",NO),
C("The building was roofless.","Did the building have a roof?",NO),
C("The machine was equipped with a motor.","Did the machine have a motor?",YES),
C("The machine was not equipped with a motor.","Did the machine have a motor?",NULL),
C("The cake was devoid of sugar.","Did the cake have sugar?",NO),
C("The bottle was empty.","Was the bottle full?",NO),
C("The bottle was not full.","Was the bottle empty?",NULL),
C("The door was locked.","Was the door unlocked?",NO),
C("The door was unlocked.","Was the door locked?",NO),
C("The device was enabled.","Was the device disabled?",NO),
C("The worker was conscious.","Was the worker unconscious?",NO),
C("The rooms were occupied.","Were the rooms vacant?",NO),
C("Mira had a key. Mira lacked a key.","Did Mira have a key?",NULL),
C("Mira probably lacked a key.","Did Mira have a key?",NULL),
C("Mira was homeless.","Did Mira have a home?",NO),
C("The branch was leafless.","Did the branch have leaves?",NO),
C("The singer was not unemployed.","Was the singer employed?",NULL),
C("The door was unlocked.","Wasn't the door locked?",YES),
C("The machine had a motor.","Was the machine equipped with a motor?",NULL)
};
typedef struct{const char*name;Provider fn;const Case*c;size_t n;} Suite;
#define SUITE(f) {#f,reading_exp4_polar_##f,f,sizeof f/sizeof*f}
int main(void){
    Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
    const Suite suites[]={SUITE(alignment),SUITE(existence),SUITE(projection),SUITE(contrast),SUITE(privation)};
    size_t all=0,passed=0;
    for(size_t s=0;s<sizeof suites/sizeof*suites;s++){
        const Suite*u=suites+s;size_t pass=0;
        for(size_t j=0;j<u->n;j++){
            const Case*c=u->c+j;Evidence e={0};bool p=false;
            bool ok=u->fn(&k,c->body,NULL,c->q,&e,&p);
            bool good=ok&&(c->want?p&&e.n==1&&chat_equal(e.e[0].value,c->want):!e.n&&!p);
            if(!good)fprintf(stderr,"%s[%zu] %s / %s => %s; expected %s\n",u->name,j,c->body,c->q,e.n?e.e[0].value:"unresolved",c->want?c->want:"unresolved");
            pass+=good;evidence_free(&e);
        }
        printf("exp4-polar-%s %zu/%zu\n",u->name,pass,u->n);all+=u->n;passed+=pass;
    }
    kb_close(&k);printf("exp4-polar-total %zu/%zu\n",passed,all);return all==passed?0:1;
}
