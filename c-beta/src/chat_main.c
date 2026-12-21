/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#ifdef _WIN32
#include <windows.h>
#endif
static const char *path(const char *a,const char *b){FILE *f=fopen(a,"rb");if(f){fclose(f);return a;}return b;}
static void usage(const char *name){fprintf(stderr,"%s [--knowledge FILE] [--vocabulary FILE] [--memory FILE] [--web|--offline] [--search-endpoint HTTPS_URL] [--once TEXT] [--plain] [--trace]\n",name);}
static bool turn(MdChat *c,const char *s,bool trace){MdChatReply r={0};if(!md_chat_turn(c,s,&r)){fprintf(stderr,"入力または判断処理エラー\n");return false;}puts(r.text);if(trace)fprintf(stderr,"resolved=%s actions=%zu web_searches=%zu web_sources=%zu web_failures=%zu\n",r.resolved?"true":"false",r.decision_actions,r.web_searches,r.web_sources,r.web_failures);md_chat_reply_free(&r);return true;}
int main(int argc,char **argv){
#ifdef _WIN32
    SetConsoleCP(CP_UTF8);SetConsoleOutputCP(CP_UTF8);
#endif
    MdChatConfig cfg={path("data/knowledge.tsv","c-beta/data/knowledge.tsv"),path("data/vocabulary.tsv","c-beta/data/vocabulary.tsv"),NULL,web_available(),NULL};
    const char *endpoint=getenv("MINIDORA_SEARCH_ENDPOINT");if(endpoint&&*endpoint)cfg.search_endpoint=endpoint;
    bool plain=false,trace=false;const char *once=NULL;
    for(int i=1;i<argc;i++){
        const char *a=argv[i];const char **v=NULL;
        if(!strcmp(a,"--knowledge"))v=&cfg.knowledge_path;else if(!strcmp(a,"--vocabulary"))v=&cfg.vocabulary_path;else if(!strcmp(a,"--memory"))v=&cfg.memory_path;else if(!strcmp(a,"--search-endpoint"))v=&cfg.search_endpoint;else if(!strcmp(a,"--once"))v=&once;
        else if(!strcmp(a,"--web"))cfg.web_enabled=true;else if(!strcmp(a,"--offline"))cfg.web_enabled=false;else if(!strcmp(a,"--plain"))plain=true;else if(!strcmp(a,"--trace"))trace=true;else if(!strcmp(a,"--help")){usage(argv[0]);return 0;}else{usage(argv[0]);return 2;}
        if(v){if(++i==argc){usage(argv[0]);return 2;}*v=argv[i];}
    }
    MdChat *c=md_chat_open(&cfg);if(!c){fprintf(stderr,"知識・語彙・記憶ファイルの初期化に失敗しました。\n");return 2;}
    int rc=0;
    if(once){rc=turn(c,once,trace)?0:1;md_chat_close(c);return rc;}
    if(!plain)puts("MiniDora C Beta — 自然言語対話（終了: /exit）");
    for(;;){if(!plain){fputs("> ",stdout);fflush(stdout);}ChatBuf b={0};int ch;
        while((ch=fgetc(stdin))!=EOF&&ch!='\n'){char x=(char)ch;if(!ch||b.n>=CHAT_TEXT_MAX)b.failed=true;else cb_addn(&b,&x,1);}
        if(ch==EOF&&!b.n&&!b.failed){free(b.s);break;}char *line=cb_take(&b);if(!line){fprintf(stderr,"入力上限または形式エラー\n");rc=1;continue;}
        char *s=chat_trim(line);free(line);if(!s){rc=1;break;}if(!strcmp(s,"/exit")||!strcmp(s,"終了")){free(s);break;}
        if(*s&&!turn(c,s,trace))rc=1;
        free(s);
    }md_chat_close(c);return rc;
}
