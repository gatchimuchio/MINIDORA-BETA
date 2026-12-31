/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_knowledge.h"
bool jak_proof_fact(ChatBuf*b,const char*s,const char*r,const char*v,const char*origin,const char*doc){
    return cb_fmt(b,"対象=%s / 関係=%s / 値=%s / 情報源=%s / 原文=%s\n",
        s,r,v,origin?origin:"未記録",doc?doc:"未記録");
}
static bool cell(ChatBuf*b,const char*s){
    for(const char*p=s;*p;p++){
        if(*p=='|'){if(!cb_add(b,"｜"))return false;}
        else if(*p=='\n'||*p=='\r'){if(!cb_add(b," "))return false;}
        else if(!cb_addn(b,p,1))return false;
    }
    return true;
}
static bool same_axis(const JaKMatrix*m,size_t j){
    for(size_t i=1;i<m->rows;i++)if(!chat_equal(m->cell[0][j].value,m->cell[i][j].value))return false;
    return true;
}
static bool print_row(ChatBuf*b,const JaKPlan*p,const JaKMatrix*m,size_t j,bool equality){
    if(!cb_fmt(b,"- %s：",p->axis[j]))return false;
    if(equality){if(!cb_fmt(b,"登録値は全対象で「%s」と一致。\n",m->cell[0][j].value))return false;}
    else{
        for(size_t i=0;i<m->rows;i++){
            if(i&&!cb_add(b,"、"))return false;
            if(!cb_fmt(b,"%s＝%s",p->subject[i],m->cell[i][j].value))return false;
        }
        if(!cb_add(b,"。\n"))return false;
    }
    return true;
}
bool jak_matrix_render(const JaKPlan*p,const JaKMatrix*m,ChatBuf*b,ChatBuf*proof,bool*complete){
    *complete=false;
    if(m->rows!=p->subjects||m->cols!=p->axes)return true;
    for(size_t i=0;i<m->rows;i++)for(size_t j=0;j<m->cols;j++){
        const JaKCell*c=&m->cell[i][j];if(!c->value)return true;
        if(!jak_proof_fact(proof,c->subject,c->relation,c->value,c->source,c->document))return false;
    }
    if(m->rows==1){
        if(!cb_fmt(b,"%sの登録知識\n",p->subject[0]))return false;
        if(p->table){
            if(!cb_add(b,"\n| 項目 | 内容 |\n|---|---|\n"))return false;
            for(size_t j=0;j<m->cols;j++)if(!cb_add(b,"| ")||!cell(b,p->axis[j])||!cb_add(b," | ")||!cell(b,m->cell[0][j].value)||!cb_add(b," |\n"))return false;
        }else for(size_t j=0;j<m->cols;j++)if(!cb_fmt(b,"- %s：%s\n",p->axis[j],m->cell[0][j].value))return false;
        *complete=true;return true;
    }
    if(p->table){
        if(!cb_add(b,"登録知識の比較\n\n| 観点 |"))return false;
        for(size_t i=0;i<m->rows;i++)if(!cb_add(b," ")||!cell(b,p->subject[i])||!cb_add(b," |"))return false;
        if(!cb_add(b,"\n|---|"))return false;
        for(size_t i=0;i<m->rows;i++)if(!cb_add(b,"---|"))return false;
        if(!cb_add(b,"\n"))return false;
        for(size_t j=0;j<m->cols;j++){
            if(!cb_add(b,"| ")||!cell(b,p->axis[j])||!cb_add(b," |"))return false;
            for(size_t i=0;i<m->rows;i++)if(!cb_add(b," ")||!cell(b,m->cell[i][j].value)||!cb_add(b," |"))return false;
            if(!cb_add(b,"\n"))return false;
        }
    }
    if(p->kind!=JA_K_DIFFERENT){
        size_t n=0;if(!cb_add(b,"\n共通点（明示された登録値の一致）\n"))return false;
        for(size_t j=0;j<m->cols;j++)if(same_axis(m,j)){if(!print_row(b,p,m,j,true))return false;n++;}
        if(!n&&!cb_add(b,"- 指定観点の登録値に全対象の一致はない。\n"))return false;
    }
    if(p->kind!=JA_K_COMMON){
        size_t n=0;if(!cb_add(b,"\n相違点（登録値の差であり、排他的な分類とは限らない）\n"))return false;
        for(size_t j=0;j<m->cols;j++)if(!same_axis(m,j)){if(!print_row(b,p,m,j,false))return false;n++;}
        if(!n&&!cb_add(b,"- 指定観点の登録値に差はない。\n"))return false;
    }
    *complete=true;return true;
}
