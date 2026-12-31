/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include "chat_ja_instruction.h"

static bool take(const char **p,const char *word){
    size_t n=strlen(word);if(strncmp(*p,word,n))return false;*p+=n;return true;
}
static bool any(const char **p,const char *const *words,size_t n){
    for(size_t i=0;i<n;i++)if(take(p,words[i]))return true;
    return false;
}
#define ANY(p,...) any(p,(const char*const[]){__VA_ARGS__},sizeof((const char*const[]){__VA_ARGS__})/sizeof(char*))
static bool close_tail(const char *s){
    return !*s||!strcmp(s,"ください")||!strcmp(s,"下さい")||!strcmp(s,"こと")||
        !strcmp(s,"ね")||!strcmp(s,"。")||!strcmp(s,"ください。");
}
static char *quoted(const char **p){
    const char *z=NULL;
    if(take(p,"「"))z="」";
    else if(take(p,"『"))z="』";
    else if(take(p,"\""))z="\"";
    else if(take(p,"“"))z="”";
    if(!z)return NULL;
    const char *a=*p,*b=strstr(a,z);
    if(!b||a==b||(size_t)(b-a)>512)return NULL;
    *p=b+strlen(z);return chat_slice(a,(size_t)(b-a));
}
static bool make_rule(OutContract*out,OutScope scope,OutMeasure measure,char *literal,size_t low,size_t high){
    OutContract d={0};d.handled=true;
    d.rule_count=1;d.rules[0]=(OutRule){scope,measure,0,literal,{low,high,true}};
    bool ok=contract_intersect(out,&d);contract_free(&d);return ok;
}
/* 引用された文字列だけを制約にする。名詞・文を命令へ勝手に変換しない。 */
bool ja_instruction_literal(const char *text,OutScope scope,OutContract *out){
    const char *p=text;
    OutMeasure m=OM_TEXT;
    bool boundary=false;
    if(ANY(&p,"冒頭を","先頭を","冒頭は","先頭は","最初を","最初は","書き出しは","書き出しを")){
        m=OM_PREFIX;boundary=true;
    }else if(ANY(&p,"末尾を","最後を","末尾は","最後は","結びを","締めくくりを")){
        m=OM_SUFFIX;boundary=true;
    }
    char *s=quoted(&p);if(!s)return false;
    bool ok=false;size_t lo=1,hi=SIZE_MAX;
    if(boundary){
        bool match=m==OM_PREFIX?ANY(&p,"で始めて","から始めて","で始める","から始める","とする","にして"):ANY(&p,"で終えて","で終わって","で終わる","で締めて","で締める","とする","にして");
        if(match&&close_tail(p)){
            if(scope==OS_ALL){OutContract d={0};d.handled=true;if(m==OM_PREFIX)d.prefix=s;else d.suffix=s;s=NULL;ok=contract_intersect(out,&d);contract_free(&d);}
            else{ok=make_rule(out,scope,m,s,1,1);s=NULL;}
        }
    }else if(ANY(&p,"から始めて","で始めて","から始める","で始める")){
        if(close_tail(p)){if(scope==OS_ALL){OutContract d={0};d.handled=true;d.prefix=s;s=NULL;ok=contract_intersect(out,&d);contract_free(&d);}else{ok=make_rule(out,scope,OM_PREFIX,s,1,1);s=NULL;}}
    }else if(ANY(&p,"で終えて","で終わって","で終わる","で締めて")){
        if(close_tail(p)){if(scope==OS_ALL){OutContract d={0};d.handled=true;d.suffix=s;s=NULL;ok=contract_intersect(out,&d);contract_free(&d);}else{ok=make_rule(out,scope,OM_SUFFIX,s,1,1);s=NULL;}}
    }else if(ANY(&p,"という文字列を","という語句を","という言葉を","の文字列を","を","の使用を")){
        if(ANY(&p,"一切","決して")){}
        if(ANY(&p,"使わないで","含めないで","使用しないで","使わずに","含まないこと","禁止する","禁止して")){
            if(close_tail(p)){ok=make_rule(out,scope,OM_TEXT,s,0,0);s=NULL;}
        }else{
            bool exact=ANY(&p,"ちょうど","正確に","厳密に");
            bool minimum=ANY(&p,"少なくとも","最低");
            bool maximum=ANY(&p,"最大","多くとも");
            size_t n=0;
            if(ja_instruction_count(&p,&n)&&take(&p,"回")){
                lo=hi=n;
                if(minimum||take(&p,"以上"))hi=SIZE_MAX;
                else if(maximum||ANY(&p,"以下","以内"))lo=0;
                else if(take(&p,"未満")){if(n==0)lo=1;else{lo=0;hi=n-1;}}
            }else if(exact||minimum||maximum){free(s);return false;}
            if(ANY(&p,"ずつ","だけ")){}
            if(ANY(&p,"含めて","入れて","使って","使用して","含める","入れる","使う","使用する","記載して","記載する")&&close_tail(p)){
                ok=make_rule(out,scope,OM_TEXT,s,lo,hi);s=NULL;
            }
        }
    }
    free(s);return ok;
}
