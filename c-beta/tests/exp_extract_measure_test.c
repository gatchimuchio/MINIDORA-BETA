/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp_extract_measure(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*v;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    static const Case c[]={
        {"The tower is 25 meters tall.","How tall is the tower?","25 meters"},
        {"The tower was 25 meters tall.","How tall was the tower?","25 meters"},
        {"The river is 30 meters wide.","How wide is the river?","30 meters"},
        {"The tunnel was 4 kilometers long.","How long was the tunnel?","4 kilometers"},
        {"The pool is two meters deep.","How deep is the pool?","two meters"},
        {"Mira is 32 years old.","How old is Mira?","32 years"},
        {"The child was seven years old.","How old was the child?","seven years"},
        {"The load weighs 25 kilograms.","How heavy is the load?","25 kilograms"},
        {"The package weighed nine pounds.","How heavy was the package?","nine pounds"},
        {"Mira traveled five miles.","How far did Mira travel?","five miles"},
        {"Mira traveled for two hours.","How long did Mira travel?","two hours"},
        {"Mira worked for three days.","How long did Mira work?","three days"},
        {"For three days, Mira worked.","How long did Mira work?","three days"},
        {"Mira drives at 60 miles per hour.","How fast does Mira drive?","60 miles per hour"},
        {"Mira paid 20 dollars.","How much did Mira pay?","20 dollars"},
        {"Mira visited Paris twice a week.","How often did Mira visit Paris?","twice a week"},
        {"Mira visited Paris three times.","How many times did Mira visit Paris?","three times"},
        {"Mira visited Paris once.","How many times did Mira visit Paris?","once"},
        {"Mira visits Paris every year.","How often does Mira visit Paris?","every year"},
        {"Every morning, Mira walks.","How often does Mira walk?","Every morning"},
        {"Mira walks daily.","How often does Mira walk?","daily"},
        {"Mira walks three times a week.","How often does Mira walk?","three times a week"},
        {"Mira bought 12 apples.","How many apples did Mira buy?","12"},
        {"Mira bought a dozen apples.","How many apples did Mira buy?","a dozen"},
        {"Mira bought about twenty apples.","How many apples did Mira buy?","about twenty"},
        {"Twelve paintings were displayed.","How many paintings were displayed?","Twelve"},
        {"Mira bought three red apples.","How many red apples did Mira buy?","three"},
        {"Mira bought 12 apples.","How many pears did Mira buy?",NULL},
        {"Mira bought 12 apples. Mira bought 15 apples.","How many apples did Mira buy?",NULL},
        {"The tower is 25 meters wide.","How tall is the tower?",NULL},
        {"The tower was 25 meters tall.","How tall is the tower?",NULL},
        {"The tower is wide.","How wide is the tower?",NULL},
        {"Mira worked two hours. Jonas worked five hours.","How long did Jonas work?","five hours"},
        {"Mira might work for two hours.","How long did Mira work?",NULL},
        {"Mira did not work for two hours.","How long did Mira work?",NULL},
        {"Mira worked on Tuesday.","How long did Mira work?",NULL},
        {"Mira paid 20 dollars.","How much did Jonas pay?",NULL},
        {"Mira traveled five miles.","How long did Mira travel?",NULL},
        {"Mira travels daily.","How often did Mira travel?",NULL},
        {"The load weighs 25 kilograms.","How tall is the load?",NULL},
    };
    size_t pass=0;for(size_t j=0;j<sizeof c/sizeof*c;j++){Evidence e={0};ReadIndex i={0};bool p=false;bool ok=reading_exp_extract_measure(&k,c[j].b,&i,c[j].q,&e,&p);
        bool good=ok&&!p&&(c[j].v?e.n==1&&chat_equal(e.e[0].value,c[j].v)&&strstr(c[j].b,e.e[0].document):!e.n);
        if(!good)printf("FAIL %zu %s got [%s] expected [%s]\n",j+1,c[j].q,e.n?e.e[0].value:"",c[j].v?c[j].v:"");
        pass+=good;evidence_free(&e);
    }printf("expanded measure %zu/%zu\n",pass,sizeof c/sizeof*c);kb_close(&k);return pass==sizeof c/sizeof*c?0:1;
}
