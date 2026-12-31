/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_ja_knowledge.h"
#include <assert.h>
static size_t total,passed;
static void check(bool ok,const char*what){total++;if(ok)passed++;else fprintf(stderr,"FAIL %s\n",what);}
static bool ask(Knowledge*k,const char*q,bool done,const char*a,const char*b){
    JaKAnswer r={0};bool ok=ja_knowledge_construct(k,q,&r);
    bool yes=ok&&r.recognized&&r.complete==done;
    if(done)yes=yes&&r.text&&r.proof&&(!a||strstr(r.text,a))&&(!b||strstr(r.text,b));
    else yes=yes&&!r.text&&!r.proof;
    if(!yes)fprintf(stderr,"  query=%s recognized=%d complete=%d text=%s\n",q,r.recognized,r.complete,r.text?r.text:"(none)");
    ja_knowledge_answer_free(&r);return yes;
}
static bool add(Knowledge*k,const char*s,const char*r,const char*v){return kb_add(k,s,r,v,false,"独立試験資料","明示関係");}
static void ordinary(const char*q,bool expected,const char*a){
    const MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);assert(c);MdChatReply r={0};bool ok=md_chat_turn(c,q,&r);
    bool yes=ok&&r.resolved==expected&&r.decision_actions>0&&r.web_searches==0&&(!a||strstr(r.text,a));
    if(!yes)fprintf(stderr," ordinary query=%s => resolved %d: %s\n",q,r.resolved,r.text?r.text:"(none)");
    check(yes,q);md_chat_reply_free(&r);md_chat_close(c);
}
int main(void){
    Knowledge k={0};
    const char*names[]={"試験機甲","試験機乙","試験機丙","試験機丁","試験機戊","試験機己"};
    const char*inputs[]={"水","蒸気","電力","水","油","電力"};
    const char*outputs[]={"蒸気","電力","水","油","電力","蒸気"};
    for(size_t i=0;i<6;i++){
        assert(add(&k,names[i],"定義","独立した試験用機械"));
        assert(add(&k,names[i],"分類",i<4?"工程機器":"補助機器"));
        assert(add(&k,names[i],"入力",inputs[i]));
        assert(add(&k,names[i],"出力",outputs[i]));
        assert(add(&k,names[i],"用途",i%2?"用途乙":"用途甲"));
        assert(add(&k,names[i],"原理","試験用変換"));
    }
    assert(add(&k,"工程機器","分類","設備"));
    assert(add(&k,"補助機器","分類","設備"));
    assert(add(&k,"設備","分類","人工物"));
    assert(add(&k,"人工物","分類","対象"));
    assert(add(&k,"循環概念甲","分類","循環概念乙"));
    assert(add(&k,"循環概念乙","分類","循環概念甲"));
    for(size_t i=0;i<6;i++){
        char q[1024];
        snprintf(q,sizeof q,"%sについて、定義と分類と入力と出力をまとめて",names[i]);
        check(ask(&k,q,true,inputs[i],outputs[i]),q);
        snprintf(q,sizeof q,"%sの登録知識を一覧にして",names[i]);
        check(ask(&k,q,true,"原理","試験用変換"),q);
        snprintf(q,sizeof q,"%sから対象への分類経路を説明して",names[i]);
        check(ask(&k,q,true,"設備","人工物"),q);
        snprintf(q,sizeof q,"%sの上位概念を列挙して",names[i]);
        check(ask(&k,q,true,i<4?"工程機器":"補助機器","直接上位"),q);
        for(size_t j=i+1;j<6;j++){
            snprintf(q,sizeof q,"%sと%sを、分類と入力と出力の観点で比較して",names[i],names[j]);
            check(ask(&k,q,true,names[i],names[j]),q);
            snprintf(q,sizeof q,"%sと%sの共通点を、原理と分類の観点で説明して",names[i],names[j]);
            check(ask(&k,q,true,"試験用変換","共通点"),q);
            snprintf(q,sizeof q,"%sと%sの相違点を、入力と出力の観点で説明して",names[i],names[j]);
            check(ask(&k,q,true,"相違点","登録値"),q);
            snprintf(q,sizeof q,"%sから%sの入出力接続を検証して",names[i],names[j]);
            check(ask(&k,q,true,outputs[i],inputs[j]),q);
        }
    }
    check(ask(&k,"人工物の下位概念を一覧にして",true,"試験機己","工程機器"),"transitive descendants");
    check(ask(&k,"設備の直接の下位概念を一覧にして",true,"工程機器","補助機器"),"direct children");
    check(ask(&k,"分類が工程機器で、入力が水である登録概念を列挙して",true,"試験機甲","試験機丁"),"coordinate intersection");
    check(ask(&k,"分類が補助機器で、入力が水である登録概念を列挙して",true,"確定済み登録値なし",NULL),"empty registered subset");
    check(ask(&k,"試験機甲から試験機乙から試験機丙の入出力連鎖を検証して",true,"全隣接段","電力"),"chain");
    check(ask(&k,"試験機乙から試験機甲への分類経路を説明して",false,NULL,NULL),"no inverse entailment");
    check(ask(&k,"循環概念甲から対象への分類経路を説明して",false,NULL,NULL),"cycle stops");
    check(ask(&k,"未知対象について、定義と用途をまとめて",false,NULL,NULL),"unknown subject");
    check(ask(&k,"試験機甲と試験機乙を、入力と未知関係で比較して",false,NULL,NULL),"unknown relation");
    check(ask(&k,"試験機甲と試験機甲を、原理と入力で比較して",false,NULL,NULL),"duplicate subject");
    assert(add(&k,"試験機甲","入力","相反する入力"));
    check(ask(&k,"試験機甲について、定義と入力をまとめて",false,NULL,NULL),"conflict");
    check(ask(&k,"試験機乙から試験機甲の入出力接続を検証して",false,NULL,NULL),"conflict chain");
    JaKAnswer a={0};check(ja_knowledge_construct(&k,"試験機甲は何ですか？",&a)&&!a.recognized,"ordinary grammar left to existing path");ja_knowledge_answer_free(&a);
    check(ja_knowledge_construct(&k,"試験機甲と試験機乙を比較して",&a)&&!a.recognized,"general comparison left to existing path");ja_knowledge_answer_free(&a);
    kb_close(&k);
    ordinary("発電機と電動機を、分類と入力と出力の観点で比較して",true,"機械エネルギー");
    ordinary("発電機について、定義と入力と出力をまとめて",true,"電気エネルギー");
    ordinary("電動機の登録知識を一覧にして",true,"原理");
    ordinary("発電機から電動機の入出力接続を検証して",true,"登録値が一致");
    ordinary("電動機から電気機器への分類経路を説明して",true,"電動機");
    ordinary("分類が電気機器で、入力が電気エネルギーである登録概念を列挙して",true,"電動機");
    ordinary("発電機と電動機を、分類と費用で比較して",false,"保留");
    printf("Japanese knowledge composition %zu/%zu\n",passed,total);return passed==total?0:1;
}
