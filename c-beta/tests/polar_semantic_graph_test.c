#include "../src/chat_internal.h"
bool reading_polar_semantic_graph(const Knowledge*,const char*,const char*,Evidence*,bool*);
typedef struct {const char*s,*q,*a;} Case;
int main(void){
 Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
 const Case tests[]={
   {"Mira owns the car.","Does the car belong to Mira?","一致"},
   {"Mira owns the car.","Is Mira the owner of the car?","一致"},
   {"Mira was the owner of the car.","Did Mira own the car?","一致"},
   {"The car belonged to Mira.","Did Mira own the car?","一致"},
   {"Mira does not own the car.","Does the car belong to Mira?","反証"},
   {"Mira does not own the car.","Does Mira own a car?",NULL},
   {"Mira owns a car. Omar owns a car.","Does the car belong to Mira?",NULL},
   {"Mira was not the owner of the car.","Did Mira own the car?","反証"},
   {"Mira owned the car.","Does Mira own the car?",NULL},
   {"Mira was Zenith's employee.","Did Zenith employ Mira?","一致"},
   {"Mira's employer was Zenith.","Did Zenith employ Mira?","一致"},
   {"Rover's owner is Omar.","Does Omar own Rover?","一致"},
   {"Mira belongs to the club.","Is Mira a member of the club?","一致"},
   {"Mira was a member of the club.","Did Mira join the club?",NULL},
   {"Mira joined the chess club.","Was Mira a member of the chess club?","一致"},
   {"Mira joined the chess club.","Is Mira a member of the chess club?",NULL},
   {"Mira is not a member of the club.","Does Mira belong to the club?","反証"},
   {"Mira was a member of the club.","Did the club own Mira?",NULL},
   {"Mira was employed by Zenith.","Was Zenith Mira's employer?","一致"},
   {"Mira was an employee of Zenith.","Did Zenith employ Mira?","一致"},
   {"Zenith employs Mira.","Is Mira an employee of Zenith?","一致"},
   {"Zenith does not employ Mira.","Is Mira an employee of Zenith?","反証"},
   {"Mira wrote the book.","Was Mira the author of the book?","一致"},
   {"Mira was the author of the book.","Did Mira write the book?","一致"},
   {"The book was written by Mira.","Was Mira the author of the book?","一致"},
   {"Mira invented the machine.","Was Mira the inventor of the machine?","一致"},
   {"Mira designed the bridge.","Was Mira the designer of the bridge?","一致"},
   {"Mira founded Zenith.","Was Mira the founder of Zenith?","一致"},
   {"Mira created the sculpture.","Was Mira the creator of the sculpture?","一致"},
   {"Mira composed the song.","Was Mira the composer of the song?","一致"},
   {"Mira directed the film.","Was Mira the director of the film?","一致"},
   {"Mira directed the child.","Was Mira the director of the child?",NULL},
   {"Mira composed a letter.","Was Mira the composer of a letter?",NULL},
   {"Mira built the bridge.","Was Mira the builder of the bridge?","一致"},
   {"Mira was childless.","Did Mira have children?","反証"},
   {"Mira had no children.","Was Mira childless?","一致"},
   {"Mira had children.","Was Mira childless?","反証"},
   {"Mira was homeless.","Did Mira have a home?","反証"},
   {"Mira has no job.","Is Mira unemployed?","一致"},
   {"Mira was penniless.","Did Mira have money?","反証"},
   {"Mira was not incapable of swimming.","Could Mira swim?",NULL},
   {"Mira was unable to swim.","Could Mira swim?","反証"},
   {"Mira was able to swim.","Could Mira swim?","一致"},
   {"Mira knows how to swim.","Can Mira swim?","一致"},
   {"Mira cannot swim.","Is Mira able to swim?","反証"},
   {"Mira can't swim.","Can Mira swim?","反証"},
   {"Mira was born in 1995.","Was Mira born in 1995?","一致"},
   {"Mira was born in 1995.","Is Mira's birth year 1995?","一致"},
   {"Mira's birth year is 1995.","Was Mira born in 1995?","一致"},
   {"Mira was born in Paris.","Is Mira's birthplace Paris?","一致"},
   {"Mira's birthplace is Paris.","Was Mira born in Paris?","一致"},
   {"Mira was born in March.","Is Mira's birthplace March?",NULL},
   {"Mira was a geologist. All geologists are scientists.","Was Mira a scientist?",NULL},
   {"Mira is a geologist. All geologists are scientists.","Is Mira a scientist?","一致"},
   {"Mira is a geologist. All geologists are scientists. All scientists are professionals.","Is Mira a professional?","一致"},
   {"Mira is a geologist. No geologists are lawyers.","Is Mira a lawyer?","反証"},
   {"Mira is a geologist. All geologists are scientists. Mira is not a scientist.","Is Mira a scientist?",NULL},
   {"Mira is a geologist. Some geologists are scientists.","Is Mira a scientist?",NULL},
   {"The engine is part of the car. The car is part of the collection.","Is the engine part of the collection?","一致"},
   {"The engine was part of the car. The car was part of the collection.","Was the engine part of the collection?",NULL},
   {"The box contains the bag. The bag contains the key.","Does the box contain the key?","一致"},
   {"The box contains the bag. The bag contains the key. The box does not contain the key.","Does the box contain the key?",NULL},
   {"If Mira owns a car, the car belongs to Mira.","Does Mira own the car?",NULL},
   {"Mira claimed that she owned the car.","Does the car belong to Mira?",NULL},
   {"Mira was the former owner of the car.","Did Mira own the car?",NULL},
   {"Mira and Omar own the car.","Does the car belong to Mira?",NULL}
 };
 size_t fail=0;for(size_t i=0;i<sizeof tests/sizeof tests[0];i++){
   Evidence e={0};bool p=false,ok=reading_polar_semantic_graph(&k,tests[i].s,tests[i].q,&e,&p);
   const char*v=e.n?e.e[0].value:NULL;bool pass=ok&&((!v&&!tests[i].a&&!p)||(v&&tests[i].a&&p&&!strcmp(v,tests[i].a)));
   if(pass&&v)for(size_t j=0;j<e.n;j++)if(!e.e[j].document||!strstr(tests[i].s,e.e[j].document))pass=false;
   if(!pass){printf("FAIL %zu %s // %s expected %s got %s\n",i,tests[i].s,tests[i].q,tests[i].a?tests[i].a:"NULL",v?v:"NULL");fail++;}
   evidence_free(&e);
 }
 kb_close(&k);printf("%zu checks %zu failures\n",sizeof tests/sizeof tests[0],fail);return fail?1:0;
}
