#include "../src/chat_internal.h"
bool reading_polar_frame(const Knowledge*,const char*,const char*,Evidence*,bool*);
typedef struct {const char*s,*q,*a;} Case;
int main(void){
    Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
    const Case cases[]={
      {"Mira was taller than Omar.","Was Omar shorter than Mira?","一致"},
      {"Mira was taller than Omar.","Was Omar taller than Mira?","反証"},
      {"Mira was taller than Omar.","Was Mira shorter than Omar?","反証"},
      {"Mira is older than Omar.","Is Omar younger than Mira?","一致"},
      {"Mira was not taller than Omar.","Was Mira taller than Omar?","反証"},
      {"Mira was not taller than Omar.","Was Mira shorter than Omar?",NULL},
      {"Mira was above Omar.","Was Omar below Mira?","一致"},
      {"Mira was above Omar.","Was Omar above Mira?","反証"},
      {"Mira was older than Omar.","Is Omar younger than Mira?",NULL},
      {"Mira was older than Omar.","Was Leo younger than Mira?",NULL},
      {"Mira was older than Omar. Mira was younger than Omar.","Was Omar younger than Mira?",NULL},
      {"Mira had five children.","Did Mira have more than three children?","一致"},
      {"Mira had five children.","Did Mira have fewer than three children?","反証"},
      {"Mira had five children.","Did Mira have at least five children?","一致"},
      {"Mira had five children.","Did Mira have at most five children?","一致"},
      {"Mira had five children.","Did Mira have at most four children?","反証"},
      {"Mira has five children.","Does Mira have under five children?","反証"},
      {"Mira had five children.","Did Mira have over four children?","一致"},
      {"Mira had five children.","Did Omar have over four children?",NULL},
      {"Mira had five children.","Did Mira have over four dogs?",NULL},
      {"Mira had five children.","Does Mira have over four children?",NULL},
      {"Mira was 12 years old.","Was Mira more than 10 years old?","一致"},
      {"Mira was 12 years old.","Was Mira fewer than 10 years old?","反証"},
      {"Mira was not 12 years old.","Was Mira more than 10 years old?",NULL},
      {"Mira washed the cup. Mira dried the plate.","Did Mira wash the cup and dry the plate?","一致"},
      {"Mira washed the cup. Mira did not dry the plate.","Did Mira wash the cup and dry the plate?","反証"},
      {"Mira washed the cup.","Did Mira wash the cup and dry the plate?",NULL},
      {"Mira was tired. Omar was tired.","Were Mira and Omar tired?","一致"},
      {"Mira was tired. Omar was not tired.","Were Mira and Omar tired?","反証"},
      {"Mira was tired.","Were Mira and Omar tired?",NULL},
      {"After Mira washed the cup, Omar dried the plate.","Did Mira wash the cup?","一致"},
      {"After Mira washed the cup, Omar dried the plate.","Did Omar dry the plate?","一致"},
      {"Mira washed the cup because Omar broke the glass.","Did Omar break the glass?","一致"},
      {"Mira, who was a nurse, washed the cup.","Was Mira a nurse?","一致"},
      {"Mira, who was a nurse, washed the cup.","Did Mira wash the cup?","一致"},
      {"If Mira washed the cup, Omar dried the plate.","Did Omar dry the plate?",NULL},
      {"Mira said that after Omar washed the cup, Leo broke the glass.","Did Leo break the glass?",NULL},
      {"Mira would wash the cup and dry the plate.","Did Mira wash the cup and dry the plate?",NULL},
      {"Mira may be taller than Omar.","Was Mira taller than Omar?",NULL},
      {"Mira had five children. Mira had two children.","Did Mira have more than three children?",NULL}
    };
    size_t fail=0;
    for(size_t i=0;i<sizeof cases/sizeof cases[0];i++){
        Evidence e={0};bool p=false;bool ok=reading_polar_frame(&k,cases[i].s,cases[i].q,&e,&p);
        const char*v=e.n?e.e[0].value:NULL;
        bool pass=ok&&((!v&&!cases[i].a&&!p)||(v&&cases[i].a&&p&&!strcmp(v,cases[i].a)));
        if(pass&&v)for(size_t j=0;j<e.n;j++)if(!e.e[j].document||!strstr(cases[i].s,e.e[j].document))pass=false;
        if(!pass){printf("FAIL %zu %s // %s expected %s got %s\n",i,cases[i].s,cases[i].q,cases[i].a?cases[i].a:"NULL",v?v:"NULL");fail++;}
        evidence_free(&e);
    }
    kb_close(&k);printf("%zu checks %zu failures\n",sizeof cases/sizeof cases[0],fail);return fail?1:0;
}
