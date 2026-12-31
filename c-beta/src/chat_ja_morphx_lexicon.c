/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_morphx_private.h"

/* 表面の漢字列ではなく、辞書形・活用系列・格要求を登録する。
   自他・動作の授受方向は別座標。同じ意味だと確認できない語を
   文字列の類似から統合しない。 */
#define T MX_TRANS
#define I MX_INTRANS
#define D MX_TO
#define F MX_FROM
#define P MX_PATH
#define C MX_COMITATIVE
#define S MX_STATIC
#define N MX_NO_PASSIVE
#define L(w,c,f) {w,c,f,NULL}
#define A(w,c,f,p) {w,c,f,p}
#define U(w,f) L(w "する",MX_SURU,f)
static const MxLex lexicon[]={
    L("買う",MX_GU,T|F),L("言う",MX_GU,T|D),L("請う",MX_GU,T|D),L("売る",MX_GRU,T|D),L("使う",MX_GU,T),L("扱う",MX_GU,T),
    L("洗う",MX_GU,T),L("払う",MX_GU,T|D),L("拾う",MX_GU,T|F),L("救う",MX_GU,T),
    L("追う",MX_GU,T),L("奪う",MX_GU,T|F),L("習う",MX_GU,T|F),L("学ぶ",MX_GBU,T|F),
    L("歌う",MX_GU,T),L("笑う",MX_GU,I),L("祝う",MX_GU,T),L("願う",MX_GU,T),
    L("問う",MX_GU,T|D),L("従う",MX_GU,I|D),L("向かう",MX_GU,I|D|P),L("会う",MX_GU,I|C|D),
    L("合う",MX_GU,I|C),L("違う",MX_GU,I|C),L("迷う",MX_GU,I),L("漂う",MX_GU,I|P),
    L("囲う",MX_GU,T),L("雇う",MX_GU,T),L("覆う",MX_GU,T),L("担う",MX_GU,T),
    L("補う",MX_GU,T),L("養う",MX_GU,T),L("損なう",MX_GU,T),L("揃う",MX_GU,I),
    L("書く",MX_GKU,T|D),L("描く",MX_GKU,T),L("聞く",MX_GKU,T|F|D),L("聴く",MX_GKU,T),
    L("働く",MX_GKU,I),L("開く",MX_GKU,T|I),L("置く",MX_GKU,T|D),L("引く",MX_GKU,T|F),
    L("弾く",MX_GKU,T),L("抜く",MX_GKU,T|F),L("解く",MX_GKU,T),L("焼く",MX_GKU,T),
    L("磨く",MX_GKU,T),L("拭く",MX_GKU,T),L("炊く",MX_GKU,T),L("蒔く",MX_GKU,T),
    L("撒く",MX_GKU,T),L("巻く",MX_GKU,T),L("砕く",MX_GKU,T),L("裂く",MX_GKU,T),
    L("割く",MX_GKU,T),L("築く",MX_GKU,T),L("導く",MX_GKU,T|D),L("招く",MX_GKU,T|D),
    L("省く",MX_GKU,T),L("動く",MX_GKU,I|P),L("届く",MX_GKU,I|D|F),L("着く",MX_GKU,I|D|F),
    L("続く",MX_GKU,I),L("乾く",MX_GKU,I),L("泣く",MX_GKU,I),L("鳴く",MX_GKU,I),
    L("咲く",MX_GKU,I),L("歩く",MX_GKU,I|P|D|F),L("行く",MX_IKU,I|P|D|F),L("退く",MX_GKU,I|P|F),
    L("泳ぐ",MX_GGU,I|P|D|F),L("急ぐ",MX_GGU,I|D),L("稼ぐ",MX_GGU,T),L("漕ぐ",MX_GGU,T),
    L("注ぐ",MX_GGU,T|D),L("継ぐ",MX_GGU,T|F),L("防ぐ",MX_GGU,T),L("塞ぐ",MX_GGU,T),
    L("担ぐ",MX_GGU,T),L("研ぐ",MX_GGU,T),L("仰ぐ",MX_GGU,T),L("繋ぐ",MX_GGU,T|D),
    L("話す",MX_GSU,T|D|C),L("渡す",MX_GSU,T|D),L("出す",MX_GSU,T|D|F),
    L("戻す",MX_GSU,T|D|F),L("返す",MX_GSU,T|D),L("落とす",MX_GSU,T),L("壊す",MX_GSU,T),
    L("直す",MX_GSU,T),L("治す",MX_GSU,T),L("押す",MX_GSU,T),L("探す",MX_GSU,T),
    L("示す",MX_GSU,T|D),L("隠す",MX_GSU,T),L("消す",MX_GSU,T),L("増やす",MX_GSU,T),
    L("減らす",MX_GSU,T),L("冷やす",MX_GSU,T),L("濡らす",MX_GSU,T),L("乾かす",MX_GSU,T),
    L("動かす",MX_GSU,T|D|F),L("移す",MX_GSU,T|D|F),L("外す",MX_GSU,T|F),L("足す",MX_GSU,T|D),
    L("試す",MX_GSU,T),L("許す",MX_GSU,T),L("倒す",MX_GSU,T),L("通す",MX_GSU,T|D|P),
    L("流す",MX_GSU,T|D|F),L("起こす",MX_GSU,T),L("汚す",MX_GSU,T),L("逃す",MX_GSU,T),
    L("延ばす",MX_GSU,T),L("伸ばす",MX_GSU,T),L("飛ばす",MX_GSU,T|D),L("沸かす",MX_GSU,T),
    L("燃やす",MX_GSU,T),L("蒸す",MX_GSU,T),L("干す",MX_GSU,T),L("溶かす",MX_GSU,T),
    L("過ごす",MX_GSU,T),L("暮らす",MX_GSU,I),L("勝つ",MX_GTU,I|D),L("待つ",MX_GTU,T),
    L("持つ",MX_GTU,T),L("立つ",MX_GTU,I),L("経つ",MX_GTU,I|N),L("育つ",MX_GTU,I),
    L("打つ",MX_GTU,T),L("撃つ",MX_GTU,T),L("討つ",MX_GTU,T),L("保つ",MX_GTU,T),
    L("放つ",MX_GTU,T),L("絶つ",MX_GTU,T),L("断つ",MX_GTU,T),L("死ぬ",MX_GNU,I|N),
    L("飛ぶ",MX_GBU,I|D|F|P),L("呼ぶ",MX_GBU,T|D),L("選ぶ",MX_GBU,T),L("運ぶ",MX_GBU,T|D|F|P),
    L("並ぶ",MX_GBU,I|C),L("遊ぶ",MX_GBU,I|C),L("結ぶ",MX_GBU,T|D),L("転ぶ",MX_GBU,I),
    L("喜ぶ",MX_GBU,I),L("叫ぶ",MX_GBU,I|D),L("浮かぶ",MX_GBU,I),L("沈む",MX_GMU,I),
    L("読む",MX_GMU,T),L("飲む",MX_GMU,T),L("噛む",MX_GMU,T),L("踏む",MX_GMU,T),
    L("積む",MX_GMU,T|D),L("組む",MX_GMU,T|C),L("編む",MX_GMU,T),L("包む",MX_GMU,T),
    L("刻む",MX_GMU,T),L("挟む",MX_GMU,T),L("畳む",MX_GMU,T),L("掴む",MX_GMU,T),
    L("摘む",MX_GMU,T),L("汲む",MX_GMU,T|F),L("頼む",MX_GMU,T|D),L("望む",MX_GMU,T),
    L("進む",MX_GMU,I|D|P),L("休む",MX_GMU,I),L("住む",MX_GMU,I|D),L("済む",MX_GMU,I|N),
    L("悩む",MX_GMU,I),L("苦しむ",MX_GMU,I),L("楽しむ",MX_GMU,T),L("取る",MX_GRU,T|F),
    L("撮る",MX_GRU,T),L("採る",MX_GRU,T|F),L("捕る",MX_GRU,T),L("獲る",MX_GRU,T),
    L("作る",MX_GRU,T),L("造る",MX_GRU,T),L("創る",MX_GRU,T),L("切る",MX_GRU,T),
    L("測る",MX_GRU,T),L("計る",MX_GRU,T),L("量る",MX_GRU,T),L("守る",MX_GRU,T),
    L("掘る",MX_GRU,T),L("彫る",MX_GRU,T),L("塗る",MX_GRU,T|D),L("折る",MX_GRU,T),
    L("割る",MX_GRU,T),L("剃る",MX_GRU,T),L("振る",MX_GRU,T),L("握る",MX_GRU,T),
    L("貼る",MX_GRU,T|D),L("張る",MX_GRU,T|D),L("送る",MX_GRU,T|D),L("贈る",MX_GRU,T|D),
    L("受け取る",MX_GRU,T|F),L("取り出す",MX_GSU,T|F),L("取り込む",MX_GMU,T|F),L("読み取る",MX_GRU,T|F),
    L("書き込む",MX_GMU,T|D),L("切り取る",MX_GRU,T|F),L("持ち帰る",MX_GRU,T|D),L("持ち運ぶ",MX_GBU,T|D|F),
    L("取り戻す",MX_GSU,T|F),L("乗る",MX_GRU,I|D),L("帰る",MX_GRU,I|D|F|P),L("入る",MX_GRU,I|D|F),
    L("走る",MX_GRU,I|P|D|F),L("通る",MX_GRU,I|P|D|F),L("渡る",MX_GRU,I|P|D|F),L("登る",MX_GRU,I|P|D),
    L("上る",MX_GRU,I|P|D),L("下る",MX_GRU,I|P|D),L("戻る",MX_GRU,I|D|F),L("曲がる",MX_GRU,I|P|D),
    L("座る",MX_GRU,I|D),L("止まる",MX_GRU,I|D),L("始まる",MX_GRU,I),L("終わる",MX_GRU,I),
    L("変わる",MX_GRU,I|D|F),L("決まる",MX_GRU,I),L("集まる",MX_GRU,I|D|F),L("広がる",MX_GRU,I|D),
    L("上がる",MX_GRU,I|D|F),L("下がる",MX_GRU,I|D|F),L("光る",MX_GRU,I),L("鳴る",MX_GRU,I),
    L("残る",MX_GRU,I|D),L("眠る",MX_GRU,I),L("怒る",MX_GRU,I|D),L("困る",MX_GRU,I),
    L("分かる",MX_GRU,I|S|N),L("知る",MX_GRU,T|S|N),L("要る",MX_GRU,I|S|N),L("ある",MX_GRU,I|S|N),
    L("食べる",MX_ICHIDAN,T),L("見る",MX_ICHIDAN,T),L("見せる",MX_ICHIDAN,T|D),L("調べる",MX_ICHIDAN,T),
    L("比べる",MX_ICHIDAN,T|C),L("並べる",MX_ICHIDAN,T|D),L("揃える",MX_ICHIDAN,T),L("整える",MX_ICHIDAN,T),
    L("集める",MX_ICHIDAN,T|F),L("まとめる",MX_ICHIDAN,T),L("教える",MX_ICHIDAN,T|D),L("伝える",MX_ICHIDAN,T|D),
    L("変える",MX_ICHIDAN,T|D|F),L("替える",MX_ICHIDAN,T|D|F),L("換える",MX_ICHIDAN,T|D|F),L("決める",MX_ICHIDAN,T),
    L("止める",MX_ICHIDAN,T),L("始める",MX_ICHIDAN,T),L("終える",MX_ICHIDAN,T),L("閉める",MX_ICHIDAN,T),
    L("開ける",MX_ICHIDAN,T),L("付ける",MX_ICHIDAN,T|D),L("掛ける",MX_ICHIDAN,T|D),L("入れる",MX_ICHIDAN,T|D),
    L("出る",MX_ICHIDAN,I|D|F|P),L("上げる",MX_ICHIDAN,T|D),L("下げる",MX_ICHIDAN,T|D),L("曲げる",MX_ICHIDAN,T),
    L("折れる",MX_ICHIDAN,I),L("割れる",MX_ICHIDAN,I),L("壊れる",MX_ICHIDAN,I),L("崩れる",MX_ICHIDAN,I),
    L("離れる",MX_ICHIDAN,I|F),L("遅れる",MX_ICHIDAN,I|D),L("濡れる",MX_ICHIDAN,I),L("漏れる",MX_ICHIDAN,I|F),
    L("消える",MX_ICHIDAN,I),L("見える",MX_ICHIDAN,I|S|N),L("聞こえる",MX_ICHIDAN,I|S|N),L("生まれる",MX_ICHIDAN,I),
    L("起きる",MX_ICHIDAN,I),L("降りる",MX_ICHIDAN,I|F|D),L("落ちる",MX_ICHIDAN,I|D|F),L("過ぎる",MX_ICHIDAN,I|P),
    L("逃げる",MX_ICHIDAN,I|D|F),L("寝る",MX_ICHIDAN,I),L("冷える",MX_ICHIDAN,I),L("燃える",MX_ICHIDAN,I),
    L("溶ける",MX_ICHIDAN,I),L("伸びる",MX_ICHIDAN,I),L("縮める",MX_ICHIDAN,T),L("縮む",MX_GMU,I),
    L("温める",MX_ICHIDAN,T),L("冷める",MX_ICHIDAN,I),L("覚える",MX_ICHIDAN,T),L("忘れる",MX_ICHIDAN,T),
    L("求める",MX_ICHIDAN,T|F),L("認める",MX_ICHIDAN,T),L("褒める",MX_ICHIDAN,T),L("責める",MX_ICHIDAN,T),
    L("助ける",MX_ICHIDAN,T),L("支える",MX_ICHIDAN,T),L("育てる",MX_ICHIDAN,T),L("考える",MX_ICHIDAN,T),
    L("数える",MX_ICHIDAN,T),L("混ぜる",MX_ICHIDAN,T|C),L("分ける",MX_ICHIDAN,T|D),L("重ねる",MX_ICHIDAN,T),
    L("取り付ける",MX_ICHIDAN,T|D),L("取り外す",MX_GSU,T|F),L("組み立てる",MX_ICHIDAN,T),L("片付ける",MX_ICHIDAN,T),
    L("見つける",MX_ICHIDAN,T),L("見つかる",MX_GRU,I),L("受け入れる",MX_ICHIDAN,T|F),L("乗り換える",MX_ICHIDAN,I|D|F),
    L("いる",MX_ICHIDAN,I|S|N),L("来る",MX_KURU,I|D|F|P),
    A("借りる",MX_ICHIDAN,T|F|MX_RECEIVE,"貸借"),
    A("あげる",MX_ICHIDAN,T|D|MX_GIVE,"授受"),A("くれる",MX_ICHIDAN,T|D|MX_GIVE,"授受"),A("もらう",MX_GU,T|F|MX_RECEIVE,"授受"),
    A("貸す",MX_GSU,T|D|MX_GIVE,"貸借"),
    U("検査",T),U("点検",T),U("確認",T),U("測定",T),U("計測",T),U("計量",T),U("計算",T),U("推定",T),
    U("観測",T),U("観察",T),U("監視",T),U("監査",T),U("評価",T),U("審査",T),U("分析",T),U("解析",T),
    U("調査",T),U("研究",T),U("実験",T),U("検証",T),U("試験",T),U("比較",T|C),U("照合",T|C),U("判定",T),
    U("判断",T),U("認定",T),U("認証",T),U("証明",T),U("選定",T),U("選択",T),U("抽出",T|F),U("分類",T),
    U("整理",T),U("整頓",T),U("記録",T),U("登録",T|D),U("保存",T|D),U("削除",T|F),U("消去",T|F),U("追加",T|D),
    U("挿入",T|D),U("入力",T|D),U("出力",T|D),U("転送",T|D|F),U("送信",T|D),U("受信",T|F),U("通信",I|C),U("接続",T|D),
    U("切断",T|F),U("分離",T|F),U("結合",T|C),U("合成",T|F),U("統合",T|C),U("分割",T),U("変換",T|D|F),U("圧縮",T),
    U("展開",T),U("構築",T),U("設計",T),U("開発",T),U("実装",T),U("製作",T),U("制作",T),U("製造",T),
    U("分解",T),U("締結",T),U("締付",T),U("緩衝",T),U("配線",T),U("配管",T),U("断熱",T),U("絶縁",T),U("接地",T),U("通電",T|I),U("試運転",T),U("研磨",T),U("切削",T),U("穿孔",T),U("切開",T),U("封止",T),U("封入",T|D),U("梱包",T),U("開封",T),U("解凍",T),U("冷凍",T),U("濾過",T),U("ろ過",T),U("蒸留",T),U("中和",T),U("撹拌",T),U("攪拌",T),U("混合",T),U("混入",T|D),U("添加",T|D),U("希釈",T),U("濃縮",T),U("精製",T),U("加工",T),U("成形",T),U("組立",T),U("溶接",T),U("接着",T|D),U("固定",T|D),U("交換",T|C),U("修理",T),
    U("修復",T),U("修正",T),U("更新",T),U("変更",T|D),U("改良",T),U("改善",T),U("調整",T),U("補正",T),
    U("校正",T),U("清掃",T),U("洗浄",T),U("乾燥",T|I),U("加熱",T),U("冷却",T),U("加圧",T),U("減圧",T),
    U("注入",T|D),U("排出",T|F),U("充填",T|D),U("供給",T|D),U("回収",T|F),U("収集",T|F),U("吸収",T|F),U("放出",T|F),
    U("移動",T|I|D|F|P),U("運搬",T|D|F),U("輸送",T|D|F),U("搬入",T|D),U("搬出",T|F),U("配送",T|D),U("配達",T|D),U("運送",T|D|F),
    U("到着",I|D|F),U("出発",I|D|F),U("通過",I|P),U("経由",I|P),U("進入",I|D|F),U("退出",I|F),U("帰還",I|D|F),U("帰宅",I|D),
    U("上昇",I|D|F),U("下降",I|D|F),U("旋回",I|P),U("停止",I|T),U("始動",I|T),U("起動",I|T),U("稼働",I),U("運転",I|T),
    U("作動",I|T),U("動作",I),U("制御",T),U("操作",T),U("管理",T),U("監督",T),U("維持",T),U("保守",T),
    U("保管",T|D),U("保護",T),U("防止",T),U("予防",T),U("抑制",T),U("解除",T),U("解放",T),U("制限",T),
    U("実行",T),U("実施",T),U("遂行",T),U("達成",T),U("完了",T|I),U("開始",T|I),U("終了",T|I),U("中止",T|I),
    U("再開",T|I),U("延期",T),U("延長",T),U("継続",T|I),U("準備",T),U("計画",T),U("手配",T),U("予約",T),
    U("購入",T|F),U("販売",T|D),U("注文",T|D),U("契約",T|C),U("支払",T|D),U("決済",T),U("請求",T|D),U("寄付",T|D),
    U("申請",T|D),U("提出",T|D),U("申告",T|D),U("報告",T|D),U("連絡",I|D),U("通知",T|D),U("伝達",T|D),U("説明",T|D),
    U("紹介",T|D),U("提案",T|D),U("推薦",T|D),U("依頼",T|D),U("要請",T|D),U("指示",T|D),U("命令",T|D),U("助言",T|D),
    U("相談",I|C|D),U("協議",I|C),U("交渉",I|C),U("議論",T|C),U("討議",T|C),U("質問",T|D),U("回答",T|D),U("返答",T|D),
    U("承認",T),U("許可",T),U("拒否",T),U("否認",T),U("同意",I|D),U("反対",I|D),U("支持",T),U("賛成",I|D),
    U("教育",T),U("指導",T),U("訓練",T),U("練習",T),U("学習",T),U("復習",T),U("予習",T),U("読書",I),
    U("演奏",T),U("演技",I),U("発表",T|D),U("展示",T|D),U("出版",T),U("印刷",T),U("撮影",T),U("録音",T),
    U("録画",T),U("編集",T),U("執筆",T),U("翻訳",T|D|F),U("通訳",T),U("引用",T|F),U("参照",T),U("検索",T),
    U("発見",T),U("発明",T),U("発掘",T),U("採取",T|F),U("採掘",T|F),U("採用",T),U("採決",T),U("投票",I|D),
    U("参加",I|D),U("出席",I|D),U("欠席",I|D),U("入学",I|D),U("卒業",I|F),U("入社",I|D),U("退社",I|F),U("就職",I|D),
    U("転職",I|D|F),U("入院",I|D),U("退院",I|F),U("診察",T),U("診断",T),U("治療",T),U("処置",T),U("介護",T),
    U("看護",T),U("救助",T),U("救援",T),U("支援",T),U("援助",T),U("協力",I|C),U("共同",I|C),U("連携",I|C),
    U("成長",I),U("発生",I),U("発芽",I),U("繁殖",I),U("成熟",I),U("増加",I),U("減少",I),U("変形",I),
    U("反応",I|D),U("反射",T|I),U("屈折",I),U("拡散",I),U("蒸発",I),U("凝固",I),U("融解",I),U("沸騰",I),
    U("昇華",I),U("凝縮",I),U("膨張",I),U("収縮",I),U("崩壊",I),U("腐敗",I),U("発酵",I),U("燃焼",I),
    U("酸化",T|I),U("還元",T|I),U("振動",I),U("回転",T|I),U("点灯",T|I),U("消灯",T|I),U("充電",T),U("放電",I|T),
    U("発電",I|T),U("節電",I),U("節約",T),U("消費",T),U("浪費",T),U("利用",T),U("使用",T),U("活用",T),
    U("適用",T|D),U("推進",T),U("促進",T),U("拡張",T),U("拡大",T|I),U("縮小",T|I),U("確保",T),U("確立",T),
    U("構成",T),U("形成",T),U("生成",T),U("作成",T),U("完成",T|I),U("完結",I|T),U("成功",I),U("失敗",I),
    U("記憶",T),U("保持",T),U("忘却",T),U("認識",T),U("理解",T),U("把握",T),U("解決",T),
    U("整理整頓",T),U("最適化",T),U("正規化",T),U("初期化",T),U("暗号化",T),U("復号",T),U("符号化",T),U("復元",T),
    U("複製",T),U("同期",T|C),U("共有",T|C),U("配布",T|D),U("公開",T|D),U("非公開",T),U("収録",T),U("配信",T|D)
};
#undef L
#undef A
#undef U
#undef T
#undef I
#undef D
#undef F
#undef P
#undef C
#undef S
#undef N
const MxLex *mx_lexicon(size_t*n){if(n)*n=sizeof lexicon/sizeof *lexicon;return lexicon;}
const char *mx_predicate(const MxMorph*m){return m->lex->canonical?m->lex->canonical:m->lex->lemma;}
