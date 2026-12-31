/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_morphx_private.h"

/* 分裂文「Xしたのは誰」と連体修飾節「Xした装置Aは…」を
   原文範囲から束縛する。修飾節単独の存在/実行を無条件で
   断定しない。後続主節が肯定・事実であると構造的に確認する。 */
typedef struct {const char*word;int gap;} Gap;
static const Gap gaps[]={
    {"誰",MX_GAP_WHO},{"だれ",MX_GAP_WHO},{"どなた",MX_GAP_WHO},{"どの人",MX_GAP_WHO},
    {"何",MX_GAP_WHAT},{"なに",MX_GAP_WHAT},{"どれ",MX_GAP_WHAT},{"どの対象",MX_GAP_WHAT},
    {"どこ",MX_GAP_WHERE},{"何処",MX_GAP_WHERE},{"いつ",MX_TIME},{"何時",MX_TIME},
    {"どの方法",MX_TOOL},{"どの道具",MX_TOOL},{"どの手段",MX_TOOL},{"どう",MX_MANNER}
};
static bool cleft_question(const Knowledge*k,JaReadSpan text,MxFrame*out){
    const char*split=jr_find(text,"のは");if(!split||split==text.s)return false;
    JaReadSpan verb={text.s,(size_t)(split-text.s)},wh={split+6,(size_t)(text.s+text.n-split-6)};
    if(!jr_cut_tail(&wh,"です"))if(!jr_cut_tail(&wh,"でした"))jr_cut_tail(&wh,"だ");
    for(size_t j=0;j<sizeof gaps/sizeof*gaps;j++)if(jr_is(wh,gaps[j].word))return mx_parse_surface(k,verb,true,false,gaps[j].gap,(JaReadSpan){0},out);
    return false;
}
static bool matrix_fact(const Knowledge*k,JaReadSpan text,JaReadSpan*head){
    if(!jr_assertion_scope(text))return false;
    JaReadFrame n={0};
    if(jr_nominal_parse(k,text,false,&n)&&!n.negative&&n.role[JR_SUBJECT].n&&n.role[JR_OBJECT].n){
        *head=n.role[JR_SUBJECT];
        return head->s==text.s;
    }
    if(jr_exist_parse(k,text,false,&n)&&!n.negative&&n.role[JR_SUBJECT].n){
        *head=n.role[JR_SUBJECT];return head->s==text.s;
    }
    if(jr_event_parse(k,text,false,&n)&&!n.negative&&n.tense==EV_PAST&&n.role[JR_SUBJECT].n){
        *head=n.role[JR_SUBJECT];return head->s==text.s;
    }
    return false;
}
static bool cleft_source(const Knowledge*k,JaReadSpan text,MxFrame*out){
    const char*split=jr_find(text,"のは");if(!split||split==text.s)return false;
    JaReadSpan clause={text.s,(size_t)(split-text.s)},v={split+6,(size_t)(text.s+text.n-split-6)};
    if(!jr_cut_tail(&v,"です")&&!jr_cut_tail(&v,"でした")&&!jr_cut_tail(&v,"だ")&&!jr_cut_tail(&v,"だった")&&!jr_cut_tail(&v,"である"))return false;
    if(!jr_nominal_atom(k,v,false))return false;
    /* 「XしたのはY」ではXの唯一の必須空格だけを埋める。 */
    if(!mx_parse_surface(k,clause,false,false,MX_GAP_RELATIVE,v,out))return false;
    return out->m.tense==EV_PAST&&out->m.mood==MX_ASSERT&&!mx_nonactual(&out->m)&&!out->m.negative;
}
static bool relative_source(const Knowledge*k,JaReadSpan text,MxFrame*out){
    bool found=false;MxFrame best={0};
    for(size_t i=0;i<text.n;){
        uint32_t cp;size_t w;if(!jr_codepoint(text,i,&cp,&w))return false;(void)cp;
        if(i){
            JaReadSpan rel={text.s,i},mat={text.s+i,text.n-i},head={0};
            /* 連体節は過去の確定形を最初に検査して探索を抑える。 */
            if((jr_suffix(rel,"た")||jr_suffix(rel,"だ"))&&matrix_fact(k,mat,&head)&&jr_nominal_atom(k,head,false)){
                MxFrame f={0};
                if(mx_parse_surface(k,rel,false,false,MX_GAP_RELATIVE,head,&f)&&f.m.tense==EV_PAST&&f.m.mood==MX_ASSERT&&!mx_nonactual(&f.m)&&!f.m.negative){
                    if(found&&!mx_semantic_equal(&best,&f,false))return false;
                    if(!found){best=f;found=true;}
                }
            }
        }
        i+=w;
    }
    if(found)*out=best;
    return found;
}
bool mx_relative_frame(const Knowledge*k,JaReadSpan text,bool q,MxFrame*out){
    JaReadSpan proof=text;bool polar=false;
    if(!mx_clean_sentence(&text,q,&polar))return false;
    bool ok=q?cleft_question(k,text,out):(cleft_source(k,text,out)||relative_source(k,text,out));
    if(ok){out->proof=proof;out->relative=!q;out->cleft=q;}
    return ok;
}
