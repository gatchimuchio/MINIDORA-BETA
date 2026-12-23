/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
static bool at(const char *s,const char *p){while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;}
static bool ends(const char *s,const char *p){size_t n=strlen(s),z=strlen(p);return n>=z&&at(s+n-z,p);}
static bool cut(char *s,const char *p){if(!ends(s,p))return false;s[strlen(s)-strlen(p)]=0;return true;}
static const char *find_ci(const char *s,const char *p){for(;*s;s++)if(at(s,p))return s;return NULL;}
static void trim(char *s){char *t=chat_trim(s);if(t){memmove(s,t,strlen(t)+1);free(t);}}
static bool same(const char *a,const char *b){return a&&b&&chat_equal(a,b);}
void event_frame_free(EventFrame *f){
    free(f->predicate);free(f->document);
    for(size_t i=0;i<EV_ROLES;i++)free(f->role[i]);
    *f=(EventFrame){0};
}
void event_graph_free(EventGraph *g){for(size_t i=0;i<g->count;i++)event_frame_free(&g->frames[i]);*g=(EventGraph){0};}
void event_plan_free(EventPlan *p){for(size_t i=0;i<p->count;i++)event_frame_free(&p->frames[i]);*p=(EventPlan){0};}
static bool clone(EventFrame *d,const EventFrame *s){
    *d=(EventFrame){0};d->ask=s->ask;d->tense=s->tense;d->negative=s->negative;d->english=s->english;d->inverse=s->inverse;d->modal=s->modal;
    d->predicate=chat_dup(s->predicate);d->document=chat_dup(s->document);
    if(!d->predicate||!d->document)goto fail;
    for(size_t i=0;i<EV_ROLES;i++)if(s->role[i]&&!(d->role[i]=chat_dup(s->role[i])))goto fail;
    return true;
fail:event_frame_free(d);return false;
}
bool event_store(EventGraph *g,const EventFrame *f){
    if(f->ask!=-2)return false;
    EventFrame x={0};if(!clone(&x,f))return false;
    if(g->count==EVENT_CAP){event_frame_free(&g->frames[0]);memmove(g->frames,g->frames+1,(EVENT_CAP-1)*sizeof(EventFrame));g->count--;}
    g->frames[g->count++]=x;g->focus=g->count-1;g->focus_valid=openverb_is(f->predicate)&&!f->modal;g->used=true;return true;
}
static bool wh(const char *s){
    static const char *const a[]={"誰","だれ","何","なに","どこ","いつ","なぜ","何故","どうして","どれ","who","whom","what","where","when","why","which"};
    for(size_t i=0;i<sizeof(a)/sizeof(*a);i++)if(chat_equal(a[i],s))return true;
    return false;
}
static bool time_word(const char *s){
    static const char *const a[]={"昨日","今日","明日","一昨日","明後日","先週","来週","今朝","昨夜","朝","昼","夜","今","先月","来月","yesterday","today","tomorrow","last week","next week","this morning","last night","now","いつ","when"};
    for(size_t i=0;i<sizeof(a)/sizeof(*a);i++)if(chat_equal(a[i],s))return true;
    return (chat_contains(s,"月")&&chat_contains(s,"日"))||(chat_contains(s,"時")&&strlen(s)<40);
}
static bool role_set(const Knowledge *k,EventFrame *f,int role,const char *raw){
    char *s=chat_trim(raw);if(!s)return false;
    if(f->english){const char *const articles[]={"the ","a ","an "};for(size_t i=0;i<3;i++)if(at(s,articles[i])){memmove(s,s+strlen(articles[i]),strlen(s+strlen(articles[i]))+1);break;}}
    trim(s);if(!*s||strlen(s)>CHAT_QUERY_MAX){free(s);return false;}
    if(wh(s)){
        if(f->ask>=0&&f->ask!=role){free(s);return false;}
        f->ask=role;free(s);return true;
    }
    const char *canonical=kb_alias(k,"entity",s);
    if(f->role[role]){bool ok=chat_equal(f->role[role],canonical);free(s);return ok;}
    f->role[role]=chat_dup(canonical);free(s);return f->role[role]!=NULL;
}
static void role_move(EventFrame *f,int from,int to){
    if(f->role[from]&&!f->role[to]){f->role[to]=f->role[from];f->role[from]=NULL;}
    if(f->ask==from)f->ask=to;
}
static bool normalize(EventFrame *f){
    /* Receive describes the same transfer as give with different participant
       perspective. No new world fact is introduced. */
    if(same(f->predicate,"受け取る")){
        f->inverse=true;
        if(f->role[EV_DEST])return false;
        role_move(f,EV_AGENT,EV_DEST);role_move(f,EV_SOURCE,EV_AGENT);
        if(!chat_text(&f->predicate,"渡す"))return false;
    }
    if(same(f->predicate,"住む"))role_move(f,EV_DEST,EV_LOC);
    if((same(f->predicate,"行く")||same(f->predicate,"来る")||same(f->predicate,"移動する")||same(f->predicate,"到着する"))&&f->ask==EV_LOC)f->ask=EV_DEST;
    if(f->role[EV_DEST]&&time_word(f->role[EV_DEST]))role_move(f,EV_DEST,EV_TIME);
    if(same(f->role[EV_TIME],"明日")||same(f->role[EV_TIME],"tomorrow"))f->tense=EV_FUTURE;
    return true;
}
static size_t protected_noun(const Knowledge *k,const char *p){
    size_t max=0;
    for(size_t i=0;i<k->alias_count;i++){
        const Alias *a=&k->aliases[i];if(strncmp(a->kind,"entity",6))continue;size_t n=strlen(a->alias);
        if(n>max&&at(p,a->alias))max=n;
    }return max;
}
/* Protect a complete dictionary noun only at an argument boundary.
 * Internal kana that look like particles are not structural delimiters. */
static size_t ja_noun_span(const Knowledge*k,const char*p){
    if(!k->lexicon||!*p)return 0;
    char word[128];size_t best=0,n=0;
    while(p[n]&&n+4<sizeof word){
        unsigned char c=(unsigned char)p[n];size_t w=c<128?1u:c<224?2u:c<240?3u:4u;
        if(w==1&&(!isalnum(c)&&c!='-'))break;
        if(strlen(p+n)<w)break;
        n+=w;
        if(!p[n]||at(p+n,"は")||at(p+n,"が")||at(p+n,"を")||at(p+n,"に")||at(p+n,"へ")||at(p+n,"で")||at(p+n,"から")||at(p+n,"まで")||at(p+n,"を使って")){
            memcpy(word,p,n);word[n]=0;LexSenses x;
            if(lexicon_senses(k->lexicon,word,LEX_JA,LEX_NOUN,&x)&&x.n&&!x.limited)best=n;
        }
    }
    return best;
}
/* Strict admission uses the same particle and conjugation parser as
 * conversational events. A nominal span must remain a nominal span;
 * unbound adverbs, quotations, modality and contextual references cannot
 * be absorbed into a participant name in observed-source mode. */
static bool ja_absolute_time(const char *s){
    bool digit=false;
    for(const unsigned char *p=(const unsigned char*)s;*p;p++)if(isdigit(*p)){digit=true;break;}
    return digit&&(chat_contains(s,"年")||chat_contains(s,"月")||chat_contains(s,"日")||chat_contains(s,"時"));
}
static bool strict_ja_atom(const Knowledge *k,const char *s){
    if(!s||!*s||strlen(s)>127)return false;
    if(protected_noun(k,s)==strlen(s))return true;
    LexSenses senses={0};
    if(k->lexicon&&lexicon_senses(k->lexicon,s,LEX_JA,LEX_NOUN,&senses)&&senses.n&&!senses.limited)return true;
    /* Unknown proper names and compounds may consist of ideographs,
       katakana, letters and digits. Unknown hiragana clauses are not NPs. */
    const unsigned char *p=(const unsigned char*)s;
    while(*p){
        if(*p<128){if(!isalnum(*p)&&*p!='-'&&*p!='_')return false;p++;continue;}
        unsigned cp=0,w=0;
        if(*p>=0xc2&&*p<0xe0){cp=*p&31u;w=2;}
        else if(*p>=0xe0&&*p<0xf0){cp=*p&15u;w=3;}
        else if(*p>=0xf0&&*p<0xf5){cp=*p&7u;w=4;}
        else return false;
        for(unsigned j=1;j<w;j++){if(!p[j]||(p[j]&0xc0u)!=0x80u)return false;cp=(cp<<6)|(p[j]&63u);}
        if(!((cp>=0x3400&&cp<=0x9fffu)||(cp>=0x20000&&cp<=0x2fa1fu)||(cp>=0x30a1&&cp<=0x30fau)||cp==0x30fcu||cp==0x30fbu||cp==0x3005u||(cp>=0xff10u&&cp<=0xff19u)||(cp>=0xff21u&&cp<=0xff3au)||(cp>=0xff41u&&cp<=0xff5au)))return false;
        p+=w;
    }
    return true;
}
static bool strict_ja_nominal(const Knowledge *k,const char *s,int role){
    if(!s||!*s||strlen(s)>CHAT_QUERY_MAX)return false;
    if(wh(s)){
        if(same(s,"誰")||same(s,"だれ"))return role==EV_AGENT||role==EV_DEST||role==EV_SOURCE||role==EV_THEME;
        if(same(s,"何")||same(s,"なに")||same(s,"どれ"))return role==EV_THEME||role==EV_TOOL;
        if(same(s,"どこ"))return role==EV_LOC||role==EV_DEST||role==EV_SOURCE;
        if(same(s,"いつ"))return role==EV_TIME;
        return false;
    }
    const char *const disallowed[]={"私","僕","俺","自分","あなた","彼","彼女","我々","我が","弊社","当社","この","その","あの","ここ","そこ","あそこ","こちら","そちら","昨日","今日","明日","先週","来週","今朝","昨夜","現在","当時","先ほど","前者","後者","たぶん","おそらく","多分","恐らく","必ず","推定","未確認","予定","仮に","もし","なら","場合","かもしれ","らしい","と思","と考え","とされ","という","可能性","だけ","のみ","または","あるいは","約","以上","以下","未満","ほぼ"};
    for(size_t i=0;i<sizeof(disallowed)/sizeof(*disallowed);i++)if(chat_contains(s,disallowed[i]))return false;
    if(role==EV_TIME)return ja_absolute_time(s)&&strict_ja_atom(k,s);
    if(role==EV_REASON)return false;
    if(strict_ja_atom(k,s))return true;
    /* Preserve possessive/modifying nominal chains as one opaque role.
       Never add an unstated participant or infer an identity from a title. */
    char *copy=chat_dup(s);if(!copy)return false;
    size_t n=strlen(copy);
    if(n>6&&ends(copy,"さん"))copy[n-6]=0;
    const char *a=copy;bool ok=true;
    for(;;){
        const char *z=strstr(a,"の");
        char *term=z?chat_slice(a,(size_t)(z-a)):chat_dup(a);
        ok=term&&strict_ja_atom(k,term);free(term);
        if(!ok||!z)break;
        a=z+3;
    }
    free(copy);return ok;
}
static bool strict_ja_bind(const Knowledge *k,EventFrame *f,int role,const char *raw,bool strict){
    if(strict&&(!strict_ja_nominal(k,raw,role)||f->role[role]||f->ask==role))return false;
    return role_set(k,f,role,raw);
}
static bool parse_ja(const Knowledge *k,char *s,EventFrame *f,bool strict){
    bool interrogative=false;
    if(cut(s,"？")||cut(s,"?"))interrogative=true;
    else{cut(s,"。");cut(s,"！");cut(s,"!");}
    trim(s);if(cut(s,"か"))interrogative=true;else if(!strict&&(cut(s,"よ")||cut(s,"ね"))){}
    if(strict&&interrogative){if(!cut(s,"のです")&&!cut(s,"んです"))cut(s,"の");}
    trim(s);f->ask=interrogative?-1:-2;
    /* Hypotheticals are not admitted as actual events; they remain marked
       until a future modality-aware query can explicitly ask for them. */
    f->modal=chat_contains(s,"もし")||chat_contains(s,"なら")||chat_contains(s,"としたら")||chat_contains(s,"かもしれ");
    VerbMatch m={0};if(!morph_verb_ja(k,s,&m))return false;
    f->predicate=chat_dup(m.predicate);if(!f->predicate)return false;f->tense=m.tense;f->negative=m.negative;
    s[m.offset]=0;trim(s);
    const char *p=s;
    /* Time or causal adjunct at the beginning of a clause. */
    const char *comma=strstr(p,"、");if(!comma)comma=strchr(p,',');
    if(comma){
        char *x=chat_slice(p,(size_t)(comma-p));if(!x)return false;trim(x);
        if(time_word(x)){if(!strict_ja_bind(k,f,EV_TIME,x,strict)){free(x);return false;}p=comma+(at(comma,"、")?3:1);}
        else if(!strict&&(cut(x,"のため")||cut(x,"ため")||cut(x,"ので"))){if(!role_set(k,f,EV_REASON,x)){free(x);return false;}p=comma+(at(comma,"、")?3:1);}
        else if(strict){free(x);return false;}
        free(x);
    }
    const char *const times[]={"一昨日","明後日","昨日","今日","明日","今朝","昨夜","先週","来週","いつ","なぜ","何故","どうして"};
    for(size_t i=0;i<sizeof(times)/sizeof(*times);i++)if(at(p,times[i])){
        int role=i>=10?EV_REASON:EV_TIME;size_t n=strlen(times[i]);
        if(!p[n]||(!at(p+n,"は")&&!at(p+n,"が")&&!at(p+n,"に")&&!at(p+n,"の"))){if(!strict_ja_bind(k,f,role,times[i],strict))return false;p+=n;while(*p==' ')p++;}
        break;
    }
    typedef struct {const char *text;int role;} Particle;
    static const Particle ps[]={{"から",EV_SOURCE},{"まで",EV_DEST},{"によって",EV_TOOL},{"を使って",EV_TOOL},{"へ",EV_DEST},{"に",EV_DEST},{"で",EV_LOC},{"を",EV_THEME},{"は",EV_AGENT},{"が",EV_AGENT}};
    const char *begin=p;size_t assigned=0;
    while(*p){
        size_t protected=protected_noun(k,p);if(p==begin){size_t lex=ja_noun_span(k,p);if(lex>protected)protected=lex;}
        if(protected){p+=protected;continue;}
        bool matched=false;
        if(p>begin)for(size_t i=0;i<sizeof(ps)/sizeof(*ps);i++)if(at(p,ps[i].text)){
            char *v=chat_slice(begin,(size_t)(p-begin));if(!v)return false;trim(v);
            int role=ps[i].role;
            if(role==EV_AGENT&&f->role[EV_AGENT]&&same(f->predicate,"好む"))role=EV_THEME;
            if(role==EV_DEST&&time_word(v))role=EV_TIME;
            if(role==EV_LOC&&same(f->predicate,"住む"))role=EV_LOC;
            bool ok=*v&&strict_ja_bind(k,f,role,v,strict);free(v);if(!ok)return false;
            p+=strlen(ps[i].text);begin=p;matched=true;assigned++;break;
        }
        if(!matched)p++;
    }
    char *rest=chat_trim(begin);if(!rest)return false;bool ok=!*rest;
    if(*rest&&time_word(rest))ok=strict_ja_bind(k,f,EV_TIME,rest,strict);
    else if(!strict&&(same(rest,"なぜ")||same(rest,"何故")||same(rest,"どうして")))ok=role_set(k,f,EV_REASON,rest);
    free(rest);
    if(!ok||(!assigned&&!f->role[EV_TIME]&&f->ask<0))return false;
    if(f->ask==-2&&!f->role[EV_AGENT])return false; /* no invented actor */
    if(strict&&(f->modal||!assigned))return false;
    return normalize(f);
}
static const char *first_prep(const char *s,const char **label,int *role){
    typedef struct {const char *s;int role;} Prep;
    static const Prep p[]={{" to ",EV_DEST},{" from ",EV_SOURCE},{" at ",EV_LOC},{" in ",EV_LOC},{" on ",EV_TIME},{" with ",EV_TOOL},{" because of ",EV_REASON},{" for ",EV_DEST}};
    const char *best=NULL;
    for(size_t i=0;i<sizeof(p)/sizeof(*p);i++){const char *z=find_ci(s,p[i].s);if(z&&(!best||z<best)){best=z;*label=p[i].s;*role=p[i].role;}}
    return best;
}
static bool parse_en(const Knowledge *k,char *s,EventFrame *f){
    bool question=cut(s,"?");if(!question){cut(s,".");cut(s,"!");}
    trim(s);f->ask=question?-1:-2;
    char *p=s;int wh_role=-1;bool wh_front=false,aux=false;
    static const char *const ws[]={"who ","whom ","what ","where ","when ","why "};
    for(size_t i=0;i<6;i++)if(at(p,ws[i])){question=true;f->ask=-1;wh_front=true;wh_role=i<=1?EV_AGENT:i==2?EV_THEME:i==3?EV_LOC:i==4?EV_TIME:EV_REASON;p+=strlen(ws[i]);break;}
    const char *const auxiliaries[]={"did ","does ","do ","will ","can ","could ","would ","should ","may ","might "};
    EvTense t=EV_UNSPEC;
    for(size_t i=0;i<10;i++)if(at(p,auxiliaries[i])){aux=true;question=true;t=i==0?EV_PAST:i==3?EV_FUTURE:EV_NONPAST;f->modal=i>=4;p+=strlen(auxiliaries[i]);break;}
    if(wh_front&&!aux&&(at(p,"is ")||at(p,"are ")||at(p,"was ")||at(p,"were ")))return false;
    if(wh_front&&wh_role==EV_AGENT&&aux)wh_role=EV_THEME;
    VerbMatch m={0};if(!morph_verb_en(k,p,&m))return false;
    f->predicate=chat_dup(m.predicate);if(!f->predicate)return false;f->tense=t!=EV_UNSPEC?t:m.tense;
    char *sub=chat_slice(p,m.offset),*tail=chat_trim(p+m.offset+m.bytes);if(!sub||!tail){free(sub);free(tail);return false;}trim(sub);
    if(cut(sub," did not")){f->negative=true;f->tense=EV_PAST;}
    else if(cut(sub," does not")||cut(sub," do not"))f->negative=true;
    else if(cut(sub," will not")){f->negative=true;f->tense=EV_FUTURE;}
    else if(cut(sub," will"))f->tense=EV_FUTURE;
    else if(cut(sub," might")||cut(sub," may")||cut(sub," could")||cut(sub," should")||cut(sub," would"))f->modal=true;
    trim(sub);
    bool ok=true;
    if(*sub)ok=role_set(k,f,EV_AGENT,sub);
    else if(!wh_front||wh_role!=EV_AGENT)ok=false;
    if(wh_front)f->ask=wh_role;else if(question)f->ask=-1;
    /* Deictic adverbs are typed coordinates, separate from the theme. */
    trim(tail);
    static const struct {const char *word;int role;} deictic[]={{"there",EV_LOC},{"here",EV_LOC},{"then",EV_TIME}};
    for(size_t i=0;i<sizeof(deictic)/sizeof(*deictic);i++){
        size_t n=strlen(deictic[i].word),len=strlen(tail);
        if(chat_equal(tail,deictic[i].word)||(len>n&&tail[len-n-1]==' '&&at(tail+len-n,deictic[i].word)&&!tail[len])){
            if(!role_set(k,f,deictic[i].role,deictic[i].word)){ok=false;break;}
            if(chat_equal(tail,deictic[i].word))tail[0]=0;else tail[len-n-1]=0;
            trim(tail);break;
        }
    }
    /* Time adjuncts without a preposition. */
    static const char *const tm[]={" yesterday"," today"," tomorrow"," last week"," next week"," this morning"," last night"};
    for(size_t i=0;i<sizeof(tm)/sizeof(*tm);i++)if(ends(tail,tm[i])||chat_equal(tail,tm[i]+1)){
        ok=ok&&role_set(k,f,EV_TIME,tm[i]+1);
        if(!cut(tail,tm[i]))tail[0]=0;
        trim(tail);break;
    }
    /* A final stranded preposition in an interrogative binds the missing role. */
    if(wh_front){
        if(cut(tail," from")||chat_equal(tail,"from")){if(chat_equal(tail,"from"))tail[0]=0;f->ask=EV_SOURCE;}
        else if(cut(tail," to")||chat_equal(tail,"to")){if(chat_equal(tail,"to"))tail[0]=0;f->ask=EV_DEST;}
        else if(cut(tail," with")||chat_equal(tail,"with")){if(chat_equal(tail,"with"))tail[0]=0;f->ask=EV_TOOL;}
    }
    trim(tail);const char *label=NULL;int role=0;const char *z=first_prep(tail,&label,&role);
    /* Prepositions at the very start have no direct object. */
    if(at(tail,"to ")){z=tail;label="to ";role=EV_DEST;}
    else if(at(tail,"from ")){z=tail;label="from ";role=EV_SOURCE;}
    else if(at(tail,"in ")){z=tail;label="in ";role=EV_LOC;}
    else if(at(tail,"at ")){z=tail;label="at ";role=EV_LOC;}
    else if(at(tail,"on ")){z=tail;label="on ";role=EV_TIME;}
    char *theme=z?chat_slice(tail,(size_t)(z-tail)):chat_dup(tail);
    if(!theme)ok=false;
    if(theme){trim(theme);
        if(*theme&&same(f->predicate,"渡す")&&!z){
            const char *a=find_ci(theme," a "),*b=find_ci(theme," the "),*c=find_ci(theme," an ");const char *d=a?a:b?b:c;
            if(d){char *dest=chat_slice(theme,(size_t)(d-theme));ok=ok&&dest&&role_set(k,f,EV_DEST,dest);free(dest);memmove(theme,d+1,strlen(d+1)+1);}
            else if(f->ask==EV_THEME){ok=ok&&role_set(k,f,EV_DEST,theme);theme[0]=0;}
        }
        if(*theme)ok=ok&&role_set(k,f,EV_THEME,theme);
    }
    while(z&&ok){const char *v=z+strlen(label);const char *next_label=NULL;int next_role=0;const char *next=first_prep(v,&next_label,&next_role);
        char *x=next?chat_slice(v,(size_t)(next-v)):chat_dup(v);ok=x&&role_set(k,f,role,x);free(x);z=next;label=next_label;role=next_role;}
    free(theme);free(sub);free(tail);
    if(!question&&!f->role[EV_AGENT])ok=false;
    return ok&&normalize(f);
}
/* Try every explicit argument/predicate boundary. An ambiguous set of
 * complete analyses is not silently resolved by longest suffix. Only an
 * entire role parse with a forward-checked dictionary lemma qualifies. */
static bool dictionary_ja_event(const Knowledge*k,const char*input,EventFrame*out,bool strict){
    if(!k->lexicon||strlen(input)>CHAT_QUERY_MAX)return false;
    const char*bad[]={"もし","なら","場合","かもしれ","と思","と考え","予定","べき","ので","ために","後に","前に","「","『"};
    for(size_t i=0;i<sizeof bad/sizeof *bad;i++)if(chat_contains(input,bad[i]))return false;
    char*s=chat_trim(input);if(!s)return false;
    bool interrogative=cut(s,"？")||cut(s,"?");cut(s,"。");cut(s,"！");cut(s,"!");if(cut(s,"か"))interrogative=true;trim(s);
    if(strict&&interrogative){if(!cut(s,"のです")&&!cut(s,"んです"))cut(s,"の");}
    const char*particles[]={"を使って","によって","から","まで","は","が","を","に","へ","で","いつ","なぜ"};
    bool found=false,ambiguous=false;size_t predicate_width=0;
    for(const char*p=s;*p&&!ambiguous;){
        unsigned char c=(unsigned char)*p;size_t step=c<128?1u:c<224?2u:c<240?3u:4u;
        for(size_t i=0;i<sizeof particles/sizeof *particles&&!ambiguous;i++){
            if(p==s||!at(p,particles[i]))continue;
            const char*verb=p+strlen(particles[i]);if(!*verb)continue;
            size_t width=strlen(verb);
            /* A successful complete conjugation owns its suffix. Kana
               such as で inside ませんでした cannot begin a second,
               shorter predicate argument boundary. */
            if(found&&width<predicate_width)continue;
            JaVerbs cand;if(!morph_ja_dictionary(k,verb,&cand)){ambiguous=true;break;}
            if(cand.limited){ambiguous=true;break;}
            for(size_t j=0;j<cand.n;j++){
                JaVerb*v=&cand.v[j];ChatBuf id={0};cb_fmt(&id,"@ov:ja-lex:%s",v->lemma);
                char*key=cb_take(&id);if(!key){ambiguous=true;break;}
                Knowledge temp=*k;temp.aliases=malloc((k->alias_count+1)*sizeof(Alias));
                if(!temp.aliases){free(key);ambiguous=true;break;}
                if(k->alias_count)memcpy(temp.aliases,k->aliases,k->alias_count*sizeof(Alias));
                temp.aliases[k->alias_count]=(Alias){(char*)v->kind,v->lemma,key};temp.alias_count++;
                char*raw=chat_trim(input);EventFrame f={0};f.english=false;
                bool ok=raw&&parse_ja(&temp,raw,&f,strict)&&chat_equal(f.predicate,key)&&(f.tense==v->tense||(f.tense==EV_FUTURE&&v->tense==EV_NONPAST))&&f.negative==v->negative;
                free(raw);free(temp.aliases);free(key);
                if(ok){
                    if(found&&width>predicate_width){event_frame_free(out);found=false;}
                    if(found){
                        bool sameframe=openverb_identity(out->predicate,f.predicate)&&out->ask==f.ask&&out->tense==f.tense&&out->negative==f.negative;
                        for(size_t z=0;z<EV_ROLES;z++)if((out->role[z]||f.role[z])&&!same(out->role[z],f.role[z]))sameframe=false;
                        if(!sameframe)ambiguous=true;
                    }else{*out=f;f=(EventFrame){0};found=true;predicate_width=width;}
                }
                event_frame_free(&f);
            }
        }
        p+=step;
    }
    free(s);if(ambiguous){event_frame_free(out);return false;}return found;
}
static bool event_parse_mode(const Knowledge *k,const char *input,EventFrame *f,bool strict){
    *f=(EventFrame){0};char *s=chat_trim(input);if(!s)return false;
    f->english=chat_is_english(s);bool ok=f->english?parse_en(k,s,f):parse_ja(k,s,f,strict);
    if(!ok){
        bool en=f->english;event_frame_free(f);OpenVerb v={0};
        if(!en)ok=dictionary_ja_event(k,input,f,strict);
        if(!ok&&!strict&&openverb_candidate(input,en,&v)){
            /* The inferred lexical form lives for this parse only. Reuse the
               existing role parser, not a second event/reasoning engine. */
            Knowledge temp=*k;temp.aliases=malloc((k->alias_count+1)*sizeof(Alias));
            if(temp.aliases){
                if(k->alias_count)memcpy(temp.aliases,k->aliases,k->alias_count*sizeof(Alias));
                temp.aliases[k->alias_count]=v.alias;temp.alias_count++;
                free(s);s=chat_trim(input);f->english=en;
                if(s)ok=en?parse_en(&temp,s,f):parse_ja(&temp,s,f,strict);
                /* A candidate may expose an old lexical match that omitted
                   the actual predicate. Accept only the constructed binding. */
                if(ok&&!openverb_is(f->predicate))ok=false;
                free(temp.aliases);
            }
            openverb_free(&v);
        }
    }
    if(ok){f->document=chat_dup(input);ok=f->document!=NULL;}
    free(s);if(!ok)event_frame_free(f);return ok;
}
bool event_parse(const Knowledge *k,const char *input,EventFrame *f){return event_parse_mode(k,input,f,false);}
bool event_parse_strict_ja(const Knowledge *k,const char *input,EventFrame *f){
    *f=(EventFrame){0};
    if(!input||chat_is_english(input)||strlen(input)>CHAT_QUERY_MAX||!chat_utf8(input))return false;
    const char *const invalid[]={"\n","\r","：",":",";", "；","「","」","『","』","\"","“","”","（","）","(",")","…","...","もし","なら","場合","かもしれ","としたら","と思","と考え","とされ","予定","べき","らしい","という","とのこと","と報じ","ので","ために"};
    for(size_t i=0;i<sizeof(invalid)/sizeof(*invalid);i++)if(chat_contains(input,invalid[i]))return false;
    if(!event_parse_mode(k,input,f,true))return false;
    if(f->english||f->modal||f->ask==EV_REASON||
       (f->ask==-2&&!f->role[EV_AGENT])||
       (f->ask!=-2&&f->ask!=EV_AGENT&&!f->role[EV_AGENT])||
       (!f->role[EV_AGENT]&&!f->role[EV_THEME]&&!f->role[EV_DEST]&&!f->role[EV_LOC]&&!f->role[EV_TIME]&&!f->role[EV_SOURCE]&&!f->role[EV_TOOL])){
        event_frame_free(f);return false;
    }
    return true;
}
bool event_plan(const Knowledge *k,const char *text,const EventGraph *g,EventPlan *p){
    *p=(EventPlan){0};
    /* Protected payloads are handled by other modules; never interpret
       quoted imperatives or markup as event assertions. */
    if(chat_contains(text,":")||chat_contains(text,"：")||chat_contains(text,"「")||chat_contains(text,"『")||chat_contains(text,"\""))return true;
    char *parts[16]={0};size_t n=lang_sentences(text,parts,16);if(!n)return true;
    size_t recognized=0;bool statement=false,question=false;
    for(size_t i=0;i<n;i++){
        EventFrame f={0};if(event_parse(k,parts[i],&f)){
            if(openverb_is(f.predicate)&&f.ask!=-2){
                bool compatible=false;
                for(size_t j=0;j<g->count;j++)if(openverb_identity(g->frames[j].predicate,f.predicate))compatible=true;
                for(size_t j=0;j<p->count;j++)if(openverb_identity(p->frames[j].predicate,f.predicate))compatible=true;
                if(!compatible){event_frame_free(&f);free(parts[i]);continue;}
            }
            if(f.ask==-2)statement=true;else question=true;
            p->frames[p->count++]=f;recognized++;
        }
        free(parts[i]);
    }
    /* A sole query with no conversational graph belongs to other language
       modules unless it follows assertions in the same input. */
    p->handled=recognized>0&&(statement||(question&&g->count));
    if(p->handled&&recognized<n)p->ambiguous=true;
    if(!p->handled)event_plan_free(p);
    return true;
}
bool event_frame_matches(const EventFrame *f,const EventFrame *q,bool relative){
    if(!openverb_identity(f->predicate,q->predicate)||f->modal||q->modal)return false;
    if(!relative&&q->tense!=EV_UNSPEC&&f->tense!=EV_UNSPEC&&q->tense!=f->tense)return false;
    for(size_t i=0;i<EV_ROLES;i++)if(q->role[i]&&!same(f->role[i],q->role[i]))return false;
    return true;
}
static bool matches(const EventFrame*f,const EventFrame*q){return event_frame_matches(f,q,false);}
bool event_frame_same(const EventFrame*a,const EventFrame*b){
    if(!event_frame_matches(a,b,false)||!event_frame_matches(b,a,false))return false;
    return true;
}
void event_focus_query(EventGraph *g,const EventFrame *q){
    g->used=true;g->focus_valid=false;size_t count=0;
    for(size_t i=0;i<g->count;i++)if(openverb_is(g->frames[i].predicate)&&matches(&g->frames[i],q)&&!g->frames[i].negative){g->focus=i;count++;}
    g->focus_valid=count==1;
}
bool event_followup(const EventGraph *g,const char *input,EventPlan *p){
    *p=(EventPlan){0};if(!g->focus_valid||g->focus>=g->count)return true;
    const EventFrame *f=&g->frames[g->focus];
    if(!openverb_is(f->predicate)||f->modal||f->negative||f->english!=chat_is_english(input)||strlen(input)>100)return true;
    char *v=meaning_key(input);if(!v)return false;int role=-1;
    if(f->english){
        const char *const phrases[]={"who","who did that","who was involved","what was involved","what was the object","where","where was that","where did that happen","when","when was that","when did that happen","why","why did that happen","what was used","what was the destination","where did it come from"};
        const int roles[]={EV_AGENT,EV_AGENT,EV_AGENT,EV_THEME,EV_THEME,EV_LOC,EV_LOC,EV_LOC,EV_TIME,EV_TIME,EV_TIME,EV_REASON,EV_REASON,EV_TOOL,EV_DEST,EV_SOURCE};
        for(size_t i=0;i<sizeof(roles)/sizeof(*roles);i++)if(chat_equal(v,phrases[i]))role=roles[i];
    }else{
        const char *const phrases[]={"誰が","それは誰が","誰がやった","何を","何が対象","それは何を","どこで","それはどこで","場所は","いつ","それはいつ","時期は","なぜ","それはなぜ","理由は","何を使って","どこへ","どこから"};
        const int roles[]={EV_AGENT,EV_AGENT,EV_AGENT,EV_THEME,EV_THEME,EV_THEME,EV_LOC,EV_LOC,EV_LOC,EV_TIME,EV_TIME,EV_TIME,EV_REASON,EV_REASON,EV_REASON,EV_TOOL,EV_DEST,EV_SOURCE};
        for(size_t i=0;i<sizeof(roles)/sizeof(*roles);i++)if(chat_equal(v,phrases[i]))role=roles[i];
    }
    free(v);if(role<0)return true;
    if(!clone(&p->frames[0],f))return false;
    EventFrame *q=&p->frames[0];q->ask=role;free(q->role[role]);q->role[role]=NULL;
    if(!chat_text(&q->document,input)){event_frame_free(q);return false;}
    p->count=1;p->handled=true;return true;
}
bool event_query(const Knowledge *k,const EventGraph *g,const EventFrame *q,Evidence *ev){
    if(q->ask==-2){return evidence_add(ev,"発話内記述","利用者の叙述（会話内限定）",q->document,"event-v1");}
    ChatBuf values={0},docs={0};const char *seen[EVENT_CAP];size_t n=0;bool ok=true;
    for(size_t i=0;i<g->count&&ok;i++){
        const EventFrame *f=&g->frames[i];if(!matches(f,q))continue;
        if(q->ask==-1){
            ok=evidence_add(ev,f->negative==q->negative?"一致":"反証","会話内事象",f->document,"event-v1");
        }else if(!f->negative&&f->role[q->ask]){
            const char *v=f->role[q->ask];bool dup=false;for(size_t j=0;j<n;j++)if(same(seen[j],v))dup=true;
            if(!dup){if(n)cb_add(&values,q->english?", ":"、");cb_add(&values,kb_label(k,"entity",v,q->english));seen[n++]=v;}
            if(docs.n)cb_add(&docs,"\n");
            cb_add(&docs,f->document);
        }
    }
    if(ok&&n){char *v=cb_take(&values),*d=cb_take(&docs);ok=v&&d&&strlen(v)<=CHAT_TEXT_MAX&&strlen(d)<=CHAT_TEXT_MAX&&evidence_add(ev,v,"会話内事象（条件に一致した記述の集合）",d,"event-v1");free(v);free(d);}
    else{free(values.s);free(docs.s);}
    return ok;
}
bool event_realize(ChatBuf *b,const Knowledge *k,const EventFrame *f,bool en){
    if(openverb_is(f->predicate))return en==f->english&&f->document&&cb_add(b,f->document);
    /* All content comes from role bindings; unspecified arguments are not
       supplied with invented people, times or places. */
    const char *v[EV_ROLES];for(size_t i=0;i<EV_ROLES;i++)v[i]=f->role[i]?kb_label(k,"entity",f->role[i],en):NULL;
    bool inverse=f->inverse&&same(f->predicate,"渡す");const char *pred=inverse?"受け取る":f->predicate;
    if(inverse){const char *a=v[EV_AGENT];v[EV_AGENT]=v[EV_DEST];v[EV_SOURCE]=a;v[EV_DEST]=NULL;}
    if(!en){
        if(v[EV_REASON])cb_fmt(b,"%sのため、",v[EV_REASON]);
        if(v[EV_TIME])cb_fmt(b,"%s、",v[EV_TIME]);
        const char *const particles[]={"は","を","に","から","で","","で",""};
        for(size_t i=0;i<EV_ROLES;i++)if(i!=EV_TIME&&i!=EV_REASON&&v[i])cb_fmt(b,"%s%s",v[i],particles[i]);
        if(!morph_realize(k,pred,false,f->tense,f->negative,false,b))return false;
        cb_add(b,"。");
    }else{
        if(!v[EV_AGENT])return false;
        bool first=same(v[EV_AGENT],"I")||same(f->role[EV_AGENT],"私");cb_add(b,first?"I":v[EV_AGENT]);cb_add(b," ");
        if(!morph_realize(k,pred,true,f->tense,f->negative,!first,b))return false;
        if(v[EV_THEME]){
            /* Japanese supplies no grammatical definiteness; use an
             * indefinite article only for a known single count noun. */
            bool count=same(f->role[EV_THEME],"本")||same(f->role[EV_THEME],"手紙")||same(f->role[EV_THEME],"りんご")||same(f->role[EV_THEME],"車")||same(f->role[EV_THEME],"椅子")||same(f->role[EV_THEME],"机")||same(f->role[EV_THEME],"荷物")||same(f->role[EV_THEME],"部品")||same(f->role[EV_THEME],"工具");
            if(count)cb_add(b,strchr("aeiouAEIOU",v[EV_THEME][0])?" an ":" a ");else cb_add(b," ");
            cb_add(b,v[EV_THEME]);
        }
        const char *const prep[]={"",""," to "," from "," at "," "," with "," because of "};
        for(size_t i=EV_DEST;i<EV_ROLES;i++)if(v[i])cb_fmt(b,"%s%s",prep[i],v[i]);
        cb_add(b,".");
    }return !b->failed;
}
static bool open_event_reply(ChatBuf *b,const Knowledge *k,const EventFrame *q){
    bool en=q->english;
    const char *agent=q->role[EV_AGENT],*theme=q->role[EV_THEME],*loc=q->role[EV_LOC],*time=q->role[EV_TIME];
    if(q->negative||q->modal)return cb_fmt(b,en?"Understood as a %s statement, not a confirmed event: %s":"%sの記述として受け取りました。%s",q->modal?(en?"possible":"可能性"):(en?"negative":"否定"),q->document);
    if(theme&&agent){
        if(!cb_fmt(b,en?"So %s was the actor and %s was the object involved":"%sが%sを対象に作業したということですね",kb_label(k,"entity",agent,en),kb_label(k,"entity",theme,en)))return false;
    }else if(!cb_add(b,q->document))return false;
    if(loc&&time){
        if(!cb_fmt(b,en?", at %s %s.":"。場所は%s、時点は%sですね。",kb_label(k,"entity",loc,en),kb_label(k,"entity",time,en)))return false;
    }else if(loc){if(!cb_fmt(b,en?", at %s.":"。場所は%sですね。",kb_label(k,"entity",loc,en)))return false;}
    else if(time){if(!cb_fmt(b,en?", %s.":"。時点は%sですね。",kb_label(k,"entity",time,en)))return false;}
    else if(!cb_add(b,en?".":"。"))return false;
    return cb_add(b,en?" What happened as a result?":" その結果、どうなったのですか？");
}
bool event_reply(ChatBuf *b,const Knowledge *k,const EventFrame *q,const MdDecisionItem *it,const Evidence *e){
    bool en=q->english;
    if(it->kind==MD_DECISION_UNKNOWN)return cb_add(b,en?"I cannot establish that from the conversational statements.":"会話中の記述からは確認できる根拠がありません。");
    if(q->ask==-2&&openverb_is(q->predicate))return open_event_reply(b,k,q);
    if(q->ask==-2){cb_add(b,q->modal?(en?"Noted as a hypothetical/possible event only: ":"仮定・可能性の記述としてのみ保持しました: "):(en?"I have noted this as your statement for this conversation: ":"会話中の記述として受け取りました: "));return event_realize(b,k,q,en);}
    if(it->kind==MD_DECISION_CONFLICT)cb_add(b,en?"Conflicting statements; I cannot settle this.":"会話内の記述が競合しています。確定しません。");
    else if(q->ask==-1)cb_add(b,same(it->values[0],"一致")?(en?"Yes, that matches the stated event.":"はい、提示された記述と一致します。"):(en?"The stated event contradicts that proposition.":"提示された記述はその命題と一致しません。"));
    else if(it->value_count)cb_fmt(b,en?"From the stated events: %s.":"提示された記述では、%sです。",it->values[0]);
    for(size_t i=0;i<it->value_count;i++)for(size_t j=0;j<e->n;j++)if(same(it->values[i],e->e[j].value))cb_fmt(b,en?"\nSource: %s":"\n根拠: %s",e->e[j].document);
    return !b->failed;
}
bool event_translate(const Knowledge *k,const char *input,bool en,Evidence *e){
    EventFrame f={0};if(!event_parse(k,input,&f))return true;
    bool ok=true;
    if(f.ask==-2&&!f.modal&&!openverb_is(f.predicate)){
        /* Untranslated proper names are retained; other unknown lexical
           content is not presented as complete translation. */
        bool complete=true;
        for(size_t i=0;i<EV_ROLES;i++)if(f.role[i]){
            const char *label=kb_label(k,"entity",f.role[i],en);
            if(label==f.role[i]&&en&&i!=EV_AGENT){for(const unsigned char *p=(const unsigned char*)label;*p;p++)if(*p>=128)complete=false;}
            if(label==f.role[i]&&!en&&(!f.role[i][0]||!isupper((unsigned char)f.role[i][0])))complete=false;
        }
        if(complete){ChatBuf b={0};ok=event_realize(&b,k,&f,en);char *v=cb_take(&b);ok=ok&&v&&evidence_add(e,v,"意味役割と活用からの文生成",input,"event-translation-v1");free(v);}
    }
    event_frame_free(&f);return ok;
}
