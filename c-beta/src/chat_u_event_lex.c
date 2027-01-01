/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_event.h"
/* General predicate equivalence classes: literal synonymous relations only;
 * distinct acquisition, gifting, payment, ownership, and transport remain
 * distinct. English and other inflections are adapters, Japanese is the key. */
#define L(key,flags,base,forms,nom,agent) {key,flags,base,forms,nom,agent}
#define M UE_MOVE
#define T (UE_TRANSFER|UE_DATIVE)
#define S UE_SPEECH
#define I UE_INTRANS
#define A UE_ABSTRACT
#define R UE_RECEPTION
#define C UE_CREATION
#define V UE_STATIVE
#define X UE_MATERIAL
const UELex ue_lexicon[]={
 L("購入",R,"buy","bought|bought","purchase","buyer"),L("購入",R,"purchase",NULL,"purchase","purchaser"),
 L("取得",R,"acquire",NULL,"acquisition",NULL),L("取得",R,"obtain",NULL,"attainment",NULL),
 L("販売",T,"sell","sold|sold","sale","seller"),L("販売",T,"vend",NULL,NULL,"vendor"),
 L("贈与",T,"give","gave|given","gift","giver"),L("寄贈",T,"donate",NULL,"donation","donor"),L("寄贈",T,"contribute",NULL,"contribution","contributor"),
 L("支払",T,"pay","paid|paid","payment","payer"),L("貸与",T,"lend","lent|lent","loan","lender"),L("貸与",T,"loan",NULL,NULL,NULL),
 L("借用",R,"borrow",NULL,"borrowing","borrower"),L("受領",R,"receive",NULL,"receipt","recipient"),L("受領",R,"accept",NULL,"acceptance",NULL),
 L("返却",T|M,"return",NULL,"return",NULL),L("返却",T|M,"give back","gave back|given back",NULL,NULL),
 L("持参",M,"bring","brought|brought",NULL,NULL),L("運搬",M,"carry",NULL,"carriage","carrier"),L("運搬",M,"transport",NULL,"transportation",NULL),
 L("発送",T|M,"send","sent|sent","sending","sender"),L("発送",T|M,"dispatch",NULL,"dispatch",NULL),
 L("配達",T|M,"deliver",NULL,"delivery",NULL),L("配達",T|M,"ship",NULL,"shipment",NULL),
 L("手渡し",T,"hand",NULL,NULL,NULL),L("手渡し",T,"hand over",NULL,"handover",NULL),L("譲渡",T,"transfer",NULL,"transfer",NULL),
 L("割当",T,"assign",NULL,"assignment",NULL),L("割当",T,"allocate",NULL,"allocation",NULL),
 L("供給",T,"provide",NULL,"provision","provider"),L("供給",T,"supply",NULL,"supply","supplier"),
 L("提供",T,"offer",NULL,"offer",NULL),L("授与",T,"award",NULL,"award",NULL),L("授与",T,"bestow",NULL,NULL,NULL),
 L("拒否",A,"refuse",NULL,"refusal",NULL),L("拒否",A,"decline",NULL,NULL,NULL),L("拒絶",A,"reject",NULL,"rejection",NULL),
 L("発見",A,"discover",NULL,"discovery","discoverer"),L("発見",A,"find","found|found","finding","finder"),
 L("発明",C,"invent",NULL,"invention","inventor"),L("製作",C|X,"make","made|made","making","maker"),L("製作",C|X,"create",NULL,"creation","creator"),
 L("建設",C|X,"build","built|built","construction","builder"),L("建設",C|X,"construct",NULL,"construction","constructor"),L("建設",C|X,"erect",NULL,NULL,NULL),
 L("設立",C,"found",NULL,"foundation","founder"),L("設立",C,"establish",NULL,"establishment","founder"),L("設立",C,"set up","set up|set up",NULL,NULL),
 L("設計",C,"design",NULL,"design","designer"),L("執筆",C,"write","wrote|written","writing","writer"),L("執筆",C,"author",NULL,"authorship","author"),
 L("作曲",C,"compose",NULL,"composition","composer"),L("出版",C,"publish",NULL,"publication","publisher"),L("出版",C,"issue",NULL,"issuance",NULL),
 L("描画",C,"draw","drew|drawn","drawing",NULL),L("塗装",C,"paint",NULL,"painting","painter"),
 L("製造",C|X,"manufacture",NULL,"manufacture","manufacturer"),L("製造",C|X,"produce",NULL,"production","producer"),L("組立",C|X,"assemble",NULL,"assembly",NULL),
 L("修理",C,"repair",NULL,"repair",NULL),L("修理",C,"fix",NULL,NULL,NULL),L("修復",C,"restore",NULL,"restoration",NULL),
 L("破壊",0,"destroy",NULL,"destruction",NULL),L("破壊",0,"demolish",NULL,"demolition",NULL),L("破壊",0,"wreck",NULL,"wreck",NULL),
 L("損傷",0,"damage",NULL,"damage",NULL),L("損傷",0,"harm",NULL,NULL,NULL),L("負傷",0,"injure",NULL,"injury",NULL),L("負傷",0,"wound",NULL,"wound",NULL),
 L("救出",0,"rescue",NULL,"rescue","rescuer"),L("救出",0,"save",NULL,NULL,NULL),L("保護",0,"protect",NULL,"protection","protector"),L("保護",0,"safeguard",NULL,NULL,NULL),
 L("死亡",I,"die","died|died","death",NULL),L("死亡",I,"pass away",NULL,NULL,NULL),L("殺害",0,"kill",NULL,"killing","killer"),L("殺害",0,"slay","slew|slain",NULL,NULL),
 L("誕生",I,"be born","was born|been born","birth",NULL),L("生存",V|I,"survive",NULL,"survival","survivor"),
 L("居住",V|M|I,"live",NULL,"residence","resident"),L("居住",V|M|I,"reside",NULL,"residency",NULL),L("滞在",M|I,"stay",NULL,"stay",NULL),L("滞在",M|I,"remain",NULL,NULL,NULL),
 L("移住",M|I,"move",NULL,"move",NULL),L("移住",M|I,"relocate",NULL,"relocation",NULL),L("移住",M|I,"migrate",NULL,"migration","migrant"),
 L("移動",M|I,"go","went|gone",NULL,NULL),L("旅行",M|I,"travel",NULL,"travel","traveler"),L("旅行",M|I,"journey",NULL,"journey",NULL),
 L("到着",M|I,"arrive",NULL,"arrival",NULL),L("到着",M,"reach",NULL,NULL,NULL),L("出発",M|I,"depart",NULL,"departure",NULL),L("出発",M,"leave","left|left",NULL,NULL),
 L("訪問",M,"visit",NULL,"visit","visitor"),L("入場",M,"enter",NULL,"entry",NULL),L("退出",M,"exit",NULL,"exit",NULL),L("渡航",M,"cross",NULL,"crossing",NULL),
 L("脱出",M,"escape",NULL,"escape",NULL),L("脱出",M,"flee","fled|fled",NULL,NULL),L("帰還",M|I,"come back","came back|come back",NULL,NULL),
 L("歩行",M|I,"walk",NULL,"walk",NULL),L("走行",M|I,"run","ran|run","run","runner"),L("飛行",M|I,"fly","flew|flown","flight","flier"),L("航海",M|I,"sail",NULL,"voyage","sailor"),
 L("運転",M,"drive","drove|driven","drive","driver"),L("騎乗",M,"ride","rode|ridden","ride","rider"),
 L("配置",0,"place",NULL,"placement",NULL),L("配置",0,"put","put|put",NULL,NULL),L("除去",0,"remove",NULL,"removal",NULL),L("除去",0,"take away","took away|taken away",NULL,NULL),
 L("保管",0,"store",NULL,"storage",NULL),L("保管",0,"keep","kept|kept",NULL,NULL),L("収集",0,"collect",NULL,"collection","collector"),L("収集",0,"gather",NULL,"gathering",NULL),
 L("紛失",0,"lose","lost|lost","loss",NULL),L("盗難",0,"steal","stole|stolen","theft","thief"),L("隠蔽",0,"hide","hid|hidden","concealment",NULL),L("隠蔽",0,"conceal",NULL,NULL,NULL),
 L("開放",0,"open",NULL,"opening",NULL),L("閉鎖",0,"close",NULL,"closure",NULL),L("閉鎖",0,"shut","shut|shut",NULL,NULL),L("解錠",0,"unlock",NULL,NULL,NULL),L("施錠",0,"lock",NULL,NULL,NULL),
 L("開始",A,"begin","began|begun","beginning",NULL),L("開始",A,"start",NULL,"start",NULL),L("開始",A,"commence",NULL,"commencement",NULL),
 L("終了",A,"finish",NULL,"completion",NULL),L("終了",A,"complete",NULL,"completion",NULL),L("終了",A,"conclude",NULL,"conclusion",NULL),L("中止",A,"stop",NULL,"cessation",NULL),L("継続",A,"continue",NULL,"continuation",NULL),
 L("終了",A,"end",NULL,"end",NULL),L("中止",A,"cancel",NULL,"cancellation",NULL),L("延期",A,"postpone",NULL,"postponement",NULL),L("延期",A,"delay",NULL,"delay",NULL),
 L("発言",S,"say","said|said",NULL,NULL),L("発言",S,"state",NULL,"statement",NULL),L("発言",S,"remark",NULL,"remark",NULL),L("発言",S,"declare",NULL,"declaration",NULL),
 L("伝達",S|UE_DATIVE,"tell","told|told",NULL,NULL),L("通知",S|UE_DATIVE,"inform",NULL,"notification",NULL),L("通知",S|UE_DATIVE,"notify",NULL,"notification",NULL),
 L("発表",S,"announce",NULL,"announcement",NULL),L("報告",S,"report",NULL,"report",NULL),L("説明",S,"explain",NULL,"explanation",NULL),L("説明",S,"clarify",NULL,"clarification",NULL),
 L("尋問",S,"question",NULL,"question",NULL),L("質問",S|UE_DATIVE,"ask",NULL,"question",NULL),L("回答",S,"answer",NULL,"answer",NULL),L("回答",S,"respond",NULL,"response",NULL),L("回答",S,"reply",NULL,"reply",NULL),
 L("議論",S,"discuss",NULL,"discussion",NULL),L("議論",S,"debate",NULL,"debate",NULL),L("相談",S,"consult",NULL,"consultation",NULL),L("助言",S|UE_DATIVE,"advise",NULL,"advice","adviser"),L("警告",S|UE_DATIVE,"warn",NULL,"warning",NULL),
 L("依頼",S|UE_DATIVE,"request",NULL,"request",NULL),L("指示",S|UE_DATIVE,"instruct",NULL,"instruction","instructor"),L("命令",S|UE_DATIVE,"order",NULL,"order",NULL),
 L("勧告",S,"recommend",NULL,"recommendation",NULL),L("提案",S,"suggest",NULL,"suggestion",NULL),L("提案",S,"propose",NULL,"proposal",NULL),
 L("約束",S,"promise",NULL,"promise",NULL),L("謝罪",S|I,"apologize",NULL,"apology",NULL),L("謝罪",S|I,"apologise",NULL,NULL,NULL),L("祝福",S,"congratulate",NULL,"congratulation",NULL),L("称賛",S,"praise",NULL,"praise",NULL),L("批判",S,"criticize",NULL,"criticism",NULL),L("批判",S,"criticise",NULL,NULL,NULL),
 L("会談",0,"meet","met|met","meeting",NULL),L("遭遇",0,"encounter",NULL,"encounter",NULL),L("結婚",0,"marry",NULL,"marriage",NULL),L("結婚",0,"wed","wed|wed",NULL,NULL),L("離婚",0,"divorce",NULL,"divorce",NULL),
 L("参加",0,"join",NULL,NULL,NULL),L("参加",0,"take part in","took part in|taken part in","participation","participant"),L("参加",0,"participate in",NULL,"participation","participant"),L("出席",0,"attend",NULL,"attendance","attendee"),
 L("競争",0,"compete",NULL,"competition","competitor"),L("勝利",0,"win","won|won","victory","winner"),L("敗北させる",0,"defeat",NULL,"defeat",NULL),L("敗北させる",0,"beat","beat|beaten",NULL,NULL),
 L("選択",A,"choose","chose|chosen","choice",NULL),L("選択",A,"select",NULL,"selection",NULL),L("任命",0,"appoint",NULL,"appointment",NULL),L("選挙",0,"elect",NULL,"election",NULL),
 L("雇用",0,"hire",NULL,"hiring",NULL),L("雇用",0,"employ",NULL,"employment","employer"),L("解雇",0,"dismiss",NULL,"dismissal",NULL),L("解雇",0,"fire",NULL,"firing",NULL),L("就任",0,"take office","took office|taken office",NULL,NULL),L("昇進",0,"promote",NULL,"promotion",NULL),
 L("逮捕",0,"arrest",NULL,"arrest",NULL),L("釈放",0,"release",NULL,"release",NULL),L("釈放",0,"free",NULL,NULL,NULL),L("裁判",0,"try","tried|tried","trial",NULL),L("告発",0,"accuse",NULL,"accusation",NULL),L("判決",0,"sentence",NULL,"sentence",NULL),
 L("規制",0,"regulate",NULL,"regulation",NULL),L("禁止",0,"ban",NULL,"ban",NULL),L("禁止",0,"prohibit",NULL,"prohibition",NULL),L("許可",0,"permit",NULL,"permission",NULL),L("許可",0,"allow",NULL,"permission",NULL),L("承認",A,"approve",NULL,"approval",NULL),L("承認",A,"authorize",NULL,"authorization",NULL),
 L("研究",A,"study",NULL,"study","student"),L("研究",A,"research",NULL,"research","researcher"),L("学習",A,"learn",NULL,"learning","learner"),L("教育",S|UE_DATIVE,"teach","taught|taught","teaching","teacher"),L("訓練",0,"train",NULL,"training","trainer"),
 L("観察",A,"observe",NULL,"observation","observer"),L("観察",A,"watch",NULL,"watching",NULL),L("検査",A,"inspect",NULL,"inspection","inspector"),L("検査",A,"examine",NULL,"examination",NULL),L("試験",A,"test",NULL,"test",NULL),
 L("測定",A,"measure",NULL,"measurement",NULL),L("計算",A,"calculate",NULL,"calculation",NULL),L("評価",A,"evaluate",NULL,"evaluation",NULL),L("評価",A,"assess",NULL,"assessment",NULL),L("分析",A,"analyze",NULL,"analysis","analyst"),L("分析",A,"analyse",NULL,NULL,NULL),
 L("比較",A,"compare",NULL,"comparison",NULL),L("推定",A,"estimate",NULL,"estimation",NULL),L("確認",A,"verify",NULL,"verification",NULL),L("確認",A,"confirm",NULL,"confirmation",NULL),L("証明",A,"prove","proved|proven","proof",NULL),
 L("知覚",A,"notice",NULL,NULL,NULL),L("視認",A,"see","saw|seen",NULL,NULL),L("聴取",A,"hear","heard|heard",NULL,NULL),L("記憶",V,"remember",NULL,"memory",NULL),L("忘却",A,"forget","forgot|forgotten",NULL,NULL),L("認識",A,"recognize",NULL,"recognition",NULL),L("認識",A,"recognise",NULL,NULL,NULL),
 L("理解",V,"understand","understood|understood","understanding",NULL),L("信念",V,"believe",NULL,"belief",NULL),L("知識",V,"know","knew|known","knowledge",NULL),L("好み",V,"prefer",NULL,"preference",NULL),L("好意",V,"like",NULL,NULL,NULL),L("嫌悪",V,"dislike",NULL,NULL,NULL),L("憎悪",V,"hate",NULL,"hatred",NULL),L("愛情",V,"love",NULL,"love",NULL),
 L("所有",V,"own",NULL,"ownership","owner"),L("所有",V,"possess",NULL,"possession","possessor"),L("所持",V,"have","had|had",NULL,NULL),L("所属",V,"belong to",NULL,"membership",NULL),
 L("食事",0,"eat","ate|eaten",NULL,NULL),L("飲用",0,"drink","drank|drunk",NULL,NULL),L("調理",C,"cook",NULL,"cooking","cook"),L("焼成",C,"bake",NULL,"baking","baker"),L("切断",0,"cut","cut|cut","cut",NULL),L("切断",0,"slice",NULL,NULL,NULL),
 L("洗浄",0,"wash",NULL,"washing",NULL),L("清掃",0,"clean",NULL,"cleaning","cleaner"),L("植付",0,"plant",NULL,"planting",NULL),L("収穫",0,"harvest",NULL,"harvest",NULL),L("採掘",0,"mine",NULL,"mining","miner"),L("捕獲",0,"catch","caught|caught","capture",NULL),L("捕獲",0,"capture",NULL,"capture",NULL),
 L("睡眠",I,"sleep","slept|slept","sleep",NULL),L("覚醒",I,"wake","woke|woken","waking",NULL),L("休息",I,"rest",NULL,"rest",NULL),L("笑顔",I,"smile",NULL,"smile",NULL),L("笑い",I,"laugh",NULL,"laughter",NULL),L("泣く",I,"cry",NULL,"cry",NULL),L("泣く",I,"weep","wept|wept",NULL,NULL),L("叫び",I,"shout",NULL,"shout",NULL),L("叫び",I,"yell",NULL,NULL,NULL),
 L("演奏",0,"perform",NULL,"performance","performer"),L("遊び",0,"play",NULL,"play","player"),L("歌唱",I,"sing","sang|sung","song","singer"),L("舞踊",I,"dance",NULL,"dance","dancer"),L("読書",0,"read","read|read","reading","reader"),
 L("成長",I,"grow","grew|grown","growth",NULL),L("増加",I,"increase",NULL,"increase",NULL),L("増加",I,"rise","rose|risen","rise",NULL),L("減少",I,"decrease",NULL,"decrease",NULL),L("減少",I,"decline",NULL,"decline",NULL),L("低下",I,"fall","fell|fallen","fall",NULL),L("低下",I,"drop",NULL,"drop",NULL),
 L("溶解",0,"melt",NULL,"melting",NULL),L("凍結",0,"freeze","froze|frozen","freezing",NULL),L("蒸発",I,"evaporate",NULL,"evaporation",NULL),L("崩壊",I,"collapse",NULL,"collapse",NULL),L("爆発",I,"explode",NULL,"explosion",NULL),L("噴火",I,"erupt",NULL,"eruption",NULL),L("燃焼",0,"burn","burned|burnt","combustion",NULL),
 L("改善",0,"improve",NULL,"improvement",NULL),L("悪化",I,"worsen",NULL,"deterioration",NULL),L("治癒",0,"heal",NULL,"healing",NULL),L("回復",I,"recover",NULL,"recovery",NULL),L("変化",0,"change",NULL,"change",NULL),L("変形",0,"transform",NULL,"transformation",NULL),L("変換",0,"convert",NULL,"conversion",NULL),L("生成",C,"generate",NULL,"generation",NULL),
 L("接続",0,"connect",NULL,"connection",NULL),L("分離",0,"separate",NULL,"separation",NULL),L("追加",0,"add",NULL,"addition",NULL),L("代替",0,"replace",NULL,"replacement",NULL),L("共有",T,"share",NULL,"sharing",NULL),L("利用",0,"use",NULL,"usage","user"),L("利用",0,"utilize",NULL,"utilization",NULL),L("利用",0,"utilise",NULL,NULL,NULL),
 L("消費",0,"consume",NULL,"consumption","consumer"),L("要求",A,"require",NULL,"requirement",NULL),L("必要",V,"need",NULL,"need",NULL),L("希望",V,"want",NULL,NULL,NULL),L("希望",V,"wish",NULL,"wish",NULL),L("目的意図",A,"intend",NULL,"intention",NULL),L("決定",A,"decide",NULL,"decision",NULL),L("計画",A,"plan",NULL,"plan",NULL),L("準備",0,"prepare",NULL,"preparation",NULL),L("支援",T,"help",NULL,"help","helper"),L("支援",T,"assist",NULL,"assistance","assistant"),L("支援",T,"support",NULL,"support","supporter"),
 /* Phrasal units with independent literal senses and particle scope. */
 L("探索",A,"search for",NULL,"search","searcher"),L("探索",A,"look for",NULL,NULL,NULL),L("調査",A,"investigate",NULL,"investigation","investigator"),L("調査",A,"look into",NULL,NULL,NULL),
 L("世話",0,"look after",NULL,"care",NULL),L("世話",0,"care for",NULL,NULL,NULL),L("放棄",A,"abandon",NULL,"abandonment",NULL),L("放棄",A,"give up","gave up|given up",NULL,NULL),
 L("延期",A,"put off","put off|put off",NULL,NULL),L("実行",0,"execute",NULL,"execution",NULL),L("実行",0,"carry out",NULL,NULL,NULL),L("実行",0,"conduct",NULL,NULL,NULL),
 L("接収",0,"take over","took over|taken over",NULL,NULL),L("接収",0,"assume control of",NULL,NULL,NULL),L("回収",0,"retrieve",NULL,"retrieval",NULL),L("回収",0,"pick up",NULL,NULL,NULL),
 L("配達",T|M,"drop off",NULL,NULL,NULL),L("拒否",A,"turn down",NULL,NULL,NULL),L("拒絶",A,"rule out",NULL,NULL,NULL),L("提出",0,"submit",NULL,"submission",NULL),L("提出",0,"hand in",NULL,NULL,NULL),
 L("記録",0,"record",NULL,"recording",NULL),L("記録",0,"write down","wrote down|written down",NULL,NULL),L("記録",0,"note down",NULL,NULL,NULL),
 L("起動",0,"switch on",NULL,NULL,NULL),L("起動",0,"turn on",NULL,NULL,NULL),L("停止",0,"switch off",NULL,NULL,NULL),L("停止",0,"turn off",NULL,NULL,NULL),L("停止",0,"shut down","shut down|shut down",NULL,NULL),
 L("組立",C|X,"put together","put together|put together",NULL,NULL),L("分解",0,"take apart","took apart|taken apart",NULL,NULL),L("分解",0,"disassemble",NULL,"disassembly",NULL),
 L("遭遇",0,"come across","came across|come across",NULL,NULL),L("考案",C,"devise",NULL,"devising",NULL),L("考案",C,"come up with","came up with|come up with",NULL,NULL),
 L("検索",0,"look up",NULL,NULL,NULL),L("取消",0,"call off",NULL,NULL,NULL),L("取消",0,"revoke",NULL,"revocation",NULL),L("取消",0,"rescind",NULL,"rescission",NULL),
 L("出発",M|I,"set out","set out|set out",NULL,NULL),L("継続",A,"carry on",NULL,NULL,NULL),L("継続",A,"go on","went on|gone on",NULL,NULL),L("崩壊",I,"fall apart","fell apart|fallen apart",NULL,NULL),
 L("記入",0,"fill in",NULL,NULL,NULL),L("記入",0,"fill out",NULL,NULL,NULL),L("除去",0,"get rid of","got rid of|gotten rid of",NULL,NULL),L("保管",0,"put away","put away|put away",NULL,NULL),L("対処",0,"deal with","dealt with|dealt with",NULL,NULL),
 L("帰還",M|I,"get back","got back|gotten back",NULL,NULL),L("帰還",M|I,"go back","went back|gone back",NULL,NULL),L("確認",A,"make sure","made sure|made sure",NULL,NULL),L("発見",A,"find out","found out|found out",NULL,NULL),
 L("到着",M|I,"get to","got to|gotten to",NULL,NULL),L("運動",I,"work out",NULL,NULL,NULL),L("選抜",A,"pick out",NULL,NULL,NULL),L("提出",0,"turn in",NULL,NULL,NULL),L("交換",0,"swap",NULL,"swap",NULL),L("交換",0,"exchange",NULL,"exchange",NULL),
 L("使い果たす",0,"use up",NULL,NULL,NULL),L("延長",0,"extend",NULL,"extension",NULL),L("切断",0,"cut off","cut off|cut off",NULL,NULL),L("放出",0,"let out","let out|let out",NULL,NULL),L("分配",T,"hand out",NULL,NULL,NULL),L("分配",T,"give out","gave out|given out",NULL,NULL),L("分配",T,"distribute",NULL,"distribution","distributor"),
 L("反対",A,"oppose",NULL,"opposition","opponent"),L("反対",A,"object to",NULL,NULL,NULL),L("同意",A,"agree to",NULL,"agreement",NULL),L("同意",A,"consent to",NULL,"consent",NULL),L("調査",A,"inquire into",NULL,"inquiry",NULL),L("調査",A,"enquire into",NULL,"enquiry",NULL),L("運動",I,"exercise",NULL,NULL,NULL),
 L("目覚め",I,"wake up","woke up|woken up",NULL,NULL),L("立上り",I,"stand up","stood up|stood up",NULL,NULL),L("着座",I,"sit down","sat down|sat down",NULL,NULL),L("横臥",I,"lie down","lay down|lain down",NULL,NULL),
 /* Further surface adapters in languages with a literal SVO action. The
    parser never guesses an unknown inflection or translates source text. */
 L("購入",R,"comprar","compró|comprado",NULL,NULL),L("購入",R,"acheter","acheta|acheté",NULL,NULL),L("購入",R,"kaufen","kaufte|gekauft",NULL,NULL),
 L("販売",T,"vender","vendió|vendido",NULL,NULL),L("販売",T,"vendre","vendit|vendu",NULL,NULL),L("販売",T,"verkaufen","verkaufte|verkauft",NULL,NULL),
 L("発見",A,"descubrir","descubrió|descubierto",NULL,NULL),L("発見",A,"découvrir","découvrit|découvert",NULL,NULL),L("発見",A,"entdecken","entdeckte|entdeckt",NULL,NULL),
 L("発明",C,"inventar","inventó|inventado",NULL,NULL),L("発明",C,"inventer","inventa|inventé",NULL,NULL),L("発明",C,"erfinden","erfand|erfunden",NULL,NULL),
 L("建設",C|X,"construir","construyó|construido",NULL,NULL),L("建設",C|X,"construire","construisit|construit",NULL,NULL),L("建設",C|X,"bauen","baute|gebaut",NULL,NULL),
 L("執筆",C,"escribir","escribió|escrito",NULL,NULL),L("執筆",C,"écrire","écrivit|écrit",NULL,NULL),L("執筆",C,"schreiben","schrieb|geschrieben",NULL,NULL),
 L("訪問",M,"visitar","visitó|visitado",NULL,NULL),L("訪問",M,"visiter","visita|visité",NULL,NULL),L("訪問",M,"besuchen","besuchte|besucht",NULL,NULL),
 L("破壊",0,"destruir","destruyó|destruido",NULL,NULL),L("破壊",0,"détruire","détruisit|détruit",NULL,NULL),L("破壊",0,"zerstören","zerstörte|zerstört",NULL,NULL),
 L("選択",A,"elegir","eligió|elegido",NULL,NULL),L("選択",A,"choisir","choisit|choisi",NULL,NULL),L("選択",A,"wählen","wählte|gewählt",NULL,NULL),
};
const size_t ue_lexicon_count=sizeof ue_lexicon/sizeof *ue_lexicon;
static bool phrase(const UETokens*t,size_t i,const char*s,size_t n,size_t*end){size_t off=0;while(off<n){size_t z=off;while(z<n&&s[z]!=' ')z++;if(i>=t->n||strlen(t->w[i].k)!=z-off||memcmp(t->w[i].k,s+off,z-off))return false;i++;off=z+1;}*end=i;return true;}
static bool inflected(const UETokens*t,size_t at,const char*base,UEVerb*v){const char*tail=strchr(base,' ');size_t n=tail?(size_t)(tail-base):strlen(base);if(n<2||n>=60||at>=t->n)return false;/* Listed non-English irregular forms also use the same coordinate. */
char stem[60];memcpy(stem,base,n);stem[n]=0;char forms[4][80]={{0}};
snprintf(forms[0],sizeof forms[0],"%ss",stem);if(stem[n-1]=='y'&&!strchr("aeiou",stem[n-2])){stem[n-1]=0;snprintf(forms[0],sizeof forms[0],"%sies",stem);snprintf(forms[1],sizeof forms[1],"%sied",stem);stem[n-1]='y';}else{if(ue_one(stem+n-1,"s|x|z|o")||(n>2&&ue_one(stem+n-2,"sh|ch")))snprintf(forms[0],sizeof forms[0],"%ses",stem);snprintf(forms[1],sizeof forms[1],"%s%s",stem,stem[n-1]=='e'?"d":"ed");}
size_t m=n;if(stem[n-1]=='e'&&!(n>2&&stem[n-2]=='e'))stem[--m]=0;snprintf(forms[2],sizeof forms[2],"%sing",stem);stem[m]=base[m];stem[n]=0;
const char*w=t->w[at].k;UEForm f=UE_UNKNOWN;if(!strcmp(w,forms[0]))f=UE_THIRD;else if(!strcmp(w,forms[1]))f=UE_PRETERITE;else if(!strcmp(w,forms[2]))f=UE_PROGRESS;else if(n>=3&&!strchr("aeiouwxy",stem[n-1])&&strchr("aeiou",stem[n-2])&&!strchr("aeiou",stem[n-3])){snprintf(forms[3],sizeof forms[3],"%s%ced",stem,stem[n-1]);if(!strcmp(w,forms[3]))f=UE_PRETERITE;else{snprintf(forms[3],sizeof forms[3],"%s%cing",stem,stem[n-1]);if(!strcmp(w,forms[3]))f=UE_PROGRESS;}}
if(!f)return false;
size_t end=at+1;if(tail&&!phrase(t,at+1,tail+1,strlen(tail+1),&end))return false;v->end=end;v->form=f;return true;}
bool ue_verb(const UETokens*t,size_t at,UEVerb*v){if(at>=t->n)return false;UEVerb best={0};for(size_t i=0;i<ue_lexicon_count;i++){const UELex*l=ue_lexicon+i;UEVerb x={.lex=l};size_t end=0;bool exact=strcmp(l->base,"found")&&phrase(t,at,l->base,strlen(l->base),&end);if(exact){x.form=UE_BASE;x.end=end;}else if(l->forms){const char*z=strchr(l->forms,'|');if(z&&phrase(t,at,l->forms,(size_t)(z-l->forms),&end)){x.form=UE_PRETERITE;x.end=end;}else if(z&&phrase(t,at,z+1,strlen(z+1),&end)){x.form=UE_PARTICIPLE;x.end=end;}}if(!x.form)inflected(t,at,l->base,&x);if(!x.form)continue;/* Longest phrasal unit, explicit base before ambiguous inflection. */if(x.end>best.end||(x.end==best.end&&x.form==UE_BASE&&best.form!=UE_BASE))best=x;}if(!best.lex)return false;*v=best;return true;}
const UELex*ue_nominal(const char*w,bool actor){const UELex*found=NULL;for(size_t i=0;i<ue_lexicon_count;i++){const UELex*l=ue_lexicon+i;const char*n=actor?l->agent:l->nominal;if(n&&!strcmp(w,n)){if(found&&strcmp(found->key,l->key))return NULL;found=l;}}return found;}
bool ue_verb_compatible(const UELex*a,const UELex*b){return a&&b&&!strcmp(a->key,b->key);}
const char*ue_role_key(UERole r){static const char*const keys[]={"主体","対象","場所","時間","到達先","起点","受取人","原因","様態","道具","補語","目的","話題","数量"};return (unsigned)r<UE_ROLES?keys[r]:NULL;}
