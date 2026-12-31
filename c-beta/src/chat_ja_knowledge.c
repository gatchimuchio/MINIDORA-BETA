/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_knowledge.h"
void ja_knowledge_answer_free(JaKAnswer*a){
    free(a->text);free(a->proof);*a=(JaKAnswer){0};
}
bool ja_knowledge_construct(const Knowledge*k,const char*input,JaKAnswer*a){
    *a=(JaKAnswer){0};JaKPlan p;
    if(!jak_parse(k,input,&p))return false;
    a->recognized=p.recognized;
    if(!p.recognized||!p.valid){jak_plan_free(&p);return true;}
    ChatBuf b={0},proof={0};bool ok=true,complete=false;
    if(p.kind==JA_K_ALL||p.kind==JA_K_MATRIX||p.kind==JA_K_COMMON||p.kind==JA_K_DIFFERENT){
        bool axes=true;if(p.kind==JA_K_ALL)ok=jak_all(k,&p,&axes);
        if(ok&&axes){JaKMatrix m;bool filled=false;ok=jak_matrix(k,&p,&m,&filled);if(ok&&filled)ok=jak_matrix_render(&p,&m,&b,&proof,&complete);}
    }else if(p.kind==JA_K_SELECT)ok=jak_select(k,&p,&b,&proof,&complete);
    else if(p.kind==JA_K_CHAIN)ok=jak_chain(k,&p,&b,&proof,&complete);
    else if(p.kind==JA_K_PATH||p.kind==JA_K_CHILDREN||p.kind==JA_K_DESCENDANTS||p.kind==JA_K_PARENTS)ok=jak_hierarchy(k,&p,&b,&proof,&complete);
    if(ok&&complete){
        a->text=cb_take(&b);a->proof=cb_take(&proof);
        ok=a->text&&a->proof;
        if(ok&&strlen(a->text)<=CHAT_DOCUMENT_MAX&&strlen(a->proof)<=CHAT_DOCUMENT_MAX)a->complete=true;
    }
    free(b.s);free(proof.s);jak_plan_free(&p);
    if(!ok){ja_knowledge_answer_free(a);return false;}
    if(!a->complete){free(a->text);free(a->proof);a->text=a->proof=NULL;}
    return true;
}
