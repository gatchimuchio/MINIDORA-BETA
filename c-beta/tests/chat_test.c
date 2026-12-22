/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
#include "../src/chat_plan.h"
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
    MdChatConfig config={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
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
    check(c,"Write a story about a dragon.","dragon",true);
    check(c,"Write an overview of the generator in exactly 400 words.","constraints not fully satisfied",false);
    check(c,"What’s the capital of France?","Paris",true);
    /* General rule application, multi-variable joins, explicit negation,
       query projection, scope isolation, dynamic predicates. */
    check(c,"Premises: Alice owns Box. Box is a fragile object. If X owns Y and Y is a fragile object, then X checks Y. Does Alice check Box?","Alice checks Box.",true);
    check(c,"Under the same premises, Who checks Box?","Alice",true);
    check(c,"Under the same premises, Does Alice check Crate?","Lack of proof",false);
    check(c,"Premises: Rhea owns Box. Box is a fragile object. If someone owns something and that thing is a fragile object, then that person checks that object.","retained",true);
    check(c,"Under the same premises, Does Rhea check Box?","Rhea checks Box.",true);
    check(c,"Under the same premises, Does Alice check Box?","Lack of proof",false);
    check(c,"Alice owns Box. Box is a fragile object. If X owns Y and Y is a fragile object, then X checks Y. Does Alice check Box?","Alice checks Box.",true);
    check(c,"前提: 太郎は花子の親である。花子は健の親である。もしXはYの親であるかつYはZの親であるなら、XはZの祖父母である。太郎は健の祖父母ですか？","太郎は健の祖父母である",true);
    check(c,"Premises: Key is inside Bag. Bag is inside Room. Is Key inside Room?","Key is inside Room.",true);
    check(c,"Under the same premises, Where is Key?","Room",true);
    check(c,"Under the same premises, Is Room inside Key?","Lack of proof",false);
    check(c,"前提: 鍵は箱の中にある。箱は棚の中にある。鍵は棚の中にありますか？","鍵は棚の中にある",true);
    check(c,"Premises: A is the owner of B. B is the owner of C. Is A the owner of C?","Lack of proof",false);
    check(c,"Premises: Alpha is the guardian of Beta. Alpha is not the guardian of Beta. Is Alpha the guardian of Beta?","premises conflict",false);
    check(c,"Under the same premises, Who is the guardian of Beta?","conflicting",false);
    check(c,"Premises: Alpha is not the guardian of Beta. Is Alpha the guardian of Beta?","Alpha is not the guardian of Beta.",true);
    check(c,"Premises: A owns B. If X owns Y, then Z checks Y. Does A check B?","could not bind",false);
    check(c,"Premises: A owns B. If X owns Y or X checks Y, then X repairs Y. Does A repair B?","could not bind",false);
    check(c,"Premises: A owns B. C is a fragile object. If X owns Y and Y is a fragile object, then X checks Y. Does A check B?","Lack of proof",false);
    for(int i=0;i<16;i++){
        char q[1024],expect[128];
        snprintf(q,sizeof(q),"Premises: Entity%d is the relation%d of Entity%d. Entity%d is the relation%d of Entity%d. If X is the relation%d of Y and Y is the relation%d of Z, then X is the result%d of Z. Is Entity%d the result%d of Entity%d?",i*3,i,i*3+1,i*3+1,i,i*3+2,i,i,i,i*3,i,i*3+2);
        snprintf(expect,sizeof(expect),"Entity%d is the result%d of Entity%d.",i*3,i,i*3+2);
        check(c,q,expect,true);
    }
    check(c,"Write a story about a girl named Lily who wants to repair a clock.","Lily repaired",true);
    check(c,"Write a story about a traveler who wants to deliver a letter to Mira.","delivered",true);
    check(c,"Write a short story about a student who wants to learn pottery.","learned",true);
    check(c,"Write a story about a fox who wants to explore a forest.","recorded",true);
    check(c,"Write a story about a keeper who wants to protect a vase.","protected",true);
    check(c,"ドラゴンが古い鍵を探す物語を書いて","古い鍵",true);
    check(c,"Write a story about a dragon in exactly 500 words.","constraints not fully satisfied",false);
    /* Independent state planner with novel state masks, not narrative-specific. */
    MdPlanAction actions[]={{1,0,2,0,41},{2,0,4,1,42},{4,0,8,2,43}};MdPlanPath path={0};
    assert(plan_solve(1,8,1,actions,3,&path)&&path.found&&path.count==3);
    assert(path.actions[0]==41&&path.actions[2]==43&&path.states[3]==12);
    assert(plan_solve(0,8,0,actions,3,&path)&&!path.found&&!path.exhausted);
    /* Independent output contract: content first, formatting second and
       separate actual judgment of constraints. */
    check(c,"Write a story about an owl. Use exactly two paragraphs.","owl",true);
    check(c,"Write a short story about a dragon in exactly 3 sentences.","dragon",true);
    check(c,"Write a short story about a dragon in exactly 7 sentences.","constraints not fully satisfied",false);
    check(c,"What is the capital of France? Respond in JSON.","\"answer\"",true);
    check(c,"What is the capital of France? End with \"Done.\".","Done.",true);
    check(c,"What is the capital of France? Include the word \"Saturn\".","constraints not fully satisfied",false);
    check(c,"Write a story about an owl. Use exactly 2 paragraphs. Use exactly 3 paragraphs.","contradictory",false);
    check(c,"What is the capital of France? Use exactly 0 words.","constraints not fully satisfied",false);
    check(c,"What is the capital of France? Respond in JSON. Do not use any commas.","\"answer\"",true);
    check(c,"さっき何を聞いた？","Respond in JSON. Do not use any commas.",true);
    /* Open-vocabulary dialogue: the response derives from the speaker's
       relations and discourse acts, not a list of known conversation topics. */
    check(c,"効率より安全が大事だ。意味わかる？","効率よりも安全を優先",true);
    check(c,"そうそう","了解",true);
    check(c,"だから確認を省かない","効率より安全が大事だ",true);
    check(c,"なぜ？","確認を省かない」の理由は「効率より安全が大事だ",true);
    check(c,"違う","訂正内容を勝手に推定せず",false);
    check(c,"意味わかる？","対象をもう少し",false);
    check(c,"知識は目的ではなく手段だ","知識について、目的ではなく手段",true);
    check(c,"それだけでいい","知識は目的ではなく手段という意味に限定",true);
    check(c,"今日仕事で疲れた","疲れた",true);
    check(c,"私は古い地図が好きだ","古い地図がお好き",true);
    check(c,"妹は石の標本が好きだ","妹は石の標本が好き",true);
    check(c,"海辺を歩きたい","海辺を歩きたい",true);
    check(c,"港が閉まったので、遠回りした","港が閉まった」を理由として「遠回りした",true);
    check(c,"でも景色は良かった","景色は良かった",true);
    check(c,"もし風が強いなら、帆を畳む","条件",true);
    check(c,"風が強い","条件文からは「帆を畳む」が導かれます",true);
    check(c,"もし雨が降るなら、屋根を閉める","屋根を閉める",true);
    check(c,"もし屋根を閉めるなら、明かりをつける","両方の前提が成立する範囲では「雨が降る」なら「明かりをつける」",true);
    check(c,"雨が降る","条件文からは「明かりをつける」が導かれます",true);
    check(c,"路面が濡れたので、速度を落とした。速度を落としたので、到着が遅れた。","理由の連鎖は「路面が濡れた」から「速度を落とした」、そして「到着が遅れた」",true);
    check(c,"I missed the last train because the schedule changed.","the schedule changed",true);
    check(c,"Why?","reason stated earlier for \"I missed the last train\" was \"the schedule changed\"",true);
    check(c,"I am tired today.","That sounds difficult",true);
    check(c,"I like reading old maps.","You enjoy reading old maps",true);
    check(c,"My sister is tired.","You mentioned \"My sister is tired\"",true);
    check(c,"I prefer clean interfaces to flashy decoration.","clean interfaces ahead of flashy decoration",true);
    check(c,"If Sensor Q is warm, Valve R is closed.","If Sensor Q is warm",true);
    check(c,"Sensor Q is warm.","Your premise therefore yields Valve R is closed",true);
    check(c,"I think we need reusable interfaces.","we need reusable interfaces",true);
    check(c,"Why?","did not specify a reason",false);
    check(c,"日本の首都は何？","東京",true);
    check(c,"意味わかる？","対象をもう少し",false);
    check(c,"対話文章生成だけでいい","必要なのは「対話文章生成」だけ",true);
    check(c,"それだけでいい","対話文章生成」だけに限定",true);
    check(c,"違う、速度より精度が重要だ","訂正を受け取りました",true);
    check(c,"暑いから窓を開けた","暑い」を理由として「窓を開けた",true);
    check(c,"I only need a text response.","only a text response",true);
    check(c,"The goal is not publicity but reliability.","publicity and reliability in the context of The goal",true);
    /* Multi-proposition context, conversational particles, speech acts and
       deictic reference all use the same public turn API. */
    check(c,"観測は評価と同じではない。観測は事実であって、評価は判断だと思う。","観測と評価を同一視しない",true);
    check(c,"意味わかる？","観測と評価を同一視しない",true);
    check(c,"そう。それだけでいいんだよ。","発言の範囲に限定",true);
    check(c,"それこそが本質だろ","先ほどの「観測は事実",true);
    check(c,"つまり前提を保つことが大事","話の中心は「前提を保つことが大事」",true);
    check(c,"では何を優先すべきだと思う？","優先すべきなのは「前提を保つこと」",true);
    check(c,"坂を登ったら入口が閉まっていた。","「坂を登った」の後に「入口が閉まっていた」",true);
    check(c,"まあ仕方がないよね","そう受け止めている",true);
    check(c,"もし水が溢れたら、流入を止める","条件",true);
    check(c,"水が溢れた","条件文からは「流入を止める」が導かれます",true);
    check(c,"雲が広がっているのに影は濃い","影は濃い",true);
    check(c,"ちょっと聞いてほしいんだけど","どうぞ、話を聞きます",true);
    check(c,"無意味な確認を繰り返す必要はない","を必須とはしない",true);
    check(c,"もういいよ","この話はここまで",true);
    check(c,"意味わかる？","対象をもう少し",false);
    check(c,"It should explain the actual design, not list features.","explain the actual design, not to list features",true);
    check(c,"In other words the design matters.","the design matters",true);
    check(c,"That is the priority.","design matters",true);
    check(c,"Let us talk about something else.","next",true);
    check(c,"What do you think?","need the point",false);
    for(int i=0;i<12;i++){
        char q[256],expect[128];
        snprintf(q,sizeof(q),"資材Q%dより部品Z%dが重要だ",i,i+13);
        snprintf(expect,sizeof(expect),"資材Q%dよりも部品Z%dを優先",i,i+13);
        check(c,q,expect,true);
        snprintf(q,sizeof(q),"If Device Q%d is active, Device Z%d is ready.",i,i+13);
        check(c,q,"proposed consequence",true);
        snprintf(q,sizeof(q),"Device Q%d is active.",i);
        snprintf(expect,sizeof(expect),"Your premise therefore yields Device Z%d is ready",i+13);
        check(c,q,expect,true);
    }
    md_chat_close(c);
    /* Discourse graph uses separated turns, factual detours, original
       premises, correction and explicit graph queries. */
    c=md_chat_open(&config);assert(c);
    check(c,"もし機器が止まるなら、代替機を使う","条件",true);
    check(c,"日本の首都は何？","東京",true);
    check(c,"もし代替機を使うなら、連絡を入れる","条件",true);
    check(c,"昨日は散歩した","散歩した",true);
    check(c,"機器が止まる","以前の条件を適用すると、「連絡を入れる」が導かれます",true);
    check(c,"機器が止まるならどうなる？","「機器が止まる」なら「連絡を入れる」が導かれます",true);
    check(c,"機器が止まると連絡を入れるはどうつながっている？","「機器が止まる」なら「連絡を入れる」が導かれます",true);
    check(c,"これまでの話から何が言える？","「機器が止まる」なら「連絡を入れる」が導かれます",true);
    check(c,"もういいよ","ここまで",true);
    check(c,"これまでの話から何が言える？","特定できません",false);
    check(c,"路面が凍ったので、速度を落とした","路面が凍った",true);
    check(c,"今日は晴れた","今日は晴れた",true);
    check(c,"速度を落としたので、到着が遅れた","到着が遅れた",true);
    check(c,"到着が遅れたのはなぜ？","「路面が凍った」から「到着が遅れた」に至る",true);
    check(c,"なぜ到着が遅れたの？","「路面が凍った」から「到着が遅れた」に至る",true);
    check(c,"これまでの話で到着が遅れたの理由は？","速度を落とした",true);
    check(c,"試験体は青だ","試験体は青だ",true);
    check(c,"試験体は青ではない","肯否が異なります",false);
    check(c,"この話で矛盾はある？","肯定と否定の両方",true);
    check(c,"違う、試験体は青だ","訂正を受け取りました",true);
    check(c,"この話で矛盾はある？","競合は見つかりません",true);
    check(c,"もういいよ","ここまで",true);
    check(c,"価格より納期が重要だ","納期を優先",true);
    check(c,"納期より品質が重要だ","品質を優先",true);
    check(c,"これまでの話で何を優先すべき？","「品質」が上位",true);
    check(c,"品質より価格が重要だ","価格を優先",true);
    check(c,"この話で矛盾はある？","優先関係に循環",true);
    check(c,"もういいよ","ここまで",true);
    check(c,"The valve was closed because pressure increased.","pressure increased",true);
    check(c,"Why was the valve closed?","pressure increased",true);
    check(c,"If Unit Q is active, Unit R is ready.","proposed consequence",true);
    check(c,"What is the capital of France?","Paris",true);
    check(c,"If Unit R is ready, Unit Z is open.","proposed consequence",true);
    check(c,"Unit Q is active.","stated premises yield \"Unit Z is open\"",true);
    check(c,"What follows if Unit Q is active?","then \"Unit Z is open\"",true);
    check(c,"Let us talk about something else.","next",true);
    check(c,"In our discussion, what can we conclude?","does not establish",false);
    check(c,"もし箱が開いていますなら、確認する","条件",true);
    check(c,"日本の首都は？","東京",true);
    check(c,"箱が開いている","以前の条件を適用すると、「確認する」が導かれます",true);
    md_chat_close(c);
    c=md_chat_open(&config);assert(c);
    check(c,"日本の首都は東京です","内蔵知識の記述と一致",true);
    check(c,"日本の首都は大阪です","日本の首都は東京です",true);
    check(c,"The capital of France is Lyon.","The capital of France is Paris",true);
    check(c,"フランスの首都はパリだと思う。どう思う？","フランスの首都はパリ",true);
    check(c,"もういいよ","ここまで",true);
    check(c,"もし信号が出るなら、表示は青だ","条件",true);
    check(c,"日本の首都は？","東京",true);
    check(c,"もし信号が出るなら、表示は青ではない","条件",true);
    check(c,"信号が出るならどうなる？","競合する帰結",false);
    check(c,"もういいよ","ここまで",true);
    check(c,"If Box Q is open, Gate R is active.","proposed consequence",true);
    check(c,"What is the capital of France?","Paris",true);
    check(c,"If Box Q is open, Gate R is not active.","proposed consequence",true);
    check(c,"What follows if Box Q is open?","incompatible consequences",false);
    check(c,"Box Q is open.","incompatible consequences",false);
    check(c,"もういいよ","ここまで",true);
    check(c,"もし指令が出るなら、装置は稼働している","条件",true);
    check(c,"日本の首都は？","東京",true);
    check(c,"もし指令が出るなら、装置は稼働していない","条件",true);
    check(c,"指令が出る","競合する帰結",false);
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
    assert(web_parse_response("{\"batchcomplete\":true,\"query\":{\"pages\":[{\"pageid\":42,\"title\":\"ObjectQ\",\"extract\":\"ObjectQ is a synthetic material. ObjectQ's mass is 12 kg.\"}]}}",true,true,&r));
    assert(r.count==1&&strstr(r.hits[0].snippet,"ObjectQ's mass")&&!strcmp(r.hits[0].url,"https://en.wikipedia.org/?curid=42"));
    search_results_free(&r);
    assert(web_parse_response("{\"batchcomplete\":true}",true,true,&r)&&r.count==0);
    assert(!web_parse_response("{\"error\":{\"code\":\"badvalue\"}}",true,true,&r));search_results_free(&r);
    /* Network-enabled API must not export memory, arithmetic or private queries. */
    config.web_enabled=true;config.memory_path=NULL;c=md_chat_open(&config);assert(c);
    MdChatReply private_reply={0};
    assert(md_chat_turn(c,"What is my password?",&private_reply)&&private_reply.web_searches==0);md_chat_reply_free(&private_reply);
    assert(md_chat_turn(c,"3kmは何m？",&private_reply)&&private_reply.web_searches==0);md_chat_reply_free(&private_reply);
    assert(md_chat_turn(c,"覚えて: 私の名前はテスト",&private_reply)&&private_reply.web_searches==0);md_chat_reply_free(&private_reply);
    assert(md_chat_turn(c,"私の名前は何？",&private_reply)&&private_reply.web_searches==0);md_chat_reply_free(&private_reply);md_chat_close(c);
    c=md_chat_open(&config);assert(c);
    assert(md_chat_turn(c,"私の社内の計画は機密なので、まだ話せない。",&private_reply)&&private_reply.web_searches==0&&private_reply.resolved);md_chat_reply_free(&private_reply);
    assert(md_chat_turn(c,"意味わかる？",&private_reply)&&private_reply.web_searches==0&&private_reply.resolved);md_chat_reply_free(&private_reply);
    md_chat_close(c);
    c=md_chat_open(&config);assert(c);
    assert(md_chat_turn(c,"社内の試験が遅れたので、計画を変更した",&private_reply)&&private_reply.web_searches==0);md_chat_reply_free(&private_reply);
    assert(md_chat_turn(c,"計画を変更したのはなぜ？",&private_reply)&&private_reply.web_searches==0&&private_reply.resolved&&strstr(private_reply.text,"社内の試験が遅れた"));md_chat_reply_free(&private_reply);
    assert(md_chat_turn(c,"これまでの話から何が言える？",&private_reply)&&private_reply.web_searches==0);md_chat_reply_free(&private_reply);
    md_chat_close(c);
    /* Grounding reads arbitrary source relations, not question/answer pairs.
       An unrelated cause and a negated focus must not enter the result. */
    {Knowledge k={0};SearchResults source={0};GroundQuestion gq={0};GroundAnswer ga={0};
     source.count=2;
     source.hits[0]=(SearchHit){chat_dup("X"),chat_dup("https://example.org/x"),chat_dup("An unrelated gate opens because the wind blows. Material J changes color because its structure changes.")};
     source.hits[1]=(SearchHit){chat_dup("Y"),chat_dup("https://example.org/y"),chat_dup("Material J does not change color because it is stable.")};
     assert(ground_question("Why does Material J change color?",&gq)&&gq.kind==GROUND_REASON);
     assert(ground_collect(&k,&gq,&source,&ga)&&ga.count==1&&ga.complete&&strstr(ga.items[0].text,"its structure changes")&&!strstr(ga.items[0].text,"wind blows"));
     ground_answer_free(&ga);ground_question_free(&gq);
     assert(ground_question("Why do I feel tired?",&gq)&&gq.kind==GROUND_NONE);ground_question_free(&gq);
     search_results_free(&source);}
    assert(web_endpoint_valid("http://127.0.0.1:8123/search"));
    assert(!web_endpoint_valid("http://localhost:8123/search"));
    assert(!web_endpoint_valid("http://127.0.0.1.evil.example:8123/search"));
    assert(!web_endpoint_valid("https://user:password@search.example/search"));
    assert(web_parse_general_html("<div><a class=\"result__a\" href=\"//duckduckgo.com/l/?uddg=https%3A%2F%2Fexample.org%2Fpage%3Fa%3D2&amp;rut=x\">A <b>source</b></a><a class=\"result__snippet\">A public fact.</a></div><a href=\"https://example.org/other\" class=\"result__a\">Other</a><div class=\"result__snippet\">Second fact.</div>",&r));
    assert(r.count==2&&!strcmp(r.hits[0].url,"https://example.org/page?a=2")&&!strcmp(r.hits[0].title,"A source")&&!strcmp(r.hits[1].snippet,"Second fact."));search_results_free(&r);
    assert(!web_parse_general_html("<html><form id=\"challenge-form\">Please verify</form></html>",&r));
    search_results_free(&r);
    /* Retrieval semantics: source identity, independent conflict, partial
       source rejection, relevance extraction and no persistence. */
    Knowledge vocab={0};assert(kb_open(&vocab,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    SearchResults hits={0};
    hits.count=4;
    hits.hits[0]=(SearchHit){chat_dup("A"),chat_dup("https://example.org/a"),chat_dup("ObjectQ's color is amber. Unrelated text.")};
    hits.hits[1]=(SearchHit){chat_dup("B"),chat_dup("https://example.org/b"),chat_dup("ObjectQ's color is cyan.")};
    hits.hits[2]=(SearchHit){chat_dup("C"),chat_dup("https://example.org/c"),chat_dup("ObjectQ's color is green? ObjectQ's color is red...")};
    hits.hits[3]=(SearchHit){chat_dup("D"),chat_dup("https://example.org/d"),chat_dup("ObjectZ's color is black. ObjectQ's mass is 12 kg.")};
    RetrievalCorpus corpus={0};assert(retrieval_corpus(&vocab,&hits,&corpus)&&corpus.documents==4);
    SemFrame f={SEM_LOOKUP,"ObjectQ","色",NULL,false};Evidence ev={0};
    /* Color aliases come from the existing standard vocabulary. */
    f.relation=(char*)kb_alias(&vocab,"relation","color");
    assert(retrieval_claims(&corpus,&f,&ev)&&ev.n==2);
    assert(!strcmp(ev.e[0].origin,"https://example.org/a")&&!strcmp(ev.e[1].value,"cyan"));
    MdDecisionSession ds={0};MdDecisionResult dr={0};
    MdDecisionQuery rq={"ObjectQ",f.relation,"retrieved fixture","current",ev.e,ev.n};
    assert(md_decide(&ds,&rq,1,&dr)==MD_OK&&!dr.closed&&dr.items[0].kind==MD_DECISION_CONFLICT);
    md_decision_result_free(&dr);md_decision_session_free(&ds);evidence_free(&ev);
    f.relation=(char*)kb_alias(&vocab,"relation","mass");
    assert(retrieval_claims(&corpus,&f,&ev)&&ev.n==1&&strstr(ev.e[0].value,"12 kg"));
    evidence_free(&ev);
    assert(retrieval_excerpt(&vocab,&hits.hits[3],"What is the mass of ObjectQ?",&ev)&&ev.n==1&&strstr(ev.e[0].value,"12 kg"));
    evidence_free(&ev);retrieval_free(&corpus);search_results_free(&hits);
    hits.count=3;
    hits.hits[0]=(SearchHit){chat_dup("PlaceQ"),chat_dup("https://example.org/place"),chat_dup("PlaceQ is the capital and largest city of RegionZ.")};
    hits.hits[1]=(SearchHit){chat_dup("都市Q"),chat_dup("https://example.org/ja"),chat_dup("都市Q（別称: Q）は、地域Zの首都。")};
    hits.hits[2]=(SearchHit){chat_dup("PlaceR"),chat_dup("https://example.org/neg"),chat_dup("PlaceR is not the capital of RegionZ.")};
    assert(retrieval_corpus(&vocab,&hits,&corpus));
    f=(SemFrame){SEM_LOOKUP,"RegionZ","capital",NULL,false};
    assert(retrieval_claims(&corpus,&f,&ev)&&ev.n==1&&!strcmp(ev.e[0].value,"PlaceQ"));
    evidence_free(&ev);f.subject="地域Z";
    assert(retrieval_claims(&corpus,&f,&ev)&&ev.n==1&&!strcmp(ev.e[0].value,"都市Q"));
    evidence_free(&ev);retrieval_free(&corpus);search_results_free(&hits);kb_close(&vocab);
    printf("Chat E2E: %d dialogue turns passed; 4 search response formats, endpoint boundaries and private-query routing passed.\n",cases);
    return 0;
}
