/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
bool reading_exp_polar_reference(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*a;} Case;
#define Y "一致"
#define N "反証"
static bool run(const Knowledge*k,const Case*c,const ReadIndex*i){
    Evidence e={0};bool p=false;bool ok=reading_exp_polar_reference(k,c->b,i,c->q,&e,&p);
    bool pass=ok&&(c->a?p&&e.n==1&&chat_equal(e.e[0].value,c->a):!e.n&&!p);
    if(!pass)fprintf(stderr,"%s => %s expected %s\n",c->q,e.n?e.e[0].value:"unresolved",c->a?c->a:"unresolved");
    evidence_free(&e);return pass;
}
int main(void){
    Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
    const Case c[]={
      {"Nora bought a sandwich. She ate a sandwich.","Did Nora eat a sandwich?",Y},
      {"Nora bought a sandwich. She ate a sandwich.","Did she eat a sandwich?",Y},
      {"Arlo bought a sandwich. He ate a sandwich.","Did he eat a sandwich?",Y},
      {"Arlo bought a sandwich. He did not eat a sandwich.","Did Arlo eat a sandwich?",N},
      {"Nora bought a book. She read it.","Did Nora read the book?",Y},
      {"Nora bought a book. She read it.","Did she read the book?",Y},
      {"Nora bought a book. She didn't read it.","Did she read the book?",N},
      {"Nora bought a book. She didn’t read it.","Did Nora read the book?",N},
      {"Nora bought a book. She read it.","Did Mina read the book?",NULL},
      {"The worker repaired the motor. It stopped.","Did the motor stop?",Y},
      {"The worker repaired the motor. It stopped.","Did it stop?",Y},
      {"The worker repaired the motor. It did not stop.","Did the motor stop?",N},
      {"The motor touched the box. It stopped.","Did it stop?",NULL},
      {"The man met the woman. She smiled.","Did the woman smile?",Y},
      {"The man met the woman. She smiled.","Did the man smile?",NULL},
      {"Mara met Nora. She smiled.","Did Mara smile?",NULL},
      {"Mara met Nora. She smiled.","Did she smile?",NULL},
      {"Mara gave a cup to Nora. She smiled.","Did she smile?",NULL},
      {"The man greeted the woman. He waved.","Did the man wave?",Y},
      {"The workers carried a box. They rested.","Did the workers rest?",Y},
      {"The worker carried two boxes. They moved.","Did the worker move?",NULL},
      {"Mara bought a book.\n\nShe read it.","Did Mara read the book?",NULL},
      {"Mara bought a book. She may read it.","Did Mara read the book?",NULL},
      {"Mara bought a book. She read it. Mara never read the book.","Did Mara read the book?",NULL},
      {"Mara bought a book. She read it. Lina bought a box. She painted it.","Did she read the book?",NULL},
      {"Mara bought a book. Lina spoke to her. She read it.","Did Mara read the book?",NULL},
      {"She read a book.","Did she read a book?",NULL},
      {"Nora bought a sandwich. She ate a sandwich.","Did he eat a sandwich?",NULL},
      {"Nora and Mina bought books. They read them.","Did Nora read a book?",NULL},
      {"Mara claimed she repaired the motor. It stopped.","Did the motor stop?",NULL},
    };
    size_t pass=0,total=0;
    for(size_t j=0;j<sizeof c/sizeof*c;j++){pass+=run(&k,c+j,NULL);total++;}
    const Case prior_cases[]={
      {"Nora bought a book. Nora read the book.","Did she read the book?",Y},
      {"Nora bought a book. Nora did not read the book.","Did she read the book?",N},
      {"Nora bought a book. Mina read the book.","Did she read the book?",NULL},
    };
    for(size_t j=0;j<sizeof prior_cases/sizeof*prior_cases;j++){
      ReadIndex i={0};i.accepted.complete=true;i.recent_question="Who bought a book?";
      i.recent_answer="Nora";i.accepted.n=1;
      i.accepted.items[0]=(ResultItem){.kind=RESULT_SOURCE_ANSWER,.supplied=true,.subject="Who bought a book?",.value="Nora",.document="Nora bought a book."};
      pass+=run(&k,prior_cases+j,&i);total++;
    }
    {const Case x={"Nora bought a book. Nora read the book.","Did she read the book?",NULL};ReadIndex i={0};i.accepted.complete=true;i.recent_question="Who bought a book?";i.accepted.n=1;i.accepted.items[0]=(ResultItem){.kind=RESULT_SOURCE_ANSWER,.supplied=true,.subject="Who bought a book?",.value="Nora",.document="A different source."};pass+=run(&k,&x,&i);total++;}
    kb_close(&k);printf("exp-polar-reference %zu/%zu\n",pass,total);return pass==total?0:1;
}
