/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
static int cases;
static void check(MdChat *c,const char *input,const char *expected,bool resolved){
    MdChatReply r={0};
    bool ok=md_chat_turn(c,input,&r);
    if(!ok||r.resolved!=resolved||!r.decision_actions||!r.text||!strstr(r.text,expected)){
        fprintf(stderr,"FAIL: %s => %s; expected %s, resolved=%d/%d\n",input,r.text?r.text:"(error)",expected,(int)r.resolved,(int)resolved);abort();
    }
    md_chat_reply_free(&r);cases++;
}
int main(void){
    MdChatConfig config={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL};
    MdChat *c=md_chat_open(&config);assert(c);
    check(c,"日本の首都は何？","東京",true);
    check(c,"What is the capital of France?","Paris",true);
    check(c,"地球とは何？","第3惑星",true);
    check(c,"水とは何？","化合物",true);
    check(c,"その成分は？","H₂O",true);
    check(c,"犬は動物の一種ですか？","脊椎動物",true);
    check(c,"犬は植物の一種ですか？","根拠がありません",false);
    check(c,"発電機と電動機の違いは？","出力: 異なる",true);
    check(c,"3*(4+5)","27",true);
    check(c,"-2^2","-4",true);
    check(c,"2^3^2","512",true);
    check(c,"200の15%は何？","30",true);
    check(c,"3kmは何m？","3000 m",true);
    check(c,"1/0","根拠がありません",false);
    check(c,"覚えて: 私の好きな色は青","記憶しました",true);
    check(c,"私の好きな色は何？","青",true);
    check(c,"覚えて: 私の好きな色は赤","記憶しました",true);
    check(c,"私の好きな色は何？","競合",false);
    check(c,"忘れて: 私の好きな色","2",true);
    check(c,"私の好きな色は何？","根拠がありません",false);
    check(c,"未知の概念XQZとは何？","根拠がありません",false);
    check(c,"さっき何を聞いた？","未知の概念XQZ",true);
    check(c,"要約: 犬は動物です。犬は走ります。猫は眠ります。鳥が飛びます。","犬は動物です。",true);
    check(c,"検索: 電動機","内蔵知識の関連項目",true);
    check(c,"ありがとうございます","どういたしまして",true);
    check(c,"日本とフランスの首都は何？","パリ",true);
    check(c,"発電機の入力と出力を教えて","電気エネルギー",true);
    check(c,"日本の首都とフランスの首都を教えて","パリ",true);
    check(c,"後者は？","フランスの首都",true);
    check(c,"その首都は？","パリ",true);
    check(c,"前者の首都は？","東京",true);
    check(c,"両者の首都は？","パリ",true);
    check(c,"その首都は？","一意に解釈できません",false);
    check(c,"日本と未知国Qの首都は？","未知国Q",false);
    check(c,"日本の人口は何？","根拠がありません",false);
    check(c,"日本の首都は大阪ですか？","一致しません",true);
    check(c,"日本の首都は東京ではないですか？","否定の提示とは一致しません",true);
    check(c,"首都がパリの国は？","フランス",true);
    check(c,"What are the input and output of the generator?","electrical energy",true);
    check(c,"Is the capital of France Paris?","Yes.",true);
    check(c,"Which country has Paris as its capital?","France",true);
    check(c,"日本とフランスの首都、表で答えて","| 日本 | 首都 | 東京 |",true);
    check(c,"前提: すべてのゾルはミルである。すべてのミルはラルである。個体Xはゾルである。個体Xはラルですか？","結論が成立",true);
    check(c,"同じ前提で、個体Xはミルですか？","結論が成立",true);
    check(c,"この前提で、個体Xはネフですか？","結論を導けません",false);
    check(c,"前提: どのゾルもミルではない。個体Xはゾルである。個体Xはミルですか？","結論の否定が成立",true);
    check(c,"前提: どのゾルもミルではない。すべてのゾルはミルである。個体Xはゾルである。個体Xはミルですか？","前提が競合",false);
    check(c,"前提: すべてのゾルはミルである。個体Xはミルである。個体Xはゾルですか？","結論を導けません",false);
    check(c,"All cats are mammals. All mammals are animals. Felix is a cat. Is Felix an animal?","proposition follows",true);
    check(c,"No glims are morps. Sam is a glim. Is Sam a morp?","entail the negation",true);
    check(c,"資料: 物品Aの色は紫です。物品Aの重さは12kgです。質問: 物品Aの色と重さは何？","12kg",true);
    check(c,"資料: 日本の首都は架空市です。質問: 日本の首都は？","架空市",true);
    check(c,"日本の首都は？","東京",true);
    check(c,"資料: 部品Zの色は赤です。部品Zの色は青です。質問: 部品Zの色は？","競合",false);
    check(c,"資料: 部品Zの色は赤です。質問: 部品Zの重さは？","根拠がありません",false);
    check(c,"資料: 部品Zの色は赤ではない。部品Zの色は赤です。質問: 部品Zの色は？","確定は保留",false);
    check(c,"Text: Rhea's color is cyan. Rhea's mass is 15 kg. Question: What is the color and mass of Rhea?","15 kg",true);
    check(c,"英訳: 日本の首都は何？","What is the capital of Japan?",true);
    check(c,"和訳: What is the capital of France?","フランスの首都は何ですか？",true);
    check(c,"英訳: 未知固有名称Qの属性は何？","語彙または質問文構造が不足",false);
    check(c,"日本の首都は？ 3+4は何？","7",true);
    check(c,"さっき何を聞いた？","日本の首都は？ 3+4は何？",true);
    /* Metamorphic inputs with fresh symbols, not fixed world-knowledge answers. */
    for(int i=0;i<16;i++){
        char q[512],target[40],expected[40];
        snprintf(target,sizeof(target),"実体%d",i);snprintf(expected,sizeof(expected),"値%d",i*17+9);
        snprintf(q,sizeof(q),"資料: %sの属性は%sです。質問: %sの属性は何？",target,expected,target);
        check(c,q,expected,true);
        snprintf(q,sizeof(q),"前提: すべての類%dは級%dである。個体%dは類%dである。個体%dは級%dですか？",i,i,i,i,i,i);
        check(c,q,"結論が成立",true);
    }
    /* Compositional event reading, inverse roles, temporal and local scope. */
    check(c,"太郎は花子に本を渡した。花子は誰から本を受け取った？","太郎",true);
    check(c,"花子は何を受け取った？","本",true);
    check(c,"昨日、佐藤は東京から大阪へ移動した。佐藤はどこへ移動した？","大阪",true);
    check(c,"佐藤はどこから移動した？","東京",true);
    check(c,"佐藤はいつ移動した？","昨日",true);
    check(c,"美咲は駅でりんごを買った。美咲はどこで買った？","駅",true);
    check(c,"Alice gave Bob a book. What did Alice give Bob?","book",true);
    check(c,"Who gave the book to Bob?","Alice",true);
    check(c,"What did Bob receive from Alice?","book",true);
    check(c,"Ken went to Osaka yesterday. When did Ken go to Osaka?","yesterday",true);
    check(c,"英訳: 太郎は本を買った。","bought a book",true);
    check(c,"発電機を詳しく説明して","電磁誘導",true);
    check(c,"メールを書いて: 宛先は山田。目的は会議日程。理由は設備点検。お願いは来週への変更。","来週への変更",true);
    check(c,"Write an email asking Alice to reschedule the meeting.","Could you reschedule the meeting?",true);
    check(c,"報告文にして: 経緯は点検。結果は異常なし。次の対応は復旧。","異常なし",true);
    check(c,"メールを書いて","内容や目的",false);
    for(int i=0;i<12;i++){
        char q[512],expected[40];snprintf(expected,sizeof(expected),"人物A%d",i+70);
        snprintf(q,sizeof(q),"%sは人物B%dに本を渡した。人物B%dは誰から本を受け取った？",expected,i+70,i+70);
        check(c,q,expected,true);
    }
    /* Separate artifact requests from quoted source, premises and facts. */
    check(c,"Write an article about the generator in bullet points.","electrical energy",true);
    check(c,"発電機について記事を書いて","電磁誘導",true);
    check(c,"Could you write an overview of the generator?","electrical energy",true);
    check(c,"Write an article about the unknown concept Q with generator notes.","specific topic",false);
    check(c,"Generate a summary of the following passage: Dogs can run. Cats can sleep. Birds fly. Dogs are animals.","Dogs can run.",true);
    check(c,"Rewrite the following: Alice gave Bob a book. Bob bought an apple.","Alice gave Bob a book",true);
    check(c,"Write a story about a dragon.","cannot yet generate",false);
    check(c,"Write an overview of the generator in exactly 400 words.","output constraints",false);
    check(c,"What’s the capital of France?","Paris",true);
    md_chat_close(c);
    const char *memory="minidora-test-memory.tsv";remove(memory);config.memory_path=memory;
    c=md_chat_open(&config);assert(c);check(c,"覚えて: 私の名前はテスト","記憶しました",true);md_chat_close(c);
    c=md_chat_open(&config);assert(c);check(c,"私の名前は何？","テスト",true);check(c,"忘れて: 私の名前","1",true);md_chat_close(c);
    c=md_chat_open(&config);assert(c);check(c,"私の名前は何？","根拠がありません",false);md_chat_close(c);remove(memory);
    SearchResults r={0};
    assert(web_parse_response("{\"query\":{\"search\":[{\"title\":\"\\u6c34\",\"snippet\":\"<b>水</b> &amp; 氷\",\"pageid\":42}]}}",true,false,&r));
    assert(r.count==1&&!strcmp(r.hits[0].title,"水")&&!strcmp(r.hits[0].snippet,"水 & 氷")&&!strcmp(r.hits[0].url,"https://ja.wikipedia.org/?curid=42"));search_results_free(&r);
    assert(web_parse_response("{\"results\":[{\"title\":\"A\",\"url\":\"https://example.org/a\",\"content\":\"B\"}]}",false,true,&r));
    assert(r.count==1&&!strcmp(r.hits[0].snippet,"B"));search_results_free(&r);
    printf("Chat E2E: %d dialogue turns passed; 2 search response formats passed.\n",cases);
    return 0;
}
