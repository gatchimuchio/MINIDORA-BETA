/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_transform.h"
static bool pref(const char*s,const char*t){return !strncmp(s,t,strlen(t));}
bool jt_parse(const char*input,JtPlan*p){
    *p=(JtPlan){0};if(!input||strlen(input)>CHAT_DOCUMENT_MAX)return true;
    static const struct{const char*head;JtKind kind;} heads[]={
        {"次の文章を箇条書きに",JT_BULLETS},{"次の文章を番号付きの箇条書きに",JT_NUMBERED},
        {"次の文章を重複を除いて整理",JT_DEDUP},{"次の文章の重複文を除去",JT_DEDUP},
        {"次の文章を事実と推定と要求に分けて整理",JT_MODAL},
        {"次の文章を断定と推定と条件と疑問に分けて整理",JT_MODAL},
        {"次の文章の断定と推定と未確定の記述を整理",JT_MODAL},
        {"次の文章の禁止事項と許可事項と義務を整理",JT_NORM},
        {"次の文章を義務と禁止と許可に分類",JT_NORM},
        {"次の文章を話者別に整理",JT_SPEAKER},{"次の会話を話者別に整理",JT_SPEAKER},
        {"次の文章の目的と手段と条件と制約を整理",JT_COORD},
        {"次の文章の明示項目を整理",JT_COORD},
        {"次の文章の定義文と具体例を分けて整理",JT_DEFINE},
        {"次の文章の定義と例を分類",JT_DEFINE},
        {"次の文章から疑問と条件と否定を抽出",JT_QUESTIONS},
        {"次の文章の疑問文と否定文と条件文を整理",JT_QUESTIONS},
        {"次の文章の担当者と期限と作業を整理",JT_RECORD},
        {"次の記録を担当者と期限と作業の表に",JT_RECORD},
        {"次の文章を完了と未完了と保留と失敗に分類",JT_STATUS},
        {"次の文章の状態を整理",JT_STATUS}
    };
    static const char*const verbs[]={"してください","して下さい","してほしい","してくれ","しなさい","して","せよ","すること"};
    const char*s=input;while(*s&&isspace((unsigned char)*s))s++;
    for(size_t i=0;i<sizeof heads/sizeof*heads;i++){
        if(!pref(s,heads[i].head))continue;
        const char*x=s+strlen(heads[i].head);bool command=false;
        for(size_t j=0;j<sizeof verbs/sizeof*verbs;j++)if(pref(x,verbs[j])){x+=strlen(verbs[j]);command=true;break;}
        if(!command&&heads[i].kind!=JT_NUMBERED&&heads[i].kind!=JT_BULLETS&&heads[i].kind!=JT_RECORD)continue;
        while(*x==' '||*x=='\t')x++;
        if(pref(x,"。"))x+=strlen("。");
        if(pref(x,"："))x+=strlen("：");else if(*x==':')x++;else if(*x=='\r'||*x=='\n'){}else continue;
        while(*x&&isspace((unsigned char)*x))x++;
        p->kind=heads[i].kind;p->recognized=true;p->source=x;p->source_length=strlen(x);p->valid=*x!=0;return true;
    }
    return true;
}
/* Unicode quotation and parenthesis scopes are not split on internal
 * punctuation. A line-based view retains each record's original boundary. */
static int opener(const char*s,size_t*n){
    static const char*const a[]={"「","『","（","【","〈","《","［","〔","“","(", "[","{"};
    for(size_t i=0;i<sizeof a/sizeof*a;i++)if(pref(s,a[i])){*n=strlen(a[i]);return (int)i+1;}
    return 0;
}
static int closer(const char*s,size_t*n){
    static const char*const a[]={"」","』","）","】","〉","》","］","〕","”",")", "]","}"};
    for(size_t i=0;i<sizeof a/sizeof*a;i++)if(pref(s,a[i])){*n=strlen(a[i]);return (int)i+1;}
    return 0;
}
static void push(JtUnits*u,const char*a,const char*b,size_t line){
    while(a<b&&isspace((unsigned char)*a))a++;
    while(b>a&&isspace((unsigned char)b[-1]))b--;
    while(b>a&&pref(a,"　"))a+=strlen("　");
    while((size_t)(b-a)>=strlen("　")&&!memcmp(b-strlen("　"),"　",strlen("　")))b-=strlen("　");
    if(b<=a)return;
    if(u->n>=JT_UNITS){u->overflow=true;return;}
    u->unit[u->n++]=(JtUnit){a,b,line};
}
bool jt_split(const char*src,bool lines,JtUnits*u){
    *u=(JtUnits){0};const char*a=src,*p=src;int stack[64];size_t depth=0,line=1,startline=1;bool ascii_quote=false;
    while(*p){
        size_t n=0;int o=opener(p,&n);
        if(!ascii_quote&&o){if(depth>=sizeof stack/sizeof*stack){u->overflow=true;return true;}stack[depth++]=o;p+=n;continue;}
        int c=closer(p,&n);
        if(!ascii_quote&&c){if(!depth||stack[depth-1]!=c){u->unbalanced=true;return true;}depth--;p+=n;continue;}
        if(*p=='"'&&(p==src||p[-1]!='\\')){ascii_quote=!ascii_quote;p++;continue;}
        if(!depth&&!ascii_quote){
            if(*p=='\n'||*p=='\r'){
                push(u,a,p,startline);
                if(*p=='\r'&&p[1]=='\n')p++;
                p++;a=p;line++;startline=line;continue;
            }
            if(!lines&&(pref(p,"。")||pref(p,"？")||pref(p,"！")||*p=='?'||*p=='!')){
                n=(*p=='?'||*p=='!')?1:3;push(u,a,p+n,startline);p+=n;a=p;startline=line;continue;
            }
        }
        if(*p=='\n')line++;
        p++;
    }
    if(depth||ascii_quote){u->unbalanced=true;return true;}
    push(u,a,p,startline);return true;
}
char *jt_span(const JtUnit*u){return chat_slice(u->a,(size_t)(u->b-u->a));}
bool jt_proof(ChatBuf*b,const JtPlan*p,const JtUnit*u,const char*mode){
    return cb_fmt(b,"作用=%s / 原文位置=%zu–%zu / 行=%zu / 原文=",mode,(size_t)(u->a-p->source),(size_t)(u->b-p->source),u->line)&&
        cb_addn(b,u->a,(size_t)(u->b-u->a))&&cb_add(b,"\n");
}
