/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
/* Free-content construction from a compositional, bounded constraint grammar.
 * Only complete syntactic parses are eligible; no topical request is reinterpreted.
 * Position operands and count scopes are separate from lexical content. */
#define CG_MAX 128
#define CG_TOK 384
#define CG_LIT 24
#define CG_TEXT 1024
#define CG_SENT 384
#define CG_LONG_WORDS 4096
#define CG_NODES 35000u
typedef enum {CG_WORD,CG_SENTENCE,CG_PARAGRAPH,CG_PASSAGE} CgLevel;
typedef enum {CG_LETTERS,CG_CHARS,CG_WORDS,CG_SENTENCES,CG_PARAGRAPHS,CG_METRICS} CgMetric;
typedef struct {char text[CG_TEXT];bool quoted;} CgToken;
typedef struct {CgToken t[CG_TOK];size_t n,i;} CgTokens;
typedef struct {size_t min,max;bool set;} CgRange;
typedef struct {CgLevel level;CgRange whole[CG_METRICS],per_sentence,per_word,per_paragraph;char letters[CG_MAX];char ending;char position[CG_MAX][CG_TEXT],sentence_position[CG_MAX][CG_TEXT];char include[CG_LIT][CG_TEXT],exclude[CG_LIT][CG_TEXT],end[CG_LIT][CG_TEXT],begin[CG_TEXT];size_t ni,ne,nt;bool end_paragraph,position_set,has_constraint,invalid;} CgPlan;
static bool eq(const char *a,const char *b){while(*a&&*b){if(tolower((unsigned char)*a++)!=tolower((unsigned char)*b++))return false;}return !*a&&!*b;}
static bool take(CgTokens *t,const char *s){if(t->i<t->n&&!t->t[t->i].quoted&&eq(t->t[t->i].text,s)){t->i++;return true;}return false;}
static bool peek(const CgTokens *t,const char *s){return t->i<t->n&&!t->t[t->i].quoted&&eq(t->t[t->i].text,s);}
static bool noun(CgTokens*t,const char*s,const char*p){return take(t,s)||take(t,p);}
static bool quote_open(const char *p,const char **close,size_t *n){
    static const char *const op[]={"\"","'","“","‘","`"},*const cl[]={"\"","'","”","’","`"};
    for(size_t j=0;j<5;j++)if(!strncmp(p,op[j],strlen(op[j]))){*close=cl[j];*n=strlen(op[j]);return true;}
    return false;
}
static bool quoted_boundary(const char *z,size_t width){
    const char *p=z+width;
    if(!*p)return true;
    if(*p==','||*p==';'||*p=='.'||*p=='!'||*p=='?'){
        p++;while(isspace((unsigned char)*p))p++;
        const char *close=NULL;size_t n=0;
        if(!*p||quote_open(p,&close,&n)||isdigit((unsigned char)*p))return true;
    }else if(!isspace((unsigned char)*p))return false;
    while(isspace((unsigned char)*p))p++;
    static const char *const next[]={"and ","or ","respectively","with ","where ","but ","each ","every ","all ","not ","ending ","containing "};
    if(!*p||*p==','||*p==';'||*p=='.'||*p=='!'||*p=='?')return true;
    for(size_t i=0;i<sizeof next/sizeof *next;i++)if(!strncmp(p,next[i],strlen(next[i])))return true;
    return false;
}
static bool tokenise(const char *p,CgTokens*t){
    while(*p){while(isspace((unsigned char)*p))p++;if(!*p)break;if(t->n==CG_TOK)return false;
        CgToken *x=&t->t[t->n++];const char *close=NULL,*z=p;size_t n=0;
        if(quote_open(p,&close,&n)){p+=n;z=strstr(p,close);
            /* Apostrophes within an explicitly quoted operand are content,
               not the quote boundary ("'the visitor's bag'"). */
            if(!strcmp(close,"'")||!strcmp(close,"’")){size_t width=strlen(close);while(z&&(!quoted_boundary(z,width)||(z>p&&isalnum((unsigned char)z[-1])&&isalnum((unsigned char)z[width]))))z=strstr(z+width,close);}
            if(!z)return false;
            x->quoted=true;}
        else if(strchr(".,;:!?()",*p))z=p+1;
        else{while(*z&&!isspace((unsigned char)*z)&&!strchr(".,;:!?()\"",*z))z++;}
        size_t len=(size_t)(z-p);if(!len||len>=sizeof x->text)return false;memcpy(x->text,p,len);x->text[len]=0;
        p=z+(x->quoted?strlen(close):0);
    }return true;
}
static bool scalar(CgTokens*t,size_t *out,bool ordinal){
    if(t->i>=t->n||t->t[t->i].quoted)return false;
    const char *s=t->t[t->i].text;size_t v=0;
    if(isdigit((unsigned char)*s)){while(isdigit((unsigned char)*s)){if(v>8192)return false;v=v*10+(unsigned)(*s++-'0');}if(*s&&(!ordinal||(!eq(s,"st")&&!eq(s,"nd")&&!eq(s,"rd")&&!eq(s,"th"))))return false;}
    else{static const char *const cardinal[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty"};static const char *const ord[]={"zero","first","second","third","fourth","fifth","sixth","seventh","eighth","ninth","tenth"};bool found=false;
        for(size_t j=0;j<sizeof cardinal/sizeof *cardinal;j++)if(eq(s,cardinal[j])||(ordinal&&j<sizeof ord/sizeof *ord&&eq(s,ord[j]))){v=j;found=true;break;}
        if(!found)return false;
    }t->i++;*out=v;return true;
}
static bool range_parse(CgTokens*t,CgRange*r){
    size_t a=0,b=SIZE_MAX;int mode=0;
    if(take(t,"exactly"))mode=0;else if(take(t,"between"))mode=3;
    else if(take(t,"at")){if(take(t,"least"))mode=1;else if(take(t,"most"))mode=2;else return false;}
    else if(take(t,"less")||take(t,"fewer")){if(!take(t,"than"))return false;mode=4;}
    else if(take(t,"more")){if(!take(t,"than"))return false;mode=5;}
    else if(take(t,"no")){if(take(t,"more"))mode=2;else if(take(t,"less")||take(t,"fewer"))mode=1;else return false;if(!take(t,"than"))return false;}
    if(!scalar(t,&a,false))return false;
    if(mode==3){if(!take(t,"and")||!scalar(t,&b,false))return false;}
    else if(mode==0)b=a;else if(mode==2){b=a;a=0;}else if(mode==4){if(!a)return false;b=a-1;a=0;}else if(mode==5)a++;
    *r=(CgRange){a,b,true};return true;
}
static void combine(CgPlan*p,CgRange*r,CgRange v){if(!r->set)*r=v;else{if(v.min>r->min)r->min=v.min;if(v.max<r->max)r->max=v.max;}p->invalid|=r->min>r->max;p->has_constraint=true;}
static int metric(CgTokens*t){if(noun(t,"letter","letters"))return CG_LETTERS;if(noun(t,"character","characters"))return CG_CHARS;if(noun(t,"word","words"))return CG_WORDS;if(noun(t,"sentence","sentences"))return CG_SENTENCES;if(noun(t,"paragraph","paragraphs"))return CG_PARAGRAPHS;return -1;}
static bool literal(CgTokens*t,char *out,bool quoted){if(t->i==t->n||(!t->t[t->i].quoted&&quoted))return false;const char *s=t->t[t->i].text;if(!*s||(!t->t[t->i].quoted&&strpbrk(s,".,;:!?()")))return false;strcpy(out,s);t->i++;return true;}
static bool list(CgTokens*t,char dest[CG_LIT][CG_TEXT],size_t *n){
    if(*n>=CG_LIT||!literal(t,dest[(*n)++],true))return false;
    for(;;){size_t save=t->i;take(t,",");take(t,"and");take(t,"or");if(t->i==save||t->i>=t->n||!t->t[t->i].quoted){t->i=save;break;}if(*n>=CG_LIT||!literal(t,dest[(*n)++],true))return false;}return true;
}
/* Bind either an index before/after its unit, or a list of indices
 * followed by a parallel list of values. Last is represented separately,
 * never as an arbitrary positive index. */
static bool pos_index(CgTokens*t,size_t *v){if(take(t,"last")){*v=SIZE_MAX;return true;}return scalar(t,v,true);}
static bool assign_position(CgPlan*p,int scope,int m,size_t i,const char*s){
    if(m==CG_LETTERS||m==CG_CHARS){if(p->level!=CG_WORD||scope>=0||strlen(s)!=1||!isalpha((unsigned char)s[0]))return false;
        char c=s[0];if(i==SIZE_MAX){if(p->ending&&p->ending!=c)p->invalid=true;p->ending=c;}
        else{if(!i||i>=CG_MAX)return false;if(p->letters[i-1]&&p->letters[i-1]!=c)p->invalid=true;p->letters[i-1]=c;}
    }else if(m==CG_WORDS){
        if(strpbrk(s," \t\r\n"))return false;
        if(scope==CG_SENTENCE||i==SIZE_MAX){
            if(i==1&&scope==CG_SENTENCE){if(*p->begin&&strcmp(p->begin,s))p->invalid=true;strcpy(p->begin,s);}
            else if(i==SIZE_MAX){if(p->nt>=CG_LIT)return false;strcpy(p->end[p->nt++],s);}
            else if(i<CG_MAX&&i>0){if(*p->sentence_position[i-1]&&strcmp(p->sentence_position[i-1],s))p->invalid=true;strcpy(p->sentence_position[i-1],s);}
            else return false;
        }else{if(p->level!=CG_SENTENCE||scope>=0||!i||i>=CG_MAX)return false;
            if(*p->position[i-1]&&strcmp(p->position[i-1],s))p->invalid=true;
            strcpy(p->position[i-1],s);}
    }else if(m==CG_SENTENCES&&scope==CG_PARAGRAPH&&i==SIZE_MAX){
        if(p->nt>=CG_LIT)return false;
        strcpy(p->end[p->nt++],s);p->end_paragraph=true;
    }else return false;
    p->position_set=p->has_constraint=true;return true;
}
static bool position(CgTokens*t,CgPlan*p,int scope){
    size_t idx[CG_LIT]={0},n=0,save=t->i;take(t,"the");
    int m=metric(t);
    if(m>=0){take(t,"at");take(t,"in");take(t,"position");take(t,"number");
        if(!pos_index(t,&idx[n++]))return false;
    }else{
        t->i=save;take(t,"the");if(!pos_index(t,&idx[n++]))return false;
        while(n<CG_LIT){size_t q=t->i;if(!take(t,",")&&!take(t,"and"))break;take(t,"and");
            if(!pos_index(t,&idx[n])){t->i=q;break;}n++;}
        m=metric(t);if(m<0)return false;
    }
    if(take(t,"to")){if(!take(t,"be"))return false;}
    else{if(!take(t,"is")&&!take(t,"are")&&!take(t,"must")&&!take(t,"should")&&!take(t,"=")&&!take(t,":"))return false;take(t,"be");}
    char values[CG_LIT][CG_TEXT]={{0}};size_t nv=0;if(!list(t,values,&nv))return false;take(t,",");take(t,"respectively");
    if(n==1&&idx[0]==SIZE_MAX&&scope>=0&&nv>1){
        for(size_t j=0;j<nv;j++)if(!assign_position(p,scope,m,idx[0],values[j]))return false;
        return true;
    }
    if(n!=nv)return false;
    for(size_t j=0;j<n;j++)if(!assign_position(p,scope,m,idx[j],values[j]))return false;
    return true;
}
static bool boundary(CgTokens*t,CgPlan*p,int scope){
    bool begin=take(t,"begin")||take(t,"begins")||take(t,"beginning")||take(t,"start")||take(t,"starts")||take(t,"starting");
    bool end=!begin&&(take(t,"end")||take(t,"ends")||take(t,"ending"));if(!begin&&!end)return false;
    if(!take(t,"with")&&!take(t,"in"))return false;
    take(t,"the");int unit=metric(t);(void)unit;
    if(p->level==CG_WORD){char s[CG_TEXT];if(!end||!literal(t,s,true)||strlen(s)!=1||!isalpha((unsigned char)s[0]))return false;char ch=s[0];if(p->ending&&p->ending!=ch)p->invalid=true;p->ending=ch;}
    else if(begin){if(scope!=CG_SENTENCE||!literal(t,p->begin,true))return false;}
    else{if(!list(t,p->end,&p->nt))return false;p->end_paragraph=scope==CG_PARAGRAPH||p->level==CG_PASSAGE;
        if(scope<0&&p->level==CG_PARAGRAPH&&p->nt==1)return false;
        if(peek(t,",")){size_t old=t->i;t->i++;if(!take(t,"respectively"))t->i=old;}else take(t,"respectively");}
    p->has_constraint=true;return true;
}
static bool parse(CgTokens*t,CgPlan*p){
    take(t,"please");if(!take(t,"generate")&&!take(t,"write")&&!take(t,"create")&&!take(t,"compose")&&!take(t,"produce"))return false;
    if(!take(t,"a")&&!take(t,"an")&&!take(t,"one"))return false;
    if(take(t,"word"))p->level=CG_WORD;else if(take(t,"sentence"))p->level=CG_SENTENCE;else if(take(t,"paragraph"))p->level=CG_PARAGRAPH;else if(take(t,"passage")||take(t,"text"))p->level=CG_PASSAGE;else return false;
    while(t->i<t->n){
        while(take(t,",")||take(t,";")||take(t,":")||take(t,".")||take(t,"!")||take(t,"and")||take(t,"but")||take(t,"where")||take(t,"that")||take(t,"which")||take(t,"with")||take(t,"having")||take(t,"please")){}
        if(t->i==t->n)break;
        /* Numbered requirements are conjunctions over the same object,
           not numbered text to emit. */
        if(t->i+1<t->n&&!t->t[t->i].quoted&&isdigit((unsigned char)t->t[t->i].text[0])&&eq(t->t[t->i+1].text,")")){
            t->i+=2;take(t,"with");take(t,"having");
        }
        size_t save=t->i;take(t,"be");take(t,"sure");take(t,"to");take(t,"make");take(t,"sure");take(t,"that");take(t,"ensure");take(t,"that");
        int scope=-1;
        if(take(t,"each")||take(t,"every")||take(t,"all")||peek(t,"sentences")||peek(t,"paragraphs")){if(noun(t,"word","words"))scope=CG_WORD;else if(noun(t,"sentence","sentences"))scope=CG_SENTENCE;else if(noun(t,"paragraph","paragraphs"))scope=CG_PARAGRAPH;else if(peek(t,"ending")||peek(t,"with")||peek(t,"has")||peek(t,"having"))scope=p->level==CG_PASSAGE?CG_PARAGRAPH:CG_SENTENCE;else return false;take(t,"must");take(t,"should");take(t,"has");take(t,"have");take(t,"is");take(t,"with");take(t,"has");take(t,"having");take(t,"contains");take(t,"containing");}
        if(boundary(t,p,scope))continue;
        t->i=save;
        take(t,"all");
        if(position(t,p,-1))continue;
        t->i=save;
        take(t,"be");take(t,"sure");take(t,"to");take(t,"ensure");take(t,"that");scope=-1;
        if(take(t,"each")||take(t,"every")||take(t,"all")||peek(t,"sentences")||peek(t,"paragraphs")){if(noun(t,"word","words"))scope=CG_WORD;else if(noun(t,"sentence","sentences"))scope=CG_SENTENCE;else if(noun(t,"paragraph","paragraphs"))scope=CG_PARAGRAPH;else if(peek(t,"ending")||peek(t,"with")||peek(t,"has")||peek(t,"having"))scope=p->level==CG_PASSAGE?CG_PARAGRAPH:CG_SENTENCE;else return false;take(t,"must");take(t,"should");take(t,"has");take(t,"have");take(t,"is");take(t,"with");take(t,"has");take(t,"having");take(t,"contains");take(t,"containing");}
        CgRange r={0};size_t start=t->i;
        if(position(t,p,scope))continue;
        t->i=start;
        if(range_parse(t,&r)){int m=metric(t);if(m<0)return false;
            if(scope==CG_SENTENCE&&m==CG_WORDS)combine(p,&p->per_sentence,r);
            else if(scope==CG_WORD&&(m==CG_LETTERS||m==CG_CHARS))combine(p,&p->per_word,r);
            else if(scope==CG_PARAGRAPH&&m==CG_SENTENCES)combine(p,&p->per_paragraph,r);
            else if(scope<0)combine(p,&p->whole[m],r);else return false;
            continue;
        }t->i=start;
        bool neg=take(t,"without")||take(t,"not");if(!neg&&take(t,"do")){if(!take(t,"not"))return false;neg=true;}
        if(!neg)neg=take(t,"avoid")||take(t,"exclude")||take(t,"excluding");
        bool incl=take(t,"include")||take(t,"including")||take(t,"contain")||take(t,"containing")||take(t,"use")||take(t,"using");
        if(incl&&!neg&&(take(t,"whitespace")||take(t,"whitespaces")||take(t,"spaces"))){take(t,"into");take(t,"in");take(t,"your");take(t,"the");if(!take(t,"character")||!take(t,"count"))return false;continue;}
        if(incl||neg){if(scope>=0)return false;take(t,"the");if(!noun(t,"word","words")&&!noun(t,"term","terms")&&!peek(t,"\"")){/* quoted list is also unambiguous */}
            if(!list(t,neg?p->exclude:p->include,neg?&p->ne:&p->ni))return false;
            p->has_constraint=true;continue;}
        return false;
    }
    return p->has_constraint;
}
/* A failed greedy parse can arise from nested literal delimiters.
 * Explore only complete grammar-compatible tokenizations, with a
 * bounded branch budget and rejection of competing interpretations.
 * The ordinary successful parse retains precedence. */
static bool terminal_surface(const char *s,size_t z);
/* The operand type matters when raw quote delimiters are also used by
 * the supplied sentences. Prefer a structurally complete quotation
 * and a sentence boundary to a split through a quoted clause.
 * An equal structural rank is still an unresolved ambiguity. */
/* Literal punctuation is not required to be a complete sentence surface.
 * A quote after a word is a closer; a quote before a word is an opener.
 * In a swallowed list, treating the closer of one literal as the opener of
 * a long quotation spanning the following delimiter is structurally wrong.
 * Compare directional orphan quotes before preserving parallel list size. */
static size_t quote_rank(const CgPlan *p){
    if(!p->end_paragraph)return 0;
    size_t orphans=0;
    for(size_t j=0;j<p->nt;j++){
        const char *s=p->end[j];size_t n=strlen(s);bool open=false;
        for(size_t i=0;i<n;i++)if(s[i]=='"'&&(i==0||s[i-1]!='\\')){
            unsigned char before=i?(unsigned char)s[i-1]:0,after=(unsigned char)s[i+1];
            bool left=before&&(isalnum(before)||strchr(".?!,;:)]",before));
            bool right=after&&(isalnum(after)||strchr("([{",after));
            if(left&&!right){if(!open)orphans++;else open=false;}
            else if(right&&!left){if(open)orphans++;open=true;}
            else open=!open;
        }
        if(open)orphans++;
    }
    return orphans*(CG_LIT+1)+(CG_LIT-p->nt);
}
typedef struct {CgTokens *tokens;CgPlan *chosen,*trial;size_t budget,rank;bool found,ambiguous,limited;} QuoteSearch;
static void quote_search(QuoteSearch *q,const char *p,size_t count){
    if(q->limited)return;
    while(isspace((unsigned char)*p))p++;
    if(!*p){
        if(!q->budget){q->limited=true;return;}q->budget--;
        q->tokens->n=count;q->tokens->i=0;memset(q->trial,0,sizeof *q->trial);
        if(parse(q->tokens,q->trial)&&!q->trial->invalid){
            CgPlan *p=q->trial;
            /* Cardinality disambiguates a literal which would otherwise
             * swallow the delimiter and multiple explicitly listed ends. */
            if(p->end_paragraph&&p->nt&&p->whole[CG_PARAGRAPHS].set&&
               (p->nt<p->whole[CG_PARAGRAPHS].min||p->nt>p->whole[CG_PARAGRAPHS].max))return;
            if(!p->end_paragraph&&p->nt>1&&p->whole[CG_SENTENCES].set&&
               (p->nt<p->whole[CG_SENTENCES].min||p->nt>p->whole[CG_SENTENCES].max))return;
            size_t rank=quote_rank(q->trial);
            if(!q->found||rank<q->rank){*q->chosen=*q->trial;q->rank=rank;q->found=true;q->ambiguous=false;}
            else if(rank==q->rank&&memcmp(q->chosen,q->trial,sizeof *q->trial))q->ambiguous=true;
        }
        return;
    }
    if(count>=CG_TOK)return;
    CgToken *x=&q->tokens->t[count];const char *close=NULL;size_t width=0;
    if(quote_open(p,&close,&width)){
        p+=width;size_t cw=strlen(close);
        for(const char *z=strstr(p,close);z&&!q->limited;z=strstr(z+cw,close)){
            size_t n=(size_t)(z-p);if(n>=CG_TEXT)break;
            if(!n||!quoted_boundary(z,cw))continue;
            if((!strcmp(close,"'")||!strcmp(close,"’"))&&isalnum((unsigned char)z[-1])&&isalnum((unsigned char)z[cw]))continue;
            if(!q->budget){q->limited=true;break;}q->budget--;
            memset(x,0,sizeof *x);x->quoted=true;memcpy(x->text,p,n);
            quote_search(q,z+cw,count+1);
        }
        return;
    }
    const char *z=p;
    if(strchr(".,;:!?()",*p))z++;
    else while(*z&&!isspace((unsigned char)*z)&&!strchr(".,;:!?()\"",*z))z++;
    size_t n=(size_t)(z-p);if(!n||n>=CG_TEXT)return;
    memset(x,0,sizeof *x);memcpy(x->text,p,n);quote_search(q,z,count+1);
}
static bool alternate_parse(const char *input,CgTokens *t,CgPlan *p){
    CgPlan *trial=calloc(1,sizeof *trial);if(!trial)return false;
    memset(p,0,sizeof *p);QuoteSearch q={t,p,trial,32768,SIZE_MAX,false,false,false};
    quote_search(&q,input,0);free(trial);
    return q.found&&!q.ambiguous&&!q.limited;
}
static bool in(CgRange r,size_t v){return !r.set||(v>=r.min&&v<=r.max);}
static bool alpha_word(const char*s){if(!*s)return false;for(;*s;s++)if(!isalpha((unsigned char)*s))return false;return true;}
/* Lexical classes for a finite grammar of delegated fictional content.
 * Explicit operand words are offered only through independently observed
 * lexical classes. A noun/verb ambiguity remains an alternative. */
enum {R_SUBJ,R_DET,R_ADJ,R_NOUN,R_PLURAL,R_VT,R_VI,R_ADV,R_PREP,R_CONJ,R_COP,R_PRED,R_BASE,R_TO,R_ACTOR,R_ACTORS,R_LABEL,R_LITERAL,R_SUBMORE,R_MODAL,R_PRESENT,R_PARTICLE,R_OBJECTPRON,R_MOREPREP,R_MORECONJ,R_NUMBER,R_NROLE};
static const char *const stock[R_NROLE][20]={
 {"I","we","they","she","he","someone","everyone","Mira","Daniel","Alice","travelers","visitors"},
 {"the","a","an","this","that","my","our","their","your","his","her","some","each","every","its"},
 {"old","quiet","small","bright","clear","warm","new","gentle","silver","wooden","beautiful","ordinary","unexpected","unfamiliar","patient","careful"},
 {"path","garden","room","book","letter","door","stone","tree","river","boat","house","road","window","morning","idea","story","notebook","mountain","flower"},
 {"birds","trees","friends","stones","clouds","leaves","books","stories","people","flowers","waves","boats","ideas","lights","children","visitors"},
 {"saw","found","noticed","watched","examined","observed","remembered","considered","discovered","described","studied","admired","approached","recognized"},
 {"sat","ran","went","came","walked","stood","rested","waited","stayed","returned","arrived","paused","smiled","continued","listened","wandered","hesitated"},
 {"quietly","carefully","slowly","gently","patiently","silently","today","again","soon","here","there","then","well","now","eventually","suddenly","never","just","also"},
 {"near","by","beside","around","in","on","at","under","behind","within","along","through","across","toward","from","with","beyond"},
 {"and","but","while","as","because","yet","or","although","when","if"},
 {"seemed","looked","became","felt","was","were","is","are","am"},
 {"ready","calm","still","happy","sad","quiet","warm","clear","bright","safe","tired","curious","patient","different","peaceful"},
 {"go","walk","rest","wait","listen","sleep","return","leave","smile","learn"},
 {"to"},
 {"child","teacher","artist","farmer","visitor","guide","friend","writer","student","neighbor","traveler","sailor","gardener","librarian"},
 {"friends","people","children","visitors","students","travelers","workers","artists","guides","neighbors","sailors","teachers"},
 {"word","name","label","sign","term","title","number"},
 {NULL},
 {"you","it","one","there","you","someone","anyone","everybody","nobody"},
 {"can","could","would","should","may","might","must","will","shall"},
 {"has","have","does","do","says","say","makes","make","looks","look","works","work","sees","see"},
 {"walking","working","waiting","writing","reading","looking","standing","running","going","moving"},
 {"me","you","him","her","it","us","them","myself","yourself","himself","herself","ourselves","themselves"},
 {"of","for","to","into","out","over","off","upon","without","about","against","until","among","after","before","like","throughout"},
 {"that","which","who","since","though","where","whereas"},
 {"one","two","three","four","five","six","seven","eight","nine","ten","many","several","few","both","all","most"}
};
static bool terminal_token(const char *w);
static bool fits_role(const Knowledge*k,const char*s,int role){
    for(size_t j=0;j<20&&stock[role][j];j++)if(eq(s,stock[role][j]))return true;
    if(role==R_LITERAL){
        if(terminal_token(s))return true;
        if(!*s)return false;
        for(const unsigned char *w=(const unsigned char*)s;*w;w++)if(!isalnum(*w)&&*w!='-'&&*w!='\'')return false;
        return true;
    }
    if(role==R_NUMBER){if(!*s||!isdigit((unsigned char)*s))return false;for(const unsigned char*w=(const unsigned char*)s;*w;w++)if(!isdigit(*w)&&!((*w=='.'||*w==',')&&w>(const unsigned char*)s&&isdigit(w[-1])&&isdigit(w[1])))return false;return true;}
    if(!alpha_word(s))return false;
    LexSenses z={0};LexVerbs v={0};
    if(role==R_SUBJ)return isupper((unsigned char)*s);
    if(role==R_ACTOR||role==R_ACTORS){LexClassResult cl=LEX_UNOBSERVED;return lexicon_classify(k->lexicon,s,"person",&cl,NULL)&&cl==LEX_CONFIRMED&&(lexical_nominal_plural(s)==(role==R_ACTORS));}
    if(role==R_NOUN||role==R_PLURAL)return lexicon_nominal_senses(k->lexicon,s,LEX_EN,&z)&&z.n&&(role==R_PLURAL?lexical_nominal_plural(s):!lexical_nominal_plural(s));
    if(role==R_ADV&&strlen(s)>2&&strcmp(s+strlen(s)-2,"ly")){LexSenses a={0};if(lexicon_senses(k->lexicon,s,LEX_EN,LEX_ADJ,&a)&&a.n)return false;}
    if(role==R_ADJ||role==R_PRED||role==R_ADV)return lexicon_senses(k->lexicon,s,LEX_EN,role==R_ADV?LEX_ADV:LEX_ADJ,&z)&&z.n;
    if(role==R_PRESENT||role==R_PARTICLE){if(!lexical_verbs(k,s,&v))return false;for(size_t i=0;i<v.count;i++)if(v.candidates[i].known&&(v.candidates[i].forms&(role==R_PRESENT?LX_BASE|LX_THIRD:LX_ING|LX_PART)))return true;return false;}
    if(role==R_BASE||role==R_VT||role==R_VI){if(role!=R_BASE)for(size_t j=0;j<20&&stock[R_COP][j];j++)if(eq(s,stock[R_COP][j]))return false;if(!lexical_verbs(k,s,&v))return false;for(size_t i=0;i<v.count;i++)if(v.candidates[i].known&&(v.candidates[i].forms&(role==R_BASE?LX_BASE:LX_PAST)))return true;}
    return false;
}
/* Grammar states: NP subject -> past finite verb -> optional object ->
 * predicate/adjuncts -> optional coordinated clause.  No arbitrary sequence
 * of word tokens is labeled a sentence. Role-to-role alternatives encode
 * determiner, adjective, noun and verb dependencies. */
typedef struct {unsigned next,role;bool terminal;} Edge;
enum {S_START,S_SN,S_SADJ,S_VERB,S_OBJ,S_ON,S_OADJ,S_END,S_PN,S_PADJ,S_PREP,S_VBASE,S_PRED,S_LABEL_SUB,S_LABEL_OBJ,S_AUX,S_LABEL_MORE,S_LABEL_AND,S_STATES};
static const Edge grammar[S_STATES][16]={
 [S_START]={{S_SN,R_DET,0},{S_VERB,R_SUBJ,0},{S_VERB,R_ACTORS,0},{S_VERB,R_SUBMORE,0},{S_START,R_ADV,0},{S_SN,R_NUMBER,0},{S_VERB,R_PLURAL,0},{S_VERB,R_LITERAL,0}},
 [S_SN]={{S_VERB,R_ACTOR,0},{S_SADJ,R_ADJ,0},{S_LABEL_SUB,R_LABEL,0},{S_VERB,R_NOUN,0},{S_VERB,R_PLURAL,0},{S_SN,R_NUMBER,0},{S_VERB,R_LITERAL,0}},[S_SADJ]={{S_VERB,R_ACTOR,0},{S_VERB,R_NOUN,0},{S_VERB,R_PLURAL,0},{S_SADJ,R_ADJ,0}},
 [S_VERB]={{S_OBJ,R_VT,0},{S_END,R_VI,1},{S_PRED,R_COP,0},{S_AUX,R_MODAL,0},{S_OBJ,R_PRESENT,0},{S_END,R_PRESENT,1},{S_VERB,R_ADV,0}},
 [S_OBJ]={{S_END,R_PLURAL,1},{S_ON,R_DET,0},{S_OADJ,R_ADJ,0},{S_END,R_OBJECTPRON,1},{S_END,R_SUBJ,1},{S_START,R_MORECONJ,0},{S_ON,R_NUMBER,0},{S_END,R_NOUN,1},{S_PREP,R_MOREPREP,0},{S_END,R_LITERAL,1}},
 [S_ON]={{S_END,R_NOUN,1},{S_OADJ,R_ADJ,0},{S_LABEL_OBJ,R_LABEL,0},{S_END,R_PLURAL,1},{S_ON,R_NUMBER,0},{S_END,R_LITERAL,1}},[S_OADJ]={{S_END,R_NOUN,1},{S_END,R_PLURAL,1},{S_OADJ,R_ADJ,0}},
 [S_END]={{S_PREP,R_PREP,0},{S_START,R_CONJ,0},{S_END,R_ADV,1},{S_VBASE,R_TO,0},{S_PREP,R_MOREPREP,0},{S_START,R_MORECONJ,0},{S_VERB,R_MORECONJ,0}},
 [S_PREP]={{S_END,R_PLURAL,1},{S_PN,R_DET,0},{S_PADJ,R_ADJ,0},{S_END,R_SUBJ,1},{S_END,R_OBJECTPRON,1},{S_END,R_NOUN,1},{S_PN,R_NUMBER,0},{S_END,R_LITERAL,1}},
 [S_PN]={{S_END,R_NOUN,1},{S_PADJ,R_ADJ,0},{S_END,R_PLURAL,1}},[S_PADJ]={{S_END,R_NOUN,1},{S_END,R_PLURAL,1},{S_PADJ,R_ADJ,0}},
 [S_VBASE]={{S_END,R_BASE,1},{S_OBJ,R_BASE,0}},[S_PRED]={{S_END,R_PRED,1},{S_PRED,R_ADV,0},{S_ON,R_DET,0},{S_PREP,R_PREP,0},{S_PREP,R_MOREPREP,0},{S_OBJ,R_PARTICLE,0},{S_END,R_PARTICLE,1},{S_END,R_PLURAL,1},{S_END,R_NOUN,1}},
 [S_LABEL_SUB]={{S_VERB,R_LITERAL,0}},[S_LABEL_OBJ]={{S_END,R_LITERAL,1},{S_LABEL_MORE,R_LITERAL,1}},[S_LABEL_MORE]={{S_LABEL_MORE,R_LITERAL,1},{S_LABEL_AND,R_CONJ,0},{S_PREP,R_MOREPREP,0},{S_END,R_ADV,1}},[S_LABEL_AND]={{S_END,R_LITERAL,1}},[S_AUX]={{S_OBJ,R_BASE,0},{S_END,R_BASE,1},{S_AUX,R_ADV,0}},
};
/* For each state, only the listed number of edges is meaningful. */
static const unsigned edges[S_STATES]={3,3,1,3,3,3,1,4,2,1,3,1,2,1,1,0,0,0};
static const unsigned expanded_edges[S_STATES]={7,6,4,7,9,5,3,7,3,3,7,2,9,1,2,3,4,1};
static const unsigned extra_edges[S_STATES]={8,7,4,7,10,6,3,7,3,3,8,2,9,1,2,3,4,1};
typedef struct {const Knowledge*k;const CgPlan*p;size_t n,chars,index,nodes;uint32_t need;const char*end;bool positions,expanded,extra_literals;const char*words[CG_SENT];unsigned roles[CG_SENT];unsigned char classes[CG_LIT+CG_MAX+2][R_NROLE];const char*operands[CG_LIT+CG_MAX+2];size_t no;unsigned seed;bool viable[CG_SENT+1][S_STATES];} Search;
static size_t add_operand(Search*s,const char*w){for(size_t i=0;i<s->no;i++)if(!strcmp(s->operands[i],w))return i;size_t i=s->no++;s->operands[i]=w;for(int r=0;r<R_NROLE;r++)s->classes[i][r]=(unsigned char)fits_role(s->k,w,r);return i;}
static bool allowed(const CgPlan*p,const char*w){if(!in(p->per_word,strlen(w)))return false;for(size_t j=0;j<p->ne;j++)if(eq(w,p->exclude[j]))return false;return true;}
static const char *required_at(const Search*s,size_t n,bool*consistent){
    const char *w=s->positions&&n<CG_MAX&&*s->p->position[n]?s->p->position[n]:NULL;
    const char *v=n<CG_MAX&&*s->p->sentence_position[n]?s->p->sentence_position[n]:NULL;
    if(v){if(w&&strcmp(w,v))*consistent=false;w=v;}
    if(!n&&*s->p->begin){if(w&&strcmp(w,s->p->begin))*consistent=false;w=s->p->begin;}
    if(n+1==s->n&&s->end){if(w&&strcmp(w,s->end))*consistent=false;w=s->end;}
    return w;
}
static unsigned edge_count(const Search*s,unsigned state){return s->extra_literals?extra_edges[state]:s->expanded?expanded_edges[state]:edges[state];}
static bool viable_suffix(Search*s){
    for(size_t n=s->n;n>0;n--){size_t i=n-1;bool consistent=true;const char*w=required_at(s,i,&consistent);
        if(!consistent)return false;
        size_t v=w?add_operand(s,w):0;
        for(unsigned state=0;state<S_STATES;state++)for(unsigned j=0;j<edge_count(s,state);j++){
            const Edge *e=&grammar[state][j];
            if(i+1==s->n?!e->terminal:!s->viable[i+1][e->next])continue;
            if(w){if(s->classes[v][e->role]&&allowed(s->p,w))s->viable[i][state]=true;}
            else{
                for(size_t k=0;k<20&&stock[e->role][k];k++)if(allowed(s->p,stock[e->role][k])){s->viable[i][state]=true;break;}
                for(size_t k=0;k<s->p->ni&&!s->viable[i][state];k++){size_t v2=add_operand(s,s->p->include[k]);if(s->classes[v2][e->role]&&allowed(s->p,s->p->include[k]))s->viable[i][state]=true;}
            }
        }
    }return s->viable[0][S_START];
}
static bool candidate(Search*s,unsigned state,size_t n,size_t chars,uint32_t seen);
static bool offer(Search*s,const Edge*e,const char*w,size_t n,size_t chars,uint32_t seen){
    if(!allowed(s->p,w))return false;
    if(n&&eq(w,s->words[n-1])&&(!s->expanded||e->role==s->roles[n-1]))return false;
    if(n&&eq(s->words[n-1],"a")&&strchr("aeiouAEIOU",*w))return false;
    if(n&&eq(s->words[n-1],"an")&&!strchr("aeiouAEIOU",*w))return false;
    size_t preps=0,adverbs=0;for(size_t j=n;j>0;j--){if(s->roles[j-1]==R_CONJ)break;preps+=s->roles[j-1]==R_PREP;adverbs+=s->roles[j-1]==R_ADV;}
    if((e->role==R_ADV&&adverbs)||(e->role==R_PREP&&preps>=1))return false;
    if(e->role==R_CONJ&&n+3>=s->n)return false;
    if(e->role==R_TO){for(size_t j=n;j>0;j--){if(s->roles[j-1]==R_CONJ)break;if(s->roles[j-1]==R_TO)return false;}}
    size_t next=chars+strlen(w)+(n?1:0);
    if(s->chars&&(next+1>s->chars||(n+1==s->n&&next+1!=s->chars)))return false;
    if(n+1==s->n&&!e->terminal)return false;
    for(size_t j=0;j<s->p->ni;j++)if(!strcmp(w,s->p->include[j]))seen|=UINT32_C(1)<<j;
    if(n+1==s->n&&(seen&s->need)!=s->need)return false;
    s->words[n]=w;s->roles[n]=e->role;return n+1==s->n||candidate(s,e->next,n+1,next,seen);
}
static bool candidate(Search*s,unsigned state,size_t n,size_t chars,uint32_t seen){
    if(++s->nodes>(s->expanded?100000u:CG_NODES))return false;
    if(s->chars){size_t remaining=s->n-n;if(chars+remaining+(n?remaining:remaining-1)+1>s->chars)return false;}
    if(!s->viable[n][state])return false;
    bool consistent=true;const char *forced=required_at(s,n,&consistent);if(!consistent)return false;
    for(unsigned i=0;i<edge_count(s,state);i++){
        const Edge *e=&grammar[state][(i+s->seed+(state==S_START&&s->positions?1u:0u))%edge_count(s,state)];
        if(n+1==s->n?!e->terminal:!s->viable[n+1][e->next])continue;
        if(forced){size_t v=add_operand(s,forced);if(s->classes[v][e->role]&&offer(s,e,forced,n,chars,seen))return true;continue;}
        for(size_t j=0;j<s->p->ni;j++)if(!(seen&(UINT32_C(1)<<j))){size_t v=add_operand(s,s->p->include[j]);if(s->classes[v][e->role]&&offer(s,e,s->p->include[j],n,chars,seen))return true;}
        size_t z=0;while(z<20&&stock[e->role][z])z++;
        for(size_t j=0;j<z;j++){const char*w=stock[e->role][(j+s->seed+n)%z];
            if(offer(s,e,w,n,chars,seen))return true;
            if(s->nodes>(s->expanded?100000u:CG_NODES))return false;}
    }
    return false;
}
/* Topic-delegated positional words can be explicitly mentioned as
 * labels or textual entries. Select grammatical phrase spans by their
 * word counts rather than pretending an arbitrary literal is a noun or
 * verb of unknown meaning. */
static bool positional_mention(const CgPlan *p,size_t words,ChatBuf *b){
    if(p->level!=CG_SENTENCE||!p->position_set||p->ni||p->ne||p->nt||*p->begin||p->per_word.set||
       p->whole[CG_CHARS].set||p->whole[CG_LETTERS].set)return false;
    static const char *const prefix[]={NULL,NULL,"I noted","I also noted","The note referred to","I recorded the exact term","I carefully noted the unusual term","The report included a reference to the","In my notes I recorded the exact term","In a separate notebook I carefully recorded the term","At that moment I carefully wrote down the unusual term"};
    static const char *const middle[]={", "," and "," and noted "," and also noted "," and then separately noted "," and noted the exact term "," and then noted the exact term "," and also noted the next exact term "," and then separately noted the next exact term "};
    static const char *const suffix[]={""," here"," in passing"," in the notebook"," in the same notebook"," in the notes from yesterday"," in a separate notebook for reference"," in the notebook I used for reference"," in the separate notebook I used for reference"};
    size_t last=SIZE_MAX;
    for(size_t i=0;i<words&&i<CG_MAX;i++)if(*p->position[i]){
        const char *word=p->position[i];if(!terminal_token(word))return false;
        if(last==SIZE_MAX){
            if(i>=sizeof prefix/sizeof *prefix||!prefix[i]||!cb_fmt(b,"%s %s",prefix[i],word))return false;
        }else{
            size_t gap=i-last-1;
            if(gap>=sizeof middle/sizeof *middle||!cb_fmt(b,"%s%s",middle[gap],word))return false;
        }
        last=i;
    }
    if(last==SIZE_MAX||last>=words)return false;
    size_t after=words-last-1;if(after>=sizeof suffix/sizeof *suffix)return false;
    return cb_add(b,suffix[after])&&cb_add(b,".");
}
static bool sentence(const Knowledge*k,const CgPlan*p,size_t index,size_t words,size_t chars,const char*end,bool positions,uint32_t need,ChatBuf*b){
    if(words<2||words>CG_SENT)return false;
    bool opaque=false;if(positions)for(size_t j=0;j<CG_MAX;j++)if(*p->position[j]&&!alpha_word(p->position[j]))opaque=true;
    if(opaque){ChatBuf mention={0};if(positional_mention(p,words,&mention)){bool result=cb_add(b,mention.s);free(mention.s);return result;}free(mention.s);}
    Search*s=calloc(1,sizeof(*s));if(!s)return false;s->k=k;s->p=p;s->n=words;s->chars=chars;s->end=end;s->positions=positions;s->need=need;s->seed=(unsigned)index;
    bool ok=viable_suffix(s)&&candidate(s,S_START,0,0,0);
    if(!ok&&(positions||p->nt||p->ni||*p->begin)){
        s->expanded=true;s->nodes=0;memset(s->viable,0,sizeof s->viable);
        ok=viable_suffix(s)&&candidate(s,S_START,0,0,0);
        if(!ok&&positions){ChatBuf mention={0};if(positional_mention(p,words,&mention)){bool result=cb_add(b,mention.s);free(mention.s);free(s);return result;}free(mention.s);}
        if(!ok){s->extra_literals=true;s->nodes=0;memset(s->viable,0,sizeof s->viable);ok=viable_suffix(s)&&candidate(s,S_START,0,0,0);}
    }
    if(ok){for(size_t j=0;j<words&&ok;j++){const char*w=s->words[j];if(j)ok=cb_add(b,s->roles[j]==R_LITERAL&&s->roles[j-1]==R_LITERAL?", ":" ");bool literal=false;for(size_t l=0;l<p->ni;l++)if(!strcmp(w,p->include[l]))literal=true;
        if(ok&&!j&&!literal&&!*p->begin&&!*p->sentence_position[0]&&!(positions&&*p->position[0])&&islower((unsigned char)*w)){char a=(char)toupper((unsigned char)*w);ok=cb_addn(b,&a,1)&&cb_add(b,w+1);}else if(ok)ok=cb_add(b,w);}if(ok)ok=cb_add(b,".");}
    free(s);return ok;
}
/* Long independent-clause sentences do not need a search through
 * hundreds of individual tokens. A semicolon preserves their single
 * sentence boundary; each component is itself a grammatical planner
 * result. Only pure word-count requests may use this operation. */
static bool long_count_sentence(const Knowledge *k,const CgPlan *p,size_t index,size_t words,ChatBuf *b){
    if(words<4||words>CG_LONG_WORDS||p->ni||p->ne||p->nt||*p->begin||p->position_set||p->per_word.set||p->whole[CG_CHARS].set||p->whole[CG_LETTERS].set)return false;
    size_t remain=words,part=0;bool ok=true;
    while(remain&&ok){
        size_t take=remain>15?10:remain;
        if(remain-take==1)take--;
        ChatBuf clause={0};ok=false;
        for(size_t trial=0;trial<16&&!ok;trial++){
            free(clause.s);clause=(ChatBuf){0};
            ok=sentence(k,p,index+part+trial,take,0,NULL,false,0,&clause);
        }
        if(ok&&part)ok=cb_add(b,"; ");
        if(ok){size_t n=strlen(clause.s);if(!n||clause.s[n-1]!='.')ok=false;else ok=cb_addn(b,clause.s,n-1);}
        free(clause.s);if(!ok)return false;remain-=take;part++;
    }
    return ok&&cb_add(b,".");
}
static size_t requested(CgRange r,size_t d,size_t cap){size_t n=r.set?(d<r.min?r.min:d>r.max?r.max:d):d;return n<=cap?n:0;}
/* Independent verifier over serialized output, not search internals. */
static bool terminal_surface(const char *s,size_t z){
    while(z){
        if(strchr("\"\')]",s[z-1])){z--;continue;}
        if(z>=3&&(!memcmp(s+z-3,"”",3)||!memcmp(s+z-3,"’",3)||!memcmp(s+z-3,"」",3)||!memcmp(s+z-3,"』",3))){z-=3;continue;}
        break;
    }
    return z&&strchr(".?!",s[z-1])!=NULL;
}
static bool verify_literal_paragraphs(const CgPlan*p,const char*s){
    size_t count=0;const char *a=s;
    if(!p->end_paragraph||!p->nt||p->ni||p->ne||p->per_sentence.set||p->per_word.set||*p->begin||p->whole[CG_LETTERS].set||p->whole[CG_CHARS].set||p->whole[CG_WORDS].set||p->whole[CG_SENTENCES].set)return false;
    for(size_t i=0;i<CG_MAX;i++)if(*p->sentence_position[i]||*p->position[i])return false;
    while(*a&&count<p->nt){
        const char *z=strstr(a,"\n\n");if(!z)z=a+strlen(a);
        size_t len=strlen(p->end[count]);const char *end=z;
        if(!terminal_surface(p->end[count],len)&&end>a&&end[-1]=='.')end--;
        if((size_t)(end-a)<len||memcmp(end-len,p->end[count],len))return false;
        const char *boundary=end-len;
        if(boundary>a&&(!isspace((unsigned char)boundary[-1])))return false;
        size_t sentences=1;for(const char*cur=a;cur<boundary;cur++)if(strchr(".?!",*cur)&&cur+1<boundary&&isspace((unsigned char)cur[1]))sentences++;
        if(!in(p->per_paragraph,sentences))return false;
        count++;a=*z?z+2:z;
    }
    return !*a&&count==p->nt&&in(p->whole[CG_PARAGRAPHS],count);
}
/* Independent lexical serialization check for single-sentence
 * requirements, including internal decimal/grouping punctuation and
 * Unicode lexical units. Punctuation between words is not a word. */
static bool lexeme_byte(unsigned char c){return isalnum(c)||c>=128;}
static bool lexical_internal(const unsigned char *p,const unsigned char *start){
    if(p==start||!lexeme_byte(p[-1])||!lexeme_byte(p[1]))return false;
    if(*p==',')return isdigit(p[-1])&&isdigit(p[1]);
    return strchr(".-/_",*p)!=NULL;
}
static bool verify_lexical_sentence(const CgPlan*p,const char*s){
    if(p->level!=CG_SENTENCE||p->nt||*p->begin||p->per_sentence.set||p->per_word.set||p->per_paragraph.set||
       p->whole[CG_CHARS].set||p->whole[CG_LETTERS].set||p->whole[CG_PARAGRAPHS].set)return false;
    for(size_t j=0;j<CG_MAX;j++)if(*p->sentence_position[j])return false;
    const unsigned char *a=(const unsigned char*)s;size_t n=0;uint32_t seen=0;bool done=false;
    while(*a){
        if(lexeme_byte(*a)){
            if(done)return false;
            const unsigned char *z=a+1;
            while(*z&&(lexeme_byte(*z)||lexical_internal(z,a)))z++;
            size_t len=(size_t)(z-a);if(len>=CG_TEXT)return false;
            char word[CG_TEXT];memcpy(word,a,len);word[len]=0;
            if(n<CG_MAX&&*p->position[n]&&strcmp(word,p->position[n]))return false;
            for(size_t j=0;j<p->ne;j++)if(eq(word,p->exclude[j]))return false;
            for(size_t j=0;j<p->ni;j++)if(!strcmp(word,p->include[j]))seen|=UINT32_C(1)<<j;
            n++;a=z;continue;
        }
        if(*a=='!'||*a=='?'||*a=='.'){if(done||!n)return false;done=true;}
        else if(*a=='\''||*a=='"'||*a=='\n')return false;
        a++;
    }
    for(size_t j=n;j<CG_MAX;j++)if(*p->position[j])return false;
    return done&&in(p->whole[CG_WORDS],n)&&in(p->whole[CG_SENTENCES],1)&&seen==((UINT32_C(1)<<p->ni)-1);
}
static bool verify(const CgPlan*p,const char*s){
    if(!*s)return false;
    if(verify_literal_paragraphs(p,s))return true;
    if((p->ni||p->position_set)&&verify_lexical_sentence(p,s))return true;
    if(p->level==CG_WORD){size_t z=strlen(s);if(!alpha_word(s)||!in(p->whole[CG_LETTERS],z)||!in(p->whole[CG_CHARS],z)||(p->ending&&s[z-1]!=p->ending))return false;for(size_t i=0;i<CG_MAX;i++)if(p->letters[i]&&(i>=z||s[i]!=p->letters[i]))return false;return true;}
    size_t total[CG_METRICS]={0},n=0,si=0,pi=0,ps=0;uint32_t seen=0;char word[CG_TEXT]={0},first[CG_TEXT]={0},last[CG_TEXT]={0};const char *sent=s,*paragraph=s;total[CG_PARAGRAPHS]=1;
    for(const char*a=s;;){unsigned char c=(unsigned char)*a;if(isalpha(c)||isdigit(c)||c=='\''||c=='-'){if(n+1==sizeof word)return false;word[n++]=(char)c;}else{
            if(n){word[n]=0;if(!in(p->per_word,n))return false;for(size_t j=0;j<p->ne;j++)if(eq(word,p->exclude[j]))return false;for(size_t j=0;j<p->ni;j++)if(!strcmp(word,p->include[j]))seen|=UINT32_C(1)<<j;if(si<CG_MAX&&*p->sentence_position[si]&&strcmp(word,p->sentence_position[si]))return false;
                if(!si)strcpy(first,word);
                strcpy(last,word);
                if(p->level==CG_SENTENCE&&total[CG_WORDS]<CG_MAX&&*p->position[total[CG_WORDS]]&&strcmp(word,p->position[total[CG_WORDS]]))return false;
                total[CG_WORDS]++;si++;n=0;}
            if(c=='.'||c=='?'||c=='!'){if(!si||!in(p->per_sentence,si))return false;if(*p->begin&&strcmp(first,p->begin))return false;
                if(p->nt&&!p->end_paragraph){size_t j=p->nt==1?0:total[CG_SENTENCES];if(j>=p->nt||strcmp(last,p->end[j]))return false;}
                for(size_t j=si;j<CG_MAX;j++)if(*p->sentence_position[j])return false;
                total[CG_SENTENCES]++;ps++;si=0;sent=a+1;}
            if(c=='\n'&&a[1]=='\n'){if(!in(p->per_paragraph,ps))return false;ps=0;if(p->nt&&p->end_paragraph){size_t j=pi;if(j>=p->nt)return false;size_t len=strlen(p->end[j]);const char*z=a;if(len&&!strchr(".?!",p->end[j][len-1])&&z>paragraph&&z[-1]=='.')z--;if((size_t)(z-paragraph)<len||memcmp(z-len,p->end[j],len))return false;}pi++;total[CG_PARAGRAPHS]++;paragraph=a+2;a++;total[CG_CHARS]++;}
        }
        if(!c)break;
        total[CG_CHARS]++;if(isalpha(c))total[CG_LETTERS]++;a++;
    }(void)sent;if(si||!in(p->per_paragraph,ps))return false;
    if(p->nt&&p->end_paragraph){if(pi>=p->nt)return false;size_t len=strlen(p->end[pi]),plen=strlen(paragraph);if(len&&!strchr(".?!",p->end[pi][len-1])&&plen&&paragraph[plen-1]=='.')plen--;if(plen<len||memcmp(paragraph+plen-len,p->end[pi],len))return false;}
    if(p->nt&&p->nt!=1&&(p->end_paragraph?total[CG_PARAGRAPHS]:total[CG_SENTENCES])!=p->nt)return false;
    if(p->level==CG_SENTENCE&&total[CG_SENTENCES]!=1)return false;
    if(p->level==CG_PARAGRAPH&&total[CG_PARAGRAPHS]!=1)return false;
    for(size_t j=0;j<CG_METRICS;j++)if(!in(p->whole[j],total[j]))return false;
    for(size_t j=total[CG_WORDS];j<CG_MAX;j++)if(*p->position[j])return false;
    return seen==((UINT32_C(1)<<p->ni)-1);
}
/* Literal terminal tokens may be names, abbreviations, numerical
 * expressions or Unicode words. Treat internal punctuation as a lexical
 * boundary only if it is not between alphanumeric code points. This
 * alternate realization has no implicit lexical or topical requirements. */
static bool terminal_token(const char *w){
    if(!*w)return false;
    for(const unsigned char *a=(const unsigned char*)w;*a;a++){
        if(isalnum(*a)||*a>=128)continue;
        if(a==(const unsigned char*)w||!a[1]||!strchr(".',/-_",*a))return false;
        if(!(isalnum(a[-1])||a[-1]>=128)||!(isalnum(a[1])||a[1]>=128))return false;
    }
    return true;
}
static bool terminal_sequence_plan(const CgPlan *p){
    if(p->level!=CG_PARAGRAPH||!p->nt||p->end_paragraph||p->ni||p->ne||
       *p->begin||p->per_sentence.set||p->per_word.set||p->per_paragraph.set||
       p->whole[CG_WORDS].set||p->whole[CG_CHARS].set||p->whole[CG_LETTERS].set||p->whole[CG_PARAGRAPHS].set)return false;
    for(size_t j=0;j<CG_MAX;j++)if(*p->position[j]||*p->sentence_position[j])return false;
    for(size_t i=0;i<p->nt;i++)if(!terminal_token(p->end[i]))return false;
    return in(p->whole[CG_SENTENCES],p->nt);
}
static bool verify_terminal_sequence(const CgPlan *p,const char *s){
    if(!terminal_sequence_plan(p))return false;
    const char *start=s;
    for(size_t i=0;i<p->nt;i++){
        const char *end=strchr(start,'!');
        if(!end)return false;
        size_t len=strlen(p->end[i]);
        if((size_t)(end-start)<=len||*(end-len-1)!=' '||memcmp(end-len,p->end[i],len))return false;
        for(const char *q=start;q<end-len;q++)if(*q=='!'||*q=='?'||*q=='.'||*q=='\n')return false;
        start=end+1;
        if(i+1<p->nt){if(*start!=' ')return false;start++;}
    }
    return !*start;
}
static bool terminal_sequence(const CgPlan *p,ChatBuf *b){
    if(!terminal_sequence_plan(p))return false;
    const char *const lead[]={"We found a note with the word ","The message mentioned ","The next entry contained ","A document referred to ","The label read "};
    bool ok=true;
    for(size_t i=0;i<p->nt&&ok;i++){
        if(i)ok=cb_add(b," ");
        if(ok)ok=cb_fmt(b,"%s%s!",lead[i%(sizeof lead/sizeof *lead)],p->end[i]);
    }
    return ok&&verify_terminal_sequence(p,b->s);
}
/* When the request delegates the topic and only requires mentioning
 * literal words, a metalinguistic sentence can contain even unfamiliar
 * terms without making an unsupported assertion about their meanings.
 * This is a grammatical coordinated NP, not an output of naked tokens. */
static bool mention_sentence(const CgPlan *p,ChatBuf *b){
    if(p->level!=CG_SENTENCE||!p->ni||p->nt||p->position_set||*p->begin)return false;
    for(size_t i=0;i<p->ni;i++){
        const char *w=p->include[i];if(!allowed(p,w))return false;
        if(!terminal_token(w)){for(size_t j=0;w[j];j++)if(!isalnum((unsigned char)w[j])&&w[j]!='-'&&w[j]!='\'')return false;}
    }
    bool ok=cb_add(b,p->ni==1?"The term ":"The terms ");
    for(size_t i=0;i<p->ni&&ok;i++){
        if(i)ok=cb_add(b,i+1==p->ni?" and ":", ");
        if(ok)ok=cb_add(b,p->include[i]);
    }
    if(ok)ok=cb_add(b,p->ni==1?" appears in this example.":" appear in this example.");
    return ok&&verify(p,b->s);
}
bool constrained_construct(const Knowledge*k,const char*input,char**result,bool*recognized){
    *result=NULL;*recognized=false;if(strlen(input)>32768)return true;CgTokens*t=calloc(1,sizeof(*t));CgPlan*p=calloc(1,sizeof(*p));if(!t||!p){free(t);free(p);return false;}
    bool valid=tokenise(input,t)&&parse(t,p);
    if(valid&&p->end_paragraph&&p->nt&&p->whole[CG_PARAGRAPHS].set&&!in(p->whole[CG_PARAGRAPHS],p->nt))valid=false;
    if(valid&&p->end_paragraph&&p->nt==1&&strstr(input,"respectively")&&
       (!p->whole[CG_PARAGRAPHS].set||p->whole[CG_PARAGRAPHS].min>1)){
        /* A plural parallel-list instruction cannot be silently reduced to
           one operand simply because its delimiter was also literal text. */
        CgPlan *other=calloc(1,sizeof(*other));if(!other){free(t);free(p);return false;}
        if(alternate_parse(input,t,other)&&other->end_paragraph&&other->nt>1)*p=*other;
        free(other);
    }
    if(!valid&&t->n){size_t lead=eq(t->t[0].text,"please")?1:0;const char *head=lead<t->n?t->t[lead].text:"";if(eq(head,"generate")||eq(head,"write")||eq(head,"create")||eq(head,"compose")||eq(head,"produce"))valid=alternate_parse(input,t,p);}free(t);if(!valid){free(p);return true;}*recognized=true;
    if(p->invalid){free(p);return true;}
    bool ok=true;ChatBuf b={0};
    bool opaque_include=false;for(size_t j=0;j<p->ni;j++)if(!alpha_word(p->include[j]))opaque_include=true;
    if(opaque_include){ChatBuf mention={0};if(mention_sentence(p,&mention)){*result=cb_take(&mention);free(mention.s);free(p);return true;}free(mention.s);}
    if(p->level==CG_WORD){size_t min=1,max=127;for(int j=0;j<2;j++)if(p->whole[j].set){if(p->whole[j].min>min)min=p->whole[j].min;if(p->whole[j].max<max)max=p->whole[j].max;}
        for(size_t j=0;j<CG_MAX;j++)if(p->letters[j]&&j+1>min)min=j+1;
        if(!p->ni&&!p->ne&&!p->nt&&!*p->begin&&!p->per_sentence.set&&!p->per_word.set&&!p->whole[CG_SENTENCES].set&&!p->whole[CG_WORDS].set&&!p->whole[CG_PARAGRAPHS].set&&min<=max){char *s=NULL;ok=lexicon_spelling(k->lexicon,min,max,p->letters,p->ending,&s);if(ok&&s){size_t z=strlen(s);for(size_t j=0;j<z;j++)if(p->letters[j]&&isupper((unsigned char)p->letters[j]))s[j]=(char)toupper((unsigned char)s[j]);if(p->ending&&isupper((unsigned char)p->ending))s[z-1]=(char)toupper((unsigned char)s[z-1]);}
            if(ok&&s&&verify(p,s))*result=s;else free(s);}
    }else{
        size_t paragraphs=p->level==CG_PASSAGE?requested(p->whole[CG_PARAGRAPHS],p->end_paragraph&&p->nt?p->nt:2,24):1;
        size_t per=requested(p->per_paragraph,3,48);
        size_t count=p->level==CG_SENTENCE?1:requested(p->whole[CG_SENTENCES],!p->end_paragraph&&p->nt>1?p->nt:paragraphs*per,96);
        if(paragraphs&&count>=paragraphs){for(size_t i=0;i<count&&ok;i++){
            size_t group=i*paragraphs/count;bool last=i+1==count||(i+1)*paragraphs/count!=group;
            const char*end=NULL;if(!p->end_paragraph&&p->nt){size_t j=p->nt==1?0:i;if(j>=p->nt){ok=false;break;}end=p->end[j];}
            if(i){ok=cb_add(&b,group!=(i-1)*paragraphs/count?"\n\n":" ");if(!ok)break;}
            if(p->end_paragraph&&last&&p->nt){if(group>=p->nt){ok=false;break;}const char*e=p->end[group];size_t z=strlen(e);if(!z){ok=false;break;}ok=cb_add(&b,e);if(ok&&!terminal_surface(e,z))ok=cb_add(&b,".");continue;}
            CgRange wr=p->level==CG_SENTENCE&&p->whole[CG_WORDS].set?p->whole[CG_WORDS]:p->per_sentence;size_t max_words=!p->ni&&!p->ne&&!p->nt&&!*p->begin&&!p->position_set&&!p->per_word.set&&!p->whole[CG_CHARS].set&&!p->whole[CG_LETTERS].set&&count<=8?CG_LONG_WORDS:CG_SENT;
            size_t w=requested(wr,p->ni?12:8,max_words);
            for(size_t j=0;j<CG_MAX;j++)if(((p->level==CG_SENTENCE&&*p->position[j])||*p->sentence_position[j])&&j+1>w)w=j+1;
            size_t target=p->level==CG_SENTENCE&&p->whole[CG_CHARS].set?requested(p->whole[CG_CHARS],60,4096):0;
            if(target&&!wr.set){w=(target+3)/6;if(w<2)w=2;}
            if(!w){ok=false;break;}
            uint32_t need=i==0?(UINT32_C(1)<<p->ni)-1:0;bool made=false;
            for(size_t step=0;step<CG_SENT&&!made;step++){size_t choices[]={w+step,w>step?w-step:0};for(size_t q=0;q<(step?2u:1u)&&!made;q++)if(choices[q]>=2&&choices[q]<=max_words&&in(wr,choices[q])){
                ChatBuf v={0};
                if(choices[q]<=128)made=sentence(k,p,i,choices[q],target,end,p->level==CG_SENTENCE,need,&v);
                if(!made&&!end&&!target&&!need){free(v.s);v=(ChatBuf){0};made=long_count_sentence(k,p,i,choices[q],&v);}
                if(!made&&choices[q]>128&&choices[q]<=CG_SENT){free(v.s);v=(ChatBuf){0};made=sentence(k,p,i,choices[q],target,end,p->level==CG_SENTENCE,need,&v);}
                if(made&&end&&terminal_sequence_plan(p)&&v.n&&v.s[v.n-1]=='.'){
                    size_t z=strlen(end);
                    if(z<=3||(z<=5&&isupper((unsigned char)end[0])))v.s[v.n-1]='!';
                }
                if(made)ok=cb_add(&b,v.s);
                free(v.s);if(!ok)break;
            }if(step>8)break;}
            if(!made&&end&&!target&&!wr.set&&!p->per_word.set&&!p->ni&&!p->ne&&!*p->begin){
                bool token=true;for(const unsigned char *z=(const unsigned char*)end;*z;z++)if(!isalnum(*z)&&*z!='-'&&*z!='\''&&*z<128)token=false;
                if(token){size_t n=strlen(end);made=cb_fmt(&b,"The final word is %s%s",end,n<=3||(n<=5&&isupper((unsigned char)end[0]))?"!":".");}
            }
            if(!made)ok=false;
        }if(ok&&b.s&&verify(p,b.s))*result=cb_take(&b);}
        if(!*result&&p->nt){ChatBuf terminal={0};if(terminal_sequence(p,&terminal))*result=cb_take(&terminal);free(terminal.s);}
        if(!*result&&p->ni){ChatBuf mentions={0};if(mention_sentence(p,&mentions))*result=cb_take(&mentions);free(mentions.s);}
        /* Search exhaustion is an unresolved request, not an API failure. */
        ok=true;
    }
    free(b.s);free(p);return ok;
}
