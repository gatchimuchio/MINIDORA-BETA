/* C50.r6 の日英共通格枠。項の型は各行に示した語義の適用条件。
   0 は型制限なし。役割が省略できる場合も、明示された項には同じ条件を適用する。
   英語の直接対象・連結句と、日本語の格粒子はこの格枠を別々に実現する。
   英語で前置詞なしの二重目的語を取れる語義を double_object で示す。
   型は語義候補を絞る条件であり、発話の真偽や未知の性質を確定しない。 */
#define FRAME_ANIMATE (MD_SEM_PERSON | MD_SEM_ANIMAL)
#define FRAME_SOCIAL (MD_SEM_PERSON | MD_SEM_ORGANIZATION)
#define FRAME_PHYSICAL (MD_SEM_ARTIFACT | MD_SEM_SUBSTANCE | MD_SEM_BODY | MD_SEM_FOOD | MD_SEM_PLANT)
#define FRAME_ACTIVITY (MD_SEM_ABSTRACT | MD_SEM_EVENT)
#define FRAME_INGESTIBLE (MD_SEM_FOOD | MD_SEM_SUBSTANCE)
#define FRAME_PLACE (MD_SEM_LOCATION | MD_SEM_ARTIFACT)
#define FRAME_ESTABLISHMENT (FRAME_PLACE | MD_SEM_ORGANIZATION)
#define FRAME_MOBILE (FRAME_ANIMATE | MD_SEM_ARTIFACT)
#define FRAME_COMMUNICABLE (MD_SEM_ARTIFACT | MD_SEM_ABSTRACT)
#define FRAME_CONTENT (MD_SEM_ABSTRACT | MD_SEM_EVENT)
#define FRAME_TRANSFERABLE (FRAME_PHYSICAL | MD_SEM_ABSTRACT | MD_SEM_ANIMAL)

static const Verb contextual_verbs[] = {
#include "../../data/language/verbs.inc"
#include "../../data/language/verb-ja-candidates.inc"
#include "../../data/language/verb-en-candidates.inc"
    /* Keep existence on one shared predicate across Japanese and English. */
    {"exist","existed","居る",V_RU,0,NULL,0,0,0,0,NULL,false,0,false},
    /* 物や情報の受渡し */
    {"send","sent","送る",V_RU,ARG_DIRECT|ARG_RECIPIENT,"to",ARG_DIRECT,FRAME_SOCIAL,FRAME_TRANSFERABLE,FRAME_SOCIAL,NULL,true,0,false},
    {"receive","received","受け取る",V_RU,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_SOCIAL,FRAME_TRANSFERABLE,0,NULL,false,0,false},
    {"give","gave","渡す",V_SU,ARG_DIRECT|ARG_RECIPIENT,"to",ARG_DIRECT,FRAME_SOCIAL,FRAME_TRANSFERABLE,FRAME_SOCIAL,NULL,true,0,false},
    {"hand","handed","手渡す",V_SU,ARG_DIRECT|ARG_RECIPIENT,"to",ARG_DIRECT,FRAME_SOCIAL,FRAME_PHYSICAL,FRAME_SOCIAL,NULL,true,0,false},
    {"hand","handed","引き渡す",V_SU,ARG_DIRECT|ARG_RECIPIENT,"to",ARG_DIRECT,FRAME_SOCIAL,FRAME_TRANSFERABLE,FRAME_SOCIAL,NULL,false,VERB_PARTS(PARTS_HAND_OVER),false},
    {"deliver","delivered","届ける",V_ICHIDAN,ARG_DIRECT|ARG_RECIPIENT,"to",ARG_DIRECT,FRAME_SOCIAL,FRAME_TRANSFERABLE,FRAME_SOCIAL,NULL,false,0,false},
    {"lend","lent","貸す",V_SU,ARG_DIRECT|ARG_RECIPIENT,"to",ARG_DIRECT,FRAME_SOCIAL,FRAME_TRANSFERABLE,FRAME_SOCIAL,NULL,true,0,false},
    {"borrow","borrowed","借りる",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_SOCIAL,FRAME_TRANSFERABLE,0,NULL,false,0,false},
    {"buy","bought","買う",V_U,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_SOCIAL,FRAME_TRANSFERABLE,0,NULL,false,0,false},
    {"sell","sold","売る",V_RU,ARG_DIRECT|ARG_RECIPIENT,"to",ARG_DIRECT,FRAME_SOCIAL,FRAME_TRANSFERABLE,FRAME_SOCIAL,NULL,true,0,false},
    {"pay","paid","支払う",V_U,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_SOCIAL,MD_SEM_ABSTRACT|MD_SEM_OTHER,0,NULL,false,0,false},
    {"show","showed","見せる",V_ICHIDAN,ARG_DIRECT|ARG_RECIPIENT,"to",ARG_DIRECT,MD_SEM_PERSON,0,FRAME_ANIMATE,NULL,true,0,false},
    {"teach","taught","教える",V_ICHIDAN,ARG_DIRECT|ARG_RECIPIENT,"to",ARG_DIRECT,MD_SEM_PERSON,MD_SEM_ABSTRACT,FRAME_ANIMATE,NULL,true,0,false},
    {"tell","told","伝える",V_ICHIDAN,ARG_DIRECT|ARG_RECIPIENT,"to",ARG_DIRECT,FRAME_SOCIAL,FRAME_CONTENT,FRAME_SOCIAL,NULL,true,VB_CONTENT_SPEECH,false},
    {"say","said","言う",V_U,ARG_DIRECT|ARG_RECIPIENT,"to",ARG_DIRECT,FRAME_SOCIAL,FRAME_CONTENT,FRAME_SOCIAL,NULL,false,VB_CONTENT_SPEECH,false},
    {"report","reported","報告する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_SOCIAL,FRAME_CONTENT,0,NULL,false,VB_CONTENT_SPEECH,false},
    {"state","stated","述べる",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_SOCIAL,FRAME_CONTENT,0,NULL,false,VB_CONTENT_SPEECH,false},
    {"speak","spoke","発言する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_SOCIAL,FRAME_CONTENT,0,NULL,false,VB_CONTENT_SPEECH,false},
    {"think","thought","考える",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_SOCIAL,FRAME_CONTENT,0,NULL,false,VB_CONTENT_BELIEF,false},
    {"claim","claimed","主張する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_SOCIAL,FRAME_CONTENT,0,NULL,false,VB_CONTENT_SPEECH,false},
    {"believe","believed","信じる",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_SOCIAL,FRAME_CONTENT,0,NULL,false,VB_CONTENT_BELIEF,false},
    {"announce","announced","発表する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_SOCIAL,FRAME_CONTENT,0,NULL,false,VB_CONTENT_SPEECH,false},
    {"argue","argued","論じる",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_SOCIAL,FRAME_CONTENT,0,NULL,false,VB_CONTENT_SPEECH,false},
    {"declare","declared","宣言する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_SOCIAL,FRAME_CONTENT,0,NULL,false,VB_CONTENT_SPEECH,false},
    {"explain","explained","説明する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_SOCIAL,FRAME_CONTENT,0,NULL,false,VB_CONTENT_SPEECH,false},
    {"mention","mentioned","言及する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_SOCIAL,FRAME_CONTENT,0,NULL,false,VB_CONTENT_SPEECH,false},
    {"ask","asked","尋ねる",V_ICHIDAN,ARG_DIRECT|ARG_RECIPIENT,"to",ARG_DIRECT|ARG_RECIPIENT,MD_SEM_PERSON,MD_SEM_ABSTRACT,MD_SEM_PERSON,NULL,true,0,false},
    {"ask","asked","尋ねる",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,MD_SEM_ABSTRACT,0,NULL,false,0,false},
    {"ask","asked","尋ねる",V_ICHIDAN,ARG_RECIPIENT,"",ARG_RECIPIENT,MD_SEM_PERSON,0,MD_SEM_PERSON,NULL,false,0,false},
    {"answer","answered","答える",V_ICHIDAN,ARG_DESTINATION,"",0,FRAME_SOCIAL,0,FRAME_SOCIAL|MD_SEM_ABSTRACT,NULL,false,0,false},
    {"contact","contacted","連絡する",V_SURU,ARG_RECIPIENT,"",ARG_RECIPIENT,FRAME_SOCIAL,0,FRAME_SOCIAL,NULL,false,0,false},
    {"phone","phoned","電話する",V_SURU,ARG_RECIPIENT,"",ARG_RECIPIENT,FRAME_SOCIAL,0,FRAME_SOCIAL,NULL,false,0,false},
    {"greet","greeted","挨拶する",V_SURU,ARG_RECIPIENT,"",ARG_RECIPIENT,MD_SEM_PERSON,0,FRAME_ANIMATE,NULL,false,0,false},
    {"thank","thanked","感謝する",V_SURU,ARG_RECIPIENT|ARG_REASON,"",ARG_RECIPIENT,FRAME_SOCIAL,0,FRAME_SOCIAL,NULL,false,0,false},

    /* 会話の話題・相手も通常の格枠として扱う */
    {"talk","talked","話す",V_SU,ARG_TOPIC|ARG_INTERLOCUTOR,NULL,0,FRAME_SOCIAL,0,0,NULL,false,VB_DIALOGUE_TALK,false},
    {"speak","spoke","話す",V_SU,ARG_TOPIC|ARG_INTERLOCUTOR,NULL,0,FRAME_SOCIAL,0,0,NULL,false,VB_DIALOGUE_TALK|VB_ENGLISH_ONLY,false},
    {"listen","listened","聞く",V_KU,ARG_DIRECT,NULL,0,FRAME_SOCIAL,FRAME_COMMUNICABLE|MD_SEM_EVENT,0,"to",false,VB_DIALOGUE_LISTEN,false},
    {"listen","listened","聞く",V_KU,ARG_SOURCE,NULL,0,FRAME_SOCIAL,0,0,NULL,false,VB_DIALOGUE_LISTEN,false},
    {"listen","listened","聴く",V_KU,ARG_DIRECT,NULL,0,FRAME_SOCIAL,FRAME_COMMUNICABLE|MD_SEM_EVENT,0,"to",false,VB_DIALOGUE_LISTEN|VB_JAPANESE_ONLY,false},
    {"continue","continued","続ける",V_ICHIDAN,ARG_DIRECT,NULL,0,FRAME_SOCIAL,0,0,NULL,false,VB_DIALOGUE_CONTINUE,false},

    /* 移動と人・場所への関係 */
    {"go","went","行く",V_IKU,ARG_DESTINATION,"to",0,FRAME_MOBILE,0,FRAME_ESTABLISHMENT,NULL,false,0,false},
    {"come","came","来る",V_KURU,ARG_DESTINATION,"to",0,FRAME_MOBILE,0,FRAME_ESTABLISHMENT,NULL,false,0,false},
    {"arrive","arrived","到着する",V_SURU,ARG_DESTINATION,"at",0,FRAME_MOBILE,0,FRAME_ESTABLISHMENT,NULL,false,0,false},
    {"arrive","arrived","時間内に到着する",V_SURU,ARG_DESTINATION,"at",0,FRAME_MOBILE,0,FRAME_ESTABLISHMENT,NULL,false,VERB_PARTS(PARTS_ARRIVE_IN_TIME),false},
    {"make","made","間に合う",V_U,ARG_DESTINATION,"for",0,FRAME_ANIMATE,0,MD_SEM_EVENT,NULL,false,VERB_PARTS(PARTS_MAKE_IN_TIME),false},
    {"leave","left","出発する",V_SURU,0,NULL,0,FRAME_MOBILE,0,0,NULL,false,VB_SUBJECT_CONVEYANCE,false},
    {"return","returned","戻る",V_RU,ARG_DESTINATION,"to",0,FRAME_MOBILE,0,FRAME_ESTABLISHMENT,NULL,false,0,false},
    {"return","returned","返す",V_SU,ARG_DIRECT|ARG_RECIPIENT,"to",ARG_DIRECT,FRAME_SOCIAL,FRAME_TRANSFERABLE,FRAME_SOCIAL,NULL,false,0,false},
    {"enter","entered","入る",V_RU,ARG_DESTINATION,"",ARG_DESTINATION,FRAME_MOBILE,0,FRAME_PLACE,NULL,false,0,false},
    {"board","boarded","乗る",V_RU,ARG_DESTINATION,"",ARG_DESTINATION,FRAME_ANIMATE,0,MD_SEM_ARTIFACT,NULL,false,VB_LINK_BOARDABLE,false},
    {"get","got","乗る",V_RU,ARG_DESTINATION,"into",ARG_DESTINATION,FRAME_ANIMATE,0,MD_SEM_ARTIFACT,NULL,false,VB_ENTRY_ENCLOSED,false},
    {"get","got","乗る",V_RU,ARG_DESTINATION,"on",ARG_DESTINATION,FRAME_ANIMATE,0,MD_SEM_ARTIFACT|MD_SEM_ANIMAL,NULL,false,VB_ENTRY_MOUNTED,false},
    {"take","took","連れて行く",V_IKU,ARG_DIRECT|ARG_DESTINATION,"to",ARG_DIRECT|ARG_DESTINATION,MD_SEM_PERSON,FRAME_ANIMATE,FRAME_PLACE,NULL,false,0,false},
    {"take","took","運ぶ",V_BU,ARG_DIRECT|ARG_DESTINATION,"to",ARG_DIRECT|ARG_DESTINATION,MD_SEM_PERSON,FRAME_PHYSICAL,FRAME_PLACE,NULL,false,0,false},
    {"bring","brought","連れて来る",V_KURU,ARG_DIRECT|ARG_DESTINATION,"to",ARG_DIRECT,MD_SEM_PERSON,FRAME_ANIMATE,FRAME_PLACE,NULL,false,0,false},
    {"bring","brought","持って来る",V_KURU,ARG_DIRECT|ARG_DESTINATION,"to",ARG_DIRECT,MD_SEM_PERSON,FRAME_PHYSICAL,FRAME_PLACE,NULL,false,0,false},
    {"transport","transported","輸送する",V_SURU,ARG_DIRECT|ARG_DESTINATION,"to",ARG_DIRECT,FRAME_MOBILE,FRAME_TRANSFERABLE|MD_SEM_PERSON,FRAME_PLACE,NULL,false,0,false},
    {"cross","crossed","渡る",V_RU,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_MOBILE,FRAME_PLACE,0,NULL,false,0,false},
    {"visit","visited","訪ねる",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,FRAME_PLACE|MD_SEM_PERSON,0,NULL,false,0,false},
    {"meet","met","会う",V_U,ARG_RECIPIENT,"",ARG_RECIPIENT,FRAME_ANIMATE,0,FRAME_ANIMATE|MD_SEM_ORGANIZATION,NULL,false,0,false},
    {"join","joined","参加する",V_SURU,ARG_DESTINATION,"",ARG_DESTINATION,MD_SEM_PERSON,0,FRAME_ACTIVITY|MD_SEM_ORGANIZATION,NULL,false,0,false},
    {"attend","attended","出席する",V_SURU,ARG_DESTINATION,"",ARG_DESTINATION,MD_SEM_PERSON,0,FRAME_ACTIVITY,NULL,false,0,false},
    {"wait","waited","待つ",V_TSU,ARG_SITE,"at",0,FRAME_ANIMATE,0,FRAME_PLACE,NULL,false,VB_ACTIVITY,false},
    {"wait","waited","待つ",V_TSU,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_ANIMATE,0,0,"for",false,VB_ACTIVITY,false},
    {"work","worked","働く",V_KU,ARG_SITE,"at",0,MD_SEM_PERSON,0,FRAME_ESTABLISHMENT,NULL,false,VB_ACTIVITY,false},
    {"work","worked","作動する",V_SURU,0,NULL,0,MD_SEM_ARTIFACT,0,0,NULL,false,VB_ACTIVITY,false},
    {"walk","walked","歩く",V_KU,ARG_SITE,"at",0,FRAME_ANIMATE,0,FRAME_PLACE,NULL,false,VB_ACTIVITY,false},
    {"run","ran","走る",V_RU,ARG_SITE,"at",0,FRAME_MOBILE,0,FRAME_PLACE,NULL,false,VB_ACTIVITY,false},
    {"sleep","slept","眠る",V_RU,0,NULL,0,FRAME_ANIMATE,0,0,NULL,false,VB_ACTIVITY,false},
    {"live","lived","住む",V_MU,ARG_DESTINATION,"in",ARG_DESTINATION,FRAME_ANIMATE,0,FRAME_ESTABLISHMENT,NULL,false,VERB_ASPECT(VERBAL_FRAME_RESIDENCE),false},
    {"own","owned","所有する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_SOCIAL,FRAME_PHYSICAL|MD_SEM_ANIMAL,0,NULL,false,VB_VERBAL_NEW|VERB_ASPECT(VERBAL_FRAME_OWNERSHIP),false},
    {"follow","followed","追う",V_U,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_MOBILE,FRAME_MOBILE,0,NULL,false,0,false},

    /* 生物の発声 */
    {"bark","barked","吠える",V_ICHIDAN,0,NULL,0,MD_SEM_ANIMAL,0,0,NULL,false,VB_ACTIVITY,false},
    {"chirp","chirped","さえずる",V_RU,0,NULL,0,MD_SEM_ANIMAL,0,0,NULL,false,VB_ACTIVITY,false},
    {"howl","howled","遠吠えする",V_SURU,0,NULL,0,MD_SEM_ANIMAL,0,0,NULL,false,VB_ACTIVITY,false},
    {"neigh","neighed","いななく",V_KU,0,NULL,0,MD_SEM_ANIMAL,0,0,NULL,false,VB_ACTIVITY,false},

    /* 形状や状態の変化 */
    {"open","opened","開ける",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON|MD_SEM_ARTIFACT,MD_SEM_ARTIFACT,0,NULL,false,0,false},
    {"open","opened","開く",V_KU,0,NULL,0,MD_SEM_ARTIFACT,0,0,NULL,false,VERB_ASPECT(VERBAL_FRAME_OPEN),false},
    {"open","opened","開く",V_KU,0,NULL,0,MD_SEM_LOCATION|MD_SEM_ORGANIZATION,0,0,NULL,false,VERB_ASPECT(VERBAL_FRAME_OPEN),false},
    {"close","closed","閉める",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON|MD_SEM_ARTIFACT,MD_SEM_ARTIFACT,0,NULL,false,0,false},
    {"close","closed","閉まる",V_RU,0,NULL,0,MD_SEM_ARTIFACT,0,0,NULL,false,VERB_ASPECT(VERBAL_FRAME_CLOSED),false},
    {"close","closed","閉まる",V_RU,0,NULL,0,MD_SEM_LOCATION|MD_SEM_ORGANIZATION,0,0,NULL,false,VERB_ASPECT(VERBAL_FRAME_CLOSED),false},
    {"start","started","始める",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,FRAME_ACTIVITY,0,NULL,false,0,false},
    {"start","started","始まる",V_RU,0,NULL,0,FRAME_ACTIVITY,0,0,NULL,false,0,false},
    {"finish","finished","終える",V_ICHIDAN,ARG_DIRECT,NULL,0,MD_SEM_PERSON,FRAME_ACTIVITY,0,NULL,false,0,false},
    {"finish","finished","終わる",V_RU,0,NULL,0,FRAME_ACTIVITY,0,0,NULL,false,VERB_ASPECT(VERBAL_FRAME_OVER),false},
    {"increase","increased","増える",V_ICHIDAN,0,NULL,0,0,0,0,NULL,false,0,false},
    {"decrease","decreased","減る",V_RU,0,NULL,0,0,0,0,NULL,false,0,false},
    {"break","broke","壊す",V_SU,ARG_DIRECT,NULL,ARG_DIRECT,0,MD_SEM_ARTIFACT,0,NULL,false,0,false},
    {"break","broke","壊れる",V_ICHIDAN,0,NULL,0,MD_SEM_ARTIFACT,0,0,NULL,false,VERB_ASPECT(VERBAL_FRAME_BROKEN),false},
    {"stop","stopped","止める",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,FRAME_MOBILE|MD_SEM_ABSTRACT,0,NULL,false,0,false},
    {"stop","stopped","止まる",V_RU,0,NULL,0,FRAME_MOBILE,0,0,NULL,false,VERB_ASPECT(VERBAL_FRAME_STATIONARY),false},
    {"repair","repaired","修理する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_SOCIAL,MD_SEM_ARTIFACT,0,NULL,false,VB_ACTIVITY,false},
    {"replace","replaced","取り替える",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,MD_SEM_ARTIFACT,0,NULL,false,0,false},
    {"install","installed","取り付ける",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,MD_SEM_ARTIFACT,0,NULL,false,0,false},
    {"unlock","unlocked","解錠する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,MD_SEM_ARTIFACT,0,NULL,false,0,false},
    {"move","moved","移動させる",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON|MD_SEM_ARTIFACT,FRAME_PHYSICAL|FRAME_ANIMATE,0,NULL,false,0,false},
    {"move","moved","動く",V_KU,0,NULL,0,FRAME_MOBILE,0,0,NULL,false,0,false},
    {"carry","carried","持ち運ぶ",V_BU,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_ANIMATE|MD_SEM_ARTIFACT,FRAME_PHYSICAL,0,NULL,false,VB_ACTIVITY,false},
    {"place","placed","置く",V_KU,ARG_DIRECT|ARG_DESTINATION,"on",ARG_DIRECT,FRAME_ANIMATE,FRAME_PHYSICAL,FRAME_PLACE,NULL,false,VB_ACTIVITY,false},
    {"pick","picked","拾う",V_U,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_ANIMATE,FRAME_PHYSICAL,0,NULL,false,VB_ACTIVITY|VERB_PARTS(PARTS_PICK_UP),false},
    {"remove","removed","取り除く",V_KU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,FRAME_PHYSICAL,0,NULL,false,0,false},
    {"add","added","加える",V_ICHIDAN,ARG_DIRECT|ARG_DESTINATION,"to",ARG_DIRECT,MD_SEM_PERSON,0,0,NULL,false,0,false},
    {"mix","mixed","混ぜる",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,FRAME_INGESTIBLE,0,NULL,false,0,false},
    {"heat","heated","加熱する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,0,FRAME_PHYSICAL,0,NULL,false,0,false},
    {"cool","cooled","冷やす",V_SU,ARG_DIRECT,NULL,ARG_DIRECT,0,FRAME_PHYSICAL,0,NULL,false,0,false},
    {"wash","washed","洗う",V_U,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,FRAME_PHYSICAL|FRAME_ANIMATE,0,NULL,false,0,false},
    {"clean","cleaned","掃除する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,FRAME_PLACE,0,NULL,false,VB_ACTIVITY,false},
    {"eat","ate","食べる",V_ICHIDAN,ARG_DIRECT,NULL,0,FRAME_ANIMATE,FRAME_INGESTIBLE|MD_SEM_ANIMAL|MD_SEM_PLANT|MD_SEM_EVENT,0,NULL,false,VB_ACTIVITY,false},
    {"drink","drank","飲む",V_MU,ARG_DIRECT,NULL,0,FRAME_ANIMATE,FRAME_INGESTIBLE,0,NULL,false,VB_ACTIVITY,false},
    {"feed","fed","餌をやる",V_RU,ARG_RECIPIENT,"",ARG_RECIPIENT,MD_SEM_PERSON,0,MD_SEM_ANIMAL,NULL,false,0,false},

    /* 観察・判断・記録 */
    {"read","read","読む",V_MU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,FRAME_COMMUNICABLE,0,NULL,false,VB_ACTIVITY,false},
    {"write","wrote","書く",V_KU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,FRAME_COMMUNICABLE,0,NULL,false,VB_ACTIVITY,false},
    {"check","checked","確認する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,0,0,0,NULL,false,0,false},
    {"confirm","confirmed","確かめる",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,FRAME_COMMUNICABLE|MD_SEM_OTHER,0,NULL,false,0,false},
    {"prepare","prepared","準備する",V_SURU,ARG_DIRECT,NULL,0,MD_SEM_PERSON,0,0,NULL,false,VB_ACTIVITY,false},
    {"submit","submitted","提出する",V_SURU,ARG_DIRECT|ARG_RECIPIENT,"to",ARG_DIRECT,FRAME_SOCIAL,FRAME_COMMUNICABLE,FRAME_SOCIAL,NULL,false,0,false},
    {"review","reviewed","見直す",V_SU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,FRAME_COMMUNICABLE,0,NULL,false,VB_ACTIVITY,false},
    {"use","used","使う",V_U,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_ANIMATE,FRAME_PHYSICAL|MD_SEM_ABSTRACT,0,NULL,false,0,false},
    {"make","made","作る",V_RU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,FRAME_PHYSICAL|MD_SEM_ABSTRACT,0,NULL,false,0,false},
    {"test","tested","試す",V_SU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,FRAME_PHYSICAL|MD_SEM_ABSTRACT,0,NULL,false,VB_ACTIVITY,false},
    {"measure","measured","測る",V_RU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON|MD_SEM_ARTIFACT,FRAME_PHYSICAL|MD_SEM_LOCATION|MD_SEM_ABSTRACT|MD_SEM_OTHER,0,NULL,false,VB_ACTIVITY,false},
    {"study","studied","勉強する",V_SURU,ARG_DIRECT,NULL,0,MD_SEM_PERSON,FRAME_COMMUNICABLE,0,NULL,false,VB_ACTIVITY,false},
    {"learn","learned","学ぶ",V_BU,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_ANIMATE,FRAME_ACTIVITY,0,NULL,false,0,false},
    {"see","saw","見る",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_ANIMATE,0,0,NULL,false,0,false},
    {"find","found","見つける",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_ANIMATE,0,0,NULL,false,0,false},
    {"search","searched","探す",V_SU,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_ANIMATE,0,0,"for",false,VB_ACTIVITY,false},
    {"search","searched","捜索する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,FRAME_PLACE,0,NULL,false,VB_ACTIVITY,false},
    {"understand","understood","理解する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,MD_SEM_ABSTRACT,0,NULL,false,0,false},
    {"remember","remembered","思い出す",V_SU,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_ANIMATE,0,0,NULL,false,0,false},
    {"forget","forgot","忘れる",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_ANIMATE,0,0,NULL,false,0,false},
    {"consider","considered","検討する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,MD_SEM_ABSTRACT,0,NULL,false,0,false},
    {"examine","examined","調べる",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,0,0,NULL,false,VB_ACTIVITY,false},
    {"investigate","investigated","調査する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,MD_SEM_ABSTRACT|MD_SEM_LOCATION,0,NULL,false,VB_ACTIVITY,false},
    {"compare","compared","比較する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,0,0,NULL,false,VB_ACTIVITY,false},
    {"notice","noticed","気づく",V_KU,ARG_DESTINATION,"",ARG_DESTINATION,FRAME_ANIMATE,0,0,NULL,false,0,false},
    {"detect","detected","検出する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON|MD_SEM_ARTIFACT,0,0,NULL,false,0,false},
    {"inspect","inspected","点検する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,FRAME_PLACE,0,NULL,false,VB_ACTIVITY,false},
    {"record","recorded","記録する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON|MD_SEM_ARTIFACT,FRAME_COMMUNICABLE|MD_SEM_OTHER,0,NULL,false,VB_ACTIVITY,false},
    {"count","counted","数える",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,0,0,NULL,false,VB_ACTIVITY,false},
    {"calculate","calculated","計算する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON|MD_SEM_ARTIFACT,MD_SEM_ABSTRACT|MD_SEM_OTHER,0,NULL,false,VB_ACTIVITY,false},
    {"determine","determined","求める",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON|MD_SEM_ARTIFACT,MD_SEM_ABSTRACT|MD_SEM_OTHER,0,NULL,false,VB_ACTIVITY,false},
    {"estimate","estimated","見積もる",V_RU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,MD_SEM_ABSTRACT|MD_SEM_OTHER,0,NULL,false,0,false},
    {"translate","translated","翻訳する",V_SURU,ARG_DIRECT|ARG_DESTINATION,"into",ARG_DIRECT,MD_SEM_PERSON,FRAME_COMMUNICABLE,MD_SEM_ABSTRACT,NULL,false,VB_ACTIVITY,false},
    {"quote","quoted","引用する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,FRAME_COMMUNICABLE,0,NULL,false,0,false},
    {"sign","signed","署名する",V_SURU,ARG_DESTINATION,"",ARG_DESTINATION,MD_SEM_PERSON,0,FRAME_COMMUNICABLE,NULL,false,0,false},
    {"publish","published","公表する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,FRAME_SOCIAL,FRAME_COMMUNICABLE,0,NULL,false,0,false},
    {"print","printed","印刷する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON|MD_SEM_ARTIFACT,FRAME_COMMUNICABLE,0,NULL,false,0,false},
    {"copy","copied","複写する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON|MD_SEM_ARTIFACT,FRAME_COMMUNICABLE,0,NULL,false,VB_ACTIVITY,false},
    {"save","saved","保存する",V_SURU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON|MD_SEM_ARTIFACT,FRAME_COMMUNICABLE,0,NULL,false,0,false},
    {"collect","collected","集める",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,0,0,NULL,false,0,false},
    {"choose","chose","選ぶ",V_BU,ARG_DIRECT,NULL,ARG_DIRECT,MD_SEM_PERSON,0,0,NULL,false,0,false},

    /* 無人称の気象事象と継続する活動 */
    {"rain","rained","雨が降る",V_RU,0,NULL,0,0,0,0,NULL,false,VB_NEW|VB_ACTIVITY|VB_AMBIENT,false},
    {"snow","snowed","雪が降る",V_RU,0,NULL,0,0,0,0,NULL,false,VB_NEW|VB_ACTIVITY|VB_AMBIENT,false},
    {"drizzle","drizzled","小雨が降る",V_RU,0,NULL,0,0,0,0,NULL,false,VB_NEW|VB_ACTIVITY|VB_AMBIENT,false},
    {"thunder","thundered","雷が鳴る",V_RU,0,NULL,0,0,0,0,NULL,false,VB_NEW|VB_ACTIVITY|VB_AMBIENT,false},
    {"swim","swam","泳ぐ",V_GU,ARG_SITE,"at",0,FRAME_ANIMATE,0,FRAME_PLACE,NULL,false,VB_NEW|VB_ACTIVITY,false},
    {"laugh","laughed","笑う",V_U,0,NULL,0,MD_SEM_PERSON,0,0,NULL,false,VB_NEW|VB_ACTIVITY,false},
    {"practice","practiced","練習する",V_SURU,ARG_DIRECT,NULL,0,MD_SEM_PERSON,FRAME_ACTIVITY,0,NULL,false,VB_NEW|VB_ACTIVITY,false},

    /* A predicate may describe an uncaused state transition or an applied
       transition. Keep both valencies in the shared frame inventory. */
    {"change","changed","改まる",V_RU,0,NULL,0,0,0,0,NULL,false,0,false},
    {"change","changed","変わる",V_RU,0,NULL,0,0,0,0,NULL,false,0,false},
    {"change","changed","変える",V_ICHIDAN,ARG_DIRECT,NULL,ARG_DIRECT,0,0,0,NULL,false,0,false}
};

#undef FRAME_ANIMATE
#undef FRAME_SOCIAL
#undef FRAME_PHYSICAL
#undef FRAME_ACTIVITY
#undef FRAME_INGESTIBLE
#undef FRAME_PLACE
#undef FRAME_ESTABLISHMENT
#undef FRAME_MOBILE
#undef FRAME_COMMUNICABLE
#undef FRAME_CONTENT
#undef FRAME_TRANSFERABLE
