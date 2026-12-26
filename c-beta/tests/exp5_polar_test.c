/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#define D(n) bool reading_exp5_polar_##n(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*)
D(universal);D(location);D(kinship);D(inverse);D(continuity);
#define Y "一致"
#define N "反証"
typedef bool(*Provider)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*want;} Case;
#define C(b,q,a) {b,q,a}
static const Case universal[]={
 C("All nurses wear badges. Mira is a nurse.","Does Mira wear badges?",Y),
 C("Mira is a nurse. Every nurse wears a badge.","Does Mira wear a badge?",Y),
 C("Every nurse wears a badge. Mira is a nurse.","Does Mira not wear a badge?",N),
 C("No nurses wear rings. Mira is a nurse.","Does Mira wear rings?",N),
 C("No nurses wear rings. Mira is a nurse.","Doesn't Mira wear rings?",Y),
 C("All nurses are workers. All workers wear badges. Mira is a nurse.","Does Mira wear badges?",Y),
 C("All nurses are workers. No workers wear rings. Mira is a nurse.","Does Mira wear rings?",N),
 C("Mira is a nurse. Every nurse can read a map.","Can Mira read a map?",Y),
 C("Mira is a nurse. Every nurse can read a map.","Did Mira read a map?",NULL),
 C("Mira is a nurse. Every nurse must wear a badge.","Must Mira wear a badge?",Y),
 C("Mira is a nurse. Every nurse is careful.","Is Mira careful?",Y),
 C("Mira is a nurse. No nurses are careless.","Is Mira careless?",N),
 C("Mira is a nurse. Some nurses wear badges.","Does Mira wear badges?",NULL),
 C("Mira is a nurse. Most nurses wear badges.","Does Mira wear badges?",NULL),
 C("All nurses wear badges.","Does Mira wear badges?",NULL),
 C("Every nurse wears a badge. Mira is a doctor.","Does Mira wear a badge?",NULL),
 C("Mira is not a nurse. Every nurse wears a badge.","Does Mira wear a badge?",NULL),
 C("Mira was a nurse. Every nurse wears a badge.","Does Mira wear a badge?",NULL),
 C("All nurses wear badges. Mira is a nurse. Mira does not wear badges.","Does Mira wear badges?",NULL),
 C("All nurses wear badges. No nurses wear badges. Mira is a nurse.","Does Mira wear badges?",NULL),
 C("Every worker repairs lamps. Mira is a nurse. All nurses are workers.","Does Mira fix lamps?",Y),
 C("Every nurse has a badge. Mira is a nurse.","Does Mira have a badge?",Y),
 C("No nurse has a ring. Mira is a nurse.","Does Mira have a ring?",N),
 C("All nurses are workers. No nurses are workers. Every worker wears badges. Mira is a nurse.","Does Mira wear badges?",NULL),
 C("All nurses wear badges. Mira is a nurse. Niko is a nurse.","Does Niko wear badges?",Y),
 C("Every nurse is in the clinic. Mira is a nurse.","Is Mira in the clinic?",Y),
 C("Every nurse works in Oslo. Mira is a nurse.","Does Mira work in Oslo?",Y),
 C("All nurses work in Oslo. Mira is a nurse.","Does Mira work in Bergen?",NULL),
 C("Every nurse hopes to win. Mira is a nurse.","Did Mira win?",NULL),
 C("If every nurse wears a badge, Mira will smile. Mira is a nurse.","Does Mira wear a badge?",NULL)
};
static const Case location[]={
 C("The coin is in the box. The box is inside the chest.","Is the coin in the chest?",Y),
 C("The coin is inside the box. The box is within the chest. The chest is in the room.","Is the coin in the room?",Y),
 C("The chest contains the box. The box contains the coin.","Does the chest contain the coin?",Y),
 C("The chest contains the box. The box contains the coin.","Is the coin in the chest?",Y),
 C("Oslo is a city in Norway. Mira lives in Oslo.","Does Mira live in Norway?",Y),
 C("Oslo is a city in Norway. Mira lives in Oslo.","Is Mira in Norway?",NULL),
 C("Oslo is a city in Norway. Mira works in Oslo.","Does Mira work in Norway?",Y),
 C("Oslo is a city in Norway. Mira works in Oslo.","Does Mira live in Norway?",NULL),
 C("Oslo is the capital of Norway. Mira resides in Oslo.","Does Mira live in Norway?",Y),
 C("Linn is a village in Alder. Alder is a region in Brina. Mira resides in Linn.","Does Mira reside in Brina?",Y),
 C("Mira does not live in Norway. Oslo is a city in Norway.","Does Mira live in Oslo?",N),
 C("Mira does not live in Oslo. Oslo is a city in Norway.","Does Mira live in Norway?",NULL),
 C("The coin is in the box. The box is in the chest. The coin is not in the chest.","Is the coin in the chest?",NULL),
 C("The coin was in the box. The box was in the chest.","Was the coin in the chest?",NULL),
 C("The coin is in the box. The box was in the chest.","Is the coin in the chest?",NULL),
 C("The rotor is a component of the motor. The motor is part of the pump.","Is the rotor part of the pump?",Y),
 C("The rotor is a component of the motor. The motor is in the workshop.","Is the rotor in the workshop?",NULL),
 C("The rotor is not part of the pump. The motor is part of the pump.","Is the rotor part of the motor?",N),
 C("The motor is not part of the pump. The rotor is part of the motor.","Is the rotor part of the pump?",NULL),
 C("The coin is in the box. The box is near the chest.","Is the coin in the chest?",NULL),
 C("The coin is in the box. The box is in the chest.","Is the chest in the coin?",NULL),
 C("Mira works in Oslo. Oslo is the capital of Norway.","Doesn't Mira work in Norway?",N),
 C("Mira does not work in Norway. Oslo is the capital of Norway.","Doesn't Mira work in Oslo?",Y),
 C("Mira is based in Oslo. Oslo is in Norway.","Is Mira based in Norway?",Y),
 C("Mira is based in Oslo. Oslo is in Norway.","Does Mira live in Norway?",NULL),
 C("The coin might be in the box. The box is in the chest.","Is the coin in the chest?",NULL),
 C("Mira thinks Oslo is in Norway. Mira lives in Oslo.","Does Mira live in Norway?",NULL),
 C("The box is in the chest. The chest is in the box. The coin is in the box.","Is the coin in the chest?",NULL)
};
static const Case kinship[]={
 C("Mira is the mother of Niko. Niko is the father of Lina.","Is Mira the grandmother of Lina?",Y),
 C("Mira is Niko's mother. Niko is Lina's father.","Is Mira Lina's grandmother?",Y),
 C("Niko's mother is Mira. Lina's father is Niko.","Is Mira Lina's grandmother?",Y),
 C("Mira is Niko's mother. Niko is Lina's father.","Is Lina Mira's grandchild?",Y),
 C("Mira is Niko's mother. Niko is Lina's father.","Is Mira Lina's grandfather?",N),
 C("Mira is Niko's mother. Niko is Lina's father.","Is Lina Mira's granddaughter?",NULL),
 C("Mira is Niko's mother. Niko is Lina's father. Lina is Mira's granddaughter.","Is Lina Mira's granddaughter?",Y),
 C("Mira is Niko's mother. Niko is Lina's father. Lina is the parent of Taro.","Is Mira Taro's great-grandmother?",Y),
 C("Mira is Niko's mother. Niko is Lina's father. Lina is the parent of Taro.","Is Taro a descendant of Mira?",Y),
 C("Mira is Niko's mother. Niko is Lina's father.","Is Mira an ancestor of Lina?",Y),
 C("Niko is Mira's son. Lina is Mira's daughter.","Are Niko and Lina siblings?",Y),
 C("Niko is Mira's son. Lina is Mira's daughter.","Is Niko Lina's brother?",Y),
 C("Niko is Mira's son. Lina is Mira's daughter.","Is Lina Niko's brother?",N),
 C("Niko is Mira's brother. Mira is the mother of Lina.","Is Niko Lina's uncle?",Y),
 C("Niko is Mira's sister. Mira is the mother of Lina.","Is Niko Lina's aunt?",Y),
 C("Niko is Mira's brother. Mira is the mother of Lina. Lina is Mira's daughter.","Is Lina Niko's niece?",Y),
 C("Mira and Niko are siblings. Mira is Lina's parent. Niko is Taro's parent.","Are Lina and Taro cousins?",Y),
 C("Mira is Niko's husband.","Is Niko Mira's spouse?",Y),
 C("Mira is Niko's husband. Niko is Lina's parent.","Is Mira Lina's parent?",NULL),
 C("Mira is not Niko's parent.","Is Mira Niko's mother?",N),
 C("Mira is not Niko's mother.","Is Mira Niko's parent?",NULL),
 C("Mira is Niko's mother. Niko is Lina's father.","Is Mira not Lina's grandmother?",N),
 C("Mira is Niko's mother. Niko is Lina's father. Mira is not Lina's grandparent.","Is Mira Lina's grandmother?",NULL),
 C("Mira was Niko's mother. Niko is Lina's father.","Is Mira Lina's grandmother?",NULL),
 C("Mira and Niko are brothers.","Are Mira and Niko siblings?",Y),
 C("Mira and Niko are brothers.","Is Niko Mira's brother?",Y),
 C("Mira and Niko are cousins.","Are Niko and Mira cousins?",Y),
 C("Mira is Niko's mother. Taro is Lina's father.","Is Mira Lina's grandmother?",NULL),
 C("Mira and Niko are siblings.","Are Mira and Niko not siblings?",N),
 C("Mira is Niko's mother. Mira is not Niko's parent. Niko is Lina's parent.","Is Mira Lina's grandparent?",NULL),
 C("Mira is Niko's mother. Niko is Mira's father. Niko is Lina's parent.","Is Mira Lina's grandparent?",NULL)
};
static const Case inverse[]={
 C("Mira sold the lamp to Niko.","Did Niko buy the lamp from Mira?",Y),
 C("Mira purchased the lamp from Niko.","Did Niko sell the lamp to Mira?",Y),
 C("Mira sold the lamp to Niko.","Did Niko buy the lamp?",Y),
 C("Mira sold Niko the lamp.","Did Niko buy the lamp from Mira?",Y),
 C("Mira sold the lamp to Niko.","Did Lina buy the lamp from Mira?",NULL),
 C("Mira sold the lamp to Niko.","Did Niko buy the chair from Mira?",NULL),
 C("Mira did not sell the lamp to Niko.","Did Niko buy the lamp from Mira?",N),
 C("Mira did not sell the lamp to Niko.","Did Niko buy the lamp?",NULL),
 C("Mira is selling the lamp to Niko.","Is Niko buying the lamp from Mira?",Y),
 C("Mira has sold the lamp to Niko.","Has Niko bought the lamp from Mira?",Y),
 C("Mira will sell the lamp to Niko.","Did Niko buy the lamp from Mira?",NULL),
 C("Mira lent the book to Niko.","Did Niko borrow the book from Mira?",Y),
 C("Mira borrowed the book from Niko.","Did Niko lend the book to Mira?",Y),
 C("Mira lent Niko the book.","Did Niko borrow the book?",Y),
 C("Mira gave the letter to Niko.","Did Niko receive the letter from Mira?",Y),
 C("Mira handed Niko the letter.","Did Niko receive the letter from Mira?",Y),
 C("Mira received the letter from Niko.","Did Niko hand the letter to Mira?",NULL),
 C("Mira did not give the letter to Niko.","Did Niko receive the letter from Mira?",NULL),
 C("Mira defeated Niko.","Did Niko lose to Mira?",Y),
 C("Mira lost to Niko.","Did Niko beat Mira?",Y),
 C("Mira defeated Niko.","Did Niko defeat Mira?",NULL),
 C("Mira met Niko.","Did Niko meet Mira?",Y),
 C("Mira spoke with Niko.","Did Niko talk with Mira?",Y),
 C("Mira spoke to Niko.","Did Niko talk with Mira?",NULL),
 C("Mira played against Niko.","Did Niko compete against Mira?",Y),
 C("Mira competed against Niko.","Did Niko play against Mira?",NULL),
 C("Mira married Niko.","Did Niko marry Mira?",Y),
 C("Mira exchanged letters with Niko.","Did Niko exchange letters with Mira?",Y),
 C("Mira employs Niko.","Does Niko work for Mira?",Y),
 C("Niko works for Mira.","Does Mira employ Niko?",NULL),
 C("Mira denied that Niko sold the lamp.","Did Mira buy the lamp from Niko?",NULL),
 C("Mira sold the lamp to Niko. Niko did not buy the lamp from Mira.","Did Niko buy the lamp from Mira?",NULL)
};
static const Case continuity[]={
 C("Mira used to work in Oslo.","Did Mira previously work in Oslo?",Y),
 C("Mira used to work in Oslo.","Did Mira use to work in Oslo?",Y),
 C("Mira used to work in Oslo.","Does Mira work in Oslo?",NULL),
 C("Mira used to work in Oslo.","Did Mira work in Oslo?",Y),
 C("Mira still works in Oslo.","Does Mira still work in Oslo?",Y),
 C("Mira still works in Oslo.","Did Mira formerly work in Oslo?",Y),
 C("Mira still works in Oslo.","Does Mira work in Oslo?",Y),
 C("Mira no longer works in Oslo.","Does Mira still work in Oslo?",N),
 C("Mira no longer works in Oslo.","Does Mira work in Oslo?",N),
 C("Mira no longer works in Oslo.","Does Mira work in Oslo anymore?",N),
 C("Mira no longer works in Oslo.","Did Mira previously work in Oslo?",Y),
 C("Mira no longer works in Oslo.","Did Mira stop working in Oslo?",Y),
 C("Mira no longer works in Oslo.","Does Mira no longer work in Oslo?",Y),
 C("Mira continues to work in Oslo.","Does Mira still work in Oslo?",Y),
 C("Mira ceased working in Oslo.","Did Mira stop working in Oslo?",Y),
 C("Mira stopped working in Oslo.","Did Mira formerly work in Oslo?",Y),
 C("Mira stopped working in Oslo.","Does Mira work in Oslo?",NULL),
 C("Mira resumed working in Oslo.","Did Mira resume working in Oslo?",Y),
 C("Mira began working in Oslo again.","Did Mira resume working in Oslo?",Y),
 C("Mira began working in Oslo.","Did Mira start working in Oslo?",Y),
 C("Mira began working in Oslo.","Did Mira formerly work in Oslo?",NULL),
 C("Mira kept working in Oslo.","Did Mira continue working in Oslo?",Y),
 C("The door is no longer open.","Is the door still open?",N),
 C("The door is no longer open.","Was the door previously open?",Y),
 C("The door is still open.","Was the door formerly open?",Y),
 C("The door remains open.","Is the door still open?",Y),
 C("Mira became a nurse.","Was Mira a nurse?",Y),
 C("Mira became a nurse.","Was Mira formerly a nurse?",NULL),
 C("Mira no longer works in Oslo. Mira still works in Oslo.","Does Mira work in Oslo?",NULL),
 C("Mira hoped to stop working in Oslo.","Did Mira stop working in Oslo?",NULL),
 C("Mira used to work in Oslo.","Did Niko formerly work in Oslo?",NULL),
 C("Mira worked in Oslo previously.","Did Mira formerly work in Oslo?",Y),
 C("Mira still works in Oslo.","Does Mira still work in Bergen?",NULL),
 C("Mira has stopped working in Oslo.","Did Mira stop working in Oslo?",Y),
 C("Mira began writing the novel.","Did Mira write the novel?",NULL),
 C("Mira began repairing the radio.","Did Mira start repairing the radio?",Y),
 C("Mira began repairing the radio.","Did Mira repair the radio?",NULL),
 C("Mira stopped repairing the radio.","Did Mira formerly repair the radio?",NULL),
 C("Mira no longer works in Oslo.","Does Mira still not work in Oslo?",NULL)
};
typedef struct{const char*name;Provider f;const Case*c;size_t n;} Suite;
#define S(n) {#n,reading_exp5_polar_##n,n,sizeof n/sizeof*n}
int main(void){
 Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
 Suite ss[]={S(universal),S(location),S(kinship),S(inverse),S(continuity)};size_t all=0,passed=0;
 for(size_t g=0;g<sizeof ss/sizeof*ss;g++){size_t pass=0;for(size_t j=0;j<ss[g].n;j++){
    const Case*c=ss[g].c+j;Evidence e={0};bool p=false;
    bool ok=ss[g].f(&k,c->b,NULL,c->q,&e,&p);
    bool good=ok&&(c->want?p&&e.n==1&&chat_equal(e.e[0].value,c->want):!e.n&&!p);
    if(!good)fprintf(stderr,"%s[%zu] %s / %s => %s; expected %s\n",ss[g].name,j,c->b,c->q,e.n?e.e[0].value:"unresolved",c->want?c->want:"unresolved");
    pass+=good;evidence_free(&e);
 }printf("exp5-polar-%s %zu/%zu\n",ss[g].name,pass,ss[g].n);all+=ss[g].n;passed+=pass;}
 kb_close(&k);printf("exp5-polar-total %zu/%zu\n",passed,all);return all==passed?0:1;
}
