/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include <limits.h>
struct Lexicon {FILE *f;uint32_t nw,ns,ne,nm,np;uint64_t word,syn,edge,member,pool;};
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
    unsigned char h[28];
    if(!bytes(l,0,h,sizeof(h))||memcmp(h,"MDLEX001",8)){lexicon_close(l);return NULL;}
    l->nw=read32(h+8);l->ns=read32(h+12);l->ne=read32(h+16);l->nm=read32(h+20);l->np=read32(h+24);
    l->word=28;l->syn=l->word+(uint64_t)l->nw*16;l->edge=l->syn+(uint64_t)l->ns*12;
    l->member=l->edge+(uint64_t)l->ne*12;l->pool=l->member+(uint64_t)l->nm*8;
    uint64_t end=l->pool+l->np;
    if(!l->nw||!l->ns||l->nm!=l->nw||!l->np||end>128u*1024u*1024u||fseek(f,0,SEEK_END)||ftell(f)!=(long)end){lexicon_close(l);return NULL;}
    return l;
}
void lexicon_close(Lexicon*l){if(l){fclose(l->f);free(l);}}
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
    *s=(LexSenses){0};if(!l||!text||lang>LEX_JA||pos>LEX_ADV)return true;
    char key[4096];if(!key_make(text,key))return true;
    uint32_t lo=0,hi=l->nw,r[4];int cmp;
    while(lo<hi){uint32_t m=lo+(hi-lo)/2;if(!word_order(l,m,key,lang,&cmp,r))return false;if(cmp<0)lo=m+1;else hi=m;}
    for(uint32_t i=lo;i<l->nw;i++){
        if(!word_order(l,i,key,lang,&cmp,r))return false;
        if(cmp)break;
        if(pos&&r[2]%8!=pos)continue;
        if(s->n&&s->id[s->n-1]==r[2])continue;
        if(s->n==LEX_SENSE_MAX){s->limited=true;break;}
        s->id[s->n++]=r[2];
    }return true;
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
static char *span(const char *s,size_t n){
    char *p=chat_slice(s,n);if(!p)return NULL;
    char *t=chat_trim(p);free(p);if(!t)return NULL;
    n=strlen(t);while(n&&(strchr(".?!",t[n-1])!=NULL))t[--n]=0;
    if(n>=2&&((t[0]=='\"'&&t[n-1]=='\"')||(t[0]=='\''&&t[n-1]=='\''))){memmove(t,t+1,n-2);t[n-2]=0;}
    else if(n>=6&&!strncmp(t,"「",3)&&!strcmp(t+n-3,"」")){memmove(t,t+3,n-6);t[n-6]=0;}
    return t;
}
bool lexicon_request(Lexicon*l,const char*input,char**out,bool*handled){
    *out=NULL;*handled=false;
    if(!input||strlen(input)>512||strpbrk(input,"\r\n;"))return true;
    const char*s=input;while(*s==' ')s++;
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
