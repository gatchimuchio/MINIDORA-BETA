/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include <errno.h>
#include <float.h>
typedef struct {const char *p;bool error;size_t depth,operations;} Expr;
static void skip(Expr *e){while(isspace((unsigned char)*e->p))e->p++;}
static long double expression(Expr *e);
static long double guarded(Expr *e,long double x){if(!isfinite(x)||fabsl(x)>1e300L)e->error=true;return x;}
static bool consume(Expr *e,char c){skip(e);if(*e->p==c){e->p++;return true;}return false;}
static long double primary(Expr *e){
    if(e->error||e->depth>=64||e->operations++>=2048){e->error=true;return 0;}e->depth++;
    skip(e);long double v=0;
    if(consume(e,'(')){v=expression(e);if(!consume(e,')'))e->error=true;}
    else if(!strncmp(e->p,"sqrt",4)){e->p+=4;if(!consume(e,'('))e->error=true;v=expression(e);if(!consume(e,')')||v<0)e->error=true;v=sqrtl(v);}
    else if(!strncmp(e->p,"abs",3)){e->p+=3;if(!consume(e,'('))e->error=true;v=expression(e);if(!consume(e,')'))e->error=true;v=fabsl(v);}
    else if(!strncmp(e->p,"pi",2)){e->p+=2;v=acosl(-1);}
    else{char *end=NULL;errno=0;v=strtold(e->p,&end);if(end==e->p||errno==ERANGE)e->error=true;else e->p=end;}
    e->depth--;return guarded(e,v);
}
static long double unary(Expr *e);
static long double power(Expr *e){
    long double a=primary(e);if(consume(e,'^')){if(e->error||e->depth>=64){e->error=true;return 0;}e->depth++;long double b=unary(e);e->depth--;a=guarded(e,powl(a,b));}return a;
}
static long double unary(Expr *e){
    if(e->depth>=64){e->error=true;return 0;}
    if(consume(e,'+')){e->depth++;long double x=unary(e);e->depth--;return x;}
    if(consume(e,'-')){e->depth++;long double x=-unary(e);e->depth--;return x;}
    long double v=power(e);if(consume(e,'%'))v/=100.0L;return v;
}
static long double term(Expr *e){
    long double a=unary(e);for(;;){if(consume(e,'*'))a=guarded(e,a*unary(e));else if(consume(e,'/')){long double b=unary(e);if(b==0){e->error=true;return 0;}a=guarded(e,a/b);}else return a;if(e->error)return 0;}
}
static long double expression(Expr *e){
    long double a=term(e);for(;;){if(consume(e,'+'))a=guarded(e,a+term(e));else if(consume(e,'-'))a=guarded(e,a-term(e));else return a;if(e->error)return 0;}
}
typedef struct {const char *name;const char *dimension;long double scale,offset;} Unit;
static const Unit units[]={
    {"mm","length",.001L,0},{"cm","length",.01L,0},{"m","length",1,0},{"km","length",1000,0},
    {"in","length",.0254L,0},{"ft","length",.3048L,0},{"mile","length",1609.344L,0},
    {"g","mass",.001L,0},{"kg","mass",1,0},{"t","mass",1000,0},{"lb","mass",.45359237L,0},
    {"ml","volume",.001L,0},{"l","volume",1,0},{"L","volume",1,0},{"m3","volume",1000,0},
    {"ms","time",.001L,0},{"s","time",1,0},{"min","time",60,0},{"h","time",3600,0},{"day","time",86400,0},
    {"Pa","pressure",1,0},{"kPa","pressure",1000,0},{"MPa","pressure",1000000,0},{"bar","pressure",100000,0},
    {"W","power",1,0},{"kW","power",1000,0},{"MW","power",1000000,0},
    {"J","energy",1,0},{"kJ","energy",1000,0},{"Wh","energy",3600,0},{"kWh","energy",3600000,0},
    {"C","temperature",1,273.15L},{"K","temperature",1,0},{"F","temperature",5.0L/9.0L,255.372222222222222222L},
    {"m/s","speed",1,0},{"km/h","speed",1.0L/3.6L,0}};
static const Unit *find_unit(const char *s){for(size_t i=0;i<sizeof(units)/sizeof(*units);i++)if(!strcmp(s,units[i].name))return &units[i];return NULL;}
/* Shared dimensional normalization for both conversion and deliberation.
 * Unknown units remain opaque; callers may compare only identical spellings.
 * The original text is not rewritten or discarded. */
bool quantity_base(const char *unit,long double value,const char **dimension,long double *base){
    static const struct {const char *alias,*name;} aliases[]={
        {"時間","h"},{"分","min"},{"秒","s"},{"ミリ秒","ms"},{"日","day"},
        {"hours","h"},{"hour","h"},{"minutes","min"},{"minute","min"},{"seconds","s"},{"second","s"},{"days","day"},
        {"キログラム","kg"},{"グラム","g"},{"メートル","m"},{"センチメートル","cm"},{"ミリメートル","mm"},
        {"キロメートル","km"},{"リットル","L"},{"ミリリットル","ml"},{"℃","C"},{"℉","F"}
    };
    const Unit *u=find_unit(unit);
    for(size_t i=0;!u&&i<sizeof(aliases)/sizeof(*aliases);i++)if(!strcmp(unit,aliases[i].alias))u=find_unit(aliases[i].name);
    if(!u)return false;
    *dimension=u->dimension;
    *base=value*u->scale+u->offset;
    return isfinite(*base);
}
/* Shared scalar observation contract. Exact dimensions are converted
 * before comparison; unknown simple units are opaque and match only
 * identical spelling. Qualifiers/ranges are not exact measurements. */
bool quantity_read(const char *s,long double *v,char **unit){
    *unit=NULL;char *z=NULL;errno=0;long double x=strtold(s,&z);
    if(z==s||errno==ERANGE||!isfinite(x))return false;
    char *u=chat_trim(z);if(!u)return false;
    const char *dimension=NULL;long double base=0;bool known=quantity_base(u,x,&dimension,&base);
    const char *const bad[]={"から","まで","以上","以下","程度","くらい","約","～","〜","より","だと","です","である","or ","and "," to ","about ","approximately","estimated","not ","if "," per ","±","未満","超","可能性","かもしれ"};
    bool valid=strlen(u)<=24;
    for(size_t i=0;i<sizeof(bad)/sizeof(*bad);i++)if(chat_contains(u,bad[i]))valid=false;
    /* Permit opaque single unit tokens (e.g. V, USD, 個, %) but no prose,
       another number, sign, mathematical expression, or date separator. */
    if(valid&&!known){
        for(const unsigned char *p=(const unsigned char*)u;*p;p++){
            if(*p<128&&!(isalpha(*p)||*p=='%'||*p=='/')){valid=false;break;}
        }
        if(*u=='/'||(*u&&u[strlen(u)-1]=='/'))valid=false;
    }
    if(!valid){free(u);return false;}*v=x;*unit=u;return true;
}
bool quantity_order(long double a,const char *au,long double b,const char *bu,int *order,long double *delta,const char **delta_unit){
    if(!au||!bu||!isfinite(a)||!isfinite(b))return false;
    const char *unit=au;
    if(strcmp(au,bu)){
        const char *ad=NULL,*bd=NULL;long double av=0,bv=0;
        if(!quantity_base(au,a,&ad,&av)||!quantity_base(bu,b,&bd,&bv)||strcmp(ad,bd)||!isfinite(av)||!isfinite(bv))return false;
        static const struct {const char *dimension,*unit;} bases[]={{"length","m"},{"mass","kg"},{"volume","L"},{"time","s"},{"pressure","Pa"},{"power","W"},{"energy","J"},{"temperature","K"},{"speed","m/s"}};
        unit=NULL;for(size_t i=0;i<sizeof(bases)/sizeof(*bases);i++)if(!strcmp(ad,bases[i].dimension)){unit=bases[i].unit;break;}
        if(!unit)return false;
        a=av;b=bv;
        long double tolerance=8*LDBL_EPSILON*fmaxl(fabsl(a),fabsl(b));
        if(fabsl(a-b)<=tolerance){*order=0;if(delta)*delta=0;if(delta_unit)*delta_unit=unit;return true;}
    }
    *order=(a>b)-(a<b);
    if(delta){*delta=fabsl(a-b);if(!isfinite(*delta))return false;}
    if(delta_unit)*delta_unit=unit;
    return true;
}
static bool replace_owned(char **s,const char *a,const char *b){char *n=chat_replace(*s,a,b);if(!n)return false;free(*s);*s=n;return true;}
/* The calculator receives only an operand after a positive outer
 * request shell. The existing arithmetic/conversion parser must still
 * consume the complete normalized expression; no prose operand may
 * be partially evaluated as a successful calculation. */
static bool calculation_prefix(const char *s,const char *prefix){
    while(*prefix){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*prefix++))return false;}return true;
}
static char *normalize(const char *text){
    while(isspace((unsigned char)*text))text++;
    const char *const shells[]={"what is ","what's ","what’s ","how much is ","calculate ","compute ","evaluate "};
    for(size_t i=0;i<sizeof shells/sizeof *shells;i++)if(calculation_prefix(text,shells[i])){text+=strlen(shells[i]);break;}
    char *s=chat_dup(text);if(!s)return NULL;
    const char *pairs[][2]={{"０","0"},{"１","1"},{"２","2"},{"３","3"},{"４","4"},{"５","5"},{"６","6"},{"７","7"},{"８","8"},{"９","9"},
      {"＋","+"},{"－","-"},{"−","-"},{"×","*"},{"÷","/"},{"＊","*"},{"／","/"},{"％","%"},{"（","("},{"）",")"},{"．","."},
      {"足す","+"},{"プラス","+"},{"引く","-"},{"マイナス","-"},{"かける","*"},{"掛ける","*"},{"割る","/"},{"の何パーセント","%"},
      {"キロメートル","km"},{"センチメートル","cm"},{"ミリメートル","mm"},{"メートル","m"},{"キログラム","kg"},{"グラム","g"},
      {"ミリリットル","ml"},{"リットル","l"},{"時間","h"},{"分","min"},{"秒","s"},{"℃","C"},{"℉","F"},{"ケルビン","K"},
      {"を計算してください",""},{"を計算して",""},{"計算して",""},{"計算：",""},{"計算:",""},{"calculate ",""},{"Calculate ",""},
      {"は何","は"},{"はいくつ",""},{"になる",""},{"ですか",""},{"いくつ",""},{"？",""},{"?",""},{"。",""},{"　"," "}};
    for(size_t i=0;i<sizeof(pairs)/sizeof(*pairs);i++)if(!replace_owned(&s,pairs[i][0],pairs[i][1])){free(s);return NULL;}
    char *r=chat_trim(s);free(s);return r;
}
static bool conversion(char *s,Evidence *ev){
    char *p=s;while(isspace((unsigned char)*p))p++;
    if(!strncmp(p,"convert ",8))p+=8;
    char *end=NULL;long double value=strtold(p,&end);if(end==p||!isfinite(value))return false;
    while(isspace((unsigned char)*end))end++;
    const char *seps[]={" to "," in ","を","から"," → ","->","は"};char *sep=NULL;size_t w=0;
    for(size_t i=0;i<7;i++)if((sep=strstr(end,seps[i]))){w=strlen(seps[i]);break;}
    if(!sep)return false;
    char *x0=chat_slice(end,(size_t)(sep-end)),*x=x0?chat_trim(x0):NULL,*y=chat_trim(sep+w);free(x0);
    if(!x||!y){free(x);free(y);return false;}
    const char *tails[]={"に換算して","に換算","に変換して","に変換","に","で","換算"};
    for(size_t i=0;i<7;i++){char *t=strstr(y,tails[i]);if(t)*t=0;}
    if(!strncmp(y,"何",3))memmove(y,y+3,strlen(y+3)+1);
    const Unit *a=find_unit(x),*b=find_unit(y);bool ok=false;
    if(a&&b&&!strcmp(a->dimension,b->dimension)){
        long double z=(value*a->scale+a->offset-b->offset)/b->scale;
        if(isfinite(z)){
            char answer[160];snprintf(answer,sizeof(answer),"%.15Lg %s",z,b->name);
            ChatBuf trace={0};cb_fmt(&trace,"%.15Lg %s; base = value × %.15Lg + %.15Lg; target = (base - %.15Lg) / %.15Lg = %s",
                value,a->name,a->scale,a->offset,b->offset,b->scale,answer);
            char *doc=cb_take(&trace);ok=doc&&evidence_add(ev,answer,"単位換算（次元・係数）",doc,"SI-v1");free(doc);
        }
    }free(x);free(y);return ok;
}
bool calculation(const char *text,Evidence *ev){
    char *s=normalize(text);if(!s)return false;
    if(conversion(s,ev)){free(s);return true;}
    size_t sl=strlen(s);if(sl>=3&&!strcmp(s+sl-3,"は"))s[sl-3]=0;
    /* Recognize numeric percent-of in Japanese rather than treating の as a
     * general multiplication operator. */
    char *p=strstr(s,"の"),*percent=strchr(s,'%');
    if(p&&percent&&p<percent){char *left=chat_slice(s,(size_t)(p-s)),*right=chat_trim(p+3);if(left&&right){ChatBuf b={0};cb_fmt(&b,"(%s)*(%s)",left,right);char *z=cb_take(&b);if(z){free(s);s=z;}}free(left);free(right);}
    /* trailing = is a question delimiter; not an equality assertion */
    size_t n=strlen(s);if(n&&s[n-1]=='=')s[n-1]=0;
    Expr expr={s,false,0,0};long double result=expression(&expr);skip(&expr);
    bool ok=!expr.error&&!*expr.p&&isfinite(result);
    if(ok){
        if(result==0)result=0;
        char val[160];snprintf(val,sizeof(val),"%.15Lg",result);
        ChatBuf b={0};cb_fmt(&b,"%s = %s (finite arithmetic; precedence and parentheses applied)",s,val);char *doc=cb_take(&b);
        ok=doc&&evidence_add(ev,val,"数式評価（C計算）",doc,"arithmetic-v1");free(doc);
    }free(s);return ok;
}
typedef struct {char *text;size_t index,score;bool anchor;} Sentence;
static size_t char_len(const char *p){unsigned char c=(unsigned char)*p;return c<128?1:c<224?2:c<240?3:4;}
static int rank_sentence(const void *a,const void *b){
    const Sentence *x=a,*y=b;
    if(x->anchor!=y->anchor)return x->anchor?-1:1;
    if(x->score!=y->score)return x->score>y->score?-1:1;
    return (x->index>y->index)-(x->index<y->index);
}
static int order_sentence(const void *a,const void *b){const Sentence *x=a,*y=b;return (x->index>y->index)-(x->index<y->index);}
/* For long documents, build a bounded exact-token document-frequency index
 * rather than repeatedly searching every sentence for every token. */
typedef struct {const char *start;size_t len,hash,count,last;} WordFrequency;
static unsigned char token_fold(unsigned char c){return c>='A'&&c<='Z'?(unsigned char)(c+32):c;}
static size_t token_length(const char *p){
    size_t n=0;
    if((unsigned char)*p<128&&isalnum((unsigned char)*p)){
        while(p[n]&&(unsigned char)p[n]<128&&isalnum((unsigned char)p[n]))n++;
    }else if((unsigned char)*p>=128){
        n=char_len(p);if(p[n]&&(unsigned char)p[n]>=128)n+=char_len(p+n);
    }
    return n;
}
static WordFrequency *frequency(WordFrequency *table,size_t cap,const char *p,size_t len){
    size_t hash=(size_t)2166136261u;
    for(size_t i=0;i<len;i++)hash=(hash^token_fold((unsigned char)p[i]))*(size_t)16777619u;
    size_t slot=hash&(cap-1);
    for(size_t probe=0;probe<cap;probe++,slot=(slot+1)&(cap-1)){
        WordFrequency *w=&table[slot];
        if(!w->start){*w=(WordFrequency){p,len,hash,0,SIZE_MAX};return w;}
        if(w->hash!=hash||w->len!=len)continue;
        size_t j=0;while(j<len&&token_fold((unsigned char)p[j])==token_fold((unsigned char)w->start[j]))j++;
        if(j==len)return w;
    }
    return NULL;
}
static bool rank_long(Sentence *s,size_t n,size_t bytes){
    size_t cap=16;while(cap<bytes)cap*=2;
    WordFrequency *table=calloc(cap,sizeof(*table));if(!table)return false;
    bool ok=true;
    for(size_t pass=0;pass<2&&ok;pass++)for(size_t i=0;i<n&&ok;i++){
        const char *p=s[i].text;
        while(*p){
            size_t len=token_length(p);
            if(len>=3){
                WordFrequency *w=frequency(table,cap,p,len);
                if(!w){ok=false;break;}
                if(pass==0&&w->last!=i){w->last=i;w->count++;}
                else if(pass==1)s[i].score+=w->count-1;
            }
            p+=len?len:1;
        }
    }
    free(table);if(ok)s[0].score+=2;return ok;
}
bool summary_document(const char *text,char **candidate){
    *candidate=NULL;
    if(!text||!*text||!chat_utf8(text)||strlen(text)>CHAT_DOCUMENT_MAX)return true;
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t n=lang_sentences(text,parts,CHAT_DOCUMENT_SEGMENTS);if(!n){free(parts);return true;}
    Sentence *s=calloc(n,sizeof(*s));size_t anchors=0;bool ok=s!=NULL;
    bool long_input=strlen(text)>CHAT_TEXT_MAX||n>128;
    for(size_t i=0;i<n&&ok;i++){
        s[i]=(Sentence){parts[i],i,0,discourse_anchor(parts[i])};if(s[i].anchor)anchors++;
        if(long_input)continue;
        size_t score=0;const char *line=parts[i];
        for(size_t j=0;line[j]&&ok;){
            size_t len=token_length(line+j);
            if(len>=3){
                char *token=chat_slice(line+j,len);if(!token){ok=false;break;}
                for(size_t k=0;k<n;k++)if(k!=i&&chat_contains(parts[k],token))score++;
                free(token);
            }
            j+=len?len:1;
        }
        s[i].score=score+(i==0?2:0);
    }
    if(ok&&long_input)ok=rank_long(s,n,strlen(text));
    if(ok){
        qsort(s,n,sizeof(*s),rank_sentence);
        size_t keep=n<3?n:3;if(anchors>keep)keep=anchors;
        qsort(s,keep,sizeof(*s),order_sentence);
        ChatBuf b={0};
        for(size_t i=0;i<keep;i++){if(i)cb_add(&b,"\n");cb_add(&b,s[i].text);}
        *candidate=cb_take(&b);ok=*candidate!=NULL;
    }
    for(size_t i=0;i<n;i++)free(parts[i]);
    free(parts);free(s);return ok;
}
bool summarize(const char *text,Evidence *ev){
    char *candidate=NULL;
    bool ok=summary_document(text,&candidate);
    if(ok&&candidate)ok=evidence_add(ev,candidate,"提示原文からの役割保全型抽出",text,"extract-v2");
    free(candidate);return ok;
}
