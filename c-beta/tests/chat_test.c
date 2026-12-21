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
