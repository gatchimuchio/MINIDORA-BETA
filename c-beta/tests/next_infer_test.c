/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
typedef bool (*Provider)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_infer_compare(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_infer_quantities(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_infer_time(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_infer_logic(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*a;} Test;
static size_t check(const Knowledge*k,Provider fn,const Test*v,size_t n,const char*name){
    size_t failures=0;
    for(size_t j=0;j<n;j++){
        Evidence e={0};bool polar=false,ok=fn(k,v[j].b,NULL,v[j].q,&e,&polar);
        const char*got=e.n?e.e[0].value:NULL;
        bool expected_polar=v[j].a&&(!strcmp(v[j].a,"一致")||!strcmp(v[j].a,"反証"));
        bool pass=ok&&((!got&&!v[j].a&&!polar)||(got&&v[j].a&&!strcmp(got,v[j].a)&&polar==expected_polar));
        if(pass&&got)for(size_t i=0;i<e.n;i++)if(!e.e[i].document||!strstr(v[j].b,e.e[i].document))pass=false;
        if(!pass){fprintf(stderr,"%s #%zu: %s // %s | expected %s got %s\n",name,j,v[j].b,v[j].q,v[j].a?v[j].a:"NULL",got?got:"NULL");failures++;}
        evidence_free(&e);
    }
    printf("%s: %zu checks, %zu failures\n",name,n,failures);return failures;
}
int main(void){
    Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
    const Test compare[]={
        {"Nora is older than Ben.","Is Nora older than Ben?","一致"},
        {"Nora is older than Ben.","Is Ben older than Nora?","反証"},
        {"Nora is older than Ben.","Is Ben younger than Nora?","一致"},
        {"Nora is older than Ben.","Is Nora younger than Ben?","反証"},
        {"Nora is older than Ben. Ben is older than Vic.","Is Nora older than Vic?","一致"},
        {"Nora is older than Ben. Ben is older than Vic.","Is Vic older than Nora?","反証"},
        {"Nora is older than Ben. Ben is older than Vic.","Who is oldest, Nora, Ben or Vic?","Nora"},
        {"Nora is older than Ben. Ben is older than Vic.","Who is youngest, Nora, Ben or Vic?","Vic"},
        {"Nora is older than Ben.","Who is older, Nora or Ben?","Nora"},
        {"Nora is younger than Ben.","Who is older, Nora or Ben?","Ben"},
        {"Nora is twenty years old. Ben is eighteen years old.","How much older is Nora than Ben?","2 years"},
        {"Nora is twenty-one years old. Ben is eighteen years old.","How much older is Nora than Ben?","3 years"},
        {"Nora is twenty one years old. Ben is eighteen years old.","How much older is Nora than Ben?","3 years"},
        {"Nora is 30 years old. Ben is 30 years old.","Is Nora older than Ben?","反証"},
        {"Nora is 31 years old. Ben is 30 years old.","Is Nora older than Ben?","一致"},
        {"The pole is 5 meters tall. The tree is 3 meters tall.","How much taller is the pole than the tree?","2 m"},
        {"The pole is 5 meters tall. The tree is 3 meters tall.","Which is taller, the tree or the pole?","The pole"},
        {"The bag weighs 8 kilograms. The box weighs 5 kilograms.","Which is heavier, the bag or the box?","The bag"},
        {"The bag weighs 8 kilograms. The box weighs 5 kilograms.","How much heavier is the bag than the box?","3 kg"},
        {"Nora is not older than Ben.","Is Nora older than Ben?","反証"},
        {"Nora is not older than Ben.","Is Ben older than Nora?",NULL},
        {"Nora is older than Ben. Ben is older than Nora.","Is Nora older than Ben?",NULL},
        {"Nora is older than Ben. Nora is not older than Ben.","Is Nora older than Ben?",NULL},
        {"Nora is older than Ben. Ben is taller than Vic.","Is Nora older than Vic?",NULL},
        {"Nora was older than Ben.","Is Nora older than Ben?",NULL},
        {"If Nora is older than Ben, she will drive.","Is Nora older than Ben?",NULL},
        {"Ben said Nora is older than Ben.","Is Nora older than Ben?",NULL},
        {"The house is more expensive than the cabin.","Which is cheaper, the house or the cabin?","the cabin"},
        {"The house is more expensive than the cabin.","Is the cabin less expensive than the house?","一致"},
        {"Nora is older than Ben. Vic is taller than Ben.","Who is oldest, Nora, Ben or Vic?",NULL},
        {"Nora is 30 years old. Nora is 28 years old. Ben is 25 years old.","Is Nora older than Ben?",NULL},
        {"Nora is 24 months old. Ben is 2 years old.","Is Nora older than Ben?",NULL},
        {"\"Nora is older than Ben. Ben is older than Vic.\"","Is Ben older than Vic?",NULL}
    };
    const Test quantities[]={
        {"Nora has twenty-one books.","How many books does Nora have?","21"},
        {"Nora has 0 books.","How many books does Nora have?","0"},
        {"Nora has no books.","How many books does Nora have?","0"},
        {"Nora bought thirty books.","How many books did Nora buy?","30"},
        {"Nora had four books and three maps.","How many maps did Nora have?","3"},
        {"Nora had four books and three maps.","How many books did Nora have?","4"},
        {"Nora had four books, three maps, and two cups.","How many cups did Nora have?","2"},
        {"Nora had 8 books. Ben had 3 books.","How many more books did Nora have than Ben?","5"},
        {"Nora had 8 books. Ben had 3 books.","How many fewer books did Ben have than Nora?","5"},
        {"Nora had 8 books. Ben had 3 books.","How many books did Nora and Ben have in total?","11"},
        {"Nora had 8 books. Ben had 3 books. Vic had 2 books.","How many books did Nora, Ben and Vic have in total?","13"},
        {"Nora has five books.","Does Nora have at least three books?","一致"},
        {"Nora has five books.","Does Nora have at most three books?","反証"},
        {"Nora has five books.","Does Nora have exactly five books?","一致"},
        {"Nora has no books.","Does Nora have any books?","反証"},
        {"Nora has seven books.","Does Nora have any books?","一致"},
        {"Nora has at least seven books.","Does Nora have at least three books?","一致"},
        {"Nora has at least seven books.","Does Nora have exactly nine books?",NULL},
        {"Nora has more than ten books.","Does Nora have at most ten books?","反証"},
        {"Nora has fewer than ten books.","Does Nora have at most nine books?","一致"},
        {"Nora has between five and eight books.","Does Nora have at least four books?","一致"},
        {"Nora has between five and eight books.","Does Nora have exactly six books?",NULL},
        {"Nora has no more than five books.","Does Nora have more than five books?","反証"},
        {"Nora has at least seven books. Nora has at most seven books.","How many books does Nora have?","7"},
        {"Nora has at least seven books. Nora has at most six books.","How many books does Nora have?",NULL},
        {"Nora has at least seven books.","How many books does Nora have?",NULL},
        {"Nora has 3 books. Nora has 5 books.","How many books does Nora have?",NULL},
        {"Nora had 3 books.","How many books does Nora have?",NULL},
        {"Nora bought 3 books.","How many maps did Nora buy?",NULL},
        {"Nora had 3 books. Ben had 5 books.","Who had more books, Nora or Ben?","Ben"},
        {"Nora has at least 8 books. Ben has at most 5 books.","Who has more books, Nora or Ben?","Nora"},
        {"Nora has at least 8 books. Ben has at least 5 books.","Who has more books, Nora or Ben?",NULL},
        {"There were nine chairs in the hall.","How many chairs were in the hall?","9"},
        {"There are 9 chairs in the hall.","Are there at least 8 chairs in the hall?","一致"},
        {"There are 9 chairs in the hall.","Are there 9 chairs in the library?",NULL},
        {"Nora might have three books.","How many books does Nora have?",NULL},
        {"Nora has three books or four maps.","How many books does Nora have?",NULL},
        {"Nora has about five books.","Does Nora have five books?",NULL},
        {"Nora has twelve books. Ben has four books.","How many books did Nora and Ben have in total?",NULL},
        {"Nora has twelve books. Ben has four books.","How many books does Nora and Nora have in total?",NULL}
    };
    const Test time[]={
        {"Nora worked from 1990 to 1995.","How many years did Nora work?","5"},
        {"Nora worked from 1990 to 1995.","How long did Nora work?","5 years"},
        {"Nora worked from March 2010 to June 2010.","How many months did Nora work?","3"},
        {"Nora worked from March 1, 2020 to March 5, 2020.","How many days did Nora work?","4"},
        {"Nora worked from February 28, 2020 to March 1, 2020.","How many days did Nora work?","2"},
        {"Nora worked from February 28, 2021 to March 1, 2021.","How many days did Nora work?","1"},
        {"Nora worked from 2020-02-28 to 2020-03-01.","How many days did Nora work?","2"},
        {"Nora worked from February 29, 2021 to March 1, 2021.","How many days did Nora work?",NULL},
        {"Nora was mayor from 1990 to 1998.","How many years was Nora mayor?","8"},
        {"Nora lived in town from 1990 to 1998.","How many years did Nora live in town?",NULL},
        {"Nora served from 1990 until 1993.","How long did Nora serve?","3 years"},
        {"Nora served from 1990 through 1993.","How long did Nora serve?",NULL},
        {"Nora served for 3 years.","How long did Nora serve?","3 years"},
        {"Nora served for 3 years.","How many years did Nora serve?","3"},
        {"Nora served for 3 months.","How many years did Nora serve?",NULL},
        {"Nora served from 1990 to 1993. Nora served for 9 years.","How many years did Nora serve?",NULL},
        {"Nora served from 1990 to 1993. Nora served for 3 years.","How many years did Nora serve?","3"},
        {"Nora served from 1990 to 1993. Nora served from 1997 to 1998.","How many years did Nora serve?",NULL},
        {"Nora was born on March 4, 1900. Nora died on March 3, 1980.","How old was Nora when Nora died?","79"},
        {"Nora was born on March 4, 1900. Nora died on March 4, 1980.","How old was Nora when Nora died?","80"},
        {"Nora was born in 1900. Nora died in 1980.","How old was Nora when Nora died?",NULL},
        {"Nora was born on May 2, 1900.","Was Nora born in 1900?","一致"},
        {"Nora was born on May 2, 1900.","Was Nora born before 1910?","一致"},
        {"Nora was born on May 2, 1900.","Was Nora born after 1910?","反証"},
        {"Nora was born in 1900.","Was Nora born on May 2, 1900?",NULL},
        {"Nora worked in 1990.","Did Nora work in 1990?","一致"},
        {"Nora worked in 1990.","Did Nora work after 1989?","一致"},
        {"If Nora worked from 1990 to 1995, she was paid.","How many years did Nora work?",NULL},
        {"Nora worked from 1990 to 1995.","How many days did Nora work?",NULL}
    };
    const Test logic[]={
        {"All robins are birds. All birds are animals. Pip is a robin.","Is Pip an animal?","一致"},
        {"All robins are birds. Pip is a robin.","Is Pip a bird?","一致"},
        {"All robins are birds. Pip is not a bird.","Is Pip a robin?","反証"},
        {"No insects are mammals. All beetles are insects. Pip is a beetle.","Is Pip a mammal?","反証"},
        {"No insects are mammals. All beetles are insects. Pip is a beetle.","Is Pip not a mammal?","一致"},
        {"All robins are birds. All birds are animals.","Are all robins animals?","一致"},
        {"Every robin is a bird. Every bird is an animal.","Are all robins animals?","一致"},
        {"No insects are mammals. All beetles are insects.","Are any beetles mammals?","反証"},
        {"No insects are mammals. All beetles are insects.","Are no beetles mammals?","一致"},
        {"No insects are mammals. All bats are mammals.","Are any bats insects?","反証"},
        {"All robins are birds. All birds are animals.","Are any robins animals?",NULL},
        {"All robins are birds. Pip is a robin.","Are any robins birds?","一致"},
        {"Some robins are birds. All birds are animals.","Are any robins animals?","一致"},
        {"Some insects are crickets. No crickets are mammals.","Are all insects mammals?","反証"},
        {"Pip is an insect. Pip is not a mammal.","Are all insects mammals?","反証"},
        {"Pip is an insect. Pip is a mammal.","Are no insects mammals?","反証"},
        {"Only birds are robins. Pip is a robin.","Is Pip a bird?","一致"},
        {"No insects are mammals. Pip is a mammal.","Is Pip an insect?","反証"},
        {"Pip is a mammal. Pip is not a mammal.","Is Pip a mammal?",NULL},
        {"Pip is a robin. All robins are birds. Pip is not a bird.","Is Pip a bird?",NULL},
        {"Pip was a robin. All robins are birds.","Is Pip a bird?",NULL},
        {"All robins are birds.","Is Pip a bird?",NULL},
        {"Some robins are birds.","Are all robins birds?",NULL},
        {"If all robins are birds, Pip is a robin.","Is Pip a bird?",NULL},
        {"Most robins are birds. Pip is a robin.","Is Pip a bird?",NULL},
        {"Nora said all robins are birds. Pip is a robin.","Is Pip a bird?",NULL},
        {"Pip is a robin. All robins are not mammals.","Is Pip a mammal?","反証"}
    };
    size_t failures=0;
    failures+=check(&k,reading_next_infer_compare,compare,sizeof compare/sizeof*compare,"comparison");
    failures+=check(&k,reading_next_infer_quantities,quantities,sizeof quantities/sizeof*quantities,"quantities");
    failures+=check(&k,reading_next_infer_time,time,sizeof time/sizeof*time,"calendar/time");
    failures+=check(&k,reading_next_infer_logic,logic,sizeof logic/sizeof*logic,"quantified entailment");
    kb_close(&k);printf("Total: %zu, failures: %zu\n",sizeof compare/sizeof*compare+sizeof quantities/sizeof*quantities+sizeof time/sizeof*time+sizeof logic/sizeof*logic,failures);
    return failures?1:0;
}
