/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
static bool at(const char *s,const char *p){while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;}
static bool endmatch(const char *s,const char *p){size_t a=strlen(s),b=strlen(p);return a>=b&&at(s+a-b,p);}
static bool word(unsigned char c){return c<128&&(isalnum(c)||c=='_'||c=='\'');}
static char *form(const Alias *a,EvTense tense,bool neg,bool polite){
    const char *v=a->alias,*type=a->kind;size_t n=strlen(v);
    ChatBuf b={0};
    if(!strcmp(type,"verb-ja-vs")&&n>=6&&endmatch(v,"する")){
        cb_addn(&b,v,n-6);cb_add(&b,polite?(neg?(tense==EV_PAST?"しませんでした":"しません"):(tense==EV_PAST?"しました":"します")):(neg?(tense==EV_PAST?"しなかった":"しない"):(tense==EV_PAST?"した":"する")));
    }else if(!strcmp(type,"verb-ja-vk")&&endmatch(v,"来る")){
        cb_addn(&b,v,n-6);cb_add(&b,polite?(neg?(tense==EV_PAST?"来ませんでした":"来ません"):(tense==EV_PAST?"来ました":"来ます")):(neg?(tense==EV_PAST?"来なかった":"来ない"):(tense==EV_PAST?"来た":"来る")));
    }else if(!strcmp(type,"verb-ja-vk")&&endmatch(v,"くる")){
        cb_addn(&b,v,n-6);cb_add(&b,polite?(neg?(tense==EV_PAST?"きませんでした":"きません"):(tense==EV_PAST?"きました":"きます")):(neg?(tense==EV_PAST?"こなかった":"こない"):(tense==EV_PAST?"きた":"くる")));
    }else if(!strcmp(type,"verb-ja-v1")&&n>=3&&endmatch(v,"る")){
        cb_addn(&b,v,n-3);cb_add(&b,polite?(neg?(tense==EV_PAST?"ませんでした":"ません"):(tense==EV_PAST?"ました":"ます")):(neg?(tense==EV_PAST?"なかった":"ない"):(tense==EV_PAST?"た":"る")));
    }else if(!strcmp(type,"verb-ja-v5")&&n>=3){
        const char *last=v+n-3;typedef struct {const char *end,*a,*i,*past;} Row;
        static const Row rows[]={{"う","わ","い","った"},{"く","か","き","いた"},{"ぐ","が","ぎ","いだ"},{"す","さ","し","した"},{"つ","た","ち","った"},{"ぬ","な","に","んだ"},{"ぶ","ば","び","んだ"},{"む","ま","み","んだ"},{"る","ら","り","った"}};
        const Row *r=NULL;for(size_t i=0;i<sizeof(rows)/sizeof(*rows);i++)if(!strcmp(last,rows[i].end))r=&rows[i];
        if(!r)return NULL;
        if(!polite&&!neg&&tense!=EV_PAST)cb_add(&b,v);
        else{cb_addn(&b,v,n-3);
            if(polite){cb_add(&b,r->i);cb_add(&b,neg?(tense==EV_PAST?"ませんでした":"ません"):(tense==EV_PAST?"ました":"ます"));}
            else if(neg){cb_add(&b,r->a);cb_add(&b,tense==EV_PAST?"なかった":"ない");}
            else cb_add(&b,chat_equal(v,"行く")?"った":r->past);
        }
    }else return NULL;
    return cb_take(&b);
}
bool morph_verb_ja(const Knowledge *k,const char *s,VerbMatch *m){
    *m=(VerbMatch){0};size_t n=strlen(s);
    for(size_t i=0;i<k->alias_count;i++){
        const Alias *a=&k->aliases[i];if(strncmp(a->kind,"verb-ja-",8))continue;
        if(!strcmp(a->kind,"verb-ja-open")||!strcmp(a->kind,"verb-ja-open-past")){
            size_t z=strlen(a->alias);if(z>m->bytes&&n>z&&endmatch(s,a->alias))*m=(VerbMatch){a->canonical,!strcmp(a->kind,"verb-ja-open-past")?EV_PAST:EV_NONPAST,false,n-z,z};
            continue;
        }
        for(int t=EV_NONPAST;t<=EV_PAST;t++)for(int neg=0;neg<2;neg++)for(int polite=0;polite<2;polite++){
            char *v=form(a,(EvTense)t,neg!=0,polite!=0);if(!v)continue;size_t z=strlen(v);
            if(z>m->bytes&&n>z&&endmatch(s,v))*m=(VerbMatch){a->canonical,(EvTense)t,neg!=0,n-z,z};
            free(v);
        }
    }return m->predicate!=NULL;
}
static bool vowel(char c){return c=='a'||c=='e'||c=='i'||c=='o'||c=='u';}
static char *en_third(const char *v){
    ChatBuf b={0};size_t n=strlen(v);
    if(n>1&&v[n-1]=='y'&&!vowel(v[n-2])){cb_addn(&b,v,n-1);cb_add(&b,"ies");}
    else{cb_add(&b,v);cb_add(&b,(endmatch(v,"s")||endmatch(v,"sh")||endmatch(v,"ch")||endmatch(v,"x")||endmatch(v,"z")||endmatch(v,"o"))?"es":"s");}
    return cb_take(&b);
}
bool morph_verb_en(const Knowledge *k,const char *s,VerbMatch *m){
    *m=(VerbMatch){0};
    for(size_t pos=0;s[pos];pos++){
        if(pos&&word((unsigned char)s[pos-1]))continue;
        for(size_t i=0;i<k->alias_count;i++){
            const Alias *a=&k->aliases[i];bool past=!strcmp(a->kind,"verb-en-past"),base=!strcmp(a->kind,"verb-en");if(!past&&!base)continue;
            char *third=base?en_third(a->alias):NULL;
            const char *forms[]={a->alias,third};
            for(size_t j=0;j<2;j++)if(forms[j]){size_t n=strlen(forms[j]);if(n>m->bytes&&at(s+pos,forms[j])&&!word((unsigned char)s[pos+n]))*m=(VerbMatch){a->canonical,past?EV_PAST:EV_NONPAST,false,pos,n};}
            free(third);
        }
        if(m->predicate)return true;
    }return false;
}
bool morph_realize(const Knowledge *k,const char *pred,bool en,EvTense tense,bool neg,bool third,ChatBuf *b){
    const Alias *base=NULL,*past=NULL;
    for(size_t i=0;i<k->alias_count;i++){
        const Alias *a=&k->aliases[i];if(!chat_equal(a->canonical,pred))continue;
        if(en){if(!base&&!strcmp(a->kind,"verb-en"))base=a;if(!past&&!strcmp(a->kind,"verb-en-past"))past=a;}
        else if(!base&&!strncmp(a->kind,"verb-ja-",8))base=a;
    }
    if(!base)return false;
    if(!en){char *v=form(base,tense,neg,false);bool ok=v&&cb_add(b,v);free(v);return ok;}
    if(tense==EV_FUTURE){cb_add(b,neg?"will not ":"will ");return cb_add(b,base->alias);}
    if(neg){cb_add(b,tense==EV_PAST?"did not ":third?"does not ":"do not ");return cb_add(b,base->alias);}
    if(tense==EV_PAST&&past)return cb_add(b,past->alias);
    if(third){char *v=en_third(base->alias);bool ok=v&&cb_add(b,v);free(v);return ok;}
    return cb_add(b,base->alias);
}

/* A register change preserves the exact preceding clause, tense and
 * polarity. Ordered suffix recognition covers productive Japanese
 * aspect / suru / s-row constructions without requiring topic entries. */
bool morph_register_ja(const Knowledge *k,const char *s,char **out){
    *out=NULL;
    if(!s||chat_is_english(s)||strpbrk(s,"\r\n!?\"")||strstr(s,"「")||strstr(s,"『")||strstr(s,"？")||strstr(s,"！"))return true;
    size_t n=strlen(s),end=n;bool period=end>=3&&!strcmp(s+end-3,"。");if(period)end-=3;
    char *raw=chat_slice(s,end);if(!raw)return false;
    const struct{const char *plain,*polite;} pairs[]={
        {"ていなかった","ていませんでした"},{"でいなかった","でいませんでした"},{"しなかった","しませんでした"},
        {"ではなかった","ではありませんでした"},{"ていない","ていません"},{"でいない","でいません"},{"しない","しません"},
        {"ていた","ていました"},{"でいた","でいました"},{"ている","ています"},{"でいる","でいます"},
        {"ではない","ではありません"},{"だった","でした"},
        {"した","しました"},{"する","します"}
    };
    const char *new_end=NULL;size_t matched=0;
    for(size_t i=0;i<sizeof(pairs)/sizeof(*pairs);i++){
        const char *forms[]={pairs[i].plain,pairs[i].polite};
        for(size_t j=0;j<2;j++){size_t z=strlen(forms[j]);if(z>matched&&end>z&&endmatch(raw,forms[j])){matched=z;new_end=forms[1-j];}}
    }
    char *owned=NULL;bool ambiguous=false;
    for(size_t i=0;i<k->alias_count;i++){
        const Alias *a=&k->aliases[i];if(strncmp(a->kind,"verb-ja-",8))continue;
        for(int t=EV_NONPAST;t<=EV_PAST;t++)for(int neg=0;neg<2;neg++)for(int polite=0;polite<2;polite++){
            char *v=form(a,(EvTense)t,neg!=0,polite!=0);if(!v)continue;
            size_t z=strlen(v);
            if(z>=matched&&end>z&&endmatch(raw,v)){
                char *alt=form(a,(EvTense)t,neg!=0,polite==0);
                if(!alt){free(v);free(owned);free(raw);return false;}
                if(z>matched){free(owned);owned=alt;new_end=owned;matched=z;ambiguous=false;}
                else{if(strcmp(new_end,alt))ambiguous=true;free(alt);}
            }free(v);
        }
    }
    bool ok=true;
    if(matched&&!ambiguous&&new_end){
        /* Do not mistake a single noun ending in kana for a sentence. */
        size_t prefix=end-matched;bool boundary=false;
        const char *const particles[]={"は","が","を","に","で","から","と","へ","、","も","について"};
        for(size_t i=0;i<sizeof(particles)/sizeof(*particles);i++){const char *p=strstr(raw,particles[i]);if(p&&(size_t)(p-raw)<prefix)boundary=true;}
        if(boundary){ChatBuf b={0};cb_addn(&b,s,prefix);cb_add(&b,new_end);cb_add(&b,"。");*out=cb_take(&b);ok=*out!=NULL;}
    }
    free(owned);free(raw);return ok;
}
