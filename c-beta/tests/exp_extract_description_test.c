/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp_extract_description(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*v;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    static const Case c[]={
        {"Mira is a mechanic.","What is Mira?","mechanic"},
        {"Mira was a mechanic.","What was Mira?","mechanic"},
        {"Mira is a mechanic.","What is Mira's job?","mechanic"},
        {"Mira is a mechanic.","What is the occupation of Mira?","mechanic"},
        {"Mira works as a mechanic.","What is Mira's job?","mechanic"},
        {"Mira, a skilled mechanic, repaired the pump.","What is Mira's job?","skilled mechanic"},
        {"Mira, the branch manager, repaired the pump.","Who is the branch manager?","Mira"},
        {"Mira is the branch manager.","Who is the branch manager?","Mira"},
        {"The coat is red.","What color is the coat?","red"},
        {"The coat was dark blue.","What color was the coat?","dark blue"},
        {"The coat is blue and white.","What color is the coat?","blue and white"},
        {"Mira wore a red coat.","What color is the coat?","red"},
        {"Mira wore a red coat and a blue coat.","What color is the coat?",NULL},
        {"The door is square.","What shape is the door?","square"},
        {"A circular window faced the street.","What shape is the window?","circular"},
        {"The package is small.","What size is the package?","small"},
        {"The carving is made of wood.","What material is the carving?","wood"},
        {"The carving is wooden.","What material is the carving?","wooden"},
        {"The driver is Japanese.","What nationality is the driver?","Japanese"},
        {"Mira felt anxious.","How did Mira feel?","anxious"},
        {"Mira was worried.","How was Mira described?","worried"},
        {"The house looks like a castle.","What does the house look like?","castle"},
        {"The house was tall and narrow.","What was the house like?","tall and narrow"},
        {"Mira is described as kind and generous.","How is Mira described?","kind and generous"},
        {"Boulder is known for its mountain trails.","What is Boulder known for?","its mountain trails"},
        {"The station was famous for its clock.","What was the station famous for?","its clock"},
        {"The expression means a sudden reversal.","What does the expression mean?","sudden reversal"},
        {"The term is defined as a rapid change.","What does the term mean?","rapid change"},
        {"Mira may be a mechanic.","What is Mira's job?",NULL},
        {"Mira is not a mechanic.","What is Mira's job?",NULL},
        {"Mira is a mechanic. Mira is a lawyer.","What is Mira's job?",NULL},
        {"Mira repaired the pump.","What is Mira?",NULL},
        {"Mira was repairing the pump.","What was Mira?",NULL},
        {"The coat was green.","What color is the coat?",NULL},
        {"The coat is red. The coat is blue.","What color is the coat?",NULL},
        {"The window is circular.","What color is the window?",NULL},
        {"Mira is a doctor. Jonas is a pilot.","What is Jonas's job?","pilot"},
        {"Mira is a doctor.","What is Jonas's job?",NULL},
        {"The station is in London.","What is the station?",NULL},
        {"Mira said that Jonas was a doctor.","What was Jonas's job?",NULL},
        {"Mira said \"Jonas is a pilot.\"","What is Jonas's job?",NULL},
        {"A small brass lamp stood on the shelf.","What material is the lamp?","brass"},
        {"A red bicycle cover was stored in a cabinet.","What color was the bicycle?",NULL},
        {"A red bicycle cover was stored in a cabinet.","What color was the cover?","red"},
        {"A black camera lens was replaced.","What color was the camera?",NULL},
        {"A wooden door frame was removed.","What material was the door?",NULL},
        {"A blue engine cover was replaced.","What color was the engine?",NULL},
        {"A red bicycle stood beside the gate.","What color was the bicycle?","red"},
    };
    size_t pass=0;for(size_t j=0;j<sizeof c/sizeof*c;j++){Evidence e={0};ReadIndex i={0};bool p=false;bool ok=reading_exp_extract_description(&k,c[j].b,&i,c[j].q,&e,&p);
        bool good=ok&&!p&&(c[j].v?e.n==1&&chat_equal(e.e[0].value,c[j].v)&&strstr(c[j].b,e.e[0].document):!e.n);
        if(!good)printf("FAIL %zu %s got [%s] expected [%s]\n",j+1,c[j].q,e.n?e.e[0].value:"",c[j].v?c[j].v:"");
        pass+=good;evidence_free(&e);
    }printf("expanded description %zu/%zu\n",pass,sizeof c/sizeof*c);kb_close(&k);return pass==sizeof c/sizeof*c?0:1;
}
