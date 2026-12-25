#include "../src/chat_internal.h"
#include <assert.h>
bool reading_composition_query(const Knowledge*,const char*,const char*,Evidence*);
typedef struct{const char*b,*q,*a;}C;
int main(void){Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
C c[]={
{"Rita owns a bicycle. Mara owns a bicycle. Rita plays the violin. Liam plays the violin.","Who owns a bicycle and plays the violin?","Rita"},
{"Milo cooks soup. He sells fruit. Aki cooks soup. Aki sells fruit.","Who cooks soup and sells fruit?","Aki"},
{"The fox is red. The fox is hungry. The wolf is hungry.","What is red and hungry?","fox"},
{"Rita bought a lamp and sold a table. Marcus bought a lamp.","Who bought a lamp and sold a table?","Rita"},
{"Aiko bought pears. Aiko bought apples. Omar bought pears. Omar bought plums.","What did Aiko and Omar both buy?","pears"},
{"The hawk is brown. The owl is brown.","What do the hawk and the owl have in common?","brown"},
{"The lamp is red. The vase is blue.","What is the difference between the lamp and the vase?","red"},
{"Sam owns a cat. Sam owns a dog. Nick owns a cat.","Who owns a cat and a dog?","Sam"},
{"Ravi plays guitar. Ravi runs. Bina plays guitar. Bina runs.","Who plays guitar and runs?",0},
{"Ravi plays guitar. Bina runs.","Who plays guitar and runs?",0},
{"Rita owns a bicycle. Rita might play the violin.","Who owns a bicycle and plays the violin?",0},
{"Milo cooks soup. Milo does not sell fruit.","Who cooks soup and sells fruit?",0},
{"Ava has a red coat. Iona has a blue coat.","Who has a red coat and a blue coat?",0},
{"Aiko bought pears. Omar bought plums.","What did Aiko and Omar both buy?",0},
{"The hawk is brown. The owl is white.","What do the hawk and the owl have in common?",0},
{"The lamp is red. The vase is red.","What is the difference between the lamp and the vase?",0},
{"Lena plays the flute. Lena paints houses. Lena collects coins. Sam paints houses.","Who plays the flute and paints houses and collects coins?","Lena"},
{"The narwhal is brown. The narwhal is hungry. The seagull is hungry.","Which mammal is brown and hungry?","narwhal"},
{"A narwhal is brown. A narwhal is hungry.","Which mammal is brown and hungry?",0},
{"Rita owns a bicycle and Sam plays the violin.","Who owns a bicycle and plays the violin?",0},
{"Mira owns a bicycle. Mira does not own a bicycle. Mira plays a violin.","Who owns a bicycle and plays a violin?",0},
{"The tree is green. The house is tall.","What is the difference between the tree and the house?",0},
{"Sam is a doctor. Rita has a doctor.","What do Sam and Rita have in common?",0},
{"Lena wrote a poem. Lena directed a film.","Who wrote and directed a film?",0},
{"Lena wrote a film. Lena directed a film.","Who wrote and directed a film?","Lena"},
{"Eva runs. Eva jumps. Carl jumps.","Who runs and jumps?","Eva"},
{"Lena bought pears and apples. Omar bought pears and plums.","What did Lena and Omar both buy?","pears"}
};
size_t pass=0;for(size_t i=0;i<sizeof c/sizeof*c;i++){Evidence e={0};bool ok=reading_composition_query(&k,c[i].b,c[i].q,&e);bool p=ok&&(c[i].a?e.n&&strstr(e.e[0].value,c[i].a):!e.n);if(p)pass++;printf("%s %zu %s => [%s]\n",p?"OK":"FAIL",i+1,c[i].q,e.n?e.e[0].value:"");if(e.n)printf("  %s\n",e.e[0].document);evidence_free(&e);}printf("%zu/%zu\n",pass,sizeof c/sizeof*c);kb_close(&k);return pass==sizeof c/sizeof*c?0:1;}
