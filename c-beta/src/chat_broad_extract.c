/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 資料の意味検索と回答座標の抽出。語の全一致を要求せず、質問の
 * 主体・述語・限定条件の位置、独立した資料根拠、要求された意味役割を
 * 同時に照合する。検索用の辞書語義共有は事実同一性の主張ではない。
 * この提供器は原文候補と根拠を返すのみ。判断・履歴更新は外部契約。 */
#define BX_WORD 64u
#define BX_QMAX 80u
#define BX_TERMS 32u
#define BX_LIMIT 32768u
#define BX_CACHE 512u
typedef struct { const char *a,*z;char text[BX_WORD],root[BX_WORD];bool capital,number,verb_checked,verb;uint8_t match[BX_TERMS];} BXWord;
typedef struct {size_t a,z;} BXSpan;
typedef struct {BXWord *w;size_t n,cap;BXSpan *s;size_t ns,sc;} BXDoc;
typedef enum {BX_OBJECT,BX_PERSON,BX_OWNER,BX_PLACE,BX_TIME,BX_QUANTITY,BX_AGE,BX_DURATION,BX_REASON,BX_METHOD,BX_ACTION,BX_DESCRIPTION,BX_COLOR,BX_NAME,BX_CLASS,BX_PROPERTY} BXType;
typedef struct {BXWord w[BX_QMAX];size_t n,nt,term[BX_TERMS],first,aux,pivot,head,property;int weight[BX_TERMS];unsigned role[BX_TERMS];LexSenses senses[BX_TERMS];BXType type;bool subject,pron,negative,from,to,list,generic,past,present,modal;} BXQuestion;
typedef struct {int score,quality;BXSpan span,proof;bool valid;} BXResult;
typedef struct {BXResult best,other;} BXRank;
typedef struct {int points,matched,total,pivot,actor,hard,near;size_t first,last;bool pron,negated,modal;} BXAlign;
static bool bx_eq(const char *a,const char *b){return strcmp(a,b)==0;}
static bool bx_in(const char *s,const char *const *v){for(size_t i=0;v[i];i++)if(bx_eq(s,v[i]))return true;return false;}
static bool bx_suffix(const char *s,const char *z){size_t n=strlen(s),k=strlen(z);return n>=k&&!strcmp(s+n-k,z);}
static void bx_root(const char *s,char out[BX_WORD]){
    static const char *const irregular[][2]={
        {"am","be"},{"is","be"},{"are","be"},{"was","be"},{"were","be"},{"been","be"},{"being","be"},{"did","do"},{"does","do"},{"done","do"},{"has","have"},{"had","have"},{"went","go"},{"gone","go"},{"came","come"},{"became","become"},{"got","get"},{"gotten","get"},{"gave","give"},{"given","give"},{"bought","buy"},{"brought","bring"},{"thought","think"},{"taught","teach"},{"took","take"},{"taken","take"},{"made","make"},{"wrote","write"},{"written","write"},{"spoke","speak"},{"spoken","speak"},{"saw","see"},{"seen","see"},{"heard","hear"},{"felt","feel"},{"found","find"},{"lost","lose"},{"left","leave"},{"ran","run"},{"drove","drive"},{"driven","drive"},{"ate","eat"},{"eaten","eat"},{"drank","drink"},{"drunk","drink"},{"met","meet"},{"won","win"},{"sent","send"},{"spent","spend"},{"built","build"},{"sold","sell"},{"told","tell"},{"said","say"},{"knew","know"},{"known","know"},{"wore","wear"},{"worn","wear"},{"sat","sit"},{"stood","stand"},{"held","hold"},{"kept","keep"},{"fell","fall"},{"fallen","fall"},{"caught","catch"},{"slept","sleep"},{"began","begin"},{"begun","begin"},{"grew","grow"},{"grown","grow"},{"chose","choose"},{"chosen","choose"},{"cut","cut"},{"swept","sweep"},{"put","put"},{"paid","pay"},{"hid","hide"},{"hidden","hide"},{"led","lead"},{"struck","strike"},{"broke","break"},{"broken","break"},{"drew","draw"},{"drawn","draw"},{"swam","swim"},{"sang","sing"},{"sung","sing"},{"flew","fly"},{"flown","fly"},{"rose","rise"},{"risen","rise"},{"fought","fight"},{"bit","bite"},{"bitten","bite"},{"children","child"},{"women","woman"},{"men","man"},{"people","person"},{"teeth","tooth"},{"feet","foot"},{"mice","mouse"},{"geese","goose"}
    };
    strcpy(out,s);for(size_t i=0;i<sizeof irregular/sizeof *irregular;i++)if(bx_eq(s,irregular[i][0])){strcpy(out,irregular[i][1]);return;}
    size_t n=strlen(out);if(n>3&&bx_suffix(out,"'s")){out[n-2]=0;n-=2;}
    if(n>4&&bx_suffix(out,"ies")){out[n-3]='y';out[n-2]=0;return;}
    if(n>5&&bx_suffix(out,"ing")){out[n-3]=0;n-=3;}
    else if(n>4&&bx_suffix(out,"ed")){out[n-2]=0;n-=2;if(n>2&&out[n-1]=='i')out[n-1]='y';}
    else if(n>4&&bx_suffix(out,"es")&&(bx_suffix(out,"ches")||bx_suffix(out,"shes")||bx_suffix(out,"sses")||bx_suffix(out,"xes")||bx_suffix(out,"zes"))){out[n-2]=0;return;}
    else if(n>3&&bx_suffix(out,"s")&&!bx_suffix(out,"ss")&&!bx_suffix(out,"us")&&!bx_suffix(out,"is")){out[n-1]=0;return;}
    else return;
    if(n>3&&out[n-1]==out[n-2]&&strchr("bdgmnprt",out[n-1]))out[n-1]=0;
}
static bool bx_aux(const char *s){static const char*const a[]={"be","am","is","are","was","were","been","being","do","does","did","have","has","had","will","would","shall","should","can","could","may","might","must","ought","isn't","aren't","wasn't","weren't","didn't","don't","doesn't","can't","couldn't","won't","wouldn't","hasn't","haven't","hadn't",NULL};return bx_in(s,a);}
static bool bx_cop(const char *s){static const char*const a[]={"be","am","is","are","was","were","been","being","become","became","seem","seemed","feel","felt","look","looked","remain","remained","appear","appeared",NULL};return bx_in(s,a);}
static bool bx_pron(const char *s){static const char*const a[]={"i","me","my","mine","you","your","yours","he","him","his","she","her","hers","it","its","they","them","their","theirs","we","us","our","ours","myself","yourself","himself","herself","itself","themselves","ourselves","this","that","these","those","someone","something","everyone","anyone","nobody","nothing",NULL};return bx_in(s,a);}
static bool bx_prep(const char *s){static const char*const a[]={"in","on","at","to","from","of","for","by","with","without","under","over","near","beside","behind","between","before","after","around","across","along","through","into","onto","toward","towards","among","inside","outside","above","below","about","until","during","against","upon","since","off","out","within","throughout","past","via","per","as","than","beyond","despite","including","except",NULL};return bx_in(s,a);}
static bool bx_det(const char *s){static const char*const a[]={"a","an","the","this","that","those","these","each","every","some","any","all","both","another","other","such","several","many","much","few","little","no","more","most","either","neither",NULL};return bx_in(s,a);}
static bool bx_conj(const char *s){static const char*const a[]={"and","or","but","yet","nor","so","because","although","though","while","whereas","if","unless","when","where","whether","which","who","whom","whose","that","once","however","therefore","thus","then",NULL};return bx_in(s,a);}
static bool bx_qual(const char *s){static const char*const a[]={"very","just","only","even","still","too","again","really","also","always","often","usually","sometimes","never","exactly","nearly","neither","rather","quite","perhaps","maybe","almost","already","recently","actually","merely",NULL};return bx_in(s,a);}
static bool bx_stop(const char *s){static const char*const a[]={"what","which","who","whom","whose","where","when","why","how","many","much","there","here","please","according","passage","text","paragraph","story","question","answer","tell","me","not","yes","no","ago","both","each","then","also","does","did","would",NULL};return bx_in(s,a)||bx_aux(s)||bx_pron(s)||bx_prep(s)||bx_det(s)||bx_conj(s)||bx_qual(s);}
static bool bx_neg(const char *s){return bx_eq(s,"not")||bx_eq(s,"never")||bx_eq(s,"no")||bx_eq(s,"without")||bx_suffix(s,"n't");}
static bool bx_modal(const char *s){static const char*const a[]={"if","unless","would","could","might","may","possible","probably","wish","wished","hoped","supposed","imagined","planned","wanted","tried","wants","want","hopes","hope","tries","try","attempted","attempt","intended","intend","proposed","propose","expected","expect","considered","consider",NULL};return bx_in(s,a);}
static bool bx_time(const char *s){static const char*const a[]={"monday","tuesday","wednesday","thursday","friday","saturday","sunday","january","february","march","april","may","june","july","august","september","october","november","december","spring","summer","autumn","fall","winter","morning","afternoon","evening","night","midnight","noon","dawn","dusk","today","tomorrow","yesterday","week","month","year","day","hour","minute","second","century","decade","a.m","p.m","am","pm","later","earlier","sunday",NULL};return bx_in(s,a);}
static bool bx_month(const char*s){static const char*const a[]={"january","february","march","april","may","june","july","august","september","october","november","december",NULL};return bx_in(s,a);}
static bool bx_title(const char*s){static const char*const a[]={"mr","mrs","ms","miss","dr","prof","professor","sir","lord","lady","saint","st","king","queen","prince","princess","captain","president","general","doctor","minister","coach","judge","reverend","senator",NULL};return bx_in(s,a);}
static bool bx_num(const BXWord*w){static const char*const a[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty","thirty","forty","fifty","sixty","seventy","eighty","ninety","hundred","thousand","million","billion","dozen","half","quarter","couple","single","first","second","third","fourth","fifth",NULL};return w->number||bx_in(w->text,a);}
static bool bx_unit(const char*s){static const char*const a[]={"year","month","week","day","hour","minute","second","century","decade","kilometer","kilometre","meter","metre","mile","yard","foot","inch","pound","ounce","kilogram","gram","dollar","euro","cent","percent","age","degree","gallon","liter","litre","cup","ton","tonne","mph","km","cm","mm","kg","lb","m","ft","million","billion",NULL};return bx_in(s,a);}
static bool bx_color(const char*s){static const char*const a[]={"red","green","blue","yellow","orange","black","white","pink","purple","brown","gray","grey","gold","golden","silver","violet","indigo","turquoise","beige","cream","maroon","navy","tan","scarlet","crimson","lavender","magenta","multicolored",NULL};return bx_in(s,a);}
static bool bx_place_word(const char*s){static const char*const a[]={"place","city","town","village","country","territory","state","province","region","district","county","street","avenue","road","lane","house","apartment","home","hotel","room","building","hall","park","forest","woods","river","lake","ocean","sea","beach","island","mountain","hill","valley","field","garden","school","college","university","hospital","church","temple","station","airport","port","harbor","market","shop","store","restaurant","museum","theater","theatre","office","factory","farm","camp","cave","bridge","library","kitchen","bedroom","bathroom","yard","land","ground","table","desk","floor","shelf","inside","outside","abroad","here","there","world","capital","continent","area","site","venue","location","headquarters",NULL};return bx_in(s,a);}
static bool bx_person_word(const char*s){static const char*const a[]={"person","man","woman","boy","girl","child","father","mother","brother","sister","wife","husband","uncle","aunt","cousin","son","daughter","friend","neighbor","neighbour","teacher","student","doctor","nurse","lawyer","worker","farmer","driver","pilot","captain","king","queen","prince","princess","servant","soldier","officer","police","judge","author","writer","artist","singer","actor","player","coach","scientist","engineer","president","director","manager","minister","leader","owner","guest","customer","shopkeeper","clerk","stranger","gentleman","lady","crowd","team","family","group","people","committee","company","organization","government","agency","society",NULL};return bx_in(s,a);}
static bool bx_motion(const char*s){static const char*const a[]={"go","come","travel","leave","arrive","return","visit","move","fly","drive","walk","run","ride","sail","cross","head","reach","enter","depart","escape","journey","wander","jump","climb","carry","take","bring","send","transfer","live","reside","stay","locate","settle","stand","sit","lie","hide","find","meet","work","happen","occur","born",NULL};return bx_in(s,a);}
static bool bx_adverb(const char*s){return bx_qual(s)||(strlen(s)>4&&bx_suffix(s,"ly"));}
static bool bx_wordchar(unsigned char c){return isalnum(c)||c>=128;}
static bool bx_next(const char **p,BXWord*w){
    const char*s=*p;while(*s&&!bx_wordchar((unsigned char)*s))s++;if(!*s){*p=s;return false;}
    memset(w,0,sizeof *w);w->a=s;w->capital=isupper((unsigned char)*s)!=0;w->number=isdigit((unsigned char)*s)!=0;
    size_t n=0;while(*s){unsigned char c=(unsigned char)*s;if(!bx_wordchar(c)&&!((c=='\''||c=='-')&&bx_wordchar((unsigned char)s[1]))&&!(w->number&&(c=='.'||c==','||c==':'||c=='/')&&isdigit((unsigned char)s[1])))break;if(n+1<BX_WORD)w->text[n++]=(char)tolower(c);s++;}
    w->text[n]=0;w->z=s;*p=s;bx_root(w->text,w->root);return true;
}
static bool bx_gap(const BXWord*a,const BXWord*b,const char*marks){for(const char*p=a->z;p<b->a;p++)if(strchr(marks,*p))return true;return false;}
static bool bx_period(const BXWord*a,const BXWord*b){if(bx_gap(a,b,"!?;\r\n"))return true;return bx_gap(a,b,".")&&!bx_title(a->text)&&strlen(a->text)>1&&!(bx_month(a->text)&&b->number);}
static bool bx_span_append(BXDoc*d,size_t a,size_t z){if(a>=z)return true;if(d->ns==d->sc){size_t n=d->sc?d->sc*2:32;BXSpan*v=realloc(d->s,n*sizeof *v);if(!v)return false;d->s=v;d->sc=n;}d->s[d->ns++]=(BXSpan){a,z};return true;}
static bool bx_document(const char*body,BXDoc*d){const char*p=body;BXWord w;size_t a=0;while(d->n<BX_LIMIT&&bx_next(&p,&w)){if(d->n==d->cap){size_t n=d->cap?d->cap*2:128;BXWord*v=realloc(d->w,n*sizeof *v);if(!v)return false;d->w=v;d->cap=n;}if(d->n&&(bx_period(d->w+d->n-1,&w)||d->n-a>=140)){if(!bx_span_append(d,a,d->n))return false;a=d->n;}d->w[d->n++]=w;}return bx_span_append(d,a,d->n);}
static bool bx_verb(const Knowledge*k,BXWord*w){
    if(w->verb_checked)return w->verb;
    w->verb_checked=true;
    if(bx_aux(w->text)||bx_cop(w->text)){w->verb=true;return true;}
    if(w->capital||w->number||bx_stop(w->text))return false;
    if(bx_suffix(w->text,"ed")||bx_suffix(w->text,"ing")||(!bx_eq(w->root,w->text)&&!bx_suffix(w->text,"s"))||bx_motion(w->root)){w->verb=true;return true;}
    w->verb=k&&k->lexicon&&lexical_verb_known(k,w->text,LX_BASE|LX_THIRD|LX_PAST|LX_PART|LX_ING);return w->verb;
}
static bool bx_stem_match(const BXWord*a,const BXWord*b){
    if(bx_eq(a->text,b->text)||bx_eq(a->root,b->root))return true;
    size_t n=strlen(a->root),m=strlen(b->root);return n>=3&&m>=3&&((n==m+1&&a->root[n-1]=='e'&&!strncmp(a->root,b->root,m))||(m==n+1&&b->root[m-1]=='e'&&!strncmp(a->root,b->root,n)));
}
/* Common paraphrase neighborhoods are anchors for search, not claims that
 * all their members are equivalent in every sense. Typed slots and source
 * syntax still constrain the answer. */
static bool bx_neighbors(const char*a,const char*b){
    static const char*const groups[][9]={{"buy","purchase","acquire","obtain",NULL},{"speak","talk","say","tell","mention","state",NULL},{"start","begin","commence","originate",NULL},{"finish","end","complete","conclude",NULL},{"live","reside","dwell","inhabit","stay","residence","remain",NULL},{"arrive","reach","get","come",NULL},{"leave","depart","go","exit",NULL},{"travel","journey","trip","visit","go","come","depart",NULL},{"make","create","produce","construct","build","form","establish",NULL},{"die","perish","decease","death",NULL},{"kill","slay","murder",NULL},{"see","view","observe","notice","watch",NULL},{"find","discover","locate","detect",NULL},{"have","own","possess","hold",NULL},{"give","provide","offer","present","deliver","supply","hand",NULL},{"take","collect","receive","accept","obtain",NULL},{"help","assist","aid","support",NULL},{"ask","question","request","inquire",NULL},{"reply","respond","answer",NULL},{"write","compose","author","pen",NULL},{"job","work","occupation","profession","employ","career",NULL},{"change","alter","modify","transform","convert",NULL},{"repair","fix","mend","restore",NULL},{"hurt","harm","injure","damage",NULL},{"like","enjoy","love","favor","prefer",NULL},{"fear","afraid","scare","frighten","terrify",NULL},{"sad","unhappy","sorrow","upset","miserable",NULL},{"happy","glad","pleased","joyful","delight",NULL},{"large","big","great","huge","enormous",NULL},{"small","little","tiny","miniature",NULL},{"child","kid","youngster","offspring",NULL},{"car","automobile","vehicle","motorcar",NULL},{"house","home","residence","dwelling",NULL},{"city","town","municipality","metropolis",NULL},{"book","novel","volume","publication",NULL},{"name","call","title","label","designate",NULL},{"birth","born","bear",NULL},{"reason","cause","motive","purpose",NULL},{"result","effect","consequence","outcome",NULL},{"kind","type","sort","class","category","variety",NULL},{"food","meal","dish","eat",NULL},{"year","annual","annually",NULL},{"first","initial","beginning","earliest",NULL},{"last","final","end","latest",NULL},{"occur","happen","takeplace",NULL},{"announce","declare","proclaim","report",NULL},{"marry","wed","marriage","wedding",NULL},{"teach","instruct","educate","train",NULL},{"learn","study","discover","understand",NULL},{"select","choose","pick","elect",NULL},{"use","utilize","employ","apply",NULL},{"send","dispatch","mail","transmit",NULL},{"bring","carry","transport","convey",NULL},{"call","telephone","phone","ring",NULL},{"look","appear","seem","resemble",NULL},{"move","relocate","shift","transfer",NULL},{"invent","devise","create","design",NULL},{"show","display","exhibit","demonstrate",NULL},{"attack","assault","strike","hit",NULL},{"protect","guard","defend","shelter",NULL}};
    char ae[BX_WORD],be[BX_WORD];strcpy(ae,a);strcpy(be,b);
    size_t an=strlen(ae),bn=strlen(be);if(an+1<BX_WORD){ae[an]='e';ae[an+1]=0;}if(bn+1<BX_WORD){be[bn]='e';be[bn+1]=0;}
    for(size_t i=0;i<sizeof groups/sizeof *groups;i++)if((bx_in(a,groups[i])||bx_in(ae,groups[i]))&&(bx_in(b,groups[i])||bx_in(be,groups[i])))return true;
    return false;
}
static bool bx_sense_match(const LexSenses*a,const LexSenses*b){if(!a->n||!b->n||a->limited||b->limited||a->n>32||b->n>32)return false;for(size_t i=0;i<a->n;i++)for(size_t j=0;j<b->n;j++)if(a->id[i]==b->id[j])return true;return false;}
static bool bx_wh(const char*s){static const char*const a[]={"who","whom","whose","what","which","where","when","why","how",NULL};return bx_in(s,a);}
static bool bx_generic(const char*s){static const char*const a[]={"do","happen","occur","take","place","thing","make","be","what","say","tell",NULL};return bx_in(s,a);}
static bool bx_desc(const char*s){static const char*const a[]={"like","feel","look","describe","description","characteristic","condition","appearance","personality","state","quality",NULL};return bx_in(s,a);}
static bool bx_property(const char*s){static const char*const a[]={"job","profession","occupation","nationality","language","religion","material","size","height","width","weight","length","speed","price","cost","shape","gender","sex","number","age","favorite","favourite","role","position","rank","species","breed","status","capital","address","distance","mass","temperature","pressure","volume","density","diameter","circumference","area","capacity","voltage","current","resistance","frequency","humidity","depth","altitude","salary","income","population","strength","thickness","hardness",NULL};return bx_in(s,a);}
static bool bx_class(const char*s){static const char*const a[]={"kind","type","sort","class","category","variety","species","breed",NULL};return bx_in(s,a);}
static bool bx_parse(const Knowledge*k,const char*qtext,BXQuestion*q){
    while(q->n<BX_QMAX&&bx_next(&qtext,q->w+q->n))q->n++;
    q->first=0;q->aux=q->pivot=q->head=q->property=SIZE_MAX;
    while(q->first<q->n&&!bx_wh(q->w[q->first].text)){if(q->first>4)return false;q->first++;}
    if(q->first==q->n||q->first+1>=q->n)return false;
    size_t f=q->first;const char*wh=q->w[f].text;const char*second=q->w[f+1].text;
    q->type=BX_OBJECT;
    if(bx_eq(wh,"who")||bx_eq(wh,"whom"))q->type=BX_PERSON;
    else if(bx_eq(wh,"whose"))q->type=BX_OWNER;
    else if(bx_eq(wh,"where"))q->type=BX_PLACE;
    else if(bx_eq(wh,"when"))q->type=BX_TIME;
    else if(bx_eq(wh,"why"))q->type=BX_REASON;
    else if(bx_eq(wh,"how")){
        q->type=BX_METHOD;
        if(bx_eq(second,"many")||bx_eq(second,"much")||bx_eq(second,"often"))q->type=BX_QUANTITY;
        else if(bx_eq(second,"old"))q->type=BX_AGE;
        else if(bx_eq(second,"long"))q->type=BX_DURATION;
        else if(bx_eq(second,"far")||bx_eq(second,"fast")||bx_eq(second,"tall")||bx_eq(second,"wide")||bx_eq(second,"deep")||bx_eq(second,"high")||bx_eq(second,"heavy"))q->type=BX_QUANTITY;
    }else{
        if(bx_eq(second,"year")||bx_eq(second,"time")||bx_eq(second,"date")||bx_eq(second,"day")||bx_eq(second,"month"))q->type=BX_TIME;
        else if(bx_eq(second,"place")||bx_eq(second,"city")||bx_eq(second,"country")||bx_eq(second,"town")||bx_eq(second,"location"))q->type=BX_PLACE;
        else if(bx_eq(second,"person")||bx_eq(second,"man")||bx_eq(second,"woman")||bx_eq(second,"individual"))q->type=BX_PERSON;
        else if(bx_eq(second,"reason")||bx_eq(second,"purpose"))q->type=BX_REASON;
        else if(bx_eq(second,"color")||bx_eq(second,"colour"))q->type=BX_COLOR;
        else if(bx_eq(second,"name")||bx_eq(second,"title"))q->type=BX_NAME;
        else if(bx_class(second))q->type=BX_CLASS;
        else if(bx_property(second))q->type=BX_PROPERTY;
        else if(bx_eq(second,"happened")||bx_eq(second,"happens")||bx_eq(second,"happen"))q->type=BX_ACTION;
    }
    for(size_t i=f+1;i<q->n;i++){
        BXWord*w=q->w+i;
        if(bx_aux(w->text)&&q->aux==SIZE_MAX)q->aux=i;
        if(bx_pron(w->text))q->pron=true;
        if(bx_neg(w->text))q->negative=true;
        if(bx_modal(w->text))q->modal=true;
        if(bx_property(w->root))q->property=i;
        if(bx_eq(w->text,"from"))q->from=true;
        if(bx_eq(w->text,"to"))q->to=true;
        if(bx_eq(w->text,"did")||bx_eq(w->text,"was")||bx_eq(w->text,"were"))q->past=true;
        if(bx_eq(w->text,"do")||bx_eq(w->text,"does")||bx_eq(w->text,"is")||bx_eq(w->text,"are"))q->present=true;
        if(bx_eq(w->text,"list")||bx_eq(w->text,"both")||bx_eq(w->text,"all")||bx_eq(w->text,"names")||bx_eq(w->text,"kinds")||bx_eq(w->text,"types"))q->list=true;
        if((q->type==BX_OBJECT||q->type==BX_METHOD)&&bx_desc(w->root)&&(i==q->n-1||bx_eq(w->root,"describe")||bx_eq(w->root,"feel")))q->type=BX_DESCRIPTION;
        if(q->type==BX_OBJECT&&(bx_eq(w->text,"called")||bx_eq(w->text,"named")||bx_eq(w->root,"name")||bx_eq(w->root,"title")))q->type=BX_NAME;
        if(q->type==BX_OBJECT&&bx_property(w->root))q->type=BX_PROPERTY;
        if(q->type==BX_OBJECT&&(bx_eq(w->text,"color")||bx_eq(w->text,"colour")))q->type=BX_COLOR;
    }
    if(q->type==BX_OBJECT&&bx_eq(q->w[q->n-1].root,"do"))q->type=BX_ACTION;
    if(q->type==BX_OBJECT||q->type==BX_PERSON||q->type==BX_OWNER||q->type==BX_CLASS||q->type==BX_NAME||q->type==BX_PROPERTY||q->type==BX_PLACE||q->type==BX_TIME){
        /* "Which X did ..." specifies the requested class, not an actor
         * in the event. For a bare WH subject the following finite verb
         * supplies the event pivot. */
        if(q->aux==SIZE_MAX){size_t i=f+1;while(i<q->n&&(bx_det(q->w[i].text)||bx_prep(q->w[i].text)))i++;if(i<q->n&&bx_verb(k,q->w+i)){q->pivot=i;q->subject=true;}}
        else if(q->aux>f+1){
            if(bx_eq(wh,"which")||bx_eq(wh,"what")||bx_eq(wh,"whose")){q->head=q->aux-1;}
            if(q->aux+1==q->n)q->subject=true;
        }
    }
    if(q->pivot==SIZE_MAX&&q->aux!=SIZE_MAX){
        size_t a=q->aux+1;bool nominal=false;
        for(size_t i=a;i<q->n;i++){
            BXWord*w=q->w+i;
            if(bx_det(w->text)||bx_adverb(w->text)||bx_prep(w->text))continue;
            if(!nominal){if(bx_eq(wh,"who")&&bx_cop(q->w[q->aux].text)&&i+1<q->n&&bx_verb(k,w)){q->pivot=i;q->subject=true;break;}nominal=true;continue;}
            if(bx_verb(k,w)&&!bx_aux(w->text)){q->pivot=i;break;}
        }
    }
    if(q->pivot==SIZE_MAX){for(size_t i=f+1;i<q->n;i++)if(!bx_stop(q->w[i].text)&&bx_verb(k,q->w+i)&&(!q->w[i].capital)&&(bx_suffix(q->w[i].text,"ed")||bx_suffix(q->w[i].text,"ing")||i==f+1)){q->pivot=i;break;}}
    if(bx_eq(wh,"which")&&q->aux==SIZE_MAX&&q->type==BX_OBJECT&&q->n>f+2){
        for(size_t j=f+2;j<q->n;j++)if(!q->w[j].capital&&bx_verb(k,q->w+j)&&(bx_suffix(q->w[j].text,"ed")||bx_suffix(q->w[j].text,"s")||!bx_eq(q->w[j].root,q->w[j].text))){q->pivot=j;q->head=j-1;q->subject=true;break;}
    }
    if(q->pivot!=SIZE_MAX&&q->pivot+1<q->n){
        BXWord *p=q->w+q->pivot;const char *particle=q->w[q->pivot+1].text;
        if((bx_eq(p->root,"set")&&(bx_eq(particle,"off")||bx_eq(particle,"out")))||(bx_eq(p->root,"take")&&bx_eq(particle,"off")))strcpy(p->root,"depart");
        else if(bx_eq(p->root,"pass")&&bx_eq(particle,"away"))strcpy(p->root,"die");
        else if((bx_eq(p->root,"go")||bx_eq(p->root,"come"))&&bx_eq(particle,"back"))strcpy(p->root,"return");
        else if(bx_eq(p->root,"find")&&bx_eq(particle,"out"))strcpy(p->root,"discover");
        else if(bx_eq(p->root,"look")&&bx_eq(particle,"for"))strcpy(p->root,"search");
        else if(bx_eq(p->root,"look")&&bx_eq(particle,"after"))strcpy(p->root,"care");
        else if(bx_eq(p->root,"put")&&bx_eq(particle,"on"))strcpy(p->root,"wear");
    }
    if(q->pivot!=SIZE_MAX&&(q->type==BX_NAME||q->type==BX_PROPERTY||q->type==BX_CLASS||q->type==BX_COLOR)&&
       (bx_property(q->w[q->pivot].root)||bx_class(q->w[q->pivot].root)||bx_eq(q->w[q->pivot].root,"title")||bx_eq(q->w[q->pivot].root,"name")))q->pivot=SIZE_MAX;
    if(q->pivot!=SIZE_MAX&&bx_generic(q->w[q->pivot].root))q->generic=true;
    if(q->type==BX_QUANTITY&&f+2<q->n&&!bx_aux(q->w[f+2].text))q->head=f+2;
    if(q->type==BX_CLASS&&f+2<q->n&&bx_eq(q->w[f+2].text,"of")&&f+3<q->n)q->head=f+3;
    if(q->head==SIZE_MAX&&bx_eq(wh,"which")&&f+1<q->n&&!bx_aux(q->w[f+1].text)&&f+1!=q->pivot)q->head=f+1;
    if(q->type==BX_DESCRIPTION||q->type==BX_AGE||q->type==BX_DURATION||q->type==BX_COLOR||q->type==BX_NAME||q->type==BX_PROPERTY)q->generic=q->generic||q->pivot==SIZE_MAX;
    for(size_t i=f+1;i<q->n&&q->nt<BX_TERMS;i++){
        BXWord*w=q->w+i;if(bx_stop(w->text)||bx_eq(w->text,"old")||bx_eq(w->text,"long")||bx_eq(w->text,"far")||bx_eq(w->text,"fast")||bx_eq(w->text,"much")||bx_eq(w->text,"many"))continue;
        if(i==f+1&&(q->type==BX_COLOR||q->type==BX_NAME||q->type==BX_PROPERTY||q->type==BX_PLACE||q->type==BX_TIME||q->type==BX_CLASS||q->type==BX_REASON))continue;
        if(q->type==BX_DESCRIPTION&&bx_desc(w->root))continue;
        if(q->type==BX_PROPERTY&&bx_property(w->root))continue;
        if(q->type==BX_NAME&&(bx_eq(w->root,"name")||bx_eq(w->root,"title")))continue;
        if(q->type==BX_COLOR&&(bx_eq(w->root,"color")||bx_eq(w->root,"colour")))continue;
        if(q->type==BX_ACTION&&bx_generic(w->root))continue;
        bool dup=false;for(size_t t=0;t<q->nt;t++)if(bx_stem_match(w,q->w+q->term[t]))dup=true;if(dup)continue;
        size_t t=q->nt++;q->term[t]=i;q->role[t]=0;
        if(i==q->pivot)q->role[t]=2;
        else if(i==q->head)q->role[t]=3;
        else if(q->aux!=SIZE_MAX&&i>q->aux&&(q->pivot==SIZE_MAX||i<q->pivot))q->role[t]=1;
        q->weight[t]=(w->number||w->capital)?6:(q->role[t]==2?5:(q->role[t]==1?4:3));
    }
    return q->nt>0;
}
static int bx_match_basic(const BXWord*a,const BXWord*b){if(bx_eq(a->text,b->text))return 5;if(bx_stem_match(a,b))return 4;if(!a->capital&&!a->number&&bx_neighbors(a->root,b->root))return 3;return 0;}
static bool bx_anymatch(const BXQuestion*q,const BXWord*w){for(size_t j=0;j<q->nt;j++)if(w->match[j]>=3)return true;return false;}
static int bx_tmatch(const BXQuestion*q,const BXWord*w,size_t qi){for(size_t j=0;j<q->nt;j++)if(q->term[j]==qi)return w->match[j];return 0;}
static int bx_pmatch(const BXQuestion*q,const BXWord*w){return q->pivot==SIZE_MAX?0:bx_tmatch(q,w,q->pivot);}
static bool bx_isproper(const BXQuestion*q,size_t j){BXWord const*w=q->w+q->term[j];return w->number||w->capital;}
static void bx_align_words(const Knowledge*k,BXDoc*d,BXQuestion*q){
    size_t occur[BX_TERMS]={0};
    for(size_t i=0;i<d->n;i++)for(size_t j=0;j<q->nt;j++){int m=bx_match_basic(q->w+q->term[j],d->w+i);d->w[i].match[j]=(uint8_t)m;if(m>=4)occur[j]++;}
    for(size_t j=0;j<q->nt;j++){
        /* Rare content coordinates are more discriminating; role anchors
         * and proper/numeric coordinates remain primary. */
        if(occur[j]&&occur[j]<=2)q->weight[j]+=2;
        else if(occur[j]>d->ns/2+3&&q->weight[j]>3)q->weight[j]--;
    }
    if(!k||!k->lexicon)return;
    bool need=false;for(size_t j=0;j<q->nt;j++)if(!bx_isproper(q,j)){const BXWord*w=q->w+q->term[j];(void)lexicon_senses(k->lexicon,w->root,LEX_EN,LEX_ANY,q->senses+j);if(!q->senses[j].n&&!bx_eq(w->text,w->root))(void)lexicon_senses(k->lexicon,w->text,LEX_EN,LEX_ANY,q->senses+j);if(q->senses[j].n&&!q->senses[j].limited&&q->senses[j].n<=32)need=true;}
    if(!need)return;
    typedef struct {char word[BX_WORD];LexSenses senses;bool used;} Cache;
    Cache *cache=calloc(BX_CACHE,sizeof *cache);if(!cache)return;
    for(size_t s=0;s<d->ns;s++){
        BXSpan p=d->s[s];size_t hit=0;for(size_t i=p.a;i<p.z;i++)if(bx_anymatch(q,d->w+i))hit++;
        if(!hit&&q->nt>1)continue; /* avoid unrelated lexical neighborhoods */
        for(size_t i=p.a;i<p.z;i++){
            BXWord*w=d->w+i;if(bx_stop(w->text)||w->capital||w->number||strlen(w->root)<3)continue;
            bool want=false;for(size_t j=0;j<q->nt;j++)if(!w->match[j]&&q->senses[j].n&&!q->senses[j].limited&&q->senses[j].n<=32)want=true;if(!want)continue;
            uint32_t hash=2166136261u;for(const unsigned char*p2=(const unsigned char*)w->root;*p2;p2++){hash^=*p2;hash*=16777619u;}size_t c=hash%BX_CACHE;
            LexSenses senses={0};if(cache[c].used&&bx_eq(cache[c].word,w->root))senses=cache[c].senses;else{(void)lexicon_senses(k->lexicon,w->root,LEX_EN,LEX_ANY,&senses);if(!senses.n&&!bx_eq(w->root,w->text))(void)lexicon_senses(k->lexicon,w->text,LEX_EN,LEX_ANY,&senses);cache[c].used=true;strcpy(cache[c].word,w->root);cache[c].senses=senses;}
            for(size_t j=0;j<q->nt;j++)if(!w->match[j]&&bx_sense_match(q->senses+j,&senses))w->match[j]=2;
        }
    }
    free(cache);
}
static bool bx_namestart(const BXWord*w){return w->capital&&!bx_stop(w->text)&&!bx_time(w->text)&&!bx_num(w);}
static bool bx_nameword(const BXWord*w){return bx_namestart(w)||bx_title(w->text);}
static size_t bx_name_end(const BXDoc*d,size_t a,size_t z){size_t i=a+1;while(i<z&&i-a<6&&!bx_gap(d->w+i-1,d->w+i,",:;!?()[]\"")&&(bx_nameword(d->w+i)||(bx_eq(d->w[i].text,"of")&&i+1<z&&bx_namestart(d->w+i+1))))i++;return i;}
static bool bx_hard_gap(const BXDoc*d,size_t a,size_t b){return a<b&&bx_gap(d->w+a,d->w+b,":;!?()[]\"");}
static bool bx_comma(const BXDoc*d,size_t a,size_t b){return a<b&&bx_gap(d->w+a,d->w+b,",");}
static bool bx_finite(const Knowledge*k,BXWord*w){return bx_aux(w->text)||(bx_verb(k,w)&&(!bx_eq(w->root,w->text)||bx_suffix(w->text,"ed")||bx_suffix(w->text,"s")));}
static size_t bx_np_end(const Knowledge*k,BXDoc*d,size_t a,size_t z,bool list){
    if(a>=z)return a;
    size_t i=a,content=0;
    while(i<z&&i-a<24){
        BXWord*w=d->w+i;
        if(i>a&&(bx_hard_gap(d,i-1,i)||bx_comma(d,i-1,i))){if(!list||!bx_comma(d,i-1,i))break;}
        if(i>a&&bx_aux(w->text))break;
        if(i>a&&bx_conj(w->text)){if(!(list&&(bx_eq(w->text,"and")||bx_eq(w->text,"or"))))break;i++;continue;}
        if(i>a&&bx_prep(w->text)&&!bx_eq(w->text,"of"))break;
        if(i>a&&content&&bx_finite(k,w)&&!w->capital&&!bx_num(w)&&!bx_eq(w->text,"named")&&!bx_eq(w->text,"called")&&!bx_suffix(w->text,"ing"))break;
        if(i>a&&bx_pron(w->text)&&!(bx_eq(w->text,"his")||bx_eq(w->text,"her")||bx_eq(w->text,"their")||bx_eq(w->text,"my")||bx_eq(w->text,"its")))break;
        if(!bx_det(w->text)&&!bx_pron(w->text)&&!bx_prep(w->text)&&!bx_qual(w->text))content++;
        i++;
    }
    while(i>a&&(bx_conj(d->w[i-1].text)||bx_prep(d->w[i-1].text)||bx_det(d->w[i-1].text)))i--;
    return content?i:a;
}
static size_t bx_object_end(const Knowledge*k,BXDoc*d,size_t a,size_t z){
    size_t e=bx_np_end(k,d,a,z,false);if(e<=a)return e;
    for(size_t round=0;round<8&&e<z;round++){
        size_t next=e;bool comma=next>a&&bx_comma(d,next-1,next);
        if(bx_eq(d->w[next].text,"and"))next++;
        else if(!comma)break;
        if(next>=z||bx_eq(d->w[next].text,"or")||bx_aux(d->w[next].text)||bx_pron(d->w[next].text)||bx_prep(d->w[next].text))break;
        size_t b=bx_np_end(k,d,next,z,false);if(b<=next)break;
        /* A nominal followed by finite predicate starts another clause.
         * A coordinate verb also starts another event, not another item. */
        if(b<z&&bx_finite(k,d->w+b)&&!bx_comma(d,b-1,b))break;
        if(!bx_det(d->w[next].text)&&!bx_namestart(d->w+next)&&bx_verb(k,d->w+next)&&
           (!bx_eq(d->w[next].root,d->w[next].text)&&!bx_suffix(d->w[next].text,"s")))break;
        if(!comma&&next==e)break;
        e=b;
    }
    return e;
}
static size_t bx_clause_end(const BXDoc*d,size_t a,size_t z,size_t max){size_t i=a;while(i<z&&i-a<max){if(i>a&&(bx_hard_gap(d,i-1,i)||bx_comma(d,i-1,i)))break;if(i>a&&(bx_eq(d->w[i].text,"but")||bx_eq(d->w[i].text,"however")||bx_eq(d->w[i].text,"although")||bx_eq(d->w[i].text,"whereas")||bx_eq(d->w[i].text,"because")||bx_eq(d->w[i].text,"so")))break;i++;}return i;}
static size_t bx_clause_start(const BXDoc*d,size_t a,size_t v){
    size_t found=a;for(size_t i=a+1;i<v;i++)if(bx_comma(d,i-1,i)||bx_hard_gap(d,i-1,i)||bx_eq(d->w[i-1].text,"but")||bx_eq(d->w[i-1].text,"because")||bx_eq(d->w[i-1].text,"while")||bx_eq(d->w[i-1].text,"that")||bx_eq(d->w[i-1].text,"then")||bx_eq(d->w[i-1].text,"so"))found=i;
    while(found<v&&(bx_conj(d->w[found].text)||bx_adverb(d->w[found].text)))found++;
    return found;
}
static BXSpan bx_subject_span(const Knowledge*k,BXDoc*d,BXSpan s,size_t v){
    size_t a=bx_clause_start(d,s.a,v),z=v;
    while(z>a&&(bx_aux(d->w[z-1].text)||bx_adverb(d->w[z-1].text)||bx_neg(d->w[z-1].text)))z--;
    if(a>=z)return (BXSpan){a,a};
    /* After a coordinate conjunction the finite subject may be the new
     * nominal. Do not steal an earlier object's role when the conjunction
     * joins only two predicates. */
    for(size_t i=a;i+1<z;i++)if(bx_eq(d->w[i].text,"and")||bx_eq(d->w[i].text,"or")){
        if(bx_pron(d->w[i+1].text)||bx_det(d->w[i+1].text)||bx_namestart(d->w+i+1))a=i+1;
    }
    if(z-a>15)a=z-15;
    /* An initial adverbial or prepositional phrase does not occupy S. */
    if(bx_prep(d->w[a].text)){for(size_t i=a+1;i<z;i++)if(bx_comma(d,i-1,i)){a=i;break;}}
    for(size_t i=a+1;i<z;i++)if(bx_finite(k,d->w+i)&&!bx_aux(d->w[i].text)&&i+1<z){
        size_t j=i+1;if(bx_det(d->w[j].text)||bx_pron(d->w[j].text)||bx_namestart(d->w+j))a=j;
    }
    if(a>=z)return (BXSpan){a,a};
    if(z-a>1&&bx_pron(d->w[z-1].text))a=z-1;
    return (BXSpan){a,z};
}
static bool bx_passive(const BXDoc*d,size_t a,size_t v){
    size_t lo=v>a+3?v-3:a;
    for(size_t i=lo;i<v;i++)if(bx_eq(d->w[i].root,"be")&&(bx_suffix(d->w[v].text,"ed")||bx_suffix(d->w[v].text,"en")||!bx_eq(d->w[v].text,d->w[v].root)))return true;
    return false;
}
static bool bx_type_person(const Knowledge*k,BXDoc*d,BXSpan p){
    for(size_t i=p.a;i<p.z;i++)if(bx_person_word(d->w[i].root)||bx_nameword(d->w+i))return true;
    if(k&&k->lexicon&&p.a<p.z){LexClassResult r=LEX_UNOBSERVED;ChatBuf proof={0};bool ok=lexicon_classify(k->lexicon,d->w[p.z-1].root,"person",&r,&proof);free(proof.s);if(ok&&r!=LEX_UNOBSERVED)return true;}
    return false;
}
static bool bx_type_place(const Knowledge*k,BXDoc*d,BXSpan p,bool nominal){
    bool cap=false;for(size_t i=p.a;i<p.z;i++){if(bx_place_word(d->w[i].root))return true;if(bx_person_word(d->w[i].root))return false;if(bx_namestart(d->w+i))cap=true;}
    if(k&&k->lexicon&&p.a<p.z){LexClassResult r=LEX_UNOBSERVED;ChatBuf proof={0};bool ok=lexicon_classify(k->lexicon,d->w[p.z-1].root,"location",&r,&proof);free(proof.s);if(ok&&r==LEX_CONFIRMED)return true;}
    /* In an explicitly spatial preposition a proper name denotes a
     * location locally; a bare transitive object is not automatically
     * a location. */
    return cap&&!nominal;
}
static bool bx_span_same(const BXDoc*d,BXSpan a,BXSpan b){
    while(a.a<a.z&&bx_det(d->w[a.a].text))a.a++;
    while(b.a<b.z&&bx_det(d->w[b.a].text))b.a++;
    if(a.z-a.a==b.z-b.a){for(size_t i=0;i<a.z-a.a;i++)if(!bx_stem_match(d->w+a.a+i,d->w+b.a+i))return false;return true;}
    return false;
}
static BXAlign bx_align(const BXDoc*d,const BXQuestion*q,BXSpan s,BXSpan prev){
    BXAlign r={0};r.first=SIZE_MAX;
    for(size_t j=0;j<q->nt;j++){
        int best=0,adj=0;size_t at=SIZE_MAX;
        for(size_t i=s.a;i<s.z;i++)if(d->w[i].match[j]>best){best=d->w[i].match[j];at=i;}
        if(prev.a<prev.z)for(size_t i=prev.a;i<prev.z;i++)if(d->w[i].match[j]>adj)adj=d->w[i].match[j];
        r.total+=q->weight[j]*5;
        if(best){r.matched++;r.points+=q->weight[j]*best;if(at<r.first)r.first=at;if(at>r.last)r.last=at;if(q->role[j]==2)r.pivot=best;if(q->role[j]==1)r.actor+=best;}
        else if(adj>=4){r.near+=q->weight[j];}
        if(bx_isproper(q,j)&&best<4){
            bool coref=false;
            if(adj>=4&&prev.a<prev.z&&q->role[j]==1){
                /* A prior exact named participant can support a newly
                 * pronominal subject only if no other capitalized
                 * participant intervenes in that sentence. */
                size_t names=0;bool inside=false;
                for(size_t i=prev.a;i<prev.z;i++){if(bx_nameword(d->w+i)){if(!inside)names++;inside=true;}else inside=false;}
                for(size_t i=s.a;i<s.z&&i<s.a+4;i++)if(bx_pron(d->w[i].text)&&names<=1)coref=true;
            }
            if(!coref)r.hard++;
            else{r.matched++;r.points+=q->weight[j]*3;r.actor+=3;}
        }
    }
    for(size_t i=s.a;i<s.z;i++){if(bx_pron(d->w[i].text))r.pron=true;if(bx_neg(d->w[i].text))r.negated=true;if(bx_modal(d->w[i].text))r.modal=true;}
    return r;
}
static bool bx_relevant(const BXQuestion*q,BXAlign r){
    if(r.hard||!r.total||!r.matched)return false;
    if((q->type==BX_PLACE||q->type==BX_TIME||q->type==BX_REASON||q->type==BX_METHOD)&&q->pivot!=SIZE_MAX&&!q->generic&&!r.pivot){
        bool pivot_required=false;for(size_t j=0;j<q->nt;j++)if(q->role[j]==2)pivot_required=true;
        if(pivot_required)return false;
    }
    if(q->nt==1)return r.points*5>=r.total*2;
    /* Core relation and explicit participant outweigh optional modifiers.
     * This deliberately admits lexical partial alignment; the answer
     * must still be a typed grammatical position in the sentence. */
    if(r.matched>=2&&r.points*100>=r.total*39)return true;
    return r.matched==1&&r.points*100>=r.total*42&&(r.pivot>=4||r.actor>=4||q->type==BX_DESCRIPTION||q->type==BX_NAME||q->type==BX_COLOR);
}
static bool bx_informative(const BXDoc*d,const BXQuestion*q,BXSpan p){
    size_t content=0,novel=0;for(size_t i=p.a;i<p.z;i++)if(!bx_stop(d->w[i].text)){content++;if(!bx_anymatch(q,d->w+i))novel++;}
    if(q->type==BX_QUANTITY||q->type==BX_TIME||q->type==BX_AGE||q->type==BX_DURATION)for(size_t i=p.a;i<p.z;i++)if(bx_num(d->w+i)||bx_time(d->w[i].root))return true;
    return content&&novel;
}
/* Naming is not identical to summoning, telephoning or calling for
 * assistance. A directional/adverbial complement of call is not a label.
 * Quoted and capitalized labels remain possible ("Home", "Back"). */
static bool bx_call_label(const BXDoc*d,size_t v,size_t a,size_t z){
    if(a>=z)return false;
    const BXWord*w=d->w+a;
    if(w->capital||bx_gap(d->w+v,w,"\"'"))return true;
    static const char*const directional[]={"home","back","away","inside","outside","upstairs","downstairs","indoors","outdoors","up","down","over","in","out","around","forward","off","aside","together","again","today","yesterday","tomorrow","now","later",NULL};
    if(bx_in(w->text,directional)||bx_prep(w->text)||bx_adverb(w->text)||bx_pron(w->text))return false;
    return true;
}
static void bx_add(const BXDoc*d,const BXQuestion*q,BXSpan source,BXSpan p,BXAlign r,int quality,BXRank*rank){
    if(p.a>=p.z||p.z>source.z||p.a<source.a||p.z-p.a>40)return;
    if(q->type!=BX_METHOD&&q->type!=BX_REASON&&q->type!=BX_ACTION){while(p.a<p.z&&(bx_prep(d->w[p.a].text)||bx_conj(d->w[p.a].text)||bx_aux(d->w[p.a].text)))p.a++;}
    while(p.z>p.a&&(bx_conj(d->w[p.z-1].text)||bx_prep(d->w[p.z-1].text)||bx_aux(d->w[p.z-1].text)))p.z--;
    if(p.a>=p.z||!bx_informative(d,q,p))return;
    if(p.z==p.a+1&&(bx_pron(d->w[p.a].text)||bx_det(d->w[p.a].text)))return;
    int inside=0;for(size_t i=p.a;i<p.z;i++)if(bx_anymatch(q,d->w+i))inside++;
    int score=quality+r.points*48/r.total+r.matched*3+r.pivot*2+r.actor+r.near/3-inside*2;
    if(r.first!=SIZE_MAX){size_t dist=p.z<=r.first?r.first-p.z:r.last<p.a?p.a-r.last:0;if(dist>15)dist=15;score-=(int)dist/2;}
    if(r.modal)score-=3;
    if(r.negated&&!q->negative)score-=7;
    if(p.z-p.a>20)score-=(int)(p.z-p.a-20)/2;
    BXResult x={score,quality,p,source,true};
    if(rank->best.valid&&bx_span_same(d,rank->best.span,x.span)){if(x.score>rank->best.score)rank->best=x;return;}
    if(!rank->best.valid||x.score>rank->best.score){
        if(rank->best.valid&&(!rank->other.valid||rank->best.score>rank->other.score))rank->other=rank->best;
        rank->best=x;return;
    }
    if(!rank->other.valid||x.score>rank->other.score)rank->other=x;
}
static BXSpan bx_local_subject(const Knowledge*k,BXDoc*d,const BXQuestion*q,BXSpan s,size_t v){
    BXSpan p=bx_subject_span(k,d,s,v);if(p.a>=p.z)return p;
    /* A coordinate predicate with no explicit new subject inherits the
     * preceding grammatical subject, not a by-agent or other object. */
    size_t j=v;while(j>s.a&&(bx_adverb(d->w[j-1].text)||bx_aux(d->w[j-1].text)))j--;
    if(j>s.a&&(bx_eq(d->w[j-1].text,"and")||bx_eq(d->w[j-1].text,"but")||bx_eq(d->w[j-1].text,"or"))){
        for(size_t prior=bx_clause_start(d,s.a,j-1);prior<j-1;prior++)if(bx_finite(k,d->w+prior)){
            BXSpan inherited=bx_subject_span(k,d,s,prior);
            if(inherited.a<inherited.z)return inherited;
        }
    }
    /* For named subjects and bounded nominal phrases retain the nominal
     * role itself rather than an unrelated initial subordinate clause. */
    bool compound=false;for(size_t i=p.a;i<p.z;i++)if(bx_eq(d->w[i].text,"and")||bx_eq(d->w[i].text,"or")||bx_prep(d->w[i].text))compound=true;
    if(p.z-p.a>2&&!compound){for(size_t i=p.a;i<p.z;i++)if(bx_nameword(d->w+i)){
        size_t e=bx_name_end(d,i,p.z);if(e==p.z||e+1==p.z){p.a=i;p.z=e;break;}
    }}
    (void)q;return p;
}
static bool bx_has_actor(const BXQuestion*q,const BXDoc*d,BXSpan p){
    bool required=false,found=false;
    size_t head_end=p.z;for(size_t i=p.a;i<p.z;i++)if(bx_prep(d->w[i].text)&&i>p.a){head_end=i;break;}
    bool joint=false;for(size_t i=p.a;i<head_end;i++)if(bx_eq(d->w[i].text,"and")||bx_eq(d->w[i].text,"or"))joint=true;
    for(size_t j=0;j<q->nt;j++)if(q->role[j]==1){required=true;for(size_t i=p.a;i<head_end;i++)if(d->w[i].match[j]>=3)found=true;}
    if(joint&&required){bool requested=false;for(size_t j=q->first+1;j<q->n;j++)if(bx_eq(q->w[j].text,"and")||bx_eq(q->w[j].text,"or"))requested=true;if(!requested)return false;}
    return !required||found||(p.a<p.z&&bx_pron(d->w[p.a].text));
}
static bool bx_locprep(const char*s){static const char*const a[]={"in","at","on","to","from","inside","outside","near","beside","behind","between","under","over","above","below","through","across","along","into","onto","around","within","toward","towards","beyond","off",NULL};return bx_in(s,a);}
static bool bx_methodprep(const char*s){static const char*const a[]={"by","with","using","through","via","without","from",NULL};return bx_in(s,a);}
static bool bx_date_year(const BXWord*w){if(!w->number||strlen(w->text)!=4)return false;int n=atoi(w->text);return n>=1000&&n<=2199;}
static size_t bx_quantity_end(const BXDoc*d,size_t i,size_t z){size_t e=i+1;while(e<z&&e-i<6&&!bx_comma(d,e-1,e)&&!bx_hard_gap(d,e-1,e)&&(bx_num(d->w+e)||(bx_eq(d->w[e].text,"and")&&e+1<z&&bx_num(d->w+e+1))))e++;return e;}
static int bx_pivot_distance(const BXQuestion*q,const BXDoc*d,BXSpan s,size_t i){
    int best=-1;for(size_t v=s.a;v<s.z;v++)if(bx_pmatch(q,d->w+v)>=2){size_t diff=v>i?v-i:i-v;if(best<0||diff<(size_t)best)best=(int)diff;}return best;
}
/* Non-asserted propositions and earlier time-qualified states are not
 * positive evidence for their unqualified current counterparts. */
static unsigned bx_pron_class(const char*s){
    static const char*const fem[]={"she","her","hers","herself",NULL};
    static const char*const masc[]={"he","him","his","himself",NULL};
    static const char*const plural[]={"they","them","their","theirs","themselves",NULL};
    if(bx_in(s,fem))return 1;
    if(bx_in(s,masc))return 2;
    if(bx_in(s,plural))return 3;
    if(bx_eq(s,"it")||bx_eq(s,"its"))return 4;
    return 0;
}
static unsigned bx_person_mentions(const BXDoc*d,BXSpan s){
    unsigned n=0;bool in_name=false;
    for(size_t i=s.a;i<s.z;i++){
        if(bx_nameword(d->w+i)){if(!in_name)n++;in_name=true;}
        else {in_name=false;if(bx_person_word(d->w[i].root)||bx_pron_class(d->w[i].text))n++;}
    }
    return n;
}
static bool bx_explicit_term(const Knowledge*k,const BXDoc*d,const BXQuestion*q,BXSpan s,size_t j){
    const BXWord *term=q->w+q->term[j];
    for(size_t i=s.a;i<s.z;i++)if(d->w[i].match[j]>=3)return true;
    if(k&&k->lexicon&&!term->capital&&!term->number&&q->role[j]!=2){
        for(size_t i=s.a;i<s.z;i++)if(!d->w[i].capital&&!bx_stop(d->w[i].text)){
            LexClassResult r=LEX_UNOBSERVED;ChatBuf proof={0};
            bool ok=lexicon_classify(k->lexicon,d->w[i].root,term->root,&r,&proof);free(proof.s);
            if(ok&&r==LEX_CONFIRMED)return true;
        }
    }
    return false;
}
/* Lexical retrieval can be partial, but explicit participant, event and
 * object restrictions cannot be silently replaced by a similar referent.
 * A single prior named actor can bind a pronominal continuation. */
static bool bx_constraints_licensed(const Knowledge*k,const BXDoc*d,const BXQuestion*q,BXSpan s,BXSpan prev){
    unsigned qp=0,sp=0;for(size_t j=q->first+1;j<q->n;j++){unsigned c=bx_pron_class(q->w[j].text);if(c&&!qp)qp=c;}
    for(size_t i=s.a;i<s.z;i++){unsigned c=bx_pron_class(d->w[i].text);if(c&&!sp)sp=c;}
    if(qp&&sp&&qp!=sp)return false;
    if((qp||sp)&&bx_person_mentions(d,s)>1&&q->type==BX_REASON)return false;
    bool coref=sp&&prev.a<prev.z&&bx_person_mentions(d,prev)==1;
    for(size_t j=0;j<q->nt;j++){
        const BXWord*w=q->w+q->term[j];
        if(q->role[j]==3&&bx_eq(q->w[q->first].text,"which"))continue;
        if(bx_generic(w->root)||bx_eq(w->text,"list"))continue;
        if(bx_explicit_term(k,d,q,s,j))continue;
        if(q->role[j]==1&&coref&&bx_explicit_term(k,d,q,prev,j))continue;
        /* Do not enforce redundant descriptor wording when the actual
         * typed response (name/description/class) supplies the meaning. */
        if(q->role[j]==2&&(q->generic||q->type==BX_DESCRIPTION||q->type==BX_NAME||q->type==BX_CLASS))continue;
        if(q->role[j]==0&&(q->type==BX_AGE||q->type==BX_DURATION||q->type==BX_NAME||q->type==BX_DESCRIPTION)&&bx_desc(w->root))continue;
        return false;
    }
    return true;
}
static unsigned bx_aspect_query(const BXQuestion*q){
    if(q->pivot==SIZE_MAX||q->aux==SIZE_MAX)return 0;
    const BXWord*w=q->w+q->pivot,*a=q->w+q->aux;
    if(bx_eq(a->root,"be")&&bx_suffix(w->text,"ing"))return 1;
    if(bx_eq(a->root,"have"))return 2;
    return 0;
}
static bool bx_aspect_licensed(const BXDoc*d,const BXQuestion*q,BXSpan s){
    unsigned ask=bx_aspect_query(q);if(!ask)return true;
    bool same=false;
    for(size_t v=s.a;v<s.z;v++)if(bx_pmatch(q,d->w+v)>=3){
        unsigned got=0;size_t lo=v>s.a+4?v-4:s.a;
        for(size_t j=lo;j<v;j++){if(bx_eq(d->w[j].root,"have"))got=2;else if(bx_eq(d->w[j].root,"be")&&bx_suffix(d->w[v].text,"ing"))got=1;}
        if(got==ask)same=true;
    }
    return same;
}
static bool bx_context_licensed(const BXDoc*d,const BXQuestion*q,BXSpan s){
    bool modal=false,past_time=false,query_time=false;
    for(size_t j=q->first+1;j<q->n;j++)if(bx_date_year(q->w+j)||bx_eq(q->w[j].text,"ago")||bx_eq(q->w[j].text,"previously")||bx_eq(q->w[j].text,"formerly")||bx_eq(q->w[j].text,"then"))query_time=true;
    for(size_t i=s.a;i<s.z;i++){
        const BXWord*w=d->w+i;
        if(bx_modal(w->text)&&!(bx_eq(w->text,"may")&&w->capital))modal=true;
        if(bx_date_year(w)&&i>s.a&&(bx_eq(d->w[i-1].text,"in")||bx_eq(d->w[i-1].text,"during")||bx_eq(d->w[i-1].text,"by")||bx_eq(d->w[i-1].text,"until")))past_time=true;
        if(bx_eq(w->text,"formerly")||bx_eq(w->text,"previously")||bx_eq(w->text,"ago")||bx_eq(w->text,"once"))past_time=true;
    }
    if(modal&&!q->modal)return false;
    if(past_time&&q->present&&!q->past&&!query_time&&(q->type==BX_COLOR||q->type==BX_PROPERTY||q->type==BX_QUANTITY||q->type==BX_AGE||q->type==BX_PLACE||q->type==BX_DESCRIPTION||q->type==BX_OBJECT))return false;
    if(q->type==BX_PROPERTY&&q->property!=SIZE_MAX){
        const BXWord*w=q->w+q->property;
        /* Some occupations are established by nominal predication without
         * the label "job"; other measured attributes require a bound
         * dimension rather than a merely co-located quantity. */
        static const char*const inferred[]={"job","profession","occupation","role","position","nationality","language","material","gender","sex","species","breed","status",NULL};
        if(!bx_in(w->root,inferred)){
            bool bound=false;for(size_t i=s.a;i<s.z;i++)if(bx_stem_match(w,d->w+i)||(!w->capital&&bx_neighbors(w->root,d->w[i].root)))bound=true;
            if(!bound)return false;
        }
    }
    return true;
}
static bool bx_answer_class(const Knowledge*k,BXDoc*d,const BXQuestion*q,BXSpan p){
    if(!bx_eq(q->w[q->first].text,"which")||q->type!=BX_OBJECT||q->first+1>=q->n)return true;
    size_t start=q->first+1,end=q->aux!=SIZE_MAX?q->aux:q->pivot;
    if(end==SIZE_MAX||end<=start||end>q->n||end-start>4||bx_det(q->w[start].text)||bx_prep(q->w[start].text))return true;
    ChatBuf cls={0};for(size_t j=start;j<end;j++){if(j>start&&!cb_add(&cls," ")){free(cls.s);return false;}if(!cb_add(&cls,q->w[j].text)){free(cls.s);return false;}}
    bool accepted=false;
    /* The source may explicitly label the requested category. */
    for(size_t i=p.a;i+end-start<=p.z;i++){bool exact=true;for(size_t j=0;j<end-start;j++)if(!bx_stem_match(d->w+i+j,q->w+start+j))exact=false;if(exact)accepted=true;}
    if(!accepted&&k&&k->lexicon&&p.a<p.z&&!d->w[p.z-1].capital){
        LexClassResult r=LEX_UNOBSERVED;ChatBuf proof={0};
        if(lexicon_classify(k->lexicon,d->w[p.z-1].root,cls.s,&r,&proof)&&r==LEX_CONFIRMED)accepted=true;
        free(proof.s);
    }
    free(cls.s);return accepted;
}
static void bx_typed(const Knowledge*k,BXDoc*d,const BXQuestion*q,BXSpan s,BXAlign r,BXRank*rank){
    for(size_t i=s.a;i<s.z;i++){
        BXWord*w=d->w+i;int pd=bx_pivot_distance(q,d,s,i),near=pd<0?0:pd<=4?9:pd<=9?4:0;
        if(q->type==BX_PLACE&&bx_locprep(w->text)&&i+1<s.z){
            if(q->from&&!bx_eq(w->text,"from"))continue;
            if(q->to&&!q->from&&bx_eq(w->text,"from"))continue;
            size_t a=i+1,z=bx_np_end(k,d,a,s.z,false);
            if(a>=z||bx_time(d->w[a].root)||bx_num(d->w+a)||!bx_type_place(k,d,(BXSpan){a,z},false))continue;
            if(bx_pron(d->w[a].text)&&z==a+1)continue;
            int quality=25+near+(bx_namestart(d->w+a)?6:0);
            if(bx_eq(w->text,"from")&&!q->from)quality-=5;
            if(bx_eq(w->text,"to")&&a<s.z&&bx_verb(k,d->w+a)&&!d->w[a].capital&&!bx_place_word(d->w[a].root))continue;
            bx_add(d,q,s,(BXSpan){a,z},r,quality,rank);
        }
        if(q->type==BX_TIME){
            size_t a=i,z=i+1;bool temporal=bx_month(w->text)||bx_time(w->root)||bx_date_year(w)|| (w->number&&(strchr(w->text,':')||strchr(w->text,'/')));
            if(bx_num(w)&&z<s.z&&(bx_month(d->w[z].text)||bx_time(d->w[z].root))){temporal=true;z++;}
            if(!temporal)continue;
            if(i>s.a&&(bx_num(d->w+i-1)||bx_eq(d->w[i-1].text,"last")||bx_eq(d->w[i-1].text,"next")||bx_eq(d->w[i-1].text,"this")||bx_eq(d->w[i-1].text,"early")||bx_eq(d->w[i-1].text,"late")))a=i-1;
            while(z<s.z&&z-i<5&&(bx_num(d->w+z)||bx_month(d->w[z].text)||bx_eq(d->w[z].text,"am")||bx_eq(d->w[z].text,"pm")||bx_eq(d->w[z].text,"ago")))z++;
            int quality=31+near+(bx_date_year(w)||bx_month(w->text)?7:0);
            if(i>s.a&&(bx_eq(d->w[i-1].text,"in")||bx_eq(d->w[i-1].text,"on")||bx_eq(d->w[i-1].text,"at")||bx_eq(d->w[i-1].text,"during")))quality+=5;
            bx_add(d,q,s,(BXSpan){a,z},r,quality,rank);
        }
        if(q->type==BX_QUANTITY||q->type==BX_AGE||q->type==BX_DURATION){
            if(!bx_num(w))continue;
            if(i>s.a&&bx_num(d->w+i-1)&&!bx_comma(d,i-1,i))continue;
            size_t z=bx_quantity_end(d,i,s.z);
            bool count_match=false;
            if(q->head!=SIZE_MAX){for(size_t j=z;j<s.z&&j<z+5;j++){if(bx_tmatch(q,d->w+j,q->head)>=2)count_match=true;if(bx_prep(d->w[j].text)&&!bx_eq(d->w[j].text,"of"))break;}}
            bool time_unit=z<s.z&&bx_time(d->w[z].root),unit=z<s.z&&bx_unit(d->w[z].root);
            if(q->type==BX_AGE){
                if(!(time_unit&&z+1<s.z&&bx_eq(d->w[z+1].text,"old"))&&!(i>s.a&&(bx_eq(d->w[i-1].text,"aged")||bx_eq(d->w[i-1].text,"age"))))continue;
                size_t who=SIZE_MAX;for(size_t j=i;j>s.a;j--){if(bx_comma(d,j-1,j))break;if(bx_nameword(d->w+j-1)||bx_person_word(d->w[j-1].root)){who=j-1;break;}}
                if(who!=SIZE_MAX){bool required=false,found=false;for(size_t j=0;j<q->nt;j++)if(q->role[j]==1){required=true;if(d->w[who].match[j]>=3)found=true;}if(required&&!found)continue;}
            }else if(q->type==BX_DURATION&&!time_unit)continue;
            if(q->head!=SIZE_MAX&&!count_match&&q->type==BX_QUANTITY&&!unit)continue;
            if(q->type==BX_QUANTITY&&bx_date_year(w)&&!count_match&&!unit)continue;
            int quality=25+near+(count_match?20:0)+(unit?5:0);
            if(q->type==BX_DURATION&&time_unit)z++;
            else if(q->type==BX_QUANTITY&&unit&&q->head==SIZE_MAX)z++;
            bx_add(d,q,s,(BXSpan){i,z},r,quality,rank);
        }
        if(q->type==BX_REASON){
            bool because=bx_eq(w->text,"because")||bx_eq(w->text,"since")||(bx_eq(w->text,"due")&&i+1<s.z&&bx_eq(d->w[i+1].text,"to"))||(bx_eq(w->text,"in")&&i+2<s.z&&bx_eq(d->w[i+1].text,"order")&&bx_eq(d->w[i+2].text,"to"));
            if(because&&i+1<s.z){
                size_t a=i,z=bx_clause_end(d,a,s.z,32);bool anchor_after=false,anchor_before=false;
                for(size_t j=i+1;j<z;j++)if(bx_pmatch(q,d->w+j)>=3)anchor_after=true;
                for(size_t j=s.a;j<i;j++)if(bx_pmatch(q,d->w+j)>=3)anchor_before=true;
                if(anchor_after&&!anchor_before)continue;
                bx_add(d,q,s,(BXSpan){a,z},r,41+near,rank);
            }else if((bx_eq(w->text,"so")||bx_eq(w->text,"therefore")||bx_eq(w->text,"thus"))&&i>s.a&&i+1<s.z){
                if(bx_eq(w->text,"so")&&bx_eq(d->w[i+1].text,"that")){bx_add(d,q,s,(BXSpan){i,s.z},r,35+near,rank);continue;}
                bool effect=false;for(size_t j=i+1;j<s.z;j++)if(bx_pmatch(q,d->w+j)>=2||(q->generic&&bx_anymatch(q,d->w+j)))effect=true;
                if(effect)bx_add(d,q,s,(BXSpan){s.a,i},r,38+near,rank);
            }else if(bx_eq(w->text,"to")&&i+1<s.z&&i>s.a&&bx_verb(k,d->w+i+1)&&pd>=0&&pd<=8&&!bx_motion(d->w[i-1].root)){
                size_t z=bx_clause_end(d,i,s.z,24);bx_add(d,q,s,(BXSpan){i,z},r,32+near,rank);
            }
        }
        if(q->type==BX_METHOD){
            if(bx_methodprep(w->text)&&i+1<s.z){
                size_t z=bx_clause_end(d,i,s.z,24);
                int quality=32+near;
                if(bx_eq(w->text,"by")&&bx_suffix(d->w[i+1].text,"ing"))quality+=9;
                if(bx_eq(w->text,"from")||bx_eq(w->text,"with"))quality-=4;
                bx_add(d,q,s,(BXSpan){i,z},r,quality,rank);
            }
            if(bx_adverb(w->text)&&!bx_stop(w->text)&&pd>=0&&pd<=4)bx_add(d,q,s,(BXSpan){i,i+1},r,35+near,rank);
        }
        if(q->type==BX_COLOR&&bx_color(w->text)){
            bool anchor=false;for(size_t j=i>3?i-3:s.a;j<s.z&&j<i+5;j++)if(j>=s.a&&bx_anymatch(q,d->w+j))anchor=true;
            if(!anchor)continue;
            bool target=false;
            for(size_t j=s.a;j<s.z;j++)if(bx_anymatch(q,d->w+j)){
                bool nominal_modifier=j+2<s.z&&!bx_stop(d->w[j+1].text)&&!bx_comma(d,j,j+1)&&bx_aux(d->w[j+2].text)&&!bx_aux(d->w[j+1].text);
                if(!nominal_modifier)target=true;
            }
            if(!target)continue;
            size_t a=i;if(i>s.a&&(bx_eq(d->w[i-1].text,"light")||bx_eq(d->w[i-1].text,"dark")||bx_eq(d->w[i-1].text,"pale")||bx_eq(d->w[i-1].text,"bright")))a--;
            size_t z=i+1;if(z+1<s.z&&bx_eq(d->w[z].text,"and")&&bx_color(d->w[z+1].text))z+=2;
            bx_add(d,q,s,(BXSpan){a,z},r,46,rank);
        }
        if(q->type==BX_OWNER){
            if(bx_suffix(w->text,"'s")&&i+1<s.z&&bx_anymatch(q,d->w+i+1)){size_t a=i;while(a>s.a&&a+4>i&&bx_namestart(d->w+a-1))a--;bx_add(d,q,s,(BXSpan){a,i+1},r,43,rank);}
            if(bx_eq(w->root,"belong")&&i+2<s.z&&bx_eq(d->w[i+1].text,"to")){size_t a=i+2;bx_add(d,q,s,(BXSpan){a,bx_np_end(k,d,a,s.z,false)},r,43,rank);}
        }
        if(q->type==BX_NAME&&(bx_eq(w->root,"name")||bx_eq(w->root,"call")||bx_eq(w->root,"title")||bx_eq(w->root,"label")||(bx_eq(w->root,"know")&&i+1<s.z&&bx_eq(d->w[i+1].text,"as")))&&i+1<s.z){
            size_t a=i+1;while(a<s.z&&(bx_aux(d->w[a].text)||bx_eq(d->w[a].text,"as")||bx_eq(d->w[a].text,"of")||bx_eq(d->w[a].text,"the")))a++;
            if(a<s.z){
                if(bx_eq(w->root,"call")&&!bx_call_label(d,i,a,s.z))continue;
                size_t z=bx_namestart(d->w+a)?bx_name_end(d,a,s.z):bx_np_end(k,d,a,s.z,false);bx_add(d,q,s,(BXSpan){a,z},r,40+near,rank);
            }
        }
    }
}
static void bx_predicates(const Knowledge*k,BXDoc*d,const BXQuestion*q,BXSpan s,BXAlign r,BXRank*rank){
    /* For generic or property requests the matching subject chooses a
     * predicate. For event questions the aligned finite predicate is the
     * pivot, with passive roles reversed explicitly. */
    for(size_t v=s.a;v<s.z;v++){
        BXWord*w=d->w+v;int pm=bx_pmatch(q,w);
        bool cop=bx_cop(w->text),verb=bx_verb(k,w);
        if(!verb)continue;
        bool generic=q->generic||q->pivot==SIZE_MAX||q->type==BX_ACTION||q->type==BX_NAME||q->type==BX_PROPERTY||q->type==BX_DESCRIPTION||q->type==BX_CLASS;
        if(pm<2&&!generic&&!(cop&&(q->type==BX_CLASS||q->type==BX_PROPERTY||q->type==BX_NAME)))continue;
        if(bx_aux(w->text)&&!cop&&v+1<s.z&&bx_verb(k,d->w+v+1)&&!bx_eq(w->root,"have"))continue;
        BXSpan actor=bx_local_subject(k,d,q,s,v);bool actor_ok=bx_has_actor(q,d,actor);
        int actor_hits=0;for(size_t a=actor.a;a<actor.z;a++)if(bx_anymatch(q,d->w+a))actor_hits++;
        bool passive=bx_passive(d,s.a,v);
        size_t oa=v+1;
        while(oa<s.z&&(bx_adverb(d->w[oa].text)||bx_eq(d->w[oa].text,"not")||bx_aux(d->w[oa].text)))oa++;
        if(oa>=s.z&&q->type!=BX_PERSON&&q->type!=BX_OBJECT&&q->type!=BX_ACTION)continue;
        size_t oz=oa<s.z?(q->type==BX_OBJECT?bx_object_end(k,d,oa,s.z):bx_np_end(k,d,oa,s.z,q->list)):oa;
        int quality=24+pm*3+(actor_hits?6:0);
        if(q->type==BX_PERSON){
            if(q->subject||q->aux==SIZE_MAX){
                if(passive){for(size_t j=v+1;j<s.z;j++){
                    if(bx_comma(d,j-1,j)||bx_hard_gap(d,j-1,j)||bx_conj(d->w[j].text))break;
                    if(bx_eq(d->w[j].text,"by")&&j+1<s.z){size_t a=j+1,z=bx_np_end(k,d,a,s.z,q->list);if(bx_type_person(k,d,(BXSpan){a,z}))bx_add(d,q,s,(BXSpan){a,z},r,quality+17,rank);}
                }}
                else if(pm>=2&&actor.a<actor.z&&bx_type_person(k,d,actor))bx_add(d,q,s,actor,r,quality+17,rank);
            }else if(actor_ok||passive){
                if(!q->to&&oa<oz&&bx_type_person(k,d,(BXSpan){oa,oz}))bx_add(d,q,s,(BXSpan){oa,oz},r,quality+13,rank);
                for(size_t j=v+1;j<s.z;j++)if((bx_eq(d->w[j].text,"to")||bx_eq(d->w[j].text,"with")||bx_eq(d->w[j].text,"by")||bx_eq(d->w[j].text,"from"))&&j+1<s.z){
                    if(q->to&&!bx_eq(d->w[j].text,"to"))continue;
                    if(q->from&&!bx_eq(d->w[j].text,"from"))continue;
                    size_t a=j+1,z=bx_np_end(k,d,a,s.z,q->list);if(bx_type_person(k,d,(BXSpan){a,z}))bx_add(d,q,s,(BXSpan){a,z},r,quality+10,rank);
                }
                if(!q->to&&!q->from&&cop&&actor.a<actor.z&&bx_type_person(k,d,actor)&&!actor_hits)bx_add(d,q,s,actor,r,quality+9,rank);
            }
        }
        if(q->type==BX_PLACE&&actor_ok&&bx_motion(w->root)&&oa<oz&&bx_type_place(k,d,(BXSpan){oa,oz},true))bx_add(d,q,s,(BXSpan){oa,oz},r,quality+10,rank);
        if(q->type==BX_ACTION&&actor_ok&&(actor_hits||q->pron||pm>=3)){
            if(cop&&oa<s.z&&bx_verb(k,d->w+oa)){size_t z=bx_clause_end(d,oa,s.z,32);bx_add(d,q,s,(BXSpan){oa,z},r,quality+13,rank);}
            else if(!bx_aux(w->text)){size_t z=bx_clause_end(d,v,s.z,32);if(q->subject&&actor.a<actor.z)bx_add(d,q,s,(BXSpan){actor.a,z},r,quality+10,rank);else bx_add(d,q,s,(BXSpan){v,z},r,quality+16,rank);}
        }
        if(q->type==BX_OBJECT){
            if(q->subject&&pm>=2&&actor.a<actor.z){if(passive){for(size_t j=v+1;j<s.z;j++)if(bx_eq(d->w[j].text,"by")&&j+1<s.z)bx_add(d,q,s,(BXSpan){j+1,bx_np_end(k,d,j+1,s.z,q->list)},r,quality+10,rank);}else bx_add(d,q,s,actor,r,quality+13,rank);}
            if((!q->subject||cop)&&actor_ok&&oa<oz&&!bx_prep(d->w[oa].text)&&!bx_conj(d->w[oa].text)){
                if(pm>=2||(cop&&actor_hits)||(generic&&actor_hits))bx_add(d,q,s,(BXSpan){oa,oz},r,quality+11,rank);
                /* Clausal objects of report/cognition verbs. */
                if(bx_eq(d->w[oa].text,"that")&&oa+1<s.z)bx_add(d,q,s,(BXSpan){oa+1,bx_clause_end(d,oa+1,s.z,28)},r,quality+13,rank);
            }
            if(actor_ok&&(!q->subject||cop)&&v+2<s.z)for(size_t j=v+1;j<s.z;j++)if(bx_prep(d->w[j].text)&&j+1<s.z){
                bool requested=false;for(size_t h=q->first+1;h<q->n;h++)if(bx_eq(q->w[h].text,d->w[j].text))requested=true;
                if(requested&&pm>=2){size_t a=j+1,z=bx_np_end(k,d,a,s.z,q->list);bx_add(d,q,s,(BXSpan){a,z},r,quality+16,rank);}
            }
        }
        if((q->type==BX_PROPERTY||q->type==BX_DESCRIPTION||q->type==BX_CLASS||q->type==BX_NAME)&&actor_ok&&oa<oz&&(cop||pm>=2)&&(actor_hits||pm>=3)){
            if(q->type==BX_NAME&&(bx_eq(d->w[oa].root,"call")||bx_eq(d->w[oa].root,"name")||bx_eq(d->w[oa].root,"know")||(bx_eq(w->root,"call")&&!bx_call_label(d,v,oa,s.z))))continue;
            size_t z=oz;
            if(q->type==BX_DESCRIPTION&&cop)z=bx_clause_end(d,oa,s.z,22);
            bx_add(d,q,s,(BXSpan){oa,z},r,quality+17,rank);
        }
        if(q->type==BX_METHOD&&actor_ok&&pm>=2&&oa<oz&&!bx_prep(d->w[oa].text)&&!bx_conj(d->w[oa].text))bx_add(d,q,s,(BXSpan){oa,oz},r,quality+2,rank);
    }
}
static void bx_nominal(const Knowledge*k,BXDoc*d,const BXQuestion*q,BXSpan s,BXAlign r,BXRank*rank){
    /* A bare name anywhere in a sentence is not the agent of a queried
     * event. Active subjects and bounded passive by-phrases provide the
     * evidence for this question type. */
    if(q->type==BX_PERSON&&(((q->subject||q->aux==SIZE_MAX)&&q->pivot!=SIZE_MAX&&!q->generic)||q->to||q->from))return;
    if(q->type==BX_OBJECT&&q->pivot!=SIZE_MAX)return;
    if(q->type==BX_PERSON||q->type==BX_NAME||q->type==BX_PLACE||q->type==BX_CLASS||q->type==BX_OBJECT||q->type==BX_PROPERTY||q->type==BX_DESCRIPTION){
        for(size_t i=s.a;i<s.z;i++){
            BXWord*w=d->w+i;
            if(bx_namestart(w)&&(!i||!bx_nameword(d->w+i-1)||bx_comma(d,i-1,i)||bx_hard_gap(d,i-1,i))){
                size_t z=bx_name_end(d,i,s.z);int quality=10;
                if(q->type==BX_PERSON&&bx_type_person(k,d,(BXSpan){i,z}))quality=21;
                else if(q->type==BX_NAME)quality=21;
                else if(q->type==BX_PLACE&&bx_type_place(k,d,(BXSpan){i,z},true))quality=19;
                if(quality>10&&r.pivot>=2)bx_add(d,q,s,(BXSpan){i,z},r,quality,rank);
                /* Explicit apposition or parenthetical description binds
                 * the queried name to a role/class. */
                bool match=false;for(size_t j=i;j<z;j++)if(bx_anymatch(q,d->w+j))match=true;
                if(match&&z<s.z&&(bx_comma(d,z-1,z)||bx_gap(d->w+z-1,d->w+z,"("))&&(q->type==BX_DESCRIPTION||q->type==BX_CLASS||q->type==BX_PROPERTY||q->type==BX_OBJECT||q->type==BX_NAME)){
                    size_t e=bx_np_end(k,d,z,s.z,false);if(e>z)bx_add(d,q,s,(BXSpan){z,e},r,39,rank);
                }
            }
            if(bx_anymatch(q,w)){
                if(q->type==BX_CLASS&&q->head!=SIZE_MAX&&bx_tmatch(q,w,q->head)>=3&&i>s.a){
                    size_t a=i;while(a>s.a&&i-a<5&&!bx_stop(d->w[a-1].text)&&!bx_hard_gap(d,a-1,a)&&!bx_comma(d,a-1,a)&&!bx_aux(d->w[a-1].text))a--;
                    if(a<i)bx_add(d,q,s,(BXSpan){a,i},r,42,rank);
                }
                if((q->type==BX_NAME||q->type==BX_PERSON)&&i+1<s.z&&bx_comma(d,i,i+1)){
                    size_t a=i+1;while(a<s.z&&bx_det(d->w[a].text))a++;
                    if(a<s.z&&bx_namestart(d->w+a))bx_add(d,q,s,(BXSpan){a,bx_name_end(d,a,s.z)},r,44,rank);
                }
                if(i+1<s.z&&bx_gap(w,d->w+i+1,":")){size_t a=i+1,z=bx_clause_end(d,a,s.z,28);bx_add(d,q,s,(BXSpan){a,z},r,37,rank);}
                /* Named entity adjacent to matching class or descriptor,
                 * e.g. "the composer Lina", "Lina, a composer". */
                if((q->type==BX_NAME||q->type==BX_PERSON||q->type==BX_OBJECT)&&i+1<s.z&&bx_namestart(d->w+i+1))bx_add(d,q,s,(BXSpan){i+1,bx_name_end(d,i+1,s.z)},r,35,rank);
                if((q->type==BX_NAME||q->type==BX_PERSON||q->type==BX_OBJECT)&&i>s.a){
                    size_t a=i;while(a>s.a&&i-a<5&&bx_nameword(d->w+a-1)&&!bx_hard_gap(d,a-1,a))a--;
                    if(a<i)bx_add(d,q,s,(BXSpan){a,i},r,33,rank);
                }
            }
        }
    }
    /* Explicit reason across a sentence boundary: "Because..." or
     * "That is why..." has a different source coordinate than its effect. */
    if(q->type==BX_REASON&&s.a<s.z&&(bx_eq(d->w[s.a].text,"because")||bx_eq(d->w[s.a].text,"since")))bx_add(d,q,s,s,r,36,rank);
}
static void bx_cause_bridge(const BXDoc*d,const BXQuestion*q,size_t i,BXAlign r,BXRank*rank){
    if(q->type!=BX_REASON)return;
    BXSpan s=d->s[i];const BXWord*w=d->w+s.a;
    bool consequence=bx_eq(w->text,"therefore")||bx_eq(w->text,"thus")||bx_eq(w->text,"consequently")||bx_eq(w->text,"so")||
        (s.z-s.a>=3&&bx_eq(w->text,"as")&&bx_eq(w[1].text,"a")&&bx_eq(w[2].text,"result"))||
        (s.z-s.a>=3&&bx_eq(w->text,"that")&&bx_eq(w[1].root,"be")&&bx_eq(w[2].text,"why"));
    if(consequence&&i>0){BXSpan p=d->s[i-1];if(p.z-p.a<=32)bx_add(d,q,(BXSpan){p.a,s.z},p,r,49,rank);}
    if(i+1<d->ns){
        BXSpan n=d->s[i+1];size_t a=n.a,end=a+5<n.z?a+5:n.z;
        for(size_t j=a;j<end;j++){
            if(bx_eq(d->w[j].text,"because")||bx_eq(d->w[j].text,"since")){
                if(j==a||(j>=a+2&&bx_pron(d->w[a].text)&&bx_eq(d->w[a+1].root,"be"))){size_t z=bx_clause_end(d,j,n.z,32);bx_add(d,q,(BXSpan){s.a,n.z},(BXSpan){j,z},r,49,rank);}break;
            }
            if(j+2<n.z&&bx_eq(d->w[j].root,"reason")&&bx_eq(d->w[j+1].root,"be")){
                size_t v=j+2;if(bx_eq(d->w[v].text,"that"))v++;if(v<n.z)bx_add(d,q,(BXSpan){s.a,n.z},(BXSpan){v,n.z},r,49,rank);break;
            }
        }
    }
}
static bool bx_object_position(const BXDoc*d,const BXQuestion*q,BXResult x){
    for(size_t i=x.proof.a;i<x.span.a;i++)if(bx_pmatch(q,d->w+i)>=3)return true;
    return false;
}
bool reading_broad_extract(const Knowledge*k,const char*body,const char*question,Evidence*out){
    if(!body||!question||!out||!chat_is_english(question))return true;
    BXQuestion q={0};if(!bx_parse(k,question,&q))return true;
    BXDoc d={0};if(!bx_document(body,&d)){free(d.w);free(d.s);return false;}
    bx_align_words(k,&d,&q);BXRank rank={0};
    for(size_t i=0;i<d.ns;i++){
        BXSpan s=d.s[i],prev=i?d.s[i-1]:(BXSpan){0,0};BXAlign r=bx_align(&d,&q,s,prev);
        if(!bx_relevant(&q,r)||!bx_context_licensed(&d,&q,s)||!bx_constraints_licensed(k,&d,&q,s,prev)||!bx_aspect_licensed(&d,&q,s))continue;
        if(r.negated&&!q.negative)continue;
        if(s.z<s.a+2)continue;
        const char*end=d.w[s.z-1].z;while(*end&&isspace((unsigned char)*end)&&*end!='\n'&&*end!='\r')end++;
        if(*end=='?')continue;
        bx_typed(k,&d,&q,s,r,&rank);bx_predicates(k,&d,&q,s,r,&rank);bx_nominal(k,&d,&q,s,r,&rank);bx_cause_bridge(&d,&q,i,r,&rank);
    }
    bool ok=true;
    if(rank.best.valid&&rank.best.score>=52&&bx_answer_class(k,&d,&q,rank.best.span)){
        BXResult a=rank.best;BXResult b=rank.other;
        bool overlap=b.valid&&a.proof.a==b.proof.a&&a.span.a<b.span.z&&b.span.a<a.span.z;
        /* Unequal candidate confidence selects the source coordinate, not
         * a claim of truth. Distinct tied readings remain unadopted. */
        bool composite=b.valid&&!overlap&&a.proof.a!=b.proof.a&&q.type==BX_OBJECT&&q.nt==2&&!q.generic&&!q.subject&&q.pivot!=SIZE_MAX&&a.score-b.score<=18&&
            bx_object_position(&d,&q,a)&&bx_object_position(&d,&q,b);
        if(composite){
            BXResult first=a.proof.a<b.proof.a?a:b,second=a.proof.a<b.proof.a?b:a;
            const char*fa=d.w[first.span.a].a,*fz=d.w[first.span.z-1].z,*sa=d.w[second.span.a].a,*sz=d.w[second.span.z-1].z;
            const char*pa=d.w[first.proof.a].a,*pz=d.w[second.proof.z-1].z;if(*pz=='.'||*pz=='!'||*pz=='?')pz++;
            ChatBuf v={0};bool made=cb_addn(&v,fa,(size_t)(fz-fa))&&cb_add(&v," and ")&&cb_addn(&v,sa,(size_t)(sz-sa));char *proof=chat_slice(pa,(size_t)(pz-pa));
            ok=made&&proof&&evidence_add(out,v.s,"提示資料の複数同一作用の座標",proof,"reading-broad-extract-list-v1");free(v.s);free(proof);
        }else if(!b.valid||overlap||a.score-b.score>=2){
            const char*start=d.w[a.span.a].a,*stop=d.w[a.span.z-1].z,*pa=d.w[a.proof.a].a,*pz=d.w[a.proof.z-1].z;
            if(*pz=='.'||*pz=='!'||*pz=='?')pz++;
            char*value=chat_slice(start,(size_t)(stop-start)),*proof=chat_slice(pa,(size_t)(pz-pa));
            if(!value||!proof)ok=false;else ok=evidence_add(out,value,"提示資料の意味・役割座標",proof,"reading-broad-extract-v1");
            free(value);free(proof);
        }
    }
    free(d.w);free(d.s);return ok;
}
