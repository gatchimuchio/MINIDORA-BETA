/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
bool reading_next_assertion(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct {const char*b,*q,*a;} Case;
#define Y "一致"
#define N "反証"
int main(void){
    Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
    static const Case cases[]={
      {"Marta polished the instrument.","Did Marta polish the instrument?",Y},
      {"Marta carefully polished the instrument yesterday.","Did Marta polish the instrument?",Y},
      {"Marta did not polish the instrument.","Did Marta polish the instrument?",N},
      {"Marta didn't polish the instrument.","Didn't Marta polish the instrument?",Y},
      {"Marta polished the instrument.","Didn't Marta polish the instrument?",N},
      {"The runner is resting.","Is the runner resting?",Y},
      {"The runner was resting.","Is the runner resting?",NULL},
      {"The runner isn't resting.","Is the runner resting?",N},
      {"The runner was resting near the cabin.","Was the runner resting?",Y},
      {"Riko can operate the crane.","Can Riko operate the crane?",Y},
      {"Riko cannot operate the crane.","Can Riko operate the crane?",N},
      {"Riko could operate the crane.","Can Riko operate the crane?",NULL},
      {"Kei will repair the lift.","Will Kei repair the lift?",Y},
      {"Kei would repair the lift.","Will Kei repair the lift?",NULL},
      {"Jules has finished the report.","Has Jules finished the report?",Y},
      {"Jules has not finished the report.","Has Jules finished the report?",N},
      {"Jules finished the report.","Has Jules finished the report?",NULL},
      {"Nora has a camera.","Does Nora have a camera?",Y},
      {"Nora had a camera.","Did Nora have a camera?",Y},
      {"Nora had no cameras.","Did Nora have any cameras?",N},
      {"The shop is closed.","Is the shop open?",N},
      {"The bird is alive.","Is the bird dead?",N},
      {"The bird was asleep.","Was the bird awake?",N},
      {"The runner carried a silver medal.","Did the runner carry a medal?",Y},
      {"Nora saw a doctor.","Did Nora see a nurse?",NULL},
      {"Nora saw a doctor but Mira bought a bag.","Did Mira buy a bag?",Y},
      {"Nora said that Mira bought a bag.","Did Mira buy a bag?",NULL},
      {"Nora wanted Mira to buy a bag.","Did Mira buy a bag?",NULL},
      {"If Mira bought a bag, Nora would leave.","Did Mira buy a bag?",NULL},
      {"Mira probably bought a bag.","Did Mira buy a bag?",NULL},
      {"Mira bought a bag or a case.","Did Mira buy a bag?",NULL},
      {"Mira bought a bag. Mira did not buy a bag.","Did Mira buy a bag?",NULL},
      {"Mira did not buy a red bag.","Did Mira buy a bag?",NULL},
      {"Mira did not buy a bag in June.","Did Mira buy a bag?",NULL},
      {"Mira bought a bag yesterday.","Does Mira buy a bag?",NULL},
      {"Mira bought a bag.","Did Jules buy a bag?",NULL},
      {"Mira bought a bag.","Did Mira sell a bag?",NULL},
      {"“Mira bought a bag.”","Did Mira buy a bag?",NULL},
      {"The worker likes coffee.","Does the worker like coffee?",Y},
      {"The worker does not like coffee.","Does the worker like coffee?",N},
      {"The worker likes coffee and tea.","Does the worker like coffee?",Y},
      {"The worker does not like coffee and tea.","Does the worker like coffee?",NULL},
      {"Mira purchased a violin.","Did Mira purchase a violin?",Y},
      {"Mira did not purchase a violin.","Did Mira purchase a violin?",N},
    };
    size_t pass=0;
    for(size_t j=0;j<sizeof cases/sizeof *cases;j++){
        Evidence e={0};ReadIndex i={0};bool p=false;
        bool ok=reading_next_assertion(&k,cases[j].b,&i,cases[j].q,&e,&p);
        bool good=ok&&(cases[j].a?(e.n==1&&p&&!strcmp(e.e[0].value,cases[j].a)&&strstr(cases[j].b,e.e[0].document)):(!e.n&&!p));
        if(!good)printf("FAIL %zu: %s / %s -> %s (expect %s)\n",j,cases[j].b,cases[j].q,e.n?e.e[0].value:"NULL",cases[j].a?cases[j].a:"NULL");
        else pass++;
        evidence_free(&e);
    }
    kb_close(&k);printf("next assertion %zu/%zu\n",pass,sizeof cases/sizeof *cases);return pass==sizeof cases/sizeof *cases?0:1;
}
