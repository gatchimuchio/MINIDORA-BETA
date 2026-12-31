/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include "chat_ja_instruction.h"

static bool take(const char **p,const char *word){
    const size_t n=strlen(word);if(strncmp(*p,word,n))return false;*p+=n;return true;
}
static bool any(const char **p,const char *const *words,size_t n){
    for(size_t i=0;i<n;i++)if(take(p,words[i]))return true;
    return false;
}
#define ANY(p,...) any(p,(const char*const[]){__VA_ARGS__},sizeof((const char*const[]){__VA_ARGS__})/sizeof(char*))
static void white(const char **p){
    while(isspace((unsigned char)**p)||!strncmp(*p,"　",3)){if(**p==' '||isspace((unsigned char)**p))(*p)++;else *p+=3;}
}
static bool end_clause(const char *p){
    return ANY(&p,"としてください","にしてください","で答えてください","で回答してください","で書いてください","で記述してください","に収めてください","とする","にする","で答えて","で回答して","で書いて","で記述して","に収めて","にして","で構成して","で構成する","に制限して","に制限する","に限定して","に限定する","でお願いします","でお願い","で","とし","以内","こと")?
           (*p==0||!strcmp(p,"。")):!*p;
}
static int unit(const char **p){
    static const struct{const char*surface;int axis;} units[]={
        {"番号付きの項目",OUT_NUMBERED},{"番号付き項目",OUT_NUMBERED},{"番号付きリスト項目",OUT_NUMBERED},
        {"箇条書き項目",OUT_BULLETS},{"箇条書き",OUT_BULLETS},{"個の箇条書き",OUT_BULLETS},{"件の箇条書き",OUT_BULLETS},
        {"個の項目",OUT_ITEMS},{"件の項目",OUT_ITEMS},{"項目",OUT_ITEMS},
        {"個の段落",OUT_PARAGRAPHS},{"つの段落",OUT_PARAGRAPHS},{"段落",OUT_PARAGRAPHS},
        {"文字",OUT_CHARACTERS},{"個の文",OUT_SENTENCES},{"つの文",OUT_SENTENCES},{"文章",OUT_SENTENCES},{"文",OUT_SENTENCES},
        {"字",OUT_CHARACTERS},{"行",OUT_LINES},
        {"単語",OUT_WORDS},{"語",OUT_WORDS},{"英字",OUT_LETTERS},{"数字",OUT_DIGITS},
        {"個の見出し",OUT_TITLES},{"つの見出し",OUT_TITLES},{"見出し",OUT_TITLES}
    };
    for(size_t i=0;i<sizeof units/sizeof *units;i++)if(take(p,units[i].surface))return units[i].axis;
    return -1;
}
static bool count_clause(const char *p,OutScope scope,OutContract*out){
    white(&p);
    bool minimum=ANY(&p,"少なくとも","最低","下限");
    bool maximum=ANY(&p,"多くとも","最大","上限");
    bool exact=ANY(&p,"ちょうど","きっかり","正確に","厳密に","合計","全");
    (void)exact;
    size_t n=0,m=0;int u=-1;
    if(!ja_instruction_count(&p,&n))return false;
    white(&p);u=unit(&p);
    bool range=false;
    if(ANY(&p,"から","〜","～","-","―")){
        if(minimum||maximum||!ja_instruction_count(&p,&m))return false;
        int u2=unit(&p);if(u>=0&&u2>=0&&u!=u2)return false;
        if(u<0)u=u2;
        if(u<0)return false;
        (void)ANY(&p,"まで","の範囲");
        range=true;
    }
    if(u<0)return false;
    size_t lo=n,hi=n;
    if(range)hi=m;
    else if(minimum||take(&p,"以上"))hi=SIZE_MAX;
    else if(maximum||ANY(&p,"以内","以下"))lo=0;
    else if(take(&p,"未満")){lo=0;hi=n?n-1:0;if(!n){lo=1;hi=0;}}
    else if(ANY(&p,"を超えて","より多く")){lo=n+1;hi=SIZE_MAX;}
    (void)ANY(&p,"ずつ","だけ");
    if(!end_clause(p))return false;
    OutContract d={0};d.handled=true;d.contradictory=lo>hi;
    if(scope==OS_ALL){d.range[u]=(OutRange){lo,hi,true};if(lo>0&&u==OUT_BULLETS)d.bullets=true;if(lo>0&&u==OUT_NUMBERED)d.numbered=true;}
    else{d.rule_count=1;d.rules[0]=(OutRule){scope,OM_UNIT,u,NULL,{lo,hi,true}};}
    bool ok=contract_intersect(out,&d);contract_free(&d);return ok;
}
/* 所有者を先に決め、各単位の制約と全体制約を混同しない。 */
bool ja_instruction_clause(const char *text,OutContract*out){
    const char*p=text;OutScope scope=OS_ALL;bool owned=false;
    if(!p||!*p||!chat_utf8(p))return false;
    white(&p);
    if(ANY(&p,"回答全体は","回答全体を","応答全体は","応答全体を","返答全体は","返答全体を","出力全体は","出力全体を",
           "回答には","回答の中に","回答は","回答を","回答に","返答は","返答を","応答は","応答を","出力は","出力を","全体は","全体を"))owned=true;
    else if(ANY(&p,"各段落は","各段落を","各段落に","各段落の","段落ごとに","一段落につき")){scope=OS_PARAGRAPH;owned=true;}
    else if(ANY(&p,"各文は","各文を","各文に","各文の","文ごとに","一文につき")){scope=OS_SENTENCE;owned=true;}
    else if(ANY(&p,"各行は","各行を","各行に","各行の","行ごとに","一行につき")){scope=OS_LINE;owned=true;}
    else if(ANY(&p,"各項目は","各項目を","各項目に","各項目の","項目ごとに","一項目につき")){scope=OS_ITEM;owned=true;}
    white(&p);(void)ANY(&p,"必ず","全て","すべて");
    if(ja_instruction_literal(p,scope,out))return true;
    if(count_clause(p,scope,out))return true;
    if(scope!=OS_ALL)return false;
    OutContract d={0};
    /* Closed commands, not keyword containment. */
    if(!strcmp(p,"箇条書きにしてください")||!strcmp(p,"箇条書きにして")||!strcmp(p,"箇条書きで回答してください")||!strcmp(p,"箇条書き形式で出力してください"))d.bullets=true;
    else if(!strcmp(p,"番号付きリストにしてください")||!strcmp(p,"番号付きリストにして")||!strcmp(p,"番号付きの箇条書きで")||!strcmp(p,"連番付きの項目にして"))d.numbered=true;
    else if(!strcmp(p,"JSONで出力してください")||!strcmp(p,"JSON形式にしてください")||!strcmp(p,"JSONとして返してください"))d.json=true;
    else if(!strcmp(p,"読点を使用しないでください")||!strcmp(p,"カンマを使わないでください")||!strcmp(p,"読点を含めないでください"))d.no_comma=true;
    else if(!strcmp(p,"英字をすべて大文字にしてください")||!strcmp(p,"英字をすべて大文字にして")||!strcmp(p,"英字は大文字のみ"))d.uppercase=true;
    else if(!strcmp(p,"英字をすべて小文字にしてください")||!strcmp(p,"英字をすべて小文字にして")||!strcmp(p,"英字は小文字のみ"))d.lowercase=true;
    else{(void)owned;return false;}
    d.handled=true;return contract_intersect(out,&d);
}
