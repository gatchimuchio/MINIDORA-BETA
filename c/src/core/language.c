#include "language.h"
#include "lexicon.h"
#include "notice_time.h"
#include "senses.h"
#include "../internal.h"
#include "../../data/language/language-data-version.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool blank(unsigned char ch);

const char *md_language_data_version(void) {
    return MD_LANGUAGE_DATA_VERSION;
}

/* Lexical entries denote roles shared by the two grammars. Inflection,
   argument placement, polarity and temporal qualification are compositional. */
typedef struct {
    const char *en, *plural, *ja;
    bool participant, person;
    unsigned types;
    uint32_t synset;
} Noun;
static const Noun nouns[] = {
    {"book","books","本",false,false,MD_SEM_ARTIFACT,2870092},{"letter","letters","手紙",false,false,MD_SEM_ARTIFACT,6624161},{"report","reports","報告書",false,false,MD_SEM_ARTIFACT,7218470},
    {"file","files","ファイル",false,false,MD_SEM_ARTIFACT,6508816},{"document","documents","資料",false,false,MD_SEM_ARTIFACT,6470073},{"message","messages","メッセージ",false,false,MD_SEM_ABSTRACT,0},
    {"gratitude",NULL,"感謝",false,false,MD_SEM_ABSTRACT,0},{"thanks",NULL,"お礼",false,false,MD_SEM_ABSTRACT,0},
    {"door","doors","ドア",false,false,MD_SEM_ARTIFACT,3221720},{"window","windows","窓",false,false,MD_SEM_ARTIFACT,4587648},{"room","rooms","部屋",false,false,MD_SEM_LOCATION,0},
    {"school","schools","学校",true,false,MD_SEM_LOCATION|MD_SEM_ORGANIZATION,0},{"office","offices","事務所",true,false,MD_SEM_LOCATION|MD_SEM_ORGANIZATION,0},{"project","projects","計画",false,false,MD_SEM_ABSTRACT,0},
    {"meeting","meetings","会議",false,false,MD_SEM_EVENT,0},{"work",NULL,"仕事",false,false,MD_SEM_ABSTRACT,0},{"task","tasks","作業",false,false,MD_SEM_ABSTRACT,0},
    {"schedule","schedules","予定表",false,false,MD_SEM_ARTIFACT,6495328},{"plan","plans","計画案",false,false,MD_SEM_ABSTRACT,0},{"result","results","結果",false,false,MD_SEM_ABSTRACT,0},
    {"contract","contracts","契約書",false,false,MD_SEM_ARTIFACT,6520944},{"ticket","tickets","切符",false,false,MD_SEM_ARTIFACT,6518719},{"information",NULL,"情報",false,false,MD_SEM_ABSTRACT,0},
    {"problem","problems","問題",false,false,MD_SEM_ABSTRACT,0},{"question","questions","質問",false,false,MD_SEM_ABSTRACT,0},{"answer","answers","答え",false,false,MD_SEM_ABSTRACT,0},
    {"device","devices","装置",true,false,MD_SEM_ARTIFACT,0},{"data",NULL,"データ",false,false,MD_SEM_ABSTRACT,0},{"station","stations","駅",false,false,MD_SEM_LOCATION,0},
    {"library","libraries","図書館",true,false,MD_SEM_LOCATION|MD_SEM_ORGANIZATION,0},
    {"team","teams","チーム",true,false,MD_SEM_ORGANIZATION,0},{"person","people","人",true,true,MD_SEM_PERSON,0},{"friend","friends","友人",true,true,MD_SEM_PERSON,0},
    {"colleague","colleagues","同僚",true,true,MD_SEM_PERSON,0},
    {"teacher","teachers","先生",true,true,MD_SEM_PERSON,0},{"student","students","学生",true,true,MD_SEM_PERSON,0},{"doctor","doctors","医師",true,true,MD_SEM_PERSON,0},
    {"child","children","子ども",true,true,MD_SEM_PERSON,0},{"employee","employees","社員",true,true,MD_SEM_PERSON,0},{"patient","patients","患者",true,true,MD_SEM_PERSON,0},
    {"dog","dogs","犬",true,false,MD_SEM_ANIMAL,0},{"cat","cats","猫",true,false,MD_SEM_ANIMAL,0},{"water",NULL,"水",false,false,MD_SEM_SUBSTANCE,0},{"coffee",NULL,"コーヒー",false,false,MD_SEM_SUBSTANCE,0},
    {"tea",NULL,"お茶",false,false,MD_SEM_SUBSTANCE,0},{"food",NULL,"食べ物",false,false,MD_SEM_FOOD,0},{"breakfast",NULL,"朝食",false,false,MD_SEM_EVENT,0},
    {"lunch",NULL,"昼食",false,false,MD_SEM_EVENT,0},{"dinner",NULL,"夕食",false,false,MD_SEM_EVENT,0},{"road","roads","道路",false,false,MD_SEM_ARTIFACT,4096066},
    {"package","packages","荷物",false,false,MD_SEM_ARTIFACT,3871083},{"bus","buses","バス",true,false,MD_SEM_ARTIFACT,2924116},{"train","trains","電車",true,false,MD_SEM_ARTIFACT,4468005},
    {"language","languages","言語",false,false,MD_SEM_ABSTRACT,0},{"English",NULL,"英語",false,false,MD_SEM_ABSTRACT,0},{"Japanese",NULL,"日本語",false,false,MD_SEM_ABSTRACT,0}
};

typedef struct { const char *en, *object, *possessive, *ja; bool plural; } Pronoun;
enum { P_I, P_YOU, P_HE, P_SHE, P_IT, P_WE, P_THEY };
static const Pronoun pronouns[] = {
    {"I","me","my","私",false},{"you","you","your","あなた",true},{"he","him","his","彼",false},
    {"she","her","her","彼女",false},{"it","it","its","それ",false},{"we","us","our","私たち",true},
    {"they","them","their","彼ら",true}
};

typedef MdJapaneseVerbClass Conjugation;
#define V_U MD_JAPANESE_VERB_U
#define V_KU MD_JAPANESE_VERB_KU
#define V_GU MD_JAPANESE_VERB_GU
#define V_SU MD_JAPANESE_VERB_SU
#define V_TSU MD_JAPANESE_VERB_TSU
#define V_NU MD_JAPANESE_VERB_NU
#define V_BU MD_JAPANESE_VERB_BU
#define V_MU MD_JAPANESE_VERB_MU
#define V_RU MD_JAPANESE_VERB_RU
#define V_ICHIDAN MD_JAPANESE_VERB_ICHIDAN
#define V_SURU MD_JAPANESE_VERB_SURU
#define V_KURU MD_JAPANESE_VERB_KURU
#define V_IKU MD_JAPANESE_VERB_IKU
enum { ARG_DIRECT = 1, ARG_DESTINATION = 2, ARG_RECIPIENT = 4, ARG_SITE = 8, ARG_SUBJECT = 16,
       ARG_REASON = 32, ARG_TOPIC = 64, ARG_INTERLOCUTOR = 128, ARG_SOURCE = 256,
       ARG_UNRESOLVED = 512 };
enum { PLACE_TYPES = MD_SEM_LOCATION | MD_SEM_ORGANIZATION };
enum { VB_ACTIVITY = 1, VB_AMBIENT = 2, VB_NEW = 4,
       VB_SUBJECT_CONVEYANCE = 8, VB_LINK_BOARDABLE = 16,
       VB_ENTRY_ENCLOSED = 32, VB_ENTRY_MOUNTED = 64,
       VB_ENGLISH_ONLY = 1u << 14, VB_JAPANESE_ONLY = 1u << 15,
       VB_DIALOGUE_TALK = 1u << 16, VB_DIALOGUE_LISTEN = 1u << 17,
       VB_DIALOGUE_CONTINUE = 1u << 18, VB_CONTENT_SPEECH = 1u << 19,
       VB_CONTENT_BELIEF = 1u << 20 };
enum { VB_PARTS_SHIFT = 7, VB_ASPECT_SHIFT = 10, VB_VERBAL_NEW = 1u << 13,
       VB_PARTS_MASK = (1u << (VB_ASPECT_SHIFT - VB_PARTS_SHIFT)) - 1u,
       VB_ASPECT_MASK = (VB_VERBAL_NEW - 1u) >> VB_ASPECT_SHIFT };
typedef enum { PARTS_NONE, PARTS_MAKE_IN_TIME, PARTS_ARRIVE_IN_TIME, PARTS_HAND_OVER, PARTS_PICK_UP } PredicatePartsId;
typedef struct {
    const char *before[4], *after[4];
    bool separable;
} PredicateParts;
static const PredicateParts predicate_parts[] = {
    [PARTS_NONE] = {{NULL},{NULL},false},
    [PARTS_MAKE_IN_TIME] = {{"it","in","time"},{NULL},false},
    [PARTS_ARRIVE_IN_TIME] = {{NULL},{"in","time"},false},
    [PARTS_HAND_OVER] = {{"over"},{NULL},true},
    [PARTS_PICK_UP] = {{"up"},{NULL},true}
};
typedef enum { VERBAL_SIMPLE, VERBAL_ACTIVITY, VERBAL_RESULT_STATE, VERBAL_DURATIVE_STATE } VerbalAspect;
typedef enum {
    VERBAL_FRAME_NONE, VERBAL_FRAME_RESIDENCE, VERBAL_FRAME_OPEN, VERBAL_FRAME_CLOSED,
    VERBAL_FRAME_OVER, VERBAL_FRAME_BROKEN, VERBAL_FRAME_STATIONARY, VERBAL_FRAME_OWNERSHIP
} VerbAspectId;
typedef struct {
    VerbalAspect aspect;
    const char *english_state;
    bool english_copular_input;
} VerbAspect;
static const VerbAspect verb_aspects[] = {
    [VERBAL_FRAME_NONE] = {VERBAL_SIMPLE,NULL,false},
    [VERBAL_FRAME_RESIDENCE] = {VERBAL_DURATIVE_STATE,NULL,false},
    [VERBAL_FRAME_OPEN] = {VERBAL_RESULT_STATE,"open",true},
    [VERBAL_FRAME_CLOSED] = {VERBAL_RESULT_STATE,"closed",false},
    [VERBAL_FRAME_OVER] = {VERBAL_RESULT_STATE,"over",true},
    [VERBAL_FRAME_BROKEN] = {VERBAL_RESULT_STATE,"broken",false},
    [VERBAL_FRAME_STATIONARY] = {VERBAL_RESULT_STATE,"stationary",false},
    [VERBAL_FRAME_OWNERSHIP] = {VERBAL_DURATIVE_STATE,NULL,false}
};
#define VERB_PARTS(id) ((unsigned)(id) << VB_PARTS_SHIFT)
#define VERB_ASPECT(id) ((unsigned)(id) << VB_ASPECT_SHIFT)
typedef struct {
    const char *en, *past, *ja;
    Conjugation conjugation;
    unsigned roles;
    const char *link;
    unsigned required, subject_types, object_types, link_types;
    const char *object_link;
    bool double_object;
    unsigned flags;
    bool generated_argument_profile;
} Verb;
enum { ENGLISH_VERB_FORM_CAPACITY = 128 };
typedef struct {
    const char *en, *link;
    unsigned roles, subject_types, object_types, link_types;
    bool double_object;
} VerbRoleProfile;
typedef struct {
    const char *en, *ja;
    Conjugation conjugation;
    const char *link;
    unsigned roles, subject_types, object_types, link_types;
    bool double_object;
} ContextualVerbRoleProfile;
typedef struct {
    const char *base, *past, *third_person, *past_simple, *progressive, *participle;
} VerbInflection;
static const VerbInflection verb_inflections[] = {
#include "../../data/language/verb-inflections.inc"
};
static const VerbRoleProfile curated_verb_role_profiles[] = {
#include "../../data/language/verb-role-profiles.inc"
};
static const ContextualVerbRoleProfile contextual_verb_role_profiles[] = {
#include "../../data/language/verb-contextual-role-profiles.inc"
};
#define LEGACY_VERB(en, past, ja, conjugation, roles, link) \
    {en,past,ja,conjugation,roles,link,0,0,0,0,NULL,false,0,false}

static const Verb verbs[] = {
    LEGACY_VERB("read","read","読む",V_MU,ARG_DIRECT,NULL),LEGACY_VERB("write","wrote","書く",V_KU,ARG_DIRECT,NULL),
    LEGACY_VERB("send","sent","送る",V_RU,ARG_DIRECT|ARG_RECIPIENT,"to"),LEGACY_VERB("receive","received","受け取る",V_RU,ARG_DIRECT,NULL),
    LEGACY_VERB("open","opened","開ける",V_ICHIDAN,ARG_DIRECT,NULL),LEGACY_VERB("close","closed","閉める",V_ICHIDAN,ARG_DIRECT,NULL),
    LEGACY_VERB("start","started","始める",V_ICHIDAN,ARG_DIRECT,NULL),LEGACY_VERB("finish","finished","終える",V_ICHIDAN,ARG_DIRECT,NULL),
    LEGACY_VERB("check","checked","確認する",V_SURU,ARG_DIRECT,NULL),LEGACY_VERB("prepare","prepared","準備する",V_SURU,ARG_DIRECT,NULL),
    LEGACY_VERB("submit","submitted","提出する",V_SURU,ARG_DIRECT,NULL),LEGACY_VERB("review","reviewed","見直す",V_SU,ARG_DIRECT,NULL),
    LEGACY_VERB("answer","answered","答える",V_ICHIDAN,ARG_DIRECT,NULL),LEGACY_VERB("ask","asked","尋ねる",V_ICHIDAN,ARG_DIRECT,NULL),
    LEGACY_VERB("join","joined","参加する",V_SURU,ARG_DESTINATION,""),LEGACY_VERB("attend","attended","出席する",V_SURU,ARG_DESTINATION,""),
    LEGACY_VERB("buy","bought","買う",V_U,ARG_DIRECT,NULL),LEGACY_VERB("sell","sold","売る",V_RU,ARG_DIRECT,NULL),
    LEGACY_VERB("use","used","使う",V_U,ARG_DIRECT,NULL),LEGACY_VERB("make","made","作る",V_RU,ARG_DIRECT,NULL),
    LEGACY_VERB("test","tested","試す",V_SU,ARG_DIRECT,NULL),LEGACY_VERB("measure","measured","測る",V_RU,ARG_DIRECT,NULL),
    LEGACY_VERB("study","studied","勉強する",V_SURU,ARG_DIRECT,NULL),LEGACY_VERB("learn","learned","学ぶ",V_BU,ARG_DIRECT,NULL),
    LEGACY_VERB("eat","ate","食べる",V_ICHIDAN,ARG_DIRECT,NULL),LEGACY_VERB("drink","drank","飲む",V_MU,ARG_DIRECT,NULL),
    LEGACY_VERB("see","saw","見る",V_ICHIDAN,ARG_DIRECT,NULL),LEGACY_VERB("meet","met","会う",V_U,ARG_RECIPIENT,""),
    LEGACY_VERB("go","went","行く",V_IKU,ARG_DESTINATION,"to"),LEGACY_VERB("come","came","来る",V_KURU,ARG_DESTINATION,"to"),
    LEGACY_VERB("arrive","arrived","到着する",V_SURU,ARG_DESTINATION,"at"),LEGACY_VERB("leave","left","出発する",V_SURU,0,NULL),
    LEGACY_VERB("wait","waited","待つ",V_TSU,ARG_SITE,"at"),LEGACY_VERB("work","worked","働く",V_KU,ARG_SITE,"at"),
    LEGACY_VERB("walk","walked","歩く",V_KU,ARG_SITE,"at"),LEGACY_VERB("run","ran","走る",V_RU,ARG_SITE,"at"),
    LEGACY_VERB("sleep","slept","眠る",V_RU,0,NULL),LEGACY_VERB("live","lived","住む",V_MU,ARG_DESTINATION,"in"),
    LEGACY_VERB("increase","increased","増える",V_ICHIDAN,0,NULL),LEGACY_VERB("decrease","decreased","減る",V_RU,0,NULL)
};

#undef LEGACY_VERB
#include "verb_frames.inc"
#undef VERB_ASPECT
#undef VERB_PARTS

static unsigned verb_parts_id(const Verb *verb) {
    return (verb->flags >> VB_PARTS_SHIFT) & VB_PARTS_MASK;
}

static const PredicateParts *verb_parts(const Verb *verb) {
    return &predicate_parts[verb_parts_id(verb)];
}

static const VerbAspect *verb_aspect(const Verb *verb) {
    return &verb_aspects[(verb->flags >> VB_ASPECT_SHIFT) & VB_ASPECT_MASK];
}

static const VerbRoleProfile *verb_role_profile(const char *english) {
    size_t first=0u, last=sizeof(curated_verb_role_profiles)/sizeof(*curated_verb_role_profiles);
    while (first<last) {
        size_t middle=first+(last-first)/2u;
        int order=strcmp(english,curated_verb_role_profiles[middle].en);
        if (!order) return &curated_verb_role_profiles[middle];
        if (order<0) last=middle;
        else first=middle+1u;
    }
    return NULL;
}

static const ContextualVerbRoleProfile *contextual_verb_role_profile(const Verb *verb) {
    size_t count=sizeof(contextual_verb_role_profiles)/sizeof(*contextual_verb_role_profiles);
    size_t first=0u, last=count;
    while (first<last) {
        size_t middle=first+(last-first)/2u;
        int order=strcmp(verb->en,contextual_verb_role_profiles[middle].en);
        if (!order) { last=middle; continue; }
        if (order<0) last=middle;
        else first=middle+1u;
    }
    const ContextualVerbRoleProfile *fallback=NULL;
    for (size_t i=first;i<count && !strcmp(verb->en,contextual_verb_role_profiles[i].en);++i) {
        const ContextualVerbRoleProfile *profile=&contextual_verb_role_profiles[i];
        if (!profile->ja) { fallback=profile; continue; }
        if (verb->ja && profile->conjugation==verb->conjugation &&
            !strcmp(profile->ja,verb->ja)) return profile;
    }
    return fallback;
}

typedef struct {
    const char *en, *ja, *past, *negative, *past_negative, *polite, *polite_past;
} Predicate;
static const Predicate predicates[] = {
    {"ready","準備ができている","準備ができていた","準備ができていない","準備ができていなかった","準備ができています","準備ができていました"},
    {"important","重要だ","重要だった","重要ではない","重要ではなかった","重要です","重要でした"},
    {"safe","安全だ","安全だった","安全ではない","安全ではなかった","安全です","安全でした"},
    {"dangerous","危険だ","危険だった","危険ではない","危険ではなかった","危険です","危険でした"},
    {"busy","忙しい","忙しかった","忙しくない","忙しくなかった","忙しいです","忙しかったです"},
    {"easy","簡単だ","簡単だった","簡単ではない","簡単ではなかった","簡単です","簡単でした"},
    {"difficult","難しい","難しかった","難しくない","難しくなかった","難しいです","難しかったです"},
    {"new","新しい","新しかった","新しくない","新しくなかった","新しいです","新しかったです"},
    {"cold","冷たい","冷たかった","冷たくない","冷たくなかった","冷たいです","冷たかったです"}
};

typedef enum { TIME_NONE, TIME_NOW, TIME_TODAY, TIME_YESTERDAY, TIME_TOMORROW,
               TIME_PREVIOUS_DAY, TIME_FOLLOWING_DAY, TIME_EVERY_DAY,
               TIME_LAST_WEEK, TIME_THIS_WEEK, TIME_NEXT_WEEK,
               TIME_LAST_MONTH, TIME_THIS_MONTH, TIME_NEXT_MONTH,
               TIME_LAST_YEAR, TIME_THIS_YEAR, TIME_NEXT_YEAR, TIME_YET,
               TIME_RECENTLY, TIME_LATELY } Time;
typedef enum { TIME_UNBOUNDED, TIME_DAY, TIME_WEEK, TIME_MONTH, TIME_YEAR } TimeUnit;
typedef struct { const char *en, *ja; TimeUnit unit; int displacement; } TimeWord;
static const TimeWord times[] = {
    {NULL,NULL,TIME_UNBOUNDED,0},
    {"now","今",TIME_DAY,0},{"today","今日",TIME_DAY,0},
    {"yesterday","昨日",TIME_DAY,-1},{"tomorrow","明日",TIME_DAY,1},
    {"the previous day","前日",TIME_DAY,-1},{"the following day","翌日",TIME_DAY,1},
    {"every day","毎日",TIME_UNBOUNDED,0},
    {"last week","先週",TIME_WEEK,-1},{"this week","今週",TIME_WEEK,0},
    {"next week","来週",TIME_WEEK,1},
    {"last month","先月",TIME_MONTH,-1},{"this month","今月",TIME_MONTH,0},
    {"next month","来月",TIME_MONTH,1},
    {"last year","昨年",TIME_YEAR,-1},{"this year","今年",TIME_YEAR,0},
    {"next year","来年",TIME_YEAR,1},{"yet","まだ",TIME_UNBOUNDED,0},
    {"recently","最近",TIME_UNBOUNDED,0},{"lately","最近",TIME_UNBOUNDED,0}
};
static const char *const question_time_connectors[]={"during","in","on","at","from","between","calendar-range"};

typedef struct { const char *en, *ja; } Modifier;
typedef struct {
    Modifier adjective;
    const Verb *japanese_verb;
    MdLanguageObservationKind kind;
    const char *state;
    const Verb *japanese_alternate;
} StateWord;

static const Verb fatigue_state = {.ja="疲れる",.conjugation=V_ICHIDAN,.flags=VB_ACTIVITY};
static const Verb relief_state = {.ja="ほっとする",.conjugation=V_SURU,.flags=VB_ACTIVITY};
static const Verb reassurance_state = {.ja="安心する",.conjugation=V_SURU,.flags=VB_ACTIVITY};
static const Verb irritation_state = {.ja="いらいらする",.conjugation=V_SURU,.flags=VB_ACTIVITY};

static const StateWord state_words[] = {
    {{"tired",NULL},&fatigue_state,MD_LANGUAGE_STATE_WELLBEING,"疲労",NULL},
    {{"exhausted",NULL},NULL,MD_LANGUAGE_STATE_WELLBEING,"疲労",NULL},
    {{"well","元気な"},NULL,MD_LANGUAGE_STATE_WELLBEING,"元気",NULL},
    {{"fine",NULL},NULL,MD_LANGUAGE_STATE_WELLBEING,"元気",NULL},
    {{"okay",NULL},NULL,MD_LANGUAGE_STATE_WELLBEING,"元気",NULL},
    {{"sleepy","眠い"},NULL,MD_LANGUAGE_STATE_WELLBEING,"眠気",NULL},
    {{"unwell","具合が悪い"},NULL,MD_LANGUAGE_STATE_WELLBEING,"体調不良",NULL},
    {{"sick","体調が悪い"},NULL,MD_LANGUAGE_STATE_WELLBEING,"体調不良",NULL},
    {{"worried","心配な"},NULL,MD_LANGUAGE_STATE_MOOD,"不安",NULL},
    {{"anxious","不安な"},NULL,MD_LANGUAGE_STATE_MOOD,"不安",NULL},
    {{"sad","悲しい"},NULL,MD_LANGUAGE_STATE_MOOD,"悲しみ",NULL},
    {{"happy","うれしい"},NULL,MD_LANGUAGE_STATE_MOOD,"喜び",NULL},
    {{"glad","嬉しい"},NULL,MD_LANGUAGE_STATE_MOOD,"喜び",NULL},
    {{"relieved",NULL},&relief_state,MD_LANGUAGE_STATE_MOOD,"安心",&reassurance_state},
    {{"lonely","寂しい"},NULL,MD_LANGUAGE_STATE_MOOD,"孤独",NULL},
    {{"irritated",NULL},&irritation_state,MD_LANGUAGE_STATE_MOOD,"いらだち",NULL},
    {{"busy",NULL},NULL,MD_LANGUAGE_STATE_WORKLOAD,"忙しさ",NULL},
    {{"ready",NULL},NULL,MD_LANGUAGE_STATE_READINESS,"準備",NULL}
};

static const Modifier adjectives[] = {
    {"new","新しい"},{"old","古い"},{"important","重要な"},{"safe","安全な"},
    {"dangerous","危険な"},{"simple","簡単な"},{"difficult","難しい"},
    {"large","大きい"},{"small","小さい"},{"long","長い"},{"short","短い"},
    {"red","赤い"},{"blue","青い"},{"cold","冷たい"},{"warm","温かい"}
};
enum { POSITION_ANIMATE = MD_SEM_PERSON | MD_SEM_ANIMAL,
       SURFACE_PHYSICAL = MD_SEM_ARTIFACT | MD_SEM_SUBSTANCE | MD_SEM_BODY | MD_SEM_FOOD | MD_SEM_PLANT,
       POSITION_PHYSICAL = SURFACE_PHYSICAL | (unsigned)MD_SEM_LOCATION,
       TEMPERATURE_AMBIENT = MD_SEM_LOCATION,
       DIMENSIONAL = MD_SEM_ARTIFACT | MD_SEM_BODY | MD_SEM_LOCATION | MD_SEM_ABSTRACT | MD_SEM_EVENT,
       NONLIVING_DURATION = MD_SEM_ARTIFACT | MD_SEM_LOCATION | MD_SEM_ORGANIZATION | MD_SEM_ABSTRACT | MD_SEM_EVENT };

typedef struct {
    Modifier surface;
    unsigned english_subjects, japanese_subjects;
} PredicativeSense;

static const PredicativeSense predicative_senses[] = {
    {{"cold","冷たい"},SURFACE_PHYSICAL,SURFACE_PHYSICAL},
    {{"cold","寒い"},TEMPERATURE_AMBIENT,TEMPERATURE_AMBIENT|POSITION_ANIMATE},
    {{"warm","温かい"},SURFACE_PHYSICAL,SURFACE_PHYSICAL},
    {{"warm","暖かい"},TEMPERATURE_AMBIENT,TEMPERATURE_AMBIENT|POSITION_ANIMATE},
    {{"old","古い"},NONLIVING_DURATION,NONLIVING_DURATION},
    {{"old","高齢な"},POSITION_ANIMATE,POSITION_ANIMATE},
    {{"short","短い"},DIMENSIONAL,DIMENSIONAL},
    {{"short","背が低い"},POSITION_ANIMATE,POSITION_ANIMATE},
    {{"tall","背が高い"},POSITION_ANIMATE,POSITION_ANIMATE}
};

static const Modifier manners[] = {
    {"carefully","慎重に"},{"slowly","ゆっくり"},{"quickly","素早く"},{"quietly","静かに"},
    {"accurately","正確に"},{"immediately","すぐに"},{"together","一緒に"},{"again","再び"}
};
#include "../../data/language/modifiers.inc"
enum { ADJECTIVE_LIMIT = 3 };

typedef enum { DET_NONE, DET_DEFINITE, DET_INDEFINITE, DET_THIS, DET_THAT, DET_ONE } Determiner;
typedef enum { PRESENT, PAST, FUTURE } Tense;
typedef enum { STATE_STATIC, STATE_CHANGE, STATE_PERSIST } PredicativeAspect;
typedef enum { PLACE_NONE, PLACE_AT, PLACE_WITHIN } PositionalRelation;
typedef enum { LOCATIVE_NONE, LOCATIVE_SITE, LOCATIVE_LOCATION } LocativeReference;
typedef enum { STATEMENT, QUESTION, DIRECTIVE } Mood;
typedef enum { JOIN_NONE, JOIN_AND, JOIN_OR, JOIN_BUT, JOIN_THEN,
               JOIN_IF, JOIN_CAUSE, JOIN_WHEN, JOIN_CONCESSION, JOIN_BEFORE, JOIN_AFTER, JOIN_WHILE,
               FORM_TARA, FORM_BA } Join;
typedef struct { const char *text; size_t bytes; } Slice;
typedef struct {
    const Noun *noun;
    MdLexiconMatch lexical;
    MdSenseSet candidates;
    const MdSense *sense, *render_sense;
    Slice surface;
    const Pronoun *pronoun, *possessor, *anaphoric_surface;
    Slice name;
    Determiner determiner, expressed_determiner;
    bool plural, japanese_source, sense_established, noun_morphology, opaque;
    unsigned sense_types;
    const Modifier *adjectives[ADJECTIVE_LIMIT];
    size_t adjective_count;
    size_t discourse_identity;
    const char *antecedent_identity;
    bool ambiguous_reference, held_label, unresolved_term;
} Nominal;

typedef enum { NOMINAL_SIMPLE, NOMINAL_GENITIVE, NOMINAL_OF } NominalRelation;
enum { ENTITY_NOMINAL_LIMIT = 5 };
typedef struct {
    Nominal head, related;
    Nominal outer[ENTITY_NOMINAL_LIMIT-2];
    NominalRelation relation;
    NominalRelation outer_relations[ENTITY_NOMINAL_LIMIT-2];
    unsigned char outer_count;
    bool definite_reference;
    Slice source;
} Entity;

static size_t entity_nominal_count(const Entity *entity) {
    return entity->relation == NOMINAL_SIMPLE ? 1u : 2u+entity->outer_count;
}

static Nominal *entity_nominal(Entity *entity, size_t index) {
    if (!index) return &entity->head;
    if (index == 1u) return &entity->related;
    return index-2u < ENTITY_NOMINAL_LIMIT-2u ? &entity->outer[index-2u] : NULL;
}

static const Nominal *entity_nominal_const(const Entity *entity, size_t index) {
    if (!index) return &entity->head;
    if (index == 1u) return &entity->related;
    return index-2u < ENTITY_NOMINAL_LIMIT-2u ? &entity->outer[index-2u] : NULL;
}

static bool entity_surface_only(const Entity *entity) {
    for (size_t term=0;term<entity_nominal_count(entity);++term) {
        const Nominal *nominal=entity_nominal_const(entity,term);
        if (nominal->opaque || nominal->held_label || nominal->unresolved_term) return true;
    }
    return false;
}

static Slice entity_source(const Entity *entity) {
    if (entity && entity->source.text && entity->source.bytes) return entity->source;
    return entity ? entity->head.surface : (Slice){0};
}

/* Link indices start at one: link 1 joins head to related; later links
   join each outer nominal to the preceding one. */
static NominalRelation entity_relation(const Entity *entity, size_t link) {
    return link == 1u ? entity->relation :
           link >= 2u && link-2u < entity->outer_count ? entity->outer_relations[link-2u] :
           NOMINAL_SIMPLE;
}

static bool entity_attach_owner(Entity *entity, const Entity *owner, NominalRelation relation) {
    const size_t owner_count = entity_nominal_count(owner);
    if (!owner_count || owner_count+1u > ENTITY_NOMINAL_LIMIT) return false;
    entity->related = owner->head;
    entity->relation = relation;
    entity->outer_count = (unsigned char)(owner_count-1u);
    for (size_t i = 1; i < owner_count; ++i) {
        entity->outer[i-1u] = *entity_nominal_const(owner,i);
        entity->outer_relations[i-1u] = entity_relation(owner,i);
    }
    return true;
}

static Entity entity_suffix(const Entity *entity, size_t first) {
    Entity suffix = {0};
    const size_t count = entity_nominal_count(entity);
    if (first >= count) return suffix;
    suffix.head = *entity_nominal_const(entity,first);
    if (first+1u == count) return suffix;
    suffix.related = *entity_nominal_const(entity,first+1u);
    suffix.relation = entity_relation(entity,first+1u);
    suffix.outer_count = (unsigned char)(count-first-2u);
    for (size_t i = 0; i < suffix.outer_count; ++i) {
        suffix.outer[i] = *entity_nominal_const(entity,first+2u+i);
        suffix.outer_relations[i] = entity_relation(entity,first+2u+i);
    }
    return suffix;
}

static void entity_replace_suffix(Entity *entity, size_t first, const Entity *suffix) {
    const size_t count = entity_nominal_count(suffix);
    for (size_t i = 0; i < count; ++i)
        *entity_nominal(entity,first+i) = *entity_nominal_const(suffix,i);
}

typedef enum { IDENTITY_LEGACY, IDENTITY_OCCURRENCE, IDENTITY_DESCRIPTION } ReferentIdentity;
static bool same_referent(const Entity *a, const Entity *b, ReferentIdentity identity);

enum { CLAUSE_ARGUMENT_LIMIT = 4 };
typedef struct {
    unsigned role;
    Entity entity;
    unsigned possible_roles;
} ClauseArgument;

typedef struct {
    unsigned role;
    const char *english, *japanese;
    unsigned types;
} ArgumentRelation;
static const ArgumentRelation argument_relations[] = {
    {ARG_REASON,"for","について",0},
    {ARG_TOPIC,"about","について",0},
    {ARG_INTERLOCUTOR,"to","と",MD_SEM_PERSON|MD_SEM_ORGANIZATION},
    {ARG_INTERLOCUTOR,"with","と",MD_SEM_PERSON|MD_SEM_ORGANIZATION},
    {ARG_INTERLOCUTOR,NULL,"に",MD_SEM_PERSON|MD_SEM_ORGANIZATION},
    {ARG_SOURCE,"to","から",MD_SEM_PERSON|MD_SEM_ORGANIZATION},
    {ARG_SOURCE,NULL,"によって",0},
    {ARG_DIRECT,NULL,"を",0},
    {ARG_DESTINATION|ARG_RECIPIENT,NULL,"に",0},
    {ARG_DESTINATION,NULL,"へ",0},
    {ARG_SITE,NULL,"で",0},
    {ARG_SUBJECT,NULL,"は",0},
    {ARG_SUBJECT,NULL,"が",0}
};

typedef struct {
    Entity subject, object, location, site;
    ClauseArgument arguments[CLAUSE_ARGUMENT_LIMIT];
    size_t argument_count;
    const Verb *verb;
    const char *site_link;
    const char *passive_participle;
    bool passive_voice;
    const char *topic_location_particle, *location_marker;
    Slice finite_surface;
    Slice lexical_verb_surface;
    Slice opaque_predicate;
    Slice time_surface;
    Slice interaction_subject, interaction_object, interaction_counterpart;
    const Predicate *predicate;
    const Modifier *quality;
    const StateWord *state_word;
    const PredicativeSense *predicative_sense;
    PredicativeAspect state_aspect;
    VerbalAspect verbal_kind;
    PositionalRelation place;
    LocativeReference locative;
    unsigned placement_subject_types;
    Time time;
    Tense tense;
    Mood mood;
    unsigned adjunct;
    bool negative;
    bool extended, dictionary_modifiers, contextual, contextual_omissions;
    bool lexical_entities, semantic_roles, contextual_verb_selection;
    bool provisional_role_selection;
    bool verb_argument_profiles, verb_profile_link_constraints, verb_profile_type_refinement;
    bool contextual_verb_profiles;
    bool aspectual, noun_morphology, opaque_nouns;
    bool mixed_script_nominals, reader_commas, argument_subtypes, transport_entry, japanese_entry;
    bool composite_predicates, multiword_predicates, separable_multiword_predicates;
    bool site_topic, verbal_aspect, locative_references, strict_role_proof;
    bool stated_location, stated_site;
    bool observations, nominal_relations, nominal_relation_chains;
    bool interaction_activity, dialogue_references, unbound_predicate_arguments;
    bool compose_dialogue, source_english;
    const MdLanguageDiscourse *discourse_context;
    bool future_auxiliary, fronted_time, fronted_site, ability, progressive, perfect;
    bool temporal_evidence, ambiguous_tense, explicit_hypothesis, predicative_aspect, predicative_unbound;
    bool time_question, reason_question, manner_question;
    const Modifier *manner;
    MdLanguageGrammarProfile grammar_profile;
} Clause;

static Clause clause_from_language_options(const MdLanguageOptions *options) {
    return (Clause){
        .observations=options->observations,
        .nominal_relations=options->nominal_relations,
        .nominal_relation_chains=options->nominal_relation_chains,
        .interaction_activity=options->interaction_activity,
        .extended=options->extended,
        .dictionary_modifiers=options->dictionary_modifiers,
        .contextual=options->contextual,
        .contextual_omissions=options->contextual_omissions,
        .lexical_entities=options->discourse,
        .semantic_roles=options->semantic_roles,
        .contextual_verb_selection=options->contextual_verb_selection,
        .discourse_context=options->discourse_context,
        .verb_argument_profiles=options->verb_argument_profiles,
        .verb_profile_link_constraints=options->verb_profile_link_constraints,
        .verb_profile_type_refinement=options->verb_profile_type_refinement,
        .contextual_verb_profiles=options->contextual_verb_profiles,
        .aspectual=options->aspectual,
        .argument_subtypes=options->argument_subtypes,
        .transport_entry=options->transport_entry,
        .strict_role_proof=options->strict_role_proof,
        .composite_predicates=options->composite_predicates,
        .multiword_predicates=options->multiword_predicates,
        .separable_multiword_predicates=options->separable_multiword_predicates,
        .noun_morphology=options->noun_morphology,
        .opaque_nouns=options->opaque_nouns,
        .verbal_aspect=options->verbal_aspect,
        .locative_references=options->locative_references,
        .grammar_profile=options->grammar_profile
    };
}

static Verb verb_argument_frame(const Clause *clause);
static const char *verb_link(const Clause *clause);
static void japanese_progressive(char out[96], const Verb *verb, Tense tense, bool neg, bool polite);

static bool clause_add_argument(Clause *clause, unsigned role, Entity entity) {
    if (!clause || !role || (role & (role-1u)) || clause->argument_count == CLAUSE_ARGUMENT_LIMIT)
        return false;
    for (size_t i = 0; i < clause->argument_count; ++i)
        if (role != ARG_UNRESOLVED && clause->arguments[i].role == role) return false;
    clause->arguments[clause->argument_count++] = (ClauseArgument){.role=role,.entity=entity};
    return true;
}

static bool clause_add_argument_options(Clause *clause, Entity entity, unsigned possible_roles) {
    if (!clause_add_argument(clause,ARG_UNRESOLVED,entity)) return false;
    clause->arguments[clause->argument_count-1u].possible_roles = possible_roles;
    return true;
}

static bool clause_has_argument(const Clause *clause, unsigned role) {
    for (size_t i = 0; i < clause->argument_count; ++i)
        if (clause->arguments[i].role == role) return true;
    return false;
}

typedef enum { COMPOSE_SPEECH_NONE, COMPOSE_SPEECH_THANK } ComposeSpeechAct;

static ComposeSpeechAct compose_speech_act(const Clause *clause, Entity *reason)
{
    *reason = (Entity){0};
    if (!clause->verb) return COMPOSE_SPEECH_NONE;
    if (!strcmp(clause->verb->en,"thank")) {
        for (size_t i = 0; i < clause->argument_count; ++i) {
            if (clause->arguments[i].role != ARG_REASON) continue;
            *reason = clause->arguments[i].entity;
            break;
        }
        return COMPOSE_SPEECH_THANK;
    }
    if (!strcmp(clause->verb->en,"tell") && clause->object.relation == NOMINAL_GENITIVE &&
        clause->object.head.noun && !strcmp(clause->object.head.noun->en,"gratitude")) {
        reason->head = clause->object.related;
        return COMPOSE_SPEECH_THANK;
    }
    return COMPOSE_SPEECH_NONE;
}

static size_t clause_entity_count(const Clause *clause) {
    return 4u+clause->argument_count;
}

static Entity *clause_entity(Clause *clause, size_t index) {
    if (index == 0) return &clause->subject;
    if (index == 1) return &clause->object;
    if (index == 2) return &clause->location;
    if (index == 3) return &clause->site;
    return index < clause_entity_count(clause) ? &clause->arguments[index-4u].entity : NULL;
}

static const Entity *clause_entity_const(const Clause *clause, size_t index) {
    if (index == 0) return &clause->subject;
    if (index == 1) return &clause->object;
    if (index == 2) return &clause->location;
    if (index == 3) return &clause->site;
    return index < clause_entity_count(clause) ? &clause->arguments[index-4u].entity : NULL;
}

static unsigned clause_entity_role(const Clause *clause, size_t index) {
    if (index == 0) return ARG_SUBJECT;
    if (index == 1) return ARG_DIRECT;
    if (index == 2) return clause->adjunct;
    if (index == 3) return ARG_SITE;
    return index < clause_entity_count(clause) ? clause->arguments[index-4u].role : 0u;
}

static unsigned fold(unsigned ch) { return ch >= 'A' && ch <= 'Z' ? ch + 'a' - 'A' : ch; }

static Slice slice(const char *s, size_t n) { return (Slice){s,n}; }

static Slice token_span(const Slice *tokens, size_t first, size_t end) {
    return first < end ? slice(tokens[first].text,
        (size_t)(tokens[end-1u].text-tokens[first].text)+tokens[end-1u].bytes) : (Slice){0};
}
static bool exact(Slice s, const char *key) {
    return key && s.bytes == strlen(key) && !memcmp(s.text,key,s.bytes);
}
static bool folded_bytes(Slice s,const char *key,size_t bytes) {
    if (!key || s.bytes!=bytes) return false;
    for (size_t i=0;i<bytes;++i)
        if (fold((unsigned char)s.text[i])!=fold((unsigned char)key[i])) return false;
    return true;
}
static bool folded(Slice s, const char *key) {
    return key && folded_bytes(s,key,strlen(key));
}
typedef enum { DIALOGUE_WH_NONE, DIALOGUE_WH_ENTITY, DIALOGUE_WH_SITE,
               DIALOGUE_WH_TIME, DIALOGUE_WH_REASON, DIALOGUE_WH_MANNER,
               DIALOGUE_WH_QUANTITY } DialogueWhKind;
static const char *const dialogue_time_en[] = {"when"};
static const char *const dialogue_time_ja[] = {"いつ","何時"};
static const char *const dialogue_reason_en[] = {"why"};
static const char *const dialogue_reason_ja[] = {"なぜ","どうして"};
static const char *const dialogue_manner_en[] = {"how"};
static const char *const dialogue_manner_ja[] = {"どうやって","どのように","どんなふうに"};

static DialogueWhKind dialogue_wh_kind(Slice word, bool english,
                                       MdLanguageGrammarProfile profile) {
    static const char *const en_entity[] = {"what","who","whom","which"};
    static const char *const ja_entity[] = {"何","なに","なん","誰","だれ","どなた","どちら","どれ"};
    static const char *const en_site[] = {"where"};
    static const char *const ja_site[] = {"どこ"};
    const char *const *time = english ? dialogue_time_en : dialogue_time_ja;
    size_t time_count = english ? sizeof dialogue_time_en/sizeof *dialogue_time_en :
                                  sizeof dialogue_time_ja/sizeof *dialogue_time_ja;
    for (size_t i=0;i<time_count;++i)
        if (english ? folded(word,time[i]) : exact(word,time[i])) return DIALOGUE_WH_TIME;
    const char *const *reason = english ? dialogue_reason_en : dialogue_reason_ja;
    size_t reason_count = english ? sizeof dialogue_reason_en/sizeof *dialogue_reason_en :
                                    sizeof dialogue_reason_ja/sizeof *dialogue_reason_ja;
    for (size_t i=0;i<reason_count;++i)
        if (english ? folded(word,reason[i]) : exact(word,reason[i])) return DIALOGUE_WH_REASON;
    const char *const *manner = english ? dialogue_manner_en : dialogue_manner_ja;
    size_t manner_count = english ? sizeof dialogue_manner_en/sizeof *dialogue_manner_en :
                                    sizeof dialogue_manner_ja/sizeof *dialogue_manner_ja;
    for (size_t i=0;i<manner_count;++i)
        if (english ? folded(word,manner[i]) : exact(word,manner[i])) return DIALOGUE_WH_MANNER;
    const char *const *site = english ? en_site : ja_site;
    size_t site_count = english ? sizeof en_site/sizeof *en_site : sizeof ja_site/sizeof *ja_site;
    for (size_t i=0;i<site_count;++i)
        if (english ? folded(word,site[i]) : exact(word,site[i])) return DIALOGUE_WH_SITE;
    const char *const *entity = english ? en_entity : ja_entity;
    size_t entity_count = english ? sizeof en_entity/sizeof *en_entity : sizeof ja_entity/sizeof *ja_entity;
    for (size_t i=0;i<entity_count;++i)
        if (english ? folded(word,entity[i]) : exact(word,entity[i])) return DIALOGUE_WH_ENTITY;
    if (profile >= MD_LANGUAGE_GRAMMAR_COMPOSITIONAL) {
        if (!english) {
            if (exact(word,"何故")) return DIALOGUE_WH_REASON;
            static const char *const quantity[] = {"いくら","幾ら","いくつ","幾つ"};
            for (size_t i=0;i<sizeof quantity/sizeof *quantity;++i)
                if (exact(word,quantity[i])) return DIALOGUE_WH_QUANTITY;
            if (word.bytes > strlen("何") && !memcmp(word.text,"何",strlen("何")))
                return DIALOGUE_WH_ENTITY;
        } else {
            static const char *const quantity[] = {"how many","how much"};
            for (size_t i=0;i<sizeof quantity/sizeof *quantity;++i) {
                size_t length=strlen(quantity[i]);
                if (word.bytes>=length && folded(slice(word.text,length),quantity[i]) &&
                    (word.bytes==length || blank((unsigned char)word.text[length])))
                    return DIALOGUE_WH_QUANTITY;
            }
        }
    }
    return DIALOGUE_WH_NONE;
}

static bool dialogue_wh_nominal(Slice word, bool english, MdLanguageGrammarProfile profile) {
    DialogueWhKind kind=dialogue_wh_kind(word,english,profile);
    return kind==DIALOGUE_WH_ENTITY || kind==DIALOGUE_WH_SITE || kind==DIALOGUE_WH_QUANTITY;
}

static const ArgumentRelation *argument_relation(unsigned role) {
    for (size_t i = 0; i < sizeof(argument_relations)/sizeof(*argument_relations); ++i)
        if (argument_relations[i].role == role) return &argument_relations[i];
    return NULL;
}

static bool blank(unsigned char ch) { return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r'; }

static Slice trim(Slice s) {
    while (s.bytes && blank((unsigned char)s.text[0])) { ++s.text; --s.bytes; }
    while (s.bytes && blank((unsigned char)s.text[s.bytes-1])) --s.bytes;
    return s;
}

static unsigned unanimous_role_types(MdSenseSet senses) {
    if (!senses.count || senses.incomplete) return 0;
    unsigned types = md_senses_role_types(&senses.items[0]);
    if (!types) return 0;
    for (size_t i = 1; i < senses.count; ++i)
        if (md_senses_role_types(&senses.items[i]) != types) return 0;
    return types;
}

unsigned md_language_known_noun_types(const char *text, size_t bytes) {
    if (!text || !bytes) return 0;
    Slice label = trim(slice(text,bytes));
    unsigned types = 0;
    for (size_t i = 0; i < sizeof(nouns)/sizeof(*nouns); ++i) {
        const Noun *noun = &nouns[i];
        if (!exact(label,noun->ja) && !folded(label,noun->en) && !folded(label,noun->plural)) continue;
        if (types && types != noun->types) return 0;
        types = noun->types;
    }
    if (types) return types;

    MdSenseSet english = md_senses_lookup(true,label.text,label.bytes);
    if (!english.count && !english.incomplete) {
        const char *base = NULL;
        if (md_senses_english_bases(label.text,label.bytes,&base) == 1u && base)
            english = md_senses_lookup(true,base,strlen(base));
    }
    MdSenseSet japanese = md_senses_lookup(false,label.text,label.bytes);
    unsigned english_types = unanimous_role_types(english);
    unsigned japanese_types = unanimous_role_types(japanese);
    if (english_types && japanese_types && english_types != japanese_types) return 0;
    return english_types ? english_types : japanese_types;
}

const char *md_language_time_label(const char *text, size_t bytes, bool english) {
    if (!text || !bytes) return NULL;
    Slice label = trim(slice(text,bytes));
    for (size_t i = 1; i < TIME_RECENTLY; ++i)
        if (folded(label,times[i].en) || exact(label,times[i].ja))
            return english ? times[i].en : times[i].ja;
    return NULL;
}

static bool consume_suffix(Slice *s, const char *suffix) {
    size_t n = strlen(suffix);
    if (s->bytes < n || memcmp(s->text+s->bytes-n,suffix,n)) return false;
    s->bytes -= n;
    return true;
}
static bool consume_prefix(Slice *s, const char *prefix) {
    size_t n = strlen(prefix);
    if (s->bytes < n || memcmp(s->text,prefix,n)) return false;
    s->text += n;
    s->bytes -= n;
    return true;
}

static DialogueWhKind dialogue_question_prefix(Slice *surface) {
    for (size_t i=0;i<sizeof dialogue_time_ja/sizeof *dialogue_time_ja;++i) {
        Slice rest=*surface;
        if (!consume_prefix(&rest,dialogue_time_ja[i])) continue;
        (void)consume_prefix(&rest,"に");
        *surface=trim(rest);
        return DIALOGUE_WH_TIME;
    }
    for (size_t i=0;i<sizeof dialogue_reason_ja/sizeof *dialogue_reason_ja;++i) {
        Slice rest=*surface;
        if (!consume_prefix(&rest,dialogue_reason_ja[i])) continue;
        *surface=trim(rest);
        return DIALOGUE_WH_REASON;
    }
    for (size_t i=0;i<sizeof dialogue_manner_ja/sizeof *dialogue_manner_ja;++i) {
        Slice rest=*surface;
        if (!consume_prefix(&rest,dialogue_manner_ja[i])) continue;
        *surface=trim(rest);
        return DIALOGUE_WH_MANNER;
    }
    return DIALOGUE_WH_NONE;
}

static bool time_available(Time time, bool observations) {
    return observations || time < TIME_RECENTLY;
}
static bool has_noun(const Nominal *e) { return e->noun || e->lexical.entry || e->sense || e->render_sense || e->candidates.count || e->opaque; }
static bool present(const Entity *e) { return has_noun(&e->head) || e->head.pronoun || e->head.name.bytes; }

/* Novel names are preserved at explicitly quoted name slots or when they
   are identifiable as an address/name. Unknown common words hold the clause. */
static bool japanese_katakana_name(Slice value);

static bool name_span(Slice s) {
    Slice inner = s;
    if (consume_prefix(&inner,"\"")) return consume_suffix(&inner,"\"") && inner.bytes != 0;
    if (consume_prefix(&inner,"「")) return consume_suffix(&inner,"」") && inner.bytes != 0;
    if (consume_suffix(&inner,"さん") || consume_suffix(&inner,"氏")) return inner.bytes != 0;
    if (japanese_katakana_name(s)) return true;
    if (!s.bytes || s.text[0] < 'A' || s.text[0] > 'Z') return false;
    for (size_t i = 1; i < s.bytes; ++i) {
        unsigned ch = fold((unsigned char)s.text[i]);
        if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_'))
            return false;
    }
    return true;
}

/* Group adjacent title-case name components without assigning them a semantic type. */
static size_t english_name_width(const Slice *terms, size_t count, size_t cursor) {
    if (cursor >= count || !terms[cursor].bytes ||
        terms[cursor].text[0] < 'A' || terms[cursor].text[0] > 'Z' ||
        !name_span(terms[cursor])) return 0;
    size_t width = 1;
    while (cursor+width < count) {
        Slice word = terms[cursor+width];
        if (!word.bytes || word.text[0] < 'A' || word.text[0] > 'Z' || !name_span(word)) break;
        ++width;
    }
    return width;
}

enum { NOUN_KEY_CAP = 128 };
typedef enum { NUMBER_UNSPECIFIED, NUMBER_SINGULAR, NUMBER_PLURAL } NounNumber;

static void english_plural(char out[NOUN_KEY_CAP], const char *base) {
    size_t n = strlen(base);
    if (!n || n >= NOUN_KEY_CAP-3) { out[0] = '\0'; return; }
    memcpy(out,base,n+1);
    char last = base[n-1], before = n > 1 ? base[n-2] : '\0';
    if (last == 'y' && !strchr("aeiou",before)) memcpy(out+n-1,"ies",4);
    else if (last == 's' || last == 'x' || last == 'z' ||
             (last == 'h' && (before == 'c' || before == 's'))) memcpy(out+n,"es",3);
    else memcpy(out+n,"s",2);
}

static uint32_t unanimous_concept(MdSenseSet readings) {
    if (!readings.count || readings.incomplete) return 0;
    uint32_t synset = readings.items[0].synset;
    bool established = false;
    for (size_t i = 0; i < readings.count; ++i) {
        if (readings.items[i].synset != synset) return 0;
        if (readings.items[i].flags & MD_SENSE_EXACT) established = true;
    }
    return established ? synset : 0;
}

static bool compatible_readings(MdSenseSet selected, MdSenseSet alternative) {
    if (!alternative.count && !alternative.incomplete) return true;
    uint32_t concept = unanimous_concept(selected);
    return concept && concept == unanimous_concept(alternative);
}

static MdSenseSet regular_plural_readings(const char *word, size_t length, char *base) {
    if (length < 3 || word[length-1] != 's') return (MdSenseSet){0};
    char form[NOUN_KEY_CAP];
    MdSenseSet readings = {0};
    const size_t endings[] = {1,2,3};
    for (size_t i = 0; i < sizeof(endings)/sizeof(*endings); ++i) {
        if (i == 1 && word[length-2] != 'e') continue;
        if (i == 2 && memcmp(word+length-3,"ies",3)) continue;
        size_t prefix = length-endings[i];
        char lemma[NOUN_KEY_CAP];
        memcpy(lemma,word,prefix);
        if (i == 2) lemma[prefix++] = 'y';
        lemma[prefix] = '\0';
        english_plural(form,lemma);
        if (strcmp(form,word)) continue;
        MdSenseSet candidate = md_senses_lookup(true,lemma,prefix);
        if (!candidate.count && !candidate.incomplete) continue;
        if (readings.count || readings.incomplete)
            return (MdSenseSet){.incomplete=true,.incomplete_types=MD_SEM_OTHER};
        readings = candidate;
        if (base) memcpy(base,lemma,prefix+1u);
    }
    return readings;
}

bool md_language_plural_base(const char *word, size_t bytes, char *out, size_t capacity) {
    if (!word || !out || !bytes || bytes>=NOUN_KEY_CAP-3u) return false;
    char regular[NOUN_KEY_CAP] = {0};
    MdSenseSet readings=regular_plural_readings(word,bytes,regular);
    const char *base=NULL;
    size_t exceptions=md_senses_english_bases(word,bytes,&base);
    if (exceptions>1u || (readings.incomplete && !readings.count)) return false;
    if (base && regular[0] && strcmp(base,regular)) return false;
    /* In explicit plural syntax an attested nominal heading can remain
       unchanged, as with number-invariant nouns. */
    if (!base) base=regular[0] ? regular : md_senses_common_heading(true,word,bytes);
    if (!base) return false;
    size_t size=strlen(base);
    if (!size || size>=capacity || !md_senses_common_heading(true,base,size)) return false;
    memcpy(out,base,size+1u);
    return true;
}

static MdSenseSet noun_readings(Slice s, bool english, bool morphology, NounNumber number, bool *plural) {
    if (!english) return md_senses_lookup(false,s.text,s.bytes);
    if (!s.bytes || s.bytes >= NOUN_KEY_CAP-3) return (MdSenseSet){0};
    char word[NOUN_KEY_CAP];
    size_t length = 0;
    for (size_t i = 0; i < s.bytes; ++i) {
        unsigned char next = (unsigned char)s.text[i];
        if (blank(next)) {
            if (length && word[length-1] != ' ') word[length++] = ' ';
        } else {
            word[length++] = (char)fold(next);
        }
    }
    word[length] = '\0';
    MdSenseSet exact_readings = md_senses_lookup(true,word,length);
    if (morphology) {
        const char *base = NULL;
        size_t versions = md_senses_english_bases(word,length,&base);
        if (versions) {
            if (versions == 1 && base) {
                if (!strcmp(base,word)) {
                    if (number == NUMBER_SINGULAR ||
                        compatible_readings(exact_readings,regular_plural_readings(word,length,NULL))) {
                        *plural = number == NUMBER_PLURAL;
                        return exact_readings;
                    }
                } else if (number != NUMBER_SINGULAR) {
                    MdSenseSet based = md_senses_lookup(true,base,strlen(base));
                    /* Explicit plurality cannot choose between distinct
                       meanings of a surface, regular form and irregular form. */
                    if ((based.count || based.incomplete) &&
                        compatible_readings(based,exact_readings) &&
                        compatible_readings(based,regular_plural_readings(word,length,NULL))) {
                        *plural = true;
                        return based;
                    }
                }
            }
            return (MdSenseSet){.incomplete=true,.incomplete_types=MD_SEM_OTHER};
        }
    }
    if (exact_readings.count || exact_readings.incomplete) return exact_readings;
    MdSenseSet readings = regular_plural_readings(word,length,NULL);
    *plural = readings.count != 0 || readings.incomplete;
    return readings;
}

static uint32_t opaque_rune(const unsigned char **cursor) {
    const unsigned char *p = *cursor;
    uint32_t ch = *p++;
    if (ch >= 0x80u) {
        unsigned tails = ch < 0xe0u ? 1u : ch < 0xf0u ? 2u : 3u;
        ch &= 0x7fu >> (tails+1u);
        while (tails--) ch = (ch<<6) | (*p++ & 0x3fu);
    }
    *cursor = p;
    return ch;
}

static bool opaque_word(Slice value, bool english, bool hiragana) {
    if (!value.bytes || value.bytes >= NOUN_KEY_CAP || !md_utf8_valid(value.text,value.bytes)) return false;
    const unsigned char *p = (const unsigned char *)value.text;
    const unsigned char *end = p+value.bytes;
    while (p < end) {
        uint32_t ch = opaque_rune(&p);
        if (english) {
            if (ch > 0x7fu || fold(ch) < 'a' || fold(ch) > 'z') return false;
            continue;
        }
        if (!((hiragana && ch >= 0x3041u && ch <= 0x3096u) ||
              (ch >= 0x30a1u && ch <= 0x30fau) || ch == 0x30fcu ||
              (ch >= 0x3400u && ch <= 0x4dbfu) || (ch >= 0x4e00u && ch <= 0x9fffu) ||
              (ch >= 0x20000u && ch <= 0x323afu))) return false;
    }
    return true;
}

typedef enum { WORD_OTHER, WORD_LETTER, WORD_DECIMAL, WORD_MARK, WORD_NUMBER } WordKind;

static WordKind word_character(uint32_t codepoint) {
    static const struct { uint32_t first, last; WordKind kind; } ranges[] = {
#include "../../data/language/word-characters.inc"
    };
    size_t low = 0, high = sizeof(ranges)/sizeof(*ranges);
    while (low < high) {
        size_t at = low+(high-low)/2;
        if (codepoint < ranges[at].first) high = at;
        else if (codepoint > ranges[at].last) low = at+1;
        else return ranges[at].kind;
    }
    return WORD_OTHER;
}

static bool japanese_katakana_name(Slice value) {
    if (!value.bytes || value.bytes >= NOUN_KEY_CAP || !md_utf8_valid(value.text,value.bytes)) return false;
    const unsigned char *p=(const unsigned char *)value.text,*end=p+value.bytes;
    size_t letters=0;
    while (p<end) {
        uint32_t ch=opaque_rune(&p);
        if (ch>=0x30a1u && ch<=0x30fau) ++letters;
        else if (ch!=0x30fcu || !letters) return false;
    }
    return letters>=2u;
}

bool md_language_letter_or_number(uint32_t codepoint)
{
    WordKind kind=word_character(codepoint);
    return kind==WORD_LETTER || kind==WORD_DECIMAL || kind==WORD_NUMBER;
}

static bool opaque_japanese_noun(Slice value) {
    if (!value.bytes || value.bytes >= NOUN_KEY_CAP || !md_utf8_valid(value.text,value.bytes)) return false;
    const unsigned char *start = (const unsigned char *)value.text;
    const unsigned char *end = start+value.bytes;
    bool letter = false;
    for (const unsigned char *p = start; p < end;) {
        bool first = p == start;
        uint32_t ch = opaque_rune(&p);
        /* Hiragana can contain case markers and other grammatical boundaries. */
        if (ch >= 0x3041u && ch <= 0x3096u) return false;
        WordKind kind = word_character(ch);
        if (kind == WORD_OTHER || kind == WORD_NUMBER || (first && kind == WORD_MARK)) return false;
        letter |= kind == WORD_LETTER;
    }
    return letter;
}

static bool noun_value(Slice s, bool en, bool object, Determiner determiner,
                       const Clause *grammar, bool plural_hint, Nominal *e) {
    if (!s.bytes) return false;
    Determiner expressed_determiner = determiner;
    for (size_t i = 0; i < sizeof(pronouns)/sizeof(*pronouns); ++i) {
        if (en ? folded(s,object ? pronouns[i].object : pronouns[i].en) : exact(s,pronouns[i].ja)) {
            if (determiner != DET_NONE) return false;
            *e = (Nominal){.pronoun=&pronouns[i],.plural=pronouns[i].plural,.japanese_source=!en,
                          .surface=grammar->observations || grammar->interaction_activity ? s : (Slice){0}};
            return true;
        }
    }
    if ((grammar->observations || grammar->interaction_activity) && !en && determiner == DET_NONE) {
        static const struct { const char *word; size_t pronoun; } spoken_subjects[] = {
            {"わたし",P_I},{"僕",P_I},{"ぼく",P_I},{"俺",P_I},{"おれ",P_I},
            {"わたしたち",P_WE},{"私達",P_WE},{"僕たち",P_WE},{"僕達",P_WE},{"俺たち",P_WE}
        };
        for (size_t i = 0; i < sizeof(spoken_subjects)/sizeof(*spoken_subjects); ++i) {
            if (!exact(s,spoken_subjects[i].word)) continue;
            const Pronoun *subject = &pronouns[spoken_subjects[i].pronoun];
            *e = (Nominal){.pronoun=subject,.plural=subject->plural,.japanese_source=true,.surface=s};
            return true;
        }
    }
    for (size_t i = 0; i < sizeof(nouns)/sizeof(*nouns); ++i) {
        bool plural = en && folded(s,nouns[i].plural);
        if (plural || (en ? folded(s,nouns[i].en) : exact(s,nouns[i].ja))) {
            if (plural && (determiner == DET_INDEFINITE || determiner == DET_ONE)) return false;
            if (!en && determiner == DET_NONE && nouns[i].plural) determiner = DET_DEFINITE;
            *e = (Nominal){.noun=&nouns[i],.determiner=determiner,.expressed_determiner=expressed_determiner,
                          .plural=plural,.japanese_source=!en,
                          .surface=grammar->semantic_roles ? s : (Slice){0}};
            return true;
        }
    }
    if (grammar->semantic_roles) {
        bool plural = false;
        NounNumber number = plural_hint ? NUMBER_PLURAL :
                            determiner == DET_ONE || determiner == DET_INDEFINITE ||
                            determiner == DET_THIS || determiner == DET_THAT ? NUMBER_SINGULAR :
                            NUMBER_UNSPECIFIED;
        MdSenseSet readings = noun_readings(s,en,grammar->noun_morphology,number,&plural);
        if (readings.count) {
            if (plural && (determiner == DET_INDEFINITE || determiner == DET_ONE)) return false;
            *e = (Nominal){.candidates=readings,.determiner=determiner,.plural=plural,.surface=s,
                          .japanese_source=!en,.noun_morphology=grammar->noun_morphology};
            return true;
        }
        if (grammar->opaque_nouns && determiner != DET_NONE && opaque_word(s,en,false)) {
            *e = (Nominal){.opaque=true,.surface=s,.determiner=determiner,.plural=plural_hint,
                           .japanese_source=!en};
            return true;
        }
        if (readings.incomplete && !name_span(s)) return false;
    } else if (grammar->lexical_entities) {
        MdLexiconMatch match;
        const MdLexiconStatus status = md_lexicon_lookup(
            en ? MD_LEXICON_ENGLISH : MD_LEXICON_JAPANESE,
            MD_LEXICON_NOUN,s.text,s.bytes,&match);
        /* Use the supplied number. Japanese definiteness does not resolve
           number for English, and the dictionary carries no number feature. */
        if (status == MD_LEXICON_MATCH && object &&
            (determiner == DET_ONE || (en && (determiner == DET_DEFINITE ||
                                             determiner == DET_NONE)))) {
            *e = (Nominal){.lexical=match,.determiner=determiner};
            return true;
        }
        if (status != MD_LEXICON_UNKNOWN) return false;
    }
    if (determiner != DET_NONE || !name_span(s)) return false;
    *e = (Nominal){.name=s,.japanese_source=!en};
    return true;
}

static const Modifier *indexed_modifier_english(Slice word, const Modifier *const *index, size_t count) {
    size_t low=0, high=count;
    while (low<high) {
        size_t middle=low+(high-low)/2u;
        const char *key=index[middle]->en;
        size_t key_bytes=strlen(key), shared=word.bytes<key_bytes ? word.bytes : key_bytes;
        size_t at=0;
        while (at<shared) {
            unsigned a=fold((unsigned char)word.text[at]), b=fold((unsigned char)key[at]);
            if (a<b) break;
            if (a>b) break;
            ++at;
        }
        int order=at<shared ?
            fold((unsigned char)word.text[at])<fold((unsigned char)key[at]) ? -1 : 1 :
            word.bytes<key_bytes ? -1 : word.bytes>key_bytes ? 1 : 0;
        if (order<0) high=middle;
        else if (order>0) low=middle+1u;
        else return index[middle];
    }
    return NULL;
}

static bool longer_modifier_prefix(Slice source, const Modifier *modifier, const Modifier **selected,
                                   Slice *remainder, size_t *selected_bytes) {
    Slice after=source;
    if (!consume_prefix(&after,modifier->ja)) return false;
    size_t consumed=source.bytes-after.bytes;
    if (consumed>*selected_bytes) {
        *selected=modifier;
        *remainder=after;
        *selected_bytes=consumed;
    }
    return true;
}

static const Modifier *modifier_japanese_prefix(Slice *source, const Modifier *curated, size_t curated_count,
                                                const Modifier *const *generated, size_t generated_count) {
    const Modifier *selected=NULL;
    Slice remainder={0};
    size_t selected_bytes=0;
    for (size_t i=0;i<curated_count;++i)
        (void)longer_modifier_prefix(*source,&curated[i],&selected,&remainder,&selected_bytes);
    for (size_t i=0;i<generated_count;++i)
        (void)longer_modifier_prefix(*source,generated[i],&selected,&remainder,&selected_bytes);
    if (!selected) return NULL;
    *source=remainder;
    return selected;
}

static size_t adjective_count(bool dictionary_modifiers) {
    return sizeof(adjectives)/sizeof(*adjectives)+
           (dictionary_modifiers ? sizeof(md_generated_adjectives)/sizeof(*md_generated_adjectives) : 0u);
}

static const Modifier *adjective_at(size_t index, bool dictionary_modifiers) {
    size_t curated=sizeof(adjectives)/sizeof(*adjectives);
    return index<curated || !dictionary_modifiers ? &adjectives[index] : &md_generated_adjectives[index-curated];
}

static const Modifier *adjective_english(Slice word, bool dictionary_modifiers) {
    for (size_t i = 0; i < sizeof(adjectives)/sizeof(*adjectives); ++i)
        if (folded(word,adjectives[i].en)) return &adjectives[i];
    if (!dictionary_modifiers) return NULL;
    return indexed_modifier_english(word,md_generated_adjectives_en,
                                    sizeof(md_generated_adjectives_en)/sizeof(*md_generated_adjectives_en));
}

static const Modifier *adjective_japanese(Slice *s, bool dictionary_modifiers) {
    return modifier_japanese_prefix(s,adjectives,sizeof(adjectives)/sizeof(*adjectives),
                                    dictionary_modifiers ? md_generated_adjectives_ja : NULL,
                                    dictionary_modifiers ? sizeof(md_generated_adjectives_ja)/sizeof(*md_generated_adjectives_ja) : 0u);
}

static bool single_quoted_name(Slice name) {
    static const char *const open[] = {"\"","「"};
    static const char *const close[] = {"\"","」"};
    for (size_t i = 0; i < sizeof(open)/sizeof(*open); ++i) {
        if (!consume_prefix(&name,open[i])) continue;
        if (!consume_suffix(&name,close[i])) return false;
        size_t n = strlen(close[i]);
        for (size_t at = 0; at+n <= name.bytes; ++at)
            if (!memcmp(name.text+at,close[i],n)) return false;
        return true;
    }
    return true;
}

static const Pronoun *consume_possessor(Slice *s, bool english) {
    for (size_t i = 0; i < sizeof(pronouns)/sizeof(*pronouns); ++i) {
        const Pronoun *p = &pronouns[i];
        if (english) {
            if (folded(*s,p->possessive)) return p;
        } else {
            Slice rest = *s;
            if (consume_prefix(&rest,p->ja) && consume_prefix(&rest,"の")) {
                *s = trim(rest);
                return p;
            }
        }
    }
    return NULL;
}

static bool japanese_nominal(Slice s, bool object, bool case_marked, const Clause *grammar, Nominal *e) {
    s = trim(s);
    const Pronoun *possessor = grammar->contextual ? consume_possessor(&s,false) : NULL;
    Determiner d = possessor ? DET_NONE : consume_prefix(&s,"その") ? DET_DEFINITE : consume_prefix(&s,"ある") ? DET_INDEFINITE :
                   consume_prefix(&s,"この") ? DET_THIS : consume_prefix(&s,"あの") ? DET_THAT : DET_NONE;
    if (grammar->lexical_entities && d == DET_NONE && !possessor &&
        (consume_prefix(&s,"一つの") || consume_prefix(&s,"1つの") || consume_prefix(&s,"１つの")))
        d = DET_ONE;
    bool plural = consume_prefix(&s,"複数の");
    if (plural && d == DET_ONE) return false;
    const Modifier *modifiers[ADJECTIVE_LIMIT];
    size_t count = 0;
    while (grammar->extended && count < ADJECTIVE_LIMIT &&
           (modifiers[count] = adjective_japanese(&s,grammar->dictionary_modifiers))) ++count;
    if (case_marked && grammar->mood==QUESTION && grammar->opaque_nouns &&
        dialogue_wh_nominal(s,false,grammar->grammar_profile)) {
        *e = (Nominal){.opaque=true,.surface=s,.determiner=d,.plural=plural,.japanese_source=true};
    } else if (!noun_value(s,false,object,d,grammar,plural,e)) {
        if (!case_marked || !grammar->mixed_script_nominals || !grammar->opaque_nouns ||
            !opaque_japanese_noun(s)) return false;
        /* The adjacent particle proves this syntactic slot; the token has no adopted meaning. */
        *e = (Nominal){.opaque=true,.surface=s,.determiner=d,.japanese_source=true};
    }
    if ((plural && !e->candidates.count && (!e->noun || !e->noun->plural) &&
         !(grammar->mixed_script_nominals && e->opaque)) ||
        ((count || possessor) && !has_noun(e))) return false;
    if (grammar->extended && e->name.bytes && !single_quoted_name(e->name)) {
        Slice bare = e->name;
        if (!grammar->semantic_roles ||
            !(japanese_katakana_name(e->name) || consume_suffix(&bare,"さん") ||
              consume_suffix(&bare,"氏"))) return false;
    }
    e->possessor = possessor;
    e->expressed_determiner = d;
    if (possessor) e->determiner = DET_NONE;
    if (plural) e->plural = true;
    for (size_t i = 0; i < count; ++i) e->adjectives[i] = modifiers[i];
    e->adjective_count = count;
    return true;
}

static bool attachable_nominal(const Nominal *nominal) {
    return has_noun(nominal) || nominal->name.bytes;
}

static bool japanese_attachment(const Nominal *nominal) {
    if (!nominal->name.bytes) return has_noun(nominal);
    Slice name = nominal->name;
    if (consume_prefix(&name,"「") || consume_prefix(&name,"\"")) return true;
    if (!consume_suffix(&name,"さん")) (void)consume_suffix(&name,"氏");
    /* A bare name inside an attachment must not consume case-marked terms. */
    return opaque_japanese_noun(name);
}

static bool japanese_entity_single(Slice s, bool object, bool case_marked, const Clause *grammar, Entity *out) {
    *out = (Entity){0};
    if (japanese_nominal(s,object,case_marked,grammar,&out->head)) return true;
    if (!grammar->nominal_relations) return false;
    const size_t marker = strlen("の");
    Entity candidate = {0};
    for (size_t i = 1; i+marker < s.bytes; ++i) {
        Slice after = slice(s.text+i,s.bytes-i);
        if (!consume_prefix(&after,"の")) continue;
        Entity trial = {.relation=NOMINAL_GENITIVE};
        if (!japanese_nominal(slice(s.text,i),true,case_marked,grammar,&trial.related) ||
            !japanese_attachment(&trial.related) ||
            !japanese_nominal(after,object,case_marked,grammar,&trial.head) ||
            !has_noun(&trial.head) || trial.head.possessor) continue;
        if (candidate.relation != NOMINAL_SIMPLE) return false;
        candidate = trial;
    }
    if (candidate.relation == NOMINAL_SIMPLE) return false;
    *out = candidate;
    return true;
}

static bool japanese_entity_chained(Slice s, bool object, bool case_marked, const Clause *grammar,
                                    Entity *out, size_t depth) {
    *out = (Entity){0};
    if (japanese_nominal(s,object,case_marked,grammar,&out->head)) return true;
    if (!grammar->nominal_relations || depth >= ENTITY_NOMINAL_LIMIT-1u) return false;
    const size_t marker = strlen("の");
    Entity candidate = {0};
    for (size_t i = 1; i+marker < s.bytes; ++i) {
        Slice after = slice(s.text+i,s.bytes-i);
        if (!consume_prefix(&after,"の")) continue;
        Entity owner = {0}, trial = {0};
        Nominal head = {0};
        if (!japanese_entity_chained(slice(s.text,i),true,case_marked,grammar,&owner,depth+1u) ||
            !japanese_attachment(&owner.head) ||
            !japanese_nominal(after,object,case_marked,grammar,&head) ||
            !has_noun(&head) || head.possessor) continue;
        trial.head = head;
        if (!entity_attach_owner(&trial,&owner,NOMINAL_GENITIVE)) continue;
        if (candidate.relation != NOMINAL_SIMPLE) return false;
        candidate = trial;
    }
    if (candidate.relation == NOMINAL_SIMPLE) return false;
    *out = candidate;
    return true;
}

static bool japanese_entity(Slice s, bool object, bool case_marked, const Clause *grammar, Entity *out) {
    bool parsed=grammar->nominal_relation_chains ?
        japanese_entity_chained(s,object,case_marked,grammar,out,0u) :
        japanese_entity_single(s,object,case_marked,grammar,out);
    if (parsed) out->source=s;
    return parsed;
}

static bool english_nominal(Slice *terms, size_t count, size_t *cursor, bool object, const Clause *grammar,
                            Nominal *out) {
    if (*cursor >= count) return false;
    Slice s = terms[*cursor];
    const Pronoun *possessor = grammar->contextual ? consume_possessor(&s,true) : NULL;
    bool plural_det = folded(s,"these") || folded(s,"those");
    Determiner d = folded(s,"the") ? DET_DEFINITE : folded(s,"a") || folded(s,"an") ? DET_INDEFINITE :
                   folded(s,"this") || folded(s,"these") ? DET_THIS :
                   folded(s,"that") || folded(s,"those") ? DET_THAT : DET_NONE;
    if (grammar->lexical_entities && d == DET_NONE && folded(s,"one")) d = DET_ONE;
    if (possessor || d != DET_NONE) {
        if (++*cursor >= count) return false;
        s = terms[*cursor];
    }
    if (grammar->semantic_roles && d == DET_NONE && !possessor) {
        size_t name_width = english_name_width(terms,count,*cursor);
        if (name_width > 1u) {
            Slice last = terms[*cursor+name_width-1u];
            size_t name_bytes = (size_t)(last.text-s.text)+last.bytes;
            Slice name = slice(s.text,name_bytes);
            *out = (Nominal){.surface=name,.name=name};
            *cursor += name_width;
            return true;
        }
    }
    const Modifier *modifiers[ADJECTIVE_LIMIT];
    size_t used = 0;
    while (grammar->extended && used < ADJECTIVE_LIMIT &&
           (modifiers[used] = adjective_english(s,grammar->dictionary_modifiers))) {
        if (++*cursor >= count) return false;
        s = terms[*cursor];
        ++used;
    }
    if (grammar->semantic_roles && *cursor && d == DET_NONE && !possessor && !used && name_span(s)) {
        *out = (Nominal){.surface=s,.name=s};
        ++*cursor;
        return true;
    }
    bool demonstrative = d == DET_THIS || d == DET_THAT;
    size_t consumed = 1;
    bool matched = false;
    if (grammar->semantic_roles) {
        size_t max_width = count-*cursor;
        if (max_width > 6) max_width = 6;
        for (size_t width = max_width; width > 1; --width) {
            Slice last = terms[*cursor+width-1];
            Slice first = slice(s.text,(size_t)(last.text-s.text)+last.bytes);
            if (!noun_value(first,true,object,d,grammar,plural_det,out) || !out->candidates.count) continue;
            matched = true;
            consumed = width;
            break;
        }
    } else if (grammar->lexical_entities && object && count-*cursor > 1 &&
        (!grammar->verb || !verb_link(grammar) || grammar->adjunct)) {
        Slice last = terms[count-1];
        Slice phrase = slice(s.text,(size_t)(last.text-s.text)+last.bytes);
        matched = noun_value(phrase,true,object,d,grammar,plural_det,out) && out->lexical.entry;
        if (matched) consumed = count-*cursor;
    }
    if ((!matched && !noun_value(s,true,object,d,grammar,plural_det,out)) ||
        (plural_det && !out->plural && (grammar->noun_morphology || !out->candidates.count)) ||
        ((used || possessor) && !has_noun(out)) ||
        (grammar->contextual && demonstrative && plural_det != out->plural &&
         !(grammar->semantic_roles && plural_det && out->candidates.count))) return false;
    if (grammar->semantic_roles && plural_det) out->plural = true;
    out->possessor = possessor;
    out->expressed_determiner = d;
    for (size_t i = 0; i < used; ++i) out->adjectives[i] = modifiers[i];
    out->adjective_count = used;
    *cursor += consumed;
    return true;
}

static bool english_genitive_marker(Slice *term, bool *bare) {
    if (consume_suffix(term,"'s") || consume_suffix(term,"’s")) {
        *bare = false;
        return term->bytes != 0;
    }
    if (consume_suffix(term,"'") || consume_suffix(term,"’")) {
        *bare = true;
        return term->bytes && fold((unsigned char)term->text[term->bytes-1]) == 's';
    }
    return false;
}

static bool entity_prefix_single(Slice *terms, size_t count, size_t *cursor, bool object, const Clause *grammar,
                                 Entity *out) {
    *out = (Entity){0};
    if (!grammar->nominal_relations) return english_nominal(terms,count,cursor,object,grammar,&out->head);
    const size_t begin = *cursor;
    for (size_t i = begin; i+1 < count && i-begin < 8; ++i) {
        Slice saved = terms[i], base = saved;
        bool bare;
        if (!english_genitive_marker(&base,&bare)) continue;
        Entity trial = {.relation=NOMINAL_GENITIVE};
        size_t next = begin;
        terms[i] = base;
        bool found = english_nominal(terms,i+1,&next,true,grammar,&trial.related);
        terms[i] = saved;
        if (!found || next != i+1 || !attachable_nominal(&trial.related) ||
            (bare && !trial.related.plural && !trial.related.name.bytes)) continue;
        if (!english_nominal(terms,count,&next,object,grammar,&trial.head) ||
            !has_noun(&trial.head) || trial.head.possessor || trial.head.determiner != DET_NONE) continue;
        *out = trial;
        *cursor = next;
        return true;
    }
    if (!english_nominal(terms,count,cursor,object,grammar,&out->head)) return false;
    if (*cursor == count || !has_noun(&out->head) || out->head.possessor ||
        !folded(terms[*cursor],"of")) return true;
    size_t next = *cursor+1;
    if (!english_nominal(terms,count,&next,true,grammar,&out->related) ||
        !attachable_nominal(&out->related)) return false;
    out->relation = NOMINAL_OF;
    *cursor = next;
    return true;
}

static bool entity_prefix_chained(Slice *terms, size_t count, size_t *cursor, bool object,
                                  const Clause *grammar, Entity *out, size_t depth) {
    *out = (Entity){0};
    if (!grammar->nominal_relations)
        return english_nominal(terms,count,cursor,object,grammar,&out->head);
    if (*cursor >= count || depth >= ENTITY_NOMINAL_LIMIT) return false;
    const size_t begin = *cursor;
    for (size_t i = begin; i+1u < count && i-begin < 8u; ++i) {
        Slice saved = terms[i], base = saved;
        bool bare;
        if (!english_genitive_marker(&base,&bare)) continue;
        Entity owner = {0}, trial = {0};
        size_t owner_end = begin;
        terms[i] = base;
        bool found = entity_prefix_chained(terms,i+1u,&owner_end,true,grammar,&owner,depth+1u);
        terms[i] = saved;
        const Nominal *owner_head = entity_nominal_const(&owner,0u);
        if (!found || owner_end != i+1u || !owner_head || !attachable_nominal(owner_head) ||
            (bare && !owner_head->plural && !owner_head->name.bytes)) continue;
        size_t next = i+1u;
        if (!english_nominal(terms,count,&next,object,grammar,&trial.head) ||
            !has_noun(&trial.head) || trial.head.possessor || trial.head.determiner != DET_NONE ||
            !entity_attach_owner(&trial,&owner,NOMINAL_GENITIVE)) continue;
        *out = trial;
        *cursor = next;
        return true;
    }
    if (!english_nominal(terms,count,cursor,object,grammar,&out->head)) return false;
    if (*cursor == count || !has_noun(&out->head) || out->head.possessor ||
        !folded(terms[*cursor],"of")) return true;
    size_t next = *cursor+1u;
    Entity owner = {0};
    if (!entity_prefix_chained(terms,count,&next,true,grammar,&owner,depth+1u) ||
        !attachable_nominal(&owner.head) || !entity_attach_owner(out,&owner,NOMINAL_OF))
        return false;
    *cursor = next;
    return true;
}

static bool entity_prefix(Slice *terms, size_t count, size_t *cursor, bool object, const Clause *grammar,
                          Entity *out) {
    size_t begin=*cursor;
    bool parsed=grammar->nominal_relation_chains ?
        entity_prefix_chained(terms,count,cursor,object,grammar,out,0u) :
        entity_prefix_single(terms,count,cursor,object,grammar,out);
    if (parsed && *cursor>begin) {
        const Slice first=terms[begin],last=terms[*cursor-1u];
        if (first.text && last.text) {
            const char *end=last.text+last.bytes;
            out->source=(Slice){first.text,(size_t)(end-first.text)};
        }
    }
    return parsed;
}

static bool third_singular(const Entity *e) {
    return !e->head.plural && e->head.pronoun != &pronouns[P_I];
}

static size_t english_lemma_head_length(const char *lemma) {
    const char *space=lemma ? strchr(lemma,' ') : NULL;
    return space ? (size_t)(space-lemma) : lemma ? strlen(lemma) : 0u;
}

static bool english_multiword_lemma(const char *lemma) {
    return lemma && strchr(lemma,' ')!=NULL;
}

static bool folded_lemma_head(Slice word,const char *lemma) {
    return lemma && folded_bytes(word,lemma,english_lemma_head_length(lemma));
}

typedef enum {
    ENGLISH_FORM_THIRD_PERSON,
    ENGLISH_FORM_PAST_SIMPLE,
    ENGLISH_FORM_PROGRESSIVE
} EnglishFormKind;
enum {
    ENGLISH_INFLECTION_BASE = 1u << 0,
    ENGLISH_INFLECTION_THIRD_PERSON = 1u << 1,
    ENGLISH_INFLECTION_PAST_SIMPLE = 1u << 2,
    ENGLISH_INFLECTION_PROGRESSIVE = 1u << 3,
    ENGLISH_INFLECTION_PARTICIPLE = 1u << 4,
    ENGLISH_INFLECTION_ALL = (1u << 5) - 1u
};

static bool english_inflection_range(const Verb *verb, size_t *first, size_t *last) {
    size_t low=0u, high=sizeof verb_inflections/sizeof *verb_inflections;
    if (!verb || !verb->en || !verb->past) return false;
    while (low<high) {
        size_t middle=low+(high-low)/2u;
        int order=strcmp(verb_inflections[middle].base,verb->en);
        if (!order) order=strcmp(verb_inflections[middle].past,verb->past);
        if (order<0) low=middle+1u;
        else high=middle;
    }
    size_t end=low;
    while (end<sizeof verb_inflections/sizeof *verb_inflections &&
           !strcmp(verb_inflections[end].base,verb->en) &&
           !strcmp(verb_inflections[end].past,verb->past)) ++end;
    if (end==low) return false;
    *first=low;
    *last=end;
    return true;
}

static unsigned english_inflection_matches(Slice word,size_t first,size_t last,bool head,
                                           unsigned requested,unsigned *available) {
    unsigned matched=0u, present_forms=0u;
    for(size_t i=first;i<last;++i) {
        const VerbInflection *form=&verb_inflections[i];
        const char *values[]={form->base,form->third_person,form->past_simple,
                              form->progressive,form->participle};
        for(size_t kind=0;kind<5u;++kind) {
            unsigned bit=1u<<kind;
            if(!(requested&bit)) continue;
            const char *value=values[kind];
            if(!value) continue;
            present_forms|=bit;
            if(head ? folded_lemma_head(word,value) : folded(word,value)) matched|=bit;
        }
    }
    if(available) *available=present_forms;
    return matched;
}

static const char *english_inflection_value(const VerbInflection *form, EnglishFormKind kind) {
    if (kind==ENGLISH_FORM_THIRD_PERSON) return form->third_person;
    if (kind==ENGLISH_FORM_PAST_SIMPLE) return form->past_simple;
    return form->progressive;
}

static const char *english_inflection_form(const Verb *verb, EnglishFormKind kind) {
    size_t first,last;
    if (!english_inflection_range(verb,&first,&last)) return NULL;
    for (size_t i=first;i<last;++i) {
        const char *form=english_inflection_value(&verb_inflections[i],kind);
        if (form) return form;
    }
    return NULL;
}

static void english_finite(char out[ENGLISH_VERB_FORM_CAPACITY], const Verb *verb, Tense tense, bool third) {
    if (!verb || !verb->en || !verb->past) { out[0]='\0'; return; }
    if (tense == PAST) {
        memcpy(out,verb->past,strlen(verb->past)+1);
        return;
    }
    if (tense==PRESENT && third) {
        const char *indexed=english_inflection_form(verb,ENGLISH_FORM_THIRD_PERSON);
        if (indexed) {
            memcpy(out,indexed,strlen(indexed)+1u);
            return;
        }
    }
    size_t n=english_lemma_head_length(verb->en);
    memcpy(out,verb->en,n);
    out[n]='\0';
    if (tense!=PRESENT || !third) {
        memcpy(out+n,verb->en+n,strlen(verb->en+n)+1u);
        return;
    }
    char last = out[n-1], before = n > 1 ? out[n-2] : '\0';
    if (last == 'y' && !strchr("aeiou",before)) memcpy(out+n-1,"ies",4);
    else if (last == 'z' && (n < 2u || before != 'z')) memcpy(out+n,"zes",4);
    else if (last == 's' || last == 'x' || last == 'z' || last == 'o' ||
             (last == 'h' && (before == 'c' || before == 's'))) memcpy(out+n,"es",3);
    else memcpy(out+n,"s",2);
    size_t inflected=strlen(out);
    memcpy(out+inflected,verb->en+n,strlen(verb->en+n)+1u);
}

static void english_progressive(char out[ENGLISH_VERB_FORM_CAPACITY], const Verb *verb) {
    if (!verb || !verb->en || !verb->past) { out[0]='\0'; return; }
    const char *indexed=english_inflection_form(verb,ENGLISH_FORM_PROGRESSIVE);
    if (indexed) {
        memcpy(out,indexed,strlen(indexed)+1u);
        return;
    }
    const char *base = verb->en;
    size_t n=english_lemma_head_length(base);
    memcpy(out,base,n);
    out[n]='\0';
    bool ie_ending=n>=2 && base[n-2]=='i' && base[n-1]=='e';
    if (ie_ending) {
        memcpy(out+n-2,"ying",5);
        n+=2;
    } else if (n >= 2 && base[n-1] == 'e' && !strchr("eoy",base[n-2])) --n;
    else if (n >= 3 && !strchr("aeiouwxy",base[n-1]) &&
             strchr("aeiou",base[n-2]) && !strchr("aeiou",base[n-3])) {
        size_t past_head=english_lemma_head_length(verb->past);
        bool same_tail=!strcmp(base+n,verb->past+past_head);
        bool regular_double = same_tail && past_head == n+3 && !memcmp(verb->past,base,n) &&
                              verb->past[n] == base[n-1] && !strcmp(verb->past+n+1,"ed");
        size_t vowels = 0;
        for (size_t i = 0; i < n; ++i)
            if (strchr("aeiou",base[i]) && (!i || !strchr("aeiou",base[i-1]))) ++vowels;
        if (regular_double || vowels == 1) { out[n] = base[n-1]; ++n; }
    }
    if (!ie_ending) memcpy(out+n,"ing",4);
    size_t inflected=strlen(out);
    size_t base_head=english_lemma_head_length(base);
    memcpy(out+inflected,base+base_head,strlen(base+base_head)+1u);
}

static bool english_form_matches(const Verb *verb, Slice form, EnglishFormKind kind, bool head) {
    size_t first,last;
    if (english_inflection_range(verb,&first,&last)) {
        unsigned bit=kind==ENGLISH_FORM_THIRD_PERSON ? ENGLISH_INFLECTION_THIRD_PERSON :
                     kind==ENGLISH_FORM_PAST_SIMPLE ? ENGLISH_INFLECTION_PAST_SIMPLE :
                     ENGLISH_INFLECTION_PROGRESSIVE;
        unsigned available=0u;
        if(english_inflection_matches(form,first,last,head,bit,&available)&bit) return true;
        if(available&bit) return false;
    }
    if (!verb || !verb->en || !verb->past) return false;
    if (kind==ENGLISH_FORM_PAST_SIMPLE)
        return head ? folded_lemma_head(form,verb->past) : folded(form,verb->past);
    char generated[ENGLISH_VERB_FORM_CAPACITY];
    if (kind==ENGLISH_FORM_THIRD_PERSON) english_finite(generated,verb,PRESENT,true);
    else english_progressive(generated,verb);
    return head ? folded_lemma_head(form,generated) : folded(form,generated);
}

static const struct { const char *ending, *a, *i, *ta, *te, *e; } japanese_forms[] = {
    {"う","わ","い","った","って","え"},{"く","か","き","いた","いて","け"},
    {"ぐ","が","ぎ","いだ","いで","げ"},{"す","さ","し","した","して","せ"},
    {"つ","た","ち","った","って","て"},{"ぬ","な","に","んだ","んで","ね"},
    {"ぶ","ば","び","んだ","んで","べ"},{"む","ま","み","んだ","んで","め"},
    {"る","ら","り","った","って","れ"},{"る","","","た","て","れ"},
    {"する","し","し","した","して","すれ"},{"来る","来","来","来た","来て","来れ"},
    {"く","か","き","った","って","け"}
};

static bool japanese_passive_verb(Verb *out, char lemma[128], const Verb *verb) {
    if (!out || !lemma || !verb || !verb->ja ||
        (unsigned)verb->conjugation >= sizeof japanese_forms / sizeof *japanese_forms)
        return false;
    const char *ending = japanese_forms[verb->conjugation].ending;
    const char *passive = "れる";
    size_t verb_bytes = strlen(verb->ja), ending_bytes = strlen(ending);
    if (verb->conjugation == V_SURU) {
        ending = "する";
        ending_bytes = strlen(ending);
        passive = "される";
    } else if (verb->conjugation == V_KURU) {
        ending = "来る";
        ending_bytes = strlen(ending);
        passive = "来られる";
    } else if (verb->conjugation == V_ICHIDAN) {
        passive = "られる";
    } else {
        passive = NULL;
    }
    if (ending_bytes > verb_bytes ||
        memcmp(verb->ja + verb_bytes - ending_bytes, ending, ending_bytes)) return false;
    size_t stem_bytes = verb_bytes - ending_bytes;
    const char *row = passive ? "" : japanese_forms[verb->conjugation].a;
    size_t row_bytes = strlen(row), passive_bytes = passive ? strlen(passive) : strlen("れる");
    if (stem_bytes + row_bytes + passive_bytes >= 128u) return false;
    memcpy(lemma,verb->ja,stem_bytes);
    memcpy(lemma + stem_bytes,row,row_bytes);
    memcpy(lemma + stem_bytes + row_bytes,passive ? passive : "れる",passive_bytes);
    lemma[stem_bytes + row_bytes + passive_bytes] = '\0';
    *out = *verb;
    out->ja = lemma;
    out->conjugation = V_ICHIDAN;
    return true;
}

static void japanese_finite(char out[96], const Verb *verb, Tense tense, bool neg, bool polite, Mood mood) {
    MdWriter w = {out,0,96,true};
    const char *ending = japanese_forms[verb->conjugation].ending;
    if (mood != DIRECTIVE && !polite && !neg && tense != PAST) {
        md_write(&w,verb->ja);
        return;
    }
    size_t stem = strlen(verb->ja) - strlen(ending);
    memcpy(out,verb->ja,stem);
    out[stem] = '\0';
    w.len = stem;
    if (mood == DIRECTIVE && !neg) {
        md_write(&w,japanese_forms[verb->conjugation].te);
        md_write(&w,"ください");
    } else if (polite && mood != DIRECTIVE) {
        md_write(&w,japanese_forms[verb->conjugation].i);
        md_write(&w,tense == PAST ? neg ? "ませんでした" : "ました" : neg ? "ません" : "ます");
    } else if (neg) {
        md_write(&w,verb->conjugation == V_KURU ? "来" : japanese_forms[verb->conjugation].a);
        md_write(&w,mood == DIRECTIVE ? "ないでください" : tense == PAST ? "なかった" : "ない");
    } else md_write(&w,japanese_forms[verb->conjugation].ta);
}

static size_t japanese_prefix_length(const char *source,size_t bytes,const char *form,size_t best)
{
    size_t length=strlen(form);
    return length>best && length<=bytes && !memcmp(source,form,length) ? length : best;
}

static void japanese_join_form(char out[128],const char *stem,const char *ending)
{
    size_t stem_bytes=strlen(stem),ending_bytes=strlen(ending);
    out[0]='\0';
    if (stem_bytes+ending_bytes>=128u) return;
    memcpy(out,stem,stem_bytes);
    memcpy(out+stem_bytes,ending,ending_bytes);
    out[stem_bytes+ending_bytes]='\0';
}

static size_t japanese_imperative_forms(const Verb *verb,char forms[2][128])
{
    if (!verb || !verb->ja || (unsigned)verb->conjugation>=sizeof japanese_forms/sizeof *japanese_forms)
        return 0u;
    const char *ending=japanese_forms[verb->conjugation].ending;
    size_t verb_bytes=strlen(verb->ja),ending_bytes=strlen(ending);
    if (ending_bytes>verb_bytes || memcmp(verb->ja+verb_bytes-ending_bytes,ending,ending_bytes)) return 0u;
    size_t stem_bytes=verb_bytes-ending_bytes;
    char stem[128];
    if (stem_bytes>=sizeof stem) return 0u;
    memcpy(stem,verb->ja,stem_bytes);
    stem[stem_bytes]='\0';
    const char *suffixes[2]={NULL,NULL};
    if (verb->conjugation==V_SURU) { suffixes[0]="しろ"; suffixes[1]="せよ"; }
    else if (verb->conjugation==V_KURU) suffixes[0]="来い";
    else if (verb->conjugation==V_ICHIDAN) { suffixes[0]="ろ"; suffixes[1]="よ"; }
    else suffixes[0]=japanese_forms[verb->conjugation].e;
    size_t count=0u;
    for (size_t i=0;i<2u;++i) {
        if (!suffixes[i] || !*suffixes[i]) continue;
        if (verb->conjugation==V_KURU) {
            size_t bytes=strlen(suffixes[i]);
            if (bytes>=sizeof forms[count]) continue;
            memcpy(forms[count],suffixes[i],bytes+1u);
        } else japanese_join_form(forms[count],stem,suffixes[i]);
        if (forms[count][0]) ++count;
    }
    return count;
}

static const char *const japanese_te_complements[]={
    "いただけませんか","いただけますか","いただける",
    "もらえませんか","もらえますか","もらえる",
    "くださいませんか","ください","下さい","くれませんか","くれますか","くれ",
    "ほしい","欲しい"
};

static size_t japanese_te_complement_length(const char *source,size_t bytes,size_t prefix_bytes)
{
    if (prefix_bytes>bytes) return 0u;
    size_t best=0u,remaining=bytes-prefix_bytes;
    for (size_t i=0;i<sizeof japanese_te_complements/sizeof *japanese_te_complements;++i) {
        size_t suffix=strlen(japanese_te_complements[i]);
        if (suffix>best && suffix<=remaining &&
            !memcmp(source+prefix_bytes,japanese_te_complements[i],suffix)) best=suffix;
    }
    return best;
}

static size_t japanese_legacy_verb_prefix(const char *source,size_t bytes,const char *lemma,
                                          MdJapaneseVerbClass conjugation,size_t best)
{
    static const char *const suru_endings[]={
        "しませんでした","しませんか","しません","しました",
        "しますか","します","しない","する","しろ","せよ","しよう"
    };
    static const char *const masu_endings[]={"ませんか","ません","ました","ますか","ます"};
    static const char *const su_masu_endings[]={"しませんか","しません","しました","しますか","します"};
    static const char *const ku_masu_endings[]={"きませんか","きません","きました","きますか","きます"};
    size_t lemma_bytes=strlen(lemma);
    best=japanese_prefix_length(source,bytes,lemma,best);
    if (conjugation==V_SURU) {
        char form[128];
        for (size_t i=0;i<sizeof suru_endings/sizeof *suru_endings;++i) {
            japanese_join_form(form,lemma,suru_endings[i]);
            best=japanese_prefix_length(source,bytes,form,best);
        }
        japanese_join_form(form,lemma,"して");
        size_t te_bytes=strlen(form);
        best=japanese_prefix_length(source,bytes,form,best);
        if (te_bytes<=bytes && !memcmp(source,form,te_bytes)) {
            size_t suffix=japanese_te_complement_length(source,bytes,te_bytes);
            if (te_bytes+suffix>best) best=te_bytes+suffix;
        }
        return best;
    }
    if (lemma_bytes<3u) return best;
    size_t stem_bytes=lemma_bytes-3u;
    char stem[128],form[128];
    if (stem_bytes>=sizeof stem) return best;
    memcpy(stem,lemma,stem_bytes);
    stem[stem_bytes]='\0';
    const char *te=japanese_forms[conjugation].te;
    japanese_join_form(form,stem,te);
    size_t te_bytes=strlen(form);
    best=japanese_prefix_length(source,bytes,form,best);
    if (te_bytes<=bytes && !memcmp(source,form,te_bytes)) {
        size_t suffix=japanese_te_complement_length(source,bytes,te_bytes);
        if (te_bytes+suffix>best) best=te_bytes+suffix;
    }
    const char *const *masu=NULL;
    size_t masu_count=0u;
    if (conjugation==V_ICHIDAN) { masu=masu_endings; masu_count=sizeof masu_endings/sizeof *masu_endings; }
    else if (conjugation==V_SU) { masu=su_masu_endings; masu_count=sizeof su_masu_endings/sizeof *su_masu_endings; }
    else if (conjugation==V_KU) { masu=ku_masu_endings; masu_count=sizeof ku_masu_endings/sizeof *ku_masu_endings; }
    for (size_t i=0;i<masu_count;++i) {
        japanese_join_form(form,stem,masu[i]);
        best=japanese_prefix_length(source,bytes,form,best);
    }
    return best;
}

size_t md_language_japanese_verb_prefix(const char *source,size_t bytes,
                                        const char *lemma,MdJapaneseVerbClass conjugation,
                                        MdJapaneseVerbMatchMode mode)
{
    static const char *const godan_volitional[]={
        "おう","こう","ごう","そう","とう","のう","ぼう","もう","ろう"
    };
    if (!source || !bytes || !lemma || !*lemma ||
        (unsigned)conjugation>=MD_JAPANESE_VERB_CLASS_COUNT ||
        (unsigned)mode>MD_JAPANESE_VERB_MATCH_PRODUCTIVE) return 0;

    size_t base_match=japanese_prefix_length(source,bytes,lemma,0u);
    if (mode==MD_JAPANESE_VERB_MATCH_LEGACY_ACTION)
        return japanese_legacy_verb_prefix(source,bytes,lemma,conjugation,base_match);

    char base[128],form[128];
    size_t lemma_bytes=strlen(lemma),best=base_match;
    const char *ending=japanese_forms[conjugation].ending;
    if (conjugation==V_SURU) {
        japanese_join_form(base,lemma,"する");
        if (!base[0]) return best;
    } else {
        if (lemma_bytes>=sizeof base) return best;
        memcpy(base,lemma,lemma_bytes+1u);
    }
    Verb verb={.ja=base,.conjugation=conjugation};
    static const struct { Tense tense; bool negative, polite; } finite_forms[]={
        {PRESENT,false,false},{PAST,false,false},{PRESENT,true,false},{PAST,true,false},
        {PRESENT,false,true},{PAST,false,true},{PRESENT,true,true},{PAST,true,true}
    };
    for (size_t i=0;i<sizeof finite_forms/sizeof *finite_forms;++i) {
        japanese_finite(form,&verb,finite_forms[i].tense,finite_forms[i].negative,
                        finite_forms[i].polite,STATEMENT);
        best=japanese_prefix_length(source,bytes,form,best);
    }
    japanese_finite(form,&verb,PRESENT,false,false,DIRECTIVE);
    best=japanese_prefix_length(source,bytes,form,best);

    size_t base_bytes=strlen(base),ending_bytes=strlen(ending);
    if (ending_bytes>base_bytes || memcmp(base+base_bytes-ending_bytes,ending,ending_bytes)) return best;
    size_t stem_bytes=base_bytes-ending_bytes;
    char stem[128];
    memcpy(stem,base,stem_bytes);
    stem[stem_bytes]='\0';
    memcpy(form,base,stem_bytes);
    const char *te=japanese_forms[conjugation].te;
    size_t te_bytes=strlen(te);
    if (stem_bytes+te_bytes<sizeof form) {
        memcpy(form+stem_bytes,te,te_bytes);
        form[stem_bytes+te_bytes]='\0';
        size_t te_length=stem_bytes+te_bytes;
        best=japanese_prefix_length(source,bytes,form,best);
        if (te_length<=bytes && !memcmp(source,form,te_length)) {
            size_t complement_best=japanese_te_complement_length(source,bytes,te_length);
            if (complement_best) best=te_length+complement_best;
        }
    }

    for (unsigned past=0u;past<2u;++past)
        for (unsigned negative=0u;negative<2u;++negative)
            for (unsigned polite=0u;polite<2u;++polite) {
                japanese_progressive(form,&verb,past ? PAST : PRESENT,negative!=0u,polite!=0u);
                best=japanese_prefix_length(source,bytes,form,best);
            }

    const char *volitional=NULL;
    if (conjugation==V_SURU) volitional="しよう";
    else if (conjugation==V_KURU) volitional="来よう";
    else if (conjugation==V_ICHIDAN) volitional="よう";
    else {
        volitional=conjugation==V_IKU ? godan_volitional[V_KU] : godan_volitional[conjugation];
    }
    char imperatives[2][128];
    size_t imperative_count=japanese_imperative_forms(&verb,imperatives);
    for (size_t i=0;i<imperative_count;++i)
        best=japanese_prefix_length(source,bytes,imperatives[i],best);
    if (volitional && *volitional) {
        if (conjugation==V_KURU) {
            size_t length=strlen(volitional);
            if (length<sizeof form) memcpy(form,volitional,length+1u);
            else form[0]='\0';
        } else japanese_join_form(form,stem,volitional);
        best=japanese_prefix_length(source,bytes,form,best);
    }
    return best;
}

bool md_language_japanese_verb_frame(const char *surface,size_t bytes,
                                     char *english_lemma,size_t capacity,
                                     size_t *matched_bytes)
{
    if (!surface || !bytes || !english_lemma || !capacity || !matched_bytes) return false;
    const char *winner=NULL;
    size_t best=0u;
    bool unique=true;
    for (size_t table=0;table<2u;++table) {
        const Verb *inventory=table ? contextual_verbs : verbs;
        size_t count=table ? sizeof contextual_verbs/sizeof *contextual_verbs :
                             sizeof verbs/sizeof *verbs;
        for (size_t i=0;i<count;++i) {
            const Verb *verb=&inventory[i];
            if (!verb->en || !verb->ja || (verb->flags & VB_ENGLISH_ONLY)) continue;
            size_t match=md_language_japanese_verb_prefix(surface,bytes,verb->ja,
                            verb->conjugation,MD_JAPANESE_VERB_MATCH_PRODUCTIVE);
            if (!match || match<best) continue;
            if (match>best) {
                best=match;
                winner=verb->en;
                unique=true;
            } else if (strcmp(winner,verb->en)) unique=false;
        }
    }
    if (!winner || !unique) return false;
    size_t length=strlen(winner);
    if (length>=capacity) return false;
    memcpy(english_lemma,winner,length+1u);
    *matched_bytes=best;
    return true;
}

static bool exact_japanese_form(Slice surface, const char *form)
{
    size_t bytes=strlen(form);
    return surface.bytes==bytes && !memcmp(surface.text,form,bytes);
}

static bool japanese_content_form(const Verb *verb, Slice surface, bool *past, bool *negative)
{
    char form[128], te[128], auxiliary_form[128], compound[256];
    for (int tense=PRESENT;tense<=PAST;++tense) {
        for (unsigned neg=0;neg<2u;++neg) {
            for (unsigned polite=0;polite<2u;++polite) {
                japanese_finite(form,verb,(Tense)tense,neg!=0,polite!=0,STATEMENT);
                if (exact_japanese_form(surface,form)) {
                    *past=tense==PAST;
                    *negative=neg!=0;
                    return true;
                }
            }
        }
    }

    size_t base_bytes=strlen(verb->ja), ending_bytes=strlen(japanese_forms[verb->conjugation].ending);
    if (ending_bytes>base_bytes || memcmp(verb->ja+base_bytes-ending_bytes,
                                          japanese_forms[verb->conjugation].ending,ending_bytes)) return false;
    char stem[128];
    size_t stem_bytes=base_bytes-ending_bytes;
    if (stem_bytes>=sizeof stem) return false;
    memcpy(stem,verb->ja,stem_bytes);
    stem[stem_bytes]='\0';
    japanese_join_form(te,stem,japanese_forms[verb->conjugation].te);
    if (!te[0]) return false;

    Verb auxiliary={.ja="いる",.conjugation=V_ICHIDAN};
    for (int tense=PRESENT;tense<=PAST;++tense) {
        for (unsigned neg=0;neg<2u;++neg) {
            for (unsigned polite=0;polite<2u;++polite) {
                japanese_finite(auxiliary_form,&auxiliary,(Tense)tense,neg!=0,polite!=0,STATEMENT);
                int written=snprintf(compound,sizeof compound,"%s%s",te,auxiliary_form);
                if (written<0 || (size_t)written>=sizeof compound || !exact_japanese_form(surface,compound))
                    continue;
                *past=tense==PAST;
                *negative=neg!=0;
                return true;
            }
        }
    }
    return false;
}

static bool english_content_frame(const char *surface,size_t bytes,
                                  MdLanguageContentFrame *frame);

bool md_language_content_frame(const char *surface,size_t bytes,bool english,
                               MdLanguageContentFrame *frame)
{
    if (!surface || !bytes || !frame) return false;
    if (english) return english_content_frame(surface,bytes,frame);
    Slice form={surface,bytes};
    bool found=false, unique=true, selected_past=false, selected_negative=false;
    MdLanguageContentKind selected=MD_LANGUAGE_CONTENT_NONE;
    for (size_t table=0;table<2u;++table) {
        const Verb *inventory=table ? contextual_verbs : verbs;
        size_t count=table ? sizeof contextual_verbs/sizeof *contextual_verbs :
                             sizeof verbs/sizeof *verbs;
        for (size_t i=0;i<count;++i) {
            const Verb *verb=&inventory[i];
            unsigned flags=verb->flags & (VB_CONTENT_SPEECH|VB_CONTENT_BELIEF);
            bool candidate_past, candidate_negative;
            if (!verb->ja || !flags || flags==(VB_CONTENT_SPEECH|VB_CONTENT_BELIEF) ||
                !japanese_content_form(verb,form,&candidate_past,&candidate_negative)) continue;
            MdLanguageContentKind candidate=flags==VB_CONTENT_SPEECH ? MD_LANGUAGE_CONTENT_SPEECH :
                                                                          MD_LANGUAGE_CONTENT_BELIEF;
            if (!found) {
                selected=candidate;
                selected_past=candidate_past;
                selected_negative=candidate_negative;
                found=true;
            } else if (selected!=candidate || selected_past!=candidate_past ||
                       selected_negative!=candidate_negative) unique=false;
        }
    }
    if (!found || !unique) return false;
    *frame=(MdLanguageContentFrame){selected,selected_past,selected_negative,0u,bytes};
    return true;
}


static const char *copula(const Entity *e, Tense tense) {
    if (tense == PAST) return e->head.plural ? "were" : "was";
    return e->head.pronoun == &pronouns[P_I] ? "am" : e->head.plural ? "are" : "is";
}

static const char *japanese_predicate(const Predicate *p, Tense tense, bool neg, bool polite,
                                     char scratch[96]) {
    if (neg) {
        const char *base = tense == PAST ? p->past_negative : p->negative;
        if (!polite) return base;
        MdWriter w = {scratch,0,96,true};
        md_write(&w,base);
        md_write(&w,"です");
        return scratch;
    }
    if (polite) return tense == PAST ? p->polite_past : p->polite;
    return tense == PAST ? p->past : p->ja;
}

static const Modifier *predicate_quality(const Modifier *m) {
    if (!m) return NULL;
    for (size_t i = 0; i < sizeof(predicates)/sizeof(*predicates); ++i)
        if (!strcmp(m->en,predicates[i].en)) return NULL;
    return m;
}

static void japanese_quality(char out[96], const Modifier *quality, Tense tense,
                             bool neg, bool polite, Join dependent) {
    Slice stem = slice(quality->ja,strlen(quality->ja));
    bool inflecting = consume_suffix(&stem,"い");
    if (!inflecting) (void)consume_suffix(&stem,"な");
    memcpy(out,stem.text,stem.bytes);
    out[stem.bytes] = '\0';
    MdWriter writer = {out,stem.bytes,96,true};
    if (inflecting) {
        md_write(&writer,tense == PAST ? neg ? "くなかった" : "かった" : neg ? "くない" : "い");
        if (polite) md_write(&writer,"です");
    } else {
        const char *ending = tense == PAST ? neg ? "ではなかった" : polite ? "でした" : "だった" :
                             neg ? "ではない" : polite ? "です" :
                             dependent == JOIN_IF ? "" : dependent > JOIN_IF ? "な" : "だ";
        md_write(&writer,ending);
        if (neg && polite) md_write(&writer,"です");
    }
}

static const Verb state_change = {.en="become",.past="became",.ja="なる",.conjugation=V_RU};
static const Verb state_persist = {.en="remain",.past="remained",.ja="いる",.conjugation=V_ICHIDAN};
static const Predicate state_persist_copula = {NULL,"だ","だった","ではない","ではなかった","です","でした"};

static bool predicative_complement(const Clause *c, Slice *stem, bool *inflecting) {
    const char *word = c->predicate ? c->predicate->ja : c->quality ? c->quality->ja : NULL;
    if (!word) return false;
    *stem = slice(word,strlen(word));
    *inflecting = consume_suffix(stem,"い");
    return *inflecting || consume_suffix(stem,"だ") || consume_suffix(stem,"な");
}

static bool japanese_state_aspect(char out[96], const Clause *c, Tense tense, bool polite,
                                  Join dependent, bool verbal_persistence) {
    if (c->state_word && c->quality && !c->quality->ja) {
        if (c->state_aspect != STATE_CHANGE || !c->state_word->japanese_verb) return false;
        japanese_finite(out,c->state_word->japanese_verb,tense,c->negative,polite,STATEMENT);
        return true;
    }
    Slice stem;
    bool inflecting;
    if (!predicative_complement(c,&stem,&inflecting)) return false;
    if (stem.bytes >= 96u) return false;
    memcpy(out,stem.text,stem.bytes);
    out[stem.bytes] = '\0';
    MdWriter w = {out,stem.bytes,96,true};
    char aux[96];
    if (c->state_aspect == STATE_CHANGE) {
        md_write(&w,inflecting ? "く" : "に");
        japanese_finite(aux,&state_change,tense,c->negative,polite,STATEMENT);
        md_write(&w,aux);
    } else {
        md_write(&w,inflecting ? "いまま" : "なまま");
        if (verbal_persistence) {
            md_write(&w,"で");
            japanese_finite(aux,&state_persist,tense,c->negative,polite,STATEMENT);
            md_write(&w,aux);
        } else if (tense == PRESENT && !c->negative && !polite && dependent >= JOIN_IF) {
            if (dependent > JOIN_IF) md_write(&w,"な");
        } else {
            md_write(&w,japanese_predicate(&state_persist_copula,tense,c->negative,polite,aux));
        }
    }
    return w.ok;
}

static void japanese_position(char out[96], const Clause *c, Tense tense, bool polite) {
    static const Verb animated = {.ja="いる",.conjugation=V_ICHIDAN};
    static const Verb physical = {.ja="ある",.conjugation=V_RU};
    bool animate = c->placement_subject_types == POSITION_ANIMATE;
    if (!animate && c->negative && !polite) {
        const char *form = tense == PAST ? "なかった" : "ない";
        memcpy(out,form,strlen(form)+1u);
        return;
    }
    japanese_finite(out,animate ? &animated : &physical,tense,c->negative,polite,STATEMENT);
}

static void japanese_te_form(char out[96], const Verb *verb) {
    japanese_finite(out,verb,PAST,false,false,STATEMENT);
    size_t bytes = strlen(out);
    const char *ending = out+bytes-strlen("た");
    memcpy(out+bytes-strlen("た"),!strcmp(ending,"だ") ? "で" : "て",sizeof("て"));
}

static bool japanese_imperative_suffix(Slice *source,const Verb *verb)
{
    char forms[2][128];
    size_t count=japanese_imperative_forms(verb,forms);
    for (size_t i=0;i<count;++i) {
        Slice trial=*source;
        if (!consume_suffix(&trial,forms[i])) continue;
        *source=trial;
        return true;
    }
    return false;
}

static const char *japanese_progressive_suffix(Tense tense, bool neg, bool polite) {
    if (polite) return tense == PAST ? (neg ? "いませんでした" : "いました") : (neg ? "いません" : "います");
    return tense == PAST ? (neg ? "いなかった" : "いた") : (neg ? "いない" : "いる");
}

static void japanese_progressive(char out[96], const Verb *verb, Tense tense, bool neg, bool polite) {
    japanese_te_form(out,verb);
    MdWriter writer = {out,strlen(out),96,true};
    md_write(&writer,japanese_progressive_suffix(tense,neg,polite));
}

static bool japanese_teiru(const Clause *c) {
    return c->progressive || c->verbal_kind == VERBAL_RESULT_STATE ||
           (c->perfect && (c->negative || c->tense == PAST ||
                           c->verbal_kind == VERBAL_DURATIVE_STATE));
}

static void japanese_ability(char out[96], const Verb *verb, bool neg, bool polite) {
    Slice base = slice(verb->ja,strlen(verb->ja));
    bool compound = verb->conjugation == V_SURU && consume_suffix(&base,"する");
    memcpy(out,base.text,base.bytes);
    out[base.bytes] = '\0';
    MdWriter writer = {out,base.bytes,96,true};
    if (!compound) md_write(&writer,"ことが");
    md_write(&writer,neg ? polite ? "できません" : "できない" : polite ? "できます" : "できる");
}

static bool japanese_passive_ability(char out[96], const Verb *verb, Tense tense,
                                     bool neg, bool polite) {
    Verb passive = {0}, ability = {.ja="できる",.conjugation=V_ICHIDAN};
    char lemma[128], ending[96];
    if (!japanese_passive_verb(&passive,lemma,verb)) return false;
    japanese_finite(ending,&ability,tense,neg,polite,STATEMENT);
    MdWriter writer = {out,0,96,true};
    md_write(&writer,passive.ja);
    md_write(&writer,"ことが");
    md_write(&writer,ending);
    return writer.ok;
}

static bool inflected_condition(Join form) { return form == FORM_TARA || form == FORM_BA; }

static bool replace_japanese_ending(char out[96], const char *ending, const char *replacement) {
    Slice prefix = slice(out,strlen(out));
    if (!consume_suffix(&prefix,ending)) return false;
    size_t bytes = strlen(replacement);
    if (prefix.bytes + bytes >= 96u) return false;
    memcpy(out+prefix.bytes,replacement,bytes+1);
    return true;
}

/* Return the predicative part before -ra or -ba. The -ta form used
   to construct -tara places no past-time assertion in the clause. */
static bool japanese_conditional(char out[96], const Clause *c, Join form, bool polite) {
    Tense shape = form == FORM_TARA ? PAST : PRESENT;
    if (c->place) {
        japanese_position(out,c,shape,polite);
    } else if (c->state_aspect != STATE_STATIC) {
        if (!japanese_state_aspect(out,c,shape,polite,JOIN_NONE,false)) return false;
    } else if (c->predicate) {
        const char *word = japanese_predicate(c->predicate,shape,c->negative,polite,out);
        if (word != out) memcpy(out,word,strlen(word)+1);
    } else if (c->quality) {
        if (!c->quality->ja && c->state_word)
            japanese_progressive(out,c->state_word->japanese_verb,shape,c->negative,polite);
        else japanese_quality(out,c->quality,shape,c->negative,polite,JOIN_NONE);
    } else if (japanese_teiru(c)) {
        japanese_progressive(out,c->verb,shape,c->negative,polite);
    } else if (c->ability) {
        japanese_ability(out,c->verb,c->negative,polite);
        if (form == FORM_TARA) {
            return polite
                ? replace_japanese_ending(out,c->negative ? "ません" : "ます",
                                           c->negative ? "ませんでした" : "ました")
                : replace_japanese_ending(out,c->negative ? "ない" : "る",
                                           c->negative ? "なかった" : "た");
        }
    } else {
        if (!c->verb) return false;
        japanese_finite(out,c->verb,shape,c->negative,polite,STATEMENT);
        if (form == FORM_BA && !c->negative) {
            Conjugation group = c->verb->conjugation;
            return replace_japanese_ending(out,japanese_forms[group].ending,japanese_forms[group].e);
        }
    }
    if (form == FORM_TARA) {
        Slice text = slice(out,strlen(out));
        return consume_suffix(&text,"た") || consume_suffix(&text,"だ");
    }
    if (c->negative) {
        return replace_japanese_ending(out,"ではない","でなけれ") ||
               replace_japanese_ending(out,"ない","なけれ");
    }
    /* Non-verbal predicates use a copular or adjectival ending. The
       progressive and ability auxiliaries here have an ichidan ending. */
    return replace_japanese_ending(out,"だ","であれ") ||
           replace_japanese_ending(out,"る","れ") ||
           replace_japanese_ending(out,"い","けれ");
}

static bool alternate_japanese_condition(char out[96], Join form) {
    if (form == FORM_TARA) return replace_japanese_ending(out,"ではなかった","でなかった");
    return replace_japanese_ending(out,"であれ","なら") ||
           replace_japanese_ending(out,"でなけれ","ではなけれ");
}

static bool ambient_clause(const Clause *c) {
    return c->verb && (c->verb->flags & VB_AMBIENT) != 0u;
}

static Verb verb_argument_frame(const Clause *clause) {
    if (!clause || !clause->verb) return (Verb){0};
    Verb frame = *clause->verb;
    if (!clause->verb_argument_profiles || !frame.en) return frame;
    VerbRoleProfile selected_profile={0};
    const VerbRoleProfile *profile=NULL;
    if (clause->contextual_verb_profiles) {
        if (frame.generated_argument_profile) {
            frame.roles &= ARG_DIRECT;
            frame.link=NULL;
            frame.subject_types=0u;
            frame.object_types=0u;
            frame.link_types=0u;
            frame.double_object=false;
        }
        const ContextualVerbRoleProfile *contextual=contextual_verb_role_profile(&frame);
        if (contextual) {
            selected_profile=(VerbRoleProfile){contextual->en,contextual->link,
                contextual->roles,contextual->subject_types,contextual->object_types,
                contextual->link_types,contextual->double_object};
            profile=&selected_profile;
        }
    } else profile = verb_role_profile(frame.en);
    if (!profile) return frame;
    if (!frame.subject_types) frame.subject_types = profile->subject_types;
    else if (clause->verb_profile_type_refinement && profile->subject_types) {
        unsigned overlap=frame.subject_types & profile->subject_types;
        if (overlap) frame.subject_types=overlap;
    }
    if (!frame.object_types) frame.object_types = profile->object_types;
    else if (clause->verb_profile_type_refinement && profile->object_types) {
        unsigned overlap=frame.object_types & profile->object_types;
        if (overlap) frame.object_types=overlap;
    }
    const unsigned linked = ARG_DESTINATION|ARG_RECIPIENT|ARG_SITE|ARG_INTERLOCUTOR|ARG_SOURCE;
    if (!(frame.roles & linked)) {
        frame.roles |= profile->roles;
        if (profile->roles & ARG_RECIPIENT) {
            frame.link = profile->link;
            frame.link_types = profile->link_types;
            frame.double_object = profile->double_object;
        }
    } else if ((clause->verb_profile_link_constraints || clause->verb_profile_type_refinement) &&
               (frame.roles & linked) == (profile->roles & linked) &&
               (frame.roles & linked) != 0u && frame.link && profile->link &&
               !strcmp(frame.link,profile->link)) {
        if (!frame.link_types) frame.link_types=profile->link_types;
        else if (clause->verb_profile_type_refinement && profile->link_types) {
            unsigned overlap=frame.link_types & profile->link_types;
            if (overlap) frame.link_types=overlap;
        }
    }
    return frame;
}

static const char *verb_link(const Clause *clause) {
    return verb_argument_frame(clause).link;
}

static unsigned linked_role(const Clause *clause) {
    Verb frame = verb_argument_frame(clause);
    return frame.roles & (ARG_DESTINATION|ARG_RECIPIENT|ARG_SITE);
}

static unsigned entity_types(const Nominal *entity) {
    if (entity->sense) return entity->sense_types;
    if (entity->noun) return entity->noun->types;
    if (entity->candidates.count) {
        unsigned types = entity->candidates.incomplete_types;
        for (size_t i = 0; i < entity->candidates.count; ++i) types |= entity->candidates.items[i].types;
        return types;
    }
    if (entity->pronoun && entity->pronoun != &pronouns[P_IT] &&
        entity->pronoun != &pronouns[P_THEY]) return MD_SEM_PERSON;
    Slice name = entity->name;
    if (consume_suffix(&name,"さん") || consume_suffix(&name,"氏")) return MD_SEM_PERSON;
    return MD_SEM_OTHER;
}

static bool fits_role(const Nominal *e, unsigned allowed) {
    if (!allowed || (!attachable_nominal(e) && !e->pronoun)) return true;
    unsigned types = entity_types(e);
    return (types & (allowed|MD_SEM_OTHER)) != 0;
}

typedef struct { unsigned types, refined_types, subtypes; bool strict; } RoleConstraint;
typedef enum { ROLE_EXCLUDED, ROLE_UNPROVED, ROLE_MATCH } RoleMatch;

static RoleConstraint clause_role(const Clause *clause, size_t role) {
    if (role >= 4u) {
        if (role >= clause_entity_count(clause)) return (RoleConstraint){0};
        const ArgumentRelation *relation = argument_relation(clause->arguments[role-4u].role);
        return (RoleConstraint){.types=relation ? relation->types : 0};
    }
    if (role == 3 || (clause->place && role == 2)) return (RoleConstraint){.types=PLACE_TYPES};
    if (clause->place && role == 0) return (RoleConstraint){.types=clause->placement_subject_types};
    if (clause->predicative_sense && role == 0) {
        const PredicativeSense *sense = clause->predicative_sense;
        if (!clause->predicative_unbound) return (RoleConstraint){.types=sense->japanese_subjects};
        unsigned types = 0;
        for (size_t i = 0; i < sizeof(predicative_senses)/sizeof(*predicative_senses); ++i)
            if (!strcmp(sense->surface.en,predicative_senses[i].surface.en))
                types |= predicative_senses[i].english_subjects;
        return (RoleConstraint){.types=types};
    }
    if (clause->state_word && !clause->observations && role == 0)
        return (RoleConstraint){.types=POSITION_ANIMATE};
    if (!clause->semantic_roles || !clause->verb) return (RoleConstraint){0};
    Verb frame = verb_argument_frame(clause);
    unsigned subject_types=frame.subject_types;
    unsigned object_types=frame.object_types;
    unsigned flags = clause->argument_subtypes ? frame.flags : 0u;
    if (role == 0)
        return (RoleConstraint){.types=subject_types,.refined_types=MD_SEM_ARTIFACT,
                                .subtypes=(flags & VB_SUBJECT_CONVEYANCE) ? MD_FINE_CONVEYANCE : 0u};
    if (role == 1) return (RoleConstraint){.types=object_types};
    unsigned types = frame.link_types;
    if (flags & VB_LINK_BOARDABLE) {
        if (clause->japanese_entry)
            return (RoleConstraint){.types=types|MD_SEM_ANIMAL,.refined_types=MD_SEM_ARTIFACT|MD_SEM_ANIMAL,
                                    .subtypes=MD_FINE_BOARDABLE|MD_FINE_ENTERABLE|MD_FINE_MOUNTABLE};
        return (RoleConstraint){.types=types,.refined_types=MD_SEM_ARTIFACT,.subtypes=MD_FINE_BOARDABLE};
    }
    if (flags & VB_ENTRY_ENCLOSED)
        return (RoleConstraint){.types=types,.refined_types=MD_SEM_ARTIFACT,.subtypes=MD_FINE_ENTERABLE};
    if (flags & VB_ENTRY_MOUNTED)
        return (RoleConstraint){.types=types,.refined_types=MD_SEM_ARTIFACT|MD_SEM_ANIMAL,
                                .subtypes=MD_FINE_MOUNTABLE|MD_FINE_BOARDABLE};
    return (RoleConstraint){.types=types};
}

static RoleConstraint clause_argument(const Clause *clause, size_t role) {
    RoleConstraint allowed = clause_role(clause,role);
    allowed.strict = clause->strict_role_proof;
    return allowed;
}

static RoleMatch subtype_match(RoleConstraint allowed, unsigned supported, unsigned excluded) {
    if (supported & allowed.subtypes) return ROLE_MATCH;
    return (excluded & allowed.subtypes) == allowed.subtypes ? ROLE_EXCLUDED : ROLE_UNPROVED;
}

static RoleMatch reading_match(const MdSense *reading, RoleConstraint allowed) {
    if (!allowed.types) return ROLE_MATCH;
    unsigned taxonomy = allowed.strict ? md_senses_reading_taxonomy(reading) : 0u;
    unsigned types = md_senses_reconcile_role_types(reading->types,taxonomy);
    unsigned matching = types & allowed.types;
    if (!taxonomy && allowed.strict && !allowed.subtypes &&
        md_senses_role_needs_taxonomy(types,allowed.types)) return ROLE_UNPROVED;
    if (!matching) return types & MD_SEM_OTHER ?
                          (allowed.subtypes ? ROLE_UNPROVED : ROLE_MATCH) : ROLE_EXCLUDED;
    if (!allowed.subtypes || (matching & ~allowed.refined_types)) return ROLE_MATCH;
    uint32_t excluded = 0;
    unsigned supported = allowed.subtypes & (MD_FINE_ENTERABLE|MD_FINE_MOUNTABLE) ?
                         md_senses_entry_roles_for(reading,allowed.subtypes,&excluded) :
                         md_senses_fine_roles(reading,&excluded);
    return subtype_match(allowed,supported,excluded);
}

static RoleMatch nominal_argument_match(const Nominal *entity, RoleConstraint allowed) {
    bool attested = allowed.strict && allowed.types && (entity->candidates.count || entity->sense);
    if (!attested && !fits_role(entity,allowed.types)) return ROLE_EXCLUDED;
    if ((!attested && !allowed.subtypes) || (!attachable_nominal(entity) && !entity->pronoun)) return ROLE_MATCH;
    if (attested && entity->sense && !entity->sense_established && !allowed.subtypes) {
        /* The previous frame may already have excluded some readings. Match
           the surviving types without reopening the original candidate set. */
        unsigned selected = entity->sense_types;
        if (!selected || (selected & MD_SEM_OTHER)) return ROLE_UNPROVED;
        if (!(selected & allowed.types)) return ROLE_EXCLUDED;
        return (selected & ~allowed.types) ? ROLE_UNPROVED : ROLE_MATCH;
    }
    /* The Japanese plural personal form carries information that English
       'they' does not supply before an antecedent is established. */
    if (entity->japanese_source && entity->pronoun == &pronouns[P_THEY])
        return (allowed.types & MD_SEM_PERSON) ? ROLE_MATCH : ROLE_EXCLUDED;
    unsigned matching = entity_types(entity) & allowed.types;
    if (entity->noun) {
        if (matching & ~allowed.refined_types) return ROLE_MATCH;
        uint32_t excluded = 0;
        unsigned supported = allowed.subtypes & (MD_FINE_ENTERABLE|MD_FINE_MOUNTABLE) ?
                             md_senses_synset_entry_roles(entity->noun->synset,&excluded) :
                             md_senses_synset_fine_roles(entity->noun->synset,&excluded);
        return subtype_match(allowed,supported,excluded);
    }
    if (entity->sense_established && entity->sense) return reading_match(entity->sense,allowed);
    const MdSenseSet *candidates = &entity->candidates;
    RoleMatch first = ROLE_UNPROVED;
    if (!candidates->count) return (matching & ~allowed.refined_types) ? ROLE_MATCH : ROLE_UNPROVED;
    if (candidates->incomplete && (!candidates->incomplete_types ||
        (candidates->incomplete_types & (allowed.types|MD_SEM_OTHER)))) return ROLE_UNPROVED;
    for (size_t i = 0; i < candidates->count; ++i) {
        RoleMatch result = reading_match(&candidates->items[i],allowed);
        if (result == ROLE_UNPROVED || (i && result != first)) return ROLE_UNPROVED;
        first = result;
    }
    return first;
}

static RoleMatch argument_match(const Entity *entity, RoleConstraint allowed) {
    return nominal_argument_match(&entity->head,allowed);
}

static bool select_role_name(Entity *entity, RoleConstraint allowed) {
    Nominal *nominal=&entity->head;
    RoleMatch match=nominal_argument_match(nominal,allowed);
    /* Keep a capitalized participant as a name when the lexicon has common readings. */
    bool named_participant=!nominal->japanese_source && nominal->surface.bytes &&
        nominal->surface.text[0]>='A' && nominal->surface.text[0]<='Z' &&
        (allowed.types & (MD_SEM_PERSON|MD_SEM_ANIMAL|MD_SEM_ORGANIZATION));
    if ((match!=ROLE_EXCLUDED && !named_participant) ||
        entity->relation!=NOMINAL_SIMPLE ||
        (!nominal->candidates.count && !(named_participant && (nominal->noun || nominal->lexical.entry))) ||
        nominal->candidates.incomplete ||
        ((nominal->noun || nominal->lexical.entry) && !named_participant) || nominal->sense || nominal->plural ||
        nominal->determiner!=DET_NONE || nominal->expressed_determiner!=DET_NONE ||
        nominal->possessor || nominal->adjective_count || !name_span(nominal->surface)) return false;
    Nominal name={.surface=nominal->surface,.name=nominal->surface,.japanese_source=nominal->japanese_source};
    if (nominal_argument_match(&name,allowed)==ROLE_EXCLUDED) return false;
    *nominal=name;
    return true;
}

static bool linked_place(const Clause *c, unsigned role) {
    if (c->place) return true;
    if (role == ARG_SITE) return true;
    Verb frame = verb_argument_frame(c);
    return role == ARG_DESTINATION && c->verb &&
           (frame.link_types & (MD_SEM_LOCATION|MD_SEM_ARTIFACT)) &&
           !(c->verb->flags & (VB_LINK_BOARDABLE|VB_ENTRY_ENCLOSED|VB_ENTRY_MOUNTED));
}

static bool locative_uncontested(const Clause *c) {
    if (c->locative == LOCATIVE_LOCATION) return !present(&c->location) && !present(&c->site);
    if (c->locative == LOCATIVE_SITE)
        return !present(&c->site) && (!linked_place(c,c->adjunct) || !present(&c->location));
    return true;
}

static bool clause_roles_match(Clause *clause) {
    if (!clause->semantic_roles) return true;
    Clause resolved=*clause;
    Entity *fixed[] = {&resolved.subject,&resolved.object,&resolved.location,&resolved.site};
    for (size_t i = 0; i < sizeof(fixed)/sizeof(*fixed); ++i)
        if (!select_role_name(fixed[i],clause_argument(&resolved,i)) &&
            argument_match(fixed[i],clause_argument(&resolved,i)) == ROLE_EXCLUDED) return false;
    for (size_t i = 0; i < resolved.argument_count; ++i)
        if (!select_role_name(&resolved.arguments[i].entity,clause_argument(&resolved,4u+i)) &&
            argument_match(&resolved.arguments[i].entity,clause_argument(&resolved,4u+i)) == ROLE_EXCLUDED)
            return false;
    *clause=resolved;
    return true;
}

static unsigned missing_roles(const Clause *c) {
    unsigned adjunct = c->adjunct;
    if (adjunct & (adjunct - 1u)) adjunct = 0u;
    unsigned supplied = (present(&c->object) ? ARG_DIRECT : 0u) | adjunct;
    for (size_t i = 0; i < c->argument_count; ++i) supplied |= c->arguments[i].role;
    return c->verb ? c->verb->required & ~supplied : 0;
}

typedef struct {
    unsigned roles, excluded_readings, role_specificity;
    unsigned contextual_roles;
    bool incomplete;
} ClauseEvidence;

typedef struct {
    Clause best;
    unsigned missing;
    ClauseEvidence evidence;
    bool provisional_role_selection;
    bool found, ambiguous;
} ClauseChoice;

static bool contextual_role_supported(const Clause *clause, size_t role);
static unsigned contextual_omission_evidence(const Clause *clause, unsigned *missing);

static unsigned clause_choice_missing(const Clause *clause) {
    unsigned absent = missing_roles(clause);
    return (clause->mood != DIRECTIVE && !ambient_clause(clause) && !clause->passive_voice &&
            !present(&clause->subject) ? 1u : 0u) +
           ((absent & ARG_DIRECT) ? 1u : 0u) + ((absent & ~ARG_DIRECT) ? 1u : 0u);
}

static unsigned clause_role_specificity(RoleConstraint allowed)
{
    if (!allowed.types || (allowed.types&MD_SEM_OTHER)) return 0u;
    unsigned types=allowed.types, count=0u;
    while (types) { types&=types-1u; ++count; }
    return count<11u ? 11u-count : 0u;
}

static void clause_evidence_add(ClauseEvidence *evidence,const Entity *entity,RoleConstraint allowed)
{
    if (!evidence || !entity || !present(entity) || !allowed.types) return;
    const Nominal *nominal=&entity->head;
    if (nominal->candidates.count) {
        const MdSenseSet *candidates=&nominal->candidates;
        if (candidates->incomplete && (!candidates->incomplete_types ||
            (candidates->incomplete_types & (allowed.types|MD_SEM_OTHER)))) evidence->incomplete=true;
        unsigned compatible=0u, excluded=0u;
        for (size_t i=0;i<candidates->count;++i) {
            const MdSense *reading=&candidates->items[i];
            RoleMatch match=reading_match(reading,allowed);
            if (match==ROLE_UNPROVED) { evidence->incomplete=true; continue; }
            if (match==ROLE_EXCLUDED) { ++excluded; continue; }
            if ((reading->types&MD_SEM_OTHER) && !(reading->types&allowed.types)) {
                evidence->incomplete=true;
                if (reading->types&~MD_SEM_OTHER) ++excluded;
                continue;
            }
            uint32_t taxonomy=allowed.strict ? md_senses_reading_taxonomy(reading) : 0u;
            unsigned types=md_senses_reconcile_role_types(reading->types,taxonomy);
            if (!(types & allowed.types)) return;
            ++compatible;
        }
        if (compatible) {
            ++evidence->roles;
            evidence->excluded_readings+=excluded;
            evidence->role_specificity+=clause_role_specificity(allowed);
        }
        return;
    }
    unsigned types=entity_types(nominal);
    if ((types & allowed.types & ~MD_SEM_OTHER) && argument_match(entity,allowed)==ROLE_MATCH) {
        ++evidence->roles;
        evidence->role_specificity+=clause_role_specificity(allowed);
    }
}

static ClauseEvidence clause_choice_evidence(const Clause *clause)
{
    ClauseEvidence evidence={0};
    if (!clause || !clause->contextual_verb_selection) return evidence;
    const Entity *fixed[]={&clause->subject,&clause->object,&clause->location,&clause->site};
    for (size_t role=0;role<sizeof fixed/sizeof *fixed;++role)
        clause_evidence_add(&evidence,fixed[role],clause_argument(clause,role));
    for (size_t i=0;i<clause->argument_count;++i)
        clause_evidence_add(&evidence,&clause->arguments[i].entity,clause_argument(clause,4u+i));
    for (size_t role=0;role<clause_entity_count(clause);++role)
        if (contextual_role_supported(clause,role)) ++evidence.contextual_roles;
    return evidence;
}

static bool same_slice_occurrence(Slice left,Slice right)
{
    return left.text==right.text && left.bytes==right.bytes;
}

static bool same_optional_text(const char *left,const char *right)
{
    return left==right || (left && right && !strcmp(left,right));
}

static bool same_entity_candidate(const Entity *left,const Entity *right)
{
    if (present(left)!=present(right)) return false;
    if (!present(left)) return true;
    size_t count=entity_nominal_count(left);
    if (count!=entity_nominal_count(right) || left->relation!=right->relation ||
        left->outer_count!=right->outer_count || left->definite_reference!=right->definite_reference ||
        !same_slice_occurrence(entity_source(left),entity_source(right))) return false;
    for (size_t i=0;i<count;++i)
        if (entity_relation(left,i) != entity_relation(right,i)) return false;
    return true;
}

static int clause_evidence_compare(ClauseEvidence left,ClauseEvidence right)
{
    if (left.roles!=right.roles) return left.roles>right.roles ? 1 : -1;
    if (left.contextual_roles!=right.contextual_roles)
        return left.contextual_roles>right.contextual_roles ? 1 : -1;
    if (left.excluded_readings!=right.excluded_readings)
        return left.excluded_readings>right.excluded_readings ? 1 : -1;
    if (left.role_specificity!=right.role_specificity)
        return left.role_specificity>right.role_specificity ? 1 : -1;
    if (left.incomplete!=right.incomplete) return left.incomplete ? -1 : 1;
    return 0;
}

static bool same_clause_candidate(const Clause *a, const Clause *b) {
    if (a->verb != b->verb || a->predicate != b->predicate || a->quality != b->quality ||
        a->state_word != b->state_word || a->predicative_sense != b->predicative_sense ||
        !same_entity_candidate(&a->subject,&b->subject) || !same_entity_candidate(&a->object,&b->object) ||
        !same_entity_candidate(&a->location,&b->location) || !same_entity_candidate(&a->site,&b->site) ||
        a->argument_count != b->argument_count) return false;
    bool matched[CLAUSE_ARGUMENT_LIMIT] = {false};
    for (size_t i=0;i<a->argument_count;++i) {
        bool found=false;
        for (size_t j=0;j<b->argument_count;++j) {
            if (matched[j] || b->arguments[j].role!=a->arguments[i].role ||
                b->arguments[j].possible_roles!=a->arguments[i].possible_roles ||
                !same_entity_candidate(&a->arguments[i].entity,&b->arguments[j].entity)) continue;
            matched[j]=true;
            found=true;
            break;
        }
        if (!found) return false;
    }
    return a->passive_voice == b->passive_voice &&
           same_optional_text(a->site_link,b->site_link) &&
           same_optional_text(a->passive_participle,b->passive_participle) &&
           same_optional_text(a->topic_location_particle,b->topic_location_particle) &&
           same_optional_text(a->location_marker,b->location_marker) &&
           same_slice_occurrence(a->finite_surface,b->finite_surface) &&
           same_slice_occurrence(a->opaque_predicate,b->opaque_predicate) &&
           same_slice_occurrence(a->time_surface,b->time_surface) &&
           same_slice_occurrence(a->interaction_subject,b->interaction_subject) &&
           same_slice_occurrence(a->interaction_object,b->interaction_object) &&
           same_slice_occurrence(a->interaction_counterpart,b->interaction_counterpart) &&
           a->state_aspect == b->state_aspect && a->place == b->place &&
           a->locative == b->locative && a->placement_subject_types == b->placement_subject_types &&
           a->time == b->time && a->tense == b->tense && a->mood == b->mood &&
           a->adjunct == b->adjunct && a->negative == b->negative &&
           a->site_topic == b->site_topic && a->verbal_kind == b->verbal_kind &&
           a->stated_location == b->stated_location && a->stated_site == b->stated_site &&
           a->ability == b->ability && a->progressive == b->progressive && a->perfect == b->perfect &&
           a->future_auxiliary == b->future_auxiliary && a->fronted_time == b->fronted_time &&
           a->fronted_site == b->fronted_site && a->temporal_evidence == b->temporal_evidence &&
           a->ambiguous_tense == b->ambiguous_tense && a->explicit_hypothesis == b->explicit_hypothesis &&
           a->time_question == b->time_question && a->reason_question == b->reason_question &&
           a->manner_question == b->manner_question && a->manner == b->manner &&
           a->predicative_aspect == b->predicative_aspect &&
           a->predicative_unbound == b->predicative_unbound;
}

static bool same_verb_predicate(const Verb *left,const Verb *right) {
    return left==right || (left && right && left->en && right->en && !strcmp(left->en,right->en));
}

static bool clause_choice_consider(ClauseChoice *choice, const Clause *candidate) {
    unsigned missing = clause_choice_missing(candidate);
    ClauseEvidence evidence=clause_choice_evidence(candidate);
    unsigned contextual_missing=missing;
    evidence.contextual_roles+=contextual_omission_evidence(candidate,&contextual_missing);
    if (contextual_missing<missing) missing=contextual_missing;
    int evidence_order=choice->found && missing==choice->missing ?
                       clause_evidence_compare(evidence,choice->evidence) : 0;
    if (!choice->found || missing < choice->missing ||
        (missing==choice->missing && evidence_order>0)) {
        choice->best = *candidate;
        choice->missing = missing;
        choice->evidence=evidence;
        choice->provisional_role_selection=evidence.incomplete && evidence.excluded_readings>0u;
        choice->found = true;
        choice->ambiguous = false;
        return true;
    } else if (missing==choice->missing && evidence_order==0 &&
               !same_clause_candidate(&choice->best,candidate)) {
        choice->ambiguous = true;
    }
    return false;
}

static bool clause_choice_result(const ClauseChoice *choice, Clause *out) {
    if (!choice->found || choice->ambiguous) return false;
    *out = choice->best;
    out->provisional_role_selection=choice->provisional_role_selection;
    return true;
}

static const Verb *clause_verbs(const Clause *c, size_t *count) {
    *count = c->semantic_roles ? sizeof(contextual_verbs)/sizeof(*contextual_verbs) :
                                 sizeof(verbs)/sizeof(*verbs);
    return c->semantic_roles ? contextual_verbs : verbs;
}

static bool verb_available(const Clause *clause, const Verb *verb, bool english) {
    return (clause->aspectual || !(verb->flags & VB_NEW)) &&
           (clause->verbal_aspect || !(verb->flags & VB_VERBAL_NEW)) &&
           (clause->composite_predicates || !verb_parts_id(verb)) &&
           (clause->multiword_predicates || !english_multiword_lemma(verb->en)) &&
           (!(verb->flags & (VB_ENTRY_ENCLOSED|VB_ENTRY_MOUNTED)) || (clause->transport_entry && english)) &&
           (!(verb->flags & VB_ENGLISH_ONLY) || english) && (!(verb->flags & VB_JAPANESE_ONLY) || !english);
}

static const Modifier *manner_english(Slice word, bool dictionary_modifiers) {
    for (size_t i = 0; i < sizeof(manners)/sizeof(*manners); ++i)
        if (exact(word,manners[i].en)) return &manners[i];
    if (!dictionary_modifiers) return NULL;
    return indexed_modifier_english(word,md_generated_adverbs_en,
                                    sizeof(md_generated_adverbs_en)/sizeof(*md_generated_adverbs_en));
}

static int english_double_object(Slice *tokens, size_t n, size_t at, Clause *c) {
    for (size_t boundary = at+1; boundary < n; ++boundary) {
        size_t recipient = at, object = boundary;
        Clause trial = *c;
        trial.adjunct = ARG_RECIPIENT;
        if (!entity_prefix(tokens,boundary,&recipient,true,&trial,&trial.location) ||
            recipient != boundary || !entity_prefix(tokens,n,&object,true,&trial,&trial.object) ||
            object != n || !clause_roles_match(&trial)) continue;
        if (trial.interaction_activity)
            trial.interaction_counterpart = token_span(tokens,at,boundary);
        if (c->adjunct) return -1;
        *c = trial;
    }
    return c->adjunct ? 1 : 0;
}

static const char *english_site_link(Slice word) {
    return folded(word,"at") ? "at" : folded(word,"in") ? "in" : NULL;
}

static bool english_site(Slice *tokens, size_t n, size_t at, const char *link, Clause *c) {
    if (present(&c->site) || !entity_prefix(tokens,n,&at,true,c,&c->site) || at != n) return false;
    c->site_link = link;
    return true;
}

static bool english_arguments_base_parse(Slice *tokens, size_t n, size_t at,
                                         const char *displaced_particle, Clause *c) {
    Verb frame = verb_argument_frame(c);
    const Verb *v = &frame;
    if (v->double_object) {
        bool linked = false;
        for (size_t i = at; i < n; ++i) if (folded(tokens[i],v->link)) linked = true;
        if (!linked && n-at > 1) {
            Clause trial = *c;
            int parsed = english_double_object(tokens,n,at,&trial);
            if (parsed < 0) return false;
            if (parsed > 0) { *c = trial; return true; }
        }
    }
    if (at < n && !present(&c->object) && (v->roles & ARG_DIRECT) &&
        !(v->link && *v->link && folded(tokens[at],v->link))) {
        if (v->object_link && !folded(tokens[at++],v->object_link)) return false;
        size_t begin = at;
        size_t boundary = n;
        if (displaced_particle) {
            boundary = at;
            while (boundary < n && !folded(tokens[boundary],displaced_particle)) ++boundary;
            if (boundary == n) return false;
        }
        if (!entity_prefix(tokens,boundary,&at,true,c,&c->object)) return false;
        if (c->interaction_activity)
            c->interaction_object = slice(tokens[begin].text,
                (size_t)(tokens[at-1].text-tokens[begin].text)+tokens[at-1].bytes);
        if (displaced_particle) {
            if (at != boundary) return false;
            ++at;
        }
    }
    if (displaced_particle && !present(&c->object)) return false;
    if (at < n) {
        if (c->locative == LOCATIVE_LOCATION || !v->link ||
            (*v->link && !folded(tokens[at++],v->link))) return false;
        c->adjunct = linked_role(c);
        size_t begin = at;
        if (!entity_prefix(tokens,n,&at,true,c,&c->location) || at != n) return false;
        if (c->interaction_activity &&
            (c->adjunct == ARG_INTERLOCUTOR || c->adjunct == ARG_RECIPIENT))
            c->interaction_counterpart = token_span(tokens,begin,at);
    }
    return (c->lexical_entities || !missing_roles(c)) && clause_roles_match(c);
}

static bool english_arguments_parse(Slice *tokens, size_t n, size_t at,
                                    const char *displaced_particle, Clause *c) {
    if (!c->verb) return english_arguments_base_parse(tokens,n,at,displaced_particle,c);
    Verb frame = verb_argument_frame(c);
    Clause winner = {0};
    bool found = false;
    for (size_t boundary = at; boundary < n; ++boundary) {
        if (c->unbound_predicate_arguments) {
            unsigned possible_roles = 0u;
            for (size_t r = 0; r < sizeof(argument_relations)/sizeof(*argument_relations); ++r) {
                const ArgumentRelation *relation = &argument_relations[r];
                if (relation->english && folded(tokens[boundary],relation->english) &&
                    (frame.roles & relation->role))
                    possible_roles |= relation->role & frame.roles;
            }
            if (!possible_roles) continue;
            unsigned role = possible_roles && !(possible_roles & (possible_roles-1u)) ?
                            possible_roles : ARG_UNRESOLVED;
            Clause trial = *c;
            bool added = role == ARG_UNRESOLVED ?
                         clause_add_argument_options(&trial,(Entity){0},possible_roles) :
                         clause_add_argument(&trial,role,(Entity){0});
            if (!added) continue;
            Entity *argument = &trial.arguments[trial.argument_count-1u].entity;
            size_t tail = boundary+1u;
            if (!entity_prefix(tokens,n,&tail,true,&trial,argument) || tail != n ||
                !english_arguments_parse(tokens,boundary,at,displaced_particle,&trial) ||
                !clause_roles_match(&trial)) continue;
            if (trial.interaction_activity && role == ARG_INTERLOCUTOR)
                trial.interaction_counterpart = token_span(tokens,boundary+1u,tail);
            if (found) return false;
            winner = trial;
            found = true;
            continue;
        }
        for (size_t r = 0; r < sizeof(argument_relations)/sizeof(*argument_relations); ++r) {
            unsigned role = argument_relations[r].role;
            if (!argument_relations[r].english || !folded(tokens[boundary],argument_relations[r].english) ||
                !(frame.roles & role) || clause_has_argument(c,role)) continue;
            Clause trial = *c;
            if (!clause_add_argument(&trial,role,(Entity){0})) continue;
            Entity *argument = clause_entity(&trial,clause_entity_count(&trial)-1u);
            size_t tail = boundary+1u;
            if (!entity_prefix(tokens,n,&tail,true,&trial,argument) || tail != n ||
                !english_arguments_parse(tokens,boundary,at,displaced_particle,&trial) ||
                !clause_roles_match(&trial)) continue;
            if (trial.interaction_activity &&
                (role == ARG_INTERLOCUTOR || role == ARG_RECIPIENT))
                trial.interaction_counterpart = token_span(tokens,boundary+1u,tail);
            if (found) return false;
            winner = trial;
            found = true;
        }
    }
    if (found) {
        *c = winner;
        return true;
    }
    return english_arguments_base_parse(tokens,n,at,displaced_particle,c);
}

static bool english_argument_groups(Slice *tokens, size_t n, size_t at,
                                    const char *displaced_particle, Clause *c) {
    if (!c->semantic_roles) return english_arguments_parse(tokens,n,at,displaced_particle,c);
    if (c->locative_references && at < n && folded(tokens[n-1],"there")) {
        unsigned role = linked_role(c);
        if (c->locative || present(&c->site) || role == ARG_RECIPIENT) return false;
        Clause trial = *c;
        if (linked_place(&trial,role)) {
            trial.locative = LOCATIVE_LOCATION;
            trial.adjunct = role;
        } else {
            if (role == ARG_DESTINATION) return false;
            trial.locative = LOCATIVE_SITE;
            trial.site_link = "at";
        }
        if (!english_arguments_parse(tokens,n-1,at,displaced_particle,&trial) ||
            !locative_uncontested(&trial)) return false;
        *c = trial;
        return true;
    }
    Clause regular = *c;
    if (english_arguments_parse(tokens,n,at,displaced_particle,&regular) &&
        !(regular.adjunct == ARG_SITE && present(&regular.site))) {
        *c = regular;
        return true;
    }
    if (present(&c->site)) return false;
    bool found = false;
    Clause winner = {0};
    for (size_t i = at; i < n; ++i) {
        const char *link = english_site_link(tokens[i]);
        if (!link) continue;
        Clause trial = *c;
        if (!english_site(tokens,n,i+1,link,&trial)) continue;
        Slice last = i > at ? tokens[i-1] : (Slice){0};
        bool separated = i > at && consume_suffix(&tokens[i-1],",");
        bool parsed = english_arguments_parse(tokens,i,at,displaced_particle,&trial);
        if (i > at) tokens[i-1] = last;
        /* An unmarked phrase after a linked nominal may qualify that nominal. */
        if (!parsed || trial.adjunct == ARG_SITE || (trial.adjunct && !separated)) continue;
        if (found) return false;
        winner = trial;
        found = true;
    }
    if (found) *c = winner;
    return found;
}

static size_t predicate_word_count(const char *const *words) {
    size_t count = 0;
    while (words[count]) ++count;
    return count;
}

static bool predicate_words_match(const Slice *tokens, const char *const *words) {
    for (size_t i = 0; words[i]; ++i)
        if (!folded(tokens[i],words[i])) return false;
    return true;
}

static bool english_lexical_tail(const Slice *tokens,size_t n,size_t at,
                                 const char *lemma,size_t *after) {
    const char *word=lemma ? strchr(lemma,' ') : NULL;
    if (!after) return false;
    if (!word) { *after=at; return true; }
    while (*word) {
        while (*word==' ') ++word;
        if (!*word) break;
        const char *end=word;
        while (*end && *end!=' ') ++end;
        if (at>=n || !folded_bytes(tokens[at],word,(size_t)(end-word))) return false;
        ++at;
        word=end;
    }
    *after=at;
    return true;
}

static const char *english_separable_particle(const char *lemma) {
    static const char *const particles[]={
        "about","around","aside","away","back","down","in","off","on","out",
        "over","together","up"
    };
    const char *space=lemma ? strchr(lemma,' ') : NULL;
    if (!space || !space[1] || strchr(space+1,' ')) return NULL;
    for (size_t i=0;i<sizeof particles/sizeof *particles;++i)
        if (!strcmp(space+1,particles[i])) return space+1;
    return NULL;
}

static bool english_tail(Slice *tokens, size_t n, size_t at, Clause *c) {
    if (!verb_parts_id(c->verb)) {
        Clause attached=*c;
        size_t arguments_at=at, attached_end=n;
        bool attached_phrase=english_lexical_tail(tokens,n,at,c->verb ? c->verb->en : NULL,&arguments_at);
        if (attached_phrase && attached.extended && arguments_at<attached_end) {
            const Modifier *last=manner_english(tokens[attached_end-1u],attached.dictionary_modifiers);
            if (last) {
                if (attached.manner || attached.negative) attached_phrase=false;
                else {
                    attached.manner=last;
                    --attached_end;
                }
            }
        }
        bool attached_ok=attached_phrase &&
                         english_argument_groups(tokens,attached_end,arguments_at,NULL,&attached);
        Clause separated=*c;
        bool separated_ok=false;
        const char *particle=english_separable_particle(c->verb ? c->verb->en : NULL);
        if (c->multiword_predicates && c->separable_multiword_predicates && particle &&
            (verb_argument_frame(c).roles&ARG_DIRECT)) {
            size_t separated_end=n;
            if (separated_end>at && !folded(tokens[separated_end-1u],particle) && c->extended) {
                const Modifier *last=manner_english(tokens[separated_end-1u],c->dictionary_modifiers);
                if (last) {
                    if (separated.manner || separated.negative) separated_end=at;
                    else {
                        separated.manner=last;
                        --separated_end;
                    }
                }
            }
            if (separated_end>at && folded(tokens[separated_end-1u],particle))
                separated_ok=english_argument_groups(tokens,separated_end,at,particle,&separated);
        }
        if (attached_ok==separated_ok) return false;
        *c=attached_ok ? attached : separated;
        return true;
    }
    if (c->extended && at < n) {
        const Modifier *last = manner_english(tokens[n-1],c->dictionary_modifiers);
        if (last) {
            if (c->manner || c->negative) return false;
            c->manner = last;
            --n;
        }
    }
    const PredicateParts *parts = verb_parts(c->verb);
    size_t before = predicate_word_count(parts->before), after = predicate_word_count(parts->after);
    if (after > n-at || !predicate_words_match(tokens+n-after,parts->after)) return false;
    n -= after;
    Clause attached = *c;
    bool adjacent = before <= n-at && predicate_words_match(tokens+at,parts->before) &&
                    english_argument_groups(tokens,n,at+before,NULL,&attached) &&
                    (!parts->separable || !attached.object.head.pronoun);
    if (!parts->separable) {
        if (adjacent) *c = attached;
        return adjacent;
    }
    /* A direct object can intervene only for an explicitly separable particle. */
    Clause separated = *c;
    bool split = english_argument_groups(tokens,n,at,parts->before[0],&separated);
    if (adjacent == split) return false;
    *c = adjacent ? attached : separated;
    return true;
}

static bool english_passive_tail(Slice *tokens, size_t n, size_t at, Clause *c) {
    size_t by = n;
    for (size_t i = at; i < n; ++i) {
        if (!folded(tokens[i],"by")) continue;
        if (by != n) return false;
        by = i;
    }
    if (by == n) return english_tail(tokens,n,at,c);
    if (by == at || by+1u == n || present(&c->subject)) return false;
    Clause winner = {0};
    bool found = false;
    for (size_t agent_end = by+2u; agent_end <= n; ++agent_end) {
        Clause trial = *c;
        size_t agent_at = by+1u;
        if (!entity_prefix(tokens,agent_end,&agent_at,true,&trial,&trial.subject) || agent_at != agent_end)
            continue;
        if (trial.interaction_activity) trial.interaction_subject = token_span(tokens,by+1u,agent_at);
        if (!english_tail(tokens,by,at,&trial)) continue;
        if (agent_end < n && !english_tail(tokens,n,agent_end,&trial)) continue;
        if (found) return false;
        winner = trial;
        found = true;
    }
    if (!found) return false;
    *c = winner;
    return true;
}

enum { MAX_TOKENS = 40 };

static size_t english_tokens(Slice sentence, Slice tokens[MAX_TOKENS]) {
    size_t n = 0;
    while ((sentence = trim(sentence)).bytes) {
        if (n == MAX_TOKENS) return 0;
        size_t width = 0;
        if (sentence.text[0] == '"') {
            width = 1;
            while (width < sentence.bytes && sentence.text[width] != '"') ++width;
            if (width == sentence.bytes) return 0;
            ++width;
        } else if (sentence.bytes >= strlen("「") && !memcmp(sentence.text,"「",strlen("「"))) {
            width = strlen("「");
            while (width+strlen("」") <= sentence.bytes &&
                   memcmp(sentence.text+width,"」",strlen("」"))) ++width;
            if (width+strlen("」") > sentence.bytes) return 0;
            width += strlen("」");
        } else {
            while (width < sentence.bytes && !blank((unsigned char)sentence.text[width])) ++width;
        }
        if (width < sentence.bytes && !blank((unsigned char)sentence.text[width])) return 0;
        tokens[n++] = slice(sentence.text,width);
        sentence.text += width;
        sentence.bytes -= width;
    }
    return n;
}

static size_t english_front_site(Slice *tokens, size_t n, Clause *c) {
    const char *link = n ? english_site_link(tokens[0]) : NULL;
    if (!link) return 0;
    for (size_t i = 1; i+1 < n; ++i) {
        Slice saved = tokens[i];
        if (!consume_suffix(&tokens[i],",")) continue;
        Clause trial = *c;
        bool parsed = english_site(tokens,i+1,1,link,&trial);
        tokens[i] = saved;
        if (parsed) {
            trial.fronted_site = true;
            *c = trial;
            return i+1;
        }
        break;
    }
    return 0;
}

static bool parsed_calendar_date(Slice source,MdNoticeTime *out) {
    char text[96];
    if (!source.text || !source.bytes || source.bytes>=sizeof text) return false;
    size_t bytes=source.bytes;
    for (;;) {
        if (!bytes) return false;
        unsigned char last=(unsigned char)source.text[bytes-1u];
        if (last==' ' || last=='\t' || last=='\r' || last=='\n' || last==',' ||
            last=='.' || last=='?' || last=='!') {
            --bytes;
            continue;
        }
        if (bytes>=3u && (!memcmp(source.text+bytes-3u,"、",3u) ||
                          !memcmp(source.text+bytes-3u,"。",3u) ||
                          !memcmp(source.text+bytes-3u,"？",3u) ||
                          !memcmp(source.text+bytes-3u,"！",3u))) {
            bytes-=3u;
            continue;
        }
        break;
    }
    if (!bytes || bytes>=sizeof text) return false;
    memcpy(text,source.text,bytes);
    text[bytes]='\0';
    const Locale locales[]={JA,EN};
    for (size_t i=0;i<sizeof locales/sizeof *locales;++i) {
        MdNoticeTime value={0};
        if (md_notice_time_read(text,locales[i],&value)==bytes &&
            value.date==MD_DATE_CALENDAR && value.month>0 && value.day>0) {
            if (out) *out=value;
            return true;
        }
    }
    return false;
}

static bool same_calendar_date(Slice left,Slice right) {
    MdNoticeTime a={0},b={0};
    return parsed_calendar_date(left,&a) && parsed_calendar_date(right,&b) &&
           a.year==b.year && a.month==b.month && a.day==b.day;
}

static bool calendar_ascii_space(char c) {
    return c==' ' || c=='\t' || c=='\r' || c=='\n';
}

static size_t calendar_skip_space(const char *text,size_t bytes,size_t at) {
    while (at<bytes && calendar_ascii_space(text[at])) ++at;
    return at;
}

static bool calendar_endpoint(const char *text,size_t bytes,size_t at,Locale locale,
                              MdNoticeTime *date,size_t *end) {
    if (!text || !date || !end || at>=bytes) return false;
    char part[96];
    size_t length=bytes-at;
    if (length>=sizeof part) length=sizeof part-1u;
    memcpy(part,text+at,length);
    part[length]='\0';
    MdNoticeTime parsed={0};
    size_t consumed=md_notice_time_read(part,locale,&parsed);
    if (!consumed || parsed.date!=MD_DATE_CALENDAR || parsed.time!=MD_TIME_NONE ||
        parsed.month<1 || parsed.month>12 || parsed.day<1 || parsed.day>31) return false;
    *date=parsed;
    *end=at+consumed;
    return true;
}

static int64_t calendar_key(const MdNoticeTime *date) {
    return (int64_t)date->year*10000+(int64_t)date->month*100+date->day;
}

static bool calendar_range_parse(Slice source,const char *relation,
                                 MdNoticeTime *lower,MdNoticeTime *upper,
                                 size_t *consumed) {
    if (!source.text || !source.bytes || source.bytes>=MD_LANGUAGE_PIECE_CAP || !relation ||
        !lower || !upper || !consumed) return false;
    const char *text=source.text;
    size_t bytes=source.bytes,at=0u;
    bool japanese=!strcmp(relation,"calendar-range");
    Locale locale=japanese ? JA : EN;
    MdNoticeTime first={0},second={0};
    if (!calendar_endpoint(text,bytes,at,locale,&first,&at)) return false;
    at=calendar_skip_space(text,bytes,at);
    if (japanese) {
        if (bytes-at<6u || memcmp(text+at,"から",6u)) return false;
        at+=6u;
    } else {
        const char *separator=!strcmp(relation,"from") ? "to" :
                              !strcmp(relation,"between") ? "and" : NULL;
        if (!separator) return false;
        size_t length=strlen(separator);
        if (bytes-at<length || !folded((Slice){text+at,length},separator) ||
            (at+length<bytes && !calendar_ascii_space(text[at+length]))) return false;
        at+=length;
    }
    at=calendar_skip_space(text,bytes,at);
    if (!calendar_endpoint(text,bytes,at,locale,&second,&at)) return false;
    at=calendar_skip_space(text,bytes,at);
    if (japanese) {
        if (bytes-at<6u || memcmp(text+at,"まで",6u)) return false;
        at+=6u;
    }
    if (((first.year==0)!=(second.year==0)) ||
        (first.year && calendar_key(&first)>calendar_key(&second))) return false;
    *lower=first;
    *upper=second;
    *consumed=at;
    return true;
}

static bool calendar_range_read(Slice source,const char *relation,
                                MdNoticeTime *lower,MdNoticeTime *upper) {
    size_t consumed=0u;
    if (!calendar_range_parse(source,relation,lower,upper,&consumed)) return false;
    size_t at=calendar_skip_space(source.text,source.bytes,consumed);
    while (at<source.bytes && (source.text[at]==',' || source.text[at]=='.' ||
           source.text[at]=='?' || source.text[at]=='!')) ++at;
    return at==source.bytes;
}

static bool calendar_range_contains(Slice range,const char *relation,Slice value) {
    MdNoticeTime lower={0},upper={0},date={0};
    if (!calendar_range_read(range,relation,&lower,&upper) ||
        !parsed_calendar_date(value,&date)) return false;
    int64_t candidate=calendar_key(&date),first=calendar_key(&lower),last=calendar_key(&upper);
    if (!lower.year) {
        if (date.year) return false;
        if (first>last) return candidate>=first || candidate<=last;
        return candidate>=first && candidate<=last;
    }
    if (!date.year) return false;
    return candidate>=first && candidate<=last;
}

static bool token_calendar_date(Slice *tokens,size_t n,bool leading,size_t *used) {
    if (!tokens || n<2u || !used) return false;
    for (size_t width=1u;width<n;++width) {
        size_t first=leading ? 0u : n-width;
        Slice begin=tokens[first],end=tokens[first+width-1u];
        if (!begin.text || !end.text || end.text+end.bytes<begin.text) continue;
        Slice span={begin.text,(size_t)((end.text+end.bytes)-begin.text)};
        if (!parsed_calendar_date(span,NULL)) continue;
        *used=width;
        return true;
    }
    return false;
}

static size_t time_phrase_width(const char *phrase) {
    size_t width = phrase && *phrase ? 1u : 0u;
    for (const char *p = phrase; p && *p; ++p) if (*p == ' ') ++width;
    return width;
}

static bool time_phrase_matches(Slice *tokens, size_t at, size_t width,
                                const char *phrase, bool leading) {
    const char *word = phrase;
    for (size_t i = 0; i < width; ++i) {
        while (*word == ' ') ++word;
        const char *end = word;
        while (*end && *end != ' ') ++end;
        Slice token = tokens[at+i];
        if (leading && i+1u == width) (void)consume_suffix(&token,",");
        if (token.bytes != (size_t)(end-word)) return false;
        for (size_t j = 0; j < token.bytes; ++j)
            if (fold((unsigned char)token.text[j]) != (unsigned char)word[j]) return false;
        word = end;
    }
    while (*word == ' ') ++word;
    return !*word;
}

static bool token_time(Slice *tokens, size_t n, bool leading, const MdLanguageOptions *options,
                       size_t *used, Time *time) {
    for (size_t i = 1; i < sizeof(times)/sizeof(*times); ++i) {
        if (!time_available((Time)i,options->observations || options->interaction_activity) ||
            (i == TIME_YET && (!options->semantic_roles || leading))) continue;
        const char *t = times[i].en;
        size_t width = time_phrase_width(t);
        if (width >= n) continue;
        size_t at = leading ? 0 : n-width;
        if (time_phrase_matches(tokens,at,width,t,leading)) {
            *used = width;
            *time = (Time)i;
            return true;
        }
    }
    if (options->temporal_evidence && (options->observations || options->interaction_activity) &&
        token_calendar_date(tokens,n,leading,used)) {
        *time=TIME_NONE;
        return true;
    }
    return false;
}

static bool past_time(Time time) {
    return time > TIME_NONE && times[time].unit != TIME_UNBOUNDED && times[time].displacement < 0;
}
static bool future_time(Time time) {
    return time > TIME_NONE && times[time].unit != TIME_UNBOUNDED && times[time].displacement > 0;
}

/* Compare relative date intervals without consulting today's date. */
static bool ordered_intervals(Time earlier, Time later) {
    const TimeWord *first = &times[earlier], *second = &times[later];
    if (first->unit == TIME_UNBOUNDED || second->unit == TIME_UNBOUNDED) return true;
    if (first->unit == TIME_MONTH || first->unit == TIME_YEAR ||
        second->unit == TIME_MONTH || second->unit == TIME_YEAR) {
        if (first->unit != second->unit) return true;
        return first->displacement <= second->displacement;
    }
    for (int weekday = 0; weekday < 7; ++weekday) {
        int earliest = first->unit == TIME_DAY ? first->displacement : 7*first->displacement-weekday;
        int latest = second->unit == TIME_DAY ? second->displacement : 7*second->displacement-weekday+6;
        if (earliest <= latest) return true;
    }
    return false;
}

static bool auxiliary(Slice token, Tense *tense, bool *neg, bool *third, bool *simple) {
    *neg = false;
    *third = false;
    *simple = false;
    if (folded(token,"will") || folded(token,"won't")) {
        *tense = FUTURE;
        *neg = folded(token,"won't");
        return true;
    }
    if (folded(token,"did") || folded(token,"didn't")) {
        *tense = PAST;
        *neg = folded(token,"didn't");
        return true;
    }
    if (folded(token,"does") || folded(token,"doesn't") || folded(token,"do") || folded(token,"don't")) {
        *tense = PRESENT;
        *third = folded(token,"does") || folded(token,"doesn't");
        *neg = folded(token,"doesn't") || folded(token,"don't");
        *simple = true;
        return true;
    }
    return false;
}

static bool clause_auxiliary(Slice token, Clause *c, bool *third, bool *simple, const char **be) {
    if (c->aspectual) {
        static const struct { const char *plain, *negative; Tense tense; bool third, simple; } perfect[] = {
            {"have","haven't",PRESENT,false,true},{"has","hasn't",PRESENT,true,true},
            {"had","hadn't",PAST,false,false}
        };
        for (size_t i = 0; i < sizeof(perfect)/sizeof(*perfect); ++i) {
            bool negated = folded(token,perfect[i].negative);
            if (!negated && !folded(token,perfect[i].plain)) continue;
            c->tense = perfect[i].tense;
            c->perfect = true;
            c->negative = negated;
            *third = perfect[i].third;
            *simple = perfect[i].simple;
            *be = NULL;
            return true;
        }
        static const struct { const char *plain, *negative; Tense tense; } carriers[] = {
            {"am",NULL,PRESENT},{"is","isn't",PRESENT},{"are","aren't",PRESENT},
            {"was","wasn't",PAST},{"were","weren't",PAST}
        };
        for (size_t i = 0; i < sizeof(carriers)/sizeof(*carriers); ++i) {
            bool negated = folded(token,carriers[i].negative);
            if (!negated && !folded(token,carriers[i].plain)) continue;
            c->tense = carriers[i].tense;
            c->progressive = true;
            c->negative = negated;
            *be = carriers[i].plain;
            *third = *simple = false;
            return true;
        }
    }
    if (c->semantic_roles && (folded(token,"can") || folded(token,"cannot") || folded(token,"can't"))) {
        c->tense = PRESENT;
        c->negative = !folded(token,"can");
        c->ability = true;
        *third = false;
        *simple = false;
        return true;
    }
    return auxiliary(token,&c->tense,&c->negative,third,simple);
}

static bool consume_not(Slice *tokens, size_t n, size_t *at, bool *negative) {
    if (*at < n && folded(tokens[*at],"not")) {
        if (*negative) return false;
        *negative = true;
        ++*at;
    }
    return true;
}

static const StateWord *state_word(Slice word) {
    for (size_t i = 0; i < sizeof(state_words)/sizeof(*state_words); ++i)
        if (folded(word,state_words[i].adjective.en)) return &state_words[i];
    return NULL;
}

static const char *shortened_copula(Slice token, const Clause *c, Entity *subject) {
    static const struct { const char *plain, *curved, *carrier; } forms[] = {
        {"'m","’m","am"},{"'re","’re","are"},{"'s","’s","is"}
    };
    for (size_t i = 0; i < sizeof(forms)/sizeof(*forms); ++i) {
        Slice base = token;
        if (!(consume_suffix(&base,forms[i].plain) || consume_suffix(&base,forms[i].curved))) continue;
        if (noun_value(base,true,false,DET_NONE,c,false,&subject->head) && subject->head.pronoun &&
            !strcmp(copula(subject,PRESENT),forms[i].carrier)) return forms[i].carrier;
    }
    return NULL;
}

static bool english_state(Slice *tokens, size_t n, Clause *c) {
    const char *contracted = shortened_copula(tokens[0],c,&c->subject);
    size_t at = contracted ? 1u : 0u;
    if (!contracted && (!entity_prefix(tokens,n,&at,false,c,&c->subject) || at == n)) return false;
    if (c->subject.head.pronoun != &pronouns[P_I] && c->subject.head.pronoun != &pronouns[P_WE]) return false;
    const char *start = contracted ? c->subject.head.surface.text+c->subject.head.surface.bytes : tokens[at].text;
    bool third = false, simple = false;
    const char *be = contracted;
    if (contracted || clause_auxiliary(tokens[at],c,&third,&simple,&be)) {
        if (!contracted) ++at;
        if (c->ability || (be && strcmp(be,copula(&c->subject,c->tense))) ||
            (simple && third != third_singular(&c->subject)) ||
            !consume_not(tokens,n,&at,&c->negative)) return false;
        if (be) {
            if (at < n && folded(tokens[at],"feeling")) ++at;
        } else {
            if (at == n || !(folded(tokens[at],"feel") ||
                (c->tense == FUTURE && folded(tokens[at],"be")))) return false;
            ++at;
        }
    } else {
        static const Verb feel = {.en="feel",.past="felt"};
        char finite[ENGLISH_VERB_FORM_CAPACITY];
        english_finite(finite,&feel,PRESENT,third_singular(&c->subject));
        if (folded(tokens[at],feel.past)) c->tense = PAST;
        else if (!folded(tokens[at],finite)) return false;
        ++at;
    }
    if (!c->negative && at+1 < n &&
        (folded(tokens[at],"very") || folded(tokens[at],"really") ||
         folded(tokens[at],"quite") || folded(tokens[at],"rather"))) ++at;
    else if (c->interaction_activity && !c->negative && at+2 < n &&
             folded(tokens[at],"a") && folded(tokens[at+1],"little")) at += 2;
    if (at+1 != n || !(c->state_word = state_word(tokens[at]))) return false;
    c->finite_surface = slice(start,(size_t)(tokens[at].text-start)+tokens[at].bytes);
    return true;
}

static const PredicativeSense *predicative_sense(Slice word) {
    for (size_t i = 0; i < sizeof(predicative_senses)/sizeof(*predicative_senses); ++i)
        if (folded(word,predicative_senses[i].surface.en)) return &predicative_senses[i];
    return NULL;
}

static bool english_predicative(Slice word, Clause *c) {
    if (c->predicative_aspect && (c->predicative_sense = predicative_sense(word))) {
        c->quality = &c->predicative_sense->surface;
        c->predicative_unbound = true;
        return true;
    }
    for (size_t i = 0; i < sizeof(predicates)/sizeof(*predicates); ++i)
        if (folded(word,predicates[i].en)) {
            c->predicate = &predicates[i];
            return true;
        }
    if (c->semantic_roles) c->quality = predicate_quality(adjective_english(word,c->dictionary_modifiers));
    if (!c->quality && c->predicative_aspect) {
        const StateWord *state = state_word(word);
        if (state && (state->adjective.ja || state->japanese_verb)) {
            c->state_word = state;
            c->quality = &state->adjective;
        }
    }
    return c->quality != NULL && (!c->state_word || clause_roles_match(c));
}

static bool english_verbal_result(Slice word, Clause *c) {
    if (!c->verbal_aspect) return false;
    size_t count;
    const Verb *inventory = clause_verbs(c,&count);
    const Verb *winner = NULL;
    for (size_t i = 0; i < count; ++i) {
        const Verb *verb = &inventory[i];
        const VerbAspect *aspect = verb_aspect(verb);
        if (!aspect->english_copular_input || !folded(word,aspect->english_state) ||
            !verb_available(c,verb,true)) continue;
        Clause trial = *c;
        trial.verb = verb;
        if (!clause_roles_match(&trial)) continue;
        if (winner) return false;
        winner = verb;
    }
    if (!winner) return false;
    c->verb = winner;
    c->verbal_kind = VERBAL_RESULT_STATE;
    return true;
}

static bool english_predicative_complement(Slice *tokens, size_t n, size_t at, Clause *c) {
    if (at+1 == n) {
        if (c->locative_references && folded(tokens[at],"there")) {
            if (c->locative || present(&c->site)) return false;
            c->place = PLACE_AT;
            c->placement_subject_types = POSITION_ANIMATE | POSITION_PHYSICAL;
            c->locative = LOCATIVE_LOCATION;
            return true;
        }
        return english_verbal_result(tokens[at],c) || english_predicative(tokens[at],c);
    }
    if (!c->predicative_aspect || at+1 >= n || present(&c->site)) return false;
    PositionalRelation relation = folded(tokens[at],"at") ? PLACE_AT :
                                  folded(tokens[at],"in") ? PLACE_WITHIN : PLACE_NONE;
    if (!relation) return false;
    Clause trial = *c;
    trial.place = relation;
    trial.placement_subject_types = POSITION_ANIMATE | POSITION_PHYSICAL;
    ++at;
    if (!entity_prefix(tokens,n,&at,true,&trial,&trial.location) || at != n ||
        !clause_roles_match(&trial)) return false;
    *c = trial;
    return true;
}

static bool parse_english_copula(Slice *tokens, size_t n, bool question, Clause *c) {
    if (c->observations) return !question && english_state(tokens,n,c);
    size_t at = 0;
    Slice carrier;
    if (question) {
        carrier = tokens[at++];
        if (!entity_prefix(tokens,n,&at,false,c,&c->subject)) return false;
    } else {
        Entity subject = {0};
        const char *contracted = c->predicative_aspect && !present(&c->subject) ?
                                 shortened_copula(tokens[0],c,&subject) : NULL;
        if (contracted) {
            c->subject = subject;
            carrier = slice(contracted,strlen(contracted));
            at = 1;
        } else {
            if ((!present(&c->subject) && !entity_prefix(tokens,n,&at,false,c,&c->subject)) || at == n)
                return false;
            carrier = tokens[at++];
        }
    }
    if (folded(carrier,copula(&c->subject,PRESENT))) c->tense = PRESENT;
    else if (folded(carrier,copula(&c->subject,PAST))) c->tense = PAST;
    else if (c->predicative_aspect) {
        bool third, simple;
        const char *be = NULL;
        if (!clause_auxiliary(carrier,c,&third,&simple,&be) || !be ||
            strcmp(be,copula(&c->subject,c->tense))) return false;
        c->progressive = false;
    } else return false;
    return consume_not(tokens,n,&at,&c->negative) && at < n && english_predicative_complement(tokens,n,at,c);
}

static bool english_state_aspect(Slice form, Slice word, bool auxiliary, Clause *c) {
    static const Verb *const carriers[] = {&state_change,&state_persist};
    if (!c->predicative_aspect || c->manner || c->progressive || c->ability) return false;
    for (size_t i = 0; i < sizeof(carriers)/sizeof(*carriers); ++i) {
        const Verb *carrier = carriers[i];
        char finite[ENGLISH_VERB_FORM_CAPACITY];
        english_finite(finite,carrier,PRESENT,third_singular(&c->subject));
        bool past = !auxiliary && folded(form,carrier->past);
        if (!past && !folded(form,auxiliary ? carrier->en : finite)) continue;
        Clause trial = *c;
        trial.state_aspect = i == 0 ? STATE_CHANGE : STATE_PERSIST;
        if (past) trial.tense = PAST;
        if (!english_predicative(word,&trial)) return false;
        Slice stem;
        bool inflecting;
        if (!predicative_complement(&trial,&stem,&inflecting) &&
            !(trial.state_aspect == STATE_CHANGE && trial.state_word && trial.state_word->japanese_verb))
            return false;
        *c = trial;
        return true;
    }
    return false;
}

static const char *english_participle(const Verb *verb);
static bool english_participle_matches(const Verb *verb, Slice form);
static bool english_participle_head_matches(const Verb *verb, Slice form);

static bool parse_english_verb(Slice *tokens, size_t n, bool question, const Clause *shared,
                               Clause *c) {
    size_t at = 0;
    Slice form;
    bool has_aux = false, aux_third = false, simple = false;
    bool passive_progressive = false;
    const char *be = NULL;
    if (question) {
        if (!clause_auxiliary(tokens[at++],c,&aux_third,&simple,&be) ||
            !entity_prefix(tokens,n,&at,false,c,&c->subject)) return false;
        has_aux = true;
    } else {
        if ((!present(&c->subject) && !entity_prefix(tokens,n,&at,false,c,&c->subject)) || at == n)
            return false;
        if (c->interaction_activity && at)
            c->interaction_subject = slice(tokens[0].text,
                (size_t)(tokens[at-1].text-tokens[0].text)+tokens[at-1].bytes);
        if (clause_auxiliary(tokens[at],c,&aux_third,&simple,&be)) {
            has_aux = true;
            ++at;
        } else if (shared && shared->future_auxiliary && !shared->negative) {
            c->tense = FUTURE;
            has_aux = true;
        }
    }
    if (has_aux && ((be && strcmp(be,copula(&c->subject,c->tense))) ||
        (simple && aux_third != third_singular(&c->subject)) ||
        !consume_not(tokens,n,&at,&c->negative))) return false;
    c->future_auxiliary = has_aux && c->tense == FUTURE;
    if (at == n) return false;
    if (c->extended && (c->manner = manner_english(tokens[at],c->dictionary_modifiers))) {
        if (c->negative || ++at == n) return false;
    }
    form = tokens[at++];
    if ((!c->manner && has_aux && !c->progressive && !c->ability && folded(form,"be") && at < n &&
         english_predicative_complement(tokens,n,at,c)) ||
        (at+1 == n && english_state_aspect(form,tokens[at],has_aux,c))) return true;
    while (c->aspectual && at < n) {
        if (c->future_auxiliary && !c->perfect && folded(form,"have")) {
            c->perfect = true;
            form = tokens[at++];
            continue;
        }
        if ((c->future_auxiliary && !c->perfect && folded(form,"be")) ||
            (c->perfect && folded(form,"been"))) {
            c->progressive = true;
            form = tokens[at++];
            continue;
        }
        if ((c->future_auxiliary || c->ability) && !c->perfect && folded(form,"be")) {
            c->progressive = true;
            form = tokens[at++];
            continue;
        }
        if ((be || c->future_auxiliary || c->perfect || c->ability) && folded(form,"being")) {
            passive_progressive = true;
            c->progressive = true;
            form = tokens[at++];
            continue;
        }
        break;
    }
    size_t count;
    const Verb *inventory = clause_verbs(c,&count);
    ClauseChoice choice = {0};
    for (size_t i = 0; i < count; ++i) {
        Clause trial = *c;
        trial.verb = &inventory[i];
        if (!verb_available(&trial,trial.verb,true)) continue;
        bool passive = english_participle_matches(trial.verb,form) &&
                       (be || (trial.progressive &&
                               (trial.future_auxiliary || trial.perfect || trial.ability)));
        if (passive) {
            Verb frame = verb_argument_frame(&trial);
            const char *participle = english_participle(trial.verb);
            if (!(frame.roles & ARG_DIRECT) || frame.object_link || !present(&trial.subject) ||
                present(&trial.object) || !participle) continue;
            trial.object = trial.subject;
            trial.subject = (Entity){0};
            trial.passive_voice = true;
            trial.passive_participle = participle;
            if (!passive_progressive) trial.progressive = false;
            if (trial.interaction_activity) trial.interaction_subject = (Slice){0};
        } else if (ambient_clause(&trial) &&
                   (trial.ability || trial.subject.head.pronoun != &pronouns[P_IT])) continue;
        if (!passive && trial.progressive) {
            if (!(trial.verb->flags & VB_ACTIVITY)) continue;
            if (!english_form_matches(trial.verb,form,ENGLISH_FORM_PROGRESSIVE,true)) continue;
        } else if (!passive && trial.perfect) {
            if (!english_participle_head_matches(trial.verb,form)) continue;
        } else if (!passive && has_aux) {
            if (!folded_lemma_head(form,trial.verb->en)) continue;
        } else if (!passive) {
            bool third=third_singular(&trial.subject);
            bool present_form = third ? english_form_matches(trial.verb,form,ENGLISH_FORM_THIRD_PERSON,true) :
                                        folded_lemma_head(form,trial.verb->en),
                 past_form = english_form_matches(trial.verb,form,ENGLISH_FORM_PAST_SIMPLE,true);
            if (!(present_form || past_form)) continue;
            if (shared && shared->verb && shared->negative && folded_lemma_head(form,trial.verb->en)) return false;
            if (present_form && past_form) {
                /* Today, this week and habitual periods can include the past
                   and the present. The written verb form alone does not resolve either. */
                trial.ambiguous_tense = trial.time != TIME_NOW &&
                                        !past_time(trial.time) && !future_time(trial.time);
            }
            trial.tense = past_form && (!present_form || past_time(trial.time)) ? PAST : PRESENT;
        }
        if (!trial.semantic_roles) {
            *c = trial;
            return passive ? english_passive_tail(tokens,n,at,c) : english_tail(tokens,n,at,c);
        }
        if (!passive && ambient_clause(&trial)) trial.subject = (Entity){0};
        if (!(passive ? english_passive_tail(tokens,n,at,&trial) : english_tail(tokens,n,at,&trial)))
            continue;
        if (passive && !passive_progressive) {
            trial.progressive = false;
            trial.verbal_kind = VERBAL_SIMPLE;
        } else if (trial.verbal_aspect) {
            if (trial.progressive) trial.verbal_kind = VERBAL_ACTIVITY;
            else if (!trial.ability && verb_aspect(trial.verb)->aspect == VERBAL_DURATIVE_STATE) {
                trial.verbal_kind = VERBAL_DURATIVE_STATE;
                if (!trial.perfect)
                    trial.progressive = trial.tense != FUTURE && !future_time(trial.time);
            }
        }
        if (trial.interaction_activity) trial.finite_surface = form;
        clause_choice_consider(&choice,&trial);
    }
    return clause_choice_result(&choice,c);
}

static bool parse_directive(Slice *tokens, size_t n, Clause *c) {
    size_t at = folded(tokens[0],"please") ? 1u : 0u;
    if (at == n) return false;
    if (folded(tokens[at],"don't")) c->negative = true, ++at;
    if (at+1 < n && folded(tokens[at],"do") && folded(tokens[at+1],"not")) {
        c->negative = true;
        at += 2;
    }
    if (at == n) return false;
    if (c->extended && (c->manner = manner_english(tokens[at],c->dictionary_modifiers))) {
        if (c->negative || ++at == n) return false;
    }
    Slice form = tokens[at++];
    size_t count;
    const Verb *inventory = clause_verbs(c,&count);
    ClauseChoice choice = {0};
    for (size_t i = 0; i < count; ++i) {
        if (!folded_lemma_head(form,inventory[i].en) || (inventory[i].flags & VB_AMBIENT) ||
            !verb_available(c,&inventory[i],true)) continue;
        Clause trial = *c;
        trial.verb = &inventory[i];
        trial.mood = DIRECTIVE;
        if (!trial.semantic_roles) {
            *c = trial;
            return english_tail(tokens,n,at,c);
        }
        if (!english_tail(tokens,n,at,&trial)) continue;
        clause_choice_consider(&choice,&trial);
    }
    return clause_choice_result(&choice,c);
}

static bool parse_english(Slice s, const MdLanguageOptions *o, const Clause *shared,
                          bool sentence_question, Clause *out) {
    bool question = consume_suffix(&s,"?") || sentence_question;
    if (question && shared) return false;
    if (!question) {
        if (!consume_suffix(&s,".")) (void)consume_suffix(&s,"!");
    }
    Slice tokens[MAX_TOKENS];
    size_t n = english_tokens(s,tokens), width = 0;
    if (!n) return false;
    Time time = TIME_NONE;
    Slice time_surface = {0};
    Slice *start = tokens;
    bool fronted_time = token_time(tokens,n,true,o,&width,&time);
    if (fronted_time) {
        if (o->observations || o->interaction_activity) {
            Slice last = tokens[width-1];
            (void)consume_suffix(&last,",");
            time_surface = slice(tokens[0].text,(size_t)(last.text-tokens[0].text)+last.bytes);
        }
        n -= width;
        start += width;
    } else if (token_time(tokens,n,false,o,&width,&time)) {
        if (o->observations || o->interaction_activity)
            time_surface = slice(tokens[n-width].text,(size_t)(tokens[n-1].text-tokens[n-width].text)+tokens[n-1].bytes);
        n -= width;
    } else if (shared && shared->fronted_time) {
        time = shared->time;
        fronted_time = true;
    }
    if (!n) return false;
    Clause frame = clause_from_language_options(o);
    frame.time = time;
    frame.time_surface = time_surface;
    frame.fronted_time = fronted_time;
    frame.temporal_evidence = o->temporal_evidence;
    frame.predicative_aspect = o->predicative_aspect;
    frame.mood = question ? QUESTION : STATEMENT;
    if (o->locative_references && !question && n > 2u && folded(start[0],"there,")) {
        frame.locative = LOCATIVE_SITE;
        frame.site_link = "at";
        frame.fronted_site = true;
        ++start;
        --n;
    } else if (o->semantic_roles) {
        size_t site = english_front_site(start,n,&frame);
        start += site;
        n -= site;
    }
    bool subject_wh = false;
    bool stranded_wh = false;
    unsigned stranded_role=0;
    DialogueWhKind wh_kind=question && !shared && n ?
        dialogue_wh_kind(start[0],true,o->grammar_profile) : DIALOGUE_WH_NONE;
    size_t wh_width=1u;
    if (question && !shared && o->grammar_profile>=MD_LANGUAGE_GRAMMAR_COMPOSITIONAL && n>1u &&
        folded(start[0],"how") && (folded(start[1],"many") || folded(start[1],"much"))) {
        wh_kind=DIALOGUE_WH_QUANTITY;
        wh_width=2u;
    }
    if (wh_kind==DIALOGUE_WH_MANNER && n>1u) {
        frame.manner_question=true;
        ++start;
        --n;
    } else if ((wh_kind==DIALOGUE_WH_TIME || wh_kind==DIALOGUE_WH_REASON) && n>1u) {
        frame.time_question=wh_kind==DIALOGUE_WH_TIME;
        frame.reason_question=wh_kind==DIALOGUE_WH_REASON;
        ++start;
        --n;
    } else if (wh_kind != DIALOGUE_WH_NONE && n > wh_width) {
        size_t variable_width=wh_width;
        if (wh_kind==DIALOGUE_WH_QUANTITY && wh_width==2u) {
            bool third=false,simple=false;
            const char *be=NULL;
            if (!clause_auxiliary(start[wh_width],&frame,&third,&simple,&be)) ++variable_width;
        }
        if (n<=variable_width) return false;
        Slice variable = variable_width==1u ? start[0] : token_span(start,0u,variable_width);
        bool third=false, simple=false;
        const char *be=NULL;
        bool auxiliary=clause_auxiliary(start[variable_width],&frame,&third,&simple,&be);
        subject_wh = !auxiliary;
        if (wh_kind==DIALOGUE_WH_QUANTITY && variable_width>wh_width && auxiliary)
            subject_wh=be!=NULL || variable_width+1u==n;
        Entity entity={.head={.opaque=true,.surface=variable}};
        if (subject_wh) frame.subject=entity;
        start+=variable_width;
        n-=variable_width;
        if (!subject_wh && n && (folded(start[n-1u],"to") ||
                                 folded(start[n-1u],"at") || folded(start[n-1u],"in"))) {
            Slice link=start[n-1u];
            stranded_role=folded(link,"to") ? ARG_RECIPIENT|ARG_DESTINATION : ARG_SITE;
            frame.location=entity;
            frame.adjunct=stranded_role;
            stranded_wh=true;
            --n;
        } else if (!subject_wh && wh_kind==DIALOGUE_WH_SITE) frame.site=entity;
        else if (!subject_wh) frame.object=entity;
    }
    size_t subject_at = question && !subject_wh ? 1u : 0u;
    if (!n || (o->locative_references && subject_at < n && folded(start[subject_at],"there"))) return false;
    if (shared) frame.subject = shared->subject;
    Clause c = frame;
    bool parse_inversion = question && !subject_wh;
    bool found = parse_english_copula(start,n,parse_inversion,&c);
    if (!found) {
        c = frame;
        found = parse_english_verb(start,n,parse_inversion,shared,&c);
    }
    if (found && stranded_wh) {
        unsigned linked=linked_role(&c);
        if (!(linked & stranded_role)) return false;
        c.adjunct=linked & stranded_role;
    }
    if (!found && !question && !shared) {
        c = frame;
        found = parse_directive(start,n,&c);
    }
    if (!found || !locative_uncontested(&c) || (time == TIME_YET && !c.negative) || (c.mood != DIRECTIVE &&
        ((past_time(time) && c.tense != PAST) || (future_time(time) && c.tense == PAST)))) return false;
    if (o->observations && future_time(time) && c.tense != FUTURE) return false;
    if (future_time(time) && c.tense == PRESENT && c.mood != DIRECTIVE) c.tense = FUTURE;
    *out = c;
    return true;
}

static bool particle_at(Slice s, size_t at, const char *key) {
    size_t n = strlen(key);
    return n <= s.bytes-at && !memcmp(s.text+at,key,n);
}

static Slice after_japanese_constituent(Slice rest, const Clause *c) {
    if (!c->reader_commas) return rest;
    rest = trim(rest);
    (void)consume_prefix(&rest,"、");
    return rest;
}

static bool japanese_dialogue_reference(Slice term, MdLanguageInteractionTopic *topic);

static unsigned unbound_japanese_argument_options(const ArgumentRelation *particles, size_t count,
                                                  const ArgumentRelation *relation) {
    if (!relation || !relation->japanese) return 0u;
    unsigned roles=0u;
    for (size_t i=0;i<count;++i)
        if (particles[i].japanese && !strcmp(particles[i].japanese,relation->japanese))
            roles |= particles[i].role;
    return roles;
}

static unsigned unbound_japanese_argument_role(unsigned possible_roles) {
    return possible_roles && !(possible_roles & (possible_roles-1u)) ? possible_roles : ARG_UNRESOLVED;
}

static bool japanese_arguments_search(Slice s, Clause *c, ClauseChoice *choice, bool ambiguous_initial_site) {
    s = trim(s);
    if (c->interaction_activity && c->mood==QUESTION && !c->time_question &&
        !c->reason_question && !c->manner_question) {
        Slice rest=s;
        DialogueWhKind question=dialogue_question_prefix(&rest);
        if (question!=DIALOGUE_WH_NONE) {
            Clause trial=*c;
            trial.time_question=question==DIALOGUE_WH_TIME;
            trial.reason_question=question==DIALOGUE_WH_REASON;
            trial.manner_question=question==DIALOGUE_WH_MANNER;
            if (japanese_arguments_search(rest,&trial,choice,ambiguous_initial_site)) return true;
        }
    }
    if (!s.bytes) {
        if (c->compose_dialogue && !present(&c->subject)) {
            static const char speaker[] = "私";
            Entity inferred = {0};
            if (!japanese_entity(slice(speaker,sizeof(speaker)-1u),false,true,c,&inferred)) return false;
            c->subject = inferred;
        }
        if (!clause_roles_match(c) ||
            (ambiguous_initial_site && !present(&c->subject) && !present(&c->object) &&
             !c->adjunct && !c->time && !c->manner)) return false;
        clause_choice_consider(choice,c);
        return true;
    }
    if (!c->verb && !c->semantic_roles) return false;
    if (c->aspectual && !c->time) {
        size_t longest = 0;
        if (c->observations || c->interaction_activity) {
            for (size_t i = 1; i < sizeof(times)/sizeof(*times); ++i) {
                size_t width = strlen(times[i].ja);
                if (width > longest && particle_at(s,0,times[i].ja)) longest = width;
            }
        }
        bool found = false;
        for (size_t i = 1; i < sizeof(times)/sizeof(*times); ++i) {
            Slice rest = s;
            size_t width = strlen(times[i].ja);
            if (!time_available((Time)i,c->observations || c->interaction_activity) || (longest && width != longest) ||
                !consume_prefix(&rest,times[i].ja)) continue;
            if (c->observations || c->interaction_activity) (void)consume_prefix(&rest,"は");
            (void)consume_prefix(&rest,"、");
            Clause trial = *c;
            trial.time = (Time)i;
            if (c->observations || c->interaction_activity) trial.time_surface = slice(s.text,width);
            if (japanese_arguments_search(rest,&trial,choice,ambiguous_initial_site)) found = true;
        }
        if (found) return true;
    }
    if (c->observations && !c->negative && c->finite_surface.bytes) {
        static const struct { const char *text; bool dialogue; } degree[] = {
            {"とても",false},{"かなり",false},{"すごく",false},{"本当に",false},{"ほんとに",false},
            {"少し",true},{"やや",true}
        };
        for (size_t i = 0; i < sizeof(degree)/sizeof(*degree); ++i) {
            if ((degree[i].dialogue && !c->interaction_activity) || !exact(s,degree[i].text)) continue;
            c->finite_surface = slice(s.text,(size_t)(c->finite_surface.text-s.text)+c->finite_surface.bytes);
            if (!clause_roles_match(c) ||
                (ambiguous_initial_site && !present(&c->subject) && !present(&c->object) &&
                 !c->adjunct && !c->time && !c->manner)) return false;
            clause_choice_consider(choice,c);
            return true;
        }
    }
    if (c->extended && !c->manner && !c->negative) {
        Slice rest=s;
        const Modifier *manner=modifier_japanese_prefix(&rest,manners,sizeof(manners)/sizeof(*manners),
                                                         c->dictionary_modifiers ? md_generated_adverbs_ja : NULL,
                                                         c->dictionary_modifiers ? sizeof(md_generated_adverbs_ja)/sizeof(*md_generated_adverbs_ja) : 0u);
        if (manner) {
            Clause trial = *c;
            trial.manner = manner;
            if (japanese_arguments_search(after_japanese_constituent(rest,&trial),&trial,choice,
                                          ambiguous_initial_site)) return true;
        }
    }
    static const ArgumentRelation position_particles[] = {
        {ARG_DESTINATION,NULL,"の中に",0},{ARG_DESTINATION,NULL,"に",0},
        {ARG_SUBJECT,NULL,"は",0},{ARG_SUBJECT,NULL,"が",0}
    };
    const ArgumentRelation *particles = c->place ? position_particles : argument_relations;
    size_t count = c->place ? sizeof(position_particles)/sizeof(*position_particles) :
                             sizeof(argument_relations)/sizeof(*argument_relations);
    Verb frame = verb_argument_frame(c);
    bool found = false;
    for (size_t i = 0; i < count; ++i) {
        const ArgumentRelation *p = &particles[i];
        unsigned possible_roles = c->unbound_predicate_arguments ?
                                  unbound_japanese_argument_options(particles,count,p) : p->role;
        unsigned role = c->unbound_predicate_arguments ? unbound_japanese_argument_role(possible_roles) :
                        (c->place ? ARG_DESTINATION : frame.roles) & p->role;
        if (c->passive_voice && p->japanese) {
            if (!strcmp(p->japanese,"を")) continue;
            if (!strcmp(p->japanese,"によって")) role = ARG_SUBJECT;
            else if (!strcmp(p->japanese,"に")) {
                if (frame.roles & (ARG_DESTINATION|ARG_RECIPIENT|ARG_INTERLOCUTOR)) continue;
                role = ARG_SUBJECT;
            } else if ((p->role & ARG_SUBJECT) &&
                       (!strcmp(p->japanese,"は") || !strcmp(p->japanese,"が"))) {
                role = ARG_DIRECT;
            }
        }
        if (p->japanese && !strcmp(p->japanese,"へ") && c->verb &&
            (frame.roles & ARG_RECIPIENT) && !(frame.roles & ARG_DESTINATION))
            role = ARG_RECIPIENT;
        bool site = c->semantic_roles && p->role == ARG_SITE &&
                    (c->unbound_predicate_arguments || !role);
        if (site) {
            if (present(&c->site) || c->locative == LOCATIVE_SITE) continue;
            role = ARG_SITE;
        } else if (c->semantic_roles && !c->passive_voice && p->role == ARG_SUBJECT) {
            if (present(&c->subject) || c->mood == DIRECTIVE) continue;
            role = ARG_SUBJECT;
        } else if (!role ||
                   (role == ARG_DIRECT && present(&c->object)) ||
                   ((role & (ARG_DESTINATION|ARG_RECIPIENT)) && c->adjunct != 0) ||
                   (role == ARG_SITE && present(&c->site)) ||
                    (role != ARG_UNRESOLVED &&
                     !(role & (ARG_DIRECT|ARG_DESTINATION|ARG_RECIPIENT|ARG_SITE|ARG_SUBJECT)) &&
                    clause_has_argument(c,role))) continue;
        for (size_t at = 1; at < s.bytes; ++at) {
            Entity argument = {0};
            bool ambiguous_site = false;
            if (!p->japanese || !particle_at(s,at,p->japanese)) continue;
            Slice raw = trim(slice(s.text,at));
            size_t after = at+strlen(p->japanese);
            if (!strcmp(p->japanese,"へ") && role == ARG_RECIPIENT &&
                particle_at(s,after,"の")) after += strlen("の");
            Clause trial = *c;
            if (c->locative_references && exact(raw,"そこ")) {
                if (c->locative || (role != ARG_SITE && role != ARG_DESTINATION) || !linked_place(c,role) ||
                    (c->place && i == 0)) continue;
                /* Decide whether clause-initial そこで is locative after the
                   following arguments have been parsed. */
                ambiguous_site = role == ARG_SITE && !present(&c->subject) &&
                    !present(&c->object) && !c->adjunct && !c->time && !c->manner;
                trial.locative = site ? LOCATIVE_SITE : LOCATIVE_LOCATION;
            } else if (c->dialogue_references && role == ARG_DIRECT && japanese_dialogue_reference(raw,NULL)) {
                argument = (Entity){.head={.opaque=true,.surface=raw}};
            } else if (!japanese_entity(slice(s.text,at),role != ARG_SUBJECT,true,c,&argument)) continue;
            if (site) { trial.site = argument; trial.site_link = "at"; }
            else if (role == ARG_SUBJECT) {
                trial.subject = argument;
                if (c->interaction_activity) trial.interaction_subject = raw;
            } else if (role == ARG_DIRECT) {
                trial.object = argument;
                if (c->interaction_activity) trial.interaction_object = raw;
            } else if (role & (ARG_DESTINATION|ARG_RECIPIENT)) {
                trial.location = argument;
                trial.adjunct = role;
                trial.location_marker = p->japanese;
                if (c->interaction_activity && role == ARG_RECIPIENT)
                    trial.interaction_counterpart = raw;
                if (c->place) trial.place = i == 0 ? PLACE_WITHIN : PLACE_AT;
            } else if (role == ARG_UNRESOLVED ?
                       !clause_add_argument_options(&trial,argument,possible_roles) :
                       !clause_add_argument(&trial,role,argument)) continue;
            if (c->interaction_activity && role == ARG_INTERLOCUTOR)
                trial.interaction_counterpart = raw;
            if (!c->place && c->composite_predicates && (role & (ARG_DESTINATION|ARG_RECIPIENT|ARG_SITE)) &&
                particle_at(s,after,"は")) {
                if (site) trial.site_topic = true;
                else trial.topic_location_particle = p->japanese;
                after += strlen("は");
            }
            Slice rest = after_japanese_constituent(slice(s.text+after,s.bytes-after),&trial);
            if (japanese_arguments_search(rest,&trial,choice,
                                          ambiguous_initial_site || ambiguous_site)) found = true;
        }
    }
    return found;
}

static bool japanese_arguments(Slice s, Clause *c) {
    ClauseChoice choice = {0};
    if (!japanese_arguments_search(s,c,&choice,false)) return false;
    return clause_choice_result(&choice,c);
}

static bool japanese_participants(Slice s, const Clause *shared, Clause *c) {
    static const char *const markers[] = {"は","が"};
    s = trim(s);
    if (c->passive_voice) {
        if (!japanese_arguments(s,c)) return false;
        return present(&c->object) && clause_roles_match(c) && locative_uncontested(c);
    }
    if (c->semantic_roles) {
        if (!japanese_arguments(s,c)) return false;
        if (shared && c->mood == STATEMENT && !c->passive_voice && !present(&c->subject))
            c->subject = shared->subject;
        return clause_roles_match(c) && locative_uncontested(c);
    }
    if (c->mood == DIRECTIVE) return japanese_arguments(s,c);
    for (size_t i = 0; i < sizeof(markers)/sizeof(*markers); ++i) {
        size_t n = strlen(markers[i]);
        for (size_t at = 1; at < s.bytes; ++at) {
            Entity subject;
            if (!particle_at(s,at,markers[i]) || !japanese_entity(slice(s.text,at),false,true,c,&subject))
                continue;
            Clause trial = *c;
            trial.subject = subject;
            Slice rest = after_japanese_constituent(slice(s.text+at+n,s.bytes-at-n),&trial);
            if (japanese_arguments(rest,&trial)) {
                *c = trial;
                return true;
            }
        }
    }
    if (c->mood != STATEMENT || (!shared && !c->semantic_roles)) return false;
    if (shared) c->subject = shared->subject;
    return japanese_arguments(s,c);
}

static bool ordered_time(Join join) { return join == JOIN_BEFORE || join == JOIN_AFTER; }

static Tense japanese_relative_tense(Join join) { return join == JOIN_BEFORE ? PRESENT : PAST; }

static const char *dependent_predicate(const Predicate *p, Join join, const char *normal,
                                       char scratch[96]) {
    Slice stem = slice(p->ja,strlen(p->ja));
    if (join < JOIN_IF || normal != p->ja || !consume_suffix(&stem,"だ")) return normal;
    memcpy(scratch,stem.text,stem.bytes);
    const char *ending = join == JOIN_IF ? "" : "な";
    memcpy(scratch+stem.bytes,ending,strlen(ending)+1);
    return scratch;
}

static bool parse_japanese(Slice input, const MdLanguageOptions *o, Join dependent,
                           const Clause *shared, Clause *out) {
    Slice s = input;
    bool inflected = inflected_condition(dependent);
    bool hypothetical = o->conditional_inflection && (dependent == JOIN_IF || inflected) &&
                        consume_prefix(&s,"もし");
    if (hypothetical) {
        s = trim(s);
        (void)consume_prefix(&s,"、");
        s = trim(s);
    }
    bool question = consume_suffix(&s,"？") || consume_suffix(&s,"?");
    if (!question) {
        if (!consume_suffix(&s,"。") && !consume_suffix(&s,"！")) (void)consume_suffix(&s,".");
    }
    if (consume_suffix(&s,"か")) question = true;
    if (question) (void)consume_suffix(&s,"の");
    Time time = TIME_NONE;
    for (size_t i = 1; !o->observations && i < TIME_RECENTLY; ++i)
        if ((i != TIME_YET || o->semantic_roles) && consume_prefix(&s,times[i].ja)) {
            (void)consume_prefix(&s,"は");
            (void)consume_prefix(&s,"、");
            time = (Time)i;
            break;
        }
    size_t verb_count;
    const Verb *inventory = clause_verbs(&(Clause){.semantic_roles=o->semantic_roles},&verb_count);
    size_t adjectives_count=adjective_count(o->dictionary_modifiers);
    ClauseChoice choice = {0};
    size_t inventory_types = o->observations ? (o->interaction_activity ? 5u : 4u) :
                             o->predicative_aspect ? 7u : o->semantic_roles ? 3u : 2u;
    for (size_t type = 0; type < inventory_types; ++type) {
        if (o->observations && (type == 0 || type == 2)) continue;
        bool position = type == 5, typed_quality = type == 6;
        unsigned aspects = o->predicative_aspect && type != 0 && !position ? STATE_PERSIST+1u : 1u;
        size_t n = type == 0 ? verb_count : type == 1 ? sizeof(predicates)/sizeof(*predicates) :
                    type == 2 ? adjectives_count :
                    position ? 2u : typed_quality ? sizeof(predicative_senses)/sizeof(*predicative_senses) :
                    sizeof(state_words)/sizeof(*state_words);
        for (size_t candidate = 0; candidate < n*aspects; ++candidate) {
            size_t entry = candidate % n;
            const Modifier *adjective = type == 2 ? adjective_at(entry,o->dictionary_modifiers) : NULL;
            const char *basic = type == 1 ? predicates[entry].en : adjective ? adjective->en : NULL;
            if (o->predicative_aspect && basic && predicative_sense(slice(basic,strlen(basic)))) continue;
            const StateWord *observation = type == 3 || type == 4 ? &state_words[entry] : NULL;
            const Verb *state_verb = type == 4 ? observation->japanese_alternate :
                                     observation ? observation->japanese_verb : NULL;
            const Verb *verb = type == 0 ? &inventory[entry] : o->observations ? state_verb : NULL;
            if ((type == 4 && !state_verb) || (observation && !state_verb && !observation->adjective.ja)) continue;
            if (o->observations && type == 1 &&
                !state_word(slice(predicates[entry].en,strlen(predicates[entry].en)))) continue;
            unsigned forms = verb && o->aspectual ? 40u :
                             verb && o->semantic_roles ? 24u : verb && !question ? 10u : 8u;
            unsigned voices = 1u;
            if (verb) {
                Clause probe = clause_from_language_options(o);
                probe.verb = verb;
                if ((verb_argument_frame(&probe).roles & ARG_DIRECT) && english_participle(verb))
                    voices = 2u;
            }
            for (unsigned form = 0; form < forms; ++form) {
                if (form >= 24u && form < 32u) continue;
                if ((form & 8u) && (question || form >= 10u)) continue;
                if ((form & 16u) && (form & 2u)) continue;
                if (inflected && ((form & 10u) || (dependent == FORM_BA && (form & 4u)))) continue;
                for (unsigned voice = 0; voice < voices; ++voice) {
                Clause c = clause_from_language_options(o);
                Verb passive_verb = {0};
                char passive_lemma[128] = {0};
                bool passive_voice = voice != 0u;
                c.explicit_hypothesis = hypothetical;
                c.state_aspect = (PredicativeAspect)(candidate/n);
                if (position) {
                    c.place = PLACE_AT;
                    c.placement_subject_types = entry ? POSITION_PHYSICAL : POSITION_ANIMATE;
                }
                c.time = time;
                c.compose_dialogue = o->compose_dialogue;
                c.japanese_entry = o->transport_entry;
                c.mixed_script_nominals = o->mixed_script_nominals;
                c.reader_commas = o->reader_commas;
                c.tense = (form & 2u) ? PAST : PRESENT;
                c.negative = (form & 1u) != 0;
                c.ability = (form & 16u) != 0;
                c.progressive = (form & 32u) != 0;
                bool polite = (form & 4u) != 0;
                c.mood = (form & 8u) ? DIRECTIVE : question ? QUESTION : STATEMENT;
                char finite[96];
                const char *ending;
                c.state_word = observation;
                if (verb) {
                    c.verb = verb;
                    if (!verb_available(&c,c.verb,false) ||
                        (ambient_clause(&c) && (c.mood == DIRECTIVE || c.ability)) ||
                        ((verb->flags & VB_VERBAL_NEW) && !c.progressive)) continue;
                    if (passive_voice) {
                        if (c.ability || c.mood == DIRECTIVE ||
                            !japanese_passive_verb(&passive_verb,passive_lemma,c.verb)) continue;
                        c.passive_voice = true;
                        c.passive_participle = english_participle(c.verb);
                        if (!c.passive_participle) continue;
                    }
                    if (c.verbal_aspect && c.mood != DIRECTIVE && !c.ability) {
                        VerbalAspect lexical = verb_aspect(verb)->aspect;
                        if (c.progressive || lexical == VERBAL_DURATIVE_STATE)
                            c.verbal_kind = lexical;
                        if (c.progressive && c.verbal_kind == VERBAL_SIMPLE && (verb->flags & VB_ACTIVITY))
                            c.verbal_kind = VERBAL_ACTIVITY;
                    }
                } else if (type == 1) {
                    c.predicate = &predicates[entry];
                } else if (typed_quality) {
                    c.predicative_sense = &predicative_senses[entry];
                    c.quality = &c.predicative_sense->surface;
                } else if (observation) {
                    c.quality = &observation->adjective;
                } else if (!position) {
                    c.quality = predicate_quality(adjective);
                    if (!c.quality) continue;
                }

                if (inflected) {
                    Clause finite_clause = c;
                    if (passive_voice) finite_clause.verb = &passive_verb;
                    if (c.mood != STATEMENT || !japanese_conditional(finite,&finite_clause,dependent,polite)) continue;
                    ending = finite;
                } else if (c.verb) {
                    const Verb *form_verb = passive_voice ? &passive_verb : c.verb;
                    if (c.progressive) japanese_progressive(finite,form_verb,c.tense,c.negative,polite);
                    else if (c.ability) japanese_ability(finite,form_verb,c.negative,polite);
                    else japanese_finite(finite,form_verb,c.tense,c.negative,polite,c.mood);
                    ending = finite;
                } else if (c.place) {
                    japanese_position(finite,&c,c.tense,polite);
                    ending = finite;
                } else if (state_verb && c.state_aspect == STATE_STATIC) {
                    japanese_progressive(finite,state_verb,c.tense,c.negative,polite);
                    ending = finite;
                } else if (c.state_aspect != STATE_STATIC) {
                    if (type == 4 || !japanese_state_aspect(finite,&c,c.tense,polite,dependent,false)) continue;
                    ending = finite;
                } else if (c.predicate) {
                    ending = japanese_predicate(c.predicate,c.tense,c.negative,polite,finite);
                    ending = dependent_predicate(c.predicate,dependent,ending,finite);
                } else {
                    japanese_quality(finite,c.quality,c.tense,c.negative,polite,dependent);
                    ending = finite;
                }
                Slice prefix = s;
                bool matched = consume_suffix(&prefix,ending);
                if (!matched && !inflected && c.state_aspect == STATE_PERSIST &&
                    japanese_state_aspect(finite,&c,c.tense,polite,dependent,true))
                    matched = consume_suffix(&prefix,finite);
                if (!matched && inflected && alternate_japanese_condition(finite,dependent))
                    matched = consume_suffix(&prefix,finite);
                if (!matched && o->observations && observation && c.mood == STATEMENT) {
                    if (c.progressive) {
                        const char *standard = japanese_progressive_suffix(c.tense,c.negative,polite);
                        (void)replace_japanese_ending(finite,standard,standard+strlen("い"));
                        matched = consume_suffix(&prefix,finite);
                    } else if (c.quality && !polite && !c.negative && c.tense == PRESENT &&
                               replace_japanese_ending(finite,"だ","")) {
                        matched = consume_suffix(&prefix,finite);
                    }
                }
                if (!matched && !inflected && !c.negative && c.verb && c.mood == DIRECTIVE &&
                    c.grammar_profile >= MD_LANGUAGE_GRAMMAR_COMPOSITIONAL) {
                    japanese_te_form(finite,c.verb);
                    matched=consume_suffix(&prefix,finite);
                    if (!matched) matched=japanese_imperative_suffix(&prefix,c.verb);
                }
                if (!matched) {
                    if (!c.semantic_roles || dependent != JOIN_AFTER || !c.verb ||
                        c.tense != PAST || c.negative || c.mood != STATEMENT || polite || c.ability || c.progressive)
                        continue;
                    japanese_te_form(finite,c.verb);
                    if (!consume_suffix(&prefix,finite)) continue;
                }
                if (o->composite_predicates || o->observations || o->interaction_activity)
                    c.finite_surface = slice(prefix.text+prefix.bytes,s.bytes-prefix.bytes);
                if (!japanese_participants(prefix,ambient_clause(&c) ? NULL : shared,&c) ||
                    (c.verbal_kind == VERBAL_RESULT_STATE && c.manner) ||
                    (c.place && !present(&c.location) && c.locative != LOCATIVE_LOCATION) ||
                    (ambient_clause(&c) && present(&c.subject))) continue;
                if (c.verb && c.progressive && c.negative && c.time == TIME_YET) {
                    c.perfect = true;
                    c.progressive = false;
                }
                if (!c.passive_voice && c.verb && c.progressive && c.verbal_kind == VERBAL_SIMPLE &&
                    !(c.verb->flags & VB_ACTIVITY)) continue;
                if ((c.time == TIME_YET && !c.negative) ||
                    (c.progressive && c.negative && c.verbal_kind != VERBAL_RESULT_STATE &&
                     c.verbal_kind != VERBAL_DURATIVE_STATE && !inflected &&
                     c.time != TIME_NOW && !observation)) continue;
                if (inflected) {
                    c.tense = past_time(c.time) ? PAST : PRESENT;
                    if (c.ability && c.tense == PAST) continue;
                } else if (ordered_time(dependent)) {
                    if ((!c.verb && c.state_aspect != STATE_CHANGE) || c.negative || c.progressive ||
                        c.tense != japanese_relative_tense(dependent))
                        continue;
                } else {
                    if (c.mood != DIRECTIVE && past_time(c.time) && c.tense != PAST) continue;
                    if (o->observations && future_time(c.time) && c.tense == PAST) continue;
                    if (c.mood != DIRECTIVE && future_time(c.time) && c.tense == PRESENT)
                        c.tense = FUTURE;
                }
                if (!o->semantic_roles) {
                    *out = c;
                    return true;
                }
                clause_choice_consider(&choice,&c);
                }
            }
        }
    }
    return clause_choice_result(&choice,out);
}


/* Each dependent relation stores its qualifier first, regardless of surface order.
   Unmarked mixtures of relations are held because their scope is underdetermined. */
static const struct { const char *en, *ja, *separator, *ja_alternate; } join_words[] = {
    {NULL,NULL,NULL,NULL},
    {"and","、そして",", and ",NULL},{"or","、または"," or ",NULL},
    {"but","が、",", but ",NULL},{"then","、それから",", then ",NULL},
    {"if","なら、",NULL,NULL},{"because","ので、",NULL,NULL},
    {"when","とき、",NULL,NULL},{"although","のに、",NULL,NULL},
    {"before","前に、",NULL,"前、"},{"after","後に、",NULL,"後で"},
    {"while","間に、",NULL,"間、"}
};

static const struct { Join relation; const char *english, *japanese; } join_aliases[] = {
    {JOIN_THEN,"next","次に"},{JOIN_THEN,NULL,"つぎに"},
    {JOIN_THEN,NULL,"続いて"},{JOIN_THEN,NULL,"その後"}
};

static bool english_boundary(Slice s, size_t at);

static Join read_join_alias(Slice source, size_t at, bool english, size_t last, size_t *width) {
    if (at > source.bytes) return JOIN_NONE;
    for (size_t i = 0; i < sizeof(join_aliases)/sizeof(*join_aliases); ++i) {
        Join relation = join_aliases[i].relation;
        const char *surface = english ? join_aliases[i].english : join_aliases[i].japanese;
        if (!surface) continue;
        size_t bytes = strlen(surface);
        if ((size_t)relation > last || bytes > source.bytes-at ||
            (english ? !folded(slice(source.text+at,bytes),surface) ||
                       !english_boundary(source,at+bytes) :
                       memcmp(source.text+at,surface,bytes) != 0)) continue;
        *width = bytes;
        return relation;
    }
    return JOIN_NONE;
}

enum { LANGUAGE_NODE_LIMIT = MD_LANGUAGE_CONDITION_NODE_LIMIT, LANGUAGE_GROUP_LIMIT = 8 };
typedef struct {
    Clause clause;
    Slice source, raw, connector, tense_basis;
    Join join, condition_form;
    size_t first, second;
    Mood mood;
    bool grouped, opaque;
} SentenceNode;
typedef struct {
    SentenceNode nodes[LANGUAGE_NODE_LIMIT];
    size_t count;
} Sentence;

static const struct { const char *open, *close; bool quote; } language_groups[] = {
    {"(",")",false},{"（","）",false},{"[","]",false},{"［","］",false},
    {"「","」",true},{"『","』",true},{"\"","\"",true},{"“","”",true}
};

typedef struct {
    Join join, lead, condition_form;
    size_t begin, end, first_comma, group_end;
    bool reason_first;
} SentenceSplit;

static Join japanese_condition_form(Slice source, size_t at) {
    size_t bytes = strlen("た");
    if (at >= bytes && particle_at(source,at,"ら、") &&
        (particle_at(source,at-bytes,"た") || particle_at(source,at-bytes,"だ"))) return FORM_TARA;
    return particle_at(source,at,"ば、") ? FORM_BA : JOIN_NONE;
}

static bool english_boundary(Slice s, size_t at) {
    return at == s.bytes || blank((unsigned char)s.text[at]) || s.text[at] == ',';
}

static Join read_join(Slice s, size_t at, bool english, const MdLanguageOptions *options, size_t *width) {
    if (english && at && !english_boundary(s,at-1)) return JOIN_NONE;
    if (!english && options->draft_literal && at >= strlen("こと") &&
        particle_at(s,at-strlen("こと"),"ことと")) {
        *width = strlen("と");
        return JOIN_AND;
    }
    if (english && s.bytes-at >= 8 && folded(slice(s.text+at,8),"and then") &&
        english_boundary(s,at+8)) {
        *width = 8;
        return JOIN_THEN;
    }
    if (!english && options->semantic_roles && particle_at(s,at,"後、")) {
        *width = strlen("後");
        return JOIN_AFTER;
    }
    if (!english && options->semantic_roles && at >= strlen("て") && particle_at(s,at,"から、") &&
        (!memcmp(s.text+at-strlen("て"),"て",strlen("て")) ||
         !memcmp(s.text+at-strlen("で"),"で",strlen("で")))) {
        *width = strlen("から");
        return JOIN_AFTER;
    }
    size_t last = options->aspectual ? JOIN_WHILE : options->discourse ? JOIN_AFTER : JOIN_CONCESSION;
    for (size_t i = JOIN_AND; i <= last; ++i) {
        const char *word = english ? join_words[i].en : join_words[i].ja;
        size_t n = strlen(word);
        if (!english && (ordered_time((Join)i) || i == JOIN_WHILE)) {
            const char *alternate = join_words[i].ja_alternate;
            if (particle_at(s,at,alternate)) {
                *width = strlen(alternate);
                return (Join)i;
            }
            n -= strlen("、");
        }
        if (n > s.bytes-at) continue;
        if (english ? folded(slice(s.text+at,n),word) && english_boundary(s,at+n) :
                      !memcmp(s.text+at,word,n)) {
            *width = n;
            return (Join)i;
        }
    }
    return read_join_alias(s,at,english,last,width);
}

static MdLanguageLink independent_link(Join join);

static Join sentence_initial_join(Slice source, bool english, const MdLanguageOptions *options,
                                  size_t *width)
{
    Slice start = trim(source);
    size_t offset = (size_t)(start.text-source.text);
    size_t marker = 0;
    if (english) {
        Join join = read_join(start,0,true,options,&marker);
        if (independent_link(join) == MD_LANGUAGE_LINK_NONE) return JOIN_NONE;
        *width = offset+marker;
        return join;
    }

    size_t punctuation = consume_prefix(&start,"、") ? strlen("、") : 0u;
    static const Join candidates[] = {JOIN_AND,JOIN_THEN};
    for (size_t i = 0; i < sizeof(candidates)/sizeof(*candidates); ++i) {
        Join join = candidates[i];
        const char *word = join_words[join].ja;
        if (particle_at((Slice){word,strlen(word)},0,"、")) word += strlen("、");
        size_t bytes = strlen(word);
        if (bytes > start.bytes || memcmp(start.text,word,bytes)) continue;
        *width = offset+punctuation+bytes;
        return join;
    }
    size_t alias_bytes = 0;
    Join alias = read_join_alias(start,0,false,JOIN_THEN,&alias_bytes);
    if (independent_link(alias) != MD_LANGUAGE_LINK_NONE) {
        *width = offset+punctuation+alias_bytes;
        return alias;
    }
    return JOIN_NONE;
}

static Slice after_sentence_initial_join(Slice source, size_t width, bool english)
{
    Slice rest = trim(slice(source.text+width,source.bytes-width));
    if (english) (void)consume_prefix(&rest,",");
    else (void)consume_prefix(&rest,"、");
    return trim(rest);
}

enum { READER_COMMA_LIMIT = 4 };
typedef struct {
    Slice surface;
    bool contained, needs_finite;
} BoundaryChoice;
typedef struct {
    BoundaryChoice choices[READER_COMMA_LIMIT], pending;
    size_t count;
} LanguageBoundaries;

static bool relation_overlaps_particle(Slice source, size_t at, size_t width) {
    for (size_t i = 0; i < sizeof(argument_relations)/sizeof(*argument_relations); ++i) {
        const char *particle = argument_relations[i].japanese;
        if (!particle) continue;
        size_t bytes = strlen(particle);
        if (bytes + strlen("、") == width && particle_at(source,at,particle) &&
            particle_at(source,at+bytes,"、")) return true;
    }
    return false;
}

static bool sentence_split(Slice s, bool english, const MdLanguageOptions *options,
                           LanguageBoundaries *boundaries, SentenceSplit *split) {
    size_t expected[LANGUAGE_GROUP_LIMIT], depth = 0;
    bool mixed = false;
    split->first_comma = s.bytes;
    for (size_t at = 0; at < s.bytes;) {
        if (depth) {
            size_t kind = expected[depth-1];
            const char *close = language_groups[kind].close;
            if (particle_at(s,at,close)) {
                at += strlen(close);
                if (!--depth && !split->group_end) split->group_end = at;
                continue;
            }
            if (language_groups[kind].quote) {
                ++at;
                continue;
            }
        }
        size_t group = 0;
        for (; group < sizeof(language_groups)/sizeof(*language_groups); ++group)
            if (particle_at(s,at,language_groups[group].open)) break;
        if (group != sizeof(language_groups)/sizeof(*language_groups)) {
            if (depth == LANGUAGE_GROUP_LIMIT) return false;
            expected[depth++] = group;
            at += strlen(language_groups[group].open);
            continue;
        }
        if (depth) {
            ++at;
            continue;
        }
        if (s.text[at] == ',' && split->first_comma == s.bytes) split->first_comma = at;
        size_t width = 0;
        bool reason_first = false;
        if (english && options->aspectual && at && s.bytes-at >= 2 &&
            folded(slice(s.text+at,2),"so") && english_boundary(s,at+2)) {
            size_t before = at;
            while (before && blank((unsigned char)s.text[before-1])) --before;
            reason_first = before > 0 && s.text[before-1] == ',';
        }
        Join form = !english && options->conditional_inflection ? japanese_condition_form(s,at) : JOIN_NONE;
        Join join = reason_first ? JOIN_CAUSE : form != JOIN_NONE ? JOIN_IF :
                    read_join(s,at,english,options,&width);
        if (reason_first) width = 2;
        else if (form != JOIN_NONE) width = strlen("ら、");
        if (join == JOIN_NONE) {
            ++at;
            continue;
        }
        /* Unpunctuated temporal surfaces can also be part of an inflected
           predicate. Either interpretation must satisfy the full tree grammar. */
        bool temporal_overlap = !english && options->composite_predicates &&
                                (ordered_time(join) || join == JOIN_WHILE) &&
                                !(width >= strlen("、") && particle_at(s,at+width-strlen("、"),"、")) &&
                                !particle_at(s,at+width,"、");
        if (boundaries && (temporal_overlap || relation_overlaps_particle(s,at,width))) {
            size_t choice = 0;
            while (choice < boundaries->count && boundaries->choices[choice].surface.text != s.text+at) ++choice;
            if (choice == boundaries->count) {
                boundaries->pending = (BoundaryChoice){.surface=slice(s.text+at,width),.needs_finite=temporal_overlap};
                return false;
            }
            if (boundaries->choices[choice].contained) {
                at += width;
                continue;
            }
        }
        if (!at && english && join >= JOIN_IF) {
            split->lead = join;
        } else if (split->join == JOIN_NONE) {
            split->join = join;
            split->begin = at;
            split->end = at+width;
            split->reason_first = reason_first;
            split->condition_form = form;
        } else if (join != split->join || (join != JOIN_AND && join != JOIN_OR && join != JOIN_THEN)) {
            mixed = true;
        }
        at += width;
    }
    return !depth && (split->lead || !mixed);
}

static Slice before_join(Slice s, size_t at) {
    Slice left = trim(slice(s.text,at));
    (void)consume_suffix(&left,",");
    return trim(left);
}

static bool participant_in_context(const Entity *entity) {
    return entity->head.name.bytes || entity->head.pronoun || entity->head.possessor || entity->head.lexical.entry ||
           (entity->head.sense && (entity->head.sense_types & (MD_SEM_PERSON|MD_SEM_ANIMAL|MD_SEM_ORGANIZATION))) ||
           (entity->head.noun && entity->head.noun->participant);
}

static const Clause *shared_predicate_subject(const SentenceNode *left, Join join, bool english,
                                              bool resolve_by_roles) {
    if (left->join || left->mood != STATEMENT || !present(&left->clause.subject) || join >= JOIN_IF)
        return NULL;
    const Clause *clause = &left->clause;
    if (english) return clause;
    /* Keep omitted arguments open until discourse candidates meet the next verb's role frame. */
    if (resolve_by_roles || (join != JOIN_AND && join != JOIN_THEN) || clause->subject.head.possessor ||
        participant_in_context(&clause->object) || participant_in_context(&clause->location))
        return NULL;
    return clause;
}

static bool principal_tense(const Sentence *sentence, size_t index, Tense *tense) {
    const SentenceNode *node = &sentence->nodes[index];
    if (node->join == JOIN_NONE) {
        if (node->clause.ambiguous_tense) return false;
        *tense = node->clause.tense;
        return true;
    }
    if (!principal_tense(sentence,node->second,tense)) return false;
    if (node->join >= JOIN_IF) return true;
    Tense other;
    return principal_tense(sentence,node->first,&other) && other == *tense;
}

static void set_tense_from(SentenceNode *node, Tense tense, Slice basis) {
    node->clause.tense = tense;
    node->clause.ambiguous_tense = false;
    node->tense_basis = basis;
}

static bool simple_asserted_event(const SentenceNode *node, Tense tense) {
    const Clause *event = &node->clause;
    return node->join == JOIN_NONE && (event->verb || event->state_aspect == STATE_CHANGE) &&
           event->mood == STATEMENT &&
           !event->ambiguous_tense && event->tense == tense &&
           !event->negative && !event->ability && !event->progressive && event->verbal_kind == VERBAL_SIMPLE;
}

static const Entity *clause_topic(const Clause *clause) {
    return clause->passive_voice && present(&clause->object) ? &clause->object : &clause->subject;
}

/* Only a completed past event establishes past sequence tense. */
static bool historical_event(const SentenceNode *node) {
    return simple_asserted_event(node,PAST);
}

static bool inherit_sequence_tense(SentenceNode *next, Slice basis) {
    if (next->join != JOIN_NONE || next->mood != STATEMENT ||
        !next->clause.ambiguous_tense || next->clause.time != TIME_NONE) return false;
    set_tense_from(next,PAST,basis);
    return true;
}

static bool ordered_events(const SentenceNode *earlier, const SentenceNode *later) {
    if (earlier->join || later->join) return true;
    const Clause *a = &earlier->clause, *b = &later->clause;
    return ordered_intervals(a->time,b->time) &&
           (a->ambiguous_tense || b->ambiguous_tense || a->tense != FUTURE || b->tense != PAST);
}

static bool normalize_temporal_anchor(Sentence *sentence, const SentenceNode *relation, bool english) {
    SentenceNode *anchor = &sentence->nodes[relation->first];
    SentenceNode *main = &sentence->nodes[relation->second];
    Clause *event = &anchor->clause;
    /* A clause describing a stated event supplies a boundary. An unfulfilled
       event, a state, and an unspecified combination need a richer time model. */
    if (anchor->join || (!event->verb && event->state_aspect != STATE_CHANGE) ||
        event->mood != STATEMENT || event->negative ||
        event->future_auxiliary || event->ability || event->progressive ||
        event->verbal_kind != VERBAL_SIMPLE) return false;
    if (english && relation->join == JOIN_BEFORE && historical_event(anchor) &&
        main->join == JOIN_NONE && main->mood == STATEMENT && main->clause.ambiguous_tense &&
        main->clause.time == TIME_NONE)
        set_tense_from(main,PAST,anchor->source);
    Tense tense;
    if (!principal_tense(sentence,relation->second,&tense)) return false;
    Tense anchored = past_time(event->time) ? PAST : future_time(event->time) ? PRESENT :
                     tense == PAST ? PAST : PRESENT;
    if (event->ambiguous_tense) {
        /* An event before a known past event must also be past. The reverse
           ordering leaves open whether the other event has happened yet. */
        if (!english || relation->join != JOIN_AFTER || tense != PAST ||
            event->time != TIME_NONE || !historical_event(main)) return false;
        set_tense_from(anchor,PAST,main->source);
    }
    if (english && event->tense != anchored &&
        !(event->tense == FUTURE && future_time(event->time))) return false;
    event->tense = anchored;
    return true;
}

static bool normalize_overlap(Sentence *sentence, const SentenceNode *relation, bool english) {
    SentenceNode *anchor = &sentence->nodes[relation->first];
    SentenceNode *main = &sentence->nodes[relation->second];
    Clause *event = &anchor->clause;
    const Clause *concurrent = &main->clause;
    /* An explicit Japanese interval can use an ongoing activity or a state. */
    bool state = event->verbal_kind == VERBAL_RESULT_STATE || event->verbal_kind == VERBAL_DURATIVE_STATE;
    bool interval = event->progressive && (!state || !english);
    if (anchor->join || main->join || !interval || !concurrent->verb ||
        event->mood != STATEMENT || concurrent->mood != STATEMENT ||
        event->negative || concurrent->negative || concurrent->ability ||
        event->tense == FUTURE || concurrent->tense == FUTURE ||
        (event->time && concurrent->time && event->time != concurrent->time) ||
        (concurrent->time == TIME_NOW && event->tense == PAST)) return false;
    if (concurrent->ambiguous_tense)
        set_tense_from(main,event->tense,anchor->source);
    if (event->time == TIME_NOW && concurrent->tense != PRESENT) return false;
    if (event->tense == concurrent->tense) return true;
    /* Japanese relative nonpast can describe an activity underway at a
       past main event. An explicitly past qualifier cannot move forward. */
    if (english || event->tense != PRESENT || concurrent->tense != PAST) return false;
    if (state) set_tense_from(anchor,PAST,main->source);
    else event->tense = PAST;
    return true;
}

static bool independent_join(Join join) {
    return join == JOIN_AND || join == JOIN_BUT || join == JOIN_THEN;
}

static bool folded_ending(Slice word, const char *ending) {
    size_t bytes = strlen(ending);
    return word.bytes > bytes && folded(slice(word.text+word.bytes-bytes,bytes),ending);
}

static bool opaque_english_predicate(Slice word) {
    static const char *const function_words[] = {
        "a","an","the","this","that","these","those","of","with","without","through","by","for","to","at","in",
        "as","unless","until","since","once","though","whereas","where","when","whenever","wherever","provided",
        "lest","otherwise","however","therefore","rather","even","only","not","nor","yes","no","so","yet",
        "what","who","whom","whose","which","why","how"
    };
    if (!opaque_word(word,true,false)) return false;
    for (size_t i = JOIN_AND; i <= JOIN_WHILE; ++i)
        if (folded(word,join_words[i].en)) return false;
    for (size_t i = 0; i < sizeof(function_words)/sizeof(*function_words); ++i)
        if (folded(word,function_words[i])) return false;
    return true;
}

static unsigned opaque_english_verb_forms(Slice word) {
    unsigned forms=english_inflection_matches(word,0u,sizeof verb_inflections/sizeof *verb_inflections,
                                               false,ENGLISH_INFLECTION_ALL,NULL);
    if (forms) return forms;
    bool plural=false;
    MdSenseSet nominal=noun_readings(word,true,true,NUMBER_UNSPECIFIED,&plural);
    if (nominal.count || nominal.incomplete) return 0u;
    if (folded_ending(word,"ied") || folded_ending(word,"ed"))
        return ENGLISH_INFLECTION_PAST_SIMPLE|ENGLISH_INFLECTION_PARTICIPLE;
    if (folded_ending(word,"ing")) return ENGLISH_INFLECTION_PROGRESSIVE;
    if (folded_ending(word,"ies") || folded_ending(word,"es") || folded_ending(word,"s"))
        return ENGLISH_INFLECTION_THIRD_PERSON;
    return ENGLISH_INFLECTION_BASE;
}

static bool opaque_english_finite_tense(Slice word, const Entity *subject, Tense *tense) {
    if (!tense) return false;
    unsigned forms = opaque_english_verb_forms(word);
    bool base = (forms & ENGLISH_INFLECTION_BASE) != 0;
    bool past = (forms & ENGLISH_INFLECTION_PAST_SIMPLE) != 0;
    bool present = (forms & ENGLISH_INFLECTION_THIRD_PERSON) != 0;
    if (!subject && base) return false;
    if (past == present) return false;
    if (present) {
        if (subject) {
            if (!third_singular(subject)) return false;
        } else {
            for (size_t i = 0; i < sizeof(nouns)/sizeof(*nouns); ++i)
                if (nouns[i].plural && folded(word,nouns[i].plural)) return false;
            bool plural = false;
            MdSenseSet nominal = noun_readings(word,true,true,NUMBER_UNSPECIFIED,&plural);
            if (nominal.count || nominal.incomplete) return false;
        }
        *tense = PRESENT;
    } else *tense = PAST;
    return true;
}

static bool opaque_english_auxiliary_form(Slice word, const Clause *clause, const char *be) {
    unsigned forms = opaque_english_verb_forms(word);
    unsigned required = be ? ENGLISH_INFLECTION_PROGRESSIVE :
                        clause->perfect ? ENGLISH_INFLECTION_PARTICIPLE : ENGLISH_INFLECTION_BASE;
    return (forms & required) != 0;
}

static Clause opaque_grammar(const MdLanguageOptions *options) {
    return (Clause){.extended=options->extended,.dictionary_modifiers=options->dictionary_modifiers,
                    .contextual=options->contextual,.contextual_omissions=options->contextual_omissions,
                    .aspectual=options->aspectual,
                    .semantic_roles=options->semantic_roles,
                    .contextual_verb_selection=options->contextual_verb_selection,
                    .verb_argument_profiles=options->verb_argument_profiles,
                    .verb_profile_link_constraints=options->verb_profile_link_constraints,
                    .verb_profile_type_refinement=options->verb_profile_type_refinement,
                    .contextual_verb_profiles=options->contextual_verb_profiles,
                    .noun_morphology=options->noun_morphology,
                    .argument_subtypes=options->argument_subtypes,.transport_entry=options->transport_entry,
                    .strict_role_proof=options->strict_role_proof,
                    .composite_predicates=options->composite_predicates,
                    .multiword_predicates=options->multiword_predicates,
                    .separable_multiword_predicates=options->separable_multiword_predicates,
                     .nominal_relations=options->nominal_relations,
                     .nominal_relation_chains=options->nominal_relation_chains,
                     .interaction_activity=options->interaction_activity,
                     .unbound_predicate_arguments=options->interaction_activity || options->semantic_roles,
                    .opaque_nouns=true,.mixed_script_nominals=options->mixed_script_nominals,
                    .reader_commas=options->reader_commas,
                    .discourse_context=options->discourse_context};
}

static const Verb opaque_unbound_argument_frame = {
    .roles=ARG_DIRECT|ARG_DESTINATION|ARG_RECIPIENT|ARG_SITE|ARG_REASON|ARG_TOPIC|
           ARG_INTERLOCUTOR|ARG_SOURCE
};

static bool opaque_english_clause(Slice raw, const MdLanguageOptions *options, Clause *out) {
    if (!consume_suffix(&raw,".")) (void)consume_suffix(&raw,"!");
    Slice tokens[MAX_TOKENS];
    size_t n = english_tokens(raw,tokens), at = 0;
    if (!n) return false;

    Clause clause = opaque_grammar(options);
    clause.source_english = true;
    if (entity_prefix(tokens,n,&at,false,&clause,&clause.subject) && at < n) {
        size_t subject_end = at;
        size_t predicate_begin = at;
        bool third, present_form;
        const char *be = NULL;
        bool aux = clause_auxiliary(tokens[at],&clause,&third,&present_form,&be);
        if (aux) {
            ++at;
            if ((be && strcmp(be,copula(&clause.subject,clause.tense))) ||
                (present_form && third != third_singular(&clause.subject)) ||
                !consume_not(tokens,n,&at,&clause.negative)) return false;
        }
        if (at < n && opaque_english_predicate(tokens[at])) {
            Slice verb = tokens[at++];
            Tense predicate_tense = PRESENT;
            bool finite = !aux && opaque_english_finite_tense(verb,&clause.subject,&predicate_tense);
            if ((aux && opaque_english_auxiliary_form(verb,&clause,be)) || (!aux && finite)) {
                clause.opaque_predicate = token_span(tokens,predicate_begin,at);
                clause.lexical_verb_surface = verb;
                if (!aux) clause.tense = predicate_tense;
                else if (clause.tense == FUTURE) clause.future_auxiliary = true;
                if (options->interaction_activity) {
                    clause.finite_surface = verb;
                    clause.interaction_subject = token_span(tokens,0,subject_end);
                }
                if (at < n) {
                    size_t object_begin = at;
                    if (clause.unbound_predicate_arguments) {
                        clause.verb = &opaque_unbound_argument_frame;
                        if (!english_argument_groups(tokens,n,at,NULL,&clause)) return false;
                        clause.verb = NULL;
                    } else if (!entity_prefix(tokens,n,&at,true,&clause,&clause.object) || at != n) {
                        return false;
                    }
                    if (options->interaction_activity) clause.interaction_object = token_span(tokens,object_begin,n);
                }
                *out = clause;
                return true;
            }
        }
    }

    clause = opaque_grammar(options);
    clause.source_english = true;
    at = 0;
    Tense subjectless_tense = PRESENT;
    if (clause.unbound_predicate_arguments && n && opaque_english_predicate(tokens[at]) &&
        opaque_english_finite_tense(tokens[at],NULL,&subjectless_tense)) {
        Clause probe = clause;
        bool third, present_form;
        const char *be = NULL;
        if (!clause_auxiliary(tokens[at],&probe,&third,&present_form,&be)) {
            Slice verb = tokens[at++];
            clause.tense = subjectless_tense;
            clause.lexical_verb_surface = verb;
            clause.finite_surface = verb;
            clause.opaque_predicate = token_span(tokens,0u,at);
            if (at < n) {
                size_t object_begin = at;
                clause.verb = &opaque_unbound_argument_frame;
                if (!english_argument_groups(tokens,n,at,NULL,&clause)) return false;
                clause.verb = NULL;
                if (options->interaction_activity)
                    clause.interaction_object = token_span(tokens,object_begin,n);
            }
            *out = clause;
            return true;
        }
    }

    clause = opaque_grammar(options);
    clause.source_english = true;
    clause.mood = DIRECTIVE;
    at = folded(tokens[0],"please") ? 1u : 0u;
    size_t predicate_begin = at;
    bool marked = at != 0;
    if (at < n && folded(tokens[at],"don't")) {
        clause.negative = true;
        ++at;
    } else if (at+1 < n && folded(tokens[at],"do") && folded(tokens[at+1],"not")) {
        clause.negative = true;
        at += 2;
    }
    if (at == n || !opaque_english_predicate(tokens[at++])) return false;
    clause.opaque_predicate = token_span(tokens,predicate_begin,at);
    clause.lexical_verb_surface = tokens[at-1u];
    if (at < n) {
        size_t object_begin = at;
        if (clause.unbound_predicate_arguments) {
            clause.verb = &opaque_unbound_argument_frame;
            if (!english_argument_groups(tokens,n,at,NULL,&clause)) return false;
            clause.verb = NULL;
        } else if (!entity_prefix(tokens,n,&at,true,&clause,&clause.object) || at != n) {
            return false;
        }
        if (options->interaction_activity) clause.interaction_object = token_span(tokens,object_begin,n);
        if (!marked && !clause.negative && present(&clause.object) &&
            clause.object.head.determiner == DET_NONE && !clause.object.head.possessor) return false;
    } else if (!marked && !clause.negative) return false;
    *out = clause;
    return true;
}

static size_t opaque_japanese_te_suffix_length(Slice surface) {
    size_t best=0u;
    for (size_t i=0u;i<sizeof japanese_forms/sizeof *japanese_forms;++i) {
        size_t bytes=strlen(japanese_forms[i].te);
        if (bytes>best && bytes<=surface.bytes &&
            !memcmp(surface.text+surface.bytes-bytes,japanese_forms[i].te,bytes)) best=bytes;
    }
    return best;
}

static bool opaque_japanese_progressive(Slice surface, Tense *tense, bool *negative) {
    if (!tense || !negative) return false;
    size_t best=0u;
    Tense best_tense=PRESENT;
    bool best_negative=false,found=false,ambiguous=false;
    for (unsigned time=0u;time<2u;++time)
        for (unsigned polarity=0u;polarity<2u;++polarity)
            for (unsigned politeness=0u;politeness<2u;++politeness) {
                Tense candidate_tense=time ? PAST : PRESENT;
                bool candidate_negative=polarity!=0u;
                const char *suffix=japanese_progressive_suffix(candidate_tense,candidate_negative,
                                                                politeness!=0u);
                Slice stem=surface;
                if (!consume_suffix(&stem,suffix)) continue;
                size_t te=opaque_japanese_te_suffix_length(stem);
                if (!te) continue;
                size_t matched=strlen(suffix)+te;
                if (matched>best) {
                    best=matched;
                    best_tense=candidate_tense;
                    best_negative=candidate_negative;
                    found=true;
                    ambiguous=false;
                } else if (matched==best && found &&
                           (best_tense!=candidate_tense || best_negative!=candidate_negative)) {
                    ambiguous=true;
                }
            }
    if (!found || ambiguous) return false;
    *tense=best_tense;
    *negative=best_negative;
    return true;
}

static bool opaque_japanese_finite(Slice surface, Tense *tense, bool *negative) {
    if (!tense || !negative) return false;
    size_t best=0u;
    Tense best_tense=PRESENT;
    bool best_negative=false,found=false,ambiguous=false;
    for (size_t conjugation=0u;conjugation<sizeof japanese_forms/sizeof *japanese_forms;
         ++conjugation) {
        char base[128];
        const char *ending=japanese_forms[conjugation].ending;
        size_t ending_bytes=strlen(ending);
        if (ending_bytes+1u>=sizeof base) continue;
        base[0]='x';
        memcpy(base+1u,ending,ending_bytes+1u);
        Verb verb={.ja=base,.conjugation=(MdJapaneseVerbClass)conjugation};
        for (unsigned time=0u;time<2u;++time)
            for (unsigned polarity=0u;polarity<2u;++polarity)
                for (unsigned politeness=0u;politeness<2u;++politeness) {
                    char form[96];
                    japanese_finite(form,&verb,time ? PAST : PRESENT,polarity!=0u,
                                    politeness!=0u,STATEMENT);
                    size_t form_bytes=strlen(form);
                    if (form_bytes<=1u || form[0]!='x') continue;
                    const char *suffix=form+1u;
                    size_t matched=form_bytes-1u;
                    if (matched>surface.bytes ||
                        memcmp(surface.text+surface.bytes-matched,suffix,matched)) continue;
                    if (matched>best) {
                        best=matched;
                        best_tense=time ? PAST : PRESENT;
                        best_negative=polarity!=0u;
                        found=true;
                        ambiguous=false;
                    } else if (matched==best && found &&
                               (best_tense!=(time ? PAST : PRESENT) ||
                                best_negative!=(polarity!=0u))) {
                        ambiguous=true;
                    }
                }
    }
    if (!found || ambiguous) return false;
    *tense=best_tense;
    *negative=best_negative;
    return true;
}

static bool opaque_japanese_passive_form(Slice surface, Slice arguments, Clause *clause,
                                         bool *ambiguous) {
    Clause grammar=*clause;
    size_t count=0u;
    const Verb *inventory=clause_verbs(&grammar,&count);
    bool active=false, passive=false;
    ClauseChoice choice={0};
    Clause winner={0};
    *ambiguous=false;
    for (size_t i=0u;i<count;++i) {
        const Verb *verb=&inventory[i];
        if (!verb_available(&grammar,verb,false)) continue;
        size_t active_match=md_language_japanese_verb_prefix(surface.text,surface.bytes,verb->ja,
                                    verb->conjugation,MD_JAPANESE_VERB_MATCH_PRODUCTIVE);
        if (active_match==surface.bytes) {
            active=true;
            Clause active_candidate=grammar;
            active_candidate.verb=verb;
            if (japanese_arguments(arguments,&active_candidate))
                (void)clause_choice_consider(&choice,&active_candidate);
        }
        Clause candidate=grammar;
        candidate.verb=verb;
        if (!(verb_argument_frame(&candidate).roles&ARG_DIRECT)) continue;
        Verb inflected={0};
        char lemma[128];
        if (!japanese_passive_verb(&inflected,lemma,verb) ||
            md_language_japanese_verb_prefix(surface.text,surface.bytes,inflected.ja,
                inflected.conjugation,MD_JAPANESE_VERB_MATCH_PRODUCTIVE)!=surface.bytes) continue;
        if (verb->conjugation==V_ICHIDAN || verb->conjugation==V_KURU) {
            *ambiguous=true;
            return false;
        }
        passive=true;
        candidate.passive_voice=true;
        if (japanese_arguments(arguments,&candidate))
            (void)clause_choice_consider(&choice,&candidate);
    }
    if (active && passive) {
        if (!clause_choice_result(&choice,&winner)) {
            *ambiguous=true;
            return false;
        }
        *clause=winner;
        return true;
    }
    if (passive) {
        if (!clause_choice_result(&choice,&winner)) {
            *ambiguous=true;
            return false;
        }
        *clause=winner;
        return true;
    }
    return false;
}

static bool opaque_japanese_clause(Slice raw, const MdLanguageOptions *options, Clause *out) {
    if (!consume_suffix(&raw,"。") && !consume_suffix(&raw,"！")) (void)consume_suffix(&raw,".");
    if (options->interaction_activity) {
        Slice state = raw;
        if (consume_suffix(&state,"かった") || consume_suffix(&state,"だった") ||
            consume_suffix(&state,"でした")) return false;
    }
    for (size_t at = 0; at < raw.bytes; ++at) {
        if (((unsigned char)raw.text[at] & 0xc0u) == 0x80u) continue;
        Slice prefix = slice(raw.text,at);
        Slice verb = trim(slice(raw.text+at,raw.bytes-at));
        if (!opaque_word(verb,false,true)) continue;
        Slice ending = verb;
        bool directive = (consume_suffix(&ending,"てください") || consume_suffix(&ending,"でください")) &&
                         ending.bytes != 0;
        Tense progressive_tense=PRESENT,finite_tense=PRESENT;
        bool progressive_negative=false,finite_negative=false;
        bool progressive=!directive && opaque_japanese_progressive(verb,&progressive_tense,
                                                                    &progressive_negative);
        bool finite=!directive && !progressive &&
                    opaque_japanese_finite(verb,&finite_tense,&finite_negative);
        if (!directive && !progressive && !finite) continue;

        Clause clause = opaque_grammar(options);
        clause.source_english = false;
        clause.mood = directive ? DIRECTIVE : STATEMENT;
        clause.opaque_predicate=verb;
        clause.lexical_verb_surface=verb;
        clause.progressive=progressive;
        if (progressive || finite) {
            clause.finite_surface=verb;
            clause.tense=progressive ? progressive_tense : finite_tense;
            clause.negative=progressive ? progressive_negative : finite_negative;
        }
        bool ambiguous_voice=false;
        bool passive=opaque_japanese_passive_form(verb,prefix,&clause,&ambiguous_voice);
        if (ambiguous_voice) return false;
        if (!passive) {
            clause.verb = &opaque_unbound_argument_frame;
            if (!japanese_arguments(prefix,&clause)) continue;
        }
        if ((!prefix.bytes && !options->semantic_roles &&
             (!options->interaction_activity || directive))) continue;
        if (!directive && !present(&clause.subject) && !clause.passive_voice &&
            !((options->interaction_activity || options->semantic_roles) &&
              (!prefix.bytes || present(&clause.object) || present(&clause.location) || present(&clause.site) ||
               clause.argument_count))) continue;
        clause.verb = NULL;
        *out = clause;
        return true;
    }
    return false;
}

static bool draft_literal_english(Slice raw, const MdLanguageOptions *options, Clause *out) {
    if (!consume_suffix(&raw,".")) (void)consume_suffix(&raw,"!");
    Slice tokens[MAX_TOKENS];
    size_t n = english_tokens(raw,tokens), at = 0, width = 0;
    if (!n) return false;
    Clause clause = opaque_grammar(options);
    if (token_time(tokens,n,true,options,&width,&clause.time)) {
        at += width;
        clause.fronted_time = true;
    } else if (token_time(tokens,n,false,options,&width,&clause.time)) n -= width;
    if (at >= n) return false;
    Slice last = tokens[n-1];
    if (at+1 < n && (folded(last,"later") || folded(last,"earlier") || folded(last,"soon"))) --n;
    bool no_subject = folded(tokens[at],"no");
    if (no_subject) tokens[at] = slice("the",3);
    if (!entity_prefix(tokens,n,&at,false,&clause,&clause.subject) || at == n) return false;
    Slice carrier = tokens[at++];
    bool passive_perfect = folded(carrier,"have") || folded(carrier,"has") || folded(carrier,"had");
    if (passive_perfect) {
        if ((!folded(carrier,"had") && folded(carrier,"has") != third_singular(&clause.subject)) ||
            !consume_not(tokens,n,&at,&clause.negative) || at == n ||
            !folded(tokens[at++],"been") || at == n || !folded_ending(tokens[at],"ed"))
            return false;
        clause.tense = folded(carrier,"had") ? PAST : PRESENT;
    } else {
        bool third, simple;
        const char *be = NULL;
        if (!clause_auxiliary(carrier,&clause,&third,&simple,&be) || be || clause.ability ||
            (simple && third != third_singular(&clause.subject)) ||
            !consume_not(tokens,n,&at,&clause.negative) || at == n) return false;
    }
    Slice complement = tokens[at++];
    if (!opaque_english_predicate(complement)) return false;
    if (!passive_perfect) {
        size_t count;
        const Verb *verbs_for_clause = clause_verbs(&clause,&count);
        bool base = false;
        for (size_t i = 0; i < count; ++i)
            if (verb_available(&clause,&verbs_for_clause[i],true) &&
                folded(complement,verbs_for_clause[i].en)) {
                base = true;
                break;
            }
        if (!base) return false;
    }
    if (at < n && (passive_perfect || !entity_prefix(tokens,n,&at,true,&clause,&clause.object) || at != n))
        return false;
    clause.negative |= no_subject;
    *out = clause;
    return true;
}

static bool draft_literal_japanese(Slice raw, const MdLanguageOptions *options, Clause *out) {
    if (!consume_suffix(&raw,"。") && !consume_suffix(&raw,"！")) (void)consume_suffix(&raw,".");
    if (!consume_suffix(&raw,"こと")) return false;
    raw = trim(raw);
    return opaque_japanese_clause(raw,options,out) && out->mood == STATEMENT;
}

static bool prove_contained_boundaries(Slice leaf, Slice finite, const LanguageBoundaries *boundaries) {
    if (!boundaries) return true;
    for (size_t i = 0; i < boundaries->count; ++i) {
        const BoundaryChoice *choice = &boundaries->choices[i];
        const char *start = choice->surface.text;
        if (!choice->contained || !choice->needs_finite ||
            start < leaf.text || start >= leaf.text+leaf.bytes) continue;
        if (!finite.bytes || start < finite.text || start+choice->surface.bytes > finite.text+finite.bytes)
            return false;
    }
    return true;
}

static bool parse_sentence(Slice s, bool english, const MdLanguageOptions *o, Join dependent,
                           const Clause *shared, bool sentence_question, unsigned depth,
                           bool opaque_scope, LanguageBoundaries *boundaries, Sentence *sentence) {
    s = trim(s);
    if (!s.bytes || depth > LANGUAGE_GROUP_LIMIT || sentence->count == LANGUAGE_NODE_LIMIT) return false;
    SentenceSplit split = {0};
    if (o->extended && !sentence_split(s,english,o,boundaries,&split)) return false;
    if (o->draft_literal && (split.lead || (split.join && split.join != JOIN_AND))) return false;
    Slice grouped = s;
    (void)consume_suffix(&grouped,english ? "." : "。");
    if (o->extended && !split.lead && split.group_end == grouped.bytes) {
        Slice raw = s;
        s = grouped;
        for (size_t i = 0; i < sizeof(language_groups)/sizeof(*language_groups); ++i) {
            if (language_groups[i].quote || !consume_prefix(&s,language_groups[i].open)) continue;
            if (!consume_suffix(&s,language_groups[i].close)) return false;
            size_t grouped_node = sentence->count;
            if (!parse_sentence(s,english,o,dependent,shared,sentence_question,depth+1,opaque_scope,boundaries,sentence))
                return false;
            sentence->nodes[grouped_node].raw = raw;
            sentence->nodes[grouped_node].grouped = true;
            return true;
        }
        if (o->opaque_nouns) s = raw;
    }
    SentenceNode *node = &sentence->nodes[sentence->count++];
    *node = (SentenceNode){.source=s,.raw=s};
    if (!(split.lead || split.join)) {
        bool found;
        if (english) {
            found = parse_english(s,o,NULL,sentence_question,&node->clause);
            if (shared && (!found || node->clause.mood == DIRECTIVE) &&
                parse_english(s,o,shared,sentence_question,&node->clause)) found = true;
        } else {
            found = parse_japanese(s,o,dependent,shared,&node->clause);
        }
        if (!found && o->draft_literal && !sentence_question) {
            found = english ? draft_literal_english(s,o,&node->clause) :
                              draft_literal_japanese(s,o,&node->clause);
            node->opaque = found;
        } else if (!found && opaque_scope && !sentence_question && !inflected_condition(dependent)) {
            found = english ? opaque_english_clause(s,o,&node->clause) :
                              opaque_japanese_clause(s,o,&node->clause);
            if (found && shared && node->clause.mood==STATEMENT &&
                !present(&node->clause.subject) && present(&shared->subject))
                node->clause.subject=shared->subject;
            node->opaque = found;
        }
        node->mood = node->clause.mood;
        return found && prove_contained_boundaries(s,node->clause.finite_surface,boundaries);
    }
    node->join = split.lead ? split.lead : split.join;
    node->condition_form = split.condition_form;
    Slice first, second;
    if (split.lead) {
        size_t begin = strlen(join_words[node->join].en);
        if (split.first_comma <= begin || split.first_comma == s.bytes) return false;
        first = slice(s.text+begin,split.first_comma-begin);
        second = slice(s.text+split.first_comma+1,s.bytes-split.first_comma-1);
    } else {
        node->connector = slice(s.text+split.begin,split.end-split.begin);
        first = before_join(s,split.begin);
        second = slice(s.text+split.end,s.bytes-split.end);
        if (!english) (void)consume_prefix(&second,"、");
        if (english && node->join >= JOIN_IF && !split.reason_first) {
            if (consume_suffix(&second,"?")) {
                if (!ordered_time(node->join)) return false;
                sentence_question = true;
            }
            (void)consume_suffix(&second,".");
            (void)consume_suffix(&second,"!");
            Slice main = first;
            first = second;
            second = main;
        }
    }
    bool subordinate = node->join >= JOIN_IF;
    bool child_opaque = false;
    if (o->opaque_nouns && independent_join(node->join)) {
        Slice boundary = trim(slice(s.text,split.begin));
        child_opaque = !english || consume_suffix(&boundary,",");
    } else if (opaque_scope && (node->join == JOIN_IF || node->join == JOIN_OR)) {
        /* A quoted or grouped logical scope stays atomic when shown as raw. */
        child_opaque = true;
    }
    node->first = sentence->count;
    Join qualifier_form = node->condition_form ? node->condition_form : subordinate ? node->join : JOIN_NONE;
    if (!parse_sentence(first,english,o,qualifier_form,
                        subordinate ? NULL : shared,false,depth+1,child_opaque,boundaries,sentence)) return false;
    node->second = sentence->count;
    const SentenceNode *preceding = &sentence->nodes[node->first];
    shared = !o->draft_literal && !preceding->opaque && o->contextual && (english || !o->aspectual) ?
             shared_predicate_subject(preceding,node->join,english,
                                      o->resolve_compound_subject_by_roles) : NULL;
    if (!parse_sentence(second,english,o,dependent,shared,sentence_question,depth+1,child_opaque,boundaries,sentence))
        return false;
    if (node->condition_form) {
        const SentenceNode *main = &sentence->nodes[node->second];
        Tense tense;
        /* An affirmative past result can report an actual sequence. The
           conditional suffix alone does not decide that reading. */
        if (main->opaque || (main->mood != DIRECTIVE &&
                             (!principal_tense(sentence,node->second,&tense) || tense == PAST)))
            return false;
    }
    if (ordered_time(node->join)) {
        const SentenceNode *qualifier = &sentence->nodes[node->first];
        const SentenceNode *main = &sentence->nodes[node->second];
        if (o->temporal_evidence &&
            !(node->join == JOIN_BEFORE ? ordered_events(main,qualifier) : ordered_events(qualifier,main)))
            return false;
        if (!normalize_temporal_anchor(sentence,node,english)) return false;
    }
    if (node->join == JOIN_WHILE && !normalize_overlap(sentence,node,english)) return false;
    if (o->temporal_evidence && node->join == JOIN_THEN) {
        SentenceNode *earlier = &sentence->nodes[node->first];
        SentenceNode *later = &sentence->nodes[node->second];
        if (!ordered_events(earlier,later)) return false;
        if (english && historical_event(earlier))
            (void)inherit_sequence_tense(later,earlier->source);
        if (english && historical_event(later))
            (void)inherit_sequence_tense(earlier,later->source);
    }
    Mood first_mood = sentence->nodes[node->first].mood;
    node->mood = sentence->nodes[node->second].mood;
    return subordinate ? first_mood == STATEMENT : first_mood == node->mood && node->mood != QUESTION;
}

static bool explore_boundaries(Slice source, const MdLanguageOptions *options,
                               bool opaque_scope, LanguageBoundaries *boundaries,
                               Sentence *trial, Sentence *winner) {
    if (boundaries->count == READER_COMMA_LIMIT) return false;
    BoundaryChoice *choice = &boundaries->choices[boundaries->count++];
    *choice = boundaries->pending;

    bool unique = true;
    for (unsigned candidate = 0; candidate < 2u; ++candidate) {
        choice->contained = candidate != 0;
        boundaries->pending = (BoundaryChoice){0};
        trial->count = 0;
        if (parse_sentence(source,false,options,JOIN_NONE,NULL,false,0,opaque_scope,boundaries,trial)) {
            if (winner->count) { unique = false; break; }
            winner->count = trial->count;
            memcpy(winner->nodes,trial->nodes,trial->count*sizeof(*trial->nodes));
        } else if (boundaries->pending.surface.text &&
                   !explore_boundaries(source,options,opaque_scope,boundaries,trial,winner)) {
            unique = false;
            break;
        }
    }
    --boundaries->count;
    return unique;
}

static bool parse_japanese_sentence(Slice source, const MdLanguageOptions *options,
                                    bool opaque_scope, Sentence *sentence) {
    LanguageBoundaries boundaries = {0};
    if (parse_sentence(source,false,options,JOIN_NONE,NULL,false,0,opaque_scope,
                       options->reader_commas || options->composite_predicates ? &boundaries : NULL,sentence)) return true;
    if (!boundaries.pending.surface.text) return false;
    Sentence *trial=malloc(sizeof *trial);
    if (!trial) return false;
    trial->count=0;
    sentence->count = 0;
    bool parsed=explore_boundaries(source,options,opaque_scope,&boundaries,trial,sentence) && sentence->count != 0;
    free(trial);
    return parsed;
}

static bool nominal_has_proper_name(const Nominal *e) {
    /* Only the lexical names of languages start in upper case. */
    return e->name.bytes || (e->noun && e->noun->en[0] != (char)fold((unsigned char)e->noun->en[0]));
}

static bool entity_has_proper_name(const Entity *e) {
    for (size_t i = 0; i < entity_nominal_count(e); ++i)
        if (nominal_has_proper_name(entity_nominal_const(e,i))) return true;
    return false;
}

static bool sentence_has_proper_name(const Sentence *sentence) {
    for (size_t i = 0; i < sentence->count; ++i) {
        const Clause *c = &sentence->nodes[i].clause;
        for (size_t role = 0; role < clause_entity_count(c); ++role)
            if (entity_has_proper_name(clause_entity_const(c,role))) return true;
    }
    return false;
}

static bool output_contains_name(const Nominal *nominal, const char *output, size_t bytes) {
    if (!nominal->name.bytes) return true;
    if (nominal->name.bytes > bytes) return false;
    for (size_t i = 0; i <= bytes-nominal->name.bytes; ++i)
        if (!memcmp(output+i,nominal->name.text,nominal->name.bytes)) return true;
    return false;
}

static bool sentence_names_preserved(const Sentence *sentence, const char *output, size_t bytes) {
    for (size_t i = 0; i < sentence->count; ++i) {
        const Clause *clause = &sentence->nodes[i].clause;
        for (size_t role = 0; role < clause_entity_count(clause); ++role) {
            const Entity *entity = clause_entity_const(clause,role);
            for (size_t term = 0; term < entity_nominal_count(entity); ++term)
                if (!output_contains_name(entity_nominal_const(entity,term),output,bytes)) return false;
        }
    }
    return true;
}

static bool sentence_tense_unambiguous(const Sentence *sentence, size_t index) {
    const SentenceNode *node = &sentence->nodes[index];
    if (node->join == JOIN_NONE) return !node->clause.ambiguous_tense;
    return sentence_tense_unambiguous(sentence,node->first) &&
           sentence_tense_unambiguous(sentence,node->second);
}

static bool sentence_unexpressed_agent(const Sentence *sentence) {
    for (size_t i = 0; i < sentence->count; ++i)
        if (sentence->nodes[i].clause.passive_voice) return true;
    return false;
}

static bool sentence_number_supported(const Sentence *sentence, bool english) {
    if (!english) return true;
    for (size_t i = 0; i < sentence->count; ++i) {
        const SentenceNode *node = &sentence->nodes[i];
        if (node->join != JOIN_NONE) continue;
        const Clause *c = &node->clause;
        for (size_t j = 0; j < clause_entity_count(c); ++j) {
            const Entity *entity = clause_entity_const(c,j);
            for (size_t k = 0; k < entity_nominal_count(entity); ++k) {
                const Nominal *e = entity_nominal_const(entity,k);
                if (!e->noun_morphology || !e->sense || !e->plural || !e->japanese_source) continue;
                const char *form = NULL;
                const char *base = md_senses_label(e->sense, true);
                if (md_senses_english_plurals(base,strlen(base),&form) > 1) return false;
            }
        }
    }
    return true;
}

static void write_slice(MdWriter *w, Slice s) {
    if (!w->ok || s.bytes >= w->cap-w->len) {
        w->ok = false;
        return;
    }
    memcpy(w->buf+w->len,s.text,s.bytes);
    w->len += s.bytes;
    w->buf[w->len] = '\0';
}

static void english_word(MdWriter *w, const char *word, bool capital) {
    if (capital && *word >= 'a' && *word <= 'z') {
        char first[2] = {(char)(*word-'a'+'A'),'\0'};
        md_write(w,first);
        ++word;
    }
    md_write(w,word);
}

static void write_nominal(MdWriter *w, const Nominal *e, bool en, bool object, bool first,
                          bool genitive_head,bool concise) {
    (void)concise;
    const Pronoun *pronoun = e->anaphoric_surface ? e->anaphoric_surface : e->pronoun;
    if (pronoun) {
        if (en) english_word(w,object ? pronoun->object : pronoun->en,first);
        else md_write(w,pronoun->ja);
        return;
    }
    if (e->name.bytes && !e->render_sense) {
        write_slice(w,e->name);
        return;
    }
    if (!has_noun(e)) return;
    if (en) {
        const MdSense *label_sense=e->sense ? e->sense : e->render_sense;
        const char *word = e->held_label ? NULL : label_sense ? md_senses_label(label_sense, true) :
                           e->lexical.entry ? e->lexical.english : e->noun ?
                           e->plural && e->noun->plural ? e->noun->plural : e->noun->en : NULL;
        char plural[NOUN_KEY_CAP];
        if (!e->held_label && label_sense && e->plural) {
            const char *inflected = NULL;
            if (e->noun_morphology && !e->japanese_source && e->surface.bytes &&
                e->surface.bytes < sizeof(plural)) {
                memcpy(plural,e->surface.text,e->surface.bytes);
                plural[e->surface.bytes] = '\0';
                inflected = plural;
            } else if (e->noun_morphology &&
                       md_senses_english_plurals(word,strlen(word),&inflected) > 1) {
                w->ok = false;
                return;
            }
            if (!inflected) {
                english_plural(plural,word);
                if (!plural[0]) { w->ok = false; return; }
                inflected = plural;
            }
            word = inflected;
        }
        const char *article = e->possessor ? e->possessor->possessive : NULL;
        const char *article_next = e->adjective_count ? e->adjectives[0]->en : word ? word : "term";
        switch (e->determiner) {
        case DET_DEFINITE: article = "the"; break;
        case DET_INDEFINITE: article = strchr("aeiou",fold((unsigned char)article_next[0])) ? "an" : "a"; break;
        case DET_THIS: article = e->plural ? "these" : "this"; break;
        case DET_THAT: article = e->plural ? "those" : "that"; break;
        case DET_ONE: article = "one"; break;
        default:
            if (!article && e->sense && e->japanese_source && !e->plural &&
                (e->sense_types & (MD_SEM_PERSON|MD_SEM_ANIMAL|MD_SEM_ARTIFACT|MD_SEM_LOCATION|
                                   MD_SEM_ORGANIZATION|MD_SEM_EVENT|MD_SEM_BODY|MD_SEM_PLANT)))
                article = "the";
            break;
        }
        if (genitive_head) article = NULL;
        if (article) {
            english_word(w,article,first);
            md_write(w," ");
        }
        for (size_t i = 0; i < e->adjective_count; ++i) {
            english_word(w,e->adjectives[i]->en,first && !article && i == 0);
            md_write(w," ");
        }
        if (e->held_label) {
            md_write(w,"“");
            write_slice(w,e->surface);
            md_write(w,"”");
        } else if (word) english_word(w,word,first && !article && !e->adjective_count);
        else write_slice(w,e->surface);
    } else {
        const char *prefix = NULL;
        Determiner displayed_determiner = e->japanese_source ? e->expressed_determiner : e->determiner;
        switch (displayed_determiner) {
        case DET_DEFINITE:
        case DET_INDEFINITE:
            if (e->japanese_source) prefix = displayed_determiner == DET_DEFINITE ? "その" : "ある";
            break;
        case DET_THIS: prefix = "この"; break;
        case DET_THAT: prefix = "あの"; break;
        case DET_ONE: prefix = "一つの"; break;
        default: break;
        }
        if (e->possessor) {
            md_write(w,e->possessor->ja);
            md_write(w,"の");
        } else if (prefix) md_write(w,prefix);
        if (e->plural) md_write(w,"複数の");
        for (size_t i = 0; i < e->adjective_count; ++i) md_write(w,e->adjectives[i]->ja);
        if (e->held_label) {
            md_write(w,"「");
            write_slice(w,e->surface);
            md_write(w,"」");
        } else if (e->sense || e->render_sense)
            md_write(w,md_senses_label(e->sense ? e->sense : e->render_sense,false));
        else if (e->lexical.entry) md_write(w,e->lexical.japanese);
        else if (e->noun) md_write(w,e->noun->ja);
        else write_slice(w,e->surface);
    }
}

static bool entity_link_uses_of(const Entity *entity, size_t link) {
    const Nominal *head = entity_nominal_const(entity,link-1u);
    const Nominal *owner = entity_nominal_const(entity,link);
    return entity_relation(entity,link) == NOMINAL_OF ||
           (link == 1u && entity->definite_reference) || owner->held_label ||
           (head->determiner != DET_NONE && head->determiner != DET_DEFINITE);
}

static void write_entity_chain(MdWriter *w, const Entity *entity, size_t index, bool english,
                               bool object, bool first, bool concise) {
    const size_t count = entity_nominal_count(entity);
    const Nominal *head = entity_nominal_const(entity,index);
    if (index+1u == count) {
        write_nominal(w,head,english,object,first,false,concise);
        return;
    }
    const Nominal *owner = entity_nominal_const(entity,index+1u);
    if (!english) {
        write_entity_chain(w,entity,index+1u,false,false,first,concise);
        md_write(w,"の");
        write_nominal(w,head,false,object,false,false,concise);
    } else if (entity_link_uses_of(entity,index+1u)) {
        write_nominal(w,head,true,object,first,false,concise);
        md_write(w," of ");
        write_entity_chain(w,entity,index+1u,true,true,false,concise);
    } else {
        write_entity_chain(w,entity,index+1u,true,false,first,concise);
        bool suffix_s = w->ok && w->len && fold((unsigned char)w->buf[w->len-1u]) == 's';
        md_write(w,owner->plural && suffix_s ? "' " : "'s ");
        write_nominal(w,head,true,index ? false : object,false,true,concise);
    }
}

static void write_entity(MdWriter *w, const Entity *e, bool en, bool object, bool first,bool concise) {
    if (entity_nominal_count(e) > 2u && !e->head.anaphoric_surface) {
        write_entity_chain(w,e,0u,en,object,first,concise);
    } else if (e->relation == NOMINAL_SIMPLE || e->head.anaphoric_surface) {
        write_nominal(w,&e->head,en,object,first,false,concise);
    } else if (!en) {
        write_nominal(w,&e->related,false,false,false,false,concise);
        md_write(w,"の");
        Nominal head = e->head;
        if (e->relation == NOMINAL_OF && head.determiner == DET_DEFINITE) head.determiner = DET_NONE;
        write_nominal(w,&head,false,object,false,false,concise);
    } else if (e->relation == NOMINAL_OF || e->definite_reference || e->related.held_label ||
               (e->head.determiner != DET_NONE && e->head.determiner != DET_DEFINITE)) {
        write_nominal(w,&e->head,true,object,first,false,concise);
        md_write(w," of ");
        write_nominal(w,&e->related,true,true,false,false,concise);
    } else {
        write_nominal(w,&e->related,true,false,first,false,concise);
        bool suffix_s = w->ok && w->len && fold((unsigned char)w->buf[w->len-1]) == 's';
        md_write(w,e->related.plural && suffix_s ? "' " : "'s ");
        write_nominal(w,&e->head,true,object,false,true,concise);
    }
}

static void word_space(MdWriter *w, const char *word) {
    md_write(w," ");
    md_write(w,word);
}

/* Keep the complete complement sequence together for multiword predicates.
   The Japanese topic remains recorded on its grammatical argument. */
static bool english_fronted_link(const Clause *c) {
    return c->topic_location_particle && !verb_parts_id(c->verb);
}

static bool topic_strands_link(const Clause *c) {
    return (c->verb->flags & (VB_ENTRY_ENCLOSED|VB_ENTRY_MOUNTED)) != 0;
}

static void english_arguments(MdWriter *w,const Clause *c,bool concise) {
    Verb frame = verb_argument_frame(c);
    const PredicateParts *parts = verb_parts(c->verb);
    bool after_verb = !c->passive_voice && present(&c->object);
    bool separate = parts->separable && after_verb && c->object.head.pronoun != NULL;
    if (!separate)
        for (size_t i = 0; parts->before[i]; ++i) word_space(w,parts->before[i]);
    if (after_verb) {
        if (frame.object_link) word_space(w,frame.object_link);
        md_write(w," ");
        write_entity(w,&c->object,true,true,false,concise);
    }
    if (separate) word_space(w,parts->before[0]);
    bool fronted = english_fronted_link(c);
    if (c->locative == LOCATIVE_LOCATION) {
        if (!fronted) word_space(w,"there");
    } else if (present(&c->location) && (!fronted || topic_strands_link(c))) {
        if (frame.link && *frame.link) word_space(w,frame.link);
        if (!fronted) {
            md_write(w," ");
            write_entity(w,&c->location,true,true,false,concise);
        }
    }
    for (size_t i = 0; parts->after[i]; ++i) word_space(w,parts->after[i]);
    for (size_t i = 0; i < c->argument_count; ++i) {
        const ClauseArgument *argument = &c->arguments[i];
        const ArgumentRelation *relation = argument_relation(argument->role);
        if (!relation) { w->ok = false; return; }
        word_space(w,relation->english);
        md_write(w," ");
        write_entity(w,&argument->entity,true,true,false,concise);
    }
}

static void write_passive_patient(MdWriter *w,const Entity *patient,bool first,bool concise) {
    Entity surface = *patient;
    Nominal *head = &surface.head;
    /* Use the same count-noun realization when the dictionary candidate and
       the existing nominal inventory identify the same concept and label. */
    if (!head->held_label && !head->plural && head->determiner == DET_NONE && !head->possessor &&
        head->sense && head->sense_established && head->sense->synset) {
        for (size_t i = 0; i < sizeof(nouns)/sizeof(*nouns); ++i) {
            if (nouns[i].plural && nouns[i].synset == head->sense->synset &&
                !strcmp(nouns[i].en,md_senses_label(head->sense, true))) {
                head->determiner = DET_DEFINITE;
                break;
            }
        }
    }
    write_entity(w,&surface,true,false,first,concise);
}

static void write_english_topic(MdWriter *w,const Entity *entity,const char *link,bool first,bool concise) {
    if (link && *link) {
        english_word(w,link,first);
        md_write(w," ");
    }
    write_entity(w,entity,true,true,first && (!link || !*link),concise);
    md_write(w,", ");
}

static void write_english(MdWriter *w, const Clause *c, const MdLanguageOptions *o,
                          bool first, bool omit_subject) {
    Entity speech_reason;
    if (o->compose_dialogue && compose_speech_act(c,&speech_reason) == COMPOSE_SPEECH_THANK) {
        md_write(w,first ? "Thank you" : "thank you");
        if (present(&speech_reason)) {
            md_write(w," for ");
            write_entity(w,&speech_reason,true,true,false,o->concise);
        }
        return;
    }
    if (english_fronted_link(c)) {
        if (c->locative == LOCATIVE_LOCATION) {
            english_word(w,"there",first);
            md_write(w,", ");
        } else write_english_topic(w,&c->location,topic_strands_link(c) ? NULL : verb_link(c),first,o->concise);
        first = false;
    }
    bool front_site = c->fronted_site || c->site_topic ||
                      (c->locative == LOCATIVE_SITE && c->verb && linked_role(c) == ARG_RECIPIENT);
    if (front_site) {
        if (c->locative == LOCATIVE_SITE) {
            english_word(w,"there",first);
            md_write(w,", ");
        } else write_english_topic(w,&c->site,c->site_link,first,o->concise);
        first = false;
    }
    if (c->mood == DIRECTIVE) {
        /* An explicit instruction stays an instruction. */
        bool first_verb = first && !o->polite && !c->negative;
        if (o->polite) md_write(w,first ? "Please " : "please ");
        if (c->negative) md_write(w,first && !o->polite ? "Do not " : "do not ");
        english_word(w,c->verb->en,first_verb);
        english_arguments(w,c,o->concise);
    } else if (c->passive_voice) {
        bool question = c->mood == QUESTION;
        const char *aux = c->ability ? "can" : c->future_auxiliary ? "will" :
                          c->perfect ? c->tense == PAST ? "had" :
                              third_singular(&c->object) ? "has" : "have" :
                          copula(&c->object,c->tense);
        if (question) {
            english_word(w,aux,first);
            md_write(w," ");
        }
        if (!omit_subject) write_passive_patient(w,&c->object,first && !question,o->concise);
        if (!question) word_space(w,aux);
        if (c->negative) word_space(w,"not");
        if ((c->future_auxiliary || c->ability) && c->perfect) {
            word_space(w,"have");
            word_space(w,"been");
        } else if (c->perfect) {
            word_space(w,"been");
        } else if (c->future_auxiliary || c->ability) {
            word_space(w,"be");
        }
        if (c->progressive) word_space(w,"being");
        word_space(w,c->passive_participle);
        english_arguments(w,c,o->concise);
        if (present(&c->subject)) {
            word_space(w,"by");
            md_write(w," ");
            write_entity(w,&c->subject,true,false,false,o->concise);
        }
    } else {
        bool question = c->mood == QUESTION;
        bool static_state = c->state_aspect == STATE_STATIC && (c->predicate || c->quality || c->place);
        bool result_state = c->verbal_kind == VERBAL_RESULT_STATE;
        bool perfect_event = c->perfect && c->verb && !result_state && !c->ability;
        bool activity = c->progressive && !perfect_event &&
                        c->verbal_kind != VERBAL_DURATIVE_STATE && !result_state;
        const char *aux;
        if (c->ability) aux = "can";
        else if (perfect_event && c->tense != FUTURE)
            aux = c->tense == PAST ? "had" : third_singular(&c->subject) ? "has" : "have";
        else if (c->tense == FUTURE) aux = "will";
        else if (static_state || result_state || activity) aux = copula(&c->subject,c->tense);
        else aux = (question || c->negative) ? c->tense == PAST ? "did" :
                       third_singular(&c->subject) ? "does" : "do" : NULL;
        if (question && aux) {
            english_word(w,aux,first);
            md_write(w," ");
        }
        if (!omit_subject) {
            if (ambient_clause(c)) english_word(w,"it",first && !question);
            else write_entity(w,&c->subject,true,false,first && !question,o->concise);
        }
        if (!question && aux) word_space(w,aux);
        if (c->negative) word_space(w,"not");
        if (c->place) {
            if (c->tense == FUTURE) word_space(w,"be");
            if (c->locative == LOCATIVE_LOCATION) word_space(w,"there");
            else {
                word_space(w,c->place == PLACE_WITHIN ? "in" : "at");
                md_write(w," ");
                write_entity(w,&c->location,true,true,false,o->concise);
            }
        } else if (c->predicate || c->quality) {
            if (static_state) {
                if (c->tense == FUTURE) word_space(w,"be");
            } else {
                char finite[ENGLISH_VERB_FORM_CAPACITY];
                const Verb *verb = c->state_aspect == STATE_CHANGE ? &state_change : &state_persist;
                english_finite(finite,verb,aux ? PRESENT : c->tense,!aux && third_singular(&c->subject));
                word_space(w,finite);
            }
            word_space(w,c->predicate ? c->predicate->en : c->quality->en);
        } else if (result_state) {
            if (c->tense == FUTURE) word_space(w,"be");
            word_space(w,verb_aspect(c->verb)->english_state);
        } else {
            char finite[ENGLISH_VERB_FORM_CAPACITY];
            if (perfect_event) {
                if (c->tense == FUTURE) word_space(w,"have");
                if (c->progressive) {
                    word_space(w,"been");
                    english_progressive(finite,c->verb);
                    word_space(w,finite);
                } else {
                    const char *participle = english_participle(c->verb);
                    if (!participle) { w->ok = false; return; }
                    word_space(w,participle);
                }
            } else if (activity) {
                if (c->tense == FUTURE) word_space(w,"be");
                english_progressive(finite,c->verb);
                word_space(w,finite);
            } else {
                english_finite(finite,c->verb,aux ? PRESENT : c->tense,aux ? false : third_singular(&c->subject));
                word_space(w,finite);
            }
            english_arguments(w,c,o->concise);
        }
    }
    if (present(&c->site) && !front_site) {
        if (c->locative == LOCATIVE_SITE) word_space(w,"there");
        else {
            word_space(w,c->site_link);
            md_write(w," ");
            write_entity(w,&c->site,true,true,false,o->concise);
        }
    }
    if (c->manner) word_space(w,c->manner->en);
    if (c->time) word_space(w,times[c->time].en);
}

static const char *opaque_argument_marker(unsigned roles, bool english);

static void write_japanese_linked_argument(MdWriter *w, const Clause *c) {
    if (!present(&c->location)) return;
    if (c->locative == LOCATIVE_LOCATION) md_write(w,"そこ");
    else write_entity(w,&c->location,false,true,false,false);
    bool directional_reference = c->locative == LOCATIVE_LOCATION && c->location_marker &&
                                 !strcmp(c->location_marker,"へ");
    const char *marker=opaque_argument_marker(c->adjunct,false);
    md_write(w,c->place == PLACE_WITHIN ? "の中に" : c->topic_location_particle ? c->topic_location_particle :
               marker ? marker : directional_reference ? "へ" : "に");
    if (c->topic_location_particle) md_write(w,"は");
}

static void write_japanese(MdWriter *w, const Clause *c, const MdLanguageOptions *o,
                           Join dependent, bool omit_subject) {
    Entity speech_reason;
    if (o->compose_dialogue && compose_speech_act(c,&speech_reason) == COMPOSE_SPEECH_THANK) {
        if (present(&speech_reason)) write_entity(w,&speech_reason,false,true,false,false);
        md_write(w,o->polite || o->friendly ? "ありがとうございます" : "ありがとう");
        return;
    }
    Verb passive_verb = {0};
    char passive_lemma[128] = {0};
    const Verb *output_verb = c->verb;
    if (c->passive_voice) {
        if (!c->verb || !present(&c->object) ||
            !japanese_passive_verb(&passive_verb,passive_lemma,c->verb)) {
            w->ok = false;
            return;
        }
        output_verb = &passive_verb;
    }
    bool temporal = ordered_time(dependent), dependent_clause = dependent >= JOIN_IF;
    if (c->explicit_hypothesis) md_write(w,"もし、");
    if (!temporal && c->tense == FUTURE && !future_time(c->time)) {
        md_write(w,"今後");
        if (c->time) md_write(w,"は");
    }
    if (c->time) md_write(w,times[c->time].ja);
    if (c->time || (!temporal && c->tense == FUTURE)) md_write(w,"、");
    if (c->passive_voice) {
        write_entity(w,&c->object,false,false,false,false);
        md_write(w,dependent_clause ? "が" : "は");
        if (present(&c->subject)) {
            write_entity(w,&c->subject,false,false,false,false);
            md_write(w,"によって");
        }
    } else if (present(&c->subject) && !omit_subject) {
        write_entity(w,&c->subject,false,false,false,false);
        md_write(w,dependent_clause ? "が" : "は");
    }
    if (present(&c->site)) {
        if (c->locative == LOCATIVE_SITE) md_write(w,"そこ");
        else write_entity(w,&c->site,false,true,false,false);
        md_write(w,c->site_topic ? "では" : "で");
    }
    Verb frame = verb_argument_frame(c);
    bool abstract_destination = present(&c->location) && c->verb &&
        linked_role(c) == ARG_DESTINATION && (frame.link_types & MD_SEM_ABSTRACT) &&
        !(frame.link_types & (MD_SEM_LOCATION|MD_SEM_ARTIFACT));
    if (!abstract_destination) write_japanese_linked_argument(w,c);
    if (present(&c->object) && !c->passive_voice) {
        write_entity(w,&c->object,false,true,false,false);
        md_write(w,"を");
    }
    if (abstract_destination) write_japanese_linked_argument(w,c);
    for (size_t i = 0; i < c->argument_count; ++i) {
        const ClauseArgument *argument = &c->arguments[i];
        const ArgumentRelation *relation = argument_relation(argument->role);
        if (!relation) { w->ok = false; return; }
        write_entity(w,&argument->entity,false,true,false,false);
        md_write(w,relation->japanese);
    }
    if (c->manner) md_write(w,c->manner->ja);
    char finite[96];
    bool polite = o->polite && dependent < JOIN_IF;
    if (inflected_condition(dependent)) {
        Clause finite_clause = *c;
        if (c->passive_voice) finite_clause.verb = output_verb;
        if (!japanese_conditional(finite,&finite_clause,dependent,false)) w->ok = false;
        else md_write(w,finite);
    } else if (c->place) {
        japanese_position(finite,c,c->tense,polite);
        md_write(w,finite);
    } else if (c->state_aspect != STATE_STATIC) {
        Tense tense = temporal ? japanese_relative_tense(dependent) : c->tense;
        if (!japanese_state_aspect(finite,c,tense,polite,dependent,false)) w->ok = false;
        else md_write(w,finite);
    } else if (c->predicate) {
        const char *word = japanese_predicate(c->predicate,c->tense,c->negative,polite,finite);
        md_write(w,dependent_predicate(c->predicate,dependent,word,finite));
    } else if (c->quality) {
        if (!c->quality->ja && c->state_word)
            japanese_progressive(finite,c->state_word->japanese_verb,c->tense,c->negative,polite);
        else japanese_quality(finite,c->quality,c->tense,c->negative,polite,dependent);
        md_write(w,finite);
    } else {
        Tense tense = temporal ? japanese_relative_tense(dependent) :
                      c->perfect && c->tense == PRESENT && !japanese_teiru(c) ? PAST : c->tense;
        if (c->ambiguous_tense && !temporal && !c->ability) {
            const Tense alternatives[]={PRESENT,PAST};
            for (size_t i=0;i<sizeof alternatives/sizeof *alternatives;++i) {
                if (i) md_write(w,"／");
                if (japanese_teiru(c))
                    japanese_progressive(finite,output_verb,alternatives[i],c->negative,polite);
                else japanese_finite(finite,output_verb,alternatives[i],c->negative,polite,c->mood);
                md_write(w,finite);
            }
        } else {
            if (c->passive_voice && c->ability) {
                if (!japanese_passive_ability(finite,c->verb,tense,c->negative,polite)) {
                    w->ok = false;
                    return;
                }
            } else if (japanese_teiru(c)) japanese_progressive(finite,output_verb,tense,c->negative,polite);
            else if (c->ability) japanese_ability(finite,c->verb,c->negative,polite);
            else japanese_finite(finite,output_verb,tense,c->negative,polite,c->mood);
            md_write(w,finite);
        }
    }
}

/* Preserve parsed roles while marking any predicate or noun that remains untranslated. */
static void opaque_field_separator(MdWriter *w, bool english, bool *first) {
    if (!*first) md_write(w,english ? "; " : "、");
    *first=false;
}

static void opaque_field_prefix(MdWriter *w, bool english, bool *first,
                                const char *english_label, const char *japanese_label) {
    opaque_field_separator(w,english,first);
    if (english) {
        english_word(w,english_label,false);
        md_write(w,": ");
    } else {
        md_write(w,japanese_label);
        md_write(w,"：");
    }
}

static void write_opaque_entity(MdWriter *w, const Entity *entity, bool english,
                                bool object, bool first, bool concise, bool mark_untranslated) {
    if (mark_untranslated && entity->head.opaque) {
        md_write(w,english ? "[untranslated noun: " : "（未訳の名詞：");
        write_entity(w,entity,english,object,first,concise);
        md_write(w,english ? "]" : "）");
    } else write_entity(w,entity,english,object,first,concise);
}

static const char *opaque_argument_label(unsigned role, bool english) {
    if (role & ARG_REASON) return english ? "reason" : "理由";
    if (role & ARG_TOPIC) return english ? "topic" : "話題";
    if (role & ARG_INTERLOCUTOR) return english ? "interlocutor" : "相手";
    if (role & ARG_SOURCE) return english ? "source" : "起点";
    if (role & ARG_RECIPIENT) return english ? "recipient" : "受取先";
    if (role & ARG_DESTINATION) return english ? "destination" : "到達先";
    if (role & ARG_SITE) return english ? "site" : "場所";
    if (role & ARG_DIRECT) return english ? "object" : "対象";
    return english ? "argument" : "関係項";
}

static const char *opaque_argument_marker(unsigned roles, bool english) {
    const ArgumentRelation *combined=argument_relation(roles);
    const char *marker=combined ? english ? combined->english : combined->japanese : NULL;
    if (marker && *marker) return marker;
    if (!roles) return NULL;
    marker=NULL;
    for (unsigned bit=1u;bit;bit<<=1u) {
        if (!(roles&bit)) continue;
        const ArgumentRelation *relation=argument_relation(bit);
        const char *candidate=relation ? english ? relation->english : relation->japanese : NULL;
        if (!candidate || !*candidate || (marker && strcmp(marker,candidate))) return NULL;
        marker=candidate;
    }
    return marker;
}

static bool opaque_verb_matches(const Clause *clause, const Verb *verb) {
    Slice surface=clause->lexical_verb_surface;
    if (!surface.bytes || !verb || !verb->en || !verb->past || !verb->ja) return false;
    if (clause->source_english)
        return folded(surface,verb->en) ||
               english_form_matches(verb,surface,ENGLISH_FORM_THIRD_PERSON,false) ||
               (strcmp(verb->en,verb->past) &&
                english_form_matches(verb,surface,ENGLISH_FORM_PAST_SIMPLE,false)) ||
               english_form_matches(verb,surface,ENGLISH_FORM_PROGRESSIVE,false) ||
               english_participle_matches(verb,surface);
    if (!clause->passive_voice)
        return md_language_japanese_verb_prefix(surface.text,surface.bytes,verb->ja,
                  verb->conjugation,MD_JAPANESE_VERB_MATCH_PRODUCTIVE)==surface.bytes;
    Verb passive={0};
    char lemma[128];
    return japanese_passive_verb(&passive,lemma,verb) &&
           md_language_japanese_verb_prefix(surface.text,surface.bytes,passive.ja,
                  passive.conjugation,MD_JAPANESE_VERB_MATCH_PRODUCTIVE)==surface.bytes;
}

static bool opaque_candidate_clause(const Clause *source, const Verb *verb,
                                   bool allow_missing_required, bool target_english, Clause *out) {
    Clause trial=*source;
    trial.verb=verb;
    if (trial.passive_voice) {
        trial.passive_participle=english_participle(verb);
        if (!trial.passive_participle) return false;
    }
    Verb frame=verb_argument_frame(&trial);
    if (present(&trial.object) && !(frame.roles&ARG_DIRECT)) return false;
    if (present(&trial.site) && !(frame.roles&ARG_SITE)) return false;
    if (present(&trial.location)) {
        unsigned linked=frame.roles&(ARG_DESTINATION|ARG_RECIPIENT|ARG_SITE|ARG_INTERLOCUTOR|ARG_SOURCE);
        if (trial.adjunct) linked&=trial.adjunct;
        if (!linked || ((linked & (linked - 1u)) &&
                        !opaque_argument_marker(linked,target_english))) return false;
        trial.adjunct=linked;
    } else if (trial.adjunct) {
        unsigned linked=frame.roles&trial.adjunct;
        if (!linked || ((linked & (linked - 1u)) &&
                        !opaque_argument_marker(linked,target_english))) return false;
        trial.adjunct=linked;
    }
    for (size_t i=0;i<trial.argument_count;++i) {
        ClauseArgument *argument=&trial.arguments[i];
        unsigned possible=argument->possible_roles ? argument->possible_roles : argument->role;
        possible&=frame.roles;
        if (!possible) return false;
        argument->role=(possible&(possible-1u)) ? ARG_UNRESOLVED : possible;
        argument->possible_roles=argument->role==ARG_UNRESOLVED ? possible : 0u;
    }
    if ((!allow_missing_required && missing_roles(&trial)) || !clause_roles_match(&trial)) return false;
    *out=trial;
    return true;
}

static bool opaque_translation_clause(const Clause *source, bool target_english, Clause *out) {
    if (!source || source->source_english==target_english || !source->lexical_verb_surface.bytes)
        return false;
    if (source->verb && source->verb->en && source->verb->past && source->verb->ja) {
        if (!opaque_verb_matches(source,source->verb) ||
            !opaque_candidate_clause(source,source->verb,false,target_english,out)) return false;
        return true;
    }
    size_t count=0u;
    const Verb *inventory=clause_verbs(source,&count);
    ClauseChoice choice={0};
    for (size_t i=0;i<count;++i) {
        const Verb *verb=&inventory[i];
        if (!verb_available(source,verb,source->source_english) || !opaque_verb_matches(source,verb))
            continue;
        Clause trial;
        if (!opaque_candidate_clause(source,verb,false,target_english,&trial)) continue;
        (void)clause_choice_consider(&choice,&trial);
    }
    return clause_choice_result(&choice,out);
}

static void write_opaque_translated_predicate(MdWriter *w, const Clause *clause,
                                               const MdLanguageOptions *options,
                                               Join dependent, bool first, bool omit_subject) {
    Clause predicate=*clause;
    if (!predicate.passive_voice) predicate.object=(Entity){0};
    predicate.location=(Entity){0};
    predicate.site=(Entity){0};
    predicate.argument_count=0u;
    predicate.adjunct=0u;
    predicate.manner=NULL;
    predicate.time=TIME_NONE;
    predicate.place=PLACE_NONE;
    predicate.locative=LOCATIVE_NONE;
    predicate.fronted_time=false;
    predicate.fronted_site=false;
    predicate.site_topic=false;
    predicate.topic_location_particle=NULL;
    predicate.location_marker=NULL;
    predicate.explicit_hypothesis=false;
    predicate.compose_dialogue=false;
    if (options->english)
        write_english(w,&predicate,options,first,
                      predicate.passive_voice ? omit_subject : present(&predicate.subject));
    else {
        if (predicate.tense==FUTURE) predicate.tense=PRESENT;
        write_japanese(w,&predicate,options,dependent,!predicate.passive_voice);
    }
}

static void write_opaque_translation(MdWriter *w, const Clause *c,
                                     const MdLanguageOptions *o, Join dependent,
                                     bool first, bool omit_subject) {
    bool english=o->english, mark_untranslated=c->source_english!=english, first_field=true;
    Clause translated={0};
    bool has_translation=opaque_translation_clause(c,english,&translated);
    if (has_translation && english && !present(&translated.subject) &&
        translated.mood!=DIRECTIVE && !ambient_clause(&translated)) has_translation=false;
    const Clause *output=has_translation ? &translated : c;
    bool passive=output->passive_voice;
    Slice predicate=c->opaque_predicate.bytes ? c->opaque_predicate : c->finite_surface;
    if (!predicate.bytes) { w->ok=false; return; }
    if (english) {
        if (!passive && present(&c->subject) && !omit_subject) {
            write_opaque_entity(w,&c->subject,true,false,first,o->concise,mark_untranslated);
            md_write(w," ");
        }
        if (has_translation) {
            bool predicate_first=passive || !present(&c->subject) || omit_subject ? first : false;
            write_opaque_translated_predicate(w,output,o,dependent,predicate_first,omit_subject);
        } else if (passive) {
            if (present(&c->object)) {
                write_opaque_entity(w,&c->object,true,false,first,o->concise,mark_untranslated);
                md_write(w," ");
            }
            if (mark_untranslated) {
                md_write(w,"[untranslated predicate: “");
                write_slice(w,predicate);
                md_write(w,"”]");
            } else write_slice(w,predicate);
            if (present(&c->subject)) {
                word_space(w,"by");
                md_write(w," ");
                write_opaque_entity(w,&c->subject,true,true,false,o->concise,mark_untranslated);
            }
        } else if (mark_untranslated) {
            md_write(w,c->mood == DIRECTIVE ? "[untranslated command: “" :
                                                 "[untranslated predicate: “");
            write_slice(w,predicate);
            md_write(w,"”]");
        } else write_slice(w,predicate);
        if (present(&c->object) && !passive) {
            md_write(w," ");
            write_opaque_entity(w,&c->object,true,true,false,o->concise,mark_untranslated);
        }
        if (c->manner) word_space(w,c->manner->en);
        first_field=false;
    } else {
        if (has_translation && c->source_english && c->tense==FUTURE && !future_time(c->time)) {
            md_write(w,"今後");
            if (c->time) md_write(w,"は");
        }
        if (c->time) {
            md_write(w,times[c->time].ja);
            md_write(w,"、");
            first_field=false;
        } else if (has_translation && c->source_english && c->tense==FUTURE) {
            md_write(w,"、");
            first_field=false;
        }
        if (!passive && present(&c->subject) && !omit_subject) {
            write_opaque_entity(w,&c->subject,false,false,false,o->concise,mark_untranslated);
            md_write(w,dependent >= JOIN_IF ? "が" : "は");
            first_field=false;
        }
        if (passive && !has_translation) {
            if (present(&c->object)) {
                write_opaque_entity(w,&c->object,false,false,false,o->concise,mark_untranslated);
                md_write(w,dependent >= JOIN_IF ? "が" : "は");
                first_field=false;
            }
            if (present(&c->subject)) {
                write_opaque_entity(w,&c->subject,false,false,false,o->concise,mark_untranslated);
                md_write(w,"によって");
                first_field=false;
            }
        }
        if (present(&c->site)) {
            if (c->locative == LOCATIVE_SITE) md_write(w,"そこ");
            else write_opaque_entity(w,&c->site,false,true,false,o->concise,mark_untranslated);
            md_write(w,c->site_topic ? "では" : "で");
            first_field=false;
        }
        if (present(&c->location)) {
            write_japanese_linked_argument(w,output);
            first_field=false;
        }
        if (present(&c->object) && !passive) {
            write_opaque_entity(w,&c->object,false,true,false,o->concise,mark_untranslated);
            md_write(w,"を");
            first_field=false;
        }
    }
    if (present(&c->location) && english) {
        opaque_field_prefix(w,true,&first_field,"location","場所");
        write_opaque_entity(w,&c->location,true,true,false,o->concise,mark_untranslated);
    }
    if (present(&c->site) && english) {
        opaque_field_prefix(w,true,&first_field,"site","場面");
        write_opaque_entity(w,&c->site,true,true,false,o->concise,mark_untranslated);
    }
    for (size_t i=0;i<c->argument_count;++i) {
        const ClauseArgument *argument=&output->arguments[i];
        unsigned roles=argument->possible_roles ? argument->possible_roles : argument->role;
        const char *marker=opaque_argument_marker(roles,english);
        if (marker) {
            if (english) {
                opaque_field_separator(w,true,&first_field);
                md_write(w,marker);
                md_write(w," ");
                write_opaque_entity(w,&argument->entity,true,true,false,o->concise,mark_untranslated);
            } else {
                write_opaque_entity(w,&argument->entity,false,true,false,o->concise,mark_untranslated);
                md_write(w,marker);
                first_field=false;
            }
        } else {
            const char *label=opaque_argument_label(argument->possible_roles ? 0u : argument->role,english);
            opaque_field_prefix(w,english,&first_field,label,label);
            write_opaque_entity(w,&argument->entity,english,true,false,o->concise,mark_untranslated);
        }
    }
    if (c->manner && !english) md_write(w,c->manner->ja);
    if (c->time && english) {
        opaque_field_prefix(w,true,&first_field,"time","時点");
        md_write(w,times[c->time].en);
    }
    if (!english && has_translation) {
        write_opaque_translated_predicate(w,output,o,dependent,false,omit_subject);
    } else if (!english && mark_untranslated) {
        md_write(w,c->mood == DIRECTIVE ? "（未訳の命令：「" :
                                             "（未訳の述語：「");
        write_slice(w,predicate);
        md_write(w,"」）");
    } else if (!english) write_slice(w,predicate);
}

static void write_sentence(MdWriter *w, const Sentence *s, size_t index,
                           const MdLanguageOptions *o, Join dependent, bool first,
                           bool root, bool omit_subject) {
    const SentenceNode *node = &s->nodes[index];
    if (node->join == JOIN_NONE) {
        if (node->opaque) write_opaque_translation(w,&node->clause,o,dependent,first,omit_subject);
        else if (o->english) write_english(w,&node->clause,o,first,omit_subject);
        else write_japanese(w,&node->clause,o,dependent,omit_subject);
    } else {
        const SentenceNode *first_node = &s->nodes[node->first];
        const SentenceNode *second_node = &s->nodes[node->second];
        bool shared_subject =
            (node->join == JOIN_AND || node->join == JOIN_THEN || node->join == JOIN_BUT) &&
            first_node->join == JOIN_NONE && second_node->join == JOIN_NONE &&
            first_node->clause.mood != QUESTION && second_node->clause.mood != QUESTION &&
            present(&first_node->clause.subject) && present(&second_node->clause.subject) &&
            same_referent(&first_node->clause.subject,&second_node->clause.subject,IDENTITY_DESCRIPTION);
        bool subordinate = node->join >= JOIN_IF;
        if (!root) md_write(w,o->english ? "(" : "（");
        if (o->english && subordinate) {
            english_word(w,join_words[node->join].en,first);
            const SentenceNode *qualifier = &s->nodes[node->first];
            bool topic = qualifier->join == JOIN_NONE &&
                         (english_fronted_link(&qualifier->clause) || qualifier->clause.site_topic);
            md_write(w,topic ? ", " : " ");
        }
        Join qualifier = node->condition_form ? node->condition_form : subordinate ? node->join : JOIN_NONE;
        write_sentence(w,s,node->first,o,qualifier,first && !subordinate,false,false);
        if (o->english && shared_subject) {
            md_write(w," ");
            md_write(w,join_words[node->join].en);
        } else {
            md_write(w,o->english ? subordinate ? ", " : join_words[node->join].separator :
                       node->condition_form == FORM_TARA ? "ら、" :
                       node->condition_form == FORM_BA ? "ば、" : join_words[node->join].ja);
        }
        write_sentence(w,s,node->second,o,dependent,false,false,shared_subject);
        if (!root) md_write(w,o->english ? ")" : "）");
    }
    if (!root) return;
    if (o->english) md_write(w,node->mood == QUESTION ? "?" : o->friendly ? "!" : ".");
    else if (node->mood == QUESTION) md_write(w,o->polite ? "か？" : "？");
    else md_write(w,o->friendly ? "！" : "。");
}

static bool safe_label(const char *s) {
    if (!s) return true;
    size_t n = strlen(s);
    if (!n || n > 256 || !md_utf8_valid(s,n)) return false;
    for (size_t i = 0; i < n; ++i)
        if ((unsigned char)s[i] < 0x20u || (unsigned char)s[i] == 0x7fu) return false;
    return true;
}

static bool safe_source(const char *s, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        unsigned char ch = (unsigned char)s[i];
        if ((ch < 0x20u && !blank(ch)) || ch == 0x7fu) return false;
    }
    return true;
}

static bool parse_bilingual_sentence(Slice source, const MdLanguageOptions *options,
                                    bool opaque_scope, bool *english, Sentence *sentence) {
    bool parsed;
    sentence->count = 0;
    int language = md_language_locale_hint(source.text,source.bytes);
    parsed = language == 0 &&
             parse_japanese_sentence(source,options,opaque_scope,sentence);
    if (parsed) *english = false;
    if (!parsed) {
        sentence->count = 0;
        *english = parse_sentence(source,true,options,JOIN_NONE,NULL,false,0,opaque_scope,NULL,sentence);
        parsed = *english;
    }
    if (!parsed && language < 0) {
        sentence->count = 0;
        parsed = parse_japanese_sentence(source,options,opaque_scope,sentence);
        if (parsed) *english = false;
    }
    for (size_t i=0;i<sizeof sentence->nodes/sizeof *sentence->nodes;++i)
        sentence->nodes[i].clause.discourse_context=NULL;
    return parsed;
}

enum { REFERENT_PERSON = 1, REFERENT_THING = 2, REFERENT_LIMIT = 32,
       REFERENT_LABEL_BYTES = 256 };
typedef struct {
    Entity entity;
    MdChatSpan source, place_source;
    unsigned roles, possible_roles, focus_roles;
    bool subject, anchor_only, place_description_matches, surface_only;
} Referent;
struct MdLanguageDiscourse {
    Referent items[REFERENT_LIMIT];
    char external_labels[REFERENT_LIMIT][REFERENT_LABEL_BYTES];
    size_t count;
    MdChatSpan source;
    bool english, saturated, sequence_event, sequence_subject_valid, ambiguous_place;
    size_t sequence_subject;
    Tense event_tense;
    Time event_time;
    ReferentIdentity identity;
};
typedef MdLanguageDiscourse Discourse;

static bool parse_bilingual_in_context(Slice source, const MdLanguageOptions *options,
                                      const Discourse *discourse, bool opaque_scope,
                                      bool *english, Sentence *sentence) {
    if (!options) return false;
    MdLanguageOptions contextual = *options;
    contextual.discourse_context = options->discourse ? discourse : NULL;
    return parse_bilingual_sentence(source,&contextual,opaque_scope,english,sentence);
}

static unsigned referent_kind(const Entity *entity) {
    const Pronoun *p = entity->head.anaphoric_surface ? entity->head.anaphoric_surface : entity->head.pronoun;
    if (p && p != &pronouns[P_IT] && p != &pronouns[P_THEY]) return REFERENT_PERSON;
    if (entity->head.noun) return entity->head.noun->person ? REFERENT_PERSON : REFERENT_THING;
    if (entity->head.sense || entity->head.candidates.count) {
        unsigned types = entity_types(&entity->head);
        if (types & MD_SEM_OTHER) return REFERENT_PERSON | REFERENT_THING;
        return (types & MD_SEM_PERSON ? REFERENT_PERSON : 0u) |
               (types & ~MD_SEM_PERSON ? REFERENT_THING : 0u);
    }
    Slice name = entity->head.name;
    if (consume_suffix(&name,"さん") || consume_suffix(&name,"氏")) return REFERENT_PERSON;
    return REFERENT_PERSON | REFERENT_THING;
}

static bool same_nominal(const Nominal *a, const Nominal *b, ReferentIdentity identity) {
    if (identity == IDENTITY_DESCRIPTION) {
        const char *a_origin = a->antecedent_identity ? a->antecedent_identity : a->surface.text;
        const char *b_origin = b->antecedent_identity ? b->antecedent_identity : b->surface.text;
        if (a_origin && a_origin == b_origin) return true;
        if (a->name.bytes)
            return a->name.bytes == b->name.bytes && !memcmp(a->name.text,b->name.text,a->name.bytes);
        return a->pronoun && a->pronoun == b->pronoun;
    }
    if (identity == IDENTITY_OCCURRENCE && a->surface.bytes && a->surface.text == b->surface.text &&
        a->surface.bytes == b->surface.bytes) return true;
    if (a->discourse_identity && b->discourse_identity)
        return a->discourse_identity == b->discourse_identity;
    if (a->name.bytes)
        return a->name.bytes == b->name.bytes && !memcmp(a->name.text,b->name.text,a->name.bytes);
    if (a->surface.bytes && b->surface.bytes && a->plural == b->plural &&
        a->determiner == DET_DEFINITE && b->determiner == DET_DEFINITE) {
        if (a->noun && a->noun == b->noun) return true;
        if (a->sense_established && b->sense_established &&
            a->sense->synset == b->sense->synset) return true;
    }
    return a->pronoun && a->pronoun == b->pronoun;
}

static bool same_attachment(const Entity *a, const Entity *b) {
    const size_t count = entity_nominal_count(a);
    if (count != entity_nominal_count(b)) return false;
    for (size_t i = 1; i < count; ++i) {
        const Nominal *left = entity_nominal_const(a,i), *right = entity_nominal_const(b,i);
        if (entity_relation(a,i) != entity_relation(b,i) ||
            left->plural != right->plural || left->possessor != right->possessor) return false;
        if (left->surface.bytes && left->surface.text == right->surface.text &&
            left->surface.bytes == right->surface.bytes) continue;
        if (left->ambiguous_reference || right->ambiguous_reference ||
            !same_nominal(left,right,IDENTITY_DESCRIPTION)) return false;
    }
    return true;
}

static bool same_referent(const Entity *a, const Entity *b, ReferentIdentity identity) {
    return same_nominal(&a->head,&b->head,identity) &&
           (same_attachment(a,b) || (identity == IDENTITY_DESCRIPTION &&
            (a->relation == NOMINAL_SIMPLE || b->relation == NOMINAL_SIMPLE)));
}

static void compact_repeated_referents(Sentence *sentence, const Discourse *discourse, bool english) {
    if (!discourse || !discourse->count || discourse->saturated) return;
    for (size_t i = 0; i < sentence->count; ++i) {
        SentenceNode *node = &sentence->nodes[i];
        if (node->join != JOIN_NONE) continue;
        Clause *clause = &node->clause;
        for (size_t role = 0; role < clause_entity_count(clause); ++role) {
            Entity *entity = clause_entity(clause,role);
            Nominal *head = &entity->head;
            if (!present(entity) || head->pronoun || head->anaphoric_surface ||
                head->ambiguous_reference || referent_kind(entity) != REFERENT_THING) continue;
            const Referent *match = NULL;
            for (size_t prior = 0; prior < discourse->count; ++prior) {
                const Referent *candidate = &discourse->items[prior];
                if (candidate->surface_only || referent_kind(&candidate->entity) != REFERENT_THING ||
                    !same_referent(entity,&candidate->entity,discourse->identity)) continue;
                if (match && !same_referent(&match->entity,&candidate->entity,discourse->identity)) {
                    match = NULL;
                    break;
                }
                match = candidate;
            }
            if (!match) continue;
            unsigned types = entity_types(head);
            if (!(types & (MD_SEM_PERSON|MD_SEM_ANIMAL)) && referent_kind(entity) == REFERENT_THING)
                head->anaphoric_surface = &pronouns[P_IT];
            else if (!english && (head->determiner == DET_DEFINITE || head->determiner == DET_THAT)) {
                head->determiner = DET_NONE;
                head->expressed_determiner = DET_NONE;
            }
        }
    }
}

static bool same_place_description(const Entity *a, const Entity *b) {
    if (a->relation != b->relation || !same_attachment(a,b) ||
        a->head.possessor != b->head.possessor || a->head.plural != b->head.plural ||
        a->head.adjective_count != b->head.adjective_count) return false;
    for (size_t i = 0; i < a->head.adjective_count; ++i)
        if (a->head.adjectives[i] != b->head.adjectives[i]) return false;
    if (a->head.noun && a->head.noun == b->head.noun) return true;
    if (a->head.name.bytes || b->head.name.bytes)
        return a->head.name.bytes && same_nominal(&a->head,&b->head,IDENTITY_DESCRIPTION);
    if (a->head.sense_established && b->head.sense_established)
        return a->head.sense->synset == b->head.sense->synset;
    Slice first = a->head.surface, second = b->head.surface;
    return first.bytes && first.bytes == second.bytes && !memcmp(first.text,second.text,first.bytes);
}

static bool explicit_place_identity(const Entity *entity) {
    Determiner determiner = entity->head.expressed_determiner;
    return determiner == DET_DEFINITE || determiner == DET_THIS || determiner == DET_THAT ||
           entity->head.possessor || entity->relation != NOMINAL_SIMPLE ||
           nominal_has_proper_name(&entity->head);
}

static void remember_place(Discourse *discourse, Referent *referent, const Entity *stated) {
    bool same_description = same_place_description(&referent->entity,stated);
    if (referent->place_source.end && (!referent->place_description_matches ||
                                      !same_description || !explicit_place_identity(stated))) {
        discourse->ambiguous_place = true;
        return;
    }
    referent->place_description_matches = same_description;
    referent->place_source = discourse->source;
}

static void remember_referent(Discourse *discourse, const Entity *entity, unsigned role,
                              unsigned possible_roles, bool anchor_only, bool place,
                              bool current_focus) {
    if (!present(entity) || discourse->saturated) return;
    bool surface_only=entity_surface_only(entity);
    /* An unresolved label can preserve a stated role and discourse identity,
       but it cannot prove a concept, type, or factual relation. */
    if (surface_only && !role) return;
    if (entity->head.ambiguous_reference) {
        if (place) discourse->ambiguous_place = true;
        return;
    }
    for (size_t i = 0; i < discourse->count; ++i) {
        Referent *known = &discourse->items[i];
        if (!same_referent(&known->entity,entity,discourse->identity)) continue;
        known->roles |= role;
        known->possible_roles = (known->possible_roles | possible_roles) & ~known->roles;
        if (current_focus) known->focus_roles |= role;
        known->subject = known->subject || (current_focus && role == ARG_SUBJECT);
        known->anchor_only = known->anchor_only && anchor_only;
        if (known->surface_only && !surface_only) known->entity=*entity;
        known->surface_only = known->surface_only && surface_only;
        if (discourse->identity != IDENTITY_DESCRIPTION) known->source = discourse->source;
        if (place && !known->surface_only) remember_place(discourse,known,entity);
        const Pronoun *surface = entity->head.anaphoric_surface;
        if (surface) known->entity.head.anaphoric_surface = surface;
        return;
    }
    if (discourse->count == REFERENT_LIMIT) {
        discourse->count = 0;
        discourse->saturated = true;
        return;
    }
    Referent *added = &discourse->items[discourse->count++];
    *added = (Referent){.entity=*entity,.source=discourse->source,.roles=role,
                        .possible_roles=possible_roles & ~role,
                        .focus_roles=current_focus ? role : 0u,
                        .subject=current_focus && role == ARG_SUBJECT,.anchor_only=anchor_only,
                        .surface_only=surface_only};
    if (place && !surface_only) remember_place(discourse,added,entity);
    added->entity.head.discourse_identity = discourse->identity == IDENTITY_LEGACY ? discourse->count : 0u;
}

static void clear_sequence_context(Discourse *discourse) {
    discourse->sequence_event = false;
    discourse->sequence_subject_valid = false;
    discourse->event_time = TIME_NONE;
}

static void reset_discourse(Discourse *discourse) {
    discourse->count = 0;
    discourse->saturated = false;
    clear_sequence_context(discourse);
    discourse->ambiguous_place = false;
}

static bool place_argument(const Clause *clause, size_t role) {
    return role == 3 || (role == 2 && linked_place(clause,clause->adjunct));
}

static void remember_clause(Discourse *discourse, const Clause *clause, bool current_focus) {
    for (size_t i = 0; i < clause_entity_count(clause); ++i) {
        const Entity *entity = clause_entity_const(clause,i);
        bool stated_place = i == 2 ? clause->stated_location : i == 3 && clause->stated_site;
        unsigned possible_roles = i >= 4u ? clause->arguments[i-4u].possible_roles : 0u;
        remember_referent(discourse,entity,clause_entity_role(clause,i),possible_roles,
                          false,stated_place,current_focus);
        const size_t nominal_count = entity_nominal_count(entity);
        for (size_t term = 0; term < nominal_count; ++term) {
            const Pronoun *possessor = entity_nominal_const(entity,term)->possessor;
            if (possessor) {
                Entity owner = {.head={.pronoun=possessor,.plural=possessor->plural}};
                remember_referent(discourse,&owner,0u,0u,false,false,current_focus);
            }
            if (term) {
                Entity anchor = entity_suffix(entity,term);
                remember_referent(discourse,&anchor,0u,0u,true,false,current_focus);
            }
        }
    }
    if (current_focus && clause->passive_voice && present(&clause->object)) {
        for (size_t i = 0; i < discourse->count; ++i) {
            Referent *referent = &discourse->items[i];
            if (same_referent(&referent->entity,&clause->object,discourse->identity))
                referent->subject = true;
            else if (present(&clause->subject) &&
                     same_referent(&referent->entity,&clause->subject,discourse->identity))
                referent->subject = false;
        }
    }
}

static unsigned discourse_role_argument(MdLanguageSemanticRole role) {
    switch (role) {
    case MD_LANGUAGE_ROLE_SUBJECT: return ARG_SUBJECT;
    case MD_LANGUAGE_ROLE_OBJECT: return ARG_DIRECT;
    case MD_LANGUAGE_ROLE_RECIPIENT: return ARG_RECIPIENT;
    case MD_LANGUAGE_ROLE_DESTINATION: return ARG_DESTINATION;
    case MD_LANGUAGE_ROLE_COUNTERPART: return ARG_INTERLOCUTOR;
    case MD_LANGUAGE_ROLE_SOURCE: return ARG_SOURCE;
    case MD_LANGUAGE_ROLE_LOCATION: return ARG_SITE;
    case MD_LANGUAGE_ROLE_REASON: return ARG_REASON;
    case MD_LANGUAGE_ROLE_TOPIC: return ARG_TOPIC;
    case MD_LANGUAGE_ROLE_UNRESOLVED:
    case MD_LANGUAGE_ROLE_TIME: return 0u;
    }
    return 0u;
}

MdLanguageDiscourse *md_language_discourse_open(void) {
    Discourse *discourse=calloc(1u,sizeof *discourse);
    if (discourse) discourse->identity=IDENTITY_DESCRIPTION;
    return discourse;
}

void md_language_discourse_close(MdLanguageDiscourse *discourse) {
    free(discourse);
}

bool md_language_discourse_remember_role_at_focus(MdLanguageDiscourse *discourse,
                                                  const char *value,size_t bytes,
                                                  bool source_english,
                                                  MdLanguageSemanticRole role,
                                                  bool current_focus) {
    if (!discourse || !value || !bytes || bytes>=REFERENT_LABEL_BYTES ||
        memchr(value,'\0',bytes) || !md_utf8_valid(value,bytes))
        return false;
    unsigned argument=discourse_role_argument(role);
    if (!argument) return false;
    bool plural=false;
    MdSenseSet readings=noun_readings(slice(value,bytes),source_english,true,
                                      NUMBER_UNSPECIFIED,&plural);
    uint32_t concept=unanimous_concept(readings);
    const MdSense *render_sense=concept ? &readings.items[0] : NULL;
    Entity entity={.head={.surface=slice(value,bytes),.name=slice(value,bytes),
                          .render_sense=render_sense,.determiner=render_sense ? DET_DEFINITE : DET_NONE,
                          .expressed_determiner=render_sense ? DET_DEFINITE : DET_NONE,
                          .plural=plural,.japanese_source=!source_english,
                          .noun_morphology=source_english,.opaque=render_sense==NULL,
                          .held_label=render_sense==NULL,
                          .unresolved_term=true},.source=slice(value,bytes)};
    bool existing=false;
    for (size_t i=0;i<discourse->count;++i) {
        if (same_referent(&discourse->items[i].entity,&entity,discourse->identity)) {
            existing=true;
            break;
        }
    }
    if (!existing && discourse->count>=REFERENT_LIMIT) return false;
    if (!existing) {
        char *label=discourse->external_labels[discourse->count];
        memcpy(label,value,bytes);
        label[bytes]='\0';
        entity.head.surface=slice(label,bytes);
        entity.head.name=slice(label,bytes);
        entity.source=slice(label,bytes);
    }
    remember_referent(discourse,&entity,argument,0u,false,false,current_focus);
    return !discourse->saturated;
}

bool md_language_discourse_remember_role(MdLanguageDiscourse *discourse,
                                         const char *value,size_t bytes,
                                         bool source_english,
                                         MdLanguageSemanticRole role) {
    return md_language_discourse_remember_role_at_focus(discourse,value,bytes,
                                                        source_english,role,true);
}

void md_language_discourse_anchor(MdLanguageDiscourse *discourse,size_t source_begin) {
    if (discourse) discourse->source=(MdChatSpan){source_begin,source_begin};
}

static bool asserted_join(Join join) {
    return join == JOIN_AND || join == JOIN_BUT || join == JOIN_THEN ||
           join == JOIN_CAUSE || join == JOIN_BEFORE || join == JOIN_AFTER ||
           join == JOIN_WHEN || join == JOIN_WHILE;
}

static bool past_branch(const Sentence *sentence, size_t index) {
    Tense tense;
    return principal_tense(sentence,index,&tense) && tense == PAST;
}

static bool factual_relation(const Sentence *sentence, const SentenceNode *node) {
    if (!asserted_join(node->join) || node->mood != STATEMENT) return false;
    if (node->join == JOIN_AFTER || node->join == JOIN_WHEN || node->join == JOIN_WHILE)
        return past_branch(sentence,node->first) && past_branch(sentence,node->second);
    Tense first, second;
    return principal_tense(sentence,node->first,&first) && first != FUTURE &&
           principal_tense(sentence,node->second,&second) && second != FUTURE;
}

static bool asserted_branch(const Sentence *sentence, size_t index) {
    const SentenceNode *node = &sentence->nodes[index];
    const Clause *c = &node->clause;
    if (node->join == JOIN_NONE)
        return node->mood == STATEMENT && !c->ambiguous_tense && !c->negative &&
               c->tense != FUTURE && !c->ability &&
               (!c->passive_voice || present(&c->object));
    return factual_relation(sentence,node) && asserted_branch(sentence,node->first) &&
           asserted_branch(sentence,node->second);
}

static const SentenceNode *sequence_tail(const Sentence *sentence, size_t index) {
    const SentenceNode *node = &sentence->nodes[index];
    switch (node->join) {
    case JOIN_NONE:
        return node;
    case JOIN_AND:
    case JOIN_BUT:
    case JOIN_THEN:
    case JOIN_CAUSE:
    case JOIN_AFTER:
        return sequence_tail(sentence,node->second);
    case JOIN_BEFORE:
        return sequence_tail(sentence,node->first);
    default:
        return NULL;
    }
}

static const SentenceNode *latest_clause_in_branch(const Sentence *sentence, size_t index) {
    const SentenceNode *node=&sentence->nodes[index];
    if (node->join==JOIN_NONE) return node;
    const SentenceNode *first=latest_clause_in_branch(sentence,node->first);
    const SentenceNode *second=latest_clause_in_branch(sentence,node->second);
    return first->source.text < second->source.text ? second : first;
}

static void remember_sentence_roles(Discourse *discourse, const Sentence *sentence,
                                    const SentenceNode *focus) {
    if (focus) remember_clause(discourse,&focus->clause,true);
    for (size_t i=0;i<sentence->count;++i) {
        const SentenceNode *node=&sentence->nodes[i];
        if (node->join==JOIN_NONE && node!=focus)
            remember_clause(discourse,&node->clause,false);
    }
    if (focus) remember_clause(discourse,&focus->clause,true);
}

static void advance_discourse(Discourse *discourse, const Sentence *sentence,
                              MdChatSpan source, bool english, ReferentIdentity identity,
                              bool resolved, bool retain_role_history) {
    if (!discourse) return;
    if (!sentence || !sentence->count) {
        if (!resolved) clear_sequence_context(discourse);
        return;
    }
    bool opaque=false,has_participant=false;
    for (size_t node_index=0;node_index<sentence->count;++node_index) {
        const SentenceNode *node=&sentence->nodes[node_index];
        if (node->join!=JOIN_NONE) continue;
        opaque=opaque || node->opaque;
        for (size_t i=0;i<clause_entity_count(&node->clause);++i)
            if (present(clause_entity_const(&node->clause,i))) has_participant=true;
    }
    if (opaque) {
        if (!has_participant) return;
        if (discourse->saturated || discourse->identity != identity) {
            reset_discourse(discourse);
        } else {
            clear_sequence_context(discourse);
            for (size_t i = 0; i < discourse->count; ++i) {
                if (!retain_role_history) {
                    discourse->items[i].roles = 0u;
                    discourse->items[i].possible_roles = 0u;
                }
                discourse->items[i].focus_roles = 0u;
                discourse->items[i].subject = false;
            }
        }
        discourse->source=source;
        discourse->english=english;
        discourse->identity=identity;
        remember_sentence_roles(discourse,sentence,latest_clause_in_branch(sentence,0u));
        return;
    }
    if (!resolved) {
        clear_sequence_context(discourse);
        return;
    }
    if (discourse->count && discourse->identity != identity) reset_discourse(discourse);
    bool asserted = asserted_branch(sentence,0);
    const SentenceNode *event = asserted && english ? sequence_tail(sentence,0) : NULL;
    const Entity *topic = event ? clause_topic(&event->clause) : NULL;
    discourse->source = source;
    discourse->english = english;
    bool past_event = event && historical_event(event);
    bool present_event = event && simple_asserted_event(event,PRESENT);
    discourse->sequence_event = event && present(topic) &&
                                (past_event || present_event);
    discourse->sequence_subject_valid = false;
    discourse->event_tense = past_event ? PAST : PRESENT;
    discourse->event_time = discourse->sequence_event && past_event ? event->clause.time : TIME_NONE;
    discourse->identity = identity;
    /* Keep participant-role evidence for the whole discourse; topic salience stays local. */
    for (size_t i = 0; i < discourse->count; ++i) {
        if (!retain_role_history) {
            discourse->items[i].roles = 0u;
            discourse->items[i].possible_roles = 0u;
        }
        discourse->items[i].focus_roles = 0u;
        discourse->items[i].subject = false;
    }
    remember_sentence_roles(discourse,sentence,latest_clause_in_branch(sentence,0u));
    if (discourse->sequence_event && !discourse->saturated) {
        for (size_t i = 0; i < discourse->count; ++i) {
            if (!same_referent(&discourse->items[i].entity,topic,identity)) continue;
            discourse->sequence_subject = i;
            discourse->sequence_subject_valid = true;
            break;
        }
        if (!discourse->sequence_subject_valid) discourse->sequence_event = false;
    }
}

static const Entity *previous_topic(const Discourse *discourse, bool prefer_explicit_subject) {
    if (discourse->sequence_event && discourse->sequence_subject_valid &&
        discourse->sequence_subject < discourse->count)
        return &discourse->items[discourse->sequence_subject].entity;
    const Entity *subject = NULL;
    for (size_t i = 0; i < discourse->count; ++i) {
        const Referent *referent = &discourse->items[i];
        if (!referent->subject) continue;
        if (subject) return NULL;
        subject = &referent->entity;
    }
    if (!subject) return NULL;
    if (prefer_explicit_subject) return subject;
    for (size_t i = 0; i < discourse->count; ++i) {
        const Entity *competitor = &discourse->items[i].entity;
        if (competitor == subject) continue;
        if (participant_in_context(subject) ? participant_in_context(competitor) :
            (referent_kind(competitor) & REFERENT_THING) != 0u) return NULL;
    }
    return subject;
}

static bool third_person_reference(const Pronoun *pronoun) {
    return pronoun == &pronouns[P_HE] || pronoun == &pronouns[P_SHE] ||
           pronoun == &pronouns[P_IT] || pronoun == &pronouns[P_THEY];
}

bool md_language_is_third_person_pronoun(const char *text, size_t bytes) {
    if (!text || !bytes || bytes > 80u || !md_utf8_valid(text,bytes) || memchr(text,'\0',bytes))
        return false;
    Slice value = slice(text,bytes);
    for (size_t i = 0; i < sizeof(pronouns)/sizeof(*pronouns); ++i) {
        if (!third_person_reference(&pronouns[i])) continue;
        if (folded(value,pronouns[i].en) || exact(value,pronouns[i].ja)) return true;
    }
    return false;
}

static bool referent_compatible(const Entity *candidate, const Entity *reference,
                                const Entity *exclude, ReferentIdentity identity) {
    if (!present(candidate) ||
        (exclude && (exclude == candidate || same_referent(exclude,candidate,identity))))
        return false;
    const Pronoun *pronoun = reference->head.pronoun;
    unsigned kinds = pronoun == &pronouns[P_IT] ? REFERENT_THING :
                     pronoun == &pronouns[P_THEY] ? REFERENT_PERSON | REFERENT_THING : REFERENT_PERSON;
    const Pronoun *surface = candidate->head.anaphoric_surface ?
                             candidate->head.anaphoric_surface : candidate->head.pronoun;
    return (!surface || third_person_reference(surface)) && candidate->head.plural == reference->head.plural &&
           (referent_kind(candidate) & kinds) != 0u &&
           !(surface == &pronouns[P_HE] && pronoun == &pronouns[P_SHE]) &&
           !(surface == &pronouns[P_SHE] && pronoun == &pronouns[P_HE]);
}

static const Referent *compatible_referent(const Discourse *discourse, const Entity *reference,
                                           const Entity *exclude, RoleConstraint allowed, unsigned role) {
    const Referent *matched = NULL;
    bool matched_role = false, matched_focus = false;
    for (size_t i = 0; i < discourse->count; ++i) {
        const Referent *candidate = &discourse->items[i];
        if (candidate->surface_only ||
            !referent_compatible(&candidate->entity,reference,exclude,discourse->identity) ||
            argument_match(&candidate->entity,allowed) == ROLE_EXCLUDED) continue;
        bool same_role = role && (candidate->roles & role);
        bool current_focus = role && (candidate->focus_roles & role);
        if (!matched || (same_role && !matched_role) ||
            (same_role == matched_role && current_focus && !matched_focus)) {
            matched = candidate;
            matched_role = same_role;
            matched_focus = current_focus;
        } else if (same_role == matched_role && current_focus == matched_focus) return NULL;
    }
    if (matched && (argument_match(&matched->entity,allowed) != ROLE_MATCH ||
        (reference->head.pronoun == &pronouns[P_IT] && referent_kind(&matched->entity) != REFERENT_THING))) return NULL;
    return matched;
}

static const Referent *stated_referent(const Entity *entity, const Discourse *discourse,
                                       bool english, RoleConstraint allowed, unsigned role);

static bool contextual_role_supported(const Clause *clause, size_t role) {
    const Discourse *discourse = clause ? clause->discourse_context : NULL;
    if (!discourse || !discourse->count || discourse->saturated || !clause->semantic_roles ||
        role >= clause_entity_count(clause)) return false;
    const Entity *reference = clause_entity_const(clause,role);
    if (!reference) return false;
    RoleConstraint allowed=clause_argument(clause,role);
    if (third_person_reference(reference->head.pronoun)) {
        const Entity *exclude = role ? clause_entity_const(clause,0u) : NULL;
        return compatible_referent(discourse,reference,exclude,allowed,
                                   clause_entity_role(clause,role)) != NULL;
    }
    return stated_referent(reference,discourse,!reference->head.japanese_source,allowed,
                           clause_entity_role(clause,role)) != NULL;
}

static void include_reference(MdChatSpan *reference, MdChatSpan source) {
    if (!reference->end || source.begin < reference->begin) reference->begin = source.begin;
    if (source.end > reference->end) reference->end = source.end;
}

typedef struct {
    MdChatSpan previous, clause, tense_basis;
    Slice transition;
    MdLanguageLink transition_link;
    const char *sentence_text;
    size_t sentence_begin;
    bool scoped, grounded, sense_alignment, equivalent_labels, unexpressed_agent, subject_inherited;
    bool allow_provisional_nominals, opaque_translation, translation_target_english;
    MdLanguagePiece *partial_nominals;
} ReferenceUse;

static ReferenceUse reference_use(Slice source, size_t begin, const MdLanguageOptions *options,
                                  bool translation, MdLanguagePiece *piece) {
    return (ReferenceUse){.sentence_text=source.text,.sentence_begin=begin,
        .scoped=options->aspectual,.grounded=options->grounded_references,
        .sense_alignment=options->sense_alignment,.equivalent_labels=options->equivalent_labels,
        .unexpressed_agent=translation && options->unexpressed_agent && options->english &&
                           !options->keep_source_language,
        .allow_provisional_nominals=translation,
        .partial_nominals=translation ? piece : NULL};
}

static ReferentIdentity reference_identity(const ReferenceUse *used) {
    return used->grounded ? IDENTITY_DESCRIPTION : used->scoped ? IDENTITY_OCCURRENCE : IDENTITY_LEGACY;
}

static void use_reference(ReferenceUse *used, MdChatSpan source) {
    MdChatSpan *span = used->scoped && source.begin >= used->sentence_begin ? &used->clause : &used->previous;
    include_reference(span,source);
}

static bool competing_clause(const Sentence *sentence, size_t current, const Entity *reference,
                             const Entity *exclude, const Entity *matched, RoleConstraint allowed,
                             ReferentIdentity identity) {
    /* New mentions in a compound are outside the preceding sentence's binding.
       Their presence makes an otherwise unique preceding candidate insufficient. */
    for (size_t i = 0; i < sentence->count; ++i) {
        if (i == current || sentence->nodes[i].join != JOIN_NONE) continue;
        const Clause *c = &sentence->nodes[i].clause;
        for (size_t j = 0; j < clause_entity_count(c); ++j) {
            const Entity *role = clause_entity_const(c,j);
            Entity anchors[ENTITY_NOMINAL_LIMIT] = {0};
            const Entity *mentions[ENTITY_NOMINAL_LIMIT+1u] = {role};
            size_t mention_count = 1u;
            for (size_t term = 1; term < entity_nominal_count(role); ++term) {
                anchors[mention_count-1u] = entity_suffix(role,term);
                mentions[mention_count] = &anchors[mention_count-1u];
                ++mention_count;
            }
            for (size_t k = 0; k < mention_count; ++k) {
                const Entity *entity = mentions[k];
                if (entity->head.pronoun || same_referent(matched,entity,identity)) continue;
                if (referent_compatible(entity,reference,exclude,identity) &&
                    argument_match(entity,allowed) != ROLE_EXCLUDED) return true;
            }
        }
    }
    return false;
}

static uint32_t role_concept(const MdSense *reading, RoleConstraint allowed) {
    if (reading->synset) return reading->synset;
    return (allowed.subtypes & (MD_FINE_ENTERABLE|MD_FINE_MOUNTABLE)) ?
            md_senses_entry_concept_for(reading,allowed.subtypes) : 0;
}

/* A narrower target label can preserve an established meaning through the
   same argument constraints, even when another synonym also names other concepts. */
static bool reversible_label(const MdSense *reading, RoleConstraint allowed, bool english) {
    uint32_t concept = role_concept(reading,allowed);
    if (!concept) return false;
    const char *label = md_senses_label(reading, !english);
    MdSenseSet reverse = md_senses_lookup(!english,label,strlen(label));
    if (reverse.incomplete && (!reverse.incomplete_types ||
        (reverse.incomplete_types & (allowed.types|MD_SEM_OTHER)))) return false;
    bool covered = false;
    for (size_t i = 0; i < reverse.count; ++i) {
        const MdSense *other = &reverse.items[i];
        RoleMatch result = reading_match(other,allowed);
        if (result == ROLE_EXCLUDED) continue;
        if (result != ROLE_MATCH || role_concept(other,allowed) != concept) return false;
        covered = true;
    }
    return covered;
}

static unsigned entry_concept_types(uint32_t concept, RoleConstraint allowed) {
    unsigned supported = md_senses_synset_entry_roles(concept,NULL);
    if (!(supported & allowed.subtypes)) return 0;
    /* The frozen conveyance, boarding and enclosure classes are artifacts.
       The mounting projection additionally includes animals. */
    if (supported & (MD_FINE_CONVEYANCE|MD_FINE_BOARDABLE|MD_FINE_ENTERABLE)) return MD_SEM_ARTIFACT;
    return supported & MD_FINE_MOUNTABLE ? MD_SEM_ARTIFACT|MD_SEM_ANIMAL : 0u;
}

static bool select_sense(Nominal *e, RoleConstraint allowed, bool english, bool role_evidence, bool alignment,
                         bool preserve_role_types,bool contextual_verb_selection,bool allow_provisional,
                         bool *provisional) {
    if (provisional) *provisional=false;
    if (e->opaque) return false;
    const MdSenseSet *readings = &e->candidates;
    if (e->sense || !readings->count) {
        RoleMatch match = nominal_argument_match(e,allowed);
        /* Preserve an explicit name verbatim when the frame admits both
           ordinary participants and a qualified artifact class. The name
           remains unproved for subsequent inference or reference binding. */
        bool literal_name = e->name.bytes && (allowed.types & ~allowed.refined_types);
        return match == ROLE_MATCH || (match == ROLE_UNPROVED &&
                                      (literal_name || third_person_reference(e->pronoun)));
    }
    bool incomplete_role_set=readings->incomplete &&
        (!allowed.types || !readings->incomplete_types ||
         (readings->incomplete_types & (allowed.types|MD_SEM_OTHER)) ||
         (allowed.strict && md_senses_role_needs_taxonomy(readings->incomplete_types,allowed.types)));
    if (incomplete_role_set && !(allow_provisional && contextual_verb_selection)) return false;
    const MdSense *first = NULL, *proved = NULL, *aligned = NULL, *reversible = NULL;
    const MdSense *provisional_reading=NULL;
    unsigned provisional_types=0u;
    bool same_output = true, same_concept = true, has_role_evidence = !allowed.types;
    unsigned surviving=0u, excluded=0u;
    bool unknown_reading=incomplete_role_set;
    uint32_t first_concept = 0;
    unsigned types = 0;
    for (size_t i = 0; i < readings->count; ++i) {
        const MdSense *reading = &readings->items[i];
        RoleMatch match = reading_match(reading,allowed);
        if (match == ROLE_EXCLUDED) { ++excluded; continue; }
        if (match == ROLE_UNPROVED) {
            if (allow_provisional && contextual_verb_selection) { unknown_reading=true; continue; }
            return false;
        }
        if ((reading->types&MD_SEM_OTHER) && !(reading->types&allowed.types) &&
            allow_provisional && contextual_verb_selection) {
            unknown_reading=true;
            if (reading->types&~MD_SEM_OTHER) ++excluded;
            continue;
        }
        ++surviving;
        uint32_t concept = role_concept(reading,allowed);
        bool conditioned = concept && !reading->synset;
        unsigned taxonomy = allowed.strict ? md_senses_reading_taxonomy(reading) : 0u;
        unsigned reading_types = md_senses_reconcile_role_types(reading->types,taxonomy);
        if (!provisional_reading && match==ROLE_MATCH && (reading_types&allowed.types)) {
            provisional_reading=reading;
            provisional_types=reading_types&allowed.types;
        }
        if (allowed.subtypes & (MD_FINE_ENTERABLE|MD_FINE_MOUNTABLE)) has_role_evidence = true;
        if (reading_types & allowed.types) {
            unsigned proved_types = role_evidence ? md_senses_role_types(reading) : 0u;
            if (proved_types) proved_types = md_senses_reconcile_role_types(proved_types,taxonomy);
            if ((reading->flags & MD_SENSE_EXACT) || (proved_types && !(proved_types & ~allowed.types)))
                has_role_evidence = true;
        }
        if (!first) { first = reading; first_concept = concept; }
        else {
            const char *a = md_senses_label(first, !english);
            const char *b = md_senses_label(reading, !english);
            same_output = same_output && !strcmp(a,b);
            same_concept = same_concept && first_concept && first_concept == concept;
        }
        if ((!proved || !proved->synset) && reading->synset && (reading->flags & MD_SENSE_EXACT)) proved = reading;
        if (!proved && conditioned) proved = reading;
        if (!reversible && (allowed.subtypes & (MD_FINE_ENTERABLE|MD_FINE_MOUNTABLE)) &&
            (conditioned || (reading->flags & MD_SENSE_EXACT) || (alignment && md_senses_aligned(reading))) &&
            reversible_label(reading,allowed,english)) reversible = reading;
        if (alignment && !aligned && reading->synset && md_senses_aligned(reading) &&
            (!allowed.types || ((md_senses_alignment_role_types(reading) | taxonomy) & reading_types & allowed.types)))
            aligned = reading;
        types |= reading_types;
        if (allowed.strict && !taxonomy && (reading_types & MD_SEM_ANIMAL)) types |= MD_SEM_BODY;
    }
    if (allow_provisional && contextual_verb_selection && unknown_reading && excluded &&
        provisional_reading && provisional_types) {
        e->sense=provisional_reading;
        e->sense_established=false;
        e->sense_types=provisional_types;
        if (provisional) *provisional=true;
        return true;
    }
    /* Independent translation evidence can choose a rendering for one
       surviving concept. It cannot eliminate a competing concept. */
    if (same_concept && aligned) {
        has_role_evidence = true;
        if (!proved) proved = aligned;
    }
    if (same_concept && reversible) proved = reversible;
    if (contextual_verb_selection && allowed.types && surviving==1u && excluded)
        has_role_evidence=true;
    if (!first || (!same_output && (!has_role_evidence || !same_concept || !proved))) return false;
    e->sense = same_concept && proved ? proved : first;
    e->sense_established = same_concept && proved && proved->synset;
    if (preserve_role_types && same_concept && first_concept && !e->sense->synset && allowed.subtypes) {
        unsigned proved_types = entry_concept_types(first_concept,allowed);
        if (proved_types) types = proved_types;
    }
    e->sense_types = types;
    return true;
}

static const Referent *stated_referent(const Entity *e, const Discourse *discourse,
                                       bool english, RoleConstraint allowed, unsigned role) {
    if (!discourse || !e->head.candidates.count || e->head.possessor ||
        (e->head.determiner != DET_DEFINITE && e->head.determiner != DET_THIS && e->head.determiner != DET_THAT))
        return NULL;
    const Referent *match = NULL;
    bool matched_role = false;
    for (size_t i = 0; i < discourse->count; ++i) {
        const Referent *prior = &discourse->items[i];
        const MdSense *sense = prior->entity.head.sense;
        if (prior->surface_only || !sense || !prior->entity.head.sense_established ||
            prior->entity.head.plural != e->head.plural || !same_attachment(e,&prior->entity) ||
            argument_match(&prior->entity,allowed) != ROLE_MATCH) continue;
        Slice raw = prior->entity.head.surface;
        if (e->head.surface.bytes != raw.bytes) continue;
        size_t pos = 0;
        for (; pos < raw.bytes; ++pos) {
            unsigned a = (unsigned char)raw.text[pos], b = (unsigned char)e->head.surface.text[pos];
            if (english ? fold(a) != fold(b) : a != b) break;
        }
        if (pos != raw.bytes) continue;
        bool same_role = role && !(role&(role-1u)) && (prior->roles&role);
        if (!match || (same_role && !matched_role)) {
            match = prior;
            matched_role = same_role;
        } else if (same_role == matched_role) return NULL;
    }
    return match;
}

/* A description may narrow the antecedent's modifiers. The reverse would
   assign an attribute to an earlier mention without evidence. */
static bool matching_description(const Entity *stated, const Entity *prior, bool english,
                                 RoleConstraint allowed, bool alignment, const MdSense **reading) {
    if (stated->head.plural != prior->head.plural || stated->head.possessor != prior->head.possessor ||
        (stated->relation != NOMINAL_SIMPLE && !same_attachment(stated,prior))) return false;
    for (size_t i = 0; i < stated->head.adjective_count; ++i) {
        size_t j = 0;
        while (j < prior->head.adjective_count && stated->head.adjectives[i] != prior->head.adjectives[j]) ++j;
        if (j == prior->head.adjective_count) return false;
    }
    if (stated->head.noun) return stated->head.noun == prior->head.noun;
    if (!prior->head.sense_established) return false;
    uint32_t synset = prior->head.sense->synset;
    if (stated->head.sense_established) return stated->head.sense->synset == synset;
    if (stated->head.determiner != DET_THIS && stated->head.determiner != DET_THAT) {
        Slice a = stated->head.surface, b = prior->head.surface;
        if (!a.bytes || a.bytes != b.bytes) return false;
        for (size_t i = 0; i < a.bytes; ++i) {
            unsigned left = (unsigned char)a.text[i], right = (unsigned char)b.text[i];
            if (english ? fold(left) != fold(right) : left != right) return false;
        }
    }
    /* A demonstrative can point to an established concept under a different
       label. Its own dictionary reading must independently attest that concept. */
    for (size_t i = 0; i < stated->head.candidates.count; ++i) {
        const MdSense *candidate = &stated->head.candidates.items[i];
        if (candidate->synset != synset || (allowed.types && !(candidate->types & allowed.types)) ||
            reading_match(candidate,allowed) != ROLE_MATCH) continue;
        if (!(candidate->flags & MD_SENSE_EXACT) &&
            (!alignment || !md_senses_aligned(candidate) ||
             (allowed.types && !(md_senses_alignment_role_types(candidate) & candidate->types & allowed.types)))) continue;
        *reading = candidate;
        return true;
    }
    return false;
}

static bool ground_description(Entity *entity, const Discourse *discourse, bool english,
                               RoleConstraint allowed, bool selected, ReferenceUse *used) {
    bool indefinite_owner = false;
    for (size_t term = 1; term < entity_nominal_count(entity); ++term) {
        const Nominal *owner = entity_nominal_const(entity,term);
        if (owner->determiner == DET_INDEFINITE || owner->determiner == DET_ONE) {
            indefinite_owner = true;
            break;
        }
    }
    if (!discourse || !entity->head.surface.bytes || third_person_reference(entity->head.possessor) ||
        entity->head.determiner == DET_INDEFINITE || entity->head.determiner == DET_ONE ||
        (english && entity->head.determiner == DET_NONE && !entity->head.possessor &&
         entity->relation == NOMINAL_SIMPLE) ||
        indefinite_owner) return selected;
    const Referent *match = NULL;
    const MdSense *matched_reading = NULL;
    for (size_t i = 0; i < discourse->count; ++i) {
        const Referent *candidate = &discourse->items[i];
        const MdSense *reading = NULL;
        if (candidate->surface_only || argument_match(&candidate->entity,allowed) != ROLE_MATCH ||
            !matching_description(entity,&candidate->entity,english,allowed,used->sense_alignment,&reading) ||
            (!selected && !reading)) continue;
        if (match) {
            /* The description can still be rendered as written, but it
               adds no independently identified referent to later sentences. */
            entity->head.ambiguous_reference = true;
            return selected;
        }
        match = candidate;
        matched_reading = reading;
    }
    if (!match) return selected;
    const Entity *prior = &match->entity;
    entity->head.antecedent_identity = prior->head.antecedent_identity ? prior->head.antecedent_identity : prior->head.surface.text;
    if (!selected) {
        entity->head.sense = matched_reading;
        entity->head.sense_established = true;
        unsigned taxonomy = allowed.strict ? md_senses_reading_taxonomy(matched_reading) : 0u;
        entity->head.sense_types = md_senses_reconcile_role_types(matched_reading->types,taxonomy);
        use_reference(used,match->source);
    }
    return true;
}

static void bind_referent(Entity *entity, const Referent *antecedent, ReferenceUse *used) {
    *entity = antecedent->entity;
    if (used->grounded && (entity->head.determiner == DET_INDEFINITE || entity->head.determiner == DET_ONE))
        entity->head.determiner = DET_DEFINITE;
    if (used->grounded) {
        for (size_t term = 1; term < entity_nominal_count(entity); ++term) {
            Nominal *owner = entity_nominal(entity,term);
            if (owner->determiner != DET_INDEFINITE && owner->determiner != DET_ONE) continue;
            entity->definite_reference = true;
            if (entity->head.determiner == DET_NONE) entity->head.determiner = DET_DEFINITE;
            break;
        }
    }
    use_reference(used,antecedent->source);
}

static bool bind_place_reference(const Sentence *sentence, size_t index, Clause *c,
                                 const Discourse *discourse, ReferenceUse *used) {
    if (!c->locative) return true;
    if (!discourse || discourse->saturated || discourse->ambiguous_place || !locative_uncontested(c))
        return false;

    size_t role = c->locative == LOCATIVE_LOCATION ? 2u : 3u;
    RoleConstraint allowed = clause_argument(c,role);
    const Referent *match = NULL;
    for (size_t i = 0; i < discourse->count; ++i) {
        const Referent *candidate = &discourse->items[i];
        if (candidate->surface_only || candidate->anchor_only || !candidate->place_source.end ||
            argument_match(&candidate->entity,allowed) == ROLE_EXCLUDED) continue;
        if (match) return false;
        match = candidate;
    }
    if (!match) return false;
    unsigned types = entity_types(&match->entity.head);
    if (types & MD_SEM_LOCATION) types &= ~MD_SEM_ORGANIZATION;
    if (!types || !allowed.types || (types & ~allowed.types) ||
        argument_match(&match->entity,allowed) != ROLE_MATCH) return false;

    for (size_t i = 0; i < sentence->count; ++i) {
        const SentenceNode *node = &sentence->nodes[i];
        if (node->join == JOIN_IF || node->join == JOIN_OR) return false;
        if (i == index || node->join != JOIN_NONE) continue;
        const Clause *other = &node->clause;
        const Entity *mentions[] = {&other->location,&other->site};
        for (size_t j = 0; j < sizeof mentions/sizeof *mentions; ++j) {
            const Entity *entity = mentions[j];
            if (!place_argument(other,j+2u) || !present(entity) ||
                same_referent(&match->entity,entity,discourse->identity)) continue;
            if (argument_match(entity,allowed) != ROLE_EXCLUDED) return false;
        }
    }

    Referent place = *match;
    place.source = place.place_source;
    bind_referent(role == 2 ? &c->location : &c->site,&place,used);
    return true;
}

enum { OMISSION_SLOT_LIMIT = 3 + CLAUSE_ARGUMENT_LIMIT };
enum { OMISSION_ASSIGNMENT_LIMIT = 1u << OMISSION_SLOT_LIMIT };
typedef struct {
    const Referent *current[OMISSION_SLOT_LIMIT], *result[OMISSION_SLOT_LIMIT];
    const Referent *consensus[OMISSION_SLOT_LIMIT];
    unsigned matches, score, best_score, stable_roles;
    bool found, prefer_roles;
} OmissionSearch;

typedef struct {
    const Referent *consensus[OMISSION_SLOT_LIMIT];
    unsigned matches, score, stable_roles;
    bool found;
} OmissionAssignmentState;

static bool referent_supports_omitted_role(const Referent *referent, RoleConstraint allowed,
                                           unsigned expected_role, bool allow_surface_only) {
    RoleMatch match=argument_match(&referent->entity,allowed);
    return match==ROLE_MATCH ||
           (match==ROLE_UNPROVED && allow_surface_only && referent->surface_only &&
            expected_role && (referent->roles&expected_role));
}

static void search_omissions(const Discourse *discourse, Entity **roles, const RoleConstraint *allowed,
                             const unsigned expected_roles[OMISSION_SLOT_LIMIT], unsigned missing,
                             size_t slot_count, bool allow_surface_only, OmissionSearch *search) {
    OmissionSearch initial = *search;
    OmissionAssignmentState states[OMISSION_ASSIGNMENT_LIMIT] = {0};
    size_t state_count = (size_t)1u << slot_count;
    states[0] = (OmissionAssignmentState){.matches=1u,.found=true};

    for (size_t i = 0; i < discourse->count; ++i) {
        const Referent *candidate = &discourse->items[i];
        /* A nominal attachment is not an unexpressed participant of another event. */
        if (candidate->anchor_only) continue;
        const Entity *entity = &candidate->entity;
        unsigned eligible = 0u;
        for (size_t role = 0; role < slot_count; ++role) {
            unsigned bit = 1u << role;
            bool explicit_role = expected_roles[role] &&
                                 (candidate->roles & expected_roles[role]) != 0u;
            bool typed_unresolved_role = expected_roles[role] &&
                (candidate->possible_roles & expected_roles[role]) &&
                (allowed[role].types || allowed[role].subtypes);
            if (!(missing & bit) ||
                (initial.prefer_roles && expected_roles[role] &&
                 !explicit_role && !typed_unresolved_role) ||
                argument_match(entity,allowed[role]) == ROLE_EXCLUDED ||
                (candidate->surface_only &&
                 !(allow_surface_only && explicit_role &&
                   argument_match(entity,allowed[role]) == ROLE_UNPROVED)) ||
                (!role && !allowed[role].types && !candidate->subject &&
                 !participant_in_context(entity))) continue;
            bool repeated = false;
            for (size_t j = 0; j < slot_count; ++j) {
                const Entity *other = initial.current[j] ? &initial.current[j]->entity : roles[j];
                if (j != role && same_referent(entity,other,discourse->identity)) {
                    repeated = true;
                    break;
                }
            }
            if (!repeated) eligible |= bit;
        }
        if (!eligible) continue;

        /* Each discourse referent is considered once, so an assignment cannot
           consume it for two omitted roles. Descending masks keep this a 0/1
           update instead of recursively enumerating every role permutation. */
        for (size_t subset = state_count; subset-- > 0u;) {
            OmissionAssignmentState source = states[subset];
            if (!source.found) continue;
            unsigned choices = eligible & missing & ~(unsigned)subset;
            while (choices) {
                unsigned bit = choices & (~choices + 1u);
                choices &= ~bit;
                size_t role = 0u;
                while (!(bit & (1u << role))) ++role;
                size_t combined = subset | bit;
                OmissionAssignmentState *target = &states[combined];
                unsigned score = source.score +
                    (initial.prefer_roles && expected_roles[role] &&
                     (candidate->roles & expected_roles[role]) ? 2u : 0u) +
                    (initial.prefer_roles && expected_roles[role] &&
                     (candidate->focus_roles & expected_roles[role]) ? 1u : 0u);
                if (!target->found || (initial.prefer_roles && score > target->score)) {
                    *target = source;
                    target->found = true;
                    target->matches = source.matches;
                    target->score = score;
                    target->stable_roles = source.stable_roles | bit;
                    target->consensus[role] = candidate;
                } else if (!initial.prefer_roles || score == target->score) {
                    target->matches = target->matches + source.matches >= 2u ?
                                      2u : target->matches + source.matches;
                    if (initial.prefer_roles) {
                        for (size_t j = 0; j < slot_count; ++j) {
                            unsigned assigned = 1u << j;
                            if (!(combined & assigned)) continue;
                            const Referent *incoming = j == role ? candidate : source.consensus[j];
                            bool incoming_stable = j == role || (source.stable_roles & assigned) != 0u;
                            if (!(target->stable_roles & assigned) || !incoming_stable ||
                                target->consensus[j] != incoming) {
                                target->stable_roles &= ~assigned;
                                target->consensus[j] = NULL;
                            }
                        }
                    }
                }
            }
        }
    }

    OmissionAssignmentState result = states[missing];
    if (!result.found) return;
    search->found = true;
    search->matches = result.matches;
    search->best_score = result.score;
    search->stable_roles = result.stable_roles;
    for (size_t role = 0; role < slot_count; ++role) {
        const Referent *bound = initial.current[role];
        search->result[role] = bound ? bound : result.consensus[role];
        search->consensus[role] = bound ? bound : result.consensus[role];
    }
}

static bool bind_omissions(Clause *clause, Entity **roles, const RoleConstraint *allowed,
                           const Discourse *discourse, ReferenceUse *used) {
    Entity omitted[CLAUSE_ARGUMENT_LIMIT] = {[0] = {.head={0},.related={0}}};
    Entity *slots[OMISSION_SLOT_LIMIT] = {roles[0],roles[1],roles[2]};
    RoleConstraint constraints[OMISSION_SLOT_LIMIT] = {allowed[0],allowed[1],allowed[2]};
    unsigned expected_roles[OMISSION_SLOT_LIMIT] = {ARG_SUBJECT,ARG_DIRECT,0u};
    bool new_argument[OMISSION_SLOT_LIMIT] = {false};
    unsigned required_roles = missing_roles(clause);
    Verb frame = verb_argument_frame(clause);
    unsigned link = linked_role(clause);
    size_t slot_count = 3u, omitted_count = 0u;
    unsigned missing = 0u, required = 0u;
    if (clause->mood != DIRECTIVE && !ambient_clause(clause) && !clause->passive_voice &&
        !present(slots[0])) {
        missing |= 1u;
        required |= 1u;
    }
    if (((frame.roles | frame.required) & ARG_DIRECT) && !present(slots[1])) {
        missing |= 2u;
        if (required_roles & ARG_DIRECT) required |= 2u;
    }
    if (link && !(link & (link-1u)) && !(clause->adjunct & link) && !present(slots[2])) {
        missing |= 4u;
        expected_roles[2] = link;
        if (required_roles & link) required |= 4u;
    }
    static const unsigned additional_roles[] = {ARG_REASON,ARG_TOPIC,ARG_INTERLOCUTOR,ARG_SOURCE};
    for (size_t pass = 0; pass < 2u; ++pass) {
        for (size_t i = 0; i < sizeof additional_roles/sizeof *additional_roles; ++i) {
            unsigned role = additional_roles[i];
            bool mandatory = (required_roles & role) != 0u;
            if (mandatory != (pass == 0u) || !((frame.roles | frame.required) & role)) continue;
            size_t argument = clause->argument_count;
            for (size_t j = 0; j < clause->argument_count; ++j)
                if (clause->arguments[j].role == role) { argument = j; break; }
            bool existing = argument < clause->argument_count;
            if (!existing && clause->argument_count + omitted_count == CLAUSE_ARGUMENT_LIMIT) {
                if (mandatory) return false;
                continue;
            }
            if (slot_count == OMISSION_SLOT_LIMIT) {
                if (mandatory) return false;
                continue;
            }
            size_t slot = slot_count++;
            expected_roles[slot] = role;
            if (existing) {
                slots[slot] = &clause->arguments[argument].entity;
                constraints[slot] = clause_argument(clause,4u+argument);
            } else {
                slots[slot] = &omitted[omitted_count++];
                new_argument[slot] = true;
                const ArgumentRelation *relation = argument_relation(role);
                constraints[slot] = (RoleConstraint){.types=relation ? relation->types : 0u,
                                                     .strict=clause->strict_role_proof};
            }
            if (!present(slots[slot])) {
                missing |= 1u << slot;
                if (mandatory) required |= 1u << slot;
            }
        }
    }
    if (!missing) return true;
    if (!discourse || discourse->saturated) return required == 0u;
    OmissionSearch seed = {.prefer_roles=clause->contextual_omissions};
    unsigned unresolved = missing;
    bool allow_surface_only=used && used->partial_nominals;
    if (missing & 1u) {
        const Referent *topic = NULL;
        bool ambiguous_topic = false;
        for (size_t i = 0; i < discourse->count; ++i) {
            const Referent *candidate = &discourse->items[i];
            bool surface_topic=allow_surface_only && candidate->surface_only &&
                (candidate->roles&ARG_SUBJECT) &&
                argument_match(&candidate->entity,allowed[0])==ROLE_UNPROVED;
            if (!candidate->subject || candidate->anchor_only ||
                (argument_match(&candidate->entity,allowed[0]) != ROLE_MATCH && !surface_topic)) continue;
            if (topic && !same_referent(&topic->entity,&candidate->entity,discourse->identity)) {
                ambiguous_topic = true;
                break;
            }
            topic = candidate;
        }
        if (topic && !ambiguous_topic) {
            seed.current[0] = topic;
            unresolved &= ~1u;
        }
    }
    OmissionSearch search = seed;
    search_omissions(discourse,slots,constraints,expected_roles,unresolved,slot_count,
                     allow_surface_only,&search);
    unsigned bind_roles = missing;
    if (search.matches != 1u) {
        if (!required) {
            if (!search.prefer_roles || !search.matches) return true;
            bind_roles = search.stable_roles;
        } else {
            unsigned mandatory = required;
            OmissionSearch required_search = seed;
            if (required_search.current[0]) mandatory &= ~1u;
            search_omissions(discourse,slots,constraints,expected_roles,mandatory,slot_count,
                             allow_surface_only,&required_search);
            if (required_search.matches != 1u) return false;
            search = required_search;
            bind_roles = mandatory;
        }
    }
    if (seed.current[0] && search.result[0]) bind_roles |= 1u;
    if ((bind_roles & 1u) && search.result[0] && !constraints[0].types && !search.result[0]->subject)
        return false;
    /* Bind only roles shared by the best assignments, with proof for each role. */
    for (size_t i = 0; i < slot_count; ++i)
        if (search.result[i] && (bind_roles & (1u << i)) &&
            !referent_supports_omitted_role(search.result[i],constraints[i],expected_roles[i],
                                            allow_surface_only)) return false;
    for (size_t i = 0; i < slot_count; ++i) {
        if (!search.result[i] || !(bind_roles & (1u << i))) continue;
        bind_referent(slots[i],search.result[i],used);
        if (i == 2) clause->adjunct = link;
        if (new_argument[i] && !clause_add_argument(clause,expected_roles[i],*slots[i])) return false;
    }

    return true;
}

static size_t clause_role_bindings(Clause *clause, Entity **roles,
                                   RoleConstraint *allowed) {
    size_t count=clause_entity_count(clause);
    for (size_t role=0;role<count;++role) {
        roles[role]=clause_entity(clause,role);
        allowed[role]=clause_argument(clause,role);
    }
    return count;
}

static unsigned contextual_omission_evidence(const Clause *clause, unsigned *missing) {
    if (!clause) return 0u;
    if (missing) *missing=clause_choice_missing(clause);
    if (!clause->contextual_verb_selection || !clause->semantic_roles ||
        !clause->contextual_omissions || !clause->discourse_context ||
        !clause->discourse_context->count || clause->discourse_context->saturated) return 0u;

    Clause resolved=*clause;
    const size_t original_count=clause_entity_count(clause);
    Entity *roles[4u+CLAUSE_ARGUMENT_LIMIT]={0};
    RoleConstraint allowed[4u+CLAUSE_ARGUMENT_LIMIT];
    (void)clause_role_bindings(&resolved,roles,allowed);
    ReferenceUse used={0};
    if (!bind_omissions(&resolved,roles,allowed,clause->discourse_context,&used)) return 0u;

    if (missing) *missing=clause_choice_missing(&resolved);
    unsigned supplied=0u;
    for (size_t role=0;role<clause_entity_count(&resolved);++role) {
        const Entity *before=role<original_count ? clause_entity_const(clause,role) : NULL;
        const Entity *after=clause_entity_const(&resolved,role);
        if ((!before || !present(before)) && present(after)) ++supplied;
    }
    return supplied;
}

static const char *english_participle(const Verb *verb) {
    size_t first, last;
    if (english_inflection_range(verb,&first,&last)) {
        for (size_t i=first;i<last;++i)
            if (verb_inflections[i].participle &&
                !strcmp(verb_inflections[i].participle,verb->past)) return verb->past;
        for (size_t i=first;i<last;++i)
            if (verb_inflections[i].participle) return verb_inflections[i].participle;
        return NULL;
    }
    size_t bytes = english_lemma_head_length(verb->past);
    return bytes >= 2u && !strcmp(verb->past+bytes-2u,"ed") ? verb->past : NULL;
}

static bool english_participle_matches(const Verb *verb, Slice form) {
    if (english_multiword_lemma(verb ? verb->en : NULL)) return false;
    size_t first, last;
    if (english_inflection_range(verb,&first,&last)) {
        return (english_inflection_matches(form,first,last,false,ENGLISH_INFLECTION_PARTICIPLE,NULL)&
                ENGLISH_INFLECTION_PARTICIPLE)!=0u;
    }
    const char *participle=english_participle(verb);
    return participle && folded(form,participle);
}

static bool english_participle_head_matches(const Verb *verb,Slice form) {
    if (!verb) return false;
    size_t first,last;
    if (english_inflection_range(verb,&first,&last)) {
        return (english_inflection_matches(form,first,last,true,ENGLISH_INFLECTION_PARTICIPLE,NULL)&
                ENGLISH_INFLECTION_PARTICIPLE)!=0u;
    }
    const char *participle=english_participle(verb);
    return participle && folded_lemma_head(form,participle);
}

static bool english_verb_inflection_matches(const Verb *verb, Slice form)
{
    if (!verb->en || !verb->past || english_multiword_lemma(verb->en) ||
        (verb->flags & VB_JAPANESE_ONLY)) return false;
    return english_form_matches(verb,form,ENGLISH_FORM_THIRD_PERSON,false) ||
           (strcmp(verb->en,verb->past) &&
            english_form_matches(verb,form,ENGLISH_FORM_PAST_SIMPLE,false)) ||
           english_form_matches(verb,form,ENGLISH_FORM_PROGRESSIVE,false) ||
           english_participle_matches(verb,form);
}

static bool english_letter(char c)
{
    return (c>='A' && c<='Z') || (c>='a' && c<='z');
}

static bool english_word_char(char c)
{
    return english_letter(c) || c=='\'';
}

static bool previous_english_word(const char *text,size_t before,size_t *begin,size_t *end)
{
    size_t at=before;
    while (at && !english_letter(text[at-1u])) --at;
    *end=at;
    while (at && english_word_char(text[at-1u])) --at;
    *begin=at;
    return *begin<*end;
}

static bool english_content_frame(const char *surface,size_t bytes,
                                 MdLanguageContentFrame *frame)
{
    for (size_t begin=0;begin<bytes;) {
        if (!english_letter(surface[begin])) { ++begin; continue; }
        size_t end=begin+1u;
        while (end<bytes && english_word_char(surface[end])) ++end;
        Slice form={surface+begin,end-begin};
        MdLanguageContentKind selected=MD_LANGUAGE_CONTENT_NONE;
        bool selected_past=false, found=false, unique=true;
        for (size_t table=0;table<2u;++table) {
            const Verb *inventory=table ? contextual_verbs : verbs;
            size_t count=table ? sizeof contextual_verbs/sizeof *contextual_verbs :
                                 sizeof verbs/sizeof *verbs;
            for (size_t i=0;i<count;++i) {
                const Verb *verb=&inventory[i];
                unsigned flags=verb->flags & (VB_CONTENT_SPEECH|VB_CONTENT_BELIEF);
                if (!verb->en || !verb->past || !flags || flags==(VB_CONTENT_SPEECH|VB_CONTENT_BELIEF) ||
                    (verb->flags & VB_JAPANESE_ONLY)) continue;
                bool present_form=folded(form,verb->en) ||
                                  english_form_matches(verb,form,ENGLISH_FORM_THIRD_PERSON,false);
                bool past_form=strcmp(verb->en,verb->past) &&
                               english_form_matches(verb,form,ENGLISH_FORM_PAST_SIMPLE,false);
                if (!present_form && !past_form) continue;
                MdLanguageContentKind candidate=flags==VB_CONTENT_SPEECH ? MD_LANGUAGE_CONTENT_SPEECH :
                                                                              MD_LANGUAGE_CONTENT_BELIEF;
                bool candidate_past=!present_form && past_form;
                if (!found) {
                    selected=candidate;
                    selected_past=candidate_past;
                    found=true;
                } else if (selected!=candidate || selected_past!=candidate_past) unique=false;
            }
        }
        if (!found) { begin=end; continue; }
        if (!unique) return false;

        size_t predicate_begin=begin, previous_begin=0u, previous_end=0u;
        bool negative=false, past=selected_past;
        if (previous_english_word(surface,begin,&previous_begin,&previous_end)) {
            Slice previous={surface+previous_begin,previous_end-previous_begin};
            size_t prior_begin=0u, prior_end=0u;
            bool prior_exists=previous_english_word(surface,previous_begin,&prior_begin,&prior_end);
            Slice prior=prior_exists ? (Slice){surface+prior_begin,prior_end-prior_begin} : (Slice){0};
            if (folded(previous,"not")) {
                if (folded(prior,"did")) {
                    past=true; negative=true; predicate_begin=prior_begin;
                } else if (folded(prior,"do") || folded(prior,"does")) {
                    past=false; negative=true; predicate_begin=prior_begin;
                }
                else return false;
            } else if (folded(previous,"didn't")) {
                past=true; negative=true; predicate_begin=previous_begin;
            } else if (folded(previous,"don't") || folded(previous,"doesn't")) {
                past=false; negative=true; predicate_begin=previous_begin;
            } else if (folded(previous,"did")) {
                past=true; predicate_begin=previous_begin;
            } else if (folded(previous,"do") || folded(previous,"does")) {
                past=false; predicate_begin=previous_begin;
            }
        }
        *frame=(MdLanguageContentFrame){selected,past,negative,predicate_begin,end};
        return true;
    }
    return false;
}

bool md_language_english_verb_frame(const char *surface, size_t bytes,
                                    char *lemma, size_t capacity,
                                    const char **japanese_meaning)
{
    if (!surface || !bytes || !lemma || !capacity) return false;
    Slice form=slice(surface,bytes);
    const char *winner=NULL, *meaning=NULL;
    bool meaning_unique=true;
    for (size_t table=0;table<2u;++table) {
        const Verb *inventory=table ? contextual_verbs : verbs;
        size_t count=table ? sizeof contextual_verbs/sizeof *contextual_verbs :
                             sizeof verbs/sizeof *verbs;
        for (size_t i=0;i<count;++i) {
            const Verb *verb=&inventory[i];
            if (!english_verb_inflection_matches(verb,form)) continue;
            if (winner && strcmp(winner,verb->en)) return false;
            winner=verb->en;
            if (!verb->ja || !*verb->ja) meaning_unique=false;
            else if (!meaning) meaning=verb->ja;
            else if (strcmp(meaning,verb->ja)) meaning_unique=false;
        }
    }
    if (!winner) return false;
    size_t length=strlen(winner);
    if (length>=capacity) return false;
    memcpy(lemma,winner,length+1u);
    if (japanese_meaning) *japanese_meaning=meaning_unique ? meaning : NULL;
    return true;
}

bool md_language_english_verb_meaning(const char *surface, size_t bytes,
                                      const char **japanese_meaning)
{
    if (!surface || !bytes || !japanese_meaning) return false;
    Slice form=slice(surface,bytes);
    const char *meaning=NULL;
    bool found=false, unique=true;
    for (size_t table=0;table<2u;++table) {
        const Verb *inventory=table ? contextual_verbs : verbs;
        size_t count=table ? sizeof contextual_verbs/sizeof *contextual_verbs :
                             sizeof verbs/sizeof *verbs;
        for (size_t i=0;i<count;++i) {
            const Verb *verb=&inventory[i];
            if (!english_verb_inflection_matches(verb,form)) continue;
            found=true;
            if (!verb->ja || !*verb->ja) {
                unique=false;
                continue;
            }
            if (!meaning) meaning=verb->ja;
            else if (strcmp(meaning,verb->ja)) unique=false;
        }
    }
    if (!found || !unique || !meaning) return false;
    *japanese_meaning=meaning;
    return true;
}

bool md_language_english_verb_lemma(const char *surface, size_t bytes,
                                    char *lemma, size_t capacity)
{
    return md_language_english_verb_frame(surface,bytes,lemma,capacity,NULL);
}

static bool agentless_event_shape(const SentenceNode *node) {
    const Clause *clause = &node->clause;
    Verb frame = verb_argument_frame(clause);
    return historical_event(node) && clause->verb && (frame.roles & ARG_DIRECT) && !frame.object_link &&
           !missing_roles(clause) && !present(&clause->subject) && present(&clause->object) &&
           clause->time != TIME_EVERY_DAY;
}

static bool choose_unexpressed_agent(SentenceNode *node, Entity **roles, const RoleConstraint *allowed,
                                     const Discourse *discourse) {
    if (!agentless_event_shape(node) || (discourse && discourse->saturated)) return false;
    for (size_t role = 1; role < 4; ++role) {
        const Entity *entity = roles[role];
        if (!present(entity)) continue;
        const Nominal *head = &entity->head;
        if (head->opaque || (allowed[role].types && !head->held_label &&
            (!(entity_types(head) & allowed[role].types & ~MD_SEM_OTHER) ||
             argument_match(entity,allowed[role]) != ROLE_MATCH))) return false;
    }

    const char *participle = english_participle(node->clause.verb);
    if (!participle) return false;
    /* A bare form shared by the result-state grammar can describe a state
       instead of the source event. */
    for (size_t i = 0; i < sizeof(verb_aspects)/sizeof(*verb_aspects); ++i)
        if (verb_aspects[i].english_state && !strcmp(verb_aspects[i].english_state,participle))
            return false;
    node->clause.passive_voice = true;
    node->clause.passive_participle = participle;
    return true;
}

static bool choose_entry_rendering(Clause *clause) {
    if (!clause->japanese_entry || !clause->verb || !(clause->verb->flags & VB_LINK_BOARDABLE)) return true;
    Clause candidate = *clause;
    candidate.japanese_entry = false;
    if (argument_match(&clause->location,clause_argument(&candidate,2)) == ROLE_MATCH) return true;
    const Verb *selected = NULL;
    for (size_t i = 0; i < sizeof(contextual_verbs)/sizeof(*contextual_verbs); ++i) {
        const Verb *verb = &contextual_verbs[i];
        if (!(verb->flags & (VB_ENTRY_ENCLOSED|VB_ENTRY_MOUNTED))) continue;
        candidate.verb = verb;
        if (argument_match(&clause->location,clause_argument(&candidate,2)) != ROLE_MATCH) continue;
        if (selected) return false;
        selected = verb;
    }
    if (!selected) return false;
    clause->verb = selected;
    return true;
}

static bool resolve_nominal_label(Nominal *nominal, RoleConstraint allowed, bool english,
                                  const Clause *clause, const ReferenceUse *used,bool *provisional) {
    if (provisional) *provisional=false;
    if (!clause->semantic_roles || select_sense(nominal,allowed,english,clause->aspectual,
                                                used->sense_alignment,clause->composite_predicates,
                                                clause->contextual_verb_selection,
                                                used->allow_provisional_nominals && clause->provisional_role_selection,
                                                provisional)) return true;
    if (!used->equivalent_labels || nominal->opaque || nominal->sense || allowed.subtypes) return false;
    uint32_t types;
    const MdSense *label = md_senses_equivalent_label(nominal->candidates,english,allowed.types,allowed.strict,&types);
    if (!label) return false;
    nominal->sense = label;
    nominal->sense_established = false;
    nominal->sense_types = types;
    return true;
}

static bool resolve_predicative_sense(Clause *c, bool english) {
    const PredicativeSense *sense = c->predicative_sense;
    if (!sense) return true;
    unsigned types = entity_types(&c->subject.head);
    if (!types || (types & MD_SEM_OTHER)) return false;
    if (types & MD_SEM_LOCATION) types &= ~MD_SEM_ORGANIZATION;
    if (!english) return !(types & ~sense->japanese_subjects);
    const PredicativeSense *selected = NULL;
    for (size_t i = 0; i < sizeof(predicative_senses)/sizeof(*predicative_senses); ++i) {
        const PredicativeSense *candidate = &predicative_senses[i];
        if (strcmp(sense->surface.en,candidate->surface.en) || (types & ~candidate->english_subjects)) continue;
        if (selected) return false;
        selected = candidate;
    }
    if (!selected) return false;
    c->predicative_sense = selected;
    c->quality = &selected->surface;
    return true;
}

static bool term_role_evidence(const Nominal *nominal, RoleConstraint allowed) {
    /* Rendering a refined argument may depend on which specific sense it has. */
    if (allowed.subtypes) return false;
    unsigned types = allowed.types & ~MD_SEM_OTHER;
    for (size_t i = 0; i < nominal->candidates.count; ++i) {
        const MdSense *reading = &nominal->candidates.items[i];
        if (reading_match(reading,allowed) != ROLE_MATCH) continue;
        if (reading->types & types) return true;
        unsigned lexical = md_senses_role_types(reading) & ~MD_SEM_OTHER;
        unsigned taxonomic = md_senses_alignment_role_types(reading) & ~MD_SEM_OTHER;
        if (!types && (lexical | taxonomic)) return true;
        /* The coarse WordNet animal class also includes animal body parts. */
        if (((lexical & ~MD_SEM_ANIMAL) | taxonomic) & types) return true;
    }
    return false;
}

static MdLanguageTermRole term_role(const Clause *c, size_t index) {
    unsigned role = clause_entity_role(c,index);
    if (role == ARG_SUBJECT) return MD_LANGUAGE_TERM_SUBJECT;
    if (role == ARG_DIRECT) return MD_LANGUAGE_TERM_OBJECT;
    if (role == ARG_TOPIC) return MD_LANGUAGE_TERM_TOPIC;
    if (role == ARG_INTERLOCUTOR) return MD_LANGUAGE_TERM_INTERLOCUTOR;
    if (role == ARG_SOURCE) return MD_LANGUAGE_TERM_SOURCE;
    if (index >= 4u) return MD_LANGUAGE_TERM_ATTACHMENT;
    if (role == ARG_SITE) return MD_LANGUAGE_TERM_SITE;
    if (c->place || (c->verbal_kind == VERBAL_DURATIVE_STATE && linked_place(c,role)))
        return MD_LANGUAGE_TERM_LOCATION;
    return role == ARG_RECIPIENT ? MD_LANGUAGE_TERM_RECIPIENT : MD_LANGUAGE_TERM_DESTINATION;
}

static bool record_nominal_term(Nominal *nominal, RoleConstraint allowed, MdLanguageTermRole role,
                                Slice clause, ReferenceUse *used,bool hold) {
    MdLanguagePiece *piece = used->partial_nominals;
    Slice raw = nominal->surface;
    /* A held source term carries its parsed slot, not an adopted semantic type. */
    if (!piece || piece->term_count == MD_LANGUAGE_TERM_LIMIT ||
        nominal->pronoun || nominal->ambiguous_reference || !raw.bytes ||
        nominal->expressed_determiner == DET_THIS || nominal->expressed_determiner == DET_THAT ||
        third_person_reference(nominal->possessor) ||
        raw.text < clause.text || raw.text+raw.bytes > clause.text+clause.bytes ||
        (!hold && !nominal->opaque && !term_role_evidence(nominal,allowed))) return false;
    size_t begin = used->sentence_begin + (size_t)(raw.text-used->sentence_text);
    MdLanguageTerm term = {{begin,begin+raw.bytes},role,
                           hold ? MD_LANGUAGE_TERM_UNTRANSLATED : MD_LANGUAGE_TERM_SENSE_UNRESOLVED};
    size_t at = piece->term_count++;
    while (at && piece->terms[at-1u].source.begin > begin) {
        piece->terms[at] = piece->terms[at-1u];
        --at;
    }
    piece->terms[at] = term;
    nominal->held_label = hold;
    nominal->unresolved_term = true;
    return true;
}

static bool resolve_clause(Sentence *sentence, size_t index, const Discourse *discourse,
                           bool source_english, bool factual, ReferenceUse *used);

static bool resolve_opaque_translation_candidates(Sentence *sentence, size_t index,
                                                   const Discourse *discourse,
                                                   bool source_english, bool factual,
                                                   ReferenceUse *used, bool *ambiguous_out) {
    if (ambiguous_out) *ambiguous_out=false;
    if (!sentence || index>=sentence->count || !used || !used->partial_nominals) return false;
    MdLanguagePiece *original_piece=used->partial_nominals;
    const Clause *source=&sentence->nodes[index].clause;
    size_t count=0u;
    const Verb *inventory=clause_verbs(source,&count);
    Sentence *trial_sentence=malloc(sizeof *trial_sentence);
    MdLanguagePiece *trial_piece=malloc(sizeof *trial_piece);
    MdLanguagePiece *winner_piece=malloc(sizeof *winner_piece);
    if (!trial_sentence || !trial_piece || !winner_piece) {
        free(trial_sentence);
        free(trial_piece);
        free(winner_piece);
        return false;
    }

    Clause winner={0};
    ClauseChoice choice={0};
    ReferenceUse winner_used={0};
    for (size_t i=0;i<count;++i) {
        const Verb *verb=&inventory[i];
        if (!verb_available(source,verb,source->source_english) ||
            !opaque_verb_matches(source,verb)) continue;
        Clause candidate={0};
        if (!opaque_candidate_clause(source,verb,true,used->translation_target_english,&candidate)) continue;

        *trial_sentence=*sentence;
        trial_sentence->nodes[index].clause=candidate;
        *trial_piece=*original_piece;
        ReferenceUse trial_used=*used;
        trial_used.partial_nominals=trial_piece;
        bool translation=trial_used.opaque_translation;
        trial_used.opaque_translation=false;
        bool candidate_resolved=resolve_clause(trial_sentence,index,discourse,source_english,factual,&trial_used);
        trial_used.opaque_translation=translation;
        if (!candidate_resolved)
            continue;

        Clause resolved_clause=trial_sentence->nodes[index].clause;
        if (clause_choice_consider(&choice,&resolved_clause)) {
            winner_used=trial_used;
            *winner_piece=*trial_piece;
        }
    }

    if (clause_choice_result(&choice,&winner)) {
        sentence->nodes[index].clause=winner;
        *used=winner_used;
        *original_piece=*winner_piece;
        used->partial_nominals=original_piece;
        free(trial_sentence);
        free(trial_piece);
        free(winner_piece);
        return true;
    }
    if (ambiguous_out) *ambiguous_out=choice.ambiguous;
    free(trial_sentence);
    free(trial_piece);
    free(winner_piece);
    return false;
}

static bool hold_nominal_label(Nominal *nominal, RoleConstraint allowed, MdLanguageTermRole role,
                               Slice clause, ReferenceUse *used) {
    return record_nominal_term(nominal,allowed,role,clause,used,true);
}

static bool result_subject_proved(const Clause *clause, bool preserve_unresolved_surface) {
    if (clause->verbal_kind != VERBAL_RESULT_STATE) return true;
    const Entity *subject = &clause->subject;
    const Nominal *head = &subject->head;
    if (preserve_unresolved_surface && entity_surface_only(subject)) return true;
    unsigned char initial = head->surface.bytes ? (unsigned char)head->surface.text[0] : 0u;
    /* A bare capitalized dictionary candidate can still denote a proper name. */
    if (!head->noun && head->candidates.count && head->expressed_determiner == DET_NONE &&
        !head->possessor && subject->relation == NOMINAL_SIMPLE && !head->antecedent_identity &&
        initial >= 'A' && initial <= 'Z') return false;
    unsigned types = entity_types(head);
    RoleConstraint allowed = clause_argument(clause,0);
    return types && !(types & ~allowed.types) && argument_match(subject,allowed) == ROLE_MATCH;
}

static bool resolve_clause(Sentence *sentence, size_t index, const Discourse *discourse,
                           bool source_english, bool factual, ReferenceUse *used) {
    SentenceNode *node = &sentence->nodes[index];
    Clause *c = &node->clause;
    if (used && used->opaque_translation && node->opaque &&
        c->source_english!=used->translation_target_english &&
        c->lexical_verb_surface.bytes) {
        bool ambiguous=false;
        if (resolve_opaque_translation_candidates(sentence,index,discourse,source_english,factual,
                                                   used,&ambiguous)) return true;
        if (ambiguous) return false;
    }
    if (c->locative_references) {
        c->stated_location = place_argument(c,2) && present(&c->location) && !c->location.head.pronoun;
        c->stated_site = present(&c->site) && !c->site.head.pronoun;
    }
    if (node->tense_basis.bytes) {
        size_t begin = used->sentence_begin + (size_t)(node->tense_basis.text-used->sentence_text);
        include_reference(&used->tense_basis,(MdChatSpan){begin,begin+node->tense_basis.bytes});
    }
    Entity *roles[4u+CLAUSE_ARGUMENT_LIMIT] = {0};
    RoleConstraint allowed[4u+CLAUSE_ARGUMENT_LIMIT];
    size_t role_count = clause_role_bindings(c,roles,allowed);
    const Entity *subject = roles[0];
    for (size_t role = 0; role < role_count; ++role) {
        Entity *entity = roles[role];
        if (role == 0u && c->passive_voice && !present(entity)) continue;
        const size_t nominal_count = entity_nominal_count(entity);
        for (size_t term = nominal_count; term-- > 1u;) {
            Entity anchor = entity_suffix(entity,term);
            RoleConstraint association = {0};
            bool known = resolve_nominal_label(&anchor.head,association,source_english,c,used,NULL);
            if (!ground_description(&anchor,discourse,source_english,association,known,used) &&
                !hold_nominal_label(&anchor.head,association,MD_LANGUAGE_TERM_ATTACHMENT,node->raw,used))
                return false;
            entity_replace_suffix(entity,term,&anchor);
        }
        bool provisional=false;
        bool selected = resolve_nominal_label(&entity->head,allowed[role],source_english,c,used,&provisional);
        if (provisional) {
            if (!record_nominal_term(&entity->head,allowed[role],term_role(c,role),node->raw,used,false))
                return false;
        } else if (used->grounded) {
            if (!ground_description(entity,discourse,source_english,allowed[role],selected,used) &&
                !hold_nominal_label(&entity->head,allowed[role],term_role(c,role),node->raw,used))
                return false;
        } else if (!selected) {
            const Referent *known = stated_referent(entity,discourse,source_english,allowed[role],
                                                     clause_entity_role(c,role));
            if (!known) return false;
            entity->head.sense = known->entity.head.sense;
            entity->head.sense_established = true;
            entity->head.sense_types = known->entity.head.sense_types;
            entity->head.discourse_identity = known->entity.head.discourse_identity;
            use_reference(used,known->source);
        }
        const Pronoun *pronoun = entity->head.pronoun;
        if (entity->head.anaphoric_surface || !third_person_reference(pronoun)) continue;
        if (discourse && discourse->saturated) return false;
        if (!discourse || !discourse->count) {
            if (pronoun == &pronouns[P_IT] || argument_match(entity,allowed[role]) != ROLE_MATCH) return false;
            continue;
        }
        const Entity *exclude = role ? subject : NULL;
        const Referent *antecedent = compatible_referent(discourse,entity,exclude,allowed[role],
                                                        clause_entity_role(c,role));
        if (!antecedent || competing_clause(sentence,index,entity,exclude,&antecedent->entity,
                                           allowed[role],reference_identity(used)))
            return false;
        bind_referent(entity,antecedent,used);
        /* Personal pronouns carry perspective and gender in the source.
           Realize an inanimate reference as its identified noun instead. */
        entity->head.anaphoric_surface = referent_kind(&antecedent->entity) != REFERENT_THING ?
                                    pronoun : NULL;
        if (!role) subject = &antecedent->entity;
    }
    if (!bind_place_reference(sentence,index,c,discourse,used)) return false;
    if (c->semantic_roles && !bind_omissions(c,roles,allowed,discourse,used) &&
        !(used->unexpressed_agent && !source_english && factual &&
          choose_unexpressed_agent(node,roles,allowed,discourse)))
        return false;
    if (!result_subject_proved(c,used->partial_nominals!=NULL)) return false;
    if (c->place) {
        unsigned types = entity_types(&c->subject.head);
        if (types & MD_SEM_LOCATION) types &= ~MD_SEM_ORGANIZATION;
        unsigned placement = types && !(types & ~POSITION_ANIMATE) ? POSITION_ANIMATE :
                             types && !(types & ~POSITION_PHYSICAL) ? POSITION_PHYSICAL : 0u;
        if (!(placement & c->placement_subject_types)) return false;
        c->placement_subject_types = placement;
    }
    return resolve_predicative_sense(c,source_english) && choose_entry_rendering(c);
}

static void remember_branch_history(Discourse *discourse, const Sentence *sentence, size_t index,
                                   const SentenceNode *focus, const ReferenceUse *used) {
    const SentenceNode *node = &sentence->nodes[index];
    if (node->join != JOIN_NONE) {
        remember_branch_history(discourse,sentence,node->first,focus,used);
        remember_branch_history(discourse,sentence,node->second,focus,used);
        return;
    }
    if (node==focus) return;
    size_t begin = used->sentence_begin + (size_t)(node->source.text-used->sentence_text);
    discourse->source = (MdChatSpan){begin,begin+node->source.bytes};
    remember_clause(discourse,&node->clause,false);
}

static void remember_branch(Discourse *discourse, const Sentence *sentence, size_t index,
                            const ReferenceUse *used) {
    const SentenceNode *focus=latest_clause_in_branch(sentence,index);
    size_t begin=used->sentence_begin+(size_t)(focus->source.text-used->sentence_text);
    discourse->source=(MdChatSpan){begin,begin+focus->source.bytes};
    remember_clause(discourse,&focus->clause,true);
    remember_branch_history(discourse,sentence,index,focus,used);
    discourse->source=(MdChatSpan){begin,begin+focus->source.bytes};
    remember_clause(discourse,&focus->clause,true);
}

static bool resolve_tree(Sentence *sentence, size_t index, const Discourse *discourse,
                         bool english, bool flow, ReferenceUse *used);

static bool resolve_after_assertion(Sentence *sentence, size_t preceding, size_t following,
                                    const Discourse *discourse, bool english, ReferenceUse *used) {
    Discourse context = {0};
    if (discourse) context = *discourse;
    context.english = english;
    context.identity = reference_identity(used);
    for (size_t i = 0; i < context.count; ++i) {
        context.items[i].roles = 0u;
        context.items[i].focus_roles = 0u;
        context.items[i].subject = false;
    }
    remember_branch(&context,sentence,preceding,used);
    return resolve_tree(sentence,following,&context,english,true,used);
}

static bool resolve_tree(Sentence *sentence, size_t index, const Discourse *discourse,
                         bool english, bool flow, ReferenceUse *used) {
    const SentenceNode *node = &sentence->nodes[index];
    if (node->join == JOIN_NONE) return resolve_clause(sentence,index,discourse,english,flow,used);
    flow = flow && factual_relation(sentence,node);
    if (!flow)
        return resolve_tree(sentence,node->first,discourse,english,false,used) &&
               resolve_tree(sentence,node->second,discourse,english,false,used);
    /* The tree stores a qualifier first. References follow source order. */
    bool qualifier_first = sentence->nodes[node->first].source.text <
                           sentence->nodes[node->second].source.text;
    size_t preceding = qualifier_first ? node->first : node->second;
    size_t following = qualifier_first ? node->second : node->first;
    size_t held_before = used->partial_nominals ? used->partial_nominals->term_count : 0u;
    if (!resolve_tree(sentence,preceding,discourse,english,true,used)) return false;
    if (!asserted_branch(sentence,preceding) ||
        (used->partial_nominals && used->partial_nominals->term_count != held_before))
        return resolve_tree(sentence,following,discourse,english,true,used);
    return resolve_after_assertion(sentence,preceding,following,discourse,english,used);
}

static bool resolve_discourse(Sentence *sentence, const Discourse *discourse, bool source_english,
                              ReferenceUse *used) {
    if (used->scoped) return resolve_tree(sentence,0,discourse,source_english,true,used);
    for (size_t i = 0; i < sentence->count; ++i)
        if (sentence->nodes[i].join == JOIN_NONE &&
            !resolve_clause(sentence,i,discourse,source_english,false,used)) return false;
    return true;
}

static bool parse_topic_continuation(Slice source, const MdLanguageOptions *options,
                                     bool english, const Entity *topic, bool replace_existing,
                                     ReferenceUse *used, Sentence *sentence) {
    Clause shared = {.subject=*topic};
    if (english) {
        sentence->count = 0;
        bool parsed=parse_sentence(source,true,options,JOIN_NONE,&shared,false,0,false,NULL,sentence);
        bool valid=parsed && sentence->count==1u && sentence->nodes[0].join==JOIN_NONE &&
                   sentence->nodes[0].mood==STATEMENT &&
                   same_referent(&sentence->nodes[0].clause.subject,topic,reference_identity(used));
        for (size_t i=0;i<sizeof sentence->nodes/sizeof *sentence->nodes;++i)
            sentence->nodes[i].clause.discourse_context=NULL;
        return valid;
    }

    Clause clause;
    if (!parse_japanese(source,options,JOIN_NONE,&shared,&clause) ||
        !same_referent(&clause.subject,topic,reference_identity(used))) return false;
    clause.discourse_context=NULL;
    if (replace_existing) {
        sentence->nodes[0].clause = clause;
        sentence->nodes[0].mood = clause.mood;
    } else {
        sentence->nodes[0] = (SentenceNode){.source=source,.raw=source,.clause=clause,.mood=clause.mood};
        sentence->count = 1u;
    }
    return true;
}

static bool parse_document_sentence(Slice source, const MdLanguageOptions *options,
                                    const Discourse *discourse, bool opaque_scope,
                                    bool *english, ReferenceUse *used, Sentence *sentence) {
    if (!options) return false;
    if (used) {
        used->opaque_translation=opaque_scope;
        used->translation_target_english=options->english;
    }
    bool parsed = parse_bilingual_in_context(source,options,discourse,opaque_scope,english,sentence);
    size_t marker = 0;
    Slice trimmed = trim(source);
    int source_hint = md_language_locale_hint(trimmed.text,trimmed.bytes);
    bool source_english = source_hint >= 0 ? source_hint != 0 :
                          discourse ? discourse->english : options->english;
    Slice parse_source = source;
    Join leading = sentence_initial_join(source,source_english,options,&marker);
    MdLanguageLink link = independent_link(leading);
    if (link != MD_LANGUAGE_LINK_NONE)
        parse_source = after_sentence_initial_join(source,marker,source_english);
    const Entity *topic = options->discourse && discourse && discourse->count ?
                          previous_topic(discourse,options->contextual_omissions) : NULL;
    bool has_discourse = options->discourse && discourse && discourse->count;
    if (!parsed && has_discourse) {
        if (link != MD_LANGUAGE_LINK_NONE) {
            bool trial_english = false;
            sentence->count = 0;
            if (parse_bilingual_in_context(parse_source,options,discourse,opaque_scope,&trial_english,sentence) &&
                trial_english == source_english) {
                *english = trial_english;
                used->transition = slice(source.text,marker);
                used->transition_link = link;
                use_reference(used,discourse->source);
                parsed = true;
            } else sentence->count = 0;
        }
    }
    bool japanese_subject_missing = has_discourse && !source_english &&
        (!parsed || (sentence->count == 1u && sentence->nodes[0].join == JOIN_NONE &&
                     !present(&sentence->nodes[0].clause.subject)));
    bool english_subject_missing = has_discourse && source_english && !parsed;
    bool continuation_allowed = !source_english || leading == JOIN_AND || leading == JOIN_BUT ||
        (has_discourse && options->cross_sentence_role_resolution) ||
        (has_discourse && options->temporal_evidence && discourse->sequence_event &&
         (leading == JOIN_THEN || leading == JOIN_NONE));
    bool parse_with_topic = !options->common_role_resolution || source_english || !parsed;
    if (topic && continuation_allowed && parse_with_topic &&
        (japanese_subject_missing || english_subject_missing)) {
        bool inherited = parse_topic_continuation(parse_source,options,source_english,topic,
                                                   japanese_subject_missing && parsed,used,sentence);
        if (inherited && source_english && leading == JOIN_THEN) {
            SentenceNode *next = &sentence->nodes[0];
            inherited = discourse->event_tense == PAST ?
                (next->clause.tense == PAST || next->clause.ambiguous_tense) &&
                    ordered_intervals(discourse->event_time,next->clause.time) :
                simple_asserted_event(next,PRESENT);
            if (inherited && discourse->event_tense == PAST &&
                inherit_sequence_tense(next,(Slice){0}))
                include_reference(&used->tense_basis,discourse->source);
        }
        if (inherited) {
            bool bind_through_common_roles = options->common_role_resolution &&
                (!source_english || options->cross_sentence_role_resolution);
            if (bind_through_common_roles) {
                sentence->nodes[0].clause.subject = (Entity){0};
            } else if (!source_english) {
                sentence->nodes[0].clause.subject.head.anaphoric_surface =
                    topic->head.anaphoric_surface ? topic->head.anaphoric_surface : topic->head.pronoun;
            }
            *english = source_english;
            used->subject_inherited = !bind_through_common_roles || options->cross_sentence_role_resolution;
            if (link != MD_LANGUAGE_LINK_NONE && used->transition_link == MD_LANGUAGE_LINK_NONE) {
                used->transition = slice(source.text,marker);
                used->transition_link = link;
            }
            use_reference(used,discourse->source);
            parsed = true;
        } else if (english_subject_missing) sentence->count = 0;
    }
    if (!parsed) return false;
    if (opaque_scope && has_discourse && topic) {
        SentenceNode *first=NULL;
        for (size_t i=0;i<sentence->count;++i)
            if (sentence->nodes[i].join==JOIN_NONE &&
                (!first || sentence->nodes[i].source.text<first->source.text))
                first=&sentence->nodes[i];
        if (first && first->opaque && first->mood==STATEMENT &&
            !present(&first->clause.subject)) {
            first->clause.subject=*topic;
            used->subject_inherited=true;
            use_reference(used,discourse->source);
        }
    }
    const Discourse *context = options->discourse ? discourse : NULL;
    bool omitted_japanese_subject = options->common_role_resolution && !*english && sentence->count == 1u &&
        sentence->nodes[0].join == JOIN_NONE && !present(&sentence->nodes[0].clause.subject);
    if (!resolve_discourse(sentence,context,*english,used)) return false;
    if (omitted_japanese_subject && present(&sentence->nodes[0].clause.subject))
        used->subject_inherited = true;
    return true;
}

static bool opaque_translation_scope(MdLanguageOperation operation, Slice source,
                                     const MdLanguageOptions *options,
                                     const Discourse *discourse) {
    if (operation!=MD_LANGUAGE_TRANSLATE || !options || options->keep_source_language) return false;
    Slice trimmed=trim(source);
    int hint=md_language_locale_hint(trimmed.text,trimmed.bytes);
    bool source_english=hint>=0 ? hint!=0 : discourse ? discourse->english : options->english;
    return source_english!=options->english;
}

static void restore_inherited_subject(Sentence *sentence, const ReferenceUse *used, const Entity *topic) {
    if (!sentence || sentence->count != 1u || sentence->nodes[0].join != JOIN_NONE ||
        !used || !used->subject_inherited || !topic || !present(topic) ||
        present(&sentence->nodes[0].clause.subject)) return;
    sentence->nodes[0].clause.subject = *topic;
}

static bool record_opaque_predicate_terms(const Sentence *sentence, Slice source,
                                          size_t source_begin, MdLanguagePiece *piece) {
    if (!sentence || !source.text || !piece) return false;
    for (size_t i=0;i<sentence->count;++i) {
        const SentenceNode *node=&sentence->nodes[i];
        if (node->join!=JOIN_NONE || !node->opaque) continue;
        Slice predicate=node->clause.opaque_predicate;
        if (!predicate.bytes || !predicate.text || predicate.text<source.text ||
            piece->term_count==MD_LANGUAGE_TERM_LIMIT) return false;
        size_t offset=(size_t)(predicate.text-source.text);
        if (offset>source.bytes || predicate.bytes>source.bytes-offset) return false;
        MdLanguageTerm term={.source={source_begin+offset,source_begin+offset+predicate.bytes},
                             .role=MD_LANGUAGE_TERM_PREDICATE,
                             .state=MD_LANGUAGE_TERM_UNTRANSLATED};
        size_t at=piece->term_count++;
        while (at && piece->terms[at-1u].source.begin>term.source.begin) {
            piece->terms[at]=piece->terms[at-1u];
            --at;
        }
        piece->terms[at]=term;
    }
    return true;
}

static bool parse_partial_nominals(MdLanguageOperation operation, Slice source,
                                   const MdLanguageOptions *options, const Discourse *discourse,
                                   bool *english, ReferenceUse *used, Sentence *sentence, MdLanguagePiece *piece) {
    if ((operation != MD_LANGUAGE_TRANSLATE && operation != MD_LANGUAGE_REWRITE) ||
        !options->partial_nominals || !options->grounded_references ||
        options->opaque_nouns || options->draft_literal) return false;
    ReferenceUse partial = reference_use(source,piece->source.begin,options,true,piece);
    MdLanguageOptions partial_options=*options;
    partial_options.opaque_nouns=true;
    bool opaque_scope=opaque_translation_scope(operation,source,options,discourse);
    if (!parse_document_sentence(source,&partial_options,discourse,opaque_scope,
                                 english,&partial,sentence) ||
        !record_opaque_predicate_terms(sentence,source,piece->source.begin,piece)) {
        piece->term_count=0;
        *sentence=(Sentence){0};
        return false;
    }
    if ((operation == MD_LANGUAGE_TRANSLATE &&
         (options->keep_source_language || *english == options->english)) ||
        (operation == MD_LANGUAGE_REWRITE && !options->keep_source_language &&
         *english != options->english) || !piece->term_count ||
        !sentence_number_supported(sentence,options->keep_source_language ? *english : options->english)) {
        piece->term_count = 0;
        *sentence=(Sentence){0};
        return false;
    }
    *used = partial;
    return true;
}

static bool parse_label(Slice label, bool *has_name) {
    label = trim(label);
    if (!label.bytes) return false;
    for (size_t i = 1; i < TIME_RECENTLY; ++i)
        if (folded(label,times[i].en) || exact(label,times[i].ja)) return true;
    const Clause grammar = {.extended=true,.contextual=true};
    Entity entity;
    Slice tokens[MAX_TOKENS];
    size_t n = english_tokens(label,tokens);
    for (unsigned form = 0; form < 2; ++form) {
        size_t cursor = 0;
        if ((entity_prefix(tokens,n,&cursor,form != 0,&grammar,&entity) && cursor == n) ||
            japanese_entity(label,form != 0,false,&grammar,&entity)) {
            *has_name = entity_has_proper_name(&entity);
            return true;
        }
    }
    return false;
}

/* A definite or indefinite lowercase noun phrase can be checked from the
   frozen common-noun dictionary. Unknown spellings or missing alternatives
   do not establish the absence of a restricted name. */
static bool confirmed_common_label(Slice text) {
    for (size_t i = 0; i < text.bytes; ++i) {
        unsigned char c = (unsigned char)text.text[i];
        if (!(c >= 'a' && c <= 'z') && c != ' ' && c != '-') return false;
    }
    Slice tokens[MAX_TOKENS];
    size_t n = english_tokens(text,tokens), cursor = 0;
    Clause grammar = {.extended=true,.contextual=true,.semantic_roles=true,.noun_morphology=true};
    Entity entity;
    if (n < 2 || (!folded(tokens[0],"the") && !folded(tokens[0],"a") && !folded(tokens[0],"an")) ||
        !entity_prefix(tokens,n,&cursor,false,&grammar,&entity) || cursor != n ||
        entity_has_proper_name(&entity) || !entity.head.candidates.count || entity.head.candidates.incomplete) return false;
    for (size_t i = 0; i < entity.head.candidates.count; ++i) {
        const MdSense *reading = &entity.head.candidates.items[i];
        if (!(reading->types & ~MD_SEM_OTHER) || (reading->types & MD_SEM_OTHER)) return false;
    }
    return true;
}

bool md_language_check_names(const char *field, size_t bytes, bool message, bool grounded_labels, bool *has_name) {
    if (!has_name) return false;
    *has_name = false;
    if (!field || !bytes || bytes > MD_TEXT_LIMIT || !safe_source(field,bytes) ||
        !md_utf8_valid(field,bytes)) return false;
    if (!message) return parse_label(slice(field,bytes),has_name) ||
                         (grounded_labels && confirmed_common_label(slice(field,bytes)));
    MdChatResult source;
    if (md_chat_select(MD_CHAT_EXTRACT,field,bytes,0,bytes,NULL,0,MD_LANGUAGE_PIECE_LIMIT,&source)
        != MD_CHAT_FOUND || source.more) return false;
    const MdLanguageOptions grammar = {.extended=true,.contextual=true};
    bool complete = true;
    for (size_t i = 0; i < source.count; ++i) {
        MdChatSpan span = source.spans[i];
        Sentence sentence;
        bool english;
        if (parse_bilingual_sentence(slice(field+span.begin,span.end-span.begin),&grammar,
                                     false,&english,&sentence)) {
            *has_name = *has_name || sentence_has_proper_name(&sentence);
        } else {
            complete = false;
        }
    }
    return complete;
}

static int language_hint(Slice s) {
    const unsigned char *text = (const unsigned char *)s.text;
    bool latin = false;
    for (size_t i = 0; i < s.bytes;) {
        uint32_t ch = text[i++];
        if (ch >= 0x80u) {
            unsigned width = ch < 0xe0u ? 2u : ch < 0xf0u ? 3u : 4u;
            ch &= 0x7fu >> width;
            for (unsigned part = 1; part < width; ++part) ch = (ch<<6)|(text[i++]&0x3fu);
        }
        if ((ch >= 0x3041u && ch <= 0x30ffu) || (ch >= 0x3400u && ch <= 0x9fffu) ||
            (ch >= 0x20000u && ch <= 0x323afu)) return 0;
        if ((fold(ch) >= 'a' && fold(ch) <= 'z') ||
            (ch >= 0xc0u && ch <= 0x24fu && ch != 0xd7u && ch != 0xf7u)) latin = true;
    }
    return latin ? 1 : -1;
}

int md_language_locale_hint(const char *field, size_t bytes) {
    if (!field || !bytes || bytes > MD_TEXT_LIMIT || !safe_source(field,bytes) ||
        !md_utf8_valid(field,bytes)) return -1;
    return language_hint(slice(field,bytes));
}

bool md_language_greeting(const char *source,size_t bytes,MdLanguageGreeting *greeting,
                          bool *source_english) {
    static const struct { const char *surface; MdLanguageGreeting kind; bool english; } forms[]={
        {"hello",MD_LANGUAGE_GREETING_NEUTRAL,true},{"hi",MD_LANGUAGE_GREETING_NEUTRAL,true},
        {"hey",MD_LANGUAGE_GREETING_NEUTRAL,true},{"good morning",MD_LANGUAGE_GREETING_MORNING,true},
        {"good afternoon",MD_LANGUAGE_GREETING_AFTERNOON,true},{"good evening",MD_LANGUAGE_GREETING_EVENING,true},
        {"こんにちは",MD_LANGUAGE_GREETING_NEUTRAL,false},{"やあ",MD_LANGUAGE_GREETING_NEUTRAL,false},
        {"おはよう",MD_LANGUAGE_GREETING_MORNING,false},{"おはようございます",MD_LANGUAGE_GREETING_MORNING,false},
        {"こんばんは",MD_LANGUAGE_GREETING_EVENING,false}
    };
    if (!source || !bytes || bytes>MD_TEXT_LIMIT || !greeting || !source_english ||
        !safe_source(source,bytes) || !md_utf8_valid(source,bytes)) return false;
    Slice text=trim(slice(source,bytes));
    static const char *const punctuation[]={".","!","?","。","！","？"};
    bool trimmed=true;
    while (text.bytes && trimmed) {
        trimmed=false;
        for (size_t i=0;i<sizeof(punctuation)/sizeof(*punctuation);++i) {
            size_t n=strlen(punctuation[i]);
            if (text.bytes>=n && !memcmp(text.text+text.bytes-n,punctuation[i],n)) {
                text=trim(slice(text.text,text.bytes-n)); trimmed=true; break;
            }
        }
    }
    for (size_t i=0;i<sizeof(forms)/sizeof(*forms);++i) {
        if (!(forms[i].english ? folded(text,forms[i].surface) : exact(text,forms[i].surface))) continue;
        *greeting=forms[i].kind; *source_english=forms[i].english; return true;
    }
    return false;
}

const char *md_language_greeting_text(MdLanguageGreeting greeting,bool english) {
    static const char *const japanese[]={"こんにちは。","おはようございます。","こんにちは。","こんばんは。"};
    static const char *const english_text[]={"Hello.","Good morning.","Good afternoon.","Good evening."};
    if ((unsigned)greeting>MD_LANGUAGE_GREETING_EVENING) return NULL;
    return english ? english_text[greeting] : japanese[greeting];
}

static void header_line(MdWriter *w, const char *label, const char *data, bool concise) {
    if (!data) return;
    if (w->len && concise) md_write(w," / ");
    md_write(w,label);
    md_write(w,data);
    if (!concise) md_write(w,"\n");
}

static void draft_heading(MdWriter *w, const MdLanguageOptions *o) {
    header_line(w,o->english ? "To " : "宛先 ",o->audience,o->concise);
    header_line(w,o->english ? "Subject " : "件名 ",o->purpose,o->concise);
    const char *deadline = o->deadline;
    if (deadline && o->deadline_kind) {
        for (size_t i = 1; i < sizeof(times)/sizeof(*times); ++i)
            if (!strcmp(o->deadline_kind,times[i].en)) {
                deadline = o->english ? times[i].en : times[i].ja;
                break;
            }
    }
    header_line(w,o->english ? "Due " : "期限 ",deadline,o->concise);
    if (w->len) md_write(w,o->concise ? "\n\n" : "\n");
}

/* Conservative editorial changes only touch spacing outside quotations.
   Punctuation, spellings, and content of the evidence remain available. */
static void polish_space(MdWriter *w, Slice s) {
    static const char *const open[] = {"\"","“","「","『"};
    static const char *const close[] = {"\"","”","」","』"};
    const char *expected[16];
    size_t depth = 0;
    bool pending = false;
    for (size_t at = 0; at < s.bytes && w->ok;) {
        Slice rest = slice(s.text+at,s.bytes-at);
        size_t width = 1;
        if (depth && consume_prefix(&rest,expected[depth-1])) {
            width = strlen(expected[--depth]);
        } else {
            for (size_t i = 0; i < sizeof(open)/sizeof(*open); ++i) {
                if (!consume_prefix(&rest,open[i])) continue;
                if (depth == sizeof(expected)/sizeof(*expected)) {
                    write_slice(w,slice(s.text+at,s.bytes-at));
                    return;
                }
                expected[depth++] = close[i];
                width = strlen(open[i]);
                break;
            }
        }
        unsigned char ch = (unsigned char)s.text[at];
        if (!depth && blank(ch)) {
            pending = true;
            ++at;
            continue;
        }
        if (pending && ch != ',' && ch != '.' && ch != '!' && ch != '?' && ch != ';' && w->len)
            md_write(w," ");
        pending = false;
        write_slice(w,slice(s.text+at,width));
        at += width;
    }
}

typedef struct {
    Slice raw, connector;
    MdLanguageLink leading_link;
    Mood mood;
} PartialOperand;

static MdLanguageLink independent_link(Join join) {
    switch (join) {
    case JOIN_AND: return MD_LANGUAGE_LINK_AND;
    case JOIN_BUT: return MD_LANGUAGE_LINK_BUT;
    case JOIN_THEN: return MD_LANGUAGE_LINK_THEN;
    default: return MD_LANGUAGE_LINK_NONE;
    }
}

static MdLanguageLink partial_language_link(Join join, bool disjunctions) {
    if (join == JOIN_OR) return disjunctions ? MD_LANGUAGE_LINK_OR : MD_LANGUAGE_LINK_NONE;
    return independent_link(join);
}

const char *md_language_link_word(MdLanguageLink link, bool english) {
    switch (link) {
    case MD_LANGUAGE_LINK_AND: return english ? "And" : "そして";
    case MD_LANGUAGE_LINK_BUT: return english ? "But" : "しかし";
    case MD_LANGUAGE_LINK_THEN: return english ? "Then" : "それから";
    case MD_LANGUAGE_LINK_OR: return english ? "Or" : "または";
    default: return NULL;
    }
}

static void write_leading_link(MdWriter *writer, MdLanguageLink link, bool english, bool lowercase) {
    const char *word = md_language_link_word(link,english);
    if (!word) return;
    if (english && lowercase) {
        word = link == MD_LANGUAGE_LINK_AND ? "and" :
               link == MD_LANGUAGE_LINK_BUT ? "but" :
               link == MD_LANGUAGE_LINK_THEN ? "then" : "or";
    }
    md_write(writer,word);
    if (!(english && lowercase)) md_write(writer,english ? " " : "、");
}

static bool separated_operands(const Sentence *sentence, const SentenceNode *node, bool english) {
    const SentenceNode *left = &sentence->nodes[node->first];
    if (!english || node->join == JOIN_BUT || left->grouped || left->join != JOIN_NONE ||
        !left->clause.negative) return true;
    /* Without a marked boundary, the negation may cover both operands. */
    Slice prefix = trim(slice(node->source.text,(size_t)(node->connector.text-node->source.text)));
    return consume_suffix(&prefix,",");
}

static bool collect_operands(const Sentence *sentence, size_t index, Join outer, bool english,
                             Slice connector, MdLanguageLink leading, MdLanguageLink continuation,
                             PartialOperand *parts,
                             size_t *count, size_t capacity) {
    const SentenceNode *node = &sentence->nodes[index];
    if (!node->grouped && node->join == outer) {
        if (!separated_operands(sentence,node,english)) return false;
        return collect_operands(sentence,node->first,outer,english,connector,leading,continuation,parts,count,capacity) &&
               collect_operands(sentence,node->second,outer,english,node->connector,
                                continuation,continuation,parts,count,capacity);
    }
    if (*count == capacity) return false;
    parts[(*count)++] = (PartialOperand){node->raw,connector,leading,node->mood};
    return true;
}

static MdChatSpan absolute_span(const char *source, Slice part) {
    size_t start = (size_t)(part.text-source);
    return (MdChatSpan){start,start+part.bytes};
}

static void advance_document_piece(const MdLanguageOptions *options, Discourse *discourse,
                                  Sentence *sentence, const char *document, MdChatSpan source,
                                  bool english, bool resolved, const Entity *prior_topic,
                                  ReferenceUse *used, MdLanguagePiece *piece) {
    if (!resolved) {
        if (options && options->discourse)
            advance_discourse(discourse,sentence,source,english,reference_identity(used),false,false);
        return;
    }
    restore_inherited_subject(sentence,used,prior_topic);
    if (used->transition.bytes) {
        piece->leading_link=used->transition_link;
        piece->link_source=absolute_span(document,used->transition);
    }
    piece->antecedent=used->previous;
    piece->antecedent_clause=used->clause;
    piece->tense_basis=used->tense_basis;
    if (options && options->discourse)
        advance_discourse(discourse,sentence,source,english,reference_identity(used),true,
                          options->cross_sentence_role_resolution);
}

static bool draft_has_local_time(const Sentence *sentence, size_t index) {
    const SentenceNode *node = &sentence->nodes[index];
    if (node->join == JOIN_NONE) return node->clause.time != TIME_NONE;
    return node->join == JOIN_AND && draft_has_local_time(sentence,node->first) &&
           draft_has_local_time(sentence,node->second);
}

static bool draft_separates_addition(const Sentence *sentence, const SentenceNode *node, bool english) {
    if (node->join != JOIN_AND || node->grouped || !separated_operands(sentence,node,english)) return false;
    const SentenceNode *left = &sentence->nodes[node->first];
    if (left->grouped || left->join != JOIN_NONE || !left->clause.time) return true;
    bool leading = left->clause.fronted_time ||
                   (!english && particle_at(trim(left->source),0,times[left->clause.time].ja));
    /* A fronted time may govern the full coordination. An independent
       realization needs time evidence for the following statements too. */
    return !leading || draft_has_local_time(sentence,node->second);
}

static void write_literal_report(MdWriter *writer, Slice raw, bool english, bool polite, bool introduction) {
    raw = trim(raw);
    bool terminal = consume_suffix(&raw,english ? "." : "。");
    bool exclamation = consume_suffix(&raw,english ? "!" : "！");
    if (!english) {
        write_slice(writer,raw);
        if (!consume_suffix(&raw,"こと")) md_write(writer,"こと");
        md_write(writer,polite ? "をお知らせいたします。" : "をお知らせします。");
        return;
    }
    bool lower = false;
    if (introduction) {
        static const char *const common_initials[] = {"the","a","an","no","this","these","that","those",
                                                     "today","yesterday","tomorrow"};
        size_t end = 0;
        while (end < raw.bytes && raw.text[end] != ',' && !blank((unsigned char)raw.text[end])) ++end;
        Slice word = slice(raw.text,end);
        for (size_t i = 0; i < sizeof(common_initials)/sizeof(*common_initials); ++i)
            lower |= folded(word,common_initials[i]);
    }
    unsigned ch = (unsigned char)raw.text[0];
    if ((introduction && lower && ch >= 'A' && ch <= 'Z') ||
        (!introduction && ch >= 'a' && ch <= 'z')) {
        char first[2] = {(char)(introduction ? fold(ch) : ch-'a'+'A'),'\0'};
        md_write(writer,first);
        ++raw.text;
        --raw.bytes;
    }
    write_slice(writer,raw);
    md_write(writer,exclamation && !terminal ? "!" : ".");
}

static bool draft_body_node(const char *source, const Sentence *sentence, size_t index, bool source_english,
                            const MdLanguageOptions *options, const ReferenceUse *used, bool literal, size_t *extra,
                            MdLanguageResult *out) {
    const SentenceNode *node = &sentence->nodes[index];
    if (*extra && draft_separates_addition(sentence,node,source_english)) {
        --*extra;
        return draft_body_node(source,sentence,node->first,source_english,options,used,literal,extra,out) &&
               draft_body_node(source,sentence,node->second,source_english,options,used,literal,extra,out);
    }
    if (out->count == MD_LANGUAGE_PIECE_LIMIT) return false;
    bool introduction = !out->count && options->english && options->polite;
    MdLanguagePiece *piece = &out->pieces[out->count++];
    piece->source = absolute_span(source,node->raw);
    piece->antecedent = used->previous;
    piece->antecedent_clause = used->clause;
    piece->tense_basis = used->tense_basis;
    if (index == 0 && used->transition.bytes) {
        piece->leading_link = used->transition_link;
        piece->link_source = absolute_span(source,used->transition);
    }
    piece->has_proper_name = !literal && sentence_has_proper_name(sentence);
    MdWriter writer = {piece->text,0,sizeof(piece->text),true};
    if (introduction) md_write(&writer,"Please note that ");
    write_leading_link(&writer,piece->leading_link,options->english,false);
    if (literal) write_literal_report(&writer,node->raw,source_english,options->polite,introduction);
    else write_sentence(&writer,sentence,index,options,JOIN_NONE,
                        !introduction && piece->leading_link==MD_LANGUAGE_LINK_NONE,true,false);
    piece->resolved = writer.ok;
    piece->analysis_complete = writer.ok && !literal;
    return writer.ok;
}

MdLanguageStatus md_language_draft_body(const char *source, size_t bytes, size_t sentences,
                                       const MdLanguageOptions *options, MdLanguageResult *out) {
    if (!out) return MD_LANGUAGE_INVALID;
    *out = (MdLanguageResult){0};
    if (!source || !bytes || bytes > MD_TEXT_LIMIT || !options || options->observations || options->draft_literal ||
        (options->semantic_roles && !options->discourse) ||
        !safe_source(source,bytes)) return MD_LANGUAGE_INVALID;
    if (sentences > MD_LANGUAGE_PIECE_LIMIT) return MD_LANGUAGE_LIMIT;
    MdChatResult passages;
    MdChatStatus selected = md_chat_select(MD_CHAT_EXTRACT,source,bytes,0,bytes,NULL,0,
                                           MD_LANGUAGE_PIECE_LIMIT,&passages);
    if (selected == MD_CHAT_LIMIT || passages.more) return MD_LANGUAGE_LIMIT;
    if (selected == MD_CHAT_INVALID) return MD_LANGUAGE_INVALID;
    if (selected != MD_CHAT_FOUND) return MD_LANGUAGE_UNSUPPORTED;

    MdLanguageResult result = {0};
    Discourse discourse = {0};
    size_t extra = sentences > passages.count ? sentences-passages.count : 0;
    for (size_t i = 0; i < passages.count; ++i) {
        MdChatSpan span = passages.spans[i];
        Slice text = slice(source+span.begin,span.end-span.begin);
        if ((discourse.count || discourse.saturated) &&
            !md_chat_source_gap_clear(source,bytes,discourse.source.end,span.begin))
            reset_discourse(&discourse);
        Sentence sentence;
        bool english;
        ReferenceUse used = {.sentence_text=text.text,.sentence_begin=span.begin,
                             .scoped=options->aspectual,.grounded=options->grounded_references,
                             .sense_alignment=options->sense_alignment,.equivalent_labels=options->equivalent_labels};
        bool literal = false;
        if (!parse_document_sentence(text,options,&discourse,false,&english,&used,&sentence) ||
            sentence.nodes[0].mood != STATEMENT || !sentence_number_supported(&sentence,options->english)) {
            MdLanguageOptions shape = *options;
            shape.draft_literal = shape.opaque_nouns = true;
            sentence.count = 0;
            english = options->english;
            bool proved = english ? parse_sentence(text,true,&shape,JOIN_NONE,NULL,false,0,false,NULL,&sentence) :
                                      parse_japanese_sentence(text,&shape,false,&sentence);
            if (!proved || sentence.nodes[0].mood != STATEMENT) return MD_LANGUAGE_UNSUPPORTED;
            /* Only the authored text is realized. The shape pass cannot
               establish an identity, sense, or antecedent. */
            used = (ReferenceUse){0};
            reset_discourse(&discourse);
            literal = true;
        }
        if (!draft_body_node(source,&sentence,0,english,options,&used,literal,&extra,&result))
            return MD_LANGUAGE_LIMIT;
        if (!literal && options->discourse)
            advance_discourse(&discourse,&sentence,span,english,reference_identity(&used),true,
                              options->cross_sentence_role_resolution);
    }
    if (sentences && (extra || result.count != sentences)) return MD_LANGUAGE_CONSTRAINT;
    *out = result;
    return MD_LANGUAGE_COMPLETE;
}

static bool gerund_lemma(Slice form, const MdLanguageOptions *options, const char **lemma) {
    if (!form.text || !form.bytes || form.bytes >= ENGLISH_VERB_FORM_CAPACITY || !options) return false;
    Clause profile = clause_from_language_options(options);
    size_t count = 0;
    const Verb *inventory = clause_verbs(&profile,&count), *found = NULL;
    for (size_t i = 0; i < count; ++i) {
        if (!verb_available(&profile,&inventory[i],true) || english_multiword_lemma(inventory[i].en)) continue;
        if (!english_form_matches(&inventory[i],form,ENGLISH_FORM_PROGRESSIVE,false)) continue;
        if (found && strcmp(found->en,inventory[i].en)) return false;
        found = &inventory[i];
    }
    if (!found) return false;
    *lemma = found->en;
    return true;
}

static bool normalize_gerund_action(const char *source, size_t bytes,
                                    const MdLanguageOptions *options,
                                    char normalized[MD_TEXT_LIMIT+1u]) {
    if (bytes > MD_TEXT_LIMIT) return false;
    Slice tokens[MAX_TOKENS];
    size_t count = english_tokens(slice(source,bytes),tokens);
    const char *lemma = NULL;
    if (count && gerund_lemma(tokens[0],options,&lemma)) {
        size_t begin = (size_t)(tokens[0].text-source), end = begin+tokens[0].bytes;
        size_t lemma_bytes = strlen(lemma), tail = bytes-end;
        if (lemma_bytes+2u+tail > MD_TEXT_LIMIT) return false;
        normalized[0] = 'I';
        normalized[1] = ' ';
        memcpy(normalized+2u,lemma,lemma_bytes);
        memcpy(normalized+2u+lemma_bytes,source+end,tail);
        normalized[2u+lemma_bytes+tail] = '\0';
        return true;
    }
    memcpy(normalized,source,bytes);
    normalized[bytes] = '\0';
    return true;
}

static bool composition_result_ready(MdLanguageStatus status, const MdLanguageResult *result)
{
    return status == MD_LANGUAGE_COMPLETE && result && result->count == 1u && !result->unresolved &&
           result->pieces[0].resolved && result->pieces[0].analysis_complete;
}

MdLanguageStatus md_language_compose_intent(const char *source, size_t bytes,
                                            const MdLanguageOptions *options,
                                            char out[MD_LANGUAGE_PIECE_CAP]) {
    if (!out) return MD_LANGUAGE_INVALID;
    out[0] = '\0';
    if (!source || !bytes || bytes > MD_TEXT_LIMIT || !options || options->observations ||
        options->draft_literal || (options->semantic_roles && !options->discourse) ||
        !md_utf8_valid(source,bytes) || memchr(source,'\0',bytes) || !safe_source(source,bytes))
        return MD_LANGUAGE_INVALID;

    char normalized[MD_TEXT_LIMIT+1u];
    if (!normalize_gerund_action(source,bytes,options,normalized)) return MD_LANGUAGE_LIMIT;
    MdLanguageOptions presentation = *options;
    presentation.keep_source_language = false;
    size_t length = strlen(normalized);
    MdLanguageResult generated = {0};
    MdLanguageStatus status = md_language_generate(MD_LANGUAGE_TRANSLATE,normalized,length,
                                                    0,length,&presentation,&generated);
    if (!composition_result_ready(status,&generated))
        return status == MD_LANGUAGE_COMPLETE ? MD_LANGUAGE_UNSUPPORTED : status;
    size_t rendered = strlen(generated.pieces[0].text);
    if (!rendered || rendered >= MD_LANGUAGE_PIECE_CAP) return MD_LANGUAGE_LIMIT;
    memcpy(out,generated.pieces[0].text,rendered+1u);
    return MD_LANGUAGE_COMPLETE;
}

static bool conversation_utterance(const char *source, size_t bytes, Slice *input, MdChatSpan *span) {
    if (!source || !bytes || bytes > MD_TEXT_LIMIT || !safe_source(source,bytes)) return false;
    *input = trim(slice(source,bytes));
    if (!input->bytes) return false;
    *span = absolute_span(source,*input);
    return true;
}

typedef struct {
    Slice input;
    MdChatSpan span;
    Sentence sentence;
    bool english;
} ParsedConversationStatement;

typedef struct {
    MdChatSpan source;
    const SentenceNode *node;
    const char *relation_id;
} ContextualConditionScope;

struct MdLanguageContextualQuestion {
    ParsedConversationStatement followup;
    const SentenceNode *asked_node;
    MdLanguageOptions grammar;
    MdLanguageGrammarProfile contextual_profile;
    unsigned contextual_questions, role;
    DialogueWhKind question_kind;
    int followup_locale;
    bool parsed_followup, inherited_predicate;
    bool time_question, reason_question, manner_question, polar_question, utterance_content;
    char *source, *parse_source;
    MdChatSpan condition;
    ContextualConditionScope condition_scopes[MD_LANGUAGE_CONDITION_NODE_LIMIT];
    size_t condition_scope_count;
    bool temporal_condition;
};

static MdLanguageOptions dialogue_grammar(void) {
    return (MdLanguageOptions){
        .extended=true,.contextual=true,.semantic_roles=true,.common_role_resolution=true,
        .cross_sentence_role_resolution=true,.contextual_verb_selection=true,.verb_argument_profiles=true,
        .verb_profile_link_constraints=true,
        .verb_profile_type_refinement=true,
        .contextual_verb_profiles=true,
        .aspectual=true,
        .reader_commas=true,.conditional_inflection=true,.composite_predicates=true,
        .nominal_relations=true,.nominal_relation_chains=true,.noun_morphology=true,
        .temporal_evidence=true,.opaque_nouns=true,
        .mixed_script_nominals=true,.interaction_activity=true,.interaction_modalities=true
    };
}

static bool parse_language_sentence(Slice input, const MdLanguageOptions *grammar,
                                   bool opaque_scope, bool *english, Sentence *sentence) {
    return grammar && english && sentence &&
           parse_bilingual_sentence(input,grammar,opaque_scope,english,sentence) && sentence->count == 1u;
}

static bool parse_conversation_statement(const char *source, size_t bytes,
                                         const MdLanguageOptions *grammar,
                                         ParsedConversationStatement *out) {
    if (!out || !grammar) return false;
    *out = (ParsedConversationStatement){0};
    if (!conversation_utterance(source,bytes,&out->input,&out->span)) return false;
    for (size_t at = 0; at < out->input.bytes; ++at)
        for (size_t i = 0; i < sizeof(language_groups)/sizeof(*language_groups); ++i)
            if (language_groups[i].quote &&
                (particle_at(out->input,at,language_groups[i].open) ||
                 particle_at(out->input,at,language_groups[i].close))) return false;
    return parse_language_sentence(out->input,grammar,false,&out->english,&out->sentence);
}

static MdChatSpan contextual_question_span(const MdLanguageContextualQuestion *parsed,
                                           Slice part,size_t source_bytes) {
    if (!parsed || !parsed->parse_source || !part.text || !part.bytes) return (MdChatSpan){0};
    size_t begin=(size_t)(part.text-parsed->parse_source);
    if (begin>source_bytes || part.bytes>source_bytes-begin) return (MdChatSpan){0};
    return (MdChatSpan){begin,begin+part.bytes};
}

static const char *condition_relation_for_node(const SentenceNode *node)
{
    if (!node) return NULL;
    if (node->condition_form==FORM_TARA || node->condition_form==FORM_BA) return "if";
    return node->join>=JOIN_IF && node->join<=JOIN_WHILE ? join_words[node->join].en : NULL;
}

static bool condition_expression_supported(const Sentence *sentence,size_t index,size_t depth)
{
    if (!sentence || index>=sentence->count || depth>=LANGUAGE_NODE_LIMIT) return false;
    const SentenceNode *node=&sentence->nodes[index];
    if (node->mood!=STATEMENT || node->opaque) return false;
    if (node->join==JOIN_NONE) return true;
    return (node->join==JOIN_AND || node->join==JOIN_OR) &&
           node->first<sentence->count && node->second<sentence->count &&
           node->first!=node->second &&
           condition_expression_supported(sentence,node->first,depth+1u) &&
           condition_expression_supported(sentence,node->second,depth+1u);
}

static const SentenceNode *conversation_question_node(const ParsedConversationStatement *parsed,
                                                      const char *source,
                                                      size_t source_bytes,
                                                      MdChatSpan *condition,
                                                      ContextualConditionScope *conditions,
                                                      size_t *condition_count,
                                                      bool *unsupported_condition)
{
    if (condition) *condition=(MdChatSpan){0};
    if (condition_count) *condition_count=0u;
    if (unsupported_condition) *unsupported_condition=false;
    if (!parsed || !source || !parsed->sentence.count) return NULL;
    size_t index=0u;
    for (size_t depth=0u;depth<LANGUAGE_GROUP_LIMIT;++depth) {
        if (index>=parsed->sentence.count) return NULL;
        const SentenceNode *node=&parsed->sentence.nodes[index];
        if (node->join>=JOIN_IF) {
            if (node->first>=parsed->sentence.count || node->second>=parsed->sentence.count ||
                (condition_count && *condition_count==MD_LANGUAGE_CONDITION_NODE_LIMIT)) {
                if (unsupported_condition) *unsupported_condition=true;
                return NULL;
            }
            const SentenceNode *qualifier=&parsed->sentence.nodes[node->first];
            if (!qualifier->source.text || !qualifier->source.bytes ||
                !condition_expression_supported(&parsed->sentence,node->first,0u)) {
                if (unsupported_condition) *unsupported_condition=true;
                return NULL;
            }
            const char *relation=condition_relation_for_node(node);
            if (!relation) {
                if (unsupported_condition) *unsupported_condition=true;
                return NULL;
            }
            MdChatSpan span=absolute_span(source,qualifier->source);
            if (span.begin>=span.end || span.end>source_bytes) {
                    if (unsupported_condition) *unsupported_condition=true;
                    return NULL;
            }
            size_t count=condition_count ? *condition_count : 0u;
            if (conditions) conditions[count]=(ContextualConditionScope){
                .source=span,.node=qualifier,.relation_id=relation
            };
            if (condition_count) *condition_count=count+1u;
            if (condition) {
                if (!condition->end || span.begin<condition->begin) condition->begin=span.begin;
                if (span.end>condition->end) condition->end=span.end;
            }
            index=node->second;
            continue;
        }
        if (node->join!=JOIN_NONE || node->mood!=QUESTION || node->opaque) return NULL;
        return node;
    }
    if (unsupported_condition) *unsupported_condition=condition_count && *condition_count>0u;
    return NULL;
}

static MdLanguageOptions meaning_grammar(bool strict_role_proof,bool verb_argument_profiles,
                                         bool verb_profile_type_refinement) {
    MdLanguageOptions grammar = {
        .extended=true,.contextual=true,.discourse=true,.semantic_roles=true,.aspectual=true,
        .noun_morphology=true,.grounded_references=true,.temporal_evidence=true,.reader_commas=true,
        .sense_alignment=true,.conditional_inflection=true,.argument_subtypes=true,
        .transport_entry=true,.composite_predicates=true,.nominal_relations=true,
        .nominal_relation_chains=true,.predicative_aspect=true,
        .verb_argument_profiles=verb_argument_profiles,
        .verb_profile_link_constraints=verb_argument_profiles,
        .verb_profile_type_refinement=verb_profile_type_refinement,
        .contextual_verb_profiles=verb_argument_profiles,
        .strict_role_proof=strict_role_proof
    };
    return grammar;
}

static void meaning_number(MdWriter *writer, unsigned value) {
    char text[24];
    int bytes = snprintf(text,sizeof(text),",%u",value);
    if (bytes < 0 || (size_t)bytes >= sizeof(text)) writer->ok = false;
    else md_write(writer,text);
}

enum { MEANING_NUMBER_UNSTATED = NUMBER_PLURAL + 1 };

static bool meaning_nominal(MdWriter *writer, const Nominal *nominal, bool english,
                            MdLanguageMeaning *comparison) {
    Determiner determiner = nominal->expressed_determiner;
    if (nominal->opaque || nominal->pronoun || nominal->possessor || nominal->anaphoric_surface ||
        nominal->ambiguous_reference || determiner == DET_THIS || determiner == DET_THAT) return false;
    if (nominal->name.bytes) {
        if (determiner != DET_NONE || nominal->plural || nominal->adjective_count) return false;
        Slice name = nominal->name;
        if (!consume_suffix(&name,"さん")) (void)consume_suffix(&name,"氏");
        md_write(writer,"[\"name\",");
        md_quote_n(writer,name.text,name.bytes);
        md_write(writer,"]");
        return writer->ok;
    }
    unsigned concept = nominal->noun ? nominal->noun->synset :
                       nominal->sense_established && nominal->sense ? nominal->sense->synset : 0u;
    if (!concept && !nominal->noun) return false;
    unsigned number = NUMBER_UNSPECIFIED;
    if (nominal->plural) number = NUMBER_PLURAL;
    else if (determiner == DET_ONE || (determiner == DET_INDEFINITE && (english || !comparison)))
        number = NUMBER_SINGULAR;
    else if (!nominal->noun || nominal->noun->plural) {
        if (english) {
            const char *base = NULL;
            if (nominal->surface.bytes &&
                md_senses_english_bases(nominal->surface.text,nominal->surface.bytes,&base) == 1u &&
                folded(nominal->surface,base)) return false;
            number = NUMBER_SINGULAR;
        } else {
            if (!comparison) return false;
            number = MEANING_NUMBER_UNSTATED;
        }
    }
    md_write(writer,concept ? "[\"concept\"" : "[\"noun\"");
    meaning_number(writer,concept ? concept : (unsigned)(nominal->noun-nouns));
    if (comparison) {
        if (comparison->qualification_count == MD_LANGUAGE_MEANING_NOMINALS) return false;
        comparison->qualifications[comparison->qualification_count++] = (MdLanguageNominalQualification){
            .determiner=(unsigned char)determiner,.number=(unsigned char)number,
            .determiner_unstated=!english && determiner == DET_NONE
        };
    } else {
        meaning_number(writer,determiner);
        meaning_number(writer,number);
    }
    for (size_t i = 0; i < nominal->adjective_count; ++i) {
        const Modifier *modifier = nominal->adjectives[i];
        /* An attributive sense needs the same evidence as its predicative
           use when the vocabulary records more than one reading. */
        const PredicativeSense *typed = NULL;
        for (size_t j = 0; j < sizeof(predicative_senses)/sizeof(*predicative_senses); ++j) {
            const PredicativeSense *sense = &predicative_senses[j];
            if (!strcmp(modifier->en,sense->surface.en) && !strcmp(modifier->ja,sense->surface.ja)) {
                typed = sense;
                break;
            }
        }
        if (typed) {
            Clause reading = {.subject={.head=*nominal},.predicative_sense=typed};
            if (!resolve_predicative_sense(&reading,english) || reading.predicative_sense != typed)
                return false;
        }
        md_write(writer,",");
        md_quote_n(writer,modifier->ja,strlen(modifier->ja));
    }
    md_write(writer,"]");
    return writer->ok;
}

static bool meaning_entity(MdWriter *writer, const Entity *entity, bool english, MdLanguageMeaning *comparison) {
    if (!present(entity)) {
        md_write(writer,",null");
        return writer->ok;
    }
    md_write(writer,",[");
    if (!meaning_nominal(writer,&entity->head,english,comparison)) return false;
    meaning_number(writer,entity->relation);
    if (entity->relation != NOMINAL_SIMPLE) {
        md_write(writer,",");
        if (!meaning_nominal(writer,&entity->related,english,comparison)) return false;
        for (size_t term = 2u; term < entity_nominal_count(entity); ++term) {
            meaning_number(writer,entity_relation(entity,term));
            md_write(writer,",");
            if (!meaning_nominal(writer,entity_nominal_const(entity,term),english,comparison)) return false;
        }
    }
    md_write(writer,"]");
    return writer->ok;
}

static bool meaning_anchor_nominal(MdLanguageMeaning *meaning, const Nominal *nominal,
                                   unsigned role, unsigned index,
                                   const char *source, size_t source_bytes) {
    if (!nominal->surface.bytes) return true;
    if (!nominal->surface.text || meaning->anchor_count == MD_LANGUAGE_MEANING_ANCHORS) return false;
    ptrdiff_t offset = nominal->surface.text-source;
    if (offset < 0 || (size_t)offset > source_bytes ||
        nominal->surface.bytes > source_bytes-(size_t)offset) return false;
    meaning->anchors[meaning->anchor_count++] = (MdLanguageMeaningAnchor){
        .role=role,.nominal=index,.begin=(size_t)offset,
        .end=(size_t)offset+nominal->surface.bytes
    };
    return true;
}

static bool meaning_anchor_entity(MdLanguageMeaning *meaning, const Entity *entity,
                                  unsigned role, const char *source, size_t source_bytes) {
    size_t count = entity_nominal_count(entity);
    for (size_t i = 0; i < count; ++i)
        if (!meaning_anchor_nominal(meaning,entity_nominal_const(entity,i),role,(unsigned)i,
                                    source,source_bytes)) return false;
    return true;
}

static bool meaning_anchors(MdLanguageMeaning *meaning, const Clause *clause,
                            const char *source, size_t source_bytes) {
    for (size_t i = 0; i < clause_entity_count(clause); ++i)
        if (!meaning_anchor_entity(meaning,clause_entity_const(clause,i),
                                   clause_entity_role(clause,i),source,source_bytes)) return false;
    return true;
}

static bool language_meaning(const char *source, size_t bytes, bool comparison,
                             bool verb_argument_profiles, bool verb_profile_type_refinement,
                             MdLanguageMeaning *out) {
    if (!out) return false;
    *out = (MdLanguageMeaning){0};
    MdLanguageOptions grammar = meaning_grammar(comparison,verb_argument_profiles,
                                                verb_profile_type_refinement);
    ParsedConversationStatement parsed;
    if (!parse_conversation_statement(source,bytes,&grammar,&parsed)) return false;
    Slice input = parsed.input;
    MdChatSpan span = parsed.span;
    Sentence *sentence = &parsed.sentence;
    bool english = parsed.english;
    const SentenceNode *node = &sentence->nodes[0];
    const Clause *clause = &node->clause;
    if (node->grouped || node->opaque || node->mood != STATEMENT || clause->ambiguous_tense ||
        clause->ability || clause->explicit_hypothesis ||
        (clause->time != TIME_NONE && clause->time != TIME_EVERY_DAY) ||
        (!english && clause->tense == PRESENT && clause->time == TIME_NONE && !clause->progressive &&
         (clause->verb || clause->state_aspect == STATE_CHANGE))) return false;
    ReferenceUse used = {.sentence_text=input.text,.sentence_begin=span.begin,
                         .scoped=true,.grounded=true,.sense_alignment=true};
    if (!resolve_discourse(sentence,NULL,english,&used) || used.previous.end || used.clause.end ||
        used.tense_basis.end) return false;

    MdLanguageMeaning result = {.negative=clause->negative};
    MdWriter writer = {result.key,0,sizeof(result.key),true};
    if (clause->verb) {
        md_write(&writer,"[\"verb\"");
        meaning_number(&writer,(unsigned)(clause->verb-contextual_verbs));
    } else if (clause->place) {
        md_write(&writer,"[\"place\"");
        meaning_number(&writer,clause->place);
    } else {
        const char *quality = clause->predicate ? clause->predicate->ja :
                              clause->quality ? clause->quality->ja : NULL;
        if (!quality) return false;
        md_write(&writer,"[\"quality\",");
        md_quote_n(&writer,quality,strlen(quality));
    }
    meaning_number(&writer,clause->tense);
    meaning_number(&writer,clause->state_aspect);
    meaning_number(&writer,clause->progressive);
    meaning_number(&writer,clause->time);
    meaning_number(&writer,clause->place ? 0u : clause->adjunct);
    meaning_number(&writer,clause->site_topic);
    meaning_number(&writer,clause->topic_location_particle != NULL);
    meaning_number(&writer,clause->location_marker && !strcmp(clause->location_marker,"へ"));
    const char *modifiers[] = {clause->site_link,clause->manner ? clause->manner->ja : NULL};
    for (size_t i = 0; i < sizeof(modifiers)/sizeof(*modifiers); ++i) {
        if (!modifiers[i]) md_write(&writer,",null");
        else {
            md_write(&writer,",");
            md_quote_n(&writer,modifiers[i],strlen(modifiers[i]));
        }
    }
    const Entity *roles[] = {&clause->subject,&clause->object,&clause->location,&clause->site};
    for (size_t i = 0; i < sizeof(roles)/sizeof(*roles); ++i)
        if (!meaning_entity(&writer,roles[i],english,comparison ? &result : NULL)) return false;
    for (size_t i = 0; i < clause->argument_count; ++i) {
        md_write(&writer,",[\"argument\"");
        meaning_number(&writer,clause->arguments[i].role);
        if (!meaning_entity(&writer,&clause->arguments[i].entity,english,comparison ? &result : NULL))
            return false;
        md_write(&writer,"]");
    }
    md_write(&writer,"]");
    if (!writer.ok || (comparison && !meaning_anchors(&result,clause,source,bytes))) return false;
    *out = result;
    return true;
}

bool md_language_meaning(const char *source, size_t bytes, MdLanguageMeaning *out) {
    return language_meaning(source,bytes,false,false,false,out);
}

static bool write_dialogue_entity(MdWriter *writer, const Entity *entity, bool english, bool first,
                                  bool source_english, RoleConstraint allowed) {
    if (!present(entity)) return false;
    Entity resolved=*entity;
    if (source_english!=english && resolved.head.candidates.count && !resolved.head.sense)
        (void)select_sense(&resolved.head,allowed,source_english,true,true,false,false,false,NULL);
    if (source_english!=english)
        for (size_t term = 1; term < entity_nominal_count(&resolved); ++term) {
            Nominal *owner = entity_nominal(&resolved,term);
            if (owner->candidates.count && !owner->sense)
                (void)select_sense(owner,(RoleConstraint){0},source_english,true,true,false,false,false,NULL);
        }
    write_entity(writer,&resolved,english,true,first,false);
    return writer->ok;
}

static bool dialogue_question_role_kind(const Clause *clause,MdLanguageGrammarProfile profile,
                                        bool english,unsigned *role,DialogueWhKind *kind) {
    unsigned found=0;
    DialogueWhKind found_kind=DIALOGUE_WH_NONE;
    for (size_t i=0;i<clause_entity_count(clause);++i) {
        const Entity *entity=clause_entity_const(clause,i);
        if (!present(entity) || !entity->head.opaque) continue;
        DialogueWhKind current=dialogue_wh_kind(entity->head.surface,english,
            profile>=MD_LANGUAGE_GRAMMAR_COMPOSITIONAL ? MD_LANGUAGE_GRAMMAR_STANDARD : profile);
        if (current==DIALOGUE_WH_NONE && profile>=MD_LANGUAGE_GRAMMAR_COMPOSITIONAL &&
            dialogue_wh_kind(entity->head.surface,english,MD_LANGUAGE_GRAMMAR_COMPOSITIONAL)==
            DIALOGUE_WH_QUANTITY) current=DIALOGUE_WH_QUANTITY;
        if (current!=DIALOGUE_WH_ENTITY && current!=DIALOGUE_WH_SITE &&
            current!=DIALOGUE_WH_QUANTITY) continue;
        unsigned current_role=clause_entity_role(clause,i);
        if (!current_role || found) return false;
        found=current_role;
        found_kind=current;
    }
    if (!found) return false;
    *role=found;
    if (kind) *kind=found_kind;
    return true;
}

static bool dialogue_inherited_role_question(const Clause *clause,
                                             MdLanguageGrammarProfile profile,
                                             bool english) {
    if (!clause || clause->mood!=QUESTION) return false;
    unsigned found=0u;
    for (size_t i=0;i<clause_entity_count(clause);++i) {
        const Entity *entity=clause_entity_const(clause,i);
        if (!present(entity) || !entity->head.opaque) continue;
        DialogueWhKind kind=dialogue_wh_kind(entity->head.surface,english,
            profile>=MD_LANGUAGE_GRAMMAR_COMPOSITIONAL ? MD_LANGUAGE_GRAMMAR_STANDARD : profile);
        if (kind==DIALOGUE_WH_NONE && profile>=MD_LANGUAGE_GRAMMAR_COMPOSITIONAL &&
            dialogue_wh_kind(entity->head.surface,english,MD_LANGUAGE_GRAMMAR_COMPOSITIONAL)==
            DIALOGUE_WH_QUANTITY) kind=DIALOGUE_WH_QUANTITY;
        if (kind==DIALOGUE_WH_ENTITY || kind==DIALOGUE_WH_SITE) {
            if (found) return false;
            ++found;
        } else if (kind!=DIALOGUE_WH_NONE) return false;
    }
    return found==1u;
}

static bool utterance_content_question(const char *source,size_t bytes,unsigned contextual_questions,
                                       bool english)
{
    if (!(contextual_questions&MD_LANGUAGE_CONTEXT_INHERITED_ROLE_QUESTION) ||
        !source || !bytes || bytes>MD_TEXT_LIMIT) return false;
    Slice input=trim(slice(source,bytes));
    if (!input.bytes) return false;
    if (english) {
        MdLanguageContentFrame content={0};
        if (!md_language_content_frame(input.text,input.bytes,true,&content) ||
            content.kind!=MD_LANGUAGE_CONTENT_SPEECH) return false;
        Slice words[MAX_TOKENS];
        size_t count=english_tokens(input,words);
        for (size_t i=0;i<count;++i) {
            DialogueWhKind kind=dialogue_wh_kind(words[i],true,MD_LANGUAGE_GRAMMAR_STANDARD);
            if (kind==DIALOGUE_WH_ENTITY || kind==DIALOGUE_WH_SITE || kind==DIALOGUE_WH_QUANTITY)
                return true;
        }
        return false;
    }
    bool speech_frame=false;
    for (size_t at=0;at<input.bytes && !speech_frame;) {
        char lemma[128];
        size_t matched=0u;
        MdLanguageContentFrame content={0};
        if (md_language_japanese_verb_frame(input.text+at,input.bytes-at,lemma,sizeof lemma,&matched) &&
            matched && md_language_content_frame(input.text+at,matched,false,&content) &&
            content.kind==MD_LANGUAGE_CONTENT_SPEECH) speech_frame=true;
        at+=matched ? matched : 1u;
    }
    if (!speech_frame) return false;
    static const char *const wh_words[]={
        "何故","なぜ","どうして","何","なに","どれ","どちら","誰","だれ",
        "どこ","いつ","いくら","幾ら","いくつ","幾つ","どんな","どの"
    };
    for (size_t at=0;at<input.bytes;++at) {
        for (size_t i=0;i<sizeof wh_words/sizeof *wh_words;++i) {
            size_t width=strlen(wh_words[i]);
            if (width>input.bytes-at || memcmp(input.text+at,wh_words[i],width)) continue;
            DialogueWhKind kind=dialogue_wh_kind(slice(input.text+at,width),false,
                                                  MD_LANGUAGE_GRAMMAR_STANDARD);
            if (kind==DIALOGUE_WH_ENTITY || kind==DIALOGUE_WH_SITE || kind==DIALOGUE_WH_QUANTITY)
                return true;
        }
    }
    return false;
}

static bool dialogue_question_role(const Clause *clause,MdLanguageGrammarProfile profile,unsigned *role) {
    return dialogue_question_role_kind(clause,profile,!clause->japanese_entry,role,NULL);
}

static const Entity *dialogue_role_entity(const Clause *clause, unsigned role, RoleConstraint *allowed) {
    for (size_t i=0;i<clause_entity_count(clause);++i)
        if (clause_entity_role(clause,i)==role && present(clause_entity_const(clause,i))) {
            if (allowed) *allowed=clause_argument(clause,i);
            return clause_entity_const(clause,i);
        }
    return NULL;
}

static bool contextual_question_marker(const Clause *frame, unsigned role, Slice marker) {
    Verb predicate=verb_argument_frame(frame);
    for (size_t i=0;i<sizeof argument_relations/sizeof *argument_relations;++i) {
        const ArgumentRelation *relation=&argument_relations[i];
        if (relation->english && folded(marker,relation->english) &&
            (predicate.roles & relation->role) && (role & relation->role)) return true;
    }
    if (predicate.link && folded(marker,predicate.link) && (role & linked_role(frame))) return true;
    return english_site_link(marker) &&
           (role==ARG_SITE || ((role & linked_role(frame)) && (predicate.roles & ARG_SITE)));
}

static bool contextual_question_wh_fits(Slice word, DialogueWhKind kind, unsigned role,
                                        const Entity *entity, const Entity *description) {
    if (!entity) return false;
    if (kind==DIALOGUE_WH_SITE && !((role & (ARG_SITE|ARG_DESTINATION)) != 0u ||
        ((role & ARG_RECIPIENT) != 0u && (entity_types(&entity->head) & PLACE_TYPES) != 0u)))
        return false;
    if (kind==DIALOGUE_WH_SITE) return true;
    if (kind!=DIALOGUE_WH_ENTITY && kind!=DIALOGUE_WH_QUANTITY) return false;
    if (kind==DIALOGUE_WH_ENTITY) {
        bool person=folded(word,"who") || folded(word,"whom");
        bool thing=folded(word,"what");
        if (person && !participant_in_context(entity)) return false;
        if (thing && participant_in_context(entity)) return false;
    }
    if (description && has_noun(&description->head)) {
        unsigned expected=entity_types(&description->head)&~MD_SEM_OTHER;
        unsigned actual=entity_types(&entity->head)&~MD_SEM_OTHER;
        if (!expected || !actual || !(expected&actual)) return false;
    }
    return true;
}

static bool contextual_question_english_phrase(const Clause *frame,unsigned role,
                                                const Slice *tokens,size_t count,size_t wh,size_t wh_width,
                                                Clause *grammar,Entity *description) {
    Slice nominal[MAX_TOKENS];
    size_t nominal_count=0u;
    bool marked=false;
    *description=(Entity){0};
    for (size_t i=0;i<count;++i) {
        if (i>=wh && i-wh<wh_width) continue;
        if (contextual_question_marker(frame,role,tokens[i])) {
            if (marked) return false;
            marked=true;
        } else nominal[nominal_count++]=tokens[i];
    }
    if (!nominal_count) return true;
    size_t cursor=0u;
    return entity_prefix(nominal,nominal_count,&cursor,true,grammar,description) &&
           cursor==nominal_count && has_noun(&description->head);
}

static void contextual_question_remove(Clause *clause, size_t index) {
    if (index==0u) {
        clause->subject=(Entity){0};
        clause->interaction_subject=(Slice){0};
    } else if (index==1u) {
        clause->object=(Entity){0};
        clause->interaction_object=(Slice){0};
    } else if (index==2u) {
        clause->location=(Entity){0};
        clause->adjunct=0u;
        clause->location_marker=NULL;
        clause->interaction_counterpart=(Slice){0};
    } else if (index==3u) clause->site=(Entity){0};
    else {
        size_t argument=index-4u;
        if (argument>=clause->argument_count) return;
        for (size_t i=argument+1u;i<clause->argument_count;++i)
            clause->arguments[i-1u]=clause->arguments[i];
        clause->arguments[--clause->argument_count]=(ClauseArgument){0};
    }
}

static Slice contextual_question_body(Slice input) {
    input=trim(input);
    while (consume_suffix(&input,"?") || consume_suffix(&input,"？") ||
           consume_suffix(&input,"!") || consume_suffix(&input,"！") ||
           consume_suffix(&input,".") || consume_suffix(&input,"。")) input=trim(input);
    return input;
}

static bool dialogue_clause_has_predicate(const Clause *clause) {
    return clause && (clause->verb || clause->predicate || clause->quality || clause->state_word ||
                      clause->predicative_sense || clause->place != PLACE_NONE);
}

static bool contextual_question_fragment(Slice input, bool english, const Clause *frame,
                                         MdLanguageGrammarProfile profile,Clause *out,
                                         unsigned *role,DialogueWhKind *wh_kind) {
    Slice body=contextual_question_body(input);
    if (!body.bytes || !dialogue_clause_has_predicate(frame) || !out || !role || !wh_kind) return false;
    *wh_kind=DIALOGUE_WH_NONE;
    Clause base=*frame;
    base.mood=QUESTION;
    base.time_question=base.reason_question=base.manner_question=false;
    base.japanese_entry=!english;
    if ((!english && (exact(body,"いくら") || exact(body,"幾ら") ||
                      exact(body,"いくつ") || exact(body,"幾つ"))) ||
        (english && (folded(body,"how many") || folded(body,"how much")))) {
        *out=base;
        *role=0u;
        *wh_kind=DIALOGUE_WH_QUANTITY;
        return true;
    }
    if (!english) {
        Clause special=base;
        if (japanese_arguments(body,&special) &&
            (special.time_question || special.reason_question || special.manner_question)) {
            *out=special;
            *role=0u;
            *wh_kind=special.time_question ? DIALOGUE_WH_TIME :
                     special.reason_question ? DIALOGUE_WH_REASON : DIALOGUE_WH_MANNER;
            return true;
        }
        bool found=false;
        Clause winner={0};
        unsigned winner_role=0u;
        for (size_t i=0;i<clause_entity_count(frame);++i) {
            const Entity *existing=clause_entity_const(frame,i);
            unsigned target=clause_entity_role(frame,i), parsed_role=0u;
            if (!present(existing) || !target) continue;
            Clause trial=base;
            contextual_question_remove(&trial,i);
            DialogueWhKind parsed_kind=DIALOGUE_WH_NONE;
            if (!japanese_arguments(body,&trial) ||
                !dialogue_question_role_kind(&trial,profile,false,
                                             &parsed_role,&parsed_kind) ||
                parsed_role!=target) continue;
            if (found) return false;
            winner=trial;
            winner_role=parsed_role;
            *wh_kind=parsed_kind;
            found=true;
        }
        if (!found) return false;
        *out=winner;
        *role=winner_role;
        return true;
    }

    Slice tokens[MAX_TOKENS];
    size_t count=english_tokens(body,tokens), wh_index=count, wh_width=0u;
    DialogueWhKind kind=DIALOGUE_WH_NONE;
    if (!count) return false;
    for (size_t i=0;i<count;++i) {
        size_t width=1u;
        DialogueWhKind current;
        if (i+1u<count && folded(tokens[i],"how") &&
            (folded(tokens[i+1u],"many") || folded(tokens[i+1u],"much"))) {
            current=DIALOGUE_WH_QUANTITY;
            width=2u;
        } else current=dialogue_wh_kind(tokens[i],true,MD_LANGUAGE_GRAMMAR_STANDARD);
        if (current==DIALOGUE_WH_NONE) continue;
        if (wh_index!=count) return false;
        wh_index=i;
        wh_width=width;
        kind=current;
    }
    if (wh_index==count) return false;
    if (kind==DIALOGUE_WH_TIME || kind==DIALOGUE_WH_REASON || kind==DIALOGUE_WH_MANNER) {
        if (count!=1u) return false;
        base.time_question=kind==DIALOGUE_WH_TIME;
        base.reason_question=kind==DIALOGUE_WH_REASON;
        base.manner_question=kind==DIALOGUE_WH_MANNER;
        *out=base;
        *role=0u;
        *wh_kind=kind;
        return true;
    }
    if (kind!=DIALOGUE_WH_ENTITY && kind!=DIALOGUE_WH_SITE && kind!=DIALOGUE_WH_QUANTITY)
        return false;
    Slice wh_word=token_span(tokens,wh_index,wh_index+wh_width);
    bool found=false;
    Clause winner={0};
    unsigned winner_role=0u;
    for (size_t i=0;i<clause_entity_count(frame);++i) {
        const Entity *existing=clause_entity_const(frame,i);
        unsigned target=clause_entity_role(frame,i);
        Entity description={0};
        if (!present(existing) || !target ||
            !contextual_question_english_phrase(frame,target,tokens,count,wh_index,wh_width,&base,&description) ||
            !contextual_question_wh_fits(wh_word,kind,target,existing,
                                         present(&description) ? &description : NULL)) continue;
        Clause trial=base;
        Entity variable={.head={.opaque=true,.surface=wh_word}};
        *clause_entity(&trial,i)=variable;
        unsigned parsed_role=0u;
        if (!dialogue_question_role_kind(&trial,profile,true,
                                         &parsed_role,NULL) ||
            parsed_role!=target) continue;
        if (found) return false;
        winner=trial;
        winner_role=parsed_role;
        found=true;
    }
    if (!found) return false;
    *out=winner;
    *role=winner_role;
    *wh_kind=kind;
    return true;
}

static bool role_edit_clause_matches(const Clause *candidate, const Clause *question,
                                     unsigned edited_role, const Discourse *discourse,
                                     bool match_polarity);

static bool sentence_contains_node(const Sentence *sentence, size_t root, size_t target) {
    if (root>=sentence->count || target>=sentence->count) return false;
    if (root==target) return true;
    const SentenceNode *node=&sentence->nodes[root];
    return node->join!=JOIN_NONE &&
           (sentence_contains_node(sentence,node->first,target) ||
            sentence_contains_node(sentence,node->second,target));
}

typedef struct {
    const Sentence *sentence;
    ContextualConditionScope conditions[MD_LANGUAGE_CONDITION_NODE_LIMIT];
    size_t condition_count;
} FactualClauseContext;

static bool factual_clause_context(const Sentence *sentence,size_t index,size_t target,
                                   FactualClauseContext *context) {
    if (!sentence || !context || index>=sentence->count || target>=sentence->count) return false;
    if (context->sentence && context->sentence!=sentence) return false;
    context->sentence=sentence;
    const SentenceNode *node=&sentence->nodes[index];
    if (node->join==JOIN_NONE) return index==target && node->mood==STATEMENT;
    if (node->first>=sentence->count || node->second>=sentence->count) return false;
    bool in_first=sentence_contains_node(sentence,node->first,target);
    bool in_second=sentence_contains_node(sentence,node->second,target);
    if (in_first==in_second) return false;
    if (node->join>=JOIN_IF && in_second) {
        const SentenceNode *condition=&sentence->nodes[node->first];
        const char *relation=condition_relation_for_node(node);
        if (node->mood!=STATEMENT || !relation ||
            (node->join!=JOIN_IF && !factual_relation(sentence,node)) ||
            context->condition_count==MD_LANGUAGE_CONDITION_NODE_LIMIT ||
            !condition_expression_supported(sentence,node->first,0u)) return false;
        context->conditions[context->condition_count++]=(ContextualConditionScope){
            .node=condition,.relation_id=relation
        };
        return factual_clause_context(sentence,node->second,target,context);
    }
    if (!factual_relation(sentence,node)) return false;
    return factual_clause_context(sentence,in_first ? node->first : node->second,target,context);
}

static bool contextual_clause_time_matches(const Clause *actual,const Clause *asked);

static bool contextual_condition_clause_matches(const Clause *actual,const Clause *asked,
                                                const Discourse *discourse) {
    size_t asked_roles=0u,actual_roles=0u;
    if (!actual || !asked) return false;
    for (size_t i=0;i<clause_entity_count(asked);++i)
        if (clause_entity_role(asked,i) && present(clause_entity_const(asked,i))) ++asked_roles;
    for (size_t i=0;i<clause_entity_count(actual);++i)
        if (clause_entity_role(actual,i) && present(clause_entity_const(actual,i))) ++actual_roles;
    return !asked->ambiguous_tense && !actual->ambiguous_tense && asked_roles==actual_roles &&
           contextual_clause_time_matches(actual,asked) && actual->adjunct==asked->adjunct &&
           actual->manner==asked->manner && actual->site_topic==asked->site_topic &&
           actual->state_aspect==asked->state_aspect && actual->verbal_kind==asked->verbal_kind &&
           actual->locative==asked->locative &&
           role_edit_clause_matches(actual,asked,0u,discourse,true);
}

static bool contextual_condition_expression_matches(const Sentence *asked_sentence,size_t asked_index,
                                                    const Sentence *actual_sentence,size_t actual_index,
                                                    const Discourse *discourse,size_t depth);

static bool condition_expression_collect(const Sentence *sentence,size_t index,Join operation,
                                         size_t *terms,size_t *count,size_t depth) {
    if (!sentence || index>=sentence->count || !terms || !count ||
        *count==LANGUAGE_NODE_LIMIT || depth>=LANGUAGE_NODE_LIMIT) return false;
    const SentenceNode *node=&sentence->nodes[index];
    if (node->join!=operation) {
        terms[(*count)++]=index;
        return true;
    }
    if ((operation!=JOIN_AND && operation!=JOIN_OR) || node->mood!=STATEMENT || node->opaque ||
        node->first>=sentence->count || node->second>=sentence->count || node->first==node->second)
        return false;
    return condition_expression_collect(sentence,node->first,operation,terms,count,depth+1u) &&
           condition_expression_collect(sentence,node->second,operation,terms,count,depth+1u);
}

static bool condition_expression_assign(size_t asked_index,size_t asked_count,size_t actual_count,
                                        const bool possible[LANGUAGE_NODE_LIMIT][LANGUAGE_NODE_LIMIT],
                                        size_t assigned[LANGUAGE_NODE_LIMIT],bool seen[LANGUAGE_NODE_LIMIT],
                                        size_t depth) {
    if (asked_index>=asked_count || depth>=LANGUAGE_NODE_LIMIT) return false;
    for (size_t actual_index=0;actual_index<actual_count;++actual_index) {
        if (!possible[asked_index][actual_index] || seen[actual_index]) continue;
        seen[actual_index]=true;
        if (assigned[actual_index]==LANGUAGE_NODE_LIMIT ||
            condition_expression_assign(assigned[actual_index],asked_count,actual_count,
                                        possible,assigned,seen,depth+1u)) {
            assigned[actual_index]=asked_index;
            return true;
        }
    }
    return false;
}

static bool contextual_condition_expression_matches(const Sentence *asked_sentence,size_t asked_index,
                                                    const Sentence *actual_sentence,size_t actual_index,
                                                    const Discourse *discourse,size_t depth) {
    if (!asked_sentence || !actual_sentence || depth>=LANGUAGE_NODE_LIMIT ||
        asked_index>=asked_sentence->count || actual_index>=actual_sentence->count) return false;
    const SentenceNode *asked=&asked_sentence->nodes[asked_index];
    const SentenceNode *actual=&actual_sentence->nodes[actual_index];
    if (asked->mood!=STATEMENT || actual->mood!=STATEMENT || asked->opaque || actual->opaque)
        return false;
    if (asked->join==JOIN_NONE || actual->join==JOIN_NONE)
        return asked->join==JOIN_NONE && actual->join==JOIN_NONE &&
               contextual_condition_clause_matches(&actual->clause,&asked->clause,discourse);
    if ((asked->join!=JOIN_AND && asked->join!=JOIN_OR) || actual->join!=asked->join ||
        asked->first>=asked_sentence->count || asked->second>=asked_sentence->count ||
        actual->first>=actual_sentence->count || actual->second>=actual_sentence->count) return false;
    size_t asked_terms[LANGUAGE_NODE_LIMIT],actual_terms[LANGUAGE_NODE_LIMIT];
    size_t asked_count=0u,actual_count=0u;
    if (!condition_expression_collect(asked_sentence,asked_index,asked->join,
                                      asked_terms,&asked_count,0u) ||
        !condition_expression_collect(actual_sentence,actual_index,actual->join,
                                      actual_terms,&actual_count,0u) ||
        asked_count<2u || asked_count!=actual_count) return false;
    bool possible[LANGUAGE_NODE_LIMIT][LANGUAGE_NODE_LIMIT]={{false}};
    for (size_t i=0;i<asked_count;++i)
        for (size_t j=0;j<actual_count;++j)
            possible[i][j]=contextual_condition_expression_matches(asked_sentence,asked_terms[i],
                actual_sentence,actual_terms[j],discourse,depth+1u);
    size_t assigned[LANGUAGE_NODE_LIMIT];
    for (size_t i=0;i<LANGUAGE_NODE_LIMIT;++i) assigned[i]=LANGUAGE_NODE_LIMIT;
    for (size_t i=0;i<asked_count;++i) {
        bool seen[LANGUAGE_NODE_LIMIT]={false};
        if (!condition_expression_assign(i,asked_count,actual_count,possible,assigned,seen,0u))
            return false;
    }
    return true;
}

static bool contextual_condition_relation_matches(const Sentence *asked_sentence,
                                                   const ContextualConditionScope *asked_scopes,
                                                   size_t asked_scope_count,
                                                   const Sentence *actual_sentence,
                                                   const ContextualConditionScope *actual_scopes,
                                                   size_t actual_scope_count,
                                                   const char *relation,
                                                   const Discourse *discourse) {
    size_t asked_terms[LANGUAGE_NODE_LIMIT],actual_terms[LANGUAGE_NODE_LIMIT];
    size_t asked_count=0u,actual_count=0u;
    if (!asked_sentence || !actual_sentence || !asked_scopes || !actual_scopes || !relation)
        return false;
    for (size_t i=0;i<asked_scope_count;++i) {
        const ContextualConditionScope *scope=&asked_scopes[i];
        if (!scope->node || !scope->relation_id || strcmp(scope->relation_id,relation)) continue;
        size_t index=(size_t)(scope->node-asked_sentence->nodes);
        if (!condition_expression_supported(asked_sentence,index,0u)) return false;
        if (scope->node->join==JOIN_AND) {
            if (!condition_expression_collect(asked_sentence,index,JOIN_AND,
                                              asked_terms,&asked_count,0u)) return false;
        } else {
            if (asked_count==LANGUAGE_NODE_LIMIT) return false;
            asked_terms[asked_count++]=index;
        }
    }
    for (size_t i=0;i<actual_scope_count;++i) {
        const ContextualConditionScope *scope=&actual_scopes[i];
        if (!scope->node || !scope->relation_id || strcmp(scope->relation_id,relation)) continue;
        size_t index=(size_t)(scope->node-actual_sentence->nodes);
        if (!condition_expression_supported(actual_sentence,index,0u)) return false;
        if (scope->node->join==JOIN_AND) {
            if (!condition_expression_collect(actual_sentence,index,JOIN_AND,
                                              actual_terms,&actual_count,0u)) return false;
        } else {
            if (actual_count==LANGUAGE_NODE_LIMIT) return false;
            actual_terms[actual_count++]=index;
        }
    }
    if (!asked_count || asked_count!=actual_count) return false;
    bool possible[LANGUAGE_NODE_LIMIT][LANGUAGE_NODE_LIMIT]={{false}};
    for (size_t i=0;i<asked_count;++i)
        for (size_t j=0;j<actual_count;++j)
            possible[i][j]=contextual_condition_expression_matches(
                asked_sentence,asked_terms[i],actual_sentence,actual_terms[j],discourse,0u);
    size_t assigned[LANGUAGE_NODE_LIMIT];
    for (size_t i=0;i<LANGUAGE_NODE_LIMIT;++i) assigned[i]=LANGUAGE_NODE_LIMIT;
    for (size_t i=0;i<asked_count;++i) {
        bool seen[LANGUAGE_NODE_LIMIT]={false};
        if (!condition_expression_assign(i,asked_count,actual_count,possible,assigned,seen,0u))
            return false;
    }
    return true;
}

static Slice contextual_question_time_source(const MdLanguageContextualQuestion *question) {
    if (!question || !question->temporal_condition || question->condition_scope_count!=1u ||
        !question->source) return (Slice){0};
    const ContextualConditionScope *scope=&question->condition_scopes[0];
    if (!scope->relation_id || scope->source.begin>=scope->source.end ||
        scope->source.end>strlen(question->source)) return (Slice){0};
    bool relation=false;
    for (size_t i=0;i<sizeof question_time_connectors/sizeof *question_time_connectors;++i)
        if (!strcmp(scope->relation_id,question_time_connectors[i])) relation=true;
    if (!relation) return (Slice){0};
    return trim(slice(question->source+scope->source.begin,
                      scope->source.end-scope->source.begin));
}

static Time contextual_question_time(const MdLanguageContextualQuestion *question) {
    Slice label=contextual_question_time_source(question);
    if (!label.text || !label.bytes) return TIME_NONE;
    for (size_t i=1u;i<sizeof times/sizeof *times;++i)
        if (folded(label,times[i].en) || exact(label,times[i].ja)) return (Time)i;
    return TIME_NONE;
}

static bool contextual_clause_time_matches(const Clause *actual,const Clause *asked) {
    if (!actual || !asked || actual->time!=asked->time) return false;
    if (actual->time!=TIME_NONE) return true;
    if (!actual->time_surface.bytes && !asked->time_surface.bytes) return true;
    return actual->time_surface.bytes && asked->time_surface.bytes &&
           same_calendar_date(actual->time_surface,asked->time_surface);
}

static bool contextual_condition_matches(const MdLanguageContextualQuestion *question,
                                         const FactualClauseContext *context,
                                         const Clause *candidate,const Discourse *discourse) {
    if (!question || !context) return false;
    if (question->temporal_condition) {
        Time asked_time=contextual_question_time(question);
        if (context->condition_count || !candidate) return false;
        if (asked_time!=TIME_NONE) return candidate->time==asked_time;
        Slice asked_source=contextual_question_time_source(question);
        if (candidate->time!=TIME_NONE || !candidate->time_surface.bytes) return false;
        const char *relation=question->condition_scopes[0].relation_id;
        if (!relation) return false;
        if (!strcmp(relation,"from") || !strcmp(relation,"between") ||
            !strcmp(relation,"calendar-range"))
            return calendar_range_contains(asked_source,relation,candidate->time_surface);
        return same_calendar_date(asked_source,candidate->time_surface);
    }
    if (!question->condition_scope_count) return context->condition_count==0u;
    if (!context->sentence || question->condition_scope_count>MD_LANGUAGE_CONDITION_NODE_LIMIT ||
        context->condition_count>MD_LANGUAGE_CONDITION_NODE_LIMIT) return false;
    size_t asked_groups[MD_LANGUAGE_CONDITION_NODE_LIMIT];
    size_t actual_groups[MD_LANGUAGE_CONDITION_NODE_LIMIT];
    size_t asked_group_count=0u,actual_group_count=0u;
    for (size_t i=0;i<question->condition_scope_count;++i) {
        const ContextualConditionScope *scope=&question->condition_scopes[i];
        if (!scope->node || !scope->relation_id) return false;
        bool exists=false;
        for (size_t j=0;j<asked_group_count;++j)
            if (!strcmp(scope->relation_id,question->condition_scopes[asked_groups[j]].relation_id))
                exists=true;
        if (!exists) asked_groups[asked_group_count++]=i;
    }
    for (size_t i=0;i<context->condition_count;++i) {
        const ContextualConditionScope *scope=&context->conditions[i];
        if (!scope->node || !scope->relation_id) return false;
        bool exists=false;
        for (size_t j=0;j<actual_group_count;++j)
            if (!strcmp(scope->relation_id,context->conditions[actual_groups[j]].relation_id))
                exists=true;
        if (!exists) actual_groups[actual_group_count++]=i;
    }
    if (asked_group_count!=actual_group_count) return false;
    bool possible[MD_LANGUAGE_CONDITION_NODE_LIMIT][MD_LANGUAGE_CONDITION_NODE_LIMIT]={{false}};
    for (size_t i=0;i<asked_group_count;++i)
        for (size_t j=0;j<actual_group_count;++j) {
            const char *relation=question->condition_scopes[asked_groups[i]].relation_id;
            if (strcmp(relation,context->conditions[actual_groups[j]].relation_id)) continue;
            possible[i][j]=contextual_condition_relation_matches(
                &question->followup.sentence,question->condition_scopes,
                question->condition_scope_count,context->sentence,context->conditions,
                context->condition_count,relation,discourse);
        }
    size_t assigned[MD_LANGUAGE_CONDITION_NODE_LIMIT];
    for (size_t i=0;i<MD_LANGUAGE_CONDITION_NODE_LIMIT;++i)
        assigned[i]=MD_LANGUAGE_CONDITION_NODE_LIMIT;
    for (size_t i=0;i<asked_group_count;++i) {
        bool seen[MD_LANGUAGE_CONDITION_NODE_LIMIT]={false};
        if (!condition_expression_assign(i,asked_group_count,actual_group_count,
                                         possible,assigned,seen,0u))
            return false;
    }
    return true;
}

/* Causal trees keep the reason in the qualifier branch and the described
   event in the dependent branch. Prefer the nearest explicit reason. */
static bool sentence_reason_for(const Sentence *sentence, size_t root, size_t target,
                                size_t *reason) {
    if (root>=sentence->count || target>=sentence->count || root==target) return false;
    const SentenceNode *node=&sentence->nodes[root];
    if (node->join==JOIN_NONE) return false;
    if (sentence_contains_node(sentence,node->first,target))
        return sentence_reason_for(sentence,node->first,target,reason);
    if (!sentence_contains_node(sentence,node->second,target)) return false;
    if (sentence_reason_for(sentence,node->second,target,reason)) return true;
    if (node->join!=JOIN_CAUSE || !factual_relation(sentence,node)) return false;
    *reason=node->first;
    return true;
}

static bool direct_polar_question_clause(const Clause *clause)
{
    unsigned role=0u;
    DialogueWhKind kind=DIALOGUE_WH_NONE;
    return clause && clause->mood==QUESTION && dialogue_clause_has_predicate(clause) &&
           !clause->ambiguous_tense && !clause->ability && !clause->explicit_hypothesis &&
           !clause->time_question && !clause->reason_question && !clause->manner_question &&
           !dialogue_question_role_kind(clause,MD_LANGUAGE_GRAMMAR_STANDARD,
                                        !clause->japanese_entry,&role,&kind);
}

typedef struct {
    MdChatSpan removed,source;
    const char *relation_id;
} QuestionConditionCandidate;

static bool question_ascii_letter(char value) {
    return (value>='A' && value<='Z') || (value>='a' && value<='z');
}

static void question_condition_delimiters(const char *source,size_t bytes,
                                          QuestionConditionCandidate *candidate) {
    size_t before=candidate->removed.begin;
    while (before && calendar_ascii_space(source[before-1u])) --before;
    if (before && source[before-1u]==',') candidate->removed.begin=before-1u;
    size_t after=candidate->removed.end;
    while (after<bytes && calendar_ascii_space(source[after])) ++after;
    if (after<bytes && source[after]==',') candidate->removed.end=after+1u;
}

static bool question_condition_find(const char *source,size_t bytes,size_t search_from,
                                    QuestionConditionCandidate *candidate) {
    if (!source || !bytes || search_from>=bytes || !candidate) return false;
    for (size_t at=search_from;at<bytes;++at) {
        if (source[at]>='0' && source[at]<='9') {
            if (at && source[at-1u]>='0' && source[at-1u]<='9') continue;
            MdNoticeTime lower={0},upper={0};
            size_t consumed=0u;
            if (calendar_range_parse((Slice){source+at,bytes-at},"calendar-range",
                                     &lower,&upper,&consumed)) {
                *candidate=(QuestionConditionCandidate){
                    .removed={at,at+consumed},.source={at,at+consumed},
                    .relation_id="calendar-range"
                };
                question_condition_delimiters(source,bytes,candidate);
                return true;
            }
            MdNoticeTime date={0};
            size_t date_end=at;
            if (calendar_endpoint(source,bytes,at,JA,&date,&date_end) ||
                calendar_endpoint(source,bytes,at,EN,&date,&date_end)) {
                if (date_end>at) {
                    at=date_end-1u;
                    continue;
                }
            }
        }
        if (!question_ascii_letter(source[at]) ||
            (at && question_ascii_letter(source[at-1u]))) continue;
        size_t word_end=at;
        while (word_end<bytes && question_ascii_letter(source[word_end])) ++word_end;
        if (word_end==bytes || !calendar_ascii_space(source[word_end])) continue;
        const char *relation=NULL;
        Slice word={source+at,word_end-at};
        for (size_t i=0;i<sizeof question_time_connectors/sizeof *question_time_connectors;++i)
            if (strcmp(question_time_connectors[i],"calendar-range") &&
                strlen(question_time_connectors[i])==word.bytes &&
                folded(word,question_time_connectors[i])) {
                relation=question_time_connectors[i];
                break;
            }
        if (!relation) continue;
        size_t value_begin=calendar_skip_space(source,bytes,word_end);
        if (value_begin>=bytes) continue;
        size_t consumed=0u;
        MdNoticeTime lower={0},upper={0},date={0};
        bool range=!strcmp(relation,"from") || !strcmp(relation,"between");
        if (range) {
            if (!calendar_range_parse((Slice){source+value_begin,bytes-value_begin},relation,
                                      &lower,&upper,&consumed)) continue;
        } else {
            if (!calendar_endpoint(source,bytes,value_begin,EN,&date,&consumed)) continue;
        }
        size_t condition_end=value_begin+consumed;
        if (condition_end<=value_begin) continue;
        *candidate=(QuestionConditionCandidate){
            .removed={at,condition_end},.source={value_begin,condition_end},
            .relation_id=relation
        };
        question_condition_delimiters(source,bytes,candidate);
        return true;
    }
    return false;
}

static size_t question_condition_parse_punctuation(char *source,size_t bytes) {
    size_t end=bytes;
    while (end && calendar_ascii_space(source[end-1u])) --end;
    if (end>=3u && !memcmp(source+end-3u,"？",3u)) return bytes;
    if (end>=3u && (!memcmp(source+end-3u,"！",3u) ||
                    !memcmp(source+end-3u,"。",3u))) {
        memcpy(source+end-3u,"？",3u);
        return bytes;
    }
    if (end && (source[end-1u]=='?' || source[end-1u]=='!')) {
        if (source[end-1u]=='!') source[end-1u]='?';
        return bytes;
    }
    if (end && source[end-1u]=='.') {
        source[end-1u]='?';
        return bytes;
    }
    source[bytes]='?';
    source[bytes+1u]='\0';
    return bytes+1u;
}

static bool question_condition_parse(const char *source,size_t bytes,char *parse_source,
                                     size_t parse_capacity,const MdLanguageOptions *grammar,
                                     ParsedConversationStatement *parsed,
                                     size_t *parsed_bytes,MdChatSpan *condition,
                                     const char **relation_id) {
    if (!source || !bytes || !parse_source || bytes+2u>parse_capacity || !grammar ||
        !parsed || !parsed_bytes || !condition || !relation_id) return false;
    size_t search_from=0u;
    QuestionConditionCandidate candidate={0};
    while (question_condition_find(source,bytes,search_from,&candidate)) {
        memcpy(parse_source,source,bytes);
        memset(parse_source+candidate.removed.begin,' ',
               candidate.removed.end-candidate.removed.begin);
        parse_source[bytes]='\0';
        size_t parse_bytes=question_condition_parse_punctuation(parse_source,bytes);
        if (parse_conversation_statement(parse_source,parse_bytes,grammar,parsed)) {
            *parsed_bytes=parse_bytes;
            *condition=candidate.source;
            *relation_id=candidate.relation_id;
            return true;
        }
        if (candidate.removed.end>=bytes) break;
        search_from=candidate.removed.end;
    }
    return false;
}

MdLanguageContextualQuestion *md_language_contextual_question_open(
    const char *question,size_t question_bytes,unsigned contextual_questions) {
    if (!question || !question_bytes || question_bytes>=MD_LANGUAGE_PIECE_CAP ||
        !safe_source(question,question_bytes)) return NULL;
    size_t allocation=sizeof(MdLanguageContextualQuestion)+2u*(question_bytes+1u)+1u;
    MdLanguageContextualQuestion *parsed=calloc(1u,allocation);
    if (!parsed) return NULL;
    parsed->source=(char *)(parsed+1);
    memcpy(parsed->source,question,question_bytes);
    parsed->source[question_bytes]='\0';
    parsed->parse_source=parsed->source+question_bytes+1u;
    memcpy(parsed->parse_source,question,question_bytes+1u);
    parsed->contextual_questions=contextual_questions;
    parsed->contextual_profile=contextual_questions & MD_LANGUAGE_CONTEXT_QUANTITY_QUESTION ?
                               MD_LANGUAGE_GRAMMAR_COMPOSITIONAL : MD_LANGUAGE_GRAMMAR_STANDARD;
    parsed->grammar=dialogue_grammar();
    parsed->grammar.discourse=true;
    parsed->grammar.contextual_omissions=true;
    size_t parse_bytes=question_bytes;
    const char *condition_relation=NULL;
    parsed->parsed_followup=question_condition_parse(parsed->source,question_bytes,
        parsed->parse_source,question_bytes+2u,&parsed->grammar,&parsed->followup,
        &parse_bytes,&parsed->condition,&condition_relation);
    if (parsed->parsed_followup) {
        parsed->condition_scopes[0]=(ContextualConditionScope){
            .source=parsed->condition,.relation_id=condition_relation
        };
        parsed->condition_scope_count=1u;
        parsed->temporal_condition=true;
    } else {
        memcpy(parsed->parse_source,parsed->source,question_bytes+1u);
        parsed->parsed_followup=parse_conversation_statement(parsed->parse_source,parse_bytes,
                                                              &parsed->grammar,&parsed->followup);
    }
    if (!parsed->parsed_followup &&
        !conversation_utterance(parsed->parse_source,parse_bytes,
                                &parsed->followup.input,&parsed->followup.span)) {
        free(parsed);
        return NULL;
    }
    MdChatSpan structural_condition={0};
    ContextualConditionScope structural_scopes[MD_LANGUAGE_CONDITION_NODE_LIMIT]={0};
    size_t structural_scope_count=0u;
    bool unsupported_condition=false;
    parsed->asked_node=parsed->parsed_followup ?
        conversation_question_node(&parsed->followup,parsed->parse_source,parse_bytes,
                                   &structural_condition,structural_scopes,
                                   &structural_scope_count,&unsupported_condition) : NULL;
    if (unsupported_condition) {
        free(parsed);
        return NULL;
    }
    if (parsed->condition.begin==parsed->condition.end) {
        parsed->condition=structural_condition;
        memcpy(parsed->condition_scopes,structural_scopes,
               structural_scope_count*sizeof *structural_scopes);
        parsed->condition_scope_count=structural_scope_count;
    }
    const Clause *asked=parsed->asked_node ? &parsed->asked_node->clause : NULL;
    parsed->inherited_predicate=!dialogue_clause_has_predicate(asked);
    if (!asked && !parsed->followup.input.bytes) {
        free(parsed);
        return NULL;
    }
    parsed->question_kind=DIALOGUE_WH_NONE;
    parsed->followup_locale=md_language_locale_hint(parsed->followup.input.text,
                                                     parsed->followup.input.bytes);
    if (parsed->followup_locale>=0)
        parsed->followup.english=parsed->followup_locale!=0;
    parsed->utterance_content=utterance_content_question(parsed->parse_source,parse_bytes,
        contextual_questions,parsed->followup.english);
    if (parsed->utterance_content) {
        parsed->inherited_predicate=true;
        return parsed;
    }
    if (!parsed->inherited_predicate) {
        parsed->time_question=asked->time_question;
        parsed->reason_question=asked->reason_question;
        parsed->manner_question=asked->manner_question;
        if ((parsed->time_question &&
             !(contextual_questions & MD_LANGUAGE_CONTEXT_TIME_QUESTION)) ||
            (parsed->reason_question &&
             !(contextual_questions & MD_LANGUAGE_CONTEXT_REASON_QUESTION)) ||
            (parsed->manner_question &&
             !(contextual_questions & MD_LANGUAGE_CONTEXT_MANNER_QUESTION))) {
            free(parsed);
            return NULL;
        }
        if (!parsed->time_question && !parsed->reason_question && !parsed->manner_question) {
            bool role_question=dialogue_question_role_kind(asked,parsed->contextual_profile,
                                                           !asked->japanese_entry,
                                                           &parsed->role,&parsed->question_kind);
            if (!role_question) {
                if (!(contextual_questions & MD_LANGUAGE_CONTEXT_POLAR_QUESTION) ||
                    !direct_polar_question_clause(asked)) {
                    free(parsed);
                    return NULL;
                }
                parsed->polar_question=true;
            }
        }
        if (parsed->question_kind==DIALOGUE_WH_QUANTITY &&
            !(contextual_questions & MD_LANGUAGE_CONTEXT_QUANTITY_QUESTION)) {
            free(parsed);
            return NULL;
        }
    }
    return parsed;
}

void md_language_contextual_question_close(MdLanguageContextualQuestion *question) {
    free(question);
}

bool md_language_polar_question(const char *source,size_t bytes)
{
    if (!source || !bytes || bytes>MD_LANGUAGE_PIECE_CAP || !safe_source(source,bytes)) return false;
    MdLanguageOptions grammar=dialogue_grammar();
    ParsedConversationStatement parsed={0};
    size_t parse_bytes=0u;
    MdChatSpan condition={0};
    const char *condition_relation=NULL;
    char clause[MD_LANGUAGE_PIECE_CAP+2u];
    bool complete=question_condition_parse(source,bytes,clause,sizeof clause,&grammar,&parsed,
                                            &parse_bytes,&condition,&condition_relation);
    if (!complete) complete=parse_conversation_statement(source,bytes,&grammar,&parsed);
    if (!complete) return false;
    bool unsupported_condition=false;
    const SentenceNode *node=conversation_question_node(&parsed,parsed.input.text,
        parsed.input.bytes,NULL,NULL,NULL,&unsupported_condition);
    return node && !unsupported_condition && !node->grouped && !node->opaque &&
           direct_polar_question_clause(&node->clause);
}

static bool contextual_answer_span(const char *statement,size_t bytes,const SentenceNode *node,
                                   size_t *begin,size_t *end)
{
    size_t start=(size_t)(node->source.text-statement);
    if (start>bytes || node->source.bytes>bytes-start) return false;
    *begin=start;
    *end=start+node->source.bytes;
    return *end>*begin;
}

static bool contextual_question_condition_meaning_matches(
    const MdLanguageContextualQuestion *question,
    const MdLanguageQuestionConditionMeaning *expected);

bool md_language_contextual_answer_with_question(
    const MdLanguageContextualQuestion *contextual_question,
    const char *statement,size_t statement_bytes,
    const MdLanguageQuestionConditionMeaning *condition_meaning,
    char *out,size_t capacity,
    MdLanguageContextualAnswer *answer_detail) {
    if (!out || !capacity) return false;
    out[0]='\0';
    if (answer_detail) *answer_detail=(MdLanguageContextualAnswer){0};
    if (!statement || !statement_bytes || statement_bytes>MD_TEXT_LIMIT ||
        !contextual_question || !safe_source(statement,statement_bytes)) return false;
    if (condition_meaning &&
        !contextual_question_condition_meaning_matches(contextual_question,condition_meaning))
        return false;
    MdLanguageOptions grammar=contextual_question->grammar;
    const ParsedConversationStatement *followup=&contextual_question->followup;
    const Clause *asked=contextual_question->asked_node ?
        &contextual_question->asked_node->clause : NULL;
    MdLanguageGrammarProfile contextual_profile=contextual_question->contextual_profile;
    unsigned contextual_questions=contextual_question->contextual_questions;
    bool inherited_predicate=contextual_question->inherited_predicate;
    unsigned role=contextual_question->role;
    DialogueWhKind question_kind=contextual_question->question_kind;
    bool time_question=contextual_question->time_question;
    bool reason_question=contextual_question->reason_question;
    bool manner_question=contextual_question->manner_question;
    bool polar_question=contextual_question->polar_question;
    int followup_locale=contextual_question->followup_locale;
    bool followup_english=followup->english;

    if (contextual_question->utterance_content) {
        MdDialogueEvent event={0};
        if (!md_language_event(statement,statement_bytes,&grammar,&event) ||
            event.act!=MD_EVENT_ACTIVITY || event.statement.begin>=event.statement.end ||
            event.statement.end>statement_bytes) return false;
        size_t source_bytes=event.statement.end-event.statement.begin;
        if (source_bytes>=MD_LANGUAGE_PIECE_CAP) return false;
        char spoken[MD_LANGUAGE_PIECE_CAP];
        memcpy(spoken,statement+event.statement.begin,source_bytes);
        spoken[source_bytes]='\0';
        MdWriter writer={out,0,capacity,true};
        if (followup_english) {
            md_write(&writer,"You said: ");
            md_write(&writer,spoken);
            if (spoken[source_bytes-1u]!='.' && spoken[source_bytes-1u]!='?' &&
                spoken[source_bytes-1u]!='!' &&
                !(source_bytes>=strlen("。") &&
                  !memcmp(spoken+source_bytes-strlen("。"),"。",strlen("。"))) &&
                !(source_bytes>=strlen("！") &&
                  !memcmp(spoken+source_bytes-strlen("！"),"！",strlen("！"))) &&
                !(source_bytes>=strlen("？") &&
                  !memcmp(spoken+source_bytes-strlen("？"),"？",strlen("？")))) md_write(&writer,".");
        } else {
            md_write(&writer,"先ほどは「");
            md_write(&writer,spoken);
            md_write(&writer,"」と話していました。");
        }
        if (!writer.ok || !writer.len) return false;
        if (answer_detail) *answer_detail=(MdLanguageContextualAnswer){
            .kind=MD_LANGUAGE_CONTEXTUAL_ANSWER_TEXT,
            .source_begin=event.statement.begin,.source_end=event.statement.end
        };
        return true;
    }

    MdChatResult spans;
    MdChatStatus selected=md_chat_select(MD_CHAT_EXTRACT,statement,statement_bytes,0,statement_bytes,
                                         NULL,0,MD_LANGUAGE_PIECE_LIMIT,&spans);
    if (selected!=MD_CHAT_FOUND || spans.more || !spans.count) return false;

    Discourse discourse={0};
    Entity answer={0};
    RoleConstraint answer_allowed={0};
    bool found=false, answer_source_english=false;
    bool polar_supported=false;
    bool quantity_answer=false;
    unsigned answer_role=0u;
    size_t answer_source_begin=0u, answer_source_end=0u;
    Time answer_time=TIME_NONE;
    bool reason_missing=false;
    bool manner_missing=false;
    char answer_reason[MD_LANGUAGE_PIECE_CAP]={0};
    char answer_manner[MD_LANGUAGE_PIECE_CAP]={0};
    size_t inherited_source_begin=0u;
    bool inherited_source_found=false;
    for (size_t i=0;i<spans.count;++i) {
        MdChatSpan span=spans.spans[i];
        if (span.begin>=span.end || span.end>statement_bytes) return false;
        if ((discourse.count || discourse.saturated) &&
            !md_chat_source_gap_clear(statement,statement_bytes,discourse.source.end,span.begin))
            reset_discourse(&discourse);

        Slice source=slice(statement+span.begin,span.end-span.begin);
        Sentence sentence={0};
        bool source_english=false;
        ReferenceUse used={.sentence_text=statement,.sentence_begin=span.begin};
        const Discourse *context=(discourse.count || discourse.saturated) ? &discourse : NULL;
        if (!parse_document_sentence(source,&grammar,context,false,&source_english,&used,&sentence)) {
            continue;
        }
        Discourse candidate_context=discourse;
        advance_discourse(&candidate_context,&sentence,span,source_english,reference_identity(&used),true,
                          grammar.cross_sentence_role_resolution);
        for (size_t node_index=0;node_index<sentence.count;++node_index) {
            const SentenceNode *node=&sentence.nodes[node_index];
            FactualClauseContext factual_context={0};
            if (node->join!=JOIN_NONE || node->mood!=STATEMENT || node->opaque || node->grouped ||
                !factual_clause_context(&sentence,0,node_index,&factual_context) ||
                !contextual_condition_matches(contextual_question,&factual_context,
                                              &node->clause,&candidate_context)) continue;
            const Clause *candidate=&node->clause;
            Clause inherited_question={0};
            const Clause *current_asked=asked;
            unsigned current_role=role;
            DialogueWhKind current_question_kind=question_kind;
            bool current_time=time_question, current_reason=reason_question, current_manner=manner_question;
            if (inherited_predicate) {
                bool question_english=followup_locale>=0 ? followup->english : source_english;
                if (!contextual_question_fragment(followup->input,question_english,candidate,
                                                  contextual_profile,&inherited_question,&current_role,
                                                  &current_question_kind)) continue;
                current_asked=&inherited_question;
                current_time=current_asked->time_question;
                current_reason=current_asked->reason_question;
                current_manner=current_asked->manner_question;
                if ((current_time && !(contextual_questions & MD_LANGUAGE_CONTEXT_TIME_QUESTION)) ||
                    (current_reason && !(contextual_questions & MD_LANGUAGE_CONTEXT_REASON_QUESTION)) ||
                    (current_manner && !(contextual_questions & MD_LANGUAGE_CONTEXT_MANNER_QUESTION)) ||
                    (current_question_kind==DIALOGUE_WH_QUANTITY &&
                     !(contextual_questions & MD_LANGUAGE_CONTEXT_QUANTITY_QUESTION))) continue;
                if (followup_locale<0) followup_english=question_english;
            }
            if (!current_asked || !same_verb_predicate(candidate->verb,current_asked->verb) ||
                !role_edit_clause_matches(candidate,current_asked,
                                          (current_time || current_reason || current_manner) ? 0u : current_role,
                                          &candidate_context,!polar_question) ||
                (polar_question && (candidate->time!=current_asked->time ||
                                     candidate->adjunct!=current_asked->adjunct ||
                                     candidate->site_topic!=current_asked->site_topic ||
                                     candidate->progressive!=current_asked->progressive ||
                                     candidate->perfect!=current_asked->perfect ||
                                     candidate->state_aspect!=current_asked->state_aspect))) continue;
            if (inherited_predicate) {
                size_t node_source_begin=(size_t)(node->source.text-statement);
                if (inherited_source_found && node_source_begin<=inherited_source_begin) continue;
                inherited_source_begin=node_source_begin;
                inherited_source_found=true;
                found=false;
                answer=(Entity){0};
                answer_allowed=(RoleConstraint){0};
                answer_time=TIME_NONE;
                quantity_answer=false;
                answer_role=0u;
                answer_source_begin=answer_source_end=0u;
                reason_missing=manner_missing=false;
                answer_reason[0]=answer_manner[0]='\0';
            }
            if (polar_question) {
                if (!found && !contextual_answer_span(statement,statement_bytes,node,
                                                       &answer_source_begin,&answer_source_end)) return false;
                bool supported=candidate->negative==current_asked->negative;
                if (found && polar_supported!=supported) return false;
                polar_supported=supported;
                answer_source_english=source_english;
                found=true;
                continue;
            }
            if (current_time) {
                if (candidate->time==TIME_NONE) continue;
                if (found && answer_time!=candidate->time) return false;
                if (!found && !contextual_answer_span(statement,statement_bytes,node,
                                                       &answer_source_begin,&answer_source_end)) return false;
                answer_time=candidate->time;
                answer_source_english=source_english;
                found=true;
                continue;
            }
            if (current_manner) {
                const char *phrase=candidate->manner ?
                    (followup_english ? candidate->manner->en : candidate->manner->ja) : NULL;
                if (!phrase || !*phrase) {
                    if (found) return false;
                    manner_missing=true;
                    continue;
                }
                if (manner_missing) return false;
                if (found && strcmp(answer_manner,phrase)) return false;
                if (!found && !contextual_answer_span(statement,statement_bytes,node,
                                                       &answer_source_begin,&answer_source_end)) return false;
                if (!found) memcpy(answer_manner,phrase,strlen(phrase)+1u);
                found=true;
                continue;
            }
            if (current_reason) {
                size_t reason_node;
                if (!sentence_reason_for(&sentence,0,node_index,&reason_node)) {
                    if (found) return false;
                    reason_missing=true;
                    continue;
                }
                if (reason_missing) return false;
                char phrase[MD_LANGUAGE_PIECE_CAP];
                MdWriter rendered={phrase,0,sizeof phrase,true};
                MdLanguageOptions response_grammar=grammar;
                response_grammar.english=followup_english;
                response_grammar.friendly=false;
                response_grammar.polite=true;
                write_sentence(&rendered,&sentence,reason_node,&response_grammar,JOIN_NONE,true,true,false);
                if (!rendered.ok || !rendered.len) return false;
                if (found && strcmp(answer_reason,phrase)) return false;
                if (!found && !contextual_answer_span(statement,statement_bytes,node,
                                                       &answer_source_begin,&answer_source_end)) return false;
                if (!found) memcpy(answer_reason,phrase,rendered.len+1u);
                answer_source_english=source_english;
                found=true;
                continue;
            }
            if (current_question_kind==DIALOGUE_WH_QUANTITY && !current_role) {
                if (found) return false;
                quantity_answer=true;
                answer_role=0u;
                if (!contextual_answer_span(statement,statement_bytes,node,
                                            &answer_source_begin,&answer_source_end)) return false;
                found=true;
                continue;
            }
            RoleConstraint allowed={0};
            const Entity *entity=dialogue_role_entity(candidate,current_role,&allowed);
            if (!entity) continue;
            if (found) {
                if (current_question_kind==DIALOGUE_WH_QUANTITY) return false;
                if (!same_referent(&answer,entity,candidate_context.identity)) return false;
                continue;
            }
            answer=*entity;
            answer_allowed=allowed;
            answer_source_english=source_english;
            quantity_answer=current_question_kind==DIALOGUE_WH_QUANTITY;
            answer_role=current_role;
            if (!contextual_answer_span(statement,statement_bytes,node,
                                        &answer_source_begin,&answer_source_end)) return false;
            found=true;
        }
        discourse=candidate_context;
    }
    if (!found) return false;
    if (quantity_answer) {
        if (answer_detail) *answer_detail=(MdLanguageContextualAnswer){
            .kind=MD_LANGUAGE_CONTEXTUAL_ANSWER_QUANTITY,.role=answer_role,
            .source_begin=answer_source_begin,.source_end=answer_source_end
        };
        return answer_source_end>answer_source_begin;
    }

    MdWriter writer={out,0,capacity,true};
    if (polar_question) {
        if (answer_detail) *answer_detail=(MdLanguageContextualAnswer){
            .kind=MD_LANGUAGE_CONTEXTUAL_ANSWER_POLAR,.source_begin=answer_source_begin,
            .source_end=answer_source_end,.supported=polar_supported
        };
        if (followup_english) {
            md_write(&writer,polar_supported ?
                     "Yes. The earlier statement matches the question; this checks the conversation, not the fact itself." :
                     "No. The earlier statement does not match the question; this checks the conversation, not the fact itself.");
        } else {
            md_write(&writer,polar_supported ?
                     "はい。会話内の先行発言と質問の内容は一致します。これは発言の照合で、事実の独立確認ではありません。" :
                     "いいえ。会話内の先行発言と質問の内容は一致しません。これは発言の照合で、事実の独立確認ではありません。");
        }
        return writer.ok && writer.len>0;
    }
    if (answer_detail) *answer_detail=(MdLanguageContextualAnswer){
        .kind=MD_LANGUAGE_CONTEXTUAL_ANSWER_TEXT,.source_begin=answer_source_begin,
        .source_end=answer_source_end
    };
    if (reason_question) {
        md_write(&writer,followup_english ? "The stated reason is: " : "文脈に示された理由: ");
        md_write(&writer,answer_reason);
        return writer.ok && writer.len>0;
    }
    if (manner_question) {
        if (followup_english) {
            md_write(&writer,"The stated manner is: ");
            md_write(&writer,answer_manner);
            md_write(&writer,".");
        } else {
            md_write(&writer,"文脈に示された方法は「");
            md_write(&writer,answer_manner);
            md_write(&writer,"」です。");
        }
        return writer.ok && writer.len>0;
    }
    if (time_question) {
        if (answer_time<=TIME_NONE || (size_t)answer_time>=sizeof times/sizeof *times) return false;
        const char *label=followup_english ? times[answer_time].en : times[answer_time].ja;
        if (!label) return false;
        md_write(&writer,label);
        md_write(&writer,followup_english ? "." : "です。");
        return writer.ok && writer.len>0;
    }
    if (!write_dialogue_entity(&writer,&answer,followup_english,true,
                               answer_source_english,answer_allowed)) return false;
    md_write(&writer,followup_english ? "." : "です。");
    return writer.ok && writer.len>0;
}

bool md_language_contextual_answer(const char *statement,size_t statement_bytes,
                                  const char *question,size_t question_bytes,
                                  unsigned contextual_questions,char *out,size_t capacity,
                                  MdLanguageContextualAnswer *answer_detail) {
    if (!out || !capacity) return false;
    out[0]='\0';
    if (answer_detail) *answer_detail=(MdLanguageContextualAnswer){0};
    if (!statement || !statement_bytes || statement_bytes>MD_TEXT_LIMIT ||
        !safe_source(statement,statement_bytes)) return false;
    MdLanguageContextualQuestion *parsed=md_language_contextual_question_open(
        question,question_bytes,contextual_questions);
    if (!parsed) return false;
    bool answered=md_language_contextual_answer_with_question(parsed,statement,statement_bytes,
                                                              NULL,out,capacity,answer_detail);
    md_language_contextual_question_close(parsed);
    return answered;
}

bool md_language_comparison_meaning(const char *source, size_t bytes, MdLanguageMeaning *out) {
    return language_meaning(source,bytes,true,false,false,out);
}

bool md_language_comparison_meaning_with_verb_roles(const char *source, size_t bytes,
                                                    MdLanguageMeaning *out) {
    return language_meaning(source,bytes,true,true,false,out);
}

bool md_language_comparison_meaning_with_verb_profile_refinement(const char *source, size_t bytes,
                                                                  MdLanguageMeaning *out) {
    return language_meaning(source,bytes,true,true,true,out);
}

MdLanguageMeaningMatch md_language_match_meanings(const MdLanguageMeaning *left, const MdLanguageMeaning *right) {
    if (!left || !right || !left->key[0] || !right->key[0] || strcmp(left->key,right->key) ||
        left->qualification_count != right->qualification_count ||
        left->qualification_count > MD_LANGUAGE_MEANING_NOMINALS) return MD_LANGUAGE_MEANING_DIFFERENT;
    bool qualified = false;
    for (size_t i = 0; i < left->qualification_count; ++i) {
        MdLanguageNominalQualification a = left->qualifications[i], b = right->qualifications[i];
        bool number_open = a.number == MEANING_NUMBER_UNSTATED || b.number == MEANING_NUMBER_UNSTATED;
        bool determiner_open = a.determiner_unstated || b.determiner_unstated;
        if ((a.number != b.number && !number_open) || (a.determiner != b.determiner && !determiner_open))
            return MD_LANGUAGE_MEANING_DIFFERENT;
        /* Matching bare non-count terms leaves the same reference form.
           A counted term or a supplied determination requires comparison. */
        qualified |= number_open || (determiner_open &&
                     (a.determiner != b.determiner || a.number != NUMBER_UNSPECIFIED || b.number != NUMBER_UNSPECIFIED));
    }
    return qualified ? MD_LANGUAGE_MEANING_QUALIFIED : MD_LANGUAGE_MEANING_EQUAL;
}

static const MdLanguageOptions observation_grammar = {
    .extended=true,.contextual=true,.semantic_roles=true,.aspectual=true,
    .reader_commas=true,.conditional_inflection=true,.composite_predicates=true
};

bool md_language_observe(const char *source, size_t bytes, const MdLanguageOptions *options,
                         MdLanguageObservation *out) {
    if (!out) return false;
    *out = (MdLanguageObservation){0};
    Slice input;
    MdChatSpan span;
    if (!conversation_utterance(source,bytes,&input,&span)) return false;
    MdLanguageOptions grammar = options ? *options : observation_grammar;
    grammar.observations = true;
    grammar.opaque_nouns = false;
    Sentence sentence;
    bool english;
    if (!parse_bilingual_sentence(input,&grammar,false,&english,&sentence) || sentence.count != 1) return false;
    const SentenceNode *node = &sentence.nodes[0];
    const Clause *c = &node->clause;
    if (node->grouped || node->opaque || c->mood != STATEMENT || c->ability ||
        present(&c->object) || present(&c->location) || present(&c->site) || c->manner ||
        !c->finite_surface.bytes) return false;
    const StateWord *word = c->state_word;
    if (!word && c->predicate) word = state_word(slice(c->predicate->en,strlen(c->predicate->en)));
    if (!word) return false;

    MdLanguageObservationSubject subject = MD_LANGUAGE_SUBJECT_UNSTATED;
    if (c->subject.head.pronoun == &pronouns[P_I]) subject = MD_LANGUAGE_SUBJECT_SPEAKER;
    else if (c->subject.head.pronoun == &pronouns[P_WE]) subject = MD_LANGUAGE_SUBJECT_SPEAKER_GROUP;
    else if (english || present(&c->subject)) return false;
    MdLanguageObservationTense tense = c->tense == PAST ? MD_LANGUAGE_TENSE_PAST :
                                       c->tense == FUTURE ? MD_LANGUAGE_TENSE_FUTURE : MD_LANGUAGE_TENSE_PRESENT;
    *out = (MdLanguageObservation){.subject=subject,.kind=word->kind,.state=word->state,.tense=tense,
        .time=c->time ? times[c->time].ja : NULL,.negative=c->negative,.source_english=english,
        .source=span,.predicate_source=absolute_span(source,c->finite_surface)};
    for (size_t i = 0; i < sizeof(state_words)/sizeof(*state_words); ++i) {
        if (strcmp(state_words[i].state,word->state)) continue;
        out->state_english = state_words[i].adjective.en;
        break;
    }
    Slice subject_source=entity_source(&c->subject);
    if (subject_source.bytes) out->subject_source = absolute_span(source,subject_source);
    if (c->time_surface.bytes) out->time_source = absolute_span(source,c->time_surface);
    return true;
}

bool md_language_observe_dialogue(const char *source, size_t bytes, const MdLanguageOptions *options,
                                  MdLanguageObservation *out) {
    MdLanguageOptions grammar = options ? *options : observation_grammar;
    grammar.interaction_activity = true;
    return md_language_observe(source,bytes,&grammar,out);
}

typedef struct {
    MdLanguageInteractionKind kind;
    MdLanguageObservationSubject subject;
    Tense tense;
    Time time;
    Slice actor, term, counterpart, temporal;
    const char *label, *label_english;
    const char *predicate_id;
    MdLanguageInteractionTopic topic;
    size_t role_count;
    MdLanguageEventRole roles[MD_CHAT_SEMANTIC_ROLE_LIMIT];
    bool negative, ability;
} Interaction;

static MdLanguageObservationSubject dialogue_subject(const Pronoun *pronoun) {
    if (pronoun == &pronouns[P_I]) return MD_LANGUAGE_SUBJECT_SPEAKER;
    if (pronoun == &pronouns[P_WE]) return MD_LANGUAGE_SUBJECT_SPEAKER_GROUP;
    if (pronoun == &pronouns[P_YOU]) return MD_LANGUAGE_SUBJECT_ADDRESSEE;
    return MD_LANGUAGE_SUBJECT_UNSTATED;
}

static bool is_speaker(MdLanguageObservationSubject subject) {
    return subject == MD_LANGUAGE_SUBJECT_SPEAKER || subject == MD_LANGUAGE_SUBJECT_SPEAKER_GROUP;
}

static bool japanese_demonstrative(Slice *term) {
    return consume_prefix(term,"この") || consume_prefix(term,"その") || consume_prefix(term,"あの");
}

static MdLanguageInteractionTopic classified_dialogue_topic(Slice noun, bool english) {
    static const struct {
        const char *singular, *plural, *japanese;
        MdLanguageInteractionTopic kind;
    } words[] = {
        {"feeling","feelings","気持ち",MD_LANGUAGE_TOPIC_STATE},
        {"mood","moods","気分",MD_LANGUAGE_TOPIC_STATE},
        {"emotion","emotions","感情",MD_LANGUAGE_TOPIC_STATE},
        {"sentiment","sentiments","心境",MD_LANGUAGE_TOPIC_STATE},
        {"activity","activities","活動",MD_LANGUAGE_TOPIC_ACTIVITY},
        {"event","events","出来事",MD_LANGUAGE_TOPIC_ACTIVITY}
    };
    for (size_t i = 0; i < sizeof(words)/sizeof(*words); ++i)
        if (english ? folded(noun,words[i].singular) || folded(noun,words[i].plural) :
                      exact(noun,words[i].japanese)) return words[i].kind;
    return MD_LANGUAGE_TOPIC_EXPLICIT;
}

static bool japanese_dialogue_topic(Slice term, MdLanguageInteractionTopic *topic) {
    static const char *const referents[] = {"これ","それ","あれ"};
    static const char *const topics[] = {"話","話題","こと","件","続き"};
    for (size_t i = 0; i < sizeof(referents)/sizeof(*referents); ++i)
        if (exact(term,referents[i])) return true;
    (void)japanese_demonstrative(&term);
    term = trim(term);
    for (size_t i = 0; i < sizeof(topics)/sizeof(*topics); ++i)
        if (exact(term,topics[i])) return true;
    *topic = classified_dialogue_topic(term,false);
    return *topic != MD_LANGUAGE_TOPIC_EXPLICIT;
}

/* A temporal determiner can locate a discourse topic, and a part word can
   select a portion of that topic. The whole phrase remains a reference. */
static bool japanese_dialogue_reference(Slice term, MdLanguageInteractionTopic *topic) {
    static const char *const relative_times[] = {"先ほど","さっき","前"};
    static const char *const parts[] = {"続き","要点","一部"};
    term = trim(term);
    for (size_t i = 0; i < sizeof(parts)/sizeof(*parts); ++i) {
        Slice base = term;
        if (consume_suffix(&base,parts[i]) && consume_suffix(&base,"の")) {
            term = trim(base);
            break;
        }
    }
    MdLanguageInteractionTopic kind = MD_LANGUAGE_TOPIC_ANY;
    bool matched = japanese_dialogue_topic(term,&kind);
    for (size_t at = 1; !matched && at < term.bytes; ++at) {
        if (!particle_at(term,at,"の")) continue;
        Slice reference = trim(slice(term.text,at));
        size_t begin = at+strlen("の");
        Slice described = trim(slice(term.text+begin,term.bytes-begin));
        kind = MD_LANGUAGE_TOPIC_ANY;
        if (!japanese_dialogue_topic(described,&kind)) continue;
        for (size_t i = 1; i < sizeof(times)/sizeof(*times); ++i)
            if (exact(reference,times[i].ja)) matched = true;
        for (size_t i = 0; i < sizeof(relative_times)/sizeof(*relative_times); ++i)
            if (exact(reference,relative_times[i])) matched = true;
    }
    if (matched && topic) *topic = kind;
    return matched;
}

static bool dialogue_verb_available(const Verb *verb, bool english) {
    const unsigned dialogue = VB_DIALOGUE_TALK|VB_DIALOGUE_LISTEN|VB_DIALOGUE_CONTINUE;
    return (verb->flags & dialogue) && (!(verb->flags & VB_ENGLISH_ONLY) || english) &&
           (!(verb->flags & VB_JAPANESE_ONLY) || !english);
}

static bool dialogue_link_matches(const Verb *verb, bool verb_argument_profiles,
                                  bool verb_profile_link_constraints,
                                  bool contextual_verb_profiles, Slice link) {
    Clause clause = {.verb=verb,.verb_argument_profiles=verb_argument_profiles,
                     .verb_profile_link_constraints=verb_profile_link_constraints,
                     .contextual_verb_profiles=contextual_verb_profiles};
    Verb frame = verb_argument_frame(&clause);
    if (frame.object_link && folded(link,frame.object_link)) return true;
    for (size_t i = 0; i < sizeof(argument_relations)/sizeof(*argument_relations); ++i)
        if (argument_relations[i].english && (frame.roles & argument_relations[i].role) &&
            folded(link,argument_relations[i].english))
            return true;
    return false;
}

static bool english_checkin(Slice *words, size_t n, Interaction *out) {
    static const Verb ongoing[] = {{.en="do"},{.en="feel"}};
    if (n < 3 || !folded(words[0],"how") || !folded(words[2],pronouns[P_YOU].en)) return false;
    const Entity addressee = {.head={.pronoun=&pronouns[P_YOU],.plural=true}};
    Tense tense = folded(words[1],copula(&addressee,PAST)) ? PAST : PRESENT;
    bool perfect = folded(words[1],"have");
    if (!perfect && !folded(words[1],copula(&addressee,tense))) return false;
    size_t at = 3;
    Slice term = words[0];
    if (perfect) {
        if (at == n || !folded(words[at],"been") || past_time(out->time)) return false;
        term = words[at++];
    }
    if (at < n) {
        if (at+1 != n) return false;
        bool progress = false;
        for (size_t i = 0; i < sizeof(ongoing)/sizeof(*ongoing); ++i) {
            if (english_form_matches(&ongoing[i],words[at],ENGLISH_FORM_PROGRESSIVE,false)) progress = true;
        }
        if (!progress) return false;
        term = words[at];
    }
    if (future_time(out->time) || (past_time(out->time) && tense != PAST)) return false;
    out->kind = MD_LANGUAGE_INTERACTION_CHECKIN;
    out->subject = MD_LANGUAGE_SUBJECT_ADDRESSEE;
    out->actor = words[2];
    out->term = term;
    out->tense = tense;
    out->label = "近況";
    out->label_english = "wellbeing";
    return true;
}

static bool english_dialogue_reference(Slice *words, size_t n, MdLanguageInteractionTopic *topic) {
    if (n == 1 && (folded(words[0],"it") || folded(words[0],"this") || folded(words[0],"that") ||
                   folded(words[0],"these") || folded(words[0],"those"))) return true;
    Clause grammar = {.extended=true,.contextual=true,.semantic_roles=true,.noun_morphology=true};
    Nominal nominal;
    size_t cursor = 0;
    if (!english_nominal(words,n,&cursor,true,&grammar,&nominal) ||
        cursor != n || (!has_noun(&nominal) && !nominal.pronoun && !nominal.name.bytes)) return false;
    if (topic) *topic = classified_dialogue_topic(nominal.surface,true);
    return true;
}

static bool english_conversation(Slice *words, size_t n, bool question, bool verb_argument_profiles,
                                 bool verb_profile_link_constraints,
                                 bool contextual_verb_profiles, Interaction *out) {
    size_t at = 0, end = n;
    MdLanguageObservationSubject subject = MD_LANGUAGE_SUBJECT_ADDRESSEE;
    bool desire = false;
    Slice actor = {0}, first = words[at];
    Slice contracted = first;
    bool shortened = consume_suffix(&contracted,"'d") || consume_suffix(&contracted,"’d");
    if (shortened && (folded(contracted,pronouns[P_I].en) || folded(contracted,pronouns[P_WE].en))) {
        if (question || n < 4 || !folded(words[1],"like") || !folded(words[2],"to")) return false;
        actor = contracted;
        subject = dialogue_subject(folded(actor,pronouns[P_I].en) ? &pronouns[P_I] : &pronouns[P_WE]);
        at = 3;
        desire = true;
    } else if (folded(first,pronouns[P_I].en) || folded(first,pronouns[P_WE].en)) {
        if (question || n < 4) return false;
        if (folded(words[1],"want") && folded(words[2],"to")) at = 3;
        else if (n >= 5 && folded(words[1],"would") && folded(words[2],"like") &&
                 folded(words[3],"to")) at = 4;
        else return false;
        actor = first;
        subject = dialogue_subject(folded(first,pronouns[P_I].en) ? &pronouns[P_I] : &pronouns[P_WE]);
        desire = true;
    } else if (folded(first,"can") || folded(first,"could") || folded(first,"would")) {
        if (n < 3) return false;
        actor = words[1];
        if (!folded(actor,pronouns[P_YOU].en)) {
            if (folded(first,"would") || !(folded(actor,pronouns[P_I].en) || folded(actor,pronouns[P_WE].en)))
                return false;
            subject = dialogue_subject(folded(actor,pronouns[P_I].en) ? &pronouns[P_I] : &pronouns[P_WE]);
            desire = true;
        }
        at = 2;
    } else if (question) return false;
    if (!desire && folded(words[at],"please")) ++at;
    if (!desire && end > at && folded(words[end-1],"please")) --end;
    if (at >= end || past_time(out->time) || future_time(out->time)) return false;

    Slice predicate = words[at++];
    const Verb *verb = NULL;
    for (size_t i = 0; i < sizeof(contextual_verbs)/sizeof(*contextual_verbs); ++i) {
        const Verb *candidate = &contextual_verbs[i];
        if (!dialogue_verb_available(candidate,true)) continue;
        bool candidate_listening = (candidate->flags & VB_DIALOGUE_LISTEN) != 0u;
        if (candidate_listening == desire || !folded(predicate,candidate->en)) continue;
        verb = candidate;
        break;
    }
    if (!verb) return false;
    if (verb->flags & VB_DIALOGUE_CONTINUE) {
        if (at == end || !folded(words[at],"talking")) return false;
        ++at;
    }
    Slice term = predicate;
    if (at < end) {
        if (at+1 == end || !dialogue_link_matches(verb,verb_argument_profiles,
                verb_profile_link_constraints,contextual_verb_profiles,words[at])) return false;
        ++at;
        if (!english_dialogue_reference(words+at,end-at,&out->topic) && (desire || at+1 != end ||
            (!folded(words[at],pronouns[P_I].object) && !folded(words[at],pronouns[P_WE].object)))) return false;
        term = slice(words[at].text,(size_t)(words[end-1].text-words[at].text)+words[end-1].bytes);
    }
    out->kind = MD_LANGUAGE_INTERACTION_LISTEN;
    out->subject = subject;
    out->actor = actor;
    out->term = term;
    out->label = desire ? "話す" : "聞く";
    out->label_english = desire ? "talk" : "listen";
    return true;
}

static bool english_interaction(Slice whole, const MdLanguageOptions *grammar, Interaction *out) {
    bool question = consume_suffix(&whole,"?");
    if (!question && !consume_suffix(&whole,".")) (void)consume_suffix(&whole,"!");
    Slice tokens[MAX_TOKENS];
    size_t n = english_tokens(whole,tokens), width, at = 0;
    if (!n) return false;
    if (token_time(tokens,n,true,grammar,&width,&out->time)) {
        Slice last = tokens[width-1];
        (void)consume_suffix(&last,",");
        out->temporal = slice(tokens[0].text,(size_t)(last.text-tokens[0].text)+last.bytes);
        at = width;
    } else if (token_time(tokens,n,false,grammar,&width,&out->time)) {
        out->temporal = slice(tokens[n-width].text,(size_t)(tokens[n-1].text-tokens[n-width].text)+tokens[n-1].bytes);
        n -= width;
    }
    return english_checkin(tokens+at,n-at,out) ||
           english_conversation(tokens+at,n-at,question,grammar->verb_argument_profiles,
                                grammar->verb_profile_link_constraints,
                                grammar->contextual_verb_profiles,out);
}

static bool dialogue_japanese_arguments(Slice prefix, const Verb *verb, bool verb_argument_profiles,
                                        bool verb_profile_link_constraints,
                                        bool verb_profile_type_refinement,
                                        bool contextual_verb_profiles, Interaction *out) {
    Clause c = {.verb=verb,.contextual=true,.semantic_roles=true,.aspectual=true,
                .reader_commas=true,.interaction_activity=true,.dialogue_references=true,
                .verb_argument_profiles=verb_argument_profiles,
                .verb_profile_link_constraints=verb_profile_link_constraints,
                .verb_profile_type_refinement=verb_profile_type_refinement,
                .contextual_verb_profiles=contextual_verb_profiles};
    if (!japanese_participants(prefix,NULL,&c) || present(&c.site) || c.manner ||
        (present(&c.location) && c.adjunct != ARG_RECIPIENT))
        return false;
    MdLanguageObservationSubject subject = dialogue_subject(c.subject.head.pronoun);
    if (subject == MD_LANGUAGE_SUBJECT_UNSTATED && present(&c.subject)) return false;
    const ClauseArgument *topic = NULL;
    for (size_t i = 0; i < c.argument_count; ++i)
        if (c.arguments[i].role == ARG_TOPIC) {
            topic = &c.arguments[i];
            break;
        }
    c.object.head.surface = trim(c.object.head.surface);
    if (present(&c.object)) {
        if (c.object.relation != NOMINAL_SIMPLE ||
            (c.object.head.possessor && !is_speaker(dialogue_subject(c.object.head.possessor)))) return false;
        if (c.object.head.opaque) {
            if (!japanese_dialogue_reference(c.interaction_object,&out->topic) &&
                !japanese_dialogue_reference(c.object.head.surface,&out->topic)) return false;
        } else {
            if (!has_noun(&c.object.head) && !c.object.head.pronoun && !c.object.head.name.bytes)
                return false;
            out->topic = classified_dialogue_topic(c.object.head.surface,false);
        }
    }
    if (topic) {
        const Nominal *head = &topic->entity.head;
        if (head->opaque) {
            if (!japanese_dialogue_reference(head->surface,&out->topic)) return false;
        } else if (!has_noun(head) && !head->pronoun && !head->name.bytes) return false;
        else out->topic = classified_dialogue_topic(head->surface,false);
        out->term = head->surface;
    }
    out->subject = subject;
    out->actor = c.interaction_subject;
    out->counterpart = c.interaction_counterpart;
    if (!topic && c.interaction_object.bytes) out->term = c.interaction_object;
    out->time = c.time;
    out->temporal = c.time_surface;
    return true;
}

static bool japanese_checkin(Slice body, bool verb_argument_profiles,
                             bool verb_profile_link_constraints,
                             bool verb_profile_type_refinement,
                             bool contextual_verb_profiles, Interaction *out) {
    Tense tense = PRESENT;
    if (!consume_suffix(&body,"です") && !consume_suffix(&body,"だ")) {
        if (consume_suffix(&body,"でした") || consume_suffix(&body,"だった")) tense = PAST;
    }
    Slice prefix = trim(body);
    bool wellbeing = consume_suffix(&prefix,"元気");
    if (wellbeing) (void)consume_suffix(&prefix,"お");
    else if (!consume_suffix(&prefix,"どう")) return false;
    if (!dialogue_japanese_arguments(prefix,NULL,verb_argument_profiles,
                                     verb_profile_link_constraints,
                                     verb_profile_type_refinement,
                                     contextual_verb_profiles,out) ||
        (out->subject != MD_LANGUAGE_SUBJECT_UNSTATED && out->subject != MD_LANGUAGE_SUBJECT_ADDRESSEE) ||
        (!wellbeing && !out->actor.bytes && !out->time) ||
        future_time(out->time) || (past_time(out->time) && tense != PAST)) return false;
    out->kind = MD_LANGUAGE_INTERACTION_CHECKIN;
    out->subject = MD_LANGUAGE_SUBJECT_ADDRESSEE;
    out->tense = tense;
    out->term = slice(prefix.text+prefix.bytes,body.bytes-prefix.bytes);
    out->label = "近況";
    out->label_english = "wellbeing";
    return true;
}

static bool japanese_conversation(Slice body, bool question, bool verb_argument_profiles,
                                  bool verb_profile_link_constraints,
                                  bool verb_profile_type_refinement,
                                  bool contextual_verb_profiles, Interaction *out) {
    static const char *const benefactive[] = {"くれる","くれます"};
    static const char *const permission[] = {"いい","よい"};
    for (size_t i = 0; i < sizeof(contextual_verbs)/sizeof(*contextual_verbs); ++i) {
        const Verb *verb = &contextual_verbs[i];
        if (!dialogue_verb_available(verb,false)) continue;
        bool listening = (verb->flags & VB_DIALOGUE_LISTEN) != 0u;
        Slice prefix = body;
        char form[96];
        if (question) {
            bool auxiliary = false;
            if (listening) {
                for (size_t j = 0; j < sizeof(benefactive)/sizeof(*benefactive); ++j)
                    if (consume_suffix(&prefix,benefactive[j])) {
                        auxiliary = true;
                        break;
                    }
            } else {
                (void)consume_suffix(&prefix,"です");
                for (size_t j = 0; j < sizeof(permission)/sizeof(*permission); ++j)
                    if (consume_suffix(&prefix,permission[j])) {
                        auxiliary = true;
                        break;
                    }
                auxiliary = auxiliary && consume_suffix(&prefix,"も");
            }
            if (!auxiliary) continue;
            japanese_te_form(form,verb);
            if (!consume_suffix(&prefix,form)) continue;
        } else if (listening) {
            japanese_finite(form,verb,PRESENT,false,false,DIRECTIVE);
            if (!consume_suffix(&prefix,form)) {
                japanese_te_form(form,verb);
                if (!consume_suffix(&prefix,form)) continue;
            }
        } else {
            (void)consume_suffix(&prefix,"です");
            size_t group = verb->conjugation;
            const char *ending = japanese_forms[group].ending;
            size_t stem = strlen(verb->ja)-strlen(ending);
            memcpy(form,verb->ja,stem);
            form[stem] = '\0';
            MdWriter w = {form,stem,sizeof(form),true};
            md_write(&w,japanese_forms[group].i);
            md_write(&w,"たい");
            if (!consume_suffix(&prefix,form)) continue;
        }
        Interaction trial = {0};
        if (!dialogue_japanese_arguments(prefix,verb,verb_argument_profiles,
                                         verb_profile_link_constraints,
                                         verb_profile_type_refinement,
                                         contextual_verb_profiles,&trial) || past_time(trial.time) ||
            future_time(trial.time) || (trial.subject != MD_LANGUAGE_SUBJECT_UNSTATED &&
            (listening ? trial.subject != MD_LANGUAGE_SUBJECT_ADDRESSEE : !is_speaker(trial.subject))) ||
            ((verb->flags & VB_DIALOGUE_CONTINUE) && !trial.term.bytes))
            continue;
        if (!trial.term.bytes) trial.term = slice(prefix.text+prefix.bytes,body.bytes-prefix.bytes);
        trial.kind = MD_LANGUAGE_INTERACTION_LISTEN;
        if (listening) trial.subject = MD_LANGUAGE_SUBJECT_ADDRESSEE;
        trial.label = listening ? "聞く" : "話す";
        trial.label_english = listening ? "listen" : "talk";
        *out = trial;
        return true;
    }
    return false;
}

static bool japanese_interaction(Slice text, bool verb_argument_profiles,
                                 bool verb_profile_link_constraints,
                                 bool verb_profile_type_refinement,
                                 bool contextual_verb_profiles, Interaction *out) {
    bool question = consume_suffix(&text,"？") || consume_suffix(&text,"?");
    if (!question) {
        if (!consume_suffix(&text,"。") && !consume_suffix(&text,"！"))
            (void)consume_suffix(&text,"!");
    }
    if (consume_suffix(&text,"か")) question = true;
    text = trim(text);
    return (question && japanese_checkin(text,verb_argument_profiles,
                                         verb_profile_link_constraints,
                                         verb_profile_type_refinement,
                                         contextual_verb_profiles,out)) ||
           japanese_conversation(text,question,verb_argument_profiles,
                                 verb_profile_link_constraints,
                                 verb_profile_type_refinement,
                                 contextual_verb_profiles,out);
}

static bool next_step_question(Slice q)
{
    q=trim(q);
    if (!consume_suffix(&q,"？") && !consume_suffix(&q,"?")) (void)consume_suffix(&q,"。");
    Slice japanese=q;
    if (consume_suffix(&japanese,"でしょうか") || consume_suffix(&japanese,"ですか") ||
        consume_suffix(&japanese,"か")) {
        (void)consume_suffix(&japanese,"の");
        if (consume_suffix(&japanese,"いい") || consume_suffix(&japanese,"よい") ||
            consume_suffix(&japanese,"良い")) {
            if (consume_suffix(&japanese,"すれば") || consume_suffix(&japanese,"したら") ||
                consume_suffix(&japanese,"れば") || consume_suffix(&japanese,"たら"))
                return japanese.bytes>0;
        }
    }
    Slice words[MAX_TOKENS];
    size_t n=english_tokens(q,words);
    bool wh=folded(words[0],"what") || folded(words[0],"how");
    bool modal=folded(words[1],"should") || folded(words[1],"can");
    if (n>=4u && wh && modal && (folded(words[2],"i") || folded(words[2],"we")))
        return true;
    return n>=6u && (folded(words[0],"can") || folded(words[0],"could") || folded(words[0],"would")) &&
           folded(words[1],"you") && folded(words[2],"help") && folded(words[3],"me");
}

static MdLanguageSemanticRole language_event_role(unsigned role)
{
    switch (role) {
    case ARG_SUBJECT: return MD_LANGUAGE_ROLE_SUBJECT;
    case ARG_DIRECT: return MD_LANGUAGE_ROLE_OBJECT;
    case ARG_RECIPIENT: return MD_LANGUAGE_ROLE_RECIPIENT;
    case ARG_DESTINATION: return MD_LANGUAGE_ROLE_DESTINATION;
    case ARG_INTERLOCUTOR: return MD_LANGUAGE_ROLE_COUNTERPART;
    case ARG_SOURCE: return MD_LANGUAGE_ROLE_SOURCE;
    case ARG_SITE: return MD_LANGUAGE_ROLE_LOCATION;
    case ARG_REASON: return MD_LANGUAGE_ROLE_REASON;
    case ARG_TOPIC: return MD_LANGUAGE_ROLE_TOPIC;
    case ARG_UNRESOLVED: return MD_LANGUAGE_ROLE_UNRESOLVED;
    default: return MD_LANGUAGE_ROLE_UNRESOLVED;
    }
}

const char *md_language_semantic_role_name(MdLanguageSemanticRole role)
{
    static const char *const names[]={
        "主語","対象","受取先","到達先","相手","起点","場所","理由","話題","未確定","時点"
    };
    return (unsigned)role<sizeof names/sizeof *names ? names[role] : NULL;
}

bool md_language_semantic_role_valid(const char *name,size_t bytes)
{
    if (!name || !bytes) return false;
    for (MdLanguageSemanticRole role=MD_LANGUAGE_ROLE_SUBJECT;
         role<=MD_LANGUAGE_ROLE_TIME;role++) {
        const char *canonical=md_language_semantic_role_name(role);
        if (strlen(canonical)==bytes && !memcmp(name,canonical,bytes)) return true;
    }
    return false;
}

static bool language_question_condition_append(
    const MdLanguageContextualQuestion *parsed,const Sentence *sentence,size_t node_index,
    size_t question_bytes,MdChatSpan scope_source,MdLanguageQuestionConditionMeaning *meaning,
    size_t depth,size_t *result)
{
    if (!parsed || !sentence || node_index>=sentence->count || !meaning || !result ||
        depth>=MD_LANGUAGE_CONDITION_NODE_LIMIT ||
        meaning->node_count==MD_LANGUAGE_CONDITION_NODE_LIMIT) return false;
    const SentenceNode *source_node=&sentence->nodes[node_index];
    MdChatSpan source=contextual_question_span(parsed,source_node->source,question_bytes);
    if (source.begin>=source.end || source.end>question_bytes ||
        source.begin<scope_source.begin || source.end>scope_source.end) return false;
    size_t index=meaning->node_count++;
    MdLanguageQuestionConditionNode *node=&meaning->nodes[index];
    *node=(MdLanguageQuestionConditionNode){.kind=MD_LANGUAGE_CONDITION_ATOM,.source=source};
    if (source_node->join==JOIN_AND || source_node->join==JOIN_OR) {
        if (!condition_expression_supported(sentence,node_index,depth) ||
            source_node->first>=sentence->count || source_node->second>=sentence->count) return false;
        node->kind=source_node->join==JOIN_AND ? MD_LANGUAGE_CONDITION_AND : MD_LANGUAGE_CONDITION_OR;
        size_t left=0u,right=0u;
        if (!language_question_condition_append(parsed,sentence,source_node->first,question_bytes,
                                                scope_source,meaning,depth+1u,&left) ||
            !language_question_condition_append(parsed,sentence,source_node->second,question_bytes,
                                                scope_source,meaning,depth+1u,&right)) return false;
        node=&meaning->nodes[index];
        node->left=left;
        node->right=right;
        *result=index;
        return true;
    }
    if (source_node->join!=JOIN_NONE || source_node->mood!=STATEMENT || source_node->opaque)
        return false;
    const Clause *clause=&source_node->clause;
    node->predicate_id=clause->verb && clause->verb->en ? clause->verb->en :
                       clause->predicate && clause->predicate->en ? clause->predicate->en : NULL;
    node->negative=clause->negative;
    for (size_t i=0;i<clause_entity_count(clause);++i) {
        const Entity *entity=clause_entity_const(clause,i);
        unsigned role=clause_entity_role(clause,i);
        if (!role || !present(entity)) continue;
        Slice text=entity_source(entity);
        if (!text.bytes || node->role_count==MD_CHAT_SEMANTIC_ROLE_LIMIT) return false;
        MdChatSpan span=contextual_question_span(parsed,text,question_bytes);
        if (span.begin<source.begin || span.begin>=span.end || span.end>source.end) return false;
        node->roles[node->role_count++]=(MdLanguageQuestionRole){
            .role=language_event_role(role),.source_begin=span.begin,.source_end=span.end
        };
    }
    if (clause->time_surface.bytes) {
        MdChatSpan span=contextual_question_span(parsed,clause->time_surface,question_bytes);
        if (node->role_count==MD_CHAT_SEMANTIC_ROLE_LIMIT ||
            span.begin<source.begin || span.begin>=span.end || span.end>source.end) return false;
        node->roles[node->role_count++]=(MdLanguageQuestionRole){
            .role=MD_LANGUAGE_ROLE_TIME,.source_begin=span.begin,.source_end=span.end
        };
    }
    *result=index;
    return node->predicate_id || node->role_count;
}

static bool language_question_condition_meaning(
    const MdLanguageContextualQuestion *parsed,size_t question_bytes,
    MdLanguageQuestionConditionMeaning *meaning)
{
    *meaning=(MdLanguageQuestionConditionMeaning){0};
    if (!parsed || parsed->condition_scope_count>MD_LANGUAGE_CONDITION_NODE_LIMIT) return false;
    for (size_t i=0;i<parsed->condition_scope_count;++i) {
        const ContextualConditionScope *source_scope=&parsed->condition_scopes[i];
        if (!source_scope->relation_id || source_scope->source.begin>=source_scope->source.end ||
            source_scope->source.end>question_bytes ||
            meaning->scope_count==MD_LANGUAGE_CONDITION_NODE_LIMIT) return false;
        MdLanguageQuestionConditionScope *scope=&meaning->scopes[meaning->scope_count++];
        scope->relation_id=source_scope->relation_id;
        scope->source=source_scope->source;
        if (!source_scope->node) {
            if (!parsed->temporal_condition || parsed->condition_scope_count!=1u ||
                meaning->node_count==MD_LANGUAGE_CONDITION_NODE_LIMIT) return false;
            scope->root=meaning->node_count;
            meaning->nodes[meaning->node_count++]=(MdLanguageQuestionConditionNode){
                .kind=MD_LANGUAGE_CONDITION_ATOM,.source=source_scope->source,
                .roles={{.role=MD_LANGUAGE_ROLE_TIME,
                         .source_begin=source_scope->source.begin,
                         .source_end=source_scope->source.end}},
                .role_count=1u
            };
            continue;
        }
        size_t root=(size_t)(source_scope->node-parsed->followup.sentence.nodes);
        if (!condition_expression_supported(&parsed->followup.sentence,root,0u) ||
            !language_question_condition_append(parsed,&parsed->followup.sentence,root,
                question_bytes,source_scope->source,meaning,0u,&scope->root)) return false;
    }
    return true;
}

static bool contextual_question_condition_meaning_matches(
    const MdLanguageContextualQuestion *question,
    const MdLanguageQuestionConditionMeaning *expected)
{
    if (!question || !expected || !question->source) return false;
    MdLanguageQuestionConditionMeaning actual;
    if (!language_question_condition_meaning(question,strlen(question->source),&actual) ||
        actual.scope_count!=expected->scope_count || actual.node_count!=expected->node_count ||
        expected->scope_count>MD_LANGUAGE_CONDITION_NODE_LIMIT ||
        expected->node_count>MD_LANGUAGE_CONDITION_NODE_LIMIT) return false;
    for (size_t i=0;i<actual.scope_count;++i) {
        const MdLanguageQuestionConditionScope *a=&actual.scopes[i],*e=&expected->scopes[i];
        if (!a->relation_id || !e->relation_id || strcmp(a->relation_id,e->relation_id) ||
            a->source.begin!=e->source.begin || a->source.end!=e->source.end || a->root!=e->root)
            return false;
    }
    for (size_t i=0;i<actual.node_count;++i) {
        const MdLanguageQuestionConditionNode *a=&actual.nodes[i],*e=&expected->nodes[i];
        if (a->kind!=e->kind || a->left!=e->left || a->right!=e->right ||
            ((a->predicate_id==NULL)!=(e->predicate_id==NULL)) ||
            (a->predicate_id && strcmp(a->predicate_id,e->predicate_id)) ||
            a->negative!=e->negative || a->source.begin!=e->source.begin ||
            a->source.end!=e->source.end || a->role_count!=e->role_count ||
            e->role_count>MD_CHAT_SEMANTIC_ROLE_LIMIT) return false;
        for (size_t role=0;role<a->role_count;++role)
            if (a->roles[role].role!=e->roles[role].role ||
                a->roles[role].source_begin!=e->roles[role].source_begin ||
                a->roles[role].source_end!=e->roles[role].source_end) return false;
    }
    return true;
}

bool md_language_question_meaning(const char *question,size_t question_bytes,
                                  unsigned contextual_questions,
                                  MdLanguageQuestionMeaning *meaning)
{
    if (!meaning) return false;
    *meaning=(MdLanguageQuestionMeaning){0};
    MdLanguageContextualQuestion *parsed=md_language_contextual_question_open(
        question,question_bytes,contextual_questions);
    if (!parsed) return false;
    const Clause *asked=parsed->asked_node ? &parsed->asked_node->clause : NULL;
    if (parsed->polar_question && asked && asked->verb && asked->verb->en &&
        (contextual_questions & MD_LANGUAGE_CONTEXT_POLAR_QUESTION)) {
        MdLanguageQuestionMeaning result={
            .predicate_id=asked->verb->en,.polar_question=true,
            .negative=asked->negative,
            .asked_role=MD_LANGUAGE_ROLE_UNRESOLVED,
            .source=absolute_span(parsed->parse_source,parsed->followup.input),
            .condition=parsed->condition
        };
        if (!language_question_condition_meaning(parsed,question_bytes,
                                                  &result.condition_meaning)) {
            md_language_contextual_question_close(parsed);
            return false;
        }
        const Entity *subject=&asked->subject;
        result.referential_subject=subject->head.pronoun || subject->definite_reference ||
                                   subject->head.determiner==DET_DEFINITE ||
                                   subject->head.determiner==DET_THIS ||
                                   subject->head.determiner==DET_THAT;
        bool supported=true;
        for (size_t i=0;i<clause_entity_count(asked);++i) {
            unsigned role=clause_entity_role(asked,i);
            const Entity *entity=clause_entity_const(asked,i);
            if (!role || !present(entity)) continue;
            Slice text=entity_source(entity);
            if (!text.bytes || result.constraint_count==MD_CHAT_SEMANTIC_ROLE_LIMIT) {
                supported=false;
                break;
            }
            MdChatSpan span=contextual_question_span(parsed,text,question_bytes);
            if (span.begin>=span.end || span.end>question_bytes) {
                supported=false;
                break;
            }
            result.constraints[result.constraint_count++]=(MdLanguageQuestionRole){
                .role=language_event_role(role),.source_begin=span.begin,.source_end=span.end
            };
        }
        md_language_contextual_question_close(parsed);
        if (!supported) return false;
        *meaning=result;
        return true;
    }
    unsigned asked_role=0u;
    DialogueWhKind question_kind=DIALOGUE_WH_NONE;
    bool inherited=parsed->inherited_predicate;
    bool role_question=inherited ?
        (contextual_questions & MD_LANGUAGE_CONTEXT_INHERITED_ROLE_QUESTION) &&
            asked &&
            dialogue_inherited_role_question(asked,parsed->contextual_profile,
                parsed->followup_locale>=0 ? parsed->followup.english : !asked->japanese_entry) :
        asked && asked->verb && asked->verb->en &&
            dialogue_question_role_kind(asked,parsed->contextual_profile,!asked->japanese_entry,
                                        &asked_role,&question_kind) && asked_role;
    bool supported=asked && !parsed->polar_question && !parsed->time_question &&
        !parsed->reason_question && !parsed->manner_question && role_question;
    if (!supported) {
        md_language_contextual_question_close(parsed);
        return false;
    }
    MdLanguageQuestionMeaning result={
        .predicate_id=inherited ? NULL : asked->verb->en,
        .inherited_predicate=inherited,
        .asked_role=inherited ? MD_LANGUAGE_ROLE_UNRESOLVED : language_event_role(asked_role),
        .source=absolute_span(parsed->parse_source,parsed->followup.input),
        .condition=parsed->condition
    };
    if (!language_question_condition_meaning(parsed,question_bytes,
                                              &result.condition_meaning)) {
        md_language_contextual_question_close(parsed);
        return false;
    }
    for (size_t i=0;!inherited && i<clause_entity_count(asked);++i) {
        unsigned role=clause_entity_role(asked,i);
        const Entity *entity=clause_entity_const(asked,i);
        if (!role || role==asked_role || !present(entity)) continue;
        Slice text=entity_source(entity);
        if (!text.bytes || result.constraint_count==MD_CHAT_SEMANTIC_ROLE_LIMIT) {
            supported=false;
            break;
        }
        MdChatSpan span=contextual_question_span(parsed,text,question_bytes);
        if (span.begin>=span.end || span.end>question_bytes) {
            supported=false;
            break;
        }
        result.constraints[result.constraint_count++]=(MdLanguageQuestionRole){
            .role=language_event_role(role),.source_begin=span.begin,.source_end=span.end
        };
    }
    md_language_contextual_question_close(parsed);
    if (!supported || (!inherited && !result.predicate_id) || !result.source.end) return false;
    *meaning=result;
    return true;
}

static void language_event_arguments(const char *source,const Clause *clause,MdDialogueEvent *out)
{
    if (clause->verb && clause->verb->en) out->predicate_id=clause->verb->en;
    for (size_t i=0;i<clause_entity_count(clause) && out->role_count<MD_CHAT_SEMANTIC_ROLE_LIMIT;++i) {
        const Entity *entity=clause_entity_const(clause,i);
        unsigned role=clause_entity_role(clause,i);
        Slice entity_text=entity_source(entity);
        if (!entity || !entity_text.bytes || !role) continue;
        MdChatSpan span=absolute_span(source,entity_text);
        if (span.end<=span.begin) continue;
        out->roles[out->role_count++]=(MdLanguageEventRole){language_event_role(role),span};
    }
}

static bool english_copula(Slice word,bool *negative)
{
    static const char *const positive[]={"am","is","are","was","were"};
    static const char *const negative_forms[]={"isn't","aren't","wasn't","weren't"};
    for (size_t i=0;i<sizeof positive/sizeof *positive;++i)
        if (folded(word,positive[i])) { *negative=false; return true; }
    for (size_t i=0;i<sizeof negative_forms/sizeof *negative_forms;++i)
        if (folded(word,negative_forms[i])) { *negative=true; return true; }
    return false;
}

static bool copular_event(const char *source,size_t bytes,MdDialogueEvent *out)
{
    Slice body=trim(slice(source,bytes));
    if (!body.bytes || body.text[body.bytes-1u]=='?' ||
        (body.bytes>=strlen("？") && !memcmp(body.text+body.bytes-strlen("？"),"？",strlen("？"))))
        return false;
    if (!consume_suffix(&body,".") && !consume_suffix(&body,"!") &&
        !consume_suffix(&body,"。") && !consume_suffix(&body,"！")) { }
    body=trim(body);
    if (!body.bytes) return false;

    int locale=md_language_locale_hint(body.text,body.bytes);
    if (locale!=0) {
        for (size_t i=0;i<body.bytes;++i) if ((unsigned char)body.text[i]>=0x80u) return false;
        Slice words[MAX_TOKENS];
        size_t count=english_tokens(body,words), copula_index=count, object_index=count;
        bool negative=false;
        if (count<3u) return false;
        for (size_t i=0;i<count;++i) {
            bool current_negative=false;
            if (!english_copula(words[i],&current_negative)) continue;
            if (copula_index!=count) return false;
            copula_index=i;
            negative=current_negative;
        }
        if (copula_index==0u || copula_index+1u>=count) return false;
        object_index=copula_index+1u;
        if (!negative && object_index<count && folded(words[object_index],"not")) {
            negative=true;
            ++object_index;
        }
        if (object_index>=count) return false;
        for (size_t i=0;i<count;++i)
            if (folded(words[i],"and") || folded(words[i],"or") ||
                folded(words[i],"but") || folded(words[i],"because")) return false;
        Slice subject={body.text,(size_t)(words[copula_index].text-body.text)};
        Slice object={words[object_index].text,
                      (size_t)(words[count-1u].text+words[count-1u].bytes-words[object_index].text)};
        subject=trim(subject); object=trim(object);
        if (!subject.bytes || !object.bytes || subject.bytes>=MD_TEXT_LIMIT || object.bytes>=MD_TEXT_LIMIT)
            return false;
        *out=(MdDialogueEvent){.act=MD_EVENT_ACTIVITY,.focus=absolute_span(source,body),
            .statement=absolute_span(source,body),.predicate=absolute_span(source,words[copula_index]),
            .predicate_id="be",.negative=negative,.english=true,.role_count=2u};
        out->roles[0]=(MdLanguageEventRole){MD_LANGUAGE_ROLE_SUBJECT,absolute_span(source,subject)};
        out->roles[1]=(MdLanguageEventRole){MD_LANGUAGE_ROLE_OBJECT,absolute_span(source,object)};
        return true;
    }

    static const struct { const char *form; bool negative; } endings[]={
        {"ではありませんでした",true},{"ではなかった",true},{"じゃありませんでした",true},
        {"ではありません",true},{"ではないです",true},{"じゃありません",true},
        {"ではない",true},{"じゃない",true},{"でした",false},{"だった",false},
        {"です",false},{"だ",false}
    };
    size_t predicate_begin=body.bytes;
    bool negative=false;
    for (size_t i=0;i<sizeof endings/sizeof *endings;++i) {
        size_t width=strlen(endings[i].form);
        if (width>=body.bytes || memcmp(body.text+body.bytes-width,endings[i].form,width)) continue;
        predicate_begin=body.bytes-width;
        negative=endings[i].negative;
        break;
    }
    if (predicate_begin==body.bytes) return false;
    size_t particle=body.bytes;
    for (size_t at=1u;at+strlen("は")<=predicate_begin;++at) {
        if (!memcmp(body.text+at,"は",strlen("は")) || !memcmp(body.text+at,"が",strlen("が"))) {
            particle=at;
            break;
        }
    }
    if (particle==body.bytes || particle==0u || particle+strlen("は")>=predicate_begin) return false;
    Slice subject=trim(slice(body.text,particle));
    Slice object=trim(slice(body.text+particle+strlen("は"),predicate_begin-particle-strlen("は")));
    if (!subject.bytes || !object.bytes || subject.bytes>=MD_TEXT_LIMIT || object.bytes>=MD_TEXT_LIMIT)
        return false;
    *out=(MdDialogueEvent){.act=MD_EVENT_ACTIVITY,.focus=absolute_span(source,body),
        .statement=absolute_span(source,body),
        .predicate=absolute_span(source,slice(body.text+predicate_begin,body.bytes-predicate_begin)),
        .predicate_id="be",.negative=negative,.english=false,.role_count=2u};
    out->roles[0]=(MdLanguageEventRole){MD_LANGUAGE_ROLE_SUBJECT,absolute_span(source,subject)};
    out->roles[1]=(MdLanguageEventRole){MD_LANGUAGE_ROLE_OBJECT,absolute_span(source,object)};
    return true;
}

bool md_language_event(const char *source, size_t bytes, const MdLanguageOptions *options,
                      MdDialogueEvent *out)
{
    if (!out || !source || bytes>MD_TEXT_LIMIT || !safe_source(source,bytes)) return false;
    *out=(MdDialogueEvent){0};
    MdLanguageOptions grammar=options ? *options : dialogue_grammar();
    ParsedConversationStatement direct={0};
    if (parse_conversation_statement(source,bytes,&grammar,&direct)) {
        const SentenceNode *node=&direct.sentence.nodes[0];
        const Clause *clause=&node->clause;
        if (!node->grouped && !node->opaque && node->mood==STATEMENT && !clause->ambiguous_tense &&
            !clause->ability && !clause->explicit_hypothesis && clause->verb &&
            clause->finite_surface.bytes) {
            out->statement=absolute_span(source,direct.input);
            out->predicate=absolute_span(source,clause->finite_surface);
            out->focus=out->statement;
            language_event_arguments(source,clause,out);
            out->negative=clause->negative;
            out->english=direct.english;
            out->act=MD_EVENT_ACTIVITY;
            return true;
        }
        if (node->mood==QUESTION && next_step_question(direct.input)) {
            out->act=MD_EVENT_FOCUS;
            out->focus=absolute_span(source,direct.input);
            out->statement=out->focus;
            out->english=direct.english;
            return true;
        }
    }
    if (copular_event(source,bytes,out)) return true;
    MdChatResult fragments;
    if (md_chat_select(MD_CHAT_EXTRACT,source,bytes,0,bytes,NULL,0,2,&fragments)!=MD_CHAT_FOUND ||
        fragments.more || !fragments.count || fragments.count>2u) return false;
    bool consult=fragments.count==2u;
    if (consult) {
        out->question=fragments.spans[1];
        if (!next_step_question(slice(source+out->question.begin,out->question.end-out->question.begin))) return false;
    }
    MdChatSpan first=fragments.spans[0];
    Slice statement=trim(slice(source+first.begin,first.end-first.begin));
    if (!consume_suffix(&statement,"。")) (void)consume_suffix(&statement,".");
    if (!statement.bytes) return false;
    out->statement=absolute_span(source,statement);
    out->act=consult ? MD_EVENT_ADVICE : MD_EVENT_ACTIVITY;
    if (!consult && next_step_question(statement)) {
        out->act=MD_EVENT_FOCUS;
        out->focus=out->statement;
        return true;
    }
    ParsedConversationStatement parsed;
    if (parse_conversation_statement(statement.text,statement.bytes,&grammar,&parsed)) {
        const SentenceNode *node=&parsed.sentence.nodes[0];
        const Clause *clause=&node->clause;
        if (!node->grouped && !node->opaque && node->mood==STATEMENT && !clause->ambiguous_tense &&
            !clause->ability && !clause->explicit_hypothesis && clause->verb &&
            clause->finite_surface.bytes) {
            out->predicate=absolute_span(source,clause->finite_surface);
            language_event_arguments(source,clause,out);
            out->focus=out->statement;
            out->negative=clause->negative;
            out->english=parsed.english;
            return true;
        }
    }
    if (consult || !consume_suffix(&statement,"です") || !statement.bytes || statement.bytes>150u) return false;
    /* This is only a possible nominal answer; the core requires a pending focus. */
    for (size_t i=0;i<statement.bytes;++i) {
        unsigned char c=(unsigned char)statement.text[i];
        if (c<128u && !(c==' ' || (c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9'))) return false;
    }
    out->act=MD_EVENT_FOCUS;
    out->focus=absolute_span(source,statement);
    return true;
}

static const SentenceNode *final_direct_clause(const ParsedConversationStatement *parsed,
                                               MdLanguageGrammarProfile profile)
{
    if (!parsed || !parsed->sentence.count ||
        (parsed->sentence.count>1u && profile<MD_LANGUAGE_GRAMMAR_COMPOSITIONAL_CONTEXT))
        return NULL;
    for (size_t i=0;i+1u<parsed->sentence.count;++i) {
        const SentenceNode *prior=&parsed->sentence.nodes[i];
        if (prior->opaque || prior->grouped || prior->mood!=STATEMENT) return NULL;
    }
    const SentenceNode *last=&parsed->sentence.nodes[parsed->sentence.count-1u];
    return last->join==JOIN_NONE && !last->opaque && !last->grouped ? last : NULL;
}

static bool parse_direct_act(const char *source,size_t bytes,const MdLanguageOptions *grammar,
                             MdLanguageGrammarProfile profile,Mood expected,
                             ParsedConversationStatement *out)
{
    if (profile<MD_LANGUAGE_GRAMMAR_COMPOSITIONAL_CONTEXT) {
        ParsedConversationStatement parsed={0};
        if (!parse_conversation_statement(source,bytes,grammar,&parsed)) return false;
        const SentenceNode *node=final_direct_clause(&parsed,profile);
        if (!node || node->mood!=expected) return false;
        if (out) *out=parsed;
        return true;
    }

    MdChatResult pieces;
    MdChatStatus split=md_chat_select(MD_CHAT_EXTRACT,source,bytes,0,bytes,NULL,0,
                                      MD_LANGUAGE_PIECE_LIMIT,&pieces);
    if (split!=MD_CHAT_FOUND || pieces.more || !pieces.count) return false;
    for (size_t i=0;i<pieces.count;++i) {
        MdChatSpan span=pieces.spans[i];
        if (span.begin>=span.end || span.end>bytes) return false;
        ParsedConversationStatement parsed={0};
        if (!parse_conversation_statement(source+span.begin,span.end-span.begin,grammar,&parsed))
            return false;
        const SentenceNode *node=final_direct_clause(&parsed,profile);
        if (!node) return false;
        if (i+1u<pieces.count) {
            if (node->mood!=STATEMENT) return false;
        } else {
            if (node->mood!=expected) return false;
            if (out) *out=parsed;
        }
    }
    return true;
}

bool md_language_directive(const char *source,size_t bytes,MdLanguageGrammarProfile profile,bool *negative)
{
    if (!negative || !source || !bytes || bytes>MD_TEXT_LIMIT || !safe_source(source,bytes))
        return false;
    MdLanguageOptions grammar=dialogue_grammar();
    grammar.grammar_profile=profile;
    ParsedConversationStatement parsed={0};
    if (!parse_direct_act(source,bytes,&grammar,profile,DIRECTIVE,&parsed)) return false;
    const SentenceNode *node=final_direct_clause(&parsed,profile);
    if (!node || !node->clause.verb) return false;
    *negative=node->clause.negative;
    return true;
}

bool md_language_wh_question(const char *source,size_t bytes,MdLanguageGrammarProfile profile,
                             unsigned contextual_questions)
{
    if (!source || !bytes || bytes>MD_TEXT_LIMIT || !safe_source(source,bytes)) return false;
    Slice input=trim(slice(source,bytes));
    if (!input.bytes) return false;
    static const char question_mark[]="\xEF\xBC\x9F";
    static const char *const sentence_end[]={"\xE3\x80\x82","\xEF\xBC\x81"};
    size_t full_question_bytes=sizeof question_mark-1u;
    bool ascii_question=input.text[input.bytes-1u]=='?';
    bool full_question=input.bytes>=full_question_bytes &&
        !memcmp(input.text+input.bytes-full_question_bytes,question_mark,full_question_bytes);
    if (!ascii_question && !full_question) {
        if (input.text[input.bytes-1u]=='.' || input.text[input.bytes-1u]=='!') return false;
        for (size_t i=0;i<sizeof sentence_end/sizeof *sentence_end;++i) {
            size_t end_bytes=strlen(sentence_end[i]);
            if (input.bytes>=end_bytes &&
                !memcmp(input.text+input.bytes-end_bytes,sentence_end[i],end_bytes)) return false;
        }
    }
    size_t copied=input.bytes-(full_question ? full_question_bytes : 0u);
    char *marked=malloc(input.bytes+2u);
    if (!marked) return false;
    memcpy(marked,input.text,copied);
    size_t marked_bytes=copied;
    if (!ascii_question) marked[marked_bytes++]='?';
    marked[marked_bytes]='\0';

    MdLanguageOptions grammar=dialogue_grammar();
    grammar.grammar_profile=profile;
    ParsedConversationStatement parsed={0};
    bool recognized=parse_direct_act(marked,marked_bytes,&grammar,profile,QUESTION,&parsed);
    if (recognized) {
        const SentenceNode *node=final_direct_clause(&parsed,profile);
        const Clause *clause=node ? &node->clause : NULL;
        unsigned role=0;
        recognized=node && ((clause->verb &&
            ((clause->time_question && (contextual_questions & MD_LANGUAGE_CONTEXT_TIME_QUESTION)) ||
             (clause->reason_question && (contextual_questions & MD_LANGUAGE_CONTEXT_REASON_QUESTION)) ||
             (clause->manner_question && (contextual_questions & MD_LANGUAGE_CONTEXT_MANNER_QUESTION)) ||
             dialogue_question_role(clause,profile,&role))) ||
            ((contextual_questions & MD_LANGUAGE_CONTEXT_INHERITED_ROLE_QUESTION) &&
             !dialogue_clause_has_predicate(clause) &&
             dialogue_inherited_role_question(clause,profile,!clause->japanese_entry)));
    }
    free(marked);
    if (!recognized && (contextual_questions & MD_LANGUAGE_CONTEXT_INHERITED_ROLE_QUESTION)) {
        MdLanguageContextualQuestion *followup=md_language_contextual_question_open(source,bytes,
                                                                                    contextual_questions);
        const Clause *clause=followup && followup->asked_node ?
            &followup->asked_node->clause : NULL;
        recognized=followup && (followup->utterance_content ||
            (followup->inherited_predicate &&
             dialogue_inherited_role_question(clause,followup->contextual_profile,
                followup->followup_locale>=0 ? followup->followup.english :
                clause ? !clause->japanese_entry : false)));
        md_language_contextual_question_close(followup);
    }
    return recognized;
}

static void interaction_semantic_roles(const char *source,const Clause *clause,Interaction *out)
{
    MdDialogueEvent event={0};
    language_event_arguments(source,clause,&event);
    out->predicate_id=event.predicate_id;
    out->role_count=event.role_count;
    memcpy(out->roles,event.roles,event.role_count*sizeof event.roles[0]);
}

static bool dialogue_activity(const char *source,Slice input,const MdLanguageOptions *grammar,
                              bool *english,Interaction *out) {
    Sentence sentence;
    if (!parse_language_sentence(input,grammar,true,english,&sentence)) return false;
    const SentenceNode *node = &sentence.nodes[0];
    const Clause *c = &node->clause;
    if (node->opaque && c->interaction_activity && c->finite_surface.bytes &&
        c->mood == STATEMENT && (grammar->interaction_modalities ||
        (!c->negative && !c->ability && c->tense != FUTURE))) {
        Slice term = c->interaction_object.bytes ? c->interaction_object : c->finite_surface;
        *out = (Interaction){.kind=MD_LANGUAGE_INTERACTION_ACTIVITY,
            .subject=dialogue_subject(c->subject.head.pronoun),
            .tense=grammar->interaction_modalities && future_time(c->time) ? FUTURE : c->tense,
            .time=c->time,.negative=c->negative,.ability=c->ability,
            .actor=c->interaction_subject,.term=term,.counterpart=c->interaction_counterpart,
            .temporal=c->time_surface,.topic=MD_LANGUAGE_TOPIC_ACTIVITY};
        interaction_semantic_roles(source,c,out);
        return true;
    }
    if (node->grouped || node->opaque || !c->verb || !c->finite_surface.bytes ||
        c->mood != STATEMENT || c->ambiguous_tense ||
        (!grammar->interaction_modalities &&
         (c->negative || c->ability || c->tense == FUTURE))) return false;
    MdLanguageObservationSubject subject = dialogue_subject(c->subject.head.pronoun);
    const Entity *term = &c->object;
    bool event_subject = c->verb->subject_types != 0 &&
                         !(c->verb->subject_types & ~(MD_SEM_ABSTRACT|MD_SEM_EVENT));
    if (event_subject) {
        term = &c->subject;
        if (!present(term) || (*english && !is_speaker(dialogue_subject(term->head.possessor)))) return false;
    } else {
        if (subject == MD_LANGUAGE_SUBJECT_ADDRESSEE ||
            (subject == MD_LANGUAGE_SUBJECT_UNSTATED && (*english || present(&c->subject)))) return false;
        if (c->verb->subject_types && !(c->verb->subject_types & MD_SEM_PERSON)) return false;
    }
    if (subject == MD_LANGUAGE_SUBJECT_UNSTATED && c->tense != PAST && !c->progressive) return false;
    if (term->relation != NOMINAL_SIMPLE ||
        (term->head.possessor && !is_speaker(dialogue_subject(term->head.possessor))) ||
        term->head.name.bytes) return false;
    Slice term_surface = event_subject ? c->interaction_subject : c->interaction_object;
    *out = (Interaction){.kind=MD_LANGUAGE_INTERACTION_ACTIVITY,.subject=subject,
        .tense=grammar->interaction_modalities && future_time(c->time) ? FUTURE : c->tense,
        .time=c->time,.negative=c->negative,.ability=c->ability,
        .actor=event_subject ? (Slice){0} : c->interaction_subject,
        .term=term_surface.bytes ? term_surface : c->finite_surface,
        .counterpart=c->interaction_counterpart,.temporal=c->time_surface,
        .label=c->verb->ja,.label_english=c->verb->en};
    interaction_semantic_roles(source,c,out);
    return true;
}

bool md_language_interact(const char *source, size_t bytes, const MdLanguageOptions *options,
                          MdLanguageInteraction *out) {
    if (!out) return false;
    *out = (MdLanguageInteraction){0};
    Slice input;
    MdChatSpan span;
    if (!conversation_utterance(source,bytes,&input,&span)) return false;
    MdLanguageOptions grammar = options ? *options : dialogue_grammar();
    grammar.observations = false;
    grammar.opaque_nouns = false;
    grammar.interaction_activity = true;
    Interaction result = {0};
    bool english = false;
    bool recognized = dialogue_activity(source,input,&grammar,&english,&result);
    if (!recognized) {
        result = (Interaction){0};
        english = english_interaction(input,&grammar,&result);
        if (!english && !japanese_interaction(input,grammar.verb_argument_profiles,
                                               grammar.verb_profile_link_constraints,
                                               grammar.verb_profile_type_refinement,
                                               grammar.contextual_verb_profiles,&result)) return false;
    }
    *out = (MdLanguageInteraction){.kind=result.kind,.subject=result.subject,
        .tense=result.tense == PAST ? MD_LANGUAGE_TENSE_PAST :
               result.tense == FUTURE ? MD_LANGUAGE_TENSE_FUTURE : MD_LANGUAGE_TENSE_PRESENT,
        .time=result.time ? times[result.time].ja : NULL,
        .label=result.label,.label_english=result.label_english,.negative=result.negative,
        .ability=result.ability,.source_english=english,.predicate_id=result.predicate_id,
        .source=span,.topic=result.topic,.role_count=result.role_count};
    if (result.role_count>MD_CHAT_SEMANTIC_ROLE_LIMIT) { *out=(MdLanguageInteraction){0}; return false; }
    memcpy(out->roles,result.roles,result.role_count*sizeof result.roles[0]);
    if (result.actor.bytes) out->subject_source = absolute_span(source,result.actor);
    if (result.term.bytes) out->term_source = absolute_span(source,result.term);
    if (result.counterpart.bytes) out->counterpart_source = absolute_span(source,result.counterpart);
    if (result.temporal.bytes) out->time_source = absolute_span(source,result.temporal);
    return true;
}

static bool role_edit_sentence(Sentence *sentence, const Clause *question, unsigned role,
                               const MdLanguageRoleEdit *edit, bool english,
                               const Discourse *discourse, size_t *matches);

static bool transform_partial(MdLanguageOperation operation, const char *source, Slice original,
                              const MdLanguageOptions *options, Discourse *discourse, Sentence *sentence,
                              const MdLanguageRoleEdit *role_edit,
                              const ParsedConversationStatement *role_question, unsigned edited_role,
                              size_t *role_edit_matches, size_t reserved, MdLanguageResult *out, size_t *total) {
    if ((operation != MD_LANGUAGE_TRANSLATE && operation != MD_LANGUAGE_REWRITE) || !sentence) return false;
    if (role_edit && (!role_question || !role_edit_matches)) return false;
    size_t capacity = MD_LANGUAGE_PIECE_LIMIT-out->count-reserved;
    if (capacity < 2) return false;
    bool english;
    MdLanguageOptions structural = *options;
    structural.opaque_nouns = true;
    if (!parse_bilingual_in_context(original,&structural,discourse,false,&english,sentence)) return false;
    const SentenceNode *root = &sentence->nodes[0];
    MdLanguageLink continuation=partial_language_link(root->join,options->partial_disjunctions);
    if (root->grouped || continuation == MD_LANGUAGE_LINK_NONE) return false;

    PartialOperand parts[MD_LANGUAGE_PIECE_LIMIT];
    size_t count = 0;
    if (!collect_operands(sentence,0,root->join,english,(Slice){0},MD_LANGUAGE_LINK_NONE,continuation,
                          parts,&count,capacity)) return false;

    MdLanguageOptions presentation = *options;
    if (options->keep_source_language) presentation.english = english;
    MdLanguagePiece *staged=calloc(MD_LANGUAGE_PIECE_LIMIT,sizeof *staged);
    if (!staged) return false;
    Discourse working = *discourse;
    size_t staged_role_edit_matches=role_edit_matches ? *role_edit_matches : 0u;
    size_t written = 0, unresolved = 0, generated = 0;
    for (size_t i = 0; i < count; ++i) {
        const PartialOperand *part = &parts[i];
        bool operand_english;
        MdLanguagePiece *piece = &staged[i];
        piece->source = absolute_span(source,part->raw);
        piece->leading_link = part->leading_link;
        if (part->connector.bytes) piece->link_source = absolute_span(source,part->connector);
        ReferenceUse used = reference_use(part->raw,piece->source.begin,options,true,piece);
        const Discourse *context = options->discourse && (working.count || working.saturated) ?
                                   &working : NULL;
        const Entity *prior_topic = context ? previous_topic(context,options->contextual_omissions) : NULL;
        Entity prior_topic_copy = prior_topic ? *prior_topic : (Entity){0};
        bool opaque_scope=opaque_translation_scope(operation,part->raw,options,context);
        bool parsed = parse_document_sentence(part->raw,options,context,opaque_scope,&operand_english,&used,sentence) &&
                      operand_english == english && sentence->nodes[0].mood == part->mood;
        bool exact = parsed && sentence_number_supported(sentence,presentation.english);
        if (!exact || piece->term_count) ++unresolved;
        if (!exact) {
            Discourse isolated = {0};
            if (!parse_partial_nominals(operation,part->raw,options,context ? context : &isolated,
                                        &operand_english,&used,sentence,piece) ||
                operand_english != english || sentence->nodes[0].mood != part->mood) {
                piece->term_count = 0;
                advance_document_piece(options,&working,sentence,source,piece->source,english,false,
                                       &prior_topic_copy,&used,piece);
                /* Later clauses cannot reuse context across this unresolved clause. */
                continue;
            }
        }
        if (role_edit && !role_edit_sentence(sentence,&role_question->sentence.nodes[0].clause,
                                             edited_role,role_edit,role_question->english,
                                             &working,&staged_role_edit_matches)) {
            free(staged);
            return false;
        }
        advance_document_piece(options,&working,sentence,source,piece->source,operand_english,true,
                               &prior_topic_copy,&used,piece);
        MdWriter writer = {piece->text,0,sizeof(piece->text),true};
        write_leading_link(&writer,piece->leading_link,presentation.english,false);
        bool omit_subject = !presentation.english && used.subject_inherited;
        write_sentence(&writer,sentence,0,&presentation,JOIN_NONE,
                       piece->leading_link==MD_LANGUAGE_LINK_NONE,true,omit_subject);
        if (!writer.ok || writer.len > 4096-*total-written) { free(staged); return false; }
        written += writer.len;
        ++generated;
        piece->resolved = true;
        piece->analysis_complete = exact && !piece->term_count;
        piece->has_proper_name = sentence_has_proper_name(sentence);
        piece->unexpressed_agent = sentence_unexpressed_agent(sentence);
    }
    if (!generated) { free(staged); return false; }
    for (size_t i = 0; i < count; ++i) out->pieces[out->count++] = staged[i];
    out->unresolved += unresolved;
    *total += written;
    if (options->discourse) *discourse = working;
    if (role_edit_matches) *role_edit_matches=staged_role_edit_matches;
    free(staged);
    return true;
}

static bool parse_role_edit(const MdLanguageRoleEdit *edit, char question_text[MD_LANGUAGE_PIECE_CAP],
                            ParsedConversationStatement *question, unsigned *role) {
    if (!edit || !edit->question || !edit->replacement || !edit->question_length ||
        !edit->replacement_length || edit->question_length >= MD_LANGUAGE_PIECE_CAP-1u ||
        edit->replacement_length >= MD_LANGUAGE_PIECE_CAP ||
        !safe_source(edit->question,edit->question_length) ||
        !safe_source(edit->replacement,edit->replacement_length) ||
        !md_utf8_valid(edit->question,edit->question_length) ||
        !md_utf8_valid(edit->replacement,edit->replacement_length)) return false;
    Slice text=trim(slice(edit->question,edit->question_length));
    if (!text.bytes || text.bytes >= MD_LANGUAGE_PIECE_CAP-1u) return false;
    memcpy(question_text,text.text,text.bytes);
    Slice clean=slice(question_text,text.bytes);
    const char *punctuation[]={".","!","?","。","！","？"};
    bool stripped;
    do {
        stripped=false;
        for (size_t i=0;i<sizeof(punctuation)/sizeof(*punctuation);++i)
            if (consume_suffix(&clean,punctuation[i])) { stripped=true; break; }
        if (stripped) clean=trim(clean);
    } while (stripped);
    size_t length=clean.bytes;
    if (question_text!=clean.text) memmove(question_text,clean.text,length);
    if (!length || length+1u >= MD_LANGUAGE_PIECE_CAP) return false;
    question_text[length++]='?';
    MdLanguageOptions grammar=dialogue_grammar();
    if (!parse_conversation_statement(question_text,length,&grammar,question) ||
        question->sentence.count!=1u || question->sentence.nodes[0].mood!=QUESTION ||
        question->sentence.nodes[0].grouped || question->sentence.nodes[0].opaque ||
        !dialogue_question_role(&question->sentence.nodes[0].clause,
                                MD_LANGUAGE_GRAMMAR_STANDARD,role)) return false;
    return true;
}

static bool role_edit_entity(Slice phrase, bool english, unsigned role, Clause *frame, Entity *out) {
    phrase=trim(phrase);
    while (phrase.bytes && (consume_suffix(&phrase,".") || consume_suffix(&phrase,"!") ||
                            consume_suffix(&phrase,"?") || consume_suffix(&phrase,"。") ||
                            consume_suffix(&phrase,"！") || consume_suffix(&phrase,"？")))
        phrase=trim(phrase);
    if (!phrase.bytes) return false;
    Clause grammar=*frame;
    grammar.japanese_entry=!english;
    if (!english) return japanese_entity(phrase,role!=ARG_SUBJECT,false,&grammar,out);
    Slice terms[MAX_TOKENS];
    size_t count=english_tokens(phrase,terms), cursor=0;
    return count && entity_prefix(terms,count,&cursor,role!=ARG_SUBJECT,&grammar,out) && cursor==count;
}

static bool role_edit_clause_matches(const Clause *candidate, const Clause *question, unsigned edited_role,
                                     const Discourse *discourse,bool match_polarity) {
    if (!dialogue_clause_has_predicate(candidate) ||
        !same_verb_predicate(candidate->verb,question->verb) ||
        candidate->tense!=question->tense ||
        (match_polarity && candidate->negative!=question->negative) ||
        candidate->progressive!=question->progressive ||
        candidate->perfect!=question->perfect || candidate->ability!=question->ability ||
        candidate->predicate!=question->predicate || candidate->quality!=question->quality ||
        candidate->state_word!=question->state_word ||
        candidate->predicative_sense!=question->predicative_sense || candidate->place!=question->place) return false;
    for (size_t i=0;i<clause_entity_count(question);++i) {
        unsigned role=clause_entity_role(question,i);
        const Entity *asked=clause_entity_const(question,i);
        if (!role || role==edited_role || !present(asked)) continue;
        size_t target=clause_entity_count(candidate);
        for (size_t j=0;j<clause_entity_count(candidate);++j)
            if (clause_entity_role(candidate,j)==role) {
                if (target!=clause_entity_count(candidate)) return false;
                target=j;
            }
        if (target==clause_entity_count(candidate)) return false;
        const Entity *actual=clause_entity_const(candidate,target);
        if (asked->head.pronoun && third_person_reference(asked->head.pronoun)) {
            const Referent *referent=compatible_referent(discourse,asked,NULL,
                                                         clause_argument(candidate,target),role);
            if (!referent || !same_referent(&referent->entity,actual,discourse->identity)) return false;
        } else {
            const MdSense *reading=NULL;
            if (!same_referent(asked,actual,IDENTITY_LEGACY) &&
                !matching_description(asked,actual,!question->japanese_entry,
                                     clause_argument(candidate,target),false,&reading)) return false;
        }
    }
    return true;
}

static bool role_edit_sentence(Sentence *sentence, const Clause *question, unsigned role,
                               const MdLanguageRoleEdit *edit, bool english,
                               const Discourse *discourse, size_t *matches) {
    size_t selected=sentence->count;
    for (size_t i=0;i<sentence->count;++i) {
        SentenceNode *node=&sentence->nodes[i];
        /* A partial translation can retain this flag after selecting a concrete verb frame. */
        if (node->join!=JOIN_NONE || node->mood!=STATEMENT || node->grouped ||
            (node->opaque && (!node->clause.verb || !question->verb))) continue;
        if (!role_edit_clause_matches(&node->clause,question,role,discourse,true)) continue;
        selected=i;
        if (++*matches>1u) return false;
    }
    if (selected==sentence->count) return true;
    Clause changed=sentence->nodes[selected].clause;
    size_t index=clause_entity_count(&changed);
    for (size_t i=0;i<clause_entity_count(&changed);++i)
        if (clause_entity_role(&changed,i)==role) {
            if (index!=clause_entity_count(&changed)) return false;
            index=i;
        }
    if (index==clause_entity_count(&changed)) return false;
    Entity replacement={0};
    if (!role_edit_entity(slice(edit->replacement,edit->replacement_length),english,role,&changed,&replacement) ||
        !present(&replacement)) return false;
    *clause_entity(&changed,index)=replacement;
    if (!clause_roles_match(&changed)) return false;
    sentence->nodes[selected].clause=changed;
    return true;
}

typedef struct {
    char question_text[MD_LANGUAGE_PIECE_CAP];
    ParsedConversationStatement question;
} LanguageRoleEditWorkspace;

static MdLanguageStatus language_generate_validated(MdLanguageOperation operation, const char *source, size_t length,
                                                     size_t begin, size_t end, const MdLanguageOptions *options,
                                                     const MdLanguageRoleEdit *role_edit,
                                                     const ParsedConversationStatement *role_question,
                                                     unsigned edited_role, MdLanguageResult *out) {
    bool contextual_draft = options->audience || options->purpose || options->deadline;
    MdChatResult sentences;
    MdChatStatus selected = md_chat_select(MD_CHAT_EXTRACT,source,length,begin,end,NULL,0,
                                           MD_LANGUAGE_PIECE_LIMIT,&sentences);
    if (selected == MD_CHAT_INVALID) return MD_LANGUAGE_INVALID;
    if (selected == MD_CHAT_LIMIT || sentences.more) return MD_LANGUAGE_LIMIT;
    if (selected != MD_CHAT_FOUND) return MD_LANGUAGE_UNSUPPORTED;
    Sentence *sentence = malloc(sizeof *sentence);
    if (!sentence) return MD_LANGUAGE_LIMIT;
    size_t total = 0;
    size_t role_edit_matches=0;
    bool heading = false;
    Discourse discourse = options->discourse_context ? *options->discourse_context : (Discourse){0};
    for (size_t i = 0; i < sentences.count; ++i) {
        MdLanguagePiece *piece = &out->pieces[out->count];
        piece->source = sentences.spans[i];
        Slice original = slice(source+piece->source.begin,piece->source.end-piece->source.begin);
        if ((discourse.count || discourse.saturated) &&
            !md_chat_source_gap_clear(source,length,discourse.source.end,piece->source.begin)) {
            reset_discourse(&discourse);
        }
        const Entity *prior_topic = options->discourse ?
            previous_topic(&discourse,options->contextual_omissions) : NULL;
        Entity prior_topic_copy = prior_topic ? *prior_topic : (Entity){0};
        bool prior_english = discourse.english;
        MdLanguageGreeting greeting=MD_LANGUAGE_GREETING_NEUTRAL;
        bool greeting_english=false;
        bool greeting_sentence=operation==MD_LANGUAGE_TRANSLATE &&
            md_language_greeting(original.text,original.bytes,&greeting,&greeting_english);
        bool target_english=options->keep_source_language ? greeting_english : options->english;
        if (greeting_sentence && greeting_english!=target_english) {
            const char *rendered=md_language_greeting_text(greeting,target_english);
            size_t rendered_bytes=rendered ? strlen(rendered) : 0u;
            if (!rendered || rendered_bytes>=sizeof piece->text || rendered_bytes>4096u-total) {
                free(sentence);
                return MD_LANGUAGE_LIMIT;
            }
            memcpy(piece->text,rendered,rendered_bytes+1u);
            piece->resolved=true;
            piece->analysis_complete=true;
            ++out->count;
            total+=rendered_bytes;
            reset_discourse(&discourse);
            continue;
        }
        bool english_parsed;
        ReferenceUse used = reference_use(original,piece->source.begin,options,
                                          operation == MD_LANGUAGE_TRANSLATE,piece);
        bool opaque_scope=opaque_translation_scope(operation,original,options,&discourse);
        bool known = parse_document_sentence(original,options,&discourse,opaque_scope,
                                             &english_parsed,&used,sentence);
        if (operation == MD_LANGUAGE_TRANSLATE && options->preserve_tense &&
            (!known || !sentence_tense_unambiguous(sentence,0))) {
            free(sentence);
            *out = (MdLanguageResult){0};
            return MD_LANGUAGE_CONSTRAINT;
        }
        if (known && !sentence_number_supported(sentence,
                                                options->keep_source_language ? english_parsed : options->english))
            known = false;
        if (!known) piece->term_count=0u;
        if (!known && options->partial_clauses &&
            transform_partial(operation,source,original,options,&discourse,sentence,
                              role_edit,role_question,edited_role,&role_edit_matches,
                              sentences.count-i-1,out,&total)) {
            continue;
        }
        if (!known && (operation == MD_LANGUAGE_TRANSLATE || operation == MD_LANGUAGE_REWRITE))
            known = parse_partial_nominals(operation,original,options,&discourse,
                                           &english_parsed,&used,sentence,piece);
        if (known && role_edit && (!role_question || !role_edit_sentence(sentence,&role_question->sentence.nodes[0].clause,
                                                         edited_role,role_edit,role_question->english,
                                                         &discourse,&role_edit_matches))) {
            free(sentence);
            *out=(MdLanguageResult){0};
            return MD_LANGUAGE_UNSUPPORTED;
        }
        advance_document_piece(options,&discourse,sentence,source,piece->source,
                               english_parsed,known,
                               &prior_topic_copy,&used,piece);
        ++out->count;
        int source_language = known ? (int)english_parsed : language_hint(original);
        MdLanguageOptions presentation = *options;
        if (options->keep_source_language && source_language >= 0) presentation.english = source_language != 0;
        bool omit_subject = known && !presentation.english && used.subject_inherited;
        const SentenceNode *root = known ? &sentence->nodes[0] : NULL;
        if (known && options->concise && presentation.english &&
            (!options->keep_source_language || prior_english) &&
            (piece->leading_link == MD_LANGUAGE_LINK_AND || piece->leading_link == MD_LANGUAGE_LINK_THEN) &&
            root->join == JOIN_NONE && prior_topic && present(&root->clause.subject) &&
            root->mood == STATEMENT && !root->clause.passive_voice &&
            !root->clause.fronted_site && !root->clause.site_topic && !english_fronted_link(&root->clause) &&
            same_referent(&prior_topic_copy,&root->clause.subject,reference_identity(&used))) {
            omit_subject = true;
            piece->shared_subject = true;
        }
        bool same_language = (int)presentation.english == source_language;
        bool copy_edit = (operation == MD_LANGUAGE_DRAFT && contextual_draft) &&
                         same_language && (!options->polite || known);
        if (options->structured_edits)
            copy_edit = operation == MD_LANGUAGE_DRAFT && contextual_draft && known && same_language &&
                        !options->polite;
        bool can_generate = (known && operation != MD_LANGUAGE_DRAFT) || copy_edit ||
                            (known && operation == MD_LANGUAGE_DRAFT && contextual_draft);
        if (!can_generate) {
            ++out->unresolved;
            continue;
        }
        MdWriter w = {piece->text,0,sizeof(piece->text),true};
        bool adds_heading = operation == MD_LANGUAGE_DRAFT && !heading;
        if (adds_heading) {
            draft_heading(&w,&presentation);
            heading = true;
        }
        bool copies_source = copy_edit && (!known || !options->polite);
        if (!copies_source) write_leading_link(&w,piece->leading_link,presentation.english,
                                              piece->shared_subject);
        if (copies_source) {
            if (operation == MD_LANGUAGE_DRAFT) write_slice(&w,original);
            else polish_space(&w,original);
        } else write_sentence(&w,sentence,0,&presentation,JOIN_NONE,
                              piece->leading_link==MD_LANGUAGE_LINK_NONE,true,omit_subject);
        if (!w.ok || w.len > 4096-total) { free(sentence); return MD_LANGUAGE_LIMIT; }
        if (operation == MD_LANGUAGE_TRANSLATE && options->preserve_names &&
            !sentence_names_preserved(sentence,piece->text,w.len)) {
            free(sentence);
            *out = (MdLanguageResult){0};
            return MD_LANGUAGE_CONSTRAINT;
        }
        total += w.len;
        piece->resolved = true;
        piece->analysis_complete = known && !adds_heading && !piece->term_count &&
                                   !sentence->nodes[0].opaque;
        piece->has_proper_name = known && sentence_has_proper_name(sentence);
        piece->unexpressed_agent = known && sentence_unexpressed_agent(sentence);
        if (piece->term_count || sentence->nodes[0].opaque) ++out->unresolved;
    }
    MdLanguageStatus result_status = out->unresolved ? MD_LANGUAGE_UNSUPPORTED : MD_LANGUAGE_COMPLETE;
    for (size_t i = 0; i < out->count; ++i)
        if (out->pieces[i].resolved && result_status == MD_LANGUAGE_UNSUPPORTED)
            result_status = MD_LANGUAGE_PARTIAL;
    free(sentence);
    out->role_edits=role_edit_matches;
    if (operation == MD_LANGUAGE_TRANSLATE && options->preserve_names &&
        result_status != MD_LANGUAGE_COMPLETE) {
        *out = (MdLanguageResult){0};
        return MD_LANGUAGE_CONSTRAINT;
    }
    return result_status;
}

static MdLanguageStatus language_generate_internal(MdLanguageOperation operation, const char *source, size_t length,
                                                    size_t begin, size_t end, const MdLanguageOptions *options,
                                                    const MdLanguageRoleEdit *role_edit, MdLanguageResult *out) {
    if (!out) return MD_LANGUAGE_INVALID;
    *out = (MdLanguageResult){0};
    if (operation < MD_LANGUAGE_TRANSLATE || operation > MD_LANGUAGE_REWRITE || !options || options->observations ||
        options->draft_literal ||
        !safe_label(options->purpose) || !safe_label(options->audience) || !safe_label(options->deadline) ||
        !source || length > MD_TEXT_LIMIT || !safe_source(source,length)) return MD_LANGUAGE_INVALID;
    LanguageRoleEditWorkspace *workspace=NULL;
    unsigned edited_role=0;
    if (role_edit) {
        if (operation!=MD_LANGUAGE_TRANSLATE) return MD_LANGUAGE_UNSUPPORTED;
        workspace=malloc(sizeof *workspace);
        if (!workspace) return MD_LANGUAGE_LIMIT;
        if (!parse_role_edit(role_edit,workspace->question_text,&workspace->question,&edited_role)) {
            free(workspace);
            return MD_LANGUAGE_UNSUPPORTED;
        }
    }
    MdLanguageStatus status=language_generate_validated(operation,source,length,begin,end,options,role_edit,
                                                        workspace ? &workspace->question : NULL,
                                                        edited_role,out);
    free(workspace);
    return status;
}

MdLanguageStatus md_language_generate(MdLanguageOperation operation, const char *source, size_t length,
                                      size_t begin, size_t end, const MdLanguageOptions *options,
                                      MdLanguageResult *out) {
    return language_generate_internal(operation,source,length,begin,end,options,NULL,out);
}

MdLanguageStatus md_language_rewrite_role(const char *source, size_t length, size_t begin, size_t end,
                                          const MdLanguageOptions *options, const MdLanguageRoleEdit *edit,
                                          MdLanguageResult *out) {
    return language_generate_internal(MD_LANGUAGE_TRANSLATE,source,length,begin,end,options,edit,out);
}

static bool summary_grounding_add(MdLanguageResult *result,const MdChatSpan *ranges,
                                  size_t range_count,MdChatSpan span) {
    if (span.begin>=span.end) return true;
    bool allowed=false;
    for (size_t i=0;i<range_count;++i)
        if (span.begin>=ranges[i].begin && span.end<=ranges[i].end) {
            allowed=true;
            break;
        }
    if (!allowed) return false;
    size_t at=0;
    while (at<result->grounding_count && result->grounding[at].end<span.begin) ++at;
    if (at<result->grounding_count && result->grounding[at].begin<=span.end) {
        MdChatSpan *merged=&result->grounding[at];
        if (span.begin<merged->begin) merged->begin=span.begin;
        if (span.end>merged->end) merged->end=span.end;
        size_t next=at+1u;
        while (next<result->grounding_count && result->grounding[next].begin<=merged->end) {
            if (result->grounding[next].end>merged->end) merged->end=result->grounding[next].end;
            ++next;
        }
        if (next>at+1u) {
            size_t removed=next-at-1u;
            memmove(result->grounding+at+1u,result->grounding+next,
                    (result->grounding_count-next)*sizeof result->grounding[0]);
            result->grounding_count-=removed;
        }
        return true;
    }
    if (result->grounding_count==MD_LANGUAGE_GROUNDING_LIMIT) return false;
    memmove(result->grounding+at+1u,result->grounding+at,
            (result->grounding_count-at)*sizeof result->grounding[0]);
    result->grounding[at]=span;
    ++result->grounding_count;
    return true;
}

MdLanguageStatus md_language_summarize_ranges(const char *source, size_t length,
                                              const MdChatSpan *ranges, size_t range_count,
                                              const char *topic, size_t topic_length,
                                              const MdLanguageOptions *options, MdLanguageResult *out) {
    if (!out) return MD_LANGUAGE_INVALID;
    *out = (MdLanguageResult){0};
    if (!source || length > MD_TEXT_LIMIT || !ranges || !range_count ||
        range_count > MD_LANGUAGE_PIECE_LIMIT ||
        !md_utf8_valid(source,length) || memchr(source,'\0',length) ||
        (!topic && topic_length) || (topic &&
         (topic_length > MD_TEXT_LIMIT || !md_utf8_valid(topic,topic_length) || memchr(topic,'\0',topic_length))) ||
        !options || options->observations || options->draft_literal ||
        (options->semantic_roles && !options->discourse) ||
        !safe_label(options->purpose) || !safe_label(options->audience) || !safe_label(options->deadline) ||
        !safe_source(source,length)) return MD_LANGUAGE_INVALID;

    for (size_t i = 0; i < range_count; ++i)
        if (ranges[i].begin >= ranges[i].end || ranges[i].end > length ||
            (i && ranges[i-1u].end > ranges[i].begin)) return MD_LANGUAGE_INVALID;

    MdChatSummary selection = {0};
    MdChatResult passages = {0};
    for (size_t r = 0; r < range_count; ++r) {
        MdChatSummary local_selection = {0};
        MdChatStatus selected = md_chat_summarize_semantic(source,length,ranges[r].begin,ranges[r].end,
                                                           topic,topic_length,MD_LANGUAGE_PIECE_LIMIT,
                                                           &local_selection);
        if (selected == MD_CHAT_INVALID) return MD_LANGUAGE_INVALID;
        if (selected == MD_CHAT_LIMIT || local_selection.selected.more) return MD_LANGUAGE_LIMIT;
        if (selected == MD_CHAT_FOUND) {
            for (size_t i = 0; i < local_selection.selected.count; ++i) {
                if (selection.selected.count == MD_LANGUAGE_PIECE_LIMIT) return MD_LANGUAGE_LIMIT;
                selection.selected.spans[selection.selected.count++] = local_selection.selected.spans[i];
            }
        } else if (selected != MD_CHAT_NOT_FOUND || !topic_length) {
            return MD_LANGUAGE_UNSUPPORTED;
        }

        MdChatResult local_passages = {0};
        selected = md_chat_select(MD_CHAT_EXTRACT,source,length,ranges[r].begin,ranges[r].end,
                                  NULL,0,MD_LANGUAGE_PIECE_LIMIT,&local_passages);
        if (selected == MD_CHAT_INVALID) return MD_LANGUAGE_INVALID;
        if (selected == MD_CHAT_LIMIT || local_passages.more) return MD_LANGUAGE_LIMIT;
        if (selected == MD_CHAT_FOUND) {
            for (size_t i = 0; i < local_passages.count; ++i) {
                if (passages.count == MD_LANGUAGE_PIECE_LIMIT) return MD_LANGUAGE_LIMIT;
                passages.spans[passages.count++] = local_passages.spans[i];
            }
        } else if (selected != MD_CHAT_NOT_FOUND) {
            return MD_LANGUAGE_UNSUPPORTED;
        }
    }
    if (!selection.selected.count || !passages.count) return MD_LANGUAGE_UNSUPPORTED;

    MdLanguageResult result = {0};
    MdLanguagePiece *piece = &result.pieces[0];
    MdWriter writer = {piece->text,0,sizeof(piece->text),true};
    Discourse discourse = {0};
    MdLanguageOptions presentation = *options;
    bool output_language_known = false, has_output = false, proper_name = false;
    size_t first_source = ranges[0].end, last_source = ranges[0].begin;
    size_t passage_range = 0;
    for (size_t i = 0; i < passages.count; ++i) {
        MdChatSpan span = passages.spans[i];
        while (passage_range < range_count && span.begin >= ranges[passage_range].end) ++passage_range;
        if (passage_range >= range_count || span.begin < ranges[passage_range].begin ||
            span.end > ranges[passage_range].end) return MD_LANGUAGE_INVALID;
        Slice text = slice(source+span.begin,span.end-span.begin);
        bool include = false;
        for (size_t s = 0; s < selection.selected.count; ++s)
            if (selection.selected.spans[s].begin == span.begin &&
                selection.selected.spans[s].end == span.end) {
                include = true;
                break;
            }
        if ((discourse.count || discourse.saturated) &&
            !md_chat_source_gap_clear(source,length,discourse.source.end,span.begin))
            reset_discourse(&discourse);

        Sentence sentence;
        bool source_english = false;
        ReferenceUse used = {.sentence_text=text.text,.sentence_begin=span.begin,
                             .scoped=options->aspectual,.grounded=options->grounded_references,
                             .sense_alignment=options->sense_alignment,
                             .equivalent_labels=options->equivalent_labels};
        if (!parse_document_sentence(text,options,&discourse,false,&source_english,&used,&sentence) ||
            sentence.nodes[0].mood != STATEMENT) {
            if (topic_length && !include) {
                reset_discourse(&discourse);
                continue;
            }
            return MD_LANGUAGE_UNSUPPORTED;
        }
        if (include) {
            if (!summary_grounding_add(&result,ranges,range_count,span) ||
                !summary_grounding_add(&result,ranges,range_count,used.previous) ||
                !summary_grounding_add(&result,ranges,range_count,used.clause) ||
                !summary_grounding_add(&result,ranges,range_count,used.tense_basis))
                return MD_LANGUAGE_UNSUPPORTED;
            if (!output_language_known) {
                if (options->keep_source_language) presentation.english = source_english;
                output_language_known = true;
            }
            if (!sentence_number_supported(&sentence,presentation.english)) return MD_LANGUAGE_UNSUPPORTED;
            compact_repeated_referents(&sentence,&discourse,presentation.english);
            if (has_output) md_write(&writer,presentation.english ? ", and " : "、そして");
            write_sentence(&writer,&sentence,0,&presentation,JOIN_NONE,!has_output,false,false);
            if (!writer.ok) return MD_LANGUAGE_LIMIT;
            if (!has_output) first_source = span.begin;
            if (used.previous.begin < used.previous.end && used.previous.begin < first_source) {
                first_source = used.previous.begin;
                piece->antecedent = used.previous;
            }
            if (span.end > last_source) last_source = span.end;
            proper_name = proper_name || sentence_has_proper_name(&sentence);
            has_output = true;
        }
        if (options->discourse)
            advance_discourse(&discourse,&sentence,span,source_english,reference_identity(&used),true,
                              options->cross_sentence_role_resolution);
    }
    if (!has_output || first_source >= last_source) return MD_LANGUAGE_UNSUPPORTED;
    md_write(&writer,presentation.english ? "." : "。");
    if (!writer.ok) return MD_LANGUAGE_LIMIT;
    piece->source = (MdChatSpan){first_source,last_source};
    piece->resolved = true;
    piece->analysis_complete = true;
    piece->has_proper_name = proper_name;
    result.count = 1;
    *out = result;
    return MD_LANGUAGE_COMPLETE;
}

MdLanguageStatus md_language_summarize(const char *source, size_t length, size_t begin, size_t end,
                                      const char *topic, size_t topic_length,
                                      const MdLanguageOptions *options, MdLanguageResult *out) {
    MdChatSpan range = {begin,end};
    return md_language_summarize_ranges(source,length,&range,1u,topic,topic_length,options,out);
}

