/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
/* Original example construction, not a factual writer. A user who asks
 * for a sentence or explicit creative prose delegates fictional content
 * selection. Independent lexical operands, role frames, layout and
 * cardinalities are planned before the final serialized-text check. */
#define PROSE_MAX 24
#define PROSE_TERMS 16
#define PROSE_POOL 80
#define PROSE_TRIES 4096
#define PROSE_NODES 24000

static bool at(const char *s,const char *p){while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;}
static bool ends(const char *s,const char *p){size_t n=strlen(s),z=strlen(p);return n>=z&&at(s+n-z,p);}
static const char *skip(const char *s){while(*s==' ')s++;return s;}
static bool take(const char **a,const char *head){if(!at(*a,head))return false;*a=skip(*a+strlen(head));return true;}
static bool number(const char **a,size_t *n){
    const char *s=*a;
    if(isdigit((unsigned char)*s)){
        size_t v=0;while(isdigit((unsigned char)*s)){if(v>100000)return false;v=v*10+(size_t)(*s++-'0');}
        if(*s!=' ')return false;
        *n=v;*a=skip(s);return true;
    }
    const char *const names[]={"zero ","one ","two ","three ","four ","five ","six ","seven ","eight ","nine ","ten ","eleven ","twelve ","thirteen ","fourteen ","fifteen ","sixteen ","seventeen ","eighteen ","nineteen ","twenty "};
    for(size_t j=0;j<sizeof names/sizeof *names;j++)if(take(a,names[j])){*n=j;return true;}
    return false;
}
static bool topic_safe(const char *s){
    if(strlen(s)>256||strpbrk(s,"\r\n:;?!\"")||chat_contains(s,"：")||chat_contains(s,"「")||chat_contains(s,"『"))return false;
    const char *const controls[]={" using "," containing "," including "," without "," from "," based on "," must "," should "," with "," according to "," in the style of "," set in "," for "," to "," that "," which "," and then ","を含め","を使って","条件","ただし","禁止","について説明"};
    for(size_t j=0;j<sizeof controls/sizeof *controls;j++)if(chat_contains(s,controls[j]))return false;
    return true;
}
/* Localized requests for original sentences/examples. The lexical
 * payload is kept byte-for-byte; acceptance requires a complete
 * grammatical request, not detection of a language or a topic word. */
static const char*prose_take(const char*s,const char*choices){
    const char*best=NULL;size_t longest=0;
    for(const char*p=choices;*p;){const char*z=strchr(p,'|');size_t n=z?(size_t)(z-p):strlen(p);
        if(n>longest&&!strncmp(s,p,n)){best=s+n;longest=n;}if(!z)break;p=z+1;}
    return best;
}
typedef struct {const char*verb,*singular,*plural,*creative,*topic,*numbers[11];} ProseLocale;
static const ProseLocale prose_locales[]={
    {"écris |écrivez |rédige |rédigez |compose |composez |crée |créez ","phrase|exemple de phrase","phrases|exemples de phrases","originales |créatives |fictives |d'exemple "," sur | à propos de | au sujet de ",{"zéro","une|un","deux","trois","quatre","cinq","six","sept","huit","neuf","dix"}},
    {"escribe |escriba |redacta |redacte |crea |cree |genera |genere ","oración|frase|ejemplo","oraciones|frases|ejemplos","originales |creativas |ficticias |de ejemplo "," sobre | acerca de | respecto a ",{"cero","una|un","dos","tres","cuatro","cinco","seis","siete","ocho","nueve","diez"}},
    {"scrivi |scriva |componi |componete |crea |crei |genera ","frase|esempio","frasi|esempi","originali |creative |immaginarie |di esempio "," su | riguardo a | a proposito di ",{"zero","una|un|uno","due","tre","quattro","cinque","sei","sette","otto","nove","dieci"}},
    {"escreva |escreve |redija |crie |cria |gere ","frase|exemplo","frases|exemplos","originais |criativas |fictícias |de exemplo "," sobre | a respeito de | acerca de ",{"zero","uma|um","dois|duas","três","quatro","cinco","seis","sete","oito","nove","dez"}},
    {"напиши |напишите |составь |составьте |создай |создайте ","предложение|пример","предложения|предложений|примера|примеров","оригинальные |творческие |вымышленные |примерных "," о | об | про | на тему ",{"ноль","одно|один","два|две","три","четыре","пять","шесть","семь","восемь","девять","десять"}},
    {"请写|写出|写|请创作|创作|请生成|生成|請寫|寫出|寫|請創作|創作|請生成","句话|句子|句","句话|个句子|個句子|句子|句","原创|創作|创作|示例","关于|關於|有关|有關",{"零","一","二|两|兩","三","四","五","六","七","八","九","十"}},
    {"लिखें |लिखिए |बनाएँ |बनाइए |रचें ","वाक्य|उदाहरण","वाक्य|उदाहरण","मौलिक |रचनात्मक |काल्पनिक "," के बारे में ",{"शून्य","एक","दो","तीन","चार","पाँच|पांच","छह","सात","आठ","नौ","दस"}}
};
static bool localized_prose_parse(const char*input,WritePlan*p){
    size_t len=strlen(input);if(len>=3&&(!strcmp(input+len-3,"。")||!strcmp(input+len-3,"।")))len-=3;
    char*fold=chat_uc_map(input,len,UC_TO_FOLD);if(!fold)return false;
    if(strlen(fold)!=len){free(fold);return true;}
    /* Hindi commonly places the imperative at the end. Recognize only
       an entire subject + count + sentence request. */
    const char*hindi_end[]={" वाक्य लिखें"," वाक्य लिखिए"," वाक्य बनाइए"," वाक्य बनाएँ"};
    for(size_t j=0;j<sizeof hindi_end/sizeof *hindi_end;j++)if(ends(fold,hindi_end[j])){
        size_t stop=len-strlen(hindi_end[j]);const char*count=fold;const char*topic_end=strstr(fold," के बारे में ");
        if(topic_end)count=topic_end+strlen(" के बारे में ");
        bool valid=count<fold+stop;size_t n=0;const char*q=count;
        if(valid&&isdigit((unsigned char)*q)){while(isdigit((unsigned char)*q)&&n<=PROSE_MAX)n=n*10+(size_t)(*q++-'0');}
        else if(valid)for(size_t k=1;k<11;k++){const char*z=prose_take(q,prose_locales[6].numbers[k]);if(z==fold+stop){q=z;n=k;break;}}
        if(n&&n<=PROSE_MAX&&q==fold+stop){
            char*topic=topic_end?chat_slice(input,(size_t)(topic_end-fold)):chat_dup("");
            if(!topic){free(fold);return false;}
            if(topic_safe(topic)){
                p->topic=topic;p->kind=WP_PROSE;p->handled=p->document=p->valid=true;p->prose_units=n;p->prose_unit=OUT_SENTENCES;
                p->prose_count_explicit=true;p->prose_locale=7;p->english=false;free(fold);return true;
            }
            free(topic);
        }
    }
    for(size_t l=0;l<sizeof prose_locales/sizeof *prose_locales;l++){
        const ProseLocale*g=prose_locales+l;const char*a=fold,*q=prose_take(a,g->verb);if(!q)continue;
        a=q;while(*a==' ')a++;
        size_t n=0;bool counted=false;
        if(isdigit((unsigned char)*a)){while(isdigit((unsigned char)*a)){if(n>PROSE_MAX)break;n=n*10+(size_t)(*a++-'0');}counted=n>0;}
        else for(size_t j=1;j<11;j++)if((q=prose_take(a,g->numbers[j]))&&(l==5||*q==' ')){n=j;a=q;counted=true;break;}
        if(!counted)n=1;
        while(*a==' ')a++;
        q=prose_take(a,g->creative);if(q)a=q;
        while(*a==' ')a++;
        const char*unit=prose_take(a,n==1?g->singular:g->plural);
        if(!unit)continue;
        a=unit;
        if(*a){
            if(l!=5){const char*after=prose_take(a," originales| créatives| de ejemplo| creativas| originali| creative| originais| criativas");if(after)a=after;}
            q=prose_take(a,g->topic);if(!q)continue;
            a=q;if(!*a)continue;
        }
        char*topic=chat_slice(input+(a-fold),len-(size_t)(a-fold));if(!topic){free(fold);return false;}
        if(!topic_safe(topic)||!n||n>PROSE_MAX){free(topic);continue;}
        p->topic=topic;p->kind=WP_PROSE;p->handled=p->document=p->valid=true;
        p->prose_units=n;p->prose_unit=OUT_SENTENCES;p->prose_count_explicit=counted;
        p->prose_locale=(unsigned)l+1;p->english=false;
        free(fold);return true;
    }
    free(fold);return true;
}
bool prose_parse(const char *input,WritePlan *p){
    if(!localized_prose_parse(input,p)||p->handled)return p->handled;
    const char *a=input;size_t n=0;int unit=OUT_SENTENCES;bool explicit_count=false,creative=false,singular=false,found=false,factual=false,brief=false;
    if(p->english){
        if(take(&a,"please ")){}
        const char *const verbs[]={"write ","generate ","create ","compose ","produce ","draft ","prepare ","give me "};
        for(size_t j=0;j<sizeof verbs/sizeof *verbs;j++)if(take(&a,verbs[j])){found=true;break;}
        if(!found)return true;
        if(take(&a,"a ")||take(&a,"an ")){n=1;explicit_count=true;}
        else if(number(&a,&n))explicit_count=true;
        for(unsigned i=0;i<3;i++){
            if(take(&a,"short ")||take(&a,"brief ")){brief=true;continue;}
            if(take(&a,"original ")||take(&a,"creative ")||take(&a,"fictional ")||take(&a,"example ")||take(&a,"sample ")){creative=true;continue;}
            break;
        }
        static const struct {const char *name;int unit;bool singular,prose;} kinds[]={
            {"sentences",OUT_SENTENCES,false,false},{"sentence",OUT_SENTENCES,true,false},
            {"paragraphs",OUT_PARAGRAPHS,false,true},{"paragraph",OUT_PARAGRAPHS,true,true},
            {"pieces of prose",OUT_PARAGRAPHS,false,true},{"piece of prose",OUT_PARAGRAPHS,true,true},
            {"passage",OUT_PARAGRAPHS,true,true},{"text",OUT_PARAGRAPHS,true,true},
            {"lines of prose",OUT_LINES,false,true},{"line of prose",OUT_LINES,true,true}};
        found=false;
        for(size_t j=0;j<sizeof kinds/sizeof *kinds;j++){
            size_t z=strlen(kinds[j].name);
            if(!at(a,kinds[j].name)||(a[z]&&a[z]!=' '))continue;
            /* A factual paragraph is not silently converted to fiction.
             * Empty-topic text and expressly creative/sample prose grant
             * discretion. Sentences are themselves requested examples. */
            const char *tail=skip(a+z);
            if(kinds[j].prose&&!creative&&*tail)factual=true;
            a=tail;unit=kinds[j].unit;singular=kinds[j].singular;found=true;break;
        }
        if(!found)return true;
        if(*a&&!take(&a,"about ")&&!take(&a,"on ")&&!take(&a,"regarding "))return true;
    }else{
        const char *const suffix[]={"についての例文を書いて","について例文を書いて","について創作文章を書いて","について短い創作文章を書いて","の例文を書いて","例文を書いて","創作文章を書いて"};
        const char *end=input+strlen(input);size_t j=0;
        for(;j<sizeof suffix/sizeof *suffix;j++)if(ends(input,suffix[j]))break;
        if(j==sizeof suffix/sizeof *suffix)return true;
        size_t len=(size_t)(end-input)-strlen(suffix[j]);char *t=chat_slice(input,len);
        if(!t)return false;
        p->topic=t;p->kind=WP_PROSE;p->handled=p->document=true;p->valid=topic_safe(t);p->prose_unit=j==2||j==3||j==6?OUT_PARAGRAPHS:OUT_SENTENCES;
        p->prose_units=1;p->prose_count_explicit=false;return true;
    }
    if(!explicit_count)n=singular?1:3;
    p->topic=chat_dup(a);if(!p->topic)return false;
    p->kind=factual?WP_EXPOSITION:WP_PROSE;p->handled=p->document=true;
    p->automatic=p->auto_axes=factual;p->brief=brief;
    p->valid=topic_safe(p->topic)&&n>0&&n<=PROSE_MAX;
    if(factual&&(!*p->topic||!p->valid)){free(p->topic);p->topic=NULL;p->handled=p->valid=p->document=p->automatic=p->auto_axes=false;p->kind=WP_NONE;return true;}
    p->prose_units=n;p->prose_unit=unit;p->prose_count_explicit=explicit_count||singular;
    return true;
}

/* Work at a single semantic scope. Required literals assigned to a
 * sentence are authorized content operands, not padding. */
typedef struct {const char *s;OutMeasure measure;unsigned repeats;} Term;
typedef struct {Term terms[PROSE_TERMS];size_t n;} SentenceTerms;
typedef struct {char *s;size_t m[OUT_UNITS];unsigned cost;} ProseCandidate;
typedef struct {ProseCandidate v[PROSE_POOL];size_t n;} CandidatePool;
typedef struct {
    const OutContract *format;const WritePlan *p;
    size_t count,groups,group[PROSE_MAX],lines,paragraphs;
    SentenceTerms req[PROSE_MAX];CandidatePool pools[PROSE_MAX];
    size_t pick[PROSE_MAX],lo[PROSE_MAX+1][3],hi[PROSE_MAX+1][3],nodes,tries,node_limit,try_limit;
    bool prune[3],list,numbered,pass;
    char *base;
} ProseSearch;
static bool range(const OutRange *r,size_t n){return !r->active||(n>=r->min&&n<=r->max);}
static bool add_term(SentenceTerms *t,const char *s,OutMeasure measure,unsigned count){
    if(!count)return true;
    for(size_t j=0;j<t->n;j++)if(t->terms[j].measure==measure&&chat_equal(t->terms[j].s,s)){
        if(count>t->terms[j].repeats)t->terms[j].repeats=count;
        return true;
    }
    if(t->n==PROSE_TERMS)return false;
    t->terms[t->n++]=(Term){s,measure,count};return true;
}
static unsigned term_count(const SentenceTerms *t,const OutRule *r){
    for(size_t j=0;j<t->n;j++)if(t->terms[j].measure==r->measure&&chat_equal(t->terms[j].s,r->literal))return t->terms[j].repeats;
    return 0;
}
static bool allocate_terms(ProseSearch *s){
    const OutContract *c=s->format;
    /* Scope first, then distribute remaining whole-text minima across
       independent sentence roles. A whole-text maximum remains a check
       on the exact result; no content is deleted to reach it. */
    for(unsigned phase=0;phase<2;phase++)for(size_t j=0;j<c->rule_count;j++){
        const OutRule *r=&c->rules[j];if(!r->literal||!r->range.min||(r->measure!=OM_WORD&&r->measure!=OM_TEXT)||((r->scope==OS_ALL)!=(phase==1)))continue;
        if(r->range.min>3*PROSE_MAX||strlen(r->literal)>128||strpbrk(r->literal,"\r\n"))return false;
        if(r->scope==OS_SENTENCE){
            if(r->range.min>3)return false;
            for(size_t i=0;i<s->count;i++)if(!add_term(&s->req[i],r->literal,r->measure,(unsigned)r->range.min))return false;
        }else if(r->scope==OS_ALL){
            size_t have=0;for(size_t i=0;i<s->count;i++)have+=term_count(&s->req[i],r);
            for(size_t round=1;have<r->range.min&&round<=3;round++)for(size_t i=0;i<s->count&&have<r->range.min;i++){
                unsigned n=term_count(&s->req[i],r);
                if(n<round){if(!add_term(&s->req[i],r->literal,r->measure,(unsigned)round))return false;have+=round-n;}
            }
            if(have<r->range.min)return false;
        }else{
            /* Each requested structural group has a known first sentence.
             * A line and list item use the same group; paragraphs may
             * contain several line groups. */
            if(r->range.min>3)return false;
            size_t prev=SIZE_MAX;
            for(size_t i=0;i<s->count;i++){
                size_t g=s->group[i];
                if(r->scope==OS_PARAGRAPH)g=g*s->paragraphs/s->groups;
                if(r->scope==OS_ITEM&&!s->list)return false;
                if(g!=prev){if(!add_term(&s->req[i],r->literal,r->measure,(unsigned)r->range.min))return false;prev=g;}
            }
        }
    }
    return true;
}
/* Natural noun slots allow exact literal retention. When the lexical
 * class is not a noun phrase, the explicit literal may be represented
 * as a quoted inscription in an invented example, never as a fact. */
static char *noun_slot(const Knowledge *k,const char *raw,bool ja,bool mention){
    if(ja)return chat_dup(raw);
    if(!*raw)return chat_dup("the scene");
    if(at(raw,"a ")||at(raw,"an ")||at(raw,"the ")||at(raw,"my ")||at(raw,"your ")||at(raw,"our ")||at(raw,"some ")||at(raw,"this ")||at(raw,"that "))return chat_dup(raw);
    LexSenses senses={0};bool known=lexicon_nominal_senses(k->lexicon,raw,LEX_EN,&senses)&&senses.n;
    const char *last=strrchr(raw,' ');last=last?last+1:raw;
    bool capital=isupper((unsigned char)*raw)!=0;
    if(capital||lexical_nominal_plural(last))return chat_dup(raw);
    ChatBuf b={0};
    if(!known&&mention){
        if(!cb_fmt(&b,"the inscription \"%s\"",raw)){free(b.s);return NULL;}
    }else{
        LexClassResult cl=LEX_UNOBSERVED;
        bool abstract=lexicon_classify(k->lexicon,raw,"abstraction",&cl,NULL)&&cl==LEX_CONFIRMED;
        if(!abstract&&!cb_add(&b,"the ")){free(b.s);return NULL;}
        if(!cb_add(&b,raw)){free(b.s);return NULL;}
    }
    return cb_take(&b);
}
/* Build parallel role operands once. Repeat an explicit lexical
 * operand in a separate action rather than creating a duplicate list. */
static char *localized_objects(const WritePlan*p,const SentenceTerms*t,size_t index,unsigned round,bool topic){
    static const char*const join[]={" et "," y "," e "," e "," и ","、"," और "};
    static const char*const fallback[][4]={
        {"le jardin","le carnet","la lumière","le chemin"},{"el jardín","el cuaderno","la luz","el camino"},
        {"il giardino","il quaderno","la luce","il sentiero"},{"o jardim","o caderno","a luz","o caminho"},
        {"саде","дневнике","свете","дороге"},{"花园","笔记本","阳光","小路"},{"बगीचे","नोटबुक","रोशनी","रास्ते"}};
    static const char*const reference[]={"ce sujet","el tema","questo tema","esse assunto","этой теме","这个主题","इस विषय"};
    size_t l=p->prose_locale-1,n=0;ChatBuf b={0};bool ok=true;
    if(topic&&round==0&&p->topic&&*p->topic){
        bool found=false;for(size_t j=0;j<t->n;j++)if(chat_equal(t->terms[j].s,p->topic))found=true;
        if(!found){ok=cb_add(&b,p->topic);n++;}
    }
    for(size_t j=0;j<t->n&&ok;j++)if(t->terms[j].repeats>round){
        if(n++)ok=cb_add(&b,join[l]);
        if(ok)ok=cb_add(&b,t->terms[j].s);
    }
    if(!n&&round==0)ok=cb_add(&b,p->topic&&*p->topic?reference[l]:fallback[l][index%4]);
    if(!ok){free(b.s);return NULL;}return cb_take(&b);
}
static char *object_list(const Knowledge *k,const WritePlan *p,const SentenceTerms *t,size_t index,unsigned round,bool topic){
    if(p->prose_locale)return localized_objects(p,t,index,round,topic);
    ChatBuf b={0};size_t n=0;bool ja=!p->english,ok=true;
    if(topic&&round==0&&p->topic&&*p->topic){
        bool found=false;for(size_t j=0;j<t->n;j++)if(chat_equal(t->terms[j].s,p->topic))found=true;
        if(!found){char *v=noun_slot(k,p->topic,ja,false);ok=v&&cb_add(&b,v);free(v);n++;}
    }
    for(size_t j=0;j<t->n&&ok;j++)if(t->terms[j].repeats>round){
        char *v=noun_slot(k,t->terms[j].s,ja,true);
        if(n)ok=cb_add(&b,ja?"と":" and ");
        if(ok)ok=v&&cb_add(&b,v);
        free(v);n++;
    }
    if(!n&&round==0){
        static const char *const en[]={"the path","the notebook","the window","the garden","the lantern","the letter"};
        static const char *const jp[]={"小道","手帳","窓","庭","ランタン","手紙"};
        const char *word=ja?jp[index%6]:en[index%6];
        if(p->topic&&*p->topic)word=ja?"そのこと":"the subject";
        ok=cb_add(&b,word);n++;
    }
    if(!ok){free(b.s);return NULL;}
    return cb_take(&b);
}
static bool local_contract(const OutContract *c,const char *text,bool *pass){
    OutContract local={0};local.english=c->english;
    /* Whole-text exclusions apply to every independent sentence.
       Scoped counts/requirements are measured without boundary
       literals, which are applied only by final realization. */
    bool boundary=false;
    for(size_t j=0;j<c->rule_count;j++)if(c->rules[j].scope==OS_SENTENCE&&(c->rules[j].measure>=OM_PREFIX))boundary=true;
    for(size_t j=0;j<c->rule_count;j++){
        OutRule r=c->rules[j];
        if(r.measure==OM_PREFIX||r.measure==OM_SUFFIX)continue;
        if(r.scope==OS_SENTENCE&&!boundary){r.scope=OS_ALL;local.rules[local.rule_count++]=r;}
        else if(r.scope==OS_ALL&&r.measure!=OM_UNIT&&r.range.max==0)local.rules[local.rule_count++]=r;
    }
    local.no_comma=c->no_comma;local.handled=true;
    char *proof=NULL;bool ok=contract_verify(&local,text,pass,&proof);free(proof);return ok;
}
/* Candidate variants are composed from action, object and adjunct
 * coordinates. No user-supplied text is interpreted as an action. */
static bool pool_add(ProseSearch *s,size_t i,char *owned,unsigned cost){
    CandidatePool *pool=&s->pools[i];bool pass=false;
    if(!local_contract(s->format,owned,&pass)){free(owned);return false;}
    if(!pass){free(owned);return true;}
    ProseCandidate v={0};v.s=owned;v.cost=cost;bool words=false;
    if(!contract_measure(owned,v.m,&words)){free(owned);return false;}
    if(v.m[OUT_SENTENCES]!=1){free(owned);return true;}
    if(!words&&s->format->range[OUT_WORDS].active){free(owned);return true;}
    for(size_t j=0;j<pool->n;j++)if(!strcmp(pool->v[j].s,owned)){free(owned);return true;}
    /* Keep alternatives over different measured lengths, then retain
       lower-cost natural realizations within each length bucket. */
    size_t similar=0,worst=SIZE_MAX;
    for(size_t j=0;j<pool->n;j++)if(pool->v[j].m[OUT_WORDS]==v.m[OUT_WORDS]){
        similar++;
        if(pool->v[j].m[OUT_CHARACTERS]==v.m[OUT_CHARACTERS]&&pool->v[j].m[OUT_LETTERS]==v.m[OUT_LETTERS]&&pool->v[j].m[OUT_DIGITS]==v.m[OUT_DIGITS]&&
           !s->format->rule_count){free(owned);return true;}
        if(worst==SIZE_MAX||pool->v[j].cost>pool->v[worst].cost)worst=j;
    }
    if(similar>=5){
        if(v.cost<pool->v[worst].cost){free(pool->v[worst].s);pool->v[worst]=v;}else free(owned);
        return true;
    }
    if(pool->n<PROSE_POOL){pool->v[pool->n++]=v;return true;}
    free(owned);return true;
}
static bool lexical_roles(const Knowledge *k,ProseSearch *s,size_t i,const char *word){
    LexSenses nouns={0},adj={0},adv={0};LexVerbs verbs={0};LexVerb verb={0};
    bool noun=lexicon_nominal_senses(k->lexicon,word,LEX_EN,&nouns)&&nouns.n;
    bool adjective=lexicon_senses(k->lexicon,word,LEX_EN,LEX_ADJ,&adj)&&adj.n;
    bool adverb=lexicon_senses(k->lexicon,word,LEX_EN,LEX_ADV,&adv)&&adv.n;
    bool action=lexical_verbs(k,word,&verbs)&&lexical_select(&verbs,LX_BASE,NULL,&verb)&&verb.known;
    if(noun)return true; /* Preserve an already valid nominal coordinate. */
    const char *const adjective_frames[]={"The room seemed %s.","The scene looked %s in the morning light.","It was a %s moment.","The description sounded %s to me."};
    const char *const action_frames[]={"I tried to %s.","I decided to %s it.","I hoped to %s tomorrow.","I learned how to %s."};
    const char *const adverb_frames[]={"I moved %s through the room.","I spoke %s during the meeting.","The scene changed %s."};
    const char *const *frames=adjective?adjective_frames:action?action_frames:adverb?adverb_frames:NULL;
    size_t count=adjective?sizeof adjective_frames/sizeof *adjective_frames:action?sizeof action_frames/sizeof *action_frames:adverb?sizeof adverb_frames/sizeof *adverb_frames:0;
    for(size_t j=0;j<count;j++){
        ChatBuf b={0};if(!cb_fmt(&b,frames[j],word)){free(b.s);return false;}
        char *a=cb_take(&b);if(!a||!pool_add(s,i,a,(unsigned)j))return false;
    }
    return true;
}
/* Localized role realization using the same term allocation, layout
 * search and final verifier as Japanese and English. These are fictional
 * examples at the user's explicit request, not assertions about a source. */
static bool localized_sentence_pool(ProseSearch*s,size_t i){
    static const char*const frames[][6]={
        {"Je réfléchis sur %s","Je prends des notes sur %s","Je lis un texte sur %s","Je cherche des informations sur %s","Je discute sur %s","J'écris quelques lignes sur %s"},
        {"Reflexiono sobre %s","Tomo notas sobre %s","Leo un texto sobre %s","Busco información sobre %s","Converso sobre %s","Escribo unas líneas sobre %s"},
        {"Rifletto su %s","Prendo appunti su %s","Leggo un testo su %s","Cerco informazioni su %s","Parlo su %s","Scrivo alcune righe su %s"},
        {"Reflito sobre %s","Faço anotações sobre %s","Leio um texto sobre %s","Procuro informações sobre %s","Converso sobre %s","Escrevo algumas linhas sobre %s"},
        {"Я размышляю о %s","Я делаю заметки о %s","Я читаю текст о %s","Я ищу сведения о %s","Я говорю о %s","Я пишу несколько строк о %s"},
        {"我在思考%s","我记录了关于%s的想法","我阅读了关于%s的文章","我寻找有关%s的信息","我和朋友谈论%s","我写下一些关于%s的文字"},
        {"मैं %s के बारे में सोचता हूँ","मैं %s के बारे में नोट्स लिखता हूँ","मैं %s के बारे में एक लेख पढ़ता हूँ","मैं %s के बारे में जानकारी खोजता हूँ","मैं %s के बारे में बात करता हूँ","मैं %s के बारे में कुछ पंक्तियाँ लिखता हूँ"}
    };
    static const char*const join[]={" et "," y "," e "," e "," и ","，并且"," और "};
    static const char*const last[][5]={
        {""," aujourd'hui"," ce matin"," pendant la pause"," avant de rentrer"},
        {""," hoy"," esta mañana"," durante la pausa"," antes de volver"},
        {""," oggi"," stamattina"," durante la pausa"," prima di tornare"},
        {""," hoje"," esta manhã"," durante a pausa"," antes de voltar"},
        {""," сегодня"," утром"," во время перерыва"," перед возвращением"},
        {"","是今天的事情","时心情很平静","已经有了一些收获","让我产生了新的想法"},
        {""," आज"," सुबह"," विश्राम के दौरान"," घर लौटने से पहले"}
    };
    static const char*const stop[]={".",".",".",".",".","。","।"};
    const WritePlan*p=s->p;SentenceTerms*t=&s->req[i];size_t l=p->prose_locale-1;
    unsigned rounds=1;for(size_t j=0;j<t->n;j++)if(t->terms[j].repeats>rounds)rounds=t->terms[j].repeats;
    char*objects[3]={0};bool ok=true;
    for(unsigned r=0;r<rounds&&ok;r++){objects[r]=localized_objects(p,t,i,r,i==0);ok=objects[r]!=NULL;}
    for(size_t a=0;a<(l==5?1u:5u)&&ok;a++)for(size_t j=0;j<6&&ok;j++){
        ChatBuf line={0};size_t k=(j+i)%6;
        if(l==6&&a)ok=cb_add(&line,last[l][a]+1)&&cb_add(&line," ");
        if(ok)ok=cb_fmt(&line,frames[l][k],objects[0]);
        for(unsigned r=1;r<rounds&&ok;r++)ok=cb_add(&line,join[l])&&cb_fmt(&line,frames[l][(k+r)%6],objects[r]);
        if(ok&&l<5)ok=cb_add(&line,last[l][a]);
        if(ok&&l==5&&a)ok=cb_add(&line,"，")&&cb_add(&line,last[l][a]);
        if(ok)ok=cb_add(&line,stop[l]);
        if(ok){char*owned=cb_take(&line);ok=owned&&pool_add(s,i,owned,(unsigned)(a+j));}else free(line.s);
    }
    for(unsigned r=0;r<3;r++)free(objects[r]);
    return ok;
}
static bool sentence_pool(const Knowledge *k,ProseSearch *s,size_t i){
    if(s->p->prose_locale)return localized_sentence_pool(s,i);
    const WritePlan *p=s->p;SentenceTerms *t=&s->req[i];bool ja=!p->english;
    unsigned rounds=1;for(size_t j=0;j<t->n;j++)if(t->terms[j].repeats>rounds)rounds=t->terms[j].repeats;
    char *objects[3]={0};bool ok=true;
    if(!ja&&t->n==1&&rounds==1&&t->terms[0].measure==OM_WORD&&(!p->topic||!*p->topic||chat_equal(p->topic,t->terms[0].s))){
        if(!lexical_roles(k,s,i,t->terms[0].s))return false;
    }
    for(unsigned r=0;r<rounds&&ok;r++){objects[r]=object_list(k,p,t,i,r,i==0);ok=objects[r]!=NULL;}
    const char *const acts[]={"I noticed","I remembered","I studied","I considered","I thought about","I wrote about","I reflected on","I wanted to understand","I began to think about","I tried to learn more about"};
    const char *const jacts[]={"に気づいた","を思い出した","について考えた","を眺めた","を心に留めた","について書いた","を見つめ直した","をもっと知りたいと思った"};
    const char *const adjunct[]={""," today"," again"," at dawn"," in silence"," during the break"," on my way home"," later that afternoon"," while sitting near the window"," before I opened my notebook"," as the light began to fade"," while walking along the quiet road"," during a quiet moment at the end of the day"};
    const char *const ja_adjunct[]={"","今日、","朝、","静かに、","帰り道で、","窓のそばで、","少し時間をかけて、","一日の終わりに、"};
    /* Generate by adjunct length first so the bounded pool covers many
       lengths, not a large set of same-length action synonyms. */
    size_t na=ja?sizeof jacts/sizeof *jacts:sizeof acts/sizeof *acts;
    size_t nb=ja?sizeof ja_adjunct/sizeof *ja_adjunct:sizeof adjunct/sizeof *adjunct;
    for(size_t b=0;b<nb&&ok;b++)for(size_t j=0;j<na&&ok;j++){
        size_t a=(j+i)%na;ChatBuf line={0};
        if(ja){
            ok=cb_add(&line,ja_adjunct[b])&&cb_add(&line,objects[0])&&cb_add(&line,jacts[a]);
            /* Coordinate the remaining object phrases as a second action. */
            for(unsigned r=1;r<rounds&&ok;r++)ok=cb_add(&line,"ので、")&&cb_add(&line,objects[r])&&cb_add(&line,jacts[(a+r)%na]);
            if(ok)ok=cb_add(&line,"。");
        }else{
            ok=cb_fmt(&line,"%s %s",acts[a],objects[0]);
            for(unsigned r=1;r<rounds&&ok;r++)ok=cb_fmt(&line," and %s %s",acts[(a+r)%na]+2,objects[r]);
            if(ok)ok=cb_add(&line,adjunct[b])&&cb_add(&line,".");
        }
        if(ok){char *value=cb_take(&line);ok=value&&pool_add(s,i,value,(unsigned)(b+j));}else free(line.s);
    }
    for(size_t r=0;r<3;r++)free(objects[r]);
    return ok;
}
static void pools_free(ProseSearch *s){for(size_t i=0;i<PROSE_MAX;i++)for(size_t j=0;j<s->pools[i].n;j++)free(s->pools[i].v[j].s);}
static const int additive_metrics[]={OUT_WORDS,OUT_LETTERS,OUT_DIGITS};
static bool leaf(ProseSearch *s){
    ChatBuf b={0};bool ok=true;
    for(size_t i=0;i<s->count&&ok;i++){
        size_t g=s->group[i];bool first=i==0||g!=s->group[i-1];
        if(i){
            if(first&&g*s->paragraphs/s->groups!=s->group[i-1]*s->paragraphs/s->groups)ok=cb_add(&b,"\n\n");
            else if(first&&(s->lines>1||s->list))ok=cb_add(&b,"\n");
            else if(s->p->english||(s->p->prose_locale&&s->p->prose_locale!=6))ok=cb_add(&b," ");
        }
        if(ok&&first&&s->list)ok=s->numbered?cb_fmt(&b,"%zu. ",g+1):cb_add(&b,"- ");
        if(ok)ok=cb_add(&b,s->pools[i].v[s->pick[i]].s);
    }
    if(!ok){free(b.s);return false;}
    char *base=cb_take(&b),*render=NULL,*proof=NULL;bool pass=false;
    if(!base)return false;
    bool realize=s->format->json||s->format->quoted||s->format->uppercase||s->format->lowercase||s->format->prefix||s->format->suffix;
    for(size_t j=0;j<s->format->rule_count;j++)if(s->format->rules[j].measure>=OM_PREFIX)realize=true;
    ok=realize?contract_realize(s->format,base,&render,&pass,&proof):contract_verify(s->format,base,&pass,&proof);
    free(render);free(proof);
    if(ok&&pass){s->base=base;base=NULL;s->pass=true;}
    free(base);return ok;
}
static bool walk(ProseSearch *s,size_t i,const size_t totals[3]){
    if(s->pass||s->nodes++>=s->node_limit||s->tries>=s->try_limit)return true;
    for(size_t j=0;j<3;j++)if(s->prune[j]){
        const OutRange *r=&s->format->range[additive_metrics[j]];
        if(totals[j]+s->lo[i][j]>r->max||totals[j]+s->hi[i][j]<r->min)return true;
    }
    if(i==s->count){s->tries++;return leaf(s);}
    CandidatePool *pool=&s->pools[i];
    for(size_t j=0;j<pool->n&&!s->pass&&s->nodes<s->node_limit&&s->tries<s->try_limit;j++){
        size_t next[3];for(size_t d=0;d<3;d++)next[d]=totals[d]+pool->v[j].m[additive_metrics[d]];
        s->pick[i]=j;if(!walk(s,i+1,next))return false;
    }
    return true;
}
static bool build_search(const Knowledge*k,ProseSearch *s){
    if(!allocate_terms(s))return true;
    for(size_t i=0;i<s->count;i++)if(!sentence_pool(k,s,i))return false;else if(!s->pools[i].n)return true;
    const OutContract *c=s->format;bool additive=(s->p->english||(s->p->prose_locale&&s->p->prose_locale!=6))&&!s->list&&!c->json&&!c->prefix&&!c->suffix;
    for(size_t j=0;j<c->rule_count;j++)if(c->rules[j].measure>=OM_PREFIX)additive=false;
    for(size_t j=0;j<3;j++)s->prune[j]=additive&&c->range[additive_metrics[j]].active;
    for(size_t i=s->count;i>0;i--)for(size_t j=0;j<3;j++){
        size_t lo=SIZE_MAX,hi=0;CandidatePool *pool=&s->pools[i-1];
        for(size_t a=0;a<pool->n;a++){size_t v=pool->v[a].m[additive_metrics[j]];if(v<lo)lo=v;if(v>hi)hi=v;}
        s->lo[i-1][j]=s->lo[i][j]+lo;s->hi[i-1][j]=s->hi[i][j]+hi;
    }
    const size_t zero[3]={0};return walk(s,0,zero);
}
static bool layout(const OutContract *c,const WritePlan *p,size_t n,size_t groups,size_t paragraphs,bool list,bool numbered){
    if(!n||!groups||groups>n||!paragraphs||paragraphs>groups)return false;
    if(!range(&c->range[OUT_SENTENCES],n)||!range(&c->range[OUT_PARAGRAPHS],paragraphs)||
       !range(&c->range[OUT_ITEMS],list?groups:0)||!range(&c->range[OUT_BULLETS],list&&!numbered?groups:0)||
       !range(&c->range[OUT_NUMBERED],list&&numbered?groups:0))return false;
    if(!range(&c->range[OUT_LINES],groups))return false;
    for(size_t j=0;j<c->rule_count;j++){
        const OutRule *r=&c->rules[j];if(r->measure!=OM_UNIT||r->unit!=OUT_SENTENCES||r->scope==OS_ALL)continue;
        size_t sizes[PROSE_MAX]={0};
        size_t units=r->scope==OS_SENTENCE?n:r->scope==OS_PARAGRAPH?paragraphs:groups;
        for(size_t i=0;i<n;i++){
            size_t g=i*groups/n;
            size_t u=r->scope==OS_SENTENCE?i:r->scope==OS_PARAGRAPH?g*paragraphs/groups:g;
            sizes[u]++;
        }
        for(size_t u=0;u<units;u++)if(!range(&r->range,sizes[u]))return false;
    }
    if((c->bullets&&(!list||numbered))||(c->numbered&&(!list||!numbered)))return false;
    if(p->prose_count_explicit&&!c->range[p->prose_unit].active){
        size_t v=p->prose_unit==OUT_SENTENCES?n:p->prose_unit==OUT_PARAGRAPHS?paragraphs:groups;
        if(v!=p->prose_units)return false;
    }
    return true;
}
static bool prose_generate_locale(const Knowledge *k,const WritePlan *p,const OutContract *format,ChatBuf *out,ChatBuf *proof,bool *complete){
    *complete=false;if(format->contradictory||format->unparsed_constraint)return true;
    bool list=format->bullets||format->numbered||(format->range[OUT_ITEMS].active&&format->range[OUT_ITEMS].min)||
        (format->range[OUT_BULLETS].active&&format->range[OUT_BULLETS].min)||(format->range[OUT_NUMBERED].active&&format->range[OUT_NUMBERED].min);
    for(size_t j=0;j<format->rule_count;j++)if(format->rules[j].scope==OS_ITEM)list=true;
    bool numbered=format->numbered||(format->range[OUT_NUMBERED].active&&format->range[OUT_NUMBERED].min);
    size_t preferred=p->prose_unit==OUT_PARAGRAPHS?p->prose_units*3:p->prose_units;
    if(preferred>PROSE_MAX)preferred=PROSE_MAX;
    bool ok=true;size_t layouts=0,total_nodes=0,total_tries=0;
    for(size_t offset=0;offset<PROSE_MAX&&ok&&!*complete&&layouts<20&&total_nodes<50000&&total_tries<8192;offset++){
        size_t options[]={preferred+offset,preferred>offset?preferred-offset:0};
        for(size_t q=0;q<(offset?2u:1u)&&ok&&!*complete;q++){
            size_t n=options[q];if(!n||n>PROSE_MAX||!range(&format->range[OUT_SENTENCES],n))continue;
            for(size_t g=1;g<=n&&ok&&!*complete&&layouts<20&&total_nodes<50000&&total_tries<8192;g++)for(size_t par=1;par<=g&&ok&&!*complete&&layouts<20&&total_nodes<50000&&total_tries<8192;par++){
                if(!layout(format,p,n,g,par,list,numbered))continue;
                /* With no explicit layout request, use one ordinary
                   paragraph; do not create superfluous list/wrap lines. */
                bool structure=list||p->prose_unit!=OUT_SENTENCES||format->range[OUT_LINES].active||format->range[OUT_PARAGRAPHS].active;
                for(size_t j=0;j<format->rule_count;j++)if(format->rules[j].scope==OS_LINE||format->rules[j].scope==OS_PARAGRAPH)structure=true;
                if(!structure&&g!=1)continue;
                ProseSearch *s=calloc(1,sizeof(*s));if(!s)return false;
                s->format=format;s->p=p;s->count=n;s->groups=g;s->lines=g;s->paragraphs=par;s->list=list;s->numbered=numbered;
                for(size_t i=0;i<n;i++)s->group[i]=i*g/n;
                s->node_limit=50000-total_nodes<PROSE_NODES?50000-total_nodes:PROSE_NODES;
                s->try_limit=8192-total_tries<PROSE_TRIES?8192-total_tries:PROSE_TRIES;
                layouts++;ok=build_search(k,s);total_nodes+=s->nodes;total_tries+=s->tries;
                if(ok&&s->pass){ok=cb_add(out,s->base);*complete=ok;}
                free(s->base);pools_free(s);free(s);
            }
        }
    }
    return ok&&cb_fmt(proof,"; original fictional examples; planned layouts=%zu; candidate search nodes=%zu; whole-text checks=%zu; complete=%d",layouts,total_nodes,total_tries,(int)*complete);
}

/* Language selection changes the realization grammar. Translating a
 * topic requires a single source noun sense with a recorded target
 * lexical equivalent. Ambiguous concepts are not silently replaced. */
bool prose_generate(const Knowledge*k,const WritePlan*p,const OutContract*format,ChatBuf*out,ChatBuf*proof,bool*complete){
    unsigned requested=contract_locale(format);if(!requested)return prose_generate_locale(k,p,format,out,proof,complete);
    *complete=false;
    static const unsigned lang[]={LEX_FR,LEX_ES,LEX_IT,LEX_PT,LEX_RU,LEX_ZH,LEX_HI};
    unsigned source=p->prose_locale?lang[p->prose_locale-1]:p->english?LEX_EN:LEX_JA;
    unsigned target=requested-1;if(target==source)return prose_generate_locale(k,p,format,out,proof,complete);
    WritePlan local=*p;local.english=target==LEX_EN;local.prose_locale=0;
    for(size_t j=0;j<sizeof lang/sizeof *lang;j++)if(lang[j]==target)local.prose_locale=(unsigned)j+1;
    char*topic=NULL;
    if(p->topic&&*p->topic){
        LexSenses senses={0};ChatBuf labels={0};
        bool ok=lexicon_nominal_senses(k->lexicon,p->topic,source,&senses);
        if(!ok)return false;
        if(senses.n!=1||senses.limited)return true;
        ok=lexicon_labels(k->lexicon,senses.id[0],target,&labels);
        if(!ok){free(labels.s);return false;}
        if(!labels.n){free(labels.s);return true;}
        /* All labels are operands of the same source concept. Use one
           lexical realization, not a list of competing meanings. */
        char*end=strstr(labels.s,", ");if(end)*end=0;
        topic=chat_dup(labels.s);free(labels.s);if(!topic)return false;
        local.topic=topic;
    }
    bool ok=prose_generate_locale(k,&local,format,out,proof,complete);free(topic);return ok;
}
