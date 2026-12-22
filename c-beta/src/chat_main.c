/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#ifdef _WIN32
#include <windows.h>
#endif
static const char *path(const char *exe,const char *a,const char *b,char *buf,size_t cap){
    const char *slash=strrchr(exe,'/'),*back=strrchr(exe,'\\');if(back&&(!slash||back>slash))slash=back;
    if(slash){size_t n=(size_t)(slash-exe)+1;size_t m=strlen(a);
        if(n+m<cap){memcpy(buf,exe,n);memcpy(buf+n,a,m+1);FILE *f=chat_fopen(buf,"rb");if(f){fclose(f);return buf;}}}
    FILE *f=chat_fopen(a,"rb");if(f){fclose(f);return a;}return b;
}
static void usage(const char *name){fprintf(stderr,"%s [--knowledge FILE] [--vocabulary FILE] [--memory FILE] [--web|--offline] [--search-provider auto|wiki|general] [--search-endpoint URL] [--once TEXT | --input-file FILE] [--plain] [--trace]\n",name);}
static bool turn(MdChat *c,const char *s,bool trace){MdChatReply r={0};if(!md_chat_turn(c,s,&r)){fprintf(stderr,"入力または判断処理エラー\n");return false;}puts(r.text);if(trace)fprintf(stderr,"resolved=%s actions=%zu web_searches=%zu web_sources=%zu web_failures=%zu web_general=%zu web_wikipedia=%zu web_configured=%zu transport=%s\n",r.resolved?"true":"false",r.decision_actions,r.web_searches,r.web_sources,r.web_failures,r.web_general,r.web_wikipedia,r.web_configured,web_transport());md_chat_reply_free(&r);return true;}
static int run(int argc,char **argv){
#ifdef _WIN32
    SetConsoleCP(CP_UTF8);SetConsoleOutputCP(CP_UTF8);
#endif
    char kbuf[32768],vbuf[32768];
    MdChatConfig cfg={path(argv[0],"data/knowledge.tsv","c-beta/data/knowledge.tsv",kbuf,sizeof(kbuf)),path(argv[0],"data/vocabulary.tsv","c-beta/data/vocabulary.tsv",vbuf,sizeof(vbuf)),NULL,web_available(),NULL,MD_WEB_AUTO};
    const char *endpoint=getenv("MINIDORA_SEARCH_ENDPOINT");if(endpoint&&*endpoint)cfg.search_endpoint=endpoint;
    bool plain=false,trace=false;const char *once=NULL,*input_file=NULL;
    for(int i=1;i<argc;i++){
        const char *a=argv[i];const char **v=NULL;
        if(!strcmp(a,"--knowledge"))v=&cfg.knowledge_path;else if(!strcmp(a,"--vocabulary"))v=&cfg.vocabulary_path;else if(!strcmp(a,"--memory"))v=&cfg.memory_path;else if(!strcmp(a,"--search-endpoint"))v=&cfg.search_endpoint;else if(!strcmp(a,"--once"))v=&once;else if(!strcmp(a,"--input-file"))v=&input_file;
        else if(!strcmp(a,"--search-provider")){
            if(++i==argc){usage(argv[0]);return 2;}
            if(!strcmp(argv[i],"auto"))cfg.web_provider=MD_WEB_AUTO;
            else if(!strcmp(argv[i],"wiki"))cfg.web_provider=MD_WEB_WIKIPEDIA;
            else if(!strcmp(argv[i],"general"))cfg.web_provider=MD_WEB_GENERAL;
            else{usage(argv[0]);return 2;}
        }
        else if(!strcmp(a,"--web"))cfg.web_enabled=true;else if(!strcmp(a,"--offline"))cfg.web_enabled=false;else if(!strcmp(a,"--plain"))plain=true;else if(!strcmp(a,"--trace"))trace=true;else if(!strcmp(a,"--help")){usage(argv[0]);return 0;}else{usage(argv[0]);return 2;}
        if(v){if(++i==argc){usage(argv[0]);return 2;}*v=argv[i];}
    }
    if(once&&input_file){usage(argv[0]);return 2;}
    MdChat *c=md_chat_open(&cfg);if(!c){fprintf(stderr,"知識・語彙・記憶ファイルの初期化に失敗しました。\n");return 2;}
    int rc=0;
    if(once){rc=turn(c,once,trace)?0:1;md_chat_close(c);return rc;}
    if(input_file){
        FILE *f=chat_fopen(input_file,"rb");ChatBuf b={0};
        if(!f){fprintf(stderr,"入力ファイルを開けません。\n");md_chat_close(c);return 2;}
        char buf[4096];size_t n;
        while((n=fread(buf,1,sizeof(buf),f))!=0){
            if(memchr(buf,0,n)||n>CHAT_INPUT_MAX-b.n||!cb_addn(&b,buf,n)){b.failed=true;break;}
        }
        if(ferror(f))b.failed=true;
        fclose(f);char *s=cb_take(&b);
        if(!s)fprintf(stderr,"入力ファイル上限または形式エラー\n");
        rc=s&&turn(c,s,trace)?0:1;free(s);md_chat_close(c);return rc;
    }
    if(!plain)puts("MiniDora C Beta — 自然言語対話（終了: /exit）");
    for(;;){if(!plain){fputs("> ",stdout);fflush(stdout);}ChatBuf b={0};int ch;
        while((ch=fgetc(stdin))!=EOF&&ch!='\n'){char x=(char)ch;if(!ch||b.n>=CHAT_INPUT_MAX)b.failed=true;else cb_addn(&b,&x,1);}
        if(ch==EOF&&!b.n&&!b.failed){free(b.s);break;}char *line=cb_take(&b);if(!line){fprintf(stderr,"入力上限または形式エラー\n");rc=1;continue;}
        char *s=chat_trim(line);free(line);if(!s){rc=1;break;}if(!strcmp(s,"/exit")||!strcmp(s,"終了")){free(s);break;}
        if(*s&&!turn(c,s,trace))rc=1;
        free(s);
    }md_chat_close(c);return rc;
}

#if defined(_WIN32) && defined(_MSC_VER)
int wmain(int argc,wchar_t **argv){
    char **utf8=calloc((size_t)argc+1,sizeof(*utf8));if(!utf8)return 2;
    bool ok=true;
    for(int i=0;i<argc;i++){
        int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,argv[i],-1,NULL,0,NULL,NULL);
        if(n<=0||!(utf8[i]=malloc((size_t)n))||!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,argv[i],-1,utf8[i],n,NULL,NULL)){ok=false;break;}
    }
    int rc=ok?run(argc,utf8):2;for(int i=0;i<argc;i++)free(utf8[i]);free(utf8);return rc;
}
#else
int main(int argc,char **argv){return run(argc,argv);}
#endif
