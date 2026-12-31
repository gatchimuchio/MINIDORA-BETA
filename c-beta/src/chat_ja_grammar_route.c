/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_grammar.h"
void ja_grammar_free(JgrAnswer*x){if(x){free(x->text);free(x->proof);memset(x,0,sizeof *x);}}
bool ja_grammar_construct(const char*q,JgrAnswer*out){
    memset(out,0,sizeof *out);JgrRequest r;bool recognized=false;
    if(!jgr_parse(q,&r,&recognized)){out->recognized=recognized;return true;}
    out->recognized=recognized;
    char a[MX_FORM_MAX]={0},b[MX_FORM_MAX]={0};bool v=jgr_verb(&r,a),adj=jgr_adjective(&r,b);
    bool honor=false;if(!v&&!adj)honor=jgr_honor(&r,a);
    if((v&&adj)||(!v&&!adj&&!honor))return true;
    const char*s=adj?b:a;
    out->text=chat_dup(s);ChatBuf proof={0};
    if(!out->text||!cb_fmt(&proof,"明示語形の生成：%s。%s。辞書形・指定活用・態・時制・否定・待遇を保持。",q,honor?"登録済みの待遇語対応":adj?"登録済み形容詞・形容動詞の活用規則":"登録済み動詞と活用系列")){
        free(proof.s);ja_grammar_free(out);return false;
    }
    out->proof=cb_take(&proof);if(!out->proof){ja_grammar_free(out);return false;}out->complete=true;return true;
}
