/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include <limits.h>
typedef struct {char key[128];unsigned lang,pos;LexSenses senses;} LexCache;
#define LEX_CACHE 256u
typedef struct {char *word;uint32_t id;} MlEntry;
typedef struct {MlEntry *entries,**by_id;size_t n;bool attempted,valid;} MlMap;
struct Lexicon {LexCache cache[LEX_CACHE];FILE *f,*spelling,*spelling_extended;uint32_t nw,ns,ne,nm,np;uint64_t word,syn,edge,member,pool;char *directory;MlMap ml[LEX_LANG_COUNT-2];};
static bool bytes(Lexicon*l,uint64_t at,void *out,size_t n){
    return l&&at<=(uint64_t)LONG_MAX&&fseek(l->f,(long)at,SEEK_SET)==0&&fread(out,1,n,l->f)==n;
}
static uint32_t read32(const unsigned char*b){
    return (uint32_t)b[0]|((uint32_t)b[1]<<8)|((uint32_t)b[2]<<16)|((uint32_t)b[3]<<24);
}
static bool row(Lexicon*l,uint64_t offset,uint32_t index,unsigned n,uint32_t*out){
    unsigned char raw[16];if(n>4||!bytes(l,offset+(uint64_t)index*n*4,raw,n*4))return false;
    for(unsigned i=0;i<n;i++)out[i]=read32(raw+i*4);
    return true;
}
static bool string_at(Lexicon*l,uint32_t off,char*out,size_t cap){
    if(!l||off>=l->np||!cap)return false;
    uint64_t at=l->pool+off;
    if(at>(uint64_t)LONG_MAX||fseek(l->f,(long)at,SEEK_SET))return false;
    size_t max=(size_t)(l->np-off);if(max>cap)max=cap;
    for(size_t i=0;i<max;i++){int c=fgetc(l->f);if(c==EOF)return false;out[i]=(char)c;if(!c)return chat_utf8(out);}
    out[0]=0;return false;
}
Lexicon *lexicon_open(const char *vocabulary_path){
    if(!vocabulary_path)return NULL;
    const char *slash=strrchr(vocabulary_path,'/'),*back=strrchr(vocabulary_path,'\\');
    if(back&&(!slash||back>slash))slash=back;
    ChatBuf path={0};if(slash)cb_addn(&path,vocabulary_path,(size_t)(slash-vocabulary_path)+1);
    cb_add(&path,"lexicon.bin");char *name=cb_take(&path);if(!name)return NULL;
    FILE*f=chat_fopen(name,"rb");free(name);if(!f)return NULL;
    Lexicon*l=calloc(1,sizeof(*l));if(!l){fclose(f);return NULL;}l->f=f;
    l->directory=slash?chat_slice(vocabulary_path,(size_t)(slash-vocabulary_path)+1):chat_dup("");
    if(!l->directory){lexicon_close(l);return NULL;}
    unsigned char h[28];
    if(!bytes(l,0,h,sizeof(h))||memcmp(h,"MDLEX001",8)){lexicon_close(l);return NULL;}
    l->nw=read32(h+8);l->ns=read32(h+12);l->ne=read32(h+16);l->nm=read32(h+20);l->np=read32(h+24);
    l->word=28;l->syn=l->word+(uint64_t)l->nw*16;l->edge=l->syn+(uint64_t)l->ns*12;
    l->member=l->edge+(uint64_t)l->ne*12;l->pool=l->member+(uint64_t)l->nm*8;
    uint64_t end=l->pool+l->np;
    if(!l->nw||!l->ns||l->nm!=l->nw||!l->np||end>128u*1024u*1024u||fseek(f,0,SEEK_END)||ftell(f)!=(long)end){lexicon_close(l);return NULL;}
    ChatBuf spelling={0};if(slash)cb_addn(&spelling,vocabulary_path,(size_t)(slash-vocabulary_path)+1);
    cb_add(&spelling,"spelling-enable.bin");char *sp=cb_take(&spelling);
    if(sp){l->spelling=chat_fopen(sp,"rb");free(sp);}
    ChatBuf extra={0};if(slash)cb_addn(&extra,vocabulary_path,(size_t)(slash-vocabulary_path)+1);
    cb_add(&extra,"spelling-yawl.bin");char *ep=cb_take(&extra);
    if(ep){l->spelling_extended=chat_fopen(ep,"rb");free(ep);}
    return l;
}
static void ml_free(MlMap *m){for(size_t i=0;i<m->n;i++)free(m->entries[i].word);free(m->entries);free(m->by_id);*m=(MlMap){0};}
void lexicon_close(Lexicon*l){if(l){fclose(l->f);if(l->spelling)fclose(l->spelling);if(l->spelling_extended)fclose(l->spelling_extended);for(size_t j=0;j<LEX_LANG_COUNT-2;j++)ml_free(l->ml+j);free(l->directory);free(l);}}
static int ml_compare_id(const void *a,const void *b){
    const MlEntry *x=*(MlEntry*const*)a,*y=*(MlEntry*const*)b;
    return x->id==y->id?strcmp(x->word,y->word):x->id<y->id?-1:1;
}
/* Optional, locally installed indexes are loaded only for requested
 * language coordinates. Corruption fails closed, not as a lookup miss
 * in a different language. */
static MlMap *ml_open(Lexicon *l,unsigned lang){
    if(!l||lang<2||lang>=LEX_LANG_COUNT)return NULL;
    MlMap *m=l->ml+lang-2;if(m->attempted)return m->valid?m:NULL;
    m->attempted=true;
    static const char *const codes[]={"fra","ita","por","spa","rus","hin","cmn"};
    ChatBuf path={0};cb_fmt(&path,"%slexicon-%s.bin",l->directory,codes[lang-2]);char *name=cb_take(&path);
    if(!name)return NULL;
    FILE *f=chat_fopen(name,"rb");free(name);if(!f)return NULL;
    unsigned char h[12];bool ok=fread(h,1,sizeof h,f)==sizeof h&&!memcmp(h,"MDMLX001",8);
    size_t n=ok?read32(h+8):0;if(!n||n>500000)ok=false;
    if(ok){m->entries=calloc(n,sizeof *m->entries);m->by_id=calloc(n,sizeof *m->by_id);ok=m->entries&&m->by_id;}
    char word[513]={0};size_t previous=0;
    for(size_t i=0;i<n&&ok;i++){
        unsigned char row[7];if(fread(row,1,sizeof row,f)!=sizeof row){ok=false;break;}
        size_t prefix=row[0],suffix=(size_t)row[1]|((size_t)row[2]<<8);uint32_t id=read32(row+3);
        if(prefix>previous||prefix+suffix>512||!id||id%8<1||id%8>4||fread(word+prefix,1,suffix,f)!=suffix){ok=false;break;}
        size_t z=prefix+suffix;word[z]=0;
        if(!z||memchr(word,0,z)||!chat_utf8(word)){ok=false;break;}
        if(i){int order=strcmp(m->entries[i-1].word,word);if(order>0||(!order&&m->entries[i-1].id>=id)){ok=false;break;}}
        char *stored=chat_dup(word);if(!stored){ok=false;break;}
        m->entries[i]=(MlEntry){stored,id};m->by_id[i]=m->entries+i;m->n++;previous=z;
    }
    if(ok&&(fgetc(f)!=EOF||ferror(f)))ok=false;
    fclose(f);if(!ok){ml_free(m);m->attempted=true;return NULL;}
    qsort(m->by_id,m->n,sizeof *m->by_id,ml_compare_id);m->valid=true;return m;
}
static bool ml_senses(Lexicon *l,const char *text,unsigned lang,unsigned pos,LexSenses *s){
    MlMap *m=ml_open(l,lang);if(!m)return true;
    char *key=chat_uc_map(text,strlen(text),UC_TO_FOLD);if(!key)return false;
    for(char *p=key;*p;p++)if(*p=='_')*p=' ';
    size_t a=0,z=m->n;
    while(a<z){size_t i=a+(z-a)/2;if(strcmp(m->entries[i].word,key)<0)a=i+1;else z=i;}
    for(size_t i=a;i<m->n&&!strcmp(m->entries[i].word,key);i++){
        uint32_t id=m->entries[i].id;if(pos&&id%8!=pos)continue;
        if(s->n==LEX_SENSE_MAX){s->limited=true;break;}
        s->id[s->n++]=id;
    }
    free(key);return true;
}
static bool ml_labels(Lexicon *l,uint32_t id,unsigned lang,ChatBuf *b){
    MlMap *m=ml_open(l,lang);if(!m)return true;size_t a=0,z=m->n,count=0;
    while(a<z){size_t i=a+(z-a)/2;if(m->by_id[i]->id<id)a=i+1;else z=i;}
    for(size_t i=a;i<m->n&&m->by_id[i]->id==id;i++){
        if(count==24){cb_add(b,", …");break;}
        if(count++)cb_add(b,", ");
        cb_add(b,m->by_id[i]->word);
    }
    return !b->failed;
}
static bool word_row(Lexicon*l,uint32_t i,uint32_t out[4]){return i<l->nw&&row(l,l->word,i,4,out)&&out[3]<=LEX_JA&&out[0]<l->np&&out[1]<l->np;}
static bool key_make(const char*s,char out[4096]){
    size_t n=0;bool space=false;
    for(;*s;s++){unsigned char c=(unsigned char)*s;
        if(c==' '||c=='_'||c=='\t'){space=n>0;continue;}
        if(c<32||c==127||n+2>=4096)return false;
        if(space)out[n++]=' ';
        space=false;out[n++]=(char)(c>='A'&&c<='Z'?c+('a'-'A'):c);
    }out[n]=0;return n&&chat_utf8(out);
}
static bool word_order(Lexicon*l,uint32_t i,const char*key,unsigned lang,int *cmp,uint32_t out[4]){
    if(!word_row(l,i,out))return false;
    if(out[3]!=lang){*cmp=out[3]<lang?-1:1;return true;}
    char found[4096];if(!string_at(l,out[0],found,sizeof(found)))return false;
    *cmp=strcmp(found,key);return true;
}
bool lexicon_senses(Lexicon*l,const char*text,unsigned lang,unsigned pos,LexSenses*s){
    *s=(LexSenses){0};if(!l||!text||lang>=LEX_LANG_COUNT||pos>LEX_ADV)return true;
    if(lang>LEX_JA)return ml_senses(l,text,lang,pos,s);
    char key[4096];if(!key_make(text,key))return true;
    uint32_t hash=2166136261u;
    for(const unsigned char *p=(const unsigned char*)key;*p;p++)hash=(hash^*p)*16777619u;
    hash=(hash^lang)*16777619u;hash=(hash^pos)*16777619u;
    LexCache *cache=&l->cache[hash%LEX_CACHE];
    bool cacheable=strlen(key)<sizeof(cache->key);
    if(cacheable&&cache->lang==lang&&cache->pos==pos&&!strcmp(cache->key,key)){*s=cache->senses;return true;}
    uint32_t lo=0,hi=l->nw,r[4];int cmp;
    while(lo<hi){uint32_t m=lo+(hi-lo)/2;if(!word_order(l,m,key,lang,&cmp,r))return false;if(cmp<0)lo=m+1;else hi=m;}
    for(uint32_t i=lo;i<l->nw;i++){
        if(!word_order(l,i,key,lang,&cmp,r))return false;
        if(cmp)break;
        if(pos&&r[2]%8!=pos)continue;
        if(s->n&&s->id[s->n-1]==r[2])continue;
        if(s->n==LEX_SENSE_MAX){s->limited=true;break;}
        s->id[s->n++]=r[2];
    }
    if(cacheable){strcpy(cache->key,key);cache->lang=lang;cache->pos=pos;cache->senses=*s;}
    return true;
}
bool lexicon_equivalent(Lexicon*l,const char*a,const char*b,unsigned lang,unsigned pos){
    LexSenses x,y;
    if(!lexicon_senses(l,a,lang,pos,&x)||!lexicon_senses(l,b,lang,pos,&y)||!x.n||x.limited||y.limited||x.n!=y.n)return false;
    for(size_t i=0;i<x.n;i++)if(x.id[i]!=y.id[i])return false;
    return true;
}
bool lexicon_gloss(Lexicon*l,uint32_t id,char*out,size_t cap){
    if(!l)return false;
    uint32_t a=0,b=l->ns,r[3];
    while(a<b){uint32_t m=a+(b-a)/2;if(!row(l,l->syn,m,3,r))return false;if(r[0]<id)a=m+1;else b=m;}
    return a<l->ns&&row(l,l->syn,a,3,r)&&r[0]==id&&string_at(l,r[1],out,cap);
}
bool lexicon_labels(Lexicon*l,uint32_t id,unsigned lang,ChatBuf*b){
    if(!l)return false;
    if(lang>LEX_JA)return ml_labels(l,id,lang,b);
    uint32_t a=0,z=l->nm,r[2],w[4];size_t count=0;
    while(a<z){uint32_t m=a+(z-a)/2;if(!row(l,l->member,m,2,r))return false;if(r[0]<id)a=m+1;else z=m;}
    for(uint32_t i=a;i<l->nm;i++){
        if(!row(l,l->member,i,2,r))return false;
        if(r[0]!=id)break;
        if(!word_row(l,r[1],w)||w[2]!=id)return false;
        if(w[3]!=lang)continue;
        if(count==24){cb_add(b,", …");break;}
        char label[4096];if(!string_at(l,w[1],label,sizeof(label)))return false;
        if(count++)cb_add(b,", ");
        cb_add(b,label);
    }return !b->failed;
}
bool lexicon_parents(Lexicon*l,uint32_t id,unsigned lang,ChatBuf*b){
    if(!l)return false;
    uint32_t a=0,z=l->ne,r[3];size_t count=0;
    while(a<z){uint32_t m=a+(z-a)/2;if(!row(l,l->edge,m,3,r))return false;if(r[0]<id)a=m+1;else z=m;}
    for(uint32_t i=a;i<l->ne;i++){
        if(!row(l,l->edge,i,3,r))return false;
        if(r[0]!=id)break;
        if(r[2]!=1&&r[2]!=2)continue;
        ChatBuf labels={0};
        if(!lexicon_labels(l,r[1],lang,&labels)){free(labels.s);return false;}
        if(labels.s&&*labels.s){if(count++)cb_add(b,"; ");cb_add(b,labels.s);}
        free(labels.s);
        if(count>=4)break;
    }return !b->failed;
}
static bool prefix(const char*s,const char*p){
    for(;*p;p++,s++){
        unsigned char a=(unsigned char)*s,b=(unsigned char)*p;
        if(a>='A'&&a<='Z')a=(unsigned char)(a+32);
        if(b>='A'&&b<='Z')b=(unsigned char)(b+32);
        if(!a||a!=b)return false;
    }return true;
}
/* The lexical graph is finite. Traversals preserve exact synset IDs and
 * explicit hypernym arrows. If an inventory or traversal is truncated,
 * absence is not a proof. */
#define TAX_MAX 256u
typedef struct {uint32_t id;size_t prev;unsigned depth;} TaxNode;
typedef struct {TaxNode v[TAX_MAX];size_t n;bool limited;} TaxGraph;
static size_t tax_find(const TaxGraph*g,uint32_t id){
    for(size_t i=0;i<g->n;i++)if(g->v[i].id==id)return i;
    return SIZE_MAX;
}
static bool taxonomy(Lexicon*l,uint32_t start,TaxGraph*g){
    *g=(TaxGraph){0};g->v[g->n++]=(TaxNode){start,0,0};
    for(size_t j=0;j<g->n;j++){
        uint32_t a=0,z=l->ne,r[3],id=g->v[j].id;
        while(a<z){uint32_t m=a+(z-a)/2;if(!row(l,l->edge,m,3,r))return false;if(r[0]<id)a=m+1;else z=m;}
        for(uint32_t i=a;i<l->ne;i++){
            if(!row(l,l->edge,i,3,r))return false;
            if(r[0]!=id)break;
            if((r[2]!=1&&r[2]!=2)||tax_find(g,r[1])!=SIZE_MAX)continue;
            if(g->n==TAX_MAX){g->limited=true;continue;}
            g->v[g->n++]=(TaxNode){r[1],j,g->v[j].depth+1};
        }
    }return true;
}
/* 動詞の明示的な上位概念。資料の動詞の全語義が同じ
 * 要求概念へ到達する場合だけ、方向を保った含意を返す。
 * 一般的すぎる遠い上位概念や逆方向の推定は扱わない。 */
bool lexicon_verb_entails(Lexicon*l,const char*actual,const char*requested){
    LexSenses x={0},y={0};
    if(!lexicon_senses(l,actual,LEX_EN,LEX_VERB,&x)||!lexicon_senses(l,requested,LEX_EN,LEX_VERB,&y)||
       !x.n||!y.n||x.limited||y.limited)return false;
    size_t matches[LEX_SENSE_MAX]={0};
    for(size_t i=0;i<x.n;i++){
        TaxGraph tax={0};if(!taxonomy(l,x.id[i],&tax)||tax.limited)return false;
        for(size_t j=0;j<y.n;j++){
            size_t at=tax_find(&tax,y.id[j]);
            if(at!=SIZE_MAX&&tax.v[at].depth<=3)matches[j]++;
        }
    }
    size_t complete=0;for(size_t j=0;j<y.n;j++)if(matches[j]==x.n)complete++;
    return complete==1;
}
static unsigned word_lang(const char*s){return chat_is_english(s)?LEX_EN:LEX_JA;}
static const char *nominal_text(const char*s,unsigned lang){
    if(lang==LEX_EN){
        if(prefix(s,"a "))return s+2;
        if(prefix(s,"an "))return s+3;
        if(prefix(s,"the "))return s+4;
    }return s;
}
static void sense_merge(LexSenses*s,const LexSenses*x){
    if(x->limited)s->limited=true;
    for(size_t i=0;i<x->n;i++){
        size_t a=0;while(a<s->n&&s->id[a]<x->id[i])a++;
        if(a<s->n&&s->id[a]==x->id[i])continue;
        if(s->n==LEX_SENSE_MAX){s->limited=true;continue;}
        memmove(s->id+a+1,s->id+a,(s->n-a)*sizeof(*s->id));s->id[a]=x->id[i];s->n++;
    }
}
bool lexicon_nominal_senses(Lexicon*l,const char*text,unsigned lang,LexSenses*s){
    *s=(LexSenses){0};if(!text||!l)return true;
    text=nominal_text(text,lang);
    if(!lexicon_senses(l,text,lang,LEX_NOUN,s))return false;
    if(lang!=LEX_EN||s->n||s->limited)return true;
    /* Do not let a modifier disappear: inflect the last word in the full
       phrase, and preserve all lexically licensed plural interpretations. */
    char key[4096];if(!key_make(text,key))return true;
    size_t n=strlen(key);const char *last=strrchr(key,' ');last=last?last+1:key;
    if(strlen(last)<2||lexical_nominal_number(last)!=2)return true;
    char b[4096];LexSenses x;
    const struct {const char *pl,*sg;} irregular[]={{"people","person"},{"men","man"},{"women","woman"},{"children","child"},{"mice","mouse"},{"geese","goose"},{"teeth","tooth"},{"feet","foot"},{"knives","knife"},{"leaves","leaf"},{"wolves","wolf"},{"analyses","analysis"},{"criteria","criterion"},{"phenomena","phenomenon"}};
    for(size_t i=0;i<sizeof irregular/sizeof *irregular;i++)if(!strcmp(last,irregular[i].pl)){
        size_t offset=(size_t)(last-key);strcpy(b,key);if(offset+strlen(irregular[i].sg)>=sizeof b)return true;
        strcpy(b+offset,irregular[i].sg);if(!lexicon_senses(l,b,lang,LEX_NOUN,&x))return false;sense_merge(s,&x);return true;
    }
    if(n<=2||key[n-1]!='s')return true;
    strcpy(b,key);b[n-1]=0;
    if(!lexicon_senses(l,b,lang,LEX_NOUN,&x))return false;
    sense_merge(s,&x);
    if(n>3&&key[n-2]=='e'){
        b[n-2]=0;
        if(lexical_noun_equal(last,b+(last-key))){
            if(!lexicon_senses(l,b,lang,LEX_NOUN,&x))return false;
            sense_merge(s,&x);
        }
        if(n>4&&key[n-3]=='i'){
            b[n-3]='y';b[n-2]=0;
            if(!lexicon_senses(l,b,lang,LEX_NOUN,&x))return false;
            sense_merge(s,&x);
        }
    }return true;
}
static bool term_inventory(Lexicon*l,const char*term,LexSenses*s){
    return lexicon_nominal_senses(l,term,word_lang(term),s);
}
/* Use the shortest observed explicit path for each source sense.
 * The proof is descriptive, not a substitute for the evidence source. */
static bool tax_print(const TaxGraph*g,size_t goal,ChatBuf*b){
    size_t path[TAX_MAX],n=0;
    for(size_t i=goal;;i=g->v[i].prev){path[n++]=i;if(!i)break;}
    for(size_t i=n;i>0;i--)cb_fmt(b,"%s%u",i==n?"":" -> ",(unsigned)g->v[path[i-1]].id);
    return !b->failed;
}
bool lexicon_classify(Lexicon*l,const char*term,const char*category,LexClassResult*r,ChatBuf*proof){
    *r=LEX_UNOBSERVED;
    if(!l||!term||!category)return true;
    LexSenses from,to;
    if(!term_inventory(l,term,&from)||!term_inventory(l,category,&to))return false;
    if(!from.n||!to.n)return true;
    TaxGraph g;
    size_t hits[LEX_SENSE_MAX]={0};bool any=false;
    for(size_t i=0;i<from.n;i++){
        if(!taxonomy(l,from.id[i],&g))return false;
        for(size_t j=0;j<to.n;j++)if(tax_find(&g,to.id[j])!=SIZE_MAX){hits[j]++;any=true;}
    }
    if(any)*r=LEX_PARTIAL;
    if(from.limited||to.limited)return true;
    size_t target=SIZE_MAX;
    for(size_t j=0;j<to.n;j++)if(hits[j]==from.n){
        if(target!=SIZE_MAX)return true; /* ambiguous category sense */
        target=j;
    }
    if(target==SIZE_MAX)return true;
    *r=LEX_CONFIRMED;
    if(proof){
        cb_fmt(proof,"WordNet 3.0 / Japanese WordNet: %s -> %s (synset %u; all %zu source noun senses).",term,category,(unsigned)to.id[target],from.n);
        for(size_t i=0;i<from.n;i++){
            if(!taxonomy(l,from.id[i],&g))return false;
            size_t z=tax_find(&g,to.id[target]);if(z==SIZE_MAX)return false;
            cb_add(proof,"\n");tax_print(&g,z,proof);
        }
        if(proof->failed)return false;
    }
    return true;
}
bool lexicon_narrow(Lexicon*l,const char*term,const char*category,LexSenses*s){
    *s=(LexSenses){0};
    if(!l||!term||!category)return true;
    LexSenses from,to;
    if(!term_inventory(l,term,&from)||!term_inventory(l,category,&to))return false;
    s->limited=from.limited||to.limited;
    for(size_t i=0;i<from.n;i++){
        TaxGraph g;if(!taxonomy(l,from.id[i],&g))return false;
        bool matched=false;
        for(size_t j=0;j<to.n;j++)if(tax_find(&g,to.id[j])!=SIZE_MAX)matched=true;
        if(matched)s->id[s->n++]=from.id[i];
        else if(g.limited)s->limited=true;
    }return true;
}
/* Compare concepts only on the dimensions actually supplied by the
 * corpus. No invented features or claims that a lexical gap proves
 * absence. Restrict a common-category assertion to complete, singleton
 * term inventories. */
bool lexicon_compare(Lexicon*l,const char*a,const char*b,bool en,char**out){
    *out=NULL;if(!l||!a||!b)return true;
    LexSenses x,y;if(!term_inventory(l,a,&x)||!term_inventory(l,b,&y))return false;
    if(x.n!=1||y.n!=1||x.limited||y.limited)return true;
    TaxGraph g,h;if(!taxonomy(l,x.id[0],&g)||!taxonomy(l,y.id[0],&h))return false;
    if(g.limited||h.limited)return true;
    unsigned best=UINT_MAX;size_t found=SIZE_MAX;bool tie=false;
    for(size_t i=0;i<g.n;i++){
        size_t j=tax_find(&h,g.v[i].id);if(j==SIZE_MAX)continue;
        unsigned cost=g.v[i].depth+h.v[j].depth;
        if(cost<best){best=cost;found=i;tie=false;}else if(cost==best)tie=true;
    }
    if(found==SIZE_MAX||tie)return true;
    uint32_t id=g.v[found].id;
    ChatBuf labels={0},result={0};bool ok=lexicon_labels(l,id,en?LEX_EN:LEX_JA,&labels);
    if(ok&&!labels.n)ok=lexicon_labels(l,id,LEX_EN,&labels);
    if(ok&&labels.n){
        cb_fmt(&result,en?"Shared lexical category of %s and %s: %s (WordNet synset %u).":"%s と %s の共通語義分類: %s（WordNet 語義ID %u）。",a,b,labels.s,(unsigned)id);
        if(x.id[0]==y.id[0])cb_add(&result,en?" Both terms denote the same dictionary sense; entity identity is not asserted.":" 同一語義です。実在する対象の同一性までは示しません。");
        else cb_add(&result,en?" These are distinct senses within that category.":" 同じ分類の異なる語義です。");
        cb_add(&result,"\n");tax_print(&g,found,&result);cb_add(&result,"\n");tax_print(&h,tax_find(&h,id),&result);
        *out=cb_take(&result);ok=*out!=NULL;
    }
    free(labels.s);return ok;
}
/* Bounded compact fact candidate for the shared semantic and authorship
 * paths. Every displayed sense has a source gloss; truncation is explicit.
 * This is a lexical observation, not a claim about a particular referent. */
static bool render_definition(Lexicon*l,const char*term,const LexSenses*s,bool en,char**out){
    *out=NULL;if(!s->n)return true;
    ChatBuf b={0};
    cb_fmt(&b,en?"Dictionary meaning of %s (WordNet):":"%s の辞書語義（WordNet・日本語WordNet、英語原義併記）:",term);
    size_t shown=0;
    const char*en_pos[]={"","noun","verb","adjective","adverb"};
    const char*ja_pos[]={"","名詞","動詞","形容詞","副詞"};
    for(size_t i=0;i<s->n;i++){
        char gloss[4096];unsigned pos=s->id[i]%8;
        if(!pos||pos>LEX_ADV||!lexicon_gloss(l,s->id[i],gloss,sizeof gloss)){free(b.s);return false;}
        ChatBuf line={0},label={0};
        if(!en&&!lexicon_labels(l,s->id[i],LEX_JA,&label)){free(b.s);free(label.s);return false;}
        cb_fmt(&line,"\n%zu. [%s] %s",i+1,en?en_pos[pos]:ja_pos[pos],gloss);
        if(label.n)cb_fmt(&line,"（対応語: %s）",label.s);
        free(label.s);
        if(line.failed){free(line.s);free(b.s);return false;}
        if(b.n+line.n>2800){free(line.s);break;}
        cb_add(&b,line.s);free(line.s);shown++;
    }
    if(!shown){free(b.s);return true;}
    if(s->n>1||s->limited)cb_add(&b,en?"\nMeaning depends on context.":"\n文脈によって語義が異なります。");
    if(shown<s->n||s->limited)cb_add(&b,en?" Additional senses not displayed.":" その他の語義は表示上限外です。");
    *out=cb_take(&b);return *out!=NULL;
}
bool lexicon_definition(Lexicon*l,const char*term,bool en,char**out){
    *out=NULL;if(!l||!term||!*term||strlen(term)>160||strpbrk(term,"\r\n;:?!\""))return true;
    unsigned lang=word_lang(term);const char*nominal=nominal_text(term,lang);LexSenses senses;
    if(nominal==term){if(!lexicon_senses(l,term,lang,LEX_ANY,&senses))return false;}else senses=(LexSenses){0};
    if(!senses.n&&!lexicon_nominal_senses(l,term,lang,&senses))return false;
    return render_definition(l,term,&senses,en,out);
}
bool lexicon_categories(Lexicon*l,const char*term,bool en,char**out){
    *out=NULL;if(!l||!term||!*term||strlen(term)>160)return true;
    LexSenses s;if(!term_inventory(l,term,&s))return false;
    if(!s.n)return true;
    ChatBuf b={0};size_t n=0;
    cb_fmt(&b,en?"Broader dictionary concepts of %s:":"%s の辞書上の上位概念:",term);
    for(size_t i=0;i<s.n;i++){
        ChatBuf parents={0};
        bool ok=lexicon_parents(l,s.id[i],en?LEX_EN:LEX_JA,&parents);
        if(ok&&!parents.n&&!en)ok=lexicon_parents(l,s.id[i],LEX_EN,&parents);
        if(!ok){free(parents.s);free(b.s);return false;}
        if(parents.n){
            if(b.n+parents.n>2500){free(parents.s);break;}
            cb_fmt(&b,"\n- [%u] %s",(unsigned)s.id[i],parents.s);n++;
        }free(parents.s);
    }
    if(!n){free(b.s);return true;}
    if(s.n>1||s.limited)cb_add(&b,en?"\nCategories are separated by dictionary sense, not asserted for every use.":"\n語義ごとの分類であり、全用法に共通する分類ではありません。");
    *out=cb_take(&b);return *out!=NULL;
}
static char *span(const char *s,size_t n){
    char *p=chat_slice(s,n);if(!p)return NULL;
    char *t=chat_trim(p);free(p);if(!t)return NULL;
    n=strlen(t);while(n&&(strchr(".?!",t[n-1])!=NULL))t[--n]=0;
    if(n>=2&&((t[0]=='\"'&&t[n-1]=='\"')||(t[0]=='\''&&t[n-1]=='\''))){memmove(t,t+1,n-2);t[n-2]=0;}
    else if(n>=6&&!strncmp(t,"「",3)&&!strcmp(t+n-3,"」")){memmove(t,t+3,n-6);t[n-6]=0;}
    return t;
}
static const char *const ml_names[]={"English","Japanese","French","Italian","Portuguese","Spanish","Russian","Hindi","Chinese"};
static bool ml_translation(Lexicon *l,const char *s,char **out,bool *handled){
    const char *head="translate the word ";if(!prefix(s,head))return true;
    s+=strlen(head);size_t n=strlen(s);while(n&&strchr(".?!",s[n-1]))n--;
    int target=-1,source=-1;const char *end=s+n;
    for(int lang=0;lang<LEX_LANG_COUNT;lang++){
        size_t z=strlen(ml_names[lang]);
        if(n>z+6&&prefix(end-z,ml_names[lang])&&prefix(end-z-6," into ")){target=lang;end-=z+6;break;}
    }
    if(target<0)return true;
    for(int lang=0;lang<LEX_LANG_COUNT;lang++){
        size_t z=strlen(ml_names[lang]);
        if((size_t)(end-s)>z+6&&prefix(end-z,ml_names[lang])&&prefix(end-z-6," from ")){source=lang;end-=z+6;break;}
    }
    /* Older implicit bilingual forms retain exactly their established
     * semantics. In a new target-language request the command language
     * supplies the default source only when it is not specified. */
    if(source<0&&target<=LEX_JA)return true;
    if(source<0)source=LEX_EN;
    if(source==target)return true;
    char *word=span(s,(size_t)(end-s));if(!word)return false;
    size_t z=strlen(word);if(z>=2&&word[0]=='"'&&word[z-1]=='"'){memmove(word,word+1,z-2);word[z-2]=0;}
    if(!*word||strlen(word)>160||strpbrk(word,"\r\n;:?!")||strstr(word," and ")||strstr(word," or ")){free(word);return true;}
    LexSenses sense={0};bool ok=lexicon_senses(l,word,(unsigned)source,LEX_ANY,&sense);
    if(!ok||!sense.n||sense.limited){*handled=ok;free(word);return ok;}
    ChatBuf b={0};size_t count=0;
    for(size_t i=0;i<sense.n&&ok;i++){
        ChatBuf labels={0};ok=lexicon_labels(l,sense.id[i],(unsigned)target,&labels);
        if(ok&&labels.n){
            char gloss[4096];ok=lexicon_gloss(l,sense.id[i],gloss,sizeof gloss);
            if(ok){if(count++)ok=cb_add(&b,"\n");if(ok)ok=cb_fmt(&b,"%s — %s",labels.s,gloss);}
        }
        free(labels.s);
    }
    if(ok&&count){
        if(count>1)ok=cb_add(&b,"\nSelect the translation that fits the intended sense.");
        if(ok&&count<sense.n)ok=cb_add(&b,"\nSome source senses have no recorded equivalent.");
        if(ok){*out=cb_take(&b);ok=*out!=NULL;*handled=ok;}
    }
    if(ok)*handled=true;
    free(b.s);free(word);return ok;
}
/* Localized lexical questions share the concept graph rather than
 * translating a query to an English string and guessing a sense.
 * Surface grammar selects a noun and language; labels and immediate
 * hypernyms are retrieved for each source sense independently. */
static bool ml_broader(Lexicon*l,uint32_t id,unsigned lang,ChatBuf*b){
    if(!lexicon_parents(l,id,lang,b))return false;
    if(b->n)return true;
    TaxGraph g;if(!taxonomy(l,id,&g))return false;
    unsigned depth=0;size_t found=0;
    for(size_t j=1;j<g.n&&found<4;j++){
        if(g.v[j].depth>5||(depth&&g.v[j].depth>depth))break;
        ChatBuf labels={0};bool ok=lexicon_labels(l,g.v[j].id,lang,&labels);
        if(ok&&labels.n){if(found++)ok=cb_add(b,"; ");if(ok)ok=cb_add(b,labels.s);depth=g.v[j].depth;}
        free(labels.s);if(!ok)return false;
    }
    return true;
}
typedef struct {unsigned lang;const char *head,*tail;} MlQuestion;
static bool ml_concept_request(Lexicon*l,const char*input,char**out,bool*handled){
    static const MlQuestion patterns[]={
        {LEX_FR,"que signifie ",""},{LEX_FR,"qu'est-ce qu'un ",""},{LEX_FR,"qu'est-ce qu'une ",""},{LEX_FR,"qu'est-ce que ",""},{LEX_FR,"définis le mot ",""},{LEX_FR,"définissez le mot ",""},
        {LEX_IT,"che cosa significa ",""},{LEX_IT,"cosa significa ",""},{LEX_IT,"che cos'è ",""},{LEX_IT,"definisci la parola ",""},
        {LEX_PT,"o que significa ",""},{LEX_PT,"o que é ",""},{LEX_PT,"defina a palavra ",""},
        {LEX_ES,"¿qué significa ",""},{LEX_ES,"qué significa ",""},{LEX_ES,"¿qué es ",""},{LEX_ES,"qué es ",""},{LEX_ES,"define la palabra ",""},
        {LEX_RU,"что означает ",""},{LEX_RU,"что такое ",""},{LEX_RU,"определите слово ",""},
        {LEX_HI,""," का अर्थ क्या है"},{LEX_HI,""," क्या है"},{LEX_HI,""," की परिभाषा क्या है"},
        {LEX_ZH,"","是什么意思"},{LEX_ZH,"什么是",""},{LEX_ZH,"","是什么"},{LEX_ZH,"请解释词语",""}
    };
    static const char *const articles[][8]={
        {0},{0},{"un ","une ","le ","la ","les ","l'","des "},{"un ","una ","il ","la ","lo ","l'"},
        {"um ","uma ","o ","a ","os ","as"},{"un ","una ","el ","la ","los ","las"},{0},{0},{0}
    };
    static const char *const headings[]={
        "","","Sens lexicaux de %s :","Significati lessicali di %s:","Sentidos lexicais de %s:","Sentidos léxicos de %s:","Словарные значения: %s.","%s के शब्दार्थ:","%s 的词义："
    };
    static const char *const parent[]={
        "","","Catégorie : ","Categoria: ","Categoria: ","Categoría: ","Категория: ","श्रेणी: ","上位概念："
    };
    static const char *const incomplete[]={
       "","","Certaines relations ne sont pas disponibles dans le dictionnaire.","Alcune relazioni non sono disponibili nel dizionario.","Algumas relações não estão disponíveis no dicionário.","Algunas relaciones no están disponibles en el diccionario.","Некоторые связи отсутствуют в словаре.","कुछ संबंध शब्दकोश में उपलब्ध नहीं हैं।","词典中缺少部分语义关系。"
    };
    char *s=chat_uc_map(input,strlen(input),UC_TO_FOLD);if(!s)return false;
    size_t n=strlen(s);while(n&&isspace((unsigned char)s[n-1]))s[--n]=0;
    while(n&&strchr(".?!",s[n-1]))s[--n]=0;
    const char *const endmarks[]={"？","。","！","।"};for(size_t i=0;i<sizeof endmarks/sizeof *endmarks;i++)if(n>=strlen(endmarks[i])&&!strcmp(s+n-strlen(endmarks[i]),endmarks[i])){n-=strlen(endmarks[i]);s[n]=0;break;}
    bool ok=true;
    for(size_t j=0;j<sizeof patterns/sizeof *patterns&&ok;j++){
        const MlQuestion *p=patterns+j;size_t h=strlen(p->head),t=strlen(p->tail);
        if(n<=h+t||memcmp(s,p->head,h)||memcmp(s+n-t,p->tail,t))continue;
        char *word=span(s+h,n-h-t);if(!word){ok=false;break;}
        char *term=word;
        for(size_t z=0;z<8&&articles[p->lang][z];z++)if(prefix(term,articles[p->lang][z])){term+=strlen(articles[p->lang][z]);break;}
        if(!*term||strlen(term)>160||strpbrk(term,"\r\n;:?!")||strstr(term,"？")||strstr(term,"。")){free(word);continue;}
        LexSenses senses={0};ok=lexicon_senses(l,term,p->lang,LEX_NOUN,&senses);
        if(!ok){free(word);break;}
        if(!senses.n||senses.limited){free(word);continue;}
        ChatBuf b={0};ok=cb_fmt(&b,headings[p->lang],term);
        size_t shown=0;bool partial=false;
        for(size_t i=0;i<senses.n&&ok;i++){
            ChatBuf labels={0},parents={0};
            ok=lexicon_labels(l,senses.id[i],p->lang,&labels)&&ml_broader(l,senses.id[i],p->lang,&parents);
            if(ok&&labels.n&&parents.n&&b.n+labels.n+parents.n<2800){
                ok=cb_fmt(&b,"\n- %s. %s%s.",labels.s,parent[p->lang],parents.s);shown++;
            }else partial=true;
            free(labels.s);free(parents.s);
        }
        /* A synonym list alone cannot establish a definition. */
        if(ok&&shown){if(partial)ok=cb_fmt(&b,"\n%s",incomplete[p->lang]);if(ok){*out=cb_take(&b);ok=*out!=NULL;*handled=ok;}}
        free(b.s);free(word);if(*handled)break;
    }
    free(s);return ok;
}
bool lexicon_request(Lexicon*l,const char*input,char**out,bool*handled){
    *out=NULL;*handled=false;
    if(!input||strlen(input)>512||strpbrk(input,"\r\n;"))return true;
    const char*s=input;while(*s==' ')s++;
    if(!ml_translation(l,s,out,handled))return false;
    if(*handled)return true;
    if(!ml_concept_request(l,s,out,handled))return false;
    if(*handled)return true;
    const char*start=NULL,*end=NULL;bool en=chat_is_english(input);int target=-1;
    const char*defs[]={"define the word ","definition of the word ","meaning of the word ","what is the meaning of the word "};
    for(size_t i=0;i<sizeof(defs)/sizeof(*defs);i++)if(prefix(s,defs[i])){start=s+strlen(defs[i]);end=start+strlen(start);break;}
    if(!start&&prefix(s,"what does ")){
        size_t n=strlen(s);if(n>15&&prefix(s+n-6," mean?")){start=s+10;end=s+n-6;}
    }
    if(!start&&prefix(s,"translate the word ")){
        const char*tail[]={" into japanese"," into english"};
        size_t n=strlen(s);while(n&&strchr(".?!",s[n-1]))n--;
        for(int i=0;i<2;i++){size_t z=strlen(tail[i]);if(n>19+z&&prefix(s+n-z,tail[i])){start=s+19;end=s+n-z;target=i==0?LEX_JA:LEX_EN;break;}}
    }
    if(!start){
        const char*tail[]={"という言葉の意味を教えて","という単語の意味を教えて","の語義を教えて","という単語を英語に翻訳して","という単語を日本語に翻訳して"};
        for(int i=0;i<5;i++){
            const char*p=strstr(s,tail[i]);if(!p||p==s)continue;
            const char*z=p+strlen(tail[i]);if(*z&&strcmp(z,"。")&&strcmp(z,"？"))continue;
            start=s;end=p;en=false;if(i>=3)target=i==3?LEX_EN:LEX_JA;break;
        }
    }
    if(!start||!end||end<=start)return true;
    char*word=span(start,(size_t)(end-start));if(!word)return false;
    if(!*word||strlen(word)>160||strpbrk(word,"\";:?!")||strstr(word," and ")||strstr(word," or ")){free(word);return true;}
    /* Explicit category constraint is a meaning coordinate. Only select
       senses licensed by an actual taxonomy path, never by word overlap. */
    char*context=strstr(word," in the sense of ");
    if(context&&target<0){
        *context=0;context+=strlen(" in the sense of ");
        LexSenses selected;
        bool ok=lexicon_narrow(l,word,context,&selected);
        if(ok&&selected.n&&!selected.limited){
            ok=render_definition(l,word,&selected,en,out);
            if(ok&&*out){
                ChatBuf b={0};cb_fmt(&b,en?"Under the explicitly requested category %s:\n":"指定された語義分類 %s:\n",context);
                cb_add(&b,*out);free(*out);*out=cb_take(&b);ok=*out!=NULL;*handled=ok;
            }
        }
        free(word);return ok;
    }
    unsigned lang=chat_is_english(word)?LEX_EN:LEX_JA;
    if(target>=0&&lang==(unsigned)target){free(word);return true;}
    LexSenses senses;if(!lexicon_senses(l,word,lang,LEX_ANY,&senses)){free(word);return false;}
    if(!senses.n){free(word);return true;} /* ordinary knowledge/WebRun fallback */
    ChatBuf b={0};const char*parts_en[]={"","noun","verb","adjective","adverb"};
    const char*parts_ja[]={"","名詞","動詞","形容詞","副詞"};
    cb_fmt(&b,en?"Dictionary senses of %s (WordNet 3.0 / Japanese WordNet where available):\n":"「%s」の語義（WordNet 3.0・日本語WordNet）：\n",word);
    size_t shown=0;
    for(size_t i=0;i<senses.n;i++){
        char gloss[4096];if(!lexicon_gloss(l,senses.id[i],gloss,sizeof(gloss))){free(word);free(b.s);return false;}
        ChatBuf labels={0};unsigned other=target>=0?(unsigned)target:1u-lang;
        if(!lexicon_labels(l,senses.id[i],other,&labels)){free(word);free(b.s);free(labels.s);return false;}
        if(target<0||(labels.s&&*labels.s)){
            unsigned pos=senses.id[i]%8;if(pos>LEX_ADV||!pos){free(word);free(b.s);free(labels.s);return false;}
            cb_fmt(&b,"%zu. [%s] %s",++shown,en?parts_en[pos]:parts_ja[pos],gloss);
            if(labels.s&&*labels.s)cb_fmt(&b,en?" — %s":" ― 対応語: %s",labels.s);
            ChatBuf parents={0};
            if(!lexicon_parents(l,senses.id[i],lang,&parents)){free(word);free(b.s);free(labels.s);free(parents.s);return false;}
            if(parents.s&&*parents.s)cb_fmt(&b,en?" (broader concept: %s)":" （上位語: %s）",parents.s);
            free(parents.s);cb_add(&b,"\n");
        }
        free(labels.s);
    }
    free(word);
    if(!shown){free(b.s);return true;}
    if(senses.n>1||senses.limited)cb_add(&b,en?"The intended sense depends on context.":"どの語義に該当するかは文脈によって異なります。");
    if(senses.limited)cb_add(&b,en?" Additional senses exceed the display limit.":" 表示上限を超える語義があります。");
    *out=cb_take(&b);*handled=*out!=NULL;return *handled;
}
/* The dictionary is independent of evaluation data. First search base
 * spellings, then licensed inflections. Preserve the exact positional
 * conditions and round-trip morphology; never invent a word from letters. */
static bool spelling_match(const char *word,size_t min,size_t max,const char *positions,char ending){
    size_t z=strlen(word);if(z<min||z>max||!z||(ending&&word[z-1]!=tolower((unsigned char)ending)))return false;
    for(size_t j=0;j<z;j++)if(word[j]<'a'||word[j]>'z'||(positions[j]&&tolower((unsigned char)positions[j])!=word[j]))return false;
    return true;
}
/* Front-coded independent spelling inventory, an optional lexical
 * resource. A damaged inventory is never interpreted as arbitrary words. */
static bool spelling_inventory(FILE *f,size_t min,size_t max,const char *positions,char ending,char **out){
    if(!f)return true;
    char h[8],word[128]={0};size_t n=0;
    if(fseek(f,0,SEEK_SET)||fread(h,1,sizeof h,f)!=sizeof h||memcmp(h,"MDSPELL1",8))return false;
    int prefix;
    while((prefix=fgetc(f))!=EOF){
        if((size_t)prefix>n)return false;
        size_t z=(size_t)prefix;int c;
        while((c=fgetc(f))!=EOF&&c!='\n'){
            if(c<'a'||c>'z'||z==127)return false;
            word[z++]=(char)c;
        }
        if(c==EOF||z==(size_t)prefix)return false;
        word[z]=0;n=z;
        if(spelling_match(word,min,max,positions,ending)){*out=chat_dup(word);return *out!=NULL;}
    }
    return !ferror(f);
}
bool lexicon_spelling(Lexicon *l,size_t min,size_t max,const char *positions,char ending,char **out){
    *out=NULL;if(!l||min>max||max>127)return true;
    unsigned char raw[16*1024];char key[4096],word[4096];
    Knowledge k={0};k.lexicon=l;
    for(unsigned phase=0;phase<2;phase++){
        if(phase){if(!spelling_inventory(l->spelling,min,max,positions,ending,out))return false;if(*out)return true;if(!spelling_inventory(l->spelling_extended,min,max,positions,ending,out))return false;if(*out)return true;}
        for(uint32_t base=0;base<l->nw;){
        uint32_t n=l->nw-base;if(n>1024)n=1024;
        if(!bytes(l,l->word+(uint64_t)base*16,raw,(size_t)n*16))return false;
        for(uint32_t i=0;i<n;i++){
            const unsigned char *p=raw+i*16;
            if(read32(p+12)!=LEX_EN)continue;
            unsigned pos=read32(p+8)%8;
            if(phase&&pos!=LEX_NOUN&&pos!=LEX_VERB)continue;
            if(!string_at(l,read32(p),key,sizeof key))return false;
            size_t z=strlen(key);
            if(!phase){if(!spelling_match(key,min,max,positions,ending))continue;}
            else{
                if(z<2||z+4<min||z>max+2||z>74)continue;
                bool prefix=true;for(size_t j=0;j<z;j++)if(key[j]<'a'||key[j]>'z'||(j+2<z&&positions[j]&&tolower((unsigned char)positions[j])!=key[j])){prefix=false;break;}
                if(!prefix)continue;
            }
            if(!string_at(l,read32(p+4),word,sizeof word))return false;
            if(strcmp(key,word))continue;
            if(!phase){*out=chat_dup(word);return *out!=NULL;}
            if(pos==LEX_VERB){
                const unsigned forms[]={LX_THIRD,LX_PAST,LX_PART,LX_ING};
                for(size_t f=0;f<sizeof forms/sizeof *forms;f++){
                    char *surface=NULL;if(!lexical_realize(&k,key,forms[f],&surface))return false;
                    if(surface&&spelling_match(surface,min,max,positions,ending)){*out=surface;return true;}free(surface);
                }
            }else if(lexical_nominal_number(key)==1){
                char plural[80];strcpy(plural,key);
                if(z>1&&key[z-1]=='y'&&!strchr("aeiou",key[z-2]))strcpy(plural+z-1,"ies");
                else if(strchr("sxz",key[z-1])||(z>1&&(!strcmp(key+z-2,"ch")||!strcmp(key+z-2,"sh"))))strcat(plural,"es");
                else strcat(plural,"s");
                if(spelling_match(plural,min,max,positions,ending)){
                    LexSenses senses;if(!lexicon_nominal_senses(l,plural,LEX_EN,&senses))return false;
                    for(size_t j=0;j<senses.n;j++)if(senses.id[j]==read32(p+8)){*out=chat_dup(plural);return *out!=NULL;}
                }
            }
        }base+=n;
        }
    }
    return true;
}
