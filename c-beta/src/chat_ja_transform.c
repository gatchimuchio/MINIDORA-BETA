/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_transform.h"
void ja_transform_free(JtAnswer*a){free(a->text);free(a->proof);*a=(JtAnswer){0};}
static bool identical(const JtUnit*a,const JtUnit*b){
    size_t n=(size_t)(a->b-a->a);return n==(size_t)(b->b-b->a)&&!memcmp(a->a,b->a,n);
}
bool jt_bullets(const JtPlan*p,const JtUnits*u,ChatBuf*b,ChatBuf*proof,bool*complete){
    size_t n=0;
    for(size_t i=0;i<u->n;i++){
        bool duplicate=false;
        if(p->kind==JT_DEDUP)for(size_t j=0;j<i;j++)if(identical(&u->unit[i],&u->unit[j])){duplicate=true;break;}
        if(duplicate){if(!jt_proof(proof,p,&u->unit[i],"原文完全一致の重複"))return false;continue;}
        n++;
        if(p->kind==JT_NUMBERED){if(!cb_fmt(b,"%zu. ",n))return false;}
        else if(!cb_add(b,"- "))return false;
        if(!cb_addn(b,u->unit[i].a,(size_t)(u->unit[i].b-u->unit[i].a))||!cb_add(b,"\n")||
            !jt_proof(proof,p,&u->unit[i],"原文保持"))return false;
    }
    *complete=n>0;return true;
}
bool ja_transform_construct(const char*input,JtAnswer*a){
    *a=(JtAnswer){0};JtPlan p;if(!jt_parse(input,&p))return false;
    a->recognized=p.recognized;if(!p.recognized||!p.valid)return true;
    JtUnits u;bool lines=p.kind==JT_SPEAKER||p.kind==JT_COORD||p.kind==JT_RECORD;
    if(!jt_split(p.source,lines,&u))return false;
    if(u.overflow||u.unbalanced||!u.n)return true;
    ChatBuf b={0},proof={0};bool complete=false,ok;
    if(p.kind==JT_BULLETS||p.kind==JT_NUMBERED||p.kind==JT_DEDUP)ok=jt_bullets(&p,&u,&b,&proof,&complete);
    else if(lines)ok=jt_records(&p,&u,&b,&proof,&complete);
    else ok=jt_classify(&p,&u,&b,&proof,&complete);
    if(ok&&complete){
        a->text=cb_take(&b);a->proof=cb_take(&proof);ok=a->text&&a->proof;
        a->complete=ok&&strlen(a->text)<=CHAT_DOCUMENT_MAX&&strlen(a->proof)<=CHAT_DOCUMENT_MAX;
    }
    free(b.s);free(proof.s);
    if(!ok){ja_transform_free(a);return false;}
    if(!a->complete){free(a->text);free(a->proof);a->text=a->proof=NULL;}
    return true;
}
