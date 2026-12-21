/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
/* Scoped explicit-relation reading. No statement is persisted; the literal
 * sentence remains the document for each evidence item. */
static bool at(const char *s,const char *p){while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;}
static const char *find_ci(const char *s,const char *p){for(;*s;s++)if(at(s,p))return s;return NULL;}
static bool suffix(char *s,const char *p){size_t n=strlen(s),m=strlen(p);if(n<m||!at(s+n-m,p))return false;s[n-m]=0;return true;}
static void trim(char *s){char *t=chat_trim(s);if(t){memmove(s,t,strlen(t)+1);free(t);}}
static void strip_article(char *s){if(at(s,"the ")){memmove(s,s+4,strlen(s+4)+1);trim(s);}}
static bool parse_fact(const Knowledge *k,Knowledge *out,const char *raw){
    char *s=chat_trim(raw);if(!s)return false;
    const char *const punct[]={"。","！",".","!"};for(size_t i=0;i<4;i++)if(suffix(s,punct[i]))break;
    char *a=NULL,*r=NULL,*v=NULL;
    if(chat_is_english(s)){
        const char *z=find_ci(s," is ");size_t w=4;if(!z){z=find_ci(s," are ");w=5;}
        if(z){
            v=chat_trim(z+w);
            char *left=chat_slice(s,(size_t)(z-s));if(!left)goto done;
            strip_article(left);
            const char *poss=find_ci(left,"'s ");size_t pw=3;if(!poss){poss=strstr(left,"’s ");pw=strlen("’s ");}
            const char *of=find_ci(left," of ");
            if(poss){a=chat_slice(left,(size_t)(poss-left));r=chat_trim(poss+pw);}
            else if(of){r=chat_slice(left,(size_t)(of-left));a=chat_trim(of+4);}
            free(left);
        }
    }else{
        const char *wa=strstr(s,"は");if(!wa)wa=strstr(s,"が");
        if(wa){
            char *left=chat_slice(s,(size_t)(wa-s));v=chat_trim(wa+3);
            if(!left)goto done;
            const char *n=NULL,*p=left;while((p=strstr(p,"の"))){n=p;p+=3;}
            if(n){a=chat_slice(left,(size_t)(n-left));r=chat_trim(n+3);}
            free(left);
            if(v){const char *const endings[]={"である","です","でした"};for(size_t i=0;i<3;i++)if(suffix(v,endings[i]))break;}
        }
    }
done:
    bool ok=false;
    if(a&&r&&v){trim(a);trim(r);trim(v);strip_article(a);
        /* Negated or modal source statements are not transformed into
           unconditional affirmative facts. Keep them unparsed. */
        bool uncertain=chat_contains(v,"ではない")||chat_contains(v,"でない")||chat_contains(v,"ではありません")||chat_contains(v,"かもしれ")||chat_contains(v,"だろう")||at(v,"not ")||at(v,"may ")||at(v,"probably ");
        if(!uncertain&&*a&&*r&&*v)ok=kb_add(out,kb_alias(k,"entity",a),kb_alias(k,"relation",r),v,false,"利用者提示資料",raw);
    }
    free(a);free(r);free(v);free(s);return ok;
}
void passage_free(PassageTask *t){kb_close(&t->facts);free(t->question);*t=(PassageTask){0};}
bool passage_parse(const Knowledge *k,const char *input,PassageTask *t){
    *t=(PassageTask){0};const char *const prefixes[]={"資料:","資料：","文章:","文章：","Text:","Passage:"};
    const char *s=NULL;
    for(size_t i=0;i<6;i++)if(at(input,prefixes[i])){s=input+strlen(prefixes[i]);break;}
    if(!s)return true;
    t->handled=true;
    const char *const questions[]={"質問:","質問：","Question:"};const char *q=NULL;size_t width=0;
    for(size_t i=0;i<3;i++){const char *p=find_ci(s,questions[i]);if(p&&(!q||p<q)){q=p;width=strlen(questions[i]);}}
    if(!q)return true;
    char *body=chat_slice(s,(size_t)(q-s));t->question=chat_trim(q+width);
    if(!body||!t->question){free(body);passage_free(t);return false;}
    char *parts[64]={0};size_t n=lang_sentences(body,parts,64);if(!n&&*body)t->skipped=1;free(body);
    for(size_t i=0;i<n;i++){
        if(parse_fact(k,&t->facts,parts[i]))t->parsed++;else t->skipped++;
        free(parts[i]);
    }
    return true;
}
