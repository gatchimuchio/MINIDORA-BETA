/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"

/* Independent Japanese-domain fixtures, not public evaluation questions.
 * Verify exact knowledge ownership, explicit relation projection, aliases,
 * multi-hop classifications and normal HDS-backed ordinary chat entry. */
typedef struct {
    const char *surface, *subject, *relation, *contains;
} Case;

static const Case cases[] = {
    {"電磁誘導","電磁誘導","原理","レンツ"},
    {"誘導係数","インダクタンス","単位","H"},
    {"電気容量","静電容量","単位","F"},
    {"導電率","電気伝導率","単位","S/m"},
    {"キャパシタ","コンデンサ","構成","誘電体"},
    {"ダイオード","ダイオード","用途","整流"},
    {"発光ダイオード","発光ダイオード","入力","電気エネルギー"},
    {"LED","発光ダイオード","出力","光エネルギー"},
    {"フォトダイオード","フォトダイオード","入力","光"},
    {"サーミスタ","サーミスタ","原理","温度依存性"},
    {"継電器","リレー","用途","回路の切替"},
    {"ブレーカー","遮断器","用途","保護"},
    {"絶縁体","絶縁体","用途","電気的分離"},
    {"太陽電池","太陽電池","出力","電気エネルギー"},
    {"変圧器","変圧器","構成","一次巻線"},
    {"電動機","電動機","原理","電磁力"},
    {"整流器","整流器","入力","交流電力"},
    {"インバーター","インバータ","出力","交流電力"},
    {"力率","力率","単位","無次元"},
    {"熱放射","熱放射","原理","電磁波"},
    {"比熱","比熱容量","式","mcΔT"},
    {"冷凍機","冷凍機","原理","圧縮"},
    {"ボールベアリング","玉軸受","構成","保持器"},
    {"遠心ポンプ","遠心ポンプ","構成","羽根車"},
    {"容積式ポンプ","容積式ポンプ","原理","容積の増減"},
    {"往復動ポンプ","往復動ポンプ","用途","定量送液"},
    {"ガスタービン","ガスタービン","原理","熱力学サイクル"},
    {"復水器","復水器","出力","凝縮液"},
    {"軸継手","カップリング","用途","動力伝達"},
    {"チェックバルブ","逆止弁","用途","逆流防止"},
    {"キャビテーション","キャビテーション","リスク","壊食"},
    {"流量","流量","式","Q=Av"},
    {"密度","密度","式","ρ=m/V"},
    {"レイノルズ数","レイノルズ数","単位","無次元"},
    {"熱電対","熱電対","原理","ゼーベック効果"},
    {"測温抵抗体","測温抵抗体","出力","抵抗値"},
    {"PID制御","PID制御","構成","積分項"},
    {"共有結合","共有結合","原理","電子密度"},
    {"触媒","触媒","制約","平衡定数"},
    {"化学平衡","化学平衡","原理","速度が釣り合う"},
    {"還元反応","還元反応","定義","酸化数が減少"},
    {"溶液","溶液","構成","溶媒と溶質"},
    {"モル質量","モル質量","式","M=m/n"},
    {"アボガドロ定数","アボガドロ定数","値","6.02214076"},
    {"同位体","同位体","定義","中性子数が異なる"},
    {"陽子","陽子","構成","アップ2個"},
    {"細胞膜","細胞膜","構成","脂質二重層"},
    {"ミトコンドリア","ミトコンドリア","用途","ATP生成"},
    {"葉緑体","葉緑体","入力","光エネルギー"},
    {"ゴルジ装置","ゴルジ体","用途","加工と輸送"},
    {"リボソーム","リボソーム","出力","ポリペプチド"},
    {"タンパク質","タンパク質","構成","アミノ酸"},
    {"グルコース","ブドウ糖","式","C6H12O6"},
    {"でんぷん","デンプン","構成","アミロペクチン"},
    {"解糖系","解糖系","出力","ピルビン酸"},
    {"毛細血管","毛細血管","定義","物質交換"},
    {"赤血球","赤血球","原理","可逆的結合"},
    {"基本ソフトウェア","オペレーティングシステム","用途","資源管理"},
    {"カーネル","カーネル","用途","メモリ"},
    {"ソリッドステートドライブ","SSD","用途","永続保存"},
    {"リンカー","リンカ","入力","オブジェクトファイル"},
    {"構文解析","構文解析","出力","構文木"},
    {"ハッシュテーブル","ハッシュ表","原理","衝突を処理"},
    {"二分探索","二分探索","制約","整列"},
    {"幅優先探索","幅優先探索","用途","最短経路"},
    {"電子署名","電子署名","制約","真正性"},
    {"正三角形","正三角形","原理","60度"},
    {"対数関数","対数関数","定義","指数関数の逆関数"},
    {"反比例","反比例","式","k/x"},
    {"微分","微分","用途","変化率"},
    {"標準偏差","標準偏差","式","√"},
    {"相関係数","相関係数","制約","因果関係は確定できない"},
    {"プレートテクトニクス","プレートテクトニクス","原理","プレートの移動"},
    {"火成岩","火成岩","具体例","玄武岩"},
    {"花こう岩","花崗岩","構成","石英"},
    {"三角州","デルタ","原理","運搬物が堆積"},
    {"水循環","水循環","構成","降水"},
    {"露点","露点","用途","結露の予測"},
    {"相対湿度","相対湿度","定義","飽和水蒸気圧"},
    {"助詞","助詞","用途","格関係"},
    {"必要条件","必要条件","式","Q⇒P"},
    {"十分条件","十分条件","式","P⇒Q"},
    {"帰無仮説","帰無仮説","制約","証明ではない"},
    {"対照実験","対照実験","用途","介入と観測結果"},
    {"分解能","分解能","制約","正確さ"},
    {"立法","立法","具体例","法律の制定"},
    {"機会費用","機会費用","定義","断念した代替選択"},
    {"インフレ","インフレーション","定義","一般物価水準が継続的に上昇"},
    {"複利","複利","式","A=P(1+r)^n"},
};

static bool direct(Knowledge *k, const Case *c) {
    Evidence e={0};
    const char *canonical=kb_alias(k,"entity",c->surface);
    bool ok=strcmp(canonical,c->subject)==0 &&
        kb_collect(k,canonical,c->relation,&e) && e.n==1 &&
        e.e[0].value && strstr(e.e[0].value,c->contains) &&
        e.e[0].origin && strstr(e.e[0].origin,"独立日本語正準") &&
        e.e[0].document && strstr(e.e[0].document,c->subject) &&
        strstr(e.e[0].document,c->relation);
    if(!ok) fprintf(stderr,"direct failed: %s [%s/%s] want=%s got=%s\n",
        c->surface,canonical,c->relation,c->contains,e.n?e.e[0].value:"(none)");
    evidence_free(&e);
    return ok;
}

static bool ordinary(const MdChatConfig *config, const Case *c) {
    MdChat *chat=md_chat_open(config);
    char q[1024]; snprintf(q,sizeof q,"%sの%sは何ですか？",c->surface,c->relation);
    MdChatReply r={0};
    bool ok=chat && md_chat_turn(chat,q,&r) && r.resolved &&
        r.decision_actions && !r.web_searches && r.text &&
        strstr(r.text,c->contains) && strstr(r.text,"独立日本語正準");
    if(!ok)fprintf(stderr,"ordinary failed: %s expected=%s got=%s\n",q,c->contains,r.text?r.text:"(none)");
    md_chat_reply_free(&r);
    if(chat) md_chat_close(chat);
    return ok;
}

static bool class_path(Knowledge *k,const char *subject,const char *target,const char *through) {
    Evidence e={0};
    bool ok=kb_is_a(k,subject,target,&e) && e.n==1 &&
        strstr(e.e[0].value,subject) && strstr(e.e[0].value,target) &&
        strstr(e.e[0].value,through);
    if(!ok)fprintf(stderr,"classification failed: %s → %s\n",subject,target);
    evidence_free(&e);
    return ok;
}

int main(void) {
    Knowledge k={0};
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    if(!kb_open(&k,cfg.knowledge_path,cfg.vocabulary_path,NULL))return 1;
    size_t passed=0, total=0;
    for(size_t i=0;i<sizeof cases/sizeof *cases;i++) {
        total++; if(direct(&k,&cases[i]))passed++;
        total++; if(ordinary(&cfg,&cases[i]))passed++;
    }
    static const char *paths[][3] = {
        {"遠心ポンプ","機械","ポンプ"},
        {"歯車ポンプ","機械","容積式ポンプ"},
        {"玉軸受","人工物","軸受"},
        {"滑り軸受","人工物","軸受"},
        {"蒸気タービン","機械","タービン"},
        {"復水器","機械","熱交換器"},
        {"葉緑体","細胞構造","細胞小器官"},
        {"ミトコンドリア","細胞構造","細胞小器官"},
        {"正三角形","多角形","三角形"},
        {"一次関数","数学的対象","関数"},
        {"コンデンサ","人工物","電子部品"},
        {"樹脂","哺乳類",NULL}
    };
    for(size_t i=0;i<sizeof paths/sizeof *paths;i++) {
        total++;
        if(paths[i][2]) {
            if(class_path(&k,paths[i][0],paths[i][1],paths[i][2]))passed++;
        } else {
            Evidence e={0};
            if(kb_is_a(&k,paths[i][0],paths[i][1],&e)&&!e.n)passed++;
            evidence_free(&e);
        }
    }
    /* Missing coordinates and unrelated classification may not generate
       affirmative evidence. New data does not alter an existing fact. */
    {
        Evidence e={0};
        total++; if(kb_collect(&k,"遠心ポンプ","首都",&e)&&e.n==0)passed++;
        evidence_free(&e);
        total++; if(kb_is_a(&k,"遠心ポンプ","哺乳類",&e)&&e.n==0)passed++;
        evidence_free(&e);
        total++; if(kb_collect(&k,"発電機","分類",&e)&&e.n==1&&
            !strcmp(e.e[0].value,"電気機器"))passed++;
        evidence_free(&e);
    }
    printf("Japanese knowledge expansion: %zu/%zu, facts=%zu aliases=%zu\n",
        passed,total,k.count,k.alias_count);
    kb_close(&k);
    return passed==total?0:1;
}
