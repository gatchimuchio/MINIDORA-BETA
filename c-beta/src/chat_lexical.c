/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
typedef struct {const char *stem;unsigned flags;} LexStem;
#include "chat_lexical_data.h"
static bool ends(const char *s,const char *tail){size_t n=strlen(s),m=strlen(tail);return n>=m&&!strcmp(s+n-m,tail);}
static bool vowel(char c){return strchr("aeiou",c)!=NULL;}
static unsigned direct_flags(const char *s){
    size_t a=0,z=sizeof(lex_stems)/sizeof(*lex_stems);
    while(a<z){size_t m=a+(z-a)/2;int cmp=strcmp(s,lex_stems[m].stem);if(cmp<0)z=m;else if(cmp>0)a=m+1;else return lex_stems[m].flags;}
    return 0;
}
static bool doubled(const char *s){
    size_t a=0,z=sizeof(lex_doubled)/sizeof(*lex_doubled);
    while(a<z){size_t m=a+(z-a)/2;int cmp=strcmp(s,lex_doubled[m]);if(cmp<0)z=m;else if(cmp>0)a=m+1;else return true;}return false;
}
static unsigned stem_flags(const char *s){
    unsigned flags=direct_flags(s);
    const char *const prefixes[]={"re","un","de","mis","over","under","pre","dis"};
    for(size_t i=0;i<sizeof(prefixes)/sizeof(*prefixes);i++){size_t n=strlen(prefixes[i]);if(!strncmp(s,prefixes[i],n)&&strlen(s)>n+2)flags|=direct_flags(s+n);}
    return flags;
}
typedef struct {const char *base,*past,*part,*ing;} Irregular;
/* General English conjugation primitives. The alternative spelling is
 * retained as a distinct form only when it is grammatically licensed. */
static const Irregular irregular[]={
 {"be","was","been","being"},{"be","were","been","being"},{"become","became","become","becoming"},
 {"begin","began","begun","beginning"},{"bend","bent","bent",NULL},{"bet","bet","bet",NULL},
 {"bind","bound","bound",NULL},{"bite","bit","bitten","biting"},{"bleed","bled","bled",NULL},
 {"blow","blew","blown",NULL},{"break","broke","broken",NULL},{"breed","bred","bred",NULL},
 {"bring","brought","brought",NULL},{"build","built","built",NULL},{"burn","burnt","burnt",NULL},
 {"burst","burst","burst",NULL},{"buy","bought","bought",NULL},{"catch","caught","caught",NULL},
 {"choose","chose","chosen","choosing"},{"cling","clung","clung",NULL},{"come","came","come","coming"},
 {"cost","cost","cost",NULL},{"creep","crept","crept",NULL},{"cut","cut","cut","cutting"},
 {"deal","dealt","dealt",NULL},{"dig","dug","dug","digging"},{"do","did","done","doing"},
 {"draw","drew","drawn",NULL},{"dream","dreamt","dreamt",NULL},{"drink","drank","drunk",NULL},
 {"drive","drove","driven","driving"},{"eat","ate","eaten",NULL},{"fall","fell","fallen",NULL},
 {"feed","fed","fed",NULL},{"feel","felt","felt",NULL},{"fight","fought","fought",NULL},
 {"find","found","found",NULL},{"fit","fit","fit","fitting"},{"flee","fled","fled",NULL},
 {"fly","flew","flown",NULL},{"forbid","forbade","forbidden",NULL},{"forget","forgot","forgotten","forgetting"},
 {"forgive","forgave","forgiven","forgiving"},{"freeze","froze","frozen","freezing"},
 {"get","got","gotten","getting"},{"get","got","got","getting"},{"give","gave","given","giving"},
 {"go","went","gone","going"},{"grow","grew","grown",NULL},{"hang","hung","hung",NULL},
 {"have","had","had","having"},{"hear","heard","heard",NULL},{"hide","hid","hidden","hiding"},
 {"hit","hit","hit","hitting"},{"hold","held","held",NULL},{"hurt","hurt","hurt",NULL},
 {"keep","kept","kept",NULL},{"kneel","knelt","knelt",NULL},{"know","knew","known",NULL},
 {"lay","laid","laid",NULL},{"lead","led","led",NULL},{"lean","leant","leant",NULL},
 {"leap","leapt","leapt",NULL},{"learn","learnt","learnt",NULL},{"leave","left","left","leaving"},
 {"lend","lent","lent",NULL},{"let","let","let","letting"},{"lie","lay","lain","lying"},
 {"light","lit","lit",NULL},{"lose","lost","lost","losing"},{"make","made","made","making"},
 {"mean","meant","meant",NULL},{"meet","met","met",NULL},{"mistake","mistook","mistaken","mistaking"},
 {"mow","mowed","mown",NULL},{"overcome","overcame","overcome",NULL},{"pay","paid","paid",NULL},
 {"plead","pled","pled",NULL},{"prove","proved","proven","proving"},{"put","put","put","putting"},
 {"quit","quit","quit","quitting"},{"read","read","read",NULL},{"ride","rode","ridden","riding"},
 {"ring","rang","rung",NULL},{"rise","rose","risen","rising"},{"run","ran","run","running"},
 {"say","said","said",NULL},{"see","saw","seen","seeing"},{"seek","sought","sought",NULL},
 {"sell","sold","sold",NULL},{"send","sent","sent",NULL},{"set","set","set","setting"},
 {"shake","shook","shaken","shaking"},{"shed","shed","shed","shedding"},{"shine","shone","shone","shining"},
 {"shoot","shot","shot",NULL},{"show","showed","shown",NULL},{"shrink","shrank","shrunk",NULL},
 {"shut","shut","shut","shutting"},{"sing","sang","sung",NULL},{"sink","sank","sunk",NULL},
 {"sit","sat","sat","sitting"},{"slay","slew","slain",NULL},{"sleep","slept","slept",NULL},
 {"slide","slid","slid","sliding"},{"smell","smelt","smelt",NULL},{"sow","sowed","sown",NULL},
 {"speak","spoke","spoken",NULL},{"speed","sped","sped",NULL},{"spell","spelt","spelt",NULL},
 {"spend","spent","spent",NULL},{"spill","spilt","spilt",NULL},{"spin","spun","spun","spinning"},
 {"spit","spat","spat","spitting"},{"split","split","split","splitting"},{"spread","spread","spread",NULL},
 {"spring","sprang","sprung",NULL},{"stand","stood","stood",NULL},{"steal","stole","stolen",NULL},
 {"stick","stuck","stuck",NULL},{"sting","stung","stung",NULL},{"stink","stank","stunk",NULL},
 {"strike","struck","struck","striking"},{"strive","strove","striven","striving"},
 {"swear","swore","sworn",NULL},{"sweep","swept","swept",NULL},{"swim","swam","swum","swimming"},
 {"swing","swung","swung",NULL},{"take","took","taken","taking"},{"teach","taught","taught",NULL},
 {"tear","tore","torn",NULL},{"tell","told","told",NULL},{"think","thought","thought",NULL},
 {"throw","threw","thrown",NULL},{"thrust","thrust","thrust",NULL},{"tread","trod","trodden",NULL},
 {"understand","understood","understood",NULL},{"upset","upset","upset","upsetting"},
 {"wake","woke","woken","waking"},{"wear","wore","worn",NULL},{"weave","wove","woven","weaving"},
 {"weep","wept","wept",NULL},{"win","won","won","winning"},{"wind","wound","wound",NULL},
 {"withdraw","withdrew","withdrawn",NULL},{"withstand","withstood","withstood",NULL},
 {"wring","wrung","wrung",NULL},{"write","wrote","written","writing"}
};
static bool irregular_base(const char *s){for(size_t i=0;i<sizeof(irregular)/sizeof(*irregular);i++)if(!strcmp(s,irregular[i].base))return true;return false;}
static bool known_base(const Knowledge *k,const char *s){
    if(stem_flags(s)||irregular_base(s)||doubled(s))return true;
    for(size_t i=0;i<k->alias_count;i++)if(!strcmp(k->aliases[i].kind,"verb-en")&&chat_equal(k->aliases[i].alias,s))return true;
    return false;
}
static void candidate(LexVerbs *v,const char *lemma,unsigned form,bool known){
    if(!*lemma||strlen(lemma)>=sizeof(v->candidates[0].lemma))return;
    for(size_t i=0;i<v->count;i++)if(!strcmp(v->candidates[i].lemma,lemma)){v->candidates[i].forms|=form;v->candidates[i].known|=known;return;}
    if(v->count==sizeof(v->candidates)/sizeof(*v->candidates)){v->limited=true;return;}
    LexVerb *r=&v->candidates[v->count++];strcpy(r->lemma,lemma);r->forms=form;r->known=known;
}
static void regular(const Knowledge *k,LexVerbs *v,const char *lemma,unsigned form){
    unsigned flags=stem_flags(lemma);
    if(doubled(lemma)&&(form&(LX_PAST|LX_PART|LX_ING|LX_THIRD))){candidate(v,lemma,form,true);return;}
    if((form&(LX_PAST|LX_PART))&&(flags&1u))candidate(v,lemma,form,true);
    else if((form&LX_ING)&&(flags&2u))candidate(v,lemma,form,true);
    else if((form&LX_THIRD)&&((flags&4u)||known_base(k,lemma)))candidate(v,lemma,form,true);
    /* Irregular base forms often carry no -ing or -s flags. Suppletive
       past is never guessed from the spelling of such a base. */
    else if((form&LX_ING)&&irregular_base(lemma))candidate(v,lemma,form,true);
    else if((form&(LX_PAST|LX_PART))&&known_base(k,lemma)&&!irregular_base(lemma))candidate(v,lemma,form,true);
}
static void reverse_suffix(const Knowledge *k,LexVerbs *v,const char *s,size_t strip,unsigned form){
    size_t n=strlen(s);if(n<=strip+1)return;char b[80];size_t m=n-strip;
    memcpy(b,s,m);b[m]=0;if(!doubled(b))regular(k,v,b,form);
    if(m+1<sizeof(b)){b[m]='e';b[m+1]=0;if(!doubled(b))regular(k,v,b,form);b[m]=0;}
    if(m>=3&&b[m-1]==b[m-2]&&!vowel(b[m-1])&&vowel(b[m-3])){b[m-1]=0;regular(k,v,b,form);}
}
/* The spelling-derived table is not a complete verb dictionary.
 * A missing table entry must not erase an observed lexical verb.
 * Admit a productive surface analysis only when its lemma is attested
 * as a verb by the existing independent lexical inventory, and all
 * applicable reverse spelling rules are retained as alternatives. */
static bool dictionary_verb(const Knowledge*k,const char*lemma){
    LexSenses senses={0};
    return k->lexicon&&lexicon_senses(k->lexicon,lemma,LEX_EN,LEX_VERB,&senses)&&senses.n&&!senses.limited;
}
static void dictionary_regular(const Knowledge*k,LexVerbs*v,const char*lemma,unsigned form){
    if(!*lemma||strlen(lemma)>=80||known_base(k,lemma)||irregular_base(lemma)||!dictionary_verb(k,lemma))return;
    candidate(v,lemma,form,true);
}
static void dictionary_reverse(const Knowledge*k,LexVerbs*v,const char*s,size_t strip,unsigned form){
    size_t n=strlen(s);if(n<=strip+1)return;
    char b[80];size_t m=n-strip;memcpy(b,s,m);b[m]=0;
    /* A terminal e uses -d/-ing after dropping e. A regular
       consonant-final stem keeps its spelling; doubled consonants
       remain a separately observed possibility. */
    if(!doubled(b)&&b[m-1]!='e')dictionary_regular(k,v,b,form);
    if(m+1<sizeof b){b[m]='e';b[m+1]=0;dictionary_regular(k,v,b,form);b[m]=0;}
    if(m>=3&&b[m-1]==b[m-2]&&!vowel(b[m-1])&&vowel(b[m-3])){b[m-1]=0;dictionary_regular(k,v,b,form);}
}
static void dictionary_morphology(const Knowledge*k,LexVerbs*v,const char*s){
    unsigned observed=0;for(size_t j=0;j<v->count;j++)if(v->candidates[j].known)observed|=v->candidates[j].forms;
    size_t n=strlen(s);char b[80];
    if(!(observed&LX_BASE)&&dictionary_verb(k,s))candidate(v,s,LX_BASE,true);
    if(!(observed&(LX_PAST|LX_PART))){
        if(ends(s,"ied")&&n>3){memcpy(b,s,n-3);b[n-3]='y';b[n-2]=0;dictionary_regular(k,v,b,LX_PAST|LX_PART);}
        else if(ends(s,"ed"))dictionary_reverse(k,v,s,2,LX_PAST|LX_PART);
    }
    if(!(observed&LX_ING)&&ends(s,"ing")){
        dictionary_reverse(k,v,s,3,LX_ING);
        if(ends(s,"ying")&&n>4){memcpy(b,s,n-4);strcpy(b+n-4,"ie");dictionary_regular(k,v,b,LX_ING);}
    }
    if(!(observed&LX_THIRD)){
        if(ends(s,"ies")&&n>3){memcpy(b,s,n-3);b[n-3]='y';b[n-2]=0;dictionary_regular(k,v,b,LX_THIRD);}
        if(ends(s,"s")&&n>2){memcpy(b,s,n-1);b[n-1]=0;dictionary_regular(k,v,b,LX_THIRD);}
        if(ends(s,"es")&&n>3){memcpy(b,s,n-2);b[n-2]=0;if(ends(b,"s")||ends(b,"sh")||ends(b,"ch")||ends(b,"x")||ends(b,"z")||ends(b,"o"))dictionary_regular(k,v,b,LX_THIRD);}
    }
}
bool lexical_verbs(const Knowledge *k,const char *surface,LexVerbs *out){
    *out=(LexVerbs){0};size_t n=strlen(surface);if(!n||n>=80)return true;
    char s[80];for(size_t i=0;i<n;i++){unsigned char c=(unsigned char)surface[i];if(!isalpha(c)||c>=128)return true;s[i]=(char)tolower(c);}s[n]=0;
    if(known_base(k,s))candidate(out,s,LX_BASE,true);
    /* A vocabulary canonical identifier denotes a concept, not an
       inflectional lemma: give/gave may both denote transfer. Never
       introduce the concept identifier as a competing surface verb. */
    for(size_t i=0;i<sizeof(irregular)/sizeof(*irregular);i++){
        const Irregular *r=&irregular[i];if(!strcmp(s,r->base))candidate(out,r->base,LX_BASE,true);
        if(!strcmp(s,r->past))candidate(out,r->base,LX_PAST,true);
        if(!strcmp(s,r->part))candidate(out,r->base,LX_PART,true);
        if(r->ing&&!strcmp(s,r->ing))candidate(out,r->base,LX_ING,true);
    }
    if(!strcmp(s,"is")||!strcmp(s,"am")||!strcmp(s,"are"))candidate(out,"be",LX_THIRD,true);
    if(!strcmp(s,"has"))candidate(out,"have",LX_THIRD,true);
    if(!strcmp(s,"does"))candidate(out,"do",LX_THIRD,true);
    if(ends(s,"ied")&&n>3){
        char b[80];memcpy(b,s,n-3);b[n-3]='y';b[n-2]=0;regular(k,out,b,LX_PAST|LX_PART);
        /* -ied also comes from a stem ending in -ie plus d:
           died/tied and tried/cried are distinct orthographies. */
        memcpy(b,s,n-1);b[n-1]=0;regular(k,out,b,LX_PAST|LX_PART);
    }
    else if(ends(s,"ed"))reverse_suffix(k,out,s,2,LX_PAST|LX_PART);
    if(ends(s,"ing")){reverse_suffix(k,out,s,3,LX_ING);if(ends(s,"ying")&&n>4){char b[80];memcpy(b,s,n-4);strcpy(b+n-4,"ie");if(known_base(k,b))candidate(out,b,LX_ING,true);else regular(k,out,b,LX_ING);}}
    if(ends(s,"ies")&&n>3){char b[80];memcpy(b,s,n-3);b[n-3]='y';b[n-2]=0;regular(k,out,b,LX_THIRD);}
    if(ends(s,"s")&&n>2){char b[80];memcpy(b,s,n-1);b[n-1]=0;regular(k,out,b,LX_THIRD);}
    if(ends(s,"es")&&n>3){char b[80];memcpy(b,s,n-2);b[n-2]=0;if(ends(b,"s")||ends(b,"sh")||ends(b,"ch")||ends(b,"x")||ends(b,"z")||ends(b,"o"))regular(k,out,b,LX_THIRD);}
    /* Explicit past aliases can extend morphology when there is no
       licensed past surface analysis. Resolve the associated base
       spelling, not its semantic identifier; ambiguity stays visible. */
    bool past=false;for(size_t i=0;i<out->count;i++)if(out->candidates[i].forms&LX_PAST)past=true;
    if(!past)for(size_t i=0;i<k->alias_count;i++){
        const Alias *a=&k->aliases[i];
        if(strcmp(a->kind,"verb-en-past")||!chat_equal(a->alias,s))continue;
        for(size_t j=0;j<k->alias_count;j++){
            const Alias *b=&k->aliases[j];
            if(!strcmp(b->kind,"verb-en")&&chat_equal(b->canonical,a->canonical)&&known_base(k,b->alias))
                candidate(out,b->alias,LX_PAST,true);
        }
    }
    dictionary_morphology(k,out,s);
    return true;
}
bool lexical_select(const LexVerbs *v,unsigned allowed,const char *expected,LexVerb *out){
    *out=(LexVerb){0};if(v->limited)return false;bool found=false;
    for(size_t i=0;i<v->count;i++){
        const LexVerb *c=&v->candidates[i];if(!(c->forms&allowed)||(expected&&strcmp(expected,c->lemma)))continue;
        if(found&&strcmp(out->lemma,c->lemma))return false;
        *out=*c;out->forms&=allowed;found=true;
    }return found;
}
bool lexical_realize(const Knowledge *k,const char *lemma,unsigned form,char **surface){
    *surface=NULL;
    if(!lemma||!*lemma||(!known_base(k,lemma)&&!dictionary_verb(k,lemma)))return true;
    char candidate_text[80]={0};size_t n=strlen(lemma);if(n+5>=sizeof(candidate_text))return true;
    if(form==LX_BASE)strcpy(candidate_text,lemma);
    else if(form==LX_THIRD){
        if(!strcmp(lemma,"be"))strcpy(candidate_text,"is");
        else if(!strcmp(lemma,"have"))strcpy(candidate_text,"has");
        else if(!strcmp(lemma,"do"))strcpy(candidate_text,"does");
    }
    if(!*candidate_text)for(size_t i=0;i<sizeof(irregular)/sizeof(*irregular);i++){
        const Irregular *r=&irregular[i];if(strcmp(r->base,lemma))continue;
        const char *x=form==LX_PAST?r->past:form==LX_PART?r->part:form==LX_ING?r->ing:NULL;
        if(x){strcpy(candidate_text,x);break;}
    }
    if(!*candidate_text){
        unsigned flags=stem_flags(lemma);
        /* A dictionary-only verb ending in e or a consonant+y has
           a determinate productive spelling. No CVC doubling guess. */
        if(!flags&&dictionary_verb(k,lemma)&&(ends(lemma,"e")||(n>1&&lemma[n-1]=='y'&&!vowel(lemma[n-2]))))flags=7u;
        strcpy(candidate_text,lemma);
        if(doubled(lemma)&&(form==LX_PAST||form==LX_PART||form==LX_ING)){candidate_text[n]=lemma[n-1];strcpy(candidate_text+n+1,form==LX_ING?"ing":"ed");}
        else if((form==LX_PAST||form==LX_PART)&&(flags&1u)){
            if(lemma[n-1]=='e')strcat(candidate_text,"d");
            else if(n>1&&lemma[n-1]=='y'&&!vowel(lemma[n-2]))strcpy(candidate_text+n-1,"ied");
            else strcat(candidate_text,"ed");
        }else if(form==LX_ING&&ends(lemma,"ie")){strcpy(candidate_text+n-2,"ying");}
        else if(form==LX_ING&&(flags&2u)){
            if(lemma[n-1]=='e')strcpy(candidate_text+n-1,"ing");else strcat(candidate_text,"ing");
        }else if(form==LX_THIRD&&((flags&4u)||irregular_base(lemma)||doubled(lemma))){
            if(n>1&&lemma[n-1]=='y'&&!vowel(lemma[n-2]))strcpy(candidate_text+n-1,"ies");
            else if(ends(lemma,"s")||ends(lemma,"sh")||ends(lemma,"ch")||ends(lemma,"x")||ends(lemma,"z")||ends(lemma,"o"))strcat(candidate_text,"es");
            else strcat(candidate_text,"s");
        }else return true;
    }
    LexVerbs v={0};LexVerb x={0};
    if(!lexical_verbs(k,candidate_text,&v)||!lexical_select(&v,form,lemma,&x))return true;
    *surface=chat_dup(candidate_text);return *surface!=NULL;
}
bool lexical_verb_known(const Knowledge *k,const char *surface,unsigned allowed){LexVerbs v={0};LexVerb x={0};return lexical_verbs(k,surface,&v)&&lexical_select(&v,allowed,NULL,&x);}
static const struct{const char *single,*plural;} nouns[]={{"person","people"},{"man","men"},{"woman","women"},{"child","children"},{"mouse","mice"},{"goose","geese"},{"foot","feet"},{"tooth","teeth"},{"ox","oxen"},{"knife","knives"},{"life","lives"},{"leaf","leaves"},{"wolf","wolves"},{"shelf","shelves"},{"analysis","analyses"},{"crisis","crises"},{"thesis","theses"},{"criterion","criteria"},{"phenomenon","phenomena"},{"datum","data"},{"index","indices"},{"axis","axes"},{"medium","media"}};
/* Number is a grammatical coordinate, not just an s suffix. A known
 * inflectable lemma such as a stem ending in s can be singular; competing
 * stem/base analyses stay ambiguous rather than manufacturing agreement. */
int lexical_nominal_number(const char *noun){
    if(!noun||!*noun)return 0;
    for(size_t i=0;i<sizeof(nouns)/sizeof(*nouns);i++){
        if(chat_equal(noun,nouns[i].plural))return 2;
        if(chat_equal(noun,nouns[i].single))return 1;
    }
    if(chat_equal(noun,"news")||chat_equal(noun,"physics")||chat_equal(noun,"mathematics"))return 1;
    if(chat_equal(noun,"series")||chat_equal(noun,"species")||chat_equal(noun,"means")||chat_equal(noun,"deer")||chat_equal(noun,"sheep")||chat_equal(noun,"fish"))return 0;
    size_t n=strlen(noun);
    if(n<=2||noun[n-1]!='s'||noun[n-2]=='s'||ends(noun,"us")||ends(noun,"is"))return 1;
    if(n>=80)return 0;
    if(direct_flags(noun)&4u){
        char base[80];memcpy(base,noun,n-1);base[n-1]=0;
        if(direct_flags(base)&4u)return 0;
        if(n>3&&ends(noun,"es")){
            base[n-2]=0;if(direct_flags(base)&4u)return 0;
            if(n>4&&ends(noun,"ies")){base[n-3]='y';base[n-2]=0;if(direct_flags(base)&4u)return 0;}
        }
        return 1;
    }
    return 2;
}
bool lexical_nominal_plural(const char *noun){return lexical_nominal_number(noun)==2;}
bool lexical_noun_equal(const char *a,const char *b){
    if(chat_equal(a,b))return true;
    for(size_t i=0;i<sizeof(nouns)/sizeof(*nouns);i++)if((chat_equal(a,nouns[i].single)&&chat_equal(b,nouns[i].plural))||(chat_equal(b,nouns[i].single)&&chat_equal(a,nouns[i].plural)))return true;
    size_t n=strlen(a),m=strlen(b);const char *s=a,*p=b;if(n>m){s=b;p=a;size_t x=n;n=m;m=x;}
    if(n>=2&&(m==n+1&&p[n]=='s')){bool same=true;for(size_t i=0;i<n;i++)if(tolower((unsigned char)s[i])!=tolower((unsigned char)p[i]))same=false;if(same)return true;}
    if(n>=2&&m==n+2&&ends(p,"es")&&(ends(s,"s")||ends(s,"sh")||ends(s,"ch")||ends(s,"x")||ends(s,"z"))){bool same=true;for(size_t i=0;i<n;i++)if(tolower((unsigned char)s[i])!=tolower((unsigned char)p[i]))same=false;if(same)return true;}
    if(n>=2&&m==n+2&&s[n-1]=='y'&&!vowel(s[n-2])&&ends(p,"ies")){bool same=true;for(size_t i=0;i<n-1;i++)if(tolower((unsigned char)s[i])!=tolower((unsigned char)p[i]))same=false;if(same)return true;}
    return false;
}
