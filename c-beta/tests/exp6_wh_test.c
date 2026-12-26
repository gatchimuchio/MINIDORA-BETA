/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
typedef bool (*Provider)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp6_wh_count(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp6_wh_difference(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{int p;const char*b,*q,*a;} Case;
static const Case c[]={
 {0,"The members of the team were Mira, Nora and Robin.","How many members were in the team?","3"},
 {0,"The countries of the region were Norvia and Elara.","How many countries were in the region?","2"},
 {0,"The ingredients of the soup are salt, water and rice.","How many ingredients are in the soup?","3"},
 {0,"Mira bought a red book and a blue book.","How many books did Mira buy?","2"},
 {0,"Mira bought a red book. Mira bought a blue book.","How many books did Mira buy?","2"},
 {0,"Mira bought a red book. Mira bought a blue book. Mira bought several books.","How many books did Mira buy?",NULL},
 {0,"Mira bought a red book. Mira bought a blue book. Nora bought a yellow book.","How many books did Mira buy?","2"},
 {0,"The members of the team were Mira and Nora. The members of the team were Nora and Robin.","How many members were in the team?",NULL},
 {0,"The members of the team included Mira and Nora.","How many members were in the team?",NULL},
 {0,"The members of the team were Mira and Nora. The members of the team were Mira and Nora.","How many members were in the team?",NULL},
 {0,"Mira bought apples and oranges.","How many fruits did Mira buy?",NULL},
 {0,"Mira bought a red book and a blue book.","How many books did Nora buy?",NULL},
 {0,"Mira bought a red book and a blue book. Mira bought another book.","How many books did Mira buy?",NULL},
 {1,"Mira bought seven books. Nora bought three books.","How many more books did Mira buy than Nora?","4"},
 {1,"Mira bought seven books. Nora bought three books.","How many more books did Mira buy than Nora did?","4"},
 {1,"Mira bought seven books. Nora bought three books.","How many fewer books did Nora buy than Mira?","4"},
 {1,"Mira bought twenty-five books. Nora bought seventeen books.","How many more books did Mira buy than Nora?","8"},
 {1,"Mira bought two hundred and thirty books. Nora bought one hundred books.","How many more books did Mira buy than Nora?","130"},
 {1,"Mira bought 1,500 books. Nora bought 950 books.","How many more books did Mira buy than Nora?","550"},
 {1,"Mira bought seven books while Nora bought three books.","How many more books did Mira buy than Nora?","4"},
 {1,"Mira bought seven books and Nora bought three books.","How many more books did Mira buy than Nora?","4"},
 {1,"Mira bought seven books, whereas Nora bought three books.","How many more books did Mira buy than Nora?","4"},
 {1,"Mira bought seven red books. Nora bought three red books.","How many more red books did Mira buy than Nora?","4"},
 {1,"Mira bought seven books. Nora bought seven books.","How many more books did Mira buy than Nora?","0"},
 {1,"Mira bought seven books. Nora bought three pens.","How many more books did Mira buy than Nora?",NULL},
 {1,"Mira bought seven books. Nora bought about three books.","How many more books did Mira buy than Nora?",NULL},
 {1,"Mira bought seven books. Nora bought three books. Nora bought five books.","How many more books did Mira buy than Nora?",NULL},
 {1,"Mira bought seven books. Nora bought three books.","How many fewer books did Mira buy than Nora?",NULL},
 {1,"Mira bought seven books. Nora borrowed three books.","How many more books did Mira buy than Nora?",NULL},
 {1,"Mira bought seven books. Nora did not buy three books.","How many more books did Mira buy than Nora?",NULL},
 {1,"Mira bought seven red books. Nora bought three blue books.","How many more red books did Mira buy than Nora?",NULL}
};
int main(void){static const Provider f[]={reading_exp6_wh_count,reading_exp6_wh_difference};Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));size_t pass=0;
for(size_t j=0;j<sizeof c/sizeof*c;j++){ReadIndex i={0};Evidence e={0};bool polar=false;bool ok=f[c[j].p](&k,c[j].b,&i,c[j].q,&e,&polar);bool good=ok&&!polar&&(c[j].a?e.n==1&&chat_equal(e.e[0].value,c[j].a):!e.n);if(!good)printf("FAIL %zu %s => [%s] expected [%s]\n",j+1,c[j].q,e.n?e.e[0].value:"",c[j].a?c[j].a:"");pass+=good;evidence_free(&e);}
printf("Count and difference %zu/%zu\n",pass,sizeof c/sizeof*c);kb_close(&k);return pass==sizeof c/sizeof*c?0:1;}
