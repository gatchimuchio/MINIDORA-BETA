/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* All offsets are UTF-8 byte spans. Longest entity/relationship names are
 * protected from grammatical splitting, e.g. オームの法則 and "made of". */
static bool ascii_word(unsigned char c){return c<128&&(isalnum(c)||c=='_');}
static unsigned char lower(unsigned char c){return c>='A'&&c<='Z'?(unsigned char)(c+32):c;}
static bool at(const char *s,const char *p){while(*p){if(!*s||lower((unsigned char)*s++)!=lower((unsigned char)*p++))return false;}return true;}
static const char *find_ci(const char *s,const char *p){for(;*s;s++)if(at(s,p))return s;return NULL;}
static bool ends(const char *s,const char *p){size_t n=strlen(s),m=strlen(p);return n>=m&&at(s+n-m,p);}
static bool strip_suffix(char *s,const char *p){if(!ends(s,p))return false;s[strlen(s)-strlen(p)]=0;return true;}
static void trim_inplace(char *s){char *t=chat_trim(s);if(t){memmove(s,t,strlen(t)+1);free(t);}}
static bool all_ascii(const char *s){for(;*s;s++)if((unsigned char)*s>=128)return false;return true;}
static bool match_word(const char *base,const char *s,const char *word){
    if(!at(s,word))return false;
    size_t n=strlen(word);
    return !all_ascii(word)||(!(s>base&&ascii_word((unsigned char)s[-1]))&&!ascii_word((unsigned char)s[n]));
}
static bool abbreviation_span(const char *a,const char *z,const char *word){
    size_t n=(size_t)(z-a);if(n!=strlen(word))return false;
    for(size_t i=0;i<n;i++)if(lower((unsigned char)a[i])!=(unsigned char)word[i])return false;
    return true;
}
/* A title or an initial inside a name is not a sentence boundary. Keep
 * this decision in the shared segmenter so document parsing and question
 * evidence retain the same participant span. */
bool lang_abbreviation_period(const char *begin,const char *dot){
    const char *a=dot;
    while(a>begin&&(isalpha((unsigned char)a[-1])||a[-1]=='.'))a--;
    static const char *const titles[]={
        "mr","mrs","ms","mx","dr","prof","rev","fr","sr","jr","st","mt",
        "gen","rep","sen","gov","pres","capt","sgt","lt","col","maj","cmdr","adm",
        "hon","messrs","mme","mlle"
    };
    if(isupper((unsigned char)*a))for(size_t i=0;i<sizeof titles/sizeof *titles;i++)if(abbreviation_span(a,dot,titles[i]))return true;
    if(abbreviation_span(a,dot,"e.g")||abbreviation_span(a,dot,"i.e"))return true;
    const char *next=dot+1;while(isspace((unsigned char)*next))next++;
    const char *previous=a;while(previous>begin&&isspace((unsigned char)previous[-1]))previous--;
    if(a<dot&&dot-a==1&&isupper((unsigned char)a[0])&&isupper((unsigned char)*next)&&
       (previous==begin||(previous>begin&&previous[-1]=='.')))return true;
    bool dotted=false,letters=true,uppercase=true;
    for(const char*p=a;p<dot;p++){
        if(*p=='.')dotted=true;
        else if(!isalpha((unsigned char)*p))letters=false;
        else if(!isupper((unsigned char)*p))uppercase=false;
    }
    if(dotted&&letters&&uppercase&&dot-a>=3&&isupper((unsigned char)*next))return true;
    static const char *const months[]={"jan","feb","mar","apr","jun","jul","aug","sep","sept","oct","nov","dec"};
    for(size_t i=0;i<sizeof months/sizeof *months;i++)if(abbreviation_span(a,dot,months[i])&&isdigit((unsigned char)*next))return true;
    return false;
}
static size_t protected_len(const Knowledge *k,const char *base,const char *s,bool relations){
    size_t max=0;
    for(size_t i=0;i<k->alias_count;i++){
        const Alias *a=&k->aliases[i];
        bool kind=!strncmp(a->kind,"entity",6)||(relations&&!strncmp(a->kind,"relation",8)&&!chat_equal(a->canonical,"定義"));
        size_t n=strlen(a->alias);
        if(kind&&n>max&&match_word(base,s,a->alias))max=n;
    }
    for(size_t i=0;i<k->count;i++)if(k->facts[i].user){
        const char *names[]={k->facts[i].subject,k->facts[i].relation};
        for(size_t j=0;j<(relations?2u:1u);j++){size_t n=strlen(names[j]);if(n>max&&match_word(base,s,names[j]))max=n;}
    }
    return max;
}
static size_t close_quote(const char *s,const char **close){
    static const char *opens[]={"「","『","（","(", "\"","“","‘","【"};
    static const char *closes[]={"」","』","）",")","\"","”","’","】"};
    for(size_t i=0;i<sizeof(opens)/sizeof(*opens);i++)if(at(s,opens[i])){*close=closes[i];return strlen(opens[i]);}
    return 0;
}
/* Scan outside protected lexemes and quotations. Longest separators first. */
static const char *separator(const Knowledge *k,const char *s,const char *const *seps,size_t n,bool protect_rel,size_t *width){
    const char *quote=NULL;
    for(const char *p=s;*p;){
        if(quote){if(at(p,quote)){p+=strlen(quote);quote=NULL;}else p++;continue;}
        size_t z=close_quote(p,&quote);if(z){p+=z;continue;}
        if(k){z=protected_len(k,s,p,protect_rel);if(z){p+=z;continue;}}
        for(size_t i=0;i<n;i++)if(at(p,seps[i])){*width=strlen(seps[i]);return p;}
        p++;
    }return NULL;
}
bool lang_quote_boundary(const char *begin,const char *close,const char *after){
    if(close<=begin||!strchr(".?!",close[-1]))return false;
    const char *p=after;if(*p&&!isspace((unsigned char)*p))return false;
    while(isspace((unsigned char)*p))p++;
    if(!*p)return true;
    if(*p=='"'||!strncmp(p,"“",3))return true;
    if(!isupper((unsigned char)*p))return false;
    /* A capitalized proper-name attribution ("...", Alice said.)
       belongs with its quote. A following complete new clause does not. */
    const char *a=p;while(isalnum((unsigned char)*a)||*a=='-'||*a=='\'')a++;
    while(isspace((unsigned char)*a))a++;
    static const char *const reporting[]={"said","asked","replied","answered","whispered","shouted","exclaimed","added","remarked","responded"};
    for(size_t i=0;i<sizeof reporting/sizeof *reporting;i++)if(at(a,reporting[i])){
        const char *z=a+strlen(reporting[i]);while(isspace((unsigned char)*z))z++;
        if(*z==','||*z==':'){
            const char *next=z+1;while(isspace((unsigned char)*next))next++;
            /* A second pre-attributed quotation starts a new speech
               event after a completed preceding quoted sentence. */
            if(*next=='"'||!strncmp(next,"“",3))return true;
        }
        if(!*z||strchr(".,;!?",*z))return false;
    }
    return true;
}
static size_t lang_segments(const char *text,char **parts,size_t cap,bool notes){
    const char *p=text,*begin=text,*stack[16];size_t depth=0,n=0;
    while(*p){
        if(depth&&at(p,stack[depth-1])){
            const char *q=p;const char *closing=stack[--depth];p+=strlen(closing);
            if(!depth&&(!strcmp(closing,"\"")||!strcmp(closing,"”"))&&lang_quote_boundary(begin,q,p)){
                char *part=chat_slice(begin,(size_t)(p-begin));if(!part)goto fail;trim_inplace(part);
                if(*part){if(n==cap){free(part);goto fail;}parts[n++]=part;}else free(part);
                begin=p;
            }
            continue;
        }
        const char *close=NULL;size_t w=close_quote(p,&close);
        if(w){if(depth==16)goto fail;stack[depth++]=close;p+=w;continue;}
        size_t end=0;
        if(!depth){if(at(p,"。")||at(p,"！")||at(p,"？")||(notes&&at(p,"；")))end=3;
            else if(*p=='?'||*p=='!'||*p=='\n'||(notes&&*p==';')||(*p=='.'&&(!p[1]||isspace((unsigned char)p[1]))&&!lang_abbreviation_period(begin,p)))end=1;}
        if(!end){p++;continue;}
        p+=end;char *part=chat_slice(begin,(size_t)(p-begin));if(!part)goto fail;trim_inplace(part);
        if(*part){if(n==cap){free(part);goto fail;}parts[n++]=part;}else free(part);
        begin=p;
    }
    if(depth)goto fail;
    if(p>begin){char *part=chat_trim(begin);if(!part)goto fail;if(*part){if(n==cap){free(part);goto fail;}parts[n++]=part;}else free(part);}
    return n;
fail:
    for(size_t i=0;i<n;i++){free(parts[i]);parts[i]=NULL;}
    return 0;
}
size_t lang_sentences(const char *text,char **parts,size_t cap){return lang_segments(text,parts,cap,false);}
size_t lang_notes(const char *text,char **parts,size_t cap){return lang_segments(text,parts,cap,true);}
void sem_focus_free(SemFocus *f){for(size_t i=0;i<f->count;i++)free(f->subjects[i]);free(f->relation);*f=(SemFocus){0};}
void sem_focus_set(SemFocus *f,const char *const *s,size_t n,const char *r){
    SemFocus next={0};
    if(r&&!(next.relation=chat_dup(r)))return;
    for(size_t i=0;i<n&&next.count<SEM_MAX;i++){
        if(!s[i]||!*s[i])continue;
        bool seen=false;for(size_t j=0;j<next.count;j++)if(chat_equal(next.subjects[j],s[i]))seen=true;
        if(!seen){char *v=chat_dup(s[i]);if(!v){sem_focus_free(&next);return;}next.subjects[next.count++]=v;}
    }
    if(next.count){next.active_valid=next.count==1;sem_focus_free(f);*f=next;}else sem_focus_free(&next);
}
void sem_focus_select(SemFocus *f,const char *const *s,size_t n,const char *r){
    if(!n)return;
    size_t chosen=SEM_MAX;bool multiple=false;
    for(size_t i=0;i<n;i++){
        size_t j;for(j=0;j<f->count;j++)if(chat_equal(f->subjects[j],s[i]))break;
        if(j==f->count){sem_focus_set(f,s,n,r);return;}
        if(chosen==SEM_MAX)chosen=j;else if(chosen!=j)multiple=true;
    }
    f->active_valid=!multiple&&chosen<f->count;f->active=chosen;
    char *rel=chat_dup(r);if(!r||rel){free(f->relation);f->relation=rel;}
}
void sem_plan_free(SemPlan *p){
    for(size_t i=0;i<p->count;i++){free(p->frames[i].subject);free(p->frames[i].relation);free(p->frames[i].expected);}
    *p=(SemPlan){0};
}
static bool add(SemPlan *p,SemOperation op,const char *s,const char *r,const char *expected,bool negative){
    if(!s||!*s||!r||!*r||strlen(s)>CHAT_QUERY_MAX||strlen(r)>CHAT_QUERY_MAX||(expected&&strlen(expected)>CHAT_QUERY_MAX)){p->handled=true;p->ambiguous=true;return true;}
    for(size_t i=0;i<p->count;i++){SemFrame *f=&p->frames[i];if(f->op==op&&f->negative==negative&&chat_equal(f->subject,s)&&chat_equal(f->relation,r)&&((!expected&&!f->expected)||(expected&&f->expected&&chat_equal(expected,f->expected))))return true;}
    if(p->count==SEM_MAX){p->ambiguous=true;p->handled=true;return true;}
    SemFrame x={op,chat_dup(s),chat_dup(r),chat_dup(expected),negative};
    if(!x.subject||!x.relation||(expected&&!x.expected)){free(x.subject);free(x.relation);free(x.expected);return false;}
    p->frames[p->count++]=x;p->handled=true;return true;
}
static const char *const joins[]={"および","及び","ならびに","並びに","それぞれ"," and ","、",",","・","と"};
typedef struct {char *v[SEM_MAX];size_t n;bool invalid;} Words;
static void words_free(Words *w){for(size_t i=0;i<w->n;i++)free(w->v[i]);*w=(Words){0};}
static bool word_add(Words *w,const char *s){
    if(!s||!*s||w->n==SEM_MAX)return false;
    char *x=chat_dup(s);if(!x)return false;w->v[w->n++]=x;return true;
}
static bool words_split(const Knowledge *k,const char *s,Words *w,bool relations){
    while(*s){
        size_t z=0;const char *e=separator(k,s,joins,sizeof(joins)/sizeof(*joins),relations,&z);
        char *x=e?chat_slice(s,(size_t)(e-s)):chat_dup(s);if(!x)return false;trim_inplace(x);
        if(!*x||w->n==SEM_MAX){free(x);w->invalid=true;return true;}
        const char *v=kb_alias(k,relations?"relation":"entity",x);
        if(!word_add(w,v)){free(x);return false;}free(x);
        if(!e)break;
        s=e+z;
    }if(!w->n)w->invalid=true;return true;
}
static bool known_entity(const Knowledge *k,const char *s){
    for(size_t i=0;i<k->alias_count;i++)if(!strncmp(k->aliases[i].kind,"entity",6)&&chat_equal(k->aliases[i].alias,s))return true;
    for(size_t i=0;i<k->count;i++)if(chat_equal(k->facts[i].subject,s))return true;
    return false;
}
static bool known_rel(const Knowledge *k,const char *s){
    for(size_t i=0;i<k->alias_count;i++)if(!strncmp(k->aliases[i].kind,"relation",8)&&(chat_equal(k->aliases[i].alias,s)||chat_equal(k->aliases[i].canonical,s)))return true;
    for(size_t i=0;i<k->count;i++)if(chat_equal(k->facts[i].relation,s))return true;
    return false;
}
static bool ref_words(const SemFocus *f,const char *raw,Words *w,bool *amb){
    static const char *sing[]={"それ","その","これ","この","it","its","that","this","同じ対象"};
    static const char *plural[]={"それら","それぞれ","両方","両者","双方","both","them","their"};
    int idx=-1;bool all=false,ordinal=false,ref=false;
    if(chat_equal(raw,"前者")||chat_equal(raw,"the former")||chat_equal(raw,"former")){idx=0;ordinal=true;ref=true;}
    else if(chat_equal(raw,"後者")||chat_equal(raw,"the latter")||chat_equal(raw,"latter")){idx=1;ordinal=true;ref=true;}
    for(size_t i=0;i<sizeof(sing)/sizeof(*sing);i++)if(chat_equal(raw,sing[i])){idx=f->active_valid?(int)f->active:0;ref=true;}
    for(size_t i=0;i<sizeof(plural)/sizeof(*plural);i++)if(chat_equal(raw,plural[i])){all=true;ref=true;}
    if(!ref)return false;
    if(!f->count||(ordinal&&f->count!=2)||(!ordinal&&!all&&!f->active_valid&&f->count!=1)){
        *amb=true;return true;
    }
    if(all){for(size_t i=0;i<f->count;i++)if(!word_add(w,f->subjects[i]))*amb=true;}
    else if(idx<0||(size_t)idx>=f->count||!word_add(w,f->subjects[idx]))*amb=true;
    return true;
}
static bool subject_words(const Knowledge *k,const SemFocus *focus,const char *text,Words *w,SemPlan *p){
    char *raw=chat_trim(text);if(!raw)return false;
    if(at(raw,"the ")){memmove(raw,raw+4,strlen(raw+4)+1);trim_inplace(raw);}
    if(ref_words(focus,raw,w,&p->ambiguous)){p->contextual=true;free(raw);return true;}
    bool ok=words_split(k,raw,w,false);free(raw);return ok;
}
static bool cross(SemPlan *p,const Words *subjects,const Words *relations,const char *expected,bool neg){
    if(subjects->invalid||relations->invalid||!subjects->n||!relations->n){p->ambiguous=true;p->handled=true;return true;}
    for(size_t i=0;i<subjects->n;i++)for(size_t j=0;j<relations->n;j++)
        if(!add(p,expected?SEM_VERIFY:SEM_LOOKUP,subjects->v[i],relations->v[j],expected,neg))return false;
    return true;
}
static void clean_end(char *s){
    trim_inplace(s);
    bool changed=true;while(changed){changed=false;const char *punct[]={"？","?","。","！","!","."};
        for(size_t i=0;i<6;i++)if(strip_suffix(s,punct[i])){changed=true;trim_inplace(s);}}
}
static void strip_style(char *s,SemPlan *p){
    typedef struct {const char *phrase;SemStyle style;} Style;
    static const Style options[]={{"表で答えて",SEM_TABLE},{"表にして",SEM_TABLE},{"表形式で",SEM_TABLE},{" in a table",SEM_TABLE},{" as a table",SEM_TABLE},{"箇条書きで答えて",SEM_BULLETS},{"箇条書きで",SEM_BULLETS},{" in bullet points",SEM_BULLETS},{"簡潔に答えて",SEM_BRIEF},{"簡潔に",SEM_BRIEF},{"短く",SEM_BRIEF},{" briefly",SEM_BRIEF}};
    clean_end(s);
    for(size_t i=0;i<sizeof(options)/sizeof(*options);i++){
        if(strip_suffix(s,options[i].phrase)){p->style=options[i].style;clean_end(s);if(strip_suffix(s,"、")||strip_suffix(s,","))trim_inplace(s);return;}
        if(at(s,options[i].phrase)&&options[i].phrase[0]!=' '){p->style=options[i].style;memmove(s,s+strlen(options[i].phrase),strlen(s+strlen(options[i].phrase))+1);trim_inplace(s);return;}
    }
}
static bool strip_request(char *s,const char *const *suffix,size_t n){for(size_t i=0;i<n;i++)if(strip_suffix(s,suffix[i])){trim_inplace(s);return true;}return false;}
static const char *possessive(const Knowledge *k,const char *s,size_t *w){
    static const char *const sep[]={"についての","について","の"};return separator(k,s,sep,3,false,w);
}
static bool lexical_topic(const Knowledge*k,const char*s){
    if(!k->lexicon||!*s||strlen(s)>160||strpbrk(s,"\r\n:;?!\""))return false;
    unsigned lang=chat_is_english(s)?LEX_EN:LEX_JA;LexSenses a;
    return (lexicon_nominal_senses(k->lexicon,s,lang,&a)&&a.n)||(lexicon_senses(k->lexicon,s,lang,LEX_ANY,&a)&&a.n);
}
static bool ja_body(const Knowledge *k,const SemFocus *focus,char *s,SemPlan *p,unsigned depth){
    if(depth>SEM_MAX){p->ambiguous=true;p->handled=true;return true;}
    clean_end(s);
    /* Reverse lookup binds the value and optional class; does not assume
       a unique result or that the knowledge store is exhaustive. */
    size_t w=0;const char *const ga[]={"が"};const char *g=separator(k,s,ga,1,true,&w);
    if(g){
        char *r=chat_slice(s,(size_t)(g-s));if(!r)return false;trim_inplace(r);
        if(known_rel(k,r)){
            const char *v=g+w;size_t z=0;const char *no=possessive(k,v,&z);
            if(no){
                char *val=chat_slice(v,(size_t)(no-v)),*cls=chat_dup(no+z);
                if(!val||!cls){free(r);free(val);free(cls);return false;}
                clean_end(cls);const char *const tail[]={"は何ですか","は何","はどこですか","はどこ","はどれですか","はどれ","は","を教えてください","を教えて"};
                strip_request(cls,tail,9);trim_inplace(val);
                bool ok=add(p,SEM_REVERSE,kb_alias(k,"entity",cls),kb_alias(k,"relation",r),val,false);free(r);free(val);free(cls);return ok;
            }
        }free(r);
    }
    /* Independently bound noun phrases, e.g. AのRとBのS. */
    const char *j=separator(k,s,joins,sizeof(joins)/sizeof(*joins),true,&w);
    while(j){
        char *a=chat_slice(s,(size_t)(j-s)),*b=chat_dup(j+w);if(!a||!b){free(a);free(b);return false;}
        size_t z=0,t=0;const char *l=possessive(k,a,&z),*rr=possessive(k,b,&t);
        if(l&&rr&&*(l+z)&&*(rr+t)){
            bool ok=ja_body(k,focus,a,p,depth+1)&&ja_body(k,focus,b,p,depth+1);free(a);free(b);return ok;
        }free(a);free(b);
        const char *base=j+w;j=separator(k,base,joins,sizeof(joins)/sizeof(*joins),true,&w);
    }
    /* Separate question/imperative ending from semantic slots. */
    static const char *const request[]={"を説明してください","について教えてください","を教えてください","とは何ですか","は何ですか","はどこですか","はいつですか","とは何","って何","について教えて","について説明して","を説明して","を教えて","を知りたい","は何","はどこ","はいつ","とは","について","は"};
    bool lexical_form=ends(s,"とは何ですか")||ends(s,"とは何")||ends(s,"って何")||ends(s,"とは")||ends(s,"について教えて")||ends(s,"について教えてください")||ends(s,"について説明して");
    bool elliptical=ends(s,"は")&&!ends(s,"とは");
    bool ask=strip_request(s,request,sizeof(request)/sizeof(*request));
    trim_inplace(s);
    size_t z=0;const char *no=possessive(k,s,&z);
    Words subjects={0},rels={0};bool ok=true;char *left=NULL,*right=NULL,*expected=NULL;bool neg=false;
    if(no&&no!=s&&!(at(s,"その")||at(s,"この"))){
        left=chat_slice(s,(size_t)(no-s));right=chat_dup(no+z);
    }else{
        /* Demonstratives directly modify a noun in Japanese. */
        static const char *refs[]={"それらの","それら","その","この","両方の","両者の","前者の","後者の"};
        for(size_t i=0;i<sizeof(refs)/sizeof(*refs);i++)if(at(s,refs[i])&&s[strlen(refs[i])]){
            left=chat_dup(i<2?"それら":i==2?"その":i==3?"この":i==4?"両方":i==5?"両者":i==6?"前者":"後者");
            right=chat_dup(s+strlen(refs[i]));break;
        }
    }
    if(left&&right){
        trim_inplace(left);trim_inplace(right);
        if(!ask){
            size_t hz=0;const char *const wa[]={"は"};const char *h=separator(k,right,wa,1,true,&hz);
            if(h&&h!=right&&h[hz]){
                expected=chat_dup(h+hz);right[h-right]=0;
                if(!expected){ok=false;goto done;}
                const char *const negatives[]={"ではないですか","ではありませんか","ではないか","じゃないですか","ではない","じゃない"};
                neg=strip_request(expected,negatives,6);
                const char *const copula[]={"でしょうか","ですか","なのか","です","であるか","である","か"};
                if(!neg)strip_request(expected,copula,7);
                trim_inplace(expected);if(!*expected){free(expected);expected=NULL;}
                else if(chat_contains(expected,"どこ")||chat_contains(expected,"いつ")||chat_contains(expected,"何")||chat_contains(expected,"どれ")||chat_contains(expected,"なぜ")||chat_contains(expected,"どう")||chat_contains(expected,"予定")||chat_contains(expected,"将来")){
                    p->ambiguous=true;p->handled=true;goto done;
                }
            }
        }
        ok=subject_words(k,focus,left,&subjects,p)&&words_split(k,right,&rels,true);
        if(ok){p->handled=true;if(!p->ambiguous)ok=cross(p,&subjects,&rels,expected,neg);}
    }else if(known_rel(k,s)&&!known_entity(k,s)){
        p->handled=true;
        p->contextual=true;if(!focus->active_valid)p->ambiguous=true;
        else ok=add(p,SEM_LOOKUP,focus->subjects[focus->active],kb_alias(k,"relation",s),NULL,false);
    }else{
        bool ref=ref_words(focus,s,&subjects,&p->ambiguous);
        if(ref){
            p->contextual=true;p->handled=true;
            if(!p->ambiguous)for(size_t i=0;i<subjects.n&&ok;i++)ok=add(p,SEM_LOOKUP,subjects.v[i],focus->relation?focus->relation:"定義",NULL,false);
        }else if(ask||known_entity(k,s)){
            /* A bare known topic plus は inherits the preceding property.
               Explicit definitions never inherit another relation. */
            if((known_entity(k,s)||(lexical_form&&lexical_topic(k,s)))&&*s){
                ok=add(p,SEM_LOOKUP,kb_alias(k,"entity",s),elliptical&&focus->relation?focus->relation:"定義",NULL,false);
            }
        }
    }
done:
    words_free(&subjects);words_free(&rels);free(left);free(right);free(expected);return ok;
}
static bool en_body(const Knowledge *k,const SemFocus *focus,char *s,SemPlan *p,unsigned depth){
    if(depth>SEM_MAX){p->ambiguous=true;p->handled=true;return true;}
    clean_end(s);trim_inplace(s);
    static const char *const prefix[]={"what are ","what is ","what's ","what’s ","tell me ","explain ","give me ","show me ","list ","and ","what about "};
    bool lexical_form=at(s,"what is ")||at(s,"what are ")||at(s,"what's ")||at(s,"what’s ")||at(s,"explain ")||at(s,"define ")||at(s,"tell me about ");
    bool verify=at(s,"is ")||at(s,"are ");
    if(verify){size_t n=at(s,"is ")?3:4;memmove(s,s+n,strlen(s+n)+1);}
    else for(size_t i=0;i<sizeof(prefix)/sizeof(*prefix);i++)if(at(s,prefix[i])){size_t n=strlen(prefix[i]);memmove(s,s+n,strlen(s+n)+1);break;}
    /* Which CLASS has VALUE as its RELATION? */
    if(at(s,"which ")){
        const char *has=find_ci(s+6," has "),*as=has?find_ci(has+5," as its "):NULL;
        if(has&&as){
            char *cl=chat_slice(s+6,(size_t)(has-(s+6))),*val=chat_slice(has+5,(size_t)(as-(has+5)));
            char *rel=chat_trim(as+8);
            if(!cl||!val||!rel){free(cl);free(val);free(rel);return false;}
            trim_inplace(cl);trim_inplace(val);
            bool ok=add(p,SEM_REVERSE,kb_alias(k,"entity",cl),kb_alias(k,"relation",rel),val,false);free(cl);free(val);free(rel);return ok;
        }
    }
    if(at(s,"the "))memmove(s,s+4,strlen(s+4)+1);
    /* When the article precedes an existing canonical entity, it is
       syntax rather than part of the entity name. Do not demote the
       established fact to a dictionary-only observation. */
    if(lexical_form&&!verify){
        size_t width=at(s,"a ")?2u:at(s,"an ")?3u:0u;
        if(width&&known_entity(k,s+width))memmove(s,s+width,strlen(s+width)+1);
    }
    const char *const ofs[]={" of "};size_t w=0;const char *of=separator(k,s,ofs,1,true,&w);
    Words subs={0},rels={0};char *a=NULL,*b=NULL,*expected=NULL;bool ok=true,negative=false;
    if(of){
        a=chat_slice(s,(size_t)(of-s));b=chat_dup(of+w);
        if(!a||!b){ok=false;goto done;}
        /* Split another R of S phrase after the first one, without losing
           the subject/property pairing. */
        const char *const conj[]={" and the "," and ",", "};size_t zw=0;const char *z=separator(k,b,conj,3,true,&zw);
        if(z){size_t t=0;if(separator(k,z+zw,ofs,1,true,&t)){
            char *tail=chat_dup(z+zw);b[z-b]=0;
            if(!tail){ok=false;goto done;}
            ChatBuf first={0};cb_fmt(&first,"%s of %s",a,b);char *head=cb_take(&first);
            ok=head&&en_body(k,focus,head,p,depth+1)&&en_body(k,focus,tail,p,depth+1);free(tail);free(head);goto done;
        }}
        if(verify){
            const char *subject=b;if(at(subject,"the "))subject+=4;
            size_t n=protected_len(k,subject,subject,false);
            if(n&&subject[n]==' '){expected=chat_trim(subject+n);b[subject-b+n]=0;}
        }
    }else{
        const char *poss=find_ci(s,"'s ");size_t pw=3;
        if(!poss){poss=strstr(s,"’s ");pw=strlen("’s ");}
        if(poss){b=chat_slice(s,(size_t)(poss-s));a=chat_dup(poss+pw);}
        else if(at(s,"its ")||at(s,"their ")){bool plural=at(s,"their ");b=chat_dup(plural?"their":"its");a=chat_dup(s+(plural?6:4));}
        if(verify&&b&&a){
            size_t n=protected_len(k,a,a,true);if(n&&a[n]==' '){expected=chat_trim(a+n);a[n]=0;}
        }
    }
    if(a&&b){
        if(verify&&!expected){p->ambiguous=true;p->handled=true;goto done;}
        if(expected&&at(expected,"not ")){negative=true;memmove(expected,expected+4,strlen(expected+4)+1);}
        trim_inplace(a);trim_inplace(b);
        ok=subject_words(k,focus,b,&subs,p)&&words_split(k,a,&rels,true);
        if(ok){p->handled=true;if(!p->ambiguous)ok=cross(p,&subs,&rels,expected,negative);}
    }else if(known_rel(k,s)&&!known_entity(k,s)){
        p->contextual=true;p->handled=true;if(!focus->active_valid)p->ambiguous=true;else ok=add(p,SEM_LOOKUP,focus->subjects[focus->active],kb_alias(k,"relation",s),NULL,false);
    }else if(known_entity(k,s)||(!verify&&lexical_form&&lexical_topic(k,s))){
        ok=add(p,SEM_LOOKUP,kb_alias(k,"entity",s),"定義",NULL,false);
    }else if(ref_words(focus,s,&subs,&p->ambiguous)){
        p->contextual=true;p->handled=true;if(!p->ambiguous)for(size_t i=0;i<subs.n&&ok;i++)ok=add(p,SEM_LOOKUP,subs.v[i],focus->relation?focus->relation:"定義",NULL,false);
    }
done:
    words_free(&subs);words_free(&rels);free(a);free(b);free(expected);return ok;
}
bool sem_parse(const Knowledge *k,const char *input,const SemFocus *focus,SemPlan *p){
    *p=(SemPlan){0};p->english=chat_is_english(input);char *s=chat_trim(input);if(!s)return false;
    strip_style(s,p);
    char *parts[SEM_MAX]={0};size_t n=lang_sentences(s,parts,SEM_MAX);
    bool ok=true;
    if(n==0){p->handled=true;p->ambiguous=true;}
    else if(n>1){
        for(size_t i=0;i<n&&ok;i++){
            size_t before=p->count;
            ok=p->english?en_body(k,focus,parts[i],p,0):ja_body(k,focus,parts[i],p,0);
            if(p->count==before)p->ambiguous=true;
        }
        if(p->count)p->handled=true;
    }else ok=p->english?en_body(k,focus,s,p,0):ja_body(k,focus,s,p,0);
    for(size_t i=0;i<n;i++)free(parts[i]);
    free(s);
    if(!ok){sem_plan_free(p);return false;}
    return true;
}

/* Reverse retrieval returns only explicitly matching records, with scope
 * recorded. Non-matches and missing facts are never proof of absence. */
bool sem_reverse(const Knowledge *k,const SemFrame *f,bool en,Evidence *e){
    ChatBuf names={0},doc={0};char *seen[SEM_MAX*4]={0};size_t count=0;bool ok=true;
    for(size_t i=0;i<k->count&&ok;i++){
        const Fact *x=&k->facts[i];if(!chat_equal(x->relation,f->relation)&&!kb_english_relation(f->relation,x->relation))continue;
        if(!chat_equal(kb_alias(k,"entity",x->value),kb_alias(k,"entity",f->expected)))continue;
        bool duplicate=false;for(size_t j=0;j<count;j++)if(chat_equal(seen[j],x->subject))duplicate=true;
        if(duplicate)continue;
        /* A competing value in the same semantic coordinate cannot be
         * promoted to a confirmed match. */
        bool conflict=false;
        for(size_t j=0;j<k->count;j++){const Fact *y=&k->facts[j];
            if(chat_equal(x->subject,y->subject)&&chat_equal(x->relation,y->relation)&&!chat_equal(x->value,y->value))conflict=true;}
        if(conflict)continue;
        Evidence proof={0};
        bool any=chat_equal(f->subject,"*")||chat_equal(f->subject,"もの")||chat_equal(f->subject,"thing")||chat_equal(f->subject,"もの・対象");
        if(!any&&!chat_equal(x->subject,f->subject)){ok=kb_is_a(k,x->subject,f->subject,&proof);if(!ok||!proof.n){evidence_free(&proof);continue;}}
        if(count==SEM_MAX*4){ok=false;evidence_free(&proof);break;}
        seen[count]=chat_dup(x->subject);if(!seen[count]){ok=false;evidence_free(&proof);break;}
        if(count)cb_add(&names,en?", ":"、");
        cb_add(&names,kb_label(k,"entity",x->subject,en));cb_fmt(&doc,"%s [%s]\n",x->document,x->origin);
        if(proof.n)cb_fmt(&doc,"%s\n",proof.e[0].document);
        count++;evidence_free(&proof);
    }
    if(ok&&count){char *v=cb_take(&names),*d=cb_take(&doc);ok=v&&d&&strlen(d)<=CHAT_TEXT_MAX&&evidence_add(e,v,"内蔵知識の条件一致検索（非網羅）",d,"semantic-v1");free(v);free(d);}
    else{free(names.s);free(doc.s);}
    for(size_t i=0;i<count;i++)free(seen[i]);
    return ok;
}
