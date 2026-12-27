/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 連続対話における資料範囲。疑問符の有無ではなく、継続語、
 * 先行要求、資料内の明示名詞を照合する。新規の生成・外部操作
 * などを既存資料へ勝手に帰属させない。 */
static bool rs_prefix(const char*s,const char*p){
    while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}
    return true;
}
static const char*rs_skip(const char*s){while(isspace((unsigned char)*s))s++;return s;}
static size_t rs_length(const char*s){
    size_t n=strlen(s);while(n&&(isspace((unsigned char)s[n-1])||s[n-1]=='.'||s[n-1]=='!'||s[n-1]=='?'))n--;
    if(n>=3&&(!strncmp(s+n-3,"。",3)||!strncmp(s+n-3,"！",3)||!strncmp(s+n-3,"？",3)))n-=3;
    return n;
}
static bool rs_exact(const char*s,const char*target){
    size_t n=rs_length(s);return n==strlen(target)&&rs_prefix(s,target);
}
bool reading_scope_acknowledgment(const char*input){
    if(!input)return false;
    input=rs_skip(input);
    static const char*const a[]={"ok","okay","i see","understood","thanks","thank you","got it","right","なるほど","了解","わかった","分かった","ありがとう","承知した",NULL};
    /* An acknowledgement with another independent request isn't neutral. */
    for(size_t j=0;a[j];j++)if(rs_exact(input,a[j]))return true;
    return false;
}
static bool rs_char(unsigned char c){return isalnum(c)||c>=128||c=='\''||c=='-';}
static bool rs_in_body(const char*body,const char*t,size_t n){
    if(!body||!n||n>256)return false;
    const char*p=body;
    for(;*p;p++){
        if(p>body&&rs_char((unsigned char)p[-1]))continue;
        size_t j=0;while(j<n&&p[j]&&tolower((unsigned char)p[j])==tolower((unsigned char)t[j]))j++;
        if(j==n&&!rs_char((unsigned char)p[j]))return true;
    }
    return false;
}
static bool rs_noun_fragment(const Knowledge*k,const char*s,size_t n){
    size_t words=0;const char*z=s+n;
    while(s<z){
        while(s<z&&isspace((unsigned char)*s))s++;
        if(s==z)break;
        const char*a=s;char key[80];size_t j=0;
        while(s<z&&rs_char((unsigned char)*s)){if(j<79)key[j++]=(char)tolower((unsigned char)*s);s++;}
        if(a==s||j==0||++words>6)return false;
        key[j]=0;
        static const char*const commands[]={"write","generate","create","explain","summarize","translate","search","find","open","calculate","remember","forget","show","draw","list","tell","delete","save","run","and","or","if","then",NULL};
        for(size_t x=0;commands[x];x++)if(!strcmp(key,commands[x]))return false;
        if(!isupper((unsigned char)*a)&&lexical_verb_known(k,key,LX_PAST|LX_THIRD))return false;
        if(s<z&&!isspace((unsigned char)*s))return false;
    }
    return words>0;
}
bool reading_next_partial_scope(const Knowledge*,const char*,const ReadIndex*,const char*);
bool reading_exp2_context_polar_scope(const Knowledge*,const char*,const ReadIndex*,const char*);
bool reading_exp_context_scope(const Knowledge*,const char*,const ReadIndex*,const char*);
bool reading_scope_continuation(const Knowledge*k,const char*body,const ReadIndex*i,const char*input){
    if(!k||!body||!*body||!i||!i->recent_question||!input)return false;
    if(i->limited)return reading_next_partial_scope(k,body,i,input)||(!i->hard_limited&&(reading_exp_context_scope(k,body,i,input)||reading_exp2_context_polar_scope(k,body,i,input)));
    const char*s=rs_skip(input);size_t n=rs_length(s);if(!n||n>256)return false;
    static const char*const roles[]={"who","whom","whose","whose name","what next","what else","when exactly","where exactly","how exactly","why exactly",
       "誰","何","なに","どこ","いつ","なぜ","どうして","どうやって","それはいつ","それはどこ","それはなぜ","それは誰",NULL};
    for(size_t j=0;roles[j];j++)if(rs_exact(s,roles[j]))return true;
    static const char*const lead[]={"and ","what about ","how about ","as for ","also ",NULL};
    for(size_t j=0;lead[j];j++)if(rs_prefix(s,lead[j])){
        const char*t=rs_skip(s+strlen(lead[j]));size_t len=rs_length(t);
        if(!rs_noun_fragment(k,t,len))return false;
        return rs_in_body(body,t,len);
    }
    /* Bare source-local nominal continuations require a preceding explicit
       interrogative and actual occurrence in this document, not memory
       from another source or a generic conversational noun. */
    if(n<=80&&rs_noun_fragment(k,s,n)&&rs_in_body(body,s,n)){
        static const char*const prior[]={"what ","who ","where ","when ","which ","how ","did ","does ","is ","was ","are ","were ","has ","have ",NULL};
        for(size_t j=0;prior[j];j++)if(rs_prefix(i->recent_question,prior[j]))return true;
    }
    return reading_exp_context_scope(k,body,i,input)||reading_exp2_context_polar_scope(k,body,i,input);
}
