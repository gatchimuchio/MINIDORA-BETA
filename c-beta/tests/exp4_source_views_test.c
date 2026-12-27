/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
#define DECL(x) bool reading_exp4_source_##x(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*)
DECL(coordination);DECL(subordinate);DECL(apposition);DECL(participle);
typedef bool (*Provider)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{unsigned op;const char*b,*q,*v;} Fixture;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const Provider f[]={reading_exp4_source_coordination,reading_exp4_source_subordinate,reading_exp4_source_apposition,reading_exp4_source_participle};
    const Fixture cases[]={
        {0,"Mara worked at the clinic, and Iona lived in Paris.","Where did Mara work?","the clinic"},
        {0,"Mara worked at the clinic, and Iona lived in Paris.","Where did Iona live?","Paris"},
        {0,"Mara bought a lantern and repaired the pump.","What did Mara repair?","the pump"},
        {0,"Mara bought a lantern and repaired the pump.","What did Mara buy?","a lantern"},
        {0,"Mara bought a lantern but Iona repaired the pump.","Who repaired the pump?","Iona"},
        {0,"Mara bought a lantern but Iona repaired the pump.","Did Iona repair the pump?","一致"},
        {0,"Mara bought a lantern but Iona repaired the pump.","Did Mara repair the pump?",NULL},
        {0,"Mara bought a lantern or Iona repaired the pump.","Who repaired the pump?",NULL},
        {0,"Mara might buy a lantern and Iona could repair the pump.","Who repaired the pump?",NULL},
        {0,"Mara bought a lantern and Iona repaired the pump. Iona repaired the radio.","What did Iona repair?",NULL},
        {1,"After Mara bought a lantern, Iona repaired the pump.","What did Iona repair?","the pump"},
        {1,"After Mara bought a lantern, Iona repaired the pump.","What did Mara buy?","a lantern"},
        {1,"Iona repaired the pump because Mara bought a lantern.","Who repaired the pump?","Iona"},
        {1,"Before Mara bought a lantern, Iona repaired the pump.","What did Mara buy?",NULL},
        {1,"If Mara bought a lantern, Iona repaired the pump.","What did Iona repair?",NULL},
        {1,"Iona repaired the pump when Mara bought a lantern.","Why did Iona repair the pump?",NULL},
        {1,"Although Mara bought a lantern, Iona repaired the pump.","Did Iona repair the pump?","一致"},
        {2,"Mara, a nurse, worked at the clinic.","Where did Mara work?","the clinic"},
        {2,"Mara, an architect, bought a lantern.","What did Mara buy?","a lantern"},
        {2,"Mara, a nurse, worked at the clinic.","Was Mara a nurse?","一致"},
        {2,"Mara, a nurse, worked at the clinic.","Where did Iona work?",NULL},
        {2,"Mara, allegedly a nurse, worked at the clinic.","Was Mara a nurse?",NULL},
        {2,"Mara, a nurse, worked at the clinic. Mara worked at the station.","Where did Mara work?",NULL},
        {3,"Mara, carrying a lantern, worked at the clinic.","Where did Mara work?","the clinic"},
        {3,"Mara, wearing a jacket, repaired the pump.","What did Mara repair?","the pump"},
        {3,"Mara, carrying a lantern, worked at the clinic.","Where did Iona work?",NULL},
        {3,"Mara, probably carrying a lantern, worked at the clinic.","Where did Mara work?",NULL},
        {3,"Mara, carrying a lantern, worked at the clinic. Mara worked at the station.","Where did Mara work?",NULL},
    };
    size_t passed=0;
    for(size_t j=0;j<sizeof cases/sizeof *cases;j++){
        const Fixture*c=cases+j;Evidence e={0};ReadIndex i={0};bool p=false;
        bool ok=f[c->op](&k,c->b,&i,c->q,&e,&p);
        bool good=ok&&(c->v?e.n==1&&chat_equal(e.e[0].value,c->v)&&p==chat_equal(c->v,"一致")&&strstr(c->b,e.e[0].document):!e.n);
        if(!good)printf("FAIL %zu %s got [%s] want [%s]\n",j+1,c->q,e.n?e.e[0].value:"",c->v?c->v:"");
        passed+=good;evidence_free(&e);
    }printf("exp4 source views %zu/%zu\n",passed,sizeof cases/sizeof *cases);kb_close(&k);return passed==sizeof cases/sizeof *cases?0:1;
}
