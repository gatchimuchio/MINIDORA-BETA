/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 資料に明示された肯否命題を主体・述語・対象・時制・様相・作用域へ
 * 分解する読解提供子。照合結果は根拠としてのみ返し、採否は既存判断系が行う。
 * 無言・語句の不在・類似度だけでは反証を生成しない。 */
#define BP_WORDS 256u
#define BP_QUESTIONS 20u
#define BP_SENT_LIMIT 4096u
typedef struct {const char *a,*z;char t[80];bool upper;} BPWord;
typedef struct {const BPWord *w;size_t a,z;} BPRange;
typedef struct {const char *a,*z;} BPSpan;
typedef enum {BP_ACTION,BP_STATE,BP_HAVE,BP_MODAL,BP_PROGRESS,BP_PERFECT} BPKind;
typedef enum {BP_ANY,BP_PRESENT,BP_PAST,BP_FUTURE} BPTime;
typedef enum {BP_NO=0,BP_MATCH=1,BP_OPPOSITE=2} BPMatch;
typedef struct {
    BPRange subject,object;BPKind kind;BPTime time;
    const BPWord*verb;const char*modal;bool neg;
} BPFrame;
typedef struct {
    bool yes,no,identity_conflict;BPSpan positive,negative;
    /* The full explicitly described subject, not just the requested suffix. */
    char identity[13*81];
} BPResult;
typedef struct {BPRange subject;BPSpan proof;bool valid;} BPAnchor;
static bool bp_eq(const BPWord*w,const char*s){return !strcmp(w->t,s);}
static bool bp_in(const BPWord*w,const char*const*v){for(size_t i=0;v[i];i++)if(bp_eq(w,v[i]))return true;return false;}
#define BP_ONE(w,...) bp_in((w),(const char*const[]){__VA_ARGS__,NULL})
static bool bp_num(const BPWord*w){return isdigit((unsigned char)w->t[0])!=0;}
static bool bp_word(const BPWord*w){return isalnum((unsigned char)w->t[0])!=0||(unsigned char)w->t[0]>=128;}
static bool bp_article(const BPWord*w){return BP_ONE(w,"a","an","the");}
static bool bp_title(const BPWord*w){return BP_ONE(w,"mr","mrs","ms","dr","sir","lady","professor","doctor");}
static bool bp_prep(const BPWord*w){
    return BP_ONE(w,"in","on","at","of","to","from","with","without","for","by","about","into","onto",
                  "through","under","over","around","near","behind","beside","before","after","during",
                  "across","along","between","among","inside","outside","toward","towards","against",
                  "above","below","beyond","upon","until","off","as","than","within");
}
static bool bp_link(const BPWord*w){return BP_ONE(w,"and","but","or","nor","yet","so","because","although","though","while","when","once","since","unless","if","whether","however","therefore","then");}
static bool bp_pron(const BPWord*w){return BP_ONE(w,"he","she","it","they","i","we","you","me","him","her","them","us","his","hers","ours","theirs","your","my","our","their","its");}
static bool bp_articleish(const BPWord*w){return bp_article(w)||bp_title(w);}
static bool bp_adv(const BPWord*w){
    return BP_ONE(w,"really","actually","just","still","already","also","even","directly","straight","immediately","suddenly","finally","eventually","then","quickly","slowly","quietly","loudly","carefully","happily","sadly","easily","clearly","mainly","mostly","usually","often","sometimes","always","currently","now","today","yesterday","tomorrow","only","exactly","nearly","almost","very","rather","quite");
}
static bool bp_pure_adv(const BPWord*w){return bp_adv(w)&&!BP_ONE(w,"always","usually","often","sometimes","only","exactly","nearly","almost","very","currently","now","today","yesterday","tomorrow");}
static bool bp_neg(const BPWord*w){return BP_ONE(w,"not","never","no","neither");}
static bool bp_uncertain(const BPWord*w){
    return BP_ONE(w,"perhaps","maybe","possibly","probably","allegedly","apparently","seemingly","supposedly","if","unless","whether","pretend","pretended","imagine","imagined","hypothetically");
}
static bool bp_report(const BPWord*w){
    return BP_ONE(w,"say","said","says","saying","tell","told","tells","asked","asks","reported","reports","claim","claimed","claims","believe","believed","believes","think","thought","thinks","hope","hoped","hopes","wish","wished","wishes","want","wanted","wants","plan","planned","plans","try","tried","tries","assume","assumed","assumes","suppose","supposed","supposes","seemed","seems","appeared","appears","considered","consider","suggested","suggests","wondered","wonder","wondering","remembered","remember","forgot","forget","decided","decide","promised","promise","intended","intend","expected","expect","dreamed","dream","thought","suspected","suspect");
}
static bool bp_be(const BPWord*w){return BP_ONE(w,"am","is","are","was","were","be","been","being");}
static bool bp_have(const BPWord*w){return BP_ONE(w,"have","has","had");}
static bool bp_do(const BPWord*w){return BP_ONE(w,"do","does","did");}
static bool bp_modal(const BPWord*w){return BP_ONE(w,"can","could","will","would","shall","should","must","may","might");}
static bool bp_aux(const BPWord*w){return bp_be(w)||bp_have(w)||bp_do(w)||bp_modal(w);}
static BPTime bp_tense(const BPWord*w){
    if(BP_ONE(w,"was","were","did","had","could","would"))return BP_PAST;
    if(BP_ONE(w,"will","shall"))return BP_FUTURE;
    if(BP_ONE(w,"am","is","are","do","does","have","has","can","may","must","should","might"))return BP_PRESENT;
    return BP_ANY;
}
static bool bp_sentence(const char **cursor,BPSpan*out){
    const char*p=*cursor;while(*p&&isspace((unsigned char)*p))p++;
    if(!*p)return false;
    const char*a=p;
    while(*p){
        if(*p=='!'||*p=='?'||*p=='\n'){p++;break;}
        if(*p=='.'){
            if(p>a&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)p[1])){p++;continue;}
            if(p[1]&&!isspace((unsigned char)p[1])&&p[1]!='"'&&p[1]!='\''){p++;continue;}
            const char*b=p;while(b>a&&isalpha((unsigned char)b[-1]))b--;
            if((p-b==1&&isupper((unsigned char)*b))||(p-b==2&&(!strncmp(b,"Mr",2)||!strncmp(b,"Ms",2)||!strncmp(b,"Dr",2)))||(p-b==3&&!strncmp(b,"Mrs",3))){p++;continue;}
            p++;while(*p&&(*p=='"'||*p=='\''))p++;break;
        }
        p++;
    }
    *out=(BPSpan){a,p};*cursor=p;return true;
}
static bool bp_store(BPWord*w,size_t*n,const char*a,const char*z,const char*t){
    if(*n==BP_WORDS)return false;
    BPWord*p=&w[(*n)++];*p=(BPWord){0};p->a=a;p->z=z;p->upper=isupper((unsigned char)*a)!=0;
    size_t k=t?strlen(t):(size_t)(z-a);if(k>=sizeof p->t)return false;
    for(size_t i=0;i<k;i++)p->t[i]=(char)tolower((unsigned char)(t?t[i]:a[i]));
    return true;
}
/* Contractions are normalized before proposition construction, retaining their
 * original byte ranges so evidence is never reconstructed text. */
static size_t bp_tokenize(BPSpan s,BPWord*w){
    size_t n=0;const char*p=s.a;
    while(p<s.z){
        if(isspace((unsigned char)*p)){p++;continue;}
        const char*a=p;unsigned char c=(unsigned char)*p;
        if(isalnum(c)||c>=128){
            p++;
            while(p<s.z){unsigned char d=(unsigned char)*p;
                if(isalnum(d)||d>=128){p++;continue;}
                if((*p=='\''||*p=='-')&&p+1<s.z&&isalnum((unsigned char)p[1])){p++;continue;}break;
            }
        }else p++;
        size_t len=(size_t)(p-a);
        if(len>=80)return BP_WORDS;
        char t[80];for(size_t j=0;j<len;j++)t[j]=(char)tolower((unsigned char)a[j]);t[len]=0;
        const char*base=NULL;
        static const struct {const char*s,*b;} negative[]={
            {"isn't","is"},{"aren't","are"},{"wasn't","was"},{"weren't","were"},{"don't","do"},{"doesn't","does"},{"didn't","did"},
            {"haven't","have"},{"hasn't","has"},{"hadn't","had"},{"can't","can"},{"cannot","can"},{"couldn't","could"},{"won't","will"},
            {"wouldn't","would"},{"shouldn't","should"},{"mustn't","must"},{"mightn't","might"},{"shan't","shall"}
        };
        for(size_t j=0;j<sizeof negative/sizeof negative[0];j++)if(!strcmp(t,negative[j].s)){base=negative[j].b;break;}
        if(base){if(!bp_store(w,&n,a,p,base)||!bp_store(w,&n,a,p,"not"))return BP_WORDS;continue;}
        const char*apost=strchr(t,'\'');
        if(apost){
            char head[80];size_t h=(size_t)(apost-t);memcpy(head,t,h);head[h]=0;
            bool phead=!strcmp(head,"he")||!strcmp(head,"she")||!strcmp(head,"it")||!strcmp(head,"they")||
                      !strcmp(head,"we")||!strcmp(head,"you")||!strcmp(head,"i")||!strcmp(head,"there");
            const char*tail=NULL;
            if(phead&&(!strcmp(apost,"'re")))tail="are";
            else if(phead&&!strcmp(apost,"'m"))tail="am";
            else if(phead&&!strcmp(apost,"'ve"))tail="have";
            else if(phead&&!strcmp(apost,"'ll"))tail="will";
            else if(phead&&!strcmp(apost,"'s")){
                /* Pronoun+'s+participle is ambiguous between be/have;
                   the conservative be reading is omitted if followed by been. */
                const char*x=p;while(x<s.z&&isspace((unsigned char)*x))x++;
                tail=(s.z-x>=4&&!strncmp(x,"been",4)&&(x+4==s.z||!isalnum((unsigned char)x[4])))?"has":"is";
            }
            if(tail){if(!bp_store(w,&n,a,p,head)||!bp_store(w,&n,a,p,tail))return BP_WORDS;continue;}
        }
        if(!bp_store(w,&n,a,p,NULL))return BP_WORDS;
    }
    return n;
}
static size_t bp_end(const BPWord*w,size_t n){while(n&&BP_ONE(w+n-1,".","?","!",",",";","\"","'"))n--;return n;}
static BPRange bp_trim(BPRange r){
    while(r.a<r.z&&(!bp_word(r.w+r.a)||bp_articleish(r.w+r.a)))r.a++;
    while(r.z>r.a&&!bp_word(r.w+r.z-1))r.z--;
    return r;
}
static BPRange bp_range(const BPWord*w,size_t a,size_t z){return (BPRange){w,a,z};}
static bool bp_named(BPRange r){
    r=bp_trim(r);if(r.a>=r.z)return false;
    for(size_t i=r.a;i<r.z;i++)if(!r.w[i].upper&&!BP_ONE(r.w+i,"of","and","de","van","von"))return false;
    return true;
}
static bool bp_verbform(const Knowledge*k,const BPWord*w,unsigned flags){
    if(!bp_word(w)||bp_num(w)||bp_article(w)||bp_prep(w)||bp_link(w)||bp_pron(w))return false;
    if(bp_aux(w))return true;
    LexVerbs v={0};if(!lexical_verbs(k,w->t,&v))return false;
    for(size_t i=0;i<v.count;i++)if(v.candidates[i].forms&flags)return true;
    return false;
}
static bool bp_semword(const Knowledge*k,const BPWord*a,const BPWord*b,unsigned pos){
    if(bp_eq(a,b->t))return true;
    if(!bp_word(a)||!bp_word(b)||bp_num(a)||bp_num(b)||bp_prep(a)||bp_prep(b)||bp_link(a)||bp_link(b)||bp_pron(a)||bp_pron(b))return false;
    if(pos==LEX_NOUN&&lexical_noun_equal(a->t,b->t))return true;
    if(k->lexicon&&!a->upper&&!b->upper&&lexicon_equivalent(k->lexicon,a->t,b->t,LEX_EN,pos))return true;
    return false;
}
/* Affirmation and refutation both require predicate identity. A related
 * dictionary candidate or a hand-written synonym family does not establish
 * equivalence of the proposition in context. */
static bool bp_verb_pair(const Knowledge*k,const BPWord*a,const BPWord*b,unsigned form){
    LexVerbs x={0},y={0};bool ax=lexical_verbs(k,a->t,&x),by=lexical_verbs(k,b->t,&y);
    if(ax&&by&&!x.limited&&!y.limited){
        for(size_t i=0;i<x.count;i++)if(x.candidates[i].forms&form)
            for(size_t j=0;j<y.count;j++){
                const char*u=x.candidates[i].lemma,*v=y.candidates[j].lemma;
                if(!strcmp(u,v))return true;
                if(k->lexicon&&x.count==1&&y.count==1&&lexicon_equivalent(k->lexicon,u,v,LEX_EN,LEX_VERB))return true;
            }
    }
    /* Exact surface is safe only where the source has the requested form. */
    return bp_eq(a,b->t)&&bp_verbform(k,a,form);
}
static bool bp_subject_valid(BPRange r){
    r=bp_trim(r);
    if(r.a==r.z||r.z-r.a>13||bp_pron(r.w+r.a))return false;
    for(size_t i=r.a;i<r.z;i++){
        const BPWord*t=r.w+i;
        if(!bp_word(t)||bp_aux(t)||bp_neg(t)||bp_uncertain(t)||BP_ONE(t,"or","nor","because","if","unless","that","whether","who","which","what"))return false;
    }
    return true;
}
static bool bp_subject_match(const Knowledge*k,BPRange actual,BPRange asked){
    actual=bp_trim(actual);asked=bp_trim(asked);
    if(actual.a>=actual.z||asked.a>=asked.z)return false;
    size_t j=actual.a,q=asked.a;
    bool named=bp_named(asked);
    for(;j<actual.z&&q<asked.z;j++){
        if(bp_articleish(actual.w+j))continue;
        while(q<asked.z&&bp_articleish(asked.w+q))q++;
        if(q==asked.z)break;
        const BPWord*x=actual.w+j,*y=asked.w+q;
        if(bp_eq(x,y->t)||(!named&&!x->upper&&!y->upper&&bp_semword(k,x,y,LEX_NOUN))){q++;continue;}
        /* Extra attributive words may narrow a common nominal subject.
         * Do not cross possessive, prepositional, or coordinated identities. */
        if(named||x->upper||bp_prep(x)||bp_link(x)||strchr(x->t,'\'')||!bp_word(x)||j+1==actual.z||
           bp_aux(x)||bp_report(x)||bp_uncertain(x)||bp_verbform(k,x,LX_PAST|LX_THIRD))return false;
    }
    while(q<asked.z&&bp_articleish(asked.w+q))q++;
    return j==actual.z&&q==asked.z;
}
static bool bp_subject_one(const Knowledge*k,BPRange actual,BPRange asked){
    if(bp_subject_match(k,actual,asked))return true;
    /* Coordinated explicit subjects distribute simple predicate claims. */
    for(size_t p=actual.a;p<actual.z;p++)if(BP_ONE(actual.w+p,"or","nor","with"))return false;
    size_t a=actual.a;
    for(size_t p=a;p<=actual.z;p++)if(p==actual.z||bp_eq(actual.w+p,"and")||bp_eq(actual.w+p,",")){
        if((p!=actual.z||a!=actual.a)&&bp_subject_match(k,bp_range(actual.w,a,p),asked))return true;
        a=p+1;
    }
    return false;
}
/* Competing descriptions cannot be merged just because each individually
 * subsumes the question's description. Keep the full subject identity, even
 * for a source predicate different from the one under test. */
static void bp_record_subject(BPRange sr,BPResult*r){
    BPRange t=bp_trim(sr);char key[sizeof r->identity]={0};size_t n=0;
    for(size_t i=t.a;i<t.z;i++){
        size_t len=strlen(t.w[i].t);
        if(n+len+2>sizeof key){r->identity_conflict=true;return;}
        if(n)key[n++]=' ';
        memcpy(key+n,t.w[i].t,len);n+=len;key[n]=0;
    }
    if(!n)return;
    if(!r->identity[0])memcpy(r->identity,key,n+1);
    else if(strcmp(r->identity,key))r->identity_conflict=true;
}
static void bp_note_subject(const Knowledge*k,BPRange sr,BPRange q,BPResult*r){
    if(bp_subject_match(k,sr,q)){bp_record_subject(sr,r);return;}
    for(size_t p=sr.a;p<sr.z;p++)if(BP_ONE(sr.w+p,"or","nor","with"))return;
    size_t a=sr.a;
    for(size_t p=a;p<=sr.z;p++)if(p==sr.z||BP_ONE(sr.w+p,"and",",")){
        BPRange part=bp_range(sr.w,a,p);
        if(bp_subject_match(k,part,q))bp_record_subject(part,r);
        a=p+1;
    }
}
static bool bp_numeric(const BPWord*w,long *v){
    if(bp_num(w)){char*end=NULL;long x=strtol(w->t,&end,10);if(end&&!*end&&x>=0&&x<10000000){*v=x;return true;}}
    static const char*const num[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty"};
    for(size_t j=0;j<sizeof num/sizeof num[0];j++)if(!strcmp(w->t,num[j])){*v=(long)j;return true;}
    return false;
}
static bool bp_quant(const BPWord*w){
    long n;return bp_numeric(w,&n)||BP_ONE(w,"all","every","each","both","any","some","many","several","much","few","no","none","only","exactly","more","less","least","most","enough");
}
static bool bp_opp(const BPWord*a,const BPWord*b){
    static const char*const pairs[][2]={
        {"alive","dead"},{"open","closed"},{"awake","asleep"},{"empty","full"},{"present","absent"},
        {"wet","dry"},{"light","dark"},{"on","off"},{"true","false"},{"visible","invisible"},
        {"possible","impossible"},{"available","unavailable"},{"legal","illegal"},{"correct","incorrect"},
        {"safe","unsafe"},{"broken","intact"},{"occupied","vacant"},{"public","private"},
        {"enabled","disabled"},{"complete","incomplete"},{"active","inactive"},
        {"successful","unsuccessful"},{"known","unknown"},{"finished","unfinished"},{"asleep","awake"}
    };
    for(size_t j=0;j<sizeof pairs/sizeof pairs[0];j++)if((bp_eq(a,pairs[j][0])&&bp_eq(b,pairs[j][1]))||(bp_eq(b,pairs[j][0])&&bp_eq(a,pairs[j][1])))return true;
    return false;
}
/* A small domain-neutral lexical hierarchy covers ordinary role nouns that
 * can possess specialised dictionary senses. Like inflection tables, these
 * are lexical meaning relations, not facts about named individuals. */
static bool bp_basicclass(const BPWord*a,const BPWord*b){
    if(BP_ONE(b,"person","people","human")&&BP_ONE(a,"man","woman","boy","girl","child","doctor","nurse","teacher","student","worker","employee","farmer","driver","pilot","artist","writer","author","actor","singer","musician","scientist","engineer","soldier","officer","lawyer","judge","athlete","cook","baker","customer","visitor","patient","parent","mother","father","daughter","son","brother","sister","friend","neighbour","neighbor","stranger","husband","wife"))return true;
    if(bp_eq(b,"animal")&&BP_ONE(a,"cat","dog","horse","cow","sheep","goat","lion","tiger","elephant","rabbit","mouse","rat","squirrel","monkey","giraffe","zebra","bear","wolf","deer","donkey","pig","whale","dolphin","shark","salmon","trout","eagle","sparrow","duck","goose","chicken","owl","penguin","frog","snake","lizard","turtle","crocodile","ant","bee","butterfly","spider"))return true;
    if(bp_eq(b,"bird")&&BP_ONE(a,"eagle","sparrow","duck","goose","chicken","owl","penguin","pigeon","crow","swan","parrot","falcon"))return true;
    if(bp_eq(b,"mammal")&&BP_ONE(a,"cat","dog","horse","cow","sheep","goat","lion","tiger","elephant","rabbit","mouse","rat","squirrel","monkey","giraffe","zebra","bear","wolf","deer","donkey","pig","whale","dolphin"))return true;
    if(bp_eq(b,"vehicle")&&BP_ONE(a,"car","truck","bus","van","bicycle","motorcycle","train","tractor","ambulance","airplane","aeroplane"))return true;
    if(bp_eq(b,"fruit")&&BP_ONE(a,"apple","orange","banana","pear","peach","plum","grape","pineapple","mango","strawberry","cherry","apricot","lemon"))return true;
    if(bp_eq(b,"instrument")&&BP_ONE(a,"piano","violin","guitar","flute","trumpet","clarinet","saxophone","cello","drum","harp"))return true;
    return false;
}
static bool bp_word_match(const Knowledge*k,const BPWord*a,const BPWord*b,bool allowclass){
    if(bp_eq(a,b->t))return true;
    long x,y;if(bp_numeric(a,&x)&&bp_numeric(b,&y))return x==y;
    if(bp_semword(k,a,b,LEX_NOUN)||bp_semword(k,a,b,LEX_ADJ))return true;
    if(allowclass&&bp_basicclass(a,b))return true;
    /* Lexical subsumption is directional and requires all source senses. */
    if(allowclass&&k->lexicon&&!a->upper&&!b->upper&&!bp_quant(a)&&!bp_quant(b)&&bp_word(a)&&bp_word(b)&&!bp_prep(a)&&!bp_prep(b)){
        LexClassResult r;ChatBuf proof={0};
        bool ok=lexicon_classify(k->lexicon,a->t,b->t,&r,&proof);free(proof.s);if(ok&&r==LEX_CONFIRMED)return true;
    }
    return false;
}
/* Match a single complement phrase, preserving requested object modifiers,
 * exact numeric bounds and every non-droppable relational marker. */
static BPMatch bp_phrase(const Knowledge*k,BPRange actual,BPRange asked,BPKind kind,bool exact,bool neg){
    BPRange ar=actual,qr=asked;
    while(ar.a<ar.z&&(bp_article(ar.w+ar.a)||bp_pure_adv(ar.w+ar.a)))ar.a++;
    while(qr.a<qr.z&&(bp_article(qr.w+qr.a)||bp_neg(qr.w+qr.a)))qr.a++;
    while(ar.z>ar.a&&!bp_word(ar.w+ar.z-1))ar.z--;
    while(qr.z>qr.a&&!bp_word(qr.w+qr.z-1))qr.z--;
    if(qr.a==qr.z)return BP_MATCH;
    if(ar.a==ar.z)return BP_NO;
    bool qexist=false,qexact=false;
    long aq=-1,qq=-1;
    if(bp_eq(qr.w+qr.a,"any")||bp_eq(qr.w+qr.a,"some")){qexist=true;qr.a++;}
    if(ar.a<ar.z&&BP_ONE(ar.w+ar.a,"only","exactly")){exact=true;ar.a++;}
    if(qr.a<qr.z&&BP_ONE(qr.w+qr.a,"only","exactly")){qexact=true;qr.a++;}
    if(ar.a<ar.z&&bp_numeric(ar.w+ar.a,&aq))ar.a++;
    if(qr.a<qr.z&&bp_numeric(qr.w+qr.a,&qq))qr.a++;
    if(ar.a<ar.z&&BP_ONE(ar.w+ar.a,"some","any","many","several","much","few")){
        if(qexist||qr.a==asked.a||bp_article(asked.w+asked.a)){ar.a++;}
    }
    if(qr.a==qr.z)return BP_NO;
    /* Numeric identity comparisons are justified only by exact values or a
       single explicit possessive state; events otherwise admit repetition. */
    bool numopp=false;
    if(qq>=0){
        if(aq<0&&!(neg&&qq>0))return BP_NO;
        if(aq>=0&&aq!=qq){if(!neg&&(exact||kind==BP_HAVE))numopp=true;else return BP_NO;}
        if(qexact&&!exact&&kind!=BP_HAVE)return BP_NO;
    }else if(qexact)return BP_NO;
    if(aq==0){if(qq<0&&qexist)numopp=true;else if(qq!=0)return BP_NO;}
    if(ar.a>=ar.z)return BP_NO;
    if(kind==BP_STATE&&qr.z-qr.a==1&&ar.z-ar.a==1&&bp_opp(ar.w+ar.a,qr.w+qr.a)&&!neg)return BP_OPPOSITE;
    size_t pos=ar.a,req=qr.a;
    bool qprep=bp_prep(qr.w+qr.a),aprep=bp_prep(ar.w+ar.a);
    if(qprep!=aprep)return BP_NO;
    bool qnamed=bp_named(qr);
    for(;pos<ar.z&&req<qr.z;pos++){
        const BPWord*x=ar.w+pos,*y=qr.w+req;
        if(bp_article(x)&&!bp_eq(x,y->t))continue;
        if(bp_article(y)){req++;pos--;continue;}
        if(bp_word_match(k,x,y,!neg&&kind!=BP_STATE&&!qnamed)){req++;continue;}
        if(bp_pure_adv(x)&&!bp_pure_adv(y))continue;
        /* Premodifiers may be dropped when a final head noun or requested
           attribute agrees. Positional qualifiers are never skipped. */
        if(req==qr.a&&!qprep&&!qnamed&&!bp_prep(x)&&!bp_link(x)&&!bp_quant(x)&&!bp_neg(x)&&bp_word(x)&&pos+1<ar.z&&
           (kind!=BP_STATE||BP_ONE(x,"very","quite","rather","extremely","really")))continue;
        return BP_NO;
    }
    while(req<qr.z&&bp_article(qr.w+req))req++;
    if(req!=qr.z)return BP_NO;
    /* Prevent a prefix from turning a different longer nominal identity
       into the requested object (e.g. "stone castle" vs "stone"). */
    if(pos<ar.z&&!bp_prep(ar.w+pos)&&!bp_link(ar.w+pos)&&bp_word(ar.w+pos)&&!bp_pure_adv(ar.w+pos)&&!BP_ONE(ar.w+pos,"yesterday","today","tomorrow","here","there","last","next"))return BP_NO;
    return numopp?BP_OPPOSITE:BP_MATCH;
}
static bool bp_query_frame(const Knowledge*k,const BPWord*w,size_t a,size_t n,size_t split,BPFrame*f){
    bool qneg=false;size_t start=a+1;
    if(start<n&&bp_eq(w+start,"not")){qneg=true;start++;}
    if(split<=start||split>=n)return false;
    BPRange subj=bp_range(w,start,split);
    if(!bp_subject_valid(subj))return false;
    size_t p=split;
    while(p<n&&(bp_neg(w+p)||bp_pure_adv(w+p))){if(bp_neg(w+p))qneg=true;p++;}
    if(p>=n)return false;
    *f=(BPFrame){subj,bp_range(w,p,n),BP_STATE,bp_tense(w+a),NULL,NULL,qneg};
    if(bp_do(w+a)){
        if(!bp_verbform(k,w+p,LX_BASE))return false;
        f->kind=bp_have(w+p)||BP_ONE(w+p,"own","possess")?BP_HAVE:BP_ACTION;
        f->verb=w+p;f->object.a=p+1;
    }else if(bp_modal(w+a)){
        if(!bp_verbform(k,w+p,LX_BASE))return false;
        f->kind=BP_MODAL;f->modal=w[a].t;f->verb=w+p;f->object.a=p+1;
    }else if(bp_have(w+a)){
        if(bp_verbform(k,w+p,LX_PART)){
            f->kind=BP_PERFECT;f->verb=w+p;f->object.a=p+1;
        }else f->kind=BP_HAVE;
    }else if(bp_be(w+a)){
        if(bp_eq(w+p,"able")||bp_eq(w+p,"unable")){
            if(p+2<n&&bp_eq(w+p+1,"to")&&bp_verbform(k,w+p+2,LX_BASE)){
                f->kind=BP_MODAL;f->modal=f->time==BP_PAST?"could":"can";f->verb=w+p+2;f->object.a=p+3;
                if(bp_eq(w+p,"unable"))f->neg=!f->neg;
            }
        }else if(bp_verbform(k,w+p,LX_ING)&&strlen(w[p].t)>3&&!strcmp(w[p].t+strlen(w[p].t)-3,"ing")){
            f->kind=BP_PROGRESS;f->verb=w+p;f->object.a=p+1;
        }
    }else return false;
    /* Negative quantifier is proposition negation scoped to its complement. */
    if(f->object.a<f->object.z&&bp_eq(w+f->object.a,"no")){f->neg=!f->neg;f->object.a++;}
    return true;
}
static size_t bp_frames(const Knowledge*k,const char*q,BPWord*w,BPFrame*f){
    size_t n=bp_tokenize((BPSpan){q,q+strlen(q)},w);
    if(n>=BP_WORDS)return 0;
    n=bp_end(w,n);size_t a=0;
    if(n>1&&BP_ONE(w,"and","but","so"))a++;
    if(n<=a+2||!bp_aux(w+a))return 0;
    /* Disjunctive/alternative questions are not yes/no propositions. */
    for(size_t j=a+1;j<n;j++)if(BP_ONE(w+j,"or","nor","either","unless","if","whether","maybe","perhaps"))return 0;
    size_t count=0;
    for(size_t b=a+2;b<n;b++){
        BPFrame x;
        if(bp_query_frame(k,w,a,n,b,&x)){
            if(count==BP_QUESTIONS)return 0;
            f[count++]=x;
        }
    }
    return count;
}
/* Find the attached complement, splitting coordinated objects/attributes and
 * relational adjuncts only within the same finite proposition. */
static BPMatch bp_objects(const Knowledge*k,BPRange a,const BPFrame*q,bool neg){
    BPRange req=q->object;
    if(req.a>=req.z)return BP_MATCH;
    bool exact=false,qrel=bp_prep(req.w+req.a);
    for(size_t i=a.a;i<a.z;i++)if(bp_eq(a.w+i,"exactly")||bp_eq(a.w+i,"only"))exact=true;
    for(size_t i=a.a;i<a.z;i++)if(BP_ONE(a.w+i,"or","nor")||(neg&&bp_eq(a.w+i,"and")))return BP_NO;
    BPMatch result=bp_phrase(k,a,req,q->kind,exact,neg);
    if(result!=BP_NO)return result;
    /* Each item in a positive explicit conjunction can be requested.
       Negative conjunction is not distributed (not (x and y) does not mean
       not x, not y). A disjunction establishes neither item. */
    for(size_t i=a.a;i<a.z;i++)if(BP_ONE(a.w+i,"or","nor"))return BP_NO;
    size_t start=a.a;
    for(size_t i=a.a;i<=a.z;i++){
        bool boundary=i==a.z||(i<a.z&&BP_ONE(a.w+i,",","and","but"));
        if(boundary){
            if(!neg||start==a.a){
                BPMatch m=bp_phrase(k,bp_range(a.w,start,i),req,q->kind,exact,neg);
                if(m!=BP_NO)return m;
            }
            if(i<a.z&&bp_eq(a.w+i,"but"))break;
            start=i+1;
        }
    }
    if(qrel){
        /* A requested location/time/manner/recipient must retain its exact
           prepositional role; intervening non-requested direct arguments
           do not prevent the relation from being observed. */
        for(size_t i=a.a;i<a.z;i++)if(bp_eq(a.w+i,req.w[req.a].t)){
            if(i>a.a&&BP_ONE(a.w+i-1,"not","never"))continue;
            size_t stop=i+1;
            while(stop<a.z&&!bp_link(a.w+stop)&&!BP_ONE(a.w+stop,",",";"))stop++;
            BPMatch m=bp_phrase(k,bp_range(a.w,i,stop),req,q->kind,exact,neg);
            if(m!=BP_NO)return m;
        }
    }
    return BP_NO;
}
static bool bp_temporal_compatible(BPTime requested,BPTime observed){
    return requested==BP_ANY||requested==observed;
}
static unsigned bp_action_form(BPTime t){
    return t==BP_PAST?(LX_PAST|LX_PART):t==BP_PRESENT?(LX_THIRD|LX_BASE):LX_BASE;
}
static bool bp_modal_equal(const char*q,const char*a){
    if(!q||!a)return false;
    if(!strcmp(q,a))return true;
    return (!strcmp(q,"will")&&!strcmp(a,"shall"))||(!strcmp(q,"shall")&&!strcmp(a,"will"));
}
/* Parse source finite verb phrase at a known subject boundary. The
 * comparison retains modal/aspect distinctions and explicitly projects
 * "able/unable to" into ability rather than occurrence. */
static bool bp_predicate(const Knowledge*k,const BPWord*w,size_t p,size_t z,const BPFrame*q,size_t*object,bool*negative){
    bool neg=false,owning=false;size_t at=p;
    while(at<z&&(bp_pure_adv(w+at)||bp_neg(w+at))){if(bp_neg(w+at)&&!(at+1<z&&bp_eq(w+at+1,"only")))neg=true;at++;}
    if(at>=z)return false;
    const BPWord*t=w+at;
    if(bp_uncertain(t))return false;
    BPTime time=bp_tense(t);bool aux=bp_aux(t);
    if(q->kind==BP_STATE){
        if(!bp_be(t)||!bp_temporal_compatible(q->time,time))return false;
        at++;
    }else if(q->kind==BP_HAVE){
        if(bp_have(t)){
            if(q->verb&&BP_ONE(q->verb,"own","possess"))return false;
            if(!bp_temporal_compatible(q->time,time))return false;
            at++;
            /* have+participle is aspect, not possession. */
            if(at<z&&bp_verbform(k,w+at,LX_PART)&&!bp_article(w+at)&&!bp_quant(w+at)&&!bp_eq(w+at,"no")&&!bp_eq(w+at,"not")&&q->object.a<q->object.z&&!bp_word_match(k,w+at,q->object.w+q->object.a,false))return false;
        }else if(bp_do(t)){
            if(!bp_temporal_compatible(q->time,time))return false;
            at++;
            if(at<z&&bp_eq(w+at,"not")){neg=true;at++;}
            if(at>=z||!BP_ONE(w+at,"have","own","possess"))return false;
            owning=BP_ONE(w+at,"own","possess");
            if(q->verb&&BP_ONE(q->verb,"own","possess")&&bp_eq(w+at,"have"))return false;
            at++;
        }else{
            BPWord hv={0};strcpy(hv.t,"own");BPWord ps={0};strcpy(ps.t,"possess");
            bool own=bp_verb_pair(k,t,&hv,bp_action_form(q->time)),poss=bp_verb_pair(k,t,&ps,bp_action_form(q->time));
            if(!own&&!poss)return false;
            owning=true;
            at++;
        }
    }else if(q->kind==BP_MODAL){
        if(bp_modal(t)){
            if(!bp_modal_equal(q->modal,t->t))return false;
            at++;
            while(at<z&&(bp_neg(w+at)||bp_pure_adv(w+at))){if(bp_neg(w+at))neg=true;at++;}
            if(at>=z||!bp_verb_pair(k,w+at,q->verb,LX_BASE))return false;
            at++;
        }else if(bp_be(t)&&(q->modal&&(!strcmp(q->modal,"can")||!strcmp(q->modal,"could")))){
            if(!bp_temporal_compatible(q->time,time))return false;
            at++;
            if(at<z&&bp_eq(w+at,"not")){neg=true;at++;}
            if(at+2>=z||!BP_ONE(w+at,"able","unable")||!bp_eq(w+at+1,"to")||!bp_verb_pair(k,w+at+2,q->verb,LX_BASE))return false;
            if(bp_eq(w+at,"unable"))neg=!neg;
            at+=3;
        }else return false;
    }else if(q->kind==BP_PROGRESS){
        if(!bp_be(t)||!bp_temporal_compatible(q->time,time))return false;
            at++;
        if(at<z&&bp_eq(w+at,"not")){neg=true;at++;}
        if(at>=z||!bp_verb_pair(k,w+at,q->verb,LX_ING))return false;
            at++;
    }else if(q->kind==BP_PERFECT){
        if(!bp_have(t)||!bp_temporal_compatible(q->time,time))return false;
            at++;
        if(at<z&&bp_eq(w+at,"not")){neg=true;at++;}
        if(at>=z||!bp_verb_pair(k,w+at,q->verb,LX_PART))return false;
            at++;
    }else{
        if(bp_do(t)){
            if(!bp_temporal_compatible(q->time,time))return false;
            at++;
            while(at<z&&(bp_neg(w+at)||bp_pure_adv(w+at))){if(bp_neg(w+at))neg=true;at++;}
            if(at>=z||!bp_verb_pair(k,w+at,q->verb,LX_BASE))return false;
            at++;
        }else if(bp_have(t)&&q->time==BP_PAST){
            /* Completed perfect entails that the explicit action occurred;
               a negative perfect is restricted to its stated time. */
            at++;
            if(at<z&&bp_neg(w+at))return false;
            if(at>=z||!bp_verb_pair(k,w+at,q->verb,LX_PART))return false;
            at++;
        }else{
            if(aux&&!bp_eq(t,q->verb->t))return false;
            if(!bp_verb_pair(k,t,q->verb,bp_action_form(q->time)))return false;
            at++;
        }
    }
    while(at<z&&(bp_pure_adv(w+at)||bp_neg(w+at))){
        if(bp_neg(w+at)&&at+1<z&&bp_eq(w+at+1,"only")){at+=2;continue;}
        if(bp_neg(w+at))neg=true;
        at++;
    }
    if(owning&&neg&&q->kind==BP_HAVE&&(!q->verb||bp_eq(q->verb,"have")))return false;
    *object=at;*negative=neg;return true;
}
static void bp_result(BPResult*r,bool actual,bool requested,BPMatch m,BPSpan proof){
    if(m==BP_NO)return;
    if(m==BP_OPPOSITE)actual=!actual;
    if(actual==requested){if(!r->yes)r->positive=proof;r->yes=true;}
    else{if(!r->no)r->negative=proof;r->no=true;}
}
static bool bp_scope_start(const BPWord*w,size_t from,size_t at){
    /* No inference inside hypotheses, nonfactive complements, questions,
       alternatives or an attributed quotation. */
    bool comma=false;
    for(size_t i=from;i<at;i++){
        if(bp_uncertain(w+i)||BP_ONE(w+i,"or","nor"))return false;
        if(bp_report(w+i))return false;
        if(bp_eq(w+i,","))comma=true;
    }
    (void)comma;return true;
}
static bool bp_source_pron(const BPWord*w,BPRange q,const Knowledge*k,const BPAnchor*anchor){
    if(!anchor||!anchor->valid||!bp_subject_match(k,anchor->subject,q))return false;
    if(BP_ONE(w,"he","she"))return bp_named(anchor->subject);
    return bp_eq(w,"it")&&!bp_named(anchor->subject);
}
static size_t bp_clause_stop(const Knowledge*k,const BPWord*w,size_t at,size_t z,const BPFrame*q){
    (void)k;(void)q;
    for(size_t p=at;p<z;p++){
        if(BP_ONE(w+p,";","because","although","though","while","when","unless","if","whether","however","therefore"))return p;
        if(BP_ONE(w+p,"and","but")&&p+1<z&&bp_aux(w+p+1))return p;
        if(BP_ONE(w+p,",","and","but")&&p+2<z&&w[p+1].upper&&bp_verbform(k,w+p+2,LX_PAST|LX_THIRD|LX_BASE))return p;
        if(BP_ONE(w+p,",","and","but")&&p+2<z&&bp_pron(w+p+1)&&bp_verbform(k,w+p+2,LX_PAST|LX_THIRD|LX_BASE))return p;
    }
    return z;
}
static bool bp_direct_clause(const Knowledge*k,const BPWord*w,size_t begin,size_t z,const BPFrame*q,const BPAnchor*anchor,BPResult*r,BPSpan proof){
    bool bound=false;size_t pbound=0;
    for(size_t p=begin+1;p<z&&p-begin<=14;p++){
        if(!bp_scope_start(w,begin,p))break;
        BPRange sr=bp_range(w,begin,p);
        bool anaphoric=p==begin+1&&bp_source_pron(w+begin,q->subject,k,anchor);
        bool subject=bp_subject_one(k,sr,q->subject)||anaphoric;
        BPSpan supported=anaphoric?(BPSpan){anchor->proof.a,proof.z}:proof;
        if(!subject)continue;
        size_t finite=p;
        while(finite<z&&(bp_pure_adv(w+finite)||bp_neg(w+finite)))finite++;
        if(finite<z&&bp_verbform(k,w+finite,LX_BASE|LX_THIRD|LX_PAST)){
            if(anaphoric)bp_note_subject(k,anchor->subject,q->subject,r);
            else bp_note_subject(k,sr,q->subject,r);
        }
        size_t obj=0;bool neg=false;
        if(!bp_predicate(k,w,p,z,q,&obj,&neg)){
            if(bp_verbform(k,w+p,LX_PAST|LX_THIRD|LX_BASE)&&!bp_aux(w+p)&&!bp_report(w+p))pbound=p;
            continue;
        }
        size_t stop=bp_clause_stop(k,w,obj,z,q);
        if(stop<obj)continue;
        /* Explicit negation of a complement such as "no pets" is bound to
           that coordinate, not to subsequent independent clauses. */
        bool uncertain=false;for(size_t j=obj;j<stop;j++)if(bp_uncertain(w+j)||BP_ONE(w+j,"or","nor")){uncertain=true;break;}
        if(!uncertain){
            BPMatch m=bp_objects(k,bp_range(w,obj,stop),q,neg);
            bp_result(r,neg,q->neg,m,supported);
            if(m!=BP_NO)bound=true;
        }
        if(!neg)pbound=p;
    }
    /* Shared subject in finite verb coordination. A separate subject or
       non-factive matrix is not carried through. */
    if(pbound){
        for(size_t j=pbound+1;j<z;j++){
            if(bp_report(w+j)||bp_uncertain(w+j)||BP_ONE(w+j,"or","nor","unless","if","because","whether",";"))break;
            if(!BP_ONE(w+j,"and","but")||j+1>=z)continue;
            size_t obj=0;bool neg=false;
            if(bp_predicate(k,w,j+1,z,q,&obj,&neg)){
                size_t stop=bp_clause_stop(k,w,obj,z,q);
                bp_result(r,neg,q->neg,bp_objects(k,bp_range(w,obj,stop),q,neg),proof);
            }
        }
    }
    return bound;
}
/* Passive/active role inversion is allowed only when the agent is explicitly
 * specified; a missing "by" phrase does not prove who acted. */
static void bp_passive(const Knowledge*k,const BPWord*w,size_t a,size_t z,const BPFrame*q,BPResult*r,BPSpan proof){
    if(q->kind==BP_ACTION&&q->verb&&q->object.a<q->object.z){
        for(size_t i=a+1;i+2<z;i++)if(bp_be(w+i)&&bp_temporal_compatible(q->time,bp_tense(w+i))&&bp_subject_match(k,bp_range(w,a,i),q->object)){
            size_t p=i+1;bool neg=false;
            if(p<z&&bp_eq(w+p,"not")){neg=true;p++;}
            if(p+2>=z||!bp_verb_pair(k,w+p,q->verb,LX_PART))continue;
            for(size_t j=p+1;j+1<z;j++)if(bp_eq(w+j,"by")){
                size_t end=j+1;while(end<z&&!bp_prep(w+end)&&!bp_link(w+end)&&bp_word(w+end))end++;
                if(bp_subject_one(k,bp_range(w,j+1,end),q->subject)){
                    bp_note_subject(k,bp_range(w,j+1,end),q->subject,r);
                    bp_result(r,neg,q->neg,BP_MATCH,proof);
                }
            }
        }
    }
    if(q->kind==BP_STATE&&q->object.a<q->object.z&&bp_verbform(k,q->object.w+q->object.a,LX_PART)){
        size_t by=q->object.a+1;while(by<q->object.z&&!bp_eq(q->object.w+by,"by"))by++;
        if(by+1>=q->object.z)return;
        BPRange actor=bp_range(q->object.w,by+1,q->object.z);
        for(size_t i=a+1;i<z;i++)if(bp_subject_one(k,bp_range(w,a,i),actor)){
            BPFrame active=*q;active.kind=BP_ACTION;active.verb=q->object.w+q->object.a;active.subject=actor;active.object=q->subject;
            size_t obj=0;bool neg=false;
            if(bp_predicate(k,w,i,z,&active,&obj,&neg)){
                size_t end=bp_clause_stop(k,w,obj,z,&active);
                bp_result(r,neg,q->neg,bp_objects(k,bp_range(w,obj,end),&active,neg),proof);
            }
        }
    }
}
/* A second nominal in the antecedent clause competes with an inanimate
 * pronoun, irrespective of capitalization. Only an explicitly non-nominal
 * continuation keeps the common-noun subject eligible. Unknown content words
 * are not assumed to be modifiers; a bare object can introduce a referent too. */
static bool bp_anchor_modifier(const Knowledge*k,const BPWord*w,size_t p,size_t at){
    const BPWord*t=w+at;
    if(!bp_word(t))return true;
    if(bp_article(t)||bp_pron(t)||bp_prep(t)||bp_quant(t))return false;
    if(bp_adv(t)||bp_neg(t)||bp_aux(t)||BP_ONE(t,"here","there","later","earlier"))return true;
    if(!k->lexicon)return false;
    LexSenses noun={0},adj={0},adv={0};
    if(!lexicon_nominal_senses(k->lexicon,t->t,LEX_EN,&noun)||noun.n||noun.limited)return false;
    if(lexicon_senses(k->lexicon,t->t,LEX_EN,LEX_ADV,&adv)&&adv.n&&!adv.limited)return true;
    if(bp_be(w+p)&&lexicon_senses(k->lexicon,t->t,LEX_EN,LEX_ADJ,&adj)&&adj.n&&!adj.limited)return true;
    if((bp_be(w+p)||bp_have(w+p)||bp_do(w+p)||bp_modal(w+p))&&
       bp_verbform(k,t,LX_PART|LX_ING))return true;
    return false;
}
/* Maintain one local subject antecedent only when the immediately previous
 * sentence provides an unambiguous single actor. No world-name heuristics. */
static BPAnchor bp_anchor(const Knowledge*k,const BPWord*w,size_t z,BPSpan proof){
    BPAnchor a={0};
    if(!z||bp_pron(w)||bp_uncertain(w)||bp_report(w)||bp_prep(w))return a;
    for(size_t i=0;i<z;i++)if(bp_uncertain(w+i)||bp_eq(w+i,"\"")||BP_ONE(w+i,"“","”","?"))return a;
    size_t p=0;
    while(p<z&&w[p].upper&&bp_word(w+p))p++;
    if(bp_article(w)){
        p=2;while(p<z&&p<5&&!bp_verbform(k,w+p,LX_PAST|LX_THIRD|LX_BASE)&&bp_word(w+p)&&!bp_link(w+p)&&!bp_prep(w+p))p++;
    }
    if(!p||p>=z||p>5||!bp_verbform(k,w+p,LX_PAST|LX_THIRD|LX_BASE))return a;
    if(!bp_subject_valid(bp_range(w,0,p))||BP_ONE(w+p,"met","meet","greeted","greet","visited","visit","talked","talk","spoke","speak"))return a;
    bool named=bp_named(bp_range(w,0,p));
    for(size_t i=p+1;i<z;i++){
        if((w[i].upper&&bp_word(w+i))||bp_pron(w+i)||bp_uncertain(w+i)||bp_report(w+i)||bp_link(w+i)||
           BP_ONE(w+i,"nurse","teacher","man","woman","boy","girl","child","friend","mother","father","sister","brother","son","daughter","teacher","doctor","person","people","someone","somebody","anyone","husband","wife","neighbor","neighbour","student","worker","stranger","visitor","customer","family","parent","partner"))return a;
        if(!named&&!bp_anchor_modifier(k,w,p,i))return a;
    }
    a.subject=bp_range(w,0,p);a.proof=proof;a.valid=true;return a;
}
/* Existential proposition, never a closed-world assumption. Source evidence
 * has the explicit existential subject "there". */
static void bp_exists(const Knowledge*k,const BPWord*w,size_t a,size_t z,const BPFrame*q,BPResult*r,BPSpan proof){
    BPRange sub=bp_trim(q->subject);
    if(sub.z-sub.a!=1||!bp_eq(sub.w+sub.a,"there")||q->kind!=BP_STATE)return;
    if(a+2>=z||!bp_eq(w+a,"there")||!bp_be(w+a+1)||!bp_temporal_compatible(q->time,bp_tense(w+a+1)))return;
    size_t b=a+2;bool neg=false;
    while(b<z&&bp_neg(w+b)){neg=true;b++;}
    if(b<z)bp_result(r,neg,q->neg,bp_objects(k,bp_range(w,b,z),q,neg),proof);
}
static bool bp_scan_sentence(const Knowledge*k,const BPWord*w,size_t z,const BPFrame*q,const BPAnchor*anchor,BPResult*r,BPSpan s){
    if(!z||z>=BP_WORDS)return true;
    bool quoted=false,hyp=false,question=false;
    for(size_t i=0;i<z;i++){
        if(BP_ONE(w+i,"\"","“","”")||strstr(w[i].t,"“")||strstr(w[i].t,"”"))quoted=true;
        if(bp_uncertain(w+i))hyp=true;
        if(bp_eq(w+i,"?"))question=true;
    }
    if(hyp||question||quoted)return true;
    size_t begin=0;
    while(begin<z&&(bp_pure_adv(w+begin)||BP_ONE(w+begin,"yesterday","today","now","recently","previously","formerly","later","earlier")))begin++;
    for(size_t a=begin;a<z;a++){
        /* Delimited and explicitly linked clauses, not arbitrary substrings
           that may occur inside the object NP or an embedded proposition. */
        if(a!=begin){
            if(!BP_ONE(w+a-1,",",";","and","but","because","although","though","while","when","since","so","then","however"))continue;
            if(!bp_scope_start(w,begin,a))continue;
        }
        if(bp_link(w+a)||!bp_word(w+a)||bp_prep(w+a))continue;
        bp_direct_clause(k,w,a,z,q,a==begin?anchor:NULL,r,s);
        bp_passive(k,w,a,z,q,r,s);
        bp_exists(k,w,a,z,q,r,s);
    }
    return true;
}
bool reading_broad_polar(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*polar){
    *polar=false;if(!body||!q||!*body||!*q||e->n)return true;
    BPWord qw[BP_WORDS];BPFrame frame[BP_QUESTIONS];size_t nf=bp_frames(k,q,qw,frame);
    if(!nf)return true;
    BPResult results[BP_QUESTIONS]={0};BPWord storage[2][BP_WORDS];BPAnchor anchor={0};size_t index=0,sent=0;
    const char*p=body;BPSpan span;
    while(bp_sentence(&p,&span)){
        if(++sent>BP_SENT_LIMIT)return true;
        BPWord*w=storage[index];size_t n=bp_tokenize(span,w);
        if(n==BP_WORDS){anchor=(BPAnchor){0};index^=1;continue;}
        bool isq=n&&bp_eq(w+n-1,"?");
        size_t z=bp_end(w,n);
        if(!isq)for(size_t j=0;j<nf;j++)if(!bp_scan_sentence(k,w,z,frame+j,&anchor,results+j,span))return false;
        anchor=isq||memchr(span.a,'"',(size_t)(span.z-span.a))?(BPAnchor){0}:bp_anchor(k,w,z,span);index^=1;
    }
    BPResult r={0};
    for(size_t j=0;j<nf;j++){
        const BPResult*x=results+j;
        if(!x->yes&&!x->no)continue;
        if(x->identity_conflict||(x->yes&&x->no))return true;
        if(x->yes){if(!r.yes)r.positive=x->positive;r.yes=true;}
        if(x->no){if(!r.no)r.negative=x->negative;r.no=true;}
    }
    if(r.yes==r.no)return true;
    BPSpan proof=r.yes?r.positive:r.negative;
    char*source=chat_slice(proof.a,(size_t)(proof.z-proof.a));if(!source)return false;
    bool ok=evidence_add(e,r.yes?"一致":"反証","提示資料（主体・述語・対象・作用域の命題照合）",source,"reading-broad-polar-v1");
    free(source);if(ok)*polar=true;return ok;
}
