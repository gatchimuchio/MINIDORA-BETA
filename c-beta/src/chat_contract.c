/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
static bool at(const char *s,const char *q){while(*q){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*q++))return false;}return true;}
static const char *find(const char *s,const char *q){for(;*s;s++)if(at(s,q))return s;return NULL;}
static bool end(const char *s,const char *q){size_t a=strlen(s),b=strlen(q);return a>=b&&at(s+a-b,q);}
static void clean(char *s){size_t n=strlen(s);while(n&&(isspace((unsigned char)s[n-1])||s[n-1]=='.'||s[n-1]=='!'||s[n-1]=='?'))s[--n]=0;if(n>=3&&(!strcmp(s+n-3,"。")||!strcmp(s+n-3,"！")||!strcmp(s+n-3,"？")))s[n-3]=0;}
void contract_free(OutContract *c){free(c->request);free(c->prefix);free(c->suffix);free(c->required);free(c->forbidden);*c=(OutContract){0};}
/* Retained author plans store the actual parsed contract rather than the
 * old formatted output. A new explicitly edited dimension replaces only
 * that dimension; unrelated conditions survive. */
bool contract_clone(const OutContract *c,OutContract *out){
    *out=*c;out->request=out->prefix=out->suffix=out->required=out->forbidden=NULL;
#define COPY(field) if(c->field&&!(out->field=chat_dup(c->field)))goto fail
    COPY(request);COPY(prefix);COPY(suffix);COPY(required);COPY(forbidden);
#undef COPY
    return true;
fail:contract_free(out);return false;
}
bool contract_update(OutContract *c,const OutContract *change){
    OutContract next={0};if(!contract_clone(c,&next))return false;
    for(size_t i=0;i<OUT_UNITS;i++)if(change->range[i].active)next.range[i]=change->range[i];
    next.handled|=change->handled;next.english=change->english;
    next.json|=change->json;next.quoted|=change->quoted;next.no_comma|=change->no_comma;next.bullets|=change->bullets;
    if(change->uppercase||change->lowercase){next.uppercase=change->uppercase;next.lowercase=change->lowercase;}
    next.contradictory|=change->contradictory;next.unparsed_constraint|=change->unparsed_constraint;
#define REPLACE(field) if(change->field&&!chat_text(&next.field,change->field))goto fail
    REPLACE(prefix);REPLACE(suffix);REPLACE(required);REPLACE(forbidden);
#undef REPLACE
    free(next.request);next.request=NULL;next.owner=0;contract_free(c);*c=next;return true;
fail:contract_free(&next);return false;
}
static bool range_add(OutContract *c,int unit,size_t lo,size_t hi){
    if(unit<0||unit>=OUT_UNITS)return false;
    OutRange *r=&c->range[unit];
    if(!r->active)*r=(OutRange){lo,hi,true};
    else{if(lo>r->min)r->min=lo;if(hi<r->max)r->max=hi;}
    c->contradictory|=r->min>r->max;c->handled=true;return true;
}
static bool quantity(const char **s,size_t *v){
    if(isdigit((unsigned char)**s)){
        size_t n=0;while(isdigit((unsigned char)**s)){unsigned z=(unsigned)(*(*s)++-'0');if(n>100000)return false;n=n*10+z;}*v=n;return n<=100000;
    }
    static const char *const num[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty"};
    for(size_t i=0;i<sizeof(num)/sizeof(*num);i++)if(at(*s,num[i])&&!isalnum((unsigned char)(*s)[strlen(num[i])])){*s+=strlen(num[i]);*v=i;return true;}
    return false;
}
static const char *strip_lead(const char *s){
    const char *const leads[]={"your response must contain ","your response should contain ","your answer must contain ","the response must contain ","the response should contain ","the answer should contain ","your response must be ","your response should be ","the response must be ","the response should be ","your answer should be ","your answer must be ","please ","respond in ","answer in ","write in ","write ","use ","contain ","include ","keep it to ","make it ","in "};
    for(size_t pass=0;pass<2;pass++){bool matched=false;for(size_t i=0;i<sizeof(leads)/sizeof(*leads);i++)if(at(s,leads[i])){s+=strlen(leads[i]);matched=true;break;}if(!matched)break;}
    return s;
}
static bool parse_count(OutContract *c,const char *raw){
    const char *s=strip_lead(raw);size_t min=0,max=SIZE_MAX,n=0,upper=0;int mode=0;
    const char *const comps[]={"exactly ","at least ","at most ","no more than ","no less than ","less than ","more than ","fewer than ","between "};
    for(size_t i=0;i<sizeof(comps)/sizeof(*comps);i++)if(at(s,comps[i])){mode=(int)i+1;s+=strlen(comps[i]);break;}
    bool ja=false;
    if(at(s,"回答は")||at(s,"応答は")){s+=strlen("回答は");ja=true;}
    if(!quantity(&s,&n))return false;
    if(mode==9){if(!at(s," and "))return false;s+=5;if(!quantity(&s,&upper))return false;}
    while(*s==' ')s++;
    static const char *const eng[]={"sentences","sentence","paragraphs","paragraph","words","word","characters","character","bullet points","bullet point","bullets","bullet"};
    static const int units[]={OUT_SENTENCES,OUT_SENTENCES,OUT_PARAGRAPHS,OUT_PARAGRAPHS,OUT_WORDS,OUT_WORDS,OUT_CHARACTERS,OUT_CHARACTERS,OUT_BULLETS,OUT_BULLETS,OUT_BULLETS,OUT_BULLETS};
    int u=-1;for(size_t i=0;i<sizeof(eng)/sizeof(*eng);i++)if(at(s,eng[i])&&!isalnum((unsigned char)s[strlen(eng[i])])){u=units[i];s+=strlen(eng[i]);break;}
    if(u<0){
        static const char *const j[]={"段落","文字","箇条書き","項目","文","語"};
        static const int ju[]={OUT_PARAGRAPHS,OUT_CHARACTERS,OUT_BULLETS,OUT_BULLETS,OUT_SENTENCES,OUT_WORDS};
        for(size_t i=0;i<6;i++)if(at(s,j[i])){u=ju[i];s+=strlen(j[i]);ja=true;break;}
    }
    if(u<0)return false;
    if(ja){if(at(s,"以内")||at(s,"以下")){mode=3;s+=6;}else if(at(s,"以上")){mode=2;s+=6;}
        const char *const tails[]={"で答えて","で回答して","で書いて","で","にして","にする","とする",""};
        bool ok=false;for(size_t i=0;i<7;i++)if(chat_equal(s,tails[i]))ok=true;if(!ok)return false;
    }else{
        const char *const tails[]={""," in total"," long"," in your response"," in the response"," in your answer"," in the answer"," in the entire response"," in total in your response"};
        bool ok=false;for(size_t i=0;i<sizeof(tails)/sizeof(*tails);i++)if(chat_equal(s,tails[i]))ok=true;if(!ok)return false;
    }
    if(mode==0||mode==1)min=max=n;
    else if(mode==2||mode==5)min=n;
    else if(mode==3||mode==4)max=n;
    else if(mode==6||mode==8){if(!n){c->contradictory=true;c->handled=true;return true;}max=n-1;}
    else if(mode==7)min=n+1;
    else if(mode==9){min=n;max=upper;}
    if(u==OUT_BULLETS)c->bullets=true;
    return range_add(c,u,min,max);
}
static bool literal(OutContract *c,char **slot,const char *s){
    /* Require an explicit quoted literal so semantic prose is never
       silently removed as a formatting phrase. */
    const char *close=NULL;size_t z=0;
    if(at(s,"\"")){close="\"";z=1;}else if(at(s,"“")){close="”";z=3;}else if(at(s,"「")){close="」";z=3;}else if(at(s,"'")){close="'";z=1;}
    if(!close)return false;
    size_t n=strlen(s);if(n<=z+strlen(close)||!end(s,close))return false;
    char *v=chat_slice(s+z,n-z-strlen(close));if(!v)return false;if(strstr(v,close)){free(v);return false;}
    if(*slot){if(strcmp(*slot,v))c->contradictory=true;free(v);}
    else *slot=v;
    c->handled=true;return true;
}
/* Formatting intent is independent of the subject and content generator. */
static bool parse_case(OutContract *c,const char *raw){
    const char *a=strip_lead(raw);
    const char *const leads[]={"in ","entirely in ","all in ","written in ","write your response in ","write your answer in ","write the entire response in ","make your response ","make your answer "};
    for(size_t i=0;i<sizeof(leads)/sizeof(*leads);i++)if(at(a,leads[i])){a+=strlen(leads[i]);break;}
    const char *const up[]={"uppercase","upper case","all caps","all capital letters","capital letters","uppercase letters","all uppercase","all uppercase letters","english capital letters","英字をすべて大文字","英字はすべて大文字","英字を大文字で"};
    const char *const low[]={"lowercase","lower case","all lowercase","all lowercase letters","lowercase letters","small letters","english lowercase letters","英字をすべて小文字","英字はすべて小文字","英字を小文字で"};
    bool matched=false;
    for(size_t i=0;i<sizeof(up)/sizeof(*up);i++)if(chat_equal(a,up[i])){c->uppercase=true;matched=true;break;}
    for(size_t i=0;i<sizeof(low)/sizeof(*low);i++)if(chat_equal(a,low[i])){c->lowercase=true;matched=true;break;}
    if(matched){c->handled=true;c->contradictory|=c->uppercase&&c->lowercase;}
    return matched;
}
static bool parse_clause(OutContract *c,const char *raw){
    char *s=chat_trim(raw);if(!s)return false;clean(s);
    const char *a=s;if(at(a,"please "))a+=7;bool ok=true;
    if(parse_count(c,a)||parse_case(c,a)){}
    else if(chat_equal(a,"use bullet points")||chat_equal(a,"answer in bullet points")||chat_equal(a,"respond in bullet points")||chat_equal(a,"in bullet points")||chat_equal(a,"箇条書きで答えて")||chat_equal(a,"箇条書きで")){c->bullets=true;c->handled=true;}
    else if(chat_equal(a,"format your answer as json")||chat_equal(a,"respond in json")||chat_equal(a,"answer in json")||chat_equal(a,"as json")||chat_equal(a,"use json")||chat_equal(a,"JSON形式で答えて")||chat_equal(a,"JSON形式で")){c->json=true;c->handled=true;}
    else if(chat_equal(a,"do not use commas")||chat_equal(a,"do not use any commas")||chat_equal(a,"no commas")||chat_equal(a,"avoid commas")||chat_equal(a,"you are not allowed to use any commas in your response")||chat_equal(a,"読点を使わないで")||chat_equal(a,"読点を使わずに")){c->no_comma=true;c->handled=true;}
    else if(chat_equal(a,"wrap your response in double quotation marks")||chat_equal(a,"wrap your entire response with double quotation marks")||chat_equal(a,"wrap your whole response with double quotation marks")||chat_equal(a,"enclose the answer in double quotation marks")){c->quoted=true;c->handled=true;}
    else if(at(a,"start with "))ok=literal(c,&c->prefix,a+11);
    else if(at(a,"end with "))ok=literal(c,&c->suffix,a+9);
    else if(at(a,"include the word "))ok=literal(c,&c->required,a+17);
    else if(at(a,"do not use the word "))ok=literal(c,&c->forbidden,a+20);
    else if(at(a,"冒頭を"))ok=literal(c,&c->prefix,a+strlen("冒頭を"));
    else if(at(a,"末尾を"))ok=literal(c,&c->suffix,a+strlen("末尾を"));
    else ok=false;
    free(s);return ok;
}
/* Merge only fully recognized constraint clauses. Quoted literals are
 * indivisible; a conjunction inside a numeric range is not a clause
 * separator. Failed speculative parses cannot mutate the adopted plan. */
static void merge_slot(OutContract *c,char **slot,char **from){
    if(!*from)return;
    if(*slot){if(strcmp(*slot,*from))c->contradictory=true;free(*from);}
    else *slot=*from;
    *from=NULL;
}
static void contract_merge(OutContract *c,OutContract *v){
    for(int i=0;i<OUT_UNITS;i++)if(v->range[i].active)range_add(c,i,v->range[i].min,v->range[i].max);
    c->handled|=v->handled;c->json|=v->json;c->quoted|=v->quoted;c->no_comma|=v->no_comma;c->bullets|=v->bullets;
    c->uppercase|=v->uppercase;c->lowercase|=v->lowercase;c->contradictory|=v->contradictory||(c->uppercase&&c->lowercase);
    merge_slot(c,&c->prefix,&v->prefix);merge_slot(c,&c->suffix,&v->suffix);merge_slot(c,&c->required,&v->required);merge_slot(c,&c->forbidden,&v->forbidden);
}
static bool clauses(OutContract *c,const char *raw,unsigned depth){
    if(depth>12)return false;
    OutContract temp={0};
    if(parse_clause(&temp,raw)){contract_merge(c,&temp);contract_free(&temp);return true;}
    contract_free(&temp);
    const char *quote=NULL;
    for(const char *p=raw;*p;){
        if(quote&&at(p,quote)){p+=strlen(quote);quote=NULL;continue;}
        if(!quote){
            if(*p=='"'){quote="\"";p++;continue;}
            if(at(p,"“")){quote="”";p+=3;continue;}
            if(at(p,"「")){quote="」";p+=3;continue;}
            size_t n=at(p," and ")?5:at(p,"; ")?2:0;
            if(n&&p>raw&&p[n]){
                char *left=chat_slice(raw,(size_t)(p-raw));
                bool ok=left&&clauses(&temp,left,depth+1)&&clauses(&temp,p+n,depth+1);free(left);
                if(ok){contract_merge(c,&temp);contract_free(&temp);return true;}
                contract_free(&temp);
            }
        }
        p++;
    }
    return false;
}
static bool previous_contract(const char *input,OutContract *c){
    const char *const heads[]={"format the previous answer ","format the previous response ","format your last answer ","make the previous answer ","make your last answer ","format the draft ","make the draft ","put the draft ","put the previous answer "};
    const unsigned owners[]={1,1,1,1,1,2,2,2,1};
    for(size_t i=0;i<sizeof(heads)/sizeof(*heads);i++)if(at(input,heads[i])){
        char *raw=chat_trim(input+strlen(heads[i]));if(!raw)return false;
        const char *body=raw;if(at(body,"in ")&&!at(body,"in exactly ")&&!at(body,"in at least ")&&!at(body,"in at most "))body+=3;
        bool ok=clauses(c,body,0);free(raw);if(ok)c->owner=owners[i];return ok;
    }
    return false;
}
static bool eligible(const char *input){
    /* Never reinterpret instructions in a premise, source payload, or
       external-effect command. The content parser retains those scopes. */
    if(chat_contains(input,":")||chat_contains(input,"：")||at(input,"覚えて")||at(input,"忘れて")||at(input,"記憶")||at(input,"remember ")||at(input,"forget ")||at(input,"if ")||at(input,"もし"))return false;
    const char *const head[]={"write ","draft ","create ","generate ","compose ","prepare ","paraphrase ","rephrase ","rewrite ","turn ","format ","tell me ","tell ","give me ","please ","could you ","can you ","what ","which ","who ","why ","how ","explain ","describe ","summarize ","make the draft ","make the message ","revise the draft ","address the draft ","change the draft recipient "};
    for(size_t i=0;i<sizeof(head)/sizeof(*head);i++)if(at(input,head[i]))return true;
    const char *const ja[]={"書いて","作って","生成して","説明して","教えて","答えて","とは","何ですか","？"};
    for(size_t i=0;i<sizeof(ja)/sizeof(*ja);i++)if(chat_contains(input,ja[i]))return true;
    return false;
}
bool contract_parse(const char *input,OutContract *c){
    *c=(OutContract){0};c->english=chat_is_english(input);
    if(previous_contract(input,c))return true;
    if(!eligible(input))return true;
    char *parts[64]={0};size_t n=lang_sentences(input,parts,64);if(!n)return true;
    ChatBuf b={0};bool ok=true;size_t kept=0;
    for(size_t i=0;i<n;i++){
        /* An entire standalone control clause can be detached. A suffix
           can be detached only when its complete syntax is recognized. */
        if(i>0&&clauses(c,parts[i],0)){free(parts[i]);continue;}
        if(i>0){
            const char *const controls[]={"use ","make ","respond ","answer ","include ","do not ","your response ","the response ","format ","wrap ","start with ","end with ","回答は","回答を","必ず"};
            for(size_t j=0;j<sizeof(controls)/sizeof(*controls);j++)if(at(parts[i],controls[j]))c->unparsed_constraint=true;
        }
        char *s=parts[i];const char *const seps[]={" in exactly "," in at least "," in at most "," in no more than "," in fewer than "," in bullet points"," as JSON","、"," in uppercase"," in lowercase"," in all caps"," in upper case"," in lower case"," in capital letters"," in between "};
        const char *match=NULL;size_t width=0;
        for(size_t j=0;j<sizeof(seps)/sizeof(*seps);j++){
            const char *x=find(s,seps[j]);if(x&&x>s&&(!match||x<match)){match=x;width=j==7?3:1;}
        }
        if(match&&clauses(c,match+width,0)){
            size_t len=(size_t)(match-s);s[len]=0;clean(s);
        }
        if(*s){if(kept++)cb_add(&b,c->english?" ":"");cb_add(&b,s);}
        free(s);
    }
    if(c->handled&&kept){c->request=cb_take(&b);ok=c->request&&*c->request;}
    else{free(b.s);contract_free(c);}
    if(!ok)contract_free(c);
    return ok;
}
static size_t words(const char *s){
    size_t n=0;bool in=false;
    for(const unsigned char *p=(const unsigned char*)s;*p;p++){
        bool ch=isalnum(*p)||(*p>=0x80)||(*p=='\''&&in);
        if(ch&&!in)n++;
        in=ch;
    }return n;
}
static size_t characters(const char *s){size_t n=0;for(const unsigned char *p=(const unsigned char*)s;*p;p++)if((*p&0xc0)!=0x80)n++;return n;}
static size_t paragraphs(const char *s){size_t n=*s?1:0;for(const char *p=s;*p;p++)if(p[0]=='\n'&&p[1]=='\n'){n++;while(p[1]=='\n')p++;}return n;}
static size_t bullets(const char *s){size_t n=0;const char *p=s;while(*p){if(at(p,"- ")||at(p,"* ")||at(p,"• "))n++;p=strchr(p,'\n');if(!p)break;p++;}return n;}
static size_t sentence_count(const char *s){
    char *parts[128]={0};size_t n=lang_sentences(s,parts,128);for(size_t i=0;i<n;i++)free(parts[i]);return n;
}
static bool plain(const char *s){return !chat_contains(s,"```")&&!chat_contains(s,"|")&&!chat_contains(s,"\n#")&&!chat_contains(s,"\n- ");}
static char *group(const char *s,size_t groups,bool bullet,bool en){
    if(!groups||groups>64||!plain(s))return NULL;
    char *parts[128]={0};size_t n=lang_sentences(s,parts,128);if(n<groups){for(size_t i=0;i<n;i++)free(parts[i]);return NULL;}
    ChatBuf b={0};size_t index=0;
    for(size_t i=0;i<groups;i++){
        size_t take=(n-index+groups-i-1)/(groups-i);
        if(i)cb_add(&b,bullet?"\n":"\n\n");
        if(bullet)cb_add(&b,"- ");
        for(size_t j=0;j<take;j++){if(j&&en)cb_add(&b," ");cb_add(&b,parts[index++]);}
    }
    for(size_t i=0;i<n;i++)free(parts[i]);
    return cb_take(&b);
}
static char *json(const char *s){
    ChatBuf b={0};cb_add(&b,"{\"answer\":\"");for(const unsigned char *p=(const unsigned char*)s;*p;p++){
        if(*p=='"'||*p=='\\'){char z='\\';cb_addn(&b,&z,1);cb_addn(&b,(const char*)p,1);}
        else if(*p=='\n')cb_add(&b,"\\n");else if(*p=='\r')cb_add(&b,"\\r");else if(*p=='\t')cb_add(&b,"\\t");
        else if(*p<32)cb_fmt(&b,"\\u%04x",(unsigned)*p);else cb_addn(&b,(const char*)p,1);
    }cb_add(&b,"\"}");return cb_take(&b);
}
static bool in_range(const OutRange *r,size_t value){return !r->active||(value>=r->min&&value<=r->max);}
bool contract_realize(const OutContract *c,const char *content,char **result,bool *satisfied,char **observation){
    *result=NULL;*observation=NULL;*satisfied=false;
    char *s=chat_dup(content);if(!s)return false;
    const OutRange *p=&c->range[OUT_PARAGRAPHS],*bl=&c->range[OUT_BULLETS];
    if(!c->contradictory&&!c->json){
        /* Never mutate a source URL or a fenced/inline code span to satisfy
           formatting. Unsupported case conversion stays visibly unfulfilled. */
        if((c->uppercase||c->lowercase)&&!chat_contains(s,"://")&&!strchr(s,'`')){
            for(char *q=s;*q;q++){
                if(c->uppercase&&*q>='a'&&*q<='z')*q=(char)(*q-'a'+'A');
                if(c->lowercase&&*q>='A'&&*q<='Z')*q=(char)(*q-'A'+'a');
            }
        }
        size_t sc=sentence_count(s);
        if(c->bullets&&!bullets(s)&&sc){
            size_t n=bl->active?(bl->min?bl->min:1):sc;if(bl->active&&n>bl->max)n=bl->max;
            char *v=group(s,n,true,c->english);if(v){free(s);s=v;}
        }else if(p->active&&!in_range(p,paragraphs(s))){
            size_t n=p->min?p->min:1;if(n>p->max)n=p->max;
            char *v=group(s,n,false,c->english);if(v){free(s);s=v;}
        }
    }
    /* A required literal at a boundary is authored by the requester.
       Required/forbidden lexical content is validated, never padded. */
    ChatBuf b={0};if(c->prefix&&strncmp(s,c->prefix,strlen(c->prefix)))cb_fmt(&b,"%s%s",c->prefix,c->english?" ":"");
    cb_add(&b,s);if(c->suffix&&(strlen(s)<strlen(c->suffix)||strcmp(s+strlen(s)-strlen(c->suffix),c->suffix)))cb_fmt(&b,"%s%s",c->english?" ":"",c->suffix);
    free(s);s=cb_take(&b);if(!s)return false;
    if(c->quoted&&!(s[0]=='"'&&end(s,"\""))){cb_fmt(&b,"\"%s\"",s);free(s);s=cb_take(&b);if(!s)return false;}
    if(c->json){char *v=json(s);free(s);s=v;if(!s)return false;}
    size_t v[OUT_UNITS]={sentence_count(s),paragraphs(s),words(s),characters(s),bullets(s)};
    bool ok=!c->contradictory&&!c->unparsed_constraint;
    static const char *const units[]={"sentences","paragraphs","words","characters","bullets"};
    for(size_t i=0;i<OUT_UNITS;i++)if(c->range[i].active){
        bool pass=in_range(&c->range[i],v[i])&&(i!=OUT_WORDS||c->english)&&(i!=OUT_SENTENCES||v[i]>0||!*s);ok&=pass;
        cb_fmt(&b,"%s%s=%zu required [%zu,",b.n?"; ":"",units[i],v[i],c->range[i].min);
        if(c->range[i].max==SIZE_MAX)cb_add(&b,"unbounded]");else cb_fmt(&b,"%zu]",c->range[i].max);
    }
    if(c->bullets){ok&=v[OUT_BULLETS]>0;cb_fmt(&b,"%sbullets=%zu",b.n?"; ":"",v[OUT_BULLETS]);}
    if(c->no_comma){bool pass=!strchr(s,',')&&!chat_contains(s,"、");ok&=pass;cb_fmt(&b,"%scomma-free=%s",b.n?"; ":"",pass?"yes":"no");}
    if(c->quoted){bool pass=s[0]=='"'&&end(s,"\"");ok&=pass;cb_fmt(&b,"%squoted=%s",b.n?"; ":"",pass?"yes":"no");}
    if(c->json){bool pass=at(s,"{\"answer\":\"")&&end(s,"\"}");ok&=pass;cb_fmt(&b,"%sjson=%s",b.n?"; ":"",pass?"yes":"no");}
    if(c->prefix){bool pass=!strncmp(s,c->prefix,strlen(c->prefix));ok&=pass;cb_fmt(&b,"%sprefix=%s",b.n?"; ":"",pass?"yes":"no");}
    if(c->suffix){bool pass=strlen(s)>=strlen(c->suffix)&&!strcmp(s+strlen(s)-strlen(c->suffix),c->suffix);ok&=pass;cb_fmt(&b,"%ssuffix=%s",b.n?"; ":"",pass?"yes":"no");}
    if(c->required){bool pass=chat_ascii_word_match(s,c->required);ok&=pass;cb_fmt(&b,"%srequired-word=%s",b.n?"; ":"",pass?"yes":"no");}
    if(c->forbidden){bool pass=!chat_ascii_word_match(s,c->forbidden);ok&=pass;cb_fmt(&b,"%sforbidden-word-absent=%s",b.n?"; ":"",pass?"yes":"no");}
    if(c->uppercase||c->lowercase){
        bool pass=true,seen=false;
        for(const char *q=s;*q;q++){
            bool lower=*q>='a'&&*q<='z',upper=*q>='A'&&*q<='Z';
            seen|=lower||upper;
            if((lower&&c->uppercase)||(upper&&c->lowercase))pass=false;
        }
        pass&=seen;ok&=pass;cb_fmt(&b,"%sascii-case=%s",b.n?"; ":"",pass?"yes":"no");
    }
    if(c->contradictory)cb_add(&b,"; contradictory constraints");
    if(c->unparsed_constraint)cb_add(&b,"; additional instruction remains unparsed");
    *observation=cb_take(&b);if(!*observation){free(s);return false;}
    *result=s;*satisfied=ok;return true;
}
