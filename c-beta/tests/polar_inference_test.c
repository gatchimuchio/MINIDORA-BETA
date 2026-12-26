#include "../src/chat_internal.h"
bool reading_polar_inference(const Knowledge*,const char*,const char*,Evidence*,bool*);
typedef struct {const char*s,*q,*a;} Case;
int main(void){
 Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
 const Case tests[]={
 {"Mira lived in Paris.","Was Mira in Paris?","一致"},
 {"Mira lives in Paris.","Is Mira in Paris?","一致"},
 {"Mira did not live in Paris.","Was Mira in Paris?",NULL},
 {"Mira stayed at the hotel.","Was Mira at the hotel?","一致"},
 {"Mira slept under the tree.","Was Mira under the tree?","一致"},
 {"Mira worked in the school.","Was Mira in the school?","一致"},
 {"Mira worked as a nurse.","Was Mira a nurse?","一致"},
 {"Mira served as mayor.","Was Mira mayor?","一致"},
 {"Mira became a teacher.","Was Mira a teacher?","一致"},
 {"Mira remained calm.","Was Mira calm?","一致"},
 {"Mira lacked money.","Did Mira have money?","反証"},
 {"Mira was without a coat.","Did Mira have a coat?","反証"},
 {"Mira managed to climb the ladder.","Did Mira climb the ladder?","一致"},
 {"Mira failed to open the window.","Did Mira open the window?","反証"},
 {"Mira succeeded in opening the window.","Did Mira open the window?","一致"},
 {"Mira is capable of swimming.","Can Mira swim?","一致"},
 {"Mira was incapable of swimming.","Could Mira swim?","反証"},
 {"Mira was not capable of swimming.","Could Mira swim?","反証"},
 {"Mira was near Omar.","Was Omar near Mira?","一致"},
 {"Mira was Omar's mother.","Did Omar have a mother?","一致"},
 {"Mira was Omar's mother.","Was Omar Mira's child?","一致"},
 {"The red car crashed.","Was the car red?","一致"},
 {"The red car crashed. The blue car stopped.","Was the car red?",NULL},
 {"The fake doctor arrived.","Was the person a doctor?",NULL},
 {"Mira hoped to remain calm.","Was Mira calm?",NULL},
 {"If Mira lived in Paris, she would visit the tower.","Was Mira in Paris?",NULL},
 {"Mira managed to climb the ladder. Mira did not climb the ladder.","Did Mira climb the ladder?",NULL},
 {"Mira purchased a scarf.","Did Mira buy a scarf?",NULL},
 {"Mira was not near Omar.","Was Omar near Mira?",NULL},
 {"Mira lived in Paris.","Is Mira in Paris?",NULL},
 {"Mira worked as a nurse.","Was Mira a doctor?",NULL},
 {"Mira was a surgeon.","Was Mira a doctor?","一致"},
 {"The pet was a spaniel.","Was the pet a dog?","一致"},
 {"The pet was a poodle.","Was the pet an animal?","一致"},
 {"Mira was not a surgeon.","Was Mira a doctor?",NULL},
 {"Mira was not incapable of swimming.","Could Mira swim?",NULL},
 {"Mira was a surgeon. Mira was not a doctor.","Was Mira a doctor?",NULL}
 };
 size_t fail=0;
 for(size_t i=0;i<sizeof tests/sizeof tests[0];i++){
    Evidence e={0};bool p=false;bool ok=reading_polar_inference(&k,tests[i].s,tests[i].q,&e,&p);const char*g=e.n?e.e[0].value:NULL;
    bool pass=ok&&((!g&&!tests[i].a&&!p)||(g&&tests[i].a&&p&&!strcmp(g,tests[i].a)));
    if(pass&&g)for(size_t j=0;j<e.n;j++)if(!e.e[j].document||!strstr(tests[i].s,e.e[j].document))pass=false;
    if(!pass){printf("FAIL %zu %s // %s expected %s got %s\n",i,tests[i].s,tests[i].q,tests[i].a?tests[i].a:"NULL",g?g:"NULL");fail++;}
    evidence_free(&e);
 }
 kb_close(&k);printf("%zu checks %zu failures\n",sizeof tests/sizeof tests[0],fail);return fail?1:0;
}
