/* SPDX-License-Identifier: Apache-2.0 */
/* Offline asset builder; source corpora are verified before invoking this tool. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
typedef struct {uint32_t key,surface,id,lang;} Word;
typedef struct {uint32_t id,gloss,category;} Syn;
typedef struct {uint32_t from,to,type;} Edge;
typedef struct {uint32_t id,word;} Member;
static Word *words;static Syn *syns;static Edge *edges;static Member *members;
static size_t nw,ns,ne,np,wc,sc,ec,pc;
static char *pool;
static void fail(const char *msg){fprintf(stderr,"lexicon: %s\n",msg);exit(1);}
static void *grow(void *p,size_t *cap,size_t count,size_t size){
    if(count<=*cap)return p;
    size_t n=*cap?*cap:1024;
    while(n<count){if(n>SIZE_MAX/2)fail("capacity overflow");n*=2;}
    if(n>SIZE_MAX/size)fail("size overflow");
    void *q=realloc(p,n*size);if(!q)fail("allocation");*cap=n;return q;
}
static uint32_t strput(const char *s){
    size_t len=strlen(s)+1;
    if(len>UINT32_MAX-np)fail("string pool overflow");
    pool=grow(pool,&pc,np+len,1);memcpy(pool+np,s,len);
    uint32_t at=(uint32_t)np;np+=len;return at;
}
static unsigned pos(char c){return c=='n'?1u:c=='v'?2u:(c=='a'||c=='s')?3u:c=='r'?4u:0u;}
static uint32_t number(const char *s,int base){
    char *end;errno=0;
    if(!s||!*s||*s=='-')fail("missing number");
    unsigned long v=strtoul(s,&end,base);
    if(errno||*end||v>UINT32_MAX)fail("invalid number");
    return (uint32_t)v;
}
static uint32_t concept(uint32_t offset,unsigned p){if(!p||offset>UINT32_MAX/8)fail("concept ID");return offset*8u+p;}
static char *token(char **p){
    char *q=*p;while(*q==' '||*q=='\t')q++;
    if(!*q)fail("missing token");
    char *s=q;while(*q&&*q!=' '&&*q!='\t')q++;
    if(*q)*q++=0;
    *p=q;return s;
}
static void word(const char *s,uint32_t id,unsigned lang){
    char key[4096],surface[4096];size_t n=0;
    for(;*s;s++){
        unsigned char c=(unsigned char)*s;
        if(lang==1&&c=='+')continue; /* OMW morpheme separator */
        if(n+1>=sizeof(key))fail("word length");
        if(c=='_')c=' ';
        surface[n]=(char)c;
        key[n++]=(char)(c>='A'&&c<='Z'?c+('a'-'A'):c);
    }
    if(!n)return;
    key[n]=surface[n]=0;
    uint32_t k=strput(key),v=strput(surface);
    words=grow(words,&wc,nw+1,sizeof(*words));words[nw++]=(Word){k,v,id,lang};
}
static int order(uint32_t a,uint32_t b){return a>b?1:a<b?-1:0;}
static int syn_cmp(const void *a,const void *b){return order(((const Syn*)a)->id,((const Syn*)b)->id);}
static int word_cmp(const void *a,const void *b){
    const Word *x=a,*y=b;int n=order(x->lang,y->lang);
    if(!n)n=strcmp(pool+x->key,pool+y->key);
    if(!n)n=order(x->id,y->id);
    if(!n)n=strcmp(pool+x->surface,pool+y->surface);
    return n;
}
static int edge_cmp(const void *a,const void *b){
    const Edge*x=a,*y=b;int n=order(x->from,y->from);
    if(!n)n=order(x->to,y->to);
    if(!n)n=order(x->type,y->type);
    return n;
}
static int member_cmp(const void*a,const void*b){
    const Member*x=a,*y=b;int n=order(x->id,y->id);return n?n:order(x->word,y->word);
}
static int exists(uint32_t id){Syn q={id,0,0};return bsearch(&q,syns,ns,sizeof(*syns),syn_cmp)!=NULL;}
static int line(FILE*f,char *buf,size_t len){
    if(!fgets(buf,(int)len,f)){if(ferror(f))fail("read");return 0;}
    size_t n=strlen(buf);
    if(n==len-1&&buf[n-1]!='\n')fail("line too long");
    while(n&&(buf[n-1]=='\r'||buf[n-1]=='\n'))buf[--n]=0;
    return 1;
}
static FILE *open_file(const char *path,const char *mode){FILE*f=fopen(path,mode);if(!f){perror(path);exit(1);}return f;}
static void english(const char *path){
    FILE *f=open_file(path,"rb");char buf[65536];
    while(line(f,buf,sizeof(buf))){
        if(buf[0]<'0'||buf[0]>'9')continue;
        char *gloss=strchr(buf,'|');if(!gloss)fail("missing gloss");*gloss++=0;
        while(*gloss==' ')gloss++;
        char *p=buf;uint32_t offset=number(token(&p),10),category=number(token(&p),10);
        unsigned part=pos(*token(&p));uint32_t id=concept(offset,part),n=number(token(&p),16);
        syns=grow(syns,&sc,ns+1,sizeof(*syns));syns[ns++]=(Syn){id,strput(gloss),category};
        for(uint32_t i=0;i<n;i++){
            char *lemma=token(&p);
            /* Adjective syntactic markers are not part of the lemma. */
            if(part==3){char *mark=strchr(lemma,'(');if(mark)*mark=0;}
            word(lemma,id,0);(void)token(&p);
        }
        n=number(token(&p),10);
        for(uint32_t i=0;i<n;i++){
            const char *kind=token(&p);
            uint32_t off=number(token(&p),10);unsigned targetpos=pos(*token(&p));
            const char *scope=token(&p);
            uint32_t type=!strcmp(kind,"@")?1u:!strcmp(kind,"@i")?2u:!strcmp(kind,"#p")?3u:!strcmp(kind,"%p")?4u:0u;
            if(type&&!strcmp(scope,"0000")&&targetpos){
                edges=grow(edges,&ec,ne+1,sizeof(*edges));edges[ne++]=(Edge){id,concept(off,targetpos),type};
            }
        }
    }
    if(fclose(f))fail("close");
}
static size_t japanese(const char *path){
    FILE*f=open_file(path,"rb");char buf[65536];size_t skipped=0;
    while(line(f,buf,sizeof(buf))){
        if(buf[0]<'0'||buf[0]>'9')continue;
        char *field=strchr(buf,'\t');if(!field)fail("OMW field");*field++=0;
        char *lemma=strchr(field,'\t');if(!lemma)fail("OMW lemma");*lemma++=0;
        if(strcmp(field,"jpn:lemma"))continue;
        char *dash=strchr(buf,'-');if(!dash)fail("OMW identifier");*dash++=0;
        uint32_t id=concept(number(buf,10),pos(*dash));
        if(exists(id))word(lemma,id,1);else skipped++;
    }
    if(fclose(f))fail("close");
    return skipped;
}
static void u32(FILE*f,uint32_t x){
    unsigned char b[4]={(unsigned char)x,(unsigned char)(x>>8),(unsigned char)(x>>16),(unsigned char)(x>>24)};
    if(fwrite(b,1,4,f)!=4)fail("write");
}
int main(int argc,char **argv){
    if(argc!=7){fprintf(stderr,"usage: %s data.noun data.verb data.adj data.adv jpn.tab output.bin\n",argv[0]);return 2;}
    for(int i=1;i<=4;i++)english(argv[i]);
    qsort(syns,ns,sizeof(*syns),syn_cmp);
    for(size_t i=1;i<ns;i++)if(syns[i-1].id==syns[i].id)fail("duplicate synset");
    size_t en=nw,skipped=japanese(argv[5]),ja=nw-en;
    if(ns<110000||en<190000||ja<100000)fail("unexpected corpus size");
    qsort(words,nw,sizeof(*words),word_cmp);
    size_t unique=0;for(size_t i=0;i<nw;i++){if(!unique||word_cmp(&words[unique-1],&words[i]))words[unique++]=words[i];}nw=unique;
    qsort(edges,ne,sizeof(*edges),edge_cmp);
    unique=0;for(size_t i=0;i<ne;i++){if(exists(edges[i].to)&&(!unique||edge_cmp(&edges[unique-1],&edges[i])))edges[unique++]=edges[i];}ne=unique;
    if(nw>UINT32_MAX||ns>UINT32_MAX||ne>UINT32_MAX||np>UINT32_MAX)fail("record overflow");
    members=malloc(nw*sizeof(*members));if(!members)fail("members allocation");
    for(size_t i=0;i<nw;i++)members[i]=(Member){words[i].id,(uint32_t)i};
    qsort(members,nw,sizeof(*members),member_cmp);
    FILE*f=open_file(argv[6],"wb");if(fwrite("MDLEX001",1,8,f)!=8)fail("header");
    u32(f,(uint32_t)nw);u32(f,(uint32_t)ns);u32(f,(uint32_t)ne);u32(f,(uint32_t)nw);u32(f,(uint32_t)np);
    for(size_t i=0;i<nw;i++){u32(f,words[i].key);u32(f,words[i].surface);u32(f,words[i].id);u32(f,words[i].lang);}
    for(size_t i=0;i<ns;i++){u32(f,syns[i].id);u32(f,syns[i].gloss);u32(f,syns[i].category);}
    for(size_t i=0;i<ne;i++){u32(f,edges[i].from);u32(f,edges[i].to);u32(f,edges[i].type);}
    for(size_t i=0;i<nw;i++){u32(f,members[i].id);u32(f,members[i].word);}
    if(fwrite(pool,1,np,f)!=np||fclose(f))fail("pool write");
    printf("synsets=%zu en_members=%zu ja_members=%zu skipped_ja=%zu indexed_words=%zu edges=%zu pool_bytes=%zu\n",ns,en,ja,skipped,nw,ne,np);
    free(words);free(syns);free(edges);free(members);free(pool);return 0;
}
