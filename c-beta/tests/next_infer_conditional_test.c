/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
bool reading_next_infer_conditional(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*body,*question,*value;} Case;
int main(void){
    Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
    const Case cases[]={
        {"If Nora is tired, Nora is quiet. Nora is tired.","Is Nora quiet?","一致"},
        {"If Nora is tired then Nora is quiet. Nora is tired.","Is Nora quiet?","一致"},
        {"If Nora is tired, then Nora is quiet. Nora is tired.","Is Nora quiet?","一致"},
        {"Nora is quiet if Nora is tired. Nora is tired.","Is Nora quiet?","一致"},
        {"Nora is quiet only if Nora is tired. Nora is quiet.","Is Nora tired?","一致"},
        {"Nora is quiet only if Nora is tired. Nora is tired.","Is Nora quiet?",NULL},
        {"Nora is quiet if and only if Nora is tired. Nora is quiet.","Is Nora tired?","一致"},
        {"Nora is quiet if and only if Nora is tired. Nora is tired.","Is Nora quiet?","一致"},
        {"If Nora is tired, Nora is not loud. Nora is tired.","Is Nora loud?","反証"},
        {"If Nora is tired, Nora is not loud. Nora is tired.","Is Nora not loud?","一致"},
        {"If Nora is not cold, Nora is comfortable. Nora is not cold.","Is Nora comfortable?","一致"},
        {"If Nora is not cold, Nora is comfortable. Nora is cold.","Is Nora comfortable?",NULL},
        {"If Nora is tired and Ben is hungry, Vic is ready. Nora is tired. Ben is hungry.","Is Vic ready?","一致"},
        {"If Nora is tired and Ben is hungry, Vic is ready. Nora is tired.","Is Vic ready?",NULL},
        {"If Nora is tired and Ben is hungry, Vic is ready. Ben is hungry. Nora is tired.","Is Vic ready?","一致"},
        {"If Nora is tired, Ben is quiet. If Ben is quiet, Vic is ready. Nora is tired.","Is Vic ready?","一致"},
        {"If Nora is tired, Ben is quiet. If Ben is quiet, Nora is tired.","Is Vic ready?",NULL},
        {"If Nora was tired, Nora was quiet. Nora was tired.","Was Nora quiet?","一致"},
        {"If Nora was tired, Nora was quiet. Nora is tired.","Was Nora quiet?",NULL},
        {"If Nora is tired, Nora is quiet. Nora is quiet.","Is Nora tired?",NULL},
        {"If Nora is tired, Nora is quiet. Nora is not tired.","Is Nora quiet?",NULL},
        {"If Nora is tired, Nora is quiet. Nora is not quiet.","Is Nora tired?",NULL},
        {"If Nora is tired, Nora is quiet. Nora is tired. Nora is not tired.","Is Nora quiet?",NULL},
        {"If Nora is tired, Nora is quiet. Nora is tired. Nora is not quiet.","Is Nora quiet?",NULL},
        {"If Nora is tired, Nora is quiet.","Is Nora quiet?",NULL},
        {"If Nora is tired or Ben is hungry, Vic is ready. Nora is tired.","Is Vic ready?",NULL},
        {"Nora said if Nora is tired, Nora is quiet. Nora is tired.","Is Nora quiet?",NULL},
        {"\"If Nora is tired, Nora is quiet.\" Nora is tired.","Is Nora quiet?",NULL},
        {"If Nora is tired, Nora might be quiet. Nora is tired.","Is Nora quiet?",NULL},
        {"If the alarm rings, the door opens. The alarm rings.","Does the door open?","一致"},
        {"If the alarm rings, the door opens. The alarm rings.","Did the door open?",NULL},
        {"If Nora lifted the lid, Ben opened the box. Nora lifted the lid.","Did Ben open the box?","一致"},
        {"If Nora lifted the lid, Ben did not open the box. Nora lifted the lid.","Did Ben open the box?","反証"},
        {"If Nora is tired, Ben is quiet. Vic is tired.","Is Ben quiet?",NULL},
        {"If Nora is tired, Ben is quiet. Nora is tired of noise.","Is Ben quiet?",NULL},
        {"If Nora is tired, Ben is quiet. Nora is tired.","Is Ben quiet at home?",NULL}
    };
    size_t failures=0;
    for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
        Evidence e={0};bool polar=false,ok=reading_next_infer_conditional(&k,cases[j].body,NULL,cases[j].question,&e,&polar);
        const char*got=e.n?e.e[0].value:NULL;
        bool pass=ok&&((!got&&!cases[j].value&&!polar)||(got&&cases[j].value&&!strcmp(got,cases[j].value)&&polar));
        if(pass&&got)for(size_t l=0;l<e.n;l++)if(!e.e[l].document||!strstr(cases[j].body,e.e[l].document))pass=false;
        if(!pass){fprintf(stderr,"conditional #%zu %s // %s expected %s got %s\n",j,cases[j].body,cases[j].question,cases[j].value?cases[j].value:"NULL",got?got:"NULL");failures++;}
        evidence_free(&e);
    }
    kb_close(&k);printf("conditional: %zu checks %zu failures\n",sizeof cases/sizeof*cases,failures);return failures?1:0;
}
