#include "../src/chat_internal.h"
bool reading_polar_verbframe(const Knowledge*,const char*,const char*,Evidence*,bool*);
typedef struct {const char*s,*q,*a;} C;
int main(void){
 Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
 const C tests[]={
   {"Mira opened the door.","Was the door opened?","一致"},
   {"Mira opened the door.","Was the door not opened?","反証"},
   {"Mira did not open the door.","Was the door opened?",NULL},
   {"Mira closed the door.","Was the door closed?","一致"},
   {"Mira repaired the bike.","Was the bike repaired?","一致"},
   {"Mira washed the plates.","Were the plates washed?","一致"},
   {"Mira painted the wall.","Was the wall painted?","一致"},
   {"Mira bought a scarf.","Was a scarf bought?","一致"},
   {"Mira wrote the book.","Was the book written?","一致"},
   {"Mira wrote the book.","Was the book read?",NULL},
   {"Mira opens the door.","Was the door opened?",NULL},
   {"Mira wanted to open the door.","Was the door opened?",NULL},
   {"If Mira opened the door, Omar entered.","Was the door opened?",NULL},
   {"Mira gave a book to Omar.","Did Mira give Omar a book?","一致"},
   {"Mira gave Omar a book.","Did Mira give a book to Omar?","一致"},
   {"Mira sent a letter to Omar.","Did Mira send Omar a letter?","一致"},
   {"Mira sent Omar a letter.","Did Mira send a letter to Omar?","一致"},
   {"Mira sent a letter to Omar.","Did Omar receive a letter?",NULL},
   {"Mira did not send a letter to Omar.","Did Mira send a letter to Omar?",NULL},
   {"Mira washed the cups and plates.","Did Mira wash the cups?","一致"},
   {"Mira washed the cups and plates.","Did Mira wash plates?","一致"},
   {"Mira bought a hat and a coat.","Did Mira buy a coat?","一致"},
   {"Mira met Omar and Leo.","Did Mira meet Leo?",NULL},
   {"Mira and Omar were tired.","Was Mira tired?","一致"},
   {"Mira and Omar were tired.","Was Omar tired?","一致"},
   {"Mira and Omar laughed.","Did Mira laugh?","一致"},
   {"Mira and Omar laughed.","Did Omar laugh?","一致"},
   {"Mira and Omar can swim.","Can Mira swim?","一致"},
   {"Mira and Omar could swim.","Could Omar swim?","一致"},
   {"Mira and Omar built a house.","Did Mira build a house?",NULL},
   {"Mira and Omar were married.","Was Mira married?",NULL},
   {"Mira opened the door. The door was not opened.","Was the door opened?",NULL}
 };
 size_t fail=0;
 for(size_t i=0;i<sizeof tests/sizeof tests[0];i++){Evidence e={0};bool p=false;bool ok=reading_polar_verbframe(&k,tests[i].s,tests[i].q,&e,&p);
 const char*v=e.n?e.e[0].value:NULL;bool pass=ok&&((!v&&!tests[i].a&&!p)||(v&&tests[i].a&&p&&!strcmp(v,tests[i].a)));
 if(pass&&v)for(size_t j=0;j<e.n;j++)if(!e.e[j].document||!strstr(tests[i].s,e.e[j].document))pass=false;
 if(!pass){printf("FAIL %zu %s // %s expected %s got %s\n",i,tests[i].s,tests[i].q,tests[i].a?tests[i].a:"NULL",v?v:"NULL");fail++;}
 evidence_free(&e);}
 kb_close(&k);printf("%zu checks %zu failures\n",sizeof tests/sizeof tests[0],fail);return fail?1:0;
}
