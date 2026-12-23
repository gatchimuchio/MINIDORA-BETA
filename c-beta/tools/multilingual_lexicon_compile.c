/* SPDX-License-Identifier: Apache-2.0 */
/* Offline build of language-specific OMW lemma-to-WordNet-3.0 maps.
 * Usage: tool vocabulary.tsv source.tab output.bin. No evaluation input. */
#include "chat_internal.h"
typedef struct {char *word;uint32_t id;} Entry;
static int compare(const void *a,const void *b){
    const Entry *x=a,*y=b;int c=strcmp(x->word,y->word);
    return c?c:x->id>y->id?1:x->id<y->id?-1:0;
}
static bool write32(FILE*f,uint32_t x){
    unsigned char b[4]={(unsigned char)x,(unsigned char)(x>>8),(unsigned char)(x>>16),(unsigned char)(x>>24)};
    return fwrite(b,1,4,f)==4;
}
int main(int argc,char **argv){
    if(argc!=4){fprintf(stderr,"usage: %s vocabulary.tsv source.tab output.bin\n",argv[0]);return 2;}
    Lexicon *base=lexicon_open(argv[1]);FILE *input=chat_fopen(argv[2],"rb");if(!base||!input){lexicon_close(base);if(input)fclose(input);return 1;}
    Entry *a=NULL;size_t n=0,cap=0,skipped=0;char line[65536];bool ok=true;
    while(ok&&fgets(line,sizeof line,input)){
        size_t len=strlen(line);if(len==sizeof line-1&&line[len-1]!='\n'){ok=false;break;}
        while(len&&(line[len-1]=='\r'||line[len-1]=='\n'))line[--len]=0;
        if(!isdigit((unsigned char)line[0]))continue;
        char *dash=strchr(line,'-'),*tab=strchr(line,'\t');if(!dash||!tab||dash+2!=tab){ok=false;break;}
        *dash=0;char *tail=NULL;unsigned long offset=strtoul(line,&tail,10);
        unsigned pos=dash[1]=='n'?LEX_NOUN:dash[1]=='v'?LEX_VERB:dash[1]=='a'||dash[1]=='s'?LEX_ADJ:dash[1]=='r'?LEX_ADV:0;
        if(*tail||!pos||offset>UINT32_MAX/8){ok=false;break;}
        char *field=tab+1,*lemma=strchr(field,'\t');if(!lemma){ok=false;break;}*lemma++=0;
        size_t field_len=strlen(field);
        if(strcmp(field,"lemma")&&(field_len<6||strcmp(field+field_len-6,":lemma")))continue;
        uint32_t id=(uint32_t)offset*8+pos;char gloss[4096];
        if(!lexicon_gloss(base,id,gloss,sizeof gloss)){skipped++;continue;}
        for(char *p=lemma;*p;p++)if(*p=='_')*p=' ';
        if(!*lemma||strlen(lemma)>512||strpbrk(lemma,"\r\n\t")||!chat_utf8(lemma)){skipped++;continue;}
        char *fold=chat_uc_map(lemma,strlen(lemma),UC_TO_FOLD);if(!fold){ok=false;break;}
        char *word=chat_trim(fold);free(fold);if(!word){ok=false;break;}
        if(!*word||strlen(word)>512){free(word);skipped++;continue;}
        if(n==cap){size_t next=cap?cap*2:4096;Entry *p=realloc(a,next*sizeof *a);if(!p){free(word);ok=false;break;}a=p;cap=next;}
        a[n++]=(Entry){word,id};
    }
    if(ferror(input))ok=false;
    fclose(input);lexicon_close(base);
    if(ok&&n){qsort(a,n,sizeof *a,compare);size_t count=0;for(size_t i=0;i<n;i++){if(count&&!compare(a+count-1,a+i))free(a[i].word);else a[count++]=a[i];}n=count;}
    FILE *out=ok&&n?chat_fopen(argv[3],"wb"):NULL;if(!out)ok=false;
    if(ok)ok=fwrite("MDMLX001",1,8,out)==8&&write32(out,(uint32_t)n);
    const char *prev="";
    for(size_t i=0;i<n&&ok;i++){
        size_t p=0,z=strlen(a[i].word);while(p<z&&prev[p]&&prev[p]==a[i].word[p]&&p<255)p++;
        size_t suffix=z-p;unsigned char h[3]={(unsigned char)p,(unsigned char)suffix,(unsigned char)(suffix>>8)};
        ok=fwrite(h,1,3,out)==3&&write32(out,a[i].id)&&fwrite(a[i].word+p,1,suffix,out)==suffix;prev=a[i].word;
    }
    if(out&&fclose(out))ok=false;
    for(size_t i=0;i<n;i++)free(a[i].word);
    free(a);
    if(!ok){remove(argv[3]);return 1;}
    printf("entries=%zu skipped=%zu\n",n,skipped);return 0;
}
