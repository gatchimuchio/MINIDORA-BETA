/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 読解補助作用の調整。既存の採否は変更せず、独立した資料照合を
 * 追加する。明示した質問を優先し、省略補完を複数に解釈できる
 * ときは回答座標が一致した場合だけ根拠を渡す。 */
static bool candidate(const Knowledge *k,const char *body,const char *q,
                      const ReadIndex *index,Evidence *e,bool *polar){
    *polar=false;
    if(!reading_grounded_reason(k,body,q,e,polar))return false;
    if(e->n)return true;
    /* 字句類似は完了・仮定・埋込命題の真偽を保証しない。肯否は
       明示命題の推論作用のみが供給する。照応も候補生成で独立に
       検証し、過去の字句を無条件に現在の資料照合へ混入しない。 */
    (void)index;
    bool ok=reading_retrieval_query(k,body,q,NULL,NULL,e,polar);
    if(ok&&*polar){evidence_free(e);*polar=false;}
    return ok;
}
static bool same_candidate(const Evidence *a,const Evidence *b){
    if(!a->n||!b->n)return false;
    const char *v=a->e[0].value;
    for(size_t i=0;i<a->n;i++)if(!chat_equal(v,a->e[i].value))return false;
    for(size_t i=0;i<b->n;i++)if(!chat_equal(v,b->e[i].value))return false;
    return true;
}
bool reading_modular_fallback(const Knowledge *k,const char *body,const ReadIndex *index,
                              const char *original,const char *resolved,Evidence *e,
                              bool *polar,bool context_only){
    if(!body||!index||!original||!*original||e->n||index->limited)return true;
    Evidence pick={0};bool p=false;bool ok=true,conflict=false;
    if(!context_only){
        ok=candidate(k,body,original,index,&pick,&p);
        if(ok&&pick.n){*e=pick;*polar=p;return true;}
        evidence_free(&pick);
    }
    if(!ok)return false;
    bool prior=index->recent_answer&&*index->recent_answer;
    for(size_t j=0;!prior&&index->recent_question&&j<index->accepted.n;j++){
        const ResultItem *r=&index->accepted.items[j];
        prior=r->kind==RESULT_SOURCE_ANSWER&&r->supplied&&r->subject&&r->document&&
            chat_equal(r->subject,index->recent_question);
    }
    /* 未解決の先行質問だけでは代名詞の指示先を確定しない。 */
    if(!prior&&(chat_ascii_word_match(original,"he")||chat_ascii_word_match(original,"she")||
        chat_ascii_word_match(original,"it")||chat_ascii_word_match(original,"they")||
        chat_ascii_word_match(original,"his")||chat_ascii_word_match(original,"her")||
        chat_ascii_word_match(original,"their")||chat_ascii_word_match(original,"its")))return true;
    char *alternatives[12]={0};
    size_t n=reading_context_alternatives(k,body,index,original,alternatives,12);
    if(resolved&&!chat_equal(resolved,original)&&n<12){
        bool duplicate=false;
        for(size_t j=0;j<n;j++)if(chat_equal(resolved,alternatives[j]))duplicate=true;
        if(!duplicate){alternatives[n]=chat_dup(resolved);if(!alternatives[n])ok=false;else n++;}
    }
    for(size_t j=0;j<n&&ok&&!conflict;j++){
        Evidence x={0};bool xp=false;
        ok=candidate(k,body,alternatives[j],index,&x,&xp);
        if(ok&&x.n){
            if(!pick.n){pick=x;x=(Evidence){0};p=xp;}
            else if(xp!=p||!same_candidate(&pick,&x))conflict=true;
        }
        evidence_free(&x);
    }
    for(size_t j=0;j<n;j++)free(alternatives[j]);
    if(ok&&!conflict&&pick.n){*e=pick;*polar=p;return true;}
    evidence_free(&pick);return ok;
}
