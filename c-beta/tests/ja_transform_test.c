/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_ja_transform.h"
#include <assert.h>
static size_t passed,total;
static void check(bool ok,const char*name){total++;if(ok)passed++;else fprintf(stderr,"FAIL %s\n",name);}
static bool direct(const char*q,bool resolved,const char*a,const char*b){
    JtAnswer r={0};bool ok=ja_transform_construct(q,&r)&&r.recognized&&r.complete==resolved;
    if(resolved)ok=ok&&r.text&&r.proof&&(!a||strstr(r.text,a))&&(!b||strstr(r.text,b));
    else ok=ok&&!r.text&&!r.proof;
    if(!ok)fprintf(stderr," query=%s recognized=%d complete=%d => %s\n",q,r.recognized,r.complete,r.text?r.text:"none");
    ja_transform_free(&r);return ok;
}
static void ordinary(const char*q,bool resolved,const char*s){
    const MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);assert(c);MdChatReply r={0};
    bool ok=md_chat_turn(c,q,&r)&&r.resolved==resolved&&r.decision_actions&&r.web_searches==0&&(!s||strstr(r.text,s));
    if(!ok)fprintf(stderr," ordinary %s => [%d] %s\n",q,r.resolved,r.text?r.text:"none");
    check(ok,q);md_chat_reply_free(&r);md_chat_close(c);
}
int main(void){
    const char*const people[]={"葵","樹","春","空","花","海","澪","光","晶","結","雪","凛"};
    for(size_t i=0;i<sizeof people/sizeof*people;i++){
        char q[1024],a[128],b[128];
        snprintf(a,sizeof a,"%sが確認した。",people[i]);snprintf(b,sizeof b,"%sは「未確認かもしれない。確認せよ」と記録した。",people[i]);
        snprintf(q,sizeof q,"次の文章を箇条書きにして：%s%s",a,b);
        check(direct(q,true,a,b),"bullets preserve nested source");
        snprintf(q,sizeof q,"次の文章を番号付きの箇条書きにして：%s%s",a,b);
        check(direct(q,true,"1. ","2. "),"numbered");
        snprintf(q,sizeof q,"次の文章の重複文を除去して：%s%s%s",a,b,a);
        JtAnswer r={0};bool ok=ja_transform_construct(q,&r)&&r.complete&&strstr(r.text,a)&&strstr(r.text,b)&&strstr(r.proof,"重複");
        if(ok){const char*x=strstr(r.text,a);ok=!strstr(x+strlen(a),a);}check(ok,"duplicate exact only");ja_transform_free(&r);
        snprintf(q,sizeof q,"次の文章を事実と推定と要求に分けて整理して：%s%s",a,b);
        check(direct(q,true,a,b),"quoted modality remains source");
        snprintf(q,sizeof q,"次の会話を話者別に整理して：\n%s：確認した\n監督：了解\n%s：再点検する",people[i],people[i]);
        check(direct(q,true,"再点検する","監督"),"speaker grouping");
        snprintf(q,sizeof q,"次の記録を担当者と期限と作業の表にして：\n担当者：%s；期限：1月5日；作業：検査",people[i]);
        check(direct(q,true,people[i],"1月5日"),"record table");
    }
    check(direct("次の文章の禁止事項と許可事項と義務を整理して：無断変更を禁止する。申請してよい。点検しなければならない。",true,"禁止の記述","義務・要求"),"norm");
    check(direct("次の文章の目的と手段と条件と制約を整理して：\n目的：品質確認\n手段：測定\n条件：計器校正後\n制約：停止中のみ",true,"品質確認","停止中のみ"),"coordinate");
    check(direct("次の文章の定義文と具体例を分けて整理して：長方形とは四角が直角の四角形である。例えばノートがある。",true,"定義の記述","具体例の記述"),"define and example");
    check(direct("次の文章から疑問と条件と否定を抽出して：起動したか？ もし雨ならば延期する。作業していない。",true,"疑問","否定"),"question");
    check(direct("次の文章を完了と未完了と保留と失敗に分類して：試験が完了した。報告は未実施。施工は保留。連携は失敗した。",true,"完了の記述","失敗・実行不能の記述"),"status");
    check(direct("次の記録を担当者と期限と作業の表にして：担当：葵；担当：樹；作業：点検",true,"［競合］","［未記載］"),"conflicting record");
    check(direct("次の記録を担当者と期限と作業の表にして：作業：「担当者：未定；期限：不明」；担当者：葵",true,"担当者：未定；期限：不明","葵"),"separator nested in quote");
    check(direct("次の文章を箇条書きにして：「閉じていない。",false,NULL,NULL),"unclosed scope");
    check(direct("次の文章を箇条書きにして：",false,NULL,NULL),"empty source");
    check(!strcmp(ja_surface_end("用途","回路を測定する"),"ことです。"),"nominalize predicate");
    check(!strcmp(ja_surface_end("制約","変更できない"),"ことです。"),"nominalize negative");
    check(!strcmp(ja_surface_end("分類","機械"),"です。"),"nominal value");
    check(!strcmp(ja_surface_end("用途","既に説明した。"),""),"punctuation retained");
    check(!strcmp(ja_surface_end("原理","動作します"),"。"),"polite value retained");
    JtAnswer a={0};check(ja_transform_construct("普通の質問です。",&a)&&!a.recognized,"ordinary path retained");ja_transform_free(&a);
    ordinary("次の文章を箇条書きにして：試料を測定した。結果を保存した。",true,"試料を測定した。");
    ordinary("次の文章の重複文を除去して：観測した。観測した。記録した。",true,"記録した。");
    ordinary("次の文章を事実と推定と要求に分けて整理して：作業は完了した。雨かもしれない。報告してください。",true,"推定・不確定");
    ordinary("次の記録を担当者と期限と作業の表にして：担当者：葵；期限：明日；作業：記録",true,"葵");
    ordinary("次の文章を箇条書きにして：「範囲が閉じない",false,"確定");
    printf("Japanese source transformation %zu/%zu\n",passed,total);return passed==total?0:1;
}
