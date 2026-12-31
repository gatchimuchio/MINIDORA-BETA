/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_knowledge.h"

/* A cell is a single established property value. Equal repeated evidence
 * supports the same coordinate; different values never become consensus. */
bool jak_collect_cell(const Knowledge*k,const char*s,const char*r,JaKCell*out,bool*conflict){
    *out=(JaKCell){0};*conflict=false;
    for(size_t i=0;i<k->count;i++){
        const Fact*f=&k->facts[i];
        if(!chat_equal(f->subject,s)||!chat_equal(f->relation,r))continue;
        if(out->value&&!chat_equal(out->value,f->value)){*conflict=true;return true;}
        if(!out->value)*out=(JaKCell){f->subject,f->relation,f->value,f->origin,f->document};
    }
    return true;
}
bool jak_matrix(const Knowledge*k,const JaKPlan*p,JaKMatrix*m,bool*complete){
    *m=(JaKMatrix){0};*complete=false;
    if(!p->valid||!p->subjects||!p->axes)return true;
    m->rows=p->subjects;m->cols=p->axes;
    for(size_t i=0;i<m->rows;i++)for(size_t j=0;j<m->cols;j++){
        bool conflict=false;
        if(!jak_collect_cell(k,p->subject[i],p->axis[j],&m->cell[i][j],&conflict))return false;
        if(conflict||!m->cell[i][j].value)return true;
    }
    *complete=true;return true;
}
bool jak_all(const Knowledge*k,JaKPlan*p,bool*complete){
    *complete=false;if(!p->valid||p->subjects!=1)return true;
    static const char*const priority[]={"定義","分類","原理","用途","構成","入力","出力","式","単位","具体例","原因","利点","制約","リスク"};
    for(size_t i=0;i<sizeof priority/sizeof*priority;i++){
        JaKCell c;bool conflict=false;if(!jak_collect_cell(k,p->subject[0],priority[i],&c,&conflict))return false;
        if(c.value){if(p->axes>=JA_K_AXES)return true;p->axis[p->axes]=chat_dup(priority[i]);if(!p->axis[p->axes])return false;p->axes++;}
        if(conflict)return true;
    }
    for(size_t i=0;i<k->count;i++){
        const Fact*f=&k->facts[i];if(!chat_equal(f->subject,p->subject[0])||kb_english_surface(f->relation))continue;
        bool seen=false;for(size_t j=0;j<p->axes;j++)if(chat_equal(p->axis[j],f->relation))seen=true;
        if(seen)continue;
        if(p->axes>=JA_K_AXES)return true;
        p->axis[p->axes]=chat_dup(f->relation);if(!p->axis[p->axes])return false;p->axes++;
    }
    *complete=p->axes>0;return true;
}
bool jak_names_add(JaKNames*p,const char*s){
    for(size_t i=0;i<p->n;i++)if(chat_equal(p->name[i],s))return true;
    if(p->n>=JA_K_LIST){p->overflow=true;return true;}
    p->name[p->n++]=s;return true;
}
