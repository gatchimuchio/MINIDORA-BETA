/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_quant.h"

static const UqRelation relations[]={
 {"年齢","be","時間・年齢",false},{"身長","be","長さ",false},
 {"重量","weigh","質量",false},{"長さ","measure","長さ",false},
 {"幅","measure","長さ",false},{"高さ","measure","長さ",false},
 {"深さ","measure","長さ",false},{"距離","travel","長さ",false},
 {"継続時間","last","時間",false},{"速度","travel","速度",false},
 {"価格","cost","通貨",false},{"得点","score","得点",false},
 {"温度","be","温度",false},{"人口","have","人数",false},
 {"面積","cover","面積",false},{"容量","hold","体積",false},
 {"所有","have","個数",true},{"収集","collect","個数",true},
 {"購入","buy","個数",true},{"販売","sell","個数",true},
 {"受領","receive","個数",true},{"授与","give","個数",true},
 {"製作","make","個数",true},{"獲得","win","個数",true},
 {"喪失","lose","個数",true},{"発見","find","個数",true},
 {"読了","read","個数",true},{"著述","write","個数",true},
 {"訪問","visit","個数",true},{"植樹","plant","個数",true},
 {"配達","deliver","個数",true},{"消費","eat","個数",true},
 {"捕獲","catch","個数",true},{"運搬","carry","個数",true},
 {"修理","repair","個数",true},{"収穫","harvest","個数",true},
 {"完了","complete","個数",true},{"印刷","print","個数",true},
 {"送付","send","個数",true},{"注文","order","個数",true},
 {"建設","build","個数",true},{"救助","rescue","個数",true},
 {"訓練","train","個数",true},{"観測","observe","個数",true},
 {"雇用","hire","個数",true},{"返却","return","個数",true},
 {"使用","use","個数",true},{"保管","store","個数",true},
 {"処理","process","個数",true},{"試験","test","個数",true},
 {"選別","sort","個数",true},{"輸送","transport","個数",true},
 {"搬入","bring","個数",true},{"開封","open","個数",true},
 {"写真撮影","photograph","個数",true},{"描画","draw","個数",true},
 {"歌唱","sing","個数",true},{"支払","pay","個数",true},
 {"寄付","donate","個数",true},{"借用","borrow","個数",true}
};
const UqRelation*uq_relation(const char*key){
 for(size_t i=0;i<sizeof relations/sizeof *relations;i++)
   if(!strcmp(key,relations[i].key))return relations+i;
 return NULL;
}
typedef struct {const char*key,*base,*present,*past;} UqVerb;
static const UqVerb verbs[]={
 {"所有","have","has","had"},{"所有","own","owns","owned"},{"所有","possess","possesses","possessed"},
 {"収集","collect","collects","collected"},{"収集","gather","gathers","gathered"},
 {"購入","buy","buys","bought"},{"購入","purchase","purchases","purchased"},
 {"販売","sell","sells","sold"},{"受領","receive","receives","received"},{"受領","get","gets","got"},
 {"授与","give","gives","gave"},{"製作","make","makes","made"},{"製作","produce","produces","produced"},
 {"獲得","win","wins","won"},{"喪失","lose","loses","lost"},{"発見","find","finds","found"},
 {"読了","read","reads","read"},{"著述","write","writes","wrote"},{"訪問","visit","visits","visited"},
 {"植樹","plant","plants","planted"},{"配達","deliver","delivers","delivered"},
 {"消費","eat","eats","ate"},{"捕獲","catch","catches","caught"},{"運搬","carry","carries","carried"},
 {"修理","repair","repairs","repaired"},{"収穫","harvest","harvests","harvested"},
 {"完了","complete","completes","completed"},{"完了","finish","finishes","finished"},
 {"印刷","print","prints","printed"},{"送付","send","sends","sent"},{"注文","order","orders","ordered"},
 {"建設","build","builds","built"},{"建設","construct","constructs","constructed"},
 {"救助","rescue","rescues","rescued"},{"訓練","train","trains","trained"},
 {"観測","observe","observes","observed"},{"雇用","hire","hires","hired"},
 {"返却","return","returns","returned"},{"使用","use","uses","used"},
 {"保管","store","stores","stored"},{"処理","process","processes","processed"},
 {"試験","test","tests","tested"},{"選別","sort","sorts","sorted"},{"輸送","transport","transports","transported"},
 {"搬入","bring","brings","brought"},{"開封","open","opens","opened"},
 {"写真撮影","photograph","photographs","photographed"},{"描画","draw","draws","drew"},
 {"歌唱","sing","sings","sang"},{"支払","pay","pays","paid"},{"寄付","donate","donates","donated"},
 {"借用","borrow","borrows","borrowed"},{"得点","score","scores","scored"},
 {"重量","weigh","weighs","weighed"},{"価格","cost","costs","cost"},
 {"継続時間","last","lasts","lasted"},{"距離","travel","travels","traveled"},
 {"距離","travel","travels","travelled"},{"距離","walk","walks","walked"},
 {"距離","run","runs","ran"},{"距離","drive","drives","drove"},
 {"面積","cover","covers","covered"},{"容量","hold","holds","held"}
};
const UqRelation*uq_verb(const char*surface,const char**tense){
 for(size_t i=0;i<sizeof verbs/sizeof *verbs;i++){
   const UqVerb*v=verbs+i;
   if(!strcmp(surface,v->base)||!strcmp(surface,v->present)||!strcmp(surface,v->past)){
      if(tense)*tense=!strcmp(surface,v->base)&&!strcmp(surface,v->past)?"未特定":
          !strcmp(surface,v->past)?"過去":!strcmp(surface,v->base)?"基本":"現在";
      return uq_relation(v->key);
   }
 }
 return NULL;
}
static const struct {const char*surface,*key;} props[]={
 {"age","年齢"},{"old","年齢"},{"年齢","年齢"},{"歳","年齢"},{"身長","身長"},{"tall","身長"},{"height","身長"},
 {"weight","重量"},{"weigh","重量"},{"heavy","重量"},{"mass","重量"},{"重量","重量"},{"体重","重量"},
 {"length","長さ"},{"long","長さ"},{"長さ","長さ"},{"width","幅"},{"wide","幅"},{"幅","幅"},
 {"high","高さ"},{"altitude","高さ"},{"elevation","高さ"},{"高さ","高さ"},
 {"depth","深さ"},{"deep","深さ"},{"深さ","深さ"},{"distance","距離"},{"far","距離"},{"距離","距離"},
 {"duration","継続時間"},{"時間","継続時間"},{"継続時間","継続時間"},
 {"speed","速度"},{"fast","速度"},{"速度","速度"},{"price","価格"},{"cost","価格"},{"expensive","価格"},{"価格","価格"},
 {"score","得点"},{"points","得点"},{"得点","得点"},{"temperature","温度"},{"温度","温度"},
 {"population","人口"},{"人口","人口"},{"area","面積"},{"面積","面積"},{"capacity","容量"},{"容量","容量"}
};
const UqRelation*uq_attribute(const char*s){
 for(size_t i=0;i<sizeof props/sizeof *props;i++)if(!strcmp(s,props[i].surface))return uq_relation(props[i].key);
 return NULL;
}
static const struct {const char*word,*key;UqOp op;} ranks[]={
 {"oldest","年齢",UQ_MAX_ACTOR},{"youngest","年齢",UQ_MIN_ACTOR},
 {"older","年齢",UQ_GREATER},{"younger","年齢",UQ_LESS},
 {"tallest","身長",UQ_MAX_ACTOR},{"shortest","身長",UQ_MIN_ACTOR},
 {"taller","身長",UQ_GREATER},{"shorter","身長",UQ_LESS},
 {"heaviest","重量",UQ_MAX_ACTOR},{"lightest","重量",UQ_MIN_ACTOR},
 {"heavier","重量",UQ_GREATER},{"lighter","重量",UQ_LESS},
 {"longest","長さ",UQ_MAX_ACTOR},{"longer","長さ",UQ_GREATER},
 {"widest","幅",UQ_MAX_ACTOR},{"narrowest","幅",UQ_MIN_ACTOR},
 {"wider","幅",UQ_GREATER},{"narrower","幅",UQ_LESS},
 {"highest","高さ",UQ_MAX_ACTOR},{"lowest","高さ",UQ_MIN_ACTOR},
 {"higher","高さ",UQ_GREATER},{"lower","高さ",UQ_LESS},
 {"deepest","深さ",UQ_MAX_ACTOR},{"shallowest","深さ",UQ_MIN_ACTOR},
 {"deeper","深さ",UQ_GREATER},{"shallower","深さ",UQ_LESS},
 {"farthest","距離",UQ_MAX_ACTOR},{"furthest","距離",UQ_MAX_ACTOR},
 {"farther","距離",UQ_GREATER},{"nearer","距離",UQ_LESS},
 {"fastest","速度",UQ_MAX_ACTOR},{"slowest","速度",UQ_MIN_ACTOR},
 {"faster","速度",UQ_GREATER},{"slower","速度",UQ_LESS},
 {"cheapest","価格",UQ_MIN_ACTOR},{"cheaper","価格",UQ_LESS}
};
bool uq_alias_property(const char*s,const UqRelation**rel,UqOp*op){
 for(size_t i=0;i<sizeof ranks/sizeof *ranks;i++)if(!strcmp(s,ranks[i].word)){
   *rel=uq_relation(ranks[i].key);*op=ranks[i].op;return true;
 }return false;
}
static const UqUnit units[]={
 {"年","時間・年齢","years",1},{"メートル","長さ","m",1},
 {"センチメートル","長さ","cm",.01L},{"ミリメートル","長さ","mm",.001L},
 {"キロメートル","長さ","km",1000},{"フィート","長さ","feet",.3048L},
 {"インチ","長さ","inches",.0254L},{"マイル","長さ","miles",1609.344L},
 {"ヤード","長さ","yards",.9144L},{"キログラム","質量","kg",1},
 {"グラム","質量","g",.001L},{"トン","質量","tonnes",1000},
 {"ポンド","質量","pounds",.45359237L},{"オンス","質量","ounces",.028349523125L},
 {"秒","時間","seconds",1},{"分","時間","minutes",60},{"時","時間","hours",3600},
 {"日","時間","days",86400},{"週","時間","weeks",604800},
 {"毎秒メートル","速度","m/s",1},{"毎時キロメートル","速度","km/h",.27777777777777777778L},
 {"毎時マイル","速度","mph",.44704L},{"ドル","通貨","dollars",1},
 {"ユーロ","通貨","euros",1},{"円","通貨","yen",1},{"英ポンド","通貨","GBP",1},
 {"点","得点","points",1},{"人","人数","people",1},{"平方メートル","面積","m²",1},
 {"平方キロメートル","面積","km²",1000000},{"ヘクタール","面積","hectares",10000},
 {"リットル","体積","liters",1},{"ミリリットル","体積","ml",.001L},
 {"摂氏","温度","°C",1}
};
static const struct {const char*label;size_t i;} ua[]={
 {"year",0},{"years",0},{"歳",0},{"年",0},
 {"meter",1},{"meters",1},{"metre",1},{"metres",1},{"m",1},{"メートル",1},
 {"centimeter",2},{"centimeters",2},{"centimetre",2},{"centimetres",2},{"cm",2},{"センチメートル",2},
 {"millimeter",3},{"millimeters",3},{"mm",3},{"ミリメートル",3},
 {"kilometer",4},{"kilometers",4},{"kilometre",4},{"kilometres",4},{"km",4},{"キロメートル",4},
 {"foot",5},{"feet",5},{"ft",5},{"inch",6},{"inches",6},{"mile",7},{"miles",7},{"yard",8},{"yards",8},
 {"kilogram",9},{"kilograms",9},{"kg",9},{"キログラム",9},{"gram",10},{"grams",10},{"g",10},{"グラム",10},
 {"tonne",11},{"tonnes",11},{"pound",12},{"pounds",12},{"lbs",12},{"lb",12},{"ounce",13},{"ounces",13},{"oz",13},
 {"second",14},{"seconds",14},{"秒",14},{"minute",15},{"minutes",15},{"分",15},{"hour",16},{"hours",16},{"時間",16},
 {"day",17},{"days",17},{"日",17},{"week",18},{"weeks",18},{"週間",18},
 {"m/s",19},{"km/h",20},{"kph",20},{"mph",21},{"dollar",22},{"dollars",22},{"USD",22},{"ドル",22},
 {"euro",23},{"euros",23},{"ユーロ",23},{"yen",24},{"円",24},{"gbp",25},{"GBP",25},
 {"point",26},{"points",26},{"点",26},{"people",27},{"person",27},{"inhabitants",27},{"人",27},
 {"m²",28},{"km²",29},{"hectare",30},{"hectares",30},{"liter",31},{"liters",31},{"litre",31},{"litres",31},{"リットル",31},
 {"ml",32},{"milliliter",32},{"milliliters",32},{"ミリリットル",32},{"°C",33},{"摂氏",33}
};
const UqUnit*uq_unit(const char*s){
 for(size_t i=0;i<sizeof ua/sizeof *ua;i++)if(!strcmp(s,ua[i].label))return units+ua[i].i;
 return NULL;
}
