#include "surface.h"
#include "../common/choice.h"
#include "../core/actor_memory.h"
#include "web.h"
#include "web_catalog.h"
#include "../core/web_query.h"
#include "quantity.h"
#include "../core/language.h"
#include "../core/lexicon.h"
#include "../core/senses.h"

#include <stdlib.h>
#include <string.h>

typedef enum {
    END, UNKNOWN, NAME, NUMBER, QUOTE, PLUS, MINUS, STAR,
    ADD, SUBTRACT, MULTIPLY, PRODUCT, SIGN_PLUS, SIGN_MINUS,
    AND, TO, FROM, BY, OBJECT, TOPIC, CALCULATE,
    PLEASE, WHAT, WHO, WHICH, WHERE, WHEN, WHAT_IS, COPULA, NOT_COPULA, ARTICLE,
    NOT, DO, NOWANT, AUXILIARY, YOU, IF, UNLESS, THEN, UNIT,
    QUERY, STOP, COMMA, NUMBER_WORD, ANAPHOR, FOLLOWING, LAST, RESULT, DEFINITE,
    SEPARATOR, ALSO, FIRST, GUARD_END, TEMPORAL, QUOTE_VERB, NO_QUOTE_VERB, DOCUMENT,
    CHAT_ACTION, GREETING, GREETING_GOOD, WHY, HOW, MEAN, WORK, TERM_OF, FOCUS,
    MOD_IN, MOD_AS, MOD_WITH, MOD_LANGUAGE, MOD_FORMAT, MOD_STYLE, MOD_COUNT,
    MOD_PRESERVE, MOD_PRESERVE_NAMES, MOD_PRESERVE_TENSE,
    MOD_BULLET, AGAIN, ACTION_PARTICLE,
    REPLY, CHOOSE, REPLACE, SWITCH, CANCEL, TOPIC_NAME, NEW_TOPIC, INSTEAD,
    ORDINAL, ORDINAL_END, TELL, ME, ABOUT, AUDIENCE, FOR, DEADLINE, PROHIBITION,
    SUFFIX_AUDIENCE, SUFFIX_DEADLINE, SUFFIX_PROHIBITION, CALENDAR, CAUSE, CONDITION_NAME,
    SUFFIX_MESSAGE, SUFFIX_ACTION, GRATITUDE, HELPFUL, SOURCE_FRESHNESS
} TokenKind;

typedef struct { const char *spelling; TokenKind kind; } Lexeme;
typedef struct { const char *spelling; TokenKind kind; const char *value; } ChatLexeme;
typedef struct { TokenKind kind; MdSurfaceSpan span, extent; const char *value; } Token;
typedef struct {
    const char *source;
    const Token *tokens;
    size_t at, end;
    bool enhanced, implicit_result, quantity_shape;
    MdSurfaceProfile profile;
} Cursor;

static bool trim_request_suffix(Cursor *c,bool *polite);

static bool dialogue_since(const Cursor *c, unsigned revision)
{
    return c->profile.dialogue && c->profile.dialogue_revision >= revision;
}

static bool parse_c70_legacy(const char *text,size_t bytes,unsigned revision,MdSurfaceDocument *out);
static bool parse_c70_modern_capabilities(const char *text,size_t bytes,unsigned revision,
                                          MdSurfaceDocument *out);

static MdSurfaceProfile surface_profile(bool chat, bool dialogue, unsigned dialogue_revision,
                                        unsigned c70_revision)
{
    return (MdSurfaceProfile){.dialogue_revision=dialogue_revision,.c50_revision=0u,
                              .c70_revision=c70_revision,.chat=chat,.dialogue=dialogue};
}

enum { TOKEN_LIMIT = 128 };

static bool surface_space(uint32_t c)
{
    return c==' ' || c=='\t' || c=='\r' || c=='\n' || c==0x3000u || c==0x00a0u;
}

static const Lexeme english[] = {
    {"add",ADD}, {"plus",SIGN_PLUS}, {"subtract",SUBTRACT}, {"minus",SIGN_MINUS},
    {"multiply",MULTIPLY}, {"times",MULTIPLY}, {"multiplied",PRODUCT},
    {"and",AND}, {"to",TO}, {"from",FROM}, {"by",BY},
    {"calculate",CALCULATE}, {"compute",CALCULATE}, {"evaluate",CALCULATE},
    {"please",PLEASE}, {"what",WHAT}, {"who",WHO}, {"whom",WHO}, {"which",WHICH},
    {"where",WHERE}, {"when",WHEN}, {"what's",WHAT_IS},
    {"is",COPULA}, {"are",COPULA}, {"isn't",NOT_COPULA}, {"aren't",NOT_COPULA},
    {"a",ARTICLE}, {"an",ARTICLE}, {"not",NOT}, {"do",DO}, {"don't",NOWANT},
    {"can",AUXILIARY}, {"could",AUXILIARY}, {"would",AUXILIARY}, {"you",YOU},
    {"if",IF}, {"unless",UNLESS}, {"then",THEN},
    {"kg",UNIT}, {"g",UNIT}, {"km",UNIT}, {"cm",UNIT}, {"mm",UNIT},
    {"meters",UNIT}, {"metres",UNIT}, {"minutes",UNIT}, {"seconds",UNIT},
    {"yen",UNIT}, {"dollars",UNIT}
};

/* Longest match keeps inflection, politeness and grammatical particles
   independent of their arithmetic or relation arguments. */
static const Lexeme japanese[] = {
    {"足し算",ADD}, {"足してください",ADD}, {"足して",ADD}, {"足す",ADD}, {"たす",ADD},
    {"加える",ADD}, {"加えて",ADD}, {"加算",ADD},
    {"引き算",SUBTRACT}, {"引いてください",SUBTRACT}, {"引いて",SUBTRACT},
    {"引く",SUBTRACT}, {"ひく",SUBTRACT}, {"減算",SUBTRACT},
    {"掛け算",MULTIPLY}, {"かけ算",MULTIPLY}, {"掛けて",MULTIPLY},
    {"かけて",MULTIPLY}, {"掛ける",MULTIPLY}, {"かける",MULTIPLY}, {"乗算",MULTIPLY},
    {"プラス",SIGN_PLUS}, {"マイナス",SIGN_MINUS},
    {"と",AND}, {"に",TO}, {"から",FROM}, {"を",OBJECT}, {"は",TOPIC},
    {"計算してください",CALCULATE}, {"計算して",CALCULATE}, {"計算する",CALCULATE},
    {"計算",CALCULATE}, {"求めて",CALCULATE},
    {"計算しないで",NOWANT}, {"しないで",NOWANT},
    {"お願いします",PLEASE}, {"下さい",PLEASE}, {"ください",PLEASE},
    {"いくつ",WHAT}, {"幾つ",WHAT}, {"何",WHAT}, {"誰",WHO}, {"だれ",WHO}, {"どなた",WHO},
    {"どれ",WHICH}, {"どちら",WHICH}, {"どこ",WHERE}, {"いつ",WHEN}, {"何時",WHEN}, {"です",COPULA}, {"だ",COPULA},
    {"になります",COPULA}, {"になる",COPULA},
    {"ではありません",NOT_COPULA}, {"ではない",NOT_COPULA}, {"じゃない",NOT_COPULA},
    {"もし",IF}, {"なら",THEN}, {"の場合",THEN}, {"ただし",UNLESS},
    {"か",QUERY}, {"。",STOP}, {"、",COMMA},
    {"個",UNIT}, {"本",UNIT}, {"冊",UNIT}, {"人",UNIT}, {"円",UNIT},
    {"秒",UNIT}, {"分",UNIT}, {"時間",UNIT}, {"キロ",UNIT}, {"メートル",UNIT}
};

static const Lexeme japanese_c70_r82[] = {
    {"へ",TO}
};

static const Lexeme japanese_c70_r103[] = {
    {"日",UNIT}
};

static const Lexeme japanese_c70_r131[] = {
    {"かつ",AND}
};

static const Lexeme japanese_c70_r140[] = {
    {"次",FOLLOWING}, {"以下",FOLLOWING}
};

static const Lexeme english_c70_r103[] = {
    {"day",UNIT}, {"days",UNIT}, {"person",UNIT}, {"people",UNIT}
};

static const Lexeme english_c70_r140[] = {
    {"following",FOLLOWING}
};

static const Lexeme english_extended[] = {
    {"it",ANAPHOR}, {"its",ANAPHOR}, {"this",ANAPHOR}, {"that",ANAPHOR},
    {"their",ANAPHOR}, {"his",ANAPHOR}, {"her",ANAPHOR},
    {"these",ANAPHOR}, {"those",ANAPHOR}, {"the",DEFINITE},
    {"previous",LAST}, {"last",LAST}, {"prior",LAST}, {"result",RESULT},
    {"also",ALSO}, {"next",THEN}, {"first",FIRST},
    {"today",TEMPORAL}, {"yesterday",TEMPORAL}, {"tomorrow",TEMPORAL}, {"now",TEMPORAL},
    {"latest",SOURCE_FRESHNESS}, {"newest",SOURCE_FRESHNESS},
    {"current",SOURCE_FRESHNESS}, {"recent",SOURCE_FRESHNESS},
    {"quote",QUOTE_VERB}, {"cite",QUOTE_VERB}, {"excerpt",QUOTE_VERB},
    {"read",QUOTE_VERB}, {"check",QUOTE_VERB}, {"review",QUOTE_VERB},
    {"document",DOCUMENT}, {"article",DOCUMENT}, {"attachment",DOCUMENT}, {"source",DOCUMENT},
    {"m",UNIT}, {"meter",UNIT}, {"metre",UNIT}, {"kilogram",UNIT}, {"kilograms",UNIT},
    {"minute",UNIT}, {"second",UNIT}, {"hour",UNIT}, {"hours",UNIT},
    {"dollar",UNIT}
};

static const Lexeme japanese_extended[] = {
    {"それ",ANAPHOR}, {"これ",ANAPHOR}, {"この",ANAPHOR}, {"その",ANAPHOR},
    {"前の",LAST}, {"先ほどの",LAST}, {"直前の",LAST}, {"結果",RESULT},
    {"そして",THEN}, {"続いて",THEN}, {"次に",THEN}, {"それから",THEN},
    {"まず",FIRST}, {"さらに",ALSO}, {"また",ALSO},
    {"なら",GUARD_END}, {"の場合",GUARD_END},
    {"今日",TEMPORAL}, {"明日",TEMPORAL}, {"昨日",TEMPORAL}, {"現在",TEMPORAL}, {"今",TEMPORAL},
    {"最新の",SOURCE_FRESHNESS}, {"最新",SOURCE_FRESHNESS}, {"直近の",SOURCE_FRESHNESS},
    {"最近の",SOURCE_FRESHNESS}, {"現在の",SOURCE_FRESHNESS},
    {"引用してください",QUOTE_VERB}, {"引用して",QUOTE_VERB}, {"引用する",QUOTE_VERB},
    {"引用しないで",NO_QUOTE_VERB}, {"抜粋しないで",NO_QUOTE_VERB},
    {"抜粋して",QUOTE_VERB}, {"引用",QUOTE_VERB}, {"抜粋",QUOTE_VERB},
    {"確認してください",QUOTE_VERB}, {"確認して",QUOTE_VERB}, {"確認する",QUOTE_VERB},
    {"読んでください",QUOTE_VERB}, {"読んで",QUOTE_VERB}, {"読む",QUOTE_VERB},
    {"調べてください",QUOTE_VERB}, {"調べて",QUOTE_VERB}, {"調べる",QUOTE_VERB},
    {"資料",DOCUMENT}, {"文書",DOCUMENT}, {"記事",DOCUMENT}, {"添付資料",DOCUMENT}, {"添付",DOCUMENT},
    {"キログラム",UNIT}, {"グラム",UNIT}, {"キロメートル",UNIT}, {"センチメートル",UNIT},
    {"ミリメートル",UNIT}, {"ドル",UNIT}
};

#define ACTION(word, value) {word,CHAT_ACTION,value}
#define GRAMMAR(word, kind) {word,kind,NULL}
static const ChatLexeme english_chat[] = {
    ACTION("explain","説明"), ACTION("define","定義"), ACTION("describe","説明"),
    ACTION("summarize","要約"), ACTION("summarise","要約"), ACTION("condense","要約"),
    ACTION("extract","項目抽出"), ACTION("list","項目抽出"), ACTION("identify","項目抽出"),
    ACTION("pick","項目抽出"), ACTION("highlight","項目抽出"),
    GRAMMAR("up",ACTION_PARTICLE), GRAMMAR("out",ACTION_PARTICLE),
    ACTION("compare","比較"), ACTION("contrast","比較"),
    ACTION("organize","整理"), ACTION("organise","整理"), ACTION("group","整理"),
    ACTION("convert","形式変換"), ACTION("turn","形式変換"), ACTION("format","形式変換"),
    ACTION("reformat","形式変換"),
    ACTION("repeat","再表示"), ACTION("redisplay","再表示"), ACTION("restate","再表示"),
    ACTION("translate","翻訳"), ACTION("draft","起草"), ACTION("write","起草"),
    ACTION("proofread","推敲"), ACTION("polish","推敲"), ACTION("edit","推敲"),
    ACTION("rewrite","書換え"), ACTION("rephrase","書換え"),
    GRAMMAR("hello",GREETING), GRAMMAR("hi",GREETING), GRAMMAR("hey",GREETING),
    GRAMMAR("good",GREETING_GOOD), {"morning",GREETING,"時刻"},
    {"afternoon",GREETING,"時刻"}, {"evening",GREETING,"時刻"},
    GRAMMAR("why",WHY), GRAMMAR("how",HOW), GRAMMAR("mean",MEAN), GRAMMAR("work",WORK),
    GRAMMAR("does",DO), GRAMMAR("did",DO), GRAMMAR("answer",RESULT), GRAMMAR("response",RESULT),
    GRAMMAR("reason",FOCUS), GRAMMAR("reasons",FOCUS), GRAMMAR("meaning",FOCUS),
    GRAMMAR("key",FOCUS), GRAMMAR("main",FOCUS), GRAMMAR("highlights",FOCUS),
    GRAMMAR("in",MOD_IN), GRAMMAR("into",MOD_IN), GRAMMAR("as",MOD_AS),
    GRAMMAR("with",MOD_WITH), GRAMMAR("against",MOD_WITH), GRAMMAR("versus",MOD_WITH),
    GRAMMAR("vs",MOD_WITH), GRAMMAR("of",TERM_OF), GRAMMAR("again",AGAIN),
    {"english",MOD_LANGUAGE,"en"}, {"japanese",MOD_LANGUAGE,"ja"},
    {"table",MOD_FORMAT,"表"}, {"json",MOD_FORMAT,"JSON"}, {"prose",MOD_FORMAT,"文"},
    {"bullets",MOD_FORMAT,"箇条書き"}, GRAMMAR("bullet",MOD_BULLET),
    {"point",MOD_COUNT,"項目"}, {"points",MOD_COUNT,"項目"},
    {"item",MOD_COUNT,"項目"}, {"items",MOD_COUNT,"項目"},
    {"sentence",MOD_COUNT,"文"}, {"sentences",MOD_COUNT,"文"},
    {"character",MOD_COUNT,"文字"}, {"characters",MOD_COUNT,"文字"},
    {"briefly",MOD_STYLE,"簡潔"}, {"concisely",MOD_STYLE,"簡潔"},
    {"concise",MOD_STYLE,"簡潔"}, {"brief",MOD_STYLE,"簡潔"},
    {"shorter",MOD_STYLE,"簡潔"}, {"plain",MOD_STYLE,"平易"}, {"simply",MOD_STYLE,"平易"},
    {"polite",MOD_STYLE,"丁寧"}, {"politely",MOD_STYLE,"丁寧"},
    {"formal",MOD_STYLE,"丁寧"}, {"formally",MOD_STYLE,"丁寧"},
    {"friendly",MOD_STYLE,"親しみやすい"},
    {"friendlier",MOD_STYLE,"親しみやすい"},
    {"natural",MOD_STYLE,"自然"}, {"naturally",MOD_STYLE,"自然"},
    GRAMMAR("preserve",MOD_PRESERVE), GRAMMAR("preserving",MOD_PRESERVE),
    GRAMMAR("keep",MOD_PRESERVE), GRAMMAR("keeping",MOD_PRESERVE),
    GRAMMAR("retain",MOD_PRESERVE), GRAMMAR("retaining",MOD_PRESERVE),
    GRAMMAR("name",MOD_PRESERVE_NAMES), GRAMMAR("names",MOD_PRESERVE_NAMES),
    GRAMMAR("tense",MOD_PRESERVE_TENSE),
    {"detail",MOD_STYLE,"詳述"}, {"detailed",MOD_STYLE,"詳述"}
};

static const ChatLexeme japanese_chat[] = {
    ACTION("説明して","説明"), ACTION("説明する","説明"), ACTION("説明","説明"),
    ACTION("教えて","説明"), ACTION("定義して","定義"), ACTION("定義","定義"),
    ACTION("要約して","要約"), ACTION("要約する","要約"), ACTION("要約","要約"),
    ACTION("まとめて","要約"), ACTION("まとめる","要約"), ACTION("短くまとめて","要約"),
    ACTION("抽出して","項目抽出"), ACTION("抽出","項目抽出"),
    ACTION("抜き出して","項目抽出"), ACTION("取り出して","項目抽出"),
    ACTION("ピックアップして","項目抽出"), ACTION("ピックアップ","項目抽出"),
    ACTION("列挙して","項目抽出"), ACTION("挙げて","項目抽出"),
    ACTION("比較して","比較"), ACTION("比べて","比較"), ACTION("比較","比較"),
    ACTION("整理して","整理"), ACTION("分類して","整理"), ACTION("整理","整理"),
    ACTION("変換して","形式変換"), ACTION("変換","形式変換"), ACTION("にして","形式変換"),
    ACTION("言い直して","再表示"), ACTION("再表示して","再表示"), ACTION("再表示","再表示"),
    ACTION("繰り返して","再表示"), ACTION("言い換えて","書換え"),
    ACTION("翻訳して","翻訳"), ACTION("訳して","翻訳"), ACTION("翻訳","翻訳"),
    ACTION("起草して","起草"), ACTION("作成して","起草"), ACTION("書いて","起草"),
    ACTION("推敲して","推敲"), ACTION("校正して","推敲"), ACTION("添削して","推敲"),
    ACTION("書き換えて","書換え"), ACTION("書き直して","書換え"),
    GRAMMAR("こんにちは",GREETING), GRAMMAR("こんばんは",GREETING),
    GRAMMAR("おはようございます",GREETING), GRAMMAR("おはよう",GREETING),
    GRAMMAR("どうして",WHY), GRAMMAR("なぜ",WHY), GRAMMAR("どういう",HOW),
    GRAMMAR("どのように",HOW), GRAMMAR("意味",MEAN), GRAMMAR("こと",MEAN),
    {"理由",FOCUS,"理由"}, {"仕組み",FOCUS,"仕組み"},
    {"要点",FOCUS,"項目抽出"}, {"項目",MOD_COUNT,"項目"},
    GRAMMAR("回答",RESULT), GRAMMAR("返答",RESULT), GRAMMAR("の",TERM_OF),
    GRAMMAR("とは",TERM_OF), GRAMMAR("で",MOD_IN), GRAMMAR("もう一度",AGAIN),
    GRAMMAR("再度",AGAIN), {"英語",MOD_LANGUAGE,"en"}, {"日本語",MOD_LANGUAGE,"ja"},
    {"箇条書き",MOD_FORMAT,"箇条書き"}, {"表形式",MOD_FORMAT,"表"},
    {"表",MOD_FORMAT,"表"}, {"文章",MOD_FORMAT,"文"},
    {"文目",MOD_COUNT,"文"}, {"文",MOD_COUNT,"文"},
    {"文字",MOD_COUNT,"文字"}, {"点",MOD_COUNT,"項目"}, {"つ",MOD_COUNT,"項目"},
    {"簡潔に",MOD_STYLE,"簡潔"}, {"短く",MOD_STYLE,"簡潔"},
    {"わかりやすく",MOD_STYLE,"平易"}, {"分かりやすく",MOD_STYLE,"平易"},
    {"平易に",MOD_STYLE,"平易"}, {"丁寧に",MOD_STYLE,"丁寧"},
    {"親しみやすく",MOD_STYLE,"親しみやすい"},
    {"自然に",MOD_STYLE,"自然"}, {"自然な",MOD_STYLE,"自然"},
    GRAMMAR("保持して",MOD_PRESERVE), GRAMMAR("保持する",MOD_PRESERVE),
    GRAMMAR("保持",MOD_PRESERVE), GRAMMAR("保って",MOD_PRESERVE), GRAMMAR("保つ",MOD_PRESERVE),
    GRAMMAR("名前",MOD_PRESERVE_NAMES), GRAMMAR("固有名詞",MOD_PRESERVE_NAMES),
    GRAMMAR("時制",MOD_PRESERVE_TENSE),
    {"詳しく",MOD_STYLE,"詳述"}, {"詳細に",MOD_STYLE,"詳述"},
    GRAMMAR("くれませんか",PLEASE), GRAMMAR("くれますか",PLEASE),
    GRAMMAR("くれる",PLEASE), GRAMMAR("くれ",PLEASE),
    GRAMMAR("もらえませんか",PLEASE), GRAMMAR("もらえますか",PLEASE),
    GRAMMAR("もらえる",PLEASE),
    GRAMMAR("いただけませんか",PLEASE), GRAMMAR("いただけますか",PLEASE),
    GRAMMAR("いただける",PLEASE),
    GRAMMAR("頂けませんか",PLEASE), GRAMMAR("頂けますか",PLEASE),
    GRAMMAR("頂ける",PLEASE)
};

static const ChatLexeme japanese_chat_c70_r82[] = {
    ACTION("変換してください","形式変換"), ACTION("換算してください","形式変換"),
    ACTION("換算して","形式変換"), ACTION("換算する","形式変換"), ACTION("換算","形式変換")
};

typedef struct {
    ChatLexeme lexeme;
    MdJapaneseVerbClass conjugation;
} JapaneseChatAction;

/* Store action meaning once. Surface inflections are shared below; the old
   exact-form lexicon remains available to historical input-contract versions. */
#define ACTION_LEMMA(word,value,conjugation) {{word,CHAT_ACTION,value},MD_JAPANESE_VERB_##conjugation}
static const JapaneseChatAction japanese_chat_action_lemmas[] = {
    ACTION_LEMMA("説明","説明",SURU),
    ACTION_LEMMA("教える","説明",ICHIDAN),
    ACTION_LEMMA("定義","定義",SURU),
    ACTION_LEMMA("要約","要約",SURU),
    ACTION_LEMMA("まとめる","要約",ICHIDAN),
    ACTION_LEMMA("抽出","項目抽出",SURU),
    ACTION_LEMMA("抜き出す","項目抽出",SU),
    ACTION_LEMMA("取り出す","項目抽出",SU),
    ACTION_LEMMA("ピックアップ","項目抽出",SURU),
    ACTION_LEMMA("列挙","項目抽出",SURU),
    ACTION_LEMMA("挙げる","項目抽出",ICHIDAN),
    ACTION_LEMMA("比較","比較",SURU),
    ACTION_LEMMA("比べる","比較",ICHIDAN),
    ACTION_LEMMA("整理","整理",SURU),
    ACTION_LEMMA("分類","整理",SURU),
    ACTION_LEMMA("変換","形式変換",SURU),
    ACTION_LEMMA("換算","形式変換",SURU),
    ACTION_LEMMA("言い直す","再表示",SU),
    ACTION_LEMMA("再表示","再表示",SURU),
    ACTION_LEMMA("繰り返す","再表示",SU),
    ACTION_LEMMA("言い換える","書換え",ICHIDAN),
    ACTION_LEMMA("翻訳","翻訳",SURU),
    ACTION_LEMMA("訳す","翻訳",SU),
    ACTION_LEMMA("起草","起草",SURU),
    ACTION_LEMMA("作成","起草",SURU),
    ACTION_LEMMA("書く","起草",KU),
    ACTION_LEMMA("推敲","推敲",SURU),
    ACTION_LEMMA("校正","推敲",SURU),
    ACTION_LEMMA("添削","推敲",SURU),
    ACTION_LEMMA("書き換える","書換え",ICHIDAN),
    ACTION_LEMMA("書き直す","書換え",SU)
};
static const JapaneseChatAction japanese_chat_action_c70_r107[] = {
    ACTION_LEMMA("修正","書換え",SURU),
    ACTION_LEMMA("更新","書換え",SURU),
    ACTION_LEMMA("改訂","書換え",SURU),
    ACTION_LEMMA("直す","書換え",SU)
};
#undef ACTION_LEMMA

static const ChatLexeme japanese_chat_fixed_actions[] = {
    ACTION("にして","形式変換")
};

static const ChatLexeme english_dialogue[] = {
    GRAMMAR("reply",REPLY), GRAMMAR("respond",REPLY), GRAMMAR("choose",CHOOSE),
    GRAMMAR("select",CHOOSE), GRAMMAR("use",CHOOSE), GRAMMAR("replace",REPLACE),
    GRAMMAR("correct",REPLACE), GRAMMAR("switch",SWITCH), GRAMMAR("change",SWITCH),
    GRAMMAR("cancel",CANCEL),
    GRAMMAR("topic",TOPIC_NAME), GRAMMAR("subject",TOPIC_NAME), GRAMMAR("new",NEW_TOPIC),
    GRAMMAR("instead",INSTEAD), {"third",ORDINAL,"3"},
    {"fourth",ORDINAL,"4"}, {"fifth",ORDINAL,"5"}, {"sixth",ORDINAL,"6"},
    {"seventh",ORDINAL,"7"}, {"eighth",ORDINAL,"8"}, {"ninth",ORDINAL,"9"},
    {"tenth",ORDINAL,"10"}, GRAMMAR("option",ORDINAL_END), GRAMMAR("choice",ORDINAL_END),
    GRAMMAR("tell",TELL), GRAMMAR("me",ME), GRAMMAR("us",ME), GRAMMAR("about",ABOUT),
    GRAMMAR("for",FOR), GRAMMAR("addressed",AUDIENCE), GRAMMAR("before",DEADLINE),
    GRAMMAR("within",DEADLINE), GRAMMAR("deadline",DEADLINE), GRAMMAR("audience",AUDIENCE),
    GRAMMAR("purpose",ABOUT), GRAMMAR("without",PROHIBITION),
    GRAMMAR("monday",CALENDAR), GRAMMAR("tuesday",CALENDAR), GRAMMAR("wednesday",CALENDAR),
    GRAMMAR("thursday",CALENDAR), GRAMMAR("friday",CALENDAR), GRAMMAR("saturday",CALENDAR),
    GRAMMAR("sunday",CALENDAR), GRAMMAR("causes",CAUSE), GRAMMAR("cause",CAUSE),
    GRAMMAR("happen",WORK), GRAMMAR("occur",WORK), GRAMMAR("function",WORK),
    {"definition",FOCUS,"定義"}, {"meaning",FOCUS,"定義"}, {"mechanism",FOCUS,"仕組み"}
};

static const ChatLexeme japanese_dialogue[] = {
    GRAMMAR("答えて",REPLY), GRAMMAR("回答して",REPLY), GRAMMAR("返答して",REPLY),
    GRAMMAR("選んで",CHOOSE), GRAMMAR("選択して",CHOOSE), GRAMMAR("使って",CHOOSE),
    GRAMMAR("訂正して",REPLACE), GRAMMAR("訂正",REPLACE), GRAMMAR("差し替えて",REPLACE),
    GRAMMAR("差し替え",REPLACE), GRAMMAR("話題",TOPIC_NAME),
    GRAMMAR("変えて",SWITCH), GRAMMAR("変更して",SWITCH), GRAMMAR("切り替えて",SWITCH),
    GRAMMAR("取り消してください",CANCEL), GRAMMAR("取り消して",CANCEL),
    GRAMMAR("取り消す",CANCEL), GRAMMAR("取り消し",CANCEL),
    GRAMMAR("別の",NEW_TOPIC), GRAMMAR("新しい",NEW_TOPIC), GRAMMAR("話題転換",NEW_TOPIC),
    GRAMMAR("に代えて",INSTEAD), GRAMMAR("代わりに",INSTEAD),
    GRAMMAR("番目",ORDINAL_END), GRAMMAR("番",ORDINAL_END), GRAMMAR("候補",ORDINAL_END),
    GRAMMAR("について",ABOUT), GRAMMAR("向けに",SUFFIX_AUDIENCE), GRAMMAR("向け",SUFFIX_AUDIENCE),
    GRAMMAR("宛てに",SUFFIX_AUDIENCE), GRAMMAR("宛て",SUFFIX_AUDIENCE),
    GRAMMAR("目的",ABOUT), GRAMMAR("読者",AUDIENCE), GRAMMAR("宛先",AUDIENCE),
    GRAMMAR("期限",DEADLINE), GRAMMAR("までに",SUFFIX_DEADLINE), GRAMMAR("まで",SUFFIX_DEADLINE),
    GRAMMAR("触れずに",SUFFIX_PROHIBITION), GRAMMAR("除いて",SUFFIX_PROHIBITION),
    {"原因",FOCUS,"理由"}, GRAMMAR("が起こる",WORK), GRAMMAR("が生じる",WORK),
    GRAMMAR("起こる",WORK), GRAMMAR("生じる",WORK)
};
#undef ACTION
#undef GRAMMAR

static const ChatLexeme english_chat_c70_r107[] = {
    {"adjust",CHAT_ACTION,"書換え"}, {"modify",CHAT_ACTION,"書換え"},
    {"revise",CHAT_ACTION,"書換え"}, {"update",CHAT_ACTION,"書換え"}
};

typedef struct { const char *spelling; uint64_t value; } NumberWord;
static const NumberWord english_numbers[] = {
    {"zero",0}, {"one",1}, {"two",2}, {"three",3}, {"four",4},
    {"five",5}, {"six",6}, {"seven",7}, {"eight",8}, {"nine",9},
    {"ten",10}, {"eleven",11}, {"twelve",12}, {"thirteen",13}, {"fourteen",14},
    {"fifteen",15}, {"sixteen",16}, {"seventeen",17}, {"eighteen",18}, {"nineteen",19},
    {"twenty",20}, {"thirty",30}, {"forty",40}, {"fifty",50}, {"sixty",60},
    {"seventy",70}, {"eighty",80}, {"ninety",90}, {"hundred",100}, {"thousand",1000},
    {"million",UINT64_C(1000000)}, {"billion",UINT64_C(1000000000)},
    {"trillion",UINT64_C(1000000000000)}, {"quadrillion",UINT64_C(1000000000000000)},
    {"quintillion",UINT64_C(1000000000000000000)}
};

static uint32_t rune(const char *source, size_t *at)
{
    unsigned char first = (unsigned char)source[(*at)++];
    if (first < 0x80u) return first;
    size_t more = first < 0xe0u ? 1u : first < 0xf0u ? 2u : 3u;
    uint32_t value = first & (more == 1 ? 0x1fu : more == 2 ? 0x0fu : 0x07u);
    while (more--) value = (value << 6) | ((unsigned char)source[(*at)++] & 0x3fu);
    return value;
}

static bool letter(uint32_t c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
static bool digit(uint32_t c) { return c >= '0' && c <= '9'; }

static bool same_word(const char *s, size_t n, const char *word)
{
    if (strlen(word) != n) return false;
    for (size_t i = 0; i < n; ++i) {
        unsigned char c = (unsigned char)s[i];
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
        if (c != (unsigned char)word[i]) return false;
    }
    return true;
}

static bool number_word(const char *s, size_t n, uint64_t *value)
{
    for (size_t i = 0; i < sizeof english_numbers / sizeof *english_numbers; ++i) {
        if (same_word(s,n,english_numbers[i].spelling)) {
            *value = english_numbers[i].value;
            return true;
        }
    }
    return false;
}

static bool number_token(const char *s, size_t n, uint64_t *value)
{
    const char *dash = memchr(s,'-',n);
    if (!dash) return number_word(s,n,value);
    size_t head = (size_t)(dash-s);
    uint64_t tens, ones;
    if (!number_word(s,head,&tens) || tens < 20 || tens > 90 || tens % 10 ||
        !number_word(dash+1,n-head-1,&ones) || !ones || ones > 9) return false;
    *value = tens+ones;
    return true;
}

typedef struct { char word[128]; size_t length; } EnglishForm;

static void add_english_form(EnglishForm forms[6],size_t *count,const char *word,size_t length,char suffix)
{
    size_t total=length+(suffix?1u:0u);
    if (total>=sizeof forms[0].word || *count==6u) return;
    for (size_t i=0;i<*count;++i)
        if (forms[i].length==total && !memcmp(forms[i].word,word,length) &&
            (!suffix || forms[i].word[length]==suffix)) return;
    memcpy(forms[*count].word,word,length);
    if (suffix) forms[*count].word[length]=suffix;
    forms[*count].word[total]='\0';
    forms[*count].length=total;
    ++*count;
}

static bool english_vowel(char c)
{
    return c=='a' || c=='e' || c=='i' || c=='o' || c=='u';
}

static size_t english_inflections(const char *source,size_t length,EnglishForm forms[6])
{
    char word[128];
    if (!length || length>=sizeof word) return 0;
    for (size_t i=0;i<length;++i) {
        unsigned char c=(unsigned char)source[i];
        word[i]=(char)(c>='A' && c<='Z' ? c+('a'-'A') : c);
    }
    word[length]='\0';
    size_t count=0u, stem=length;
    if (length>3u && (!memcmp(word+length-3u,"ies",3u) || !memcmp(word+length-3u,"ied",3u))) {
        add_english_form(forms,&count,word,length-3u,'y');
    } else if (length>3u && !memcmp(word+length-3u,"ing",3u)) {
        stem=length-3u;
        add_english_form(forms,&count,word,stem,0);
        if (stem>1u && word[stem-1u]==word[stem-2u] && !english_vowel(word[stem-1u]))
            add_english_form(forms,&count,word,stem-1u,0);
        add_english_form(forms,&count,word,stem,'e');
    } else if (length>2u && !memcmp(word+length-2u,"ed",2u)) {
        stem=length-2u;
        add_english_form(forms,&count,word,stem,0);
        if (stem>1u && word[stem-1u]==word[stem-2u] && !english_vowel(word[stem-1u]))
            add_english_form(forms,&count,word,stem-1u,0);
        add_english_form(forms,&count,word,stem,'e');
    } else if (length>2u && !memcmp(word+length-2u,"es",2u)) {
        add_english_form(forms,&count,word,length-2u,0);
        add_english_form(forms,&count,word,length-1u,0);
    } else if (length>1u && word[length-1u]=='s' && word[length-2u]!='s') {
        add_english_form(forms,&count,word,length-1u,0);
    }
    return count;
}

static bool english_surface_verb(TokenKind kind)
{
    return kind==ADD || kind==SUBTRACT || kind==MULTIPLY || kind==PRODUCT ||
           kind==CALCULATE || kind==QUOTE_VERB;
}

static TokenKind english_word(const char *s, size_t n, bool enhanced, unsigned c70_revision)
{
    for (size_t i = 0; i < sizeof english / sizeof *english; ++i)
        if (same_word(s,n,english[i].spelling)) return english[i].kind;
    if (enhanced) {
        for (size_t i = 0; i < sizeof english_extended / sizeof *english_extended; ++i)
            if (same_word(s,n,english_extended[i].spelling)) return english_extended[i].kind;
        if (c70_revision>=103u)
            for (size_t i=0;i<sizeof english_c70_r103/sizeof *english_c70_r103;++i)
                if (same_word(s,n,english_c70_r103[i].spelling)) return english_c70_r103[i].kind;
        if (c70_revision>=140u)
            for (size_t i=0;i<sizeof english_c70_r140/sizeof *english_c70_r140;++i)
                if (same_word(s,n,english_c70_r140[i].spelling)) return english_c70_r140[i].kind;
        uint64_t value;
        if (number_token(s,n,&value)) return NUMBER_WORD;
        EnglishForm forms[6]={0};
        size_t count=english_inflections(s,n,forms);
        for (size_t f=0;f<count;++f) {
            for (size_t i=0;i<sizeof english/sizeof *english;++i)
                if (english_surface_verb(english[i].kind) &&
                    same_word(forms[f].word,forms[f].length,english[i].spelling)) return english[i].kind;
            for (size_t i=0;i<sizeof english_extended/sizeof *english_extended;++i)
                if (english_surface_verb(english_extended[i].kind) &&
                    same_word(forms[f].word,forms[f].length,english_extended[i].spelling))
                    return english_extended[i].kind;
        }
    }
    return NAME;
}

static const ChatLexeme *english_chat_word_exact(const char *s, size_t n, bool dialogue,
                                                        unsigned c70_revision)
{
    if (c70_revision>=107u)
        for (size_t i=0;i<sizeof english_chat_c70_r107/sizeof *english_chat_c70_r107;++i)
            if (same_word(s,n,english_chat_c70_r107[i].spelling))
                return &english_chat_c70_r107[i];
    if (dialogue) {
        for (size_t i = 0; i < sizeof english_dialogue / sizeof *english_dialogue; ++i)
            if (same_word(s,n,english_dialogue[i].spelling)) return &english_dialogue[i];
    }
    for (size_t i = 0; i < sizeof english_chat / sizeof *english_chat; ++i)
        if (same_word(s,n,english_chat[i].spelling)) return &english_chat[i];
    return NULL;
}

static bool english_chat_verb(TokenKind kind)
{
    return kind==CHAT_ACTION || kind==WORK || kind==CAUSE || kind==MEAN ||
           kind==REPLY || kind==CHOOSE || kind==REPLACE || kind==SWITCH || kind==CANCEL;
}

static bool text_revision_action(TokenKind kind,const char *value)
{
    return kind==CHAT_ACTION && value &&
           (!strcmp(value,"書換え") || !strcmp(value,"推敲"));
}

static bool revision_action(TokenKind kind,const char *value)
{
    return kind==SWITCH || kind==REPLACE || text_revision_action(kind,value);
}

static const ChatLexeme *english_chat_action_for_meaning(const char *meaning,
                                                        bool shared_action_meanings,
                                                        unsigned c70_revision)
{
    if (!meaning) return NULL;
    const ChatLexeme *action=NULL;
    size_t sets=c70_revision>=107u ? 2u : 1u;
    for (size_t set=0;set<sets;++set) {
        const JapaneseChatAction *items=set ? japanese_chat_action_c70_r107 :
                                              japanese_chat_action_lemmas;
        size_t count=set ? sizeof japanese_chat_action_c70_r107/
                              sizeof *japanese_chat_action_c70_r107 :
                           sizeof japanese_chat_action_lemmas/
                              sizeof *japanese_chat_action_lemmas;
        for (size_t i=0;i<count;++i) {
            const ChatLexeme *candidate=&items[i].lexeme;
            bool matches=!strcmp(meaning,candidate->spelling);
            if (!matches && shared_action_meanings && items[i].conjugation==MD_JAPANESE_VERB_SURU) {
                size_t stem=strlen(candidate->spelling), gloss=strlen(meaning);
                static const char suffix[]="する";
                matches=gloss==stem+(sizeof suffix-1u) && !memcmp(meaning,candidate->spelling,stem) &&
                        !memcmp(meaning+stem,suffix,sizeof suffix-1u);
            }
            if (!matches) continue;
            if (action && strcmp(action->value,candidate->value)) return NULL;
            action=candidate;
        }
    }
    return action;
}

static const ChatLexeme *english_chat_word(const char *s,size_t n,bool dialogue,
                                           unsigned c50_revision,unsigned c70_revision,
                                           bool shared_action_meanings)
{
    const ChatLexeme *exact=english_chat_word_exact(s,n,dialogue,c70_revision);
    if (exact) return exact;
    EnglishForm forms[6]={0};
    size_t count=english_inflections(s,n,forms);
    for (size_t f=0;f<count;++f) {
        const ChatLexeme *word=english_chat_word_exact(forms[f].word,forms[f].length,
                                                       dialogue,c70_revision);
        if (word && english_chat_verb(word->kind)) return word;
    }
    if (c50_revision>=62u || c70_revision>=94u) {
        char lemma[128];
        const char *meaning=NULL;
        bool has_frame=md_language_english_verb_frame(s,n,lemma,sizeof lemma,&meaning);
        if (has_frame) {
            const ChatLexeme *word=english_chat_word_exact(lemma,strlen(lemma),dialogue,
                                                                c70_revision);
            if (word && english_chat_verb(word->kind)) return word;
            if ((c50_revision>=62u || c70_revision>=95u) && meaning) {
                const ChatLexeme *action=english_chat_action_for_meaning(
                    meaning,shared_action_meanings,c70_revision);
                if (action) return action;
            }
        }
        if ((c50_revision>=62u || c70_revision>=99u) && !has_frame &&
            md_language_english_verb_meaning(s,n,&meaning))
            return english_chat_action_for_meaning(meaning,shared_action_meanings,c70_revision);
    }
    return NULL;
}

static void match_lexemes(const char *s, size_t n, const Lexeme *words, size_t count,
                          size_t *best, TokenKind *kind)
{
    for (size_t i = 0; i < count; ++i) {
        size_t length = strlen(words[i].spelling);
        if (length >= *best && length <= n && !memcmp(s,words[i].spelling,length)) {
            *best = length;
            *kind = words[i].kind;
        }
    }
}

static TokenKind japanese_word(const char *s, size_t n, size_t *consumed, bool enhanced,
                               unsigned c70_revision)
{
    TokenKind kind = NAME;
    size_t best = 0;
    match_lexemes(s,n,japanese,sizeof japanese / sizeof *japanese,&best,&kind);
    if (enhanced)
        match_lexemes(s,n,japanese_extended,sizeof japanese_extended / sizeof *japanese_extended,&best,&kind);
    if (c70_revision >= 82u)
        match_lexemes(s,n,japanese_c70_r82,sizeof japanese_c70_r82/sizeof *japanese_c70_r82,
                      &best,&kind);
    if (c70_revision >= 103u)
        match_lexemes(s,n,japanese_c70_r103,sizeof japanese_c70_r103/sizeof *japanese_c70_r103,
                      &best,&kind);
    if (c70_revision >= 131u)
        match_lexemes(s,n,japanese_c70_r131,sizeof japanese_c70_r131/sizeof *japanese_c70_r131,
                      &best,&kind);
    if (c70_revision >= 140u)
        match_lexemes(s,n,japanese_c70_r140,sizeof japanese_c70_r140/sizeof *japanese_c70_r140,
                      &best,&kind);
    if (best) *consumed = best;
    return kind;
}

static const ChatLexeme *longer_chat_word(const char *s, size_t n, size_t *consumed,
                                         const ChatLexeme *words, size_t count)
{
    const ChatLexeme *result = NULL;
    for (size_t i = 0; i < count; ++i) {
        size_t length = strlen(words[i].spelling);
        if (length >= *consumed && length <= n && !memcmp(s,words[i].spelling,length)) {
            result = &words[i];
            *consumed = length;
        }
    }
    return result;
}

static const ChatLexeme *longer_chat_word_without_actions(const char *s,size_t n,size_t *consumed,
                                                          const ChatLexeme *words,size_t count)
{
    const ChatLexeme *result=NULL;
    for (size_t i=0;i<count;++i) {
        size_t length=strlen(words[i].spelling);
        if (words[i].kind==CHAT_ACTION || length<*consumed || length>n ||
            memcmp(s,words[i].spelling,length)) continue;
        result=&words[i];
        *consumed=length;
    }
    return result;
}

static const ChatLexeme *japanese_chat_action_word(const char *source,size_t bytes,size_t *consumed,
                                                   MdJapaneseVerbMatchMode mode,
                                                   bool require_consensus,unsigned c70_revision)
{
    size_t best=*consumed;
    const JapaneseChatAction *selected=NULL;
    bool ambiguous=false;
    size_t sets=c70_revision>=107u ? 2u : 1u;
    for (size_t set=0;set<sets;++set) {
        const JapaneseChatAction *items=set ? japanese_chat_action_c70_r107 :
                                              japanese_chat_action_lemmas;
        size_t count=set ? sizeof japanese_chat_action_c70_r107/
                              sizeof *japanese_chat_action_c70_r107 :
                           sizeof japanese_chat_action_lemmas/
                              sizeof *japanese_chat_action_lemmas;
        for (size_t i=0;i<count;++i) {
            const JapaneseChatAction *action=&items[i];
            size_t candidate=md_language_japanese_verb_prefix(source,bytes,
                                        action->lexeme.spelling,action->conjugation,mode);
            if (!candidate || candidate<best) continue;
            if (candidate>best) {
                best=candidate;
                selected=action;
                ambiguous=false;
            } else if (!require_consensus) selected=action;
            else if (selected && strcmp(selected->lexeme.value,action->lexeme.value)) ambiguous=true;
            else if (!selected) selected=action;
        }
    }
    if (!selected || ambiguous) return NULL;
    *consumed=best;
    return &selected->lexeme;
}

static const ChatLexeme *japanese_style_adjective(const char *s, size_t n, size_t *consumed)
{
    const ChatLexeme *result = NULL;
    for (size_t i = 0; i < sizeof japanese_chat / sizeof *japanese_chat; ++i) {
        const ChatLexeme *candidate = &japanese_chat[i];
        size_t width = strlen(candidate->spelling);
        if (candidate->kind != MOD_STYLE || width < 3u || width > n || width < *consumed ||
            memcmp(candidate->spelling+width-3u,"く",3u) ||
            memcmp(s+width-3u,"い",3u) || memcmp(s,candidate->spelling,width-3u)) continue;
        result = candidate;
        *consumed = width;
    }
    return result;
}

static const ChatLexeme *japanese_chat_word(const char *s, size_t n, size_t *consumed,
                                           bool dialogue,bool shared_action_meanings,
                                           unsigned c50_revision,
                                           unsigned c70_revision)
{
    const ChatLexeme *word=NULL;
    if (c50_revision>=62u || c70_revision>=90u) {
        size_t best=*consumed;
        word=longer_chat_word_without_actions(s,n,&best,japanese_chat,
                                               sizeof japanese_chat/sizeof *japanese_chat);
        if (dialogue) {
            size_t matched=best;
            const ChatLexeme *next=longer_chat_word(s,n,&matched,japanese_dialogue,
                                                    sizeof japanese_dialogue/sizeof *japanese_dialogue);
            if (next) { word=next; best=matched; }
        }
        size_t matched=best;
        const ChatLexeme *fixed=longer_chat_word(s,n,&matched,japanese_chat_fixed_actions,
                                                  sizeof japanese_chat_fixed_actions/
                                                  sizeof *japanese_chat_fixed_actions);
        if (fixed) { word=fixed; best=matched; }
        matched=best;
        MdJapaneseVerbMatchMode mode=c50_revision>=62u || c70_revision>90u ?
                                    MD_JAPANESE_VERB_MATCH_PRODUCTIVE :
                                    MD_JAPANESE_VERB_MATCH_LEGACY_ACTION;
        const ChatLexeme *action=japanese_chat_action_word(
            s,n,&matched,mode,c50_revision>=62u || c70_revision>=99u,c70_revision);
        if (!action && (c50_revision>=62u || c70_revision>=96u) && dialogue) {
            char lemma[128];
            size_t frame_bytes=0u;
            if (md_language_japanese_verb_frame(s,n,lemma,sizeof lemma,&frame_bytes) &&
                frame_bytes>=matched) {
                const ChatLexeme *shared=english_chat_word_exact(lemma,strlen(lemma),dialogue,c70_revision);
                if (shared && english_chat_verb(shared->kind)) {
                    action=shared;
                    matched=frame_bytes;
                } else if (shared_action_meanings) {
                    const char *meaning=NULL;
                    if (md_language_english_verb_meaning(lemma,strlen(lemma),&meaning)) {
                        action=english_chat_action_for_meaning(
                            meaning,shared_action_meanings,c70_revision);
                        if (action) matched=frame_bytes;
                    }
                }
            }
        }
        if (action) { word=action; best=matched; }
        *consumed=best;
    } else {
        word=longer_chat_word(s,n,consumed,japanese_chat,
                              sizeof japanese_chat/sizeof *japanese_chat);
        if (dialogue) {
            const ChatLexeme *next=longer_chat_word(s,n,consumed,japanese_dialogue,
                                                    sizeof japanese_dialogue/sizeof *japanese_dialogue);
            if (next) word=next;
        }
        if (c70_revision>=82u) {
            const ChatLexeme *next=longer_chat_word(s,n,consumed,japanese_chat_c70_r82,
                                                    sizeof japanese_chat_c70_r82/sizeof *japanese_chat_c70_r82);
            if (next) word=next;
        }
    }
    const ChatLexeme *adjective = japanese_style_adjective(s,n,consumed);
    if (adjective) word = adjective;
    return word;
}

static uint32_t closing_quote(uint32_t c)
{
    switch (c) {
    case '\'': case '"': return c;
    case 0x2018u: return 0x2019u;
    case 0x201cu: return 0x201du;
    case 0x300cu: return 0x300du;
    case 0x300eu: return 0x300fu;
    default: return 0;
    }
}

typedef enum { QUOTE_FLAT, QUOTE_DOCUMENT_NAME, QUOTE_PREMISE, QUOTE_RELATION } QuoteMode;

static bool read_quote(const char *source,size_t n,size_t *at,uint32_t close,QuoteMode mode,
                       MdSurfaceSpan *span)
{
    uint32_t ends[32]={close};
    size_t begin=*at, depth=1u;
    bool corner=close==0x300du || close==0x300fu;
    while (*at<n) {
        size_t end=*at;
        uint32_t cp=rune(source,at), expected=ends[depth-1u];
        if (cp==expected) {
            if (--depth) continue;
            *span=(MdSurfaceSpan){begin,end};
            return true;
        }
        if (cp=='\\' && expected<0x80u && *at<n) {
            (void)rune(source,at);
            continue;
        }
        if (mode==QUOTE_FLAT || (!corner && mode!=QUOTE_RELATION)) continue;
        if (cp==0x300du || cp==0x300fu || (mode==QUOTE_RELATION && cp==0x201du)) return false;
        bool opener=cp==0x300cu || cp==0x300eu ||
                    (mode==QUOTE_RELATION && (cp=='"' || cp==0x2018u || cp==0x201cu));
        if (opener) {
            if (mode==QUOTE_DOCUMENT_NAME || depth==sizeof ends/sizeof *ends) return false;
            ends[depth++]=closing_quote(cp);
        }
    }
    return false;
}

static TokenKind punctuation(uint32_t c)
{
    switch (c) {
    case '+': case 0xff0bu: return PLUS;
    case '-': case 0x2212u: case 0xff0du: return MINUS;
    case '*': case 0x00d7u: case 0xff0au: return STAR;
    case '?': case 0xff1fu: return QUERY;
    case '.': case '!': case 0xff01u: return STOP;
    case ',': case ':': case 0xff0cu: case 0xff1au: return COMMA;
    default: return UNKNOWN;
    }
}

static size_t tokenize_quoted(const char *source, size_t n, Token *tokens, size_t token_limit,
                              bool enhanced, bool chat, bool dialogue, bool dialogue_r3, bool dialogue_r4,
                              bool dialogue_r13, unsigned c50_revision, unsigned c70_revision,
                              bool shared_action_meanings,QuoteMode quotes,bool *overflow)
{
    if (overflow) *overflow=false;
    size_t count = 0, at = 0;
    while (at < n) {
        size_t start = at;
        uint32_t c = rune(source,&at);
        if (surface_space(c)) continue;
        if (count == token_limit) {
            if (overflow) *overflow=true;
            return 0;
        }
        TokenKind kind = punctuation(c);
        const ChatLexeme *chat_word = NULL;
        if (enhanced && (c == ';' || c == 0xff1bu)) kind = SEPARATOR;
        uint32_t close = closing_quote(c);
        if (close) {
            MdSurfaceSpan content;
            if (!read_quote(source,n,&at,close,quotes,&content)) return 0;
            tokens[count++] = (Token){QUOTE,content,{start,at},NULL};
            continue;
        }
        if (surface_quantity_rune(c)) {
            kind = NUMBER;
            while (at < n) {
                size_t end = at;
                if (!surface_quantity_rune(rune(source,&end))) break;
                at = end;
            }
        } else if (letter(c)) {
            while (at < n) {
                unsigned char next = (unsigned char)source[at];
                if (letter(next) || digit(next) || next == '_') ++at;
                else if ((next == '-' || next == '.' || next == '\'') && at+1 < n &&
                         (letter((unsigned char)source[at+1]) || digit((unsigned char)source[at+1]))) ++at;
                else break;
            }
            kind = english_word(source+start,at-start,enhanced,c70_revision);
            if (chat) chat_word = english_chat_word(source+start,at-start,dialogue,
                                                    c50_revision,c70_revision,shared_action_meanings);
            if (dialogue_r13) {
                if (same_word(source+start,at-start,"thank") || same_word(source+start,at-start,"thanks"))
                    kind = GRATITUDE;
                else if (same_word(source+start,at-start,"helped")) kind = HELPFUL;
            }
        } else if (kind == UNKNOWN && c >= 0x80u) {
            size_t consumed = at-start;
            kind = japanese_word(source+start,n-start,&consumed,enhanced,c70_revision);
            if (chat) chat_word = japanese_chat_word(source+start,n-start,&consumed,dialogue,
                                                     shared_action_meanings,c50_revision,c70_revision);
            if (dialogue_r13 && !chat_word) {
                static const Lexeme social[] = {
                    {"ありがとうございます",GRATITUDE},{"ありがとう",GRATITUDE},
                    {"助かりました",HELPFUL},{"助かった",HELPFUL}
                };
                match_lexemes(source+start,n-start,social,sizeof(social)/sizeof(*social),&consumed,&kind);
            }
            at = start+consumed;
        }
        if (chat_word) kind = chat_word->kind;
        if (dialogue_r3 && kind == NAME) {
            static const char name[] = "条件";
            if (same_word(source+start,at-start,"condition")) kind = CONDITION_NAME;
            else if (n-start >= sizeof name-1 && !memcmp(source+start,name,sizeof name-1)) {
                at = start+sizeof name-1;
                kind = CONDITION_NAME;
            }
        }
        if (dialogue_r4 && c >= 0x80u && count && tokens[count-1].kind == QUOTE) {
            static const Lexeme roles[] = {
                {"と伝える",SUFFIX_MESSAGE},{"と知らせる",SUFFIX_MESSAGE},{"と案内する",SUFFIX_MESSAGE},
                {"よう頼む",SUFFIX_ACTION},{"よう依頼する",SUFFIX_ACTION},
                {"と頼む",SUFFIX_ACTION},{"と依頼する",SUFFIX_ACTION}
            };
            size_t matched = at-start;
            match_lexemes(source+start,n-start,roles,sizeof(roles)/sizeof(*roles),&matched,&kind);
            at = start+matched;
        }
        tokens[count++] = (Token){kind,{start,at},{start,at},chat_word ? chat_word->value : NULL};
    }
    return count;
}

static size_t tokenize(const char *source, size_t n, Token tokens[TOKEN_LIMIT],
                       bool enhanced, bool chat, bool dialogue, bool dialogue_r3, bool dialogue_r4,
                       bool dialogue_r13)
{
    return tokenize_quoted(source,n,tokens,TOKEN_LIMIT,enhanced,chat,dialogue,dialogue_r3,dialogue_r4,
                           dialogue_r13,0u,0u,false,QUOTE_FLAT,NULL);
}

static size_t tokenize_versioned_sized(const char *source,size_t n,Token *tokens,size_t token_limit,
                                       bool enhanced,bool chat,bool dialogue,bool dialogue_r3,bool dialogue_r4,
                                       bool dialogue_r13,unsigned c50_revision,unsigned c70_revision,
                                       bool shared_action_meanings,
                                       bool *overflow)
{
    return tokenize_quoted(source,n,tokens,token_limit,enhanced,chat,dialogue,dialogue_r3,dialogue_r4,
                           dialogue_r13,c50_revision,c70_revision,shared_action_meanings,QUOTE_FLAT,overflow);
}

static size_t tokenize_versioned(const char *source,size_t n,Token tokens[TOKEN_LIMIT],
                                 bool enhanced,bool chat,bool dialogue,bool dialogue_r3,bool dialogue_r4,
                                 bool dialogue_r13,unsigned c50_revision,unsigned c70_revision,
                                 bool shared_action_meanings)
{
    return tokenize_versioned_sized(source,n,tokens,TOKEN_LIMIT,enhanced,chat,dialogue,dialogue_r3,
                                    dialogue_r4,dialogue_r13,c50_revision,c70_revision,
                                    shared_action_meanings,NULL);
}

static TokenKind peek(const Cursor *c) { return c->at < c->end ? c->tokens[c->at].kind : END; }

static bool take(Cursor *c, TokenKind kind)
{
    if (peek(c) != kind) return false;
    ++c->at;
    return true;
}
static bool consume_addressed_auxiliary(Cursor *c)
{
    Cursor trial=*c;
    if (!take(&trial,AUXILIARY) || !take(&trial,YOU)) return false;
    *c=trial;
    return true;
}

static Cursor request_body(Cursor c)
{
    (void)take(&c,PLEASE);
    Cursor request=c;
    if (consume_addressed_auxiliary(&request)) {
        (void)take(&request,PLEASE);
        return request;
    }
    return c;
}

static bool take_what_is(Cursor *c, bool accept_contraction)
{
    Cursor candidate=*c;
    if (take(&candidate,WHAT_IS)) {
        if (!accept_contraction) return false;
    } else if (!take(&candidate,WHAT) || !take(&candidate,COPULA)) {
        return false;
    }
    *c=candidate;
    return true;
}

static bool identifier(const Cursor *c, MdSurfaceSpan span)
{
    return md_identifier(c->source+span.begin,span.end-span.begin);
}

static bool id_prefixed(const Cursor *c, MdSurfaceSpan span, const char *prefix)
{
    size_t length = strlen(prefix);
    return span.end-span.begin > length && identifier(c,span) &&
           !memcmp(c->source+span.begin,prefix,length) &&
           digit((unsigned char)c->source[span.begin+length]);
}

static bool token_is(const Cursor *c, size_t at, const char *word)
{
    if (at >= c->end) return false;
    MdSurfaceSpan span = c->tokens[at].span;
    return same_word(c->source+span.begin,span.end-span.begin,word);
}

static bool next_number_word(const Cursor *c, size_t at, uint64_t *out)
{
    if (at >= c->end || c->tokens[at].kind != NUMBER_WORD) return false;
    MdSurfaceSpan span = c->tokens[at].span;
    return number_token(c->source+span.begin,span.end-span.begin,out);
}

static bool surface_unsigned_number(const Cursor *c, size_t at, uint64_t *out)
{
    if (at>=c->end) return false;
    const Token *token=&c->tokens[at];
    if (token->kind==NUMBER_WORD)
        return number_token(c->source+token->span.begin,token->span.end-token->span.begin,out);
    if (token->kind!=NUMBER) return false;
    char canonical[22];
    if (!surface_integer(c->source+token->span.begin,token->span.end-token->span.begin,false,canonical))
        return false;
    uint64_t value=0;
    for (size_t i=0;canonical[i];++i) {
        unsigned digit_value=(unsigned)(canonical[i]-'0');
        if (value>(UINT64_MAX-digit_value)/10u) return false;
        value=value*10u+digit_value;
    }
    *out=value;
    return true;
}
static bool english_small(Cursor *c, uint64_t *out)
{
    uint64_t first, second;
    if (!next_number_word(c,c->at,&first) || first >= 100) return false;
    ++c->at;
    if (first >= 20 && first % 10 == 0 && next_number_word(c,c->at,&second) && second && second < 10) {
        first += second;
        ++c->at;
    }
    *out = first;
    return true;
}

static bool english_group(Cursor *c, bool allow_and, uint64_t *out)
{
    uint64_t value, next;
    if (!english_small(c,&value)) return false;
    if (value > 0 && value < 10 && next_number_word(c,c->at,&next) && next == 100) {
        ++c->at;
        value *= 100;
        Cursor remainder = *c;
        if (allow_and) (void)take(&remainder,AND);
        if (english_small(&remainder,&next) && next) {
            *c = remainder;
            value += next;
        }
    }
    *out = value;
    return true;
}

static bool english_integer(Cursor *c, bool negative, bool allow_and, char out[22])
{
    uint64_t limit = (uint64_t)INT64_MAX + (negative ? UINT64_C(1) : UINT64_C(0));
    uint64_t total = 0, previous_scale = UINT64_MAX;
    for (;;) {
        uint64_t group;
        if (!english_group(c,allow_and,&group)) return false;
        uint64_t scale;
        if (!next_number_word(c,c->at,&scale) || scale < 1000) {
            if (group > limit-total) return false;
            total += group;
            break;
        }
        if (!group || scale >= previous_scale || group > (limit-total)/scale) return false;
        total += group*scale;
        ++c->at;
        if (peek(c) != NUMBER_WORD && !(allow_and && peek(c) == AND &&
            c->at+1 < c->end && c->tokens[c->at+1].kind == NUMBER_WORD)) break;
        if (allow_and) (void)take(c,AND);
        previous_scale = scale;
    }
    int n = snprintf(out,22,negative && total ? "-%" PRIu64 : "%" PRIu64,total);
    return n > 0 && n < 22;
}

static bool result_reference(Cursor *c, MdSurfaceSpan *out)
{
    Cursor trial = *c;
    size_t first = trial.at;
    if (take(&trial,ANAPHOR)) {
        (void)take(&trial,RESULT);
    } else {
        (void)take(&trial,DEFINITE);
        if (take(&trial,LAST)) {
            if (!take(&trial,RESULT)) return false;
        } else if (!take(&trial,RESULT) || !dialogue_since(c,36u)) return false;
    }
    *out = (MdSurfaceSpan){trial.tokens[first].extent.begin,trial.tokens[trial.at-1].extent.end};
    *c = trial;
    return true;
}

typedef struct { const char *word, *id; } UnitAlias;
static const UnitAlias unit_alias[] = {
    {"kg","kg"}, {"kilogram","kg"}, {"kilograms","kg"}, {"キログラム","kg"},
    {"g","g"}, {"グラム","g"}, {"m","m"}, {"meter","m"}, {"meters","m"},
    {"metre","m"}, {"metres","m"}, {"メートル","m"},
    {"km","km"}, {"キロメートル","km"}, {"cm","cm"}, {"センチメートル","cm"},
    {"mm","mm"}, {"ミリメートル","mm"}, {"キロ","kilo-unspecified"},
    {"minute","minute"}, {"minutes","minute"}, {"分","minute"},
    {"second","second"}, {"seconds","second"}, {"秒","second"},
    {"hour","hour"}, {"hours","hour"}, {"時間","hour"}, {"day","day"}, {"days","day"}, {"日","day"},
    {"yen","yen"}, {"円","yen"}, {"dollar","dollar"}, {"dollars","dollar"}, {"ドル","dollar"},
    {"個","item"}, {"枚","flat-item"}, {"本","long-item"}, {"冊","volume"},
    {"人","person"}, {"person","person"}, {"people","person"}
};

static const char *unit_id(const Cursor *c, size_t i)
{
    for (size_t k = 0; k < sizeof unit_alias / sizeof *unit_alias; ++k) {
        const char *word=unit_alias[k].word;
        if (c->profile.c70_revision<103u &&
            (!strcmp(word,"day") || !strcmp(word,"days") || !strcmp(word,"person") ||
             !strcmp(word,"people") || !strcmp(word,"日"))) continue;
        if (token_is(c,i,word)) return unit_alias[k].id;
    }
    return NULL;
}

static bool english_count_head(Cursor *c, MdSurfaceSpan *head);
static bool name_character(uint32_t cp);

static bool count_operand_head(Cursor *c, MdSurfaceSpan *head)
{
    if (english_count_head(c,head)) return true;
    /* This shape records that a literal number has a count label. Unit
       equivalence and arithmetic adoption stay on the normal path. */
    size_t begin = c->at;
    for (size_t n = 0; n < 8u && (peek(c) == NAME || peek(c) == DOCUMENT); ++n) {
        MdSurfaceSpan part = c->tokens[c->at].span;
        if ((unsigned char)c->source[part.begin] < 0x80u ||
            (c->at > begin && c->tokens[c->at-1u].extent.end != part.begin)) break;
        size_t at = part.begin;
        bool nominal = true;
        while (at < part.end)
            if (!name_character(rune(c->source,&at))) { nominal = false; break; }
        if (!nominal) break;
        ++c->at;
    }
    if (c->at == begin) return false;
    *head = (MdSurfaceSpan){c->tokens[begin].span.begin,c->tokens[c->at-1u].span.end};
    return true;
}

static bool operand(Cursor *c, MdSurfaceOperand *out, bool allow_and)
{
    size_t first = c->at;
    bool negative = take(c,MINUS) || take(c,SIGN_MINUS);
    bool positive = !negative && (take(c,PLUS) || take(c,SIGN_PLUS));
    if (peek(c) == END) return false;
    if (c->enhanced && peek(c) == NUMBER_WORD) {
        if (!english_integer(c,negative,allow_and,out->integer)) return false;
    } else if (c->enhanced && !negative && !positive && result_reference(c,&out->reference)) {
        out->reference_kind = MD_SURFACE_REFERENCE_LATEST;
    } else {
        const Token *t = &c->tokens[c->at++];
        if (t->kind == NUMBER) {
            if (!surface_integer(c->source+t->span.begin,t->span.end-t->span.begin,
                                 negative,out->integer)) return false;
        } else if (!negative && !positive && id_prefixed(c,t->span,"judgment-")) {
            out->reference = t->span;
            out->reference_kind = MD_SURFACE_REFERENCE_ID;
        } else return false;
    }
    if (peek(c) == UNIT || (dialogue_since(c,15u) && token_is(c,c->at,"枚"))) {
        out->unit = c->tokens[c->at++].span;
        if (c->enhanced) out->unit_id = unit_id(c,c->at-1);
        if (dialogue_since(c,15u) && out->unit_id && !out->reference.end)
            out->quantity_span = (MdSurfaceSpan){c->tokens[first].extent.begin,c->tokens[c->at-1].extent.end};
    } else if (c->quantity_shape && out->integer[0]) {
        (void)count_operand_head(c,&out->unit);
    }
    return true;
}

static const char *operation(TokenKind kind)
{
    switch (kind) {
    case PLUS: case SIGN_PLUS: case ADD: return "加算";
    case MINUS: case SIGN_MINUS: case SUBTRACT: return "減算";
    case STAR: case MULTIPLY: case PRODUCT: return "乗算";
    default: return NULL;
    }
}

static bool complete_arithmetic(Cursor *c, MdSurface *out)
{
    if (take(c,OBJECT)) {
        if (!take(c,CALCULATE) && !take(c,NOWANT)) return false;
        if (c->tokens[c->at-1].kind == NOWANT) out->negative_request = true;
    } else if (take(c,TOPIC)) {
        if (take(c,WHAT)) (void)take(c,COPULA);
        else if (!dialogue_since(c,13u) || peek(c) != QUERY) return false;
    }
    if (dialogue_since(c,15u) && token_is(c,c->at,"と") && token_is(c,c->at+1,"何")) {
        c->at += 2;
        const char *asked = unit_id(c,c->at);
        if (!asked || (!c->quantity_shape && (!out->left.unit_id || !out->right.unit_id ||
            strcmp(asked,out->left.unit_id) || strcmp(asked,out->right.unit_id)))) return false;
        ++c->at;
        (void)take(c,COPULA);
    }
    if (take(c,NOWANT)) out->negative_request = true;
    (void)take(c,PLEASE);
    (void)take(c,QUERY);
    if (!take(c,QUERY)) (void)take(c,STOP);
    if (peek(c) != END) return false;
    MdSurfaceSpan left = out->left.reference, right = out->right.reference;
    if (left.end && right.end && (out->left.reference_kind != out->right.reference_kind ||
        (out->left.reference_kind != MD_SURFACE_REFERENCE_LATEST &&
         (left.end-left.begin != right.end-right.begin ||
          memcmp(c->source+left.begin,c->source+right.begin,left.end-left.begin))))) return false;
    out->kind = MD_SURFACE_ARITHMETIC;
    return true;
}

static void previous_operand(MdSurfaceOperand *out, MdSurfaceSpan span)
{
    *out = (MdSurfaceOperand){0};
    out->reference = span;
    out->reference_kind = MD_SURFACE_REFERENCE_LATEST;
}

static bool prefix_arithmetic(Cursor c, MdSurface *out, bool allow_and)
{
    TokenKind mode = peek(&c);
    if (mode != ADD && mode != SUBTRACT && mode != MULTIPLY) return false;
    MdSurfaceSpan verb = c.tokens[c.at++].span;
    out->operation = operation(mode);
    Cursor start = c;
    if (operand(&c,&out->left,allow_and)) {
        TokenKind join = peek(&c);
        if ((mode == ADD && (join == AND || join == TO)) ||
            (mode == SUBTRACT && join == FROM) || (mode == MULTIPLY && (join == BY || join == AND))) {
            ++c.at;
            if (!operand(&c,&out->right,true)) return false;
            if (mode == SUBTRACT || (mode == ADD && join == TO)) {
                MdSurfaceOperand left = out->left;
                out->left = out->right;
                out->right = left;
            }
            return complete_arithmetic(&c,out);
        }
    }
    if (!c.implicit_result) return false;
    c = start;
    if (mode == MULTIPLY) (void)take(&c,BY);
    previous_operand(&out->left,verb);
    out->right = (MdSurfaceOperand){0};
    return operand(&c,&out->right,true) && complete_arithmetic(&c,out);
}

static bool arithmetic(Cursor c, MdSurface *out)
{
    c=request_body(c);
    if (take(&c,DO)) {
        if (!take(&c,NOT)) return false;
        out->negative_request = true;
    }
    if (take(&c,NOWANT)) out->negative_request = true;
    (void)take(&c,PLEASE);
    if (take(&c,WHAT) && !take(&c,COPULA)) return false;
    (void)take(&c,WHAT_IS);
    (void)take(&c,CALCULATE);
    MdSurface trial = *out;
    if (prefix_arithmetic(c,&trial,false)) { *out = trial; return true; }
    if (c.enhanced) {
        trial = *out;
        if (prefix_arithmetic(c,&trial,true)) { *out = trial; return true; }
    }
    if (!operand(&c,&out->left,true)) return false;
    TokenKind link = peek(&c);
    if (link == END) return false;
    ++c.at;
    if (link == OBJECT && c.implicit_result) {
        out->right = out->left;
        MdSurfaceSpan verb = c.tokens[c.at-1].span;
        previous_operand(&out->left,verb);
        out->operation = operation(peek(&c));
        if (!out->operation) return false;
        ++c.at;
    } else if (link == AND || link == TO || link == FROM) {
        if (!operand(&c,&out->right,true) || !take(&c,OBJECT)) return false;
        TokenKind op = peek(&c);
        if ((link == FROM && op != SUBTRACT) || (link == TO && op != ADD) ||
            (link == AND && op != ADD && op != MULTIPLY)) return false;
        out->operation = operation(op);
        ++c.at;
    } else {
        out->operation = operation(link);
        if (!out->operation || (link == PRODUCT && !take(&c,BY)) ||
            !operand(&c,&out->right,true)) return false;
    }
    return complete_arithmetic(&c,out);
}

static bool name(Cursor *c, MdSurfaceSpan *out)
{
    if (peek(c) == END) return false;
    MdSurfaceSpan span = c->tokens[c->at++].span;
    if (!identifier(c,span)) return false;
    *out = span;
    return true;
}

static bool name_character(uint32_t cp)
{
    return letter(cp) || digit(cp) || cp == '-' || cp == '_' || cp == '.' ||
           (cp >= 0x3041u && cp <= 0x30ffu) || (cp >= 0x3400u && cp <= 0x9fffu) ||
           (cp >= 0xf900u && cp <= 0xfaffu) || (cp >= 0x20000u && cp <= 0x323afu) ||
           cp == 0x3005u;
}

static bool exact_name(const Cursor *c, MdSurfaceSpan span, bool quoted)
{
    if (identifier(c,span)) return true;
    if (span.end-span.begin > MD_ID_LIMIT || span.begin == span.end) return false;
    size_t at = span.begin;
    bool substantive = false;
    while (at < span.end) {
        uint32_t cp = rune(c->source,&at);
        if (!name_character(cp) && !(quoted && (cp == ' ' || cp == 0x3000u))) return false;
        substantive |= cp >= 0x80u || letter(cp) || digit(cp);
    }
    return substantive;
}

static bool name_segment(Cursor c, MdSurfaceSpan *out)
{
    if (c.at == c.end) return false;
    bool single = c.end-c.at == 1;
    const Token *first = &c.tokens[c.at];
    if (single && (first->kind == WHAT || first->kind == ANAPHOR)) return false;
    bool quoted = single && first->kind == QUOTE;
    MdSurfaceSpan span = {first->span.begin,c.tokens[c.end-1].span.end};
    if (!exact_name(&c,span,quoted)) return false;
    *out = span;
    return true;
}

static bool current_name(Cursor *c, MdSurfaceSpan *out)
{
    if (!c->enhanced || peek(c) == END) return name(c,out);
    Cursor segment = *c;
    segment.end = c->at+1;
    const Token *first = &c->tokens[c->at];
    if (first->kind != QUOTE && (unsigned char)c->source[first->span.begin] >= 0x80u) {
        while (segment.end < c->end) {
            const Token *next = &c->tokens[segment.end];
            if (c->tokens[segment.end-1].extent.end != next->extent.begin ||
                next->kind == QUERY || next->kind == STOP) break;
            ++segment.end;
        }
    }
    if (!name_segment(segment,out)) return false;
    c->at = segment.end;
    return true;
}

static bool japanese_relation(Cursor c, MdSurface *out)
{
    while (c.end > c.at && c.tokens[c.end-1].kind == STOP) --c.end;
    if (c.end == c.at || c.tokens[c.end-1].kind != QUERY) return false;
    while (c.end > c.at && c.tokens[c.end-1].kind == QUERY) --c.end;
    if (c.end == c.at) return false;
    TokenKind terminal = c.tokens[c.end-1].kind;
    out->negative_relation = terminal == NOT_COPULA;
    if (terminal == NOT_COPULA || terminal == COPULA) --c.end;
    if (c.end < c.at+3) return false;
    bool found = false;
    for (size_t i = c.at+1; i+1 < c.end; ++i) {
        if (c.tokens[i].kind != TOPIC) continue;
        Cursor subject = c, object = c;
        subject.end = i;
        object.at = i+1;
        MdSurfaceSpan a, b;
        if (!name_segment(subject,&a) || !name_segment(object,&b)) continue;
        if (found) return false;
        found = true;
        out->subject = a;
        out->object = b;
    }
    return found;
}

static bool relation(Cursor c, MdSurface *out)
{
    if (peek(&c) == COPULA || peek(&c) == NOT_COPULA) {
        out->negative_relation = take(&c,NOT_COPULA);
        if (!out->negative_relation) (void)take(&c,COPULA);
        if (!current_name(&c,&out->subject)) return false;
        if (!out->negative_relation) out->negative_relation = take(&c,NOT);
        (void)take(&c,ARTICLE);
        if (!current_name(&c,&out->object)) return false;
        (void)take(&c,QUERY);
        if (c.enhanced) (void)take(&c,STOP);
    } else if (c.enhanced) {
        if (!japanese_relation(c,out)) return false;
        c.at = c.end;
    } else {
        if (!name(&c,&out->subject) || !take(&c,TOPIC) || !name(&c,&out->object)) return false;
        out->negative_relation = take(&c,NOT_COPULA);
        if (!out->negative_relation) (void)take(&c,COPULA);
        if (!take(&c,QUERY)) return false;
        (void)take(&c,QUERY);
        (void)take(&c,STOP);
    }
    if (peek(&c) != END) return false;
    out->kind = MD_SURFACE_RELATION;
    return true;
}

static bool document_object(Cursor *c, MdSurface *out)
{
    size_t start = c->at;
    (void)take(c,DEFINITE);
    bool reference = take(c,ANAPHOR) || take(c,LAST);
    bool noun = take(c,DOCUMENT);
    if (!noun) {
        Cursor qualified = *c;
        bool modifier = false;
        while (peek(&qualified) == NAME || peek(&qualified) == TERM_OF) {
            ++qualified.at;
            modifier = true;
        }
        if (modifier && take(&qualified,DOCUMENT)) {
            *c = qualified;
            noun = true;
        }
    }
    if (peek(c) != END) {
        const Token *t = &c->tokens[c->at];
        if (t->kind != QUOTE && id_prefixed(c,t->span,"evidence-")) {
            out->document_reference = MD_SURFACE_REFERENCE_ID;
            out->object = t->span;
            ++c->at;
            return true;
        }
        if (!noun && !reference && t->kind == QUOTE && t->span.end > t->span.begin) {
            out->object = t->span;
            ++c->at;
            return true;
        }
    }
    if (!noun && !reference) return false;
    out->document_reference = MD_SURFACE_REFERENCE_LATEST;
    out->object = (MdSurfaceSpan){c->tokens[start].extent.begin,c->tokens[c->at-1].extent.end};
    return true;
}

static bool document_request(Cursor c, MdSurface *out)
{
    c=request_body(c);
    if (take(&c,DO)) {
        if (!take(&c,NOT)) return false;
        out->negative_request = true;
    }
    if (take(&c,NOWANT)) out->negative_request = true;
    (void)take(&c,PLEASE);
    if (take(&c,QUOTE_VERB)) {
        if (!document_object(&c,out)) return false;
    } else {
        if (!document_object(&c,out) || !take(&c,OBJECT)) return false;
        if (!take(&c,QUOTE_VERB)) {
            if (!take(&c,NO_QUOTE_VERB)) return false;
            out->negative_request = true;
        }
    }
    (void)take(&c,PLEASE);
    (void)take(&c,QUERY);
    (void)take(&c,STOP);
    if (peek(&c) != END) return false;
    out->kind = MD_SURFACE_DOCUMENT;
    out->operation = "引用";
    return true;
}

static bool following_text_target(Cursor c)
{
    (void)take(&c,DEFINITE);
    if (!take(&c,FOLLOWING)) return false;
    (void)take(&c,TERM_OF);
    if (c.at<c.end && c.tokens[c.at].kind==NAME) ++c.at;
    (void)take(&c,OBJECT);
    return peek(&c)==END;
}

static bool chat_target(Cursor c, MdSurfaceSpan *span, MdSurfaceTargetKind *kind, bool topic)
{
    if (c.at == c.end) return false;
    const Token *first = &c.tokens[c.at];
    if (c.end-c.at == 1 && first->kind == QUOTE) {
        if (first->span.end == first->span.begin) return false;
        *span = first->span;
        *kind = topic ? MD_SURFACE_TARGET_TOPIC : MD_SURFACE_TARGET_TEXT;
        return true;
    }
    if (following_text_target(c)) {
        *span = (MdSurfaceSpan){first->extent.begin,c.tokens[c.end-1u].extent.end};
        *kind = MD_SURFACE_TARGET_TEXT;
        return true;
    }
    Cursor reference = c;
    (void)take(&reference,DEFINITE);
    if (reference.end-reference.at == 1 && id_prefixed(&reference,reference.tokens[reference.at].span,"judgment-")) {
        *span = reference.tokens[reference.at].span;
        *kind = MD_SURFACE_TARGET_JUDGMENT_ID;
        return true;
    }
    MdSurfaceSpan prior;
    if (result_reference(&reference,&prior) && peek(&reference) == END) {
        *span = prior;
        *kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
        return true;
    }
    if (dialogue_since(&c,35u) && c.end-c.at == 1u && first->kind == ANAPHOR) {
        *span = first->span;
        *kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
        return true;
    }
    MdSurface source = {0};
    reference = c;
    if (document_object(&reference,&source) && peek(&reference) == END && source.document_reference) {
        *span = source.object;
        *kind = source.document_reference == MD_SURFACE_REFERENCE_ID ? MD_SURFACE_TARGET_DOCUMENT_ID :
                                                                       MD_SURFACE_TARGET_LATEST_DOCUMENT;
        return true;
    }
    if (first->kind == ANAPHOR && c.end-c.at > 1u) {
        for (size_t i = c.at+1u; i < c.end; ++i) {
            TokenKind token = c.tokens[i].kind;
            if (token == QUOTE || token == SEPARATOR || token == STOP || token == QUERY ||
                token == IF || token == UNLESS || token == GUARD_END || token == THEN ||
                token == ALSO || token == TEMPORAL || token == CHAT_ACTION) return false;
        }
        *span = (MdSurfaceSpan){first->extent.begin,c.tokens[c.end-1].extent.end};
        *kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
        return true;
    }

    if (first->kind == CHAT_ACTION && c.end-c.at > 1) return false;
    for (size_t i = c.at; i < c.end; ++i) {
        TokenKind token = c.tokens[i].kind;
        if (token == SEPARATOR || token == STOP || token == QUERY || token == IF || token == UNLESS ||
            token == GUARD_END || token == THEN || token == ALSO || token == TEMPORAL) return false;
        if (i > c.at && (token == AND || token == COMMA) && i+1 < c.end &&
            c.tokens[i+1].kind == CHAT_ACTION) return false;
    }
    *span = (MdSurfaceSpan){first->extent.begin,c.tokens[c.end-1].extent.end};
    *kind = MD_SURFACE_TARGET_TOPIC;
    return true;
}

static bool chat_translation_target(Cursor c, MdSurface *out)
{
    if (chat_target(c,&out->object,&out->object_kind,false)) {
        if (out->object_kind == MD_SURFACE_TARGET_TOPIC)
            out->object_kind = MD_SURFACE_TARGET_TEXT;
        return true;
    }
    if (c.at == c.end) return false;
    for (size_t i = c.at; i < c.end; ++i) {
        TokenKind token = c.tokens[i].kind;
        if ((token == AND || token == COMMA || token == ALSO) && i+1u < c.end &&
            c.tokens[i+1u].kind == CHAT_ACTION) return false;
    }
    out->object = (MdSurfaceSpan){c.tokens[c.at].extent.begin,c.tokens[c.end-1u].extent.end};
    out->object_kind = MD_SURFACE_TARGET_TEXT;
    return true;
}

static bool chat_amount(Cursor *c, size_t *out);

static bool numbered_id(const Cursor *c, size_t at, const char *prefix, bool part)
{
    if (at >= c->end || c->tokens[at].kind == QUOTE) return false;
    MdSurfaceSpan span = c->tokens[at].span;
    size_t offset = span.begin+strlen(prefix);
    if (!id_prefixed(c,span,prefix) || c->source[offset] == '0') return false;
    size_t digit_start = offset;
    while (offset < span.end && digit((unsigned char)c->source[offset])) ++offset;
    if (offset-digit_start > 10) return false;
    return offset == span.end || (part && c->source[offset] == '.' &&
        md_identifier(c->source+offset+1,span.end-offset-1));
}

static bool take_numbered_id(Cursor *c, const char *prefix, bool part, MdSurfaceSpan *out)
{
    if (!numbered_id(c,c->at,prefix,part)) return false;
    *out = c->tokens[c->at++].span;
    return true;
}

static bool take_condition_id(Cursor *c, MdSurfaceSpan *out)
{
    (void)take(c,CONDITION_NAME);
    return take_numbered_id(c,"condition-",false,out);
}

static bool record_id(const Cursor *c,size_t at)
{
    if (at>=c->end) return false;
    MdSurfaceSpan span=c->tokens[at].span;
    size_t dash=span.begin;
    while (dash<span.end && c->source[dash]!='-') ++dash;
    if (dash==span.begin || dash+1u>=span.end || c->source[dash+1u]=='0') return false;
    for (size_t i=span.begin;i<dash;++i)
        if (!((c->source[i]>='a' && c->source[i]<='z') ||
              (c->source[i]>='0' && c->source[i]<='9') || c->source[i]=='_')) return false;
    for (size_t i=dash+1u;i<span.end;++i)
        if (c->source[i]<'0' || c->source[i]>'9') return false;
    return md_identifier(c->source+span.begin,span.end-span.begin);
}

static bool take_record_id(Cursor *c,MdSurfaceSpan *out)
{
    if (!record_id(c,c->at)) return false;
    *out=c->tokens[c->at++].span;
    return true;
}

static bool natural_condition_replacement(Cursor c, MdSurface *out)
{
    Cursor expression=c;
    size_t first=0,last=0;
    bool action_first=take(&expression,REPLACE) || take(&expression,SWITCH);
    if (action_first) {
        (void)take(&expression,ANAPHOR);
        (void)take(&expression,DEFINITE);
        if (!take(&expression,CONDITION_NAME) ||
            (!take(&expression,MOD_WITH) && !take(&expression,TO))) return false;
        first=expression.at;
        last=expression.end;
    } else {
        if (!take(&expression,ANAPHOR)) (void)take(&expression,DEFINITE);
        if (!take(&expression,CONDITION_NAME) || !take(&expression,OBJECT)) return false;
        first=expression.at;
        if (expression.end < first+2u) return false;
        TokenKind action=expression.tokens[expression.end-1u].kind;
        if ((action!=REPLACE && action!=SWITCH) ||
            expression.tokens[expression.end-2u].kind!=TO) return false;
        last=expression.end-2u;
    }
    if (first>=last) return false;
    out->condition=(MdSurfaceSpan){expression.tokens[first].extent.begin,
                                   expression.tokens[last-1u].extent.end};
    out->condition_revision_request=true;
    out->operation="訂正";
    out->comparison_kind=MD_SURFACE_TARGET_CONDITION_ID;
    return true;
}

static bool dialogue_condition_replacement(Cursor c, MdSurface *out)
{
    if (natural_condition_replacement(c,out)) return true;
    if (take(&c,REPLACE) || take(&c,SWITCH)) {
        if (!take_condition_id(&c,&out->comparison) || (!take(&c,MOD_WITH) && !take(&c,TO)) ||
            !take_condition_id(&c,&out->object) ||
            (!take(&c,MOD_IN) && !take(&c,AUDIENCE) && !take(&c,FOR)) ||
            !take_numbered_id(&c,"judgment-",true,&out->correction_judgment)) return false;
    } else {
        if (!take_numbered_id(&c,"judgment-",true,&out->correction_judgment) || !take(&c,TERM_OF) ||
            !take_condition_id(&c,&out->comparison) || !take(&c,OBJECT) ||
            !take_condition_id(&c,&out->object) || !take(&c,TO) ||
            (!take(&c,REPLACE) && !take(&c,SWITCH))) return false;
    }
    if (peek(&c) != END) return false;
    out->operation = "訂正";
    out->comparison_kind = out->object_kind = MD_SURFACE_TARGET_CONDITION_ID;
    return true;
}

static bool dialogue_cancel(Cursor c,MdSurface *out)
{
    bool verb_first=take(&c,CANCEL);
    if (verb_first) {
        (void)take(&c,DEFINITE);
        (void)take(&c,CONDITION_NAME);
        if (!take_record_id(&c,&out->object)) return false;
    } else {
        if (!take_record_id(&c,&out->object)) return false;
        (void)take(&c,OBJECT);
        if (!take(&c,CANCEL)) return false;
    }
    if (c.at!=c.end) return false;
    out->operation="取消";
    out->object_kind=MD_SURFACE_TARGET_RECORD_ID;
    return true;
}

static bool dialogue_cancel_request(Cursor c,MdSurface *out)
{
    bool interrogative=trim_request_suffix(&c,NULL);
    (void)take(&c,PLEASE);
    if (c.at==c.end || interrogative) return false;
    return dialogue_cancel(c,out);
}

static bool candidate_ordinal(Cursor c, bool allow_number, size_t *out)
{
    (void)take(&c,DEFINITE);
    bool option_word = take(&c,ORDINAL_END);
    if (option_word) (void)take(&c,TERM_OF);
    size_t amount = 0;
    if (token_is(&c,c.at,"first")) { ++c.at; amount = 1; }
    else if (token_is(&c,c.at,"second")) { ++c.at; amount = 2; }
    else if (peek(&c) == ORDINAL) {
        const char *value = c.tokens[c.at++].value;
        for (size_t i = 0; value[i]; ++i) amount = amount*10u + (size_t)(value[i]-'0');
    } else {
        bool ordinal_prefix = token_is(&c,c.at,"第");
        if (ordinal_prefix) ++c.at;
        if (!chat_amount(&c,&amount)) return false;
        if (c.at < c.end && c.tokens[c.at-1].extent.end == c.tokens[c.at].extent.begin) {
            size_t rem = amount%100u, last = amount%10u;
            const char *suffix = rem >= 11u && rem <= 13u ? "th" :
                                 last == 1u ? "st" : last == 2u ? "nd" : last == 3u ? "rd" : "th";
            if (token_is(&c,c.at,suffix)) { ++c.at; ordinal_prefix = true; }
        }
        if (take(&c,ORDINAL_END)) ordinal_prefix = true;
        if (!ordinal_prefix && !option_word && !allow_number) return false;
    }
    if (token_is(&c,c.at,"one")) ++c.at;
    else (void)take(&c,ORDINAL_END);
    if (c.at != c.end || amount > MD_MAX_TURNS) return false;
    *out = amount;
    return true;
}

static bool reply_value(Cursor c, bool explicit_question, MdSurface *out)
{
    if (c.at == c.end) return false;
    if (candidate_ordinal(c,explicit_question,&out->selection)) return true;

    Cursor actual = c;
    (void)take(&actual,DEFINITE);
    (void)take(&actual,DOCUMENT);
    bool one = actual.end-actual.at == 1;
    if (one && (numbered_id(&actual,actual.at,"evidence-",false) ||
                numbered_id(&actual,actual.at,"judgment-",true))) {
        out->object = actual.tokens[actual.at].span;
        out->object_kind = numbered_id(&actual,actual.at,"evidence-",false) ?
                           MD_SURFACE_TARGET_DOCUMENT_ID : MD_SURFACE_TARGET_JUDGMENT_ID;
        return true;
    }
    /* A quoted answer supplies one complete payload. Surrounding words or
       additional quotations may have different speakers or roles. */
    if (dialogue_since(&c,18u) && c.end-c.at > 1)
        for (size_t i = c.at; i < c.end; ++i)
            if (c.tokens[i].kind == QUOTE) return false;
    return explicit_question && chat_target(c,&out->object,&out->object_kind,false);
}

static bool dialogue_reply(Cursor c, MdSurface *out)
{
    bool requested = take(&c,REPLY);
    if (!requested && token_is(&c,c.at,"answer")) { ++c.at; requested = true; }
    if (!requested) requested = take(&c,CHOOSE);
    if (c.at < c.end && (c.tokens[c.end-1].kind == CHOOSE || c.tokens[c.end-1].kind == REPLY)) {
        --c.end;
        if (c.at < c.end && (c.tokens[c.end-1].kind == OBJECT || c.tokens[c.end-1].kind == AND)) --c.end;
        requested = true;
    }
    if (requested) (void)take(&c,TO);
    if ((peek(&c) == AUDIENCE || peek(&c) == FOR) && numbered_id(&c,c.at+1,"question-",true)) ++c.at;
    bool explicit_question = numbered_id(&c,c.at,"question-",true);
    if (explicit_question) {
        out->question = c.tokens[c.at++].span;
        if (!take(&c,COMMA) && !take(&c,MOD_WITH) && !take(&c,TO) && !take(&c,TOPIC))
            (void)take(&c,COPULA);
    } else if (requested) (void)take(&c,MOD_WITH);
    Cursor language = c;
    (void)take(&language,MOD_IN);
    if ((requested || explicit_question) && peek(&language) == MOD_LANGUAGE) {
        const char *locale = language.tokens[language.at++].value;
        (void)take(&language,MOD_IN);
        if (language.at != language.end) return false;
        out->output_locale = locale;
    } else if (!reply_value(c,explicit_question || (dialogue_since(&c,4u) && requested),out)) return false;
    out->operation = "確認回答";
    return true;
}

static bool dialogue_topic(Cursor c, MdSurface *out)
{
    bool named = false;
    if (take(&c,SWITCH)) {
        (void)take(&c,DEFINITE);
        named = take(&c,TOPIC_NAME);
    } else if (take(&c,NEW_TOPIC)) {
        named = take(&c,TOPIC_NAME) || token_is(&c,c.at-1,"話題転換");
    } else if (take(&c,TOPIC_NAME)) {
        named = take(&c,COMMA);
        if (!named && take(&c,OBJECT) && c.at < c.end && c.tokens[c.end-1].kind == SWITCH) {
            named = true;
            --c.end;
            if (c.at < c.end && c.tokens[c.end-1].kind == TO) --c.end;
        }
    }
    if (!named) return false;
    (void)take(&c,TO);
    (void)take(&c,COMMA);
    if (c.at < c.end && !chat_target(c,&out->object,&out->object_kind,true)) return false;
    out->operation = "話題転換";
    return true;
}

static MdSurfaceTargetKind correction_reference_kind(MdSurfaceTargetKind kind)
{
    if (kind == MD_SURFACE_TARGET_DOCUMENT_ID) return MD_SURFACE_TARGET_DOCUMENT_ID;
    if (kind == MD_SURFACE_TARGET_JUDGMENT_ID || kind == MD_SURFACE_TARGET_LATEST_JUDGMENT)
        return MD_SURFACE_TARGET_JUDGMENT_ID;
    return MD_SURFACE_TARGET_NONE;
}

static bool dialogue_replacement(Cursor c, MdSurface *out)
{
    bool verb = take(&c,REPLACE) || take(&c,SWITCH);
    bool suffix = c.at < c.end && (c.tokens[c.end-1].kind == REPLACE ||
                                   (c.profile.role_replacements && c.tokens[c.end-1].kind == SWITCH));
    bool alternative = c.at < c.end && c.tokens[c.end-1].kind == INSTEAD;
    bool leading = take(&c,INSTEAD);
    if (suffix || alternative) --c.end;
    if (leading) (void)take(&c,COMMA);
    if (leading || alternative) (void)take(&c,CHOOSE);
    bool role_question=c.at<c.end &&
        (c.tokens[c.at].kind==WHO || c.tokens[c.at].kind==WHAT ||
         c.tokens[c.at].kind==WHICH || c.tokens[c.at].kind==WHERE);
    bool role_replacement=c.profile.role_replacements && role_question && (verb || suffix);
    size_t split_count=c.end-c.at>=3u ? c.end-c.at-2u : 0u;
    for (size_t offset=0; offset<split_count; ++offset) {
        size_t i=role_replacement ? c.end-2u-offset : c.at+1u+offset;
        TokenKind kind = c.tokens[i].kind;
        if (kind != INSTEAD && (!verb && !suffix)) continue;
        if (kind != MOD_WITH && kind != OBJECT && kind != TO && kind != INSTEAD && kind != COMMA) continue;
        Cursor previous = c, replacement = c;
        previous.end = i;
        replacement.at = i+1;
        if (kind == INSTEAD && previous.end-previous.at > 1 && previous.tokens[previous.end-1].kind == TERM_OF)
            --previous.end;
        if (suffix && replacement.at < replacement.end && replacement.tokens[replacement.end-1].kind == TO)
            --replacement.end;
        Cursor question_target=previous;
        if (role_replacement && question_target.end>question_target.at &&
            question_target.tokens[question_target.end-1u].kind==QUERY) --question_target.end;
        MdSurface trial = *out;
        if (chat_target(question_target,&trial.comparison,&trial.comparison_kind,false) &&
            chat_target(replacement,&trial.object,&trial.object_kind,false)) {
            if (role_replacement) {
                trial.kind=MD_SURFACE_CHAT;
                trial.operation="書換え";
                trial.role_question=(MdSurfaceSpan){previous.tokens[previous.at].extent.begin,
                                                    previous.tokens[previous.end-1u].extent.end};
                trial.role_replacement=trial.object;
                trial.object=(MdSurfaceSpan){0};
                trial.object_kind=MD_SURFACE_TARGET_LATEST_JUDGMENT;
                trial.comparison=(MdSurfaceSpan){0};
                trial.comparison_kind=MD_SURFACE_TARGET_NONE;
                trial.after_previous=true;
                *out=trial;
                return true;
            }
            /* A correction may name the prior judgment by its stable ID or
               by the shared latest-judgment reference. The replacement stays
               explicit so the core can preserve the original source and basis. */
            MdSurfaceTargetKind old_target_kind=correction_reference_kind(trial.comparison_kind);
            MdSurfaceTargetKind new_target_kind=correction_reference_kind(trial.object_kind);
            if (dialogue_since(&c,34u) &&
                (old_target_kind == MD_SURFACE_TARGET_NONE || old_target_kind != new_target_kind ||
                 (trial.object_kind != MD_SURFACE_TARGET_DOCUMENT_ID &&
                  trial.object_kind != MD_SURFACE_TARGET_JUDGMENT_ID))) continue;
            trial.operation = "訂正";
            *out = trial;
            return true;
        }
    }
    if (dialogue_since(&c,34u) || (!verb && !suffix && !alternative && !leading) || !reply_value(c,false,out))
        return false;
    out->operation = "訂正";
    return true;
}

static bool dialogue_request(Cursor c, MdSurface *out)
{
    MdSurface trial = *out;
    if (dialogue_cancel_request(c,&trial)) {
        trial.kind=MD_SURFACE_DIALOGUE;
        *out=trial;
        return true;
    }
    bool interrogative=trim_request_suffix(&c,NULL);
    (void)take(&c,PLEASE);
    if (c.at == c.end || interrogative) return false;
    trial = *out;
    if (dialogue_since(&c,3u) && dialogue_condition_replacement(c,&trial)) {
        trial.kind = MD_SURFACE_DIALOGUE;
        *out = trial;
        return true;
    }
    trial = *out;
    if (!dialogue_topic(c,&trial)) {
        trial = *out;
        if (!dialogue_replacement(c,&trial)) {
            trial = *out;
            if (!dialogue_reply(c,&trial)) return false;
        }
    }
    if (trial.kind != MD_SURFACE_CHAT) trial.kind = MD_SURFACE_DIALOGUE;
    *out = trial;
    return true;
}

static bool set_modifier(const char **field, const char *value)
{
    if (*field && strcmp(*field,value)) return false;
    *field = value;
    return true;
}

static void keep_unresolved_constraint(MdSurface *out, MdSurfaceSpan span)
{
    if (!span.end || span.begin >= span.end) return;
    if (!out->unresolved_constraint.end) out->unresolved_constraint = span;
    else {
        if (span.begin < out->unresolved_constraint.begin) out->unresolved_constraint.begin = span.begin;
        if (span.end > out->unresolved_constraint.end) out->unresolved_constraint.end = span.end;
    }
}

static bool chat_amount(Cursor *c, size_t *out)
{
    char decimal[22];
    if (peek(c) == NUMBER_WORD) {
        if (!english_integer(c,false,false,decimal)) return false;
    } else if (peek(c) == NUMBER) {
        MdSurfaceSpan span = c->tokens[c->at++].span;
        if (!surface_integer(c->source+span.begin,span.end-span.begin,false,decimal)) return false;
    } else return false;
    size_t amount = 0;
    for (size_t i = 0; decimal[i]; ++i) {
        amount = amount*10u + (size_t)(decimal[i]-'0');
        if (amount > MD_TEXT_LIMIT) return false;
    }
    if (!amount) return false;
    *out = amount;
    return true;
}

static bool chat_modifiers(Cursor c, MdSurface *out)
{
    bool preserve_scope = false, pending_names = false, pending_tense = false;
    size_t preservation_targets = 0;
    MdSurfaceSpan preserve_operator = {0}, pending_target = {0};
    while (c.at < c.end) {
        size_t modifier_begin = c.tokens[c.at].extent.begin;
        bool intro = take(&c,MOD_IN) || take(&c,MOD_AS) || take(&c,TO);
        if (intro) (void)take(&c,ARTICLE);
        TokenKind token = peek(&c);
        if (token == END) {
            keep_unresolved_constraint(out,(MdSurfaceSpan){modifier_begin,c.tokens[c.at-1u].extent.end});
            break;
        }
        const char *value = c.tokens[c.at].value;
        if (token == TERM_OF && c.at+1u < c.end &&
            (c.tokens[c.at+1u].kind == MOD_PRESERVE_NAMES ||
             c.tokens[c.at+1u].kind == MOD_PRESERVE_TENSE)) {
            ++c.at;
        } else if (token == MOD_PRESERVE) {
            preserve_scope = true;
            if (!preserve_operator.end) preserve_operator = c.tokens[c.at].extent;
            out->preserve_names = out->preserve_names || pending_names;
            out->preserve_tense = out->preserve_tense || pending_tense;
            pending_names = pending_tense = false;
            pending_target = (MdSurfaceSpan){0};
            ++c.at;
        } else if (token == MOD_PRESERVE_NAMES || token == MOD_PRESERVE_TENSE) {
            ++preservation_targets;
            if (token == MOD_PRESERVE_NAMES) {
                if (preserve_scope) out->preserve_names = true;
                else pending_names = true;
            } else {
                if (preserve_scope) out->preserve_tense = true;
                else pending_tense = true;
            }
            if (!pending_target.end) pending_target = c.tokens[c.at].extent;
            else if (c.tokens[c.at].extent.end > pending_target.end)
                pending_target.end = c.tokens[c.at].extent.end;
            ++c.at;
        } else if ((token == AND || token == OBJECT || token == TOPIC || token == TERM_OF) &&
                   (preserve_scope || pending_names || pending_tense)) {
            ++c.at;
        } else if (token == MOD_FORMAT) {
            if (!set_modifier(&out->output_format,value))
                keep_unresolved_constraint(out,c.tokens[c.at].extent);
            ++c.at;
        } else if (token == MOD_LANGUAGE) {
            if (!set_modifier(&out->output_locale,value))
                keep_unresolved_constraint(out,c.tokens[c.at].extent);
            ++c.at;
        } else if (token == MOD_STYLE) {
            if (!set_modifier(&out->style,value))
                keep_unresolved_constraint(out,c.tokens[c.at].extent);
            ++c.at;
        } else if (token == AGAIN) {
            ++c.at;
        } else {
            size_t start = c.at;
            size_t amount = 0;
            bool count = token == NUMBER || token == NUMBER_WORD;
            if (count && !chat_amount(&c,&amount)) {
                c.at = start+1u;
                keep_unresolved_constraint(out,c.tokens[start].extent);
                continue;
            }
            bool bullet = take(&c,MOD_BULLET);
            if (bullet && !set_modifier(&out->output_format,"箇条書き"))
                keep_unresolved_constraint(out,(MdSurfaceSpan){c.tokens[start].extent.begin,c.tokens[c.at-1u].extent.end});
            if (count || bullet) {
                bool recognized = true;
                if (peek(&c) == MOD_COUNT) {
                    if (count && !set_modifier(&out->amount_kind,c.tokens[c.at].value)) recognized = false;
                    ++c.at;
                } else if (bullet && token_is(&c,c.at,"list")) ++c.at;
                else recognized = false;
                if (count) {
                    if (out->amount && out->amount != amount) recognized = false;
                    if (recognized) {
                        out->amount = amount;
                        if (!out->amount_kind) out->amount_kind = "項目";
                    }
                }
                if (!recognized) {
                    keep_unresolved_constraint(out,(MdSurfaceSpan){c.tokens[start].extent.begin,c.tokens[c.at-1u].extent.end});
                }
            } else {
                c.at = start+1u;
                keep_unresolved_constraint(out,(MdSurfaceSpan){intro ? modifier_begin : c.tokens[start].extent.begin,
                                                                 c.tokens[start].extent.end});
                continue;
            }
        }
        if (dialogue_since(&c,14u) && (token == MOD_FORMAT || token == MOD_LANGUAGE) &&
            peek(&c) == CHAT_ACTION && token_is(&c,c.at,"にして")) ++c.at;
        /* Japanese marks display arguments after the term. It can also
           introduce another display argument, e.g. 3文で日本語で. */
        if (peek(&c) == MOD_IN && token_is(&c,c.at,"で")) ++c.at;
        if (peek(&c) == TO && token_is(&c,c.at,"に")) ++c.at;
        if (peek(&c) == TERM_OF && token_is(&c,c.at,"の")) ++c.at;
    }
    if (pending_names || pending_tense) keep_unresolved_constraint(out,pending_target);
    if (preserve_operator.end && !preservation_targets)
        keep_unresolved_constraint(out,preserve_operator);
    return true;
}

static bool topic_action(const char *operation)
{
    return !strcmp(operation,"説明") || !strcmp(operation,"定義") ||
           !strcmp(operation,"理由") || !strcmp(operation,"仕組み");
}

static const char *temporal_id(const Cursor *c, size_t at);

static bool composition_action(const char *operation)
{
    return !strcmp(operation,"起草") || !strcmp(operation,"推敲") || !strcmp(operation,"書換え");
}

typedef enum {
    ROLE_NONE, ROLE_AUDIENCE, ROLE_DEADLINE, ROLE_PURPOSE, ROLE_PROHIBITION, ROLE_MESSAGE, ROLE_ACTION
} ComposeRole;

static bool relative_calendar_at(const Cursor *c, size_t at)
{
    if (at+1 >= c->end || !(token_is(c,at,"last") || token_is(c,at,"this") || token_is(c,at,"next")))
        return false;
    size_t unit = at+1;
    return c->tokens[unit].kind == CALENDAR || token_is(c,unit,"day") ||
           token_is(c,unit,"week") || token_is(c,unit,"month") || token_is(c,unit,"year");
}

static bool draft_audience_noun(Cursor c);

static ComposeRole composition_role(const Cursor *c, size_t at, bool draft)
{
    TokenKind kind = c->tokens[at].kind;
    TokenKind next = at+1 < c->end ? c->tokens[at+1].kind : END;
    if (next == END) return ROLE_NONE;
    if (draft && next == QUOTE) {
        if (token_is(c,at,"saying") || token_is(c,at,"stating")) return ROLE_MESSAGE;
        if (token_is(c,at,"requesting") || token_is(c,at,"asking")) return ROLE_ACTION;
    }
    if (kind == AUDIENCE) return ROLE_AUDIENCE;
    if (draft && kind == FOR) {
        Cursor complement = *c;
        complement.at = at+1;
        if (draft_audience_noun(complement)) return ROLE_AUDIENCE;
    }
    if (kind == ABOUT) return ROLE_PURPOSE;
    if (kind == DEADLINE) return ROLE_DEADLINE;
    if (kind == PROHIBITION) return ROLE_PROHIBITION;
    if (kind == BY && (next == TEMPORAL || next == CALENDAR || next == NUMBER ||
        next == NUMBER_WORD || next == QUOTE ||
        (draft && dialogue_since(c,13u) && relative_calendar_at(c,at+1)))) return ROLE_DEADLINE;
    if (kind == TO && (next == DEFINITE || next == ARTICLE || next == QUOTE ||
        (next == NAME && c->source[c->tokens[at+1].span.begin] >= 'A' &&
                         c->source[c->tokens[at+1].span.begin] <= 'Z'))) return ROLE_AUDIENCE;
    return ROLE_NONE;
}

static ComposeRole suffix_role(TokenKind kind)
{
    switch (kind) {
    case SUFFIX_AUDIENCE: return ROLE_AUDIENCE;
    case SUFFIX_DEADLINE: return ROLE_DEADLINE;
    case SUFFIX_PROHIBITION: return ROLE_PROHIBITION;
    default: return ROLE_NONE;
    }
}

static bool set_role(MdSurface *out, ComposeRole role, bool draft, Cursor value)
{
    bool dialogue_r13=draft && dialogue_since(&value,13u);
    if (dialogue_r13 && value.at < value.end) {
        (void)take(&value,COMMA);
        if (value.at < value.end && value.tokens[value.end-1].kind == COMMA) --value.end;
    }
    if (value.at == value.end) return false;
    bool relative = dialogue_r13 && role == ROLE_DEADLINE &&
                    relative_calendar_at(&value,value.at);
    if (relative && value.end-value.at != 2u) return false;
    MdSurfaceSpan *span;
    switch (role) {
    case ROLE_AUDIENCE: span = &out->audience; break;
    case ROLE_DEADLINE: span = &out->deadline; break;
    case ROLE_PURPOSE: span = &out->purpose; break;
    case ROLE_PROHIBITION: span = &out->prohibition; break;
    case ROLE_MESSAGE: span = &out->message; break;
    case ROLE_ACTION: span = &out->action; break;
    default: return false;
    }
    if (span->end) return false;
    for (size_t i = value.at; i < value.end; ++i) {
        TokenKind kind = value.tokens[i].kind;
        /* In reported text an interior か can belong to an inflection.
           The report grammar, rather than the request scanner, decides its role. */
        bool embedded_kana = dialogue_since(&value,17u) && out->draft_reported && role == ROLE_MESSAGE &&
                             kind == QUERY && i+1 < value.end && token_is(&value,i,"か");
        if (kind == SEPARATOR || kind == STOP || (kind == QUERY && !embedded_kana) ||
            kind == IF || kind == UNLESS || (kind == THEN && !(relative && i == value.at)) ||
            kind == ALSO || kind == GUARD_END) return false;
    }
    bool one = value.end-value.at == 1;
    const Token *first = &value.tokens[value.at];
    if ((role == ROLE_ACTION || (role == ROLE_MESSAGE && !out->draft_reported)) &&
        (!one || first->kind != QUOTE)) return false;
    *span = one && first->kind == QUOTE ? first->span :
            (MdSurfaceSpan){first->extent.begin,value.tokens[value.end-1].extent.end};
    if (span->begin == span->end) return false;
    if (role == ROLE_DEADLINE && one && first->kind == TEMPORAL) out->deadline_kind = temporal_id(&value,value.at);
    return true;
}

static bool draft_audience_noun(Cursor c)
{
    (void)take(&c,ARTICLE);
    (void)take(&c,DEFINITE);
    (void)take(&c,ARTICLE);
    Cursor head = c;
    for (size_t i = c.at; i < c.end; ++i) {
        TokenKind kind = c.tokens[i].kind;
        if (kind == TERM_OF && token_is(&c,i,"の") && i > head.at) head.at = i+1;
        else if (kind != NAME && kind != DOCUMENT && kind != UNKNOWN &&
                 !(kind == QUOTE && c.end-c.at == 1u)) return false;
    }
    MdSurfaceSpan span;
    if (!name_segment(head,&span)) return false;
    const char *text = c.source+span.begin;
    size_t bytes = span.end-span.begin;
    const unsigned readers = MD_SEM_PERSON | MD_SEM_ORGANIZATION;
    unsigned known = md_language_known_noun_types(text,bytes);
    if (known) return !(known & ~readers);

    MdSenseSet senses = md_senses_lookup(false,text,bytes);
    if (senses.count || senses.incomplete) {
        if (!senses.count || senses.incomplete) return false;
        for (size_t i = 0; i < senses.count; ++i)
            if (!senses.items[i].types || (senses.items[i].types & ~readers)) return false;
        return true;
    }

    if (c.at < c.end && c.tokens[c.at].kind == NAME) {
        size_t begin = c.tokens[c.at].span.begin;
        if (c.source[begin] >= 'A' && c.source[begin] <= 'Z') return true;
    }

    /* A named addressee can also be identified by an address honorific. */
    static const char *const honorifics[] = {"さん","様","氏"};
    for (size_t i = 0; i < sizeof honorifics / sizeof *honorifics; ++i) {
        size_t size = strlen(honorifics[i]);
        if (bytes > size && !memcmp(text+bytes-size,honorifics[i],size)) return true;
    }
    return false;
}

static bool draft_slot_separated(Cursor c)
{
    /* A pending particle may be a role boundary. Do not silently append it to the next role.
       Literal values are single quote tokens; their contents never take part in this scan. */
    for (size_t i = c.at; i < c.end; ++i)
        if (c.tokens[i].kind == TO && token_is(&c,i,"に")) return false;
    return true;
}

static bool composition_suffixes(Cursor *cursor, MdSurface *out, bool draft)
{
    Cursor c = *cursor;
    for (size_t i = c.at; i < c.end; ++i) {
        TokenKind token = c.tokens[i].kind;
        if (draft && (token == SUFFIX_MESSAGE || token == SUFFIX_ACTION) && i > c.at &&
            c.tokens[i-1].kind == QUOTE) {
            Cursor quote = c;
            quote.at = i-1;
            quote.end = i;
            if (!set_role(out,token == SUFFIX_MESSAGE ? ROLE_MESSAGE : ROLE_ACTION,draft,quote)) return false;
            if (quote.at > c.at) {
                Cursor audience = c;
                audience.end = quote.at;
                if (audience.tokens[audience.end-1].kind != TO) return false;
                --audience.end;
                if (dialogue_since(&c,34u) && !draft_audience_noun(audience)) return false;
                if (!set_role(out,ROLE_AUDIENCE,draft,audience)) return false;
            }
            c.at = i+1;
            (void)take(&c,COMMA);
            continue;
        }
        ComposeRole suffix = suffix_role(token);
        if (draft && dialogue_since(&c,11u) && token == ABOUT && token_is(&c,i,"について"))
            suffix = ROLE_PURPOSE;
        Cursor value = c;
        value.end = i;
        if (draft && dialogue_since(&c,34u) && token == TO && token_is(&c,i,"に") &&
            draft_audience_noun(value)) suffix = ROLE_AUDIENCE;
        if (suffix == ROLE_NONE) continue;
        if (value.at < value.end && value.tokens[value.end-1].kind == OBJECT) --value.end;
        if (draft && dialogue_since(&c,34u) && !draft_slot_separated(value)) return false;
        if (!set_role(out,suffix,draft,value)) return false;
        c.at = i+1;
        if ((suffix == ROLE_PURPOSE || suffix == ROLE_AUDIENCE) &&
            peek(&c) == TERM_OF && token_is(&c,c.at,"の") &&
            c.tokens[i].extent.end == c.tokens[c.at].extent.begin)
            ++c.at;
        (void)take(&c,COMMA);
    }
    *cursor = c;
    return true;
}

static bool composition_arguments(Cursor *target, MdSurface *out)
{
    Cursor c = *target;
    bool draft = dialogue_since(&c,4u) && !strcmp(out->operation,"起草");
    if (!composition_suffixes(&c,out,draft)) return false;
    size_t marker = c.at;
    while (marker < c.end && composition_role(&c,marker,draft) == ROLE_NONE) ++marker;
    target->at = c.at;
    target->end = marker;
    if (draft && dialogue_since(&c,13u) && target->end > target->at &&
        c.tokens[target->end-1].kind == COMMA) --target->end;
    while (marker < c.end) {
        ComposeRole role = composition_role(&c,marker,draft);
        size_t next = marker+1;
        if (role == ROLE_AUDIENCE && c.tokens[next].kind == TO && token_is(&c,marker,"addressed")) ++next;
        if (role == ROLE_DEADLINE && c.tokens[next].kind == TOPIC) ++next;
        size_t start = next;
        while (next < c.end && composition_role(&c,next,draft) == ROLE_NONE) ++next;
        Cursor value = c;
        value.at = start;
        value.end = next;
        if (!set_role(out,role,draft,value)) return false;
        marker = next;
    }
    return true;
}

static void select_topic_role(Cursor *c, MdSurface *out)
{
    if (c->at == c->end || !topic_action(out->operation)) return;
    if (c->tokens[c->end-1].kind == ABOUT) --c->end;
    Cursor named = *c;
    (void)take(&named,DEFINITE);
    if (named.end-named.at >= 3 && peek(&named) == FOCUS && named.tokens[named.at].value &&
        topic_action(named.tokens[named.at].value) &&
        named.tokens[named.at+1].kind == TERM_OF) {
        out->operation = named.tokens[named.at].value;
        c->at = named.at+2;
    } else if (c->end-c->at >= 3 && c->tokens[c->end-1].kind == FOCUS &&
               c->tokens[c->end-1].value && c->tokens[c->end-2].kind == TERM_OF) {
        const char *role = c->tokens[c->end-1].value;
        if (topic_action(role)) out->operation = role;
    }
}

static const char *draft_format(Cursor c)
{
    static const struct { const char *term, *format; } formats[] = {
        {"email","メール"},{"e-mail","メール"},{"メール","メール"},
        {"notice","案内"},{"announcement","案内"},{"案内","案内"},{"お知らせ","案内"},
        {"memo","メモ"},{"note","メモ"},{"メモ","メモ"},
        {"reply","文面"},{"response","文面"},{"返信","文面"},{"返事","文面"}
    };
    (void)take(&c,ARTICLE);
    (void)take(&c,DEFINITE);
    if (c.end > c.at && c.tokens[c.end-1u].kind == OBJECT && token_is(&c,c.end-1u,"を"))
        --c.end;
    if (c.at == c.end || c.tokens[c.at].kind == QUOTE) return NULL;
    MdSurfaceSpan span = {c.tokens[c.at].extent.begin,c.tokens[c.end-1].extent.end};
    for (size_t i = 0; i < sizeof(formats)/sizeof(*formats); ++i)
        if (same_word(c.source+span.begin,span.end-span.begin,formats[i].term)) return formats[i].format;
    if (dialogue_since(&c,17u) && (same_word(c.source+span.begin,span.end-span.begin,"文面") ||
        same_word(c.source+span.begin,span.end-span.begin,"文案") ||
        same_word(c.source+span.begin,span.end-span.begin,"文章"))) return "文面";
    return NULL;
}

static bool take_word(Cursor *c, const char *word);
static bool take_phrase(Cursor *c, const char *phrase);

static bool draft_sentence_amount(Cursor *cursor, size_t *amount)
{
    Cursor c = *cursor;
    if (c.at == c.end) return false;
    MdSurfaceSpan first = c.tokens[c.at].span;
    static const char suffix[] = "-sentence";
    size_t n = first.end-first.begin;
    if (n > sizeof suffix-1 && same_word(c.source+first.end-(sizeof suffix-1),
        sizeof suffix-1,suffix)) {
        uint64_t count;
        if (!number_token(c.source+first.begin,n-(sizeof suffix-1),&count) || !count) return false;
        *amount = (size_t)count;
        ++c.at;
    } else {
        if (!chat_amount(&c,amount) || c.end-c.at < 2 ||
            c.tokens[c.at].span.begin != first.end || !take_word(&c,"-") ||
            c.tokens[c.at-1].span.end != c.tokens[c.at].span.begin ||
            !take_word(&c,"sentence")) return false;
    }
    *cursor = c;
    return true;
}

static bool draft_head(Cursor *cursor, MdSurface *out)
{
    Cursor c = *cursor;
    (void)take(&c,ARTICLE);
    (void)take(&c,DEFINITE);
    bool changed = false;
    for (;;) {
        if (peek(&c) == MOD_STYLE) {
            if (!set_modifier(&out->style,c.tokens[c.at].value)) return false;
            ++c.at;
        } else if (take_word(&c,"polite") || take_word(&c,"formal")) {
            if (!set_modifier(&out->style,"丁寧")) return false;
        } else {
            size_t amount;
            if (!draft_sentence_amount(&c,&amount)) break;
            if ((out->amount && out->amount != amount) || !set_modifier(&out->amount_kind,"文"))
                return false;
            out->amount = amount;
        }
        changed = true;
    }
    if (changed) *cursor = c;
    return true;
}

static bool gerund_token(Cursor c, size_t at)
{
    if (at >= c.end) return false;
    MdSurfaceSpan span = c.tokens[at].span;
    return span.end-span.begin >= 4u &&
           same_word(c.source+span.end-3u,3u,"ing");
}

static bool english_composed_draft(Cursor c, MdSurface *out)
{
    size_t end = c.end;
    if (end > c.at && c.tokens[end-1u].kind == STOP) --end;
    for (size_t format_at = c.at; format_at < end; ++format_at) {
        Cursor label = c;
        label.at = format_at;
        label.end = format_at+1u;
        const char *format = draft_format(label);
        if (!format) continue;
        size_t body = format_at+1u;
        if (body < end && token_is(&c,body,"that")) ++body;
        if (body < end && token_is(&c,body,"to")) ++body;
        if (!gerund_token(c,body) || end <= body) continue;
        bool valid = true;
        for (size_t i = body; i < end; ++i) {
            TokenKind kind = c.tokens[i].kind;
            if (kind == QUOTE || kind == SEPARATOR || kind == QUERY || kind == IF ||
                kind == UNLESS || kind == THEN || kind == ALSO || kind == GUARD_END) {
                valid = false;
                break;
            }
        }
        if (!valid) continue;
        MdSurface trial = *out;
        trial.draft_format = format;
        trial.action = (MdSurfaceSpan){c.tokens[body].extent.begin,c.tokens[end-1u].extent.end};
        trial.object = (MdSurfaceSpan){0};
        trial.object_kind = MD_SURFACE_TARGET_NONE;
        trial.referenced_operation = NULL;
        *out = trial;
        return true;
    }
    return false;
}

static bool report_directive(Cursor c)
{
    c=request_body(c);
    TokenKind kind = peek(&c);
    if (kind == CHAT_ACTION || kind == CALCULATE || kind == NOWANT || kind == WHAT ||
        kind == WHAT_IS || kind == HOW || kind == WHY) return true;
    static const char *const directives[] = {
        "send","publish","submit","post","forward","email","avoid","omit"
    };
    for (size_t i = 0; i < sizeof directives / sizeof *directives; ++i)
        if (token_is(&c,c.at,directives[i])) return true;
    return false;
}

static bool draft_body_role(Cursor c, MdSurface *out)
{
    if (peek(&c) != QUOTE || c.end-c.at != 1u) {
        if (c.end-c.at < 2u) return false;
        for (size_t i = c.at; i < c.end; ++i) {
            TokenKind kind = c.tokens[i].kind;
            if (kind == QUOTE) return false;
            if (i == c.at || c.tokens[i-1].kind == COMMA || c.tokens[i-1].kind == AND) {
                Cursor term = c;
                term.at = i;
                if (report_directive(term)) return false;
            }
        }
        out->draft_reported = true;
    }
    return set_role(out,ROLE_MESSAGE,true,c);
}

static bool draft_content(Cursor head, Cursor body, MdSurface *out)
{
    MdSurface candidate = *out;
    if (!composition_arguments(&head,&candidate) ||
        !(candidate.draft_format = draft_format(head)) || !draft_body_role(body,&candidate)) return false;
    candidate.object = (MdSurfaceSpan){0};
    candidate.object_kind = MD_SURFACE_TARGET_NONE;
    candidate.referenced_operation = NULL;
    *out = candidate;
    return true;
}

static bool delimited_draft(Cursor c, MdSurface *out)
{
    for (size_t i = c.at; i < c.end; ++i) {
        if (!token_is(&c,i,":") && !token_is(&c,i,"：")) continue;
        Cursor head = c, body = c;
        head.end = i;
        body.at = i+1;
        if (draft_content(head,body,out)) return true;
    }
    return false;
}

static bool english_draft(Cursor c, MdSurface *out)
{
    MdSurface trial = *out;
    if (!draft_head(&c,&trial)) return false;
    for (size_t i = c.at+1; i < c.end; ++i) {
        if (!token_is(&c,i,"saying") && !token_is(&c,i,"stating") && !token_is(&c,i,"reporting"))
            continue;
        Cursor head = c, body = c;
        head.end = i;
        body.at = i+1;
        (void)take_word(&body,"that");
        if (!composition_arguments(&head,&trial) ||
            !(trial.draft_format = draft_format(head)) || !draft_body_role(body,&trial)) return false;
        trial.object = (MdSurfaceSpan){0};
        trial.object_kind = MD_SURFACE_TARGET_NONE;
        trial.referenced_operation = NULL;
        *out = trial;
        return true;
    }
    if (delimited_draft(c,&trial)) { *out = trial; return true; }
    if (english_composed_draft(c,&trial)) { *out = trial; return true; }
    if (!composition_arguments(&c,&trial) || !(trial.draft_format = draft_format(c))) return false;
    *out = trial;
    return true;
}

static bool japanese_report_body(Cursor *body)
{
    if (body->end == body->at) return false;
    if (peek(body) != QUOTE) return token_is(body,body->end-1,"こと");
    if (body->end-body->at > 1u) {
        Cursor label = *body;
        ++label.at;
        if ((!take_phrase(&label,"という内容") && !take_phrase(&label,"との内容")) ||
            label.at != label.end) return false;
        body->end = body->at+1;
    }
    return true;
}

static bool japanese_report_verb(Cursor *doc)
{
    return take_phrase(doc,"知らせる") || take_phrase(doc,"伝える") ||
           take_phrase(doc,"報告する") || take_phrase(doc,"案内する");
}

static bool japanese_report_content(Cursor body, MdSurface *out)
{
    /* Only a literal quote sets a proven boundary between metadata and the report.
       In unquoted reported text a dative belongs to the proposition itself. */
    for (size_t i = body.at; i < body.end; ++i) {
        if (body.tokens[i].kind != QUOTE) continue;
        Cursor prefix = body;
        prefix.end = i;
        if (!composition_suffixes(&prefix,out,true) || prefix.at != prefix.end) return false;
        body.at = i;
        break;
    }
    return japanese_report_body(&body) && draft_body_role(body,out);
}

static bool japanese_draft_r34(Cursor frame, MdSurface *out)
{
    if (frame.at == frame.end) return false;
    if (frame.tokens[frame.end-1].kind == OBJECT || token_is(&frame,frame.end-1,"に"))
        --frame.end;
    for (size_t i = frame.at+1; i < frame.end; ++i) {
        if (frame.tokens[i].kind != OBJECT) continue;
        Cursor body = frame, tail = frame;
        body.end = i;
        tail.at = i+1;
        (void)take(&tail,COMMA);
        MdSurface trial = *out;
        if (!japanese_report_content(body,&trial) || !composition_suffixes(&tail,&trial,true)) continue;
        if (take_phrase(&tail,"丁寧な") && !set_modifier(&trial.style,"丁寧")) continue;
        for (size_t k = tail.at; k < tail.end; ++k) {
            Cursor modifiers = tail, doc = tail;
            modifiers.end = k;
            doc.at = k;
            if (!japanese_report_verb(&doc) && !trial.audience.end) continue;
            MdSurface formatted = trial;
            if (!(formatted.draft_format = draft_format(doc)) || !chat_modifiers(modifiers,&formatted))
                continue;
            *out = formatted;
            return true;
        }
    }
    return false;
}

static bool japanese_draft(Cursor c, MdSurface *out)
{
    if (c.at == c.end) return false;
    Cursor frame = c, content = c;
    if (frame.tokens[frame.end-1].kind == OBJECT) --frame.end;
    else if (token_is(&frame,frame.end-1,"に")) --frame.end;
    for (size_t i = frame.at+1; i < frame.end; ++i) {
        if (frame.tokens[i].kind != OBJECT) continue;
        content.end = i;
        if (!japanese_report_body(&content)) continue;
        Cursor recipient = frame;
        recipient.at = i+1;
        (void)take(&recipient,COMMA);
        for (size_t j = recipient.at+1; j < frame.end; ++j) {
            if (frame.tokens[j].kind != TO && frame.tokens[j].kind != SUFFIX_AUDIENCE) continue;
            Cursor audience = recipient, tail = frame;
            audience.end = j;
            tail.at = j+1;
            if (frame.tokens[j].kind == SUFFIX_AUDIENCE) (void)take_phrase(&tail,"の");
            (void)take(&tail,COMMA);
            MdSurface trial = *out;
            if (!set_role(&trial,ROLE_AUDIENCE,true,audience) || !draft_body_role(content,&trial)) continue;
            if (take_phrase(&tail,"丁寧な") && !set_modifier(&trial.style,"丁寧")) continue;
            for (size_t k = tail.at; k < tail.end; ++k) {
                Cursor modifiers = tail, doc = tail;
                modifiers.end = k;
                doc.at = k;
                bool report = japanese_report_verb(&doc);
                if (!report && frame.tokens[j].kind != SUFFIX_AUDIENCE) continue;
                MdSurface formatted = trial;
                if (!(formatted.draft_format = draft_format(doc)) || !chat_modifiers(modifiers,&formatted))
                    continue;
                *out = formatted;
                return true;
            }
        }
    }
    return false;
}

static bool japanese_composed_draft(Cursor c, MdSurface *out)
{
    size_t end = c.end;
    while (end > c.at && (c.tokens[end-1].kind == STOP || c.tokens[end-1].kind == COMMA)) --end;
    for (size_t format_at = c.at+1; format_at < end; ++format_at) {
        for (size_t width = 1; width <= 4 && format_at+width <= end; ++width) {
            Cursor label = c;
            label.at = format_at;
            label.end = format_at+width;
            const char *format = draft_format(label);
            if (!format) continue;
            size_t after = format_at+width;
            if (after < end && c.tokens[after].kind == OBJECT) ++after;
            if (after != end) continue;
            Cursor header = c;
            header.end = format_at;
            MdSurface metadata = *out;
            if (composition_arguments(&header,&metadata) && header.at == header.end) {
                metadata.draft_format = format;
                metadata.action = (MdSurfaceSpan){0};
                metadata.object = (MdSurfaceSpan){0};
                metadata.object_kind = MD_SURFACE_TARGET_NONE;
                metadata.referenced_operation = NULL;
                *out = metadata;
                return true;
            }
            for (size_t split = c.at+1; split <= format_at; ++split) {
                bool comma = c.tokens[split-1].kind == COMMA;
                bool modifier = split < format_at &&
                    (c.tokens[split].kind == MOD_STYLE || c.tokens[split].kind == NUMBER ||
                     c.tokens[split].kind == NUMBER_WORD);
                if (split < format_at && !comma && !modifier) continue;
                size_t action_end = comma ? split-1 : split;
                if (action_end <= c.at) continue;
                Cursor modifiers = c;
                modifiers.at = split;
                modifiers.end = format_at;
                MdSurface trial = *out;
                if (!chat_modifiers(modifiers,&trial)) continue;
                trial.draft_format = format;
                trial.action = (MdSurfaceSpan){c.tokens[c.at].extent.begin,
                                               c.tokens[action_end-1].extent.end};
                trial.object = (MdSurfaceSpan){0};
                trial.object_kind = MD_SURFACE_TARGET_NONE;
                trial.referenced_operation = NULL;
                *out = trial;
                return true;
            }
        }
    }
    return false;
}

/* Bind explicit Japanese document creation before the sentence is classified as
   an activity report. The document label and the content remain typed slots. */
static bool japanese_composition_request(Cursor input, MdSurface *out)
{
    if (!dialogue_since(&input,17u) || input.at == input.end) return false;
    (void)take(&input,PLEASE);
    while (input.at < input.end &&
           (input.tokens[input.end-1u].kind == STOP || input.tokens[input.end-1u].kind == PLEASE))
        --input.end;
    size_t action_at = SIZE_MAX;
    for (size_t i = input.at; i < input.end; ++i) {
        if (input.tokens[i].kind != CHAT_ACTION || !input.tokens[i].value ||
            strcmp(input.tokens[i].value,"起草")) continue;
        if (action_at != SIZE_MAX) return false;
        action_at = i;
    }
    if (action_at == SIZE_MAX) return false;

    MdSurface base = *out;
    base.kind = MD_SURFACE_CHAT;
    base.operation = "起草";
    Cursor before = input, after = input;
    before.end = action_at;
    after.at = action_at+1u;
    if (after.at == after.end) {
        MdSurface trial = base;
        if (japanese_draft_r34(before,&trial) || japanese_draft(before,&trial) ||
            japanese_composed_draft(before,&trial)) {
            *out = trial;
            return true;
        }
    }

    for (size_t split = action_at+1u; split < input.end; ++split) {
        bool colon = token_is(&input,split,":") || token_is(&input,split,"：");
        bool quoted = input.tokens[split].kind == QUOTE;
        if (!colon && !quoted) continue;
        Cursor body = input;
        body.at = colon ? split+1u : split;
        if (body.at == body.end) continue;
        Cursor header = before;
        MdSurface trial = base;
        if (draft_content(header,body,&trial)) {
            *out = trial;
            return true;
        }
        header = after;
        header.end = split;
        trial = base;
        if (draft_content(header,body,&trial)) {
            *out = trial;
            return true;
        }
    }
    return false;
}

static bool extraction_focus(Cursor c, MdSurfaceSpan *span) {
    if (c.at == c.end) return false;
    if (peek(&c) == QUOTE) {
        *span = c.tokens[c.at].span;
        return c.end-c.at == 1 && span->end > span->begin;
    }
    for (size_t i = c.at; i < c.end; ++i) {
        TokenKind kind = c.tokens[i].kind;
        if (kind == ABOUT || kind == FROM || kind == STOP || kind == SEPARATOR ||
            kind == QUERY || kind == QUOTE || kind == CHAT_ACTION) return false;
    }
    *span = (MdSurfaceSpan){c.tokens[c.at].extent.begin,c.tokens[c.end-1].extent.end};
    return true;
}

static bool use_latest_chat_focus(Cursor focus, MdSurface *out, size_t amount) {
    MdSurface trial = *out;
    bool extraction = !strcmp(out->operation,"項目抽出");
    if (!extraction_focus(focus,&trial.focus) ||
        (extraction && amount && trial.amount && trial.amount != amount)) return false;
    trial.object_kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
    if (extraction && amount) { trial.amount = amount; trial.amount_kind = "項目"; }
    *out = trial;
    return true;
}

static bool focused_chat_selection(Cursor c, MdSurface *out) {
    Cursor head = c;
    bool extraction = !strcmp(out->operation,"項目抽出");
    if (extraction) {
        Cursor selection = c;
        (void)take(&selection,DEFINITE);
        size_t amount = 0;
        (void)chat_amount(&selection,&amount);
        bool focused = false, generic = true;
        while (selection.at < selection.end) {
            TokenKind kind = peek(&selection);
            if (kind == FOCUS || kind == MOD_COUNT) focused = true;
            else if (kind != ARTICLE && kind != OBJECT && kind != PLEASE &&
                     kind != STOP && kind != COMMA) { generic = false; break; }
            ++selection.at;
        }
        if (generic && focused) {
            if (amount && out->amount && out->amount != amount) return false;
            out->object_kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
            if (amount) { out->amount = amount; out->amount_kind = "項目"; }
            return true;
        }
    }
    if (extraction) (void)take(&head,DEFINITE);
    size_t amount = 0;
    if (extraction) {
        (void)chat_amount(&head,&amount);
        (void)(take(&head,MOD_COUNT) || take(&head,FOCUS));
    }
    if (take(&head,ABOUT)) {
        (void)take(&head,DEFINITE);
        for (size_t i = head.at+1; i+1 < head.end; ++i) {
            if (!token_is(&head,i,"from")) continue;
            Cursor focus = head, source = head;
            focus.end = i;
            source.at = i+1;
            MdSurface trial = *out;
            if (extraction_focus(focus,&trial.focus) &&
                chat_target(source,&trial.object,&trial.object_kind,false) &&
                trial.object_kind != MD_SURFACE_TARGET_TOPIC) {
                if (extraction && amount && trial.amount && trial.amount != amount) return false;
                if (extraction && amount) { trial.amount = amount; trial.amount_kind = "項目"; }
                *out = trial;
                return true;
            }
        }
        if (extraction) return false;
        return use_latest_chat_focus(head,out,amount);
    }
    if (c.end > c.at && c.tokens[c.end-1].kind == OBJECT) --c.end;
    if (c.end > c.at && c.tokens[c.end-1].kind == MOD_COUNT) --c.end;
    if (c.end > c.at && c.tokens[c.end-1].kind == TERM_OF) --c.end;
    if (c.end == c.at || !token_is(&c,c.end-1,"について")) return false;
    --c.end;
    for (size_t i = c.at+1; i+1 < c.end; ++i) {
        if (!token_is(&c,i,"から")) continue;
        Cursor source = c, focus = c;
        source.end = i;
        focus.at = i+1;
        MdSurface trial = *out;
        if (extraction_focus(focus,&trial.focus) &&
            chat_target(source,&trial.object,&trial.object_kind,false) &&
            trial.object_kind != MD_SURFACE_TARGET_TOPIC) {
            *out = trial;
            return true;
        }
    }
    return extraction ? false : use_latest_chat_focus(c,out,amount);
}

static bool requested_result(Cursor c, MdSurface *out) {
    if (!dialogue_since(&c,14u) || c.end-c.at != 2 ||
        (peek(&c) != ANAPHOR && peek(&c) != DEFINITE)) return false;
    if (c.profile.c70_revision < 68u && strcmp(out->operation,"翻訳") && strcmp(out->operation,"推敲") &&
        strcmp(out->operation,"書換え") && strcmp(out->operation,"再表示") &&
        strcmp(out->operation,"形式変換")) return false;
    static const struct { const char *noun, *operation; } names[] = {
        {"summary","要約"},{"要約","要約"},{"translation","翻訳"},{"翻訳","翻訳"},
        {"extract","項目抽出"},{"抜粋","項目抽出"},{"draft","起草"},{"下書き","起草"},
        {"result",NULL},{"結果",NULL}
    };
    for (size_t i = 0; i < sizeof(names)/sizeof(*names); ++i) {
        if (!token_is(&c,c.at+1,names[i].noun)) continue;
        out->object = (MdSurfaceSpan){c.tokens[c.at].extent.begin,c.tokens[c.at+1].extent.end};
        out->object_kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
        out->referenced_operation = names[i].operation;
        return true;
    }
    return false;
}

bool md_surface_chat_source_operation(const char *operation,const MdSurfaceProfile *profile)
{
    if (!operation || !profile) return false;
    if (!strcmp(operation,"文脈回答")) return profile->contextual_source_answers;
    static const char *const source_operations[] = {
        "定義","説明","理由","要約","項目抽出","比較","整理",
        "形式変換","再表示","翻訳","推敲","書換え"
    };
    for (size_t i=0;i<sizeof source_operations/sizeof *source_operations;++i)
        if (!strcmp(operation,source_operations[i])) return true;
    return false;
}

static bool chat_targets(Cursor c, MdSurface *out)
{
    if (c.profile.dialogue && composition_action(out->operation) && !composition_arguments(&c,out)) return false;
    if (dialogue_since(&c,4u) && !strcmp(out->operation,"起草") && (out->draft_format = draft_format(c))) return true;
    if (c.profile.c70_revision >= 68u && requested_result(c,out)) return true;
    if (c.profile.dialogue) select_topic_role(&c,out);
    if (dialogue_since(&c,13u) && !strcmp(out->operation,"要約") && c.at < c.end) {
        MdSurface modifiers=*out;
        if (chat_modifiers(c,&modifiers) && !modifiers.unresolved_constraint.end) {
            modifiers.object_kind=MD_SURFACE_TARGET_LATEST_JUDGMENT;
            *out=modifiers;
            return true;
        }
    }
    if (dialogue_since(&c,13u) &&
        (!strcmp(out->operation,"項目抽出") || !strcmp(out->operation,"要約")) &&
        focused_chat_selection(c,out)) return true;
    if (c.profile.c70_revision < 68u && requested_result(c,out)) return true;
    if (c.profile.c70_revision>=230u && topic_action(out->operation)) {
        Cursor target=c;
        (void)take(&target,DEFINITE);
        (void)take_word(&target,"most");
        if (take(&target,SOURCE_FRESHNESS) && target.at<target.end) {
            c=target;
            out->source_freshness=true;
        }
    }
    if (c.at == c.end) {
        if (md_surface_chat_source_operation(out->operation,&c.profile))
            out->object_kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
        return true;
    }
    if (!strcmp(out->operation,"比較")) {
        for (size_t i = c.at+1; i+1 < c.end; ++i) {
            if (c.tokens[i].kind != MOD_WITH && c.tokens[i].kind != AND) continue;
            Cursor left = c, right = c;
            left.end = i;
            right.at = i+1;
            if (chat_target(left,&out->object,&out->object_kind,false) &&
                chat_target(right,&out->comparison,&out->comparison_kind,false)) return true;
        }
        return false;
    }
    if (c.end-c.at >= 3 && c.tokens[c.end-1].kind == FOCUS && c.tokens[c.end-2].kind == TERM_OF) {
        c.end -= 2;
    } else if (!strcmp(out->operation,"項目抽出")) {
        /* Extraction focus is a role, so keep the named source after its
           introducing preposition instead of treating the focus as source. */
        Cursor focus = c;
        (void)take(&focus,DEFINITE);
        size_t amount = 0;
        (void)chat_amount(&focus,&amount);
        bool focused = false;
        while (take(&focus,FOCUS) || take(&focus,MOD_COUNT)) focused = true;
        if (focused && (take(&focus,FROM) || take(&focus,TERM_OF)) && focus.at < focus.end) {
            if (amount) {
                if (out->amount && out->amount != amount) return false;
                out->amount = amount;
                if (!set_modifier(&out->amount_kind,"項目")) return false;
            }
            c = focus;
        }
    }
    if (c.profile.free_text_translation && !strcmp(out->operation,"翻訳"))
        return chat_translation_target(c,out);
    return chat_target(c,&out->object,&out->object_kind,topic_action(out->operation));
}

static bool display_colon(const Cursor *c, size_t at)
{
    if (dialogue_since(c,20u) && (at >= c->end || c->tokens[at].kind != COMMA)) return false;
    return token_is(c,at,":") || token_is(c,at,"：");
}

static Cursor display_prefix(Cursor c)
{
    if (!take(&c,ANAPHOR)) return c;
    TokenKind noun = peek(&c);
    if (noun == DOCUMENT || noun == RESULT || noun == CHAT_ACTION) {
        Cursor named = c;
        const Token *head = &named.tokens[named.at++];
        if (take(&named,OBJECT) || (unsigned char)c.source[head->span.begin] < 0x80u) return named;
    }
    (void)take(&c,OBJECT);
    return c;
}

static bool display_start(TokenKind kind)
{
    return kind == MOD_STYLE || kind == MOD_IN || kind == MOD_AS || kind == TO ||
           kind == MOD_FORMAT || kind == MOD_LANGUAGE || kind == MOD_BULLET || kind == AGAIN ||
           kind == NUMBER || kind == NUMBER_WORD;
}

static bool chat_delimited_target(Cursor modifiers, Cursor target, MdSurface *out)
{
    MdSurface trial = *out;
    while (modifiers.at < modifiers.end && modifiers.tokens[modifiers.end-1].kind == PLEASE)
        --modifiers.end;
    if (!display_start(peek(&modifiers)) || target.at == target.end || !chat_modifiers(modifiers,&trial) ||
        !(trial.output_locale || trial.output_format || trial.style || trial.amount)) return false;
    if (target.end-target.at == 1u && peek(&target) == QUOTE) {
        trial.object = target.tokens[target.at].span;
    } else {
        trial.object = (MdSurfaceSpan){target.tokens[target.at].extent.begin,
                                       target.tokens[target.end-1u].extent.end};
    }
    if (trial.object.end <= trial.object.begin) return false;
    trial.object_kind = MD_SURFACE_TARGET_TEXT;
    trial.referenced_operation = NULL;
    *out = trial;
    return true;
}

static bool inline_target_hint(Cursor hint)
{
    bool target = false;
    while (hint.at < hint.end) {
        TokenKind kind = peek(&hint);
        if (kind == ANAPHOR || kind == ARTICLE || kind == DEFINITE || kind == DOCUMENT ||
            kind == RESULT || kind == NAME || kind == OBJECT) {
            target = true;
            ++hint.at;
            continue;
        }
        if (kind == CHAT_ACTION && target && hint.tokens[hint.at].value &&
            !strcmp(hint.tokens[hint.at].value,"項目抽出")) {
            ++hint.at;
            continue;
        }
        if (kind == MOD_FORMAT && target && dialogue_since(&hint,36u) && hint.at+1u<hint.end &&
            hint.tokens[hint.at+1u].kind == OBJECT) {
            ++hint.at;
            continue;
        }
        return false;
    }
    return true;
}

static bool chat_quoted_target(Cursor c, MdSurface *out)
{
    for (size_t i = c.at; i < c.end; ++i) {
        if (c.tokens[i].kind != QUOTE) continue;
        Cursor hint = c, target = c, modifiers = c;
        hint.end = i;
        target.at = i;
        target.end = i+1u;
        modifiers.at = i+1u;
        if (modifiers.at < modifiers.end && modifiers.tokens[modifiers.at].kind == OBJECT)
            ++modifiers.at;
        MdSurface trial = *out;
        if (!inline_target_hint(hint) || !chat_targets(target,&trial) ||
            !chat_modifiers(modifiers,&trial)) continue;
        trial.referenced_operation = NULL;
        *out = trial;
        return true;
    }
    return false;
}

static bool chat_prefixed_target(Cursor c, MdSurface *out)
{
    if (c.at == c.end || !display_start(peek(&c))) return false;
    for (size_t split = c.at+1u; split < c.end; ++split) {
        Cursor modifiers = c, target = c;
        modifiers.end = split;
        target.at = split;
        MdSurface trial = *out;
        if (!chat_modifiers(modifiers,&trial) || trial.unresolved_constraint.end ||
            !(trial.output_locale || trial.output_format || trial.style || trial.amount ||
              trial.preserve_names || trial.preserve_tense) ||
            !chat_targets(target,&trial)) continue;
        *out = trial;
        return true;
    }
    return false;
}

static bool chat_body(Cursor c, MdSurface *out)
{
    if (dialogue_since(&c,17u) && !strcmp(out->operation,"起草") && delimited_draft(c,out)) return true;
    if (dialogue_since(&c,19u)) {
        Cursor prefix = display_prefix(c);
        if (display_start(peek(&prefix))) {
            for (size_t at = prefix.at+1; at < c.end; ++at) {
                if (!display_colon(&c,at)) continue;
                Cursor target = c;
                prefix.end = at;
                target.at = at+1;
                if (chat_delimited_target(prefix,target,out)) return true;
            }
        }
    }
    if (c.profile.c70_revision >= 61u || c.profile.free_text_translation) {
        for (size_t i = c.at; i+1u < c.end; ++i) {
            if (!token_is(&c,i,":") && !token_is(&c,i,"：")) continue;
            Cursor prefix = c, content = c;
            prefix.end = i;
            content.at = i+1u;
            MdSurfaceSpan source = content.end-content.at == 1u && peek(&content) == QUOTE ?
                                   content.tokens[content.at].span : (MdSurfaceSpan){0};
            if (content.end-content.at != 1u || peek(&content) != QUOTE)
                source=(MdSurfaceSpan){content.tokens[content.at].extent.begin,
                                       content.tokens[content.end-1u].extent.end};
            if (source.end <= source.begin) continue;
            const char *operation=NULL;
            size_t header_end=prefix.end;
            while (header_end>prefix.at && prefix.tokens[header_end-1u].kind==PLEASE) --header_end;
            if (dialogue_since(&c,36u) && header_end>prefix.at &&
                prefix.tokens[header_end-1u].kind==CHAT_ACTION) {
                operation=prefix.tokens[header_end-1u].value;
                prefix.end=header_end-1u;
            }
            for (size_t split=prefix.at; split<=prefix.end; ++split) {
                Cursor hint=prefix, modifiers=prefix;
                hint.end=split;
                modifiers.at=split;
                MdSurface trial=*out;
                if (operation) trial.operation=operation;
                if (!inline_target_hint(hint) || !chat_modifiers(modifiers,&trial)) continue;
                trial.object=source;
                trial.object_kind=MD_SURFACE_TARGET_TEXT;
                trial.referenced_operation=NULL;
                *out=trial;
                return true;
            }
        }
    }
    if (chat_prefixed_target(c,out)) return true;
    if (chat_quoted_target(c,out)) return true;
    if (dialogue_since(&c,17u) && !strcmp(out->operation,"起草") && english_draft(c,out)) return true;
    for (size_t i = c.at; i < c.end; ++i) {
        TokenKind kind = c.tokens[i].kind;
        if (!display_start(kind)) continue;
        Cursor target = c, modifiers = c;
        target.end = i;
        modifiers.at = i;
        MdSurface trial = *out;
        if (chat_modifiers(modifiers,&trial) && chat_targets(target,&trial)) { *out = trial; return true; }
    }
    return chat_targets(c,out);
}

static bool chat_action_body(Cursor c, MdSurface *out)
{
    if (chat_body(c,out)) return true;
    if (c.at != c.end || !dialogue_since(&c,35u) || !out->operation) return false;
    out->object = (MdSurfaceSpan){0};
    out->object_kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
    out->referenced_operation = NULL;
    return true;
}

static bool object_and_modifiers(Cursor c, MdSurface *out, bool require_modifiers)
{
    bool translation = c.profile.free_text_translation && out->operation &&
                       !strcmp(out->operation,"翻訳");
    size_t count = c.end-c.at;
    for (size_t step = 0; step < count; ++step) {
        size_t i = translation ? c.end-1u-step : c.at+step;
        if (c.tokens[i].kind != OBJECT || (require_modifiers && i+1 == c.end)) continue;
        Cursor target = c, modifiers = c;
        target.end = i;
        modifiers.at = i+1;
        MdSurface trial = *out;
        if (!chat_modifiers(modifiers,&trial) || (translation && trial.unresolved_constraint.end) ||
            !chat_targets(target,&trial)) continue;
        *out = trial;
        return true;
    }
    return false;
}

static bool chat_suffix(Cursor c, MdSurface *out)
{
    if (dialogue_since(&c,19u)) {
        for (size_t colon=c.at+1u; colon+1u<c.end; ++colon) {
            if (!display_colon(&c,colon)) continue;
            Cursor prefix=c, target=c;
            prefix.end=colon;
            prefix=display_prefix(prefix);
            while (prefix.at<prefix.end && prefix.tokens[prefix.end-1u].kind==PLEASE) --prefix.end;
            target.at=colon+1u;
            if (prefix.at==prefix.end || prefix.tokens[prefix.end-1u].kind!=CHAT_ACTION) continue;
            const Token *verb=&prefix.tokens[--prefix.end];
            if ((unsigned char)c.source[verb->span.begin]<0x80u) continue;
            out->operation=verb->value;
            if (chat_delimited_target(prefix,target,out)) return true;
        }
    }
    if (c.at == c.end || c.tokens[c.end-1].kind != CHAT_ACTION) return false;
    const Token *verb = &c.tokens[--c.end];
    if ((unsigned char)c.source[verb->span.begin] < 0x80u) return false;
    out->operation = verb->value;
    if (dialogue_since(&c,17u) && !strcmp(out->operation,"起草")) {
        if ((dialogue_since(&c,34u) ? japanese_draft_r34(c,out) : japanese_draft(c,out)) ||
            japanese_composed_draft(c,out)) return true;
    }
    if (c.at < c.end && c.tokens[c.end-1].kind == TERM_OF) --c.end;
    if (chat_quoted_target(c,out)) return true;
    if (object_and_modifiers(c,out,false)) return true;
    for (size_t i = c.at; i < c.end; ++i)
        if (c.tokens[i].kind == OBJECT) return false;
    return chat_action_body(c,out);
}

static bool chat_question_body(Cursor c, bool interrogative, MdSurface *out)
{
    if (c.at == c.end) {
        if (!interrogative) return false;
        out->object_kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
        return true;
    }
    return chat_body(c,out);
}

static bool chat_relation_question_topic(Cursor c,MdSurface *out);
static bool chat_question_topic(Cursor c,MdSurface *out);
static void surface_attach_question_meaning(const char *source,size_t begin,size_t end,
                                           size_t source_offset,unsigned features,bool enabled,
                                           MdSurface *out);

static bool chat_question_fallback(Cursor original, Cursor c, bool interrogative, MdSurface *out)
{
    MdSurface candidate=*out;
    size_t question_begin=original.at<original.end ? original.tokens[original.at].extent.begin : 0u;
    size_t question_end=original.at<original.end ? original.tokens[original.end-1u].extent.end : 0u;
    bool typed_question=false, inherited_question=false, polar_question=false;
    MdLanguageQuestionMeaning question_meaning={0};
    if (interrogative && question_end>question_begin) {
        const char *question=original.source+question_begin;
        size_t question_bytes=question_end-question_begin;
        typed_question=(original.profile.typed_context_questions ||
                        original.profile.typed_polar_questions) &&
            md_language_question_meaning(question,question_bytes,
                original.profile.contextual_question_features,&question_meaning);
        inherited_question=typed_question && question_meaning.inherited_predicate;
        polar_question=(original.profile.contextual_question_features &
                        MD_LANGUAGE_CONTEXT_POLAR_QUESTION) &&
            md_language_polar_question(question,question_bytes);
    }
    if (!interrogative) return false;
    if (c.at == c.end) {
        candidate.operation = "説明";
        candidate.object_kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
        *out=candidate;
        return true;
    }
    Cursor focus = c;
    if (take(&focus,ANAPHOR) && peek(&focus) == FOCUS && focus.tokens[focus.at].value) {
        candidate.operation = focus.tokens[focus.at++].value;
        (void)take(&focus,TOPIC);
        if (focus.at != focus.end) return false;
        candidate.object_kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
        *out=candidate;
        return true;
    }
    if (c.end-c.at >= 3 && c.tokens[c.end-1].kind == COPULA && c.tokens[c.end-2].kind == WHAT) {
        c.end -= 2;
        if (c.tokens[c.end-1].kind == TERM_OF || c.tokens[c.end-1].kind == TOPIC) --c.end;
        candidate.operation = "定義";
        if (chat_relation_question_topic(c,&candidate) ||
            (c.at < c.end && chat_body(c,&candidate))) {
            *out=candidate;
            return true;
        }
        return false;
    }
    if (original.profile.contextual_dialogue_answers ||
        (original.profile.typed_question_source_lookup && typed_question && !inherited_question)) {
        if (original.at<original.end) {
            size_t begin=original.tokens[original.at].extent.begin;
            size_t end=original.tokens[original.end-1u].extent.end;
            bool contextual=end>begin &&
                (md_language_wh_question(original.source+begin,end-begin,
                    MD_LANGUAGE_GRAMMAR_COMPOSITIONAL_CONTEXT,
                    original.profile.contextual_question_features) ||
                 ((original.profile.contextual_question_features & MD_LANGUAGE_CONTEXT_POLAR_QUESTION) &&
                  md_language_polar_question(original.source+begin,end-begin)));
            if (contextual && (!(typed_question && !inherited_question) ||
                               original.profile.typed_question_source_lookup)) {
                candidate.operation = "文脈回答";
                candidate.object_kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
                surface_attach_question_meaning(original.source,begin,end,begin,
                                                original.profile.contextual_question_features,
                                                original.profile.typed_context_questions ||
                                                original.profile.typed_polar_questions,&candidate);
                *out=candidate;
                return true;
            }
        }
    }
    if (original.profile.topic_source_lookup &&
        (!original.profile.typed_question_source_lookup || !typed_question) &&
        !polar_question && (!inherited_question || !original.profile.contextual_dialogue_answers)) {
        if (chat_relation_question_topic(c,&candidate) || chat_question_topic(original,&candidate)) {
            *out=candidate;
            return true;
        }
    }
    return false;
}

static const char *question_relation_word(Cursor c,size_t at,size_t *past,MdSurfaceSpan *match)
{
    static const struct { const char *word, *relation; } heads[] = {
        {"stage","part-of"}, {"step","part-of"}, {"phase","part-of"},
        {"part","part-of"}, {"component","part-of"}, {"element","part-of"},
        {"cause","contributing-cause"}, {"reason","contributing-cause"},
        {"process","prior-process"}, {"mechanism","prior-process"},
        {"opposite","opposite"},
        {"段階","part-of"}, {"手順","part-of"}, {"部分","part-of"}, {"一部","part-of"},
        {"構成要素","part-of"}, {"要素","part-of"},
        {"原因","contributing-cause"}, {"理由","contributing-cause"},
        {"過程","prior-process"}, {"仕組み","prior-process"}
    };
    if (at>=c.end) return NULL;
    MdSurfaceSpan first=c.tokens[at].span;
    if (first.end>=first.begin) {
        size_t first_length=first.end-first.begin;
        for (size_t h=0;h<sizeof heads/sizeof *heads;++h) {
            size_t head_length=strlen(heads[h].word);
            if ((unsigned char)heads[h].word[0]>=0x80u && first_length>=head_length &&
                !memcmp(c.source+first.end-head_length,heads[h].word,head_length)) {
                if (past) *past=at+1u;
                if (match) *match=(MdSurfaceSpan){first.end-head_length,first.end};
                return heads[h].relation;
            }
        }
    }
    char text[32];
    size_t length=0u, end=first.begin;
    size_t matched_end=at;
    for (size_t i=at;i<c.end && i-at<12u;++i) {
        MdSurfaceSpan span=c.tokens[i].span;
        if ((i>at && span.begin!=end) || span.end<span.begin ||
            span.end-span.begin>=sizeof text-length) break;
        size_t added=span.end-span.begin;
        memcpy(text+length,c.source+span.begin,added);
        length+=added;
        end=span.end;
        matched_end=i+1u;
        for (size_t h=0;h<sizeof heads/sizeof *heads;++h) {
            if (same_word(text,length,heads[h].word)) {
                if (past) *past=matched_end;
                if (match) *match=(MdSurfaceSpan){end-length,end};
                return heads[h].relation;
            }
            size_t head_length=strlen(heads[h].word);
            if ((unsigned char)heads[h].word[0]>=0x80u && length>head_length &&
                !memcmp(text+length-head_length,heads[h].word,head_length)) {
                if (past) *past=matched_end;
                if (match) *match=(MdSurfaceSpan){end-head_length,end};
                return heads[h].relation;
            }
        }
    }
    if (length>2u && (same_word(text+length-1u,1u,"s") ||
                      (length>4u && same_word(text+length-2u,2u,"es")))) {
        size_t base=same_word(text+length-1u,1u,"s") ? length-1u : length-2u;
        for (size_t h=0;h<sizeof heads/sizeof *heads;++h)
            if ((unsigned char)text[0]<0x80u && (unsigned char)heads[h].word[0]<0x80u &&
                same_word(text,base,heads[h].word)) {
                if (past) *past=matched_end;
                if (match) *match=(MdSurfaceSpan){end-length,end};
                return heads[h].relation;
            }
    }
    return NULL;
}

static const char *anaphoric_question_relation(Cursor c)
{
    if (c.at>=c.end || c.tokens[c.at].kind!=ANAPHOR) return NULL;
    const char *relation=NULL;
    for (size_t i=c.at+1u;i<c.end;++i) {
        const char *candidate=question_relation_word(c,i,NULL,NULL);
        if (!candidate) continue;
        if (relation && strcmp(relation,candidate)) return NULL;
        relation=candidate;
    }
    return relation;
}

static bool chat_relation_question_topic(Cursor c,MdSurface *out)
{
    const char *relation=NULL;
    MdSurfaceSpan marker={0};
    for (size_t i=c.at;i<c.end;++i) {
        size_t past=i;
        MdSurfaceSpan found={0};
        const char *candidate=question_relation_word(c,i,&past,&found);
        if (!candidate) continue;
        if (relation) return false;
        relation=candidate;
        marker=found;
        i=past-1u;
    }
    if (!relation) return false;
    size_t begin=c.tokens[c.at].extent.begin;
    size_t end=c.tokens[c.end-1u].extent.end;
    if (marker.begin<begin || marker.end>end) return false;
    bool prefix=true;
    for (size_t i=c.at;i<c.end;++i) {
        if (c.tokens[i].extent.begin<marker.begin && c.tokens[i].extent.end>marker.begin) {
            prefix=false;
            break;
        }
        if (c.tokens[i].extent.end>marker.begin) break;
        TokenKind kind=c.tokens[i].kind;
        if (kind!=ARTICLE && kind!=DEFINITE && kind!=WHAT && kind!=WHICH) { prefix=false; break; }
    }
    size_t topic_begin=begin,topic_end=end;
    if (prefix) {
        topic_begin=marker.end;
        while (topic_begin<topic_end && (c.source[topic_begin]==' ' || c.source[topic_begin]=='\t')) ++topic_begin;
        static const char *const links[]={"of","in","の"};
        for (size_t i=0;i<sizeof links/sizeof *links;++i) {
            size_t length=strlen(links[i]);
            if (topic_end-topic_begin>=length && !memcmp(c.source+topic_begin,links[i],length)) {
                topic_begin+=length;
                break;
            }
        }
        while (topic_begin<topic_end && (c.source[topic_begin]==' ' || c.source[topic_begin]=='\t')) ++topic_begin;
        static const char *const articles[]={"the","an","a"};
        for (size_t i=0;i<sizeof articles/sizeof *articles;++i) {
            size_t length=strlen(articles[i]);
            if (topic_end-topic_begin>length && !memcmp(c.source+topic_begin,articles[i],length) &&
                (c.source[topic_begin+length]==' ' || c.source[topic_begin+length]=='\t')) {
                topic_begin+=length;
                while (topic_begin<topic_end && (c.source[topic_begin]==' ' || c.source[topic_begin]=='\t')) ++topic_begin;
                break;
            }
        }
    } else if (marker.end==end) {
        topic_end=marker.begin;
        while (topic_end>topic_begin && (c.source[topic_end-1u]==' ' || c.source[topic_end-1u]=='\t')) --topic_end;
        if (topic_end-topic_begin>=3u && !memcmp(c.source+topic_end-3u,"の",3u)) topic_end-=3u;
        for (size_t i=c.at;i<c.end && c.tokens[i].extent.end<=topic_begin;++i)
            if (c.tokens[i].kind==ARTICLE || c.tokens[i].kind==DEFINITE) topic_begin=c.tokens[i].extent.end;
        while (topic_begin<topic_end && (c.source[topic_begin]==' ' || c.source[topic_begin]=='\t')) ++topic_begin;
    } else return false;
    if (topic_begin>=topic_end) return false;
    MdSurface candidate=*out;
    candidate.operation="説明";
    candidate.relation_id=relation;
    candidate.object=(MdSurfaceSpan){topic_begin,topic_end};
    candidate.object_kind=MD_SURFACE_TARGET_TOPIC;
    *out=candidate;
    return true;
}

static void surface_attach_question_meaning(const char *source,size_t begin,size_t end,
                                            size_t source_offset,unsigned features,bool enabled,
                                            MdSurface *out)
{
    MdLanguageQuestionMeaning meaning={0};
    if (!source || !out || !enabled || begin>=end || !features ||
        !md_language_question_meaning(source+begin,end-begin,features,&meaning)) return;
    out->dialogue_meaning.kind=MD_SURFACE_MEANING_QUESTION;
    out->dialogue_meaning.value.question=(MdSurfaceQuestion){
        .meaning=meaning,.source_offset=source_offset
    };
}

static bool chat_question_topic(Cursor c,MdSurface *out)
{
    Cursor topic=c;
    if (topic.end>topic.at && topic.tokens[topic.end-1u].kind==TOPIC) --topic.end;
    MdSurface candidate=*out;
    candidate.operation="説明";
    candidate.relation_id=NULL;
    const char *relation=anaphoric_question_relation(topic);
    if (!chat_body(topic,&candidate)) return false;
    if (candidate.object_kind==MD_SURFACE_TARGET_LATEST_JUDGMENT) {
        if (!relation) return false;
        candidate.relation_id=relation;
    } else if (candidate.object_kind!=MD_SURFACE_TARGET_TOPIC) return false;
    *out=candidate;
    return true;
}

static bool chat_question(Cursor c, bool interrogative, MdSurface *out)
{
    Cursor original = c;
    if (interrogative &&
        (c.profile.contextual_question_features & MD_LANGUAGE_CONTEXT_ANAPHORIC_WH) &&
        peek(&c) == ANAPHOR) {
        Cursor reference = c;
        (void)take(&reference,ANAPHOR);
        (void)take(&reference,TOPIC);
        TokenKind next = peek(&reference);
        if (next == WHY || next == HOW || next == WHAT || next == WHAT_IS ||
            next == WHO || next == WHICH || next == WHERE || next == WHEN)
            c = reference;
    }
    Cursor fallback=c;
    if (take(&c,WHY)) {
        MdSurface candidate=*out;
        candidate.operation = "理由";
        (void)take(&c,COPULA);
        if (c.profile.dialogue) {
            (void)take(&c,DO);
            if (c.at < c.end && c.tokens[c.end-1].kind == WORK) --c.end;
        }
        if (chat_question_body(c,interrogative,&candidate)) { *out=candidate; return true; }
        return chat_question_fallback(original,fallback,interrogative,out);
    }
    if (take(&c,HOW)) {
        MdSurface candidate=*out;
        candidate.operation = "仕組み";
        if (take(&c,MEAN) && (take(&c,COPULA) || peek(&c) == END) && peek(&c) == END) {
            candidate.operation = "説明";
            candidate.object_kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
            *out=candidate;
            return true;
        }
        (void)take(&c,DO);
        if (c.at < c.end && c.tokens[c.end-1].kind == WORK) --c.end;
        if (chat_question_body(c,interrogative,&candidate)) { *out=candidate; return true; }
        return chat_question_fallback(original,fallback,interrogative,out);
    }
    bool what = take(&c,WHAT);
    if (c.profile.dialogue && what && take(&c,CAUSE)) {
        MdSurface candidate=*out;
        candidate.operation = "理由";
        if (chat_question_body(c,interrogative,&candidate)) { *out=candidate; return true; }
        return chat_question_fallback(original,fallback,interrogative,out);
    }
    if (what && c.at<c.end && token_is(&c,c.at,"are")) {
        Cursor relation_target=c;
        ++relation_target.at;
        const char *relation=anaphoric_question_relation(relation_target);
        if (relation) {
            out->operation="説明";
            out->relation_id=relation;
            out->object_kind=MD_SURFACE_TARGET_LATEST_JUDGMENT;
            return true;
        }
    }
    if (interrogative && original.at<original.end &&
        original.tokens[original.at].kind==ANAPHOR) {
        const char *relation=anaphoric_question_relation(original);
        if (relation) {
            out->operation="説明";
            out->relation_id=relation;
            out->object_kind=MD_SURFACE_TARGET_LATEST_JUDGMENT;
            return true;
        }
    }
    if (take(&c,WHAT_IS) || (what && take(&c,COPULA))) {
        MdSurface candidate=*out;
        candidate.operation = "定義";
        if (c.at == c.end) {
            if (!interrogative) return false;
            candidate.operation = "説明";
            candidate.object_kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
            *out=candidate;
            return true;
        }
        if (chat_relation_question_topic(c,&candidate) || chat_body(c,&candidate)) {
            *out=candidate;
            return true;
        }
        return chat_question_fallback(original,fallback,interrogative,out);
    }
    if (what && take(&c,DO) &&
        c.at < c.end && c.tokens[c.end-1].kind == MEAN) {
        --c.end;
        if (take(&c,YOU) && c.at == c.end) {
            MdSurface candidate=*out;
            candidate.operation = "説明";
            candidate.object_kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
            *out=candidate;
            return true;
        }
        if (c.at+1u==c.end && c.tokens[c.at].kind==ANAPHOR) {
            MdSurface candidate=*out;
            candidate.operation = "説明";
            candidate.object_kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
            *out=candidate;
            return true;
        }
        MdSurface candidate=*out;
        candidate.operation = "定義";
        if (chat_relation_question_topic(c,&candidate) ||
            (c.at < c.end && chat_body(c,&candidate))) {
            *out=candidate;
            return true;
        }
        return chat_question_fallback(original,fallback,interrogative,out);
    }
    return chat_question_fallback(original,c,interrogative,out);
}

static bool gratitude(Cursor c, MdSurface *out) {
    size_t start = c.at;
    if (!dialogue_since(&c,13u) || !take(&c,GRATITUDE)) return false;
    bool english_input = (unsigned char)c.source[c.tokens[start].span.begin] < 0x80u;
    if (token_is(&c,start,"thank") && !take(&c,YOU)) return false;
    (void)take(&c,COMMA);
    if (c.at < c.end) {
        if ((english_input && !take(&c,ANAPHOR)) || !take(&c,HELPFUL) || c.at != c.end) return false;
        out->object_kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
    }
    out->operation = "感謝";
    out->output_locale = english_input ? "en" : "ja";
    return true;
}

static bool explicit_detail(Cursor *c)
{
    if (peek(c) != MOD_STYLE || strcmp(c->tokens[c->at].value,"詳述")) return false;
    ++c->at;
    return true;
}

static bool english_detail(Cursor *c)
{
    Cursor trial = *c;
    bool preposition = take(&trial,MOD_IN);
    if (take(&trial,ARTICLE) && !take_word(&trial,"bit") && !take_word(&trial,"little")) return false;
    bool more = take_word(&trial,"more") || take_word(&trial,"further");
    if (!more) (void)take_word(&trial,"greater");
    bool detail = explicit_detail(&trial) || take_word(&trial,"details");
    if (!detail && (!more || preposition)) return false;
    *c = trial;
    return true;
}

static bool english_answer_reference(Cursor *c, MdSurfaceSpan *source)
{
    if (result_reference(c,source)) return true;
    Cursor trial = *c;
    if ((!take_word(&trial,"your") && !take(&trial,DEFINITE)) || !take(&trial,RESULT)) return false;
    *source = (MdSurfaceSpan){trial.tokens[c->at].extent.begin,trial.tokens[trial.at-1].extent.end};
    *c = trial;
    return true;
}

static bool explanation_locale(Cursor c, const char **locale, bool *invalid)
{
    if (c.at == c.end) return true;
    if (peek(&c) != MOD_IN && peek(&c) != MOD_LANGUAGE) return false;
    MdSurface display = {0};
    if (!chat_modifiers(c,&display) || display.unresolved_constraint.end || !display.output_locale ||
        display.output_format || display.style || display.amount || !set_modifier(locale,display.output_locale)) {
        *invalid = true;
        return false;
    }
    return true;
}

static bool english_explanation_followup(Cursor c, MdSurfaceSpan *source,
                                           const char **locale, bool *invalid)
{
    bool elaboration = take_word(&c,"elaborate");
    if (!elaboration) {
        if (take(&c,TELL)) (void)take(&c,ME);
        else if (peek(&c) == CHAT_ACTION && !strcmp(c.tokens[c.at].value,"説明")) ++c.at;
        else return false;
    }
    bool detail = english_detail(&c);
    bool introduced = take(&c,ABOUT) || (elaboration && take_word(&c,"on"));
    bool referenced = english_answer_reference(&c,source);
    detail = english_detail(&c) || detail;
    return (elaboration || detail) && (!introduced || referenced) &&
           explanation_locale(c,locale,invalid);
}

static bool japanese_detail(Cursor *c)
{
    Cursor trial = *c;
    bool comparative = take_phrase(&trial,"もう") || take_phrase(&trial,"もっと") ||
                       take_phrase(&trial,"より") || take_phrase(&trial,"さらに");
    (void)(take_phrase(&trial,"少し") || take_phrase(&trial,"すこし") ||
           take_phrase(&trial,"ちょっと"));
    bool detail = explicit_detail(&trial);
    if (!detail && !comparative) return false;
    *c = trial;
    return true;
}

static bool detail_noun(Cursor *c)
{
    return take_phrase(c,"続き") || take_phrase(c,"詳細");
}

static bool japanese_answer_reference(Cursor *c, MdSurfaceSpan *source, bool *expansion)
{
    Cursor trial = *c;
    bool demonstrative = take(&trial,ANAPHOR);
    bool earlier = !demonstrative && take(&trial,LAST);
    if (demonstrative || earlier) {
        bool named = take(&trial,RESULT) || take_phrase(&trial,"答え") ||
                     take_phrase(&trial,"説明") || take_phrase(&trial,"話");
        if (earlier && !named) return false;
        Cursor complement = trial;
        if (take(&complement,TERM_OF) && detail_noun(&complement)) {
            trial = complement;
            *expansion = true;
        }
    } else {
        if (!detail_noun(&trial)) return false;
        *expansion = true;
    }
    *source = (MdSurfaceSpan){trial.tokens[c->at].extent.begin,trial.tokens[trial.at-1].extent.end};
    (void)(take(&trial,OBJECT) || take(&trial,ABOUT));
    *c = trial;
    return true;
}

static bool japanese_explanation_locale(Cursor *c, const char **locale, bool *invalid)
{
    if (peek(c) != MOD_LANGUAGE || c->end-c->at < 2u ||
        (!token_is(c,c->at+1,"で") && !token_is(c,c->at+1,"に"))) return true;
    Cursor choice = *c;
    choice.end = c->at+2;
    if (!explanation_locale(choice,locale,invalid)) return false;
    c->at = choice.end;
    (void)take(c,COMMA);
    return true;
}

static bool japanese_explanation_followup(Cursor c, MdSurfaceSpan *source,
                                            const char **locale, bool *invalid)
{
    bool causative = false;
    const Token *last = &c.tokens[c.end-1];
    if (last->kind == CHAT_ACTION && !strcmp(last->value,"説明")) --c.end;
    else {
        for (size_t end = c.end; end > c.at; --end) {
            Cursor predicate = c;
            predicate.at = end-1;
            if ((!take_phrase(&predicate,"聞かせて") && !take_phrase(&predicate,"聴かせて")) ||
                predicate.at != predicate.end) continue;
            causative = true;
            c.end = end-1;
            break;
        }
        if (!causative) return false;
    }
    if (!japanese_explanation_locale(&c,locale,invalid)) return false;
    bool detail = japanese_detail(&c), expansion = false;
    bool referenced = japanese_answer_reference(&c,source,&expansion);
    if (!japanese_explanation_locale(&c,locale,invalid)) return false;
    detail = japanese_detail(&c) || detail;
    return (detail || expansion || (causative && referenced)) && explanation_locale(c,locale,invalid);
}

static bool elliptical_detail_followup(Cursor c, bool english_source, const char **locale, bool *invalid)
{
    if (!english_source && !japanese_explanation_locale(&c,locale,invalid)) return false;
    size_t beginning = c.at;
    bool detail = english_source ? english_detail(&c) : japanese_detail(&c);
    if (!detail || c.at == beginning) return false;
    Cursor marker = c;
    marker.at = c.at-1;
    if (!explicit_detail(&marker) && !(english_source && take_word(&marker,"details"))) return false;
    return explanation_locale(c,locale,invalid);
}

static bool explanation_followup(Cursor c, MdSurface *out, bool *invalid)
{
    if (c.at == c.end) return false;
    for (size_t i = c.at; i < c.end; ++i)
        if (c.tokens[i].kind == QUOTE) return false;
    bool english_source = (unsigned char)c.source[c.tokens[c.at].span.begin] < 0x80u;
    MdSurfaceSpan reference = {0};
    const char *locale = NULL;
    bool matched = elliptical_detail_followup(c,english_source,&locale,invalid);
    if (!matched && !*invalid) {
        locale = NULL;
        matched = english_source ? english_explanation_followup(c,&reference,&locale,invalid) :
                                   japanese_explanation_followup(c,&reference,&locale,invalid);
    }
    if (!matched) return false;
    out->kind = MD_SURFACE_CHAT;
    out->operation = "説明";
    out->style = "詳細";
    out->output_locale = locale;
    out->object_kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
    out->object = reference;
    return true;
}

static bool result_sentence_reference(Cursor *c, size_t *part)
{
    Cursor trial=*c;
    (void)take(&trial,DEFINITE);
    for (size_t end=trial.at+1u; end<trial.end; ++end) {
        if (trial.tokens[end].kind!=MOD_COUNT || !trial.tokens[end].value ||
            strcmp(trial.tokens[end].value,"文")) continue;
        Cursor ordinal=trial;
        ordinal.end=end;
        if (ordinal.end>ordinal.at && ordinal.tokens[ordinal.end-1u].kind==TERM_OF) --ordinal.end;
        size_t selected=0;
        if (!candidate_ordinal(ordinal,true,&selected) || !selected) continue;
        trial.at=end+1u;
        (void)take(&trial,OBJECT);
        *part=selected;
        *c=trial;
        return true;
    }
    return false;
}

static bool style_result_reference(Cursor *c,const char *operation,MdSurfaceSpan *target,
                                   const char **referenced_operation,size_t *result_part)
{
    *referenced_operation=NULL;
    *result_part=0;
    if (c->profile.c70_revision>=69u && result_sentence_reference(c,result_part)) return true;
    if (dialogue_since(c,36u) && c->end-c->at>=2u) {
        Cursor reference=*c;
        MdSurface result={.operation=operation};
        reference.end=reference.at+2u;
        if (requested_result(reference,&result)) {
            *target=result.object;
            *referenced_operation=result.referenced_operation;
            c->at+=2u;
            return true;
        }
    }
    if (!take(c,ANAPHOR)) return false;
    *target=c->tokens[c->at-1u].span;
    return true;
}

static bool result_style_followup(Cursor c, MdSurface *out)
{
    if (!dialogue_since(&c,35u) || c.at == c.end) return false;
    Cursor trial = c;
    const char *operation = "書換え";
    const char *referenced_operation = NULL;
    size_t result_part = 0;
    bool explicit_target = false;
    MdSurfaceSpan target = {0};
    bool japanese_input = (unsigned char)trial.source[trial.tokens[trial.at].extent.begin] >= 0x80u;

    if (text_revision_action(peek(&trial),trial.tokens[trial.at].value)) {
        operation = trial.tokens[trial.at++].value;
        if (!style_result_reference(&trial,operation,&target,&referenced_operation,&result_part)) return false;
        explicit_target = true;
    } else if (take_word(&trial,"make")) {
        if (!dialogue_since(&c,36u)) (void)take(&trial,ARTICLE);
        if (!style_result_reference(&trial,operation,&target,&referenced_operation,&result_part)) return false;
        explicit_target = true;
        japanese_input = false;
    } else if (result_sentence_reference(&trial,&result_part)) {
        explicit_target = true;
        japanese_input = true;
    } else if (take(&trial,ANAPHOR)) {
        target = trial.tokens[trial.at-1u].span;
        explicit_target = true;
        (void)take(&trial,OBJECT);
    }

    (void)take_word(&trial,"more");
    (void)take_word(&trial,"much");
    (void)take_word(&trial,"もっと");
    (void)take_phrase(&trial,"もっと");
    if (peek(&trial) != MOD_STYLE || !trial.tokens[trial.at].value) return false;
    const char *style = trial.tokens[trial.at++].value;
    if (!strcmp(style,"自然") && trial.profile.c70_revision<69u) return false;
    if (japanese_input) {
        (void)take_phrase(&trial,"に");
        (void)take_phrase(&trial,"して");
        (void)take_phrase(&trial,"ください");
    }
    (void)take(&trial,PLEASE);
    if (trial.at != trial.end) return false;

    MdSurface result = *out;
    if (!set_modifier(&result.style,style)) return false;
    result.operation = !strcmp(style,"自然") ? "書換え" : operation;
    result.referenced_operation = referenced_operation;
    result.result_part = result_part;
    result.object_kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
    if (explicit_target) result.object = target;
    *out = result;
    return true;
}

static const char *draft_role_name(ComposeRole role)
{
    if (role == ROLE_AUDIENCE) return "読者";
    if (role == ROLE_PURPOSE) return "目的";
    if (role == ROLE_DEADLINE) return "期限";
    return NULL;
}

static bool draft_role_action(TokenKind kind, const char *value)
{
    return revision_action(kind,value);
}

static bool draft_role_value(Cursor c, size_t begin, size_t end, MdSurfaceSpan *value)
{
    if (begin >= end) return false;
    for (size_t i = begin; i < end; ++i) {
        TokenKind kind = c.tokens[i].kind;
        if (kind == SEPARATOR || kind == STOP || kind == QUERY || kind == IF || kind == UNLESS ||
            kind == THEN || kind == ALSO || kind == REPLACE || kind == SWITCH || kind == CHAT_ACTION)
            return false;
    }
    const Token *first = &c.tokens[begin], *last = &c.tokens[end-1u];
    *value = end-begin == 1u && first->kind == QUOTE ? first->span :
             (MdSurfaceSpan){first->extent.begin,last->extent.end};
    return value->begin < value->end;
}

static bool set_draft_role_revision(Cursor c, MdSurface *out, const char *role,
                                    size_t target_begin, size_t target_end,
                                    size_t value_begin, size_t value_end)
{
    MdSurfaceSpan target = {0}, value = {0};
    MdSurfaceTargetKind target_kind = MD_SURFACE_TARGET_NONE;
    if (!role || !draft_role_value(c,value_begin,value_end,&value)) return false;
    if (target_begin < target_end) {
        Cursor named = c;
        named.at = target_begin;
        named.end = target_end;
        if (!chat_target(named,&target,&target_kind,false) ||
            (target_kind != MD_SURFACE_TARGET_LATEST_JUDGMENT &&
             target_kind != MD_SURFACE_TARGET_JUDGMENT_ID)) return false;
    } else target_kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
    out->object = target;
    out->object_kind = target_kind;
    out->draft_role = role;
    out->role_replacement = value;
    out->operation = "書換え";
    out->kind = MD_SURFACE_CHAT;
    out->after_previous = true;
    return true;
}

static bool draft_role_revision(Cursor c, MdSurface *out)
{
    if (!c.profile.draft_role_edits || !dialogue_since(&c,35u) || c.at == c.end) return false;
    bool action = false;
    if (draft_role_action(peek(&c),c.tokens[c.at].value)) {
        ++c.at;
        action = true;
    }
    if (c.at < c.end && draft_role_action(c.tokens[c.end-1u].kind,c.tokens[c.end-1u].value)) {
        --c.end;
        action = true;
    }
    if (!action || c.at == c.end) return false;

    /* Target-first forms: "前の回答の読者を...に変更". */
    for (size_t separator = c.at+1u; separator+1u < c.end; ++separator) {
        if (c.tokens[separator].kind != TERM_OF || !token_is(&c,separator,"の")) continue;
        ComposeRole role = composition_role(&c,separator+1u,true);
        const char *name = draft_role_name(role);
        if (!name) continue;
        size_t value_start = separator+2u;
        if (value_start < c.end && c.tokens[value_start].kind == OBJECT) ++value_start;
        for (size_t replacement = value_start+1u; replacement < c.end; ++replacement) {
            if (c.tokens[replacement].kind != TO) continue;
            MdSurface trial = *out;
            if (set_draft_role_revision(c,&trial,name,c.at,separator,value_start,replacement)) {
                *out = trial;
                return true;
            }
        }
    }

    /* Role-first forms: "change the audience of the previous answer to...";
       omitting the target means the latest result in this same conversation. */
    size_t role_at = c.at;
    if (role_at < c.end && (c.tokens[role_at].kind == ARTICLE || c.tokens[role_at].kind == DEFINITE)) ++role_at;
    ComposeRole role = role_at < c.end ? composition_role(&c,role_at,true) : ROLE_NONE;
    const char *name = draft_role_name(role);
    if (!name) return false;
    size_t after_role = role_at+1u;
    if (after_role < c.end && c.tokens[after_role].kind == OBJECT) ++after_role;
    size_t of = c.end;
    for (size_t i = after_role; i < c.end; ++i)
        if (c.tokens[i].kind == TERM_OF) { of = i; break; }
    if (of < c.end) {
        size_t target_begin = of+1u;
        for (size_t replacement = target_begin+1u; replacement < c.end; ++replacement) {
            if (c.tokens[replacement].kind != TO) continue;
            MdSurface trial = *out;
            if (set_draft_role_revision(c,&trial,name,target_begin,replacement,
                                        replacement+1u,c.end)) {
                *out = trial;
                return true;
            }
        }
    }
    if (after_role < c.end && c.tokens[after_role].kind == TO) {
        MdSurface trial = *out;
        if (set_draft_role_revision(c,&trial,name,c.end,c.end,after_role+1u,c.end)) {
            *out = trial;
            return true;
        }
    }
    for (size_t replacement = after_role+1u; replacement < c.end; ++replacement) {
        if (c.tokens[replacement].kind != TO) continue;
        MdSurface trial = *out;
        if (set_draft_role_revision(c,&trial,name,c.end,c.end,after_role,replacement)) {
            *out = trial;
            return true;
        }
    }
    return false;
}

static bool trim_request_suffix(Cursor *c,bool *polite)
{
    bool interrogative=false;
    if (polite) *polite=false;
    while (c->at<c->end) {
        TokenKind kind=c->tokens[c->end-1u].kind;
        if (kind==QUERY) interrogative=true;
        else if (kind!=STOP && kind!=PLEASE && kind!=COMMA) break;
        if (kind==PLEASE && polite) *polite=true;
        --c->end;
    }
    return interrogative;
}

static bool chat_request(Cursor c, MdSurface *out)
{
    bool interrogative=trim_request_suffix(&c,NULL);
    c=request_body(c);
    if (peek(&c) == DO && c.at+1 < c.end && c.tokens[c.at+1].kind == NOT) {
        c.at += 2;
        out->negative_request = true;
    }
    if (take(&c,NOWANT)) out->negative_request = true;
    if (c.at < c.end && c.tokens[c.end-1].kind == NOWANT) {
        --c.end;
        out->negative_request = true;
    }
    (void)take(&c,PLEASE);
    MdSurface trial = *out;
    if (dialogue_since(&c,20u) && !trial.negative_request) {
        bool invalid_display = false;
        if (explanation_followup(c,&trial,&invalid_display)) {
            *out = trial;
            return true;
        }
        if (invalid_display) return false;
    }
    if (!trial.negative_request && !interrogative && result_style_followup(c,&trial)) {
        trial.kind = MD_SURFACE_CHAT;
        *out = trial;
        return true;
    }
    if (!trial.negative_request && !interrogative && draft_role_revision(c,&trial)) {
        *out = trial;
        return true;
    }
    const char *action_before_quote_operation=NULL;
    if (dialogue_since(&c,36u)) {
        for (size_t i=c.at; i+1u<c.end; ++i) {
            if ((!token_is(&c,i,":") && !token_is(&c,i,"：")) || c.end-i!=2u ||
                c.tokens[i+1u].kind!=QUOTE) continue;
            size_t end=i;
            while (end>c.at && c.tokens[end-1u].kind==PLEASE) --end;
            if (end>c.at && c.tokens[end-1u].kind==CHAT_ACTION) {
                action_before_quote_operation=c.tokens[end-1u].value;
                break;
            }
        }
    }
    bool greeting_time = take(&c,GREETING_GOOD);
    if (!greeting_time && gratitude(c,&trial)) {
        trial.kind = MD_SURFACE_CHAT;
        *out = trial;
        return true;
    }
    if (peek(&c) == GREETING && c.end-c.at == 1 &&
        (greeting_time == (c.tokens[c.at].value != NULL))) {
        trial.operation = "挨拶";
        if (c.profile.normalized_greeting) {
            bool source_english=false;
            if (!md_language_greeting(c.source+trial.span.begin,trial.span.end-trial.span.begin,
                                      &trial.dialogue_meaning.value.greeting.kind,&source_english)) return false;
            trial.dialogue_meaning.kind=MD_SURFACE_MEANING_GREETING;
            trial.dialogue_meaning.value.greeting.source_english=source_english;
        }
        if (c.profile.dialogue)
            trial.output_locale = (unsigned char)c.source[c.tokens[c.at].span.begin] < 0x80u ? "en" : "ja";
    } else if (greeting_time) return false;
    else {
        Cursor candidate_cursor=c;
        MdSurface candidate=trial;
        bool candidate_parsed=false;
        if (c.profile.dialogue && take(&candidate_cursor,TELL)) {
            (void)take(&candidate_cursor,ME);
            (void)take(&candidate_cursor,ABOUT);
            candidate.operation="説明";
            candidate_parsed=chat_body(candidate_cursor,&candidate);
        } else if (action_before_quote_operation) {
            candidate.operation=action_before_quote_operation;
            candidate_parsed=chat_body(candidate_cursor,&candidate);
        } else if (peek(&candidate_cursor)==CHAT_ACTION) {
            candidate.operation=candidate_cursor.tokens[candidate_cursor.at++].value;
            if (!strcmp(candidate.operation,"項目抽出")) (void)take(&candidate_cursor,ACTION_PARTICLE);
            (void)take(&candidate_cursor,PLEASE);
            candidate_parsed=chat_action_body(candidate_cursor,&candidate);
        }
        if (candidate_parsed) trial=candidate;
        else if (!chat_suffix(c,&trial)) {
            trial = *out;
            if (!chat_question(c,interrogative,&trial)) {
                trial = *out;
                trial.operation = "再表示";
                if (!object_and_modifiers(c,&trial,true) || trial.unresolved_constraint.end) {
                    trial = *out;
                    if (c.at == c.end || !chat_modifiers(c,&trial) || trial.unresolved_constraint.end ||
                        (peek(&c) != AGAIN && !trial.output_locale && !trial.output_format && !trial.style)) return false;
                    trial.operation = "再表示";
                    trial.object_kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
                }
            }
        }
    }
    trial.kind = MD_SURFACE_CHAT;
    *out = trial;
    return true;
}

/* Count groups retain their original ranges and the name of the counted kind. */
typedef struct {
    MdSurfaceOperand amount;
    MdSurfaceSpan head, selector;
    size_t color;
    bool additional;
} QuantityGroup;

typedef struct {
    QuantityGroup groups[MD_SURFACE_QUANTITY_LIMIT];
    size_t count;
    MdSurfaceSpan target;
} QuantityStory;

typedef struct { const char *en, *ja; } CountColor;
static const CountColor count_colors[] = {
    {"red","赤"}, {"blue","青"}, {"green","緑"}, {"yellow","黄"},
    {"white","白"}, {"black","黒"}, {"brown","茶"}, {"orange","オレンジ"},
    {"purple","紫"}, {"pink","ピンク"}, {"gray","灰"}, {"grey","灰"}
};

static bool take_word(Cursor *c, const char *word)
{
    if (!token_is(c,c->at,word)) return false;
    ++c->at;
    return true;
}

/* Match a contiguous grammatical phrase at complete token boundaries. */
static bool take_phrase(Cursor *c, const char *phrase)
{
    if (c->at == c->end) return false;
    size_t begin = c->tokens[c->at].extent.begin;
    size_t n = strlen(phrase);
    if (n > c->tokens[c->end-1].extent.end-begin || memcmp(c->source+begin,phrase,n))
        return false;
    size_t i = c->at;
    while (i < c->end && c->tokens[i].extent.end < begin+n) ++i;
    if (i == c->end || c->tokens[i].extent.end != begin+n) return false;
    c->at = i+1;
    return true;
}

static size_t quantity_color(Cursor *c, bool use_japanese)
{
    for (size_t i = 0; i < sizeof count_colors / sizeof *count_colors; ++i) {
        Cursor token = *c;
        if (use_japanese) {
            if (!take_phrase(&token,count_colors[i].ja)) continue;
            (void)take_phrase(&token,"色");
            if (!take_phrase(&token,"い") && !take_phrase(&token,"の")) continue;
        } else if (!take_word(&token,count_colors[i].en)) continue;
        *c = token;
        return i+1;
    }
    return 0;
}

static bool same_count_color(size_t a, size_t b)
{
    return !strcmp(count_colors[a-1].ja,count_colors[b-1].ja);
}

static bool english_count_head(Cursor *c, MdSurfaceSpan *head)
{
    if (peek(c) != NAME && peek(c) != UNIT) return false;
    MdSurfaceSpan raw = c->tokens[c->at].span;
    for (size_t i = raw.begin; i < raw.end; ++i)
        if (!letter((unsigned char)c->source[i])) return false;
    *head = raw;
    ++c->at;
    return true;
}

static unsigned char count_ascii_fold(unsigned char ch)
{
    return ch >= 'A' && ch <= 'Z' ? (unsigned char)(ch+('a'-'A')) : ch;
}

static size_t count_head_length(const char *s, size_t n)
{
    if (n > 2 && count_ascii_fold((unsigned char)s[n-1]) == 's' &&
        count_ascii_fold((unsigned char)s[n-2]) != 's') return n-1;
    return n;
}

static bool same_count_head(const char *s, MdSurfaceSpan a, MdSurfaceSpan b, bool use_japanese)
{
    size_t na = a.end-a.begin, nb = b.end-b.begin;
    if (!na || !nb) return false;
    if (use_japanese) return na == nb && !memcmp(s+a.begin,s+b.begin,na);
    na = count_head_length(s+a.begin,na);
    nb = count_head_length(s+b.begin,nb);
    if (na != nb) return false;
    for (size_t i = 0; i < na; ++i)
        if (count_ascii_fold((unsigned char)s[a.begin+i]) !=
            count_ascii_fold((unsigned char)s[b.begin+i])) return false;
    return true;
}

static bool unsigned_group_amount(Cursor *c, MdSurfaceOperand *amount)
{
    return (peek(c) == NUMBER || peek(c) == NUMBER_WORD) &&
           operand(c,amount,true) && !amount->reference.end;
}

static bool english_quantity_group(Cursor *c, QuantityGroup *group)
{
    size_t begin = c->at;
    group->additional = take_word(c,"another");
    if (!unsigned_group_amount(c,&group->amount)) return false;
    if (!group->additional)
        group->additional = take_word(c,"more") || take_word(c,"additional");
    size_t descriptor = c->at;
    group->color = quantity_color(c,false);
    if (!group->amount.unit.end) {
        if (!english_count_head(c,&group->head)) return false;
        group->amount.unit = group->head;
        group->amount.unit_id = "item";
        group->selector = (MdSurfaceSpan){c->tokens[descriptor].extent.begin,group->head.end};
    } else if (group->color || !group->amount.unit_id) return false;
    group->amount.quantity_span = (MdSurfaceSpan){c->tokens[begin].extent.begin,
                                                   c->tokens[c->at-1].extent.end};
    return true;
}

static bool english_pool(Cursor *c, bool existential)
{
    if (!existential && !take_word(c,"are") && !take_word(c,"is")) return false;
    if (!take_word(c,"in") && !take_word(c,"on")) return existential && c->at == c->end;
    (void)take(c,DEFINITE);
    (void)take(c,ARTICLE);
    MdSurfaceSpan place;
    static const char *const clause_links[] = {
        "who", "whom", "whose", "which", "where", "when", "while",
        "before", "after", "until", "since", "although", "though",
        "but", "or", "except", "including", "excluding", "provided", "assuming"
    };
    if (c->at == c->end) return false;
    while (c->at < c->end) {
        for (size_t i = 0; i < sizeof clause_links / sizeof *clause_links; ++i)
            if (token_is(c,c->at,clause_links[i])) return false;
        if (!english_count_head(c,&place)) return false;
    }
    return true;
}

static bool quantity_enumeration(Cursor *facts, bool use_japanese, QuantityStory *story);

static bool english_total(Cursor facts, Cursor question, QuantityStory *story)
{
    if (!take_word(&question,"how") || !take_word(&question,"many")) return false;
    size_t head = question.at;
    if (!english_count_head(&question,&story->target)) return false;
    const char *asked_unit = unit_id(&question,head);
    bool count = take_word(&question,"are");
    if (count && !take_word(&question,"there")) return false;
    bool plain = dialogue_since(&question,33u) && count && question.at == question.end;
    if (!plain && !take_word(&question,"altogether") &&
        (!take_word(&question,"in") || !take_word(&question,"total"))) return false;
    if (question.at != question.end) return false;
    bool existential = take_word(&facts,"there");
    if (existential && !take_word(&facts,"are") && !take_word(&facts,"is")) return false;
    if (!quantity_enumeration(&facts,false,story) || !english_pool(&facts,existential)) return false;
    const QuantityGroup *first = &story->groups[0], *second = &story->groups[1];
    if (!first->head.end) {
        if (story->count != 2u || second->head.end || !asked_unit ||
            strcmp(asked_unit,first->amount.unit_id) || strcmp(asked_unit,second->amount.unit_id))
            return false;
        story->target = (MdSurfaceSpan){0};
        return true;
    }
    for (size_t i = 0; i < story->count; ++i)
        if (!same_count_head(facts.source,story->groups[i].head,story->target,false)) return false;
    return true;
}

static bool japanese_quantity_nominal(Cursor *c, const char *particle, MdSurfaceSpan *head)
{
    size_t first = c->at;
    while (c->at < c->end && !token_is(c,c->at,particle)) {
        MdSurfaceSpan token = c->tokens[c->at].span;
        size_t at = token.begin;
        while (at < token.end) if (!name_character(rune(c->source,&at))) return false;
        TokenKind category = c->tokens[c->at].kind;
        if (category != NAME && category != DOCUMENT && category != UNIT) return false;
        ++c->at;
    }
    if (first == c->at || c->at == c->end) return false;
    *head = (MdSurfaceSpan){c->tokens[first].extent.begin,c->tokens[c->at-1].extent.end};
    return take_word(c,particle);
}

static bool japanese_counted_subject(Cursor *c, MdSurfaceSpan *name)
{
    if (!take_word(c,"この")) (void)take_word(c,"その");
    Cursor subject = *c;
    if (!japanese_quantity_nominal(&subject,"は",name)) {
        subject = *c;
        if (!japanese_quantity_nominal(&subject,"が",name)) return false;
    }
    (void)take(&subject,COMMA);
    *c = subject;
    return true;
}

static bool japanese_count_unit(Cursor *c, MdSurfaceSpan *span, const char **id)
{
    const char *unit = unit_id(c,c->at);
    if (!unit || !strcmp(unit,"kilo-unspecified")) return false;
    *span = c->tokens[c->at++].span;
    *id = unit;
    return true;
}

static const char *japanese_counter_question(Cursor *q)
{
    Cursor trial = *q;
    if (!take_word(&trial,"何")) return NULL;
    MdSurfaceSpan unit;
    const char *id;
    if (!japanese_count_unit(&trial,&unit,&id)) return NULL;
    *q = trial;
    return id;
}

static bool japanese_inventory_predicate(Cursor *c, bool *past);

static bool japanese_count_question_end(Cursor q, bool allow_past)
{
    if (q.at == q.end) return true;
    bool past;
    if (!take_word(&q,"です") && (!japanese_inventory_predicate(&q,&past) || (!allow_past && past)))
        return false;
    (void)take_word(&q,"か");
    return q.at == q.end;
}

static bool japanese_count_amount(Cursor *c, MdSurfaceOperand *amount)
{
    size_t start = c->at;
    if (!unsigned_group_amount(c,amount) ||
        (!amount->unit.end && !japanese_count_unit(c,&amount->unit,&amount->unit_id)) ||
        !amount->unit_id) return false;
    amount->quantity_span = (MdSurfaceSpan){c->tokens[start].extent.begin,c->tokens[c->at-1].extent.end};
    return true;
}

static bool japanese_addition(Cursor *c)
{
    return take_phrase(c,"さらに") || take_phrase(c,"追加で");
}

static bool japanese_quantity_group(Cursor *c, QuantityGroup *group)
{
    size_t first = c->at;
    group->additional = japanese_addition(c);
    size_t descriptor = c->at;
    group->color = quantity_color(c,true);
    if (!japanese_quantity_nominal(c,"が",&group->head)) return false;
    group->selector = (MdSurfaceSpan){c->tokens[descriptor].extent.begin,group->head.end};
    if (!group->additional) group->additional = japanese_addition(c);
    if (!unsigned_group_amount(c,&group->amount)) return false;
    if (!group->amount.unit.end &&
        !japanese_count_unit(c,&group->amount.unit,&group->amount.unit_id)) return false;
    if (!group->amount.unit_id || !strcmp(group->amount.unit_id,"kilo-unspecified")) return false;
    group->amount.quantity_span = (MdSurfaceSpan){c->tokens[first].extent.begin,
                                                   c->tokens[c->at-1].extent.end};
    return true;
}

static bool japanese_first_quantity(Cursor *c, QuantityGroup *group)
{
    Cursor trial = *c;
    if (japanese_quantity_group(&trial,group)) { *c = trial; return true; }
    *group = (QuantityGroup){0};
    MdSurfaceSpan place;
    if (!japanese_quantity_nominal(c,"に",&place)) return false;
    (void)take(c,TOPIC);
    return japanese_quantity_group(c,group);
}

static bool quantity_enumeration(Cursor *facts, bool use_japanese, QuantityStory *story)
{
    QuantityGroup *first = &story->groups[0];
    if (!(use_japanese ? japanese_first_quantity(facts,first) : english_quantity_group(facts,first)) ||
        first->additional) return false;
    size_t limit = dialogue_since(facts,21u) ? MD_SURFACE_QUANTITY_LIMIT : 2u;
    story->count = 1u;
    while (story->count < limit) {
        if (take(facts,COMMA)) {
            if (!use_japanese) (void)take(facts,AND);
        } else if (!take(facts,AND)) break;
        QuantityGroup *group = &story->groups[story->count];
        if (!(use_japanese ? japanese_quantity_group(facts,group) : english_quantity_group(facts,group)))
            return false;
        ++story->count;
    }
    return story->count >= 2u;
}

static bool japanese_total(Cursor facts, Cursor question, QuantityStory *story)
{
    bool explicit_total = take_phrase(&question,"合わせて") || take_phrase(&question,"あわせて") ||
                          take_phrase(&question,"全部で") || take_phrase(&question,"合計で") ||
                          take_phrase(&question,"合計");
    MdSurfaceSpan target = {0};
    if (explicit_total) {
        (void)take(&question,COMMA);
        (void)take(&question,TOPIC);
    } else if (!dialogue_since(&question,33u) || !japanese_counted_subject(&question,&target)) return false;
    const char *asked_unit = japanese_counter_question(&question);
    if (!asked_unit) return false;
    if (explicit_total) {
        if (take_word(&question,"です")) (void)take_word(&question,"か");
        if (question.at != question.end) return false;
    } else if (!japanese_count_question_end(question,false)) return false;
    if (!quantity_enumeration(&facts,true,story)) return false;
    if (!take_phrase(&facts,"あります") && !take_phrase(&facts,"います") &&
        !take_phrase(&facts,"です")) return false;
    if (facts.at != facts.end) return false;
    story->target = target.end ? target : story->groups[0].head;
    for (size_t i = 0; i < story->count; ++i) {
        const QuantityGroup *group = &story->groups[i];
        if (strcmp(group->amount.unit_id,asked_unit) ||
            !same_count_head(facts.source,group->head,story->target,true)) return false;
    }
    return true;
}

static bool contains_quantity_group(Cursor c)
{
    for (; c.at < c.end; ++c.at) {
        TokenKind kind = peek(&c);
        if (kind == QUOTE) continue;
        Cursor candidate = c;
        QuantityGroup group = {0};
        if (kind == NUMBER || kind == NUMBER_WORD || token_is(&c,c.at,"another")) {
            if (english_quantity_group(&candidate,&group)) return true;
        } else if ((kind == NAME || kind == DOCUMENT || kind == UNIT) &&
                   (unsigned char)c.source[c.tokens[c.at].extent.begin] >= 0x80u &&
                   japanese_quantity_group(&candidate,&group)) return true;
    }
    return false;
}

static bool quantity_story(Cursor c, MdSurface *out)
{
    while (c.end > c.at &&
           (c.tokens[c.end-1].kind == QUERY || c.tokens[c.end-1].kind == STOP)) --c.end;
    size_t divide = c.at;
    while (divide < c.end && c.tokens[divide].kind != STOP) ++divide;
    if (divide == c.end || divide == c.at || divide+1 == c.end) return false;
    Cursor facts = c, question = c;
    facts.end = divide;
    question.at = divide+1;
    QuantityStory story = {0};
    bool valid = (unsigned char)c.source[c.tokens[question.at].extent.begin] < 0x80u ?
        english_total(facts,question,&story) : japanese_total(facts,question,&story);
    if (!valid) return false;
    for (size_t i = 1; i < story.count; ++i) {
        const QuantityGroup *group = &story.groups[i];
        /* An explicit addition is relative to the earlier list. Otherwise
           this group must be disjoint from each earlier group. */
        if (group->additional) continue;
        if (!group->color) return false;
        for (size_t j = 0; j < i; ++j)
            if (!story.groups[j].color || same_count_color(group->color,story.groups[j].color))
                return false;
    }
    out->kind = MD_SURFACE_ARITHMETIC;
    out->operation = "加算";
    out->quantity_story = true;
    out->counted_target = story.target;
    for (size_t i = 0; i < story.count; ++i) {
        MdSurfaceOperand *argument = i == 0u ? &out->left : i == 1u ? &out->right :
                                                 &out->quantity_more[i-2u];
        *argument = story.groups[i].amount;
        argument->quantity_group = story.groups[i].selector;
    }
    if (story.count > 2u) out->quantity_count = story.count;
    out->persist_quantity_groups = dialogue_since(&c,16u) && out->left.quantity_group.end &&
                                   out->right.quantity_group.end;
    return true;
}

typedef struct {
    QuantityGroup whole, part;
    MdSurfaceSpan scope, property;
    MdSurfaceQuantityRelation kind;
    bool past, time_open, total;
} QuantityRelation;

static bool quantity_word_one_of(Cursor *c, const char *const *words, size_t count, bool japanese_mode)
{
    for (size_t i = 0; i < count; ++i)
        if (japanese_mode ? take_phrase(c,words[i]) : take_word(c,words[i])) return true;
    return false;
}

static bool lexical_quantity_noun(const char *word, size_t bytes, bool english_mode)
{
    if (md_senses_lookup(english_mode,word,bytes).count) return true;
    MdLexiconMatch match;
    MdLexiconLanguage language = english_mode ? MD_LEXICON_ENGLISH : MD_LEXICON_JAPANESE;
    MdLexiconStatus status = md_lexicon_lookup(language,MD_LEXICON_NOUN,word,bytes,&match);
    return status == MD_LEXICON_MATCH || status == MD_LEXICON_AMBIGUOUS;
}

static bool quantity_noun(const char *source, MdSurfaceSpan span, bool english_mode)
{
    size_t bytes = span.end-span.begin;
    if (!bytes) return false;
    const char *word = source+span.begin;
    if (!english_mode) return lexical_quantity_noun(word,bytes,false);

    char key[128];
    if (bytes >= sizeof key) return false;
    for (size_t i = 0; i < bytes; ++i) key[i] = (char)count_ascii_fold((unsigned char)word[i]);
    key[bytes] = '\0';
    if (lexical_quantity_noun(key,bytes,true)) return true;
    const char *root = NULL;
    if (md_senses_english_bases(key,bytes,&root) == 1 && root &&
        lexical_quantity_noun(root,strlen(root),true)) return true;
    size_t base = count_head_length(key,bytes);
    if (base == bytes) return false;
    if (lexical_quantity_noun(key,base,true)) return true;
    if (base < 2u || key[base-1u] != 'e') return false;
    if (lexical_quantity_noun(key,base-1u,true)) return true;
    if (base < 3u || key[base-2u] != 'i') return false;
    key[base-2u] = 'y';
    return lexical_quantity_noun(key,base-1u,true);
}

static bool stated_english_count(Cursor *c, QuantityGroup *group)
{
    return english_quantity_group(c,group) && group->head.end && !group->additional && !group->color &&
           quantity_noun(c->source,group->head,true);
}

static bool english_scope_word(Cursor *c, MdSurfaceSpan *word)
{
    static const char *const clause_boundary[] = {
        "before","after","since","until","during","while","when","unless","given",
        "although","though","except","including","excluding","assuming","provided","on","at"
    };
    Cursor trial = *c;
    if (quantity_word_one_of(&trial,clause_boundary,sizeof clause_boundary/sizeof *clause_boundary,false))
        return false;
    if (english_count_head(c,word)) return true;
    /* These tokens are commands elsewhere. After an article and within a
       bounded pool description they occupy a nominal slot. */
    if (peek(c) != CHAT_ACTION && peek(c) != DOCUMENT) return false;
    MdSurfaceSpan raw = c->tokens[c->at].span;
    for (size_t i = raw.begin; i < raw.end; ++i)
        if (!letter((unsigned char)c->source[i])) return false;
    *word = raw;
    ++c->at;
    return true;
}

static bool quantity_scope_name(Cursor *c, MdSurfaceSpan *scope)
{
    if (peek(c) != QUOTE || !exact_name(c,c->tokens[c->at].span,true)) return false;
    *scope = c->tokens[c->at++].span;
    return true;
}

static bool english_scope(Cursor *c, MdSurfaceSpan *scope, bool introduction)
{
    bool definite = take(c,DEFINITE);
    if (introduction && !definite) (void)take(c,ARTICLE);
    if (quantity_scope_name(c,scope)) return true;
    if (!introduction && !definite) return false;

    Cursor trial = *c;
    size_t begin = trial.at;
    (void)quantity_color(&trial,false);
    size_t noun = trial.at;
    MdSurfaceSpan word;
    size_t accepted = 0;
    for (size_t i = 0; i < 3u && english_scope_word(&trial,&word); ++i) {
        MdSurfaceSpan label = {trial.tokens[noun].extent.begin,word.end};
        if (quantity_noun(c->source,label,true)) accepted = trial.at;
    }
    if (!accepted) return false;
    *scope = (MdSurfaceSpan){c->tokens[begin].extent.begin,c->tokens[accepted-1u].extent.end};
    c->at = accepted;
    return true;
}

static bool same_quantity_scope(const char *source, MdSurfaceSpan a, MdSurfaceSpan b, bool japanese_mode)
{
    size_t n = a.end-a.begin;
    if (!n || n != b.end-b.begin) return false;
    if (japanese_mode) return !memcmp(source+a.begin,source+b.begin,n);
    for (size_t i = 0; i < n; ++i)
        if (count_ascii_fold((unsigned char)source[a.begin+i]) != count_ascii_fold((unsigned char)source[b.begin+i]))
            return false;
    return true;
}

static bool english_inventory_verb(Cursor *c, bool *past)
{
    static const char *const before[] = {"had","held","contained"};
    static const char *const now[] = {"has","holds","contains"};
    *past = quantity_word_one_of(c,before,sizeof before/sizeof *before,false);
    return *past || quantity_word_one_of(c,now,sizeof now/sizeof *now,false);
}

static bool english_inventory(Cursor c, QuantityRelation *story)
{
    if (take_word(&c,"there")) {
        story->past = take_word(&c,"were") || take_word(&c,"was");
        if ((!story->past && !take_word(&c,"are") && !take_word(&c,"is")) ||
            !stated_english_count(&c,&story->whole)) return false;
        return c.at == c.end || (take_word(&c,"in") && english_scope(&c,&story->scope,true) && c.at == c.end);
    }

    Cursor location = c;
    if (english_scope(&location,&story->scope,true)) {
        /* An inventory verb separates the pool noun phrase from the counted items. */
        for (size_t at = c.at+1u; at <= location.at && at < c.end; ++at) {
            Cursor prefix = c, tail = c;
            prefix.end = tail.at = at;
            MdSurfaceSpan scope = {0};
            if (english_scope(&prefix,&scope,true) && prefix.at == prefix.end &&
                english_inventory_verb(&tail,&story->past) && stated_english_count(&tail,&story->whole) &&
                tail.at == tail.end) {
                story->scope = scope;
                return true;
            }
        }
    }

    *story = (QuantityRelation){0};
    if (!stated_english_count(&c,&story->whole)) return false;
    story->past = take_word(&c,"were") || take_word(&c,"was");
    return (story->past || take_word(&c,"are") || take_word(&c,"is")) &&
           take_word(&c,"in") && english_scope(&c,&story->scope,true) && c.at == c.end;
}

static bool english_subset_anchor(Cursor c, QuantityRelation *story)
{
    if (!take_word(&c,"of") || !take(&c,DEFINITE) || !stated_english_count(&c,&story->whole))
        return false;
    story->time_open = true;
    return c.at == c.end || (take_word(&c,"in") && english_scope(&c,&story->scope,true) && c.at == c.end);
}

static bool english_removal_verb(Cursor *c, bool passive)
{
    if (passive) return take_word(c,"removed") || take_word(c,"taken");
    return take_word(c,"removed") || take_word(c,"took");
}

static bool english_removal_tail(Cursor c, const QuantityRelation *story)
{
    bool outside = take_word(&c,"out");
    if (outside && !take_word(&c,"of")) return false;
    if (!outside && !take_word(&c,"from")) return false;
    if (take_word(&c,"there")) return c.at == c.end;
    MdSurfaceSpan scope = {0};
    return english_scope(&c,&scope,false) && c.at == c.end &&
           same_quantity_scope(c.source,scope,story->scope,false);
}

static bool english_removal(Cursor c, QuantityRelation *story)
{
    if (!story->past || !story->scope.end) return false;
    (void)take_word(&c,"then");
    Cursor tail = c;
    QuantityGroup part = {0};
    if (stated_english_count(&tail,&part)) {
        if ((!take_word(&tail,"were") && !take_word(&tail,"was")) || !english_removal_verb(&tail,true))
            return false;
    } else {
        if (!take(&c,DEFINITE)) (void)take(&c,ARTICLE);
        MdSurfaceSpan actor;
        if (!english_count_head(&c,&actor) && !take(&c,YOU)) return false;
        (void)take_word(&c,"then");
        if (!english_removal_verb(&c,false)) return false;
        (void)take_word(&c,"out");
        part = (QuantityGroup){0};
        if (!stated_english_count(&c,&part)) return false;
        tail = c;
    }
    if (!same_count_head(c.source,story->whole.head,part.head,false) ||
        !english_removal_tail(tail,story)) return false;
    story->kind = MD_SURFACE_QUANTITY_REMOVAL;
    story->part = part;
    return true;
}

static bool english_subset_reference(Cursor *c, MdSurfaceSpan head)
{
    if (!take_word(c,"of")) return false;
    if (take_word(c,"them")) return true;
    if (!take_word(c,"these") && !take_word(c,"those")) return false;
    MdSurfaceSpan stated;
    Cursor item = *c;
    if (token_is(&item,item.at,"are") || token_is(&item,item.at,"were") || peek(&item) == COMMA ||
        peek(&item) == NUMBER || peek(&item) == NUMBER_WORD) return true;
    if (!english_count_head(&item,&stated) || !same_count_head(c->source,stated,head,false)) return false;
    *c = item;
    return true;
}

static bool english_included_head(Cursor *c, QuantityRelation *story)
{
    MdSurfaceSpan first, head;
    if (token_is(c,c->at,"of")) return english_subset_reference(c,story->whole.head) && c->at == c->end;
    if (!english_count_head(c,&first)) return false;
    if (c->at == c->end) head = first;
    else {
        story->property = first;
        if (!english_count_head(c,&head) || c->at != c->end) return false;
    }
    return same_count_head(c->source,story->whole.head,head,false);
}

static bool english_subset(Cursor c, QuantityRelation *story)
{
    bool including = take_word(&c,"including");
    bool bound = story->time_open;
    if (!including && token_is(&c,c.at,"of")) {
        if (!english_subset_reference(&c,story->whole.head)) return false;
        (void)take(&c,COMMA);
        bound = true;
    }
    size_t count = c.at;
    if (!unsigned_group_amount(&c,&story->part.amount) || story->part.amount.unit.end) return false;
    size_t end = c.at;
    bool named_part = including && !token_is(&c,c.at,"of");
    if (including) {
        if (story->time_open || !english_included_head(&c,story)) return false;
        if (named_part) end = c.at;
    } else {
        if (!bound && !english_subset_reference(&c,story->whole.head)) return false;
        bool past = take_word(&c,"were") || take_word(&c,"was");
        if ((!past && !take_word(&c,"are") && !take_word(&c,"is")) ||
            (!story->time_open && past != story->past) ||
            !english_count_head(&c,&story->property) || c.at != c.end) return false;
        story->past = past;
    }
    story->part.amount.unit_id = "item";
    story->part.amount.quantity_span = (MdSurfaceSpan){c.tokens[count].extent.begin,c.tokens[end-1u].extent.end};
    story->kind = MD_SURFACE_QUANTITY_SUBSET;
    return true;
}

static bool english_total_marker(Cursor *q)
{
    if (take_word(q,"altogether")) return true;
    return take_word(q,"in") && (take_word(q,"total") || take_word(q,"all"));
}

static bool english_total_includes(Cursor *q, const QuantityRelation *story)
{
    if (!take_word(q,"including")) return true;
    if (take_word(q,"them")) return true;
    (void)take(q,DEFINITE);
    MdSurfaceSpan property, head;
    if (!english_count_head(q,&property) ||
        !same_quantity_scope(q->source,property,story->property,false)) return false;
    return take_word(q,"ones") || (english_count_head(q,&head) &&
                                    same_count_head(q->source,story->whole.head,head,false));
}

static bool english_count_question_predicate(const Cursor *q)
{
    return peek(q) == COPULA || peek(q) == NOT_COPULA || token_is(q,q->at,"remain") ||
           token_is(q,q->at,"remained") || token_is(q,q->at,"were") || token_is(q,q->at,"weren't");
}

static bool english_count_question_head(Cursor *q, MdSurfaceSpan *target)
{
    return take_word(q,"how") && take_word(q,"many") &&
           (english_count_question_predicate(q) || english_count_head(q,target));
}

static bool english_remainder_form(Cursor *q, bool copula)
{
    if (copula ? !take_word(q,"left") : (!take_word(q,"remain") && !take_word(q,"remained"))) return false;
    (void)take_word(q,"now");
    return true;
}

static bool english_quantity_question(Cursor q, QuantityRelation *story)
{
    MdSurfaceSpan target = {0};
    if (!english_count_question_head(&q,&target) ||
        (target.end && !same_count_head(q.source,target,story->whole.head,false))) return false;
    size_t start = q.at;
    bool copula = take_word(&q,"are") || take_word(&q,"were");
    if (story->kind == MD_SURFACE_QUANTITY_REMOVAL) {
        if (!english_remainder_form(&q,copula)) return false;
        if (take_word(&q,"there")) return story->scope.end && q.at == q.end;
    } else {
        bool contracted = !copula && (take_word(&q,"aren't") || take_word(&q,"weren't"));
        bool past = token_is(&q,start,"were") || token_is(&q,start,"weren't");
        if ((copula || contracted) && past != story->past) return false;
        if (contracted || (copula && take_word(&q,"not"))) {
            MdSurfaceSpan property;
            if (!english_count_head(&q,&property) ||
                !same_quantity_scope(q.source,property,story->property,false)) return false;
        } else {
            if (copula && !take_word(&q,"there")) return false;
            if (!english_total_marker(&q)) return false;
            (void)take(&q,COMMA);
            if (!english_total_includes(&q,story)) return false;
            story->total = true;
        }
    }
    if (q.at == q.end) return true;
    MdSurfaceSpan scope = {0};
    return story->scope.end && take_word(&q,"in") && english_scope(&q,&scope,false) && q.at == q.end &&
           same_quantity_scope(q.source,scope,story->scope,false);
}

static bool japanese_scope(Cursor *c, const char *particle, MdSurfaceSpan *scope)
{
    Cursor trial = *c;
    if (quantity_scope_name(&trial,scope) && take_word(&trial,particle)) {
        *c = trial;
        return true;
    }

    trial = *c;
    if (japanese_quantity_nominal(&trial,particle,scope) && quantity_noun(c->source,*scope,false)) {
        *c = trial;
        return true;
    }

    trial = *c;
    MdSurfaceSpan modifier, head;
    if (!japanese_quantity_nominal(&trial,"の",&modifier) || !quantity_noun(c->source,modifier,false) ||
        !japanese_quantity_nominal(&trial,particle,&head) || !quantity_noun(c->source,head,false))
        return false;
    *scope = (MdSurfaceSpan){modifier.begin,head.end};
    *c = trial;
    return true;
}

static bool japanese_inventory_predicate(Cursor *c, bool *past)
{
    static const char *const before[] = {"ありました","あった","いました","いた","入っていました","入っていた"};
    static const char *const now[] = {"あります","ある","います","いる","入っています","入っている"};
    *past = quantity_word_one_of(c,before,sizeof before/sizeof *before,true);
    return *past || quantity_word_one_of(c,now,sizeof now/sizeof *now,true);
}

static bool japanese_inventory(Cursor c, bool joined, QuantityRelation *story)
{
    Cursor trial = c;
    if (japanese_scope(&trial,"に",&story->scope)) {
        (void)take(&trial,TOPIC);
        (void)take(&trial,COMMA);
        if (japanese_quantity_group(&trial,&story->whole)) c = trial;
        else *story = (QuantityRelation){0};
    }
    if (!story->whole.head.end && !japanese_quantity_group(&c,&story->whole)) return false;
    if (story->whole.color || story->whole.additional ||
        !quantity_noun(c.source,story->whole.head,false)) return false;
    static const char *const connective[] = {"あり","おり","いて","入っていて"};
    if (japanese_inventory_predicate(&c,&story->past)) return c.at == c.end;
    story->time_open = joined && quantity_word_one_of(&c,connective,sizeof connective/sizeof *connective,true);
    return story->time_open && c.at == c.end;
}

static bool japanese_removal_offset(Cursor *c, MdSurfaceSpan scope)
{
    if (take_phrase(c,"そこから")) return true;
    MdSurfaceSpan named;
    return japanese_scope(c,"から",&named) && same_quantity_scope(c->source,scope,named,true);
}

static bool japanese_removal(Cursor c, QuantityRelation *story)
{
    if ((!story->past && !story->time_open) || !story->scope.end) return false;
    (void)take(&c,THEN);
    (void)take(&c,COMMA);
    Cursor tail = c;
    if (!japanese_removal_offset(&tail,story->scope)) {
        MdSurfaceSpan actor;
        tail = c;
        if (!japanese_quantity_nominal(&tail,"が",&actor)) {
            tail = c;
            if (!japanese_quantity_nominal(&tail,"は",&actor)) return false;
        }
        if (!japanese_removal_offset(&tail,story->scope)) return false;
    }
    (void)take(&tail,COMMA);
    if (peek(&tail) != NUMBER && peek(&tail) != NUMBER_WORD) {
        if (!japanese_quantity_nominal(&tail,"を",&story->part.head) ||
            !same_count_head(c.source,story->whole.head,story->part.head,true)) return false;
    }
    if (!japanese_count_amount(&tail,&story->part.amount)) return false;
    (void)take(&tail,OBJECT);
    static const char *const remove[] = {"取り出しました","取り出した","出しました","出した"};
    if (!quantity_word_one_of(&tail,remove,sizeof remove/sizeof *remove,true) || tail.at != tail.end) return false;
    story->past = true;
    story->kind = MD_SURFACE_QUANTITY_REMOVAL;
    return true;
}

static bool japanese_subset(Cursor c, QuantityRelation *story)
{
    if (!take_phrase(&c,"そのうち") && !take_phrase(&c,"その中の")) return false;
    (void)take(&c,COMMA);
    if (!japanese_count_amount(&c,&story->part.amount) || (!take(&c,TOPIC) && !take_word(&c,"が"))) return false;
    size_t start = c.at;
    while (c.at < c.end) {
        Cursor end = c;
        bool past = take_phrase(&end,"でした") || take_phrase(&end,"だった");
        if ((past || take_phrase(&end,"です") || take_phrase(&end,"だ")) && end.at == end.end) {
            if (c.at == start || (!story->time_open && story->past != past)) return false;
            story->property = (MdSurfaceSpan){c.tokens[start].extent.begin,c.tokens[c.at-1u].extent.end};
            Cursor property = c;
            property.at = start;
            property.end = c.at;
            if (!quantity_noun(c.source,story->property,false) &&
                (!quantity_color(&property,true) || property.at != property.end)) return false;
            story->past = past;
            story->kind = MD_SURFACE_QUANTITY_SUBSET;
            return true;
        }
        if (peek(&c) != NAME && peek(&c) != UNIT) return false;
        ++c.at;
    }
    return false;
}

static bool take_quantity_property(Cursor *c, MdSurfaceSpan property, const char *suffix)
{
    char phrase[128];
    size_t n = property.end-property.begin, extra = strlen(suffix);
    if (!n || n+extra >= sizeof phrase) return false;
    memcpy(phrase,c->source+property.begin,n);
    memcpy(phrase+n,suffix,extra+1u);
    return take_phrase(c,phrase);
}

static bool japanese_quantity_complement(Cursor *c, MdSurfaceSpan property)
{
    if (take_quantity_property(c,property,"以外の") || take_quantity_property(c,property,"ではない") ||
        take_quantity_property(c,property,"じゃない")) return true;

    static const char adjective[] = "い";
    size_t n = property.end-property.begin, ending = sizeof adjective-1u;
    if (n > ending && !memcmp(c->source+property.end-ending,adjective,ending)) property.end -= ending;
    else {
        bool color = false;
        for (size_t i = 0; i < sizeof count_colors/sizeof *count_colors; ++i)
            if (n == strlen(count_colors[i].ja) && !memcmp(c->source+property.begin,count_colors[i].ja,n))
                color = true;
        if (!color) return false;
    }
    return take_quantity_property(c,property,"くない");
}

static MdSurfaceQuantityGoal japanese_quantity_goal_prefix(Cursor *q)
{
    if (take_phrase(q,"残り") || take_phrase(q,"残った")) return MD_SURFACE_QUANTITY_GOAL_REMAINDER;
    if (take_phrase(q,"全部で") || take_phrase(q,"合計で") ||
        take_phrase(q,"全体") || take_phrase(q,"合計")) return MD_SURFACE_QUANTITY_GOAL_TOTAL;
    return MD_SURFACE_QUANTITY_GOAL_NONE;
}

static const char *japanese_count_question_unit(Cursor *q)
{
    const char *id = japanese_counter_question(q);
    if (!id) return NULL;
    if (take_word(q,"です")) (void)take_word(q,"か");
    return id;
}

static bool japanese_quantity_question(Cursor q, QuantityRelation *story)
{
    bool has_property = false;
    MdSurfaceQuantityGoal goal = japanese_quantity_goal_prefix(&q);
    if (goal != MD_SURFACE_QUANTITY_GOAL_REMAINDER) {
        if (story->kind != MD_SURFACE_QUANTITY_SUBSET) return false;
        if (goal == MD_SURFACE_QUANTITY_GOAL_TOTAL) story->total = true;
        else if (japanese_quantity_complement(&q,story->property)) has_property = true;
        else return false;
    }
    (void)take(&q,COMMA);
    if (has_property || take_phrase(&q,"の") || (peek(&q) != TOPIC && peek(&q) != WHAT)) {
        MdSurfaceSpan name;
        if (!japanese_quantity_nominal(&q,"は",&name) ||
            !same_count_head(q.source,story->whole.head,name,true)) return false;
    } else (void)take(&q,TOPIC);
    const char *id = japanese_count_question_unit(&q);
    return id && !strcmp(id,story->whole.amount.unit_id) && q.at == q.end;
}

static bool japanese_included_head(Cursor noun, MdSurfaceSpan head, MdSurfaceSpan *property)
{
    for (size_t i = noun.at; i < noun.end; ++i) {
        MdSurfaceSpan stated = {noun.tokens[i].extent.begin,noun.tokens[noun.end-1u].extent.end};
        if (!same_count_head(noun.source,stated,head,true)) continue;
        if (i == noun.at) return true;
        Cursor modifier = noun;
        modifier.end = i;
        if (quantity_color(&modifier,true) && modifier.at == i) {
            *property = (MdSurfaceSpan){noun.tokens[noun.at].extent.begin,noun.tokens[i-1u].extent.end};
            return true;
        }
        modifier = noun;
        modifier.end = i;
        MdSurfaceSpan relative;
        if (japanese_quantity_nominal(&modifier,"の",&relative) && modifier.at == i &&
            quantity_noun(noun.source,relative,false)) {
            *property = relative;
            return true;
        }
    }
    return false;
}

static bool japanese_inclusion(Cursor facts, QuantityRelation *story, MdSurfaceSpan *relation)
{
    for (size_t at = facts.at+1u; at < facts.end; ++at) {
        Cursor main = facts;
        main.at = at;
        if (!take_phrase(&main,"を含めて")) continue;
        size_t link_end = main.at;
        (void)take(&main,COMMA);
        QuantityRelation candidate = {0};
        if (!japanese_inventory(main,false,&candidate)) continue;
        Cursor count = facts;
        count.end = at;
        while (count.at < count.end && peek(&count) != NUMBER && peek(&count) != NUMBER_WORD) ++count.at;
        if (count.at == facts.at || count.at == count.end) continue;
        Cursor noun = facts;
        noun.end = count.at;
        if (!japanese_included_head(noun,candidate.whole.head,&candidate.property) ||
            !japanese_count_amount(&count,&candidate.part.amount) || count.at != count.end ||
            strcmp(candidate.whole.amount.unit_id,candidate.part.amount.unit_id)) continue;
        candidate.part.amount.quantity_span.begin = facts.tokens[facts.at].extent.begin;
        candidate.kind = MD_SURFACE_QUANTITY_SUBSET;
        *story = candidate;
        *relation = (MdSurfaceSpan){facts.tokens[facts.at].extent.begin,facts.tokens[link_end-1u].extent.end};
        return true;
    }
    return false;
}

static bool quantity_relation_facts(Cursor whole, Cursor part, bool en, bool joined, QuantityRelation *story)
{
    if (en) {
        if (!english_inventory(whole,story)) {
            *story = (QuantityRelation){0};
            return joined && english_subset_anchor(whole,story) && english_subset(part,story);
        }
    } else if (!japanese_inventory(whole,joined,story)) return false;
    QuantityRelation removal = *story;
    if (en ? english_removal(part,&removal) : japanese_removal(part,&removal)) {
        *story = removal;
        return true;
    }
    return en ? english_subset(part,story) : japanese_subset(part,story);
}

static bool quantity_relation_story(Cursor c, MdSurface *out)
{
    while (c.at < c.end && (c.tokens[c.end-1u].kind == QUERY || c.tokens[c.end-1u].kind == STOP)) --c.end;
    Cursor whole = c, part = c, question = c;
    size_t divide = c.end;
    while (divide > c.at && c.tokens[divide-1u].kind != STOP) --divide;
    if (divide <= c.at+1u || divide >= c.end) return false;
    part.end = divide-1u;
    question.at = divide;
    const bool en = (unsigned char)c.source[c.tokens[c.at].extent.begin] < 0x80u;
    QuantityRelation story = {0};
    MdSurfaceSpan relation_span = {0};
    Cursor facts = c;
    facts.end = part.end;
    if (!en && japanese_inclusion(facts,&story,&relation_span) &&
        !japanese_quantity_question(question,&story)) relation_span = (MdSurfaceSpan){0};
    for (size_t at = c.at+1u; at < part.end; ++at) {
        TokenKind marker = c.tokens[at].kind;
        bool boundary = marker == STOP || marker == COMMA;
        if (!boundary && (!en || !token_is(&c,at,"including"))) continue;
        if (boundary && at+1u == part.end) continue;
        whole.end = at;
        part.at = boundary ? at+1u : at;
        QuantityRelation candidate = {0};
        if (!quantity_relation_facts(whole,part,en,marker != STOP,&candidate) ||
            strcmp(candidate.whole.amount.unit_id,candidate.part.amount.unit_id) ||
            !(en ? english_quantity_question(question,&candidate) : japanese_quantity_question(question,&candidate)))
            continue;
        if (relation_span.end) return false;
        story = candidate;
        /* An English partitive has its link at the head of the whole phrase.
           A following clause supplies the link in the other constructions. */
        size_t relation_begin = en && candidate.time_open ? whole.at : part.at;
        relation_span = (MdSurfaceSpan){c.tokens[relation_begin].extent.begin,c.tokens[part.end-1u].extent.end};
    }
    if (!relation_span.end) return false;

    out->kind = MD_SURFACE_ARITHMETIC;
    out->operation = story.total ? "全体量" : "減算";
    out->left = story.whole.amount;
    out->right = story.part.amount;
    out->quantity_story = true;
    out->counted_target = story.whole.head;
    out->quantity_relation = story.kind;
    out->quantity_relation_span = relation_span;
    out->quantity_scope = story.scope;
    return true;
}

static void correction_target(Cursor *c, MdSurface *out)
{
    Cursor named = *c;
    MdSurfaceSpan span = {0};
    if (take_word(&named,"in") && take_numbered_id(&named,"judgment-",true,&span)) {
        (void)take(&named,COMMA);
        *c = named;
        out->correction_judgment = span;
    } else if (c->at+1 < c->end && token_is(c,c->at+1,"の") &&
               take_numbered_id(c,"judgment-",true,&span)) {
        ++c->at;
        out->correction_judgment = span;
    }
}

static bool english_prior_amount(Cursor *c, MdSurface *out)
{
    if (c->at == c->end) return true;
    (void)take(c,COMMA);
    if (!take(c,NOT)) return false;
    size_t start = c->at;
    if (!unsigned_group_amount(c,&out->right) || c->at != c->end) return false;
    if (!out->right.unit_id) out->right.unit_id = out->left.unit_id;
    out->right.quantity_span = (MdSurfaceSpan){c->tokens[start].extent.begin,c->tokens[c->at-1].extent.end};
    return true;
}

static bool english_quantity_correction(Cursor c, MdSurface *out)
{
    if (take_word(&c,"actually")) {
        (void)take(&c,COMMA);
        bool negative = false;
        if (take_word(&c,"there")) {
            negative = take(&c,NOT_COPULA);
            if (!negative && !take(&c,COPULA)) return false;
        }
        if (take(&c,NOT) || negative) {
            out->negative_request = true;
            out->negative_relation = dialogue_since(&c,31u);
        }
        QuantityGroup group = {0};
        if (!english_quantity_group(&c,&group) || !group.selector.end || group.additional) return false;
        out->quantity_selector = group.selector;
        out->left = group.amount;
        return english_prior_amount(&c,out);
    }
    if (take(&c,DO)) {
        if (!take(&c,NOT)) return false;
        out->negative_request = true;
    } else if (take(&c,NOWANT)) out->negative_request = true;
    if (!take(&c,REPLACE)) return false;
    (void)take(&c,DEFINITE);
    size_t first = c.at;
    (void)quantity_color(&c,false);
    MdSurfaceSpan noun;
    if (!english_count_head(&c,&noun) || (!take(&c,TO) && !take(&c,MOD_WITH))) return false;
    size_t amount = c.at;
    if (!unsigned_group_amount(&c,&out->left)) return false;
    if (!out->left.unit_id) out->left.unit_id = "item";
    out->left.quantity_span = (MdSurfaceSpan){c.tokens[amount].extent.begin,c.tokens[c.at-1].extent.end};
    out->quantity_selector = (MdSurfaceSpan){c.tokens[first].extent.begin,noun.end};
    return english_prior_amount(&c,out);
}

static bool japanese_quantity_correction(Cursor c, MdSurface *out)
{
    bool explicit_revision = take(&c,REPLACE) || take_phrase(&c,"正しくは");
    if (explicit_revision) (void)take(&c,COMMA);
    size_t first = c.at;
    (void)quantity_color(&c,true);
    MdSurfaceSpan noun;
    Cursor subject = c;
    if (!japanese_quantity_nominal(&c,"は",&noun)) {
        c = subject;
        if (!japanese_quantity_nominal(&c,"が",&noun)) return false;
    }
    if (!japanese_count_amount(&c,&out->left)) return false;
    if (take_phrase(&c,"ではなく") || take_phrase(&c,"でなく")) {
        explicit_revision = true;
        out->right = out->left;
        out->left = (MdSurfaceOperand){0};
        if (!japanese_count_amount(&c,&out->left)) return false;
    }
    if (take(&c,TO)) {
        if (!take(&c,REPLACE)) return false;
        explicit_revision = true;
    } else if (take(&c,NOT_COPULA)) {
        explicit_revision = true;
        out->negative_request = true;
        out->negative_relation = dialogue_since(&c,31u);
    } else if (explicit_revision && c.at < c.end &&
               !take_phrase(&c,"でした") && !take_word(&c,"です")) return false;
    if (!explicit_revision || c.at != c.end) return false;
    out->quantity_selector = (MdSurfaceSpan){c.tokens[first].extent.begin,noun.end};
    return true;
}

static bool quantity_correction(Cursor c, MdSurface *out)
{
    if (trim_request_suffix(&c,NULL)) return false;
    MdSurface base = *out;
    correction_target(&c,&base);
    MdSurface trial = base;
    if (!english_quantity_correction(c,&trial)) {
        trial = base;
        if (!japanese_quantity_correction(c,&trial)) return false;
    }
    trial.kind = MD_SURFACE_DIALOGUE;
    trial.operation = "訂正";
    *out = trial;
    return true;
}

static bool quantity_total_followup(Cursor c, MdSurface *out)
{
    if (!take_what_is(&c,c.profile.c70_revision>=117u)) {
        if (!take_phrase(&c,"合計") && !take_phrase(&c,"全部で")) return false;
        (void)take(&c,TOPIC);
        if (take(&c,WHAT)) (void)take(&c,COPULA);
    } else {
        (void)take(&c,DEFINITE);
        if (!take_word(&c,"new")) (void)take_word(&c,"current");
        if (!take_word(&c,"total")) return false;
        (void)take_word(&c,"now");
    }
    if (!take(&c,QUERY) || c.at != c.end) return false;
    out->kind = MD_SURFACE_CHAT;
    out->operation = "再表示";
    out->object_kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
    out->referenced_operation = "数量合計";
    return true;
}

static bool numeric_amount(Cursor *c, MdSurfaceSpan *amount, bool fraction)
{
    size_t begin = c->at;
    if ((c->profile.c50_revision >= 52u || c->profile.c70_revision >= 150u) &&
        peek(c) == NUMBER_WORD) {
        char integer[22];
        if (!english_integer(c,false,true,integer)) return false;
        *amount = (MdSurfaceSpan){c->tokens[begin].extent.begin,
                                  c->tokens[c->at-1u].extent.end};
        return true;
    }
    if (peek(c) == PLUS || peek(c) == MINUS || peek(c) == SIGN_PLUS || peek(c) == SIGN_MINUS) ++c->at;
    if (!take(c,NUMBER)) return false;
    if (c->at+1u < c->end && c->tokens[c->at-1u].extent.end == c->tokens[c->at].extent.begin &&
        c->tokens[c->at].extent.end == c->tokens[c->at+1u].extent.begin &&
        (token_is(c,c->at,".") || token_is(c,c->at,"．") ||
         (fraction && (token_is(c,c->at,"/") || token_is(c,c->at,"／")))) &&
        c->tokens[c->at+1u].kind == NUMBER) c->at += 2u;
    *amount = (MdSurfaceSpan){c->tokens[begin].extent.begin,c->tokens[c->at-1u].extent.end};
    return true;
}

static bool unit_span(Cursor c, MdSurfaceSpan *unit)
{
    if (c.at == c.end || c.end-c.at > 12u) return false;
    for (size_t i = c.at; i < c.end; ++i) {
        TokenKind token = c.tokens[i].kind;
        if (token == NUMBER || token == NUMBER_WORD || token == STOP || token == QUERY ||
            token == COMMA || token == AND || token == THEN || token == ALSO || token == SEPARATOR)
            return false;
        MdSurfaceSpan span = c.tokens[i].extent;
        for (size_t at = span.begin; at < span.end;) {
            uint32_t cp = rune(c.source,&at);
            if (cp < 0x80u ? (!letter(cp) && !digit(cp) && cp != '-') :
                             (!name_character(cp) && cp != U'²' && cp != U'³')) return false;
        }
    }
    *unit = (MdSurfaceSpan){c.tokens[c.at].extent.begin,c.tokens[c.end-1u].extent.end};
    return unit->end-unit->begin <= 64u;
}

static bool document_operand(MdSurfaceTargetKind kind)
{
    return kind == MD_SURFACE_TARGET_DOCUMENT_ID || kind == MD_SURFACE_TARGET_LATEST_DOCUMENT ||
           kind == MD_SURFACE_TARGET_TEXT;
}

static bool conversion_document(Cursor c, MdSurface *out)
{
    return chat_target(c,&out->object,&out->object_kind,false) && document_operand(out->object_kind);
}

static bool english_source_quantity_conversion(Cursor c,MdSurface *out)
{
    for (size_t source_at=c.at+1u;source_at<c.end;++source_at) {
        if (!token_is(&c,source_at,"in") && !token_is(&c,source_at,"from")) continue;
        Cursor selector=c;
        selector.end=source_at;
        (void)take(&selector,ARTICLE);
        (void)take(&selector,DEFINITE);
        if (selector.at==selector.end) continue;
        MdSurfaceSpan selected={selector.tokens[selector.at].extent.begin,
                                selector.tokens[selector.end-1u].extent.end};
        for (size_t target_at=source_at+1u;target_at<c.end;++target_at) {
            if (!token_is(&c,target_at,"to")) continue;
            Cursor document=c;
            document.at=source_at+1u;
            document.end=target_at;
            MdSurface candidate=*out;
            if (!conversion_document(document,&candidate)) continue;
            Cursor target=c;
            target.at=target_at+1u;
            if (!unit_span(target,&candidate.conversion_to)) continue;
            candidate.conversion_selector=selected;
            candidate.conversion_source_quantity=true;
            *out=candidate;
            return true;
        }
    }
    return false;
}

static bool judgment_quantity_conversion(Cursor c,bool japanese_mode,MdSurface *out)
{
    for (size_t at=c.at+1u;at<c.end;++at) {
        Cursor source=c,destination=c;
        if (japanese_mode) {
            if (c.tokens[at].kind!=OBJECT) continue;
            source.end=at;
            destination.at=at+1u;
            while (destination.end>destination.at &&
                   destination.tokens[destination.end-1u].kind==TO) --destination.end;
        } else {
            if (c.tokens[at].kind!=TO && c.tokens[at].kind!=MOD_IN) continue;
            source.end=at;
            destination.at=at+1u;
        }
        MdSurface candidate=*out;
        if (!chat_target(source,&candidate.object,&candidate.object_kind,false) ||
            candidate.object_kind!=MD_SURFACE_TARGET_LATEST_JUDGMENT) continue;
        if (!unit_span(destination,&candidate.conversion_to)) continue;
        candidate.conversion_source_judgment=true;
        *out=candidate;
        return true;
    }
    return false;
}

static bool japanese_source_quantity_conversion(Cursor c,MdSurface *out)
{
    for (size_t source_at=c.at+1u;source_at<c.end;++source_at) {
        if (!token_is(&c,source_at,"の")) continue;
        size_t object_at=source_at+1u;
        while (object_at<c.end && c.tokens[object_at].kind!=OBJECT) ++object_at;
        if (object_at==c.end || object_at==source_at+1u) continue;
        Cursor document=c;
        document.end=source_at;
        MdSurface candidate=*out;
        if (!conversion_document(document,&candidate)) continue;
        Cursor target=c;
        target.at=object_at+1u;
        while (target.end>target.at && target.tokens[target.end-1u].kind==TO) --target.end;
        if (!unit_span(target,&candidate.conversion_to)) continue;
        candidate.conversion_selector=(MdSurfaceSpan){c.tokens[source_at+1u].extent.begin,
                                                       c.tokens[object_at-1u].extent.end};
        candidate.conversion_source_quantity=true;
        *out=candidate;
        return true;
    }
    return false;
}

static bool conversion_action(const Cursor *c,size_t at)
{
    if (at>=c->end) return false;
    const Token *token=&c->tokens[at];
    return token->kind==SWITCH ||
           (token->kind==CHAT_ACTION && token->value && !strcmp(token->value,"形式変換"));
}

static bool english_conversion(Cursor c, MdSurface *out)
{
    bool imperative = take_word(&c,"convert");
    if (!imperative && (c.profile.c50_revision >= 67u || c.profile.c70_revision >= 81u)) {
        if (conversion_action(&c,c.at)) {
            ++c.at;
            imperative = true;
        }
    }
    if (!imperative) {
        Cursor question = c;
        if (take_what_is(&question,c.profile.c70_revision>=117u)) {
            c = question;
        } else {
            Cursor count = c;
            if (take_word(&count,"how") && take_word(&count,"many")) {
                size_t copula = count.at;
                while (copula < count.end && count.tokens[copula].kind != COPULA) ++copula;
                if (copula == count.end) return false;
                Cursor target = count;
                target.end = copula;
                Cursor quantity = count;
                quantity.at = copula + 1u;
                if (take_word(&quantity,"there")) {
                    if (!take_word(&quantity,"in")) return false;
                } else {
                    (void)take_word(&quantity,"in");
                }
                return unit_span(target,&out->conversion_to) &&
                       numeric_amount(&quantity,&out->conversion_amount,true) &&
                       unit_span(quantity,&out->conversion_from);
            }
            Cursor quantity = c;
            if (!numeric_amount(&quantity,&out->conversion_amount,true)) return false;
            size_t marker = quantity.at;
            while (marker < quantity.end && !token_is(&quantity,marker,"to") &&
                   !token_is(&quantity,marker,"in")) ++marker;
            if (marker == quantity.end) return false;
            Cursor from = quantity, to = quantity;
            from.end = marker;
            to.at = marker + 1u;
            return unit_span(from,&out->conversion_from) &&
                   unit_span(to,&out->conversion_to);
        }
    }
    if (!numeric_amount(&c,&out->conversion_amount,true))
        return imperative && (english_source_quantity_conversion(c,out) ||
                              judgment_quantity_conversion(c,false,out));
    for (size_t i = c.at+1u; i+1u < c.end; ++i) {
        bool destination = c.tokens[i].kind==TO ||
                           ((c.profile.c50_revision >= 73u || c.profile.c70_revision >= 81u) &&
                            c.tokens[i].kind == MOD_IN);
        if (!destination && (imperative || !token_is(&c,i,"in"))) continue;
        Cursor from = c, to = c;
        from.end = i;
        to.at = i+1u;
        size_t marker = c.at;
        while (marker < i && !token_is(&c,marker,"from")) ++marker;
        if (marker < i) {
            Cursor source = from;
            source.at = marker+1u;
            MdSurface document_source = *out;
            if (c.profile.c70_revision < 141u) {
                if (!conversion_document(source,out)) return false;
                from.end = marker;
            } else if (conversion_document(source,&document_source)) {
                *out = document_source;
                from.end = marker;
            } else {
                from.at = marker+1u;
            }
        }
        return unit_span(from,&out->conversion_from) && unit_span(to,&out->conversion_to);
    }
    return false;
}

static bool japanese_conversion(Cursor c, MdSurface *out)
{
    if (c.profile.c50_revision>=85u || c.profile.c70_revision>=82u) {
        Cursor action=c;
        while (action.end>action.at &&
               (action.tokens[action.end-1u].kind==STOP || action.tokens[action.end-1u].kind==QUERY ||
                action.tokens[action.end-1u].kind==PLEASE)) --action.end;
        if (action.end>action.at && conversion_action(&action,action.end-1u)) {
            --action.end;
            Cursor quantity=action;
            if (!numeric_amount(&quantity,&out->conversion_amount,true)) {
                if (japanese_source_quantity_conversion(action,out)) {
                    out->kind=MD_SURFACE_CONVERSION;
                    return true;
                }
                if (judgment_quantity_conversion(action,true,out)) {
                    out->kind=MD_SURFACE_CONVERSION;
                    return true;
                }
                size_t source=action.at;
                while (source<action.end && !token_is(&action,source,"から") &&
                       !token_is(&action,source,"の")) ++source;
                if (source==action.end) return false;
                Cursor document=action;
                document.end=source;
                quantity=action;
                quantity.at=source+1u;
                if (!conversion_document(document,out) ||
                    !numeric_amount(&quantity,&out->conversion_amount,true)) return false;
            }
            size_t boundary=quantity.at;
            while (boundary<action.end && action.tokens[boundary].kind!=OBJECT &&
                   !token_is(&action,boundary,"から")) ++boundary;
            if (boundary==action.end) return false;
            Cursor from=quantity,to=action;
            from.end=boundary;
            to.at=boundary+1u;
            while (to.end>to.at && to.tokens[to.end-1u].kind==TO) --to.end;
            if (!unit_span(from,&out->conversion_from) || !unit_span(to,&out->conversion_to))
                return false;
            out->kind=MD_SURFACE_CONVERSION;
            return true;
        }
    }
    size_t finish = c.end;
    for (size_t i = c.at+1u; i < c.end; ++i) {
        Cursor suffix = c;
        suffix.at = i;
        if ((take_phrase(&suffix,"換算してください") || take_phrase(&suffix,"換算して") ||
             take_phrase(&suffix,"換算する") || take_phrase(&suffix,"変換してください") ||
             take_phrase(&suffix,"変換して")) && suffix.at == suffix.end) {
            finish = i;
            break;
        }
    }
    if (finish == c.end) {
        Cursor quantity = c;
        if (!numeric_amount(&quantity,&out->conversion_amount,true)) return false;
        size_t topic = quantity.at;
        while (topic < c.end && !token_is(&c,topic,"は")) ++topic;
        if (topic == c.end) return false;
        Cursor from = quantity;
        from.end = topic;
        size_t interrogative = topic + 1u;
        while (interrogative < c.end && c.tokens[interrogative].kind != WHAT)
            ++interrogative;
        if (interrogative == c.end) return false;
        Cursor to = c;
        to.at = interrogative + 1u;
        while (to.end > to.at && to.tokens[to.end-1u].kind == COPULA) --to.end;
        return unit_span(from,&out->conversion_from) &&
               unit_span(to,&out->conversion_to);
    }
    if (finish == c.end || !token_is(&c,finish-1u,"に")) return false;
    c.end = finish-1u;
    Cursor number = c;
    if (!numeric_amount(&number,&out->conversion_amount,true)) {
        size_t i = c.at;
        while (i < c.end && !token_is(&c,i,"から") && !token_is(&c,i,"の")) ++i;
        if (i == c.end) return false;
        Cursor document = c;
        document.end = i;
        number.at = i+1u;
        if (!conversion_document(document,out) || !numeric_amount(&number,&out->conversion_amount,true)) return false;
    }
    for (size_t i = number.at+1u; i+1u < c.end; ++i) {
        if (!token_is(&c,i,"を")) continue;
        Cursor from = number, to = c;
        from.end = i;
        to.at = i+1u;
        return unit_span(from,&out->conversion_from) && unit_span(to,&out->conversion_to);
    }
    return false;
}

static bool conversion_request(Cursor c, MdSurface *out)
{
    (void)trim_request_suffix(&c,NULL);
    (void)take(&c,PLEASE);
    if (c.at == c.end) return false;
    MdSurface candidate = *out;
    if (!english_conversion(c,&candidate)) {
        candidate = *out;
        if (!japanese_conversion(c,&candidate)) return false;
    }
    candidate.kind = MD_SURFACE_CONVERSION;
    *out = candidate;
    return true;
}

static bool english_integer_text(const char *raw,size_t length,char out[22])
{
    Token tokens[TOKEN_LIMIT];
    size_t count=tokenize(raw,length,tokens,true,false,false,false,false,false);
    Cursor c={.source=raw,.tokens=tokens,.end=count};
    return count && english_integer(&c,false,true,out) && c.at==c.end;
}

bool md_surface_number_text(const char *raw, size_t length, char out[192])
{
    size_t at = 0, used = 0;
    if (!raw || !length || length >= 192u) return false;
    uint32_t first = rune(raw,&at);
    if (letter(first)) return english_integer_text(raw,length,out);
    bool negative = first == '-' || first == U'－' || first == U'−';
    bool sign = negative || first == '+' || first == U'＋';
    size_t digits = sign ? at : 0;
    if (digits == length) return false;
    if (negative) out[used++] = '-';
    for (at = digits; at < length;) {
        uint32_t cp = rune(raw,&at);
        bool kanji;
        int digit_value = surface_quantity_digit(cp,&kanji);
        if (digit_value >= 0 && !kanji) out[used++] = (char)('0'+digit_value);
        else if (cp == '.' || cp == U'．') out[used++] = '.';
        else if (cp == '/' || cp == U'／') out[used++] = '/';
        else return surface_integer(raw+digits,length-digits,negative,out);
    }
    out[used] = '\0';
    return used != 0u;
}

bool md_surface_number_prefix(const char *raw,size_t length,size_t *prefix_bytes,char out[192])
{
    if (!raw || !length || !prefix_bytes || !out) return false;
    size_t at=0;
    uint32_t first=rune(raw,&at);
    bool signed_number=first=='-' || first=='+' || first==U'－' || first==U'−' || first==U'＋';
    if (signed_number) {
        size_t next=at;
        if (next>=length || !surface_quantity_rune(rune(raw,&next))) return false;
    } else if (!surface_quantity_rune(first)) return false;
    while (at<length) {
        size_t next=at;
        if (!surface_quantity_rune(rune(raw,&next))) break;
        at=next;
    }
    if (at<length) {
        size_t connector=at;
        uint32_t cp=rune(raw,&connector);
        if (cp=='.' || cp==U'．' || cp=='/' || cp==U'／') {
            size_t digits=connector;
            if (digits<length && surface_quantity_rune(rune(raw,&digits))) {
                at=digits;
                while (at<length) {
                    size_t next=at;
                    if (!surface_quantity_rune(rune(raw,&next))) break;
                    at=next;
                }
            }
        }
    }
    if (!md_surface_number_text(raw,at,out)) return false;
    *prefix_bytes=at;
    return true;
}

static bool exact_calculation_tail(Cursor c)
{
    if (c.at == c.end) return true;
    (void)take_word(&c,"は");
    if (!take_phrase(&c,"を計算して") && !take_phrase(&c,"を計算する"))
        (void)take_phrase(&c,"を求めて");
    return c.at == c.end;
}

static bool span_char(const Cursor *c, MdSurfaceSpan span, const char *symbol)
{
    size_t n = strlen(symbol);
    for (size_t i = span.begin; i+n <= span.end; ++i)
        if (!memcmp(c->source+i,symbol,n)) return true;
    return false;
}

static bool exact_fractional(const Cursor *c, MdSurfaceSpan span)
{
    return span_char(c,span,".") || span_char(c,span,"．") ||
           span_char(c,span,"/") || span_char(c,span,"／");
}

static const char *exact_operator(Cursor *c)
{
    const char *op = NULL;
    switch (peek(c)) {
    case PLUS: case SIGN_PLUS: case ADD: op = "加算"; break;
    case MINUS: case SIGN_MINUS: case SUBTRACT: op = "減算"; break;
    case STAR: case MULTIPLY: op = "乗算"; break;
    default: break;
    }
    if (op) {
        ++c->at;
        return op;
    }
    if (take_word(c,"/") || take_word(c,"／") || take_word(c,"÷") ||
        take_phrase(c,"割る")) return "除算";
    if (take_word(c,"divided") && take_word(c,"by")) return "除算";
    return NULL;
}

static bool exact_binary(Cursor c, bool fraction, MdSurface *out)
{
    MdSurfaceSpan left, right;
    if (!numeric_amount(&c,&left,fraction)) return false;
    const char *op = exact_operator(&c);
    if (!op || !numeric_amount(&c,&right,fraction) || !exact_calculation_tail(c)) return false;
    if (strcmp(op,"除算") && !exact_fractional(&c,left) && !exact_fractional(&c,right)) return false;
    out->operation = op;
    out->exact_count = 2u;
    out->exact_operands[0] = left;
    out->exact_operands[1] = right;
    return true;
}

static bool japanese_exact_division(Cursor c, MdSurface *out)
{
    MdSurfaceSpan left, right;
    if (!numeric_amount(&c,&left,true) || !take_word(&c,"を") ||
        !numeric_amount(&c,&right,true) || !take_word(&c,"で") ||
        (!take_phrase(&c,"割って") && !take_phrase(&c,"割る")) || c.at != c.end) return false;
    out->operation = "除算";
    out->exact_count = 2u;
    out->exact_operands[0] = left;
    out->exact_operands[1] = right;
    return true;
}

static bool exact_average(Cursor c, MdSurface *out)
{
    bool leading = take_word(&c,"average") || take_word(&c,"mean");
    if (leading) (void)take_word(&c,"of");
    size_t count = 0;
    do {
        if (count >= MD_SURFACE_QUANTITY_LIMIT ||
            !numeric_amount(&c,&out->exact_operands[count],true)) return false;
        ++count;
        if (take(&c,COMMA)) {
            (void)take(&c,AND);
            continue;
        }
        if (take(&c,AND)) continue;
        break;
    } while (true);
    if (!leading && (!take_phrase(&c,"の平均") || !exact_calculation_tail(c))) return false;
    if (c.at != c.end && (leading || !exact_calculation_tail(c))) return false;
    out->operation = "平均";
    out->exact_count = count;
    return true;
}

static bool part_reference(Cursor *c, size_t *ordinal, MdSurfaceSpan *span)
{
    if (c->profile.c70_revision < 49 || c->at == c->end) return false;
    Cursor named = *c;
    size_t begin = named.tokens[named.at].extent.begin;
    if (!take_phrase(&named,"依頼") && !take_word(&named,"request")) return false;
    if (peek(&named) != NUMBER) return false;
    MdSurfaceSpan number = named.tokens[named.at++].extent;
    const char *digits = named.source+number.begin;
    size_t count = number.end-number.begin, value = 0;
    if (!count || digits[0] == '0') return false;
    for (size_t i=0; i<count; ++i) {
        unsigned char digit = (unsigned char)digits[i];
        if (digit < '0' || digit > '9') return false;
        if (value <= MD_SURFACE_CLAUSES) value=value*10u+(size_t)(digit-'0');
    }
    *ordinal = value;
    *span = (MdSurfaceSpan){begin,number.end};
    *c = named;
    return true;
}

/* A quoted JSON pointer qualifies the result immediately before it. */
static bool split_result_pointer(Cursor *selection,bool english_input,MdSurfaceSpan *pointer)
{
    if (selection->end-selection->at<3u) return false;
    size_t quote=selection->end-1u;
    if (selection->tokens[quote].kind!=QUOTE) return false;
    for (size_t i=selection->at+1u;i<quote;++i) {
        Cursor marker=*selection;
        marker.at=i;
        marker.end=quote;
        bool matched=english_input ? take_word(&marker,"at") : take_phrase(&marker,"のJSONポインター");
        if (!matched || marker.at!=quote) continue;
        *pointer=selection->tokens[quote].span;
        selection->end=i;
        return true;
    }
    return false;
}

static bool bounded_result_pointer(MdSurfaceSpan pointer)
{
    return pointer.begin<pointer.end && pointer.end-pointer.begin<=256u;
}

static bool exact_reference(Cursor c, MdSurface *out)
{
    (void)trim_request_suffix(&c,NULL);
    (void)take(&c,PLEASE);
    static const struct { const char *verb, *link, *operation; } forms[] = {
        {"add","to","加算"}, {"subtract","from","減算"},
        {"multiply","by","乗算"}, {"divide","by","除算"}
    };
    Cursor args = c;
    size_t form = 0;
    while (form < sizeof forms/sizeof *forms && !take_word(&args,forms[form].verb)) ++form;
    MdSurfaceSpan target = {0}, value = {0}, pointer = {0};
    MdSurfaceTargetKind type = MD_SURFACE_TARGET_NONE;
    const char *operation = NULL;
    size_t ordinal = 0;
    if (form < sizeof forms/sizeof *forms) {
        bool number_first = form < 2u;
        Cursor left = args;
        while (args.at < args.end && !take_word(&args,forms[form].link)) ++args.at;
        if (args.at == args.end) return false;
        left.end = args.at-1u;
        Cursor selection = number_first ? args : left;
        Cursor operand = number_first ? left : args;
        if (split_result_pointer(&selection,true,&pointer) && !bounded_result_pointer(pointer)) return false;
        (void)take(&selection,DEFINITE);
        Cursor part = selection;
        if (take(&part,RESULT) && !take_word(&part,"of")) part = selection;
        if (part_reference(&part,&ordinal,&target) && part.at == part.end) {
            type = MD_SURFACE_TARGET_JUDGMENT_ID;
        } else if (selection.end-selection.at == 1u && take(&selection,RESULT)) {
            type = MD_SURFACE_TARGET_LATEST_JUDGMENT;
            target = selection.tokens[selection.at-1u].span;
        } else if (!chat_target(selection,&target,&type,false)) return false;
        if (!numeric_amount(&operand,&value,true) || operand.at != operand.end) return false;
        operation = forms[form].operation;
    } else if (part_reference(&c,&ordinal,&target)) {
        if (!take_phrase(&c,"の結果") || (!take_word(&c,"に") && !take_word(&c,"から") &&
            !take_word(&c,"を")) || !numeric_amount(&c,&value,true)) return false;
        static const struct { const char *verb, *operation; } forms_ja[] = {
            {"を足して","加算"}, {"を引いて","減算"},
            {"を掛けて","乗算"}, {"で割って","除算"}
        };
        for (size_t i=0; i<sizeof forms_ja/sizeof *forms_ja; ++i)
            if (take_phrase(&c,forms_ja[i].verb)) {
                operation = forms_ja[i].operation;
                break;
            }
        if (!operation || c.at != c.end) return false;
        type = MD_SURFACE_TARGET_JUDGMENT_ID;
    } else {
        Cursor selection = c;
        while (c.at < c.end && !take_word(&c,"を")) ++c.at;
        if (c.at == c.end) return false;
        selection.end = c.at-1u;
        if (!chat_target(selection,&target,&type,false) || !numeric_amount(&c,&value,true)) return false;
        if (take_word(&c,"倍")) operation = "乗算";
        else if (take_word(&c,"で") && (take_phrase(&c,"割って") || take_phrase(&c,"割る")))
            operation = "除算";
        if (!operation) return false;
        (void)take_phrase(&c,"にして");
        (void)take_phrase(&c,"して");
        if (c.at != c.end) return false;
    }
    if (type != MD_SURFACE_TARGET_JUDGMENT_ID && type != MD_SURFACE_TARGET_LATEST_JUDGMENT)
        return false;
    out->kind = MD_SURFACE_EXACT_CALCULATION;
    out->operation = operation;
    out->object_kind = type;
    out->object = target;
    out->part_reference = ordinal;
    out->exact_count = 1;
    out->exact_operands[0] = value;
    out->fields[0] = pointer;
    return true;
}

static bool exact_calculation(Cursor c, MdSurface *out)
{
    (void)trim_request_suffix(&c,NULL);
    (void)take(&c,PLEASE);
    if (take_word(&c,"what") && !take_word(&c,"is")) return false;
    (void)take_word(&c,"calculate");
    (void)take(&c,DEFINITE);
    MdSurface candidate = *out;
    if (!exact_binary(c,true,&candidate) && !exact_binary(c,false,&candidate) &&
        !japanese_exact_division(c,&candidate) && !exact_average(c,&candidate)) return false;
    candidate.kind = MD_SURFACE_EXACT_CALCULATION;
    *out = candidate;
    return true;
}

static bool explicit_web_source(Cursor c, MdSurface *out)
{
    (void)trim_request_suffix(&c,NULL);
    (void)take(&c,PLEASE);
    bool direct_source=c.profile.c50_revision>=65u || c.profile.c70_revision>=49u;
    bool leading_verb = take_word(&c,"fetch") || take_word(&c,"retrieve") ||
                        (direct_source && take_phrase(&c,"取得"));
    MdSurfaceSpan span;
    if (peek(&c) == QUOTE) span = c.tokens[c.at++].span;
    else {
        if (!direct_source || !leading_verb || c.at == c.end) return false;
        span = (MdSurfaceSpan){c.tokens[c.at].extent.begin,c.tokens[c.end-1u].extent.end};
        c.at = c.end;
    }
    if (span.end-span.begin <= 8u || span.end-span.begin > MD_DOCUMENT_SOURCE_LIMIT ||
        memcmp(c.source+span.begin,"https://",8u)) return false;
    for (size_t i = span.begin; i < span.end; ++i) {
        unsigned char ch = (unsigned char)c.source[i];
        if (ch <= 0x20u || ch >= 0x7fu) return false;
    }
    if (!leading_verb && (!take_word(&c,"を") ||
        (!take_phrase(&c,"取得して") && !take_phrase(&c,"取得する")))) return false;
    if (c.at != c.end) return false;
    out->kind = MD_SURFACE_WEB_SOURCE;
    out->object = span;
    return true;
}

static bool save_result_request(Cursor c, MdSurface *out)
{
    (void)trim_request_suffix(&c,NULL);
    (void)take(&c,PLEASE);
    if (!take_word(&c,"save")) {
        size_t finish = c.end;
        for (size_t i = c.at+1u; i < c.end; ++i) {
            Cursor suffix = c;
            suffix.at = i;
            if ((take_phrase(&suffix,"保存してください") || take_phrase(&suffix,"保存して")) &&
                suffix.at == suffix.end) {
                finish = i;
                break;
            }
        }
        if (finish == c.end || !token_is(&c,finish-1u,"を")) return false;
        c.end = finish-1u;
    }
    MdSurfaceSpan reference;
    MdSurfaceTargetKind kind;
    if (c.end-c.at == 2u && token_is(&c,c.at,"the") && token_is(&c,c.at+1u,"result")) {
        reference = (MdSurfaceSpan){c.tokens[c.at].extent.begin,c.tokens[c.at+1u].extent.end};
        kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
    } else if (!chat_target(c,&reference,&kind,false) ||
        (kind != MD_SURFACE_TARGET_JUDGMENT_ID && kind != MD_SURFACE_TARGET_LATEST_JUDGMENT)) return false;
    out->kind = MD_SURFACE_SAVE_RESULT;
    out->object_kind = kind;
    out->object = reference;
    return true;
}

static const char *csv_presentation(Cursor c, bool en)
{
    if (!en) {
        if (take_word(&c,"json")) {
            if (!take_phrase(&c,"に変換して") && !take_phrase(&c,"にして")) return NULL;
            return c.at == c.end ? "JSON" : NULL;
        }
        return take_phrase(&c,"表にして") && c.at == c.end ? "表" : NULL;
    }
    (void)take(&c,ARTICLE);
    if (take_word(&c,"json")) return c.at == c.end ? "JSON" : NULL;
    return take_word(&c,"table") && c.at == c.end ? "表" : NULL;
}

static bool csv_request(Cursor c, MdSurface *out)
{
    (void)trim_request_suffix(&c,NULL);
    (void)take(&c,PLEASE);
    bool en = take_word(&c,"convert") || take_word(&c,"show");
    Cursor source = c;
    const char *format = NULL;
    if (en) {
        (void)take(&c,DEFINITE);
        if (!take_word(&c,"csv") || (!take_word(&c,"in") && !take_word(&c,"from"))) return false;
        source = c;
        for (size_t i = c.at+1u; i+1u < c.end; ++i) {
            if (!token_is(&c,i,"to") && !token_is(&c,i,"as")) continue;
            Cursor target = c;
            target.at = i+1u;
            format = csv_presentation(target,true);
            if (format) {
                source.end = i;
                break;
            }
        }
    } else {
        for (size_t i = c.at+1u; i+3u < c.end; ++i) {
            if (!token_is(&c,i,"の") || !token_is(&c,i+1u,"csv") || !token_is(&c,i+2u,"を")) continue;
            Cursor target = c;
            target.at = i+3u;
            format = csv_presentation(target,false);
            if (format) {
                source.end = i;
                break;
            }
        }
    }
    if (!format || !chat_target(source,&out->object,&out->object_kind,false)) return false;
    if (!document_operand(out->object_kind) &&
        !(c.profile.c70_revision >= 4 && (out->object_kind == MD_SURFACE_TARGET_JUDGMENT_ID ||
                         out->object_kind == MD_SURFACE_TARGET_LATEST_JUDGMENT))) return false;
    out->kind = MD_SURFACE_CSV;
    out->output_format = format;
    return true;
}

static bool specialized_quote(Cursor *c, MdSurfaceSpan *span)
{
    if (c->at == c->end || c->tokens[c->at].kind != QUOTE) return false;
    *span = c->tokens[c->at++].span;
    return true;
}

static bool take_specialized_phrase(Cursor *c, const char *phrase)
{
    if (!letter((unsigned char)phrase[0])) return take_phrase(c,phrase);
    Cursor rest = *c;
    const char *part = phrase;
    while (*part) {
        char word[32];
        size_t bytes = strcspn(part," ");
        if (bytes >= sizeof word) return false;
        memcpy(word,part,bytes);
        word[bytes] = '\0';
        if (!take_word(&rest,word)) return false;
        part += bytes;
        if (*part) ++part;
    }
    *c = rest;
    return true;
}

static bool web_query_span(Cursor c, MdSurfaceSpan *out)
{
    if (c.at == c.end) return false;
    if (c.end-c.at == 1u && c.tokens[c.at].kind == QUOTE) {
        *out = c.tokens[c.at].span;
        return out->end > out->begin;
    }
    *out = (MdSurfaceSpan){c.tokens[c.at].extent.begin,c.tokens[c.end-1u].extent.end};
    return true;
}

static bool web_catalog_request(Cursor c, MdSurface *out)
{
    static const struct { const char *en, *ja; MdWebCatalog catalog; } names[] = {
        {"wikipedia","ウィキペディア",MD_CATALOG_WIKIPEDIA_EN},
        {"crossref","Crossref",MD_CATALOG_CROSSREF},
        {"europe pmc","Europe PMC",MD_CATALOG_EUROPE_PMC}
    };
    Cursor start = c;
    bool use_english = take_word(&start,"search");
    for (size_t i = 0; i < sizeof names/sizeof *names; ++i) {
        MdWebCatalog catalog = names[i].catalog;
        MdSurfaceSpan span = {0};
        if (use_english) {
            Cursor query = start;
            bool use_japanese_wiki = i == 0 && take_word(&query,"japanese");
            if (!take_specialized_phrase(&query,names[i].en) ||
                !take_word(&query,"for") || !web_query_span(query,&span)) continue;
            if (use_japanese_wiki) catalog = MD_CATALOG_WIKIPEDIA_JA;
        } else {
            bool matched = false;
            for (size_t j = c.at+1u; j < c.end; ++j) {
                Cursor verb = c, query = c;
                verb.at = j;
                if (!take_phrase(&verb,"を")) continue;
                if (!(take_specialized_phrase(&verb,names[i].ja) ||
                      take_specialized_phrase(&verb,names[i].en)) ||
                    !take_phrase(&verb,"で") ||
                    !(take_phrase(&verb,"検索してください") || take_phrase(&verb,"検索して")) ||
                    verb.at != verb.end) continue;
                query.end = j;
                if (!web_query_span(query,&span)) return false;
                matched = true;
                break;
            }
            if (!matched) continue;
            if (i == 0) catalog = MD_CATALOG_WIKIPEDIA_JA;
        }
        char url[MD_WEB_URL_LIMIT+1];
        if (!md_web_catalog_request(catalog,c.source+span.begin,span.end-span.begin,url))
            return false;
        out->kind = MD_SURFACE_WEB_CATALOG;
        out->object = span;
        out->selection = (size_t)catalog;
        return true;
    }
    return false;
}

static bool web_candidate_request(Cursor c, MdSurface *out)
{
    bool use_english = take_word(&c,"open") || take_word(&c,"fetch");
    MdSurfaceSpan listing={0};
    if (use_english) (void)take(&c,DEFINITE);
    if (use_english) {
        if (!(take_word(&c,"candidate") || take_specialized_phrase(&c,"search result"))) return false;
    } else {
        Cursor referenced=c;
        if (take_numbered_id(&referenced,"web-receipt-",false,&listing) &&
            take(&referenced,TERM_OF) && take_phrase(&referenced,"候補")) c=referenced;
        else if (!take_phrase(&c,"候補")) return false;
    }
    MdSurfaceSpan span;
    char value[192];
    if (!numeric_amount(&c,&span,false) ||
        !md_surface_number_text(c.source+span.begin,span.end-span.begin,value) ||
        value[0] < '1' || value[0] > '8' || value[1]) return false;
    if (use_english) {
        if (take(&c,FROM) && !take_numbered_id(&c,"web-receipt-",false,&listing)) return false;
    } else if (!(take_phrase(&c,"を開いて") || take_phrase(&c,"を取得して"))) return false;
    if (c.at != c.end) return false;
    out->kind = MD_SURFACE_WEB_CANDIDATE;
    out->object = listing;
    out->selection = (size_t)(value[0]-'0');
    return true;
}

static bool take_news_period(Cursor *c, const char **period)
{
    Cursor rest=*c;
    if (take_specialized_phrase(&rest,"today's") || take_word(&rest,"today") ||
        take_word(&rest,"now")) {
        (void)take_phrase(&rest,"'s");
        (void)take_phrase(&rest,"の");
        *c=rest;
        *period="当日";
        return true;
    }
    rest=*c;
    if (take_specialized_phrase(&rest,"yesterday's") || take_word(&rest,"yesterday")) {
        (void)take_phrase(&rest,"'s");
        (void)take_phrase(&rest,"の");
        *c=rest;
        *period="前日";
        return true;
    }
    rest=*c;
    if (take_word(&rest,"latest") || take_word(&rest,"newest") || take_word(&rest,"current")) {
        (void)take_phrase(&rest,"の");
        *c=rest;
        *period="当日";
        return true;
    }
    rest=*c;
    if (take_phrase(&rest,"今日") || take_phrase(&rest,"今")) {
        (void)take_phrase(&rest,"の");
        *c=rest;
        *period="当日";
        return true;
    }
    rest=*c;
    if (take_phrase(&rest,"昨日")) {
        (void)take_phrase(&rest,"の");
        *c=rest;
        *period="前日";
        return true;
    }
    rest=*c;
    if (take_phrase(&rest,"最新")) {
        (void)take_phrase(&rest,"の");
        *c=rest;
        *period="当日";
        return true;
    }
    return false;
}

static bool take_news_date(Cursor *c, MdSurfaceSpan *date)
{
    if (c->at==c->end) return false;
    size_t begin=c->tokens[c->at].extent.begin, end=begin+10u, split=c->at;
    while (split<c->end && c->tokens[split].extent.end<end) ++split;
    if (split==c->end || c->tokens[split].extent.end!=end) return false;
    char value[11];
    memcpy(value,c->source+begin,10u);
    value[10]='\0';
    int64_t day;
    if (!md_web_japan_day(value,&day)) return false;
    *date=(MdSurfaceSpan){begin,end};
    c->at=split+1u;
    return true;
}

static bool take_news_topic(Cursor *c)
{
    (void)take_word(c,"the");
    return take_word(c,"news") || take_word(c,"headlines") ||
           take_phrase(c,"ニュース") || take_phrase(c,"見出し");
}

static bool take_news_request_tail(Cursor *c, bool *requested)
{
    (void)take_phrase(c,"について");
    (void)(take_phrase(c,"は") || take_phrase(c,"を"));
    if (take_phrase(c,"何が") || take_phrase(c,"何") || take_phrase(c,"なに") ||
        take_phrase(c,"どう")) {
        *requested=true;
        (void)take_phrase(c,"あった");
        (void)take_phrase(c,"です");
        (void)take_phrase(c,"でした");
        (void)take_phrase(c,"か");
    }
    if (take_phrase(c,"教えてください") || take_phrase(c,"教えて") ||
        take_phrase(c,"見せてください") || take_phrase(c,"見せて") ||
        take_phrase(c,"聞かせてください") || take_phrase(c,"聞かせて"))
        *requested=true;
    if (take_word(c,"please")) *requested=true;
    return c->at==c->end;
}

static bool composed_saved_news_request(Cursor c, MdSurface *out)
{
    bool polite=false;
    bool question=trim_request_suffix(&c,&polite);
    bool requested=polite, explicit_period=false, explicit_date=false;
    if (take(&c,PLEASE)) requested=true;
    if (take_word(&c,"show")) { (void)take_word(&c,"me"); requested=true; }
    else if (take_specialized_phrase(&c,"tell me")) {
        (void)take_word(&c,"about");
        requested=true;
    } else if (take_specialized_phrase(&c,"what is") || take_specialized_phrase(&c,"what are") ||
               take_phrase(&c,"what's")) requested=true;

    const char *period=NULL;
    MdSurfaceSpan date={0};
    if (take_news_date(&c,&date)) {
        explicit_date=true;
        explicit_period=true;
        (void)take_phrase(&c,"の");
    } else {
        Cursor prefixed=c;
        bool article=take_word(&prefixed,"the");
        if (take_news_period(&prefixed,&period)) {
            c=prefixed;
            explicit_period=true;
        } else if (take_news_period(&c,&period)) explicit_period=true;
        else if (article) c=prefixed;
    }
    if (!take_news_topic(&c)) return false;
    if (!explicit_period && take_news_period(&c,&period)) explicit_period=true;
    if (!take_news_request_tail(&c,&requested)) return false;
    if (!question && !requested && !explicit_period && !explicit_date) return false;
    out->kind=MD_SURFACE_SAVED_NEWS;
    out->operation=period ? period : explicit_date ? NULL : "当日";
    if (explicit_date) out->object=date;
    return true;
}

static bool saved_news_request(Cursor c, MdSurface *out)
{
    if (c.profile.c70_revision>=75u && composed_saved_news_request(c,out)) return true;
    static const struct { const char *en, *ja, *mode; } periods[] = {
        {"today's news","今日のニュース","当日"},
        {"yesterday's news","昨日のニュース","前日"}
    };
    (void)trim_request_suffix(&c,NULL);
    (void)take(&c,PLEASE);
    (void)(take_word(&c,"show") || take_specialized_phrase(&c,"what is") ||
           take_specialized_phrase(&c,"what are"));
    for (size_t i = 0; i < sizeof periods/sizeof *periods; ++i) {
        Cursor rest = c;
        if (!(take_specialized_phrase(&rest,periods[i].en) || take_phrase(&rest,periods[i].ja)))
            continue;
        (void)take_phrase(&rest,"は");
        (void)take_phrase(&rest,"を教えて");
        if (rest.at != rest.end) continue;
        out->kind = MD_SURFACE_SAVED_NEWS;
        out->operation = periods[i].mode;
        return true;
    }
    if (c.at == c.end) return false;
    size_t end = c.tokens[c.at].extent.begin+10u, split = c.at;
    while (split < c.end && c.tokens[split].extent.end < end) ++split;
    if (split == c.end || c.tokens[split].extent.end != end) return false;
    char date[11];
    size_t begin = c.tokens[c.at].extent.begin;
    memcpy(date,c.source+begin,10u);
    date[10] = '\0';
    int64_t day;
    if (!md_web_japan_day(date,&day)) return false;
    c.at = split+1u;
    if (!take_phrase(&c,"のニュース")) return false;
    (void)take_phrase(&c,"は");
    (void)take_phrase(&c,"を教えて");
    if (c.at != c.end) return false;
    out->kind = MD_SURFACE_SAVED_NEWS;
    out->object = (MdSurfaceSpan){begin,end};
    return true;
}

static bool article_followup_request(Cursor c, MdSurface *out)
{
    (void)trim_request_suffix(&c,NULL);
    (void)take(&c,PLEASE);
    bool use_english = take_word(&c,"select") || take_word(&c,"show");
    (void)(use_english && take(&c,DEFINITE));
    if (use_english ? !take_word(&c,"article") : !take_phrase(&c,"記事")) return false;
    MdSurfaceSpan span;
    char rank[192];
    size_t ordinal = 0;
    if (numeric_amount(&c,&span,false)) {
        if (!md_surface_number_text(c.source+span.begin,span.end-span.begin,rank) ||
            rank[0] < '1' || rank[0] > '8' || rank[1]) return false;
        ordinal = (size_t)(rank[0]-'0');
    }
    if (!use_english && !(take_phrase(&c,"を詳しく教えて") || take_phrase(&c,"を選んで") ||
                         take_phrase(&c,"を取り出して"))) return false;
    if (c.at != c.end) return false;
    out->kind = MD_SURFACE_NEWS_ARTICLE;
    out->selection = ordinal;
    return true;
}

static bool web_dialogue_request(Cursor c, MdSurface *out)
{
    (void)trim_request_suffix(&c,NULL);
    (void)take(&c,PLEASE);
    return web_catalog_request(c,out) || web_candidate_request(c,out);
}

static bool specialized_target(Cursor c, MdSurface *out)
{
    if (part_reference(&c,&out->part_reference,&out->object) && c.at == c.end) {
        out->object_kind = MD_SURFACE_TARGET_JUDGMENT_ID;
        return true;
    }
    out->part_reference = 0;
    return chat_target(c,&out->object,&out->object_kind,false);
}

static bool take_attachment_reference(Cursor *c,bool tables,bool require_relation,const char **kind);

static bool attached_collection(Cursor c,bool tables,MdSurface *out)
{
    if (c.profile.c70_revision < 9) return false;
    (void)take(&c,DEFINITE);
    (void)take_word(&c,"all");
    bool selected=take_attachment_reference(&c,tables,false,NULL);
    if (!selected || c.at != c.end) return false;
    out->object_kind=MD_SURFACE_TARGET_LATEST_DOCUMENT;
    out->referenced_operation="添付集合";
    return true;
}

static bool table_judgment(MdSurfaceTargetKind target)
{
    return target==MD_SURFACE_TARGET_JUDGMENT_ID || target==MD_SURFACE_TARGET_LATEST_JUDGMENT;
}

static bool exact_table_target(Cursor c,MdSurface *target,bool result_refs)
{
    Cursor named=c;
    if ((take_word(&named,"document") || take_phrase(&named,"資料")) &&
        specialized_quote(&named,&target->object) && named.at==named.end &&
        target->object.begin<target->object.end) {
        target->object_kind=MD_SURFACE_TARGET_TEXT;
        return true;
    }
    return specialized_target(c,target) &&
           (target->object_kind==MD_SURFACE_TARGET_DOCUMENT_ID ||
            (result_refs && table_judgment(target->object_kind)));
}

static bool take_folded_phrase(Cursor *c,const char *phrase);

static bool explicit_prior_result(Cursor text)
{
    Cursor reference=text;
    MdSurfaceSpan named;
    if (!result_reference(&reference,&named) || reference.at!=reference.end) return false;
    for (size_t i=text.at;i<text.end;++i)
        if (text.tokens[i].kind==RESULT) return true;
    return false;
}

static bool specialized_result_target(Cursor source,MdSurface *out,bool english_input,bool whole_result)
{
    MdSurfaceSpan pointer={0};
    bool selected=split_result_pointer(&source,english_input,&pointer);
    if (!selected && !whole_result) return false;
    MdSurface target={0};
    if (!specialized_target(source,&target) || !table_judgment(target.object_kind)) return false;
    if (!selected) {
        if (target.part_reference || (target.object_kind==MD_SURFACE_TARGET_LATEST_JUDGMENT &&
                                      !explicit_prior_result(source))) return false;
        pointer=(MdSurfaceSpan){target.object.end,target.object.end};
    }
    if (pointer.end-pointer.begin>256u ||
        (pointer.begin<pointer.end && source.source[pointer.begin]!='/')) return false;
    out->object_kind=target.object_kind;
    out->object=target.object;
    out->part_reference=target.part_reference;
    out->result_pointer=pointer;
    return true;
}

typedef enum {
    SOURCE_REFERENCE, TABLE_DOCUMENT, TABLE_RESULT, ANALYSIS_REFERENCE, JSON_SELECTION_REFERENCE
} TableReference;

static bool document_before(Cursor *c,const char *marker,MdSurface *out,bool comparison,TableReference mode)
{
    bool exact=mode==TABLE_DOCUMENT || mode==TABLE_RESULT;
    bool english_input=letter((unsigned char)marker[0]);
    Cursor matched={0};
    MdSurface target={0};
    for (size_t i = c->at+1u; i < c->end; ++i) {
        Cursor tail = *c;
        tail.at = i;
        if (!(exact ? take_folded_phrase(&tail,marker) : take_specialized_phrase(&tail,marker))) continue;
        Cursor source = *c;
        source.end = i;
        MdSurface pending={0};
        bool result=mode==ANALYSIS_REFERENCE && c->profile.c70_revision>=119u;
        bool selection=mode==JSON_SELECTION_REFERENCE;
        bool found=((result || selection) && specialized_result_target(source,&pending,english_input,selection)) ||
                   (exact ? exact_table_target(source,&pending,mode==TABLE_RESULT) : specialized_target(source,&pending));
        if (!found || (matched.at && !pending.result_pointer.end)) continue;
        matched=tail;
        target=pending;
        /* A Japanese JSON selection may follow an explicitly qualified result. */
        if (!selection || english_input || !target.result_pointer.end) break;
    }
    if (!matched.at) return false;
    if (comparison) {
        out->comparison=target.object;
        out->comparison_kind=target.object_kind;
    } else {
        out->object=target.object;
        out->object_kind=target.object_kind;
        out->part_reference=target.part_reference;
        out->result_pointer=target.result_pointer;
    }
    *c=matched;
    return true;
}

static bool specialized_document_before(Cursor *c,const char *marker,MdSurface *out,bool comparison)
{
    return document_before(c,marker,out,comparison,SOURCE_REFERENCE);
}

static bool json_pointer_request(Cursor c, MdSurface *out)
{
    bool use_english = take_specialized_phrase(&c,"read json pointer") ||
                       take_specialized_phrase(&c,"select json pointer");
    bool adopted_result=c.profile.c70_revision>=123u;
    TableReference reference=adopted_result ? JSON_SELECTION_REFERENCE : SOURCE_REFERENCE;
    if (!use_english && !document_before(&c,"のJSONポインター",out,false,reference) &&
        (c.profile.c70_revision < 49 || !document_before(&c,"のJSON",out,false,reference))) return false;
    if (!specialized_quote(&c,&out->fields[0])) return false;
    out->amount = 1;
    if (use_english) {
        if (!take_word(&c,"from") && !take_word(&c,"in")) return false;
        if (!document_before(&c,"and",out,false,reference)) {
            if (!(adopted_result && specialized_result_target(c,out,true,true)) &&
                !(c.profile.c70_revision >= 49 && specialized_target(c,out) && out->part_reference) &&
                !conversion_document(c,out)) return false;
            c.at = c.end;
        }
    } else {
        if (c.profile.c70_revision >= 49 && (take_phrase(&c,"の数値を取り出して") ||
                            take_phrase(&c,"の数値を読み取って"))) out->numeric_selection = true;
        else if (!take_phrase(&c,"を読んで") && !take_phrase(&c,"を取得して") &&
                 !take_phrase(&c,"を読み")) return false;
        if (c.at < c.end && c.tokens[c.at].kind == COMMA) ++c.at;
    }
    if (c.at < c.end) {
        if (use_english) {
            static const struct { const char *verb, *mode; bool applies_to; } verbs[] = {
                {"add","加算",false}, {"subtract","減算",false},
                {"multiply","乗算",true}, {"divide","除算",true}
            };
            for (size_t i = 0; i < sizeof verbs/sizeof *verbs; ++i) {
                if (!take_word(&c,verbs[i].verb)) continue;
                if (verbs[i].applies_to) {
                    (void)take_word(&c,"it");
                    if (!take_word(&c,"by")) return false;
                }
                out->referenced_operation = verbs[i].mode;
                break;
            }
        }
        if (!numeric_amount(&c,&out->fields[1],true)) return false;
        if (!use_english) {
            static const struct { const char *verb, *mode; } verbs[] = {
                {"を足して","加算"}, {"を引いて","減算"}, {"を掛けて","乗算"},
                {"で割って","除算"}, {"倍して","乗算"}
            };
            for (size_t i = 0; i < sizeof verbs/sizeof *verbs; ++i)
                if (take_phrase(&c,verbs[i].verb)) {
                    out->referenced_operation = verbs[i].mode;
                    break;
                }
        }
        if (!out->referenced_operation) return false;
        out->amount = 2;
    }
    out->operation = "JSON値選択";
    return c.at == c.end;
}

static bool japanese_filtered_sum_tail(Cursor *c,MdSurfaceSpan *amount)
{
    if (!(take_phrase(c,"絞り") || take_phrase(c,"絞って"))) return false;
    (void)take(c,COMMA);
    return specialized_quote(c,amount) &&
           (take_phrase(c,"を合計してください") || take_phrase(c,"を合計して")) && c->at==c->end;
}

static bool filtered_table_sum_request(Cursor c,MdSurface *out)
{
    if (c.profile.c70_revision < 9) return false;
    if (take_word(&c,"sum")) {
        if (!specialized_quote(&c,&out->fields[1]) || !take_word(&c,"for") ||
            !specialized_quote(&c,&out->comparison) || !take_word(&c,"in") ||
            !specialized_quote(&c,&out->fields[0]) || !take_word(&c,"across") ||
            !attached_collection(c,true,out)) return false;
    } else {
        Cursor source=c;
        if (take_attachment_reference(&source,true,false,NULL) && take_phrase(&source,"の")) {
            c=source;
            if (!specialized_quote(&c,&out->fields[0]) || !take_phrase(&c,"を") ||
                !specialized_quote(&c,&out->comparison) || !take_phrase(&c,"で")) return false;
        } else {
            if (!specialized_quote(&c,&out->comparison) || !take_phrase(&c,"で") ||
                !take_attachment_reference(&c,true,false,NULL) || !take_phrase(&c,"の") ||
                !specialized_quote(&c,&out->fields[0]) || !take_phrase(&c,"を")) return false;
        }
        if (!japanese_filtered_sum_tail(&c,&out->fields[1])) return false;
        out->object_kind=MD_SURFACE_TARGET_LATEST_DOCUMENT;
        out->referenced_operation="添付集合";
    }
    out->operation="CSV集計";
    out->comparison_kind=MD_SURFACE_TARGET_TEXT;
    out->amount=2u;
    return true;
}

static const char *document_sum_medium(Cursor *c,bool in_english)
{
    Cursor attached=*c;
    const char *kind=NULL;
    if (in_english) {
        if (!take_attachment_reference(&attached,true,false,&kind)) return NULL;
    } else if (!take_phrase(&attached,"で") ||
               !take_attachment_reference(&attached,true,false,&kind) || !take_phrase(&attached,"の")) return NULL;
    *c=attached;
    return kind;
}

static bool document_table_sum_request(Cursor c,MdSurface *out)
{
    (void)trim_request_suffix(&c,NULL);
    (void)take(&c,PLEASE);
    if (take_word(&c,"sum")) {
        if (!specialized_quote(&c,&out->fields[1]) || !take_word(&c,"across")) return false;
        out->document_media=document_sum_medium(&c,true);
        if (!out->document_media || !take_word(&c,"where") ||
            !specialized_quote(&c,&out->fields[0]) || !take_word(&c,"equals") ||
            !take_word(&c,"field") || !specialized_quote(&c,&out->fields[2]) ||
            !take_word(&c,"in") || !take_attachment_reference(&c,false,false,NULL) || c.at!=c.end) return false;
    } else {
        if (!take_attachment_reference(&c,false,false,NULL) || !take_phrase(&c,"の") ||
            !specialized_quote(&c,&out->fields[2])) return false;
        out->document_media=document_sum_medium(&c,false);
        if (!out->document_media || !specialized_quote(&c,&out->fields[0]) ||
            !take_phrase(&c,"を") || !japanese_filtered_sum_tail(&c,&out->fields[1])) return false;
    }
    for (size_t i=0;i<3u;++i)
        if (out->fields[i].begin>=out->fields[i].end) return false;
    out->kind=MD_SURFACE_SPECIALIZED;
    out->object_kind=MD_SURFACE_TARGET_LATEST_DOCUMENT;
    out->referenced_operation="添付集合";
    out->operation="CSV集計";
    out->amount=3u;
    return true;
}

static bool csv_extended_request(Cursor c, MdSurface *out)
{
    bool group = take_word(&c,"group"), use_english = group || take_word(&c,"join");
    if (use_english) {
        (void)take(&c,DEFINITE);
        if (!take_word(&c,"csv") || !take_word(&c,"in")) return false;
        bool collection=false;
        if (group && c.profile.c70_revision >= 9) {
            size_t split=c.at;
            while (split<c.end && !token_is(&c,split,"by")) ++split;
            Cursor prefix=c;
            prefix.end=split;
            collection=split<c.end && attached_collection(prefix,true,out);
            if (collection) c.at=split+1u;
        }
        if (!collection && !specialized_document_before(&c,group ? "by" : "with",out,false)) return false;
        if (!group && !specialized_document_before(&c,"on",out,true)) return false;
    } else if (c.profile.c70_revision >= 9) {
        Cursor attached=c;
        if (take_attachment_reference(&attached,true,false,NULL) && take_phrase(&attached,"を")) {
            c=attached;
            out->object_kind=MD_SURFACE_TARGET_LATEST_DOCUMENT;
            out->referenced_operation="添付集合";
            group=true;
        } else {
            if (!specialized_document_before(&c,"のCSVを",out,false)) return false;
            group = c.at < c.end && c.tokens[c.at].kind == QUOTE;
            if (!group && !specialized_document_before(&c,"と",out,true)) return false;
        }
    } else {
        if (!specialized_document_before(&c,"のCSVを",out,false)) return false;
        group = c.at < c.end && c.tokens[c.at].kind == QUOTE;
        if (!group && !specialized_document_before(&c,"と",out,true)) return false;
    }
    if (!specialized_quote(&c,&out->fields[0])) return false;
    if (group) {
        if (use_english) {
            if (!take_specialized_phrase(&c,"and summarize")) return false;
        } else {
            if (!take_phrase(&c,"でまとめ")) return false;
            if (c.at < c.end && c.tokens[c.at].kind == COMMA) ++c.at;
        }
        if (!specialized_quote(&c,&out->fields[1])) return false;
    } else if (use_english && take_word(&c,"and")) {
        if (!specialized_quote(&c,&out->fields[1])) return false;
        out->amount = 2;
    }
    if (!use_english && !(group ? take_phrase(&c,"を集計して") :
                             take_phrase(&c,"で結合して"))) return false;
    out->operation = group ? "CSV集計" : "CSV内部結合";
    if (out->amount == 0) out->amount = group ? 2u : 1u;
    return c.at == c.end;
}

static bool document_search_request(Cursor c, MdSurface *out)
{
    bool use_english = take_word(&c,"find") || take_specialized_phrase(&c,"search for");
    if (use_english) {
        if (!specialized_quote(&c,&out->fields[0]) ||
            !take_word(&c,"in") || (!conversion_document(c,out) && !attached_collection(c,false,out))) return false;
    } else {
        Cursor left=c;
        if (c.profile.c70_revision >= 9 && take_attachment_reference(&left,false,true,NULL)) {
            out->object_kind=MD_SURFACE_TARGET_LATEST_DOCUMENT;
            out->referenced_operation="添付集合";
            c=left;
        } else if (!specialized_document_before(&c,"から",out,false)) return false;
        if (!specialized_quote(&c,&out->fields[0]) ||
            !(take_phrase(&c,"を探してください") || take_phrase(&c,"を探して") ||
              (c.profile.c70_revision >= 9 && (take_phrase(&c,"が書かれた箇所を探してください") ||
                              take_phrase(&c,"が書かれた箇所を探して")))) ||
            c.at != c.end) return false;
    }
    if (out->fields[0].begin == out->fields[0].end) return false;
    out->operation = "資料内検索";
    out->amount = 1u;
    return true;
}

static bool document_line_search_request(Cursor c,MdSurface *out)
{
    (void)trim_request_suffix(&c,NULL);
    (void)take(&c,PLEASE);
    if (take_word(&c,"find") || take_specialized_phrase(&c,"search for")) {
        if (!take_specialized_phrase(&c,"lines containing") ||
            !specialized_quote(&c,&out->fields[0]) || !take_word(&c,"in") ||
            (!attached_collection(c,false,out) && !conversion_document(c,out))) return false;
    } else {
        bool source=false;
        if (c.profile.c70_revision>=9u) source=take_attachment_reference(&c,false,true,NULL);
        else {
            const char *const sources[]={"添付資料から","添付文書から","添付した資料から","添付した文書から"};
            for (size_t i=0;i<sizeof sources/sizeof *sources && !source;++i) source=take_phrase(&c,sources[i]);
        }
        if (!source ||
            !specialized_quote(&c,&out->fields[0]) ||
            !(take_phrase(&c,"を含む行を検索してください") || take_phrase(&c,"を含む行を検索して") ||
              take_phrase(&c,"を含む行を探してください") || take_phrase(&c,"を含む行を探して")) ||
            c.at!=c.end) return false;
        out->object_kind=MD_SURFACE_TARGET_LATEST_DOCUMENT;
        out->referenced_operation="添付集合";
    }
    if (out->fields[0].begin>=out->fields[0].end) return false;
    out->kind=MD_SURFACE_SPECIALIZED;
    out->operation="資料内検索";
    out->amount=1u;
    return true;
}

static bool specialized_analysis_request(Cursor c, MdSurface *out)
{
    static const struct { const char *en, *ja, *operation; unsigned revision; } modes[] = {
        {"calculate statistics from","の統計を計算して","記述統計",2},
        {"calculate a finite distribution from","の有限分布を計算して","有限分布",2},
        {"solve the linear system in","の連立一次方程式を解いて","連立一次方程式",2},
        {"classify the complex matrix in","の複素行列を判定して","複素行列判定",3},
        {"check density similarity in","の密度行列の変換保存を検証して","密度行列の変換保存",3},
        {"calculate the quantum expectation from","の量子期待値を計算して","量子期待値",3},
        {"calculate the projection probability from","の量子射影確率を計算して","量子射影確率",3},
        {"calculate the spectral probability from","の固有空間確率を計算して","固有空間確率",3},
        {"apply the scientific model in","の科学モデルを計算して","科学モデル計算",3},
        {"solve the scientific choices in","の科学選択肢を判定して","科学選択判定",9}
    };
    for (size_t i = 0; i < sizeof modes/sizeof *modes; ++i) {
        if (c.profile.c70_revision < modes[i].revision) continue;
        bool calculation=strcmp(modes[i].operation,"科学選択判定")!=0;
        Cursor rest = c;
        if (take_specialized_phrase(&rest,modes[i].en) &&
            ((calculation && c.profile.c70_revision>=119u && specialized_result_target(rest,out,true,false)) ||
             conversion_document(rest,out))) {
            out->operation = modes[i].operation;
            return true;
        }
        rest = c;
        TableReference reference=calculation ? ANALYSIS_REFERENCE : SOURCE_REFERENCE;
        if (document_before(&rest,modes[i].ja,out,false,reference) && rest.at == rest.end) {
            out->operation = modes[i].operation;
            return true;
        }
    }
    return false;
}

static bool function_expression_request(Cursor c, MdSurface *out)
{
    MdSurfaceSpan expression = {0}, signature = {0};
    Cursor head = c;
    bool use_english = take_word(&head,"create") || take_word(&head,"generate");
    if (use_english) {
        (void)take(&head,ARTICLE);
        (void)take(&head,DEFINITE);
        if (!take_specialized_phrase(&head,"python function")) return false;
        size_t first = head.at;
        while (head.at < head.end && !token_is(&head,head.at,"returning")) ++head.at;
        if (head.at == first || head.at == head.end) return false;
        signature = (MdSurfaceSpan){head.tokens[first].extent.begin,head.tokens[head.at-1u].extent.end};
        ++head.at;
        if (!specialized_quote(&head,&expression) || head.at != head.end) return false;
    } else {
        if (!take_word(&head,"python") || !take_phrase(&head,"で") ||
            !specialized_quote(&head,&expression) || !take_phrase(&head,"を返す関数")) return false;
        size_t first = head.at;
        while (head.at < head.end) {
            Cursor suffix = head;
            if ((take_phrase(&suffix,"を作ってください") || take_phrase(&suffix,"を作って") ||
                 take_phrase(&suffix,"を生成してください") || take_phrase(&suffix,"を生成して")) &&
                suffix.at == suffix.end) break;
            ++head.at;
        }
        if (head.at == first || head.at == head.end) return false;
        signature = (MdSurfaceSpan){head.tokens[first].extent.begin,head.tokens[head.at-1u].extent.end};
    }
    if (expression.begin == expression.end) return false;
    out->operation = "関数生成";
    out->object_kind = MD_SURFACE_TARGET_TEXT;
    out->object = expression;
    out->fields[0] = signature;
    out->amount = 1u;
    return true;
}

static bool function_check_request(Cursor c, MdSurface *out)
{
    if (!(take_phrase(&c,"前に作ったコードで") || take_phrase(&c,"生成した関数で") ||
          take_phrase(&c,"その関数で"))) return false;
    if (c.at < c.end && c.tokens[c.at].kind == COMMA) ++c.at;
    size_t first = c.at;
    for (size_t i = first+1u; i < c.end; ++i) {
        Cursor expected = c;
        expected.at = i;
        if (!take_phrase(&expected,"の結果が")) continue;
        MdSurfaceSpan value;
        if (!numeric_amount(&expected,&value,false) ||
            !(take_phrase(&expected,"になるか確認してください") ||
              take_phrase(&expected,"になるか確認して") ||
              take_phrase(&expected,"になるか検算して")) ||
            expected.at != expected.end) return false;
        out->kind = MD_SURFACE_SPECIALIZED;
        out->operation = "関数検算";
        out->object_kind = MD_SURFACE_TARGET_LATEST_JUDGMENT;
        out->fields[0] = (MdSurfaceSpan){c.tokens[first].extent.begin,c.tokens[i-1u].extent.end};
        out->fields[1] = value;
        out->amount = 2u;
        return true;
    }
    return false;
}

static bool specialized_code_request(Cursor c, MdSurface *out)
{
    if (c.profile.c70_revision >= 3 && (function_expression_request(c,out) || function_check_request(c,out))) return true;
    static const struct { const char *en, *ja, *operation; bool input; } modes[] = {
        {"inspect","を読んで","関数読取",false},
        {"evaluate","を評価して","関数評価",true},
        {"verify","を検算して","関数検算",true},
        {"generate","を生成して","関数生成",false},
        {"repair","を修正して","関数修正",false}
    };
    for (size_t i = 0; i < sizeof modes/sizeof *modes; ++i) {
        if (c.profile.c70_revision<6 && !strcmp(modes[i].operation,"関数修正")) continue;
        Cursor rest = c;
        if (take_word(&rest,modes[i].en)) {
            (void)take(&rest,DEFINITE);
            (void)take(&rest,ARTICLE);
            if (!take_word(&rest,"function")) continue;
            if (modes[i].input) {
                if (!specialized_document_before(&rest,"with",out,false)) continue;
                MdSurface options = {0};
                if (!conversion_document(rest,&options)) continue;
                out->comparison = options.object;
                out->comparison_kind = options.object_kind;
            } else {
                (void)take_word(&rest,"from");
                if (!specialized_target(rest,out)) continue;
            }
        } else {
            rest = c;
            if (!take_phrase(&rest,"関数")) continue;
            if (modes[i].input) {
                if (!specialized_document_before(&rest,"を",out,false) ||
                    !(specialized_document_before(&rest,modes[i].ja,out,true) ||
                      (i == 1u && specialized_document_before(&rest,"で評価して",out,true)) ||
                      (i == 2u && specialized_document_before(&rest,"で検算して",out,true))) ||
                    rest.at != rest.end) continue;
            } else if (!specialized_document_before(&rest,modes[i].ja,out,false) ||
                       rest.at != rest.end) continue;
        }
        out->operation = modes[i].operation;
        return true;
    }
    return false;
}

static bool chart_collection_before(Cursor *c,MdSurface *out)
{
    if (c->profile.c70_revision<10u) return false;
    for (size_t i=c->at+1u;i<c->end;++i) {
        Cursor selected=*c, tail=*c;
        selected.end=i;
        tail.at=i;
        if (!(take_word(&tail,"with") || take_phrase(&tail,"設定")) ||
            !attached_collection(selected,true,out)) continue;
        *c=tail;
        return true;
    }
    return false;
}

static bool natural_chart_collection(Cursor c,MdSurface *out)
{
    if (c.profile.c70_revision<10u) return false;
    MdSurfaceSpan group={0}, value={0};
    Cursor english_cursor=c;
    bool english_chart=take_word(&english_cursor,"chart") &&
        take_attachment_reference(&english_cursor,true,false,NULL) && take_word(&english_cursor,"by");
    Cursor update=c;
    bool english_filter=take_specialized_phrase(&update,"filter the chart where");
    if (specialized_quote(&update,&group) &&
        (english_filter ? take_word(&update,"is") : take_phrase(&update,"が")) &&
        specialized_quote(&update,&value) &&
        (english_filter || take_phrase(&update,"の行に絞ってグラフを更新して")) &&
        update.at==update.end) {
        out->kind=MD_SURFACE_TYPED_MODEL;
        out->operation="CSV図表";
        out->fields[0]=group;
        out->fields[1]=value;
        out->amount=2u;
        out->output_format="差替え";
        return true;
    }
    bool unique=false;
    if (english_chart) {
        c=english_cursor;
        if (!specialized_quote(&c,&group) || !take_word(&c,"using") ||
            !specialized_quote(&c,&value)) return false;
        if (take_specialized_phrase(&c,"as values")) unique=true;
        else (void)take_specialized_phrase(&c,"as averages");
    } else {
        if (!take_attachment_reference(&c,true,false,NULL) || !take_phrase(&c,"をまとめて") ||
            !specialized_quote(&c,&group) || !take_phrase(&c,"ごとに") ||
            !specialized_quote(&c,&value)) return false;
        if (take_phrase(&c,"の値をグラフにして")) unique=true;
        else if (!take_phrase(&c,"の平均をグラフにして")) return false;
    }
    if (c.at!=c.end) return false;
    out->kind=MD_SURFACE_TYPED_MODEL;
    out->operation="CSV図表";
    out->object_kind=MD_SURFACE_TARGET_LATEST_DOCUMENT;
    out->referenced_operation="添付集合";
    out->fields[0]=group;
    out->fields[1]=value;
    out->amount=2u;
    out->output_format=unique ? "値" : "平均";
    return true;
}

static bool attachment_text_piece(const char *text,size_t bytes,size_t *at,const char *piece)
{
    size_t length=strlen(piece);
    if (*at>bytes || length>bytes-*at || memcmp(text+*at,piece,length)) return false;
    *at+=length;
    return true;
}

static bool attachment_text_one(const char *text,size_t bytes,size_t *at,
                                const char *const *choices,size_t count,size_t *selected)
{
    for (size_t i=0;i<count;++i) {
        size_t end=*at;
        if (attachment_text_piece(text,bytes,&end,choices[i])) {
            *at=end;
            if (selected) *selected=i;
            return true;
        }
    }
    return false;
}

static bool take_english_attachment_reference(Cursor *c,bool tables,bool require_relation,
                                              const char **kind)
{
    Cursor reference=*c;
    (void)take(&reference,DEFINITE);
    if (!take_word(&reference,"attached")) return false;
    (void)(take_specialized_phrase(&reference,"most recent") || take_word(&reference,"updated") ||
           take_word(&reference,"new") || take_word(&reference,"latest"));
    const char *selected=NULL;
    if (tables) {
        if (take_word(&reference,"table") || take_word(&reference,"tables") ||
            take_word(&reference,"spreadsheet") || take_word(&reference,"spreadsheets")) selected="表";
        else if (take_word(&reference,"csv") || take_word(&reference,"CSV")) selected="CSV";
        else if (take_word(&reference,"excel") || take_word(&reference,"Excel") ||
                 take_word(&reference,"xlsx") || take_word(&reference,"XLSX")) selected="XLSX";
    } else {
        if (take_word(&reference,"document") || take_word(&reference,"documents") ||
            take_word(&reference,"file") || take_word(&reference,"files") ||
            take_word(&reference,"notice") || take_word(&reference,"notices") ||
            take_word(&reference,"message") || take_word(&reference,"messages") ||
            take_word(&reference,"text") || take_word(&reference,"pdf") || take_word(&reference,"PDF") ||
            take_word(&reference,"csv") || take_word(&reference,"CSV") ||
            take_word(&reference,"xlsx") || take_word(&reference,"XLSX")) selected="資料";
    }
    if (!selected) return false;
    if (require_relation && !(take_word(&reference,"from") || take_word(&reference,"using") ||
                              take_specialized_phrase(&reference,"based on") ||
                              take_specialized_phrase(&reference,"according to"))) return false;
    if (kind) *kind=selected;
    *c=reference;
    return true;
}

static bool take_attachment_reference(Cursor *c,bool tables,bool require_relation,const char **kind)
{
    if (!c || c->at==c->end) return false;
    if (take_english_attachment_reference(c,tables,require_relation,kind)) return true;
    size_t begin=c->tokens[c->at].extent.begin;
    size_t limit=c->tokens[c->end-1u].extent.end;
    const char *text=c->source+begin;
    size_t bytes=limit-begin,at=0;
    static const char *const connectors[]={"の","した","された"};
    static const char *const qualifiers[]={"更新された","新しい","最新の","最新"};
    static const char *const documents[]={"お知らせ","資料","案内","文書","ファイル","文面"};
    static const char *const tables_list[]={"テーブル","表","CSV","csv","Excel","excel","XLSX","xlsx"};
    static const char *const relations[]={"をもとに","を基に","に基づいて","を根拠に","を使って","から","で"};
    bool qualified=attachment_text_one(text,bytes,&at,qualifiers,sizeof qualifiers/sizeof *qualifiers,NULL);
    if (!attachment_text_piece(text,bytes,&at,"添付")) return false;
    (void)attachment_text_one(text,bytes,&at,connectors,sizeof connectors/sizeof *connectors,NULL);
    if (!qualified) (void)attachment_text_one(text,bytes,&at,qualifiers,sizeof qualifiers/sizeof *qualifiers,NULL);
    size_t selected=0;
    if (!attachment_text_one(text,bytes,&at,tables ? tables_list : documents,
                             tables ? sizeof tables_list/sizeof *tables_list : sizeof documents/sizeof *documents,
                             &selected)) return false;
    if (kind) *kind=tables ? (selected<2u ? "表" : selected<4u ? "CSV" : "XLSX") : "資料";
    if (require_relation && !attachment_text_one(text,bytes,&at,relations,sizeof relations/sizeof *relations,NULL)) return false;
    size_t end=begin+at;
    for (size_t i=c->at;i<c->end;++i) {
        if (c->tokens[i].extent.end==end) {c->at=i+1u;return true;}
        if (c->tokens[i].extent.end>end) return false;
    }
    return false;
}

static bool consume_revision_action(Cursor *c)
{
    if (!c || c->at==c->end || !revision_action(peek(c),c->tokens[c->at].value)) return false;
    ++c->at;
    return true;
}

static bool take_prior_option_comparison(Cursor *c)
{
    Cursor rest=*c;
    (void)take(&rest,DEFINITE);
    if (take(&rest,LAST)) {
        (void)(take_word(&rest,"option") || take_word(&rest,"options"));
        if (!take_word(&rest,"comparison")) return false;
    } else {
        if (!(take_phrase(&rest,"前の") || take_phrase(&rest,"前回の") || take_phrase(&rest,"直前の") ||
              take_phrase(&rest,"さっきの") || take_phrase(&rest,"先ほどの") || take_phrase(&rest,"その")) ||
            !(take_phrase(&rest,"候補比較の") || take_phrase(&rest,"候補比較で") ||
              take_phrase(&rest,"比較の") || take_phrase(&rest,"比較で"))) return false;
    }
    *c=rest;
    return true;
}

static bool take_related_attachment_reference(Cursor *c)
{
    Cursor rest=*c;
    bool before=take_word(&rest,"from") || take_word(&rest,"using") ||
                take_specialized_phrase(&rest,"based on") ||
                take_specialized_phrase(&rest,"according to");
    if (before) {
        if (!take_attachment_reference(&rest,false,false,NULL)) return false;
        *c=rest;
        return true;
    }
    return take_attachment_reference(c,false,true,NULL);
}

static bool take_decision_attachment_fields(Cursor *c,MdSurfaceSpan *candidate,MdSurfaceSpan *property)
{
    Cursor english_fields=*c;
    (void)take_word(&english_fields,"for");
    (void)take_word(&english_fields,"candidate");
    if (specialized_quote(&english_fields,candidate) &&
        (take_word(&english_fields,"field") || take_word(&english_fields,"property")) &&
        specialized_quote(&english_fields,property)) {
        *c=english_fields;
        return true;
    }

    Cursor japanese_fields=*c;
    if (!specialized_quote(&japanese_fields,candidate)) {
        size_t start=japanese_fields.at;
        while (japanese_fields.at<japanese_fields.end &&
               !token_is(&japanese_fields,japanese_fields.at,"の")) ++japanese_fields.at;
        if (japanese_fields.at==start || japanese_fields.at==japanese_fields.end) return false;
        *candidate=(MdSurfaceSpan){japanese_fields.tokens[start].extent.begin,
                                   japanese_fields.tokens[japanese_fields.at-1u].extent.end};
    }
    if (!take_phrase(&japanese_fields,"の")) return false;
    if (!specialized_quote(&japanese_fields,property)) {
        size_t start=japanese_fields.at;
        while (japanese_fields.at<japanese_fields.end &&
               !token_is(&japanese_fields,japanese_fields.at,"を") &&
               !token_is(&japanese_fields,japanese_fields.at,"の")) ++japanese_fields.at;
        if (japanese_fields.at==start || japanese_fields.at==japanese_fields.end) return false;
        *property=(MdSurfaceSpan){japanese_fields.tokens[start].extent.begin,
                                  japanese_fields.tokens[japanese_fields.at-1u].extent.end};
    }
    *c=japanese_fields;
    return true;
}

static bool decision_attachment_revision(Cursor c,MdSurface *out)
{
    MdSurfaceSpan candidate,property;
    if (c.profile.c70_revision<10u) return false;
    bool action_first=consume_revision_action(&c);
    if (action_first) {
        (void)take(&c,ARTICLE);
        if (!take_prior_option_comparison(&c) || !take_related_attachment_reference(&c) ||
            !take_decision_attachment_fields(&c,&candidate,&property) || c.at!=c.end) return false;
    } else {
        if (!take_attachment_reference(&c,false,true,NULL)) return false;
        if (peek(&c)==COMMA) ++c.at;
        if (!take_prior_option_comparison(&c)) return false;
        if (peek(&c)==COMMA) ++c.at;
        if (!take_decision_attachment_fields(&c,&candidate,&property)) return false;
        if (c.profile.c70_revision>=115u) {
            if (!take(&c,OBJECT) || !consume_revision_action(&c)) return false;
            (void)take(&c,PLEASE);
            if (c.at!=c.end) return false;
        } else if (!(take_phrase(&c,"を更新してください") || take_phrase(&c,"を更新して") ||
                     take_phrase(&c,"を訂正してください") || take_phrase(&c,"を訂正して") ||
                     take_phrase(&c,"を修正してください") || take_phrase(&c,"を修正して")) || c.at!=c.end)
            return false;
    }
    out->kind=MD_SURFACE_TYPED_MODEL;
    out->operation="候補比較";
    out->output_format="資料差替え";
    out->object_kind=MD_SURFACE_TARGET_LATEST_DOCUMENT;
    out->fields[0]=candidate;
    out->fields[1]=property;
    return true;
}
static bool plan_marker(const Cursor *c,size_t first,size_t last)
{
    static const char *const markers[]={"deadline","due","within","期限","締切","までに"};
    for (size_t i=first;i<last;++i) {
        if (c->tokens[i].kind==DEADLINE || c->tokens[i].kind==BY ||
            c->tokens[i].kind==SUFFIX_DEADLINE) return true;
        for (size_t k=0;k<sizeof markers/sizeof *markers;++k)
            if (token_is(c,i,markers[k])) return true;
    }
    return false;
}

static bool plan_edit_token(const Token *token)
{
    return token && revision_action(token->kind,token->value);
}

static bool plan_edit_action(Cursor c)
{
    for (size_t i=c.at;i<c.end;++i) {
        if (!plan_edit_token(&c.tokens[i])) continue;
        if ((i && (c.tokens[i-1u].kind==NOT || c.tokens[i-1u].kind==NOWANT ||
                   c.tokens[i-1u].kind==NOT_COPULA)) ||
            (i+1u<c.end && (c.tokens[i+1u].kind==NOT || c.tokens[i+1u].kind==NOWANT ||
                            c.tokens[i+1u].kind==NOT_COPULA))) continue;
        return true;
    }
    return false;
}

static bool take_plan_revision_intro(Cursor *c)
{
    Cursor intro=*c;
    if (plan_edit_token(intro.at<intro.end ? &intro.tokens[intro.at] : NULL)) {
        ++intro.at;
        (void)(take_word(&intro,"the") || take_word(&intro,"this") ||
               take_word(&intro,"current") || take_phrase(&intro,"この") ||
               take_phrase(&intro,"その"));
        if (!take_specialized_phrase(&intro,"work plan") &&
            !take_specialized_phrase(&intro,"project plan") &&
            !take_phrase(&intro,"計画")) return false;
        *c=intro;
        return true;
    }
    intro=*c;
    if (!take_specialized_phrase(&intro,"work plan") &&
        !take_specialized_phrase(&intro,"project plan") &&
        !take_phrase(&intro,"工程計画") && !take_phrase(&intro,"作業計画") &&
        !take_phrase(&intro,"計画")) return false;
    (void)(take_phrase(&intro,"を") || take_phrase(&intro,"の"));
    if (!plan_edit_token(intro.at<intro.end ? &intro.tokens[intro.at] : NULL)) return false;
    ++intro.at;
    *c=intro;
    return true;
}

static bool plan_update_field(Cursor c)
{
    static const char *const fields[]={"duration","staffing","people","staff","team",
        "所要時間","所要","人員","人数","スタッフ数","担当者数","parallel","並行",
        "after","後"};
    for (size_t i=c.at;i<c.end;++i) {
        if (plan_marker(&c,i,i+1u)) return true;
        for (size_t k=0;k<sizeof fields/sizeof *fields;++k)
            if (token_is(&c,i,fields[k])) return true;
        if (token_is(&c,i,"task") || token_is(&c,i,"工程") || token_is(&c,i,"作業")) {
            for (size_t j=i+1u;j+1u<c.end;++j) {
                uint64_t value=0;
                const char *unit=unit_id(&c,j+1u);
                if (surface_unsigned_number(&c,j,&value) && unit &&
                    (!strcmp(unit,"minute") || !strcmp(unit,"hour") || !strcmp(unit,"day"))) return true;
            }
        }
    }
    return false;
}

static MdSurfaceSpan plan_label(Cursor c,size_t first,size_t last)
{
    static const char *const suffixes[]={"takes","take","needs","need","requires","require",
        "duration","time","to","for","所要時間は","所要時間","所要は","所要",
        "に","は","が","を","で","の",":","："};
    if (first>=last || last>c.end) return (MdSurfaceSpan){0};
    while (last>first) {
        bool removed=false;
        for (size_t k=0;k<sizeof suffixes/sizeof *suffixes;++k) {
            size_t n=strlen(suffixes[k]);
            size_t begin=c.tokens[last-1u].extent.begin, end=c.tokens[last-1u].extent.end;
            if (end-begin==n && !memcmp(c.source+begin,suffixes[k],n)) {
                --last;
                removed=true;
                break;
            }
        }
        if (!removed) break;
    }
    for (size_t i=first;i<last;++i)
        if (token_is(&c,i,"of") || token_is(&c,i,"for")) first=i+1u;
    while (first<last && (plan_edit_token(&c.tokens[first]) || token_is(&c,first,"task"))) ++first;
    while (last>first && plan_edit_token(&c.tokens[last-1u])) --last;
    if (first>=last) return (MdSurfaceSpan){0};
    MdSurfaceSpan span={c.tokens[first].extent.begin,c.tokens[last-1u].extent.end};
    while (span.begin<span.end && (c.source[span.begin]==' ' || c.source[span.begin]=='\t')) ++span.begin;
    size_t trimmed_end=span.begin;
    const unsigned char *cursor=(const unsigned char *)c.source+span.begin;
    const unsigned char *limit=(const unsigned char *)c.source+span.end;
    while (cursor<limit) {
        uint32_t code=md_utf8_next(&cursor);
        if (code!=' ' && code!='\t' && code!=':' && code!=0xff1au)
            trimmed_end=(size_t)(cursor-(const unsigned char *)c.source);
    }
    span.end=trimmed_end;
    if (span.end-span.begin>96u) return (MdSurfaceSpan){0};
    return span;
}

static MdSurfaceSpan plan_predecessor(Cursor c,size_t first,size_t last)
{
    for (size_t i=first;i<last;++i) {
        if (token_is(&c,i,"after")) {
            MdSurfaceSpan span=plan_label(c,i+1u,last);
            while (span.begin<span.end && (c.source[span.begin]==' ' || c.source[span.begin]=='\t')) ++span.begin;
            return span;
        }
        if (token_is(&c,i,"後")) {
            size_t end=i;
            if (end>first && token_is(&c,end-1u,"の")) --end;
            while (first<end && (token_is(&c,first,"は") || token_is(&c,first,"に") ||
                                 token_is(&c,first,"after"))) ++first;
            return plan_label(c,first,end);
        }
    }
    return (MdSurfaceSpan){0};
}

static size_t plan_duration_anchor(Cursor c,size_t first,size_t last)
{
    for (size_t i=first;i+1u<last;++i) {
        uint64_t value=0;
        if (!surface_unsigned_number(&c,i,&value)) continue;
        const char *unit=unit_id(&c,i+1u);
        if (unit && (!strcmp(unit,"minute") || !strcmp(unit,"hour") || !strcmp(unit,"day")))
            return i;
    }
    return SIZE_MAX;
}

static bool plan_duration_at(Cursor c,size_t at)
{
    if (at+1u>=c.end) return false;
    const char *unit=unit_id(&c,at+1u);
    return unit && (!strcmp(unit,"minute") || !strcmp(unit,"hour") || !strcmp(unit,"day"));
}

static bool plan_deadline_duration(Cursor c,size_t first,size_t last,
                                   bool *marked,size_t *anchor)
{
    if (!marked || !anchor) return false;
    *marked=false;
    *anchor=SIZE_MAX;
    for (size_t i=first;i<last;++i) {
        if (!plan_marker(&c,i,i+1u)) continue;
        *marked=true;
        size_t selected=SIZE_MAX;
        if (c.tokens[i].kind==SUFFIX_DEADLINE && i>=first+2u &&
            plan_duration_at(c,i-2u)) selected=i-2u;
        if (selected==SIZE_MAX)
            for (size_t j=i+1u;j<last;++j)
                if (plan_duration_at(c,j)) { selected=j; break; }
        if (selected==SIZE_MAX || (*anchor!=SIZE_MAX && *anchor!=selected)) return false;
        *anchor=selected;
    }
    return true;
}

static bool plan_span_same_text(Cursor c,MdSurfaceSpan left,MdSurfaceSpan right)
{
    size_t a=left.end-left.begin,b=right.end-right.begin;
    return a && a==b && !memcmp(c.source+left.begin,c.source+right.begin,a);
}

static bool plan_span_sets_same_text(Cursor c,const MdSurfaceSpan *left,size_t left_count,
                                     const MdSurfaceSpan *right,size_t right_count)
{
    if (left_count!=right_count) return false;
    for (size_t i=0;i<left_count;++i) {
        bool found=false;
        for (size_t j=0;j<right_count;++j)
            if (plan_span_same_text(c,left[i],right[j])) { found=true; break; }
        if (!found) return false;
    }
    return true;
}

static bool plan_dependency_list(Cursor c,size_t first,size_t last,
                                 MdSurfaceSpan *predecessors,size_t *count)
{
    if (!predecessors || !count || first>last || last>c.end) return false;
    *count=0;
    size_t start=first;
    for (size_t stop=first;stop<=last;++stop) {
        if (stop<last && c.tokens[stop].kind!=AND) continue;
        MdSurfaceSpan name=plan_label(c,start,stop);
        if (!name.end || name.end<=name.begin || name.end-name.begin>96u ||
            *count==MD_SURFACE_PLAN_TASK_LIMIT) return false;
        for (size_t i=0;i<*count;++i)
            if (plan_span_same_text(c,predecessors[i],name)) return false;
        predecessors[(*count)++]=name;
        start=stop+1u;
    }
    return *count!=0;
}

static bool plan_dependency(Cursor c,bool *present,MdSurfaceSpan *task_name,
                            MdSurfaceSpan *predecessors,size_t *predecessor_count)
{
    if (!present || !task_name || !predecessors || !predecessor_count) return false;
    *present=false;
    *task_name=(MdSurfaceSpan){0};
    *predecessor_count=0;
    for (size_t i=0;i<MD_SURFACE_PLAN_TASK_LIMIT;++i) predecessors[i]=(MdSurfaceSpan){0};
    size_t relation=SIZE_MAX;
    bool japanese_relation=false;
    for (size_t i=c.at;i<c.end;++i) {
        if (!token_is(&c,i,"after") && !token_is(&c,i,"後")) continue;
        if (relation!=SIZE_MAX) return false;
        relation=i;
        japanese_relation=token_is(&c,i,"後");
    }
    if (relation==SIZE_MAX) return true;
    *present=true;
    size_t duration=plan_duration_anchor(c,c.at,relation);
    size_t predecessor_first=0,predecessor_last=0;
    if (!japanese_relation) {
        if (duration!=SIZE_MAX) {
            *task_name=plan_label(c,c.at,duration);
            predecessor_first=duration+2u;
            predecessor_last=relation;
        } else {
            *task_name=plan_label(c,c.at,relation);
            predecessor_first=relation+1u;
            predecessor_last=c.end;
        }
    } else {
        size_t particle=SIZE_MAX;
        for (size_t i=c.at;i<relation;++i) {
            if (!token_is(&c,i,"は") && !token_is(&c,i,"が") && !token_is(&c,i,"を")) continue;
            if (particle!=SIZE_MAX) return false;
            particle=i;
        }
        if (particle!=SIZE_MAX) {
            *task_name=plan_label(c,c.at,particle);
            predecessor_first=particle+1u;
            predecessor_last=relation;
        } else if (relation+1u<c.end && token_is(&c,relation+1u,"に")) {
            predecessor_first=c.at;
            predecessor_last=relation;
            *task_name=plan_label(c,relation+2u,c.end);
        } else if (duration!=SIZE_MAX) {
            *task_name=plan_label(c,c.at,duration);
            predecessor_first=duration+2u;
            predecessor_last=relation;
        } else return false;
    }
    if (!task_name->end || task_name->end<=task_name->begin ||
        !plan_dependency_list(c,predecessor_first,predecessor_last,
                              predecessors,predecessor_count)) return false;
    for (size_t i=0;i<*predecessor_count;++i)
        if (plan_span_same_text(c,*task_name,predecessors[i])) return false;
    return true;
}

static bool plan_dependency_and(Cursor c,size_t first,size_t at)
{
    bool english_relation_before=false,japanese_relation_before=false,duration_before=false;
    for (size_t i=first;i<at;++i) {
        if (token_is(&c,i,"after")) english_relation_before=true;
        if (token_is(&c,i,"後")) japanese_relation_before=true;
        if (plan_duration_at(c,i)) duration_before=true;
    }
    if (japanese_relation_before || (duration_before && !english_relation_before)) return false;
    for (size_t i=at+1u;i<c.end;++i) {
        TokenKind kind=c.tokens[i].kind;
        if (kind==COMMA || kind==SEPARATOR || kind==STOP || kind==QUERY) break;
        if (token_is(&c,i,"後")) return true;
        if (token_is(&c,i,"after") || plan_duration_at(c,i)) return false;
    }
    return english_relation_before;
}

static MdSurfacePlanTask *plan_change_task(MdSurface *plan,Cursor c,MdSurfaceSpan name)
{
    size_t length=name.end-name.begin;
    if (!length || length>96u) return NULL;
    for (size_t i=0;i<plan->plan.count;++i) {
        MdSurfacePlanTask *task=&plan->plan.tasks[i];
        if (task->name.end-task->name.begin==length &&
            !memcmp(c.source+task->name.begin,c.source+name.begin,length)) return task;
    }
    if (plan->plan.count==MD_SURFACE_PLAN_TASK_LIMIT) return NULL;
    MdSurfacePlanTask *task=&plan->plan.tasks[plan->plan.count++];
    *task=(MdSurfacePlanTask){0};
    task->name=name;
    return task;
}

static bool plan_assign_predecessors(Cursor c,MdSurfacePlanTask *task,
                                     const MdSurfaceSpan *predecessors,size_t count)
{
    if (!task || count>MD_SURFACE_PLAN_TASK_LIMIT ||
        (task->predecessor_count &&
         !plan_span_sets_same_text(c,task->predecessors,task->predecessor_count,
                                   predecessors,count))) return false;
    if (count) memcpy(task->predecessors,predecessors,count*sizeof *predecessors);
    task->predecessor_count=count;
    return true;
}

static bool plan_global_people(Cursor c,MdSurfaceSpan name)
{
    static const char *const fields[]={"人数","人員","スタッフ数","担当者数","people","staff","staffing","team"};
    for (size_t i=0;i<sizeof fields/sizeof *fields;++i)
        if (name.end>name.begin && same_word(c.source+name.begin,name.end-name.begin,fields[i])) return true;
    return name.end==name.begin;
}

static bool plan_has_typed_structure(Cursor c)
{
    size_t durations=0;
    bool task=false, deadline=plan_marker(&c,c.at,c.end), dependency=false, resources=false;
    for (size_t i=c.at;i<c.end;++i) {
        if (token_is(&c,i,"task") || token_is(&c,i,"工程") || token_is(&c,i,"作業")) task=true;
        if (token_is(&c,i,"after") || token_is(&c,i,"後")) dependency=true;
        if (token_is(&c,i,"parallel") || token_is(&c,i,"並行")) resources=true;
        if (i+1u>=c.end) continue;
        uint64_t value=0;
        if (!surface_unsigned_number(&c,i,&value)) continue;
        const char *unit=unit_id(&c,i+1u);
        if (unit && (!strcmp(unit,"minute") || !strcmp(unit,"hour") || !strcmp(unit,"day"))) ++durations;
        else if (unit && !strcmp(unit,"person")) resources=true;
    }
    return durations && ((task && (deadline || dependency || resources)) || dependency ||
                         (durations>1u && deadline));
}

static bool natural_work_plan(Cursor c,MdSurface *out)
{
    if (c.profile.c70_revision<103u) return false;
    Cursor body=c;
    (void)take(&body,PLEASE);
    bool revision=take_specialized_phrase(&body,"revise work plan") ||
                  take_phrase(&body,"工程計画を変更") || take_phrase(&body,"工程計画を修正");
    if (!revision && c.profile.c70_revision>=106u) {
        Cursor intro=body;
        if (take_plan_revision_intro(&intro)) {
            revision=true;
            body=intro;
        } else if (plan_edit_action(body) && plan_update_field(body)) revision=true;
    }
    bool intent=revision || plan_has_typed_structure(body) || take_specialized_phrase(&body,"plan work") ||
                take_specialized_phrase(&body,"plan the work") ||
                take_specialized_phrase(&body,"plan tasks") ||
                take_phrase(&body,"工程計画") || take_phrase(&body,"作業計画");
    if (!intent || (revision && c.profile.c70_revision<105u)) return false;
    while (body.at<body.end && (body.tokens[body.at].kind==COMMA ||
           body.tokens[body.at].kind==SEPARATOR || body.tokens[body.at].kind==STOP)) ++body.at;
    MdSurface candidate=*out;
    candidate.kind=MD_SURFACE_TYPED_MODEL;
    candidate.operation="工程計画";
    candidate.output_format=revision ? "差替え" : "定義";
    candidate.plan.revision=revision;
    bool has_deadline=false, has_people=false;
    size_t segment=body.at;
    for (size_t stop=body.at;stop<=body.end;++stop) {
        bool conjunction=stop<body.end && body.tokens[stop].kind==AND;
        bool boundary=stop==body.end || body.tokens[stop].kind==COMMA ||
                      body.tokens[stop].kind==SEPARATOR || body.tokens[stop].kind==STOP ||
                      body.tokens[stop].kind==QUERY ||
                      (conjunction && !plan_dependency_and(body,segment,stop));
        if (!boundary) continue;
        if (segment<stop) {
            Cursor part=body;
            part.at=segment; part.end=stop;
            bool deadline=false;
            size_t deadline_duration=SIZE_MAX;
            if (!plan_deadline_duration(part,part.at,part.end,&deadline,&deadline_duration))
                return false;
            bool deadline_value=false;
            bool dependency_present=false;
            MdSurfaceSpan dependency_task={0};
            MdSurfaceSpan dependency_predecessors[MD_SURFACE_PLAN_TASK_LIMIT]={0};
            size_t dependency_count=0;
            if (!plan_dependency(part,&dependency_present,&dependency_task,
                                 dependency_predecessors,&dependency_count))
                return false;
            if (revision && dependency_present) {
                MdSurfacePlanTask *task=plan_change_task(&candidate,part,dependency_task);
                if (!task || !plan_assign_predecessors(part,task,dependency_predecessors,dependency_count))
                    return false;
            }
            for (size_t i=part.at;i+1u<part.end;++i) {
                uint64_t value=0;
                if (!surface_unsigned_number(&part,i,&value)) continue;
                const char *unit=unit_id(&part,i+1u);
                if (!unit) continue;
                if (!strcmp(unit,"person")) {
                    if (value>8u || value==0u) return false;
                    MdSurfaceSpan name=plan_label(part,part.at,i);
                    if (revision && !plan_global_people(part,name)) {
                        MdSurfacePlanTask *task=plan_change_task(&candidate,part,name);
                        if (!task || task->people_present) return false;
                        task->people=(unsigned)value;
                        task->people_present=true;
                    } else {
                        if (has_people) return false;
                        candidate.plan.people=(unsigned)value;
                        has_people=true;
                    }
                    ++i;
                    continue;
                }
                unsigned scale=!strcmp(unit,"minute") ? 1u :
                               !strcmp(unit,"hour") ? 60u : !strcmp(unit,"day") ? 1440u : 0u;
                if (!scale || value>65535u/scale) continue;
                unsigned minutes=(unsigned)value*scale;
                if (i==deadline_duration) {
                    if (has_deadline) return false;
                    candidate.plan.deadline_minutes=minutes;
                    has_deadline=true;
                    deadline_value=true;
                } else if (revision) {
                    MdSurfaceSpan name=dependency_present ? dependency_task : plan_label(part,part.at,i);
                    MdSurfacePlanTask *task=plan_change_task(&candidate,part,name);
                    if (!task || task->duration_present) return false;
                    task->duration_minutes=minutes;
                    task->duration_present=true;
                    MdSurfaceSpan predecessors[MD_SURFACE_PLAN_TASK_LIMIT]={0};
                    size_t predecessor_count=0;
                    if (dependency_present) {
                        memcpy(predecessors,dependency_predecessors,dependency_count*sizeof *predecessors);
                        predecessor_count=dependency_count;
                    } else {
                        MdSurfaceSpan predecessor=plan_predecessor(part,i+2u,part.end);
                        if (predecessor.end) predecessors[predecessor_count++]=predecessor;
                    }
                    if (predecessor_count &&
                        !plan_assign_predecessors(part,task,predecessors,predecessor_count)) return false;
                } else {
                    if (candidate.plan.count==MD_SURFACE_PLAN_TASK_LIMIT) return false;
                    MdSurfacePlanTask *task=&candidate.plan.tasks[candidate.plan.count];
                    *task=(MdSurfacePlanTask){0};
                    task->name=dependency_present ? dependency_task : plan_label(part,part.at,i);
                    if (!task->name.end || task->name.end-task->name.begin>96u) return false;
                    task->duration_minutes=minutes;
                    task->duration_present=true;
                    if (dependency_present) {
                        if (!plan_assign_predecessors(part,task,dependency_predecessors,dependency_count))
                            return false;
                    } else {
                        MdSurfaceSpan predecessor=plan_predecessor(part,i+2u,part.end);
                        if (predecessor.end) {
                            task->predecessors[0]=predecessor;
                            task->predecessor_count=1u;
                        }
                    }
                    ++candidate.plan.count;
                }
                ++i;
            }
            if (deadline && !deadline_value) return false;
        }
        segment=stop+1u;
    }
    if (!revision && (!candidate.plan.count || (!has_deadline && c.profile.c70_revision<104u))) return false;
    candidate.plan.deadline_present=has_deadline;
    for (size_t i=0;i<body.end;++i) {
        if (!token_is(&body,i,"parallel") && !token_is(&body,i,"並行")) continue;
        bool enabled=!((i && (token_is(&body,i-1u,"not") || token_is(&body,i-1u,"don't") ||
                              token_is(&body,i-1u,"不可") || token_is(&body,i-1u,"禁止"))) ||
                       (i+1u<body.end && (token_is(&body,i+1u,"not") || token_is(&body,i+1u,"不可") ||
                                           token_is(&body,i+1u,"禁止") || token_is(&body,i+1u,"しない") ||
                                           token_is(&body,i+1u,"できない"))));
        if (candidate.plan.parallel_present && candidate.plan.parallel!=enabled) return false;
        candidate.plan.parallel=enabled;
        candidate.plan.parallel_present=true;
    }
    if (revision && !candidate.plan.count && !has_deadline && !has_people && !candidate.plan.parallel_present)
        return false;
    *out=candidate;
    return true;
}

static bool work_plan_definition(const MdSurface *clause)
{
    return clause->kind==MD_SURFACE_TYPED_MODEL && clause->operation &&
           !strcmp(clause->operation,"工程計画") && clause->output_format &&
           !strcmp(clause->output_format,"定義") && !clause->plan.revision;
}

static bool merge_work_plan_definition(Cursor c,MdSurface *target,const MdSurface *source)
{
    if (!work_plan_definition(target) || !work_plan_definition(source) ||
        target->plan.count+source->plan.count>MD_SURFACE_PLAN_TASK_LIMIT ||
        (target->plan.deadline_present && source->plan.deadline_present &&
         target->plan.deadline_minutes!=source->plan.deadline_minutes) ||
        (target->plan.people && source->plan.people && target->plan.people!=source->plan.people) ||
        (target->plan.parallel_present && source->plan.parallel_present &&
         target->plan.parallel!=source->plan.parallel)) return false;
    MdSurface merged=*target;
    for (size_t i=0;i<source->plan.count;++i) {
        const MdSurfacePlanTask *task=&source->plan.tasks[i];
        for (size_t j=0;j<merged.plan.count;++j)
            if (plan_span_same_text(c,merged.plan.tasks[j].name,task->name)) return false;
        merged.plan.tasks[merged.plan.count++]=*task;
    }
    if (!merged.plan.deadline_present && source->plan.deadline_present) {
        merged.plan.deadline_minutes=source->plan.deadline_minutes;
        merged.plan.deadline_present=true;
    }
    if (!merged.plan.people) merged.plan.people=source->plan.people;
    if (source->plan.parallel_present) {
        merged.plan.parallel=source->plan.parallel;
        merged.plan.parallel_present=true;
    }
    merged.span.end=source->span.end;
    *target=merged;
    return true;
}

static void merge_work_plan_definitions(const char *text,MdSurfaceDocument *document)
{
    if (!text || !document || document->count<2u) return;
    Cursor source={.source=text};
    MdSurfaceDocument merged={.save_complete=document->save_complete,
                              .serial_sources=document->serial_sources};
    for (size_t i=0;i<document->count;++i) {
        MdSurface clause=document->clauses[i];
        if (merged.count && merge_work_plan_definition(source,&merged.clauses[merged.count-1u],&clause))
            continue;
        merged.clauses[merged.count++]=clause;
    }
    *document=merged;
}

static bool typed_model_request(Cursor c,MdSurface *out)
{
    if (natural_chart_collection(c,out) || decision_attachment_revision(c,out) || natural_work_plan(c,out)) return true;
    static const struct { const char *en, *ja, *operation, *field; bool source; } modes[] = {
        {"plan work","工程計画","工程計画","定義",false},
        {"compare options","候補比較","候補比較","定義",false},
        {"revise work plan","工程計画を変更","工程計画","差替え",false},
        {"revise option comparison","候補比較を変更","候補比較","差替え",false},
        {"draw image","画像描画","画像描画","定義",false},
        {"edit image","画像塗り替え","画像塗り替え","定義",true},
        {"update csv chart","CSV図表を更新","CSV図表","差替え",false},
        {"chart csv","CSV図表","CSV図表","定義",true},
        {"inspect wasm","WASM読取","WASM読取",NULL,true},
        {"run wasm","WASM実行","WASM実行","定義",true},
        {"compile csv to wasm","WASM CSV集計","WASM CSV集計","定義",true}
    };
    for (size_t i = 0; i < sizeof modes/sizeof *modes; ++i) {
        Cursor data = c;
        if (!take_specialized_phrase(&data,modes[i].en) && !take_phrase(&data,modes[i].ja))
            continue;
        if (c.profile.c70_revision<10u && !strcmp(modes[i].en,"update csv chart")) continue;
        (void)take_word(&data,"from");
        MdSurface candidate = *out;
        if (modes[i].source) {
            Cursor target = data;
            bool options = modes[i].field && ((!strcmp(modes[i].operation,"CSV図表") &&
                                               chart_collection_before(&data,&candidate)) ||
                                               specialized_document_before(&data,"with",&candidate,false) ||
                                               specialized_document_before(&data,"設定",&candidate,false));
            if (!options) {
                data = target;
                if (!specialized_target(data,&candidate)) continue;
                data.at = data.end;
            }
        }
        if (data.at != data.end) {
            if (!modes[i].field || !specialized_quote(&data,&candidate.fields[0]) || data.at != data.end)
                continue;
            MdSurfaceSpan json = candidate.fields[0];
            MdJson value;
            if (!md_json_parse(&value,data.source+json.begin,json.end-json.begin) ||
                value.nodes[0].kind != MD_JSON_OBJECT) continue;
        } else if (!modes[i].source || (modes[i].field && strcmp(modes[i].operation,"WASM実行")))
            continue;
        candidate.kind = MD_SURFACE_TYPED_MODEL;
        candidate.operation = modes[i].operation;
        candidate.output_format = modes[i].field;
        *out = candidate;
        return true;
    }
    return false;
}

/* Field names are input spans; no field vocabulary resides in the product. */
static bool review_field_list(Cursor c, MdSurface *out)
{
    size_t count=0, first=c.at;
    for (size_t pos=c.at;pos<=c.end;++pos) {
        if (pos<c.end && c.tokens[pos].kind!=COMMA && !token_is(&c,pos,"and") &&
            !token_is(&c,pos,"と") && !token_is(&c,pos,"及び")) continue;
        if (pos==first || count==sizeof out->fields/sizeof *out->fields) return false;
        if (c.tokens[first].kind==QUOTE && pos==first+1) out->fields[count]=c.tokens[first].span;
        else out->fields[count]=(MdSurfaceSpan){c.tokens[first].extent.begin,c.tokens[pos-1].extent.end};
        if (out->fields[count].begin==out->fields[count].end) return false;
        ++count;first=pos+1;
    }
    out->kind=MD_SURFACE_FIELD_REVIEW;
    out->operation="資料項目比較";
    out->amount=count;
    return count>0;
}

static bool review_japanese_pair_count(Cursor *c)
{
    Cursor rest=*c;
    if (!(take_phrase(&rest,"2") || take_phrase(&rest,"２") || take_phrase(&rest,"二")) ||
        !(take_phrase(&rest,"件") || take_phrase(&rest,"つ") || take_phrase(&rest,"本")) ||
        !take_phrase(&rest,"の")) return false;
    *c=rest;
    return true;
}

static bool review_japanese_subject(Cursor *c,bool follow)
{
    (void)take_phrase(c,"この");
    bool counted=review_japanese_pair_count(c);
    if (take_phrase(c,"両資料")) return true;
    if (take_attachment_reference(c,false,false,NULL)) {
        if (!counted) (void)review_japanese_pair_count(c);
        return true;
    }
    bool attached=take_phrase(c,"添付");
    if (attached) {
        (void)(take_phrase(c,"した") || take_phrase(c,"された") || take_phrase(c,"の"));
        if (!counted) (void)review_japanese_pair_count(c);
    }
    return (attached || counted || follow) &&
           (take_phrase(c,"資料") || take_phrase(c,"文書") || take_phrase(c,"ファイル"));
}

static bool review_japanese_difference(Cursor *c)
{
    return take_phrase(c,"違い") || take_phrase(c,"相違点") || take_phrase(c,"差分");
}

static bool review_japanese_evidence(Cursor *c)
{
    return take_phrase(c,"根拠付きで") || take_phrase(c,"出典付きで");
}

static bool review_japanese_show(Cursor *c)
{
    return take_phrase(c,"示して") || take_phrase(c,"まとめて") ||
           take_phrase(c,"説明して") || take_phrase(c,"教えて");
}

static bool automatic_review_japanese(Cursor c,bool *follow)
{
    bool again=take(&c,AGAIN);
    Cursor previous=c;
    bool prior=take_phrase(&previous,"その比較を") || take_phrase(&previous,"その比較で") ||
               take_phrase(&previous,"前回の比較を") || take_phrase(&previous,"前の比較で");
    if (prior) {
        c=previous;
        again=take(&c,AGAIN) || again;
    }
    if (take_phrase(&c,"比較し直して") ||
        ((prior || again) && (take_phrase(&c,"比較して") || take_phrase(&c,"比べて")))) {
        (void)take(&c,PLEASE);
        *follow=true;
        return c.at==c.end;
    }
    if (prior) return false;

    *follow=take_phrase(&c,"前回の") || take_phrase(&c,"前の") ||
            take_phrase(&c,"前に") || take_phrase(&c,"同じ");
    if (!review_japanese_subject(&c,*follow)) return false;
    bool difference=false;
    if (take_phrase(&c,"の")) {
        difference=review_japanese_difference(&c);
        if (!difference && !take_phrase(&c,"項目")) return false;
    }
    if (!take(&c,OBJECT)) return false;
    (void)take(&c,AGAIN);
    (void)review_japanese_evidence(&c);
    bool compare=take_phrase(&c,"比較し直して") || take_phrase(&c,"比較して") ||
                 take_phrase(&c,"比べて") || take_phrase(&c,"見比べて");
    if (!compare && (!difference || !review_japanese_show(&c))) return false;
    (void)take(&c,PLEASE);
    if (compare && !difference && take(&c,COMMA)) {
        if (!review_japanese_difference(&c) || !take(&c,OBJECT)) return false;
        (void)review_japanese_evidence(&c);
        if (!review_japanese_show(&c)) return false;
        (void)take(&c,PLEASE);
    }
    return c.at==c.end;
}

static bool review_english_location(Cursor *c)
{
    return take_word(c,"in") || take_word(c,"across") || take_word(c,"between");
}

static bool automatic_review_english(Cursor c,bool *follow)
{
    bool compare=take_word(&c,"compare") || take_word(&c,"contrast");
    if (!compare) {
        bool question=take_what_is(&c,c.profile.c70_revision>=117u);
        if (!question && !(take_word(&c,"show") || take_word(&c,"explain") ||
                           take_word(&c,"summarize") || take_word(&c,"summarise"))) return false;
    }
    bool again=compare && take(&c,AGAIN);
    if (again && c.at==c.end) { *follow=true; return true; }
    if (compare && take_word(&c,"them")) {
        *follow=true;
        return (again || take(&c,AGAIN)) && c.at==c.end;
    }
    (void)take(&c,DEFINITE);
    Cursor fields=c;
    (void)take_word(&fields,"all");
    if (compare && (take_word(&fields,"fields") || take_word(&fields,"items"))) {
        if (!review_english_location(&fields)) return false;
        c=fields;
        (void)take(&c,DEFINITE);
    } else if (!compare) {
        if (!take_word(&c,"differences") || !review_english_location(&c)) return false;
        (void)take(&c,DEFINITE);
    }
    *follow=take_word(&c,"those") || take_word(&c,"same") || take(&c,LAST);
    (void)take_word(&c,"these");
    (void)(take_word(&c,"two") || take_word(&c,"both"));
    (void)take_word(&c,"attached");
    if (!(take_word(&c,"documents") || take_word(&c,"files") || take_word(&c,"attachments"))) return false;
    (void)take(&c,AGAIN);
    if (take_word(&c,"with") &&
        !(take_word(&c,"evidence") || take_word(&c,"citations") || take_word(&c,"sources"))) return false;
    return c.at==c.end;
}

static bool automatic_field_review(Cursor c,MdSurface *out)
{
    for (size_t i=c.at;i<c.end;++i)
        if (c.tokens[i].kind==QUOTE) return false;
    bool follow;
    if (!automatic_review_japanese(c,&follow) && !automatic_review_english(c,&follow)) return false;
    out->kind=MD_SURFACE_FIELD_REVIEW;
    out->operation="資料項目比較";
    out->after_previous=follow;
    out->amount=0;
    return true;
}

static bool document_field_request(Cursor c, MdSurface *out)
{
    if (c.profile.c70_revision>=54 && automatic_field_review(c,out)) return true;
    Cursor rest=c;
    bool attached=false;
    if (c.profile.c70_revision>=54) {
        Cursor source=rest;
        if (take_attachment_reference(&source,false,false,NULL) && take_phrase(&source,"の")) {
            rest=source;
            attached=true;
        }
    }
    if (!attached) attached=take_phrase(&rest,"添付資料の") || take_phrase(&rest,"二つの資料の") ||
                            take_phrase(&rest,"両資料の");
    bool prior=!attached && (take_phrase(&rest,"その比較で") || take_phrase(&rest,"前の比較で"));
    if (attached || prior) {
        if (rest.at<rest.end && rest.tokens[rest.at].kind==COMMA) ++rest.at;
        (void)take_phrase(&rest,"項目");
        for (size_t i=rest.at+1;i<rest.end;++i) {
            Cursor suffix=rest;suffix.at=i;
            bool match=take_phrase(&suffix,"を比較してください") || take_phrase(&suffix,"を比較して") ||
                       take_phrase(&suffix,"を比べて") || (prior && take_phrase(&suffix,"は"));
            if (match && suffix.at==suffix.end) {
                rest.end=i;out->after_previous=prior;
                return review_field_list(rest,out);
            }
        }
        return false;
    }
    rest=c;
    bool follow=take_specialized_phrase(&rest,"what about");
    if (!follow && !take_word(&rest,"compare")) return false;
    (void)take(&rest,DEFINITE);
    (void)take_word(&rest,"fields");
    if (follow) {
        if (!take_word(&rest,"field")) return false;
        out->after_previous=true;
        return review_field_list(rest,out);
    }
    for (size_t i=rest.at+1;i<rest.end;++i) {
        Cursor suffix=rest;suffix.at=i;
        if (!take_word(&suffix,"in") && !take_word(&suffix,"across") && !take_word(&suffix,"between")) continue;
        (void)take(&suffix,DEFINITE);
        bool last=take_word(&suffix,"those");
        if (!last) (void)take_word(&suffix,"attached");
        (void)take_word(&suffix,"two");
        if (!take_word(&suffix,"documents") || suffix.at!=suffix.end) continue;
        out->after_previous=last;
        rest.end=i;return review_field_list(rest,out);
    }
    return false;
}

static bool json_table_request(const char *text,MdSurfaceSpan raw,bool table_results,MdSurface *request);

static bool specialized_request(Cursor c, MdSurface *out)
{
    (void)trim_request_suffix(&c,NULL);
    (void)take(&c,PLEASE);
    if (c.profile.c70_revision>=124u && c.at<c.end &&
        json_table_request(c.source,(MdSurfaceSpan){c.tokens[c.at].extent.begin,
                           c.tokens[c.end-1u].extent.end},true,out)) return true;
    if (c.profile.c70_revision >= 6 && document_field_request(c,out)) return true;
    if (c.profile.c70_revision >= 4 && typed_model_request(c,out)) return true;
    MdSurface search = *out;
    if (c.profile.c70_revision >= 3 && document_search_request(c,&search)) {
        search.kind = MD_SURFACE_SPECIALIZED;
        *out = search;
        return true;
    }
    static bool (*const requests[])(Cursor,MdSurface *) = {
        json_pointer_request, filtered_table_sum_request, csv_extended_request, specialized_analysis_request,
        specialized_code_request
    };
    for (size_t i = 0; i < sizeof requests/sizeof *requests; ++i) {
        MdSurface candidate = *out;
        if (requests[i](c,&candidate)) {
            candidate.kind = MD_SURFACE_SPECIALIZED;
            *out = candidate;
            return true;
        }
    }
    return false;
}

static bool clause(Cursor c, MdSurface *out)
{
    c = request_body(c);
    if (c.profile.dialogue) {
        MdSurface trial=*out;
        if (dialogue_cancel_request(c,&trial)) {
            trial.kind=MD_SURFACE_DIALOGUE;
            *out=trial;
            return true;
        }
    }
    if (c.profile.c70_revision >= 3 && (web_dialogue_request(c,out) || saved_news_request(c,out) ||
                       article_followup_request(c,out))) return true;
    /* Prefer complete operation and target bindings over broad capability recognition. */
    if ((c.profile.c50_revision >= 65u || c.profile.c70_revision) &&
        explicit_web_source(c,out)) return true;
    if ((c.profile.c50_revision >= 67u || c.profile.c70_revision) &&
        conversion_request(c,out)) return true;
    if (c.profile.c70_revision &&
        ((c.profile.c70_revision >= 4 && exact_reference(c,out)) || exact_calculation(c,out) ||
         save_result_request(c,out) || csv_request(c,out))) return true;
    if (c.profile.c70_revision >= 2 && specialized_request(c,out)) return true;
    if (dialogue_since(&c,30u) && quantity_relation_story(c,out)) return true;
    if (dialogue_since(&c,15u) && quantity_story(c,out)) return true;
    MdSurface trial = *out;
    if (dialogue_since(&c,16u) && (quantity_correction(c,&trial) || quantity_total_followup(c,&trial))) {
        *out = trial;
        return true;
    }
    if (arithmetic(c,&trial)) { *out = trial; return true; }
    if (c.enhanced) {
        trial = *out;
        if (document_request(c,&trial)) { *out = trial; return true; }
    }
    if (c.profile.dialogue) {
        trial = *out;
        if (dialogue_request(c,&trial)) { *out = trial; return true; }
    }
    if (c.profile.chat) {
        trial = *out;
        if (chat_request(c,&trial)) { *out = trial; return true; }
    }
    return relation(c,out);
}

static bool condition_reference_list(Cursor c,MdSurface *out)
{
    MdSurfaceSpan references[MD_CONDITION_REFERENCE_LIMIT];
    size_t count=0u;
    do {
        if (count==MD_CONDITION_REFERENCE_LIMIT || !take_condition_id(&c,&references[count])) return false;
        ++count;
        if (c.at==c.end) break;
        if (!take(&c,AND)) return false;
    } while (c.at<c.end);
    if (!count || c.at!=c.end || (out->condition_exception && count>1u)) return false;
    memcpy(out->condition_references,references,count*sizeof references[0]);
    out->condition_reference_count=count;
    out->condition=references[0];
    return true;
}

static bool qualify(Cursor c, MdSurfaceSpan raw, MdSurface *out)
{
    if (c.at == c.end) return false;
    TokenKind mode = c.tokens[c.at++].kind;
    if (c.enhanced) out->condition_exception = mode == UNLESS;
    if ((mode == IF || (c.enhanced && mode == UNLESS)) && !condition_reference_list(c,out))
        out->unresolved_condition = raw;
    return true;
}

static bool qualified_clause_with(Cursor input,size_t byte_end,MdSurface *out,
                                    bool (*parse)(Cursor,MdSurface *))
{
    MdSurface trial = *out;
    if (parse(input,&trial)) { *out = trial; return true; }
    const Token *tokens = input.tokens;
    if (peek(&input) == IF || peek(&input) == UNLESS) {
        for (size_t i = input.at+2; i+1 < input.end; ++i) {
            if (tokens[i].kind != THEN && tokens[i].kind != GUARD_END && tokens[i].kind != COMMA)
                continue;
            Cursor guard = input, body = input;
            guard.end = i;
            body.at = i+1;
            if (input.enhanced) (void)take(&body,COMMA);
            trial = *out;
            MdSurfaceSpan raw = {tokens[input.at].span.begin,tokens[i].span.begin};
            if (qualify(guard,raw,&trial) && parse(body,&trial)) { *out = trial; return true; }
        }
    } else {
        if (input.enhanced) {
            for (size_t i = input.at+1; i+1 < input.end; ++i) {
                if (tokens[i].kind != GUARD_END) continue;
                Cursor body = input;
                body.at = i+1;
                (void)take(&body,COMMA);
                trial = *out;
                Cursor guard=input;
                guard.end=i;
                if (!condition_reference_list(guard,&trial)) {
                    trial.unresolved_condition = (MdSurfaceSpan){tokens[input.at].extent.begin,
                                                               tokens[i].extent.end};
                }
                if (parse(body,&trial)) { *out = trial; return true; }
            }
        }
        for (size_t i = input.at+1; i < input.end; ++i) {
            if (tokens[i].kind != IF && tokens[i].kind != UNLESS) continue;
            Cursor guard = input, body = input;
            guard.at = i;
            body.end = i;
            if (tokens[input.end-1].kind == STOP || tokens[input.end-1].kind == QUERY) --guard.end;
            trial = *out;
            MdSurfaceSpan raw = {tokens[i].span.begin,byte_end};
            if (qualify(guard,raw,&trial) && parse(body,&trial)) { *out = trial; return true; }
        }
    }
    return false;
}

static bool qualified_clause(Cursor input,size_t byte_end,MdSurface *out)
{
    return qualified_clause_with(input,byte_end,out,clause);
}

bool md_surface_parse(const char *text, size_t bytes, MdSurface *out)
{
    Token tokens[TOKEN_LIMIT];
    size_t count = tokenize(text,bytes,tokens,false,false,false,false,false,false);
    if (!count) return false;
    Cursor input = {.source=text,.tokens=tokens,.end=count};
    MdSurface trial = {0};
    if (!qualified_clause(input,bytes,&trial)) return false;
    *out = trial;
    return true;
}

static const char *temporal_id(const Cursor *c, size_t at)
{
    if (token_is(c,at,"today") || token_is(c,at,"今日")) return "today";
    if (token_is(c,at,"yesterday") || token_is(c,at,"昨日")) return "yesterday";
    if (token_is(c,at,"tomorrow") || token_is(c,at,"明日")) return "tomorrow";
    return "now";
}

static void chat_source(MdSurface *clause, const char *operation, MdSurfaceSpan source, bool source_english)
{
    clause->kind = MD_SURFACE_CHAT;
    clause->operation = operation;
    clause->object_kind = MD_SURFACE_TARGET_TEXT;
    clause->object = source;
    clause->output_locale = source_english ? "en" : "ja";
}

static bool spanned_clause(Cursor c, bool ordered, MdSurface *out)
{
    const Token *tokens = c.tokens;
    MdSurface trial = {0};
    trial.span = (MdSurfaceSpan){tokens[c.at].extent.begin,tokens[c.end-1].extent.end};
    trial.after_previous = ordered;
    if (take(&c,THEN)) trial.after_previous = true;
    else if (!(c.profile.dialogue && peek(&c) == FIRST &&
               (c.at+1 == c.end || token_is(&c,c.at+1,"one") ||
                c.tokens[c.at+1].kind == ORDINAL_END || c.tokens[c.at+1].kind == STOP)) &&
             !take(&c,FIRST)) (void)take(&c,ALSO);
    if (c.at < c.end && (c.tokens[c.at].kind == COMMA)) ++c.at;
    c.implicit_result = trial.after_previous;
    if (c.at == c.end) return false;
    MdSurfaceSpan source = {tokens[c.at].extent.begin,trial.span.end};
    const char *text = c.source+source.begin;
    size_t bytes = source.end-source.begin;
    if (dialogue_since(&c,17u) && japanese_composition_request(c,&trial)) {
        *out = trial;
        return true;
    }
    MdLanguageInteraction interaction = {0};
    bool interactive = dialogue_since(&c,18u) &&
                       md_language_interact(text,bytes,c.profile.language_options,&interaction);
    if (interactive && (interaction.kind == MD_LANGUAGE_INTERACTION_CHECKIN ||
                        interaction.kind == MD_LANGUAGE_INTERACTION_LISTEN)) {
        if (c.profile.normalized_dialogue) {
            trial.dialogue_meaning.kind=MD_SURFACE_MEANING_INTERACTION;
            trial.dialogue_meaning.value.interaction=interaction;
        }
        trial.conversational_followup = interaction.kind == MD_LANGUAGE_INTERACTION_LISTEN;
        chat_source(&trial,interaction.kind == MD_LANGUAGE_INTERACTION_CHECKIN ?
                    "近況照会" : "会話継続",source,interaction.source_english);
        *out = trial;
        return true;
    }
    MdSurface plain = trial;
    if (qualified_clause(c,trial.span.end,&plain)) { *out = plain; return true; }

    if (dialogue_since(&c,15u)) {
        MdLanguageObservation observation;
        bool observed = dialogue_since(&c,18u) ?
                        md_language_observe_dialogue(text,bytes,c.profile.language_options,&observation) :
                        md_language_observe(text,bytes,c.profile.language_options,&observation);
        if (observed) {
            if (c.profile.normalized_dialogue) {
                trial.dialogue_meaning.kind=MD_SURFACE_MEANING_OBSERVATION;
                trial.dialogue_meaning.value.observation=observation;
            }
            chat_source(&trial,"近況共有",source,observation.source_english);
            *out = trial;
            return true;
        }
    }
    if (interactive && interaction.kind == MD_LANGUAGE_INTERACTION_ACTIVITY) {
        if (c.profile.normalized_dialogue) {
            trial.dialogue_meaning.kind=MD_SURFACE_MEANING_INTERACTION;
            trial.dialogue_meaning.value.interaction=interaction;
        }
        chat_source(&trial,"活動共有",source,interaction.source_english);
        *out = trial;
        return true;
    }
    if (peek(&c) == TEMPORAL) {
        trial.temporal = tokens[c.at].span;
        trial.time_kind = temporal_id(&c,c.at++);
        (void)take(&c,COMMA);
    } else {
        size_t tail = c.end;
        if (tail > c.at && (tokens[tail-1].kind == QUERY || tokens[tail-1].kind == STOP)) --tail;
        if (tail == c.at || tokens[tail-1].kind != TEMPORAL) return false;
        trial.temporal = tokens[tail-1].span;
        trial.time_kind = temporal_id(&c,tail-1);
        c.end = tail-1;
    }
    if (c.at == c.end || !qualified_clause(c,trial.span.end,&trial)) return false;
    *out = trial;
    return true;
}

typedef struct {
    size_t left_end, right_begin;
    bool ordered, weak, closes_scope;
} Boundary;

static bool numeric_punctuation(const Cursor *c, size_t at)
{
    const Token *left = &c->tokens[at-1], *mid = &c->tokens[at], *right = &c->tokens[at+1];
    return left->kind == NUMBER && right->kind == NUMBER && left->extent.end == mid->extent.begin &&
           mid->extent.end == right->extent.begin && (token_is(c,at,".") || token_is(c,at,","));
}

static bool clause_boundary(const Cursor *c, size_t at, Boundary *out)
{
    const Token *tokens = c->tokens;
    TokenKind kind = tokens[at].kind;
    if (dialogue_since(c,13u) && kind == THEN &&
        (tokens[at-1].kind == BY || tokens[at-1].kind == DEADLINE) &&
        relative_calendar_at(c,at)) return false;
    size_t right = at+1;
    if (kind == COMMA || kind == STOP) {
        if (numeric_punctuation(c,at)) return false;
    }
    if (dialogue_since(c,17u) && kind == COMMA && token_is(c,right,"and")) ++right;
    if (kind == QUERY && token_is(c,at,"か")) return false;
    bool punctuated = kind == STOP || kind == QUERY;
    bool ordered = kind == THEN;
    bool weak = kind == AND || kind == COMMA;
    if (!punctuated && !ordered && !weak && kind != SEPARATOR && kind != ALSO) return false;
    if (right < c->end && tokens[right].kind == THEN) {
        ordered = true;
        weak = false;
        ++right;
    } else if (right < c->end && tokens[right].kind == ALSO) {
        weak = false;
        ++right;
    }
    if (right < c->end && tokens[right].kind == COMMA && !weak) ++right;
    if (right >= c->end) return false;
    *out = (Boundary){punctuated ? at+1 : at,right,ordered,weak,punctuated || kind == SEPARATOR};
    return true;
}

static bool quoted_sentence_end(const Cursor *c, size_t at)
{
    const Token *token = &c->tokens[at];
    if (token->kind != QUOTE || token->span.begin == token->span.end ||
        (!dialogue_since(c,18u) && token->extent.end == c->tokens[at+1].extent.begin)) return false;
    const char ending = c->source[token->span.end-1];
    if (ending == '.' || ending == '!' || ending == '?') return true;
    size_t bytes = token->span.end-token->span.begin;
    const char *tail = c->source+token->span.end;
    return bytes >= 3u && (!memcmp(tail-3,"。",3u) || !memcmp(tail-3,"！",3u) ||
                          !memcmp(tail-3,"？",3u));
}

static bool draft_style_directive(Cursor *cursor, MdSurface *meta)
{
    Cursor c = *cursor;
    const char *style = NULL;
    if (take_word(&c,"keep") || take_word(&c,"use") || take_word(&c,"make")) {
        bool reference = take(&c,ANAPHOR);
        if (!reference) (void)take(&c,ARTICLE);
        if (take_word(&c,"polite") || take_word(&c,"formal")) style = "丁寧";
        else if (take_word(&c,"concise") || take_word(&c,"brief")) style = "簡潔";
        else if (take_word(&c,"plain") || take_word(&c,"simple")) style = "平易";
        if (!reference && !take_word(&c,"tone") && !take_word(&c,"style")) return false;
    } else if (peek(&c) == MOD_STYLE && (unsigned char)c.source[c.tokens[c.at].span.begin] >= 0x80u) {
        style = c.tokens[c.at++].value;
        (void)take_phrase(&c,"してください");
    } else if (take_phrase(&c,"丁寧な")) {
        if ((!take_phrase(&c,"文体") && !take_phrase(&c,"口調")) || !take_phrase(&c,"にして"))
            return false;
        style = "丁寧";
    }
    if (!style || !set_modifier(&meta->style,style)) return false;
    *cursor = c;
    return true;
}

static bool draft_prohibition_directive(Cursor *cursor, MdSurface *meta)
{
    Cursor c = *cursor, literal = c;
    if (take_word(&c,"avoid") || take_word(&c,"omit") ||
        ((take(&c,NOWANT) || (take(&c,DO) && take(&c,NOT))) && take_word(&c,"use"))) {
        (void)take(&c,DEFINITE);
        bool named = take_word(&c,"word") || take_word(&c,"term") || take_word(&c,"phrase");
        if (peek(&c) != QUOTE && (!named || peek(&c) != NAME)) return false;
        literal.at = c.at++;
        literal.end = c.at;
        meta->draft_literal_word = peek(&literal) != QUOTE;
    } else {
        c = literal;
        bool quoted = take(&c,QUOTE);
        if (!quoted) {
            /* Only text explicitly introduced as a lexical item is a literal prohibition. */
            while (peek(&c) == NAME) ++c.at;
            if (c.at == literal.at) return false;
        }
        literal.end = c.at;
        bool named = take_phrase(&c,"という言葉") || take_phrase(&c,"という表現") ||
                     take_phrase(&c,"という語");
        if (!quoted && !named) return false;
        if ((!take(&c,OBJECT) && !take(&c,TOPIC)) ||
            (!take_phrase(&c,"使わないで") && !take_phrase(&c,"使用しないで"))) return false;
        meta->draft_literal_word = !quoted;
    }
    if (!set_role(meta,ROLE_PROHIBITION,true,literal)) return false;
    *cursor = c;
    return true;
}

static bool draft_metadata(Cursor c, MdSurface *meta)
{
    while (c.at < c.end && c.tokens[c.end-1].kind == STOP) --c.end;
    if (c.at < c.end && c.tokens[c.end-1].kind == PLEASE) --c.end;
    (void)take(&c,PLEASE);
    if (!draft_style_directive(&c,meta) && !draft_prohibition_directive(&c,meta)) return false;
    while (take(&c,AND) || take(&c,COMMA)) {
        if (!draft_style_directive(&c,meta) && !draft_prohibition_directive(&c,meta)) return false;
    }
    return c.at == c.end;
}

static void attach_draft_metadata(Cursor *tail, MdSurface *draft, Boundary *continuation)
{
    while (tail->at < tail->end && !continuation->ordered) {
        Cursor segment = *tail;
        Boundary boundary = {0};
        size_t next = tail->end;
        size_t i = tail->at+1;
        for (; i <= tail->end; ++i) {
            if (i < tail->end && (i+1 == tail->end || !clause_boundary(tail,i,&boundary))) continue;
            segment.end = i == tail->end ? i : boundary.left_end;
            MdSurface meta = {0};
            if (!draft_metadata(segment,&meta)) continue;
            if (i < tail->end) {
                next = boundary.right_begin;
                *continuation = boundary;
            }
            MdSurfaceSpan span = {tail->tokens[tail->at].extent.begin,tail->tokens[segment.end-1].extent.end};
            if ((meta.style && !set_modifier(&draft->style,meta.style)) ||
                (meta.prohibition.end && draft->prohibition.end)) draft->unresolved_condition = span;
            else if (meta.prohibition.end) {
                draft->prohibition = meta.prohibition;
                draft->draft_literal_word = meta.draft_literal_word;
            }
            if (!draft->draft_meta.end) draft->draft_meta.begin = span.begin;
            draft->draft_meta.end = span.end;
            draft->span.end = span.end;
            break;
        }
        if (i > tail->end) break;
        tail->at = next;
    }
}

static MdSurface unresolved(Cursor c, bool ordered)
{
    MdSurface result = {0};
    result.span = (MdSurfaceSpan){c.tokens[c.at].extent.begin,c.tokens[c.end-1].extent.end};
    result.after_previous = ordered;
    return result;
}

static bool unresolved_english_scope(Cursor *q)
{
    if (!take_word(q,"in") && !take_word(q,"at") &&
        !take_word(q,"after") && !take_word(q,"before")) return false;
    if (!take(q,DEFINITE) && !take(q,ARTICLE)) (void)take(q,ANAPHOR);
    MdSurfaceSpan scope;
    if (quantity_scope_name(q,&scope)) return true;
    size_t first = q->at;
    for (size_t i = 0; i < 3u && !english_count_question_predicate(q) && english_scope_word(q,&scope); ++i) {}
    return q->at != first;
}

static bool unresolved_english_inclusion(Cursor *q)
{
    (void)take(q,COMMA);
    if (!take_word(q,"including")) return true;
    if (take_word(q,"them")) return true;
    (void)take(q,DEFINITE);
    MdSurfaceSpan property, item;
    if (!english_count_head(q,&property)) return false;
    (void)english_count_head(q,&item);
    return true;
}

static bool english_count_scope(Cursor *q, bool allow_time)
{
    Cursor trial = *q;
    bool place = take_word(&trial,"in") || take_word(&trial,"on") || take_word(&trial,"at");
    if (!place && (!allow_time || (!take_word(&trial,"after") && !take_word(&trial,"before")))) return false;
    (void)take(&trial,ANAPHOR);
    MdSurfaceSpan scope;
    if (!english_scope(&trial,&scope,true)) return false;
    *q = trial;
    return true;
}

static void extend_english_count_head(Cursor *q, MdSurfaceSpan *target)
{
    Cursor trial = *q;
    for (size_t i = 0; i < 2u && !english_count_question_predicate(&trial); ++i) {
        if (token_is(&trial,trial.at,"in")) break;
        MdSurfaceSpan word;
        if (!english_scope_word(&trial,&word)) break;
        Cursor following = trial;
        (void)english_count_scope(&following,true);
        if (english_count_question_predicate(&following) && quantity_noun(q->source,word,true)) {
            *q = trial;
            target->end = word.end;
            break;
        }
    }
}

static bool plain_english_count_question(Cursor q, bool existential)
{
    bool timed = existential && take(&q,TEMPORAL);
    if (!english_count_scope(&q,existential) && !existential) return false;
    if (!timed) (void)take(&q,TEMPORAL);
    return q.at == q.end;
}

static MdSurfaceQuantityGoal unresolved_english_goal(Cursor q)
{
    MdSurfaceSpan target = {0};
    if (!english_count_question_head(&q,&target)) return MD_SURFACE_QUANTITY_GOAL_NONE;
    if (dialogue_since(&q,33u) && target.end) extend_english_count_head(&q,&target);
    Cursor scoped = q;
    if (target.end && unresolved_english_scope(&scoped) && english_count_question_predicate(&scoped))
        q = scoped;
    bool copula = take_word(&q,"are") || take_word(&q,"were");
    MdSurfaceQuantityGoal goal = MD_SURFACE_QUANTITY_GOAL_REMAINDER;
    if (!english_remainder_form(&q,copula)) {
        bool negative = copula ? take_word(&q,"not") :
                        (take_word(&q,"aren't") || take_word(&q,"weren't"));
        if (negative) {
            MdSurfaceSpan property;
            if (!english_count_head(&q,&property)) return MD_SURFACE_QUANTITY_GOAL_NONE;
        } else {
            bool existential = copula && take_word(&q,"there");
            Cursor explicit_total = q;
            if ((copula && !existential) || !english_total_marker(&explicit_total) ||
                !unresolved_english_inclusion(&explicit_total)) {
                if (dialogue_since(&q,33u) && target.end && copula && plain_english_count_question(q,existential))
                    return MD_SURFACE_QUANTITY_GOAL_TOTAL;
                return MD_SURFACE_QUANTITY_GOAL_NONE;
            }
            q = explicit_total;
            goal = MD_SURFACE_QUANTITY_GOAL_TOTAL;
        }
    }
    (void)take_word(&q,"there");
    (void)unresolved_english_scope(&q);
    (void)take(&q,TEMPORAL);
    return q.at == q.end ? goal : MD_SURFACE_QUANTITY_GOAL_NONE;
}

static bool unresolved_japanese_property(Cursor *q)
{
    const char *const endings[] = {"以外の","ではない","じゃない","くない"};
    for (size_t i = q->at+1u; i < q->end; ++i) {
        TokenKind category = q->tokens[i-1u].kind;
        if (category != NAME && category != UNIT) break;
        MdSurfaceSpan property = {q->tokens[q->at].extent.begin,q->tokens[i-1u].extent.end};
        for (size_t j = 0; j < sizeof endings/sizeof *endings; ++j)
            if (take_quantity_property(q,property,endings[j])) return true;
    }
    return false;
}

static bool plain_japanese_count_question(Cursor q)
{
    MdSurfaceSpan name;
    if (!japanese_counted_subject(&q,&name) ||
        (!japanese_counter_question(&q) && !take_word(&q,"いくつ") && !take_word(&q,"幾つ"))) return false;
    return japanese_count_question_end(q,true);
}

static MdSurfaceQuantityGoal unresolved_japanese_goal(Cursor q)
{
    MdSurfaceSpan scope, name;
    Cursor local = q;
    if (dialogue_since(&q,33u) && !take_word(&local,"この")) (void)take_word(&local,"その");
    if (japanese_scope(&local,"に",&scope) || japanese_quantity_nominal(&local,"に",&scope)) {
        if (dialogue_since(&q,33u)) {
            (void)take(&local,TOPIC);
            (void)take(&local,COMMA);
        }
        q = local;
    }
    MdSurfaceQuantityGoal goal = japanese_quantity_goal_prefix(&q);
    if (goal == MD_SURFACE_QUANTITY_GOAL_NONE) {
        if (unresolved_japanese_property(&q))
            goal = MD_SURFACE_QUANTITY_GOAL_REMAINDER;
        else {
            if (dialogue_since(&q,33u) && plain_japanese_count_question(q)) return MD_SURFACE_QUANTITY_GOAL_TOTAL;
            static const char *const remaining[] = {"残っています","残っている","残りました","残る"};
            if (!japanese_quantity_nominal(&q,"は",&name) || !japanese_count_question_unit(&q) ||
                !quantity_word_one_of(&q,remaining,sizeof remaining/sizeof *remaining,true))
                return MD_SURFACE_QUANTITY_GOAL_NONE;
            (void)take_word(&q,"か");
            return q.at == q.end ? MD_SURFACE_QUANTITY_GOAL_REMAINDER : MD_SURFACE_QUANTITY_GOAL_NONE;
        }
    }
    (void)take(&q,COMMA);
    if (take_phrase(&q,"の") || (peek(&q) != TOPIC && peek(&q) != WHAT)) {
        if (!japanese_quantity_nominal(&q,"は",&name)) return MD_SURFACE_QUANTITY_GOAL_NONE;
    } else (void)take(&q,TOPIC);
    return japanese_count_question_unit(&q) && q.at == q.end ? goal : MD_SURFACE_QUANTITY_GOAL_NONE;
}

static MdSurfaceQuantityGoal unresolved_count_calculation(Cursor c)
{
    c.quantity_shape = true;
    c.implicit_result = false;
    MdSurface shape = {0};
    if (!arithmetic(c,&shape) || shape.negative_request || (!shape.left.unit.end && !shape.right.unit.end))
        return MD_SURFACE_QUANTITY_GOAL_NONE;
    if (!strcmp(shape.operation,"加算")) return MD_SURFACE_QUANTITY_GOAL_TOTAL;
    if (!strcmp(shape.operation,"減算")) return MD_SURFACE_QUANTITY_GOAL_REMAINDER;
    return MD_SURFACE_QUANTITY_GOAL_NONE;
}

static bool quantity_goal_premises(Cursor c)
{
    for (size_t i = c.at; i < c.end; ++i) {
        TokenKind token = c.tokens[i].kind;
        if ((token == QUERY && !token_is(&c,i,"か")) || token == SEPARATOR) return false;
        if (token != STOP || (i > c.at && i+1u < c.end && numeric_punctuation(&c,i))) continue;
        Cursor premise = c;
        premise.end = i+1u;
        if (!contains_quantity_group(premise)) return false;
        MdSurface existing;
        if (spanned_clause(premise,false,&existing) &&
            (existing.kind != MD_SURFACE_CHAT ||
             (strcmp(existing.operation,"活動共有") && strcmp(existing.operation,"近況共有")))) return false;
        c.at = i+1u;
    }
    return c.at == c.end;
}

/* Both operands are literal spans. Knowledge lookup decides whether the
   scope and the counted property identify a supported quantitative fact. */
static bool english_scoped_count(Cursor q, MdSurfaceSpan *property, MdSurfaceSpan *topic)
{
    if (!english_count_question_head(&q,property) || !property->end) return false;
    MdSurfaceSpan word;
    while (english_scope_word(&q,&word)) property->end = word.end;
    if (!take_word(&q,"are") && !take_word(&q,"is")) return false;
    (void)take_word(&q,"there");
    if (!take_word(&q,"in")) return false;
    if (!take(&q,ARTICLE)) (void)take(&q,DEFINITE);
    size_t first = q.at;
    (void)(take_word(&q,"1") || take_word(&q,"one"));
    size_t nominal = q.at;
    while (english_scope_word(&q,&word)) {}
    if (q.at != q.end || q.at == nominal) return false;
    *topic = (MdSurfaceSpan){q.tokens[first].extent.begin,q.tokens[q.at-1u].extent.end};
    return true;
}

static bool count_literal(Cursor q, MdSurfaceSpan *span)
{
    if (q.at == q.end) return false;
    for (size_t i = q.at; i < q.end; ++i) {
        MdSurfaceSpan word = q.tokens[i].extent;
        size_t at = word.begin;
        while (at < word.end) {
            uint32_t ch = rune(q.source,&at);
            if (!name_character(ch) && !(ch >= 0xff10u && ch <= 0xff19u)) return false;
        }
    }
    *span = (MdSurfaceSpan){q.tokens[q.at].extent.begin,q.tokens[q.end-1u].extent.end};
    return true;
}

static bool japanese_scoped_count(Cursor q, MdSurfaceSpan *property, MdSurfaceSpan *topic)
{
    size_t split = q.at;
    while (split < q.end && !token_is(&q,split,"は")) ++split;
    if (split == q.end) return false;
    Cursor subject = q;
    subject.end = split;
    if (subject.end > subject.at && token_is(&subject,subject.end-1u,"に")) --subject.end;
    if (!count_literal(subject,topic)) return false;
    q.at = split+1u;
    (void)take(&q,COMMA);
    if (!take_word(&q,"何")) return false;
    if (q.end > q.at && token_is(&q,q.end-1u,"か")) --q.end;
    for (size_t i = q.at+1u; i < q.end; ++i) {
        Cursor predicate = q;
        predicate.at = i;
        if ((take_phrase(&predicate,"です") || take_phrase(&predicate,"あります")) &&
            predicate.at == predicate.end) {
            q.end = i;
            break;
        }
    }
    return count_literal(q,property);
}

static bool unresolved_quantity_request(Cursor input, bool ordered, MdSurface *out)
{
    Cursor question = input;
    while (question.at < question.end &&
           (question.tokens[question.end-1u].kind == QUERY || question.tokens[question.end-1u].kind == STOP))
        --question.end;
    if (question.at == question.end) return false;
    for (size_t i = question.end; i > question.at; --i) {
        if (question.tokens[i-1u].kind == STOP &&
            !(i-1u > question.at && i < question.end && numeric_punctuation(&question,i-1u))) {
            question.at = i;
            break;
        }
    }
    Cursor facts = input;
    facts.end = question.at;
    bool has_premise = facts.at < facts.end;
    size_t first = question.at;
    if (take(&question,THEN)) (void)take(&question,COMMA);
    if (question.at == question.end) return false;
    bool en = (unsigned char)question.source[question.tokens[question.at].extent.begin] < 0x80u;
    MdSurfaceSpan property = {0}, topic = {0};
    bool scoped_count = dialogue_since(&input,34u) && !has_premise &&
        (english_scoped_count(question,&property,&topic) || japanese_scoped_count(question,&property,&topic));
    MdSurfaceQuantityGoal goal = scoped_count ? MD_SURFACE_QUANTITY_GOAL_TOTAL :
        en ? unresolved_english_goal(question) : unresolved_japanese_goal(question);
    if (goal == MD_SURFACE_QUANTITY_GOAL_NONE) {
        question.end = input.end;
        if (has_premise) {
            MdSurface followup = {0};
            if (quantity_total_followup(question,&followup)) goal = MD_SURFACE_QUANTITY_GOAL_TOTAL;
        } else goal = unresolved_count_calculation(question);
    }
    if (goal == MD_SURFACE_QUANTITY_GOAL_NONE || (has_premise && !quantity_goal_premises(facts))) return false;
    *out = unresolved(input,ordered);
    out->unresolved_quantity_goal = goal;
    if (scoped_count) {
        out->quantity_property = property;
        out->quantity_topic = topic;
    }
    out->unresolved_quantity_span = (MdSurfaceSpan){input.tokens[first].extent.begin,out->span.end};
    return true;
}

static bool partition_clause(Cursor input, bool ordered, MdSurface *out)
{
    bool recognized = spanned_clause(input,ordered,out);
    if (!dialogue_since(&input,31u)) return recognized;
    if (recognized && (out->kind != MD_SURFACE_RELATION &&
        (out->kind != MD_SURFACE_CHAT || (strcmp(out->operation,"説明") &&
         strcmp(out->operation,"定義") && strcmp(out->operation,"仕組み"))))) return true;
    return unresolved_quantity_request(input,ordered,out) || recognized;
}

static bool clause_has_guard(Cursor c)
{
    for (size_t i = c.at; i < c.end; ++i) {
        TokenKind kind = c.tokens[i].kind;
        if (kind == IF || kind == UNLESS || kind == GUARD_END) return true;
    }
    return false;
}

static bool latest_target(MdSurfaceTargetKind kind)
{
    return kind == MD_SURFACE_TARGET_LATEST_JUDGMENT || kind == MD_SURFACE_TARGET_LATEST_DOCUMENT;
}

static bool confirmation_reply(const MdSurface *clause)
{
    return clause->kind == MD_SURFACE_DIALOGUE && !strcmp(clause->operation,"確認回答");
}

static bool independent_follower(const MdSurface *clause)
{
    return clause->kind != MD_SURFACE_NONE && !clause->conversational_followup &&
           !(confirmation_reply(clause) && !clause->question.end) &&
           !clause->referenced_operation && !latest_target(clause->object_kind) &&
           !latest_target(clause->comparison_kind) &&
           clause->document_reference != MD_SURFACE_REFERENCE_LATEST &&
           clause->left.reference_kind != MD_SURFACE_REFERENCE_LATEST &&
           clause->right.reference_kind != MD_SURFACE_REFERENCE_LATEST;
}

static bool unbound_locale_fragment(Cursor source, const MdSurface *clause)
{
    (void)take(&source,PLEASE);
    return (peek(&source) == MOD_IN || peek(&source) == MOD_LANGUAGE) &&
           clause->kind == MD_SURFACE_CHAT && clause->output_locale &&
           !clause->object.end && !strcmp(clause->operation,"再表示");
}

typedef enum { QUANTITY_SCOPE_CLEAR, QUANTITY_SCOPE_UNBOUND_LIST, QUANTITY_SCOPE_UNBOUND_TOTAL } QuantityScope;

static bool unbound_quantity_follower(QuantityScope scope, const MdSurface *clause)
{
    return (scope == QUANTITY_SCOPE_UNBOUND_LIST && clause->quantity_story) ||
           (scope != QUANTITY_SCOPE_CLEAR && clause->referenced_operation &&
            !strcmp(clause->referenced_operation,"数量合計"));
}

typedef struct {
    size_t clauses, known, typed, typed_coverage, detail, coverage, source_coverage, semantic_evidence;
    bool complete_typed;
} SurfaceCandidate;

typedef struct {
    size_t count;
    MdSurfaceInterpretation items[MD_SURFACE_INTERPRETATIONS];
    bool truncated;
} SurfaceTies;

typedef struct {
    MdSurfaceInterpretation best;
    SurfaceCandidate best_shape;
    SurfaceTies ties;
    bool found, candidate_search_truncated;
} SurfaceSelection;

static void surface_consider_candidate(const MdSurfaceDocument *candidate,size_t bytes,
                                       SurfaceSelection *selection,
                                       const MdSurfaceProfile *profile);
static bool surface_selection_finish(MdSurfaceDocument *out,const SurfaceSelection *selection);

static bool partition(Cursor c, bool ordered, bool known, bool allow_unknown,
                      QuantityScope quantity_scope, MdSurfaceDocument *out, size_t *budget,
                      size_t source_bytes);

static bool partition_compound_clauses(Cursor c, bool ordered, QuantityScope quantity_scope,
                                       const MdSurface *whole, MdSurfaceDocument *out,
                                       size_t *budget,size_t source_bytes)
{
    if (!c.profile.compound_clause_candidates || !whole || !out || !budget ||
        out->count>=MD_SURFACE_CLAUSES) return false;
    size_t base=out->count;
    bool rank_candidates=c.profile.unresolved_candidate_ties;
    SurfaceSelection *selection=rank_candidates ? calloc(1,sizeof *selection) : NULL;
    if (rank_candidates && !selection) {
        out->ambiguous=true;
        out->interpretations_truncated=true;
        return true;
    }
    if (rank_candidates) {
        MdSurfaceDocument direct=*out;
        direct.clauses[direct.count++]=*whole;
        surface_consider_candidate(&direct,source_bytes,selection,&c.profile);
        if (!*budget && c.end>c.at+2u) {
            selection->candidate_search_truncated=true;
            bool selected=surface_selection_finish(out,selection);
            free(selection);
            return selected;
        }
    } else if (!*budget) return false;
    for (size_t i=c.at+1u;i+1u<c.end;++i) {
        if (rank_candidates && !*budget) {
            selection->candidate_search_truncated=true;
            break;
        }
        Boundary boundary;
        if (!clause_boundary(&c,i,&boundary)) continue;
        Cursor left=c,right=c;
        left.end=boundary.left_end;
        right.at=boundary.right_begin;
        if (right.at>=right.end) continue;
        size_t split_begin=c.tokens[right.at].extent.begin;
        if (whole->object_kind==MD_SURFACE_TARGET_TEXT && whole->object.begin<split_begin &&
            split_begin<whole->object.end) {
            size_t source_token=c.at;
            while (source_token<c.end && c.tokens[source_token].extent.end<=whole->object.begin)
                ++source_token;
            bool explicit_body=source_token>c.at &&
                (token_is(&c,source_token-1u,":") || token_is(&c,source_token-1u,"："));
            if (explicit_body) continue;
        }
        MdSurface first={0};
        if (!partition_clause(left,ordered,&first) || first.kind==MD_SURFACE_NONE ||
            unbound_quantity_follower(quantity_scope,&first)) continue;
        if (!boundary.closes_scope && (first.negative_request || first.condition.end ||
            first.unresolved_condition.end || first.temporal.end)) continue;
        MdSurfaceDocument candidate=*out;
        candidate.clauses[candidate.count++]=first;
        QuantityScope next_scope=quantity_scope;
        if (dialogue_since(&c,21u) && first.quantity_story)
            next_scope=QUANTITY_SCOPE_CLEAR;
        if (!partition(right,boundary.ordered,true,!boundary.weak,next_scope,&candidate,budget,source_bytes) ||
            (!candidate.ambiguous && candidate.count<base+2u)) continue;
        if (candidate.ambiguous) {
            if (rank_candidates) surface_consider_candidate(&candidate,source_bytes,selection,&c.profile);
            continue;
        }
        bool complete=true;
        for (size_t j=base;j<candidate.count;++j)
            if (candidate.clauses[j].kind==MD_SURFACE_NONE ||
                candidate.clauses[j].span.begin>=candidate.clauses[j].span.end) {
                complete=false;
                break;
            }
        if (!complete) continue;
        if (rank_candidates) {
            surface_consider_candidate(&candidate,source_bytes,selection,&c.profile);
            continue;
        }
        *out=candidate;
        return true;
    }
    if (rank_candidates) {
        bool selected=surface_selection_finish(out,selection);
        free(selection);
        return selected;
    }
    return false;
}

static bool partition(Cursor c, bool ordered, bool known, bool allow_unknown,
                      QuantityScope quantity_scope, MdSurfaceDocument *out, size_t *budget,
                      size_t source_bytes)
{
    if (!*budget || out->count == MD_SURFACE_CLAUSES) return false;
    --*budget;
    MdSurface part;
    size_t used = out->count;
    if (partition_clause(c,ordered,&part) && !unbound_quantity_follower(quantity_scope,&part)) {
        if (c.profile.compound_clause_candidates) {
            MdSurfaceDocument compound=*out;
            if (partition_compound_clauses(c,ordered,quantity_scope,&part,&compound,budget,source_bytes)) {
                *out=compound;
                return true;
            }
        }
        out->clauses[out->count++] = part;
        return true;
    }
    /* An earlier boundary may leave a fragment even though a later boundary
       preserves an entire recognized request with the same independent tail. */
    for (int attempt = 0; attempt < (dialogue_since(&c,16u) ? 2 : 1); ++attempt) {
        for (size_t i = c.at+1; i+1 < c.end; ++i) {
            Boundary boundary;
            bool quoted_boundary = false;
            if (!clause_boundary(&c,i,&boundary)) {
                if (!dialogue_since(&c,17u) || !quoted_sentence_end(&c,i)) continue;
                quoted_boundary = true;
                boundary = (Boundary){i+1,i+1,false,true,false};
            }
            Cursor left = c, right = c;
            left.end = boundary.left_end;
            right.at = boundary.right_begin;
            bool recognized = partition_clause(left,ordered,&part) &&
                              !unbound_quantity_follower(quantity_scope,&part);
            bool draft = recognized && part.kind == MD_SURFACE_CHAT && !strcmp(part.operation,"起草");
            bool inferred_boundary = quoted_boundary && !draft;
            if (inferred_boundary && (!dialogue_since(&c,18u) || clause_has_guard(left))) continue;
            if (dialogue_since(&c,16u) && recognized != (attempt == 0)) continue;
            bool closed_sentence = dialogue_since(&c,18u) &&
                                   (c.tokens[i].kind == STOP || c.tokens[i].kind == QUERY);
            if (!recognized && ((!inferred_boundary && boundary.weak) || !allow_unknown ||
                (!closed_sentence && (peek(&c) == IF || peek(&c) == UNLESS)))) continue;
            if (dialogue_since(&c,18u) && boundary.weak && recognized && confirmation_reply(&part)) {
                Cursor next_value = right;
                (void)take(&next_value,COMMA);
                /* A weak connector between quoted values may join two
                   candidates for the same answer. Keep their common scope. */
                if (c.tokens[left.end-1].kind == QUOTE && peek(&next_value) == QUOTE) continue;
            }
            /* A coordinated phrase can remain inside a guard's scope. Treat a
               separately punctuated sentence as independent and leave other
               ambiguous scope unresolved instead of dropping its constraint. */
            if (recognized && !boundary.closes_scope && (part.negative_request || part.condition.end ||
                part.unresolved_condition.end || part.temporal.end)) continue;
            if (dialogue_since(&c,17u) && draft) attach_draft_metadata(&right,&part,&boundary);
            out->clauses[used] = recognized ? part : unresolved(left,ordered);
            out->count = used+1;
            if (right.at == right.end) return true;
            bool detailed = dialogue_since(&c,20u) && boundary.weak && recognized && part.style &&
                            !strcmp(part.style,"詳細");
            QuantityScope next_scope = quantity_scope;
            if (dialogue_since(&c,21u)) {
                /* A separate complete list establishes its own evidence after a sentence boundary. */
                if (recognized && part.quantity_story) next_scope = QUANTITY_SCOPE_CLEAR;
                else if (!recognized && contains_quantity_group(left)) next_scope = QUANTITY_SCOPE_UNBOUND_LIST;
                if (boundary.closes_scope && next_scope == QUANTITY_SCOPE_UNBOUND_LIST)
                    next_scope = QUANTITY_SCOPE_UNBOUND_TOTAL;
            }
            if (partition(right,boundary.ordered,known || recognized,!boundary.weak,next_scope,out,budget,source_bytes) &&
                (!inferred_boundary || independent_follower(&out->clauses[used+1])) &&
                (!detailed || !unbound_locale_fragment(right,&out->clauses[used+1])))
                return true;
            out->count = used;
        }
    }
    if (!allow_unknown || !known) return false;
    out->clauses[out->count++] = unresolved(c,ordered);
    return true;
}

static bool marked_list(Cursor input,size_t bytes,MdSurfaceDocument *out);

static bool compound_save_modifier(Cursor tail)
{
    return (take_specialized_phrase(&tail,"save all results") ||
            take_specialized_phrase(&tail,"save the combined result") ||
            take_phrase(&tail,"結果をまとめて保存して")) && tail.at==tail.end;
}

static bool chat_action_start(Cursor c)
{
    c=request_body(c);
    return peek(&c)==CHAT_ACTION;
}

static bool parse_chat_clause(Cursor c, MdSurface *out)
{
    if (c.at==c.end) return false;
    MdSurface clause={0};
    if (!chat_request(c,&clause) || clause.kind!=MD_SURFACE_CHAT) return false;
    clause.span=(MdSurfaceSpan){c.tokens[c.at].extent.begin,c.tokens[c.end-1u].extent.end};
    *out=clause;
    return true;
}

static bool parse_leading_chat_clause(Cursor c, MdSurface *out)
{
    if (c.profile.c70_revision<153u) return parse_chat_clause(c,out);
    MdSurface candidate={0};
    if (!clause(c,&candidate)) return false;
    candidate.span=(MdSurfaceSpan){c.tokens[c.at].extent.begin,c.tokens[c.end-1u].extent.end};
    *out=candidate;
    return true;
}

static bool following_source_marker(Cursor c, MdSurfaceSpan target)
{
    size_t at=c.at;
    while (at<c.end && c.tokens[at].extent.end<=target.begin) ++at;
    size_t end=at;
    while (end<c.end && c.tokens[end].extent.begin<target.end) ++end;
    if (at==end) return false;
    Cursor marker=c;
    marker.at=at;
    marker.end=end;
    return following_text_target(marker);
}

static bool leading_following_source(Cursor c,size_t bytes,MdSurfaceDocument *out)
{
    for (size_t i=c.at+1u;i+1u<c.end;++i) {
        Boundary boundary;
        if (!clause_boundary(&c,i,&boundary) || boundary.right_begin>=c.end) continue;
        Cursor directive=c, source=c;
        directive.end=boundary.left_end;
        source.at=boundary.right_begin;
        MdSurface clause={0};
        if (!parse_chat_clause(directive,&clause) ||
            !md_surface_chat_source_operation(clause.operation,&c.profile) ||
            clause.object_kind!=MD_SURFACE_TARGET_TEXT ||
            !following_source_marker(directive,clause.object)) continue;
        clause.object=(MdSurfaceSpan){c.tokens[source.at].extent.begin,c.tokens[c.end-1u].extent.end};
        clause.object_kind=MD_SURFACE_TARGET_TEXT;
        clause.referenced_operation=NULL;
        clause.span=(MdSurfaceSpan){c.tokens[c.at].extent.begin,bytes};
        *out=(MdSurfaceDocument){.count=1,.clauses={clause}};
        return true;
    }
    return false;
}

static bool leading_chat_action(Cursor c,size_t bytes,MdSurfaceDocument *out)
{
    if (!chat_action_start(c)) return false;
    if (c.profile.c70_revision<68u) {
        MdSurface clause={.span={0,bytes}};
        if (!chat_request(c,&clause) || clause.kind!=MD_SURFACE_CHAT) return false;
        *out=(MdSurfaceDocument){.count=1,.clauses={clause}};
        return true;
    }
    MdSurfaceDocument sequence={0};
    Cursor current=c;
    bool split=false;
    bool complete=false;
    while (sequence.count<MD_SURFACE_CLAUSES) {
        bool found=false;
        for (size_t i=current.at+1u; i+1u<current.end; ++i) {
            Boundary boundary;
            if (!clause_boundary(&current,i,&boundary)) continue;
            Cursor right=current;
            right.at=boundary.right_begin;
            if (!chat_action_start(right)) continue;
            Cursor left=current;
            left.end=boundary.left_end;
            MdSurface clause;
            if (!parse_leading_chat_clause(left,&clause)) continue;
            sequence.clauses[sequence.count++]=clause;
            current=right;
            split=true;
            found=true;
            break;
        }
        if (found) continue;
        MdSurface clause;
        if (!parse_leading_chat_clause(current,&clause)) return false;
        if (split) clause.after_previous=true;
        sequence.clauses[sequence.count++]=clause;
        complete=true;
        break;
    }
    if (!complete) return false;
    if (!split) sequence.clauses[0].span=(MdSurfaceSpan){0,bytes};
    *out=sequence;
    return true;
}

static bool explicit_rule_clause(Cursor c,MdSurface *out);
static bool dialogue_event_surface(const char *text,size_t bytes,const MdLanguageOptions *options,
                                   MdSurfaceDocument *out);

static bool prefer_dialogue_event(const MdSurfaceProfile *profile,const char *text,size_t bytes,
                                  const MdSurfaceDocument *parsed,MdSurfaceDocument *out)
{
    if (!profile->activity_events) return false;
    if (parsed && parsed->ambiguous) return false;
    bool activity_share=parsed && parsed->count==1u &&
        parsed->clauses[0].kind==MD_SURFACE_CHAT && parsed->clauses[0].operation &&
        !strcmp(parsed->clauses[0].operation,"活動共有");
    if (parsed && parsed->count && !activity_share) return false;
    return dialogue_event_surface(text,bytes,profile->language_options,out);
}

static MdSurfaceSpan trimmed_source_span(const char *text,size_t begin,size_t end)
{
    while (begin<end) {
        size_t next=begin;
        if (!surface_space(rune(text,&next))) break;
        begin=next;
    }
    size_t last=begin,at=begin;
    while (at<end) {
        size_t next=at;
        uint32_t c=rune(text,&next);
        if (!surface_space(c)) last=next;
        at=next;
    }
    return (MdSurfaceSpan){begin,last};
}

static Token raw_source_token(const char *text,size_t bytes,MdSurfaceSpan source)
{
    size_t at=source.begin;
    uint32_t close=closing_quote(rune(text,&at));
    if (close) {
        MdSurfaceSpan content;
        size_t quote_end=at;
        if (read_quote(text,bytes,&quote_end,close,QUOTE_FLAT,&content) &&
            trimmed_source_span(text,quote_end,source.end).begin==source.end)
            return (Token){QUOTE,content,{source.begin,quote_end},NULL};
    }
    return (Token){UNKNOWN,source,source,NULL};
}

static bool parse_tokenized_document(const char *text,size_t bytes,MdSurfaceProfile profile,
                                     Cursor input,MdSurfaceDocument *out)
{
    bool multiline=memchr(text,'\n',bytes)!=NULL;
    if (profile.c70_revision>=125u && !multiline) {
        MdSurface rule={.span={0,bytes}};
        if (qualified_clause_with(input,bytes,&rule,explicit_rule_clause)) {
            *out=(MdSurfaceDocument){.count=1,.clauses={rule}};
            return true;
        }
    }
    if (profile.c70_revision>=140u && leading_following_source(input,bytes,out)) return true;
    MdSurfaceDocument result = {0};
    size_t budget = 384;
    if (partition(input,false,false,true,QUANTITY_SCOPE_CLEAR,&result,&budget,bytes)) {
        if (prefer_dialogue_event(&profile,text,bytes,&result,out)) return true;
        *out = result;
        return true;
    }
    if (leading_chat_action(input,bytes,out)) return true;
    return prefer_dialogue_event(&profile,text,bytes,NULL,out);
}

static bool parse_raw_chat_source(const char *text,size_t bytes,MdSurfaceProfile profile,
                                  Token *tokens,size_t token_limit,size_t storage_capacity,
                                  MdSurfaceDocument *out)
{
    bool raw_chat=profile.chat &&
        ((profile.dialogue && profile.dialogue_revision>=19u) ||
         profile.c50_revision>=42u || profile.c70_revision>=61u);
    if (!raw_chat) return false;
    bool dialogue_r3=profile.dialogue && profile.dialogue_revision>=3u;
    bool dialogue_r4=profile.dialogue && profile.dialogue_revision>=4u;
    bool dialogue_r13=profile.dialogue && profile.dialogue_revision>=13u;
    size_t at=0;
    while (at<bytes) {
        size_t delimiter=at;
        uint32_t c=rune(text,&at);
        if (c!=':' && c!=0xff1au) continue;
        size_t count=tokenize_versioned_sized(text,delimiter,tokens,token_limit,true,profile.chat,
            profile.dialogue,dialogue_r3,dialogue_r4,dialogue_r13,
            profile.c50_revision,profile.c70_revision,profile.shared_action_meanings,NULL);
        if (!count || count>storage_capacity-2u) continue;
        MdSurfaceSpan source=trimmed_source_span(text,at,bytes);
        if (source.begin>=source.end) continue;
        if (profile.free_text_translation) {
            Cursor directive={.source=text,.tokens=tokens,.end=count,.enhanced=true,.profile=profile};
            MdSurface translation={0};
            Token body=raw_source_token(text,bytes,source);
            if (parse_chat_clause(directive,&translation) &&
                translation.operation && !strcmp(translation.operation,"翻訳") &&
                translation.output_locale && !translation.object.end &&
                body.span.begin<body.span.end) {
                translation.object=body.span;
                translation.object_kind=MD_SURFACE_TARGET_TEXT;
                translation.referenced_operation=NULL;
                translation.span=(MdSurfaceSpan){0,bytes};
                *out=(MdSurfaceDocument){.count=1u,.clauses={translation}};
                return true;
            }
        }
        tokens[count++]=(Token){COMMA,{delimiter,at},{delimiter,at},NULL};
        tokens[count++]=raw_source_token(text,bytes,source);
        Cursor input={.source=text,.tokens=tokens,.end=count,.enhanced=true,.profile=profile};
        MdSurfaceDocument candidate={0};
        if (!parse_tokenized_document(text,bytes,profile,input,&candidate) || !candidate.count) continue;
        bool chat=true;
        for (size_t i=0;i<candidate.count;++i)
            if (candidate.clauses[i].kind!=MD_SURFACE_CHAT) { chat=false; break; }
        if (!chat) continue;
        *out=candidate;
        return true;
    }
    return false;
}

static bool parse_document_versioned(const char *text, size_t bytes, MdSurfaceProfile profile,
                                     MdSurfaceDocument *out)
{
    Token inline_tokens[TOKEN_LIMIT+2u];
    Token *tokens=inline_tokens;
    size_t token_limit=TOKEN_LIMIT, storage_capacity=TOKEN_LIMIT+2u;
    bool can_expand=(profile.c50_revision>=77u || profile.c70_revision>=174u) &&
                    bytes>TOKEN_LIMIT && bytes<=MD_TEXT_LIMIT;
    bool allocated=false, overflow=false;
    bool dialogue_r3=profile.dialogue && profile.dialogue_revision>=3u;
    bool dialogue_r4=profile.dialogue && profile.dialogue_revision>=4u;
    bool dialogue_r13=profile.dialogue && profile.dialogue_revision>=13u;
    if (profile.free_text_translation) {
        MdSurfaceDocument source={0};
        if (parse_raw_chat_source(text,bytes,profile,tokens,token_limit,storage_capacity,&source) &&
            source.count==1u && source.clauses[0].kind==MD_SURFACE_CHAT &&
            source.clauses[0].operation && !strcmp(source.clauses[0].operation,"翻訳") &&
            source.clauses[0].object_kind==MD_SURFACE_TARGET_TEXT) {
            *out=source;
            return true;
        }
    }
    Cursor input={.source=text,.tokens=tokens,.enhanced=true,.profile=profile};
    bool multiline=memchr(text,'\n',bytes)!=NULL;
    if (profile.c70_revision>=49u && multiline && marked_list(input,bytes,out)) return true;
    input.end=tokenize_versioned_sized(text,bytes,tokens,token_limit,true,profile.chat,profile.dialogue,
                                       dialogue_r3,dialogue_r4,dialogue_r13,
                                       profile.c50_revision,profile.c70_revision,
                                       profile.shared_action_meanings,&overflow);
    if (overflow) {
        if (parse_raw_chat_source(text,bytes,profile,tokens,token_limit,storage_capacity,out)) return true;
        if (!can_expand) return prefer_dialogue_event(&profile,text,bytes,NULL,out);
        storage_capacity=bytes+2u;
        token_limit=bytes;
        tokens=malloc(storage_capacity*sizeof(*tokens));
        if (!tokens) return false;
        allocated=true;
        input.tokens=tokens;
        overflow=false;
        input.end=tokenize_versioned_sized(text,bytes,tokens,token_limit,true,profile.chat,profile.dialogue,
                                           dialogue_r3,dialogue_r4,dialogue_r13,
                                           profile.c50_revision,profile.c70_revision,
                                           profile.shared_action_meanings,&overflow);
        if (overflow) {
            free(tokens);
            return prefer_dialogue_event(&profile,text,bytes,NULL,out);
        }
    }
    if (!input.end) {
        bool parsed=parse_raw_chat_source(text,bytes,profile,tokens,token_limit,storage_capacity,out);
        if (!parsed) parsed=prefer_dialogue_event(&profile,text,bytes,NULL,out);
        if (allocated) free(tokens);
        return parsed;
    }
    bool parsed=parse_tokenized_document(text,bytes,profile,input,out);
    if (allocated) free(tokens);
    return parsed;
}

static bool parse_document(const char *text, size_t bytes, MdSurfaceProfile profile,
                           MdSurfaceDocument *out)
{
    return parse_document_versioned(text,bytes,profile,out);
}

static bool compound_with_known_parts(const MdSurfaceDocument *document,size_t bytes)
{
    if (!document || document->count<2u || document->count>MD_SURFACE_CLAUSES) return false;
    size_t previous_end=0u;
    size_t known=0u;
    for (size_t i=0;i<document->count;++i) {
        const MdSurface *clause=&document->clauses[i];
        if (clause->span.begin>=clause->span.end ||
            clause->span.end>bytes || clause->span.begin<previous_end) return false;
        if (clause->kind!=MD_SURFACE_NONE) ++known;
        previous_end=clause->span.end;
    }
    return known!=0u;
}

static bool surface_span_present(MdSurfaceSpan span)
{
    return span.begin<span.end;
}

static size_t surface_clause_detail(const MdSurface *clause)
{
    size_t detail=0u;
    detail+=clause->operation!=NULL;
    detail+=clause->object_kind!=MD_SURFACE_TARGET_NONE;
    detail+=surface_span_present(clause->object);
    detail+=clause->comparison_kind!=MD_SURFACE_TARGET_NONE;
    detail+=surface_span_present(clause->comparison);
    detail+=surface_span_present(clause->subject);
    detail+=surface_span_present(clause->question);
    detail+=surface_span_present(clause->purpose);
    detail+=surface_span_present(clause->focus);
    detail+=surface_span_present(clause->action);
    detail+=surface_span_present(clause->message);
    detail+=clause->condition_reference_count ? clause->condition_reference_count :
            surface_span_present(clause->condition);
    detail+=surface_span_present(clause->conversion_amount);
    detail+=surface_span_present(clause->quantity_selector);
    detail+=surface_span_present(clause->result_pointer);
    detail+=clause->output_locale!=NULL;
    detail+=clause->output_format!=NULL;
    detail+=clause->selection!=0u;
    detail+=clause->quantity_count;
    detail+=clause->exact_count;
    detail+=clause->semantic_role_count;
    detail+=clause->dialogue_meaning.kind!=MD_SURFACE_MEANING_NONE;
    return detail;
}

static size_t surface_candidate_source_coverage(const MdSurfaceDocument *document,size_t bytes)
{
    MdSurfaceSpan spans[MD_SURFACE_CLAUSES*(MD_CHAT_SEMANTIC_ROLE_LIMIT+10u)];
    size_t count=0u;
    for (size_t i=0;i<document->count;++i) {
        const MdSurface *clause=&document->clauses[i];
        MdSurfaceSpan candidates[2]={
            clause->object_kind==MD_SURFACE_TARGET_TEXT ? clause->object : (MdSurfaceSpan){0},
            clause->comparison_kind==MD_SURFACE_TARGET_TEXT ? clause->comparison : (MdSurfaceSpan){0}
        };
        for (size_t j=0;j<2u;++j) {
            MdSurfaceSpan span=candidates[j];
            if (surface_span_present(span) && span.end<=bytes && count<MD_SURFACE_CLAUSES*2u)
                spans[count++]=span;
        }
        MdSurfaceSpan grounded[]={clause->subject,clause->question,clause->purpose,clause->focus,
                                  clause->action,clause->message,
                                  clause->condition_reference_count ? (MdSurfaceSpan){0} : clause->condition,
                                  clause->temporal};
        for (size_t j=0;j<sizeof grounded/sizeof *grounded;++j) {
            MdSurfaceSpan span=grounded[j];
            if (surface_span_present(span) && span.end<=bytes && count<sizeof spans/sizeof *spans)
                spans[count++]=span;
        }
        size_t condition_count=clause->condition_reference_count<MD_CONDITION_REFERENCE_LIMIT ?
                               clause->condition_reference_count : MD_CONDITION_REFERENCE_LIMIT;
        for (size_t j=0;j<condition_count;++j) {
            MdSurfaceSpan span=clause->condition_references[j];
            if (surface_span_present(span) && span.end<=bytes && count<sizeof spans/sizeof *spans)
                spans[count++]=span;
        }
        size_t role_count=clause->semantic_role_count<MD_CHAT_SEMANTIC_ROLE_LIMIT ?
                          clause->semantic_role_count : MD_CHAT_SEMANTIC_ROLE_LIMIT;
        for (size_t j=0;j<role_count;++j) {
            MdSurfaceSpan span=clause->semantic_roles[j].source;
            if (surface_span_present(span) && span.end<=bytes && count<sizeof spans/sizeof *spans)
                spans[count++]=span;
        }
    }
    for (size_t i=1u;i<count;++i) {
        MdSurfaceSpan span=spans[i];
        size_t at=i;
        while (at && spans[at-1u].begin>span.begin) {
            spans[at]=spans[at-1u];
            --at;
        }
        spans[at]=span;
    }
    size_t covered=0u,end=0u;
    for (size_t i=0;i<count;++i) {
        size_t begin=spans[i].begin> end ? spans[i].begin : end;
        if (spans[i].end>begin) covered+=spans[i].end-begin;
        if (spans[i].end>end) end=spans[i].end;
    }
    return covered;
}

static int surface_candidate_evidence_compare(const SurfaceCandidate *left,
                                               const SurfaceCandidate *right)
{
    /* Typed roles establish meaning before lexical coverage ranks candidates. */
    if (left->complete_typed!=right->complete_typed)
        return left->complete_typed ? 1 : -1;
    if (left->typed_coverage!=right->typed_coverage)
        return left->typed_coverage>right->typed_coverage ? 1 : -1;
    if (left->semantic_evidence!=right->semantic_evidence)
        return left->semantic_evidence>right->semantic_evidence ? 1 : -1;
    if (left->source_coverage!=right->source_coverage)
        return left->source_coverage>right->source_coverage ? 1 : -1;
    return 0;
}

static bool surface_candidate(const MdSurfaceDocument *document,size_t bytes,SurfaceCandidate *out)
{
    if (!document || document->ambiguous || !out || !document->count ||
        document->count>MD_SURFACE_CLAUSES) return false;
    SurfaceCandidate candidate={.clauses=document->count};
    size_t previous_end=0u;
    for (size_t i=0;i<document->count;++i) {
        const MdSurface *clause=&document->clauses[i];
        if (!surface_span_present(clause->span) || clause->span.end>bytes ||
            clause->span.begin<previous_end) return false;
        if (clause->kind!=MD_SURFACE_NONE) {
            ++candidate.known;
            candidate.coverage+=clause->span.end-clause->span.begin;
            candidate.detail+=surface_clause_detail(clause);
            if (clause->kind!=MD_SURFACE_CHAT) {
                ++candidate.typed;
                candidate.typed_coverage+=clause->span.end-clause->span.begin;
            }
            bool focused_chat=clause->kind==MD_SURFACE_CHAT && clause->operation &&
                              strcmp(clause->operation,"説明");
            size_t meaning=(clause->dialogue_meaning.kind!=MD_SURFACE_MEANING_NONE)+
                           (clause->predicate_id!=NULL)+(clause->semantic_role_count!=0u)+
                           surface_span_present(clause->question)+focused_chat+
                           2u*(clause->relation_id!=NULL)+
                           (clause->kind==MD_SURFACE_RELATION ?
                            (size_t)surface_span_present(clause->subject)+
                            (size_t)surface_span_present(clause->object) : 0u);
            if (meaning>candidate.semantic_evidence) candidate.semantic_evidence=meaning;
        }
        previous_end=clause->span.end;
    }
    candidate.complete_typed=candidate.known==candidate.clauses &&
                             candidate.typed==candidate.clauses;
    candidate.source_coverage=surface_candidate_source_coverage(document,bytes);
    *out=candidate;
    return true;
}

static int surface_candidate_compare(const SurfaceCandidate *left,
                                    const SurfaceCandidate *right)
{
    if (left->complete_typed!=right->complete_typed) return left->complete_typed ? 1 : -1;
    if (left->typed_coverage!=right->typed_coverage)
        return left->typed_coverage>right->typed_coverage ? 1 : -1;
    if (left->clauses!=right->clauses) return left->clauses>right->clauses ? 1 : -1;
    if (left->detail!=right->detail) return left->detail>right->detail ? 1 : -1;
    if (left->typed!=right->typed) return left->typed>right->typed ? 1 : -1;
    if (left->known!=right->known) return left->known>right->known ? 1 : -1;
    if (left->coverage!=right->coverage) return left->coverage>right->coverage ? 1 : -1;
    return 0;
}

static int surface_candidate_compare_profile(const SurfaceCandidate *left,
                                             const SurfaceCandidate *right,
                                             const MdSurfaceProfile *profile)
{
    bool full_source_rank=profile &&
        (profile->c50_revision>=83u || profile->c70_revision>=220u);
    if (full_source_rank && left->complete_typed==right->complete_typed) {
        if (left->typed_coverage!=right->typed_coverage)
            return left->typed_coverage>right->typed_coverage ? 1 : -1;
        if (left->coverage!=right->coverage)
            return left->coverage>right->coverage ? 1 : -1;
    }
    return surface_candidate_compare(left,right);
}

static bool surface_candidate_prefers_current(const SurfaceCandidate *current,
                                             const SurfaceCandidate *legacy,
                                             const MdSurfaceProfile *profile)
{
    return surface_candidate_compare_profile(current,legacy,profile)>=0;
}

static bool surface_text_equal(const char *left,const char *right)
{
    return left==right || (left && right && !strcmp(left,right));
}

static bool surface_span_equal(MdSurfaceSpan left,MdSurfaceSpan right)
{
    return left.begin==right.begin && left.end==right.end;
}

static bool surface_chat_span_equal(MdChatSpan left,MdChatSpan right)
{
    return left.begin==right.begin && left.end==right.end;
}

static bool surface_operand_equal(const MdSurfaceOperand *left,const MdSurfaceOperand *right)
{
    return !strcmp(left->integer,right->integer) &&
        surface_span_equal(left->reference,right->reference) &&
        surface_span_equal(left->unit,right->unit) &&
        surface_span_equal(left->quantity_span,right->quantity_span) &&
        surface_span_equal(left->quantity_group,right->quantity_group) &&
        left->reference_kind==right->reference_kind && surface_text_equal(left->unit_id,right->unit_id);
}

static bool surface_dialogue_equal(const MdSurfaceDialogueMeaning *left,
                                   const MdSurfaceDialogueMeaning *right)
{
    if (left->kind!=right->kind) return false;
    switch (left->kind) {
        case MD_SURFACE_MEANING_NONE: return true;
        case MD_SURFACE_MEANING_INTERACTION: {
            const MdLanguageInteraction *a=&left->value.interaction,*b=&right->value.interaction;
            return a->kind==b->kind && a->subject==b->subject && a->tense==b->tense &&
                surface_text_equal(a->time,b->time) && surface_text_equal(a->label,b->label) &&
                surface_text_equal(a->label_english,b->label_english) && a->negative==b->negative &&
                a->ability==b->ability && a->source_english==b->source_english &&
                surface_chat_span_equal(a->source,b->source) &&
                surface_chat_span_equal(a->subject_source,b->subject_source) &&
                surface_chat_span_equal(a->term_source,b->term_source) &&
                surface_chat_span_equal(a->counterpart_source,b->counterpart_source) &&
                surface_chat_span_equal(a->time_source,b->time_source) && a->topic==b->topic;
        }
        case MD_SURFACE_MEANING_OBSERVATION: {
            const MdLanguageObservation *a=&left->value.observation,*b=&right->value.observation;
            return a->subject==b->subject && a->kind==b->kind && a->tense==b->tense &&
                surface_text_equal(a->state,b->state) && surface_text_equal(a->time,b->time) &&
                surface_text_equal(a->state_english,b->state_english) && a->negative==b->negative &&
                a->source_english==b->source_english && surface_chat_span_equal(a->source,b->source) &&
                surface_chat_span_equal(a->subject_source,b->subject_source) &&
                surface_chat_span_equal(a->predicate_source,b->predicate_source) &&
                surface_chat_span_equal(a->time_source,b->time_source);
        }
        case MD_SURFACE_MEANING_GREETING:
            return left->value.greeting.kind==right->value.greeting.kind &&
                   left->value.greeting.source_english==right->value.greeting.source_english;
        case MD_SURFACE_MEANING_QUESTION: {
            const MdSurfaceQuestion *a=&left->value.question,*b=&right->value.question;
            const MdLanguageQuestionMeaning *x=&a->meaning,*y=&b->meaning;
            if (a->source_offset!=b->source_offset ||
                !surface_text_equal(x->predicate_id,y->predicate_id) ||
                x->inherited_predicate!=y->inherited_predicate ||
                x->polar_question!=y->polar_question || x->negative!=y->negative ||
                x->referential_subject!=y->referential_subject ||
                x->asked_role!=y->asked_role ||
                !surface_chat_span_equal(x->source,y->source) ||
                !surface_chat_span_equal(x->condition,y->condition) ||
                x->constraint_count!=y->constraint_count ||
                x->constraint_count>MD_CHAT_SEMANTIC_ROLE_LIMIT) return false;
            for (size_t i=0;i<x->constraint_count;++i)
                if (x->constraints[i].role!=y->constraints[i].role ||
                    x->constraints[i].source_begin!=y->constraints[i].source_begin ||
                    x->constraints[i].source_end!=y->constraints[i].source_end) return false;
            return true;
        }
        default: return false;
    }
}

bool md_surface_same_meaning(const MdSurface *a,const MdSurface *b)
{
#define SAME_SPAN(name) if (!surface_span_equal(a->name,b->name)) return false
#define SAME_TEXT(name) if (!surface_text_equal(a->name,b->name)) return false
#define SAME_VALUE(name) if (a->name!=b->name) return false
    if (a->kind!=b->kind) return false;
    SAME_TEXT(operation);
    SAME_TEXT(relation_id);
    if (!surface_operand_equal(&a->left,&b->left) || !surface_operand_equal(&a->right,&b->right) ||
        a->quantity_count!=b->quantity_count || a->quantity_count>MD_SURFACE_QUANTITY_LIMIT) return false;
    for (size_t i=2u;i<a->quantity_count;++i)
        if (!surface_operand_equal(&a->quantity_more[i-2u],&b->quantity_more[i-2u])) return false;
    SAME_SPAN(subject); SAME_SPAN(object); SAME_SPAN(rule_subject); SAME_SPAN(rule_object); SAME_SPAN(rule_variable);
    if (a->rule_premise_count!=b->rule_premise_count ||
        a->rule_premise_count>MD_SURFACE_RULE_PREMISE_LIMIT) return false;
    for (size_t i=0;i<a->rule_premise_count;++i)
        if (!surface_span_equal(a->rule_premises[i].subject,b->rule_premises[i].subject) ||
            !surface_span_equal(a->rule_premises[i].object,b->rule_premises[i].object) ||
            a->rule_premises[i].negative!=b->rule_premises[i].negative) return false;
    SAME_VALUE(rule_negative); SAME_SPAN(condition); SAME_SPAN(unresolved_condition);
    SAME_VALUE(condition_reference_count);
    if (a->condition_reference_count>MD_CONDITION_REFERENCE_LIMIT) return false;
    for (size_t i=0;i<a->condition_reference_count;++i)
        if (!surface_span_equal(a->condition_references[i],b->condition_references[i])) return false;
    SAME_VALUE(negative_relation); SAME_VALUE(negative_request); SAME_VALUE(document_reference);
    SAME_TEXT(document_media); SAME_VALUE(part_reference); SAME_VALUE(result_part);
    SAME_VALUE(numeric_selection); SAME_VALUE(table_result_reference); SAME_SPAN(span); SAME_SPAN(temporal);
    SAME_TEXT(time_kind); SAME_VALUE(source_freshness); SAME_VALUE(after_previous); SAME_VALUE(condition_exception);
    SAME_VALUE(condition_reference); SAME_VALUE(condition_revision_request);
    SAME_VALUE(conversational_followup); SAME_VALUE(object_kind); SAME_VALUE(comparison_kind);
    SAME_SPAN(comparison); SAME_SPAN(focus); SAME_SPAN(result_pointer); SAME_SPAN(counted_target);
    SAME_SPAN(quantity_selector); SAME_SPAN(quantity_relation_span); SAME_SPAN(quantity_scope);
    SAME_VALUE(quantity_relation); SAME_VALUE(unresolved_quantity_goal);
    SAME_SPAN(unresolved_quantity_span); SAME_SPAN(quantity_property); SAME_SPAN(quantity_topic);
    SAME_SPAN(conversion_amount); SAME_SPAN(conversion_from); SAME_SPAN(conversion_to);
    SAME_SPAN(conversion_selector); SAME_VALUE(conversion_source_quantity);
    SAME_VALUE(conversion_source_judgment); SAME_VALUE(exact_count);
    if (a->exact_count>MD_SURFACE_QUANTITY_LIMIT) return false;
    for (size_t i=0;i<a->exact_count;++i)
        if (!surface_span_equal(a->exact_operands[i],b->exact_operands[i])) return false;
    SAME_VALUE(persist_quantity_groups); SAME_VALUE(quantity_story); SAME_TEXT(output_locale);
    SAME_TEXT(output_format); SAME_TEXT(style); SAME_TEXT(amount_kind); SAME_TEXT(referenced_operation);
    SAME_TEXT(display_issue); SAME_SPAN(unresolved_constraint); SAME_VALUE(preserve_names);
    SAME_VALUE(preserve_tense); SAME_VALUE(display_limit); SAME_VALUE(amount); SAME_SPAN(question);
    SAME_SPAN(audience); SAME_SPAN(deadline); SAME_SPAN(purpose); SAME_SPAN(prohibition);
    SAME_SPAN(message); SAME_SPAN(action); SAME_SPAN(correction_judgment); SAME_SPAN(draft_meta);
    if (!surface_dialogue_equal(&a->dialogue_meaning,&b->dialogue_meaning)) return false;
    SAME_TEXT(predicate_id); SAME_VALUE(semantic_role_count);
    if (a->semantic_role_count>MD_CHAT_SEMANTIC_ROLE_LIMIT) return false;
    for (size_t i=0;i<a->semantic_role_count;++i)
        if (!surface_text_equal(a->semantic_roles[i].name,b->semantic_roles[i].name) ||
            !surface_span_equal(a->semantic_roles[i].source,b->semantic_roles[i].source)) return false;
    SAME_SPAN(role_question); SAME_SPAN(role_replacement); SAME_TEXT(draft_role);
    SAME_VALUE(draft_reported); SAME_VALUE(draft_literal_word); SAME_VALUE(save_output);
    SAME_TEXT(deadline_kind); SAME_TEXT(draft_format); SAME_VALUE(selection);
    for (size_t i=0;i<sizeof a->fields/sizeof a->fields[0];++i)
        if (!surface_span_equal(a->fields[i],b->fields[i])) return false;
    SAME_VALUE(plan.count); SAME_VALUE(plan.deadline_minutes); SAME_VALUE(plan.people);
    SAME_VALUE(plan.deadline_present); SAME_VALUE(plan.parallel); SAME_VALUE(plan.parallel_present);
    SAME_VALUE(plan.revision);
    if (a->plan.count>MD_SURFACE_PLAN_TASK_LIMIT) return false;
    for (size_t i=0;i<a->plan.count;++i) {
        const MdSurfacePlanTask *x=&a->plan.tasks[i],*y=&b->plan.tasks[i];
        if (!surface_span_equal(x->name,y->name) || x->predecessor_count!=y->predecessor_count ||
            x->predecessor_count>MD_SURFACE_PLAN_TASK_LIMIT || x->duration_minutes!=y->duration_minutes ||
            x->people!=y->people || x->duration_present!=y->duration_present ||
            x->people_present!=y->people_present) return false;
        for (size_t p=0;p<x->predecessor_count;++p)
            if (!surface_span_equal(x->predecessors[p],y->predecessors[p])) return false;
    }
    SAME_TEXT(fiction.genre); SAME_TEXT(fiction.tone); SAME_TEXT(fiction.audience);
    SAME_TEXT(fiction.voice); SAME_TEXT(fiction.issue); SAME_SPAN(fiction.protagonist);
    SAME_SPAN(fiction.setting); SAME_VALUE(fiction.prop_count); SAME_VALUE(fiction.sentences);
    if (a->fiction.prop_count>sizeof a->fiction.props/sizeof a->fiction.props[0]) return false;
    for (size_t i=0;i<a->fiction.prop_count;++i)
        if (!surface_span_equal(a->fiction.props[i],b->fiction.props[i])) return false;
#undef SAME_SPAN
#undef SAME_TEXT
#undef SAME_VALUE
    return true;
}

static bool surface_document_same_meaning(const MdSurfaceDocument *left,
                                          const MdSurfaceDocument *right)
{
    if (left->count!=right->count || left->save_complete!=right->save_complete ||
        left->serial_sources!=right->serial_sources || left->count>MD_SURFACE_CLAUSES) return false;
    for (size_t i=0;i<left->count;++i)
        if (!md_surface_same_meaning(&left->clauses[i],&right->clauses[i])) return false;
    return true;
}

static void surface_tie_copy(MdSurfaceInterpretation *out,const MdSurfaceDocument *source)
{
    *out=(MdSurfaceInterpretation){.count=source->count,.save_complete=source->save_complete,
                                   .serial_sources=source->serial_sources};
    memcpy(out->clauses,source->clauses,source->count*sizeof *out->clauses);
}

static bool surface_meaning_equal(size_t left_count,bool left_save_complete,bool left_serial_sources,
                                  const MdSurface *left_clauses,size_t right_count,
                                  bool right_save_complete,bool right_serial_sources,
                                  const MdSurface *right_clauses)
{
    if (left_count!=right_count || left_save_complete!=right_save_complete ||
        left_serial_sources!=right_serial_sources || left_count>MD_SURFACE_CLAUSES) return false;
    for (size_t i=0;i<left_count;++i)
        if (!md_surface_same_meaning(&left_clauses[i],&right_clauses[i])) return false;
    return true;
}

static bool surface_interpretation_same_meaning(const MdSurfaceInterpretation *left,
                                                const MdSurfaceInterpretation *right)
{
    return surface_meaning_equal(left->count,left->save_complete,left->serial_sources,left->clauses,
                                 right->count,right->save_complete,right->serial_sources,right->clauses);
}

static bool surface_tie_same_meaning(const MdSurfaceInterpretation *left,
                                     const MdSurfaceDocument *right)
{
    return surface_meaning_equal(left->count,left->save_complete,left->serial_sources,left->clauses,
                                 right->count,right->save_complete,right->serial_sources,right->clauses);
}

static void surface_ties_add_interpretation(SurfaceTies *ties,
                                            const MdSurfaceInterpretation *candidate)
{
    for (size_t i=0;i<ties->count;++i)
        if (surface_interpretation_same_meaning(&ties->items[i],candidate)) return;
    if (ties->count==MD_SURFACE_INTERPRETATIONS) {
        ties->truncated=true;
        return;
    }
    ties->items[ties->count++]=*candidate;
}

static void surface_ties_add(SurfaceTies *ties,const MdSurfaceDocument *candidate)
{
    MdSurfaceInterpretation interpretation;
    surface_tie_copy(&interpretation,candidate);
    surface_ties_add_interpretation(ties,&interpretation);
}

static void surface_ties_result(MdSurfaceDocument *out,const SurfaceTies *ties)
{
    *out=(MdSurfaceDocument){.ambiguous=true,.interpretation_count=ties->count,
                             .interpretations_truncated=ties->truncated};
    memcpy(out->interpretations,ties->items,ties->count*sizeof *out->interpretations);
}

static bool marked_list(Cursor input,size_t bytes,MdSurfaceDocument *out)
{
    const char *text=input.source;
    MdSurfaceDocument list = {0};
    size_t at = 0;
    bool recognized = false;
    while (at < bytes) {
        size_t begin = at;
        while (at < bytes && text[at] != '\n') ++at;
        size_t end = at;
        if (end > begin && text[end-1u] == '\r') --end;
        if (at < bytes) ++at;
        while (begin < end && (text[begin] == ' ' || text[begin] == '\t')) ++begin;
        if (begin == end) continue;
        if (list.save_complete || end-begin < 3u ||
            (text[begin] != '-' && text[begin] != '*' && text[begin] != '+') ||
            (text[begin+1u] != ' ' && text[begin+1u] != '\t'))
            return false;
        begin += 2u;
        Token tokens[TOKEN_LIMIT];
        size_t count = tokenize(text+begin,end-begin,tokens,true,true,true,true,true,true);
        if (!count) return false;
        for (size_t i=0; i<count; ++i) {
            tokens[i].span.begin += begin;
            tokens[i].span.end += begin;
            tokens[i].extent.begin += begin;
            tokens[i].extent.end += begin;
        }
        Cursor item=input;
        item.tokens=tokens;
        item.end=count;
        if (input.profile.c70_revision>=50u) {
            Cursor tail=item;
            if (tokens[count-1u].kind==STOP) --tail.end;
            if (compound_save_modifier(tail)) {
                list.save_complete=true;
                continue;
            }
        }
        if (list.count==MD_SURFACE_CLAUSES) return false;
        MdSurface clause;
        if (partition_clause(item,false,&clause)) recognized=true;
        else clause=unresolved(item,false);
        list.clauses[list.count++] = clause;
    }
    if (list.count < 2u || !recognized) return false;
    *out=list;
    return true;
}

bool md_surface_parse_document(const char *text, size_t bytes, MdSurfaceDocument *out)
{
    return parse_document(text,bytes,surface_profile(false,false,0u,0u),out);
}

bool md_surface_parse_chat(const char *text, size_t bytes, MdSurfaceDocument *out)
{
    return parse_document(text,bytes,surface_profile(true,false,0u,0u),out);
}

bool md_surface_parse_dialogue(const char *text, size_t bytes, MdSurfaceDocument *out)
{
    return parse_document(text,bytes,surface_profile(true,true,0u,0u),out);
}

static bool dialogue_event_surface(const char *text,size_t bytes,const MdLanguageOptions *options,
                                   MdSurfaceDocument *out)
{
    MdDialogueEvent event={0};
    if (!md_language_event(text,bytes,options,&event)) return false;
    *out=(MdSurfaceDocument){0};
    out->count=1;
    MdSurface *clause=out->clauses;
    clause->kind=MD_SURFACE_EVENT;
    clause->span=(MdSurfaceSpan){0,bytes};
    clause->operation=event.act==MD_EVENT_ADVICE ? "相談" : event.act==MD_EVENT_FOCUS ? "焦点" : "活動";
    clause->negative_relation=event.negative;
    clause->subject=(MdSurfaceSpan){event.statement.begin,event.statement.end};
    clause->focus=(MdSurfaceSpan){event.focus.begin,event.focus.end};
    clause->action=(MdSurfaceSpan){event.predicate.begin,event.predicate.end};
    clause->question=(MdSurfaceSpan){event.question.begin,event.question.end};
    clause->predicate_id=event.predicate_id;
    for (size_t i=0;i<event.role_count && i<MD_CHAT_SEMANTIC_ROLE_LIMIT;++i) {
        const char *name=md_language_semantic_role_name(event.roles[i].role);
        if (!name) continue;
        clause->semantic_roles[clause->semantic_role_count++]=(MdSurfaceSemanticRole){
            .name=name,.source={event.roles[i].source.begin,event.roles[i].source.end}
        };
    }
    return true;
}

static bool contextual_selection_action(const Cursor *c,size_t at,bool legacy_extraction)
{
    const Token *token=&c->tokens[at];
    return token->kind==CHOOSE ||
           (token->kind==CHAT_ACTION && token->value &&
            (!strcmp(token->value,"選択") ||
             (legacy_extraction && !strcmp(token->value,"項目抽出"))));
}

static bool contextual_selection_modifier(const Cursor *c,size_t at)
{
    TokenKind kind=c->tokens[at].kind;
    if (kind==PLEASE || kind==OBJECT || kind==TO || kind==DEFINITE || kind==ANAPHOR ||
        kind==LAST || kind==RESULT || kind==DOCUMENT || kind==ARTICLE || kind==ACTION_PARTICLE ||
        kind==STOP || kind==QUERY || kind==MOD_COUNT || kind==TERM_OF) return true;
    return kind==NAME && (token_is(c,at,"item") || token_is(c,at,"items") ||
                          token_is(c,at,"option") || token_is(c,at,"options") ||
                          token_is(c,at,"choice") || token_is(c,at,"choices") ||
                          token_is(c,at,"article") || token_is(c,at,"articles") ||
                          token_is(c,at,"項目") || token_is(c,at,"候補") ||
                          token_is(c,at,"記事") || token_is(c,at,"結果"));
}

static bool contextual_selection_surface(const char *text,size_t bytes,unsigned revision,
                                         MdSurfaceDocument *out)
{
    Token tokens[TOKEN_LIMIT];
    size_t count=tokenize_versioned(text,bytes,tokens,true,true,true,true,true,true,0u,revision,false);
    Cursor c={.source=text,.tokens=tokens,.end=count,.profile=surface_profile(true,true,4u,revision)};
    if (!count) return false;
    (void)trim_request_suffix(&c,NULL);
    (void)take(&c,PLEASE);
    if (c.at==c.end) return false;
    bool action=false,valid=true;
    for (size_t i=c.at;i<c.end;++i) {
        if (contextual_selection_action(&c,i,revision<92u)) action=true;
        else if (!contextual_selection_modifier(&c,i)) { valid=false; break; }
    }
    if (valid && action) {
        *out=(MdSurfaceDocument){.count=1,.clauses={{.kind=MD_SURFACE_EVENT,
            .span={0,bytes},.operation="選択"}}};
        return true;
    }
    size_t selected=0;
    bool found=false;
    for (size_t start=c.at;start<c.end;++start) for (size_t end=start+1u;end<=c.end;++end) {
        Cursor ordinal=c;
        ordinal.at=start;
        ordinal.end=end;
        size_t value=0;
        if (!candidate_ordinal(ordinal,true,&value) || !value) continue;
        bool has_action=false, matches=true;
        for (size_t i=c.at;i<c.end;++i) {
            if (i>=start && i<end) continue;
            if (contextual_selection_action(&c,i,revision<92u)) has_action=true;
            else if (!contextual_selection_modifier(&c,i)) { matches=false; break; }
        }
        if (!matches || !has_action) continue;
        if (found && selected!=value) return false;
        selected=value;
        found=true;
    }
    if (!found) return false;
    *out=(MdSurfaceDocument){.count=1,.clauses={{.kind=MD_SURFACE_EVENT,
        .span={0,bytes},.operation="選択",.selection=selected}}};
    return true;
}

static bool parse_recent(const char *text,size_t bytes,unsigned revision,MdSurfaceDocument *out)
{
    if (contextual_selection_surface(text,bytes,revision,out)) return true;
    MdSurfaceProfile profile=surface_profile(true,true,34u,revision);
    if (parse_document(text,bytes,profile,out)) return true;
    return dialogue_event_surface(text,bytes,NULL,out);
}

static bool md_surface_parse_c70_r5(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    return parse_recent(text,bytes,4,out);
}

static bool phrase_is(const char *input,size_t n,const char *phrase);

static size_t dialogue_prefix(const char *text,MdSurfaceSpan s,const char *const *forms,size_t count)
{
    for (size_t i=0;i<count;++i) {
        size_t n=strlen(forms[i]);
        if (n<=s.end-s.begin && phrase_is(text+s.begin,n,forms[i])) return n;
    }
    return 0;
}

static MdSurfaceSpan dialogue_trim(const char *text,MdSurfaceSpan s)
{
    while (s.begin<s.end) {
        if (text[s.begin]==' ') ++s.begin;
        else if (s.end-s.begin>=3 && !memcmp(text+s.begin,"　",3)) s.begin+=3;
        else break;
    }
    while (s.end>s.begin) {
        if (text[s.end-1]==' ') --s.end;
        else if (s.end-s.begin>=3 && !memcmp(text+s.end-3,"　",3)) s.end-=3;
        else break;
    }
    return s;
}

static bool class_term(const char *s,MdSurfaceSpan span)
{
    if (span.end<=span.begin || span.end-span.begin>MD_ID_LIMIT) return false;
    for (size_t i=span.begin;i<span.end;++i) {
        unsigned char c=(unsigned char)s[i];
        if (c<128 && !((c>='A'&&c<='Z') || (c>='a'&&c<='z') || (c>='0'&&c<='9') || c=='-' || c=='_')) return false;
        static const char *const forbidden[]={"は","を","が","、","。","？","！","「","」","：","　"};
        if (dialogue_prefix(s,(MdSurfaceSpan){i,span.end},forbidden,sizeof forbidden/sizeof *forbidden)) return false;
    }
    return true;
}

static MdSurfaceSpan class_subject_phrase(const char *text,MdSurfaceSpan phrase)
{
    static const char *const articles[]={"a ","an ","the "};
    size_t prefix=dialogue_prefix(text,phrase,articles,sizeof articles/sizeof *articles);
    if (prefix) phrase.begin+=prefix;
    return dialogue_trim(text,phrase);
}

static bool class_japanese_terms(const char *text,MdSurfaceSpan clause,bool nominative,
                                 MdSurfaceSpan *subject,MdSurfaceSpan *object)
{
    for (size_t at=clause.begin;at+3u<clause.end;++at) {
        if (memcmp(text+at,"は",3u) && (!nominative || memcmp(text+at,"が",3u))) continue;
        *subject=(MdSurfaceSpan){clause.begin,at};
        *object=(MdSurfaceSpan){at+3u,clause.end};
        return true;
    }
    return false;
}

static const char *discourse_relation_phrase(const char *text,MdSurfaceSpan phrase,
                                             MdSurfaceSpan *target)
{
    Token whole={.kind=NAME,.span=phrase,.extent=phrase};
    Cursor raw={.source=text,.tokens=&whole,.end=1u};
    MdSurfaceSpan marker={0};
    const char *relation=question_relation_word(raw,0u,NULL,&marker);
    if (relation && marker.end==phrase.end) {
        size_t end=marker.begin;
        while (end>phrase.begin && (text[end-1u]==' ' || text[end-1u]=='\t')) --end;
        if (end>=phrase.begin+3u && !memcmp(text+end-3u,"の",3u)) {
            end-=3u;
            while (end>phrase.begin && (text[end-1u]==' ' || text[end-1u]=='\t')) --end;
            if (end>phrase.begin) {
                *target=(MdSurfaceSpan){phrase.begin,end};
                return relation;
            }
        }
    }

    Token tokens[TOKEN_LIMIT];
    size_t count=tokenize(text+phrase.begin,phrase.end-phrase.begin,tokens,
                          true,true,true,true,true,true);
    if (!count) return NULL;
    for (size_t i=0;i<count;++i) {
        tokens[i].span.begin+=phrase.begin;
        tokens[i].span.end+=phrase.begin;
        tokens[i].extent.begin+=phrase.begin;
        tokens[i].extent.end+=phrase.begin;
    }
    Cursor c={.source=text,.tokens=tokens,.end=count};
    size_t at=0u;
    while (at<c.end && (c.tokens[at].kind==ARTICLE || c.tokens[at].kind==DEFINITE)) ++at;
    size_t past=at;
    relation=question_relation_word(c,at,&past,&marker);
    if (!relation || past>=c.end || !token_is(&c,past,"of")) return NULL;
    at=past+1u;
    while (at<c.end && (c.tokens[at].kind==ARTICLE || c.tokens[at].kind==DEFINITE)) ++at;
    if (at>=c.end) return NULL;
    *target=(MdSurfaceSpan){c.tokens[at].extent.begin,c.tokens[c.end-1u].extent.end};
    return relation;
}

/* A definite class statement from the speaker is a premise. Restrict this
 * grammar to explicit nominal terms; an event, advice or a compound clause
 * belongs to its own grammar. */
static bool discourse_class_atom(const char *s,MdSurfaceSpan line,bool contextual_pronouns,MdSurface *out)
{
    MdSurfaceSpan original=line;
    static const char *const stops[]={"。","？","?",".","!"};
    bool qmark=false;
    for (size_t k=0;k<sizeof stops/sizeof *stops;++k) {
        size_t n=strlen(stops[k]);
        if (n<=line.end-line.begin && !memcmp(s+line.end-n,stops[k],n)) {
            qmark=k==1 || k==2;line.end-=n;break;
        }
    }
    static const char *const ja_end[]={"ではありませんか","じゃありませんか","ではないですか","ではありません","じゃありません","ではないです","ですか","です"};
    MdSurfaceSpan subject={0,0},object={0,0};
    bool negative=false,query=false;
    for (size_t i=0;i<sizeof ja_end/sizeof *ja_end;++i) {
        size_t n=strlen(ja_end[i]);
        if (n>=line.end-line.begin || memcmp(s+line.end-n,ja_end[i],n)) continue;
        negative=i<6;query=i<3 || i==6 || qmark;
        (void)class_japanese_terms(s,(MdSurfaceSpan){line.begin,line.end-n},false,&subject,&object);
        break;
    }
    if (!subject.end) {
        static const char *const copulas[]={" are not an "," are not a "," are an "," are a ",
                                            " is not an "," is not a "," is an "," is a "};
        static const char *const articles[]={" not an "," not a "," an "," a "};
        static const char *const query_copulas[]={"are ","is "};
        size_t query_length=dialogue_prefix(s,line,query_copulas,sizeof query_copulas/sizeof *query_copulas);
        query=query_length!=0;
        if (qmark && !query) return false;
        if (query) line.begin+=query_length;
        for (size_t i=line.begin+1;i<line.end;++i) {
            size_t forms=query ? sizeof articles/sizeof *articles : sizeof copulas/sizeof *copulas;
            for (size_t k=0;k<forms;++k) {
                const char *form=query ? articles[k] : copulas[k];
                if (!dialogue_prefix(s,(MdSurfaceSpan){i,line.end},&form,1)) continue;
                subject=(MdSurfaceSpan){line.begin,i};object=(MdSurfaceSpan){i+strlen(form),line.end};
                negative=query ? k<2 : (k<2 || (k>=4 && k<6));break;
            }
            if (subject.end) break;
        }
    }
    const char *relation=NULL;
    MdSurfaceSpan relation_target={0};
    if (object.end && (relation=discourse_relation_phrase(s,object,&relation_target)))
        object=relation_target;
    subject=class_subject_phrase(s,subject);
    if (!class_term(s,subject) || !class_term(s,object)) return false;
    bool pronoun=contextual_pronouns ?
        md_language_is_third_person_pronoun(s+subject.begin,subject.end-subject.begin) :
        phrase_is(s+subject.begin,subject.end-subject.begin,"それ") ||
        phrase_is(s+subject.begin,subject.end-subject.begin,"it");
    *out=(MdSurface){.kind=MD_SURFACE_RELATION,.span=original,.subject=subject,.object=object,
        .relation_id=relation ? relation : "is-a",.negative_relation=negative,.operation=query ? (pronoun ? "代名詞照会" : "関係照会") :
                                                     (pronoun ? "代名詞提示" : "前提提示")};
    return true;
}

static bool discourse_class(const char *s,MdSurfaceSpan line,bool contextual_pronouns,MdSurfaceDocument *out)
{
    MdSurface atom;
    if (!discourse_class_atom(s,line,contextual_pronouns,&atom)) return false;
    *out=(MdSurfaceDocument){.count=1,.clauses={atom}};
    return true;
}

static bool discourse_class_candidate(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    if (!text || !out || !bytes || bytes>MD_TEXT_LIMIT || memchr(text,'\0',bytes) ||
        !md_utf8_valid(text,bytes)) return false;
    return discourse_class(text,(MdSurfaceSpan){0,bytes},true,out);
}

static bool rule_same_term(const char *text,MdSurfaceSpan left,MdSurfaceSpan right)
{
    return left.end-left.begin==right.end-right.begin &&
           !memcmp(text+left.begin,text+right.begin,left.end-left.begin);
}

static bool rule_nominal_term(const char *text,MdSurfaceSpan value)
{
    static const char *const unbound[]={
        "i","me","you","we","us","this","that","these","those","someone","something",
        "anyone","anything","everyone","everything","who","what","here","there",
        "私","僕","私たち","あなた","誰か","何か","これ","それ","あれ","ここ","そこ"
    };
    if (!class_term(text,value) ||
        md_language_is_third_person_pronoun(text+value.begin,value.end-value.begin)) return false;
    for (size_t i=0;i<sizeof unbound/sizeof *unbound;++i)
        if (phrase_is(text+value.begin,value.end-value.begin,unbound[i])) return false;
    return true;
}

static bool rule_japanese_atom(Cursor c,bool antecedent,MdSurface *atom)
{
    if (c.at==c.end) return false;
    TokenKind ending=c.tokens[c.end-1u].kind;
    bool negative=ending==NOT_COPULA;
    if (negative || ending==COPULA) --c.end;
    else if (!antecedent) return false;
    if (c.at==c.end) return false;
    MdSurfaceSpan clause={c.tokens[c.at].extent.begin,c.tokens[c.end-1u].extent.end};
    if (!class_japanese_terms(c.source,clause,true,&atom->subject,&atom->object)) return false;
    atom->subject=dialogue_trim(c.source,atom->subject);
    atom->object=dialogue_trim(c.source,atom->object);
    atom->negative_relation=negative;
    return rule_nominal_term(c.source,atom->subject) && rule_nominal_term(c.source,atom->object);
}

static bool rule_atom(Cursor c,bool japanese_rule,bool antecedent,MdSurface *atom)
{
    if (c.at==c.end) return false;
    for (size_t i=c.at;i<c.end;++i) {
        if (c.tokens[i].kind==QUOTE || c.tokens[i].kind==QUERY ||
            c.tokens[i].kind==STOP || c.tokens[i].kind==COMMA) return false;
    }
    MdSurfaceSpan text={c.tokens[c.at].extent.begin,c.tokens[c.end-1u].extent.end};
    if (discourse_class_atom(c.source,text,true,atom))
        return !strcmp(atom->operation,"前提提示") &&
               rule_nominal_term(c.source,atom->subject) && rule_nominal_term(c.source,atom->object);
    return japanese_rule && rule_japanese_atom(c,antecedent,atom);
}

static bool rule_premises(Cursor c,bool japanese_rule,size_t limit,
                          MdSurfaceRuleAtom out[MD_SURFACE_RULE_PREMISE_LIMIT],size_t *count)
{
    if (!limit || limit>MD_SURFACE_RULE_PREMISE_LIMIT) return false;
    *count=0;
    while (c.at<c.end) {
        size_t end=c.at;
        while (end<c.end && c.tokens[end].kind!=AND) ++end;
        if (*count==limit || end==c.at) return false;
        Cursor atom_cursor=c;
        atom_cursor.end=end;
        MdSurface atom={0};
        if (!rule_atom(atom_cursor,japanese_rule,true,&atom)) return false;
        out[(*count)++]=(MdSurfaceRuleAtom){atom.subject,atom.object,atom.negative_relation};
        if (end==c.end) break;
        c.at=end+1u;
        if (c.at==c.end) return false;
    }
    return *count>0;
}

static bool rule_intent(Cursor *c,bool *japanese_rule)
{
    (void)take(c,PLEASE);
    bool register_rule=take_word(c,"register") || take_word(c,"define");
    if (register_rule) {
        (void)(take(c,ARTICLE) || take(c,DEFINITE));
        if (!take_word(c,"rule")) return false;
        *japanese_rule=false;
    } else {
        if (!take_phrase(c,"規則として登録") && !take_phrase(c,"規則を登録して") &&
            !take_phrase(c,"規則として")) return false;
        *japanese_rule=true;
    }
    return take_word(c,":") || take_word(c,"：") || take_word(c,",") || take_word(c,"、");
}

static bool rule_variable(Cursor *c,bool japanese_rule,MdSurfaceSpan *bound)
{
    if (!(japanese_rule ? take_folded_phrase(c,"任意の") : take_specialized_phrase(c,"for any")))
        return true;
    if (c->at==c->end || c->tokens[c->at].kind==QUOTE) return false;
    *bound=c->tokens[c->at++].span;
    if (!identifier(c,*bound) || !letter((unsigned char)c->source[bound->begin]) ||
        !rule_nominal_term(c->source,*bound)) return false;
    if (japanese_rule && !take_folded_phrase(c,"について")) return false;
    return take_word(c,",") || take_word(c,"、");
}

static bool explicit_rule_clause(Cursor c,MdSurface *out)
{
    if (out->unresolved_condition.end || out->negative_request || c.at==c.end) return false;
    if (c.tokens[c.end-1u].kind==STOP) --c.end;
    bool japanese_rule;
    if (!rule_intent(&c,&japanese_rule)) return false;
    MdSurfaceSpan variable={0};
    if (!rule_variable(&c,japanese_rule,&variable)) return false;
    if (japanese_rule) (void)take_word(&c,"もし");
    else if (!take_word(&c,"if")) return false;
    MdSurfaceRuleAtom premises[MD_SURFACE_RULE_PREMISE_LIMIT]={0};
    size_t premise_count=0;
    size_t premise_limit=c.profile.c70_revision>=132u ? MD_SURFACE_RULE_PREMISE_LIMIT : 2u;
    MdSurface first={0},second={0};
    bool found=false;
    for (size_t i=c.at+1u;i<c.end;++i) {
        Cursor left=c,right=c;
        left.end=i;
        right.at=i;
        bool joined=japanese_rule ? (take_folded_phrase(&right,"ならば") ||
                                 take_folded_phrase(&right,"なら") ||
                                 take_folded_phrase(&right,"であれば")) :
                                take_word(&right,"then");
        if (!joined) continue;
        if (left.end>left.at && left.tokens[left.end-1u].kind==COMMA) --left.end;
        (void)take(&right,COMMA);
        MdSurface b={0};
        MdSurfaceRuleAtom parsed[MD_SURFACE_RULE_PREMISE_LIMIT]={0};
        size_t parsed_count=0;
        if ((c.profile.c70_revision>=131u ?
             !rule_premises(left,japanese_rule,premise_limit,parsed,&parsed_count) :
             !rule_atom(left,japanese_rule,true,&first)) ||
            !rule_atom(right,japanese_rule,false,&b)) continue;
        if (c.profile.c70_revision<131u) {
            parsed[0]=(MdSurfaceRuleAtom){first.subject,first.object,first.negative_relation};
            parsed_count=1u;
        }
        if (found) return false;
        memcpy(premises,parsed,parsed_count*sizeof *premises);
        second=b;
        premise_count=parsed_count;
        found=true;
    }
    if (!found) return false;
    if (variable.end) {
        if (!rule_same_term(c.source,variable,second.subject) ||
            rule_same_term(c.source,variable,second.object)) return false;
        for (size_t i=0;i<premise_count;++i)
            if (!rule_same_term(c.source,variable,premises[i].subject) ||
                rule_same_term(c.source,variable,premises[i].object)) return false;
    }
    out->kind=MD_SURFACE_RELATION_RULE;
    memcpy(out->rule_premises,premises,premise_count*sizeof *premises);
    out->rule_premise_count=premise_count;
    out->rule_subject=second.subject;
    out->rule_object=second.object;
    out->rule_negative=second.negative_relation;
    out->rule_variable=variable;
    return true;
}

/* A topic selector and the optional new remark are distinct source ranges.
 * Recognized but incomplete transitions are held instead of recorded as events. */
static bool actor_term(const char *s,size_t bytes,char dest[MD_ACTOR_TERM])
{
    if (!class_term(s,(MdSurfaceSpan){0,bytes})) return false;
    memcpy(dest,s,bytes);dest[bytes]='\0';return true;
}

bool md_surface_actor_input_versioned(const char *text,size_t bytes,unsigned input_revision,MdActorInput *out)
{
    if (!text || !out || !bytes || bytes>1024 || memchr(text,0,bytes) || input_revision<84u) return false;
    *out=(MdActorInput){.input_revision=input_revision};
    static const struct {const char *words;MdActorOperation op;} commands[]={
        {"会話をまたぐ記憶をオンにして",MD_ACTOR_ENABLE},{"会話をまたぐ記憶をオフにして",MD_ACTOR_DISABLE},
        {"会話をまたぐ記憶の設定を確認して",MD_ACTOR_INSPECT},{"記憶の設定を確認して",MD_ACTOR_INSPECT},
        {"enable cross-conversation memory",MD_ACTOR_ENABLE},{"disable cross-conversation memory",MD_ACTOR_DISABLE},
        {"show cross-conversation memory settings",MD_ACTOR_INSPECT}};
    for(size_t i=0;i<sizeof commands/sizeof *commands;++i) if(phrase_is(text,bytes,commands[i].words)) {
        out->operation=commands[i].op;return true;
    }
    /* The explicit domain prefix distinguishes a shareable premise from an
       ordinary case-local assertion or a document uploaded as evidence. */
    if(bytes<10 || memcmp(text,"[scope=",7)) return false;
    const char *end=memchr(text+7,']',bytes-7);
    if(!end || !actor_term(text+7,(size_t)(end-text)-7,out->scope)) return false;
    char clause[1050];size_t n=bytes-(size_t)(end+1-text);
    memcpy(clause,end+1,n);clause[n]=0;
    MdSurfaceSpan line=dialogue_trim(clause,(MdSurfaceSpan){0,n});
    static const char *const corrections[]={"訂正:","訂正："};
    size_t prefix=dialogue_prefix(clause,line,corrections,sizeof corrections/sizeof *corrections);
    if(prefix) {
        line.begin+=prefix;line=dialogue_trim(clause,line);
        const char *topic=strstr(clause+line.begin,"は"),*instead=topic?strstr(topic+3,"ではなく"):NULL;
        if(!instead || !actor_term(clause+line.begin,(size_t)(topic-clause)-line.begin,out->subject) ||
           !actor_term(topic+3,(size_t)(instead-topic)-3,out->before))return false;
        const char *replacement=instead+strlen("ではなく");
        size_t stop=line.end;
        if(stop>=3 && !memcmp(clause+stop-3,"。",3))stop-=3;
        if(stop>=6 && !memcmp(clause+stop-6,"です",6))stop-=6;
        if(replacement>=clause+stop || !actor_term(replacement,(size_t)(clause+stop-replacement),out->object) ||
           !strcmp(out->before,out->object))return false;
        out->operation=MD_ACTOR_CORRECT;return true;
    }
    MdSurfaceDocument doc={0};
    bool contextual_pronouns=input_revision>=85u;
    if(!discourse_class(clause,line,contextual_pronouns,&doc)) {
        /* In a scoped assertion Japanese can omit the final copula. */
        memcpy(clause+line.end,"です",sizeof("です"));line.end+=strlen("です");
        if(!discourse_class(clause,line,contextual_pronouns,&doc))return false;
    }
    const MdSurface *c=&doc.clauses[0];
    if(!actor_term(clause+c->subject.begin,c->subject.end-c->subject.begin,out->subject) ||
       !actor_term(clause+c->object.begin,c->object.end-c->object.begin,out->object))return false;
    out->operation=strstr(c->operation,"照会")?MD_ACTOR_QUERY:MD_ACTOR_ASSERT;
    out->negative=c->negative_relation;out->pronoun=strstr(c->operation,"代名詞")!=NULL;
    return true;
}

bool md_surface_actor_input(const char *text,size_t bytes,MdActorInput *out)
{
    return md_surface_actor_input_versioned(text,bytes,84u,out);
}

static bool named_return_surface(const char *text,size_t bytes,MdSurfaceDocument *out,bool explicit_only)
{
    static const char *const return_en[]={"let's go back to ","let us go back to ","let's return to ","go back to ","return to ","back to "};
    static const char *const open_en[]={"let's talk about ","let us talk about "};
    static const char *const earlier[]={"さきほどの","先ほどの","先程の","さっきの","この前の","前回の","以前の","前の","先ほど話した","先程話した","さっき話した","この前話した","以前に話した","前に話した"};
    static const char *const return_ja[]={"の話題に戻","の話に戻"};
    static const char *const open_ja[]={"の話をしましょう","の話をしよう","について話しましょう","について話そう"};
    static const char *const transitions[]={"るんだけど","るんですけど","るのですが","るけど","りますが","ってもいいですか","ってください","りたいです","りましょう","りたい","れますか","ろう","ります","って","る"};
    static const char *const punctuation[]={"、","，",",","。","．",".","！","!","？","?"};
    static const char *const vague[]={"こ","そ","あ","ど","例","別","さっき","先ほど","前","it","that","this","the subject","the topic"};
    static const char *const left_quotes[]={"「","『","“","\""};
    static const char *const right_quotes[]={"」","』","”","\""};
    if (!text || !out || !bytes || bytes>4096) return false;
    for (size_t i=0;i<bytes;++i) if ((unsigned char)text[i]<32) return false;
    MdSurfaceSpan s=dialogue_trim(text,(MdSurfaceSpan){0,bytes}), remark={0,0};
    size_t head=dialogue_prefix(text,s,return_en,sizeof return_en/sizeof *return_en);
    bool opening=false;
    if (!head) { head=dialogue_prefix(text,s,open_en,sizeof open_en/sizeof *open_en); opening=head!=0; }
    bool en=head!=0;
    if (!en) head=dialogue_prefix(text,s,earlier,sizeof earlier/sizeof *earlier);
    s.begin+=head; s=dialogue_trim(text,s);
    size_t q=0, nq=sizeof left_quotes/sizeof *left_quotes;
    for (;q<nq;++q) if (dialogue_prefix(text,s,&left_quotes[q],1)) break;
    bool quoted=q<nq;
    MdSurfaceSpan name=s;
    if (quoted) name.begin+=strlen(left_quotes[q]);
    size_t at=name.begin,marker=0;
    for (;at<s.end;++at) {
        MdSurfaceSpan tail={at,s.end};
        if (quoted) { if (dialogue_prefix(text,tail,&right_quotes[q],1)) break; continue; }
        if (en && dialogue_prefix(text,tail,punctuation,sizeof punctuation/sizeof *punctuation)) break;
        if (!en && (dialogue_prefix(text,tail,return_ja,2) || dialogue_prefix(text,tail,open_ja,4))) break;
    }
    name.end=at;
    if (quoted) {
        if (at==s.end) {
            bool transition=en;
            for (size_t k=name.begin;!transition && k<s.end;++k)
                transition=dialogue_prefix(text,(MdSurfaceSpan){k,s.end},return_ja,2)!=0;
            if (!transition) return false;
            *out=(MdSurfaceDocument){0};out->count=1;
            out->clauses[0]=(MdSurface){.kind=MD_SURFACE_EVENT,.operation="話題指定未確定",.span={0,bytes}};
            return true;
        }
        at+=strlen(right_quotes[q]);
    }
    MdSurfaceSpan tail=dialogue_trim(text,(MdSurfaceSpan){at,s.end});
    bool valid=true,requires_remark=false;
    if (!en) {
        marker=dialogue_prefix(text,tail,return_ja,2);
        if (!marker) { marker=dialogue_prefix(text,tail,open_ja,4); opening=marker!=0; }
        if (!marker) {
            if (explicit_only) return false;
            if (!discourse_class(text,dialogue_trim(text,(MdSurfaceSpan){0,bytes}),false,out)) return false;
            /* The copula alone cannot choose between a class premise, a
             * knowledge question, or another previously defined operation.
             * Only fill an unbound clause or bind a typed relation subject. */
            MdSurfaceDocument previous;
            if (!md_surface_parse_c70_r5(text,bytes,&previous)) return true;
            if (previous.count!=1) return false;
            const MdSurface *known=previous.clauses;
            if (known->kind==MD_SURFACE_RELATION)
                return out->clauses[0].operation && !strcmp(out->clauses[0].operation,"代名詞照会");
            return known->kind==MD_SURFACE_EVENT && known->operation && !strcmp(known->operation,"焦点");
        }
        tail.begin+=marker;
        if (!opening) {
            size_t verb=dialogue_prefix(text,tail,transitions,sizeof transitions/sizeof *transitions);
            valid=verb!=0;
            requires_remark=dialogue_prefix(text,tail,transitions,5)!=0;
            tail.begin+=verb;
        }
    }
    tail=dialogue_trim(text,tail);
    if (tail.begin<tail.end) {
        size_t delim=dialogue_prefix(text,tail,punctuation,sizeof punctuation/sizeof *punctuation);
        if (!delim) valid=false;
        requires_remark|=dialogue_prefix(text,tail,punctuation,3)!=0;
        tail.begin+=delim; remark=dialogue_trim(text,tail);
    }
    if (remark.begin==remark.end) remark=(MdSurfaceSpan){0,0};
    name=dialogue_trim(text,name);
    size_t chars=0;
    for (size_t i=name.begin;i<name.end;++i) {
        if (((unsigned char)text[i]&0xc0u)!=0x80u) ++chars;
        if (!quoted && (dialogue_prefix(text,(MdSurfaceSpan){i,name.end},punctuation,sizeof punctuation/sizeof *punctuation) ||
                        dialogue_prefix(text,(MdSurfaceSpan){i,name.end},left_quotes,nq) ||
                        dialogue_prefix(text,(MdSurfaceSpan){i,name.end},right_quotes,nq))) valid=false;
    }
    for (size_t i=0;!quoted && i<sizeof vague/sizeof *vague;++i)
        if (phrase_is(text+name.begin,name.end-name.begin,vague[i])) valid=false;
    valid=valid && chars && chars<=96 && (!requires_remark || remark.end) && (!opening || !remark.end);
    *out=(MdSurfaceDocument){0};
    out->count=1;
    out->clauses[0]=(MdSurface){.kind=MD_SURFACE_EVENT,.span={0,bytes},
        .operation=valid ? (opening ? "話題開始" : "話題復帰") : "話題指定未確定",
        .focus=valid ? name : (MdSurfaceSpan){0,0},.message=remark};
    return true;
}

bool md_surface_named_return(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    return named_return_surface(text,bytes,out,false);
}

static bool md_surface_named_return_explicit(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    return named_return_surface(text,bytes,out,true);
}

static bool parse_c70_r6(const char *text,size_t bytes,unsigned revision,MdSurfaceDocument *out)
{
    /* A function and its cases can be supplied as one JSON document, including
     * escaped newlines in a quoted code string. Retain its exact source span. */
    const char *object=memchr(text,'{',bytes);
    if (object) {
        size_t begin=(size_t)(object-text), end=begin;
        while (end && (text[end-1]==' ' || text[end-1]=='\t')) --end;
        if (end && text[end-1]==':') --end;
        else if (end>=3 && !memcmp(text+end-3,"：",3)) end-=3;
        while (end && (text[end-1]==' ' || text[end-1]=='\t')) --end;
        static const char *const requests[]={"コードを修正して","コードを修正してください","関数を修正して","repair code","repair function"};
        for (size_t i=0;i<sizeof requests/sizeof *requests;++i) {
            if (!phrase_is(text,end,requests[i])) continue;
            *out=(MdSurfaceDocument){0};
            out->count=1;
            out->clauses[0]=(MdSurface){.kind=MD_SURFACE_SPECIALIZED,.operation="関数修正",
                .span={0,bytes},.object_kind=MD_SURFACE_TARGET_TEXT,.object={begin,bytes}};
            return true;
        }
    }
    return parse_recent(text,bytes,revision,out);
}

static bool md_surface_parse_c70_r6(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    return parse_c70_r6(text,bytes,6u,out);
}

/* A format request binds the previous judgment. The noun that names a
   presentation, its optional object, and the request verb are independent. */
bool md_surface_evidence_request(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    Token tokens[TOKEN_LIMIT];
    size_t count=tokenize(text,bytes,tokens,true,true,true,true,true,true);
    if (!count) return false;
    Cursor c={.source=text,.tokens=tokens,.end=count};
    if (c.end && (tokens[c.end-1].kind==STOP || tokens[c.end-1].kind==QUERY)) --c.end;
    Cursor ja=c, en=c;
    (void)(take_phrase(&ja,"それを") || take_phrase(&ja,"回答を"));
    bool japan=(take_phrase(&ja,"引用") || take_phrase(&ja,"出典")) &&
               (take_phrase(&ja,"形式") || take_phrase(&ja,"の形")) &&
               (take_phrase(&ja,"にしてください") || take_phrase(&ja,"にして") ||
                take_phrase(&ja,"で示して") || take_phrase(&ja,"で表示して")) && ja.at==ja.end;
    bool english_match=false;
    if (take_word(&en,"cite")) {
        english_match=take_word(&en,"it") || take_word(&en,"that") || take_specialized_phrase(&en,"the source");
    } else if (take_word(&en,"format") || take_word(&en,"present") || take_word(&en,"show")) {
        (void)(take_word(&en,"it") || take_word(&en,"that") || take_specialized_phrase(&en,"the answer"));
        if (take_word(&en,"as") || take_word(&en,"in")) {
            (void)take_word(&en,"a");
            english_match=take_word(&en,"citation") || take_word(&en,"quotation");
            if (english_match) (void)take_word(&en,"format");
        }
    }
    if (!japan && !(english_match && en.at==en.end)) {
        /* Japanese topic particle + an interrogative can omit the copula.
           This includes the written 何か form with a full stop. */
        MdSurfaceSpan line=dialogue_trim(text,(MdSurfaceSpan){0,bytes});
        const char *stops[]={"？","?","。"};
        bool question=false;
        for (size_t i=0;i<sizeof stops/sizeof *stops;++i) {
            size_t n=strlen(stops[i]);
            if (line.end-line.begin>=n && !memcmp(text+line.end-n,stops[i],n)) {
                question=i<2;line.end-=n;break;
            }
        }
        const char *forms[]={"何ですか","なんですか","何か","何","なに"};
        bool interrogative=false;
        for (size_t i=0;i<sizeof forms/sizeof *forms;++i) {
            size_t n=strlen(forms[i]);
            if (line.end-line.begin>=n && !memcmp(text+line.end-n,forms[i],n)) {
                line.end-=n;interrogative=true;break;
            }
        }
        if (!question && !interrogative) return false;
        const char *particles[]={"とは","って","は"};
        for (size_t i=0;i<sizeof particles/sizeof *particles;++i) {
            size_t n=strlen(particles[i]);
            if (i!=0 && !interrogative) continue;
            if (line.end-line.begin<=n || memcmp(text+line.end-n,particles[i],n)) continue;
            line.end-=n;line=dialogue_trim(text,line);
            if (line.end<=line.begin || line.end-line.begin>256u) return false;
            for (size_t at=line.begin;at<line.end;++at)
                if (text[at]=='\n' || text[at]=='?' || (line.end-at>=3u &&
                    (!memcmp(text+at,"。",3u) || !memcmp(text+at,"？",3u)))) return false;
            Token relation_token={.kind=NAME,.span=line,.extent=line};
            Cursor relation_topic={.source=text,.tokens=&relation_token,.end=1u};
            MdSurface relation_clause={0};
            if (chat_relation_question_topic(relation_topic,&relation_clause)) {
                relation_clause.kind=MD_SURFACE_CHAT;
                relation_clause.span=(MdSurfaceSpan){0,bytes};
                *out=(MdSurfaceDocument){.count=1,.clauses={relation_clause}};
                return true;
            }
            *out=(MdSurfaceDocument){0};out->count=1;
            out->clauses[0]=(MdSurface){.kind=MD_SURFACE_CHAT,.span={0,bytes},.operation="定義",
                .object_kind=MD_SURFACE_TARGET_TOPIC,.object=line};
            return true;
        }
        return false;
    }
    *out=(MdSurfaceDocument){0};
    out->count=1;
    out->clauses[0]=(MdSurface){.kind=MD_SURFACE_CHAT,.span={0,bytes},.operation="形式変換",
        .object_kind=MD_SURFACE_TARGET_LATEST_JUDGMENT,.output_format="引用"};
    return true;
}

static bool md_surface_parse_c70_r7(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    return md_surface_named_return(text,bytes,out) || md_surface_spanish(text,bytes,out) ||
           md_surface_fiction(text,bytes,out);
}

static bool parse_c70_r8(const char *text,size_t bytes,unsigned revision,MdSurfaceDocument *out)
{
    const char *object=memchr(text,'{',bytes);
    if (object) {
        size_t begin=(size_t)(object-text),end=begin;
        while (end && (text[end-1]==' ' || text[end-1]=='\t')) --end;
        if (end && text[end-1]==':') --end;
        else if (end>=3 && !memcmp(text+end-3,"：",3)) end-=3;
        static const struct {const char *prefix,*field;} modes[]={
            {"段階計算","定義"},{"evaluate goal","定義"},
            {"段階計算を再開","差替え"},{"resume goal","差替え"}
        };
        for (size_t i=0;i<sizeof modes/sizeof *modes;++i) {
            if (!phrase_is(text,end,modes[i].prefix)) continue;
            MdJson parsed;
            if (!md_json_parse(&parsed,object,bytes-begin)) return false;
            *out=(MdSurfaceDocument){.count=1};
            out->clauses[0]=(MdSurface){.kind=MD_SURFACE_TYPED_MODEL,.operation="段階計算",
                .output_format=modes[i].field,.span={0,bytes},.fields={{begin,bytes}}};
            return true;
        }
    }
    return md_surface_evidence_request(text,bytes,out) ||
           md_surface_named_return(text,bytes,out) ||
           (revision>=10u && md_surface_spanish_r10(text,bytes,out)) ||
           (revision>=9u && md_surface_spanish_r9(text,bytes,out)) ||
           md_surface_spanish(text,bytes,out) || md_surface_fiction(text,bytes,out);
}

static bool md_surface_parse_c70_r8(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    return parse_c70_r8(text,bytes,8u,out);
}

static bool md_surface_parse_c70_r9(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    return parse_c70_r8(text,bytes,9u,out);
}

static bool guidance_change_tail(Cursor *c,bool *whole)
{
    /* An explicit zero pair is meaningful only once both ends have been compared. */
    if (take_specialized_phrase(c,"if no")) {
        (void)take(c,COMMA);
        if (!take_word(c,"return") || !take_word(c,"0") || !take_word(c,"%") ||
            !take(c,COMMA) || !take_word(c,"0") || !take_word(c,"%")) return false;
        (void)take(c,COMMA);
        if (!take_word(c,"otherwise")) return false;
    }
    if (take_word(c,"calculate") || take_word(c,"report")) {
        (void)take_specialized_phrase(c,"and then return");
    } else if (!take_word(c,"return")) return false;
    (void)take_word(c,"the");
    if (!(take_word(c,"changes") || take_word(c,"differences"))) return false;
    (void)take_specialized_phrase(c,"in the guidance");
    if (!take_word(c,"for")) return false;
    (void)take_word(c,"the");
    if (!take_specialized_phrase(c,"lower and upper") ||
        !(take_word(c,"bounds") || take_word(c,"limits")) ||
        !(take_specialized_phrase(c,"as a percentage of") || take_specialized_phrase(c,"as percent of")))
        return false;
    (void)(take_word(c,"their") || take_word(c,"the"));
    if (!(take_word(c,"earliest") || take_word(c,"initial") || take_word(c,"original")))
        return false;
    (void)take_word(c,"reported");
    if (!take_word(c,"guidance")) return false;
    (void)take_word(c,"respectively");
    (void)take(c,COMMA);
    *whole=take_word(c,"rounded");
    if (*whole) {
        if (!take_word(c,"to")) return false;
        (void)take_word(c,"the");
        if (!take_specialized_phrase(c,"nearest whole") ||
            !(take_word(c,"number") || take_word(c,"percent") || take_word(c,"percentage")))
            return false;
    }
    (void)take(c,STOP);
    return c->at==c->end;
}

static bool guidance_change_question(Cursor c,MdSurfaceSpan fields[3],bool *whole)
{
    if (!take_word(&c,"for")) return false;
    const size_t issuer=c.at;
    while (c.at<c.end && peek(&c)!=COMMA) ++c.at;
    if (issuer==c.at || c.at==c.end) return false;
    fields[0]=(c.at==issuer+1u && c.tokens[issuer].kind==QUOTE) ? c.tokens[issuer].span :
              (MdSurfaceSpan){c.tokens[issuer].extent.begin,c.tokens[c.at-1u].extent.end};
    ++c.at;
    if (!take_word(&c,"has")) return false;
    (void)take_word(&c,"the");
    if (!take_word(&c,"guidance") || !(take_word(&c,"on") || take_word(&c,"for"))) return false;
    size_t metric=c.at;
    for (size_t i=metric+1u;i<c.end && c.tokens[i].kind!=QUERY;++i) {
        Cursor period=c;
        period.at=i;
        if (!take_word(&period,"for")) continue;
        (void)take_word(&period,"the");
        size_t year=period.at;
        if (take_word(&period,"full") || take_word(&period,"fiscal")) {
            if (!take_word(&period,"year")) continue;
            (void)take_word(&period,"of");
        }
        if (!take(&period,NUMBER)) continue;
        fields[2]=(MdSurfaceSpan){period.tokens[year].extent.begin,period.tokens[period.at-1u].extent.end};
        if (!take_word(&period,"changed") || !take(&period,QUERY) ||
            !guidance_change_tail(&period,whole)) continue;
        fields[1]=(i==metric+1u && c.tokens[metric].kind==QUOTE) ? c.tokens[metric].span :
                  (MdSurfaceSpan){c.tokens[metric].extent.begin,c.tokens[i-1u].extent.end};
        return true;
    }
    return false;
}

static bool guidance_change_request(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    Token tokens[TOKEN_LIMIT];
    size_t count=tokenize(text,bytes,tokens,true,true,true,true,true,true);
    if (!count) return false;
    Cursor c={.source=text,.tokens=tokens,.end=count};
    MdSurfaceSpan fields[3];
    bool whole=false;
    Cursor direct=c;
    if (take_specialized_phrase(&direct,"compare the earliest and latest guidance from") &&
        specialized_quote(&direct,&fields[0]) && take_word(&direct,"on") &&
        specialized_quote(&direct,&fields[1]) && take_word(&direct,"for") &&
        specialized_quote(&direct,&fields[2])) {
        whole=take_specialized_phrase(&direct,"rounded to the nearest whole percent");
        (void)take(&direct,STOP);
        if (direct.at!=direct.end) return false;
    } else {
        direct=c;
        if (specialized_quote(&direct,&fields[0]) && take_phrase(&direct,"の") &&
            specialized_quote(&direct,&fields[1]) && take_phrase(&direct,"について") &&
            specialized_quote(&direct,&fields[2]) &&
            take_phrase(&direct,"の最初と最新の見通しを比較して")) {
            whole=take_phrase(&direct,"整数パーセントに丸めて");
            (void)take(&direct,STOP);
            if (direct.at!=direct.end) return false;
        } else if (!guidance_change_question(c,fields,&whole)) return false;
    }
    *out=(MdSurfaceDocument){.count=1};
    out->clauses[0]=(MdSurface){.kind=MD_SURFACE_SPECIALIZED,.operation="資料範囲変化",
                                .span={0,bytes},.object_kind=MD_SURFACE_TARGET_LATEST_DOCUMENT,
                                .referenced_operation=whole ? "整数百分率" : "厳密百分率",
                                .fields={fields[0],fields[1],fields[2]},.amount=3};
    return true;
}

static bool compound_completion_request(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    Token tokens[TOKEN_LIMIT];
    size_t count=tokenize(text,bytes,tokens,true,true,true,true,true,true);
    if (count<4u) return false;
    if (tokens[count-1u].kind==STOP) --count;
    for (size_t i=1u;i+1u<count;++i) {
        TokenKind kind=tokens[i].kind;
        if (kind!=SEPARATOR && kind!=STOP && kind!=COMMA) continue;
        Cursor tail={.source=text,.tokens=tokens,.at=i+1u,.end=count};
        if (!compound_save_modifier(tail)) continue;
        if (!parse_c70_r8(text,tokens[i].extent.begin,10u,out) || out->count<2u) return false;
        out->save_complete=true;
        return true;
    }
    return false;
}

static bool md_surface_parse_c70_r10(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    return guidance_change_request(text,bytes,out) || compound_completion_request(text,bytes,out) ||
           parse_c70_r8(text,bytes,10u,out);
}

static bool research_choice_prompt(const char *text,size_t bytes)
{
    MdChoiceText parsed;
    if (!md_choice_text_parse(text,bytes,&parsed)) return false;
    if (parsed.has_question_mark) return true;
    Token tokens[TOKEN_LIMIT];
    size_t length=parsed.question.end-parsed.question.begin;
    size_t count=tokenize(text+parsed.question.begin,length,tokens,true,true,true,true,true,true);
    for (size_t i=0;i<count;++i) {
        TokenKind kind=tokens[i].kind;
        if (kind==WHAT || kind==WHO || kind==WHICH || kind==WHERE || kind==WHEN ||
            kind==WHAT_IS || kind==HOW || kind==WHY || kind==CHOOSE) return true;
    }
    return false;
}

static bool research_choice_request(const char *text,size_t bytes,bool allow_corroboration,MdSurfaceDocument *out)
{
    Token tokens[TOKEN_LIMIT];
    size_t n=tokenize(text,bytes,tokens,true,true,true,true,true,true);
    if (!n) return false;
    if (tokens[n-1u].kind==STOP || tokens[n-1u].kind==QUERY) --n;
    Cursor input={.source=text,.tokens=tokens,.end=n};
    Cursor c=input;
    MdSurface request={.kind=MD_SURFACE_SPECIALIZED,.operation="根拠選択判定",.span={0,bytes}};
    bool corroborate=allow_corroboration && take_specialized_phrase(&c,"corroborate the choices in");
    bool public_lookup=!corroborate && take_specialized_phrase(&c,"research the choices in");
    if (corroborate || public_lookup || take_specialized_phrase(&c,"assess the choices in")) {
        if (!conversion_document(c,&request) ||
            (public_lookup && request.object_kind!=MD_SURFACE_TARGET_TEXT)) return false;
    } else {
        c=input;
        if (specialized_quote(&c,&request.object) &&
            ((public_lookup=take_phrase(&c,"の選択肢を公開資料で調べて")) ||
             take_phrase(&c,"の選択肢を根拠で判定して") ||
             (corroborate=allow_corroboration && take_phrase(&c,"の選択肢を独立資料で裏付けて"))) &&
             c.at==c.end) {
            request.object_kind=MD_SURFACE_TARGET_TEXT;
        } else {
            c=input;
            if (research_choice_prompt(text,bytes)) {
                request.object_kind=MD_SURFACE_TARGET_TEXT;
                request.object=(MdSurfaceSpan){0,bytes};
            } else {
                if (take_specialized_phrase(&c,"recheck the choices")) {
                    request.object_kind=MD_SURFACE_TARGET_LATEST_JUDGMENT;
                    if (take_word(&c,"from")) {
                        if (c.at==c.end || !id_prefixed(&c,c.tokens[c.at].span,"judgment-")) return false;
                        request.object_kind=MD_SURFACE_TARGET_JUDGMENT_ID;
                        request.object=c.tokens[c.at++].span;
                    }
                    if (take_word(&c,"with")) {
                        if (c.at==c.end || !id_prefixed(&c,c.tokens[c.at].span,"evidence-")) return false;
                        request.comparison_kind=MD_SURFACE_TARGET_DOCUMENT_ID;
                        request.comparison=c.tokens[c.at++].span;
                    }
                } else if (take_phrase(&c,"選択肢をもう一度判定して")) {
                    request.object_kind=MD_SURFACE_TARGET_LATEST_JUDGMENT;
                } else return false;
                if (c.at!=c.end) return false;
                request.operation="根拠選択再判断";
                public_lookup=false;
                corroborate=false;
            }
        }
    }
    request.referenced_operation=public_lookup ? "公開照会" : corroborate ? "独立資料" : NULL;
    *out=(MdSurfaceDocument){.count=1,.clauses={request}};
    return true;
}

static bool hypothesis_request(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    Token tokens[TOKEN_LIMIT];
    size_t n=tokenize(text,bytes,tokens,true,true,true,true,true,true);
    if (!n) return false;
    if (tokens[n-1u].kind==STOP || tokens[n-1u].kind==QUERY) --n;
    Cursor c={.source=text,.tokens=tokens,.end=n};
    MdSurfaceSpan statement;
    if (take_specialized_phrase(&c,"possible explanations for")) {
        if (!specialized_quote(&c,&statement)) return false;
    } else if (!specialized_quote(&c,&statement) ||
               !take_phrase(&c,"の仮説候補を出して")) return false;
    if (c.at!=c.end || !discourse_class(text,statement,false,out)) return false;
    if (strcmp(out->clauses[0].operation,"前提提示")) return false;
    out->clauses[0].operation="仮説候補";
    out->clauses[0].span=(MdSurfaceSpan){0,bytes};
    return true;
}

static bool parse_c70_research(const char *text,size_t bytes,bool allow_corroboration,MdSurfaceDocument *out)
{
    return research_choice_request(text,bytes,allow_corroboration,out) || hypothesis_request(text,bytes,out) ||
           guidance_change_request(text,bytes,out) ||
           compound_completion_request(text,bytes,out) || parse_c70_r8(text,bytes,11u,out);
}

static bool md_surface_parse_c70_r11(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    return parse_c70_research(text,bytes,false,out);
}

static bool relation_question_tail(Cursor c,const char *ending,MdSurfaceSpan *span)
{
    if (c.at==c.end) return false;
    size_t bytes=strlen(ending), begin=c.tokens[c.at].extent.begin;
    size_t end=c.tokens[c.end-1u].extent.end;
    if (end-begin<=bytes || memcmp(c.source+end-bytes,ending,bytes)) return false;
    *span=(MdSurfaceSpan){begin,end-bytes};
    return true;
}

static bool whether_relation_question(Cursor c,MdSurfaceSpan *goal)
{
    (void)take(&c,COMMA);
    Cursor quoted=c;
    if (specialized_quote(&quoted,goal))
        return take_phrase(&quoted,"かどうか説明して") && quoted.at==quoted.end;
    return relation_question_tail(c,"かどうか説明して",goal);
}

static bool local_relation_question(Cursor c,bool english_request,MdSurface *request)
{
    request->comparison=request->fields[0];
    if (english_request)
        return take_specialized_phrase(&c,"to assess") &&
               specialized_quote(&c,&request->object) && c.at==c.end;
    if (take_phrase(&c,"から"))
        return specialized_quote(&c,&request->object) &&
               (take_phrase(&c,"を検討して") || take_phrase(&c,"の根拠と条件を説明して")) &&
               c.at==c.end;
    if (take_phrase(&c,"ではなぜ"))
        return relation_question_tail(c,"のか説明して",&request->object);
    return take_phrase(&c,"をもとに") && whether_relation_question(c,&request->object);
}

static bool independent_relation_question(Cursor c,bool english_request,MdSurfaceSpan *goal)
{
    if (english_request)
        return take_specialized_phrase(&c,"to assess") && specialized_quote(&c,goal) && c.at==c.end;
    if (take_phrase(&c,"ではなぜ")) return relation_question_tail(c,"のか説明して",goal);
    return (take_phrase(&c,"をもとに") || take_phrase(&c,"から")) && whether_relation_question(c,goal);
}

static bool document_relation_request(const char *text,size_t bytes,bool single_allowed,QuoteMode quotes,
                                      bool named_independent,MdSurfaceDocument *out)
{
    Token tokens[TOKEN_LIMIT];
    size_t count=tokenize_quoted(text,bytes,tokens,TOKEN_LIMIT,true,true,true,true,true,true,
                                 0u,0u,false,quotes,NULL);
    if (!count) return false;
    if (tokens[count-1u].kind==STOP || tokens[count-1u].kind==QUERY) --count;
    Cursor c={.source=text,.tokens=tokens,.end=count};
    bool single_english=single_allowed && take_specialized_phrase(&c,"use document");
    bool independent_english=!single_english && named_independent && take_specialized_phrase(&c,"use documents");
    bool english_request=single_english || independent_english || take_specialized_phrase(&c,"relate documents");
    if (!english_request && !take_phrase(&c,"資料")) return false;
    MdSurface request={.kind=MD_SURFACE_SPECIALIZED,.operation="資料関係照合",.span={0,bytes},
                       .object_kind=MD_SURFACE_TARGET_TEXT,.comparison_kind=MD_SURFACE_TARGET_TEXT};
    size_t max=sizeof request.fields/sizeof *request.fields;
    for (;;) {
        if (request.amount==max || !specialized_quote(&c,&request.fields[request.amount]))
            return false;
        ++request.amount;
        if (!(english_request ? take_word(&c,"and") : take_phrase(&c,"と"))) break;
        if (named_independent && !english_request) (void)take_phrase(&c,"資料");
    }
    if (request.amount==1u && single_allowed && (single_english || !english_request)) {
        if (!local_relation_question(c,english_request,&request)) return false;
        *out=(MdSurfaceDocument){.count=1,.clauses={request}};
        return true;
    }
    if (named_independent && request.amount>1u && (independent_english || !english_request) &&
        independent_relation_question(c,independent_english,&request.object)) {
        request.referenced_operation="指定資料別";
        request.comparison_kind=MD_SURFACE_TARGET_NONE;
        *out=(MdSurfaceDocument){.count=1,.clauses={request}};
        return true;
    }
    if (request.amount<2u || single_english || independent_english || quotes==QUOTE_RELATION) return false;
    if (english_request) {
        (void)take(&c,COMMA);
        if (!take_specialized_phrase(&c,"then explain whether") ||
            !specialized_quote(&c,&request.object) || !take_word(&c,"in") ||
            !specialized_quote(&c,&request.comparison) || c.at!=c.end) return false;
    } else {
        if (!take_phrase(&c,"を結び付けて") && !take_phrase(&c,"を結びつけて")) return false;
        (void)take(&c,COMMA);
        if (!take_phrase(&c,"資料") || !specialized_quote(&c,&request.comparison)) return false;
        if (take_phrase(&c,"の")) {
            if (!specialized_quote(&c,&request.object) ||
                !take_phrase(&c,"かどうか説明して") || c.at!=c.end) return false;
        } else if (take_phrase(&c,"でいう")) {
            if (!relation_question_tail(c,"かどうか説明して",&request.object)) return false;
        } else return false;
    }
    *out=(MdSurfaceDocument){.count=1,.clauses={request}};
    return true;
}

static bool md_surface_parse_c70_r13(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    return document_relation_request(text,bytes,false,QUOTE_FLAT,false,out) || parse_c70_research(text,bytes,false,out);
}

static bool md_surface_parse_c70_r14(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    return document_relation_request(text,bytes,false,QUOTE_FLAT,false,out) || parse_c70_research(text,bytes,true,out);
}

static bool md_surface_parse_c70_r16(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    return document_relation_request(text,bytes,true,QUOTE_FLAT,false,out) || parse_c70_research(text,bytes,true,out);
}

static bool registered_relation_request(const char *text,size_t bytes,QuoteMode quotes,MdSurfaceDocument *out)
{
    Token tokens[TOKEN_LIMIT];
    size_t count=tokenize_quoted(text,bytes,tokens,TOKEN_LIMIT,true,true,true,true,true,true,
                                 0u,0u,false,quotes,NULL);
    if (!count) return false;
    if (tokens[count-1u].kind==STOP || tokens[count-1u].kind==QUERY) --count;
    Cursor c={.source=text,.tokens=tokens,.end=count};
    MdSurface request={.kind=MD_SURFACE_SPECIALIZED,.operation="資料関係照合",.span={0,bytes},
                       .object_kind=MD_SURFACE_TARGET_TEXT};
    if (take_phrase(&c,"登録資料から")) {
        request.referenced_operation="登録資料";
        if (!whether_relation_question(c,&request.object)) return false;
    } else if (take_phrase(&c,"この資料から")) {
        request.referenced_operation="唯一資料";
        if (!specialized_quote(&c,&request.object) || !take_phrase(&c,"を検討して") ||
            c.at!=c.end) return false;
    } else if (take_word(&c,"assess") && specialized_quote(&c,&request.object) &&
               take_specialized_phrase(&c,"in each registered document") && c.at==c.end) {
        request.referenced_operation="登録資料";
    } else {
        c=(Cursor){.source=text,.tokens=tokens,.end=count};
        if (!take_specialized_phrase(&c,"use this document to assess") ||
            !specialized_quote(&c,&request.object) || c.at!=c.end) return false;
        request.referenced_operation="唯一資料";
    }
    *out=(MdSurfaceDocument){.count=1,.clauses={request}};
    return true;
}

static bool md_surface_parse_c70_r17(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    return registered_relation_request(text,bytes,QUOTE_FLAT,out);
}

typedef enum { ALGEBRA_EXPRESSION, ALGEBRA_VARIABLE, ALGEBRA_BINDINGS, ALGEBRA_EQUATION } AlgebraForm;

static bool algebra_space(char ch)
{
    return ch==' ' || ch=='\t' || ch=='\r' || ch=='\n';
}

static size_t algebra_gap(const char *text, size_t at, size_t end)
{
    if (at==end) return 0;
    if (algebra_space(text[at])) return 1u;
    return end-at>=3u && !memcmp(text+at,"　",3u) ? 3u : 0u;
}

static MdSurfaceSpan algebra_trim(const char *text, MdSurfaceSpan raw)
{
    size_t width;
    while ((width=algebra_gap(text,raw.begin,raw.end))!=0)
        raw.begin+=width;
    while (raw.begin<raw.end) {
        if (algebra_space(text[raw.end-1u])) --raw.end;
        else if (raw.end-raw.begin>=3u && !memcmp(text+raw.end-3u,"　",3u)) raw.end-=3u;
        else break;
    }
    return raw;
}

static bool algebra_tail(const char *text, MdSurfaceSpan *raw, const char *suffix)
{
    size_t width=strlen(suffix);
    if (raw->end-raw->begin<width || memcmp(text+raw->end-width,suffix,width)) return false;
    raw->end-=width;
    *raw=algebra_trim(text,*raw);
    return true;
}

static bool algebra_marker(const char *text, MdSurfaceSpan raw, const char *const *markers,
                            size_t count, bool words, MdSurfaceSpan *left, MdSurfaceSpan *right)
{
    bool found=false;
    size_t depth=0;
    for (size_t at=raw.begin;at<raw.end;++at) {
        if (text[at]=='(') {++depth;continue;}
        if (text[at]==')') {if (depth) --depth;continue;}
        if (depth || at==raw.begin) continue;
        for (size_t i=0;i<count;++i) {
            size_t width=strlen(markers[i]);
            if (raw.end-at<=width || !phrase_is(text+at,width,markers[i]) ||
                (words && !algebra_gap(text,at+width,raw.end))) continue;
            MdSurfaceSpan before=algebra_trim(text,(MdSurfaceSpan){raw.begin,at});
            if (words && before.end==at) continue;
            MdSurfaceSpan after=algebra_trim(text,(MdSurfaceSpan){at+width,raw.end});
            if (before.end==before.begin || after.end==after.begin) continue;
            *left=before;
            *right=after;
            found=true;
        }
    }
    return found;
}

static void algebra_surface(MdSurfaceDocument *out,size_t bytes,const char *operation,
                             MdSurfaceSpan formula,MdSurfaceSpan operand)
{
    *out=(MdSurfaceDocument){.count=1,.clauses={{.kind=MD_SURFACE_SPECIALIZED,.span={0,bytes},
        .operation="厳密代数",.referenced_operation=operation,.object_kind=MD_SURFACE_TARGET_TEXT,
        .object=formula,.comparison_kind=operand.end ? MD_SURFACE_TARGET_TEXT : MD_SURFACE_TARGET_NONE,
        .comparison=operand}}};
}

static bool algebra_payload(const char *text, MdSurfaceSpan raw, AlgebraForm form, bool ja_form,
                             MdSurfaceSpan *expression, MdSurfaceSpan *operand)
{
    *operand=(MdSurfaceSpan){0};
    if (form==ALGEBRA_EQUATION) {
        static const char *const endings[]={"を解いてください","を求めてください","を解いて","を求めて","を解け"};
        if (ja_form) for (size_t i=0;i<sizeof endings/sizeof *endings;++i)
            if (algebra_tail(text,&raw,endings[i])) break;
        const char *at=memchr(text+raw.begin,'=',raw.end-raw.begin);
        if (!at) return false;
        size_t position=(size_t)(at-text);
        if (memchr(at+1,'=',raw.end-position-1u)) return false;
        *expression=algebra_trim(text,(MdSurfaceSpan){raw.begin,position});
        *operand=algebra_trim(text,(MdSurfaceSpan){position+1u,raw.end});
        return expression->begin<expression->end && operand->begin<operand->end;
    }
    if (form==ALGEBRA_BINDINGS) {
        static const char *const markers[]={"代入","at"};
        if (ja_form && !algebra_tail(text,&raw,"を計算してください"))
            (void)algebra_tail(text,&raw,"を計算して");
        return algebra_marker(text,raw,markers,sizeof markers/sizeof *markers,true,expression,operand);
    }
    static const char *const markers[]={"変数","variable"};
    if (algebra_marker(text,raw,markers,sizeof markers/sizeof *markers,true,expression,operand)) return true;
    *expression=raw;
    return form==ALGEBRA_EXPRESSION && raw.begin<raw.end;
}

static bool algebra_request(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    if (!text || !bytes || bytes>MD_TEXT_LIMIT || memchr(text,'\0',bytes) || !md_utf8_valid(text,bytes))
        return false;
    MdSurfaceSpan request=algebra_trim(text,(MdSurfaceSpan){0,bytes});
    (void)algebra_tail(text,&request,"。");
    static const struct {
        const char *word,*operation;
        AlgebraForm form;
        bool ja_form;
    } heads[]={
        {"評価","多項式評価",ALGEBRA_BINDINGS,true},
        {"evaluate-polynomial","多項式評価",ALGEBRA_BINDINGS,false}, {"evaluate","多項式評価",ALGEBRA_BINDINGS,false},
        {"簡約","多項式簡約",ALGEBRA_EXPRESSION,true}, {"整理","多項式簡約",ALGEBRA_EXPRESSION,true},
        {"simplify","多項式簡約",ALGEBRA_EXPRESSION,false},
        {"微分","多項式微分",ALGEBRA_VARIABLE,true}, {"derivative","多項式微分",ALGEBRA_VARIABLE,false},
        {"differentiate","多項式微分",ALGEBRA_VARIABLE,false},
        {"積分","多項式積分",ALGEBRA_VARIABLE,true}, {"integral","多項式積分",ALGEBRA_VARIABLE,false},
        {"integrate","多項式積分",ALGEBRA_VARIABLE,false},
        {"一次方程式","一次方程式",ALGEBRA_EQUATION,true}, {"solve-linear","一次方程式",ALGEBRA_EQUATION,false},
        {"二次方程式","二次方程式",ALGEBRA_EQUATION,true}, {"solve-quadratic","二次方程式",ALGEBRA_EQUATION,false}
    };
    for (size_t i=0;i<sizeof heads/sizeof *heads;++i) {
        size_t width=strlen(heads[i].word), start=request.begin+width;
        if (start>=request.end || !phrase_is(text+request.begin,width,heads[i].word)) continue;
        bool separated=algebra_gap(text,start,request.end)!=0;
        MdSurfaceSpan raw=algebra_trim(text,(MdSurfaceSpan){start,request.end});
        if (heads[i].form==ALGEBRA_EQUATION && raw.begin<raw.end) {
            if (text[raw.begin]==':') {++raw.begin;separated=true;}
            else if (raw.end-raw.begin>=3u && !memcmp(text+raw.begin,"：",3u)) {
                raw.begin+=3u;
                separated=true;
            }
            separated|=heads[i].ja_form;
        }
        if (!separated) continue;
        MdSurfaceSpan expression,operand;
        if (!algebra_payload(text,algebra_trim(text,raw),heads[i].form,heads[i].ja_form,&expression,&operand))
            return false;
        algebra_surface(out,bytes,heads[i].operation,expression,operand);
        return true;
    }
    static const struct { const char *ending,*operation; } tails[]={
        {"で微分してください","多項式微分"},{"で微分して","多項式微分"},{"で微分せよ","多項式微分"},{"で微分","多項式微分"},
        {"で積分してください","多項式積分"},{"で積分して","多項式積分"},{"で積分せよ","多項式積分"},{"で積分","多項式積分"}
    };
    static const char *const object[]={"を"};
    for (size_t i=0;i<sizeof tails/sizeof *tails;++i) {
        MdSurfaceSpan raw=request, expression,operand;
        if (!algebra_tail(text,&raw,tails[i].ending)) continue;
        if (!algebra_marker(text,raw,object,1u,false,&expression,&operand)) return false;
        algebra_surface(out,bytes,tails[i].operation,expression,operand);
        return true;
    }
    return false;
}

static bool md_surface_parse_c70_r18(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    return algebra_request(text,bytes,out);
}

static bool analysis_take(const char *text,MdSurfaceSpan *raw,const char *phrase)
{
    size_t bytes=strlen(phrase);
    if (raw->end-raw->begin<bytes || !phrase_is(text+raw->begin,bytes,phrase)) return false;
    raw->begin+=bytes;
    return true;
}

static bool analysis_array(const char *text,MdSurfaceSpan *raw,unsigned max_depth,MdSurfaceSpan *field)
{
    *raw=algebra_trim(text,*raw);
    if (raw->begin==raw->end || text[raw->begin]!='[') return false;
    unsigned depth=0;
    bool quoted=false, escaped=false;
    for (size_t at=raw->begin;at<raw->end;++at) {
        char ch=text[at];
        if (quoted) {
            if (!escaped && ch=='"') quoted=false;
            escaped=!escaped && ch=='\\';
        } else if (ch=='"') quoted=true;
        else if (ch=='[') {
            if (++depth>max_depth) return false;
        } else if (ch==']') {
            if (--depth==0u) {
                *field=(MdSurfaceSpan){raw->begin,at+1u};
                raw->begin=at+1u;
                return true;
            }
        }
    }
    return false;
}

static bool analysis_label(const char *text,MdSurfaceSpan *raw,const char *label,bool ja_form)
{
    *raw=algebra_trim(text,*raw);
    if (!analysis_take(text,raw,label) || raw->begin==raw->end ||
        (!ja_form && !algebra_gap(text,raw->begin,raw->end) && text[raw->begin]!=':')) return false;
    *raw=algebra_trim(text,*raw);
    (void)analysis_take(text,raw,":");
    return true;
}

static bool analysis_digit(char ch)
{
    return ch>='0' && ch<='9';
}

static bool analysis_number(const char *text,MdSurfaceSpan *raw,MdSurfaceSpan *field)
{
    *raw=algebra_trim(text,*raw);
    size_t start=raw->begin, at=start, end=raw->end;
    if (at<end && text[at]=='-') ++at;
    if (at==end || !analysis_digit(text[at])) return false;
    if (text[at++]!='0') while (at<end && analysis_digit(text[at])) ++at;
    if (at<end && text[at]=='.') {
        size_t fraction=++at;
        while (at<end && analysis_digit(text[at])) ++at;
        if (at==fraction) return false;
    }
    if (at<end && (text[at]=='e' || text[at]=='E')) {
        ++at;
        if (at<end && (text[at]=='+' || text[at]=='-')) ++at;
        size_t exponent=at;
        while (at<end && analysis_digit(text[at])) ++at;
        if (at==exponent) return false;
    }
    *field=(MdSurfaceSpan){start,at};
    raw->begin=at;
    return true;
}

static bool analysis_list(const char *text,MdSurfaceSpan *raw,MdSurfaceSpan *field)
{
    if (!analysis_number(text,raw,field)) return false;
    for (;;) {
        *raw=algebra_trim(text,*raw);
        if (!(analysis_take(text,raw,",") || analysis_take(text,raw,"、") || analysis_take(text,raw,"，")))
            return true;
        MdSurfaceSpan next;
        if (!analysis_number(text,raw,&next)) return false;
        field->end=next.end;
    }
}

static bool analysis_ending(const char *text,MdSurfaceSpan raw,const char *verb)
{
    raw=algebra_trim(text,raw);
    if (!analysis_take(text,&raw,verb)) return false;
    (void)analysis_take(text,&raw,"ください");
    return raw.begin==raw.end;
}

static bool analysis_conversational(const char *text,MdSurfaceSpan raw,MdSurface *clause)
{
    const char *start=text+raw.begin;
    size_t bytes=raw.end-raw.begin;
    if (memchr(start,'\r',bytes) || memchr(start,'\n',bytes)) return false;
    if (analysis_take(text,&raw,"値が")) {
        if (!analysis_list(text,&raw,&clause->fields[0]) || !analysis_take(text,&raw,"で")) return false;
        raw=algebra_trim(text,raw);
        if (analysis_take(text,&raw,"、")) raw=algebra_trim(text,raw);
        if (!analysis_take(text,&raw,"重みが") || !analysis_list(text,&raw,&clause->fields[1]) ||
            !analysis_ending(text,raw,"のときの期待値を求めて")) return false;
        clause->amount=2u;
        clause->referenced_operation="列挙";
        return true;
    }
    if (!analysis_take(text,&raw,"前回の分布で")) return false;
    raw=algebra_trim(text,raw);
    if (analysis_take(text,&raw,"、")) raw=algebra_trim(text,raw);
    if (!analysis_take(text,&raw,"値が") || !analysis_number(text,&raw,&clause->fields[0]) ||
        !analysis_ending(text,raw,"になる確率を求めて")) return false;
    clause->amount=1u;
    clause->referenced_operation="前回分布";
    clause->object_kind=MD_SURFACE_TARGET_LATEST_JUDGMENT;
    return true;
}

typedef enum { ANALYSIS_SYSTEM, ANALYSIS_WEIGHTS, ANALYSIS_MOMENTS, ANALYSIS_EVENT } AnalysisArrayForm;

static bool analysis_bracket_fields(const char *text,MdSurfaceSpan raw,AnalysisArrayForm form,
                                     bool ja_form,bool allow_single_equation,MdSurface *clause)
{
    raw=algebra_trim(text,raw);
    if (analysis_take(text,&raw,":") || analysis_take(text,&raw,"：")) raw=algebra_trim(text,raw);
    MdSurfaceSpan equation_text=raw;
    if (!analysis_array(text,&raw,form==ANALYSIS_SYSTEM ? 2u : 1u,&clause->fields[0])) {
        if (form!=ANALYSIS_SYSTEM) return false;
        equation_text=algebra_trim(text,equation_text);
        if (ja_form) {
            static const char *const endings[]={"を解いてください","を求めてください","を解いて","を求めて","を解け"};
            for (size_t i=0;i<sizeof endings/sizeof *endings;++i)
                if (algebra_tail(text,&equation_text,endings[i])) break;
        } else {
            (void)algebra_tail(text,&equation_text,"solve");
            (void)algebra_tail(text,&equation_text,"find");
        }
        size_t equations=0,start=equation_text.begin;
        for (size_t at=equation_text.begin;at<=equation_text.end;) {
            bool end=at==equation_text.end;
            size_t separator=0;
            if (!end) {
                if (text[at]=='\n' || text[at]=='\r' || text[at]==';') separator=1u;
                else if (equation_text.end-at>=3u && !memcmp(text+at,"；",3u)) separator=3u;
            }
            if (!end && !separator) {++at;continue;}
            MdSurfaceSpan row=algebra_trim(text,(MdSurfaceSpan){start,at});
            if (row.begin<row.end) {
                size_t split=row.end,equal_width=0;
                for (size_t pos=row.begin;pos<row.end;++pos) {
                    size_t width=text[pos]=='=' ? 1u : row.end-pos>=3u && !memcmp(text+pos,"＝",3u) ? 3u : 0u;
                    if (!width) continue;
                    if (split!=row.end) return false;
                    split=pos; equal_width=width; pos+=width-1u;
                }
                if (!equal_width || algebra_trim(text,(MdSurfaceSpan){row.begin,split}).begin==split ||
                    algebra_trim(text,(MdSurfaceSpan){split+equal_width,row.end}).begin==row.end) return false;
                if (++equations>16u) return false;
            }
            if (end) break;
            at+=separator;
            if (text[at-1u]=='\r' && at<equation_text.end && text[at]=='\n') ++at;
            start=at;
        }
        if ((!allow_single_equation && equations<2u) || !equations ||
            equation_text.begin==equation_text.end) return false;
        clause->operation="連立一次方程式";
        clause->referenced_operation="自然式";
        clause->fields[0]=equation_text;
        clause->amount=1u;
        return true;
    }
    clause->amount=1u;
    if (form==ANALYSIS_SYSTEM) {
        raw=algebra_trim(text,raw);
        if (!analysis_take(text,&raw,"=") || !analysis_array(text,&raw,1u,&clause->fields[1])) return false;
        clause->operation="連立一次方程式";
        clause->amount=2u;
        raw=algebra_trim(text,raw);
        size_t tail=raw.end-raw.begin;
        return !tail || analysis_ending(text,raw,"を解いて") ||
               phrase_is(text+raw.begin,tail,"を求めて") || phrase_is(text+raw.begin,tail,"を解け");
    }
    if (form==ANALYSIS_MOMENTS || form==ANALYSIS_EVENT) {
        if (!analysis_label(text,&raw,ja_form ? "重み" : "weights",ja_form) ||
            !analysis_array(text,&raw,1u,&clause->fields[1])) return false;
        clause->amount=2u;
        if (form==ANALYSIS_EVENT) {
            if (!analysis_label(text,&raw,ja_form ? "事象値" : "values",ja_form) ||
                !analysis_array(text,&raw,1u,&clause->fields[2])) return false;
            clause->amount=3u;
        }
    }
    if (ja_form) return analysis_ending(text,raw,form==ANALYSIS_WEIGHTS ? "を正規化して" : "を計算して");
    return algebra_trim(text,raw).begin==raw.end;
}

static bool analysis_bracket_request(const char *text,MdSurfaceSpan raw,bool allow_single_equation,
                                     MdSurface *clause)
{
    static const struct { const char *head; AnalysisArrayForm form; bool ja_form; } shapes[]={
        {"連立方程式",ANALYSIS_SYSTEM,true},{"linear system",ANALYSIS_SYSTEM,false},
        {"確率分布",ANALYSIS_WEIGHTS,true},{"normalize-probabilities",ANALYSIS_WEIGHTS,false},
        {"期待値",ANALYSIS_MOMENTS,true},{"expected-value",ANALYSIS_MOMENTS,false},
        {"事象確率",ANALYSIS_EVENT,true},{"event-probability",ANALYSIS_EVENT,false}
    };
    for (size_t i=0;i<sizeof shapes/sizeof *shapes;++i)
        if (analysis_take(text,&raw,shapes[i].head))
            return analysis_bracket_fields(text,raw,shapes[i].form,shapes[i].ja_form,
                                           allow_single_equation,clause);
    return false;
}

static bool analysis_request(const char *text,size_t bytes,bool allow_single_equation,
                             MdSurfaceDocument *out)
{
    if (!text || !bytes || bytes>MD_TEXT_LIMIT || memchr(text,'\0',bytes) || !md_utf8_valid(text,bytes))
        return false;
    MdSurfaceSpan raw=algebra_trim(text,(MdSurfaceSpan){0,bytes});
    while (algebra_tail(text,&raw,"。") || algebra_tail(text,&raw,".") ||
           algebra_tail(text,&raw,"！") || algebra_tail(text,&raw,"!") ||
           algebra_tail(text,&raw,"？") || algebra_tail(text,&raw,"?")) {}
    MdSurface clause={.kind=MD_SURFACE_SPECIALIZED,.span={0,bytes},.operation="有限分布",
                      .referenced_operation="配列",.object_kind=MD_SURFACE_TARGET_TEXT};
    if (!analysis_bracket_request(text,raw,allow_single_equation,&clause) &&
        !analysis_conversational(text,raw,&clause)) return false;
    if (clause.object_kind==MD_SURFACE_TARGET_TEXT)
        clause.object=(MdSurfaceSpan){clause.fields[0].begin,clause.fields[clause.amount-1u].end};
    *out=(MdSurfaceDocument){.count=1,.clauses={clause}};
    return true;
}

static bool md_surface_parse_c70_r19(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    return analysis_request(text,bytes,false,out);
}

static bool md_surface_parse_c70_r126(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    return analysis_request(text,bytes,true,out);
}

static bool premise_quote(const char *text,MdSurfaceSpan *raw,bool nested,MdSurfaceSpan *span)
{
    *raw=algebra_trim(text,*raw);
    if (raw->begin==raw->end) return false;
    size_t at=raw->begin;
    uint32_t close=closing_quote(rune(text,&at));
    if (!close || !read_quote(text,raw->end,&at,close,nested ? QUOTE_PREMISE : QUOTE_DOCUMENT_NAME,span) ||
        algebra_trim(text,*span).begin==span->end) return false;
    raw->begin=at;
    return true;
}

static bool premise_names(const char *text,MdSurfaceSpan *raw,bool ja_form,MdSurface *request)
{
    size_t max=sizeof request->fields/sizeof *request->fields;
    do {
        *raw=algebra_trim(text,*raw);
        if (request->amount==max || (ja_form && !analysis_take(text,raw,"資料")) ||
            !premise_quote(text,raw,false,&request->fields[request->amount])) return false;
        MdSurfaceSpan name=request->fields[request->amount];
        for (size_t i=0;i<request->amount;++i) {
            MdSurfaceSpan previous=request->fields[i];
            if (name.end-name.begin==previous.end-previous.begin &&
                !memcmp(text+name.begin,text+previous.begin,name.end-name.begin)) return false;
        }
        ++request->amount;
        *raw=algebra_trim(text,*raw);
    } while (analysis_take(text,raw,ja_form ? "と" : "and"));
    return true;
}

static bool premise_sentence(const char *text,MdSurfaceSpan raw,bool proof_scope,MdSurface *request)
{
    if (proof_scope) {
        MdSurfaceSpan direct=raw;
        if (analysis_take(text,&direct,"use this document to assess") &&
            premise_quote(text,&direct,true,&request->object) &&
            algebra_trim(text,direct).begin==direct.end) {
            request->referenced_operation="一資料前提";
            return true;
        }
    }
    if (analysis_take(text,&raw,"assess")) {
        if (!premise_quote(text,&raw,true,&request->object)) return false;
        raw=algebra_trim(text,raw);
        if (analysis_take(text,&raw,"using all documents"))
            raw=algebra_trim(text,raw);
        else if (proof_scope && analysis_take(text,&raw,"using this document")) {
            request->referenced_operation="一資料前提";
            raw=algebra_trim(text,raw);
        }
        else if (!analysis_take(text,&raw,"using documents") || !premise_names(text,&raw,false,request))
            return false;
        return (analysis_take(text,&raw,"as premises") ||
                (proof_scope && analysis_take(text,&raw,"as a premise"))) && raw.begin==raw.end;
    }
    if (proof_scope && analysis_take(text,&raw,"この資料から"))
        request->referenced_operation="一資料前提";
    else if (!analysis_take(text,&raw,"全資料から") &&
             (!premise_names(text,&raw,true,request) || !analysis_take(text,&raw,"から"))) return false;
    if (!premise_quote(text,&raw,true,&request->object)) return false;
    raw=algebra_trim(text,raw);
    static const char *const endings[]={"は言える","と言える","は正しい","を検証して","を判定して","を検討して"};
    /* The existing single-document 検討 form uses local scope. */
    size_t end_count=sizeof endings/sizeof *endings-(!proof_scope && request->amount==1u ? 1u : 0u);
    for (size_t i=0;i<end_count;++i)
        if (phrase_is(text+raw.begin,raw.end-raw.begin,endings[i])) return true;
    return false;
}

static bool formal_premise_request(const char *text,size_t bytes,bool proof_scope,MdSurfaceDocument *out)
{
    if (!text || !bytes || bytes>MD_TEXT_LIMIT || memchr(text,'\0',bytes) || !md_utf8_valid(text,bytes))
        return false;
    /* The request selects one closed set; a trailing instruction must not
       become part of it or be accepted as part of a compound action. */
    if (memchr(text,'\r',bytes) || memchr(text,'\n',bytes)) return false;
    MdSurfaceSpan raw=algebra_trim(text,(MdSurfaceSpan){0,bytes});
    while (algebra_tail(text,&raw,"。") || algebra_tail(text,&raw,".") ||
           algebra_tail(text,&raw,"！") || algebra_tail(text,&raw,"!") ||
           algebra_tail(text,&raw,"？") || algebra_tail(text,&raw,"?")) {}
    MdSurface request={.kind=MD_SURFACE_SPECIALIZED,.operation="資料関係照合",.span={0,bytes},
                       .object_kind=MD_SURFACE_TARGET_TEXT,.referenced_operation="前提集合"};
    if (!premise_sentence(text,raw,proof_scope,&request)) return false;
    *out=(MdSurfaceDocument){.count=1,.clauses={request}};
    return true;
}

static bool md_surface_parse_c70_r20(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    return formal_premise_request(text,bytes,false,out);
}

static bool md_surface_parse_c70_r23(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    if (!text || !bytes || bytes>MD_TEXT_LIMIT || memchr(text,'\0',bytes) || !md_utf8_valid(text,bytes))
        return false;
    return registered_relation_request(text,bytes,QUOTE_RELATION,out) ||
           document_relation_request(text,bytes,true,QUOTE_RELATION,false,out);
}

typedef enum { SOURCE_COLUMNS, SOURCE_JSON_KEYS, SOURCE_JSON_POINTER, SOURCE_QUOTED } SourceArguments;

typedef struct {
    const char *operation, *ja_inline, *ja_attachment, *ja_between, *ja_action, *en_command;
    const char *en_between, *en_action;
    size_t columns;
    bool attachment_only, allow_json_result;
    SourceArguments arguments;
} SourceRequest;

static const SourceRequest json_table_group={
    .operation="JSON集計",.ja_inline="json表の",.ja_attachment="のjson表の",.ja_between="ごとに",
    .ja_action="の統計量を計算して",.en_command="json-table-group-statistics",.columns=2u
};
static const SourceRequest json_table_join={
    .operation="JSON内部結合",.ja_inline="json表を",.ja_attachment="のjson表を",.ja_between="と",
    .ja_action="で内部結合して",.en_command="json-table-inner-join",.columns=2u
};
static const SourceRequest csv_table_compare={
    .operation="CSV表比較",.ja_attachment="のcsvを列",.ja_action="で比較して",
    .en_command="csv-compare-by",.columns=1u,.attachment_only=true
};
static const SourceRequest json_table_compare={
    .operation="JSON表比較",.ja_inline="json表を列",.ja_attachment="のjson表を列",
    .ja_action="で比較して",.en_command="json-table-compare",.columns=1u
};
static const SourceRequest json_structure_compare={
    .operation="JSON構造比較",.ja_inline="jsonを比較して",.ja_attachment="のjsonを比較して",
    .en_command="json-compare",.allow_json_result=true
};
static const SourceRequest json_object_project={
    .operation="JSONオブジェクト抽出",.ja_inline="jsonオブジェクトからフィールド",
    .ja_attachment="のjsonオブジェクトからフィールド",.ja_action="を抽出して",
    .en_command="json-object-project",.allow_json_result=true,.arguments=SOURCE_JSON_KEYS
};
static const SourceRequest json_array_statistics={
    .operation="JSON配列統計",.ja_inline="jsonの配列",.ja_attachment="のjsonの配列",
    .ja_action="の統計量を計算して",.en_command="json-statistics",
    .allow_json_result=true,.arguments=SOURCE_JSON_POINTER
};
static const SourceRequest json_table_transforms[]={
    {.operation="JSON表列選択",.ja_inline="json表の列",.ja_attachment="のjson表の列",
     .ja_action="を選択して",.en_command="json-table-select",.columns=1u,.arguments=SOURCE_QUOTED},
    {.operation="JSON表列抽出",.ja_inline="json表から列",.ja_attachment="のjson表から列",
     .ja_action="を抽出して",.en_command="json-table-project",.arguments=SOURCE_JSON_KEYS},
    {.operation="JSON表行選択",.ja_inline="json表の列",.ja_attachment="のjson表の列",
     .ja_between="が値",.ja_action="の行を選択して",.en_command="json-table-filter",.en_between="equals",
     .columns=2u,.arguments=SOURCE_QUOTED},
    {.operation="JSON表昇順整列",.ja_inline="json表の列",.ja_attachment="のjson表の列",
     .ja_action="を昇順に並べ替えて",.en_command="json-table-sort",.en_action="ascending",
     .columns=1u,.arguments=SOURCE_QUOTED},
    {.operation="JSON表降順整列",.ja_inline="json表の列",.ja_attachment="のjson表の列",
     .ja_action="を降順に並べ替えて",.en_command="json-table-sort",.en_action="descending",
     .columns=1u,.arguments=SOURCE_QUOTED},
    {.operation="JSON表件数集計",.ja_inline="json表を列",.ja_attachment="のjson表を列",
     .ja_action="で件数集計して",.en_command="json-table-count-by",.columns=1u,.arguments=SOURCE_QUOTED}
};

static bool table_header_space(const char *text,MdSurfaceSpan *raw)
{
    size_t start=raw->begin;
    while (raw->begin<raw->end && (text[raw->begin]==' ' || text[raw->begin]=='\t')) ++raw->begin;
    return raw->begin!=start;
}

static bool table_column(const char *text,MdSurfaceSpan *raw,bool ja_form,MdSurfaceSpan *field)
{
    size_t at=raw->begin;
    if (at==raw->end) return false;
    uint32_t open=rune(text,&at);
    if (open!=(ja_form ? 0x300cu : '"') ||
        !read_quote(text,raw->end,&at,closing_quote(open),QUOTE_FLAT,field) ||
        (ja_form && field->begin==field->end)) return false;
    raw->begin=at;
    return true;
}

static bool json_source_selector(const char *text,MdSurfaceSpan *raw,SourceArguments kind,
                                 bool ja_form,MdSurfaceSpan *field)
{
    *raw=algebra_trim(text,*raw);
    if (raw->begin==raw->end) return false;
    size_t begin=raw->begin;
    if (kind==SOURCE_JSON_KEYS) {
        if (!analysis_array(text,raw,1u,field)) return false;
    } else if (text[begin]=='"') {
        if (!table_column(text,raw,false,field)) return false;
        *field=(MdSurfaceSpan){begin,raw->begin};
    } else if (kind==SOURCE_QUOTED) {
        size_t at=begin;
        if (!ja_form || rune(text,&at)!=0x300cu ||
            !read_quote(text,raw->end,&at,0x300du,QUOTE_FLAT,field)) return false;
        *field=(MdSurfaceSpan){begin,at};
        raw->begin=at;
        return true;
    } else if (ja_form) {
        return table_column(text,raw,true,field) && text[field->begin]=='/';
    } else {
        if (text[begin]!='/') return false;
        while (raw->begin<raw->end && !algebra_gap(text,raw->begin,raw->end)) {
            MdSurfaceSpan rest=*raw;
            if (analysis_take(text,&rest,":") || analysis_take(text,&rest,"：")) break;
            (void)rune(text,&raw->begin);
        }
        *field=(MdSurfaceSpan){begin,raw->begin};
        return true;
    }
    MdJson selected;
    if (!md_json_parse_document(&selected,text+field->begin,field->end-field->begin,NULL)) return false;
    if (kind!=SOURCE_JSON_KEYS) return selected.nodes[0].kind==MD_JSON_STRING;
    for (int item=selected.nodes[0].child;item>=0;item=selected.nodes[item].next)
        if (selected.nodes[item].kind!=MD_JSON_STRING) return false;
    return true;
}

static bool source_argument(const char *text,MdSurfaceSpan *raw,const SourceRequest *shape,
                            bool ja_form,MdSurfaceSpan *field)
{
    return shape->arguments==SOURCE_COLUMNS ? table_column(text,raw,ja_form,field) :
        json_source_selector(text,raw,shape->arguments,ja_form,field);
}

static bool source_argument_gap(const char *text,MdSurfaceSpan *raw,const char *connector)
{
    return table_header_space(text,raw) &&
        (!connector || (analysis_take(text,raw,connector) && table_header_space(text,raw)));
}

static bool source_arguments(const char *text,MdSurfaceSpan *raw,const SourceRequest *shape,
                             bool ja_form,MdSurface *request,bool *trailing_space)
{
    request->amount=shape->columns;
    if (shape->arguments==SOURCE_JSON_KEYS || shape->arguments==SOURCE_JSON_POINTER)
        request->amount=1u;
    if (request->amount && !source_argument(text,raw,shape,ja_form,&request->fields[0])) return false;
    if (request->amount==2u &&
        (!(ja_form ? analysis_take(text,raw,shape->ja_between) : source_argument_gap(text,raw,shape->en_between)) ||
         !source_argument(text,raw,shape,ja_form,&request->fields[1]))) return false;
    if (ja_form) {
        if (shape->ja_action && !analysis_take(text,raw,shape->ja_action)) return false;
        (void)analysis_take(text,raw,"ください");
    } else if (shape->en_action &&
               (!table_header_space(text,raw) || !analysis_take(text,raw,shape->en_action))) return false;
    bool separated=table_header_space(text,raw);
    if (trailing_space) *trailing_space=separated;
    return true;
}

static bool source_named_document(const char *text,MdSurfaceSpan *raw,bool ja_form,MdSurface *request)
{
    MdSurfaceSpan rest=*raw, name;
    if (!analysis_take(text,&rest,ja_form ? "資料" : "document") ||
        !premise_quote(text,&rest,false,&name)) return false;
    *raw=algebra_trim(text,rest);
    request->object_kind=MD_SURFACE_TARGET_TEXT;
    request->object=name;
    request->referenced_operation="資料名";
    return true;
}

static const char *const table_previous_japanese[]={"前回の","前の","直前の","その"};

static bool previous_table_prefix(const char *text,MdSurfaceSpan *raw)
{
    for (size_t i=0;i<sizeof table_previous_japanese/sizeof *table_previous_japanese;++i)
        if (analysis_take(text,raw,table_previous_japanese[i])) return true;
    return false;
}

static bool table_judgment_reference(Cursor source,MdSurface *out)
{
    source.profile.c70_revision=124u;
    source.profile.dialogue_revision=36u;
    MdSurface target={0};
    if (specialized_target(source,&target) &&
        (target.object_kind==MD_SURFACE_TARGET_JUDGMENT_ID ||
         (target.object_kind==MD_SURFACE_TARGET_LATEST_JUDGMENT && explicit_prior_result(source)))) {
        out->object_kind=target.object_kind;
        out->object=target.object;
        out->part_reference=target.part_reference;
    } else {
        /* A modifier and a table noun qualify the same preceding result. */
        (void)take(&source,DEFINITE);
        bool previous=take(&source,LAST) || take(&source,ANAPHOR);
        for (size_t i=0;!previous && i<sizeof table_previous_japanese/sizeof *table_previous_japanese;++i)
            previous=take_phrase(&source,table_previous_japanese[i]);
        if (!previous ||
            (!take_specialized_phrase(&source,"json table") && !take_word(&source,"table") &&
             !take_folded_phrase(&source,"json表") && !take_phrase(&source,"表") && !take(&source,RESULT)) ||
            source.at!=source.end) return false;
        out->object_kind=MD_SURFACE_TARGET_LATEST_JUDGMENT;
    }
    out->table_result_reference=true;
    return true;
}

static bool json_result_reference(Cursor source,MdSurface *out,bool english_input)
{
    source.profile.c70_revision=124u;
    source.profile.dialogue_revision=36u;
    return specialized_result_target(source,out,english_input,false);
}

static bool source_attachment(const char *text,MdSurfaceSpan raw,const SourceRequest *shape,
                              bool ja_form,bool table_results,MdSurface *request)
{
    if (ja_form && table_results) {
        MdSurfaceSpan inherited=raw;
        if (previous_table_prefix(text,&inherited)) {
            MdSurfaceSpan fields=inherited;
            bool table=analysis_take(text,&fields,shape->ja_inline);
            if (!table && !strncmp(shape->ja_inline,"json",4u))
                table=analysis_take(text,&fields,shape->ja_inline+4u);
            if (table && source_arguments(text,&fields,shape,true,request,NULL) &&
                fields.begin==fields.end) {
                request->object_kind=MD_SURFACE_TARGET_LATEST_JUDGMENT;
                request->table_result_reference=true;
                return true;
            }
        }
    }
    if (source_named_document(text,&raw,ja_form,request)) {
        if (ja_form && (!analysis_take(text,&raw,shape->ja_attachment) ||
                        !source_arguments(text,&raw,shape,true,request,NULL)))
            return false;
        return raw.begin==raw.end;
    }
    MdSurfaceSpan operand=raw, arguments={0};
    if (ja_form && shape->arguments!=SOURCE_COLUMNS) {
        /* Only the document reference goes through the word tokenizer. The
           argument grammar consumes the following quoted keys or path. */
        for (size_t at=raw.begin;at<raw.end;) {
            MdSurfaceSpan tail={at,raw.end};
            if (at!=raw.begin && analysis_take(text,&tail,shape->ja_attachment)) {
                operand.end=at;
                arguments=tail;
                break;
            }
            uint32_t close=closing_quote(rune(text,&at));
            MdSurfaceSpan quoted;
            if (close && !read_quote(text,raw.end,&at,close,QUOTE_FLAT,&quoted)) return false;
        }
        if (!arguments.end) return false;
    }
    Token tokens[TOKEN_LIMIT];
    size_t count=tokenize(text+operand.begin,operand.end-operand.begin,tokens,true,true,true,true,true,true);
    if (!count) return false;
    Cursor c={.source=text+operand.begin,.tokens=tokens,.end=count};
    if (ja_form) {
        if (shape->arguments==SOURCE_COLUMNS) {
            for (size_t i=1u;i<count;++i) {
                if (tokens[i].kind==QUOTE) continue;
                MdSurfaceSpan tail={raw.begin+tokens[i].extent.begin,raw.end};
                if (!analysis_take(text,&tail,shape->ja_attachment)) continue;
                c.end=i;
                arguments=tail;
                break;
            }
        }
        if (!arguments.end) return false;
        if (!(shape->allow_json_result && json_result_reference(c,request,false)) &&
            !(table_results && table_judgment_reference(c,request)) && !conversion_document(c,request))
            return false;
        if (
            !source_arguments(text,&arguments,shape,true,request,NULL) || arguments.begin!=arguments.end) return false;
    } else {
        Cursor attached=c;
        (void)take(&attached,DEFINITE);
        if (take_specialized_phrase(&attached,"attached document") && attached.at==attached.end)
            request->object_kind=MD_SURFACE_TARGET_LATEST_DOCUMENT;
        else if (!(shape->allow_json_result && json_result_reference(c,request,true)) &&
                 !(table_results && table_judgment_reference(c,request)) && !conversion_document(c,request))
            return false;
    }
    if (!request->table_result_reference && !request->result_pointer.end &&
        request->object_kind!=MD_SURFACE_TARGET_LATEST_DOCUMENT &&
        request->object_kind!=MD_SURFACE_TARGET_DOCUMENT_ID) return false;
    if (request->object.end) {
        request->object.begin+=raw.begin;
        request->object.end+=raw.begin;
    }
    if (request->result_pointer.end) {
        request->result_pointer.begin+=raw.begin;
        request->result_pointer.end+=raw.begin;
    }
    return true;
}

static bool source_request_mode(const char *text,MdSurfaceSpan raw,const SourceRequest *shape,
                                bool table_results,MdSurface *request)
{
    MdSurfaceSpan rest=raw;
    bool ja_form=shape->ja_inline && analysis_take(text,&rest,shape->ja_inline);
    if (!ja_form && !analysis_take(text,&rest,shape->en_command)) {
        (void)(algebra_tail(text,&raw,"。") || algebra_tail(text,&raw,"."));
        return source_attachment(text,raw,shape,true,table_results,request);
    }
    bool separated=!ja_form && table_header_space(text,&rest);
    bool has_arguments=shape->columns || shape->arguments!=SOURCE_COLUMNS;
    if (!ja_form && has_arguments && !separated) return false;
    bool trailing_space;
    if (!source_arguments(text,&rest,shape,ja_form,request,&trailing_space)) return false;
    if (analysis_take(text,&rest,":") || analysis_take(text,&rest,"：")) {
        rest=algebra_trim(text,rest);
        if (shape->attachment_only || rest.begin==rest.end ||
            (shape->arguments==SOURCE_COLUMNS && shape->columns && text[rest.begin]!='{'))
            return false;
        request->object_kind=MD_SURFACE_TARGET_TEXT;
        request->object=rest;
        return true;
    }
    if (ja_form || !(has_arguments ? trailing_space : separated) ||
        !analysis_take(text,&rest,"from") || !table_header_space(text,&rest)) return false;
    (void)algebra_tail(text,&rest,".");
    return source_attachment(text,rest,shape,false,table_results,request);
}

static bool source_request(const char *text,MdSurfaceSpan raw,const SourceRequest *shape,MdSurface *request)
{
    return source_request_mode(text,raw,shape,false,request);
}

static bool table_compare_pair(const char *text,MdSurfaceSpan raw,bool result_refs,MdSurface *request)
{
    (void)(algebra_tail(text,&raw,"。") || algebra_tail(text,&raw,"."));
    Token tokens[TOKEN_LIMIT];
    size_t count=tokenize(text,raw.end,tokens,true,true,true,true,true,true);
    if (!count) return false;
    Cursor c={.source=text,.tokens=tokens,.end=count};
    TableReference mode=result_refs ? TABLE_RESULT : TABLE_DOCUMENT;
    const SourceRequest *shape;
    bool use_english=take_word(&c,"compare");
    if (use_english) {
        (void)take(&c,DEFINITE);
        if (take_word(&c,"csv")) {
            shape=&csv_table_compare;
            (void)take_word(&c,"tables");
        } else if (take_specialized_phrase(&c,"json tables")) {
            shape=&json_table_compare;
        } else return false;
        if (!take_word(&c,"in") || !document_before(&c,"with",request,false,mode) ||
            !document_before(&c,"on",request,true,mode)) return false;
    } else {
        if (!document_before(&c,"と",request,false,mode)) return false;
        shape=&csv_table_compare;
        if (!document_before(&c,shape->ja_attachment,request,true,mode)) {
            shape=&json_table_compare;
            if (!document_before(&c,shape->ja_attachment,request,true,mode)) return false;
        }
    }
    bool result=table_judgment(request->object_kind) || table_judgment(request->comparison_kind);
    if (c.at==c.end || (result_refs && !result)) return false;
    if (result) {
        if (request->object_kind==MD_SURFACE_TARGET_TEXT ||
            request->comparison_kind==MD_SURFACE_TARGET_TEXT) return false;
    } else if (request->object_kind!=request->comparison_kind) return false;
    MdSurfaceSpan tail={tokens[c.at].extent.begin,raw.end};
    if (!source_arguments(text,&tail,shape,!use_english,request,NULL) || tail.begin!=tail.end) return false;
    request->operation=shape->operation;
    if (request->object_kind==MD_SURFACE_TARGET_TEXT) request->referenced_operation="資料名";
    return true;
}

static bool table_compare_request(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    MdSurfaceSpan raw=algebra_trim(text,(MdSurfaceSpan){0,bytes});
    const SourceRequest *const formats[]={&csv_table_compare,&json_table_compare};
    MdSurface request;
    for (size_t i=0;i<sizeof formats/sizeof *formats;++i) {
        const SourceRequest *shape=formats[i];
        request=(MdSurface){.kind=MD_SURFACE_SPECIALIZED,.span={0,bytes},.operation=shape->operation};
        if (!source_request(text,raw,shape,&request)) continue;
        *out=(MdSurfaceDocument){.count=1,.clauses={request}};
        return true;
    }
    request=(MdSurface){.kind=MD_SURFACE_SPECIALIZED,.span={0,bytes}};
    if (!table_compare_pair(text,raw,false,&request)) return false;
    *out=(MdSurfaceDocument){.count=1,.clauses={request}};
    return true;
}

static bool group_mean_english_metric(Cursor *c)
{
    if (!take_word(c,"mean") && !take_word(c,"average")) return false;
    (void)take_word(c,"value");
    return true;
}

static bool group_mean_english(const char *text,MdSurfaceSpan raw)
{
    Token tokens[TOKEN_LIMIT];
    size_t count=tokenize(text+raw.begin,raw.end-raw.begin,tokens,true,true,true,true,true,true);
    if (!count) return false;
    Cursor c={.source=text+raw.begin,.tokens=tokens,.end=count};
    bool which=take_word(&c,"which");
    if ((!which && !take_word(&c,"what")) ||
        (!take_word(&c,"group") && !take_word(&c,"group's"))) return false;
    Cursor forward=c;
    (void)take_word(&forward,"has");
    (void)take(&forward,DEFINITE);
    if (take_word(&forward,"highest") && group_mean_english_metric(&forward) && forward.at==forward.end)
        return true;
    if (!which || !group_mean_english_metric(&c)) return false;
    (void)take_word(&c,"is");
    (void)take(&c,DEFINITE);
    return take_word(&c,"highest") && c.at==c.end;
}

static bool group_mean_japanese_group(const char *text,MdSurfaceSpan *raw)
{
    return analysis_take(text,raw,"グループ") || analysis_take(text,raw,"分類") ||
           analysis_take(text,raw,"カテゴリ");
}

static bool group_mean_japanese_metric(const char *text,MdSurfaceSpan *raw)
{
    if (!analysis_take(text,raw,"平均")) return false;
    (void)analysis_take(text,raw,"値");
    return true;
}

static bool group_mean_japanese_highest(const char *text,MdSurfaceSpan *raw)
{
    return (analysis_take(text,raw,"最も") || analysis_take(text,raw,"一番") ||
            analysis_take(text,raw,"いちばん")) &&
           (analysis_take(text,raw,"高い") || analysis_take(text,raw,"大きい"));
}

static bool group_mean_japanese(const char *text,MdSurfaceSpan raw)
{
    if (analysis_take(text,&raw,"どの")) {
        if (!group_mean_japanese_group(text,&raw) || !analysis_take(text,&raw,"の") ||
            !group_mean_japanese_metric(text,&raw) ||
            !(analysis_take(text,&raw,"が") || analysis_take(text,&raw,"は")) ||
            !group_mean_japanese_highest(text,&raw)) return false;
    } else {
        if (analysis_take(text,&raw,"この") || analysis_take(text,&raw,"その")) {
            (void)(analysis_take(text,&raw,"集計") || analysis_take(text,&raw,"統計"));
            if (!analysis_take(text,&raw,"表")) return false;
            (void)(analysis_take(text,&raw,"から") || analysis_take(text,&raw,"で"));
            do { raw=algebra_trim(text,raw); }
            while (analysis_take(text,&raw,"、") || analysis_take(text,&raw,"，"));
        }
        if (group_mean_japanese_metric(text,&raw)) {
            if (!analysis_take(text,&raw,"が") || !group_mean_japanese_highest(text,&raw)) return false;
        } else if (!group_mean_japanese_highest(text,&raw) || !group_mean_japanese_metric(text,&raw) ||
                   !analysis_take(text,&raw,"の")) return false;
        if (!group_mean_japanese_group(text,&raw)) return false;
        (void)(analysis_take(text,&raw,"は") || analysis_take(text,&raw,"が"));
        if (!(analysis_take(text,&raw,"どれ") || analysis_take(text,&raw,"何") ||
              (analysis_take(text,&raw,"どの") && group_mean_japanese_group(text,&raw)))) return false;
    }
    (void)(analysis_take(text,&raw,"ですか") || analysis_take(text,&raw,"でしょうか") ||
           analysis_take(text,&raw,"か"));
    return raw.begin==raw.end;
}

static bool group_mean_request(const char *text,MdSurfaceSpan raw)
{
    (void)(algebra_tail(text,&raw,"？") || algebra_tail(text,&raw,"?") ||
           algebra_tail(text,&raw,"。") || algebra_tail(text,&raw,"."));
    MdSurfaceSpan prefix=raw;
    if (analysis_take(text,&prefix,"which") || analysis_take(text,&prefix,"what"))
        return group_mean_english(text,raw);
    return group_mean_japanese(text,raw);
}

static bool md_surface_parse_c70_r24(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    if (!text || !bytes || bytes>MD_TEXT_LIMIT || memchr(text,'\0',bytes) || !md_utf8_valid(text,bytes))
        return false;
    MdSurfaceSpan raw=algebra_trim(text,(MdSurfaceSpan){0,bytes});
    MdSurface request={.kind=MD_SURFACE_SPECIALIZED,.span={0,bytes}};
    if (group_mean_request(text,raw)) {
        request.operation="群平均比較";
        request.object_kind=MD_SURFACE_TARGET_LATEST_JUDGMENT;
    } else {
        request.operation=json_table_group.operation;
        request.amount=2u;
        if (!source_request_mode(text,raw,&json_table_group,true,&request)) return false;
    }
    *out=(MdSurfaceDocument){.count=1,.clauses={request}};
    return true;
}

static bool md_surface_parse_c70_r25(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    if (!text || !bytes || bytes>MD_TEXT_LIMIT || memchr(text,'\0',bytes) || !md_utf8_valid(text,bytes))
        return false;
    MdSurfaceSpan raw=algebra_trim(text,(MdSurfaceSpan){0,bytes});
    MdSurface request={.kind=MD_SURFACE_SPECIALIZED,.span={0,bytes},
                       .operation=json_table_join.operation,.amount=2u};
    if (!source_request(text,raw,&json_table_join,&request)) return false;
    *out=(MdSurfaceDocument){.count=1,.clauses={request}};
    return true;
}

static bool relation_request_head(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    return registered_relation_request(text,bytes,QUOTE_RELATION,out) ||
           document_relation_request(text,bytes,true,QUOTE_RELATION,true,out) ||
           document_relation_request(text,bytes,true,QUOTE_FLAT,false,out) ||
           formal_premise_request(text,bytes,false,out);
}

typedef enum { RELATION_END, RELATION_SEPARATOR, RELATION_UNBALANCED } RelationBoundary;

static uint32_t closing_relation_group(uint32_t rune_value)
{
    switch (rune_value) {
    case '(': return ')';
    case '[': return ']';
    case '{': return '}';
    case 0xff08u: return 0xff09u;
    case 0xff3bu: return 0xff3du;
    case 0xff5bu: return 0xff5du;
    case 0x3010u: return 0x3011u;
    default: return 0;
    }
}

static RelationBoundary relation_segment(const char *text,size_t bytes,size_t *at,MdSurfaceSpan *segment)
{
    uint32_t ends[32];
    size_t depth=0,begin=*at;
    while (*at<bytes) {
        size_t offset=*at;
        uint32_t cp=rune(text,at), close=closing_quote(cp);
        if (close) {
            MdSurfaceSpan quoted;
            if (!read_quote(text,bytes,at,close,QUOTE_RELATION,&quoted)) return RELATION_UNBALANCED;
            continue;
        }
        close=closing_relation_group(cp);
        if (close) {
            if (depth==sizeof ends/sizeof *ends) return RELATION_UNBALANCED;
            ends[depth++]=close;
        } else if (cp==')' || cp==']' || cp=='}' || cp==0xff09u ||
                   cp==0xff3du || cp==0xff5du || cp==0x3011u) {
            if (!depth || ends[--depth]!=cp) return RELATION_UNBALANCED;
        } else if (!depth && (cp==',' || cp=='.' || cp==0x3001u || cp==0x3002u || cp==0xff0cu)) {
            *segment=(MdSurfaceSpan){begin,offset};
            return RELATION_SEPARATOR;
        }
    }
    *segment=(MdSurfaceSpan){begin,bytes};
    return depth ? RELATION_UNBALANCED : RELATION_END;
}

static const char *relation_display_format(const char *text,MdSurfaceSpan span)
{
    static const struct { const char *surface,*format; } formats[]={
        {"文章にして","文"},{"箇条書きにして","箇条書き"},{"引用形式にして","引用"},
        {"in prose","文"},{"as prose","文"},{"as bullets","箇条書き"},
        {"in bullet points","箇条書き"},{"as a bullet list","箇条書き"},
        {"as a quote","引用"},{"as a quotation","引用"},{"in quotation format","引用"}
    };
    for (size_t i=0;i<sizeof formats/sizeof *formats;++i)
        if (phrase_is(text+span.begin,span.end-span.begin,formats[i].surface)) return formats[i].format;
    return NULL;
}

static const char *relation_proof_format(const char *text,MdSurfaceSpan span,bool same_turn)
{
    static const struct { const char *surface,*format; } formats[]={
        {"表で","表"},{"表で説明して","表"},{"as a table","表"},{"in a table","表"},
        {"show as a table","表"},{"手順も説明して","手順"},{"手順を説明して","手順"},
        {"explain the proof steps","手順"},{"show the proof steps","手順"},
        {"show the reasoning steps","手順"}
    };
    for (size_t i=0;i<sizeof formats/sizeof *formats;++i)
        if (phrase_is(text+span.begin,span.end-span.begin,formats[i].surface)) return formats[i].format;
    if (same_turn && (phrase_is(text+span.begin,span.end-span.begin,"根拠を説明して") ||
                      phrase_is(text+span.begin,span.end-span.begin,"詳しく") ||
                      phrase_is(text+span.begin,span.end-span.begin,"詳しく説明して"))) return "手順";
    return NULL;
}

static void merge_proof_format(const char **current,const char *format)
{
    if (!*current || !strcmp(format,"表")) *current=format;
}

static bool relation_display_budget(const char *text,MdSurfaceSpan span,size_t *out)
{
    enum { MIN_CHARACTERS=100, MAX_CHARACTERS=24000 };
    if (analysis_take(text,&span,"within")) {
        if (!algebra_gap(text,span.begin,span.end)) return false;
        span=algebra_trim(text,span);
        static const char unit[]="characters";
        size_t width=sizeof unit-1u;
        if (span.end-span.begin<=width || !phrase_is(text+span.end-width,width,unit)) return false;
        span.end-=width;
        MdSurfaceSpan number=algebra_trim(text,span);
        if (number.end==span.end) return false;
        span=number;
    } else if (!algebra_tail(text,&span,"文字以内で")) return false;
    if (span.begin==span.end) return false;
    size_t count=0;
    for (size_t i=span.begin;i<span.end;++i) {
        char digit=text[i];
        if (!analysis_digit(digit)) return false;
        count=count*10u+(size_t)(digit-'0');
        if (count>MAX_CHARACTERS) return false;
    }
    if (count<MIN_CHARACTERS) return false;
    *out=count;
    return true;
}

static void relation_display_suffix(const char *text,size_t bytes,size_t at,bool proof_enabled,
                                    MdSurface *request,const char **proof)
{
    while (at<bytes) {
        MdSurfaceSpan segment;
        if (relation_segment(text,bytes,&at,&segment)==RELATION_UNBALANCED) {
            request->display_issue="未対応";
            return;
        }
        segment=algebra_trim(text,segment);
        if (segment.begin==segment.end) continue;
        const char *format=proof_enabled ? relation_proof_format(text,segment,true) : NULL;
        if (format) {
            merge_proof_format(proof,format);
            if (!request->output_format) continue;
        } else if ((format=relation_display_format(text,segment))!=NULL) {
            if (!*proof && set_modifier(&request->output_format,format)) continue;
        } else {
            size_t limit;
            if (!relation_display_budget(text,segment,&limit)) {
                request->display_issue="未対応";
                return;
            }
            if (!request->display_limit || request->display_limit==limit) {
                request->display_limit=limit;
                continue;
            }
        }
        request->display_issue="競合";
        return;
    }
}

static bool relation_display_request(const char *text,size_t bytes,bool proof_enabled,MdSurfaceDocument *out)
{
    MdSurfaceSpan first=algebra_trim(text,(MdSurfaceSpan){0,bytes});
    bool japanese_prefix=analysis_take(text,&first,"資料") || analysis_take(text,&first,"登録資料") ||
                         analysis_take(text,&first,"この資料") || analysis_take(text,&first,"全資料");
    if (!japanese_prefix &&
        (!(analysis_take(text,&first,"use") || analysis_take(text,&first,"assess") ||
           analysis_take(text,&first,"relate")) || !algebra_gap(text,first.begin,first.end))) return false;
    size_t at=0;
    do {
        MdSurfaceSpan segment;
        if (relation_segment(text,bytes,&at,&segment)==RELATION_UNBALANCED) return false;
        MdSurfaceDocument formal;
        bool formal_scope=proof_enabled && formal_premise_request(text,segment.end,true,&formal);
        bool existing=relation_request_head(text,segment.end,out);
        if (!existing && !formal_scope) continue;
        if (!existing) *out=formal;
        MdSurface *request=&out->clauses[0];
        request->span.end=bytes;
        const char *proof=NULL;
        relation_display_suffix(text,bytes,at,proof_enabled,request,&proof);
        if (!proof) return existing;
        if (!formal_scope) {
            if (!request->display_issue) request->display_issue="未対応";
            return true;
        }
        formal.clauses[0].span.end=bytes;
        formal.clauses[0].output_format=proof;
        formal.clauses[0].display_issue=request->display_issue;
        formal.clauses[0].display_limit=request->display_limit;
        *out=formal;
        return true;
    } while (at<bytes);
    return false;
}

static bool md_surface_parse_c70_r28(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    if (!text || !bytes || bytes>MD_TEXT_LIMIT || memchr(text,'\0',bytes) ||
        memchr(text,'\n',bytes) || memchr(text,'\r',bytes) || !md_utf8_valid(text,bytes)) return false;
    return relation_display_request(text,bytes,false,out);
}

static bool relation_proof_followup(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    const char *proof=NULL;
    size_t at=0;
    while (at<bytes) {
        MdSurfaceSpan segment;
        if (relation_segment(text,bytes,&at,&segment)==RELATION_UNBALANCED) return false;
        segment=algebra_trim(text,segment);
        if (segment.begin==segment.end) continue;
        const char *format=relation_proof_format(text,segment,false);
        if (!format) return false;
        merge_proof_format(&proof,format);
    }
    if (!proof) return false;
    MdSurface request={.kind=MD_SURFACE_CHAT,.operation="再表示",.span={0,bytes},
                       .object_kind=MD_SURFACE_TARGET_LATEST_JUDGMENT,.output_format=proof};
    *out=(MdSurfaceDocument){.count=1,.clauses={request}};
    return true;
}

static bool md_surface_parse_c70_r29(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    if (!text || !bytes || bytes>MD_TEXT_LIMIT || memchr(text,'\0',bytes) ||
        memchr(text,'\n',bytes) || memchr(text,'\r',bytes) || !md_utf8_valid(text,bytes)) return false;
    return relation_display_request(text,bytes,true,out) || relation_proof_followup(text,bytes,out);
}

static bool table_diff_followup(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    MdSurfaceSpan raw=algebra_trim(text,(MdSurfaceSpan){0,bytes});
    (void)(algebra_tail(text,&raw,"。") || algebra_tail(text,&raw,"."));
    if (analysis_take(text,&raw,"差分だけ")) {
        (void)analysis_take(text,&raw,"を");
        if (!analysis_take(text,&raw,"jsonで")) return false;
        (void)(analysis_take(text,&raw,"返して") || analysis_take(text,&raw,"表示して"));
        if (raw.begin!=raw.end) return false;
    } else {
        Token tokens[TOKEN_LIMIT];
        size_t count=tokenize(text+raw.begin,raw.end-raw.begin,tokens,true,true,true,true,true,true);
        if (!count) return false;
        Cursor c={.source=text+raw.begin,.tokens=tokens,.end=count};
        (void)(take_word(&c,"return") || take_word(&c,"show"));
        if (!take_word(&c,"only")) return false;
        (void)take(&c,DEFINITE);
        if (!(take_word(&c,"changes") || take_word(&c,"differences")) ||
            !(take_word(&c,"as") || take_word(&c,"in")) || !take_word(&c,"json") || c.at!=c.end)
            return false;
    }
    MdSurface request={.kind=MD_SURFACE_CHAT,.operation="再表示",.span={0,bytes},
                       .object_kind=MD_SURFACE_TARGET_LATEST_JUDGMENT,.output_format="差分JSON"};
    *out=(MdSurfaceDocument){.count=1,.clauses={request}};
    return true;
}

static bool md_surface_parse_c70_r31(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    if (!text || !bytes || bytes>MD_TEXT_LIMIT || memchr(text,'\0',bytes) ||
        memchr(text,'\n',bytes) || memchr(text,'\r',bytes) || !md_utf8_valid(text,bytes)) return false;
    return table_compare_request(text,bytes,out) || table_diff_followup(text,bytes,out);
}

static bool md_surface_parse_c70_r32(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    if (!text || !bytes || bytes>MD_TEXT_LIMIT || memchr(text,'\0',bytes) ||
        memchr(text,'\n',bytes) || memchr(text,'\r',bytes) || !md_utf8_valid(text,bytes)) return false;
    MdSurfaceSpan raw=algebra_trim(text,(MdSurfaceSpan){0,bytes});
    MdSurface request={.kind=MD_SURFACE_SPECIALIZED,.span={0,bytes},.operation=json_structure_compare.operation};
    if (!source_request(text,raw,&json_structure_compare,&request)) return false;
    *out=(MdSurfaceDocument){.count=1,.clauses={request}};
    return true;
}

static bool md_surface_parse_c70_r35(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    if (!text || !bytes || bytes>MD_TEXT_LIMIT || memchr(text,'\0',bytes) ||
        memchr(text,'\n',bytes) || memchr(text,'\r',bytes) || !md_utf8_valid(text,bytes)) return false;
    MdSurfaceSpan raw=algebra_trim(text,(MdSurfaceSpan){0,bytes});
    const SourceRequest *const formats[]={&json_object_project,&json_array_statistics};
    for (size_t i=0;i<sizeof formats/sizeof *formats;++i) {
        const SourceRequest *shape=formats[i];
        MdSurface request={.kind=MD_SURFACE_SPECIALIZED,.span={0,bytes},.operation=shape->operation};
        if (!source_request(text,raw,shape,&request)) continue;
        *out=(MdSurfaceDocument){.count=1,.clauses={request}};
        return true;
    }
    return false;
}

static bool table_csv_reference(const char *text,MdSurfaceSpan raw,bool table_results,MdSurface *request)
{
    (void)(algebra_tail(text,&raw,"。") || algebra_tail(text,&raw,"."));
    MdSurfaceSpan rest=raw;
    if ((table_results && previous_table_prefix(text,&rest)) ||
        analysis_take(text,&rest,"前回の") || analysis_take(text,&rest,"その")) {
        if (!analysis_take(text,&rest,"json表をcsvに") ||
            !(analysis_take(text,&rest,"変換して") || analysis_take(text,&rest,"戻して"))) return false;
        (void)analysis_take(text,&rest,"ください");
        if (rest.begin!=rest.end) return false;
        request->object_kind=MD_SURFACE_TARGET_LATEST_JUDGMENT;
        return true;
    }
    bool command=analysis_take(text,&rest,"json-table-to-csv");
    if (command) {
        if (!source_argument_gap(text,&rest,"from")) return false;
    } else {
        MdSurfaceSpan lead=rest;
        if (!analysis_take(text,&lead,"convert") && !analysis_take(text,&lead,"please")) return false;
    }
    Token tokens[TOKEN_LIMIT];
    size_t count=tokenize(text+rest.begin,rest.end-rest.begin,tokens,true,true,true,true,true,true);
    if (!count) return false;
    Cursor c={.source=text+rest.begin,.tokens=tokens,.end=count};
    if (command) {
        if (!(table_results && table_judgment_reference(c,request)) &&
            (!chat_target(c,&request->object,&request->object_kind,false) || !table_judgment(request->object_kind)))
            return false;
        if (request->object.end) {
            request->object.begin+=rest.begin;
            request->object.end+=rest.begin;
        }
    } else {
        (void)take(&c,PLEASE);
        if (!take_word(&c,"convert")) return false;
        (void)take(&c,DEFINITE);
        if (!take(&c,LAST) || !take_specialized_phrase(&c,"json table to csv") || c.at!=c.end)
            return false;
        request->object_kind=MD_SURFACE_TARGET_LATEST_JUDGMENT;
    }
    return true;
}

static bool json_table_request(const char *text,MdSurfaceSpan raw,bool table_results,MdSurface *out)
{
    MdSurface base=*out;
    base.kind=MD_SURFACE_SPECIALIZED;
    base.span=raw;
    MdSurface request=base;
    request.operation="JSON表CSV化";
    if (table_csv_reference(text,raw,table_results,&request)) {
        request.table_result_reference=table_results;
        *out=request;
        return true;
    }
    for (size_t i=0;i<sizeof json_table_transforms/sizeof *json_table_transforms;++i) {
        const SourceRequest *shape=&json_table_transforms[i];
        request=base;
        request.operation=shape->operation;
        if (!source_request_mode(text,raw,shape,table_results,&request)) continue;
        *out=request;
        return true;
    }
    return false;
}

static bool parse_json_table_request(const char *text,size_t bytes,bool table_results,MdSurfaceDocument *out)
{
    if (!text || !bytes || bytes>MD_TEXT_LIMIT || memchr(text,'\0',bytes) ||
        memchr(text,'\n',bytes) || memchr(text,'\r',bytes) || !md_utf8_valid(text,bytes)) return false;
    MdSurface request={0};
    if (!json_table_request(text,algebra_trim(text,(MdSurfaceSpan){0,bytes}),table_results,&request))
        return false;
    request.span=(MdSurfaceSpan){0,bytes};
    *out=(MdSurfaceDocument){.count=1,.clauses={request}};
    return true;
}

static bool md_surface_parse_c70_r36(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    return parse_json_table_request(text,bytes,false,out);
}

static bool md_surface_parse_c70_r124(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    return parse_json_table_request(text,bytes,true,out);
}

static bool md_surface_parse_c70_r42(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    if (!text || !bytes || bytes>MD_TEXT_LIMIT || memchr(text,'\0',bytes) ||
        memchr(text,'\n',bytes) || memchr(text,'\r',bytes) || !md_utf8_valid(text,bytes)) return false;
    MdSurfaceSpan raw=algebra_trim(text,(MdSurfaceSpan){0,bytes});
    MdSurface request={.kind=MD_SURFACE_SPECIALIZED,.span={0,bytes}};
    if (!table_compare_pair(text,raw,true,&request)) return false;
    *out=(MdSurfaceDocument){.count=1,.clauses={request}};
    return true;
}

static bool md_surface_parse_c70_r45(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    if (!text || !bytes || bytes>MD_TEXT_LIMIT || memchr(text,'\0',bytes) ||
        memchr(text,'\n',bytes) || memchr(text,'\r',bytes) || !md_utf8_valid(text,bytes)) return false;
    Token tokens[TOKEN_LIMIT];
    size_t count=tokenize(text,bytes,tokens,true,true,true,true,true,true);
    Cursor c={.source=text,.tokens=tokens,.end=count};
    MdSurface request={.span={0,bytes}};
    if (!count || !document_table_sum_request(c,&request)) return false;
    *out=(MdSurfaceDocument){.count=1,.clauses={request}};
    return true;
}

static bool md_surface_parse_c70_r46(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    if (!text || !bytes || bytes>MD_TEXT_LIMIT || memchr(text,'\0',bytes) ||
        memchr(text,'\n',bytes) || memchr(text,'\r',bytes) || !md_utf8_valid(text,bytes)) return false;
    Token tokens[TOKEN_LIMIT];
    size_t count=tokenize(text,bytes,tokens,true,true,true,true,true,true);
    Cursor c={.source=text,.tokens=tokens,.end=count,.profile={.c70_revision=9u}};
    MdSurface request={.span={0,bytes}};
    if (!count || !document_line_search_request(c,&request)) return false;
    *out=(MdSurfaceDocument){.count=1,.clauses={request}};
    return true;
}

static bool speech_conversion(Cursor *c)
{
    if (peek(c)!=CHAT_ACTION || strcmp(c->tokens[c->at].value,"形式変換")) return false;
    ++c->at;
    return true;
}

static bool speech_reference(Cursor c,bool english_input,MdSurface *out)
{
    Cursor named=c;
    if (english_input) (void)take(&named,DEFINITE);
    else (void)take_phrase(&named,"判断");
    if (take_numbered_id(&named,"judgment-",false,&out->object) && named.at==named.end) {
        out->object_kind=MD_SURFACE_TARGET_JUDGMENT_ID;
        return true;
    }
    if (!result_reference(&c,&out->object) || c.at!=c.end) return false;
    out->object_kind=MD_SURFACE_TARGET_LATEST_JUDGMENT;
    return true;
}

static bool speech_format(Cursor *c,bool english_input,bool *file)
{
    if (english_input) {
        (void)take(c,ARTICLE);
        if (!take_word(c,"audio") && !take_word(c,"wav")) return false;
        *file=take_word(c,"file");
    } else {
        if (!take_phrase(c,"音声") && !take_word(c,"wav")) return false;
        *file=take_phrase(c,"ファイル");
        if (!*file) (void)take_phrase(c,"形式");
    }
    return true;
}

static bool speech_japanese_action(Cursor c,bool *save)
{
    if (take(&c,TO)) {
        if (take_phrase(&c,"保存して")) *save=true;
        else if (!speech_conversion(&c)) return false;
    } else if (!take_word(&c,"にして") && !take_phrase(&c,"化して")) return false;
    (void)take(&c,PLEASE);
    return c.at==c.end;
}

static bool answer_audio_request(Cursor c,MdSurface *out)
{
    (void)trim_request_suffix(&c,NULL);
    (void)take(&c,PLEASE);
    if (c.at==c.end || peek(&c)==QUOTE) return false;
    Cursor verb=c;
    bool explicit_save=take_word(&verb,"save");
    bool english_input=explicit_save || speech_conversion(&verb);
    if (english_input) c=verb;
    for (size_t i=c.at+1u;i+1u<c.end;++i) {
        Cursor source=c,format=c;
        source.end=i;
        format.at=i;
        if (english_input) {
            if (!take(&format,TO) && !take(&format,MOD_AS) && !take_word(&format,"into")) continue;
        } else if (!take(&format,OBJECT)) continue;

        bool file,save=explicit_save;
        if (!speech_format(&format,english_input,&file) ||
            (english_input ? format.at!=format.end : !speech_japanese_action(format,&save)) ||
            !speech_reference(source,english_input,out)) continue;
        out->kind=MD_SURFACE_ANSWER_AUDIO;
        out->save_output=file || save;
        return true;
    }
    return false;
}

static bool md_surface_parse_c70_r47(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    if (!text || !bytes || bytes>MD_TEXT_LIMIT || memchr(text,'\0',bytes) ||
        memchr(text,'\n',bytes) || memchr(text,'\r',bytes) || !md_utf8_valid(text,bytes)) return false;
    Token tokens[TOKEN_LIMIT];
    size_t count=tokenize(text,bytes,tokens,true,true,true,true,true,true);
    Cursor c={.source=text,.tokens=tokens,.end=count,.profile={.c70_revision=9u}};
    MdSurface request={.span={0,bytes}};
    if (!count || (!answer_audio_request(c,&request) && !document_line_search_request(c,&request)))
        return false;
    *out=(MdSurfaceDocument){.count=1,.clauses={request}};
    return true;
}

static bool parse_modern_document_current(const char *text,size_t bytes,MdSurfaceProfile profile,
                                          MdSurfaceDocument *out)
{
    MdSurfaceDocument current={0},legacy={0};
    unsigned revision=profile.c70_revision;
    bool multiline=memchr(text,'\n',bytes)!=NULL;
    if (!multiline && memchr(text,'\r',bytes)) return false;
    if (revision>=5u && !multiline && contextual_selection_surface(text,bytes,revision,out)) return true;
    if (!multiline && parse_c70_modern_capabilities(text,bytes,revision,out)) return true;

    bool parsed=parse_document_versioned(text,bytes,profile,&current);
    SurfaceCandidate current_shape={0};
    bool current_valid=parsed && surface_candidate(&current,bytes,&current_shape);
    if (!current_valid) return parse_c70_legacy(text,bytes,47u,out);
    if (current_shape.complete_typed) {
        *out=current;
        return true;
    }

    bool has_legacy=parse_c70_legacy(text,bytes,47u,&legacy);
    if (!current_shape.known) {
        if (has_legacy) {
            *out=legacy;
            return true;
        }
        if (multiline) {
            *out=current;
            return true;
        }
        return false;
    }
    if (!has_legacy) {
        *out=current;
        return true;
    }
    SurfaceCandidate legacy_shape={0};
    if (!surface_candidate(&legacy,bytes,&legacy_shape) || !legacy_shape.known ||
        surface_candidate_prefers_current(&current_shape,&legacy_shape,&profile)) {
        *out=current;
        return true;
    }
    *out=legacy;
    return true;
}

static bool parse_modern_document_unified(const char *text,size_t bytes,MdSurfaceProfile profile,
                                          MdSurfaceDocument *out);

static bool parse_modern_document_versioned(const char *text,size_t bytes,MdSurfaceProfile profile,
                                            MdSurfaceDocument *out)
{
    unsigned revision=profile.c70_revision;
    if (revision>=169u)
        return parse_modern_document_unified(text,bytes,profile,out);
    if (revision>=168u)
        return parse_modern_document_current(text,bytes,profile,out);
    MdSurfaceDocument request;
    bool multiline=memchr(text,'\n',bytes)!=NULL;
    if (!multiline && memchr(text,'\r',bytes)) return false;
    if (revision>=5u && !multiline && contextual_selection_surface(text,bytes,revision,out)) return true;
    if (!multiline && parse_c70_modern_capabilities(text,bytes,revision,out)) return true;
    bool parsed = parse_document_versioned(text,bytes,profile,&request);
    if (parsed && request.count==1u && request.clauses[0].kind==MD_SURFACE_RELATION_RULE) {
        *out=request;
        return true;
    }
    if (revision>=163u && parsed && request.count) {
        bool typed=true;
        for (size_t i=0;i<request.count;++i)
            if (request.clauses[i].kind==MD_SURFACE_NONE ||
                request.clauses[i].kind==MD_SURFACE_CHAT) {
                typed=false;
                break;
            }
        if (typed) {
            *out=request;
            return true;
        }
    }
    bool contains_chat=false;
    if (parsed) for (size_t i=0;i<request.count;++i)
        contains_chat|=request.clauses[i].kind==MD_SURFACE_CHAT;
    bool bound_chat_source=parsed && request.count==1u &&
        request.clauses[0].kind==MD_SURFACE_CHAT &&
        request.clauses[0].object_kind==MD_SURFACE_TARGET_TEXT &&
        md_surface_chat_source_operation(request.clauses[0].operation,&profile);
    if (bound_chat_source) {
        *out=request;
        return true;
    }
    MdSurfaceDocument legacy={0};
    bool has_legacy=(contains_chat || multiline) && parse_c70_legacy(text,bytes,47u,&legacy);
    /* Keep resolved clauses and explicit gaps when one legacy clause would discard them. */
    if (revision>=165u && parsed && has_legacy && legacy.count==1u &&
        compound_with_known_parts(&request,bytes)) {
        *out=request;
        return true;
    }
    bool legacy_context_free_event=has_legacy && legacy.count==1u &&
        legacy.clauses[0].kind==MD_SURFACE_EVENT && !legacy.clauses[0].subject.end &&
        !legacy.clauses[0].action.end && !legacy.clauses[0].focus.end &&
        !legacy.clauses[0].question.end && !legacy.clauses[0].selection;
    bool current_chat_target=parsed && request.count==1u && contains_chat &&
        request.clauses[0].kind==MD_SURFACE_CHAT &&
        request.clauses[0].object_kind==MD_SURFACE_TARGET_LATEST_JUDGMENT;
    /* Resolve registered legacy capabilities before a generic document fallback,
       except when the current chat parser explicitly selected its prior target. */
    if (has_legacy && !(legacy_context_free_event && current_chat_target)) {
        *out=legacy;
        return true;
    }
    if (parsed && request.count == 1 && contains_chat) {
        *out=request;
        return true;
    }
    if (!multiline && dialogue_event_surface(text,bytes,NULL,out)) return true;
    if (parsed) {
        if (multiline) { *out=request; return true; }
        for (size_t i=0;i<request.count;++i)
            if (request.clauses[i].part_reference || request.clauses[i].numeric_selection ||
                request.clauses[i].kind==MD_SURFACE_WEB_SOURCE ||
                (revision>=119u && request.clauses[i].kind==MD_SURFACE_SPECIALIZED &&
                 (request.clauses[i].result_pointer.end || request.clauses[i].table_result_reference)) ||
                (revision>=54 && request.clauses[i].kind==MD_SURFACE_FIELD_REVIEW &&
                 !request.clauses[i].amount) ||
                (revision>=60 && request.clauses[i].kind==MD_SURFACE_CHAT)) {
                *out=request;
                return true;
            }
    }
    return parse_c70_legacy(text,bytes,47u,out);
}

static bool parse_modern_document(const char *text,size_t bytes,unsigned revision,MdSurfaceDocument *out)
{
    MdSurfaceProfile profile=surface_profile(true,true,34u,revision);
    return parse_modern_document_versioned(text,bytes,profile,out);
}

static bool md_surface_parse_c70_r49(const char *text,size_t bytes,MdSurfaceDocument *out)
{
    return parse_modern_document(text,bytes,49,out);
}

static size_t web_field_end(const char *text, size_t end, size_t at)
{
    while (at<end && !algebra_gap(text,at,end)) ++at;
    return at;
}

static MdSurfaceWebStatus web_continuation(const char *text, size_t bytes, MdSurfaceDocument *out)
{
    Token tokens[TOKEN_LIMIT];
    size_t count=tokenize(text,bytes,tokens,true,true,true,true,true,true);
    Cursor c={.source=text,.tokens=tokens,.end=count};
    (void)trim_request_suffix(&c,NULL);
    (void)take(&c,PLEASE);
    MdSurface clause={.kind=MD_SURFACE_WEB_CONTINUE,.span={0,bytes}};
    if (!take_phrase(&c,"前回の取得で未接続の次のURLを取得して") &&
        !take_phrase(&c,"前回の取得で未観測の最初のURLを取得して")) {
        if (!take_word(&c,"fetch") || !take(&c,DEFINITE) || !take_word(&c,"next") ||
            !take_word(&c,"unobserved") || !take_word(&c,"url")) return MD_SURFACE_NO_WEB_REQUEST;
        if (take_word(&c,"from") && !take_numbered_id(&c,"judgment-",false,&clause.object))
            return MD_SURFACE_INVALID_WEB_REQUEST;
    }
    if (c.at!=c.end) return MD_SURFACE_INVALID_WEB_REQUEST;
    *out=(MdSurfaceDocument){.count=1,.clauses={clause}};
    return MD_SURFACE_WEB_REQUEST;
}

/* Preserve existing independent clauses when a single direct source is followed by a full request. */
static MdSurfaceWebStatus web_serial_malformed(const char *text,size_t bytes,size_t operands,
                                                MdSurfaceProfile profile,MdSurfaceDocument *out)
{
    if (operands!=1u) return MD_SURFACE_INVALID_WEB_REQUEST;
    bool parsed=md_surface_parse_profile(text,bytes,profile,out);
    if (!parsed || out->ambiguous || out->count<2u || out->clauses[0].kind!=MD_SURFACE_WEB_SOURCE)
        return MD_SURFACE_INVALID_WEB_REQUEST;
    for (size_t i=1; i<out->count; ++i)
        if (out->clauses[i].kind==MD_SURFACE_NONE) return MD_SURFACE_INVALID_WEB_REQUEST;
    return MD_SURFACE_WEB_REQUEST;
}

MdSurfaceWebStatus md_surface_web_request(const char *text,size_t bytes,MdSurfaceProfile profile,
                                           MdSurfaceDocument *out)
{
    MdSurfaceSpan args=algebra_trim(text,(MdSurfaceSpan){0,bytes});
    size_t verb_end=web_field_end(text,args.end,args.begin);
    if (same_word(text+args.begin,verb_end-args.begin,"please")) {
        args.begin=verb_end;
        args=algebra_trim(text,args);
        verb_end=web_field_end(text,args.end,args.begin);
    }
    if (args.end-args.begin>=strlen("前回の取得で") &&
        !memcmp(text+args.begin,"前回の取得で",strlen("前回の取得で")))
        return web_continuation(text,bytes,out);
    bool fetch=same_word(text+args.begin,verb_end-args.begin,"fetch");
    if (!fetch && !same_word(text+args.begin,verb_end-args.begin,"retrieve") &&
        !same_word(text+args.begin,verb_end-args.begin,"取得")) return MD_SURFACE_NO_WEB_REQUEST;
    args=algebra_trim(text,(MdSurfaceSpan){verb_end,args.end});
    if (args.begin==args.end) return MD_SURFACE_NO_WEB_REQUEST;
    size_t start=args.begin;
    if (!closing_quote(rune(text,&start))) start=args.begin;
    if (!(args.end-start>=6u && !memcmp(text+start,"https:",6u)) &&
        !(args.end-start>=5u && !memcmp(text+start,"http:",5u)))
        return fetch ? web_continuation(text,bytes,out) : MD_SURFACE_NO_WEB_REQUEST;
    while (algebra_tail(text,&args,"。") || algebra_tail(text,&args,".") ||
           algebra_tail(text,&args,"！") || algebra_tail(text,&args,"!")) {}
    *out=(MdSurfaceDocument){0};
    size_t operands=0;
    for (size_t at=args.begin; at<args.end; ) {
        size_t begin=at;
        uint32_t closer=closing_quote(rune(text,&at));
        MdSurfaceSpan url;
        if (closer) {
            if (!read_quote(text,args.end,&at,closer,QUOTE_FLAT,&url))
                return MD_SURFACE_INVALID_WEB_REQUEST;
        } else {
            at=web_field_end(text,args.end,begin);
            url=(MdSurfaceSpan){begin,at};
        }
        if (!operands && at==args.end) return MD_SURFACE_NO_WEB_REQUEST;
        size_t length=url.end-url.begin;
        if (!length || length>MD_DOCUMENT_SOURCE_LIMIT)
            return web_serial_malformed(text,bytes,operands,profile,out);
        char address[MD_DOCUMENT_SOURCE_LIMIT+1],key[MD_WEB_URL_LIMIT+1];
        memcpy(address,text+url.begin,length);
        address[length]='\0';
        if (!md_web_resource_key(address,key))
            return web_serial_malformed(text,bytes,operands,profile,out);
        ++operands;
        bool duplicate=false;
        for (size_t i=0; i<out->count; ++i) {
            MdSurfaceSpan previous=out->clauses[i].object;
            if (previous.end-previous.begin==length && !memcmp(text+previous.begin,address,length)) {
                duplicate=true;
                break;
            }
        }
        if (!duplicate) {
            if (out->count==MD_SURFACE_CLAUSES) return MD_SURFACE_INVALID_WEB_REQUEST;
            out->clauses[out->count++]=(MdSurface){.kind=MD_SURFACE_WEB_SOURCE,.object=url,.span={begin,at}};
        }
        if (at==args.end) break;
        size_t gap=algebra_gap(text,at,args.end);
        if (!gap) return web_serial_malformed(text,bytes,operands,profile,out);
        do { at+=gap; } while ((gap=algebra_gap(text,at,args.end))!=0);
    }
    if (operands<2u) return MD_SURFACE_NO_WEB_REQUEST;
    out->serial_sources=out->count>1u;
    if (out->count==1u) out->clauses[0].span=(MdSurfaceSpan){0,bytes};
    return MD_SURFACE_WEB_REQUEST;
}

typedef struct {
    Cursor cursor;
    MdSurfaceCondition *result;
} ConditionParser;

static bool phrase_is(const char *input, size_t n, const char *phrase)
{
    size_t at = 0, p = 0;
    while (at < n && phrase[p]) {
        unsigned char in = (unsigned char)input[at++], key = (unsigned char)phrase[p++];
        if (key == ' ') {
            if (in != ' ' && in != '\t') return false;
            while (at < n && (input[at] == ' ' || input[at] == '\t')) ++at;
        } else {
            if (in >= 'A' && in <= 'Z') in += 'a'-'A';
            if (in != key) return false;
        }
    }
    return at == n && !phrase[p];
}

static bool take_folded_phrase(Cursor *c, const char *phrase)
{
    if (c->at == c->end || c->tokens[c->at].kind == QUOTE) return false;
    size_t start = c->tokens[c->at].extent.begin;
    size_t expected = strlen(phrase);
    for (size_t i = c->at; i < c->end; ++i) {
        if (c->tokens[i].kind == QUOTE || i-c->at >= expected) break;
        size_t stop = c->tokens[i].extent.end;
        if (phrase_is(c->source+start,stop-start,phrase)) {
            c->at = i+1;
            return true;
        }
    }
    return false;
}

static bool condition_decimal(Cursor *c,MdSurfaceOperand *out)
{
    size_t first=c->at,used=0;
    bool negative=take(c,MINUS) || take(c,SIGN_MINUS);
    if (!negative) (void)(take(c,PLUS) || take(c,SIGN_PLUS));
    if (peek(c)!=NUMBER) goto invalid;
    const Token *token=&c->tokens[c->at];
    size_t length=token->span.end-token->span.begin;
    char raw[sizeof out->integer];
    if (negative) raw[used++]='-';
    if (!length || used+length>=sizeof raw) goto invalid;
    memcpy(raw+used,c->source+token->span.begin,length);
    used+=length;
    char number[192];
    if (!md_surface_number_text(raw,used,number) || !strchr(number,'.') ||
        strchr(number,'/')) goto invalid;
    size_t number_length=strlen(number);
    size_t number_begin=number[0]=='-' ? 1u : 0u;
    bool has_digit=false;
    for (size_t i=number_begin;i<number_length;++i) {
        if (number[i]>='0' && number[i]<='9') has_digit=true;
        else if (number[i]!='.') goto invalid;
    }
    if (!has_digit) goto invalid;
    char *decimal=strchr(number,'.');
    if (decimal==number+number_begin) {
        memmove(decimal+1u,decimal,number_length-(size_t)(decimal-number)+1u);
        *decimal='0';
        ++number_length;
        ++decimal;
    }
    if (decimal==number+number_length-1u) number[number_length++]='0';
    for (size_t i=number_begin;i<number_length;++i)
        if (number[i]!='.' && (number[i]<'0' || number[i]>'9')) goto invalid;
    if (number_length>=sizeof out->integer) goto invalid;
    memcpy(out->integer,number,number_length+1u);
    ++c->at;
    if (peek(c)==UNIT) {
        out->unit=c->tokens[c->at].span;
        out->unit_id=unit_id(c,c->at);
        if (!out->unit_id) goto invalid;
        ++c->at;
    }
    return true;
invalid:
    c->at=first;
    return false;
}

static bool condition_term(Cursor *c, MdSurfaceOperand *out)
{
    if (c->at < c->end && c->tokens[c->at].kind != QUOTE &&
        id_prefixed(c,c->tokens[c->at].span,"evidence-")) {
        out->reference = c->tokens[c->at++].span;
        return true;
    }
    size_t first=c->at;
    MdSurfaceOperand candidate={0};
    if (operand(c,&candidate,false) && !candidate.reference.end &&
        (!candidate.unit.end || candidate.unit_id)) {
        size_t fraction_at=c->at;
        if (take_word(c,"/") || take_word(c,"／")) {
            MdSurfaceOperand denominator={0};
            size_t numerator_length=strlen(candidate.integer);
            if (!numerator_length || candidate.unit.end || strchr(candidate.integer,'.') ||
                strchr(candidate.integer,'/') || !operand(c,&denominator,false) ||
                denominator.reference.end || (denominator.unit.end && !denominator.unit_id) ||
                denominator.integer[0]=='-' || !strcmp(denominator.integer,"0")) {
                c->at=fraction_at;
            } else {
                size_t denominator_length=strlen(denominator.integer);
                if (!denominator_length || numerator_length+1u+denominator_length>=sizeof candidate.integer) {
                    c->at=fraction_at;
                } else {
                    candidate.integer[numerator_length]='/';
                    memcpy(candidate.integer+numerator_length+1u,denominator.integer,denominator_length+1u);
                    candidate.unit=denominator.unit;
                    candidate.unit_id=denominator.unit_id;
                }
            }
        }
        *out=candidate;
        return true;
    }
    c->at=first;
    candidate=(MdSurfaceOperand){0};
    if (!condition_decimal(c,&candidate)) return false;
    *out=candidate;
    return true;
}

static bool condition_compare(Cursor *c, MdSurfacePredicate *pred, bool *negated, bool trailing)
{
    static const struct { const char *lexeme; MdSurfacePredicate kind; bool not_equal; } infix[] = {
        {">=",MD_PREDICATE_AT_LEAST,false},{"≤",MD_PREDICATE_AT_MOST,false},
        {"<=",MD_PREDICATE_AT_MOST,false},{"≥",MD_PREDICATE_AT_LEAST,false},
        {"==",MD_PREDICATE_EQUAL,false},{"!=",MD_PREDICATE_EQUAL,true},
        {"≠",MD_PREDICATE_EQUAL,true},{"=",MD_PREDICATE_EQUAL,false},
        {"<",MD_PREDICATE_LESS,false},{">",MD_PREDICATE_GREATER,false},
        {"at least",MD_PREDICATE_AT_LEAST,false},{"at most",MD_PREDICATE_AT_MOST,false},
        {"greater than",MD_PREDICATE_GREATER,false},{"more than",MD_PREDICATE_GREATER,false},
        {"less than",MD_PREDICATE_LESS,false},{"equal to",MD_PREDICATE_EQUAL,false},
        {"not equal to",MD_PREDICATE_EQUAL,true},{"equals",MD_PREDICATE_EQUAL,false}
    }, suffix[] = {
        {"より大きい",MD_PREDICATE_GREATER,false},{"より小さい",MD_PREDICATE_LESS,false},
        {"以上",MD_PREDICATE_AT_LEAST,false},{"以下",MD_PREDICATE_AT_MOST,false},
        {"未満",MD_PREDICATE_LESS,false},{"と等しくない",MD_PREDICATE_EQUAL,true},
        {"と等しい",MD_PREDICATE_EQUAL,false}
    };
    const size_t n = trailing ? sizeof(suffix)/sizeof(*suffix) : sizeof(infix)/sizeof(*infix);
    for (size_t i = 0; i < n; ++i) {
        const char *lexeme = trailing ? suffix[i].lexeme : infix[i].lexeme;
        if (!take_folded_phrase(c,lexeme)) continue;
        *pred = trailing ? suffix[i].kind : infix[i].kind;
        *negated = trailing ? suffix[i].not_equal : infix[i].not_equal;
        return true;
    }
    return false;
}

static bool condition_append(ConditionParser *p, MdSurfaceConditionNode node, size_t *result)
{
    if (p->result->count == MD_SURFACE_CONDITION_LIMIT) return false;
    *result = p->result->count++;
    p->result->nodes[*result] = node;
    return true;
}

static bool condition_logic(ConditionParser *p, unsigned depth, bool disjunction, size_t *out);

static bool condition_atom(ConditionParser *p, unsigned depth, size_t *out)
{
    Cursor *c = &p->cursor;
    if (depth >= 12) return false;
    if (take_folded_phrase(c,"not") || take_folded_phrase(c,"¬") || take_folded_phrase(c,"否定")) {
        size_t child;
        return condition_atom(p,depth+1,&child) &&
               condition_append(p,(MdSurfaceConditionNode){.kind=MD_PREDICATE_NOT,.left=child},out);
    }
    bool jp_group = take_folded_phrase(c,"（");
    if (jp_group || take_folded_phrase(c,"("))
        return condition_logic(p,depth+1,true,out) && take_folded_phrase(c,jp_group ? "）" : ")");
    size_t reference_at=c->at;
    MdSurfaceSpan condition_reference={0};
    if (take_condition_id(c,&condition_reference)) {
        MdSurfaceConditionNode reference={.kind=MD_PREDICATE_EXISTS};
        reference.first.reference=condition_reference;
        reference.first.condition_reference=true;
        return condition_append(p,reference,out);
    }
    c->at=reference_at;
    (void)take_folded_phrase(c,"is");
    MdSurfaceConditionNode leaf = {0};
    if (take_folded_phrase(c,"exists")) {
        leaf.kind = MD_PREDICATE_EXISTS;
        return condition_term(c,&leaf.first) && condition_append(p,leaf,out);
    }
    if (!condition_term(c,&leaf.first)) return false;
    if (take_folded_phrase(c,"exists") || take_folded_phrase(c,"が存在する")) {
        leaf.kind = MD_PREDICATE_EXISTS;
        return condition_append(p,leaf,out);
    }
    bool negated = false;
    if (take_folded_phrase(c,"は") || take_folded_phrase(c,"が")) {
        if (!condition_term(c,&leaf.second) || !condition_compare(c,&leaf.kind,&negated,true)) return false;
    } else {
        (void)take_folded_phrase(c,"is");
        if (!condition_compare(c,&leaf.kind,&negated,false) || !condition_term(c,&leaf.second)) return false;
    }
    if (!condition_append(p,leaf,out)) return false;
    return !negated || condition_append(p,(MdSurfaceConditionNode){.kind=MD_PREDICATE_NOT,.left=*out},out);
}

static bool condition_logic(ConditionParser *p, unsigned depth, bool disjunction, size_t *out)
{
    if (!(disjunction ? condition_logic(p,depth,false,out) : condition_atom(p,depth,out))) return false;
    Cursor *c = &p->cursor;
    for (;;) {
        bool join = disjunction ?
            take_folded_phrase(c,"or") || take_folded_phrase(c,"または") || take_folded_phrase(c,"∨") :
            take_folded_phrase(c,"and") || take_folded_phrase(c,"かつ") || take_folded_phrase(c,"∧");
        if (!join) return true;
        size_t right;
        if (!(disjunction ? condition_logic(p,depth,false,&right) : condition_atom(p,depth,&right)) ||
            !condition_append(p,(MdSurfaceConditionNode){.kind=disjunction ? MD_PREDICATE_OR : MD_PREDICATE_AND,
                                                         .left=*out,.right=right},out)) return false;
    }
}

static bool condition_question_suffix(Cursor *c)
{
    return take_folded_phrase(c,"でしょうか") || take_folded_phrase(c,"ですか") ||
           take_folded_phrase(c,"か");
}

static bool condition_intent(Cursor *c, MdSurfaceSpan *quoted)
{
    if (take_folded_phrase(c,"条件を登録して") || take_folded_phrase(c,"条件を登録")) {
        if (!take_folded_phrase(c,"：") && !take_folded_phrase(c,":")) (void)take(c,COMMA);
        return true;
    }
    if (take_folded_phrase(c,"条件：") || take_folded_phrase(c,"条件:")) return true;
    if (take_folded_phrase(c,"define") || take_folded_phrase(c,"register")) {
        (void)take(c,ARTICLE);
        (void)take(c,DEFINITE);
        if (!take_folded_phrase(c,"condition")) return false;
        if (!take_folded_phrase(c,"that") && !take_folded_phrase(c,":")) (void)take(c,COMMA);
        return true;
    }
    if (peek(c) != QUOTE) return false;
    *quoted = c->tokens[c->at++].span;
    return (take_folded_phrase(c,"を条件として登録して") || take_folded_phrase(c,"を条件として登録")) &&
           c->at == c->end;
}

MdSurfaceConditionStatus md_surface_condition_profile(const char *text, size_t bytes,
                                                      MdSurfaceProfile profile,
                                                      MdSurfaceCondition *out)
{
    *out = (MdSurfaceCondition){0};
    bool dialogue_r3=profile.dialogue && profile.dialogue_revision>=3u;
    bool dialogue_r4=profile.dialogue && profile.dialogue_revision>=4u;
    bool dialogue_r13=profile.dialogue && profile.dialogue_revision>=13u;
    Token tokens[TOKEN_LIMIT];
    size_t count = tokenize_versioned(text,bytes,tokens,true,profile.chat,profile.dialogue,
                                      dialogue_r3,dialogue_r4,dialogue_r13,
                                      profile.c50_revision,profile.c70_revision,
                                      profile.shared_action_meanings);
    if (!count) return MD_SURFACE_NO_CONDITION;
    Cursor c={.source=text,.tokens=tokens,.end=count,.enhanced=true,.profile=profile};
    if (c.end && c.tokens[c.end-1].kind == STOP) --c.end;
    MdSurfaceSpan quoted = {0};
    bool registering=condition_intent(&c,&quoted);
    if (!registering) c.at=0;
    bool negated_guard=false;
    if (!registering) {
        if (!take(&c,IF)) negated_guard=take(&c,UNLESS);
    }
    if (registering && quoted.end) {
        count=tokenize_versioned(text+quoted.begin,quoted.end-quoted.begin,tokens,true,
                                 profile.chat,profile.dialogue,dialogue_r3,dialogue_r4,dialogue_r13,
                                 profile.c50_revision,profile.c70_revision,
                                 profile.shared_action_meanings);
        if (!count) return MD_SURFACE_INVALID_CONDITION;
        c.at = 0;
        c.end = count;
        for (size_t i = 0; i < count; ++i) {
            tokens[i].span.begin += quoted.begin;
            tokens[i].span.end += quoted.begin;
            tokens[i].extent.begin += quoted.begin;
            tokens[i].extent.end += quoted.begin;
        }
    }
    ConditionParser parser = {c,out};
    if (!condition_logic(&parser,0,true,&out->root))
        return registering ? MD_SURFACE_INVALID_CONDITION : MD_SURFACE_NO_CONDITION;
    if (parser.cursor.at != parser.cursor.end &&
        (!condition_question_suffix(&parser.cursor) || parser.cursor.at != parser.cursor.end))
        return registering ? MD_SURFACE_INVALID_CONDITION : MD_SURFACE_NO_CONDITION;
    if (negated_guard && !condition_append(&parser,
        (MdSurfaceConditionNode){.kind=MD_PREDICATE_NOT,.left=out->root},&out->root))
        return MD_SURFACE_INVALID_CONDITION;
    out->register_condition=registering;
    return MD_SURFACE_CONDITION;
}

MdSurfaceConditionStatus md_surface_condition(const char *text,size_t bytes,MdSurfaceCondition *out)
{
    return md_surface_condition_profile(text,bytes,surface_profile(true,true,4u,0u),out);
}

typedef bool (*SurfaceCapabilityParser)(const char *, size_t, MdSurfaceDocument *);
typedef struct { unsigned revision; SurfaceCapabilityParser parse; } SurfaceCapability;

/* Historical capabilities are independent recognizers over the same input
   contract; the registry replaces a recursively chained parser per revision. */
static const SurfaceCapability c70_legacy_capabilities[] = {
    {5u,md_surface_parse_c70_r5}, {6u,md_surface_parse_c70_r6},
    {7u,md_surface_parse_c70_r7}, {8u,md_surface_parse_c70_r8},
    {9u,md_surface_parse_c70_r9}, {10u,md_surface_parse_c70_r10},
    {11u,md_surface_parse_c70_r11}, {13u,md_surface_parse_c70_r13},
    {14u,md_surface_parse_c70_r14}, {16u,md_surface_parse_c70_r16},
    {17u,md_surface_parse_c70_r17}, {18u,md_surface_parse_c70_r18},
    {19u,md_surface_parse_c70_r19}, {20u,md_surface_parse_c70_r20},
    {23u,md_surface_parse_c70_r23}, {24u,md_surface_parse_c70_r24},
    {25u,md_surface_parse_c70_r25}, {28u,md_surface_parse_c70_r28},
    {29u,md_surface_parse_c70_r29}, {31u,md_surface_parse_c70_r31},
    {32u,md_surface_parse_c70_r32}, {35u,md_surface_parse_c70_r35},
    {36u,md_surface_parse_c70_r36}, {42u,md_surface_parse_c70_r42},
    {45u,md_surface_parse_c70_r45}, {46u,md_surface_parse_c70_r46},
    {47u,md_surface_parse_c70_r47}
};

static const SurfaceCapability c70_modern_capabilities[] = {
    {65u,md_surface_evidence_request},
    {66u,md_surface_fiction},
    {67u,md_surface_named_return_explicit},
    {124u,md_surface_parse_c70_r124},
    {126u,md_surface_parse_c70_r126},
    {169u,discourse_class_candidate}
};

typedef struct {
    MdSurfaceDocument candidate;
    SurfaceSelection selection;
} SurfaceWorkspace;

static void surface_consider_candidate(const MdSurfaceDocument *candidate,size_t bytes,
                                       SurfaceSelection *selection,
                                       const MdSurfaceProfile *profile)
{
    if (candidate && candidate->ambiguous) {
        size_t count=candidate->interpretation_count<MD_SURFACE_INTERPRETATIONS ?
                     candidate->interpretation_count : MD_SURFACE_INTERPRETATIONS;
        for (size_t i=0;i<count;++i) {
            const MdSurfaceInterpretation *item=&candidate->interpretations[i];
            if (item->count>MD_SURFACE_CLAUSES) {
                selection->candidate_search_truncated=true;
                continue;
            }
            MdSurfaceDocument interpretation={.count=item->count,.save_complete=item->save_complete,
                                              .serial_sources=item->serial_sources};
            memcpy(interpretation.clauses,item->clauses,item->count*sizeof *item->clauses);
            surface_consider_candidate(&interpretation,bytes,selection,profile);
        }
        if (candidate->interpretations_truncated || count<candidate->interpretation_count)
            selection->candidate_search_truncated=true;
        return;
    }
    SurfaceCandidate shape={0};
    if (!surface_candidate(candidate,bytes,&shape)) return;
    bool same_input_range=selection->found &&
        candidate->clauses[0].span.begin==selection->best.clauses[0].span.begin &&
        candidate->clauses[candidate->count-1u].span.end==
            selection->best.clauses[selection->best.count-1u].span.end;
    /* Same-scope meanings need source binding or typed interpretation evidence, not segmentation. */
    bool same_scope=same_input_range;
    if (same_scope && profile->unresolved_candidate_ties) {
        int evidence=surface_candidate_evidence_compare(&shape,&selection->best_shape);
        if (evidence>0) {
            surface_tie_copy(&selection->best,candidate);
            selection->best_shape=shape;
            selection->found=true;
            selection->ties=(SurfaceTies){0};
            return;
        }
        if (evidence<0) return;
        if (selection->ties.count>1u || selection->ties.truncated ||
            !surface_tie_same_meaning(&selection->best,candidate)) {
            surface_ties_add_interpretation(&selection->ties,&selection->best);
            surface_ties_add(&selection->ties,candidate);
            return;
        }
    }
    int order=selection->found ?
        surface_candidate_compare_profile(&shape,&selection->best_shape,profile) : 1;
    if (!selection->found || order>0) {
        surface_tie_copy(&selection->best,candidate);
        selection->best_shape=shape;
        selection->found=true;
        selection->ties=(SurfaceTies){0};
    } else if (order==0 && profile->unresolved_candidate_ties &&
               !surface_tie_same_meaning(&selection->best,candidate)) {
        surface_ties_add_interpretation(&selection->ties,&selection->best);
        surface_ties_add(&selection->ties,candidate);
    }
}

static void surface_consider_parser(SurfaceCapabilityParser parse,const char *text,size_t bytes,
                                    SurfaceSelection *selection,
                                    const MdSurfaceProfile *profile)
{
    MdSurfaceDocument candidate={0};
    if (parse(text,bytes,&candidate))
        surface_consider_candidate(&candidate,bytes,selection,profile);
}

static bool surface_selection_finish(MdSurfaceDocument *out,const SurfaceSelection *selection)
{
    if (!selection->found) return false;
    if (selection->candidate_search_truncated) {
        SurfaceTies ties=selection->ties;
        surface_ties_add_interpretation(&ties,&selection->best);
        ties.truncated=true;
        surface_ties_result(out,&ties);
        return true;
    }
    if (selection->ties.count>1u || selection->ties.truncated) {
        surface_ties_result(out,&selection->ties);
        return true;
    }
    *out=(MdSurfaceDocument){.count=selection->best.count,
                             .save_complete=selection->best.save_complete,
                             .serial_sources=selection->best.serial_sources};
    memcpy(out->clauses,selection->best.clauses,
           selection->best.count*sizeof *out->clauses);
    return true;
}

static bool contextual_question_surface(const char *text,size_t bytes,
                                        const MdSurfaceProfile *profile,MdSurfaceDocument *out)
{
    if (!profile || !out || !profile->contextual_dialogue_answers ||
        !profile->contextual_question_features) return false;
    Token tokens[TOKEN_LIMIT];
    bool dialogue_r3=profile->dialogue && profile->dialogue_revision>=3u;
    bool dialogue_r4=profile->dialogue && profile->dialogue_revision>=4u;
    bool dialogue_r13=profile->dialogue && profile->dialogue_revision>=13u;
    size_t count=tokenize_versioned(text,bytes,tokens,true,profile->chat,profile->dialogue,
                                    dialogue_r3,dialogue_r4,dialogue_r13,
                                    profile->c50_revision,profile->c70_revision,
                                    profile->shared_action_meanings);
    if (count && tokens[0].kind==ANAPHOR && tokens[count-1u].kind==QUERY) {
        Cursor cursor={.source=text,.tokens=tokens,.end=count,.enhanced=true,.profile=*profile};
        --cursor.end;
        const char *relation=anaphoric_question_relation(cursor);
        if (relation) {
            *out=(MdSurfaceDocument){.count=1,.clauses={{.kind=MD_SURFACE_CHAT,.span={0,bytes},
                .operation="説明",.relation_id=relation,
                .object_kind=MD_SURFACE_TARGET_LATEST_JUDGMENT}}};
            return true;
        }
    }
    bool recognized=md_language_wh_question(text,bytes,MD_LANGUAGE_GRAMMAR_COMPOSITIONAL_CONTEXT,
                                             profile->contextual_question_features) ||
        ((profile->contextual_question_features&MD_LANGUAGE_CONTEXT_POLAR_QUESTION) &&
         md_language_polar_question(text,bytes));
    if (!recognized) return false;
    *out=(MdSurfaceDocument){.count=1,.clauses={{.kind=MD_SURFACE_CHAT,.span={0,bytes},
        .operation="文脈回答",.object_kind=MD_SURFACE_TARGET_LATEST_JUDGMENT}}};
    surface_attach_question_meaning(text,0u,bytes,0u,
                                   profile->contextual_question_features,
                                   profile->typed_context_questions ||
                                   profile->typed_polar_questions,out->clauses);
    return true;
}

static bool parse_c50_document_unified(const char *text,size_t bytes,MdSurfaceProfile profile,
                                      MdSurfaceDocument *out)
{
    if (!text || !out || !bytes || bytes>MD_TEXT_LIMIT) return false;
    MdSurfaceDocument contextual={0};
    bool has_contextual=profile.contextual_surface_questions &&
        contextual_question_surface(text,bytes,&profile,&contextual);
    SurfaceWorkspace *workspace=calloc(1,sizeof *workspace);
    if (!workspace) return false;
    MdSurfaceDocument *candidate=&workspace->candidate;
    SurfaceSelection *selection=&workspace->selection;
    if (parse_document_versioned(text,bytes,profile,candidate))
        surface_consider_candidate(candidate,bytes,selection,&profile);

    static const struct { bool chat,dialogue; } earlier_profiles[]={
        {false,false},{true,false},{true,true}
    };
    for (size_t i=0;i<sizeof earlier_profiles/sizeof *earlier_profiles;++i) {
        MdSurfaceProfile earlier=surface_profile(earlier_profiles[i].chat,
                                                 earlier_profiles[i].dialogue,0u,0u);
        *candidate=(MdSurfaceDocument){0};
        if (parse_document_versioned(text,bytes,earlier,candidate))
            surface_consider_candidate(candidate,bytes,selection,&profile);
    }
    bool selected=surface_selection_finish(out,selection);
    if (!selected && has_contextual) {
        *out=contextual;
        selected=true;
    }
    free(workspace);
    return selected;
}

static bool parse_modern_document_unified(const char *text,size_t bytes,MdSurfaceProfile profile,
                                          MdSurfaceDocument *out)
{
    if (!text || !out || !bytes || bytes>MD_TEXT_LIMIT) return false;
    unsigned revision=profile.c70_revision;
    bool multiline=memchr(text,'\n',bytes)!=NULL;
    if (!multiline && memchr(text,'\r',bytes)) return false;

    MdSurfaceDocument contextual={0};
    bool has_contextual=profile.contextual_surface_questions &&
        contextual_question_surface(text,bytes,&profile,&contextual);
    SurfaceWorkspace *workspace=calloc(1,sizeof *workspace);
    if (!workspace) return false;
    MdSurfaceDocument *candidate=&workspace->candidate;
    SurfaceSelection *selection=&workspace->selection;
    if (parse_document_versioned(text,bytes,profile,candidate))
        surface_consider_candidate(candidate,bytes,selection,&profile);

    if (!multiline && revision>=5u) {
        *candidate=(MdSurfaceDocument){0};
        if (contextual_selection_surface(text,bytes,revision,candidate))
            surface_consider_candidate(candidate,bytes,selection,&profile);
        for (size_t i=0;i<sizeof c70_modern_capabilities/sizeof *c70_modern_capabilities;++i)
            if (revision>=c70_modern_capabilities[i].revision)
                surface_consider_parser(c70_modern_capabilities[i].parse,text,bytes,
                                        selection,&profile);
    }

    for (size_t i=0;i<sizeof c70_legacy_capabilities/sizeof *c70_legacy_capabilities;++i)
        if (revision>=c70_legacy_capabilities[i].revision)
            surface_consider_parser(c70_legacy_capabilities[i].parse,text,bytes,
                                    selection,&profile);
    bool selected=surface_selection_finish(out,selection);
    if (!selected && has_contextual) {
        *out=contextual;
        selected=true;
    }
    free(workspace);
    return selected;
}

static bool parse_c70_capabilities(const SurfaceCapability *capabilities,size_t count,
                                   const char *text,size_t bytes,unsigned revision,
                                   MdSurfaceDocument *out)
{
    for (size_t i=count;i>0;--i) {
        const SurfaceCapability *capability=&capabilities[i-1u];
        if (revision<capability->revision) continue;
        MdSurfaceDocument candidate={0};
        if (!capability->parse(text,bytes,&candidate)) continue;
        *out=candidate;
        return true;
    }
    return false;
}

static bool parse_c70_legacy(const char *text,size_t bytes,unsigned revision,MdSurfaceDocument *out)
{
    return parse_c70_capabilities(c70_legacy_capabilities,
        sizeof c70_legacy_capabilities/sizeof *c70_legacy_capabilities,
        text,bytes,revision,out);
}

static bool parse_c70_modern_capabilities(const char *text,size_t bytes,unsigned revision,
                                          MdSurfaceDocument *out)
{
    return parse_c70_capabilities(c70_modern_capabilities,
        sizeof c70_modern_capabilities/sizeof *c70_modern_capabilities,
        text,bytes,revision,out);
}

static bool condition_anaphora_span(const Token *tokens,size_t count,MdSurfaceSpan span)
{
    size_t at=0;
    while (at<count && tokens[at].extent.end<=span.begin) ++at;
    if (at<count && (tokens[at].kind==IF || tokens[at].kind==UNLESS)) ++at;
    if (at+1u>=count || tokens[at].kind!=ANAPHOR || tokens[at+1u].kind!=CONDITION_NAME)
        return false;
    at+=2u;
    if (at<count && tokens[at].extent.begin<span.end && tokens[at].kind==GUARD_END) ++at;
    return at==count || tokens[at].extent.begin>=span.end;
}

static void mark_condition_references(const char *text,size_t bytes,MdSurfaceProfile profile,
                                      MdSurfaceDocument *document)
{
    if (!text || !document || !document->count) return;
    bool dialogue_r3=profile.dialogue && profile.dialogue_revision>=3u;
    bool dialogue_r4=profile.dialogue && profile.dialogue_revision>=4u;
    bool dialogue_r13=profile.dialogue && profile.dialogue_revision>=13u;
    Token tokens[TOKEN_LIMIT];
    size_t count=tokenize_versioned(text,bytes,tokens,true,profile.chat,profile.dialogue,
                                    dialogue_r3,dialogue_r4,dialogue_r13,
                                    profile.c50_revision,profile.c70_revision,
                                    profile.shared_action_meanings);
    for (size_t i=0;i<document->count;++i) {
        MdSurface *clause=&document->clauses[i];
        if (!clause->condition_reference && clause->unresolved_condition.end &&
            condition_anaphora_span(tokens,count,clause->unresolved_condition))
            clause->condition_reference=true;
    }
}

bool md_surface_parse_profile(const char *text, size_t bytes, MdSurfaceProfile profile,
                              MdSurfaceDocument *out)
{
    if (!text || !out || !bytes || bytes>MD_TEXT_LIMIT ||
        (profile.dialogue_revision && !profile.dialogue) ||
        (profile.c50_revision && (!profile.chat || profile.c70_revision)) ||
        (profile.normalized_dialogue && (!profile.chat || !profile.dialogue)) ||
        (profile.normalized_greeting && (!profile.normalized_dialogue || !profile.chat || !profile.dialogue)) ||
        (profile.c70_revision && (!profile.chat || !profile.dialogue || profile.dialogue_revision<34u)))
        return false;
    if (profile.c70_revision>=49u) {
        if (!parse_modern_document_versioned(text,bytes,profile,out)) return false;
        if (profile.c70_revision>=103u) merge_work_plan_definitions(text,out);
        mark_condition_references(text,bytes,profile,out);
        return true;
    }
    bool parsed=profile.c70_revision>=5u ?
                parse_c70_legacy(text,bytes,profile.c70_revision,out) :
                profile.c50_revision>=81u ? parse_c50_document_unified(text,bytes,profile,out) :
                parse_document(text,bytes,profile,out);
    if (parsed) mark_condition_references(text,bytes,profile,out);
    return parsed;
}

