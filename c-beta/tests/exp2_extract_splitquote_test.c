/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_exp2_extract_splitquote(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*b,*q,*v;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    static const Case c[]={
        {"\"The gate,\" Mira said, \"will open tomorrow.\"","What did Mira say?","The gate will open tomorrow"},
        {"\"The gate,\" Mira said, \"will open tomorrow.\"","Who said \"The gate will open tomorrow\"?","Mira"},
        {"\"The gate,\" said Mira, \"will open tomorrow.\"","What did Mira say?","The gate will open tomorrow"},
        {"“The gate,” Mira said, “will open tomorrow.”","What did Mira say?","The gate will open tomorrow"},
        {"\"The gate,\" Mira replied, \"will open tomorrow.\"","What did Mira reply?","The gate will open tomorrow"},
        {"\"Should we,\" Mira asked, \"leave now?\"","What did Mira ask?","Should we leave now"},
        {"\"The gate,\" Mira whispered, \"will open tomorrow.\"","What did Mira say?","The gate will open tomorrow"},
        {"\"The gate,\" the caretaker said, \"will open tomorrow.\"","Who said \"The gate will open tomorrow\"?","caretaker"},
        {"\"The gate,\" Mira said, \"will open tomorrow.\"","What did Jonas say?",NULL},
        {"\"The gate,\" Mira said, \"will open tomorrow.\"","Who said \"The gate will close tomorrow\"?",NULL},
        {"\"The gate,\" Mira said, \"will open tomorrow.\"","Who said the gate will open tomorrow?",NULL},
        {"\"The gate,\" Mira said, \"will open tomorrow.\" \"The door,\" Mira said, \"will close tomorrow.\"","What did Mira say?",NULL},
        {"\"The gate,\" Mira said, \"will open tomorrow.\" \"The door,\" Jonas said, \"will close tomorrow.\"","Who said \"The door will close tomorrow\"?","Jonas"},
        {"\"The gate,\" Mira said. \"Will open tomorrow.\"","What did Mira say?",NULL},
        {"\"The gate\" Mira said, \"will open tomorrow.\"","What did Mira say?",NULL},
        {"\"The gate,\" Mira thought, \"will open tomorrow.\"","What did Mira say?",NULL},
        {"\"The gate,\" Mira did not say, \"will open tomorrow.\"","What did Mira say?",NULL},
        {"\"The gate,\" she said, \"will open tomorrow.\"","Who said \"The gate will open tomorrow\"?",NULL}
    };
    size_t pass=0;for(size_t j=0;j<sizeof c/sizeof*c;j++){Evidence e={0};ReadIndex i={0};bool p=false;bool ok=reading_exp2_extract_splitquote(&k,c[j].b,&i,c[j].q,&e,&p);
        bool good=ok&&!p&&(c[j].v?e.n==1&&chat_equal(e.e[0].value,c[j].v)&&strstr(c[j].b,e.e[0].document):!e.n);
        if(!good)printf("FAIL %zu %s got [%s] expected [%s]\n",j+1,c[j].q,e.n?e.e[0].value:"",c[j].v?c[j].v:"");
        pass+=good;evidence_free(&e);
    }printf("expanded splitquote %zu/%zu\n",pass,sizeof c/sizeof*c);kb_close(&k);return pass==sizeof c/sizeof*c?0:1;
}
