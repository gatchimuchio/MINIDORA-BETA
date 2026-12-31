/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_knowledge.h"

/* 原文を日本語意味座標に直接分解する。認識不能と要求内の
 * 未登録座標を区別し、要求が確定した後に語彙一致で別の作用へ落とさない。 */
static bool end(const char *s,const char *t){
    size_t a=strlen(s),b=strlen(t);return a>=b&&!strcmp(s+a-b,t);
}
static bool start(const char*s,const char*t){return !strncmp(s,t,strlen(t));}
static char *part(const char*a,const char*b){
    if(b<a)return NULL;
    char *x=chat_slice(a,(size_t)(b-a));if(!x)return NULL;
    char *v=chat_trim(x);free(x);return v;
}
static bool chop(char*s,const char*t){if(!end(s,t))return false;s[strlen(s)-strlen(t)]=0;return true;}
static bool delimiters(const char*s){
    return strstr(s,"「")||strstr(s,"」")||strstr(s,"『")||strstr(s,"』")||strchr(s,'"')||strchr(s,'\n')||strchr(s,'\r');
}
static const char *strip_request(char*s){
    static const char*const suffix[]={"してください","して下さい","してほしい","して欲しい","してくれ","しなさい","せよ","して","てください","て下さい","てほしい","てくれ","て","すること","をお願いします","をお願い"};
    static const char*const punctuation[]={"。","？","?","！","!"};
    for(size_t i=0;i<sizeof punctuation/sizeof *punctuation;i++)if(chop(s,punctuation[i]))break;
    for(size_t i=0;i<sizeof suffix/sizeof*suffix;i++)if(chop(s,suffix[i]))return suffix[i];
    return NULL;
}
bool jak_subject_exists(const Knowledge*k,const char*s){
    if(!s||!*s)return false;
    for(size_t i=0;i<k->count;i++)if(chat_equal(k->facts[i].subject,s))return true;
    return false;
}
const char *jak_canonical(const Knowledge*k,const char*s){
    const char *a=kb_alias(k,"entity",s);return a&&jak_subject_exists(k,a)?a:NULL;
}
const char *jak_relation(const Knowledge*k,const char*s){
    for(size_t i=0;i<k->count;i++)if(chat_equal(k->facts[i].relation,s)&&!kb_english_surface(s))return k->facts[i].relation;
    static const struct{const char*in,*key;} aliases[]={
        {"意味","定義"},{"何か","定義"},{"上位概念","分類"},{"種類","分類"},
        {"動作原理","原理"},{"仕組み","原理"},{"使用目的","用途"},{"使い道","用途"},
        {"構成要素","構成"},{"部品","構成"},{"インプット","入力"},{"アウトプット","出力"},
        {"数式","式"},{"計算式","式"},{"公式","式"},{"メリット","利点"},{"デメリット","制約"},
        {"制限","制約"},{"限界","制約"},{"例","具体例"},{"特徴","特徴"},{"単位記号","単位"},
        {"場所","所在地"},{"歴史","沿革"},{"コスト","費用"}
    };
    for(size_t i=0;i<sizeof aliases/sizeof*aliases;i++)if(chat_equal(s,aliases[i].in))return aliases[i].key;
    for(size_t i=0;i<k->alias_count;i++)if(start(k->aliases[i].kind,"relation")&&chat_equal(k->aliases[i].alias,s)&&!kb_english_surface(k->aliases[i].canonical))return k->aliases[i].canonical;
    return NULL;
}
void jak_plan_free(JaKPlan*p){
    for(size_t i=0;i<p->subjects;i++)free(p->subject[i]);
    for(size_t i=0;i<p->axes;i++)free(p->axis[i]);
    for(size_t i=0;i<p->filters;i++)free(p->value[i]);
    *p=(JaKPlan){0};
}
static bool append(char**v,size_t*n,size_t cap,const char*key){
    if(!key||!*key||*n>=cap)return false;
    for(size_t i=0;i<*n;i++)if(chat_equal(v[i],key))return false;
    v[*n]=chat_dup(key);if(!v[*n])return false;(*n)++;return true;
}
static const char *separator(const char*s,size_t*width){
    static const char*const seps[]={"および","及び","ならびに","並びに","、","・","，",",","と"};
    const char *p=NULL;*width=0;
    for(size_t i=0;i<sizeof seps/sizeof*seps;i++){
        const char *x=strstr(s,seps[i]);
        if(x&&(!p||x<p||(x==p&&strlen(seps[i])>*width))){p=x;*width=strlen(seps[i]);}
    }
    return p;
}
static bool list(const Knowledge*k,char*s,JaKPlan*p,bool subjects){
    /* A registered compound with a separator is an indivisible entity. */
    char *trim=chat_trim(s);if(!trim)return false;
    const char *whole=subjects?jak_canonical(k,trim):jak_relation(k,trim);
    if(whole){bool ok=subjects?append(p->subject,&p->subjects,JA_K_SUBJECTS,whole):append(p->axis,&p->axes,JA_K_AXES,whole);free(trim);return ok;}
    free(trim);
    const char *a=s;size_t w=0;const char *b=separator(a,&w);
    while(b){
        char *x=part(a,b);if(!x)return false;
        const char *key=subjects?jak_canonical(k,x):jak_relation(k,x);
        bool ok=subjects?append(p->subject,&p->subjects,JA_K_SUBJECTS,key):append(p->axis,&p->axes,JA_K_AXES,key);
        free(x);if(!ok)return false;a=b+w;b=separator(a,&w);
    }
    char *x=chat_trim(a);if(!x)return false;
    const char *key=subjects?jak_canonical(k,x):jak_relation(k,x);
    bool ok=subjects?append(p->subject,&p->subjects,JA_K_SUBJECTS,key):append(p->axis,&p->axes,JA_K_AXES,key);
    free(x);return ok;
}
static bool single(const Knowledge*k,const char*a,const char*b,JaKPlan*p){
    char *s=part(a,b);if(!s)return false;
    const char *key=jak_canonical(k,s);bool ok=append(p->subject,&p->subjects,JA_K_SUBJECTS,key);free(s);return ok;
}
static bool axis_list(const Knowledge*k,const char*a,const char*b,JaKPlan*p){
    char *s=part(a,b);if(!s)return false;
    while(chop(s,"、")){}
    bool ok=list(k,s,p,false);free(s);return ok;
}
static bool subject_list(const Knowledge*k,const char*a,const char*b,JaKPlan*p){
    char *s=part(a,b);if(!s)return false;
    while(chop(s,"、")){}
    bool ok=list(k,s,p,true);free(s);return ok;
}
static const char* marker(const char*s,const char*const*m,size_t n,const char**selected){
    const char *best=NULL;*selected=NULL;
    for(size_t i=0;i<n;i++){
        const char *q=strstr(s,m[i]);if(q&&(!best||q<best||(q==best&&strlen(m[i])>strlen(*selected)))){best=q;*selected=m[i];}
    }
    return best;
}
static bool parse_matrix(const Knowledge*k,char*s,JaKPlan*p){
    const char *const modes[]={"の共通点と相違点を","の共通点と違いを","の共通点を","の相違点を","の違いを","を"};
    const char *m=NULL,*q=marker(s,modes,sizeof modes/sizeof*modes,&m);
    bool compare=end(s,"比較")||end(s,"比較表に")||end(s,"対比")||end(s,"共通点と相違点を整理")||end(s,"差異を整理");
    bool explicit_axis=strstr(s,"の観点で")||strstr(s,"について比較")||strstr(s,"で比較")||strstr(s,"で対比")||strstr(s,"の観点から");
    if(q&&m&&!strcmp(m,"を")&&!compare)return false;
    if(!q||!explicit_axis)return false;
    p->recognized=true;p->kind=JA_K_MATRIX;p->table=strstr(s,"比較表")!=NULL;
    if(!strcmp(m,"の共通点を"))p->kind=JA_K_COMMON;
    if(!strcmp(m,"の相違点を")||!strcmp(m,"の違いを"))p->kind=JA_K_DIFFERENT;
    if(!subject_list(k,s,q,p)||p->subjects<2)return true;
    const char *a=q+strlen(m);if(start(a,"、"))a+=strlen("、");
    static const char *const ends[]={"の観点で","の観点から","について比較","で比較","で対比","を比較表に","で比較表に"};
    const char *e=NULL,*b=marker(a,ends,sizeof ends/sizeof*ends,&e);
    if(!b||b==a)return true;
    const char *tail=b+strlen(e);
    if(*tail&&!chat_equal(tail,"説明")&&!chat_equal(tail,"整理")&&!chat_equal(tail,"比較")&&!chat_equal(tail,"対比")&&!chat_equal(tail,"比較表に")&&!chat_equal(tail,"表に"))return true;
    p->valid=axis_list(k,a,b,p)&&p->axes>0;
    return true;
}
static bool parse_overview(const Knowledge*k,char*s,JaKPlan*p){
    static const char *const endings[]={"の登録知識を全項目一覧に","の登録知識を一覧に","の知識項目をすべて一覧に","の知識項目を一覧に","の登録属性を一覧に"};
    for(size_t i=0;i<sizeof endings/sizeof*endings;i++)if(end(s,endings[i])){
        p->recognized=true;p->kind=JA_K_ALL;p->valid=single(k,s,s+strlen(s)-strlen(endings[i]),p);return true;
    }
    const char *q=strstr(s,"について、");size_t n=strlen("について、");
    if(!q){q=strstr(s,"について");n=strlen("について");}
    if(!q)return false;
    const char *a=q+n;const char *b=s+strlen(s);
    static const char*const tails[]={"をまとめ","を整理","を説明","を一覧に","を表に","を列挙","を比較"};
    bool found=false;for(size_t i=0;i<sizeof tails/sizeof*tails;i++)if(end(s,tails[i])){b-=strlen(tails[i]);found=true;p->table=strstr(tails[i],"表")!=NULL;break;}
    if(!found||b<=a)return false;
    size_t w=0;if(!separator(a,&w))return false;
    p->recognized=true;p->kind=JA_K_MATRIX;
    p->valid=single(k,s,q,p)&&axis_list(k,a,b,p)&&p->axes>=2;
    return true;
}
static bool parse_hierarchy(const Knowledge*k,char*s,JaKPlan*p){
    static const struct{const char*tail;JaKKind kind;} forms[]={
        {"の直接の下位概念を一覧に",JA_K_CHILDREN},{"の直接下位概念を列挙",JA_K_CHILDREN},
        {"の直接の上位概念を一覧に",JA_K_PARENTS},{"の上位概念を列挙",JA_K_PARENTS},
        {"の下位概念を一覧に",JA_K_DESCENDANTS},{"の下位概念を列挙",JA_K_DESCENDANTS},
        {"の登録下位概念を列挙",JA_K_DESCENDANTS},{"の分類階層を説明",JA_K_PARENTS}
    };
    for(size_t i=0;i<sizeof forms/sizeof*forms;i++)if(end(s,forms[i].tail)){
        p->kind=forms[i].kind;p->recognized=true;
        const char *a=s,*b=s+strlen(s)-strlen(forms[i].tail);
        char *x=part(a,b);if(!x)return true;
        const char *key=kb_alias(k,"entity",x);
        /* A category may be a value without a separate definition; accept
         * only if registered as a class coordinate, never an unknown label. */
        bool known=jak_subject_exists(k,key);
        for(size_t j=0;!known&&j<k->count;j++)if(chat_equal(k->facts[j].relation,"分類")&&chat_equal(k->facts[j].value,key))known=true;
        p->valid=known&&append(p->subject,&p->subjects,JA_K_SUBJECTS,key);free(x);return true;
    }
    const char*const tails[]={"への分類経路を説明","への分類経路を示","への分類根拠を示","への分類経路を列挙"};
    for(size_t i=0;i<sizeof tails/sizeof*tails;i++)if(end(s,tails[i])){
        p->kind=JA_K_PATH;p->recognized=true;const char *q=strstr(s,"から");if(!q)return true;
        char *a=part(s,q),*b=part(q+strlen("から"),s+strlen(s)-strlen(tails[i]));
        if(!a||!b){free(a);free(b);return true;}
        const char *ka=jak_canonical(k,a),*kb=kb_alias(k,"entity",b);bool known=jak_subject_exists(k,kb);
        for(size_t j=0;!known&&j<k->count;j++)if(chat_equal(k->facts[j].relation,"分類")&&chat_equal(k->facts[j].value,kb))known=true;
        p->valid=ka&&known&&append(p->subject,&p->subjects,JA_K_SUBJECTS,ka)&&append(p->subject,&p->subjects,JA_K_SUBJECTS,kb);
        free(a);free(b);return true;
    }
    return false;
}
static bool parse_select(const Knowledge*k,char*s,JaKPlan*p){
    static const char*const tails[]={"である登録概念を列挙","である登録概念を一覧に","に一致する登録概念を列挙","である登録対象を列挙"};
    bool found=false;
    for(size_t i=0;i<sizeof tails/sizeof*tails;i++)if(chop(s,tails[i])){found=true;break;}
    if(!found)return false;
    p->recognized=true;p->kind=JA_K_SELECT;
    const char *a=s;
    while(*a){
        const char *b=strstr(a,"で、");if(!b)b=a+strlen(a);
        const char *eq=strstr(a,"が");
        if(!eq||eq>=b||p->filters>=JA_K_FILTERS)return true;
        char *rk=part(a,eq),*v=part(eq+strlen("が"),b);
        const char *r=rk?jak_relation(k,rk):NULL;
        if(!r||!v||!*v||strstr(v,"が")||!append(p->axis,&p->axes,JA_K_AXES,r)){
            free(rk);free(v);return true;
        }
        free(rk);p->value[p->filters++]=v;
        if(!*b)break;
        a=b+strlen("で、");
    }
    p->valid=p->filters>0&&p->axes==p->filters;return true;
}
static bool parse_chain(const Knowledge*k,char*s,JaKPlan*p){
    static const char *const tails[]={"の入出力接続を検証","の入出力連鎖を検証","の接続可能性を入出力で説明","の入出力接続を説明"};
    for(size_t i=0;i<sizeof tails/sizeof*tails;i++)if(end(s,tails[i])){
        p->kind=JA_K_CHAIN;p->recognized=true;char *v=part(s,s+strlen(s)-strlen(tails[i]));
        if(!v)return true;
        /* Preserve explicit order in the original coordinate sequence. */
        bool ok=true;const char *a=v,*b=strstr(a,"から");
        while(b&&ok){ok=single(k,a,b,p);a=b+strlen("から");b=strstr(a,"から");}
        if(ok)ok=single(k,a,a+strlen(a),p);
        free(v);p->valid=ok&&p->subjects>=2;return true;
    }
    return false;
}
bool jak_parse(const Knowledge*k,const char*input,JaKPlan*p){
    *p=(JaKPlan){0};
    if(!input||strlen(input)>CHAT_QUERY_MAX||delimiters(input))return true;
    char*s=chat_trim(input);if(!s)return false;
    if(!strip_request(s)){free(s);return true;}
    if(start(s,"登録知識から、"))memmove(s,s+strlen("登録知識から、"),strlen(s+strlen("登録知識から、"))+1);
    bool matched=parse_hierarchy(k,s,p)||parse_chain(k,s,p)||parse_select(k,s,p)||parse_matrix(k,s,p)||parse_overview(k,s,p);
    (void)matched;free(s);return true;
}

/* Bind a known subject and a known single relationship to an exact Japanese
 * question shell before operator words or numeric punctuation are considered.
 * This also preserves prior sentence style by returning a normal SemPlan. */
bool ja_exact_fact_plan(const Knowledge*k,const char*input,SemPlan*p){
    *p=(SemPlan){0};if(!input||strlen(input)>CHAT_QUERY_MAX||delimiters(input))return true;
    char*s=chat_trim(input);if(!s)return false;
    bool qmark=chop(s,"？")||chop(s,"?");(void)chop(s,"。");
    static const char*const enders[]={"は何ですか","は何でしょうか","は何か","は何","はどれですか","はどれ","を教えてください","を教えて","を説明してください"};
    bool question=false;
    for(size_t i=0;i<sizeof enders/sizeof*enders;i++)if(chop(s,enders[i])){question=true;break;}
    if(!question&&qmark)question=chop(s,"は");
    if(!question){free(s);return true;}
    const char *hit= strstr(s,"の");const char *selected_subject=NULL,*selected_relation=NULL;
    char*owner=NULL;
    while(hit){
        char*a=part(s,hit),*b=chat_trim(hit+strlen("の"));
        if(!a||!b){free(a);free(b);free(owner);free(s);return false;}
        const char*subject=jak_canonical(k,a),*relation=jak_relation(k,b);
        if(subject&&relation){
            bool exists=false;
            for(size_t i=0;i<k->count;i++)if(chat_equal(k->facts[i].subject,subject)&&chat_equal(k->facts[i].relation,relation)){exists=true;break;}
            if(exists){
                if(selected_subject&&(!chat_equal(selected_subject,subject)||!chat_equal(selected_relation,relation))){free(a);free(b);free(owner);free(s);return true;}
                if(!selected_subject){owner=chat_dup(subject);if(!owner){free(a);free(b);free(s);return false;}selected_subject=owner;selected_relation=relation;}
            }
        }
        free(a);free(b);hit=strstr(hit+strlen("の"),"の");
    }
    if(selected_subject){
        p->frames[0]=(SemFrame){SEM_LOOKUP,owner,chat_dup(selected_relation),NULL,false};
        if(!p->frames[0].relation){free(owner);free(s);return false;}
        p->count=1;p->handled=true;p->style=SEM_PROSE;
    }else free(owner);
    free(s);return true;
}
