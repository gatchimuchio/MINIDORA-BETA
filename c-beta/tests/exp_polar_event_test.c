/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
bool reading_exp_polar_event(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct {const char*b,*q,*a;} Case;
#define Y "一致"
#define N "反証"
int main(void){
    Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
    const Case cases[]={
      {"The instrument was polished by Marta.","Did Marta polish the instrument?",Y},
      {"Marta polished the instrument.","Was the instrument polished by Marta?",Y},
      {"Marta polished the instrument.","Was the instrument polished?",Y},
      {"The instrument was polished.","Did Marta polish the instrument?",NULL},
      {"The instrument was not polished by Marta.","Did Marta polish the instrument?",N},
      {"Marta didn't polish the instrument.","Was the instrument polished by Marta?",N},
      {"Marta didn't polish the instrument.","Was the instrument polished?",NULL},
      {"Marta polished the instrument.","Wasn't the instrument polished?",N},
      {"The instrument wasn't polished by Marta.","Didn't Marta polish the instrument?",Y},
      {"The instrument wasn’t polished by Marta.","Did Marta polish the instrument?",N},
      {"The instrument was polished by Marta.","Did Mira polish the instrument?",NULL},
      {"The instrument was polished by Marta.","Did Marta polish the garden?",NULL},
      {"The glass is cleaned by a worker.","Does the worker clean the glass?",Y},
      {"The glass was cleaned by a worker.","Does the worker clean the glass?",NULL},
      {"A worker cleans the glass.","Is the glass cleaned?",Y},
      {"The motor has been repaired by Leo.","Has Leo repaired the motor?",Y},
      {"Leo has repaired the motor.","Has the motor been repaired by Leo?",Y},
      {"Leo had repaired the motor.","Has the motor been repaired?",NULL},
      {"Leo is repairing the motor.","Is the motor being repaired by Leo?",Y},
      {"The motor is being repaired by Leo.","Is Leo repairing the motor?",Y},
      {"The motor was being repaired by Leo.","Did Leo repair the motor?",NULL},
      {"A parcel was sent to Mina by Arlo.","Did Arlo send a parcel to Mina?",Y},
      {"Arlo sent the parcel to Mina.","Was the parcel sent to Mina by Arlo?",Y},
      {"Arlo sent the parcel to Mina.","Was the parcel sent?",Y},
      {"Arlo sent the parcel to Mina.","Was the parcel sent to Jun?",NULL},
      {"Arlo did not send the parcel to Mina.","Was the parcel sent by Arlo?",NULL},
      {"Arlo did not send the parcel to Mina.","Was the parcel sent to Mina by Arlo?",N},
      {"Marta probably polished the instrument.","Was the instrument polished?",NULL},
      {"Marta polished the instrument or the shelf.","Was the instrument polished?",NULL},
      {"Marta said that Leo repaired the motor.","Was the motor repaired?",NULL},
      {"The motor was repaired by Leo. The motor wasn't repaired by Leo.","Did Leo repair the motor?",NULL},
      {"Marta carefully polished the instrument.","Was the instrument polished?",Y},
      {"The instrument was carefully polished by Marta.","Did Marta polish the instrument?",Y},
      {"Marta opened the gate.","Was the gate closed?",NULL},
      {"He polished the instrument.","Was the instrument polished by Marta?",NULL},
      {"The instrument was polished by Marta.","Did she polish the instrument?",NULL},
      {"The engine is repaired by Bob.","Did Bob repair the engine?",NULL},
      {"A scientist discovered the mineral.","Was the mineral discovered?",Y},
      {"The mineral will be discovered by the scientist.","Did the scientist discover the mineral?",NULL},
    };
    size_t pass=0;
    for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
        const Case*c=cases+j;Evidence e={0};bool p=false;
        bool ok=reading_exp_polar_event(&k,c->b,NULL,c->q,&e,&p);
        bool good=ok&&(c->a?e.n==1&&p&&chat_equal(e.e[0].value,c->a)&&strstr(c->b,e.e[0].document):!e.n&&!p);
        if(!good)fprintf(stderr,"%zu %s => %s expected %s\n",j,c->q,e.n?e.e[0].value:"unresolved",c->a?c->a:"unresolved");
        pass+=good;evidence_free(&e);
    }kb_close(&k);printf("exp-polar-event %zu/%zu\n",pass,sizeof cases/sizeof*cases);return pass==sizeof cases/sizeof*cases?0:1;
}
