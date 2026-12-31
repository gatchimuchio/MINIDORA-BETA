/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_knowledge.h"
static bool value_equal(const Knowledge*k,const char*a,const char*b){
    if(chat_equal(a,b))return true;
    /* Alias equivalence is restricted to a registered canonical entity.
     * Free descriptions are not treated as a bag of keywords. */
    const char *x=jak_canonical(k,a),*y=jak_canonical(k,b);
    return x&&y&&chat_equal(x,y);
}
bool jak_select(const Knowledge*k,const JaKPlan*p,ChatBuf*b,ChatBuf*proof,bool*complete){
    *complete=false;JaKNames names={0};
    if(!p->filters)return true;
    /* First exact axis selects candidates; all further axes must belong
     * to the same candidate. This scans registered tuples, not text hits. */
    for(size_t i=0;i<k->count;i++){
        const Fact*f=&k->facts[i];
        if(!chat_equal(f->relation,p->axis[0])||!value_equal(k,f->value,p->value[0]))continue;
        const char*s=f->subject;JaKCell cells[JA_K_FILTERS];bool matches=true;
        for(size_t j=0;j<p->filters;j++){
            bool conflict=false;if(!jak_collect_cell(k,s,p->axis[j],&cells[j],&conflict))return false;
            if(conflict||!cells[j].value||!value_equal(k,cells[j].value,p->value[j])){matches=false;break;}
        }
        if(!matches)continue;
        size_t before=names.n;jak_names_add(&names,s);if(names.overflow)return true;
        if(names.n!=before)for(size_t j=0;j<p->filters;j++)
            if(!jak_proof_fact(proof,cells[j].subject,cells[j].relation,cells[j].value,cells[j].source,cells[j].document))return false;
    }
    if(!cb_add(b,"指定条件に一致する登録概念\n"))return false;
    for(size_t j=0;j<p->filters;j++)if(!cb_fmt(b,"- 条件：%s＝%s\n",p->axis[j],p->value[j]))return false;
    if(!names.n){if(!cb_add(b,"\n一致する確定済み登録値なし。未登録の知識や競合する値からは対象を推定しない。\n")||
        !cb_fmt(proof,"登録事実 %zu 件の関係・値の完全一致を検索。確定一致なし。\n",k->count))return false;}
    else{
        if(!cb_fmt(b,"\n一致した登録概念：%zu件\n",names.n))return false;
        for(size_t i=0;i<names.n;i++)if(!cb_fmt(b,"- %s\n",names.name[i]))return false;
    }
    *complete=true;return true;
}
bool jak_chain(const Knowledge*k,const JaKPlan*p,ChatBuf*b,ChatBuf*proof,bool*complete){
    *complete=false;JaKCell in[JA_K_SUBJECTS],out[JA_K_SUBJECTS];
    for(size_t i=0;i<p->subjects;i++){
        bool c=false;
        if(i>0){if(!jak_collect_cell(k,p->subject[i],"入力",&in[i],&c))return false;if(c||!in[i].value)return true;}
        if(i+1<p->subjects){if(!jak_collect_cell(k,p->subject[i],"出力",&out[i],&c))return false;if(c||!out[i].value)return true;}
    }
    if(!cb_add(b,"登録入出力の接続照合\n"))return false;
    bool all=true;
    for(size_t i=0;i+1<p->subjects;i++){
        JaKCell*a=&out[i],*c=&in[i+1];bool same=value_equal(k,a->value,c->value);if(!same)all=false;
        if(!cb_fmt(b,"- %sの出力「%s」→ %sの入力「%s」：%s。\n",a->subject,a->value,c->subject,c->value,
            same?"登録値が一致":"登録値は一致しない")||
           !jak_proof_fact(proof,a->subject,a->relation,a->value,a->source,a->document)||
           !jak_proof_fact(proof,c->subject,c->relation,c->value,c->source,c->document))return false;
    }
    if(!cb_add(b,all?"全隣接段で登録値が一致する。ただし、容量・寸法・電圧・安全性などの実際の接続条件はこの照合では保証しない。":"登録値が一致しない段がある。同一規格・変換可能性などの根拠がないため接続可能とは判定しない。"))return false;
    *complete=true;return true;
}
