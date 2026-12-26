#include "../src/chat_internal.h"
#include <assert.h>
bool reading_nominal_relations(const Knowledge*,const char*,const char*,Evidence*);
typedef struct{const char*b,*q,*a;}C;
int main(void){Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
C c[]={
{"Hana is a carpenter.","What is Hana's occupation?","carpenter"},
{"Mira's mother is Leona.","Who is Mira's mother?","Leona"},
{"Leona is the mother of Mira.","Who is Mira's mother?","Leona"},
{"Leona is the mother of Mira.","Whose mother is Leona?","Mira"},
{"Leona is the mother of Mira.","Who is Mira's parent?","Leona"},
{"Leona is the mother of Mira.","Who is Leona's child?","Mira"},
{"The author of the Scarlet Book is Hannah.","Who is the author of the Scarlet Book?","Hannah"},
{"Hannah is the author of the Scarlet Book. Vera is Hannah's mother.","Who is the mother of the author of the Scarlet Book?","Vera"},
{"Hannah is the author of the Scarlet Book. Vera is Hannah's mother. Vera is an engineer.","What is the occupation of the mother of the author of the Scarlet Book?","engineer"},
{"The capital of Norland is Riverton.","What is the capital of Norland?","Riverton"},
{"Riverton is the capital of Norland.","What is the capital of Norland?","Riverton"},
{"Lin, a marine scientist, studied whales.","What is Lin?","marine scientist"},
{"The director of the school, Aiko, attended a meeting.","Who is the director of the school?","Aiko"},
{"The boat was named Aurora.","What was the boat called?","Aurora"},
{"The boat was called home.","What was the boat called?",0},
{"The school was founded by Mira.","Who was the school founded by?","Mira"},
{"Mira founded the school.","Who founded the school?","Mira"},
{"Ava owns the red bicycle.","Who owns the red bicycle?","Ava"},
{"The watch belongs to Mira.","Who does the watch belong to?","Mira"},
{"Mira works as a carpenter.","What is Mira's occupation?","carpenter"},
{"Ava was born in Lisbon.","Where was Ava born?","Lisbon"},
{"Ava lives in Lisbon.","Where does Ava live?","Lisbon"},
{"Ava's temperature is 36 degrees.","What is Ava's temperature?","36 degrees"},
{"Ava's mass is 45 kilograms.","What is Ava's temperature?",0},
{"Rita's mother is Helen. Rita's mother is Aiko.","Who is Rita's mother?",0},
{"Rita's mother might be Helen.","Who is Rita's mother?",0},
{"Rita's mother is Helen. Rita's mother is not Helen.","Who is Rita's mother?",0},
{"Rita was formerly the director of the school.","Who is the director of the school?",0},
{"Rita was formerly the director of the school.","Who was the director of the school?","Rita"},
{"Nora is Hana's wife.","Who is Hana's husband?",0},
{"Nora is Hana's wife.","Who is Hana's spouse?","Nora"}
};
size_t pass=0;for(size_t i=0;i<sizeof c/sizeof*c;i++){Evidence e={0};bool ok=reading_nominal_relations(&k,c[i].b,c[i].q,&e);bool p=ok&&(c[i].a?e.n&&strstr(e.e[0].value,c[i].a):!e.n);if(p)pass++;printf("%s %zu %s => [%s]\n",p?"OK":"FAIL",i+1,c[i].q,e.n?e.e[0].value:"");if(e.n)printf("  %s\n",e.e[0].document);evidence_free(&e);}printf("%zu/%zu\n",pass,sizeof c/sizeof*c);kb_close(&k);return pass==sizeof c/sizeof*c?0:1;}
