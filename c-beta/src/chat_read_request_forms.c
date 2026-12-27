/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 資料内への要求の表現を正規化する。命令形・確認形・タグ疑問は
 * 入力者の要求であり、資料に記載された事実を追加しない。 */
static bool rf_prefix(const char*s,const char*p){
    while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;
}
static const char *rf_skip(const char*s){while(isspace((unsigned char)*s))s++;return s;}
static size_t rf_len(const char*s){size_t n=strlen(s);while(n&&(isspace((unsigned char)s[n-1])||s[n-1]=='?'||s[n-1]=='.'||s[n-1]=='!'))n--;return n;}
static const char *rf_strip(const char*s){
    s=rf_skip(s);static const char*const polite[]={"please ","tell me ","give me ","can you tell me ","could you tell me ","do you know ",NULL};
    for(size_t x=0;x<3;x++){bool changed=false;for(size_t j=0;polite[j];j++)if(rf_prefix(s,polite[j])){s=rf_skip(s+strlen(polite[j]));changed=true;break;}if(!changed)break;}
    return s;
}
bool reading_request_form(const char*s){
    if(!s)return false;
    s=rf_strip(s);
    static const char*const heads[]={"true or false:","true or false,","yes or no:","is it true that ","is this true:","name the ","name a ","name one ","identify the ","identify a ","give the name of ","the name of ","state the name of ","state the reason ","specify the ","describe the ","list the ","tell me the ","what about ","and then","and after","and before",NULL};
    for(size_t j=0;heads[j];j++)if(rf_prefix(s,heads[j]))return true;
    /* Polite source questions without trailing punctuation. */
    const char*const nominal[]={"the name of ","the location of ","the age of ","the reason for ","the cause of ","the number of ","the title of ",NULL};
    for(size_t j=0;nominal[j];j++)if(rf_prefix(s,nominal[j]))return true;
    return false;
}
static void rf_add(char**out,size_t*n,size_t cap,char*x,const char*question){
    if(!x)return;
    if(!*x||*n==cap||chat_equal(x,question)){free(x);return;}
    for(size_t j=0;j<*n;j++)if(chat_equal(x,out[j])){free(x);return;}
    out[(*n)++]=x;
}
static char *rf_question(const char*head,const char*rest,size_t n,const char*tail){
    ChatBuf b={0};cb_add(&b,head);cb_addn(&b,rest,n);if(tail)cb_add(&b,tail);cb_add(&b,"?");return cb_take(&b);
}
typedef struct {const char*a,*z;char key[80];} RFWord;
static size_t rf_words(const char*s,size_t n,RFWord*w,size_t cap){
    const char*end=s+n;size_t count=0;
    while(s<end&&count<cap){
        while(s<end&&!isalpha((unsigned char)*s)&&!isdigit((unsigned char)*s))s++;
        if(s==end)break;
        RFWord*t=w+count++;t->a=s;size_t k=0;
        while(s<end&&(isalnum((unsigned char)*s)||*s=='\''||*s=='-')){if(k<79)t->key[k++]=(char)tolower((unsigned char)*s);s++;}
        t->key[k]=0;t->z=s;
    }return count;
}
static bool rf_aux(const char*s){const char*const v[]={"is","am","are","was","were","has","have","had","can","could","will","would","should","may","might","must","did","does","do",NULL};for(size_t i=0;v[i];i++)if(!strcmp(s,v[i]))return true;return false;}
static void rf_invert(const Knowledge*k,const char*s,size_t n,char**out,size_t*count,size_t cap,const char*question){
    RFWord w[96];size_t z=rf_words(s,n,w,96);if(z<2||z==96)return;
    for(size_t j=1;j<z;j++){
        bool a=rf_aux(w[j].key);LexVerb v={0};LexVerbs vs={0};
        if(!a&&(!lexical_verbs(k,w[j].key,&vs)||!lexical_select(&vs,LX_PAST|LX_THIRD|LX_BASE,NULL,&v)))continue;
        if(j>8)break;
        /* Determiners and nominal coordination are not finite clauses.
         * Do not move a predicate across another explicit auxiliary. */
        bool nominal=true;
        for(size_t i=0;i<j;i++)if(rf_aux(w[i].key)||!strcmp(w[i].key,"if")||!strcmp(w[i].key,"unless")||!strcmp(w[i].key,"because")||!strcmp(w[i].key,"that"))nominal=false;
        if(!nominal)continue;
        if(!a&&j+1<z&&(!strcmp(w[j+1].key,"is")||!strcmp(w[j+1].key,"was")||!strcmp(w[j+1].key,"are")))continue;
        ChatBuf b={0};
        if(a)cb_addn(&b,w[j].a,(size_t)(w[j].z-w[j].a));
        else cb_add(&b,(v.forms&LX_PAST)?"Did":(v.forms&LX_THIRD)?"Does":"Do");
        cb_add(&b," ");cb_addn(&b,s,(size_t)(w[j-1].z-s));
        if(!a){cb_add(&b," ");cb_add(&b,v.lemma);}
        if(w[j].z<s+n){cb_add(&b," ");const char*t=rf_skip(w[j].z);if(t<s+n)cb_addn(&b,t,(size_t)(s+n-t));}
        cb_add(&b,"?");rf_add(out,count,cap,cb_take(&b),question);
        if(a)break; /* explicit finite auxiliary determines the coordinate */
    }
}
size_t reading_request_projections(const Knowledge*k,const char*question,char**out,size_t cap){
    if(!question||!*question||!cap||strlen(question)>4096)return 0;
    const char*s=rf_strip(question);size_t n=0,z=rf_len(s);
    static const char*const polar[]={"true or false:","true or false,","yes or no:","is it true that ","is this true:",NULL};
    for(size_t i=0;polar[i];i++)if(rf_prefix(s,polar[i])){
        const char*t=rf_skip(s+strlen(polar[i]));rf_invert(k,t,rf_len(t),out,&n,cap,question);return n;
    }
    const char*const tags[]={", right",", correct",", isn't it",", wasn't it",", didn't he",", didn't she",", didn't they",", aren't they",NULL};
    for(size_t i=0;tags[i];i++){size_t len=strlen(tags[i]);if(z>len&&rf_prefix(s+z-len,tags[i])){
        rf_invert(k,s,z-len,out,&n,cap,question);return n;
    }}
    static const struct{const char*head,*to;} named[]={
        {"name the ","What is the "},{"name a ","What is a "},{"name one ","What is one "},
        {"identify the ","What is the "},{"identify a ","What is a "},
        {"give the name of ","What is the name of "},{"state the name of ","What is the name of "},
        {"state the reason ","What is the reason "},{"the name of ","What is the name of "},
        {"the location of ","What is the location of "},{"the age of ","What is the age of "},
        {"the reason for ","What is the reason for "},{"the cause of ","What is the cause of "},
        {"the number of ","What is the number of "},{"the title of ","What is the title of "},
        {"specify the ","What is the "},{"describe the ","What is the "},{"list the ","What are the "}
    };
    for(size_t j=0;j<sizeof named/sizeof*named;j++)if(rf_prefix(s,named[j].head)){
        size_t l=strlen(named[j].head);
        if(z>l)rf_add(out,&n,cap,rf_question(named[j].to,s+l,z-l,NULL),question);
        break;
    }
    static const struct{const char*head,*to,*tail;} properties[]={
        {"the location of ","Where is ",NULL},{"the age of ","How old is ",NULL},
        {"the name of ","What is "," called"},{"give the name of ","What is "," called"},
        {"state the name of ","What is "," called"}
    };
    for(size_t j=0;j<sizeof properties/sizeof*properties;j++)if(rf_prefix(s,properties[j].head)){
        size_t l=strlen(properties[j].head);
        if(z>l)rf_add(out,&n,cap,rf_question(properties[j].to,s+l,z-l,properties[j].tail),question);
    }
    if(rf_prefix(s,"and then")&&z==8)rf_add(out,&n,cap,chat_dup("What happened next?"),question);
    if(s!=question&&z&&n==0){
        const char*const wh[]={"what ","why ","who ","where ","when ","which ","how ","whom ","whose ",NULL};
        for(size_t j=0;wh[j];j++)if(rf_prefix(s,wh[j]))rf_add(out,&n,cap,rf_question("",s,z,NULL),question);
    }
    return n;
}
