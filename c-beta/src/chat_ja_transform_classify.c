/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_transform.h"
static bool has(const char*s,const char*const*w,size_t n){for(size_t i=0;i<n;i++)if(strstr(s,w[i]))return true;return false;}
#define HAS(s,arr) has((s),(arr),sizeof(arr)/sizeof*(arr))
static bool tail(const char*s,const char*t){
    size_t n=strlen(s),m=strlen(t);
    if(n>=3&&(!strcmp(s+n-3,"。")||!strcmp(s+n-3,"？")||!strcmp(s+n-3,"！")))n-=3;
    else if(n&&(s[n-1]=='?'||s[n-1]=='!'))n--;
    return n>=m&&!memcmp(s+n-m,t,m);
}
/* Quoted phrases may contain requirements or speculation not asserted
 * by the writer. Mask their bytes before classifying the outer sentence. */
static char *outer(const char*s){
    char*out=chat_dup(s);if(!out)return NULL;
    unsigned depth=0;bool ascii=false;
    for(size_t i=0;s[i];){
        if(!strncmp(s+i,"「",3)||!strncmp(s+i,"『",3)||!strncmp(s+i,"“",3)){depth++;memset(out+i,' ',3);i+=3;continue;}
        if(!strncmp(s+i,"」",3)||!strncmp(s+i,"』",3)||!strncmp(s+i,"”",3)){if(depth)depth--;memset(out+i,' ',3);i+=3;continue;}
        if(s[i]=='"'&&(i==0||s[i-1]!='\\')){ascii=!ascii;out[i++]=' ';continue;}
        if(depth||ascii)out[i]=' ';
        i++;
    }
    return out;
}
static int modal(const char*s){
    static const char*const req[]={"してください","しなさい","すること","すべき","必要がある","しなければならない","お願いします","せよ","要請する"};
    static const char*const maybe[]={"かもしれない","可能性が","と推測","と推定","と思われ","おそらく","だろう","見込み","仮説","未確認","未確定","不明"};
    static const char*const cond[]={"もし","ならば","の場合","ときに","に限り","場合に限","であれば","でなければ","という条件"};
    if(tail(s,"か")||strstr(s,"？")||strchr(s,'?'))return 3;
    if(HAS(s,cond))return 2;
    if(HAS(s,req))return 4;
    if(HAS(s,maybe))return 1;
    if(tail(s,"です")||tail(s,"ます")||tail(s,"である")||tail(s,"だ")||tail(s,"した")||tail(s,"する")||tail(s,"している")||tail(s,"していない")||tail(s,"ない")||tail(s,"ある"))return 0;
    return 5;
}
static int norm(const char*s){
    static const char*const prohibition[]={"してはならない","してはいけない","してはいけません","禁止する","禁止され","禁止事項","無断で"};
    static const char*const obligation[]={"しなければならない","しなければなりません","する義務","すること","必須","してください","しなさい","せよ","必要がある"};
    static const char*const permit[]={"してよい","してもよい","しても構わない","許可する","許可され","認める","許容する"};
    bool a=HAS(s,prohibition),b=HAS(s,obligation),c=HAS(s,permit);
    if((unsigned)a+(unsigned)b+(unsigned)c>1)return 3;
    if(a)return 0;
    if(b)return 1;
    if(c)return 2;
    return 4;
}
static int definition(const char*s){
    bool a=strstr(s,"とは")||strstr(s,"と定義")||strstr(s,"の定義は");
    bool b=strstr(s,"例えば")||strstr(s,"具体例")||strstr(s,"の例は")||strstr(s,"一例");
    if(a&&b)return 2;
    if(a)return 0;
    if(b)return 1;
    return 3;
}
static int question(const char*s){
    static const char*const negative[]={"ではない","でない","しない","していない","されない","できない","ありません","ません","なかった","存在しない","ない。"};
    static const char*const cond[]={"もし","の場合","ならば","であれば","に限り","場合に限","ときは"};
    unsigned bits=0;
    if(strstr(s,"？")||strchr(s,'?')||tail(s,"か"))bits|=1;
    if(HAS(s,negative))bits|=2;
    if(HAS(s,cond))bits|=4;
    if(bits==1)return 0;
    if(bits==2)return 1;
    if(bits==4)return 2;
    if(bits)return 3;
    return 4;
}
static int status(const char*s){
    static const char*const fail[]={"失敗した","失敗です","失敗：","不合格","異常終了","実行不能"};
    static const char*const hold[]={"保留","中断","停止中","待機中"};
    static const char*const unfinished[]={"未完了","未実施","未着手","未完成","実行中","作業中","完了していない"};
    static const char*const complete[]={"完了した","完了です","完了：","合格した","合格です","合格：","全件合格","終了した","完成した","施工済み"};
    bool a=HAS(s,fail),b=HAS(s,hold),c=HAS(s,unfinished),d=HAS(s,complete);
    if((unsigned)a+(unsigned)b+(unsigned)c+(unsigned)d>1)return 4;
    if(d)return 0;
    if(c)return 1;
    if(b)return 2;
    if(a)return 3;
    return 5;
}
bool jt_classify(const JtPlan*p,const JtUnits*u,ChatBuf*b,ChatBuf*proof,bool*complete){
    static const char*const modal_names[]={"断定形の記述（真偽未検証）","推定・不確定","条件","疑問","要求・指示","作用不明"};
    static const char*const norm_names[]={"禁止の記述","義務・要求の記述","許可の記述","複合作用・競合候補","他の記述"};
    static const char*const define_names[]={"定義の記述","具体例の記述","定義と例の混在","他の記述"};
    static const char*const question_names[]={"疑問","否定","条件","複数の作用","他の記述"};
    static const char*const status_names[]={"完了の記述","未完了の記述","保留・中断の記述","失敗・実行不能の記述","複合・競合候補","状態不明"};
    const char*const*names=modal_names;size_t count=sizeof modal_names/sizeof*modal_names;int(*fn)(const char*)=modal;
    if(p->kind==JT_NORM){names=norm_names;count=sizeof norm_names/sizeof*norm_names;fn=norm;}
    if(p->kind==JT_DEFINE){names=define_names;count=sizeof define_names/sizeof*define_names;fn=definition;}
    if(p->kind==JT_QUESTIONS){names=question_names;count=sizeof question_names/sizeof*question_names;fn=question;}
    if(p->kind==JT_STATUS){names=status_names;count=sizeof status_names/sizeof*status_names;fn=status;}
    int group[JT_UNITS];
    for(size_t i=0;i<u->n;i++){
        char *s=jt_span(&u->unit[i]);if(!s)return false;char *x=outer(s);free(s);if(!x)return false;
        group[i]=fn(x);free(x);
        if(group[i]<0||(size_t)group[i]>=count)return false;
    }
    if(!cb_add(b,"原文の記述形式による整理\n"))return false;
    for(size_t g=0;g<count;g++){
        size_t n=0;if(!cb_fmt(b,"\n%s\n",names[g]))return false;
        for(size_t i=0;i<u->n;i++)if(group[i]==(int)g){
            n++;if(!cb_add(b,"- ")||!cb_addn(b,u->unit[i].a,(size_t)(u->unit[i].b-u->unit[i].a))||
                !cb_add(b,"\n")||!jt_proof(proof,p,&u->unit[i],names[g]))return false;
        }
        if(!n&&!cb_add(b,"- 該当する明示記述なし。\n"))return false;
    }
    if(!cb_add(b,"\n分類は文面で観測できる作用に限る。記述された事実、許可、完了などの実際の成立は別途確認が必要。"))return false;
    *complete=true;return true;
}
