/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"

/* Native integrity checks and independent, fixed facts from uncontroversial
 * formal domains. These are not evaluation dataset questions or answers. */
static const char *const origin="体系属性増設";
static size_t good,total;
static void test(bool ok, const char *subject, const char *relation) {
    total++; if(ok) good++; else fprintf(stderr,"FAIL: %s [%s]\n",subject,relation);
}
static bool evidence(Knowledge *k,const char *s,const char *r,const char *value,bool exact) {
    Evidence e={0};
    bool ok=kb_collect(k,s,r,&e)&&e.n==1&&
        (exact?!strcmp(e.e[0].value,value):strstr(e.e[0].value,value)!=NULL)&&
        strstr(e.e[0].document,s)&&strstr(e.e[0].document,r)&&strstr(e.e[0].origin,origin);
    if(!ok)fprintf(stderr,"expected=%s, observed=%s\n",value,e.n?e.e[0].value:"(none)");
    evidence_free(&e);
    return ok;
}

static void atomic_coordinates(Knowledge *k) {
    static const char *const names[]={
        "水素","ヘリウム","リチウム","ベリリウム","ホウ素","炭素","窒素","酸素","フッ素","ネオン",
        "ナトリウム","マグネシウム","アルミニウム","ケイ素","リン","硫黄","塩素","アルゴン","カリウム","カルシウム",
        "スカンジウム","チタン","バナジウム","クロム","マンガン","鉄","コバルト","ニッケル","銅","亜鉛",
        "ガリウム","ゲルマニウム","ヒ素","セレン","臭素","クリプトン","ルビジウム","ストロンチウム","イットリウム","ジルコニウム",
        "ニオブ","モリブデン","テクネチウム","ルテニウム","ロジウム","パラジウム","銀","カドミウム","インジウム","スズ",
        "アンチモン","テルル","ヨウ素","キセノン","セシウム","バリウム","ランタン","セリウム","プラセオジム","ネオジム",
        "プロメチウム","サマリウム","ユウロピウム","ガドリニウム","テルビウム","ジスプロシウム","ホルミウム","エルビウム","ツリウム","イッテルビウム",
        "ルテチウム","ハフニウム","タンタル","タングステン","レニウム","オスミウム","イリジウム","白金","金","水銀",
        "タリウム","鉛","ビスマス","ポロニウム","アスタチン","ラドン","フランシウム","ラジウム","アクチニウム","トリウム",
        "プロトアクチニウム","ウラン","ネプツニウム","プルトニウム","アメリシウム","キュリウム","バークリウム","カリホルニウム","アインスタイニウム","フェルミウム",
        "メンデレビウム","ノーベリウム","ローレンシウム","ラザホージウム","ドブニウム","シーボーギウム","ボーリウム","ハッシウム","マイトネリウム","ダームスタチウム",
        "レントゲニウム","コペルニシウム","ニホニウム","フレロビウム","モスコビウム","リバモリウム","テネシン","オガネソン"
    };
    static const char *const sym[]={
        "H","He","Li","Be","B","C","N","O","F","Ne","Na","Mg","Al","Si","P","S","Cl","Ar","K","Ca",
        "Sc","Ti","V","Cr","Mn","Fe","Co","Ni","Cu","Zn","Ga","Ge","As","Se","Br","Kr","Rb","Sr","Y","Zr",
        "Nb","Mo","Tc","Ru","Rh","Pd","Ag","Cd","In","Sn","Sb","Te","I","Xe","Cs","Ba","La","Ce","Pr","Nd",
        "Pm","Sm","Eu","Gd","Tb","Dy","Ho","Er","Tm","Yb","Lu","Hf","Ta","W","Re","Os","Ir","Pt","Au","Hg",
        "Tl","Pb","Bi","Po","At","Rn","Fr","Ra","Ac","Th","Pa","U","Np","Pu","Am","Cm","Bk","Cf","Es","Fm",
        "Md","No","Lr","Rf","Db","Sg","Bh","Hs","Mt","Ds","Rg","Cn","Nh","Fl","Mc","Lv","Ts","Og"
    };
    static const unsigned last[]={2,10,18,36,54,86,118};
    test(sizeof names/sizeof *names==118&&sizeof sym/sizeof *sym==118,"周期表","118元素");
    unsigned period=1;
    for(size_t i=0;i<sizeof names/sizeof *names;i++) {
        unsigned z=(unsigned)i+1;
        while(z>last[period-1])period++;
        char n[24],p[48];
        snprintf(n,sizeof n,"%u",z);snprintf(p,sizeof p,"第%u周期",period);
        test(evidence(k,names[i],"原子番号",n,true),names[i],"原子番号");
        test(evidence(k,names[i],"元素記号",sym[i],true),names[i],"元素記号");
        test(evidence(k,names[i],"周期",p,true),names[i],"周期");
    }
    static const char *const group[][2]={
        {"水素","第1族"},{"ヘリウム","第18族"},{"ナトリウム","第1族"},
        {"カルシウム","第2族"},{"スカンジウム","第3族"},{"鉄","第8族"},
        {"銅","第11族"},{"亜鉛","第12族"},{"ホウ素","第13族"},
        {"炭素","第14族"},{"窒素","第15族"},{"酸素","第16族"},
        {"フッ素","第17族"},{"アルゴン","第18族"},{"ハフニウム","第4族"},
        {"ダームスタチウム","第10族"},{"ニホニウム","第13族"},{"テネシン","第17族"}
    };
    for(size_t i=0;i<sizeof group/sizeof *group;i++)
        test(evidence(k,group[i][0],"族",group[i][1],true),group[i][0],"族");
    test(evidence(k,"ネオジム","元素系列","ランタノイド",true),"ネオジム","系列");
    test(evidence(k,"トリウム","元素系列","アクチノイド",true),"トリウム","系列");
    /* Group-3 assignment in the f-block is not a fixed asserted fact. */
    Evidence e={0}; test(kb_collect(k,"ルテチウム","族",&e)&&!e.n,"ルテチウム","族未確定");
    evidence_free(&e);
}
static void geographic_coordinates(Knowledge *k) {
    static const char *const administrative[][2]={
        {"北海道","札幌市"},{"青森県","青森市"},{"岩手県","盛岡市"},{"宮城県","仙台市"},{"秋田県","秋田市"},{"山形県","山形市"},{"福島県","福島市"},
        {"茨城県","水戸市"},{"栃木県","宇都宮市"},{"群馬県","前橋市"},{"埼玉県","さいたま市"},{"千葉県","千葉市"},{"東京都","新宿区"},{"神奈川県","横浜市"},
        {"新潟県","新潟市"},{"富山県","富山市"},{"石川県","金沢市"},{"福井県","福井市"},{"山梨県","甲府市"},{"長野県","長野市"},{"岐阜県","岐阜市"},{"静岡県","静岡市"},{"愛知県","名古屋市"},
        {"三重県","津市"},{"滋賀県","大津市"},{"京都府","京都市"},{"大阪府","大阪市"},{"兵庫県","神戸市"},{"奈良県","奈良市"},{"和歌山県","和歌山市"},
        {"鳥取県","鳥取市"},{"島根県","松江市"},{"岡山県","岡山市"},{"広島県","広島市"},{"山口県","山口市"},
        {"徳島県","徳島市"},{"香川県","高松市"},{"愛媛県","松山市"},{"高知県","高知市"},
        {"福岡県","福岡市"},{"佐賀県","佐賀市"},{"長崎県","長崎市"},{"熊本県","熊本市"},{"大分県","大分市"},{"宮崎県","宮崎市"},{"鹿児島県","鹿児島市"},{"沖縄県","那覇市"}
    };
    test(sizeof administrative/sizeof *administrative==47,"都道府県","47");
    for(size_t i=0;i<sizeof administrative/sizeof *administrative;i++) {
        test(evidence(k,administrative[i][0],"庁所在地",administrative[i][1],true),administrative[i][0],"庁所在地");
        test(evidence(k,administrative[i][1],"所在地",administrative[i][0],true),administrative[i][1],"所在地");
    }
    test(evidence(k,"三重県","地方区分","区分",false),"三重県","区分の規約差");
}

static void unit_coordinates(Knowledge *k) {
    static const char *const units[][2]={
        {"メートル","m"},{"キログラム","kg"},{"秒","s"},{"アンペア","A"},{"ケルビン","K"},{"モル","mol"},{"カンデラ","cd"},
        {"ニュートン","N"},{"パスカル","Pa"},{"ジュール","J"},{"ワット","W"},{"クーロン","C"},{"電圧単位ボルト","V"},
        {"オーム","Ω"},{"ジーメンス","S"},{"ファラド","F"},{"ヘンリー","H"},{"ウェーバ","Wb"},{"テスラ","T"},
        {"ヘルツ","Hz"},{"ルーメン","lm"},{"ルクス","lx"},{"ラジアン","rad"},{"ステラジアン","sr"},{"ベクレル","Bq"},
        {"グレイ","Gy"},{"シーベルト","Sv"},{"触媒活性単位カタール","kat"}
    };
    for(size_t i=0;i<sizeof units/sizeof *units;i++)test(evidence(k,units[i][0],"単位記号",units[i][1],true),units[i][0],"単位記号");
    static const struct {const char *name,*sym;int exponent;} p[]={
        {"クエタ","Q",30},{"ロナ","R",27},{"ヨタ","Y",24},{"ゼタ","Z",21},{"エクサ","E",18},{"ペタ","P",15},{"テラ","T",12},{"ギガ","G",9},{"メガ","M",6},{"キロ","k",3},{"ヘクト","h",2},{"デカ","da",1},{"デシ","d",-1},{"センチ","c",-2},{"ミリ","m",-3},{"マイクロ","μ",-6},{"ナノ","n",-9},{"ピコ","p",-12},{"フェムト","f",-15},{"アト","a",-18},{"ゼプト","z",-21},{"ヨクト","y",-24},{"ロント","r",-27},{"クエクト","q",-30}
    };
    for(size_t i=0;i<sizeof p/sizeof *p;i++) {
        char s[96],n[48];snprintf(s,sizeof s,"SI接頭語%s",p[i].name);snprintf(n,sizeof n,"10^(%d)",p[i].exponent);
        test(evidence(k,s,"倍率",n,true),s,"倍率");
        test(evidence(k,s,"接頭語記号",p[i].sym,true),s,"接頭語記号");
    }
    /* The electrical measurement unit and threaded mechanical part are
       distinct despite their identical conventional Japanese word forms. */
    Evidence e={0};
    test(kb_collect(k,"ボルト","分類",&e)&&e.n==1&&!strcmp(e.e[0].value,"歯車・機械要素"),"ボルト","既存分類");
    evidence_free(&e);
    test(kb_collect(k,"電圧単位ボルト","単位記号",&e)&&e.n==1&&!strcmp(e.e[0].value,"V"),"電圧単位ボルト","単位記号");
    evidence_free(&e);
}

static void integrity(Knowledge *k) {
    size_t count=0;
    for(size_t i=0;i<k->count;i++) {
        const Fact *f=&k->facts[i];
        if(!strstr(f->origin,origin))continue;
        count++;
        test(evidence(k,f->subject,f->relation,f->value,true),f->subject,f->relation);
    }
    test(count>=3070,"大規模体系属性","3070以上");
    /* Missing observations must stay missing; no fictional price introduced. */
    Evidence e={0};
    test(kb_collect(k,"発電機","費用",&e)&&!e.n,"発電機","価格未観測");evidence_free(&e);
    test(kb_collect(k,"電動機","費用",&e)&&!e.n,"電動機","価格未観測");evidence_free(&e);
}

static void classification(Knowledge *k) {
    static const char *const path[][3]={
        {"ニホニウム","化学元素","第13族元素"},
        {"セレン","化学元素","第16族元素"},
        {"ネオジム","化学元素","ランタノイド"},
        {"トリウム","化学元素","アクチノイド"},
        {"最大公約数","整数の性質","公約数"},
        {"等比数列","数学的対象","数列"},
        {"細菌","生物","原核生物"},
        {"リソソーム","細胞構造","細胞小器官"},
        {"和歌","文化概念","文学形式"},
        {"短歌","文学形式","和歌"},
        {"共鳴器","音響機器","共鳴器"},
        {"東京都","社会制度","地方公共団体"}
    };
    for(size_t i=0;i<sizeof path/sizeof *path;i++) {
        Evidence e={0};
        bool ok=kb_is_a(k,path[i][0],path[i][1],&e)&&e.n==1&&
            strstr(e.e[0].value,path[i][2])&&strstr(e.e[0].value,path[i][1]);
        test(ok,path[i][0],path[i][1]);evidence_free(&e);
    }
    Evidence e={0};test(kb_is_a(k,"東京都","化学元素",&e)&&!e.n,"東京都","誤分類禁止");evidence_free(&e);
}

static void normal_chat(const MdChatConfig *cfg) {
    static const char *const qs[][2]={
        {"鉄の原子番号は？","26"},
        {"ニホニウムの元素記号は何ですか？","Nh"},
        {"オガネソンの周期は何ですか？","第7周期"},
        {"ネオジムの元素系列は？","ランタノイド"},
        {"フッ素の族は？","第17族"},
        {"神奈川県の県庁所在地は？","横浜市"},
        {"東京都の都庁所在地は何ですか？","新宿区"},
        {"札幌市の所在地は何ですか？","北海道"},
        {"京都府の府庁所在地は？","京都市"},
        {"SI接頭語キロの倍率は？","10^(3)"},
        {"ウェーバの単位記号は何ですか？","Wb"},
        {"電圧単位ボルトの単位記号は？","V"},
        {"最大公約数の原理は？","互除法"},
        {"オイラーの公式の式は何ですか？","cosx+i sinx"},
        {"標本平均の式は？","Σ"},
        {"正接の式は何ですか？","sinθ/cosθ"},
        {"円錐の式は何ですか？","πr²h/3"},
        {"固有値の式は何ですか？","Av=λv"},
        {"相関係数の制約は何ですか？","因果関係"},
        {"角運動量の式は？","r×p"},
        {"フックの法則の式は？","F=-kx"},
        {"光ファイバーの原理は何ですか？","屈折率差"},
        {"ドップラー効果の用途は何ですか？","速度計測"},
        {"ヤング率の単位は何ですか？","Pa"},
        {"焼鈍の用途は何ですか？","軟化"},
        {"鉄筋コンクリートの構成は何ですか？","鉄筋"},
        {"クリープの用途は何ですか？","高温"},
        {"遺伝情報の翻訳の出力は何ですか？","ポリペプチド"},
        {"アーキアの具体例は？","メタン生成"},
        {"細胞骨格の用途は？","細胞形態"},
        {"リソソームの原理は？","加水分解酵素"},
        {"コドンの構成は？","3塩基"},
        {"ニューロンの用途は？","情報"},
        {"血圧の制約は何ですか？","条件"},
        {"抗体の原理は？","抗原"},
        {"概日リズムの原理は？","生物時計"},
        {"積乱雲の原理は？","上昇気流"},
        {"月食の原因は何ですか？","位置関係"},
        {"海溝の原理は何ですか？","沈み込み"},
        {"仮想機械の用途は？","実行環境"},
        {"デッドロックの原因は？","資源待ち"},
        {"リファクタリングの用途は？","保守性"},
        {"回帰試験の用途は？","退行"},
        {"UTF-8の原理は何ですか？","ASCII"},
        {"誤り訂正符号の用途は？","信頼性"},
        {"認可の制約は？","認証"},
        {"貸借対照表の構成は？","資産、負債"},
        {"比較優位の原理は？","機会費用"},
        {"国内総生産の用途は？","経済活動"},
        {"議会の用途は？","立法"},
        {"契約の制約は何ですか？","適用法"},
        {"三平方の定理の用途は？","直角三角形"},
        {"和歌の具体例は？","短歌"},
        {"俳句の構成は？","五・七・五"},
        {"透視図法の原理は？","投影"},
        {"オクターブの式は？","2"},
        {"短歌は文学形式の一種ですか？","成立"},
        {"細菌は生物の一種ですか？","成立"}
    };
    for(size_t i=0;i<sizeof qs/sizeof *qs;i++) {
        MdChat *chat=md_chat_open(cfg); MdChatReply r={0};
        bool ok=chat&&md_chat_turn(chat,qs[i][0],&r)&&r.resolved&&r.decision_actions&&!r.web_searches&&r.text&&strstr(r.text,qs[i][1]);
        if(!ok)fprintf(stderr,"ordinary got %s expected %s\n",r.text?r.text:"(none)",qs[i][1]);
        test(ok,qs[i][0],"ordinary HDS");md_chat_reply_free(&r); if(chat)md_chat_close(chat);
    }
}

int main(void) {
    Knowledge k={0}; MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    if(!kb_open(&k,cfg.knowledge_path,cfg.vocabulary_path,NULL))return 1;
    integrity(&k);atomic_coordinates(&k);geographic_coordinates(&k);unit_coordinates(&k);classification(&k);normal_chat(&cfg);
    printf("Japanese systematic knowledge: %zu/%zu, facts=%zu aliases=%zu\n",good,total,k.count,k.alias_count);
    kb_close(&k); return good==total?0:1;
}
