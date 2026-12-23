/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
static bool starts(const char *s,const char *p){size_t n=strlen(p);if(strlen(s)<n)return false;char *x=chat_slice(s,n);bool b=x&&chat_equal(x,p);free(x);return b;}
static bool ends(const char *s,const char *p){size_t a=strlen(s),b=strlen(p);return a>=b&&chat_equal(s+a-b,p);}
static char *clean_question(const char *s){
    char *p=chat_trim(s);if(!p)return NULL;
    const char *punct[]={"?","？","。","！","!"};
    bool more=true;while(more){more=false;for(size_t i=0;i<5;i++)if(ends(p,punct[i])){p[strlen(p)-strlen(punct[i])]=0;more=true;}}
    char *r=chat_trim(p);free(p);return r;
}
static char *after_prefix(const char *s,const char *p){return chat_trim(s+strlen(p));}
static char *before(const char *s,const char *p){const char *a=strstr(s,p);return a?chat_slice(s,(size_t)(a-s)):NULL;}
static char *canon(const Knowledge *k,const char *kind,const char *s){
    char *t=clean_question(s);if(!t)return NULL;const char *p=kb_alias(k,kind,t);char *r=chat_dup(p);free(t);return r;
}
static bool contains_any(const char *s,const char *const *words,size_t n){
    for(size_t i=0;i<n;i++)if(chat_contains(s,words[i]))return true;
    return false;
}
static bool take_subject(ChatQuery *q,const Knowledge *k,const char *s){
    char *t=canon(k,"entity",s);if(!t||!*t){free(t);return false;}free(q->subject);q->subject=t;return true;
}
static bool split_property(const Knowledge *k,char *str,ChatQuery *q){
    const char *p=strstr(str,"の");
    if(p&&p!=str&&p[strlen("の")]){
        char *s=chat_slice(str,(size_t)(p-str));const char *rel=kb_alias(k,"relation",p+strlen("の"));
        bool ok=s&&take_subject(q,k,s)&&chat_text(&q->relation,rel);free(s);return ok;
    }return take_subject(q,k,str);
}
static bool parse_memory(const Knowledge *k,const char *text,ChatQuery *q){
    char *t=chat_trim(text);if(!t)return false;
    while(*t==':'||*t==' '){memmove(t,t+1,strlen(t));}
    if(starts(t,"："))memmove(t,t+3,strlen(t+3)+1);
    const char *sep=NULL;size_t width=0;const char *choices[]={"=","は"," is "," = ",":"};
    for(size_t i=0;i<5;i++){sep=strstr(t,choices[i]);if(sep&&sep!=t){width=strlen(choices[i]);break;}sep=NULL;}
    if(sep){
        char *left=chat_slice(t,(size_t)(sep-t)),*right=chat_trim(sep+width);
        bool ok=left&&right&&*right&&split_property(k,left,q)&&chat_text(&q->value,right);
        free(left);free(right);free(t);return ok;
    }bool ok=split_property(k,t,q);free(t);return ok;
}
static bool math_like(const char *s){
    size_t digits=0;for(const unsigned char *p=(const unsigned char*)s;*p;p++)if(*p>='0'&&*p<='9')digits++;
    bool full=chat_contains(s,"０")||chat_contains(s,"１")||chat_contains(s,"２")||chat_contains(s,"３")||chat_contains(s,"４")||chat_contains(s,"５")||chat_contains(s,"６")||chat_contains(s,"７")||chat_contains(s,"８")||chat_contains(s,"９");
    if(!digits&&!full)return false;
    const char *ops[]={"+","-","*","/","^","×","÷","＋","－","％","%","足す","引く","かける","割る","平方根","sqrt","計算","calculate","compute","evaluate","convert","換算","何km","何m","何kg","何g","何℃","何度","何秒","何分"};
    return contains_any(s,ops,sizeof(ops)/sizeof(*ops));
}
static char *trim_after_colon(const char *p){if(!p)return NULL;while(*p==' '||*p==':')p++;if(starts(p,"："))p+=3;return chat_trim(p);}
void query_free(ChatQuery *q){free(q->subject);free(q->other);free(q->relation);free(q->text);free(q->value);*q=(ChatQuery){0};}
static bool lexical_class_request(const Knowledge*k,const char*s,ChatQuery*q){
    if(!k->lexicon)return false;
    const char *a=s,*sep=NULL,*end=s+strlen(s);size_t width=0;
    if(starts(s,"is ")){a=s+3; /* the subject may have its own article */
        if(starts(a,"a "))a+=2;else if(starts(a,"an "))a+=3;else if(starts(a,"the "))a+=4;
        for(const char*p=a;*p;p++){
            if(starts(p," a ")){sep=p;width=3;break;}
            if(starts(p," an ")){sep=p;width=4;break;}
        }
    }else{
        sep=strstr(s,"は");if(sep)width=strlen("は");
        const char*tail[]={"の一種ですか","の一種でしょうか","の一種か","に属しますか","に属するか"};
        bool found=false;
        for(size_t i=0;i<sizeof tail/sizeof *tail;i++)if(ends(s,tail[i])){end-=strlen(tail[i]);found=true;break;}
        if(!found)sep=NULL;
    }
    if(!sep||sep<=a||sep+width>=end)return false;
    char*x=chat_slice(a,(size_t)(sep-a)),*y=chat_slice(sep+width,(size_t)(end-sep-width));
    if(!x||!y){free(x);free(y);return false;}
    LexSenses xs,ys;
    bool ok=lexicon_nominal_senses(k->lexicon,x,chat_is_english(x)?LEX_EN:LEX_JA,&xs)&&
        lexicon_nominal_senses(k->lexicon,y,chat_is_english(y)?LEX_EN:LEX_JA,&ys)&&xs.n&&ys.n;
    if(ok){q->intent=CHAT_PROVE;q->subject=x;q->other=y;q->lexical_class=true;}
    else{free(x);free(y);}
    return ok;
}

bool language_parse(const Knowledge *k,const char *input,const char *topic,const char *last_relation,ChatQuery *q){
    *q=(ChatQuery){0};q->english=chat_is_english(input);
    char *s=clean_question(input);if(!s)return false;
    q->relation=chat_dup("definition");q->text=chat_dup(input);if(!q->relation||!q->text){free(s);query_free(q);return false;}
    const char *memory_prefix[]={"覚えて","記憶して","remember ","記憶：","記憶:"};
    for(size_t i=0;i<5;i++)if(starts(s,memory_prefix[i])){
        q->intent=CHAT_REMEMBER;char *t=trim_after_colon(s+strlen(memory_prefix[i]));
        if(t){parse_memory(k,t,q);free(t);}if(!q->value)q->intent=CHAT_CLARIFY;
        if(q->relation&&chat_equal(q->relation,"definition"))chat_text(&q->relation,"memory");
        free(s);return true;
    }
    const char *forget_prefix[]={"忘れて","削除して","forget "};
    for(size_t i=0;i<3;i++)if(starts(s,forget_prefix[i])){
        q->intent=CHAT_FORGET;char *t=trim_after_colon(s+strlen(forget_prefix[i]));
        if(t){parse_memory(k,t,q);free(t);}free(s);return true;
    }
    if(ends(s,"と覚えて")||ends(s,"と記憶して")){
        const char *suffix=ends(s,"と覚えて")?"と覚えて":"と記憶して";s[strlen(s)-strlen(suffix)]=0;
        q->intent=CHAT_REMEMBER;parse_memory(k,s,q);if(!q->value)q->intent=CHAT_CLARIFY;
        if(q->relation&&chat_equal(q->relation,"definition"))chat_text(&q->relation,"memory");
        free(s);return true;
    }
    const char *summ[]={"要約して","要約","summarize","summary of"};
    for(size_t i=0;i<4;i++)if(starts(s,summ[i])){
        q->intent=CHAT_SUMMARIZE;char *t=trim_after_colon(input+strlen(summ[i]));if(t){free(q->text);q->text=t;}
        free(s);return true;
    }
    if(ends(s,"を要約して")){q->intent=CHAT_SUMMARIZE;s[strlen(s)-strlen("を要約して")]=0;chat_text(&q->text,s);free(s);return true;}
    const char *web[]={"検索して","検索","調べて","search for ","search "};
    for(size_t i=0;i<5;i++)if(starts(s,web[i])){
        q->intent=CHAT_SEARCH;char *t=trim_after_colon(s+strlen(web[i]));if(t){free(q->text);q->text=t;}free(s);return true;
    }
    if(ends(s,"を検索して")||ends(s,"を調べて")){
        q->intent=CHAT_SEARCH;const char *tail=ends(s,"を検索して")?"を検索して":"を調べて";s[strlen(s)-strlen(tail)]=0;chat_text(&q->text,s);free(s);return true;
    }
    const char *recall[]={"さっき何","前の質問","前回の質問","何を聞いた","what did i ask","previous question","last question"};
    if(contains_any(s,recall,7)){q->intent=CHAT_RECALL;free(s);return true;}
    const char *social[]={"こんにちは","こんばんは","おはよう","ありがとう","hello","hi","thanks","thank you","ありがとうございます","おはようございます"};
    for(size_t i=0;i<10;i++)if(chat_equal(s,social[i])){q->intent=CHAT_SOCIAL;free(s);return true;}
    if(math_like(s)){q->intent=CHAT_CALCULATE;free(s);return true;}
    /* A terminal sentence mark is not part of a query coordinate.
       Preserve the original input and payloads already parsed above. */
    if(ends(s,"."))s[strlen(s)-1]=0;
    char *entities[4]={0};size_t n=kb_entities(k,s,entities,4);
    const char *compare_words[]={"違い","比較","相違","difference","compare"," versus "," vs ","とどちら"};
    bool comp=contains_any(s,compare_words,8);
    if(comp){
        q->intent=CHAT_COMPARE;
        if(n>=2){q->subject=entities[0];q->other=entities[1];entities[0]=entities[1]=NULL;}
        else{
            const char *sep=strstr(s,"と");size_t w=3;if(!sep){sep=strstr(s," vs ");w=4;}if(!sep){sep=strstr(s," and ");w=5;}
            if(sep){char *x=chat_slice(s,(size_t)(sep-s)),*y=chat_dup(sep+w);
                if(x&&y){const char *suffixes[]={"の違い","の比較","を比較","は何","について","とは"};
                    for(size_t i=0;i<6;i++){char *t=strstr(y,suffixes[i]);if(t)*t=0;}
                    q->subject=canon(k,"entity",starts(x,"compare ")?x+8:x);q->other=canon(k,"entity",y);}
                free(x);free(y);
            }
        }
        for(size_t i=0;i<n;i++)free(entities[i]);
        free(s);return true;
    }
    const char *prove_words[]={"の一種","に属する","is a ","is an ","are a ","は分類上","は何の仲間"};
    if(n>=2&&(contains_any(s,prove_words,7)||(starts(s,"is ")&&(chat_contains(s," a ")||chat_contains(s," an "))))){
        q->intent=CHAT_PROVE;q->subject=entities[0];q->other=entities[1];entities[0]=entities[1]=NULL;
        for(size_t i=0;i<n;i++)free(entities[i]);
        free(s);return true;
    }
    if(lexical_class_request(k,s,q)){for(size_t i=0;i<n;i++)free(entities[i]);free(s);return true;}
    q->intent=CHAT_FACT;
    const char *rel=kb_relation(k,s);
    if(rel)chat_text(&q->relation,rel);
    if(n){q->subject=entities[0];entities[0]=NULL;
        if(n>=2&&(chat_contains(s,"と")||chat_contains(s," and "))){
            q->other=entities[1];entities[1]=NULL;
        }
        if(!rel){size_t best=0;for(size_t i=0;i<k->count;i++){
            const Fact *f=&k->facts[i];size_t len=strlen(f->relation);
            if(f->user&&chat_equal(f->subject,q->subject)&&len>best&&chat_contains(s,f->relation)){
                chat_text(&q->relation,f->relation);best=len;
            }
        }}
    }
    for(size_t i=0;i<n;i++)free(entities[i]);
    const char *follow[]={"それ","その","これ","もう少し","詳しく","続き","it","that","more detail","and its"};
    if(!q->subject&&topic&&contains_any(s,follow,10)){
        q->subject=chat_dup(topic);q->lexical_definition=true;
        if(!rel&&last_relation&&strcmp(last_relation,"definition"))chat_text(&q->relation,last_relation);
    }
    if(!q->subject){
        const char *enprefix[]={"what is ","what are ","who is ","tell me about ","define ","explain ","why is ","what's ","what’s "};
        for(size_t i=0;i<sizeof(enprefix)/sizeof(*enprefix)&&!q->subject;i++)if(starts(s,enprefix[i])){char *t=after_prefix(s,enprefix[i]);if(t){take_subject(q,k,t);q->lexical_definition=i!=2&&i!=6;free(t);}}
        const char *jasuffix[]={"について教えてください","について教えて","について説明して","とは何ですか","とは何","って何","とは","は何ですか","は何","を教えてください","を教えて"};
        for(size_t i=0;i<11&&!q->subject;i++)if(ends(s,jasuffix[i])){
            char *t=chat_slice(s,strlen(s)-strlen(jasuffix[i]));if(t){split_property(k,t,q);q->lexical_definition=i<=6||i>=9;free(t);}
        }
        if(!q->subject&&strstr(s,"の")){
            char *t=before(s,"の");if(t){take_subject(q,k,t);free(t);}
        }
        if(!q->subject&&*s&&strlen(s)<=CHAT_QUERY_MAX&&strchr(s,'\n')==NULL)take_subject(q,k,s);
    }
    if(q->subject&&chat_equal(q->relation,"definition")&&chat_contains(s,"記憶"))chat_text(&q->relation,"memory");
    if(!q->subject||!*q->subject)q->intent=CHAT_CLARIFY;
    free(s);return true;
}
