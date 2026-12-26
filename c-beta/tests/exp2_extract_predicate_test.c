/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp2_extract_predicate(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*v;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    static const Case c[]={
        {"A key was in the cupboard.","What was in the cupboard?","key"},
        {"The lantern was on the table.","What was on the table?","lantern"},
        {"A notebook was under the desk.","What was under the desk?","notebook"},
        {"Mira was at the meeting.","Who was at the meeting?","Mira"},
        {"Jonas was with Mira.","Who was with Mira?","Jonas"},
        {"Mira is the manager.","Who is the manager?","Mira"},
        {"The manager is Mira.","Who is the manager?","Mira"},
        {"A lamp was next to the door.","What was next to the door?","lamp"},
        {"There was a key in the cupboard.","What was in the cupboard?","key"},
        {"There were three candles on the table.","What was there on the table?","three candles"},
        {"There is a marble inside the jar.","What does the jar contain?","marble"},
        {"The jar contains a marble.","What is in the jar?","marble"},
        {"The jar contained a marble.","What was in the jar?","marble"},
        {"The jar contained a marble.","What did the jar contain?","marble"},
        {"A marble was in the jar.","What did the jar contain?","marble"},
        {"The silver lamp was on the table.","Which lamp was on the table?","silver lamp"},
        {"The wrench was missing.","Which tool was missing?","wrench"},
        {"The red coat was available.","Which coat was available?","red coat"},
        {"The red coat was available. The red scarf was available.","Which coat was available?","red coat"},
        {"Mira was in Paris; Jonas was in Rome.","Who was in Rome?","Jonas"},
        {"Mira was in Paris and Jonas was in Rome.","Who was in Rome?","Jonas"},
        {"Mira was at the meeting. Jonas was at the meeting.","Who was at the meeting?",NULL},
        {"There was no key in the cupboard.","What was in the cupboard?",NULL},
        {"There might be a key in the cupboard.","What was in the cupboard?",NULL},
        {"If a key was in the cupboard, Mira smiled.","What was in the cupboard?",NULL},
        {"Mira said that a key was in the cupboard.","What was in the cupboard?",NULL},
        {"A key is in the cupboard.","What was in the cupboard?",NULL},
        {"A key was in the box.","What was in the cupboard?",NULL},
        {"The red scarf was available.","Which coat was available?",NULL},
        {"Mira was repairing the motor.","Who was repairing the motor?","Mira"},
        {"A key was in the cupboard?","What was in the cupboard?",NULL},
        {"Mira said \"A key was in the cupboard.\"","What was in the cupboard?",NULL},
    };
    size_t pass=0;for(size_t j=0;j<sizeof c/sizeof*c;j++){Evidence e={0};ReadIndex i={0};bool p=false;bool ok=reading_exp2_extract_predicate(&k,c[j].b,&i,c[j].q,&e,&p);
        bool good=ok&&!p&&(c[j].v?e.n==1&&chat_equal(e.e[0].value,c[j].v)&&strstr(c[j].b,e.e[0].document):!e.n);
        if(!good)printf("FAIL %zu %s got [%s] expected [%s]\n",j+1,c[j].q,e.n?e.e[0].value:"",c[j].v?c[j].v:"");
        pass+=good;evidence_free(&e);
    }printf("expanded predicate %zu/%zu\n",pass,sizeof c/sizeof*c);kb_close(&k);return pass==sizeof c/sizeof*c?0:1;
}
